#pragma once

namespace {

using optical_effects::EmitterProfile;

struct LensCandidate {
    optical_effects::LightSource light;
    float depth;
    bool sun;
    float world[3]{};
    const std::uint8_t* emitter = nullptr;
    bool fixture = false;
};

struct TunnelFixture {
    float center[3];
    float halfAxis[3];
};
#include "renderer-lab/tunnel_fixture_geometry.inc"
bool tunnelFixturesAvailable = false;

float DistanceSquared(const float (&first)[3], const float (&second)[3]) {
    const float x = first[0] - second[0];
    const float y = first[1] - second[1];
    const float z = first[2] - second[2];
    return x * x + y * y + z * z;
}

float LocalFlareFalloff(float distanceSquared) {
    constexpr float fullStrengthDistance = 18.f;
    constexpr float maxDistance = 65.f;
    if (!std::isfinite(distanceSquared) || distanceSquared >= maxDistance * maxDistance) return 0.f;
    const float fade = std::clamp((maxDistance - std::sqrt(distanceSquared)) /
                                 (maxDistance - fullStrengthDistance), 0.f, 1.f);
    return fade * fade * (3.f - 2.f * fade);
}

using NativeFlarePolygon = void (__thiscall*)(void*, const std::uint8_t*, void*, const D3DMATRIX*, unsigned, unsigned);
using NativeLightDraw = int (__cdecl*)(void*, const std::uint8_t*, const D3DMATRIX*, float,
                                      int, int, float, unsigned, float);
using NativeSunPass = void (__thiscall*)(void*, void*);
void (__cdecl* finishWorld360Scene)() = nullptr;
IDirect3DSurface9** world360SceneDepth = nullptr;
bool nativeLensSourcesInstalled = false;
extern "C" {
__attribute__((used)) float* mwWorld360BloomScale = nullptr;
__attribute__((used)) float mwWorld360BloomMultiplier = 1.f;
}

__attribute__((naked)) void LoadWorld360BloomScale() {
    asm(
        "pushl %eax\n"
        "movl _mwWorld360BloomScale, %eax\n"
        "movss (%eax), %xmm0\n"
        "mulss _mwWorld360BloomMultiplier, %xmm0\n"
        "popl %eax\n"
        "ret\n");
}

bool InstallWorld360BloomScale(std::uintptr_t renderer, std::uintptr_t component) {
    constexpr std::uintptr_t first = 0x3ceaf, second = 0x3e22a;
    const std::uintptr_t scale = renderer + 0x53e84;
    std::uint8_t instruction[]{0xf3, 0x0f, 0x10, 0x05, 0, 0, 0, 0};
    std::memcpy(instruction + 4, &scale, sizeof(scale));
    if (!MatchGameBytes(component + first, instruction, sizeof(instruction)) ||
        !MatchGameBytes(component + second, instruction, sizeof(instruction))) return false;
    mwWorld360BloomScale = reinterpret_cast<float*>(scale);
    if (!InstallInlineCall(component + first, instruction, &LoadWorld360BloomScale)) return false;
    if (InstallInlineCall(component + second, instruction, &LoadWorld360BloomScale)) return true;
    WriteGameBytes(component + first, instruction, sizeof(instruction));
    return false;
}

struct NativeEmitterContext {
    const std::uint8_t* light = nullptr;
    bool world = false;
    bool reflection = false;
};
NativeEmitterContext nativeEmitter;

EmitterProfile SelectEmitterProfile(unsigned nativeType, bool world) {
    switch (nativeType) {
    case 0: return EmitterProfile::Headlamp;
    case 1: case 2: case 3: case 17: return EmitterProfile::Signal;
    case 5: case 6: case 7: case 10: case 11: case 12: return EmitterProfile::Beacon;
    default: return world ? EmitterProfile::Fixture : EmitterProfile::Point;
    }
}

int __cdecl DrawTrackedEmitter(void* view, const std::uint8_t* light, const D3DMATRIX* localWorld,
                               float intensity, int reflectPosition, int drawMode, float height,
                               unsigned color, float scale) {
    const auto draw = GameFunction<NativeLightDraw>(0x105380);
    if (!lensFlareEnabled || GetCurrentThreadId() != displayDeviceThread)
        return draw(view, light, localWorld, intensity, reflectPosition, drawMode, height, color, scale);

    // eRenderLightFlare can submit two quads per emitter. Retain the stock light
    // record through the draw so those quads share its identity and type.
    const auto saved = nativeEmitter;
    nativeEmitter = {light, localWorld == &GameValue<D3DMATRIX>(0x587ab0), drawMode == 2};
    const int result = draw(view, light, localWorld, intensity, reflectPosition, drawMode, height, color, scale);
    nativeEmitter = saved;
    return result;
}

// eView points to the camera matrices used by the stock screen projector.
bool ProjectLensSource(const void* view, const float (&world)[3], LensCandidate& candidate) {
    if (!view) return false;
    const auto* camera = *static_cast<const std::uint8_t* const*>(view);
    if (!camera) return false;
    const auto& matrix = *reinterpret_cast<const D3DMATRIX*>(camera + 0x80);
    const float w = world[0] * matrix._14 + world[1] * matrix._24 + world[2] * matrix._34 + matrix._44;
    if (!std::isfinite(w) || w <= 0.f) return false;
    const float x = world[0] * matrix._11 + world[1] * matrix._21 + world[2] * matrix._31 + matrix._41;
    const float y = world[0] * matrix._12 + world[1] * matrix._22 + world[2] * matrix._32 + matrix._42;
    const float z = world[0] * matrix._13 + world[1] * matrix._23 + world[2] * matrix._33 + matrix._43;
    candidate.light.x = 0.5f + 0.5f * x / w;
    candidate.light.y = 0.5f - 0.5f * y / w;
    candidate.depth = z / w;
    std::copy_n(world, 3, candidate.world);
    return candidate.light.x > 0.f && candidate.light.x < 1.f &&
           candidate.light.y > 0.f && candidate.light.y < 1.f &&
           std::isfinite(candidate.depth) && candidate.depth > 0.f &&
           (candidate.sun || candidate.depth < 1.f);
}

struct LensVisibility {
    static constexpr unsigned slots = optical_effects::maxLightSources;

