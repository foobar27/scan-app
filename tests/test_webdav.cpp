#include "upload/WebDavConfig.h"

#include <QDateTime>
#include <QFile>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QtTest/QtTest>

#include <filesystem>
#include <sys/stat.h>

namespace {

void writeFileWithMode(const std::filesystem::path& path, const QByteArray& content, mode_t mode) {
    QFile f(QString::fromStdString(path.string()));
    QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
    QCOMPARE(f.write(content), content.size());
    f.close();
    QCOMPARE(::chmod(path.c_str(), mode), 0);
}

class WebDavTests : public QObject {
    Q_OBJECT

private slots:
    void scanFilenameFormat() {
        const QDateTime dt(QDate(2026, 12, 12), QTime(11, 46, 5));
        const QString name = scanapp::generateScanFilename(dt);
        const QRegularExpression rx(QStringLiteral("^scan-2026-12-12-114605-[0-9a-f]{4}\\.pdf$"));
        QVERIFY2(rx.match(name).hasMatch(), qPrintable(name));
    }

    void uploadUrlJoining() {
        const QUrl withoutSlash(QStringLiteral("https://dav.example.org/scans"));
        QCOMPARE(scanapp::buildWebDavUploadUrl(withoutSlash, QStringLiteral("scan-1.pdf")).toString(),
                 QStringLiteral("https://dav.example.org/scans/scan-1.pdf"));

        const QUrl withSlash(QStringLiteral("https://dav.example.org/scans/"));
        QCOMPARE(scanapp::buildWebDavUploadUrl(withSlash, QStringLiteral("scan-1.pdf")).toString(),
                 QStringLiteral("https://dav.example.org/scans/scan-1.pdf"));

        const QUrl withSpace(QStringLiteral("https://nextcloud.home.swagener.eu/remote.php/dav/files/sebastien/Scan inbox"));
        QCOMPARE(scanapp::buildWebDavUploadUrl(withSpace, QStringLiteral("scan-1.pdf")).toEncoded(),
                 QByteArray("https://nextcloud.home.swagener.eu/remote.php/dav/files/sebastien/Scan%20inbox/scan-1.pdf"));

        const QUrl withEncodedSpace(QStringLiteral("https://nextcloud.home.swagener.eu/remote.php/dav/files/sebastien/Scan%20inbox"));
        QCOMPARE(scanapp::buildWebDavUploadUrl(withEncodedSpace, QStringLiteral("scan-1.pdf")).toEncoded(),
                 QByteArray("https://nextcloud.home.swagener.eu/remote.php/dav/files/sebastien/Scan%20inbox/scan-1.pdf"));
    }

    void rejectsMissingAndInsecurePermissions() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const std::filesystem::path base(dir.path().toStdString());

        const auto missing = scanapp::loadWebDavConfig(base / "does-not-exist.conf");
        QVERIFY(!missing.ok());

        const auto groupReadable = base / "group.conf";
        writeFileWithMode(groupReadable,
                          "base_url=https://dav.example.org/consume\nauth=bearer\ntoken=secret\n",
                          0640);
        const auto resGroup = scanapp::loadWebDavConfig(groupReadable);
        QVERIFY(!resGroup.ok());

        const auto worldReadable = base / "world.conf";
        writeFileWithMode(worldReadable,
                          "base_url=https://dav.example.org/consume\nauth=bearer\ntoken=secret\n",
                          0644);
        const auto resWorld = scanapp::loadWebDavConfig(worldReadable);
        QVERIFY(!resWorld.ok());
    }

    void parsesValidBasicAndBearerConfigs() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const std::filesystem::path base(dir.path().toStdString());

        const auto basicPath = base / "basic.conf";
        writeFileWithMode(basicPath,
                          "# Comment\n"
                          "base_url=https://dav.example.org/consume/\n"
                          "auth=basic\n"
                          "username=sebastien\n"
                          "password=\"s3cr3t=pass\"\n",
                          0600);
        const auto basicRes = scanapp::loadWebDavConfig(basicPath);
        QVERIFY2(basicRes.ok(), qPrintable(basicRes.errorMessage));
        QCOMPARE(basicRes.config->auth, scanapp::WebDavAuthType::Basic);
        QCOMPARE(basicRes.config->baseUrl.toString(), QStringLiteral("https://dav.example.org/consume/"));
        QCOMPARE(basicRes.config->username, QStringLiteral("sebastien"));
        QCOMPARE(basicRes.config->password, QStringLiteral("s3cr3t=pass"));

        const auto bearerPath = base / "bearer.conf";
        writeFileWithMode(bearerPath,
                          "base_url=http://127.0.0.1:8080/dav\n"
                          "auth=bearer\n"
                          "token=tok_abc123\n",
                          0600);
        const auto bearerRes = scanapp::loadWebDavConfig(bearerPath);
        QVERIFY2(bearerRes.ok(), qPrintable(bearerRes.errorMessage));
        QCOMPARE(bearerRes.config->auth, scanapp::WebDavAuthType::Bearer);
        QCOMPARE(bearerRes.config->token, QStringLiteral("tok_abc123"));
    }
};

} // namespace

int runWebDavTests(int argc, char** argv) {
    WebDavTests tests;
    return QTest::qExec(&tests, argc, argv);
}

#include "test_webdav.moc"
