package org.openhamclock.hamclock

import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import android.content.IntentFilter
import android.graphics.Canvas
import android.graphics.Color
import android.graphics.ColorFilter
import android.graphics.Paint
import android.graphics.Path
import android.graphics.PixelFormat
import android.graphics.RectF
import android.graphics.drawable.Drawable
import android.os.BatteryManager
import android.view.View
import android.widget.ImageView
import android.widget.TextView
import androidx.core.content.ContextCompat
import kotlin.math.roundToInt

/**
 * Displays a compact battery icon and percentage overlay on battery-powered devices
 * while staying hidden on TVs and mains-only hardware.
 */
class BatteryIndicatorController(
    private val context: Context,
    private val isTvDevice: Boolean,
    private val container: View,
    private val iconView: ImageView,
    private val percentText: TextView
) {
    data class BatteryState(
        val percent: Int,
        val isCharging: Boolean
    )

    companion object {
        const val COLOR_NORMAL = 0xFFE0E0E0.toInt()
        const val COLOR_CHARGING = 0xFF66BB6A.toInt()
        const val COLOR_LOW = 0xFFFFB547.toInt()
        const val COLOR_CRITICAL = 0xFFFF5D6C.toInt()

        internal fun computeBatteryState(
            present: Boolean,
            level: Int,
            scale: Int,
            status: Int,
            plugged: Int
        ): BatteryState? {
            if (!present || level < 0 || scale <= 0) return null
            val percent = ((level * 100f) / scale.toFloat()).roundToInt().coerceIn(0, 100)
            val isCharging = plugged > 0 ||
                status == BatteryManager.BATTERY_STATUS_CHARGING ||
                status == BatteryManager.BATTERY_STATUS_FULL
            return BatteryState(percent = percent, isCharging = isCharging)
        }

        internal fun extractBatteryState(intent: Intent?): BatteryState? {
            if (intent == null) return null
            val present = intent.getBooleanExtra(BatteryManager.EXTRA_PRESENT, false)
            val level = intent.getIntExtra(BatteryManager.EXTRA_LEVEL, -1)
            val scale = intent.getIntExtra(BatteryManager.EXTRA_SCALE, -1)
            val status = intent.getIntExtra(BatteryManager.EXTRA_STATUS, BatteryManager.BATTERY_STATUS_UNKNOWN)
            val plugged = intent.getIntExtra(BatteryManager.EXTRA_PLUGGED, 0)
            return computeBatteryState(present, level, scale, status, plugged)
        }

        internal fun statusColor(state: BatteryState): Int {
            return when {
                state.isCharging -> COLOR_CHARGING
                state.percent <= 10 -> COLOR_CRITICAL
                state.percent <= 20 -> COLOR_LOW
                else -> COLOR_NORMAL
            }
        }
    }

    private val iconDrawable = BatteryIconDrawable()
    private var receiverRegistered = false

    private val batteryReceiver = object : BroadcastReceiver() {
        override fun onReceive(ctx: Context?, intent: Intent?) {
            updateFromIntent(intent)
        }
    }

    init {
        iconView.setImageDrawable(iconDrawable)
    }

    fun start() {
        if (isTvDevice) {
            container.visibility = View.GONE
            return
        }
        val filter = IntentFilter(Intent.ACTION_BATTERY_CHANGED)
        val sticky = if (!receiverRegistered) {
            receiverRegistered = true
            ContextCompat.registerReceiver(
                context,
                batteryReceiver,
                filter,
                ContextCompat.RECEIVER_NOT_EXPORTED
            )
        } else {
            context.registerReceiver(null, filter)
        }
        updateFromIntent(sticky)
    }

    fun stop() {
        if (receiverRegistered) {
            try {
                context.unregisterReceiver(batteryReceiver)
            } catch (_: IllegalArgumentException) {
            }
            receiverRegistered = false
        }
    }

    private fun updateFromIntent(intent: Intent?) {
        val state = extractBatteryState(intent)
        if (state == null || isTvDevice) {
            container.visibility = View.GONE
            return
        }
        val color = statusColor(state)
        iconDrawable.update(state.percent, state.isCharging, color)
        percentText.text = "${state.percent}%"
        percentText.setTextColor(color)
        container.visibility = View.VISIBLE
    }
}

