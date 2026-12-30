#pragma once

#include "scene_hud_d3d12.hpp"

namespace scene_movie {
using movie_pass::Com;
using movie_pass::Require;
#include "scene_movie_surface_shaders.inc"

inline DXGI_FORMAT FilmViewFormat(D3DFORMAT legacy, DXGI_FORMAT format, bool srgb) {
    const auto mapped = scene_hud::ColorFormat(legacy, format);
    if (!srgb) return mapped;
    switch (mapped) {
    case DXGI_FORMAT_B8G8R8A8_UNORM: return DXGI_FORMAT_B8G8R8A8_UNORM_SRGB;
    case DXGI_FORMAT_B8G8R8X8_UNORM: return DXGI_FORMAT_B8G8R8X8_UNORM_SRGB;
    case DXGI_FORMAT_R8G8B8A8_UNORM: return DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
    default: return DXGI_FORMAT_UNKNOWN;
    }
}

inline D3D12_SHADER_RESOURCE_VIEW_DESC FilmView(DXGI_FORMAT format, bool opaque) {
    D3D12_SHADER_RESOURCE_VIEW_DESC view{};
    view.Format = format;
    view.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
    view.Texture2D.MipLevels = 1;
    view.Shader4ComponentMapping = opaque ?
        D3D12_ENCODE_SHADER_4_COMPONENT_MAPPING(D3D12_SHADER_COMPONENT_MAPPING_FROM_MEMORY_COMPONENT_0,
           D3D12_SHADER_COMPONENT_MAPPING_FROM_MEMORY_COMPONENT_1, D3D12_SHADER_COMPONENT_MAPPING_FROM_MEMORY_COMPONENT_2,
           D3D12_SHADER_COMPONENT_MAPPING_FORCE_VALUE_1) : D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    return view;
}

struct FilmHandle {
    HANDLE value{};
    ~FilmHandle() { if (value) CloseHandle(value); }
};

// One relay per peer device. The DXVA2 texture stays GPU-resident; the relay
// copies it to an importable RGBA texture and exchanges fences with the peer.
class FilmRelay {
    struct Slot {
        Com<ID3D12CommandAllocator> allocator;
        Com<ID3D12GraphicsCommandList> copy;
        Com<ID3D12DescriptorHeap> src, rtv;
        Com<ID3D12Resource> color, original;
        Com<ID3D12Fence> reader;
        UINT64 written{}, consumed{}, frame{};
    };
public:
    explicit FilmRelay(ID3D12Device* owner) : device(owner) {
        Require(device->CreateFence(0, D3D12_FENCE_FLAG_SHARED, __uuidof(ID3D12Fence), ready.AsVoid()),
                "Create film source fence");
        Require(device->CreateRootSignature(0, MovieTransferRoot, sizeof MovieTransferRoot, __uuidof(ID3D12RootSignature),
                                            root.AsVoid()), "Create film source signature");
        D3D12_GRAPHICS_PIPELINE_STATE_DESC ps{};
        ps.pRootSignature = root.Get();
        ps.VS = {MovieTransferVertex, sizeof MovieTransferVertex};
        ps.PS = {MovieTransferPixel, sizeof MovieTransferPixel};
        ps.BlendState.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
        ps.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
        ps.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
        ps.RasterizerState.DepthClipEnable = TRUE;
        ps.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_ALWAYS;
        ps.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        ps.NumRenderTargets = ps.SampleDesc.Count = 1;
        ps.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM;
        ps.SampleMask = ~0u;
        Require(device->CreateGraphicsPipelineState(&ps, __uuidof(ID3D12PipelineState), pipeline.AsVoid()),
                "Create GPU film texture transfer");
        for (auto& slot : slots) {
            Require(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, __uuidof(ID3D12CommandAllocator),
                                                   slot.allocator.AsVoid()), "Create film transfer allocator");
            Require(device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, slot.allocator.Get(), nullptr,
                         __uuidof(ID3D12GraphicsCommandList), slot.copy.AsVoid()), "Create film transfer commands");
            Require(slot.copy->Close(), "Close initial film transfer commands");
            movie_pass::MakeHeap12(device, D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE, slot.src);
            movie_pass::MakeHeap12(device, D3D12_DESCRIPTOR_HEAP_TYPE_RTV, D3D12_DESCRIPTOR_HEAP_FLAG_NONE, slot.rtv);
        }
    }

    ~FilmRelay() {
        if (serial) scene_hud::WaitForFence(ready.Get(), serial, 5000);
        for (const auto& slot : slots)
            if (slot.reader.Get()) scene_hud::WaitForFence(slot.reader.Get(), slot.consumed, 5000);
    }
    ID3D12Fence* ReadyFence() const { return ready.Get(); }
    UINT64 ReadyValue(unsigned index) const { return slots[index].written; }
    UINT64 ReaderValue(unsigned index) const { return slots[index].consumed; }
    UINT64 CopyCount() const { return serial; }

    void TrackReader(unsigned index, ID3D12Fence* fence, UINT64 value) {
        Com<ID3D12Fence> keep(fence);
        slots[index].reader.Swap(keep);
        slots[index].consumed = value;
    }

    ID3D12Resource* Copy(scene_hud::Interop* interop, ID3D12CommandQueue* queue, unsigned& index,
                         IDirect3DSurface9* surface, UINT64 frame) {
        if (frame) {
            for (unsigned existing=0;existing<slots.size();++existing) {
                const auto& cached=slots[existing];
                if (cached.frame==frame && cached.color.Get()) {
                    index=existing;
                    return cached.color.Get();
                }
            }
        }
        auto& slot = slots[index];
        if ((slot.written && !scene_hud::WaitForFence(ready.Get(), slot.written, 12)) ||
            (slot.reader.Get() && !scene_hud::WaitForFence(slot.reader.Get(), slot.consumed, 12)))
            throw std::runtime_error("Film source transfer slots are busy");
        slot.frame = 0;
        D3DSURFACE_DESC legacy{};
        Require(surface->GetDesc(&legacy), "Read decoded film surface");
        scene_hud::TargetLease sample(interop, surface, queue);
        const auto src = sample.resource->GetDesc();
        const auto format = FilmViewFormat(legacy.Format, src.Format, false);
        if (format == DXGI_FORMAT_UNKNOWN || src.Dimension != D3D12_RESOURCE_DIMENSION_TEXTURE2D ||
            src.SampleDesc.Count != 1 || src.MipLevels != 1 || src.DepthOrArraySize != 1 ||
            src.Width != legacy.Width || src.Height != legacy.Height ||
            (src.Flags & D3D12_RESOURCE_FLAG_DENY_SHADER_RESOURCE)) throw std::runtime_error("Unsupported decoded film texture");
        PrepareColor(slot, legacy.Width, legacy.Height);
        const auto source = FilmView(format, true);
        device->CreateShaderResourceView(sample.resource.Get(), &source, slot.src->GetCPUDescriptorHandleForHeapStart());
        Require(slot.allocator->Reset(), "Reset film transfer allocator");
        Require(slot.copy->Reset(slot.allocator.Get(), pipeline.Get()), "Reset film transfer commands");
        auto* cmd = slot.copy.Get();
        movie_pass::Transition12(cmd, sample.resource.Get(), D3D12_RESOURCE_STATE_COMMON, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        movie_pass::Transition12(cmd, slot.color.Get(), D3D12_RESOURCE_STATE_COMMON, D3D12_RESOURCE_STATE_RENDER_TARGET);
        const D3D12_VIEWPORT vp{0, 0, float(legacy.Width), float(legacy.Height), 0, 1};
        const D3D12_RECT rect{0, 0, LONG(legacy.Width), LONG(legacy.Height)};
        const auto output = slot.rtv->GetCPUDescriptorHandleForHeapStart();
        cmd->SetGraphicsRootSignature(root.Get());
        auto* table = slot.src.Get();
        cmd->SetDescriptorHeaps(1, &table);
        cmd->SetGraphicsRootDescriptorTable(0, table->GetGPUDescriptorHandleForHeapStart());
        cmd->RSSetViewports(1, &vp);
        cmd->RSSetScissorRects(1, &rect);
        cmd->OMSetRenderTargets(1, &output, FALSE, nullptr);
        cmd->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        cmd->DrawInstanced(3, 1, 0, 0);
        movie_pass::Transition12(cmd, slot.color.Get(), D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_COMMON);
        movie_pass::Transition12(cmd, sample.resource.Get(), D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_COMMON);
        Require(cmd->Close(), "Close film source transfer");
        Com<ID3D12Resource> retain(sample.resource.Get());
        slot.original.Swap(retain);
        ID3D12CommandList* list = cmd;
        queue->ExecuteCommandLists(1, &list);
        const auto next = serial + 1;
        Require(queue->Signal(ready.Get(), next), "Signal GPU film source");
        slot.written = serial = next;
        if (FAILED(sample.Return(next, ready.Get()))) {
            if (!scene_hud::WaitForFence(ready.Get(), next, 5000)) throw std::runtime_error("Film source fence did not complete");
            Require(sample.RetryCompleted(), "Return decoded film source");
        }
        slot.frame = frame;
        return slot.color.Get();
    }

private:
    void PrepareColor(Slot& slot, UINT width, UINT height) {
        if (slot.color.Get()) {
            const auto current = slot.color->GetDesc();
            if (current.Width == width && current.Height == height) return;
        }
        D3D12_RESOURCE_DESC desc{};
        desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
        desc.Width = width;
        desc.Height = height;
        desc.MipLevels = desc.DepthOrArraySize = desc.SampleDesc.Count = 1;
        desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        desc.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
        const D3D12_HEAP_PROPERTIES heap{D3D12_HEAP_TYPE_DEFAULT, D3D12_CPU_PAGE_PROPERTY_UNKNOWN, D3D12_MEMORY_POOL_UNKNOWN, 1, 1};
        Com<ID3D12Resource> next;
        Require(device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_SHARED, &desc, D3D12_RESOURCE_STATE_COMMON,
                    nullptr, __uuidof(ID3D12Resource), next.AsVoid()), "Allocate shared GPU film texture");
        device->CreateRenderTargetView(next.Get(), nullptr, slot.rtv->GetCPUDescriptorHandleForHeapStart());
        next.Swap(slot.color);
        slot.frame = 0;
    }

    ID3D12Device* device;
    Com<ID3D12RootSignature> root;
    Com<ID3D12PipelineState> pipeline;
    Com<ID3D12Fence> ready;
    std::array<Slot, 3> slots;
    UINT64 serial{};
};
} // namespace scene_movie
