// ---------------------------------------------------------------- split screen player input (both players)
// included from main.cpp

enum PadInput {
    PI_NONE = 0, PI_A, PI_B, PI_X, PI_Y, PI_LB, PI_RB, PI_BACK, PI_START, PI_LS, PI_RS,
    PI_DUP, PI_DDOWN, PI_DLEFT, PI_DRIGHT, PI_LT, PI_RT,
    PI_LSL, PI_LSR, PI_LSU, PI_LSD, PI_RSL, PI_RSR, PI_RSU, PI_RSD, PI_COUNT
};
static const char* const kPadIds[PI_COUNT] = {
    "NONE", "A", "B", "X", "Y", "LB", "RB", "BACK", "START", "LS", "RS",
    "DUP", "DDOWN", "DLEFT", "DRIGHT", "LT", "RT",
    "LSLEFT", "LSRIGHT", "LSUP", "LSDOWN", "RSLEFT", "RSRIGHT", "RSUP", "RSDOWN" };
static const char* const kPadNames[PI_COUNT] = {
    "-", "A", "B", "X", "Y", "LB", "RB", "Back", "Start", "Left Stick Click", "Right Stick Click",
    "D-Pad Up", "D-Pad Down", "D-Pad Left", "D-Pad Right", "LT", "RT",
    "Left Stick Left", "Left Stick Right", "Left Stick Up", "Left Stick Down",
    "Right Stick Left", "Right Stick Right", "Right Stick Up", "Right Stick Down" };
static const WORD kPadButtonMask[PI_DRIGHT + 1] = {
    0, XINPUT_GAMEPAD_A, XINPUT_GAMEPAD_B, XINPUT_GAMEPAD_X, XINPUT_GAMEPAD_Y,
    XINPUT_GAMEPAD_LEFT_SHOULDER, XINPUT_GAMEPAD_RIGHT_SHOULDER, XINPUT_GAMEPAD_BACK, XINPUT_GAMEPAD_START,
    XINPUT_GAMEPAD_LEFT_THUMB, XINPUT_GAMEPAD_RIGHT_THUMB,
    XINPUT_GAMEPAD_DPAD_UP, XINPUT_GAMEPAD_DPAD_DOWN, XINPUT_GAMEPAD_DPAD_LEFT, XINPUT_GAMEPAD_DPAD_RIGHT };

struct BindAction { const char* name; const char* id; int channel; int defPad; int defKey[4]; };
static const BindAction kActions[] = {
    // name               id              ch  pad        P1 key        P2 key    P3 key   P4 key (numpad)
    { "Accelerate",      "Gas",          0,  PI_RT,    { VK_UP,      'W',      'I',     VK_NUMPAD8 } },
    { "Brake / Reverse", "Brake",        1,  PI_LT,    { VK_DOWN,    'S',      'K',     VK_NUMPAD5 } },
    { "Steer Left",      "SteerLeft",    2,  PI_LSL,   { VK_LEFT,    'A',      'J',     VK_NUMPAD4 } },
    { "Steer Right",     "SteerRight",   3,  PI_LSR,   { VK_RIGHT,   'D',      'L',     VK_NUMPAD6 } },
    { "Handbrake",       "Handbrake",    4,  PI_A,     { VK_SPACE,   'F',      'H',     VK_NUMPAD0 } },
    { "Nitrous",         "Nitrous",      6,  PI_B,     { VK_LMENU,   'Q',      'U',     VK_NUMPAD7 } },
    { "Shift Up",        "ShiftUp",      8,  PI_RB,    { VK_LSHIFT,  'X',      'P',     VK_ADD } },
    { "Shift Down",      "ShiftDown",    7,  PI_LB,    { VK_LCONTROL,'Z',      'Y',     VK_SUBTRACT } },
    { "Change Camera",   "Camera",       15, PI_Y,     { 'C',        'V',      'N',     VK_DIVIDE } },
    { "Look Back",       "LookBack",     16, PI_RS,    { 'T',        VK_TAB,   'M',     VK_MULTIPLY } },
    { "Reset Car",       "Reset",        9,  PI_BACK,  { 'R',        'G',      'B',     VK_DECIMAL } },
    { "Pause",           "Pause",        18, PI_START, { VK_ESCAPE,  0,        0,       0 } },
};
static const int NUM_BIND = sizeof(kActions) / sizeof(kActions[0]);
static const int MAX_PLAYERS = 4;
static int g_padBind[MAX_PLAYERS][NUM_BIND];
static int g_keyBind[MAX_PLAYERS][NUM_BIND];
static int g_dev[MAX_PLAYERS] = { -1, 1, 2, 3 };   // per player: -1 keyboard, 0..3 XInput controller
static int g_gamePad = -1;                // XInput pad that the game's own input (port 0) also reads

