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

using vehicle_lighting::tunnelFixtures;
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
bool solarRenderInstalled = false;
float nativeSolarCoverage = 0.f;
ULONGLONG nativeSolarObservedAt = 0;

EmitterProfile SelectEmitterProfile(unsigned nativeType, bool world) {
    switch (nativeType) {
    case 0: return EmitterProfile::Headlamp;
    case 1: case 2: case 3: case 17: return EmitterProfile::Signal;
    case 5: case 6: case 7: case 10: case 11: case 12: return EmitterProfile::Beacon;
    default: return world ? EmitterProfile::Bulb : EmitterProfile::Point;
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

const D3DMATRIX* LensViewProjection(const void* view) {
    // Use the same world-to-clip transform as the game's sun and light sprites.
    if (!view) return nullptr;
    const auto* camera = *static_cast<const std::uint8_t* const*>(view);
    return camera ? reinterpret_cast<const D3DMATRIX*>(camera + 0x80) : nullptr;
}

optical_effects::CameraProjection LensFieldOfView(const D3DMATRIX* matrix) {
    if (!matrix) return {};
    // Column lengths remove the camera's rotation from its view-projection.
    const float right = std::hypot(matrix->_11, matrix->_21, matrix->_31);
    const float up = std::hypot(matrix->_12, matrix->_22, matrix->_32);
    const float forward = std::hypot(matrix->_14, matrix->_24, matrix->_34);
    if (!(right > 0.001f && up > 0.001f && forward > 0.001f)) return {};
    const optical_effects::CameraProjection projection{forward / right, forward / up};
    if (projection.tangentX >= 0.15f && projection.tangentX <= 2.8f &&
        projection.tangentY >= 0.10f && projection.tangentY <= 1.8f) return projection;
    return {};
}

bool ProjectLensPosition(const D3DMATRIX& matrix, const float (&world)[3], LensCandidate& candidate) {
    const float w = world[0] * matrix._14 + world[1] * matrix._24 + world[2] * matrix._34 + matrix._44;
    if (!std::isfinite(w) || w <= 0.f) return false;
    const float x = world[0] * matrix._11 + world[1] * matrix._21 + world[2] * matrix._31 + matrix._41;
    const float y = world[0] * matrix._12 + world[1] * matrix._22 + world[2] * matrix._32 + matrix._42;
    const float z = world[0] * matrix._13 + world[1] * matrix._23 + world[2] * matrix._33 + matrix._43;
    candidate.light.x = 0.5f + 0.5f * x / w;
    candidate.light.y = 0.5f - 0.5f * y / w;
    candidate.depth = z / w;
    std::copy_n(world, 3, candidate.world);
    return std::isfinite(candidate.light.x) && std::isfinite(candidate.light.y) &&
           std::isfinite(candidate.depth) && candidate.depth > 0.f &&
           (candidate.sun || candidate.depth < 1.f);
}

bool ProjectLensSource(const void* view, const float (&world)[3], LensCandidate& candidate) {
    const auto* matrix = LensViewProjection(view);
    if (!matrix || !ProjectLensPosition(*matrix, world, candidate)) return false;
    const auto& light = candidate.light;
    // A luminous footprint can graze the view before its centre enters it.
    // The depth query and camera luminance still have to confirm visibility.
    const float marginY = light.radius * 0.52f;
    const float marginX = marginY * 0.64f;
    return light.x >= -marginX && light.x <= 1.f + marginX && light.y >= -marginY && light.y <= 1.f + marginY;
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
        ULONGLONG sampledAt = 0;
    };
    struct CameraSample {
        D3DMATRIX projection{};
        LONGLONG ticks = 0;
    };

    LensCandidate lamps[slots]{};
    unsigned lampCount = 0;
    optical_effects::LightSource visible[slots]{};
    unsigned visibleCount = 0;
    optical_effects::LightSource solarObservation{};
    ULONGLONG solarObservedAt = 0;
    Batch batches[8];
    CameraSample cameras[5];
    movie_pass::Com<IDirect3DStateBlock9> state;
    movie_pass::Com<IDirect3DSurface9> queryColor;
    D3DSURFACE_DESC queryDescription{};
    unsigned view = 0;
    bool sampledForView = false;

    static float Contribution(const LensCandidate& source) {
        const auto& light=source.light;
        const float edge=std::max({0.f,-light.x,light.x-1.f,-light.y,light.y-1.f});
        const float extent=std::hypot(light.halfAxisX,light.halfAxisY);
        const float footprint=std::max(light.radius,0.5f*extent);
        const float onScreen=std::clamp(1.f-edge/std::max(footprint,0.001f),0.f,1.f);
        return light.strength*footprint*footprint*onScreen;
    }

    void Reset() {
        for (auto& batch : batches) {
            for (auto& entry : batch.observations) entry.query.Reset();
            batch.count = batch.view = 0;
        }
        state.Reset();
        queryColor.Reset();
        for (auto& camera : cameras) camera = {};
        view = visibleCount = lampCount = 0;
        solarObservedAt = 0;
        nativeSolarObservedAt = 0;
        sampledForView = false;
    }

    void AddLamp(const LensCandidate& source) {
        for (unsigned i = 0; i < lampCount; ++i) {
            auto& lamp = lamps[i];
            const bool sameEmitter = source.emitter && lamp.emitter == source.emitter;
            const bool coincident = std::abs(lamp.light.x - source.light.x) < 0.003f &&
                                    std::abs(lamp.light.y - source.light.y) < 0.003f &&
                                    std::abs(lamp.depth - source.depth) < 0.001f;
            if (lamp.light.profile == source.light.profile && (sameEmitter || coincident)) {
                if (source.light.strength > lamp.light.strength) lamp = source;
                return;
            }
        }
        if (lampCount < slots - 1) {
            lamps[lampCount++] = source;
            return;
        }
        auto* weakest = std::min_element(lamps, lamps + lampCount, [](const auto& a, const auto& b) {
            return Contribution(a)<Contribution(b);
        });
        if (Contribution(source)>Contribution(*weakest)) *weakest = source;
    }

    void Update(IDirect3DDevice9* device, IDirect3DSurface9* sceneDepth, const LensCandidate* sun,
                unsigned camera, const D3DMATRIX* projection) {
        visibleCount = 0;
        ++view;
        const unsigned budget = lightweightRendering ? 6u : 12u;
        const unsigned count = std::min(lampCount,budget);
        if (count<lampCount)
            std::partial_sort(lamps,lamps+count,lamps+lampCount,
                              [](const auto& a,const auto& b) { return Contribution(a)>Contribution(b); });
        lampCount = 0;
        const auto now = GetTickCount64();
        const auto cameraIndex = std::min(camera, unsigned(std::size(cameras) - 1));
        auto& history = cameras[cameraIndex];
        LARGE_INTEGER ticks{};
        QueryPerformanceCounter(&ticks);
        const auto previous = history;
        history = projection ? CameraSample{*projection, ticks.QuadPart} : CameraSample{};
        const float elapsed = previous.ticks && frequency.QuadPart > 0 ?
            static_cast<float>(double(ticks.QuadPart - previous.ticks) / frequency.QuadPart) : 0.f;
        if (!sceneDepth || (!sun && !count)) return;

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
        }
        if (sun) AppendVisible(*sun, camera, now, previous, elapsed);
        for (unsigned i = 0; i < count; ++i) AppendVisible(lamps[i], camera, now, previous, elapsed);

        // Large, near fixtures contribute internal reflections. Share their
        // energy so a whole row of lights cannot fill the lens with ghosts.
        float fixtureEnergy = 0.f;
        for (unsigned i = 0; i < visibleCount; ++i) {
            auto& light = visible[i];
            if (light.profile != float(EmitterProfile::Fixture)) continue;
            const float extent = std::hypot(light.halfAxisX, light.halfAxisY);
            const float proximity = std::clamp((extent - 0.012f) / 0.032f, 0.f, 1.f);
            light.fixtureReflection = proximity * proximity * std::clamp(light.strength, 0.f, 1.f);
            fixtureEnergy += light.fixtureReflection;
        }
        if (fixtureEnergy > 1.45f) {
            for (unsigned i = 0; i < visibleCount; ++i)
                visible[i].fixtureReflection *= 1.45f / fixtureEnergy;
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
        available->sampledAt = now;
        if (sun) Queue(device, viewport, depthDesc.MultiSampleType, *available, *sun);
        for (unsigned i = 0; i < count; ++i) Queue(device, viewport, depthDesc.MultiSampleType, *available, lamps[i]);
    }

private:
    void AppendVisible(const LensCandidate& current, unsigned camera, ULONGLONG now,
                       const CameraSample& previous, float elapsed) {
        const Observation* closest = nullptr;
        unsigned latest = 0;
        for (const auto& batch : batches) {
            if (batch.camera != camera || batch.view < latest || now - batch.sampledAt > 150 ||
                view - batch.view > (camera ? 10u : 5u)) continue;
            // Use the latest returned observation for each emitter, even if
            // another query from the same view is still pending on the GPU.
            float best = current.sun ? 0.0064f : current.emitter ? 0.0049f : 0.0003f;
            for (unsigned i = 0; i < batch.count; ++i) {
                const auto& entry = batch.observations[i];
                if (!entry.received || entry.candidate.sun != current.sun ||
                    entry.candidate.light.profile != current.light.profile ||
                    entry.candidate.emitter != current.emitter ||
                    (!current.sun && (std::abs(entry.candidate.depth - current.depth) > 0.012f ||
                                      DistanceSquared(entry.candidate.world, current.world) > 4.f))) continue;
                const float dx = entry.candidate.light.x - current.light.x;
                const float dy = entry.candidate.light.y - current.light.y;
                const float distance = dx * dx + dy * dy;
                if (distance < best) { best = distance; closest = &entry; latest = batch.view; }
            }
        }
        // A longitudinal fixture can still be a strong source with part of
        // its tube behind a conduit or the edge of its own housing.
        const float minimumCoverage = current.sun ? 0.035f : current.fixture ? 0.10f : 0.36f;
        const float fullCoverage = current.fixture ? 0.58f : 1.f;
        if (!closest || (!current.sun && closest->visible <= minimumCoverage) || visibleCount == slots) return;
        auto light = current.light;
        const float visibility = std::clamp((closest->visible - minimumCoverage) /
                                            (fullCoverage - minimumCoverage), 0.f, 1.f);
        light.coverage = visibility;
        light.strength *= current.sun ? std::sqrt(visibility) : visibility;
        if (elapsed >= 0.001f && elapsed < 0.10f) {
            LensCandidate old = current;
            if (ProjectLensPosition(previous.projection, current.world, old)) {
                const float dx = light.x - old.light.x;
                const float dy = light.y - old.light.y;
                const float distance = std::hypot(dx, dy);
                if (distance > 0.00001f && distance < 0.24f) {
                    // A fixed shutter duration keeps the streak consistent as FPS changes.
                    const float exposure = std::min((current.sun ? 0.020f : 0.025f) / elapsed,
                                                    (current.sun ? 0.028f : 0.125f) / distance);
                    light.motionX = dx * exposure;
                    light.motionY = dy * exposure;
                }
            }
        }
        if (current.sun) {
            solarObservation = light;
            solarObservedAt = now;
            if (solarRenderInstalled) return;
        }
        visible[visibleCount++] = light;
    }

    static void Queue(IDirect3DDevice9* device, const D3DVIEWPORT9& viewport, D3DMULTISAMPLE_TYPE multisampling,
                      Batch& batch, const LensCandidate& source) {
        auto& entry = batch.observations[batch.count];
        if (!entry.query.Get() && FAILED(device->CreateQuery(D3DQUERYTYPE_OCCLUSION, entry.query.Put()))) return;
        const float x = viewport.X + viewport.Width * source.light.x - 0.5f;
        const float y = viewport.Y + viewport.Height * source.light.y - 0.5f;
        const float z = source.sun ? std::clamp(source.depth - 0.00013f, 0.99f, 0.9999f) :
                                     std::max(0.f, source.depth - 0.000045f);
        const float radius = std::max(2.f, viewport.Height * (source.sun ? 0.012f : 0.0025f));
        const float axisX = viewport.Width * source.light.halfAxisX;
        const float axisY = viewport.Height * source.light.halfAxisY;
        const float extent = std::hypot(axisX, axisY);
        float dx = radius, dy = 0.f, sx = 0.f, sy = radius;
        float halfLength = radius;
        if (source.fixture && extent > radius) {
            // Sample along the tube so a small occluder over its centre
            // attenuates the light in proportion to the exposed length.
            halfLength = std::clamp(extent * 0.48f, radius, viewport.Height * 0.033f + radius);
            dx = axisX * halfLength / extent;
            dy = axisY * halfLength / extent;
            sx = -axisY * radius / extent;
            sy = axisX * radius / extent;
        }
        struct Vertex { float x, y, z, rhw; DWORD color; };
        const Vertex quad[]{
            {x - dx - sx, y - dy - sy, z, 1.f, 0xffffffff},
            {x + dx - sx, y + dy - sy, z, 1.f, 0xffffffff},
            {x - dx + sx, y - dy + sy, z, 1.f, 0xffffffff},
            {x + dx + sx, y + dy + sy, z, 1.f, 0xffffffff},
        };
        if (FAILED(entry.query->Issue(D3DISSUE_BEGIN))) return;
        const HRESULT drawn = device->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, quad, sizeof(Vertex));
        const HRESULT ended = entry.query->Issue(D3DISSUE_END);
        if (FAILED(drawn) || FAILED(ended)) { entry.query.Reset(); return; }
        entry.candidate = source;
        entry.samplesExpected = 4.f * radius * halfLength * (multisampling >= 2 ? unsigned(multisampling) : 1u);
        entry.visible = 0.f;
        entry.received = false;
        ++batch.count;
    }
};

