#pragma once

#include "../ambient/ambient_occlusion_camera.hpp"
#include "optical_effects_d3d9.hpp"

namespace scenic_blur {

using movie_pass::Com;
using optical_effects::Target;

#include "scenic_blur_shaders.inc"

enum class Mode { Off, Adaptive, Soft, Cinematic, Count };

struct Tuning {
    float focus, radius, pairs, opacity;
};

inline constexpr Tuning profiles[]{
    {}, {48.f, 6.f, 14.f, 0.45f}, {65.f, 4.f, 9.f, 0.45f}, {48.f, 8.f, 21.f, 0.59f}
};
static_assert(std::size(profiles) == unsigned(Mode::Count));

class Pass {
public:
    void Reset() {
        source.Reset();
        resolved.Reset();
        state.Reset();
        diskShader.Reset();
        device = nullptr;
        fullWidth = fullHeight = viewWidth = viewHeight = 0;
        retryAt = 0;
    }

    HRESULT Draw(IDirect3DDevice9* host, IDirect3DSurface9* color, IDirect3DSurface9* boundDepth,
                 IDirect3DTexture9* depth, const ambient_occlusion::Camera& camera, Mode mode) {
        if (!host || !color || !depth || mode == Mode::Off || unsigned(mode) >= unsigned(Mode::Count)) return S_FALSE;
        const auto now = GetTickCount64();
        if (now < retryAt) return S_FALSE;
        const auto result = DrawFrame(host, color, boundDepth, depth, camera, profiles[unsigned(mode)]);
        if (FAILED(result)) {
            Reset();
            retryAt = now + 2000;
        }
        return result;
    }

private:
    HRESULT DrawFrame(IDirect3DDevice9* host, IDirect3DSurface9* color, IDirect3DSurface9* boundDepth,
                      IDirect3DTexture9* depth, const ambient_occlusion::Camera& camera, Tuning profile) {
        D3DSURFACE_DESC colorDesc{}, depthDesc{};
        D3DVIEWPORT9 view{};
        Com<IDirect3DSurface9> secondary;
        if (FAILED(color->GetDesc(&colorDesc)) || FAILED(depth->GetLevelDesc(0, &depthDesc)) ||
            FAILED(host->GetViewport(&view))) return D3DERR_INVALIDCALL;
        if (!view.Width || !view.Height || view.MinZ != 0.f || view.MaxZ != 1.f ||
            view.X + view.Width > colorDesc.Width || view.Y + view.Height > colorDesc.Height ||
            colorDesc.Width != depthDesc.Width || colorDesc.Height != depthDesc.Height ||
            (SUCCEEDED(host->GetRenderTarget(1, secondary.Put())) && secondary.Get())) return S_FALSE;
        if (host != device || fullWidth != colorDesc.Width || fullHeight != colorDesc.Height ||
            viewWidth != view.Width || viewHeight != view.Height || format != colorDesc.Format) {
            Reset();
            device = host;
            fullWidth = colorDesc.Width;
            fullHeight = colorDesc.Height;
            viewWidth = view.Width;
            viewHeight = view.Height;
            format = colorDesc.Format;
        }

        if (!source.Prepare(host, view.Width, view.Height, format)) return D3DERR_NOTAVAILABLE;
        if (!diskShader.Get() && FAILED(host->CreatePixelShader(ScenicDiskCode, diskShader.Put())))
            return D3DERR_NOTAVAILABLE;
        if (!state.Get() && FAILED(host->CreateStateBlock(D3DSBT_ALL, state.Put()))) return D3DERR_NOTAVAILABLE;
        HRESULT result = optical_effects::CaptureRegion(host, color, view, colorDesc, source, resolved);
        if (FAILED(result) || FAILED(result = state->Capture())) return result;
        optical_effects::FrameState restore(host, state.Get(), color, boundDepth, view);
        if (FAILED(result = host->SetDepthStencilSurface(nullptr))) return result;
        optical_effects::PrepareFullscreen(host, D3DTEXF_POINT, 2, optical_effects::rgbWriteMask);

        const float focus = profile.focus * std::clamp(camera.tangentY / 0.63f, 0.85f, 1.27f);
        const float radius = profile.radius * std::clamp(view.Height / 1080.f, 0.50f, 1.36f);
        const float texelX = 1.f / view.Width, texelY = 1.f / view.Height;
        const float constants[]{
            camera.depthScale, camera.depthOffset, focus, radius,
            float(view.X) / depthDesc.Width, float(view.Y) / depthDesc.Height,
            float(view.Width) / depthDesc.Width, float(view.Height) / depthDesc.Height,
            texelX, texelY, profile.pairs, profile.opacity
        };
        if (FAILED(result = host->SetPixelShaderConstantF(0, constants, 3)) ||
            FAILED(result = host->SetTexture(1, depth))) return result;
        host->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
        host->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
        host->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
        host->SetRenderState(D3DRS_BLENDOP, D3DBLENDOP_ADD);
        return Submit(color, view, diskShader.Get(), source.image.Get());
    }

    HRESULT Submit(IDirect3DSurface9* target, const D3DVIEWPORT9& view, IDirect3DPixelShader9* shader,
                   IDirect3DTexture9* input) {
        const auto vertices = optical_effects::FullscreenVertices(view);
        HRESULT result;
        if (FAILED(result = device->SetRenderTarget(0, target)) ||
            FAILED(result = device->SetViewport(&view)) ||
            FAILED(result = device->SetPixelShader(shader)) ||
            FAILED(result = device->SetTexture(0, input))) return result;
        return device->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, vertices.data(), sizeof(vertices[0]));
    }

    IDirect3DDevice9* device{};
    UINT fullWidth{}, fullHeight{}, viewWidth{}, viewHeight{};
    D3DFORMAT format = D3DFMT_UNKNOWN;
    ULONGLONG retryAt{};
    Target source, resolved;
    Com<IDirect3DStateBlock9> state;
    Com<IDirect3DPixelShader9> diskShader;
};

} // namespace scenic_blur
