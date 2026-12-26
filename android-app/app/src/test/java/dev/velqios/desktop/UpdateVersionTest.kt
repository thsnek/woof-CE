package dev.velqios.desktop
import dev.velqios.desktop.runtime.newerVersion
import org.junit.Test
import org.junit.Assert.*
class UpdateVersionTest {
    @Test fun portraitAndKeyboard() {
        for ((w,h) in listOf(496 to 1102,582 to 1206,496 to 510,1206 to 582)) {
            val (x,y) = dev.velqios.desktop.data.scaledViewport(w,h,1.4f)
            assertTrue(x>=640 && y>=420 && x%2==0 && y%2==0)
            assertEquals(w.toDouble()/h,x.toDouble()/y,0.01)
        }
    }
    @Test fun versionOrdering() {
        assertTrue(newerVersion("0.2.10","0.2.9"))
        assertTrue(newerVersion("0.2.2",""))
        assertFalse(newerVersion("0.2.2","0.2.2"))
        assertFalse(newerVersion("0.2.2","0.3.0"))
        assertFalse(newerVersion("0.2.2","unknown"))
    }
}
