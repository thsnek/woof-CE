#pragma once

#include "VelqiWidgets.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QPoint>
#include <QRect>
#include <QVBoxLayout>
#include <QWidget>

namespace Velqi {

class Window : public QWidget {
    Q_OBJECT
public:
    explicit Window(const QString &title, const QString &appIconKey,
                    const QSize &defaultSize = QSize(920, 600),
                    QWidget *parent = nullptr);

    QWidget *contentWidget() const { return m_content; }
    QHBoxLayout *headerExtraLayout() const { return m_headerExtra; }
    void setHeaderTitle(const QString &title);
    void setHeaderVisibleTitle(bool visible);
    void setHeaderTone(bool lowSurface);
    void setHeaderDivider(bool show);
    void toggleMaximize();
    void snapLeft();
    void snapRight();
    void restoreNormal();
    bool isContentActive() const { return isVisible() && !isMinimized(); }
    bool isCompactLayout() const { return width() < 740; }

protected:
    virtual void onVisibilityChanged(bool active) { Q_UNUSED(active); }
    virtual void onResponsiveChanged(bool compact) { Q_UNUSED(compact); }
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void changeEvent(QEvent *event) override;
    void showEvent(QShowEvent *event) override;
    void hideEvent(QHideEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;

private:
    enum Edge { None = 0, Left = 1, Right = 2, Top = 4, Bottom = 8 };
    enum SnapState { Unsnapped, SnappedLeft, SnappedRight, Maximized };
    int detectEdge(const QPoint &pos) const;
    QRect workAreaRect() const;
    void applySnap(SnapState state);
    void updateRoundedMask();
    void applyTheme();
    void applyInputMode();
    void clampToWorkArea();

    bool m_lastCompact = false;

    QWidget *m_header = nullptr;
    QWidget *m_divider = nullptr;
    QLabel *m_iconLabel = nullptr;
    QLabel *m_titleLabel = nullptr;
    QHBoxLayout *m_headerExtra = nullptr;
    IconButton *m_minBtn = nullptr;
    IconButton *m_maxBtn = nullptr;
    IconButton *m_closeBtn = nullptr;
    QWidget *m_content = nullptr;
    QString m_appIconKey;
    bool m_lowHeader = true;
    bool m_showDivider = true;

    SnapState m_snap = Unsnapped;
    QRect m_normalGeom;
    bool m_dragging = false;
    int m_resizeEdges = None;
    QPoint m_dragStartGlobal;
    QRect m_dragStartGeom;
    QSize m_lastMaskSize;
    class QTimer *m_maskTimer = nullptr;
};

} // namespace Velqi
