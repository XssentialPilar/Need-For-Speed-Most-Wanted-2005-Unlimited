#pragma once

#include "scene_movie_state.hpp"
#include <atomic>
#include <cmath>
#include <vector>

namespace scene_shadow {
using movie_pass::Com;
using movie_pass::Require;
// In the 1.3 executable 0x6d7b30 creates a private VB/IB pair for each node.
// Both are filled and unlocked before insertion by 0x6d7eef; the destructor
// 0x6d7c10 releases them. Other solid geometry is never eligible for this cache.
struct Mesh {
    IDirect3DVertexBuffer9* vertices;
    IDirect3DIndexBuffer9* indices;
    UINT vertexCount;
    UINT indexCount;
};

struct State {
    D3DVIEWPORT9 viewport{};
    RECT clip{};
    float constants[18]{};
    bool marker = false;
    bool depthWrite = false;
    bool multisample = false;
    float depthBias = 0, slopeBias = 0;
    DWORD mask = 0, sampleMask = 0;
    D3D12_COMPARISON_FUNC compare{};
};

inline bool CaptureState(IDirect3DDevice9* d, State& s) {
    Com<IDirect3DVertexShader9> vs;
    Com<IDirect3DPixelShader9> ps;
    Require(d->GetVertexShader(vs.Put()), "Get shadow VS");
    Require(d->GetPixelShader(ps.Put()), "Get shadow PS");
    if (scene_movie::MatchesShader(vs.Get(),0x6424dc6c2fae32c9ULL)) {
        if (!scene_movie::MatchesShader(ps.Get(),0x8ca4bde6c61aeed7ULL)) return false;
        s.marker=true;
    } else if (!scene_movie::MatchesShader(vs.Get(),0x800a4a527497b8bdULL) ||
               !scene_movie::MatchesShader(ps.Get(),0x1924915ffbe63346ULL)) return false;
    auto rs = [d](D3DRENDERSTATETYPE name) {
        DWORD value=0; Require(d->GetRenderState(name,&value),"Read shadow render state"); return value;
    };
    if (rs(D3DRS_ZENABLE)!=D3DZB_TRUE || !rs(D3DRS_CLIPPING) ||
        rs(D3DRS_FILLMODE)!=D3DFILL_SOLID || rs(D3DRS_CULLMODE)!=D3DCULL_NONE ||
        rs(D3DRS_STENCILENABLE) || rs(D3DRS_ALPHATESTENABLE) || rs(D3DRS_ALPHABLENDENABLE) ||
        rs(D3DRS_FOGENABLE) || rs(D3DRS_CLIPPLANEENABLE) || rs(D3DRS_SRGBWRITEENABLE)) return false;
    const DWORD bias=rs(D3DRS_DEPTHBIAS),slope=rs(D3DRS_SLOPESCALEDEPTHBIAS);
    std::memcpy(&s.depthBias,&bias,sizeof(bias));
    std::memcpy(&s.slopeBias,&slope,sizeof(slope));
    if (!std::isfinite(s.depthBias) || std::fabs(s.depthBias)>1 || !std::isfinite(s.slopeBias)) return false;
    s.mask=rs(D3DRS_COLORWRITEENABLE)&15;
    s.depthWrite=rs(D3DRS_ZWRITEENABLE)!=0;
    s.compare=static_cast<D3D12_COMPARISON_FUNC>(rs(D3DRS_ZFUNC));
    s.multisample=rs(D3DRS_MULTISAMPLEANTIALIAS)!=0;
    s.sampleMask=rs(D3DRS_MULTISAMPLEMASK);
    if (s.compare<D3D12_COMPARISON_FUNC_NEVER || s.compare>D3D12_COMPARISON_FUNC_ALWAYS ||
        FAILED(d->GetViewport(&s.viewport)) || !s.viewport.Width || !s.viewport.Height ||
        FAILED(d->GetVertexShaderConstantF(0,s.constants,4))) return false;
    s.constants[16]=1.f/s.viewport.Width;
    s.constants[17]=-1.f/s.viewport.Height;
    s.clip={LONG(s.viewport.X),LONG(s.viewport.Y),LONG(s.viewport.X+s.viewport.Width),LONG(s.viewport.Y+s.viewport.Height)};
    if (rs(D3DRS_SCISSORTESTENABLE)) Require(d->GetScissorRect(&s.clip),"Get shadow scissor");
    return true;
}

inline DXGI_FORMAT DepthFormat(D3DFORMAT legacy, DXGI_FORMAT actual) {
    if ((legacy==D3DFMT_D24S8 || legacy==D3DFMT_D24X8 ||
         legacy==static_cast<D3DFORMAT>(MAKEFOURCC('I','N','T','Z'))) &&
        (actual==DXGI_FORMAT_D24_UNORM_S8_UINT || actual==DXGI_FORMAT_R24G8_TYPELESS))
        return DXGI_FORMAT_D24_UNORM_S8_UINT;
    if ((legacy==D3DFMT_D16 || legacy==static_cast<D3DFORMAT>(MAKEFOURCC('D','F','1','6'))) &&
        (actual==DXGI_FORMAT_D16_UNORM || actual==DXGI_FORMAT_R16_TYPELESS))
        return DXGI_FORMAT_D16_UNORM;
    return DXGI_FORMAT_UNKNOWN;
}


struct GeometrySize {
    UINT vertices, indices;
    UINT Total() const { return vertices + indices; }
};

inline GeometrySize SizeMesh(const Mesh& mesh) {
    if (!mesh.vertices || !mesh.indices || !mesh.vertexCount || mesh.vertexCount > 65536 ||
        !mesh.indexCount || mesh.indexCount % 3 || mesh.indexCount > 3 * 1024 * 1024)
        throw std::invalid_argument("Invalid indexed shadow mesh");
    return {mesh.vertexCount * 12, mesh.indexCount * 2};
}

inline void ValidateMesh(const Mesh& mesh, GeometrySize size) {
    D3DVERTEXBUFFER_DESC vertices{};
    D3DINDEXBUFFER_DESC indices{};
    Require(mesh.vertices->GetDesc(&vertices), "Describe shadow vertices");
    Require(mesh.indices->GetDesc(&indices), "Describe shadow indices");
    if (vertices.Pool != D3DPOOL_MANAGED || indices.Pool != D3DPOOL_MANAGED || vertices.Usage || indices.Usage ||
        vertices.Size < size.vertices || indices.Size < size.indices || indices.Format != D3DFMT_INDEX16)
        throw std::invalid_argument("Shadow buffers are not static readable geometry");
}

template<class Buffer>
void ReadMeshBuffer(Buffer* buffer, void* output, UINT size) {
    void* source = nullptr;
    Require(buffer->Lock(0, size, &source, D3DLOCK_READONLY), "Read static shadow geometry");
    std::memcpy(output, source, size);
    Require(buffer->Unlock(), "Unlock static shadow geometry");
}

// The game allocates one vertex/index pair per sector shadow node. Keep the
// engine-built positions and indices alive for exactly that pair's lifetime.
class EngineGeometry final : public IUnknown {
    static inline constexpr GUID key{0x0fc1a4e1,0xd090,0x4817,{0xab,0x65,0xe3,0x1d,0x71,0x73,0x2c,0x09}};
    std::atomic<ULONG> refs{1};
    IDirect3DIndexBuffer9* const indexOwner;
    const UINT vertexCapacity, indexCapacity;
    std::vector<BYTE> vertices, indices;
    UINT writtenVertices{}, writtenIndices{};

