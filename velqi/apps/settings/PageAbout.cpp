#include "SettingsWindow.h"
#include <QSettings>
#include "VelqiPlatform.h"

#include <QApplication>
#include <QClipboard>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QGridLayout>
#include <QCheckBox>
#include <QRegularExpression>
#include <QScreen>
#include <QSettings>
#include <QStorageInfo>
#include <QSysInfo>
#include <QTimer>

#include <sys/utsname.h>
#include <unistd.h>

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
    if (ver.isEmpty()) ver = QStringLiteral("0.2.1");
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
        add(QStringLiteral("Build"), QStringLiteral("0.2.1 (Local / Development build)"));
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
    const int physical = corePairs.size();
    add(QStringLiteral("Processor"), model.isEmpty() ? vendor : (vendor.isEmpty() ? model : QStringLiteral("%1 (%2)").arg(model, vendor)));
    add(QStringLiteral("CPU Cores"), logical == 0 ? QString() : physical ? QStringLiteral("%1 physical / %2 logical").arg(physical).arg(logical) : QStringLiteral("%1 logical").arg(logical));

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
        freqStr = QStringLiteral("Unavailable");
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
    add(QStringLiteral("Graphics (GPU)"), gpuDesc.isEmpty() ? QStringLiteral("Unavailable") : gpuDesc);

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
    add(QStringLiteral("Memory (RAM)"), memTotalKb ? ramStr : QString());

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
    add(QStringLiteral("Swap & ZRAM"), meminfo.isEmpty() ? QString() : swapStr);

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
    add(QStringLiteral("Storage Devices"), disks.isEmpty() ? QStringLiteral("Unavailable") : disks.join(QStringLiteral(", ")));

    // 12. Motherboard & System Manufacturer
    QString sysVendor = readFirstLine(QStringLiteral("/sys/class/dmi/id/sys_vendor"));
    QString prodName = readFirstLine(QStringLiteral("/sys/class/dmi/id/product_name"));
    QString boardVendor = readFirstLine(QStringLiteral("/sys/class/dmi/id/board_vendor"));
    QString boardName = readFirstLine(QStringLiteral("/sys/class/dmi/id/board_name"));
    QString hwStr = QStringList{sysVendor, prodName}.join(' ').trimmed();
    QString mbStr = QStringList{boardVendor, boardName}.join(' ').trimmed();
    if (!mbStr.isEmpty() && mbStr != hwStr) hwStr += hwStr.isEmpty() ? mbStr : QStringLiteral(" / ") + mbStr;
    add(QStringLiteral("System & Motherboard"), hwStr.isEmpty() ? QStringLiteral("Unavailable") : hwStr);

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
    add(QStringLiteral("Desktop & Display"), QStringLiteral("Velqi Desktop 0.2.1 · Openbox · X11 (Xorg)"));
    QString resolution, rate;
    if (auto *screen = QGuiApplication::primaryScreen()) {
        bool selected = false;
        const auto outputs = runCmd("xrandr", {"--query"});
        for (const auto &line : outputs.split('\n')) {
            if (!line.startsWith(' ')) selected = line.startsWith(screen->name() + " connected");
            if (!selected || !line.contains('*')) continue;
            resolution = line.simplified().section(' ',0,0);
            const auto match = QRegularExpression(R"((\d+(?:\.\d+)?)\*)").match(line);
            if (match.captured(1).toDouble() > 0) rate = match.captured(1) + " Hz";
            break;
        }
    }
    add("Screen Resolution", resolution);
    add("Refresh Rate", rate);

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
    const auto cmdline = readFirstLine("/proc/cmdline").split(' ');
    for (const auto &arg : cmdline)
        if (arg == "psubdir=/slot_a" || arg == "psubdir=/slot_b") activeSlot = arg.section('/', -1);
    QString installType;
    if (cmdline.contains("pmedia=cd")) installType = "Live session";
    else if (!activeSlot.isEmpty()) installType = "A/B disk installation";
    add(QStringLiteral("Active System Slot"), activeSlot.isEmpty() ? QStringLiteral("Unavailable") : activeSlot.toUpper());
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
    QString virt = QStringLiteral("Unavailable");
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

