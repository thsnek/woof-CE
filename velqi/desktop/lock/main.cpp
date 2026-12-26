#include "VelqiIcon.h"
#include "VelqiPerformance.h"
#include "VelqiPlatform.h"
#include "VelqiTheme.h"
#include "VelqiWidgets.h"

#include <QApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QHBoxLayout>
#include <QImage>
#include <QImageReader>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QProcess>
#include <QScreen>
#include <QSettings>
#include <QSvgRenderer>
#include <QTimer>
#include <QVBoxLayout>
#include <QWidget>

#if !defined(__ANDROID__)
#include <crypt.h>
#include <shadow.h>
#endif
#include <pwd.h>
#include <unistd.h>

static bool verifySystemPassword(const QString &user, const QString &pass, bool *emptyAllowed) {
    if (emptyAllowed) *emptyAllowed = false;

    if (Velqi::Platform::instance().isAndroid()) {
        QSettings ls(QDir::homePath() + QStringLiteral("/.config/velqi/lock.conf"), QSettings::IniFormat);
        const QString salt = ls.value(QStringLiteral("salt")).toString();
        const QString hash = ls.value(QStringLiteral("sha256")).toString();
        if (hash.isEmpty()) {
            if (emptyAllowed) *emptyAllowed = true;
            return true;
        }
        const QByteArray calc = QCryptographicHash::hash((salt + pass).toUtf8(), QCryptographicHash::Sha256).toHex();
        return QString::fromLatin1(calc) == hash;
    }

#if !defined(__ANDROID__)
    struct spwd *sp = getspnam(user.toUtf8().constData());
    const char *hash = nullptr;
    if (sp && sp->sp_pwdp) {
        hash = sp->sp_pwdp;
    } else {
        struct passwd *pw = getpwnam(user.toUtf8().constData());
        if (pw && pw->pw_passwd) hash = pw->pw_passwd;
    }
    if (!hash || hash[0] == '\0' || strcmp(hash, "!") == 0 || strcmp(hash, "*") == 0 || strcmp(hash, "x") == 0) {
        if (emptyAllowed) *emptyAllowed = true;
        return pass.isEmpty();
    }
    char *res = crypt(pass.toUtf8().constData(), hash);
    return res && strcmp(res, hash) == 0;
#else
    Q_UNUSED(user); Q_UNUSED(pass);
    if (emptyAllowed) *emptyAllowed = true;
    return true;
#endif
}

