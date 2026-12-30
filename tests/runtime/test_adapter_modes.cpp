// i686-w64-mingw32-clang++ -std=c++17 -O2 -Wall -Wextra -Werror -Wno-unused-function -static tests/runtime/test_adapter_modes.cpp -o adapter_modes.exe
// No game image, real graphics device, settings files or window are used.
#define NOMINMAX
#include "../../src/display/nfs_window_mode.hpp"
#include <array>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <type_traits>

namespace {
constexpr auto rgb = D3DFMT_X8R8G8B8;
struct FakeFactory {
    D3DDISPLAYMODE desktop{1920, 1200, 120, rgb};
    std::array<D3DDISPLAYMODE, 5> modes{{
        {800, 600, 60, rgb}, {1920, 1200, 180, rgb}, {1920, 1200, 120, rgb},
        {1024, 768, 60, rgb}, {640, 480, 60, D3DFMT_R5G6B5}
    }};
    UINT count = modes.size();
    UINT broken = ~0u;
    HRESULT GetAdapterDisplayMode(UINT, D3DDISPLAYMODE* out) { *out = desktop; return S_OK; }
    UINT GetAdapterModeCount(UINT, D3DFORMAT) { return count; }
    HRESULT EnumAdapterModes(UINT, D3DFORMAT format, UINT i, D3DDISPLAYMODE* out) {
        if (i >= count || i == broken || modes[i].Format != format) return D3DERR_INVALIDCALL;
        *out = modes[i];
        return S_OK;
    }
} factory;

UINT adapter = 1, hz, supported, width, height, force = 1;
int selected = 1;
constexpr std::uintptr_t offsets[]{0x4f9428,0x4f9440,0x2c2862,0x2c2868,0x2c2942,0x2c2948};
std::array<UINT, 6> slots{1600,1200,1600,1200,1600,1200};
std::uintptr_t failWrite;
constexpr wchar_t settingsPath[] = L"fixture";
UINT ReadSetting(const wchar_t*, const wchar_t* key, UINT fallback, const wchar_t*) {
    if (!std::wcscmp(key,L"StartAtNative")) return force;
    if (!std::wcscmp(key,L"Width")) return width;
    if (!std::wcscmp(key,L"Height")) return height;
    return fallback;
}
template<class T> decltype(auto) GameValue(std::uintptr_t offset) {
    if constexpr (std::is_same_v<T,FakeFactory*>) return &factory;
    else if constexpr (std::is_same_v<T,int>) return (selected);
    else if constexpr (std::is_same_v<T,UINT>) return (offset == 0x582c14 ? adapter : offset == 0x582a10 ? hz : supported);
    else return T{};
}
template<class T> auto GameFunction(std::uintptr_t) {
    if constexpr (std::is_same_v<T,void(__cdecl*)()>) return [] {};
    else if constexpr (std::is_same_v<T,void(__thiscall*)(void*,UINT*,UINT*)>)
        return [](void*,UINT* w,UINT* h) { *w = selected == 5 ? slots[0] : 800; *h = selected == 5 ? slots[1] : 600; };
    else if constexpr (std::is_same_v<T,void(__cdecl*)(UINT,UINT,UINT)>) return [](UINT,UINT,UINT) {};
    else return T{};
}
UINT& Slot(std::uintptr_t offset) {
    const auto i = std::find(std::begin(offsets),std::end(offsets),offset);
    assert(i != std::end(offsets));
    return slots[i - offsets];
}
bool MatchGameBytes(std::uintptr_t offset,const void* bytes,std::size_t n) {
    return n == sizeof(UINT) && !std::memcmp(&Slot(offset),bytes,n);
}
bool WriteGameBytes(std::uintptr_t offset,const void* bytes,std::size_t n) {
    if (offset == failWrite || n != sizeof(UINT)) return false;
    std::memcpy(&Slot(offset),bytes,n);
    return true;
}
struct LogFile { std::FILE* file{}; };
HMODULE engine{};
IDirect3DDevice9* trackedDevice{};
auto requestedWindowMode = unlimited_display::Mode::Exclusive;
bool displayResetInstalled = false;
bool InstallInlineCall(...) { return false; }
bool RedirectCall(...) { return false; }
}

#define IDirect3D9 FakeFactory
#define GetPrivateProfileIntW ReadSetting
#include "../../src/display/nfs_aspect.hpp"
#undef GetPrivateProfileIntW
#undef IDirect3D9

