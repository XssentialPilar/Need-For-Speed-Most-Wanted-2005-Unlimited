#pragma once

#include "ambient_occlusion_cacao12.hpp"
#include <deque>
#include <string>

namespace ambient_occlusion {

#include "ambient_occlusion_d3d12_shaders.inc"

struct RenderRegion {
    UINT X, Y, Width, Height;
};

struct DepthViews {
    DXGI_FORMAT allocation, shader;
};

inline DepthViews SampleableDepth12(DXGI_FORMAT original) {
    switch (original) {
    case DXGI_FORMAT_R24G8_TYPELESS: case DXGI_FORMAT_D24_UNORM_S8_UINT:
        return {DXGI_FORMAT_R24G8_TYPELESS, DXGI_FORMAT_R24_UNORM_X8_TYPELESS};
    case DXGI_FORMAT_R16_TYPELESS: case DXGI_FORMAT_D16_UNORM:
        return {DXGI_FORMAT_R16_TYPELESS, DXGI_FORMAT_R16_UNORM};
    case DXGI_FORMAT_R32_TYPELESS: case DXGI_FORMAT_D32_FLOAT:
        return {DXGI_FORMAT_R32_TYPELESS, DXGI_FORMAT_R32_FLOAT};
    case DXGI_FORMAT_R32G8X24_TYPELESS: case DXGI_FORMAT_D32_FLOAT_S8X24_UINT:
        return {DXGI_FORMAT_R32G8X24_TYPELESS, DXGI_FORMAT_R32_FLOAT_X8X24_TYPELESS};
    default: return {DXGI_FORMAT_UNKNOWN, DXGI_FORMAT_UNKNOWN};
    }
}

class Hbao12 {
public:
    explicit Hbao12(ID3D12Device* device) {
        using movie_pass::Require;
        D3D12_DESCRIPTOR_HEAP_DESC heap{D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV,
            GFSDK_SSAO_NUM_DESCRIPTORS_CBV_SRV_UAV_HEAP_D3D12 + 1, D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE, 0};
        Require(device->CreateDescriptorHeap(&heap, __uuidof(ID3D12DescriptorHeap), inputs.AsVoid()), "Create HBAO+ input heap");
        heap = {D3D12_DESCRIPTOR_HEAP_TYPE_RTV, GFSDK_SSAO_NUM_DESCRIPTORS_RTV_HEAP_D3D12 + 1,
                D3D12_DESCRIPTOR_HEAP_FLAG_NONE, 0};
        Require(device->CreateDescriptorHeap(&heap, __uuidof(ID3D12DescriptorHeap), targets.AsVoid()), "Create HBAO+ target heap");
        wchar_t path[MAX_PATH]{};
        const auto size = GetFullPathNameW(L"UnlimitedCommunity\\AmbientOcclusion\\GFSDK_SSAO_D3D12.win32.dll",
                                          std::size(path), path, nullptr);
        if (!size || size >= std::size(path)) throw std::runtime_error("Invalid NVIDIA HBAO+ Direct3D 12 runtime path");
        // Keep the vendor runtime loaded, including while its queued GPU work is draining.
        static const auto library = LoadLibraryExW(path, nullptr, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
        const auto create = library ? reinterpret_cast<PFN_GFSDK_SSAO_CreateContext_D3D12>(
            GetProcAddress(library, "GFSDK_SSAO_CreateContext_D3D12")) : nullptr;
        if (!create) throw std::runtime_error("NVIDIA HBAO+ Direct3D 12 runtime unavailable");
        GFSDK_SSAO_DescriptorHeaps_D3D12 heaps{};
        heaps.CBV_SRV_UAV.pDescHeap = inputs.Get();
        heaps.CBV_SRV_UAV.BaseIndex = 1;
        heaps.RTV.pDescHeap = targets.Get();
        heaps.RTV.BaseIndex = 1;
        Check(create(device, 1, heaps, &implementation, nullptr, GFSDK_SSAO_Version{}), "Create NVIDIA HBAO+ Direct3D 12");
    }

    ~Hbao12() { if (implementation) implementation->Release(); }
    Hbao12(const Hbao12&) = delete;
    Hbao12& operator=(const Hbao12&) = delete;

    void Draw(ID3D12Device* device, ID3D12CommandQueue* queue, ID3D12GraphicsCommandList* list,
              ID3D12Resource* depth, const D3D12_SHADER_RESOURCE_VIEW_DESC& depthView, ID3D12Resource* target,
              const RenderRegion& view, const Camera& camera) {
        const auto write = targets->GetCPUDescriptorHandleForHeapStart();
        device->CreateShaderResourceView(depth, &depthView, inputs->GetCPUDescriptorHandleForHeapStart());
        device->CreateRenderTargetView(target, nullptr, write);
        const float projection[]{
            1.f / camera.tangentX, 0, 0, 0, 0, 1.f / camera.tangentY, 0, 0,
            0, 0, camera.depthScale, 1, 0, 0, camera.depthOffset, 0
        };
        GFSDK_SSAO_InputData_D3D12 data{};
        data.DepthData.ProjectionMatrix.Data = GFSDK_SSAO_Float4x4(projection);
        auto& viewport = data.DepthData.Viewport;
        viewport.Enable = true;
        viewport.TopLeftX = view.X;
        viewport.TopLeftY = view.Y;
        viewport.Width = view.Width;
        viewport.Height = view.Height;
        data.DepthData.FullResDepthTextureSRV.pResource = depth;
        data.DepthData.FullResDepthTextureSRV.GpuHandle = inputs->GetGPUDescriptorHandleForHeapStart().ptr;
        GFSDK_SSAO_RenderTargetView_D3D12 targetView{};
        targetView.pResource = target;
        targetView.CpuHandle = write.ptr;
        GFSDK_SSAO_Output_D3D12 output{};
        output.pRenderTargetView = &targetView;
        const auto settings = HbaoSettings();
        auto* heap = inputs.Get();
        list->SetDescriptorHeaps(1, &heap);
        Check(implementation->RenderAO(queue, list, data, settings, output), "Run NVIDIA HBAO+ Direct3D 12");
    }

private:
    static void Check(GFSDK_SSAO_Status result, const char* detail) {
        if (result != GFSDK_SSAO_OK) throw std::runtime_error(std::string(detail) + " status " + std::to_string(result));
    }
    Com<ID3D12DescriptorHeap> inputs, targets;
    GFSDK_SSAO_Context_D3D12* implementation{};
};

class Commands12 {
    struct Frame {
        Com<ID3D12Resource> readableDepth, visibility, filtered;
        std::unique_ptr<Hbao12> hbao;
        std::unique_ptr<Cacao12> cacao;
        Com<ID3D12DescriptorHeap> readViews, maskTarget;
    };

public:
    Commands12(ID3D12Device* device, ID3D12CommandQueue* queue) : owner(device), queue(queue) {
        if (!device || !queue) throw std::invalid_argument("A D3D12 AO device and direct queue are required");
        using movie_pass::Require;
        Require(device->CreateRootSignature(0, AmbientRootCode, sizeof AmbientRootCode,
                                           __uuidof(ID3D12RootSignature), root.AsVoid()), "Create D3D12 AO root");
        for (auto& frame : frames) {
            D3D12_DESCRIPTOR_HEAP_DESC heap{D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, 4,
                                          D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE, 0};
            Require(device->CreateDescriptorHeap(&heap, __uuidof(ID3D12DescriptorHeap), frame.readViews.AsVoid()),
                    "Allocate D3D12 AO input views");
            heap = {D3D12_DESCRIPTOR_HEAP_TYPE_RTV, 2, D3D12_DESCRIPTOR_HEAP_FLAG_NONE, 0};
            Require(device->CreateDescriptorHeap(&heap, __uuidof(ID3D12DescriptorHeap), frame.maskTarget.AsVoid()),
                    "Allocate D3D12 AO targets");
        }
    }

