#pragma once

#include "ambient_occlusion_d3d9.hpp"
#include <d3d11.h>
#include "ambient_occlusion_vendor.hpp"

namespace ambient_occlusion {

inline D3DMATRIX ProjectionMatrix(const Camera& camera) {
    D3DMATRIX projection{};
    projection._11 = 1.f / camera.tangentX;
    projection._22 = 1.f / camera.tangentY;
    projection._33 = camera.depthScale;
    projection._34 = 1.f;
    projection._43 = camera.depthOffset;
    return projection;
}

class Cacao11 {
    struct Image {
        Com<ID3D11Texture2D> texture;
        Com<ID3D11ShaderResourceView> read;
        Com<ID3D11UnorderedAccessView> write;
        std::array<Com<ID3D11ShaderResourceView>, 4> readSlice;
        std::array<Com<ID3D11UnorderedAccessView>, 4> writeSlice;

        void Create(ID3D11Device* device, UINT width, UINT height, DXGI_FORMAT format, UINT arraySize) {
            D3D11_TEXTURE2D_DESC map{};
            map.Width = width;
            map.Height = height;
            map.ArraySize = arraySize;
            map.MipLevels = map.SampleDesc.Count = 1;
            map.Format = format;
            map.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_UNORDERED_ACCESS;
            using movie_pass::Require;
            Require(device->CreateTexture2D(&map, nullptr, texture.Put()), "Create CACAO image");
            Require(device->CreateShaderResourceView(texture.Get(), nullptr, read.Put()), "Create CACAO input view");
            Require(device->CreateUnorderedAccessView(texture.Get(), nullptr, write.Put()), "Create CACAO output view");
            if (arraySize == 4) for (UINT slice = 0; slice < 4; ++slice) {
                D3D11_SHADER_RESOURCE_VIEW_DESC srv{};
                srv.Format = format;
                srv.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2DARRAY;
                srv.Texture2DArray = {0, 1, slice, 1};
                Require(device->CreateShaderResourceView(texture.Get(), &srv, readSlice[slice].Put()), "Read CACAO slice");
                D3D11_UNORDERED_ACCESS_VIEW_DESC uav{};
                uav.Format = format;
                uav.ViewDimension = D3D11_UAV_DIMENSION_TEXTURE2DARRAY;
                uav.Texture2DArray = {0, slice, 1};
                Require(device->CreateUnorderedAccessView(texture.Get(), &uav, writeSlice[slice].Put()), "Write CACAO slice");
            }
        }
    };

public:
    Cacao11(ID3D11Device* device, UINT width, UINT height) {
        using movie_pass::Require;
        FFX_CACAO_UpdateBufferSizeInfo(width, height, FFX_CACAO_FALSE, &sizes);
        depths.Create(device, sizes.deinterleavedDepthBufferWidth, sizes.deinterleavedDepthBufferHeight, DXGI_FORMAT_R16_FLOAT, 4);
        normals.Create(device, sizes.ssaoBufferWidth, sizes.ssaoBufferHeight, DXGI_FORMAT_R8G8B8A8_SNORM, 4);
        unfiltered.Create(device, sizes.ssaoBufferWidth, sizes.ssaoBufferHeight, DXGI_FORMAT_R8G8_UNORM, 4);
        output.Create(device, width, height, DXGI_FORMAT_R32_FLOAT, 1);

        const std::pair<const void*, size_t> bytecode[]{
            {CacaoPrepareNativeDepths, sizeof CacaoPrepareNativeDepths},
            {CacaoPrepareNativeNormals, sizeof CacaoPrepareNativeNormals},
            {CacaoGenerateQ1, sizeof CacaoGenerateQ1},
            {CacaoApply, sizeof CacaoApply}
        };
        for (unsigned i = 0; i < programs.size(); ++i)
            Require(device->CreateComputeShader(bytecode[i].first, bytecode[i].second, nullptr, programs[i].Put()),
                    "Create AMD CACAO compute shader");
        D3D11_BUFFER_DESC buffer{};
        buffer.Usage = D3D11_USAGE_DEFAULT;
        buffer.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        buffer.ByteWidth = (sizeof(FFX_CACAO_Constants) + 15u) & ~15u;
        static_assert(sizeof(FFX_CACAO_Constants) % 16 == 0);
        Require(device->CreateBuffer(&buffer, nullptr, constants.Put()), "Create CACAO constant buffer");
        for (unsigned i = 0; i < samplers.size(); ++i) {
            D3D11_SAMPLER_DESC desc{};
            desc.Filter = i == 2 ? D3D11_FILTER_MIN_MAG_MIP_LINEAR : D3D11_FILTER_MIN_MAG_MIP_POINT;
            desc.AddressU = desc.AddressV = desc.AddressW = i == 1 ? D3D11_TEXTURE_ADDRESS_MIRROR :
                (i == 4 ? D3D11_TEXTURE_ADDRESS_BORDER : D3D11_TEXTURE_ADDRESS_CLAMP);
            desc.ComparisonFunc = D3D11_COMPARISON_ALWAYS;
            desc.MaxAnisotropy = 1;
            desc.MaxLOD = D3D11_FLOAT32_MAX;
            Require(device->CreateSamplerState(&desc, samplers[i].Put()), "Create CACAO sampler");
        }
    }

