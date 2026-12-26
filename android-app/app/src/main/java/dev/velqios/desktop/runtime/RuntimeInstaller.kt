package dev.velqios.desktop.runtime

import android.content.Context
import android.net.Uri
import android.system.Os
import dev.velqios.desktop.data.VelqiPrefs
import dev.velqios.desktop.data.VelqiReleaseManifest
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.isActive
import kotlinx.coroutines.ensureActive
import kotlinx.coroutines.withContext
import org.apache.commons.compress.archivers.tar.TarArchiveEntry
import org.apache.commons.compress.archivers.tar.TarArchiveInputStream
import org.apache.commons.compress.archivers.tar.TarArchiveOutputStream
import org.apache.commons.compress.compressors.gzip.GzipCompressorInputStream
import org.apache.commons.compress.compressors.gzip.GzipCompressorOutputStream
import org.json.JSONObject
import java.io.BufferedInputStream
import java.io.BufferedOutputStream
import java.io.File
import java.io.FileInputStream
import java.io.FileOutputStream
import java.io.InputStream
import java.io.OutputStream
import java.io.RandomAccessFile
import java.net.HttpURLConnection
import java.net.URL

enum class InstallStage(val stepIndex: Int, val label: String) {
    IDLE(0, "Ready"),
    FETCHING_MANIFEST(1, "Checking release metadata"),
    DOWNLOADING(2, "Downloading ARM64 Linux runtime"),
    VERIFYING(3, "Verifying SHA-256 checksum"),
    EXTRACTING(4, "Extracting runtime filesystem"),
    CONFIGURING(5, "Configuring VelqiOS Desktop"),
    COMPLETE(6, "Installation complete"),
    FAILED(-1, "Installation paused with error")
}

data class InstallProgress(
    val stage: InstallStage,
    val detail: String,
    val fraction: Float = 0f,
    val downloadedBytes: Long = 0L,
    val totalBytes: Long = 0L,
    val bytesPerSec: Long = 0L,
    val extractedFiles: Int = 0,
    val errorMessage: String? = null,
    val failedStage: InstallStage? = null
)

