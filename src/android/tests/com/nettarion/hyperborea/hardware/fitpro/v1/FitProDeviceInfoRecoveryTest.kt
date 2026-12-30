package com.nettarion.hyperborea.hardware.fitpro.v1

import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.runBlocking
import org.junit.Assert.*
import org.junit.Test

class FitProDeviceInfoRecoveryTest {
    @Test fun stalePacketsDoNotFailHandshake() = runBlocking {
        var requests = 0
        var packets = 0
        val result = awaitFitProDeviceInfo(
            request = { requests++ },
            receive = { if (++packets == 3) "valid DeviceInfo" else null },
        )
        assertEquals("valid DeviceInfo", result)
        assertEquals(1, requests)
    }

    @Test fun retriesReadOnlyRequestAfterTimeout() = runBlocking {
        var requests = 0
        val result = awaitFitProDeviceInfo(
            request = { requests++ },
            receive = { if (requests == 2) "valid" else null },
            responseTimeoutMs = 50, retryDelayMs = 0,
        )
        assertEquals("valid", result)
        assertEquals(2, requests)
    }

    @Test fun permanentlySilentControllerStopsAfterThreeRequests() = runBlocking {
        var requests = 0
        val result = awaitFitProDeviceInfo<String>(
            request = { requests++ }, receive = { null },
            responseTimeoutMs = 30, retryDelayMs = 0,
        )
        assertNull(result)
        assertEquals(3, requests)
    }

    @Test fun cancellationDoesNotSendAnotherRequest() = runBlocking {
        var requests = 0
        try {
            awaitFitProDeviceInfo<String>(
                request = { requests++ },
                receive = { throw CancellationException("shutdown") },
            )
            fail("Cancellation must propagate")
        } catch (_: CancellationException) {
            assertEquals(1, requests)
        }
    }
}
