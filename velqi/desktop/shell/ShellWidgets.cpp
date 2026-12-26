#include "VelqiMotion.h"
#include <QToolButton>
#include "ShellWidgets.h"
#include "VelqiIcon.h"
#include "VelqiPerformance.h"
#include "VelqiPlatform.h"
#include "VelqiTheme.h"

#include <QAbstractNativeEventFilter>
#include <QApplication>
#include <QInputDialog>
#include <QStandardPaths>
#include <QFileSystemWatcher>
#include <QBitmap>
#include <QContextMenuEvent>
#include <QDir>
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QTimer>
#include <QFile>
#include <QImageReader>
#include <QKeyEvent>
#include <QNetworkInterface>
#include <QPainter>
#include <QPainterPath>
#include <QProcess>
#include <QPropertyAnimation>
#include <QRegularExpression>
#include <QScreen>
#include <QScrollArea>
#include <QSettings>
#include <QSvgRenderer>
#include <QTextStream>
#include <algorithm>
#include <functional>

namespace Velqi {

class ShelfX11EventFilter : public QAbstractNativeEventFilter {
public:
    explicit ShelfX11EventFilter(std::function<void()> cb) : m_cb(std::move(cb)) {}
    bool nativeEventFilter(const QByteArray &eventType, void *message, long *) override {
        if (X11Helper::isWindowListPropertyEvent(eventType, message)) {
            if (m_cb) m_cb();
        }
        return false;
    }
private:
    std::function<void()> m_cb;
};

static void applyRoundedMask(QWidget *w, int radius) {
    QBitmap mask(w->size());
    mask.fill(Qt::color0);
    QPainter mp(&mask);
    mp.setBrush(Qt::color1);
    mp.setPen(Qt::NoPen);
    mp.drawRoundedRect(w->rect(), radius, radius);
    w->setMask(mask);
}

static void launchCommand(QString cmd) {
    cmd.remove(QRegularExpression(QStringLiteral("%[a-zA-Z]")));
    cmd = cmd.trimmed();
    if (cmd.isEmpty()) return;
    QStringList parts = QProcess::splitCommand(cmd);
    if (!parts.isEmpty()) {
        QString prog = parts.takeFirst();
        QProcess::startDetached(prog, parts);
    }
}

static QPixmap renderWallpaperScaled(const QString &path, const QSize &sz, const QColor &fallback) {
    QPixmap out(sz);
    out.fill(fallback);
    if (path.isEmpty() || !QFile::exists(path))
        return out;

    const bool smooth = Performance::instance().settings().smoothScaling;
    QPainter pt(&out);
    pt.setRenderHint(QPainter::Antialiasing, smooth);
    pt.setRenderHint(QPainter::SmoothPixmapTransform, smooth);
    if (path.endsWith(QStringLiteral(".svg"), Qt::CaseInsensitive)) {
        QSvgRenderer r(path);
        if (r.isValid()) r.render(&pt, QRectF(0, 0, sz.width(), sz.height()));
    } else {
        QImageReader reader(path);
        reader.setAutoTransform(true);
        const QSize orig = reader.size();
        if (orig.isValid()) {
            QSize target = orig.scaled(sz, Qt::KeepAspectRatioByExpanding);
            reader.setScaledSize(target);
        }
        QImage img = reader.read();
        if (!img.isNull()) {
            if (img.size().width() < sz.width() || img.size().height() < sz.height()) {
                img = img.scaled(sz, Qt::KeepAspectRatioByExpanding,
                                 smooth ? Qt::SmoothTransformation : Qt::FastTransformation);
            }
            QPoint off(qMax(0, (img.width() - sz.width()) / 2),
                       qMax(0, (img.height() - sz.height()) / 2));
            pt.drawImage(0, 0, img, off.x(), off.y(), sz.width(), sz.height());
        }
    }
    return out;
}

// ============================================================
// ShelfAppButton (Clean flat-silhouette shelf icon)
// ============================================================
ShelfAppButton::ShelfAppButton(const QString &appKey, const QString &tooltip, QWidget *parent)
    : QAbstractButton(parent), m_appKey(appKey) {
    setFixedSize(48, 44);
    setCursor(Qt::PointingHandCursor);
    setToolTip(tooltip);
    connect(&Theme::instance(), &Theme::changed, this, QOverload<>::of(&QWidget::update));
}

void ShelfAppButton::setRunningState(bool running, bool active) {
    if (m_running != running || m_active != active) {
        m_running = running;
        m_active = active;
        update();
    }
}

void ShelfAppButton::enterEvent(QEvent *) { m_hovered = true; update(); }
void ShelfAppButton::leaveEvent(QEvent *) { m_hovered = false; update(); }

void ShelfAppButton::paintEvent(QPaintEvent *) {
    QPainter pt(this);
    pt.setRenderHint(QPainter::Antialiasing, true);
    const auto &p = Theme::instance().palette();

    if (m_hovered || m_active) {
        pt.setPen(Qt::NoPen);
        QColor hoverBg = m_active ? p.surfaceContainerHigh : p.surfaceContainer;
        if (m_hovered && m_active) hoverBg = p.surfaceContainerHighest;
        pt.setBrush(hoverBg);
        pt.drawRoundedRect(QRectF(3, 2, width() - 6, height() - 6), 10, 10);
    }

    const int sz = isDown()?26:28;
    QPixmap pm = Icon::appPixmap(m_appKey, sz);
    pt.drawPixmap((width() - sz) / 2, (height() - 4 - sz) / 2, pm);

    if (m_active) {
        pt.setPen(Qt::NoPen);
        pt.setBrush(p.primary);
        pt.drawRoundedRect(QRectF((width() - 16) / 2.0, height() - 3.5, 16, 2.5), 1.25, 1.25);
    } else if (m_running) {
        pt.setPen(Qt::NoPen);
        pt.setBrush(p.onSurfaceVariant);
        pt.drawRoundedRect(QRectF((width() - 6) / 2.0, height() - 3.5, 6, 2.5), 1.25, 1.25);
    }
}

// ============================================================
// LauncherIconTile (Standalone silhouette icon — NO card boxes)
// ============================================================
LauncherIconTile::LauncherIconTile(const QString &iconKey, const QString &label, QWidget *parent)
    : QAbstractButton(parent), m_iconKey(iconKey), m_label(label) {
    setFixedSize(96, 98);
    setCursor(Qt::PointingHandCursor);
    setFont(Theme::instance().font(TypeRole::LabelMedium));
    connect(&Theme::instance(), &Theme::changed, this, QOverload<>::of(&QWidget::update));
}

void LauncherIconTile::enterEvent(QEvent *) { m_hovered = true; update(); }
void LauncherIconTile::leaveEvent(QEvent *) { m_hovered = false; update(); }

void LauncherIconTile::paintEvent(QPaintEvent *) {
    QPainter pt(this);
    pt.setRenderHint(QPainter::Antialiasing, true);
    const auto &p = Theme::instance().palette();

    if (m_hovered) {
        pt.setPen(Qt::NoPen);
        pt.setBrush(p.surfaceContainerHigh);
        pt.drawRoundedRect(rect().adjusted(3, 2, -3, -2), 12, 12);
    }

    const int sz = m_hovered ? 46 : 44;
    QPixmap pm = Icon::appPixmap(m_iconKey, sz);
    pt.drawPixmap((width() - sz) / 2, 10 + (46 - sz) / 2, pm);

    pt.setFont(font());
    pt.setPen(p.onSurface);
    pt.drawText(QRect(4, 62, width() - 8, 32), Qt::AlignHCenter | Qt::AlignTop | Qt::TextWordWrap, m_label);
}

// ============================================================
// QuickFeatureTile (Restrained 2x2 Quick Settings Tile)
// ============================================================
QuickFeatureTile::QuickFeatureTile(const QString &iconName, const QString &title,
                                   const QString &subtitle, QWidget *parent)
    : QAbstractButton(parent), m_icon(iconName), m_title(title), m_subtitle(subtitle) {
    setFixedHeight(58);
    setMinimumWidth(112);
    setCursor(Qt::PointingHandCursor);
    connect(&Theme::instance(), &Theme::changed, this, QOverload<>::of(&QWidget::update));
}

void QuickFeatureTile::setActive(bool active) { m_active = active; update(); }
void QuickFeatureTile::setSubtitle(const QString &sub) { m_subtitle = sub; update(); }
void QuickFeatureTile::setIconName(const QString &icon) { m_icon = icon; update(); }
void QuickFeatureTile::enterEvent(QEvent *) { m_hovered = true; update(); }
void QuickFeatureTile::leaveEvent(QEvent *) { m_hovered = false; update(); }

void QuickFeatureTile::paintEvent(QPaintEvent *) {
    QPainter pt(this);
    pt.setRenderHint(QPainter::Antialiasing, true);
    const auto &p = Theme::instance().palette();

    QColor bg = m_active ? p.primaryContainer : p.surfaceContainerHigh;
    QColor fg = m_active ? p.onPrimaryContainer : p.onSurface;
    QColor subFg = m_active ? Theme::blend(p.onPrimaryContainer, p.primaryContainer, 0.28) : p.onSurfaceVariant;
    if (m_hovered) bg = Theme::blend(bg, fg, 0.06);

    pt.setPen(Qt::NoPen);
    pt.setBrush(bg);
    pt.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 11, 11);

    pt.setBrush(m_active?p.primary:p.surfaceContainerLowest);
    pt.drawEllipse(QRectF(6,(height()-30)/2,30,30));
    pt.drawPixmap(12, (height()-18)/2,Icon::pixmap(m_icon,18,m_active?p.onPrimary:fg));

    QFont tf = Theme::instance().font(TypeRole::LabelLarge);
    pt.setFont(tf);
    pt.setPen(fg);
    pt.drawText(QRect(42, 11, width() - 50, 18), Qt::AlignLeft | Qt::AlignVCenter, m_title);

    QFont sf = Theme::instance().font(TypeRole::LabelMedium);
    sf.setWeight(QFont::Normal);
    pt.setFont(sf);
    pt.setPen(subFg);
    pt.drawText(QRect(42, 30, width() - 50, 16), Qt::AlignLeft | Qt::AlignVCenter, m_subtitle);
}

// ============================================================
// DesktopCanvas
// ============================================================
DesktopCanvas::DesktopCanvas(QWidget *parent)
    : QWidget(parent, Qt::Window | Qt::FramelessWindowHint) {
    setAttribute(Qt::WA_X11NetWmWindowTypeDesktop, true);
    m_longPressTimer.setSingleShot(true);
    m_longPressTimer.setInterval(550);
    connect(&m_longPressTimer, &QTimer::timeout, this, [this]() {
        if (Platform::instance().isTouchMode())
            showDesktopMenu(m_pressGlobal);
    });
    connect(&Theme::instance(), &Theme::changed, this, &DesktopCanvas::reloadWallpaper);
}

// Shell-local drag gestures. An app is always launched from its indexed
// desktop entry, never from text dropped by another X11 client.
static QString layoutPath() { return QDir::homePath()+"/.config/velqi/desktop.conf"; }
static QString pinId(const QString &id) {
    QString key = QFileInfo(id).completeBaseName();
    if (key.startsWith("velqi-")) key.remove(0,6);
    if (key=="firefox-esr" || key=="firefox") return "browser";
    return key;
}

static void changePin(const QString &key, int step, const DesktopEntry &entry = {}) {
    QSettings s(layoutPath(),QSettings::IniFormat);
    auto pins=s.value("pinned_apps","browser,files,terminal,store,notes,gallery,settings").toString().split(',',Qt::SkipEmptyParts);
    int at=pins.indexOf(key);
    pins.removeAll(key);
    if (step!=0) {
        pins.insert(qBound(0,at<0?0:at+step,pins.size()),key);
        if (!entry.exec.isEmpty()) {
            s.setValue("pins/"+key+"/exec",entry.exec);
            s.setValue("pins/"+key+"/icon",entry.icon);
            s.setValue("pins/"+key+"/name",entry.name);
        }
    }
    s.setValue("pinned_apps",pins.join(','));
    s.sync();
    Ipc::notifyDesktopChanged();
}

