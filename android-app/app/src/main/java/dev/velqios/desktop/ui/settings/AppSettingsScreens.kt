package dev.velqios.desktop.ui.settings

import android.content.Context
import android.content.Intent
import android.net.Uri
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.automirrored.outlined.ArrowBack
import androidx.compose.material.icons.outlined.Backup
import androidx.compose.material.icons.outlined.BatteryStd
import androidx.compose.material.icons.outlined.Build
import androidx.compose.material.icons.outlined.DesktopWindows
import androidx.compose.material.icons.outlined.DisplaySettings
import androidx.compose.material.icons.outlined.Folder
import androidx.compose.material.icons.outlined.GraphicEq
import androidx.compose.material.icons.outlined.Info
import androidx.compose.material.icons.outlined.Keyboard
import androidx.compose.material.icons.outlined.Memory
import androidx.compose.material.icons.outlined.RestartAlt
import androidx.compose.material.icons.outlined.Security
import androidx.compose.material.icons.outlined.SystemUpdate
import androidx.compose.material.icons.outlined.TouchApp
import androidx.compose.material.icons.outlined.Tune
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.Button
import androidx.compose.material3.ButtonDefaults
import androidx.compose.material3.Checkbox
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.LinearProgressIndicator
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Scaffold
import androidx.compose.material3.Slider
import androidx.compose.material3.Surface
import androidx.compose.material3.Switch
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.material3.TopAppBar
import androidx.compose.runtime.Composable
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.unit.dp
import dev.velqios.desktop.BuildConfig
import dev.velqios.desktop.data.DeviceProbe
import dev.velqios.desktop.data.InputModePref
import dev.velqios.desktop.data.OrientationPref
import dev.velqios.desktop.data.PerformanceProfilePref
import dev.velqios.desktop.data.PermissionStatusSnapshot
import dev.velqios.desktop.data.RendererPref
import dev.velqios.desktop.data.VelqiPrefs
import dev.velqios.desktop.data.VelqiReleaseManifest
import dev.velqios.desktop.runtime.InstallProgress
import dev.velqios.desktop.runtime.InstallStage
import dev.velqios.desktop.runtime.RuntimeInstaller
import dev.velqios.desktop.runtime.RuntimePaths
import dev.velqios.desktop.runtime.SessionManager
import dev.velqios.desktop.runtime.SessionPhase
import kotlinx.coroutines.launch
import kotlin.math.roundToInt

enum class SettingsSection(
    val id: String,
    val title: String,
    val subtitle: String,
    val icon: ImageVector
) {
    DISPLAY("display", "Display & orientation", "Rotation lock, fullscreen, cutout handling", Icons.Outlined.DisplaySettings),
    SCALING("scaling", "Resolution & scaling", "Automatic DPI or manual scaling factor", Icons.Outlined.Tune),
    INPUT("input", "Touch & mouse", "Direct touch, trackpad, desktop mouse", Icons.Outlined.TouchApp),
    KEYBOARD("keyboard", "Keyboard & gestures", "Accessory bar, sensitivity, long-press timing", Icons.Outlined.Keyboard),
    GRAPHICS("graphics", "Graphics renderer", "Software rasterizer or experimental VirGL", Icons.Outlined.Memory),
    AUDIO_CLIP("audio", "Audio & clipboard", "PulseAudio bridge and clipboard sync", Icons.Outlined.GraphicEq),
    STORAGE("storage", "Storage management", "Shared folder access, runtime & home usage", Icons.Outlined.Folder),
    PERFORMANCE("performance", "Performance & battery", "Velqi performance profile and battery exemption", Icons.Outlined.BatteryStd),
    SESSION("session", "Session management", "Resume, restart, stop, crash recovery, logs", Icons.Outlined.DesktopWindows),
    PERMISSIONS("permissions", "Permissions", "Review and grant optional Android permissions", Icons.Outlined.Security),
    UPDATES("updates", "Updates", "GitHub Releases APK & runtime updates, rollback", Icons.Outlined.SystemUpdate),
    REPAIR("repair", "Repair installation", "Verify runtime integrity or reinstall cleanly", Icons.Outlined.Build),
    BACKUP("backup", "Export & restore user data", "Backup or restore /root personal files & configs", Icons.Outlined.Backup),
    RESET("reset", "Reset runtime", "Wipe runtime environment with confirmation", Icons.Outlined.RestartAlt),
    ABOUT("about", "About VelqiOS Desktop", "Version, device capabilities, licenses", Icons.Outlined.Info);

    companion object {
        fun fromId(id: String?): SettingsSection? = entries.firstOrNull { it.id == id }
    }
}

