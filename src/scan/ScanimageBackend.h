#pragma once

#include "scan/ScannerBackend.h"

#include <QProcess>
#include <optional>

namespace scanapp {

class ScanimageBackend : public ScannerBackend {
    Q_OBJECT

public:
    explicit ScanimageBackend(QObject* parent = nullptr);
    ~ScanimageBackend() override;

    QString backendName() const override { return QStringLiteral("scanimage"); }
    QString cachedDeviceName() const override { return cachedDevice_; }
    bool isBusy() const override { return scanning_ || discovering_; }

    void scanPage(const ScanSettings& settings) override;
    void cancelScan() override;
    void refreshDevices() override;

private slots:
    void onScanFinished(int exitCode, QProcess::ExitStatus exitStatus);
    void onDiscoveryFinished(int exitCode, QProcess::ExitStatus exitStatus);

private:
    void startScanProcess();
    void startDiscovery(bool retryScanAfter);
    static QStringList parseScanimageDevices(const QString& output);

    QProcess* scanProc_ = nullptr;
    QProcess* discoverProc_ = nullptr;
    QString cachedDevice_;
    bool scanning_ = false;
    bool discovering_ = false;
    bool retriedDiscoveryForCurrentScan_ = false;
    bool retryScanAfterDiscovery_ = false;
    bool cancelRequested_ = false;
    std::optional<ScanSettings> activeSettings_;
};

} // namespace scanapp