class Placement : public QObject {
    QPoint press;
    bool moving=false;
    std::function<void(QPoint)> drop;
public:
    Placement(QAbstractButton *b, std::function<void(QPoint)> fn) : QObject(b), drop(fn) {
        b->installEventFilter(this);
    }
    bool eventFilter(QObject *obj, QEvent *event) override {
        auto *b=static_cast<QAbstractButton*>(obj);
        if (event->type()==QEvent::MouseButtonPress) {
            press=static_cast<QMouseEvent*>(event)->globalPos();
            moving=false;
        } else if (event->type()==QEvent::MouseMove) {
            auto *m=static_cast<QMouseEvent*>(event);
            if ((m->buttons()&Qt::LeftButton) && (m->globalPos()-press).manhattanLength()>QApplication::startDragDistance()) {
                if(b->objectName()=="desktopShortcut") {
                    b->raise();
                    b->move(b->parentWidget()->mapFromGlobal(m->globalPos())-QPoint(55,45));
                }
                moving=true;
                b->setCursor(Qt::ClosedHandCursor);
                b->setDown(false);
                return true;
            }
        } else if (event->type()==QEvent::MouseButtonRelease && moving) {
            moving=false;
            b->setCursor(Qt::PointingHandCursor);
            drop(static_cast<QMouseEvent*>(event)->globalPos());
            return true;
        }
        return false;
    }
};

static bool overShelf(QPoint pos) {
    for (auto *w : QApplication::topLevelWidgets())
        if (qobject_cast<VelqiShelf*>(w) && w->geometry().contains(pos)) return true;
    return false;
}
static void placeShortcut(const DesktopEntry &e, QPoint pos = {}) {
    QSettings s(layoutPath(), QSettings::IniFormat);
    s.beginGroup("shortcuts");
    const int count=s.childGroups().size();
    s.beginGroup(e.id);
    s.setValue("exec",e.exec);
    s.setValue("icon",e.icon);
    if (!s.contains("name")) s.setValue("name",e.name);
    if (pos.isNull()) pos=QPoint(16+(count/5)*112,68+(count%5)*108);
    s.setValue("point",pos);
    s.sync();
    Ipc::notifyDesktopChanged();
}

void DesktopCanvas::loadShortcuts() {
    for (auto *b : findChildren<QToolButton*>("desktopShortcut")) {
        b->hide();
        b->deleteLater();
    }
    QSettings config(layoutPath(),QSettings::IniFormat);
    if(Platform::instance().isAndroid() && !config.value("gridInitialized",false).toBool()) {
        config.setValue("gridInitialized",true);
        if(!config.childGroups().contains("shortcuts")) {
            int row=0;
            for(QString key:QStringList{"files","browser","store"}) {
                config.beginGroup("shortcuts/velqi-"+key+".desktop");
                config.setValue("exec","velqi-"+key);
                config.setValue("icon",key);
                config.setValue("name",key=="files"?"Files":key=="browser"?"Browser":"Store");
                config.setValue("point",QPoint(12,66+row++*100));
                config.endGroup();
            }
        }
        config.sync();
    }
    const int cols=qMax(1,(width()-8)/112), rows=qMax(1,(height()-120)/96);
    QSet<int> occupied;
    config.beginGroup("shortcuts");
    for (const auto &id:config.childGroups()) {
        config.beginGroup(id);
        DesktopEntry entry;
        entry.id=id;
        entry.name=config.value("name").toString();
        entry.icon=config.value("icon").toString();
        entry.exec=config.value("exec").toString();
        auto *b=new QToolButton(this);
        b->setObjectName("desktopShortcut");
        b->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
        b->setIcon(Icon::appIcon(entry.icon,48));
        b->setIconSize(QSize(48,48));
        b->setFixedSize(110,90);
        b->setStyleSheet(Theme::instance().isDark()?
            "QToolButton{padding:0;color:white;background:transparent;border:0;}QToolButton:hover,QToolButton:pressed{background:rgba(255,255,255,36);}" :
            "QToolButton{padding:0;color:#171c19;background:transparent;border:0;}QToolButton:hover,QToolButton:pressed{background:rgba(0,0,0,26);}");
        b->setText(b->fontMetrics().elidedText(entry.name,Qt::ElideRight,100));
        b->setToolTip(entry.name);
        auto pos=config.value("point").toPoint();
        int slot=-1,best=INT_MAX;
        QPoint target;
        for(int i=0;i<rows*cols;++i) {
            if(occupied.contains(i)) continue;
            const QPoint point((width()-cols*112)/2+(i/rows)*112,60+(i%rows)*96);
            int distance=(pos-point).manhattanLength();
            if(distance<best) { target=point; slot=i; best=distance; }
        }
        if(slot<0) { b->deleteLater(); config.endGroup(); continue; }
        occupied.insert(slot);
        b->move(target);
        b->show();
        connect(b,&QToolButton::clicked,b,[entry]{ launchCommand(entry.exec); });
        new Placement(b,[this,entry](QPoint pt){
            if (overShelf(pt)) { changePin(pinId(entry.id),-1,entry); loadShortcuts(); }
            else placeShortcut(entry,mapFromGlobal(pt)-QPoint(55,45));
        });
        b->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(b,&QWidget::customContextMenuRequested,b,[b,entry](QPoint pt){
            QMenu menu;
            auto *rename=menu.addAction("Rename shortcut");
            auto *remove=menu.addAction("Remove shortcut");
            auto *pin=menu.addAction("Pin to taskbar");
            auto *choice=menu.exec(b->mapToGlobal(pt));
            if (choice==pin) { changePin(pinId(entry.id),-1,entry); return; }
            QSettings s(layoutPath(),QSettings::IniFormat);
            const auto group="shortcuts/"+entry.id;
            if (choice==rename) {
                const auto name=QInputDialog::getText(nullptr,"Rename shortcut","Name",QLineEdit::Normal,entry.name).trimmed();
                if (name.isEmpty()) return;
                s.setValue(group+"/name",name);
            } else if (choice==remove) s.remove(group);
            else return;
            s.sync();
            Ipc::notifyDesktopChanged();
        });
        config.endGroup();
    }
}

void DesktopCanvas::refreshGeometry() {
    QScreen *scr = QApplication::primaryScreen();
    if (!scr) return;
    setGeometry(scr->geometry());
    X11Helper::setDesktopWindow(this);
    loadShortcuts();
    m_cachedSize = QSize();
    update();
}

void DesktopCanvas::reloadWallpaper() {
    m_loadedPath.clear();
    m_cachedSize = QSize();
    update();
}

void DesktopCanvas::paintEvent(QPaintEvent *) {
    QPainter pt(this);
    const auto &t = Theme::instance();
    const QString path = t.wallpaper().isEmpty() ? Theme::defaultWallpaper(t.isDark()) : t.wallpaper();

    if (m_cachedSize != size() || m_loadedPath != path) {
        m_loadedPath = path;
        m_cachedSize = size();
        m_cachedBg = renderWallpaperScaled(path, size(), t.palette().surfaceDim);
    }
    pt.drawPixmap(0, 0, m_cachedBg);
}

void DesktopCanvas::mousePressEvent(QMouseEvent *event) {
    emit desktopClicked();
    if (event->button() == Qt::LeftButton && Platform::instance().isTouchMode()) {
        m_pressGlobal = event->globalPos();
        m_longPressTimer.start();
    }
    QWidget::mousePressEvent(event);
}

void DesktopCanvas::mouseMoveEvent(QMouseEvent *event) {
    if (m_longPressTimer.isActive() && (event->globalPos() - m_pressGlobal).manhattanLength() > 14)
        m_longPressTimer.stop();
    QWidget::mouseMoveEvent(event);
}

void DesktopCanvas::mouseReleaseEvent(QMouseEvent *event) {
    m_longPressTimer.stop();
    QWidget::mouseReleaseEvent(event);
}

void DesktopCanvas::contextMenuEvent(QContextMenuEvent *event) {
    showDesktopMenu(event->globalPos());
}

void DesktopCanvas::showDesktopMenu(const QPoint &globalPos) {
    QMenu menu(this);
    const bool touch = Platform::instance().isTouchMode();
    auto *switchAct = menu.addAction(touch ? QStringLiteral("Switch to Mouse Mode") : QStringLiteral("Switch to Touch Mode"));
    connect(switchAct, &QAction::triggered, this, []() { Platform::instance().toggleInputMode(true); });
    menu.addSeparator();
    auto *wpAct = menu.addAction(QStringLiteral("Change Wallpaper..."));
    connect(wpAct, &QAction::triggered, this, [this]() { emit openSettingsRequested(QStringLiteral("appearance")); });
    auto *dispAct = menu.addAction(QStringLiteral("Display & Scaling..."));
    connect(dispAct, &QAction::triggered, this, [this]() { emit openSettingsRequested(QStringLiteral("display")); });
    auto *termAct = menu.addAction(QStringLiteral("Open Terminal"));
    connect(termAct, &QAction::triggered, this, []() { launchCommand(QStringLiteral("velqi-terminal")); });
    menu.addSeparator();
    auto *pwrAct = menu.addAction(Platform::instance().isAndroid() ? QStringLiteral("Velqi Session...") : QStringLiteral("Power..."));
    connect(pwrAct, &QAction::triggered, this, [this]() { emit powerMenuRequested(); });
    menu.exec(globalPos);
}

// ============================================================
// AppLauncher
// ============================================================
AppLauncher::AppLauncher(QWidget *parent)
    : QWidget(parent, Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint) {
    setFixedSize(634, 386);

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(20, 16, 20, 14);
    root->setSpacing(12);

    m_search = new SearchBar(QStringLiteral("Search apps"), this);
    m_search->setFixedHeight(Platform::instance().isTouchMode() ? 44 : 38);
    connect(m_search, &SearchBar::textChanged, this, &AppLauncher::rebuildGrid);
    connect(m_search, &SearchBar::returnPressed, this, [this]() {
        for (int i = 0; i < m_grid->count(); ++i) {
            if (auto *btn = qobject_cast<QAbstractButton *>(m_grid->itemAt(i)->widget())) {
                btn->click();
                return;
            }
        }
    });
    auto *filters = new QHBoxLayout;
    filters->addWidget(m_search, 1);
    auto *games = new Chip(QStringLiteral("Games"), true, this);
    filters->addWidget(games);
    connect(games, &QAbstractButton::toggled, this, [this](bool checked) {
        m_gamesOnly = checked;
        rebuildGrid(m_search->text());
    });
    root->addLayout(filters);

    auto *scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->viewport()->setStyleSheet(QStringLiteral("background: transparent;"));
    Platform::installTouchScroll(scroll);
    m_gridContainer = new QWidget(scroll);
    m_gridContainer->setStyleSheet(QStringLiteral("background: transparent;"));
    m_grid = new QGridLayout(m_gridContainer);
    m_grid->setContentsMargins(0, 4, 0, 0);
    m_grid->setHorizontalSpacing(4);
    m_grid->setVerticalSpacing(8);
    m_grid->setAlignment(Qt::AlignTop | Qt::AlignHCenter);
    scroll->setWidget(m_gridContainer);
    root->addWidget(scroll, 1);

    auto *div = new QWidget(this);
    div->setObjectName(QStringLiteral("launcherDiv"));
    div->setFixedHeight(1);
    root->addWidget(div);

    auto *footer = new QHBoxLayout();
    footer->setSpacing(8);

    auto *avatar = new QLabel(this);
    avatar->setFixedSize(28, 28);
    avatar->setAlignment(Qt::AlignCenter);
    avatar->setObjectName(QStringLiteral("launcherAvatar"));
    auto *userLbl = new QLabel(qEnvironmentVariable("USER", QStringLiteral("velqi")), this);
    userLbl->setFont(Theme::instance().font(TypeRole::LabelLarge));

    const bool android = Platform::instance().isAndroid();
    auto *powerBtn = new Button(android ? QStringLiteral("Session") : QStringLiteral("Power"), Button::Tonal, this);
    powerBtn->setIconName(QStringLiteral("power"), 15);
    powerBtn->setMinimumHeight(Platform::instance().buttonMinHeight());
    powerBtn->setToolTip(android ? QStringLiteral("Lock, restart desktop, log out, or stop session")
                                 : QStringLiteral("Lock, log out, suspend, restart, or shut down"));
    connect(powerBtn, &QAbstractButton::clicked, this, [this]() { hide(); emit powerMenuRequested(); });

    footer->addWidget(avatar);
    footer->addWidget(userLbl);
    footer->addStretch(1);
    footer->addWidget(powerBtn);
    root->addLayout(footer);

    connect(&Theme::instance(), &Theme::changed, this, &AppLauncher::applyTheme);
    connect(&Platform::instance(), &Platform::inputModeChanged, this, [this](InputMode) {
        m_search->setFixedHeight(Platform::instance().isTouchMode() ? 44 : 38);
    });
    reloadApps();
    applyTheme();
}

