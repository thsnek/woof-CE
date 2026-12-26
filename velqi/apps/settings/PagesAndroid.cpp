#include <QRegularExpression>
#include <QDateTime>
#include "VelqiIcon.h"
#include <QFontDatabase>
#include <QPlainTextEdit>
#include <QMessageBox>
#include "SettingsWindow.h"
#include "VelqiPlatform.h"

#include <QApplication>
#include <QCryptographicHash>
#include <QComboBox>
#include <QDir>
#include <QFile>
#include <QGridLayout>
#include <QHBoxLayout>
#include <memory>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPointer>
#include <QProcess>
#include <QProgressBar>
#include <QRandomGenerator>
#include <QScreen>
#include <QSettings>
#include <QStorageInfo>
#include <QVBoxLayout>

namespace VelqiSettings {

QWidget *SettingsWindow::buildAndroidInputModePage() {
    QVBoxLayout *l = nullptr;
    QWidget *page = makeScrollPage(m_stack, &l);
    auto &plat = Velqi::Platform::instance();
    l->addWidget(makePageTitle(
        QStringLiteral("Touch & Mouse Input"),
        QStringLiteral("Switch instantly between Touch and Mouse modes without restarting Velqi Desktop."), page));

    // Mode switcher segmented control
    auto *modeSeg = new Velqi::SegmentedControl({QStringLiteral("Mouse Mode"), QStringLiteral("Touch Mode")}, page);
    modeSeg->setCurrentIndex(plat.isTouchMode() ? 1 : 0);
    auto *modeRow = new Velqi::PreferenceRow(
        QStringLiteral("accessibility"), QStringLiteral("Interaction Mode"),
        plat.isTouchMode()
            ? QStringLiteral("Touch Mode — larger targets, kinetic scrolling, long-press menus")
            : QStringLiteral("Mouse Mode — compact desktop density, hover states, right-click & shortcuts"),
        Velqi::PreferenceRow::Top, page);
    modeRow->setTrailingWidget(modeSeg);
    connect(modeSeg, &Velqi::SegmentedControl::currentChanged, this, [modeRow](int idx) {
        const auto m = (idx == 1) ? Velqi::InputMode::Touch : Velqi::InputMode::Mouse;
        Velqi::Platform::instance().setInputMode(m, true);
        modeRow->setSubtitle(idx == 1
            ? QStringLiteral("Touch Mode — larger targets, kinetic scrolling, long-press menus")
            : QStringLiteral("Mouse Mode — compact desktop density, hover states, right-click & shortcuts"));
    });
    connect(&plat, &Velqi::Platform::inputModeChanged, page, [modeSeg](Velqi::InputMode m) {
        modeSeg->setCurrentIndex(m == Velqi::InputMode::Touch ? 1 : 0);
    });
    l->addWidget(modeRow);

    // Auto-detect external input
    auto *autoSw = new Velqi::Switch(page);
    autoSw->setChecked(plat.autoDetectInput());
    auto *autoRow = new Velqi::PreferenceRow(
        QStringLiteral("keyboard"), QStringLiteral("Auto-Detect External Mouse / Keyboard"),
        QStringLiteral("Prefer Mouse Mode automatically when Android exposes an external pointer"),
        Velqi::PreferenceRow::Middle, page);
    autoRow->setTrailingWidget(autoSw);
    connect(autoSw, &QAbstractButton::toggled, this, [](bool on) {
        Velqi::Platform::instance().setAutoDetectInput(on, true);
    });
    l->addWidget(autoRow);

    l->addWidget(new Velqi::SectionHeader("CLIPBOARD",page));
    const bool clipOk = plat.clipboardBridgeAvailable();
    auto *clipBtns = new QWidget(page);
    auto *cbl = new QHBoxLayout(clipBtns);
    cbl->setContentsMargins(0, 0, 0, 0);
    cbl->setSpacing(6);
    auto *pullBtn = new Velqi::Button(QStringLiteral("From Android"), Velqi::Button::Outlined, clipBtns);
    auto *pushBtn = new Velqi::Button(QStringLiteral("To Android"), Velqi::Button::Outlined, clipBtns);
    pullBtn->setEnabled(clipOk);
    pushBtn->setEnabled(clipOk);
    connect(pullBtn, &QAbstractButton::clicked, this, []() { Velqi::Platform::instance().syncClipboardFromAndroid(); });
    connect(pushBtn, &QAbstractButton::clicked, this, []() { Velqi::Platform::instance().syncClipboardToAndroid(); });
    cbl->addWidget(pullBtn);
    cbl->addWidget(pushBtn);
    auto *clipRow = new Velqi::PreferenceRow(
        QStringLiteral("copy"), QStringLiteral("Android Clipboard Sync"),
        clipOk ? QStringLiteral("Termux:API clipboard bridge available (automatic background sync active)")
               : QStringLiteral("Install Termux:API app + 'pkg install termux-api' for bidirectional Android clipboard sync"),
        Velqi::PreferenceRow::Bottom, page);
    clipRow->setTrailingWidget(clipBtns);
    l->addWidget(clipRow);

    // Detected X11 input devices readout (honest xinput inspection)
    l->addSpacing(8);
    l->addWidget(new Velqi::SectionHeader(QStringLiteral("DETECTED X11 INPUT DEVICES"), page));
    const QStringList devs = plat.detectedInputDevices();
    auto *devCard = new Velqi::Surface(Velqi::Surface::Low, 10, page);
    auto *dl = new QVBoxLayout(devCard);
    dl->setContentsMargins(14, 10, 14, 10);
    auto *devLbl = new QLabel(
        devs.isEmpty() ? QStringLiteral("No XInput device list available (xinput not installed or headless session).")
                       : devs.join(QStringLiteral("\n")), devCard);
    devLbl->setWordWrap(true);
    devLbl->setFont(Velqi::Theme::instance().font(Velqi::TypeRole::Mono));
    dl->addWidget(devLbl);
    l->addWidget(devCard);

    l->addStretch(1);
    return page;
}

QWidget *SettingsWindow::buildAndroidDisplayPage() {
    QVBoxLayout *l = nullptr;
    QWidget *page = makeScrollPage(m_stack, &l);
    auto &plat = Velqi::Platform::instance();
    l->addWidget(makePageTitle(
        QStringLiteral("Display & Orientation"),
        QStringLiteral("Responsive display scaling and orientation behavior for Android."), page));

    QString resStr = QStringLiteral("Unknown");
    QString orientStr = QStringLiteral("Landscape");
    if (QScreen *scr = QApplication::primaryScreen()) {
        resStr = QStringLiteral("%1 × %2 px").arg(scr->size().width()).arg(scr->size().height());
        orientStr = (scr->size().height() > scr->size().width()) ? QStringLiteral("Portrait") : QStringLiteral("Landscape");
    }

    auto *infoRow = new Velqi::PreferenceRow(
        QStringLiteral("display"), QStringLiteral("Current display surface"),
        QStringLiteral("%1 · %2 · Dynamic resolution & rotation managed by the host")
            .arg(resStr, orientStr),
        Velqi::PreferenceRow::Top, page);
    l->addWidget(infoRow);

    auto *scaleCombo = new QComboBox(page);
    scaleCombo->addItems({QStringLiteral("100%"), QStringLiteral("115%"), QStringLiteral("125%"),
                          QStringLiteral("140%"), QStringLiteral("150%"), QStringLiteral("175%")});
    const QString curScale = QStringLiteral("%1%").arg(qRound(plat.displayScale() * 100.0));
    if (scaleCombo->findText(curScale) < 0) scaleCombo->addItem(curScale);
    scaleCombo->setCurrentText(curScale);
    connect(scaleCombo, &QComboBox::currentTextChanged, this, [](const QString &txt) {
        QString n = txt; n.remove('%');
        const qreal sc = qBound(0.85, n.toDouble() / 100.0, 2.0);
        Velqi::Platform::instance().setDisplayScale(sc, true);
        Velqi::Theme::instance().setFontScale(qBound(0.85, sc, 1.40), true);
    });
    auto *scaleRow = new Velqi::PreferenceRow(
        QStringLiteral("zoom-in"), QStringLiteral("Interface Scaling"),
        QStringLiteral("Applies live text & control scaling; full Qt HiDPI scale takes effect on next desktop restart"),
        Velqi::PreferenceRow::Middle, page);
    scaleRow->setTrailingWidget(scaleCombo);
    l->addWidget(scaleRow);

    auto *orientSeg = new Velqi::SegmentedControl({QStringLiteral("Auto"), QStringLiteral("Portrait"), QStringLiteral("Landscape")}, page);
    const QString op = plat.orientationPreference();
    orientSeg->setCurrentIndex(op == QLatin1String("portrait") ? 1 : (op == QLatin1String("landscape") ? 2 : 0));
    connect(orientSeg, &Velqi::SegmentedControl::currentChanged, this, [](int idx) {
        const QString p = (idx == 1) ? QStringLiteral("portrait") : (idx == 2 ? QStringLiteral("landscape") : QStringLiteral("auto"));
        Velqi::Platform::instance().setOrientationPreference(p, true);
    });
    auto *orientRow = new Velqi::PreferenceRow(
        QStringLiteral("rotate-right"), QStringLiteral("Layout Orientation Preference"),
        QStringLiteral("Velqi adapts automatically to both portrait and landscape; final screen rotation is controlled by Android"),
        Velqi::PreferenceRow::Bottom, page);
    orientRow->setTrailingWidget(orientSeg);
    l->addWidget(orientRow);

    l->addSpacing(8);
    auto *noteCard = new Velqi::Surface(Velqi::Surface::Low, 10, page);
    auto *nl = new QVBoxLayout(noteCard);
    nl->setContentsMargins(14, 12, 14, 12);
    auto *nlbl = new QLabel(
        QStringLiteral("Managed by Android: Display brightness, refresh rate, auto-rotate lock, and external HDMI/DisplayPort mirroring are controlled by Android System Settings."),
        noteCard);
    nlbl->setWordWrap(true);
    nlbl->setFont(Velqi::Theme::instance().font(Velqi::TypeRole::LabelMedium));
    nl->addWidget(nlbl);
    l->addWidget(noteCard);

    l->addStretch(1);
    return page;
}

QWidget *SettingsWindow::buildAndroidAudioPage() {
    QVBoxLayout *l = nullptr;
    QWidget *page = makeScrollPage(m_stack, &l);
    l->addWidget(makePageTitle(
        QStringLiteral("Audio (PulseAudio / Android)"),
        QStringLiteral("Native Termux PulseAudio output routed through Android OpenSL ES / AAudio and Bluetooth."), page));

    const Velqi::AudioInfo aud = Velqi::Platform::instance().queryAudio();
    auto *statusRow = new Velqi::PreferenceRow(
        QStringLiteral("volume"), QStringLiteral("Active Audio Backend"),
        QStringLiteral("%1 · %2%3%4")
            .arg(aud.backend, aud.sinkDescription,
                 aud.bluetoothActive ? QStringLiteral(" · Bluetooth active") : QString(),
                 aud.micAvailable ? QStringLiteral(" · Microphone available") : QStringLiteral(" · Mic permission controlled by Android")),
        Velqi::PreferenceRow::Top, page);
    l->addWidget(statusRow);

    auto *volWrap = new QWidget(page);
    auto *vl = new QHBoxLayout(volWrap);
    vl->setContentsMargins(0, 0, 0, 0);
    vl->setSpacing(8);
    auto *volSlider = new Velqi::Slider(volWrap);
    volSlider->setRange(0, 100);
    volSlider->setValue(qBound(0, aud.volumePercent, 100));
    volSlider->setFixedWidth(160);
    auto *volLbl = new QLabel(QStringLiteral("%1%").arg(qBound(0, aud.volumePercent, 100)), volWrap);
    volLbl->setFixedWidth(40);
    connect(volSlider, &Velqi::Slider::valueChanged, this, [volLbl](int v) {
        volLbl->setText(QStringLiteral("%1%").arg(v));
        Velqi::Platform::instance().setVolumePercent(v);
    });
    vl->addWidget(volSlider);
    vl->addWidget(volLbl);
    auto *volRow = new Velqi::PreferenceRow(
        QStringLiteral("volume"), QStringLiteral("Session Volume"),
        QStringLiteral("Adjusts PulseAudio sink volume; hardware media volume is controlled by Android buttons"),
        Velqi::PreferenceRow::Middle, page);
    volRow->setTrailingWidget(volWrap);
    l->addWidget(volRow);

    auto *muteSw = new Velqi::Switch(page);
    muteSw->setChecked(aud.muted);
    connect(muteSw, &QAbstractButton::toggled, this, [](bool) { Velqi::Platform::instance().toggleMute(); });
    auto *muteRow = new Velqi::PreferenceRow(
        QStringLiteral("volume-mute"), QStringLiteral("Mute Velqi Audio"),
        QStringLiteral("Mutes desktop audio output without muting Android alarms or calls"),
        Velqi::PreferenceRow::Middle, page);
    muteRow->setTrailingWidget(muteSw);
    l->addWidget(muteRow);

    auto *testBtn = new Velqi::Button(QStringLiteral("Play Test Tone"), Velqi::Button::Tonal, page);
    auto *diagOut = new QPlainTextEdit(page);
    diagOut->setReadOnly(true);
    diagOut->setMaximumHeight(140);
    diagOut->hide();
    connect(testBtn, &QAbstractButton::clicked, this, [diagOut]() {
        const bool ok = Velqi::Platform::instance().playTestSound();
        diagOut->show();
        const QString pinfo = runCmd(QStringLiteral("pactl"), {QStringLiteral("info")}, 2000);
        diagOut->setPlainText((ok ? QStringLiteral("[OK] Test tone dispatched to PulseAudio.\n\n")
                                  : QStringLiteral("[WARN] Could not play test tone — verify PulseAudio is running.\n\n"))
                              + (pinfo.isEmpty() ? QStringLiteral("pactl not available or PulseAudio server unreachable.") : pinfo));
    });
    auto *testRow = new Velqi::PreferenceRow(
        QStringLiteral("wrench"), QStringLiteral("Audio Test & Diagnostics"),
        QStringLiteral("Verify live playback through Termux PulseAudio and inspect sink routing"),
        Velqi::PreferenceRow::Bottom, page);
    testRow->setTrailingWidget(testBtn);
    l->addWidget(testRow);
    l->addWidget(diagOut);

    l->addStretch(1);
    return page;
}

QWidget *SettingsWindow::buildAndroidStoragePage() {
    QVBoxLayout *l = nullptr;
    QWidget *page = makeScrollPage(m_stack, &l);
    auto &plat = Velqi::Platform::instance();
    l->addWidget(makePageTitle(
        QStringLiteral("Android Shared Storage"),
        QStringLiteral("Access Android shared folders safely within Android scoped storage permissions."), page));

    const QStorageInfo homeSt(QDir::homePath());
    auto *homeRow = new Velqi::PreferenceRow(
        QStringLiteral("home"), QStringLiteral("Persistent Velqi Home"),
        QStringLiteral("%1 · %2 available of %3")
            .arg(QDir::homePath(),
                 formatBytes(homeSt.bytesAvailable()),
                 formatBytes(homeSt.bytesTotal())),
        Velqi::PreferenceRow::Top, page);
    l->addWidget(homeRow);

    const bool hasAccess = plat.hasAndroidStorageAccess();
    auto *grantBtn = new Velqi::Button(hasAccess ? QStringLiteral("Open in Files") : QStringLiteral("Grant Storage Access"),
                                       Velqi::Button::Tonal, page);
    connect(grantBtn, &QAbstractButton::clicked, this, [hasAccess]() {
        if (hasAccess) {
            QProcess::startDetached(QStringLiteral("velqi-files"), {Velqi::Platform::instance().androidStorageRoot()});
        } else {
            Velqi::Platform::instance().requestAndroidStorageSetup();
        }
    });
    auto *permRow = new Velqi::PreferenceRow(
        QStringLiteral("folder"), QStringLiteral("Android Storage Permission"),
        hasAccess ? QStringLiteral("Connected at %1 (Scoped storage compliant)").arg(plat.androidStorageRoot())
                  : QStringLiteral("Not connected yet. Run 'termux-setup-storage' in Termux and grant storage permission."),
        Velqi::PreferenceRow::Bottom, page);
    permRow->setTrailingWidget(grantBtn);
    l->addWidget(permRow);

    l->addSpacing(8);
    l->addWidget(new Velqi::SectionHeader(QStringLiteral("DETECTED SHARED FOLDERS"), page));
    const auto folders = plat.androidStorageFolders();
    for (int i = 0; i < folders.size(); ++i) {
        const auto &f = folders[i];
        const auto pos = (folders.size() == 1) ? Velqi::PreferenceRow::Single
                         : (i == 0 ? Velqi::PreferenceRow::Top
                         : (i == folders.size() - 1 ? Velqi::PreferenceRow::Bottom : Velqi::PreferenceRow::Middle));
        auto *row = new Velqi::PreferenceRow(
            f.icon, f.label,
            f.available ? f.path : QStringLiteral("Unavailable until Android storage permission is granted"),
            pos, page);
        auto *badge = new Velqi::StatusBadge(
            f.available ? QStringLiteral("Ready") : QStringLiteral("Unavailable"),
            f.available ? Velqi::StatusBadge::Positive : Velqi::StatusBadge::Neutral, page);
        row->setTrailingWidget(badge);
        l->addWidget(row);
    }

    l->addStretch(1);
    return page;
}

QWidget *SettingsWindow::buildAndroidSessionPage() {
    QVBoxLayout *l = nullptr;
    QWidget *page = makeScrollPage(m_stack, &l);
    l->addWidget(makePageTitle(
        QStringLiteral("Session & Android Controls"),
        QStringLiteral("Manage Velqi session lock, lifecycle actions, and Android-managed hardware settings."), page));

    // Rootless Session Lock PIN
    auto *pinWrap = new QWidget(page);
    auto *pl = new QHBoxLayout(pinWrap);
    pl->setContentsMargins(0, 0, 0, 0);
    pl->setSpacing(6);
    auto *pinEdit = new QLineEdit(pinWrap);
    pinEdit->setEchoMode(QLineEdit::Password);
    pinEdit->setPlaceholderText(QStringLiteral("Optional PIN"));
    pinEdit->setFixedWidth(130);
    auto *savePinBtn = new Velqi::Button(QStringLiteral("Save PIN"), Velqi::Button::Tonal, pinWrap);
    auto *clearPinBtn = new Velqi::Button(QStringLiteral("Clear"), Velqi::Button::Text, pinWrap);
    auto *pinRow = new Velqi::PreferenceRow(
        QStringLiteral("lock"), QStringLiteral("Velqi Lock Screen PIN"),
        QStringLiteral("Optional rootless PIN stored hashed locally in ~/.config/velqi/lock.conf"),
        Velqi::PreferenceRow::Top, page);
    connect(savePinBtn, &QAbstractButton::clicked, this, [pinEdit, pinRow]() {
        const QString p = pinEdit->text();
        if (p.isEmpty()) return;
        const QString salt = QString::number(QRandomGenerator::global()->generate64(), 16);
        const QByteArray hash = QCryptographicHash::hash((salt + p).toUtf8(), QCryptographicHash::Sha256).toHex();
        QSettings ls(QDir::homePath() + QStringLiteral("/.config/velqi/lock.conf"), QSettings::IniFormat);
        ls.setValue(QStringLiteral("salt"), salt);
        ls.setValue(QStringLiteral("sha256"), QString::fromLatin1(hash));
        ls.sync();
        QFile::setPermissions(ls.fileName(), QFile::ReadOwner | QFile::WriteOwner);
        pinEdit->clear();
        pinRow->setSubtitle(QStringLiteral("Session PIN saved (SHA-256 salted)."));
    });
    connect(clearPinBtn, &QAbstractButton::clicked, this, [pinRow]() {
        QFile::remove(QDir::homePath() + QStringLiteral("/.config/velqi/lock.conf"));
        pinRow->setSubtitle(QStringLiteral("Session PIN cleared (tap-to-unlock enabled)."));
    });
    pl->addWidget(pinEdit);
    pl->addWidget(savePinBtn);
    pl->addWidget(clearPinBtn);
    pinRow->setTrailingWidget(pinWrap);
    l->addWidget(pinRow);

    auto *restartBtn = new Velqi::Button(QStringLiteral("Restart Desktop"), Velqi::Button::Tonal, page);
    connect(restartBtn, &QAbstractButton::clicked, this, []() {
        Velqi::PowerMenuDialog::executeAction(Velqi::PowerMenuDialog::RestartDesktop);
    });
    auto *restartRow = new Velqi::PreferenceRow(
        QStringLiteral("refresh"), QStringLiteral("Restart Velqi Desktop"),
        QStringLiteral("Reloads Velqi Shell without closing Termux or losing open files"),
        Velqi::PreferenceRow::Middle, page);
    restartRow->setTrailingWidget(restartBtn);
    l->addWidget(restartRow);

    auto *stopBtn = new Velqi::Button(QStringLiteral("Stop Session"), Velqi::Button::Danger, page);
    connect(stopBtn, &QAbstractButton::clicked, this, [this]() {
        if (Velqi::ConfirmDialog::ask(this, QStringLiteral("Stop Velqi Session"),
                QStringLiteral("Stop Velqi Desktop, audio bridge, and display server? Your personal files are preserved."),
                QStringLiteral("Stop Session"), true)) {
            Velqi::PowerMenuDialog::executeAction(Velqi::PowerMenuDialog::StopSession);
        }
    });
    auto *stopRow = new Velqi::PreferenceRow(
        QStringLiteral("power"), QStringLiteral("Stop Velqi Session"),
        QStringLiteral("Cleanly terminates Velqi background services and returns to Android"),
        Velqi::PreferenceRow::Bottom, page);
    stopRow->setTrailingWidget(stopBtn);
    l->addWidget(stopRow);

    if (Velqi::Platform::instance().isStandaloneApk()) {
        l->addSpacing(8);
        l->addWidget(new Velqi::SectionHeader(QStringLiteral("ANDROID APPLICATION"), page));
        auto *openAppSettingsBtn = new Velqi::Button(QStringLiteral("Open App Settings"), Velqi::Button::Filled, page);
        connect(openAppSettingsBtn, &QAbstractButton::clicked, this, []() {
            Velqi::Platform::instance().openAndroidAppSettings();
        });
        auto *appSettingsRow = new Velqi::PreferenceRow(
            QStringLiteral("settings"), QStringLiteral("Velqi Desktop App Settings"),
            QStringLiteral("Manage display, rotation, trackpad gestures, permissions, backups, runtime repair, and updates"),
            Velqi::PreferenceRow::Single, page);
        appSettingsRow->setTrailingWidget(openAppSettingsBtn);
        l->addWidget(appSettingsRow);
    }

    l->addSpacing(8);
    l->addWidget(new Velqi::SectionHeader(QStringLiteral("MANAGED BY ANDROID"), page));
    auto *managedCard = new Velqi::Surface(Velqi::Surface::Low, 10, page);
    auto *ml = new QVBoxLayout(managedCard);
    ml->setContentsMargins(14, 12, 14, 12);
    ml->setSpacing(6);
    auto *mlbl = new QLabel(
        QStringLiteral("The following hardware settings are managed directly by Android and are intentionally not duplicated with nonfunctional switches in Velqi:\n"
                       "• Wi-Fi, Mobile Data, VPN & Airplane Mode — Android Network Settings\n"
                       "• Bluetooth Pairing & Audio Devices — Android Connected Devices\n"
                       "• Screen Brightness & Auto-Rotate Lock — Android Display Settings\n"
                       "• Battery Optimization Exemption (optional) — Android App Battery Settings\n"
                       "• Device Reboot / Power Off — Android Power Button"),
        managedCard);
    mlbl->setWordWrap(true);
    mlbl->setFont(Velqi::Theme::instance().font(Velqi::TypeRole::LabelMedium));
    ml->addWidget(mlbl);
    l->addWidget(managedCard);

    l->addStretch(1);
    return page;
}

QWidget *SettingsWindow::buildAndroidUpdatesPage() {
    using namespace Velqi;
    QVBoxLayout *layout=nullptr;
    auto *page=makeScrollPage(m_stack,&layout);
    const bool apk=Platform::instance().isStandaloneApk();
    const bool bridge=!apk || qEnvironmentVariableIntValue("VELQI_APK_CODE")>=205;
    const auto state=qEnvironmentVariable("VELQI_STATE_DIR",QDir::homePath()+"/.local/share/velqi");
    const auto prefix=qEnvironmentVariable("VELQI_PREFIX","/usr");
    auto label=[=](QString text,TypeRole role) {
        auto *l=new QLabel(text,page);
        l->setWordWrap(true);
        l->setTextFormat(Qt::PlainText);
        l->setFont(Theme::instance().font(role));
        l->setTextInteractionFlags(Qt::TextSelectableByMouse);
        l->setMinimumWidth(0);
        return l;
    };
    auto *hero=new QHBoxLayout;
    hero->setSpacing(14);
    auto *icon=new QLabel(page);
    icon->setFixedSize(44,44);
    auto *titles=new QVBoxLayout;
    titles->setSpacing(4);
    auto *title=label("Software updates",TypeRole::HeadlineMedium);
    auto *version=label("",TypeRole::BodyMedium);
    titles->addWidget(title);
    titles->addWidget(version);
    hero->addWidget(icon);
    hero->addLayout(titles,1);
    layout->addLayout(hero);
    auto status=[=](QString glyph,QString heading){
        const auto &p=Theme::instance().palette();
        icon->setPixmap(Icon::pixmap(glyph,40,glyph=="warning"?p.error:p.primary));
        title->setText(heading);
        QFile f(prefix+"/share/velqi/version");
        version->setText("Velqi Desktop  "+(f.open(QIODevice::ReadOnly)?QString::fromUtf8(f.readLine()).trimmed():"Unavailable"));
    };
    auto *summary=label("",TypeRole::BodyLarge);
    layout->addWidget(summary);
    auto *bar=new QProgressBar(page);
    bar->setTextVisible(false);
    bar->setFixedHeight(5);
    layout->addWidget(bar);
    auto *primary=new Button("Check for updates",Button::Filled,page);
    auto *cancel=new Button("Cancel",Button::Text,page);
    auto *app=new Button("Update Android app",Button::Tonal,page);
    app->setIconName("download");
    for(auto *b:{primary,cancel,app}) layout->addWidget(b,0,Qt::AlignLeft);
    auto *notesTitle=label("What’s new",TypeRole::TitleLarge);
    auto *notes=label("",TypeRole::BodyMedium);
    layout->addSpacing(6);
    layout->addWidget(notesTitle);
    layout->addWidget(notes);
    layout->addSpacing(8);
    auto *tools=new QHBoxLayout;
    tools->setSpacing(2);
    auto *recovery=new Button("Recovery",Button::Text,page);
    auto *details=new Button("Diagnostics",Button::Text,page);
    recovery->setIconName("wrench",16);
    details->setIconName("terminal",16);
    tools->addWidget(recovery);
    tools->addWidget(details);
    tools->addStretch();
    layout->addLayout(tools);
    auto *hint=label("",TypeRole::BodyMedium);
    layout->addWidget(hint);
    auto *options=new QHBoxLayout;
    auto *repair=new Button("Repair",Button::Tonal,page);
    auto *restore=new Button("Roll back",Button::Tonal,page);
    options->addWidget(repair);
    options->addWidget(restore);
    options->addStretch();
    layout->addLayout(options);
    auto *log=new QPlainTextEdit(page);
    log->setReadOnly(true);
    log->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    log->setMinimumHeight(174);
    log->setMaximumBlockCount(400);
    log->setLineWrapMode(QPlainTextEdit::WidgetWidth);
    layout->addWidget(log);
    log->hide();
    hint->hide();
    repair->hide();
    restore->hide();
    auto refresh=[=] {
        bool snapshot=apk?qEnvironmentVariable("VELQI_SNAPSHOT")=="1":
            !QDir(state+"/backups").entryList({"velqi-snapshot-*.tar.gz"},QDir::Files).isEmpty();
        hint->setText(!bridge?"Install the latest Android app to use recovery.":
          snapshot?"Repair desktop files or restore your previous version. Save open work first.":
                   "Repair checks desktop files against the signed release. No previous snapshot is available.");
        repair->setVisible(!hint->isHidden() && bridge);
        restore->setVisible(!hint->isHidden() && bridge && snapshot);
    };
    connect(recovery,&QAbstractButton::clicked,page,[=]{hint->setVisible(hint->isHidden());refresh();});
    connect(details,&QAbstractButton::clicked,page,[=]{log->setVisible(log->isHidden());});
    auto choose=[=](QString action,QString caption,QString glyph){
        primary->setProperty("action",action);
        primary->setText(caption);
        primary->setIconName(glyph,16);
        primary->show();
    };
    auto run=[=](QString action) {
        if(apk && action!="check"){
            if(!Platform::instance().sendHostCommand("maintenance",action))
                summary->setText("Android could not receive the request. Restart the session and retry.");
            return;
        }
        if(action!="check" && QMessageBox::question(page,"Desktop maintenance",
            action=="rollback"?"Restore the previous desktop?":"Save your open work before continuing.")!=QMessageBox::Yes) return;
        for(auto *b:{primary,app,repair,restore}) b->hide();
        recovery->setEnabled(false);
        hint->hide();
        notes->hide();
        notesTitle->hide();
        summary->hide();
        status("refresh",action=="check"?"Checking for updates…":action=="rollback"?"Restoring desktop…":"Checking desktop files…");
        bar->setRange(0,0);
        bar->show();
        cancel->setVisible(action=="apply" || action=="repair");
        auto *proc=new QProcess(page);
        proc->setProcessChannelMode(QProcess::MergedChannels);
        log->setPlainText("Velqi Desktop · "+action);
        auto finish=[=](bool ok) {
            proc->deleteLater();
            bar->hide();
            cancel->hide();
            recovery->setEnabled(true);
            choose("check","Check for updates","refresh");
            summary->show();
            if(!ok){
                status("warning","Couldn’t complete "+action);
                summary->setText(proc->property("cancelled").toBool()?"Download cancelled. Retry to resume.":
                  action=="check"?"Could not verify the release. Check your connection and retry.":"Check diagnostics before retrying.");
                return;
            }
            if(action!="check"){
                status("check",action=="rollback"?"Snapshot restored":"Desktop verified");
                summary->setText("Restart to load the restored or updated files.");
                choose("restart","Restart desktop","reboot");
                return;
            }
            QFile f(state+"/channel.json");
            if(f.open(QIODevice::ReadOnly)){
                auto data=QJsonDocument::fromJson(f.readAll()).object();
                const auto pkg=apk?data["patch"].toObject():data["artifacts"].toObject()["overlay"].toObject();
                auto size=[](QJsonObject asset) {
                    return QString::number(asset["size_bytes"].toDouble()/1000000.0,'f',1)+" MB";
                };
                if(!pkg.isEmpty()){
                    const bool newer=log->toPlainText().contains("UPDATE_AVAILABLE=");
                    const bool apkNew=apk && log->toPlainText().contains("APK_AVAILABLE=");
                    status(newer?"download":"check",newer?"Update available":"Desktop is up to date");
                    summary->setText(newer?"Version "+data["version"].toString()+"   ·   "+size(pkg):
                        "Checked "+QLocale().toString(QDateTime::currentDateTime(),QLocale::ShortFormat));
                    if(newer && bridge) choose("apply","Download and install","download");
                    if(!bridge) summary->setText(summary->text()+"\nUpdate the Android app first to enable installation.");
                    if(apkNew && bridge){
                        app->setText("Android app · "+size(data["apk"].toObject()));
                        app->show();
                    }
                    notes->setText(data["release_notes"].toString().trimmed());
                    notesTitle->setVisible((newer || apkNew) && !notes->text().isEmpty());
                    notes->setVisible(!notesTitle->isHidden());
                    return;
                }
            }
            status("warning","Incomplete release information");
            summary->setText("Check again to retrieve the release details.");
        };
        connect(proc,&QProcess::readyReadStandardOutput,page,[=]{
            QString text=QString::fromUtf8(proc->readAllStandardOutput());
            log->appendPlainText(text.replace('\r','\n').trimmed());
            auto m=QRegularExpression("([0-9]+[.][0-9]+)%").match(text);
            if(m.hasMatch()){
                title->setText("Downloading update");
                bar->setRange(0,100);
                bar->setValue(int(m.captured(1).toDouble()));
            }
            if(text.contains("Installing") || text.contains("snapshot:")){
                title->setText("Applying desktop files…");
                cancel->hide();
                bar->setRange(0,0);
            }
        });
        connect(proc,&QProcess::errorOccurred,page,[=](QProcess::ProcessError e){
            if(e==QProcess::FailedToStart){log->appendPlainText(proc->errorString());finish(false);}
        });
        connect(proc,QOverload<int,QProcess::ExitStatus>::of(&QProcess::finished),page,[=](int code,QProcess::ExitStatus s){finish(!code && s==QProcess::NormalExit);});
        connect(cancel,&QAbstractButton::clicked,proc,[=]{proc->setProperty("cancelled",true);proc->terminate();});
        proc->start("velqi-android-update",{action});
    };
    connect(primary,&QAbstractButton::clicked,page,[=]{
        auto action=primary->property("action").toString();
        if(action=="restart"){
            if(QProcess::startDetached("velqi-android-ctl",{"restart-desktop"})) choose("check","Check for updates","refresh");
            else summary->setText("Unable to restart. Close and reopen the desktop session.");
        } else run(action);
    });
    connect(repair,&QAbstractButton::clicked,page,[=]{run("repair");});
    connect(restore,&QAbstractButton::clicked,page,[=]{run("rollback");});
    connect(app,&QAbstractButton::clicked,page,[=]{run("apk");});
    run("check");
    return page;
}
} // namespace VelqiSettings
