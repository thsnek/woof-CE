package dev.velqios.desktop.ui.desktop

import android.content.Context
import android.content.Intent
import android.content.pm.ActivityInfo
import android.content.res.Configuration
import android.os.Build
import android.os.Bundle
import android.text.InputType
import android.view.KeyEvent
import android.view.MotionEvent
import android.view.SurfaceHolder
import android.view.SurfaceView
import android.view.WindowManager
import android.view.inputmethod.BaseInputConnection
import android.view.inputmethod.EditorInfo
import android.view.inputmethod.InputConnection
import android.view.inputmethod.InputMethodManager
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.activity.enableEdgeToEdge
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.lifecycle.lifecycleScope
import kotlinx.coroutines.launch
import androidx.compose.foundation.layout.systemBars
import androidx.compose.foundation.layout.union
import androidx.compose.foundation.layout.WindowInsets
import androidx.compose.foundation.layout.displayCutout
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.ime
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.safeDrawing
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.windowInsetsPadding
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.Button
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.Icon
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.unit.dp
import androidx.compose.ui.viewinterop.AndroidView
import androidx.core.view.WindowCompat
import androidx.core.view.WindowInsetsCompat
import androidx.core.view.WindowInsetsControllerCompat
import dev.velqios.desktop.R
import dev.velqios.desktop.data.InputModePref
import dev.velqios.desktop.data.OrientationPref
import dev.velqios.desktop.data.VelqiPrefs
import dev.velqios.desktop.input.DesktopInputHandler
import dev.velqios.desktop.input.KeysymMapper
import dev.velqios.desktop.runtime.DisplayBridge
import dev.velqios.desktop.runtime.HostUiEvent
import dev.velqios.desktop.runtime.RuntimePaths
import dev.velqios.desktop.runtime.SessionManager
import dev.velqios.desktop.runtime.SessionPhase
import dev.velqios.desktop.ui.settings.AppSettingsActivity
import dev.velqios.desktop.ui.setup.SetupActivity
import dev.velqios.desktop.ui.theme.VelqiAndroidTheme

/**
 * Main LAUNCHER Activity.
 * - First run: routes directly to SetupActivity.
 * - After setup: launches or resumes VelqiOS Desktop immediately with zero dashboard friction.
 * - Handles rotation via dynamic X11 RandR resize without restarting the session or closing apps.
 */
class DesktopActivity : ComponentActivity() {
    private lateinit var prefs: VelqiPrefs
    private lateinit var paths: RuntimePaths
    private lateinit var displayBridge: DisplayBridge
    private lateinit var inputHandler: DesktopInputHandler
    private var surfaceView: VelqiDesktopSurfaceView? = null

    private val inputModeState = mutableStateOf(InputModePref.DIRECT_TOUCH)
    private val toolbarVisibleState = mutableStateOf(true)
    private val toolbarExpandedState = mutableStateOf(false)
    private val respectCutoutState = mutableStateOf(true)
    private val ctrlStickyState = mutableStateOf(false)
    private val altStickyState = mutableStateOf(false)
    private val superStickyState = mutableStateOf(false)

    override fun onCreate(savedInstanceState: Bundle?) {
        enableEdgeToEdge()
        super.onCreate(savedInstanceState)

        prefs = VelqiPrefs(this)
        paths = RuntimePaths(this)

        if (!prefs.setupCompleted || !paths.isRuntimeInstalled()) {
            startActivity(Intent(this, SetupActivity::class.java))
            finish()
            return
        }

        displayBridge = SessionManager.getDisplayBridge()
        refreshPreferences()
        applyOrientationAndSystemBars()

        inputHandler = DesktopInputHandler(
            displayBridge = displayBridge,
            getInputMode = { inputModeState.value },
            getSensitivity = { prefs.gestureSensitivity },
            getLongPressMs = { prefs.longPressMs },
            onExternalMouseDetected = {
                if (prefs.autoDetectExternalMouse && inputModeState.value == InputModePref.DIRECT_TOUCH) {
                    runOnUiThread {
                        setInputModeLive(InputModePref.MOUSE)
                    }
                }
            }
        )

        setContent {
            VelqiAndroidTheme(darkTheme = true) {
                DesktopScreen()
            }
        }
    }

