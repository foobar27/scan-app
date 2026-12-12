#pragma once

#include "scan/ScannerBackend.h"

#include <QTimer>

namespace scanapp {

class FakeScannerBackend : public ScannerBackend {
    Q_OBJECT

public:
    explicit FakeScannerBackend(QObject* parent = nullptr);

    QString backendName() const override { return QStringLiteral("FakeScanner"); }
    QString cachedDeviceName() const override { return QStringLiteral("fake:net:localhost:pixma:04a91912"); }
    bool isBusy() const override { return busy_; }

    void scanPage(const ScanSettings& settings) override;
    void cancelScan() override;
    void refreshDevices() override;

private:
    QImage generateFakePage(const ScanSettings& settings, int sequenceNumber) const;

    QTimer* timer_ = nullptr;
    bool busy_ = false;
    int sequence_ = 0;
    ScanSettings activeSettings_;
};

} // namespace scanapp
