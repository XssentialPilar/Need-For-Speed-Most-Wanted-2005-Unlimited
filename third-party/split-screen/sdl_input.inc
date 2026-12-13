// The split-screen input code uses the XInput layout. Read the same SDL slots
// as the game's Xidi bridge so PlayStation and generic pads use the same IDs.
struct SDL_Gamepad;

struct SdlPadApi {
    void (__cdecl* update)();
    void (__cdecl* lock)();
    void (__cdecl* unlock)();
    SDL_Gamepad* (__cdecl* player)(int);
    bool (__cdecl* connected)(SDL_Gamepad*);
    bool (__cdecl* button)(SDL_Gamepad*, int);
    SHORT (__cdecl* axis)(SDL_Gamepad*, int);
    int (__cdecl* realType)(SDL_Gamepad*);
    uint16_t (__cdecl* vendor)(SDL_Gamepad*);
    uint16_t (__cdecl* product)(SDL_Gamepad*);
    const char* (__cdecl* name)(SDL_Gamepad*);
    bool (__cdecl* hasButton)(SDL_Gamepad*, int);
    bool (__cdecl* hasAxis)(SDL_Gamepad*, int);
};

static SdlPadApi ReadSdlPadApi(HMODULE module) {
    return {
        reinterpret_cast<decltype(SdlPadApi::update)>(GetProcAddress(module, "SDL_UpdateGamepads")),
        reinterpret_cast<decltype(SdlPadApi::lock)>(GetProcAddress(module, "SDL_LockJoysticks")),
        reinterpret_cast<decltype(SdlPadApi::unlock)>(GetProcAddress(module, "SDL_UnlockJoysticks")),
        reinterpret_cast<decltype(SdlPadApi::player)>(GetProcAddress(module, "SDL_GetGamepadFromPlayerIndex")),
        reinterpret_cast<decltype(SdlPadApi::connected)>(GetProcAddress(module, "SDL_GamepadConnected")),
        reinterpret_cast<decltype(SdlPadApi::button)>(GetProcAddress(module, "SDL_GetGamepadButton")),
        reinterpret_cast<decltype(SdlPadApi::axis)>(GetProcAddress(module, "SDL_GetGamepadAxis")),
        reinterpret_cast<decltype(SdlPadApi::realType)>(GetProcAddress(module, "SDL_GetRealGamepadType")),
        reinterpret_cast<decltype(SdlPadApi::vendor)>(GetProcAddress(module, "SDL_GetGamepadVendor")),
        reinterpret_cast<decltype(SdlPadApi::product)>(GetProcAddress(module, "SDL_GetGamepadProduct")),
        reinterpret_cast<decltype(SdlPadApi::name)>(GetProcAddress(module, "SDL_GetGamepadName")),
        reinterpret_cast<decltype(SdlPadApi::hasButton)>(GetProcAddress(module, "SDL_GamepadHasButton")),
        reinterpret_cast<decltype(SdlPadApi::hasAxis)>(GetProcAddress(module, "SDL_GamepadHasAxis"))
    };
}

static const SdlPadApi* GetSdlPadApi() {
    const auto module = GetModuleHandleW(L"SDL3.dll");
    if (!module) return nullptr;
    static const auto api = ReadSdlPadApi(module);
    return api.lock && api.unlock && api.player && api.connected ? &api : nullptr;
}

// These are the device types returned by SDL_GetRealGamepadType.
enum PadType { Xbox360 = 2, XboxOne, PS3, PS4, PS5 };

static unlimited_split_screen::PadLayout GetPadLayout(int type, uint16_t vendor, uint16_t product) {
    using unlimited_split_screen::PadLayout;
    if (vendor == 0x054c) {
        // The USB identifiers also cover devices with an unavailable SDL type.
        switch (product) {
        case 0x0268: return PadLayout::DualShock3;
        case 0x05c4: case 0x09cc: case 0x0ba0: return PadLayout::DualShock4;
        case 0x0ce6: case 0x0df2: return PadLayout::DualSense;
        }
    }
    switch (type) {
    case Xbox360: return PadLayout::Xbox360;
    case XboxOne: return PadLayout::Xbox;
    case PS3: return PadLayout::DualShock3;
    case PS4: return PadLayout::DualShock4;
    case PS5: return PadLayout::DualSense;
    default: return PadLayout::Unknown;
    }
}

