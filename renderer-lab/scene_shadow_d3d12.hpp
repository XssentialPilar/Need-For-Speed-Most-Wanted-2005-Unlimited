#pragma once
#include "scene_shadow_state.hpp"
#include "scene_shadow_layer_merge.hpp"
#include <deque>

namespace scene_shadow {
inline constexpr GUID CachedGeometry{0x4773c9f2,0xf463,0x4c8b,{0x9f,0xd6,0xa4,0x2c,0x37,0x28,0xcd,0x1a}};

class Pass {
    struct Geometry {
        Com<ID3D12Resource> gpu, upload;
        Com<IDirect3DVertexBuffer9> cacheOwner;
        UINT vertices=0, indices=0;
    };
    struct Frame {
        Com<ID3D12DescriptorHeap> dsv;
        Com<ID3D12PipelineState> pipeline;
        D3D12_GRAPHICS_PIPELINE_STATE_DESC key{};
        std::deque<Geometry> meshes;
    };
    std::array<Frame,3> frames;
    Com<ID3D12RootSignature> root;
    scene_hud::NativeHudPass submission;
public:
    explicit Pass(ID3D12Device* owner) : submission(owner) {
        Require(owner->CreateRootSignature(0,ShadowRoot,sizeof(ShadowRoot),__uuidof(ID3D12RootSignature),
            root.AsVoid()),"Create shadow root signature");
        for (auto& f:frames) movie_pass::MakeHeap12(owner,D3D12_DESCRIPTOR_HEAP_TYPE_DSV,
                                                  D3D12_DESCRIPTOR_HEAP_FLAG_NONE,f.dsv);
    }
    ID3D12Device* Device() const { return submission.Device(); }
    bool Draw(scene_hud::Interop* interop, IDirect3DSurface9* color, const D3DSURFACE_DESC& cd,
              IDirect3DSurface9* depth, const D3DSURFACE_DESC& dd, const State& s,
              const std::vector<Mesh>& meshes, bool& executed) {
        scene_hud::TargetLease ds(interop,depth,submission.Queue());
        const auto desc=ds.resource->GetDesc();
        const auto format=DepthFormat(dd.Format,desc.Format);
        if (format==DXGI_FORMAT_UNKNOWN || desc.Dimension!=D3D12_RESOURCE_DIMENSION_TEXTURE2D ||
            desc.DepthOrArraySize!=1 || desc.MipLevels!=1 || desc.Width!=cd.Width ||
            desc.Height!=cd.Height || !(desc.Flags&D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL) ||
            (desc.SampleDesc.Count>1 && !s.multisample)) return false;
        Frame* active=nullptr;
        const bool drawn=submission.DrawSurface(interop,color,cd,[&](unsigned slot,ID3D12GraphicsCommandList* cmd,
            DXGI_FORMAT colorFormat,DXGI_SAMPLE_DESC samples,D3D12_CPU_DESCRIPTOR_HANDLE rtv,ID3D12Resource*) {
            if (desc.SampleDesc.Count!=samples.Count || desc.SampleDesc.Quality!=samples.Quality)
                throw std::invalid_argument("Mismatched shadow surfaces");
            active=&frames[slot];
            auto& f=*active;
            f.meshes.clear();
            for (const auto& m:meshes) LoadGeometry(m,cmd,f.meshes.emplace_back());
            PreparePipeline(f,colorFormat,format,samples,s);
            D3D12_DEPTH_STENCIL_VIEW_DESC view{};
            view.Format=format;
            view.ViewDimension=samples.Count==1?D3D12_DSV_DIMENSION_TEXTURE2D:D3D12_DSV_DIMENSION_TEXTURE2DMS;
            const auto dsv=f.dsv->GetCPUDescriptorHandleForHeapStart();
            Device()->CreateDepthStencilView(ds.resource.Get(),&view,dsv);
            const D3D12_VIEWPORT vp{float(s.viewport.X),float(s.viewport.Y),float(s.viewport.Width),
                                    float(s.viewport.Height),s.viewport.MinZ,s.viewport.MaxZ};
            cmd->RSSetViewports(1,&vp);
            cmd->RSSetScissorRects(1,&s.clip);
            cmd->OMSetRenderTargets(1,&rtv,FALSE,&dsv);
            cmd->SetPipelineState(f.pipeline.Get());
            cmd->SetGraphicsRootSignature(root.Get());
            cmd->SetGraphicsRoot32BitConstants(0,18,s.constants,0);
            cmd->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
            for (const auto& m:f.meshes) {
                const auto base=m.gpu->GetGPUVirtualAddress();
                const D3D12_VERTEX_BUFFER_VIEW vb{base,m.vertices*12,12};
                const D3D12_INDEX_BUFFER_VIEW ib{base+vb.SizeInBytes,m.indices*2,DXGI_FORMAT_R16_UINT};
                cmd->IASetVertexBuffers(0,1,&vb);
                cmd->IASetIndexBuffer(&ib);
                cmd->DrawIndexedInstanced(m.indices,1,0,0,0);
            }
        },&ds,&executed,12);
        // Only publish successfully submitted uploads. The frame retains both
        // sides until its queue fence signals, even if a sector unloads first.
        if (drawn) for (const auto& m:active->meshes) if (m.cacheOwner.Get())
            m.cacheOwner->SetPrivateData(CachedGeometry,m.gpu.Get(),sizeof(IUnknown*),D3DSPD_IUNKNOWN);
        return drawn;
    }
private:
    void LoadGeometry(const Mesh& mesh,ID3D12GraphicsCommandList* cmd,Geometry& entry) {
        const auto size=SizeMesh(mesh);
        entry.vertices=mesh.vertexCount;
        entry.indices=mesh.indexCount;
        const UINT vb=size.vertices,ib=size.indices;
        DWORD bytes=sizeof(ID3D12Resource*);
        if (SUCCEEDED(mesh.vertices->GetPrivateData(CachedGeometry,entry.gpu.Put(),&bytes)) &&
            entry.gpu.Get() && entry.gpu->GetDesc().Width==vb+ib) {
            Com<ID3D12Device> cachedDevice;
            if (SUCCEEDED(entry.gpu->GetDevice(__uuidof(ID3D12Device), cachedDevice.AsVoid())) &&
                cachedDevice.Get() == Device()) return;
        }
        const auto info=movie_pass::Buffer12(vb+ib);
        movie_pass::CreateResource12(Device(),info,D3D12_HEAP_TYPE_DEFAULT,D3D12_RESOURCE_STATE_COPY_DEST,entry.gpu);
        movie_pass::CreateResource12(Device(),info,D3D12_HEAP_TYPE_UPLOAD,D3D12_RESOURCE_STATE_GENERIC_READ,entry.upload);
        D3D12_RANGE nothing{0,0};
        void* dst=nullptr;
        Require(entry.upload->Map(0,&nothing,&dst),"Map shadow upload");
        try {
            EngineGeometry::Upload(mesh, size, dst);
        } catch (...) {
            entry.upload->Unmap(0,&nothing);
            throw;
        }
        const D3D12_RANGE written{0,vb+ib};
        entry.upload->Unmap(0,&written);
        cmd->CopyBufferRegion(entry.gpu.Get(),0,entry.upload.Get(),0,vb+ib);
        movie_pass::Transition12(cmd,entry.gpu.Get(),D3D12_RESOURCE_STATE_COPY_DEST,
            D3D12_RESOURCE_STATE_VERTEX_AND_CONSTANT_BUFFER|D3D12_RESOURCE_STATE_INDEX_BUFFER);
        Com<IDirect3DVertexBuffer9> owner(mesh.vertices);
        entry.cacheOwner.Swap(owner);
    }
    void PreparePipeline(Frame& f,DXGI_FORMAT color,DXGI_FORMAT depth,DXGI_SAMPLE_DESC samples,const State& s) {
        static const D3D12_INPUT_ELEMENT_DESC layout{"POSITION",0,DXGI_FORMAT_R32G32B32_FLOAT,0,0,
                                                      D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA,0};
        D3D12_GRAPHICS_PIPELINE_STATE_DESC desc{};
        desc.pRootSignature=root.Get();
        desc.VS={ShadowVertex,sizeof(ShadowVertex)};
        desc.PS=s.marker?D3D12_SHADER_BYTECODE{ShadowMarker,sizeof(ShadowMarker)}:
                         D3D12_SHADER_BYTECODE{ShadowPixel,sizeof(ShadowPixel)};
        desc.InputLayout={&layout,1};
        desc.BlendState.RenderTarget[0].RenderTargetWriteMask=UINT8(s.mask);
        desc.RasterizerState.FillMode=D3D12_FILL_MODE_SOLID;
        desc.RasterizerState.CullMode=D3D12_CULL_MODE_NONE;
        desc.RasterizerState.DepthClipEnable=TRUE;
        desc.RasterizerState.DepthBias=IntegerDepthBias(s,depth);
        desc.RasterizerState.SlopeScaledDepthBias=s.slopeBias;
        desc.RasterizerState.MultisampleEnable=samples.Count>1;
        desc.DepthStencilState.DepthEnable=TRUE;
        desc.DepthStencilState.DepthWriteMask=s.depthWrite?D3D12_DEPTH_WRITE_MASK_ALL:D3D12_DEPTH_WRITE_MASK_ZERO;
        desc.DepthStencilState.DepthFunc=s.compare;
        desc.PrimitiveTopologyType=D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        desc.NumRenderTargets=1;
        desc.RTVFormats[0]=color;
        desc.DSVFormat=depth;
        desc.SampleDesc=samples;
        desc.SampleMask=s.sampleMask;
        if (f.pipeline.Get() && !std::memcmp(&desc,&f.key,sizeof(desc))) return;
        Require(Device()->CreateGraphicsPipelineState(&desc,__uuidof(ID3D12PipelineState),f.pipeline.AsVoid()),
                "Create shadow mesh pipeline");
        f.key=desc;
    }
};

class GameShadow {
public:
    bool Draw(IDirect3DDevice9* device,const std::vector<Mesh>& meshes, unsigned api = 12) noexcept {
        if (!device || meshes.empty()) return false;
        if (retryApi == api && GetTickCount64() < retryAfter) return false;
        lastError=S_FALSE;
        bool executed=false;
        try {
            State s{};
            if (!CaptureState(device,s)) return false;
            Com<scene_hud::Interop> interop;
            if (FAILED(device->QueryInterface(scene_hud::InteropId,interop.AsVoid()))) return false;
            Com<IDirect3DSurface9> color,depth;
            D3DSURFACE_DESC cd{},dd{};
            Require(device->GetRenderTarget(0,color.Put()),"Read shadow color");
            Require(device->GetDepthStencilSurface(depth.Put()),"Read shadow depth");
            Require(color->GetDesc(&cd),"Describe shadow color");
            Require(depth->GetDesc(&dd),"Describe shadow depth");
            Com<ID3D12Device> owner;
            Require(interop->GetD3D12Device(__uuidof(ID3D12Device),owner.AsVoid()),"Get shadow device");
            if (api != 12) {
                if (!SupportsLayer(s,cd,dd)) return false;
                if (!layer || layer->Device() != owner.Get() || layer->Api() != api)
                    layer = std::make_unique<LayerPass>(owner.Get(), api);
                const bool result=layer->Draw(interop.Get(),color.Get(),cd,depth.Get(),dd,s,meshes,executed);
                if (result) lastError=S_OK;
                return result;
            }
            if (!pass || pass->Device()!=owner.Get()) pass=std::make_unique<Pass>(owner.Get());
            const bool result=pass->Draw(interop.Get(),color.Get(),cd,depth.Get(),dd,s,meshes,executed);
            if (result) lastError=S_OK;
            return result;
        } catch (const movie_pass::D3DError& error) {
            lastError=error.Code();
        } catch (...) { lastError=E_FAIL; }
        retryApi=api;
        retryAfter=GetTickCount64()+1500;
        // A lost device after ExecuteCommandLists must never replay the same
        // batch on D3D9. The regular device-reset path retires the pass.
        return executed;
    }
    HRESULT LastError() const { return lastError; }
    void Reset() { pass.reset(); layer.reset(); retryAfter=0; lastError=S_OK; }
private:
    std::unique_ptr<Pass> pass;
    std::unique_ptr<LayerPass> layer;
    HRESULT lastError=S_OK;
    UINT64 retryAfter{};
    unsigned retryApi{};
};
} // namespace scene_shadow
