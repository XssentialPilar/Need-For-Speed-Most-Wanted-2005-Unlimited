#pragma once

#include "native_texture_stream12.hpp"
#include "../materials/material_layout12.hpp"
#include "../materials/material_pack12.hpp"

namespace native_scene {
// PC 1.3 FE's ordered, textured four-corner primitive, before vertex assembly.
struct FrontEndPoly {
    float positions[4][4], uv[4][2], secondaryUV[4][2];
    BYTE rgba[4][4], flags;
};
static_assert(offsetof(FrontEndPoly,flags)==0x90);
struct FEVertex { float x,y,z; BYTE bgra[4]; float u,v; };
static_assert(sizeof(FEVertex)==24);
using FECorners=std::array<FEVertex,4>;
inline FECorners BuildCorners(const FrontEndPoly& poly,UINT width,UINT height) {
    if (!width || !height) throw std::runtime_error("Invalid polygon texture extent");
    FECorners result;
    for (UINT i=0;i<4;++i) {
        const auto& p=poly.positions[i]; const auto& color=poly.rgba[i];
        result[i]={p[0]/320.f-1.f,1.f-p[1]/240.f,1.f,{color[2],color[1],color[0],color[3]},
            poly.uv[i][0]+((i==0 || i==3) ? .5f : -.5f)/float(width),
            poly.uv[i][1]+(i<2 ? .5f : -.5f)/float(height)};
    }
    return result;
}
class FrontEnd12 {
    template<class T> using Com=movie_pass::Com<T>;
    using Vertex=FEVertex;
    struct Quad { TextureStream12::Sample texture; std::array<Vertex,4> vertices; };
    std::vector<Quad> quads;
    Com<ID3D12RootSignature> root;
    Com<ID3D12PipelineState> pipeline;
    Com<ID3D12DescriptorHeap> views;
    UINT capacity{};
public:
    void Prepare(ID3D12Device* gpu,const StoredPass& pass,const MaterialLayout12& layout) {
        if (layout.stride!=sizeof(Vertex)) throw std::runtime_error("Unexpected FE vertex stride");
        D3D12_ROOT_PARAMETER params[2]{};
        params[0].ParameterType=D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
        params[0].Constants={0,0,20};
        params[0].ShaderVisibility=D3D12_SHADER_VISIBILITY_VERTEX;
        const D3D12_DESCRIPTOR_RANGE range{D3D12_DESCRIPTOR_RANGE_TYPE_SRV,1,0,0,0};
        params[1].ParameterType=D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
        params[1].DescriptorTable={1,&range}; params[1].ShaderVisibility=D3D12_SHADER_VISIBILITY_PIXEL;
        D3D12_STATIC_SAMPLER_DESC sampler{};
        sampler.Filter=D3D12_FILTER_MIN_MAG_MIP_LINEAR;
        sampler.AddressU=sampler.AddressV=sampler.AddressW=D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
        sampler.ComparisonFunc=D3D12_COMPARISON_FUNC_ALWAYS; sampler.MaxAnisotropy=1;
        sampler.MaxLOD=D3D12_FLOAT32_MAX; sampler.ShaderVisibility=D3D12_SHADER_VISIBILITY_PIXEL;
        D3D12_ROOT_SIGNATURE_DESC signature{2,params,1,&sampler,D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT};
        Com<ID3DBlob> blob,errors;
        movie_pass::Require(D3D12SerializeRootSignature(&signature,D3D_ROOT_SIGNATURE_VERSION_1,blob.Put(),errors.Put()),
                            "Serialize front-end material signature");
        movie_pass::Require(gpu->CreateRootSignature(0,blob->GetBufferPointer(),blob->GetBufferSize(),__uuidof(ID3D12RootSignature),
                            root.AsVoid()),"Create front-end material signature");
        D3D12_GRAPHICS_PIPELINE_STATE_DESC desc{};
        desc.pRootSignature=root.Get();
        desc.VS={pass.vertex.data(),pass.vertex.size()}; desc.PS={pass.pixel.data(),pass.pixel.size()};
        desc.InputLayout=layout.View();
        auto& blend=desc.BlendState.RenderTarget[0];
        blend.BlendEnable=TRUE;
        blend.SrcBlend=blend.SrcBlendAlpha=D3D12_BLEND_SRC_ALPHA;
        blend.DestBlend=blend.DestBlendAlpha=D3D12_BLEND_INV_SRC_ALPHA;
        blend.BlendOp=blend.BlendOpAlpha=D3D12_BLEND_OP_ADD;
        blend.RenderTargetWriteMask=D3D12_COLOR_WRITE_ENABLE_ALL;
        desc.SampleMask=UINT_MAX;
        desc.RasterizerState.FillMode=D3D12_FILL_MODE_SOLID; desc.RasterizerState.CullMode=D3D12_CULL_MODE_NONE;
        desc.RasterizerState.DepthClipEnable=TRUE;
        desc.PrimitiveTopologyType=D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        desc.NumRenderTargets=1; desc.RTVFormats[0]=DXGI_FORMAT_R8G8B8A8_UNORM; desc.SampleDesc.Count=1;
        movie_pass::Require(gpu->CreateGraphicsPipelineState(&desc,__uuidof(ID3D12PipelineState),pipeline.AsVoid()),
                            "Create front-end textured polygon pipeline");
    }
    void Append(const FrontEndPoly& poly,TextureStream12::Sample texture,UINT width,UINT height) {
        if (!width || !height) throw std::runtime_error("Invalid polygon texture extent");
        auto& q=quads.emplace_back();
        q.texture=std::move(texture);
        q.vertices=BuildCorners(poly,width,height);
    }
    size_t Count() const { return quads.size(); }
    void Finish() { quads.clear(); }
    void Record(ID3D12Device* device,ID3D12GraphicsCommandList* list,ID3D12Resource* vertices,ID3D12Resource* indices,
                UINT width,UINT height,D3D12_CPU_DESCRIPTOR_HANDLE output) {
        if (quads.empty()) return;
        if (!pipeline.Get() || quads.size()*4*sizeof(Vertex)>vertices->GetDesc().Width ||
            quads.size()*6*sizeof(UINT16)>indices->GetDesc().Width) throw std::runtime_error("Front-end batch exceeds native buffers");
        if (capacity<quads.size()) {
            capacity=static_cast<UINT>(quads.size());
            movie_pass::MakeHeap12(device,D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV,D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE,views,capacity);
        }
        auto cpu=views->GetCPUDescriptorHandleForHeapStart();
        auto gpu=views->GetGPUDescriptorHandleForHeapStart();
        const auto step=device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
        Vertex* outputVertices=nullptr;
        const D3D12_RANGE noRead{0,0};
        movie_pass::Require(vertices->Map(0,&noRead,(void**)&outputVertices),"Map FE polygons");
        size_t previous=0;
        for (const auto& q : quads) {
            std::memcpy(outputVertices,q.vertices.data(),sizeof(q.vertices));
            outputVertices+=4;
            if (previous==q.texture.descriptor.ptr) continue;
            previous=q.texture.descriptor.ptr;
            device->CopyDescriptorsSimple(1,cpu,q.texture.descriptor,D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
            cpu.ptr+=step;
        }
        vertices->Unmap(0,nullptr);
        const D3D12_VERTEX_BUFFER_VIEW vb{vertices->GetGPUVirtualAddress(),UINT(quads.size()*4*sizeof(Vertex)),sizeof(Vertex)};
        const D3D12_INDEX_BUFFER_VIEW ib{indices->GetGPUVirtualAddress(),UINT(quads.size()*6*sizeof(UINT16)),DXGI_FORMAT_R16_UINT};
        const D3D12_VIEWPORT viewport{0,0,float(width),float(height),0,1};
        const D3D12_RECT scissor{0,0,LONG(width),LONG(height)};
        ID3D12DescriptorHeap* heaps[]{views.Get()};
        list->OMSetRenderTargets(1,&output,FALSE,nullptr);
        list->RSSetViewports(1,&viewport); list->RSSetScissorRects(1,&scissor);
        list->SetGraphicsRootSignature(root.Get()); list->SetPipelineState(pipeline.Get());
        list->SetDescriptorHeaps(1,heaps);
        // The FE pass sets both matrices to identity and TextureOffset to zero.
        constexpr float uniforms[20]{1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
        list->SetGraphicsRoot32BitConstants(0,20,uniforms,0);
        list->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        list->IASetVertexBuffers(0,1,&vb); list->IASetIndexBuffer(&ib);
        // Preserve alpha order. Equal adjacent texture views share a draw.
        for (UINT i=0;i<quads.size();) {
            UINT end=i+1;
            while (end<quads.size() && quads[i].texture.descriptor.ptr==quads[end].texture.descriptor.ptr) ++end;
            list->SetGraphicsRootDescriptorTable(1,gpu);
            list->DrawIndexedInstanced(6*(end-i),1,i*6,0,0);
            i=end;
            gpu.ptr+=step;
        }
    }
};
} // namespace native_scene

