#pragma once

#include <QAbstractButton>
#include <QColor>
#include <QDialog>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPropertyAnimation>
#include <QString>
#include <QStringList>
#include <QWidget>
#include <functional>

namespace Velqi {

class Button : public QAbstractButton {
    Q_OBJECT
    Q_PROPERTY(qreal hoverProgress READ hoverProgress WRITE setHoverProgress)
public:
    enum Style { Filled, Tonal, Outlined, Text, Danger };
    explicit Button(const QString &text, Style style = Tonal, QWidget *parent = nullptr);

    void setStyleRole(Style style);
    void setIconName(const QString &iconName, int iconSize = 16);
    qreal hoverProgress() const { return m_hover; }
    void setHoverProgress(qreal v) { m_hover = v; update(); }
    QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent *event) override;
    void enterEvent(QEvent *event) override;
    void leaveEvent(QEvent *event) override;

private:
    Style m_style;
    QString m_iconName;
    int m_iconSize = 16;
    qreal m_hover = 0.0;
    QPropertyAnimation *m_anim = nullptr;
};

class IconButton : public QAbstractButton {
    Q_OBJECT
public:
    enum Style { Standard, Tonal, Filled, DangerHover, Circle };
    explicit IconButton(const QString &iconName, int buttonSize = 34, int iconSize = 18,
                        Style style = Standard, QWidget *parent = nullptr);

    void setIconName(const QString &name);
    void setButtonSize(int buttonSize, int iconSize);
    void setActive(bool active);
    bool isActive() const { return m_active; }
    QSize sizeHint() const override { return QSize(m_size, m_size); }

protected:
    void paintEvent(QPaintEvent *event) override;
    void enterEvent(QEvent *event) override;
    void leaveEvent(QEvent *event) override;

private:
    QString m_iconName;
    int m_size;
    int m_iconSize;
    Style m_style;
    bool m_active = false;
    bool m_hovered = false;
};

class Switch : public QAbstractButton {
    Q_OBJECT
    Q_PROPERTY(qreal offset READ offset WRITE setOffset)
public:
    explicit Switch(QWidget *parent = nullptr);
    qreal offset() const { return m_offset; }
    void setOffset(qreal v) { m_offset = v; update(); }
    QSize sizeHint() const override { return QSize(46, 26); }

protected:
    void paintEvent(QPaintEvent *event) override;
    void nextCheckState() override;

private:
    qreal m_offset = 0.0;
    QPropertyAnimation *m_anim = nullptr;
};

class Slider : public QWidget {
    Q_OBJECT
public:
    explicit Slider(QWidget *parent = nullptr);
    int value() const { return m_value; }
    void setRange(int minVal, int maxVal);
    void setValue(int val);
    void setIconName(const QString &iconName);
    QSize sizeHint() const override { return QSize(200, 28); }

signals:
    void valueChanged(int val);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;

private:
    void updateFromX(int x);
    int m_min = 0;
    int m_max = 100;
    int m_value = 70;
    bool m_dragging = false;
    QString m_iconName;
};

class Surface : public QWidget {
    Q_OBJECT
public:
    enum Level { Lowest, Low, Default, High, Highest, PrimaryContainer, SecondaryContainer };
    explicit Surface(Level level = Default, int radius = 14, QWidget *parent = nullptr);
    void setLevel(Level level);
    void setCornerRadii(int topRadius, int bottomRadius);
    void setBordered(bool bordered);

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    Level m_level;
    int m_topRadius;
    int m_bottomRadius;
    bool m_bordered = false;
};

class PreferenceRow : public QWidget {
    Q_OBJECT
public:
    enum GroupPos { Single, Top, Middle, Bottom };
    explicit PreferenceRow(const QString &iconName, const QString &title,
                           const QString &subtitle = QString(),
                           GroupPos pos = Single, QWidget *parent = nullptr);

