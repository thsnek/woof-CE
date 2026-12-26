#pragma once

#include "VelqiIpc.h"
#include "VelqiWidgets.h"
#include "X11Helper.h"

#include <QAbstractButton>
#include <QComboBox>
#include <QDateTime>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QList>
#include <QPushButton>
#include <QTimer>
#include <QVBoxLayout>
#include <QWidget>

namespace Velqi {

struct DesktopEntry {
    QString id;
    QString name;
    QString comment;
    QString exec;
    QString icon;
    QString category;
};

struct NotificationItem {
    int id = 0;
    QString app;
    QString title;
    QString body;
    QString icon;
    QDateTime time;
};

class ShelfAppButton : public QAbstractButton {
    Q_OBJECT
public:
    ShelfAppButton(const QString &appKey, const QString &tooltip, QWidget *parent = nullptr);
    void setRunningState(bool running, bool active);
    QSize sizeHint() const override { return QSize(50, 44); }

protected:
    void paintEvent(QPaintEvent *event) override;
    void enterEvent(QEvent *event) override;
    void leaveEvent(QEvent *event) override;

private:
    QString m_appKey;
    bool m_running = false;
    bool m_active = false;
    bool m_hovered = false;
};

class LauncherIconTile : public QAbstractButton {
    Q_OBJECT
public:
    LauncherIconTile(const QString &iconKey, const QString &label, QWidget *parent = nullptr);
    QSize sizeHint() const override { return QSize(96, 98); }

protected:
    void paintEvent(QPaintEvent *event) override;
    void enterEvent(QEvent *event) override;
    void leaveEvent(QEvent *event) override;

private:
    QString m_iconKey;
    QString m_label;
    bool m_hovered = false;
};

class QuickFeatureTile : public QAbstractButton {
    Q_OBJECT
public:
    QuickFeatureTile(const QString &iconName, const QString &title, const QString &subtitle, QWidget *parent = nullptr);
    void setActive(bool active);
    void setSubtitle(const QString &sub);
    void setIconName(const QString &icon);
    bool isActive() const { return m_active; }
    QSize sizeHint() const override { return QSize(156, 58); }

protected:
    void paintEvent(QPaintEvent *event) override;
    void enterEvent(QEvent *event) override;
    void leaveEvent(QEvent *event) override;

private:
    QString m_icon;
    QString m_title;
    QString m_subtitle;
    bool m_active = false;
    bool m_hovered = false;
};

class DesktopCanvas : public QWidget {
    Q_OBJECT
public:
    explicit DesktopCanvas(QWidget *parent = nullptr);
    void refreshGeometry();
    void reloadWallpaper();
    void loadShortcuts();

signals:
    void desktopClicked();
    void openSettingsRequested(const QString &page);
    void powerMenuRequested();

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void contextMenuEvent(QContextMenuEvent *event) override;

private:
    void showDesktopMenu(const QPoint &globalPos);
    QPixmap m_cachedBg;
    QSize m_cachedSize;
    QString m_loadedPath;
    QTimer m_longPressTimer;
    QPoint m_pressGlobal;
};

class AppLauncher : public QWidget {
    Q_OBJECT
public:
    explicit AppLauncher(QWidget *parent = nullptr);
    void reloadApps();
    void popupAt(const QRect &screenGeom);

signals:
    void appLaunched();
    void powerMenuRequested();

protected:
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;

private:
    void rebuildGrid(const QString &filter);
    void applyTheme();

    bool m_gamesOnly = false;
    int m_cols = 6;
    SearchBar *m_search = nullptr;
    QWidget *m_gridContainer = nullptr;
    QGridLayout *m_grid = nullptr;
    QList<DesktopEntry> m_entries;
};

class QuickSettingsPanel : public QWidget {
    Q_OBJECT
public:
    explicit QuickSettingsPanel(QWidget *parent = nullptr);
    void popupAt(const QRect &screenGeom);
    void refreshSystemState();

signals:
    void powerMenuRequested();
    void openSettingsRequested(const QString &page = QString());
    void dndChanged(bool on);

protected:
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

private:
    void setSystemVolume(int pct);
    void toggleSystemMute();
    void refreshResolutions();
    void refreshInputModeTile();

