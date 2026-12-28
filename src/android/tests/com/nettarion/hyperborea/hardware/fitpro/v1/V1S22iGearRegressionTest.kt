package com.nettarion.hyperborea.hardware.fitpro.v1

import com.nettarion.hyperborea.core.AppLogger
import com.nettarion.hyperborea.core.model.DeviceCommand
import com.nettarion.hyperborea.core.model.DeviceInfo
import com.nettarion.hyperborea.core.model.DeviceType
import com.nettarion.hyperborea.hardware.fitpro.session.PowerEstimator
import com.nettarion.hyperborea.hardware.fitpro.session.SessionState
import com.nettarion.hyperborea.hardware.fitpro.transport.HidTransport
import kotlin.coroutines.Continuation
import kotlin.coroutines.intrinsics.suspendCoroutineUninterceptedOrReturn
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Job
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.emptyFlow
import kotlinx.coroutines.runBlocking
import org.junit.Assert.*
import org.junit.Test

class V1S22iGearRegressionTest {
    private val gear = V1DataField.GEAR
    private val motor = V1DataField.RESISTANCE
    private val erg = V1DataField.IS_CONSTANT_WATTS_MODE
    private val controlReads = setOf(motor, V1DataField.WORKOUT_MODE, gear, erg)
    private val capturedGear = listOf<Byte>(7, 2, 3, 4, 1, 24, 6, 1)

    @Test fun model71017UsesAll24GearsInsteadOfMotorResistance() = runBlocking {
        val controller = FakeController()
        val session = session(controller)
        set(session, "model", 71017)
        set(session, "partNumber", 396913)
        set(session, "capabilities", V1Capabilities(equipmentDeviceId = 8, maxResistance = 22))
        assertTrue(session.uses71017GearResistance())
        assertFalse(session.usesS22iGearResistance())
        assertFalse(session.usesS10iGearResistance())
        assertTrue(session.commandToFields(DeviceCommand.SetResistance(23)).isEmpty())
        controller.selectedGear = 23
        poll(session)
        assertEquals(23, session.exerciseData.value!!.resistance)
        assertEquals(24f, session.commandToFields(DeviceCommand.SetResistance(99))[gear])
        set(session, "pendingWriteFields", session.commandToFields(DeviceCommand.SetResistance(24)))
        poll(session)
        assertEquals(24, session.exerciseData.value!!.resistance)
        assertEquals(0, controller.motorWrites)
        assertEquals(capturedGear.toMutableList().also { it[4] = 24 }, controller.lastWrittenGear)
        set(session, "supportedBitFields", setOf(motor.fieldIndex))
        assertFalse(session.uses71017GearResistance())
        assertTrue(session.commandToFields(DeviceCommand.SetResistance(5)).containsKey(motor))
    }

    @Test fun s22iUsesClampedGearTargetsAndExitsErg() {
        val session = session(FakeController())
        set(session, "lastGearPayload", capturedGear)
        for (target in 1..24) {
            val fields = session.commandToFields(DeviceCommand.SetResistance(target))
            assertEquals(mapOf(gear to target.toFloat(), erg to 0f), fields)
            assertFalse(fields.containsKey(motor))
        }
        assertEquals(1f, session.commandToFields(DeviceCommand.SetResistance(0))[gear])
        assertEquals(24f, session.commandToFields(DeviceCommand.SetResistance(200))[gear])
    }

