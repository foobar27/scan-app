#include "app/ScanApplication.h"

#include "jobs/JobList.h"
#include "notify/Notifier.h"
#include "ocr/OcrService.h"
#include "pdf/PdfaPipeline.h"
#include "scan/ScannerBackend.h"
#include "scanbd/EventWatcher.h"
#include "ui/MainWindow.h"
#include "upload/WebDavUploader.h"

#include <QApplication>
#include <QDateTime>
#include <QDir>
#include <QIcon>
#include <QLocalServer>
#include <QLocalSocket>
#include <QMenu>
#include <QStandardPaths>
#include <QStyle>
#include <QSystemTrayIcon>

#include <filesystem>
#include <unistd.h>

namespace scanapp {

ScanApplication::ScanApplication(QObject* parent)
    : QObject(parent) {}

ScanApplication::~ScanApplication() {
    if (server_) {
        server_->close();
    }
}

QString ScanApplication::localServerName() const {
    return QStringLiteral("scan-app-instance-%1").arg(static_cast<qulonglong>(::getuid()));
}

bool ScanApplication::notifyExistingInstanceIfRunning() {
    QLocalSocket socket;
    socket.connectToServer(localServerName());
    if (!socket.waitForConnected(250)) {
        return false;
    }
    socket.write("RAISE\n");
    socket.flush();
    socket.waitForBytesWritten(250);
    socket.disconnectFromServer();
    return true;
}

bool ScanApplication::start(bool backgroundMode) {
    qApp->setQuitOnLastWindowClosed(false);

    server_ = new QLocalServer(this);
    const QString name = localServerName();
    QLocalServer::removeServer(name);
    if (!server_->listen(name)) {
        // Non-fatal if socket cannot be bound, continue running.
    } else {
        connect(server_, &QLocalServer::newConnection,
                this, &ScanApplication::onIncomingInstanceConnection);
    }

    const QString cacheRoot = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    const QString sessionStamp = QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss"))
                                 + QStringLiteral("-%1").arg(QCoreApplication::applicationPid());
    const std::filesystem::path sessionDir =
        std::filesystem::path(cacheRoot.toStdString()) / "sessions" / sessionStamp.toStdString();

    scanner_ = createScannerBackend(this);
    ocrService_ = new OcrService(sessionDir / "ocr", 4, this);
    pdfaPipeline_ = new PdfaPipeline(this);
    uploader_ = new WebDavUploader({}, this);
    notifier_ = new Notifier(this);
    jobList_ = new JobList(ocrService_, pdfaPipeline_, uploader_, notifier_, sessionDir / "pdf", {}, this);
    jobList_->loadExistingFailedPdfs();

    connect(jobList_, &JobList::allActiveJobsFinished, this, [this]() {
        if (quitWhenIdle_) {
            if (window_) {
                window_->setAllowClose(true);
                window_->close();
            }
            qApp->quit();
        }
    });

    window_ = new MainWindow(scanner_, ocrService_, pdfaPipeline_, jobList_, sessionDir);
    connect(window_, &MainWindow::quitRequested, this, &ScanApplication::onQuitRequested);

    eventWatcher_ = new EventWatcher({}, this);
    connect(eventWatcher_, &EventWatcher::buttonPressed, this, [this](ButtonAction action) {
        if (!window_) {
            return;
        }
        switch (action) {
        case ButtonAction::Pdf:
            window_->presentWindow();
            window_->requestAppendScan(false);
            break;
        case ButtonAction::Auto:
            window_->presentWindow();
            window_->requestAppendScan(true);
            break;
        case ButtonAction::Finish:
            window_->presentWindow();
            break;
        }
    });
    eventWatcher_->start();

    setupTrayIcon();

    if (!backgroundMode) {
        window_->presentWindow();
    }

    return true;
}

void ScanApplication::setupTrayIcon() {
    if (!QSystemTrayIcon::isSystemTrayAvailable()) {
        return;
    }

    QIcon icon = QIcon::fromTheme(QStringLiteral("scanner"));
    if (icon.isNull()) {
        icon = qApp->style()->standardIcon(QStyle::SP_DriveHDIcon);
    }

    tray_ = new QSystemTrayIcon(icon, this);
    tray_->setToolTip(QStringLiteral("Scan App"));

    auto* menu = new QMenu();
    QAction* showAction = menu->addAction(QStringLiteral("Open Scan App"));
    connect(showAction, &QAction::triggered, this, [this]() {
        if (window_) {
            window_->presentWindow();
        }
    });

    QAction* scanAction = menu->addAction(QStringLiteral("Scan Page"));
    connect(scanAction, &QAction::triggered, this, [this]() {
        if (window_) {
            window_->presentWindow();
            window_->requestAppendScan(false);
        }
    });

    menu->addSeparator();

    QAction* quitAction = menu->addAction(QStringLiteral("Quit"));
    connect(quitAction, &QAction::triggered, this, &ScanApplication::onQuitRequested);

    tray_->setContextMenu(menu);
    connect(tray_, &QSystemTrayIcon::activated, this, [this](QSystemTrayIcon::ActivationReason reason) {
        if (reason == QSystemTrayIcon::Trigger || reason == QSystemTrayIcon::DoubleClick) {
            if (window_) {
                window_->presentWindow();
            }
        }
    });

    tray_->show();
}

void ScanApplication::onIncomingInstanceConnection() {
    while (QLocalSocket* client = server_->nextPendingConnection()) {
        connect(client, &QLocalSocket::readyRead, this, [this, client]() {
            const QByteArray payload = client->readAll();
            if (payload.contains("RAISE") && window_) {
                window_->presentWindow();
            }
        });
        connect(client, &QLocalSocket::disconnected, client, &QObject::deleteLater);
    }
}

void ScanApplication::onQuitRequested() {
    if (jobList_ && jobList_->hasActiveJobs()) {
        quitWhenIdle_ = true;
        if (window_) {
            window_->hide();
        }
        if (notifier_) {
            notifier_->notifyInfo(QStringLiteral("Scan App"),
                                  QStringLiteral("Finishing in-flight OCR/upload jobs in the tray before exiting."));
        }
        return;
    }

    if (window_) {
        window_->setAllowClose(true);
        window_->close();
    }
    qApp->quit();
}

} // namespace scanapp
