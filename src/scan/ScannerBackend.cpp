#include "scan/ScannerBackend.h"

#include "scan/FakeScannerBackend.h"
#include "scan/ScanimageBackend.h"
#ifdef HAVE_KSANECORE
#include "scan/KSaneCoreBackend.h"
#endif

#include <QDir>
#include <QFileInfo>
#include <QSettings>
#include <QStandardPaths>

namespace scanapp {

namespace {
QString configFilePath() {
    const QString configRoot = QStandardPaths::writableLocation(QStandardPaths::ConfigLocation);
    return QDir(configRoot).filePath(QStringLiteral("scan-app/scan-app.conf"));
}
} // namespace

ScannerBackend::ScannerBackend(QObject* parent)
    : QObject(parent) {}

QString ScannerBackend::loadCachedDeviceName() {
    const QString envDevice = qEnvironmentVariable("SCAN_DEVICE").trimmed();
    if (!envDevice.isEmpty()) {
        return envDevice;
    }

    QSettings settings(configFilePath(), QSettings::IniFormat);
    return settings.value(QStringLiteral("scanner/device")).toString().trimmed();
}

void ScannerBackend::saveCachedDeviceName(const QString& deviceName) {
    const QString trimmed = deviceName.trimmed();
    if (trimmed.isEmpty()) {
        return;
    }
    const QString path = configFilePath();
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSettings settings(path, QSettings::IniFormat);
    settings.setValue(QStringLiteral("scanner/device"), trimmed);
    settings.sync();
}

QString ScannerBackend::selectPreferredDevice(const QStringList& devices) {
    if (devices.isEmpty()) {
        return {};
    }

    for (const QString& dev : devices) {
        const QString lower = dev.toLower();
        if (lower.contains(QStringLiteral("net:")) && lower.contains(QStringLiteral("pixma:04a91912"))) {
            return dev;
        }
    }
    for (const QString& dev : devices) {
        const QString lower = dev.toLower();
        if (lower.contains(QStringLiteral("net:")) && lower.contains(QStringLiteral("pixma"))) {
            return dev;
        }
    }
    for (const QString& dev : devices) {
        if (dev.toLower().contains(QStringLiteral("net:"))) {
            return dev;
        }
    }
    return devices.first();
}

ScannerBackend* createScannerBackend(QObject* parent) {
    const QString requested = qEnvironmentVariable("SCAN_APP_SCAN_BACKEND").trimmed().toLower();
    if (requested == QStringLiteral("fake")) {
        return new FakeScannerBackend(parent);
    }
    if (requested == QStringLiteral("ksanecore")) {
#ifdef HAVE_KSANECORE
        return new KSaneCoreBackend(parent);
#else
        return new ScanimageBackend(parent);
#endif
    }
    // Default to ScanimageBackend so every scan runs in a short-lived process
    // that calls sane_exit(), closing the libsane-net socket to saned so scanbd
    // immediately resumes hardware button polling (KSaneCore keeps sane_init()
    // open for the process lifetime and crashes if Interface is recreated).
    return new ScanimageBackend(parent);
}

} // namespace scanapp
