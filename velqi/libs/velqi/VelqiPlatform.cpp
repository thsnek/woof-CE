#include "VelqiPlatform.h"
#include "VelqiIpc.h"

#include <QAbstractScrollArea>
#include <QApplication>
#include <QClipboard>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QRegularExpression>
#include <QScreen>
#include <QScroller>
#include <QSettings>
#include <QStandardPaths>
#include <QTimer>

namespace Velqi {

namespace {

QString runSimpleCmd(const QString &prog, const QStringList &args = {}, int timeoutMs = 2500, int *exitCode = nullptr) {
    QProcess p;
    p.start(prog, args);
    if (!p.waitForStarted(900)) {
        if (exitCode) *exitCode = -1;
        return QString();
    }
    if (!p.waitForFinished(timeoutMs)) {
        p.kill();
        p.waitForFinished(300);
        if (exitCode) *exitCode = -2;
        return QString();
    }
    if (exitCode) *exitCode = p.exitCode();
    return QString::fromUtf8(p.readAllStandardOutput()).trimmed();
}

bool cmdExists(const QString &name) {
    return !QStandardPaths::findExecutable(name).isEmpty();
}

} // namespace

Platform &Platform::instance() {
    static Platform inst;
    return inst;
}

Platform::Platform(QObject *parent) : QObject(parent) {
    detectRuntime();
    reload();
    ensureWatch();
    auto trigger = [this]() {
        QTimer::singleShot(45, this, [this]() {
            const InputMode prev = m_inputMode;
            reload();
            ensureWatch();
            emit configChanged();
            if (prev != m_inputMode)
                emit inputModeChanged(m_inputMode);
        });
    };
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, trigger);
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, trigger);
}

void Platform::detectRuntime() {
    const QString envAndroid = qEnvironmentVariable("VELQI_ANDROID").trimmed().toLower();
    const QString envRuntime = qEnvironmentVariable("VELQI_RUNTIME").trimmed().toLower();
    const QString termuxVer  = qEnvironmentVariable("TERMUX_VERSION");
    const QString prefixEnv  = qEnvironmentVariable("PREFIX");
    const bool hasTermuxPrefix = prefixEnv.contains(QLatin1String("com.termux")) ||
                                 QDir(QStringLiteral("/data/data/com.termux/files/usr")).exists();
    const bool hasAndroidMarker = !qEnvironmentVariable("ANDROID_ROOT").isEmpty() ||
                                  QFile::exists(QStringLiteral("/system/build.prop")) ||
                                  QFile::exists(QStringLiteral("/etc/velqi/android-runtime"));

    const QString envStandalone = qEnvironmentVariable("VELQI_STANDALONE_APK").trimmed().toLower();
    if (envStandalone == QLatin1String("1") || envStandalone == QLatin1String("true") ||
        envRuntime == QLatin1String("standalone-apk")) {
        m_isAndroid = true;
        m_runtime = RuntimeKind::StandaloneApk;
    } else if (envRuntime == QLatin1String("termux-native")) {
        m_isAndroid = true;
        m_runtime = RuntimeKind::TermuxNative;
    } else if (envRuntime == QLatin1String("termux-proot") || envRuntime == QLatin1String("termux-x11")) {
        m_isAndroid = true;
        m_runtime = RuntimeKind::TermuxPRoot;
    } else if (envAndroid == QLatin1String("1") || envAndroid == QLatin1String("true") || hasTermuxPrefix || !termuxVer.isEmpty() || hasAndroidMarker) {
        m_isAndroid = true;
        // Native Termux uses $PREFIX=/data/data/com.termux/files/usr (Bionic),
        // whereas PRoot Debian ARM64 runs with standard /usr + /etc/debian_version.
        if (prefixEnv.contains(QLatin1String("com.termux")) && !QFile::exists(QStringLiteral("/etc/debian_version")))
            m_runtime = RuntimeKind::TermuxNative;
        else
            m_runtime = RuntimeKind::TermuxPRoot;
    } else {
        m_isAndroid = false;
        m_runtime = RuntimeKind::PC;
    }
}

