#pragma once
#include "movie_d3d.hpp"
#include "optical_effects_shaders.inc"

namespace optical_effects {

constexpr unsigned maxLightSources = 12;

enum class EmitterProfile { Point, Sun, Headlamp, Signal, Beacon, Fixture };

struct LightSource {
    float x, y, strength, radius;
    float red, green, blue, profile;
    float halfAxisX = 0.f, halfAxisY = 0.f, reserved[2]{};
};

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

class Pass {
public:
    void Reset() {
        for (auto* target : {&scene, &resolve, &highlights, &blur, &bloom, &coarseBloom, &wideBlur,
                            &wide, &tailSeed, &tailBlur, &tail, &emitters, &flare}) target->Reset();
        for (auto* shader : {&highlightProgram, &gaussianProgram, &wideProgram, &flareProgram,
                            &emitterProgram, &compositeProgram}) shader->Reset();
        state.Reset();
        device = nullptr;
        retryAfter = 0;
    }

    HRESULT Draw(IDirect3DDevice9* host, bool bloomEnabled, const LightSource* sources, unsigned sourceCount) {
        if (!host || (!bloomEnabled && !sourceCount)) return S_FALSE;
        const auto now = GetTickCount64();
        if (now < retryAfter) return S_FALSE;
        const auto result = DrawFrame(host, bloomEnabled, sources, std::min(sourceCount, maxLightSources));
        if (FAILED(result)) {
            Reset();
            retryAfter = now + 1500;
        }
        return result;
    }

private:
    HRESULT DrawFrame(IDirect3DDevice9* host, bool bloomEnabled, const LightSource* sources, unsigned sourceCount) {
        const bool flareEnabled = sourceCount != 0;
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
        if (!Prepare(bloomEnabled, flareEnabled)) return D3DERR_NOTAVAILABLE;
        if (!bloomEnabled) {
            for (auto* target : {&highlights, &blur, &bloom, &coarseBloom, &wideBlur, &wide,
                                &tailSeed, &tailBlur, &tail}) target->Reset();
        }
        HRESULT hr;
        if (FAILED(hr = Capture(back.Get(), view, desc.MultiSampleType))) return hr;
        if (FAILED(hr = state->Capture())) return hr;
        FrameState restore(device, state.Get(), back.Get(), depth.Get(), view);
        if (FAILED(hr = device->SetDepthStencilSurface(nullptr))) return hr;

        PrepareQuad();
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
            static_assert(sizeof(LightSource) == sizeof(float) * 12);
            const float settings[]{static_cast<float>(sourceCount), static_cast<float>(maxLightSources), aspect, 0.f};
            const D3DVIEWPORT9 sourceStrip{0, 0, sourceCount, 1, 0.f, 1.f};
            if (FAILED(hr = device->SetPixelShaderConstantF(1, &sources[0].x, sourceCount * 3))) return hr;
            if (FAILED(hr = DrawQuad(emitters.surface.Get(), sourceStrip, emitterProgram.Get(),
                                     scene.image.Get(), nullptr, settings)) ||
                FAILED(hr = DrawQuad(flare.surface.Get(), small, flareProgram.Get(),
                                     nullptr, emitters.image.Get(), settings))) return hr;
        }

