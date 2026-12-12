#include "scan/KSaneCoreBackend.h"

#include <KSaneCore/DeviceInformation>
#include <KSaneCore/Option>

#include <QTimer>
#include <algorithm>

namespace scanapp {

namespace {
constexpr int kPostDiscoveryDelayMs = 600;

void setEnumOptionCaseInsensitive(KSaneCore::Option* opt, const QStringList& preferredValues) {
    if (!opt) {
        return;
    }
    const QVariantList values = opt->valueList();
    for (const QString& wanted : preferredValues) {
        for (const QVariant& candidate : values) {
            const QString s = candidate.toString();
            if (s.compare(wanted, Qt::CaseInsensitive) == 0) {
                opt->setValue(candidate);
                return;
            }
        }
    }
    for (const QString& wanted : preferredValues) {
        for (const QVariant& candidate : values) {
            const QString s = candidate.toString();
            if (s.contains(wanted, Qt::CaseInsensitive)) {
                opt->setValue(candidate);
                return;
            }
        }
    }
    if (!preferredValues.isEmpty()) {
        opt->setValue(preferredValues.first());
    }
}

void setClampedDoubleOption(KSaneCore::Option* opt, double desired) {
    if (!opt) {
        return;
    }
    double target = desired;
    const QVariant minVar = opt->minimumValue();
    const QVariant maxVar = opt->maximumValue();
    if (minVar.isValid() && maxVar.isValid()) {
        target = std::clamp(desired, minVar.toDouble(), maxVar.toDouble());
    } else if (maxVar.isValid()) {
        target = std::min(desired, maxVar.toDouble());
    } else if (minVar.isValid()) {
        target = std::max(desired, minVar.toDouble());
    }
    opt->setValue(target);
}
} // namespace

KSaneCoreBackend::KSaneCoreBackend(QObject* parent)
    : ScannerBackend(parent)
    , cachedDevice_(loadCachedDeviceName()) {}

KSaneCoreBackend::~KSaneCoreBackend() {
    closeDeviceSafely();
}

KSaneCore::Interface* KSaneCoreBackend::ensureInterface() {
    if (!interface_) {
        interface_ = new KSaneCore::Interface(this);
        connect(interface_, &KSaneCore::Interface::availableDevices,
                this, &KSaneCoreBackend::onAvailableDevices);
        connect(interface_, &KSaneCore::Interface::scannedImageReady,
                this, &KSaneCoreBackend::onScannedImageReady);
        connect(interface_, &KSaneCore::Interface::scanProgress,
                this, &KSaneCoreBackend::onScanProgress);
        connect(interface_, &KSaneCore::Interface::scanFinished,
                this, &KSaneCoreBackend::onScanFinished);
    }
    return interface_;
}

void KSaneCoreBackend::scanPage(const ScanSettings& settings) {
    if (isBusy()) {
        emit scanFailed(QStringLiteral("Scanner is busy."));
        return;
    }

    scanning_ = true;
    cancelRequested_ = false;
    retriedDiscoveryForCurrentScan_ = false;
    activeSettings_ = settings;
    capturedImage_ = QImage();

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

    beginOpenAndScan();
}

void KSaneCoreBackend::cancelScan() {
    cancelRequested_ = true;
    if (scanning_ && deviceOpen_ && interface_) {
        interface_->stopScan();
    }
}

void KSaneCoreBackend::refreshDevices() {
    if (isBusy()) {
        return;
    }
    startDiscovery(false);
}

void KSaneCoreBackend::startDiscovery(bool retryScanAfter) {
    discovering_ = true;
    retryScanAfterDiscovery_ = retryScanAfter;
    emit statusMessage(QStringLiteral("Discovering SANE scanners..."));
    ensureInterface()->reloadDevicesList();
}

void KSaneCoreBackend::onAvailableDevices(const QList<KSaneCore::DeviceInformation*>& devices) {
    discovering_ = false;

    QStringList names;
    names.reserve(devices.size());
    for (const KSaneCore::DeviceInformation* info : devices) {
        if (info && !info->name().isEmpty()) {
            names.append(info->name());
        }
    }

    const QString envDevice = qEnvironmentVariable("SCAN_DEVICE").trimmed();
    const QString chosen = !envDevice.isEmpty() ? envDevice : selectPreferredDevice(names);
    if (!chosen.isEmpty()) {
        cachedDevice_ = chosen;
        if (envDevice.isEmpty()) {
            saveCachedDeviceName(cachedDevice_);
        }
    }

    emit devicesRefreshed(cachedDevice_, names);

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
            beginOpenAndScan();
        });
    }
}

