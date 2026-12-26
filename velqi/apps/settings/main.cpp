#include "SettingsWindow.h"
#include "VelqiPlatform.h"

#include <QApplication>
#include <QFile>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QProcess>
#include <QScrollArea>

namespace VelqiSettings {

QString runCmd(const QString &prog, const QStringList &args, int timeoutMs, int *exitCode) {
    QProcess p;
    p.start(prog, args);
    if (!p.waitForStarted(1500)) {
        if (exitCode) *exitCode = -1;
        return QString();
    }
    p.waitForFinished(timeoutMs);
    if (exitCode) *exitCode = p.exitCode();
    QString out = QString::fromUtf8(p.readAllStandardOutput());
    if (out.isEmpty()) out = QString::fromUtf8(p.readAllStandardError());
    return out;
}

QString runShell(const QString &cmd, int timeoutMs, int *exitCode) {
    return runCmd(QStringLiteral("/bin/sh"), {QStringLiteral("-c"), cmd}, timeoutMs, exitCode);
}

QString readFirstLine(const QString &path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return QString();
    return QString::fromUtf8(f.readLine()).trimmed();
}

QString readFileAll(const QString &path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return QString();
    return QString::fromUtf8(f.readAll());
}

QString formatBytes(quint64 bytes) {
    const char *units[] = {"B", "KiB", "MiB", "GiB", "TiB"};
    double v = static_cast<double>(bytes);
    int u = 0;
    while (v >= 1024.0 && u < 4) { v /= 1024.0; ++u; }
    return QStringLiteral("%1 %2").arg(QString::number(v, 'f', u >= 2 ? 1 : 0), QLatin1String(units[u]));
}

QWidget *makeScrollPage(QWidget *parent, QVBoxLayout **outLayout) {
    auto *sc = new QScrollArea(parent);
    sc->setWidgetResizable(true);
    sc->setFrameShape(QFrame::NoFrame);
    sc->viewport()->setStyleSheet(QStringLiteral("background: transparent;"));
    Velqi::Platform::installTouchScroll(sc);
    auto *host = new QWidget(sc);
    host->setStyleSheet(QStringLiteral("background: transparent;"));
    auto *lay = new QVBoxLayout(host);
    lay->setContentsMargins(20, 16, 20, 22);
    lay->setSpacing(10);
    lay->setAlignment(Qt::AlignTop);
    sc->setWidget(host);
    *outLayout = lay;
    return sc;
}

QWidget *makePageTitle(const QString &title, const QString &subtitle, QWidget *parent) {
    auto *w = new QWidget(parent);
    auto *l = new QVBoxLayout(w);
    l->setContentsMargins(0, 0, 0, 6);
    l->setSpacing(2);
    auto *t = new QLabel(title, w);
    t->setFont(Velqi::Theme::instance().font(Velqi::TypeRole::HeadlineMedium));
    auto *s = new QLabel(subtitle, w);
    s->setFont(Velqi::Theme::instance().font(Velqi::TypeRole::LabelMedium));
    s->setWordWrap(true);
    auto apply = [t, s]() {
        const auto &p = Velqi::Theme::instance().palette();
        t->setStyleSheet(QStringLiteral("color: %1; background: transparent;").arg(p.onSurface.name()));
        s->setStyleSheet(QStringLiteral("color: %1; background: transparent;").arg(p.onSurfaceVariant.name()));
    };
    QObject::connect(&Velqi::Theme::instance(), &Velqi::Theme::changed, w, apply);
    apply();
    l->addWidget(t);
    l->addWidget(s);
    return w;
}

SettingsWindow::SettingsWindow(const QString &initialPage)
    : Velqi::Window(QStringLiteral("Settings"), QStringLiteral("settings"), QSize(960, 640)) {
    m_menuBtn = new Velqi::IconButton(QStringLiteral("list"), 32, 16, Velqi::IconButton::Standard, this);
    m_menuBtn->setAccessibleName("Settings categories");
    m_menuBtn->setToolTip(QStringLiteral("Toggle categories"));
    m_menuBtn->hide();
    headerExtraLayout()->addWidget(m_menuBtn);
    headerExtraLayout()->addStretch(1);

    auto *root = new QHBoxLayout(contentWidget());
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    // Searchable left navigation rail (collapses cleanly on portrait phones)
    m_navHost = new QWidget(contentWidget());
    m_navHost->setFixedWidth(280);
    auto *navOuter = new QVBoxLayout(m_navHost);
    navOuter->setContentsMargins(10, 10, 10, 10);
    navOuter->setSpacing(8);

    m_navSearch = new Velqi::SearchBar(QStringLiteral("Filter settings"), m_navHost);
    connect(m_navSearch, &Velqi::SearchBar::textChanged, this, &SettingsWindow::filterNav);
    navOuter->addWidget(m_navSearch);

    auto *navScroll = new QScrollArea(m_navHost);
    navScroll->setWidgetResizable(true);
    navScroll->setFrameShape(QFrame::NoFrame);
    navScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    navScroll->viewport()->setStyleSheet(QStringLiteral("background: transparent;"));
    Velqi::Platform::installTouchScroll(navScroll);
    auto *navList = new QWidget(navScroll);
    navList->setStyleSheet(QStringLiteral("background: transparent;"));
    m_navLayout = new QVBoxLayout(navList);
    m_navLayout->setContentsMargins(0, 0, 0, 0);
    m_navLayout->setSpacing(2);
    m_navLayout->setAlignment(Qt::AlignTop);
    navScroll->setWidget(navList);
    navOuter->addWidget(navScroll, 1);

    auto *div = new QFrame(contentWidget());
    div->setFixedWidth(1);
    m_navDiv = div;

    m_stack = new QStackedWidget(contentWidget());

    root->addWidget(m_navHost);
    root->addWidget(m_navDiv);
    root->addWidget(m_stack, 1);

    connect(m_menuBtn, &QAbstractButton::clicked, this, [this]() {
        const bool showNav = !m_navHost->isVisible();
        m_navHost->setVisible(showNav);
        m_navDiv->setVisible(showNav && !isCompactLayout());
        if (isCompactLayout())
            m_stack->setVisible(!showNav);
    });

    auto paintChrome = [this]() {
        const auto &p = Velqi::Theme::instance().palette();
        m_navHost->setStyleSheet(QStringLiteral("background: %1;").arg(p.surfaceContainerLow.name()));
        m_navDiv->setStyleSheet(QStringLiteral("background: %1;").arg(p.outlineVariant.name()));
    };
    connect(&Velqi::Theme::instance(), &Velqi::Theme::changed, this, paintChrome);
    paintChrome();

    if (Velqi::Platform::instance().isAndroid()) {
        // Android / Termux:X11 Settings — zero fake PC hardware/kernel toggles!
        addCategory(QStringLiteral("input-mode"),    QStringLiteral("accessibility"), QStringLiteral("Touch & Mouse"),      QStringLiteral("touch mouse input mode keyboard osk clipboard external"), [this]() { return buildAndroidInputModePage(); });
        addCategory(QStringLiteral("display"),       QStringLiteral("display"),       QStringLiteral("Display & Scaling"),  QStringLiteral("resolution scaling orientation portrait landscape termux x11"), [this]() { return buildAndroidDisplayPage(); });
        addCategory(QStringLiteral("appearance"),    QStringLiteral("palette"),       QStringLiteral("Appearance"),         QStringLiteral("theme dark light wallpaper accent font icon animation"), [this]() { return buildAppearancePage(); });
        addCategory(QStringLiteral("desktop"),       QStringLiteral("desktop"),       QStringLiteral("Desktop & Taskbar"),  QStringLiteral("shelf taskbar top bottom pinned workspaces"), [this]() { return buildDesktopPage(); });
        addCategory(QStringLiteral("sound"),         QStringLiteral("volume"),        QStringLiteral("Audio"),              QStringLiteral("pulseaudio volume mute speaker bluetooth test sound mic"), [this]() { return buildAndroidAudioPage(); });
        addCategory(QStringLiteral("storage"),       QStringLiteral("drive"),         QStringLiteral("Android Storage"),    QStringLiteral("shared storage downloads documents pictures sd card scoped"), [this]() { return buildAndroidStoragePage(); });
        addCategory(QStringLiteral("input"),         QStringLiteral("keyboard"),      QStringLiteral("Keyboard & Shortcuts"),QStringLiteral("layout repeat rate shortcuts pointer"), [this]() { return buildInputPage(); });
        addCategory(QStringLiteral("apps"),          QStringLiteral("apps"),          QStringLiteral("Applications"),       QStringLiteral("installed default browser file manager startup autostart"), [this]() { return buildApplicationsPage(); });
        addCategory(QStringLiteral("power"),         QStringLiteral("battery"),       QStringLiteral("Performance & Battery"),QStringLiteral("battery optimization reduced motion low resource profile"), [this]() { return buildPowerPage(); });
        addCategory(QStringLiteral("accessibility"), QStringLiteral("accessibility"), QStringLiteral("Accessibility"),      QStringLiteral("text scale high contrast reduced motion"), [this]() { return buildAccessibilityPage(); });
        addCategory(QStringLiteral("session"),       QStringLiteral("power"),         QStringLiteral("Session & Android"),  QStringLiteral("lock pin restart desktop stop session android managed"), [this]() { return buildAndroidSessionPage(); });
        addCategory(QStringLiteral("locale"),        QStringLiteral("globe"),         QStringLiteral("Language & Region"),  QStringLiteral("locale language regional format utf8"), [this]() { return buildLocalePage(); });
        addCategory(QStringLiteral("updates"),       QStringLiteral("updates"),       QStringLiteral("Updates & Repair"),   QStringLiteral("userspace update snapshot rollback repair backup"), [this]() { return buildAndroidUpdatesPage(); });
        addCategory(QStringLiteral("about"),         QStringLiteral("info"),          QStringLiteral("About"),              QStringLiteral("version android arm64 cpu ram storage kernel renderer termux copy"), [this]() { return buildAboutPage(); });
    } else {
        // PC Velqi OS 18 functional Settings categories (lazy-built on first visit)
        addCategory(QStringLiteral("appearance"),    QStringLiteral("palette"),       QStringLiteral("Appearance"),         QStringLiteral("theme dark light wallpaper accent font icon animation"), [this]() { return buildAppearancePage(); });
        addCategory(QStringLiteral("desktop"),       QStringLiteral("desktop"),       QStringLiteral("Desktop"),            QStringLiteral("shelf taskbar top bottom pinned workspaces"), [this]() { return buildDesktopPage(); });
        addCategory(QStringLiteral("display"),       QStringLiteral("display"),       QStringLiteral("Display"),            QStringLiteral("monitor resolution refresh rate orientation scale xrandr"), [this]() { return buildDisplayPage(); });
        addCategory(QStringLiteral("sound"),         QStringLiteral("volume"),        QStringLiteral("Sound"),              QStringLiteral("audio volume speaker microphone balance alsa output input"), [this]() { return buildSoundPage(); });
        addCategory(QStringLiteral("network"),       QStringLiteral("network"),       QStringLiteral("Network"),            QStringLiteral("wifi ethernet ip dhcp static dns proxy vpn diagnostics"), [this]() { return buildNetworkPage(); });
        addCategory(QStringLiteral("bluetooth"),     QStringLiteral("bluetooth"),     QStringLiteral("Bluetooth"),          QStringLiteral("pair wireless controller headset bluetoothctl"), [this]() { return buildBluetoothPage(); });
        addCategory(QStringLiteral("power"),         QStringLiteral("battery"),       QStringLiteral("Power & Performance"),QStringLiteral("battery sleep suspend timeout profile zram ultra lite balanced"), [this]() { return buildPowerPage(); });
        addCategory(QStringLiteral("storage"),       QStringLiteral("drive"),         QStringLiteral("Storage"),            QStringLiteral("disks partitions mount unmount removable usb"), [this]() { return buildStoragePage(); });
        addCategory(QStringLiteral("apps"),          QStringLiteral("apps"),          QStringLiteral("Applications"),       QStringLiteral("installed default browser file manager startup autostart"), [this]() { return buildApplicationsPage(); });
        addCategory(QStringLiteral("input"),         QStringLiteral("keyboard"),      QStringLiteral("Keyboard & Mouse"),   QStringLiteral("layout repeat rate shortcuts touchpad sensitivity pointer"), [this]() { return buildInputPage(); });
        addCategory(QStringLiteral("accessibility"), QStringLiteral("accessibility"), QStringLiteral("Accessibility"),      QStringLiteral("text scale high contrast reduced motion cursor"), [this]() { return buildAccessibilityPage(); });
        addCategory(QStringLiteral("users"),         QStringLiteral("user"),          QStringLiteral("Users"),              QStringLiteral("account password admin sudo session"), [this]() { return buildUsersPage(); });
        addCategory(QStringLiteral("security"),      QStringLiteral("shield"),        QStringLiteral("Security"),           QStringLiteral("firewall iptables ports lock authentication signature"), [this]() { return buildSecurityPage(); });
        addCategory(QStringLiteral("datetime"),      QStringLiteral("calendar"),      QStringLiteral("Date & Time"),        QStringLiteral("timezone clock 12h 24h ntp sync"), [this]() { return buildDateTimePage(); });
        addCategory(QStringLiteral("locale"),        QStringLiteral("globe"),         QStringLiteral("Language & Region"),  QStringLiteral("locale language regional format utf8"), [this]() { return buildLocalePage(); });
        addCategory(QStringLiteral("hardware"),      QStringLiteral("wrench"),        QStringLiteral("Hardware & Drivers"), QStringLiteral("pci usb kernel modules gpu audio sensors printers firmware"), [this]() { return buildHardwarePage(); });
        addCategory(QStringLiteral("updates"),       QStringLiteral("updates"),       QStringLiteral("Updates & Recovery"), QStringLiteral("channel rollback slot a b diagnostics reset installer"), [this]() { return buildUpdatesRecoveryPage(); });
        addCategory(QStringLiteral("about"),         QStringLiteral("info"),          QStringLiteral("About"),              QStringLiteral("version kernel cpu ram gpu motherboard bios uefi uptime copy"), [this]() { return buildAboutPage(); });
    }

    const QString defPage = Velqi::Platform::instance().isAndroid() ? QStringLiteral("input-mode") : QStringLiteral("appearance");
    openPage(initialPage.isEmpty() ? defPage : initialPage);
}

void SettingsWindow::onResponsiveChanged(bool compact) {
    m_menuBtn->setVisible(compact);
    if (compact) {
        m_navHost->setMinimumWidth(0);
        m_navHost->setMaximumWidth(QWIDGETSIZE_MAX);
        m_navHost->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Expanding);
        m_navHost->hide();
        m_navDiv->hide();
        m_stack->show();
    } else {
        int required=220;
        for(const auto &p:m_pages)
            required=qMax(required,p.nav->fontMetrics().horizontalAdvance(p.label)+96);
        m_navHost->setFixedWidth(required);
        m_navHost->show();
        m_navDiv->show();
        m_stack->show();
    }
}

