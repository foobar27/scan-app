#include "app/ScanApplication.h"

#include <QApplication>
#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QIcon>

int main(int argc, char* argv[]) {
    // Force libsane to use /etc/sane.d (local net backend) so we never open
    // the USB pixma device directly while scanbd owns it.
    qputenv("SANE_CONFIG_DIR", "/etc/sane.d");

    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("scan-app"));
    app.setApplicationDisplayName(QStringLiteral("Scan App"));
    app.setOrganizationName(QStringLiteral("scan-app"));
    app.setApplicationVersion(QStringLiteral("0.1.0"));
    app.setWindowIcon(QIcon::fromTheme(QStringLiteral("scanner")));

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("Letter scanner for Canon LiDE 400 with OCR and WebDAV upload."));
    parser.addHelpOption();
    parser.addVersionOption();

    QCommandLineOption backgroundOpt(
        QStringList{QStringLiteral("b"), QStringLiteral("background")},
        QStringLiteral("Start minimized in the system tray."));
    parser.addOption(backgroundOpt);
    parser.process(app);

    scanapp::ScanApplication scanApp;
    if (scanApp.notifyExistingInstanceIfRunning()) {
        return 0;
    }

    if (!scanApp.start(parser.isSet(backgroundOpt))) {
        return 1;
    }

    return app.exec();
}
