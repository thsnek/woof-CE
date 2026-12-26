package dev.velqios.desktop.data

import org.json.JSONObject
import java.io.File
import java.io.FileInputStream
import java.security.MessageDigest

data class RuntimeArtifactSpec(
    val id: String,
    val version: String,
    val filename: String,
    val url: String,
    val sha256: String,
    val sizeBytes: Long,
    val extractedBytes: Long
)

data class ApkReleaseSpec(
    val version: String,
    val versionCode: Int,
    val filename: String,
    val url: String,
    val sha256: String = "",
    val sizeBytes: Long = 0
)

data class VelqiReleaseManifest(
    val version: String,
    val versionCode: Int,
    val arch: String,
    val runtime: RuntimeArtifactSpec,
    val desktopOverlayUrl: String,
    val desktopOverlayVersion: String,
    val apk: ApkReleaseSpec,
    val builtAt: String,
    val releaseNotes: String
) {
    companion object {
        fun parse(jsonRaw: String): VelqiReleaseManifest {
            val root = JSONObject(jsonRaw)
            val rt = root.getJSONObject("runtime")
            val ov = root.optJSONObject("desktop_overlay")
            val apkObj = root.optJSONObject("apk")
            return VelqiReleaseManifest(
                version = root.optString("version", "0.2.1"),
                versionCode = root.optInt("version_code", 201),
                arch = root.optString("arch", "arm64-v8a"),
                runtime = RuntimeArtifactSpec(
                    id = rt.optString("id", "velqi-android-runtime-0.2.1-arm64"),
                    version = rt.optString("version", root.optString("version", "0.2.1")),
                    filename = rt.optString("filename", "velqi-android-runtime-0.2.1-arm64.tar.gz"),
                    url = rt.getString("url"),
                    sha256 = rt.optString("sha256", "").lowercase(),
                    sizeBytes = rt.optLong("size_bytes", 0L),
                    extractedBytes = rt.optLong("extracted_bytes", 0L)
                ),
                desktopOverlayUrl = ov?.optString("url", "") ?: "",
                desktopOverlayVersion = ov?.optString("version", root.optString("version", "0.2.1")) ?: "0.2.1",
                apk = ApkReleaseSpec(
                    version = apkObj?.optString("version", root.optString("version", "0.2.1")) ?: "0.2.1",
                    versionCode = apkObj?.optInt("version_code", root.optInt("version_code", 201)) ?: 201,
                    filename = apkObj?.optString("filename", "velqi-desktop-0.2.1-arm64.apk") ?: "velqi-desktop-0.2.1-arm64.apk",
                    sha256 = apkObj?.optString("sha256") ?: "",
                    sizeBytes = apkObj?.optLong("size_bytes") ?: 0L,
                    url = apkObj?.optString("url", "") ?: ""
                ),
                builtAt = root.optString("built_at", ""),
                releaseNotes = root.optString("release_notes", "")
            )
        }

        fun computeSha256(file: File, onBytesHashed: ((Long) -> Unit)? = null): String {
            val md = MessageDigest.getInstance("SHA-256")
            val buf = ByteArray(65536)
            var total = 0L
            FileInputStream(file).use { fis ->
                while (true) {
                    val n = fis.read(buf)
                    if (n <= 0) break
                    md.update(buf, 0, n)
                    total += n
                    onBytesHashed?.invoke(total)
                }
            }
            return md.digest().joinToString("") { "%02x".format(it) }
        }
    }
}
