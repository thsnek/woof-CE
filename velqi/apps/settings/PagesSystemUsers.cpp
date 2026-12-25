#include "SettingsWindow.h"

#include <QComboBox>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QProcess>
#include <QSettings>

namespace VelqiSettings {

// ============================================================
// 11. APPLICATIONS
// ============================================================
QWidget *SettingsWindow::buildApplicationsPage() {
    QVBoxLayout *lay = nullptr;
    QWidget *page = makeScrollPage(m_stack, &lay);
    lay->addWidget(makePageTitle(QStringLiteral("Applications"),
                                 QStringLiteral("Default applications, startup items, and installed desktop apps."), page));

    const QString defConf = QDir::homePath() + QStringLiteral("/.config/velqi/defaults.conf");
    QSettings ds(defConf, QSettings::IniFormat);

    auto *browserCombo = new QComboBox(page);
    browserCombo->addItem(QStringLiteral("Firefox ESR"), QStringLiteral("firefox-esr"));
    if (QFile::exists(QStringLiteral("/usr/bin/chromium"))) browserCombo->addItem(QStringLiteral("Chromium"), QStringLiteral("chromium"));
    if (QFile::exists(QStringLiteral("/usr/bin/epiphany"))) browserCombo->addItem(QStringLiteral("GNOME Web (Epiphany)"), QStringLiteral("epiphany"));
    int bi = browserCombo->findData(ds.value(QStringLiteral("browser"), QStringLiteral("firefox-esr")).toString());
    if (bi >= 0) browserCombo->setCurrentIndex(bi);

    auto *fmCombo = new QComboBox(page);
    fmCombo->addItem(QStringLiteral("Velqi Files"), QStringLiteral("velqi-files"));

    auto *termCombo = new QComboBox(page);
    termCombo->addItem(QStringLiteral("Velqi Terminal"), QStringLiteral("velqi-terminal"));

    auto *r1 = new Velqi::PreferenceRow(QStringLiteral("globe"), QStringLiteral("Web browser"), QStringLiteral("Default handler for HTTP/HTTPS links"), Velqi::PreferenceRow::Top, page);
    r1->setTrailingWidget(browserCombo);
    auto *r2 = new Velqi::PreferenceRow(QStringLiteral("folder"), QStringLiteral("File manager"), QStringLiteral("Default directory browser"), Velqi::PreferenceRow::Middle, page);
    r2->setTrailingWidget(fmCombo);
    auto *r3 = new Velqi::PreferenceRow(QStringLiteral("terminal"), QStringLiteral("Terminal"), QStringLiteral("Default shell emulator"), Velqi::PreferenceRow::Bottom, page);
    r3->setTrailingWidget(termCombo);
    lay->addWidget(r1);
    lay->addWidget(r2);
    lay->addWidget(r3);

    connect(browserCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), page, [browserCombo, defConf](int idx) {
        const QString bin = browserCombo->itemData(idx).toString();
        QDir().mkpath(QFileInfo(defConf).absolutePath());
        QSettings s(defConf, QSettings::IniFormat);
        s.setValue(QStringLiteral("browser"), bin);
        s.sync();
        QFile f(QStringLiteral("/usr/local/bin/defaultbrowser"));
        if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            f.write(QStringLiteral("#!/bin/sh\nexec %1 \"$@\"\n").arg(bin).toUtf8());
            f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner |
                             QFileDevice::ReadGroup | QFileDevice::ExeGroup | QFileDevice::ReadOther | QFileDevice::ExeOther);
        }
    });

    // Startup Applications
    lay->addSpacing(6);
    auto *autoHdr = new Velqi::SectionHeader(QStringLiteral("Startup applications"), page);
    auto *autoList = new QListWidget(page);
    autoList->setMaximumHeight(120);
    const QString autoDirPath = QDir::homePath() + QStringLiteral("/.config/autostart");
    auto refreshAutostart = [autoList, autoDirPath]() {
        autoList->clear();
        QDir d(autoDirPath);
        for (const QFileInfo &fi : d.entryInfoList({"*.desktop"}, QDir::Files, QDir::Name)) {
            auto *it = new QListWidgetItem(fi.baseName());
            it->setData(Qt::UserRole, fi.absoluteFilePath());
            autoList->addItem(it);
        }
        if (autoList->count() == 0)
            autoList->addItem(QStringLiteral("No custom startup applications configured"));
    };
    autoHdr->setAction(QStringLiteral("Add startup app"), [page, autoDirPath, refreshAutostart]() {
        bool ok = false;
        const QString cmd = QInputDialog::getText(page, QStringLiteral("Add Startup Application"),
                                                  QStringLiteral("Command to run on login:"), QLineEdit::Normal, QString(), &ok);
        if (!ok || cmd.trimmed().isEmpty()) return;
        QDir().mkpath(autoDirPath);
        const QString safe = cmd.trimmed().section(' ', 0, 0).section('/', -1);
        QFile f(autoDirPath + '/' + safe + QStringLiteral(".desktop"));
        if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            f.write(QStringLiteral("[Desktop Entry]\nType=Application\nName=%1\nExec=%2\n").arg(safe, cmd.trimmed()).toUtf8());
        }
        refreshAutostart();
    });
    lay->addWidget(autoHdr);
    lay->addWidget(autoList);
    auto *rmAutoBtn = new Velqi::Button(QStringLiteral("Remove Selected Startup Item"), Velqi::Button::Text, page);
    connect(rmAutoBtn, &QAbstractButton::clicked, page, [autoList, refreshAutostart]() {
        auto *it = autoList->currentItem();
        if (!it) return;
        const QString p = it->data(Qt::UserRole).toString();
        if (!p.isEmpty()) { QFile::remove(p); refreshAutostart(); }
    });
    lay->addWidget(rmAutoBtn, 0, Qt::AlignLeft);

    // Installed Desktop Applications
    lay->addSpacing(4);
    auto *instHdr = new Velqi::SectionHeader(QStringLiteral("Installed applications"), page);
    instHdr->setAction(QStringLiteral("Open Velqi Store"), []() { QProcess::startDetached(QStringLiteral("velqi-store"), {}); });
    lay->addWidget(instHdr);
    auto *appList = new QListWidget(page);
    appList->setMaximumHeight(160);
    for (const QString &dirPath : {QStringLiteral("/usr/share/applications"), QStringLiteral("/usr/local/share/applications")}) {
        for (const QFileInfo &fi : QDir(dirPath).entryInfoList({"*.desktop"}, QDir::Files, QDir::Name)) {
            const QString txt = readFileAll(fi.absoluteFilePath());
            if (txt.contains(QLatin1String("NoDisplay=true"))) continue;
            QString name = fi.baseName();
            for (const QString &ln : txt.split('\n')) {
                if (ln.startsWith(QLatin1String("Name="))) { name = ln.mid(5).trimmed(); break; }
            }
            appList->addItem(QStringLiteral("%1  (%2)").arg(name, fi.fileName()));
        }
    }
    lay->addWidget(appList);

    refreshAutostart();
    return page;
}

