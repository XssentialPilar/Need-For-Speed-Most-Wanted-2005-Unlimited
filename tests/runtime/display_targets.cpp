// Map the verified PC game and renderer without running either entry point.
// Exercise their real mode lookup, size calculation and a hidden D3D9 swap chain.
#define NOMINMAX
#include <windows.h>
#include <d3d9.h>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>

namespace {
std::uintptr_t game, world;
D3DPRESENT_PARAMETERS requestedDisplay{};
IDirect3DDevice9* trackedDevice = nullptr;
struct LogFile { FILE* file = nullptr; };
template<class T> T& GameValue(std::uintptr_t rva) { return *reinterpret_cast<T*>(game + rva); }
template<class T> T GameFunction(std::uintptr_t rva) { return reinterpret_cast<T>(game + rva); }
bool WriteCodeBytes(void* address, const void* bytes, std::size_t size) {
    DWORD previous, ignored;
    if (!VirtualProtect(address, size, PAGE_EXECUTE_READWRITE, &previous)) return false;
    std::memcpy(address, bytes, size);
    FlushInstructionCache(GetCurrentProcess(), address, size);
    return VirtualProtect(address, size, previous, &ignored);
}
}

#include "../../src/display/nfs_display_targets.hpp"

namespace {
void Check(bool ok, const char* why) {
    if (ok) return;
    std::fprintf(stderr, "FAIL %s\n", why);
    std::exit(1);
}
struct Size { UINT w, h; };
const Size stock[] = {{640,480},{800,600},{1024,768},{1280,960},{1280,1024},{1600,1200}};
unsigned calls = 0;
void Measure(Size expected) {
    const auto before = GameValue<UINT>(display_targets::modeSlot);
    reinterpret_cast<void (__cdecl*)()>(world + 0x3c440)();
    for (auto rva : {0x61210,0x6120c})
        Check(*reinterpret_cast<UINT*>(world+rva) == expected.w, "viewport/RT width");
    for (auto rva : {0x6121c,0x61214})
        Check(*reinterpret_cast<UINT*>(world+rva) == expected.h, "viewport/RT height");
    Check(std::fabs(*reinterpret_cast<float*>(world+0x61218) - float(expected.w)/expected.h) < 1e-5f,
          "renderer aspect");
    Check(*reinterpret_cast<unsigned char*>(world+0x610d6) == (expected.h <= 600), "low-res flag");
    Check(GameValue<UINT>(display_targets::modeSlot) == before, "query changed the selected mode");
    ++calls;
}

void VerifyPixels(bool corrected) {
    auto* device = trackedDevice;
    IDirect3DSurface9 *back = nullptr, *resolved = nullptr, *pixels = nullptr;
    Check(SUCCEEDED(device->GetBackBuffer(0,0,D3DBACKBUFFER_TYPE_MONO,&back)), "backbuffer");
    D3DSURFACE_DESC desc{};
    Check(SUCCEEDED(back->GetDesc(&desc)), "description");
    const auto w = desc.Width, h = desc.Height;
    const auto vw = *reinterpret_cast<UINT*>(world+0x61210);
    const auto vh = *reinterpret_cast<UINT*>(world+0x6121c);
    constexpr DWORD yellow = 0xffffff75, scene = 0xff213f51;
    D3DVIEWPORT9 all{0,0,w,h,0,1}, view{0,0,vw,vh,0,1};
    Check(SUCCEEDED(device->SetViewport(&all)) &&
          SUCCEEDED(device->Clear(0,nullptr,D3DCLEAR_TARGET,yellow,1,0)), "clear full surface");
    Check(SUCCEEDED(device->SetViewport(&view)) &&
          SUCCEEDED(device->Clear(0,nullptr,D3DCLEAR_TARGET,scene,1,0)), "clear renderer view");
    Check(SUCCEEDED(device->CreateRenderTarget(w,h,desc.Format,D3DMULTISAMPLE_NONE,0,FALSE,&resolved,nullptr)) &&
          SUCCEEDED(device->StretchRect(back,nullptr,resolved,nullptr,D3DTEXF_NONE)), "resolve");
    Check(SUCCEEDED(device->CreateOffscreenPlainSurface(w,h,desc.Format,D3DPOOL_SYSTEMMEM,&pixels,nullptr)) &&
          SUCCEEDED(device->GetRenderTargetData(resolved,pixels)), "readback");
    D3DLOCKED_RECT data{};
    Check(SUCCEEDED(pixels->LockRect(&data,nullptr,D3DLOCK_READONLY)), "map pixels");
    unsigned outside = 0;
    for (UINT y=0; y<h; ++y) {
        const auto row = reinterpret_cast<const DWORD*>(static_cast<const BYTE*>(data.pBits) + data.Pitch*y);
        for (UINT x=0; x<w; ++x) {
            const auto expected = x<vw && y<vh ? scene : yellow;
            Check(((row[x]^expected)&0xffffff) == 0, "unexpected color");
            outside += ((row[x]^yellow)&0xffffff) == 0;
        }
    }
    Check(outside == (corrected ? 0 : 1920*1200-800*600), "uncovered pixels");
    pixels->UnlockRect();
    pixels->Release(); resolved->Release(); back->Release();
    std::printf("%s %ux%u viewport %ux%u MSAA type %d: %u uncovered pixels\n",
                corrected ? "After" : "Before", w,h,vw,vh,int(desc.MultiSampleType),outside);
}

void ConfirmSurface() {
    IDirect3DSurface9* back = nullptr;
    D3DSURFACE_DESC desc{};
    Check(SUCCEEDED(trackedDevice->GetBackBuffer(0,0,D3DBACKBUFFER_TYPE_MONO,&back)) &&
          SUCCEEDED(back->GetDesc(&desc)), "confirm created surface");
    requestedDisplay.BackBufferWidth = desc.Width;
    requestedDisplay.BackBufferHeight = desc.Height;
    back->Release();
}
}

