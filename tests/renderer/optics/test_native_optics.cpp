#include "../../../src/renderer/optics/native_optics_d3d12.hpp"
#include "../../../src/renderer/optics/optical_effects_d3d9.hpp"
#include <cstdio>
#include <string>
#include <vector>

using optical_effects::EmitterProfile;
using optical_effects::LightSource;
using movie_pass::Com;
using movie_pass::Require;

namespace {
constexpr UINT width = 640, height = 400;
using Pixels = std::vector<DWORD>;

Pixels Draw(IDirect3DDevice9* device, IDirect3DSurface9* target, D3DMULTISAMPLE_TYPE samples,
            bool bloom, const LightSource* input, unsigned count, optical_effects::Pass* legacy,
            optical_effects::native::GameOptics* modern, unsigned api = 12, const D3DVIEWPORT9* subview = nullptr) {
    Require(device->SetRenderTarget(0, target), "Set optical test surface");
    const D3DVIEWPORT9 view{0, 0, width, height, 0, 1};
    Require(device->SetViewport(&view), "Set optical test viewport");
    Require(device->Clear(0, nullptr, D3DCLEAR_TARGET, 0xff252f33, 1, 0), "Clear optical image");
    const D3DRECT sun{150, 55, 194, 99}, tube{462, 142, 506, 150};
    Require(device->Clear(1, &sun, D3DCLEAR_TARGET, 0xfffff5e0, 1, 0), "Clear solar source");
    Require(device->Clear(1, &tube, D3DCLEAR_TARGET, 0xffd7fff0, 1, 0), "Clear tube source");
    if (subview) Require(device->SetViewport(subview), "Set cropped optical viewport");
    Require(device->BeginScene(), "Begin optical test scene");
    if (legacy) Require(legacy->Draw(device, bloom, input, count), "Draw reference optics");
    if (modern && !modern->Draw(device, bloom, input, count, {}, api))
        throw std::runtime_error(std::string("Native optics did not run: ") + modern->LastError());
    Require(device->EndScene(), "End optical test scene");
    Com<IDirect3DSurface9> resolved, read;
    if (samples != D3DMULTISAMPLE_NONE) {
        Require(device->CreateRenderTarget(width, height, D3DFMT_X8R8G8B8, D3DMULTISAMPLE_NONE, 0, FALSE,
                                           resolved.Put(), nullptr), "Allocate resolved test surface");
        Require(device->StretchRect(target, nullptr, resolved.Get(), nullptr, D3DTEXF_NONE), "Resolve test output");
        target = resolved.Get();
    }
    Require(device->CreateOffscreenPlainSurface(width, height, D3DFMT_X8R8G8B8, D3DPOOL_SYSTEMMEM, read.Put(), nullptr),
            "Allocate optical readback");
    Require(device->GetRenderTargetData(target, read.Get()), "Read optical image");
    D3DLOCKED_RECT map{};
    Require(read->LockRect(&map, nullptr, D3DLOCK_READONLY), "Map optical image");
    Pixels pixels(width * height);
    for (unsigned y = 0; y < height; ++y)
        std::memcpy(pixels.data() + y * width, static_cast<const BYTE*>(map.pBits) + y * map.Pitch, width * 4);
    Require(read->UnlockRect(), "Unlock optical image");
    return pixels;
}

void Compare(const Pixels& original, const Pixels& legacy, const Pixels& modern) {
    unsigned changed = 0, maxError = 0;
    UINT64 total = 0;
    for (std::size_t i = 0; i < legacy.size(); ++i) {
        changed += (modern[i] & 0xffffffu) != (original[i] & 0xffffffu);
        for (unsigned shift : {0u, 8u, 16u}) {
            const auto a = int((legacy[i] >> shift) & 255);
            const auto b = int((modern[i] >> shift) & 255);
            const auto error = unsigned(std::abs(a - b));
            maxError = std::max(maxError, error);
            total += error;
        }
    }
    const double mean = double(total) / (legacy.size() * 3);
    std::printf("changed pixels %u, max channel error %u, mean %.5f\n", changed, maxError, mean);
    if (changed < 800 || maxError > 5 || mean > 0.15) throw std::runtime_error("Optical comparison exceeded tolerance");
}
} // namespace

