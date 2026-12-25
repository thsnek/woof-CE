#include "VelqiIcon.h"
#include "VelqiIpc.h"
#include "VelqiPerformance.h"
#include "VelqiTheme.h"
#include "VelqiWidgets.h"
#include "VelqiWindow.h"

#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QImage>
#include <QImageReader>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QNetworkInterface>
#include <QPainter>
#include <QPainterPath>
#include <QProcess>
#include <QRegularExpression>
#include <QScrollArea>
#include <QSettings>
#include <QStackedWidget>
#include <QVBoxLayout>
#include <sys/utsname.h>

static QString readProcKey(const QString &file, const QString &prefix) {
    QFile f(file);
    if (!f.open(QIODevice::ReadOnly)) return {};
    for (const QString &l : QString::fromUtf8(f.readAll()).split('\n')) {
        if (l.startsWith(prefix)) {
            int colon = l.indexOf(':');
            if (colon >= 0) return l.mid(colon + 1).trimmed();
        }
    }
    return {};
}

class AccentSwatch : public QAbstractButton {
    Q_OBJECT
public:
    AccentSwatch(const QString &name, const QString &hex, QWidget *parent = nullptr)
        : QAbstractButton(parent), m_name(name), m_hex(hex) {
        setFixedSize(64, 58);
        setCursor(Qt::PointingHandCursor);
        setToolTip(name);
        connect(&Velqi::Theme::instance(), &Velqi::Theme::changed, this, QOverload<>::of(&QWidget::update));
    }

    QString hex() const { return m_hex; }

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter pt(this);
        pt.setRenderHint(QPainter::Antialiasing, true);
        const auto &t = Velqi::Theme::instance();
        const auto &p = t.palette();
        const bool selected = !t.isDynamicColor() && (t.seedHex().compare(m_hex, Qt::CaseInsensitive) == 0);

        const QPointF center(width() * 0.5, 21.0);
        if (selected) {
            pt.setPen(QPen(p.onSurface, 1.8));
            pt.setBrush(Qt::NoBrush);
            pt.drawEllipse(center, 16.5, 16.5);
        }
        pt.setPen(QPen(p.outlineVariant, 0.8));
        pt.setBrush(QColor(m_hex));
        pt.drawEllipse(center, 12.5, 12.5);

        if (selected) {
            pt.drawPixmap(int(center.x()) - 6, int(center.y()) - 6,
                          Velqi::Icon::pixmap(QStringLiteral("check"), 12, QColor("#FFFFFF")));
        }

        QFont f = t.font(Velqi::TypeRole::LabelMedium);
        f.setWeight(selected ? QFont::DemiBold : QFont::Normal);
        pt.setFont(f);
        pt.setPen(selected ? p.onSurface : p.onSurfaceVariant);
        pt.drawText(QRect(0, 40, width(), 16), Qt::AlignHCenter | Qt::AlignVCenter, m_name);
    }

private:
    QString m_name;
    QString m_hex;
};

class WallpaperTile : public QAbstractButton {
    Q_OBJECT
public:
    WallpaperTile(const QString &name, const QString &path, QWidget *parent = nullptr)
        : QAbstractButton(parent), m_name(name), m_path(path) {
        setFixedHeight(90);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        setCursor(Qt::PointingHandCursor);
        connect(&Velqi::Theme::instance(), &Velqi::Theme::changed, this, QOverload<>::of(&QWidget::update));
    }

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter pt(this);
        const bool smooth = Velqi::Performance::instance().settings().smoothScaling;
        pt.setRenderHint(QPainter::Antialiasing, Velqi::Performance::instance().settings().antialiasing);
        pt.setRenderHint(QPainter::SmoothPixmapTransform, smooth);
        const auto &t = Velqi::Theme::instance();
        const auto &p = t.palette();

        const QRectF imgR(2, 2, width() - 4, height() - 24);
        const QSize targetSz = imgR.size().toSize();
        if (m_thumb.size() != targetSz && targetSz.width() > 4 && targetSz.height() > 4 && QFile::exists(m_path)) {
            QImageReader reader(m_path);
            reader.setAutoTransform(true);
            const QSize orig = reader.size();
            if (orig.isValid())
                reader.setScaledSize(orig.scaled(targetSz, Qt::KeepAspectRatioByExpanding));
            QImage sc = reader.read();
            if (!sc.isNull()) {
                if (sc.width() < targetSz.width() || sc.height() < targetSz.height())
                    sc = sc.scaled(targetSz, Qt::KeepAspectRatioByExpanding,
                                   smooth ? Qt::SmoothTransformation : Qt::FastTransformation);
                QPoint off(qMax(0, (sc.width() - targetSz.width()) / 2),
                           qMax(0, (sc.height() - targetSz.height()) / 2));
                m_thumb = QPixmap::fromImage(sc.copy(off.x(), off.y(), targetSz.width(), targetSz.height()));
            }
        }

