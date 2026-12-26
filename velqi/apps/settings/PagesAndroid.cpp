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

    return page;
}

QWidget *SettingsWindow::buildAndroidUpdatesPage() {
    QVBoxLayout *l=nullptr;
    auto *page=makeScrollPage(m_stack,&l);
    const bool apk=Velqi::Platform::instance().isStandaloneApk();
    l->addWidget(makePageTitle("Updates & Maintenance","VelqiOS Desktop",page));
    auto *log=new QPlainTextEdit(page);
    log->setReadOnly(true);
    log->setMinimumHeight(155);
    log->setMaximumBlockCount(100);
    Velqi::Platform::installTouchScroll(log);
    log->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    auto *status=new QLabel(page);
    status->setTextFormat(Qt::PlainText);
    status->setWordWrap(true);
    l->addWidget(status);
    auto *check=new Velqi::Button("Check updates",Velqi::Button::Filled,page);
    auto *install=new Velqi::Button("Update desktop",Velqi::Button::Tonal,page);
    auto *app=new Velqi::Button("Update Android app",Velqi::Button::Tonal,page);
    auto *repair=new Velqi::Button("Verify and repair desktop files",Velqi::Button::Outlined,page);
    auto *restore=new Velqi::Button("Restore previous desktop",Velqi::Button::Outlined,page);
    auto *cancel=new Velqi::Button("Cancel download",Velqi::Button::Outlined,page);
    for(auto *button:{check,install,app,cancel}) l->addWidget(button,0,Qt::AlignLeft);
    install->hide();
    app->hide();
    auto *maintenance=new Velqi::Button("Recovery",Velqi::Button::Text,page);
    l->addWidget(maintenance,0,Qt::AlignLeft);
    for(auto *button:{repair,restore}) {
        l->addWidget(button,0,Qt::AlignLeft);
        button->hide();
    }
    auto *hint=new QLabel(page);
    hint->setWordWrap(true);
    l->addWidget(hint);
    auto *details=new Velqi::Button("Diagnostics",Velqi::Button::Outlined,page);
    l->addWidget(details,0,Qt::AlignLeft);
    l->addWidget(log);
    log->hide();
    connect(details,&QAbstractButton::clicked,page,[=]{log->setVisible(log->isHidden());});
    hint->hide();
    connect(maintenance,&QAbstractButton::clicked,page,[=] {
        const bool open=hint->isHidden();
        for(auto *button:{repair,restore}) button->setVisible(open);
        hint->setVisible(open);
    });
    app->setEnabled(false);
    install->setEnabled(false);
    cancel->hide();
    const bool bridge=!apk || qEnvironmentVariableIntValue("VELQI_APK_CODE")>=205;
    auto refresh=[=]() {
        const bool snapshot=apk ? qEnvironmentVariable("VELQI_SNAPSHOT")=="1" :
            !QDir(QDir::homePath()+"/.local/share/velqi/backups").entryList({"velqi-snapshot-*.tar.gz"},QDir::Files).isEmpty();
        restore->setEnabled(snapshot && bridge);
        repair->setEnabled(bridge);
        hint->setText(!bridge ? "Install the latest Android app to enable maintenance." :
            snapshot ? "Restore returns desktop files to the previous snapshot. Save your work first." :
            "Restore is unavailable until a snapshot has been created.");
    };
    refresh();
    const auto run=[=](const QString &action) {
        if(apk && action!="check") {
            if(!Velqi::Platform::instance().sendHostCommand("maintenance",action))
                log->setPlainText("Android could not receive the maintenance request.");
            return;
        }
        if(action!="check" && QMessageBox::question(page,"Desktop maintenance",
           action=="rollback"?"Restore the previous desktop snapshot?":"Save open files before maintenance. Continue?")!=QMessageBox::Yes) return;
        auto *proc=new QProcess(page);
        proc->setProcessChannelMode(QProcess::MergedChannels);
        for(auto *button:{check,install,app,repair,restore}) button->setEnabled(false);
        status->setText(action=="check"?"Checking for updates…":"Working…");
        log->setVisible(action!="check");
        log->setPlainText(action=="check"?"Checking signed releases…":"Preparing maintenance…");
        auto finish=[=](bool ok) {
            check->setEnabled(true);
            cancel->hide();
            refresh();
            const auto text=log->toPlainText();
            status->setText(ok ? text.section("UPDATE_AVAILABLE=",0,0).section("APK_AVAILABLE=",0,0).section("…",-1).trimmed() : "Could not complete the operation. See diagnostics.");
            if(!ok) log->show();
            install->setEnabled(ok && bridge && action=="check" && text.contains("UPDATE_AVAILABLE="));
            app->setEnabled(ok && bridge && text.contains("APK_AVAILABLE="));
            install->setVisible(install->isEnabled());
            app->setVisible(apk && app->isEnabled());
            if(!ok) log->appendPlainText("Operation stopped or failed. Check the details and retry.");
            proc->deleteLater();
        };
        connect(proc,&QProcess::readyReadStandardOutput,page,[=]() {
            auto msg=QString::fromUtf8(proc->readAllStandardOutput()).replace('\r','\n');
            if(msg.contains("Installing verified")) cancel->hide();
            log->appendPlainText(msg.trimmed());
        });
        connect(proc,&QProcess::errorOccurred,page,[=](QProcess::ProcessError e) {
            if(e==QProcess::FailedToStart) { log->appendPlainText(proc->errorString()); finish(false); }
        });
        connect(proc,QOverload<int,QProcess::ExitStatus>::of(&QProcess::finished),page,
            [=](int code,QProcess::ExitStatus status){ finish(code==0 && status==QProcess::NormalExit); });
        cancel->setVisible(action!="rollback");
        connect(cancel,&QAbstractButton::clicked,proc,[=]() { proc->terminate(); });
        proc->start("velqi-android-update",{action});
    };
    connect(check,&QAbstractButton::clicked,page,[=]() {run("check");});
    connect(install,&QAbstractButton::clicked,page,[=]() {run("apply");});
    connect(app,&QAbstractButton::clicked,page,[=]() {run("apk");});
    connect(repair,&QAbstractButton::clicked,page,[=]() {run("repair");});
    connect(restore,&QAbstractButton::clicked,page,[=]() {run("rollback");});
    run("check");
    return page;
}

} // namespace VelqiSettings
