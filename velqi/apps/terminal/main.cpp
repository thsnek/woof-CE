#include <QComboBox>
#include <QGridLayout>
#include "VelqiPlatform.h"
#include "VelqiTheme.h"
#include "VelqiWidgets.h"
#include "VelqiWindow.h"

#include <QApplication>
#include <QClipboard>
#include <QDir>
#include <QKeyEvent>
#include <QPlainTextEdit>
#include <QScrollBar>
#include <QSocketNotifier>
#include <QStackedWidget>
#include <QTextCharFormat>
#include <QTextCursor>
#include <QVBoxLayout>

#include <cstdlib>
#include <pty.h>
#include <signal.h>
#include <sys/ioctl.h>
#include <sys/wait.h>
#include <unistd.h>

class PtyTerminalPane : public QPlainTextEdit {
    Q_OBJECT
public:
    explicit PtyTerminalPane(const QString &workDir, QWidget *parent = nullptr)
        : QPlainTextEdit(parent) {
        setFrameShape(QFrame::NoFrame);
        setUndoRedoEnabled(false);
        setLineWrapMode(QPlainTextEdit::WidgetWidth);
        setMaximumBlockCount(4000);
        setFont(Velqi::Theme::instance().font(Velqi::TypeRole::Mono));
        setStyleSheet(QStringLiteral(
            "QPlainTextEdit { background: #121316; color: #E4E7EC; border: none; padding: 12px 14px; "
            "selection-background-color: #34443B; selection-color: #FFFFFF; }"
        ));
        spawnShell(workDir);
    }

    ~PtyTerminalPane() override {
        if (m_notifier) m_notifier->setEnabled(false);
        if (m_masterFd >= 0) ::close(m_masterFd);
        if (m_childPid > 0) { ::kill(m_childPid, SIGHUP); ::waitpid(m_childPid, nullptr, WNOHANG); }
    }

    void writeBytes(const QByteArray &data) {
        if (m_masterFd >= 0 && !data.isEmpty())
            (void)::write(m_masterFd, data.constData(), size_t(data.size()));
    }

    void adjustFont(int delta) {
        QFont f = font();
        f.setPixelSize(qBound(10, f.pixelSize() + delta, 24));
        setFont(f);
        syncPtySize();
    }

signals:
    void sessionExited();

protected:
    void resizeEvent(QResizeEvent *e) override { QPlainTextEdit::resizeEvent(e); syncPtySize(); }

    void keyPressEvent(QKeyEvent *e) override {
        if (e->modifiers() == (Qt::ControlModifier | Qt::ShiftModifier)) {
            if (e->key() == Qt::Key_C) { copy(); return; }
            if (e->key() == Qt::Key_V) { writeBytes(QApplication::clipboard()->text().toUtf8()); return; }
        }
        QByteArray seq;
        if (e->modifiers() == Qt::ControlModifier && e->key() >= Qt::Key_A && e->key() <= Qt::Key_Z) {
            seq.append(char(e->key() - Qt::Key_A + 1));
        } else {
            switch (e->key()) {
                case Qt::Key_Return:
                case Qt::Key_Enter:     seq = "\r"; break;
                case Qt::Key_Backspace: seq = "\x7f"; break;
                case Qt::Key_Tab:       seq = "\t"; break;
                case Qt::Key_Escape:    seq = "\x1b"; break;
                case Qt::Key_Up:        seq = "\x1b[A"; break;
                case Qt::Key_Down:      seq = "\x1b[B"; break;
                case Qt::Key_Right:     seq = "\x1b[C"; break;
                case Qt::Key_Left:      seq = "\x1b[D"; break;
                case Qt::Key_Home:      seq = "\x1b[H"; break;
                case Qt::Key_End:       seq = "\x1b[F"; break;
                case Qt::Key_Delete:    seq = "\x1b[3~"; break;
                default:                seq = e->text().toUtf8(); break;
            }
        }
        if (!seq.isEmpty()) writeBytes(seq);
    }

private:
    void spawnShell(const QString &workDir) {
        struct winsize ws{};
        ws.ws_row = 24; ws.ws_col = 86;
        m_childPid = ::forkpty(&m_masterFd, nullptr, nullptr, &ws);
        if (m_childPid == 0) {
            if (!workDir.isEmpty()) (void)::chdir(workDir.toUtf8().constData());
            ::setenv("TERM", "xterm-256color", 1);
            ::setenv("COLORTERM", "truecolor", 1);
            const char *shell = ::getenv("SHELL");
            if (!shell || ::access(shell, X_OK) != 0) {
                const char *pfx = ::getenv("PREFIX");
                static char termuxBash[512];
                if (pfx && *pfx) {
                    snprintf(termuxBash, sizeof(termuxBash), "%s/bin/bash", pfx);
                    if (::access(termuxBash, X_OK) == 0) shell = termuxBash;
                }
            }
            if (!shell || ::access(shell, X_OK) != 0)
                shell = (::access("/bin/bash", X_OK) == 0) ? "/bin/bash" : "/bin/sh";
            ::execl(shell, shell, "-i", static_cast<char *>(nullptr));
            ::_exit(127);
        }
        m_notifier = new QSocketNotifier(m_masterFd, QSocketNotifier::Read, this);
        connect(m_notifier, &QSocketNotifier::activated, this, &PtyTerminalPane::readPty);
    }

