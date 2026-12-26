#include "VelqiIcon.h"
#include <QStandardPaths>
#include <QRegularExpression>
#include <QDir>
#include "VelqiPerformance.h"
#include "VelqiPlatform.h"
#include "VelqiTheme.h"

#include <QCache>
#include <QFile>
#include <QHash>
#include <QPainter>
#include <QPixmapCache>
#include <QSvgRenderer>

namespace Velqi {

namespace {

// Cache resolved icon paths and raw SVG bytes to avoid repeated stat()/open()/read() on every paint
QHash<QString, QString> &pathCache() {
    static QHash<QString, QString> c;
    return c;
}

QCache<QString, QByteArray> &svgByteCache() {
    static QCache<QString, QByteArray> c(128);
    return c;
}

QByteArray loadSvgBytes(const QString &path) {
    if (const QByteArray *cached = svgByteCache().object(path))
        return *cached;

    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    QByteArray data = f.readAll();
    if (!data.isEmpty())
        svgByteCache().insert(path, new QByteArray(data), 1);
    return data;
}

} // namespace

void Icon::clearCache() {
    pathCache().clear();
    svgByteCache().clear();
    QPixmapCache::clear();
}

QString Icon::iconPath(const QString &name) {
    auto &pc = pathCache();
    auto it = pc.constFind(name);
    if (it != pc.constEnd())
        return it.value();

    const QString file = name.endsWith(QStringLiteral(".svg")) ? name : (name + QStringLiteral(".svg"));
    QString resolved = Platform::instance().shareDir() + QStringLiteral("/icons/") + file;
    if (!QFile::exists(resolved))
        resolved = QStringLiteral("/usr/share/velqi/icons/") + file;
    if (!QFile::exists(resolved)) {
#ifdef VELQI_ASSET_FALLBACK
        const QString dev = QStringLiteral(VELQI_ASSET_FALLBACK) + QStringLiteral("/icons/") + file;
        if (QFile::exists(dev))
            resolved = dev;
#endif
    }
    pc.insert(name, resolved);
    return resolved;
}

QPixmap Icon::pixmap(const QString &name, int size, const QColor &color) {
    const QString cacheKey = QStringLiteral("vi:%1:%2:%3").arg(name).arg(size).arg(color.rgba(), 8, 16, QLatin1Char('0'));
    QPixmap pm;
    if (QPixmapCache::find(cacheKey, &pm))
        return pm;

    pm = QPixmap(size, size);
    pm.fill(Qt::transparent);

    const QString path = iconPath(name);
    QByteArray svg = loadSvgBytes(path);
    if (svg.isEmpty())
        return pm;

    svg.replace("currentColor", color.name().toUtf8());

    QSvgRenderer renderer(svg);
    if (!renderer.isValid())
        return pm;

    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, Performance::instance().settings().smoothScaling);
    renderer.render(&p, QRectF(0, 0, size, size));
    p.end();

    QPixmapCache::insert(cacheKey, pm);
    return pm;
}

QIcon Icon::load(const QString &name, int size, const QColor &color) {
    return QIcon(pixmap(name, size, color));
}

QPixmap Icon::appPixmap(const QString &appKey, int size) {
    QString key = appKey.trimmed().toLower();
    if (key.startsWith(QStringLiteral("velqi-")))
        key = key.mid(6);
    if (key.startsWith(QStringLiteral("app-")))
        key = key.mid(4);
    if (key.endsWith(QStringLiteral(".desktop")))
        key.chop(8);
    if (key == QStringLiteral("logo"))
        key = QStringLiteral("velqi");

    const bool dark = Theme::instance().isDark();
    const QString cacheKey = QStringLiteral("va:%1:%2:%3").arg(appKey).arg(size).arg(dark ? 1 : 0);
    QPixmap pm;
    if (QPixmapCache::find(cacheKey, &pm))
        return pm;

    // XDG names and absolute paths are case-sensitive.
    auto render = [&](const QString &path) {
        QPixmap result = QIcon(path).pixmap(size, size);
        if (!result.isNull()) QPixmapCache::insert(cacheKey, result);
        return result;
    };
    if (QDir::isAbsolutePath(appKey) && QFileInfo(appKey).isFile()) {
        pm = render(appKey);
        if (!pm.isNull()) return pm;
    }
    const QString appFile = iconPath(QStringLiteral("app-") + key);
    QByteArray svg = loadSvgBytes(appFile);
    if (!svg.isEmpty()) {
        // Adapt primary blade of the Velqi brand emblem to light vs dark surfaces
        if (key == QStringLiteral("velqi") && !dark)
            svg.replace("#E6E8EC", "#23262D");
        QSvgRenderer r(svg);
        if (r.isValid()) {
            pm = QPixmap(size, size);
            pm.fill(Qt::transparent);
            QPainter pt(&pm);
            pt.setRenderHint(QPainter::Antialiasing, true);
            pt.setRenderHint(QPainter::SmoothPixmapTransform, Performance::instance().settings().smoothScaling);
            r.render(&pt, QRectF(0, 0, size, size));
            pt.end();
            QPixmapCache::insert(cacheKey, pm);
            return pm;
        }
    }

    QStringList names{appKey};
    if (key.contains("firefox")) names << "firefox-esr" << "firefox";
    const auto roots = QStandardPaths::standardLocations(QStandardPaths::GenericDataLocation);
    for (QString name : names) {
        if (name.contains('/')) continue;
        name.remove(QRegularExpression("[.](png|svg|xpm)$"));
        for (const QString &root : roots) {
            for (const QString &folder : {"scalable", "64x64", "48x48", "128x128", "32x32", "256x256", "24x24", "16x16", "pixmaps"}) {
                QString base = folder == "pixmaps" ? root + "/pixmaps/" : root + "/icons/hicolor/" + folder + "/apps/";
                for (const auto &ext : {".svg", ".png", ".xpm"}) {
                    const QString path = base + name + ext;
                    if (!QFileInfo(path).isFile()) continue;
                    pm = render(path);
                    if (!pm.isNull()) return pm;
                }
            }
        }
        pm = QIcon::fromTheme(name).pixmap(size, size);
        if (!pm.isNull()) { QPixmapCache::insert(cacheKey, pm); return pm; }
    }
    if (iconPath(key).isEmpty() || !QFile::exists(iconPath(key))) key = QStringLiteral("apps");

    const auto &pal = Theme::instance().palette();
    pm = QPixmap(size, size);
    pm.fill(Qt::transparent);
    QPainter pt(&pm);
    pt.setRenderHint(QPainter::Antialiasing, true);
    pt.setPen(Qt::NoPen);
    pt.setBrush(pal.surfaceContainerHighest);
    pt.drawRoundedRect(QRectF(1, 1, size - 2, size - 2), size * 0.24, size * 0.24);
    const int g = int(size * 0.56);
    pt.drawPixmap((size - g) / 2, (size - g) / 2, pixmap(key, g, pal.onSurface));
    pt.end();
    QPixmapCache::insert(cacheKey, pm);
    return pm;
}

QIcon Icon::appIcon(const QString &appKey, int size) {
    return QIcon(appPixmap(appKey, size));
}

} // namespace Velqi
