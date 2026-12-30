#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include "../../third-party/split-screen/integration.hpp"

namespace UnlimitedPadPrompts {

constexpr char texturePack[] = "GLOBAL\\MWU_PadPrompts.tpk";
constexpr std::uint32_t firstTexture = 0x5c2b0100;

constexpr std::uint32_t Hash(const char* text) {
    std::uint32_t value = 0xffffffffu;
    for (; *text; ++text) value = value * 33u + static_cast<unsigned char>(*text);
    return value;
}

enum class Style { Keyboard, Xbox, PlayStation };

struct Glyph {
    std::uint32_t original;
    const char* xbox;
    const char* playStation;
};

constexpr Glyph glyphs[] = {
    {Hash("PC_KEY_Q"), "XBONE_B", "PS4_CIRCLE"},
    {Hash("PC_KEY_ENTER"), "XBONE_A", "PS4_CROSS"},
    {Hash("PC_KEY_ESC"), "XBONE_B", "PS4_CIRCLE"},
    {Hash("PC_KEY_ESC_FRENCH"), "XBONE_B", "PS4_CIRCLE"},
    {Hash("PC_KEY_1"), "XBONE_Y", "PS4_TRIANGLE"},
    {Hash("PC_KEY_2"), "XBONE_X", "PS4_SQUARE"},
    {Hash("PC_KEY_3"), "XBONE_VIEW", "PS4_SHARE"},
    {Hash("PC_KEY_4"), "XBONE_MENU", "PS4_START"},
    {Hash("PC_ARROW_KEYS"), "XBONE_DPAD", "PS4_DPAD"},
    {Hash("PC_ARROW_KEYS_UP_DOWN"), "XBONE_DPAD_Y", "PS4_DPAD_Y"},
};

constexpr std::uint32_t ChooseTexture(std::uint32_t hash, Style style) {
    const auto alias = hash - firstTexture;
    for (std::uint32_t i = 0; i < std::size(glyphs); ++i) {
        if (hash != glyphs[i].original && alias / 2 != i) continue;
        return style == Style::Keyboard ? glyphs[i].original :
            firstTexture + i * 2 + (style == Style::PlayStation);
    }
    return hash;
}

namespace Detail {

// Keep FEng's original recursive visibility rules. Only the keycap images
// in its PC layouts are substituted, so the hidden console bars stay hidden.
constexpr std::uintptr_t updateObjectSlot = 0x8a2cbc;
constexpr std::uintptr_t nativeUpdate = 0x5b85f0;
constexpr std::uint32_t resourceDirty = 0x400000;
inline unsigned styleOverride = 0;
inline bool installed = false;
inline std::atomic<bool> keyboardEvent{false};
inline std::atomic<bool> splashContinue{false};

struct InputMode {
    Style style = Style::Keyboard;
    int activePad = -1;
    std::array<std::uint32_t, 4> previous{};

    std::uint32_t Update(const std::array<unlimited_split_screen::PromptPad, 4>& pads, bool keyboard, unsigned overrideStyle) {
        int activated = -1;
        std::uint32_t activatedControls = 0;
        for (unsigned i = 0; i < pads.size(); ++i) {
            const auto controls = pads[i].controls;
            const auto pressed = controls & ~previous[i];
            if (pressed && activated == -1) {
                activated = static_cast<int>(i);
                activatedControls = pressed;
            }
            previous[i] = controls;
        }
        if (keyboard) activePad = -1;
        else if (activated >= 0) activePad = activated;
        if (activePad >= 0 && !pads[activePad].connected) activePad = -1;
        style = activePad < 0 ? Style::Keyboard :
            (overrideStyle == 2 || (!overrideStyle && pads[activePad].playStation) ? Style::PlayStation : Style::Xbox);
        return keyboard ? 0 : activatedControls;
    }
};

inline InputMode input;

inline bool KeyboardOrMouseActivity() {
    constexpr int keys[] = {
        VK_UP, VK_DOWN, VK_LEFT, VK_RIGHT, VK_RETURN, VK_ESCAPE, VK_SPACE, VK_BACK,
        VK_TAB, VK_LBUTTON, VK_RBUTTON, 'A', 'D', 'W', 'S', 'Q', 'E', 'C', 'T', 'M', '1', '2', '3', '4'
    };
    static std::array<bool, std::size(keys)> previous{};
    bool activity = false;
    for (std::size_t i = 0; i < previous.size(); ++i) {
        const bool pressed = (GetAsyncKeyState(keys[i]) & 0x8000) != 0;
        activity |= pressed && !previous[i];
        previous[i] = pressed;
    }
    return activity;
}

inline bool IsPackageActive(const char* name) {
    if (*reinterpret_cast<const int*>(0x925e90) != 3) return false;
    auto* frontEnd = *reinterpret_cast<void**>(0x91cadc);
    using Active = bool(__thiscall*)(void*, const char*);
    return frontEnd && reinterpret_cast<Active>(0x516b90)(frontEnd, name);
}

inline bool IsMainMenuActive() {
    return IsPackageActive("MainMenu.fng");
}

inline void ContinueSplash() {
    if (IsPackageActive("MW_LS_Splash.fng"))
        reinterpret_cast<void(__cdecl*)(unsigned)>(0x5a95f0)(VK_RETURN);
}

inline void UpdateInputMode() {
    static ULONGLONG next = 0;
    static bool mainMenuPreviouslyActive = false;
    const auto now = GetTickCount64();
    const bool windowKey = keyboardEvent.exchange(false);
    if (now < next && !windowKey) return;
    next = now + 16;
    DWORD foreground = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &foreground);
    if (foreground != GetCurrentProcessId()) {
        mainMenuPreviouslyActive = false;
        return;
    }