    @Test fun s10iUsesGearAndKeepsSoftwareErgWithoutNativeWrites() = runBlocking {
        val controller = FakeController()
        val session = session(controller)
        set(session, "partNumber", 394629)
        set(session, "model", 5117)
        set(session, "capabilities", V1Capabilities(equipmentDeviceId = 8, maxResistance = 22))
        set(session, "supportedBitFields", (controlReads - erg).map { it.fieldIndex }.toSet())
        set(session, "pollReadBatches", listOf(controlReads - erg))
        assertTrue(session.usesS10iGearResistance())
        assertFalse(session.usesS22iGearResistance())
        assertEquals(22, session.softwareErgMaxResistance())
        assertTrue(session.commandToFields(DeviceCommand.SetResistance(3)).isEmpty())
        poll(session)
        assertTrue(session.commandToFields(DeviceCommand.SetResistance(0)).isEmpty())
        assertTrue(session.commandToFields(DeviceCommand.SetTargetPower(210)).isEmpty())
        assertEquals(mapOf(gear to 22f), session.commandToFields(DeviceCommand.SetResistance(100)))
        set(session, "pendingWriteFields", session.commandToFields(DeviceCommand.SetResistance(5)))
        poll(session)
        assertEquals(5, session.exerciseData.value!!.resistance)
        assertEquals(0, get(session, "actualResistanceLevel"))
        assertEquals(0, controller.motorWrites)
        assertEquals(capturedGear.toMutableList().also { it[4] = 5 }, controller.lastWrittenGear)
        // Same model on a different board revision must select the same protocol.
        set(session, "partNumber", 123456)
        assertTrue(session.usesS10iGearResistance())
        assertEquals(22, session.softwareErgMaxResistance())
        assertEquals(mapOf(gear to 7f), session.commandToFields(DeviceCommand.SetResistance(7)))
        set(session, "supportedBitFields", setOf(motor.fieldIndex))
        assertFalse(session.usesS10iGearResistance())
        set(session, "supportedBitFields", (controlReads - erg).map { it.fieldIndex }.toSet())
        set(session, "capabilities", V1Capabilities(equipmentDeviceId = 8, maxResistance = 24))
        assertFalse(session.usesS10iGearResistance())
        set(session, "capabilities", V1Capabilities(equipmentDeviceId = 8, maxResistance = 22))
        set(session, "model", 5118)
        assertFalse(session.usesGearResistance())
        assertTrue(session.commandToFields(DeviceCommand.SetResistance(5)).containsKey(motor))
    }

    @Test fun s22iModelsUseGearRegardlessOfPartNumber() {
        for (model in listOf(2120, 2117)) {
            for (part in listOf(426458, 392570, 123456)) {
                val session = session(FakeController())
                set(session, "model", model)
                set(session, "partNumber", part)
                // The reported 2117 controller does not expose native ERG.
                set(session, "supportedBitFields", (controlReads - erg).map { it.fieldIndex }.toSet())
                assertTrue(session.usesS22iGearResistance())
                assertFalse(session.usesS10iGearResistance())
                assertTrue(session.usesS22iSoftwareErg())
                assertEquals(24, session.softwareErgMaxResistance())
                assertTrue(session.commandToFields(DeviceCommand.SetResistance(2)).isEmpty())
                set(session, "lastGearPayload", capturedGear)
                assertEquals(mapOf(gear to 2f), session.commandToFields(DeviceCommand.SetResistance(2)))
                assertEquals(mapOf(gear to 24f), session.commandToFields(DeviceCommand.SetResistance(100)))
                assertTrue(session.commandToFields(DeviceCommand.SetResistance(0)).isEmpty())
                assertTrue(session.commandToFields(DeviceCommand.SetTargetPower(150)).isEmpty())
                set(session, "supportedBitFields", (controlReads + V1DataField.WATT_GOAL).map { it.fieldIndex }.toSet())
                assertFalse(session.usesS22iSoftwareErg())
                assertEquals(0, session.softwareErgMaxResistance())
                assertEquals(mapOf(V1DataField.WATT_GOAL to 150f, erg to 1f),
                    session.commandToFields(DeviceCommand.SetTargetPower(150)))
            }
        }
    }

    @Test fun softwareErgLearnsOnlyWhileRunningAndResumesOnceAfterTimeout() = runBlocking {
        val controller = FakeController().also {
            it.selectedGear = 12
            it.watts = 65
        }
        val session = softwareErgSession(controller)
        poll(session)
        assertArrayEquals(intArrayOf(70, 65, 12), session.s22iErgSample)

        controller.workoutMode = 3
        controller.cadence = 0
        poll(session)
        assertNull(session.s22iErgSample)
        controller.workoutMode = 4
        poll(session)
        assertNull(session.s22iErgSample)
        assertTrue(controller.workoutModeWrites.isEmpty())

        controller.cadence = 85
        controller.selectedGear = 23
        poll(session)
        assertNull(session.s22iErgSample)
        // Keep returning the timeout mode to verify that there is no repeated RUNNING write
        // and no calibration until the controller acknowledges the transition.
        repeat(3) { poll(session) }
        assertEquals(listOf(2), controller.workoutModeWrites)
        assertNull(session.s22iErgSample)

        controller.workoutMode = 2
        controller.selectedGear = 16
        poll(session)
        assertArrayEquals(intArrayOf(85, 65, 16), session.s22iErgSample)
        controller.corruptNext = true
        poll(session)
        assertNull(session.s22iErgSample)
    }

