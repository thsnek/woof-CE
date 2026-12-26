package dev.velqios.desktop.input

import android.os.Handler
import android.os.Looper
import android.view.InputDevice
import android.view.MotionEvent
import android.view.View
import dev.velqios.desktop.data.InputModePref
import dev.velqios.desktop.runtime.DisplayBridge
import kotlin.math.abs
import kotlin.math.hypot

/**
 * Unified input handler supporting:
 * - Direct Touch mode (natural tap, drag, long-press right-click, 2-finger smooth scroll, 2-finger tap right-click)
 * - Virtual Trackpad mode (relative cursor movement with sensitivity, tap click, double-tap drag, 2-finger scroll/right-click)
 * - Physical Mouse & Stylus (hover, left/middle/right buttons, scroll wheel)
 */
class DesktopInputHandler(
    private val displayBridge: DisplayBridge,
    private val getInputMode: () -> InputModePref,
    private val getSensitivity: () -> Float,
    private val getLongPressMs: () -> Int,
    private val onExternalMouseDetected: () -> Unit
) {
    private val handler = Handler(Looper.getMainLooper())
    private var cursorX = 640f
    private var cursorY = 400f

    // Direct touch & trackpad gesture state
    private var downX = 0f
    private var downY = 0f
    private var lastX = 0f
    private var lastY = 0f
    private var downTimeMs = 0L
    private var lastTapUpTimeMs = 0L
    private var movedBeyondSlop = false
    private var longPressTriggered = false
    private var trackpadDragging = false
    private var twoFingerActive = false
    private var twoFingerMoved = false
    private var twoFingerStartX = 0f
    private var twoFingerStartY = 0f
    private var holdDrag = false
    private var scrollAccumY = 0f
    private var scrollAccumX = 0f

    private var pendingLongPress: Runnable? = null

    fun handleTouchEvent(view: View, event: MotionEvent): Boolean {
        val desktopW = displayBridge.desktopWidth()
        val desktopH = displayBridge.desktopHeight()
        if (desktopW <= 0 || desktopH <= 0 || view.width <= 0 || view.height <= 0) return false

        // Physical mouse button / drag events
        if (isPhysicalMouse(event)) {
            onExternalMouseDetected()
            return handleMouseMotion(view, event, desktopW, desktopH)
        }

        return when (getInputMode()) {
            InputModePref.DIRECT_TOUCH -> handleDirectTouch(view, event, desktopW, desktopH)
            InputModePref.VIRTUAL_TRACKPAD, InputModePref.MOUSE ->
                handleVirtualTrackpad(view, event, desktopW, desktopH)
        }
    }

    fun handleGenericMotionEvent(view: View, event: MotionEvent): Boolean {
        val desktopW = displayBridge.desktopWidth()
        val desktopH = displayBridge.desktopHeight()
        if (desktopW <= 0 || desktopH <= 0 || view.width <= 0 || view.height <= 0) return false

        if (isPhysicalMouse(event)) {
            onExternalMouseDetected()
            when (event.actionMasked) {
                MotionEvent.ACTION_HOVER_MOVE -> {
                    val (dx, dy) = mapToDesktop(view, event.x, event.y, desktopW, desktopH)
                    cursorX = dx.toFloat()
                    cursorY = dy.toFloat()
                    displayBridge.sendPointer(dx, dy, mapMouseButtons(event.buttonState))
                    return true
                }
                MotionEvent.ACTION_SCROLL -> {
                    val (dx, dy) = mapToDesktop(view, event.x, event.y, desktopW, desktopH)
                    val vScroll = event.getAxisValue(MotionEvent.AXIS_VSCROLL)
                    val hScroll = event.getAxisValue(MotionEvent.AXIS_HSCROLL)
                    if (vScroll != 0f) sendWheel(dx, dy, if (vScroll > 0f) BTN_WHEEL_UP else BTN_WHEEL_DOWN)
                    if (hScroll != 0f) sendWheel(dx, dy, if (hScroll > 0f) BTN_WHEEL_RIGHT else BTN_WHEEL_LEFT)
                    return true
                }
            }
        }
        return false
    }

    private fun handleMouseMotion(view: View, event: MotionEvent, desktopW: Int, desktopH: Int): Boolean {
        val (dx, dy) = mapToDesktop(view, event.x, event.y, desktopW, desktopH)
        cursorX = dx.toFloat()
        cursorY = dy.toFloat()
        val mask = when (event.actionMasked) {
            MotionEvent.ACTION_UP, MotionEvent.ACTION_CANCEL -> 0
            else -> mapMouseButtons(event.buttonState).let { if (it == 0 && event.actionMasked == MotionEvent.ACTION_DOWN) BTN_LEFT else it }
        }
        displayBridge.sendPointer(dx, dy, mask)
        return true
    }

    private fun handleDirectTouch(view: View, event: MotionEvent, desktopW: Int, desktopH: Int): Boolean {
        val slopPx = 18f
        when (event.actionMasked) {
            MotionEvent.ACTION_DOWN -> {
                cancelLongPress()
                downX = event.x
                downY = event.y
                lastX = event.x
                lastY = event.y
                downTimeMs = event.eventTime
                movedBeyondSlop = false
                longPressTriggered = false
                twoFingerActive = false
                twoFingerMoved = false
                scrollAccumX = 0f
                scrollAccumY = 0f

                val (dx, dy) = mapToDesktop(view, event.x, event.y, desktopW, desktopH)
                cursorX = dx.toFloat()
                cursorY = dy.toFloat()
                holdDrag = false
                displayBridge.sendPointer(dx, dy, 0)

                // Schedule long-press right-click
                val lp = Runnable {
                    if (!movedBeyondSlop && !twoFingerActive) {
                        longPressTriggered = true
                        // Release initial left hold and send crisp right-click
                        displayBridge.sendPointer(dx, dy, 0)
                        displayBridge.sendPointer(dx, dy, BTN_RIGHT)
                        displayBridge.sendPointer(dx, dy, 0)
                    }
                }
                pendingLongPress = lp
                handler.postDelayed(lp, getLongPressMs().toLong())
            }

            MotionEvent.ACTION_POINTER_DOWN -> {
                cancelLongPress()
                if (event.pointerCount == 2) {
                    twoFingerActive = true
                    twoFingerMoved = false
                    twoFingerStartX = (event.getX(0) + event.getX(1)) * 0.5f
                    twoFingerStartY = (event.getY(0) + event.getY(1)) * 0.5f
                    lastX = twoFingerStartX
                    lastY = twoFingerStartY
                    // Release single-finger press so 2-finger gesture doesn't drag an icon
                    displayBridge.sendPointer(cursorX.toInt(), cursorY.toInt(), 0)
                }
            }

            MotionEvent.ACTION_MOVE -> {
                if (twoFingerActive && event.pointerCount >= 2) {
                    val midX = (event.getX(0) + event.getX(1)) * 0.5f
                    val midY = (event.getY(0) + event.getY(1)) * 0.5f
                    val dxPix = midX - lastX
                    val dyPix = midY - lastY
                    lastX = midX
                    lastY = midY
                    if (hypot((midX - twoFingerStartX).toDouble(), (midY - twoFingerStartY).toDouble()) > slopPx) {
                        twoFingerMoved = true
                    }
                    processTwoFingerScroll(dxPix, dyPix)
                } else if (!twoFingerActive && !longPressTriggered) {
                    if (hypot((event.x - downX).toDouble(), (event.y - downY).toDouble()) > slopPx) {
                        if (!movedBeyondSlop && event.eventTime-downTimeMs >= 200) {
                            holdDrag = true
                            displayBridge.sendPointer(cursorX.toInt(),cursorY.toInt(),BTN_LEFT)
                        }
                        movedBeyondSlop = true
                        cancelLongPress()
                    }
                    val (dx, dy) = mapToDesktop(view, event.x, event.y, desktopW, desktopH)
                    cursorX = dx.toFloat()
                    cursorY = dy.toFloat()
                    if (holdDrag) displayBridge.sendPointer(dx, dy, BTN_LEFT)
                    else if (movedBeyondSlop) {
                        processTwoFingerScroll(event.x-lastX,event.y-lastY)
                        lastX=event.x
                        lastY=event.y
                    }
                }
            }

            MotionEvent.ACTION_POINTER_UP -> {
                if (twoFingerActive && !twoFingerMoved && event.pointerCount == 2) {
                    // Two-finger tap -> right click at midpoint
                    val (dx, dy) = mapToDesktop(view, twoFingerStartX, twoFingerStartY, desktopW, desktopH)
                    displayBridge.sendPointer(dx, dy, BTN_RIGHT)
                    displayBridge.sendPointer(dx, dy, 0)
                    twoFingerMoved = true
                }
            }

            MotionEvent.ACTION_UP, MotionEvent.ACTION_CANCEL -> {
                cancelLongPress()
                if (!twoFingerActive && !longPressTriggered) {
                    val (dx, dy) = mapToDesktop(view, event.x, event.y, desktopW, desktopH)
                    cursorX = dx.toFloat()
                    cursorY = dy.toFloat()
                    if (!movedBeyondSlop && event.actionMasked==MotionEvent.ACTION_UP)
                        displayBridge.sendPointer(dx,dy,BTN_LEFT)
                    displayBridge.sendPointer(dx, dy, 0)
                }
                twoFingerActive = false
            }
        }
        return true
    }

    private fun handleVirtualTrackpad(view: View, event: MotionEvent, desktopW: Int, desktopH: Int): Boolean {
        val sens = getSensitivity() * (desktopW.toFloat() / view.width.coerceAtLeast(1).toFloat())
        val slopPx = 14f

        when (event.actionMasked) {
            MotionEvent.ACTION_DOWN -> {
                cancelLongPress()
                downX = event.x
                downY = event.y
                lastX = event.x
                lastY = event.y
                downTimeMs = event.eventTime
                movedBeyondSlop = false
                longPressTriggered = false
                twoFingerActive = false
                twoFingerMoved = false
                scrollAccumX = 0f
                scrollAccumY = 0f

                // Double-tap-and-hold initiates drag (for window moving/resizing & text selection)
                trackpadDragging = (event.eventTime - lastTapUpTimeMs) < 260L
                if (trackpadDragging) {
                    displayBridge.sendPointer(cursorX.toInt(), cursorY.toInt(), BTN_LEFT)
                } else {
                    val lp = Runnable {
                        if (!movedBeyondSlop && !twoFingerActive) {
                            longPressTriggered = true
                            displayBridge.sendPointer(cursorX.toInt(), cursorY.toInt(), BTN_RIGHT)
                            displayBridge.sendPointer(cursorX.toInt(), cursorY.toInt(), 0)
                        }
                    }
                    pendingLongPress = lp
                    handler.postDelayed(lp, getLongPressMs().toLong())
                }
            }

            MotionEvent.ACTION_POINTER_DOWN -> {
                cancelLongPress()
                if (event.pointerCount == 2) {
                    twoFingerActive = true
                    twoFingerMoved = false
                    twoFingerStartX = (event.getX(0) + event.getX(1)) * 0.5f
                    twoFingerStartY = (event.getY(0) + event.getY(1)) * 0.5f
                    lastX = twoFingerStartX
                    lastY = twoFingerStartY
                }
            }

            MotionEvent.ACTION_MOVE -> {
                if (twoFingerActive && event.pointerCount >= 2) {
                    val midX = (event.getX(0) + event.getX(1)) * 0.5f
                    val midY = (event.getY(0) + event.getY(1)) * 0.5f
                    val dxPix = midX - lastX
                    val dyPix = midY - lastY
                    lastX = midX
                    lastY = midY
                    if (hypot((midX - twoFingerStartX).toDouble(), (midY - twoFingerStartY).toDouble()) > slopPx) {
                        twoFingerMoved = true
                    }
                    processTwoFingerScroll(dxPix, dyPix)
                } else if (!twoFingerActive && !longPressTriggered) {
                    val dxPix = event.x - lastX
                    val dyPix = event.y - lastY
                    lastX = event.x
                    lastY = event.y
                    if (hypot((event.x - downX).toDouble(), (event.y - downY).toDouble()) > slopPx) {
                        movedBeyondSlop = true
                        cancelLongPress()
                    }
                    cursorX = (cursorX + dxPix * sens).coerceIn(0f, (desktopW - 1).toFloat())
                    cursorY = (cursorY + dyPix * sens).coerceIn(0f, (desktopH - 1).toFloat())
                    val mask = if (trackpadDragging) BTN_LEFT else 0
                    displayBridge.sendPointer(cursorX.toInt(), cursorY.toInt(), mask)
                }
            }

            MotionEvent.ACTION_POINTER_UP -> {
                if (twoFingerActive && !twoFingerMoved && event.pointerCount == 2) {
                    displayBridge.sendPointer(cursorX.toInt(), cursorY.toInt(), BTN_RIGHT)
                    displayBridge.sendPointer(cursorX.toInt(), cursorY.toInt(), 0)
                    twoFingerMoved = true
                }
            }

            MotionEvent.ACTION_UP, MotionEvent.ACTION_CANCEL -> {
                cancelLongPress()
                if (trackpadDragging) {
                    displayBridge.sendPointer(cursorX.toInt(), cursorY.toInt(), 0)
                    trackpadDragging = false
                } else if (event.actionMasked==MotionEvent.ACTION_UP && !twoFingerActive && !movedBeyondSlop && !longPressTriggered &&
                    (event.eventTime - downTimeMs) < 300L
                ) {
                    displayBridge.sendPointer(cursorX.toInt(), cursorY.toInt(), BTN_LEFT)
                    displayBridge.sendPointer(cursorX.toInt(), cursorY.toInt(), 0)
                    lastTapUpTimeMs = event.eventTime
                }
                twoFingerActive = false
            }
        }
        return true
    }

    private fun processTwoFingerScroll(dxPix: Float, dyPix: Float) {
        val stepPx = (36f / getSensitivity()).coerceIn(14f, 80f)
        scrollAccumY += dyPix
        scrollAccumX += dxPix

        val x = cursorX.toInt()
        val y = cursorY.toInt()
        while (abs(scrollAccumY) >= stepPx) {
            if (scrollAccumY > 0f) {
                sendWheel(x, y, BTN_WHEEL_UP)
                scrollAccumY -= stepPx
            } else {
                sendWheel(x, y, BTN_WHEEL_DOWN)
                scrollAccumY += stepPx
            }
        }
        while (abs(scrollAccumX) >= stepPx) {
            if (scrollAccumX > 0f) {
                sendWheel(x, y, BTN_WHEEL_LEFT)
                scrollAccumX -= stepPx
            } else {
                sendWheel(x, y, BTN_WHEEL_RIGHT)
                scrollAccumX += stepPx
            }
        }
    }

    private fun sendWheel(x: Int, y: Int, buttonMask: Int) {
        displayBridge.sendPointer(x, y, buttonMask)
        displayBridge.sendPointer(x, y, 0)
    }

    private fun mapToDesktop(view: View, vx: Float, vy: Float, desktopW: Int, desktopH: Int): Pair<Int, Int> {
        val nx = (vx / view.width.coerceAtLeast(1)).coerceIn(0f, 1f)
        val ny = (vy / view.height.coerceAtLeast(1)).coerceIn(0f, 1f)
        return (nx * (desktopW - 1)).toInt() to (ny * (desktopH - 1)).toInt()
    }

    private fun isPhysicalMouse(event: MotionEvent): Boolean {
        val tool = if (event.pointerCount > 0) event.getToolType(0) else MotionEvent.TOOL_TYPE_UNKNOWN
        return tool == MotionEvent.TOOL_TYPE_MOUSE ||
            event.isFromSource(InputDevice.SOURCE_MOUSE)
    }

    private fun mapMouseButtons(buttonState: Int): Int {
        var mask = 0
        if ((buttonState and MotionEvent.BUTTON_PRIMARY) != 0) mask = mask or BTN_LEFT
        if ((buttonState and MotionEvent.BUTTON_TERTIARY) != 0) mask = mask or BTN_MIDDLE
        if ((buttonState and MotionEvent.BUTTON_SECONDARY) != 0) mask = mask or BTN_RIGHT
        return mask
    }

    private fun cancelLongPress() {
        pendingLongPress?.let { handler.removeCallbacks(it) }
        pendingLongPress = null
    }

    companion object {
        const val BTN_LEFT = 1 shl 0
        const val BTN_MIDDLE = 1 shl 1
        const val BTN_RIGHT = 1 shl 2
        const val BTN_WHEEL_UP = 1 shl 3
        const val BTN_WHEEL_DOWN = 1 shl 4
        const val BTN_WHEEL_LEFT = 1 shl 5
        const val BTN_WHEEL_RIGHT = 1 shl 6
    }
}
