package dev.velqios.desktop.ui.setup

import android.content.Context
import android.net.Uri
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.outlined.CheckCircle
import androidx.compose.material.icons.outlined.ErrorOutline
import androidx.compose.material.icons.outlined.WarningAmber
import androidx.compose.material3.Button
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.Icon
import androidx.compose.material3.LinearProgressIndicator
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.Scaffold
import androidx.compose.material3.Slider
import androidx.compose.material3.Surface
import androidx.compose.material3.Switch
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableFloatStateOf
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.unit.dp
import dev.velqios.desktop.R
import dev.velqios.desktop.data.DeviceHardwareInfo
import dev.velqios.desktop.data.DeviceProbe
import dev.velqios.desktop.data.InputModePref
import dev.velqios.desktop.data.OrientationPref
import dev.velqios.desktop.data.PermissionStatusSnapshot
import dev.velqios.desktop.data.VelqiPrefs
import dev.velqios.desktop.runtime.InstallProgress
import dev.velqios.desktop.runtime.InstallStage
import dev.velqios.desktop.runtime.RuntimeInstaller
import dev.velqios.desktop.runtime.RuntimePaths
import kotlinx.coroutines.Job
import kotlinx.coroutines.launch
import kotlin.math.roundToInt

private const val TOTAL_STEPS = 8

