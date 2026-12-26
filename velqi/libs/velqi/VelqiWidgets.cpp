#include <QScreen>
#include "VelqiDesign.h"
#include "VelqiWidgets.h"
#include "VelqiIcon.h"
#include "VelqiIpc.h"
#include "VelqiPerformance.h"
#include "VelqiPlatform.h"
#include "VelqiTheme.h"

#include <QApplication>
#include <QFile>
#include <QFontMetrics>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QProcess>
#include <QScreen>
#include <QVBoxLayout>
#include <cmath>

namespace Velqi {

static QPainterPath roundedPath(const QRectF &r, qreal topR, qreal botR) {
    QPainterPath p;
    const qreal tr = qMin(topR, qMin(r.width(), r.height()) * 0.5);
    const qreal br = qMin(botR, qMin(r.width(), r.height()) * 0.5);
    p.moveTo(r.left() + tr, r.top());
    p.lineTo(r.right() - tr, r.top());
    if (tr > 0) p.arcTo(r.right() - 2 * tr, r.top(), 2 * tr, 2 * tr, 90, -90);
    p.lineTo(r.right(), r.bottom() - br);
    if (br > 0) p.arcTo(r.right() - 2 * br, r.bottom() - 2 * br, 2 * br, 2 * br, 0, -90);
    p.lineTo(r.left() + br, r.bottom());
    if (br > 0) p.arcTo(r.left(), r.bottom() - 2 * br, 2 * br, 2 * br, -90, -90);
    p.lineTo(r.left(), r.top() + tr);
    if (tr > 0) p.arcTo(r.left(), r.top(), 2 * tr, 2 * tr, 180, -90);
    p.closeSubpath();
    return p;
}

// ============================================================
// Button (Restrained 9px rounded control — no excessive pills!)
// ============================================================
Button::Button(const QString &text, Style style, QWidget *parent)
    : QAbstractButton(parent), m_style(style) {
    setText(text);
    setCursor(Qt::PointingHandCursor);
    setFont(Theme::instance().font(TypeRole::LabelLarge));
    setMinimumHeight(Platform::instance().buttonMinHeight() + 2);
    setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);

    m_anim = new QPropertyAnimation(this, "hoverProgress", this);
    m_anim->setDuration(Design::feedback);
    m_anim->setEasingCurve(QEasingCurve::OutCubic);
    connect(&Theme::instance(), &Theme::changed, this, QOverload<>::of(&QWidget::update));
    connect(&Platform::instance(), &Platform::inputModeChanged, this, [this](InputMode) {
        setMinimumHeight(Platform::instance().buttonMinHeight() + 2);
        updateGeometry();
        update();
    });
}

void Button::setStyleRole(Style style) { m_style = style; update(); }
void Button::setIconName(const QString &iconName, int iconSize) {
    m_iconName = iconName;
    m_iconSize = iconSize;
    updateGeometry();
    update();
}

QSize Button::sizeHint() const {
    QFontMetrics fm(font());
    const bool touch = Platform::instance().isTouchMode();
    int w = fm.boundingRect(text()).width() + (m_style == Text ? (touch ? 28 : 20) : (touch ? 30 : 26));
    if (!m_iconName.isEmpty()) w += m_iconSize + (text().isEmpty() ? 0 : 7);
    const int minH = Platform::instance().buttonMinHeight() + 2;
    return QSize(qMax(m_style == Text ? (touch ? 56 : 46) : (touch ? 66 : 60), w), qMax(minH, minimumHeight()));
}

void Button::enterEvent(QEvent *) {
    m_anim->stop();
    const auto &ps = Performance::instance().settings();
    if (!ps.animationsEnabled || !isVisible()) {
        setHoverProgress(1.0);
        return;
    }
    m_anim->setDuration(ps.animationDurationMs);
    m_anim->setEndValue(1.0);
    m_anim->start();
}
void Button::leaveEvent(QEvent *) {
    m_anim->stop();
    const auto &ps = Performance::instance().settings();
    if (!ps.animationsEnabled || !isVisible()) {
        setHoverProgress(0.0);
        return;
    }
    m_anim->setDuration(ps.animationDurationMs);
    m_anim->setEndValue(0.0);
    m_anim->start();
}

