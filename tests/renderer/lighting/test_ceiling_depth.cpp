#include "../../../src/renderer/ambient/ambient_occlusion_d3d9.hpp"
#include "../../../src/renderer/optics/scenic_blur_d3d9.hpp"
#include <cmath>
#include <wincodec.h>

using movie_pass::Com;
using movie_pass::Require;

int wmain() try {
    constexpr UINT width = 1920, height = 1200;
    const HWND window =
        CreateWindowW(L"STATIC", L"", WS_POPUP, 0, 0, 48, 48, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    if (!window)
        throw std::runtime_error("Scenic blur test window unavailable");
    Com<IDirect3D9Ex> api;
    Require(Direct3DCreate9Ex(D3D_SDK_VERSION, api.Put()), "Create test factory");
    D3DPRESENT_PARAMETERS pp{};
    pp.Windowed = TRUE;
    pp.BackBufferWidth = pp.BackBufferHeight = 48;
    pp.hDeviceWindow = window;
    pp.SwapEffect = D3DSWAPEFFECT_DISCARD;
    Com<IDirect3DDevice9> device;
    Require(api->CreateDevice(0, D3DDEVTYPE_HAL, window, D3DCREATE_SOFTWARE_VERTEXPROCESSING, &pp, device.Put()),
            "Create test device");
    D3DADAPTER_IDENTIFIER9 id{};
    Require(api->GetAdapterIdentifier(0, 0, &id), "Read test adapter");
    std::printf("GPU: %s\n", id.Description);

    Com<IDirect3DSurface9> color, stage;
    Require(
        device->CreateRenderTarget(width, height, D3DFMT_A8R8G8B8, D3DMULTISAMPLE_NONE, 0, FALSE, color.Put(), nullptr),
        "Target");
    Require(
        device->CreateOffscreenPlainSurface(width, height, D3DFMT_A8R8G8B8, D3DPOOL_SYSTEMMEM, stage.Put(), nullptr),
        "Staging");
    Require(device->SetRenderTarget(0, color.Get()), "Set target");
    Com<IDirect3DTexture9> texture;
    Com<IDirect3DTexture9> staging;
    Require(device->CreateTexture(width,height,1,0,D3DFMT_R32F,D3DPOOL_SYSTEMMEM,staging.Put(),nullptr),
            "Create depth upload");
    D3DLOCKED_RECT map{};
    Require(staging->LockRect(0,&map,nullptr,0), "Map depth upload");
    for (unsigned y = 0; y < height; ++y) {
        auto* pixels = reinterpret_cast<float*>(static_cast<BYTE*>(map.pBits) + map.Pitch * y);
        for (unsigned x = 0; x < width; ++x) {
            // A flat ceiling in perspective. No crease or change in exposure.
            pixels[x] = std::min(1.f,1.0001f - 0.5f * (600.f - y - .5f) / 2200.f);
        }
    }
    Require(staging->UnlockRect(0), "Unlock depth upload");
    Require(device->CreateTexture(width,height,1,0,D3DFMT_R32F,D3DPOOL_DEFAULT,texture.Put(),nullptr),
            "Create sampled depth");
    Require(device->UpdateTexture(staging.Get(),texture.Get()), "Upload fixture depth");
    const ambient_occlusion::Camera camera{.96f,.60f,1.0001f,-.5f};
    ambient_occlusion::Pass ao;
    for (bool lite : {false,true}) {
        Require(device->Clear(0,nullptr,D3DCLEAR_TARGET,0xffc0c0c0,1,0),"Clear reference");
        Require(device->BeginScene(),"Begin");
        if (ao.Draw(device.Get(),texture.Get(),camera,ambient_occlusion::Method::Adaptive,nullptr,1.f,lite)!=S_OK)
            throw std::runtime_error("AO pass skipped");
        Require(device->EndScene(),"End");
        Require(device->GetRenderTargetData(color.Get(),stage.Get()),"Read back");
        D3DLOCKED_RECT map{};
        Require(stage->LockRect(&map,nullptr,D3DLOCK_READONLY),"Map");
        float peak = 0;
        int row = 0;
        for(int y=12;y<510;++y){
            auto* p = static_cast<const BYTE*>(map.pBits) + map.Pitch*y;
            float loss=0;
            for(int x=200;x<1720;++x) loss+=192-p[x*4];
            loss/=1520;
            if(loss>peak){ peak=loss; row=y; }
            if(y>=250 && y<=263) std::printf("%.1f ",loss);
        }
        std::printf("lite=%d peak loss %.2f at row %d\n",lite,peak,row);
        Require(stage->UnlockRect(),"Unmap");
        if (peak > 1.f) throw std::runtime_error("Unexpected AO on a smooth ceiling");
    }
    return 0;
} catch (const std::exception &e) {
    std::fprintf(stderr,"%s\n",e.what());
    return 1;
}
