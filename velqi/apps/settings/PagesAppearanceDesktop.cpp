#include "SettingsWindow.h"

#include <QAbstractButton>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QImageReader>
#include <QLabel>
#include <QPainter>
#include <QPainterPath>
#include <QProcess>
#include <QRegularExpression>
#include <QScreen>
#include <QSettings>

namespace VelqiSettings {

namespace {

class AccentSwatch : public QAbstractButton {
public:
    AccentSwatch(const QString &name, const QColor &col, QWidget *parent = nullptr)
        : QAbstractButton(parent), m_name(name), m_col(col) {
        setFixedSize(62, 54);
        setCursor(Qt::PointingHandCursor);
    }
    void setSelected(bool s) { m_sel = s; update(); }
protected:
    void paintEvent(QPaintEvent *) override {
        QPainter pt(this);
        pt.setRenderHint(QPainter::Antialiasing, true);
        const auto &p = Velqi::Theme::instance().palette();
        const QPointF c(width() / 2.0, 20.0);
        if (m_sel) {
            pt.setPen(QPen(p.onSurface, 1.8));
            pt.setBrush(Qt::NoBrush);
            pt.drawEllipse(c, 16.0, 16.0);
        }
        pt.setPen(Qt::NoPen);
        pt.setBrush(m_col);
        pt.drawEllipse(c, 12.5, 12.5);
        pt.setPen(m_sel ? p.onSurface : p.onSurfaceVariant);
        pt.setFont(Velqi::Theme::instance().font(Velqi::TypeRole::LabelMedium));
        pt.drawText(QRect(0, 38, width(), 16), Qt::AlignCenter, m_name);
    }
private:
    QString m_name;
    QColor m_col;
    bool m_sel = false;
};

class WallpaperTile : public QAbstractButton {
public:
    WallpaperTile(const QString &path, const QString &label, QWidget *parent = nullptr)
        : QAbstractButton(parent), m_path(path), m_label(label) {
        setFixedSize(164, 108);
        setCursor(Qt::PointingHandCursor);
        QImageReader r(path);
        r.setScaledSize(QSize(164, 92));
        QImage img = r.read();
        if (!img.isNull()) m_thumb = QPixmap::fromImage(img);
    }
    void setSelected(bool s) { m_sel = s; update(); }
    QString path() const { return m_path; }
protected:
    void paintEvent(QPaintEvent *) override {
        QPainter pt(this);
        pt.setRenderHint(QPainter::Antialiasing, true);
        const auto &p = Velqi::Theme::instance().palette();
        QRect imgR(2, 2, width() - 4, 84);
        QPainterPath clip;
        clip.addRoundedRect(imgR, 8, 8);
        pt.save();
        pt.setClipPath(clip);
        if (!m_thumb.isNull()) pt.drawPixmap(imgR, m_thumb);
        else pt.fillRect(imgR, p.surfaceContainerHigh);
        pt.restore();
        pt.setPen(QPen(m_sel ? p.primary : p.outlineVariant, m_sel ? 2.2 : 1.0));
        pt.setBrush(Qt::NoBrush);
        pt.drawRoundedRect(imgR, 8, 8);
        pt.setPen(m_sel ? p.primary : p.onSurfaceVariant);
        pt.setFont(Velqi::Theme::instance().font(Velqi::TypeRole::LabelMedium));
        pt.drawText(QRect(0, 89, width(), 18), Qt::AlignCenter, m_label);
    }
private:
    QString m_path;
    QString m_label;
    QPixmap m_thumb;
    bool m_sel = false;
};

} // namespace

// ============================================================
// 1. APPEARANCE
// ============================================================
QWidget *SettingsWindow::buildAppearancePage() {
    QVBoxLayout *lay = nullptr;
    QWidget *page = makeScrollPage(m_stack, &lay);
    lay->addWidget(makePageTitle(QStringLiteral("Appearance"),
                                 QStringLiteral("Theme mode, wallpaper-derived colors, typography, and motion."), page));

    auto &theme = Velqi::Theme::instance();

    // Theme Mode + Dynamic Color
    auto *modeSeg = new Velqi::SegmentedControl({QStringLiteral("Dark"), QStringLiteral("Light")}, page);
    modeSeg->setFixedSize(148, 30);
    modeSeg->setCurrentIndex(theme.isDark() ? 0 : 1);
    auto *modeRow = new Velqi::PreferenceRow(QStringLiteral("moon"), QStringLiteral("Color mode"),
                                       QStringLiteral("Switch between charcoal dark and warm light surfaces"),
                                       Velqi::PreferenceRow::Top, page);
    modeRow->setTrailingWidget(modeSeg);

    auto *dynToggle = new Velqi::Switch(page);
    dynToggle->setChecked(theme.isDynamicColor());
    auto *dynRow = new Velqi::PreferenceRow(QStringLiteral("palette"), QStringLiteral("Dynamic wallpaper color"),
                                      QStringLiteral("Derive accent tones automatically from the active wallpaper"),
                                      Velqi::PreferenceRow::Bottom, page);
    dynRow->setTrailingWidget(dynToggle);
    lay->addWidget(modeRow);
    lay->addWidget(dynRow);

    connect(modeSeg, &Velqi::SegmentedControl::currentChanged, page, [](int idx) {
        Velqi::Theme::instance().setDark(idx == 0, true);
    });
    connect(dynToggle, &Velqi::Switch::toggled, page, [](bool on) {
        Velqi::Theme::instance().setDynamicColor(on, true);
    });

    // Curated Accents
    lay->addSpacing(6);
    lay->addWidget(new Velqi::SectionHeader(QStringLiteral("Accent palette"), page));
    auto *accCard = new Velqi::Surface(Velqi::Surface::Default, 10, page);
    auto *accLay = new QHBoxLayout(accCard);
    accLay->setContentsMargins(12, 10, 12, 8);
    accLay->setSpacing(6);
    QList<AccentSwatch *> swatches;
    for (const auto &pr : Velqi::Theme::curatedAccents()) {
        auto *sw = new AccentSwatch(pr.name, QColor(pr.hex), accCard);
        sw->setSelected(!theme.isDynamicColor() && theme.seedHex().compare(pr.hex, Qt::CaseInsensitive) == 0);
        QString hex = pr.hex;
        connect(sw, &QAbstractButton::clicked, page, [hex, dynToggle]() {
            dynToggle->setChecked(false);
            Velqi::Theme::instance().setSeed(hex, true);
        });
        accLay->addWidget(sw);
        swatches.append(sw);
    }
    accLay->addStretch(1);
    lay->addWidget(accCard);

    // Wallpapers
    lay->addSpacing(6);
    auto *wpHdr = new Velqi::SectionHeader(QStringLiteral("Wallpaper"), page);
    wpHdr->setAction(QStringLiteral("Choose image..."), [page]() {
        const QString f = QFileDialog::getOpenFileName(page, QStringLiteral("Select Wallpaper"), QDir::homePath(),
                                                       QStringLiteral("Images (*.jpg *.jpeg *.png *.webp)"));
        if (!f.isEmpty()) Velqi::Theme::instance().setWallpaper(f, true);
    });
    lay->addWidget(wpHdr);

    auto *wpGridHost = new QWidget(page);
    auto *wpGrid = new QGridLayout(wpGridHost);
    wpGrid->setContentsMargins(0, 0, 0, 0);
    wpGrid->setSpacing(10);

    QStringList wpDirs = {
        QStringLiteral("/usr/share/velqi/wallpapers"),
        QCoreApplication::applicationDirPath() + QStringLiteral("/../../assets/wallpapers"),
        QCoreApplication::applicationDirPath() + QStringLiteral("/../../../velqi/assets/wallpapers")
    };
    QList<WallpaperTile *> wpTiles;
    int col = 0, row = 0;
    QStringList seen;
    for (const QString &d : wpDirs) {
        QDir dir(d);
        if (!dir.exists()) continue;
        for (const QFileInfo &fi : dir.entryInfoList({"*.jpg", "*.png"}, QDir::Files, QDir::Name)) {
            if (seen.contains(fi.fileName())) continue;
            seen.append(fi.fileName());
            QString label = fi.baseName();
            label.remove(QStringLiteral("velqi-"));
            label.replace('-', ' ');
            if (!label.isEmpty()) label[0] = label[0].toUpper();
            auto *tile = new WallpaperTile(fi.absoluteFilePath(), label, wpGridHost);
            tile->setSelected(theme.wallpaper() == fi.absoluteFilePath());
            QString p = fi.absoluteFilePath();
            connect(tile, &QAbstractButton::clicked, page, [p]() {
                Velqi::Theme::instance().setWallpaper(p, true);
            });
            wpGrid->addWidget(tile, row, col);
            wpTiles.append(tile);
            if (++col >= 3) { col = 0; ++row; }
        }
    }
    lay->addWidget(wpGridHost);

    // Typography, Icons & Motion
    lay->addSpacing(6);
    lay->addWidget(new Velqi::SectionHeader(QStringLiteral("Typography and interface"), page));

    auto *fontCombo = new QComboBox(page);
    fontCombo->addItems({QStringLiteral("Inter"), QStringLiteral("DejaVu Sans"), QStringLiteral("Liberation Sans"), QStringLiteral("JetBrains Mono")});
    fontCombo->setCurrentText(theme.fontFamily());
    auto *fontRow = new Velqi::PreferenceRow(QStringLiteral("notes"), QStringLiteral("Interface font"),
                                       QStringLiteral("Primary typeface used across desktop surfaces"),
                                       Velqi::PreferenceRow::Top, page);
    fontRow->setTrailingWidget(fontCombo);
    connect(fontCombo, &QComboBox::currentTextChanged, page, [](const QString &fam) {
        Velqi::Theme::instance().setFontFamily(fam, true);
    });

    auto *scaleWrap = new QWidget(page);
    auto *scaleLay = new QHBoxLayout(scaleWrap);
    scaleLay->setContentsMargins(0, 0, 0, 0);
    scaleLay->setSpacing(8);
    auto *scaleSlider = new Velqi::Slider(scaleWrap);
    scaleSlider->setRange(85, 140);
    scaleSlider->setValue(qRound(theme.fontScale() * 100.0));
    scaleSlider->setFixedWidth(150);
    auto *scaleVal = new QLabel(QStringLiteral("%1%").arg(qRound(theme.fontScale() * 100.0)), scaleWrap);
    scaleVal->setFixedWidth(40);
    scaleLay->addWidget(scaleSlider);
    scaleLay->addWidget(scaleVal);
    auto *scaleRow = new Velqi::PreferenceRow(QStringLiteral("accessibility"), QStringLiteral("Text size"),
                                        QStringLiteral("Scale typography across all Velqi applications"),
                                        Velqi::PreferenceRow::Middle, page);
    scaleRow->setTrailingWidget(scaleWrap);
    connect(scaleSlider, &Velqi::Slider::valueChanged, page, [scaleVal](int v) {
        scaleVal->setText(QStringLiteral("%1%").arg(v));
        Velqi::Theme::instance().setFontScale(v / 100.0, true);
    });

    auto *iconSeg = new Velqi::SegmentedControl({QStringLiteral("Compact"), QStringLiteral("Default"), QStringLiteral("Large")}, page);
    iconSeg->setFixedSize(210, 30);
    iconSeg->setCurrentIndex(theme.iconSizePreset());
    auto *iconRow = new Velqi::PreferenceRow(QStringLiteral("apps"), QStringLiteral("Icon size"),
                                       QStringLiteral("Adjust shelf and launcher icon scale"),
                                       Velqi::PreferenceRow::Middle, page);
    iconRow->setTrailingWidget(iconSeg);
    connect(iconSeg, &Velqi::SegmentedControl::currentChanged, page, [](int idx) {
        Velqi::Theme::instance().setIconSizePreset(idx, true);
    });

    auto *animToggle = new Velqi::Switch(page);
    animToggle->setChecked(!theme.reducedMotion());
    auto *animRow = new Velqi::PreferenceRow(QStringLiteral("display"), QStringLiteral("Interface animations"),
                                       QStringLiteral("Smooth transitions for menus, popups, and notifications"),
                                       Velqi::PreferenceRow::Bottom, page);
    animRow->setTrailingWidget(animToggle);
    connect(animToggle, &Velqi::Switch::toggled, page, [](bool on) {
        Velqi::Theme::instance().setReducedMotion(!on, true);
    });

    lay->addWidget(fontRow);
    lay->addWidget(scaleRow);
    lay->addWidget(iconRow);
    lay->addWidget(animRow);

    connect(&Velqi::Theme::instance(), &Velqi::Theme::changed, page, [modeSeg, dynToggle, swatches, wpTiles]() {
        const auto &t = Velqi::Theme::instance();
        modeSeg->setCurrentIndex(t.isDark() ? 0 : 1);
        dynToggle->setChecked(t.isDynamicColor());
        const auto accents = Velqi::Theme::curatedAccents();
        for (int i = 0; i < swatches.size() && i < accents.size(); ++i)
            swatches[i]->setSelected(!t.isDynamicColor() && t.seedHex().compare(accents[i].hex, Qt::CaseInsensitive) == 0);
        for (auto *wt : wpTiles)
            wt->setSelected(wt->path() == t.wallpaper());
    });

    return page;
}

// ============================================================
// 2. DESKTOP
// ============================================================
QWidget *SettingsWindow::buildDesktopPage() {
    QVBoxLayout *lay = nullptr;
    QWidget *page = makeScrollPage(m_stack, &lay);
    lay->addWidget(makePageTitle(QStringLiteral("Desktop"),
                                 QStringLiteral("Shelf position, workspaces, and pinned shelf applications."), page));

    const QString confPath = QDir::homePath() + QStringLiteral("/.config/velqi/desktop.conf");
    QSettings ds(confPath, QSettings::IniFormat);

    auto *posSeg = new Velqi::SegmentedControl({QStringLiteral("Bottom"), QStringLiteral("Top")}, page);
    posSeg->setFixedSize(160, 30);
    posSeg->setCurrentIndex(ds.value(QStringLiteral("shelf_position"), QStringLiteral("bottom")).toString() == QLatin1String("top") ? 1 : 0);
    auto *posRow = new Velqi::PreferenceRow(QStringLiteral("desktop"), QStringLiteral("Shelf position"),
                                      QStringLiteral("Dock the shelf along the bottom or top screen edge"),
                                      Velqi::PreferenceRow::Top, page);
    posRow->setTrailingWidget(posSeg);

    auto *wsCombo = new QComboBox(page);
    wsCombo->addItems({QStringLiteral("1 Workspace"), QStringLiteral("2 Workspaces"), QStringLiteral("3 Workspaces"), QStringLiteral("4 Workspaces")});
    wsCombo->setCurrentIndex(qBound(0, ds.value(QStringLiteral("workspaces"), 2).toInt() - 1, 3));
    auto *wsRow = new Velqi::PreferenceRow(QStringLiteral("apps"), QStringLiteral("Virtual workspaces"),
                                     QStringLiteral("Switch workspaces with Ctrl+Alt+Left / Right or shelf buttons"),
                                     Velqi::PreferenceRow::Bottom, page);
    wsRow->setTrailingWidget(wsCombo);

    lay->addWidget(posRow);
    lay->addWidget(wsRow);

    lay->addSpacing(6);
    lay->addWidget(new Velqi::SectionHeader(QStringLiteral("Pinned shelf applications"), page));

    const QStringList defPinned = {
        QStringLiteral("browser"), QStringLiteral("files"), QStringLiteral("terminal"),
        QStringLiteral("store"), QStringLiteral("notes"), QStringLiteral("gallery"),
        QStringLiteral("settings")
    };
    QStringList currentPinned = ds.value(QStringLiteral("pinned_apps"), defPinned.join(',')).toString().split(',', Qt::SkipEmptyParts);

    struct PinOpt { QString key; QString label; };
    const QList<PinOpt> opts = {
        {QStringLiteral("browser"),   QStringLiteral("Web Browser (Firefox ESR)")},
        {QStringLiteral("files"),     QStringLiteral("Files")},
        {QStringLiteral("terminal"),  QStringLiteral("Terminal")},
        {QStringLiteral("store"),     QStringLiteral("Velqi Store")},
        {QStringLiteral("notes"),     QStringLiteral("Notes")},
        {QStringLiteral("gallery"),   QStringLiteral("Gallery")},
        {QStringLiteral("sysmon"),    QStringLiteral("System Monitor")},
        {QStringLiteral("calc"),      QStringLiteral("Calculator")},
        {QStringLiteral("clock"),     QStringLiteral("Clock")},
        {QStringLiteral("archive"),   QStringLiteral("Archive Manager")},
        {QStringLiteral("updates"),   QStringLiteral("Software Updates")},
        {QStringLiteral("settings"),  QStringLiteral("Settings")}
    };

    auto *pinCard = new Velqi::Surface(Velqi::Surface::Default, 10, page);
    auto *pinGrid = new QGridLayout(pinCard);
    pinGrid->setContentsMargins(14, 12, 14, 12);
    pinGrid->setSpacing(8);

    QList<QPair<QString, QCheckBox *>> pinBoxes;
    for (int i = 0; i < opts.size(); ++i) {
        auto *cb = new QCheckBox(opts[i].label, pinCard);
        cb->setChecked(currentPinned.contains(opts[i].key));
        pinGrid->addWidget(cb, i / 2, i % 2);
        pinBoxes.append({opts[i].key, cb});
    }
    lay->addWidget(pinCard);

    auto saveDesktop = [confPath, posSeg, wsCombo, pinBoxes]() {
        QDir().mkpath(QFileInfo(confPath).absolutePath());
        QSettings s(confPath, QSettings::IniFormat);
        s.setValue(QStringLiteral("shelf_position"), posSeg->currentIndex() == 1 ? QStringLiteral("top") : QStringLiteral("bottom"));
        s.setValue(QStringLiteral("workspaces"), wsCombo->currentIndex() + 1);
        QStringList pinned;
        for (const auto &pair : pinBoxes)
            if (pair.second->isChecked()) pinned.append(pair.first);
        if (pinned.isEmpty()) pinned << QStringLiteral("files") << QStringLiteral("settings");
        s.setValue(QStringLiteral("pinned_apps"), pinned.join(','));
        s.sync();
        Velqi::Ipc::notifyDesktopChanged();
    };

    connect(posSeg, &Velqi::SegmentedControl::currentChanged, page, [saveDesktop](int) { saveDesktop(); });
    connect(wsCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), page, [saveDesktop](int) { saveDesktop(); });
    for (const auto &pair : pinBoxes)
        connect(pair.second, &QCheckBox::toggled, page, [saveDesktop](bool) { saveDesktop(); });