    EngineGeometry(IDirect3DIndexBuffer9* ib, UINT vc, UINT ic)
        : indexOwner(ib), vertexCapacity(vc), indexCapacity(ic), vertices(vc * 12), indices(ic * 2) {}

public:
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void** result) override {
        if (!result) return E_POINTER;
        *result = nullptr;
        if (id != __uuidof(IUnknown)) return E_NOINTERFACE;
        *result = static_cast<IUnknown*>(this);
        AddRef();
        return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++refs; }
    ULONG STDMETHODCALLTYPE Release() override {
        const ULONG count = --refs;
        if (!count) delete this;
        return count;
    }

    static void Find(IDirect3DVertexBuffer9* vb, Com<EngineGeometry>& geometry) {
        DWORD length = sizeof(EngineGeometry*);
        if (vb) vb->GetPrivateData(key, geometry.Put(), &length);
    }

    // The game updates both cursors and both counts while transforming a submesh.
    // Only the newly appended range is mirrored to its already locked buffers.
    template<class Append>
    static bool AppendMesh(IDirect3DVertexBuffer9* vb, IDirect3DIndexBuffer9* ib, UINT vc, UINT ic,
                           BYTE*& vertexCursor, BYTE*& indexCursor, UINT& usedV, UINT& usedI, Append append) {
        if (!vb || !ib || !vertexCursor || !indexCursor || !vc || vc > 65536 ||
            !ic || ic > 3 * 1024 * 1024 || usedV > vc || usedI > ic) return false;
        Com<EngineGeometry> geometry;
        Find(vb, geometry);
        if (!geometry.Get()) {
            if (usedV || usedI) return false;
            try { *geometry.Put() = new EngineGeometry(ib, vc, ic); }
            catch (const std::bad_alloc&) { return false; }
            if (FAILED(vb->SetPrivateData(key, geometry.Get(), sizeof(IUnknown*), D3DSPD_IUNKNOWN))) return false;
        }
        auto& src = *geometry.Get();
        if (src.indexOwner != ib || src.vertexCapacity != vc || src.indexCapacity != ic ||
            src.writtenVertices != usedV || src.writtenIndices != usedI) return false;
        BYTE* const legacyV = vertexCursor;
        BYTE* const legacyI = indexCursor;
        BYTE* const firstV = src.vertices.data() + usedV * 12;
        BYTE* const firstI = src.indices.data() + usedI * 2;
        vertexCursor = firstV;
        indexCursor = firstI;
        append();
        const auto verticesAdded = vertexCursor - firstV;
        const auto indicesAdded = indexCursor - firstI;
        std::memcpy(legacyV, firstV, verticesAdded);
        std::memcpy(legacyI, firstI, indicesAdded);
        vertexCursor = legacyV + verticesAdded;
        indexCursor = legacyI + indicesAdded;
        src.writtenVertices = usedV;
        src.writtenIndices = usedI;
        return true;
    }

