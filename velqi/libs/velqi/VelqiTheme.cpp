#include "VelqiTheme.h"
#include "VelqiPlatform.h"

#include <QApplication>
#include <QPalette>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QImage>
#include <QImageReader>
#include <QSettings>
#include <QTimer>
#include <array>
#include <cmath>

#include "VelqiDesign.h"
#include <QStyleOption>
#include <QProxyStyle>
#include <QPainter>
#include <QComboBox>
#include <QMenu>
#include <QLabel>
#include <QPropertyAnimation>
#include <QAbstractItemView>
#include <QScreen>

namespace Velqi {
// Use the style's own hit rectangles so painted thumbs and interactive regions agree.
class DesktopStyle final : public QProxyStyle {
public:
    DesktopStyle():QProxyStyle("Fusion") {}
    int pixelMetric(PixelMetric m,const QStyleOption *o,const QWidget *w) const override {
        if(m==PM_IndicatorWidth || m==PM_IndicatorHeight || m==PM_ExclusiveIndicatorWidth || m==PM_ExclusiveIndicatorHeight)
            return Design::indicator;
        return QProxyStyle::pixelMetric(m,o,w);
    }
    void drawPrimitive(PrimitiveElement e,const QStyleOption *o,QPainter *p,const QWidget *w) const override {
        if(e!=PE_IndicatorCheckBox && e!=PE_IndicatorRadioButton) {
            QProxyStyle::drawPrimitive(e,o,p,w);
            return;
        }
        const auto &c=Theme::instance().palette();
        p->save();
        p->setRenderHint(QPainter::Antialiasing);
        if(!(o->state&State_Enabled)) p->setOpacity(.65);
        QRectF box=QRectF(o->rect).adjusted(1,1,-1,-1);
        bool on=o->state&(State_On|State_NoChange);
        bool radio=e==PE_IndicatorRadioButton;
        p->setPen(QPen(on || o->state&State_MouseOver ? c.primary : c.onSurfaceVariant,1.4));
        p->setBrush(on?c.primary:c.surfaceContainer);
        p->drawRoundedRect(box,radio?10:5,radio?10:5);
        if(on) {
            p->translate(box.center());
            p->setPen(QPen(c.onPrimary,2,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
            if(radio){ p->setBrush(c.onPrimary); p->drawEllipse(QPointF(),3,3); }
            else if(o->state&State_NoChange) p->drawLine(-4,0,4,0);
            else {p->drawLine(-5,0,-1,4);p->drawLine(-1,4,5,-4);}
        }
        p->restore();
    }
    void drawComplexControl(ComplexControl cc,const QStyleOptionComplex *o,QPainter *p,const QWidget *w) const override {
        auto *s=qstyleoption_cast<const QStyleOptionSlider*>(o);
        if(cc!=CC_Slider || !s || s->orientation!=Qt::Horizontal || s->tickPosition!=QSlider::NoTicks) {
            QProxyStyle::drawComplexControl(cc,o,p,w);
            return;
        }
        const auto &c=Theme::instance().palette();
        auto center=subControlRect(cc,o,SC_SliderHandle,w).center();
        p->save();
        p->setRenderHint(QPainter::Antialiasing);
        if(!(s->state&State_Enabled)) p->setOpacity(.6);
        QPoint a(s->rect.left()+6,center.y()), b(s->rect.right()-6,center.y());
        p->setPen(QPen(c.outlineVariant,4,Qt::SolidLine,Qt::RoundCap));
        p->drawLine(a,b);
        p->setPen(QPen(c.primary,4,Qt::SolidLine,Qt::RoundCap));
        p->drawLine(s->upsideDown?b:a,center);
        p->setBrush(c.primary);
        p->setPen(QPen(c.surface,2));
        int r=(s->state&State_Sunken)?6:8;
        p->drawEllipse(center,r,r);
        if((s->state&State_HasFocus) && w && w->window()->testAttribute(Qt::WA_KeyboardFocusChange)){
            p->setPen(QPen(c.primary,1));p->setBrush(Qt::NoBrush);p->drawEllipse(center,10,10);
        }
        p->restore();
    }
};
class Disclosure final : public QWidget {
public:
    explicit Disclosure(QWidget *owner):QWidget(owner) {
        setAttribute(Qt::WA_TransparentForMouseEvents);
        resize(24,24);
    }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(Theme::instance().palette().onSurfaceVariant,1.8,Qt::SolidLine,Qt::RoundCap));
        p.drawLine(7,10,12,15);
        p.drawLine(12,15,17,10);
    }
};
class ControlEvents final : public QObject {
public:
    using QObject::QObject;
    bool eventFilter(QObject *obj,QEvent *e) override {
        if(e->type()!=QEvent::Show && e->type()!=QEvent::Resize) return false;
        if(auto *box=qobject_cast<QComboBox*>(obj)){
            auto *arrow=box->findChild<QWidget*>("velqiDisclosure",Qt::FindDirectChildrenOnly);
            if(!arrow){
                arrow=new Disclosure(box);
                arrow->setObjectName("velqiDisclosure");
                arrow->show();
            }
            arrow->move(box->isRightToLeft()?4:box->width()-28,(box->height()-24)/2);
            arrow->raise();
        }
        return false;
    }
};
}

