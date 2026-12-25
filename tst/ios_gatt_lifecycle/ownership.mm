#import <Foundation/Foundation.h>
#include "../../qt-patches/ios/5.15.2/qtconnectivity/src/bluetooth/osx/qzgattregistry_p.h"
#include <cassert>
#include <iostream>

static unsigned deallocations = 0;
@interface WatchedGattObject : NSObject
@end
@implementation WatchedGattObject
- (void)dealloc { ++deallocations; [super dealloc]; }
@end

// Exercise the registry with manual Objective-C ownership, as in Qt's
// ObjCStrongReference. This does not emulate CoreBluetooth or radio callbacks.
struct RetainedObject {
    NSObject *object;
    explicit RetainedObject(NSObject *value) : object([value retain]) {}
    RetainedObject(const RetainedObject &other) : object([other.object retain]) {}
    ~RetainedObject() { [object release]; }
    NSObject *data() const { return object; }
};

int main()
{
    QZGattRegistry<RetainedObject> registry;
    NSObject *pointer = nil;
    @autoreleasepool {
        pointer = [[[WatchedGattObject alloc] init] autorelease];
        registry.add(RetainedObject(pointer));
    }
    assert(deallocations == 0); // autorelease pool drained; registry owns it
    assert(registry.contains(pointer));
    assert(!registry.contains(reinterpret_cast<NSObject *>(1)));
    const auto token = registry.generation();
    registry.reset();
    assert(deallocations == 1);
    assert(!registry.isCurrent(token));
    assert(!registry.contains(pointer)); // raw identity comparison only
    registry.reset();
    assert(deallocations == 1);
    std::cout << "Objective-C++ registry retain/release and stale-pointer checks passed\n";
}