int wmain(int argc, wchar_t** argv) {
    if (argc != 3) return 2;
    game = reinterpret_cast<std::uintptr_t>(LoadLibraryExW(argv[1],nullptr,DONT_RESOLVE_DLL_REFERENCES));
    if (!game) return 2;
    if (game != 0x400000) return 3;
    world = reinterpret_cast<std::uintptr_t>(LoadLibraryExW(argv[2],nullptr,DONT_RESOLVE_DLL_REFERENCES));
    Check(world != 0, "renderer mapping");
    auto& slot = GameValue<UINT>(display_targets::modeSlot);
    slot = 5;
    GameValue<UINT>(0x53dc00) = 1;
    display_targets::ApplyStartupPreset([&] {slot=1;});
    Check(slot==1,"no active surface");
    const auto addr = display_targets::presetCall;
    Check(GameValue<BYTE>(addr) == 0xe8 && addr + 5 + GameValue<UINT>(addr+1) == display_targets::preset,
          "startup preset call");
    for (slot=0; slot<6; ++slot) Measure(stock[slot]);
    const auto window = CreateWindowW(L"STATIC",L"",WS_POPUP,0,0,64,64,nullptr,nullptr,nullptr,nullptr);
    auto* api = Direct3DCreate9(D3D_SDK_VERSION);
    Check(window && api, "D3D9");
    D3DADAPTER_IDENTIFIER9 adapter{};
    api->GetAdapterIdentifier(0,0,&adapter);
    std::printf("GPU: %s\n",adapter.Description);
    D3DPRESENT_PARAMETERS pp{};
    pp.Windowed=TRUE; pp.hDeviceWindow=window; pp.SwapEffect=D3DSWAPEFFECT_DISCARD;
    pp.BackBufferFormat=D3DFMT_X8R8G8B8; pp.BackBufferWidth=1920; pp.BackBufferHeight=1200;
    pp.PresentationInterval=D3DPRESENT_INTERVAL_IMMEDIATE;
    auto params = pp;
    Check(SUCCEEDED(api->CreateDevice(0,D3DDEVTYPE_HAL,window,D3DCREATE_SOFTWARE_VERTEXPROCESSING,
                                      &params,&trackedDevice)), "create device");
    ConfirmSurface();
    slot=1;
    Measure({800,600});
    VerifyPixels(false);
    Check(display_targets::InstallWorldSize(world), "target-size hook");
    Check(!display_targets::InstallWorldSize(world), "reject changed call");
    Measure({1920,1200});
    VerifyPixels(true);
    const auto stored = requestedDisplay;
    requestedDisplay.BackBufferHeight=0;
    Measure(stock[1]);
    requestedDisplay.BackBufferWidth=0;
    requestedDisplay.BackBufferHeight=1200;
    Measure(stock[1]);
    requestedDisplay=stored;
    for (unsigned i=0; i<6; ++i) {
        auto& supported = GameValue<UINT>(0x53dbec + i*4);
        supported=1;
        for (unsigned preset : {0u,1u}) {
            slot=i;
            int quality=0;
            display_targets::ApplyStartupPreset([&] {slot=preset; quality=2;});
            Check(slot==i && quality==2,"preserve resolution and preset quality");
        }
        supported=0;
        display_targets::ApplyStartupPreset([&] {slot=1;});
        Check(slot==1,"unsupported slot");
    }
    for (auto msaa : {D3DMULTISAMPLE_NONE,D3DMULTISAMPLE_NONMASKABLE,D3DMULTISAMPLE_4_SAMPLES}) {
        if (FAILED(api->CheckDeviceMultiSampleType(0,D3DDEVTYPE_HAL,pp.BackBufferFormat,TRUE,msaa,nullptr))) continue;
        for (Size s : {Size{640,480},{800,600},{1280,720},{1366,768},{1920,1080},{1680,1050},
                       {2560,1080},{1080,1920},{3840,2160},{1920,1200}}) {
            // Keep the 4K case within a modest test memory budget.
            if (s.w > 2560 && msaa != D3DMULTISAMPLE_NONE) continue;
            pp.MultiSampleType=msaa;
            pp.BackBufferWidth=s.w;pp.BackBufferHeight=s.h;
            for (int repeat=0; repeat<2; ++repeat) {
                params=pp;
                Check(SUCCEEDED(trackedDevice->Reset(&params)), "device reset");
                ConfirmSurface();
                for (slot=0; slot<6; ++slot) Measure(s);
            }
            slot=1;
            VerifyPixels(true);
        }
    }
    trackedDevice->Release(); trackedDevice=nullptr;
    Measure(stock[1]);
    api->Release(); DestroyWindow(window);
    std::printf("PASS %u native size calculations\n",calls);
}