QString Platform::runtimeDisplayName() const {
    switch (m_runtime) {
    case RuntimeKind::StandaloneApk:
        return QStringLiteral("Android · Velqi Desktop Standalone APK (ARM64 PRoot + Embedded X11)");
    case RuntimeKind::TermuxNative:
        return QStringLiteral("Android · Termux Native + Termux:X11 (ARM64)");
    case RuntimeKind::TermuxPRoot:
        return QStringLiteral("Android · Debian ARM64 PRoot + Native Termux:X11");
    case RuntimeKind::PC:
    default:
        return QStringLiteral("Velqi OS Desktop (Linux)");
    }
}

bool Platform::sendHostCommand(const QString &cmd, const QString &arg) const {
    const QString ipcDir = qEnvironmentVariable("VELQI_HOST_IPC_DIR", QStringLiteral("/run/velqi/host-ipc"));
    if (!QDir(ipcDir).exists()) {
        if (!isStandaloneApk()) return false;
        QDir().mkpath(ipcDir);
    }
    QJsonObject o;
    o[QStringLiteral("cmd")] = cmd;
    if (!arg.isEmpty()) o[QStringLiteral("arg")] = arg;
    const QString stamp = QString::number(QDateTime::currentMSecsSinceEpoch());
    const QString tmpPath = ipcDir + QStringLiteral("/.cmd-%1.tmp").arg(stamp);
    const QString finalPath = ipcDir + QStringLiteral("/cmd-%1.json").arg(stamp);
    QFile f(tmpPath);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) return false;
    f.write(QJsonDocument(o).toJson(QJsonDocument::Compact));
    f.flush();
    f.close();
    return QFile::rename(tmpPath, finalPath);
}

bool Platform::openAndroidAppSettings(const QString &section) const {
    return sendHostCommand(QStringLiteral("open_app_settings"), section);
}

QString Platform::prefixPath() const {
    const QString velqiPrefix = qEnvironmentVariable("VELQI_PREFIX");
    if (!velqiPrefix.isEmpty() && QDir(velqiPrefix).exists())
        return velqiPrefix;
    const QString termuxPrefix = qEnvironmentVariable("PREFIX");
    if (!termuxPrefix.isEmpty() && QDir(termuxPrefix + QStringLiteral("/share/velqi")).exists())
        return termuxPrefix;
    const QString localPrefix = QDir::homePath() + QStringLiteral("/.local");
    if (QDir(localPrefix + QStringLiteral("/share/velqi")).exists())
        return localPrefix;
    return QStringLiteral("/usr");
}

QString Platform::shareDir() const {
    return prefixPath() + QStringLiteral("/share/velqi");
}

QString Platform::configDir() const {
    const QString dir = QDir::homePath() + QStringLiteral("/.config/velqi");
    QDir().mkpath(dir);
    return dir;
}

QString Platform::stateDir() const {
    const QString envState = qEnvironmentVariable("VELQI_STATE_DIR");
    if (!envState.isEmpty()) {
        QDir().mkpath(envState);
        return envState;
    }
    if (m_isAndroid) {
        const QString dir = QDir::homePath() + QStringLiteral("/.local/share/velqi");
        QDir().mkpath(dir);
        return dir;
    }
    return QStringLiteral("/var/lib/velqi");
}

QString Platform::inputConfigPath() {
    const QString dir = QDir::homePath() + QStringLiteral("/.config/velqi");
    QDir().mkpath(dir);
    return dir + QStringLiteral("/input-mode.conf");
}

void Platform::ensureWatch() {
    const QString p = inputConfigPath();
    const QString dir = QFileInfo(p).absolutePath();
    if (!dir.isEmpty() && QDir(dir).exists() && !m_watcher.directories().contains(dir))
        m_watcher.addPath(dir);
    if (QFile::exists(p) && !m_watcher.files().contains(p))
        m_watcher.addPath(p);
}