@Composable
fun SetupWizardRoot(
    context: Context,
    prefs: VelqiPrefs,
    permissions: PermissionStatusSnapshot,
    onRequestNotifications: () -> Unit,
    onPickStorageFolder: () -> Unit,
    onRequestBatteryExemption: () -> Unit,
    onRequestMicrophone: () -> Unit,
    onRequestBluetooth: () -> Unit,
    onPickLocalArchive: ((Uri) -> Unit) -> Unit,
    onLaunchDesktop: () -> Unit
) {
    val paths = remember { RuntimePaths(context) }
    val installer = remember { RuntimeInstaller(context, paths, prefs) }
    val hw = remember { DeviceProbe.probeHardware(context) }
    val scope = rememberCoroutineScope()

    val setup = installer.settings
    var step by remember { mutableIntStateOf(setup.getInt("setupStep",0).coerceIn(0,if(paths.isRuntimeInstalled()) 7 else 6)) }
    val scroll = rememberScrollState()
    androidx.compose.runtime.LaunchedEffect(step) {
        setup.edit().putInt("setupStep",step).apply()
        scroll.scrollTo(0)
    }
    var inputMode by remember { mutableStateOf(prefs.inputMode) }
    var autoMouse by remember { mutableStateOf(prefs.autoDetectExternalMouse) }
    var sensitivity by remember { mutableFloatStateOf(prefs.gestureSensitivity) }
    var showToolbar by remember { mutableStateOf(prefs.showKeyboardToolbar) }

    var orientation by remember { mutableStateOf(prefs.orientation) }
    var autoScale by remember { mutableStateOf(prefs.autoScale) }
    var manualScale by remember { mutableIntStateOf(prefs.manualScalePercent) }
    var immersive by remember { mutableStateOf(prefs.immersiveFullscreen) }
    var cutout by remember { mutableStateOf(prefs.respectDisplayCutout) }

    var installProgress by remember {
        mutableStateOf(
            if (paths.isRuntimeInstalled()) {
                InstallProgress(InstallStage.COMPLETE, "Velqi ARM64 runtime is already installed.", 1f)
            } else {
                InstallProgress(InstallStage.IDLE, "Ready to download or import the ARM64 runtime.")
            }
        )
    }
    var installJob by remember { mutableStateOf<Job?>(null) }

    val startOnlineInstall: () -> Unit = {
        installJob?.cancel()
        installJob = scope.launch {
            installer.installFromGitHub { prog -> installProgress = prog }.onFailure { if(installProgress.stage!=InstallStage.FAILED) installProgress=InstallProgress(InstallStage.FAILED,it.message.orEmpty()) }
        }
    }

    val startLocalInstall: () -> Unit = {
        onPickLocalArchive { uri ->
            installJob?.cancel()
            installJob = scope.launch {
                installer.installFromLocalUri(uri) { prog -> installProgress = prog }
            }
        }
    }

    Scaffold(
        containerColor = MaterialTheme.colorScheme.background,
        bottomBar = {
            Surface(
                color = MaterialTheme.colorScheme.surfaceContainerLow,
                tonalElevation = 1.dp
            ) {
                Row(
                    modifier = Modifier
                        .fillMaxWidth()
                        .padding(horizontal = 20.dp, vertical = 14.dp),
                    horizontalArrangement = Arrangement.SpaceBetween,
                    verticalAlignment = Alignment.CenterVertically
                ) {
                    if (step > 0 && step < TOTAL_STEPS - 1) {
                        OutlinedButton(
                            onClick = { step-- },
                            enabled = installJob?.isActive != true
                        ) {
                            Text("Back")
                        }
                    } else {
                        Spacer(modifier = Modifier.size(1.dp))
                    }

                    Text(
                        text = "Step ${step + 1} of $TOTAL_STEPS",
                        style = MaterialTheme.typography.labelMedium,
                        color = MaterialTheme.colorScheme.onSurfaceVariant
                    )

                    when (step) {
                        6 -> {
                            val ready = installProgress.stage == InstallStage.COMPLETE && paths.isRuntimeInstalled()
                            Button(
                                onClick = { step = 7 },
                                enabled = ready
                            ) {
                                Text("Continue")
                            }
                        }
                        7 -> {
                            Button(onClick = { setup.edit().remove("setupStep").apply(); onLaunchDesktop() }) {
                                Text("Launch Desktop")
                            }
                        }
                        else -> {
                            Button(
                                onClick = {
                                    // Persist step preferences as user advances
                                    if (step == 4) {
                                        prefs.inputMode = inputMode
                                        prefs.autoDetectExternalMouse = autoMouse
                                        prefs.gestureSensitivity = sensitivity
                                        prefs.showKeyboardToolbar = showToolbar
                                    } else if (step == 5) {
                                        prefs.orientation = orientation
                                        prefs.autoScale = autoScale
                                        prefs.manualScalePercent = manualScale
                                        prefs.immersiveFullscreen = immersive
                                        prefs.respectDisplayCutout = cutout
                                    }
                                    step++
                                },
                                enabled = !(step == 1 && !hw.isArm64)
                            ) {
                                Text(if (step == 0) "Get Started" else "Next")
                            }
                        }
                    }
                }
            }
        }
    ) { innerPadding ->
        Column(
            modifier = Modifier
                .fillMaxSize()
                .padding(innerPadding)
                .verticalScroll(scroll)
                .padding(horizontal = 20.dp, vertical = 20.dp),
            verticalArrangement = Arrangement.spacedBy(16.dp)
        ) {
            LinearProgressIndicator(
                progress = { (step + 1).toFloat() / TOTAL_STEPS.toFloat() },
                modifier = Modifier.fillMaxWidth()
            )

            when (step) {
                0 -> WelcomeStep()
                1 -> DeviceCompatibilityStep(hw)
                2 -> StorageAndRuntimeStep(hw)
                3 -> PermissionsStep(
                    permissions = permissions,
                    onRequestNotifications = onRequestNotifications,
                    onPickStorageFolder = onPickStorageFolder,
                    onRequestBatteryExemption = onRequestBatteryExemption,
                    onRequestMicrophone = onRequestMicrophone,
                    onRequestBluetooth = onRequestBluetooth
                )
                4 -> TouchAndMouseStep(
                    inputMode = inputMode,
                    onInputModeChange = { inputMode = it },
                    autoMouse = autoMouse,
                    onAutoMouseChange = { autoMouse = it },
                    sensitivity = sensitivity,
                    onSensitivityChange = { sensitivity = it },
                    showToolbar = showToolbar,
                    onShowToolbarChange = { showToolbar = it }
                )
                5 -> DisplayAndOrientationStep(
                    orientation = orientation,
                    onOrientationChange = { orientation = it },
                    autoScale = autoScale,
                    onAutoScaleChange = { autoScale = it },
                    manualScale = manualScale,
                    onManualScaleChange = { manualScale = it },
                    immersive = immersive,
                    onImmersiveChange = { immersive = it },
                    cutout = cutout,
                    onCutoutChange = { cutout = it }
                )
                6 -> RuntimeInstallStep(
                    progress = installProgress,
                    isRunning = installJob?.isActive == true,
                    onStartDownload = startOnlineInstall,
                    onCancelDownload = { installJob?.cancel(); installJob=null; installProgress=InstallProgress(InstallStage.IDLE,"Download paused. Retry to resume.") },
                    onImportLocal = startLocalInstall
                )
                7 -> CompletionStep(inputMode = inputMode, orientation = orientation)
            }
        }
    }
}

