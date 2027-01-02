#include "../../qt-patches/ios/5.15.2/qtconnectivity/src/bluetooth/osx/qzgattregistry_p.h"
#include <cassert>
#include <memory>
#include <iostream>

struct Reference {
    std::shared_ptr<int> object;
    int *data() const { return object.get(); }
};
int main() {
    // Separate native managers for Polar, Wahoo and an unaffected controller.
    QZGattRegistry<Reference> polar, wahoo, click;
    QZGattRecovery polarRecovery, wahooRecovery;
    auto hr = std::make_shared<int>(65);
    auto trainer = std::make_shared<int>(200);
    auto controller = std::make_shared<int>(1);
    polar.add({hr}); wahoo.add({trainer}); click.add({controller});
    auto hrToken = polar.generation(), trainerToken = wahoo.generation();
    auto clickToken = click.generation();
    assert(polarRecovery.begin());
    polar.reset();
    assert(wahooRecovery.begin());
    wahoo.reset();
    assert(!polarRecovery.begin()); // duplicate Resetting must not repeat cleanup
    assert(!wahooRecovery.begin());
    assert(!polar.contains(hr.get()) && !polar.isCurrent(hrToken));
    assert(!wahoo.contains(trainer.get()) && !wahoo.isCurrent(trainerToken));
    assert(click.contains(controller.get()) && click.isCurrent(clickToken));
    // PoweredOn retrieves fresh GATT objects before requests may use new handles.
    polarRecovery.finish(); wahooRecovery.finish();
    auto newHr = std::make_shared<int>(70), newTrainer = std::make_shared<int>(210);
    polar.add({newHr}); wahoo.add({newTrainer});
    assert(polar.contains(newHr.get()) && !polar.contains(hr.get()));
    assert(wahoo.contains(newTrainer.get()) && !wahoo.contains(trainer.get()));
    assert(!polar.isCurrent(hrToken) && !wahoo.isCurrent(trainerToken));
    // A subsequent reset can begin another recovery after PoweredOn.
    assert(wahooRecovery.begin()); wahooRecovery.finish();
    // Same numeric code, different domains: local cancellation must not detach.
    assert(!qzGattAuthorizationFailure(false, 5));
    assert(!qzGattAuthorizationFailure(false, 15));
    assert(qzGattAuthorizationFailure(true, 5));
    assert(qzGattAuthorizationFailure(true, 15));
    assert(!qzGattAuthorizationFailure(true, 0));
    std::cout << "Polar/Wahoo reset, stale objects/requests and error domains passed\n";
}
