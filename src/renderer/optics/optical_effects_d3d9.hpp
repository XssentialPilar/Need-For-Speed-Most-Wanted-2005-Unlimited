#pragma once
#include "../ambient/ambient_occlusion_camera.hpp"
#include <cstring>
#include "../movies/movie_d3d.hpp"
#include "camera_treatment.hpp"
#include "optical_lens_model.hpp"
#include "optical_effects_shaders.inc"
#include "camera_treatment_shaders.inc"

namespace optical_effects {

constexpr DWORD rgbWriteMask = D3DCOLORWRITEENABLE_RED | D3DCOLORWRITEENABLE_GREEN | D3DCOLORWRITEENABLE_BLUE;
constexpr UINT reflectionStripWidth = maxLightSources * reflectionPaths * 2;

struct Target {
    movie_pass::Com<IDirect3DTexture9> image;
    movie_pass::Com<IDirect3DSurface9> surface;

    bool Prepare(IDirect3DDevice9* device, UINT width, UINT height, D3DFORMAT format) {
        if (surface.Get()) return true;
        return SUCCEEDED(device->CreateTexture(width, height, 1, D3DUSAGE_RENDERTARGET, format,
                       D3DPOOL_DEFAULT, image.Put(), nullptr)) &&
               SUCCEEDED(image->GetSurfaceLevel(0, surface.Put()));
    }

