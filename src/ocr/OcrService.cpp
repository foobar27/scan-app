#include "ocr/OcrService.h"

#include <QProcess>
#include <QProcessEnvironment>

#include <algorithm>

namespace scanapp {

OcrService::OcrService(std::filesystem::path ocrDir,
                       int maxConcurrent,
                       QObject* parent)
    : QObject(parent)
    , ocrDir_(std::move(ocrDir))
    , maxConcurrent_(std::max(1, maxConcurrent)) {
    std::error_code ec;
    std::filesystem::create_directories(ocrDir_, ec);
}

OcrService::~OcrService() {
    const auto keys = runningProcesses_.keys();
    for (quint64 pageId : keys) {
        auto job = runningProcesses_.take(pageId);
        if (job.process) {
            job.process->disconnect(this);
            if (job.process->state() != QProcess::NotRunning) {
                job.process->kill();
                job.process->waitForFinished(1000);
            }
            job.process->deleteLater();
        }
    }
}

void OcrService::startOrRestart(std::uint64_t pageId,
                                int revision,
                                const std::filesystem::path& imagePath) {
    // Cancel any existing queued or running OCR for this page and discard its old PDF.
    removeFromPendingQueue(pageId);
    stopRunningProcessForPage(pageId);

    if (auto it = records_.find(pageId); it != records_.end()) {
        std::error_code ec;
        std::filesystem::remove(it->pdfPath, ec);
    }

    std::error_code ec;
    std::filesystem::create_directories(ocrDir_, ec);

    const std::string baseName =
        "ocr-page-" + std::to_string(pageId) + "-r" + std::to_string(revision);
    const std::filesystem::path pdfPath = ocrDir_ / (baseName + ".pdf");

    OcrRecord rec;
    rec.pageId = pageId;
    rec.revision = revision;
    rec.imagePath = imagePath;
    rec.pdfPath = pdfPath;
    rec.status = OcrStatus::Queued;
    records_.insert(pageId, rec);

    pendingQueue_.enqueue(pageId);
    emitCounts();
    pumpQueue();
}

void OcrService::cancelAndDiscard(std::uint64_t pageId) {
    removeFromPendingQueue(pageId);
    stopRunningProcessForPage(pageId);

    if (auto it = records_.find(pageId); it != records_.end()) {
        std::error_code ec;
        std::filesystem::remove(it->pdfPath, ec);
        records_.erase(it);
    }

    emitCounts();
    pumpQueue();
}

void OcrService::discardCompleted(std::uint64_t pageId) {
    if (runningProcesses_.contains(pageId)) {
        cancelAndDiscard(pageId);
        return;
    }
    removeFromPendingQueue(pageId);
    if (auto it = records_.find(pageId); it != records_.end()) {
        std::error_code ec;
        std::filesystem::remove(it->pdfPath, ec);
        records_.erase(it);
    }
    emitCounts();
}

std::optional<OcrRecord> OcrService::record(std::uint64_t pageId) const {
    auto it = records_.constFind(pageId);
    if (it == records_.constEnd()) {
        return std::nullopt;
    }
    return *it;
}

void OcrService::pumpQueue() {
    while (runningProcesses_.size() < maxConcurrent_ && !pendingQueue_.isEmpty()) {
        const quint64 pageId = pendingQueue_.dequeue();
        auto it = records_.find(pageId);
        if (it == records_.end() || it->status != OcrStatus::Queued) {
            continue;
        }

        const int revision = it->revision;
        const std::filesystem::path imagePath = it->imagePath;
        const std::filesystem::path pdfPath = it->pdfPath;
        std::filesystem::path prefixPath = pdfPath;
        prefixPath.replace_extension();

        auto* proc = new QProcess(this);
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        env.insert(QStringLiteral("OMP_THREAD_LIMIT"), QStringLiteral("1"));
        proc->setProcessEnvironment(env);

        it->status = OcrStatus::Running;
        RunningJob job{pageId, revision, pdfPath, proc};
        runningProcesses_.insert(pageId, job);

        connect(proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
                this, [this, pageId, revision, pdfPath, proc](int exitCode, QProcess::ExitStatus exitStatus) {
                    const QString stderrText = QString::fromUtf8(proc->readAllStandardError()).trimmed();

                    // Check if this process is still the current job for (pageId, revision).
                    auto runningIt = runningProcesses_.find(pageId);
                    const bool isCurrent =
                        (runningIt != runningProcesses_.end() && runningIt->process == proc);
                    if (isCurrent) {
                        runningProcesses_.erase(runningIt);
                    }
                    proc->deleteLater();

                    if (!isCurrent) {
                        std::error_code ec;
                        std::filesystem::remove(pdfPath, ec);
                        emitCounts();
                        pumpQueue();
                        return;
                    }

                    auto recIt = records_.find(pageId);
                    if (recIt == records_.end() || recIt->revision != revision) {
                        std::error_code ec;
                        std::filesystem::remove(pdfPath, ec);
                        emitCounts();
                        pumpQueue();
                        return;
                    }

                    std::error_code ec;
                    const bool fileOk = std::filesystem::exists(pdfPath, ec)
                                        && std::filesystem::file_size(pdfPath, ec) > 0;

                    if (exitStatus == QProcess::NormalExit && exitCode == 0 && fileOk) {
                        recIt->status = OcrStatus::Completed;
                        recIt->errorMessage.clear();
                        emitCounts();
                        emit pageOcrFinished(pageId, revision, QString::fromStdString(pdfPath.string()));
                    } else {
                        std::filesystem::remove(pdfPath, ec);
                        recIt->status = OcrStatus::Failed;
                        recIt->errorMessage = stderrText.isEmpty()
                                                  ? QStringLiteral("tesseract exited with code %1").arg(exitCode)
                                                  : stderrText;
                        emitCounts();
                        emit pageOcrFailed(pageId, revision, recIt->errorMessage);
                    }

                    pumpQueue();
                });

        connect(proc, &QProcess::errorOccurred, this, [this, pageId, revision, pdfPath, proc](QProcess::ProcessError err) {
            if (err != QProcess::FailedToStart) {
                return;
            }
            auto runningIt = runningProcesses_.find(pageId);
            if (runningIt != runningProcesses_.end() && runningIt->process == proc) {
                runningProcesses_.erase(runningIt);
            }
            const QString errStr = proc->errorString();
            proc->deleteLater();

            std::error_code ec;
            std::filesystem::remove(pdfPath, ec);

            auto recIt = records_.find(pageId);
            if (recIt != records_.end() && recIt->revision == revision) {
                recIt->status = OcrStatus::Failed;
                recIt->errorMessage = QStringLiteral("Failed to start tesseract: %1").arg(errStr);
                emitCounts();
                emit pageOcrFailed(pageId, revision, recIt->errorMessage);
            } else {
                emitCounts();
            }
            pumpQueue();
        });

        const QStringList args = {
            QString::fromStdString(imagePath.string()),
            QString::fromStdString(prefixPath.string()),
            QStringLiteral("-l"),
            QStringLiteral("deu+fra+eng"),
            QStringLiteral("pdf"),
        };

        emitCounts();
        emit pageOcrStarted(pageId, revision);
        proc->start(QStringLiteral("tesseract"), args);
    }
}

void OcrService::stopRunningProcessForPage(std::uint64_t pageId) {
    auto it = runningProcesses_.find(pageId);
    if (it == runningProcesses_.end()) {
        return;
    }
    RunningJob job = it.value();
    runningProcesses_.erase(it);

    if (job.process) {
        job.process->disconnect(this);
        if (job.process->state() != QProcess::NotRunning) {
            job.process->kill();
            job.process->waitForFinished(1000);
        }
        job.process->deleteLater();
    }

    std::error_code ec;
    std::filesystem::remove(job.pdfPath, ec);
}

void OcrService::removeFromPendingQueue(std::uint64_t pageId) {
    QQueue<quint64> filtered;
    while (!pendingQueue_.isEmpty()) {
        const quint64 id = pendingQueue_.dequeue();
        if (id != pageId) {
            filtered.enqueue(id);
        }
    }
    pendingQueue_ = std::move(filtered);
}

void OcrService::emitCounts() {
    emit activeCountChanged(runningCount(), queuedCount());
}

} // namespace scanapp