    static void Upload(const Mesh& mesh, GeometrySize size, void* destination) {
        Com<EngineGeometry> source;
        Find(mesh.vertices, source);
        auto* indicesAt = static_cast<BYTE*>(destination) + size.vertices;
        if (source.Get() && source->indexOwner == mesh.indices && source->writtenVertices == mesh.vertexCount &&
            source->writtenIndices == mesh.indexCount) {
            std::memcpy(destination, source->vertices.data(), size.vertices);
            std::memcpy(indicesAt, source->indices.data(), size.indices);
            return;
        }
        ValidateMesh(mesh, size);
        ReadMeshBuffer(mesh.vertices, destination, size.vertices);
        ReadMeshBuffer(mesh.indices, indicesAt, size.indices);
    }
};

inline bool SupportsLayer(const State& state, const D3DSURFACE_DESC& color, const D3DSURFACE_DESC& depth) {
    // With writes enabled and a near-depth comparison, the nearest covered
    // sample in this batch also wins against the depth already in the scene.
    // A read-only marker shades every passing fragment the same way. Its
    // closest sample is also sufficient and the merge keeps existing depth.
    return (state.depthWrite || state.marker) && (state.compare == D3D12_COMPARISON_FUNC_LESS ||
           state.compare == D3D12_COMPARISON_FUNC_LESS_EQUAL) && color.MultiSampleType == D3DMULTISAMPLE_NONE &&
           depth.MultiSampleType == D3DMULTISAMPLE_NONE && color.Width == depth.Width && color.Height == depth.Height;
}

inline INT IntegerDepthBias(const State& state, DXGI_FORMAT depth) {
    // Match 9On12's conversion for normalized fixed-point depth buffers.
    return static_cast<INT>(state.depthBias * (depth == DXGI_FORMAT_D16_UNORM ? 65536.f : 16777216.f));
}

} // namespace scene_shadow