LensVisibility& lensVisibility = *new LensVisibility;

void AddTunnelFixtures(const std::uint8_t* view) {
    if (!unlimited_solar::tunnelLightsReady) return;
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
    if ((lensFlareEnabled || unlimited_solar::Loaded()) && nativeLensSourcesInstalled && view && polygon &&
        GetCurrentThreadId() == displayDeviceThread &&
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
        // Mode 2 is the native reflected-light draw. Its depth and visible
        // brightness are checked independently of the originating lamp.
        const auto profile = nativeEmitter.reflection ? EmitterProfile::Reflected :
            nativeEmitter.light ? SelectEmitterProfile(nativeEmitter.light[0x2c], nativeEmitter.world) :
                                  EmitterProfile::Point;
        float radius = 0.025f, intensity = 0.75f;
        switch (profile) {
        case EmitterProfile::Headlamp: radius = 0.027f; intensity = 1.06f; break;
        case EmitterProfile::Signal: radius = 0.017f; intensity = 0.62f; break;
        case EmitterProfile::Beacon: radius = 0.020f; intensity = 1.16f; break;
        case EmitterProfile::Fixture: radius = 0.028f; intensity = 0.92f; break;
        case EmitterProfile::Bulb: radius = 0.025f; intensity = 0.96f; break;
        case EmitterProfile::Reflected: radius = 0.017f; intensity = 0.52f; break;
        default: break;
        }
        LensCandidate source{{0.f, 0.f, intensity * alpha, radius,
                              color[0] / 255.f, color[1] / 255.f, color[2] / 255.f, float(profile)}, 0.f, false};
        source.emitter = nativeEmitter.light;
        const float minimumAlpha = nativeEmitter.reflection ? 0.34f : nativeEmitter.light ? 0.12f : 0.22f;
        if (alpha >= minimumAlpha && std::max({color[0], color[1], color[2]}) >= 96 &&
            transform == &GameValue<D3DMATRIX>(0x587ab0)) {
            const auto slot=unlimited_split_screen::CameraSlot();
            if (slot<unlimited_solar::vehicleEmitters.size() && nativeEmitter.light && !nativeEmitter.reflection &&
                (nativeEmitter.world || profile==EmitterProfile::Beacon || profile==EmitterProfile::Headlamp)) {
                unlimited_solar::vehicleEmitters[slot].Add(GameValue<DWORD>(0x582b78),
                    {center[0],center[1],center[2]}, {color[0]/255.f,color[1]/255.f,color[2]/255.f},
                    intensity*alpha,profile==EmitterProfile::Headlamp);
            }
            if(lensFlareEnabled && ProjectLensSource(view, center, source)) {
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
    }
    GameFunction<NativeFlarePolygon>(0x2be750)(view, polygon, texture, transform, flags, pass);
}

bool ProjectSolarEmitter(const std::uint8_t* view, LensCandidate& sun) {
    const auto* atmosphere = GameValue<const std::uint8_t*>(0x5b392c);
    sun = {{0.f, 0.f, 1.74f, 0.043f, 1.f, 0.92f, 0.71f, float(EmitterProfile::Sun)}, 0.f, true};
    if (!atmosphere) return false;
    const auto& location = *reinterpret_cast<const float (*)[3]>(atmosphere + 0x170);
    const auto* projection = LensViewProjection(view);
    if (!projection || !ProjectLensPosition(*projection, location, sun) ||
        sun.light.x < -0.095f || sun.light.x > 1.095f ||
        sun.light.y < -0.095f || sun.light.y > 1.095f) return false;
    const auto* camera = *reinterpret_cast<const std::uint8_t* const*>(view + 0x40);
    if (camera) {
        const auto& eye = *reinterpret_cast<const float (*)[3]>(camera + 0x40);
        if (unlimited_solar::BlocksVisibleSun(unlimited_solar::ReadPoint(eye),unlimited_solar::ReadPoint(location)))
            return false;
        const float distance = std::sqrt(DistanceSquared(location, eye));
        if (std::isfinite(distance) && distance > 1.f)
            sun.light.elevation = std::clamp((location[2] - eye[2]) / distance, -1.f, 1.f);
    }
    return true;
}

void SampleCameraEmitters(IDirect3DSurface9* preferredDepth = nullptr) {
    const auto* view = &GameValue<const std::uint8_t>(0x519650);
    movie_pass::Com<IDirect3DSurface9> depth;
    if (!preferredDepth) trackedDevice->GetDepthStencilSurface(depth.Put());
    auto* sceneDepth = preferredDepth ? preferredDepth : depth.Get();
    LensCandidate sun{};
    const bool sunInView = ProjectSolarEmitter(view, sun);
    AddTunnelFixtures(view);
    lensVisibility.sampledForView = sceneDepth != nullptr;
    lensVisibility.Update(trackedDevice, sceneDepth, sunInView ? &sun : nullptr,
                          unlimited_split_screen::CameraSlot(), LensViewProjection(view));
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

void __fastcall TrackGameSun(void* nativeSun, void*, void* view) {
    const bool gameplay = lensFlareEnabled && trackedDevice && GetCurrentThreadId() == displayDeviceThread &&
                          GameValue<unsigned>(gameFlowStateRva) == 6;
    if (gameplay && !world360SceneDepth && !lensVisibility.sampledForView) SampleCameraEmitters();
    GameFunction<NativeSunPass>(0x2d04e0)(nativeSun, view);
    if (!gameplay) return;

    // This value belongs to the native sprite query. Read it after the stock
    // pass updates it, and consume it later, when the resolved camera is ready.
    const auto* stock = static_cast<const std::uint8_t*>(nativeSun);
    nativeSolarCoverage = 0.f;
    nativeSolarObservedAt = GetTickCount64();
    if (stock && *reinterpret_cast<const unsigned*>(stock + 4) && stock[0x10]) {
        const float visible = *reinterpret_cast<const float*>(stock + 0x18);
        if (std::isfinite(visible)) nativeSolarCoverage = std::clamp(visible, 0.f, 1.f);
    }
}

bool CameraSolarFlare(optical_effects::LightSource& output) {
    LensCandidate sun{};
    const auto* view = &GameValue<const std::uint8_t>(0x519650);
    if (!ProjectSolarEmitter(view, sun)) return false;
    const auto now = GetTickCount64();
    auto& light = sun.light;
    light.coverage = 0.f;
    const auto& observed = lensVisibility.solarObservation;
    if (lensVisibility.solarObservedAt && now - lensVisibility.solarObservedAt < 75 &&
        std::hypot(observed.x - light.x, observed.y - light.y) < 0.044f) {
        light.coverage = observed.coverage;
        light.motionX = observed.motionX;
        light.motionY = observed.motionY;
    }
    if (nativeSolarObservedAt && now - nativeSolarObservedAt < 75)
        light.nativeSunCoverage = nativeSolarCoverage;
    output = light;
    return true;
}

void InstallNativeLensSources(std::uintptr_t renderer) {
    nativeLensSourcesInstalled = RedirectCall(0x105e49, 0x2be750, reinterpret_cast<std::uintptr_t>(&CollectNativeLight));
    if (nativeLensSourcesInstalled) {
        for (const auto site : {0x105f38u, 0x1078bcu, 0x343235u})
            RedirectCall(site, 0x105380, reinterpret_cast<std::uintptr_t>(&DrawTrackedEmitter));
    }
    unlimited_solar::tunnelLightsReady = unlimited_console::openGameFile &&
        unlimited_console::MatchConsoleAsset("TRACKS\\L2RA.BUN", 1413824, 0x75079449);
    if (unlimited_solar::tunnelLightsReady) {
        if (LogFile log; log.file) std::fprintf(log.file, "Lens Flare: %zu Rockport tunnel luminaires\n",
                                                std::size(tunnelFixtures));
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
    }
    solarRenderInstalled = RedirectCall(0x2df585, 0x2d04e0, reinterpret_cast<std::uintptr_t>(&TrackGameSun));
    if (LogFile log; log.file) std::fprintf(log.file, "Lens Flare: native sun tracking=%u\n", solarRenderInstalled);
}

} // namespace