void Platform::reload() {
    QSettings s(inputConfigPath(), QSettings::IniFormat);
    m_autoDetectInput = s.value(QStringLiteral("auto_detect"), m_isAndroid).toBool();
    m_oskEnabled = s.value(QStringLiteral("osk_enabled"), m_isAndroid).toBool();
    m_displayScale = qBound(0.85, s.value(QStringLiteral("display_scale"), 1.0).toDouble(), 2.25);
    m_orientationPref = s.value(QStringLiteral("orientation_pref"), QStringLiteral("auto")).toString().trimmed().toLower();
    if (m_orientationPref != QLatin1String("portrait") && m_orientationPref != QLatin1String("landscape"))
        m_orientationPref = QStringLiteral("auto");

    const QString modeStr = s.value(QStringLiteral("mode"), QString()).toString().trimmed().toLower();
    if (modeStr == QLatin1String("touch")) {
        m_inputMode = InputMode::Touch;
    } else if (modeStr == QLatin1String("mouse")) {
        m_inputMode = InputMode::Mouse;
    } else {
        m_inputMode = m_isAndroid ? recommendedInputMode() : InputMode::Mouse;
    }
}

void Platform::saveConfig() {
    QSettings s(inputConfigPath(), QSettings::IniFormat);
    s.setValue(QStringLiteral("mode"), m_inputMode == InputMode::Touch ? QStringLiteral("touch") : QStringLiteral("mouse"));
    s.setValue(QStringLiteral("auto_detect"), m_autoDetectInput);
    s.setValue(QStringLiteral("osk_enabled"), m_oskEnabled);
    s.setValue(QStringLiteral("display_scale"), m_displayScale);
    s.setValue(QStringLiteral("orientation_pref"), m_orientationPref);
    s.sync();
    ensureWatch();
}

void Platform::setInputMode(InputMode mode, bool persist) {
    if (m_inputMode == mode && !persist)
        return;
    m_inputMode = mode;
    if (persist)
        saveConfig();
    emit inputModeChanged(m_inputMode);
    emit configChanged();
    if (persist)
        Ipc::notifyDesktopChanged();
}

void Platform::toggleInputMode(bool persist) {
    setInputMode(m_inputMode == InputMode::Touch ? InputMode::Mouse : InputMode::Touch, persist);
}

void Platform::setAutoDetectInput(bool enabled, bool persist) {
    m_autoDetectInput = enabled;
    if (persist) saveConfig();
    emit configChanged();
}

void Platform::setOskEnabled(bool enabled, bool persist) {
    m_oskEnabled = enabled;
    if (persist) saveConfig();
    emit configChanged();
}

void Platform::setDisplayScale(qreal scale, bool persist) {
    m_displayScale = qBound(0.85, scale, 2.25);
    if (persist) saveConfig();
    emit configChanged();
    if (persist) Ipc::notifyDesktopChanged();
}

void Platform::setOrientationPreference(const QString &pref, bool persist) {
    const QString p = pref.trimmed().toLower();
    m_orientationPref = (p == QLatin1String("portrait") || p == QLatin1String("landscape")) ? p : QStringLiteral("auto");
    if (persist) saveConfig();
    emit configChanged();
}

QStringList Platform::detectedInputDevices() const {
    QStringList out;
    if (!cmdExists(QStringLiteral("xinput")))
        return out;
    const QString raw = runSimpleCmd(QStringLiteral("xinput"), {QStringLiteral("list"), QStringLiteral("--name-only")}, 1500);
    for (const QString &ln : raw.split('\n', Qt::SkipEmptyParts)) {
        const QString t = ln.trimmed();
        if (!t.isEmpty()) out.append(t);
    }
    return out;
}

bool Platform::hasExternalMouse() const {
    const QStringList devs = detectedInputDevices();
    for (const QString &d : devs) {
        const QString lo = d.toLower();
        if (lo.contains(QLatin1String("virtual core")) || lo.contains(QLatin1String("xtest")) ||
            lo.contains(QLatin1String("termux")) || lo.contains(QLatin1String("touchscreen")))
            continue;
        if (lo.contains(QLatin1String("mouse")) || lo.contains(QLatin1String("trackball")) ||
            lo.contains(QLatin1String("touchpad")) || lo.contains(QLatin1String("logitech")) ||
            lo.contains(QLatin1String("pointer")))
            return true;
    }
    return false;
}

bool Platform::hasExternalKeyboard() const {
    const QStringList devs = detectedInputDevices();
    for (const QString &d : devs) {
        const QString lo = d.toLower();
        if (lo.contains(QLatin1String("virtual core")) || lo.contains(QLatin1String("xtest")) ||
            lo.contains(QLatin1String("termux")) || lo.contains(QLatin1String("power button")))
            continue;
        if (lo.contains(QLatin1String("keyboard")) || lo.contains(QLatin1String("kbd")))
            return true;
    }
    return false;
}