    override fun onResume() {
        super.onResume()
        if (!::prefs.isInitialized) return
        if (!prefs.setupCompleted || !paths.isRuntimeInstalled()) {
            startActivity(Intent(this, SetupActivity::class.java))
            finish()
            return
        }
        refreshPreferences()
        applyOrientationAndSystemBars()
        SessionManager.syncAndroidClipboardToDesktop()
        surfaceView?.requestFocus()
    }

    override fun onConfigurationChanged(newConfig: Configuration) {
        super.onConfigurationChanged(newConfig)
        applyOrientationAndSystemBars()
        // SurfaceView size change callback will automatically dispatch X11 SetDesktopSize without restart!
    }

    private fun refreshPreferences() {
        val snap = prefs.snapshot()
        inputModeState.value = snap.inputMode
        toolbarVisibleState.value = snap.showKeyboardToolbar
        respectCutoutState.value = snap.respectDisplayCutout
        if (::displayBridge.isInitialized) {
            displayBridge.setShowCursor(snap.inputMode != InputModePref.DIRECT_TOUCH)
        }
    }

    private fun setInputModeLive(mode: InputModePref) {
        inputModeState.value = mode
        prefs.inputMode = mode
        displayBridge.setShowCursor(mode != InputModePref.DIRECT_TOUCH)
    }

    private fun applyOrientationAndSystemBars() {
        val snap = prefs.snapshot()
        requestedOrientation = when (snap.orientation) {
            OrientationPref.PORTRAIT -> ActivityInfo.SCREEN_ORIENTATION_SENSOR_PORTRAIT
            OrientationPref.LANDSCAPE -> ActivityInfo.SCREEN_ORIENTATION_SENSOR_LANDSCAPE
            OrientationPref.AUTO -> ActivityInfo.SCREEN_ORIENTATION_FULL_USER
        }

        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.P) {
            window.attributes = window.attributes.apply {
                layoutInDisplayCutoutMode = if (snap.respectDisplayCutout) {
                    WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES
                } else {
                    WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_NEVER
                }
            }
        }

