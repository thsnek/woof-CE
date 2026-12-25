#pragma once

#include <QList>
#include <QString>
#include <QWidget>
#include <cstdint>

namespace Velqi {

struct XWindowInfo {
    uint64_t wid = 0;
    QString title;
    QString wmClass;
    bool active = false;
    bool minimized = false;
};

class X11Helper {
public:
    static void setDesktopWindow(QWidget *w);
    static void setDockWindow(QWidget *w, int bottomStrut, int xStart, int xEnd);
    static void subscribeRootWindowEvents();
    static bool isWindowListPropertyEvent(const QByteArray &eventType, void *message);
    static QList<XWindowInfo> listWindows();
    static void activateOrToggleWindow(uint64_t wid, bool currentlyActive);
};

} // namespace Velqi