namespace Velqi {

Theme &Theme::instance() {
    static Theme inst;
    return inst;
}

QList<AccentPreset> Theme::curatedAccents() {
    return {
        {QStringLiteral("sage"),       QStringLiteral("Sage"),       QStringLiteral("#6D9B80")},
        {QStringLiteral("terracotta"), QStringLiteral("Terracotta"), QStringLiteral("#C6785A")},
        {QStringLiteral("lavender"),   QStringLiteral("Lavender"),   QStringLiteral("#9486C8")},
        {QStringLiteral("sky"),        QStringLiteral("Sky"),        QStringLiteral("#6895C2")},
        {QStringLiteral("sand"),       QStringLiteral("Sand"),       QStringLiteral("#B59B70")},
        {QStringLiteral("graphite"),   QStringLiteral("Graphite"),   QStringLiteral("#8C929F")},
        {QStringLiteral("rose"),       QStringLiteral("Rose"),       QStringLiteral("#BE7B8E")},
    };
}

QColor Theme::blend(const QColor &a, const QColor &b, qreal t) {
    t = qBound(0.0, t, 1.0);
    return QColor::fromRgbF(
        a.redF() * (1.0 - t) + b.redF() * t,
        a.greenF() * (1.0 - t) + b.greenF() * t,
        a.blueF() * (1.0 - t) + b.blueF() * t,
        a.alphaF() * (1.0 - t) + b.alphaF() * t
    );
}

static QColor hslTone(qreal hue, qreal sat, qreal light) {
    while (hue < 0.0) hue += 360.0;
    while (hue >= 360.0) hue -= 360.0;
    QColor c;
    c.setHslF(hue / 360.0, qBound(0.0, sat, 1.0), qBound(0.0, light, 1.0));
    return c.toRgb();
}

QString Theme::extractWallpaperSeed(const QString &wallpaperPath) {
    if (wallpaperPath.isEmpty())
        return QStringLiteral("#6D9B80");
    QFileInfo fi(wallpaperPath);
    if (!fi.exists())
        return QStringLiteral("#6D9B80");

    const QString cacheKey = wallpaperPath + QLatin1Char(':') + QString::number(fi.lastModified().toSecsSinceEpoch());
    static QHash<QString, QString> s_memCache;
    auto it = s_memCache.constFind(cacheKey);
    if (it != s_memCache.constEnd())
        return it.value();

    // Check lightweight on-disk seed cache to avoid re-decoding wallpapers on every app launch
    const QString cacheFile = QDir::homePath() + QStringLiteral("/.config/velqi/seed-cache.ini");
    {
        QSettings cs(cacheFile, QSettings::IniFormat);
        const QString saved = cs.value(QString::number(qHash(cacheKey), 16)).toString();
        if (!saved.isEmpty() && QColor(saved).isValid()) {
            s_memCache.insert(cacheKey, saved);
            return saved;
        }
    }

    // Use QImageReader scaled decode (libjpeg DCT downscale) instead of decoding full 1600x900
    QImageReader reader(wallpaperPath);
    reader.setScaledSize(QSize(64, 36));
    QImage small = reader.read();
    if (small.isNull())
        return QStringLiteral("#6D9B80");
    if (small.format() != QImage::Format_RGB32)
        small = small.convertToFormat(QImage::Format_RGB32);

    constexpr int kBins = 24;
    std::array<double, kBins> weight{};
    std::array<double, kBins> hueSum{};
    std::array<double, kBins> satSum{};

    for (int y = 0; y < small.height(); ++y) {
        const QRgb *line = reinterpret_cast<const QRgb *>(small.constScanLine(y));
        for (int x = 0; x < small.width(); ++x) {
            QColor c(line[x]);
            qreal h = c.hslHueF();
            qreal s = c.hslSaturationF();
            qreal l = c.lightnessF();
            if (h < 0.0 || s < 0.11 || l < 0.14 || l > 0.86)
                continue;
            const double deg = h * 360.0;
            const int bin = qBound(0, int(deg / (360.0 / kBins)) % kBins, kBins - 1);
            const double lWeight = 1.0 - std::abs(l - 0.50) * 1.4;
            const double w = s * s * qMax(0.15, lWeight);
            weight[bin] += w;
            hueSum[bin] += deg * w;
            satSum[bin] += s * w;
        }
    }

    int bestBin = -1;
    double bestWeight = 0.0;
    for (int i = 0; i < kBins; ++i) {
        if (weight[i] > bestWeight) {
            bestWeight = weight[i];
            bestBin = i;
        }
    }

    QString result;
    if (bestBin < 0 || bestWeight < 1.2) {
        result = QStringLiteral("#8C929F");
    } else {
        const qreal avgHue = hueSum[bestBin] / bestWeight;
        const qreal avgSat = qBound(0.24, (satSum[bestBin] / bestWeight) * 0.92, 0.44);
        result = hslTone(avgHue, avgSat, 0.56).name();
    }

    s_memCache.insert(cacheKey, result);
    QSettings cs(cacheFile, QSettings::IniFormat);
    cs.setValue(QString::number(qHash(cacheKey), 16), result);
    return result;
}

QString Theme::configPath() {
    const QString dir = QDir::homePath() + QStringLiteral("/.config/velqi");
    QDir().mkpath(dir);
    return dir + QStringLiteral("/theme.conf");
}

QString Theme::wallpaperPath(const QString &filename) {
    const QString prefPath = Platform::instance().shareDir() + QStringLiteral("/wallpapers/") + filename;
    if (QFile::exists(prefPath))
        return prefPath;
    const QString sysPath = QStringLiteral("/usr/share/velqi/wallpapers/") + filename;
    if (QFile::exists(sysPath))
        return sysPath;
#ifdef VELQI_ASSET_FALLBACK
    const QString devPath = QStringLiteral(VELQI_ASSET_FALLBACK) + QStringLiteral("/wallpapers/") + filename;
    if (QFile::exists(devPath))
        return devPath;
#endif
    return sysPath;
}

QString Theme::defaultWallpaper(bool dark) {
    return wallpaperPath(dark ? QStringLiteral("velqi-obsidian-fold.jpg")
                              : QStringLiteral("velqi-alabaster-fold.jpg"));
}

Theme::Theme(QObject *parent) : QObject(parent) {
    reload();
    ensureWatch();
    auto triggerReload = [this]() {
        QTimer::singleShot(45, this, [this]() {
            reload();
            applyToApplication();
            ensureWatch();
            emit changed();
        });
    };
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, triggerReload);
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, triggerReload);
    connect(&Platform::instance(), &Platform::inputModeChanged, this, [this](InputMode) {
        m_cachedStyleSheet.clear();
        applyToApplication();
        emit changed();
    });
}

