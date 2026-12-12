#pragma once

#include <QDateTime>
#include <QString>
#include <QUrl>

#include <filesystem>
#include <optional>

namespace scanapp {

enum class WebDavAuthType {
    Basic,
    Bearer,
};

struct WebDavConfig {
    QUrl baseUrl;
    WebDavAuthType auth = WebDavAuthType::Basic;
    QString username;
    QString password;
    QString token;
};

struct WebDavConfigResult {
    std::optional<WebDavConfig> config;
    QString errorMessage;

    bool ok() const noexcept { return config.has_value(); }
};

std::filesystem::path defaultWebDavConfigPath();
WebDavConfigResult loadWebDavConfig(const std::filesystem::path& path);

QString generateScanFilename(const QDateTime& localTime = QDateTime::currentDateTime());
QUrl buildWebDavUploadUrl(const QUrl& baseUrl, const QString& filename);

} // namespace scanapp
