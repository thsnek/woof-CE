package dev.velqios.desktop.runtime

import android.content.Context
import android.os.Environment
import dev.velqios.desktop.data.DeviceProbe
import dev.velqios.desktop.data.VelqiPrefs
import java.io.File

class ProotRunner(
    private val context: Context,
    private val paths: RuntimePaths = RuntimePaths(context),
    private val prefs: VelqiPrefs = VelqiPrefs(context)
) {
    fun buildSessionProcessBuilder(
        width: Int,
        height: Int,
        disableSeccomp: Boolean = false
    ): ProcessBuilder {
        paths.ensureBaseDirs()
        prefs.syncLinuxDesktopConfigs()
        DeviceProbe.exportDeviceInfoForGuest(context, paths.deviceInfoFile)
        DeviceProbe.exportBatterySummaryForGuest(context, paths.batteryInfoFile)

        check(paths.prootBinary.canExecute()) {
            "PRoot binary not executable at ${paths.prootBinary.absolutePath}"
        }
        check(paths.prootLoaderBinary.exists()) {
            "PRoot loader missing at ${paths.prootLoaderBinary.absolutePath}"
        }
        check(paths.isRuntimeInstalled()) {
            "Velqi Linux runtime is incomplete or not installed."
        }

        val snap = prefs.snapshot()
        val cmd = mutableListOf(
            paths.prootBinary.absolutePath,
            "--link2symlink",
            "-0",
            "--kill-on-exit",
            "-r", paths.rootfsDir.absolutePath,
            "-b", "/dev",
            "-b", "/proc",
            "-b", "/sys",
            "-b", "${paths.runDir.absolutePath}:/run/velqi",
            "-b", "${paths.userHomeDir.absolutePath}:/root",
            "-b", "${paths.sharedStorageBridgeDir.absolutePath}:/root/storage"
        )

        // Expose Android shared internal storage readably if accessible
        val extStorage = runCatching { Environment.getExternalStorageDirectory() }.getOrNull()
        if (extStorage != null && extStorage.exists() && extStorage.canRead()) {
            cmd += listOf("-b", "${extStorage.absolutePath}:/root/storage/shared")
        }

        cmd += listOf(
            "-w", "/root",
            "/usr/bin/env", "-i",
            "HOME=/root",
            "USER=root",
            "TERM=xterm-256color",
            "LANG=C.UTF-8",
            "PATH=/usr/local/bin:/usr/bin:/bin",
            "VELQI_ANDROID=1",
            "VELQI_STANDALONE_APK=1",
            "VELQI_RUNTIME=standalone-apk",
            "VELQI_APK_VERSION=${dev.velqios.desktop.BuildConfig.VERSION_NAME}",
            "VELQI_APK_VERSION_CODE=${dev.velqios.desktop.BuildConfig.VERSION_CODE}",
            "VELQI_HOST_IPC_DIR=/run/velqi/host-ipc",
            "VELQI_GEOMETRY=${width}x${height}",
            "VELQI_SCALE=1.0",
            "VELQI_RENDERER=${snap.renderer.key}",
            "/usr/bin/velqi-apk-session"
        )

        val pb = ProcessBuilder(cmd)
        pb.directory(paths.filesDir)
        pb.redirectErrorStream(true)
        val env = pb.environment()
        env["PROOT_LOADER"] = paths.prootLoaderBinary.absolutePath
        env["PROOT_TMP_DIR"] = paths.prootTmpDir.absolutePath
        if (disableSeccomp) {
            env["PROOT_NO_SECCOMP"] = "1"
        }
        return pb
    }
}
