#pragma once
#include "renderer-lab/scenic_blur_d3d9.hpp"

namespace {

using AmbientMethod = ambient_occlusion::Method;
constexpr auto defaultAmbientMethod = AmbientMethod::GTAO;
AmbientMethod ambientMethod = defaultAmbientMethod;
int ambientStrength = 100;
constexpr wchar_t ambientMethodKey[] = L"AmbientOcclusion";
constexpr wchar_t ambientStrengthKey[] = L"AmbientOcclusionIntensity";
constexpr wchar_t scenicBlurKey[] = L"ScenicBlur";
scenic_blur::Mode scenicBlurMode = scenic_blur::Mode::Off;
auto& scenicPasses = *new std::array<scenic_blur::Pass, 5>;

using DepthBind = HRESULT (WINAPI*)(IDirect3DDevice9*, IDirect3DSurface9*);
using SceneClear = HRESULT (WINAPI*)(IDirect3DDevice9*, DWORD, const D3DRECT*, DWORD, D3DCOLOR, float, DWORD);
DepthBind originalDepthBind = nullptr;
SceneClear originalSceneClear = nullptr;
ambient_occlusion::Pass& ambientPass = *new ambient_occlusion::Pass;
auto& ambientPeer = *new std::unique_ptr<ambient_occlusion::SharedDepthEffects>;
auto& ambientPass12 = *new std::unique_ptr<ambient_occlusion::Pass12>;
auto& ambientQueues = *new scene_hud::InteropQueues;
ULONGLONG ambientRetryAt{}, ambientRetry12At{};
constexpr const char* ambientLabels[] {"", "SSAO", "GTAO", "HBAO+", "CACAO", "HBAO DX9", "Adaptive AO DX9"};
static_assert(std::size(ambientLabels) == static_cast<unsigned>(AmbientMethod::Count));

struct AmbientDepth {
    movie_pass::Com<IDirect3DTexture9> texture;
    movie_pass::Com<IDirect3DSurface9> source, readable, color;
    D3DSURFACE_DESC buffer{};
    bool available{}, native12{}, scenicShader{}, ready{}, multisampled{}, resz{}, nvRegistered{};
    ULONGLONG nextAttempt{};
};

AmbientDepth& ambientDepth = *new AmbientDepth;

bool AmbientEnabled() {
    return ambientMethod != AmbientMethod::Off && ambientStrength > 0;
}

bool UsesAmbient12() {
    return ambientDepth.native12 && AmbientEnabled();
}

bool ScenicBlurAvailable() {
    return ambientDepth.available && ambientDepth.scenicShader && !ambientDepth.native12;
}

unsigned MotionBlurStrength();

bool NeedsReadableCameraDepth() {
    return (AmbientEnabled() && !UsesAmbient12()) ||
           (ScenicBlurAvailable() && scenicBlurMode != scenic_blur::Mode::Off) ||
           (ambientDepth.available && !ambientDepth.native12 && MotionBlurStrength() > 0);
}

struct NvidiaDepthApi {
    using ResourceCall = int (__cdecl*)(IDirect3DResource9*);
    using Stretch = int (__cdecl*)(IDirect3DDevice9*, IDirect3DResource9*, const RECT*,
                                  IDirect3DResource9*, const RECT*, D3DTEXTUREFILTERTYPE);
    ResourceCall add{}, remove{};
    Stretch copy{};