// ============================================================
// 12. USERS
// ============================================================
QWidget *SettingsWindow::buildUsersPage() {
    QVBoxLayout *lay = nullptr;
    QWidget *page = makeScrollPage(m_stack, &lay);
    lay->addWidget(makePageTitle(QStringLiteral("Users"),
                                 QStringLiteral("Local system accounts, passwords, administrator privileges, and session control."), page));

    auto *userList = new QListWidget(page);
    userList->setMaximumHeight(160);
    auto *msgLbl = new QLabel(page);
    msgLbl->setWordWrap(true);

    auto refreshUsers = [userList]() {
        userList->clear();
        const QString groups = readFileAll(QStringLiteral("/etc/group"));
        for (const QString &ln : readFileAll(QStringLiteral("/etc/passwd")).split('\n', Qt::SkipEmptyParts)) {
            const QStringList parts = ln.split(':');
            if (parts.size() < 7) continue;
            const QString name = parts[0];
            const int uid = parts[2].toInt();
            if (uid != 0 && (uid < 1000 || uid >= 65530)) continue;
            bool isAdmin = (uid == 0) || groups.contains(QStringLiteral("sudo:") + name) || groups.contains(QStringLiteral("wheel:") + name);
            auto *it = new QListWidgetItem(QStringLiteral("%1  (UID %2 · %3)").arg(name).arg(uid).arg(isAdmin ? QStringLiteral("Administrator") : QStringLiteral("Standard")));
            it->setData(Qt::UserRole, name);
            it->setData(Qt::UserRole + 1, uid);
            userList->addItem(it);
        }
    };

    auto *btnRow = new QHBoxLayout();
    auto *addBtn = new Velqi::Button(QStringLiteral("Add User"), Velqi::Button::Filled, page);
    auto *pwBtn = new Velqi::Button(QStringLiteral("Change Password"), Velqi::Button::Outlined, page);
    auto *delBtn = new Velqi::Button(QStringLiteral("Delete User"), Velqi::Button::Danger, page);
    auto *pwrBtn = new Velqi::Button(QStringLiteral("Power Menu"), Velqi::Button::Tonal, page);
    btnRow->addWidget(addBtn);
    btnRow->addWidget(pwBtn);
    btnRow->addWidget(delBtn);
    btnRow->addStretch(1);
    btnRow->addWidget(pwrBtn);

    connect(addBtn, &QAbstractButton::clicked, page, [page, msgLbl, refreshUsers]() {
        bool ok = false;
        const QString uname = QInputDialog::getText(page, QStringLiteral("Create User"),
                                                    QStringLiteral("Username (lowercase letters/digits):"), QLineEdit::Normal, QString(), &ok).trimmed();
        if (!ok || uname.isEmpty()) return;
        const QString pw = QInputDialog::getText(page, QStringLiteral("Set Password for ") + uname,
                                                 QStringLiteral("Password:"), QLineEdit::Password, QString(), &ok);
        if (!ok) return;
        int rc = 0;
        QString out = runCmd(QStringLiteral("useradd"), {QStringLiteral("-m"), QStringLiteral("-s"), QStringLiteral("/bin/bash"), uname}, 4000, &rc);
        if (rc != 0) { msgLbl->setText(QStringLiteral("Could not create user: ") + out.trimmed()); return; }
        if (!pw.isEmpty()) {
            QProcess p;
            p.start(QStringLiteral("chpasswd"), QStringList());
            p.write(QStringLiteral("%1:%2\n").arg(uname, pw).toUtf8());
            p.closeWriteChannel();
            p.waitForFinished(3000);
        }
        msgLbl->setText(QStringLiteral("Created user account '%1'.").arg(uname));
        refreshUsers();
    });

    connect(pwBtn, &QAbstractButton::clicked, page, [page, userList, msgLbl]() {
        auto *it = userList->currentItem();
        if (!it) { msgLbl->setText(QStringLiteral("Select a user first.")); return; }
        const QString uname = it->data(Qt::UserRole).toString();
        bool ok = false;
        const QString pw = QInputDialog::getText(page, QStringLiteral("Change Password for ") + uname,
                                                 QStringLiteral("New password:"), QLineEdit::Password, QString(), &ok);
        if (!ok || pw.isEmpty()) return;
        QProcess p;
        p.start(QStringLiteral("chpasswd"), QStringList());
        p.write(QStringLiteral("%1:%2\n").arg(uname, pw).toUtf8());
        p.closeWriteChannel();
        p.waitForFinished(3000);
        msgLbl->setText(p.exitCode() == 0 ? QStringLiteral("Updated password for '%1'.").arg(uname)
                                          : QStringLiteral("Password update failed (root privileges required)."));
    });

    connect(delBtn, &QAbstractButton::clicked, page, [page, userList, msgLbl, refreshUsers]() {
        auto *it = userList->currentItem();
        if (!it) return;
        const QString uname = it->data(Qt::UserRole).toString();
        if (uname == QLatin1String("root")) { msgLbl->setText(QStringLiteral("Cannot delete the root account.")); return; }
        if (!Velqi::ConfirmDialog::ask(page, QStringLiteral("Delete User"),
                                       QStringLiteral("Delete user '%1' and their home directory?").arg(uname),
                                       QStringLiteral("Delete"), true)) return;
        int rc = 0;
        QString out = runCmd(QStringLiteral("userdel"), {QStringLiteral("-r"), uname}, 5000, &rc);
        msgLbl->setText(rc == 0 ? QStringLiteral("Deleted user '%1'.").arg(uname) : out.trimmed());
        refreshUsers();
    });

    connect(pwrBtn, &QAbstractButton::clicked, page, [page]() {
        Velqi::PowerMenuDialog dlg(page);
        if (dlg.exec() == QDialog::Accepted) Velqi::PowerMenuDialog::executeAction(dlg.selectedAction());
    });

    lay->addWidget(userList);
    lay->addLayout(btnRow);
    lay->addWidget(msgLbl);
    refreshUsers();
    return page;
}

