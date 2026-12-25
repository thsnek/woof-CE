#include "VelqiIpc.h"

#include <QCoreApplication>
#include <QJsonObject>
#include <QStringList>
#include <cstdio>

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    QStringList args = app.arguments();
    args.removeFirst();

    auto sendSimple = [](const QString &type) {
        QJsonObject o;
        o[QStringLiteral("type")] = type;
        return Velqi::Ipc::send(o) ? 0 : 1;
    };

    if (args.contains(QStringLiteral("--toggle-launcher"))) return sendSimple(QStringLiteral("toggle_launcher"));
    if (args.contains(QStringLiteral("--toggle-quick")))    return sendSimple(QStringLiteral("toggle_quick"));
    if (args.contains(QStringLiteral("--toggle-notifs")))   return sendSimple(QStringLiteral("toggle_notifs"));
    if (args.contains(QStringLiteral("--reload-theme")))    return sendSimple(QStringLiteral("theme"));
    if (args.contains(QStringLiteral("--reload-desktop")))  return Velqi::Ipc::notifyDesktopChanged() ? 0 : 1;
    if (args.contains(QStringLiteral("--power-menu")))      return Velqi::Ipc::requestPowerMenu() ? 0 : 1;
    if (args.contains(QStringLiteral("--lock")))            return Velqi::Ipc::requestLock() ? 0 : 1;
    if (args.contains(QStringLiteral("--apps-changed")))    return Velqi::Ipc::notifyAppsChanged() ? 0 : 1;

    QString appName = QStringLiteral("Velqi OS");
    QString icon = QStringLiteral("bell");
    QStringList positional;
    for (int i = 0; i < args.size(); ++i) {
        if (args[i] == QStringLiteral("--app") && i + 1 < args.size()) appName = args[++i];
        else if (args[i] == QStringLiteral("--icon") && i + 1 < args.size()) icon = args[++i];
        else positional.append(args[i]);
    }
    if (positional.isEmpty()) {
        std::fprintf(stderr, "Usage: velqi-notify [--app NAME] [--icon ICON] <title> [body]\n");
        return 1;
    }
    return Velqi::Ipc::notify(appName, positional.value(0),
                              positional.size() > 1 ? positional.mid(1).join(' ') : QString(), icon) ? 0 : 1;
}