    @Test fun softwareErgResumesOnceWhenTimeoutTransitionsToIdle() = runBlocking {
        val controller = FakeController()
        val session = softwareErgSession(controller)
        poll(session)
        controller.cadence = 0
        controller.workoutMode = 3
        poll(session)
        controller.workoutMode = 4
        poll(session)
        controller.workoutMode = 1
        repeat(3) { poll(session) }
        assertTrue(controller.workoutModeWrites.isEmpty())
        assertNull(session.s22iErgSample)
        controller.cadence = 85
        repeat(4) { poll(session) }
        assertEquals(listOf(2), controller.workoutModeWrites)
        assertNull(session.s22iErgSample)
        controller.workoutMode = 2
        controller.watts = 65
        controller.selectedGear = 12
        poll(session)
        assertArrayEquals(intArrayOf(85, 65, 12), session.s22iErgSample)
    }

    @Test fun softwareErgDoesNotResumeFromIdleWithoutTimeout() = runBlocking {
        val controller = FakeController().also { it.workoutMode = 1; it.cadence = 0 }
        val session = softwareErgSession(controller)
        poll(session)
        controller.cadence = 85
        repeat(4) { poll(session) }
        assertTrue(controller.workoutModeWrites.isEmpty())
        assertNull(session.s22iErgSample)
    }

    @Test fun softwareErgExplicitPauseOrStopCancelsArmedResume() = runBlocking {
        for (command in listOf(DeviceCommand.PauseWorkout, DeviceCommand.StopWorkout)) {
            val controller = FakeController()
            val session = softwareErgSession(controller)
            val state = get(session, "_sessionState") as MutableStateFlow<*>
            @Suppress("UNCHECKED_CAST")
            (state as MutableStateFlow<SessionState>).value = SessionState.Streaming
            poll(session)
            controller.cadence = 0
            controller.workoutMode = 3
            poll(session)
            controller.workoutMode = 4
            poll(session)
            controller.workoutMode = 1
            poll(session)
            session.writeFeature(command)
            controller.cadence = 85
            repeat(4) { poll(session) }
            assertEquals(listOf(3), controller.workoutModeWrites)
            assertNull(session.s22iErgSample)
        }
    }

    @Test fun softwareErgDoesNotResumeAnExplicitStop() = runBlocking {
        val controller = FakeController()
        val session = softwareErgSession(controller)
        val state = get(session, "_sessionState") as MutableStateFlow<*>
        @Suppress("UNCHECKED_CAST")
        (state as MutableStateFlow<SessionState>).value = SessionState.Streaming
        poll(session)
        session.writeFeature(DeviceCommand.StopWorkout)
        controller.workoutMode = 3
        controller.cadence = 0
        poll(session)
        controller.workoutMode = 4
        poll(session)
        controller.cadence = 85
        repeat(2) { poll(session) }
        assertEquals(listOf(3), controller.workoutModeWrites)
        assertNull(session.s22iErgSample)
    }

    @Test fun profileRequiresKnownModelAndDeclaredGearSupport() {
        val changes: List<Pair<String, Any>> = listOf(
            "model" to 2121,
            "detectedDeviceType" to DeviceType.TREADMILL,
            "detectedDeviceType" to DeviceType.ROWER,
            "detectedDeviceType" to DeviceType.ELLIPTICAL,
            "capabilities" to V1Capabilities(equipmentDeviceId = 7, maxResistance = 24),
            "supportedBitFields" to setOf(motor.fieldIndex, erg.fieldIndex),
        )
        for ((field, value) in changes) {
            val session = session(FakeController())
            set(session, "lastGearPayload", capturedGear)
            set(session, field, value)
            val target = session.commandToFields(DeviceCommand.SetResistance(1))
            assertEquals("$field=$value", 415f, target[motor])
            assertFalse("$field=$value", target.containsKey(gear))
        }
    }

    @Test fun waitsForValidatedGearStateBeforeWriting() = runBlocking {
        val controller = FakeController()
        val session = session(controller)
        assertTrue(session.commandToFields(DeviceCommand.SetResistance(2)).isEmpty())
        controller.corruptNext = true
        poll(session)
        assertTrue(session.commandToFields(DeviceCommand.SetResistance(2)).isEmpty())
        poll(session)
        assertEquals(2f, session.commandToFields(DeviceCommand.SetResistance(2))[gear])
    }

