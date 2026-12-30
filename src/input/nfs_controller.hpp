#pragma once

#include <windows.h>
#include <dinput.h>
#include <array>
#include <cstdint>
#include <cstring>
#include <cwchar>
#include <memory>
#include <string_view>
#include "../../third-party/split-screen/integration.hpp"

namespace UnlimitedController {
namespace Detail {

enum class BindingType : std::int32_t {
    None = 0, Button = 2, Pov = 3, AxisLow = 4, AxisHigh = 5,
    RotationLow = 6, RotationHigh = 7, AxisFull = 8, RotationFull = 9,
};

struct Binding {
    BindingType type;
    std::int32_t device;
    std::int32_t index;
};

struct ActionEntry {
    const char* name;
    Binding keyboard[2];
    Binding joystick[2];
};

static_assert(sizeof(ActionEntry) == 0x34);

constexpr Binding Button(int index) { return {BindingType::Button, 0, index}; }
constexpr Binding Dpad(int direction) { return {BindingType::Pov, 0, direction}; }
constexpr Binding AxisLow(int axis) { return {BindingType::AxisLow, 0, axis}; }
constexpr Binding AxisHigh(int axis) { return {BindingType::AxisHigh, 0, axis}; }
constexpr int stickX = 0, stickY = 1, triggerAxis = 2;
constexpr Binding leftTrigger = AxisHigh(triggerAxis);
constexpr Binding rightTrigger{BindingType::RotationHigh, 0, triggerAxis};

enum PadButton { South, East, West, North, LeftShoulder, RightShoulder, Select, Start, LeftStick, RightStick };
enum Direction { Up, Right, Down, Left };

enum Action {
    Accelerate = 0, Brake = 1, SteerLeft = 2, SteerRight = 3, Handbrake = 4, Speedbreaker = 5, Nitrous = 6,
    ShiftDown = 7, ShiftUp = 8, ResetCar = 9, EnterEvent = 10, HudDown = 11, HudLeft = 12, HudRight = 13,
    ChangeCamera = 15, LookBack = 16, PullCameraBack = 17, Pause = 18, MenuLeft = 19, MenuRight = 20,
    MenuUp = 21, MenuDown = 22, SkipCutscene = 23, MenuRightTrigger = 29, MenuLeftTrigger = 30,
    MenuAccept = 32, MenuBack = 33, MenuStart = 34, MenuPrevious = 35, MenuNext = 36,
    MenuKey3 = 37, MenuKey4 = 39, MenuKey2 = 40, MenuKey1 = 41,
};

void ApplyBindings(ActionEntry* actions) {
    const auto bind = [actions](Action action, Binding primary, Binding secondary = {}) {
        actions[action].joystick[0] = primary;
        actions[action].joystick[1] = secondary;
    };

    bind(Accelerate, rightTrigger);
    bind(Brake, leftTrigger);
    bind(SteerLeft, AxisLow(stickX), Dpad(Left));
    bind(SteerRight, AxisHigh(stickX), Dpad(Right));
    bind(Handbrake, Button(South));
    bind(Speedbreaker, Button(West));
    bind(Nitrous, Button(East));
    bind(ShiftDown, Button(LeftShoulder));
    bind(ShiftUp, Button(RightShoulder));
    bind(ResetCar, Button(Select));
    bind(EnterEvent, Dpad(Up));
    bind(HudDown, Dpad(Down));
    bind(HudLeft, {});
    bind(HudRight, {});
    bind(ChangeCamera, Button(North));
    bind(LookBack, Button(LeftStick));
    bind(PullCameraBack, Button(RightStick));
    bind(Pause, Button(Start));
    bind(SkipCutscene, Button(South), Button(Start));
    bind(MenuLeft, Dpad(Left), AxisLow(stickX));
    bind(MenuRight, Dpad(Right), AxisHigh(stickX));
    bind(MenuUp, Dpad(Up), AxisLow(stickY));
    bind(MenuDown, Dpad(Down), AxisHigh(stickY));
    bind(MenuRightTrigger, rightTrigger);
    bind(MenuLeftTrigger, leftTrigger);
    bind(MenuAccept, Button(South));
    bind(MenuBack, Button(East));
    bind(MenuStart, Button(Start));
    bind(MenuPrevious, Button(LeftShoulder));
    bind(MenuNext, Button(RightShoulder));
    bind(MenuKey3, Button(Select));
    bind(MenuKey4, Button(Start));
    bind(MenuKey2, Button(West));
    bind(MenuKey1, Button(North));
}

constexpr std::uintptr_t defaultsRva = 0x23cd80;
constexpr std::uintptr_t firstJoystickRva = 0x51f150;
constexpr std::uintptr_t actionTableRva = 0x51f418;
constexpr std::uintptr_t stockDeviceNameRva = 0x228c60;
constexpr std::uint32_t deviceNameText = 0x4e11cf90;
std::uintptr_t imageBase = 0;
int namedPadSlot = -1;
int bindingPadSlot = -1;
void* bindingMenu = nullptr;
unlimited_split_screen::PadElements bindingElements;
constexpr std::uintptr_t bindingRowsRva = 0x12ac70;
constexpr std::uintptr_t stockBindingLabelRva = 0x228230;
unlimited_split_screen::PadName displayedName{};

int VirtualPadSlot(const GUID& id) {
    if (std::memcmp(id.Data4, "XIDIVC", 6) != 0) return -1;
    const auto slot = static_cast<int>(id.Data1 >> 16) - 1;
    return slot >= 0 && slot < 4 ? slot : -1;
}

int ResolvePad(const DIDEVICEINSTANCEA& info, bool* physical = nullptr) {
    const int virtualSlot = VirtualPadSlot(info.guidInstance);
    if (physical) *physical = false;
    if (virtualSlot >= 0 || !std::memcmp(info.guidInstance.Data4,"XIDIVC",6)) return virtualSlot;
    // Bluetooth HID interfaces can precede Xidi. Match only gamepads or
    // joysticks that SDL has actually opened and mapped, never racing wheels.
    const auto kind = GET_DIDEVICE_TYPE(info.dwDevType);
    // Windows reports a Bluetooth DualShock 4 as DI8DEVTYPE_1STPERSON
    // with HID gamepad usage (Generic Desktop / Game Pad).
    const bool hidGamepad = info.wUsagePage == 1 && info.wUsage == 5;
    if (kind == DI8DEVTYPE_DRIVING ||
        (!hidGamepad && kind != DI8DEVTYPE_GAMEPAD && kind != DI8DEVTYPE_JOYSTICK)) return -1;
    const int slot = unlimited_split_screen::MatchPhysicalPad(info.guidProduct.Data1);
    if (physical) *physical = slot >= 0;
    return slot;
}

int MenuVirtualPadSlot(bool* physical = nullptr) {
    const auto joystick = *reinterpret_cast<const std::uintptr_t*>(imageBase + firstJoystickRva);
    auto* device = joystick ? *reinterpret_cast<IDirectInputDevice8A**>(joystick + 0x218) : nullptr;
    DIDEVICEINSTANCEA details{};
    details.dwSize = sizeof(details);
    return device && SUCCEEDED(device->GetDeviceInfo(&details)) ? ResolvePad(details,physical) : -1;
}

bool MatchesUnlimitedMapper(std::string_view ini) {
    // Changes to whitespace, comments or key order do not change the mapping.
    // Reject duplicate assignments and additional bindings (including per-pad
    // overrides) rather than guessing which buttons Xidi will expose.
    const auto trim = [](std::string_view s) {
        const auto first = s.find_first_not_of(" \t\r");
        if (first == s.npos) return std::string_view{};
        return s.substr(first, s.find_last_not_of(" \t\r") - first + 1);
    };
    enum Section { None, Mapper, Custom };
    Section section = None;
    unsigned seen = 0;
    if (ini.find('\0') != ini.npos) return false;
    if (ini.substr(0, 3) == "\xef\xbb\xbf") ini.remove_prefix(3);
    while (!ini.empty()) {
        const auto end = ini.find('\n');
        const auto line = trim(ini.substr(0, end));
        ini.remove_prefix(end == ini.npos ? ini.size() : end + 1);
        if (line.empty() || line.front() == ';' || line.front() == '#') continue;
        if (line.front() == '[') {
            if (line == "[Mapper]") section = Mapper;
            else if (line == "[CustomMapper:UnlimitedPad]") section = Custom;
            else return false;
            continue;
        }
        const auto eq = line.find('=');
        if (eq == line.npos) return false;
        const auto key = trim(line.substr(0, eq));
        const auto value = trim(line.substr(eq + 1));
        unsigned field = 0;
        if (section == Mapper && key == "Type" && value == "UnlimitedPad") field = 1;
        if (section == Custom && key == "Template" && value == "XInputNative") field = 2;
        if (section == Custom && key == "TriggerLT" && (value == "Axis(Z, Positive)" || value == "Axis(Z,Positive)")) field = 4;
        if (section == Custom && key == "TriggerRT" && (value == "Axis(RotZ, Positive)" || value == "Axis(RotZ,Positive)")) field = 8;
        if (!field || (seen & field)) return false;
        seen |= field;
    }
    return seen == 15;
}

bool UsesUnlimitedMapper() {
    // Only translate identifiers for the mapper bundled with Unlimited. The
    // same DirectInput index can mean a different physical control in Xidi.
    wchar_t path[MAX_PATH]{};
    const auto module = GetModuleHandleW(L"Xidi.32.dll");
    const auto length = module ? GetModuleFileNameW(module, path, MAX_PATH) : 0;
    if (!length || length >= MAX_PATH) return false;
    auto* basename = std::wcsrchr(path, L'\\');
    constexpr wchar_t fileName[] = L"Xidi.ini";
    if (!basename || static_cast<std::size_t>(basename - path) + std::size(fileName) >= MAX_PATH) return false;
    std::wmemcpy(basename + 1, fileName, std::size(fileName));

    const auto file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER size{};
    const bool valid = GetFileSizeEx(file, &size) && size.QuadPart > 0 && size.QuadPart <= 65536;
    std::unique_ptr<char[]> bytes(valid ? new (std::nothrow) char[size.LowPart] : nullptr);
    DWORD lengthRead = 0;
    const bool read = bytes && ReadFile(file, bytes.get(), size.LowPart, &lengthRead, nullptr);
    CloseHandle(file);
    return read && lengthRead == size.LowPart && MatchesUnlimitedMapper({bytes.get(), lengthRead});
}

bool HasUnlimitedMapper() {
    // The first controls page can open before DirectInput has loaded Xidi.
    if (!GetModuleHandleW(L"Xidi.32.dll")) return false;
    static const bool known = UsesUnlimitedMapper();
    return known;
}

const char* __fastcall MenuDeviceName(void* input, void*, int type) {
    using StockName = const char*(__thiscall*)(void*, int);
    const auto stock = reinterpret_cast<StockName>(imageBase + stockDeviceNameRva);
    namedPadSlot = type == 3 ? MenuVirtualPadSlot() : -1;
    if (namedPadSlot < 0) return stock(input, type);
    displayedName = unlimited_split_screen::ReadPadName(namedPadSlot);
    return displayedName.data();
}

const char* ButtonLabel(const unlimited_split_screen::PadElements& pad, unsigned index, bool spanish) {
    using unlimited_split_screen::PadLayout;
    // Xidi's XInputNative outputs B1-B17 in this order. Bindings store zero-based indices.
    constexpr unsigned sdlButtons[] = {0,1,2,3,9,10,4,6,7,8,5,15,20,16,17,18,19};
    if (index >= std::size(sdlButtons) || !(pad.buttons & (1u << sdlButtons[index]))) return nullptr;
    constexpr const char* xbox[] = {"A","B","X","Y","LB","RB","View","Menu","LS","RS","Xbox"};
    constexpr const char* playStation[] = {"Cross","Circle","Square","Triangle","L1","R1","Share","Options","L3","R3","PS"};
    constexpr const char* playStationEs[] = {"Cruz","C\xEDrculo","Cuadrado","Tri\xE1ngulo","L1","R1","Share","Options","L3","R3","PS"};
    const bool isXbox = pad.layout == PadLayout::Xbox || pad.layout == PadLayout::Xbox360;
    if (index < std::size(xbox)) {
        if (index == Select && pad.layout == PadLayout::Xbox360) return "Back";
        if (index == Select && pad.layout == PadLayout::DualShock3) return "Select";
        if (index == Select && pad.layout == PadLayout::DualSense) return "Create";
        if (index == Start && (pad.layout == PadLayout::Xbox360 || pad.layout == PadLayout::DualShock3))
            return "Start";
        return isXbox ? xbox[index] : (spanish ? playStationEs[index] : playStation[index]);
    }
    if (index == 11 && pad.layout == PadLayout::DualSense) return spanish ? "Silenciar micro" : "Mic mute";
    if (index == 11 && pad.vendor == 0x045e && (pad.product == 0x0b12 || pad.product == 0x0b13)) return "Share";
    if (index == 12 && (pad.layout == PadLayout::DualShock4 || pad.layout == PadLayout::DualSense))
        return spanish ? "Panel t\xE1" "ctil" : "Touchpad";
    if (index >= 13 && pad.vendor == 0x054c && pad.product == 0x0df2) {
        constexpr const char* edge[] = {"Bot\xF3n tras. der.","Bot\xF3n tras. izq.","Fn der.","Fn izq."};
        constexpr const char* edgeEn[] = {"Right back button","Left back button","Right Fn","Left Fn"};
        return spanish ? edge[index - 13] : edgeEn[index - 13];
    }
    return nullptr;
}

const char* BindingLabel(const Binding& binding, const unlimited_split_screen::PadElements& pad, bool spanish) {
    using unlimited_split_screen::PadLayout;
    if (pad.layout == PadLayout::Unknown || binding.device != 0 || binding.index < 0) return nullptr;
    const auto index = static_cast<unsigned>(binding.index);
    if (binding.type == BindingType::Button) return ButtonLabel(pad, index, spanish);
    if (binding.type == BindingType::Pov) {
        constexpr unsigned sdlDirections[] = {11,14,12,13};
        constexpr const char* en[] = {"D-pad Up","D-pad Right","D-pad Down","D-pad Left"};
        constexpr const char* es[] = {"Cruceta arriba","Cruceta der.","Cruceta abajo","Cruceta izq."};
        return index < 4 && (pad.buttons & (1u << sdlDirections[index])) ? (spanish ? es[index] : en[index]) : nullptr;
    }

    const bool rotation = binding.type == BindingType::RotationLow || binding.type == BindingType::RotationHigh ||
                          binding.type == BindingType::RotationFull;
    const bool low = binding.type == BindingType::AxisLow || binding.type == BindingType::RotationLow;
    const bool full = binding.type == BindingType::AxisFull || binding.type == BindingType::RotationFull;
    if (!rotation && binding.type != BindingType::AxisLow && binding.type != BindingType::AxisHigh &&
        binding.type != BindingType::AxisFull) return nullptr;
    if (index > 2) return nullptr;

    const auto axis = index < 2 ? index + (rotation ? 2 : 0) : (rotation ? 5 : 4);
    if (!(pad.axes & (1u << axis))) return nullptr;
    if (axis >= 4) {
        if (low) return nullptr; // Unlimited's trigger axes are positive-only.
        const bool xbox = pad.layout == PadLayout::Xbox || pad.layout == PadLayout::Xbox360;
        return axis == 4 ? (xbox ? "LT" : "L2") : (xbox ? "RT" : "R2");
    }
    constexpr const char* sticksEs[][3] = {
        {"Stick I: izq.","Stick I: der.","Stick I: horiz."},
        {"Stick I: arriba","Stick I: abajo","Stick I: vert."},
        {"Stick D: izq.","Stick D: der.","Stick D: horiz."},
        {"Stick D: arriba","Stick D: abajo","Stick D: vert."},
    };
    constexpr const char* sticksEn[][3] = {
        {"Left stick Left","Left stick Right","Left stick horiz."},
        {"Left stick Up","Left stick Down","Left stick vert."},
        {"Right stick Left","Right stick Right","Right stick horiz."},
        {"Right stick Up","Right stick Down","Right stick vert."},
    };
    return (spanish ? sticksEs : sticksEn)[axis][full ? 2 : (low ? 0 : 1)];
}

void __cdecl WriteBindingLabel(char* target, int type, unsigned action, bool primary) {
    if (type == 3 && action < 19) {
        const auto* actions = reinterpret_cast<const ActionEntry*>(imageBase + actionTableRva);
        const auto spanish = *reinterpret_cast<const int*>(imageBase + 0x4f41c0) == 4;
        if (const auto* label = BindingLabel(actions[action].joystick[primary ? 0 : 1], bindingElements, spanish)) {
            std::strcpy(target, label); // The native row reserves 260 bytes.
            return;
        }
    }
    using Write = void(__cdecl*)(char*, int, unsigned, bool);
    reinterpret_cast<Write>(imageBase + stockBindingLabelRva)(target, type, action, primary);
}

void __fastcall RefreshBindingRows(void* menu, void*) {
    bindingMenu = menu;
    const auto type = *reinterpret_cast<const int*>(static_cast<const std::uint8_t*>(menu) + 0xe4);
    bindingPadSlot = type == 3 && HasUnlimitedMapper() ? MenuVirtualPadSlot() : -1;
    bindingElements = bindingPadSlot < 0 ? unlimited_split_screen::PadElements{} :
        unlimited_split_screen::ReadPadElements(bindingPadSlot);
    reinterpret_cast<void(__thiscall*)(void*)>(imageBase + bindingRowsRva)(menu);
}

void __fastcall SetControllerDefaults(void* input, void*) {
    using Defaults = void (__thiscall*)(void*);
    reinterpret_cast<Defaults>(imageBase + defaultsRva)(input);

    const auto joystick = *reinterpret_cast<const std::uintptr_t*>(imageBase + firstJoystickRva);
    if (!joystick) return;
    auto* device = *reinterpret_cast<IDirectInputDevice8A**>(joystick + 0x218);
    if (!device) return;

    DIDEVICEINSTANCEA details{};
    details.dwSize = sizeof(details);
    bool physical = false;
    if (FAILED(device->GetDeviceInfo(&details)) || ResolvePad(details,&physical) < 0) return;
    if (physical && !HasUnlimitedMapper()) return;

    ApplyBindings(reinterpret_cast<ActionEntry*>(imageBase + actionTableRva));
}

struct Branch {
    std::uintptr_t rva;
    std::array<std::uint8_t, 5> original;
};

constexpr Branch menuNameCaller{0x12ac52, {0xe8, 0x09, 0xe0, 0x0f, 0}};
constexpr Branch bindingLabelCallers[] = {
    {0x11d45c, {0xe8, 0xcf, 0xad, 0x10, 0}},
    {0x11d481, {0xe8, 0xaa, 0xad, 0x10, 0}},
    {0x12ad9b, {0xe8, 0x90, 0xd4, 0x0f, 0}},
    {0x12adf9, {0xe8, 0x32, 0xd4, 0x0f, 0}},
};
constexpr Branch bindingRefreshCallers[] = {
    {0x12af59, {0xe8, 0x12, 0xfd, 0xff, 0xff}},
    {0x145f2a, {0xe8, 0x41, 0x4d, 0xfe, 0xff}},
};
constexpr Branch defaultsCallers[] = {
    {0x11d702, {0xe8, 0x79, 0xf6, 0x11, 0x00}},
    {0x16e27d, {0xe8, 0xfe, 0xea, 0x0c, 0x00}},
    {0x23f976, {0xe9, 0x05, 0xd4, 0xff, 0xff}},
    {0x23f992, {0xe9, 0xe9, 0xd3, 0xff, 0xff}},
};

bool WriteBranch(std::uintptr_t address, const std::array<std::uint8_t, 5>& bytes) {
    auto* destination = reinterpret_cast<void*>(address);
    DWORD previous = 0;
    if (!VirtualProtect(destination, bytes.size(), PAGE_EXECUTE_READWRITE, &previous)) return false;
    std::memcpy(destination, bytes.data(), bytes.size());
    FlushInstructionCache(GetCurrentProcess(), destination, bytes.size());
    DWORD restored = 0;
    VirtualProtect(destination, bytes.size(), previous, &restored);
    return true;
}

bool WriteCall(const Branch& branch, std::uintptr_t target) {
    const auto call = imageBase + branch.rva;
    auto patch = branch.original;
    const auto displacement = target - (call + patch.size());
    std::memcpy(patch.data() + 1, &displacement, sizeof displacement);
    return WriteBranch(call, patch);
}

// One SDL snapshot per game input poll, shared by both directions and
// all bindings. Avoid sampling between the left and right channel reads.
pad_precision::Axes sample{};
bool useSample = false;
bool physicalSample = false;
std::uint32_t sampleButtons = 0;

float PhysicalButton(const Binding& b, std::uint32_t buttons) {
    constexpr unsigned mapped[] = {0,1,2,3,9,10,4,6,7,8,5,15,20,16,17,18,19};
    constexpr unsigned pov[] = {11,14,12,13};
    const auto i = static_cast<unsigned>(b.index);
    if (b.type == BindingType::Button && i < std::size(mapped))
        return (buttons & (1u<<mapped[i])) ? 1.f : 0.f;
    if (b.type == BindingType::Pov && i < std::size(pov))
        return (buttons & (1u<<pov[i])) ? 1.f : 0.f;
    return -1.f;
}

void __cdecl PollPrecise() {
    reinterpret_cast<void (__cdecl*)()>(imageBase + 0x2284a0)();
    useSample = false;
    physicalSample = false;
    sampleButtons = 0;
    // A physical DirectInput device can be acquired without ever polling
    // the Xidi device. Update SDL explicitly, including title and menus.
    unlimited_split_screen::UpdatePads();
    if (unlimited_split_screen::RaceActive()) return;
    const int slot = MenuVirtualPadSlot(&physicalSample);
    if (slot < 0 || (!physicalSample &&
        *reinterpret_cast<const unsigned*>(imageBase + 0x525e90) != 6)) return;
    // Xidi can load later than the renderer. Resolve its mapper on first use.
    if (!HasUnlimitedMapper()) return;
    useSample = true;
    sample = {};
    DWORD pid = 0;
    GetWindowThreadProcessId(GetForegroundWindow(),&pid);
    if (pid != GetCurrentProcessId()) return;
    pad_precision::Raw raw{};
    if (unlimited_split_screen::ReadAnalog(static_cast<unsigned>(slot), raw, physicalSample ? &sampleButtons : nullptr))
        sample = pad_precision::Filter(raw, pad_precision::settings);
    else if (!GetModuleHandleW(L"SDL3.dll"))
        useSample = false;
}

float __fastcall ReadPrecise(void* self, void*, unsigned action, unsigned binding) {
    if (useSample && action < 76 && (physicalSample || action < MenuLeft || action > MenuKey1) &&
        binding >= 2 && binding < 4) {
        const auto* table = reinterpret_cast<const ActionEntry*>(imageBase + actionTableRva);
        const auto& b = table[action].joystick[binding-2];
        if (physicalSample && b.device == 0) {
            const float value = PhysicalButton(b,sampleButtons);
            if (value >= 0) return value;
        }
        if (b.device == 0 && b.index >= 0 && b.index <= 2 &&
            b.type >= BindingType::AxisLow && b.type <= BindingType::RotationHigh) {
            return pad_precision::Direction(sample, b.type >= BindingType::RotationLow, b.index,
                b.type == BindingType::AxisLow || b.type == BindingType::RotationLow);
        }
    }
    using Native = float (__thiscall*)(void*,unsigned,unsigned);
    return reinterpret_cast<Native>(imageBase + 0x228940)(self,action,binding);
}

} // namespace Detail

inline bool InstallPrecision(const wchar_t* path) {
    using namespace Detail;
    if (path && *path) {
        auto percent = [path](const wchar_t* key, int fallback, int minValue, int maxValue) {
            const int n = static_cast<int>(GetPrivateProfileIntW(L"Controller",key,fallback,path));
            return (n >= minValue && n <= maxValue ? n : fallback) / 100.f;
        };
        auto& o = pad_precision::settings;
        o.leftStick = percent(L"LeftStickDeadzone",8,1,50);
        o.rightStick = percent(L"RightStickDeadzone",8,1,50);
        o.leftTrigger = percent(L"LeftTriggerDeadzone",2,0,40);
        o.rightTrigger = percent(L"RightTriggerDeadzone",2,0,40);
        o.stickCurve = percent(L"StickCurve",18,0,75);
        o.triggerCurve = percent(L"TriggerCurve",8,0,75);
        o.vibration = percent(L"VibrationStrength",85,0,100);
    }
    if (!imageBase) return false;
    constexpr Branch poll{0x234ad5,{0xe8,0xc6,0x39,0xff,0xff}};
    constexpr Branch read{0x234b00,{0xe8,0x3b,0x3e,0xff,0xff}};
    for (const auto& b : {poll,read})
        if (std::memcmp(reinterpret_cast<const void*>(imageBase+b.rva),
                        b.original.data(),b.original.size()) != 0) return false;
    if (!WriteCall(poll,reinterpret_cast<std::uintptr_t>(&PollPrecise))) return false;
    if (WriteCall(read,reinterpret_cast<std::uintptr_t>(&ReadPrecise))) return true;
    WriteBranch(imageBase+poll.rva,poll.original);
    return false;
}

inline void ServiceMenuName() {
    using namespace Detail;
    if (namedPadSlot < 0 && bindingPadSlot < 0) return;
    static ULONGLONG next = 0;
    const auto now = GetTickCount64();
    if (now < next) return;
    next = now + 250;
    auto* frontEnd = *reinterpret_cast<void**>(imageBase + 0x51cadc);
    if (!frontEnd) return;
    using Active = bool(__thiscall*)(void*, const char*);
    using Print = int(__cdecl*)(const char*, std::uint32_t, const char*, ...);
    const auto active = reinterpret_cast<Active>(imageBase + 0x116b90);
    constexpr const char* menus[] = {"Options_PC_Controller.fng", "Pause_PC_Controller.fng"};
    for (const auto* menu : menus) {
        if (!active(frontEnd, menu)) continue;
        if (bindingPadSlot >= 0 && bindingMenu &&
            *reinterpret_cast<const std::uintptr_t*>(bindingMenu) == imageBase + 0x49d234) {
            const auto elements = unlimited_split_screen::ReadPadElements(bindingPadSlot);
            if (elements != bindingElements) {
                bindingElements = elements;
                // The native refresh rewrites both columns and invalidates the list layout.
                reinterpret_cast<void(__thiscall*)(void*)>(imageBase + 0x11d410)(bindingMenu);
            }
        }
        if (namedPadSlot < 0) return;
        const auto name = unlimited_split_screen::ReadPadName(namedPadSlot);
        if (name != displayedName) {
            const auto print = reinterpret_cast<Print>(imageBase + 0x1252d0);
            if (print(menu, deviceNameText, "%s", name.data()) >= 0) displayedName = name;
        }
        return;
    }
}

inline bool InstallMenuName(HMODULE executable) {
    using namespace Detail;
    const auto base = reinterpret_cast<std::uintptr_t>(executable);
    if (!imageBase || base != imageBase) return false;
    const auto call = base + menuNameCaller.rva;
    if (std::memcmp(reinterpret_cast<const void*>(call), menuNameCaller.original.data(), 5) != 0)
        return false;
    return WriteCall(menuNameCaller, reinterpret_cast<std::uintptr_t>(&MenuDeviceName));
}

inline bool InstallBindingLabels() {
    using namespace Detail;
    if (!imageBase) return false;
    struct Patch {
        const Branch& branch;
        std::uintptr_t target;
    };
    const auto label = reinterpret_cast<std::uintptr_t>(&WriteBindingLabel);
    const auto refresh = reinterpret_cast<std::uintptr_t>(&RefreshBindingRows);
    const Patch changes[] = {
        {bindingLabelCallers[0], label}, {bindingLabelCallers[1], label},
        {bindingLabelCallers[2], label}, {bindingLabelCallers[3], label},
        {bindingRefreshCallers[0], refresh}, {bindingRefreshCallers[1], refresh},
    };
    for (const auto& patch : changes)
        if (std::memcmp(reinterpret_cast<const void*>(imageBase + patch.branch.rva),
                        patch.branch.original.data(), patch.branch.original.size()) != 0) return false;

    std::size_t applied = 0;
    for (const auto& patch : changes) {
        if (!WriteCall(patch.branch, patch.target)) {
            while (applied) {
                const auto& branch = changes[--applied].branch;
                WriteBranch(imageBase + branch.rva, branch.original);
            }
            return false;
        }
        ++applied;
    }
    return true;
}

inline bool Install(HMODULE executable) {
    using namespace Detail;
    if (!executable) return false;
    const auto base = reinterpret_cast<std::uintptr_t>(executable);
    if (imageBase) return imageBase == base;

    constexpr std::uint8_t defaultsSignature[] = {0xa1, 0x50, 0xf1, 0x91, 0, 0x81, 0xec, 0x40, 2, 0, 0};
    if (std::memcmp(reinterpret_cast<const void*>(base + defaultsRva),
                    defaultsSignature, sizeof(defaultsSignature)) != 0) return false;
    for (const auto& branch : defaultsCallers) {
        if (std::memcmp(reinterpret_cast<const void*>(base + branch.rva),
                        branch.original.data(), branch.original.size()) != 0) return false;
    }

    imageBase = base;
    std::size_t applied = 0;
    for (const auto& branch : defaultsCallers) {
        auto replacement = branch.original;
        const auto displacement = reinterpret_cast<std::uintptr_t>(&SetControllerDefaults) -
                                  (base + branch.rva + replacement.size());
        std::memcpy(replacement.data() + 1, &displacement, sizeof(displacement));
        if (!WriteBranch(base + branch.rva, replacement)) {
            while (applied) {
                const auto& previous = defaultsCallers[--applied];
                WriteBranch(base + previous.rva, previous.original);
            }
            imageBase = 0;
            return false;
        }
        ++applied;
    }
    return true;
}

} // namespace UnlimitedController
