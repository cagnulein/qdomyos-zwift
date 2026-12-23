#include "../../src/devices/pelotonbike/pelotonclassicmetrics.h"
#include <cassert>
#include <iostream>
int main() {
    PelotonClassicMetrics m;
    double s[] = {210, 90, 31, 15, 0, 0};
    m.update(s, 0);
    assert(!m.isNew(s));
    s[5] = 1; assert(m.isNew(s)); m.update(s, 0); assert(!m.isNew(s));
    unsigned turns = 0;
    for (int tick = 200; tick <= 900000; tick += 200) {
        s[4] = tick;
        m.update(s, tick);
        turns += m.crankDelta;
    }
    assert(turns == 1350); // 90 rpm for fifteen minutes, not one crank per 200-ms tick.
    unsigned heldTurns = 0;
    double distance = 0;
    for (int tick = 900200; tick <= 902000; tick += 200) {
        m.update(nullptr, tick); heldTurns += m.crankDelta; distance += m.distanceKm;
        assert(m.watts == 210 && m.resistance == 31 && m.active());
    }
    assert(heldTurns == 3 && distance > 0);
    // Real zero is a reading and takes effect immediately, even during the hold window.
    double zero[] = {0, 0, 31, 0, 902000, 1};
    m.update(zero, 902000); assert(m.active() && m.watts == 0 && m.cadence == 0);
    m.update(nullptr, 902200); assert(m.crankDelta == 0 && m.distanceKm == 0);
    s[4] = 903000; m.update(s, 903000);
    m.update(nullptr, 920000); assert(!m.active() && m.watts == 0 && m.cadence == 0);
    assert(m.crankDelta <= 5); // At most the bounded three-second hold, never the long outage.
    s[4] = 920000; m.update(s, 920000);
    assert(m.crankDelta == 0 && m.distanceKm == 0); // No backfill on recovery.
    m.update(s, 920200); assert(m.crankDelta == 0);
    m.update(s, 920400); assert(m.crankDelta == 0);
    m.update(s, 920600); assert(m.crankDelta == 0);
    m.update(s, 920800); assert(m.crankDelta == 1);
    m.update(nullptr, 923200); assert(!m.active() && m.watts == 0);
    std::cout << "Classic hold, real zero, fifteen-minute cadence and no outage backfill passed\n";
}
