#include "AndroidSetupWizard.h"
#include "VelqiIcon.h"
#include "VelqiIpc.h"
#include "VelqiPerformance.h"
#include "VelqiPlatform.h"
#include "VelqiTheme.h"
#include "VelqiWidgets.h"
#include "VelqiWindow.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QProcess>
#include <QProgressBar>
#include <QSettings>
#include <QStackedWidget>
#include <QVBoxLayout>

static QString runProc(const QString &prog, const QStringList &args = {}, int timeoutMs = 5000) {
    QProcess p;
    p.start(prog, args);
    if (!p.waitForStarted(1500)) return QString();
    p.waitForFinished(timeoutMs);
    return QString::fromUtf8(p.readAllStandardOutput());
}

class SetupWizard : public Velqi::Window {
    Q_OBJECT
public:
    SetupWizard()
        : Velqi::Window(QStringLiteral("Velqi OS Setup"), QStringLiteral("setup"), QSize(760, 560)) {
        auto *root = new QVBoxLayout(contentWidget());
        root->setContentsMargins(28, 18, 28, 20);
        root->setSpacing(14);

        // Step progress header
        auto *progRow = new QHBoxLayout();
        m_stepLabel = new QLabel(contentWidget());
        m_stepLabel->setFont(Velqi::Theme::instance().font(Velqi::TypeRole::LabelLarge));
        m_progress = new QProgressBar(contentWidget());
        m_progress->setRange(1, 9);
        m_progress->setValue(1);
        m_progress->setTextVisible(false);
        m_progress->setFixedHeight(6);
        progRow->addWidget(m_stepLabel);
        progRow->addSpacing(12);
        progRow->addWidget(m_progress, 1);
        root->addLayout(progRow);

        m_stack = new QStackedWidget(contentWidget());
        root->addWidget(m_stack, 1);

        buildStep1Welcome();
        buildStep2Language();
        buildStep3Keyboard();
        buildStep4Network();
        buildStep5Account();
        buildStep6Appearance();
        buildStep7Performance();
        buildStep8Apps();
        buildStep9Finish();

        // Bottom navigation bar
        auto *nav = new QHBoxLayout();
        m_backBtn = new Velqi::Button(QStringLiteral("Back"), Velqi::Button::Outlined, contentWidget());
        m_skipBtn = new Velqi::Button(QStringLiteral("Continue Offline"), Velqi::Button::Text, contentWidget());
        m_skipBtn->hide();
        m_nextBtn = new Velqi::Button(QStringLiteral("Get Started"), Velqi::Button::Filled, contentWidget());
        nav->addWidget(m_backBtn);
        nav->addStretch(1);
        nav->addWidget(m_skipBtn);
        nav->addWidget(m_nextBtn);
        root->addLayout(nav);

        connect(m_backBtn, &QAbstractButton::clicked, this, [this]() { goTo(m_stack->currentIndex() - 1); });
        connect(m_skipBtn, &QAbstractButton::clicked, this, [this]() { goTo(m_stack->currentIndex() + 1); });
        connect(m_nextBtn, &QAbstractButton::clicked, this, &SetupWizard::onNext);

        goTo(0);
    }

private:
    QWidget *makeStepPage(const QString &title, const QString &desc, QVBoxLayout **outLay) {
        auto *w = new QWidget(m_stack);
        auto *l = new QVBoxLayout(w);
        l->setContentsMargins(6, 6, 6, 6);
        l->setSpacing(12);
        auto *t = new QLabel(title, w);
        t->setFont(Velqi::Theme::instance().font(Velqi::TypeRole::HeadlineLarge));
        auto *d = new QLabel(desc, w);
        d->setWordWrap(true);
        d->setFont(Velqi::Theme::instance().font(Velqi::TypeRole::BodyMedium));
        auto paint = [t, d]() {
            const auto &p = Velqi::Theme::instance().palette();
            t->setStyleSheet(QStringLiteral("color: %1; background: transparent;").arg(p.onSurface.name()));
            d->setStyleSheet(QStringLiteral("color: %1; background: transparent;").arg(p.onSurfaceVariant.name()));
        };
        connect(&Velqi::Theme::instance(), &Velqi::Theme::changed, w, paint);
        paint();
        l->addWidget(t);
        l->addWidget(d);
        l->addSpacing(4);
        *outLay = l;
        m_stack->addWidget(w);
        return w;
    }

