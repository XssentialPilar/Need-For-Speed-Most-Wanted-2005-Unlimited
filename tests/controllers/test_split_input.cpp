// Exercise the production split-screen poll without a game process or a physical pad.
#define NOMINMAX
#define FASTCALL __attribute__((fastcall))
#include <windows.h>
#include <xinput.h>
#include <cassert>
#include <cstdio>
#include <cwchar>
#include <iterator>
#include "../../src/input/nfs_pad_precision.hpp"
#include "../../third-party/split-screen/game.h"

namespace {
struct P2Device {
    int player;
    float prev[G::NUM_GAME_ACTIONS]{}, cur[G::NUM_GAME_ACTIONS]{};
};
struct { int p2pad = 1, stickDeadzone = -1, triggerThreshold = -1; } cfg;
static wchar_t g_ctlIni[MAX_PATH], g_ctlUserIni[MAX_PATH];
static bool keys[256], focused = true, split = true, connected = true;
static pad_precision::Raw inputs[4]{};
static WORD buttons[4]{};
static LONGLONG micros;
static BOOL ClockTicks(LARGE_INTEGER* value) { value->QuadPart = micros; return TRUE; }
static BOOL ClockRate(LARGE_INTEGER* value) { value->QuadPart = 1000000; return TRUE; }
static bool SplitRaceSetup() { return split; }
static void Log(const char*, ...) {}
static DWORD TestWindowThread(HWND, DWORD* id) {
    *id = focused ? GetCurrentProcessId() : 0;
    return 1;
}
static SHORT GetAsyncKeyState(int vk) { return keys[vk] ? -32768 : 0; }
static float Axis(SHORT, int, int) { return 0; } // Menu navigation only.
static DWORD ReadGamepad(unsigned pad, XINPUT_STATE* state, bool*, pad_precision::Raw* raw) {
    assert(pad < 4);
    state->Gamepad.wButtons = buttons[pad];
    *raw = inputs[pad];
    return connected ? ERROR_SUCCESS : ERROR_DEVICE_NOT_CONNECTED;
}
#define GetWindowThreadProcessId TestWindowThread
#define QueryPerformanceCounter ClockTicks
#define QueryPerformanceFrequency ClockRate
#include "../../third-party/split-screen/p2input.inc"
#undef QueryPerformanceFrequency
#undef QueryPerformanceCounter
#undef GetWindowThreadProcessId
}

int main() {
    P2Device players[] = {{0}, {1}, {2}, {3}};
    for (int pl = 0; pl < MAX_PLAYERS; ++pl) {
        ResetBindings(pl);
        g_dev[pl] = -1;
    }
    for (int count : {2, 3, 4}) {
        for (int pl = 0; pl < count; ++pl) {
            keys[g_keyBind[pl][0]] = true;
            keys[g_keyBind[pl][2 + pl % 2]] = true;
        }
        for (int pl = 0; pl < count; ++pl) {
            auto& d = players[pl];
            const int from = 2 + pl % 2, to = 5 - from;
            Dev_Poll(&d, nullptr);
            assert(d.cur[0] == 1 && d.cur[from] == 0.18f && !d.cur[to]);
            keys[g_keyBind[pl][from]] = false;
            keys[g_keyBind[pl][to]] = true;
            Dev_Poll(&d, nullptr);
            assert(d.prev[from] == 0.18f && !d.cur[from] && d.cur[to] == 0.18f);
            keys[g_keyBind[pl][from]] = true;
            Dev_Poll(&d, nullptr);
            assert(!d.cur[2] && !d.cur[3]);
            keys[g_keyBind[pl][from]] = keys[g_keyBind[pl][to]] = keys[g_keyBind[pl][0]] = false;
            Dev_Poll(&d, nullptr);
            for (float channel : d.cur) assert(channel == 0);
        }
        // Alternate a hard turn and a brake tap while the other keyboards
        // stay active. Vary the number of polls per hold, including a single poll.
        for (int hold : {1, 2, 3, 10, 15, 20, 30, 60}) {
            for (int tick = 0; tick < 4 * hold; ++tick) {
                micros += 16667;
                for (int pl = 0; pl < count; ++pl) {
                    const int phase = (pl + tick / hold) % 4;
                    keys[g_keyBind[pl][0]] = phase < 2;
                    keys[g_keyBind[pl][1]] = phase == 2;
                    keys[g_keyBind[pl][2]] = phase == 0;
                    keys[g_keyBind[pl][3]] = phase == 1;
                }
                for (int pl = count - 1; pl >= 0; --pl) {
                    const int phase = (pl + tick / hold) % 4;
                    auto& d = players[pl];
                    Dev_Poll(&d, nullptr);
                    assert(d.cur[0] == (phase < 2) && d.cur[1] == (phase == 2));
                    assert((d.cur[2] > 0) == (phase == 0) && (d.cur[3] > 0) == (phase == 1));
                    if (phase < 2 && tick % hold == 0) assert(d.cur[2 + phase] == 0.18f);
                }
            }
        }
        for (auto& key : keys) key = false;
    }
    g_keyBind[0][2] = 'Z';
    keys['Z'] = true;
    for (int fps : {30, 60, 120, 144, 240}) {
        g_turn[0] = {};
        float last = 0;
        for (int i = 0; i <= fps; ++i) {
            micros = 1000000LL * i / fps;
            Dev_Poll(players, nullptr);
            const float v = players[0].cur[2];
            assert(v >= last && v <= 1 && !players[0].cur[3]);
            if (micros < 160000) assert(v < 1);
            else assert(v == 1);
            if (!i) assert(v == 0.18f);
            Dev_Poll(players, nullptr);
            assert(players[0].cur[2] == v);
            last = v;
        }
        keys['Z'] = false;
        Dev_Poll(players, nullptr);
        assert(!players[0].cur[2]);
        keys['Z'] = true;
    }
    for (bool* block : {&focused, &split, &g_inputBlocked}) {
        Dev_Poll(players, nullptr);
        assert(players[0].cur[2] == 0.18f);
        *block = !*block;
        Dev_Poll(players, nullptr);
        assert(!players[0].cur[2]);
        *block = !*block;
    }
    keys['Z'] = false;
    std::puts("PASS 2/3/4P shared keyboard, tap, reversal, release, opposites, remap, menu and focus");
    for (int pl = 0; pl < MAX_PLAYERS; ++pl) {
        auto& d = players[pl];
        g_dev[pl] = pl;
        for (int lx : {-32768, -10000, 32767, 3000, 0}) {
            inputs[pl] = {static_cast<SHORT>(lx), 0, 0, 0, 12345, 32767};
            const auto solo = pad_precision::Filter(inputs[pl], pad_precision::settings);
            Dev_Poll(&d, nullptr);
            assert(d.cur[0] == solo.rt && d.cur[1] == solo.lt);
            assert(d.cur[2] == pad_precision::Direction(solo, false, 0, true));
            assert(d.cur[3] == pad_precision::Direction(solo, false, 0, false));
        }
        g_padBind[pl][2] = PI_DLEFT;
        g_padBind[pl][3] = PI_DRIGHT;
        buttons[pl] = XINPUT_GAMEPAD_DPAD_RIGHT;
        Dev_Poll(&d, nullptr);
        assert(d.cur[3] == 0.18f);
        micros += 200000;
        Dev_Poll(&d, nullptr);
        assert(d.cur[3] == 1.f);
        connected = false;
        Dev_Poll(&d, nullptr);
        for (float channel : d.cur) assert(channel == 0);
        connected = true;
    }
    std::puts("PASS 4 simulated pads, solo stick/trigger parity, disconnect");
}