@Composable
private fun WelcomeStep() {
    Spacer(modifier = Modifier.height(8.dp))
    Icon(
        painter = painterResource(R.drawable.ic_velqi_logo),
        contentDescription = "VelqiOS Desktop",
        tint = MaterialTheme.colorScheme.primary,
        modifier = Modifier.size(56.dp)
    )
    Text("Welcome to VelqiOS Desktop", style = MaterialTheme.typography.headlineLarge)
    Text(
        "A standalone, rootless ARM64 Linux desktop environment designed for Android phones, tablets, and external displays.",
        style = MaterialTheme.typography.bodyLarge,
        color = MaterialTheme.colorScheme.onSurfaceVariant
    )
    SetupInfoCard("What makes it standalone") {
        BulletLine("Native ARM64 execution via bundled PRoot — no QEMU or CPU emulation")
        BulletLine("Embedded X11 display engine and PulseAudio bridge — no external Termux or Termux:X11 required")
        BulletLine("Full Velqi OS 0.2.2 desktop, Firefox ESR, Files, Terminal, Store, and Settings")
        BulletLine("Direct launch into your desktop every time you tap the VelqiOS Desktop icon")
    }
}

@Composable
private fun DeviceCompatibilityStep(hw: DeviceHardwareInfo) {
    Text("Device compatibility", style = MaterialTheme.typography.headlineMedium)
    Text(
        "VelqiOS Desktop inspects real device capabilities before downloading the ARM64 Linux runtime. Minimum targets are provisional until verified on more devices.",
        style = MaterialTheme.typography.bodyMedium,
        color = MaterialTheme.colorScheme.onSurfaceVariant
    )

    SetupInfoCard("Hardware detected") {
        CheckRow(
            title = "CPU Architecture",
            value = "${hw.primaryAbi} (${hw.cpuCores} cores)",
            ok = hw.isArm64,
            warning = !hw.isArm64,
            note = if (hw.isArm64) "Native ARM64 supported" else "ARM64 (arm64-v8a) is required"
        )
        HorizontalDivider(color = MaterialTheme.colorScheme.outlineVariant)
        CheckRow(
            title = "Device & Android",
            value = "${hw.manufacturer} ${hw.model} · Android ${hw.androidRelease} (API ${hw.sdkInt})",
            ok = hw.sdkInt >= 29
        )
        HorizontalDivider(color = MaterialTheme.colorScheme.outlineVariant)
        CheckRow(
            title = "Memory (RAM)",
            value = "${DeviceProbe.formatBytes(hw.totalRamBytes)} total · ${DeviceProbe.formatBytes(hw.availableRamBytes)} available",
            ok = hw.meetsRecommendedRam,
            warning = hw.meetsProvisionalRam && !hw.meetsRecommendedRam,
            note = when {
                hw.meetsRecommendedRam -> "Meets 4 GB+ recommended target"
                hw.meetsProvisionalRam -> "Meets 2 GB provisional minimum (Ultra Lite profile recommended)"
                else -> "Below 2 GB provisional minimum — heavy apps may close under memory pressure"
            }
        )
        HorizontalDivider(color = MaterialTheme.colorScheme.outlineVariant)
        CheckRow(
            title = "Free Storage",
            value = DeviceProbe.formatBytes(hw.freeStorageBytes),
            ok = hw.meetsProvisionalStorage,
            warning = !hw.meetsProvisionalStorage,
            note = if (hw.meetsProvisionalStorage) "Meets 2 GB+ recommended free storage" else "At least 2 GB free storage is recommended"
        )
        HorizontalDivider(color = MaterialTheme.colorScheme.outlineVariant)
        CheckRow(
            title = "Bundled PRoot Engine",
            value = if (hw.prootBundled && hw.prootLoaderBundled) "libproot.so + loader verified" else "Missing in nativeLibraryDir",
            ok = hw.prootBundled && hw.prootLoaderBundled
        )
    }
}