    return page;
}

// ============================================================
// 3. ACCESSIBILITY
// ============================================================
QWidget *SettingsWindow::buildAccessibilityPage() {
    QVBoxLayout *lay = nullptr;
    QWidget *page = makeScrollPage(m_stack, &lay);
    lay->addWidget(makePageTitle(QStringLiteral("Accessibility"),
                                 QStringLiteral("Legibility, contrast, motion comfort, and pointer visibility."), page));

    auto &theme = Velqi::Theme::instance();
    const QString accConf = QDir::homePath() + QStringLiteral("/.config/velqi/accessibility.conf");
    QSettings as(accConf, QSettings::IniFormat);

    auto *hcToggle = new Velqi::Switch(page);
    hcToggle->setChecked(theme.highContrast());
    auto *hcRow = new Velqi::PreferenceRow(QStringLiteral("accessibility"), QStringLiteral("High contrast"),
                                     QStringLiteral("Increase outline separation and text contrast across all apps"),
                                     Velqi::PreferenceRow::Top, page);
    hcRow->setTrailingWidget(hcToggle);
    connect(hcToggle, &Velqi::Switch::toggled, page, [](bool on) {
        Velqi::Theme::instance().setHighContrast(on, true);
    });

    auto *rmToggle = new Velqi::Switch(page);
    rmToggle->setChecked(theme.reducedMotion());
    auto *rmRow = new Velqi::PreferenceRow(QStringLiteral("display"), QStringLiteral("Reduced motion"),
                                     QStringLiteral("Disable window and notification slide transitions"),
                                     Velqi::PreferenceRow::Middle, page);
    rmRow->setTrailingWidget(rmToggle);
    connect(rmToggle, &Velqi::Switch::toggled, page, [](bool on) {
        Velqi::Theme::instance().setReducedMotion(on, true);
    });

    auto *scaleCombo = new QComboBox(page);
    scaleCombo->addItem(QStringLiteral("Small (90%)"), 0.90);
    scaleCombo->addItem(QStringLiteral("Normal (100%)"), 1.00);
    scaleCombo->addItem(QStringLiteral("Large (115%)"), 1.15);
    scaleCombo->addItem(QStringLiteral("Extra Large (130%)"), 1.30);
    int bestIdx = 1;
    double curScale = theme.fontScale();
    if (curScale < 0.95) bestIdx = 0;
    else if (curScale > 1.22) bestIdx = 3;
    else if (curScale > 1.07) bestIdx = 2;
    scaleCombo->setCurrentIndex(bestIdx);
    auto *scRow = new Velqi::PreferenceRow(QStringLiteral("notes"), QStringLiteral("Text scaling"),
                                     QStringLiteral("Resize interface fonts for easier reading"),
                                     Velqi::PreferenceRow::Middle, page);
    scRow->setTrailingWidget(scaleCombo);
    connect(scaleCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), page, [scaleCombo](int idx) {
        Velqi::Theme::instance().setFontScale(scaleCombo->itemData(idx).toDouble(), true);
    });

    auto *curToggle = new Velqi::Switch(page);
    curToggle->setChecked(as.value(QStringLiteral("large_cursor"), false).toBool());
    auto *curRow = new Velqi::PreferenceRow(QStringLiteral("keyboard"), QStringLiteral("Large mouse pointer"),
                                      QStringLiteral("Set Xcursor size to 36px (applies to newly opened windows)"),
                                      Velqi::PreferenceRow::Bottom, page);
    curRow->setTrailingWidget(curToggle);
    connect(curToggle, &Velqi::Switch::toggled, page, [accConf](bool on) {
        QDir().mkpath(QFileInfo(accConf).absolutePath());
        QSettings s(accConf, QSettings::IniFormat);
        s.setValue(QStringLiteral("large_cursor"), on);
        s.sync();
        QFile xr(QDir::homePath() + QStringLiteral("/.Xresources"));
        QString txt = readFileAll(xr.fileName());
        txt.remove(QRegularExpression(QStringLiteral("^Xcursor\\.size:.*\\n?"), QRegularExpression::MultilineOption));
        txt += QStringLiteral("Xcursor.size: %1\n").arg(on ? 36 : 24);
        if (xr.open(QIODevice::WriteOnly | QIODevice::Truncate)) xr.write(txt.toUtf8());
        QProcess::startDetached(QStringLiteral("xrdb"), {QStringLiteral("-merge"), xr.fileName()});
    });

    lay->addWidget(hcRow);
    lay->addWidget(rmRow);
    lay->addWidget(scRow);
    lay->addWidget(curRow);

    return page;
}