    QuickFeatureTile *m_netTile = nullptr;
    QuickFeatureTile *m_inputTile = nullptr;
    QuickFeatureTile *m_darkTile = nullptr;
    QuickFeatureTile *m_dndTile = nullptr;
    QuickFeatureTile *m_dispTile = nullptr;
    QuickFeatureTile *m_oskTile = nullptr;
    QWidget *m_dispDrawer = nullptr;
    QComboBox *m_resCombo = nullptr;
    QLabel *m_batLbl = nullptr;
    Slider *m_volSlider = nullptr;
    IconButton *m_muteBtn = nullptr;
    QLabel *m_volPct = nullptr;
    Chip *m_autoChip = nullptr;
    bool m_muted = false;
    bool m_dnd = false;
    bool m_updatingUi = false;
};

class NotificationCenter : public QWidget {
    Q_OBJECT
public:
    explicit NotificationCenter(QWidget *parent = nullptr);
    void popupAt(const QRect &screenGeom);
    void addNotification(const NotificationItem &item);
    int unreadCount() const { return m_items.size(); }
    void setDoNotDisturb(bool on);
    bool doNotDisturb() const { return m_dnd; }

signals:
    void countChanged(int count);

protected:
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

private:
    void rebuildList();

    QList<NotificationItem> m_items;
    QVBoxLayout *m_listLayout = nullptr;
    QLabel *m_emptyLabel = nullptr;
    bool m_dnd = false;
};

class ToastPopup : public QWidget {
    Q_OBJECT
public:
    explicit ToastPopup(const NotificationItem &item, const QRect &screenGeom, QWidget *parent = nullptr);

protected:
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
};

class VelqiShelf : public QWidget {
    Q_OBJECT
public:
    explicit VelqiShelf(QWidget *parent = nullptr);
    void reposition(const QRect &screenGeom);
    void reloadDesktopConfig();
    bool isTopEdge() const { return m_topEdge; }
    void setNotificationCount(int count);
    void setLauncherOpen(bool open);
    void setQuickSettingsOpen(bool open);
    void setNotifsOpen(bool open);

signals:
    void toggleLauncher();
    void toggleQuickSettings();
    void toggleNotifications();

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    void refreshWindows(bool force = false);
    void refreshWorkspaces();
    void applyShelfStyle();
    void applyInputMode();
    void updateClockText();
    void applyPerformanceSettings();
    QString keyForWindow(const XWindowInfo &w) const;

    IconButton *m_launcherBtn = nullptr;
    QHBoxLayout *m_rootLayout = nullptr;
    QHBoxLayout *m_statusLayout = nullptr;
    QWidget *m_wsHost = nullptr;
    QHBoxLayout *m_wsLayout = nullptr;
    QHBoxLayout *m_appsLayout = nullptr;
    QWidget *m_appsHost = nullptr;
    IconButton *m_oskBtn = nullptr;
    QPushButton *m_dateBtn = nullptr;
    QPushButton *m_statusBtn = nullptr;
    QLabel *m_netIcon = nullptr;
    QLabel *m_volIcon = nullptr;
    QLabel *m_clockLbl = nullptr;
    QPushButton *m_notifBtn = nullptr;
    QTimer m_pollTimer;
    QTimer m_debounceTimer;
    QTimer m_clockTimer;
    QList<XWindowInfo> m_lastWindows;
    QStringList m_pinnedKeys;
    bool m_topEdge = false;
    bool m_compactScreen = false;
    bool m_narrowPortrait = false;
    bool m_use12Hour = false;
    int m_lastWsCount = -1;
    int m_lastWsCur = -1;
    QString m_lastTimeStr;
    QString m_lastDateStr;
    int m_notifCount = 0;
    bool m_quickOpen = false;
    bool m_notifsOpen = false;
    class ShelfX11EventFilter *m_x11Filter = nullptr;
};

class ShellController : public QObject {
    Q_OBJECT
public:
    explicit ShellController(QObject *parent = nullptr);
    void start();

private:
    QRect screenRect() const;
    AppLauncher *ensureLauncher();
    QuickSettingsPanel *ensureQuickSettings();
    NotificationCenter *ensureNotifs();
    void hidePopups();
    void handleIpc(const QJsonObject &msg);
    void triggerLock();
    void showPowerMenu();

    DesktopCanvas *m_canvas = nullptr;
    VelqiShelf *m_shelf = nullptr;
    AppLauncher *m_launcher = nullptr;
    QuickSettingsPanel *m_quick = nullptr;
    NotificationCenter *m_notifs = nullptr;
    IpcServer m_ipc;
    int m_nextNotifId = 1;
    bool m_dnd = false;
    bool m_powerMenuOpen = false;
};

} // namespace Velqi
