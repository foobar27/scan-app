#include "pdf/PdfaPipeline.h"

#include <QProcess>

namespace scanapp {

PdfaPipeline::PdfaPipeline(QObject* parent)
    : QObject(parent) {}

PdfaPipeline::~PdfaPipeline() {
    if (activeProcess_) {
        activeProcess_->disconnect(this);
        if (activeProcess_->state() != QProcess::NotRunning) {
            activeProcess_->kill();
            activeProcess_->waitForFinished(1000);
        }
        activeProcess_->deleteLater();
        activeProcess_ = nullptr;
    }
}

QStringList PdfaPipeline::buildGhostscriptArgs(const std::filesystem::path& outputPdf,
                                               const std::vector<std::filesystem::path>& inputPdfs) {
    QStringList args = {
        QStringLiteral("-q"),
        QStringLiteral("-dPDFA=2"),
        QStringLiteral("-dBATCH"),
        QStringLiteral("-dNOPAUSE"),
        QStringLiteral("-sColorConversionStrategy=RGB"),
        QStringLiteral("-sDEVICE=pdfwrite"),
        QStringLiteral("-dPDFACompatibilityPolicy=1"),
        QStringLiteral("-dDownsampleColorImages=false"),
        QStringLiteral("-dDownsampleGrayImages=false"),
        QStringLiteral("-dAutoFilterColorImages=false"),
        QStringLiteral("-dColorImageFilter=/DCTEncode"),
        QStringLiteral("-dAutoFilterGrayImages=false"),
        QStringLiteral("-dGrayImageFilter=/DCTEncode"),
        QStringLiteral("-dJPEGQ=85"),
        QStringLiteral("-sOutputFile=%1").arg(QString::fromStdString(outputPdf.string())),
    };

    for (const auto& input : inputPdfs) {
        args.append(QString::fromStdString(input.string()));
    }
    return args;
}

void PdfaPipeline::enqueueMerge(const PdfaMergeRequest& request) {
    queue_.enqueue(request);
    emitCounts();
    pumpQueue();
}

void PdfaPipeline::pumpQueue() {
    if (activeRequest_.has_value() || queue_.isEmpty()) {
        return;
    }

    PdfaMergeRequest req = queue_.dequeue();
    if (req.inputPdfs.empty()) {
        emitCounts();
        emit mergeFailed(req.jobId, QStringLiteral("No input page PDFs provided for PDF/A merge."));
        pumpQueue();
        return;
    }

    std::error_code ec;
    if (req.outputPdf.has_parent_path()) {
        std::filesystem::create_directories(req.outputPdf.parent_path(), ec);
    }

    activeRequest_ = req;
    auto* proc = new QProcess(this);
    activeProcess_ = proc;

    connect(proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this, [this, proc](int exitCode, QProcess::ExitStatus exitStatus) {
                const QString stderrText = QString::fromUtf8(proc->readAllStandardError()).trimmed();
                const PdfaMergeRequest completed = activeRequest_.value_or(PdfaMergeRequest{});
                activeRequest_.reset();
                if (activeProcess_ == proc) {
                    activeProcess_ = nullptr;
                }
                proc->deleteLater();

                std::error_code fileEc;
                const bool fileOk = std::filesystem::exists(completed.outputPdf, fileEc)
                                    && std::filesystem::file_size(completed.outputPdf, fileEc) > 0;

                emitCounts();

                if (exitStatus == QProcess::NormalExit && exitCode == 0 && fileOk) {
                    emit mergeSucceeded(completed.jobId,
                                        QString::fromStdString(completed.outputPdf.string()));
                } else {
                    std::filesystem::remove(completed.outputPdf, fileEc);
                    const QString err = stderrText.isEmpty()
                                            ? QStringLiteral("gs exited with code %1").arg(exitCode)
                                            : stderrText;
                    emit mergeFailed(completed.jobId, err);
                }

                pumpQueue();
            });

    connect(proc, &QProcess::errorOccurred, this, [this, proc](QProcess::ProcessError err) {
        if (err != QProcess::FailedToStart) {
            return;
        }
        const PdfaMergeRequest failed = activeRequest_.value_or(PdfaMergeRequest{});
        activeRequest_.reset();
        if (activeProcess_ == proc) {
            activeProcess_ = nullptr;
        }
        const QString errStr = proc->errorString();
        proc->deleteLater();

        emitCounts();
        emit mergeFailed(failed.jobId, QStringLiteral("Failed to start gs: %1").arg(errStr));
        pumpQueue();
    });

    const QStringList args = buildGhostscriptArgs(req.outputPdf, req.inputPdfs);
    emitCounts();
    emit mergeStarted(req.jobId);
    proc->start(QStringLiteral("gs"), args);
}

void PdfaPipeline::emitCounts() {
    emit queueStateChanged(runningCount(), queuedCount());
}

} // namespace scanapp