    struct Observation {
        LensCandidate candidate{};
        movie_pass::Com<IDirect3DQuery9> query;
        float samplesExpected = 0.f;
        float visible = 0.f;
        bool received = false;
    };
    struct Batch {
        Observation observations[slots];
        unsigned count = 0;
        unsigned view = 0;
        unsigned camera = 0;
    };

    LensCandidate lamps[slots]{};
    unsigned lampCount = 0;
    optical_effects::LightSource visible[slots]{};
    unsigned visibleCount = 0;
    Batch batches[8];
    movie_pass::Com<IDirect3DStateBlock9> state;
    movie_pass::Com<IDirect3DSurface9> queryColor;
    D3DSURFACE_DESC queryDescription{};
    unsigned view = 0;
    bool sampledForView = false;

    void Reset() {
        for (auto& batch : batches) {
            for (auto& entry : batch.observations) entry.query.Reset();
            batch.count = batch.view = 0;
        }
        state.Reset();
        queryColor.Reset();
        view = visibleCount = lampCount = 0;
        sampledForView = false;
    }

    void AddLamp(const LensCandidate& source) {
        for (unsigned i = 0; i < lampCount; ++i) {
            auto& lamp = lamps[i];
            if ((source.emitter && lamp.emitter == source.emitter) ||
                (lamp.light.profile == source.light.profile &&
                 std::abs(lamp.light.x - source.light.x) < 0.003f &&
                 std::abs(lamp.light.y - source.light.y) < 0.003f &&
                 std::abs(lamp.depth - source.depth) < 0.001f)) {
                if (source.light.strength > lamp.light.strength) lamp = source;
                return;
            }
        }
        if (lampCount < slots - 1) {
            lamps[lampCount++] = source;
            return;
        }
        auto* weakest = std::min_element(lamps, lamps + lampCount, [](const auto& a, const auto& b) {
            return a.light.strength < b.light.strength;
        });
        if (source.light.strength > weakest->light.strength) *weakest = source;
    }