    void buildStep1Welcome() {
        auto *w = new QWidget(m_stack);
        auto *l = new QVBoxLayout(w);
        l->setAlignment(Qt::AlignCenter);
        l->setSpacing(14);
        auto *logo = new QLabel(w);
        logo->setAlignment(Qt::AlignCenter);
        logo->setPixmap(Velqi::Icon::appPixmap(QStringLiteral("velqi"), 72));
        auto *title = new QLabel(QStringLiteral("Welcome to Velqi OS 0.2.1"), w);
        title->setAlignment(Qt::AlignCenter);
        title->setFont(Velqi::Theme::instance().font(Velqi::TypeRole::DisplayMedium));
        auto *sub = new QLabel(QStringLiteral(
            "Let's configure your language, keyboard, account, theme, and performance profile.\n"
            "Setup works completely offline — no account or internet connection is required."), w);
        sub->setAlignment(Qt::AlignCenter);
        sub->setWordWrap(true);
        sub->setFont(Velqi::Theme::instance().font(Velqi::TypeRole::BodyLarge));
        l->addStretch(1);
        l->addWidget(logo);
        l->addWidget(title);
        l->addWidget(sub);
        l->addStretch(2);
        m_stack->addWidget(w);
    }

    void buildStep2Language() {
        QVBoxLayout *l = nullptr;
        QWidget *w = makeStepPage(QStringLiteral("Language & Region"),
                                  QStringLiteral("Choose your preferred system locale and time zone."), &l);
        m_localeCombo = new QComboBox(w);
        const QString locs = runProc(QStringLiteral("locale"), {QStringLiteral("-a")});
        for (const QString &ln : locs.split('\n', Qt::SkipEmptyParts)) {
            if (ln.contains(QLatin1String("utf8"), Qt::CaseInsensitive) || ln.contains(QLatin1String("UTF-8"), Qt::CaseInsensitive))
                m_localeCombo->addItem(ln.trimmed());
        }
        if (m_localeCombo->count() == 0) m_localeCombo->addItems({QStringLiteral("en_US.UTF-8"), QStringLiteral("C.UTF-8")});
        m_tzCombo = new QComboBox(w);
        m_tzCombo->addItems({QStringLiteral("UTC"), QStringLiteral("Europe/Bucharest"), QStringLiteral("Europe/London"),
                             QStringLiteral("Europe/Berlin"), QStringLiteral("America/New_York"), QStringLiteral("America/Chicago"),
                             QStringLiteral("America/Los_Angeles"), QStringLiteral("Asia/Tokyo"), QStringLiteral("Australia/Sydney")});

        auto *r1 = new Velqi::PreferenceRow(QStringLiteral("globe"), QStringLiteral("System language / locale"),
                                            QStringLiteral("Saved to /etc/default/locale"), Velqi::PreferenceRow::Top, w);
        r1->setTrailingWidget(m_localeCombo);
        auto *r2 = new Velqi::PreferenceRow(QStringLiteral("calendar"), QStringLiteral("Time zone"),
                                            QStringLiteral("Saved to /etc/localtime and /etc/timezone"), Velqi::PreferenceRow::Bottom, w);
        r2->setTrailingWidget(m_tzCombo);
        l->addWidget(r1);
        l->addWidget(r2);
        l->addStretch(1);
    }

