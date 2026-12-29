package com.nettarion.hyperborea.hardware.fitpro.transport

import kotlinx.coroutines.runBlocking
import org.junit.Assert.assertEquals
import org.junit.Test

class FitProBufferRecoveryTest {
    @Test fun v1RecoversAfterRefusedClearWrite() = runBlocking {
        var writes = 0
        var halts = 0
        val result = clearFitProBuffer(
            true,
            write = { if (++writes == 1) -1 else 64 },
            read = { writes >= 2 },
            clearHalt = { halts++ },
            pause = {},
        )
        assertEquals(3, result.attempts)
        assertEquals(2, result.ff)
        assertEquals(1, halts)
    }

    @Test fun persistentFailureIsBoundedAndReportsUnconfirmed() = runBlocking {
        var halts = 0
        val result = clearFitProBuffer(true, { -1 }, { false }, { halts++ }, {})
        assertEquals(10, result.attempts)
        assertEquals(0, result.ff)
        assertEquals(1, halts)
    }

    @Test fun otherProtocolsDoNotAttemptRecovery() = runBlocking {
        var halts = 0
        val result = clearFitProBuffer(false, { -1 }, { false }, { halts++ }, {})
        assertEquals(10, result.attempts)
        assertEquals(0, halts)
    }

    @Test fun successfulClearDoesNotRecoverAndRequiresConsecutiveResponses() = runBlocking {
        var reads = 0
        var halts = 0
        val result = clearFitProBuffer(true, { 64 }, { ++reads != 2 }, { halts++ }, {})
        assertEquals(4, result.attempts)
        assertEquals(2, result.ff)
        assertEquals(0, halts)
    }
}
