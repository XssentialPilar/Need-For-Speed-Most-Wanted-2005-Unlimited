// Run through test_tachometer.ps1 against a verified PC 1.3 executable.
// Map the image without starting the game. Exercise only its two pure dial
// calculations, including the native x87 rounding and the dial scale lookup.
#define NOMINMAX
#include <windows.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include "../../src/runtime/nfs_game_layout.h"
#include "../../src/ui/nfs_tachometer.hpp"

namespace {
unsigned samples;

using mw_tachometer::Read;
template<class T>
void Put(unsigned char* object, unsigned offset, T value) {
    std::memcpy(object + offset, &value, sizeof value);
}

void Require(bool ok, const char* message) {
    if (ok) return;
    std::fprintf(stderr, "FAIL %s\n", message);
    std::exit(1);
}

void CheckHud(bool drag) {
    const auto hash = reinterpret_cast<unsigned (__cdecl*)(const char*)>(0x460bf0);
    const auto objectHash = reinterpret_cast<unsigned (__cdecl*)(const char*)>(0x5af1c0);
    const auto setRpm = reinterpret_cast<void (__thiscall*)(void*, float)>(drag ? 0x5a1230 : 0x59eb30);
    const auto setLimits = reinterpret_cast<void (__thiscall*)(void*, float, float)>(drag ? 0x5a1240 : 0x59eb40);
    const auto texture = reinterpret_cast<void (__cdecl*)(void*, unsigned)>(0x515b90);
    const auto sector = reinterpret_cast<void (__cdecl*)(void*, float)>(0x514fb0);
    unsigned char hud[0x334]{}, tach[0x100]{}, lines[0x80]{}, red[0x80]{}, transform[0x100]{};
    Put(hud, 0x20, drag ? 2 : 1);
    Put(hud, drag ? 0x2c8 : 0x2c4, tach);
    Put(tach, 0, drag ? 0x8a261c : 0x8a2260);
    Put(tach, drag ? 0x4c : 0x44, lines);
    Put(tach, drag ? 0x48 : 0x50, red);
    Put(lines, 0x18, 1);
    Put(lines, 0x10, objectHash("TAC_Lines_7500"));
    Put(red, 0x10, objectHash("RPM_REDLINE"));
    Put(red, 0x2c, transform);
    auto artwork = [&](int scale, int style) {
        char name[64];
        if (drag) std::snprintf(name, sizeof name, "DRAG_RPM_%d_LINES", scale);
        else std::snprintf(name, sizeof name, "%d_LINES_%02d", scale, style);
        return hash(name);
    };
    unsigned available = 0, lookups = 0;
    auto align = [&] {
        mw_tachometer::Align(hud, 0x400000, [&](unsigned wanted, int, int) {
            ++lookups;
            return wanted == available;
        }, texture, sector);
    };
    const auto scale = reinterpret_cast<float (__cdecl*)(float)>(0x569730);
    unsigned cases = 0;
    for (int style = 0; style <= (drag ? 0 : 10); ++style) {
        for (int source : {7000, 8000, 9000, 10000}) {
            for (float limit : {6499.f, 6999.99f, 7000.f, 7300.f, 7999.99f, 8000.f, 8500.f,
                                8999.99f, 9000.f, 9900.f, 10000.f, 11000.f}) {
                available = artwork(int(scale(limit)), style);
                Put(lines, 0x24, artwork(source, style));
                setLimits(tach + 0x30, limit - 500, limit);
                Put(transform, 0x8c, -1.f);
                for (float rpm : {0.f, 850.f, limit, 3500.f, 2000.f, 900.f, 0.f}) {
                    setRpm(tach + 0x30, rpm);
                    align();
                    Require(Read<float>(tach, 0x54) == rpm, "changed RPM");
                    Require(Read<unsigned>(lines, 0x24) == available, "scale or style");
                    Require(Read<float>(transform, 0x8c) > 0, "red sector");
                    Put(lines, 0x1c, 0);
                    Put(red, 0x1c, 0);
                    lookups = 0;
                    align();
                    Require(!lookups && !Read<int>(lines, 0x1c) && !Read<int>(red, 0x1c), "repeated update");
                    ++cases;
                }
            }
        }
    }
    for (float redline : {7499.f, 7500.f, 7000.f, 6999.f}) {
        setLimits(tach + 0x30, redline, 7900);
        available = artwork(8000, 0);
        Put(lines, 0x24, available);
        align();
        const float expected = redline >= 7500 ? (drag ? 40.f : 165.f) :
                               redline >= 7000 ? (drag ? 34.f : 152.f) : (drag ? 28.25f : 138.f);
        Require(Read<float>(transform, 0x8c) == expected, "redline boundary");
    }
    available = 0;
    Put(lines, 0x24, artwork(7000, 0));
    Put(transform, 0x8c, -1.f);
    align();
    Require(Read<unsigned>(lines, 0x24) == artwork(7000, 0) && Read<float>(transform, 0x8c) == -1, "missing texture");
    lookups = 0;
    available = artwork(9000, 0);
    for (float limit : {0.f, -1.f, NAN, INFINITY, 5500.f}) {
        setLimits(tach + 0x30, 6000, limit);
        align();
    }
    setLimits(tach + 0x30, 8200, 8600);
    Put(lines, 0x24, hash("CUSTOM_DIAL"));
    align();
    Require(!lookups && Read<unsigned>(lines, 0x24) == hash("CUSTOM_DIAL") &&
            Read<float>(transform, 0x8c) == -1, "custom or invalid instrument");
    std::printf("PASS %u %s dial updates, native setters, style, redline and fallback checks\n",
                cases, drag ? "drag" : "race");
}

void Check(float rpm, float maximum, float scale) {
    const auto race = reinterpret_cast<float (__cdecl*)(float, float)>(0x57a670);
    const auto drag = reinterpret_cast<float (__thiscall*)(void*, float, float)>(0x5699f0);
    const float normalAngle = race(rpm, maximum);
    const float dragAngle = drag(nullptr, rpm, maximum);
    const float expected = std::clamp(rpm / scale, 0.f, 1.f);
    if (!(std::abs(normalAngle - (66.f + expected * 228.f)) < .0001f &&
          std::abs(dragAngle - (-43.f + expected * 87.5f)) < .0001f)) {
        std::fprintf(stderr, "FAIL rpm=%g max=%g scale=%g race=%g drag=%g\n",
                     rpm, maximum, scale, normalAngle, dragAngle);
        std::exit(1);
    }
    samples += 2;
}
}