    void syncPtySize() {
        if (m_masterFd < 0) return;
        QFontMetrics fm(font());
        struct winsize ws{};
        ws.ws_col = qMax(20, viewport()->width() / qMax(1, fm.horizontalAdvance('M')));
        ws.ws_row = qMax(6, viewport()->height() / qMax(1, fm.lineSpacing()));
        ::ioctl(m_masterFd, TIOCSWINSZ, &ws);
    }

    void readPty() {
        char buf[4096];
        ssize_t n = ::read(m_masterFd, buf, sizeof(buf));
        if (n <= 0) { m_notifier->setEnabled(false); emit sessionExited(); return; }
        feedData(QByteArray(buf, int(n)));
    }

    void applySgr(const QString &params) {
        static const QColor kColors[8] = {
            QColor("#1A1C20"), QColor("#D4746A"), QColor("#74B58C"), QColor("#D2AA67"),
            QColor("#739EC8"), QColor("#A68FD2"), QColor("#6BB0B5"), QColor("#E4E7EC")
        };
        for (const QString &tok : params.split(';')) {
            int code = tok.isEmpty() ? 0 : tok.toInt();
            if (code == 0) { m_fmt = QTextCharFormat(); m_fmt.setForeground(QColor("#E4E7EC")); }
            else if (code == 1) m_fmt.setFontWeight(QFont::DemiBold);
            else if (code >= 30 && code <= 37) m_fmt.setForeground(kColors[code - 30]);
            else if (code >= 90 && code <= 97) m_fmt.setForeground(kColors[code - 90].lighter(115));
            else if (code == 39) m_fmt.setForeground(QColor("#E4E7EC"));
        }
    }

    void feedData(const QByteArray &data) {
        QTextCursor cur = textCursor();
        cur.movePosition(QTextCursor::End);
        cur.beginEditBlock();
        QString pending;
        pending.reserve(256);
        auto flushPending = [&]() {
            if (!pending.isEmpty()) {
                cur.insertText(pending, m_fmt);
                pending.clear();
            }
        };
        for (int i = 0; i < data.size(); ++i) {
            unsigned char ch = static_cast<unsigned char>(data[i]);
            if (m_state == Normal) {
                if (ch == 0x1b) { flushPending(); m_state = Esc; m_escBuf.clear(); }
                else if (ch == '\r') {}
                else if (ch == '\b' || ch == 0x7f) { flushPending(); if (!cur.atBlockStart()) cur.deletePreviousChar(); }
                else if (ch == '\a') {}
                else if (ch == '\n') { flushPending(); cur.insertBlock(); }
                else if (ch >= 0x20 || ch == '\t') { pending.append(QChar(ch)); }
            } else if (m_state == Esc) {
                if (ch == '[') { m_state = Csi; m_escBuf.clear(); }
                else if (ch == ']') { m_state = Osc; m_escBuf.clear(); }
                else { m_state = Normal; }
            } else if (m_state == Csi) {
                if (ch >= 0x40 && ch <= 0x7e) {
                    if (ch == 'm') applySgr(QString::fromLatin1(m_escBuf));
                    else if (ch == 'J' && (m_escBuf == "2" || m_escBuf == "3")) { clear(); cur = textCursor(); }
                    else if (ch == 'K') { cur.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor); cur.removeSelectedText(); }
                    m_state = Normal;
                } else { m_escBuf.append(char(ch)); }
            } else if (m_state == Osc) {
                if (ch == '\a' || ch == '\\') m_state = Normal;
            }
        }
        flushPending();
        cur.endEditBlock();
        setTextCursor(cur);
        verticalScrollBar()->setValue(verticalScrollBar()->maximum());
    }

    enum ParseState { Normal, Esc, Csi, Osc };
    ParseState m_state = Normal;
    QByteArray m_escBuf;
    QTextCharFormat m_fmt;
    int m_masterFd = -1;
    pid_t m_childPid = -1;
    QSocketNotifier *m_notifier = nullptr;
};

