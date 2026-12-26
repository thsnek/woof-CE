package dev.velqios.desktop.runtime

import android.content.ClipData
import android.content.ClipboardManager
import android.content.Context
import android.content.Intent
import dev.velqios.desktop.data.DeviceProbe
import dev.velqios.desktop.data.VelqiPrefs
import dev.velqios.desktop.service.VelqiSessionService
import dev.velqios.desktop.ui.settings.AppSettingsActivity
import kotlinx.coroutines.flow.MutableSharedFlow
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.SharedFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asSharedFlow
import kotlinx.coroutines.flow.asStateFlow
import java.io.BufferedReader
import java.io.InputStreamReader
import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale
import java.util.concurrent.CopyOnWriteArrayList
import java.util.concurrent.atomic.AtomicBoolean

enum class SessionPhase {
    STOPPED,
    STARTING,
    RUNNING,
    RECOVERING,
    ERROR
}

data class SessionUiState(
    val phase: SessionPhase = SessionPhase.STOPPED,
    val statusDetail: String = "Desktop is stopped",
    val errorDetail: String? = null,
    val desktopWidth: Int = 0,
    val desktopHeight: Int = 0,
    val displayConnected: Boolean = false,
    val startedAtMs: Long = 0L,
    val crashRestarts: Int = 0,
    val seccompFallbackActive: Boolean = false
)

sealed interface HostUiEvent {
    data class Caret(val position:Float):HostUiEvent
    data class Maintenance(val action:String):HostUiEvent
    data object ToggleKeyboard : HostUiEvent
    data object SessionStopped : HostUiEvent
}

object SessionManager {
    private lateinit var appContext: Context
    private lateinit var paths: RuntimePaths
    private lateinit var prefs: VelqiPrefs

    private val _state = MutableStateFlow(SessionUiState())
    val state: StateFlow<SessionUiState> = _state.asStateFlow()

    private val _events = MutableSharedFlow<HostUiEvent>(extraBufferCapacity = 8)
    val events: SharedFlow<HostUiEvent> = _events.asSharedFlow()

    private val logs = CopyOnWriteArrayList<String>()
    private val _logText = MutableStateFlow("")
    val logText: StateFlow<String> = _logText.asStateFlow()

    private val running = AtomicBoolean(false)
    private val userRequestedStop = AtomicBoolean(false)
    @Volatile private var prootProcess: Process? = null
    @Volatile private var supervisorThread: Thread? = null
    private var resolver:AndroidResolver?=null
    private var audioBridge: AudioBridge? = null
    private var hostIpc: HostIpcServer? = null
    @Volatile private var displayBridge: DisplayBridge? = null
    @Volatile private var lastServerClip: String = ""
    @Volatile private var desiredW: Int = 1280
    @Volatile private var desiredH: Int = 800

    fun init(context: Context) {
        appContext = context.applicationContext
        paths = RuntimePaths(appContext)
        prefs = VelqiPrefs(appContext)
    }

    fun getDisplayBridge(): DisplayBridge {
        displayBridge?.let { return it }
        synchronized(this) {
            displayBridge?.let { return it }
            val bridge = DisplayBridge(object : DisplayBridgeListener {
                override fun onConnectionStateChanged(connected: Boolean, errorMessage: String) {
                    if (connected) {
                        appendLog("Embedded X11 display connected")
                        _state.value = _state.value.copy(
                            phase = SessionPhase.RUNNING,
                            displayConnected = true,
                            statusDetail = "Desktop active",
                            errorDetail = null
                        )
                    } else {
                        if (errorMessage.isNotBlank()) appendLog("Display: $errorMessage")
                        _state.value = _state.value.copy(displayConnected = false)
                    }
                }

                override fun onDesktopResized(width: Int, height: Int) {
                    appendLog("Desktop resized to ${width}x${height}")
                    _state.value = _state.value.copy(desktopWidth = width, desktopHeight = height)
                }

                override fun onServerClipboard(text: String) {
                    if (!prefs.clipboardSyncEnabled || text == lastServerClip) return
                    lastServerClip = text
                    runCatching {
                        val cm = appContext.getSystemService(ClipboardManager::class.java)
                        cm?.setPrimaryClip(ClipData.newPlainText("VelqiOS Desktop", text))
                    }
                }
            })
            displayBridge = bridge
            return bridge
        }
    }

    fun syncAndroidClipboardToDesktop() {
        if (!prefs.clipboardSyncEnabled) return
        val cm = appContext.getSystemService(ClipboardManager::class.java) ?: return
        val text = cm.primaryClip?.getItemAt(0)?.coerceToText(appContext)?.toString() ?: return
        if (text.isNotEmpty() && text != lastServerClip) {
            lastServerClip = text
            displayBridge?.sendClipboard(text)
        }
    }