    @Test fun realPollWritesGearOncePreservesMetadataAndReadsBackSelectedLevel() = runBlocking {
        val controller = FakeController()
        val session = session(controller)
        poll(session)
        assertEquals(1, session.exerciseData.value!!.resistance)
        set(session, "pendingWriteFields", session.commandToFields(DeviceCommand.SetResistance(2)))
        poll(session)
        assertEquals(2, session.exerciseData.value!!.resistance)
        assertEquals(0, get(session, "actualResistanceLevel"))
        assertEquals(capturedGear.toMutableList().also { it[4] = 2 }, controller.lastWrittenGear)
        assertEquals(0, controller.motorWrites)
        assertEquals(1, controller.gearWrites)
        assertEquals(0, controller.ergMode)
        poll(session)
        assertEquals(1, controller.gearWrites)
    }

    @Test fun physicalGearChangesAppearEvenWhenMotorResistanceIsUnchanged() = runBlocking {
        val controller = FakeController()
        val session = session(controller)
        poll(session)
        for (selected in 2..8) {
            controller.selectedGear = selected
            poll(session)
            assertEquals(selected, session.exerciseData.value!!.resistance)
            assertEquals(0, get(session, "actualResistanceLevel"))
        }
        controller.selectedGear = 0
        controller.rawResistance = 415
        poll(session)
        assertEquals(8, session.exerciseData.value!!.resistance)
        assertEquals(1, get(session, "actualResistanceLevel"))
    }

    @Test fun unknownBikeStillReportsMotorResistanceRatherThanGear() = runBlocking {
        val controller = FakeController().also { it.selectedGear = 8; it.rawResistance = 415 }
        val session = session(controller)
        set(session, "model", 2121)
        poll(session)
        assertEquals(1, session.exerciseData.value!!.resistance)
        assertEquals(415f, session.commandToFields(DeviceCommand.SetResistance(1))[motor])
    }

    @Test fun powerFallbackUsesMotorResistanceRatherThanSelectedGear() = runBlocking {
        val controller = FakeController().also { it.selectedGear = 12 }
        val session = session(controller)
        set(session, "pollReadBatches", listOf(controlReads + setOf(
            V1DataField.WATTS, V1DataField.RPM, V1DataField.ACTUAL_KPH)))
        poll(session)
        assertEquals(12, session.exerciseData.value!!.resistance)
        val expected = PowerEstimator.estimateFallback(20f, 0, 24)
        assertNotEquals(expected, PowerEstimator.estimateFallback(20f, 12, 24))
        assertEquals(expected, session.exerciseData.value!!.power)
    }

    @Test fun gearCodecPreservesAllSevenOtherBytesAndDefaultEncoding() {
        val request = V1Message.Outgoing.ReadWriteData(writeFields = mapOf(gear to 9f), gearPayload = capturedGear)
        val frame = V1Codec.encode(request).single()
        val payloadOffset = 4 + (frame[3].toInt() and 0xff)
        assertEquals(capturedGear.toMutableList().also { it[4] = 9 },
            frame.copyOfRange(payloadOffset, payloadOffset + 8).toList())
        assertTrue(V1Codec.verifyChecksum(frame))
        val default = V1Codec.encode(request.copy(gearPayload = null)).single()
        assertEquals(listOf<Byte>(0, 0, 0, 0, 9, 0, 0, 0),
            default.copyOfRange(payloadOffset, payloadOffset + 8).toList())
    }

    @Test fun inclineAndPositivePowerCommandsKeepTheirOriginalMeaning() {
        val session = session(FakeController())
        assertEquals(mapOf(V1DataField.GRADE to 2.5f, erg to 0f),
            session.commandToFields(DeviceCommand.SetIncline(2.5f)))
        assertEquals(mapOf(V1DataField.WATT_GOAL to 150f, erg to 1f),
            session.commandToFields(DeviceCommand.SetTargetPower(150)))
    }

    private fun softwareErgSession(controller: FakeController): V1Session = session(controller).also {
        val fields = (controlReads - erg) + setOf(V1DataField.WATTS, V1DataField.RPM)
        set(it, "model", 2117)
        set(it, "supportedBitFields", fields.map { field -> field.fieldIndex }.toSet())
        set(it, "pollReadBatches", listOf(controlReads - erg, setOf(V1DataField.WATTS, V1DataField.RPM)))
    }

