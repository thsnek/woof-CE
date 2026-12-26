package dev.velqios.desktop.runtime

import java.io.*
import java.nio.file.Files
import java.nio.file.Path
import java.nio.file.LinkOption
import java.security.MessageDigest
import org.apache.commons.compress.archivers.tar.TarArchiveEntry
import org.apache.commons.compress.archivers.tar.TarArchiveInputStream
import org.apache.commons.compress.compressors.gzip.GzipCompressorInputStream

internal class RuntimeTree(private val home:File) {
    private val active=File(home,"rootfs")
    private val stage=File(home,"rootfs.staging")
    private val prev=File(home,"rootfs.prev")
    fun version() = File(active,"etc/velqi/version").takeIf { it.isFile }?.readText()?.trim().orEmpty()
    fun hasBase() = active.isDirectory && (File(active,"usr").isDirectory || File(active,"var/lib/dpkg").isDirectory)
    fun canRollback() = File(prev,"usr/bin/velqi-shell").canExecute() &&
        File(prev,"etc/velqi/version").isFile && File(active,"etc/velqi/patch-list").isFile

    private fun copyTree(cancel:()->Unit) {
        val base=active.toPath()
        // Preserve hard links within staging without sharing writable files with the snapshot.
        val copies=HashMap<Any,java.nio.file.Path>()
        Files.walk(base).use { stream ->
            stream.forEach { src ->
                cancel()
                if(src!=base) {
                    val dest=stage.toPath().resolve(base.relativize(src))
                    when {
                        Files.isSymbolicLink(src) -> Files.createSymbolicLink(dest,Files.readSymbolicLink(src))
                        Files.isDirectory(src) -> Files.createDirectory(dest)
                        Files.isRegularFile(src) -> {
                            val key=Files.readAttributes(src,java.nio.file.attribute.BasicFileAttributes::class.java).fileKey()
                            val original=key?.let { copies[it] }
                            if(original!=null) linkOrCopy(dest,original)
                            else {
                                Files.copy(src,dest)
                                if(key!=null) copies[key]=dest
                            }
                        }
                        else -> Unit // session sockets are recreated on launch
                    }
                }
            }
        }
    }
    fun verifyActive() = checkIndex(active)
    private fun checkIndex(root:File) {
        val index=File(root,"usr/share/velqi/components.sha256")
        require(index.isFile && index.length()>0) { "Missing component checksums" }
        index.forEachLine { line ->
            val name=line.substringAfter("  ")
            val f=File(root,"usr/"+name)
            require(f.canonicalFile.toPath().startsWith(root.canonicalFile.toPath()) && f.isFile) { "Missing $name" }
            val hash=MessageDigest.getInstance("SHA-256")
            f.inputStream().buffered().use { input ->
                val buf=ByteArray(65536)
                while(true) {
                    val n=input.read(buf)
                    if(n<0) break
                    hash.update(buf,0,n)
                }
            }
            check(hash.digest().joinToString("") { "%02x".format(it) }==line.take(64)) { "Damaged $name" }
        }
    }
    private fun activate() {
        if(prev.exists()) prev.removeTree()
        if(active.exists()) check(active.renameTo(prev)) { "Cannot snapshot current desktop" }
        if(!stage.renameTo(active)) {
            if(prev.exists()) check(prev.renameTo(active))
            error("Failed to activate staged runtime")
        }
    }

    fun rollback() {
        check(canRollback()) { "No working snapshot available" }
        if(stage.exists()) stage.removeTree()
        check(stage.mkdirs())
        copyTree {}
        val list=File(active,"etc/velqi/patch-list")
        list.forEachLine { name ->
            require(name.startsWith("usr/") || name.startsWith("etc/"))
            require(".." !in name.split('/'))
            val source=File(prev,name)
            val dest=File(stage,name)
            require(source.parentFile!!.canonicalFile.toPath().startsWith(prev.canonicalFile.toPath()))
            require(dest.parentFile!!.canonicalFile.toPath().startsWith(stage.canonicalFile.toPath()))
            Files.deleteIfExists(dest.toPath())
            if(Files.isSymbolicLink(source.toPath())) Files.createSymbolicLink(dest.toPath(),Files.readSymbolicLink(source.toPath()))
            else if(source.isFile) Files.copy(source.toPath(),dest.toPath())
        }
        if(File(stage,"usr/share/velqi/components.sha256").exists()) checkIndex(stage)
        check(File(stage,"usr/bin/velqi-shell").canExecute())
        check(File(stage,"etc/velqi/version").readText()==File(prev,"etc/velqi/version").readText())
        activate()
    }