@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun AppSettingsRoot(
    context: Context,
    prefs: VelqiPrefs,
    initialSection: String?,
    permissions: PermissionStatusSnapshot,
    onBack: () -> Unit,
    onOpenDesktop: () -> Unit,
    onLaunchSetup: () -> Unit,
    onRequestNotifications: () -> Unit,
    onPickStorageFolder: () -> Unit,
    onRequestBatteryExemption: () -> Unit,
    onRequestMicrophone: () -> Unit,
    onRequestBluetooth: () -> Unit,
    onOpenAndroidAppInfo: () -> Unit,
    onExportBackup: ((Uri) -> Unit) -> Unit,
    onRestoreBackup: ((Uri) -> Unit) -> Unit,
    onPickLocalRuntime: ((Uri) -> Unit) -> Unit
) {
    var activeSection by remember { mutableStateOf(SettingsSection.fromId(initialSection)) }
    var snap by remember { mutableStateOf(prefs.snapshot()) }
    val refreshSnap = { snap = prefs.snapshot() }

    Scaffold(
        containerColor = MaterialTheme.colorScheme.background,
        topBar = {
            TopAppBar(
                title = { Text(activeSection?.title ?: "VelqiOS Desktop settings") },
                navigationIcon = {
                    IconButton(onClick = {
                        if (activeSection != null) activeSection = null else onBack()
                    }) {
                        Icon(Icons.AutoMirrored.Outlined.ArrowBack, contentDescription = "Back")
                    }
                },
                actions = {
                    TextButton(onClick = onOpenDesktop) {
                        Text("Desktop")
                    }
                }
            )
        }
    ) { innerPadding ->
        if (activeSection == null) {
            LazyColumn(
                modifier = Modifier
                    .fillMaxSize()
                    .padding(innerPadding)
                    .padding(horizontal = 16.dp, vertical = 8.dp),
                verticalArrangement = Arrangement.spacedBy(8.dp)
            ) {
                items(SettingsSection.entries) { sec ->
                    Surface(
                        color = MaterialTheme.colorScheme.surfaceContainer,
                        shape = RoundedCornerShape(12.dp),
                        modifier = Modifier
                            .fillMaxWidth()
                            .clickable { activeSection = sec }
                    ) {
                        Row(
                            modifier = Modifier.padding(horizontal = 14.dp, vertical = 14.dp),
                            verticalAlignment = Alignment.CenterVertically,
                            horizontalArrangement = Arrangement.spacedBy(14.dp)
                        ) {
                            Icon(
                                imageVector = sec.icon,
                                contentDescription = null,
                                tint = MaterialTheme.colorScheme.primary,
                                modifier = Modifier.size(22.dp)
                            )
                            Column(modifier = Modifier.weight(1f)) {
                                Text(sec.title, style = MaterialTheme.typography.titleMedium)
                                Text(sec.subtitle, style = MaterialTheme.typography.bodyMedium, color = MaterialTheme.colorScheme.onSurfaceVariant)
                            }
                        }
                    }
                }
                item { Spacer(modifier = Modifier.height(16.dp)) }
            }
        } else {
            Column(
                modifier = Modifier
                    .fillMaxSize()
                    .padding(innerPadding)
                    .verticalScroll(rememberScrollState())
                    .padding(horizontal = 18.dp, vertical = 12.dp),
                verticalArrangement = Arrangement.spacedBy(14.dp)
            ) {
                when (activeSection!!) {
                    SettingsSection.DISPLAY -> DisplaySection(snap, prefs, refreshSnap)
                    SettingsSection.SCALING -> ScalingSection(snap, prefs, refreshSnap)
                    SettingsSection.INPUT -> InputSection(snap, prefs, refreshSnap)
                    SettingsSection.KEYBOARD -> KeyboardSection(snap, prefs, refreshSnap)
                    SettingsSection.GRAPHICS -> GraphicsSection(snap, prefs, refreshSnap)
                    SettingsSection.AUDIO_CLIP -> AudioClipboardSection(snap, prefs, refreshSnap)
                    SettingsSection.STORAGE -> StorageSection(context, snap, prefs, onPickStorageFolder, refreshSnap)
                    SettingsSection.PERFORMANCE -> PerformanceSection(snap, prefs, permissions, onRequestBatteryExemption, refreshSnap)
                    SettingsSection.SESSION -> SessionSection(snap, prefs, onOpenDesktop, refreshSnap)
                    SettingsSection.PERMISSIONS -> PermissionsSection(
                        permissions,
                        onRequestNotifications,
                        onPickStorageFolder,
                        onRequestBatteryExemption,
                        onRequestMicrophone,
                        onRequestBluetooth,
                        onOpenAndroidAppInfo
                    )
                    SettingsSection.UPDATES -> UpdatesSection(context, snap, prefs, onPickLocalRuntime, refreshSnap)
                    SettingsSection.REPAIR -> RepairSection(context, prefs, onPickLocalRuntime)
                    SettingsSection.BACKUP -> BackupSection(context, onExportBackup, onRestoreBackup)
                    SettingsSection.RESET -> ResetSection(context, prefs, onLaunchSetup)
                    SettingsSection.ABOUT -> AboutSection(context, snap)
                }
            }
        }
    }
}