class RuntimeInstaller(
    private val context: Context,
    private val paths: RuntimePaths = RuntimePaths(context),
    private val prefs: VelqiPrefs = VelqiPrefs(context)
) {
    private val tree=RuntimeTree(paths.filesDir)
    val settings = context.getSharedPreferences("updates",Context.MODE_PRIVATE)
    val channel = "stable"
    suspend fun repairFromGitHub(report:(InstallProgress)->Unit) = installFromGitHub(true,report)

    suspend fun downloadApk(m:VelqiReleaseManifest, report:(InstallProgress)->Unit) = withContext(Dispatchers.IO) {
        runCatching {
            val a = m.apk
            val file = File(context.cacheDir,"updates/"+a.filename)
            downloadWithResume(a.url,file,a.sizeBytes,report)
            if (file.length()!=a.sizeBytes || VelqiReleaseManifest.computeSha256(file)!=a.sha256) {
                file.delete()
                error("APK integrity check failed")
            }
            val pm = context.packageManager
            val flag = android.content.pm.PackageManager.GET_SIGNING_CERTIFICATES
            val pkg = checkNotNull(pm.getPackageArchiveInfo(file.path,flag))
            val current = pm.getPackageInfo(context.packageName,flag)
            check(pkg.packageName==current.packageName && pkg.longVersionCode==a.versionCode.toLong() &&
                pkg.longVersionCode>current.longVersionCode && pkg.signingInfo!!.apkContentsSigners.contentEquals(current.signingInfo!!.apkContentsSigners)) { "Incompatible APK or signer" }
            val uri = androidx.core.content.FileProvider.getUriForFile(context,context.packageName+".updates",file)
            android.content.Intent(android.content.Intent.ACTION_VIEW).setDataAndType(uri,"application/vnd.android.package-archive")
                .addFlags(android.content.Intent.FLAG_GRANT_READ_URI_PERMISSION or android.content.Intent.FLAG_ACTIVITY_NEW_TASK)
        }
    }

    fun loadSavedStage(): InstallStage {
        val f = paths.installStateFile
        if (!f.exists()) return InstallStage.IDLE
        return runCatching {
            val obj = JSONObject(f.readText())
            InstallStage.valueOf(obj.optString("completed_stage", InstallStage.IDLE.name))
        }.getOrDefault(InstallStage.IDLE)
    }

    private fun saveCheckpoint(stage: InstallStage, archivePath: String = "", sha256: String = "", version: String = "") {
        paths.installStateFile.parentFile?.mkdirs()
        val obj = JSONObject().apply {
            put("completed_stage", stage.name)
            put("archive_path", archivePath)
            put("sha256", sha256)
            put("version", version)
            put("timestamp", System.currentTimeMillis())
        }
        paths.installStateFile.writeText(obj.toString(2))
    }

    suspend fun fetchReleaseManifest(): Result<VelqiReleaseManifest> = withContext(Dispatchers.IO) {
        val selected = channel
        val urls = listOf("https://velqios.dev","https://raw.githubusercontent.com/thsnek/velqios/velqi-updates").map { "$it/v1/$selected.json" }
        var lastError: Throwable? = null
        for (urlStr in urls) {
            runCatching {
                val conn = (URL(urlStr).openConnection() as HttpURLConnection).apply {
                    connectTimeout = 15_000
                    readTimeout = 20_000
                    instanceFollowRedirects = true
                    setRequestProperty("User-Agent", "VelqiDesktop-Android/0.2.4")
                }
                try {
                    val code = conn.responseCode
                    if (code !in 200..299) {
                        error("HTTP $code from $urlStr")
                    }
                    val body = conn.inputStream.bufferedReader().use { it.readText() }
                    return@withContext Result.success(context.readRelease(body, selected, tree.hasBase()).also { settings.edit().putLong("checked-$selected", System.currentTimeMillis()).apply() })
                } finally {
                    conn.disconnect()
                }
            }.onFailure { lastError = it }
        }
        Result.failure(lastError ?: IllegalStateException("Unable to fetch GitHub Releases manifest"))
    }

    /**
     * Full resumable online installation from GitHub Releases.
     * Resumes partial downloads with HTTP Range and rechecks integrity on every retry.
     */
    suspend fun installFromGitHub(
        repair:Boolean=false,
        onProgress: (InstallProgress) -> Unit
    ): Result<Unit> = withContext(Dispatchers.IO) {
        synchronized(SessionManager) {
            if (SessionManager.busy() || !SessionManager.updating.compareAndSet(false,true))
                return@withContext Result.failure(IllegalStateException("Desktop or installer busy. Retry when stopped."))
        }
        try {
        paths.ensureBaseDirs()
        var currentStage = InstallStage.FETCHING_MANIFEST
        try {
            onProgress(InstallProgress(InstallStage.FETCHING_MANIFEST, "Checking the signed release channel…", 0f))
            val manifest = fetchReleaseManifest().getOrElse { err ->
                val msg = "Could not load release manifest from GitHub Releases (${err.message}). " +
                    "You can retry or import a local velqi-android-runtime-*.tar.gz file."
                onProgress(
                    InstallProgress(
                        stage = InstallStage.FAILED,
                        detail = msg,
                        errorMessage = msg,
                        failedStage = InstallStage.FETCHING_MANIFEST
                    )
                )
                return@withContext Result.failure(IllegalStateException(msg, err))
            }

            val archiveFile = File(paths.downloadDir, manifest.runtime.filename)
            check(newerVersion(manifest.runtime.version,tree.version()) || ((repair || !paths.isRuntimeInstalled()) && manifest.runtime.version==tree.version())) { "No newer runtime" }
            run {
                currentStage = InstallStage.DOWNLOADING
                downloadWithResume(manifest.runtime.url, archiveFile, manifest.runtime.sizeBytes, onProgress)
                saveCheckpoint(InstallStage.DOWNLOADING, archiveFile.absolutePath, manifest.runtime.sha256, manifest.runtime.version)

                currentStage = InstallStage.VERIFYING
                if (manifest.runtime.sha256.isNotBlank()) {
                    onProgress(
                        InstallProgress(
                            stage = InstallStage.VERIFYING,
                            detail = "Verifying SHA-256 integrity...",
                            fraction = 0f,
                            downloadedBytes = archiveFile.length(),
                            totalBytes = archiveFile.length()
                        )
                    )
                    val total = archiveFile.length().coerceAtLeast(1L)
                    val actual = VelqiReleaseManifest.computeSha256(archiveFile) { hashed ->
                        onProgress(
                            InstallProgress(
                                stage = InstallStage.VERIFYING,
                                detail = "Verifying SHA-256 checksum...",
                                fraction = (hashed.toFloat() / total).coerceIn(0f, 1f),
                                downloadedBytes = hashed,
                                totalBytes = total
                            )
                        )
                    }
                    if (!actual.equals(manifest.runtime.sha256, ignoreCase = true)) {
                        archiveFile.delete()
                        error("SHA-256 mismatch: expected ${manifest.runtime.sha256.take(16)}..., got ${actual.take(16)}...")
                    }
                }
                saveCheckpoint(InstallStage.VERIFYING, archiveFile.absolutePath, manifest.runtime.sha256, manifest.runtime.version)
            }

            currentStage = InstallStage.EXTRACTING
            extractRuntimeArchive(archiveFile, onProgress, manifest.runtime.version)
            saveCheckpoint(InstallStage.EXTRACTING, archiveFile.absolutePath, manifest.runtime.sha256, manifest.runtime.version)

            currentStage = InstallStage.CONFIGURING
            finalizeConfiguration(manifest.runtime.version, onProgress)
            archiveFile.delete()
            saveCheckpoint(InstallStage.COMPLETE, "", manifest.runtime.sha256, manifest.runtime.version)
            onProgress(InstallProgress(InstallStage.COMPLETE, "VelqiOS Desktop ${manifest.runtime.version} is ready.", 1f))
            Result.success(Unit)
        } catch (ce: CancellationException) {
            throw ce
        } catch (t: Throwable) {
            val msg = t.message ?: t.javaClass.simpleName
            onProgress(
                InstallProgress(
                    stage = InstallStage.FAILED,
                    detail = "Failed during ${currentStage.label}: $msg",
                    errorMessage = msg,
                    failedStage = currentStage
                )
            )
            Result.failure(t)
        }
        } finally { SessionManager.updating.set(false) }
    }

    /**
     * Installs or repairs runtime directly from a user-selected local .tar.gz archive (offline / pre-release).
     */
    suspend fun installFromLocalUri(
        uri: Uri,
        expectedSha256: String? = null,
        onProgress: (InstallProgress) -> Unit
    ): Result<Unit> = withContext(Dispatchers.IO) {
        synchronized(SessionManager) {
            if (SessionManager.busy() || !SessionManager.updating.compareAndSet(false,true))
                return@withContext Result.failure(IllegalStateException("Desktop or installer busy. Retry when stopped."))
        }
        try {
        paths.ensureBaseDirs()
        var currentStage = InstallStage.DOWNLOADING
        try {
            val localFile = File(paths.downloadDir, "velqi-local-runtime.tar.gz")
            onProgress(InstallProgress(InstallStage.DOWNLOADING, "Copying selected runtime archive...", 0f))
            context.contentResolver.openInputStream(uri)?.use { inp ->
                FileOutputStream(localFile).use { out ->
                    val buf = ByteArray(65536)
                    var copied = 0L
                    val t0 = System.nanoTime()
                    while (true) {
                        val n = inp.read(buf)
                        if (n <= 0) break
                        out.write(buf, 0, n)
                        copied += n
                        val elapsedSec = ((System.nanoTime() - t0) / 1e9).coerceAtLeast(0.05)
                        onProgress(
                            InstallProgress(
                                stage = InstallStage.DOWNLOADING,
                                detail = "Staging local runtime archive...",
                                fraction = 0f,
                                downloadedBytes = copied,
                                totalBytes = 0L,
                                bytesPerSec = (copied / elapsedSec).toLong()
                            )
                        )
                    }
                }
            } ?: error("Cannot open selected archive URI")

            if (!expectedSha256.isNullOrBlank()) {
                currentStage = InstallStage.VERIFYING
                val actual = VelqiReleaseManifest.computeSha256(localFile)
                if (!actual.equals(expectedSha256, ignoreCase = true)) {
                    localFile.delete()
                    error("SHA-256 verification failed for local archive")
                }
            }

            currentStage = InstallStage.EXTRACTING
            check(!tree.hasBase()) { "Local archives require a fresh install" }
            extractRuntimeArchive(localFile, onProgress)

            currentStage = InstallStage.CONFIGURING
            finalizeConfiguration(File(paths.rootfsDir,"etc/velqi/version").readText().trim(), onProgress)
            localFile.delete()
            saveCheckpoint(InstallStage.COMPLETE, "", expectedSha256.orEmpty(), prefs.runtimeVersion)
            onProgress(InstallProgress(InstallStage.COMPLETE, "VelqiOS Desktop runtime installed.", 1f))
            Result.success(Unit)
        } catch (ce: CancellationException) {
            throw ce
        } catch (t: Throwable) {
            val msg = t.message ?: t.javaClass.simpleName
            onProgress(
                InstallProgress(
                    stage = InstallStage.FAILED,
                    detail = "Failed during ${currentStage.label}: $msg",
                    errorMessage = msg,
                    failedStage = currentStage
                )
            )
            Result.failure(t)
        }
        } finally { SessionManager.updating.set(false) }
    }

    private suspend fun downloadWithResume(url:String, file:File, size:Long, report:(InstallProgress)->Unit) {
        for (attempt in 1..3) {
            try {
                downloadAttempt(url,file,size,report)
                if (file.length()!=size) throw java.io.IOException("Incomplete download")
                return
            } catch (e:java.io.IOException) {
                if (attempt==3) throw e
                report(InstallProgress(InstallStage.DOWNLOADING,"Retrying after "+e.message,downloadedBytes=file.length(),totalBytes=size))
                kotlinx.coroutines.delay(attempt*1200L)
            }
        }
    }

    private suspend fun downloadAttempt(
        urlStr: String,
        dest: File,
        expectedSize: Long,
        onProgress: (InstallProgress) -> Unit
    ) = withContext(Dispatchers.IO) {
        dest.parentFile?.mkdirs()
        var existingBytes = if (dest.exists()) dest.length() else 0L
        if (expectedSize > 0L && existingBytes > expectedSize) {
            dest.delete()
            existingBytes = 0L
        }
        if (expectedSize > 0L && existingBytes == expectedSize) {
            onProgress(
                InstallProgress(
                    stage = InstallStage.DOWNLOADING,
                    detail = "Resuming from already downloaded archive...",
                    fraction = 1f,
                    downloadedBytes = existingBytes,
                    totalBytes = expectedSize
                )
            )
            return@withContext
        }

        val conn = (URL(urlStr).openConnection() as HttpURLConnection).apply {
            connectTimeout = 20_000
            readTimeout = 30_000
            instanceFollowRedirects = true
            setRequestProperty("User-Agent", "VelqiDesktop-Android/0.2.4")
            if (existingBytes > 0L) {
                setRequestProperty("Range", "bytes=$existingBytes-")
            }
        }
        try {
            val code = conn.responseCode
            val resumeAccepted = (code == HttpURLConnection.HTTP_PARTIAL)
            if (code !in 200..299 && !resumeAccepted) {
                error("Server returned HTTP $code for $urlStr")
            }
            if (resumeAccepted) require(conn.getHeaderField("Content-Range")?.startsWith("bytes $existingBytes-")==true)
            if (!resumeAccepted) {
                existingBytes = 0L
                if (dest.exists()) dest.delete()
            }
            val contentLen = conn.contentLengthLong
            val totalBytes = when {
                resumeAccepted && contentLen > 0 -> existingBytes + contentLen
                contentLen > 0 -> contentLen
                expectedSize > 0 -> expectedSize
                else -> 0L
            }

            RandomAccessFile(dest, "rw").use { raf ->
                raf.seek(existingBytes)
                conn.inputStream.use { inp ->
                    val buf = ByteArray(65536)
                    var downloaded = existingBytes
                    var windowStartMs = System.currentTimeMillis()
                    var windowBytes = 0L
                    var lastReportMs = 0L
                    var speedBps = 0L

                    while (isActive) {
                        val n = inp.read(buf)
                        if (n <= 0) break
                        require(downloaded+n <= expectedSize) { "Download exceeds signed size" }
                        raf.write(buf, 0, n)
                        downloaded += n
                        windowBytes += n

                        val now = System.currentTimeMillis()
                        if (now - lastReportMs >= 200L) {
                            val dtMs = (now - windowStartMs).coerceAtLeast(1L)
                            speedBps = (windowBytes * 1000L) / dtMs
                            if (dtMs > 1500L) {
                                windowStartMs = now
                                windowBytes = 0L
                            }
                            lastReportMs = now
                            val frac = if (totalBytes > 0L) (downloaded.toFloat() / totalBytes).coerceIn(0f, 1f) else 0f
                            onProgress(
                                InstallProgress(
                                    stage = InstallStage.DOWNLOADING,
                                    detail = (if (resumeAccepted) "Resuming " else "Downloading ") + dest.name,
                                    fraction = frac,
                                    downloadedBytes = downloaded,
                                    totalBytes = totalBytes,
                                    bytesPerSec = speedBps
                                )
                            )
                        }
                    }
                    if (!isActive) throw CancellationException("Download cancelled")
                }
            }
        } finally {
            conn.disconnect()
        }
    }

    private suspend fun extractRuntimeArchive(archive:File, onProgress:(InstallProgress)->Unit, expectedVersion:String?=null) {
        val context=kotlinx.coroutines.currentCoroutineContext()
        tree.install(archive,expectedVersion,{context.ensureActive()}) { count,percent ->
            onProgress(InstallProgress(InstallStage.EXTRACTING,
                if(count<0) "Staging installed applications" else "Extracted $count items",percent,extractedFiles=count))
        }
    }

    private fun finalizeConfiguration(version: String, onProgress: (InstallProgress) -> Unit) {
        onProgress(InstallProgress(InstallStage.CONFIGURING, "Configuring DNS, permissions, and desktop profile...", 0f))
        paths.ensureBaseDirs()

        // Ensure Android-friendly resolv.conf inside rootfs
        val etcDir = File(paths.rootfsDir, "etc").apply { mkdirs() }
        File(etcDir,"resolv.conf").writeText("# Bound to Android network at launch\n")
        if (!File(etcDir,"hosts").exists()) File(etcDir, "hosts").writeText("127.0.0.1 localhost velqi-android\n::1 localhost\n")

        // Mark standalone APK mode
        val etcVelqi = File(etcDir, "velqi").apply { mkdirs() }
        File(etcVelqi, "android-runtime").writeText("standalone-apk\n")
        File(etcVelqi, "version").writeText("$version\n")

        // Ensure tmp and run mount points exist inside rootfs
        File(paths.rootfsDir, "tmp").apply { mkdirs(); setWritable(true, false) }
        File(paths.rootfsDir, "run/velqi").mkdirs()
        File(paths.rootfsDir, "root").mkdirs()

        val history = settings.getString("history","").orEmpty()
        settings.edit().putString("history", ("Runtime $version · "+java.util.Date()+"\n"+history).take(1000)).apply()
        prefs.runtimeVersion = version
        if (!paths.rootfsBackupDir.exists()) prefs.syncLinuxDesktopConfigs()
    }

    fun hasRollbackSnapshot() = tree.canRollback()

    fun rollbackRuntime(): Result<Unit> = runCatching {
        synchronized(SessionManager) {
            check(!SessionManager.busy() && SessionManager.updating.compareAndSet(false,true)) { "Stop desktop and retry" }
        }
        try {
            tree.rollback()
            prefs.runtimeVersion = tree.version()
            settings.edit().putString("history", ("Restored "+tree.version()+" · "+java.util.Date()+"\n"+settings.getString("history","").orEmpty()).take(1000)).apply()
        } finally { SessionManager.updating.set(false) }
    }

    suspend fun verifyComponents() = withContext(Dispatchers.IO) {
        verifyInstallationIntegrity() + listOfNotNull(runCatching { tree.verifyActive() }.exceptionOrNull()?.let { it.message ?: "Checksum verification failed" })
    }

    fun verifyInstallationIntegrity(): List<String> {
        val issues = mutableListOf<String>()
        if (!paths.prootBinary.canExecute()) issues += "Bundled ARM64 PRoot engine (libproot.so) missing or non-executable"
        if (!paths.prootLoaderBinary.exists()) issues += "Bundled PRoot loader (libproot-loader.so) missing"
        if (!paths.rootfsDir.isDirectory) issues += "Linux runtime rootfs directory missing"
        val required = listOf(
            "bin/sh",
            "usr/bin/Xtigervnc",
            "usr/bin/openbox",
            "usr/bin/velqi-shell",
            "usr/bin/velqi-settings",
            "usr/bin/velqi-files",
            "usr/bin/velqi-terminal",
            "usr/bin/velqi-apk-session"
        )
        for (rel in required) {
            if (!File(paths.rootfsDir, rel).exists()) {
                issues += "Missing runtime component: /$rel"
            }
        }
        return issues
    }

    fun resetRuntime(preservePersonalFiles: Boolean): Result<Unit> = runCatching { synchronized(SessionManager) {
        check(!SessionManager.busy() && !SessionManager.updating.get()) { "Stop desktop and retry" }
        paths.rootfsDir.removeTree()
        paths.rootfsStagingDir.removeTree()
        paths.rootfsBackupDir.removeTree()
        paths.downloadDir.removeTree()
        paths.installStateFile.delete()
        if (!preservePersonalFiles) {
            paths.userHomeDir.removeTree()
        }
        prefs.runtimeVersion = ""
        prefs.setupCompleted = false
        Unit
        }
    }

    suspend fun exportUserData(output: OutputStream): Result<Int> = withContext(Dispatchers.IO) {
        runCatching {
            var count = 0
            TarArchiveOutputStream(GzipCompressorOutputStream(BufferedOutputStream(output))).use { tarOut ->
                tarOut.setLongFileMode(TarArchiveOutputStream.LONGFILE_POSIX)
                val base = paths.userHomeDir
                if (base.exists()) {
                    base.walkTopDown().forEach { f ->
                        if (f == base) return@forEach
                        val rel = f.relativeTo(base).path
                        val entry = TarArchiveEntry(f, rel)
                        tarOut.putArchiveEntry(entry)
                        if (f.isFile) {
                            FileInputStream(f).use { it.copyTo(tarOut) }
                            count++
                        }
                        tarOut.closeArchiveEntry()
                    }
                }
            }
            count
        }
    }

    suspend fun restoreUserData(input: InputStream): Result<Int> = withContext(Dispatchers.IO) {
        runCatching {
            paths.userHomeDir.mkdirs()
            val canonicalHome = paths.userHomeDir.canonicalPath
            var count = 0
            TarArchiveInputStream(GzipCompressorInputStream(BufferedInputStream(input))).use { tarIn ->
                while (true) {
                    val entry = tarIn.nextEntry ?: break
                    val clean = entry.name.removePrefix("./").removePrefix("/")
                    if (clean.isBlank() || clean.contains("..")) continue
                    val outFile = File(paths.userHomeDir, clean)
                    if (!outFile.canonicalPath.startsWith(canonicalHome)) continue
                    if (entry.isDirectory) {
                        outFile.mkdirs()
                    } else if (entry.isFile) {
                        outFile.parentFile?.mkdirs()
                        FileOutputStream(outFile).use { tarIn.copyTo(it) }
                        count++
                    }
                }
            }
            count
        }
    }

}