void Theme::ensureWatch() {
    const QString p = configPath();
    const QString dir = QFileInfo(p).absolutePath();
    if (!dir.isEmpty() && QDir(dir).exists() && !m_watcher.directories().contains(dir))
        m_watcher.addPath(dir);
    if (QFile::exists(p) && !m_watcher.files().contains(p))
        m_watcher.addPath(p);
}

void Theme::reload() {
    QSettings s(configPath(), QSettings::IniFormat);
    m_dark = s.value(QStringLiteral("dark"), true).toBool();
    m_dynamicColor = s.value(QStringLiteral("dynamic_color"), false).toBool();
    m_seedHex = s.value(QStringLiteral("seed"), QStringLiteral("#6D9B80")).toString();
    if (!QColor(m_seedHex).isValid())
        m_seedHex = QStringLiteral("#6D9B80");
    m_wallpaper = s.value(QStringLiteral("wallpaper"), QString()).toString();
    if (m_wallpaper.isEmpty() || !QFile::exists(m_wallpaper))
        m_wallpaper = defaultWallpaper(m_dark);
    m_fontScale = qBound(0.85, s.value(QStringLiteral("font_scale"), 1.0).toDouble(), 1.40);
    m_highContrast = s.value(QStringLiteral("high_contrast"), false).toBool();
    m_reducedMotion = s.value(QStringLiteral("reduced_motion"), false).toBool();
    m_iconSizePreset = qBound(0, s.value(QStringLiteral("icon_size"), 1).toInt(), 2);
    const QString fam = s.value(QStringLiteral("font_family"), QStringLiteral("Inter")).toString().trimmed();
    m_fontFamily = fam.isEmpty() ? QStringLiteral("Inter") : fam;
    m_fontCacheReady = false;
    rebuildPalette();
}