        const QString cur = t.wallpaper().isEmpty() ? Velqi::Theme::defaultWallpaper(t.isDark()) : t.wallpaper();
        const bool sel = (cur == m_path);

        QPainterPath clip;
        clip.addRoundedRect(imgR, 9, 9);
        pt.save();
        pt.setClipPath(clip);
        if (!m_thumb.isNull()) pt.drawPixmap(imgR.toRect(), m_thumb);
        else pt.fillRect(imgR, p.surfaceContainerHigh);
        pt.restore();

        pt.setPen(QPen(sel ? p.primary : p.outlineVariant, sel ? 2.2 : 1.0));
        pt.setBrush(Qt::NoBrush);
        pt.drawPath(clip);

        QFont f = t.font(Velqi::TypeRole::LabelMedium);
        f.setWeight(sel ? QFont::DemiBold : QFont::Normal);
        pt.setFont(f);
        pt.setPen(sel ? p.onSurface : p.onSurfaceVariant);
        pt.drawText(QRect(2, height() - 19, width() - 4, 18), Qt::AlignLeft | Qt::AlignVCenter, m_name);
    }

private:
    QString m_name;
    QString m_path;
    QPixmap m_thumb;
};

class SettingsWindow : public Velqi::Window {
    Q_OBJECT
public:
    SettingsWindow()
        : Velqi::Window(QStringLiteral("Settings"), QStringLiteral("settings"), QSize(880, 590)) {
        auto *root = new QHBoxLayout(contentWidget());
        root->setContentsMargins(0, 0, 0, 0);
        root->setSpacing(0);

        // Clean Left Navigation Rail with 1px hairline separator
        auto *navHost = new Velqi::Surface(Velqi::Surface::Low, 0, contentWidget());
        navHost->setFixedWidth(206);
        auto *navLay = new QVBoxLayout(navHost);
        navLay->setContentsMargins(10, 12, 10, 14);
        navLay->setSpacing(3);

        struct NavEntry { QString icon; QString label; };
        const QList<NavEntry> cats = {
            {QStringLiteral("palette"),    QStringLiteral("Appearance")},
            {QStringLiteral("display"),    QStringLiteral("Display")},
            {QStringLiteral("sliders"),    QStringLiteral("Performance")},
            {QStringLiteral("network"),    QStringLiteral("Network")},
            {QStringLiteral("volume"),     QStringLiteral("Sound")},
            {QStringLiteral("lock"),       QStringLiteral("Security")},
            {QStringLiteral("velqi-logo"), QStringLiteral("About")}
        };

        auto *div = new QWidget(contentWidget());
        div->setObjectName(QStringLiteral("settingsDiv"));
        div->setFixedWidth(1);

        m_stack = new QStackedWidget(contentWidget());
        m_pageBuilt.fill(false, cats.size());
        for (int i = 0; i < cats.size(); ++i)
            m_stack->addWidget(new QWidget(m_stack)); // Lazy placeholders

        for (int i = 0; i < cats.size(); ++i) {
            auto *item = new Velqi::NavItem(cats[i].icon, cats[i].label, navHost);
            connect(item, &QAbstractButton::clicked, this, [this, i]() { selectPage(i); });
            navLay->addWidget(item);
            m_navs.append(item);
        }
        navLay->addStretch(1);

        root->addWidget(navHost);
        root->addWidget(div);
        root->addWidget(m_stack, 1);

        connect(&Velqi::Theme::instance(), &Velqi::Theme::changed, this, &SettingsWindow::applyTheme);
        selectPage(0);
        applyTheme();
    }

private:
    QScrollArea *wrapScroll(QWidget *page) {
        auto *sc = new QScrollArea();
        sc->setWidgetResizable(true);
        sc->viewport()->setStyleSheet(QStringLiteral("background: transparent;"));
        auto *outer = new QWidget();
        outer->setStyleSheet(QStringLiteral("background: transparent;"));
        auto *hl = new QHBoxLayout(outer);
        hl->setContentsMargins(28, 22, 28, 26);
        page->setMaximumWidth(620);
        hl->addWidget(page, 1);
        sc->setWidget(outer);
        return sc;
    }

    QLabel *makePageHeader(const QString &title, QWidget *parent) {
        auto *l = new QLabel(title, parent);
        l->setFont(Velqi::Theme::instance().font(Velqi::TypeRole::HeadlineLarge));
        l->setObjectName(QStringLiteral("pageTitle"));
        return l;
    }

    QLabel *makeSectionLabel(const QString &text, QWidget *parent) {
        auto *l = new QLabel(text, parent);
        l->setFont(Velqi::Theme::instance().font(Velqi::TypeRole::LabelMedium));
        l->setObjectName(QStringLiteral("secLbl"));
        l->setContentsMargins(2, 10, 0, 2);
        return l;
    }

