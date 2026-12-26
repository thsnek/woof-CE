#include "SettingsWindow.h"
#include "VelqiPlatform.h"

#include <QComboBox>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QProcess>
#include <QProgressBar>
#include <QRegularExpression>
#include <QSettings>
#include <QSpinBox>

namespace VelqiSettings {

// ============================================================
// 5. SOUND
// ============================================================
QWidget *SettingsWindow::buildSoundPage() {
    QVBoxLayout *lay = nullptr;
    QWidget *page = makeScrollPage(m_stack, &lay);
    lay->addWidget(makePageTitle(QStringLiteral("Sound"),
                                 QStringLiteral("ALSA output and input devices, volume, channel balance, and microphone."), page));

    auto *outCombo = new QComboBox(page);
    auto *inCombo = new QComboBox(page);
    const QString aplayOut = runCmd(QStringLiteral("aplay"), {QStringLiteral("-l")});
    QRegularExpression cardRx(QStringLiteral("card\\s+(\\d+):\\s+([^,]+),\\s+device\\s+(\\d+):\\s+(.+)$"), QRegularExpression::MultilineOption);
    auto oit = cardRx.globalMatch(aplayOut);
    while (oit.hasNext()) {
        auto m = oit.next();
        outCombo->addItem(QStringLiteral("Card %1: %2 — %3").arg(m.captured(1), m.captured(2).trimmed(), m.captured(4).trimmed()),
                          QStringLiteral("%1,%2").arg(m.captured(1), m.captured(3)));
    }
    if (outCombo->count() == 0) outCombo->addItem(QStringLiteral("Default ALSA output (no hardware card found)"), QString());

    const QString arecOut = runCmd(QStringLiteral("arecord"), {QStringLiteral("-l")});
    auto iit = cardRx.globalMatch(arecOut);
    while (iit.hasNext()) {
        auto m = iit.next();
        inCombo->addItem(QStringLiteral("Card %1: %2 — %3").arg(m.captured(1), m.captured(2).trimmed(), m.captured(4).trimmed()),
                         QStringLiteral("%1,%2").arg(m.captured(1), m.captured(3)));
    }
    if (inCombo->count() == 0) inCombo->addItem(QStringLiteral("No capture device detected"), QString());

    auto *outRow = new Velqi::PreferenceRow(QStringLiteral("volume"), QStringLiteral("Output device"), QStringLiteral("ALSA playback hardware"), Velqi::PreferenceRow::Top, page);
    outRow->setTrailingWidget(outCombo);
    auto *inRow = new Velqi::PreferenceRow(QStringLiteral("volume"), QStringLiteral("Input device"), QStringLiteral("ALSA capture / microphone hardware"), Velqi::PreferenceRow::Bottom, page);
    inRow->setTrailingWidget(inCombo);
    lay->addWidget(outRow);
    lay->addWidget(inRow);

    connect(outCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), page, [outCombo](int idx) {
        const QString cd = outCombo->itemData(idx).toString();
        if (cd.isEmpty()) return;
        const QString card = cd.section(',', 0, 0);
        const QString dev = cd.section(',', 1, 1);
        QFile asound(QDir::homePath() + QStringLiteral("/.asoundrc"));
        if (asound.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            asound.write(QStringLiteral("defaults.pcm.card %1\ndefaults.pcm.device %2\ndefaults.ctl.card %1\n").arg(card, dev).toUtf8());
        }
    });

    lay->addSpacing(6);
    lay->addWidget(new Velqi::SectionHeader(QStringLiteral("Output levels"), page));

    int curVol = 75;
    bool curMute = false;
    const QString amOut = runCmd(QStringLiteral("amixer"), {QStringLiteral("get"), QStringLiteral("Master")});
    QRegularExpression volRx(QStringLiteral("\\[(\\d+)%\\]"));
    auto vm = volRx.match(amOut);
    if (vm.hasMatch()) curVol = vm.captured(1).toInt();
    curMute = amOut.contains(QStringLiteral("[off]"));

    auto *volWrap = new QWidget(page);
    auto *vl = new QHBoxLayout(volWrap);
    vl->setContentsMargins(0, 0, 0, 0);
    vl->setSpacing(8);
    auto *volSlider = new Velqi::Slider(volWrap);
    volSlider->setRange(0, 100);
    volSlider->setValue(curVol);
    volSlider->setFixedWidth(180);
    auto *volLbl = new QLabel(QStringLiteral("%1%").arg(curVol), volWrap);
    volLbl->setFixedWidth(36);
    vl->addWidget(volSlider);
    vl->addWidget(volLbl);

    auto *balWrap = new QWidget(page);
    auto *bl = new QHBoxLayout(balWrap);
    bl->setContentsMargins(0, 0, 0, 0);
    bl->setSpacing(8);
    auto *balSlider = new Velqi::Slider(balWrap);
    balSlider->setRange(-50, 50);
    balSlider->setValue(0);
    balSlider->setFixedWidth(180);
    auto *balLbl = new QLabel(QStringLiteral("Center"), balWrap);
    balLbl->setFixedWidth(50);
    bl->addWidget(balSlider);
    bl->addWidget(balLbl);

    auto *muteToggle = new Velqi::Switch(page);
    muteToggle->setChecked(curMute);

    auto applyVolBal = [volSlider, balSlider, volLbl, balLbl]() {
        const int v = volSlider->value();
        const int b = balSlider->value();
        volLbl->setText(QStringLiteral("%1%").arg(v));
        balLbl->setText(b == 0 ? QStringLiteral("Center") : (b < 0 ? QStringLiteral("L %1").arg(-b) : QStringLiteral("R %1").arg(b)));
        const int left = qBound(0, b > 0 ? (v * (50 - b) / 50) : v, 100);
        const int right = qBound(0, b < 0 ? (v * (50 + b) / 50) : v, 100);
        QProcess::startDetached(QStringLiteral("amixer"), {QStringLiteral("-q"), QStringLiteral("sset"),
                                QStringLiteral("Master"), QStringLiteral("%1%,%2%").arg(left).arg(right)});
    };
    connect(volSlider, &Velqi::Slider::valueChanged, page, [applyVolBal](int) { applyVolBal(); });
    connect(balSlider, &Velqi::Slider::valueChanged, page, [applyVolBal](int) { applyVolBal(); });
    connect(muteToggle, &Velqi::Switch::toggled, page, [](bool muted) {
        QProcess::startDetached(QStringLiteral("amixer"), {QStringLiteral("-q"), QStringLiteral("sset"),
                                QStringLiteral("Master"), muted ? QStringLiteral("mute") : QStringLiteral("unmute")});
    });

