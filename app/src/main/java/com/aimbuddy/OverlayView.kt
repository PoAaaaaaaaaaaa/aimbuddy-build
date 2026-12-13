package com.aimbuddy

import android.content.Context
import android.content.res.Resources
import android.graphics.Bitmap
import android.graphics.BitmapFactory
import android.opengl.GLES30
import android.opengl.GLUtils
import android.graphics.SurfaceTexture
import android.opengl.EGL14
import android.opengl.EGLConfig
import android.opengl.EGLContext
import android.opengl.EGLDisplay
import android.opengl.EGLExt
import android.opengl.EGLSurface
import android.util.Log
import android.view.MotionEvent
import android.view.TextureView
import java.util.concurrent.ConcurrentLinkedQueue
import java.util.concurrent.Executors

/**
 * The overlay's drawing surface: a view in which native code draws the targets and the settings
 * menu with ImGui, using OpenGL on a thread of its own.
 *
 * It is a TextureView and not a SurfaceView on purpose. From Android 12 the system drops every
 * touch that passes through another app's overlay when the overlay is more opaque than 0.8, and it
 * judges a SurfaceView by a rule that ignores how transparent its pixels are: a SurfaceView is a
 * layer of its own, and any such layer above an app blocks that app's touches. A TextureView is
 * drawn into the window's own layer, so the window's alpha is what counts (see OverlayController),
 * and the touches reach the game.
 *
 * The window that holds it lets touches through, except while the menu is open. Touches that arrive
 * then are handed to ImGui on the render thread, the only thread ImGui may be used from.
 */
class OverlayView(
    context: Context,
    private val onFirstFrame: (OverlayView) -> Unit,
) : TextureView(context), TextureView.SurfaceTextureListener {

    var hasFrame: Boolean = false
        private set
    private var renderer: RenderThread? = null
    private val tilt = PanelTilt(this)
    private var panelActive = false

    fun setPanelActive(active: Boolean) {
        if (active == panelActive) return
        panelActive = active
        if (active) tilt.start() else tilt.stop()
    }
    private val location = IntArray(2)   // where the view sits on the screen, read again on every layout

    init {
        isOpaque = false
        surfaceTextureListener = this
    }

    override fun onSurfaceTextureAvailable(surface: SurfaceTexture, width: Int, height: Int) {
        hasFrame = false
        Log.i(TAG, "Surface available: ${width}x$height")
        renderer = RenderThread(surface, width, height, resources, tilt)
            .also { it.start() }
    }

    override fun onSurfaceTextureSizeChanged(surface: SurfaceTexture, width: Int, height: Int) {
        Log.i(TAG, "Surface resized: ${width}x$height")
        renderer?.post { OverlayNative.resize(width, height) }
    }

    /**
     * The surface is going away. The render thread is told to stop and ends on its own; returning
     * true lets the view release the surface, which also frees a thread that is waiting for it.
     */
    override fun onSurfaceTextureDestroyed(surface: SurfaceTexture): Boolean {
        Log.i(TAG, "Surface destroyed")
        setPanelActive(false)
        renderer?.quit()
        renderer = null
        hasFrame = false
        return true
    }

    override fun onSurfaceTextureUpdated(surface: SurfaceTexture) {
        if (!hasFrame && renderer != null && surfaceTexture === surface) {
            hasFrame = true
            onFirstFrame(this)
        }
    }

    /**
     * The overlay window can start a few pixels in from the display corner (a display cutout) or
     * end before its edge (a navigation bar), and both change at runtime. The detector and the
     * aim logic use display pixels, so the native side needs the window's offset to draw in the
     * right place.
     */
    override fun onLayout(changed: Boolean, left: Int, top: Int, right: Int, bottom: Int) {
        super.onLayout(changed, left, top, right, bottom)
        getLocationOnScreen(location)
        OverlayNative.setOrigin(location[0], location[1])
    }

    override fun onTouchEvent(event: MotionEvent): Boolean {
        if (!OverlayNative.wantsTouches()) {
            return false
        }
        val action = when (event.actionMasked) {
            MotionEvent.ACTION_DOWN -> 0
            MotionEvent.ACTION_UP -> 1
            MotionEvent.ACTION_MOVE -> 2
            // The system took the gesture back (another window, a system gesture): not a lift, so nothing is clicked.
            MotionEvent.ACTION_CANCEL -> 3
            else -> return true
        }
        val x = event.x
        val y = event.y
        renderer?.post { OverlayNative.touch(action, x, y) }
        return true
    }

    private companion object {
        const val TAG = "OverlayView"
    }
}

/**
 * Draws the overlay: makes an OpenGL context for the view's surface, then draws frames until told
 * to quit or until the surface is gone. Everything that touches ImGui runs on this thread.
 */
