#pragma once

#include "../scene/scene_hud_d3d12.hpp"
#include "native_optics_frame.hpp"
#include "native_optics_d3d11.hpp"
#if __has_include(<vulkan/vulkan.h>)
#include "native_optics_vulkan.hpp"
#define UNLIMITED_NATIVE_VULKAN_OPTICS
#endif
#include <cstdio>

namespace optical_effects::native {

using scene_hud::Com;
using scene_hud::Require;

inline constexpr D3D12_SHADER_BYTECODE pixels[] = {
    {HighlightMain, sizeof HighlightMain}, {GaussianMain, sizeof GaussianMain}, {WideBloomMain, sizeof WideBloomMain},
    {EmitterMain, sizeof EmitterMain}, {FlareMain, sizeof FlareMain}, {CompositeMain, sizeof CompositeMain}
};
static_assert(std::size(pixels) == unsigned(Program::Count));

class Optics12 {
    static constexpr unsigned textureCount = unsigned(Image::Output);
    static constexpr unsigned descriptorsPerDraw = 5;
    static constexpr unsigned maxDraws = 12;
    static constexpr DWORD slotWaitMilliseconds = 12;

    struct Texture {
        Com<ID3D12Resource> resource;
        DXGI_FORMAT format{};
        Size extent{};

        void Prepare(ID3D12Device* device, Size requested, DXGI_FORMAT pixel, bool target) {
            if (resource.Get() && extent.width == requested.width && extent.height == requested.height && format == pixel) return;
            D3D12_RESOURCE_DESC desc{};
            desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
            desc.Width = requested.width;
            desc.Height = requested.height;
            desc.DepthOrArraySize = desc.MipLevels = desc.SampleDesc.Count = 1;
            desc.Format = pixel;
            desc.Flags = target ? D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET : D3D12_RESOURCE_FLAG_NONE;
            movie_pass::CreateResource12(device, desc, D3D12_HEAP_TYPE_DEFAULT, D3D12_RESOURCE_STATE_COMMON, resource);
            extent = requested;
            format = pixel;
        }
    };

    struct Slot {
        Com<ID3D12DescriptorHeap> srv, rtv;
        Com<ID3D12Resource> lens;
        Com<ID3D12PipelineState> composite, overlay;
        DXGI_FORMAT format = DXGI_FORMAT_UNKNOWN;
        DXGI_FORMAT overlayFormat = DXGI_FORMAT_UNKNOWN;
        DXGI_SAMPLE_DESC samples{};
        DXGI_SAMPLE_DESC overlaySamples{};
        std::array<Texture, textureCount> textures;
        Texture resolved;
    };

