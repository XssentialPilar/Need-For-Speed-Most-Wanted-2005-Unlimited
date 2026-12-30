#pragma once

#include "native_optics_frame.hpp"
#include "../movies/movie_d3d.hpp"

namespace optical_effects::native {

#include "native_optics_shaders.inc"

class OpticalCommands11 {
    struct Texture {
        movie_pass::Com<ID3D11ShaderResourceView> read;
        movie_pass::Com<ID3D11RenderTargetView> write;
        Size extent{};
    };
    struct Slot {
        std::array<Texture, unsigned(Image::Output) + 1> textures;
    };

public:
    OpticalCommands11(ID3D11Device* device, ID3D11DeviceContext* context) : device(device), context(context) {
        using movie_pass::Require;
        if (!device || !context) throw std::invalid_argument("Missing D3D11 optical device or context");
        Require(device->CreateVertexShader(OpticalVertex, sizeof OpticalVertex, nullptr, vs.Put()),
                "Create optical D3D11 vertex shader");
        const std::pair<const BYTE*, std::size_t> pixels[]{
            {HighlightMain, sizeof HighlightMain}, {GaussianMain, sizeof GaussianMain}, {WideBloomMain, sizeof WideBloomMain},
            {EmitterMain, sizeof EmitterMain}, {FlareMain, sizeof FlareMain}, {CompositeMain, sizeof CompositeMain}
        };
        static_assert(std::size(pixels) == unsigned(Program::Count));
        for (unsigned i = 0; i < std::size(pixels); ++i)
            Require(device->CreatePixelShader(pixels[i].first, pixels[i].second, nullptr, ps[i].Put()),
                    "Create optical D3D11 pixel shader");
        MakeConstants(16, settings);
        MakeConstants(sizeof(LensConstants), lens);
        D3D11_SAMPLER_DESC sampling{};
        sampling.Filter = D3D11_FILTER_MIN_MAG_LINEAR_MIP_POINT;
        sampling.AddressU = sampling.AddressV = sampling.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
        sampling.MaxAnisotropy = 1;
        sampling.ComparisonFunc = D3D11_COMPARISON_ALWAYS;
        Require(device->CreateSamplerState(&sampling, sampler.Put()), "Create D3D11 optical sampler");
        D3D11_RASTERIZER_DESC raster{};
        raster.FillMode = D3D11_FILL_SOLID;
        raster.CullMode = D3D11_CULL_NONE;
        raster.DepthClipEnable = TRUE;
        Require(device->CreateRasterizerState(&raster, rasterizer.Put()), "Create D3D11 optical rasterizer");
    }

    // Scene and output are distinct, single-sampled views covering this camera.
    void Record(unsigned index, Size extent, bool bloom, unsigned count, const LensConstants& data,
                ID3D11ShaderResourceView* scene, ID3D11RenderTargetView* target) {
        if (index >= slots.size() || count > maxLightSources || (!bloom && !count) || !scene || !target ||
            !extent.width || !extent.height)
            throw std::invalid_argument("Invalid D3D11 optical camera");
        auto& slot = slots[index];
        Run(extent, bloom, count, [&](const Stage& stage) {
            if (stage.output != Image::Output) PrepareTexture(slot.textures[unsigned(stage.output)], stage);
        });
        Upload(lens.Get(), &data, sizeof data);
        ID3D11Buffer* constants[]{settings.Get(), lens.Get()};
        auto* sampling = sampler.Get();
        context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        context->GSSetShader(nullptr, nullptr, 0);
        context->HSSetShader(nullptr, nullptr, 0);
        context->DSSetShader(nullptr, nullptr, 0);
        context->SetPredication(nullptr, FALSE);
        context->OMSetBlendState(nullptr, nullptr, ~0u);
        context->OMSetDepthStencilState(nullptr, 0);
        context->VSSetShader(vs.Get(), nullptr, 0);
        context->RSSetState(rasterizer.Get());
        context->PSSetConstantBuffers(0, 2, constants);
        context->PSSetSamplers(0, 1, &sampling);
        Run(extent, bloom, count, [&](const Stage& stage) {
            auto& output = slot.textures[unsigned(stage.output)];
            auto* view = stage.output == Image::Output ? target : output.write.Get();
            std::array<ID3D11ShaderResourceView*, 5> views{};
            for (unsigned i = 0; i < views.size(); ++i)
                views[i] = stage.inputs[i] == Image::Scene ? scene : slot.textures[unsigned(stage.inputs[i])].read.Get();
            Upload(settings.Get(), stage.settings.data(), 16);
            const D3D11_VIEWPORT vp{0, 0, float(stage.extent.width), float(stage.extent.height), 0, 1};
            context->RSSetViewports(1, &vp);
            context->OMSetRenderTargets(1, &view, nullptr);
            context->PSSetShaderResources(0, UINT(views.size()), views.data());
            context->PSSetShader(ps[unsigned(stage.program)].Get(), nullptr, 0);
            context->Draw(3, 0);
            views.fill(nullptr);
            context->PSSetShaderResources(0, UINT(views.size()), views.data());
            context->OMSetRenderTargets(0, nullptr, nullptr);
        });
    }

private:
    void MakeConstants(UINT bytes, movie_pass::Com<ID3D11Buffer>& buffer) {
        D3D11_BUFFER_DESC desc{};
        desc.ByteWidth = bytes;
        desc.Usage = D3D11_USAGE_DYNAMIC;
        desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        movie_pass::Require(device->CreateBuffer(&desc, nullptr, buffer.Put()), "Allocate D3D11 optical constants");
    }

    void Upload(ID3D11Buffer* buffer, const void* data, std::size_t size) {
        D3D11_MAPPED_SUBRESOURCE mapped{};
        movie_pass::Require(context->Map(buffer, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped), "Write D3D11 optical constants");
        std::memcpy(mapped.pData, data, size);
        context->Unmap(buffer, 0);
    }

    void PrepareTexture(Texture& texture, const Stage& stage) {
        const auto extent = stage.output == Image::Emitters ? Size{maxLightSources, 1} : stage.extent;
        if (texture.read.Get() && texture.write.Get() && texture.extent.width == extent.width &&
            texture.extent.height == extent.height) return;
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width = extent.width;
        desc.Height = extent.height;
        desc.ArraySize = desc.MipLevels = desc.SampleDesc.Count = 1;
        desc.Format = stage.program == Program::Emitter || stage.program == Program::Flare ?
                      DXGI_FORMAT_R8G8B8A8_UNORM : DXGI_FORMAT_R16G16B16A16_FLOAT;
        desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
        movie_pass::Com<ID3D11Texture2D> resource;
        movie_pass::Require(device->CreateTexture2D(&desc, nullptr, resource.Put()), "Allocate D3D11 optical texture");
        movie_pass::Require(device->CreateShaderResourceView(resource.Get(), nullptr, texture.read.Put()), "Create D3D11 optical reader");
        movie_pass::Require(device->CreateRenderTargetView(resource.Get(), nullptr, texture.write.Put()), "Create D3D11 optical target");
        texture.extent = extent;
    }

    movie_pass::Com<ID3D11Device> device;
    movie_pass::Com<ID3D11DeviceContext> context;
    movie_pass::Com<ID3D11VertexShader> vs;
    std::array<movie_pass::Com<ID3D11PixelShader>, unsigned(Program::Count)> ps;
    movie_pass::Com<ID3D11Buffer> settings, lens;
    movie_pass::Com<ID3D11SamplerState> sampler;
    movie_pass::Com<ID3D11RasterizerState> rasterizer;
    std::array<Slot, 3> slots;
};

} // namespace optical_effects::native