void Theme::rebuildPalette() {
    m_activeSeedHex = m_dynamicColor ? extractWallpaperSeed(m_wallpaper) : m_seedHex;
    const QColor seed(m_activeSeedHex);
    qreal h = seed.hslHueF();
    const bool achromatic = (h < 0.0 || seed.hslSaturationF() < 0.10);
    if (h < 0.0) h = 215.0 / 360.0;
    const qreal deg = h * 360.0;
    const qreal accentSat = achromatic ? 0.08 : qBound(0.24, seed.hslSaturationF(), 0.44);
    // Keep neutral surfaces genuinely neutral (charcoal / soft stone), NEVER navy blue!
    const qreal neutralSat = achromatic ? 0.046 : qMin(0.09, accentSat * 0.28);
    const qreal tertDeg = std::fmod(deg + 42.0, 360.0);

    if (m_dark) {
        // Refined neutral charcoal tonal hierarchy
        m_palette.surfaceContainerLowest  = hslTone(deg, neutralSat, m_highContrast ? 0.035 : 0.068);
        m_palette.surfaceDim              = hslTone(deg, neutralSat, m_highContrast ? 0.050 : 0.080);
        m_palette.surface                 = hslTone(deg, neutralSat, m_highContrast ? 0.062 : 0.092);
        m_palette.surfaceContainerLow     = hslTone(deg, neutralSat, m_highContrast ? 0.090 : 0.114);
        m_palette.surfaceContainer        = hslTone(deg, neutralSat, m_highContrast ? 0.115 : 0.136);
        m_palette.surfaceContainerHigh    = hslTone(deg, neutralSat, m_highContrast ? 0.155 : 0.168);
        m_palette.surfaceContainerHighest = hslTone(deg, neutralSat, m_highContrast ? 0.210 : 0.210);

        m_palette.onSurface        = m_highContrast ? QColor("#FFFFFF") : QColor("#ECEEF2");
        m_palette.onSurfaceVariant = m_highContrast ? QColor("#C6CCD6") : QColor("#B4BBC2");

        m_palette.primary            = hslTone(deg, accentSat, achromatic ? 0.72 : (m_highContrast ? 0.74 : 0.67));
        m_palette.onPrimary          = hslTone(deg, accentSat * 0.6, 0.09);
        m_palette.primaryContainer   = hslTone(deg, accentSat * 0.65, 0.23);
        m_palette.onPrimaryContainer = hslTone(deg, accentSat * 0.55, 0.92);

        m_palette.secondary            = hslTone(deg, accentSat * 0.35, 0.72);
        m_palette.onSecondary          = hslTone(deg, accentSat * 0.30, 0.14);
        m_palette.secondaryContainer   = hslTone(deg, accentSat * 0.35, 0.21);
        m_palette.onSecondaryContainer = QColor("#E4E7EC");

        m_palette.tertiary            = hslTone(tertDeg, achromatic ? 0.10 : accentSat * 0.85, 0.68);
        m_palette.onTertiary          = hslTone(tertDeg, 0.30, 0.12);
        m_palette.tertiaryContainer   = hslTone(tertDeg, achromatic ? 0.08 : accentSat * 0.55, 0.23);
        m_palette.onTertiaryContainer = QColor("#E8EAEF");

        m_palette.outline        = hslTone(deg, 0.04, m_highContrast ? 0.56 : 0.34);
        m_palette.outlineVariant = hslTone(deg, 0.04, m_highContrast ? 0.38 : 0.20);

        m_palette.error            = QColor("#E0857E");
        m_palette.onError          = QColor("#2B0B09");
        m_palette.errorContainer   = QColor("#542523");
        m_palette.onErrorContainer = QColor("#F5D3D0");
        m_palette.success          = QColor("#76B58C");
        m_palette.warning          = QColor("#CFA664");
    } else {
        // Refined soft warm-neutral light mode with crisp near-white content surfaces
        m_palette.surfaceContainerLowest  = QColor("#FFFFFF");
        m_palette.surface                 = hslTone(deg, neutralSat * 0.7, m_highContrast ? 0.990 : 0.972);
        m_palette.surfaceContainerLow     = hslTone(deg, neutralSat * 0.8, m_highContrast ? 0.955 : 0.948);
        m_palette.surfaceContainer        = hslTone(deg, neutralSat * 0.9, 0.922);
        m_palette.surfaceContainerHigh    = hslTone(deg, neutralSat * 1.0, 0.892);
        m_palette.surfaceContainerHighest = hslTone(deg, neutralSat * 1.1, 0.855);
        m_palette.surfaceDim              = hslTone(deg, neutralSat * 0.9, 0.875);

        m_palette.onSurface        = m_highContrast ? QColor("#000000") : QColor("#181A1F");
        m_palette.onSurfaceVariant = m_highContrast ? QColor("#2E333D") : QColor("#5D626E");

        m_palette.primary            = hslTone(deg, accentSat * 1.05, achromatic ? 0.32 : (m_highContrast ? 0.32 : 0.39));
        m_palette.onPrimary          = QColor("#FFFFFF");
        m_palette.primaryContainer   = hslTone(deg, accentSat * 0.78, 0.89);
        m_palette.onPrimaryContainer = hslTone(deg, accentSat * 0.85, 0.14);

        m_palette.secondary            = hslTone(deg, accentSat * 0.35, 0.38);
        m_palette.onSecondary          = QColor("#FFFFFF");
        m_palette.secondaryContainer   = hslTone(deg, accentSat * 0.36, 0.88);
        m_palette.onSecondaryContainer = QColor("#1D2026");

        m_palette.tertiary            = hslTone(tertDeg, achromatic ? 0.12 : accentSat * 0.85, 0.40);
        m_palette.onTertiary          = QColor("#FFFFFF");
        m_palette.tertiaryContainer   = hslTone(tertDeg, achromatic ? 0.10 : accentSat * 0.55, 0.89);
        m_palette.onTertiaryContainer = QColor("#1D2026");

        m_palette.outline        = hslTone(deg, 0.05, m_highContrast ? 0.35 : 0.56);
        m_palette.outlineVariant = hslTone(deg, 0.05, m_highContrast ? 0.62 : 0.84);

        m_palette.error            = QColor("#B44740");
        m_palette.onError          = QColor("#FFFFFF");
        m_palette.errorContainer   = QColor("#F5DFDD");
        m_palette.onErrorContainer = QColor("#4A1411");
        m_palette.success          = QColor("#2E734B");
        m_palette.warning          = QColor("#9C6B21");
    }
    m_cachedStyleSheet.clear();
}