// ============================================================
// 13. SECURITY
// ============================================================
QWidget *SettingsWindow::buildSecurityPage() {
    QVBoxLayout *lay = nullptr;
    QWidget *page = makeScrollPage(m_stack, &lay);
    lay->addWidget(makePageTitle(QStringLiteral("Security"),
                                 QStringLiteral("Host firewall (iptables), package signing verification, and screen lock."), page));

    const QJsonObject fwObj = QJsonDocument::fromJson(runCmd(QStringLiteral("velqi-firewall"), {QStringLiteral("status")}).toUtf8()).object();
    const bool fwAvail = fwObj.value(QStringLiteral("available")).toBool(true);
    const bool fwOn = fwObj.value(QStringLiteral("enabled")).toBool(false);

    auto *fwToggle = new Velqi::Switch(page);
    fwToggle->setEnabled(fwAvail);
    fwToggle->setChecked(fwOn);
    auto *fwMsg = new QLabel(page);
    auto *fwRow = new Velqi::PreferenceRow(QStringLiteral("shield"), QStringLiteral("Host firewall"),
                                     fwAvail ? QStringLiteral("Block unsolicited incoming traffic (persists across reboots)")
                                             : QStringLiteral("iptables is not installed on this system"),
                                     Velqi::PreferenceRow::Top, page);
    fwRow->setTrailingWidget(fwToggle);
    connect(fwToggle, &Velqi::Switch::toggled, page, [fwMsg](bool on) {
        fwMsg->setText(runCmd(QStringLiteral("velqi-firewall"), {on ? QStringLiteral("enable") : QStringLiteral("disable")}).trimmed());
    });

    const bool hasKey = QFile::exists(QStringLiteral("/etc/velqi/keys/release.pub"));
    auto *sigBadge = new Velqi::StatusBadge(hasKey ? QStringLiteral("Ed25519 Verified") : QStringLiteral("Key Missing"),
                                            hasKey ? Velqi::StatusBadge::Positive : Velqi::StatusBadge::Warning, page);
    auto *sigRow = new Velqi::PreferenceRow(QStringLiteral("lock"), QStringLiteral("Package & update signatures"),
                                      QStringLiteral("Verify repository manifests with /etc/velqi/keys/release.pub"),
                                      Velqi::PreferenceRow::Middle, page);
    sigRow->setTrailingWidget(sigBadge);

    auto *lockBtn = new Velqi::Button(QStringLiteral("Lock Screen Now"), Velqi::Button::Outlined, page);
    connect(lockBtn, &QAbstractButton::clicked, page, []() { Velqi::Ipc::requestLock(); });
    auto *lockRow = new Velqi::PreferenceRow(QStringLiteral("lock"), QStringLiteral("Session lock"),
                                       QStringLiteral("Lock immediately with system password authentication"),
                                       Velqi::PreferenceRow::Bottom, page);
    lockRow->setTrailingWidget(lockBtn);

    lay->addWidget(fwRow);
    lay->addWidget(sigRow);
    lay->addWidget(lockRow);

    // Allowed firewall ports
    lay->addSpacing(6);
    lay->addWidget(new Velqi::SectionHeader(QStringLiteral("Allowed incoming ports"), page));
    auto *portRow = new QHBoxLayout();
    auto *portEdit = new QLineEdit(page);
    portEdit->setPlaceholderText(QStringLiteral("e.g. 22/tcp or 8080/tcp"));
    auto *allowBtn = new Velqi::Button(QStringLiteral("Allow Port"), Velqi::Button::Tonal, page);
    auto *portsLbl = new QLabel(QStringLiteral("Current rules: ") +
                                (fwObj.value(QStringLiteral("allowed")).toString().isEmpty()
                                     ? QStringLiteral("None (all inbound blocked when enabled)")
                                     : fwObj.value(QStringLiteral("allowed")).toString()), page);
    connect(allowBtn, &QAbstractButton::clicked, page, [portEdit, portsLbl, fwMsg]() {
        const QString spec = portEdit->text().trimmed();
        if (spec.isEmpty()) return;
        fwMsg->setText(runCmd(QStringLiteral("velqi-firewall"), {QStringLiteral("allow"), spec}).trimmed());
        portEdit->clear();
        const QJsonObject o = QJsonDocument::fromJson(runCmd(QStringLiteral("velqi-firewall"), {QStringLiteral("status")}).toUtf8()).object();
        portsLbl->setText(QStringLiteral("Current rules: ") + o.value(QStringLiteral("allowed")).toString());
    });
    portRow->addWidget(portEdit, 1);
    portRow->addWidget(allowBtn);
    lay->addLayout(portRow);
    lay->addWidget(portsLbl);
    lay->addWidget(fwMsg);
    return page;
}

