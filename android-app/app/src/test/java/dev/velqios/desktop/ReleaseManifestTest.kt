package dev.velqios.desktop

import dev.velqios.desktop.data.VelqiReleaseManifest
import org.junit.Assert.assertEquals
import org.junit.Test
import java.io.File

class ReleaseManifestTest {
    @Test
    fun parsesGitHubReleaseManifestCorrectly() {
        val json = """
            {
              "version": "0.2.1",
              "version_code": 201,
              "arch": "arm64-v8a",
              "runtime": {
                "id": "velqi-android-runtime-0.2.1-arm64",
                "version": "0.2.1",
                "filename": "velqi-android-runtime-0.2.1-arm64.tar.gz",
                "url": "https://github.com/thsnek/velqios/releases/download/v0.2.1/velqi-android-runtime-0.2.1-arm64.tar.gz",
                "sha256": "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef",
                "size_bytes": 123456789,
                "extracted_bytes": 345678901
              },
              "desktop_overlay": {
                "version": "0.2.1",
                "url": "https://github.com/thsnek/velqios/releases/download/v0.2.1/velqi-desktop-android-0.2.1-arm64.tar.gz"
              },
              "apk": {
                "version": "0.2.1",
                "version_code": 201,
                "filename": "velqi-desktop-0.2.1-arm64.apk",
                "url": "https://github.com/thsnek/velqios/releases/download/v0.2.1/velqi-desktop-0.2.1-arm64.apk"
              },
              "release_notes": "Velqi Desktop standalone APK"
            }
        """.trimIndent()

        val manifest = VelqiReleaseManifest.parse(json)
        assertEquals("0.2.1", manifest.version)
        assertEquals(201, manifest.versionCode)
        assertEquals("arm64-v8a", manifest.arch)
        assertEquals("velqi-android-runtime-0.2.1-arm64.tar.gz", manifest.runtime.filename)
        assertEquals(123456789L, manifest.runtime.sizeBytes)
        assertEquals("velqi-desktop-0.2.1-arm64.apk", manifest.apk.filename)
    }

    @Test
    fun computesStandardSha256Checksum() {
        val tmp = File.createTempFile("velqi-sha-test-", ".bin")
        try {
            tmp.writeText("abc")
            val digest = VelqiReleaseManifest.computeSha256(tmp)
            assertEquals(64, digest.length)
            assertEquals("ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad", digest)
        } finally {
            tmp.delete()
        }
    }
}
