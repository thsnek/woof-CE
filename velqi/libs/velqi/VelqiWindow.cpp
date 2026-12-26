#include "VelqiMotion.h"
#include "VelqiWindow.h"
#include "VelqiIcon.h"
#include "VelqiPerformance.h"
#include "VelqiPlatform.h"
#include "VelqiTheme.h"

#include <QApplication>
#include <QBitmap>
#include <QDir>
#include <QEvent>
#include <QKeyEvent>
#include <QInputMethod>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QScreen>
#include <QScrollArea>
#include <QSettings>
#include <QTimer>

namespace Velqi {

static constexpr int kCornerRadius = 10;

// Application commands belong below the drag region. Keep natural control
// sizes, reflowing whole controls when the available width changes.
class CommandStrip final : public QHBoxLayout {
public:
    bool hasHeightForWidth() const override { return true; }
    int heightForWidth(int w) const override { return arrange(QRect(0,0,w,0),false); }
    QSize minimumSize() const override { return QSize(0,0); }
    QSize sizeHint() const override { return QSize(0,heightForWidth(parentWidget()?parentWidget()->width():600)); }
    void setGeometry(const QRect &r) override { QLayout::setGeometry(r); arrange(r,true); }
private:
    int arrange(QRect r,bool place) const {
        int x=10,y=4,h=0;
        const int right=qMax(1,r.width()-10);
        for(int i=0;i<count();++i) {
            auto *item=itemAt(i);
            if(item->isEmpty()) continue;
            QSize s=item->sizeHint().expandedTo(item->minimumSize());
            s.setWidth(qMin(qMax(1,right-10),s.width()));
            if(x>10 && x+s.width()>right){x=10;y+=h+6;h=0;}
            h=qMax(h,s.height());
            if(place) item->setGeometry(QRect(r.topLeft()+QPoint(x,y),s));
            x+=s.width()+8;
        }
        return h ? y+h+6 : 0;
    }
};

Window::Window(const QString &title, const QString &appIconKey,
               const QSize &defaultSize, QWidget *parent)
    : QWidget(parent, Qt::Window | Qt::FramelessWindowHint), m_appIconKey(appIconKey) {
    setAttribute(Qt::WA_StyledBackground, false);
    setMouseTracking(true);
    setWindowTitle(title);
    setWindowIcon(Icon::appIcon(appIconKey, 32));
    setMinimumSize(qMin(320,workAreaRect().width()),qMin(260,workAreaRect().height()));
    if (Platform::instance().isStandaloneApk()) {
        // Report the caret, never its text. Only a vertical change needs a pan.
        auto *timer=new QTimer(this);
        timer->setSingleShot(true);
        timer->setInterval(50);
        connect(qApp,&QApplication::focusChanged,this,[timer](){timer->start();});
        connect(QGuiApplication::inputMethod(),&QInputMethod::cursorRectangleChanged,this,[timer](){timer->start();});
        connect(timer,&QTimer::timeout,this,[this,last=-1]() mutable {
            auto *w=QApplication::focusWidget();
            if(!w || w->window()!=this || !w->testAttribute(Qt::WA_InputMethodEnabled)) {last=-1; return;}
            const QRect cursor=w->inputMethodQuery(Qt::ImCursorRectangle).toRect();
            const int y=w->mapToGlobal(cursor.isValid()?cursor.center():w->rect().center()).y();
            const int h=QGuiApplication::primaryScreen()->geometry().height();
            if(y!=last && h>0) Platform::instance().sendHostCommand("caret",QString::number(double(y)/h));
            last=y;
        });
    }

    // Clamp initial size cleanly to available display work area (supports phone portrait, 800x600 & desktop)
    const QRect wa = workAreaRect();
    if (Platform::instance().isAndroid() && wa.width() < 760) {
        m_snap = Maximized;
        m_normalGeom = QRect(wa.left() + 8, wa.top() + 8, qMax(320, wa.width() - 16), qMax(260, wa.height() - 16));
        setGeometry(wa);
    } else {
        const int initW = qMin(defaultSize.width(), qMax(320, wa.width() - 24));
        const int initH = qMin(defaultSize.height(), qMax(260, wa.height() - 24));
        resize(initW, initH);
        move(wa.left() + (wa.width() - initW) / 2, wa.top() + (wa.height() - initH) / 2);
    }

    m_maskTimer = new QTimer(this);
    m_maskTimer->setSingleShot(true);
    connect(m_maskTimer, &QTimer::timeout, this, &Window::updateRoundedMask);

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(1, 1, 1, 1);
    root->setSpacing(0);

    m_header = new QWidget(this);
    m_header->setObjectName(QStringLiteral("velqiHeader"));
    m_header->setFixedHeight(Platform::instance().windowHeaderHeight());
    m_header->setMouseTracking(true);

    auto *hlay = new QHBoxLayout(m_header);
    hlay->setContentsMargins(12, 0, 8, 0);
    hlay->setSpacing(8);

    m_iconLabel = new QLabel(m_header);
    m_iconLabel->setFixedSize(24, 24);
    m_titleLabel = new QLabel(title, m_header);
    m_titleLabel->setFont(Theme::instance().font(TypeRole::TitleMedium));

    m_headerExtra = Platform::instance().isAndroid() ? new CommandStrip() : new QHBoxLayout();
    m_headerExtra->setContentsMargins(0, 0, 0, 0);
    m_headerExtra->setSpacing(6);

    const int btnSz = Platform::instance().windowButtonSize();
    const int icnSz = Platform::instance().isTouchMode() ? 18 : 15;
    m_minBtn = new IconButton(QStringLiteral("minimize"), btnSz, icnSz, IconButton::Standard, m_header);
    m_minBtn->setToolTip(QStringLiteral("Minimize"));
    m_maxBtn = new IconButton(QStringLiteral("maximize"), btnSz, icnSz - 1, IconButton::Standard, m_header);
    m_maxBtn->setToolTip(QStringLiteral("Maximize"));
    m_closeBtn = new IconButton(QStringLiteral("close"), btnSz, icnSz, IconButton::DangerHover, m_header);
    m_closeBtn->setToolTip(QStringLiteral("Close"));

    connect(m_minBtn, &QAbstractButton::clicked, this, &QWidget::showMinimized);
    connect(m_maxBtn, &QAbstractButton::clicked, this, &Window::toggleMaximize);
    connect(m_closeBtn, &QAbstractButton::clicked, this, &QWidget::close);

    hlay->addWidget(m_iconLabel);
    hlay->addWidget(m_titleLabel);
    hlay->addSpacing(4);
    m_titleLabel->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
    if(Platform::instance().isAndroid()) hlay->setStretch(1,1);
    else hlay->addLayout(m_headerExtra, 1);
    hlay->addWidget(m_minBtn);
    hlay->addWidget(m_maxBtn);
    hlay->addWidget(m_closeBtn);

    m_divider = new QWidget(this);
    m_divider->setFixedHeight(1);

    m_content = new QWidget(this);
    m_content->setObjectName(QStringLiteral("velqiContent"));
    m_content->setMouseTracking(true);

    root->addWidget(m_header);
    if(Platform::instance().isAndroid()) {
        auto *strip=new QWidget(this);
        strip->setLayout(m_headerExtra);
        strip->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Fixed);
        root->addWidget(strip);
    }
    root->addWidget(m_divider);
    if (Platform::instance().isAndroid()) {
        // Allow the content's layout minimum to exceed the rotated viewport.
        auto *viewport = new QScrollArea(this);
        viewport->setWidgetResizable(true);
        viewport->setFrameShape(QFrame::NoFrame);
        Platform::installTouchScroll(viewport);
        viewport->setWidget(m_content);
        root->addWidget(viewport, 1);
    } else root->addWidget(m_content, 1);

