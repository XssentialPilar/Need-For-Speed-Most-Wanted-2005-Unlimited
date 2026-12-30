#pragma once

#include "../movies/movie_d3d.hpp"
#include <array>

namespace native_scene {
struct EngineCameraSurface {
    UINT slot, view;
    UINT legacyColor, legacyDepth;
    UINT active, width, height;
};
static_assert(sizeof(EngineCameraSurface)==28);
using EngineCameraSurfaces=std::array<EngineCameraSurface,11>;

class CameraTargets12 {
    template<class T> using Com=movie_pass::Com<T>;
    struct Target {
        Com<ID3D12Resource> color,depth;
    };
    // Road reflection, mirror, shadow map and the vehicle environment cube.
    std::array<Target,4> targets;
    Com<ID3D12DescriptorHeap> rtvs,dsvs,srvs;
    UINT rtvStep{}, dsvStep{}, srvStep{};
    static D3D12_CPU_DESCRIPTOR_HANDLE At(ID3D12DescriptorHeap* heap,UINT step,UINT index) {
        auto result=heap->GetCPUDescriptorHandleForHeapStart();
        result.ptr+=SIZE_T(index)*step;
        return result;
    }
    static void Allocate(ID3D12Device* device, D3D12_RESOURCE_DESC desc, D3D12_RESOURCE_STATES state,
                         const D3D12_CLEAR_VALUE& clear, Com<ID3D12Resource>& resource) {
        D3D12_HEAP_PROPERTIES heap{};
        heap.Type=D3D12_HEAP_TYPE_DEFAULT;
        heap.CreationNodeMask=heap.VisibleNodeMask=1;
        movie_pass::Require(device->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&desc,state,&clear,
            __uuidof(ID3D12Resource),resource.AsVoid()),"Allocate camera texture");
    }
public:
    static constexpr std::array<UINT,4> firstSlots{1,3,4,5};
    void Create(ID3D12Device* device,const EngineCameraSurfaces& views,unsigned shadowFamily,ID3D12Resource* mainDepth) {
        using namespace movie_pass;
        for (size_t i=0;i<views.size();++i) {
            const auto& v=views[i];
            if (v.slot!=i || !v.active || !v.width || !v.height || v.legacyColor || v.legacyDepth)
                throw std::runtime_error("Invalid native camera description");
            if (i>=5 && (v.width!=v.height || v.width!=views[5].width))
                throw std::runtime_error("Inconsistent environment cube dimensions");
        }
        MakeHeap12(device,D3D12_DESCRIPTOR_HEAP_TYPE_RTV,D3D12_DESCRIPTOR_HEAP_FLAG_NONE,rtvs,11);
        MakeHeap12(device,D3D12_DESCRIPTOR_HEAP_TYPE_DSV,D3D12_DESCRIPTOR_HEAP_FLAG_NONE,dsvs,11);
        MakeHeap12(device,D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV,D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE,srvs,9);
        rtvStep=device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
        dsvStep=device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_DSV);
        srvStep=device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
        D3D12_SHADER_RESOURCE_VIEW_DESC main{};
        main.Shader4ComponentMapping=D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        main.Format=DXGI_FORMAT_R32_FLOAT;
        main.ViewDimension=D3D12_SRV_DIMENSION_TEXTURE2D;
        main.Texture2D.MipLevels=1;
        device->CreateShaderResourceView(mainDepth,&main,At(srvs.Get(),srvStep,8));
        for (UINT group=0;group<targets.size();++group) {
            const UINT slot=firstSlots[group];
            const auto& v=views[slot];
            const bool cube=slot==5;
            const UINT faces=cube ? 6 : 1;
            const bool shadow24=slot==4 && shadowFamily==1;
            auto desc=Texture12({v.width,v.height},DXGI_FORMAT_B8G8R8A8_UNORM,D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET);
            desc.DepthOrArraySize=static_cast<UINT16>(faces);
            auto& target=targets[group];
            D3D12_CLEAR_VALUE clear{};
            clear.Format=desc.Format;
            Allocate(device,desc,D3D12_RESOURCE_STATE_RENDER_TARGET,clear,target.color);
            D3D12_SHADER_RESOURCE_VIEW_DESC srv{};
            srv.Format=desc.Format;
            srv.Shader4ComponentMapping=D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
            srv.ViewDimension=cube ? D3D12_SRV_DIMENSION_TEXTURECUBE : D3D12_SRV_DIMENSION_TEXTURE2D;
            if (cube) srv.TextureCube.MipLevels=1;
            else srv.Texture2D.MipLevels=1;
            device->CreateShaderResourceView(target.color.Get(),&srv,At(srvs.Get(),srvStep,group*2));
            desc.Format=shadow24 ? DXGI_FORMAT_R24G8_TYPELESS : DXGI_FORMAT_R16_TYPELESS;
            desc.Flags=D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL;
            clear.Format=shadow24 ? DXGI_FORMAT_D24_UNORM_S8_UINT : DXGI_FORMAT_D16_UNORM;
            clear.DepthStencil.Depth=1.f;
            clear.DepthStencil.Stencil=0;
            Allocate(device,desc,D3D12_RESOURCE_STATE_DEPTH_WRITE,clear,target.depth);
            srv.Format=shadow24 ? DXGI_FORMAT_R24_UNORM_X8_TYPELESS : DXGI_FORMAT_R16_UNORM;
            device->CreateShaderResourceView(target.depth.Get(),&srv,At(srvs.Get(),srvStep,group*2+1));
            for (UINT face=0;face<faces;++face) {
                D3D12_RENDER_TARGET_VIEW_DESC rtv{};
                rtv.Format=DXGI_FORMAT_B8G8R8A8_UNORM;
                rtv.ViewDimension=cube ? D3D12_RTV_DIMENSION_TEXTURE2DARRAY : D3D12_RTV_DIMENSION_TEXTURE2D;
                D3D12_DEPTH_STENCIL_VIEW_DESC dsv{};
                dsv.Format=clear.Format;
                dsv.ViewDimension=cube ? D3D12_DSV_DIMENSION_TEXTURE2DARRAY : D3D12_DSV_DIMENSION_TEXTURE2D;
                if (cube) {
                    rtv.Texture2DArray.FirstArraySlice=dsv.Texture2DArray.FirstArraySlice=face;
                    rtv.Texture2DArray.ArraySize=dsv.Texture2DArray.ArraySize=1;
                }
                device->CreateRenderTargetView(target.color.Get(),&rtv,At(rtvs.Get(),rtvStep,slot+face));
                device->CreateDepthStencilView(target.depth.Get(),&dsv,At(dsvs.Get(),dsvStep,slot+face));
            }
        }
    }

    static D3D12_TEXTURE_COPY_LOCATION Pixel(ID3D12Resource* buffer,UINT slot) {
        D3D12_TEXTURE_COPY_LOCATION location{};
        location.pResource=buffer;
        location.Type=D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
        location.PlacedFootprint.Offset=UINT64(slot)*D3D12_TEXTURE_DATA_PLACEMENT_ALIGNMENT;
        location.PlacedFootprint.Footprint={DXGI_FORMAT_B8G8R8A8_UNORM,1,1,1,D3D12_TEXTURE_DATA_PITCH_ALIGNMENT};
        return location;
    }
    // Stamp a texel after each clear. Reading all stamps together catches
    // aliased faces and a later camera clearing a previous camera's result.
    void Initialize(ID3D12GraphicsCommandList* list,ID3D12Resource* probe,ID3D12Resource* stamps) const {
        for (UINT group=0;group<targets.size();++group) {
            auto& target=targets[group];
            const UINT base=firstSlots[group], count=base==5 ? 6 : 1;
            for (UINT face=0;face<count;++face) {
                const UINT slot=base+face;
                const float value[4]{};
                list->ClearRenderTargetView(At(rtvs.Get(),rtvStep,slot),value,0,nullptr);
                list->ClearDepthStencilView(At(dsvs.Get(),dsvStep,slot),D3D12_CLEAR_FLAG_DEPTH,1.f,0,0,nullptr);
                if (probe) {
                    movie_pass::Transition12(list,target.color.Get(),D3D12_RESOURCE_STATE_RENDER_TARGET,D3D12_RESOURCE_STATE_COPY_DEST);
                    D3D12_TEXTURE_COPY_LOCATION dst{};
                    dst.pResource=target.color.Get(); dst.Type=D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
                    dst.SubresourceIndex=face;
                    const auto src=Pixel(stamps,slot);
                    list->CopyTextureRegion(&dst,0,0,0,&src,nullptr);
                    movie_pass::Transition12(list,target.color.Get(),D3D12_RESOURCE_STATE_COPY_DEST,D3D12_RESOURCE_STATE_RENDER_TARGET);
                }
            }
            if (probe) {
                movie_pass::Transition12(list,target.color.Get(),D3D12_RESOURCE_STATE_RENDER_TARGET,D3D12_RESOURCE_STATE_COPY_SOURCE);
                for (UINT face=0;face<count;++face) {
                    D3D12_TEXTURE_COPY_LOCATION src{};
                    src.pResource=target.color.Get(); src.Type=D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
                    src.SubresourceIndex=face;
                    const auto dst=Pixel(probe,base+face);
                    const D3D12_BOX texel{0,0,0,1,1,1};
                    list->CopyTextureRegion(&dst,0,0,0,&src,&texel);
                }
                movie_pass::Transition12(list,target.color.Get(),D3D12_RESOURCE_STATE_COPY_SOURCE,D3D12_RESOURCE_STATE_RENDER_TARGET);
                const float black[4]{};
                for (UINT face=0;face<count;++face) list->ClearRenderTargetView(At(rtvs.Get(),rtvStep,base+face),black,0,nullptr);
            }
        }
    }
    static void CheckProbe(ID3D12Resource* probe) {
        BYTE* bytes=nullptr;
        const D3D12_RANGE read{0,11*D3D12_TEXTURE_DATA_PLACEMENT_ALIGNMENT};
        movie_pass::Require(probe->Map(0,&read,reinterpret_cast<void**>(&bytes)),"Read camera clear probes");
        bool valid=true;
        for (UINT slot=1;slot<=10;++slot) if (slot!=2) {
            valid &= bytes[D3D12_TEXTURE_DATA_PLACEMENT_ALIGNMENT*slot+2]==slot;
        }
        const D3D12_RANGE noWrite{0,0};
        probe->Unmap(0,&noWrite);
        if (!valid) throw std::runtime_error("Camera target readback mismatch");
    }
};
} // namespace native_scene
