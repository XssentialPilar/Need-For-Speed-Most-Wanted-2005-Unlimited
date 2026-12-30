#pragma once

#include "../lighting/solar_occlusion_d3d9.hpp"

namespace solar_occlusion {

constexpr unsigned receiverConstants = 250;
constexpr UINT receiverTileEdge = 1024;
constexpr unsigned receiverTiles = 3;
constexpr float receiverNearExtent = 56.f;
constexpr float receiverMidExtent = 4.f*receiverNearExtent;
constexpr float receiverFarExtent = 12.f*receiverNearExtent;
constexpr float receiverDepthRange = 720.f;
constexpr float receiverBias = 0.000032f;
constexpr float receiverParameters[]{1.f/receiverTileEdge,
    0.f,0.f,receiverBias};

constexpr UINT QualityTileEdge(unsigned quality, bool lightweight) {
    return quality <= 1 ? 512 : quality == 2 || lightweight ? 768 : quality == 3 ? 1024 : 1280;
}

inline bool BuildReceiverVertex(const DWORD* code, size_t words, std::vector<DWORD>& rewritten, unsigned* screenOffset=nullptr) {
    // The audited world, road and car vertex shaders use v0 for position and c0-c3
    // for the draw's unadjusted WorldViewProj matrix.
    if (!code || words < 20 || code[0] != 0xfffe0300 || code[words-1] != D3DSIO_END) return false;
    std::uint64_t hash = 14695981039346656037ULL;
    size_t body = 0;
    for (size_t i=0; i<words;) {
        const DWORD word = code[i];
        if (i && (word & 0xffff) == D3DSIO_COMMENT) {
            const size_t skip = 1 + ((word >> 16) & 0x7fff);
            if (skip >= words - i) return false;
            i += skip;
            continue;
        }
        if (i && !body && (word & 0xffff) != D3DSIO_DCL && (word & 0xffff) != D3DSIO_DEF)
            body = i;
        const auto count = i && word != D3DSIO_END ? 1 + ((word >> 24) & 15) : 1;
        if (count > words-i) return false;
        for (size_t k=0; k<count; ++k)
            for (unsigned shift=0; shift<32; shift+=8) {
                hash ^= (code[i+k] >> shift) & 255;
                hash *= 1099511628211ULL;
            }
        i += count;
    }
    constexpr std::uint64_t receivers[]{
        0xdf7994fd441f6b98ULL, 0x52894d8ded9c62a9ULL, 0xee3bf04ddfe30c45ULL,
        0xdf4c04158b32b0c3ULL, 0xae011e5fd38c7263ULL,
        0xbbe4a39ca199b516ULL, 0xc9e62540f3e0a798ULL,
        0xc6858fe9a4de92a4ULL, 0x4ba272f5c017d041ULL
    };
    if (!body || std::find(std::begin(receivers),std::end(receivers),hash) == std::end(receivers)) return false;
    if (screenOffset) {
        *screenOffset=0;
        // Read the actual constant used by mad oPos.xy, ScreenOffset, w, xy.
        for (size_t i=body;i+4<words;i+=1+((code[i]>>24)&15)) {
            if (code[i]==0x04000004 && (code[i+1]==0xe0030000 || code[i+1]==0x80030001) &&
                (code[i+2]&0xf0000000)==0xa0000000) {
                const unsigned reg=code[i+2]&0x7ff;
                if (reg==4 || reg==11) *screenOffset=reg;
            }
        }
    }
    rewritten.assign(code,code+body);
    rewritten.insert(rewritten.end(),{0x0200001f,0x80080005,0xe00f000b}); // TEXCOORD8, o11
    rewritten.insert(rewritten.end(),code+body,code+words-1);
    rewritten.insert(rewritten.end(),{
        0x03000009,0xe001000b,0x90e40000,0xa0e400fa, // dp4 o11.x, v0, c250
        0x03000009,0xe002000b,0x90e40000,0xa0e400fb,
        0x03000009,0xe004000b,0x90e40000,0xa0e400fc,
        0x03000009,0xe008000b,0x90e40000,0xa0e40003, // Main-view depth for material detail fade.
        D3DSIO_END
    });
    return true;
}

inline constexpr DWORD roofVertex[]{
    0xfffe0300,
    0x0200001f,0x80000000,0x900f0000, 0x0200001f,0x80000000,0xe00f0000,
    0x0200001f,0x80000005,0xe0010001,
    0x03000009,0xe0010000,0x90e40000,0xa0e40000, 0x03000009,0xe0020000,0x90e40000,0xa0e40001,
    0x03000009,0xe0040000,0x90e40000,0xa0e40002, 0x02000001,0xe0080000,0xa0ff0003,
    0x03000009,0xe0010001,0x90e40000,0xa0e40002, D3DSIO_END
};
inline constexpr DWORD roofPixel[]{
    0xffff0300, 0x0200001f,0x80000005,0x90010000, 0x02000001,0x800f0800,0x90000000, D3DSIO_END
};

class ReceiverMap9 {
public:
    IDirect3DTexture9* Texture() const { return valid ? texture.Get() : nullptr; }
    const float* Rows() const { return uv; }
    UINT Edge() const { return edge; }
    unsigned DrawnTriangles() const { return drawnTriangles; }
    unsigned DrawCalls() const { return drawCalls; }
    unsigned Updates() const { return updates; }
    void Parameters(float* output) const {
        std::copy(std::begin(receiverParameters),std::end(receiverParameters),output);
        output[0] = 1.f/edge;
    }
    void Parameters(float* output, Point eye) const {
        Parameters(output);
        // Tile selection follows the camera continuously while the depth grid stays fixed.
        for (unsigned i=0;i<2;++i) {
            const float* r=uv+4*i;
            output[1+i]=Dot({r[0],r[1],r[2]},eye)+r[3]-0.5f-0.5f/edge;
        }
    }
    void Reset() {
        state.Reset();
        casters.Reset();
        vs.Reset();
        ps.Reset();
        depth.Reset();
        color.Reset();
        texture.Reset();
        valid=empty=false;
        edge=0;
        retryAt=0;
    }

