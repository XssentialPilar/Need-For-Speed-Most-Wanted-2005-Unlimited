// Run from an isolated directory with the same four Xidi/SDL files as the game.
#define NOMINMAX
#define DIRECTINPUT_VERSION 0x0800
#include <windows.h>
#include <xinput.h>
#include <cstdio>
#include <cassert>
#include <string>
#include "../../src/input/nfs_controller.hpp"
#include "../../third-party/split-screen/sdl_input.inc"
#include "../../third-party/split-screen/sdl_axes.inc"

// The routing test does not enter the game menu or split-screen renderer.
namespace unlimited_split_screen {
    PadName ReadPadName(unsigned) { return {}; }
    PadElements ReadPadElements(unsigned) { return {}; }
    bool RaceActive() { return false; }
}
using namespace UnlimitedController::Detail;
static int matches=0;
static BOOL CALLBACK inspect(const DIDEVICEINSTANCEA* device,void* context) {
    if (VirtualPadSlot(device->guidInstance)>=0) return DIENUM_CONTINUE;
    auto* di=static_cast<IDirectInput8A*>(context);
    IDirectInputDevice8A* pad=nullptr;
    if (FAILED(di->CreateDevice(device->guidInstance,&pad,nullptr))) return DIENUM_CONTINUE;
    DIDEVICEINSTANCEA info{};
    info.dwSize=sizeof(info);
    HRESULT hr=pad->GetDeviceInfo(&info);
    pad->Release();
    assert(SUCCEEDED(hr));
    bool physical=false;
    const int slot=ResolvePad(info,&physical);
    printf("%s %08lx type=%lu usage=%u/%u slot=%d physical=%d\n",info.tszInstanceName,
      info.guidProduct.Data1,info.dwDevType&255,info.wUsagePage,info.wUsage,slot,physical);
    if (slot>=0 && physical) {
        pad_precision::Raw axes{};
        std::uint32_t buttons=0;
        for(int i=0;i<50;++i) {
            unlimited_split_screen::UpdatePads();
            assert(unlimited_split_screen::ReadAnalog(slot,axes,&buttons));
            Sleep(10);
        }
        printf("raw stick %d %d buttons %u\n",axes.lx,axes.ly,buttons);
        ++matches;
        info.dwDevType=DI8DEVTYPE_DRIVING;
        assert(ResolvePad(info)<0);
    }
    return DIENUM_CONTINUE;
}
static void check_mapper() {
    const std::string mapper = "[Mapper]\r\n Type=UnlimitedPad\r\n\r\n"
        "[CustomMapper:UnlimitedPad]\nTriggerRT = Axis(RotZ,Positive)\n"
        "Template=XInputNative\n; Original trigger\nTriggerLT=Axis(Z, Positive)";
    assert(MatchesUnlimitedMapper(mapper));
    assert(MatchesUnlimitedMapper("\xef\xbb\xbf;" + std::string(500,'x') + "\n" + mapper));
    assert(!MatchesUnlimitedMapper(mapper + "\nTriggerRT = Axis(Z, Positive)"));
    assert(!MatchesUnlimitedMapper(mapper + "\nButtonA = Button(2)"));
    assert(!MatchesUnlimitedMapper(mapper + "\n[Mapper]\nType.1=Other"));
    assert(!MatchesUnlimitedMapper(mapper.substr(0,mapper.find("TriggerLT"))));
    assert(!MatchesUnlimitedMapper(mapper + '\0'));
    auto swapped = mapper;
    swapped.replace(swapped.find("RotZ"),4,"Z");
    assert(!MatchesUnlimitedMapper(swapped));
}

int main(int argc, char** argv){
    check_mapper();
    if (argc == 2 && !std::strcmp(argv[1], "--mapper-only")) {
        std::puts("PASS equivalent INI formats, custom mappings and incomplete mappings");
        return 0;
    }
    assert(!HasUnlimitedMapper());
    auto dll=LoadLibraryW(L"dinput8.dll");
    auto init=reinterpret_cast<decltype(&DirectInput8Create)>(GetProcAddress(dll,"DirectInput8Create"));
    IDirectInput8A* di=nullptr;
    assert(init && SUCCEEDED(init(GetModuleHandle(nullptr),0x800,IID_IDirectInput8A,(void**)&di,nullptr)));
    assert(SUCCEEDED(di->EnumDevices(DI8DEVCLASS_GAMECTRL,inspect,di,DIEDFL_ATTACHEDONLY)));
    assert(HasUnlimitedMapper());
    DIDEVICEINSTANCEA info{};
    std::memcpy(info.guidInstance.Data4,"XIDIVC",6);
    for(int i=0;i<4;i++){
        info.guidInstance.Data1=((i+1)<<16)|0xffff;
        bool physical=true;
        assert(ResolvePad(info,&physical)==i && !physical);
    }
    ActionEntry table[76]{};
    ApplyBindings(table);
    assert(PhysicalButton(table[MenuAccept].joystick[0],1)==1);
    assert(PhysicalButton(table[MenuBack].joystick[0],2)==1);
    assert(PhysicalButton(table[Pause].joystick[0],1<<6)==1);
    assert(PhysicalButton(table[SteerLeft].joystick[1],1<<13)==1);
    assert(PhysicalButton(table[SteerLeft].joystick[1],1<<14)==0);
    assert(PhysicalButton(table[Handbrake].joystick[0],0)==0);
    printf("PASS Xidi 4 slots, defaults, buttons, D-pad, matched physical pads %d\n",matches);
    di->Release();
    return matches?0:2;
}
