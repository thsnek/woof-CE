package dev.velqios.desktop.input

import android.view.KeyEvent

/**
 * Translates Android KeyEvent keycodes and Unicode codepoints into standard X11 KeySyms.
 */
object KeysymMapper {
    const val XK_BACKSPACE = 0xFF08
    const val XK_TAB = 0xFF09
    const val XK_RETURN = 0xFF0D
    const val XK_ESCAPE = 0xFF1B
    const val XK_DELETE = 0xFFFF
    const val XK_HOME = 0xFF50
    const val XK_LEFT = 0xFF51
    const val XK_UP = 0xFF52
    const val XK_RIGHT = 0xFF53
    const val XK_DOWN = 0xFF54
    const val XK_PAGE_UP = 0xFF55
    const val XK_PAGE_DOWN = 0xFF56
    const val XK_END = 0xFF57
    const val XK_INSERT = 0xFF63
    const val XK_SHIFT_L = 0xFFE1
    const val XK_CONTROL_L = 0xFFE3
    const val XK_ALT_L = 0xFFE9
    const val XK_SUPER_L = 0xFFEB

    fun mapKeyCode(keyCode: Int, unicodeChar: Int = 0): Int {
        return when (keyCode) {
            KeyEvent.KEYCODE_DEL -> XK_BACKSPACE
            KeyEvent.KEYCODE_FORWARD_DEL -> XK_DELETE
            KeyEvent.KEYCODE_TAB -> XK_TAB
            KeyEvent.KEYCODE_ENTER, KeyEvent.KEYCODE_NUMPAD_ENTER -> XK_RETURN
            KeyEvent.KEYCODE_ESCAPE -> XK_ESCAPE
            KeyEvent.KEYCODE_DPAD_LEFT -> XK_LEFT
            KeyEvent.KEYCODE_DPAD_UP -> XK_UP
            KeyEvent.KEYCODE_DPAD_RIGHT -> XK_RIGHT
            KeyEvent.KEYCODE_DPAD_DOWN -> XK_DOWN
            KeyEvent.KEYCODE_MOVE_HOME -> XK_HOME
            KeyEvent.KEYCODE_MOVE_END -> XK_END
            KeyEvent.KEYCODE_PAGE_UP -> XK_PAGE_UP
            KeyEvent.KEYCODE_PAGE_DOWN -> XK_PAGE_DOWN
            KeyEvent.KEYCODE_INSERT -> XK_INSERT
            KeyEvent.KEYCODE_SHIFT_LEFT -> XK_SHIFT_L
            KeyEvent.KEYCODE_SHIFT_RIGHT -> 0xFFE2
            KeyEvent.KEYCODE_CTRL_LEFT -> XK_CONTROL_L
            KeyEvent.KEYCODE_CTRL_RIGHT -> 0xFFE4
            KeyEvent.KEYCODE_ALT_LEFT -> XK_ALT_L
            KeyEvent.KEYCODE_ALT_RIGHT -> 0xFFEA
            KeyEvent.KEYCODE_META_LEFT -> XK_SUPER_L
            KeyEvent.KEYCODE_META_RIGHT -> 0xFFEC
            KeyEvent.KEYCODE_F1 -> 0xFFBE
            KeyEvent.KEYCODE_F2 -> 0xFFBF
            KeyEvent.KEYCODE_F3 -> 0xFFC0
            KeyEvent.KEYCODE_F4 -> 0xFFC1
            KeyEvent.KEYCODE_F5 -> 0xFFC2
            KeyEvent.KEYCODE_F6 -> 0xFFC3
            KeyEvent.KEYCODE_F7 -> 0xFFC4
            KeyEvent.KEYCODE_F8 -> 0xFFC5
            KeyEvent.KEYCODE_F9 -> 0xFFC6
            KeyEvent.KEYCODE_F10 -> 0xFFC7
            KeyEvent.KEYCODE_F11 -> 0xFFC8
            KeyEvent.KEYCODE_F12 -> 0xFFC9
            KeyEvent.KEYCODE_SPACE -> 0x0020
            else -> {
                if (unicodeChar in 0x20..0x7E || unicodeChar in 0xA0..0xFF) {
                    unicodeChar
                } else if (unicodeChar > 0xFF) {
                    0x01000000 or unicodeChar
                } else {
                    // Fallback ASCII for unmodified ctrl+letter shortcuts (e.g., Ctrl+C)
                    if (keyCode in KeyEvent.KEYCODE_A..KeyEvent.KEYCODE_Z) {
                        'a'.code + (keyCode - KeyEvent.KEYCODE_A)
                    } else if (keyCode in KeyEvent.KEYCODE_0..KeyEvent.KEYCODE_9) {
                        '0'.code + (keyCode - KeyEvent.KEYCODE_0)
                    } else {
                        0
                    }
                }
            }
        }
    }

    fun unicodeToKeysym(codepoint: Int): Int = when {
        codepoint == '\n'.code -> XK_RETURN
        codepoint == '\t'.code -> XK_TAB
        codepoint in 0x20..0x7E || codepoint in 0xA0..0xFF -> codepoint
        codepoint > 0xFF -> 0x01000000 or codepoint
        else -> 0
    }
}
