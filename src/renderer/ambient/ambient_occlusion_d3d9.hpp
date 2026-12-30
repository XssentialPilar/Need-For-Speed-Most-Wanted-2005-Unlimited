#pragma once

#include "../optics/optical_effects_d3d9.hpp"
#include "ambient_occlusion_camera.hpp"
#include "../../runtime/nfs_performance.hpp"

namespace ambient_occlusion {

using movie_pass::Com;

#include "ambient_occlusion_shaders.inc"

inline bool UsesD3D11(Method method) { return method == Method::HBAOPlus || method == Method::CACAO; }

class SharedEffect {
public:
    virtual ~SharedEffect() = default;
    virtual IDirect3DSurface9* Target() const = 0;
    virtual IDirect3DTexture9* Mask() const = 0;
    virtual bool Ready() = 0;
    virtual bool PackedBytes() const = 0;
    virtual HRESULT Draw(const struct Camera& camera, Method method) = 0;
};
inline constexpr D3DFORMAT readableDepth = static_cast<D3DFORMAT>(MAKEFOURCC('I','N','T','Z'));

inline bool ReadCamera(const D3DMATRIX& matrix, Camera& camera) {
    const float forwardSq = matrix._14 * matrix._14 + matrix._24 * matrix._24 + matrix._34 * matrix._34;
    const float right = std::hypot(matrix._11, matrix._21, matrix._31);
    const float up = std::hypot(matrix._12, matrix._22, matrix._32);
    if (!(forwardSq > 0.01f && right > 0.01f && up > 0.01f)) return false;
    const float forward = std::sqrt(forwardSq);
    const float scale = (matrix._13 * matrix._14 + matrix._23 * matrix._24 + matrix._33 * matrix._34) / forwardSq;
    const float offset = (matrix._43 - scale * matrix._44) / forward;
    camera = {forward / right, forward / up, scale, offset};
    return camera.tangentX >= 0.15f && camera.tangentX <= 3.5f &&
           camera.tangentY >= 0.10f && camera.tangentY <= 2.0f &&
           scale >= 0.9999f && scale < 1.1f && offset <= -0.001f && offset >= -4.f;
}

class Pass {
public:
    void Reset() {
        half.Reset();
        filtered.Reset();
        state.Reset();
        for (auto& program : programs) program.Reset();
        halfWidth = halfHeight = 0;
    }