@Composable
private fun StorageAndRuntimeStep(hw: DeviceHardwareInfo) {
    Text("Storage & runtime", style = MaterialTheme.typography.headlineMedium)
    Text(
        "VelqiOS Desktop downloads its ARM64 Linux userspace runtime once from GitHub Releases. After installation, the desktop runs completely offline.",
        style = MaterialTheme.typography.bodyMedium,
        color = MaterialTheme.colorScheme.onSurfaceVariant
    )
    SetupInfoCard("Runtime package breakdown") {
        BulletLine("Distribution source: GitHub Releases (no dedicated server or account)")
        BulletLine("Includes: Debian 12 ARM64 base, Xtigervnc X11 server, Openbox, Qt5, PulseAudio, Firefox ESR, and VelqiOS Desktop 0.2.2")
        BulletLine("Integrity: Mandatory SHA-256 checksum verification before extraction")
        BulletLine("Free space available now: ${DeviceProbe.formatBytes(hw.freeStorageBytes)} (2 GB+ recommended)")
        BulletLine("Offline recovery: You can also import a pre-downloaded .tar.gz runtime file on the install screen")
    }
}

@Composable
private fun PermissionsStep(
    permissions: PermissionStatusSnapshot,
    onRequestNotifications: () -> Unit,
    onPickStorageFolder: () -> Unit,
    onRequestBatteryExemption: () -> Unit,
    onRequestMicrophone: () -> Unit,
    onRequestBluetooth: () -> Unit
) {
    Text("Permissions & Android settings", style = MaterialTheme.typography.headlineMedium)
    Text(
        "VelqiOS Desktop requests permissions only when needed. Root access and accessibility services are never required. Optional permissions can be skipped.",
        style = MaterialTheme.typography.bodyMedium,
        color = MaterialTheme.colorScheme.onSurfaceVariant
    )

    PermissionCard(
        title = "Notifications (Recommended)",
        explanation = "Displays the persistent session notification with Resume and Stop controls while VelqiOS Desktop runs.",
        granted = permissions.notificationsGranted,
        actionLabel = "Allow",
        onAction = onRequestNotifications
    )
    PermissionCard(
        title = "Battery Optimization Exemption (Recommended)",
        explanation = "Prevents Android from terminating the background Linux runtime when switching apps or locking the screen.",
        granted = permissions.batteryOptimizationExempt,
        actionLabel = "Configure",
        onAction = onRequestBatteryExemption
    )
    PermissionCard(
        title = "Shared Storage Folder (Optional)",
        explanation = "Choose a specific Android folder (such as Downloads or Documents) to share safely using Android Storage Access Framework.",
        granted = permissions.storageFolderLinked,
        actionLabel = "Choose Folder",
        onAction = onPickStorageFolder
    )
    PermissionCard(
        title = "Microphone (Optional)",
        explanation = "Only needed if you plan to use voice recording or calls inside a Linux application.",
        granted = permissions.microphoneGranted,
        actionLabel = "Allow",
        onAction = onRequestMicrophone
    )
    PermissionCard(
        title = "Bluetooth Peripherals (Optional)",
        explanation = "Only needed for direct Bluetooth peripheral status integration. Standard Bluetooth keyboards, mice, and audio work through Android automatically.",
        granted = permissions.bluetoothConnectGranted,
        actionLabel = "Allow",
        onAction = onRequestBluetooth
    )
}