private class RenderThread(
    private val texture: SurfaceTexture,
    private val width: Int,
    private val height: Int,
    private val resources: Resources,
    private val tilt: PanelTilt,
) : Thread("aimbuddy-overlay-gl") {

    private val tasks = ConcurrentLinkedQueue<Runnable>()
    private val imageDecoder = Executors.newSingleThreadExecutor { r -> Thread(r, "poa-wallpaper-decode") }
    private val imageLock = Any()
    private var decodedImage: Pair<Int, Bitmap?>? = null
    private var imagePending = false // GL thread only, at most one decoded bitmap in flight

    @Volatile
    private var quitting = false

    /** Runs `task` on the render thread before the next frame. */
    fun post(task: Runnable) {
        tasks.add(task)
    }

    fun quit() {
        quitting = true
    }

    override fun run() {
        // A quick hide/show can create the next TextureView before the old thread has detached.
        // ImGui and its native GL backend belong to one render session at a time.
        synchronized(renderLock) {
            if (!quitting) render()
        }
    }

    // ImGui blends straight alpha. Decode separately so the ImageView keeps its premultiplied bitmap.
    private val panelNames = arrayOf(
        "overlay_background.jpg", "panel_image_1.jpg", "panel_image_2.jpg",
        "panel_image_3.jpg", "panel_image_4.jpg", "panel_image_5.jpg", "panel_image_6.jpg",
    )

    private fun updatePanelImages(textures: IntArray, attempted: BooleanArray) {
        // Packed native hint: selected index in low byte, gallery requested in bit 8.
        val demand = OverlayNative.panelImageDemand()
        val selected = (demand and 0xff).coerceIn(0, panelNames.lastIndex)
        val gallery = demand and 0x100 != 0
        for (i in textures.indices) {
            if (i != selected && !gallery && textures[i] != 0) {
                GLES30.glDeleteTextures(1, textures, i)
                textures[i] = 0
                attempted[i] = false
                OverlayNative.setPanelImage(i, 0)
            }
        }
        val decoded = synchronized(imageLock) { decodedImage.also { decodedImage = null } }
        if (decoded != null) {
            imagePending = false
            val (index, bitmap) = decoded
            if (index == selected || gallery) {
                if (bitmap != null) {
                    runCatching { uploadPanelImage(textures, index, bitmap) }
                        .onFailure { Log.w(TAG, "Wallpaper upload failed: ${it.message}") }
                    OverlayNative.setPanelImage(index, textures[index])
                }
            } else {
                bitmap?.recycle()
                attempted[index] = false
            }
        }
        if (imagePending) return
        val index = if (!attempted[selected]) selected else
            if (gallery) attempted.indexOfFirst { !it } else -1
        if (index < 0) return
        attempted[index] = true
        imagePending = true
        imageDecoder.execute {
            val bitmap = decodePanelImage(panelNames[index])
            synchronized(imageLock) {
                if (quitting) bitmap?.recycle() else decodedImage = index to bitmap
            }
        }
    }

    private fun decodePanelImage(name: String): Bitmap? = runCatching {
            resources.assets.open("panel_gallery/$name").use { stream ->
                BitmapFactory.decodeStream(stream, null,
                    BitmapFactory.Options().apply { inPremultiplied = false; inScaled = false })
            }
        }.getOrNull()

    private fun uploadPanelImage(textures: IntArray, index: Int, bitmap: Bitmap) {
        val target = GLES30.GL_TEXTURE_2D
        try {
            GLES30.glGenTextures(1, textures, index)
            GLES30.glBindTexture(target, textures[index])
            GLES30.glTexParameteri(target, GLES30.GL_TEXTURE_MIN_FILTER, GLES30.GL_LINEAR_MIPMAP_LINEAR)
            GLES30.glTexParameteri(target, GLES30.GL_TEXTURE_MAG_FILTER, GLES30.GL_LINEAR)
            GLUtils.texImage2D(target, 0, bitmap, 0)
            GLES30.glGenerateMipmap(target)
        } finally {
            GLES30.glBindTexture(target, 0)
            bitmap.recycle()
        }
    }

    private fun render() {
        val panelTextures = IntArray(7)
        val attempted = BooleanArray(7)
        var imageCheckAt = 0L
        var egl: EglSession? = null
        try {
            egl = EglSession(texture)
            // Decode the initial wallpaper before the frame clock starts. Later decodes
            // run off-thread, never as a JPEG decode in the 8.33 ms drawing budget.
            val initial = (OverlayNative.panelImageDemand() and 0xff).coerceIn(0, 6)
            attempted[initial] = true
            decodePanelImage(panelNames[initial])?.let { uploadPanelImage(panelTextures, initial, it) }
            OverlayNative.attach(resources.assets, width, height, resources.displayMetrics.density,
                IntArray(panelTextures.size) { panelTextures[it] })
            while (!quitting) {
                while (true) {
                    (tasks.poll() ?: break).run()
                }
                val now = System.nanoTime()
                if (now >= imageCheckAt) {
                    updatePanelImages(panelTextures, attempted)
                    imageCheckAt = now + 250_000_000L
                }
                val pose = tilt.angles
                if (OverlayNative.drawFrame(pose.roll, pose.pitch)) {
                    if (!egl.swap()) {
                        Log.i(TAG, "The surface is gone; the renderer stops")
                        break
                    }
                    OverlayNative.frameSubmitted()
                }
            }
        } catch (e: Throwable) {
            Log.e(TAG, "The overlay's renderer stopped: ${e.message}", e)
        } finally {
            synchronized(imageLock) {
                quitting = true
                decodedImage?.second?.recycle()
                decodedImage = null
            }
            imageDecoder.shutdownNow()
            // Native objects belong to the OpenGL context, so they are freed before it is.
            runCatching { OverlayNative.detach() }
            if (panelTextures.any { it != 0 }) GLES30.glDeleteTextures(panelTextures.size, panelTextures, 0)
            egl?.release()
            Log.i(TAG, "Renderer ended")
        }
    }

    private companion object {
        const val TAG = "OverlayRender"
        val renderLock = Any()
    }
}