int wmain(int argc, wchar_t** argv) {
    static_assert(sizeof(void*) == 4);
    if (argc != 2) return 2;
    const auto module = LoadLibraryExW(argv[1], nullptr, DONT_RESOLVE_DLL_REFERENCES);
    if (!module) return 2;
    if (reinterpret_cast<uintptr_t>(module) != 0x400000) return 3;
    const auto* base = reinterpret_cast<const unsigned char*>(module);
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS32*>(base +
        reinterpret_cast<const IMAGE_DOS_HEADER*>(base)->e_lfanew);
    if (!MwGameHeader(nt) || !MwGameSections(reinterpret_cast<const IMAGE_SECTION_HEADER*>(nt + 1)))
        return 2;
    CheckHud(false);
    CheckHud(true);
    for (float maximum : {6500.f, 7000.f, 7001.f, 7500.f, 8000.f, 8001.f,
                          8500.f, 9000.f, 9001.f, 9500.f, 10000.f, 11000.f}) {
        const float scale = maximum < 7000 ? 7000 : maximum < 8000 ? 8000 :
                            maximum < 9000 ? 9000 : 10000;
        for (int rpm = 0; rpm <= 12000; ++rpm) Check(float(rpm), maximum, scale);
        for (int rpm = 12000; rpm >= 0; --rpm) Check(float(rpm), maximum, scale);
        // Idle, launch, upshift, rev limit, engine braking, downshift, stop.
        for (float rpm : {0.f, 850.f, 900.f, 3500.f, 6200.f, 3950.f, maximum,
                          maximum + 50, maximum - 30, 4000.f, 5400.f, 850.f, 0.f, -1.f})
            Check(rpm, maximum, scale);
    }
    for (int hz : {30, 40, 60, 90, 120, 144, 240}) {
        for (int tick = 0; tick <= hz * 10; ++tick) {
            const float t = float(tick) / float(10 * hz);
            Check(850.f + 5950.f * t, 6800, 7000);
            Check(7900.f - 7000.f * t, 7900, 8000);
            Check(950, 8400, 9000);
            Check(tick % 2 ? 9950.f : 0.f, 9950, 10000);
        }
    }
    std::printf("PASS %u native angle checks: race and drag, 12 limits, both directions, four interleaved streams\n", samples);
    return 0;
}