void Theme::setDark(bool dark, bool persist) {
    const bool wasDefaultWp = (m_wallpaper == defaultWallpaper(m_dark));
    m_dark = dark;
    if (wasDefaultWp)
        m_wallpaper = defaultWallpaper(m_dark);
    rebuildPalette();
    if (persist) {
        QSettings s(configPath(), QSettings::IniFormat);
        s.setValue(QStringLiteral("dark"), m_dark);
        if (wasDefaultWp)
            s.setValue(QStringLiteral("wallpaper"), m_wallpaper);
        s.sync();
        ensureWatch();
    }
    applyToApplication();
    emit changed();
}

void Theme::setDynamicColor(bool enabled, bool persist) {
    m_dynamicColor = enabled;
    rebuildPalette();
    if (persist) {
        QSettings s(configPath(), QSettings::IniFormat);
        s.setValue(QStringLiteral("dynamic_color"), m_dynamicColor);
        s.sync();
        ensureWatch();
    }
    applyToApplication();
    emit changed();
}

void Theme::setSeed(const QString &hex, bool persist) {
    if (!QColor(hex).isValid()) return;
    m_dynamicColor = false;
    m_seedHex = hex;
    rebuildPalette();
    if (persist) {
        QSettings s(configPath(), QSettings::IniFormat);
        s.setValue(QStringLiteral("dynamic_color"), false);
        s.setValue(QStringLiteral("seed"), m_seedHex);
        s.sync();
        ensureWatch();
    }
    applyToApplication();
    emit changed();
}

