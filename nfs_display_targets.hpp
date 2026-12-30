#pragma once

namespace {
namespace display_targets {

constexpr std::uintptr_t modeSlot = 0x50181c;
constexpr std::uintptr_t presetCall = 0x2dfa15;
constexpr std::uintptr_t preset = 0x2df8f0;

bool HasSurface() {
    return trackedDevice && requestedDisplay.BackBufferWidth && requestedDisplay.BackBufferHeight;
}

// On the first run, the game can select a quality preset *after* CreateDevice.
// It also selects 640x480 or 800x600 without resizing the swap chain. Keep
// its quality settings, but retain the resolution used to create the device
// before the game saves the preset. Never intercept a manual Video change.
template<class Configure>
void ApplyStartupPreset(Configure configure) {
    auto& slot = GameValue<unsigned>(modeSlot);
    const auto initial = slot;
    configure();
    if (!HasSurface() || initial >= 6 || slot == initial ||
        !GameValue<unsigned>(0x53dbec + initial * sizeof(unsigned))) return;
    if (LogFile log; log.file)
        std::fprintf(log.file, "Display: startup preset mode=%u retained=%u backbuffer=%ux%u\n",
                     slot, initial, requestedDisplay.BackBufferWidth, requestedDisplay.BackBufferHeight);
    slot = initial;
}

inline void __cdecl ConfigureStartup() {
    ApplyStartupPreset(GameFunction<void (__cdecl*)()>(preset));
}

// World360 requests the source size again when it allocates color, depth and
// post-process targets. Its menu slot can be stale during a reset, and a
// borderless backbuffer can legitimately have a different aspect ratio.
// RecordDisplayMode commits the surface dimensions only on a successful
// creation/reset. Leave the retail lookup in place before that point.
void __fastcall WorldSize(void* video, void*, UINT* width, UINT* height) {
    GameFunction<void (__thiscall*)(void*, UINT*, UINT*)>(0x2c27d0)(video, width, height);
    if (!HasSurface()) return;
    const auto w = requestedDisplay.BackBufferWidth;
    const auto h = requestedDisplay.BackBufferHeight;
    if (*width == w && *height == h) return;
    if (LogFile log; log.file)
        std::fprintf(log.file, "World360: target size %ux%u -> %ux%u (mode=%u)\n",
                     *width, *height, w, h, GameValue<unsigned>(modeSlot));
    *width = w;
    *height = h;
}

bool InstallWorldSize(std::uintptr_t image) {
    // Only the size query inside the verified renderer's target calculation.
    // Do not replace the engine's general resolution-selection function.
    auto* site = reinterpret_cast<unsigned char*>(image + 0x3c45c);
    constexpr unsigned char expected[] = {0xb8,0xd0,0x27,0x6c,0x00,0xff,0xd0};
    if (std::memcmp(site, expected, sizeof(expected))) return false;
    const auto replacement = &WorldSize;
    static_assert(sizeof(replacement) == 4);
    return WriteCodeBytes(site + 1, &replacement, sizeof(replacement));
}

} // namespace display_targets
} // namespace