void AppLauncher::reloadApps() {
    m_entries.clear();
    QStringList dirs;
    const QString envDir = qEnvironmentVariable("VELQI_DESKTOP_DIR");
    if (!envDir.isEmpty()) {
        dirs << envDir;
    } else {
        dirs << (Platform::instance().prefixPath() + QStringLiteral("/share/applications"))
             << (QDir::homePath() + QStringLiteral("/.local/share/applications"))
             << QStringLiteral("/usr/share/applications")
             << QStringLiteral("/usr/local/share/applications");
    }

    const bool android = Platform::instance().isAndroid();
    dirs.append(QStandardPaths::standardLocations(QStandardPaths::ApplicationsLocation));
    dirs.removeDuplicates();
    QSet<QString> seen;
    for (const QString &dirPath : dirs) {
        QDir dir(dirPath);
        if (!dir.exists()) continue;
        for (const QString &file : dir.entryList({QStringLiteral("*.desktop")}, QDir::Files, QDir::Name)) {
            if (seen.contains(file)) continue;
            if (android && file == QLatin1String("velqi-installer.desktop")) continue;
            QFile f(dir.filePath(file));
            if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) continue;
            QTextStream in(&f);
            bool inEntry = false, noDisplay = false;
            DesktopEntry e;
            e.id = file;
            while (!in.atEnd()) {
                QString line = in.readLine().trimmed();
                if (line.startsWith('[')) { inEntry = (line == QStringLiteral("[Desktop Entry]")); continue; }
                if (!inEntry || line.isEmpty() || line.startsWith('#')) continue;
                int eq = line.indexOf('=');
                if (eq <= 0) continue;
                QString k = line.left(eq).trimmed(), v = line.mid(eq + 1).trimmed();
                if (k == QStringLiteral("Name") && e.name.isEmpty()) e.name = v;
                else if (k == QStringLiteral("Comment") && e.comment.isEmpty()) e.comment = v;
                else if (k == QStringLiteral("Categories")) e.category = v;
                else if (k == QStringLiteral("Exec")) e.exec = v;
                else if (k == QStringLiteral("Icon")) e.icon = v;
                else if (k == QStringLiteral("NoDisplay") && v.compare(QStringLiteral("true"), Qt::CaseInsensitive) == 0) noDisplay = true;
            }
            if (!noDisplay && !e.name.isEmpty() && !e.exec.isEmpty()) {
                seen.insert(file);
                m_entries.append(e);
            }
        }
    }

    std::sort(m_entries.begin(), m_entries.end(), [](const DesktopEntry &a, const DesktopEntry &b) {
        return a.name.compare(b.name, Qt::CaseInsensitive) < 0;
    });
    QSettings settings(layoutPath(),QSettings::IniFormat);
    const auto order=settings.value("launcher_order").toStringList();
    std::stable_sort(m_entries.begin(),m_entries.end(),[&](const DesktopEntry &a,const DesktopEntry &b) {
        const int x=order.indexOf(a.id),y=order.indexOf(b.id);
        return x>=0 && (y<0 || x<y);
    });
    rebuildGrid(m_search->text());
}

void AppLauncher::rebuildGrid(const QString &filter) {
    while (QLayoutItem *it = m_grid->takeAt(0)) {
        if (it->widget()) it->widget()->deleteLater();
        delete it;
    }
    const QString q = filter.trimmed();
    int col = 0, row = 0;
    const int cols = qMax(2, m_cols);
    for (const auto &e : m_entries) {
        if (m_gamesOnly && !e.category.split(';').contains(QStringLiteral("Game"))) continue;
        if (!q.isEmpty() && !e.name.contains(q, Qt::CaseInsensitive) && !e.comment.contains(q, Qt::CaseInsensitive))
            continue;
        auto *tile = new LauncherIconTile(e.icon.isEmpty() ? e.id : e.icon, e.name, m_gridContainer);
        tile->setToolTip(e.comment.isEmpty() ? e.name : e.comment);
        QString cmd = e.exec;
        connect(tile, &QAbstractButton::clicked, this, [this, cmd]() {
            hide();
            launchCommand(cmd);
            emit appLaunched();
        });
        auto reorder=[this,e](int index) {
            QStringList order;
            for (const auto &item:m_entries) if (item.id!=e.id) order<<item.id;
            order.insert(qBound(0,index,order.size()),e.id);
            QSettings(layoutPath(),QSettings::IniFormat).setValue("launcher_order",order);
            reloadApps();
        };
        tile->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(tile,&QWidget::customContextMenuRequested,this,[this,tile,e,reorder](QPoint pt) {
            QMenu menu;
            auto *desk=menu.addAction("Add to desktop");
            auto *pin=menu.addAction("Pin to taskbar");
            auto *first=menu.addAction("Move to start");
            auto *chosen=menu.exec(tile->mapToGlobal(pt));
            if (chosen==desk) { placeShortcut(e); hide(); }
            else if (chosen==pin) changePin(pinId(e.id),-1,e);
            else if (chosen==first) reorder(0);
        });
        new Placement(tile,[this,e,reorder](QPoint pt) {
            if (overShelf(pt)) { changePin(pinId(e.id),-1,e); hide(); }
            else if (!geometry().contains(pt)) { placeShortcut(e,pt-QPoint(55,45)); hide(); }
            else for (int i=0;i<m_grid->count();++i) {
                auto *target=m_grid->itemAt(i)->widget();
                if (target && target->geometry().contains(m_gridContainer->mapFromGlobal(pt))) {
                    int idx=0;
                    for (const auto &app:m_entries) {
                        if (app.id==target->property("entryId").toString()) break;
                        ++idx;
                    }
                    reorder(idx);
                    break;
                }
            }
        });
        tile->setProperty("entryId",e.id);
        m_grid->addWidget(tile, row, col);
        if (++col >= cols) { col = 0; ++row; }
    }
    if (!m_grid->count()) m_grid->addWidget(new QLabel("No matching applications",m_gridContainer),0,0,1,cols);
}

void AppLauncher::applyTheme() {
    const auto &p = Theme::instance().palette();
    if (auto *div = findChild<QWidget *>(QStringLiteral("launcherDiv")))
        div->setStyleSheet(QStringLiteral("background: %1;").arg(p.outlineVariant.name()));
    if (auto *av = findChild<QLabel *>(QStringLiteral("launcherAvatar"))) {
        av->setPixmap(Icon::pixmap(QStringLiteral("user"), 16, p.onSurfaceVariant));
        av->setStyleSheet(QStringLiteral("background: %1; border-radius: 14px;").arg(p.surfaceContainerHigh.name()));
    }
    update();
}

void AppLauncher::popupAt(const QRect &screenGeom) {
    const int shelfH = Platform::instance().shelfHeight();
    const int w = qMin(640, qMax(260, screenGeom.width() - 24));
    const int h = qMin(Platform::isPortraitScreen() ? 520 : 420, qMax(280, screenGeom.height() - shelfH - 28));
    setFixedSize(w, h);
    const int nextCols = qBound(2, (w - 54) / 100, 6);
    if (nextCols != m_cols) {
        m_cols = nextCols;
        rebuildGrid(m_search->text());
    }
    QSettings ds(QDir::homePath() + QStringLiteral("/.config/velqi/desktop.conf"), QSettings::IniFormat);
    const bool topShelf = (ds.value(QStringLiteral("shelf_position"), QStringLiteral("bottom")).toString() == QLatin1String("top"));
    const int py = topShelf ? (screenGeom.y() + shelfH + 8) : (screenGeom.y() + screenGeom.height() - h - shelfH - 8);
    const int px = screenGeom.width() < 700 ? (screenGeom.x() + (screenGeom.width() - w) / 2) : (screenGeom.x() + 12);
    move(px, py);
    m_search->clear();
    show();
    Motion::enter(this,QPoint(0,topShelf?-8:8));
    raise();
    activateWindow();
    if (!Platform::instance().isTouchMode())
        m_search->lineEdit()->setFocus();
}

void AppLauncher::resizeEvent(QResizeEvent *e) { QWidget::resizeEvent(e); applyRoundedMask(this, 14); }
void AppLauncher::keyPressEvent(QKeyEvent *e) { if (e->key() == Qt::Key_Escape) { hide(); return; } QWidget::keyPressEvent(e); }

void AppLauncher::paintEvent(QPaintEvent *) {
    QPainter pt(this);
    pt.setRenderHint(QPainter::Antialiasing, true);
    const auto &p = Theme::instance().palette();
    pt.fillRect(rect(), p.surfaceContainer);
    QPainterPath path;
    path.addRoundedRect(QRectF(rect()).adjusted(0.75, 0.75, -0.75, -0.75), 14, 14);
    pt.setPen(QPen(p.outlineVariant, 1.0));
    pt.drawPath(path);
}