void Button::paintEvent(QPaintEvent *) {
    QPainter pt(this);
    pt.setRenderHint(QPainter::Antialiasing, Performance::instance().settings().antialiasing);
    const auto &p = Theme::instance().palette();

    QColor bg = Qt::transparent;
    QColor fg = p.onSurface;
    QColor border = Qt::transparent;

    switch (m_style) {
        case Filled:
            bg = p.primary; fg = p.onPrimary; break;
        case Tonal:
            bg = p.surfaceContainerHighest; fg = p.onSurface; border = p.outlineVariant; break;
        case Outlined:
            bg = Qt::transparent; fg = p.onSurface; border = p.outlineVariant; break;
        case Text:
            bg = Qt::transparent; fg = p.primary; break;
        case Danger:
            bg = p.errorContainer; fg = p.onErrorContainer; break;
    }

    if (!isEnabled()) {
        bg = p.surfaceContainerHigh;
        fg = p.onSurfaceVariant;
        fg.setAlpha(215);
        border = Qt::transparent;
    } else {
        if (m_hover > 0.001) {
            if (bg.alpha() == 0) {
                QColor tint = fg;
                tint.setAlphaF(0.08 * m_hover);
                bg = tint;
            } else {
                bg = Theme::blend(bg, fg, 0.08 * m_hover);
            }
        }
        if (isDown())
            bg = Theme::blend(bg, fg, 0.14);
    }

    const qreal rad = m_style==Filled ? qMin(18,height()/2) : Design::controlRadius;
    const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    pt.setBrush(bg);
    pt.setPen(border.alpha() > 0 ? QPen(border, 1.0) : Qt::NoPen);
    pt.drawRoundedRect(r, rad, rad);

    if (hasFocus() && window()->testAttribute(Qt::WA_KeyboardFocusChange)) {
        pt.setBrush(Qt::NoBrush);
        pt.setPen(QPen(m_style == Filled ? p.onPrimary : p.primary, 1.5));
        pt.drawRoundedRect(r.adjusted(2, 2, -2, -2), 7, 7);
    }
    QFontMetrics fm(font());
    const int textW = text().isEmpty() ? 0 : fm.horizontalAdvance(text());
    const int gap = (!m_iconName.isEmpty() && !text().isEmpty()) ? 7 : 0;
    const int totalW = (m_iconName.isEmpty() ? 0 : m_iconSize) + gap + textW;
    int cx = (width() - totalW) / 2;

    if (!m_iconName.isEmpty()) {
        QPixmap pm = Icon::pixmap(m_iconName, m_iconSize, fg);
        pt.drawPixmap(cx, (height() - m_iconSize) / 2, pm);
        cx += m_iconSize + gap;
    }
    if (!text().isEmpty()) {
        pt.setFont(font());
        pt.setPen(fg);
        pt.drawText(QRect(cx, 0, textW + 4, height()), Qt::AlignVCenter | Qt::AlignLeft, text());
    }
}

// ============================================================
// IconButton
// ============================================================
IconButton::IconButton(const QString &iconName, int buttonSize, int iconSize, Style style, QWidget *parent)
    : QAbstractButton(parent), m_iconName(iconName), m_size(buttonSize), m_iconSize(iconSize), m_style(style) {
    setFixedSize(buttonSize, buttonSize);
    setCursor(Qt::PointingHandCursor);
    connect(&Theme::instance(), &Theme::changed, this, QOverload<>::of(&QWidget::update));
}

void IconButton::setIconName(const QString &name) { m_iconName = name; update(); }
void IconButton::setButtonSize(int buttonSize, int iconSize) {
    m_size = buttonSize;
    m_iconSize = iconSize;
    setFixedSize(buttonSize, buttonSize);
    updateGeometry();
    update();
}
void IconButton::setActive(bool active) { m_active = active; update(); }
void IconButton::enterEvent(QEvent *) { m_hovered = true; update(); }
void IconButton::leaveEvent(QEvent *) { m_hovered = false; update(); }

void IconButton::paintEvent(QPaintEvent *) {
    QPainter pt(this);
    pt.setRenderHint(QPainter::Antialiasing, Performance::instance().settings().antialiasing);
    const auto &p = Theme::instance().palette();

    QColor bg = Qt::transparent;
    QColor fg = p.onSurfaceVariant;

    if (m_active) {
        bg = p.primaryContainer;
        fg = p.onPrimaryContainer;
    } else if (m_style == Filled) {
        bg = p.primary;
        fg = p.onPrimary;
    } else if (m_style == Tonal || m_style == Circle) {
        bg = p.surfaceContainerHigh;
        fg = p.onSurface;
    } else if (m_style == DangerHover && m_hovered) {
        bg = p.errorContainer;
        fg = p.onErrorContainer;
    } else if (m_hovered) {
        bg = p.surfaceContainerHigh;
        fg = p.onSurface;
    }

    if (m_hovered && m_style != DangerHover && bg.alpha() > 0)
        bg = Theme::blend(bg, fg, 0.08);
    if (isDown() && bg.alpha() > 0)
        bg = Theme::blend(bg, fg, 0.14);

    if (bg.alpha() > 0) {
        pt.setPen(Qt::NoPen);
        pt.setBrush(bg);
        const qreal rad = (m_style == Circle) ? (height() * 0.5) : 9.0;
        pt.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), rad, rad);
    }

    if (hasFocus() && window()->testAttribute(Qt::WA_KeyboardFocusChange)) {
        pt.setBrush(Qt::NoBrush);
        pt.setPen(QPen(p.primary, 1.5));
        pt.drawRoundedRect(rect().adjusted(2,2,-2,-2), 8, 8);
    }
    QPixmap pm = Icon::pixmap(m_iconName, m_iconSize, fg);
    pt.drawPixmap((width() - m_iconSize) / 2, (height() - m_iconSize) / 2, pm);
}

// ============================================================
// Switch (Refined Material 3 Toggle Switch)
// ============================================================
Switch::Switch(QWidget *parent) : QAbstractButton(parent) {
    setCheckable(true);
    setFixedSize(46, 26);
    setCursor(Qt::PointingHandCursor);
    m_anim = new QPropertyAnimation(this, "offset", this);
    m_anim->setDuration(150);
    m_anim->setEasingCurve(QEasingCurve::OutCubic);
    connect(this, &QAbstractButton::toggled, this, [this](bool on) {
        m_anim->stop();
        const auto &ps = Performance::instance().settings();
        if (!ps.animationsEnabled || !isVisible()) {
            setOffset(on ? 1.0 : 0.0);
            return;
        }
        m_anim->setDuration(ps.animationDurationMs);
        m_anim->setEndValue(on ? 1.0 : 0.0);
        m_anim->start();
    });
    connect(&Theme::instance(), &Theme::changed, this, QOverload<>::of(&QWidget::update));
}

void Switch::nextCheckState() {
    setChecked(!isChecked());
}

