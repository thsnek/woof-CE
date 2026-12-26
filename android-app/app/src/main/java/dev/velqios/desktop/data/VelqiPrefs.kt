package dev.velqios.desktop.data

import android.content.Context
import android.content.SharedPreferences
import dev.velqios.desktop.runtime.RuntimePaths
import java.io.File

enum class InputModePref(val key: String, val label: String) {
    DIRECT_TOUCH("direct_touch", "Direct Touch"),
    VIRTUAL_TRACKPAD("virtual_trackpad", "Virtual Trackpad"),
    MOUSE("mouse", "Desktop Mouse");

    val linuxInputMode: String
        get() = if (this == DIRECT_TOUCH) "touch" else "mouse"

    companion object {
        fun fromKey(k: String?): InputModePref =
            entries.firstOrNull { it.key == k } ?: DIRECT_TOUCH
    }
}

enum class OrientationPref(val key: String, val label: String) {
    AUTO("auto", "Automatic"),
    PORTRAIT("portrait", "Portrait Lock"),
    LANDSCAPE("landscape", "Landscape Lock");

    companion object {
        fun fromKey(k: String?): OrientationPref =
            entries.firstOrNull { it.key == k } ?: AUTO
    }
}

enum class RendererPref(val key: String, val label: String) {
    SOFTWARE("software", "Software (Recommended)"),
    VIRGL("virgl", "VirGL Experimental");

    companion object {
        fun fromKey(k: String?): RendererPref =
            entries.firstOrNull { it.key == k } ?: SOFTWARE
    }
}

enum class PerformanceProfilePref(val key: String, val label: String) {
    AUTO("auto", "Automatic"),
    ULTRA_LITE("ultra_lite", "Ultra Lite"),
    POWER_SAVER("power_saver", "Power Saver"),
    BALANCED("balanced", "Balanced"),
    PERFORMANCE("performance", "Performance");

    companion object {
        fun fromKey(k: String?): PerformanceProfilePref =
            entries.firstOrNull { it.key == k } ?: AUTO
    }
}

data class VelqiSettingsSnapshot(
    val setupCompleted: Boolean,
    val runtimeVersion: String,
    val inputMode: InputModePref,
    val autoDetectExternalMouse: Boolean,
    val gestureSensitivity: Float,
    val longPressMs: Int,
    val showKeyboardToolbar: Boolean,
    val orientation: OrientationPref,
    val autoScale: Boolean,
    val manualScalePercent: Int,
    val immersiveFullscreen: Boolean,
    val respectDisplayCutout: Boolean,
    val renderer: RendererPref,
    val audioEnabled: Boolean,
    val clipboardSyncEnabled: Boolean,
    val performanceProfile: PerformanceProfilePref,
    val autoRestartOnCrash: Boolean,
    val keepSessionInBackground: Boolean,
    val storageTreeUri: String?,
    val customManifestUrl: String
)

class VelqiPrefs(private val context: Context) {
    private val prefs: SharedPreferences =
        context.getSharedPreferences("velqi_desktop_prefs", Context.MODE_PRIVATE)

