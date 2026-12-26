#include <QScrollArea>
#include "VelqiPlatform.h"
#include "VelqiTheme.h"
#include "VelqiWidgets.h"
#include "VelqiWindow.h"

#include <QAbstractButton>
#include <QApplication>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPainter>
#include <QVBoxLayout>
#include <cmath>
#include <stdexcept>

namespace {

class ExprParser {
public:
    explicit ExprParser(const QString &s) : m_s(s) {}
    double parse() {
        double v = parseExpr();
        skipWs();
        if (m_pos != m_s.size()) throw std::runtime_error("Unexpected character");
        return v;
    }

private:
    void skipWs() { while (m_pos < m_s.size() && m_s[m_pos].isSpace()) ++m_pos; }
    bool match(QChar c) { skipWs(); if (m_pos < m_s.size() && m_s[m_pos] == c) { ++m_pos; return true; } return false; }

    double parseExpr() {
        double v = parseTerm();
        while (true) {
            if (match('+')) v += parseTerm();
            else if (match('-') || match(QChar(0x2212))) v -= parseTerm();
            else break;
        }
        return v;
    }

    double parseTerm() {
        double v = parsePower();
        while (true) {
            if (match('*') || match(QChar(0x00D7))) v *= parsePower();
            else if (match('/') || match(QChar(0x00F7))) {
                double d = parsePower();
                if (d == 0.0) throw std::runtime_error("Division by zero");
                v /= d;
            } else if (match('%')) {
                double d = parsePower();
                if (d == 0.0) throw std::runtime_error("Division by zero");
                v = std::fmod(v, d);
            } else break;
        }
        return v;
    }

    double parsePower() {
        double base = parseUnary();
        if (match('^')) return std::pow(base, parsePower());
        return base;
    }

    double parseUnary() {
        if (match('+')) return parseUnary();
        if (match('-') || match(QChar(0x2212))) return -parseUnary();
        return parsePrimary();
    }

    double parsePrimary() {
        skipWs();
        if (match('(')) {
            double v = parseExpr();
            if (!match(')')) throw std::runtime_error("Missing ')'");
            return v;
        }
        if (m_pos < m_s.size() && (m_s[m_pos].isLetter() || m_s[m_pos] == QChar(0x03C0))) {
            int start = m_pos;
            while (m_pos < m_s.size() && (m_s[m_pos].isLetter() || m_s[m_pos] == QChar(0x03C0))) ++m_pos;
            QString id = m_s.mid(start, m_pos - start).toLower();
            if (id == QStringLiteral("pi") || id == QString(QChar(0x03C0))) return M_PI;
            if (id == QStringLiteral("e")) return M_E;
            if (!match('(')) throw std::runtime_error("Expected '('");
            double arg = parseExpr();
            if (!match(')')) throw std::runtime_error("Missing ')'");
            if (id == QStringLiteral("sin"))  return std::sin(arg * M_PI / 180.0);
            if (id == QStringLiteral("cos"))  return std::cos(arg * M_PI / 180.0);
            if (id == QStringLiteral("tan"))  return std::tan(arg * M_PI / 180.0);
            if (id == QStringLiteral("sqrt")) { if (arg < 0) throw std::runtime_error("Domain error"); return std::sqrt(arg); }
            if (id == QStringLiteral("ln"))   { if (arg <= 0) throw std::runtime_error("Domain error"); return std::log(arg); }
            if (id == QStringLiteral("log"))  { if (arg <= 0) throw std::runtime_error("Domain error"); return std::log10(arg); }
            if (id == QStringLiteral("abs"))  return std::fabs(arg);
            throw std::runtime_error("Unknown function");
        }
        int start = m_pos;
        bool dot = false;
        while (m_pos < m_s.size() && (m_s[m_pos].isDigit() || (!dot && m_s[m_pos] == '.'))) {
            if (m_s[m_pos] == '.') dot = true;
            ++m_pos;
        }
        if (start == m_pos) throw std::runtime_error("Expected number");
        return m_s.mid(start, m_pos - start).toDouble();
    }

    QString m_s;
    int m_pos = 0;
};

class CalcKey : public QAbstractButton {
public:
    enum Role { Digit, Operator, Clear, Equals, Sci };
    CalcKey(const QString &label, Role role, QWidget *parent = nullptr)
        : QAbstractButton(parent), m_role(role) {
        setText(label);
        setCursor(Qt::PointingHandCursor);
        setMinimumHeight(role == Sci ? 36 : 56);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
        connect(&Velqi::Theme::instance(), &Velqi::Theme::changed, this, QOverload<>::of(&QWidget::update));
    }

protected:
    void enterEvent(QEvent *) override { m_hovered = true; update(); }
    void leaveEvent(QEvent *) override { m_hovered = false; update(); }