void Switch::paintEvent(QPaintEvent *) {
    QPainter pt(this);
    pt.setRenderHint(QPainter::Antialiasing, true);
    const auto &p = Theme::instance().palette();

    const QRectF track(1, 1, width() - 2, height() - 2);
    const QColor trackBg = Theme::blend(p.surfaceContainerHighest, p.primary, m_offset);
    pt.setBrush(trackBg);
    if (m_offset < 0.5)
        pt.setPen(QPen(p.outline, 1.2));
    else
        pt.setPen(Qt::NoPen);
    pt.drawRoundedRect(track, track.height() * 0.5, track.height() * 0.5);

    const qreal thumbD = 14.0 + 5.0 * m_offset;
    const qreal cx = 13.0 + (width() - 26.0) * m_offset;
    const qreal cy = height() * 0.5;
    const QColor thumbCol = Theme::blend(p.onSurfaceVariant, p.onPrimary, m_offset);
    pt.setPen(Qt::NoPen);
    pt.setBrush(thumbCol);
    pt.drawEllipse(QPointF(cx, cy), thumbD * 0.5, thumbD * 0.5);
}

// ============================================================
// Slider (Clean Precision Track Slider)
// ============================================================
Slider::Slider(QWidget *parent) : QWidget(parent) {
    setMinimumHeight(28);
    setMaximumHeight(28);
    setCursor(Qt::PointingHandCursor);
    connect(&Theme::instance(), &Theme::changed, this, QOverload<>::of(&QWidget::update));
}

void Slider::setRange(int minVal, int maxVal) { m_min = minVal; m_max = qMax(minVal + 1, maxVal); update(); }
void Slider::setValue(int val) {
    val = qBound(m_min, val, m_max);
    if (val != m_value) { m_value = val; update(); }
}
void Slider::setIconName(const QString &iconName) { m_iconName = iconName; update(); }

void Slider::updateFromX(int x) {
    const qreal pad = 8.0;
    const qreal usable = qMax(1.0, width() - 2.0 * pad);
    const qreal ratio = qBound(0.0, (x - pad) / usable, 1.0);
    int nv = m_min + int(std::round(ratio * (m_max - m_min)));
    if (nv != m_value) {
        m_value = nv;
        update();
        emit valueChanged(m_value);
    }
}

void Slider::mousePressEvent(QMouseEvent *e) {
    if (e->button() == Qt::LeftButton) { m_dragging = true; updateFromX(e->x()); }
}
void Slider::mouseMoveEvent(QMouseEvent *e) {
    if (m_dragging) updateFromX(e->x());
}
void Slider::mouseReleaseEvent(QMouseEvent *) { m_dragging = false; }

void Slider::paintEvent(QPaintEvent *) {
    QPainter pt(this);
    pt.setRenderHint(QPainter::Antialiasing, true);
    const auto &p = Theme::instance().palette();

    const qreal pad = 8.0;
    const qreal trackH = 6.0;
    const qreal cy = height() * 0.5;
    const QRectF track(pad, cy - trackH * 0.5, width() - 2.0 * pad, trackH);
    const qreal ratio = qBound(0.0, double(m_value - m_min) / double(m_max - m_min), 1.0);
    const qreal fillW = track.width() * ratio;

    pt.setPen(Qt::NoPen);
    pt.setBrush(p.surfaceContainerHighest);
    pt.drawRoundedRect(track, 3.0, 3.0);

    if (fillW > 1.0) {
        pt.setBrush(p.primary);
        pt.drawRoundedRect(QRectF(track.left(), track.top(), fillW, trackH), 3.0, 3.0);
    }

    const qreal tx = track.left() + fillW;
    pt.setBrush(p.primary);
    pt.setPen(QPen(p.surfaceContainer, 2.0));
    pt.drawEllipse(QPointF(tx, cy), 7.5, 7.5);
}

// ============================================================
// Surface (Restrained Tonal Sheet)
// ============================================================
Surface::Surface(Level level, int radius, QWidget *parent)
    : QWidget(parent), m_level(level), m_topRadius(radius), m_bottomRadius(radius) {
    connect(&Theme::instance(), &Theme::changed, this, QOverload<>::of(&QWidget::update));
}

void Surface::setLevel(Level level) { m_level = level; update(); }
void Surface::setCornerRadii(int topRadius, int bottomRadius) {
    m_topRadius = topRadius; m_bottomRadius = bottomRadius; update();
}
void Surface::setBordered(bool bordered) { m_bordered = bordered; update(); }

void Surface::paintEvent(QPaintEvent *) {
    QPainter pt(this);
    pt.setRenderHint(QPainter::Antialiasing, true);
    const auto &p = Theme::instance().palette();
    QColor bg = p.surfaceContainer;
    switch (m_level) {
        case Lowest:             bg = p.surfaceContainerLowest; break;
        case Low:                bg = p.surfaceContainerLow; break;
        case Default:            bg = p.surfaceContainer; break;
        case High:               bg = p.surfaceContainerHigh; break;
        case Highest:            bg = p.surfaceContainerHighest; break;
        case PrimaryContainer:   bg = p.primaryContainer; break;
        case SecondaryContainer: bg = p.secondaryContainer; break;
    }
    const QRectF r = m_bordered ? QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5) : QRectF(rect());
    QPainterPath path = roundedPath(r, m_topRadius, m_bottomRadius);
    if (!Platform::instance().isAndroid() || m_level!=Low) pt.fillPath(path, bg);
    if (m_bordered && !Platform::instance().isAndroid()) {
        pt.setPen(QPen(p.outlineVariant, 1.0));
        pt.drawPath(path);
    }
}

