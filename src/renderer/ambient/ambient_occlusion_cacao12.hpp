#pragma once

#include "ambient_occlusion_vendor.hpp"

namespace ambient_occlusion {

class Cacao12 {
    struct Image {
        Com<ID3D12Resource> texture;
        DXGI_FORMAT format{};
        UINT layers{};

        void Create(ID3D12Device* device, UINT width, UINT height, DXGI_FORMAT pixelFormat, UINT arraySize) {
            D3D12_RESOURCE_DESC desc{};
            desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
            desc.Width = width;
            desc.Height = height;
            desc.MipLevels = desc.SampleDesc.Count = 1;
            desc.DepthOrArraySize = UINT16(arraySize);
            desc.Format = pixelFormat;
            desc.Flags = D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
            movie_pass::CreateResource12(device, desc, D3D12_HEAP_TYPE_DEFAULT, D3D12_RESOURCE_STATE_COMMON, texture);
            format = pixelFormat;
            layers = arraySize;
        }

        void Read(ID3D12Device* device, D3D12_CPU_DESCRIPTOR_HANDLE slot, UINT first = 0, UINT count = 4) const {
            D3D12_SHADER_RESOURCE_VIEW_DESC view{};
            view.Format = format;
            view.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
            view.ViewDimension = layers > 1 ? D3D12_SRV_DIMENSION_TEXTURE2DARRAY : D3D12_SRV_DIMENSION_TEXTURE2D;
            if (layers > 1) view.Texture2DArray = {0, 1, first, count, 0, 0};
            else view.Texture2D.MipLevels = 1;
            device->CreateShaderResourceView(texture.Get(), &view, slot);
        }

        void Write(ID3D12Device* device, D3D12_CPU_DESCRIPTOR_HANDLE slot, UINT first = 0, UINT count = 4) const {
            D3D12_UNORDERED_ACCESS_VIEW_DESC view{};
            view.Format = format;
            view.ViewDimension = layers > 1 ? D3D12_UAV_DIMENSION_TEXTURE2DARRAY : D3D12_UAV_DIMENSION_TEXTURE2D;
            if (layers > 1) view.Texture2DArray = {0, first, count, 0};
            device->CreateUnorderedAccessView(texture.Get(), nullptr, &view, slot);
        }
    };

public:
    Cacao12(ID3D12Device* owner, const void* rootData, SIZE_T rootBytes, UINT width, UINT height)
        : device(owner), width(width), height(height) {
        using movie_pass::Require;
        FFX_CACAO_UpdateBufferSizeInfo(width, height, FFX_CACAO_FALSE, &sizes);
        const UINT aoWidth = sizes.ssaoBufferWidth, aoHeight = sizes.ssaoBufferHeight;
        depths.Create(device, sizes.deinterleavedDepthBufferWidth, sizes.deinterleavedDepthBufferHeight, DXGI_FORMAT_R16_FLOAT, 4);
        normals.Create(device, aoWidth, aoHeight, DXGI_FORMAT_R8G8B8A8_SNORM, 4);
        occlusion.Create(device, aoWidth, aoHeight, DXGI_FORMAT_R8G8_UNORM, 4);
        output.Create(device, width, height, DXGI_FORMAT_R32_FLOAT, 1);
        const D3D12_DESCRIPTOR_HEAP_DESC heap{D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV,
                                              21, D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE, 0};
        Require(device->CreateDescriptorHeap(&heap, __uuidof(ID3D12DescriptorHeap), bindings.AsVoid()), "Create CACAO descriptor heap");
        Require(device->CreateRootSignature(0, rootData, rootBytes, __uuidof(ID3D12RootSignature), root.AsVoid()), "Create CACAO root");
        const D3D12_SHADER_BYTECODE shaders[]{
            {CacaoPrepareNativeDepths, sizeof CacaoPrepareNativeDepths},
            {CacaoPrepareNativeNormals, sizeof CacaoPrepareNativeNormals},
            {CacaoGenerateQ1, sizeof CacaoGenerateQ1}, {CacaoApply, sizeof CacaoApply}
        };
        for (unsigned i = 0; i < programs.size(); ++i) {
            D3D12_COMPUTE_PIPELINE_STATE_DESC desc{};
            desc.pRootSignature = root.Get();
            desc.CS = shaders[i];
            Require(device->CreateComputePipelineState(&desc, __uuidof(ID3D12PipelineState), programs[i].AsVoid()),
                    "Create Direct3D 12 CACAO compute pipeline");
        }
        movie_pass::CreateResource12(device, movie_pass::Buffer12(constantStride * 5),
                                     D3D12_HEAP_TYPE_UPLOAD, D3D12_RESOURCE_STATE_GENERIC_READ, constants);
    }

    bool Matches(UINT w, UINT h) const { return w == width && h == height; }
    ID3D12Resource* Output() const { return output.texture.Get(); }

