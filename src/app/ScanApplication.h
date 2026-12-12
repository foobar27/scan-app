#pragma once

#include <QObject>
#include <QString>

class QLocalServer;
class QSystemTrayIcon;

namespace scanapp {

class EventWatcher;
class JobList;
class MainWindow;
class Notifier;
class OcrService;
class PdfaPipeline;
class ScannerBackend;
class WebDavUploader;

class ScanApplication : public QObject {
    Q_OBJECT

public:
    explicit ScanApplication(QObject* parent = nullptr);
    ~ScanApplication() override;

    // Returns true if another instance was already running and has been asked to raise.
    bool notifyExistingInstanceIfRunning();

    bool start(bool backgroundMode);

private slots:
    void onIncomingInstanceConnection();
    void onQuitRequested();

private:
    QString localServerName() const;
    void setupTrayIcon();

    QLocalServer* server_ = nullptr;
    QSystemTrayIcon* tray_ = nullptr;
    ScannerBackend* scanner_ = nullptr;
    OcrService* ocrService_ = nullptr;
    PdfaPipeline* pdfaPipeline_ = nullptr;
    WebDavUploader* uploader_ = nullptr;
    Notifier* notifier_ = nullptr;
    JobList* jobList_ = nullptr;
    EventWatcher* eventWatcher_ = nullptr;
    MainWindow* window_ = nullptr;
    bool quitWhenIdle_ = false;
};

} // namespace scanapp
