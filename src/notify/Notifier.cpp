#include "notify/Notifier.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCall>
#include <QStringList>
#include <QVariantMap>

namespace scanapp {

Notifier::Notifier(QObject* parent)
    : QObject(parent) {}

void Notifier::notifyInfo(const QString& summary, const QString& body) {
    sendNotification(summary, body, false);
}

void Notifier::notifyError(const QString& summary, const QString& body) {
    sendNotification(summary, body, true);
}

void Notifier::sendNotification(const QString& summary, const QString& body, bool isError) {
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        return;
    }

    QDBusMessage msg = QDBusMessage::createMethodCall(
        QStringLiteral("org.freedesktop.Notifications"),
        QStringLiteral("/org/freedesktop/Notifications"),
        QStringLiteral("org.freedesktop.Notifications"),
        QStringLiteral("Notify"));

    QVariantMap hints;
    hints.insert(QStringLiteral("urgency"), QVariant::fromValue<uchar>(isError ? 2 : 1));

    msg << QStringLiteral("Scan App") // app_name
        << static_cast<quint32>(0)    // replaces_id
        << QStringLiteral("scanner")  // app_icon
        << summary                    // summary
        << body                       // body
        << QStringList{}              // actions
        << hints                      // hints
        << static_cast<qint32>(-1);   // expire_timeout

    bus.asyncCall(msg);
}

} // namespace scanapp
