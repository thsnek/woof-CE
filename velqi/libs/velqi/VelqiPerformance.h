#pragma once

#include <QFileSystemWatcher>
#include <QObject>
#include <QString>

namespace Velqi {

enum class PerformanceMode {
    Automatic = 0,
    UltraLite = 1,
    PowerSaver = 2,
    Balanced = 3,
    Performance = 4
};

struct HardwareProfile {
    int totalRamMb = 1024;
    int cpuCores = 1;
    QString cpuModel;
    bool isVirtualized = false;
    bool isSoftwareEmulated = false;
    QString hypervisor;
    bool hasHardwareGpu = false;
    QString graphicsRenderer;
    bool onBattery = false;
};

struct PerformanceSettings {
    bool animationsEnabled = true;
    int animationDurationMs = 110;
    bool smoothScaling = true;
    bool antialiasing = true;
    bool shadowEffects = true;
    bool transparencyEffects = true;
    bool deferWindowMaskOnResize = true;
    int iconCacheLimitKb = 8192;
    int thumbnailCacheItems = 96;
    int sysmonIntervalMs = 1200;
    int shellFallbackPollMs = 3000;
    bool deferBackgroundServices = true;
};

class Performance : public QObject {
    Q_OBJECT
public:
    static Performance &instance();

    PerformanceMode configuredMode() const { return m_configuredMode; }
    PerformanceMode effectiveMode() const { return m_effectiveMode; }
    const HardwareProfile &hardware() const { return m_hw; }
    const PerformanceSettings &settings() const { return m_settings; }

    void setMode(PerformanceMode mode, bool persist = true);
    void reload();

    static QString modeId(PerformanceMode mode);
    static QString modeName(PerformanceMode mode);
    static QString modeDescription(PerformanceMode mode);
    static PerformanceMode modeFromId(const QString &id);
    static QString configPath();

signals:
    void changed();

private:
    explicit Performance(QObject *parent = nullptr);
    void detectHardware();
    void resolveMode();
    void ensureWatch();

    HardwareProfile m_hw;
    PerformanceMode m_configuredMode = PerformanceMode::Automatic;
    PerformanceMode m_effectiveMode = PerformanceMode::Balanced;
    PerformanceSettings m_settings;
    QFileSystemWatcher m_watcher;
};

} // namespace Velqi
