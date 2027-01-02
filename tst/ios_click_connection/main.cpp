#include "../../src/ios/clickconnectionstate.h"
#include <cassert>
#include <array>
#include <iostream>

int main() {
    // V1, V2 left and V2 right have independent session state.
    std::array<ClickConnectionState, 3> clicks;
    for (auto &click : clicks) {
        assert(!click.acceptsCallbacks());
        assert(click.beginConnect());
        assert(!click.beginConnect()); // repeated advertisement
        assert(click.didConnect());
        assert(!click.didConnect()); // duplicate connection callback
        assert(click.acceptsCallbacks());
    }
    for (unsigned round = 0; round < 100; ++round) {
        for (unsigned i = 0; i < clicks.size(); ++i) {
            assert(clicks[i].didDisconnect());
            assert(!clicks[i].didDisconnect());
            assert(!clicks[i].acceptsCallbacks());
            for (unsigned j = 0; j < clicks.size(); ++j)
                if (i != j) assert(clicks[j].acceptsCallbacks());
            assert(clicks[i].beginConnect());
            assert(!clicks[i].acceptsCallbacks());
            assert(!clicks[i].beginConnect());
            assert(clicks[i].didConnect());
        }
    }
    // A failed attempt can return to discovery and retry.
    ClickConnectionState failed;
    assert(failed.beginConnect());
    assert(failed.didDisconnect());
    assert(!failed.didConnect()); // late success after failure
    assert(failed.beginConnect());
    assert(failed.didConnect());
    std::cout << "Three-controller lifecycle tests passed\n";
}

