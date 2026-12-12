#include "scan/ScanimageBackend.h"

#include <QRegularExpression>
#include <QTimer>

namespace scanapp {

namespace {
constexpr int kPostDiscoveryDelayMs = 600;
} // namespace

ScanimageBackend::ScanimageBackend(QObject* parent)
    : ScannerBackend(parent)
    , scanProc_(new QProcess(this))
    , discoverProc_(new QProcess(this))
    , cachedDevice_(loadCachedDeviceName()) {
    connect(scanProc_, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this, &ScanimageBackend::onScanFinished);
    connect(discoverProc_, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this, &ScanimageBackend::onDiscoveryFinished);
}

ScanimageBackend::~ScanimageBackend() {
    if (scanProc_->state() != QProcess::NotRunning) {
        scanProc_->kill();
        scanProc_->waitForFinished(1000);
    }
    if (discoverProc_->state() != QProcess::NotRunning) {
        discoverProc_->kill();
        discoverProc_->waitForFinished(1000);
    }
}

void ScanimageBackend::scanPage(const ScanSettings& settings) {
    if (isBusy()) {
        emit scanFailed(QStringLiteral("Scanner is busy."));
        return;
    }

    scanning_ = true;
    cancelRequested_ = false;
    retriedDiscoveryForCurrentScan_ = false;
    activeSettings_ = settings;

    const QString envDevice = qEnvironmentVariable("SCAN_DEVICE").trimmed();
    if (!envDevice.isEmpty()) {
        cachedDevice_ = envDevice;
    }

    emit scanStarted();

    if (cachedDevice_.isEmpty()) {
        retriedDiscoveryForCurrentScan_ = true;
        startDiscovery(true);
        return;
    }

    startScanProcess();
}

void ScanimageBackend::cancelScan() {
    cancelRequested_ = true;
    if (scanProc_->state() != QProcess::NotRunning) {
        scanProc_->terminate();
    }
}

void ScanimageBackend::refreshDevices() {
    if (isBusy()) {
        return;
    }
    startDiscovery(false);
}

void ScanimageBackend::startScanProcess() {
    if (cachedDevice_.isEmpty() || !activeSettings_.has_value()) {
        scanning_ = false;
        emit scanFailed(QStringLiteral("No scanner device configured."));
        return;
    }

    const ScanSettings& s = *activeSettings_;
    QStringList args;
    args << QStringLiteral("-d") << cachedDevice_
         << QStringLiteral("--format=png")
         << QStringLiteral("--mode") << (s.colorMode == ColorMode::Color ? QStringLiteral("Color") : QStringLiteral("Gray"))
         << QStringLiteral("--resolution") << QString::number(s.dpi)
         << QStringLiteral("-l") << QStringLiteral("0")
         << QStringLiteral("-t") << QStringLiteral("0")
         << QStringLiteral("-x") << QString::number(s.widthMm, 'f', 1)
         << QStringLiteral("-y") << QString::number(s.heightMm, 'f', 1);

    emit statusMessage(QStringLiteral("Scanning via scanimage (%1)...").arg(cachedDevice_));
    scanProc_->start(QStringLiteral("scanimage"), args);
    if (!scanProc_->waitForStarted(3000)) {
        scanning_ = false;
        emit scanFailed(QStringLiteral("Failed to launch scanimage: %1").arg(scanProc_->errorString()));
    }
}

void ScanimageBackend::onScanFinished(int exitCode, QProcess::ExitStatus exitStatus) {
    if (cancelRequested_) {
        scanning_ = false;
        emit scanFailed(QStringLiteral("Scan cancelled."));
        return;
    }

    if (exitStatus != QProcess::NormalExit || exitCode != 0) {
        const QString stderrText = QString::fromUtf8(scanProc_->readAllStandardError()).trimmed();
        if (!retriedDiscoveryForCurrentScan_ && qEnvironmentVariable("SCAN_DEVICE").trimmed().isEmpty()) {
            retriedDiscoveryForCurrentScan_ = true;
            startDiscovery(true);
            return;
        }
        scanning_ = false;
        emit scanFailed(stderrText.isEmpty()
                            ? QStringLiteral("scanimage exited with code %1").arg(exitCode)
                            : stderrText);
        return;
    }

    const QByteArray pngBytes = scanProc_->readAllStandardOutput();
    QImage image;
    if (!image.loadFromData(pngBytes, "PNG")) {
        scanning_ = false;
        emit scanFailed(QStringLiteral("Failed to decode PNG output from scanimage."));
        return;
    }

    scanning_ = false;
    emit scanProgress(100);
    emit statusMessage(QStringLiteral("Scan complete."));
    emit pageScanned(image);
}

void ScanimageBackend::startDiscovery(bool retryScanAfter) {
    discovering_ = true;
    retryScanAfterDiscovery_ = retryScanAfter;
    emit statusMessage(QStringLiteral("Discovering SANE scanners (scanimage -L)..."));
    discoverProc_->start(QStringLiteral("scanimage"), {QStringLiteral("-L")});
    if (!discoverProc_->waitForStarted(3000)) {
        discovering_ = false;
        if (retryScanAfterDiscovery_) {
            retryScanAfterDiscovery_ = false;
            scanning_ = false;
            emit scanFailed(QStringLiteral("Failed to launch scanimage -L."));
        }
    }
}

void ScanimageBackend::onDiscoveryFinished(int /*exitCode*/, QProcess::ExitStatus /*exitStatus*/) {
    discovering_ = false;
    const QString out = QString::fromUtf8(discoverProc_->readAllStandardOutput());
    const QStringList devices = parseScanimageDevices(out);

    const QString envDevice = qEnvironmentVariable("SCAN_DEVICE").trimmed();
    const QString chosen = !envDevice.isEmpty() ? envDevice : selectPreferredDevice(devices);
    if (!chosen.isEmpty()) {
        cachedDevice_ = chosen;
        if (envDevice.isEmpty()) {
            saveCachedDeviceName(cachedDevice_);
        }
    }

    emit devicesRefreshed(cachedDevice_, devices);

    if (retryScanAfterDiscovery_) {
        retryScanAfterDiscovery_ = false;
        if (cancelRequested_) {
            scanning_ = false;
            emit scanFailed(QStringLiteral("Scan cancelled."));
            return;
        }
        if (cachedDevice_.isEmpty()) {
            scanning_ = false;
            emit scanFailed(QStringLiteral("No SANE scanner found."));
            return;
        }
        emit statusMessage(QStringLiteral("Waiting for scanner handoff..."));
        QTimer::singleShot(kPostDiscoveryDelayMs, this, [this]() {
            if (!scanning_ || cancelRequested_) {
                scanning_ = false;
                emit scanFailed(QStringLiteral("Scan cancelled."));
                return;
            }
            startScanProcess();
        });
    }
}

QStringList ScanimageBackend::parseScanimageDevices(const QString& output) {
    QStringList result;
    static const QRegularExpression rx(QStringLiteral("device\\s+`([^']+)'"));
    auto it = rx.globalMatch(output);
    while (it.hasNext()) {
        const auto match = it.next();
        const QString dev = match.captured(1).trimmed();
        if (!dev.isEmpty()) {
            result.append(dev);
        }
    }
    return result;
}

} // namespace scanapp