    void paintEvent(QPaintEvent *) override {
        QPainter pt(this);
        pt.setRenderHint(QPainter::Antialiasing, true);
        const auto &p = Velqi::Theme::instance().palette();

        QColor bg = p.surfaceContainer;
        QColor fg = p.onSurface;
        QColor border = p.outlineVariant;
        if (m_role == Operator)    { bg = p.surfaceContainerHigh; fg = p.onSurface; }
        else if (m_role == Clear)  { bg = p.tertiaryContainer; fg = p.onTertiaryContainer; border = Qt::transparent; }
        else if (m_role == Equals) { bg = p.primary; fg = p.onPrimary; border = Qt::transparent; }
        else if (m_role == Sci)    { bg = p.surfaceContainerLow; fg = p.onSurfaceVariant; }

        if (m_hovered) bg = Velqi::Theme::blend(bg, fg, 0.08);
        if (isDown())  bg = Velqi::Theme::blend(bg, fg, 0.16);

        const qreal rad = (m_role == Sci) ? 9.0 : 13.0;
        if (hasFocus()) border = m_role == Equals ? p.onPrimary : p.primary;
        pt.setPen(border.alpha() > 0 ? QPen(border, 0.8) : Qt::NoPen);
        pt.setBrush(bg);
        pt.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), rad, rad);

        QFont f = Velqi::Theme::instance().font(m_role == Sci ? Velqi::TypeRole::LabelMedium : Velqi::TypeRole::HeadlineMedium);
        f.setWeight(m_role == Digit ? QFont::Normal : QFont::Medium);
        if (m_role != Sci) f.setPixelSize(20);
        pt.setFont(f);
        pt.setPen(fg);
        pt.drawText(rect(), Qt::AlignCenter, text());
    }

private:
    Role m_role;
    bool m_hovered = false;
};

} // namespace

