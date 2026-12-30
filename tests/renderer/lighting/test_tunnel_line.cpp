#include "../../../src/renderer/ambient/ambient_occlusion_d3d9.hpp"
#include "../../../src/renderer/optics/scenic_blur_d3d9.hpp"
#include <cmath>
#include <wincodec.h>

using movie_pass::Com;
using movie_pass::Require;

int wmain(int argc, wchar_t **argv) try {
    if (argc < 2)
        throw std::invalid_argument("Provide at least one tunnel capture");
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

    Require(CoInitializeEx(nullptr, COINIT_MULTITHREADED), "COM");
    Com<IWICImagingFactory> factory;
    Require(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_IWICImagingFactory,
                             factory.AsVoid()),
            "WIC");
    Com<IDirect3DSurface9> color, stage;
    Require(
        device->CreateRenderTarget(width, height, D3DFMT_A8R8G8B8, D3DMULTISAMPLE_NONE, 0, FALSE, color.Put(), nullptr),
        "Target");
    Require(
        device->CreateOffscreenPlainSurface(width, height, D3DFMT_A8R8G8B8, D3DPOOL_SYSTEMMEM, stage.Put(), nullptr),
        "Staging");
    Require(device->SetRenderTarget(0, color.Get()), "Set target");
    optical_effects::Pass optics;
    for (int i = 1; i < argc; ++i) {
        Com<IWICBitmapDecoder> reader;
        Require(factory->CreateDecoderFromFilename(argv[i], nullptr, GENERIC_READ, WICDecodeMetadataCacheOnLoad,
                                                   reader.Put()),
                "Read capture");
        Com<IWICBitmapFrameDecode> frame;
        Require(reader->GetFrame(0, frame.Put()), "Capture frame");
        Com<IWICFormatConverter> converter;
        Require(factory->CreateFormatConverter(converter.Put()), "Convert");
        Require(converter->Initialize(frame.Get(), GUID_WICPixelFormat32bppBGRA, WICBitmapDitherTypeNone, nullptr, 0,
                                      WICBitmapPaletteTypeCustom),
                "BGRA");
        UINT w, h;
        Require(frame->GetSize(&w, &h), "Frame size");
        if (w != width || h != height)
            throw std::runtime_error("Expected 1920 x 1200 capture");
        D3DLOCKED_RECT lock{};
        Require(stage->LockRect(&lock, nullptr, 0), "Lock");
        Require(converter->CopyPixels(nullptr, lock.Pitch, lock.Pitch * height, (BYTE *)lock.pBits), "Input pixels");
        auto light = [&](int x, int y) {
            const auto *p = (const BYTE *)lock.pBits + y * lock.Pitch + 4 * x;
            return (p[2] * 54 + p[1] * 183 + p[0] * 19) / 256.f;
        };
        auto contrast = [&](int x0, int x1) {
            float total = 0;
            for (int x = x0; x < x1; ++x)
                total += .5f * (light(x, 252) + light(x, 262)) - light(x, 257);
            return total / (x1 - x0);
        };
        std::vector<float> base;
        for (int y = 0; y < 1200; ++y)
            for (int x = 0; x < 1920; ++x)
                base.push_back(light(x, y));
        float before = contrast(300, 1350);
        float left = contrast(340, 525), middle = contrast(900, 1090);
        float spot = contrast(1145,1175), wall = contrast(1300,1790);
        for (bool bloom : {false, true}) {
            if (bloom)
                Require(stage->LockRect(&lock, nullptr, 0), "Remap for optical effects");
            if (bloom)
                Require(converter->CopyPixels(nullptr, lock.Pitch, lock.Pitch * height, (BYTE *)lock.pBits), "Reload");
            Require(stage->UnlockRect(), "Unlock");
            Require(device->UpdateSurface(stage.Get(), nullptr, color.Get(), nullptr), "Upload");
            camera_treatment::Settings grade{};
            grade.world360Desaturation = 0.08f;
            Require(device->BeginScene(), "Begin scene");
            if (optics.Draw(device.Get(), bloom, nullptr, 0, {}, grade) != S_OK)
                throw std::runtime_error("Camera treatment skipped");
            Require(device->EndScene(), "End scene");
            Require(device->GetRenderTargetData(color.Get(), stage.Get()), "Readback");
            Require(stage->LockRect(&lock, nullptr, D3DLOCK_READONLY), "Lock readback");
            UINT changes = 0, bottom = 0;
            for (int y = 0; y < 1200; ++y)
                for (int x = 0; x < 1920; ++x)
                    if (std::abs(light(x, y) - base[y * 1920 + x]) > 3) {
                        if (y >= 600)
                            ++bottom;
                        if (std::abs(y - 257) > 7)
                            ++changes;
                    }
            float after = contrast(300, 1350);
            std::printf(bloom ? "bloom " : "direct ");
            std::printf("frame %d: row %.2f -> %.2f left %.2f -> %.2f center %.2f -> %.2f changed elsewhere=%u bottom=%u\n",
                        i, before, after, left, contrast(340, 525), middle, contrast(900, 1090), changes, bottom);
            std::printf("spot %.2f -> %.2f wall %.2f -> %.2f\n",spot,contrast(1145,1175),wall,contrast(1300,1790));
            if ((!bloom && (bottom || changes)) || (before > 6 && std::abs(after) > before * .48f) ||
                (spot > 18 && std::abs(contrast(1145,1175)) > 5))
                throw std::runtime_error("Row recovery failed");
            Require(stage->UnlockRect(), "Unmap");
        }
    }
    return 0;
} catch (const std::exception &e) {
    std::fprintf(stderr, "%s\n", e.what());
    return 1;
}