    void buildStep3Keyboard() {
        QVBoxLayout *l = nullptr;
        QWidget *w = makeStepPage(QStringLiteral("Keyboard Layout"),
                                  QStringLiteral("Select your keyboard map and test typing below."), &l);
        m_kbCombo = new QComboBox(w);
        const QList<QPair<QString, QString>> maps = {
            {QStringLiteral("us"), QStringLiteral("English (US)")},
            {QStringLiteral("gb"), QStringLiteral("English (UK)")},
            {QStringLiteral("de"), QStringLiteral("German (DE)")},
            {QStringLiteral("fr"), QStringLiteral("French (FR)")},
            {QStringLiteral("es"), QStringLiteral("Spanish (ES)")},
            {QStringLiteral("ro"), QStringLiteral("Romanian (RO)")},
            {QStringLiteral("it"), QStringLiteral("Italian (IT)")},
            {QStringLiteral("pt"), QStringLiteral("Portuguese (PT)")}
        };
        for (const auto &m : maps) m_kbCombo->addItem(m.second, m.first);
        connect(m_kbCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), w, [this](int) {
            QProcess::startDetached(QStringLiteral("setxkbmap"), {m_kbCombo->currentData().toString()});
        });

        auto *r1 = new Velqi::PreferenceRow(QStringLiteral("keyboard"), QStringLiteral("Keyboard layout"),
                                            QStringLiteral("Applied immediately and persisted for future sessions"), Velqi::PreferenceRow::Single, w);
        r1->setTrailingWidget(m_kbCombo);
        auto *testEdit = new QLineEdit(w);
        testEdit->setPlaceholderText(QStringLiteral("Type here to test your keyboard layout..."));
        l->addWidget(r1);
        l->addWidget(testEdit);
        l->addStretch(1);
    }

    void buildStep4Network() {
        QVBoxLayout *l = nullptr;
        QWidget *w = makeStepPage(QStringLiteral("Connect to a Network"),
                                  QStringLiteral("Optional — connect via Ethernet or Wi-Fi, or continue offline."), &l);
        m_netStatus = new QLabel(QStringLiteral("Checking network connections..."), w);
        m_netStatus->setWordWrap(true);
        m_wifiList = new QListWidget(w);
        m_wifiList->setMaximumHeight(160);

        auto *btns = new QHBoxLayout();
        auto *refBtn = new Velqi::Button(QStringLiteral("Refresh Status"), Velqi::Button::Outlined, w);
        auto *scanBtn = new Velqi::Button(QStringLiteral("Scan Wi-Fi"), Velqi::Button::Outlined, w);
        auto *connBtn = new Velqi::Button(QStringLiteral("Connect Selected"), Velqi::Button::Tonal, w);
        btns->addWidget(refBtn);
        btns->addWidget(scanBtn);
        btns->addWidget(connBtn);
        btns->addStretch(1);

        auto refreshNet = [this, scanBtn, connBtn]() {
            const QJsonObject obj = QJsonDocument::fromJson(runProc(QStringLiteral("velqi-netmgr"), {QStringLiteral("status-json")}).toUtf8()).object();
            const QString wif = obj.value(QStringLiteral("wifi_iface")).toString();
            QStringList ups;
            m_online = false;
            for (const QJsonValue &v : obj.value(QStringLiteral("interfaces")).toArray()) {
                const QJsonObject o = v.toObject();
                const QString ip = o.value(QStringLiteral("ip4")).toString();
                if (!ip.isEmpty()) {
                    m_online = true;
                    ups.append(QStringLiteral("%1 (%2)").arg(o.value(QStringLiteral("name")).toString(), ip));
                }
            }
            m_netStatus->setText(m_online
                ? QStringLiteral("Connected: ") + ups.join(QStringLiteral(", "))
                : (wif.isEmpty()
                    ? QStringLiteral("Offline — no active Ethernet lease and no Wi-Fi adapter detected. You can continue offline.")
                    : QStringLiteral("Wi-Fi adapter %1 ready. Scan for a network or continue offline.").arg(wif)));
            scanBtn->setEnabled(!wif.isEmpty());
            connBtn->setEnabled(!wif.isEmpty());
        };
        connect(refBtn, &QAbstractButton::clicked, w, refreshNet);
        connect(scanBtn, &QAbstractButton::clicked, w, [this]() {
            m_wifiList->clear();
            const QJsonArray arr = QJsonDocument::fromJson(runProc(QStringLiteral("velqi-netmgr"), {QStringLiteral("wifi-scan")}, 10000).toUtf8()).array();
            for (const QJsonValue &v : arr) {
                const QJsonObject o = v.toObject();
                auto *it = new QListWidgetItem(QStringLiteral("%1  (%2% · %3)")
                    .arg(o.value(QStringLiteral("ssid")).toString()).arg(o.value(QStringLiteral("signal")).toInt())
                    .arg(o.value(QStringLiteral("security")).toString()));
                it->setData(Qt::UserRole, o.value(QStringLiteral("ssid")).toString());
                m_wifiList->addItem(it);
            }
        });
        connect(connBtn, &QAbstractButton::clicked, w, [this, refreshNet]() {
            auto *it = m_wifiList->currentItem();
            if (!it) return;
            const QString ssid = it->data(Qt::UserRole).toString();
            bool ok = false;
            const QString pass = QInputDialog::getText(this, QStringLiteral("Wi-Fi Password"),
                                                       QStringLiteral("Password for %1:").arg(ssid), QLineEdit::Password, QString(), &ok);
            if (!ok) return;
            runProc(QStringLiteral("velqi-netmgr"), {QStringLiteral("wifi-connect"), ssid, pass}, 20000);
            refreshNet();
        });

        l->addWidget(m_netStatus);
        l->addWidget(m_wifiList);
        l->addLayout(btns);
        l->addStretch(1);
        refreshNet();
    }

    void buildStep5Account() {
        QVBoxLayout *l = nullptr;
        QWidget *w = makeStepPage(QStringLiteral("User Account & Password"),
                                  QStringLiteral("Create a personal account or set a password for this device."), &l);
        m_userEdit = new QLineEdit(w);
        m_userEdit->setPlaceholderText(QStringLiteral("Username (leave blank to keep current user)"));
        m_passEdit = new QLineEdit(w);
        m_passEdit->setEchoMode(QLineEdit::Password);
        m_passEdit->setPlaceholderText(QStringLiteral("Password (optional)"));
        m_passConfirm = new QLineEdit(w);
        m_passConfirm->setEchoMode(QLineEdit::Password);
        m_passConfirm->setPlaceholderText(QStringLiteral("Confirm password"));
        m_hostEdit = new QLineEdit(QStringLiteral("velqi"), w);
        m_hostEdit->setPlaceholderText(QStringLiteral("Device hostname"));
        m_acctErr = new QLabel(w);

        l->addWidget(new QLabel(QStringLiteral("Username"), w));
        l->addWidget(m_userEdit);
        l->addWidget(new QLabel(QStringLiteral("Password"), w));
        l->addWidget(m_passEdit);
        l->addWidget(m_passConfirm);
        l->addWidget(new QLabel(QStringLiteral("Hostname"), w));
        l->addWidget(m_hostEdit);
        l->addWidget(m_acctErr);
        l->addStretch(1);
    }

    void buildStep6Appearance() {
        QVBoxLayout *l = nullptr;
        QWidget *w = makeStepPage(QStringLiteral("Appearance"),
                                  QStringLiteral("Choose your preferred theme and accent color."), &l);
        auto *modeSeg = new Velqi::SegmentedControl({QStringLiteral("Dark"), QStringLiteral("Light")}, w);
        modeSeg->setFixedSize(160, 32);
        modeSeg->setCurrentIndex(Velqi::Theme::instance().isDark() ? 0 : 1);
        connect(modeSeg, &Velqi::SegmentedControl::currentChanged, w, [](int idx) {
            Velqi::Theme::instance().setDark(idx == 0, true);
        });
        auto *r1 = new Velqi::PreferenceRow(QStringLiteral("moon"), QStringLiteral("Theme mode"),
                                            QStringLiteral("Changes apply live across the desktop"), Velqi::PreferenceRow::Top, w);
        r1->setTrailingWidget(modeSeg);

        auto *dynSw = new Velqi::Switch(w);
        dynSw->setChecked(Velqi::Theme::instance().isDynamicColor());
        connect(dynSw, &Velqi::Switch::toggled, w, [](bool on) {
            Velqi::Theme::instance().setDynamicColor(on, true);
        });
        auto *r2 = new Velqi::PreferenceRow(QStringLiteral("palette"), QStringLiteral("Dynamic wallpaper color"),
                                            QStringLiteral("Adapt accents from your wallpaper"), Velqi::PreferenceRow::Bottom, w);
        r2->setTrailingWidget(dynSw);

        auto *accRow = new QHBoxLayout();
        for (const auto &pr : Velqi::Theme::curatedAccents()) {
            auto *btn = new Velqi::Button(pr.name, Velqi::Button::Tonal, w);
            QString hex = pr.hex;
            connect(btn, &QAbstractButton::clicked, w, [hex, dynSw]() {
                dynSw->setChecked(false);
                Velqi::Theme::instance().setSeed(hex, true);
            });
            accRow->addWidget(btn);
        }
        l->addWidget(r1);
        l->addWidget(r2);
        l->addLayout(accRow);
        l->addStretch(1);
    }

    void buildStep7Performance() {
        QVBoxLayout *l = nullptr;
        QWidget *w = makeStepPage(QStringLiteral("Performance Profile"),
                                  QStringLiteral("Velqi OS automatically tunes memory, ZRAM, and animations for your hardware."), &l);
        const auto hw = Velqi::Performance::instance().hardware();
        auto *hwLbl = new QLabel(QStringLiteral("Detected hardware: %1 MiB RAM · %2 CPU core(s) · %3")
            .arg(hw.totalRamMb).arg(hw.cpuCores)
            .arg(hw.isVirtualized ? QStringLiteral("Virtual Machine") : QStringLiteral("Physical PC")), w);
        m_perfCombo = new QComboBox(w);
        m_perfCombo->addItem(QStringLiteral("Automatic (Recommended)"), static_cast<int>(Velqi::PerformanceMode::Automatic));
        m_perfCombo->addItem(QStringLiteral("Ultra Lite (Low RAM / Emulated)"), static_cast<int>(Velqi::PerformanceMode::UltraLite));
        m_perfCombo->addItem(QStringLiteral("Power Saver"), static_cast<int>(Velqi::PerformanceMode::PowerSaver));
        m_perfCombo->addItem(QStringLiteral("Balanced"), static_cast<int>(Velqi::PerformanceMode::Balanced));
        m_perfCombo->addItem(QStringLiteral("Performance"), static_cast<int>(Velqi::PerformanceMode::Performance));
        auto *r1 = new Velqi::PreferenceRow(QStringLiteral("sysmon"), QStringLiteral("Adaptive performance mode"),
                                            QStringLiteral("Can be changed anytime in Settings → Power & Performance"), Velqi::PreferenceRow::Single, w);
        r1->setTrailingWidget(m_perfCombo);
        l->addWidget(hwLbl);
        l->addWidget(r1);
        l->addStretch(1);
    }

    void buildStep8Apps() {
        QVBoxLayout *l = nullptr;
        QWidget *w = makeStepPage(QStringLiteral("Optional Applications"),
                                  QStringLiteral("Velqi OS already includes Firefox ESR, Files, Terminal, Notes, Gallery, and system utilities. Optionally queue extras from Velqi Store when online."), &l);
        const QList<QPair<QString, QString>> optApps = {
            {QStringLiteral("velqi-htop"), QStringLiteral("htop — Interactive terminal process viewer")},
            {QStringLiteral("velqi-fastfetch"), QStringLiteral("Fastfetch — Terminal system information utility")},
            {QStringLiteral("velqi-nano"), QStringLiteral("GNU nano — Terminal text editor")}
        };
        for (const auto &a : optApps) {
            auto *cb = new QCheckBox(a.second, w);
            l->addWidget(cb);
            m_optAppBoxes.append({a.first, cb});
        }
        auto *note = new QLabel(QStringLiteral("If offline, optional packages are skipped and can be installed anytime via Velqi Store."), w);
        note->setWordWrap(true);
        l->addWidget(note);
        l->addStretch(1);
    }

    void buildStep9Finish() {
        QVBoxLayout *l = nullptr;
        QWidget *w = makeStepPage(QStringLiteral("You're Ready to Go"),
                                  QStringLiteral("Your Velqi OS desktop is configured and ready."), &l);
        auto *tips = new QLabel(QStringLiteral(
            "• Press Super or click the Velqi mark to open the Application Launcher.\n"
            "• Use Super + Left / Right / Up to snap or maximize windows.\n"
            "• Open Quick Settings from the bottom-right status cluster for Volume, Display, Dark Mode, and Power.\n"
            "• Visit Settings anytime to manage Wi-Fi, Hardware, Firewall, Users, and Software Updates."), w);
        tips->setWordWrap(true);
        tips->setFont(Velqi::Theme::instance().font(Velqi::TypeRole::BodyLarge));
        l->addWidget(tips);
        l->addStretch(1);
    }

    void goTo(int idx) {
        idx = qBound(0, idx, m_stack->count() - 1);
        m_stack->setCurrentIndex(idx);
        m_progress->setValue(idx + 1);
        m_stepLabel->setText(QStringLiteral("Step %1 of %2").arg(idx + 1).arg(m_stack->count()));
        m_backBtn->setVisible(idx > 0);
        m_skipBtn->setVisible(idx == 3); // Network step offline skip
        if (idx == 0) m_nextBtn->setText(QStringLiteral("Get Started"));
        else if (idx == m_stack->count() - 1) m_nextBtn->setText(QStringLiteral("Start Using Velqi OS"));
        else m_nextBtn->setText(QStringLiteral("Continue"));
    }

    void applyAllAndFinish() {
        // 1. Locale & Timezone
        const QString loc = m_localeCombo->currentText();
        const QString tz = m_tzCombo->currentText();
        QProcess::execute(QStringLiteral("/bin/sh"), {QStringLiteral("-c"),
            QStringLiteral("mkdir -p /etc/default /etc/profile.d && printf 'LANG=%1\\nLC_ALL=%1\\n' > /etc/default/locale && printf 'export LANG=%1\\n' > /etc/profile.d/velqi-locale.sh").arg(loc)});
        if (QFile::exists(QStringLiteral("/usr/share/zoneinfo/") + tz)) {
            QProcess::execute(QStringLiteral("/bin/sh"), {QStringLiteral("-c"),
                QStringLiteral("ln -sf '/usr/share/zoneinfo/%1' /etc/localtime && echo '%1' > /etc/timezone").arg(tz)});
        }

        // 2. Keyboard layout
        const QString kb = m_kbCombo->currentData().toString();
        QDir().mkpath(QDir::homePath() + QStringLiteral("/.config/velqi"));
        {
            QSettings is(QDir::homePath() + QStringLiteral("/.config/velqi/input.conf"), QSettings::IniFormat);
            is.setValue(QStringLiteral("keyboard_layout"), kb);
            is.sync();
        }
        QProcess::startDetached(QStringLiteral("setxkbmap"), {kb});

        // 3. Hostname & User/Password
        const QString host = m_hostEdit->text().trimmed();
        if (!host.isEmpty()) {
            QFile hf(QStringLiteral("/etc/hostname"));
            if (hf.open(QIODevice::WriteOnly | QIODevice::Truncate)) hf.write((host + '\n').toUtf8());
            QProcess::startDetached(QStringLiteral("hostname"), {host});
        }
        const QString uname = m_userEdit->text().trimmed();
        const QString pw = m_passEdit->text();
        if (!uname.isEmpty() && uname != QLatin1String("root")) {
            QProcess::execute(QStringLiteral("useradd"), {QStringLiteral("-m"), QStringLiteral("-s"), QStringLiteral("/bin/bash"), uname});
            if (!pw.isEmpty()) {
                QProcess cp;
                cp.start(QStringLiteral("chpasswd"), QStringList());
                cp.write(QStringLiteral("%1:%2\n").arg(uname, pw).toUtf8());
                cp.closeWriteChannel();
                cp.waitForFinished(3000);
            }
        } else if (!pw.isEmpty()) {
            QProcess cp;
            cp.start(QStringLiteral("chpasswd"), QStringList());
            cp.write(QStringLiteral("root:%1\n").arg(pw).toUtf8());
            cp.closeWriteChannel();
            cp.waitForFinished(3000);
        }

        // 4. Performance mode
        const auto pm = static_cast<Velqi::PerformanceMode>(m_perfCombo->currentData().toInt());
        Velqi::Performance::instance().setMode(pm, true);
        QProcess::startDetached(QStringLiteral("velqi-perf-apply"), {QStringLiteral("--apply")});

        // 5. Optional apps if online
        if (m_online) {
            for (const auto &pair : m_optAppBoxes) {
                if (pair.second->isChecked())
                    QProcess::startDetached(QStringLiteral("velqi-pkg"), {QStringLiteral("install"), pair.first});
            }
        }

        // 6. Persist setup-complete markers so OOBE never re-runs
        QDir().mkpath(QStringLiteral("/var/lib/velqi"));
        QFile f1(QStringLiteral("/var/lib/velqi/setup-complete"));
        if (f1.open(QIODevice::WriteOnly | QIODevice::Truncate)) f1.write("0.2.1\n");
        QFile::remove(QStringLiteral("/var/lib/velqi/needs-setup"));
        QFile f2(QDir::homePath() + QStringLiteral("/.config/velqi/setup-done"));
        if (f2.open(QIODevice::WriteOnly | QIODevice::Truncate)) f2.write("0.2.1\n");

        Velqi::Ipc::notifyDesktopChanged();
        close();
    }

    void onNext() {
        const int cur = m_stack->currentIndex();
        if (cur == 4) { // Validate password confirmation
            if (m_passEdit->text() != m_passConfirm->text()) {
                m_acctErr->setText(QStringLiteral("Passwords do not match."));
                return;
            }
            m_acctErr->clear();
        }
        if (cur == m_stack->count() - 1) {
            applyAllAndFinish();
        } else {
            goTo(cur + 1);
        }
    }

    QStackedWidget *m_stack = nullptr;
    QLabel *m_stepLabel = nullptr;
    QProgressBar *m_progress = nullptr;
    Velqi::Button *m_backBtn = nullptr;
    Velqi::Button *m_skipBtn = nullptr;
    Velqi::Button *m_nextBtn = nullptr;

    QComboBox *m_localeCombo = nullptr;
    QComboBox *m_tzCombo = nullptr;
    QComboBox *m_kbCombo = nullptr;
    QLabel *m_netStatus = nullptr;
    QListWidget *m_wifiList = nullptr;
    bool m_online = false;
    QLineEdit *m_userEdit = nullptr;
    QLineEdit *m_passEdit = nullptr;
    QLineEdit *m_passConfirm = nullptr;
    QLineEdit *m_hostEdit = nullptr;
    QLabel *m_acctErr = nullptr;
    QComboBox *m_perfCombo = nullptr;
    QList<QPair<QString, QCheckBox *>> m_optAppBoxes;
};

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("velqi-setup"));
    bool force = false;
    bool forceAndroid = false;
    for (int i = 1; i < argc; ++i) {
        const QString a = QString::fromUtf8(argv[i]);
        if (a == QLatin1String("--force")) force = true;
        else if (a == QLatin1String("--android")) forceAndroid = true;
    }
    const bool androidMode = forceAndroid || Velqi::Platform::instance().isAndroid();
    if (!force && (QFile::exists(QStringLiteral("/var/lib/velqi/setup-complete")) ||
                   QFile::exists(QDir::homePath() + QStringLiteral("/.config/velqi/setup-done")))) {
        return 0;
    }
    Velqi::Theme::instance().applyToApplication();
    if (androidMode) {
        AndroidSetupWizard wiz;
        wiz.show();
        return app.exec();
    }
    SetupWizard wiz;
    wiz.show();
    return app.exec();
}

#include "main.moc"