SysInfoSnapshot collectAndroidSystemInfo() {
    SysInfoSnapshot snap;
    auto add = [&snap](const QString &k, const QString &v) {
        const QString clean = v.trimmed().isEmpty() ? QStringLiteral("Unavailable") : v.trimmed();
        snap.items.append({k, clean});
        snap.plainText += QStringLiteral("%1: %2\n").arg(k, clean);
    };

    const auto &plat = Velqi::Platform::instance();
    QString ver = readFirstLine(plat.prefixPath() + QStringLiteral("/share/velqi/version"));
    if (ver.isEmpty()) ver = readFirstLine(QStringLiteral("/etc/velqi/version"));
    if (ver.isEmpty()) ver = QStringLiteral("0.2.1");
    add(QStringLiteral("Velqi Desktop Version"), ver + (plat.isStandaloneApk() ? " (Standalone APK)" : " (Termux)"));

    const QString andVer = plat.androidVersion();
    const QString devMdl = plat.androidDeviceModel();
    add(QStringLiteral("Android Version"), andVer.isEmpty() ? QStringLiteral("Unavailable (Android getprop not exposed in this environment)") : andVer);
    add(QStringLiteral("Android Device"), devMdl.isEmpty() ? QStringLiteral("Unavailable") : devMdl);

    struct utsname uts {};
    uname(&uts);
    const QString arch = QString::fromUtf8(uts.machine);
    const QString bits = (sizeof(void *) == 8) ? QStringLiteral("64-bit") : QStringLiteral("32-bit");
    add(QStringLiteral("Architecture"), QStringLiteral("%1 (%2 userspace)").arg(arch, bits));
    add(QStringLiteral("Android Host Kernel"), QStringLiteral("%1 %2").arg(QString::fromUtf8(uts.sysname), QString::fromUtf8(uts.release)));

    // CPU model & available cores (supports both ARM64 Hardware/CPU implementer and x86 model name)
    const QString cpuinfo = readFileAll(QStringLiteral("/proc/cpuinfo"));
    QString cpuModel, hwLine;
    int procCount = 0;
    for (const QString &ln : cpuinfo.split('\n')) {
        if (ln.startsWith(QLatin1String("processor"))) ++procCount;
        else if (cpuModel.isEmpty() && ln.startsWith(QLatin1String("model name"))) cpuModel = ln.section(':', 1).trimmed();
        else if (hwLine.isEmpty() && ln.startsWith(QLatin1String("Hardware"))) hwLine = ln.section(':', 1).trimmed();
    }
    const long onlineCores = sysconf(_SC_NPROCESSORS_ONLN);
    const int cores = (onlineCores > 0) ? int(onlineCores) : procCount;
    const QString socProp = plat.androidProperty(QStringLiteral("ro.soc.model"));
    QString cpuDisplay = !socProp.isEmpty() ? socProp : (!hwLine.isEmpty() ? hwLine : cpuModel);
    if (cpuDisplay.isEmpty()) cpuDisplay = QStringLiteral("%1 Processor").arg(arch);
    add(QStringLiteral("Processor"), cores > 0 ? QStringLiteral("%1 (%2 available cores)").arg(cpuDisplay).arg(cores) : cpuDisplay);

    // Host Memory vs Velqi Session Memory (strictly separated!)
    const QString meminfo = readFileAll(QStringLiteral("/proc/meminfo"));
    quint64 memTotalKb = 0, memAvailKb = 0;
    for (const QString &ln : meminfo.split('\n')) {
        if (ln.startsWith(QLatin1String("MemTotal:"))) memTotalKb = ln.simplified().section(' ', 1, 1).toULongLong();
        else if (ln.startsWith(QLatin1String("MemAvailable:"))) memAvailKb = ln.simplified().section(' ', 1, 1).toULongLong();
    }
    QSettings host("/run/velqi/host.ini", QSettings::IniFormat);
    if (plat.isStandaloneApk() && host.value("total").toLongLong() > 0) {
        memTotalKb = host.value("total").toULongLong()/1024;
        memAvailKb = host.value("available").toULongLong()/1024;
    }
    add(QStringLiteral("Power"), plat.androidBatterySummary());
    add(QStringLiteral("Android Host Memory"),
        memTotalKb ? QStringLiteral("%1 total · %2 available").arg(formatBytes(memTotalKb * 1024), formatBytes(memAvailKb * 1024))
                   : QStringLiteral("Restricted by Android"));

    // Sum RSS of accessible Velqi session processes
    quint64 velqiRssKb = 0;
    int velqiProcs = 0;
    QDir procDir(QStringLiteral("/proc"));
    for (const QString &pidStr : procDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        bool ok = false; pidStr.toInt(&ok);
        if (!ok) continue;
        const QString comm = readFirstLine(QStringLiteral("/proc/%1/comm").arg(pidStr));
        if (!comm.startsWith(QLatin1String("velqi-")) && comm != QLatin1String("openbox")) continue;
        const QString st = readFileAll(QStringLiteral("/proc/%1/status").arg(pidStr));
        for (const QString &ln : st.split('\n')) {
            if (ln.startsWith(QLatin1String("VmRSS:"))) {
                velqiRssKb += ln.simplified().section(' ', 1, 1).toULongLong();
                ++velqiProcs;
                break;
            }
        }
    }
    if (plat.isStandaloneApk() && host.value("count").toInt() > 0) {
        add("Velqi Session Memory", QString("%1 PSS · %2 app UID processes · %3 unreadable")
            .arg(formatBytes(host.value("pss").toULongLong())).arg(host.value("count").toInt()).arg(host.value("skipped").toInt()));
    } else add(QStringLiteral("Desktop processes only (RSS)"),
        velqiProcs > 0 ? QStringLiteral("%1 resident across %2 desktop process(es)").arg(formatBytes(velqiRssKb * 1024)).arg(velqiProcs)
                       : QStringLiteral("Unavailable"));

    // Storage info (Velqi Home + Android Shared Storage)
    const QStorageInfo homeSt(QDir::homePath());
    QString stStr = QStringLiteral("Velqi Home: %1 free / %2").arg(formatBytes(homeSt.bytesAvailable()), formatBytes(homeSt.bytesTotal()));
    if (plat.isStandaloneApk() && host.value("capacity").toLongLong() > 0)
        stStr = QString("Android app volume: %1 free / %2").arg(formatBytes(host.value("free").toULongLong()), formatBytes(host.value("capacity").toULongLong()));
    if (plat.hasAndroidStorageAccess()) {
        const QStorageInfo sdSt(plat.androidStorageRoot());
        if (sdSt.isValid() && sdSt.bytesTotal() > 0)
            stStr += QStringLiteral(" · Shared Storage: %1 free / %2").arg(formatBytes(sdSt.bytesAvailable()), formatBytes(sdSt.bytesTotal()));
    } else {
        stStr += QStringLiteral(" · Shared Storage: not granted yet");
    }
    add(QStringLiteral("Storage"), stStr);

    // Desktop Runtime, Display, Renderer & Termux Info
    add(QStringLiteral("Desktop Runtime"), plat.runtimeDisplayName());
    QString resStr = QStringLiteral("Unavailable");
    if (QScreen *scr = QApplication::primaryScreen()) {
        const QString orient = (scr->size().height() > scr->size().width()) ? QStringLiteral("Portrait") : QStringLiteral("Landscape");
        resStr = QStringLiteral("%1 × %2 (%3 · Scale %4%)")
            .arg(scr->size().width()).arg(scr->size().height()).arg(orient)
            .arg(qRound(plat.displayScale() * 100.0));
    }
    add(QStringLiteral("Display Resolution"), resStr);
    add(QStringLiteral("Display Server"), (plat.isStandaloneApk() ? QStringLiteral("Xtigervnc (%1 · Openbox)") : QStringLiteral("Termux:X11 (%1 · Openbox)")).arg(qEnvironmentVariable("DISPLAY", QStringLiteral(":0"))));
    add(QStringLiteral("Graphics Renderer"), plat.graphicsRenderer());

    const QString tv = plat.termuxVersion();
    const QString tp = qEnvironmentVariable("PREFIX");
    QString termuxStr = tv.isEmpty() ? QStringLiteral("Rootless Linux / Termux-compatible userspace") : tv;
    if (!tp.isEmpty()) termuxStr += QStringLiteral(" (%1)").arg(tp);
    if (!plat.isStandaloneApk()) add(QStringLiteral("Termux Environment"), termuxStr);

    QString upStr;
    const qint64 started = readFirstLine(plat.stateDir() + "/session-start-ts").toLongLong();
    const qint64 seconds = QDateTime::currentSecsSinceEpoch() - started;
    if (started > 0 && seconds >= 0)
        upStr = QString("%1h %2m %3s").arg(seconds/3600).arg(seconds/60%60).arg(seconds%60);
    add(QStringLiteral("Session Uptime"), upStr);
    add(QStringLiteral("Installation Type"),
        plat.isStandaloneApk() ? QStringLiteral("Standalone APK · Debian ARM64 PRoot") : plat.runtimeKind() == Velqi::RuntimeKind::TermuxNative
            ? QStringLiteral("Rootless Native Termux ($PREFIX)")
            : QStringLiteral("Rootless Debian ARM64 PRoot + Native Termux:X11"));

    return snap;
}

} // namespace

