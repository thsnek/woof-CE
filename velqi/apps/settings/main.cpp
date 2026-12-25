#include "SettingsWindow.h"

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
    auto *host = new QWidget(sc);
    host->setStyleSheet(QStringLiteral("background: transparent;"));
    auto *lay = new QVBoxLayout(host);
    lay->setContentsMargins(24, 18, 24, 24);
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
    auto *root = new QHBoxLayout(contentWidget());
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    // Searchable left navigation rail
    auto *navHost = new QWidget(contentWidget());
    navHost->setFixedWidth(220);
    auto *navOuter = new QVBoxLayout(navHost);
    navOuter->setContentsMargins(10, 10, 10, 10);
    navOuter->setSpacing(8);

    m_navSearch = new Velqi::SearchBar(QStringLiteral("Filter settings"), navHost);
    connect(m_navSearch, &Velqi::SearchBar::textChanged, this, &SettingsWindow::filterNav);
    navOuter->addWidget(m_navSearch);

    auto *navScroll = new QScrollArea(navHost);
    navScroll->setWidgetResizable(true);
    navScroll->setFrameShape(QFrame::NoFrame);
    navScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    navScroll->viewport()->setStyleSheet(QStringLiteral("background: transparent;"));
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

    m_stack = new QStackedWidget(contentWidget());

    root->addWidget(navHost);
    root->addWidget(div);
    root->addWidget(m_stack, 1);

    auto paintChrome = [navHost, div]() {
        const auto &p = Velqi::Theme::instance().palette();
        navHost->setStyleSheet(QStringLiteral("background: %1;").arg(p.surfaceContainerLow.name()));
        div->setStyleSheet(QStringLiteral("background: %1;").arg(p.outlineVariant.name()));
    };
    connect(&Velqi::Theme::instance(), &Velqi::Theme::changed, this, paintChrome);
    paintChrome();

    // All 18 functional Settings categories (lazy-built on first visit for instant startup)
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

    openPage(initialPage.isEmpty() ? QStringLiteral("appearance") : initialPage);
}

void SettingsWindow::addCategory(const QString &id, const QString &icon, const QString &label,
                                 const QString &keywords, std::function<QWidget *()> builder) {
    auto *placeholder = new QWidget(m_stack);
    const int idx = m_stack->addWidget(placeholder);
    auto *nav = new Velqi::NavItem(icon, label, m_navSearch->parentWidget());
    connect(nav, &QAbstractButton::clicked, this, [this, id]() { openPage(id); });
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