    fun startOrResume(width: Int, height: Int) {
        desiredW = width.coerceIn(320, 4096) and 1.inv()
        desiredH = height.coerceIn(320, 4096) and 1.inv()
        if (running.get()) {
            // Already running: just resize dynamically and reconnect display if needed
            val bridge = getDisplayBridge()
            if (!_state.value.displayConnected && paths.x11SocketFile.exists()) {
                bridge.connect(paths.x11SocketFile.absolutePath, desiredW, desiredH)
            } else {
                bridge.requestResize(desiredW, desiredH)
            }
            return
        }

        // Start foreground service so Android 10-16 keeps PRoot + networking alive
        VelqiSessionService.start(appContext, desiredW, desiredH)
    }

    internal fun busy() = running.get() || supervisorThread?.isAlive==true
    internal val updating = AtomicBoolean(false)
    @Synchronized internal fun startSessionInternal(width: Int, height: Int) {
        if (updating.get()) return
        if (!running.compareAndSet(false, true)) {
            appendLog("Session already active; skipping duplicate X11 start")
            return
        }
        desiredW = width.coerceIn(320, 4096) and 1.inv()
        desiredH = height.coerceIn(320, 4096) and 1.inv()
        userRequestedStop.set(false)

        val issues = RuntimeInstaller(appContext, paths, prefs).verifyInstallationIntegrity()
        if (issues.isNotEmpty()) {
            running.set(false)
            val err = issues.joinToString("\n")
            appendLog("Startup blocked: $err")
            _state.value = SessionUiState(
                phase = SessionPhase.ERROR,
                statusDetail = "Runtime verification failed",
                errorDetail = err
            )
            return
        }

        _state.value = SessionUiState(
            phase = SessionPhase.STARTING,
            statusDetail = "Starting ARM64 Linux runtime & X11 display...",
            startedAtMs = System.currentTimeMillis()
        )
        appendLog("Launching VelqiOS Desktop (${desiredW}x${desiredH})...")

        resolver?.close()
        resolver=runCatching { AndroidResolver(appContext,paths).also { service ->
            try { service.start() } catch(e:Exception) { service.close(); throw e }
        } }.onFailure { appendLog("Android DNS unavailable: "+it.message) }.getOrNull()

        // Start Host IPC watcher
        hostIpc?.stop()
        hostIpc = HostIpcServer(paths.hostIpcDir) { cmd ->
            handleHostIpc(cmd)
        }.also { it.start() }

        // Start PulseAudio Android bridge if audio is enabled
        audioBridge?.stop()
        if (prefs.audioEnabled) {
            audioBridge = AudioBridge().also { it.start(paths.audioSocketFile.absolutePath) }
        }

        supervisorThread = Thread({
            superviseLoop()
        }, "VelqiSessionSupervisor").apply {
            isDaemon = true
            start()
        }
    }

    private fun superviseLoop() {
        var restarts = 0
        var disableSeccomp = false
        val maxAutoRestarts = 3

        while (running.get() && !userRequestedStop.get()) {
            try {
                // Prevent duplicate sockets before launch
                paths.x11SocketFile.delete()
                paths.audioSocketFile.delete()

                val pb = ProotRunner(appContext, paths, prefs)
                    .buildSessionProcessBuilder(desiredW, desiredH, disableSeccomp)
                val proc = pb.start()
                prootProcess = proc
                appendLog("PRoot process started (seccomp=${!disableSeccomp})")

                // Connect display bridge once X11 AF_UNIX socket appears
                val sockWait = Thread({
                    val deadline = System.currentTimeMillis() + 12_000L
                    while (running.get() && proc.isAlive && System.currentTimeMillis() < deadline) {
                        if (paths.x11SocketFile.exists()) {
                            val bridge = getDisplayBridge()
                            bridge.setShowCursor(prefs.inputMode != dev.velqios.desktop.data.InputModePref.DIRECT_TOUCH)
                            bridge.connect(paths.x11SocketFile.absolutePath, desiredW, desiredH)
                            return@Thread
                        }
                        try { Thread.sleep(100) } catch (_: InterruptedException) { return@Thread }
                    }
                }, "VelqiSocketWaiter")
                sockWait.start()

                // Stream stdout/stderr into diagnostic log ring buffer
                BufferedReader(InputStreamReader(proc.inputStream)).use { reader ->
                    while (true) {
                        val line = reader.readLine() ?: break
                        appendLog(line)
                    }
                }

                val exitCode = proc.waitFor()
                prootProcess = null
                displayBridge?.disconnect()
                appendLog("Velqi session exited with code $exitCode")

                if (userRequestedStop.get() || !running.get()) break

                // Automatic seccomp fallback on SIGSYS (159 / 140 / 31)
                if (!disableSeccomp && (exitCode == 159 || exitCode == 140 || exitCode == 139)) {
                    disableSeccomp = true
                    appendLog("Detected seccomp incompatibility (exit $exitCode); retrying with PROOT_NO_SECCOMP=1...")
                }

                restarts++
                if (!prefs.autoRestartOnCrash || restarts > maxAutoRestarts) {
                    _state.value = _state.value.copy(
                        phase = SessionPhase.ERROR,
                        displayConnected = false,
                        statusDetail = "Desktop session exited unexpectedly (code $exitCode)",
                        errorDetail = recentLogTail(14),
                        crashRestarts = restarts,
                        seccompFallbackActive = disableSeccomp
                    )
                    break
                }

                _state.value = _state.value.copy(
                    phase = SessionPhase.RECOVERING,
                    displayConnected = false,
                    statusDetail = "Recovering session (attempt $restarts/$maxAutoRestarts)...",
                    crashRestarts = restarts,
                    seccompFallbackActive = disableSeccomp
                )
                try { Thread.sleep(1200) } catch (_: InterruptedException) { break }
            } catch (t: Throwable) {
                appendLog("Supervisor error: ${t.message}")
                _state.value = _state.value.copy(
                    phase = SessionPhase.ERROR,
                    displayConnected = false,
                    statusDetail = "Failed to start desktop runtime",
                    errorDetail = t.message ?: t.javaClass.simpleName
                )
                break
            }
        }

        cleanupResources()
        if (_state.value.phase != SessionPhase.ERROR) {
            _state.value = SessionUiState(phase = SessionPhase.STOPPED, statusDetail = "Desktop stopped")
            _events.tryEmit(HostUiEvent.SessionStopped)
        }
        VelqiSessionService.stop(appContext)
    }