InputMode Platform::recommendedInputMode() const {
    if (!m_isAndroid)
        return InputMode::Mouse;
    if (m_autoDetectInput && hasExternalMouse())
        return InputMode::Mouse;
    return InputMode::Touch;
}

bool Platform::isPortraitScreen(const QScreen *scr) {
    const QScreen *s = scr ? scr : QApplication::primaryScreen();
    if (!s) return false;
    const QSize sz = s->geometry().size();
    return sz.height() > sz.width();
}

bool Platform::isCompactWidth(int widthPx) {
    return widthPx < 740;
}

void Platform::installTouchScroll(QAbstractScrollArea *area) {
    if (!area || !area->viewport())
        return;
    auto updateGesture = [area]() {
        if (!area || !area->viewport()) return;
        if (Platform::instance().isTouchMode()) {
            QScroller::grabGesture(area->viewport(), QScroller::LeftMouseButtonGesture);
        } else {
            QScroller::ungrabGesture(area->viewport());
        }
    };
    updateGesture();
    QObject::connect(&Platform::instance(), &Platform::inputModeChanged, area, [updateGesture](InputMode) {
        updateGesture();
    });
}

QString Platform::androidStorageRoot() const {
    const QString envPath = qEnvironmentVariable("VELQI_ANDROID_STORAGE");
    if (!envPath.isEmpty() && QDir(envPath).exists())
        return envPath;
    const QStringList candidates = {
        QDir::homePath() + QStringLiteral("/storage"),
        QStringLiteral("/data/data/com.termux/files/home/storage"),
        QStringLiteral("/sdcard"),
        QStringLiteral("/storage/emulated/0")
    };
    for (const QString &c : candidates) {
        if (QDir(c).exists())
            return c;
    }
    return QString();
}

bool Platform::hasAndroidStorageAccess() const {
    const QString root = androidStorageRoot();
    if (root.isEmpty()) return false;
    QDir d(root);
    return d.exists() && d.isReadable();
}

QList<StorageFolder> Platform::androidStorageFolders() const {
    QList<StorageFolder> list;
    const QString root = androidStorageRoot();
    const bool isTermuxSymlinkLayout = !root.isEmpty() && QDir(root + QStringLiteral("/shared")).exists();
    const QString base = isTermuxSymlinkLayout ? (root + QStringLiteral("/shared")) : root;

    auto add = [&](const QString &id, const QString &label, const QString &icon,
                   const QString &termuxSub, const QString &sdcardSub) {
        QString p;
        if (isTermuxSymlinkLayout && QDir(root + QLatin1Char('/') + termuxSub).exists())
            p = root + QLatin1Char('/') + termuxSub;
        else if (!base.isEmpty())
            p = sdcardSub.isEmpty() ? base : (base + QLatin1Char('/') + sdcardSub);
        const bool ok = !p.isEmpty() && QDir(p).exists() && QDir(p).isReadable();
        list.append({id, label, icon, p, ok});
    };

    add(QStringLiteral("shared"),    QStringLiteral("Internal Storage"), QStringLiteral("drive"),    QStringLiteral("shared"),    QString());
    add(QStringLiteral("downloads"), QStringLiteral("Downloads"),        QStringLiteral("download"), QStringLiteral("downloads"), QStringLiteral("Download"));
    add(QStringLiteral("documents"), QStringLiteral("Documents"),        QStringLiteral("folder"),   QStringLiteral("documents"), QStringLiteral("Documents"));
    add(QStringLiteral("pictures"),  QStringLiteral("Pictures"),         QStringLiteral("gallery"),  QStringLiteral("pictures"),  QStringLiteral("Pictures"));
    add(QStringLiteral("music"),     QStringLiteral("Music"),            QStringLiteral("volume"),   QStringLiteral("music"),     QStringLiteral("Music"));
    add(QStringLiteral("movies"),    QStringLiteral("Videos"),           QStringLiteral("display"),  QStringLiteral("movies"),    QStringLiteral("Movies"));

    // Detect accessible external SD/USB storage mounted by Termux (~/storage/external-*) or Android (/storage/<UUID>)
    if (!root.isEmpty()) {
        QDir rd(root);
        for (const QString &e : rd.entryList({QStringLiteral("external-*")}, QDir::Dirs | QDir::NoDotAndDotDot)) {
            const QString ep = rd.filePath(e);
            if (QDir(ep).isReadable())
                list.append({e, QStringLiteral("External Storage (%1)").arg(e), QStringLiteral("drive"), ep, true});
        }
    }
    QDir stDir(QStringLiteral("/storage"));
    if (stDir.exists()) {
        for (const QString &e : stDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
            if (e == QLatin1String("emulated") || e == QLatin1String("self")) continue;
            const QString ep = stDir.filePath(e);
            if (QDir(ep).isReadable())
                list.append({e, QStringLiteral("SD / USB (%1)").arg(e), QStringLiteral("drive"), ep, true});
        }
    }
    return list;
}