    connect(&Theme::instance(), &Theme::changed, this, &Window::applyTheme);
    connect(&Platform::instance(), &Platform::inputModeChanged, this, [this](InputMode) { applyInputMode(); });
    if (QScreen *scr = QApplication::primaryScreen()) {
        connect(scr, &QScreen::geometryChanged, this, [this](const QRect &) { clampToWorkArea(); });
    }
    Theme::instance().applyToApplication();
    applyTheme();
    applyInputMode();
    updateRoundedMask();
    m_lastCompact = isCompactLayout();
}

void Window::applyInputMode() {
    const auto &plat = Platform::instance();
    m_header->setFixedHeight(plat.windowHeaderHeight());
    const int btnSz = plat.windowButtonSize();
    const int icnSz = plat.isTouchMode() ? 18 : 15;
    m_minBtn->setButtonSize(btnSz, icnSz);
    m_maxBtn->setButtonSize(btnSz, icnSz - 1);
    m_closeBtn->setButtonSize(btnSz, icnSz);
    if (m_snap == Maximized)
        setGeometry(workAreaRect());
    update();
}

void Window::clampToWorkArea() {
    const QRect wa = workAreaRect();
    if (m_snap == Maximized || (Platform::instance().isAndroid() && wa.width() < 760)) {
        m_snap = Maximized;
        setGeometry(wa);
        updateRoundedMask();
        return;
    }
    QRect g = geometry();
    if (g.width() > wa.width()) g.setWidth(wa.width());
    if (g.height() > wa.height()) g.setHeight(wa.height());
    if (g.right() > wa.right()) g.moveRight(wa.right());
    if (g.bottom() > wa.bottom()) g.moveBottom(wa.bottom());
    if (g.left() < wa.left()) g.moveLeft(wa.left());
    if (g.top() < wa.top()) g.moveTop(wa.top());
    if (g != geometry()) setGeometry(g);
}