    void ensurePageBuilt(int idx) {
        if (idx < 0 || idx >= m_pageBuilt.size() || m_pageBuilt[idx]) return;
        m_pageBuilt[idx] = true;
        QWidget *page = nullptr;
        switch (idx) {
            case 0: page = wrapScroll(buildAppearancePage()); break;
            case 1: page = wrapScroll(buildDisplayPage()); break;
            case 2: page = wrapScroll(buildPerformancePage()); break;
            case 3: page = wrapScroll(buildNetworkPage()); break;
            case 4: page = wrapScroll(buildSoundPage()); break;
            case 5: page = wrapScroll(buildSecurityPage()); break;
            case 6: page = wrapScroll(buildAboutPage()); break;
        }
        if (page) {
            QWidget *old = m_stack->widget(idx);
            m_stack->removeWidget(old);
            old->deleteLater();
            m_stack->insertWidget(idx, page);
            applyTheme();
        }
    }

    void selectPage(int idx) {
        ensurePageBuilt(idx);
        m_stack->setCurrentIndex(idx);
        for (int i = 0; i < m_navs.size(); ++i)
            m_navs[i]->setSelected(i == idx);
    }

    void applyTheme() {
        const auto &p = Velqi::Theme::instance().palette();
        if (auto *d = findChild<QWidget *>(QStringLiteral("settingsDiv")))
            d->setStyleSheet(QStringLiteral("background: %1;").arg(p.outlineVariant.name()));
        for (auto *l : findChildren<QLabel *>(QStringLiteral("pageTitle")))
            l->setStyleSheet(QStringLiteral("color: %1; background: transparent;").arg(p.onSurface.name()));
        for (auto *l : findChildren<QLabel *>(QStringLiteral("secLbl")))
            l->setStyleSheet(QStringLiteral("color: %1; background: transparent;").arg(p.onSurfaceVariant.name()));
        if (m_modeSeg) {
            m_modeSeg->blockSignals(true);
            m_modeSeg->setCurrentIndex(Velqi::Theme::instance().isDark() ? 0 : 1);
            m_modeSeg->blockSignals(false);
        }
        if (m_dynSwitch) {
            m_dynSwitch->blockSignals(true);
            m_dynSwitch->setChecked(Velqi::Theme::instance().isDynamicColor());
            m_dynSwitch->blockSignals(false);
        }
    }