static float PadValue(const XINPUT_GAMEPAD& p, int code, const pad_precision::Axes& a) {
    if (code <= PI_NONE || code >= PI_COUNT) return 0.f;
    if (code <= PI_DRIGHT) return (p.wButtons & kPadButtonMask[code]) ? 1.f : 0.f;
    switch (code) {
        case PI_LT: return a.lt;
        case PI_RT: return a.rt;
        case PI_LSL: return std::max(0.f,-a.lx);
        case PI_LSR: return std::max(0.f, a.lx);
        case PI_LSU: return std::max(0.f,-a.ly);
        case PI_LSD: return std::max(0.f, a.ly);
        case PI_RSL: return std::max(0.f,-a.rx);
        case PI_RSR: return std::max(0.f, a.rx);
        case PI_RSU: return std::max(0.f,-a.ry);
        case PI_RSD: return std::max(0.f, a.ry);
    }
    return 0.f;
}

static bool GameHasFocus() {
    DWORD pid = 0; GetWindowThreadProcessId(GetForegroundWindow(), &pid);
    return pid == GetCurrentProcessId();
}
static bool KeyDown(int vk) { return vk > 0 && vk < 256 && (GetAsyncKeyState(vk) & 0x8000) != 0; }

static const char* KeyName(int vk, char* buf, int n) {
    if (vk <= 0) { snprintf(buf, n, "-"); return buf; }
    switch (vk) {
        case VK_LEFT: return "Left Arrow"; case VK_RIGHT: return "Right Arrow";
        case VK_UP: return "Up Arrow"; case VK_DOWN: return "Down Arrow";
        case VK_PRIOR: return "Page Up"; case VK_NEXT: return "Page Down";
        case VK_INSERT: return "Insert"; case VK_DELETE: return "Delete";
        case VK_HOME: return "Home"; case VK_END: return "End";
        case VK_LCONTROL: return "Left Ctrl"; case VK_RCONTROL: return "Right Ctrl";
        case VK_LSHIFT: return "Left Shift"; case VK_RSHIFT: return "Right Shift";
        case VK_LMENU: return "Left Alt"; case VK_RMENU: return "Right Alt";
    }
    UINT sc = MapVirtualKeyA(vk, 0 /*MAPVK_VK_TO_VSC*/);
    if (sc && GetKeyNameTextA((LONG)(sc << 16), buf, n) > 0) return buf;
    snprintf(buf, n, "Key 0x%02X", vk);
    return buf;
}

static void ResetBindings(int pl) {
    for (int i = 0; i < NUM_BIND; ++i) {
        g_padBind[pl][i] = kActions[i].defPad;
        g_keyBind[pl][i] = kActions[i].defKey[pl];
    }
}

static const wchar_t* const kSecDev[MAX_PLAYERS]  = { L"Player1", L"Player2", L"Player3", L"Player4" };
static const wchar_t* const kSecPad[MAX_PLAYERS]  = { L"Player1Controller", L"Player2Controller", L"Player3Controller", L"Player4Controller" };
static const wchar_t* const kSecKey[MAX_PLAYERS]  = { L"Player1Keyboard", L"Player2Keyboard", L"Player3Keyboard", L"Player4Keyboard" };
static const int kDefDev[MAX_PLAYERS] = { -1, 1, 2, 3 };

