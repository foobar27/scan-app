#pragma once

#include "model/Batch.h"

#include <QObject>
#include <QString>

#include <cstdint>
#include <filesystem>
#include <vector>

namespace scanapp {

class Notifier;
class OcrService;
class PdfaPipeline;
class WebDavUploader;

enum class JobStage {
    WaitingForOcr,
    BuildingPdfa,
    Uploading,
    Succeeded,
    Failed,
};

struct DocumentJob {
    std::uint64_t id = 0;
    QString filename;
    std::vector<Page> pages;
    std::filesystem::path outputPdfPath;
    JobStage stage = JobStage::WaitingForOcr;
    QString statusDetail;
    bool canRetry = false;
};

class JobList : public QObject {
    Q_OBJECT

public:
    explicit JobList(OcrService* ocrService,
                     PdfaPipeline* pdfaPipeline,
                     WebDavUploader* uploader,
                     Notifier* notifier,
                     std::filesystem::path pdfOutputDir,
                     std::filesystem::path failedDir = {},
                     QObject* parent = nullptr);

    void loadExistingFailedPdfs();

    std::uint64_t submitDocument(const DocumentGroup& group);
    void retryJob(std::uint64_t jobId);
    void deleteFailedJob(std::uint64_t jobId);

    const std::vector<DocumentJob>& jobs() const noexcept { return jobs_; }
    bool isPageInFlight(std::uint64_t pageId) const noexcept;
    bool hasActiveJobs() const noexcept;
    int uploadingCount() const noexcept;
    int failedCount() const noexcept;

signals:
    void jobsChanged();
    void documentPdfaReady(quint64 jobId, const std::vector<std::uint64_t>& pageIds);
    void allActiveJobsFinished();

private slots:
    void onPageOcrFinished(quint64 pageId, int revision, const QString& pdfPath);
    void onPageOcrFailed(quint64 pageId, int revision, const QString& errorMessage);
    void onPdfaMergeSucceeded(quint64 jobId, const QString& outputPdfPath);
    void onPdfaMergeFailed(quint64 jobId, const QString& errorMessage);
    void onUploadSucceeded(quint64 jobId, const QString& remoteFilename);
    void onUploadFailed(quint64 jobId, const QString& errorMessage);

private:
    DocumentJob* findJob(std::uint64_t jobId);
    void checkWaitingJobsForOcr();
    void cleanupPageArtifacts(const DocumentJob& job);
    bool moveFileToFailedDir(DocumentJob& job);
    void notifyCompletionCheck();

    OcrService* ocrService_ = nullptr;
    PdfaPipeline* pdfaPipeline_ = nullptr;
    WebDavUploader* uploader_ = nullptr;
    Notifier* notifier_ = nullptr;
    std::filesystem::path pdfOutputDir_;
    std::filesystem::path failedDir_;

    std::uint64_t nextJobId_ = 1;
    std::vector<DocumentJob> jobs_;
};

} // namespace scanapp