        device->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
        device->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_INVDESTCOLOR);
        device->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_ONE);
        device->SetRenderState(D3DRS_BLENDOP, D3DBLENDOP_ADD);
        const float weights[]{bloomEnabled ? 2.75f : 0.f, flareEnabled ? 1.22f : 0.f, 0.f, 0.f};
        return DrawQuad(back.Get(), view, compositeProgram.Get(),
                        bloomEnabled ? bloom.image.Get() : flare.image.Get(),
                        flareEnabled ? flare.image.Get() : bloom.image.Get(), weights,
                        bloomEnabled ? wide.image.Get() : flare.image.Get(),
                        bloomEnabled ? tail.image.Get() : flare.image.Get(), scene.image.Get());
    }

    bool Prepare(bool bloomEnabled, bool flareEnabled) {
        if (!state.Get() && FAILED(device->CreateStateBlock(D3DSBT_ALL, state.Put()))) return false;
        if (!compositeProgram.Get() && FAILED(device->CreatePixelShader(OpticalCompositeCode, compositeProgram.Put()))) return false;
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

    HRESULT Capture(IDirect3DSurface9* back, const D3DVIEWPORT9& view, D3DMULTISAMPLE_TYPE samples) {
        const RECT source{static_cast<LONG>(view.X), static_cast<LONG>(view.Y),
                          static_cast<LONG>(view.X + view.Width), static_cast<LONG>(view.Y + view.Height)};
        if (samples == D3DMULTISAMPLE_NONE)
            return device->StretchRect(back, &source, scene.surface.Get(), nullptr, D3DTEXF_NONE);
        if (view.Width == fullWidth && view.Height == fullHeight)
            return device->StretchRect(back, nullptr, scene.surface.Get(), nullptr, D3DTEXF_NONE);
        // D3D9 requires a whole-surface resolve before copying an MSAA subview.
        if (!resolve.Prepare(device, fullWidth, fullHeight, format)) return D3DERR_NOTAVAILABLE;
        const HRESULT msaa = device->StretchRect(back, nullptr, resolve.surface.Get(), nullptr, D3DTEXF_NONE);
        if (FAILED(msaa)) return msaa;
        return device->StretchRect(resolve.surface.Get(), &source, scene.surface.Get(), nullptr, D3DTEXF_NONE);
    }

    void PrepareQuad() {
        device->SetVertexShader(nullptr);
        device->SetFVF(D3DFVF_XYZRHW | D3DFVF_TEX1);
        for (const auto state : {D3DRS_ZENABLE, D3DRS_ZWRITEENABLE, D3DRS_STENCILENABLE, D3DRS_ALPHATESTENABLE,
                                  D3DRS_ALPHABLENDENABLE, D3DRS_SEPARATEALPHABLENDENABLE, D3DRS_SCISSORTESTENABLE,
                                  D3DRS_FOGENABLE, D3DRS_LIGHTING, D3DRS_SRGBWRITEENABLE})
            device->SetRenderState(state, FALSE);
        device->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
        device->SetRenderState(D3DRS_FILLMODE, D3DFILL_SOLID);
        device->SetRenderState(D3DRS_COLORWRITEENABLE, D3DCOLORWRITEENABLE_RED | D3DCOLORWRITEENABLE_GREEN |
                                                         D3DCOLORWRITEENABLE_BLUE);
        for (DWORD sampler : {0ul, 1ul, 2ul, 3ul, 4ul}) {
            device->SetSamplerState(sampler, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
            device->SetSamplerState(sampler, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
            device->SetSamplerState(sampler, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
            device->SetSamplerState(sampler, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
            device->SetSamplerState(sampler, D3DSAMP_MIPFILTER, D3DTEXF_NONE);
            device->SetSamplerState(sampler, D3DSAMP_SRGBTEXTURE, FALSE);
        }
        device->SetTextureStageState(0, D3DTSS_TEXCOORDINDEX, 0);
        device->SetTextureStageState(0, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE);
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
        struct Vertex { float x, y, z, w, u, v; };
        const float x = static_cast<float>(viewport.X) - 0.5f, y = static_cast<float>(viewport.Y) - 0.5f;
        const float right = x + viewport.Width, bottom = y + viewport.Height;
        const Vertex quad[]{{x,y,0,1,0,0}, {right,y,0,1,1,0},
                            {x,bottom,0,1,0,1}, {right,bottom,0,1,1,1}};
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
        return device->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, quad, sizeof(Vertex));
    }

    IDirect3DDevice9* device = nullptr;
    UINT width = 0, height = 0;
    UINT viewWidth = 0, viewHeight = 0, fullWidth = 0, fullHeight = 0;
    D3DFORMAT format = D3DFMT_UNKNOWN, bloomFormat = D3DFMT_A8R8G8B8;
    ULONGLONG retryAfter = 0;
    Target scene, resolve, highlights, blur, bloom, coarseBloom, wideBlur, wide, tailSeed, tailBlur, tail, emitters, flare;
    movie_pass::Com<IDirect3DStateBlock9> state;
    movie_pass::Com<IDirect3DPixelShader9> highlightProgram, gaussianProgram, wideProgram, emitterProgram, flareProgram,
                                          compositeProgram;
};
} // namespace optical_effects