// ============================================================
// PreferenceRow (Clean Grouped Settings Row)
// ============================================================
PreferenceRow::PreferenceRow(const QString &iconName, const QString &title,
                             const QString &subtitle, GroupPos pos, QWidget *parent)
    : QWidget(parent), m_iconName(iconName), m_pos(pos) {
    setMinimumHeight(subtitle.isEmpty() ? 52 : 60);

    m_lay = new QHBoxLayout(this);
    m_lay->setContentsMargins(8, 11, 8, 11);
    m_lay->setSpacing(14);

    if (!iconName.isEmpty()) {
        m_iconLbl = new QLabel(this);
        m_iconLbl->setFixedSize(32, 32);
        m_iconLbl->setAlignment(Qt::AlignCenter);
        m_lay->addWidget(m_iconLbl);
    }

    auto *txt = new QVBoxLayout();
    txt->setSpacing(2);
    m_titleLbl = new QLabel(title, this);
    m_titleLbl->setWordWrap(true);
    m_titleLbl->setFont(Theme::instance().font(TypeRole::TitleMedium));
    txt->addWidget(m_titleLbl);

    m_subLbl = new QLabel(subtitle, this);
    m_subLbl->setFont(Theme::instance().font(TypeRole::BodyMedium));
    m_subLbl->setWordWrap(true);
    m_subLbl->setVisible(!subtitle.isEmpty());
    txt->addWidget(m_subLbl);

    m_lay->addLayout(txt, 1);

    connect(&Theme::instance(), &Theme::changed, this, &PreferenceRow::applyTheme);
    applyTheme();
}

void PreferenceRow::setTrailingWidget(QWidget *w) {
    if (m_trailing) { m_lay->removeWidget(m_trailing); m_trailing->deleteLater(); }
    m_trailing = w;
    if (w) {
        m_lay->addWidget(w,0,Qt::AlignVCenter);
        reflow();
    }
}

void PreferenceRow::resizeEvent(QResizeEvent *event) {
    QWidget::resizeEvent(event);
    reflow();
}
void PreferenceRow::reflow() {
    if(!m_trailing) return;
    const int control=qMax(m_trailing->minimumWidth(),m_trailing->sizeHint().width());
    const bool stack=width()<control+218;
    if(m_iconLbl) m_iconLbl->setVisible(!stack && width()>control+260);
    m_lay->setDirection(stack?QBoxLayout::TopToBottom:QBoxLayout::LeftToRight);
    m_lay->setSpacing(stack?8:12);
    m_lay->setAlignment(m_trailing, stack?Qt::AlignLeft:Qt::AlignVCenter);
}
void PreferenceRow::setSubtitle(const QString &sub) { m_subLbl->setText(sub); m_subLbl->setVisible(!sub.isEmpty()); }
void PreferenceRow::setTitle(const QString &title) { m_titleLbl->setText(title); }
void PreferenceRow::setClickable(bool clickable) {
    m_clickable = clickable;
    setCursor(clickable ? Qt::PointingHandCursor : Qt::ArrowCursor);
}

void PreferenceRow::applyTheme() {
    const auto &p = Theme::instance().palette();
    if (m_iconLbl) {
        m_iconLbl->setPixmap(Icon::pixmap(m_iconName, 19, p.onSurfaceVariant));
        m_iconLbl->setStyleSheet(QStringLiteral("background: transparent;"));
    }
    m_titleLbl->setStyleSheet(QStringLiteral("color: %1; background: transparent;").arg(p.onSurface.name()));
    m_subLbl->setStyleSheet(QStringLiteral("color: %1; font-size: 12px; background: transparent;").arg(p.onSurfaceVariant.name()));
    update();
}

void PreferenceRow::enterEvent(QEvent *) { if (m_clickable) { m_hovered = true; update(); } }
void PreferenceRow::leaveEvent(QEvent *) { if (m_clickable) { m_hovered = false; update(); } }
void PreferenceRow::mouseReleaseEvent(QMouseEvent *e) {
    if (m_clickable && e->button() == Qt::LeftButton && rect().contains(e->pos()))
        emit clicked();
    QWidget::mouseReleaseEvent(e);
}

void PreferenceRow::paintEvent(QPaintEvent *) {
    QPainter pt(this);
    pt.setRenderHint(QPainter::Antialiasing, true);
    const auto &p = Theme::instance().palette();

    if(m_hovered && m_clickable) {
        pt.setPen(Qt::NoPen);
        pt.setBrush(p.surfaceContainerHigh);
        pt.drawRoundedRect(rect(),8,8);
    }
    if(m_pos==Top || m_pos==Middle) {
        pt.setPen(QPen(p.outlineVariant,1));
        pt.drawLine(8,height()-1,width()-8,height()-1);
    }
}

// ============================================================
// SegmentedControl (Clean 9px Tab Bar)
// ============================================================
SegmentedControl::SegmentedControl(const QStringList &items, QWidget *parent)
    : QWidget(parent), m_items(items) {
    setMouseTracking(true);
    setCursor(Qt::PointingHandCursor);
    setFixedHeight(Platform::instance().isTouchMode()?42:32);
    setFont(Theme::instance().font(TypeRole::LabelLarge));
    connect(&Theme::instance(), &Theme::changed, this, QOverload<>::of(&QWidget::update));
}

void SegmentedControl::setCurrentIndex(int idx) {
    if (idx >= 0 && idx < m_items.size() && idx != m_current) {
        m_current = idx;
        update();
        emit currentChanged(m_current);
    }
}