        WindowCompat.setDecorFitsSystemWindows(window, false)
        val controller = WindowInsetsControllerCompat(window, window.decorView)
        if (snap.immersiveFullscreen) {
            controller.hide(WindowInsetsCompat.Type.systemBars())
            controller.systemBarsBehavior =
                WindowInsetsControllerCompat.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE
        } else {
            controller.show(WindowInsetsCompat.Type.systemBars())
        }
    }

    private var lastTouchSurfaceY by mutableStateOf(0f)
    private var lastDesktopW: Int = 0
    private var lastDesktopH: Int = 0
    private var imeWasOpen: Boolean = false

    private fun showSoftKeyboard() {
        val view = surfaceView ?: return
        view.imeActive = true
        view.requestFocus()
        val imm = getSystemService(InputMethodManager::class.java) ?: return
        // onCheckIsTextEditor() flips with imeActive; without restartInput the
        // IME keeps the cached non-editor state and may not show at all.
        imm.restartInput(view)
        imm.showSoftInput(view, InputMethodManager.SHOW_IMPLICIT)
    }

    private fun hideSoftKeyboard() {
        val view = surfaceView ?: return
        view.imeActive = false
        val imm = getSystemService(InputMethodManager::class.java)
        imm?.hideSoftInputFromWindow(view.windowToken, 0)
        // Re-query editor state so later taps on non-text controls cannot
        // resurrect the keyboard from a stale input connection.
        imm?.restartInput(view)
        view.clearFocus()
        view.translationY = 0f
    }

    private fun toggleSoftKeyboard() {
        val view = surfaceView ?: return
        if (view.imeActive || imeWasOpen) {
            hideSoftKeyboard()
        } else {
            showSoftKeyboard()
        }
    }

    private fun sendKeyWithStickyModifiers(keysym: Int) {
        if (keysym == 0) return
        val c = ctrlStickyState.value
        val a = altStickyState.value
        val s = superStickyState.value
        if (c) displayBridge.sendKey(KeysymMapper.XK_CONTROL_L, true)
        if (a) displayBridge.sendKey(KeysymMapper.XK_ALT_L, true)
        if (s) displayBridge.sendKey(KeysymMapper.XK_SUPER_L, true)
        displayBridge.sendKey(keysym, true)
        displayBridge.sendKey(keysym, false)
        if (s) { displayBridge.sendKey(KeysymMapper.XK_SUPER_L, false); superStickyState.value = false }
        if (a) { displayBridge.sendKey(KeysymMapper.XK_ALT_L, false); altStickyState.value = false }
        if (c) { displayBridge.sendKey(KeysymMapper.XK_CONTROL_L, false); ctrlStickyState.value = false }
    }

    private var resizeTask: Runnable? = null
    private var maintaining=false

    private fun maintenance(action:String) {
        if (maintaining) return
        val apk=action=="apk"
        android.app.AlertDialog.Builder(this)
            .setTitle(when(action) {
                "apk" -> "Update Android app?"
                "rollback" -> "Restore previous desktop?"
                "repair" -> "Verify and repair desktop?"
                else -> "Update desktop?"
            })
            .setMessage(if(apk) "Android will ask you to confirm installation." else "Save your work. The desktop will stop before maintenance.")
            .setNegativeButton("Cancel",null)
            .setPositiveButton("Continue") { _,_ ->
                if(maintaining) return@setPositiveButton
                maintaining=true
                val dialog=android.app.AlertDialog.Builder(this)
                    .setMessage("Preparing…").setCancelable(false)
                    .setNegativeButton("Cancel",null).show()
                val cancel=dialog.getButton(android.app.AlertDialog.BUTTON_NEGATIVE)
                cancel.isEnabled=false
                val installer=dev.velqios.desktop.runtime.RuntimeInstaller(applicationContext)
                val report:(dev.velqios.desktop.runtime.InstallProgress)->Unit={ p ->
                    runOnUiThread {
                        cancel.isEnabled=p.stage.name=="DOWNLOADING"
                        dialog.setMessage(p.detail + if(p.totalBytes>0) "  ${p.downloadedBytes*100/p.totalBytes}%" else if(p.extractedFiles>0) "  ${p.extractedFiles} files" else "")
                    }
                }
                val job=lifecycleScope.launch {
                    try {
                        if(apk) {
                            val release=installer.fetchReleaseManifest().getOrThrow()
                            startActivity(installer.downloadApk(release,report).getOrThrow())
                        } else {
                            SessionManager.stopForMaintenance()
                            if(action=="rollback") kotlinx.coroutines.withContext(kotlinx.coroutines.Dispatchers.IO) {
                                installer.rollbackRuntime().getOrThrow()
                            } else installer.installFromGitHub(action=="repair",report).getOrThrow()
                            android.widget.Toast.makeText(applicationContext,"Desktop files verified. Start a new session.",android.widget.Toast.LENGTH_LONG).show()
                            finish()
                        }
                    } catch(e:Exception) {
                        if(!isFinishing && !isDestroyed) android.app.AlertDialog.Builder(this@DesktopActivity)
                            .setMessage(e.message ?: "Maintenance interrupted")
                            .setPositiveButton("Close",null).setOnDismissListener { if(!apk) finish() }.show()
                    } finally {
                        dialog.dismiss()
                        if(apk) maintaining=false
                    }
                }
                cancel.setOnClickListener { job.cancel() }
            }.show()
    }

    private fun scheduleViewport(w: Int, h: Int) {
        resizeTask?.let { window.decorView.removeCallbacks(it) }
        resizeTask = Runnable { handleViewportMeasured(w, h) }.also {
            window.decorView.postDelayed(it, 90)
        }
    }

    private fun handleViewportMeasured(w: Int, h: Int) {
        if(maintaining) return
        if (w <= 0 || h <= 0) return
        val density = resources.displayMetrics.density
        val (targetW, targetH) = prefs.computeDesktopDimensions(w, h, density)
        if (targetW == lastDesktopW && targetH == lastDesktopH && SessionManager.state.value.displayConnected) {
            return
        }
        lastDesktopW = targetW
        lastDesktopH = targetH
        SessionManager.startOrResume(targetW, targetH)
    }

    @Composable
    private fun DesktopScreen() {
        val sessionState by SessionManager.state.collectAsState()
        val logs by SessionManager.logText.collectAsState()
        var showLogs by remember { mutableStateOf(false) }

        val composeDensity = androidx.compose.ui.platform.LocalDensity.current
        val imeBottomPx = WindowInsets.ime.getBottom(composeDensity)
        val toolbarHeightPx = with(composeDensity) {
            (if (toolbarVisibleState.value && toolbarExpandedState.value) 44.dp else 0.dp).roundToPx()
        }

        // Smoothly pan canvas only while keyboard covers focused point; NEVER resize X11 desktop on IME open/close.
        LaunchedEffect(imeBottomPx, toolbarHeightPx, lastTouchSurfaceY) {
            val view = surfaceView
            if (imeBottomPx > 0) {
                imeWasOpen = true
                if (view != null) {
                    val panY = dev.velqios.desktop.data.computeImePanY(
                        surfaceHeight = view.height,
                        imeBottomPx = imeBottomPx,
                        toolbarHeightPx = toolbarHeightPx,
                        lastTouchSurfaceY = lastTouchSurfaceY
                    )
                    view.translationY = -panY
                }
            } else {
                if (imeWasOpen) {
                    imeWasOpen = false
                    view?.imeActive = false
                    view?.clearFocus()
                }
                view?.translationY = 0f
            }
        }

        LaunchedEffect(Unit) {
            SessionManager.events.collect { ev ->
                when (ev) {
                    HostUiEvent.ToggleKeyboard -> toggleSoftKeyboard()
                    is HostUiEvent.Maintenance -> maintenance(ev.action)
                    is HostUiEvent.Caret -> surfaceView?.let { lastTouchSurfaceY=ev.position*it.height }
                    HostUiEvent.SessionStopped -> if(!maintaining) finish()
                }
            }
        }

        val cutoutModifier = if (respectCutoutState.value && !prefs.immersiveFullscreen) {
            Modifier.windowInsetsPadding(WindowInsets.systemBars.union(WindowInsets.displayCutout))
        } else if (respectCutoutState.value) {
            Modifier.windowInsetsPadding(WindowInsets.displayCutout)
        } else {
            Modifier
        }

        Box(
            modifier = Modifier
                .fillMaxSize()
                .background(MaterialTheme.colorScheme.background)
                .then(cutoutModifier)
        ) {
            // Native SurfaceView stays at full non-IME viewport size (never shrunk by keyboard or toolbar)
            AndroidView(
                modifier = Modifier.fillMaxSize(),
                factory = { ctx ->
                    VelqiDesktopSurfaceView(
                        context = ctx,
                        inputHandler = inputHandler,
                        onTouchSurfaceY = { y -> lastTouchSurfaceY = y },
                        onSendKeysym = { ks, down -> displayBridge.sendKey(ks, down) },
                        onSendKeyTapWithSticky = { ks -> sendKeyWithStickyModifiers(ks) },
                        onSurfaceReady = { holder, w, h ->
                            displayBridge.setSurface(holder.surface)
                            scheduleViewport(w, h)
                        },
                        onSurfaceDestroyed = {
                            resizeTask?.let { window.decorView.removeCallbacks(it) }
                            displayBridge.setSurface(null)
                        }
                    ).also { surfaceView = it }
                }
            )

            // Collapsible keyboard & input accessory toolbar floats above IME without resizing SurfaceView
            if (toolbarVisibleState.value && sessionState.displayConnected) {
                KeyboardAccessoryBar(
                    expanded = toolbarExpandedState.value,
                    inputMode = inputModeState.value,
                    ctrlSticky = ctrlStickyState.value,
                    altSticky = altStickyState.value,
                    superSticky = superStickyState.value,
                    onToggleExpanded = { toolbarExpandedState.value = !toolbarExpandedState.value },
                    onToggleKeyboard = { toggleSoftKeyboard() },
                    onCycleInputMode = {
                        val next = when (inputModeState.value) {
                            InputModePref.DIRECT_TOUCH -> InputModePref.VIRTUAL_TRACKPAD
                            InputModePref.VIRTUAL_TRACKPAD -> InputModePref.MOUSE
                            InputModePref.MOUSE -> InputModePref.DIRECT_TOUCH
                        }
                        setInputModeLive(next)
                    },
                    onToggleCtrl = { ctrlStickyState.value = !ctrlStickyState.value },
                    onToggleAlt = { altStickyState.value = !altStickyState.value },
                    onToggleSuper = { superStickyState.value = !superStickyState.value },
                    onSendKeyTap = { ks -> sendKeyWithStickyModifiers(ks) },
                    onOpenAppSettings = {
                        startActivity(Intent(this@DesktopActivity, AppSettingsActivity::class.java))
                    },
                    modifier = Modifier
                        .align(Alignment.BottomEnd)
                        .windowInsetsPadding(WindowInsets.ime)
                )
            }

            // Clear startup / recovery / error overlay — never leave the user with an unexplained black screen
            if (!sessionState.displayConnected) {
                Box(
                    modifier = Modifier
                        .fillMaxSize()
                        .background(MaterialTheme.colorScheme.background.copy(alpha = 0.96f))
                        .padding(24.dp),
                    contentAlignment = Alignment.Center
                ) {
                    Surface(
                        color = MaterialTheme.colorScheme.surfaceContainer,
                        shape = RoundedCornerShape(16.dp),
                        modifier = Modifier.fillMaxWidth()
                    ) {
                        Column(
                            modifier = Modifier.padding(22.dp),
                            verticalArrangement = Arrangement.spacedBy(12.dp)
                        ) {
                            Row(
                                verticalAlignment = Alignment.CenterVertically,
                                horizontalArrangement = Arrangement.spacedBy(12.dp)
                            ) {
                                Icon(
                                    painter = painterResource(R.drawable.ic_velqi_logo),
                                    contentDescription = "VelqiOS Desktop",
                                    tint = MaterialTheme.colorScheme.primary,
                                    modifier = Modifier.size(32.dp)
                                )
                                Column {
                                    Text(
                                        text = when (sessionState.phase) {
                                            SessionPhase.ERROR -> "VelqiOS Desktop could not start"
                                            SessionPhase.RECOVERING -> "Recovering VelqiOS Desktop"
                                            else -> "Starting VelqiOS Desktop"
                                        },
                                        style = MaterialTheme.typography.titleLarge,
                                        color = MaterialTheme.colorScheme.onSurface
                                    )
                                    Text(
                                        text = sessionState.statusDetail,
                                        style = MaterialTheme.typography.bodyMedium,
                                        color = MaterialTheme.colorScheme.onSurfaceVariant
                                    )
                                }
                            }

                            if (sessionState.phase == SessionPhase.STARTING || sessionState.phase == SessionPhase.RECOVERING) {
                                Row(
                                    verticalAlignment = Alignment.CenterVertically,
                                    horizontalArrangement = Arrangement.spacedBy(12.dp)
                                ) {
                                    CircularProgressIndicator(modifier = Modifier.size(20.dp), strokeWidth = 2.dp)
                                    Text(
                                        text = "Initializing ARM64 PRoot runtime and embedded X11 display...",
                                        style = MaterialTheme.typography.bodyMedium,
                                        color = MaterialTheme.colorScheme.onSurfaceVariant
                                    )
                                }
                            }

                            if (!sessionState.errorDetail.isNullOrBlank()) {
                                Surface(
                                    color = MaterialTheme.colorScheme.surfaceContainerLowest,
                                    shape = RoundedCornerShape(10.dp),
                                    modifier = Modifier.fillMaxWidth()
                                ) {
                                    Text(
                                        text = sessionState.errorDetail.orEmpty(),
                                        style = MaterialTheme.typography.labelMedium.copy(fontFamily = FontFamily.Monospace),
                                        color = MaterialTheme.colorScheme.error,
                                        modifier = Modifier
                                            .padding(12.dp)
                                            .height(120.dp)
                                            .verticalScroll(rememberScrollState())
                                    )
                                }
                            }

                            if (showLogs && logs.isNotBlank()) {
                                Surface(
                                    color = MaterialTheme.colorScheme.surfaceContainerLowest,
                                    shape = RoundedCornerShape(10.dp),
                                    modifier = Modifier.fillMaxWidth()
                                ) {
                                    Text(
                                        text = logs,
                                        style = MaterialTheme.typography.labelMedium.copy(fontFamily = FontFamily.Monospace),
                                        color = MaterialTheme.colorScheme.onSurfaceVariant,
                                        modifier = Modifier
                                            .padding(12.dp)
                                            .height(140.dp)
                                            .verticalScroll(rememberScrollState())
                                    )
                                }
                            }

                            Spacer(modifier = Modifier.height(4.dp))
                            Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                                if (sessionState.phase == SessionPhase.ERROR || sessionState.phase == SessionPhase.STOPPED) {
                                    Button(onClick = {
                                        lastDesktopW = 0
                                        lastDesktopH = 0
                                        val v = surfaceView
                                        handleViewportMeasured(v?.width ?: 1280, v?.height ?: 800)
                                    }) {
                                        Text("Retry Launch")
                                    }
                                }
                                OutlinedButton(onClick = {
                                    startActivity(Intent(this@DesktopActivity, AppSettingsActivity::class.java))
                                }) {
                                    Text("App Settings")
                                }
                                OutlinedButton(onClick = { showLogs = !showLogs }) {
                                    Text(if (showLogs) "Hide Logs" else "Logs")
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}

private class VelqiDesktopSurfaceView(
    context: Context,
    private val inputHandler: DesktopInputHandler,
    private val onTouchSurfaceY: (Float) -> Unit,
    private val onSendKeysym: (Int, Boolean) -> Unit,
    private val onSendKeyTapWithSticky: (Int) -> Unit,
    private val onSurfaceReady: (SurfaceHolder, Int, Int) -> Unit,
    private val onSurfaceDestroyed: () -> Unit
) : SurfaceView(context), SurfaceHolder.Callback {

    @Volatile
    var imeActive: Boolean = false

    init {
        isFocusable = true
        isFocusableInTouchMode = true
        holder.addCallback(this)
    }

    override fun surfaceCreated(holder: SurfaceHolder) {
        onSurfaceReady(holder, this.width, this.height)
    }

    override fun surfaceChanged(holder: SurfaceHolder, format: Int, width: Int, height: Int) {
        onSurfaceReady(holder, this.width, this.height)
    }

    override fun surfaceDestroyed(holder: SurfaceHolder) {
        onSurfaceDestroyed()
    }

    override fun onTouchEvent(event: MotionEvent): Boolean {
        if (event.actionMasked == MotionEvent.ACTION_DOWN) {
            onTouchSurfaceY(event.y)
        }
        return inputHandler.handleTouchEvent(this, event) || super.onTouchEvent(event)
    }

    override fun onGenericMotionEvent(event: MotionEvent): Boolean {
        return inputHandler.handleGenericMotionEvent(this, event) || super.onGenericMotionEvent(event)
    }

    override fun onCheckIsTextEditor(): Boolean = imeActive

    override fun onCreateInputConnection(outAttrs: EditorInfo): InputConnection {
        outAttrs.inputType = InputType.TYPE_CLASS_TEXT or InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS
        outAttrs.imeOptions = EditorInfo.IME_FLAG_NO_FULLSCREEN or EditorInfo.IME_ACTION_NONE
        return object : BaseInputConnection(this, false) {
            override fun commitText(text: CharSequence?, newCursorPosition: Int): Boolean {
                val s = text?.toString().orEmpty()
                var i = 0
                while (i < s.length) {
                    val cp = s.codePointAt(i)
                    val ks = KeysymMapper.unicodeToKeysym(cp)
                    if (ks != 0) onSendKeyTapWithSticky(ks)
                    i += Character.charCount(cp)
                }
                return true
            }

            override fun deleteSurroundingText(beforeLength: Int, afterLength: Int): Boolean {
                repeat(beforeLength.coerceAtLeast(1)) {
                    onSendKeyTapWithSticky(KeysymMapper.XK_BACKSPACE)
                }
                return true
            }

            override fun sendKeyEvent(event: KeyEvent): Boolean {
                return dispatchKeyToX11(event)
            }
        }
    }

    override fun onKeyDown(keyCode: Int, event: KeyEvent): Boolean {
        return if (dispatchKeyToX11(event)) true else super.onKeyDown(keyCode, event)
    }

    override fun onKeyUp(keyCode: Int, event: KeyEvent): Boolean {
        return if (dispatchKeyToX11(event)) true else super.onKeyUp(keyCode, event)
    }

    private fun dispatchKeyToX11(event: KeyEvent): Boolean {
        if (event.keyCode == KeyEvent.KEYCODE_VOLUME_UP ||
            event.keyCode == KeyEvent.KEYCODE_VOLUME_DOWN ||
            event.keyCode == KeyEvent.KEYCODE_POWER
        ) {
            return false
        }
        val ks = KeysymMapper.mapKeyCode(event.keyCode, event.unicodeChar)
        if (ks == 0) return false
        when (event.action) {
            KeyEvent.ACTION_DOWN -> {
                onSendKeysym(ks, true)
                return true
            }
            KeyEvent.ACTION_UP -> {
                onSendKeysym(ks, false)
                return true
            }
        }
        return false
    }
}