bool Platform::requestAndroidStorageSetup() const {
    if (isStandaloneApk())
        return sendHostCommand(QStringLiteral("open_app_settings"), QStringLiteral("storage"));
    if (cmdExists(QStringLiteral("termux-setup-storage")))
        return QProcess::startDetached(QStringLiteral("termux-setup-storage"), {});
    return false;
}

bool Platform::toggleVirtualKeyboard() const {
    if (isStandaloneApk())
        return sendHostCommand(QStringLiteral("toggle_keyboard"));
    if (cmdExists(QStringLiteral("velqi-android-osk")))
        return QProcess::startDetached(QStringLiteral("velqi-android-osk"), {QStringLiteral("toggle")});
    if (cmdExists(QStringLiteral("onboard")))
        return QProcess::startDetached(QStringLiteral("onboard"), {});
    return false;
}

bool Platform::clipboardBridgeAvailable() const {
    if (isStandaloneApk()) return true;
    return cmdExists(QStringLiteral("termux-clipboard-get")) || cmdExists(QStringLiteral("velqi-android-clipboard"));
}

bool Platform::syncClipboardFromAndroid() const {
    if (cmdExists(QStringLiteral("termux-clipboard-get"))) {
        int rc = -1;
        const QString txt = runSimpleCmd(QStringLiteral("termux-clipboard-get"), {}, 1500, &rc);
        if (rc == 0 && QApplication::clipboard()) {
            QApplication::clipboard()->setText(txt);
            return true;
        }
    }
    return false;
}

bool Platform::syncClipboardToAndroid() const {
    if (cmdExists(QStringLiteral("termux-clipboard-set")) && QApplication::clipboard()) {
        QProcess p;
        p.start(QStringLiteral("termux-clipboard-set"), QStringList());
        if (!p.waitForStarted(900)) return false;
        p.write(QApplication::clipboard()->text().toUtf8());
        p.closeWriteChannel();
        return p.waitForFinished(1500) && p.exitCode() == 0;
    }
    return false;
}