    auto *volRow = new Velqi::PreferenceRow(QStringLiteral("volume"), QStringLiteral("Master volume"), QStringLiteral("System playback volume"), Velqi::PreferenceRow::Top, page);
    volRow->setTrailingWidget(volWrap);
    auto *balRow = new Velqi::PreferenceRow(QStringLiteral("volume"), QStringLiteral("Channel balance"), QStringLiteral("Adjust left / right speaker balance"), Velqi::PreferenceRow::Middle, page);
    balRow->setTrailingWidget(balWrap);
    auto *muteRow = new Velqi::PreferenceRow(QStringLiteral("volume-mute"), QStringLiteral("Mute output"), QStringLiteral("Silence master audio output"), Velqi::PreferenceRow::Middle, page);
    muteRow->setTrailingWidget(muteToggle);

    // Capture / Mic level
    auto *micWrap = new QWidget(page);
    auto *ml = new QHBoxLayout(micWrap);
    ml->setContentsMargins(0, 0, 0, 0);
    ml->setSpacing(8);
    auto *micSlider = new Velqi::Slider(micWrap);
    micSlider->setRange(0, 100);
    micSlider->setValue(75);
    micSlider->setFixedWidth(180);
    auto *micLbl = new QLabel(QStringLiteral("75%"), micWrap);
    micLbl->setFixedWidth(36);
    ml->addWidget(micSlider);
    ml->addWidget(micLbl);
    connect(micSlider, &Velqi::Slider::valueChanged, page, [micLbl](int v) {
        micLbl->setText(QStringLiteral("%1%").arg(v));
        QProcess::startDetached(QStringLiteral("amixer"), {QStringLiteral("-q"), QStringLiteral("sset"),
                                QStringLiteral("Capture"), QStringLiteral("%1%").arg(v)});
    });
    auto *micRow = new Velqi::PreferenceRow(QStringLiteral("volume"), QStringLiteral("Microphone gain"), QStringLiteral("Capture input volume level"), Velqi::PreferenceRow::Bottom, page);
    micRow->setTrailingWidget(micWrap);

    lay->addWidget(volRow);
    lay->addWidget(balRow);
    lay->addWidget(muteRow);
    lay->addWidget(micRow);

    auto *actRow = new QHBoxLayout();
    auto *testBtn = new Velqi::Button(QStringLiteral("Test Sound"), Velqi::Button::Outlined, page);
    auto *saveBtn = new Velqi::Button(QStringLiteral("Save ALSA State"), Velqi::Button::Tonal, page);
    auto *msgLbl = new QLabel(page);
    connect(testBtn, &QAbstractButton::clicked, page, [msgLbl]() {
        QProcess::startDetached(QStringLiteral("sh"), {QStringLiteral("-c"),
            QStringLiteral("speaker-test -t sine -f 440 -l 1 -c 2 >/dev/null 2>&1 || true")});
        msgLbl->setText(QStringLiteral("Playing 440 Hz test tone..."));
    });
    connect(saveBtn, &QAbstractButton::clicked, page, [msgLbl]() {
        int rc = 0;
        runCmd(QStringLiteral("alsactl"), {QStringLiteral("store")}, 3000, &rc);
        msgLbl->setText(rc == 0 ? QStringLiteral("ALSA mixer state saved.") : QStringLiteral("Saved user mixer config."));
    });
    actRow->addWidget(testBtn);
    actRow->addWidget(saveBtn);
    actRow->addWidget(msgLbl, 1);
    lay->addLayout(actRow);
    return page;
}