void SettingsWindow::addCategory(const QString &id, const QString &icon, const QString &label,
                                 const QString &keywords, std::function<QWidget *()> builder) {
    auto *placeholder = new QWidget(m_stack);
    const int idx = m_stack->addWidget(placeholder);
    auto *nav = new Velqi::NavItem(icon, label, m_navSearch->parentWidget());
    connect(nav, &QAbstractButton::clicked, this, [this, id]() { openPage(id); });
    nav->setMinimumHeight(Velqi::Platform::instance().isAndroid()?48:36);
    nav->setAccessibleName(label);
    m_navLayout->addWidget(nav);

    PageDef def;
    def.id = id;
    def.icon = icon;
    def.label = label;
    def.keywords = (label + ' ' + keywords).toLower();
    def.widget = placeholder;
    def.builder = std::move(builder);
    def.built = false;
    def.nav = nav;
    m_pages.append(def);
    m_pageIndex.insert(id, idx);
}

void SettingsWindow::openPage(const QString &id) {
    const QString key = id.toLower();
    const int idx = m_pageIndex.value(key, 0);
    if (idx >= 0 && idx < m_pages.size() && !m_pages[idx].built && m_pages[idx].builder) {
        QWidget *realPage = m_pages[idx].builder();
        QWidget *old = m_pages[idx].widget;
        m_stack->removeWidget(old);
        old->deleteLater();
        m_stack->insertWidget(idx, realPage);
        m_pages[idx].widget = realPage;
        m_pages[idx].built = true;
    }
    m_stack->setCurrentIndex(idx);
    for (int i = 0; i < m_pages.size(); ++i)
        m_pages[i].nav->setSelected(i == idx);
    if (isCompactLayout()) {
        m_navHost->hide();
        m_navDiv->hide();
        m_stack->show();
    }
}

void SettingsWindow::filterNav(const QString &query) {
    const QString q = query.trimmed().toLower();
    for (const auto &p : m_pages) {
        p.nav->setVisible(q.isEmpty() || p.keywords.contains(q));
    }
}

} // namespace VelqiSettings

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("velqi-settings"));
    Velqi::Theme::instance().applyToApplication();

    QString page;
    for (int i = 1; i < argc; ++i) {
        if (QString::fromUtf8(argv[i]) == QLatin1String("--page") && i + 1 < argc)
            page = QString::fromUtf8(argv[++i]);
    }
    VelqiSettings::SettingsWindow win(page);
    win.show();
    return app.exec();
}
