#pragma once

#include <cmath>
#include <cstdint>
#include <cstring>

namespace mw_tachometer {

// PC 1.3 selects the first dial strictly larger than the engine limit.
// The red sector uses discrete FEng settings per 500 RPM band (0x57c000).
struct Dial {
    std::uint32_t raceLines00, dragLines;
    float highestBand;
    float raceSector[5], dragSector[5];
};

inline constexpr Dial dials[] = {
    {0xcf40149f, 0x0764b24b, 6500, {164.5f, 149.5f, 131.5f, 113.5f, 113.5f}, {39.25f, 32.25f, 26, 19.25f, 19.25f}},
    {0x1e9f1e20, 0x0b6f436c, 7500, {165, 152, 138, 123, 110}, {40, 34, 28.25f, 22.5f, 17.25f}},
    {0x6dfe27a1, 0x0f79d48d, 8500, {166, 154, 140.5f, 127, 115}, {42, 37, 32.25f, 27, 22}},
    {0x92eaa5c9, 0xde634915, 9500, {167, 156, 145, 134, 123}, {41.5f, 37, 31.5f, 27, 22.75f}}
};

inline std::uint32_t LinesFor(const Dial& dial, bool drag, std::uint32_t current) {
    for (const auto& source : dials) {
        if (drag) {
            if (current == source.dragLines) return dial.dragLines;
        } else {
            // Preserve the selected %d_LINES_%02d style, including 10 (hash multiplier 33).
            const auto suffix = current - source.raceLines00;
            if (suffix <= 9 || suffix == 33) return dial.raceLines00 + suffix;
        }
    }
    return 0; // Unknown custom artwork.
}

template<class T>
T Read(const void* object, unsigned offset) {
    T value;
    std::memcpy(&value, static_cast<const unsigned char*>(object) + offset, sizeof value);
    return value;
}

// The shared resource loader uses the first car. Match the markings to the
// actual instrument before its native update, including after restarts. Use
// the instrument's own objects, never a global package or the car's speed.
template<class Lookup, class SetTexture, class SetSector>
void Align(const void* hud, std::uintptr_t base, Lookup lookup, SetTexture setTexture, SetSector setSector) {
    const bool drag = Read<int>(hud, 0x20) == 2;
    const auto* tach = Read<void*>(hud, drag ? 0x2c8 : 0x2c4);
    if (!tach || Read<std::uintptr_t>(tach, 0) != base + (drag ? 0x4a261c : 0x4a2260)) return;
    const float maximum = Read<float>(tach, 0x5c);
    const float redline = Read<float>(tach, 0x58);
    if (!std::isfinite(maximum) || maximum <= 0 || !std::isfinite(redline) ||
        redline <= 0 || redline > maximum) return;
    auto* lines = Read<void*>(tach, drag ? 0x4c : 0x44);
    if (!lines || Read<unsigned>(lines, 0x18) != 1 || Read<unsigned>(lines, 0x10) != 0x309878bc) return;
    const auto& dial = dials[maximum < 7000 ? 0 : maximum < 8000 ? 1 : maximum < 9000 ? 2 : 3];
    const auto current = Read<std::uint32_t>(lines, 0x24);
    const auto wanted = LinesFor(dial, drag, current);
    if (!wanted) return;
    if (wanted != current) {
        if (!lookup(wanted, 0, 0)) return;
        setTexture(lines, wanted);
    }
    auto* sector = Read<void*>(tach, drag ? 0x48 : 0x50);
    if (!sector || Read<unsigned>(sector, 0x10) != 0xcdfce1b0) return;
    const auto* transform = Read<void*>(sector, 0x2c);
    if (!transform) return;
    unsigned band = 0;
    while (band < 4 && redline < dial.highestBand - 500.f * band) ++band;
    const float setting = (drag ? dial.dragSector : dial.raceSector)[band];
    if (Read<float>(transform, 0x8c) != setting) setSector(sector, setting);
}

} // namespace mw_tachometer
