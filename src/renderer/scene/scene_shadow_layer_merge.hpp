#pragma once

#include "scene_shadow_d3d11.hpp"
#if __has_include(<vulkan/vulkan.h>)
#include "scene_shadow_vulkan.hpp"
#define UNLIMITED_VULKAN_SHADOW_LAYER
#endif

namespace scene_shadow {

class LayerPass {
    struct Frame {
        Com<ID3D12Resource> color, depth;
        Com<ID3D12DescriptorHeap> textures, dsv;
        Com<ID3D12PipelineState> pipeline;
        D3D12_GRAPHICS_PIPELINE_STATE_DESC key{};
    };
public:
    LayerPass(ID3D12Device* owner, unsigned api) : submission(owner), api(api) {
        Require(owner->CreateFence(0, D3D12_FENCE_FLAG_SHARED, __uuidof(ID3D12Fence), fence.AsVoid()), "Create shadow layer timeline");
        if (api == 11) d3d11 = std::make_unique<Draw11>(owner, fence.Get());
#ifdef UNLIMITED_VULKAN_SHADOW_LAYER
        else if (api == 13) vulkan = std::make_unique<DrawVk>(owner, fence.Get());
#endif
        else throw std::invalid_argument("Unsupported shadow rendering API");
        Require(owner->CreateRootSignature(0, ShadowLayerRoot, sizeof ShadowLayerRoot, __uuidof(ID3D12RootSignature),
                                           root.AsVoid()), "Create shadow merge signature");
        const D3D12_DESCRIPTOR_HEAP_DESC table{D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, 2, D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE, 0};
        for (auto& frame : frames) {
            Require(owner->CreateDescriptorHeap(&table, __uuidof(ID3D12DescriptorHeap), frame.textures.AsVoid()), "Allocate shadow layer views");
            movie_pass::MakeHeap12(owner, D3D12_DESCRIPTOR_HEAP_TYPE_DSV, D3D12_DESCRIPTOR_HEAP_FLAG_NONE, frame.dsv);
        }
    }

    ~LayerPass() {
        submission.Drain();
        if (serial) scene_hud::WaitForFence(fence.Get(), serial, 2000);
    }
    ID3D12Device* Device() const { return submission.Device(); }
    unsigned Api() const { return api; }

    bool Draw(scene_hud::Interop* interop, IDirect3DSurface9* color, const D3DSURFACE_DESC& colorDesc,
              IDirect3DSurface9* depth, const D3DSURFACE_DESC& depthDesc, const State& state,
              const std::vector<Mesh>& meshes, bool& executed) {
        if (!SupportsLayer(state, colorDesc, depthDesc)) return false;
        scene_hud::TargetLease lease(interop, depth, submission.Queue());
        const auto desc = lease.resource->GetDesc();
        const auto format = DepthFormat(depthDesc.Format, desc.Format);
        if (format == DXGI_FORMAT_UNKNOWN || desc.Dimension != D3D12_RESOURCE_DIMENSION_TEXTURE2D ||
            desc.DepthOrArraySize != 1 || desc.MipLevels != 1 || desc.Width != colorDesc.Width ||
            desc.Height != colorDesc.Height || desc.SampleDesc.Count != 1 || !(desc.Flags & D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL))
            return false;
        return submission.DrawSurface(interop, color, colorDesc,
            [&](unsigned i, ID3D12GraphicsCommandList* cmd, DXGI_FORMAT colorFormat, DXGI_SAMPLE_DESC samples,
                D3D12_CPU_DESCRIPTOR_HANDLE rtv, ID3D12Resource*) {
                if (samples.Count != 1) throw std::invalid_argument("Multisampled shadow layer target");
                auto& frame = frames[i];
                PrepareTargets(frame, colorDesc.Width, colorDesc.Height);
                PreparePipeline(frame, colorFormat, format, state);
                const auto mark = serial + 1;
                if (d3d11) d3d11->Draw(i, frame.color.Get(), frame.depth.Get(), format, state, meshes, mark);
#ifdef UNLIMITED_VULKAN_SHADOW_LAYER
                else vulkan->Draw(i, frame.color.Get(), frame.depth.Get(), format, state, meshes, mark);
#endif
                serial = mark;
                Require(submission.Queue()->Wait(fence.Get(), serial), "Wait for rasterized shadow layer");
                Record(frame, cmd, lease.resource.Get(), format, rtv, colorDesc.Width, colorDesc.Height, state.clip);
            }, &lease, &executed, 12);
    }

private:
    void PrepareTargets(Frame& frame, UINT width, UINT height) {
        if (frame.color.Get() && frame.depth.Get()) {
            const auto current = frame.color->GetDesc();
            if (current.Width == width && current.Height == height) return;
        }
        D3D12_RESOURCE_DESC desc{};
        desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
        desc.Width = width;
        desc.Height = height;
        desc.DepthOrArraySize = desc.MipLevels = desc.SampleDesc.Count = 1;
        desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        desc.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
        const D3D12_HEAP_PROPERTIES heap{D3D12_HEAP_TYPE_DEFAULT,D3D12_CPU_PAGE_PROPERTY_UNKNOWN,D3D12_MEMORY_POOL_UNKNOWN,1,1};
        auto handle = frame.textures->GetCPUDescriptorHandleForHeapStart();
        Com<ID3D12Resource> color, depth;
        for (auto* surface : {&color, &depth}) {
            Require(Device()->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_SHARED, &desc, D3D12_RESOURCE_STATE_COMMON,
                        nullptr, __uuidof(ID3D12Resource), surface->AsVoid()), "Allocate shared shadow layer");
            Device()->CreateShaderResourceView(surface->Get(), nullptr, handle);
            handle.ptr += Device()->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
        }
        frame.color.Swap(color);
        frame.depth.Swap(depth);
    }

