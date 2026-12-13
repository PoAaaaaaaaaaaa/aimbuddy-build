package com.aimbuddy

import org.junit.Assert.*
import org.junit.Test

class ThermalPolicyTest {
    @Test fun severityRisesImmediatelyWithoutLoweringTheFrameTarget() {
        val p = ThermalPolicy()
        assertEquals(ThermalPolicy.Tier.LEAN, p.update(0, 1, null, null))
        assertEquals(ThermalPolicy.Tier.HOT, p.update(1, 2, null, null))
        assertEquals(ThermalPolicy.Tier.PROTECT, p.update(2, 3, null, null))
        assertEquals(ThermalPolicy.Tier.PROTECT, p.update(3, 6, null, null))
    }
    @Test fun forecastsAndBatteryEnterProtectionBeforeAnEmergency() {
        assertEquals(ThermalPolicy.Tier.LEAN, ThermalPolicy().update(0, 0, .72f, 30f))
        assertEquals(ThermalPolicy.Tier.HOT, ThermalPolicy().update(0, 0, .86f, 30f))
        assertEquals(ThermalPolicy.Tier.PROTECT, ThermalPolicy().update(0, 0, 1.1f, 30f))
        assertEquals(ThermalPolicy.Tier.HOT, ThermalPolicy().update(0, 0, null, 42.5f))
        assertEquals(ThermalPolicy.Tier.PROTECT, ThermalPolicy().update(0, 0, null, 46f))
    }
    @Test fun cooldownNeedsThirtySecondsPerTier() {
        val p = ThermalPolicy()
        p.update(0, 3, null, 46f)
        assertEquals(ThermalPolicy.Tier.PROTECT, p.update(1, 0, .2f, 32f))
        assertEquals(ThermalPolicy.Tier.PROTECT, p.update(30_000, 0, .2f, 32f))
        assertEquals(ThermalPolicy.Tier.HOT, p.update(30_001, 0, .2f, 32f))
        p.update(30_002, 0, .2f, 32f)
        assertEquals(ThermalPolicy.Tier.LEAN, p.update(60_002, 0, .2f, 32f))
        p.update(60_003, 0, .2f, 32f)
        assertEquals(ThermalPolicy.Tier.NORMAL, p.update(90_003, 0, .2f, 32f))
    }
    @Test fun unknownAndInvalidReadingsCannotPretendThePhoneCooled() {
        val p = ThermalPolicy()
        p.update(0, 3, null, null)
        assertEquals(ThermalPolicy.Tier.PROTECT, p.update(100_000, null, Float.NaN, 500f))
        assertEquals(ThermalPolicy.Tier.PROTECT, p.update(200_000, null, Float.POSITIVE_INFINITY, null))
    }
    @Test fun hysteresisAvoidsChatterAtTheThreshold() {
        val p = ThermalPolicy()
        p.update(0, 0, .72f, 39f)
        p.update(1, 0, .61f, 38f)
        assertEquals(ThermalPolicy.Tier.LEAN, p.update(50_000, 0, .61f, 38f))
        p.update(50_001, 0, .5f, 36f)
        assertEquals(ThermalPolicy.Tier.NORMAL, p.update(80_001, 0, .5f, 36f))
    }
    @Test fun captureGateKeepsJittered120AndCapsFasterSources() {
        val steady = CaptureAdmission()
        repeat(1200) { i ->
            assertTrue(steady.accept(1_000_000_000L + i * CaptureAdmission.PERIOD_NS + (i % 3 - 1) * 80_000))
        }
        for (rate in listOf(165, 240)) {
            val gate = CaptureAdmission()
            val kept = (0 until rate * 10).count { gate.accept(1_000_000_000L + it * (1_000_000_000L / rate)) }
            assertTrue("$rate Hz admitted $kept", kept in 1199..1201)
        }
    }
    @Test fun slowOrRestartedCaptureRecoversWithoutReplayingOldFrames() {
        val gate = CaptureAdmission()
        repeat(100) { assertTrue(gate.accept(1_000_000_000L + it * 33_333_333L)) }
        assertFalse(gate.accept(1_000_000_000L))
        assertTrue(gate.accept(10_000_000_000L))
        assertFalse(gate.accept(10_000_000_000L))
    }
}
