#pragma once

#include <QHash>
#include <QObject>
#include <QQueue>
#include <QString>

#include <cstdint>
#include <filesystem>
#include <optional>

class QProcess;

namespace scanapp {

enum class OcrStatus {
    NotStarted,
    Queued,
    Running,
    Completed,
    Failed,
};

struct OcrRecord {
    std::uint64_t pageId = 0;
    int revision = 0;
    std::filesystem::path imagePath;
    std::filesystem::path pdfPath;
    OcrStatus status = OcrStatus::NotStarted;
    QString errorMessage;
};

class OcrService : public QObject {
    Q_OBJECT

public:
    explicit OcrService(std::filesystem::path ocrDir,
                        int maxConcurrent = 4,
                        QObject* parent = nullptr);
    ~OcrService() override;

    void startOrRestart(std::uint64_t pageId, int revision, const std::filesystem::path& imagePath);
    void cancelAndDiscard(std::uint64_t pageId);
    void discardCompleted(std::uint64_t pageId);

    std::optional<OcrRecord> record(std::uint64_t pageId) const;
    int runningCount() const noexcept { return static_cast<int>(runningProcesses_.size()); }
    int queuedCount() const noexcept { return static_cast<int>(pendingQueue_.size()); }
    int activeOrQueuedCount() const noexcept { return runningCount() + queuedCount(); }

signals:
    void pageOcrStarted(quint64 pageId, int revision);
    void pageOcrFinished(quint64 pageId, int revision, const QString& pdfPath);
    void pageOcrFailed(quint64 pageId, int revision, const QString& errorMessage);
    void activeCountChanged(int running, int queued);

private:
    struct RunningJob {
        std::uint64_t pageId = 0;
        int revision = 0;
        std::filesystem::path pdfPath;
        QProcess* process = nullptr;
    };

    void pumpQueue();
    void stopRunningProcessForPage(std::uint64_t pageId);
    void removeFromPendingQueue(std::uint64_t pageId);
    void emitCounts();

    std::filesystem::path ocrDir_;
    int maxConcurrent_ = 4;
    QHash<quint64, OcrRecord> records_;
    QQueue<quint64> pendingQueue_;
    QHash<quint64, RunningJob> runningProcesses_;
};

} // namespace scanapp
