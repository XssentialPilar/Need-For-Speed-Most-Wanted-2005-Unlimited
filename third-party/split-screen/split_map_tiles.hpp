#pragma once

#include <cstdint>

namespace split_map {

struct Tile {
    int id;
    void* buffer;
    int length;
};

// The game has 64 source pointers at 0x48..0x147. Keep request order for
// allocation priority and use a bit per source for membership checks.
inline constexpr int sources = 64;
inline constexpr int maxRequested = 4 * 4;
inline constexpr int slots = maxRequested + 1;

inline std::uint64_t Bit(int id) {
    return static_cast<unsigned>(id) < sources ? std::uint64_t{1} << id : 0;
}

struct Request {
    short ids[maxRequested];
    int count = 0;
    std::uint64_t mask = 0;

    void Append(const short* sectors) {
        for (int i = 0; i < 4 && count < maxRequested; ++i) {
            const auto bit = Bit(sectors[i]);
            if (bit && !(mask & bit)) {
                ids[count++] = sectors[i];
                mask |= bit;
            }
        }
    }
};

struct Resident {
    short ids[slots];
    int count = 0;
    std::uint64_t mask = 0;
    bool evict = false;

    // Recheck live buffers on every update so a reused manager, eviction or
    // failed allocation can never produce a stale cache hit.
    Resident(const Tile* tiles, int slotCount, const Request& requested) {
        for (int i = 0; i < slotCount; ++i) {
            if (!tiles[i].buffer) continue;
            const auto bit = Bit(tiles[i].id);
            if (requested.mask & bit) {
                ids[count++] = static_cast<short>(tiles[i].id);
                mask |= bit;
            } else evict = true;
        }
    }
};

} // namespace split_map