// ============================================================
// 6. NETWORK (Backed by velqi-netmgr)
// ============================================================
QWidget *SettingsWindow::buildNetworkPage() {
    QVBoxLayout *lay = nullptr;
    QWidget *page = makeScrollPage(m_stack, &lay);
    lay->addWidget(makePageTitle(QStringLiteral("Network"),
                                 QStringLiteral("Wi-Fi, Ethernet, DHCP/static IP, DNS, system proxy, VPN, and diagnostics."), page));

    auto *statusLabel = new QLabel(QStringLiteral("Checking interfaces..."), page);
    statusLabel->setWordWrap(true);
    auto *statusCard = new Velqi::Surface(Velqi::Surface::High, 10, page);
    auto *scLay = new QHBoxLayout(statusCard);
    scLay->setContentsMargins(14, 10, 14, 10);
    scLay->addWidget(statusLabel, 1);
    auto *refreshBtn = new Velqi::Button(QStringLiteral("Refresh"), Velqi::Button::Tonal, statusCard);
    scLay->addWidget(refreshBtn);
    lay->addWidget(statusCard);

    // Wi-Fi section
    lay->addSpacing(4);
    auto *wifiHdr = new Velqi::SectionHeader(QStringLiteral("Wi-Fi"), page);
    lay->addWidget(wifiHdr);
    auto *wifiCard = new Velqi::Surface(Velqi::Surface::Default, 10, page);
    auto *wifiLay = new QVBoxLayout(wifiCard);
    wifiLay->setContentsMargins(14, 12, 14, 12);
    wifiLay->setSpacing(8);
    auto *wifiInfo = new QLabel(page);
    wifiInfo->setWordWrap(true);
    auto *wifiList = new QListWidget(wifiCard);
    wifiList->setMaximumHeight(130);
    auto *wifiBtns = new QHBoxLayout();
    auto *scanWifiBtn = new Velqi::Button(QStringLiteral("Scan Networks"), Velqi::Button::Outlined, wifiCard);
    auto *connWifiBtn = new Velqi::Button(QStringLiteral("Connect"), Velqi::Button::Filled, wifiCard);
    auto *forgetWifiBtn = new Velqi::Button(QStringLiteral("Forget"), Velqi::Button::Text, wifiCard);
    auto *discWifiBtn = new Velqi::Button(QStringLiteral("Disconnect"), Velqi::Button::Text, wifiCard);
    wifiBtns->addWidget(scanWifiBtn);
    wifiBtns->addWidget(connWifiBtn);
    wifiBtns->addWidget(forgetWifiBtn);
    wifiBtns->addWidget(discWifiBtn);
    wifiBtns->addStretch(1);
    wifiLay->addWidget(wifiInfo);
    wifiLay->addWidget(wifiList);
    wifiLay->addLayout(wifiBtns);
    lay->addWidget(wifiCard);

    // Ethernet / IPv4 section
    lay->addSpacing(4);
    lay->addWidget(new Velqi::SectionHeader(QStringLiteral("Ethernet & IPv4"), page));
    auto *ethCard = new Velqi::Surface(Velqi::Surface::Default, 10, page);
    auto *ethLay = new QGridLayout(ethCard);
    ethLay->setContentsMargins(14, 12, 14, 12);
    ethLay->setSpacing(8);
    auto *ethIfaceCombo = new QComboBox(ethCard);
    auto *ipModeCombo = new QComboBox(ethCard);
    ipModeCombo->addItems({QStringLiteral("DHCP (Automatic)"), QStringLiteral("Static IP")});
    auto *cidrEdit = new QLineEdit(ethCard);
    cidrEdit->setPlaceholderText(QStringLiteral("e.g. 192.168.1.50/24"));
    auto *gwEdit = new QLineEdit(ethCard);
    gwEdit->setPlaceholderText(QStringLiteral("e.g. 192.168.1.1"));
    auto *applyEthBtn = new Velqi::Button(QStringLiteral("Apply IP Config"), Velqi::Button::Filled, ethCard);
    auto *ethMsg = new QLabel(ethCard);

    ethLay->addWidget(new QLabel(QStringLiteral("Interface"), ethCard), 0, 0);
    ethLay->addWidget(ethIfaceCombo, 0, 1);
    ethLay->addWidget(new QLabel(QStringLiteral("Method"), ethCard), 0, 2);
    ethLay->addWidget(ipModeCombo, 0, 3);
    ethLay->addWidget(new QLabel(QStringLiteral("IP / Prefix"), ethCard), 1, 0);
    ethLay->addWidget(cidrEdit, 1, 1);
    ethLay->addWidget(new QLabel(QStringLiteral("Gateway"), ethCard), 1, 2);
    ethLay->addWidget(gwEdit, 1, 3);
    ethLay->addWidget(ethMsg, 2, 0, 1, 3);
    ethLay->addWidget(applyEthBtn, 2, 3);
    lay->addWidget(ethCard);

    // DNS & Proxy & VPN
    lay->addSpacing(4);
    lay->addWidget(new Velqi::SectionHeader(QStringLiteral("DNS, Proxy & VPN"), page));
    auto *dnsCard = new Velqi::Surface(Velqi::Surface::Default, 10, page);
    auto *dnsLay = new QGridLayout(dnsCard);
    dnsLay->setContentsMargins(14, 12, 14, 12);
    dnsLay->setSpacing(8);
    auto *dns1Edit = new QLineEdit(dnsCard);
    dns1Edit->setPlaceholderText(QStringLiteral("Primary DNS (e.g. 1.1.1.1)"));
    auto *dns2Edit = new QLineEdit(dnsCard);
    dns2Edit->setPlaceholderText(QStringLiteral("Secondary DNS (e.g. 9.9.9.9)"));
    auto *saveDnsBtn = new Velqi::Button(QStringLiteral("Save DNS"), Velqi::Button::Tonal, dnsCard);
    auto *httpProxyEdit = new QLineEdit(dnsCard);
    httpProxyEdit->setPlaceholderText(QStringLiteral("http://proxy:8080 (leave empty for direct)"));
    auto *httpsProxyEdit = new QLineEdit(dnsCard);
    httpsProxyEdit->setPlaceholderText(QStringLiteral("https://proxy:8080"));
    auto *saveProxyBtn = new Velqi::Button(QStringLiteral("Save Proxy"), Velqi::Button::Tonal, dnsCard);
    auto *vpnLbl = new QLabel(QStringLiteral("VPN: No active tun/wg/ppp interface detected."), dnsCard);

    dnsLay->addWidget(new QLabel(QStringLiteral("DNS Servers"), dnsCard), 0, 0);
    dnsLay->addWidget(dns1Edit, 0, 1);
    dnsLay->addWidget(dns2Edit, 0, 2);
    dnsLay->addWidget(saveDnsBtn, 0, 3);
    dnsLay->addWidget(new QLabel(QStringLiteral("HTTP / HTTPS Proxy"), dnsCard), 1, 0);
    dnsLay->addWidget(httpProxyEdit, 1, 1);
    dnsLay->addWidget(httpsProxyEdit, 1, 2);
    dnsLay->addWidget(saveProxyBtn, 1, 3);
    dnsLay->addWidget(vpnLbl, 2, 0, 1, 4);
    lay->addWidget(dnsCard);

    // Diagnostics
    lay->addSpacing(4);
    auto *diagHdr = new Velqi::SectionHeader(QStringLiteral("Diagnostics"), page);
    auto *diagOut = new QPlainTextEdit(page);
    diagOut->setReadOnly(true);
    diagOut->setMaximumHeight(140);
    diagOut->setFont(Velqi::Theme::instance().font(Velqi::TypeRole::Mono));
    diagOut->setPlaceholderText(QStringLiteral("Click 'Run Diagnostics' to test routes, gateway ping, and DNS resolution."));
    diagHdr->setAction(QStringLiteral("Run Diagnostics"), [diagOut]() {
        diagOut->setPlainText(runCmd(QStringLiteral("velqi-netmgr"), {QStringLiteral("diagnostics")}, 8000));
    });
    lay->addWidget(diagHdr);
    lay->addWidget(diagOut);

    auto refreshNet = [statusLabel, wifiInfo, wifiList, scanWifiBtn, connWifiBtn, ethIfaceCombo, dns1Edit, dns2Edit, httpProxyEdit, httpsProxyEdit, vpnLbl]() {
        const QString jsonStr = runCmd(QStringLiteral("velqi-netmgr"), {QStringLiteral("status-json")});
        const QJsonObject obj = QJsonDocument::fromJson(jsonStr.toUtf8()).object();
        const QString wifiIf = obj.value(QStringLiteral("wifi_iface")).toString();
        const QString gw = obj.value(QStringLiteral("gateway")).toString();
        const QString dns = obj.value(QStringLiteral("dns")).toString();

        const QStringList dnsParts = dns.split(',', Qt::SkipEmptyParts);
        if (!dnsParts.isEmpty() && dns1Edit->text().isEmpty()) dns1Edit->setText(dnsParts.value(0));
        if (dnsParts.size() > 1 && dns2Edit->text().isEmpty()) dns2Edit->setText(dnsParts.value(1));
        httpProxyEdit->setText(obj.value(QStringLiteral("http_proxy")).toString());
        httpsProxyEdit->setText(obj.value(QStringLiteral("https_proxy")).toString());

        QStringList summary;
        ethIfaceCombo->clear();
        QString wifiConnectedSsid;
        for (const QJsonValue &v : obj.value(QStringLiteral("interfaces")).toArray()) {
            const QJsonObject it = v.toObject();
            const QString name = it.value(QStringLiteral("name")).toString();
            const QString type = it.value(QStringLiteral("type")).toString();
            const QString ip4 = it.value(QStringLiteral("ip4")).toString();
            const QString st = it.value(QStringLiteral("state")).toString();
            summary.append(QStringLiteral("%1 (%2, %3%4)").arg(name, type, st, ip4.isEmpty() ? QString() : QStringLiteral(", ") + ip4));
            if (type == QLatin1String("ethernet")) ethIfaceCombo->addItem(name);
            if (type == QLatin1String("wifi")) wifiConnectedSsid = it.value(QStringLiteral("ssid")).toString();
        }
        statusLabel->setText(summary.isEmpty()
            ? QStringLiteral("No network interfaces detected.")
            : QStringLiteral("Interfaces: %1\nGateway: %2  ·  DNS: %3")
                .arg(summary.join(QStringLiteral("  |  ")),
                     gw.isEmpty() ? QStringLiteral("None") : gw,
                     dns.isEmpty() ? QStringLiteral("None") : dns));

        const bool hasWifi = !wifiIf.isEmpty();
        scanWifiBtn->setEnabled(hasWifi);
        connWifiBtn->setEnabled(hasWifi);
        wifiList->setEnabled(hasWifi);
        if (!hasWifi) {
            wifiInfo->setText(QStringLiteral("No Wi-Fi adapter detected on this system (Ethernet or USB Wi-Fi dongle required)."));
            wifiList->clear();
        } else {
            wifiInfo->setText(wifiConnectedSsid.isEmpty()
                ? QStringLiteral("Wi-Fi adapter %1 ready (not connected).").arg(wifiIf)
                : QStringLiteral("Connected to \"%1\" on %2.").arg(wifiConnectedSsid, wifiIf));
        }

        const QJsonArray vpns = obj.value(QStringLiteral("vpns")).toArray();
        if (vpns.isEmpty()) {
            vpnLbl->setText(QStringLiteral("VPN: No active WireGuard/OpenVPN/PPP tunnel detected."));
        } else {
            QStringList vl;
            for (const QJsonValue &v : vpns) {
                const QJsonObject vo = v.toObject();
                vl.append(QStringLiteral("%1 (%2)").arg(vo.value(QStringLiteral("name")).toString(), vo.value(QStringLiteral("ip4")).toString()));
            }
            vpnLbl->setText(QStringLiteral("Active VPN: ") + vl.join(QStringLiteral(", ")));
        }
    };

    connect(refreshBtn, &QAbstractButton::clicked, page, refreshNet);
    connect(scanWifiBtn, &QAbstractButton::clicked, page, [wifiList, wifiInfo]() {
        wifiInfo->setText(QStringLiteral("Scanning nearby Wi-Fi networks..."));
        wifiList->clear();
        const QString out = runCmd(QStringLiteral("velqi-netmgr"), {QStringLiteral("wifi-scan")}, 10000);
        const QJsonArray arr = QJsonDocument::fromJson(out.toUtf8()).array();
        for (const QJsonValue &v : arr) {
            const QJsonObject o = v.toObject();
            const QString ssid = o.value(QStringLiteral("ssid")).toString();
            const int sig = o.value(QStringLiteral("signal")).toInt();
            const QString sec = o.value(QStringLiteral("security")).toString();
            const bool saved = o.value(QStringLiteral("saved")).toBool();
            auto *item = new QListWidgetItem(QStringLiteral("%1   ·   %2%   ·   %3%4")
                .arg(ssid).arg(sig).arg(sec, saved ? QStringLiteral("  (Saved)") : QString()));
            item->setData(Qt::UserRole, ssid);
            item->setData(Qt::UserRole + 1, sec);
            wifiList->addItem(item);
        }
        wifiInfo->setText(QStringLiteral("Found %1 network(s).").arg(arr.size()));
    });
    connect(connWifiBtn, &QAbstractButton::clicked, page, [page, wifiList, wifiInfo, refreshNet]() {
        auto *it = wifiList->currentItem();
        if (!it) return;
        const QString ssid = it->data(Qt::UserRole).toString();
        const QString sec = it->data(Qt::UserRole + 1).toString();
        QString pass;
        if (sec != QLatin1String("Open")) {
            bool ok = false;
            pass = QInputDialog::getText(page, QStringLiteral("Connect to ") + ssid,
                                         QStringLiteral("Wi-Fi password:"), QLineEdit::Password, QString(), &ok);
            if (!ok) return;
        }
        int rc = 0;
        const QString out = runCmd(QStringLiteral("velqi-netmgr"), {QStringLiteral("wifi-connect"), ssid, pass}, 20000, &rc);
        wifiInfo->setText(out.trimmed());
        refreshNet();
    });
    connect(forgetWifiBtn, &QAbstractButton::clicked, page, [wifiList, wifiInfo]() {
        auto *it = wifiList->currentItem();
        if (!it) return;
        const QString ssid = it->data(Qt::UserRole).toString();
        runCmd(QStringLiteral("velqi-netmgr"), {QStringLiteral("wifi-forget"), ssid});
        wifiInfo->setText(QStringLiteral("Removed saved credentials for ") + ssid);
    });
    connect(discWifiBtn, &QAbstractButton::clicked, page, [refreshNet]() {
        runCmd(QStringLiteral("velqi-netmgr"), {QStringLiteral("wifi-disconnect")});
        refreshNet();
    });
    connect(applyEthBtn, &QAbstractButton::clicked, page, [ethIfaceCombo, ipModeCombo, cidrEdit, gwEdit, dns1Edit, ethMsg, refreshNet]() {
        const QString iface = ethIfaceCombo->currentText();
        if (iface.isEmpty()) { ethMsg->setText(QStringLiteral("No Ethernet interface available.")); return; }
        int rc = 0;
        QString out;
        if (ipModeCombo->currentIndex() == 0) {
            out = runCmd(QStringLiteral("velqi-netmgr"), {QStringLiteral("eth-dhcp"), iface}, 15000, &rc);
        } else {
            out = runCmd(QStringLiteral("velqi-netmgr"), {QStringLiteral("eth-static"), iface, cidrEdit->text().trimmed(),
                         gwEdit->text().trimmed(), dns1Edit->text().trimmed()}, 8000, &rc);
        }
        ethMsg->setText(out.trimmed());
        refreshNet();
    });
    connect(saveDnsBtn, &QAbstractButton::clicked, page, [dns1Edit, dns2Edit, ethMsg, refreshNet]() {
        ethMsg->setText(runCmd(QStringLiteral("velqi-netmgr"), {QStringLiteral("set-dns"), dns1Edit->text().trimmed(), dns2Edit->text().trimmed()}).trimmed());
        refreshNet();
    });
    connect(saveProxyBtn, &QAbstractButton::clicked, page, [httpProxyEdit, httpsProxyEdit, ethMsg]() {
        ethMsg->setText(runCmd(QStringLiteral("velqi-netmgr"), {QStringLiteral("set-proxy"), httpProxyEdit->text().trimmed(),
                               httpsProxyEdit->text().trimmed(), QStringLiteral("localhost,127.0.0.1")}).trimmed());
    });

    refreshNet();
    return page;
}