    void Draw(ID3D12GraphicsCommandList* list, ID3D12Resource* depth, const Camera& camera) {
        using movie_pass::Transition12;
        const auto settings = CacaoSettings();
        const FFX_CACAO_Matrix4x4 projection{{
            {1.f / camera.tangentX, 0, 0, 0}, {0, 1.f / camera.tangentY, 0, 0},
            {0, 0, camera.depthScale, 1}, {0, 0, camera.depthOffset, 0}
        }};
        FFX_CACAO_Constants parameters{};
        FFX_CACAO_UpdateConstants(&parameters, &settings, &sizes, &projection, nullptr);
        BYTE* data = nullptr;
        const D3D12_RANGE noReads{};
        movie_pass::Require(constants->Map(0, &noReads, reinterpret_cast<void**>(&data)), "Write CACAO constants");
        std::memcpy(data, &parameters, sizeof(parameters));
        for (unsigned slice = 0; slice < 4; ++slice) {
            FFX_CACAO_UpdatePerPassConstants(&parameters, &settings, &sizes, int(slice));
            std::memcpy(data + (slice + 1) * constantStride, &parameters, sizeof(parameters));
        }
        constants->Unmap(0, nullptr);

        auto slot = bindings->GetCPUDescriptorHandleForHeapStart();
        const auto stride = device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
        const auto next = [&] { const auto here = slot; slot.ptr += stride; return here; };
        D3D12_SHADER_RESOURCE_VIEW_DESC input{};
        input.Format = DXGI_FORMAT_R32_FLOAT;
        input.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
        input.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        input.Texture2D.MipLevels = 1;
        for (const auto* map : {&depths, &normals}) {
            device->CreateShaderResourceView(depth, &input, next());
            device->CreateShaderResourceView(nullptr, &input, next());
            map->Write(device, next());
        }
        for (unsigned slice = 0; slice < 4; ++slice) {
            depths.Read(device, next(), slice, 1);
            normals.Read(device, next());
            occlusion.Write(device, next(), slice, 1);
        }
        occlusion.Read(device, next());
        device->CreateShaderResourceView(nullptr, &input, next());
        output.Write(device, next());

        auto* heap = bindings.Get();
        list->SetDescriptorHeaps(1, &heap);
        list->SetComputeRootSignature(root.Get());
        const auto tables = bindings->GetGPUDescriptorHandleForHeapStart();
        const auto dispatch = [&](unsigned shader, unsigned index, unsigned constant, UINT x, UINT y, UINT z = 1) {
            list->SetPipelineState(programs[shader].Get());
            list->SetComputeRootConstantBufferView(0, constants->GetGPUVirtualAddress() + constant * constantStride);
            list->SetComputeRootDescriptorTable(1, {tables.ptr + 3ull * stride * index});
            list->Dispatch(x, y, z);
        };
        constexpr auto write = D3D12_RESOURCE_STATE_UNORDERED_ACCESS;
        constexpr auto read = D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
        auto* depthMap = depths.texture.Get();
        auto* normalMap = normals.texture.Get();
        auto* aoMap = occlusion.texture.Get();
        Transition12(list, depthMap, D3D12_RESOURCE_STATE_COMMON, write);
        Transition12(list, normalMap, D3D12_RESOURCE_STATE_COMMON, write);
        Transition12(list, aoMap, D3D12_RESOURCE_STATE_COMMON, write);
        Transition12(list, Output(), D3D12_RESOURCE_STATE_COMMON, write);
        dispatch(0, 0, 0, Groups(sizes.deinterleavedDepthBufferWidth, 8), Groups(sizes.deinterleavedDepthBufferHeight, 8));
        dispatch(1, 1, 0, Groups(sizes.ssaoBufferWidth, 8), Groups(sizes.ssaoBufferHeight, 8));
        Transition12(list, depthMap, write, read);
        Transition12(list, normalMap, write, read);
        for (unsigned slice = 0; slice < 4; ++slice)
            dispatch(2, slice + 2, slice + 1, Groups(sizes.ssaoBufferWidth, FFX_CACAO_GENERATE_SPARSE_WIDTH * 5),
                     Groups(sizes.ssaoBufferHeight, FFX_CACAO_GENERATE_SPARSE_HEIGHT), 5);
        Transition12(list, aoMap, write, read);
        dispatch(3, 6, 0, Groups(width, 8), Groups(height, 8));
        Transition12(list, depthMap, read, D3D12_RESOURCE_STATE_COMMON);
        Transition12(list, normalMap, read, D3D12_RESOURCE_STATE_COMMON);
        Transition12(list, aoMap, read, D3D12_RESOURCE_STATE_COMMON);
        Transition12(list, Output(), write, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    }

private:
    static UINT Groups(UINT extent, UINT group) { return (extent + group - 1) / group; }
    static constexpr SIZE_T constantStride = (sizeof(FFX_CACAO_Constants) + 255u) & ~255u;
    ID3D12Device* device;
    UINT width, height;
    Image depths, normals, occlusion, output;
    FFX_CACAO_BufferSizeInfo sizes{};
    Com<ID3D12RootSignature> root;
    Com<ID3D12DescriptorHeap> bindings;
    Com<ID3D12Resource> constants;
    std::array<Com<ID3D12PipelineState>, 4> programs;
};

} // namespace ambient_occlusion