    void Reset() {
        surface.Reset();
        image.Reset();
    }
};

inline HRESULT CaptureRegion(IDirect3DDevice9* device, IDirect3DSurface9* source,
                             const D3DVIEWPORT9& view, const D3DSURFACE_DESC& desc,
                             const Target& image, Target& resolve) {
    const RECT bounds{LONG(view.X), LONG(view.Y), LONG(view.X + view.Width), LONG(view.Y + view.Height)};
    if (desc.MultiSampleType == D3DMULTISAMPLE_NONE)
        return device->StretchRect(source, &bounds, image.surface.Get(), nullptr, D3DTEXF_NONE);
    if (view.Width == desc.Width && view.Height == desc.Height)
        return device->StretchRect(source, nullptr, image.surface.Get(), nullptr, D3DTEXF_NONE);
    // Resolve the full multisampled surface before cropping the camera viewport.
    if (!resolve.Prepare(device, desc.Width, desc.Height, desc.Format)) return D3DERR_NOTAVAILABLE;
    const auto result = device->StretchRect(source, nullptr, resolve.surface.Get(), nullptr, D3DTEXF_NONE);
    return FAILED(result) ? result : device->StretchRect(resolve.surface.Get(), &bounds, image.surface.Get(), nullptr, D3DTEXF_NONE);
}

struct FullscreenVertex { float x, y, z, w, u, v; };

inline std::array<FullscreenVertex, 4> FullscreenVertices(const D3DVIEWPORT9& view) {
    const float x = float(view.X) - 0.5f, y = float(view.Y) - 0.5f;
    const float right = x + view.Width, bottom = y + view.Height;
    return {{{x,y,0,1,0,0}, {right,y,0,1,1,0}, {x,bottom,0,1,0,1}, {right,bottom,0,1,1,1}}};
}

inline void PrepareFullscreen(IDirect3DDevice9* device, D3DTEXTUREFILTERTYPE filter, DWORD samplerCount, DWORD writeMask) {
    device->SetVertexShader(nullptr);
    device->SetFVF(D3DFVF_XYZRHW | D3DFVF_TEX1);
    for (const auto state : {D3DRS_ZENABLE, D3DRS_ZWRITEENABLE, D3DRS_STENCILENABLE, D3DRS_ALPHATESTENABLE,
                              D3DRS_ALPHABLENDENABLE, D3DRS_SEPARATEALPHABLENDENABLE, D3DRS_SCISSORTESTENABLE,
                              D3DRS_FOGENABLE, D3DRS_LIGHTING, D3DRS_SRGBWRITEENABLE})
        device->SetRenderState(state, FALSE);
    device->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
    device->SetRenderState(D3DRS_FILLMODE, D3DFILL_SOLID);
    device->SetRenderState(D3DRS_COLORWRITEENABLE, writeMask);
    for (DWORD sampler = 0; sampler < samplerCount; ++sampler) {
        device->SetSamplerState(sampler, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
        device->SetSamplerState(sampler, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
        device->SetSamplerState(sampler, D3DSAMP_MINFILTER, filter);
        device->SetSamplerState(sampler, D3DSAMP_MAGFILTER, filter);
        device->SetSamplerState(sampler, D3DSAMP_MIPFILTER, D3DTEXF_NONE);
        device->SetSamplerState(sampler, D3DSAMP_SRGBTEXTURE, FALSE);
    }
    device->SetTextureStageState(0, D3DTSS_TEXCOORDINDEX, 0);
    device->SetTextureStageState(0, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE);
}

class FrameState {
public:
    FrameState(IDirect3DDevice9* device, IDirect3DStateBlock9* state,
               IDirect3DSurface9* color, IDirect3DSurface9* depth, const D3DVIEWPORT9& viewport)
        : device(device), state(state), color(color), depth(depth), viewport(viewport) {}
    ~FrameState() {
        device->SetTexture(0, nullptr);
        device->SetTexture(1, nullptr);
        device->SetTexture(2, nullptr);
        device->SetTexture(3, nullptr);
        device->SetTexture(4, nullptr);
        device->SetTexture(5, nullptr);
        device->SetTexture(6, nullptr);
        device->SetDepthStencilSurface(nullptr);
        device->SetRenderTarget(0, color);
        device->SetDepthStencilSurface(depth);
        state->Apply();
        device->SetViewport(&viewport);
    }

private:
    IDirect3DDevice9* device;
    IDirect3DStateBlock9* state;
    IDirect3DSurface9* color;
    IDirect3DSurface9* depth;
    D3DVIEWPORT9 viewport;
};

struct CameraDepth {
    IDirect3DTexture9* texture{};
    ambient_occlusion::Camera projection{};
};

class Pass {
public:
    void Reset() {
        for (auto* target : {&scene, &resolve, &highlights, &blur, &bloom, &coarseBloom, &wideBlur,
                            &wide, &tailSeed, &tailBlur, &tail, &emitters, &flare, &rowLoss, &rowMask}) target->Reset();
        for (auto* shader : {&highlightProgram, &gaussianProgram, &wideProgram, &flareProgram,
                            &emitterProgram, &compositeProgram, &treatmentProgram, &treatmentOpticsProgram, &measureRows, &locateRows}) shader->Reset();
        reflectionData.Reset();
        reflectionLockFlags = 0;
        state.Reset();
        device = nullptr;
        retryAfter = 0;
    }

    HRESULT Draw(IDirect3DDevice9* host, bool bloomEnabled, const LightSource* sources, unsigned sourceCount,
                 CameraProjection camera = {}, const camera_treatment::Settings& treatment = {},
                 const CameraDepth& sceneDepth = {}) {
        if (!host || (!bloomEnabled && !sourceCount && !treatment.Active())) return S_FALSE;
        const auto now = GetTickCount64();
        if (now < retryAfter) return S_FALSE;
        const auto result = DrawFrame(host, bloomEnabled, sources, std::min(sourceCount, maxLightSources),
                                      camera, treatment, sceneDepth);
        if (FAILED(result)) {
            Reset();
            retryAfter = now + 1500;
        }
        return result;
    }

    bool CanRun(IDirect3DDevice9* host) const { return host && GetTickCount64() >= retryAfter; }

private:
    HRESULT DrawFrame(IDirect3DDevice9* host, bool bloomEnabled, const LightSource* sources, unsigned sourceCount,
                      CameraProjection camera, const camera_treatment::Settings& treatment, const CameraDepth& sceneDepth) {
        const bool flareEnabled = sourceCount != 0;
        const bool optics = bloomEnabled || flareEnabled;
        const bool treated = treatment.Active();
        movie_pass::Com<IDirect3DSurface9> back, depth, secondary;
        D3DSURFACE_DESC desc{};
        D3DVIEWPORT9 view{};
        if (FAILED(host->GetRenderTarget(0, back.Put())) || !back.Get() || FAILED(back->GetDesc(&desc)) ||
            FAILED(host->GetViewport(&view))) return D3DERR_INVALIDCALL;
        if (!view.Width || !view.Height || view.X + view.Width > desc.Width || view.Y + view.Height > desc.Height)
            return S_FALSE;
        // A single colour target contains the completed camera image here.
        if (SUCCEEDED(host->GetRenderTarget(1, secondary.Put())) && secondary.Get()) return S_FALSE;
        host->GetDepthStencilSurface(depth.Put());
        if (device != host || fullWidth != desc.Width || fullHeight != desc.Height ||
            viewWidth != view.Width || viewHeight != view.Height || format != desc.Format) {
            const bool newDevice = device != host;
            Reset();
            device = host;
            if (newDevice) {
                bloomFormat = D3DFMT_A8R8G8B8;
                movie_pass::Com<IDirect3D9> d3d;
                D3DDEVICE_CREATION_PARAMETERS creation{};
                D3DDISPLAYMODE mode{};
                if (SUCCEEDED(device->GetDirect3D(d3d.Put())) &&
                    SUCCEEDED(device->GetCreationParameters(&creation)) &&
                    SUCCEEDED(d3d->GetAdapterDisplayMode(creation.AdapterOrdinal, &mode))) {
                    if (SUCCEEDED(d3d->CheckDeviceFormat(creation.AdapterOrdinal, creation.DeviceType, mode.Format,
                            D3DUSAGE_RENDERTARGET | D3DUSAGE_QUERY_FILTER, D3DRTYPE_TEXTURE, D3DFMT_A16B16G16R16F)))
                        bloomFormat = D3DFMT_A16B16G16R16F;
                }
            }
            fullWidth = desc.Width;
            fullHeight = desc.Height;
            viewWidth = view.Width;
            viewHeight = view.Height;
            width = (view.Width + 3) / 4;
            height = (view.Height + 3) / 4;
            format = desc.Format;
        }
        if (!Prepare(bloomEnabled, flareEnabled, treated)) return D3DERR_NOTAVAILABLE;
        if (!bloomEnabled) {
            for (auto* target : {&highlights, &blur, &bloom, &coarseBloom, &wideBlur, &wide,
                                &tailSeed, &tailBlur, &tail}) target->Reset();
        }
        HRESULT hr;
        if (FAILED(hr = CaptureRegion(device, back.Get(), view, desc, scene, resolve))) return hr;
        if (FAILED(hr = state->Capture())) return hr;
        FrameState restore(device, state.Get(), back.Get(), depth.Get(), view);
        if (FAILED(hr = device->SetDepthStencilSurface(nullptr))) return hr;

        PrepareFullscreen(device, D3DTEXF_LINEAR, treated ? 7 : 5, rgbWriteMask);
        if (treated) {
            D3DSURFACE_DESC depthDesc{};
            const bool readable = sceneDepth.texture && SUCCEEDED(sceneDepth.texture->GetLevelDesc(0, &depthDesc)) &&
                                  depthDesc.Width == desc.Width && depthDesc.Height == desc.Height &&
                                  view.MinZ == 0.f && view.MaxZ == 1.f;
            if (FAILED(hr = device->SetTexture(5, readable ? sceneDepth.texture : nullptr))) return hr;
            device->SetSamplerState(5, D3DSAMP_MINFILTER, D3DTEXF_POINT);
            device->SetSamplerState(5, D3DSAMP_MAGFILTER, D3DTEXF_POINT);
            const float constants[]{
                treatment.panX, treatment.panY, treatment.radial, treatment.blur,
                treatment.maximumTrail, treatment.contrast, treatment.chroma,
                static_cast<float>(view.Width) / view.Height,
                treatment.dispersion, treatment.nitrous, treatment.motionScale, treatment.world360Desaturation,
                treatment.elevationX, treatment.elevationY, treatment.elevationZ,
                treatment.colorProfile == camera_treatment::ColorProfile::MrReal ? 1.f : 0.f,
                float(view.X) / desc.Width, float(view.Y) / desc.Height,
                float(view.Width) / desc.Width, float(view.Height) / desc.Height,
                sceneDepth.projection.depthScale, readable ? sceneDepth.projection.depthOffset : 0.f,
                float(view.Width), float(view.Height)};
            if (FAILED(hr = device->SetPixelShaderConstantF(193, constants, 6))) return hr;
            if (treatment.world360Desaturation > 0.f) {
                // Two narrow GPU strips, reused until the viewport or device changes.
                if ((!measureRows.Get() && FAILED(device->CreatePixelShader(MeasureRowsCode, measureRows.Put()))) ||
                    (!locateRows.Get() && FAILED(device->CreatePixelShader(LocateRowsCode, locateRows.Put()))) ||
                    !rowLoss.Prepare(device, 1, view.Height, D3DFMT_A8R8G8B8) ||
                    !rowMask.Prepare(device, 1, view.Height, D3DFMT_A8R8G8B8)) return D3DERR_NOTAVAILABLE;
                const D3DVIEWPORT9 strip{0, 0, 1, view.Height, 0.f, 1.f};
                const float unused[4]{};
                if (FAILED(hr = device->SetTexture(6, nullptr)) ||
                    FAILED(hr = DrawQuad(rowLoss.surface.Get(), strip, measureRows.Get(), nullptr, nullptr,
                                         unused, nullptr, nullptr, scene.image.Get())) ||
                    FAILED(hr = DrawQuad(rowMask.surface.Get(), strip, locateRows.Get(), rowLoss.image.Get(),
                                         nullptr, unused)) ||
                    FAILED(hr = device->SetRenderTarget(0, back.Get())) ||
                    FAILED(hr = device->SetTexture(6, rowMask.image.Get()))) return hr;
            }
            if (!optics) {
                const float unused[4]{};
                return DrawQuad(back.Get(), view, treatmentProgram.Get(), nullptr, nullptr, unused,
                                nullptr, nullptr, scene.image.Get());
            }
        }
        const D3DVIEWPORT9 small{0, 0, width, height, 0.f, 1.f};
        const D3DVIEWPORT9 coarse{0, 0, (width + 1) / 2, (height + 1) / 2, 0.f, 1.f};
        const D3DVIEWPORT9 broad{0, 0, (coarse.Width + 1) / 2, (coarse.Height + 1) / 2, 0.f, 1.f};
        const float aspect = static_cast<float>(view.Width) / view.Height;
        if (bloomEnabled) {
            const float prefilter[]{1.f / view.Width, 1.f / view.Height, 0.048f / aspect, 0.048f};
            const float toCoarse[]{1.f / width, 1.f / height, 0.f, 0.f};
            const float toBroad[]{1.f / coarse.Width, 1.f / coarse.Height, 0.f, 0.f};
            if (FAILED(hr = DrawQuad(highlights.surface.Get(), small, highlightProgram.Get(),
                                     scene.image.Get(), nullptr, prefilter)) ||
                FAILED(hr = BlurBloom(highlights, blur, bloom, small, aspect, 0.0052f)) ||
                FAILED(hr = DrawQuad(coarseBloom.surface.Get(), coarse, wideProgram.Get(),
                                     bloom.image.Get(), nullptr, toCoarse)) ||
                FAILED(hr = BlurBloom(coarseBloom, wideBlur, wide, coarse, aspect, 0.0125f)) ||
                FAILED(hr = DrawQuad(tailSeed.surface.Get(), broad, wideProgram.Get(),
                                     wide.image.Get(), nullptr, toBroad)) ||
                FAILED(hr = BlurBloom(tailSeed, tailBlur, tail, broad, aspect, 0.027f))) return hr;
        }
        if (flareEnabled) {
            static_assert(sizeof(LightSource) == sizeof(float) * 16);
            const bool reflectionsReady = UploadReflections(sources, sourceCount, aspect, camera);
            const float settings[]{static_cast<float>(sourceCount), static_cast<float>(maxLightSources), aspect,
                                   reflectionsReady ? 1.f / reflectionStripWidth : 0.f};
            const D3DVIEWPORT9 sourceStrip{0, 0, sourceCount, 1, 0.f, 1.f};
            if (FAILED(hr = device->SetPixelShaderConstantF(1, &sources[0].x, sourceCount * 4))) return hr;
            if (FAILED(hr = device->SetRenderState(D3DRS_COLORWRITEENABLE, rgbWriteMask | D3DCOLORWRITEENABLE_ALPHA)))
                return hr;
            hr = DrawQuad(emitters.surface.Get(), sourceStrip, emitterProgram.Get(), scene.image.Get(), nullptr, settings);
            if (FAILED(hr)) return hr;
            if (FAILED(hr = device->SetRenderState(D3DRS_COLORWRITEENABLE, rgbWriteMask))) return hr;
            device->SetSamplerState(2, D3DSAMP_MINFILTER, D3DTEXF_POINT);
            device->SetSamplerState(2, D3DSAMP_MAGFILTER, D3DTEXF_POINT);
            if (FAILED(hr = DrawQuad(flare.surface.Get(), small, flareProgram.Get(),
                                    nullptr, emitters.image.Get(), settings,
                                    reflectionsReady ? reflectionData.Get() : nullptr))) return hr;
            device->SetSamplerState(2, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
            device->SetSamplerState(2, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
        }

        if (!treated) {
            device->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
            device->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_INVDESTCOLOR);
            device->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_ONE);
            device->SetRenderState(D3DRS_BLENDOP, D3DBLENDOP_ADD);
        }
        const float bloomWeight = treatment.contrast > 0.f ? 1.95f : 2.75f;
        const float weights[]{bloomEnabled ? bloomWeight : 0.f, flareEnabled ? 1.22f : 0.f, 0.f, 0.f};
        return DrawQuad(back.Get(), view, treated ? treatmentOpticsProgram.Get() : compositeProgram.Get(),
                        bloomEnabled ? bloom.image.Get() : flare.image.Get(),
                        flareEnabled ? flare.image.Get() : bloom.image.Get(), weights,
                        bloomEnabled ? wide.image.Get() : flare.image.Get(),
                        bloomEnabled ? tail.image.Get() : flare.image.Get(), scene.image.Get());
    }

    bool UploadReflections(const LightSource* sources, unsigned count, float aspect, CameraProjection camera) {
        if (!reflectionData.Get()) {
            if (SUCCEEDED(device->CreateTexture(reflectionStripWidth, 1, 1, D3DUSAGE_DYNAMIC,
                                                D3DFMT_A32B32G32R32F, D3DPOOL_DEFAULT, reflectionData.Put(), nullptr))) {
                reflectionLockFlags = D3DLOCK_DISCARD;
            } else if (FAILED(device->CreateTexture(reflectionStripWidth, 1, 1, 0, D3DFMT_A32B32G32R32F,
                                                    D3DPOOL_MANAGED, reflectionData.Put(), nullptr))) {
                return false;
            }
        }
        static_assert(sizeof(LensReflection) == sizeof(float) * 8);
        LensReflection reflections[maxLightSources][reflectionPaths]{};
        for (unsigned i = 0; i < count; ++i) PrepareLensReflections(sources[i], aspect, camera, reflections[i]);
        D3DLOCKED_RECT mapped{};
        if (FAILED(reflectionData.Get()->LockRect(0, &mapped, nullptr, reflectionLockFlags))) return false;
        std::memcpy(mapped.pBits, reflections, sizeof(reflections));
        return SUCCEEDED(reflectionData.Get()->UnlockRect(0));
    }

    bool Prepare(bool bloomEnabled, bool flareEnabled, bool treated) {
        if (!state.Get() && FAILED(device->CreateStateBlock(D3DSBT_ALL, state.Put()))) return false;
        if (bloomEnabled || flareEnabled) {
            if (treated) {
                if (!treatmentOpticsProgram.Get() &&
                    FAILED(device->CreatePixelShader(TreatmentOpticsMainCode, treatmentOpticsProgram.Put()))) return false;
            } else if (!compositeProgram.Get() &&
                       FAILED(device->CreatePixelShader(OpticalCompositeCode, compositeProgram.Put()))) return false;
        } else if (treated && !treatmentProgram.Get() &&
                   FAILED(device->CreatePixelShader(TreatmentMainCode, treatmentProgram.Put()))) return false;
        const UINT coarseWidth = (width + 1) / 2, coarseHeight = (height + 1) / 2;
        const UINT broadWidth = (coarseWidth + 1) / 2, broadHeight = (coarseHeight + 1) / 2;
        if (!scene.Prepare(device, viewWidth, viewHeight, format)) return false;
        if (bloomEnabled &&
            ((!highlightProgram.Get() && FAILED(device->CreatePixelShader(OpticalHighlightCode, highlightProgram.Put()))) ||
             (!gaussianProgram.Get() && FAILED(device->CreatePixelShader(OpticalGaussianCode, gaussianProgram.Put()))) ||
             !highlights.Prepare(device, width, height, bloomFormat) ||
             !blur.Prepare(device, width, height, bloomFormat) ||
             (!wideProgram.Get() && FAILED(device->CreatePixelShader(OpticalWideBloomCode, wideProgram.Put()))) ||
             !bloom.Prepare(device, width, height, bloomFormat) ||
             !coarseBloom.Prepare(device, coarseWidth, coarseHeight, bloomFormat) ||
             !wideBlur.Prepare(device, coarseWidth, coarseHeight, bloomFormat) ||
             !wide.Prepare(device, coarseWidth, coarseHeight, bloomFormat) ||
             !tailSeed.Prepare(device, broadWidth, broadHeight, bloomFormat) ||
             !tailBlur.Prepare(device, broadWidth, broadHeight, bloomFormat) ||
             !tail.Prepare(device, broadWidth, broadHeight, bloomFormat))) return false;
        return !flareEnabled ||
               ((flareProgram.Get() || SUCCEEDED(device->CreatePixelShader(OpticalFlareCode, flareProgram.Put()))) &&
                (emitterProgram.Get() || SUCCEEDED(device->CreatePixelShader(OpticalEmitterCode, emitterProgram.Put()))) &&
                emitters.Prepare(device, maxLightSources, 1, D3DFMT_A8R8G8B8) &&
                flare.Prepare(device, width, height, D3DFMT_A8R8G8B8));
    }

    HRESULT BlurBloom(const Target& input, const Target& scratch, const Target& output,
                      const D3DVIEWPORT9& viewport, float aspect, float radius) {
        const float horizontal[]{std::max(1.15f / viewport.Width, radius / aspect), 0.f, 0.f, 0.f};
        const float vertical[]{0.f, std::max(1.15f / viewport.Height, radius), 0.f, 0.f};
        const auto hr = DrawQuad(scratch.surface.Get(), viewport, gaussianProgram.Get(),
                                 input.image.Get(), nullptr, horizontal);
        if (FAILED(hr)) return hr;
        return DrawQuad(output.surface.Get(), viewport, gaussianProgram.Get(),
                        scratch.image.Get(), nullptr, vertical);
    }

    HRESULT DrawQuad(IDirect3DSurface9* target, const D3DVIEWPORT9& viewport, IDirect3DPixelShader9* program,
                     IDirect3DTexture9* first, IDirect3DTexture9* second, const float (&constants)[4],
                     IDirect3DTexture9* third = nullptr, IDirect3DTexture9* fourth = nullptr,
                     IDirect3DTexture9* camera = nullptr) {
        const auto quad = FullscreenVertices(viewport);
        device->SetTexture(0, nullptr);
        device->SetTexture(1, nullptr);
        device->SetTexture(2, nullptr);
        device->SetTexture(3, nullptr);
        device->SetTexture(4, nullptr);
        HRESULT hr;
        if (FAILED(hr = device->SetRenderTarget(0, target)) || FAILED(hr = device->SetViewport(&viewport)) ||
            FAILED(hr = device->SetPixelShader(program)) || FAILED(hr = device->SetTexture(0, first)) ||
            FAILED(hr = device->SetTexture(1, second)) || FAILED(hr = device->SetTexture(2, third)) ||
            FAILED(hr = device->SetTexture(3, fourth)) ||
            FAILED(hr = device->SetTexture(4, camera)) ||
            FAILED(hr = device->SetPixelShaderConstantF(0, constants, 1)))
            return hr;
        return device->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, quad.data(), sizeof(quad[0]));
    }

    IDirect3DDevice9* device = nullptr;
    UINT width = 0, height = 0;
    UINT viewWidth = 0, viewHeight = 0, fullWidth = 0, fullHeight = 0;
    D3DFORMAT format = D3DFMT_UNKNOWN, bloomFormat = D3DFMT_A8R8G8B8;
    ULONGLONG retryAfter = 0;
    Target rowLoss, rowMask;
    Target scene, resolve, highlights, blur, bloom, coarseBloom, wideBlur, wide, tailSeed, tailBlur, tail, emitters, flare;
    movie_pass::Com<IDirect3DTexture9> reflectionData;
    DWORD reflectionLockFlags = 0;
    movie_pass::Com<IDirect3DStateBlock9> state;
    movie_pass::Com<IDirect3DPixelShader9> measureRows, locateRows,
                                          highlightProgram, gaussianProgram, wideProgram, emitterProgram, flareProgram,
                                          compositeProgram, treatmentProgram, treatmentOpticsProgram;
};
} // namespace optical_effects

