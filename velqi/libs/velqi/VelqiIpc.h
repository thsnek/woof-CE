#pragma once

#include <QJsonObject>
#include <QLocalServer>
#include <QObject>
#include <QString>

namespace Velqi {

class Ipc {
public:
    static QString socketName();
    static bool send(const QJsonObject &msg);
    static bool notify(const QString &app, const QString &title, const QString &body, const QString &icon = QString());
    static bool requestLock();
    static bool requestPowerMenu();
    static bool notifyAppsChanged();
    static bool notifyPerformanceChanged();
    static bool notifyDesktopChanged();
};

class IpcServer : public QObject {
    Q_OBJECT
public:
    explicit IpcServer(QObject *parent = nullptr);
    bool start();

signals:
    void messageReceived(const QJsonObject &msg);

private:
    QLocalServer m_server;
};

} // namespace Velqi