@Composable
private fun DisplaySection(snap: dev.velqios.desktop.data.VelqiSettingsSnapshot, prefs: VelqiPrefs, onChanged: () -> Unit) {
    SettingsCard("Orientation") {
        OrientationPref.entries.forEach { o ->
            OptionPill(o.label, snap.orientation == o) {
                prefs.orientation = o
                onChanged()
            }
        }
    }
    SettingsCard("System bars & display cutout") {
        SettingSwitch("Immersive fullscreen", "Hide Android status & navigation bars during desktop use", snap.immersiveFullscreen) {
            prefs.immersiveFullscreen = it; onChanged()
        }
        HorizontalDivider(color = MaterialTheme.colorScheme.outlineVariant)
        SettingSwitch("Respect display cutout", "Inset desktop edges away from camera notches", snap.respectDisplayCutout) {
            prefs.respectDisplayCutout = it; onChanged()
        }
    }
}

@Composable
private fun ScalingSection(snap: dev.velqios.desktop.data.VelqiSettingsSnapshot, prefs: VelqiPrefs, onChanged: () -> Unit) {
    SettingsCard("Desktop resolution & DPI scaling") {
        SettingSwitch("Automatic scaling", "Match desktop resolution automatically to device density", snap.autoScale) {
            prefs.autoScale = it; onChanged()
        }
        if (!snap.autoScale) {
            Text("Manual scale: ${snap.manualScalePercent}%", style = MaterialTheme.typography.titleMedium)
            Slider(
                value = snap.manualScalePercent.toFloat(),
                onValueChange = {
                    prefs.manualScalePercent = ((it / 5f).roundToInt() * 5).coerceIn(75, 200)
                    onChanged()
                },
                valueRange = 75f..200f
            )
            Text(
                "Higher scale percentages render larger controls; lower percentages show more desktop space. Applies immediately when returning to Desktop.",
                style = MaterialTheme.typography.bodyMedium,
                color = MaterialTheme.colorScheme.onSurfaceVariant
            )
        }
    }
}

@Composable
private fun InputSection(snap: dev.velqios.desktop.data.VelqiSettingsSnapshot, prefs: VelqiPrefs, onChanged: () -> Unit) {
    SettingsCard("Pointer & touch mode (live switch)") {
        InputModePref.entries.forEach { mode ->
            OptionPill(mode.label, snap.inputMode == mode) {
                prefs.inputMode = mode
                SessionManager.getDisplayBridge().setShowCursor(mode != InputModePref.DIRECT_TOUCH)
                onChanged()
            }
        }
        HorizontalDivider(color = MaterialTheme.colorScheme.outlineVariant)
        SettingSwitch("Auto-detect external mouse", "Switch to Desktop Mouse mode when physical mouse input is detected", snap.autoDetectExternalMouse) {
            prefs.autoDetectExternalMouse = it; onChanged()
        }
    }
}

@Composable
private fun KeyboardSection(snap: dev.velqios.desktop.data.VelqiSettingsSnapshot, prefs: VelqiPrefs, onChanged: () -> Unit) {
    SettingsCard("Toolbar & gesture tuning") {
        SettingSwitch("Collapsible keyboard accessory toolbar", "Display compact Esc/Tab/Ctrl/Alt/Super/IME toolbar on desktop", snap.showKeyboardToolbar) {
            prefs.showKeyboardToolbar = it; onChanged()
        }
        HorizontalDivider(color = MaterialTheme.colorScheme.outlineVariant)
        Text("Trackpad & scroll sensitivity: ${(snap.gestureSensitivity * 100).roundToInt()}%", style = MaterialTheme.typography.titleMedium)
        Slider(
            value = snap.gestureSensitivity,
            onValueChange = { prefs.gestureSensitivity = it; onChanged() },
            valueRange = 0.5f..2.2f
        )
        HorizontalDivider(color = MaterialTheme.colorScheme.outlineVariant)
        Text("Long-press right-click delay: ${snap.longPressMs} ms", style = MaterialTheme.typography.titleMedium)
        Slider(
            value = snap.longPressMs.toFloat(),
            onValueChange = { prefs.longPressMs = ((it / 25f).roundToInt() * 25).coerceIn(250, 900); onChanged() },
            valueRange = 250f..900f
        )
    }
}

@Composable
private fun GraphicsSection(snap: dev.velqios.desktop.data.VelqiSettingsSnapshot, prefs: VelqiPrefs, onChanged: () -> Unit) {
    SettingsCard("Graphics backend") {
        RendererPref.entries.forEach { r ->
            OptionPill(r.label, snap.renderer == r) {
                prefs.renderer = r; onChanged()
            }
        }
        Text(
            "Software rasterization delivers smooth performance and broad compatibility across Mali and Adreno GPUs. VirGL is experimental and requires session restart.",
            style = MaterialTheme.typography.bodyMedium,
            color = MaterialTheme.colorScheme.onSurfaceVariant
        )
    }
}

