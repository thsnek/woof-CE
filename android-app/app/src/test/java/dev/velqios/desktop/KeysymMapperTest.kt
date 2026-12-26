package dev.velqios.desktop

import android.view.KeyEvent
import dev.velqios.desktop.input.KeysymMapper
import org.junit.Assert.assertEquals
import org.junit.Test

class KeysymMapperTest {
    @Test
    fun mapsNavigationAndModifierKeysToStandardX11Keysyms() {
        assertEquals(KeysymMapper.XK_ESCAPE, KeysymMapper.mapKeyCode(KeyEvent.KEYCODE_ESCAPE))
        assertEquals(KeysymMapper.XK_TAB, KeysymMapper.mapKeyCode(KeyEvent.KEYCODE_TAB))
        assertEquals(KeysymMapper.XK_RETURN, KeysymMapper.mapKeyCode(KeyEvent.KEYCODE_ENTER))
        assertEquals(KeysymMapper.XK_BACKSPACE, KeysymMapper.mapKeyCode(KeyEvent.KEYCODE_DEL))
        assertEquals(KeysymMapper.XK_LEFT, KeysymMapper.mapKeyCode(KeyEvent.KEYCODE_DPAD_LEFT))
        assertEquals(KeysymMapper.XK_CONTROL_L, KeysymMapper.mapKeyCode(KeyEvent.KEYCODE_CTRL_LEFT))
        assertEquals(KeysymMapper.XK_SUPER_L, KeysymMapper.mapKeyCode(KeyEvent.KEYCODE_META_LEFT))
    }

    @Test
    fun mapsAsciiAndUnicodeCodepoints() {
        assertEquals('A'.code, KeysymMapper.unicodeToKeysym('A'.code))
        assertEquals(KeysymMapper.XK_RETURN, KeysymMapper.unicodeToKeysym('\n'.code))
        // Romanian diacritic 'ă' (U+0103) -> X11 Unicode keysym 0x01000103
        assertEquals(0x01000103, KeysymMapper.unicodeToKeysym(0x0103))
    }
}