    fun stopSession() {
        userRequestedStop.set(true)
        running.set(false)
        appendLog("Stopping VelqiOS Desktop session...")
        runCatching { prootProcess?.destroy() }
        runCatching {
            val p = prootProcess
            if (p != null && p.isAlive) {
                Thread.sleep(300)
                p.destroyForcibly()
            }
        }
        prootProcess = null
        cleanupResources()
        _state.value = SessionUiState(phase = SessionPhase.STOPPED, statusDetail = "Desktop stopped")
        _events.tryEmit(HostUiEvent.SessionStopped)
        VelqiSessionService.stop(appContext)
    }

    suspend fun stopForMaintenance() = kotlinx.coroutines.withContext(kotlinx.coroutines.Dispatchers.IO) {
        stopSession()
        supervisorThread?.join(5000)
    }

    fun restartSession() {
        val w = _state.value.desktopWidth.takeIf { it > 0 } ?: desiredW
        val h = _state.value.desktopHeight.takeIf { it > 0 } ?: desiredH
        stopSession()
        startOrResume(w, h)
    }

    fun refreshBatteryTelemetry() {
        if (::appContext.isInitialized) {
            DeviceProbe.exportBatterySummaryForGuest(appContext, paths.batteryInfoFile)
        }
    }

    private fun cleanupResources() {
        running.set(false)
        displayBridge?.disconnect()
        audioBridge?.stop()
        audioBridge = null
        hostIpc?.stop()
        hostIpc = null
        resolver?.close()
        resolver=null
        paths.x11SocketFile.delete()
        paths.audioSocketFile.delete()
    }

    private fun handleHostIpc(cmd: HostIpcCommand) {
        appendLog("Host IPC: ${cmd.cmd} ${cmd.arg}".trim())
        when (cmd.cmd) {
            "open_app_settings" -> {
                val intent = Intent(appContext, AppSettingsActivity::class.java).apply {
                    addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
                    if (cmd.arg.isNotBlank()) putExtra(AppSettingsActivity.EXTRA_SECTION, cmd.arg)
                }
                appContext.startActivity(intent)
            }
            "caret" -> cmd.arg.toFloatOrNull()?.takeIf { it in 0f..1f }?.let { _events.tryEmit(HostUiEvent.Caret(it)) }
            "maintenance" -> if(cmd.arg in listOf("apk","repair","rollback","apply")) _events.tryEmit(HostUiEvent.Maintenance(cmd.arg))
            "toggle_keyboard" -> _events.tryEmit(HostUiEvent.ToggleKeyboard)
            "stop_session" -> stopSession()
        }
    }

    fun appendLog(line: String) {
        val ts = SimpleDateFormat("HH:mm:ss", Locale.US).format(Date())
        logs.add("[$ts] $line")
        while (logs.size > 160) logs.removeAt(0)
        _logText.value = logs.joinToString("\n")
    }

    private fun recentLogTail(lines: Int): String =
        logs.takeLast(lines).joinToString("\n").ifBlank { "No diagnostic output recorded." }
}