QSize SegmentedControl::sizeHint() const {
    QFontMetrics fm(font());
    int maxW = 68;
    for (const auto &s : m_items)
        maxW = qMax(maxW, fm.horizontalAdvance(s) + 28);
    return QSize(maxW * qMax(1, m_items.size()), 32);
}

void SegmentedControl::mousePressEvent(QMouseEvent *e) {
    if (m_items.isEmpty()) return;
    int idx = qBound(0, int(e->x() * m_items.size() / qMax(1, width())), m_items.size() - 1);
    setCurrentIndex(idx);
}
void SegmentedControl::mouseMoveEvent(QMouseEvent *e) {
    if (m_items.isEmpty()) return;
    int idx = qBound(0, int(e->x() * m_items.size() / qMax(1, width())), m_items.size() - 1);
    if (idx != m_hovered) { m_hovered = idx; update(); }
}
void SegmentedControl::leaveEvent(QEvent *) { m_hovered = -1; update(); }

void SegmentedControl::paintEvent(QPaintEvent *) {
    QPainter pt(this);
    pt.setRenderHint(QPainter::Antialiasing, true);
    const auto &p = Theme::instance().palette();

    pt.setPen(Qt::NoPen);
    pt.setBrush(p.surfaceContainerHigh);
    pt.drawRoundedRect(rect(), 9.0, 9.0);

    if (m_items.isEmpty()) return;
    const qreal segW = width() / qreal(m_items.size());
    for (int i = 0; i < m_items.size(); ++i) {
        QRectF r(i * segW + 2.5, 2.5, segW - 5.0, height() - 5.0);
        if (i == m_current) {
            pt.setBrush(p.primaryContainer);
            pt.setPen(Qt::NoPen);
            pt.drawRoundedRect(r, 7.0, 7.0);
        } else if (i == m_hovered) {
            pt.setPen(Qt::NoPen);
            pt.setBrush(p.surfaceContainerHighest);
            pt.drawRoundedRect(r, 7.0, 7.0);
        }
        pt.setFont(font());
        pt.setPen(i == m_current ? p.onPrimaryContainer : p.onSurfaceVariant);
        pt.drawText(r, Qt::AlignCenter, m_items[i]);
    }
}

// ============================================================
// SearchBar (Clean 9px Input)
// ============================================================
SearchBar::SearchBar(const QString &placeholder, QWidget *parent) : QWidget(parent) {
    setFixedHeight(36);
    auto *lay = new QHBoxLayout(this);
    lay->setContentsMargins(11, 0, 6, 0);
    lay->setSpacing(8);

    m_icon = new QLabel(this);
    m_icon->setFixedSize(16, 16);
    m_edit = new QLineEdit(this);
    m_edit->setPlaceholderText(placeholder);
    m_edit->setFrame(false);
    m_clearBtn = new IconButton(QStringLiteral("close"), 24, 13, IconButton::Standard, this);
    m_clearBtn->hide();

    lay->addWidget(m_icon);
    lay->addWidget(m_edit, 1);
    lay->addWidget(m_clearBtn);

    connect(m_edit, &QLineEdit::textChanged, this, [this](const QString &t) {
        m_clearBtn->setVisible(!t.isEmpty());
        emit textChanged(t);
    });
    connect(m_edit, &QLineEdit::returnPressed, this, &SearchBar::returnPressed);
    connect(m_clearBtn, &QAbstractButton::clicked, m_edit, &QLineEdit::clear);
    connect(&Theme::instance(), &Theme::changed, this, &SearchBar::applyTheme);
    applyTheme();
}

void SearchBar::applyTheme() {
    const auto &p = Theme::instance().palette();
    m_icon->setPixmap(Icon::pixmap(QStringLiteral("search"), 16, p.onSurfaceVariant));
    m_edit->setStyleSheet(QStringLiteral(
        "QLineEdit { background: transparent; border: none; color: %1; padding: 0; font-size: 13px; }"
    ).arg(p.onSurface.name()));
    update();
}

void SearchBar::paintEvent(QPaintEvent *) {
    QPainter pt(this);
    pt.setRenderHint(QPainter::Antialiasing, true);
    const auto &p = Theme::instance().palette();
    pt.setBrush(p.surfaceContainerHigh);
    pt.setPen(QPen(m_edit->hasFocus() ? p.primary : p.outlineVariant, 1.0));
    pt.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 9.0, 9.0);
}

// ============================================================
// NavItem (Clean 9px Navigation Row)
// ============================================================
NavItem::NavItem(const QString &iconName, const QString &label, QWidget *parent)
    : QAbstractButton(parent), m_iconName(iconName) {
    setText(label);
    setCursor(Qt::PointingHandCursor);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    syncMetrics();
    connect(&Theme::instance(), &Theme::changed, this, [this]() {
        syncMetrics();
        update();
    });
    connect(&Platform::instance(), &Platform::inputModeChanged, this, [this](InputMode) {
        syncMetrics();
        update();
    });
}

void NavItem::syncMetrics() {
    setFont(Theme::instance().font(TypeRole::LabelLarge));
    const int h = Platform::instance().isTouchMode() ? 42 : 36;
    setFixedHeight(h);
    updateGeometry();
}

QSize NavItem::sizeHint() const {
    const QFontMetrics fm(font());
    const int textW = fm.horizontalAdvance(text());
    return QSize(40 + textW + 18, height());
}

QSize NavItem::minimumSizeHint() const {
    return sizeHint();
}

void NavItem::setSelected(bool selected) { m_selected = selected; update(); }
void NavItem::enterEvent(QEvent *) { m_hovered = true; update(); }
void NavItem::leaveEvent(QEvent *) { m_hovered = false; update(); }

