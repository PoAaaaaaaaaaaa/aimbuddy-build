package com.aimbuddy

import android.content.Context
import android.hardware.Sensor
import android.hardware.SensorEvent
import android.hardware.SensorEventListener
import android.hardware.SensorManager
import android.view.Surface
import android.view.View
import kotlin.math.abs
import kotlin.math.atan2
import kotlin.math.hypot

internal data class PanelAngles(val roll: Float = 0f, val pitch: Float = 0f) {
    companion object {
        // Android sensors use the natural device axes even when the display rotates.
        fun fromUp(x: Float, y: Float, z: Float, rotation: Int): PanelAngles {
            val right: Float
            val top: Float
            when (rotation) {
                Surface.ROTATION_90 -> { right = -y; top = x }
                Surface.ROTATION_180 -> { right = -x; top = -y }
                Surface.ROTATION_270 -> { right = y; top = -x }
                else -> { right = x; top = y }
            }
            val planar = hypot(right, top)
            val length = hypot(planar, z)
            if (!length.isFinite() || length < 0.5f) return PanelAngles()
            fun degrees(a: Float, b: Float): Float {
                val value = Math.toDegrees(atan2(a, b).toDouble()).toFloat()
                return value - value.coerceIn(-3f, 3f)
            }
            // Face up or upside down, gravity cannot give a stable left/right correction.
            val confidence = ((top / length - 0.12f) / 0.22f).coerceIn(0f, 1f)
            return PanelAngles(degrees(-right, top).coerceIn(-40f, 40f) * confidence,
                degrees(z, planar).coerceIn(-60f, 60f))
        }
    }
}

internal class PanelTilt(private val view: View) : SensorEventListener {
    private val manager = view.context.getSystemService(Context.SENSOR_SERVICE) as? SensorManager
    private val matrix = FloatArray(9)
    private var sensor: Sensor? = null
    /** Throttle noisy gravity samples without leaving visible low-rate staircase steps. */
    private var filtered = PanelAngles()
    private var seeded = false
    @Volatile var angles = PanelAngles()
        private set

    fun start() {
        filtered = PanelAngles()
        seeded = false
        val sm = manager ?: return
        for (type in intArrayOf(Sensor.TYPE_GAME_ROTATION_VECTOR, Sensor.TYPE_GRAVITY, Sensor.TYPE_ACCELEROMETER)) {
            val candidate = sm.getDefaultSensor(type) ?: continue
            if (runCatching { sm.registerListener(this, candidate, SensorManager.SENSOR_DELAY_GAME) }.getOrDefault(false)) {
                sensor = candidate
                break
            }
        }
    }

    fun stop() {
        if (sensor != null) manager?.unregisterListener(this)
        sensor = null
        angles = PanelAngles()
        filtered = PanelAngles()
        seeded = false
    }

    override fun onSensorChanged(event: SensorEvent) {
        if (event.sensor != sensor) return
        val rotation = view.display?.rotation ?: return
        val v = event.values
        // Game rotation vectors yield a device-to-world matrix; its third row is the device
        // up vector expressed in world coordinates (Android matrix is column-major).
        val next = if (event.sensor.type == Sensor.TYPE_GAME_ROTATION_VECTOR) {
            SensorManager.getRotationMatrixFromVector(matrix, v)
            PanelAngles.fromUp(matrix[6], matrix[7], matrix[8], rotation)
        } else PanelAngles.fromUp(v[0], v[1], v[2], rotation)
        val last = filtered
        // A small EMA plus a low dead band prevents sensor jitter from making the panel shiver or
        // step sideways; both axes receive identical filtering and retain their correct sign.
        filtered = if (!seeded) next.also { seeded = true } else PanelAngles(
            roll = last.roll + (next.roll - last.roll) * 0.22f,
            pitch = last.pitch + (next.pitch - last.pitch) * 0.22f,
        )
        if (abs(filtered.roll - angles.roll) > 0.15f || abs(filtered.pitch - angles.pitch) > 0.15f) angles = filtered
    }

    override fun onAccuracyChanged(sensor: Sensor?, accuracy: Int) = Unit
}
