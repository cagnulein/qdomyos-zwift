#include "../../qt-patches/ios/5.15.2/qtconnectivity/src/bluetooth/osx/qzgattregistry_p.h"
#include <array>
#include <cassert>
#include <iostream>
#include <memory>

struct Object { int value = 42; };
struct OwnedObject {
    std::shared_ptr<Object> object;
    Object *data() const { return object.get(); }
};
using Registry = QZGattRegistry<OwnedObject>;

int main()
{
    std::array<Registry, 3> controllers; // V1, V2 left, V2 right
    std::array<Registry::Token, 3> tokens;
    std::array<std::weak_ptr<Object>, 3> weak;
    std::array<Object *, 3> pointers;
    for (unsigned i = 0; i != controllers.size(); ++i) {
        auto object = std::make_shared<Object>();
        weak[i] = object;
        pointers[i] = object.get();
        controllers[i].add({object});
        tokens[i] = controllers[i].generation();
    }
    // The CoreBluetooth container can stop owning an object during invalidation.
    // The registry must keep the registered object alive until its own reset.
    for (unsigned i = 0; i != controllers.size(); ++i) {
        assert(!weak[i].expired());
        assert(controllers[i].contains(pointers[i]));
        assert(pointers[i]->value == 42);
        assert(!controllers[i].contains(reinterpret_cast<Object *>(1)));
        assert(!controllers[i].contains(static_cast<Object *>(nullptr)));
    }
    controllers[1].reset();
    assert(weak[1].expired());
    assert(!controllers[1].isCurrent(tokens[1]));
    assert(!controllers[1].contains(pointers[1])); // no dereference after release
    assert(controllers[1].size() == 0);
    assert(controllers[0].isCurrent(tokens[0]) && !weak[0].expired());
    assert(controllers[2].isCurrent(tokens[2]) && !weak[2].expired());

    // Reconnection can reuse an identity. A saved request token is still stale.
    auto reused = std::make_shared<Object>();
    Registry session;
    session.add({reused});
    const auto oldRequest = session.generation();
    session.reset();
    session.add({reused});
    assert(session.contains(reused.get()));
    assert(!session.isCurrent(oldRequest));
    assert(session.isCurrent(session.generation()));

    // Repeated reconnects do not accumulate references or affect another device.
    for (unsigned round = 0; round != 1000; ++round) {
        const auto token = controllers[1].generation();
        auto object = std::make_shared<Object>();
        std::weak_ptr<Object> released = object;
        controllers[1].add({object});
        object.reset();
        assert(!released.expired());
        controllers[1].reset();
        assert(released.expired());
        assert(!controllers[1].isCurrent(token));
        assert(controllers[0].isCurrent(tokens[0]));
        assert(controllers[2].isCurrent(tokens[2]));
    }
    std::cout << "GATT ownership, stale identity/token and three-controller isolation passed\n";
}
