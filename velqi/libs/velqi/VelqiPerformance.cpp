#include "VelqiPerformance.h"

#include <QDir>
#include <QFile>
#include <QPixmapCache>
#include <QProcess>
#include <QSettings>
#include <QTimer>
#include <thread>

namespace Velqi {

static QString readTrimmedFile(const QString &path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return QString::fromUtf8(f.read(512)).trimmed();
}

Performance &Performance::instance() {
    static Performance inst;
    return inst;
}

QString Performance::configPath() {
    const QString dir = QDir::homePath() + QStringLiteral("/.config/velqi");
    QDir().mkpath(dir);
    return dir + QStringLiteral("/performance.conf");
}

QString Performance::modeId(PerformanceMode mode) {
    switch (mode) {
        case PerformanceMode::Automatic:   return QStringLiteral("automatic");
        case PerformanceMode::UltraLite:   return QStringLiteral("ultra_lite");
        case PerformanceMode::PowerSaver:  return QStringLiteral("power_saver");
        case PerformanceMode::Balanced:    return QStringLiteral("balanced");
        case PerformanceMode::Performance: return QStringLiteral("performance");
    }
    return QStringLiteral("automatic");
}

QString Performance::modeName(PerformanceMode mode) {
    switch (mode) {
        case PerformanceMode::Automatic:   return QStringLiteral("Automatic");
        case PerformanceMode::UltraLite:   return QStringLiteral("Ultra Lite");
        case PerformanceMode::PowerSaver:  return QStringLiteral("Power Saver");
        case PerformanceMode::Balanced:    return QStringLiteral("Balanced");
        case PerformanceMode::Performance: return QStringLiteral("Performance");
    }
    return QStringLiteral("Automatic");
}

QString Performance::modeDescription(PerformanceMode mode) {
    switch (mode) {
        case PerformanceMode::Automatic:
            return QStringLiteral("Automatically adapts rendering, caching, and animations to detected hardware.");
        case PerformanceMode::UltraLite:
            return QStringLiteral("Minimum RAM & CPU footprint for 256–512 MB systems and software emulation (QEMU/Vectras).");
        case PerformanceMode::PowerSaver:
            return QStringLiteral("Reduces animations and background wakeups to lower heat and extend battery life.");
        case PerformanceMode::Balanced:
            return QStringLiteral("Smooth everyday desktop responsiveness with conservative memory caching.");
        case PerformanceMode::Performance:
            return QStringLiteral("Full animations, smooth scaling, and larger icon/thumbnail caches for multi-core systems.");
    }
    return {};
}

PerformanceMode Performance::modeFromId(const QString &id) {
    const QString low = id.trimmed().toLower();
    if (low == QStringLiteral("ultra_lite") || low == QStringLiteral("ultralite"))
        return PerformanceMode::UltraLite;
    if (low == QStringLiteral("power_saver") || low == QStringLiteral("powersaver"))
        return PerformanceMode::PowerSaver;
    if (low == QStringLiteral("balanced"))
        return PerformanceMode::Balanced;
    if (low == QStringLiteral("performance"))
        return PerformanceMode::Performance;
    return PerformanceMode::Automatic;
}

Performance::Performance(QObject *parent) : QObject(parent) {
    detectHardware();
    reload();
    ensureWatch();
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, [this]() {
        QTimer::singleShot(50, this, [this]() {
            reload();
            ensureWatch();
            emit changed();
        });
    });
}

void Performance::ensureWatch() {
    const QString p = configPath();
    if (QFile::exists(p) && !m_watcher.files().contains(p))
        m_watcher.addPath(p);
}