static bool IsPlayStationPad(int type, uint16_t vendor) {
    return (type >= PS3 && type <= PS5) || vendor == 0x054c;
}

static pad_precision::Raw ReadAxes(const SdlPadApi& sdl, SDL_Gamepad* pad) {
    return {sdl.axis(pad,0), sdl.axis(pad,1), sdl.axis(pad,2), sdl.axis(pad,3),
            sdl.axis(pad,4), sdl.axis(pad,5)};
}

static DWORD ReadGamepad(DWORD index, XINPUT_STATE* state, bool* playStation,
                         pad_precision::Raw* raw = nullptr) {
    if (!state || index >= 4) return ERROR_BAD_ARGUMENTS;
    *state = {};
    const auto* api = GetSdlPadApi();
    if (!api || !api->button || !api->axis) return ERROR_DEVICE_NOT_CONNECTED;
    const auto& sdl = *api;

    sdl.lock();
    auto* pad = sdl.player(static_cast<int>(index));
    const bool connected = pad && sdl.connected(pad);
    if (connected) {
        if (playStation) {
            const int type = sdl.realType ? sdl.realType(pad) : 0;
            *playStation = IsPlayStationPad(type, sdl.vendor ? sdl.vendor(pad) : 0);
        }
        constexpr WORD buttons[] = {
            XINPUT_GAMEPAD_A, XINPUT_GAMEPAD_B, XINPUT_GAMEPAD_X, XINPUT_GAMEPAD_Y,
            XINPUT_GAMEPAD_BACK, 0, XINPUT_GAMEPAD_START, XINPUT_GAMEPAD_LEFT_THUMB,
            XINPUT_GAMEPAD_RIGHT_THUMB, XINPUT_GAMEPAD_LEFT_SHOULDER, XINPUT_GAMEPAD_RIGHT_SHOULDER,
            XINPUT_GAMEPAD_DPAD_UP, XINPUT_GAMEPAD_DPAD_DOWN, XINPUT_GAMEPAD_DPAD_LEFT, XINPUT_GAMEPAD_DPAD_RIGHT
        };
        for (int i = 0; i < static_cast<int>(sizeof(buttons) / sizeof(buttons[0])); ++i) {
            if (buttons[i] && sdl.button(pad, i)) state->Gamepad.wButtons |= buttons[i];
        }
        const auto invertY = [](SHORT axis) { return static_cast<SHORT>(std::min(32767, -static_cast<int>(axis))); };
        const auto trigger = [](SHORT axis) { return static_cast<BYTE>(std::max(0, static_cast<int>(axis)) * 255 / 32767); };
        const auto axes = ReadAxes(sdl,pad);
        if (raw) *raw = axes;
        state->Gamepad.sThumbLX = axes.lx;
        state->Gamepad.sThumbLY = invertY(axes.ly);
        state->Gamepad.sThumbRX = axes.rx;
        state->Gamepad.sThumbRY = invertY(axes.ry);
        state->Gamepad.bLeftTrigger = trigger(axes.lt);
        state->Gamepad.bRightTrigger = trigger(axes.rt);
    }
    sdl.unlock();
    return connected ? ERROR_SUCCESS : ERROR_DEVICE_NOT_CONNECTED;
}

static const char* PadModelName(int type, uint16_t vendor, uint16_t product, const char* reportedName) {
    if (vendor == 0x054c) {
        if (product == 0x0df2) return "DualSense Edge";
        if (type == PS5 || product == 0x0ce6) return "DualSense";
        if (type == PS4 || product == 0x05c4 || product == 0x09cc || product == 0x0ba0)
            return "DualShock 4";
        if (type == PS3 || product == 0x0268) return "DualShock 3";
    }
    if (reportedName && *reportedName) return reportedName;
    if (IsPlayStationPad(type, vendor)) return "PlayStation Controller";
    return (type == XboxOne || type == Xbox360 || vendor == 0x045e) ? "Xbox Controller" : "Controller";
}

static DWORD WINAPI PollGamepad(DWORD index, XINPUT_STATE* state) {
    return ReadGamepad(index, state, nullptr);
}