    bool Refresh(IDirect3DDevice9* host, const Geometry& geometry, Point eye, Point sun,
                 const float* cameraRows = nullptr, UINT desiredEdge = receiverTileEdge) {
        const Point heading = CameraHeading(cameraRows);
        const bool cache = requested == desiredEdge && NearCachedView(eye,sun,heading);
        if (cache && (valid || empty)) return valid;
        const auto now=GetTickCount64();
        if (requested != desiredEdge) {
            Reset();
            requested = desiredEdge;
        }
        if (now<retryAt) return false;
        valid = false;
        empty = false;
        const auto rightVector = Cross(sun,Point{0,0,1});
        const float length=std::sqrt(Dot(rightVector,rightVector));
        const auto right = length > 0.005f ? rightVector * (1.f/length) : Point{1,0,0};
        const auto up = Cross(right,sun);
        if (!edge) {
            D3DCAPS9 caps{};
            if (FAILED(host->GetDeviceCaps(&caps))) return false;
            const auto limit=std::min(caps.MaxTextureWidth/receiverTiles,caps.MaxTextureHeight);
            if (limit<512) { retryAt=now+2500; return false; }
            edge=std::min(desiredEdge,static_cast<UINT>(limit));
        }
        const auto visible = SweptReceivers(cameraRows,sun,receiverDepthRange);
        const float farTexel = 2.f*receiverFarExtent/edge;
        const auto snapped = [&](Point axis) {
            return std::round(Dot(axis,eye)/farTexel)*farTexel;
        };
        const float cx=snapped(right), cy=snapped(up);
        const auto z=sun*(-1.f/receiverDepthRange);
        // Anchor depth to a grid too, so camera travel does not shift a stationary surface's comparison.
        const float lightDepth = std::round(Dot(z,eye)*180.f)/180.f;
        const auto projection=[&](float extent) {
            const auto x=right*(1.f/extent), y=up*(1.f/extent);
            return std::array<float,16>{x.x,x.y,x.z,-cx/extent, y.x,y.y,y.z,-cy/extent,
                z.x,z.y,z.z,0.46f-lightDepth, 0,0,0,1};
        };
        const std::array projections{projection(receiverNearExtent), projection(receiverMidExtent),
                                     projection(receiverFarExtent)};
        const auto& farProjection=projections.back();
        const auto* rows=projections.front().data();
        if (std::none_of(geometry.groups.begin(),geometry.groups.end(),[&](const Group& group) {
            return AreaDistanceSquared(group,eye) <= 1060.f*1060.f && visible.MayReceiveFrom(group) &&
                   InShadowFrustum(group,farProjection.data());
        })) {
            center=eye; direction=sun; cameraHeading=heading;
            empty=true;
            return false;
        }
        if (!Prepare(host) || !Render(host,geometry,eye,projections,visible)) {
            Reset();
            retryAt=now+2500;
            return false;
        }
        for (unsigned i=0; i!=4; ++i) {
            uv[i]   = 0.5f*rows[i];
            uv[i+4] = -0.5f*rows[i+4];
            uv[i+8] = rows[i+8];
        }
        uv[3] += 0.5f + 0.5f/edge;
        uv[7] += 0.5f + 0.5f/edge;
        center=eye;
        direction=sun;
        cameraHeading=heading;
        empty=false;
        valid=true;
        ++updates;
        return true;
    }

private:
    static Point CameraHeading(const float* cameraRows) {
        if (!cameraRows) return {};
        const Point forward{cameraRows[12],cameraRows[13],cameraRows[14]};
        const auto length=std::sqrt(Dot(forward,forward));
        return std::isfinite(length) && length > 0.0001f ? forward*(1.f/length) : Point{};
    }