    QWidget *buildAppearancePage() {
        auto *p = new QWidget();
        auto *l = new QVBoxLayout(p);
        l->setContentsMargins(0, 0, 0, 0);
        l->setSpacing(10);
        l->addWidget(makePageHeader(QStringLiteral("Appearance"), p));

        // Theme & Dynamic Color group
        auto *grp = new QVBoxLayout();
        grp->setSpacing(2);

        auto *modeRow = new Velqi::PreferenceRow(
            QStringLiteral("moon"), QStringLiteral("Theme"),
            QStringLiteral("Choose neutral charcoal dark mode or soft light mode"),
            Velqi::PreferenceRow::Top, p);
        m_modeSeg = new Velqi::SegmentedControl({QStringLiteral("Dark"), QStringLiteral("Light")}, modeRow);
        m_modeSeg->setFixedSize(148, 32);
        m_modeSeg->setCurrentIndex(Velqi::Theme::instance().isDark() ? 0 : 1);
        connect(m_modeSeg, &Velqi::SegmentedControl::currentChanged, this, [](int idx) {
            Velqi::Theme::instance().setDark(idx == 0, true);
        });
        modeRow->setTrailingWidget(m_modeSeg);

        auto *dynRow = new Velqi::PreferenceRow(
            QStringLiteral("palette"), QStringLiteral("Match wallpaper color"),
            QStringLiteral("Adapt system accent tones automatically from the active wallpaper"),
            Velqi::PreferenceRow::Bottom, p);
        m_dynSwitch = new Velqi::Switch(dynRow);
        m_dynSwitch->setChecked(Velqi::Theme::instance().isDynamicColor());
        connect(m_dynSwitch, &QAbstractButton::toggled, this, [](bool on) {
            Velqi::Theme::instance().setDynamicColor(on, true);
        });
        dynRow->setTrailingWidget(m_dynSwitch);

        grp->addWidget(modeRow);
        grp->addWidget(dynRow);
        l->addLayout(grp);

        // Curated Accent Palette (7 named restrained tones)
        l->addWidget(makeSectionLabel(QStringLiteral("ACCENT PALETTE"), p));
        auto *swatchBox = new Velqi::Surface(Velqi::Surface::Default, 12, p);
        auto *swLay = new QHBoxLayout(swatchBox);
        swLay->setContentsMargins(10, 10, 10, 8);
        swLay->setSpacing(4);
        for (const auto &preset : Velqi::Theme::curatedAccents()) {
            auto *sw = new AccentSwatch(preset.name, preset.hex, swatchBox);
            QString hex = preset.hex;
            connect(sw, &QAbstractButton::clicked, this, [hex]() {
                Velqi::Theme::instance().setSeed(hex, true);
            });
            swLay->addWidget(sw);
        }
        swLay->addStretch(1);
        l->addWidget(swatchBox);

        // Wallpaper Gallery (6 original photographic & sculptural wallpapers)
        auto *wpHdr = new QHBoxLayout();
        wpHdr->addWidget(makeSectionLabel(QStringLiteral("WALLPAPER"), p));
        wpHdr->addStretch(1);
        auto *browseBtn = new Velqi::Button(QStringLiteral("Choose image..."), Velqi::Button::Text, p);
        browseBtn->setMinimumHeight(28);
        connect(browseBtn, &QAbstractButton::clicked, this, [this]() {
            QString f = QFileDialog::getOpenFileName(this, QStringLiteral("Choose Wallpaper"),
                                                     QDir::homePath(), QStringLiteral("Images (*.jpg *.jpeg *.png *.webp *.svg)"));
            if (!f.isEmpty()) Velqi::Theme::instance().setWallpaper(f, true);
        });
        wpHdr->addWidget(browseBtn);
        l->addLayout(wpHdr);

        auto *wpGrid = new QGridLayout();
        wpGrid->setSpacing(10);
        struct WpDef { QString title; QString file; };
        const QList<WpDef> wps = {
            {QStringLiteral("Obsidian Fold"),   QStringLiteral("velqi-obsidian-fold.jpg")},
            {QStringLiteral("Alabaster Fold"),  QStringLiteral("velqi-alabaster-fold.jpg")},
            {QStringLiteral("Sage Mist"),       QStringLiteral("velqi-sage-mist.jpg")},
            {QStringLiteral("Terracotta Arch"), QStringLiteral("velqi-terracotta-arch.jpg")},
            {QStringLiteral("Dusk Ridge"),      QStringLiteral("velqi-dusk-ridge.jpg")},
            {QStringLiteral("Sand Dunes"),      QStringLiteral("velqi-sand-dunes.jpg")},
        };
        for (int i = 0; i < wps.size(); ++i) {
            const QString path = Velqi::Theme::wallpaperPath(wps[i].file);
            auto *tile = new WallpaperTile(wps[i].title, path, p);
            connect(tile, &QAbstractButton::clicked, this, [path]() {
                Velqi::Theme::instance().setWallpaper(path, true);
            });
            wpGrid->addWidget(tile, i / 3, i % 3);
        }
        l->addLayout(wpGrid);
        l->addStretch(1);
        return p;
    }

    QWidget *buildDisplayPage() {
        auto *p = new QWidget();
        auto *l = new QVBoxLayout(p);
        l->setContentsMargins(0, 0, 0, 0);
        l->setSpacing(10);
        l->addWidget(makePageHeader(QStringLiteral("Display"), p));

        auto *grp = new QVBoxLayout();
        grp->setSpacing(2);

        auto *resRow = new Velqi::PreferenceRow(
            QStringLiteral("display"), QStringLiteral("Screen resolution"),
            QStringLiteral("Choose an output resolution supported by your display"),
            Velqi::PreferenceRow::Top, p);
        m_resCombo = new QComboBox(resRow);
        m_resCombo->setMinimumWidth(160);
        resRow->setTrailingWidget(m_resCombo);

        auto *applyRow = new Velqi::PreferenceRow(
            QStringLiteral("refresh"), QStringLiteral("Apply changes"),
            QStringLiteral("Updates the display immediately via RandR"),
            Velqi::PreferenceRow::Bottom, p);
        auto *btnBox = new QWidget(applyRow);
        auto *bl = new QHBoxLayout(btnBox);
        bl->setContentsMargins(0, 0, 0, 0);
        bl->setSpacing(8);
        auto *refBtn = new Velqi::Button(QStringLiteral("Refresh"), Velqi::Button::Tonal, btnBox);
        auto *appBtn = new Velqi::Button(QStringLiteral("Apply"), Velqi::Button::Filled, btnBox);
        bl->addWidget(refBtn);
        bl->addWidget(appBtn);
        applyRow->setTrailingWidget(btnBox);

        grp->addWidget(resRow);
        grp->addWidget(applyRow);
        l->addLayout(grp);

        auto populate = [this]() {
            auto *pr = new QProcess(this);
            connect(pr, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this, [this, pr](int, QProcess::ExitStatus) {
                m_resCombo->clear();
                QRegularExpression rx(QStringLiteral("^\\s+(\\d+x\\d+)\\s+.*$"), QRegularExpression::MultilineOption);
                QStringList seen;
                QString cur;
                auto it = rx.globalMatch(QString::fromUtf8(pr->readAllStandardOutput()));
                while (it.hasNext()) {
                    auto m = it.next();
                    QString mode = m.captured(1);
                    if (!seen.contains(mode)) { seen << mode; m_resCombo->addItem(mode); }
                    if (m.captured(0).contains('*')) cur = mode;
                }
                if (!cur.isEmpty()) m_resCombo->setCurrentText(cur);
                if (m_resCombo->count() == 0)
                    m_resCombo->addItems({QStringLiteral("1280x720"), QStringLiteral("1024x768"), QStringLiteral("800x600")});
                pr->deleteLater();
            });
            pr->start(QStringLiteral("xrandr"), {QStringLiteral("--query")});
        };
        connect(refBtn, &QAbstractButton::clicked, this, populate);
        connect(appBtn, &QAbstractButton::clicked, this, [this]() {
            if (!m_resCombo->currentText().isEmpty())
                QProcess::startDetached(QStringLiteral("xrandr"), {QStringLiteral("-s"), m_resCombo->currentText()});
        });
        populate();

        l->addStretch(1);
        return p;
    }