// ============================================================
// QuickSettingsPanel
// ============================================================
QuickSettingsPanel::QuickSettingsPanel(QWidget *parent)
    : QWidget(parent, Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint) {
    setFixedWidth(356);
    const bool android = Platform::instance().isAndroid();

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(14, 12, 14, 14);
    root->setSpacing(10);

    // Top Header: user + battery (if present) + Settings + single unified Power/Session button
    auto *top = new QHBoxLayout();
    top->setSpacing(6);
    auto *userLbl = new QLabel(qEnvironmentVariable("USER", QStringLiteral("velqi")), this);
    userLbl->setFont(Theme::instance().font(TypeRole::LabelLarge));
    m_batLbl = new QLabel(this);
    m_batLbl->setFont(Theme::instance().font(TypeRole::LabelMedium));
    m_batLbl->hide();
    const int hdrBtnSz = Platform::instance().isTouchMode() ? 38 : 32;
    auto *settingsBtn = new IconButton(QStringLiteral("settings"), hdrBtnSz, 16, IconButton::Standard, this);
    settingsBtn->setToolTip(QStringLiteral("Settings"));
    auto *powerBtn = new IconButton(QStringLiteral("power"), hdrBtnSz, 16, IconButton::Standard, this);
    powerBtn->setToolTip(android ? QStringLiteral("Velqi Session menu") : QStringLiteral("Power menu"));
    connect(settingsBtn, &QAbstractButton::clicked, this, [this]() { hide(); emit openSettingsRequested(QString()); });
    connect(powerBtn, &QAbstractButton::clicked, this, [this]() { hide(); emit powerMenuRequested(); });
    top->addWidget(userLbl);
    top->addWidget(m_batLbl);
    top->addStretch(1);
    top->addWidget(settingsBtn);
    top->addWidget(powerBtn);
    root->addLayout(top);

    // Feature Tile Grid — Live Touch/Mouse switcher on Android (zero fake hardware toggles!)
    auto *grid = new QGridLayout();
    grid->setSpacing(8);
    m_inputTile = new QuickFeatureTile(QStringLiteral("accessibility"), QStringLiteral("Input"), QStringLiteral("Mouse"), this);
    m_darkTile  = new QuickFeatureTile(QStringLiteral("moon"), QStringLiteral("Theme"), QStringLiteral("Dark"), this);
    m_dndTile   = new QuickFeatureTile(QStringLiteral("dnd"), QStringLiteral("Quiet"), QStringLiteral("Off"), this);
    if (android) {
        m_dispTile = new QuickFeatureTile(QStringLiteral("display"), QStringLiteral("Scale"), QStringLiteral("100%"), this);
        grid->addWidget(m_inputTile, 0, 0);
        grid->addWidget(m_darkTile,  0, 1);
        grid->addWidget(m_dispTile, 1, 0);
        grid->addWidget(m_dndTile, 1, 1);
    } else {
        m_netTile  = new QuickFeatureTile(QStringLiteral("network"), QStringLiteral("Network"), QStringLiteral("Checking..."), this);
        m_dispTile = new QuickFeatureTile(QStringLiteral("display"), QStringLiteral("Display"), QStringLiteral("Auto"), this);
        grid->addWidget(m_netTile,   0, 0);
        grid->addWidget(m_darkTile,  0, 1);
        grid->addWidget(m_dndTile,   1, 0);
        grid->addWidget(m_dispTile,  1, 1);
        grid->addWidget(m_inputTile, 2, 0, 1, 2);
        connect(m_netTile, &QAbstractButton::clicked, this, [this]() { hide(); emit openSettingsRequested(QStringLiteral("network")); });
    }
    root->addLayout(grid);

    connect(m_inputTile, &QAbstractButton::clicked, this, [this]() {
        Platform::instance().toggleInputMode(true);
        refreshInputModeTile();
    });
    connect(&Platform::instance(), &Platform::inputModeChanged, this, [this](InputMode) {
        refreshInputModeTile();
    });

    // Expandable Display Resolution (PC) or Scale (Android) Drawer
    m_dispDrawer = new QWidget(this);
    auto *dlay = new QHBoxLayout(m_dispDrawer);
    dlay->setContentsMargins(2, 0, 2, 0);
    dlay->setSpacing(8);
    auto *resLbl = new QLabel(android ? QStringLiteral("UI Scale") : QStringLiteral("Resolution"), m_dispDrawer);
    m_resCombo = new QComboBox(m_dispDrawer);
    dlay->addWidget(resLbl);
    dlay->addWidget(m_resCombo, 1);
    m_dispDrawer->hide();
    root->addWidget(m_dispDrawer);

    connect(m_dispTile, &QAbstractButton::clicked, this, [this]() {
        bool vis = !m_dispDrawer->isVisible();
        m_dispDrawer->setVisible(vis);
        m_dispTile->setActive(vis);
        adjustSize();
        QScreen *scr = QApplication::primaryScreen();
        if (scr) {
            QRect sg = scr->geometry();
            const int shelfH = Platform::instance().shelfHeight();
            QSettings ds(QDir::homePath() + QStringLiteral("/.config/velqi/desktop.conf"), QSettings::IniFormat);
            const bool topShelf = (ds.value(QStringLiteral("shelf_position"), QStringLiteral("bottom")).toString() == QLatin1String("top"));
            const int py = topShelf ? (sg.y() + shelfH + 8) : (sg.y() + sg.height() - height() - shelfH - 8);
            move(qMax(sg.x() + 8, sg.x() + sg.width() - width() - 12), py);
        }
        applyRoundedMask(this, 14);
    });
    connect(m_resCombo, &QComboBox::currentTextChanged, this, [this, android](const QString &val) {
        if (m_updatingUi || val.isEmpty()) return;
        if (android) {
            QString num = val;
            num.remove('%');
            const qreal sc = qBound(0.85, num.toDouble() / 100.0, 2.0);
            Platform::instance().setDisplayScale(sc, true);
            Theme::instance().setFontScale(qBound(0.85, sc, 1.40), true);
            m_dispTile->setSubtitle(val);
        } else {
            QProcess::startDetached(QStringLiteral("xrandr"), {QStringLiteral("-s"), val});
            m_dispTile->setSubtitle(val);
        }
    });

    connect(m_darkTile, &QAbstractButton::clicked, this, [this]() {
        bool next = !Theme::instance().isDark();
        Theme::instance().setDark(next, true);
        m_darkTile->setActive(next);
        m_darkTile->setIconName(next ? QStringLiteral("moon") : QStringLiteral("sun"));
        m_darkTile->setSubtitle(next ? QStringLiteral("Dark") : QStringLiteral("Light"));
    });
    connect(m_dndTile, &QAbstractButton::clicked, this, [this]() {
        m_dnd = !m_dnd;
        m_dndTile->setActive(m_dnd);
        m_dndTile->setSubtitle(m_dnd ? QStringLiteral("On") : QStringLiteral("Off"));
        emit dndChanged(m_dnd);
    });

    // Precision Volume Slider Row (PulseAudio on Android, ALSA on PC)
    auto *volRow = new QHBoxLayout();
    volRow->setSpacing(10);
    m_muteBtn = new IconButton(QStringLiteral("volume"), Platform::instance().isTouchMode() ? 38 : 30, 17, IconButton::Standard, this);
    m_volSlider = new Slider(this);
    m_volSlider->setRange(0, 100);
    m_volPct = new QLabel(QStringLiteral("80%"), this);
    m_volPct->setFixedWidth(36);
    m_volPct->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    m_volPct->setFont(Theme::instance().font(TypeRole::LabelMedium));
    volRow->addWidget(m_muteBtn);
    volRow->addWidget(m_volSlider, 1);
    volRow->addWidget(m_volPct);
    root->addLayout(volRow);

    connect(m_muteBtn, &QAbstractButton::clicked, this, &QuickSettingsPanel::toggleSystemMute);
    connect(m_volSlider, &Slider::valueChanged, this, [this](int v) {
        m_volPct->setText(QString::number(v) + '%');
        if (!m_updatingUi) setSystemVolume(v);
    });

    // Curated Accent & Dynamic Wallpaper Color Strip
    auto *colorRow = new QHBoxLayout();
    colorRow->setSpacing(6);
    m_autoChip = new Chip(QStringLiteral("Auto"), true, this);
    m_autoChip->setToolTip(QStringLiteral("Match wallpaper color"));
    connect(m_autoChip, &QAbstractButton::clicked, this, [this]() {
        Theme::instance().setDynamicColor(true, true);
        m_autoChip->setChecked(true);
    });
    colorRow->addWidget(m_autoChip);
    colorRow->addStretch(1);

    for (const auto &preset : Theme::curatedAccents()) {
        auto *dot = new QPushButton(this);
        dot->setFixedSize(22, 22);
        dot->setCursor(Qt::PointingHandCursor);
        dot->setToolTip(preset.name);
        dot->setStyleSheet(QStringLiteral(
            "QPushButton { background: %1; border: 1.5px solid rgba(255,255,255,0.28); border-radius: 11px; }"
            "QPushButton:hover { border-color: #FFFFFF; }"
        ).arg(preset.hex));
        QString hex = preset.hex;
        connect(dot, &QPushButton::clicked, this, [this, hex]() {
            Theme::instance().setSeed(hex, true);
            m_autoChip->setChecked(false);
        });
        colorRow->addWidget(dot);
    }
    root->addLayout(colorRow);

    connect(&Theme::instance(), &Theme::changed, this, [this]() {
        m_autoChip->setChecked(Theme::instance().isDynamicColor());
        update();
    });
    refreshInputModeTile();
}

void QuickSettingsPanel::refreshInputModeTile() {
    if (!m_inputTile) return;
    const bool touch = Platform::instance().isTouchMode();
    m_inputTile->setActive(touch);
    m_inputTile->setSubtitle(touch ? QStringLiteral("Touch") : QStringLiteral("Mouse"));
}

void QuickSettingsPanel::refreshResolutions() {
    if (Platform::instance().isAndroid()) {
        m_updatingUi = true;
        m_resCombo->clear();
        const QStringList scales = {QStringLiteral("100%"), QStringLiteral("115%"), QStringLiteral("125%"),
                                    QStringLiteral("140%"), QStringLiteral("150%"), QStringLiteral("175%")};
        m_resCombo->addItems(scales);
        const int curPct = qRound(Platform::instance().displayScale() * 100.0);
        const QString curText = QStringLiteral("%1%").arg(curPct);
        if (m_resCombo->findText(curText) < 0) m_resCombo->addItem(curText);
        m_resCombo->setCurrentText(curText);
        m_dispTile->setSubtitle(curText);
        m_updatingUi = false;
        return;
    }
    QScreen *scr = QApplication::primaryScreen();
    if (scr) {
        m_dispTile->setSubtitle(QStringLiteral("%1×%2").arg(scr->size().width()).arg(scr->size().height()));
    }
    auto *p = new QProcess(this);
    connect(p, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this, [this, p](int, QProcess::ExitStatus) {
        m_updatingUi = true;
        m_resCombo->clear();
        const QString out = QString::fromUtf8(p->readAllStandardOutput());
        QRegularExpression rx(QStringLiteral("^\\s+(\\d+x\\d+)\\s+.*$"), QRegularExpression::MultilineOption);
        QString current;
        auto it = rx.globalMatch(out);
        QStringList seen;
        while (it.hasNext()) {
            auto m = it.next();
            QString mode = m.captured(1);
            if (!seen.contains(mode)) {
                seen.append(mode);
                m_resCombo->addItem(mode);
            }
            if (m.captured(0).contains('*')) current = mode;
        }
        if (!current.isEmpty()) {
            m_resCombo->setCurrentText(current);
            m_dispTile->setSubtitle(current);
        }
        m_updatingUi = false;
        p->deleteLater();
    });
    p->start(QStringLiteral("xrandr"), {QStringLiteral("--query")});
}

void QuickSettingsPanel::refreshSystemState() {
    m_updatingUi = true;
    const bool dark = Theme::instance().isDark();
    m_darkTile->setActive(dark);
    m_darkTile->setIconName(dark ? QStringLiteral("moon") : QStringLiteral("sun"));
    m_darkTile->setSubtitle(dark ? QStringLiteral("Dark") : QStringLiteral("Light"));
    m_autoChip->setChecked(Theme::instance().isDynamicColor());
    refreshInputModeTile();

    // Real battery readout (Termux API on Android or /sys/class/power_supply on Linux)
    QString batText;
    if (Platform::instance().isAndroid()) {
        const QString ab = Platform::instance().androidBatterySummary();
        if (!ab.isEmpty()) batText = QStringLiteral("· ") + ab;
    }
    if (batText.isEmpty()) {
        QDir psDir(QStringLiteral("/sys/class/power_supply"));
        for (const QString &name : psDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
            QFile tf(psDir.filePath(name + QStringLiteral("/type")));
            if (!tf.open(QIODevice::ReadOnly)) continue;
            if (QString::fromUtf8(tf.readAll()).trimmed() != QLatin1String("Battery")) continue;
            QFile cf(psDir.filePath(name + QStringLiteral("/capacity")));
            QFile sf(psDir.filePath(name + QStringLiteral("/status")));
            QString cap = cf.open(QIODevice::ReadOnly) ? QString::fromUtf8(cf.readAll()).trimmed() : QString();
            QString st = sf.open(QIODevice::ReadOnly) ? QString::fromUtf8(sf.readAll()).trimmed() : QString();
            if (!cap.isEmpty()) {
                batText = QStringLiteral("· %1%%2").arg(cap, st == QLatin1String("Charging") ? QStringLiteral(" (Charging)") : QString());
                break;
            }
        }
    }
    if (!batText.isEmpty()) {
        m_batLbl->setText(batText);
        m_batLbl->setStyleSheet(QStringLiteral("color: %1; background: transparent;").arg(Theme::instance().palette().onSurfaceVariant.name()));
        m_batLbl->show();
    } else {
        m_batLbl->hide();
    }

    if (m_netTile) {
        QString foundIp;
        bool isWifi = false;
        for (const QNetworkInterface &iface : QNetworkInterface::allInterfaces()) {
            if (iface.flags().testFlag(QNetworkInterface::IsLoopBack) ||
                !iface.flags().testFlag(QNetworkInterface::IsUp))
                continue;
            for (const QNetworkAddressEntry &entry : iface.addressEntries()) {
                if (entry.ip().protocol() == QAbstractSocket::IPv4Protocol) {
                    foundIp = entry.ip().toString();
                    isWifi = QDir(QStringLiteral("/sys/class/net/%1/wireless").arg(iface.name())).exists();
                    break;
                }
            }
            if (!foundIp.isEmpty()) break;
        }
        m_netTile->setActive(!foundIp.isEmpty());
        m_netTile->setIconName(foundIp.isEmpty() ? QStringLiteral("network") : (isWifi ? QStringLiteral("wifi") : QStringLiteral("ethernet")));
        m_netTile->setSubtitle(foundIp.isEmpty() ? QStringLiteral("Offline") : foundIp);
    }

    // Unified PulseAudio (Android/Termux) or ALSA (PC) volume readout
    const AudioInfo aud = Platform::instance().queryAudio();
    m_muted = aud.muted;
    m_volSlider->setValue(qBound(0, aud.volumePercent, 100));
    m_volPct->setText(QString::number(qBound(0, aud.volumePercent, 100)) + '%');
    m_muteBtn->setIconName(m_muted ? QStringLiteral("volume-mute") : QStringLiteral("volume"));
    m_updatingUi = false;

    refreshResolutions();
}

