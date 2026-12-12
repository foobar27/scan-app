#pragma once

#include <QObject>
#include <QString>

#include <cstdint>
#include <filesystem>

class QNetworkAccessManager;

namespace scanapp {

class WebDavUploader : public QObject {
    Q_OBJECT

public:
    explicit WebDavUploader(std::filesystem::path configPath = {},
                            QObject* parent = nullptr);

    void uploadFile(std::uint64_t jobId,
                    const std::filesystem::path& localPdfPath,
                    const QString& remoteFilename);

    int activeCount() const noexcept { return activeCount_; }

signals:
    void uploadSucceeded(quint64 jobId, const QString& remoteFilename);
    void uploadFailed(quint64 jobId, const QString& errorMessage);
    void activeCountChanged(int activeCount);

private:
    std::filesystem::path configPath_;
    QNetworkAccessManager* nam_ = nullptr;
    int activeCount_ = 0;
};

} // namespace scanapp