    QWidget *buildPerformancePage() {
        auto *p = new QWidget();
        auto *l = new QVBoxLayout(p);
        l->setContentsMargins(0, 0, 0, 0);
        l->setSpacing(10);
        l->addWidget(makePageHeader(QStringLiteral("Performance"), p));

        auto &perf = Velqi::Performance::instance();
        const auto &hw = perf.hardware();

        // Detected hardware summary card
        auto *hwCard = new Velqi::Surface(Velqi::Surface::Default, 12, p);
        hwCard->setBordered(true);
        auto *hwLay = new QVBoxLayout(hwCard);
        hwLay->setContentsMargins(16, 14, 16, 14);
        hwLay->setSpacing(6);

        m_perfStatusLbl = new QLabel(hwCard);
        m_perfStatusLbl->setFont(Velqi::Theme::instance().font(Velqi::TypeRole::TitleMedium));
        m_perfDetailLbl = new QLabel(hwCard);
        m_perfDetailLbl->setWordWrap(true);
        m_perfDetailLbl->setObjectName(QStringLiteral("secLbl"));
        auto *hwMeta = new QLabel(
            QStringLiteral("%1 MB RAM  ·  %2 CPU core%3  ·  %4  ·  %5")
                .arg(hw.totalRamMb)
                .arg(hw.cpuCores)
                .arg(hw.cpuCores == 1 ? QString() : QStringLiteral("s"))
                .arg(hw.hypervisor, hw.graphicsRenderer),
            hwCard);
        hwMeta->setWordWrap(true);
        hwMeta->setObjectName(QStringLiteral("secLbl"));
        hwLay->addWidget(m_perfStatusLbl);
        hwLay->addWidget(m_perfDetailLbl);
        hwLay->addWidget(hwMeta);
        l->addWidget(hwCard);

        l->addWidget(makeSectionLabel(QStringLiteral("PERFORMANCE MODE"), p));

        auto *grp = new QVBoxLayout();
        grp->setSpacing(2);

        struct ModeDef { Velqi::PerformanceMode mode; QString icon; Velqi::PreferenceRow::GroupPos pos; };
        const QList<ModeDef> modes = {
            {Velqi::PerformanceMode::Automatic,   QStringLiteral("sliders"), Velqi::PreferenceRow::Top},
            {Velqi::PerformanceMode::UltraLite,   QStringLiteral("memory"),  Velqi::PreferenceRow::Middle},
            {Velqi::PerformanceMode::PowerSaver,  QStringLiteral("moon"),    Velqi::PreferenceRow::Middle},
            {Velqi::PerformanceMode::Balanced,    QStringLiteral("cpu"),     Velqi::PreferenceRow::Middle},
            {Velqi::PerformanceMode::Performance, QStringLiteral("sysmon"),  Velqi::PreferenceRow::Bottom},
        };

        m_perfButtons.clear();
        for (const auto &md : modes) {
            auto *row = new Velqi::PreferenceRow(
                md.icon,
                Velqi::Performance::modeName(md.mode),
                Velqi::Performance::modeDescription(md.mode),
                md.pos, p);
            row->setClickable(true);
            auto *btn = new Velqi::Button(QStringLiteral("Select"), Velqi::Button::Tonal, row);
            btn->setMinimumHeight(30);
            row->setTrailingWidget(btn);

            const Velqi::PerformanceMode modeVal = md.mode;
            auto activateMode = [this, modeVal]() {
                Velqi::Performance::instance().setMode(modeVal, true);
                Velqi::Ipc::notifyPerformanceChanged();
                refreshPerformanceUi();
            };
            connect(btn, &QAbstractButton::clicked, this, activateMode);
            connect(row, &Velqi::PreferenceRow::clicked, this, activateMode);
            m_perfButtons.append({modeVal, btn});
            grp->addWidget(row);
        }
        l->addLayout(grp);

        connect(&Velqi::Performance::instance(), &Velqi::Performance::changed, this, &SettingsWindow::refreshPerformanceUi);
        refreshPerformanceUi();

        l->addStretch(1);
        return p;
    }