class CalcWindow : public Velqi::Window {
    Q_OBJECT
public:
    CalcWindow()
        : Velqi::Window(QStringLiteral("Calculator"), QStringLiteral("calc"), QSize(412, 600)) {
        auto *sciChip = new Velqi::Chip(QStringLiteral("Scientific"), true, this);
        auto *histChip = new Velqi::Chip(QStringLiteral("History"), true, this);
        headerExtraLayout()->addStretch(1);
        headerExtraLayout()->addWidget(sciChip);
        headerExtraLayout()->addWidget(histChip);

        auto *viewport=new QScrollArea(contentWidget());
        auto *outer=new QVBoxLayout(contentWidget());
        outer->setContentsMargins(0,0,0,0);
        outer->addWidget(viewport);
        viewport->setWidgetResizable(true);
        viewport->setFrameShape(QFrame::NoFrame);
        Velqi::Platform::installTouchScroll(viewport);
        auto *body=new QWidget;
        viewport->setWidget(body);
        auto *root = new QVBoxLayout(body);
        root->setContentsMargins(16, 12, 16, 16);
        root->setSpacing(10);

        auto *disp = new Velqi::Surface(Velqi::Surface::Low, 14, contentWidget());
        disp->setBordered(false);
        auto *dl = new QVBoxLayout(disp);
        dl->setContentsMargins(18, 16, 18, 16);
        dl->setSpacing(4);

        m_exprEdit = new QLineEdit(disp);
        m_exprEdit->setAlignment(Qt::AlignRight);
        m_exprEdit->setFrame(false);
        m_exprEdit->setPlaceholderText(QStringLiteral("0"));
        QFont ef = Velqi::Theme::instance().font(Velqi::TypeRole::TitleLarge);
        ef.setWeight(QFont::Normal);
        m_exprEdit->setFont(ef);
        m_exprEdit->setStyleSheet(QStringLiteral("background: transparent; border: none; padding: 0;"));
        connect(m_exprEdit, &QLineEdit::textChanged, this, &CalcWindow::livePreview);
        connect(m_exprEdit, &QLineEdit::returnPressed, this, &CalcWindow::commitEval);

        m_resultLbl = new QLabel(QStringLiteral("0"), disp);
        m_resultLbl->setWordWrap(true);
        m_resultLbl->setMinimumWidth(0);
        m_resultLbl->setAlignment(Qt::AlignRight);
        QFont rf = Velqi::Theme::instance().font(Velqi::TypeRole::DisplayMedium);
        rf.setPixelSize(42);
        m_resultLbl->setFont(rf);
        m_resultLbl->setStyleSheet(QStringLiteral("background: transparent;"));
        dl->addWidget(m_exprEdit);
        dl->addWidget(m_resultLbl);
        root->addWidget(disp);

        m_history = new QListWidget(contentWidget());
        m_history->setMaximumHeight(110);
        m_history->hide();
        connect(histChip, &QAbstractButton::toggled, m_history, &QWidget::setVisible);
        connect(m_history, &QListWidget::itemClicked, this, [this](QListWidgetItem *it) {
            int eq = it->text().indexOf('=');
            if (eq > 0) m_exprEdit->setText(it->text().left(eq).trimmed());
        });
        root->addWidget(m_history);

        m_sciHost = new QWidget(contentWidget());
        auto *sg = new QGridLayout(m_sciHost);
        sg->setContentsMargins(0, 0, 0, 0);
        sg->setSpacing(6);
        const QStringList sciToks = {"sin(", "cos(", "tan(", "sqrt(", "ln(", "log(", "π", "^"};
        for (int i = 0; i < sciToks.size(); ++i) {
            auto *k = new CalcKey(sciToks[i], CalcKey::Sci, m_sciHost);
            QString tok = sciToks[i];
            connect(k, &QAbstractButton::clicked, this, [this, tok]() { insertTok(tok); });
            sg->addWidget(k, i / 4, i % 4);
        }
        m_sciHost->hide();
        connect(sciChip, &QAbstractButton::toggled, m_sciHost, &QWidget::setVisible);
        root->addWidget(m_sciHost);

        auto *grid = new QGridLayout();
        grid->setSpacing(8);
        struct KeyDef { QString lbl; QString tok; CalcKey::Role role; };
        const QList<KeyDef> keys = {
            {"AC", "AC", CalcKey::Clear}, {"(", "(", CalcKey::Operator}, {")", ")", CalcKey::Operator}, {"÷", "÷", CalcKey::Operator},
            {"7", "7", CalcKey::Digit},   {"8", "8", CalcKey::Digit},    {"9", "9", CalcKey::Digit},    {"×", "×", CalcKey::Operator},
            {"4", "4", CalcKey::Digit},   {"5", "5", CalcKey::Digit},    {"6", "6", CalcKey::Digit},    {"−", "-", CalcKey::Operator},
            {"1", "1", CalcKey::Digit},   {"2", "2", CalcKey::Digit},    {"3", "3", CalcKey::Digit},    {"+", "+", CalcKey::Operator},
            {"0", "0", CalcKey::Digit},   {".", ".", CalcKey::Digit},    {"⌫", "BS", CalcKey::Digit},   {"=", "=", CalcKey::Equals}
        };
        for (int i = 0; i < keys.size(); ++i) {
            auto *k = new CalcKey(keys[i].lbl, keys[i].role, contentWidget());
            QString tok = keys[i].tok;
            connect(k, &QAbstractButton::clicked, this, [this, tok]() { handleKey(tok); });
            grid->addWidget(k, i / 4, i % 4);
        }
        root->addLayout(grid, 1);

        connect(&Velqi::Theme::instance(), &Velqi::Theme::changed, this, &CalcWindow::applyTheme);
        applyTheme();
    }

private:
    void applyTheme() {
        const auto &p = Velqi::Theme::instance().palette();
        m_exprEdit->setStyleSheet(QStringLiteral("background: transparent; border: none; color: %1; padding: 0;").arg(p.onSurfaceVariant.name()));
        m_resultLbl->setStyleSheet(QStringLiteral("background: transparent; color: %1;").arg(p.onSurface.name()));
    }

    void insertTok(const QString &tok) { m_exprEdit->insert(tok); m_exprEdit->setFocus(); }

    void handleKey(const QString &tok) {
        if (tok == QStringLiteral("AC")) { m_exprEdit->clear(); m_resultLbl->setText(QStringLiteral("0")); }
        else if (tok == QStringLiteral("BS")) { m_exprEdit->backspace(); }
        else if (tok == QStringLiteral("=")) { commitEval(); }
        else { insertTok(tok); }
    }

    void livePreview(const QString &expr) {
        if (expr.trimmed().isEmpty()) { m_resultLbl->setText(QStringLiteral("0")); return; }
        try {
            double v = ExprParser(expr).parse();
            m_resultLbl->setText(QString::number(v, 'g', 12));
        } catch (...) {}
    }

    void commitEval() {
        const QString expr = m_exprEdit->text().trimmed();
        if (expr.isEmpty()) return;
        try {
            double v = ExprParser(expr).parse();
            QString res = QString::number(v, 'g', 12);
            m_resultLbl->setText(res);
            m_history->insertItem(0, QStringLiteral("%1  =  %2").arg(expr, res));
            m_exprEdit->setText(res);
        } catch (const std::exception &ex) {
            m_resultLbl->setText(QString::fromUtf8(ex.what()));
        }
    }

    QLineEdit *m_exprEdit = nullptr;
    QLabel *m_resultLbl = nullptr;
    QListWidget *m_history = nullptr;
    QWidget *m_sciHost = nullptr;
};

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("velqi-calc"));
    CalcWindow w;
    w.show();
    return app.exec();
}

#include "main.moc"