    fun snapshot(): VelqiSettingsSnapshot = VelqiSettingsSnapshot(
        setupCompleted = prefs.getBoolean(KEY_SETUP_COMPLETED, false),
        runtimeVersion = prefs.getString(KEY_RUNTIME_VERSION, "") ?: "",
        inputMode = InputModePref.fromKey(prefs.getString(KEY_INPUT_MODE, InputModePref.DIRECT_TOUCH.key)),
        autoDetectExternalMouse = prefs.getBoolean(KEY_AUTO_MOUSE, true),
        gestureSensitivity = prefs.getFloat(KEY_SENSITIVITY, 1.0f).coerceIn(0.4f, 2.5f),
        longPressMs = prefs.getInt(KEY_LONG_PRESS_MS, 500).coerceIn(250, 900),
        showKeyboardToolbar = prefs.getBoolean(KEY_SHOW_KB_TOOLBAR, true),
        orientation = OrientationPref.fromKey(prefs.getString(KEY_ORIENTATION, OrientationPref.AUTO.key)),
        autoScale = prefs.getBoolean(KEY_AUTO_SCALE, true),
        manualScalePercent = prefs.getInt(KEY_MANUAL_SCALE, 100).coerceIn(75, 200),
        immersiveFullscreen = prefs.getBoolean(KEY_IMMERSIVE, true),
        respectDisplayCutout = prefs.getBoolean(KEY_CUTOUT, true),
        renderer = RendererPref.fromKey(prefs.getString(KEY_RENDERER, RendererPref.SOFTWARE.key)),
        audioEnabled = prefs.getBoolean(KEY_AUDIO_ENABLED, true),
        clipboardSyncEnabled = prefs.getBoolean(KEY_CLIPBOARD_SYNC, true),
        performanceProfile = PerformanceProfilePref.fromKey(
            prefs.getString(KEY_PERF_PROFILE, PerformanceProfilePref.AUTO.key)
        ),
        autoRestartOnCrash = prefs.getBoolean(KEY_AUTO_RESTART, true),
        keepSessionInBackground = prefs.getBoolean(KEY_KEEP_BG, true),
        storageTreeUri = prefs.getString(KEY_STORAGE_URI, null),
        customManifestUrl = prefs.getString(KEY_MANIFEST_URL, DEFAULT_MANIFEST_URL) ?: DEFAULT_MANIFEST_URL
    )

    var setupCompleted: Boolean
        get() = prefs.getBoolean(KEY_SETUP_COMPLETED, false)
        set(v) = prefs.edit().putBoolean(KEY_SETUP_COMPLETED, v).apply()

    var runtimeVersion: String
        get() = prefs.getString(KEY_RUNTIME_VERSION, "") ?: ""
        set(v) = prefs.edit().putString(KEY_RUNTIME_VERSION, v).apply()

    var inputMode: InputModePref
        get() = InputModePref.fromKey(prefs.getString(KEY_INPUT_MODE, InputModePref.DIRECT_TOUCH.key))
        set(v) {
            prefs.edit().putString(KEY_INPUT_MODE, v.key).apply()
            syncLinuxDesktopConfigs()
        }

    var autoDetectExternalMouse: Boolean
        get() = prefs.getBoolean(KEY_AUTO_MOUSE, true)
        set(v) {
            prefs.edit().putBoolean(KEY_AUTO_MOUSE, v).apply()
            syncLinuxDesktopConfigs()
        }

    var gestureSensitivity: Float
        get() = prefs.getFloat(KEY_SENSITIVITY, 1.0f).coerceIn(0.4f, 2.5f)
        set(v) = prefs.edit().putFloat(KEY_SENSITIVITY, v.coerceIn(0.4f, 2.5f)).apply()

    var longPressMs: Int
        get() = prefs.getInt(KEY_LONG_PRESS_MS, 500).coerceIn(250, 900)
        set(v) = prefs.edit().putInt(KEY_LONG_PRESS_MS, v.coerceIn(250, 900)).apply()

    var showKeyboardToolbar: Boolean
        get() = prefs.getBoolean(KEY_SHOW_KB_TOOLBAR, true)
        set(v) = prefs.edit().putBoolean(KEY_SHOW_KB_TOOLBAR, v).apply()

    var orientation: OrientationPref
        get() = OrientationPref.fromKey(prefs.getString(KEY_ORIENTATION, OrientationPref.AUTO.key))
        set(v) {
            prefs.edit().putString(KEY_ORIENTATION, v.key).apply()
            syncLinuxDesktopConfigs()
        }

    var autoScale: Boolean
        get() = prefs.getBoolean(KEY_AUTO_SCALE, true)
        set(v) {
            prefs.edit().putBoolean(KEY_AUTO_SCALE, v).apply()
            syncLinuxDesktopConfigs()
        }

    var manualScalePercent: Int
        get() = prefs.getInt(KEY_MANUAL_SCALE, 100).coerceIn(75, 200)
        set(v) {
            prefs.edit().putInt(KEY_MANUAL_SCALE, v.coerceIn(75, 200)).apply()
            syncLinuxDesktopConfigs()
        }

