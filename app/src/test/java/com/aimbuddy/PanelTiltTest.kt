package com.aimbuddy

import android.view.Surface
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test

class PanelTiltTest {
    @Test fun uprightInAllDisplayRotations() {
        assertEquals(PanelAngles(), PanelAngles.fromUp(0f, 1f, 0f, Surface.ROTATION_0))
        assertEquals(PanelAngles(), PanelAngles.fromUp(1f, 0f, 0f, Surface.ROTATION_90))
        assertEquals(PanelAngles(), PanelAngles.fromUp(0f, -1f, 0f, Surface.ROTATION_180))
        assertEquals(PanelAngles(), PanelAngles.fromUp(-1f, 0f, 0f, Surface.ROTATION_270))
    }

    @Test fun sameRollInLandscapeAndPortrait() {
        val right = PanelAngles.fromUp(-0.5f, 0.866f, 0f, 0)
        assertEquals(27f, right.roll, 0.01f)
        assertEquals(right, PanelAngles.fromUp(0.866f, 0.5f, 0f, Surface.ROTATION_90))
        assertEquals(right, PanelAngles.fromUp(-0.866f, -0.5f, 0f, Surface.ROTATION_270))
        assertEquals(-right.roll, PanelAngles.fromUp(0.5f, 0.866f, 0f, 0).roll, 0.01f)
    }

    @Test fun independentPitchAndFaceUpStability() {
        assertTrue(PanelAngles.fromUp(0f, 1f, 1f, 0).pitch > 0f)
        assertTrue(PanelAngles.fromUp(0f, 1f, -1f, 0).pitch < 0f)
        assertEquals(0f, PanelAngles.fromUp(0.01f, 0.01f, 1f, 0).roll, 0f)
    }

    @Test fun rejectsNoiseAndInvalidSamples() {
        assertEquals(PanelAngles(), PanelAngles.fromUp(0.02f, 1f, 0.02f, 0))
        assertEquals(PanelAngles(), PanelAngles.fromUp(Float.NaN, 1f, 0f, 0))
        assertEquals(PanelAngles(), PanelAngles.fromUp(0f, 0f, 0f, 0))
    }
}