QWidget *SettingsWindow::buildAboutPage() {
    QVBoxLayout *lay = nullptr;
    QWidget *page = makeScrollPage(m_stack, &lay);
    const bool android = Velqi::Platform::instance().isAndroid();

    // Brand Header
    auto *hdrCard = new QWidget(page);
    auto *hlay = new QHBoxLayout(hdrCard);
    hlay->setContentsMargins(0, 4, 0, 8);
    hlay->setSpacing(16);

    auto *logo = new QLabel(hdrCard);
    logo->setFixedSize(56, 56);
    logo->setAlignment(Qt::AlignCenter);
    logo->setPixmap(Velqi::Icon::appPixmap(QStringLiteral("velqi"), 46));
    logo->setStyleSheet(QStringLiteral("background: transparent;"));

    auto *titleCol = new QVBoxLayout();
    titleCol->setSpacing(2);
    auto *nameLbl = new QLabel(android ? QStringLiteral("Velqi Desktop ") + readFirstLine(Velqi::Platform::instance().prefixPath() + QStringLiteral("/share/velqi/version")) : QStringLiteral("Velqi OS 0.2.1"), hdrCard);
    nameLbl->setFont(Velqi::Theme::instance().font(Velqi::TypeRole::HeadlineMedium));
    auto *subLbl = new QLabel(android ? Velqi::Platform::instance().runtimeDisplayName()
                                      : QStringLiteral("Debian Bookworm · Woof-CE"), hdrCard);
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

    auto *snap = new SysInfoSnapshot(android ? collectAndroidSystemInfo() : collectSystemInfo());
    connect(page, &QObject::destroyed, [snap]() { delete snap; });

    connect(copyBtn, &QAbstractButton::clicked, page, [copyBtn, snap, android]() {
        *snap = android ? collectAndroidSystemInfo() : collectSystemInfo();
        if (QClipboard *cb = QApplication::clipboard())
            cb->setText(snap->plainText);
        if (android)
            Velqi::Platform::instance().syncClipboardToAndroid();
        copyBtn->setText(QStringLiteral("Copied"));
        QTimer::singleShot(1800, copyBtn, [copyBtn]() {
            copyBtn->setText(QStringLiteral("Copy System Info"));
        });
    });

    QMap<QString, QString> values;
    for (const auto &item : snap->items) values.insert(item.first, item.second);
    if (!android)
        nameLbl->setText("Velqi OS " + values["Velqi OS Version"].section(' ', 0, 0));

    auto section = [&](QVBoxLayout *target, const QString &heading, const QStringList &keys) {
        target->addWidget(new Velqi::SectionHeader(heading, page));
        auto *grid = new QGridLayout;
        grid->setColumnStretch(1, 1);
        grid->setHorizontalSpacing(18);
        grid->setVerticalSpacing(5);
        int row = 0;
        for (const auto &key : keys) {
            auto *label = new QLabel(key);
            label->setFont(Velqi::Theme::instance().font(Velqi::TypeRole::LabelMedium));
            label->setMinimumWidth(144);
            auto *value = new QLabel;
            value->setTextFormat(Qt::PlainText);
            value->setText(values.value(key, "Unavailable"));
            value->setWordWrap(true);
            value->setTextInteractionFlags(Qt::TextSelectableByMouse);
            grid->addWidget(label, row, 0, Qt::AlignTop);
            grid->addWidget(value, row++, 1);
        }
        target->addLayout(grid);
    };

    if (android) {
        section(lay, "Device & Android Host", {"Android Version", "Android Device", "Processor", "Architecture"});
        section(lay, "Memory & Storage", {"Android Host Memory", "Velqi Session Memory", "Storage"});
        section(lay, "Desktop & Graphics", {"Desktop Runtime", "Display Resolution", "Display Server", "Graphics Renderer"});
        auto *toggle = new QCheckBox("Show advanced information", page);
        auto *details = new QWidget(page);
        auto *advanced = new QVBoxLayout(details);
        advanced->setContentsMargins(0, 0, 0, 0);
        section(advanced, "Environment & Session", {"Velqi Desktop Version", "Android Host Kernel", "Termux Environment",
                                                    "Installation Type", "Session Uptime"});
        details->hide();
        connect(toggle, &QCheckBox::toggled, details, &QWidget::setVisible);
        lay->addWidget(toggle);
        lay->addWidget(details);
    } else {
        section(lay, "Hardware", {"Processor", "Graphics (GPU)", "Screen Resolution", "Refresh Rate"});
        section(lay, "Memory", {"Memory (RAM)", "Swap & ZRAM"});
        section(lay, "Storage", {"Storage Devices"});
        section(lay, "Software", {"Base Distribution", "Desktop & Display"});
        section(lay, "System", {"CPU Architecture", "Installation Type", "System Uptime"});
        auto *toggle = new QCheckBox("Show advanced information", page);
        auto *details = new QWidget(page);
        auto *advanced = new QVBoxLayout(details);
        advanced->setContentsMargins(0,0,0,0);
        section(advanced, "Advanced", {"Build", "Linux Kernel", "CPU Cores", "CPU Frequency",
                                        "System & Motherboard", "Firmware", "Virtualization", "Active System Slot"});
        details->hide();
        connect(toggle, &QCheckBox::toggled, details, &QWidget::setVisible);
        lay->addWidget(toggle);
        lay->addWidget(details);
    }
    lay->addStretch();
    return page;
}

} // namespace VelqiSettings