    void setTrailingWidget(QWidget *w);
    void setSubtitle(const QString &sub);
    void setTitle(const QString &title);
    void setClickable(bool clickable);

signals:
    void clicked();

protected:
    void paintEvent(QPaintEvent *event) override;
    void enterEvent(QEvent *event) override;
    void leaveEvent(QEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;

private:
    void applyTheme();
    QString m_iconName;
    void resizeEvent(QResizeEvent *event) override;
    void reflow();
    GroupPos m_pos;
    bool m_clickable = false;
    bool m_hovered = false;
    QLabel *m_iconLbl = nullptr;
    QLabel *m_titleLbl = nullptr;
    QLabel *m_subLbl = nullptr;
    QHBoxLayout *m_lay = nullptr;
    QWidget *m_trailing = nullptr;
};

class SegmentedControl : public QWidget {
    Q_OBJECT
public:
    explicit SegmentedControl(const QStringList &items, QWidget *parent = nullptr);
    int currentIndex() const { return m_current; }
    void setCurrentIndex(int idx);
    QSize sizeHint() const override;

signals:
    void currentChanged(int idx);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void leaveEvent(QEvent *event) override;

private:
    QStringList m_items;
    int m_current = 0;
    int m_hovered = -1;
};

class SearchBar : public QWidget {
    Q_OBJECT
public:
    explicit SearchBar(const QString &placeholder, QWidget *parent = nullptr);
    QString text() const { return m_edit->text(); }
    void setText(const QString &t) { m_edit->setText(t); }
    void clear() { m_edit->clear(); }
    QLineEdit *lineEdit() const { return m_edit; }

signals:
    void textChanged(const QString &text);
    void returnPressed();

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    void applyTheme();
    QLabel *m_icon = nullptr;
    QLineEdit *m_edit = nullptr;
    IconButton *m_clearBtn = nullptr;
};

class NavItem : public QAbstractButton {
    Q_OBJECT
public:
    explicit NavItem(const QString &iconName, const QString &label, QWidget *parent = nullptr);
    void setSelected(bool selected);
    bool isSelected() const { return m_selected; }
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

protected:
    void paintEvent(QPaintEvent *event) override;
    void enterEvent(QEvent *event) override;
    void leaveEvent(QEvent *event) override;

private:
    void syncMetrics();
    QString m_iconName;
    bool m_selected = false;
    bool m_hovered = false;
};

class Chip : public QAbstractButton {
    Q_OBJECT
public:
    explicit Chip(const QString &text, bool checkable = false, QWidget *parent = nullptr);
    void setToneColor(const QColor &bg, const QColor &fg);
    QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent *event) override;
    void enterEvent(QEvent *event) override;
    void leaveEvent(QEvent *event) override;

private:
    bool m_hovered = false;
    bool m_customTone = false;
    QColor m_bg, m_fg;
};

class SectionHeader : public QWidget {
    Q_OBJECT
public:
    explicit SectionHeader(const QString &title, QWidget *parent = nullptr);
    void setAction(const QString &label, const std::function<void()> &callback);
    void setTitle(const QString &title);

private:
    void applyTheme();
    QLabel *m_title = nullptr;
    Button *m_action = nullptr;
    QHBoxLayout *m_lay = nullptr;
};

class StatusBadge : public QLabel {
    Q_OBJECT
public:
    enum Tone { Neutral, Positive, Warning, Error, Accent };
    explicit StatusBadge(const QString &text, Tone tone = Neutral, QWidget *parent = nullptr);
    void setTone(Tone tone);

private:
    void applyTheme();
    Tone m_tone = Neutral;
};

class ConfirmDialog : public QDialog {
    Q_OBJECT
public:
    static bool ask(QWidget *parent, const QString &title, const QString &message,
                    const QString &confirmText = QStringLiteral("Confirm"),
                    bool destructive = false);
    explicit ConfirmDialog(const QString &title, const QString &message,
                           const QString &confirmText, bool destructive,
                           QWidget *parent = nullptr);

protected:
    void paintEvent(QPaintEvent *event) override;
};

class PowerMenuDialog : public QDialog {
    Q_OBJECT
public:
    enum Action { Cancel, Lock, Logout, Suspend, Reboot, Shutdown, RestartDesktop, StopSession };
    explicit PowerMenuDialog(QWidget *parent = nullptr);
    Action selectedAction() const { return m_action; }
    static bool suspendSupported();
    static void executeAction(Action action);

protected:
    void paintEvent(QPaintEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;

private:
    Action m_action = Cancel;
};

} // namespace Velqi
