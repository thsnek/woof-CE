package dev.velqios.desktop.runtime

import android.view.Surface

interface DisplayBridgeListener {
    fun onConnectionStateChanged(connected: Boolean, errorMessage: String)
    fun onDesktopResized(width: Int, height: Int)
    fun onServerClipboard(text: String)
}

class DisplayBridge(private val listener: DisplayBridgeListener) {
    private var nativeHandle: Long = 0L

    init {
        System.loadLibrary("velqi_display")
        nativeHandle = nativeCreate()
    }

    fun setSurface(surface: Surface?) {
        val h = nativeHandle
        if (h != 0L) nativeSetSurface(h, surface)
    }

    fun connect(socketPath: String, initialW: Int, initialH: Int): Boolean {
        val h = nativeHandle
        return if (h != 0L) nativeConnect(h, socketPath, initialW, initialH) else false
    }

    fun disconnect() {
        val h = nativeHandle
        if (h != 0L) nativeDisconnect(h)
    }

    fun sendPointer(x: Int, y: Int, buttonMask: Int) {
        val h = nativeHandle
        if (h != 0L) nativeSendPointer(h, x, y, buttonMask)
    }

    fun sendKey(keysym: Int, down: Boolean) {
        val h = nativeHandle
        if (h != 0L) nativeSendKey(h, keysym, down)
    }

    fun requestResize(width: Int, height: Int) {
        val h = nativeHandle
        if (h != 0L) nativeRequestResize(h, width, height)
    }

    fun sendClipboard(text: String) {
        val h = nativeHandle
        if (h != 0L) nativeSendClipboard(h, text)
    }

    fun setShowCursor(show: Boolean) {
        val h = nativeHandle
        if (h != 0L) nativeSetShowCursor(h, show)
    }

    fun desktopWidth(): Int = if (nativeHandle != 0L) nativeGetWidth(nativeHandle) else 0
    fun desktopHeight(): Int = if (nativeHandle != 0L) nativeGetHeight(nativeHandle) else 0

    fun release() {
        val h = nativeHandle
        nativeHandle = 0L
        if (h != 0L) nativeDestroy(h)
    }

    // Called from native C++ thread
    @Suppress("unused")
    private fun onNativeConnectionState(connected: Boolean, errorMessage: String) {
        listener.onConnectionStateChanged(connected, errorMessage)
    }

    @Suppress("unused")
    private fun onNativeDesktopResized(width: Int, height: Int) {
        listener.onDesktopResized(width, height)
    }

    @Suppress("unused")
    private fun onNativeServerClipboard(text: String) {
        listener.onServerClipboard(text)
    }

    private external fun nativeCreate(): Long
    private external fun nativeDestroy(ptr: Long)
    private external fun nativeSetSurface(ptr: Long, surface: Surface?)
    private external fun nativeConnect(ptr: Long, socketPath: String, initW: Int, initH: Int): Boolean
    private external fun nativeDisconnect(ptr: Long)
    private external fun nativeSendPointer(ptr: Long, x: Int, y: Int, buttonMask: Int)
    private external fun nativeSendKey(ptr: Long, keysym: Int, down: Boolean)
    private external fun nativeRequestResize(ptr: Long, width: Int, height: Int)
    private external fun nativeSendClipboard(ptr: Long, text: String)
    private external fun nativeSetShowCursor(ptr: Long, show: Boolean)
    private external fun nativeGetWidth(ptr: Long): Int
    private external fun nativeGetHeight(ptr: Long): Int
}