// ============================================================
// 7. BLUETOOTH
// ============================================================
QWidget *SettingsWindow::buildBluetoothPage() {
    QVBoxLayout *lay = nullptr;
    QWidget *page = makeScrollPage(m_stack, &lay);
    lay->addWidget(makePageTitle(QStringLiteral("Bluetooth"),
                                 QStringLiteral("Discover, pair, and manage nearby Bluetooth devices."), page));

    const QStringList hcis = QDir(QStringLiteral("/sys/class/bluetooth")).entryList({"hci*"}, QDir::Dirs);
    const bool hasBt = !hcis.isEmpty();

    auto *statusCard = new Velqi::Surface(Velqi::Surface::High, 10, page);
    auto *sl = new QHBoxLayout(statusCard);
    sl->setContentsMargins(14, 12, 14, 12);
    auto *stLbl = new QLabel(hasBt
        ? QStringLiteral("Bluetooth controller detected: %1").arg(hcis.join(QStringLiteral(", ")))
        : QStringLiteral("No Bluetooth adapter detected on this system. Connect a USB Bluetooth adapter to enable discovery and pairing."), statusCard);
    stLbl->setWordWrap(true);
    sl->addWidget(stLbl, 1);
    auto *btToggle = new Velqi::Switch(statusCard);
    btToggle->setEnabled(hasBt);
    sl->addWidget(btToggle);
    lay->addWidget(statusCard);

    auto *devList = new QListWidget(page);
    devList->setMaximumHeight(180);
    devList->setEnabled(hasBt);
    lay->addWidget(devList);

    auto *row = new QHBoxLayout();
    auto *scanBtn = new Velqi::Button(QStringLiteral("Scan Devices"), Velqi::Button::Outlined, page);
    auto *pairBtn = new Velqi::Button(QStringLiteral("Pair & Connect"), Velqi::Button::Filled, page);
    auto *remBtn = new Velqi::Button(QStringLiteral("Remove"), Velqi::Button::Text, page);
    scanBtn->setEnabled(hasBt);
    pairBtn->setEnabled(hasBt);
    remBtn->setEnabled(hasBt);
    row->addWidget(scanBtn);
    row->addWidget(pairBtn);
    row->addWidget(remBtn);
    row->addStretch(1);
    lay->addLayout(row);

    if (hasBt) {
        connect(btToggle, &Velqi::Switch::toggled, page, [stLbl](bool on) {
            runCmd(QStringLiteral("bluetoothctl"), {QStringLiteral("power"), on ? QStringLiteral("on") : QStringLiteral("off")});
            stLbl->setText(on ? QStringLiteral("Bluetooth powered on.") : QStringLiteral("Bluetooth powered off."));
        });
        connect(scanBtn, &QAbstractButton::clicked, page, [devList, stLbl]() {
            stLbl->setText(QStringLiteral("Scanning Bluetooth devices (5s)..."));
            runShell(QStringLiteral("timeout 5 bluetoothctl scan on >/dev/null 2>&1 || true"), 6500);
            const QString out = runCmd(QStringLiteral("bluetoothctl"), {QStringLiteral("devices")});
            devList->clear();
            for (const QString &ln : out.split('\n', Qt::SkipEmptyParts)) {
                if (ln.startsWith(QLatin1String("Device "))) {
                    auto *it = new QListWidgetItem(ln.mid(7));
                    it->setData(Qt::UserRole, ln.section(' ', 1, 1));
                    devList->addItem(it);
                }
            }
            stLbl->setText(QStringLiteral("Found %1 Bluetooth device(s).").arg(devList->count()));
        });
        connect(pairBtn, &QAbstractButton::clicked, page, [devList, stLbl]() {
            auto *it = devList->currentItem();
            if (!it) return;
            const QString mac = it->data(Qt::UserRole).toString();
            runCmd(QStringLiteral("bluetoothctl"), {QStringLiteral("pair"), mac}, 10000);
            const QString out = runCmd(QStringLiteral("bluetoothctl"), {QStringLiteral("connect"), mac}, 10000);
            stLbl->setText(out.trimmed().isEmpty() ? QStringLiteral("Connect attempted for ") + mac : out.trimmed());
        });
        connect(remBtn, &QAbstractButton::clicked, page, [devList, stLbl]() {
            auto *it = devList->currentItem();
            if (!it) return;
            const QString mac = it->data(Qt::UserRole).toString();
            runCmd(QStringLiteral("bluetoothctl"), {QStringLiteral("remove"), mac});
            delete it;
            stLbl->setText(QStringLiteral("Removed device ") + mac);
        });
    }

    return page;
}