AudioInfo Platform::queryAudio() const {
    AudioInfo info;
    if (cmdExists(QStringLiteral("pactl"))) {
        int rc = -1;
        const QString pinfo = runSimpleCmd(QStringLiteral("pactl"), {QStringLiteral("info")}, 1800, &rc);
        if (rc == 0 && !pinfo.isEmpty()) {
            info.backend = QStringLiteral("PulseAudio");
            for (const QString &ln : pinfo.split('\n')) {
                if (ln.startsWith(QLatin1String("Default Sink:")))
                    info.sinkName = ln.section(':', 1).trimmed();
                else if (ln.startsWith(QLatin1String("Default Source:"))) {
                    const QString src = ln.section(':', 1).trimmed();
                    info.micAvailable = !src.isEmpty() && !src.endsWith(QLatin1String(".monitor"));
                }
            }
            const QString volOut = runSimpleCmd(QStringLiteral("pactl"), {QStringLiteral("get-sink-volume"), QStringLiteral("@DEFAULT_SINK@")}, 1500);
            QRegularExpression pctRe(QStringLiteral("(\\d+)%"));
            auto m = pctRe.match(volOut);
            if (m.hasMatch()) info.volumePercent = qBound(0, m.captured(1).toInt(), 150);

            const QString muteOut = runSimpleCmd(QStringLiteral("pactl"), {QStringLiteral("get-sink-mute"), QStringLiteral("@DEFAULT_SINK@")}, 1500);
            info.muted = muteOut.contains(QLatin1String("yes"), Qt::CaseInsensitive);

            const QString sinks = runSimpleCmd(QStringLiteral("pactl"), {QStringLiteral("list"), QStringLiteral("sinks")}, 1800);
            for (const QString &ln : sinks.split('\n')) {
                const QString t = ln.trimmed();
                if (t.startsWith(QLatin1String("Description:")) && info.sinkDescription.isEmpty())
                    info.sinkDescription = t.section(':', 1).trimmed();
                if (t.contains(QLatin1String("bluez"), Qt::CaseInsensitive) || t.contains(QLatin1String("bluetooth"), Qt::CaseInsensitive))
                    info.bluetoothActive = true;
            }
            if (info.sinkDescription.isEmpty())
                info.sinkDescription = info.sinkName.isEmpty() ? QStringLiteral("Android Audio Output") : info.sinkName;
            return info;
        }
    }

    // Fallback to ALSA on PC Woof-CE
    if (cmdExists(QStringLiteral("amixer"))) {
        int rc = -1;
        const QString out = runSimpleCmd(QStringLiteral("amixer"), {QStringLiteral("sget"), QStringLiteral("Master")}, 1500, &rc);
        if (rc == 0 && !out.isEmpty()) {
            info.backend = QStringLiteral("ALSA");
            info.sinkName = QStringLiteral("Master");
            info.sinkDescription = QStringLiteral("ALSA Master Output");
            QRegularExpression pctRe(QStringLiteral("\\[(\\d+)%\\]"));
            auto m = pctRe.match(out);
            if (m.hasMatch()) info.volumePercent = qBound(0, m.captured(1).toInt(), 100);
            info.muted = out.contains(QLatin1String("[off]"));
            return info;
        }
    }

    info.backend = QStringLiteral("Unavailable");
    info.sinkDescription = QStringLiteral("No active PulseAudio or ALSA output detected");
    return info;
}

bool Platform::setVolumePercent(int pct) const {
    pct = qBound(0, pct, 150);
    if (cmdExists(QStringLiteral("pactl"))) {
        int rc = -1;
        runSimpleCmd(QStringLiteral("pactl"), {QStringLiteral("set-sink-volume"), QStringLiteral("@DEFAULT_SINK@"), QStringLiteral("%1%").arg(pct)}, 1200, &rc);
        if (rc == 0) return true;
    }
    if (cmdExists(QStringLiteral("amixer"))) {
        int rc = -1;
        runSimpleCmd(QStringLiteral("amixer"), {QStringLiteral("sset"), QStringLiteral("Master"), QStringLiteral("%1%").arg(qMin(100, pct))}, 1200, &rc);
        return rc == 0;
    }
    return false;
}

bool Platform::toggleMute() const {
    if (cmdExists(QStringLiteral("pactl"))) {
        int rc = -1;
        runSimpleCmd(QStringLiteral("pactl"), {QStringLiteral("set-sink-mute"), QStringLiteral("@DEFAULT_SINK@"), QStringLiteral("toggle")}, 1200, &rc);
        if (rc == 0) return true;
    }
    if (cmdExists(QStringLiteral("amixer"))) {
        int rc = -1;
        runSimpleCmd(QStringLiteral("amixer"), {QStringLiteral("sset"), QStringLiteral("Master"), QStringLiteral("toggle")}, 1200, &rc);
        return rc == 0;
    }
    return false;
}

bool Platform::playTestSound() const {
    if (cmdExists(QStringLiteral("velqi-android-audio")))
        return QProcess::startDetached(QStringLiteral("velqi-android-audio"), {QStringLiteral("test")});
    if (cmdExists(QStringLiteral("paplay"))) {
        // Generate a brief clean 440 Hz tone via python3/sh if available
        return QProcess::startDetached(QStringLiteral("/bin/sh"), {QStringLiteral("-c"),
            QStringLiteral("python3 -c \"import math,struct,sys; r=22050; d=b''.join(struct.pack('<h',int(10000*math.sin(2*math.pi*523.25*i/r)*(1-i/(r*0.35)))) for i in range(int(r*0.35))); sys.stdout.buffer.write(d)\" | pacat --rate=22050 --channels=1 --format=s16le")});
    }
    return false;
}

