package com.nettarion.hyperborea.hardware.fitpro.v1

import org.junit.Assert.*
import org.junit.Test

class V1BikeResistanceRegressionTest {
    @Test fun stock24LevelScaling() {
        val converter = ResistanceConverter(24)
        assertEquals(0, converter.levelToRaw(0))
        assertEquals(415, converter.levelToRaw(1))
        assertEquals(4991, converter.levelToRaw(12))
        assertEquals(9983, converter.levelToRaw(24))
        for (level in 0..24) {
            assertEquals(level, converter.rawToLevel(converter.levelToRaw(level)))
        }
    }

    @Test fun exactDivisorAndUnknownLimit() {
        val converter = ResistanceConverter(20)
        assertEquals(9999, converter.levelToRaw(20))
        assertEquals(20, converter.rawToLevel(9999))
        assertEquals(0, ResistanceConverter(0).levelToRaw(0))
    }

    @Test fun gearWidthPreservesFollowingFields() {
        val payload = byteArrayOf(0, 0, 0, 0, 7, 24, 0, 1, 0x34, 0x12, 1)
        val fields = setOf(V1DataField.GEAR, V1DataField.WATT_GOAL, V1DataField.IS_CONSTANT_WATTS_MODE)
        val decoded = V1Codec.decodeDataResponse(V1Message.STATUS_DONE, payload, fields)
            as V1Message.Incoming.DataResponse
        assertFalse(decoded.isTruncated)
        assertEquals(7f, decoded.fields.getValue(V1DataField.GEAR), 0f)
        assertEquals(4660f, decoded.fields.getValue(V1DataField.WATT_GOAL), 0f)
        assertEquals(1f, decoded.fields.getValue(V1DataField.IS_CONSTANT_WATTS_MODE), 0f)
        val truncated = V1Codec.decodeDataResponse(V1Message.STATUS_DONE, payload.copyOf(10), fields)
            as V1Message.Incoming.DataResponse
        assertTrue(truncated.isTruncated)
        assertFalse(truncated.fields.containsKey(V1DataField.IS_CONSTANT_WATTS_MODE))
    }

    @Test fun manualExitIsRestrictedToSupportingBikes() {
        val mode = V1DataField.IS_CONSTANT_WATTS_MODE
        assertEquals(mapOf(mode to 0f), bikeManualErgExitFields(true, setOf(mode.fieldIndex)))
        assertTrue(bikeManualErgExitFields(false, setOf(mode.fieldIndex)).isEmpty())
        assertTrue(bikeManualErgExitFields(true, emptySet()).isEmpty())
        assertTrue(bikeManualErgExitFields(true, setOf(V1DataField.RESISTANCE.fieldIndex)).isEmpty())
    }

    @Test fun unsupportedNativeErgDoesNotPolluteSoftwareResistanceWrites() {
        val resistance = V1DataField.RESISTANCE
        val goal = V1DataField.WATT_GOAL
        val mode = V1DataField.IS_CONSTANT_WATTS_MODE
        val s10i = setOf(0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16,
            17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 30, 31, 34, 35, 36, 37, 38,
            39, 40, 41, 42, 43, 44, 45, 46, 47, 48, 49, 51, 52, 53, 54, 55, 58, 59,
            60, 63, 64, 65, 66, 69, 70, 71, 72, 73, 74, 75, 76, 86, 87, 94, 95, 96,
            98, 100, 102, 103, 108, 115, 116)
        assertFalse(goal.fieldIndex in s10i)
        assertFalse(mode.fieldIndex in s10i)
        val software = mapOf(resistance to ResistanceConverter(24).levelToRaw(10).toFloat())
        assertEquals(software, v1TargetPowerFields(true, s10i, 210) + software)
        assertTrue(v1TargetPowerFields(true, s10i, 0).isEmpty())
        assertTrue(v1ErgModeFields(true, s10i, true).isEmpty())
        assertTrue(v1ErgModeFields(true, s10i, false).isEmpty())
    }

    @Test fun nativeErgRequiresBothFieldsOnKnownBike() {
        val goal = V1DataField.WATT_GOAL
        val mode = V1DataField.IS_CONSTANT_WATTS_MODE
        val both = setOf(goal.fieldIndex, mode.fieldIndex)
        val target = mapOf(goal to 210f, mode to 1f)
        assertEquals(target, v1TargetPowerFields(true, both, 210))
        assertEquals(target, v1TargetPowerFields(true, emptySet(), 210))
        assertEquals(target, v1TargetPowerFields(false, setOf(goal.fieldIndex), 210))
        assertTrue(v1TargetPowerFields(true, setOf(goal.fieldIndex), 210).isEmpty())
        assertTrue(v1TargetPowerFields(true, setOf(mode.fieldIndex), 210).isEmpty())
        assertEquals(mapOf(mode to 0f), v1TargetPowerFields(true, both, 0))
        assertEquals(mapOf(mode to 0f), v1ErgModeFields(true, both, false))
    }
}
