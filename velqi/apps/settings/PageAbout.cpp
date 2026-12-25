#include "SettingsWindow.h"

#include <QApplication>
#include <QClipboard>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QRegularExpression>
#include <QScreen>
#include <QSettings>
#include <QSysInfo>
#include <QTimer>

#include <sys/utsname.h>

namespace VelqiSettings {

namespace {

struct SysInfoSnapshot {
    QList<QPair<QString, QString>> items;
    QString plainText;
};

SysInfoSnapshot collectSystemInfo() {
    SysInfoSnapshot snap;
    auto add = [&snap](const QString &k, const QString &v) {
        const QString clean = v.trimmed().isEmpty() ? QStringLiteral("Unavailable") : v.trimmed();
        snap.items.append({k, clean});
        snap.plainText += QStringLiteral("%1: %2\n").arg(k, clean);
    };

    // 1. Version & channel
    QString ver = readFirstLine(QStringLiteral("/etc/velqi/version"));
    if (ver.isEmpty()) ver = QStringLiteral("0.2.0");
    QString channel = QStringLiteral("stable");
    QFile uc(QStringLiteral("/etc/velqi/update.conf"));
    if (uc.open(QIODevice::ReadOnly)) {
        for (const QString &ln : QString::fromUtf8(uc.readAll()).split('\n')) {
            if (ln.startsWith(QLatin1String("CHANNEL="))) channel = ln.mid(8).trimmed().remove('"');
        }
    }
    add(QStringLiteral("Velqi OS Version"), QStringLiteral("%1 (%2 channel)").arg(ver, channel));

    // 2. Build number & build date
    QString buildInfo = readFileAll(QStringLiteral("/etc/velqi/build-info"));
    QString buildNum, buildDate;
    for (const QString &ln : buildInfo.split('\n')) {
        if (ln.startsWith(QLatin1String("BUILD_NUMBER="))) buildNum = ln.mid(13).trimmed().remove('"');
        else if (ln.startsWith(QLatin1String("BUILD_DATE="))) buildDate = ln.mid(11).trimmed().remove('"');
    }
    if (buildNum.isEmpty() && buildDate.isEmpty())
        add(QStringLiteral("Build"), QStringLiteral("0.2.0 (Local / Development build)"));
    else
        add(QStringLiteral("Build"), QStringLiteral("%1 (%2)").arg(buildNum.isEmpty() ? QStringLiteral("dev") : buildNum,
                                                                    buildDate.isEmpty() ? QStringLiteral("unknown date") : buildDate));

    // 3 & 4. Kernel & Architecture
    struct utsname uts {};
    uname(&uts);
    add(QStringLiteral("Linux Kernel"), QStringLiteral("%1 %2").arg(QString::fromUtf8(uts.sysname), QString::fromUtf8(uts.release)));
    const QString arch = QString::fromUtf8(uts.machine);
    const QString bits = (sizeof(void *) == 8) ? QStringLiteral("64-bit") : QStringLiteral("32-bit");
    add(QStringLiteral("CPU Architecture"), QStringLiteral("%1 (%2 userspace)").arg(arch, bits));

    // 5 & 6. CPU manufacturer, model, physical cores & logical processors
    const QString cpuinfo = readFileAll(QStringLiteral("/proc/cpuinfo"));
    QString vendor, model, mhz;
    int logical = 0;
    QSet<QString> corePairs;
    QString curPhys, curCore;
    for (const QString &ln : cpuinfo.split('\n')) {
        if (ln.startsWith(QLatin1String("processor"))) {
            ++logical;
            curPhys.clear(); curCore.clear();
        } else if (vendor.isEmpty() && ln.startsWith(QLatin1String("vendor_id"))) {
            vendor = ln.section(':', 1).trimmed();
        } else if (model.isEmpty() && ln.startsWith(QLatin1String("model name"))) {
            model = ln.section(':', 1).trimmed();
        } else if (mhz.isEmpty() && ln.startsWith(QLatin1String("cpu MHz"))) {
            mhz = ln.section(':', 1).trimmed();
        } else if (ln.startsWith(QLatin1String("physical id"))) {
            curPhys = ln.section(':', 1).trimmed();
        } else if (ln.startsWith(QLatin1String("core id"))) {
            curCore = ln.section(':', 1).trimmed();
            corePairs.insert(curPhys + ':' + curCore);
        }
    }
    const int physical = corePairs.isEmpty() ? logical : corePairs.size();
    add(QStringLiteral("Processor"), model.isEmpty() ? vendor : (vendor.isEmpty() ? model : QStringLiteral("%1 (%2)").arg(model, vendor)));
    add(QStringLiteral("CPU Cores"), QStringLiteral("%1 physical / %2 logical").arg(physical).arg(logical));

    // 7. CPU Frequencies
    QString curFreq = readFirstLine(QStringLiteral("/sys/devices/system/cpu/cpu0/cpufreq/scaling_cur_freq"));
    QString maxFreq = readFirstLine(QStringLiteral("/sys/devices/system/cpu/cpu0/cpufreq/cpuinfo_max_freq"));
    QString freqStr;
    if (!curFreq.isEmpty()) {
        freqStr = QStringLiteral("%1 MHz").arg(curFreq.toLongLong() / 1000);
        if (!maxFreq.isEmpty()) freqStr += QStringLiteral(" (max %1 MHz)").arg(maxFreq.toLongLong() / 1000);
    } else if (!mhz.isEmpty()) {
        freqStr = QStringLiteral("%1 MHz").arg(qRound(mhz.toDouble()));
    } else {
        freqStr = QStringLiteral("Not reported by hardware/hypervisor");
    }
    add(QStringLiteral("CPU Frequency"), freqStr);

    // 8. GPU & Graphics Driver
    QString gpuDesc;
    const QString lspci = runCmd(QStringLiteral("lspci"), {QStringLiteral("-nnk")});
    const QStringList plines = lspci.split('\n');
    for (int i = 0; i < plines.size(); ++i) {
        if (plines[i].contains(QLatin1String("VGA compatible controller")) ||
            plines[i].contains(QLatin1String("3D controller")) ||
            plines[i].contains(QLatin1String("Display controller"))) {
            QString dev = plines[i].section(':', 2).trimmed();
            QString drv;
            for (int j = i + 1; j < qMin(i + 4, plines.size()); ++j) {
                if (plines[j].contains(QLatin1String("Kernel driver in use:"))) {
                    drv = plines[j].section(':', 1).trimmed();
                    break;
                }
            }
            if (!gpuDesc.isEmpty()) gpuDesc += QStringLiteral("; ");
            gpuDesc += drv.isEmpty() ? dev : QStringLiteral("%1 (driver: %2)").arg(dev, drv);
        }
    }
    if (gpuDesc.isEmpty()) {
        QDir drm(QStringLiteral("/sys/class/drm"));
        for (const QString &c : drm.entryList({"card*"}, QDir::Dirs)) {
            QFileInfo drvLink(drm.filePath(c + QStringLiteral("/device/driver")));
            if (drvLink.exists()) { gpuDesc = drvLink.canonicalFilePath().section('/', -1); break; }
        }
    }
    add(QStringLiteral("Graphics (GPU)"), gpuDesc.isEmpty() ? QStringLiteral("Framebuffer / Software 2D") : gpuDesc);

    // 9. Installed & Usable RAM
    const QString meminfo = readFileAll(QStringLiteral("/proc/meminfo"));
    quint64 memTotalKb = 0, memAvailKb = 0, swapTotalKb = 0, swapFreeKb = 0;
    for (const QString &ln : meminfo.split('\n')) {
        if (ln.startsWith(QLatin1String("MemTotal:"))) memTotalKb = ln.simplified().section(' ', 1, 1).toULongLong();
        else if (ln.startsWith(QLatin1String("MemAvailable:"))) memAvailKb = ln.simplified().section(' ', 1, 1).toULongLong();
        else if (ln.startsWith(QLatin1String("SwapTotal:"))) swapTotalKb = ln.simplified().section(' ', 1, 1).toULongLong();
        else if (ln.startsWith(QLatin1String("SwapFree:"))) swapFreeKb = ln.simplified().section(' ', 1, 1).toULongLong();
    }
    QString dmiMem = runShell(QStringLiteral("dmidecode -t memory 2>/dev/null | awk '/Size: [0-9]+ (MB|GB)/ {u=$3; v=$2; if(u==\"GB\") t+=v*1024; else t+=v} END {if(t>0) printf \"%d MiB\", t}'"));
    QString ramStr = QStringLiteral("%1 usable (%2 available)").arg(formatBytes(memTotalKb * 1024), formatBytes(memAvailKb * 1024));
    if (!dmiMem.trimmed().isEmpty())
        ramStr = QStringLiteral("%1 installed · %2").arg(dmiMem.trimmed(), ramStr);
    add(QStringLiteral("Memory (RAM)"), ramStr);

    // 10. Swap & ZRAM
    QString zramInfo;
    if (QFile::exists(QStringLiteral("/sys/block/zram0/disksize"))) {
        quint64 zsize = readFirstLine(QStringLiteral("/sys/block/zram0/disksize")).toULongLong();
        QString alg = readFirstLine(QStringLiteral("/sys/block/zram0/comp_algorithm"));
        QRegularExpression br(QStringLiteral("\\[([^\\]]+)\\]"));
        auto m = br.match(alg);
        QString activeAlg = m.hasMatch() ? m.captured(1) : alg;
        zramInfo = QStringLiteral("ZRAM %1 (%2)").arg(formatBytes(zsize), activeAlg);
    }
    QString swapStr = (swapTotalKb > 0)
        ? QStringLiteral("%1 total (%2 used)").arg(formatBytes(swapTotalKb * 1024), formatBytes((swapTotalKb - swapFreeKb) * 1024))
        : QStringLiteral("None active");
    if (!zramInfo.isEmpty()) swapStr += QStringLiteral(" · ") + zramInfo;
    add(QStringLiteral("Swap & ZRAM"), swapStr);

    // 11. Storage devices
    QStringList disks;
    QDir blkDir(QStringLiteral("/sys/block"));
    for (const QString &dev : blkDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        if (dev.startsWith(QLatin1String("loop")) || dev.startsWith(QLatin1String("ram")) || dev.startsWith(QLatin1String("zram")))
            continue;
        quint64 sectors = readFirstLine(blkDir.filePath(dev + QStringLiteral("/size"))).toULongLong();
        if (sectors == 0) continue;
        QString mdl = readFirstLine(blkDir.filePath(dev + QStringLiteral("/device/model")));
        disks.append(QStringLiteral("/dev/%1 (%2%3)").arg(dev, formatBytes(sectors * 512ULL),
                     mdl.isEmpty() ? QString() : QStringLiteral(" · ") + mdl));
    }
    add(QStringLiteral("Storage Devices"), disks.isEmpty() ? QStringLiteral("No block storage detected") : disks.join(QStringLiteral(", ")));

    // 12. Motherboard & System Manufacturer
    QString sysVendor = readFirstLine(QStringLiteral("/sys/class/dmi/id/sys_vendor"));
    QString prodName = readFirstLine(QStringLiteral("/sys/class/dmi/id/product_name"));
    QString boardVendor = readFirstLine(QStringLiteral("/sys/class/dmi/id/board_vendor"));
    QString boardName = readFirstLine(QStringLiteral("/sys/class/dmi/id/board_name"));
    QString hwStr = QStringList{sysVendor, prodName}.join(' ').trimmed();
    QString mbStr = QStringList{boardVendor, boardName}.join(' ').trimmed();
    if (!mbStr.isEmpty() && mbStr != hwStr) hwStr += hwStr.isEmpty() ? mbStr : QStringLiteral(" / ") + mbStr;
    add(QStringLiteral("System & Motherboard"), hwStr.isEmpty() ? QStringLiteral("Not reported by DMI") : hwStr);

    // 13. BIOS / UEFI Firmware
    const bool isUefi = QDir(QStringLiteral("/sys/firmware/efi")).exists();
    QString biosVendor = readFirstLine(QStringLiteral("/sys/class/dmi/id/bios_vendor"));
    QString biosVer = readFirstLine(QStringLiteral("/sys/class/dmi/id/bios_version"));
    QString biosDate = readFirstLine(QStringLiteral("/sys/class/dmi/id/bios_date"));
    QString fwStr = isUefi ? QStringLiteral("UEFI") : QStringLiteral("Legacy BIOS");
    QString fwDet = QStringList{biosVendor, biosVer, biosDate}.join(' ').simplified();
    if (!fwDet.isEmpty()) fwStr += QStringLiteral(" · ") + fwDet;
    add(QStringLiteral("Firmware"), fwStr);

    // 14 & 15. Desktop, Display Server & Resolution
    add(QStringLiteral("Desktop & Display"), QStringLiteral("Velqi Desktop 0.2.0 · Openbox · X11 (Xorg)"));
    if (QScreen *scr = QApplication::primaryScreen()) {
        add(QStringLiteral("Screen Resolution"), QStringLiteral("%1 × %2 @ %3 Hz")
                .arg(scr->size().width()).arg(scr->size().height()).arg(qRound(scr->refreshRate())));
    } else {
        add(QStringLiteral("Screen Resolution"), QStringLiteral("Unavailable"));
    }

    // 16. Uptime
    double upSec = readFirstLine(QStringLiteral("/proc/uptime")).section(' ', 0, 0).toDouble();
    int totalMin = static_cast<int>(upSec / 60.0);
    int days = totalMin / (24 * 60);
    int hours = (totalMin / 60) % 24;
    int mins = totalMin % 60;
    QString upStr;
    if (days > 0) upStr += QStringLiteral("%1d ").arg(days);
    if (hours > 0 || days > 0) upStr += QStringLiteral("%1h ").arg(hours);
    upStr += QStringLiteral("%1m").arg(mins);
    add(QStringLiteral("System Uptime"), upStr);

    // 17 & 18. Active Slot & Installation Type
    QString activeSlot = readFirstLine(QStringLiteral("/boot/active_slot"));
    if (activeSlot.isEmpty()) activeSlot = readFirstLine(QStringLiteral("/initrd/mnt/dev_save/boot/active_slot"));
    const bool hasSave = QDir(QStringLiteral("/initrd/pup_rw")).exists() && QFile::exists(QStringLiteral("/etc/rc.d/PUPSTATE"));
    QString installType = QStringLiteral("Live Session (RAM)");
    if (!activeSlot.isEmpty()) installType = QStringLiteral("Persistent A/B Disk Installation");
    else if (hasSave && readFileAll(QStringLiteral("/etc/rc.d/PUPSTATE")).contains(QLatin1String("PUPSAVE='")))
        installType = QStringLiteral("Persistent Savefolder");
    add(QStringLiteral("Active System Slot"), activeSlot.isEmpty() ? QStringLiteral("Live / Non-slot boot") : activeSlot.toUpper());
    add(QStringLiteral("Installation Type"), installType);

    // 19. Base Distribution
    QString osRel = readFileAll(QStringLiteral("/etc/os-release"));
    QString baseDistro = QStringLiteral("Debian 12 (Bookworm) · Puppy Woof-CE");
    for (const QString &ln : osRel.split('\n')) {
        if (ln.startsWith(QLatin1String("VERSION="))) {
            baseDistro = QStringLiteral("Debian 12 (Bookworm) · Woof-CE");
            break;
        }
    }
    add(QStringLiteral("Base Distribution"), baseDistro);

    // 20. Virtualization Environment
    QString virt = QStringLiteral("Physical Hardware (None detected)");
    const QString hvCombined = (sysVendor + ' ' + prodName + ' ' + biosVendor + ' ' + model).toLower();
    if (hvCombined.contains(QLatin1String("qemu")) || hvCombined.contains(QLatin1String("bochs")))
        virt = QStringLiteral("QEMU Virtual Machine");
    else if (hvCombined.contains(QLatin1String("kvm")))
        virt = QStringLiteral("KVM / QEMU");
    else if (hvCombined.contains(QLatin1String("virtualbox")))
        virt = QStringLiteral("Oracle VirtualBox");
    else if (hvCombined.contains(QLatin1String("vmware")))
        virt = QStringLiteral("VMware");
    else if (hvCombined.contains(QLatin1String("microsoft")) && hvCombined.contains(QLatin1String("virtual")))
        virt = QStringLiteral("Microsoft Hyper-V");
    else if (cpuinfo.contains(QLatin1String("hypervisor")))
        virt = QStringLiteral("Virtual Machine (hypervisor flag set)");
    add(QStringLiteral("Virtualization"), virt);

    return snap;
}

} // namespace

QWidget *SettingsWindow::buildAboutPage() {
    QVBoxLayout *lay = nullptr;
    QWidget *page = makeScrollPage(m_stack, &lay);

    // Brand Header
    auto *hdrCard = new Velqi::Surface(Velqi::Surface::High, 12, page);
    auto *hlay = new QHBoxLayout(hdrCard);
    hlay->setContentsMargins(18, 16, 18, 16);
    hlay->setSpacing(16);

    auto *logo = new QLabel(hdrCard);
    logo->setFixedSize(56, 56);
    logo->setAlignment(Qt::AlignCenter);
    logo->setPixmap(Velqi::Icon::appPixmap(QStringLiteral("velqi"), 46));
    logo->setStyleSheet(QStringLiteral("background: transparent;"));

    auto *titleCol = new QVBoxLayout();
    titleCol->setSpacing(2);
    auto *nameLbl = new QLabel(QStringLiteral("Velqi OS 0.2.0"), hdrCard);
    nameLbl->setFont(Velqi::Theme::instance().font(Velqi::TypeRole::HeadlineMedium));
    auto *subLbl = new QLabel(QStringLiteral("Lightweight native Linux desktop built on Debian Bookworm & Woof-CE"), hdrCard);
    subLbl->setFont(Velqi::Theme::instance().font(Velqi::TypeRole::LabelMedium));
    subLbl->setWordWrap(true);
    titleCol->addWidget(nameLbl);
    titleCol->addWidget(subLbl);

    auto *copyBtn = new Velqi::Button(QStringLiteral("Copy System Info"), Velqi::Button::Tonal, hdrCard);
    copyBtn->setIconName(QStringLiteral("copy"), 15);

    hlay->addWidget(logo);
    hlay->addLayout(titleCol, 1);
    hlay->addWidget(copyBtn);
    lay->addWidget(hdrCard);

    auto *snap = new SysInfoSnapshot(collectSystemInfo());
    connect(page, &QObject::destroyed, [snap]() { delete snap; });

    connect(copyBtn, &QAbstractButton::clicked, page, [copyBtn, snap]() {
        *snap = collectSystemInfo();
        if (QClipboard *cb = QApplication::clipboard())
            cb->setText(snap->plainText);
        copyBtn->setText(QStringLiteral("Copied"));
        QTimer::singleShot(1800, copyBtn, [copyBtn]() {
            copyBtn->setText(QStringLiteral("Copy System Info"));
        });
    });

    lay->addSpacing(6);
    lay->addWidget(new Velqi::SectionHeader(QStringLiteral("System specifications"), page));

    auto *specCard = new Velqi::Surface(Velqi::Surface::Default, 10, page);
    auto *specLay = new QVBoxLayout(specCard);
    specLay->setContentsMargins(16, 10, 16, 10);
    specLay->setSpacing(0);

    for (int i = 0; i < snap->items.size(); ++i) {
        auto *row = new QWidget(specCard);
        auto *rl = new QHBoxLayout(row);
        rl->setContentsMargins(0, 7, 0, 7);
        rl->setSpacing(12);
        auto *kLbl = new QLabel(snap->items[i].first, row);
        kLbl->setFixedWidth(185);
        kLbl->setFont(Velqi::Theme::instance().font(Velqi::TypeRole::LabelLarge));
        auto *vLbl = new QLabel(snap->items[i].second, row);
        vLbl->setWordWrap(true);
        vLbl->setTextInteractionFlags(Qt::TextSelectableByMouse);
        vLbl->setFont(Velqi::Theme::instance().font(Velqi::TypeRole::BodyMedium));
        rl->addWidget(kLbl, 0, Qt::AlignTop);
        rl->addWidget(vLbl, 1, Qt::AlignTop);
        specLay->addWidget(row);

        QFrame *sep = nullptr;
        if (i + 1 < snap->items.size()) {
            sep = new QFrame(specCard);
            sep->setFixedHeight(1);
            specLay->addWidget(sep);
        }
        auto paintRow = [kLbl, vLbl, sep, nameLbl, subLbl]() {
            const auto &p = Velqi::Theme::instance().palette();
            kLbl->setStyleSheet(QStringLiteral("color: %1; background: transparent;").arg(p.onSurfaceVariant.name()));
            vLbl->setStyleSheet(QStringLiteral("color: %1; background: transparent;").arg(p.onSurface.name()));
            if (sep) sep->setStyleSheet(QStringLiteral("background: %1;").arg(p.outlineVariant.name()));
            nameLbl->setStyleSheet(QStringLiteral("color: %1; background: transparent;").arg(p.onSurface.name()));
            subLbl->setStyleSheet(QStringLiteral("color: %1; background: transparent;").arg(p.onSurfaceVariant.name()));
        };
        connect(&Velqi::Theme::instance(), &Velqi::Theme::changed, row, paintRow);
        paintRow();
    }
    lay->addWidget(specCard);

    return page;
}

} // namespace VelqiSettings
