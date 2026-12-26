package dev.velqios.desktop.runtime

import org.json.JSONObject
import java.io.File
import java.util.concurrent.atomic.AtomicBoolean

data class HostIpcCommand(val cmd: String, val arg: String)

/**
 * Watches /files/run/host-ipc for atomic JSON command files emitted by Linux Velqi apps
 * (e.g., velqi-settings -> open_app_settings, velqi-shell -> toggle_keyboard / stop_session).
 */
class HostIpcServer(
    private val ipcDir: File,
    private val onCommand: (HostIpcCommand) -> Unit
) {
    private val running = AtomicBoolean(false)
    private var worker: Thread? = null

    fun start() {
        if (!running.compareAndSet(false, true)) return
        ipcDir.mkdirs()
        worker = Thread({
            while (running.get()) {
                val files = ipcDir.listFiles { f -> f.isFile && f.name.endsWith(".json") }
                    ?.sortedBy { it.name }
                    .orEmpty()
                for (f in files) {
                    runCatching {
                        val obj = JSONObject(f.readText())
                        val cmd = obj.optString("cmd", "")
                        val arg = obj.optString("arg", "")
                        f.delete()
                        if (cmd.isNotBlank()) {
                            onCommand(HostIpcCommand(cmd, arg))
                        }
                    }.onFailure { f.delete() }
                }
                try {
                    Thread.sleep(160)
                } catch (_: InterruptedException) {
                    break
                }
            }
        }, "VelqiHostIpc").apply {
            isDaemon = true
            start()
        }
    }

    fun stop() {
        running.set(false)
        worker?.interrupt()
        worker = null
    }
}
