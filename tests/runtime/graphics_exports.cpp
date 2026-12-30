// Build for x86 with -ld3d9 and run beside the candidate d3d9.dll.
// Keep the imports static so a missing symbol fails before entering main.
#define NOMINMAX
#include <windows.h>
#include <d3d9.h>
#include <cstdio>
#include <filesystem>

int main() {
    wchar_t exe[MAX_PATH]{}, dll[MAX_PATH]{};
    const auto module = GetModuleHandleW(L"d3d9.dll");
    if (!module || !GetModuleFileNameW(module, dll, MAX_PATH) ||
        !GetModuleFileNameW(nullptr, exe, MAX_PATH) ||
        !std::filesystem::equivalent(dll, std::filesystem::path(exe).parent_path() / L"d3d9.dll"))
        return 1;
    if (GetProcAddress(module, MAKEINTRESOURCEA(1)) != GetProcAddress(module, "Direct3DCreate9"))
        return 2;
    D3DPERF_SetOptions(0);
    D3DPERF_BeginEvent(0, L"Factory compatibility");
    D3DPERF_SetMarker(0, L"Marker");
    D3DPERF_SetRegion(0, L"Region");
    D3DPERF_GetStatus();
    D3DPERF_QueryRepeatFrame();
    D3DPERF_EndEvent();
    for (unsigned i = 0; i < 8; ++i) {
        auto* standard = Direct3DCreate9(D3D_SDK_VERSION);
        if (!standard) return 3;
        IDirect3D9Ex* extended = nullptr;
        if (FAILED(Direct3DCreate9Ex(D3D_SDK_VERSION, &extended)) || !extended) return 4;
        const auto count = standard->GetAdapterCount();
        if (!count || extended->GetAdapterCount() != count) return 5;
        extended->Release();
        standard->Release();
    }
    std::puts("PASS local D3D9, D3D9Ex, ordinal 1, seven profiling imports and repeated factory creation");
}
