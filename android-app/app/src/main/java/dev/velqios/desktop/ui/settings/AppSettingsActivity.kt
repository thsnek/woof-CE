package dev.velqios.desktop.ui.settings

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
import dev.velqios.desktop.ui.setup.SetupActivity
import dev.velqios.desktop.ui.theme.VelqiAndroidTheme

class AppSettingsActivity : ComponentActivity() {
    private lateinit var prefs: VelqiPrefs
    private val permSnapshot = mutableStateOf(
        PermissionStatusSnapshot(false, false, false, false, false)
    )
    private var pendingUriCallback: ((Uri) -> Unit)? = null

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

    private val createBackupDoc = registerForActivityResult(
        ActivityResultContracts.CreateDocument("application/gzip")
    ) { uri ->
        if (uri != null) pendingUriCallback?.invoke(uri)
        pendingUriCallback = null
    }

    private val openDoc = registerForActivityResult(
        ActivityResultContracts.OpenDocument()
    ) { uri ->
        if (uri != null) pendingUriCallback?.invoke(uri)
        pendingUriCallback = null
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        enableEdgeToEdge()
        super.onCreate(savedInstanceState)
        prefs = VelqiPrefs(this)
        refreshPerms()

        val initialSection = intent?.getStringExtra(EXTRA_SECTION)

        setContent {
            VelqiAndroidTheme {
                AppSettingsRoot(
                    context = this,
                    prefs = prefs,
                    initialSection = initialSection,
                    permissions = permSnapshot.value,
                    onBack = { finish() },
                    onOpenDesktop = {
                        startActivity(
                            Intent(this, DesktopActivity::class.java).apply {
                                flags = Intent.FLAG_ACTIVITY_SINGLE_TOP or Intent.FLAG_ACTIVITY_CLEAR_TOP
                            }
                        )
                        finish()
                    },
                    onLaunchSetup = {
                        startActivity(
                            Intent(this, SetupActivity::class.java).apply {
                                flags = Intent.FLAG_ACTIVITY_NEW_TASK or Intent.FLAG_ACTIVITY_CLEAR_TASK
                            }
                        )
                        finish()
                    },
                    onRequestNotifications = {
                        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) {
                            requestSinglePerm.launch(Manifest.permission.POST_NOTIFICATIONS)
                        }
                    },
                    onPickStorageFolder = { openStorageTree.launch(null) },
                    onRequestBatteryExemption = {
                        val i = Intent(
                            Settings.ACTION_REQUEST_IGNORE_BATTERY_OPTIMIZATIONS,
                            Uri.parse("package:$packageName")
                        )
                        runCatching { startActivity(i) }.onFailure {
                            startActivity(Intent(Settings.ACTION_IGNORE_BATTERY_OPTIMIZATION_SETTINGS))
                        }
                    },
                    onRequestMicrophone = { requestSinglePerm.launch(Manifest.permission.RECORD_AUDIO) },
                    onRequestBluetooth = {
                        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.S) {
                            requestSinglePerm.launch(Manifest.permission.BLUETOOTH_CONNECT)
                        }
                    },
                    onOpenAndroidAppInfo = {
                        startActivity(
                            Intent(
                                Settings.ACTION_APPLICATION_DETAILS_SETTINGS,
                                Uri.parse("package:$packageName")
                            )
                        )
                    },
                    onExportBackup = { cb ->
                        pendingUriCallback = cb
                        createBackupDoc.launch("velqi-userdata-backup.tar.gz")
                    },
                    onRestoreBackup = { cb ->
                        pendingUriCallback = cb
                        openDoc.launch(arrayOf("application/gzip", "application/x-gzip", "*/*"))
                    },
                    onPickLocalRuntime = { cb ->
                        pendingUriCallback = cb
                        openDoc.launch(arrayOf("application/gzip", "application/x-gzip", "application/octet-stream", "*/*"))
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

    companion object {
        const val EXTRA_SECTION = "section"
    }
}
