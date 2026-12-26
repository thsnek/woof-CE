#include "X11Helper.h"

#include <QX11Info>
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <cstring>

namespace Velqi {

namespace {

struct CachedAtoms {
    Display *dpy = nullptr;
    Atom netWmWindowType = 0;
    Atom netWmWindowTypeDesktop = 0;
    Atom netWmWindowTypeDock = 0;
    Atom netWmState = 0;
    Atom netWmStateBelow = 0;
    Atom netWmStateAbove = 0;
    Atom netWmStateSkipTaskbar = 0;
    Atom netWmStateSkipPager = 0;
    Atom netWmStateHidden = 0;
    Atom netWmStrutPartial = 0;
    Atom netWmStrut = 0;
    Atom netWmName = 0;
    Atom utf8String = 0;
    Atom netActiveWindow = 0;
    Atom netClientList = 0;
    Atom netNumberOfDesktops = 0;
    Atom netCurrentDesktop = 0;

    void init(Display *d) {
        if (dpy == d && dpy != nullptr) return;
        dpy = d;
        netWmWindowType        = XInternAtom(d, "_NET_WM_WINDOW_TYPE", False);
        netWmWindowTypeDesktop = XInternAtom(d, "_NET_WM_WINDOW_TYPE_DESKTOP", False);
        netWmWindowTypeDock    = XInternAtom(d, "_NET_WM_WINDOW_TYPE_DOCK", False);
        netWmState             = XInternAtom(d, "_NET_WM_STATE", False);
        netWmStateBelow        = XInternAtom(d, "_NET_WM_STATE_BELOW", False);
        netWmStateAbove        = XInternAtom(d, "_NET_WM_STATE_ABOVE", False);
        netWmStateSkipTaskbar  = XInternAtom(d, "_NET_WM_STATE_SKIP_TASKBAR", False);
        netWmStateSkipPager    = XInternAtom(d, "_NET_WM_STATE_SKIP_PAGER", False);
        netWmStateHidden       = XInternAtom(d, "_NET_WM_STATE_HIDDEN", False);
        netWmStrutPartial      = XInternAtom(d, "_NET_WM_STRUT_PARTIAL", False);
        netWmStrut             = XInternAtom(d, "_NET_WM_STRUT", False);
        netWmName              = XInternAtom(d, "_NET_WM_NAME", False);
        utf8String             = XInternAtom(d, "UTF8_STRING", False);
        netActiveWindow        = XInternAtom(d, "_NET_ACTIVE_WINDOW", False);
        netClientList          = XInternAtom(d, "_NET_CLIENT_LIST", False);
        netNumberOfDesktops    = XInternAtom(d, "_NET_NUMBER_OF_DESKTOPS", False);
        netCurrentDesktop      = XInternAtom(d, "_NET_CURRENT_DESKTOP", False);
    }
};

CachedAtoms &atoms(Display *d) {
    static CachedAtoms a;
    a.init(d);
    return a;
}

// Minimal XCB PropertyNotify layout (avoid requiring libxcb-dev header explicitly)
struct XcbPropertyNotifyMinimal {
    uint8_t response_type;
    uint8_t pad0;
    uint16_t sequence;
    uint32_t window;
    uint32_t atom;
    uint32_t time;
    uint8_t state;
};

} // namespace

void X11Helper::subscribeRootWindowEvents() {
    if (!QX11Info::isPlatformX11()) return;
    Display *dpy = QX11Info::display();
    Window root = QX11Info::appRootWindow();
    atoms(dpy);
    XWindowAttributes attrs{};
    if (XGetWindowAttributes(dpy, root, &attrs)) {
        XSelectInput(dpy, root, attrs.your_event_mask | PropertyChangeMask);
        XFlush(dpy);
    }
}

bool X11Helper::isWindowListPropertyEvent(const QByteArray &eventType, void *message) {
    if (!message || eventType != "xcb_generic_event_t" || !QX11Info::isPlatformX11())
        return false;
    auto *ev = static_cast<const XcbPropertyNotifyMinimal *>(message);
    if ((ev->response_type & ~0x80u) != 28u) // XCB_PROPERTY_NOTIFY == 28
        return false;
    const auto &a = atoms(QX11Info::display());
    return (ev->atom == static_cast<uint32_t>(a.netClientList) ||
            ev->atom == static_cast<uint32_t>(a.netActiveWindow) ||
            ev->atom == static_cast<uint32_t>(a.netCurrentDesktop) ||
            ev->atom == static_cast<uint32_t>(a.netNumberOfDesktops));
}

void X11Helper::setDesktopWindow(QWidget *w) {
    if (!w || !QX11Info::isPlatformX11()) return;
    Display *dpy = QX11Info::display();
    const auto &a = atoms(dpy);
    Window win = static_cast<Window>(w->winId());
    Atom desktop = a.netWmWindowTypeDesktop;
    XChangeProperty(dpy, win, a.netWmWindowType, XA_ATOM, 32, PropModeReplace,
                    reinterpret_cast<unsigned char *>(&desktop), 1);

    Atom states[3] = { a.netWmStateBelow, a.netWmStateSkipTaskbar, a.netWmStateSkipPager };
    XChangeProperty(dpy, win, a.netWmState, XA_ATOM, 32, PropModeReplace,
                    reinterpret_cast<unsigned char *>(states), 3);
    XFlush(dpy);
}

void X11Helper::setDockWindow(QWidget *w, int strutSize, int xStart, int xEnd, bool topEdge) {
    if (!w || !QX11Info::isPlatformX11()) return;
    Display *dpy = QX11Info::display();
    const auto &a = atoms(dpy);
    Window win = static_cast<Window>(w->winId());

    Atom dock = a.netWmWindowTypeDock;
    XChangeProperty(dpy, win, a.netWmWindowType, XA_ATOM, 32, PropModeReplace,
                    reinterpret_cast<unsigned char *>(&dock), 1);

    unsigned long allDesktops = 0xffffffffUL;
    XChangeProperty(dpy, win, XInternAtom(dpy, "_NET_WM_DESKTOP", False), XA_CARDINAL, 32,
                    PropModeReplace, reinterpret_cast<unsigned char *>(&allDesktops), 1);
    Atom states[3] = { a.netWmStateAbove, a.netWmStateSkipTaskbar, a.netWmStateSkipPager };
    XChangeProperty(dpy, win, a.netWmState, XA_ATOM, 32, PropModeReplace,
                    reinterpret_cast<unsigned char *>(states), 3);

    unsigned long strut[12] = {0};
    unsigned long simpleStrut[4] = {0, 0, 0, 0};
    if (topEdge) {
        strut[2] = static_cast<unsigned long>(strutSize);
        strut[8] = static_cast<unsigned long>(xStart);
        strut[9] = static_cast<unsigned long>(xEnd);
        simpleStrut[2] = static_cast<unsigned long>(strutSize);
    } else {
        strut[3] = static_cast<unsigned long>(strutSize);
        strut[10] = static_cast<unsigned long>(xStart);
        strut[11] = static_cast<unsigned long>(xEnd);
        simpleStrut[3] = static_cast<unsigned long>(strutSize);
    }
    XChangeProperty(dpy, win, a.netWmStrutPartial, XA_CARDINAL, 32, PropModeReplace,
                    reinterpret_cast<unsigned char *>(strut), 12);
    XChangeProperty(dpy, win, a.netWmStrut, XA_CARDINAL, 32, PropModeReplace,
                    reinterpret_cast<unsigned char *>(simpleStrut), 4);
    XFlush(dpy);
}

static bool hasAtomInProp(Display *dpy, Window win, Atom prop, Atom needle) {
    Atom actualType;
    int actualFormat;
    unsigned long nItems = 0, bytesAfter = 0;
    unsigned char *data = nullptr;
    bool found = false;
    if (XGetWindowProperty(dpy, win, prop, 0, 64, False, XA_ATOM,
                           &actualType, &actualFormat, &nItems, &bytesAfter, &data) == Success && data) {
        auto *at = reinterpret_cast<Atom *>(data);
        for (unsigned long i = 0; i < nItems; ++i) {
            if (at[i] == needle) {
                found = true;
                break;
            }
        }
        XFree(data);
    }
    return found;
}

static QString windowTitle(Display *dpy, const CachedAtoms &a, Window win) {
    Atom actualType;
    int actualFormat;
    unsigned long nItems = 0, bytesAfter = 0;
    unsigned char *data = nullptr;
    QString title;
    if (XGetWindowProperty(dpy, win, a.netWmName, 0, 256, False, a.utf8String,
                           &actualType, &actualFormat, &nItems, &bytesAfter, &data) == Success && data) {
        title = QString::fromUtf8(reinterpret_cast<const char *>(data));
        XFree(data);
    }
    if (title.isEmpty()) {
        char *name = nullptr;
        if (XFetchName(dpy, win, &name) && name) {
            title = QString::fromLocal8Bit(name);
            XFree(name);
        }
    }
    return title;
}

QList<XWindowInfo> X11Helper::listWindows() {
    QList<XWindowInfo> out;
    if (!QX11Info::isPlatformX11()) return out;
    Display *dpy = QX11Info::display();
    Window root = QX11Info::appRootWindow();
    const auto &a = atoms(dpy);

    Window activeWin = 0;
    {
        Atom actualType;
        int actualFormat;
        unsigned long nItems = 0, bytesAfter = 0;
        unsigned char *data = nullptr;
        if (XGetWindowProperty(dpy, root, a.netActiveWindow, 0, 1, False, XA_WINDOW,
                               &actualType, &actualFormat, &nItems, &bytesAfter, &data) == Success && data) {
            if (nItems > 0)
                activeWin = *reinterpret_cast<Window *>(data);
            XFree(data);
        }
    }

    Atom actualType;
    int actualFormat;
    unsigned long nItems = 0, bytesAfter = 0;
    unsigned char *data = nullptr;
    if (XGetWindowProperty(dpy, root, a.netClientList, 0, 256, False, XA_WINDOW,
                           &actualType, &actualFormat, &nItems, &bytesAfter, &data) == Success && data) {
        auto *wins = reinterpret_cast<Window *>(data);
        out.reserve(int(nItems));
        for (unsigned long i = 0; i < nItems; ++i) {
            Window w = wins[i];
            if (hasAtomInProp(dpy, w, a.netWmState, a.netWmStateSkipTaskbar)) continue;
            if (hasAtomInProp(dpy, w, a.netWmWindowType, a.netWmWindowTypeDock)) continue;
            if (hasAtomInProp(dpy, w, a.netWmWindowType, a.netWmWindowTypeDesktop)) continue;

            XWindowInfo info;
            info.wid = static_cast<uint64_t>(w);
            info.title = windowTitle(dpy, a, w);
            info.active = (w == activeWin);
            info.minimized = hasAtomInProp(dpy, w, a.netWmState, a.netWmStateHidden);

            XClassHint ch{};
            if (XGetClassHint(dpy, w, &ch)) {
                if (ch.res_name) {
                    info.wmClass = QString::fromLocal8Bit(ch.res_name);
                    XFree(ch.res_name);
                }
                if (ch.res_class) XFree(ch.res_class);
            }
            if (info.wmClass == QStringLiteral("velqi-shell") ||
                info.wmClass == QStringLiteral("velqi-lock")) {
                continue;
            }
            if (info.title.isEmpty())
                info.title = info.wmClass.isEmpty() ? QStringLiteral("Window") : info.wmClass;
            out.append(info);
        }
        XFree(data);
    }
    return out;
}

void X11Helper::activateOrToggleWindow(uint64_t wid, bool currentlyActive) {
    if (!QX11Info::isPlatformX11() || wid == 0) return;
    Display *dpy = QX11Info::display();
    Window root = QX11Info::appRootWindow();
    const auto &a = atoms(dpy);
    Window target = static_cast<Window>(wid);

    if (currentlyActive) {
        XIconifyWindow(dpy, target, QX11Info::appScreen());
    } else {
        XEvent ev;
        std::memset(&ev, 0, sizeof(ev));
        ev.xclient.type = ClientMessage;
        ev.xclient.window = target;
        ev.xclient.message_type = a.netActiveWindow;
        ev.xclient.format = 32;
        ev.xclient.data.l[0] = 2; // pager/panel
        ev.xclient.data.l[1] = CurrentTime;
        XSendEvent(dpy, root, False, SubstructureNotifyMask | SubstructureRedirectMask, &ev);
        XMapRaised(dpy, target);
    }
    XFlush(dpy);
}

static int readRootCardinal(Display *dpy, Atom prop, int fallback) {
    Atom actualType;
    int actualFormat;
    unsigned long nItems = 0, bytesAfter = 0;
    unsigned char *data = nullptr;
    int val = fallback;
    if (XGetWindowProperty(dpy, DefaultRootWindow(dpy), prop, 0, 1, False, XA_CARDINAL,
                           &actualType, &actualFormat, &nItems, &bytesAfter, &data) == Success && data) {
        if (nItems >= 1) val = static_cast<int>(*reinterpret_cast<unsigned long *>(data));
        XFree(data);
    }
    return val;
}

int X11Helper::desktopCount() {
    if (!QX11Info::isPlatformX11()) return 1;
    Display *dpy = QX11Info::display();
    return readRootCardinal(dpy, atoms(dpy).netNumberOfDesktops, 1);
}

int X11Helper::currentDesktop() {
    if (!QX11Info::isPlatformX11()) return 0;
    Display *dpy = QX11Info::display();
    return readRootCardinal(dpy, atoms(dpy).netCurrentDesktop, 0);
}

void X11Helper::setDesktopCount(int count) {
    if (!QX11Info::isPlatformX11()) return;
    Display *dpy = QX11Info::display();
    Window root = QX11Info::appRootWindow();
    XEvent ev;
    std::memset(&ev, 0, sizeof(ev));
    ev.xclient.type = ClientMessage;
    ev.xclient.window = root;
    ev.xclient.message_type = atoms(dpy).netNumberOfDesktops;
    ev.xclient.format = 32;
    ev.xclient.data.l[0] = qBound(1, count, 4);
    XSendEvent(dpy, root, False, SubstructureNotifyMask | SubstructureRedirectMask, &ev);
    XFlush(dpy);
}

void X11Helper::setCurrentDesktop(int idx) {
    if (!QX11Info::isPlatformX11()) return;
    Display *dpy = QX11Info::display();
    Window root = QX11Info::appRootWindow();
    XEvent ev;
    std::memset(&ev, 0, sizeof(ev));
    ev.xclient.type = ClientMessage;
    ev.xclient.window = root;
    ev.xclient.message_type = atoms(dpy).netCurrentDesktop;
    ev.xclient.format = 32;
    ev.xclient.data.l[0] = qMax(0, idx);
    ev.xclient.data.l[1] = CurrentTime;
    XSendEvent(dpy, root, False, SubstructureNotifyMask | SubstructureRedirectMask, &ev);
    XFlush(dpy);
}

} // namespace Velqi
