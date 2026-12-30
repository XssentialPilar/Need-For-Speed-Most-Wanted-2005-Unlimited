#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <d3d9.h>
#include <algorithm>
#include <array>
#include <cstdio>
#include <stdexcept>
#include "../../../src/runtime/nfs_performance.hpp"
#include "../../../src/runtime/nfs_streaming_io.hpp"
#include "../../../src/renderer/ambient/ambient_occlusion_d3d9.hpp"

using movie_pass::Com;
using movie_pass::Require;

struct File {
    HANDLE handle = INVALID_HANDLE_VALUE;
    ~File() { if (handle != INVALID_HANDLE_VALUE) CloseHandle(handle); }
};

void Check(bool success, const char* problem) {
    if (!success) throw std::runtime_error(problem);
}

void CheckReadAhead(const wchar_t* path) {
    File file{CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr)};
    Check(file.handle != INVALID_HANDLE_VALUE, "Open the real texture bank");
    File overlap{ReOpenFile(file.handle, GENERIC_READ, FILE_SHARE_READ, FILE_FLAG_OVERLAPPED | FILE_FLAG_RANDOM_ACCESS)};
    Check(overlap.handle != INVALID_HANDLE_VALUE, "Reopen the texture bank for read ahead");
    constexpr DWORD offset = 1024 * 1024, size = 11 * 1024 * 1024;
    LARGE_INTEGER position{};
    position.QuadPart = offset;
    auto expected = std::make_unique<BYTE[]>(size);
    DWORD received = 0;
    Check(SetFilePointerEx(file.handle, position, nullptr, FILE_BEGIN) &&
          ReadFile(file.handle, expected.get(), size, &received, nullptr) && received == size,
          "Read the synchronous reference");
    unlimited_streaming::ArchiveRead read;
    Check(read.Start(overlap.handle, offset, size), "Start the texture read");
    const auto start = GetTickCount64();
    auto result = read.Poll();
    while (result == unlimited_streaming::ReadResult::Pending && GetTickCount64() - start < 5000) {
        Sleep(1);
        result = read.Poll();
    }
    Check(result == unlimited_streaming::ReadResult::Complete && read.Size() == size && read.Offset() == offset &&
          std::equal(expected.get(), expected.get() + size, read.Data()), "Read-ahead bytes differ from the archive");
    read.Cancel();
    Check(read.Start(overlap.handle, offset + size, size), "Start a read before display teardown");
    read.Cancel();
    Check(read.Start(overlap.handle, offset, 65536), "Restart read ahead after teardown");
    read.Cancel();
    std::printf("Texture streaming: %lu bytes matched; cancellation and restart passed\n",
                static_cast<unsigned long>(size));
}

constexpr UINT width = 1280, height = 720;

void MakeDepth(IDirect3DDevice9* device, Com<IDirect3DTexture9>& texture) {
    Com<IDirect3DTexture9> staging;
    Require(device->CreateTexture(width,height,1,0,D3DFMT_R32F,D3DPOOL_SYSTEMMEM,staging.Put(),nullptr),
            "Create depth upload");
    D3DLOCKED_RECT map{};
    Require(staging->LockRect(0,&map,nullptr,0), "Map depth upload");
    for (unsigned y = 0; y < height; ++y) {
        auto* pixels = reinterpret_cast<float*>(static_cast<BYTE*>(map.pBits) + map.Pitch * y);
        for (unsigned x = 0; x < width; ++x) {
            const bool box = x >= 380 && x < 900 && y >= 160 && y < 560;
            const float z = box ? 9.5f : 10.f + float(y) * 0.0012f;
            pixels[x] = 1.0001f - 0.5f / z;
        }
    }
    Require(staging->UnlockRect(0), "Unlock depth upload");
    Require(device->CreateTexture(width,height,1,0,D3DFMT_R32F,D3DPOOL_DEFAULT,texture.Put(),nullptr),
            "Create sampled depth");
    Require(device->UpdateTexture(staging.Get(),texture.Get()), "Upload fixture depth");
}

void WaitForGpu(IDirect3DQuery9* fence) {
    const auto start = GetTickCount64();
    HRESULT result;
    do {
        result = fence->GetData(nullptr,0,D3DGETDATA_FLUSH);
        if (result != S_FALSE) break;
        Check(GetTickCount64() - start < 5000, "Timed out while waiting for the AO fixture");
        SwitchToThread();
    } while (true);
    Require(result, "Wait for AO fixture");
}

unsigned AmbientPixels(IDirect3DDevice9* device, IDirect3DSurface9* color) {
    Com<IDirect3DSurface9> copy;
    Require(device->CreateOffscreenPlainSurface(width,height,D3DFMT_A8R8G8B8,D3DPOOL_SYSTEMMEM,copy.Put(),nullptr),
            "Create AO readback");
    Require(device->GetRenderTargetData(color,copy.Get()), "Read rendered AO");
    D3DLOCKED_RECT map{};
    Require(copy->LockRect(&map,nullptr,D3DLOCK_READONLY), "Map rendered AO");
    unsigned pixels = 0;
    for (unsigned y = 0; y < height; ++y) {
        const auto* row = reinterpret_cast<const DWORD*>(static_cast<const BYTE*>(map.pBits) + map.Pitch * y);
        for (unsigned x = 0; x < width; ++x)
            pixels += (row[x] & 255) < 190;
    }
    Require(copy->UnlockRect(), "Unlock rendered AO");
    return pixels;
}

