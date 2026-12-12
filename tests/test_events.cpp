#include "scanbd/EventWatcher.h"

#include <QDir>
#include <QFile>
#include <QProcess>
#include <QProcessEnvironment>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest/QtTest>

#include <filesystem>

Q_DECLARE_METATYPE(scanapp::ButtonAction)

namespace {

void touchFile(const std::filesystem::path& path) {
    QFile f(QString::fromStdString(path.string()));
    QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
    f.write("action=test\n");
    f.close();
}

class EventTests : public QObject {
    Q_OBJECT

private slots:
    void parseEventFilenames() {
        QCOMPARE(scanapp::EventWatcher::parseEventFilename(QStringLiteral("1765540000-123-pdf.event")),
                 std::optional<scanapp::ButtonAction>{scanapp::ButtonAction::Pdf});
        QCOMPARE(scanapp::EventWatcher::parseEventFilename(QStringLiteral("1765540001-124-auto.event")),
                 std::optional<scanapp::ButtonAction>{scanapp::ButtonAction::Auto});
        QCOMPARE(scanapp::EventWatcher::parseEventFilename(QStringLiteral("1765540002-125-finish.event")),
                 std::optional<scanapp::ButtonAction>{scanapp::ButtonAction::Finish});
        QCOMPARE(scanapp::EventWatcher::parseEventFilename(QStringLiteral("pdf.event")),
                 std::optional<scanapp::ButtonAction>{scanapp::ButtonAction::Pdf});

        QVERIFY(!scanapp::EventWatcher::parseEventFilename(QStringLiteral("1765540000-123-copy.event")).has_value());
        QVERIFY(!scanapp::EventWatcher::parseEventFilename(QStringLiteral("1765540000-123-send.event")).has_value());
        QVERIFY(!scanapp::EventWatcher::parseEventFilename(QStringLiteral(".1765540000-123-pdf.tmp")).has_value());
        QVERIFY(!scanapp::EventWatcher::parseEventFilename(QStringLiteral(".hidden-pdf.event")).has_value());
        QVERIFY(!scanapp::EventWatcher::parseEventFilename(QStringLiteral("readme.txt")).has_value());
    }

    void watcherProcessesAndDeletesEventsInOrder() {
        qRegisterMetaType<scanapp::ButtonAction>("scanapp::ButtonAction");

        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const std::filesystem::path eventsDir(dir.path().toStdString());

        scanapp::EventWatcher watcher(eventsDir);
        QSignalSpy spy(&watcher, &scanapp::EventWatcher::buttonPressed);
        watcher.start();

        touchFile(eventsDir / "100-1-pdf.event");
        touchFile(eventsDir / "101-2-auto.event");
        touchFile(eventsDir / "102-3-finish.event");

        QVERIFY(QTest::qWaitFor([&]() { return spy.count() == 3; }, 3000));
        QCOMPARE(spy.at(0).at(0).value<scanapp::ButtonAction>(), scanapp::ButtonAction::Pdf);
        QCOMPARE(spy.at(1).at(0).value<scanapp::ButtonAction>(), scanapp::ButtonAction::Auto);
        QCOMPARE(spy.at(2).at(0).value<scanapp::ButtonAction>(), scanapp::ButtonAction::Finish);

        QVERIFY(!std::filesystem::exists(eventsDir / "100-1-pdf.event"));
        QVERIFY(!std::filesystem::exists(eventsDir / "101-2-auto.event"));
        QVERIFY(!std::filesystem::exists(eventsDir / "102-3-finish.event"));
    }

    void scanActionScriptWritesAndDebounces() {
        const QString scriptPath = QStringLiteral(SCAN_APP_SOURCE_DIR "/packaging/scan-action.sh");
        QVERIFY(QFile::exists(scriptPath));

        QTemporaryDir dir;
        QVERIFY(dir.isValid());

        auto runScript = [&](const QString& action) {
            QProcess proc;
            QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
            env.insert(QStringLiteral("SCAN_APP_EVENTS_DIR"), dir.path());
            env.insert(QStringLiteral("SCANBD_ACTION"), action);
            proc.setProcessEnvironment(env);
            proc.start(QStringLiteral("/usr/bin/bash"), {scriptPath});
            QVERIFY(proc.waitForFinished(5000));
            QCOMPARE(proc.exitCode(), 0);
        };

        // Ignored actions produce no files.
        runScript(QStringLiteral("copy"));
        runScript(QStringLiteral("send"));
        QCOMPARE(QDir(dir.path()).entryList({QStringLiteral("*.event")}, QDir::Files).size(), 0);

        // First valid action produces one event file.
        runScript(QStringLiteral("pdf"));
        const QStringList afterFirst = QDir(dir.path()).entryList({QStringLiteral("*.event")}, QDir::Files);
        QCOMPARE(afterFirst.size(), 1);
        QCOMPARE(scanapp::EventWatcher::parseEventFilename(afterFirst.first()),
                 std::optional<scanapp::ButtonAction>{scanapp::ButtonAction::Pdf});

        // Immediate second press within 1s is debounced.
        runScript(QStringLiteral("auto"));
        QCOMPARE(QDir(dir.path()).entryList({QStringLiteral("*.event")}, QDir::Files).size(), 1);
    }
};

} // namespace

int runEventTests(int argc, char** argv) {
    EventTests tests;
    return QTest::qExec(&tests, argc, argv);
}

#include "test_events.moc"