@Composable
private fun AudioClipboardSection(snap: dev.velqios.desktop.data.VelqiSettingsSnapshot, prefs: VelqiPrefs, onChanged: () -> Unit) {
    SettingsCard("Audio & clipboard bridge") {
        SettingSwitch("Audio playback bridge", "Stream PulseAudio output natively to Android speakers & Bluetooth audio", snap.audioEnabled) {
            prefs.audioEnabled = it; onChanged()
        }
        HorizontalDivider(color = MaterialTheme.colorScheme.outlineVariant)
        SettingSwitch("Bidirectional clipboard sync", "Synchronize UTF-8 clipboard text between Android and VelqiOS Desktop", snap.clipboardSyncEnabled) {
            prefs.clipboardSyncEnabled = it; onChanged()
        }
    }
}

@Composable
private fun StorageSection(
    context: Context,
    snap: dev.velqios.desktop.data.VelqiSettingsSnapshot,
    prefs: VelqiPrefs,
    onPickStorageFolder: () -> Unit,
    onChanged: () -> Unit
) {
    val paths = remember { RuntimePaths(context) }
    var rtBytes by remember { mutableStateOf(paths.runtimeDiskUsageBytes()) }
    var homeBytes by remember { mutableStateOf(paths.userHomeDiskUsageBytes()) }
    var cacheMsg by remember { mutableStateOf("") }

    SettingsCard("Storage usage") {
        InfoRow("Linux runtime (/rootfs)", DeviceProbe.formatBytes(rtBytes))
        InfoRow("Personal home (/root)", DeviceProbe.formatBytes(homeBytes))
        InfoRow("Linked Android SAF folder", snap.storageTreeUri ?: "Not linked")
        Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            Button(onClick = onPickStorageFolder) { Text("Choose Android Folder") }
            OutlinedButton(onClick = {
                paths.downloadDir.deleteRecursively()
                paths.prootTmpDir.deleteRecursively()
                paths.ensureBaseDirs()
                rtBytes = paths.runtimeDiskUsageBytes()
                homeBytes = paths.userHomeDiskUsageBytes()
                cacheMsg = "Temporary download and PRoot caches cleared."
                onChanged()
            }) { Text("Clear Cache") }
        }
        if (cacheMsg.isNotBlank()) {
            Text(cacheMsg, style = MaterialTheme.typography.labelLarge, color = MaterialTheme.colorScheme.primary)
        }
    }
}

@Composable
private fun PerformanceSection(
    snap: dev.velqios.desktop.data.VelqiSettingsSnapshot,
    prefs: VelqiPrefs,
    permissions: PermissionStatusSnapshot,
    onRequestBatteryExemption: () -> Unit,
    onChanged: () -> Unit
) {
    SettingsCard("Velqi performance profile") {
        PerformanceProfilePref.entries.forEach { prof ->
            OptionPill(prof.label, snap.performanceProfile == prof) {
                prefs.performanceProfile = prof; onChanged()
            }
        }
    }
    SettingsCard("Android battery optimization") {
        InfoRow("Background exemption", if (permissions.batteryOptimizationExempt) "Unrestricted (Recommended)" else "Optimized by Android")
        if (!permissions.batteryOptimizationExempt) {
            OutlinedButton(onClick = onRequestBatteryExemption) { Text("Allow Unrestricted Battery") }
        }
    }
}

@Composable
private fun SessionSection(
    snap: dev.velqios.desktop.data.VelqiSettingsSnapshot,
    prefs: VelqiPrefs,
    onOpenDesktop: () -> Unit,
    onChanged: () -> Unit
) {
    val st by SessionManager.state.collectAsState()
    val logs by SessionManager.logText.collectAsState()

    SettingsCard("Active session") {
        InfoRow("State", "${st.phase.name} · ${st.statusDetail}")
        if (st.desktopWidth > 0) InfoRow("Resolution", "${st.desktopWidth} × ${st.desktopHeight}")
        Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            Button(onClick = onOpenDesktop) { Text(if (st.phase == SessionPhase.RUNNING) "Resume" else "Launch") }
            OutlinedButton(onClick = { SessionManager.restartSession() }) { Text("Restart") }
            OutlinedButton(onClick = { SessionManager.stopSession() }) { Text("Stop") }
        }
        HorizontalDivider(color = MaterialTheme.colorScheme.outlineVariant)
        SettingSwitch("Automatic crash recovery", "Restart PRoot/X11 automatically (with seccomp fallback) if it exits unexpectedly", snap.autoRestartOnCrash) {
            prefs.autoRestartOnCrash = it; onChanged()
        }
        HorizontalDivider(color = MaterialTheme.colorScheme.outlineVariant)
        SettingSwitch("Keep session in background", "Maintain foreground notification while switching to Android apps", snap.keepSessionInBackground) {
            prefs.keepSessionInBackground = it; onChanged()
        }
    }

    SettingsCard("Session diagnostics") {
        Text(
            text = logs.ifBlank { "No session logs recorded yet." },
            style = MaterialTheme.typography.labelMedium.copy(fontFamily = FontFamily.Monospace),
            color = MaterialTheme.colorScheme.onSurfaceVariant
        )
    }
}

