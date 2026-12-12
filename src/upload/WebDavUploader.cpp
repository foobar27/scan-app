#include "upload/WebDavUploader.h"

#include "upload/WebDavConfig.h"

#include <QFile>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QTimer>

namespace scanapp {

WebDavUploader::WebDavUploader(std::filesystem::path configPath, QObject* parent)
    : QObject(parent)
    , configPath_(configPath.empty() ? defaultWebDavConfigPath() : std::move(configPath))
    , nam_(new QNetworkAccessManager(this)) {}

void WebDavUploader::uploadFile(std::uint64_t jobId,
                                const std::filesystem::path& localPdfPath,
                                const QString& remoteFilename) {
    const WebDavConfigResult cfgResult = loadWebDavConfig(configPath_);
    if (!cfgResult.ok()) {
        const QString err = cfgResult.errorMessage;
        QTimer::singleShot(0, this, [this, jobId, err]() {
            emit uploadFailed(jobId, err);
        });
        return;
    }

    auto* file = new QFile(QString::fromStdString(localPdfPath.string()));
    if (!file->open(QIODevice::ReadOnly)) {
        const QString err = QStringLiteral("Cannot open PDF for upload: %1").arg(file->errorString());
        delete file;
        QTimer::singleShot(0, this, [this, jobId, err]() {
            emit uploadFailed(jobId, err);
        });
        return;
    }

    const WebDavConfig& cfg = *cfgResult.config;
    const QUrl targetUrl = buildWebDavUploadUrl(cfg.baseUrl, remoteFilename);

    QNetworkRequest request(targetUrl);
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/pdf"));
    request.setHeader(QNetworkRequest::ContentLengthHeader, file->size());

    if (cfg.auth == WebDavAuthType::Basic) {
        const QByteArray creds = (cfg.username + QChar(':') + cfg.password).toUtf8().toBase64();
        request.setRawHeader("Authorization", QByteArray("Basic ") + creds);
    } else {
        request.setRawHeader("Authorization", QByteArray("Bearer ") + cfg.token.toUtf8());
    }

    ++activeCount_;
    emit activeCountChanged(activeCount_);

    QNetworkReply* reply = nam_->put(request, file);
    file->setParent(reply);

    connect(reply, &QNetworkReply::finished, this, [this, jobId, remoteFilename, reply]() {
        const int httpStatus = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QNetworkReply::NetworkError netErr = reply->error();
        const QString errStr = reply->errorString();
        reply->deleteLater();

        if (activeCount_ > 0) {
            --activeCount_;
        }
        emit activeCountChanged(activeCount_);

        if (netErr == QNetworkReply::NoError && httpStatus >= 200 && httpStatus < 300) {
            emit uploadSucceeded(jobId, remoteFilename);
        } else if (httpStatus > 0) {
            emit uploadFailed(jobId, QStringLiteral("HTTP %1: %2").arg(httpStatus).arg(errStr));
        } else {
            emit uploadFailed(jobId, errStr.isEmpty() ? QStringLiteral("Upload failed.") : errStr);
        }
    });
}

} // namespace scanapp
