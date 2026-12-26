package dev.velqios.desktop.runtime

import android.content.Context
import java.io.File

class RuntimePaths(context: Context) {
    val filesDir: File = context.filesDir
    val cacheDir: File = context.cacheDir
    val nativeLibDir: File = File(context.applicationInfo.nativeLibraryDir)

    // Bundled 16KB-aligned ARM64 PRoot binaries extracted into read-only nativeLibraryDir
    val prootBinary: File = File(nativeLibDir, "libproot.so")
    val prootLoaderBinary: File = File(nativeLibDir, "libproot-loader.so")

    // Writable app-private Linux filesystem & persistent user home
    val rootfsDir: File = File(filesDir, "rootfs")
    val rootfsStagingDir: File = File(filesDir, "rootfs.staging")
    val rootfsBackupDir: File = File(filesDir, "rootfs.prev")
    val userHomeDir: File = File(filesDir, "home")
    val sharedStorageBridgeDir: File = File(filesDir, "android-storage")
    val runDir: File = File(filesDir, "run")
    val hostIpcDir: File = File(runDir, "host-ipc")
    val prootTmpDir: File = File(cacheDir, "proot-tmp")
    val downloadDir: File = File(cacheDir, "downloads")

    val x11SocketFile: File = File(runDir, "x11.sock")
    val audioSocketFile: File = File(runDir, "audio.sock")
    val sessionLockFile: File = File(runDir, "session.lock")
    val deviceInfoFile: File = File(runDir, "device-info.env")
    val batteryInfoFile: File = File(runDir, "battery.txt")
    val installStateFile: File = File(filesDir, "runtime-install-state.json")

    fun ensureBaseDirs() {
        listOf(
            userHomeDir,
            File(userHomeDir, ".config/velqi"),
            File(userHomeDir, "Desktop"),
            File(userHomeDir, "Documents"),
            File(userHomeDir, "Downloads"),
            sharedStorageBridgeDir,
            runDir,
            hostIpcDir,
            prootTmpDir,
            downloadDir
        ).forEach { it.mkdirs() }
    }

    fun isRuntimeInstalled(): Boolean {
        synchronized(SessionManager) {
            if (!SessionManager.updating.get() && !rootfsDir.exists() && rootfsBackupDir.isDirectory)
                check(rootfsBackupDir.renameTo(rootfsDir))
        }
        val shell = File(rootfsDir, "usr/bin/velqi-shell")
        val xvnc = File(rootfsDir, "usr/bin/Xtigervnc")
        val entry = File(rootfsDir, "usr/bin/velqi-apk-session")
        val sh = File(rootfsDir, "bin/sh")
        return rootfsDir.isDirectory && shell.exists() && xvnc.exists() && entry.exists() && sh.exists()
    }

    fun runtimeDiskUsageBytes(): Long = directorySize(rootfsDir)

    fun userHomeDiskUsageBytes(): Long = directorySize(userHomeDir)

    companion object {
        fun directorySize(dir: File): Long {
            if (!dir.exists()) return 0L
            var total = 0L
            dir.walkTopDown().onEnter { !java.nio.file.Files.isSymbolicLink(it.toPath()) }.forEach { f ->
                if (f.isFile) total += f.length()
            }
            return total
        }
    }
}
