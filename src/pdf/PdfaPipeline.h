#pragma once

#include <QObject>
#include <QQueue>
#include <QString>
#include <QStringList>

#include <cstdint>
#include <filesystem>
#include <optional>
#include <vector>

class QProcess;

namespace scanapp {

struct PdfaMergeRequest {
    std::uint64_t jobId = 0;
    std::vector<std::filesystem::path> inputPdfs;
    std::filesystem::path outputPdf;
};

class PdfaPipeline : public QObject {
    Q_OBJECT

public:
    explicit PdfaPipeline(QObject* parent = nullptr);
    ~PdfaPipeline() override;

    void enqueueMerge(const PdfaMergeRequest& request);

    int runningCount() const noexcept { return activeRequest_.has_value() ? 1 : 0; }
    int queuedCount() const noexcept { return static_cast<int>(queue_.size()); }
    int activeOrQueuedCount() const noexcept { return runningCount() + queuedCount(); }

    static QStringList buildGhostscriptArgs(const std::filesystem::path& outputPdf,
                                            const std::vector<std::filesystem::path>& inputPdfs);

signals:
    void mergeStarted(quint64 jobId);
    void mergeSucceeded(quint64 jobId, const QString& outputPdfPath);
    void mergeFailed(quint64 jobId, const QString& errorMessage);
    void queueStateChanged(int running, int queued);

private:
    void pumpQueue();
    void emitCounts();

    QQueue<PdfaMergeRequest> queue_;
    std::optional<PdfaMergeRequest> activeRequest_;
    QProcess* activeProcess_ = nullptr;
};

} // namespace scanapp