void QuickSettingsPanel::setSystemVolume(int pct) {
    Platform::instance().setVolumePercent(pct);
    m_muted = false;
    m_muteBtn->setIconName(QStringLiteral("volume"));
}

void QuickSettingsPanel::toggleSystemMute() {
    m_muted = !m_muted;
    Platform::instance().toggleMute();
    m_muteBtn->setIconName(m_muted ? QStringLiteral("volume-mute") : QStringLiteral("volume"));
}

void QuickSettingsPanel::popupAt(const QRect &screenGeom) {
    setFixedWidth(qMin(356, qMax(300, screenGeom.width() - 20)));
    refreshSystemState();
    adjustSize();
    const int shelfH = Platform::instance().shelfHeight();
    QSettings ds(QDir::homePath() + QStringLiteral("/.config/velqi/desktop.conf"), QSettings::IniFormat);
    const bool topShelf = (ds.value(QStringLiteral("shelf_position"), QStringLiteral("bottom")).toString() == QLatin1String("top"));
    const int px = qMax(screenGeom.x() + 8, screenGeom.x() + screenGeom.width() - width() - 10);
    const int py = topShelf ? (screenGeom.y() + shelfH + 8) : qMax(screenGeom.y() + 8, screenGeom.y() + screenGeom.height() - height() - shelfH - 8);
    move(px, py);
    applyRoundedMask(this, 14);
    show();
    Motion::enter(this,QPoint(0,topShelf?-8:8));
    raise();
    activateWindow();
}

void QuickSettingsPanel::resizeEvent(QResizeEvent *e) { QWidget::resizeEvent(e); applyRoundedMask(this, 14); }

void QuickSettingsPanel::paintEvent(QPaintEvent *) {
    QPainter pt(this);
    pt.setRenderHint(QPainter::Antialiasing, Performance::instance().settings().antialiasing);
    const auto &p = Theme::instance().palette();
    pt.fillRect(rect(), p.surfaceContainer);
    QPainterPath path;
    path.addRoundedRect(QRectF(rect()).adjusted(0.75, 0.75, -0.75, -0.75), 14, 14);
    pt.setPen(QPen(p.outlineVariant, 1.0));
    pt.drawPath(path);
}

// ============================================================
// NotificationCenter
// ============================================================
NotificationCenter::NotificationCenter(QWidget *parent)
    : QWidget(parent, Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint) {
    setFixedSize(344, 384);

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(16, 14, 16, 14);
    root->setSpacing(10);

    auto *hdr = new QHBoxLayout();
    auto *title = new QLabel(QStringLiteral("Notifications"), this);
    title->setFont(Theme::instance().font(TypeRole::TitleLarge));
    auto *clearBtn = new Button(QStringLiteral("Clear all"), Button::Text, this);
    clearBtn->setMinimumHeight(28);
    connect(clearBtn, &QAbstractButton::clicked, this, [this]() {
        m_items.clear();
        rebuildList();
        emit countChanged(0);
    });
    hdr->addWidget(title);
    hdr->addStretch(1);
    hdr->addWidget(clearBtn);
    root->addLayout(hdr);

    auto *scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->viewport()->setStyleSheet(QStringLiteral("background: transparent;"));
    auto *host = new QWidget(scroll);
    host->setStyleSheet(QStringLiteral("background: transparent;"));
    m_listLayout = new QVBoxLayout(host);
    m_listLayout->setContentsMargins(0, 0, 0, 0);
    m_listLayout->setSpacing(8);
    m_listLayout->setAlignment(Qt::AlignTop);
    scroll->setWidget(host);
    root->addWidget(scroll, 1);

    m_emptyLabel = new QLabel(QStringLiteral("No notifications"), this);
    m_emptyLabel->setAlignment(Qt::AlignCenter);
    m_emptyLabel->setFont(Theme::instance().font(TypeRole::BodyMedium));
    root->addWidget(m_emptyLabel);

    connect(&Theme::instance(), &Theme::changed, this, &NotificationCenter::rebuildList);
    rebuildList();
}

void NotificationCenter::setDoNotDisturb(bool on) { m_dnd = on; }

void NotificationCenter::addNotification(const NotificationItem &item) {
    m_items.prepend(item);
    while (m_items.size() > 30) m_items.removeLast();
    rebuildList();
    emit countChanged(m_items.size());
}

void NotificationCenter::rebuildList() {
    while (QLayoutItem *it = m_listLayout->takeAt(0)) {
        if (it->widget()) it->widget()->deleteLater();
        delete it;
    }
    const auto &p = Theme::instance().palette();
    m_emptyLabel->setStyleSheet(QStringLiteral("color: %1; padding: 32px; background: transparent;").arg(p.onSurfaceVariant.name()));
    m_emptyLabel->setVisible(m_items.isEmpty());

    for (const auto &n : m_items) {
        auto *row = new Surface(Surface::High, 10, this);
        auto *cl = new QHBoxLayout(row);
        cl->setContentsMargins(12, 10, 10, 10);
        cl->setSpacing(10);

        auto *ic = new QLabel(row);
        ic->setFixedSize(28, 28);
        ic->setAlignment(Qt::AlignCenter);
        ic->setPixmap(Icon::pixmap(n.icon.isEmpty() ? QStringLiteral("bell") : n.icon, 15, p.onPrimaryContainer));
        ic->setStyleSheet(QStringLiteral("background: %1; border-radius: 7px;").arg(p.primaryContainer.name()));
        cl->addWidget(ic, 0, Qt::AlignTop);

        auto *col = new QVBoxLayout();
        col->setSpacing(2);
        auto *meta = new QLabel(QStringLiteral("%1  ·  %2").arg(n.app, n.time.toString(QStringLiteral("HH:mm"))), row);
        meta->setFont(Theme::instance().font(TypeRole::LabelMedium));
        meta->setStyleSheet(QStringLiteral("color: %1; background: transparent;").arg(p.onSurfaceVariant.name()));
        auto *t = new QLabel(n.title, row);
        t->setFont(Theme::instance().font(TypeRole::TitleMedium));
        t->setWordWrap(true);
        t->setStyleSheet(QStringLiteral("color: %1; background: transparent;").arg(p.onSurface.name()));
        col->addWidget(meta);
        col->addWidget(t);
        if (!n.body.isEmpty()) {
            auto *b = new QLabel(n.body, row);
            b->setWordWrap(true);
            b->setStyleSheet(QStringLiteral("color: %1; font-size: 12px; background: transparent;").arg(p.onSurfaceVariant.name()));
            col->addWidget(b);
        }
        cl->addLayout(col, 1);

        auto *dismiss = new IconButton(QStringLiteral("close"), 24, 12, IconButton::Standard, row);
        int nid = n.id;
        connect(dismiss, &QAbstractButton::clicked, this, [this, nid]() {
            for (int i = 0; i < m_items.size(); ++i) {
                if (m_items[i].id == nid) { m_items.removeAt(i); break; }
            }
            rebuildList();
            emit countChanged(m_items.size());
        });
        cl->addWidget(dismiss, 0, Qt::AlignTop);
        m_listLayout->addWidget(row);
    }
    update();
}

void NotificationCenter::popupAt(const QRect &screenGeom) {
    const int h = qMin(384, qMax(240, screenGeom.height() - 80));
    setFixedSize(qMin(344, screenGeom.width() - 24), h);
    QSettings ds(QDir::homePath() + QStringLiteral("/.config/velqi/desktop.conf"), QSettings::IniFormat);
    const bool topShelf = (ds.value(QStringLiteral("shelf_position"), QStringLiteral("bottom")).toString() == QLatin1String("top"));
    const int px = qMax(screenGeom.x() + 8, screenGeom.x() + screenGeom.width() - width() - 12);
    const int py = topShelf ? (screenGeom.y() + 60) : qMax(screenGeom.y() + 8, screenGeom.y() + screenGeom.height() - height() - 60);
    move(px, py);
    applyRoundedMask(this, 14);
    show();
    Motion::enter(this,QPoint(0,topShelf?-8:8));
    raise();
    activateWindow();
}

void NotificationCenter::resizeEvent(QResizeEvent *e) { QWidget::resizeEvent(e); applyRoundedMask(this, 14); }

void NotificationCenter::paintEvent(QPaintEvent *) {
    QPainter pt(this);
    pt.setRenderHint(QPainter::Antialiasing, Performance::instance().settings().antialiasing);
    const auto &p = Theme::instance().palette();
    pt.fillRect(rect(), p.surfaceContainer);
    QPainterPath path;
    path.addRoundedRect(QRectF(rect()).adjusted(0.75, 0.75, -0.75, -0.75), 14, 14);
    pt.setPen(QPen(p.outlineVariant, 1.0));
    pt.drawPath(path);
}

// ============================================================
// ToastPopup
// ============================================================
ToastPopup::ToastPopup(const NotificationItem &item, const QRect &screenGeom, QWidget *parent)
    : QWidget(parent, Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::WindowDoesNotAcceptFocus) {
    setAttribute(Qt::WA_DeleteOnClose);
    setFixedWidth(qMin(332,QApplication::primaryScreen()->availableGeometry().width()-16));
    setCursor(Qt::PointingHandCursor);

    const auto &p = Theme::instance().palette();
    auto *lay = new QHBoxLayout(this);
    lay->setContentsMargins(14, 12, 14, 12);
    lay->setSpacing(11);

    auto *ic = new QLabel(this);
    ic->setFixedSize(34, 34);
    ic->setAlignment(Qt::AlignCenter);
    ic->setPixmap(Icon::pixmap(item.icon.isEmpty() ? QStringLiteral("bell") : item.icon, 17, p.onPrimaryContainer));
    ic->setStyleSheet(QStringLiteral("background: %1; border-radius: 9px;").arg(p.primaryContainer.name()));
    lay->addWidget(ic, 0, Qt::AlignTop);

    auto *col = new QVBoxLayout();
    col->setSpacing(2);
    auto *appLbl = new QLabel(item.app, this);
    appLbl->setFont(Theme::instance().font(TypeRole::LabelMedium));
    appLbl->setStyleSheet(QStringLiteral("color: %1; background: transparent;").arg(p.onSurfaceVariant.name()));
    auto *t = new QLabel(item.title, this);
    t->setFont(Theme::instance().font(TypeRole::TitleMedium));
    t->setStyleSheet(QStringLiteral("color: %1; background: transparent;").arg(p.onSurface.name()));
    col->addWidget(appLbl);
    col->addWidget(t);
    if (!item.body.isEmpty()) {
        auto *b = new QLabel(item.body, this);
        b->setWordWrap(true);
        b->setStyleSheet(QStringLiteral("color: %1; font-size: 12px; background: transparent;").arg(p.onSurfaceVariant.name()));
        col->addWidget(b);
    }
    lay->addLayout(col, 1);

    adjustSize();
    QSettings ds(QDir::homePath() + QStringLiteral("/.config/velqi/desktop.conf"), QSettings::IniFormat);
    const bool topShelf = (ds.value(QStringLiteral("shelf_position"), QStringLiteral("bottom")).toString() == QLatin1String("top"));
    int tx = screenGeom.x() + screenGeom.width() - width() - 16;
    int ty = screenGeom.y() + (topShelf ? 64 : 16);
    const auto &ps = Performance::instance().settings();
    if (ps.animationsEnabled) {
        move(tx, ty - 18);
        show();
        auto *anim = new QPropertyAnimation(this, "pos", this);
        anim->setDuration(qMax(80, ps.animationDurationMs));
        anim->setStartValue(QPoint(tx, ty - 18));
        anim->setEndValue(QPoint(tx, ty));
        anim->setEasingCurve(QEasingCurve::OutCubic);
        anim->start(QAbstractAnimation::DeleteWhenStopped);
    } else {
        move(tx, ty);
        show();
    }

    QTimer::singleShot(4500, this, &QWidget::close);
}

