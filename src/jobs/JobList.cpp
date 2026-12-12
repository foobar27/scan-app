#include "jobs/JobList.h"

#include "notify/Notifier.h"
#include "ocr/OcrService.h"
#include "pdf/PdfaPipeline.h"
#include "upload/WebDavConfig.h"
#include "upload/WebDavUploader.h"

#include <QDir>

#include <algorithm>

namespace scanapp {

namespace {

std::filesystem::path defaultFailedDir() {
    return std::filesystem::path(QDir::homePath().toStdString()) / "Scans" / "failed";
}

bool moveFileAcrossFilesystems(const std::filesystem::path& src, const std::filesystem::path& dst) {
    if (src == dst) {
        return std::filesystem::exists(dst);
    }
    std::error_code ec;
    std::filesystem::rename(src, dst, ec);
    if (!ec) {
        return true;
    }
    ec.clear();
    std::filesystem::copy_file(src, dst, std::filesystem::copy_options::overwrite_existing, ec);
    if (ec) {
        return false;
    }
    std::filesystem::remove(src, ec);
    return true;
}

} // namespace

JobList::JobList(OcrService* ocrService,
                 PdfaPipeline* pdfaPipeline,
                 WebDavUploader* uploader,
                 Notifier* notifier,
                 std::filesystem::path pdfOutputDir,
                 std::filesystem::path failedDir,
                 QObject* parent)
    : QObject(parent)
    , ocrService_(ocrService)
    , pdfaPipeline_(pdfaPipeline)
    , uploader_(uploader)
    , notifier_(notifier)
    , pdfOutputDir_(std::move(pdfOutputDir))
    , failedDir_(failedDir.empty() ? defaultFailedDir() : std::move(failedDir)) {
    std::error_code ec;
    std::filesystem::create_directories(pdfOutputDir_, ec);

    if (ocrService_) {
        connect(ocrService_, &OcrService::pageOcrFinished, this, &JobList::onPageOcrFinished);
        connect(ocrService_, &OcrService::pageOcrFailed, this, &JobList::onPageOcrFailed);
    }
    if (pdfaPipeline_) {
        connect(pdfaPipeline_, &PdfaPipeline::mergeSucceeded, this, &JobList::onPdfaMergeSucceeded);
        connect(pdfaPipeline_, &PdfaPipeline::mergeFailed, this, &JobList::onPdfaMergeFailed);
    }
    if (uploader_) {
        connect(uploader_, &WebDavUploader::uploadSucceeded, this, &JobList::onUploadSucceeded);
        connect(uploader_, &WebDavUploader::uploadFailed, this, &JobList::onUploadFailed);
    }
}

void JobList::loadExistingFailedPdfs() {
    std::error_code ec;
    if (!std::filesystem::exists(failedDir_, ec) || !std::filesystem::is_directory(failedDir_, ec)) {
        return;
    }

    std::vector<std::filesystem::path> found;
    for (const auto& entry : std::filesystem::directory_iterator(failedDir_, ec)) {
        if (entry.is_regular_file() && entry.path().extension() == ".pdf") {
            found.push_back(entry.path());
        }
    }
    std::sort(found.begin(), found.end());

    for (const auto& pdfPath : found) {
        DocumentJob job;
        job.id = nextJobId_++;
        job.filename = QString::fromStdString(pdfPath.filename().string());
        job.outputPdfPath = pdfPath;
        job.stage = JobStage::Failed;
        job.statusDetail = QStringLiteral("Saved in %1 — click Retry to upload")
                               .arg(QString::fromStdString(failedDir_.string()));
        job.canRetry = true;
        jobs_.push_back(std::move(job));
    }

    if (!found.empty()) {
        emit jobsChanged();
    }
}

std::uint64_t JobList::submitDocument(const DocumentGroup& group) {
    if (group.pages.empty()) {
        return 0;
    }

    DocumentJob job;
    job.id = nextJobId_++;
    job.filename = generateScanFilename();
    job.pages = group.pages;
    job.outputPdfPath = pdfOutputDir_ / job.filename.toStdString();
    job.stage = JobStage::WaitingForOcr;
    job.statusDetail = QStringLiteral("Waiting for OCR (%1 %2)")
                           .arg(group.pages.size())
                           .arg(group.pages.size() == 1 ? QStringLiteral("page") : QStringLiteral("pages"));

    // Ensure every page has an active or completed OCR record for its current revision.
    if (ocrService_) {
        for (const Page& page : job.pages) {
            const auto rec = ocrService_->record(page.id);
            const bool missingOrStale = !rec.has_value()
                                        || rec->revision != page.revision
                                        || rec->status == OcrStatus::Failed
                                        || rec->status == OcrStatus::NotStarted;
            if (missingOrStale) {
                ocrService_->startOrRestart(page.id, page.revision, page.imagePath);
            }
        }
    }

    const std::uint64_t id = job.id;
    jobs_.push_back(std::move(job));
    emit jobsChanged();

    checkWaitingJobsForOcr();
    return id;
}

void JobList::retryJob(std::uint64_t jobId) {
    DocumentJob* job = findJob(jobId);
    if (!job || !job->canRetry || job->stage != JobStage::Failed) {
        return;
    }
    std::error_code ec;
    if (!std::filesystem::exists(job->outputPdfPath, ec)) {
        job->statusDetail = QStringLiteral("PDF file missing: %1")
                                .arg(QString::fromStdString(job->outputPdfPath.string()));
        job->canRetry = false;
        emit jobsChanged();
        return;
    }

    job->stage = JobStage::Uploading;
    job->statusDetail = QStringLiteral("Retrying upload...");
    emit jobsChanged();

    if (uploader_) {
        uploader_->uploadFile(job->id, job->outputPdfPath, job->filename);
    }
}

void JobList::deleteFailedJob(std::uint64_t jobId) {
    auto it = std::find_if(jobs_.begin(), jobs_.end(),
                           [jobId](const DocumentJob& job) { return job.id == jobId; });
    if (it == jobs_.end() || it->stage != JobStage::Failed) {
        return;
    }

    std::error_code ec;
    if (!it->outputPdfPath.empty() && std::filesystem::exists(it->outputPdfPath, ec)) {
        ec.clear();
        if (!std::filesystem::remove(it->outputPdfPath, ec) || ec) {
            const QString err = ec ? QString::fromStdString(ec.message())
                                   : QStringLiteral("file could not be removed");
            it->statusDetail = QStringLiteral("Could not delete %1: %2")
                                   .arg(QString::fromStdString(it->outputPdfPath.string()), err);
            emit jobsChanged();
            return;
        }
    }

    jobs_.erase(it);
    emit jobsChanged();
}

bool JobList::isPageInFlight(std::uint64_t pageId) const noexcept {
    for (const DocumentJob& job : jobs_) {
        if (job.stage != JobStage::WaitingForOcr && job.stage != JobStage::BuildingPdfa) {
            continue;
        }
        for (const Page& p : job.pages) {
            if (p.id == pageId) {
                return true;
            }
        }
    }
    return false;
}

bool JobList::hasActiveJobs() const noexcept {
    for (const DocumentJob& job : jobs_) {
        if (job.stage == JobStage::WaitingForOcr
            || job.stage == JobStage::BuildingPdfa
            || job.stage == JobStage::Uploading) {
            return true;
        }
    }
    return false;
}

int JobList::uploadingCount() const noexcept {
    int count = 0;
    for (const DocumentJob& job : jobs_) {
        if (job.stage == JobStage::Uploading) {
            ++count;
        }
    }
    return count;
}

int JobList::failedCount() const noexcept {
    int count = 0;
    for (const DocumentJob& job : jobs_) {
        if (job.stage == JobStage::Failed) {
            ++count;
        }
    }
    return count;
}

DocumentJob* JobList::findJob(std::uint64_t jobId) {
    for (DocumentJob& job : jobs_) {
        if (job.id == jobId) {
            return &job;
        }
    }
    return nullptr;
}

void JobList::checkWaitingJobsForOcr() {
    if (!ocrService_ || !pdfaPipeline_) {
        return;
    }

    bool anyChanged = false;
    for (DocumentJob& job : jobs_) {
        if (job.stage != JobStage::WaitingForOcr) {
            continue;
        }

        std::vector<std::filesystem::path> inputPdfs;
        inputPdfs.reserve(job.pages.size());
        bool allReady = true;
        QString failedErr;

        for (const Page& page : job.pages) {
            const auto rec = ocrService_->record(page.id);
            if (!rec.has_value() || rec->revision != page.revision) {
                allReady = false;
                break;
            }
            if (rec->status == OcrStatus::Failed) {
                failedErr = rec->errorMessage;
                break;
            }
            if (rec->status != OcrStatus::Completed) {
                allReady = false;
                break;
            }
            inputPdfs.push_back(rec->pdfPath);
        }

        if (!failedErr.isEmpty()) {
            job.stage = JobStage::Failed;
            job.canRetry = false;
            job.statusDetail = QStringLiteral("OCR failed: %1").arg(failedErr);
            anyChanged = true;
            if (notifier_) {
                notifier_->notifyError(QStringLiteral("Scan OCR Failed"), job.statusDetail);
            }
            continue;
        }

        if (allReady) {
            job.stage = JobStage::BuildingPdfa;
            job.statusDetail = QStringLiteral("Building PDF/A-2b...");
            anyChanged = true;

            pdfaPipeline_->enqueueMerge(PdfaMergeRequest{
                .jobId = job.id,
                .inputPdfs = std::move(inputPdfs),
                .outputPdf = job.outputPdfPath,
            });
        }
    }

    if (anyChanged) {
        emit jobsChanged();
        notifyCompletionCheck();
    }
}

void JobList::onPageOcrFinished(quint64 /*pageId*/, int /*revision*/, const QString& /*pdfPath*/) {
    checkWaitingJobsForOcr();
}

void JobList::onPageOcrFailed(quint64 /*pageId*/, int /*revision*/, const QString& /*errorMessage*/) {
    checkWaitingJobsForOcr();
}

void JobList::onPdfaMergeSucceeded(quint64 jobId, const QString& outputPdfPath) {
    DocumentJob* job = findJob(jobId);
    if (!job) {
        return;
    }

    job->outputPdfPath = std::filesystem::path(outputPdfPath.toStdString());
    job->stage = JobStage::Uploading;
    job->statusDetail = QStringLiteral("Uploading via WebDAV...");

    std::vector<std::uint64_t> pageIds;
    pageIds.reserve(job->pages.size());
    for (const Page& p : job->pages) {
        pageIds.push_back(p.id);
    }

    emit jobsChanged();
    emit documentPdfaReady(job->id, pageIds);

    if (uploader_) {
        uploader_->uploadFile(job->id, job->outputPdfPath, job->filename);
    }
}

void JobList::onPdfaMergeFailed(quint64 jobId, const QString& errorMessage) {
    DocumentJob* job = findJob(jobId);
    if (!job) {
        return;
    }

    job->stage = JobStage::Failed;
    job->canRetry = false;
    job->statusDetail = QStringLiteral("PDF/A merge failed: %1").arg(errorMessage);
    emit jobsChanged();

    if (notifier_) {
        notifier_->notifyError(QStringLiteral("PDF/A Build Failed"), job->statusDetail);
    }
    notifyCompletionCheck();
}

void JobList::onUploadSucceeded(quint64 jobId, const QString& remoteFilename) {
    DocumentJob* job = findJob(jobId);
    if (!job) {
        return;
    }

    cleanupPageArtifacts(*job);
    std::error_code ec;
    std::filesystem::remove(job->outputPdfPath, ec);

    job->stage = JobStage::Succeeded;
    job->canRetry = false;
    job->statusDetail = QStringLiteral("Uploaded successfully");
    emit jobsChanged();

    if (notifier_) {
        notifier_->notifyInfo(QStringLiteral("Document Uploaded"), remoteFilename);
    }
    notifyCompletionCheck();
}

void JobList::onUploadFailed(quint64 jobId, const QString& errorMessage) {
    DocumentJob* job = findJob(jobId);
    if (!job) {
        return;
    }

    // Move the finished PDF/A to ~/Scans/failed/ so it is never lost (including missing webdav.conf).
    const bool moved = moveFileToFailedDir(*job);
    cleanupPageArtifacts(*job);

    job->stage = JobStage::Failed;
    job->canRetry = moved;
    if (moved) {
        job->statusDetail = QStringLiteral("%1 — saved to %2")
                                .arg(errorMessage)
                                .arg(QString::fromStdString(job->outputPdfPath.string()));
    } else {
        job->statusDetail = QStringLiteral("%1 (also failed to move PDF to %2)")
                                .arg(errorMessage)
                                .arg(QString::fromStdString(failedDir_.string()));
    }
    emit jobsChanged();

    if (notifier_) {
        notifier_->notifyError(QStringLiteral("Upload Failed: %1").arg(job->filename), job->statusDetail);
    }
    notifyCompletionCheck();
}

void JobList::cleanupPageArtifacts(const DocumentJob& job) {
    std::error_code ec;
    for (const Page& page : job.pages) {
        if (ocrService_) {
            ocrService_->discardCompleted(page.id);
        }
        if (!page.imagePath.empty()) {
            std::filesystem::remove(page.imagePath, ec);
        }
    }
}

bool JobList::moveFileToFailedDir(DocumentJob& job) {
    std::error_code ec;
    std::filesystem::create_directories(failedDir_, ec);
    if (ec) {
        return false;
    }
    const std::filesystem::path target = failedDir_ / job.filename.toStdString();
    if (!moveFileAcrossFilesystems(job.outputPdfPath, target)) {
        return false;
    }
    job.outputPdfPath = target;
    return true;
}

void JobList::notifyCompletionCheck() {
    if (!hasActiveJobs()) {
        emit allActiveJobsFinished();
    }
}

} // namespace scanapp