    struct Transfer {
        Com<ID3D12Resource> input, output;
        Size extent{};
        UINT64 serial{};
    };

public:
    explicit Optics12(ID3D12Device* owner, unsigned api) : submission(owner), device(owner), api(api) {
        const D3D12_DESCRIPTOR_RANGE range{D3D12_DESCRIPTOR_RANGE_TYPE_SRV, descriptorsPerDraw, 0, 0, 0};
        D3D12_ROOT_PARAMETER params[3]{};
        params[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
        params[0].Constants = {0, 0, 4};
        params[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
        params[1].Descriptor = {1, 0};
        params[2].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
        params[2].DescriptorTable = {1, &range};
        for (auto& param : params) param.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
        D3D12_STATIC_SAMPLER_DESC sampler{};
        sampler.Filter = D3D12_FILTER_MIN_MAG_LINEAR_MIP_POINT;
        sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
        sampler.MaxAnisotropy = 1;
        sampler.ComparisonFunc = D3D12_COMPARISON_FUNC_ALWAYS;
        sampler.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
        D3D12_ROOT_SIGNATURE_DESC signature{3, params, 1, &sampler, D3D12_ROOT_SIGNATURE_FLAG_NONE};
        static const auto runtime = LoadLibraryExW(L"d3d12.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        const auto serialize = runtime ? reinterpret_cast<decltype(&D3D12SerializeRootSignature)>(
            GetProcAddress(runtime, "D3D12SerializeRootSignature")) : nullptr;
        if (!serialize) throw std::runtime_error("Direct3D 12 root signature serializer unavailable");
        Com<ID3DBlob> bytes;
        Require(serialize(&signature, D3D_ROOT_SIGNATURE_VERSION_1, bytes.Put(), nullptr), "Serialize optical root signature");
        Require(device->CreateRootSignature(0, bytes->GetBufferPointer(), bytes->GetBufferSize(),
                                             __uuidof(ID3D12RootSignature), root.AsVoid()), "Create optical root signature");
        rtvStep = owner->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
        srvStep = owner->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
        if (api == 12) {
            for (unsigned i = 0; i < unsigned(Program::Composite); ++i) {
                const auto program = Program(i);
                const auto format = program == Program::Emitter || program == Program::Flare ?
                                    DXGI_FORMAT_R8G8B8A8_UNORM : DXGI_FORMAT_R16G16B16A16_FLOAT;
                MakePipeline(program, format, {1, 0}, scratchPipelines[i]);
            }
            for (auto& slot : slots) {
                AllocateSlot(slot, textureCount, maxDraws * descriptorsPerDraw);
                const auto padded = (sizeof(LensConstants) + 255) & ~std::size_t(255);
                movie_pass::CreateResource12(device, movie_pass::Buffer12(padded), D3D12_HEAP_TYPE_UPLOAD,
                                             D3D12_RESOURCE_STATE_GENERIC_READ, slot.lens);
            }
        } else {
            // Capture and composition have separate command allocators and descriptor
            // tables so a peer frame does not occupy two slots in one ring.
            captureSubmission = std::make_unique<scene_hud::NativeHudPass>(device, submission.Queue());
            for (auto& slot : captureSlots) AllocateSlot(slot, 1, descriptorsPerDraw);
            for (auto& slot : slots) AllocateSlot(slot, 0, descriptorsPerDraw);
            Require(device->CreateFence(0, D3D12_FENCE_FLAG_SHARED, __uuidof(ID3D12Fence), transferFence.AsVoid()),
                    "Create optical sharing fence");
            if (api == 11)
                peer11 = std::make_unique<Optics11>(device, transferFence.Get());
#ifdef UNLIMITED_NATIVE_VULKAN_OPTICS
            else if (api == 13) peerVk = std::make_unique<OpticsVk>(device, transferFence.Get());
#endif
            else throw std::invalid_argument("Unsupported native camera API");
            MakePipeline(Program::Composite, DXGI_FORMAT_R8G8B8A8_UNORM, {1, 0}, capturePipeline, true, false);
        }
    }

    ~Optics12() {
        submission.Drain();
        if (captureSubmission) captureSubmission->Drain();
        if (transferFence.Get() && lastTransfer && SUCCEEDED(device->GetDeviceRemovedReason()))
            scene_hud::WaitForFence(transferFence.Get(), lastTransfer, 5000);
    }
    ID3D12Device* Device() const { return device; }
    unsigned Api() const { return api; }

    bool Draw(scene_hud::Interop* interop, IDirect3DSurface9* color, const D3DSURFACE_DESC& desc, const D3DVIEWPORT9& view,
              bool bloom, const LightSource* sources, unsigned count, CameraProjection camera, bool& executed) {
        if (api != 12) return DrawPeer(interop, color, desc, view, bloom, sources, count, camera, executed);
        return submission.DrawSurface(interop, color, desc,
            [&](unsigned index, ID3D12GraphicsCommandList* cmd, DXGI_FORMAT format, DXGI_SAMPLE_DESC samples,
                D3D12_CPU_DESCRIPTOR_HANDLE output, ID3D12Resource* target) {
                auto& slot = slots[index];
                if (!slot.composite.Get() || format != slot.format || samples.Count != slot.samples.Count ||
                    samples.Quality != slot.samples.Quality) {
                    MakePipeline(Program::Composite, format, samples, slot.composite);
                    slot.format = format;
                    slot.samples = samples;
                }
                const Size extent{view.Width, view.Height};
                const LensConstants lens(sources, count, float(extent.width) / extent.height, camera);
                const D3D12_RANGE noReads{0, 0};
                void* mapped = nullptr;
                Require(slot.lens->Map(0, &noReads, &mapped), "Map native optical emitters");
                std::memcpy(mapped, &lens, sizeof lens);
                const D3D12_RANGE written{0, sizeof lens};
                slot.lens->Unmap(0, &written);
                Capture(slot, cmd, target, view, format, samples.Count > 1);

                auto* descriptors = slot.srv.Get();
                cmd->SetDescriptorHeaps(1, &descriptors);
                cmd->SetGraphicsRootSignature(root.Get());
                cmd->SetGraphicsRootConstantBufferView(1, slot.lens->GetGPUVirtualAddress());
                cmd->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
                unsigned drawIndex = 0;
                std::array<bool, textureCount> read{};
                read[unsigned(Image::Scene)] = true;
                Run(extent, bloom, count, [&](const Stage& stage) {
                    Record(slot, cmd, stage, output, drawIndex++, view.X, view.Y);
                    if (stage.output != Image::Output) read[unsigned(stage.output)] = true;
                });
                for (unsigned i = 1; i < textureCount; ++i)
                    if (read[i]) movie_pass::Transition12(cmd, slot.textures[i].resource.Get(),
                        D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_COMMON);
            }, nullptr, &executed, slotWaitMilliseconds);
    }

private:
    bool DrawPeer(scene_hud::Interop* interop, IDirect3DSurface9* color, const D3DSURFACE_DESC& desc, const D3DVIEWPORT9& view,
                  bool bloom, const LightSource* sources, unsigned count, CameraProjection camera, bool& executed) {
        const auto completed = transferFence->GetCompletedValue();
        if (completed == UINT64_MAX) return false;
        unsigned index = 0;
        while (index < transfers.size() && transfers[index].serial > completed) ++index;
        if (index == transfers.size()) {
            const auto earliest = std::min_element(transfers.begin(), transfers.end(),
                [](const auto& a, const auto& b) { return a.serial < b.serial; });
            if (!scene_hud::WaitForFence(transferFence.Get(), earliest->serial, slotWaitMilliseconds)) return false;
            index = unsigned(earliest - transfers.begin());
        }
        auto& shared = transfers[index];
        const Size extent{view.Width, view.Height};
        PrepareTransfer(shared, extent);
        if (peer11) peer11->Prepare(index, shared.input.Get(), shared.output.Get());
#ifdef UNLIMITED_NATIVE_VULKAN_OPTICS
        else peerVk->Prepare(index, shared.input.Get(), shared.output.Get());
#endif
        const bool copied = captureSubmission->DrawSurface(interop, color, desc,
            [&](unsigned slotIndex, ID3D12GraphicsCommandList* cmd, DXGI_FORMAT format, DXGI_SAMPLE_DESC samples,
                D3D12_CPU_DESCRIPTOR_HANDLE, ID3D12Resource* target) {
                auto& slot = captureSlots[slotIndex];
                Capture(slot, cmd, target, view, format, samples.Count > 1);
                auto* scene = slot.textures[unsigned(Image::Scene)].resource.Get();
                auto handle = slot.rtv->GetCPUDescriptorHandleForHeapStart();
                device->CreateRenderTargetView(shared.input.Get(), nullptr, handle);
                movie_pass::Transition12(cmd, shared.input.Get(), D3D12_RESOURCE_STATE_COMMON, D3D12_RESOURCE_STATE_RENDER_TARGET);
                DrawCopy(slot, cmd, extent, handle, capturePipeline.Get(), scene, format);
                movie_pass::Transition12(cmd, scene, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_COMMON);
                movie_pass::Transition12(cmd, shared.input.Get(), D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_COMMON);
            }, nullptr, nullptr, slotWaitMilliseconds);
        if (!copied) return false;
        const auto ready = ++transferSerial;
        Require(submission.Queue()->Signal(transferFence.Get(), ready), "Publish optical camera copy");
        shared.serial = lastTransfer = ready;
        const auto painted = ++transferSerial;
        const LensConstants lensData(sources, count, float(extent.width) / extent.height, camera);
        if (peer11) peer11->Render(index, extent, bloom, count, lensData, ready, painted);
#ifdef UNLIMITED_NATIVE_VULKAN_OPTICS
        else peerVk->Render(index, extent, bloom, count, lensData, ready, painted);
#endif
        shared.serial = lastTransfer = painted;
        Require(submission.Queue()->Wait(transferFence.Get(), painted), "Wait for shared optical layer");
        const bool result = submission.DrawSurface(interop, color, desc,
            [&](unsigned slotIndex, ID3D12GraphicsCommandList* cmd, DXGI_FORMAT format, DXGI_SAMPLE_DESC samples,
                D3D12_CPU_DESCRIPTOR_HANDLE output, ID3D12Resource*) {
                auto& slot = slots[slotIndex];
                if (!slot.overlay.Get() || format != slot.overlayFormat || samples.Count != slot.overlaySamples.Count ||
                    samples.Quality != slot.overlaySamples.Quality) {
                    MakePipeline(Program::Composite, format, samples, slot.overlay, true);
                    slot.overlayFormat = format;
                    slot.overlaySamples = samples;
                }
                movie_pass::Transition12(cmd, shared.output.Get(), D3D12_RESOURCE_STATE_COMMON, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
                DrawCopy(slot, cmd, extent, output, slot.overlay.Get(), shared.output.Get(), DXGI_FORMAT_R8G8B8A8_UNORM,
                         view.X, view.Y);
                movie_pass::Transition12(cmd, shared.output.Get(), D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_COMMON);
            }, nullptr, &executed, slotWaitMilliseconds);
        const auto consumed = ++transferSerial;
        Require(submission.Queue()->Signal(transferFence.Get(), consumed), "Release shared optical layer");
        shared.serial = lastTransfer = consumed;
        return result;
    }

    void PrepareTransfer(Transfer& shared, Size extent) {
        if (shared.input.Get() && shared.output.Get() && shared.extent.width == extent.width &&
            shared.extent.height == extent.height) return;
        D3D12_RESOURCE_DESC desc{};
        desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
        desc.Width = extent.width;
        desc.Height = extent.height;
        desc.DepthOrArraySize = desc.MipLevels = desc.SampleDesc.Count = 1;
        desc.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
        const D3D12_HEAP_PROPERTIES heap{D3D12_HEAP_TYPE_DEFAULT, D3D12_CPU_PAGE_PROPERTY_UNKNOWN,
                                       D3D12_MEMORY_POOL_UNKNOWN, 1, 1};
        desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        Require(device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_SHARED, &desc, D3D12_RESOURCE_STATE_COMMON,
                nullptr, __uuidof(ID3D12Resource), shared.input.AsVoid()), "Allocate shared optical input");
        Require(device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_SHARED, &desc, D3D12_RESOURCE_STATE_COMMON,
                nullptr, __uuidof(ID3D12Resource), shared.output.AsVoid()), "Allocate shared optical output");
        shared.extent = extent;
    }

    void DrawCopy(Slot& slot, ID3D12GraphicsCommandList* cmd, Size extent, D3D12_CPU_DESCRIPTOR_HANDLE target,
                  ID3D12PipelineState* pipeline, ID3D12Resource* input, DXGI_FORMAT format, UINT x = 0, UINT y = 0) {
        const auto descriptor = slot.srv->GetCPUDescriptorHandleForHeapStart();
        D3D12_SHADER_RESOURCE_VIEW_DESC view{};
        view.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        view.Format = format;
        view.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
        view.Texture2D.MipLevels = 1;
        device->CreateShaderResourceView(input, &view, descriptor);
        const D3D12_VIEWPORT vp{float(x), float(y), float(extent.width), float(extent.height), 0, 1};
        const D3D12_RECT scissor{LONG(x), LONG(y), LONG(x + extent.width), LONG(y + extent.height)};
        auto* descriptors = slot.srv.Get();
        cmd->SetDescriptorHeaps(1, &descriptors);
        cmd->SetGraphicsRootSignature(root.Get());
        cmd->SetGraphicsRootDescriptorTable(2, slot.srv->GetGPUDescriptorHandleForHeapStart());
        cmd->SetPipelineState(pipeline);
        cmd->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        cmd->RSSetViewports(1, &vp);
        cmd->RSSetScissorRects(1, &scissor);
        cmd->OMSetRenderTargets(1, &target, FALSE, nullptr);
        cmd->DrawInstanced(3, 1, 0, 0);
    }

    void Capture(Slot& slot, ID3D12GraphicsCommandList* cmd, ID3D12Resource* source, const D3DVIEWPORT9& view,
                 DXGI_FORMAT format, bool multisample) {
        const auto full = source->GetDesc();
        const Size extent{view.Width, view.Height};
        const bool cropped = view.X || view.Y || view.Width != full.Width || view.Height != full.Height;
        auto& copy = slot.textures[unsigned(Image::Scene)];
        copy.Prepare(device, extent, format, false);
        const auto read = multisample ? D3D12_RESOURCE_STATE_RESOLVE_SOURCE : D3D12_RESOURCE_STATE_COPY_SOURCE;
        const auto write = multisample && !cropped ? D3D12_RESOURCE_STATE_RESOLVE_DEST : D3D12_RESOURCE_STATE_COPY_DEST;
        movie_pass::Transition12(cmd, source, D3D12_RESOURCE_STATE_RENDER_TARGET, read);
        movie_pass::Transition12(cmd, copy.resource.Get(), D3D12_RESOURCE_STATE_COMMON, write);
        if (!cropped) {
            if (multisample) cmd->ResolveSubresource(copy.resource.Get(), 0, source, 0, format);
            else cmd->CopyResource(copy.resource.Get(), source);
        } else {
            auto* sample = source;
            if (multisample) {
                slot.resolved.Prepare(device, {UINT(full.Width), full.Height}, format, false);
                sample = slot.resolved.resource.Get();
                movie_pass::Transition12(cmd, sample, D3D12_RESOURCE_STATE_COMMON, D3D12_RESOURCE_STATE_RESOLVE_DEST);
                cmd->ResolveSubresource(sample, 0, source, 0, format);
                movie_pass::Transition12(cmd, sample, D3D12_RESOURCE_STATE_RESOLVE_DEST, D3D12_RESOURCE_STATE_COPY_SOURCE);
            }
            const D3D12_TEXTURE_COPY_LOCATION from{sample, D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX, {}};
            const D3D12_TEXTURE_COPY_LOCATION to{copy.resource.Get(), D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX, {}};
            const D3D12_BOX area{view.X, view.Y, 0, view.X + view.Width, view.Y + view.Height, 1};
            cmd->CopyTextureRegion(&to, 0, 0, 0, &from, &area);
            if (multisample) movie_pass::Transition12(cmd, sample, D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_COMMON);
        }
        movie_pass::Transition12(cmd, source, read, D3D12_RESOURCE_STATE_RENDER_TARGET);
        movie_pass::Transition12(cmd, copy.resource.Get(), write, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    }

    void Record(Slot& slot, ID3D12GraphicsCommandList* cmd, const Stage& stage, D3D12_CPU_DESCRIPTOR_HANDLE target,
                unsigned drawIndex, UINT x, UINT y) {
        auto input = slot.srv->GetCPUDescriptorHandleForHeapStart();
        auto table = slot.srv->GetGPUDescriptorHandleForHeapStart();
        const auto offset = drawIndex * descriptorsPerDraw * srvStep;
        input.ptr += offset;
        table.ptr += offset;
        for (const auto image : stage.inputs) {
            const auto& texture = slot.textures[unsigned(image)];
            D3D12_SHADER_RESOURCE_VIEW_DESC view{};
            view.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
            view.Format = texture.resource.Get() ? texture.format : DXGI_FORMAT_R8G8B8A8_UNORM;
            view.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
            view.Texture2D.MipLevels = 1;
            device->CreateShaderResourceView(texture.resource.Get(), &view, input);
            input.ptr += srvStep;
        }
        const bool final = stage.output == Image::Output;
        ID3D12Resource* write = nullptr;
        if (!final) {
            auto& texture = slot.textures[unsigned(stage.output)];
            const auto format = stage.program == Program::Emitter || stage.program == Program::Flare ?
                                DXGI_FORMAT_R8G8B8A8_UNORM : DXGI_FORMAT_R16G16B16A16_FLOAT;
            const Size allocation = stage.output == Image::Emitters ? Size{maxLightSources, 1} : stage.extent;
            texture.Prepare(device, allocation, format, true);
            write = texture.resource.Get();
            target = slot.rtv->GetCPUDescriptorHandleForHeapStart();
            target.ptr += unsigned(stage.output) * rtvStep;
            device->CreateRenderTargetView(write, nullptr, target);
            movie_pass::Transition12(cmd, write, D3D12_RESOURCE_STATE_COMMON, D3D12_RESOURCE_STATE_RENDER_TARGET);
        }
        if (!final) x = y = 0;
        const D3D12_VIEWPORT vp{float(x), float(y), float(stage.extent.width), float(stage.extent.height), 0, 1};
        const D3D12_RECT scissor{LONG(x), LONG(y), LONG(x + stage.extent.width), LONG(y + stage.extent.height)};
        cmd->SetPipelineState(final ? slot.composite.Get() : scratchPipelines[unsigned(stage.program)].Get());
        cmd->SetGraphicsRoot32BitConstants(0, 4, stage.settings.data(), 0);
        cmd->SetGraphicsRootDescriptorTable(2, table);
        cmd->RSSetViewports(1, &vp);
        cmd->RSSetScissorRects(1, &scissor);
        cmd->OMSetRenderTargets(1, &target, FALSE, nullptr);
        cmd->DrawInstanced(3, 1, 0, 0);
        if (write) movie_pass::Transition12(cmd, write, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    }

    void MakeHeap(D3D12_DESCRIPTOR_HEAP_TYPE type, unsigned count, D3D12_DESCRIPTOR_HEAP_FLAGS flags,
                  Com<ID3D12DescriptorHeap>& heap) {
        const D3D12_DESCRIPTOR_HEAP_DESC desc{type, count, flags, 0};
        Require(device->CreateDescriptorHeap(&desc, __uuidof(ID3D12DescriptorHeap), heap.AsVoid()), "Allocate optical descriptors");
    }

    void AllocateSlot(Slot& slot, unsigned targets, unsigned inputs) {
        if (targets) MakeHeap(D3D12_DESCRIPTOR_HEAP_TYPE_RTV, targets, D3D12_DESCRIPTOR_HEAP_FLAG_NONE, slot.rtv);
        MakeHeap(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, inputs, D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE, slot.srv);
    }

    void MakePipeline(Program program, DXGI_FORMAT format, DXGI_SAMPLE_DESC samples, Com<ID3D12PipelineState>& pipeline,
                      bool copy = false, bool allowBlend = true) {
        D3D12_GRAPHICS_PIPELINE_STATE_DESC desc{};
        desc.pRootSignature = root.Get();
        desc.VS = {OpticalVertex, sizeof OpticalVertex};
        desc.PS = copy ? D3D12_SHADER_BYTECODE{OpticalCopy, sizeof OpticalCopy} : pixels[unsigned(program)];
        auto& blend = desc.BlendState.RenderTarget[0];
        blend.BlendEnable = allowBlend && program == Program::Composite;
        blend.SrcBlend = D3D12_BLEND_INV_DEST_COLOR;
        blend.DestBlend = D3D12_BLEND_ONE;
        blend.BlendOp = blend.BlendOpAlpha = D3D12_BLEND_OP_ADD;
        blend.SrcBlendAlpha = D3D12_BLEND_ZERO;
        blend.DestBlendAlpha = D3D12_BLEND_ONE;
        blend.LogicOp = D3D12_LOGIC_OP_NOOP;
        blend.RenderTargetWriteMask = blend.BlendEnable ? D3D12_COLOR_WRITE_ENABLE_RED |
            D3D12_COLOR_WRITE_ENABLE_GREEN | D3D12_COLOR_WRITE_ENABLE_BLUE : D3D12_COLOR_WRITE_ENABLE_ALL;
        desc.SampleMask = ~0u;
        desc.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
        desc.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
        desc.RasterizerState.DepthClipEnable = TRUE;
        desc.RasterizerState.MultisampleEnable = samples.Count > 1;
        desc.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_ALWAYS;
        D3D12_DEPTH_STENCILOP_DESC stencil{D3D12_STENCIL_OP_KEEP, D3D12_STENCIL_OP_KEEP,
                                         D3D12_STENCIL_OP_KEEP, D3D12_COMPARISON_FUNC_ALWAYS};
        desc.DepthStencilState.FrontFace = desc.DepthStencilState.BackFace = stencil;
        desc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        desc.NumRenderTargets = 1;
        desc.RTVFormats[0] = format;
        desc.SampleDesc = samples;
        const auto hr = device->CreateGraphicsPipelineState(&desc, __uuidof(ID3D12PipelineState), pipeline.AsVoid());
        if (FAILED(hr)) {
            char context[96];
            std::snprintf(context, sizeof context, "Create optical pipeline %u format %u samples %u",
                          unsigned(program), unsigned(format), samples.Count);
            Require(hr, context);
        }
    }

    scene_hud::NativeHudPass submission;
    std::unique_ptr<scene_hud::NativeHudPass> captureSubmission;
    ID3D12Device* device;
    unsigned api;
    UINT rtvStep{}, srvStep{};
    Com<ID3D12RootSignature> root;
    std::array<Com<ID3D12PipelineState>, unsigned(Program::Composite)> scratchPipelines;
    std::array<Slot, 3> slots;
    std::array<Slot, 3> captureSlots;
    std::array<Transfer, 3> transfers;
    Com<ID3D12Fence> transferFence;
    Com<ID3D12PipelineState> capturePipeline;
    std::unique_ptr<Optics11> peer11;
#ifdef UNLIMITED_NATIVE_VULKAN_OPTICS
    std::unique_ptr<OpticsVk> peerVk;
#endif
    UINT64 transferSerial{}, lastTransfer{};
};

class GameOptics {
public:
    bool Draw(IDirect3DDevice9* host, bool bloom, const LightSource* sources, unsigned count,
              CameraProjection camera, unsigned api = 12) noexcept {
        if (!host || (!bloom && !count) || GetTickCount64() < retryAfter) return false;
        bool executed = false;
        try {
            Com<scene_hud::Interop> interop;
            Require(host->QueryInterface(scene_hud::InteropId, interop.AsVoid()), "Access game device interop");
            Com<IDirect3DSurface9> color, secondary;
            D3DSURFACE_DESC desc{};
            D3DVIEWPORT9 view{};
            if (SUCCEEDED(host->GetRenderTarget(1, secondary.Put())) && secondary.Get()) return false;
            Require(host->GetRenderTarget(0, color.Put()), "Read optical camera target");
            if (!color.Get()) return false;
            Require(color->GetDesc(&desc), "Describe optical camera target");
            Require(host->GetViewport(&view), "Read optical camera viewport");
            if (!view.Width || !view.Height || view.X > desc.Width || view.Width > desc.Width - view.X ||
                view.Y > desc.Height || view.Height > desc.Height - view.Y)
                return false;
            Com<ID3D12Device> device;
            Require(interop->GetD3D12Device(__uuidof(ID3D12Device), device.AsVoid()), "Get native optical device");
            if (!pass || pass->Device() != device.Get() || pass->Api() != api)
                pass = std::make_unique<Optics12>(device.Get(), api);
            return pass->Draw(interop.Get(), color.Get(), desc, view, bloom, sources, std::min(count, maxLightSources), camera, executed);
        } catch (const std::exception& error) {
            Reset();
            std::snprintf(lastError, sizeof lastError, "%s", error.what());
            retryAfter = GetTickCount64() + 1500;
            return executed;
        }
    }

    const char* LastError() const { return lastError; }
    void Reset() { pass.reset(); retryAfter = 0; lastError[0] = '\0'; }

private:
    std::unique_ptr<Optics12> pass;
    ULONGLONG retryAfter = 0;
    char lastError[180]{};
};

} // namespace optical_effects::native
