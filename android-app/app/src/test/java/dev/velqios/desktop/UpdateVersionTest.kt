package dev.velqios.desktop

import dev.velqios.desktop.data.computeImePanY
import dev.velqios.desktop.data.desktopDivisor
import dev.velqios.desktop.data.scaledViewport
import dev.velqios.desktop.runtime.newerVersion
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

class UpdateVersionTest {
    @Test
    fun phoneHomeScreenProportionsAndExactAspectRatio() {
        // Original pre-regression proportions: 1080x2400 @ 2.625 -> divisor 1.85 -> ~582x1296
        assertEquals(1.85f, desktopDivisor(2.625f, true, 100), 0.001f)
        assertEquals(2.15f, desktopDivisor(3.5f, true, 100), 0.001f)
        assertEquals(1.0f, desktopDivisor(1.0f, true, 100), 0.001f)
        val (pw, ph) = scaledViewport(1080, 2400, desktopDivisor(2.625f, true, 100))
        assertTrue("Portrait width $pw should keep original proportions (570..595)", pw in 570..595)
        assertTrue("Portrait height $ph should be even", ph % 2 == 0)
        assertEquals(1080.0 / 2400.0, pw.toDouble() / ph.toDouble(), 0.01)

        val (lw, lh) = scaledViewport(2400, 1080, desktopDivisor(2.625f, true, 100))
        assertEquals(ph, lw)
        assertEquals(pw, lh)
        assertEquals(2400.0 / 1080.0, lw.toDouble() / lh.toDouble(), 0.01)
    }

    @Test
    fun imeOpenAndClosePansWithoutResizingAndRestoresToZero() {
        // Keyboard closed -> zero pan
        assertEquals(0f, computeImePanY(2400, 0, 0, 2100f), 0.01f)
        // Touch in top half while keyboard is open -> no pan needed
        assertEquals(0f, computeImePanY(2400, 820, 120, 400f), 0.01f)
        // Touch in bottom text field covered by keyboard -> pans up into visible zone
        val pan = computeImePanY(2400, 820, 120, 2000f)
        assertTrue("Expected positive pan when bottom text field is occluded, got $pan", pan > 400f && pan <= 820f)
        // Repeated open/close cycles restore exact 0f pan immediately when IME closes
        assertEquals(0f, computeImePanY(2400, 0, 120, 2000f), 0.01f)
    }

    @Test
    fun versionOrdering() {
        assertTrue(newerVersion("0.2.10", "0.2.9"))
        assertTrue(newerVersion("0.2.3", "0.2.1"))
        assertTrue(newerVersion("0.2.3", ""))
        assertFalse(newerVersion("0.2.3", "0.2.3"))
        assertFalse(newerVersion("0.2.3", "0.3.0"))
        assertFalse(newerVersion("0.2.3", "unknown"))
    }
}