@Composable
private fun TouchAndMouseStep(
    inputMode: InputModePref,
    onInputModeChange: (InputModePref) -> Unit,
    autoMouse: Boolean,
    onAutoMouseChange: (Boolean) -> Unit,
    sensitivity: Float,
    onSensitivityChange: (Float) -> Unit,
    showToolbar: Boolean,
    onShowToolbarChange: (Boolean) -> Unit
) {
    Text("Touch & mouse preferences", style = MaterialTheme.typography.headlineMedium)
    Text(
        "You can switch live between Direct Touch, Virtual Trackpad, and Desktop Mouse at any time without restarting your session.",
        style = MaterialTheme.typography.bodyMedium,
        color = MaterialTheme.colorScheme.onSurfaceVariant
    )

    SetupInfoCard("Default pointer mode") {
        InputModePref.entries.forEach { mode ->
            SelectableOptionRow(
                title = mode.label,
                subtitle = when (mode) {
                    InputModePref.DIRECT_TOUCH -> "Tap directly on items, long-press for right-click, two-finger scroll"
                    InputModePref.VIRTUAL_TRACKPAD -> "Use the screen like a laptop trackpad with visible desktop cursor"
                    InputModePref.MOUSE -> "Compact desktop layout tuned for external Bluetooth/USB mice"
                },
                selected = inputMode == mode,
                onClick = { onInputModeChange(mode) }
            )
        }
    }

    SetupInfoCard("Controls & sensitivity") {
        ToggleRow("Auto-detect external mouse", "Switch to Desktop Mouse mode when a physical mouse moves", autoMouse, onAutoMouseChange)
        HorizontalDivider(color = MaterialTheme.colorScheme.outlineVariant)
        ToggleRow("Collapsible keyboard toolbar", "Show a compact Esc/Tab/Ctrl/Alt/Super & keyboard toggle bar", showToolbar, onShowToolbarChange)
        HorizontalDivider(color = MaterialTheme.colorScheme.outlineVariant)
        Column(verticalArrangement = Arrangement.spacedBy(4.dp)) {
            Text(
                "Trackpad & scroll sensitivity: ${(sensitivity * 100).roundToInt()}%",
                style = MaterialTheme.typography.titleMedium
            )
            Slider(
                value = sensitivity,
                onValueChange = onSensitivityChange,
                valueRange = 0.5f..2.2f
            )
        }
    }
}