    var immersiveFullscreen: Boolean
        get() = prefs.getBoolean(KEY_IMMERSIVE, true)
        set(v) = prefs.edit().putBoolean(KEY_IMMERSIVE, v).apply()

    var respectDisplayCutout: Boolean
        get() = prefs.getBoolean(KEY_CUTOUT, true)
        set(v) = prefs.edit().putBoolean(KEY_CUTOUT, v).apply()

    var renderer: RendererPref
        get() = RendererPref.fromKey(prefs.getString(KEY_RENDERER, RendererPref.SOFTWARE.key))
        set(v) = prefs.edit().putString(KEY_RENDERER, v.key).apply()

    var audioEnabled: Boolean
        get() = prefs.getBoolean(KEY_AUDIO_ENABLED, true)
        set(v) = prefs.edit().putBoolean(KEY_AUDIO_ENABLED, v).apply()

    var clipboardSyncEnabled: Boolean
        get() = prefs.getBoolean(KEY_CLIPBOARD_SYNC, true)
        set(v) = prefs.edit().putBoolean(KEY_CLIPBOARD_SYNC, v).apply()

    var performanceProfile: PerformanceProfilePref
        get() = PerformanceProfilePref.fromKey(prefs.getString(KEY_PERF_PROFILE, PerformanceProfilePref.AUTO.key))
        set(v) {
            prefs.edit().putString(KEY_PERF_PROFILE, v.key).apply()
            syncLinuxDesktopConfigs()
        }

    var autoRestartOnCrash: Boolean
        get() = prefs.getBoolean(KEY_AUTO_RESTART, true)
        set(v) = prefs.edit().putBoolean(KEY_AUTO_RESTART, v).apply()

    var keepSessionInBackground: Boolean
        get() = prefs.getBoolean(KEY_KEEP_BG, true)
        set(v) = prefs.edit().putBoolean(KEY_KEEP_BG, v).apply()

    var storageTreeUri: String?
        get() = prefs.getString(KEY_STORAGE_URI, null)
        set(v) = prefs.edit().putString(KEY_STORAGE_URI, v).apply()

    var customManifestUrl: String
        get() = prefs.getString(KEY_MANIFEST_URL, DEFAULT_MANIFEST_URL) ?: DEFAULT_MANIFEST_URL
        set(v) = prefs.edit().putString(KEY_MANIFEST_URL, v.ifBlank { DEFAULT_MANIFEST_URL }).apply()

    /**
     * Synchronizes Android app preferences into Linux ~/.config/velqi/ config files so running
     * velqi-shell and Qt5 apps react live via QFileSystemWatcher without session restart.
     */
    fun syncLinuxDesktopConfigs() {
        runCatching {
            val paths = RuntimePaths(context)
            val cfgDir = File(paths.userHomeDir, ".config/velqi").apply { mkdirs() }
            val snap = snapshot()
            val scaleFactor = if (snap.autoScale) 1.0 else snap.manualScalePercent / 100.0
            File(cfgDir, "input-mode.conf").writeText(
                buildString {
                    appendLine("[input]")
                    appendLine("mode=${snap.inputMode.linuxInputMode}")
                    appendLine("auto_detect=${snap.autoDetectExternalMouse}")
                    appendLine("osk_enabled=true")
                    appendLine("display_scale=$scaleFactor")
                    appendLine("orientation=${snap.orientation.key}")
                }
            )
            File(cfgDir, "performance.conf").writeText(
                buildString {
                    appendLine("[performance]")
                    appendLine("profile=${snap.performanceProfile.key}")
                }
            )
        }
    }

    /**
     * Computes target X11 desktop dimensions from the non-IME Android viewport
     * size + scale preference, using the pre-regression divisor tiers so the
     * desktop keeps its original proportions (e.g. 1080x2400 @ 2.625 density
     * -> ~582x1296). The IME never feeds into this: keyboard open/close only
     * pans the canvas, it never resizes or rescales the desktop.
     */
    fun computeDesktopDimensions(viewportW: Int, viewportH: Int, density: Float): Pair<Int, Int> {
        if (viewportW <= 0 || viewportH <= 0) return 1280 to 800
        val snap = snapshot()
        return scaledViewport(
            viewportW, viewportH,
            desktopDivisor(density, snap.autoScale, snap.manualScalePercent)
        )
    }