    ID3D11ShaderResourceView* Draw(ID3D11DeviceContext* context, ID3D11ShaderResourceView* depth, const D3DMATRIX& matrix) {
        const auto settings = CacaoSettings();
        FFX_CACAO_Matrix4x4 projection{};
        static_assert(sizeof(projection) == sizeof(matrix));
        std::memcpy(&projection, &matrix, sizeof(projection));
        FFX_CACAO_Constants parameters{};
        FFX_CACAO_UpdateConstants(&parameters, &settings, &sizes, &projection, nullptr);
        auto* cb = constants.Get();
        context->CSSetConstantBuffers(0, 1, &cb);
        ID3D11SamplerState* states[]{samplers[0].Get(),samplers[1].Get(),samplers[2].Get(),samplers[3].Get(),samplers[4].Get()};
        context->CSSetSamplers(0, 5, states);
        context->UpdateSubresource(cb, 0, nullptr, &parameters, 0, 0);
        Dispatch(context, 0, {depth, nullptr}, depths.write.Get(), Groups(sizes.deinterleavedDepthBufferWidth, 8),
                 Groups(sizes.deinterleavedDepthBufferHeight, 8));
        Dispatch(context, 1, {depth, nullptr}, normals.write.Get(), Groups(sizes.ssaoBufferWidth, 8),
                 Groups(sizes.ssaoBufferHeight, 8));
        for (unsigned slice = 0; slice < 4; ++slice) {
            FFX_CACAO_UpdatePerPassConstants(&parameters, &settings, &sizes, int(slice));
            context->UpdateSubresource(cb, 0, nullptr, &parameters, 0, 0);
            Dispatch(context, 2, {depths.readSlice[slice].Get(), normals.read.Get()}, unfiltered.writeSlice[slice].Get(),
                     Groups(sizes.ssaoBufferWidth, FFX_CACAO_GENERATE_SPARSE_WIDTH * 5),
                     Groups(sizes.ssaoBufferHeight, FFX_CACAO_GENERATE_SPARSE_HEIGHT), 5);
        }
        Dispatch(context, 3, {unfiltered.read.Get(), nullptr}, output.write.Get(),
                 Groups(sizes.inputOutputBufferWidth, 8), Groups(sizes.inputOutputBufferHeight, 8));
        return output.read.Get();
    }

private:
    static UINT Groups(UINT extent, UINT group) { return (extent + group - 1) / group; }

    void Dispatch(ID3D11DeviceContext* context, unsigned program, std::array<ID3D11ShaderResourceView*, 2> inputs,
                  ID3D11UnorderedAccessView* target, UINT width, UINT height, UINT depth = 1) {
        context->CSSetShader(programs[program].Get(), nullptr, 0);
        context->CSSetShaderResources(0, UINT(inputs.size()), inputs.data());
        context->CSSetUnorderedAccessViews(0, 1, &target, nullptr);
        context->Dispatch(width, height, depth);
        target = nullptr;
        inputs.fill(nullptr);
        context->CSSetUnorderedAccessViews(0, 1, &target, nullptr);
        context->CSSetShaderResources(0, UINT(inputs.size()), inputs.data());
    }

    Image depths, normals, unfiltered, output;
    FFX_CACAO_BufferSizeInfo sizes{};
    std::array<Com<ID3D11ComputeShader>, 4> programs;
    std::array<Com<ID3D11SamplerState>, 5> samplers;
    Com<ID3D11Buffer> constants;
};

class Hbao11 {
public:
    ~Hbao11() {
        if (implementation) implementation->Release();
        if (module) FreeLibrary(module);
    }

    bool Open(ID3D11Device* device) {
        wchar_t file[MAX_PATH]{};
        const auto size = GetFullPathNameW(L"UnlimitedCommunity\\AmbientOcclusion\\GFSDK_SSAO_D3D11.win32.dll",
                                         std::size(file), file, nullptr);
        if (!size || size >= std::size(file)) return false;
        module = LoadLibraryExW(file, nullptr, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (!module) return false;
        const auto create = reinterpret_cast<PFN_GFSDK_SSAO_CreateContext_D3D11>(
            GetProcAddress(module, "GFSDK_SSAO_CreateContext_D3D11"));
        return create && create(device, &implementation, nullptr, GFSDK_SSAO_Version{}) == GFSDK_SSAO_OK;
    }

    bool Draw(ID3D11DeviceContext* context, ID3D11ShaderResourceView* depth, ID3D11RenderTargetView* target,
              const D3DMATRIX& projection) {
        if (!implementation) return false;
        GFSDK_SSAO_InputData_D3D11 input{};
        input.DepthData.DepthTextureType = GFSDK_SSAO_HARDWARE_DEPTHS;
        input.DepthData.pFullResDepthTextureSRV = depth;
        input.DepthData.ProjectionMatrix.Data = GFSDK_SSAO_Float4x4(&projection.m[0][0]);
        input.DepthData.ProjectionMatrix.Layout = GFSDK_SSAO_ROW_MAJOR_ORDER;
        const auto settings = HbaoSettings();
        GFSDK_SSAO_Output_D3D11 output{};
        output.pRenderTargetView = target;
        return implementation->RenderAO(context, input, settings, output) == GFSDK_SSAO_OK;
    }

private:
    GFSDK_SSAO_Context_D3D11* implementation{};
    HMODULE module{};
};

} // namespace ambient_occlusion

