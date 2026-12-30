#pragma once

#include "../movies/movie_d3d.hpp"
#include "native_texture_stream12.hpp"
#include <array>
#include <vector>

namespace native_scene {
struct GeometrySpan { const BYTE* bytes; UINT size,stride; };
struct MaterialGroup {
    UINT stream,effect,firstIndex,indexCount;
    std::array<BYTE,5> textureIndices;
};

class Solid12 {
    movie_pass::Com<ID3D12Resource> buffer;
public:
    D3D12_INDEX_BUFFER_VIEW indexView{};
    std::vector<D3D12_VERTEX_BUFFER_VIEW> vertexViews;
    std::vector<MaterialGroup> groups;

    void Upload(ID3D12Device* device,TextureStream12& uploads,const UINT16* indices,UINT count,const std::vector<GeometrySpan>& streams) {
        if (!indices || !count || streams.empty()) throw std::invalid_argument("Missing solid geometry");
        UINT64 total=UINT64(count)*sizeof(UINT16);
        if (total>UINT_MAX) throw std::invalid_argument("Oversize solid indices");
        for (const auto& span : streams) {
            if (!span.stride || !span.bytes || span.size<span.stride) throw std::invalid_argument("Invalid solid stream");
            total=((total+15)&~UINT64(15))+span.size;
        }
        for (const auto& group : groups) {
            if (group.firstIndex>count || group.indexCount>count-group.firstIndex) throw std::invalid_argument("Invalid solid index range");
            const auto& span=streams.at(group.stream);
            const auto limit=span.size/span.stride;
            for (UINT i=0;i<group.indexCount;++i) if (indices[group.firstIndex+i]>=limit)
                throw std::invalid_argument("Solid index exceeds its vertex stream");
        }
        if (total>SIZE_MAX) throw std::invalid_argument("Oversize solid geometry");
        movie_pass::Com<ID3D12Resource> staging;
        movie_pass::CreateResource12(device,movie_pass::Buffer12(total),D3D12_HEAP_TYPE_UPLOAD,
            D3D12_RESOURCE_STATE_GENERIC_READ,staging);
        movie_pass::CreateResource12(device,movie_pass::Buffer12(total),D3D12_HEAP_TYPE_DEFAULT,
            D3D12_RESOURCE_STATE_COMMON,buffer);
        const auto base=buffer->GetGPUVirtualAddress();
        indexView={base,count*UINT(sizeof(UINT16)),DXGI_FORMAT_R16_UINT};
        vertexViews.reserve(streams.size());
        BYTE* mapped=nullptr;
        const D3D12_RANGE noRead{0,0};
        movie_pass::Require(staging->Map(0,&noRead,reinterpret_cast<void**>(&mapped)),"Map solid geometry");
        std::vector<BYTE> reference(uploads.Verifying() ? size_t(total) : 0);
        BYTE* assembled=reference.empty() ? mapped : reference.data();
        size_t offset=indexView.SizeInBytes;
        std::memcpy(assembled,indices,offset);
        for (const auto& span : streams) {
            const auto aligned=(offset+15)&~size_t(15);
            std::memset(assembled+offset,0,aligned-offset);
            offset=aligned;
            std::memcpy(assembled+offset,span.bytes,span.size);
            vertexViews.push_back({base+offset,span.size,span.stride});
            offset+=span.size;
        }
        if (!reference.empty()) std::memcpy(mapped,reference.data(),reference.size());
        staging->Unmap(0,nullptr);
        uploads.QueueSolid(staging,buffer.Get(),size_t(total),std::move(reference));
    }
};
} // namespace native_scene
