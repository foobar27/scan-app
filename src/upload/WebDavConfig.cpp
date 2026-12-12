#include "upload/WebDavConfig.h"

#include <QDir>
#include <QFile>
#include <QRandomGenerator>
#include <QStandardPaths>
#include <QTextStream>

#include <sys/stat.h>

namespace scanapp {

namespace {

QString stripOptionalQuotes(QString value) {
    value = value.trimmed();
    if (value.size() >= 2) {
        const QChar first = value.front();
        const QChar last = value.back();
        if ((first == QChar('"') && last == QChar('"'))
            || (first == QChar('\'') && last == QChar('\''))) {
            return value.mid(1, value.size() - 2);
        }
    }
    return value;
}

} // namespace

std::filesystem::path defaultWebDavConfigPath() {
    const QString configRoot = QStandardPaths::writableLocation(QStandardPaths::ConfigLocation);
    return std::filesystem::path(QDir(configRoot).filePath(QStringLiteral("scan-app/webdav.conf")).toStdString());
}

WebDavConfigResult loadWebDavConfig(const std::filesystem::path& path) {
    WebDavConfigResult result;

    struct stat st{};
    if (::stat(path.c_str(), &st) != 0) {
        result.errorMessage = QStringLiteral("WebDAV config missing: %1")
                                  .arg(QString::fromStdString(path.string()));
        return result;
    }

    if (!S_ISREG(st.st_mode)) {
        result.errorMessage = QStringLiteral("WebDAV config is not a regular file: %1")
                                  .arg(QString::fromStdString(path.string()));
        return result;
    }

    // Refuse to send credentials if group or world has any permission bits set.
    if ((st.st_mode & 0077) != 0) {
        result.errorMessage = QStringLiteral("Refusing to read %1: permissions must be 0600 (currently %2)")
                                  .arg(QString::fromStdString(path.string()))
                                  .arg(st.st_mode & 0777, 4, 8, QChar('0'));
        return result;
    }

    QFile file(QString::fromStdString(path.string()));
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        result.errorMessage = QStringLiteral("Unable to open WebDAV config: %1").arg(file.errorString());
        return result;
    }

    QString baseUrlStr;
    QString authStr;
    QString username;
    QString password;
    QString token;

    QTextStream in(&file);
    while (!in.atEnd()) {
        const QString line = in.readLine().trimmed();
        if (line.isEmpty() || line.startsWith(QChar('#'))) {
            continue;
        }
        const qsizetype eq = line.indexOf(QChar('='));
        if (eq <= 0) {
            continue;
        }
        const QString key = line.left(eq).trimmed().toLower();
        const QString value = stripOptionalQuotes(line.mid(eq + 1));

        if (key == QStringLiteral("base_url")) {
            baseUrlStr = value;
        } else if (key == QStringLiteral("auth")) {
            authStr = value.toLower();
        } else if (key == QStringLiteral("username")) {
            username = value;
        } else if (key == QStringLiteral("password")) {
            password = value;
        } else if (key == QStringLiteral("token")) {
            token = value;
        }
    }

    const QUrl url(baseUrlStr);
    if (!url.isValid() || (url.scheme() != QStringLiteral("http") && url.scheme() != QStringLiteral("https"))
        || url.host().isEmpty()) {
        result.errorMessage = QStringLiteral("WebDAV config has invalid or missing base_url.");
        return result;
    }

    WebDavConfig cfg;
    cfg.baseUrl = url;

    if (authStr == QStringLiteral("basic")) {
        if (username.isEmpty() || password.isEmpty()) {
            result.errorMessage = QStringLiteral("WebDAV basic auth requires non-empty username and password.");
            return result;
        }
        cfg.auth = WebDavAuthType::Basic;
        cfg.username = username;
        cfg.password = password;
    } else if (authStr == QStringLiteral("bearer")) {
        if (token.isEmpty()) {
            result.errorMessage = QStringLiteral("WebDAV bearer auth requires non-empty token.");
            return result;
        }
        cfg.auth = WebDavAuthType::Bearer;
        cfg.token = token;
    } else {
        result.errorMessage = QStringLiteral("WebDAV config auth must be 'basic' or 'bearer'.");
        return result;
    }

    result.config = std::move(cfg);
    return result;
}

QString generateScanFilename(const QDateTime& localTime) {
    const quint32 hexVal = QRandomGenerator::global()->bounded(0x10000);
    return QStringLiteral("scan-%1-%2.pdf")
        .arg(localTime.toString(QStringLiteral("yyyy-MM-dd-HHmmss")))
        .arg(hexVal, 4, 16, QChar('0'));
}

QUrl buildWebDavUploadUrl(const QUrl& baseUrl, const QString& filename) {
    QUrl target = baseUrl;
    QString path = target.path();
    if (!path.endsWith(QChar('/'))) {
        path.append(QChar('/'));
    }
    path.append(filename);
    target.setPath(path);
    return target;
}

} // namespace scanapp
