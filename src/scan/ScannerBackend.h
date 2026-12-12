#pragma once

#include <QImage>
#include <QObject>
#include <QString>
#include <QStringList>

namespace scanapp {

enum class ColorMode {
    Color,
    Grayscale,
};

struct ScanSettings {
    ColorMode colorMode = ColorMode::Color;
    int dpi = 300;
    double widthMm = 216.0;
    double heightMm = 297.0;
};

class ScannerBackend : public QObject {
    Q_OBJECT

public:
    explicit ScannerBackend(QObject* parent = nullptr);
    ~ScannerBackend() override = default;

    virtual QString backendName() const = 0;
    virtual QString cachedDeviceName() const = 0;
    virtual bool isBusy() const = 0;

    virtual void scanPage(const ScanSettings& settings) = 0;
    virtual void cancelScan() = 0;
    virtual void refreshDevices() = 0;

    static QString loadCachedDeviceName();
    static void saveCachedDeviceName(const QString& deviceName);
    static QString selectPreferredDevice(const QStringList& devices);

signals:
    void scanStarted();
    void scanProgress(int percent);
    void pageScanned(const QImage& image);
    void scanFailed(const QString& errorMessage);
    void devicesRefreshed(const QString& selectedDevice, const QStringList& allDevices);
    void statusMessage(const QString& message);
};

ScannerBackend* createScannerBackend(QObject* parent = nullptr);

} // namespace scanapp