    std::array<unlimited_split_screen::PromptPad, 4> pads;
    for (unsigned i = 0; i < pads.size(); ++i) pads[i] = unlimited_split_screen::ReadPromptPad(i);
    const bool key = KeyboardOrMouseActivity();
    const auto pressed = input.Update(pads, key || windowKey, styleOverride);
    const bool mainMenu = IsMainMenuActive();
    constexpr unsigned south = 0x1000, east = 0x2000;
    if (pressed & south) ContinueSplash();
    if ((pressed & east) && mainMenu && mainMenuPreviouslyActive) {
        // The PC main menu handles its quit confirmation via Q. Share that
        // command with East only here, where the menu's normal Cancel is idle.
        reinterpret_cast<void(__cdecl*)(unsigned)>(0x5a95f0)('Q');
    }
    mainMenuPreviouslyActive = mainMenu;
}

inline bool __fastcall UpdateObject(void* traversal, void*, void* object) {
    using Update = bool(__thiscall*)(void*, void*);
    const auto original = reinterpret_cast<Update>(nativeUpdate);
    if (object) {
        auto* image = static_cast<std::uint8_t*>(object);
        if (*reinterpret_cast<int*>(image + 0x18) == 1) {
            auto& texture = *reinterpret_cast<std::uint32_t*>(image + 0x24);
            const bool quit = texture == glyphs[0].original || texture - firstTexture < 2;
            const auto style = quit && !IsMainMenuActive() ? Style::Keyboard : input.style;
            const auto replacement = ChooseTexture(texture, style);
            if (texture != replacement) {
                texture = replacement;
                *reinterpret_cast<std::uint32_t*>(image + 0x1c) |= resourceDirty;
            }
        }
    }
    return original(traversal, object);
}

} // namespace Detail

inline Style CurrentStyle() {
    return Detail::input.style;
}

inline void NotifyKeyboard() {
    Detail::keyboardEvent.store(true);
}

inline bool HandleSplashEnter(bool repeated) {
    if (!Detail::IsPackageActive("MW_LS_Splash.fng")) return false;
    if (!repeated) Detail::splashContinue.store(true);
    return true;
}

inline void Service() {
    // The window already received this keystroke. A focus change before the
    // next frame must not discard a quick tap of Enter.
    if (Detail::splashContinue.exchange(false)) Detail::ContinueSplash();
    if (Detail::installed) Detail::UpdateInputMode();
}

inline bool Install(HMODULE executable, const wchar_t* settingsFile) {
    using namespace Detail;
    if (reinterpret_cast<std::uintptr_t>(executable) != 0x400000) return false;
    const auto pack = GetFileAttributesA(texturePack);
    if (pack == INVALID_FILE_ATTRIBUTES || (pack & FILE_ATTRIBUTE_DIRECTORY)) return false;
    styleOverride = GetPrivateProfileIntW(L"Controller", L"PromptStyle", 0, settingsFile);
    if (styleOverride > 2) styleOverride = 0;

    auto* slot = reinterpret_cast<std::uintptr_t*>(updateObjectSlot);
    if (*slot != nativeUpdate) return false;
    DWORD previous = 0;
    if (!VirtualProtect(slot, sizeof *slot, PAGE_READWRITE, &previous)) return false;
    *slot = reinterpret_cast<std::uintptr_t>(&UpdateObject);
    DWORD ignored = 0;
    VirtualProtect(slot, sizeof *slot, previous, &ignored);
    installed = true;
    return true;
}

} // namespace UnlimitedPadPrompts