    fun install(archive:File, expectedVersion:String?, cancel:()->Unit, report:(Int,Float)->Unit) {
        val staging = stage
        val touched=mutableListOf<String>()
        if (staging.exists()) staging.removeTree()
        staging.mkdirs()

        val totalArchiveBytes = archive.length().coerceAtLeast(1L)
        var fileCount = 0
        var lastReportMs = 0L

        if (hasBase()) {
            report(-1,0f)
            copyTree(cancel)
        }
        val countingStream = CountingInputStream(BufferedInputStream(FileInputStream(archive), 65536))
        TarArchiveInputStream(GzipCompressorInputStream(countingStream)).use { tar ->
            val buf = ByteArray(65536)
            while (true) {
                cancel()
                val entry: TarArchiveEntry = tar.nextEntry ?: break
                val cleanName = entry.name.removePrefix("./").removePrefix("/")
                if (cleanName.isBlank() || cleanName==".") continue
                require(!cleanName.startsWith("/") && ".." !in cleanName.split('/'))
                if(!entry.isDirectory) touched.add(cleanName)
                val outFile = File(staging, cleanName)

                require(outFile.parentFile!!.canonicalFile.toPath().startsWith(staging.canonicalFile.toPath()))
                if (java.nio.file.Files.isSymbolicLink(outFile.toPath())) java.nio.file.Files.delete(outFile.toPath())

                when {
                    entry.isDirectory -> {
                        outFile.mkdirs()
                    }
                    entry.isSymbolicLink -> {
                        outFile.parentFile?.mkdirs()
                        if (outFile.exists()) check(outFile.delete())
                        Files.createSymbolicLink(outFile.toPath(),File(entry.linkName).toPath())
                    }
                    entry.isLink -> {
                        outFile.parentFile?.mkdirs()
                        val target = File(staging, entry.linkName.removePrefix("./").removePrefix("/"))
                        if (outFile.exists()) check(outFile.delete())
                        require(target.canonicalFile.toPath().startsWith(staging.canonicalFile.toPath()))
                        linkOrCopy(outFile.toPath(),target.toPath())
                    }
                    entry.isFile -> {
                        outFile.parentFile?.mkdirs()
                        if (outFile.exists()) check(outFile.delete())
                        FileOutputStream(outFile).use { fos ->
                            while (true) {
                                val n = tar.read(buf)
                                if (n <= 0) break
                                fos.write(buf, 0, n)
                            }
                        }
                        val mode = entry.mode
                        if ((mode and 0b001_001_001) != 0) {
                            outFile.setExecutable(true, false)
                        }
                        outFile.setReadable(true, false)
                    }
                }
                fileCount++
                val now = System.currentTimeMillis()
                if (now - lastReportMs >= 200L) {
                    lastReportMs = now
                    val frac = (countingStream.bytesRead.toFloat() / totalArchiveBytes).coerceIn(0f, 1f)
                    report(fileCount,frac)
                }
            }
        }

        for (rel in listOf("usr/bin/velqi-shell","usr/bin/velqi-apk-session","usr/bin/Xtigervnc","etc/velqi/version")) {
            val f = File(staging,rel)
            check(f.isFile && f.canonicalFile.toPath().startsWith(staging.canonicalFile.toPath())) { "Missing runtime file $rel" }
        }
        val installed = File(staging,"etc/velqi/version").readText().trim()
        require(installed.matches(Regex("[0-9]{1,8}([.][0-9]{1,8}){2}")) &&
                (expectedVersion==null || expectedVersion==installed)) { "Runtime version mismatch" }
        for (rel in listOf("etc/hosts","etc/resolv.conf","etc/velqi/android-runtime","run/velqi","tmp","root")) {
            val file = File(staging,rel)
            check(file.parentFile!!.canonicalFile.toPath().startsWith(staging.canonicalFile.toPath()))
            if (java.nio.file.Files.isSymbolicLink(file.toPath())) java.nio.file.Files.delete(file.toPath())
        }
        if (expectedVersion!=null && installed !in setOf("0.2.2","0.2.3")) checkIndex(stage)
        cancel()
        if(hasBase()) {
            File(stage,"etc/velqi/patch-list").writeText(touched.joinToString("\n"))
        }
        activate()
    }
    private class CountingInputStream(private val delegate: InputStream) : InputStream() {
        var bytesRead: Long = 0L
            private set

        override fun read(): Int {
            val r = delegate.read()
            if (r >= 0) bytesRead++
            return r
        }

        override fun read(b: ByteArray, off: Int, len: Int): Int {
            val n = delegate.read(b, off, len)
            if (n > 0) bytesRead += n
            return n
        }

        override fun close() = delegate.close()
    }
}

internal fun File.removeTree() {
    if (java.nio.file.Files.isSymbolicLink(toPath())) { delete(); return }
    if (isDirectory) listFiles()?.forEach { it.removeTree() }
    check(!exists() || delete()) { "Cannot remove $name" }
}

// Some Android app sandboxes deny link(2) even inside private storage.
internal fun linkOrCopy(dest: Path, source: Path,
                        link: (Path, Path) -> Path = Files::createLink) {
    require(Files.isRegularFile(source, LinkOption.NOFOLLOW_LINKS)) { "Invalid runtime link target: $source" }
    val failure = try {
        link(dest, source)
        return
    } catch (e: Exception) {
        if (e !is IOException && e !is UnsupportedOperationException && e !is SecurityException) throw e
        e
    }
    try {
        // The ARM64 runtime contains 43 names for one Mesa driver. Copying
        // each alias adds nearly 1 GiB per runtime and per recovery snapshot.
        if (source.parent.normalize() == dest.parent.normalize() &&
            source.parent.fileName.toString() == "dri" &&
            source.fileName.toString().endsWith("_dri.so") &&
            dest.fileName.toString().endsWith("_dri.so")) {
            Files.createSymbolicLink(dest, source.fileName)
            return
        }
        // Never replace an existing destination or follow a destination symlink.
        Files.copy(source, dest)
        if (source.toFile().canExecute() && !dest.toFile().setExecutable(true, true))
            throw IOException("Cannot restore executable permissions for $dest")
    } catch (e: Exception) {
        e.addSuppressed(failure)
        throw e
    }
}