@Composable
private fun PermissionsSection(
    p: PermissionStatusSnapshot,
    onNotif: () -> Unit,
    onStorage: () -> Unit,
    onBattery: () -> Unit,
    onMic: () -> Unit,
    onBt: () -> Unit,
    onAppInfo: () -> Unit
) {
    SettingsCard("Android permissions") {
        PermActionRow("Notifications", p.notificationsGranted, "Allow", onNotif)
        PermActionRow("Battery exemption", p.batteryOptimizationExempt, "Configure", onBattery)
        PermActionRow("Shared storage folder (SAF)", p.storageFolderLinked, "Choose", onStorage)
        PermActionRow("Microphone (optional)", p.microphoneGranted, "Allow", onMic)
        PermActionRow("Bluetooth connect (optional)", p.bluetoothConnectGranted, "Allow", onBt)
        HorizontalDivider(color = MaterialTheme.colorScheme.outlineVariant)
        OutlinedButton(onClick = onAppInfo) { Text("Open System App Info") }
    }
}

@Composable
private fun UpdatesSection(
    context: Context,
    snap: dev.velqios.desktop.data.VelqiSettingsSnapshot,
    prefs: VelqiPrefs,
    onPickLocalRuntime: ((Uri) -> Unit) -> Unit,
    onChanged: () -> Unit
) {
    val installer = remember { RuntimeInstaller(context) }
    val scope = rememberCoroutineScope()
    var channel by remember { mutableStateOf(installer.channel) }
    var status by remember { mutableStateOf("") }
    var progress by remember { mutableStateOf<InstallProgress?>(null) }
    var busy by remember { mutableStateOf(false) }
    var offer by remember { mutableStateOf<VelqiReleaseManifest?>(null) }
    var activeJob by remember { mutableStateOf<kotlinx.coroutines.Job?>(null) }
    var hasRollback by remember { mutableStateOf(installer.hasRollbackSnapshot()) }
    suspend fun refresh() {
        busy = true
        offer = null
        status = "Checking signed releases…"
        hasRollback = installer.hasRollbackSnapshot()
        installer.fetchReleaseManifest().onSuccess {
            offer = it
            status = "APK " + it.apk.version + " · " + DeviceProbe.formatBytes(it.apk.sizeBytes) +
                "\nRuntime " + it.runtime.version + " · " + DeviceProbe.formatBytes(it.runtime.sizeBytes) +
                "\n" + it.releaseNotes
        }.onFailure { status = "Check failed: " + it.message }
        busy = false
    }
    androidx.compose.runtime.LaunchedEffect(channel) { refresh() }
    SettingsCard("Software Updates") {
        Text("Installed APK " + BuildConfig.VERSION_NAME + " · Runtime " + prefs.runtimeVersion.ifBlank { "Not installed" })
        Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            for (c in listOf("stable", "beta", "development")) {
                OutlinedButton(enabled = !busy && c != channel, onClick = { installer.channel = c; channel = c }) {
                    Text(if (c == channel) "✓ $c" else c)
                }
            }
        }
        val checked = installer.settings.getLong("checked-$channel", 0)
        Text("Last successful check · " + if (checked == 0L) "Never" else java.util.Date(checked).toString())
        Text(status)
        progress?.let { pr ->
            if (pr.fraction == 0f) LinearProgressIndicator(Modifier.fillMaxWidth()) else LinearProgressIndicator(progress = { pr.fraction.coerceIn(0f, 1f) }, modifier = Modifier.fillMaxWidth())
            Text(pr.detail + " " + if (pr.bytesPerSec > 0) DeviceProbe.formatBytes(pr.bytesPerSec) + "/s" else "")
        }
        Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            Button(enabled = !busy, onClick = { activeJob = scope.launch { refresh() } }) { Text("Check again") }
            if (busy && activeJob != null) {
                OutlinedButton(onClick = {
                    activeJob?.cancel()
                    activeJob = null
                    busy = false
                    progress = null
                    status = "Operation interrupted. Downloads resume on retry; the installed runtime is only swapped after verification."
                }) { Text("Cancel") }
            }
        }
        offer?.let { m ->
            if (m.apk.versionCode > BuildConfig.VERSION_CODE) OutlinedButton(enabled = !busy, onClick = {
                activeJob = scope.launch {
                    busy = true
                    installer.downloadApk(m) { progress = it }.mapCatching { context.startActivity(it) }
                        .onFailure { status = "APK update failed: " + it.message }
                    progress = null
                    busy = false
                }
            }) { Text("Install APK with Android") }
            if (dev.velqios.desktop.runtime.newerVersion(m.runtime.version, prefs.runtimeVersion)) OutlinedButton(enabled = !busy, onClick = {
                activeJob = scope.launch {
                    busy = true
                    SessionManager.stopForMaintenance()
                    installer.installFromGitHub { progress = it }.onSuccess {
                        status = "Runtime installed. Restart desktop."
                        offer = null
                        hasRollback = installer.hasRollbackSnapshot()
                        onChanged()
                    }.onFailure { status = "Update failed: " + it.message }
                    progress = null
                    busy = false
                }
            }) { Text("Stop desktop and update runtime") }
        }
        OutlinedButton(
            enabled = !busy && hasRollback,
            onClick = {
                activeJob = scope.launch {
                    busy = true
                    SessionManager.stopForMaintenance()
                    kotlinx.coroutines.withContext(kotlinx.coroutines.Dispatchers.IO) { installer.rollbackRuntime() }
                        .onSuccess {
                            status = "Restored previous runtime snapshot. Restart desktop."
                            hasRollback = installer.hasRollbackSnapshot()
                            onChanged()
                        }
                        .onFailure { status = "Recovery failed: " + it.message }
                    busy = false
                }
            }
        ) { Text("Restore previous runtime") }
        if (!hasRollback) {
            Text(
                "Rollback is unavailable until a snapshot is created automatically before your first runtime update.",
                style = MaterialTheme.typography.labelMedium,
                color = MaterialTheme.colorScheme.onSurfaceVariant
            )
        }
        val hist = installer.settings.getString("history", "").orEmpty()
        if (hist.isNotBlank()) Text(hist, style = MaterialTheme.typography.labelMedium)
    }
}