static void ReadControlBinding(const wchar_t* section, const wchar_t* key, wchar_t (&value)[64]) {
    wchar_t original[64]{};
    GetPrivateProfileStringW(section, key, L"", original, std::size(original), g_ctlIni);
    if (g_ctlUserIni[0]) GetPrivateProfileStringW(section, key, original, value, std::size(value), g_ctlUserIni);
    else wcscpy(value, original);
}
static void LoadBindings() {
    wchar_t b[64], keyName[32];
    for (int pl = 0; pl < MAX_PLAYERS; pl++) {
        ResetBindings(pl);
        ReadControlBinding(kSecDev[pl], L"Device", b);
        g_dev[pl] = b[0] ? static_cast<int>(wcstol(b, nullptr, 10)) : pl == 1 ? cfg.p2pad : kDefDev[pl];
        if (g_dev[pl] < -1 || g_dev[pl] > 3) g_dev[pl] = kDefDev[pl];
        for (int i = 0; i < NUM_BIND; i++) {
            std::swprintf(keyName, std::size(keyName), L"%hs", kActions[i].id);
            ReadControlBinding(kSecPad[pl], keyName, b);
            for (int c = 0; b[0] && c < PI_COUNT; ++c) {
                wchar_t id[16];
                std::swprintf(id, std::size(id), L"%hs", kPadIds[c]);
                if (_wcsicmp(b, id) == 0) { g_padBind[pl][i] = c; break; }
            }
            ReadControlBinding(kSecKey[pl], keyName, b);
            if (b[0]) {
                wchar_t* end;
                const auto key = wcstol(b, &end, 0);
                if (!*end && key >= 0 && key < 256) g_keyBind[pl][i] = static_cast<int>(key);
            }
        }
    }
    for (int pl = 1; pl < MAX_PLAYERS; ++pl)
        if (g_dev[pl] >= 0 && std::find(g_dev, g_dev + pl, g_dev[pl]) != g_dev + pl) g_dev[pl] = -1;
    cfg.p2pad = g_dev[1];
    Log("Controls loaded: P1 device %d, P2 device %d", g_dev[0], g_dev[1]);
}
static void SaveBindings() {
    wchar_t b[32], keyName[32];
    const auto* path = g_ctlUserIni[0] ? g_ctlUserIni : g_ctlIni;
    for (int pl = 0; pl < MAX_PLAYERS; ++pl) {
        std::swprintf(b, std::size(b), L"%d", g_dev[pl]);
        WritePrivateProfileStringW(kSecDev[pl], L"Device", b, path);
        for (int i = 0; i < NUM_BIND; ++i) {
            std::swprintf(keyName, std::size(keyName), L"%hs", kActions[i].id);
            std::swprintf(b, std::size(b), L"%hs", kPadIds[g_padBind[pl][i]]);
            WritePrivateProfileStringW(kSecPad[pl], keyName, b, path);
            std::swprintf(b, std::size(b), L"0x%02X", g_keyBind[pl][i]);
            WritePrivateProfileStringW(kSecKey[pl], keyName, b, path);
        }
    }
    Log("Controls saved (P1 device %d, P2 device %d)", g_dev[0], g_dev[1]);
}

static bool g_inputBlocked = false;     // set while one of our menus is open
static int g_lastPadState[MAX_PLAYERS] = { -1, -1, -1, -1 };

// Our split devices send axes, even when the binding is a key. A tap should
// request a small deflection immediately. Never write a steering angle or
// compensate for the car's handling, upgrades, speed or setup here.
struct DigitalTurn {
    int side;
    int device;
    double pressed;
};
static DigitalTurn g_turn[MAX_PLAYERS]{};

static double SteeringTime() {
    LARGE_INTEGER count, frequency;
    QueryPerformanceCounter(&count);
    QueryPerformanceFrequency(&frequency);
    return static_cast<double>(count.QuadPart) / frequency.QuadPart;
}

static void ShapeTurn(int pl, int device, float* c, double now) {
    auto& turn = g_turn[pl];
    const int side = c[2] ? 2 : 3;
    if (c[2] && c[3]) c[2] = c[3] = 0.f;
    if (!c[side]) { turn = {}; return; }
    if (turn.side != side || turn.device != device || now < turn.pressed)
        turn = {side, device, now};
    // No release tail and no wait for the previous side on countersteer.
    const double t = (now - turn.pressed) / 0.160;
    c[side] = t >= 1.0 ? 1.f : static_cast<float>(0.18 + 0.82 * t * (0.65 + 0.35 * t));
}