int main() {
    const auto window = CreateWindowW(L"STATIC", L"Optical rendering comparison", WS_POPUP, 0, 0, 64, 64, nullptr,
                                      nullptr, GetModuleHandleW(nullptr), nullptr);
    if (!window) return 1;
    int status = 1;
    try {
        const auto library = LoadLibraryExW(L"d3d9.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        Com<IDirect3D9> factory;
        *factory.Put() = scene_hud::CreateInteropFactory(library, D3D_SDK_VERSION);
        if (!factory.Get()) throw std::runtime_error("Could not create 9On12 test factory");
        D3DPRESENT_PARAMETERS config{};
        config.Windowed = TRUE;
        config.hDeviceWindow = window;
        config.SwapEffect = D3DSWAPEFFECT_DISCARD;
        config.BackBufferWidth = config.BackBufferHeight = 64;
        UINT adapters = 0;
        for (UINT adapter = 0; adapter < factory->GetAdapterCount(); ++adapter) {
            Com<IDirect3DDevice9> device;
            if (FAILED(factory->CreateDevice(adapter, D3DDEVTYPE_HAL, window, D3DCREATE_HARDWARE_VERTEXPROCESSING,
                                              &config, device.Put()))) continue;
            ++adapters;
            D3DADAPTER_IDENTIFIER9 id{};
            Require(factory->GetAdapterIdentifier(adapter, 0, &id), "Read test adapter name");
            optical_effects::Pass legacy;
            optical_effects::native::GameOptics modern;
            LightSource lights[]{
                {172.f / width, 77.f / height, 1.74f, .043f, 1, .92f, .71f, float(EmitterProfile::Sun)},
                {484.f / width, 146.f / height, 1.15f, .029f, .66f, 1, .91f, float(EmitterProfile::Fixture), 20.f / width}
            };
            lights[0].elevation = .32f;
            lights[0].nativeSunCoverage = .82f;
            lights[1].fixtureReflection = .75f;
            lights[1].motionY = -.05f;
            for (const auto samples : {D3DMULTISAMPLE_NONE, D3DMULTISAMPLE_4_SAMPLES}) {
                Com<IDirect3DSurface9> target;
                if (FAILED(device->CreateRenderTarget(width, height, D3DFMT_X8R8G8B8, samples, 0, FALSE, target.Put(), nullptr))) {
                    if (!samples) throw std::runtime_error("Missing standard render target");
                    continue;
                }
                const auto plain = Draw(device.Get(), target.Get(), samples, false, nullptr, 0, nullptr, nullptr);
                std::array<Pixels, 3> reference;
                for (unsigned effects = 1; effects <= 3; ++effects)
                    reference[effects - 1] = Draw(device.Get(), target.Get(), samples, (effects & 1) != 0, lights,
                        (effects & 2) ? unsigned(std::size(lights)) : 0, &legacy, nullptr);
                for (unsigned api : {11u, 12u, 13u}) {
                    for (unsigned effects = 1; effects <= 3; ++effects) {
                        const bool bloom = (effects & 1) != 0;
                        const unsigned count = (effects & 2) ? unsigned(std::size(lights)) : 0;
                        const auto actual = Draw(device.Get(), target.Get(), samples, bloom, lights, count, nullptr, &modern, api);
                        const char* backend = api == 11 ? "Direct3D 11" : api == 12 ? "Direct3D 12" : "Vulkan";
                        std::printf("%s %s MSAA %u effects %u: ", id.Description, backend, samples, effects);
                        Compare(plain, reference[effects - 1], actual);
                    }
                    const auto steady = Draw(device.Get(), target.Get(), samples, true, lights, unsigned(std::size(lights)),
                                             nullptr, &modern, api);
                    for (unsigned repeat = 0; repeat < 16; ++repeat)
                        if (steady != Draw(device.Get(), target.Get(), samples, true, lights, unsigned(std::size(lights)),
                                           nullptr, &modern, api)) throw std::runtime_error("Optical output changed on consecutive frames");
                    const D3DVIEWPORT9 crop{48, 20, 560, 340, 0, 1};
                    const auto expectedCrop = Draw(device.Get(), target.Get(), samples, true, lights, 0, &legacy, nullptr, api, &crop);
                    const auto actualCrop = Draw(device.Get(), target.Get(), samples, true, lights, 0, nullptr, &modern, api, &crop);
                    std::printf("%s API %u MSAA %u subview: ", id.Description, api, samples);
                    Compare(plain, expectedCrop, actualCrop);
                    modern.Reset();
                }
            }
        }
        if (!adapters) throw std::runtime_error("No compatible GPU available for optical testing");
        status = 0;
    } catch (const std::exception& error) { std::fprintf(stderr, "%s\n", error.what()); }
    DestroyWindow(window);
    return status;
}