@Composable
private fun RepairSection(
    context: Context,
    prefs: VelqiPrefs,
    onPickLocalRuntime: ((Uri) -> Unit) -> Unit
) {
    val installer = remember { RuntimeInstaller(context) }
    val scope = rememberCoroutineScope()
    var issues by remember { mutableStateOf(installer.verifyInstallationIntegrity()) }
    var progress by remember { mutableStateOf<InstallProgress?>(null) }
    var repairMsg by remember { mutableStateOf("") }
    var busy by remember { mutableStateOf(false) }
    var activeJob by remember { mutableStateOf<kotlinx.coroutines.Job?>(null) }

    SettingsCard("Verify & repair installation") {
        if (issues.isEmpty()) {
            Text("All core PRoot, X11, and VelqiOS Desktop components passed integrity checks.", style = MaterialTheme.typography.bodyMedium, color = MaterialTheme.colorScheme.primary)
        } else {
            issues.forEach { Text("• $it", style = MaterialTheme.typography.bodyMedium, color = MaterialTheme.colorScheme.error) }
        }
        if (repairMsg.isNotBlank()) {
            Text(repairMsg, style = MaterialTheme.typography.bodyMedium, color = MaterialTheme.colorScheme.onSurfaceVariant)
        }

        progress?.let { pr ->
            if (pr.fraction == 0f) LinearProgressIndicator(Modifier.fillMaxWidth()) else LinearProgressIndicator(progress = { pr.fraction.coerceIn(0f, 1f) }, modifier = Modifier.fillMaxWidth())
            Text("${pr.stage.label}: ${pr.detail}", style = MaterialTheme.typography.labelMedium)
        }

        Column(verticalArrangement = Arrangement.spacedBy(8.dp)) {
            Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                Button(enabled = !busy, onClick = {
                    prefs.syncLinuxDesktopConfigs()
                    issues = installer.verifyInstallationIntegrity()
                    repairMsg = if (issues.isEmpty()) "Integrity verification passed (0 issues)." else "Detected ${issues.size} issue(s). Tap Repair from Signed Release to restore missing or corrupted files."
                }) { Text("Verify integrity") }
                if (busy && activeJob != null) {
                    OutlinedButton(onClick = {
                        activeJob?.cancel()
                        activeJob = null
                        busy = false
                        progress = null
                        repairMsg = "Repair interrupted. Retry to resume the verified download."
                    }) { Text("Cancel") }
                }
            }
            OutlinedButton(enabled = !busy, onClick = {
                activeJob = scope.launch {
                    busy = true
                    repairMsg = "Stopping desktop and downloading verified release files…"
                    SessionManager.stopForMaintenance()
                    installer.repairFromGitHub { progress = it }
                        .onSuccess {
                            issues = installer.verifyInstallationIntegrity()
                            repairMsg = if (issues.isEmpty()) "Repair complete! All core components verified intact. Personal files in /root were preserved."
                            else "Repair finished but ${issues.size} issue(s) remain."
                        }
                        .onFailure {
                            issues = installer.verifyInstallationIntegrity()
                            repairMsg = "Repair failed: ${it.message}"
                        }
                    progress = null
                    busy = false
                }
            }) { Text("Repair from Signed Release") }
            if (!RuntimePaths(context).isRuntimeInstalled()) {
                OutlinedButton(enabled = !busy, onClick = {
                    onPickLocalRuntime { uri ->
                        activeJob = scope.launch {
                            busy = true
                            SessionManager.stopForMaintenance()
                            installer.installFromLocalUri(uri) { progress = it }
                                .onSuccess {
                                    issues = installer.verifyInstallationIntegrity()
                                    repairMsg = "Local runtime archive installed."
                                }
                                .onFailure {
                                    issues = listOf(it.message.orEmpty())
                                    repairMsg = "Local install failed: ${it.message}"
                                }
                            progress = null
                            busy = false
                        }
                    }
                }) { Text("Install local runtime archive") }
            }
        }
        Text(
            "Repair re-downloads cryptographically verified release assets and never modifies personal files in /root.",
            style = MaterialTheme.typography.labelMedium,
            color = MaterialTheme.colorScheme.onSurfaceVariant
        )
    }
}