// ============================================================
// 8. POWER & PERFORMANCE
// ============================================================
QWidget *SettingsWindow::buildPowerPage() {
    QVBoxLayout *lay = nullptr;
    QWidget *page = makeScrollPage(m_stack, &lay);
    lay->addWidget(makePageTitle(QStringLiteral("Power & Performance"),
                                 QStringLiteral("Power source and performance profiles."), page));

    // Battery readout
    QString batSummary = QStringLiteral("Desktop / AC Power — no battery detected.");
    QDir psDir(QStringLiteral("/sys/class/power_supply"));
    for (const QString &name : psDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        if (readFirstLine(psDir.filePath(name + QStringLiteral("/type"))) == QLatin1String("Battery")) {
            QString cap = readFirstLine(psDir.filePath(name + QStringLiteral("/capacity")));
            QString st = readFirstLine(psDir.filePath(name + QStringLiteral("/status")));
            batSummary = QStringLiteral("%1: %2% (%3)").arg(name, cap, st);
            break;
        }
    }
    const bool androidHost = Velqi::Platform::instance().isAndroid();
    if (androidHost) batSummary = Velqi::Platform::instance().androidBatterySummary();
    auto *batRow = new Velqi::PreferenceRow(QStringLiteral("battery"), QStringLiteral("Power supply"), batSummary, Velqi::PreferenceRow::Top, page);

    // Screen blank timeout (xset)
    const QString powConf = QDir::homePath() + QStringLiteral("/.config/velqi/power.conf");
    QSettings ps(powConf, QSettings::IniFormat);
    auto *timeoutCombo = new QComboBox(page);
    timeoutCombo->addItem(QStringLiteral("Never"), 0);
    timeoutCombo->addItem(QStringLiteral("5 minutes"), 300);
    timeoutCombo->addItem(QStringLiteral("10 minutes"), 600);
    timeoutCombo->addItem(QStringLiteral("15 minutes"), 900);
    timeoutCombo->addItem(QStringLiteral("30 minutes"), 1800);
    int curSec = ps.value(QStringLiteral("screen_timeout_sec"), 600).toInt();
    int tIdx = timeoutCombo->findData(curSec);
    timeoutCombo->setCurrentIndex(tIdx >= 0 ? tIdx : 2);
    auto *toRow = new Velqi::PreferenceRow(QStringLiteral("display"), QStringLiteral("Screen timeout"),
                                     QStringLiteral("Blank display after inactivity (X11 DPMS)"),
                                     Velqi::PreferenceRow::Middle, page);
    toRow->setTrailingWidget(timeoutCombo);
    connect(timeoutCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), page, [timeoutCombo, powConf](int idx) {
        const int sec = timeoutCombo->itemData(idx).toInt();
        QDir().mkpath(QFileInfo(powConf).absolutePath());
        QSettings s(powConf, QSettings::IniFormat);
        s.setValue(QStringLiteral("screen_timeout_sec"), sec);
        s.sync();
        if (sec <= 0) {
            QProcess::startDetached(QStringLiteral("xset"), {QStringLiteral("s"), QStringLiteral("off"), QStringLiteral("-dpms")});
        } else {
            QProcess::startDetached(QStringLiteral("xset"), {QStringLiteral("s"), QString::number(sec), QStringLiteral("+dpms"),
                                    QStringLiteral("dpms"), QString::number(sec), QString::number(sec), QString::number(sec)});
        }
    });

    // Suspend capability check
    const bool canSuspend = Velqi::PowerMenuDialog::suspendSupported();
    auto *suspBtn = new Velqi::Button(canSuspend ? QStringLiteral("Suspend Now") : QStringLiteral("Unsupported"), Velqi::Button::Outlined, page);
    suspBtn->setEnabled(canSuspend);
    connect(suspBtn, &QAbstractButton::clicked, page, []() {
        Velqi::PowerMenuDialog::executeAction(Velqi::PowerMenuDialog::Suspend);
    });
    auto *suspRow = new Velqi::PreferenceRow(QStringLiteral("sleep"), QStringLiteral("System suspend (S3 sleep)"),
                                       canSuspend ? QStringLiteral("Suspend to RAM is supported by firmware/kernel")
                                                  : QStringLiteral("Not supported by current firmware or hypervisor"),
                                       Velqi::PreferenceRow::Bottom, page);
    suspRow->setTrailingWidget(suspBtn);

    lay->addWidget(batRow);
    lay->addWidget(toRow);
    lay->addWidget(suspRow);
    if (androidHost) { toRow->hide(); suspRow->hide(); }

    // Adaptive Performance Profiles
    lay->addSpacing(6);
    lay->addWidget(new Velqi::SectionHeader(QStringLiteral("Adaptive performance mode"), page));
    auto &perf = Velqi::Performance::instance();
    const auto hw = perf.hardware();

    auto *hwBadge = new QLabel(QStringLiteral("Detected: %1 MiB RAM · %2 CPU core(s) · %3%4")
        .arg(hw.totalRamMb).arg(hw.cpuCores)
        .arg(hw.isVirtualized ? QStringLiteral("Virtual Machine") : QStringLiteral("Physical PC"),
             (!hw.hasHardwareGpu) ? QStringLiteral(" · Software 2D") : QString()), page);
    hwBadge->setWordWrap(true);
    lay->addWidget(hwBadge);

    auto *modeCombo = new QComboBox(page);
    modeCombo->addItem(QStringLiteral("Automatic (Recommended)"), static_cast<int>(Velqi::PerformanceMode::Automatic));
    modeCombo->addItem(QStringLiteral("Ultra Lite (<= 512 MB RAM / Low-end)"), static_cast<int>(Velqi::PerformanceMode::UltraLite));
    modeCombo->addItem(QStringLiteral("Power Saver (Battery / Low CPU)"), static_cast<int>(Velqi::PerformanceMode::PowerSaver));
    modeCombo->addItem(QStringLiteral("Balanced"), static_cast<int>(Velqi::PerformanceMode::Balanced));
    modeCombo->addItem(QStringLiteral("Performance (Full animations & caching)"), static_cast<int>(Velqi::PerformanceMode::Performance));
    modeCombo->setCurrentIndex(modeCombo->findData(static_cast<int>(perf.configuredMode())));

    auto *profRow = new Velqi::PreferenceRow(QStringLiteral("sysmon"), QStringLiteral("Performance profile"),
                                       QStringLiteral("Tunes animations, polling intervals, caches, and ZRAM behavior"),
                                       Velqi::PreferenceRow::Single, page);
    profRow->setTrailingWidget(modeCombo);
    connect(modeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), page, [modeCombo](int idx) {
        const auto m = static_cast<Velqi::PerformanceMode>(modeCombo->itemData(idx).toInt());
        Velqi::Performance::instance().setMode(m, true);
        QProcess::startDetached(QStringLiteral("velqi-perf-apply"), {QStringLiteral("--apply")});
    });
    lay->addWidget(profRow);

    return page;
}