void ToastPopup::resizeEvent(QResizeEvent *e) { QWidget::resizeEvent(e); applyRoundedMask(this, 14); }
void ToastPopup::mousePressEvent(QMouseEvent *) { close(); }

void ToastPopup::paintEvent(QPaintEvent *) {
    QPainter pt(this);
    pt.setRenderHint(QPainter::Antialiasing, Performance::instance().settings().antialiasing);
    const auto &p = Theme::instance().palette();
    pt.fillRect(rect(), p.surfaceContainer);
    QPainterPath path;
    path.addRoundedRect(QRectF(rect()).adjusted(0.75, 0.75, -0.75, -0.75), 14, 14);
    pt.setPen(QPen(p.outlineVariant, 1.0));
    pt.drawPath(path);
}

// ============================================================
// VelqiShelf (Restrained ChromeOS-inspired Top/Bottom Shelf)
// ============================================================
VelqiShelf::VelqiShelf(QWidget *parent)
    : QWidget(parent, Qt::Window | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint) {
    setFixedHeight(Platform::instance().shelfHeight());

    m_rootLayout = new QHBoxLayout(this);
    m_rootLayout->setContentsMargins(10, 4, 10, 4);
    m_rootLayout->setSpacing(6);

    // Left: Minimalist Velqi V-mark launcher button + optional Workspace pills
    m_launcherBtn = new IconButton(QStringLiteral("velqi-logo"), Platform::instance().isTouchMode() ? 44 : 38, 25, IconButton::Tonal, this);
    m_launcherBtn->setAccessibleName("Applications");
    m_launcherBtn->setToolTip(QStringLiteral("Applications (Super)"));
    connect(m_launcherBtn, &QAbstractButton::clicked, this, &VelqiShelf::toggleLauncher);
    m_rootLayout->addWidget(m_launcherBtn);

    m_wsHost = new QWidget(this);
    m_wsLayout = new QHBoxLayout(m_wsHost);
    m_wsLayout->setContentsMargins(2, 0, 2, 0);
    m_wsLayout->setSpacing(4);
    m_rootLayout->addWidget(m_wsHost);

    m_rootLayout->addStretch(1);

    // Center: Pinned + Running Flat-Silhouette App Icons
    m_appsHost = new QWidget(this);
    m_appsLayout = new QHBoxLayout(m_appsHost);
    m_appsLayout->setContentsMargins(0, 0, 0, 0);
    m_appsLayout->setSpacing(5);
    m_rootLayout->addWidget(m_appsHost);

    m_rootLayout->addStretch(1);

    m_dateBtn = new QPushButton(this);
    m_dateBtn->setCursor(Qt::PointingHandCursor);
    m_dateBtn->setFixedHeight(34);
    connect(m_dateBtn, &QPushButton::clicked, this, &VelqiShelf::toggleNotifications);
    m_rootLayout->addWidget(m_dateBtn);

    m_statusBtn = new QPushButton(this);
    m_statusBtn->setCursor(Qt::PointingHandCursor);
    m_statusBtn->setMinimumWidth(84);
    m_statusBtn->setFixedHeight(34);
    m_statusLayout = new QHBoxLayout(m_statusBtn);
    m_statusLayout->setContentsMargins(10, 0, 10, 0);
    m_statusLayout->setSpacing(6);
    m_netIcon = new QLabel(m_statusBtn);
    m_netIcon->setAttribute(Qt::WA_TransparentForMouseEvents);
    m_netIcon->setStyleSheet(QStringLiteral("background: transparent;"));
    m_volIcon = new QLabel(m_statusBtn);
    m_volIcon->setAttribute(Qt::WA_TransparentForMouseEvents);
    m_volIcon->setStyleSheet(QStringLiteral("background: transparent;"));
    m_clockLbl = new QLabel(m_statusBtn);
    m_clockLbl->setAttribute(Qt::WA_TransparentForMouseEvents);
    m_clockLbl->setFont(Theme::instance().font(TypeRole::LabelLarge));
    m_statusLayout->addWidget(m_netIcon);
    m_statusLayout->addWidget(m_volIcon);
    m_statusLayout->addWidget(m_clockLbl);
    connect(m_statusBtn, &QPushButton::clicked, this, &VelqiShelf::toggleQuickSettings);
    m_rootLayout->addWidget(m_statusBtn);

    m_notifBtn = new QPushButton(this);
    m_notifBtn->setCursor(Qt::PointingHandCursor);
    m_notifBtn->setFixedSize(34, 34);
    connect(m_notifBtn, &QPushButton::clicked, this, &VelqiShelf::toggleNotifications);
    m_rootLayout->addWidget(m_notifBtn);

    // Event-driven X11 window list updates + low-frequency adaptive fallback poll
    m_debounceTimer.setSingleShot(true);
    connect(&m_debounceTimer, &QTimer::timeout, this, [this]() {
        refreshWindows();
        refreshWorkspaces();
    });

    X11Helper::subscribeRootWindowEvents();
    m_x11Filter = new ShelfX11EventFilter([this]() {
        if (!m_debounceTimer.isActive())
            m_debounceTimer.start(35);
    });
    if (qApp) qApp->installNativeEventFilter(m_x11Filter);

    connect(&m_pollTimer, &QTimer::timeout, this, [this]() {
        refreshWindows();
        refreshWorkspaces();
    });
    m_clockTimer.setSingleShot(true);
    connect(&m_clockTimer, &QTimer::timeout, this, &VelqiShelf::updateClockText);

    connect(&Theme::instance(), &Theme::changed, this, [this]() {
        m_lastWindows.clear();
        m_lastWsCount = -1;
        applyShelfStyle();
        updateClockText();
        refreshWindows(true);
        refreshWorkspaces();
        update();
    });
    connect(&Platform::instance(), &Platform::inputModeChanged, this, [this](InputMode) {
        applyInputMode();
        if (QScreen *scr = QApplication::primaryScreen()) reposition(scr->geometry());
    });
    connect(&Performance::instance(), &Performance::changed, this, &VelqiShelf::applyPerformanceSettings);

    reloadDesktopConfig();
    applyPerformanceSettings();
    applyInputMode();
    applyShelfStyle();
    updateClockText();
    refreshWindows(true);
    refreshWorkspaces();
}

void VelqiShelf::applyInputMode() {
    const auto &plat = Platform::instance();
    const bool touch = plat.isTouchMode();
    setFixedHeight(plat.shelfHeight());
    m_launcherBtn->setButtonSize(touch ? 44 : 38, touch ? 26 : 24);
    const int ctlH = touch ? 42 : 34;
    m_dateBtn->setFixedHeight(ctlH);
    m_statusBtn->setFixedHeight(ctlH);
    m_notifBtn->setFixedSize(ctlH, ctlH);
    m_appsLayout->setSpacing(m_narrowPortrait ? 2 : (touch ? 8 : 5));
    update();
}

void VelqiShelf::reloadDesktopConfig() {
    QSettings ds(QDir::homePath() + QStringLiteral("/.config/velqi/desktop.conf"), QSettings::IniFormat);
    m_topEdge = (ds.value(QStringLiteral("shelf_position"), QStringLiteral("bottom")).toString() == QLatin1String("top"));
    const QStringList defPinned = {
        QStringLiteral("browser"), QStringLiteral("files"), QStringLiteral("terminal"),
        QStringLiteral("store"), QStringLiteral("notes"), QStringLiteral("gallery"),
        QStringLiteral("settings")
    };
    const QString pinnedRaw = ds.value(QStringLiteral("pinned_apps"), defPinned.join(',')).toString();
    m_pinnedKeys = pinnedRaw.split(',', Qt::SkipEmptyParts);
    if (!ds.contains("pinned_apps")) m_pinnedKeys = defPinned;

    const int desiredWs = qBound(1, ds.value(QStringLiteral("workspaces"), 2).toInt(), 4);
    if (X11Helper::desktopCount() != desiredWs) {
        X11Helper::setDesktopCount(desiredWs);
    }

    QSettings dt(QDir::homePath() + QStringLiteral("/.config/velqi/datetime.conf"), QSettings::IniFormat);
    m_use12Hour = dt.value(QStringLiteral("format_12h"), false).toBool();
    m_lastTimeStr.clear();
    m_lastWindows.clear();
    m_lastWsCount = -1;
    applyInputMode();
    updateClockText();
    refreshWindows(true);
    refreshWorkspaces();
    update();
}

void VelqiShelf::applyPerformanceSettings() {
    m_pollTimer.start(Performance::instance().settings().shellFallbackPollMs);
}

void VelqiShelf::reposition(const QRect &screenGeom) {
    const bool compact = screenGeom.width() < 700;
    const bool narrow = screenGeom.width() < 560;
    const bool changedLayout = (compact != m_compactScreen) || (narrow != m_narrowPortrait);
    m_compactScreen = compact;
    m_narrowPortrait = narrow;

    if (m_rootLayout) {
        m_rootLayout->setContentsMargins(narrow ? 6 : 10, 4, narrow ? 6 : 10, 4);
        m_rootLayout->setSpacing(narrow ? 4 : 6);
    }
    if (m_statusLayout) {
        m_statusLayout->setContentsMargins(narrow ? 8 : 10, 0, narrow ? 8 : 10, 0);
        m_statusLayout->setSpacing(narrow ? 4 : 6);
    }
    m_appsLayout->setSpacing(narrow ? 2 : (Platform::instance().isTouchMode() ? 8 : 5));

    m_dateBtn->setVisible(!compact);
    m_netIcon->setVisible(!compact && !Platform::instance().isAndroid());
    m_volIcon->setVisible(screenGeom.width()>=460);
    m_wsHost->setVisible(!compact && X11Helper::desktopCount() > 1);
    m_statusBtn->setMinimumWidth(narrow ? 80 : (compact ? 88 : 96));

    const int y = m_topEdge ? screenGeom.y() : (screenGeom.y() + screenGeom.height() - height());
    setFixedWidth(screenGeom.width());
    setGeometry(screenGeom.x(), y, screenGeom.width(), height());
    X11Helper::setDockWindow(this, height(), screenGeom.x(), screenGeom.x() + screenGeom.width(), m_topEdge);
    if (changedLayout) {
        refreshWindows(true);
    }
    update();
}

void VelqiShelf::setNotificationCount(int count) { m_notifCount = count; applyShelfStyle(); }
void VelqiShelf::setLauncherOpen(bool open) { m_launcherBtn->setActive(open); }
void VelqiShelf::setQuickSettingsOpen(bool open) { m_quickOpen = open; applyShelfStyle(); }
void VelqiShelf::setNotifsOpen(bool open) { m_notifsOpen = open; applyShelfStyle(); }