static void ReadKeyboardActions(int pl, float* channels) {
    for (int i = 0; i < NUM_BIND; ++i)
        channels[kActions[i].channel] = KeyDown(g_keyBind[pl][i]) ? 1.f : 0.f;
    ShapeTurn(pl, -1, channels, SteeringTime());
    if (pl == 0) channels[23] = KeyDown(VK_RETURN) ? 1.f : 0.f; // skip the shared intro
}

static void FASTCALL Dev_Poll(P2Device* self, void*) {
    int pl = self->player;
    memcpy(self->prev, self->cur, sizeof(float) * G::NUM_GAME_ACTIONS);
    memset(self->cur, 0, sizeof(float) * G::NUM_GAME_ACTIONS);
    if (g_inputBlocked || !SplitRaceSetup() || !GameHasFocus()) {
        g_turn[pl] = {};
        return;
    }
    float* c = self->cur;
    int dev = g_dev[pl];
    auto mx = [](float a, float b) { return a > b ? a : b; };

    if (dev < 0) {
        ReadKeyboardActions(pl, c);
        return;
    }

    XINPUT_STATE st{};
    pad_precision::Raw raw{};
    DWORD r = ReadGamepad(dev, &st, nullptr, &raw);
    int connected = (r == ERROR_SUCCESS);
    if (connected != g_lastPadState[pl]) { Log("Player %d controller (SDL %d) %s", pl + 1, dev, connected ? "connected" : "NOT connected"); g_lastPadState[pl] = connected; }
    if (!connected) { g_turn[pl] = {}; return; }
    const XINPUT_GAMEPAD& p = st.Gamepad;
    auto options = pad_precision::settings;
    // Preserve explicit thresholds from older split-screen configurations.
    if (cfg.stickDeadzone >= 0)
        options.leftStick = options.rightStick = std::min(32766,cfg.stickDeadzone)/32767.f;
    if (cfg.triggerThreshold >= 0)
        options.leftTrigger = options.rightTrigger = std::min(254,cfg.triggerThreshold)/255.f;
    const auto axes = pad_precision::Filter(raw, options);
    for (int i = 0; i < NUM_BIND; i++) c[kActions[i].channel] = mx(c[kActions[i].channel], PadValue(p, g_padBind[pl][i], axes));
    if (g_padBind[pl][2] <= PI_DRIGHT && g_padBind[pl][3] <= PI_DRIGHT)
        ShapeTurn(pl, dev, c, SteeringTime());
    else
        g_turn[pl] = {}; // Analog bindings keep the solo game's full range.
    auto B = [&](WORD m) { return (p.wButtons & m) ? 1.f : 0.f; };
    c[10] = B(XINPUT_GAMEPAD_DPAD_UP);
    c[11] = B(XINPUT_GAMEPAD_DPAD_DOWN);
    c[12] = B(XINPUT_GAMEPAD_DPAD_LEFT);
    c[13] = B(XINPUT_GAMEPAD_DPAD_RIGHT);
    c[23] = B(XINPUT_GAMEPAD_A);
    // menu actions (skipped for the pad the game already reads itself, to avoid double moves)
    if (dev != g_gamePad) {
        const int menuDead = cfg.stickDeadzone < 0 ? 7849 : std::min(32766,cfg.stickDeadzone);
        float sl = Axis(p.sThumbLX, menuDead, -1), sr = Axis(p.sThumbLX, menuDead, 1);
        float su = Axis(p.sThumbLY, menuDead, 1), sd = Axis(p.sThumbLY, menuDead, -1);
        c[19] = mx(B(XINPUT_GAMEPAD_DPAD_LEFT), sl > 0.5f ? 1.f : 0.f);
        c[20] = mx(B(XINPUT_GAMEPAD_DPAD_RIGHT), sr > 0.5f ? 1.f : 0.f);
        c[21] = mx(B(XINPUT_GAMEPAD_DPAD_UP), su > 0.5f ? 1.f : 0.f);
        c[22] = mx(B(XINPUT_GAMEPAD_DPAD_DOWN), sd > 0.5f ? 1.f : 0.f);
        c[32] = B(XINPUT_GAMEPAD_A);
        c[33] = B(XINPUT_GAMEPAD_B);
        c[34] = B(XINPUT_GAMEPAD_START);
    }
}
