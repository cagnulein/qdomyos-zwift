// SPDX-License-Identifier: GPL-3.0-or-later
// Synthetic protocol regression cases inspired by T.J. Chapman's capture analysis.
// These are not the original JSONL recordings; those will be added after receipt.
#include "../../src/virtualdevices/ifitvirtualbikeprotocol.h"
#include <cassert>
#include <iostream>

using namespace ifitbike;

Bytes bitmapFor(const std::vector<int> &ids) {
    if (ids.empty()) return {0};
    const int size = ids.back() / 8 + 1;
    Bytes b(size + 1, 0);
    b[0] = uint8_t(size);
    for (int id : ids) b[1 + id / 8] |= uint8_t(1 << (id % 8));
    return b;
}

Bytes request(const Fields &writes, const std::vector<int> &reads) {
    std::vector<int> ids;
    for (const auto &w : writes) ids.push_back(w.first);
    Bytes payload = bitmapFor(ids);
    for (const auto &w : writes) payload.insert(payload.end(), w.second.begin(), w.second.end());
    const Bytes bitmap = bitmapFor(reads);
    payload.insert(payload.end(), bitmap.begin(), bitmap.end());
    const uint8_t len = uint8_t(payload.size() + 4);
    Bytes m{2,4,2,len,7,len,2};
    m.insert(m.end(), payload.begin(), payload.end());
    m.push_back(checksum(m,4,m.size()));
    return m;
}

Request parse(const Bytes &m) {
    Assembler a;
    Bytes assembled;
    const auto packets = chunks(m);
    for (size_t i = 0; i < packets.size(); ++i)
        assert(a.feed(packets[i], assembled) ==
               (i + 1 == packets.size() ? Assembler::Complete : Assembler::Incomplete));
    assert(assembled == m);
    Request out;
    assert(decode(assembled,out));
    return out;
}

int main() {
    Session s;
    Telemetry t;
    t.watts = 210; t.cadence = 85; t.speed = 32.5; t.distanceKm = 1.234; t.kcal = 20;
    auto setup = parse(request({{35,{0x58,0x02}},{71,{0x58,0x02}}},{}));
    s.apply(setup,1000);
    assert(s.compose(setup.reads,t,1000) == (Bytes{1,4,2,5,7,5,2,2,0x10}));
    assert(s.compose({35,71},t,1000) == reply({0x58,2,0x58,2}));

    const std::vector<int> readIds{7,22,35,95,100,116};
    const auto multi = chunks(request({},readIds));
    assert(multi.size() == 3);
    const auto read = parse(request({},readIds));
    assert(read.reads == readIds);
    assert(s.compose(read.reads,t,1000).size() == 32);
    assert(multi.back()[8] == 0x95); // checksum, NOT the serial-number command
    assert(s.compose({7,22,100,116},t,1000).size() == 29);
    assert(s.compose({117},t,1000).empty());

    auto res = parse(request({{2,{0x34,0x0c}}},{})); // 31.24%, actual level 5.
    assert(littleEndian(res.writes.at(2)) == 3124);
    assert(legacyResistance(3124) == 11);
    assert(legacyResistance(9999) == 38);
    assert(legacyResistance(10001) == -1);
    s.apply(res,1000);
    const auto active = parse(request({{12,{2}}},{}));
    assert(active.writes.count(2) == 0);
    s.apply(active,1000);
    const std::vector<int> telemetry{2,3,4,5,10,12,15,16,20,21,36,46,54,71,96,103};
    const auto response = s.compose(telemetry,t,3000);
    assert(response.size() == 48);
    assert(response.back() == checksum(response,4,response.size()-1));
    assert(response[8] == 0x34 && response[9] == 0x0c);
    assert(response[10] == 210 && response[11] == 0);
    assert(response[16] == 85 && response[17] == 0);
    assert(response[22] == 2);
    assert(response[23] == 2 && response[24] == 0);
    assert(s.compose({10,16,46,54,71,96,103},t,3000).size() == 26);

    s.apply(parse(request({{12,{3}}},{})),4000);
    assert(s.mode() == 3 && s.elapsedSeconds(9000) == 3);
    s.apply(parse(request({{12,{13}}},{})),9000);
    assert(s.mode() == 13 && s.elapsedSeconds(11000) == 5);
    s.apply(parse(request({{12,{4}}},{})),12000);
    assert(s.mode() == 4 && s.elapsedSeconds(15000) == 0);

    auto invalid = request({{2,{0x34,0x0c}}},{});
    invalid.back() ^= 1;
    Request bad;
    assert(!decode(invalid,bad) && bad.writes.empty());
    Assembler a;
    Bytes assembled;
    assert(a.feed(multi.front(),assembled) == Assembler::Incomplete);
    assert(a.feed(multi.back(),assembled) == Assembler::Invalid);
    assert(assembled.empty());
    assert(a.feed(multi[1],assembled) == Assembler::Invalid);
    s.reset();
    assert(s.mode() == 2 && s.elapsedSeconds(15000) == 0);
    assert(s.compose({2},t,15000) == reply({0,0}));
    std::cout << "iFIT synthetic protocol regression cases passed\n";
}