QRect Window::workAreaRect() const {
    QScreen *scr = screen() ? screen() : QApplication::primaryScreen();
    if (!scr) return QRect(0, 0, 1024, 716);
    QRect avail = scr->availableGeometry();
    const int sh = Platform::instance().shelfHeight() + 4;
    if (avail.height() == scr->geometry().height()) {
        QSettings ds(QDir::homePath() + QStringLiteral("/.config/velqi/desktop.conf"), QSettings::IniFormat);
        const bool topShelf = (ds.value(QStringLiteral("shelf_position"), QStringLiteral("bottom")).toString() == QLatin1String("top"));
        if (topShelf) avail.adjust(0, sh, 0, 0);
        else avail.adjust(0, 0, 0, -sh);
    }
    return avail;
}

void Window::setHeaderTitle(const QString &title) {
    setWindowTitle(title);
    m_titleLabel->setText(title);
}

void Window::setHeaderVisibleTitle(bool visible) { m_titleLabel->setVisible(visible); }
void Window::setHeaderTone(bool lowSurface) { m_lowHeader = lowSurface; applyTheme(); }
void Window::setHeaderDivider(bool show) { m_showDivider = show; m_divider->setVisible(show); }

void Window::applyTheme() {
    const auto &p = Theme::instance().palette();
    m_iconLabel->setPixmap(Icon::appPixmap(m_appIconKey, 24));
    m_titleLabel->setFont(Theme::instance().font(TypeRole::TitleMedium));
    m_titleLabel->setStyleSheet(QStringLiteral("color: %1; background: transparent;").arg(p.onSurface.name()));
    const QColor hdrBg = m_lowHeader ? p.surfaceContainer : p.surfaceContainerLow;
    m_header->setStyleSheet(QStringLiteral("QWidget#velqiHeader { background: %1; }").arg(hdrBg.name()));
    m_divider->setVisible(m_showDivider);
    m_divider->setStyleSheet(QStringLiteral("background: %1;").arg(p.outlineVariant.name()));
    m_content->setStyleSheet(QStringLiteral("QWidget#velqiContent { background: %1; }").arg(p.surface.name()));
    update();
}