void Theme::setWallpaper(const QString &path, bool persist) {
    m_wallpaper = path;
    if (m_dynamicColor)
        rebuildPalette();
    if (persist) {
        QSettings s(configPath(), QSettings::IniFormat);
        s.setValue(QStringLiteral("wallpaper"), m_wallpaper);
        s.sync();
        ensureWatch();
    }
    if (m_dynamicColor)
        applyToApplication();
    emit changed();
}

void Theme::setFontScale(qreal scale, bool persist) {
    m_fontScale = qBound(0.85, scale, 1.40);
    m_fontCacheReady = false;
    m_cachedStyleSheet.clear();
    if (persist) {
        QSettings s(configPath(), QSettings::IniFormat);
        s.setValue(QStringLiteral("font_scale"), m_fontScale);
        s.sync();
        ensureWatch();
    }
    applyToApplication();
    emit changed();
}

void Theme::setHighContrast(bool enabled, bool persist) {
    m_highContrast = enabled;
    rebuildPalette();
    if (persist) {
        QSettings s(configPath(), QSettings::IniFormat);
        s.setValue(QStringLiteral("high_contrast"), m_highContrast);
        s.sync();
        ensureWatch();
    }
    applyToApplication();
    emit changed();
}

void Theme::setReducedMotion(bool enabled, bool persist) {
    m_reducedMotion = enabled;
    if (persist) {
        QSettings s(configPath(), QSettings::IniFormat);
        s.setValue(QStringLiteral("reduced_motion"), m_reducedMotion);
        s.sync();
        ensureWatch();
    }
    emit changed();
}

void Theme::setIconSizePreset(int preset, bool persist) {
    m_iconSizePreset = qBound(0, preset, 2);
    if (persist) {
        QSettings s(configPath(), QSettings::IniFormat);
        s.setValue(QStringLiteral("icon_size"), m_iconSizePreset);
        s.sync();
        ensureWatch();
    }
    emit changed();
}

void Theme::setFontFamily(const QString &family, bool persist) {
    const QString f = family.trimmed();
    if (f.isEmpty()) return;
    m_fontFamily = f;
    m_fontCacheReady = false;
    m_cachedStyleSheet.clear();
    if (persist) {
        QSettings s(configPath(), QSettings::IniFormat);
        s.setValue(QStringLiteral("font_family"), m_fontFamily);
        s.sync();
        ensureWatch();
    }
    applyToApplication();
    emit changed();
}

QFont Theme::font(TypeRole role) const {
    if (!m_fontCacheReady) {
        const QString uiFamily = m_fontFamily;
        const QString dispFamily = (m_fontFamily == QLatin1String("Inter"))
            ? QStringLiteral("Inter Display") : m_fontFamily;
        auto sc = [&](int basePx) { return qMax(9, int(std::lround(basePx * m_fontScale))); };
        auto init = [&](TypeRole r, const QString &fam, int px, QFont::Weight w, qreal ls = 0.0, bool mono = false) {
            QFont f(fam);
            f.setPixelSize(sc(px));
            f.setWeight(w);
            if (ls != 0.0) f.setLetterSpacing(QFont::AbsoluteSpacing, ls);
            if (mono) f.setStyleHint(QFont::Monospace);
            m_fontCache[static_cast<int>(r)] = f;
        };
        init(TypeRole::DisplayLarge,   dispFamily, 68, QFont::Medium,   -1.6);
        init(TypeRole::DisplayMedium,  dispFamily, 38, QFont::DemiBold, -0.7);
        init(TypeRole::HeadlineLarge,  dispFamily, 21, QFont::DemiBold, -0.4);
        init(TypeRole::HeadlineMedium, dispFamily, 18, QFont::DemiBold, -0.2);
        init(TypeRole::TitleLarge,     uiFamily,   15, QFont::DemiBold);
        init(TypeRole::TitleMedium,    uiFamily,   14, QFont::Medium);
        init(TypeRole::BodyLarge,      uiFamily,   14, QFont::Normal);
        init(TypeRole::BodyMedium,     uiFamily,   13, QFont::Normal);
        init(TypeRole::LabelLarge,     uiFamily,   13, QFont::DemiBold);
        init(TypeRole::LabelMedium,    uiFamily,   11, QFont::Medium,    0.35);
        init(TypeRole::Mono,           QStringLiteral("JetBrains Mono"), 13, QFont::Normal, 0.0, true);
        m_fontCacheReady = true;
    }
    const int idx = static_cast<int>(role);
    if (idx >= 0 && idx < 11)
        return m_fontCache[idx];
    return m_fontCache[static_cast<int>(TypeRole::BodyMedium)];
}