    void refreshPerformanceUi() {
        auto &perf = Velqi::Performance::instance();
        const auto cfg = perf.configuredMode();
        const auto eff = perf.effectiveMode();
        const auto &ps = perf.settings();

        if (m_perfStatusLbl) {
            if (cfg == Velqi::PerformanceMode::Automatic) {
                m_perfStatusLbl->setText(QStringLiteral("Automatic — currently using %1")
                                             .arg(Velqi::Performance::modeName(eff)));
            } else {
                m_perfStatusLbl->setText(QStringLiteral("Manual override — %1")
                                             .arg(Velqi::Performance::modeName(eff)));
            }
        }
        if (m_perfDetailLbl) {
            m_perfDetailLbl->setText(
                QStringLiteral("Animations: %1  ·  Scaling: %2  ·  Icon cache: %3 MB  ·  Monitor cadence: %4 ms")
                    .arg(ps.animationsEnabled ? QStringLiteral("On") : QStringLiteral("Off"))
                    .arg(ps.smoothScaling ? QStringLiteral("Smooth") : QStringLiteral("Fast"))
                    .arg(ps.iconCacheLimitKb / 1024)
                    .arg(ps.sysmonIntervalMs));
        }
        for (const auto &pair : m_perfButtons) {
            const bool active = (pair.first == cfg);
            pair.second->setStyleRole(active ? Velqi::Button::Filled : Velqi::Button::Tonal);
            pair.second->setText(active ? QStringLiteral("Active") : QStringLiteral("Select"));
        }
    }

    QWidget *buildNetworkPage() {
        auto *p = new QWidget();
        auto *l = new QVBoxLayout(p);
        l->setContentsMargins(0, 0, 0, 0);
        l->setSpacing(10);
        l->addWidget(makePageHeader(QStringLiteral("Network"), p));

        auto *grp = new QVBoxLayout();
        grp->setSpacing(2);

        m_netRow = new Velqi::PreferenceRow(
            QStringLiteral("network"), QStringLiteral("Connection status"),
            QStringLiteral("Detecting network interfaces..."),
            Velqi::PreferenceRow::Top, p);
        auto *refBtn = new Velqi::Button(QStringLiteral("Refresh"), Velqi::Button::Tonal, m_netRow);
        m_netRow->setTrailingWidget(refBtn);

        auto *dhcpRow = new Velqi::PreferenceRow(
            QStringLiteral("refresh"), QStringLiteral("Renew IP address"),
            QStringLiteral("Request a fresh address from DHCP"),
            Velqi::PreferenceRow::Bottom, p);
        auto *dhcpBtn = new Velqi::Button(QStringLiteral("Renew"), Velqi::Button::Filled, dhcpRow);
        dhcpRow->setTrailingWidget(dhcpBtn);

        grp->addWidget(m_netRow);
        grp->addWidget(dhcpRow);
        l->addLayout(grp);

        auto refreshNet = [this]() {
            QStringList lines;
            for (const QNetworkInterface &iface : QNetworkInterface::allInterfaces()) {
                if (iface.flags().testFlag(QNetworkInterface::IsLoopBack) ||
                    !iface.flags().testFlag(QNetworkInterface::IsUp))
                    continue;
                for (const QNetworkAddressEntry &entry : iface.addressEntries()) {
                    if (entry.ip().protocol() == QAbstractSocket::IPv4Protocol) {
                        lines << QStringLiteral("%1 — %2/%3").arg(iface.name(), entry.ip().toString()).arg(entry.prefixLength());
                    }
                }
            }
            m_netRow->setSubtitle(lines.isEmpty() ? QStringLiteral("Not connected") : lines.join(QStringLiteral("  ·  ")));
        };
        connect(refBtn, &QAbstractButton::clicked, this, refreshNet);
        connect(dhcpBtn, &QAbstractButton::clicked, this, [this, refreshNet]() {
            auto *pr = new QProcess(this);
            connect(pr, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this, [pr, refreshNet](int, QProcess::ExitStatus) {
                pr->deleteLater();
                refreshNet();
            });
            pr->start(QStringLiteral("/etc/init.d/velqi-net"), {QStringLiteral("restart")});
        });
        refreshNet();

        l->addStretch(1);
        return p;
    }

