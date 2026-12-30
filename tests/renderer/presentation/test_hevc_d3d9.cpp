#include "../../../src/renderer/movies/movie_hevc.hpp"

static bool HasPicture(IDirect3DDevice9* device, movie_hevc::Movie& movie) {
    using movie_pass::Require;
    movie_pass::Com<IDirect3DSurface9> output, readback;
    Require(movie.Texture()->GetSurfaceLevel(0, output.Put()), "Get video output");
    Require(device->CreateOffscreenPlainSurface(movie.Width(), movie.Height(), D3DFMT_X8R8G8B8,
            D3DPOOL_SYSTEMMEM, readback.Put(), nullptr), "Create readback");
    Require(device->GetRenderTargetData(output.Get(), readback.Get()), "Read rendered frame");
    D3DLOCKED_RECT pixels{};
    Require(readback->LockRect(&pixels, nullptr, D3DLOCK_READONLY), "Lock readback");
    unsigned variation = 0;
    for (unsigned y = movie.Height()/4; y < movie.Height(); y += movie.Height()/4) {
        const auto* row = static_cast<const DWORD*>(pixels.pBits) + y * pixels.Pitch / sizeof(DWORD);
        for (unsigned x = 1; x < movie.Width(); ++x) variation += (row[x] & 0xffffff) != (row[x-1] & 0xffffff);
    }
    Require(readback->UnlockRect(), "Unlock readback");
    return variation >= 10;
}

int wmain(int argc, wchar_t** argv) {
    try {
        if (argc != 3 && argc != 4) throw std::runtime_error("Usage: movie_hevc_check <codec directory> <MP4> [30fps catalog frame count]");
        const bool catalog = argc == 4;
        const int frames = catalog ? std::stoi(argv[3]) : 360;
        if (frames <= 0) throw std::runtime_error("Expected a positive frame count");
        const double fps = catalog ? 30.0 : 120.0;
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
        movie.Open(argv[2], device.Get(), frames / fps);
        if (movie.Width() != 3840 || movie.Height() != 2160)
            throw std::runtime_error("Unexpected movie dimensions");
        const auto start = GetTickCount64();
        bool picture = false;
        for (int i = 0; i < frames; ++i) {
            Require(device->BeginScene(), "BeginScene");
            movie.Advance(device.Get(), i / fps);
            Require(device->EndScene(), "EndScene");
            if (movie.DecodedFrames() != static_cast<unsigned>(i + 1) || !movie.Texture())
                throw std::runtime_error("Playback missed a due frame");
            if (catalog && !picture && (i == frames/4 || i == frames/2 || i == 3*frames/4))
                picture = HasPicture(device.Get(), movie);
        }
        if (!picture && !HasPicture(device.Get(),movie)) throw std::runtime_error("Unexpected flat video output");
        std::printf("PASS: %u x %u, %u decoded, %u converted, %llu ms with GPU readback\n",
                    movie.Width(), movie.Height(), movie.DecodedFrames(), movie.PresentedFrames(),
                    static_cast<unsigned long long>(GetTickCount64() - start));
        return 0;
    } catch (const std::exception& error) {
        std::fprintf(stderr, "FAIL: %s\n", error.what());
        return 1;
    }
}