int main() {
    const auto checkSlot = [](UINT w, UINT h) {
        for (unsigned i=0; i<slots.size(); ++i) {
            if (slots[i] != (i%2 ? h : w))
                std::fprintf(stderr,"slot %u = %u, expected %ux%u (write failure at %x)\n",i,slots[i],w,h,unsigned(failWrite));
            assert(slots[i] == (i%2 ? h : w));
        }
    };
    const auto retry = [](UINT w, UINT h, UINT rate, BOOL windowed, UINT wantW, UINT wantH, UINT wantRate,
                          D3DFORMAT format = rgb) {
        D3DPRESENT_PARAMETERS p{};
        p.BackBufferWidth=w; p.BackBufferHeight=h; p.FullScreen_RefreshRateInHz=rate;
        p.Windowed=windowed; p.BackBufferFormat=format; p.BackBufferCount=2;
        ApplyAdapterRetryMode(&factory,adapter,p);
        assert(p.BackBufferWidth == wantW && p.BackBufferHeight == wantH && p.FullScreen_RefreshRateInHz == wantRate);
        assert(p.Windowed == windowed && p.BackBufferFormat == format && p.BackBufferCount == 2);
    };
    SetUpAspectVideoModes();
    checkSlot(1920,1200);
    assert(hz == 120 && supported && nativeModeAdapter == 1);
    UINT w{},h{};
    GetInitialAspectSize(nullptr,nullptr,&w,&h);
    assert(selected == 5 && w == 1920 && h == 1200);
    // A requested mode is not an allocated backbuffer. A deferred or failed
    // reset must not shrink the HUD until the new size has been committed.
    trackedDevice = reinterpret_cast<IDirect3DDevice9*>(&factory);
    const auto original = activeLayout;
    SetAspectPresentParameters(800,600,60);
    assert(activeLayout.aspect == original.aspect && activeLayout.hudX == original.hudX);
    trackedDevice = nullptr;
    SetAspectPresentParameters(800,600,60);
    assert(activeLayout.aspect == referenceAspect && activeLayout.hudX == 1.0f);
    retry(800,600,60,FALSE,1920,1200,120);
    retry(800,600,60,TRUE,1920,1200,0);
    width=1920; height=1200;
    SetUpAspectVideoModes();
    assert(hz == 180);
    width=1666; height=1100;
    SetUpAspectVideoModes();
    assert(hz == 120);

    // New adapter with a different desktop.
    adapter=0; width=height=0;
    factory.desktop = factory.modes[3];
    SetUpAspectVideoModes();
    checkSlot(1024,768);
    assert(hz == 60 && nativeModeAdapter == 0);
    retry(1920,1200,120,FALSE,1024,768,60);

    // Respect a non-native game choice even with a valid native slot.
    force=0;
    SetUpAspectVideoModes();
    selected=1;
    GetInitialAspectSize(nullptr,nullptr,&w,&h);
    assert(selected == 1 && w == 800 && h == 600);
    retry(800,600,60,FALSE,800,600,60);
    retry(800,600,180,FALSE,800,600,0);
    retry(800,600,0,FALSE,800,600,0);
    retry(801,599,120,TRUE,801,599,0);
    retry(0,0,120,TRUE,0,0,0);
    retry(1920,1200,120,FALSE,1920,1200,120,D3DFMT_A8R8G8B8);
    retry(800,600,120,FALSE,640,480,0,D3DFMT_R5G6B5);

    // No matching desktop mode. Neither the old slot nor its refresh is valid.
    force=1;
    factory.desktop = {1440,900,60,rgb};
    factory.count=1;
    SetUpAspectVideoModes();
    checkSlot(1600,1200);
    assert(!nativeMode.Width && !hz && !supported);
    retry(1920,1200,120,FALSE,800,600,0);
    factory.broken=0;
    retry(1920,1200,180,FALSE,1440,900,0);
    factory.count=0;
    retry(1920,1200,180,FALSE,1440,900,0);
    force=0;
    SetUpAspectVideoModes();
    retry(800,600,180,FALSE,800,600,0);

    // Failed updates cannot commit partial sizes or overwrite someone else's slot.
    factory = {};
    force=1;
    width=1024; height=768;
    for (auto offset : offsets) {
        failWrite=offset;
        SetUpAspectVideoModes();
        checkSlot(1600,1200);
        assert(!nativeMode.Width && !hz && !supported);
    }
    failWrite=0;
    slots[5]=777;
    SetUpAspectVideoModes();
    assert(!nativeMode.Width && slots[5] == 777);
    slots[5]=1200;
    checkSlot(1600,1200);
    width=height=0;
    SetUpAspectVideoModes();
    checkSlot(1920,1200);
    assert(hz == 120 && supported);
    std::puts("PASS native slot, user mode, adapter fallback, refresh rate, rollback and recovery");
}