    bool NearCachedView(Point eye,Point sun,Point heading) const {
        const float facing=Dot(cameraHeading,heading);
        const bool sameHeading=facing>0.995f || (Dot(cameraHeading,cameraHeading)==0.f && Dot(heading,heading)==0.f);
        return sameHeading && Dot(eye-center,eye-center) < 36.f && Dot(sun,direction) > 0.999985f;
    }

    bool Prepare(IDirect3DDevice9* host) {
        if (state.Get()) return true;
        return SUCCEEDED(host->CreateTexture(receiverTiles*edge,edge,1,D3DUSAGE_RENDERTARGET,D3DFMT_R32F,D3DPOOL_DEFAULT,texture.Put(),nullptr)) &&
               SUCCEEDED(texture.Get()->GetSurfaceLevel(0,color.Put())) &&
               SUCCEEDED(host->CreateDepthStencilSurface(receiverTiles*edge,edge,D3DFMT_D24X8,D3DMULTISAMPLE_NONE,0,TRUE,depth.Put(),nullptr)) &&
               SUCCEEDED(host->CreateVertexShader(roofVertex,vs.Put())) &&
               SUCCEEDED(host->CreatePixelShader(roofPixel,ps.Put())) &&
               SUCCEEDED(host->CreateStateBlock(D3DSBT_ALL,state.Put()));
    }

