#pragma once

#include "scan/ScannerBackend.h"

#include <KSaneCore/Interface>

#include <QImage>
#include <optional>

namespace scanapp {

class KSaneCoreBackend : public ScannerBackend {
    Q_OBJECT

public:
    explicit KSaneCoreBackend(QObject* parent = nullptr);
    ~KSaneCoreBackend() override;

    QString backendName() const override { return QStringLiteral("KSaneCore"); }
    QString cachedDeviceName() const override { return cachedDevice_; }
    bool isBusy() const override { return scanning_ || discovering_; }

    void scanPage(const ScanSettings& settings) override;
    void cancelScan() override;
    void refreshDevices() override;

private slots:
    void onAvailableDevices(const QList<KSaneCore::DeviceInformation*>& devices);
    void onScannedImageReady(const QImage& image);
    void onScanProgress(int percent);
    void onScanFinished(KSaneCore::Interface::ScanStatus status, const QString& message);

private:
    KSaneCore::Interface* ensureInterface();
    void beginOpenAndScan();
    bool applyOptions(const ScanSettings& settings);
    void closeDeviceSafely();
    void startDiscovery(bool retryScanAfter);

    KSaneCore::Interface* interface_ = nullptr;
    QString cachedDevice_;
    bool scanning_ = false;
    bool discovering_ = false;
    bool deviceOpen_ = false;
    bool retriedDiscoveryForCurrentScan_ = false;
    bool retryScanAfterDiscovery_ = false;
    bool cancelRequested_ = false;
    std::optional<ScanSettings> activeSettings_;
    QImage capturedImage_;
};

} // namespace scanapp