@Composable
private fun DisplayAndOrientationStep(
    orientation: OrientationPref,
    onOrientationChange: (OrientationPref) -> Unit,
    autoScale: Boolean,
    onAutoScaleChange: (Boolean) -> Unit,
    manualScale: Int,
    onManualScaleChange: (Int) -> Unit,
    immersive: Boolean,
    onImmersiveChange: (Boolean) -> Unit,
    cutout: Boolean,
    onCutoutChange: (Boolean) -> Unit
) {
    Text("Display & orientation", style = MaterialTheme.typography.headlineMedium)
    Text(
        "VelqiOS Desktop supports both portrait and landscape orientations dynamically. Rotating your device resizes the desktop live without closing open apps.",
        style = MaterialTheme.typography.bodyMedium,
        color = MaterialTheme.colorScheme.onSurfaceVariant
    )

    SetupInfoCard("Orientation") {
        OrientationPref.entries.forEach { pref ->
            SelectableOptionRow(
                title = pref.label,
                subtitle = when (pref) {
                    OrientationPref.AUTO -> "Rotate freely between portrait and landscape"
                    OrientationPref.PORTRAIT -> "Keep desktop locked in vertical portrait mode"
                    OrientationPref.LANDSCAPE -> "Keep desktop locked in wide landscape mode"
                },
                selected = orientation == pref,
                onClick = { onOrientationChange(pref) }
            )
        }
    }

    SetupInfoCard("Scaling & fullscreen") {
        ToggleRow("Automatic display scaling", "Pick a readable desktop resolution for your screen DPI", autoScale, onAutoScaleChange)
        if (!autoScale) {
            Column(verticalArrangement = Arrangement.spacedBy(4.dp)) {
                Text("Manual scale: $manualScale%", style = MaterialTheme.typography.titleMedium)
                Slider(
                    value = manualScale.toFloat(),
                    onValueChange = { onManualScaleChange((it / 5f).roundToInt() * 5) },
                    valueRange = 75f..200f
                )
            }
        }
        HorizontalDivider(color = MaterialTheme.colorScheme.outlineVariant)
        ToggleRow("Immersive fullscreen", "Hide Android status and navigation bars while using the desktop", immersive, onImmersiveChange)
        HorizontalDivider(color = MaterialTheme.colorScheme.outlineVariant)
        ToggleRow("Respect display cutout", "Avoid drawing desktop edges underneath camera notches", cutout, onCutoutChange)
    }
}

@Composable
private fun RuntimeInstallStep(
    progress: InstallProgress,
    isRunning: Boolean,
    onStartDownload: () -> Unit,
    onCancelDownload: () -> Unit,
    onImportLocal: () -> Unit
) {
    Text("Download & install runtime", style = MaterialTheme.typography.headlineMedium)
    Text(
        "Downloads are resumable, verified with SHA-256, and can be retried from the failed stage without starting over.",
        style = MaterialTheme.typography.bodyMedium,
        color = MaterialTheme.colorScheme.onSurfaceVariant
    )

    SetupInfoCard("Installation status") {
        Text(progress.stage.label, style = MaterialTheme.typography.titleLarge)
        Text(progress.detail, style = MaterialTheme.typography.bodyMedium, color = MaterialTheme.colorScheme.onSurfaceVariant)

        if (isRunning || progress.stage == InstallStage.COMPLETE) {
            if (progress.fraction==0f) LinearProgressIndicator(modifier=Modifier.fillMaxWidth())
            else LinearProgressIndicator(
                progress = { progress.fraction.coerceIn(0f, 1f) },
                modifier = Modifier.fillMaxWidth()
            )
        }

        if (progress.stage == InstallStage.DOWNLOADING && progress.downloadedBytes > 0L) {
            val totalStr = if (progress.totalBytes > 0L) DeviceProbe.formatBytes(progress.totalBytes) else "Unknown size"
            val speedStr = if (progress.bytesPerSec > 0L) "${DeviceProbe.formatBytes(progress.bytesPerSec)}/s" else "..."
            Text(
                "${DeviceProbe.formatBytes(progress.downloadedBytes)} / $totalStr · $speedStr",
                style = MaterialTheme.typography.labelLarge,
                color = MaterialTheme.colorScheme.primary
            )
        } else if (progress.stage == InstallStage.EXTRACTING && progress.extractedFiles > 0) {
            Text(
                "Extracted ${progress.extractedFiles} files",
                style = MaterialTheme.typography.labelLarge,
                color = MaterialTheme.colorScheme.primary
            )
        }

        if (!progress.errorMessage.isNullOrBlank()) {
            Text(
                text = progress.errorMessage,
                style = MaterialTheme.typography.bodyMedium,
                color = MaterialTheme.colorScheme.error
            )
        }

        Spacer(modifier = Modifier.height(6.dp))
        Row(horizontalArrangement = Arrangement.spacedBy(10.dp)) {
            if (isRunning) {
                OutlinedButton(onClick = onCancelDownload) { Text("Pause / Cancel") }
            } else if (progress.stage != InstallStage.COMPLETE) {
                Button(onClick = onStartDownload) {
                    Text(if (progress.stage == InstallStage.FAILED) "Retry Failed Stage" else "Download Runtime")
                }
                OutlinedButton(onClick = onImportLocal) {
                    Text("Import Local .tar.gz")
                }
            }
        }
    }

    SetupInfoCard("Installation stages") {
        val stages = listOf(
            InstallStage.FETCHING_MANIFEST,
            InstallStage.DOWNLOADING,
            InstallStage.VERIFYING,
            InstallStage.EXTRACTING,
            InstallStage.CONFIGURING
        )
        stages.forEach { st ->
            val done = progress.stage.stepIndex > st.stepIndex || progress.stage == InstallStage.COMPLETE
            val active = progress.stage == st
            val failed = progress.stage == InstallStage.FAILED && progress.failedStage == st
            Row(
                verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.spacedBy(10.dp)
            ) {
                Icon(
                    imageVector = when {
                        failed -> Icons.Outlined.ErrorOutline
                        done -> Icons.Outlined.CheckCircle
                        else -> Icons.Outlined.WarningAmber
                    },
                    contentDescription = null,
                    tint = when {
                        failed -> MaterialTheme.colorScheme.error
                        done -> MaterialTheme.colorScheme.primary
                        active -> MaterialTheme.colorScheme.onSurface
                        else -> MaterialTheme.colorScheme.onSurfaceVariant.copy(alpha = 0.45f)
                    },
                    modifier = Modifier.size(18.dp)
                )
                Text(
                    text = st.label,
                    style = MaterialTheme.typography.bodyMedium,
                    color = if (done || active) MaterialTheme.colorScheme.onSurface else MaterialTheme.colorScheme.onSurfaceVariant
                )
            }
        }
    }
}

