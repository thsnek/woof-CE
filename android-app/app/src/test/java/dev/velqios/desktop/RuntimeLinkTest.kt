package dev.velqios.desktop.runtime

import java.nio.file.Files
import java.nio.file.FileSystemException
import org.junit.Assert.*
import org.junit.Test

class RuntimeLinkTest {
    @Test fun deniedLinkPreservesContentsAndExecutableMode() {
        val dir = Files.createTempDirectory("runtime-link")
        try {
            val src = Files.write(dir.resolve("uncompress"), "script".toByteArray())
            assertTrue(src.toFile().setExecutable(true))
            val dst = dir.resolve("gunzip")
            linkOrCopy(dst, src) { a,b -> throw FileSystemException(a.toString(), b.toString(), "EPERM") }
            assertTrue(Files.isExecutable(dst))
            assertArrayEquals(Files.readAllBytes(src), Files.readAllBytes(dst))
            assertFalse(Files.isSameFile(src, dst))
        } finally {
            dir.toFile().deleteRecursively()
        }
    }
}