void NavItem::paintEvent(QPaintEvent *) {
    QPainter pt(this);
    pt.setRenderHint(QPainter::Antialiasing, true);
    const auto &p = Theme::instance().palette();

    if (m_selected) {
        pt.setPen(Qt::NoPen);
        pt.setBrush(p.surfaceContainerHigh);
        pt.drawRoundedRect(rect(), Design::controlRadius, Design::controlRadius);
        pt.setBrush(p.primary);
        pt.drawRoundedRect(QRect(2,(height()-20)/2,3,20),1.5,1.5);
    } else if (m_hovered) {
        pt.setPen(Qt::NoPen);
        pt.setBrush(p.surfaceContainerHigh);
        pt.drawRoundedRect(rect(), 9.0, 9.0);
    }

    const QColor fg = m_selected ? p.primary : p.onSurfaceVariant;
    QPixmap pm = Icon::pixmap(m_iconName, 18, fg);
    pt.drawPixmap(12, (height() - 18) / 2, pm);

    pt.setFont(font());
    pt.setPen(m_selected ? p.onPrimaryContainer : p.onSurface);
    const int availW = qMax(0, width() - 52);
    const QString label = QFontMetrics(font()).elidedText(text(), Qt::ElideRight, availW);
    pt.drawText(QRect(40, 0, availW, height()), Qt::AlignVCenter | Qt::AlignLeft, label);
}

// ============================================================
// Chip (Compact 8px Tag / Filter Chip)
// ============================================================
Chip::Chip(const QString &text, bool checkable, QWidget *parent) : QAbstractButton(parent) {
    setText(text);
    setCheckable(checkable);
    setFixedHeight(28);
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    setCursor(checkable ? Qt::PointingHandCursor : Qt::ArrowCursor);
    setFont(Theme::instance().font(TypeRole::LabelMedium));
    connect(&Theme::instance(), &Theme::changed, this, QOverload<>::of(&QWidget::update));
    connect(this, &QAbstractButton::toggled, this, [this]() { updateGeometry(); update(); });
}

void Chip::setToneColor(const QColor &bg, const QColor &fg) {
    m_customTone = true; m_bg = bg; m_fg = fg; update();
}

QSize Chip::sizeHint() const {
    QFontMetrics fm(font());
    int extra = (isCheckable() && isChecked()) ? 16 : 0;
    return QSize(fm.boundingRect(text()).width() + 28 + extra, 28);
}

void Chip::enterEvent(QEvent *) { m_hovered = true; update(); }
void Chip::leaveEvent(QEvent *) { m_hovered = false; update(); }

void Chip::paintEvent(QPaintEvent *) {
    QPainter pt(this);
    pt.setRenderHint(QPainter::Antialiasing, true);
    const auto &p = Theme::instance().palette();

    QColor bg = m_customTone ? m_bg : (isChecked() ? p.primaryContainer : p.surfaceContainerHigh);
    QColor fg = m_customTone ? m_fg : (isChecked() ? p.onPrimaryContainer : p.onSurfaceVariant);
    if (m_hovered && isCheckable())
        bg = Theme::blend(bg, fg, 0.08);

    pt.setPen(m_customTone || isChecked() ? Qt::NoPen : QPen(p.outlineVariant, 0.8));
    if (hasFocus() && window()->testAttribute(Qt::WA_KeyboardFocusChange)) pt.setPen(QPen(p.primary, 1.6));
    pt.setBrush(bg);
    pt.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 8.0, 8.0);

    pt.setFont(font());
    pt.setPen(fg);
    if (isCheckable() && isChecked()) {
        pt.drawPixmap(8, (height() - 13) / 2, Icon::pixmap(QStringLiteral("check"), 13, fg));
        pt.drawText(QRect(24, 0, width() - 30, height()), Qt::AlignVCenter | Qt::AlignLeft, text());
    } else {
        pt.drawText(rect(), Qt::AlignCenter, text());
    }
}

// ============================================================
// SectionHeader
// ============================================================
SectionHeader::SectionHeader(const QString &title, QWidget *parent) : QWidget(parent) {
    m_lay = new QHBoxLayout(this);
    m_lay->setContentsMargins(2, 6, 2, 2);
    m_lay->setSpacing(8);
    m_title = new QLabel(title.toUpper(), this);
    m_title->setFont(Theme::instance().font(TypeRole::LabelMedium));
    m_lay->addWidget(m_title);
    m_lay->addStretch(1);
    connect(&Theme::instance(), &Theme::changed, this, &SectionHeader::applyTheme);
    applyTheme();
}

void SectionHeader::setTitle(const QString &title) { m_title->setText(title.toUpper()); }

void SectionHeader::setAction(const QString &label, const std::function<void()> &callback) {
    if (!m_action) {
        m_action = new Button(label, Button::Text, this);
        m_lay->addWidget(m_action);
    } else {
        m_action->setText(label);
        m_action->disconnect(this);
    }
    connect(m_action, &QAbstractButton::clicked, this, [callback]() { if (callback) callback(); });
}

void SectionHeader::applyTheme() {
    const auto &p = Theme::instance().palette();
    m_title->setFont(Theme::instance().font(TypeRole::LabelMedium));
    m_title->setStyleSheet(QStringLiteral("color: %1; background: transparent; letter-spacing: 0.6px;")
                               .arg(p.onSurfaceVariant.name()));
}