class LockScreen : public QWidget {
    Q_OBJECT
public:
    explicit LockScreen(const QString &mode)
        : QWidget(nullptr, Qt::Window | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint),
          m_mode(mode) {
        auto &t = Velqi::Theme::instance();
        const auto &p = t.palette();
        t.applyToApplication();

        if (QScreen *scr = QApplication::primaryScreen()) {
            setGeometry(scr->geometry());
            connect(scr, &QScreen::geometryChanged, this, [this](const QRect &g) { setGeometry(g); update(); });
        } else {
            resize(1280, 720);
        }

        struct passwd *pw = getpwuid(getuid());
        m_user = pw ? QString::fromUtf8(pw->pw_name) : qEnvironmentVariable("USER", QStringLiteral("velqi"));

        bool emptyOk = false;
        verifySystemPassword(m_user, QString(), &emptyOk);
        const bool android = Velqi::Platform::instance().isAndroid();

        auto *root = new QVBoxLayout(this);
        root->setContentsMargins(28, 36, 28, 28);
        root->setSpacing(0);

        root->addStretch(2);

        // Prominent Inter Display Clock
        m_clock = new QLabel(this);
        m_clock->setAlignment(Qt::AlignCenter);
        QFont cf = t.font(Velqi::TypeRole::DisplayLarge);
        cf.setPixelSize(width() < 540 ? 60 : 78);
        cf.setWeight(QFont::Medium);
        m_clock->setFont(cf);
        m_clock->setStyleSheet(QStringLiteral("color: #F4F5F7; background: transparent;"));

        m_date = new QLabel(this);
        m_date->setAlignment(Qt::AlignCenter);
        m_date->setFont(t.font(Velqi::TypeRole::TitleMedium));
        m_date->setStyleSheet(QStringLiteral("color: rgba(244,245,247,0.82); background: transparent;"));

        root->addWidget(m_clock);
        root->addSpacing(4);
        root->addWidget(m_date);
        root->addSpacing(36);

        // Minimalist Velqi Mark Emblem
        auto *avatar = new QLabel(this);
        avatar->setFixedSize(64, 64);
        avatar->setAlignment(Qt::AlignCenter);
        avatar->setPixmap(Velqi::Icon::appPixmap(QStringLiteral("velqi"), 34));
        avatar->setStyleSheet(QStringLiteral("background: rgba(24,25,30,0.72); border: 1px solid rgba(255,255,255,0.14); border-radius: 32px;"));
        root->addWidget(avatar, 0, Qt::AlignCenter);
        root->addSpacing(12);

        auto *userLbl = new QLabel(m_user, this);
        userLbl->setAlignment(Qt::AlignCenter);
        userLbl->setFont(t.font(Velqi::TypeRole::TitleLarge));
        userLbl->setStyleSheet(QStringLiteral("color: #F4F5F7; background: transparent;"));
        root->addWidget(userLbl);
        root->addSpacing(22);

        // Open Clean Unlock Input (clamped for portrait phones)
        auto *inputBar = new QWidget(this);
        inputBar->setFixedSize(qMin(312, qMax(240, width() - 56)), Velqi::Platform::instance().isTouchMode() ? 50 : 44);
        inputBar->setStyleSheet(QStringLiteral(
            "QWidget { background: rgba(24,25,30,0.82); border: 1px solid rgba(255,255,255,0.18); border-radius: 11px; }"
        ));
        auto *ilay = new QHBoxLayout(inputBar);
        ilay->setContentsMargins(14, 4, 5, 4);
        ilay->setSpacing(6);

        m_pass = new QLineEdit(inputBar);
        m_pass->setEchoMode(QLineEdit::Password);
        m_pass->setFrame(false);
        m_pass->setPlaceholderText(emptyOk ? QStringLiteral("Tap arrow or press Enter to unlock")
                                           : (android ? QStringLiteral("Enter Velqi session PIN") : QStringLiteral("Enter password")));
        m_pass->setStyleSheet(QStringLiteral("background: transparent; border: none; color: #F4F5F7; font-size: 13px; padding: 0;"));
        connect(m_pass, &QLineEdit::returnPressed, this, &LockScreen::tryUnlock);

        auto *goBtn = new Velqi::IconButton(QStringLiteral("arrow-right"), Velqi::Platform::instance().isTouchMode() ? 40 : 34, 17, Velqi::IconButton::Filled, inputBar);
        connect(goBtn, &QAbstractButton::clicked, this, &LockScreen::tryUnlock);

        ilay->addWidget(m_pass, 1);
        ilay->addWidget(goBtn);
        root->addWidget(inputBar, 0, Qt::AlignCenter);

        root->addSpacing(10);
        m_err = new QLabel(this);
        m_err->setAlignment(Qt::AlignCenter);
        m_err->setStyleSheet(QStringLiteral("color: %1; font-size: 12px; background: transparent;").arg(p.error.name()));
        root->addWidget(m_err);

        root->addStretch(3);

        // Calm bottom row with single unified Power / Session button
        auto *bottom = new QHBoxLayout();
        bottom->setSpacing(8);
        auto *ver = new QLabel(android ? QStringLiteral("Velqi Desktop 0.2.1 · Android") : QStringLiteral("Velqi OS 0.2.1"), this);
        ver->setFont(t.font(Velqi::TypeRole::LabelMedium));
        ver->setStyleSheet(QStringLiteral("color: rgba(244,245,247,0.65); background: transparent;"));

        auto *powerBtn = new Velqi::Button(android ? QStringLiteral("Session") : QStringLiteral("Power"), Velqi::Button::Tonal, this);
        powerBtn->setIconName(QStringLiteral("power"), 15);
        connect(powerBtn, &QAbstractButton::clicked, this, [this]() {
            Velqi::PowerMenuDialog dlg(this);
            if (dlg.exec() == QDialog::Accepted) {
                const auto act = dlg.selectedAction();
                if (act != Velqi::PowerMenuDialog::Lock && act != Velqi::PowerMenuDialog::Cancel)
                    Velqi::PowerMenuDialog::executeAction(act);
            }
        });

        bottom->addWidget(ver);
        bottom->addStretch(1);
        bottom->addWidget(powerBtn);
        root->addLayout(bottom);

        m_timer = new QTimer(this);
        m_timer->setSingleShot(true);
        connect(m_timer, &QTimer::timeout, this, &LockScreen::updateClock);
        updateClock();
        m_pass->setFocus();
    }

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter pt(this);
        const auto &t = Velqi::Theme::instance();
        const QString wp = t.wallpaper().isEmpty() ? Velqi::Theme::defaultWallpaper(true) : t.wallpaper();