    ID3D12Device* Device() const { return owner.Get(); }

    static bool SupportsDepth(const D3D12_RESOURCE_DESC& desc, const RenderRegion& view) {
        return SampleableDepth12(desc.Format).shader != DXGI_FORMAT_UNKNOWN &&
               desc.Dimension == D3D12_RESOURCE_DIMENSION_TEXTURE2D && desc.DepthOrArraySize == 1 &&
               desc.MipLevels == 1 && desc.SampleDesc.Count && view.Width && view.Height &&
               view.X <= desc.Width && view.Width <= desc.Width - view.X &&
               view.Y <= desc.Height && view.Height <= desc.Height - view.Y;
    }

    static D3D12_RESOURCE_STATES InputState(const D3D12_RESOURCE_DESC& desc) {
        return desc.Format == SampleableDepth12(desc.Format).allocation &&
               !(desc.Flags & D3D12_RESOURCE_FLAG_DENY_SHADER_RESOURCE) ?
               D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE : D3D12_RESOURCE_STATE_COPY_SOURCE;
    }

    // Record on the supplied direct queue's list. The caller owns the RTV and
    // depth transitions, and waits for the slot's prior GPU work before reuse.
    // A typeless shader-readable depth buffer can be sampled in place.
    void Record(unsigned slot, ID3D12GraphicsCommandList* list, ID3D12Resource* depth,
                D3D12_RESOURCE_STATES depthState, DXGI_FORMAT targetFormat, DXGI_SAMPLE_DESC samples,
                D3D12_CPU_DESCRIPTOR_HANDLE target, const RenderRegion& view, const Camera& camera,
                Method method, float strength) {
        if (method == Method::Off || strength <= 0.f) return;
        if (!list || !depth || !target.ptr || slot >= frames.size() || unsigned(method) >= unsigned(Method::Count))
            throw std::invalid_argument("Invalid D3D12 AO frame");
        const auto desc = depth->GetDesc();
        const auto formats = SampleableDepth12(desc.Format);
        const bool direct = depthState == D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
        if (!SupportsDepth(desc, view) || depthState != InputState(desc))
            throw std::invalid_argument("Invalid D3D12 AO depth surface or state");
        method = ForD3D12(method);
        const bool hbao = method == Method::HBAOPlus;
        const bool cacao = method == Method::CACAO;
        const bool multisampled = desc.SampleDesc.Count > 1;
        const unsigned mode = method == Method::SSAO ? 0 : 1;
        const UINT width = (view.Width + 1) / 2, height = (view.Height + 1) / 2;
        if (!hbao && !cacao && !algorithms[mode][multisampled].Get()) {
            const D3D12_SHADER_BYTECODE roots[2][2]{
                {{SsaoMain12Code, sizeof SsaoMain12Code}, {SsaoMainMS12Code, sizeof SsaoMainMS12Code}},
                {{GtaoMain12Code, sizeof GtaoMain12Code}, {GtaoMainMS12Code, sizeof GtaoMainMS12Code}}
            };
            MakePipeline(maskFormat, {1,0}, roots[mode][multisampled], false, algorithms[mode][multisampled]);
        }
        if (cacao && !depthCopy[multisampled].Get()) {
            const auto shader = multisampled ? D3D12_SHADER_BYTECODE{CopyCameraDepthMS12Code, sizeof CopyCameraDepthMS12Code}
                                             : D3D12_SHADER_BYTECODE{CopyCameraDepth12Code, sizeof CopyCameraDepth12Code};
            MakePipeline(DXGI_FORMAT_R32_FLOAT, {1,0}, shader, false, depthCopy[multisampled]);
        }
        if (!denoise[multisampled].Get()) {
            const auto shader = multisampled ? D3D12_SHADER_BYTECODE{DenoiseAOMS12Code, sizeof DenoiseAOMS12Code}
                                             : D3D12_SHADER_BYTECODE{DenoiseAO12Code, sizeof DenoiseAO12Code};
            MakePipeline(maskFormat, {1,0}, shader, false, denoise[multisampled]);
        }
        auto& frame = frames[slot];
        if (hbao && !frame.hbao) frame.hbao = std::make_unique<Hbao12>(Device());
        if (cacao && (!frame.cacao || !frame.cacao->Matches(width, height)))
            frame.cacao = std::make_unique<Cacao12>(Device(), CacaoRootCode, sizeof CacaoRootCode, width, height);
        const auto depthView = PrepareImages(frame, depth, desc, formats, width, height, method, direct);
        auto* sampled = direct ? depth : frame.readableDepth.Get();
        auto* field = frame.visibility.Get();
        auto* filtered = frame.filtered.Get();
        if (!direct) {
            movie_pass::Transition12(list, sampled, D3D12_RESOURCE_STATE_COMMON, D3D12_RESOURCE_STATE_COPY_DEST);
            list->CopyResource(sampled, depth);
            movie_pass::Transition12(list, sampled, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        }
        movie_pass::Transition12(list, field, D3D12_RESOURCE_STATE_COMMON, D3D12_RESOURCE_STATE_RENDER_TARGET);

        if (hbao) frame.hbao->Draw(Device(), queue.Get(), list, sampled, depthView, field, view, camera);

        const auto profile = tuning[unsigned(method)];
        const float constants[]{
            camera.tangentX, camera.tangentY, camera.depthScale, camera.depthOffset,
            float(view.X) / float(desc.Width), float(view.Y) / desc.Height,
            float(view.Width) / float(desc.Width), float(view.Height) / desc.Height,
            1.f / view.Width, 1.f / view.Height, 1.f / width, 1.f / height,
            profile.radius, strength * profile.gain, 0, hbao ? 2.f : (cacao ? 1.f : 0.f)
        };
        auto* heap = frame.readViews.Get();
        const auto bindAmbient = [&] {
            list->SetGraphicsRootSignature(root.Get());
            list->SetDescriptorHeaps(1, &heap);
            list->SetGraphicsRoot32BitConstants(0, 16, constants, 0);
            list->SetGraphicsRootDescriptorTable(1, heap->GetGPUDescriptorHandleForHeapStart());
            list->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        };
        bindAmbient();
        const RenderRegion maskView{0, 0, width, height};
        auto maskTarget = frame.maskTarget->GetCPUDescriptorHandleForHeapStart();
        const auto fieldState = cacao ? D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE
                                      : D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
        if (cacao) DrawTriangle(list, depthCopy[multisampled].Get(), maskTarget, maskView);
        else if (!hbao) DrawTriangle(list, algorithms[mode][multisampled].Get(), maskTarget, maskView);
        movie_pass::Transition12(list, field, D3D12_RESOURCE_STATE_RENDER_TARGET, fieldState);
        if (cacao) {
            frame.cacao->Draw(list, field, camera);
            bindAmbient();
        }
        movie_pass::Transition12(list, filtered, D3D12_RESOURCE_STATE_COMMON, D3D12_RESOURCE_STATE_RENDER_TARGET);
        maskTarget.ptr += Device()->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
        DrawTriangle(list, denoise[multisampled].Get(), maskTarget, maskView);
        movie_pass::Transition12(list, filtered, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        auto compositeInputs = heap->GetGPUDescriptorHandleForHeapStart();
        compositeInputs.ptr += 2 * Device()->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
        list->SetGraphicsRootDescriptorTable(1, compositeInputs);
        DrawTriangle(list, Composite(targetFormat, samples, multisampled), target, view);
        movie_pass::Transition12(list, filtered, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_COMMON);
        if (cacao) movie_pass::Transition12(list, frame.cacao->Output(), D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE,
                                            D3D12_RESOURCE_STATE_COMMON);
        movie_pass::Transition12(list, field, fieldState, D3D12_RESOURCE_STATE_COMMON);
        if (!direct) movie_pass::Transition12(list, sampled, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_COMMON);
    }

private:
    static constexpr auto maskFormat = DXGI_FORMAT_R16G16_FLOAT;

    D3D12_SHADER_RESOURCE_VIEW_DESC PrepareImages(Frame& frame, ID3D12Resource* source, D3D12_RESOURCE_DESC src, DepthViews formats,
                                                   UINT width, UINT height, Method method, bool direct) {
        auto& depth = frame.readableDepth;
        if (!direct && (!depth.Get() || depth->GetDesc().Width != src.Width || depth->GetDesc().Height != src.Height ||
            depth->GetDesc().Format != formats.allocation || depth->GetDesc().SampleDesc.Count != src.SampleDesc.Count ||
            depth->GetDesc().SampleDesc.Quality != src.SampleDesc.Quality)) {
            src.Format = formats.allocation;
            src.Flags = D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL;
            movie_pass::CreateResource12(Device(), src, D3D12_HEAP_TYPE_DEFAULT, D3D12_RESOURCE_STATE_COMMON, depth);
        }
        for (auto* output : {&frame.visibility, &frame.filtered}) {
            auto& mask = *output;
            const bool full = method == Method::HBAOPlus && output == &frame.visibility;
            const bool input = method == Method::CACAO && output == &frame.visibility;
            const auto format = full ? DXGI_FORMAT_R8G8B8A8_UNORM : (input ? DXGI_FORMAT_R32_FLOAT : maskFormat);
            const auto outputWidth = full ? src.Width : width;
            const auto outputHeight = full ? src.Height : height;
            if (mask.Get() && mask->GetDesc().Width == outputWidth && mask->GetDesc().Height == outputHeight &&
                mask->GetDesc().Format == format) continue;
            D3D12_RESOURCE_DESC desc{};
            desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
            desc.Width = outputWidth;
            desc.Height = outputHeight;
            desc.DepthOrArraySize = desc.MipLevels = desc.SampleDesc.Count = 1;
            desc.Format = format;
            desc.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
            movie_pass::CreateResource12(Device(), desc, D3D12_HEAP_TYPE_DEFAULT, D3D12_RESOURCE_STATE_COMMON, mask);
        }
        D3D12_SHADER_RESOURCE_VIEW_DESC read{};
        read.Format = formats.shader;
        read.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        read.ViewDimension = src.SampleDesc.Count > 1 ? D3D12_SRV_DIMENSION_TEXTURE2DMS : D3D12_SRV_DIMENSION_TEXTURE2D;
        if (src.SampleDesc.Count == 1) read.Texture2D.MipLevels = 1;
        auto handle = frame.readViews->GetCPUDescriptorHandleForHeapStart();
        auto render = frame.maskTarget->GetCPUDescriptorHandleForHeapStart();
        const auto inputStride = Device()->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
        const auto renderStride = Device()->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
        for (auto* mask : {frame.visibility.Get(), frame.filtered.Get()}) {
            Device()->CreateShaderResourceView(direct ? source : depth.Get(), &read, handle);
            handle.ptr += inputStride;
            auto* sampled = method == Method::CACAO && mask == frame.visibility.Get() ? frame.cacao->Output() : mask;
            Device()->CreateShaderResourceView(sampled, nullptr, handle);
            handle.ptr += inputStride;
            Device()->CreateRenderTargetView(mask, nullptr, render);
            render.ptr += renderStride;
        }
        return read;
    }

    static void DrawTriangle(ID3D12GraphicsCommandList* list, ID3D12PipelineState* pipeline,
                             D3D12_CPU_DESCRIPTOR_HANDLE target, const RenderRegion& viewport) {
        const D3D12_VIEWPORT vp{float(viewport.X), float(viewport.Y), float(viewport.Width), float(viewport.Height), 0, 1};
        const D3D12_RECT rect{LONG(viewport.X), LONG(viewport.Y), LONG(viewport.X + viewport.Width),
                             LONG(viewport.Y + viewport.Height)};
        list->SetPipelineState(pipeline);
        list->RSSetViewports(1, &vp);
        list->RSSetScissorRects(1, &rect);
        list->OMSetRenderTargets(1, &target, FALSE, nullptr);
        list->DrawInstanced(3, 1, 0, 0);
    }

    struct CompositePipeline {
        DXGI_FORMAT format{};
        DXGI_SAMPLE_DESC samples{};
        bool msDepth{};
        Com<ID3D12PipelineState> state;
    };

    ID3D12PipelineState* Composite(DXGI_FORMAT format, DXGI_SAMPLE_DESC samples, bool msDepth) {
        for (auto& pipeline : composites)
            if (pipeline.format == format && pipeline.samples.Count == samples.Count &&
                pipeline.samples.Quality == samples.Quality && pipeline.msDepth == msDepth)
                return pipeline.state.Get();
        auto& pipeline = composites.emplace_back();
        const D3D12_SHADER_BYTECODE shader = msDepth
            ? D3D12_SHADER_BYTECODE{ApplyAOMS12Code, sizeof ApplyAOMS12Code}
            : D3D12_SHADER_BYTECODE{ApplyAO12Code, sizeof ApplyAO12Code};
        MakePipeline(format, samples, shader, true, pipeline.state);
        pipeline.format = format;
        pipeline.samples = samples;
        pipeline.msDepth = msDepth;
        return pipeline.state.Get();
    }

    void MakePipeline(DXGI_FORMAT format, DXGI_SAMPLE_DESC samples, D3D12_SHADER_BYTECODE pixel,
                      bool multiply, Com<ID3D12PipelineState>& pipeline) {
        D3D12_GRAPHICS_PIPELINE_STATE_DESC desc{};
        desc.pRootSignature = root.Get();
        desc.VS = {AmbientTriangleCode, sizeof AmbientTriangleCode};
        desc.PS = pixel;
        desc.SampleMask = ~0u;
        desc.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
        desc.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
        desc.RasterizerState.DepthClipEnable = TRUE;
        desc.RasterizerState.MultisampleEnable = samples.Count > 1;
        auto& blend = desc.BlendState.RenderTarget[0];
        blend.BlendEnable = multiply;
        blend.SrcBlend = D3D12_BLEND_ZERO;
        blend.DestBlend = D3D12_BLEND_SRC_COLOR;
        blend.BlendOp = D3D12_BLEND_OP_ADD;
        blend.SrcBlendAlpha = D3D12_BLEND_ZERO;
        blend.DestBlendAlpha = D3D12_BLEND_ONE;
        blend.BlendOpAlpha = D3D12_BLEND_OP_ADD;
        blend.RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_RED | D3D12_COLOR_WRITE_ENABLE_GREEN |
                                      D3D12_COLOR_WRITE_ENABLE_BLUE;
        desc.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_ALWAYS;
        const D3D12_DEPTH_STENCILOP_DESC stencil{D3D12_STENCIL_OP_KEEP, D3D12_STENCIL_OP_KEEP,
                                                 D3D12_STENCIL_OP_KEEP, D3D12_COMPARISON_FUNC_ALWAYS};
        desc.DepthStencilState.FrontFace = desc.DepthStencilState.BackFace = stencil;
        desc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        desc.NumRenderTargets = 1;
        desc.RTVFormats[0] = format;
        desc.SampleDesc = samples;
        movie_pass::Require(Device()->CreateGraphicsPipelineState(&desc, __uuidof(ID3D12PipelineState), pipeline.AsVoid()),
                            "Create native D3D12 AO pipeline");
    }

    std::array<Frame, 3> frames;
    Com<ID3D12RootSignature> root;
    std::array<std::array<Com<ID3D12PipelineState>, 2>, 2> algorithms;
    std::array<Com<ID3D12PipelineState>, 2> denoise, depthCopy;
    std::deque<CompositePipeline> composites;
    Com<ID3D12Device> owner;
    Com<ID3D12CommandQueue> queue;
};

} // namespace ambient_occlusion