// ============================================================
// 9. STORAGE
// ============================================================
QWidget *SettingsWindow::buildStoragePage() {
    QVBoxLayout *lay = nullptr;
    QWidget *page = makeScrollPage(m_stack, &lay);
    lay->addWidget(makePageTitle(QStringLiteral("Storage"),
                                 QStringLiteral("Block devices, partitions, mounted filesystems, and removable media."), page));

    auto *listHost = new QWidget(page);
    auto *listLay = new QVBoxLayout(listHost);
    listLay->setContentsMargins(0, 0, 0, 0);
    listLay->setSpacing(8);
    auto *msgLbl = new QLabel(page);

    auto refreshStorage = [listHost, listLay, msgLbl]() {
        while (QLayoutItem *it = listLay->takeAt(0)) {
            if (it->widget()) it->widget()->deleteLater();
            delete it;
        }
        const QString out = runCmd(QStringLiteral("lsblk"), {QStringLiteral("-J"), QStringLiteral("-b"),
                                   QStringLiteral("-o"), QStringLiteral("NAME,SIZE,FSTYPE,LABEL,MOUNTPOINT,RM,MODEL,TYPE")});
        const QJsonArray devs = QJsonDocument::fromJson(out.toUtf8()).object().value(QStringLiteral("blockdevices")).toArray();

        std::function<void(const QJsonObject &, bool)> addDev = [&](const QJsonObject &d, bool isChild) {
            const QString name = d.value(QStringLiteral("name")).toString();
            const QString type = d.value(QStringLiteral("type")).toString();
            if (name.startsWith(QLatin1String("loop")) || name.startsWith(QLatin1String("zram"))) return;
            const quint64 size = static_cast<quint64>(d.value(QStringLiteral("size")).toDouble());
            const QString fs = d.value(QStringLiteral("fstype")).toString();
            const QString label = d.value(QStringLiteral("label")).toString();
            const QString mp = d.value(QStringLiteral("mountpoint")).toString();
            const QString model = d.value(QStringLiteral("model")).toString().trimmed();
            const bool rem = d.value(QStringLiteral("rm")).toBool();

            auto *card = new Velqi::Surface(isChild ? Velqi::Surface::Default : Velqi::Surface::High, 10, listHost);
            auto *cl = new QHBoxLayout(card);
            cl->setContentsMargins(isChild ? 24 : 14, 10, 14, 10);
            cl->setSpacing(10);

            auto *col = new QVBoxLayout();
            col->setSpacing(2);
            QString title = QStringLiteral("/dev/%1  ·  %2").arg(name, formatBytes(size));
            if (!label.isEmpty()) title += QStringLiteral("  (%1)").arg(label);
            else if (!model.isEmpty()) title += QStringLiteral("  —  %1").arg(model);
            auto *tLbl = new QLabel(title, card);
            tLbl->setFont(Velqi::Theme::instance().font(Velqi::TypeRole::TitleMedium));
            QString sub = QStringLiteral("Type: %1%2%3")
                .arg(type,
                     fs.isEmpty() ? QString() : QStringLiteral(" · FS: ") + fs,
                     mp.isEmpty() ? QStringLiteral(" · Not mounted") : QStringLiteral(" · Mounted at ") + mp);
            if (rem) sub += QStringLiteral(" · Removable");
            auto *sLbl = new QLabel(sub, card);
            sLbl->setFont(Velqi::Theme::instance().font(Velqi::TypeRole::LabelMedium));
            col->addWidget(tLbl);
            col->addWidget(sLbl);
            cl->addLayout(col, 1);

            if (type == QLatin1String("part") && !fs.isEmpty() && fs != QLatin1String("swap")) {
                if (mp.isEmpty()) {
                    auto *mBtn = new Velqi::Button(QStringLiteral("Mount"), Velqi::Button::Outlined, card);
                    QObject::connect(mBtn, &QAbstractButton::clicked, card, [name, msgLbl]() {
                        QDir().mkpath(QStringLiteral("/mnt/") + name);
                        int rc = 0;
                        QString err = runCmd(QStringLiteral("mount"), {QStringLiteral("/dev/") + name, QStringLiteral("/mnt/") + name}, 5000, &rc);
                        msgLbl->setText(rc == 0 ? QStringLiteral("Mounted /dev/%1 at /mnt/%1").arg(name) : err.trimmed());
                    });
                    cl->addWidget(mBtn);
                } else if (mp.startsWith(QLatin1String("/mnt/")) || mp.startsWith(QLatin1String("/media/"))) {
                    auto *uBtn = new Velqi::Button(QStringLiteral("Unmount"), Velqi::Button::Outlined, card);
                    QObject::connect(uBtn, &QAbstractButton::clicked, card, [mp, msgLbl]() {
                        int rc = 0;
                        QString err = runCmd(QStringLiteral("umount"), {mp}, 5000, &rc);
                        msgLbl->setText(rc == 0 ? QStringLiteral("Unmounted ") + mp : err.trimmed());
                    });
                    cl->addWidget(uBtn);
                }
            }
            listLay->addWidget(card);
            for (const QJsonValue &ch : d.value(QStringLiteral("children")).toArray())
                addDev(ch.toObject(), true);
        };

        for (const QJsonValue &dv : devs) addDev(dv.toObject(), false);
        if (listLay->count() == 0)
            listLay->addWidget(new QLabel(QStringLiteral("No storage devices reported by lsblk."), listHost));
    };

    auto *topRow = new QHBoxLayout();
    auto *refBtn = new Velqi::Button(QStringLiteral("Rescan Disks"), Velqi::Button::Outlined, page);
    auto *instBtn = new Velqi::Button(QStringLiteral("Open Velqi Installer"), Velqi::Button::Tonal, page);
    connect(refBtn, &QAbstractButton::clicked, page, refreshStorage);
    connect(instBtn, &QAbstractButton::clicked, page, []() { QProcess::startDetached(QStringLiteral("velqi-installer"), {}); });
    topRow->addWidget(refBtn);
    topRow->addWidget(instBtn);
    topRow->addStretch(1);
    lay->addLayout(topRow);
    lay->addWidget(listHost);
    lay->addWidget(msgLbl);

    refreshStorage();
    return page;
}