// ============================================================
// StatusBadge
// ============================================================
StatusBadge::StatusBadge(const QString &text, Tone tone, QWidget *parent)
    : QLabel(text, parent), m_tone(tone) {
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    connect(&Theme::instance(), &Theme::changed, this, &StatusBadge::applyTheme);
    applyTheme();
}

void StatusBadge::setTone(Tone tone) { m_tone = tone; applyTheme(); }

void StatusBadge::applyTheme() {
    const auto &p = Theme::instance().palette();
    QColor bg = p.surfaceContainerHigh;
    QColor fg = p.onSurfaceVariant;
    if (m_tone == Positive) {
        bg = Theme::blend(p.surfaceContainer, p.success, 0.22);
        fg = p.success;
    } else if (m_tone == Warning) {
        bg = Theme::blend(p.surfaceContainer, p.warning, 0.22);
        fg = p.warning;
    } else if (m_tone == Error) {
        bg = p.errorContainer;
        fg = p.onErrorContainer;
    } else if (m_tone == Accent) {
        bg = p.primaryContainer;
        fg = p.onPrimaryContainer;
    }
    setFont(Theme::instance().font(TypeRole::LabelMedium));
    setStyleSheet(QStringLiteral(
        "background: %1; color: %2; border-radius: 6px; padding: 3px 8px;"
    ).arg(bg.name(), fg.name()));
}

// ============================================================
// ConfirmDialog
// ============================================================
bool ConfirmDialog::ask(QWidget *parent, const QString &title, const QString &message,
                        const QString &confirmText, bool destructive) {
    ConfirmDialog dlg(title, message, confirmText, destructive, parent);
    return dlg.exec() == QDialog::Accepted;
}

ConfirmDialog::ConfirmDialog(const QString &title, const QString &message,
                             const QString &confirmText, bool destructive,
                             QWidget *parent)
    : QDialog(parent, Qt::Dialog | Qt::FramelessWindowHint) {
    setModal(true);
    setMinimumWidth(qMin(380,QApplication::primaryScreen()->availableGeometry().width()-24));
    setMaximumWidth(qMin(460,QApplication::primaryScreen()->availableGeometry().width()-24));

    const auto &t = Theme::instance();
    const auto &p = t.palette();
    auto *lay = new QVBoxLayout(this);
    lay->setContentsMargins(20, 18, 20, 18);
    lay->setSpacing(12);

    auto *ttl = new QLabel(title, this);
    ttl->setFont(t.font(TypeRole::TitleLarge));
    ttl->setStyleSheet(QStringLiteral("color: %1; background: transparent;").arg(p.onSurface.name()));
    ttl->setWordWrap(true);

    auto *msg = new QLabel(message, this);
    msg->setFont(t.font(TypeRole::BodyMedium));
    msg->setStyleSheet(QStringLiteral("color: %1; background: transparent;").arg(p.onSurfaceVariant.name()));
    msg->setWordWrap(true);

    auto *btns = new QHBoxLayout();
    btns->setSpacing(8);
    btns->addStretch(1);
    auto *cancel = new Button(QStringLiteral("Cancel"), Button::Outlined, this);
    auto *ok = new Button(confirmText, destructive ? Button::Danger : Button::Filled, this);
    connect(cancel, &QAbstractButton::clicked, this, &QDialog::reject);
    connect(ok, &QAbstractButton::clicked, this, &QDialog::accept);
    btns->addWidget(cancel);
    btns->addWidget(ok);

    lay->addWidget(ttl);
    lay->addWidget(msg);
    lay->addSpacing(4);
    lay->addLayout(btns);
}

void ConfirmDialog::paintEvent(QPaintEvent *) {
    QPainter pt(this);
    pt.setRenderHint(QPainter::Antialiasing, true);
    const auto &p = Theme::instance().palette();
    pt.setBrush(p.surfaceContainer);
    pt.setPen(QPen(p.outlineVariant, 1.0));
    pt.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 12.0, 12.0);
}

// ============================================================
// PowerMenuDialog (Single Unified Session & Power Menu)
// ============================================================
bool PowerMenuDialog::suspendSupported() {
    QFile f(QStringLiteral("/sys/power/state"));
    if (!f.open(QIODevice::ReadOnly)) return false;
    const QString s = QString::fromLatin1(f.readAll());
    return s.contains(QLatin1String("mem")) || s.contains(QLatin1String("freeze"));
}

void PowerMenuDialog::executeAction(Action action) {
    if (action == Lock) {
        Ipc::requestLock();
    } else if (action == RestartDesktop) {
        QProcess::startDetached(QStringLiteral("/bin/sh"), {QStringLiteral("-c"),
            QStringLiteral("if command -v velqi-android-ctl >/dev/null 2>&1; then velqi-android-ctl restart-desktop; else pkill -x velqi-shell; sleep 0.2; velqi-shell >/dev/null 2>&1 & fi")});
    } else if (action == StopSession) {
        if (Platform::instance().isStandaloneApk() && Platform::instance().sendHostCommand(QStringLiteral("stop_session")))
            return;
        QProcess::startDetached(QStringLiteral("/bin/sh"), {QStringLiteral("-c"),
            QStringLiteral("if command -v velqi-stop >/dev/null 2>&1; then velqi-stop; elif [ -n \"$VELQI_SESSION_PID\" ]; then pkill -TERM -P \"$VELQI_SESSION_PID\" -x velqi-shell; else pkill -TERM -x velqi-shell; fi")});
    } else if (action == Logout) {
        QProcess::startDetached(QStringLiteral("/bin/sh"), {QStringLiteral("-c"),
            QStringLiteral("if [ -n \"$VELQI_SESSION_PID\" ]; then pkill -TERM -P \"$VELQI_SESSION_PID\" -x velqi-shell; else pkill -TERM -x velqi-shell; fi")});
    } else if (action == Suspend && !Platform::instance().isAndroid()) {
        QProcess::startDetached(QStringLiteral("/bin/sh"), {QStringLiteral("-c"),
            QStringLiteral("velqi-notify --lock; sleep 0.3; state=mem; grep -qw mem /sys/power/state || state=freeze; echo $state > /sys/power/state")});
    } else if (action == Reboot && !Platform::instance().isAndroid()) {
        QProcess::startDetached(QStringLiteral("/bin/sh"), {QStringLiteral("-c"),
            QStringLiteral("echo reboot > /run/velqi-power-action && sync && pkill -TERM -P \"$VELQI_SESSION_PID\" -x velqi-shell")});
    } else if (action == Shutdown && !Platform::instance().isAndroid()) {
        QProcess::startDetached(QStringLiteral("/bin/sh"), {QStringLiteral("-c"),
            QStringLiteral("echo poweroff > /run/velqi-power-action && sync && pkill -TERM -P \"$VELQI_SESSION_PID\" -x velqi-shell")});
    }
}

