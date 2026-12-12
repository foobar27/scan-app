#pragma once

#include <QObject>
#include <QString>

#include <filesystem>
#include <optional>

class QFileSystemWatcher;
class QTimer;

namespace scanapp {

enum class ButtonAction {
    Auto,
    Pdf,
    Finish,
};

class EventWatcher : public QObject {
    Q_OBJECT

public:
    explicit EventWatcher(std::filesystem::path eventsDir = {},
                          QObject* parent = nullptr);

    void start();
    const std::filesystem::path& eventsDir() const noexcept { return eventsDir_; }

    static std::filesystem::path defaultEventsDir();
    static std::optional<ButtonAction> parseEventFilename(const QString& filename);

signals:
    void buttonPressed(scanapp::ButtonAction action);

private slots:
    void pollEvents();

private:
    void ensureWatchRegistered();

    std::filesystem::path eventsDir_;
    QFileSystemWatcher* watcher_ = nullptr;
    QTimer* pollTimer_ = nullptr;
    bool dirWatched_ = false;
};

} // namespace scanapp
