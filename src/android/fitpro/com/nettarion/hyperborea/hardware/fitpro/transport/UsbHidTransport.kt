package com.nettarion.hyperborea.hardware.fitpro.transport

import android.hardware.usb.UsbDeviceConnection
import android.hardware.usb.UsbEndpoint
import android.hardware.usb.UsbInterface
import com.nettarion.hyperborea.core.AppLogger
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.currentCoroutineContext
import kotlinx.coroutines.delay
import kotlinx.coroutines.flow.Flow
import kotlinx.coroutines.flow.flow
import kotlinx.coroutines.flow.flowOn
import kotlinx.coroutines.isActive
import kotlinx.coroutines.withContext

class UsbHidTransport(
    private val connection: UsbDeviceConnection,
    private val usbInterface: UsbInterface,
    private val inEndpoint: UsbEndpoint,
    private val outEndpoint: UsbEndpoint,
    private val logger: AppLogger,
    private val v1Recovery: Boolean = false,
) : HidTransport {

    @Volatile
    private var _isOpen = false
    override val isOpen: Boolean get() = _isOpen

    override suspend fun open() {
        if (_isOpen) return
        if (v1Recovery && !connection.claimInterface(usbInterface, true)) {
            connection.close()
            throw IllegalStateException("Failed to claim FitPro V1 USB interface")
        }
        if (!v1Recovery) connection.claimInterface(usbInterface, true)
        _isOpen = true
        logger.d(TAG, "Transport opened")
    }

    override suspend fun close() {
        if (!_isOpen) return
        _isOpen = false
        try {
            connection.releaseInterface(usbInterface)
            connection.close()
            logger.d(TAG, "Transport closed")
        } catch (e: Exception) {
            logger.w(TAG, "USB close error: ${e.message}")
        }
    }

    override suspend fun write(data: ByteArray) {
        if (!_isOpen) throw IllegalStateException("Transport not open")
        require(data.size <= MAX_PACKET_SIZE) { "Packet too large: ${data.size} > $MAX_PACKET_SIZE" }
        // Pad to 64 bytes — the MCU expects full-size USB packets
        val padded = if (data.size < MAX_PACKET_SIZE) data.copyOf(MAX_PACKET_SIZE) else data
        val transferred = connection.bulkTransfer(outEndpoint, padded, padded.size, WRITE_TIMEOUT_MS)
        if (transferred < 0) throw IllegalStateException("USB write failed (transferred=$transferred)")
    }

    override suspend fun readPacket(): ByteArray? {
        if (!_isOpen) return null
        val buffer = ByteArray(MAX_PACKET_SIZE)
        val transferred = connection.bulkTransfer(inEndpoint, buffer, buffer.size, READ_TIMEOUT_MS)
        return if (transferred > 0) buffer.copyOf(transferred) else null
    }

    override suspend fun clearBuffer() {
        if (!_isOpen) return
        val clearCmd = ByteArray(MAX_PACKET_SIZE).also { it[0] = 0xFF.toByte() }
        val readBuf = ByteArray(MAX_PACKET_SIZE)
        val result = withContext(Dispatchers.IO) {
            clearFitProBuffer(
                recoveryEnabled = v1Recovery,
                write = { connection.bulkTransfer(outEndpoint, clearCmd, clearCmd.size, 500) },
                read = {
                    val count = connection.bulkTransfer(inEndpoint, readBuf, readBuf.size, 500)
                    count > 0 && readBuf[0] == 0xFF.toByte()
                },
                clearHalt = {
                    val result = connection.controlTransfer(
                        0x02, 0x01, 0, outEndpoint.address, null, 0, 200
                    )
                    logger.w(TAG, "V1 clear-buffer write failed; clear endpoint halt result=$result")
                },
                pause = { delay(50) },
            )
        }
        if (result.ff >= 2) {
            logger.i(TAG, "Buffer cleared after ${result.attempts} attempts (ff=${result.ff})")
        } else {
            logger.w(TAG, "Buffer clear unconfirmed after ${result.attempts} attempts (ff=${result.ff})")
        }
    }

    override fun incoming(): Flow<ByteArray> = flow {
        val buffer = ByteArray(MAX_PACKET_SIZE)
        while (currentCoroutineContext().isActive && _isOpen) {
            val transferred = connection.bulkTransfer(inEndpoint, buffer, buffer.size, READ_TIMEOUT_MS)
            if (transferred > 0) {
                emit(buffer.copyOf(transferred))
            } else if (transferred < 0 && !_isOpen) {
                break
            }
        }
    }.flowOn(Dispatchers.IO)

    private companion object {
        const val TAG = "UsbHidTransport"
        const val MAX_PACKET_SIZE = 64
        const val READ_TIMEOUT_MS = 1000
        const val WRITE_TIMEOUT_MS = 1000
    }
}

internal data class BufferClearResult(val attempts: Int, val ff: Int)

/** Only the existing FF buffer-clear packet is retried; workout writes are never replayed. */
internal suspend fun clearFitProBuffer(
    recoveryEnabled: Boolean,
    write: suspend () -> Int,
    read: suspend () -> Boolean,
    clearHalt: suspend () -> Unit,
    pause: suspend () -> Unit,
): BufferClearResult {
    var ff = 0
    var attempts = 0
    var haltAttempted = false
    while (ff < 2 && attempts < 10) {
        val written = write()
        if (recoveryEnabled && written < 0 && !haltAttempted) {
            haltAttempted = true
            clearHalt()
        }
        pause()
        ff = if (read()) ff + 1 else 0
        attempts++
    }
    return BufferClearResult(attempts, ff)
}
