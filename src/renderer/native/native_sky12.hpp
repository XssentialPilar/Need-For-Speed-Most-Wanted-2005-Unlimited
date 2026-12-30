#pragma once
#include "native_solid12.hpp"
#include "../materials/material_layout12.hpp"
#include "../materials/material_pack12.hpp"

namespace native_scene {
struct SkyFrame12 {
    float transform[4][4]{}, light[4]{}, fog[5][4]{}, eye[4]{}, scroll{}, intensity[4]{};
    std::array<TextureStream12::Sample,4> images;
};

#include "native_sky_shaders.inc"
struct SkyUniforms {
    float transform[4][4], light[4], fog[5][4], eye[4], weather[4];
};
static_assert(sizeof(SkyUniforms)==192);
inline SkyUniforms SkyParameters(const SkyFrame12& frame) {
    SkyUniforms c{};
    std::memcpy(c.transform,frame.transform,sizeof(c.transform));
    std::memcpy(c.light,frame.light,sizeof(c.light));
    std::memcpy(c.fog,frame.fog,sizeof(c.fog));
    std::memcpy(c.eye,frame.eye,sizeof(c.eye));
    std::memcpy(c.weather,frame.intensity,sizeof(c.weather));
    c.weather[3]=frame.scroll;
    return c;
}

// The three source layers cover the same dome. A single opaque draw avoids
// two fullscreen blends and shares its scattering math with DX11 and Vulkan.
class Sky12 {
    template<class T> using Com=movie_pass::Com<T>;
    Com<ID3D12RootSignature> root;
    Com<ID3D12DescriptorHeap> textures;
    Com<ID3D12PipelineState> pipeline;
    void CreateLayout(ID3D12Device* device) {
        D3D12_ROOT_PARAMETER params[2]{};
        params[0].ParameterType=D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
        params[0].ShaderVisibility=D3D12_SHADER_VISIBILITY_ALL;
        params[0].Constants={5,0,sizeof(SkyUniforms)/4};
        const D3D12_DESCRIPTOR_RANGE range{D3D12_DESCRIPTOR_RANGE_TYPE_SRV,4,0,0,0};
        params[1].ParameterType=D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
        params[1].ShaderVisibility=D3D12_SHADER_VISIBILITY_PIXEL;
        params[1].DescriptorTable={1,&range};
        D3D12_STATIC_SAMPLER_DESC sampler{};
        sampler.Filter=D3D12_FILTER_MIN_MAG_MIP_LINEAR;
        sampler.AddressU=sampler.AddressV=sampler.AddressW=D3D12_TEXTURE_ADDRESS_MODE_WRAP;
        sampler.MaxLOD=D3D12_FLOAT32_MAX; sampler.MaxAnisotropy=1;
        sampler.ComparisonFunc=D3D12_COMPARISON_FUNC_ALWAYS;
        sampler.ShaderRegister=4; sampler.ShaderVisibility=D3D12_SHADER_VISIBILITY_PIXEL;
        const D3D12_ROOT_SIGNATURE_DESC desc{2,params,1,&sampler,D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT};
        Com<ID3DBlob> code,errors;
        movie_pass::Require(D3D12SerializeRootSignature(&desc,D3D_ROOT_SIGNATURE_VERSION_1,code.Put(),errors.Put()),
            "Serialize sky material bindings");
        movie_pass::Require(device->CreateRootSignature(0,code->GetBufferPointer(),code->GetBufferSize(),
            __uuidof(ID3D12RootSignature),root.AsVoid()),"Create sky material bindings");
        movie_pass::MakeHeap12(device,D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV,D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE,textures,4);
    }
public:
    void Prepare(ID3D12Device* device,const StoredPass& pass,const MaterialLayout12& inputs) {
        if (pass.technique!="world" || pass.passCount!=3 || pass.index>=3)
            throw std::runtime_error("Unexpected sky technique");
        if (pipeline.Get()) return;
        CreateLayout(device);
        D3D12_GRAPHICS_PIPELINE_STATE_DESC desc{};
        desc.pRootSignature=root.Get(); desc.InputLayout=inputs.View();
        desc.VS={SkyVertexDXIL,sizeof(SkyVertexDXIL)}; desc.PS={SkyPixelDXIL,sizeof(SkyPixelDXIL)};
        desc.RasterizerState.FillMode=D3D12_FILL_MODE_SOLID;
        desc.RasterizerState.CullMode=D3D12_CULL_MODE_NONE;
        desc.RasterizerState.DepthClipEnable=TRUE; desc.SampleMask=UINT_MAX;
        desc.PrimitiveTopologyType=D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        desc.NumRenderTargets=1; desc.RTVFormats[0]=DXGI_FORMAT_R8G8B8A8_UNORM; desc.SampleDesc.Count=1;
        auto& blend=desc.BlendState.RenderTarget[0];
        blend.RenderTargetWriteMask=D3D12_COLOR_WRITE_ENABLE_ALL;
        blend.BlendEnable=FALSE;
        blend.SrcBlend=blend.SrcBlendAlpha=D3D12_BLEND_ONE;
        blend.DestBlend=blend.DestBlendAlpha=D3D12_BLEND_ZERO;
        blend.BlendOp=blend.BlendOpAlpha=D3D12_BLEND_OP_ADD;
        movie_pass::Require(device->CreateGraphicsPipelineState(&desc,__uuidof(ID3D12PipelineState),
            pipeline.AsVoid()),"Create sky pipeline");
        movie_pass::Require(pipeline->SetName(L"Sky - atmosphere, clouds and cap"),"Name sky pipeline");
    }
    UINT Record(ID3D12Device* device,ID3D12GraphicsCommandList* list,const Solid12& solid,const SkyFrame12& frame,
                D3D12_CPU_DESCRIPTOR_HANDLE color,UINT width,UINT height) {
        const D3D12_VIEWPORT viewport{0,0,float(width),float(height),0,1};
        const D3D12_RECT rect{0,0,LONG(width),LONG(height)};
        list->OMSetRenderTargets(1,&color,FALSE,nullptr);
        list->RSSetViewports(1,&viewport); list->RSSetScissorRects(1,&rect);
        list->SetGraphicsRootSignature(root.Get()); list->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        list->IASetIndexBuffer(&solid.indexView);
        ID3D12DescriptorHeap* heaps[]{textures.Get()};
        list->SetDescriptorHeaps(1,heaps);
        auto cpu=textures->GetCPUDescriptorHandleForHeapStart();
        auto gpu=textures->GetGPUDescriptorHandleForHeapStart();
        const UINT stride=device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
        const auto parameters=SkyParameters(frame);
        list->SetGraphicsRoot32BitConstants(0,sizeof(parameters)/4,&parameters,0);
        for (const auto& image:frame.images) {
            device->CopyDescriptorsSimple(1,cpu,image.descriptor,D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
            cpu.ptr+=stride;
        }
        list->SetGraphicsRootDescriptorTable(1,gpu);
        list->SetPipelineState(pipeline.Get());
        UINT draws=0;
        for (const auto& group:solid.groups) {
            if (group.effect!=19) throw std::runtime_error("Unexpected skydome material");
            list->IASetVertexBuffers(0,1,&solid.vertexViews.at(group.stream));
            list->DrawIndexedInstanced(group.indexCount,1,group.firstIndex,0,0);
            ++draws;
        }
        return draws;
    }
};
} // namespace native_scene