    NvidiaDepthApi() {
        const auto library = LoadLibraryExW(L"nvapi.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        using Query = void* (__cdecl*)(unsigned);
        const auto query = library ? reinterpret_cast<Query>(GetProcAddress(library, "nvapi_QueryInterface")) : nullptr;
        if (!query) return;
        const auto init = reinterpret_cast<int (__cdecl*)()>(query(0x0150e828));
        if (!init || init() != 0) return;
        add = reinterpret_cast<ResourceCall>(query(0xa064bdfc));
        remove = reinterpret_cast<ResourceCall>(query(0xbb2b17aa));
        copy = reinterpret_cast<Stretch>(query(0x22de03aa));
    }
    bool Ready() const { return add && remove && copy; }
};

const NvidiaDepthApi& NvidiaDepth() {
    static const NvidiaDepthApi api;
    return api;
}

void ReleaseAmbientRegistration() {
    if (!ambientDepth.nvRegistered) return;
    NvidiaDepth().remove(ambientDepth.texture.Get());
    NvidiaDepth().remove(ambientDepth.source.Get());
    ambientDepth.nvRegistered = false;
}

void ResetAmbientOcclusion() {
    ambientPass.Reset();
    for (auto& pass : scenicPasses) pass.Reset();
    ambientPeer.reset();
    ambientPass12.reset();
    ambientRetryAt = ambientRetry12At = 0;
    ReleaseAmbientRegistration();
    ambientDepth.readable.Reset();
    ambientDepth.source.Reset();
    ambientDepth.color.Reset();
    ambientDepth.texture.Reset();
    ambientDepth.buffer = {};
    ambientDepth.available = ambientDepth.native12 = ambientDepth.scenicShader = false;
    ambientDepth.ready = ambientDepth.multisampled = ambientDepth.resz = false;
    ambientDepth.nextAttempt = 0;
}

void DetectAmbientDepth(IDirect3DDevice9* device) {
    movie_pass::Com<scene_hud::Interop> interop;
    movie_pass::Com<ID3D12Device> native;
    ambientDepth.native12 = nativePassesAtStartup != 9 &&
        SUCCEEDED(device->QueryInterface(scene_hud::InteropId, interop.AsVoid())) &&
        SUCCEEDED(interop->GetD3D12Device(__uuidof(ID3D12Device), native.AsVoid())) && ambientQueues.Queue(native.Get());
    movie_pass::Com<IDirect3D9> api;
    movie_pass::Com<IDirect3DSurface9> back;
    D3DDEVICE_CREATION_PARAMETERS creation{};
    D3DDISPLAYMODE mode{};
    if (SUCCEEDED(device->GetDirect3D(api.Put())) &&
        SUCCEEDED(device->GetCreationParameters(&creation)) &&
        SUCCEEDED(api->GetAdapterDisplayMode(creation.AdapterOrdinal, &mode)) &&
        SUCCEEDED(device->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, back.Put())) &&
        SUCCEEDED(back->GetDesc(&ambientDepth.buffer))) {
        const auto support = api->CheckDeviceFormat(creation.AdapterOrdinal, creation.DeviceType, mode.Format,
                        D3DUSAGE_DEPTHSTENCIL, D3DRTYPE_TEXTURE, ambient_occlusion::readableDepth);
        constexpr auto code = static_cast<D3DFORMAT>(MAKEFOURCC('R','E','S','Z'));
        ambientDepth.resz = SUCCEEDED(api->CheckDeviceFormat(creation.AdapterOrdinal, creation.DeviceType, mode.Format,
                                                            D3DUSAGE_RENDERTARGET, D3DRTYPE_SURFACE, code));
        ambientDepth.available = SUCCEEDED(support) && (ambientDepth.buffer.MultiSampleType == D3DMULTISAMPLE_NONE ||
                                  ambientDepth.resz || NvidiaDepth().Ready());
        D3DCAPS9 caps{};
        ambientDepth.scenicShader = SUCCEEDED(device->GetDeviceCaps(&caps)) &&
                                    caps.PixelShaderVersion >= D3DPS_VERSION(3, 0);
        if (LogFile log; log.file)
            std::fprintf(log.file, "Ambient depth: backbuffer=%ux%u msaa=%u INTZ=%08lx method=%u RESZ=%u D3D12=%u\n",
                ambientDepth.buffer.Width, ambientDepth.buffer.Height, unsigned(ambientDepth.buffer.MultiSampleType),
                support, unsigned(ambientMethod), ambientDepth.resz, ambientDepth.native12);
    }
}

HRESULT WINAPI BindAmbientDepth(IDirect3DDevice9* device, IDirect3DSurface9* requested) {
    if(device==trackedDevice && !unlimited_material_occlusion::buildingReceiverMap) unlimited_solar::DepthChanged();
    auto& scene = ambientDepth;
    if (device == trackedDevice && NeedsReadableCameraDepth() && requested && requested == scene.source.Get()) {
        movie_pass::Com<IDirect3DSurface9> target;
        if (!scene.multisampled && SUCCEEDED(device->GetRenderTarget(0, target.Put())) && target.Get() == scene.color.Get())
            return originalDepthBind(device, scene.readable.Get());
    }
    return originalDepthBind(device, requested);
}

void PrepareAmbientDepth(IDirect3DDevice9* device, bool beforeClear = true) {
    auto& scene = ambientDepth;
    movie_pass::Com<IDirect3DSurface9> source, target;
    if (FAILED(device->GetDepthStencilSurface(source.Put())) || FAILED(device->GetRenderTarget(0, target.Put()))) return;
    if (source.Get() && source.Get() == scene.readable.Get()) {
        scene.ready = target.Get() == scene.color.Get();
        return;
    }
    D3DSURFACE_DESC depth{}, color{};
    if (!source.Get() || !target.Get() || FAILED(source->GetDesc(&depth)) || FAILED(target->GetDesc(&color))) return;
    if (!color.Width || !color.Height ||
        (beforeClear && (color.Width * 2u < scene.buffer.Width || color.Height * 2u < scene.buffer.Height)))
        return;
    static unsigned notes = 0;
    if (!scene.ready && notes < 4) if (LogFile log; log.file) {
        ++notes;
        std::fprintf(log.file, "Ambient depth: scene=%ux%u depth=%ux%u fmt=%lu msaa=%u\n",
            color.Width, color.Height, depth.Width, depth.Height, static_cast<unsigned long>(depth.Format), unsigned(depth.MultiSampleType));
    }
    if ((depth.Format != D3DFMT_D24S8 && depth.Format != D3DFMT_D24X8 && depth.Format != D3DFMT_D16) ||
        depth.Width != color.Width || depth.Height != color.Height) return;
    if (scene.source.Get() == source.Get() && scene.color.Get() == target.Get() &&
        (beforeClear || scene.multisampled)) {
        scene.ready = scene.multisampled || SUCCEEDED(originalDepthBind(device, scene.readable.Get()));
        return;
    }
    movie_pass::Com<IDirect3DTexture9> texture;
    movie_pass::Com<IDirect3DSurface9> readable;
    if (depth.Format == ambient_occlusion::readableDepth) return;
    const auto now = GetTickCount64();
    if (now < scene.nextAttempt) return;
    const auto created = device->CreateTexture(depth.Width, depth.Height, 1, D3DUSAGE_DEPTHSTENCIL,
                         ambient_occlusion::readableDepth, D3DPOOL_DEFAULT, texture.Put(), nullptr);
    const bool multisampled = depth.MultiSampleType != D3DMULTISAMPLE_NONE || !beforeClear;
    if (!beforeClear && !NvidiaDepth().Ready() && !scene.resz) return;
    if (FAILED(created) || FAILED(texture->GetSurfaceLevel(0, readable.Put())) ||
        (!multisampled && FAILED(originalDepthBind(device, readable.Get())))) {
        scene.nextAttempt = now + 1500;
        return;
    }
    ReleaseAmbientRegistration();
    scene.multisampled = multisampled;
    if (multisampled && NvidiaDepth().Ready() && NvidiaDepth().add(source.Get()) == 0) {
        scene.nvRegistered = NvidiaDepth().add(texture.Get()) == 0;
        if (!scene.nvRegistered) NvidiaDepth().remove(source.Get());
    }
    scene.color.Swap(target);
    scene.source.Swap(source);
    scene.texture.Swap(texture);
    scene.readable.Swap(readable);
    scene.ready = true;
}

HRESULT WINAPI ClearAmbientScene(IDirect3DDevice9* device, DWORD count, const D3DRECT* rectangles,
                                 DWORD flags, D3DCOLOR color, float depth, DWORD stencil) {
    if(device==trackedDevice && !unlimited_material_occlusion::buildingReceiverMap && (flags&D3DCLEAR_ZBUFFER))
        unlimited_solar::DepthChanged();
    if (device == trackedDevice && !unlimited_material_occlusion::buildingReceiverMap && ambientDepth.available && (flags & D3DCLEAR_ZBUFFER) &&
        ambientDepth.buffer.MultiSampleType == D3DMULTISAMPLE_NONE &&
        (NeedsReadableCameraDepth() || ambientDepth.ready) && GameValue<unsigned>(gameFlowStateRva) == 6) {
        if (NeedsReadableCameraDepth()) {
            const D3DVIEWPORT9 originalViewport = [&] {
                D3DVIEWPORT9 viewport{};
                device->GetViewport(&viewport);
                return viewport;
            }();
            PrepareAmbientDepth(device);
            if (ambientDepth.ready && originalViewport.Width) device->SetViewport(&originalViewport);
        } else if (ambientDepth.ready) {
            movie_pass::Com<IDirect3DSurface9> current;
            if (SUCCEEDED(device->GetDepthStencilSurface(current.Put())) && current.Get() == ambientDepth.readable.Get())
                originalDepthBind(device, ambientDepth.source.Get());
            ambientDepth.ready = false;
        }
    }
    return originalSceneClear(device, count, rectangles, flags, color, depth, stencil);
}

bool InstallAmbientHooks(IDirect3DDevice9* device) {
    auto** methods = *reinterpret_cast<void***>(device);
    return unlimited_solar::depthTracking=(unlimited_material_occlusion::ReplaceIfNeeded(methods,39,&BindAmbientDepth,originalDepthBind) &&
           unlimited_material_occlusion::ReplaceIfNeeded(methods,43,&ClearAmbientScene,originalSceneClear));
}

bool ResolveAmbientDepth(IDirect3DDevice9* device, IDirect3DSurface9* target) {
    const auto& scene = ambientDepth;
    if (!scene.multisampled) return true;
    if (scene.nvRegistered) {
        const auto result = NvidiaDepth().copy(device, scene.source.Get(), nullptr, scene.texture.Get(), nullptr, D3DTEXF_NONE);
        if (result == 0) return true;
        static bool reported = false;
        if (!reported) {
            reported = true;
            if (LogFile log; log.file) std::fprintf(log.file, "Ambient depth: NVAPI resolve status=%d\n", result);
        }
    }
    if (!scene.resz) return false;
    movie_pass::Com<IDirect3DSurface9> previousDepth;
    movie_pass::Com<IDirect3DStateBlock9> state;
    D3DVIEWPORT9 viewport{};
    device->GetDepthStencilSurface(previousDepth.Put());
    if (FAILED(device->GetViewport(&viewport)) ||
        FAILED(device->CreateStateBlock(D3DSBT_ALL, state.Put())) || FAILED(state->Capture())) return false;
    optical_effects::FrameState restore(device, state.Get(), target, previousDepth.Get(), viewport);
    if (FAILED(originalDepthBind(device, scene.source.Get())) ||
        FAILED(device->SetTexture(0, scene.texture.Get()))) return false;
    device->SetVertexShader(nullptr);
    device->SetPixelShader(nullptr);
    device->SetFVF(D3DFVF_XYZRHW);
    for (const auto flag : {D3DRS_ZENABLE, D3DRS_ZWRITEENABLE, D3DRS_STENCILENABLE, D3DRS_COLORWRITEENABLE})
        device->SetRenderState(flag, FALSE);
    const float vertex[]{float(viewport.X), float(viewport.Y), 0.f, 1.f};
    return SUCCEEDED(device->DrawPrimitiveUP(D3DPT_POINTLIST, 1, vertex, sizeof(vertex))) &&
           SUCCEEDED(device->SetRenderState(D3DRS_POINTSIZE, MAKEFOURCC('R','E','S','Z')));
}

void DrawCameraDepthEffects(IDirect3DDevice9* device, const D3DMATRIX* projection,
                           optical_effects::CameraDepth* motionDepth) {
    const bool native = UsesAmbient12();
    const bool drawAmbient = AmbientEnabled() && (native || (ambientDepth.available && GetTickCount64() >= ambientRetryAt));
    const bool drawScenic = ScenicBlurAvailable() && scenicBlurMode != scenic_blur::Mode::Off;
    const bool readMotion = motionDepth && ambientDepth.available && !ambientDepth.native12;
    if (!projection || (!drawAmbient && !drawScenic && !readMotion)) return;
    movie_pass::Com<IDirect3DSurface9> target, boundDepth;
    if (FAILED(device->GetRenderTarget(0, target.Put()))) return;
    const auto bound = device->GetDepthStencilSurface(boundDepth.Put());
    static bool reportedTarget = false;
    if (!reportedTarget) {
        reportedTarget = true;
        D3DSURFACE_DESC desc{}, depthDesc{};
        target->GetDesc(&desc);
        if (boundDepth.Get()) boundDepth->GetDesc(&depthDesc);
        if (LogFile log; log.file)
            std::fprintf(log.file, "Ambient depth: camera target=%ux%u attached=%08lx depth=%ux%u fmt=%lu ready=%u\n",
                desc.Width, desc.Height, bound, depthDesc.Width, depthDesc.Height,
                static_cast<unsigned long>(depthDesc.Format), ambientDepth.ready);
    }
    if (FAILED(bound) || !boundDepth.Get()) return;
    ambient_occlusion::Camera camera{};
    if (!ambient_occlusion::ReadCamera(*projection, camera)) return;
    const auto strength = ambientStrength * 0.01f;
    if (UsesAmbient12()) {
        const auto selected12 = ambient_occlusion::ForD3D12(ambientMethod);
        if (GetTickCount64() < ambientRetry12At) return;
        try {
            movie_pass::Com<scene_hud::Interop> interop;
            movie_pass::Com<ID3D12Device> native;
            D3DSURFACE_DESC color{}, depth{};
            D3DVIEWPORT9 view{};
            if (FAILED(device->QueryInterface(scene_hud::InteropId, interop.AsVoid())) ||
                FAILED(interop->GetD3D12Device(__uuidof(ID3D12Device), native.AsVoid())) ||
                FAILED(target->GetDesc(&color)) || FAILED(boundDepth->GetDesc(&depth)) ||
                color.Width != depth.Width || color.Height != depth.Height ||
                FAILED(device->GetViewport(&view))) return;
            auto* queue = ambientQueues.Queue(native.Get());
            if (!queue) return;
            if (!ambientPass12 || ambientPass12->Device() != native.Get())
                ambientPass12 = std::make_unique<ambient_occlusion::Pass12>(native.Get(), queue);
            bool executed = false;
            if (ambientPass12->Draw(interop.Get(), target.Get(), color, boundDepth.Get(), view,
                                    camera, selected12, strength, executed)) {
                static unsigned reported = 0;
                const auto bit = 1u << unsigned(selected12);
                if (!(reported & bit)) {
                    reported |= bit;
                    if (LogFile log; log.file)
                        std::fprintf(log.file, "Ambient occlusion: %s via Direct3D 12, camera depth, view=%u\n",
                                     ambientLabels[unsigned(selected12)], unlimited_split_screen::CameraSlot());
                }
            }
        } catch (const std::exception& error) {
            ambientPass12.reset();
            ambientRetry12At = GetTickCount64() + 2500;
            static bool reported = false;
            if (!reported) {
                reported = true;
                if (LogFile log; log.file) std::fprintf(log.file, "Ambient occlusion: Direct3D 12 %s\n", error.what());
            }
        }
        return;
    }
    const bool depthIsCurrent = ambientDepth.multisampled
        ? boundDepth.Get() == ambientDepth.source.Get() : boundDepth.Get() == ambientDepth.readable.Get();
    if (!ambientDepth.ready || target.Get() != ambientDepth.color.Get() || !depthIsCurrent) {
        PrepareAmbientDepth(device, false);
        if (!ambientDepth.ready || target.Get() != ambientDepth.color.Get() ||
            (boundDepth.Get() != ambientDepth.source.Get() && boundDepth.Get() != ambientDepth.readable.Get())) return;
    }
    if (!ResolveAmbientDepth(device, target.Get())) return;
    if (readMotion) *motionDepth = {ambientDepth.texture.Get(), camera};

    const auto applyScenic = [&] {
        if (!drawScenic) return;
        const auto slot = unlimited_split_screen::CameraSlot();
        if (slot < scenicPasses.size()) {
            const auto drawn = scenicPasses[slot].Draw(device, target.Get(), boundDepth.Get(),
                                                     ambientDepth.texture.Get(), camera, scenicBlurMode);
            static std::array<scenic_blur::Mode, 5> lastMode{};
            static bool reportedFailure = false;
            if (drawn == S_OK && lastMode[slot] != scenicBlurMode) {
                lastMode[slot] = scenicBlurMode;
                if (LogFile log; log.file)
                    std::fprintf(log.file, "Scenic blur: mode=%u, GPU aperture disk with far plane, before optics/HUD, view=%u\n",
                                 unsigned(scenicBlurMode), slot);
            } else if (FAILED(drawn) && !reportedFailure) {
                reportedFailure = true;
                if (LogFile log; log.file) std::fprintf(log.file, "Scenic blur: pass failed (0x%08lx)\n", drawn);
            }
        }
    };
    if (!drawAmbient) {
        applyScenic();
        return;
    }
    HRESULT result = S_FALSE;
    try {
        if (ambient_occlusion::UsesD3D11(ambientMethod)) {
            D3DVIEWPORT9 view{};
            if (FAILED(device->GetViewport(&view)) || !view.Width || !view.Height) { applyScenic(); return; }
            const UINT width = (view.Width + 1) / 2, height = (view.Height + 1) / 2;
            if (!ambientPeer || !ambientPeer->Matches(width, height))
                ambientPeer = std::make_unique<ambient_occlusion::SharedDepthEffects>(device, width, height);
        }
        result = ambientPass.Draw(device, ambientDepth.texture.Get(), camera, ambientMethod, ambientPeer.get(),
                                  strength, lightweightRendering);
    } catch (const std::exception& error) {
        applyScenic();
        ambientPeer.reset();
        ambientRetryAt = GetTickCount64() + 2500;
        static bool reportedPeer = false;
        if (!reportedPeer) {
            reportedPeer = true;
            if (LogFile log; log.file) std::fprintf(log.file, "Ambient occlusion: D3D11 interop %s\n", error.what());
        }
        return;
    }
    applyScenic();
    if (FAILED(result)) {
        ambientRetryAt = GetTickCount64() + 2500;
        static bool reportedResult = false;
        if (!reportedResult) {
            reportedResult = true;
            if (LogFile log; log.file) std::fprintf(log.file, "Ambient occlusion: shader submission failed (0x%08lx)\n", result);
        }
        return;
    }
    static unsigned draws = 0;
    const auto bit = 1u << static_cast<unsigned>(ambientMethod);
    if (result == S_OK && !(draws & bit)) {
        draws |= bit;
        if (LogFile log; log.file)
            std::fprintf(log.file, "Ambient occlusion: %s, camera depth, before optics/HUD, view=%u native9=%u\n",
                ambientLabels[static_cast<unsigned>(ambientMethod)], unlimited_split_screen::CameraSlot(),
                !ambient_occlusion::UsesD3D11(ambientMethod));
    }
}

} // namespace