@Composable
private fun BackupSection(
    context: Context,
    onExportBackup: ((Uri) -> Unit) -> Unit,
    onRestoreBackup: ((Uri) -> Unit) -> Unit
) {
    val installer = remember { RuntimeInstaller(context) }
    val scope = rememberCoroutineScope()
    var msg by remember { mutableStateOf("Export or restore your Velqi home directory (/root) and settings as a .tar.gz archive.") }

    SettingsCard("Personal data backup & restore") {
        Text(msg, style = MaterialTheme.typography.bodyMedium, color = MaterialTheme.colorScheme.onSurfaceVariant)
        Row(horizontalArrangement = Arrangement.spacedBy(10.dp)) {
            Button(onClick = {
                onExportBackup { uri ->
                    scope.launch {
                        msg = "Exporting user data..."
                        val res = runCatching {
                            context.contentResolver.openOutputStream(uri)?.use { out ->
                                installer.exportUserData(out).getOrThrow()
                            } ?: error("Could not open export destination")
                        }
                        msg = res.fold(
                            onSuccess = { "Exported $it files successfully." },
                            onFailure = { "Export failed: ${it.message}" }
                        )
                    }
                }
            }) { Text("Export User Data") }

            OutlinedButton(onClick = {
                onRestoreBackup { uri ->
                    scope.launch {
                        msg = "Restoring user data..."
                        val res = runCatching {
                            context.contentResolver.openInputStream(uri)?.use { inp ->
                                installer.restoreUserData(inp).getOrThrow()
                            } ?: error("Could not open backup archive")
                        }
                        msg = res.fold(
                            onSuccess = { "Restored $it files into Velqi home." },
                            onFailure = { "Restore failed: ${it.message}" }
                        )
                    }
                }
            }) { Text("Restore Backup") }
        }
    }
}

@Composable
private fun ResetSection(context: Context, prefs: VelqiPrefs, onLaunchSetup: () -> Unit) {
    var confirmOpen by remember { mutableStateOf(false) }
    var preserveHome by remember { mutableStateOf(true) }

    val scope = rememberCoroutineScope()
    var resetError by remember { mutableStateOf("") }
    SettingsCard("Reset Linux runtime") {
        if (resetError.isNotBlank()) Text(resetError,color=MaterialTheme.colorScheme.error)
        Text(
            "Removes the installed Debian ARM64 runtime and returns to the first-time setup wizard. You can choose whether to preserve your personal files in /root.",
            style = MaterialTheme.typography.bodyMedium,
            color = MaterialTheme.colorScheme.onSurfaceVariant
        )
        Row(verticalAlignment = Alignment.CenterVertically) {
            Checkbox(checked = preserveHome, onCheckedChange = { preserveHome = it })
            Text("Keep personal files & settings (/root)", style = MaterialTheme.typography.bodyMedium)
        }
        Button(
            onClick = { confirmOpen = true },
            colors = ButtonDefaults.buttonColors(containerColor = MaterialTheme.colorScheme.error)
        ) {
            Text("Reset Runtime", color = MaterialTheme.colorScheme.onError)
        }
    }

    if (confirmOpen) {
        AlertDialog(
            onDismissRequest = { confirmOpen = false },
            title = { Text("Reset Velqi Runtime?") },
            text = {
                Text(
                    if (preserveHome) "This deletes the Linux runtime and restarts setup. Your personal files in /root will be kept."
                    else "This permanently deletes BOTH the Linux runtime AND all personal files inside /root."
                )
            },
            confirmButton = {
                Button(
                    onClick = {
                        confirmOpen = false
                        scope.launch {
                            SessionManager.stopForMaintenance()
                            kotlinx.coroutines.withContext(kotlinx.coroutines.Dispatchers.IO) {
                                RuntimeInstaller(context, RuntimePaths(context), prefs).resetRuntime(preserveHome)
                            }.onSuccess { onLaunchSetup() }
                             .onFailure { resetError=it.message.orEmpty() }
                        }
                    },
                    colors = ButtonDefaults.buttonColors(containerColor = MaterialTheme.colorScheme.error)
                ) { Text("Confirm Reset", color = MaterialTheme.colorScheme.onError) }
            },
            dismissButton = {
                TextButton(onClick = { confirmOpen = false }) { Text("Cancel") }
            }
        )
    }
}