void CheckAmbientModes() {
    const HWND host = CreateWindowW(L"STATIC",L"",WS_POPUP,0,0,320,200,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    Check(host != nullptr,"Create hidden AO fixture");
    {
        Com<IDirect3D9Ex> factory;
        Require(Direct3DCreate9Ex(D3D_SDK_VERSION,factory.Put()),"Create Direct3D 9Ex");
        D3DADAPTER_IDENTIFIER9 info{};
        Require(factory->GetAdapterIdentifier(0,0,&info),"Identify test adapter");
        std::printf("GPU: %s\n",info.Description);
        D3DPRESENT_PARAMETERS pp{};
        pp.Windowed = TRUE;
        pp.hDeviceWindow = host;
        pp.SwapEffect = D3DSWAPEFFECT_DISCARD;
        pp.BackBufferFormat = D3DFMT_A8R8G8B8;
        pp.BackBufferWidth = width;
        pp.BackBufferHeight = height;
        Com<IDirect3DDevice9> device;
        Require(factory->CreateDevice(0,D3DDEVTYPE_HAL,host,D3DCREATE_SOFTWARE_VERTEXPROCESSING,&pp,device.Put()),
                "Create AO fixture device");
        Com<IDirect3DTexture9> depth;
        MakeDepth(device.Get(),depth);
        Com<IDirect3DSurface9> color;
        Require(device->GetRenderTarget(0,color.Put()),"Get fixture color");
        Com<IDirect3DQuery9> fence;
        Require(device->CreateQuery(D3DQUERYTYPE_EVENT,fence.Put()),"Create GPU event");
        const ambient_occlusion::Camera camera{1.1f,0.75f,1.0001f,-0.5f};
        // Separate resources to measure steady state rather than allocations.
        ambient_occlusion::Pass passes[2];
        auto draw = [&](unsigned mode, ambient_occlusion::Method algorithm) {
            Require(device->Clear(0,nullptr,D3DCLEAR_TARGET,0xffc0c0c0,1,0),"Clear AO reference");
            Require(device->BeginScene(),"Begin AO fixture");
            Check(passes[mode].Draw(device.Get(),depth.Get(),camera,algorithm,nullptr,1.f,mode != 0) == S_OK,
                  "Native AO did not render");
            Require(device->EndScene(),"End AO fixture");
        };
        LARGE_INTEGER frequency{}, begin{}, end{};
        QueryPerformanceFrequency(&frequency);
        for (auto algorithm : {ambient_occlusion::Method::SSAO, ambient_occlusion::Method::GTAO}) {
            std::array<unsigned,2> affected{};
            for (unsigned mode = 0; mode < 2; ++mode) {
                draw(mode,algorithm);
                affected[mode] = AmbientPixels(device.Get(),color.Get());
                Check(affected[mode] > 0 && affected[mode] < width*height/4,"AO must stay localized near geometry");
            }
            std::array<std::array<double,7>,2> times{};
            constexpr unsigned draws = 30;
            for (unsigned iteration = 0; iteration < times[0].size(); ++iteration) {
                for (unsigned pass = 0; pass < 2; ++pass) {
                    const unsigned mode = (iteration + pass) % 2;
                    QueryPerformanceCounter(&begin);
                    for (unsigned frame = 0; frame < draws; ++frame) draw(mode,algorithm);
                    Require(fence.Get()->Issue(D3DISSUE_END),"Signal AO fixture");
                    WaitForGpu(fence.Get());
                    QueryPerformanceCounter(&end);
                    times[mode][iteration] = 1000. * (end.QuadPart - begin.QuadPart) / (frequency.QuadPart * draws);
                }
            }
            for (auto& mode : times) std::sort(mode.begin(),mode.end());
            std::printf("%s 720p: normal %.3f ms, lightweight %.3f ms, localized pixels %u -> %u\n",
                        algorithm == ambient_occlusion::Method::SSAO ? "SSAO" : "GTAO",
                        times[0][3],times[1][3],affected[0],affected[1]);
        }
    }
    DestroyWindow(host);
}

int wmain(int argc, wchar_t** argv) try {
    using namespace unlimited_performance;
    constexpr std::uint64_t gib = 1024ull * 1024 * 1024;
    static_assert(Lightweight(Mode::Automatic,8,16*gib,true,512*gib/1024));
    static_assert(Lightweight(Mode::Automatic,4,16*gib,true,4*gib));
    static_assert(Lightweight(Mode::Automatic,8,4*gib,false,0));
    static_assert(!Lightweight(Mode::Automatic,8,16*gib,true,4*gib));
    static_assert(!Lightweight(Mode::Full,2,4*gib,true,0));
    static_assert(Lightweight(Mode::Lightweight,16,32*gib,true,8*gib));
    static_assert(SampleExtent(1280,4) == 320 && SampleExtent(721,4) == 181);
    Check(argc == 2, "Pass the installed remaster texture bank");
    CheckReadAhead(argv[1]);
    CheckAmbientModes();
    return 0;
} catch (const std::exception& error) {
    std::fprintf(stderr,"%s\n",error.what());
    return 1;
}