class TerminalWindow : public Velqi::Window {
    Q_OBJECT
public:
    explicit TerminalWindow(const QString &workDir)
        : Velqi::Window(QStringLiteral("Terminal"), QStringLiteral("terminal"), QSize(820, 520)),
          m_workDir(workDir) {
        setHeaderVisibleTitle(Velqi::Platform::instance().isAndroid());

        m_tabsLay = new QHBoxLayout();
        m_tabsLay->setContentsMargins(0, 0, 0, 0);
        m_tabsLay->setSpacing(5);

        auto *newTabBtn = new Velqi::IconButton(QStringLiteral("plus"), 28, 15, Velqi::IconButton::Tonal, this);
        newTabBtn->setToolTip(QStringLiteral("New tab"));
        connect(newTabBtn, &QAbstractButton::clicked, this, [this]() { addTab(m_workDir); });

        auto *zoomOut = new Velqi::IconButton(QStringLiteral("zoom-out"), 28, 15, Velqi::IconButton::Standard, this);
        auto *zoomIn  = new Velqi::IconButton(QStringLiteral("zoom-in"), 28, 15, Velqi::IconButton::Standard, this);
        auto *pasteBtn = new Velqi::Button(QStringLiteral("Paste"), Velqi::Button::Text, this);
        pasteBtn->setMinimumHeight(28);
        connect(zoomOut, &QAbstractButton::clicked, this, [this]() { if (auto *p = currentPane()) p->adjustFont(-1); });
        connect(zoomIn, &QAbstractButton::clicked, this, [this]() { if (auto *p = currentPane()) p->adjustFont(+1); });
        connect(pasteBtn, &QAbstractButton::clicked, this, [this]() {
            if (auto *p = currentPane()) p->writeBytes(QApplication::clipboard()->text().toUtf8());
        });

        m_sessions=new QComboBox(this);
        m_sessions->setAccessibleName("Terminal sessions");
        m_sessions->setMaximumWidth(160);
        connect(m_sessions,QOverload<int>::of(&QComboBox::activated),this,[this](int i){selectTab(i);});
        headerExtraLayout()->addWidget(m_sessions);
        headerExtraLayout()->addLayout(m_tabsLay);
        headerExtraLayout()->addWidget(newTabBtn);
        headerExtraLayout()->addStretch(1);
        headerExtraLayout()->addWidget(zoomOut);
        headerExtraLayout()->addWidget(zoomIn);
        headerExtraLayout()->addWidget(pasteBtn);

        auto *lay = new QVBoxLayout(contentWidget());
        lay->setContentsMargins(0, 0, 0, 0);
        lay->setSpacing(0);
        m_stack = new QStackedWidget(contentWidget());
        lay->addWidget(m_stack, 1);

        // Touch-mode extra key bar (Esc, Tab, Ctrl+C, Ctrl+D, Arrows) for Android/touchscreen use
        m_touchBar = new Velqi::Surface(Velqi::Surface::Low, 0, contentWidget());
        auto *tbl = new QGridLayout(m_touchBar);
        tbl->setContentsMargins(8, 4, 8, 4);
        tbl->setSpacing(6);
        const QList<QPair<QString, QByteArray>> keys = {
            {QStringLiteral("Esc"), "\x1b"}, {QStringLiteral("Tab"), "\t"},
            {QStringLiteral("Ctrl+C"), "\x03"}, {QStringLiteral("Ctrl+D"), "\x04"},
            {QStringLiteral("←"), "\x1b[D"}, {QStringLiteral("↑"), "\x1b[A"},
            {QStringLiteral("↓"), "\x1b[B"}, {QStringLiteral("→"), "\x1b[C"}
        };
        for (const auto &kv : keys) {
            auto *kb = new Velqi::Button(kv.first, Velqi::Button::Tonal, m_touchBar);
            kb->setFocusPolicy(Qt::NoFocus);
            const QByteArray seq = kv.second;
            connect(kb, &QAbstractButton::clicked, this, [this, seq]() {
                if (auto *p = currentPane()) { p->writeBytes(seq); p->setFocus(); }
            });
            const int i=tbl->count();
            tbl->addWidget(kb,i/4,i%4);
        }

        m_touchBar->setVisible(!Velqi::Platform::instance().isStandaloneApk() && Velqi::Platform::instance().isTouchMode());
        connect(&Velqi::Platform::instance(), &Velqi::Platform::inputModeChanged, this, [this](Velqi::InputMode m) {
            m_touchBar->setVisible(!Velqi::Platform::instance().isStandaloneApk() && m == Velqi::InputMode::Touch);
        });
        lay->addWidget(m_touchBar);

        addTab(workDir);
    }

private:
    PtyTerminalPane *currentPane() const {
        return qobject_cast<PtyTerminalPane *>(m_stack->currentWidget());
    }

