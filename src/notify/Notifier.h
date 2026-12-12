#pragma once

#include <QObject>
#include <QString>

namespace scanapp {

class Notifier : public QObject {
    Q_OBJECT

public:
    explicit Notifier(QObject* parent = nullptr);

    void notifyInfo(const QString& summary, const QString& body);
    void notifyError(const QString& summary, const QString& body);

private:
    void sendNotification(const QString& summary, const QString& body, bool isError);
};

} // namespace scanapp
