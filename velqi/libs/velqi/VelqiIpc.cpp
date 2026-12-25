#include "VelqiIpc.h"

#include <QFile>
#include <QJsonDocument>
#include <QLocalSocket>

namespace Velqi {

QString Ipc::socketName() {
    return QStringLiteral("/tmp/velqi-shell.sock");
}

bool Ipc::send(const QJsonObject &msg) {
    QLocalSocket sock;
    sock.connectToServer(socketName());
    if (!sock.waitForConnected(250))
        return false;
    QByteArray payload = QJsonDocument(msg).toJson(QJsonDocument::Compact);
    payload.append('\n');
    sock.write(payload);
    sock.flush();
    sock.waitForBytesWritten(250);
    sock.disconnectFromServer();
    return true;
}

bool Ipc::notify(const QString &app, const QString &title, const QString &body, const QString &icon) {
    QJsonObject o;
    o[QStringLiteral("type")] = QStringLiteral("notify");
    o[QStringLiteral("app")] = app;
    o[QStringLiteral("title")] = title;
    o[QStringLiteral("body")] = body;
    o[QStringLiteral("icon")] = icon;
    return send(o);
}

bool Ipc::requestLock() {
    QJsonObject o;
    o[QStringLiteral("type")] = QStringLiteral("lock");
    return send(o);
}

bool Ipc::requestPowerMenu() {
    QJsonObject o;
    o[QStringLiteral("type")] = QStringLiteral("power_menu");
    return send(o);
}

bool Ipc::notifyAppsChanged() {
    QJsonObject o;
    o[QStringLiteral("type")] = QStringLiteral("apps_changed");
    return send(o);
}

bool Ipc::notifyPerformanceChanged() {
    QJsonObject o;
    o[QStringLiteral("type")] = QStringLiteral("performance");
    return send(o);
}

bool Ipc::notifyDesktopChanged() {
    QJsonObject o;
    o[QStringLiteral("type")] = QStringLiteral("desktop");
    return send(o);
}

IpcServer::IpcServer(QObject *parent) : QObject(parent) {
    connect(&m_server, &QLocalServer::newConnection, this, [this]() {
        while (QLocalSocket *client = m_server.nextPendingConnection()) {
            connect(client, &QLocalSocket::readyRead, this, [this, client]() {
                const QByteArray data = client->readAll();
                for (const QByteArray &line : data.split('\n')) {
                    if (line.trimmed().isEmpty()) continue;
                    QJsonParseError err;
                    QJsonDocument doc = QJsonDocument::fromJson(line, &err);
                    if (err.error == QJsonParseError::NoError && doc.isObject())
                        emit messageReceived(doc.object());
                }
            });
            connect(client, &QLocalSocket::disconnected, client, &QObject::deleteLater);
        }
    });
}

bool IpcServer::start() {
    QLocalServer::removeServer(Ipc::socketName());
    QFile::remove(Ipc::socketName());
    return m_server.listen(Ipc::socketName());
}

} // namespace Velqi
