#pragma once

#include <cstdint>
#include <utility>
#include <vector>

// Reference owns the native object and exposes data(). No incoming pointer is
// dereferenced during membership checks. Used only on Qt's serial LE queue.
template<class Reference> class QZGattRegistry {
public:
    using Token = std::uint64_t;
    Token generation() const { return epoch; }
    bool isCurrent(Token token) const { return token == epoch; }
    void add(Reference reference) { entries.push_back(std::move(reference)); }
    template<class Pointer> bool contains(Pointer pointer) const {
        if (!pointer) return false;
        for (const auto &entry : entries)
            if (entry.data() == pointer) return true;
        return false;
    }
    void reset() { ++epoch; entries.clear(); }
    std::size_t size() const { return entries.size(); }
private:
    Token epoch = 1;
    std::vector<Reference> entries;
};
