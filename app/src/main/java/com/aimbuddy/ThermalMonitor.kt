package com.aimbuddy

import android.content.Context
import android.content.Intent
import android.content.IntentFilter
import android.os.BatteryManager
import android.os.Handler
import android.os.Looper
import android.os.PowerManager
import android.os.SystemClock
import android.util.Log

/** Read-only public Android thermal signals. Owns no wake lock, sysfs setting or system override. */
internal class ThermalMonitor(context: Context, private val onSample: (Sample) -> Unit) {
    data class Sample(val tier: ThermalPolicy.Tier, val status: Int, val batteryC: Float, val headroom: Float)
    private val context = context.applicationContext
    private val power = this.context.getSystemService(PowerManager::class.java)
    private val handler = Handler(Looper.getMainLooper())
    private val policy = ThermalPolicy()
    private var active = false
    private var registered = false
    private var status = -1
    private var batteryC = Float.NaN
    private var headroom = Float.NaN
    private val listener = PowerManager.OnThermalStatusChangedListener {
        if (active) {
            status = it
            publish() // Do not poll headroom here: Android rate-limits that API.
        }
    }
    private val poll = object : Runnable {
        override fun run() {
            if (!active) return
            status = runCatching { power?.currentThermalStatus ?: -1 }.getOrDefault(-1)
            headroom = runCatching { power?.getThermalHeadroom(10) ?: Float.NaN }.getOrDefault(Float.NaN)
            batteryC = runCatching {
                val intent = context.registerReceiver(null, IntentFilter(Intent.ACTION_BATTERY_CHANGED))
                val tenths = intent?.getIntExtra(BatteryManager.EXTRA_TEMPERATURE, Int.MIN_VALUE) ?: Int.MIN_VALUE
                (tenths / 10f).takeIf { it in -20f..80f } ?: Float.NaN
            }.getOrDefault(Float.NaN)
            publish()
            handler.postDelayed(this, POLL_MS)
        }
    }
    fun start() {
        if (active) return
        active = true
        registered = runCatching {
            power?.addThermalStatusListener(context.mainExecutor, listener)
            power != null
        }.onFailure { Log.w(TAG, "Thermal listener unavailable", it) }.getOrDefault(false)
        poll.run()
    }
    fun stop() {
        active = false
        handler.removeCallbacks(poll)
        if (registered) runCatching { power?.removeThermalStatusListener(listener) }
        registered = false
    }
    private fun publish() {
        val current = policy.update(SystemClock.elapsedRealtime(), status.takeIf { it in 0..6 },
            headroom, batteryC)
        onSample(Sample(current, status, batteryC, headroom))
    }
    private companion object {
        const val TAG = "PoaThermal"
        const val POLL_MS = 10_000L
    }
}