static QHash<QString, QString> windowIcons;
static QStringList desktopDirs() {
    QStringList dirs = QStandardPaths::standardLocations(QStandardPaths::ApplicationsLocation);
    dirs << Platform::instance().prefixPath() + "/share/applications";
    dirs.removeDuplicates();
    return dirs;
}
static void indexWindowIcons() {
    Icon::clearCache();
    windowIcons.clear();
    for (const auto &root : desktopDirs()) {
        QDir dir(root);
        for (const auto &file : dir.entryList({"*.desktop"}, QDir::Files)) {
            QSettings entry(dir.filePath(file), QSettings::IniFormat);
            entry.beginGroup("Desktop Entry");
            const auto icon = entry.value("Icon").toString();
            if (icon.isEmpty()) continue;
            const auto exe = QFileInfo(entry.value("Exec").toString().section(' ',0,0)).fileName();
            for (QString alias : {file.left(file.size()-8), entry.value("StartupWMClass").toString(), exe}) {
                alias = alias.toLower();
                if (!alias.isEmpty() && alias != "env" && !alias.startsWith("velqi-") && !windowIcons.contains(alias))
                    windowIcons.insert(alias, icon);
            }
        }
    }
}

QString VelqiShelf::keyForWindow(const XWindowInfo &w) const {
    const QString c = w.wmClass.toLower();
    if (c.contains("firefox")) return QStringLiteral("browser");
    if (windowIcons.contains(c)) return windowIcons.value(c);
    if (c.contains("browser") || c.contains("epiphany") || c.contains("chromium"))
        return QStringLiteral("browser");
    if (c.contains("files"))     return QStringLiteral("files");
    if (c.contains("settings"))  return QStringLiteral("settings");
    if (c.contains("terminal"))  return QStringLiteral("terminal");
    if (c.contains("store"))     return QStringLiteral("store");
    if (c.contains("sysmon"))    return QStringLiteral("sysmon");
    if (c.contains("notes"))     return QStringLiteral("notes");
    if (c.contains("gallery"))   return QStringLiteral("gallery");
    if (c.contains("calc"))      return QStringLiteral("calc");
    if (c.contains("clock"))     return QStringLiteral("clock");
    if (c.contains("archive"))   return QStringLiteral("archive");
    if (c.contains("updates"))   return QStringLiteral("updates");
    if (c.contains("installer")) return QStringLiteral("installer");
    if (c.contains("setup"))     return QStringLiteral("setup");
    return c.isEmpty() ? QStringLiteral("velqi") : c;
}

void VelqiShelf::refreshWorkspaces() {
    const int count = X11Helper::desktopCount();
    const int cur = X11Helper::currentDesktop();
    if (count == m_lastWsCount && cur == m_lastWsCur) return;
    m_lastWsCount = count;
    m_lastWsCur = cur;

    while (QLayoutItem *it = m_wsLayout->takeAt(0)) {
        if (it->widget()) it->widget()->deleteLater();
        delete it;
    }
    m_wsHost->setVisible(!m_compactScreen && count > 1);
    if (count <= 1) return;

    const auto &p = Theme::instance().palette();
    for (int i = 0; i < count; ++i) {
        auto *btn = new QPushButton(QString::number(i + 1), m_wsHost);
        btn->setCursor(Qt::PointingHandCursor);
        btn->setFixedSize(26, 26);
        btn->setToolTip(QStringLiteral("Workspace %1").arg(i + 1));
        const bool active = (i == cur);
        btn->setStyleSheet(QStringLiteral(
            "QPushButton { background: %1; color: %2; border: none; border-radius: 7px; font-size: 11px; font-weight: 600; }"
            "QPushButton:hover { background: %3; }"
        ).arg(active ? p.primaryContainer.name() : QStringLiteral("transparent"),
              active ? p.onPrimaryContainer.name() : p.onSurfaceVariant.name(),
              active ? p.primaryContainer.name() : p.surfaceContainerHigh.name()));
        connect(btn, &QPushButton::clicked, this, [i]() { X11Helper::setCurrentDesktop(i); });
        m_wsLayout->addWidget(btn);
    }
}

void VelqiShelf::refreshWindows(bool force) {
    auto wins = X11Helper::listWindows();
    bool same = !force && (wins.size() == m_lastWindows.size());
    if (same) {
        for (int i = 0; i < wins.size(); ++i) {
            if (wins[i].wid != m_lastWindows[i].wid || wins[i].active != m_lastWindows[i].active) {
                same = false; break;
            }
        }
    }
    if (same && m_appsLayout->count() > 0) return;
    m_lastWindows = wins;

    while (QLayoutItem *it = m_appsLayout->takeAt(0)) {
        if (it->widget()) it->widget()->deleteLater();
        delete it;
    }

    struct AppDef { QString key; QString name; QString cmd; };
    const QString browserCmd = Platform::instance().isAndroid() ? QStringLiteral("velqi-browser") : QStringLiteral("defaultbrowser");
    const QList<AppDef> catalog = {
        {QStringLiteral("browser"),   QStringLiteral("Web Browser"),    browserCmd},
        {QStringLiteral("files"),     QStringLiteral("Files"),          QStringLiteral("velqi-files")},
        {QStringLiteral("terminal"),  QStringLiteral("Terminal"),       QStringLiteral("velqi-terminal")},
        {QStringLiteral("store"),     QStringLiteral("Velqi Store"),    QStringLiteral("velqi-store")},
        {QStringLiteral("notes"),     QStringLiteral("Notes"),          QStringLiteral("velqi-notes")},
        {QStringLiteral("gallery"),   QStringLiteral("Gallery"),        QStringLiteral("velqi-gallery")},
        {QStringLiteral("sysmon"),    QStringLiteral("System Monitor"), QStringLiteral("velqi-sysmon")},
        {QStringLiteral("calc"),      QStringLiteral("Calculator"),     QStringLiteral("velqi-calc")},
        {QStringLiteral("clock"),     QStringLiteral("Clock"),          QStringLiteral("velqi-clock")},
        {QStringLiteral("archive"),   QStringLiteral("Archive Manager"),QStringLiteral("velqi-archive")},
        {QStringLiteral("updates"),   QStringLiteral("Software Updates"),QStringLiteral("velqi-updates")},
        {QStringLiteral("installer"), QStringLiteral("Install Velqi OS"),QStringLiteral("velqi-installer")},
        {QStringLiteral("settings"),  QStringLiteral("Settings"),       QStringLiteral("velqi-settings")}
    };

    const int capacity=qBound(1,(width()-(m_compactScreen?202:390))/(48+m_appsLayout->spacing()),14);
    const int overflowExtra=qMin(qMax(0,capacity-2),int(wins.size()));
    const int maxIcons=capacity-overflowExtra;
    int shownIcons = 0;
    QSet<uint64_t> matchedWids;
    for (const QString &pinKey : m_pinnedKeys) {
        if (shownIcons >= maxIcons) break;
        const QString key = pinKey.trimmed();
        if (Platform::instance().isAndroid() && key == QLatin1String("installer")) continue;
        AppDef def{key, key, QStringLiteral("velqi-") + key};
        for (const auto &c : catalog) {
            if (c.key == key) { def = c; break; }
        }
        QSettings layout(layoutPath(), QSettings::IniFormat);
        layout.beginGroup("pins/"+key);
        def.cmd=layout.value("exec",def.cmd).toString();
        def.name=layout.value("name",def.name).toString();
        const QString appIcon=layout.value("icon",key).toString();
        uint64_t foundWid = 0;
        bool isActive = false;
        for (const auto &w : wins) {
            if (keyForWindow(w) == def.key || keyForWindow(w)==appIcon) {
                foundWid = w.wid;
                isActive = isActive || w.active;
                matchedWids.insert(w.wid);
            }
        }
        auto *btn = new ShelfAppButton(def.key == "browser" ? windowIcons.value("firefox-esr", windowIcons.value("firefox", def.key)) : appIcon, def.name, m_appsHost);
        btn->setRunningState(foundWid != 0, isActive);
        btn->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(btn,&QWidget::customContextMenuRequested,btn,[btn,key](QPoint pt) {
            QMenu menu;
            auto *left=menu.addAction("Move left");
            auto *right=menu.addAction("Move right");
            auto *remove=menu.addAction("Unpin from taskbar");
            auto *act=menu.exec(btn->mapToGlobal(pt));
            if (act) changePin(key,act==remove?0:act==left?-1:act==right?1:0);
        });
        new Placement(btn,[key,btn](QPoint pt){
            changePin(key,pt.x()<btn->mapToGlobal(QPoint()).x()?-1:1);
        });
        QString cmd = def.cmd;
        connect(btn, &QAbstractButton::clicked, this, [foundWid, isActive, cmd]() {
            if (foundWid != 0) X11Helper::activateOrToggleWindow(foundWid, isActive);
            else launchCommand(cmd);
        });
        m_appsLayout->addWidget(btn);
        ++shownIcons;
    }

    for (const auto &w : wins) {
        if (matchedWids.contains(w.wid)) continue;
        if (shownIcons >= maxIcons + overflowExtra) break;
        QString key = keyForWindow(w);
        auto *btn = new ShelfAppButton(key, w.title, m_appsHost);
        btn->setRunningState(true, w.active);
        uint64_t wid = w.wid;
        bool act = w.active;
        connect(btn, &QAbstractButton::clicked, this, [wid, act]() {
            X11Helper::activateOrToggleWindow(wid, act);
        });
        m_appsLayout->addWidget(btn);
        ++shownIcons;
    }
}

void VelqiShelf::applyShelfStyle() {
    const auto &p = Theme::instance().palette();

    m_dateBtn->setStyleSheet(QStringLiteral(
        "QPushButton { background: transparent; color: %1; border: none; border-radius: 8px; padding: 0 10px; font-weight: 500; font-size: 13px; }"
        "QPushButton:hover { background: %2; }"
    ).arg(p.onSurface.name(), p.surfaceContainerHigh.name()));

    const QColor stBg = m_quickOpen ? p.primaryContainer : p.surfaceContainerHigh;
    const QColor stFg = m_quickOpen ? p.onPrimaryContainer : p.onSurface;
    m_statusBtn->setStyleSheet(QStringLiteral(
        "QPushButton { background: %1; border: none; border-radius: 16px; padding: 0px; }"
        "QPushButton:hover { background: %2; }"
    ).arg(stBg.name(), Theme::blend(stBg, stFg, 0.08).name()));
    m_netIcon->setPixmap(Icon::pixmap(QStringLiteral("network"), 15, stFg));
    m_volIcon->setPixmap(Icon::pixmap(QStringLiteral("volume"), 15, stFg));
    m_clockLbl->setStyleSheet(QStringLiteral("color: %1; background: transparent;").arg(stFg.name()));

    if (m_notifCount > 0) {
        m_notifBtn->setIcon(QIcon());
        m_notifBtn->setText(QString::number(m_notifCount));
        m_notifBtn->setStyleSheet(QStringLiteral(
            "QPushButton { background: %1; color: %2; border: none; border-radius: 8px; font-weight: 600; font-size: 12px; }"
        ).arg(p.primaryContainer.name(), p.onPrimaryContainer.name()));
    } else {
        m_notifBtn->setText(QString());
        const QColor nBg = m_notifsOpen ? p.primaryContainer : Qt::transparent;
        const QColor nFg = m_notifsOpen ? p.onPrimaryContainer : p.onSurfaceVariant;
        m_notifBtn->setIcon(Icon::load(QStringLiteral("bell"), 16, nFg));
        m_notifBtn->setIconSize(QSize(16, 16));
        m_notifBtn->setStyleSheet(QStringLiteral(
            "QPushButton { background: %1; border: none; border-radius: 8px; }"
            "QPushButton:hover { background: %2; }"
        ).arg(nBg.alpha() == 0 ? QStringLiteral("transparent") : nBg.name(), p.surfaceContainerHigh.name()));
    }
}