PowerMenuDialog::PowerMenuDialog(QWidget *parent)
    : QDialog(parent, Qt::Dialog | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint) {
    setModal(true);
    int dlgW = 340;
    if (QScreen *scr = QApplication::primaryScreen())
        dlgW = qMin(360, qMax(290, scr->availableGeometry().width() - 28));
    setFixedWidth(dlgW);

    const bool android = Platform::instance().isAndroid();
    const auto &t = Theme::instance();
    const auto &p = t.palette();
    auto *lay = new QVBoxLayout(this);
    lay->setContentsMargins(16, 16, 16, 16);
    lay->setSpacing(6);

    auto *hdr = new QHBoxLayout();
    auto *title = new QLabel(android ? QStringLiteral("Velqi Session") : QStringLiteral("Power"), this);
    title->setFont(t.font(TypeRole::TitleLarge));
    title->setStyleSheet(QStringLiteral("color: %1; background: transparent;").arg(p.onSurface.name()));
    const int btnSz = Platform::instance().isTouchMode() ? 38 : 28;
    auto *closeBtn = new IconButton(QStringLiteral("close"), btnSz, 16, IconButton::Standard, this);
    connect(closeBtn, &QAbstractButton::clicked, this, &QDialog::reject);
    hdr->addWidget(title);
    hdr->addStretch(1);
    hdr->addWidget(closeBtn);
    lay->addLayout(hdr);
    lay->addSpacing(4);

    auto addRow = [&](const QString &icon, const QString &label, const QString &sub,
                      Action act, PreferenceRow::GroupPos pos, bool enabled = true) {
        auto *row = new PreferenceRow(icon, label, sub, pos, this);
        row->setMinimumHeight(Platform::instance().rowMinHeight());
        row->setClickable(enabled);
        row->setEnabled(enabled);
        connect(row, &PreferenceRow::clicked, this, [this, act]() {
            m_action = act;
            accept();
        });
        lay->addWidget(row);
    };

    if (android) {
        addRow(QStringLiteral("lock"),    QStringLiteral("Lock Velqi Session"),
               QStringLiteral("Lock the desktop without closing apps"), Lock, PreferenceRow::Top);
        addRow(QStringLiteral("refresh"), QStringLiteral("Restart Velqi Desktop"),
               QStringLiteral("Reload shell and apply scaling or theme changes"), RestartDesktop, PreferenceRow::Middle);
        addRow(QStringLiteral("logout"),  QStringLiteral("Log Out"),
               QStringLiteral("Close Velqi Desktop and return to Termux"), Logout, PreferenceRow::Middle);
        addRow(QStringLiteral("power"),   QStringLiteral("Stop Velqi Session"),
               QStringLiteral("Stop the desktop session and audio. Android stays on."),
               StopSession, PreferenceRow::Bottom);
    } else {
        const bool canSuspend = suspendSupported();
        addRow(QStringLiteral("lock"),   QStringLiteral("Lock Screen"), QStringLiteral("Secure current session"), Lock, PreferenceRow::Top);
        addRow(QStringLiteral("logout"), QStringLiteral("Log Out"),     QStringLiteral("End current desktop session"), Logout, PreferenceRow::Middle);
        addRow(QStringLiteral("sleep"),  QStringLiteral("Suspend"),
               canSuspend ? QStringLiteral("Pause system in low-power RAM state")
                          : QStringLiteral("Not supported by this firmware/hardware"),
               Suspend, PreferenceRow::Middle, canSuspend);
        addRow(QStringLiteral("reboot"), QStringLiteral("Restart"),     QStringLiteral("Reboot Velqi OS"), Reboot, PreferenceRow::Middle);
        addRow(QStringLiteral("power"),  QStringLiteral("Shut Down"),   QStringLiteral("Power off computer safely"), Shutdown, PreferenceRow::Bottom);
    }
}

void PowerMenuDialog::paintEvent(QPaintEvent *) {
    QPainter pt(this);
    pt.setRenderHint(QPainter::Antialiasing, true);
    const auto &p = Theme::instance().palette();
    pt.setBrush(p.surfaceContainer);
    pt.setPen(QPen(p.outlineVariant, 1.0));
    pt.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 14.0, 14.0);
}

void PowerMenuDialog::keyPressEvent(QKeyEvent *event) {
    if (event->key() == Qt::Key_Escape) { reject(); return; }
    QDialog::keyPressEvent(event);
}

} // namespace Velqi