void KSaneCoreBackend::beginOpenAndScan() {
    if (cachedDevice_.isEmpty() || !activeSettings_.has_value()) {
        scanning_ = false;
        emit scanFailed(QStringLiteral("No scanner device configured."));
        return;
    }

    emit statusMessage(QStringLiteral("Opening %1...").arg(cachedDevice_));
    auto* iface = ensureInterface();
    const auto status = iface->openDevice(cachedDevice_);
    if (status != KSaneCore::Interface::OpeningSucceeded) {
        closeDeviceSafely();
        if (!retriedDiscoveryForCurrentScan_ && qEnvironmentVariable("SCAN_DEVICE").trimmed().isEmpty()) {
            retriedDiscoveryForCurrentScan_ = true;
            startDiscovery(true);
            return;
        }
        scanning_ = false;
        emit scanFailed(QStringLiteral("Failed to open scanner device: %1").arg(cachedDevice_));
        return;
    }

    deviceOpen_ = true;
    applyOptions(*activeSettings_);
    emit statusMessage(QStringLiteral("Scanning page..."));
    iface->startScan();
}

bool KSaneCoreBackend::applyOptions(const ScanSettings& settings) {
    if (auto* modeOpt = interface_->getOption(KSaneCore::Interface::ScanModeOption)) {
        if (settings.colorMode == ColorMode::Color) {
            setEnumOptionCaseInsensitive(modeOpt, {QStringLiteral("Color"), QStringLiteral("Colour")});
        } else {
            setEnumOptionCaseInsensitive(modeOpt, {QStringLiteral("Gray"), QStringLiteral("Grayscale"), QStringLiteral("Grey")});
        }
    }

    if (auto* resOpt = interface_->getOption(KSaneCore::Interface::ResolutionOption)) {
        resOpt->setValue(settings.dpi);
    }

    setClampedDoubleOption(interface_->getOption(KSaneCore::Interface::TopLeftXOption), 0.0);
    setClampedDoubleOption(interface_->getOption(KSaneCore::Interface::TopLeftYOption), 0.0);
    setClampedDoubleOption(interface_->getOption(KSaneCore::Interface::BottomRightXOption), settings.widthMm);
    setClampedDoubleOption(interface_->getOption(KSaneCore::Interface::BottomRightYOption), settings.heightMm);

    if (auto* batchOpt = interface_->getOption(KSaneCore::Interface::BatchModeOption)) {
        batchOpt->setValue(false);
    }

    return true;
}

void KSaneCoreBackend::onScannedImageReady(const QImage& image) {
    capturedImage_ = image;
}

void KSaneCoreBackend::onScanProgress(int percent) {
    emit scanProgress(percent);
}

void KSaneCoreBackend::onScanFinished(KSaneCore::Interface::ScanStatus status, const QString& message) {
    closeDeviceSafely();
    scanning_ = false;

    if (cancelRequested_) {
        emit scanFailed(QStringLiteral("Scan cancelled."));
        return;
    }

    if (status == KSaneCore::Interface::ErrorGeneral || capturedImage_.isNull()) {
        const QString err = message.isEmpty() ? QStringLiteral("Scanner returned an error.") : message;
        emit scanFailed(err);
        return;
    }

    emit statusMessage(QStringLiteral("Scan complete."));
    emit pageScanned(capturedImage_);
}

void KSaneCoreBackend::closeDeviceSafely() {
    if (deviceOpen_ && interface_) {
        interface_->closeDevice();
        deviceOpen_ = false;
    }
}

} // namespace scanapp