QString Theme::buildStyleSheet() const {
    if (!m_cachedStyleSheet.isEmpty())
        return m_cachedStyleSheet;
    const auto &p = m_palette;
    m_cachedStyleSheet = QStringLiteral(R"(
        QWidget {
            color: %1;
            font-family: "%11", "Inter", "DejaVu Sans", sans-serif;
            selection-background-color: %2;
            selection-color: %3;
        }
        QScrollArea, QScrollArea > QWidget > QWidget, QStackedWidget {
            background: transparent;
            border: none;
        }
        QPushButton, QToolButton, QComboBox { outline: none; }
        QPushButton, QToolButton {
            border: 1px solid transparent;
            border-radius: 7px;
            background-color: %4;
            padding: 4px 8px;
        }
        QPushButton:hover, QToolButton:hover, QComboBox:hover { background-color: %6; }
        QPushButton:checked, QToolButton:checked { background-color: %2; color: %3; }
        QPushButton:focus, QToolButton:focus { border-color: %8; }
        QLineEdit, QPlainTextEdit, QTextEdit, QSpinBox, QComboBox {
            background-color: %4;
            color: %1;
            border: 1px solid %8;
            border-radius: 8px;
            padding: 5px 9px;
        }
        QLineEdit:focus, QPlainTextEdit:focus, QTextEdit:focus, QSpinBox:focus, QComboBox:focus {
            border: 1px solid %5;
        }
        QPushButton:disabled, QToolButton:disabled, QTextEdit:disabled, QPlainTextEdit:disabled, QLineEdit:disabled, QComboBox:disabled, QSpinBox:disabled {
            color: %10;
            background-color: %9;
        }
        QComboBox::down-arrow { image: none; width: 0px; }
        QComboBox::drop-down {
            border: none;
            width: 24px;
        }
        QComboBox QAbstractItemView {
            background-color: %7;
            color: %1;
            border: 1px solid %8;
            border-radius: 9px;
            padding: 4px;
            outline: none;
            selection-background-color: %2;
            selection-color: %3;
        }
        QCheckBox, QRadioButton {
            spacing: 8px;
            color: %1;
        }
        QProgressBar {
            background-color: %4;
            border: none;
            border-radius: 3px;
            height: 6px;
            text-align: center;
        }
        QProgressBar::chunk {
            background-color: %5;
            border-radius: 3px;
        }
        QTabWidget::pane {
            border: 1px solid %8;
            border-radius: 10px;
            background: %9;
        }
        QTabBar::tab {
            background: transparent;
            color: %10;
            padding: 7px 14px;
            border-bottom: 2px solid transparent;
            font-weight: 500;
        }
        QTabBar::tab:selected {
            color: %1;
            border-bottom: 2px solid %5;
        }
        QListWidget, QTreeWidget, QTableWidget {
            background: transparent;
            border: none;
            outline: none;
            color: %1;
        }
        QListWidget::item, QTreeWidget::item {
            border-radius: 8px;
            padding: 6px 10px;
        }
        QListWidget::item:hover, QTreeWidget::item:hover {
            background-color: %4;
        }
        QListWidget::item:selected, QTreeWidget::item:selected {
            background-color: %2;
            color: %3;
        }
        QTableWidget {
            gridline-color: transparent;
            alternate-background-color: %9;
        }
        QTableWidget::item {
            padding: 5px 10px;
        }
        QTableWidget::item:selected {
            background-color: %2;
            color: %3;
        }
        QHeaderView, QHeaderView::section, QTableCornerButton::section, QComboBoxPrivateContainer {
            background-color: %7;
            color: %10;
            border: none;
            border-bottom: 1px solid %8;
            padding: 6px 10px;
            font-weight: 500;
            font-size: 12px;
        }
        QScrollBar:vertical {
            background: transparent;
            width: 7px;
            margin: 3px 1px;
        }
        QScrollBar::handle:vertical {
            background: %8;
            min-height: 28px;
            border-radius: 3px;
        }
        QScrollBar::handle:vertical:hover {
            background: %10;
        }
        QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical,
        QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical {
            background: transparent;
            height: 0px;
        }
        QScrollBar:horizontal {
            background: transparent;
            height: 7px;
            margin: 1px 3px;
        }
        QScrollBar::handle:horizontal {
            background: %8;
            min-width: 28px;
            border-radius: 3px;
        }
        QScrollBar::add-line:horizontal, QScrollBar::sub-line:horizontal,
        QScrollBar::add-page:horizontal, QScrollBar::sub-page:horizontal {
            background: transparent;
            width: 0px;
        }
        QMenu {
            background-color: %7;
            color: %1;
            border: 1px solid %8;
            border-radius: 10px;
            padding: 4px;
        }
        QMenu::item {
            padding: 6px 14px;
            border-radius: 6px;
        }
        QMenu::item:selected {
            background-color: %2;
            color: %3;
        }
        QMenu::separator {
            height: 1px;
            background: %8;
            margin: 4px 8px;
        }
        QToolTip {
            background-color: %7;
            color: %1;
            border: 1px solid %8;
            border-radius: 6px;
            padding: 4px 8px;
            font-size: 12px;
        }
        QDialog, QMessageBox {
            background-color: %7;
            color: %1;
        }
    )")
        .arg(p.onSurface.name())                 // %1
        .arg(p.secondaryContainer.name())        // %2
        .arg(p.onSecondaryContainer.name())      // %3
        .arg(p.surfaceContainerHigh.name())      // %4
        .arg(p.primary.name())                   // %5
        .arg(p.surfaceContainerHighest.name())   // %6
        .arg(p.surfaceContainer.name())          // %7
        .arg(p.outlineVariant.name())            // %8
        .arg(p.surfaceContainerLow.name())       // %9
        .arg(p.onSurfaceVariant.name())          // %10
        .arg(m_fontFamily);                      // %11
    if (Platform::instance().isTouchMode()) {
        m_cachedStyleSheet += QStringLiteral(R"(
            QLineEdit, QComboBox, QSpinBox {
                min-height: 36px;
                padding: 8px 12px;
                border-radius: 10px;
            }
            QComboBox QAbstractItemView::item {
                min-height: 38px;
                padding: 8px 12px;
            }
            QMenu {
                padding: 6px;
                border-radius: 12px;
            }
            QMenu::item {
                padding: 11px 18px;
                border-radius: 8px;
            }
            QListWidget::item, QTreeWidget::item {
                padding: 10px 12px;
                border-radius: 10px;
            }
            QTableWidget::item {
                padding: 10px 12px;
            }
            QTabBar::tab {
                padding: 11px 18px;
            }
            QScrollBar:vertical { width: 12px; margin: 4px 2px; }
            QScrollBar::handle:vertical { min-height: 44px; border-radius: 5px; }
            QScrollBar:horizontal { height: 12px; margin: 2px 4px; }
            QScrollBar::handle:horizontal { min-width: 44px; border-radius: 5px; }
        )");
    }
    return m_cachedStyleSheet;
}