    companion object {
        const val DEFAULT_MANIFEST_URL =
            "https://velqios.dev/v1/stable.json"
        const val FALLBACK_MANIFEST_URL =
            "https://raw.githubusercontent.com/thsnek/velqios/velqi-updates/v1/stable.json"

        private const val KEY_SETUP_COMPLETED = "setup_completed"
        private const val KEY_RUNTIME_VERSION = "runtime_version"
        private const val KEY_INPUT_MODE = "input_mode"
        private const val KEY_AUTO_MOUSE = "auto_detect_external_mouse"
        private const val KEY_SENSITIVITY = "gesture_sensitivity"
        private const val KEY_LONG_PRESS_MS = "long_press_ms"
        private const val KEY_SHOW_KB_TOOLBAR = "show_keyboard_toolbar"
        private const val KEY_ORIENTATION = "orientation"
        private const val KEY_AUTO_SCALE = "auto_scale"
        private const val KEY_MANUAL_SCALE = "manual_scale_percent"
        private const val KEY_IMMERSIVE = "immersive_fullscreen"
        private const val KEY_CUTOUT = "respect_display_cutout"
        private const val KEY_RENDERER = "renderer"
        private const val KEY_AUDIO_ENABLED = "audio_enabled"
        private const val KEY_CLIPBOARD_SYNC = "clipboard_sync_enabled"
        private const val KEY_PERF_PROFILE = "performance_profile"
        private const val KEY_AUTO_RESTART = "auto_restart_on_crash"
        private const val KEY_KEEP_BG = "keep_session_in_background"
        private const val KEY_STORAGE_URI = "storage_tree_uri"
        private const val KEY_MANIFEST_URL = "custom_manifest_url"
    }
}

/** Pre-regression scaling tiers; do not shrink the desktop to fit the IME. */
internal fun desktopDivisor(density: Float, autoScale: Boolean, manualScalePercent: Int): Float {
    val divisor = if (autoScale) {
        when {
            density >= 3.0f -> 2.15f
            density >= 2.25f -> 1.85f
            density >= 1.75f -> 1.45f
            else -> 1.0f
        }
    } else {
        // Higher scale % -> lower logical X11 pixel count -> larger UI elements
        (manualScalePercent / 100f) * (density.coerceIn(1.0f, 3.5f) / 1.5f)
    }
    return divisor.coerceIn(0.65f, 3.2f)
}

internal fun scaledViewport(viewportW: Int, viewportH: Int, divisor: Float): Pair<Int, Int> {
    if (viewportW <= 0 || viewportH <= 0) return 1280 to 800
    val safeDiv = divisor.coerceIn(0.65f, 3.2f)
    val minSide = minOf(viewportW, viewportH).toFloat()
    val maxSide = maxOf(viewportW, viewportH).toFloat()
    // Keep exact viewport aspect ratio; ensure shortest side is readable (>= 420px) and longest <= 2560px.
    val factor = (1f / safeDiv)
        .coerceAtLeast(420f / minSide)
        .coerceAtMost(2560f / maxSide)
    fun even(v: Int) = (v * factor).toInt().coerceIn(320, 2560) and 1.inv()
    return even(viewportW) to even(viewportH)
}

internal fun computeImePanY(
    surfaceHeight: Int,
    imeBottomPx: Int,
    toolbarHeightPx: Int,
    lastTouchSurfaceY: Float
): Float {
    if (imeBottomPx <= 0 || surfaceHeight <= 0) return 0f
    val visibleBottom = (surfaceHeight - imeBottomPx - toolbarHeightPx).coerceAtLeast(120)
    val margin = 72
    if (lastTouchSurfaceY <= visibleBottom - margin) return 0f
    return (lastTouchSurfaceY - (visibleBottom - margin))
        .coerceIn(0f, imeBottomPx.toFloat())
}
