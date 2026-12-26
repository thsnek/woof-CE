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
            ? QStringLiteral("Touch Mode — larger targets, kinetic scrolling, long-press menus, OSK button")
            : QStringLiteral("Mouse Mode — compact desktop density, hover states, right-click & shortcuts"),
        Velqi::PreferenceRow::Top, page);
    modeRow->setTrailingWidget(modeSeg);
    connect(modeSeg, &Velqi::SegmentedControl::currentChanged, this, [modeRow](int idx) {
        const auto m = (idx == 1) ? Velqi::InputMode::Touch : Velqi::InputMode::Mouse;
        Velqi::Platform::instance().setInputMode(m, true);
        modeRow->setSubtitle(idx == 1
            ? QStringLiteral("Touch Mode — larger targets, kinetic scrolling, long-press menus, OSK button")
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

    // Virtual keyboard shelf shortcut
    auto *oskSw = new Velqi::Switch(page);
    oskSw->setChecked(plat.oskEnabled());
    auto *oskRow = new Velqi::PreferenceRow(
        QStringLiteral("keyboard"), QStringLiteral("Show On-Screen Keyboard Button"),
        QStringLiteral("Keep an accessible virtual keyboard button in the shelf and Quick Settings"),
        Velqi::PreferenceRow::Bottom, page);
    oskRow->setTrailingWidget(oskSw);
    connect(oskSw, &QAbstractButton::toggled, this, [](bool on) {
        Velqi::Platform::instance().setOskEnabled(on, true);
        Velqi::Ipc::notifyDesktopChanged();
    });
    l->addWidget(oskRow);

    l->addSpacing(8);
    l->addWidget(new Velqi::SectionHeader(QStringLiteral("ANDROID KEYBOARD & CLIPBOARD"), page));

    auto *oskBtn = new Velqi::Button(QStringLiteral("Toggle Keyboard"), Velqi::Button::Tonal, page);
    connect(oskBtn, &QAbstractButton::clicked, this, []() { Velqi::Platform::instance().toggleVirtualKeyboard(); });
    auto *oskActionRow = new Velqi::PreferenceRow(
        QStringLiteral("keyboard"), QStringLiteral("Virtual Keyboard"),
        QStringLiteral("Use the host keyboard controls"),
        Velqi::PreferenceRow::Top, page);
    oskActionRow->setTrailingWidget(oskBtn);
    l->addWidget(oskActionRow);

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
    QVBoxLayout *l = nullptr;
    QWidget *page = makeScrollPage(m_stack, &l);
    l->addWidget(makePageTitle(
        QStringLiteral("Updates & Maintenance"),
        QStringLiteral("Check, download, and install verified Velqi Desktop updates, roll back snapshots, or repair missing files while preserving personal data."),
        page));

    // Status summary card
    auto *statusCard = new Velqi::Surface(Velqi::Surface::Low, 12, page);
    statusCard->setBordered(true);
    auto *sl = new QVBoxLayout(statusCard);
    sl->setContentsMargins(16, 14, 16, 14);
    sl->setSpacing(8);

    auto *statusTitle = new QLabel(QStringLiteral("Reading installed version…"), statusCard);
    statusTitle->setFont(Velqi::Theme::instance().font(Velqi::TypeRole::TitleMedium));
    statusTitle->setWordWrap(true);

    auto *statusDetail = new QLabel(QStringLiteral("Updates are cryptographically verified before installation. Personal files and settings are preserved."), statusCard);
    statusDetail->setFont(Velqi::Theme::instance().font(Velqi::TypeRole::LabelMedium));
    statusDetail->setWordWrap(true);

    auto *progBar = new QProgressBar(statusCard);
    progBar->setRange(0, 100);
    progBar->setValue(0);
    progBar->setTextVisible(true);
    progBar->setFixedHeight(18);
    progBar->hide();

    auto *actionBar = new QGridLayout();
    actionBar->setSpacing(8);
    auto *checkBtn = new Velqi::Button(QStringLiteral("Check Updates"), Velqi::Button::Filled, statusCard);
    auto *installBtn = new Velqi::Button(QStringLiteral("Install Update"), Velqi::Button::Tonal, statusCard);
    auto *cancelBtn = new Velqi::Button(QStringLiteral("Cancel"), Velqi::Button::Outlined, statusCard);
    auto *apkBtn = new Velqi::Button(QStringLiteral("Update Android App"), Velqi::Button::Outlined, statusCard);
    installBtn->setEnabled(false);
    cancelBtn->hide();
    apkBtn->hide();
    actionBar->addWidget(checkBtn, 0, 0);
    actionBar->addWidget(installBtn, 0, 1);
    actionBar->addWidget(cancelBtn, 1, 0);
    actionBar->addWidget(apkBtn, 1, 1);
    actionBar->setColumnStretch(2, 1);

    sl->addWidget(statusTitle);
    sl->addWidget(statusDetail);
    sl->addWidget(progBar);
    sl->addLayout(actionBar);
    l->addWidget(statusCard);

    // Channel selector
    auto *chanCombo = new QComboBox(page);
    chanCombo->addItem(QStringLiteral("Stable"), QStringLiteral("stable"));
    chanCombo->addItem(QStringLiteral("Beta"), QStringLiteral("beta"));
    chanCombo->addItem(QStringLiteral("Development"), QStringLiteral("development"));
    const QString chanPath = QDir::homePath() + QStringLiteral("/.config/velqi/update-channel");
    const QString savedChan = readFirstLine(chanPath);
    const int savedIdx = chanCombo->findData(savedChan.isEmpty() ? QStringLiteral("stable") : savedChan);
    if (savedIdx >= 0) chanCombo->setCurrentIndex(savedIdx);
    auto *chanRow = new Velqi::PreferenceRow(
        QStringLiteral("updates"), QStringLiteral("Release Channel"),
        QStringLiteral("Choose which signed release channel Velqi Desktop tracks"),
        Velqi::PreferenceRow::Top, page);
    chanRow->setTrailingWidget(chanCombo);
    l->addWidget(chanRow);

    // Rollback row (disabled with explanation until a snapshot actually exists)
    auto *rbBtn = new Velqi::Button(QStringLiteral("Rollback"), Velqi::Button::Outlined, page);
    rbBtn->setEnabled(false);
    auto *rbRow = new Velqi::PreferenceRow(
        QStringLiteral("back"), QStringLiteral("Userspace Snapshot Rollback"),
        QStringLiteral("Checking available rollback snapshots…"),
        Velqi::PreferenceRow::Middle, page);
    rbRow->setTrailingWidget(rbBtn);
    l->addWidget(rbRow);

    // Verify & Repair row
    auto *repBtn = new Velqi::Button(QStringLiteral("Verify & Repair"), Velqi::Button::Tonal, page);
    auto *repRow = new Velqi::PreferenceRow(
        QStringLiteral("wrench"), QStringLiteral("Verify & Repair Installation"),
        QStringLiteral("Checks core binaries and libraries, then restores missing or corrupted files from signed releases"),
        Velqi::PreferenceRow::Bottom, page);
    repRow->setTrailingWidget(repBtn);
    l->addWidget(repRow);

    auto *logBox = new QPlainTextEdit(page);
    logBox->setReadOnly(true);
    logBox->setMinimumHeight(140);
    logBox->setFont(Velqi::Theme::instance().font(Velqi::TypeRole::Mono));
    logBox->setPlaceholderText(QStringLiteral("Update verification, download progress, and maintenance logs will appear here."));
    l->addWidget(logBox);

    auto activeProc = std::make_shared<QPointer<QProcess>>();
    auto availableVer = std::make_shared<QString>();

    auto setBusy = [checkBtn, installBtn, cancelBtn, rbBtn, repBtn, chanCombo, progBar](bool busy) {
        checkBtn->setEnabled(!busy);
        repBtn->setEnabled(!busy);
        chanCombo->setEnabled(!busy);
        if (busy) {
            installBtn->setEnabled(false);
            rbBtn->setEnabled(false);
            cancelBtn->show();
            progBar->setRange(0, 0);
            progBar->show();
        } else {
            cancelBtn->hide();
        }
    };

    auto refreshStatus = std::make_shared<std::function<void()>>();
    *refreshStatus = [page, statusTitle, rbRow, rbBtn, chanCombo, availableVer, installBtn]() {
        auto *p = new QProcess(page);
        QObject::connect(p, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), page,
                         [p, statusTitle, rbRow, rbBtn, chanCombo, availableVer, installBtn](int rc, QProcess::ExitStatus) {
            const QByteArray raw = p->readAllStandardOutput();
            p->deleteLater();
            if (rc != 0) {
                statusTitle->setText(QStringLiteral("Unable to read installed update status"));
                rbBtn->setEnabled(false);
                rbRow->setSubtitle(QStringLiteral("Unavailable — updater helper could not be reached"));
                return;
            }
            const QJsonObject o = QJsonDocument::fromJson(raw).object();
            const QString ver = o.value(QStringLiteral("version")).toString(QStringLiteral("0.2.1"));
            const QString ch = o.value(QStringLiteral("channel")).toString(QStringLiteral("stable"));
            const int snaps = o.value(QStringLiteral("snapshots")).toInt(0);
            const QString latestSnap = o.value(QStringLiteral("latest_snapshot")).toString(QStringLiteral("none"));
            const bool hasRb = o.value(QStringLiteral("has_rollback")).toBool(snaps > 0);
            const QString checked = o.value(QStringLiteral("last_checked")).toString();

            if (availableVer->isEmpty()) {
                statusTitle->setText(QStringLiteral("Velqi Desktop %1 · %2 channel").arg(ver, ch));
            }
            if (!checked.isEmpty() && availableVer->isEmpty()) {
                // Keep subtitle informative without overriding active check output
            }
            const int cidx = chanCombo->findData(ch);
            if (cidx >= 0 && chanCombo->currentIndex() != cidx) {
                chanCombo->blockSignals(true);
                chanCombo->setCurrentIndex(cidx);
                chanCombo->blockSignals(false);
            }
            rbBtn->setEnabled(hasRb);
            if (hasRb) {
                rbRow->setSubtitle(QStringLiteral("%1 verified snapshot(s) available · Latest: %2").arg(snaps).arg(latestSnap));
            } else {
                rbRow->setSubtitle(QStringLiteral("Disabled — no snapshot yet. A verified snapshot is created automatically before your first update."));
            }
            installBtn->setEnabled(!availableVer->isEmpty());
        });
        p->start(QStringLiteral("velqi-android-update"), {QStringLiteral("status-json")});
    };

    auto runMaint = [page, logBox, statusTitle, statusDetail, progBar, installBtn, apkBtn, activeProc, availableVer, setBusy, refreshStatus](const QString &action) {
        if (*activeProc) return;
        setBusy(true);
        apkBtn->hide();
        if (action == QLatin1String("check")) {
            availableVer->clear();
            statusTitle->setText(QStringLiteral("Checking signed release metadata…"));
        } else if (action == QLatin1String("apply")) {
            statusTitle->setText(QStringLiteral("Downloading and installing verified update…"));
        } else if (action == QLatin1String("rollback")) {
            statusTitle->setText(QStringLiteral("Restoring previous verified snapshot…"));
        } else if (action == QLatin1String("repair")) {
            statusTitle->setText(QStringLiteral("Verifying and repairing installation…"));
        }
        logBox->clear();
        logBox->appendPlainText(QStringLiteral("$ velqi-android-update %1").arg(action));

        auto *p = new QProcess(page);
        *activeProc = p;
        p->setProcessChannelMode(QProcess::MergedChannels);
        auto acc = std::make_shared<QString>();

        QObject::connect(p, &QProcess::readyReadStandardOutput, page, [p, logBox, progBar, statusDetail, acc]() {
            const QString chunk = QString::fromUtf8(p->readAllStandardOutput());
            acc->append(chunk);
            const QStringList lines = chunk.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
            for (const QString &line : lines) {
                if (line.startsWith(QLatin1String("PROGRESS:"))) {
                    const QStringList parts = line.split(QLatin1Char(':'));
                    if (parts.size() >= 3) {
                        bool ok = false;
                        const int pct = parts[1].toInt(&ok);
                        if (ok) {
                            progBar->setRange(0, 100);
                            progBar->setValue(qBound(0, pct, 100));
                        }
                        statusDetail->setText(parts.mid(2).join(QLatin1Char(':')).trimmed());
                    }
                } else {
                    logBox->appendPlainText(line);
                }
            }
        });

        QObject::connect(p, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), page,
                         [p, action, acc, statusTitle, statusDetail, progBar, installBtn, apkBtn, activeProc, availableVer, setBusy, refreshStatus](int rc, QProcess::ExitStatus es) {
            *activeProc = nullptr;
            setBusy(false);
            progBar->hide();
            p->deleteLater();

            const QString out = *acc;
            if (es == QProcess::CrashExit) {
                statusTitle->setText(QStringLiteral("Operation interrupted"));
                statusDetail->setText(QStringLiteral("The operation was stopped before it finished. Downloads resume on retry; if an install was interrupted, run Verify & Repair to restore a verified state."));
                (*refreshStatus)();
                return;
            }

            if (rc != 0) {
                if (action == QLatin1String("check")) statusTitle->setText(QStringLiteral("Update check failed"));
                else if (action == QLatin1String("apply")) statusTitle->setText(QStringLiteral("Update failed"));
                else if (action == QLatin1String("rollback")) statusTitle->setText(QStringLiteral("Rollback failed"));
                else statusTitle->setText(QStringLiteral("Verification / repair failed"));
                const QStringList errLines = out.trimmed().split(QLatin1Char('\n'), Qt::SkipEmptyParts);
                statusDetail->setText(errLines.isEmpty() ? QStringLiteral("Exited with code %1.").arg(rc) : errLines.last());
                (*refreshStatus)();
                return;
            }

            // Parse structured check output
            QString avail, notes, apkNote, restoredVer, repairedVer;
            for (const QString &line : out.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
                if (line.startsWith(QLatin1String("UPDATE_AVAILABLE="))) avail = line.mid(17).trimmed();
                else if (line.startsWith(QLatin1String("RELEASE_NOTES="))) notes = line.mid(14).trimmed();
                else if (line.startsWith(QLatin1String("APK_UPDATE_AVAILABLE="))) apkNote = line.mid(21).trimmed();
                else if (line.startsWith(QLatin1String("RESTORED_VERSION="))) restoredVer = line.mid(17).trimmed();
                else if (line.startsWith(QLatin1String("REPAIRED_VERSION="))) repairedVer = line.mid(17).trimmed();
            }

            if (action == QLatin1String("check")) {
                if (!avail.isEmpty()) {
                    *availableVer = avail;
                    statusTitle->setText(QStringLiteral("Velqi Desktop %1 is available").arg(avail));
                    statusDetail->setText(notes.isEmpty()
                        ? QStringLiteral("Ready to download and install verified update while keeping your personal files.")
                        : notes);
                    installBtn->setEnabled(true);
                } else {
                    availableVer->clear();
                    statusTitle->setText(QStringLiteral("Velqi Desktop is up to date"));
                    statusDetail->setText(notes.isEmpty()
                        ? QStringLiteral("You are running the latest verified release on this channel.")
                        : notes);
                    installBtn->setEnabled(false);
                }
                if (!apkNote.isEmpty() && Velqi::Platform::instance().isStandaloneApk()) {
                    apkBtn->setText(QStringLiteral("Update Android App (%1)").arg(apkNote));
                    apkBtn->show();
                }
            } else if (action == QLatin1String("apply")) {
                availableVer->clear();
                installBtn->setEnabled(false);
                statusTitle->setText(QStringLiteral("Update installed — restart Velqi Desktop"));
                statusDetail->setText(QStringLiteral("Your previous version was saved to a rollback snapshot and personal files were preserved."));
            } else if (action == QLatin1String("rollback")) {
                availableVer->clear();
                statusTitle->setText(restoredVer.isEmpty()
                    ? QStringLiteral("Snapshot restored — restart Velqi Desktop")
                    : QStringLiteral("Restored Velqi Desktop %1 — restart desktop").arg(restoredVer));
                statusDetail->setText(QStringLiteral("Previous desktop components were restored without modifying personal files."));
            } else if (action == QLatin1String("repair")) {
                availableVer->clear();
                statusTitle->setText(repairedVer.isEmpty()
                    ? QStringLiteral("Installation integrity verified")
                    : QStringLiteral("Installation repaired to %1").arg(repairedVer));
                statusDetail->setText(repairedVer.isEmpty()
                    ? QStringLiteral("All core desktop binaries, libraries, and signatures passed verification.")
                    : QStringLiteral("Missing or corrupted files were restored from signed release assets while preserving personal files."));
            }
            (*refreshStatus)();
        });

        p->start(QStringLiteral("velqi-android-update"), {action});
    };

    connect(checkBtn, &QAbstractButton::clicked, this, [runMaint]() { runMaint(QStringLiteral("check")); });
    connect(installBtn, &QAbstractButton::clicked, this, [this, runMaint, availableVer]() {
        if (availableVer->isEmpty()) return;
        if (Velqi::ConfirmDialog::ask(this, QStringLiteral("Install Velqi Desktop Update"),
                QStringLiteral("Create a rollback snapshot and update Velqi Desktop to %1? Your personal files and settings will be preserved.").arg(*availableVer),
                QStringLiteral("Install Update"), false)) {
            runMaint(QStringLiteral("apply"));
        }
    });
    connect(cancelBtn, &QAbstractButton::clicked, this, [activeProc]() {
        if (*activeProc) (*activeProc)->kill();
    });
    connect(apkBtn, &QAbstractButton::clicked, this, []() {
        Velqi::Platform::instance().openAndroidAppSettings(QStringLiteral("updates"));
    });
    connect(rbBtn, &QAbstractButton::clicked, this, [this, runMaint]() {
        if (Velqi::ConfirmDialog::ask(this, QStringLiteral("Restore Previous Snapshot"),
                QStringLiteral("Restore the previous verified Velqi Desktop snapshot? Personal files and settings will not be modified."),
                QStringLiteral("Restore Snapshot"), true)) {
            runMaint(QStringLiteral("rollback"));
        }
    });
    connect(repBtn, &QAbstractButton::clicked, this, [runMaint]() { runMaint(QStringLiteral("repair")); });
    connect(chanCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [chanCombo, chanPath, availableVer, installBtn, runMaint](int idx) {
        const QString ch = chanCombo->itemData(idx).toString();
        if (ch.isEmpty()) return;
        QDir().mkpath(QDir::homePath() + QStringLiteral("/.config/velqi"));
        QFile f(chanPath);
        if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            f.write(ch.toUtf8());
            f.close();
        }
        availableVer->clear();
        installBtn->setEnabled(false);
        runMaint(QStringLiteral("check"));
    });

    (*refreshStatus)();
    return page;
}

} // namespace VelqiSettings