void VelqiShelf::updateClockText() {
    const auto now = QDateTime::currentDateTime();
    const QString dateStr = now.toString(QStringLiteral("ddd, MMM d"));
    const QString timeStr = now.toString(m_use12Hour ? QStringLiteral("h:mm AP") : QStringLiteral("HH:mm"));
    if (dateStr != m_lastDateStr) {
        m_lastDateStr = dateStr;
        m_dateBtn->setText(dateStr);
    }
    if (timeStr != m_lastTimeStr) {
        m_lastTimeStr = timeStr;
        m_clockLbl->setText(timeStr);
    }
    const int msToNextMin = qMax(1000, (60 - now.time().second()) * 1000 - now.time().msec() + 150);
    m_clockTimer.start(msToNextMin);
}

void VelqiShelf::paintEvent(QPaintEvent *) {
    QPainter pt(this);
    const auto &p = Theme::instance().palette();
    pt.fillRect(rect(),p.surfaceContainerLowest);
    pt.setRenderHint(QPainter::Antialiasing);
    pt.setPen(Qt::NoPen);
    pt.setBrush(p.surfaceContainer);
    if(m_appsHost->width()>0)
        pt.drawRoundedRect(m_appsHost->geometry().adjusted(-3,0,3,0),18,18);
    pt.fillRect(0, m_topEdge ? (height() - 1) : 0, width(), 1, p.outlineVariant);
}

// ============================================================
// ShellController (Lazy-loads popups on first use for fast boot & low RAM)
// ============================================================
ShellController::ShellController(QObject *parent) : QObject(parent) {}

QRect ShellController::screenRect() const {
    QScreen *scr = QApplication::primaryScreen();
    return scr ? scr->geometry() : QRect(0, 0, 1280, 720);
}

AppLauncher *ShellController::ensureLauncher() {
    if (!m_launcher) {
        m_launcher = new AppLauncher();
        connect(m_launcher, &AppLauncher::appLaunched, this, [this]() { m_shelf->setLauncherOpen(false); });
        connect(m_launcher, &AppLauncher::powerMenuRequested, this, &ShellController::showPowerMenu);
    }
    return m_launcher;
}

QuickSettingsPanel *ShellController::ensureQuickSettings() {
    if (!m_quick) {
        m_quick = new QuickSettingsPanel();
        connect(m_quick, &QuickSettingsPanel::powerMenuRequested, this, &ShellController::showPowerMenu);
        connect(m_quick, &QuickSettingsPanel::openSettingsRequested, this, [](const QString &page) {
            if (page.isEmpty()) launchCommand(QStringLiteral("velqi-settings"));
            else QProcess::startDetached(QStringLiteral("velqi-settings"), {QStringLiteral("--page"), page});
        });
        connect(m_quick, &QuickSettingsPanel::dndChanged, this, [this](bool on) {
            m_dnd = on;
            if (m_notifs) m_notifs->setDoNotDisturb(on);
        });
    }
    return m_quick;
}

NotificationCenter *ShellController::ensureNotifs() {
    if (!m_notifs) {
        m_notifs = new NotificationCenter();
        m_notifs->setDoNotDisturb(m_dnd);
        connect(m_notifs, &NotificationCenter::countChanged, m_shelf, &VelqiShelf::setNotificationCount);
    }
    return m_notifs;
}

void ShellController::start() {
    (void)Performance::instance();
    (void)Platform::instance();
    Theme::instance().applyToApplication();

    m_canvas = new DesktopCanvas();
    connect(m_canvas, &DesktopCanvas::openSettingsRequested, this, [](const QString &page) {
        if (page.isEmpty()) launchCommand(QStringLiteral("velqi-settings"));
        else QProcess::startDetached(QStringLiteral("velqi-settings"), {QStringLiteral("--page"), page});
    });
    connect(m_canvas, &DesktopCanvas::powerMenuRequested, this, &ShellController::showPowerMenu);

    if (qEnvironmentVariableIsSet("VELQI_LIVE") && !Platform::instance().isAndroid()) {
        auto install = [] {
            if (!QProcess::startDetached(QStringLiteral("velqi-installer"), QStringList{}))
                QMessageBox::warning(nullptr, QStringLiteral("Install Velqi OS"),
                                     QStringLiteral("The installer could not start. Check the live media."));
        };
        auto *shortcut = new Button(QStringLiteral("Install Velqi OS"), Button::Tonal, m_canvas);
        shortcut->setIconName(QStringLiteral("installer"), 20);
        shortcut->move(20, 72);
        shortcut->adjustSize();
        connect(shortcut, &QAbstractButton::clicked, m_canvas, install);
        QTimer::singleShot(350, m_canvas, [install] {
            auto *dialog = new QDialog;
            dialog->setAttribute(Qt::WA_DeleteOnClose);
            dialog->setWindowTitle(QStringLiteral("Welcome to Velqi OS"));
            auto *layout = new QVBoxLayout(dialog);
            layout->setContentsMargins(24,22,24,22);
            layout->setSpacing(14);
            auto *title = new QLabel(QStringLiteral("Welcome to Velqi OS"));
            title->setFont(Theme::instance().font(TypeRole::HeadlineMedium));
            layout->addWidget(title);
            layout->addWidget(new QLabel(QStringLiteral("Try a temporary session. Changes are lost on restart.\nInstall to a disk to keep your apps, files and settings.")));
            auto *actions = new QHBoxLayout;
            auto *live = new Button(QStringLiteral("Try Velqi OS"), Button::Tonal, dialog);
            auto *disk = new Button(QStringLiteral("Install Velqi OS"), Button::Filled, dialog);
            actions->addWidget(live);
            actions->addWidget(disk);
            layout->addLayout(actions);
            QObject::connect(live, &QAbstractButton::clicked, dialog, &QDialog::accept);
            QObject::connect(disk, &QAbstractButton::clicked, dialog, [dialog, install] {
                dialog->accept();
                install();
            });
            dialog->show();
            live->setFocus();
        });
    }
    indexWindowIcons();
    m_shelf = new VelqiShelf();
    auto *watcher = new QFileSystemWatcher(this);
    auto *reload = new QTimer(this);
    reload->setSingleShot(true);
    auto refresh = [this, watcher] {
        indexWindowIcons();
        QStringList dirs = desktopDirs();
        for (const auto &base : QStandardPaths::standardLocations(QStandardPaths::GenericDataLocation))
            dirs << base + "/icons/hicolor" << base + "/pixmaps";
        for (const auto &dir : dirs)
            if (QDir(dir).exists() && !watcher->directories().contains(dir)) watcher->addPath(dir);
        if (m_launcher) m_launcher->reloadApps();
        m_canvas->loadShortcuts();
        m_shelf->reloadDesktopConfig();
    };
    connect(watcher, &QFileSystemWatcher::directoryChanged, reload, [reload] { reload->start(800); });
    connect(reload, &QTimer::timeout, this, refresh);
    refresh();

    connect(m_canvas, &DesktopCanvas::desktopClicked, this, &ShellController::hidePopups);
    connect(m_shelf, &VelqiShelf::toggleLauncher, this, [this]() {
        bool was = (m_launcher && m_launcher->isVisible());
        hidePopups();
        if (!was) { ensureLauncher()->popupAt(screenRect()); m_shelf->setLauncherOpen(true); }
    });
    connect(m_shelf, &VelqiShelf::toggleQuickSettings, this, [this]() {
        bool was = (m_quick && m_quick->isVisible());
        hidePopups();
        if (!was) { ensureQuickSettings()->popupAt(screenRect()); m_shelf->setQuickSettingsOpen(true); }
    });
    connect(m_shelf, &VelqiShelf::toggleNotifications, this, [this]() {
        bool was = (m_notifs && m_notifs->isVisible());
        hidePopups();
        if (!was) { ensureNotifs()->popupAt(screenRect()); m_shelf->setNotifsOpen(true); }
    });

    auto repositionAll = [this]() {
        hidePopups();
        m_canvas->refreshGeometry();
        m_shelf->reposition(screenRect());
    };
    if (QScreen *scr = QApplication::primaryScreen())
        connect(scr, &QScreen::geometryChanged, this, repositionAll);

    repositionAll();
    m_canvas->show();
    m_shelf->show();
    repositionAll();

    connect(&m_ipc, &IpcServer::messageReceived, this, &ShellController::handleIpc, Qt::QueuedConnection);
    m_ipc.start();

    QTimer::singleShot(0, this, []() {
        QFile up(QStringLiteral("/proc/uptime"));
        QByteArray upStr = "0";
        if (up.open(QIODevice::ReadOnly))
            upStr = up.readLine().split(' ').value(0).trimmed();
        QFile prof(QStringLiteral("/tmp/velqi-boot-profile.log"));
        if (prof.open(QIODevice::Append)) {
            prof.write("desktop_ready ");
            prof.write(upStr);
            prof.write("\n");
        }
        if (!Platform::instance().isAndroid() &&
            QFile::exists(QStringLiteral("/usr/sbin/velqi-deferred-init")) &&
            !QFile::exists(QStringLiteral("/run/velqi-deferred-started"))) {
            QProcess::startDetached(QStringLiteral("/usr/sbin/velqi-deferred-init"), {});
        }
    });
}

void ShellController::hidePopups() {
    if (m_launcher) m_launcher->hide();
    if (m_quick) m_quick->hide();
    if (m_notifs) m_notifs->hide();
    m_shelf->setLauncherOpen(false);
    m_shelf->setQuickSettingsOpen(false);
    m_shelf->setNotifsOpen(false);
}

void ShellController::triggerLock() {
    hidePopups();
    QProcess::startDetached(QStringLiteral("velqi-lock"), {QStringLiteral("--mode"), QStringLiteral("lock")});
}

void ShellController::showPowerMenu() {
    if (m_powerMenuOpen) return;
    m_powerMenuOpen = true;
    hidePopups();
    PowerMenuDialog dlg;
    const int res = dlg.exec();
    m_powerMenuOpen = false;
    if (res == QDialog::Accepted) {
        const auto act = dlg.selectedAction();
        if (act == PowerMenuDialog::Lock) triggerLock();
        else PowerMenuDialog::executeAction(act);
    }
}

void ShellController::handleIpc(const QJsonObject &msg) {
    const QString type = msg.value(QStringLiteral("type")).toString();
    if (type == QStringLiteral("notify")) {
        NotificationItem item;
        item.id = m_nextNotifId++;
        item.app = msg.value(QStringLiteral("app")).toString(QStringLiteral("Velqi OS"));
        item.title = msg.value(QStringLiteral("title")).toString();
        item.body = msg.value(QStringLiteral("body")).toString();
        item.icon = msg.value(QStringLiteral("icon")).toString(QStringLiteral("bell"));
        item.time = QDateTime::currentDateTime();
        ensureNotifs()->addNotification(item);
        if (!m_dnd) new ToastPopup(item, screenRect());
    } else if (type == QStringLiteral("lock")) {
        triggerLock();
    } else if (type == QStringLiteral("power_menu")) {
        showPowerMenu();
    } else if (type == QStringLiteral("desktop")) {
        m_canvas->loadShortcuts();
        m_shelf->reloadDesktopConfig();
        m_shelf->reposition(screenRect());
    } else if (type == QStringLiteral("apps_changed")) {
        if (m_launcher) m_launcher->reloadApps();
    } else if (type == QStringLiteral("toggle_launcher")) {
        emit m_shelf->toggleLauncher();
    } else if (type == QStringLiteral("toggle_quick")) {
        emit m_shelf->toggleQuickSettings();
    } else if (type == QStringLiteral("toggle_notifs")) {
        emit m_shelf->toggleNotifications();
    } else if (type == QStringLiteral("theme")) {
        Theme::instance().reload();
        Theme::instance().applyToApplication();
        emit Theme::instance().changed();
    } else if (type == QStringLiteral("performance")) {
        Performance::instance().reload();
        emit Performance::instance().changed();
    }
}

} // namespace Velqi