// ============================================================
// 14. DATE & TIME
// ============================================================
QWidget *SettingsWindow::buildDateTimePage() {
    QVBoxLayout *lay = nullptr;
    QWidget *page = makeScrollPage(m_stack, &lay);
    lay->addWidget(makePageTitle(QStringLiteral("Date & Time"),
                                 QStringLiteral("System time zone, clock format, and automatic network time sync."), page));

    const QString dtConf = QDir::homePath() + QStringLiteral("/.config/velqi/datetime.conf");
    QSettings ds(dtConf, QSettings::IniFormat);

    auto *tzCombo = new QComboBox(page);
    const QStringList commonTz = {
        QStringLiteral("UTC"), QStringLiteral("Europe/Bucharest"), QStringLiteral("Europe/London"),
        QStringLiteral("Europe/Berlin"), QStringLiteral("Europe/Paris"), QStringLiteral("America/New_York"),
        QStringLiteral("America/Chicago"), QStringLiteral("America/Denver"), QStringLiteral("America/Los_Angeles"),
        QStringLiteral("Asia/Tokyo"), QStringLiteral("Asia/Singapore"), QStringLiteral("Australia/Sydney")
    };
    tzCombo->addItems(commonTz);
    QString curTz = readFirstLine(QStringLiteral("/etc/timezone"));
    if (curTz.isEmpty()) curTz = QStringLiteral("UTC");
    if (tzCombo->findText(curTz) < 0) tzCombo->addItem(curTz);
    tzCombo->setCurrentText(curTz);

    auto *fmtSeg = new Velqi::SegmentedControl({QStringLiteral("24-hour"), QStringLiteral("12-hour")}, page);
    fmtSeg->setFixedSize(164, 30);
    fmtSeg->setCurrentIndex(ds.value(QStringLiteral("format_12h"), false).toBool() ? 1 : 0);

    auto *syncBtn = new Velqi::Button(QStringLiteral("Sync Now"), Velqi::Button::Outlined, page);
    auto *msgLbl = new QLabel(QStringLiteral("Current system time: ") + QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss")), page);

    auto *r1 = new Velqi::PreferenceRow(QStringLiteral("globe"), QStringLiteral("Time zone"), QStringLiteral("Persisted to /etc/localtime and /etc/timezone"), Velqi::PreferenceRow::Top, page);
    r1->setTrailingWidget(tzCombo);
    auto *r2 = new Velqi::PreferenceRow(QStringLiteral("calendar"), QStringLiteral("Clock format"), QStringLiteral("Display 24-hour or AM/PM time on the shelf"), Velqi::PreferenceRow::Middle, page);
    r2->setTrailingWidget(fmtSeg);
    auto *r3 = new Velqi::PreferenceRow(QStringLiteral("network"), QStringLiteral("Network time sync"), QStringLiteral("Synchronize clock using NTP / HTTP time"), Velqi::PreferenceRow::Bottom, page);
    r3->setTrailingWidget(syncBtn);

    connect(tzCombo, &QComboBox::currentTextChanged, page, [msgLbl](const QString &tz) {
        const QString zf = QStringLiteral("/usr/share/zoneinfo/") + tz;
        if (!QFile::exists(zf)) { msgLbl->setText(QStringLiteral("Zoneinfo file not installed for ") + tz); return; }
        runShell(QStringLiteral("ln -sf '%1' /etc/localtime && echo '%2' > /etc/timezone").arg(zf, tz));
        msgLbl->setText(QStringLiteral("Time zone set to %1.").arg(tz));
    });
    connect(fmtSeg, &Velqi::SegmentedControl::currentChanged, page, [dtConf](int idx) {
        QDir().mkpath(QFileInfo(dtConf).absolutePath());
        QSettings s(dtConf, QSettings::IniFormat);
        s.setValue(QStringLiteral("format_12h"), idx == 1);
        s.sync();
        Velqi::Ipc::notifyDesktopChanged();
    });
    connect(syncBtn, &QAbstractButton::clicked, page, [msgLbl]() {
        int rc = 0;
        runShell(QStringLiteral("ntpdate -u pool.ntp.org 2>/dev/null || busybox ntpd -q -n -p pool.ntp.org 2>/dev/null || date -s \"$(curl -sI https://deb.debian.org | awk -F': ' '/^[Dd]ate:/{print $2; exit}')\""), 8000, &rc);
        msgLbl->setText(rc == 0 ? QStringLiteral("Clock synchronized: ") + QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"))
                                : QStringLiteral("Time sync requires active internet connectivity and root privileges."));
    });

    lay->addWidget(r1);
    lay->addWidget(r2);
    lay->addWidget(r3);
    lay->addWidget(msgLbl);
    return page;
}

// ============================================================
// 15. LANGUAGE & REGION
// ============================================================
QWidget *SettingsWindow::buildLocalePage() {
    QVBoxLayout *lay = nullptr;
    QWidget *page = makeScrollPage(m_stack, &lay);
    lay->addWidget(makePageTitle(QStringLiteral("Language & Region"),
                                 QStringLiteral("System locale and regional number/date conventions."), page));

    auto *locCombo = new QComboBox(page);
    const QString rawLocs = runCmd(QStringLiteral("locale"), {QStringLiteral("-a")});
    for (const QString &ln : rawLocs.split('\n', Qt::SkipEmptyParts)) {
        const QString s = ln.trimmed();
        if (s.contains(QLatin1String("utf8"), Qt::CaseInsensitive) || s.contains(QLatin1String("UTF-8"), Qt::CaseInsensitive) || s == QLatin1String("C"))
            locCombo->addItem(s);
    }
    if (locCombo->count() == 0) locCombo->addItems({QStringLiteral("en_US.UTF-8"), QStringLiteral("C.UTF-8")});
    const QString curLang = qEnvironmentVariable("LANG", QStringLiteral("en_US.UTF-8"));
    if (locCombo->findText(curLang) >= 0) locCombo->setCurrentText(curLang);

    auto *msgLbl = new QLabel(QStringLiteral("Active LANG: ") + curLang, page);
    auto *applyBtn = new Velqi::Button(QStringLiteral("Save Locale"), Velqi::Button::Filled, page);
    auto *r1 = new Velqi::PreferenceRow(QStringLiteral("globe"), QStringLiteral("System locale"),
                                  QStringLiteral("Persisted to /etc/default/locale and /etc/profile.d/velqi-locale.sh"),
                                  Velqi::PreferenceRow::Single, page);
    r1->setTrailingWidget(locCombo);
    connect(applyBtn, &QAbstractButton::clicked, page, [locCombo, msgLbl]() {
        const QString loc = locCombo->currentText();
        runShell(QStringLiteral("mkdir -p /etc/default /etc/profile.d && printf 'LANG=%1\\nLC_ALL=%1\\n' > /etc/default/locale && printf 'export LANG=%1\\n' > /etc/profile.d/velqi-locale.sh").arg(loc));
        msgLbl->setText(QStringLiteral("Locale saved as %1 (takes full effect on next session).").arg(loc));
    });

    lay->addWidget(r1);
    lay->addWidget(applyBtn, 0, Qt::AlignLeft);
    lay->addWidget(msgLbl);
    return page;
}

// ============================================================
// 16. HARDWARE & DRIVERS
// ============================================================
QWidget *SettingsWindow::buildHardwarePage() {
    QVBoxLayout *lay = nullptr;
    QWidget *page = makeScrollPage(m_stack, &lay);
    lay->addWidget(makePageTitle(QStringLiteral("Hardware & Drivers"),
                                 QStringLiteral("Detected PCI/USB devices, active kernel drivers, sensors, printers, and missing driver check."), page));

    auto *diagBox = new QPlainTextEdit(page);
    diagBox->setReadOnly(true);
    diagBox->setMinimumHeight(300);
    diagBox->setFont(Velqi::Theme::instance().font(Velqi::TypeRole::Mono));

    auto scanHw = [diagBox]() {
        QString report;
        const QString pci = runCmd(QStringLiteral("lspci"), {QStringLiteral("-k")});
        report += QStringLiteral("=== PCI Devices & Kernel Drivers ===\n") + (pci.isEmpty() ? QStringLiteral("lspci not available\n") : pci);

        // Identify PCI devices with no kernel driver
        QStringList unbound;
        const QStringList lines = pci.split('\n');
        for (int i = 0; i < lines.size(); ++i) {
            if (!lines[i].isEmpty() && !lines[i].startsWith('\t') && !lines[i].startsWith(' ')) {
                bool hasDrv = false;
                for (int j = i + 1; j < lines.size() && (lines[j].startsWith('\t') || lines[j].startsWith(' ')); ++j) {
                    if (lines[j].contains(QLatin1String("Kernel driver in use:"))) { hasDrv = true; break; }
                }
                if (!hasDrv && !lines[i].contains(QLatin1String("Host bridge")) && !lines[i].contains(QLatin1String("ISA bridge")) &&
                    !lines[i].contains(QLatin1String("PCI bridge")))
                    unbound.append(lines[i]);
            }
        }
        report += QStringLiteral("\n=== Devices Without an Active Kernel Driver ===\n");
        report += unbound.isEmpty() ? QStringLiteral("None — all detected peripheral devices have active drivers.\n")
                                    : unbound.join('\n') + '\n';

        const QString usb = runCmd(QStringLiteral("lsusb"));
        report += QStringLiteral("\n=== USB Devices ===\n") + (usb.isEmpty() ? QStringLiteral("No USB devices / lsusb unavailable\n") : usb);

        // Hardware thermal sensors
        report += QStringLiteral("\n=== Hardware Sensors (/sys/class/hwmon) ===\n");
        QDir hwDir(QStringLiteral("/sys/class/hwmon"));
        QStringList sens;
        for (const QString &h : hwDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
            QString name = readFirstLine(hwDir.filePath(h + QStringLiteral("/name")));
            QString temp = readFirstLine(hwDir.filePath(h + QStringLiteral("/temp1_input")));
            if (!temp.isEmpty())
                sens.append(QStringLiteral("%1: %2 °C").arg(name, QString::number(temp.toDouble() / 1000.0, 'f', 1)));
        }
        report += sens.isEmpty() ? QStringLiteral("No thermal sensors exposed by hardware/VM.\n") : sens.join('\n') + '\n';

        // Printers
        const QString prn = runCmd(QStringLiteral("lpstat"), {QStringLiteral("-p")});
        report += QStringLiteral("\n=== Printers ===\n") + (prn.trimmed().isEmpty() ? QStringLiteral("No printers configured (install CUPS driver pack via Velqi Store if needed).\n") : prn);

        diagBox->setPlainText(report);
    };

    auto *btns = new QHBoxLayout();
    auto *rescanBtn = new Velqi::Button(QStringLiteral("Rescan Hardware"), Velqi::Button::Outlined, page);
    auto *storeBtn = new Velqi::Button(QStringLiteral("Firmware & Driver Packs in Store"), Velqi::Button::Tonal, page);
    connect(rescanBtn, &QAbstractButton::clicked, page, scanHw);
    connect(storeBtn, &QAbstractButton::clicked, page, []() { QProcess::startDetached(QStringLiteral("velqi-store"), {}); });
    btns->addWidget(rescanBtn);
    btns->addWidget(storeBtn);
    btns->addStretch(1);

    lay->addLayout(btns);
    lay->addWidget(diagBox, 1);
    scanHw();
    return page;
}

// ============================================================
// 17. UPDATES & RECOVERY
// ============================================================
QWidget *SettingsWindow::buildUpdatesRecoveryPage() {
    QVBoxLayout *lay = nullptr;
    QWidget *page = makeScrollPage(m_stack, &lay);
    lay->addWidget(makePageTitle(QStringLiteral("Updates & Recovery"),
                                 QStringLiteral("A/B system updates, update channel, rollback, system diagnostics, and OS installation."), page));

    auto *chanCombo = new QComboBox(page);
    chanCombo->addItems({QStringLiteral("stable"), QStringLiteral("beta")});
    QString curChan = QStringLiteral("stable");
    for (const QString &ln : readFileAll(QStringLiteral("/etc/velqi/update.conf")).split('\n')) {
        if (ln.startsWith(QLatin1String("CHANNEL="))) curChan = ln.mid(8).trimmed().remove('"');
    }
    chanCombo->setCurrentText(curChan);

    auto *msgLbl = new QLabel(page);
    msgLbl->setWordWrap(true);

    auto *r1 = new Velqi::PreferenceRow(QStringLiteral("update"), QStringLiteral("Update channel"), QStringLiteral("Select release stream for velqi-sysupdate"), Velqi::PreferenceRow::Top, page);
    r1->setTrailingWidget(chanCombo);
    connect(chanCombo, &QComboBox::currentTextChanged, page, [msgLbl](const QString &ch) {
        runShell(QStringLiteral("mkdir -p /etc/velqi && printf 'CHANNEL=%1\\n' > /etc/velqi/update.conf").arg(ch));
        msgLbl->setText(QStringLiteral("Update channel switched to %1.").arg(ch));
    });

    auto *openUpdBtn = new Velqi::Button(QStringLiteral("Open Software Updates"), Velqi::Button::Filled, page);
    connect(openUpdBtn, &QAbstractButton::clicked, page, []() { QProcess::startDetached(QStringLiteral("velqi-updates"), {}); });
    auto *r2 = new Velqi::PreferenceRow(QStringLiteral("update"), QStringLiteral("System updates & A/B rollback"),
                                  QStringLiteral("Check for signed updates or roll back to the previous OS slot"),
                                  Velqi::PreferenceRow::Middle, page);
    r2->setTrailingWidget(openUpdBtn);

    auto *diagBtn = new Velqi::Button(QStringLiteral("Export Diagnostics"), Velqi::Button::Outlined, page);
    connect(diagBtn, &QAbstractButton::clicked, page, [msgLbl]() {
        const QString dest = QDir::homePath() + QStringLiteral("/velqi-diagnostics.txt");
        runShell(QStringLiteral("{ uname -a; echo ---; free -h; echo ---; lsblk; echo ---; lspci -k; echo ---; ip -brief addr; echo ---; cat /tmp/velqi-boot-profile.log 2>/dev/null; } > '%1'").arg(dest));
        msgLbl->setText(QStringLiteral("Diagnostics exported to ") + dest);
    });
    auto *r3 = new Velqi::PreferenceRow(QStringLiteral("wrench"), QStringLiteral("System diagnostics report"),
                                  QStringLiteral("Save kernel, memory, PCI, network, and boot logs to your home folder"),
                                  Velqi::PreferenceRow::Middle, page);
    r3->setTrailingWidget(diagBtn);

    auto *resetBtn = new Velqi::Button(QStringLiteral("Reset Settings"), Velqi::Button::Danger, page);
    connect(resetBtn, &QAbstractButton::clicked, page, [page, msgLbl]() {
        if (!Velqi::ConfirmDialog::ask(page, QStringLiteral("Reset Desktop Settings"),
                                       QStringLiteral("Reset appearance, desktop shelf, and input preferences to Velqi OS defaults?"),
                                       QStringLiteral("Reset"), true)) return;
        QDir(QDir::homePath() + QStringLiteral("/.config/velqi")).removeRecursively();
        Velqi::Theme::instance().reload();
        Velqi::Theme::instance().setDark(true, true);
        Velqi::Ipc::notifyDesktopChanged();
        msgLbl->setText(QStringLiteral("Desktop settings restored to defaults."));
    });
    auto *r4 = new Velqi::PreferenceRow(QStringLiteral("reboot"), QStringLiteral("Reset desktop preferences"),
                                  QStringLiteral("Restore default theme, shelf layout, and user config without erasing files"),
                                  Velqi::PreferenceRow::Bottom, page);
    r4->setTrailingWidget(resetBtn);

    lay->addWidget(r1);
    lay->addWidget(r2);
    lay->addWidget(r3);
    lay->addWidget(r4);
    lay->addWidget(msgLbl);

    return page;
}

} // namespace VelqiSettings