void Performance::detectHardware() {
    // 1. RAM from /proc/meminfo
    QFile mf(QStringLiteral("/proc/meminfo"));
    if (mf.open(QIODevice::ReadOnly)) {
        const QByteArray raw = mf.read(1024);
        for (const QByteArray &ln : raw.split('\n')) {
            if (ln.startsWith("MemTotal:")) {
                const QList<QByteArray> parts = ln.simplified().split(' ');
                if (parts.size() >= 2)
                    m_hw.totalRamMb = qMax(64, int(parts[1].toLongLong() / 1024));
                break;
            }
        }
    }

    // 2. CPU cores, model, hypervisor flags, BogoMIPS
    m_hw.cpuCores = qMax(1, int(std::thread::hardware_concurrency()));
    bool hasHypervisorFlag = false;
    double bogoMips = 0.0;
    QFile cf(QStringLiteral("/proc/cpuinfo"));
    if (cf.open(QIODevice::ReadOnly)) {
        const QByteArray raw = cf.read(16384);
        int countedCores = 0;
        for (const QByteArray &ln : raw.split('\n')) {
            if (ln.startsWith("processor")) {
                ++countedCores;
            } else if (m_hw.cpuModel.isEmpty() && ln.startsWith("model name")) {
                int c = ln.indexOf(':');
                if (c >= 0) m_hw.cpuModel = QString::fromUtf8(ln.mid(c + 1)).trimmed();
            } else if (ln.startsWith("flags") && ln.contains("hypervisor")) {
                hasHypervisorFlag = true;
            } else if (bogoMips == 0.0 && ln.startsWith("bogomips")) {
                int c = ln.indexOf(':');
                if (c >= 0) bogoMips = QString::fromUtf8(ln.mid(c + 1)).trimmed().toDouble();
            }
        }
        if (countedCores > 0)
            m_hw.cpuCores = countedCores;
    }

    // 3. Virtualization & software emulation detection (DMI + CPUID/clocksource)
    const QString sysVendor = readTrimmedFile(QStringLiteral("/sys/class/dmi/id/sys_vendor"));
    const QString prodName  = readTrimmedFile(QStringLiteral("/sys/class/dmi/id/product_name"));
    const QString biosVend  = readTrimmedFile(QStringLiteral("/sys/class/dmi/id/bios_vendor"));
    const QString clockSrc  = readTrimmedFile(QStringLiteral("/sys/devices/system/clocksource/clocksource0/current_clocksource"));
    const QString combined  = (sysVendor + ' ' + prodName + ' ' + biosVend + ' ' + m_hw.cpuModel).toLower();

    if (combined.contains(QStringLiteral("qemu")) || combined.contains(QStringLiteral("bochs"))) {
        m_hw.isVirtualized = true;
        if (clockSrc.contains(QStringLiteral("kvm")) || combined.contains(QStringLiteral("kvm"))) {
            m_hw.hypervisor = QStringLiteral("QEMU / KVM");
            m_hw.isSoftwareEmulated = false;
        } else {
            m_hw.hypervisor = QStringLiteral("QEMU (TCG Software Emulation)");
            m_hw.isSoftwareEmulated = true;
        }
    } else if (combined.contains(QStringLiteral("virtualbox")) || combined.contains(QStringLiteral("vmware")) ||
               combined.contains(QStringLiteral("xen")) || combined.contains(QStringLiteral("hyper-v")) ||
               hasHypervisorFlag) {
        m_hw.isVirtualized = true;
        m_hw.hypervisor = !prodName.isEmpty() ? prodName : QStringLiteral("Virtual Machine");
        m_hw.isSoftwareEmulated = (bogoMips > 0.0 && bogoMips < 1200.0);
    } else {
        m_hw.isVirtualized = false;
        m_hw.hypervisor = QStringLiteral("Physical Hardware");
        m_hw.isSoftwareEmulated = false;
    }

    // 4. Graphics capability detection
    const bool glDisabled = (qEnvironmentVariable("QT_XCB_GL_INTEGRATION") == QStringLiteral("none"));
    const QString drmDriver = readTrimmedFile(QStringLiteral("/sys/class/drm/card0/device/uevent"));
    if (!glDisabled && QFile::exists(QStringLiteral("/dev/dri/renderD128")) &&
        !drmDriver.contains(QStringLiteral("bochs"), Qt::CaseInsensitive) &&
        !drmDriver.contains(QStringLiteral("cirrus"), Qt::CaseInsensitive) &&
        !drmDriver.contains(QStringLiteral("qxl"), Qt::CaseInsensitive) &&
        !drmDriver.contains(QStringLiteral("simple"), Qt::CaseInsensitive)) {
        m_hw.hasHardwareGpu = true;
        m_hw.graphicsRenderer = QStringLiteral("DRM / Accelerated");
    } else {
        m_hw.hasHardwareGpu = false;
        if (drmDriver.contains(QStringLiteral("virtio"), Qt::CaseInsensitive))
            m_hw.graphicsRenderer = QStringLiteral("VirtIO 2D / XCB Software Raster");
        else if (drmDriver.contains(QStringLiteral("bochs"), Qt::CaseInsensitive))
            m_hw.graphicsRenderer = QStringLiteral("Bochs VGA / XCB Software Raster");
        else
            m_hw.graphicsRenderer = QStringLiteral("XCB Software Raster");
    }

    // 5. Battery detection
    QDir psDir(QStringLiteral("/sys/class/power_supply"));
    if (psDir.exists()) {
        bool hasBat = false;
        bool acOnline = false;
        for (const QString &e : psDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
            const QString type = readTrimmedFile(psDir.filePath(e + QStringLiteral("/type"))).toLower();
            if (type == QStringLiteral("battery")) {
                hasBat = true;
            } else if (type == QStringLiteral("mains")) {
                if (readTrimmedFile(psDir.filePath(e + QStringLiteral("/online"))) == QStringLiteral("1"))
                    acOnline = true;
            }
        }
        m_hw.onBattery = hasBat && !acOnline;
    }
}