    private fun session(controller: FakeController): V1Session {
        val logger = object : AppLogger {
            override fun d(tag: String, message: String) {}
            override fun i(tag: String, message: String) {}
            override fun w(tag: String, message: String) {}
            override fun e(tag: String, message: String, throwable: Throwable?) {}
        }
        return V1Session(controller, logger, CoroutineScope(Job()), DeviceInfo.DEFAULT_INDOOR_BIKE).also {
            set(it, "partNumber", 426458); set(it, "model", 2120)
            set(it, "capabilities", V1Capabilities(equipmentDeviceId = 8, maxResistance = 24))
            set(it, "supportedBitFields", (controlReads + V1DataField.WATT_GOAL).map { field -> field.fieldIndex }.toSet())
            set(it, "pollReadBatches", listOf(controlReads))
        }
    }

    private fun set(session: V1Session, name: String, value: Any) {
        V1Session::class.java.getDeclaredField(name).also { it.isAccessible = true }.set(session, value)
    }
    private fun get(session: V1Session, name: String): Any? =
        V1Session::class.java.getDeclaredField(name).also { it.isAccessible = true }.get(session)
    private suspend fun poll(session: V1Session): Unit = suspendCoroutineUninterceptedOrReturn { continuation ->
        V1Session::class.java.getDeclaredMethod("pollOnceLocked", Continuation::class.java)
            .also { it.isAccessible = true }.invoke(session, continuation)
    }

    private inner class FakeController : HidTransport {
        override val isOpen = true
        var selectedGear = 1
        var rawResistance = 0
        var ergMode = 1
        var workoutMode = 2
        var cadence = 70
        var watts = 0
        val workoutModeWrites = mutableListOf<Int>()
        var corruptNext = false
        var motorWrites = 0
        var gearWrites = 0
        var lastWrittenGear: List<Byte>? = null
        private var reply = byteArrayOf()
        override suspend fun open() {}
        override suspend fun close() {}
        override suspend fun clearBuffer() {}
        override fun incoming() = emptyFlow<ByteArray>()
        override suspend fun write(data: ByteArray) {
            assertTrue(data.size <= 64)
            val sections = data[3].toInt() and 0xff
            var offset = 4 + sections
            for (field in mask(data, 4, sections)) {
                when (field) {
                    V1DataField.RESISTANCE -> motorWrites++
                    V1DataField.WORKOUT_MODE -> workoutModeWrites += data[offset].toInt() and 0xff
                    V1DataField.GEAR -> {
                        lastWrittenGear = data.copyOfRange(offset, offset + 8).toList()
                        selectedGear = data[offset + 4].toInt() and 0xff
                        gearWrites++
                    }
                    V1DataField.IS_CONSTANT_WATTS_MODE -> ergMode = data[offset].toInt() and 0xff
                    else -> {}
                }
                offset += field.sizeBytes
            }
            val reads = mask(data, offset + 1, data[offset].toInt() and 0xff)
            reply = ByteArray(5 + reads.sumOf { it.sizeBytes })
            reply[0] = 8; reply[1] = reply.size.toByte(); reply[2] = 2; reply[3] = 2
            offset = 4
            for (field in reads) {
                when (field) {
                    V1DataField.RESISTANCE -> { reply[offset] = rawResistance.toByte(); reply[offset + 1] = (rawResistance shr 8).toByte() }
                    V1DataField.GEAR -> capturedGear.toByteArray().also { it[4] = selectedGear.toByte() }.copyInto(reply, offset)
                    V1DataField.WORKOUT_MODE -> reply[offset] = workoutMode.toByte()
                    V1DataField.IS_CONSTANT_WATTS_MODE -> reply[offset] = ergMode.toByte()
                    V1DataField.RPM -> reply[offset] = cadence.toByte()
                    V1DataField.WATTS -> reply[offset] = watts.toByte()
                    V1DataField.ACTUAL_KPH -> { reply[offset] = 0xd0.toByte(); reply[offset + 1] = 7 }
                    else -> {}
                }
                offset += field.sizeBytes
            }
            reply[reply.lastIndex] = V1Codec.checksum(reply.copyOf(reply.lastIndex))
        }
        override suspend fun readPacket(): ByteArray = reply.copyOf(64).also {
            if (corruptNext) { it[4] = (it[4].toInt() xor 1).toByte(); corruptNext = false }
        }
        private fun mask(data: ByteArray, start: Int, count: Int): List<V1DataField> =
            V1DataField.entries.filter { it.fieldIndex / 8 < count &&
                (data[start + it.fieldIndex / 8].toInt() and (1 shl (it.fieldIndex % 8))) != 0 }
                .sortedBy { it.fieldIndex }
    }
}
