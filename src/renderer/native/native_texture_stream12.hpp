#pragma once

#include "../movies/movie_d3d.hpp"
#include <map>
#include <deque>
#include <memory>
#include <mutex>
#include <vector>

namespace native_scene {
// The engine supplies unpadded mip data after sector/pack relocation. CPU
// records keep their game identity while this stream owns the GPU resources.
struct EngineTextureData {
    const void* owner;
    UINT hash, encoding, width, height, levels, bytes, baseBytes;
    const BYTE* pixels;
    const UINT* palette;
    UINT paletteBytes;
};

class TextureStream12 {
    template<class T> using Com=movie_pass::Com<T>;
    struct Image {
        Com<ID3D12Resource> texture;
        Com<ID3D12DescriptorHeap> view;
        std::vector<BYTE> baseIndices;
        std::array<UINT,256> palette{};
    };
    struct BaseEdit {
        std::shared_ptr<Image> image;
        D3D12_PLACED_SUBRESOURCE_FOOTPRINT footprint{};
        UINT rows{}, rowBytes{};
        std::vector<BYTE> before, pixels;
    };
    std::map<const void*,BaseEdit> edits;
    struct Transfer {
        bool baseLevelEdit{};
        std::shared_ptr<Image> image;
        Com<ID3D12Resource> upload,geometry,readback;
        struct Rows { size_t offset, stride, width, height; };
        std::vector<Rows> compare;
        std::vector<BYTE> expected;
        void Verify() const {
            if (!readback.Get()) return;
            const BYTE* actual=nullptr;
            const D3D12_RANGE written{0,0};
            movie_pass::Require(readback->Map(0,nullptr,(void**)&actual),"Read native asset verification");
            bool match=true;
            size_t pos=0;
            for (const auto& r : compare) {
                for (size_t row=0;row<r.height && match;++row) {
                    match=r.width<=expected.size()-pos &&
                        std::memcmp(expected.data()+pos,actual+r.offset+row*r.stride,r.width)==0;
                    if (match) pos+=r.width;
                }
            }
            readback->Unmap(0,&written);
            if (!match || pos!=expected.size()) throw std::runtime_error("Native asset verification mismatch");
        }
    };
    ID3D12Device* device{};
    ID3D12CommandQueue* queue{};
    Com<ID3D12CommandAllocator> allocator;
    Com<ID3D12GraphicsCommandList> commands;
    Com<ID3D12Fence> fence;
    UINT64 serial{},uploadBytes{};
    bool validate{};
    size_t checkedImages{},checkedBaseEdits{},checkedMeshes{};
    std::mutex mutex;
    std::map<const void*,std::shared_ptr<Image>> resident;
    std::shared_ptr<Image> environment;
    std::deque<Transfer> pending;
    static DXGI_FORMAT Format(UINT encoding) {
        switch (encoding) {
        case 21: case 41: return DXGI_FORMAT_B8G8R8A8_UNORM;
        case 22: return DXGI_FORMAT_B8G8R8X8_UNORM;
        case 23: return DXGI_FORMAT_B5G6R5_UNORM;
        case 25: return DXGI_FORMAT_B5G5R5A1_UNORM;
        case 26: return DXGI_FORMAT_B4G4R4A4_UNORM;
        case 28: return DXGI_FORMAT_A8_UNORM;
        case 0x31545844: return DXGI_FORMAT_BC1_UNORM;
        case 0x32545844: case 0x33545844: return DXGI_FORMAT_BC2_UNORM;
        case 0x34545844: case 0x35545844: return DXGI_FORMAT_BC3_UNORM;
        default: throw std::runtime_error("Unsupported engine texture encoding");
        }
    }
    void Finish() {
        if (pending.empty()) return;
        movie_pass::Require(commands->Close(),"Close engine texture uploads");
        ID3D12CommandList* lists[]{commands.Get()};
        queue->ExecuteCommandLists(1,lists);
        movie_pass::Require(queue->Signal(fence.Get(),++serial),"Signal texture uploads");
        movie_pass::Require(fence->SetEventOnCompletion(serial,nullptr),"Retire texture uploads");
        movie_pass::Require(device->GetDeviceRemovedReason(),"Check texture upload device");
        for (const auto& transfer : pending) {
            transfer.Verify();
            if (transfer.readback.Get()) {
                if (transfer.baseLevelEdit) ++checkedBaseEdits;
                else if (transfer.image) ++checkedImages;
                else ++checkedMeshes;
            }
        }
        pending.clear();
        uploadBytes=0;
        movie_pass::Require(allocator->Reset(),"Reset engine texture allocator");
        movie_pass::Require(commands->Reset(allocator.Get(),nullptr),"Reset engine texture list");
    }
public:
    struct Sample {
        std::shared_ptr<const void> owner;
        D3D12_CPU_DESCRIPTOR_HANDLE descriptor;
    };
    Sample Acquire(const void* key) {
        std::lock_guard<std::mutex> guard(mutex);
        const auto found=resident.find(key);
        if (found==resident.end()) throw std::runtime_error("Requested front-end texture is not resident");
        return {found->second,found->second->view->GetCPUDescriptorHandleForHeapStart()};
    }
    bool Verifying() const { return validate; }
    BYTE* MapEngineBase(const void* key) {
        std::lock_guard<std::mutex> guard(mutex);
        const auto found=resident.find(key);
        if (found==resident.end() || edits.count(key)) throw std::runtime_error("Invalid vehicle texture map");
        auto& edit=edits[key];
        edit.image=found->second;
        const auto desc=edit.image->texture->GetDesc();
        UINT64 rowBytes=0,total=0;
        device->GetCopyableFootprints(&desc,0,1,0,&edit.footprint,&edit.rows,&rowBytes,&total);
        if (!rowBytes || !edit.rows || rowBytes>SIZE_MAX/edit.rows) throw std::runtime_error("Invalid vehicle texture footprint");
        edit.rowBytes=UINT(rowBytes);
        if (!edit.image->baseIndices.empty()) {
            edit.before=edit.image->baseIndices;
        } else {
            Com<ID3D12Resource> readback;
            movie_pass::CreateResource12(device,movie_pass::Buffer12(total),D3D12_HEAP_TYPE_READBACK,
                D3D12_RESOURCE_STATE_COPY_DEST,readback);
            auto* texture=edit.image->texture.Get();
            constexpr auto sampled=D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE|D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
            movie_pass::Transition12(commands.Get(),texture,sampled,D3D12_RESOURCE_STATE_COPY_SOURCE);
            D3D12_TEXTURE_COPY_LOCATION from{},to{};
            from.pResource=texture;
            from.Type=D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
            to.pResource=readback.Get();
            to.Type=D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
            to.PlacedFootprint=edit.footprint;
            commands->CopyTextureRegion(&to,0,0,0,&from,nullptr);
            movie_pass::Transition12(commands.Get(),texture,D3D12_RESOURCE_STATE_COPY_SOURCE,sampled);
            pending.emplace_back().image=edit.image;
            Finish();
            const BYTE* data=nullptr;
            movie_pass::Require(readback->Map(0,nullptr,(void**)&data),"Map native vehicle texture");
            edit.before.resize(size_t(rowBytes)*edit.rows);
            for (UINT i=0;i<edit.rows;++i)
                std::memcpy(edit.before.data()+i*rowBytes,data+i*edit.footprint.Footprint.RowPitch,size_t(rowBytes));
            const D3D12_RANGE noWrite{};
            readback->Unmap(0,&noWrite);
        }
        edit.pixels=edit.before;
        return edit.pixels.data();
    }
    void UnmapEngineBase(const void* key,const BYTE* pixels) {
        std::lock_guard<std::mutex> guard(mutex);
        const auto it=edits.find(key);
        if (it==edits.end() || it->second.pixels.data()!=pixels) throw std::runtime_error("Unpaired vehicle texture release");
        auto& edit=it->second;
        if (edit.before!=edit.pixels) {
            const size_t bytes=size_t(edit.footprint.Footprint.RowPitch)*edit.rows;
            auto& transfer=pending.emplace_back();
            transfer.image=edit.image;
            transfer.baseLevelEdit=true;
            movie_pass::CreateResource12(device,movie_pass::Buffer12(bytes),D3D12_HEAP_TYPE_UPLOAD,
                D3D12_RESOURCE_STATE_GENERIC_READ,transfer.upload);
            BYTE* out=nullptr;
            const D3D12_RANGE noRead{};
            movie_pass::Require(transfer.upload->Map(0,&noRead,(void**)&out),"Stage edited vehicle texture");
            const bool indexed=!edit.image->baseIndices.empty();
            if (indexed) edit.image->baseIndices=edit.pixels;
            if (validate) transfer.expected.resize(size_t(edit.rowBytes)*edit.rows);
            for (UINT i=0;i<edit.rows;++i) {
                auto* row=out+size_t(i)*edit.footprint.Footprint.RowPitch;
                if (indexed) {
                    for (UINT j=0;j<edit.rowBytes/4;++j)
                        reinterpret_cast<UINT*>(row)[j]=edit.image->palette[edit.pixels[size_t(i)*edit.rowBytes/4+j]];
                } else std::memcpy(row,edit.pixels.data()+size_t(i)*edit.rowBytes,edit.rowBytes);
                if (validate) std::memcpy(transfer.expected.data()+size_t(i)*edit.rowBytes,row,edit.rowBytes);
            }
            transfer.upload->Unmap(0,nullptr);
            auto* texture=edit.image->texture.Get();
            constexpr auto sampled=D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE|D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
            movie_pass::Transition12(commands.Get(),texture,sampled,D3D12_RESOURCE_STATE_COPY_DEST);
            D3D12_TEXTURE_COPY_LOCATION from{},to{};
            from.pResource=transfer.upload.Get(); from.Type=D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
            from.PlacedFootprint=edit.footprint;
            to.pResource=texture; to.Type=D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
            commands->CopyTextureRegion(&to,0,0,0,&from,nullptr);
            if (validate) {
                movie_pass::CreateResource12(device,movie_pass::Buffer12(bytes),D3D12_HEAP_TYPE_READBACK,
                    D3D12_RESOURCE_STATE_COPY_DEST,transfer.readback);
                movie_pass::Transition12(commands.Get(),texture,D3D12_RESOURCE_STATE_COPY_DEST,D3D12_RESOURCE_STATE_COPY_SOURCE);
                from.pResource=transfer.readback.Get();
                commands->CopyTextureRegion(&from,0,0,0,&to,nullptr);
                transfer.compare.push_back({0,edit.footprint.Footprint.RowPitch,edit.rowBytes,edit.rows});
            }
            movie_pass::Transition12(commands.Get(),texture,validate ? D3D12_RESOURCE_STATE_COPY_SOURCE : D3D12_RESOURCE_STATE_COPY_DEST,sampled);
            uploadBytes+=bytes;
        }
        edits.erase(it);
    }
    void BuildEnvironment(const std::array<const void*,6>& owners) {
        std::lock_guard<std::mutex> guard(mutex);
        Finish();
        std::array<std::shared_ptr<Image>,6> faces;
        for (size_t i=0;i<faces.size();++i) {
            const auto face=resident.find(owners[i]);
            if (face==resident.end()) throw std::runtime_error("Missing resident environment face");
            faces[i]=face->second;
        }
        auto desc=faces[0]->texture->GetDesc();
        if (desc.Width!=desc.Height) throw std::runtime_error("Environment faces must be square");
        for (const auto& face : faces) {
            const auto d=face->texture->GetDesc();
            if (d.Width!=desc.Width || d.Height!=desc.Height || d.Format!=desc.Format)
                throw std::runtime_error("Inconsistent authored environment faces");
        }
        desc.DepthOrArraySize=6; desc.MipLevels=1;
        auto next=std::make_shared<Image>();
        movie_pass::CreateResource12(device,desc,D3D12_HEAP_TYPE_DEFAULT,D3D12_RESOURCE_STATE_COPY_DEST,next->texture);
        D3D12_SHADER_RESOURCE_VIEW_DESC view{};
        view.Format=desc.Format; view.Shader4ComponentMapping=D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        view.ViewDimension=D3D12_SRV_DIMENSION_TEXTURECUBE; view.TextureCube.MipLevels=1;
        movie_pass::MakeHeap12(device,D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV,D3D12_DESCRIPTOR_HEAP_FLAG_NONE,next->view);
        device->CreateShaderResourceView(next->texture.Get(),&view,next->view->GetCPUDescriptorHandleForHeapStart());
        constexpr auto sampled=D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE|D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
        for (UINT i=0;i<faces.size();++i) {
            const auto face=faces[i]->texture.Get();
            movie_pass::Transition12(commands.Get(),face,sampled,D3D12_RESOURCE_STATE_COPY_SOURCE);
            D3D12_TEXTURE_COPY_LOCATION src{},dst{};
            src.pResource=face; src.Type=D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
            dst.pResource=next->texture.Get(); dst.Type=D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX; dst.SubresourceIndex=i;
            commands->CopyTextureRegion(&dst,0,0,0,&src,nullptr);
            movie_pass::Transition12(commands.Get(),face,D3D12_RESOURCE_STATE_COPY_SOURCE,sampled);
        }
        movie_pass::Transition12(commands.Get(),next->texture.Get(),D3D12_RESOURCE_STATE_COPY_DEST,sampled);
        pending.emplace_back().image=next;
        Finish();
        environment.swap(next);
    }
    void Open(ID3D12Device* gpu,ID3D12CommandQueue* graphics,bool check) {
        validate=check;
        device=gpu;
        queue=graphics;
        movie_pass::Require(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,__uuidof(ID3D12CommandAllocator),
            allocator.AsVoid()),"Create engine texture allocator");
        movie_pass::Require(device->CreateCommandList(0,D3D12_COMMAND_LIST_TYPE_DIRECT,allocator.Get(),nullptr,
            __uuidof(ID3D12GraphicsCommandList),commands.AsVoid()),"Create engine texture list");
        movie_pass::Require(device->CreateFence(0,D3D12_FENCE_FLAG_NONE,__uuidof(ID3D12Fence),fence.AsVoid()),"Create texture upload fence");
    }
    void Upload(const EngineTextureData& data,bool updateFrame=false) {
        std::lock_guard<std::mutex> guard(mutex);
        if (!data.owner || !data.pixels || !data.width || !data.height || !data.levels || data.levels>15)
            throw std::runtime_error("Invalid engine texture metadata");
        auto desc=movie_pass::Texture12({data.width,data.height},Format(data.encoding),D3D12_RESOURCE_FLAG_NONE);
        desc.MipLevels=static_cast<UINT16>(data.levels);
        std::array<D3D12_PLACED_SUBRESOURCE_FOOTPRINT,15> footprints{};
        std::array<UINT,15> rows{};
        std::array<UINT64,15> strides{};
        UINT64 total=0,sourceBytes=0;
        device->GetCopyableFootprints(&desc,0,data.levels,0,footprints.data(),rows.data(),strides.data(),&total);
        if (total==UINT64_MAX || !total) throw std::runtime_error("Unsupported engine texture footprint");
        const bool indexed=data.encoding==41;
        if (indexed && (!data.palette || data.paletteBytes<256*sizeof(UINT))) throw std::runtime_error("Missing texture palette");
        for (UINT level=0;level<data.levels;++level) {
            const auto size=rows[level]*(indexed ? strides[level]/4 : strides[level]);
            if (!level && size!=data.baseBytes) throw std::runtime_error("Unexpected engine texture base pitch");
            sourceBytes+=size;
        }
        if (sourceBytes>data.bytes) throw std::runtime_error("Truncated texture mip chain");
        if (uploadBytes+total>16*1024*1024 || pending.size()>=64) Finish();
        std::shared_ptr<Image> image;
        const auto previous=resident.find(data.owner);
        if (updateFrame && previous!=resident.end() && previous->second.use_count()==1) {
            const auto old=previous->second->texture->GetDesc();
            if (old.Width==desc.Width && old.Height==desc.Height && old.Format==desc.Format && old.MipLevels==desc.MipLevels)
                image=previous->second;
        }
        if (image) {
            movie_pass::Transition12(commands.Get(),image->texture.Get(),D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE |
                D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE,D3D12_RESOURCE_STATE_COPY_DEST);
        } else {
            image=std::make_shared<Image>();
            movie_pass::CreateResource12(device,desc,D3D12_HEAP_TYPE_DEFAULT,D3D12_RESOURCE_STATE_COPY_DEST,image->texture);
            movie_pass::MakeHeap12(device,D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV,D3D12_DESCRIPTOR_HEAP_FLAG_NONE,image->view);
            device->CreateShaderResourceView(image->texture.Get(),nullptr,image->view->GetCPUDescriptorHandleForHeapStart());
        }
        auto& transfer=pending.emplace_back();
        transfer.image=image;
        if (indexed) {
            image->baseIndices.assign(data.pixels,data.pixels+data.baseBytes);
            std::copy_n(data.palette,image->palette.size(),image->palette.begin());
        }
        if (validate) movie_pass::CreateResource12(device,movie_pass::Buffer12(total),D3D12_HEAP_TYPE_READBACK,
            D3D12_RESOURCE_STATE_COPY_DEST,transfer.readback);
        movie_pass::CreateResource12(device,movie_pass::Buffer12(total),D3D12_HEAP_TYPE_UPLOAD,D3D12_RESOURCE_STATE_GENERIC_READ,transfer.upload);
        BYTE* mapped=nullptr;
        const D3D12_RANGE noRead{0,0};
        movie_pass::Require(transfer.upload->Map(0,&noRead,reinterpret_cast<void**>(&mapped)),"Map engine mip upload");
        const BYTE* source=data.pixels;
        if (validate && !indexed) transfer.expected.assign(source,source+size_t(sourceBytes));
        if (validate && indexed) transfer.expected.resize(size_t(sourceBytes)*4);
        size_t paletteOffset=0;
        for (UINT level=0;level<data.levels;++level) {
            const auto bytes=static_cast<size_t>(strides[level]);
            auto* destination=mapped+static_cast<size_t>(footprints[level].Offset);
            for (UINT row=0;row<rows[level];++row) {
                if (indexed) {
                    auto* output=reinterpret_cast<UINT*>(validate ? transfer.expected.data()+paletteOffset : destination);
                    for (size_t col=0;col<bytes/4;++col) output[col]=data.palette[*source++];
                    if (validate) { std::memcpy(destination,output,bytes); paletteOffset+=bytes; }
                } else {
                    std::memcpy(destination,source,bytes);
                    source+=bytes;
                }
                destination+=footprints[level].Footprint.RowPitch;
            }
            D3D12_TEXTURE_COPY_LOCATION src{},dst{};
            src.pResource=transfer.upload.Get(); src.Type=D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
            src.PlacedFootprint=footprints[level];
            dst.pResource=image->texture.Get(); dst.Type=D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
            dst.SubresourceIndex=level;
            commands->CopyTextureRegion(&dst,0,0,0,&src,nullptr);
        }
        transfer.upload->Unmap(0,nullptr);
        if (validate) {
            movie_pass::Transition12(commands.Get(),image->texture.Get(),D3D12_RESOURCE_STATE_COPY_DEST,D3D12_RESOURCE_STATE_COPY_SOURCE);
            for (UINT level=0;level<data.levels;++level) {
                D3D12_TEXTURE_COPY_LOCATION src{},dst{};
                src.pResource=image->texture.Get(); src.Type=D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
                src.SubresourceIndex=level;
                dst.pResource=transfer.readback.Get(); dst.Type=D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
                dst.PlacedFootprint=footprints[level];
                commands->CopyTextureRegion(&dst,0,0,0,&src,nullptr);
                transfer.compare.push_back({size_t(footprints[level].Offset),footprints[level].Footprint.RowPitch,
                    size_t(strides[level]),rows[level]});
            }
        }
        movie_pass::Transition12(commands.Get(),image->texture.Get(),validate ? D3D12_RESOURCE_STATE_COPY_SOURCE : D3D12_RESOURCE_STATE_COPY_DEST,
            D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE|D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
        uploadBytes+=total;
        resident[data.owner]=std::move(image);
    }
    void Remove(const void* owner) {
        std::lock_guard<std::mutex> guard(mutex);
        if (edits.count(owner)) throw std::runtime_error("Removing a mapped vehicle texture");
        resident.erase(owner);
    }
    void QueueSolid(Com<ID3D12Resource>& upload,ID3D12Resource* destination,size_t bytes,std::vector<BYTE> reference) {
        std::lock_guard<std::mutex> guard(mutex);
        if (uploadBytes+bytes>16*1024*1024 || pending.size()>=64) Finish();
        auto& transfer=pending.emplace_back();
        transfer.upload.Swap(upload);
        Com<ID3D12Resource> keep(destination);
        transfer.geometry.Swap(keep);
        commands->CopyBufferRegion(destination,0,transfer.upload.Get(),0,bytes);
        if (validate) {
            movie_pass::CreateResource12(device,movie_pass::Buffer12(bytes),D3D12_HEAP_TYPE_READBACK,
                D3D12_RESOURCE_STATE_COPY_DEST,transfer.readback);
            movie_pass::Transition12(commands.Get(),destination,D3D12_RESOURCE_STATE_COPY_DEST,D3D12_RESOURCE_STATE_COPY_SOURCE);
            commands->CopyBufferRegion(transfer.readback.Get(),0,destination,0,bytes);
            transfer.compare.push_back({0,bytes,bytes,1});
            transfer.expected=std::move(reference);
        }
        movie_pass::Transition12(commands.Get(),destination,validate ? D3D12_RESOURCE_STATE_COPY_SOURCE : D3D12_RESOURCE_STATE_COPY_DEST,
            D3D12_RESOURCE_STATE_VERTEX_AND_CONSTANT_BUFFER|D3D12_RESOURCE_STATE_INDEX_BUFFER);
        uploadBytes+=bytes;
    }
    size_t Flush(FILE* log) {
        std::lock_guard<std::mutex> guard(mutex);
        Finish();
        if (validate && log) std::fprintf(log,"Asset readback: %zu texture uploads with all mips, %zu edited base levels, %zu indexed meshes matched\n",
            checkedImages,checkedBaseEdits,checkedMeshes);
        return resident.size();
    }
};
} // namespace native_scene
