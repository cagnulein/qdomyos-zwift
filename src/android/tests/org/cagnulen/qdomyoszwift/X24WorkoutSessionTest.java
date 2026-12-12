package org.cagnulen.qdomyoszwift;

import org.junit.Test;
import static org.junit.Assert.*;
import static org.cagnulen.qdomyoszwift.X24WorkoutSession.State.*;

public class X24WorkoutSessionTest {
    private static final class Fake implements X24WorkoutSession.Rpc {
        X24WorkoutSession.State state = IDLE;
        String current = "";
        String startId = "qz";
        int starts, stops;
        boolean stopSuccess = true;
        public X24WorkoutSession.State state() { return state; }
        public String start() { starts++; return startId; }
        public String currentId() { return current; }
        public boolean stop() { stops++; return stopSuccess; }
    }

    @Test public void exactObservedModelOnly() {
        assertTrue(X24WorkoutSession.matches(true, "EBNT02425"));
        assertFalse(X24WorkoutSession.matches(false, "EBNT02425"));
        assertFalse(X24WorkoutSession.matches(true, "S22I"));
    }

    @Test public void explicitStartAndRealRunningStateRequired() {
        Fake rpc = new Fake();
        X24WorkoutSession session = new X24WorkoutSession();
        assertFalse(session.canWriteResistance(rpc));
        assertEquals(0, rpc.starts);
        session.start(rpc);
        session.start(rpc);
        assertEquals(1, rpc.starts);
        assertFalse(session.canWriteResistance(rpc));
        rpc.state = RUNNING;
        assertTrue(session.canWriteResistance(rpc));
        rpc.state = PAUSED;
        assertFalse(session.canWriteResistance(rpc));
        session.start(rpc);
        assertEquals(1, rpc.starts);
        rpc.state = OTHER;
        assertFalse(session.canWriteResistance(rpc));
    }

    @Test public void nativeSessionIsNeverStartedOrStoppedByQz() {
        Fake rpc = new Fake();
        rpc.state = RUNNING;
        rpc.current = "ifit";
        X24WorkoutSession session = new X24WorkoutSession();
        session.start(rpc);
        assertTrue(session.canWriteResistance(rpc));
        session.stop(rpc);
        assertEquals(0, rpc.starts);
        assertEquals(0, rpc.stops);
    }

    @Test public void onlyOwnedSessionCanBeStopped() {
        Fake rpc = new Fake();
        X24WorkoutSession session = new X24WorkoutSession();
        session.start(rpc);
        rpc.state = RUNNING;
        rpc.current = "qz";
        session.stop(rpc);
        session.stop(rpc);
        assertEquals(1, rpc.stops);
        rpc.state = IDLE;
        session.start(rpc);
        rpc.state = RUNNING;
        rpc.current = "ifit";
        session.stop(rpc);
        assertEquals(1, rpc.stops);
    }

    @Test public void rejectedStartAndStopDoNotInventOwnershipOrSuccess() {
        Fake rpc = new Fake();
        X24WorkoutSession session = new X24WorkoutSession();
        rpc.startId = "";
        session.start(rpc);
        assertFalse(session.canWriteResistance(rpc));
        rpc.state = RUNNING;
        rpc.current = "ifit";
        session.stop(rpc);
        assertEquals(0, rpc.stops);
        rpc.state = IDLE;
        rpc.startId = "qz";
        session.start(rpc);
        rpc.state = RUNNING;
        rpc.current = "";
        session.stop(rpc);
        assertEquals(0, rpc.stops);
        rpc.current = "qz";
        rpc.stopSuccess = false;
        session.stop(rpc);
        rpc.stopSuccess = true;
        session.stop(rpc);
        assertEquals(2, rpc.stops);
    }
}