@Composable
private fun CompletionStep(inputMode: InputModePref, orientation: OrientationPref) {
    Spacer(modifier = Modifier.height(8.dp))
    Icon(
        imageVector = Icons.Outlined.CheckCircle,
        contentDescription = null,
        tint = MaterialTheme.colorScheme.primary,
        modifier = Modifier.size(48.dp)
    )
    Text("VelqiOS Desktop is ready", style = MaterialTheme.typography.headlineLarge)
    Text(
        "From now on, tapping the VelqiOS Desktop launcher icon opens or resumes your desktop directly.",
        style = MaterialTheme.typography.bodyLarge,
        color = MaterialTheme.colorScheme.onSurfaceVariant
    )
    SetupInfoCard("Quick tips") {
        BulletLine("Default input mode: ${inputMode.label} · Orientation: ${orientation.label}")
        BulletLine("Long-press the VelqiOS Desktop icon on your Android home screen and choose \"App settings\" to adjust Android options anytime")
        BulletLine("You can also open Android App Settings directly from inside Linux Settings → Session & Android")
        BulletLine("Use the bottom-right keyboard pill on the desktop to toggle IME, sticky Ctrl/Alt/Super keys, or switch Touch/Trackpad/Mouse live")
    }
}

@Composable
private fun SetupInfoCard(title: String, content: @Composable () -> Unit) {
    Surface(
        color = MaterialTheme.colorScheme.surfaceContainer,
        shape = RoundedCornerShape(14.dp),
        modifier = Modifier.fillMaxWidth()
    ) {
        Column(
            modifier = Modifier.padding(16.dp),
            verticalArrangement = Arrangement.spacedBy(10.dp)
        ) {
            Text(
                text = title.uppercase(),
                style = MaterialTheme.typography.labelMedium,
                color = MaterialTheme.colorScheme.primary
            )
            content()
        }
    }
}