    void PreparePipeline(Frame& frame, DXGI_FORMAT color, DXGI_FORMAT depth, const State& state) {
        D3D12_GRAPHICS_PIPELINE_STATE_DESC desc{};
        desc.pRootSignature = root.Get();
        desc.VS = {ShadowLayerVertex, sizeof ShadowLayerVertex};
        desc.PS = {ShadowMergeLayer, sizeof ShadowMergeLayer};
        desc.BlendState.RenderTarget[0].RenderTargetWriteMask = UINT8(state.mask);
        desc.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
        desc.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
        desc.RasterizerState.DepthClipEnable = TRUE;
        desc.DepthStencilState.DepthEnable = TRUE;
        desc.DepthStencilState.DepthWriteMask = state.depthWrite ? D3D12_DEPTH_WRITE_MASK_ALL : D3D12_DEPTH_WRITE_MASK_ZERO;
        desc.DepthStencilState.DepthFunc = state.compare;
        desc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        desc.NumRenderTargets = 1;
        desc.RTVFormats[0] = color;
        desc.DSVFormat = depth;
        desc.SampleDesc.Count = 1;
        desc.SampleMask = state.sampleMask;
        if (frame.pipeline.Get() && !std::memcmp(&frame.key, &desc, sizeof desc)) return;
        Require(Device()->CreateGraphicsPipelineState(&desc, __uuidof(ID3D12PipelineState), frame.pipeline.AsVoid()),
                "Create native shadow merge pipeline");
        frame.key = desc;
    }

    void Record(Frame& frame, ID3D12GraphicsCommandList* cmd, ID3D12Resource* depth, DXGI_FORMAT format,
                D3D12_CPU_DESCRIPTOR_HANDLE rtv, UINT width, UINT height, RECT clip) {
        D3D12_DEPTH_STENCIL_VIEW_DESC desc{};
        desc.Format = format;
        desc.ViewDimension = D3D12_DSV_DIMENSION_TEXTURE2D;
        const auto dsv = frame.dsv->GetCPUDescriptorHandleForHeapStart();
        Device()->CreateDepthStencilView(depth, &desc, dsv);
        for (auto* surface : {frame.color.Get(), frame.depth.Get()})
            movie_pass::Transition12(cmd, surface, D3D12_RESOURCE_STATE_COMMON, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        const D3D12_VIEWPORT viewport{0, 0, float(width), float(height), 0, 1};
        clip.left = std::clamp<LONG>(clip.left, 0, width);
        clip.top = std::clamp<LONG>(clip.top, 0, height);
        clip.right = std::clamp<LONG>(clip.right, clip.left, width);
        clip.bottom = std::clamp<LONG>(clip.bottom, clip.top, height);
        cmd->RSSetViewports(1, &viewport);
        cmd->RSSetScissorRects(1, &clip);
        auto* textures = frame.textures.Get();
        cmd->SetDescriptorHeaps(1, &textures);
        cmd->SetGraphicsRootSignature(root.Get());
        cmd->SetGraphicsRootDescriptorTable(0, textures->GetGPUDescriptorHandleForHeapStart());
        cmd->SetPipelineState(frame.pipeline.Get());
        cmd->OMSetRenderTargets(1, &rtv, FALSE, &dsv);
        cmd->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        cmd->DrawInstanced(3, 1, 0, 0);
        for (auto* surface : {frame.color.Get(), frame.depth.Get()})
            movie_pass::Transition12(cmd, surface, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_COMMON);
    }

    scene_hud::NativeHudPass submission;
    unsigned api;
    Com<ID3D12Fence> fence;
    Com<ID3D12RootSignature> root;
    std::array<Frame, 3> frames;
    std::unique_ptr<Draw11> d3d11;
#ifdef UNLIMITED_VULKAN_SHADOW_LAYER
    std::unique_ptr<DrawVk> vulkan;
#endif
    UINT64 serial{};
};
} // namespace scene_shadow
