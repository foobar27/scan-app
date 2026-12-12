#include "scanbd/EventWatcher.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QTimer>

namespace scanapp {

namespace {
constexpr int kPollIntervalMs = 1000;
} // namespace

EventWatcher::EventWatcher(std::filesystem::path eventsDir, QObject* parent)
    : QObject(parent)
    , eventsDir_(eventsDir.empty() ? defaultEventsDir() : std::move(eventsDir))
    , watcher_(new QFileSystemWatcher(this))
    , pollTimer_(new QTimer(this)) {
    connect(watcher_, &QFileSystemWatcher::directoryChanged, this, &EventWatcher::pollEvents);

    pollTimer_->setInterval(kPollIntervalMs);
    connect(pollTimer_, &QTimer::timeout, this, &EventWatcher::pollEvents);
}

std::filesystem::path EventWatcher::defaultEventsDir() {
    const QString envOverride = qEnvironmentVariable("SCAN_APP_EVENTS_DIR").trimmed();
    if (!envOverride.isEmpty()) {
        return std::filesystem::path(envOverride.toStdString());
    }
    return std::filesystem::path("/var/spool/scan-to-paperless/events");
}

std::optional<ButtonAction> EventWatcher::parseEventFilename(const QString& filename) {
    if (filename.isEmpty() || filename.startsWith(QChar('.'))) {
        return std::nullopt;
    }
    if (!filename.endsWith(QStringLiteral(".event"), Qt::CaseInsensitive)) {
        return std::nullopt;
    }

    // Strip ".event"
    const QString stem = filename.left(filename.size() - 6);
    const qsizetype lastDash = stem.lastIndexOf(QChar('-'));
    const QString token = (lastDash >= 0 ? stem.mid(lastDash + 1) : stem).toLower();

    if (token == QStringLiteral("auto")) {
        return ButtonAction::Auto;
    }
    if (token == QStringLiteral("pdf")) {
        return ButtonAction::Pdf;
    }
    if (token == QStringLiteral("finish")) {
        return ButtonAction::Finish;
    }
    return std::nullopt;
}

void EventWatcher::start() {
    ensureWatchRegistered();
    pollTimer_->start();
    pollEvents();
}

void EventWatcher::ensureWatchRegistered() {
    const QString dirStr = QString::fromStdString(eventsDir_.string());
    if (!QDir(dirStr).exists()) {
        dirWatched_ = false;
        return;
    }
    if (!dirWatched_ || !watcher_->directories().contains(dirStr)) {
        dirWatched_ = watcher_->addPath(dirStr);
    }
}

void EventWatcher::pollEvents() {
    ensureWatchRegistered();

    const QString dirStr = QString::fromStdString(eventsDir_.string());
    QDir dir(dirStr);
    if (!dir.exists()) {
        return;
    }

    const QFileInfoList entries =
        dir.entryInfoList({QStringLiteral("*.event")}, QDir::Files | QDir::Readable, QDir::Name);

    for (const QFileInfo& info : entries) {
        const auto action = parseEventFilename(info.fileName());
        // Always delete recognized (or stale .event) files after claiming so they are never reprocessed.
        if (!QFile::remove(info.absoluteFilePath())) {
            continue;
        }
        if (action.has_value()) {
            emit buttonPressed(*action);
        }
    }
}

} // namespace scanapp