@Composable
private fun BulletLine(text: String) {
    Text("•  $text", style = MaterialTheme.typography.bodyMedium, color = MaterialTheme.colorScheme.onSurface)
}

@Composable
private fun CheckRow(
    title: String,
    value: String,
    ok: Boolean,
    warning: Boolean = false,
    note: String? = null
) {
    Row(
        modifier = Modifier.fillMaxWidth(),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(12.dp)
    ) {
        Icon(
            imageVector = when {
                ok -> Icons.Outlined.CheckCircle
                warning -> Icons.Outlined.WarningAmber
                else -> Icons.Outlined.ErrorOutline
            },
            contentDescription = null,
            tint = when {
                ok -> MaterialTheme.colorScheme.primary
                warning -> MaterialTheme.colorScheme.secondary
                else -> MaterialTheme.colorScheme.error
            },
            modifier = Modifier.size(20.dp)
        )
        Column(modifier = Modifier.weight(1f)) {
            Text(title, style = MaterialTheme.typography.titleMedium)
            Text(value, style = MaterialTheme.typography.bodyMedium, color = MaterialTheme.colorScheme.onSurfaceVariant)
            if (!note.isNullOrBlank()) {
                Text(note, style = MaterialTheme.typography.labelMedium, color = MaterialTheme.colorScheme.primary)
            }
        }
    }
}

@Composable
private fun PermissionCard(
    title: String,
    explanation: String,
    granted: Boolean,
    actionLabel: String,
    onAction: () -> Unit
) {
    Surface(
        color = MaterialTheme.colorScheme.surfaceContainer,
        shape = RoundedCornerShape(12.dp),
        modifier = Modifier.fillMaxWidth()
    ) {
        Row(
            modifier = Modifier.padding(14.dp),
            verticalAlignment = Alignment.CenterVertically,
            horizontalArrangement = Arrangement.spacedBy(12.dp)
        ) {
            Column(modifier = Modifier.weight(1f), verticalArrangement = Arrangement.spacedBy(3.dp)) {
                Text(title, style = MaterialTheme.typography.titleMedium)
                Text(explanation, style = MaterialTheme.typography.bodyMedium, color = MaterialTheme.colorScheme.onSurfaceVariant)
            }
            if (granted) {
                Text("Granted", style = MaterialTheme.typography.labelLarge, color = MaterialTheme.colorScheme.primary)
            } else {
                OutlinedButton(onClick = onAction) { Text(actionLabel) }
            }
        }
    }
}

@Composable
private fun SelectableOptionRow(
    title: String,
    subtitle: String,
    selected: Boolean,
    onClick: () -> Unit
) {
    Surface(
        color = if (selected) MaterialTheme.colorScheme.primaryContainer else MaterialTheme.colorScheme.surfaceContainerHigh,
        shape = RoundedCornerShape(10.dp),
        onClick = onClick,
        modifier = Modifier.fillMaxWidth()
    ) {
        Column(modifier = Modifier.padding(12.dp), verticalArrangement = Arrangement.spacedBy(2.dp)) {
            Text(
                title,
                style = MaterialTheme.typography.titleMedium,
                color = if (selected) MaterialTheme.colorScheme.onPrimaryContainer else MaterialTheme.colorScheme.onSurface
            )
            Text(
                subtitle,
                style = MaterialTheme.typography.bodyMedium,
                color = if (selected) MaterialTheme.colorScheme.onPrimaryContainer.copy(alpha = 0.85f) else MaterialTheme.colorScheme.onSurfaceVariant
            )
        }
    }
}

@Composable
private fun ToggleRow(title: String, subtitle: String, checked: Boolean, onCheckedChange: (Boolean) -> Unit) {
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
