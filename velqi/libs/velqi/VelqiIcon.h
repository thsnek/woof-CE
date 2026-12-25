#pragma once

#include <QColor>
#include <QIcon>
#include <QPixmap>
#include <QString>

namespace Velqi {

class Icon {
public:
    static QString iconPath(const QString &name);
    // Monochrome Material Symbols Rounded vector icons for toolbars & system controls
    static QPixmap pixmap(const QString &name, int size, const QColor &color);
    static QIcon load(const QString &name, int size, const QColor &color);
    // Full-color flat-silhouette Velqi application icons (distinct from monochrome UI symbols)
    static QPixmap appPixmap(const QString &appKey, int size);
    static QIcon appIcon(const QString &appKey, int size);
    static void clearCache();
};

} // namespace Velqi