void Window::applySnap(SnapState state) {
    if (state == Unsnapped) {
        if (m_snap != Unsnapped) {
            m_snap = Unsnapped;
            if (m_normalGeom.isValid())
                setGeometry(m_normalGeom);
        }
    } else {
        if (m_snap == Unsnapped)
            m_normalGeom = geometry();
        m_snap = state;
        const QRect wa = workAreaRect();
        if (state == Maximized) {
            setGeometry(wa);
        } else if (state == SnappedLeft) {
            setGeometry(QRect(wa.left(), wa.top(), wa.width() / 2, wa.height()));
        } else if (state == SnappedRight) {
            setGeometry(QRect(wa.left() + wa.width() / 2, wa.top(), wa.width() - wa.width() / 2, wa.height()));
        }
    }
    m_lastMaskSize = QSize();
    updateRoundedMask();
    update();
}

void Window::toggleMaximize() {
    applySnap(m_snap == Maximized ? Unsnapped : Maximized);
}

void Window::snapLeft() { applySnap(SnappedLeft); }
void Window::snapRight() { applySnap(SnappedRight); }
void Window::restoreNormal() { applySnap(Unsnapped); }

void Window::updateRoundedMask() {
    if (m_snap != Unsnapped) {
        clearMask();
        m_lastMaskSize = QSize();
        return;
    }
    if (size() == m_lastMaskSize || size().isEmpty())
        return;
    m_lastMaskSize = size();
    QBitmap mask(size());
    mask.fill(Qt::color0);
    QPainter mp(&mask);
    mp.setBrush(Qt::color1);
    mp.setPen(Qt::NoPen);
    mp.drawRoundedRect(rect(), kCornerRadius, kCornerRadius);
    setMask(mask);
}

void Window::resizeEvent(QResizeEvent *event) {
    QWidget::resizeEvent(event);
    m_maxBtn->setToolTip(m_snap==Maximized ? "Restore" : "Maximize");
    m_maxBtn->setIconName(m_snap==Maximized ? "restore" : "maximize");
    const bool compact = isCompactLayout();
    if (compact != m_lastCompact) {
        m_lastCompact = compact;
        onResponsiveChanged(compact);
    }
    if (m_snap != Unsnapped) return;
    if (Performance::instance().settings().deferWindowMaskOnResize && m_resizeEdges != None) {
        m_maskTimer->start(120);
    } else {
        updateRoundedMask();
    }
}

void Window::changeEvent(QEvent *event) {
    QWidget::changeEvent(event);
    if (event->type() == QEvent::WindowStateChange) {
        onVisibilityChanged(isVisible() && !isMinimized());
    } else if (event->type() == QEvent::ActivationChange) {
        update();
    }
}

void Window::showEvent(QShowEvent *event) {
    QWidget::showEvent(event);
    Motion::enter(m_iconLabel,QPoint(0,5));
    m_lastCompact = isCompactLayout();
    onResponsiveChanged(m_lastCompact);
    onVisibilityChanged(!isMinimized());
}

void Window::hideEvent(QHideEvent *event) {
    QWidget::hideEvent(event);
    onVisibilityChanged(false);
}

void Window::keyPressEvent(QKeyEvent *event) {
    if (event->modifiers() == Qt::MetaModifier) {
        if (event->key() == Qt::Key_Left)  { snapLeft(); return; }
        if (event->key() == Qt::Key_Right) { snapRight(); return; }
        if (event->key() == Qt::Key_Up)    { applySnap(Maximized); return; }
        if (event->key() == Qt::Key_Down)  { restoreNormal(); return; }
    } else if (event->modifiers() == Qt::ControlModifier && event->key() == Qt::Key_Q) {
        close();
        return;
    }
    QWidget::keyPressEvent(event);
}

void Window::paintEvent(QPaintEvent *) {
    QPainter pt(this);
    pt.setRenderHint(QPainter::Antialiasing, Performance::instance().settings().antialiasing);
    const auto &p = Theme::instance().palette();

    pt.fillRect(rect(), p.surface);
    const int r = (m_snap != Unsnapped) ? 0 : kCornerRadius;
    QPainterPath path;
    path.addRoundedRect(QRectF(rect()).adjusted(0.75, 0.75, -0.75, -0.75), r, r);

    QColor rim = isActiveWindow() ? p.outline : p.outlineVariant;
    rim.setAlpha(isActiveWindow() ? 190 : 120);
    pt.setPen(QPen(rim, 1.0));
    pt.drawPath(path);
}