    HRESULT Draw(IDirect3DDevice9* device, IDirect3DTexture9* depthTexture, const Camera& camera, Method method,
                 SharedEffect* peer = nullptr, float strength = 1.f, bool lightweight = false) {
        if (method == Method::Off || unsigned(method) >= unsigned(Method::Count) ||
            !depthTexture || strength <= 0.f) return S_FALSE;
        Com<IDirect3DSurface9> color, depth, secondary;
        D3DSURFACE_DESC desc{}, depthDesc{};
        D3DVIEWPORT9 view{};
        if (FAILED(device->GetRenderTarget(0, color.Put())) || FAILED(color->GetDesc(&desc)) ||
            FAILED(device->GetViewport(&view)) || FAILED(depthTexture->GetLevelDesc(0, &depthDesc)) ||
            !view.Width || !view.Height || view.X + view.Width > depthDesc.Width || view.Y + view.Height > depthDesc.Height ||
            view.MaxZ != 1.f || view.MinZ != 0.f ||
            (SUCCEEDED(device->GetRenderTarget(1, secondary.Put())) && secondary.Get())) return S_FALSE;
        device->GetDepthStencilSurface(depth.Put());
        const bool modern = UsesD3D11(method);
        // The bilateral resolve uses full-resolution depth at either scale.
        // Vendor passes retain the shared half-resolution surface contract.
        const unsigned divisor = lightweight && !modern ? 4 : 2;
        const UINT width = unlimited_performance::SampleExtent(view.Width, divisor);
        const UINT height = unlimited_performance::SampleExtent(view.Height, divisor);
        if (halfWidth != width || halfHeight != height) {
            half.Reset();
            filtered.Reset();
            halfWidth = width;
            halfHeight = height;
        }
        if (modern && (!peer || !peer->Ready())) return S_FALSE;
        const unsigned index = modern ? 3 : method == Method::Horizon ? 5 : method == Method::Adaptive ? 6 :
                               method == Method::SSAO ? 0 : 1;
        constexpr unsigned applyIndex = 2, filterIndex = 4;
        const DWORD* const codes[]{SsaoMainCode, GtaoMainCode, ApplyAOCode, PackCameraDepthCode, DenoiseAOCode,
                                   HorizonAOCode, AdaptiveAOCode};
        static_assert(std::size(codes) == std::tuple_size_v<decltype(programs)>);
        for (unsigned i : {index, filterIndex, applyIndex})
            if (!programs[i].Get() && FAILED(device->CreatePixelShader(codes[i], programs[i].Put())))
                return D3DERR_NOTAVAILABLE;
        if ((!modern && !half.Prepare(device, width, height, D3DFMT_G16R16F)) ||
            !filtered.Prepare(device, width, height, D3DFMT_G16R16F)) return D3DERR_NOTAVAILABLE;
        if (!state.Get() && FAILED(device->CreateStateBlock(D3DSBT_ALL, state.Put()))) return D3DERR_NOTAVAILABLE;
        const auto hr = state->Capture();
        if (FAILED(hr)) return hr;

        optical_effects::FrameState restore(device, state.Get(), color.Get(), depth.Get(), view);
        if (FAILED(device->SetDepthStencilSurface(nullptr))) return D3DERR_INVALIDCALL;
        device->SetVertexShader(nullptr);
        device->SetFVF(D3DFVF_XYZRHW | D3DFVF_TEX1);
        for (const auto setting : {D3DRS_ZENABLE, D3DRS_ZWRITEENABLE, D3DRS_STENCILENABLE, D3DRS_ALPHATESTENABLE,
                                   D3DRS_ALPHABLENDENABLE, D3DRS_SEPARATEALPHABLENDENABLE, D3DRS_SCISSORTESTENABLE,
                                   D3DRS_FOGENABLE, D3DRS_LIGHTING, D3DRS_SRGBWRITEENABLE})
            device->SetRenderState(setting, FALSE);
        device->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
        device->SetRenderState(D3DRS_FILLMODE, D3DFILL_SOLID);
        device->SetRenderState(D3DRS_COLORWRITEENABLE, D3DCOLORWRITEENABLE_RED | D3DCOLORWRITEENABLE_GREEN |
                                                      D3DCOLORWRITEENABLE_BLUE);
        for (DWORD slot : {0ul, 1ul}) {
            device->SetSamplerState(slot, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
            device->SetSamplerState(slot, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
            device->SetSamplerState(slot, D3DSAMP_MINFILTER, D3DTEXF_POINT);
            device->SetSamplerState(slot, D3DSAMP_MAGFILTER, D3DTEXF_POINT);
            device->SetSamplerState(slot, D3DSAMP_MIPFILTER, D3DTEXF_NONE);
            device->SetSamplerState(slot, D3DSAMP_SRGBTEXTURE, FALSE);
        }
        device->SetTextureStageState(0, D3DTSS_TEXCOORDINDEX, 0);
        device->SetTextureStageState(0, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE);
        const auto profile = tuning[unsigned(method)];
        const float constants[]{
            camera.tangentX, camera.tangentY, camera.depthScale, camera.depthOffset,
            float(view.X) / depthDesc.Width, float(view.Y) / depthDesc.Height,
            float(view.Width) / depthDesc.Width, float(view.Height) / depthDesc.Height,
            1.f / view.Width, 1.f / view.Height, 1.f / width, 1.f / height,
            profile.radius, strength * profile.gain,
            modern && peer->PackedBytes() ? 1.f : 0.f, modern ? 1.f : 0.f
        };
        HRESULT result;
        const D3DVIEWPORT9 sampleView{0, 0, width, height, 0.f, 1.f};
        if (FAILED(result = device->SetPixelShaderConstantF(0, constants, 4)) ||
            FAILED(result = device->SetTexture(0, depthTexture)) ||
            FAILED(result = Submit(device, modern ? peer->Target() : half.surface.Get(), sampleView, programs[index].Get())) ||
            FAILED(result = device->SetRenderTarget(0, color.Get()))) return result;
        if (modern && (result = peer->Draw(camera, method)) != S_OK) return result;
        if (FAILED(result = device->SetTexture(1, modern ? peer->Mask() : half.image.Get())) ||
            FAILED(result = Submit(device, filtered.surface.Get(), sampleView, programs[filterIndex].Get())) ||
            FAILED(result = device->SetRenderTarget(0, color.Get())) ||
            FAILED(result = device->SetTexture(1, filtered.image.Get()))) return result;

        device->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
        device->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_ZERO);
        device->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_SRCCOLOR);
        device->SetRenderState(D3DRS_BLENDOP, D3DBLENDOP_ADD);
        return Submit(device, color.Get(), view, programs[applyIndex].Get());
    }

private:
    static HRESULT Submit(IDirect3DDevice9* device, IDirect3DSurface9* target, const D3DVIEWPORT9& view,
                          IDirect3DPixelShader9* shader) {
        struct Vertex { float x, y, z, w, u, v; };
        const float x = float(view.X) - 0.5f, y = float(view.Y) - 0.5f;
        const float right = x + view.Width, bottom = y + view.Height;
        const Vertex quad[]{{x,y,0,1,0,0}, {right,y,0,1,1,0}, {x,bottom,0,1,0,1}, {right,bottom,0,1,1,1}};
        HRESULT result;
        if (FAILED(result = device->SetRenderTarget(0, target)) ||
            FAILED(result = device->SetViewport(&view)) ||
            FAILED(result = device->SetPixelShader(shader))) return result;
        return device->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, quad, sizeof(Vertex));
    }

    optical_effects::Target half, filtered;
    Com<IDirect3DStateBlock9> state;
    std::array<Com<IDirect3DPixelShader9>, 7> programs;
    UINT halfWidth{}, halfHeight{};
};

} // namespace ambient_occlusion