@Composable
private fun AboutSection(context: Context, snap: dev.velqios.desktop.data.VelqiSettingsSnapshot) {
    val hw = remember { DeviceProbe.probeHardware(context) }
    SettingsCard("VelqiOS Desktop") {
        InfoRow("Application", "VelqiOS Desktop ${BuildConfig.VERSION_NAME} (${BuildConfig.VERSION_CODE})")
        InfoRow("Package ID", BuildConfig.APPLICATION_ID)
        InfoRow("Runtime Version", snap.runtimeVersion.ifBlank { "Not installed" })
        InfoRow("Device", "${hw.manufacturer} ${hw.model} (${hw.socModel})")
        InfoRow("Android", "Android ${hw.androidRelease} (API ${hw.sdkInt}) · ${hw.primaryAbi}")
        InfoRow("Memory", "${DeviceProbe.formatBytes(hw.totalRamBytes)} total · ${hw.cpuCores} CPU cores")
        InfoRow("PRoot Engine", if (hw.prootBundled) "termux/proot v5.1.107.105 (16 KB aligned, bundled)" else "Not present")
    }
    SettingsCard("Open-source licenses") {
        Text(
            "VelqiOS Desktop shares its native C++17/Qt5 desktop components with Velqi OS 0.2.1. " +
                "Bundled runtime components include PRoot (GPL-2.0-or-later), talloc (LGPL-3.0-or-later), " +
                "Debian 12 ARM64, TigerVNC X11 server, Openbox, PulseAudio, and Firefox ESR.",
            style = MaterialTheme.typography.bodyMedium,
            color = MaterialTheme.colorScheme.onSurfaceVariant
        )
    }
}

@Composable
private fun SettingsCard(title: String, content: @Composable () -> Unit) {
    Surface(
        color = MaterialTheme.colorScheme.surfaceContainer,
        shape = RoundedCornerShape(14.dp),
        modifier = Modifier.fillMaxWidth()
    ) {
        Column(modifier = Modifier.padding(16.dp), verticalArrangement = Arrangement.spacedBy(10.dp)) {
            Text(title.uppercase(), style = MaterialTheme.typography.labelMedium, color = MaterialTheme.colorScheme.primary)
            content()
        }
    }
}

@Composable
private fun OptionPill(label: String, selected: Boolean, onClick: () -> Unit) {
    Surface(
        color = if (selected) MaterialTheme.colorScheme.primaryContainer else MaterialTheme.colorScheme.surfaceContainerHigh,
        shape = RoundedCornerShape(10.dp),
        onClick = onClick,
        modifier = Modifier.fillMaxWidth()
    ) {
        Text(
            text = label,
            style = MaterialTheme.typography.titleMedium,
            color = if (selected) MaterialTheme.colorScheme.onPrimaryContainer else MaterialTheme.colorScheme.onSurface,
            modifier = Modifier.padding(horizontal = 14.dp, vertical = 12.dp)
        )
    }
}

@Composable
private fun SettingSwitch(title: String, subtitle: String, checked: Boolean, onCheckedChange: (Boolean) -> Unit) {
    Row(
        modifier = Modifier.fillMaxWidth(),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(12.dp)
    ) {
        Column(modifier = Modifier.weight(1f)) {
            Text(title, style = MaterialTheme.typography.titleMedium)
            Text(subtitle, style = MaterialTheme.typography.bodyMedium, color = MaterialTheme.colorScheme.onSurfaceVariant)
        }
        Switch(checked = checked, onCheckedChange = onCheckedChange)
    }
}

@Composable
private fun InfoRow(label: String, value: String) {
    Row(modifier = Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.SpaceBetween) {
        Text(label, style = MaterialTheme.typography.bodyMedium, color = MaterialTheme.colorScheme.onSurfaceVariant)
        Spacer(modifier = Modifier.size(12.dp))
        Text(value, style = MaterialTheme.typography.bodyMedium, color = MaterialTheme.colorScheme.onSurface)
    }
}

@Composable
private fun PermActionRow(label: String, granted: Boolean, actionLabel: String, onAction: () -> Unit) {
    Row(
        modifier = Modifier.fillMaxWidth(),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.SpaceBetween
    ) {
        Text(label, style = MaterialTheme.typography.titleMedium)
        if (granted) {
            Text("Granted", style = MaterialTheme.typography.labelLarge, color = MaterialTheme.colorScheme.primary)
        } else {
            OutlinedButton(onClick = onAction) { Text(actionLabel) }
        }
    }
}