    void Update(IDirect3DDevice9* device, IDirect3DSurface9* sceneDepth, const LensCandidate* sun,
                unsigned camera = 0) {
        visibleCount = 0;
        ++view;
        const unsigned count = lampCount;
        lampCount = 0;
        if (!sceneDepth || (!sun && !count)) return;

        Batch* ready = nullptr;
        Batch* available = nullptr;
        for (auto& batch : batches) {
            bool pending = false;
            for (unsigned i = 0; i < batch.count; ++i) {
                auto& entry = batch.observations[i];
                if (entry.received) continue;
                DWORD samples = 0;
                const HRESULT status = entry.query->GetData(&samples, sizeof(samples), 0);
                if (status == S_FALSE) { pending = true; continue; }
                entry.received = true;
                entry.visible = status == S_OK ? std::min(1.f, samples / entry.samplesExpected) : 0.f;
            }
            if (pending) continue;
            if (!available || batch.view < available->view) available = &batch;
            if (batch.count && batch.camera == camera && view - batch.view <= (camera ? 8u : 3u) &&
                (!ready || batch.view > ready->view))
                ready = &batch;
        }
        if (ready) {
            if (sun) AppendVisible(*sun, *ready);
            for (unsigned i = 0; i < count; ++i) AppendVisible(lamps[i], *ready);
        }
        if (!available) return;

        movie_pass::Com<IDirect3DSurface9> color, depth;
        D3DVIEWPORT9 viewport{};
        D3DSURFACE_DESC colorDesc{}, depthDesc{};
        if (FAILED(device->GetRenderTarget(0, color.Put())) || !color.Get() ||
            FAILED(color->GetDesc(&colorDesc)) || FAILED(sceneDepth->GetDesc(&depthDesc)) ||
            FAILED(device->GetViewport(&viewport)) || !viewport.Width || !viewport.Height ||
            viewport.X + viewport.Width > depthDesc.Width || viewport.Y + viewport.Height > depthDesc.Height) return;
        device->GetDepthStencilSurface(depth.Put());
        if (!state.Get() && FAILED(device->CreateStateBlock(D3DSBT_ALL, state.Put()))) return;
        if (FAILED(state->Capture())) return;
        optical_effects::FrameState restore(device, state.Get(), color.Get(), depth.Get(), viewport);
        if (colorDesc.Width != depthDesc.Width || colorDesc.Height != depthDesc.Height ||
            colorDesc.MultiSampleType != depthDesc.MultiSampleType ||
            colorDesc.MultiSampleQuality != depthDesc.MultiSampleQuality) {
            // Match the world depth even when the final AA backbuffer has a different
            // sample pattern. All colour writes are disabled during these queries.
            if (!queryColor.Get() || queryDescription.Width != depthDesc.Width ||
                queryDescription.Height != depthDesc.Height ||
                queryDescription.MultiSampleType != depthDesc.MultiSampleType ||
                queryDescription.MultiSampleQuality != depthDesc.MultiSampleQuality) {
                if (FAILED(device->CreateRenderTarget(depthDesc.Width, depthDesc.Height, D3DFMT_X8R8G8B8,
                        depthDesc.MultiSampleType, depthDesc.MultiSampleQuality, FALSE, queryColor.Put(), nullptr))) return;
                queryDescription = depthDesc;
            }
            if (FAILED(device->SetDepthStencilSurface(nullptr)) ||
                FAILED(device->SetRenderTarget(0, queryColor.Get())) ||
                FAILED(device->SetViewport(&viewport))) return;
        }
        if (FAILED(device->SetDepthStencilSurface(sceneDepth))) return;
        device->SetVertexShader(nullptr);
        device->SetPixelShader(nullptr);
        device->SetFVF(D3DFVF_XYZRHW | D3DFVF_DIFFUSE);
        device->SetTexture(0, nullptr);
        for (const auto setting : {D3DRS_ALPHATESTENABLE, D3DRS_ALPHABLENDENABLE, D3DRS_STENCILENABLE,
                                   D3DRS_ZWRITEENABLE, D3DRS_SCISSORTESTENABLE, D3DRS_FOGENABLE})
            device->SetRenderState(setting, FALSE);
        for (const auto mask : {D3DRS_COLORWRITEENABLE, D3DRS_COLORWRITEENABLE1,
                                D3DRS_COLORWRITEENABLE2, D3DRS_COLORWRITEENABLE3})
            device->SetRenderState(mask, 0);
        device->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
        device->SetRenderState(D3DRS_FILLMODE, D3DFILL_SOLID);
        device->SetRenderState(D3DRS_ZENABLE, D3DZB_TRUE);
        device->SetRenderState(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
        device->SetRenderState(D3DRS_DEPTHBIAS, 0);
        device->SetRenderState(D3DRS_SLOPESCALEDEPTHBIAS, 0);
        available->count = 0;
        available->view = view;
        available->camera = camera;
        if (sun) Queue(device, viewport, depthDesc.MultiSampleType, *available, *sun);
        for (unsigned i = 0; i < count; ++i) Queue(device, viewport, depthDesc.MultiSampleType, *available, lamps[i]);
    }

private:
    void AppendVisible(const LensCandidate& current, const Batch& batch) {
        const Observation* closest = nullptr;
        // A tracked lamp may move farther on screen between asynchronous queries.
        float best = current.emitter ? 0.0025f : current.sun ? 0.0007f : 0.0003f;
        for (unsigned i = 0; i < batch.count; ++i) {
            const auto& entry = batch.observations[i];
            if (entry.candidate.sun != current.sun ||
                entry.candidate.light.profile != current.light.profile ||
                entry.candidate.emitter != current.emitter ||
                std::abs(entry.candidate.depth - current.depth) > 0.006f ||
                (!current.sun && DistanceSquared(entry.candidate.world, current.world) > 2.25f))
                continue;
            const float dx = entry.candidate.light.x - current.light.x;
            const float dy = entry.candidate.light.y - current.light.y;
            const float distance = dx * dx + dy * dy;
            if (distance < best) { best = distance; closest = &entry; }
        }
        // A longitudinal fixture can still be a strong source with part of
        // its tube behind a conduit or the edge of its own housing.
        const float minimumCoverage = current.fixture ? 0.10f : current.sun ? 0.20f : 0.36f;
        const float fullCoverage = current.fixture ? 0.58f : 1.f;
        if (!closest || closest->visible <= minimumCoverage || visibleCount == slots) return;
        auto light = current.light;
        light.strength *= std::clamp((closest->visible - minimumCoverage) /
                                     (fullCoverage - minimumCoverage), 0.f, 1.f);
        visible[visibleCount++] = light;
    }

    static void Queue(IDirect3DDevice9* device, const D3DVIEWPORT9& viewport, D3DMULTISAMPLE_TYPE multisampling,
                      Batch& batch, const LensCandidate& source) {
        auto& entry = batch.observations[batch.count];
        if (!entry.query.Get() && FAILED(device->CreateQuery(D3DQUERYTYPE_OCCLUSION, entry.query.Put()))) return;
        const float x = viewport.X + viewport.Width * source.light.x - 0.5f;
        const float y = viewport.Y + viewport.Height * source.light.y - 0.5f;
        const float z = source.sun ? 0.9999f : std::max(0.f, source.depth - 0.000045f);
        const float radius = std::max(2.f, viewport.Height * (source.sun ? 0.008f : 0.0025f));
        struct Vertex { float x, y, z, rhw; DWORD color; };
        const Vertex quad[]{
            {x - radius, y - radius, z, 1.f, 0xffffffff},
            {x + radius, y - radius, z, 1.f, 0xffffffff},
            {x - radius, y + radius, z, 1.f, 0xffffffff},
            {x + radius, y + radius, z, 1.f, 0xffffffff},
        };
        if (FAILED(entry.query->Issue(D3DISSUE_BEGIN))) return;
        const HRESULT drawn = device->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, quad, sizeof(Vertex));
        const HRESULT ended = entry.query->Issue(D3DISSUE_END);
        if (FAILED(drawn) || FAILED(ended)) { entry.query.Reset(); return; }
        entry.candidate = source;
        entry.samplesExpected = 4.f * radius * radius * (multisampling >= 2 ? unsigned(multisampling) : 1u);
        entry.visible = 0.f;
        entry.received = false;
        ++batch.count;
    }
};

LensVisibility& lensVisibility = *new LensVisibility;

void AddTunnelFixtures(const std::uint8_t* view) {
    if (!tunnelFixturesAvailable) return;
    const auto* camera = *reinterpret_cast<const std::uint8_t* const*>(view + 0x40);
    if (!camera) return;
    const auto& eye = *reinterpret_cast<const float (*)[3]>(camera + 0x40);
    for (const auto& fixture : tunnelFixtures) {
        const float distanceSquared = DistanceSquared(fixture.center, eye);
        const float attenuation = LocalFlareFalloff(distanceSquared);
        if (attenuation <= 0.f || distanceSquared < 0.25f) continue;

        // Use the luminous mesh itself, displaced slightly towards the eye so
        // the depth query does not test behind a wall-mounted lamp's casing.
        const float nearSurface = 0.58f / std::sqrt(distanceSquared);
        float lightPosition[3]{}, tip[3]{};
        for (unsigned i = 0; i < 3; ++i) {
            lightPosition[i] = fixture.center[i] + (eye[i] - fixture.center[i]) * nearSurface;
            tip[i] = lightPosition[i] + fixture.halfAxis[i];
        }
        LensCandidate source{{0.f, 0.f, 1.18f * attenuation, 0.029f,
                              0.58f, 1.f, 0.74f, float(EmitterProfile::Fixture)}, 0.f, false};
        if (!ProjectLensSource(view, lightPosition, source)) continue;
        LensCandidate endpoint{};
        ProjectLensSource(view, tip, endpoint);
        if (endpoint.depth > 0.f && std::isfinite(endpoint.depth)) {
            const float dx = endpoint.light.x - source.light.x;
            const float dy = endpoint.light.y - source.light.y;
            if (std::isfinite(dx) && std::isfinite(dy) && std::abs(dx) < 0.5f && std::abs(dy) < 0.5f) {
                source.light.halfAxisX = dx;
                source.light.halfAxisY = dy;
            }
        }
        source.light.radius *= 0.70f + attenuation * 0.30f;
        // A static mesh has the same identity in each visibility batch.
        source.emitter = reinterpret_cast<const std::uint8_t*>(&fixture);
        source.fixture = true;
        lensVisibility.AddLamp(source);
    }
}

void __fastcall CollectNativeLight(void* view, void*, const std::uint8_t* polygon,
                                   void* texture, const D3DMATRIX* transform, unsigned flags, unsigned pass) {
    if (lensFlareEnabled && nativeLensSourcesInstalled && view && polygon &&
        GetCurrentThreadId() == displayDeviceThread && !nativeEmitter.reflection &&
        GameValue<unsigned>(gameFlowStateRva) == 6 &&
        *reinterpret_cast<const unsigned*>(static_cast<const std::uint8_t*>(view) + 4) == 1) {
        float center[3]{};
        for (unsigned i = 0; i < 4; ++i) {
            const auto* vertex = reinterpret_cast<const float*>(polygon + i * 16);
            for (unsigned axis = 0; axis < 3; ++axis) center[axis] += vertex[axis] * 0.25f;
        }
        const auto* color = polygon + 0x80;
        const float alpha = color[3] / 255.f;
        // The signed type byte is at +0x2c in the 0x30-byte eLightFlare record.
        const auto profile = nativeEmitter.light ? SelectEmitterProfile(nativeEmitter.light[0x2c], nativeEmitter.world)
                                                  : EmitterProfile::Point;
        float radius = 0.025f, intensity = 0.75f;
        switch (profile) {
        case EmitterProfile::Headlamp: radius = 0.027f; intensity = 1.06f; break;
        case EmitterProfile::Signal: radius = 0.017f; intensity = 0.62f; break;
        case EmitterProfile::Beacon: radius = 0.020f; intensity = 1.16f; break;
        case EmitterProfile::Fixture: radius = 0.028f; intensity = 0.92f; break;
        default: break;
        }
        LensCandidate source{{0.f, 0.f, intensity * alpha, radius,
                              color[0] / 255.f, color[1] / 255.f, color[2] / 255.f, float(profile)}, 0.f, false};
        source.emitter = nativeEmitter.light;
        const float minimumAlpha = nativeEmitter.light ? 0.12f : 0.22f;
        if (alpha >= minimumAlpha && std::max({color[0], color[1], color[2]}) >= 96 &&
            transform == &GameValue<D3DMATRIX>(0x587ab0) && ProjectLensSource(view, center, source)) {
            // The stock world renderer reads eCamera position from this eView slot.
            const auto* camera = *reinterpret_cast<const std::uint8_t* const*>(
                static_cast<const std::uint8_t*>(view) + 0x40);
            const auto* eye = camera ? reinterpret_cast<const float (*)[3]>(camera + 0x40) : nullptr;
            const float attenuation = eye ? LocalFlareFalloff(DistanceSquared(center, *eye)) : 0.f;
            if (attenuation > 0.f) {
                source.light.strength *= attenuation;
                source.light.radius *= 0.6f + attenuation * 0.4f;
                lensVisibility.AddLamp(source);
            }
        }
    }
    GameFunction<NativeFlarePolygon>(0x2be750)(view, polygon, texture, transform, flags, pass);
}

void SampleCameraEmitters(IDirect3DSurface9* preferredDepth = nullptr) {
    const auto* view = &GameValue<const std::uint8_t>(0x519650);
    const auto* atmosphere = GameValue<const std::uint8_t*>(0x5b392c);
    movie_pass::Com<IDirect3DSurface9> depth;
    if (!preferredDepth) trackedDevice->GetDepthStencilSurface(depth.Put());
    auto* sceneDepth = preferredDepth ? preferredDepth : depth.Get();
    LensCandidate sun{{0.f, 0.f, 1.30f, 0.040f, 1.f, 0.92f, 0.71f, float(EmitterProfile::Sun)}, 0.f, true};
    const auto* location = atmosphere ? reinterpret_cast<const float (*)[3]>(atmosphere + 0x170) : nullptr;
    const float sunlight = atmosphere ? *reinterpret_cast<const float*>(atmosphere + 0x160) : 0.f;
    const bool sunInView = sunlight > 0.f && std::isfinite(sunlight) && location &&
                           ProjectLensSource(view, *location, sun);
    if (sunInView) {
        const float sunExposure = std::clamp((sunlight - 0.02f) / 0.33f, 0.f, 1.f);
        sun.light.strength *= sunExposure * (2.f - sunExposure);
    }
    AddTunnelFixtures(view);
    lensVisibility.sampledForView = sceneDepth != nullptr;
    lensVisibility.Update(trackedDevice, sceneDepth, sunInView ? &sun : nullptr,
                          unlimited_split_screen::CameraSlot());
}

void __cdecl SampleWorld360BeforeResolve() {
    const bool gameplayView = trackedDevice && GetCurrentThreadId() == displayDeviceThread &&
                              GameValue<unsigned>(gameFlowStateRva) == 6;
    if (gameplayView && lensFlareEnabled) SampleCameraEmitters(*world360SceneDepth);
    // The native glare and the new Bloom otherwise accumulate on the same
    // bright regions. Keep the native treatment and tame its bloom term.
    const float savedMultiplier = mwWorld360BloomMultiplier;
    if (gameplayView && bloomEnabled) mwWorld360BloomMultiplier = 0.76f;
    finishWorld360Scene();
    mwWorld360BloomMultiplier = savedMultiplier;
}

void __fastcall SamplePCBeforeSun(void* sun, void*, void* view) {
    if (lensFlareEnabled && trackedDevice && GetCurrentThreadId() == displayDeviceThread &&
        GameValue<unsigned>(gameFlowStateRva) == 6)
        SampleCameraEmitters();
    GameFunction<NativeSunPass>(0x2d04e0)(sun, view);
}

void InstallNativeLensSources(std::uintptr_t renderer) {
    nativeLensSourcesInstalled = RedirectCall(0x105e49, 0x2be750, reinterpret_cast<std::uintptr_t>(&CollectNativeLight));
    if (nativeLensSourcesInstalled) {
        for (const auto site : {0x105f38u, 0x1078bcu, 0x343235u})
            RedirectCall(site, 0x105380, reinterpret_cast<std::uintptr_t>(&DrawTrackedEmitter));
        tunnelFixturesAvailable = unlimited_console::openGameFile &&
            unlimited_console::MatchConsoleAsset("TRACKS\\L2RA.BUN", 1413824, 0x75079449);
        if (tunnelFixturesAvailable) {
            if (LogFile log; log.file) std::fprintf(log.file, "Lens Flare: %zu Rockport tunnel luminaires\n",
                                                   std::size(tunnelFixtures));
        }
    }
    if (renderer) {
        const auto component = renderer - reinterpret_cast<std::uintptr_t>(engine);
        finishWorld360Scene = GameFunction<void (__cdecl*)()>(component + 0x30210);
        world360SceneDepth = reinterpret_cast<IDirect3DSurface9**>(renderer + 0x610cc);
        if (RedirectCall(component + 0x301d9, component + 0x30210,
                         reinterpret_cast<std::uintptr_t>(&SampleWorld360BeforeResolve)) &&
            InstallWorld360BloomScale(renderer, component)) {
            if (LogFile log; log.file) std::fprintf(log.file, "Bloom: World360 glare control enabled\n");
        }
    } else {
        RedirectCall(0x2df585, 0x2d04e0, reinterpret_cast<std::uintptr_t>(&SamplePCBeforeSun));
    }
}

} // namespace