        if (m_bg.size() != size()) {
            m_bg = QPixmap(size());
            m_bg.fill(QColor("#141518"));
            if (QFile::exists(wp)) {
                QImageReader reader(wp);
                reader.setAutoTransform(true);
                const QSize orig = reader.size();
                if (orig.isValid())
                    reader.setScaledSize(orig.scaled(size(), Qt::KeepAspectRatioByExpanding));
                QImage img = reader.read();
                if (!img.isNull()) {
                    QPainter bp(&m_bg);
                    const bool smooth = Velqi::Performance::instance().settings().smoothScaling;
                    bp.setRenderHint(QPainter::SmoothPixmapTransform, smooth);
                    if (img.width() < width() || img.height() < height())
                        img = img.scaled(size(), Qt::KeepAspectRatioByExpanding,
                                         smooth ? Qt::SmoothTransformation : Qt::FastTransformation);
                    QPoint off(qMax(0, (img.width() - width()) / 2), qMax(0, (img.height() - height()) / 2));
                    bp.drawImage(0, 0, img, off.x(), off.y(), width(), height());
                }
            }
            // Pre-bake neutral dark scrim once into cached pixmap instead of per-frame alpha fill
            QPainter sp(&m_bg);
            sp.fillRect(m_bg.rect(), QColor(14, 15, 18, 128));
        }
        pt.drawPixmap(0, 0, m_bg);
    }

    void keyPressEvent(QKeyEvent *e) override {
        if (e->key() == Qt::Key_Escape) { m_pass->clear(); m_err->clear(); return; }
        QWidget::keyPressEvent(e);
    }

private:
    void updateClock() {
        const auto now = QDateTime::currentDateTime();
        m_clock->setText(now.toString(QStringLiteral("HH:mm")));
        m_date->setText(now.toString(QStringLiteral("dddd, MMMM d")));
        const int msToNextMin = qMax(1000, (60 - now.time().second()) * 1000 - now.time().msec() + 150);
        if (m_timer) m_timer->start(msToNextMin);
    }

    void tryUnlock() {
        if (verifySystemPassword(m_user, m_pass->text(), nullptr)) {
            qApp->quit();
        } else {
            m_err->setText(QStringLiteral("Incorrect password"));
            m_pass->clear();
            m_pass->setFocus();
        }
    }

    QString m_mode;
    QString m_user;
    QPixmap m_bg;
    QLabel *m_clock = nullptr;
    QLabel *m_date = nullptr;
    QLineEdit *m_pass = nullptr;
    QLabel *m_err = nullptr;
    QTimer *m_timer = nullptr;
};

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("velqi-lock"));
    QString mode = QStringLiteral("lock");
    for (int i = 1; i < argc; ++i) {
        if (QString::fromUtf8(argv[i]) == QStringLiteral("--mode") && i + 1 < argc)
            mode = QString::fromUtf8(argv[++i]);
    }
    LockScreen scr(mode);
    scr.showFullScreen();
    return app.exec();
}

#include "main.moc"
