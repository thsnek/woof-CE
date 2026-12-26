package dev.velqios.desktop.runtime

import android.media.AudioAttributes
import android.media.AudioFormat
import android.media.AudioTrack
import java.util.concurrent.atomic.AtomicBoolean

/**
 * Streams 48 kHz 16-bit stereo PCM from PulseAudio's AF_UNIX socket inside PRoot
 * straight into Android's AudioTrack (routes automatically to speaker, headset, and Bluetooth).
 */
class AudioBridge {
    private val running = AtomicBoolean(false)
    private var worker: Thread? = null
    @Volatile private var activeFd: Int = -1

    init {
        System.loadLibrary("velqi_audio")
    }

    fun start(socketPath: String) {
        if (!running.compareAndSet(false, true)) return
        worker = Thread({
            runLoop(socketPath)
        }, "VelqiAudioBridge").apply {
            isDaemon = true
            start()
        }
    }

    fun stop() {
        running.set(false)
        val fd = activeFd
        activeFd = -1
        if (fd >= 0) nativeClose(fd)
        worker?.interrupt()
        worker = null
    }

    private fun runLoop(socketPath: String) {
        val sampleRate = 48_000
        val minBuf = AudioTrack.getMinBufferSize(
            sampleRate,
            AudioFormat.CHANNEL_OUT_STEREO,
            AudioFormat.ENCODING_PCM_16BIT
        ).coerceAtLeast(8192)

        val pcmBuf = ByteArray(4096)

        while (running.get()) {
            val fd = nativeConnectUnix(socketPath)
            if (fd < 0) {
                try {
                    Thread.sleep(600)
                } catch (_: InterruptedException) {
                    break
                }
                continue
            }
            activeFd = fd

            val track = runCatching {
                AudioTrack.Builder()
                    .setAudioAttributes(
                        AudioAttributes.Builder()
                            .setUsage(AudioAttributes.USAGE_MEDIA)
                            .setContentType(AudioAttributes.CONTENT_TYPE_MUSIC)
                            .build()
                    )
                    .setAudioFormat(
                        AudioFormat.Builder()
                            .setEncoding(AudioFormat.ENCODING_PCM_16BIT)
                            .setSampleRate(sampleRate)
                            .setChannelMask(AudioFormat.CHANNEL_OUT_STEREO)
                            .build()
                    )
                    .setBufferSizeInBytes(minBuf * 2)
                    .setTransferMode(AudioTrack.MODE_STREAM)
                    .build()
            }.getOrNull()

            if (track == null) {
                nativeClose(fd)
                activeFd = -1
                try { Thread.sleep(1000) } catch (_: InterruptedException) { break }
                continue
            }

            try {
                track.play()
                while (running.get()) {
                    val n = nativeReadPcm(fd, pcmBuf, pcmBuf.size, 250)
                    if (n < 0) break
                    if (n > 0) {
                        track.write(pcmBuf, 0, n)
                    }
                }
            } finally {
                runCatching {
                    track.stop()
                    track.release()
                }
                nativeClose(fd)
                if (activeFd == fd) activeFd = -1
            }
        }
    }

    private external fun nativeConnectUnix(socketPath: String): Int
    private external fun nativeReadPcm(fd: Int, buffer: ByteArray, maxBytes: Int, timeoutMs: Int): Int
    private external fun nativeClose(fd: Int)
}
