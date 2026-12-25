#pragma once

#include <QColor>
#include <QFileSystemWatcher>
#include <QFont>
#include <QList>
#include <QObject>
#include <QString>

namespace Velqi {

enum class TypeRole {
    DisplayLarge,
    DisplayMedium,
    HeadlineLarge,
    HeadlineMedium,
    TitleLarge,
    TitleMedium,
    BodyLarge,
    BodyMedium,
    LabelLarge,
    LabelMedium,
    Mono
};

struct AccentPreset {
    QString id;
    QString name;
    QString hex;
};

struct Palette {
    // Neutral tonal surface ladder (charcoal in dark mode, clean neutral alabaster in light mode)
    QColor surfaceContainerLowest;
    QColor surfaceDim;
    QColor surface;
    QColor surfaceContainerLow;
    QColor surfaceContainer;
    QColor surfaceContainerHigh;
    QColor surfaceContainerHighest;

    // Typography & Iconography
    QColor onSurface;
    QColor onSurfaceVariant;

    // Restrained Material You semantic accents
    QColor primary;
    QColor onPrimary;
    QColor primaryContainer;
    QColor onPrimaryContainer;

    QColor secondary;
    QColor onSecondary;
    QColor secondaryContainer;
    QColor onSecondaryContainer;

    QColor tertiary;
    QColor onTertiary;
    QColor tertiaryContainer;
    QColor onTertiaryContainer;

    // Hairlines & Status
    QColor outline;
    QColor outlineVariant;
    QColor error;
    QColor onError;
    QColor errorContainer;
    QColor onErrorContainer;
    QColor success;
    QColor warning;
};

class Theme : public QObject {
    Q_OBJECT
public:
    static Theme &instance();
    static QList<AccentPreset> curatedAccents();
    static QString extractWallpaperSeed(const QString &wallpaperPath);

    bool isDark() const { return m_dark; }
    bool isDynamicColor() const { return m_dynamicColor; }
    QString seedHex() const { return m_seedHex; }
    QString activeSeedHex() const { return m_activeSeedHex; }
    QString wallpaper() const { return m_wallpaper; }
    qreal fontScale() const { return m_fontScale; }
    bool highContrast() const { return m_highContrast; }
    bool reducedMotion() const { return m_reducedMotion; }
    int iconSizePreset() const { return m_iconSizePreset; } // 0=Compact, 1=Standard, 2=Large
    QString fontFamily() const { return m_fontFamily; }
    const Palette &palette() const { return m_palette; }

    QFont font(TypeRole role) const;

    void setDark(bool dark, bool persist = true);
    void setDynamicColor(bool enabled, bool persist = true);
    void setSeed(const QString &hex, bool persist = true);
    void setWallpaper(const QString &path, bool persist = true);
    void setFontScale(qreal scale, bool persist = true);
    void setHighContrast(bool enabled, bool persist = true);
    void setReducedMotion(bool enabled, bool persist = true);
    void setIconSizePreset(int preset, bool persist = true);
    void setFontFamily(const QString &family, bool persist = true);
    void reload();
    void applyToApplication();

    QString buildStyleSheet() const;
    static QString configPath();
    static QString defaultWallpaper(bool dark);
    static QString wallpaperPath(const QString &filename);
    static QColor blend(const QColor &a, const QColor &b, qreal t);

signals:
    void changed();

private:
    explicit Theme(QObject *parent = nullptr);
    void rebuildPalette();
    void ensureWatch();

    bool m_dark = true;
    bool m_dynamicColor = false;
    QString m_seedHex = QStringLiteral("#6D9B80");
    QString m_activeSeedHex = QStringLiteral("#6D9B80");
    QString m_wallpaper;
    qreal m_fontScale = 1.0;
    bool m_highContrast = false;
    bool m_reducedMotion = false;
    int m_iconSizePreset = 1;
    QString m_fontFamily = QStringLiteral("Inter");
    Palette m_palette;
    mutable QString m_cachedStyleSheet;
    mutable QString m_lastAppliedStyleSheet;
    mutable QFont m_fontCache[11];
    mutable bool m_fontCacheReady = false;
    QFileSystemWatcher m_watcher;
};

} // namespace Velqi
