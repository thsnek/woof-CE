#pragma once

#include <QFileSystemWatcher>
#include <QList>
#include <QObject>
#include <QRect>
#include <QSize>
#include <QString>
#include <QStringList>

class QAbstractScrollArea;
class QScreen;
class QWidget;

namespace Velqi {

enum class InputMode {
    Mouse,
    Touch
};

enum class RuntimeKind {
    PC,
    TermuxNative,
    TermuxPRoot,
    StandaloneApk
};

struct StorageFolder {
    QString id;
    QString label;
    QString icon;
    QString path;
    bool available = false;
};

struct AudioInfo {
    QString backend;     // "PulseAudio" or "ALSA" or "Unavailable"
    QString sinkName;
    QString sinkDescription;
    int volumePercent = 70;
    bool muted = false;
    bool bluetoothActive = false;
    bool micAvailable = false;
};

class Platform : public QObject {
    Q_OBJECT
public:
    static Platform &instance();

    // Runtime & environment detection
    bool isAndroid() const { return m_isAndroid; }
    bool isStandaloneApk() const { return m_runtime == RuntimeKind::StandaloneApk; }
    RuntimeKind runtimeKind() const { return m_runtime; }
    QString runtimeDisplayName() const;
    QString prefixPath() const;
    QString shareDir() const;
    QString configDir() const;
    QString stateDir() const;
    bool sendHostCommand(const QString &cmd, const QString &arg = QString()) const;
    bool openAndroidAppSettings(const QString &section = QString()) const;

    // Input mode (Touch vs Mouse) — live-switched & persisted
    InputMode inputMode() const { return m_inputMode; }
    bool isTouchMode() const { return m_inputMode == InputMode::Touch; }
    bool autoDetectInput() const { return m_autoDetectInput; }
    bool oskEnabled() const { return m_oskEnabled; }
    qreal displayScale() const { return m_displayScale; }
    QString orientationPreference() const { return m_orientationPref; } // "auto", "portrait", "landscape"

    void setInputMode(InputMode mode, bool persist = true);
    void toggleInputMode(bool persist = true);
    void setAutoDetectInput(bool enabled, bool persist = true);
    void setOskEnabled(bool enabled, bool persist = true);
    void setDisplayScale(qreal scale, bool persist = true);
    void setOrientationPreference(const QString &pref, bool persist = true);
    void reload();

    // External input device detection (xinput-based, honest)
    bool hasExternalMouse() const;
    bool hasExternalKeyboard() const;
    QStringList detectedInputDevices() const;
    InputMode recommendedInputMode() const;

    // Responsive & Touch metrics (recompute cleanly on live switch)
    int touchTargetMin() const { return isTouchMode() ? 44 : 30; }
    int shelfHeight() const { return isTouchMode() ? 56 : 46; }
    int windowHeaderHeight() const { return isTouchMode() ? 46 : 40; }
    int windowButtonSize() const { return isTouchMode() ? 38 : 28; }
    int resizeGripMargin() const { return isTouchMode() ? 14 : 7; }
    int scrollbarWidth() const { return isTouchMode() ? 14 : 8; }
    int navItemHeight() const { return isTouchMode() ? 46 : 36; }
    int rowMinHeight() const { return isTouchMode() ? 56 : 44; }
    int buttonMinHeight() const { return isTouchMode() ? 42 : 32; }

    static bool isPortraitScreen(const QScreen *scr = nullptr);
    static bool isCompactWidth(int widthPx);
    static void installTouchScroll(QAbstractScrollArea *area);

    // Android shared storage integration (scoped storage compliant)
    QString androidStorageRoot() const;
    bool hasAndroidStorageAccess() const;
    QList<StorageFolder> androidStorageFolders() const;
    bool requestAndroidStorageSetup() const;

    // Android virtual keyboard & clipboard helpers
    bool toggleVirtualKeyboard() const;
    bool clipboardBridgeAvailable() const;
    bool syncClipboardFromAndroid() const;
    bool syncClipboardToAndroid() const;

    // Unified PulseAudio / ALSA audio control
    AudioInfo queryAudio() const;
    bool setVolumePercent(int pct) const;
    bool toggleMute() const;
    bool playTestSound() const;

    // Android host metadata (real getprop / /proc — never fabricated)
    QString androidProperty(const QString &prop) const;
    QString androidVersion() const;
    QString androidDeviceModel() const;
    QString termuxVersion() const;
    QString graphicsRenderer() const;
    QString androidBatterySummary() const;

    static QString inputConfigPath();

signals:
    void inputModeChanged(InputMode mode);
    void configChanged();

private:
    explicit Platform(QObject *parent = nullptr);
    void detectRuntime();
    void ensureWatch();
    void saveConfig();

    bool m_isAndroid = false;
    RuntimeKind m_runtime = RuntimeKind::PC;
    InputMode m_inputMode = InputMode::Mouse;
    bool m_autoDetectInput = true;
    bool m_oskEnabled = true;
    qreal m_displayScale = 1.0;
    QString m_orientationPref = QStringLiteral("auto");
    QFileSystemWatcher m_watcher;
};

} // namespace Velqi
