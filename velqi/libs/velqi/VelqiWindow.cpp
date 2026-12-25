#include "VelqiWindow.h"
#include "VelqiIcon.h"
#include "VelqiPerformance.h"
#include "VelqiTheme.h"

#include <QApplication>
#include <QBitmap>
#include <QEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QScreen>
#include <QTimer>

namespace Velqi {

static constexpr int kCornerRadius = 14;
static constexpr int kHeaderHeight = 44;
static constexpr int kResizeMargin = 7;

Window::Window(const QString &title, const QString &appIconKey,
               const QSize &defaultSize, QWidget *parent)
    : QWidget(parent, Qt::Window | Qt::FramelessWindowHint), m_appIconKey(appIconKey) {
    setAttribute(Qt::WA_StyledBackground, false);
    setMouseTracking(true);
    setWindowTitle(title);
    setWindowIcon(Icon::appIcon(appIconKey, 32));
    resize(defaultSize);
    setMinimumSize(380, 280);

    m_maskTimer = new QTimer(this);
    m_maskTimer->setSingleShot(true);
    connect(m_maskTimer, &QTimer::timeout, this, &Window::updateRoundedMask);

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(1, 1, 1, 1);
    root->setSpacing(0);

    m_header = new QWidget(this);
    m_header->setObjectName(QStringLiteral("velqiHeader"));
    m_header->setFixedHeight(kHeaderHeight);
    m_header->setMouseTracking(true);

    auto *hlay = new QHBoxLayout(m_header);
    hlay->setContentsMargins(14, 0, 10, 0);
    hlay->setSpacing(9);

    m_iconLabel = new QLabel(m_header);
    m_iconLabel->setFixedSize(20, 20);
    m_titleLabel = new QLabel(title, m_header);
    m_titleLabel->setFont(Theme::instance().font(TypeRole::TitleMedium));

    m_headerExtra = new QHBoxLayout();
    m_headerExtra->setContentsMargins(0, 0, 0, 0);
    m_headerExtra->setSpacing(8);

    m_minBtn = new IconButton(QStringLiteral("minimize"), 28, 15, IconButton::Standard, m_header);
    m_maxBtn = new IconButton(QStringLiteral("maximize"), 28, 14, IconButton::Standard, m_header);
    m_closeBtn = new IconButton(QStringLiteral("close"), 28, 15, IconButton::DangerHover, m_header);

    connect(m_minBtn, &QAbstractButton::clicked, this, &QWidget::showMinimized);
    connect(m_maxBtn, &QAbstractButton::clicked, this, &Window::toggleMaximize);
    connect(m_closeBtn, &QAbstractButton::clicked, this, &QWidget::close);

    hlay->addWidget(m_iconLabel);
    hlay->addWidget(m_titleLabel);
    hlay->addSpacing(6);
    hlay->addLayout(m_headerExtra, 1);
    hlay->addWidget(m_minBtn);
    hlay->addWidget(m_maxBtn);
    hlay->addWidget(m_closeBtn);

    m_divider = new QWidget(this);
    m_divider->setFixedHeight(1);

    m_content = new QWidget(this);
    m_content->setObjectName(QStringLiteral("velqiContent"));
    m_content->setMouseTracking(true);

    root->addWidget(m_header);
    root->addWidget(m_divider);
    root->addWidget(m_content, 1);

    connect(&Theme::instance(), &Theme::changed, this, &Window::applyTheme);
    Theme::instance().applyToApplication();
    applyTheme();
    updateRoundedMask();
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
    m_iconLabel->setPixmap(Icon::appPixmap(m_appIconKey, 20));
    m_titleLabel->setStyleSheet(QStringLiteral("color: %1; background: transparent;").arg(p.onSurface.name()));
    const QColor hdrBg = m_lowHeader ? p.surfaceContainerLow : p.surface;
    m_header->setStyleSheet(QStringLiteral("QWidget#velqiHeader { background: %1; }").arg(hdrBg.name()));
    m_divider->setVisible(m_showDivider);
    m_divider->setStyleSheet(QStringLiteral("background: %1;").arg(p.outlineVariant.name()));
    m_content->setStyleSheet(QStringLiteral("QWidget#velqiContent { background: %1; }").arg(p.surface.name()));
    update();
}

void Window::toggleMaximize() {
    if (m_maximized) {
        m_maximized = false;
        setGeometry(m_normalGeom);
    } else {
        m_normalGeom = geometry();
        m_maximized = true;
        QScreen *scr = screen() ? screen() : QApplication::primaryScreen();
        if (scr) {
            QRect avail = scr->availableGeometry();
            if (avail.height() == scr->geometry().height())
                avail.adjust(0, 0, 0, -52);
            setGeometry(avail);
        }
    }
    m_lastMaskSize = QSize();
    updateRoundedMask();
    update();
}

void Window::updateRoundedMask() {
    if (m_maximized) {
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
    if (m_maximized) return;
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
    }
}

void Window::showEvent(QShowEvent *event) {
    QWidget::showEvent(event);
    onVisibilityChanged(!isMinimized());
}

void Window::hideEvent(QHideEvent *event) {
    QWidget::hideEvent(event);
    onVisibilityChanged(false);
}

void Window::paintEvent(QPaintEvent *) {
    QPainter pt(this);
    pt.setRenderHint(QPainter::Antialiasing, Performance::instance().settings().antialiasing);
    const auto &p = Theme::instance().palette();

    pt.fillRect(rect(), p.surface);
    const int r = m_maximized ? 0 : kCornerRadius;
    QPainterPath path;
    path.addRoundedRect(QRectF(rect()).adjusted(0.75, 0.75, -0.75, -0.75), r, r);

    QColor rim = p.outlineVariant;
    rim.setAlpha(155);
    pt.setPen(QPen(rim, 1.0));
    pt.drawPath(path);
}

int Window::detectEdge(const QPoint &pos) const {
    if (m_maximized) return None;
    int edge = None;
    if (pos.x() <= kResizeMargin) edge |= Left;
    if (pos.x() >= width() - kResizeMargin) edge |= Right;
    if (pos.y() <= kResizeMargin) edge |= Top;
    if (pos.y() >= height() - kResizeMargin) edge |= Bottom;
    return edge;
}

void Window::mousePressEvent(QMouseEvent *event) {
    if (event->button() == Qt::LeftButton) {
        m_resizeEdges = detectEdge(event->pos());
        m_dragStartGlobal = event->globalPos();
        m_dragStartGeom = geometry();
        if (m_resizeEdges == None && event->pos().y() <= kHeaderHeight)
            m_dragging = true;
    }
    QWidget::mousePressEvent(event);
}

void Window::mouseMoveEvent(QMouseEvent *event) {
    if (m_dragging) {
        if (m_maximized) { toggleMaximize(); m_dragStartGeom = geometry(); }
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
    const bool wasResizing = (m_resizeEdges != None);
    m_dragging = false;
    m_resizeEdges = None;
    if (wasResizing && m_maskTimer && m_maskTimer->isActive()) {
        m_maskTimer->stop();
        updateRoundedMask();
    }
    QWidget::mouseReleaseEvent(event);
}

void Window::mouseDoubleClickEvent(QMouseEvent *event) {
    if (event->button() == Qt::LeftButton && event->pos().y() <= kHeaderHeight)
        toggleMaximize();
    QWidget::mouseDoubleClickEvent(event);
}

} // namespace Velqi
