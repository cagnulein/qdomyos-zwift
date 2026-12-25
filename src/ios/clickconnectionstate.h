#pragma once

// One instance per physical controller; used by the native iOS delegate.
// No Qt or CoreBluetooth dependencies so connection ordering can be tested.
class ClickConnectionState {
public:
    bool beginConnect() {
        if (phase != Disconnected) return false;
        phase = Connecting;
        return true;
    }
    bool didConnect() {
        if (phase != Connecting) return false;
        phase = Connected;
        return true;
    }
    bool didDisconnect() {
        if (phase == Disconnected) return false;
        phase = Disconnected;
        return true;
    }
    bool acceptsCallbacks() const { return phase == Connected; }
private:
    enum Phase { Disconnected, Connecting, Connected };
    Phase phase = Disconnected;
};