void Theme::applyToApplication() {
    if (!qApp) return;
    if(!qApp->property("velqiControls").toBool()){
        qApp->setProperty("velqiControls",true);
        qApp->setStyle(new DesktopStyle);
        qApp->installEventFilter(new ControlEvents(qApp));
    }
    const QString ss = buildStyleSheet();
    if (m_lastAppliedStyleSheet == ss)
        return;
    m_lastAppliedStyleSheet = ss;
    qApp->setFont(font(TypeRole::BodyMedium));
    QPalette qt = qApp->palette();
    const auto &colors = palette();
    qt.setColor(QPalette::Window, colors.surface);
    qt.setColor(QPalette::Base, colors.surfaceContainer);
    qt.setColor(QPalette::AlternateBase, colors.surfaceContainerLow);
    qt.setColor(QPalette::Button, colors.surfaceContainerHigh);
    for (auto role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText}) {
        qt.setColor(role, colors.onSurface);
        qt.setColor(QPalette::Disabled, role, colors.onSurfaceVariant);
    }
    qt.setColor(QPalette::Highlight, colors.secondaryContainer);
    qt.setColor(QPalette::HighlightedText, colors.onSecondaryContainer);
    qApp->setPalette(qt);
    qApp->setStyleSheet(ss);
}

} // namespace Velqi
