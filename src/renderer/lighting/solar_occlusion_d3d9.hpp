#pragma once
#include <d3d9.h>
#include "../movies/movie_d3d.hpp"
#include "solar_occlusion.hpp"
#include <cstring>

namespace solar_occlusion {

class DepthCasters9 {
public:
    void Reset() { vertices.Reset(); indices.Reset(); }
    unsigned DrawCalls() const { return submissions; }

    // Draw within the engine's active shadow-map pass. The shader,
    // declaration, index buffer, depth state and render targets remain intact.
    unsigned Draw(IDirect3DDevice9* device, const Geometry& scene, Point eye, const float* transform,
                  float radius = 185.f, const VisibleReceivers* visible = nullptr) {
        submissions=0;
        if (!Prepare(device,scene)) return 0;
        ranges.clear();
        unsigned submitted=0;
        const auto* depth = transform+8;
        for (const auto& group : scene.groups) {
            if (AreaDistanceSquared(group,eye) > radius*radius ||
                (visible && !visible->MayReceiveFrom(group)) || !InShadowFrustum(group,transform)) continue;
            const float closest = depth[0]*(depth[0]<0 ? group.upper.x : group.lower.x) +
                                  depth[1]*(depth[1]<0 ? group.upper.y : group.lower.y) +
                                  depth[2]*(depth[2]<0 ? group.upper.z : group.lower.z) + depth[3];
            if (!ranges.empty() && ranges.back().first+ranges.back().count==group.first) {
                ranges.back().count+=group.count;
                ranges.back().depth=std::min(ranges.back().depth,closest);
            } else {
                ranges.push_back({group.first,group.count,closest});
            }
            submitted+=group.count;
        }
        if (!submitted) return 0;
        const UINT firstVertex=ranges.front().first*3;
        const UINT endVertex=(ranges.back().first+ranges.back().count)*3;
        std::sort(ranges.begin(),ranges.end(),[](const Range& a,const Range& b) { return a.depth<b.depth; });
        movie_pass::Com<IDirect3DVertexBuffer9> previous;
        UINT priorOffset{}, priorStride{};
        if (FAILED(device->GetStreamSource(0,previous.Put(),&priorOffset,&priorStride)) ||
            FAILED(device->SetStreamSource(0,vertices.Get(),0,sizeof(Point)))) return 0;
        unsigned drawn=0;
        if (ranges.size()>1 && DrawBatch(device,scene,submitted,firstVertex,endVertex-firstVertex)) {
            drawn=submitted;
            submissions=1;
        } else {
            for (const auto& range : ranges) {
                if (SUCCEEDED(device->DrawPrimitive(D3DPT_TRIANGLELIST,range.first*3,range.count))) {
                    drawn+=range.count;
                    ++submissions;
                }
            }
        }
        device->SetStreamSource(0,previous.Get(),priorOffset,priorStride);
        return drawn;
    }

private:
    struct Range { unsigned first,count; float depth; };

    bool DrawBatch(IDirect3DDevice9* device,const Geometry& scene,unsigned triangles,UINT first,UINT count) {
        if (!indices.Get() &&
            FAILED(device->CreateIndexBuffer(UINT(scene.triangles.size()*3*sizeof(DWORD)),
                D3DUSAGE_DYNAMIC|D3DUSAGE_WRITEONLY,D3DFMT_INDEX32,D3DPOOL_DEFAULT,indices.Put(),nullptr))) return false;
        movie_pass::Com<IDirect3DIndexBuffer9> previous;
        if (FAILED(device->GetIndices(previous.Put()))) return false;
        void* mapped{};
        if (FAILED(indices.Get()->Lock(0,UINT(triangles*3*sizeof(DWORD)),&mapped,D3DLOCK_DISCARD))) return false;
        auto* destination=static_cast<DWORD*>(mapped);
        for (const auto& range : ranges) {
            DWORD vertex=range.first*3;
            for (unsigned i=0;i<range.count*3;++i) *destination++=vertex++;
        }
        if (FAILED(indices.Get()->Unlock()) || FAILED(device->SetIndices(indices.Get()))) return false;
        const auto status=device->DrawIndexedPrimitive(D3DPT_TRIANGLELIST,0,first,count,0,triangles);
        device->SetIndices(previous.Get());
        return SUCCEEDED(status);
    }

    bool Prepare(IDirect3DDevice9* device, const Geometry& scene) {
        if (vertices.Get()) return true;
        try {
            ranges.reserve(scene.groups.size());
        } catch (const std::bad_alloc&) {
            return false;
        }
        const UINT size = UINT(scene.triangles.size() * sizeof(Triangle));
        movie_pass::Com<IDirect3DVertexBuffer9> candidate;
        if (!size || FAILED(device->CreateVertexBuffer(size,D3DUSAGE_WRITEONLY,0,D3DPOOL_DEFAULT,candidate.Put(),nullptr)))
            return false;
        void* mapped{};
        if (FAILED(candidate.Get()->Lock(0,size,&mapped,0))) return false;
        std::memcpy(mapped,scene.triangles.data(),size);
        if (FAILED(candidate.Get()->Unlock())) return false;
        vertices.Swap(candidate);
        return true;
    }

    movie_pass::Com<IDirect3DVertexBuffer9> vertices;
    movie_pass::Com<IDirect3DIndexBuffer9> indices;
    std::vector<Range> ranges;
    unsigned submissions{};
};

} // namespace solar_occlusion
