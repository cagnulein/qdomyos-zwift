package org.cagnulen.qdomyoszwift;

/** Session policy for the observed X24 GlassOS console, independent of transport. */
final class X24WorkoutSession {
    enum State { IDLE, RUNNING, PAUSED, OTHER }

    interface Rpc {
        State state();
        String start();
        String currentId();
        boolean stop();
    }

    private String ownedId = "";

    static boolean matches(boolean bike, String normalizedName) {
        return bike && "EBNT02425".equals(normalizedName);
    }

    boolean canWriteResistance(Rpc rpc) {
        return rpc.state() == State.RUNNING;
    }

    // Only called by a Start request, never by resistance or ERG retries.
    void start(Rpc rpc) {
        if (rpc.state() != State.IDLE || !ownedId.isEmpty()) return;
        String id = rpc.start();
        if (id != null && !id.isEmpty()) ownedId = id;
    }

    // Never stop a native iFIT session, including one that replaced ours.
    void stop(Rpc rpc) {
        if (ownedId.isEmpty()) return;
        State state = rpc.state();
        if (state == State.IDLE) {
            ownedId = "";
            return;
        }
        if (state != State.RUNNING && state != State.PAUSED) return;
        String currentId = rpc.currentId();
        if (currentId == null || currentId.isEmpty()) return;
        if (!ownedId.equals(currentId)) {
            ownedId = "";
            return;
        }
        if (rpc.stop()) ownedId = "";
    }
}