// ============================================================
// 4. DISPLAY
// ============================================================
QWidget *SettingsWindow::buildDisplayPage() {
    QVBoxLayout *lay = nullptr;
    QWidget *page = makeScrollPage(m_stack, &lay);
    lay->addWidget(makePageTitle(QStringLiteral("Display"),
                                 QStringLiteral("Connected monitors, resolution, refresh rate, orientation, and scaling."), page));

    struct OutputInfo {
        QString name;
        bool active = false;
        QString currentMode;
        QStringList modes;
        QMap<QString, QStringList> ratesByMode;
    };

    auto *outCombo = new QComboBox(page);
    auto *resCombo = new QComboBox(page);
    auto *rateCombo = new QComboBox(page);
    auto *rotCombo = new QComboBox(page);
    rotCombo->addItems({QStringLiteral("normal"), QStringLiteral("left"), QStringLiteral("right"), QStringLiteral("inverted")});
    auto *dpiCombo = new QComboBox(page);
    dpiCombo->addItem(QStringLiteral("100% (96 DPI)"), 96);
    dpiCombo->addItem(QStringLiteral("115% (110 DPI)"), 110);
    dpiCombo->addItem(QStringLiteral("125% (120 DPI)"), 120);
    dpiCombo->addItem(QStringLiteral("150% (144 DPI)"), 144);

    auto *statusLbl = new QLabel(page);
    statusLbl->setWordWrap(true);

    auto *outputsPtr = new QList<OutputInfo>();
    connect(page, &QObject::destroyed, [outputsPtr]() { delete outputsPtr; });

    auto populateRates = [outputsPtr, outCombo, resCombo, rateCombo]() {
        rateCombo->clear();
        int idx = outCombo->currentIndex();
        if (idx < 0 || idx >= outputsPtr->size()) return;
        const QString mode = resCombo->currentText();
        const QStringList rates = outputsPtr->at(idx).ratesByMode.value(mode);
        if (rates.isEmpty()) rateCombo->addItem(QStringLiteral("Auto"));
        else rateCombo->addItems(rates);
    };

    auto populateModes = [outputsPtr, outCombo, resCombo, populateRates]() {
        resCombo->blockSignals(true);
        resCombo->clear();
        int idx = outCombo->currentIndex();
        if (idx >= 0 && idx < outputsPtr->size()) {
            const auto &o = outputsPtr->at(idx);
            resCombo->addItems(o.modes);
            if (!o.currentMode.isEmpty()) resCombo->setCurrentText(o.currentMode);
        }
        resCombo->blockSignals(false);
        populateRates();
    };

    auto scanDisplays = [outputsPtr, outCombo, statusLbl, populateModes]() {
        outputsPtr->clear();
        outCombo->blockSignals(true);
        outCombo->clear();
        const QString raw = runCmd(QStringLiteral("xrandr"), {QStringLiteral("--query")});
        OutputInfo cur;
        bool inConnected = false;
        const QStringList lines = raw.split('\n');
        QRegularExpression outRx(QStringLiteral("^(\\S+)\\s+(connected|disconnected)\\s*(.*)$"));
        QRegularExpression modeRx(QStringLiteral("^\\s+(\\d+x\\d+)\\s+(.+)$"));
        QRegularExpression rateRx(QStringLiteral("(\\d+(?:\\.\\d+)?)(\\*?)"));
        for (const QString &ln : lines) {
            auto om = outRx.match(ln);
            if (om.hasMatch()) {
                if (inConnected && !cur.name.isEmpty()) outputsPtr->append(cur);
                cur = OutputInfo();
                inConnected = (om.captured(2) == QLatin1String("connected"));
                if (inConnected) {
                    cur.name = om.captured(1);
                    cur.active = om.captured(3).contains(QRegularExpression(QStringLiteral("\\d+x\\d+\\+")));
                }
                continue;
            }
            if (!inConnected) continue;
            auto mm = modeRx.match(ln);
            if (mm.hasMatch()) {
                const QString m = mm.captured(1);
                if (!cur.modes.contains(m)) cur.modes.append(m);
                if (mm.captured(2).contains('*')) cur.currentMode = m;
                auto rit = rateRx.globalMatch(mm.captured(2));
                while (rit.hasNext()) {
                    const auto match = rit.next();
                    if (match.captured(1).toDouble() <= 0) continue;
                    const QString r = match.captured(1) + QStringLiteral(" Hz");
                    if (!match.captured(2).isEmpty()) {
                        cur.ratesByMode[m].removeAll(r);
                        cur.ratesByMode[m].prepend(r);
                    }
                    if (!cur.ratesByMode[m].contains(r)) cur.ratesByMode[m].append(r);
                }
            }
        }
        if (inConnected && !cur.name.isEmpty()) outputsPtr->append(cur);

        for (const auto &o : *outputsPtr)
            outCombo->addItem(QStringLiteral("%1 (%2)").arg(o.name, o.currentMode.isEmpty() ? QStringLiteral("inactive") : o.currentMode), o.name);
        outCombo->blockSignals(false);
        populateModes();

        if (outputsPtr->isEmpty())
            statusLbl->setText(QStringLiteral("No XRandR outputs detected (running without X11 RandR)."));
        else
            statusLbl->setText(QStringLiteral("Detected %1 connected display output(s).").arg(outputsPtr->size()));
    };

    connect(outCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), page, [populateModes](int) { populateModes(); });
    connect(resCombo, &QComboBox::currentTextChanged, page, [populateRates](const QString &) { populateRates(); });

    auto *r1 = new Velqi::PreferenceRow(QStringLiteral("display"), QStringLiteral("Display output"), QStringLiteral("Select active monitor"), Velqi::PreferenceRow::Top, page);
    r1->setTrailingWidget(outCombo);
    auto *r2 = new Velqi::PreferenceRow(QStringLiteral("display"), QStringLiteral("Resolution"), QStringLiteral("Screen pixel dimensions"), Velqi::PreferenceRow::Middle, page);
    r2->setTrailingWidget(resCombo);
    auto *r3 = new Velqi::PreferenceRow(QStringLiteral("clock"), QStringLiteral("Refresh rate"), QStringLiteral("Vertical refresh frequency"), Velqi::PreferenceRow::Middle, page);
    r3->setTrailingWidget(rateCombo);
    auto *r4 = new Velqi::PreferenceRow(QStringLiteral("reboot"), QStringLiteral("Orientation"), QStringLiteral("Rotate display output"), Velqi::PreferenceRow::Middle, page);
    r4->setTrailingWidget(rotCombo);
    auto *r5 = new Velqi::PreferenceRow(QStringLiteral("accessibility"), QStringLiteral("Display scaling"), QStringLiteral("Font DPI and Qt UI scaling"), Velqi::PreferenceRow::Bottom, page);
    r5->setTrailingWidget(dpiCombo);

    lay->addWidget(r1);
    lay->addWidget(r2);
    lay->addWidget(r3);
    lay->addWidget(r4);
    lay->addWidget(r5);

    auto *btnRow = new QHBoxLayout();
    auto *rescanBtn = new Velqi::Button(QStringLiteral("Detect Displays"), Velqi::Button::Outlined, page);
    auto *applyBtn = new Velqi::Button(QStringLiteral("Apply & Save"), Velqi::Button::Filled, page);
    btnRow->addWidget(rescanBtn);
    btnRow->addStretch(1);
    btnRow->addWidget(applyBtn);
    lay->addLayout(btnRow);
    lay->addWidget(statusLbl);

    connect(rescanBtn, &QAbstractButton::clicked, page, scanDisplays);
    connect(applyBtn, &QAbstractButton::clicked, page, [outCombo, resCombo, rateCombo, rotCombo, dpiCombo, statusLbl]() {
        const QString outName = outCombo->currentData().toString();
        const QString mode = resCombo->currentText();
        const QString rate = rateCombo->currentText().section(' ', 0, 0);
        const QString rot = rotCombo->currentText();
        const int dpi = dpiCombo->currentData().toInt();

        if (!outName.isEmpty() && !mode.isEmpty()) {
            QStringList args = {QStringLiteral("--output"), outName, QStringLiteral("--mode"), mode, QStringLiteral("--rotate"), rot};
            if (!rate.isEmpty() && rate != QLatin1String("Auto")) args << QStringLiteral("--rate") << rate;
            int rc = 0;
            QString err = runCmd(QStringLiteral("xrandr"), args, 4000, &rc);
            if (rc != 0) {
                statusLbl->setText(QStringLiteral("xrandr failed: ") + err.trimmed());
                return;
            }
            const QString confPath = QDir::homePath() + QStringLiteral("/.config/velqi/display.conf");
            QDir().mkpath(QFileInfo(confPath).absolutePath());
            QSettings ds(confPath, QSettings::IniFormat);
            ds.setValue(QStringLiteral("output"), outName);
            ds.setValue(QStringLiteral("mode"), mode);
            ds.setValue(QStringLiteral("rate"), rate);
            ds.setValue(QStringLiteral("rotation"), rot);
            ds.setValue(QStringLiteral("dpi"), dpi);
            ds.sync();
        }
        Velqi::Theme::instance().setFontScale(dpi / 96.0, true);
        statusLbl->setText(QStringLiteral("Display configuration applied and saved for next boot."));
    });

    scanDisplays();
    return page;
}

} // namespace VelqiSettings
