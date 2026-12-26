package dev.velqios.desktop.data

import android.Manifest
import android.app.ActivityManager
import android.content.Context
import android.content.pm.PackageManager
import android.os.BatteryManager
import android.os.Build
import android.os.PowerManager
import android.os.StatFs
import androidx.core.content.ContextCompat
import dev.velqios.desktop.runtime.RuntimePaths
import java.io.File

data class DeviceHardwareInfo(
    val manufacturer: String,
    val model: String,
    val socModel: String,
    val androidRelease: String,
    val sdkInt: Int,
    val primaryAbi: String,
    val supportedAbis: List<String>,
    val isArm64: Boolean,
    val cpuCores: Int,
    val totalRamBytes: Long,
    val availableRamBytes: Long,
    val freeStorageBytes: Long,
    val totalStorageBytes: Long,
    val prootBundled: Boolean,
    val prootLoaderBundled: Boolean,
    val meetsProvisionalRam: Boolean,
    val meetsRecommendedRam: Boolean,
    val meetsProvisionalStorage: Boolean
)

data class PermissionStatusSnapshot(
    val notificationsGranted: Boolean,
    val storageFolderLinked: Boolean,
    val batteryOptimizationExempt: Boolean,
    val microphoneGranted: Boolean,
    val bluetoothConnectGranted: Boolean
)

object DeviceProbe {
    const val MIN_RAM_BYTES: Long = 2L * 1024L * 1024L * 1024L
    const val REC_RAM_BYTES: Long = 4L * 1024L * 1024L * 1024L
    const val MIN_STORAGE_BYTES: Long = 2L * 1024L * 1024L * 1024L

    fun probeHardware(context: Context): DeviceHardwareInfo {
        val abis = Build.SUPPORTED_ABIS?.toList().orEmpty()
        val isArm64 = abis.any { it.equals("arm64-v8a", ignoreCase = true) }

        val am = context.getSystemService(ActivityManager::class.java)
        val memInfo = ActivityManager.MemoryInfo()
        am?.getMemoryInfo(memInfo)

        val stat = StatFs(context.filesDir.absolutePath)
        val freeStorage = stat.availableBytes
        val totalStorage = stat.totalBytes

        val soc = if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.S) {
            listOfNotNull(Build.SOC_MANUFACTURER.takeIf { it.isNotBlank() }, Build.SOC_MODEL.takeIf { it.isNotBlank() })
                .joinToString(" ")
                .ifBlank { Build.HARDWARE }
        } else {
            Build.HARDWARE
        }

        val paths = RuntimePaths(context)
        return DeviceHardwareInfo(
            manufacturer = Build.MANUFACTURER.orEmpty(),
            model = Build.MODEL.orEmpty(),
            socModel = soc,
            androidRelease = Build.VERSION.RELEASE.orEmpty(),
            sdkInt = Build.VERSION.SDK_INT,
            primaryAbi = abis.firstOrNull() ?: "unknown",
            supportedAbis = abis,
            isArm64 = isArm64,
            cpuCores = Runtime.getRuntime().availableProcessors(),
            totalRamBytes = memInfo.totalMem,
            availableRamBytes = memInfo.availMem,
            freeStorageBytes = freeStorage,
            totalStorageBytes = totalStorage,
            prootBundled = paths.prootBinary.canExecute(),
            prootLoaderBundled = paths.prootLoaderBinary.exists(),
            meetsProvisionalRam = memInfo.totalMem >= (MIN_RAM_BYTES * 85 / 100), // account for kernel reserved RAM
            meetsRecommendedRam = memInfo.totalMem >= (REC_RAM_BYTES * 85 / 100),
            meetsProvisionalStorage = freeStorage >= MIN_STORAGE_BYTES
        )
    }

    fun probePermissions(context: Context, prefs: VelqiPrefs): PermissionStatusSnapshot {
        val notif = if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) {
            ContextCompat.checkSelfPermission(context, Manifest.permission.POST_NOTIFICATIONS) ==
                PackageManager.PERMISSION_GRANTED
        } else {
            true
        }
        val pm = context.getSystemService(PowerManager::class.java)
        val batteryExempt = pm?.isIgnoringBatteryOptimizations(context.packageName) == true
        val mic = ContextCompat.checkSelfPermission(context, Manifest.permission.RECORD_AUDIO) ==
            PackageManager.PERMISSION_GRANTED
        val bt = if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.S) {
            ContextCompat.checkSelfPermission(context, Manifest.permission.BLUETOOTH_CONNECT) ==
                PackageManager.PERMISSION_GRANTED
        } else {
            true
        }
        val storageLinked = !prefs.storageTreeUri.isNullOrBlank()
        return PermissionStatusSnapshot(
            notificationsGranted = notif,
            storageFolderLinked = storageLinked,
            batteryOptimizationExempt = batteryExempt,
            microphoneGranted = mic,
            bluetoothConnectGranted = bt
        )
    }

    fun exportDeviceInfoForGuest(context: Context, outFile: File) {
        val hw = probeHardware(context)
        outFile.parentFile?.mkdirs()
        outFile.writeText(
            buildString {
                appendLine("ro.build.version.release=${hw.androidRelease}")
                appendLine("ro.build.version.sdk=${hw.sdkInt}")
                appendLine("ro.product.manufacturer=${hw.manufacturer}")
                appendLine("ro.product.model=${hw.model}")
                appendLine("ro.soc.model=${hw.socModel}")
                appendLine("ro.product.cpu.abi=${hw.primaryAbi}")
            }
        )
    }

    fun exportBatterySummaryForGuest(context: Context, outFile: File) {
        runCatching {
            val bm = context.getSystemService(BatteryManager::class.java) ?: return
            val pct = bm.getIntProperty(BatteryManager.BATTERY_PROPERTY_CAPACITY)
            if (pct in 0..100) {
                val charging = bm.isCharging
                val txt = if (charging) "$pct% · Charging" else "$pct%"
                outFile.parentFile?.mkdirs()
                outFile.writeText(txt)
            }
        }
    }

    fun formatBytes(bytes: Long): String {
        if (bytes < 0) return "0 B"
        val kb = 1024.0
        val mb = kb * 1024.0
        val gb = mb * 1024.0
        return when {
            bytes >= gb -> String.format("%.2f GB", bytes / gb)
            bytes >= mb -> String.format("%.1f MB", bytes / mb)
            bytes >= kb -> String.format("%.0f KB", bytes / kb)
            else -> "$bytes B"
        }
    }
}