private class BatteryIconDrawable : Drawable() {
    private var percent: Int = 0
    private var isCharging: Boolean = false
    private var accentColor: Int = BatteryIndicatorController.COLOR_NORMAL

    private val outlinePaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        style = Paint.Style.STROKE
    }
    private val fillPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        style = Paint.Style.FILL
    }
    private val boltPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        style = Paint.Style.FILL
        color = Color.WHITE
    }
    private val bodyRect = RectF()
    private val fillRect = RectF()
    private val nubRect = RectF()
    private val boltPath = Path()

    fun update(percent: Int, isCharging: Boolean, color: Int) {
        if (this.percent == percent && this.isCharging == isCharging && this.accentColor == color) {
            return
        }
        this.percent = percent.coerceIn(0, 100)
        this.isCharging = isCharging
        this.accentColor = color
        invalidateSelf()
    }

    override fun draw(canvas: Canvas) {
        val w = bounds.width().toFloat()
        val h = bounds.height().toFloat()
        if (w <= 0f || h <= 0f) return

        val stroke = (h * 0.11f).coerceAtLeast(1.5f)
        val nubWidth = (w * 0.10f).coerceAtLeast(2f)
        val bodyRight = w - nubWidth - stroke * 0.5f

        outlinePaint.strokeWidth = stroke
        outlinePaint.color = accentColor
        fillPaint.color = accentColor

        val halfStroke = stroke * 0.5f
        bodyRect.set(halfStroke, halfStroke, bodyRight, h - halfStroke)
        val radius = h * 0.16f
        canvas.drawRoundRect(bodyRect, radius, radius, outlinePaint)

        // Right terminal nub
        val nubHeight = h * 0.42f
        val nubTop = (h - nubHeight) * 0.5f
        nubRect.set(bodyRight + stroke * 0.35f, nubTop, w, nubTop + nubHeight)
        canvas.drawRoundRect(nubRect, radius * 0.5f, radius * 0.5f, fillPaint)

        // Inner proportional charge bar
        val inset = stroke * 1.4f
        val innerLeft = bodyRect.left + inset
        val innerTop = bodyRect.top + inset
        val innerRight = bodyRect.right - inset
        val innerBottom = bodyRect.bottom - inset
        val maxFillW = (innerRight - innerLeft).coerceAtLeast(0f)
        val fillW = maxFillW * (percent / 100f)
        if (fillW > 0f) {
            fillRect.set(innerLeft, innerTop, innerLeft + fillW, innerBottom)
            canvas.drawRoundRect(fillRect, radius * 0.35f, radius * 0.35f, fillPaint)
        }

        // Subtle charging bolt overlay
        if (isCharging) {
            val cx = (bodyRect.left + bodyRect.right) * 0.5f
            val cy = h * 0.5f
            val bw = (bodyRect.width()) * 0.24f
            val bh = h * 0.38f
            boltPath.reset()
            boltPath.moveTo(cx + bw * 0.15f, cy - bh)
            boltPath.lineTo(cx - bw * 0.85f, cy + bh * 0.1f)
            boltPath.lineTo(cx - bw * 0.05f, cy + bh * 0.1f)
            boltPath.lineTo(cx - bw * 0.25f, cy + bh)
            boltPath.lineTo(cx + bw * 0.85f, cy - bh * 0.1f)
            boltPath.lineTo(cx + bw * 0.05f, cy - bh * 0.1f)
            boltPath.close()
            canvas.drawPath(boltPath, boltPaint)
        }
    }

    override fun setAlpha(alpha: Int) {
        outlinePaint.alpha = alpha
        fillPaint.alpha = alpha
        boltPaint.alpha = alpha
    }

    override fun setColorFilter(colorFilter: ColorFilter?) {
        outlinePaint.colorFilter = colorFilter
        fillPaint.colorFilter = colorFilter
        boltPaint.colorFilter = colorFilter
    }

    @Deprecated("Deprecated in Java")
    override fun getOpacity(): Int = PixelFormat.TRANSLUCENT
}