void Performance::reload() {
    QSettings s(configPath(), QSettings::IniFormat);
    m_configuredMode = modeFromId(s.value(QStringLiteral("mode"), QStringLiteral("automatic")).toString());
    resolveMode();
}

void Performance::setMode(PerformanceMode mode, bool persist) {
    m_configuredMode = mode;
    resolveMode();
    if (persist) {
        QSettings s(configPath(), QSettings::IniFormat);
        s.setValue(QStringLiteral("mode"), modeId(mode));
        s.sync();
        ensureWatch();
        // Trigger lightweight system-level sysctl/governor update if helper exists
        if (QFile::exists(QStringLiteral("/usr/bin/velqi-perf-apply"))) {
            QProcess::startDetached(QStringLiteral("/usr/bin/velqi-perf-apply"), {modeId(m_effectiveMode)});
        }
    }
    emit changed();
}

void Performance::resolveMode() {
    if (m_configuredMode != PerformanceMode::Automatic) {
        m_effectiveMode = m_configuredMode;
    } else {
        // Automatic heuristic tuned for physical PCs, QEMU, and Vectras VM (ARM64->x86 TCG)
        if (m_hw.totalRamMb <= 600 || (m_hw.isSoftwareEmulated && m_hw.cpuCores <= 1)) {
            m_effectiveMode = PerformanceMode::UltraLite;
        } else if (m_hw.onBattery) {
            m_effectiveMode = PerformanceMode::PowerSaver;
        } else if (m_hw.totalRamMb >= 3500 && m_hw.cpuCores >= 4 && !m_hw.isSoftwareEmulated) {
            m_effectiveMode = PerformanceMode::Performance;
        } else {
            m_effectiveMode = PerformanceMode::Balanced;
        }
    }

    switch (m_effectiveMode) {
        case PerformanceMode::UltraLite:
            m_settings.animationsEnabled       = false;
            m_settings.animationDurationMs     = 0;
            m_settings.smoothScaling           = false;
            m_settings.antialiasing            = false;
            m_settings.shadowEffects           = false;
            m_settings.transparencyEffects     = false;
            m_settings.deferWindowMaskOnResize = true;
            m_settings.iconCacheLimitKb        = 2048;
            m_settings.thumbnailCacheItems     = 24;
            m_settings.sysmonIntervalMs        = 2000;
            m_settings.shellFallbackPollMs     = 5000;
            m_settings.deferBackgroundServices = true;
            break;

        case PerformanceMode::PowerSaver:
            m_settings.animationsEnabled       = false;
            m_settings.animationDurationMs     = 0;
            m_settings.smoothScaling           = true;
            m_settings.antialiasing            = true;
            m_settings.shadowEffects           = false;
            m_settings.transparencyEffects     = false;
            m_settings.deferWindowMaskOnResize = true;
            m_settings.iconCacheLimitKb        = 4096;
            m_settings.thumbnailCacheItems     = 48;
            m_settings.sysmonIntervalMs        = 1800;
            m_settings.shellFallbackPollMs     = 5000;
            m_settings.deferBackgroundServices = true;
            break;

        case PerformanceMode::Balanced:
        case PerformanceMode::Automatic:
            m_settings.animationsEnabled       = !m_hw.isSoftwareEmulated;
            m_settings.animationDurationMs     = m_hw.isSoftwareEmulated ? 0 : 110;
            m_settings.smoothScaling           = true;
            m_settings.antialiasing            = true;
            m_settings.shadowEffects           = !m_hw.isSoftwareEmulated;
            m_settings.transparencyEffects     = true;
            m_settings.deferWindowMaskOnResize = true;
            m_settings.iconCacheLimitKb        = 8192;
            m_settings.thumbnailCacheItems     = 96;
            m_settings.sysmonIntervalMs        = 1200;
            m_settings.shellFallbackPollMs     = 3000;
            m_settings.deferBackgroundServices = true;
            break;

        case PerformanceMode::Performance:
            m_settings.animationsEnabled       = true;
            m_settings.animationDurationMs     = 140;
            m_settings.smoothScaling           = true;
            m_settings.antialiasing            = true;
            m_settings.shadowEffects           = true;
            m_settings.transparencyEffects     = true;
            m_settings.deferWindowMaskOnResize = false;
            m_settings.iconCacheLimitKb        = 16384;
            m_settings.thumbnailCacheItems     = 192;
            m_settings.sysmonIntervalMs        = 800;
            m_settings.shellFallbackPollMs     = 2000;
            m_settings.deferBackgroundServices = false;
            break;
    }

    QPixmapCache::setCacheLimit(m_settings.iconCacheLimitKb);
}

} // namespace Velqi