    QWidget *buildSoundPage() {
        auto *p = new QWidget();
        auto *l = new QVBoxLayout(p);
        l->setContentsMargins(0, 0, 0, 0);
        l->setSpacing(10);
        l->addWidget(makePageHeader(QStringLiteral("Sound"), p));

        auto *grp = new QVBoxLayout();
        grp->setSpacing(2);

        auto *volRow = new Velqi::PreferenceRow(
            QStringLiteral("volume"), QStringLiteral("Output volume"),
            QStringLiteral("Master audio level"),
            Velqi::PreferenceRow::Top, p);
        auto *sliderWrap = new QWidget(volRow);
        auto *sl = new QHBoxLayout(sliderWrap);
        sl->setContentsMargins(0, 0, 0, 0);
        sl->setSpacing(10);
        auto *slider = new Velqi::Slider(sliderWrap);
        slider->setFixedWidth(200);
        slider->setRange(0, 100);
        slider->setValue(75);
        auto *pctLbl = new QLabel(QStringLiteral("75%"), sliderWrap);
        pctLbl->setFixedWidth(36);
        pctLbl->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        sl->addWidget(slider);
        sl->addWidget(pctLbl);
        volRow->setTrailingWidget(sliderWrap);

        auto *testRow = new Velqi::PreferenceRow(
            QStringLiteral("bell"), QStringLiteral("Test output"),
            QStringLiteral("Play a brief tone through the active audio device"),
            Velqi::PreferenceRow::Bottom, p);
        auto *testBtn = new Velqi::Button(QStringLiteral("Play tone"), Velqi::Button::Tonal, testRow);
        testRow->setTrailingWidget(testBtn);

        grp->addWidget(volRow);
        grp->addWidget(testRow);
        l->addLayout(grp);

        auto *am = new QProcess(this);
        connect(am, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this, [am, slider, pctLbl](int, QProcess::ExitStatus) {
            QRegularExpression rx(QStringLiteral("\\[(\\d+)%\\]"));
            auto m = rx.match(QString::fromUtf8(am->readAllStandardOutput()));
            if (m.hasMatch()) {
                slider->setValue(m.captured(1).toInt());
                pctLbl->setText(m_volText(slider->value()));
            }
            am->deleteLater();
        });
        am->start(QStringLiteral("amixer"), {QStringLiteral("get"), QStringLiteral("Master")});

        connect(slider, &Velqi::Slider::valueChanged, this, [pctLbl](int v) {
            pctLbl->setText(QString::number(v) + '%');
            QProcess::startDetached(QStringLiteral("amixer"), {QStringLiteral("-q"), QStringLiteral("sset"),
                                    QStringLiteral("Master"), QString::number(v) + '%', QStringLiteral("unmute")});
        });
        connect(testBtn, &QAbstractButton::clicked, this, []() {
            QProcess::startDetached(QStringLiteral("speaker-test"),
                                    {QStringLiteral("-t"), QStringLiteral("sine"), QStringLiteral("-f"), QStringLiteral("660"), QStringLiteral("-l"), QStringLiteral("1")});
        });

        l->addStretch(1);
        return p;
    }

    static QString m_volText(int v) { return QString::number(v) + '%'; }

    QWidget *buildSecurityPage() {
        auto *p = new QWidget();
        auto *l = new QVBoxLayout(p);
        l->setContentsMargins(0, 0, 0, 0);
        l->setSpacing(10);
        l->addWidget(makePageHeader(QStringLiteral("Security"), p));

        const QString confPath = QDir::homePath() + QStringLiteral("/.config/velqi/session.conf");
        auto *grp = new QVBoxLayout();
        grp->setSpacing(2);

        auto *loginRow = new Velqi::PreferenceRow(
            QStringLiteral("user"), QStringLiteral("Require password at startup"),
            QStringLiteral("Show the Velqi login screen before starting your desktop"),
            Velqi::PreferenceRow::Top, p);
        auto *loginSw = new Velqi::Switch(loginRow);
        {
            QSettings s(confPath, QSettings::IniFormat);
            loginSw->setChecked(s.value(QStringLiteral("require_login"), false).toBool());
        }
        connect(loginSw, &QAbstractButton::toggled, this, [confPath](bool on) {
            QSettings s(confPath, QSettings::IniFormat);
            s.setValue(QStringLiteral("require_login"), on);
            s.sync();
        });
        loginRow->setTrailingWidget(loginSw);

        auto *lockRow = new Velqi::PreferenceRow(
            QStringLiteral("lock"), QStringLiteral("Lock screen now"),
            QStringLiteral("Lock the active session immediately"),
            Velqi::PreferenceRow::Bottom, p);
        auto *lockBtn = new Velqi::Button(QStringLiteral("Lock"), Velqi::Button::Tonal, lockRow);
        connect(lockBtn, &QAbstractButton::clicked, this, []() { Velqi::Ipc::requestLock(); });
        lockRow->setTrailingWidget(lockBtn);

        grp->addWidget(loginRow);
        grp->addWidget(lockRow);
        l->addLayout(grp);

        l->addWidget(makeSectionLabel(QStringLiteral("PASSWORD"), p));
        auto *pwCard = new Velqi::Surface(Velqi::Surface::Default, 12, p);
        auto *pwl = new QHBoxLayout(pwCard);
        pwl->setContentsMargins(14, 12, 14, 12);
        pwl->setSpacing(8);
        auto *p1 = new QLineEdit(pwCard); p1->setEchoMode(QLineEdit::Password); p1->setPlaceholderText(QStringLiteral("New password"));
        auto *p2 = new QLineEdit(pwCard); p2->setEchoMode(QLineEdit::Password); p2->setPlaceholderText(QStringLiteral("Confirm password"));
        auto *savePw = new Velqi::Button(QStringLiteral("Update"), Velqi::Button::Filled, pwCard);
        connect(savePw, &QAbstractButton::clicked, this, [this, p1, p2]() {
            if (p1->text().isEmpty() || p1->text() != p2->text()) {
                QMessageBox::warning(this, QStringLiteral("Password"), QStringLiteral("Passwords must match and cannot be empty."));
                return;
            }
            QProcess ch;
            ch.start(QStringLiteral("chpasswd"), QStringList{});
            if (ch.waitForStarted(1000)) {
                QString user = qEnvironmentVariable("USER", QStringLiteral("root"));
                ch.write((user + ':' + p1->text() + '\n').toUtf8());
                ch.closeWriteChannel();
                ch.waitForFinished(2000);
                p1->clear(); p2->clear();
                QMessageBox::information(this, QStringLiteral("Password"), QStringLiteral("Password updated."));
            }
        });
        pwl->addWidget(p1, 1);
        pwl->addWidget(p2, 1);
        pwl->addWidget(savePw);
        l->addWidget(pwCard);

        l->addStretch(1);
        return p;
    }