/** An OpenGL ES 3 context that draws into a SurfaceTexture. Made, used and released by one thread. */
private class EglSession(texture: SurfaceTexture) {
    private val display: EGLDisplay = EGL14.eglGetDisplay(EGL14.EGL_DEFAULT_DISPLAY)
    private val context: EGLContext
    private val surface: EGLSurface

    init {
        check(display != EGL14.EGL_NO_DISPLAY) { "No EGL display" }
        val version = IntArray(2)
        check(EGL14.eglInitialize(display, version, 0, version, 1)) { "eglInitialize failed" }

        var madeContext: EGLContext = EGL14.EGL_NO_CONTEXT
        var madeSurface: EGLSurface = EGL14.EGL_NO_SURFACE
        try {
            val attributes = intArrayOf(
                EGL14.EGL_RENDERABLE_TYPE, EGLExt.EGL_OPENGL_ES3_BIT_KHR,
                EGL14.EGL_SURFACE_TYPE, EGL14.EGL_WINDOW_BIT,
                EGL14.EGL_RED_SIZE, 8,
                EGL14.EGL_GREEN_SIZE, 8,
                EGL14.EGL_BLUE_SIZE, 8,
                EGL14.EGL_ALPHA_SIZE, 8,   // the overlay is see-through, so the surface needs alpha
                EGL14.EGL_NONE,
            )
            val configs = arrayOfNulls<EGLConfig>(1)
            val count = IntArray(1)
            check(EGL14.eglChooseConfig(display, attributes, 0, configs, 0, 1, count, 0) && count[0] > 0) {
                "No OpenGL ES 3 configuration with alpha"
            }
            val config = checkNotNull(configs[0])

            val contextAttributes = intArrayOf(EGL14.EGL_CONTEXT_CLIENT_VERSION, 3, EGL14.EGL_NONE)
            madeContext = EGL14.eglCreateContext(display, config, EGL14.EGL_NO_CONTEXT, contextAttributes, 0)
            check(madeContext != EGL14.EGL_NO_CONTEXT) { "eglCreateContext failed" }
            madeSurface = EGL14.eglCreateWindowSurface(display, config, texture, intArrayOf(EGL14.EGL_NONE), 0)
            check(madeSurface != EGL14.EGL_NO_SURFACE) { "eglCreateWindowSurface failed" }
            check(EGL14.eglMakeCurrent(display, madeSurface, madeSurface, madeContext)) { "eglMakeCurrent failed" }
        } catch (e: RuntimeException) {
            // release() is only reached with a whole session, so what was made before the failure is let go here.
            if (madeSurface != EGL14.EGL_NO_SURFACE) EGL14.eglDestroySurface(display, madeSurface)
            if (madeContext != EGL14.EGL_NO_CONTEXT) EGL14.eglDestroyContext(display, madeContext)
            EGL14.eglTerminate(display)
            throw e
        }
        context = madeContext
        surface = madeSurface
        // The frame rate is set by the drawing code, not by waiting on the display.
        EGL14.eglSwapInterval(display, 0)
    }

    /** Shows the frame just drawn. Returns false when the surface can no longer be drawn to. */
    fun swap(): Boolean = EGL14.eglSwapBuffers(display, surface)

    fun release() {
        EGL14.eglMakeCurrent(display, EGL14.EGL_NO_SURFACE, EGL14.EGL_NO_SURFACE, EGL14.EGL_NO_CONTEXT)
        EGL14.eglDestroySurface(display, surface)
        EGL14.eglDestroyContext(display, context)
        EGL14.eglTerminate(display)
    }
}
