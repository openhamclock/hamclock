package org.openhamclock.hamclock

import android.os.BatteryManager
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

class BatteryIndicatorTest {

    @Test
    fun testComputeBatteryState_noBatteryPresentReturnsNull() {
        assertNull(
            BatteryIndicatorController.computeBatteryState(
                present = false,
                level = 50,
                scale = 100,
                status = BatteryManager.BATTERY_STATUS_DISCHARGING,
                plugged = 0
            )
        )
    }

    @Test
    fun testComputeBatteryState_invalidLevelOrScaleReturnsNull() {
        assertNull(
            BatteryIndicatorController.computeBatteryState(
                present = true,
                level = -1,
                scale = 100,
                status = BatteryManager.BATTERY_STATUS_UNKNOWN,
                plugged = 0
            )
        )
        assertNull(
            BatteryIndicatorController.computeBatteryState(
                present = true,
                level = 50,
                scale = 0,
                status = BatteryManager.BATTERY_STATUS_UNKNOWN,
                plugged = 0
            )
        )
    }

    @Test
    fun testComputeBatteryState_scalesAndClampsPercent() {
        val half = BatteryIndicatorController.computeBatteryState(
            present = true,
            level = 1,
            scale = 2,
            status = BatteryManager.BATTERY_STATUS_DISCHARGING,
            plugged = 0
        )
        assertEquals(50, half?.percent)
        assertFalse(half?.isCharging ?: true)

        val clamped = BatteryIndicatorController.computeBatteryState(
            present = true,
            level = 120,
            scale = 100,
            status = BatteryManager.BATTERY_STATUS_FULL,
            plugged = BatteryManager.BATTERY_PLUGGED_AC
        )
        assertEquals(100, clamped?.percent)
        assertTrue(clamped?.isCharging ?: false)
    }

    @Test
    fun testStatusColorThresholds() {
        assertEquals(
            BatteryIndicatorController.COLOR_CHARGING,
            BatteryIndicatorController.statusColor(
                BatteryIndicatorController.BatteryState(percent = 5, isCharging = true)
            )
        )
        assertEquals(
            BatteryIndicatorController.COLOR_CRITICAL,
            BatteryIndicatorController.statusColor(
                BatteryIndicatorController.BatteryState(percent = 10, isCharging = false)
            )
        )
        assertEquals(
            BatteryIndicatorController.COLOR_LOW,
            BatteryIndicatorController.statusColor(
                BatteryIndicatorController.BatteryState(percent = 20, isCharging = false)
            )
        )
        assertEquals(
            BatteryIndicatorController.COLOR_NORMAL,
            BatteryIndicatorController.statusColor(
                BatteryIndicatorController.BatteryState(percent = 21, isCharging = false)
            )
        )
    }
}