int Window::detectEdge(const QPoint &pos) const {
    if (m_snap == Maximized) return None;
    const int margin = Platform::instance().resizeGripMargin();
    int edge = None;
    if (pos.x() <= margin) edge |= Left;
    if (pos.x() >= width() - margin) edge |= Right;
    if (pos.y() <= margin) edge |= Top;
    if (pos.y() >= height() - margin) edge |= Bottom;
    return edge;
}

void Window::mousePressEvent(QMouseEvent *event) {
    if (event->button() == Qt::LeftButton) {
        m_resizeEdges = detectEdge(event->pos());
        m_dragStartGlobal = event->globalPos();
        m_dragStartGeom = geometry();
        if (m_resizeEdges == None && event->pos().y() <= m_header->height())
            m_dragging = true;
    }
    QWidget::mousePressEvent(event);
}

void Window::mouseMoveEvent(QMouseEvent *event) {
    if (m_dragging) {
        if (m_snap != Unsnapped) {
            const qreal ratio = width() > 0 ? qreal(event->pos().x()) / width() : 0.5;
            restoreNormal();
            const int nx = event->globalPos().x() - int(width() * ratio);
            const int ny = event->globalPos().y() - m_header->height() / 2;
            move(nx, ny);
            m_dragStartGlobal = event->globalPos();
            m_dragStartGeom = geometry();
            return;
        }
        move(m_dragStartGeom.topLeft() + (event->globalPos() - m_dragStartGlobal));
        return;
    }
    if (m_resizeEdges != None) {
        QPoint d = event->globalPos() - m_dragStartGlobal;
        QRect g = m_dragStartGeom;
        if (m_resizeEdges & Left)   g.setLeft(qMin(g.right() - minimumWidth(), g.left() + d.x()));
        if (m_resizeEdges & Right)  g.setRight(qMax(g.left() + minimumWidth(), g.right() + d.x()));
        if (m_resizeEdges & Top)    g.setTop(qMin(g.bottom() - minimumHeight(), g.top() + d.y()));
        if (m_resizeEdges & Bottom) g.setBottom(qMax(g.top() + minimumHeight(), g.bottom() + d.y()));
        setGeometry(g);
        return;
    }

    const int e = detectEdge(event->pos());
    if ((e == (Left | Top)) || (e == (Right | Bottom))) setCursor(Qt::SizeFDiagCursor);
    else if ((e == (Right | Top)) || (e == (Left | Bottom))) setCursor(Qt::SizeBDiagCursor);
    else if ((e & Left) || (e & Right)) setCursor(Qt::SizeHorCursor);
    else if ((e & Top) || (e & Bottom)) setCursor(Qt::SizeVerCursor);
    else unsetCursor();
    QWidget::mouseMoveEvent(event);
}

void Window::mouseReleaseEvent(QMouseEvent *event) {
    const bool wasDragging = m_dragging;
    const bool wasResizing = (m_resizeEdges != None);
    m_dragging = false;
    m_resizeEdges = None;
    if (wasDragging && m_snap == Unsnapped) {
        const QRect wa = workAreaRect();
        const QPoint gp = event->globalPos();
        if (gp.x() <= wa.left() + 8)       snapLeft();
        else if (gp.x() >= wa.right() - 8) snapRight();
        else if (gp.y() <= wa.top() + 6)   applySnap(Maximized);
    }
    if (wasResizing && m_maskTimer && m_maskTimer->isActive()) {
        m_maskTimer->stop();
        updateRoundedMask();
    }
    QWidget::mouseReleaseEvent(event);
}

void Window::mouseDoubleClickEvent(QMouseEvent *event) {
    if (event->button() == Qt::LeftButton && event->pos().y() <= m_header->height())
        toggleMaximize();
    QWidget::mouseDoubleClickEvent(event);
}

} // namespace Velqi