    void addTab(const QString &dir) {
        auto *pane = new PtyTerminalPane(dir, m_stack);
        const int idx = m_stack->addWidget(pane);
        auto *btn = new Velqi::Button(QStringLiteral("bash %1").arg(++m_tabCounter), Velqi::Button::Tonal, this);
        btn->setMinimumHeight(28);
        m_tabBtns.append(btn);
        m_sessions->addItem(btn->text());
        m_tabsLay->addWidget(btn);

        connect(btn, &QAbstractButton::clicked, this, [this, pane]() {
            int i = m_stack->indexOf(pane);
            if (i >= 0) selectTab(i);
        });
        connect(pane, &PtyTerminalPane::sessionExited, this, [this, pane, btn]() {
            int i = m_stack->indexOf(pane);
            if (i >= 0) {
                m_stack->removeWidget(pane);
                pane->deleteLater();
                m_tabBtns.removeAll(btn);
                m_sessions->removeItem(i);
                m_tabsLay->removeWidget(btn);
                btn->deleteLater();
                if (m_stack->count() == 0) close();
                else selectTab(qMin(i, m_stack->count() - 1));
            }
        });
        selectTab(idx);
    }

    QComboBox *m_sessions=nullptr;
    void layoutTabs() {
        if(!m_sessions) return;
        const bool compact=m_tabBtns.size()*110+230>width();
        m_sessions->setVisible(compact);
        for(auto *tab:m_tabBtns) tab->setVisible(!compact);
    }
    void resizeEvent(QResizeEvent *event) override {
        Velqi::Window::resizeEvent(event);
        layoutTabs();
    }
    void selectTab(int idx) {
        layoutTabs();
        m_sessions->setCurrentIndex(idx);
        m_stack->setCurrentIndex(idx);
        for (int i = 0; i < m_tabBtns.size(); ++i)
            m_tabBtns[i]->setStyleRole(i == idx ? Velqi::Button::Filled : Velqi::Button::Tonal);
        if (auto *p = currentPane()) p->setFocus();
    }

    QString m_workDir;
    QHBoxLayout *m_tabsLay = nullptr;
    QStackedWidget *m_stack = nullptr;
    Velqi::Surface *m_touchBar = nullptr;
    QList<Velqi::Button *> m_tabBtns;
    int m_tabCounter = 0;
};

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("velqi-terminal"));
    QString dir = (argc > 1) ? QString::fromUtf8(argv[1]) : QDir::homePath();
    TerminalWindow w(dir);
    w.show();
    return app.exec();
}

#include "main.moc"
