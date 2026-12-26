package dev.velqios.desktop.ui.setup

import android.Manifest
import android.content.Intent
import android.net.Uri
import android.os.Build
import android.os.Bundle
import android.provider.Settings
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.activity.enableEdgeToEdge
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.runtime.mutableStateOf
import dev.velqios.desktop.data.DeviceProbe
import dev.velqios.desktop.data.PermissionStatusSnapshot
import dev.velqios.desktop.data.VelqiPrefs
import dev.velqios.desktop.ui.desktop.DesktopActivity
import dev.velqios.desktop.ui.theme.VelqiAndroidTheme

class SetupActivity : ComponentActivity() {
    private lateinit var prefs: VelqiPrefs
    private val permSnapshot = mutableStateOf(
        PermissionStatusSnapshot(false, false, false, false, false)
    )
    private var pendingLocalRuntimeCallback: ((Uri) -> Unit)? = null

    private val requestSinglePerm = registerForActivityResult(
        ActivityResultContracts.RequestPermission()
    ) { refreshPerms() }

    private val openStorageTree = registerForActivityResult(
        ActivityResultContracts.OpenDocumentTree()
    ) { uri ->
        if (uri != null) {
            runCatching {
                contentResolver.takePersistableUriPermission(
                    uri,
                    Intent.FLAG_GRANT_READ_URI_PERMISSION or Intent.FLAG_GRANT_WRITE_URI_PERMISSION
                )
            }
            prefs.storageTreeUri = uri.toString()
        }
        refreshPerms()
    }

    private val pickLocalRuntime = registerForActivityResult(
        ActivityResultContracts.OpenDocument()
    ) { uri ->
        if (uri != null) {
            pendingLocalRuntimeCallback?.invoke(uri)
        }
        pendingLocalRuntimeCallback = null
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        enableEdgeToEdge()
        super.onCreate(savedInstanceState)
        prefs = VelqiPrefs(this)
        refreshPerms()

        setContent {
            VelqiAndroidTheme {
                SetupWizardRoot(
                    context = this,
                    prefs = prefs,
                    permissions = permSnapshot.value,
                    onRequestNotifications = {
                        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) {
                            requestSinglePerm.launch(Manifest.permission.POST_NOTIFICATIONS)
                        }
                    },
                    onPickStorageFolder = { openStorageTree.launch(null) },
                    onRequestBatteryExemption = {
                        val intent = Intent(
                            Settings.ACTION_REQUEST_IGNORE_BATTERY_OPTIMIZATIONS,
                            Uri.parse("package:$packageName")
                        )
                        runCatching { startActivity(intent) }.onFailure {
                            startActivity(Intent(Settings.ACTION_IGNORE_BATTERY_OPTIMIZATION_SETTINGS))
                        }
                    },
                    onRequestMicrophone = { requestSinglePerm.launch(Manifest.permission.RECORD_AUDIO) },
                    onRequestBluetooth = {
                        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.S) {
                            requestSinglePerm.launch(Manifest.permission.BLUETOOTH_CONNECT)
                        }
                    },
                    onPickLocalArchive = { onPicked ->
                        pendingLocalRuntimeCallback = onPicked
                        pickLocalRuntime.launch(arrayOf("application/gzip", "application/x-gzip", "application/octet-stream", "*/*"))
                    },
                    onLaunchDesktop = {
                        prefs.setupCompleted = true
                        prefs.syncLinuxDesktopConfigs()
                        startActivity(
                            Intent(this, DesktopActivity::class.java).apply {
                                flags = Intent.FLAG_ACTIVITY_NEW_TASK or Intent.FLAG_ACTIVITY_CLEAR_TASK
                            }
                        )
                        finish()
                    }
                )
            }
        }
    }

    override fun onResume() {
        super.onResume()
        if (::prefs.isInitialized) refreshPerms()
    }

    private fun refreshPerms() {
        permSnapshot.value = DeviceProbe.probePermissions(this, prefs)
    }
}