QString Platform::androidProperty(const QString &prop) const {
    if (cmdExists(QStringLiteral("getprop"))) {
        const QString v = runSimpleCmd(QStringLiteral("getprop"), {prop}, 1000);
        if (!v.isEmpty()) return v;
    }
    QFile devInfo(QStringLiteral("/run/velqi/device-info.env"));
    if (devInfo.open(QIODevice::ReadOnly)) {
        const QString prefix = prop + QLatin1Char('=');
        while (!devInfo.atEnd()) {
            const QString ln = QString::fromUtf8(devInfo.readLine()).trimmed();
            if (ln.startsWith(prefix))
                return ln.mid(prefix.size()).trimmed();
        }
    }
    const QString envOverride = qEnvironmentVariable(("VELQI_MOCK_" + prop).toUpper().replace('.', '_').toUtf8().constData());
    if (!envOverride.isEmpty()) return envOverride;
    return QString();
}

QString Platform::androidVersion() const {
    const QString rel = androidProperty(QStringLiteral("ro.build.version.release"));
    const QString sdk = androidProperty(QStringLiteral("ro.build.version.sdk"));
    if (!rel.isEmpty() && !sdk.isEmpty())
        return QStringLiteral("Android %1 (API %2)").arg(rel, sdk);
    if (!rel.isEmpty())
        return QStringLiteral("Android %1").arg(rel);
    return QString();
}

QString Platform::androidDeviceModel() const {
    const QString mfg = androidProperty(QStringLiteral("ro.product.manufacturer"));
    const QString mdl = androidProperty(QStringLiteral("ro.product.model"));
    if (!mfg.isEmpty() && !mdl.isEmpty()) {
        if (mdl.startsWith(mfg, Qt::CaseInsensitive)) return mdl;
        return mfg + QLatin1Char(' ') + mdl;
    }
    return mdl.isEmpty() ? mfg : mdl;
}

QString Platform::termuxVersion() const {
    const QString v = qEnvironmentVariable("TERMUX_VERSION");
    return v.isEmpty() ? QString() : QStringLiteral("Termux %1").arg(v);
}

QString Platform::graphicsRenderer() const {
    if (cmdExists(QStringLiteral("glxinfo"))) {
        const QString out = runSimpleCmd(QStringLiteral("glxinfo"), {QStringLiteral("-B")}, 2000);
        for (const QString &ln : out.split('\n')) {
            if (ln.contains(QLatin1String("OpenGL renderer string:")))
                return ln.section(':', 1).trimmed();
        }
    }
    const QString gal = qEnvironmentVariable("GALLIUM_DRIVER");
    if (!gal.isEmpty())
        return QStringLiteral("Mesa Gallium (%1)").arg(gal);
    if (qEnvironmentVariable("LIBGL_ALWAYS_SOFTWARE") == QLatin1String("1"))
        return QStringLiteral("Software Rasterizer (Qt5 / X11)");
    return QStringLiteral("X11 Software / Native 2D (Qt5 Raster)");
}

QString Platform::androidBatterySummary() const {
    QFile batFile(QStringLiteral("/run/velqi/battery.txt"));
    if (batFile.open(QIODevice::ReadOnly)) {
        const QString s = QString::fromUtf8(batFile.readAll()).trimmed();
        if (!s.isEmpty()) return s;
    }
    if (cmdExists(QStringLiteral("termux-battery-status"))) {
        int rc = -1;
        const QString raw = runSimpleCmd(QStringLiteral("termux-battery-status"), {}, 2000, &rc);
        if (rc == 0 && !raw.isEmpty()) {
            const QJsonObject obj = QJsonDocument::fromJson(raw.toUtf8()).object();
            if (obj.contains(QLatin1String("percentage"))) {
                const int pct = obj.value(QLatin1String("percentage")).toInt(-1);
                const QString st = obj.value(QLatin1String("status")).toString();
                if (pct >= 0)
                    return st.isEmpty() ? QStringLiteral("%1%").arg(pct) : QStringLiteral("%1% · %2").arg(pct).arg(st);
            }
        }
    }
    return QString();
}

} // namespace Velqi