// ============================================================
// 10. KEYBOARD & MOUSE
// ============================================================
QWidget *SettingsWindow::buildInputPage() {
    QVBoxLayout *lay = nullptr;
    QWidget *page = makeScrollPage(m_stack, &lay);
    lay->addWidget(makePageTitle(QStringLiteral("Keyboard & Mouse"),
                                 QStringLiteral("Keyboard layout, repeat rate, pointer sensitivity, touchpad, and shortcuts."), page));

    const QString inpConf = QDir::homePath() + QStringLiteral("/.config/velqi/input.conf");
    QSettings is(inpConf, QSettings::IniFormat);

    auto *kbCombo = new QComboBox(page);
    const QList<QPair<QString, QString>> layouts = {
        {QStringLiteral("us"), QStringLiteral("English (US)")},
        {QStringLiteral("gb"), QStringLiteral("English (UK)")},
        {QStringLiteral("de"), QStringLiteral("German (DE)")},
        {QStringLiteral("fr"), QStringLiteral("French (FR)")},
        {QStringLiteral("es"), QStringLiteral("Spanish (ES)")},
        {QStringLiteral("ro"), QStringLiteral("Romanian (RO)")},
        {QStringLiteral("it"), QStringLiteral("Italian (IT)")},
        {QStringLiteral("pt"), QStringLiteral("Portuguese (PT)")},
        {QStringLiteral("pl"), QStringLiteral("Polish (PL)")},
        {QStringLiteral("jp"), QStringLiteral("Japanese (JP)")}
    };
    for (const auto &l : layouts) kbCombo->addItem(l.second, l.first);
    const int kIdx = kbCombo->findData(is.value(QStringLiteral("keyboard_layout"), QStringLiteral("us")).toString());
    if (kIdx >= 0) kbCombo->setCurrentIndex(kIdx);

    auto *delaySpin = new QSpinBox(page);
    delaySpin->setRange(150, 1000);
    delaySpin->setSingleStep(50);
    delaySpin->setSuffix(QStringLiteral(" ms"));
    delaySpin->setValue(is.value(QStringLiteral("repeat_delay"), 350).toInt());

    auto *rateSpin = new QSpinBox(page);
    rateSpin->setRange(10, 60);
    rateSpin->setSuffix(QStringLiteral(" /sec"));
    rateSpin->setValue(is.value(QStringLiteral("repeat_rate"), 30).toInt());

    auto *sensSlider = new Velqi::Slider(page);
    sensSlider->setRange(1, 10);
    sensSlider->setFixedWidth(160);
    sensSlider->setValue(is.value(QStringLiteral("mouse_speed"), 5).toInt());

    auto *tapToggle = new Velqi::Switch(page);
    tapToggle->setChecked(is.value(QStringLiteral("touchpad_tap"), true).toBool());
    const bool hasTouchpad = runCmd(QStringLiteral("xinput"), {QStringLiteral("list"), QStringLiteral("--name-only")})
                                 .contains(QRegularExpression(QStringLiteral("touchpad|synaptics|elan|trackpad"), QRegularExpression::CaseInsensitiveOption));
    tapToggle->setEnabled(hasTouchpad);

    auto *r1 = new Velqi::PreferenceRow(QStringLiteral("keyboard"), QStringLiteral("Keyboard layout"), QStringLiteral("Active XKB keymap"), Velqi::PreferenceRow::Top, page);
    r1->setTrailingWidget(kbCombo);
    auto *r2 = new Velqi::PreferenceRow(QStringLiteral("keyboard"), QStringLiteral("Repeat delay"), QStringLiteral("Delay before a held key repeats"), Velqi::PreferenceRow::Middle, page);
    r2->setTrailingWidget(delaySpin);
    auto *r3 = new Velqi::PreferenceRow(QStringLiteral("keyboard"), QStringLiteral("Repeat rate"), QStringLiteral("Characters per second while held"), Velqi::PreferenceRow::Middle, page);
    r3->setTrailingWidget(rateSpin);
    auto *r4 = new Velqi::PreferenceRow(QStringLiteral("desktop"), QStringLiteral("Pointer sensitivity"), QStringLiteral("Mouse acceleration speed"), Velqi::PreferenceRow::Middle, page);
    r4->setTrailingWidget(sensSlider);
    auto *r5 = new Velqi::PreferenceRow(QStringLiteral("desktop"), QStringLiteral("Touchpad tap-to-click"),
                                  hasTouchpad ? QStringLiteral("Tap touchpad surface to left-click")
                                              : QStringLiteral("No touchpad detected on this system"),
                                  Velqi::PreferenceRow::Bottom, page);
    r5->setTrailingWidget(tapToggle);
    lay->addWidget(r1);
    lay->addWidget(r2);
    lay->addWidget(r3);
    lay->addWidget(r4);
    lay->addWidget(r5);

    auto applyInput = [inpConf, kbCombo, delaySpin, rateSpin, sensSlider, tapToggle]() {
        const QString code = kbCombo->currentData().toString();
        const int del = delaySpin->value();
        const int rat = rateSpin->value();
        const int spd = sensSlider->value();
        QDir().mkpath(QFileInfo(inpConf).absolutePath());
        QSettings s(inpConf, QSettings::IniFormat);
        s.setValue(QStringLiteral("keyboard_layout"), code);
        s.setValue(QStringLiteral("repeat_delay"), del);
        s.setValue(QStringLiteral("repeat_rate"), rat);
        s.setValue(QStringLiteral("mouse_speed"), spd);
        s.setValue(QStringLiteral("touchpad_tap"), tapToggle->isChecked());
        s.sync();
        QProcess::startDetached(QStringLiteral("setxkbmap"), {code});
        QProcess::startDetached(QStringLiteral("xset"), {QStringLiteral("r"), QStringLiteral("rate"), QString::number(del), QString::number(rat)});
        QProcess::startDetached(QStringLiteral("xset"), {QStringLiteral("m"), QStringLiteral("%1/5").arg(spd), QStringLiteral("4")});
    };
    connect(kbCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), page, [applyInput](int) { applyInput(); });
    connect(delaySpin, QOverload<int>::of(&QSpinBox::valueChanged), page, [applyInput](int) { applyInput(); });
    connect(rateSpin, QOverload<int>::of(&QSpinBox::valueChanged), page, [applyInput](int) { applyInput(); });
    connect(sensSlider, &Velqi::Slider::valueChanged, page, [applyInput](int) { applyInput(); });
    connect(tapToggle, &Velqi::Switch::toggled, page, [applyInput](bool) { applyInput(); });

    lay->addSpacing(6);
    lay->addWidget(new Velqi::SectionHeader(QStringLiteral("Desktop keyboard shortcuts"), page));
    auto *scCard = new Velqi::Surface(Velqi::Surface::Default, 10, page);
    auto *scLbl = new QLabel(QStringLiteral(
        "Super  —  Toggle Application Launcher\n"
        "Super + Left / Right  —  Snap window to left or right half\n"
        "Super + Up / Down  —  Maximize or minimize active window\n"
        "Super + D  —  Show desktop   ·   Super + L  —  Lock screen\n"
        "Ctrl + Alt + Left / Right  —  Switch workspace\n"
        "Ctrl + Alt + Delete  —  Power menu   ·   Alt + Tab  —  Switch windows"
    ), scCard);
    scLbl->setFont(Velqi::Theme::instance().font(Velqi::TypeRole::LabelMedium));
    auto *scl = new QVBoxLayout(scCard);
    scl->setContentsMargins(14, 12, 14, 12);
    scl->addWidget(scLbl);
    lay->addWidget(scCard);

    return page;
}

} // namespace VelqiSettings