    QWidget *buildAboutPage() {
        auto *p = new QWidget();
        auto *l = new QVBoxLayout(p);
        l->setContentsMargins(0, 0, 0, 0);
        l->setSpacing(12);
        l->addWidget(makePageHeader(QStringLiteral("About"), p));

        auto *hero = new Velqi::Surface(Velqi::Surface::Default, 14, p);
        hero->setBordered(true);
        auto *hl = new QHBoxLayout(hero);
        hl->setContentsMargins(20, 18, 20, 18);
        hl->setSpacing(16);
        auto *logo = new QLabel(hero);
        logo->setPixmap(Velqi::Icon::appPixmap(QStringLiteral("velqi"), 44));
        auto *txt = new QVBoxLayout();
        txt->setSpacing(2);
        auto *name = new QLabel(QStringLiteral("Velqi OS"), hero);
        name->setFont(Velqi::Theme::instance().font(Velqi::TypeRole::HeadlineMedium));
        auto *ver = new QLabel(QStringLiteral("Version 0.1.0"), hero);
        ver->setObjectName(QStringLiteral("secLbl"));
        txt->addWidget(name);
        txt->addWidget(ver);
        hl->addWidget(logo);
        hl->addLayout(txt, 1);
        l->addWidget(hero);

        struct utsname u{};
        uname(&u);
        const QString cpu = readProcKey(QStringLiteral("/proc/cpuinfo"), QStringLiteral("model name"));
        const QString memKb = readProcKey(QStringLiteral("/proc/meminfo"), QStringLiteral("MemTotal"));
        const double memMb = memKb.split(' ', Qt::SkipEmptyParts).value(0).toDouble() / 1024.0;

        auto *grp = new QVBoxLayout();
        grp->setSpacing(2);
        grp->addWidget(new Velqi::PreferenceRow(QStringLiteral("info"), QStringLiteral("Kernel"),
                                                QStringLiteral("%1 %2 (%3)").arg(u.sysname, u.release, u.machine),
                                                Velqi::PreferenceRow::Top, p));
        grp->addWidget(new Velqi::PreferenceRow(QStringLiteral("cpu"), QStringLiteral("Processor"),
                                                cpu.isEmpty() ? QStringLiteral("x86 Compatible") : cpu,
                                                Velqi::PreferenceRow::Middle, p));
        grp->addWidget(new Velqi::PreferenceRow(QStringLiteral("memory"), QStringLiteral("Memory"),
                                                QStringLiteral("%1 MB").arg(int(memMb)),
                                                Velqi::PreferenceRow::Bottom, p));
        l->addLayout(grp);
        l->addStretch(1);
        return p;
    }

    QList<Velqi::NavItem *> m_navs;
    QVector<bool> m_pageBuilt;
    QStackedWidget *m_stack = nullptr;
    Velqi::SegmentedControl *m_modeSeg = nullptr;
    Velqi::Switch *m_dynSwitch = nullptr;
    QComboBox *m_resCombo = nullptr;
    Velqi::PreferenceRow *m_netRow = nullptr;
    QLabel *m_perfStatusLbl = nullptr;
    QLabel *m_perfDetailLbl = nullptr;
    QList<QPair<Velqi::PerformanceMode, Velqi::Button *>> m_perfButtons;
};

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("velqi-settings"));
    SettingsWindow w;
    w.show();
    return app.exec();
}

#include "main.moc"
