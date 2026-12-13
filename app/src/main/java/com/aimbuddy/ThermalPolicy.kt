package com.aimbuddy

/** No Android dependencies: deterministic policy, shared by the monitor and local tests. */
internal class ThermalPolicy {
    enum class Tier { NORMAL, LEAN, HOT, PROTECT }
    var tier = Tier.NORMAL
        private set
    private var recoverySinceMs: Long? = null

    fun update(nowMs: Long, status: Int?, headroom: Float?, batteryC: Float?): Tier {
        val h = headroom?.takeIf { it.isFinite() && it >= 0f }
        val b = batteryC?.takeIf { it.isFinite() && it in -20f..80f }
        val requested = when {
            (status ?: -1) >= 3 || (h ?: -1f) >= 1f || (b ?: -1f) >= 45f -> Tier.PROTECT
            (status ?: -1) >= 2 || (h ?: -1f) >= .85f || (b ?: -1f) >= 42f -> Tier.HOT
            (status ?: -1) >= 1 || (h ?: -1f) >= .70f || (b ?: -1f) >= 39f -> Tier.LEAN
            status == null && h == null && b == null -> tier // Unknown is not a cool sample.
            else -> Tier.NORMAL
        }
        if (requested.ordinal >= tier.ordinal) {
            tier = requested
            recoverySinceMs = null
        } else {
            // Leave a margin below each entry threshold, and recover only one tier per 30 s.
            val coolEnough = when (tier) {
                Tier.PROTECT -> (status ?: 0) < 3 && (h ?: 0f) < .92f && (b ?: 0f) < 43f
                Tier.HOT -> (status ?: 0) < 2 && (h ?: 0f) < .77f && (b ?: 0f) < 40f
                Tier.LEAN -> (status ?: 0) == 0 && (h ?: 0f) < .60f && (b ?: 0f) < 37.5f
                Tier.NORMAL -> true
            }
            if (!coolEnough) recoverySinceMs = null
            else {
                val since = recoverySinceMs
                if (since == null || nowMs < since) recoverySinceMs = nowMs
                else if (nowMs - since >= 30_000L) {
                    tier = Tier.entries[tier.ordinal - 1]
                    recoverySinceMs = null
                }
            }
        }
        return tier
    }
}

/** Limit copies to 120 Hz without turning slightly early 120 Hz frames into a 60 Hz stream. */
internal class CaptureAdmission {
    private var nextNs = 0L
    private var lastNs = 0L
    fun accept(nowNs: Long): Boolean {
        if (nowNs <= 0 || (lastNs != 0L && nowNs <= lastNs)) return false
        if (nextNs != 0L && nowNs + PERIOD_NS / 16 < nextNs) return false
        nextNs = if (nextNs == 0L || nowNs - nextNs > PERIOD_NS) nowNs + PERIOD_NS else nextNs + PERIOD_NS
        lastNs = nowNs
        return true
    }
    companion object { const val PERIOD_NS = 1_000_000_000L / 120 }
}
