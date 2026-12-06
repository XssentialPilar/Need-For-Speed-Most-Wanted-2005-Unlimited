#include "movie_hevc.hpp"

int wmain(int argc, wchar_t** argv) {
    try {
        if (argc != 3) throw std::runtime_error("Usage: movie_hevc_check <codec directory> <MP4>");
        using movie_pass::Com;
        using movie_pass::Require;
        HWND window = CreateWindowExW(0, L"STATIC", L"", WS_POPUP, 0, 0, 640, 360,
                                      nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
        if (!window) throw std::runtime_error("Create test window");
        Com<IDirect3D9> d3d;
        *d3d.Put() = Direct3DCreate9(D3D_SDK_VERSION);
        if (!d3d.Get()) throw std::runtime_error("Create D3D9");
        D3DPRESENT_PARAMETERS pp{};
        pp.hDeviceWindow = window;
        pp.Windowed = TRUE;
        pp.SwapEffect = D3DSWAPEFFECT_DISCARD;
        pp.BackBufferWidth = 640;
        pp.BackBufferHeight = 360;
        Com<IDirect3DDevice9> device;
        Require(d3d->CreateDevice(0, D3DDEVTYPE_HAL, window, D3DCREATE_HARDWARE_VERTEXPROCESSING,
                                  &pp, device.Put()), "Create test device");
        movie_hevc::DecoderApi api(argv[1]);
        movie_hevc::Movie movie(api);
        movie.Open(argv[2], device.Get(), 3.0);
        if (movie.Width() != 3840 || movie.Height() != 2160)
            throw std::runtime_error("Unexpected movie dimensions");
        const auto start = GetTickCount64();
        for (int i = 0; i < 360; ++i) {
            Require(device->BeginScene(), "BeginScene");
            movie.Advance(device.Get(), i / 120.0);
            Require(device->EndScene(), "EndScene");
            if (movie.DecodedFrames() != static_cast<unsigned>(i + 1) || !movie.Texture())
                throw std::runtime_error("Playback missed a due frame");
        }
        Com<IDirect3DSurface9> output, readback;
        Require(movie.Texture()->GetSurfaceLevel(0, output.Put()), "Get video output");
        Require(device->CreateOffscreenPlainSurface(movie.Width(), movie.Height(), D3DFMT_X8R8G8B8,
                D3DPOOL_SYSTEMMEM, readback.Put(), nullptr), "Create readback");
        Require(device->GetRenderTargetData(output.Get(), readback.Get()), "Read rendered frame");
        D3DLOCKED_RECT pixels{};
        Require(readback->LockRect(&pixels, nullptr, D3DLOCK_READONLY), "Lock readback");
        unsigned variation = 0;
        const auto* row = static_cast<const std::uint8_t*>(pixels.pBits) + pixels.Pitch * 1080;
        for (unsigned x = 4; x < 3840 * 4; x += 4) variation += row[x] != row[x-4];
        Require(readback->UnlockRect(), "Unlock readback");
        if (variation < 10) throw std::runtime_error("Unexpected flat video output");
        std::printf("PASS: %u x %u, %u decoded, %u converted, %llu ms with final GPU readback\n",
                    movie.Width(), movie.Height(), movie.DecodedFrames(), movie.PresentedFrames(),
                    static_cast<unsigned long long>(GetTickCount64() - start));
        return 0;
    } catch (const std::exception& error) {
        std::fprintf(stderr, "FAIL: %s\n", error.what());
        return 1;
    }
}