    bool Render(IDirect3DDevice9* host, const Geometry& geometry, Point eye,
                const std::array<std::array<float,16>,receiverTiles>& projections,
                const VisibleReceivers& visible) {
        movie_pass::Com<IDirect3DSurface9> main, oldDepth, secondary;
        D3DVIEWPORT9 oldViewport{};
        if (FAILED(host->GetRenderTarget(0,main.Put())) ||
            (SUCCEEDED(host->GetRenderTarget(1,secondary.Put())) && secondary.Get()) ||
            FAILED(host->GetDepthStencilSurface(oldDepth.Put())) ||
            FAILED(host->GetViewport(&oldViewport)) || FAILED(state.Get()->Capture())) return false;
        const auto rs = [host](D3DRENDERSTATETYPE name,DWORD value) {
            return SUCCEEDED(host->SetRenderState(name,value));
        };
        const D3DVIEWPORT9 viewport{0,0,receiverTiles*edge,edge,0,1};
        const bool ready = SUCCEEDED(host->SetDepthStencilSurface(nullptr)) &&
            SUCCEEDED(host->SetRenderTarget(0,color.Get())) && SUCCEEDED(host->SetDepthStencilSurface(depth.Get())) &&
            SUCCEEDED(host->SetViewport(&viewport)) && SUCCEEDED(host->SetFVF(D3DFVF_XYZ)) &&
            SUCCEEDED(host->SetVertexShader(vs.Get())) && SUCCEEDED(host->SetPixelShader(ps.Get())) &&
            rs(D3DRS_ZENABLE,D3DZB_TRUE) && rs(D3DRS_ZWRITEENABLE,TRUE) && rs(D3DRS_ZFUNC,D3DCMP_LESSEQUAL) &&
            rs(D3DRS_CULLMODE,D3DCULL_NONE) && rs(D3DRS_FILLMODE,D3DFILL_SOLID) &&
            rs(D3DRS_COLORWRITEENABLE,D3DCOLORWRITEENABLE_RED) && rs(D3DRS_SRGBWRITEENABLE,FALSE) &&
            rs(D3DRS_ALPHATESTENABLE,FALSE) && rs(D3DRS_ALPHABLENDENABLE,FALSE) &&
            rs(D3DRS_STENCILENABLE,FALSE) && rs(D3DRS_FOGENABLE,FALSE) && rs(D3DRS_SCISSORTESTENABLE,FALSE) &&
            rs(D3DRS_CLIPPING,TRUE) && rs(D3DRS_CLIPPLANEENABLE,0) &&
            rs(D3DRS_DEPTHBIAS,0) && rs(D3DRS_SLOPESCALEDEPTHBIAS,0) &&
            SUCCEEDED(host->Clear(0,nullptr,D3DCLEAR_TARGET|D3DCLEAR_ZBUFFER,0xffffffff,1.f,0));
        bool complete=ready;
        drawnTriangles=drawCalls=0;
        if (ready) {
            // Frustum tests account for off-camera casters along the direction of the sun.
            constexpr float radii[]{420.f,570.f,1060.f};
            for (unsigned i=0; i<projections.size(); ++i) {
                const D3DVIEWPORT9 tile{i*edge,0,edge,edge,0,1};
                const auto* rows=projections[i].data();
                if (SUCCEEDED(host->SetViewport(&tile)) && SUCCEEDED(host->SetVertexShaderConstantF(0,rows,4))) {
                    drawnTriangles+=casters.Draw(host,geometry,eye,rows,radii[i],&visible);
                    drawCalls+=casters.DrawCalls();
                } else complete=false;
            }
        }
        host->SetDepthStencilSurface(nullptr);
        host->SetRenderTarget(0,main.Get());
        host->SetDepthStencilSurface(oldDepth.Get());
        state.Get()->Apply();
        host->SetViewport(&oldViewport);
        return complete && drawnTriangles != 0;
    }

    movie_pass::Com<IDirect3DTexture9> texture;
    movie_pass::Com<IDirect3DSurface9> color, depth;
    movie_pass::Com<IDirect3DVertexShader9> vs;
    movie_pass::Com<IDirect3DPixelShader9> ps;
    movie_pass::Com<IDirect3DStateBlock9> state;
    DepthCasters9 casters;
    Point center{}, direction{}, cameraHeading{};
    float uv[12]{};
    bool valid{}, empty{};
    ULONGLONG retryAt{};
    UINT edge{}, requested{};
    unsigned drawnTriangles{}, drawCalls{}, updates{};
};

} // namespace solar_occlusion

