#pragma once

#include "../movies/movie_dxgi_present.hpp"
#include "../materials/material_layout12.hpp"
#include "../materials/material_pack12.hpp"
#include "../materials/material_root12.hpp"
#include "native_camera_targets12.hpp"
#include "native_texture_stream12.hpp"
#include "native_solid12.hpp"
#include "native_frontend12.hpp"
#include "native_sky12.hpp"
#include <deque>
#include <map>
#include <algorithm>
#include <dxgi1_6.h>
#include <d3d12sdklayers.h>

namespace native_scene {
inline bool NativeHeadless() {
    return GetEnvironmentVariableW(L"UNLIMITED_NATIVE_HEADLESS",nullptr,0)!=0;
}
// PC 1.3 material constructor creates 102 of these CPU-side entries per effect.
// The final word is reserved for the original effect handle.
struct EngineSemantic {
    char name[32];
    std::uint32_t hash;
    std::uint32_t legacyHandle;
};
static_assert(sizeof(EngineSemantic) == 0x28);
using EngineSemantics = std::array<EngineSemantic,102>;

// The retail CPU profile controls environmental inputs even before objects are drawn.
// Native submission requires independent coverage of every pass in the technique.
enum class TechniqueUse { EngineProfile, NativeDraw };
// PC 1.3's shadow-map families number the two sets of quality tiers 1..3 and 4..6.
struct MaterialTechnique12 {
    UINT ordinal{}, shader{}, shadow{}, passCount{};
    std::string name;
    std::vector<bool> present;
    unsigned programmable{},prepared{};
};

// Owns the DXGI output and scene depth. No image or queue is imported from another renderer.
class Display12 {
    template<class T> using Com = movie_pass::Com<T>;
    Com<IDXGIAdapter1> adapter;
    Com<ID3D12Device> device;
    Com<ID3D12CommandQueue> queue;
    Com<IDXGISwapChain3> swap;
    Com<ID3D12DescriptorHeap> colors, depths;
    std::array<Com<ID3D12Resource>, 2> buffers;
    Com<ID3D12Resource> depth;
    Com<ID3D12CommandAllocator> allocator;
    Com<ID3D12GraphicsCommandList> commands;
    Com<ID3D12Fence> fence;
    Com<ID3D12RootSignature> materialRoot;
    Com<ID3D12InfoQueue> validation;
    Com<ID3D12QueryHeap> visibilityQueries;
    Com<ID3D12Resource> visibilityResults;
    std::unique_ptr<CameraTargets12> cameraTargets;
    struct CameraFrame {
        // The engine supplies row-major view, projection and their product.
        std::array<float,16> view,projection,viewProjection;
    };
    static_assert(sizeof(CameraFrame)==192);
    Com<ID3D12Resource> cameraConstants;
    Com<ID3D12DescriptorHeap> cameraViews;
    Com<ID3D12Resource> quadVertices,quadIndices;
    bool capturedFrontEnd{},capturedFirstDraw{},skyPresented{};
    Sky12 sky;
    UINT64 submitted{};
    struct MaterialPass {
        UINT technique, pass;
        std::vector<std::pair<UINT,std::string>> parameters;
        Com<ID3D12PipelineState> pipeline;
    };
    std::array<std::deque<MaterialPass>,31> pipelines;
    std::array<std::map<UINT,MaterialTechnique12>,31> techniques;
    using Values=std::map<std::string,std::vector<unsigned char>,std::less<>>;
    std::array<Values,31> globalValues;
public:
    std::vector<unsigned char>* FindGlobal(UINT slot,const char* name) {
        auto& values=globalValues.at(slot);
        const auto found=values.find(name);
        return found==values.end() ? nullptr : &found->second;
    }
private:
    std::mutex geometryMutex;
    std::map<const void*,std::unique_ptr<Solid12>> solids;
public:
    TextureStream12 textures;
    FrontEnd12 frontEnd;
    bool HasSolid(const void* key) {
        std::lock_guard<std::mutex> guard(geometryMutex);
        return solids.count(key)!=0;
    }
    size_t SolidCount() {
        std::lock_guard<std::mutex> guard(geometryMutex);
        return solids.size();
    }
    void RemoveSolid(const void* key) {
        std::lock_guard<std::mutex> guard(geometryMutex);
        solids.erase(key);
    }
    void StoreSolid(const void* key,std::unique_ptr<Solid12> solid,const UINT16* indices,UINT count,
                    const std::vector<GeometrySpan>& streams) {
        std::lock_guard<std::mutex> guard(geometryMutex);
        solid->Upload(device.Get(),textures,indices,count,streams);
        solids[key]=std::move(solid);
    }
    DXGI_ADAPTER_DESC1 identity{};
    std::vector<DXGI_MODE_DESC> modes;
    std::array<MaterialLayout12, 2> standardInputs;
    std::array<MaterialLayout12, 31> materialInputs;

    const MaterialTechnique12* SelectTechnique(UINT slot, unsigned family, unsigned detail, int shaderLimit, TechniqueUse use=TechniqueUse::NativeDraw) const {
        const bool tiered=slot==0 || slot==1 || slot==3 || slot==4 || slot==5 || slot==18;
        const MaterialTechnique12* selected=nullptr;
        unsigned selectedTier=0;
        for (const auto& candidate : techniques.at(slot)) {
            const auto& t=candidate.second;
            const UINT covered=use==TechniqueUse::EngineProfile ? t.programmable : t.prepared;
            if (!t.passCount || covered!=t.passCount || (shaderLimit>=0 && t.shader>static_cast<UINT>(shaderLimit))) continue;
            unsigned tier=0;
            if (tiered && t.shadow) {
                const unsigned group=(t.shadow-1)/3+1;
                if (family!=group) continue;
                tier=(t.shadow-1)%3+1;
                if (tier>detail) continue;
            }
            if (!selected || tier>selectedTier || (tier==selectedTier && t.shader>selected->shader)) {
                selected=&t;
                selectedTier=tier;
            }
        }
        return selected;
    }

    bool SupportsNativePasses(UINT slot,UINT ordinal,const MaterialTechnique12* choice) const {
        if (!choice || slot>=techniques.size()) return false;
        const auto& records=techniques[slot];
        const auto it=records.find(ordinal);
        if (it==records.end() || &it->second!=choice) return false;
        const auto& t=it->second;
        return t.passCount && t.prepared==t.passCount;
    }

    void ValidateTechniques() const {
        for (const auto& slot : techniques) {
            for (const auto& entry : slot) {
                const auto& present=entry.second.present;
                if (std::find(present.begin(),present.end(),false)!=present.end())
                    throw std::runtime_error("Incomplete technique in native material pack");
            }
        }
    }

    bool SupportsFormat(DXGI_FORMAT format, UINT flags) const {
        D3D12_FEATURE_DATA_FORMAT_SUPPORT support{format,{},{}};
        movie_pass::Require(device->CheckFeatureSupport(D3D12_FEATURE_FORMAT_SUPPORT,&support,sizeof(support)),
                            "Query scene format capabilities");
        return (support.Support1 & flags)==flags;
    }

    UINT SampleLevels(DXGI_FORMAT format, UINT samples) const {
        D3D12_FEATURE_DATA_MULTISAMPLE_QUALITY_LEVELS query{format,samples,D3D12_MULTISAMPLE_QUALITY_LEVELS_FLAG_NONE,0};
        movie_pass::Require(device->CheckFeatureSupport(D3D12_FEATURE_MULTISAMPLE_QUALITY_LEVELS,&query,sizeof(query)),
                            "Query multisample quality levels");
        return query.NumQualityLevels;
    }

    void CreateVisibilityQueries() {
        D3D12_QUERY_HEAP_DESC desc{D3D12_QUERY_HEAP_TYPE_OCCLUSION,4,0};
        movie_pass::Require(device->CreateQueryHeap(&desc,__uuidof(ID3D12QueryHeap),visibilityQueries.AsVoid()),
                            "Create visibility query heap");
        movie_pass::CreateResource12(device.Get(),movie_pass::Buffer12(sizeof(UINT64)*desc.Count),
            D3D12_HEAP_TYPE_READBACK,D3D12_RESOURCE_STATE_COPY_DEST,visibilityResults);
    }

    void WaitForQueue() {
        movie_pass::Require(queue->Signal(fence.Get(),++submitted),"Signal scene queue");
        movie_pass::Require(fence->SetEventOnCompletion(submitted,nullptr),"Retire scene queue");
        movie_pass::Require(device->GetDeviceRemovedReason(),"Check scene device");
    }

    void WriteFrameCameras(const std::array<const float*,24>& matrices) {
        constexpr UINT step=D3D12_CONSTANT_BUFFER_DATA_PLACEMENT_ALIGNMENT;
        if (!cameraConstants.Get()) {
            movie_pass::CreateResource12(device.Get(),movie_pass::Buffer12(matrices.size()*step),
                D3D12_HEAP_TYPE_UPLOAD,D3D12_RESOURCE_STATE_GENERIC_READ,cameraConstants);
            movie_pass::MakeHeap12(device.Get(),D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV,
                D3D12_DESCRIPTOR_HEAP_FLAG_NONE,cameraViews,UINT(matrices.size()));
            auto handle=cameraViews->GetCPUDescriptorHandleForHeapStart();
            for (UINT view=0;view<matrices.size();++view) {
                const D3D12_CONSTANT_BUFFER_VIEW_DESC desc{cameraConstants->GetGPUVirtualAddress()+step*view,step};
                device->CreateConstantBufferView(&desc,handle);
                handle.ptr+=device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
            }
        }
        // PresentStartupClear retires the previous frame before this upload is reused.
        BYTE* mapped=nullptr;
        const D3D12_RANGE noRead{0,0};
        movie_pass::Require(cameraConstants->Map(0,&noRead,(void**)&mapped),"Map frame cameras");
        std::memset(mapped,0,matrices.size()*step);
        for (UINT view=0;view<matrices.size();++view) if (matrices[view])
            std::memcpy(mapped+step*view,matrices[view],sizeof(CameraFrame));
        cameraConstants->Unmap(0,nullptr);
    }

    void SetCameraSurfaces(const EngineCameraSurfaces& views,unsigned shadowFamily,FILE* log) {
        const auto main=buffers[0]->GetDesc();
        for (unsigned slot : {0u,2u}) {
            if (views[slot].width!=main.Width || views[slot].height!=main.Height)
                throw std::runtime_error("Camera does not match the active swap chain");
        }
        auto replacement=std::make_unique<CameraTargets12>();
        replacement->Create(device.Get(),views,shadowFamily,depth.Get());
        Com<ID3D12Resource> probe,stamps;
        if (validation.Get()) {
            const auto desc=movie_pass::Buffer12(11*D3D12_TEXTURE_DATA_PLACEMENT_ALIGNMENT);
            movie_pass::CreateResource12(device.Get(),desc,D3D12_HEAP_TYPE_READBACK,D3D12_RESOURCE_STATE_COPY_DEST,probe);
            movie_pass::CreateResource12(device.Get(),desc,D3D12_HEAP_TYPE_UPLOAD,D3D12_RESOURCE_STATE_GENERIC_READ,stamps);
            BYTE* mapped=nullptr;
            const D3D12_RANGE noRead{0,0};
            movie_pass::Require(stamps->Map(0,&noRead,reinterpret_cast<void**>(&mapped)),"Map camera test texels");
            for (UINT i=0;i<11;++i) {
                const UINT pixel=i<<16;
                std::memcpy(mapped+i*D3D12_TEXTURE_DATA_PLACEMENT_ALIGNMENT,&pixel,sizeof(pixel));
            }
            stamps->Unmap(0,nullptr);
        }
        movie_pass::Require(allocator->Reset(),"Reset camera setup allocator");
        movie_pass::Require(commands->Reset(allocator.Get(),nullptr),"Record camera setup");
        replacement->Initialize(commands.Get(),probe.Get(),stamps.Get());
        movie_pass::Require(commands->Close(),"Close camera setup");
        ID3D12CommandList* lists[]{commands.Get()};
        queue->ExecuteCommandLists(1,lists);
        WaitForQueue();
        if (probe.Get()) {
            CameraTargets12::CheckProbe(probe.Get());
            if (log) std::fprintf(log,"Camera readback: 9/9 offscreen color views matched, including 6 independent cube faces\n");
        }
        cameraTargets.swap(replacement);
    }

    void CreateQuadBatch(UINT quads) {
        if (!quads || quads>16384) throw std::invalid_argument("Invalid 16-bit quad capacity");
        movie_pass::CreateResource12(device.Get(),movie_pass::Buffer12((quads*4+10)*24),
            D3D12_HEAP_TYPE_UPLOAD,D3D12_RESOURCE_STATE_GENERIC_READ,quadVertices);
        movie_pass::CreateResource12(device.Get(),movie_pass::Buffer12(quads*6*sizeof(UINT16)),
            D3D12_HEAP_TYPE_UPLOAD,D3D12_RESOURCE_STATE_GENERIC_READ,quadIndices);
        UINT16* indices=nullptr;
        const D3D12_RANGE noRead{0,0};
        movie_pass::Require(quadIndices->Map(0,&noRead,reinterpret_cast<void**>(&indices)),"Map quad indices");
        for (UINT i=0;i<quads;++i) {
            constexpr UINT winding[]{3,0,1,1,2,3};
            for (UINT corner : winding) *indices++=static_cast<UINT16>(4*i+corner);
        }
        quadIndices->Unmap(0,nullptr);
    }

    void CheckDiagnostics(FILE* log) {
        if (!validation.Get()) return;
        const auto count=validation->GetNumStoredMessagesAllowedByRetrievalFilter();
        unsigned warnings=0, errors=0;
        for (UINT64 i=0; i<count; ++i) {
            SIZE_T bytes=0;
            movie_pass::Require(validation->GetMessage(i,nullptr,&bytes),"Measure D3D12 validation message");
            std::vector<BYTE> buffer(bytes);
            auto* message=reinterpret_cast<D3D12_MESSAGE*>(buffer.data());
            movie_pass::Require(validation->GetMessage(i,message,&bytes),"Read D3D12 validation message");
            if (message->Severity>D3D12_MESSAGE_SEVERITY_WARNING) continue;
            if (log) std::fprintf(log,"D3D12 validation %d: %s\n",int(message->ID),message->pDescription);
            if (message->Severity==D3D12_MESSAGE_SEVERITY_WARNING) ++warnings;
            else ++errors;
        }
        if (log) std::fprintf(log,"D3D12 validation: %u warnings, %u errors\n",warnings,errors);
        validation->ClearStoredMessages();
        if (errors) throw std::runtime_error("D3D12 validation reported an error");
    }

    // Validates the shader and vertex layout. Blend and depth variants depend on the draw.
    size_t PrepareMaterial(UINT slot, const StoredPass& pass, const EngineSemantics& semantics,bool metadataOnly=false) {
        for (const auto& value : pass.globals)
            if (!globalValues.at(slot).emplace(value.name,value.initial).second)
                throw std::runtime_error("Duplicate effect global");
        auto [it,inserted]=techniques.at(slot).try_emplace(pass.techniqueIndex);
        auto& t=it->second;
        if (inserted) {
            t.ordinal=pass.techniqueIndex; t.name=pass.technique;
            t.shader=pass.shaderLevel; t.shadow=pass.shadowLevel; t.passCount=pass.passCount;
            t.present.resize(t.passCount);
        }
        if (t.shader!=pass.shaderLevel || t.shadow!=pass.shadowLevel || t.name!=pass.technique ||
            t.passCount!=pass.passCount || pass.index>=t.passCount || t.present[pass.index])
            throw std::runtime_error("Conflicting technique metadata");
        t.present[pass.index]=true;
        auto& compiled = pipelines.at(slot);
        auto& entry=compiled.emplace_back();
        entry.technique=pass.techniqueIndex;
        entry.pass=pass.index;
        for (const auto& parameter : pass.parameters) {
            std::uint32_t hash = UINT32_MAX;
            for (const unsigned char c : parameter.semantic) hash = hash * 33 + c;
            for (size_t i = 0; i < semantics.size(); ++i) {
                const auto& semantic = semantics[i];
                if (semantic.hash != hash) continue;
                const auto length = strnlen(semantic.name,sizeof(semantic.name));
                if (parameter.semantic.size() != length || parameter.semantic.compare(0,length,semantic.name,length))
                    throw std::runtime_error("Conflicting engine material semantic hash");
                entry.parameters.emplace_back(static_cast<UINT>(i),parameter.name);
                break;
            }
        }
        if (!pass.vertex.empty()) ++t.programmable;
        if (metadataOnly) {
            // These techniques are implemented in the independent DXBC / SPIR-V
            // pipelines. Other source techniques only inform CPU profile selection.
            if (pass.technique=="world" && !pass.vertex.empty() &&
                ((slot==19 && t.passCount==3) || (slot==9 && t.passCount==1))) ++t.prepared;
            return entry.parameters.size();
        }
        if (pass.vertex.empty()) return entry.parameters.size();
        if (slot==19) sky.Prepare(device.Get(),pass,materialInputs.at(slot));
        if (slot==9 && pass.technique=="world" && pass.index==0) frontEnd.Prepare(device.Get(),pass,materialInputs.at(slot));
        if (!materialRoot.Get()) CreateMaterialRoot12(device.Get(),materialRoot);
        D3D12_GRAPHICS_PIPELINE_STATE_DESC desc{};
        desc.pRootSignature=materialRoot.Get();
        desc.VS={pass.vertex.data(),pass.vertex.size()};
        desc.PS={pass.pixel.data(),pass.pixel.size()};
        desc.InputLayout=materialInputs.at(slot).View();
        desc.SampleMask=UINT_MAX;
        desc.RasterizerState.FillMode=D3D12_FILL_MODE_SOLID;
        desc.RasterizerState.CullMode=D3D12_CULL_MODE_NONE;
        desc.RasterizerState.DepthClipEnable=TRUE;
        desc.PrimitiveTopologyType=D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        desc.NumRenderTargets=1;
        desc.RTVFormats[0]=DXGI_FORMAT_R8G8B8A8_UNORM;
        desc.DSVFormat=DXGI_FORMAT_D32_FLOAT;
        desc.BlendState.RenderTarget[0].RenderTargetWriteMask=D3D12_COLOR_WRITE_ENABLE_ALL;
        desc.SampleDesc.Count=1;
        movie_pass::Require(device->CreateGraphicsPipelineState(&desc,__uuidof(ID3D12PipelineState),
            entry.pipeline.AsVoid()),"Create material pipeline with engine vertex streams");
        ++t.prepared;
        return entry.parameters.size();
    }

    void ReadStandardInputs() {
        MaterialLayout12 world, screen;
        world.Append(2,0); world.Append(2,1); world.Append(4,2); world.Append(1,3);
        screen.Append(3,10); screen.Append(4,2); screen.Append(1,3);
        standardInputs = {world, screen};
    }

    void Open() {
        using movie_pass::Require;
        const bool validate=GetEnvironmentVariableW(L"UNLIMITED_D3D12_VALIDATION",nullptr,0)!=0;
        if (validate) {
            Com<ID3D12Debug> debug;
            Require(D3D12GetDebugInterface(__uuidof(ID3D12Debug),debug.AsVoid()),"Open D3D12 debug layer");
            debug->EnableDebugLayer();
        }
        Com<IDXGIFactory1> factory;
        Require(CreateDXGIFactory1(__uuidof(IDXGIFactory1), factory.AsVoid()), "Create graphics factory");
        Com<IDXGIFactory6> preferred;
        factory->QueryInterface(__uuidof(IDXGIFactory6), preferred.AsVoid());
        for (UINT i = 0;; ++i) {
            auto result = preferred.Get() ? preferred->EnumAdapterByGpuPreference(i,
                DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE, __uuidof(IDXGIAdapter1), adapter.AsVoid())
                : factory->EnumAdapters1(i, adapter.Put());
            if (result == DXGI_ERROR_NOT_FOUND) throw std::runtime_error("No hardware Direct3D 12 adapter");
            Require(result, "Enumerate graphics adapter");
            Require(adapter->GetDesc1(&identity), "Read graphics adapter");
            if (!(identity.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) && SUCCEEDED(D3D12CreateDevice(
                adapter.Get(), D3D_FEATURE_LEVEL_11_0, __uuidof(ID3D12Device), device.AsVoid()))) break;
        }
        D3D12_COMMAND_QUEUE_DESC desc{};
        if (validate) Require(device->QueryInterface(__uuidof(ID3D12InfoQueue),validation.AsVoid()),"Get D3D12 validation queue");
        D3D12_FEATURE_DATA_FORMAT_SUPPORT color{DXGI_FORMAT_B8G8R8A8_UNORM,{},{}};
        Require(device->CheckFeatureSupport(D3D12_FEATURE_FORMAT_SUPPORT,&color,sizeof(color)),"Query packed vertex color support");
        if (!(color.Support1&D3D12_FORMAT_SUPPORT1_IA_VERTEX_BUFFER)) throw std::runtime_error("Packed BGRA vertex input unavailable");
        desc.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
        Require(device->CreateCommandQueue(&desc, __uuidof(ID3D12CommandQueue), queue.AsVoid()), "Create scene queue");
        textures.Open(device.Get(),queue.Get(),validate);
        ReadModes(factory.Get());
    }
    void ReadModes(IDXGIFactory1* factory) {
        using movie_pass::Require;
        // Hybrid laptops can render on a GPU whose outputs belong to the integrated adapter.
        const auto primary = MonitorFromPoint(POINT{0,0}, MONITOR_DEFAULTTOPRIMARY);
        Com<IDXGIAdapter1> displayAdapter;
        for (UINT i = 0;; ++i) {
            const auto result = factory->EnumAdapters1(i, displayAdapter.Put());
            if (result == DXGI_ERROR_NOT_FOUND) break;
            Require(result, "Enumerate display adapter");
            Com<IDXGIOutput> output;
            for (UINT j = 0;; ++j) {
                const auto next = displayAdapter->EnumOutputs(j, output.Put());
                if (next == DXGI_ERROR_NOT_FOUND) break;
                Require(next, "Enumerate display output");
                DXGI_OUTPUT_DESC out{};
                Require(output->GetDesc(&out), "Read display output");
                if (out.Monitor != primary || !out.AttachedToDesktop) continue;
                UINT count = 0;
                Require(output->GetDisplayModeList(DXGI_FORMAT_R8G8B8A8_UNORM, 0, &count, nullptr), "Count display modes");
                modes.resize(count);
                if (count) Require(output->GetDisplayModeList(DXGI_FORMAT_R8G8B8A8_UNORM, 0, &count, modes.data()), "Read display modes");
                modes.resize(count);
                return;
            }
        }
    }

    void Attach(HWND window, UINT width, UINT height) {
        using movie_pass::Require;
        if (!IsWindow(window) || !width || !height) throw std::invalid_argument("Missing game window or viewport");
        if (!NativeHeadless()) {
            Com<IDXGISwapChain1> base;
            movie_pass::CreateMovieSwapChain(adapter.Get(), queue.Get(), window, {width, height}, base);
            Require(base->QueryInterface(__uuidof(IDXGISwapChain3), swap.AsVoid()), "Acquire scene swap chain");
        }
        movie_pass::MakeHeap12(device.Get(), D3D12_DESCRIPTOR_HEAP_TYPE_RTV, D3D12_DESCRIPTOR_HEAP_FLAG_NONE, colors, 2);
        auto handle = colors->GetCPUDescriptorHandleForHeapStart();
        for (UINT i = 0; i < buffers.size(); ++i) {
            if (swap.Get()) {
                Require(swap->GetBuffer(i, __uuidof(ID3D12Resource), buffers[i].AsVoid()), "Acquire scene buffer");
            } else {
                if (i) break;
                auto color=movie_pass::Texture12({width,height},DXGI_FORMAT_R8G8B8A8_UNORM,D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET);
                D3D12_HEAP_PROPERTIES local{};
                local.Type=D3D12_HEAP_TYPE_DEFAULT;
                local.CreationNodeMask=local.VisibleNodeMask=1;
                D3D12_CLEAR_VALUE black{};
                black.Format=color.Format;
                black.Color[3]=1;
                Require(device->CreateCommittedResource(&local,D3D12_HEAP_FLAG_NONE,&color,D3D12_RESOURCE_STATE_COMMON,
                    &black,__uuidof(ID3D12Resource),buffers[i].AsVoid()),"Offscreen D3D12 color");
            }
            device->CreateRenderTargetView(buffers[i].Get(), nullptr, handle);
            handle.ptr += device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
        }
        auto desc = buffers[0]->GetDesc();
        desc.Format = DXGI_FORMAT_R32_TYPELESS;
        desc.Flags = D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL;
        D3D12_CLEAR_VALUE clear{};
        clear.Format = DXGI_FORMAT_D32_FLOAT;
        clear.DepthStencil.Depth = 1.f;
        D3D12_HEAP_PROPERTIES heap{};
        heap.Type = D3D12_HEAP_TYPE_DEFAULT;
        heap.CreationNodeMask = heap.VisibleNodeMask = 1;
        Require(device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc, D3D12_RESOURCE_STATE_DEPTH_WRITE,
            &clear, __uuidof(ID3D12Resource), depth.AsVoid()), "Create sampleable scene depth");
        movie_pass::MakeHeap12(device.Get(), D3D12_DESCRIPTOR_HEAP_TYPE_DSV, D3D12_DESCRIPTOR_HEAP_FLAG_NONE, depths);
        D3D12_DEPTH_STENCIL_VIEW_DESC view{};
        view.Format = clear.Format;
        view.ViewDimension = D3D12_DSV_DIMENSION_TEXTURE2D;
        device->CreateDepthStencilView(depth.Get(), &view, depths->GetCPUDescriptorHandleForHeapStart());
        Require(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, __uuidof(ID3D12CommandAllocator),
            allocator.AsVoid()), "Create startup allocator");
        Require(device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, allocator.Get(), nullptr,
            __uuidof(ID3D12GraphicsCommandList), commands.AsVoid()), "Create startup command list");
        Require(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, __uuidof(ID3D12Fence), fence.AsVoid()), "Create scene fence");
    }

    bool SkyPresented() const { return skyPresented; }
    bool InterfaceReadback() const { return capturedFirstDraw; }
    bool filmReadback{};
    void PresentBootFrame(FILE* log,bool verifyFilm=false,bool movieActive=false) {
        movie_pass::Require(allocator->Reset(),"Reset boot frame allocator");
        movie_pass::Require(commands->Reset(allocator.Get(),nullptr),"Reset boot frame list");
        PresentStartupClear(log,nullptr,nullptr,verifyFilm,movieActive);
    }

    void DrawSkyLayer(const void* owner,const SkyFrame12& frame,FILE* log) {
        std::lock_guard<std::mutex> guard(geometryMutex);
        const auto found=solids.find(owner);
        if (found==solids.end()) throw std::runtime_error("Visible skydome was unloaded");
        movie_pass::Require(allocator->Reset(),"Reset sky command allocator");
        movie_pass::Require(commands->Reset(allocator.Get(),nullptr),"Begin sky commands");
        PresentStartupClear(log,found->second.get(),&frame);
    }

    void PresentStartupClear(FILE* log=nullptr,const Solid12* dome=nullptr,const SkyFrame12* skyFrame=nullptr,bool verifyFilm=false,bool movieActive=false) {
        using movie_pass::Require;
        const UINT i = swap.Get() ? swap->GetCurrentBackBufferIndex() : 0;
        auto rtv = colors->GetCPUDescriptorHandleForHeapStart();
        rtv.ptr += i * device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
        const auto dsv = depths->GetCPUDescriptorHandleForHeapStart();
        const float black[4]{0.f, 0.f, 0.f, 1.f};
        movie_pass::Transition12(commands.Get(), buffers[i].Get(), D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_RENDER_TARGET);
        commands->ClearRenderTargetView(rtv, black, 0, nullptr);
        commands->ClearDepthStencilView(dsv, D3D12_CLEAR_FLAG_DEPTH, 1.f, 0, 0, nullptr);
        const auto desc=buffers[i]->GetDesc();
        UINT skyDraws=0;
        if (dome) skyDraws=sky.Record(device.Get(),commands.Get(),*dome,*skyFrame,rtv,UINT(desc.Width),desc.Height);
        else frontEnd.Record(device.Get(),commands.Get(),quadVertices.Get(),quadIndices.Get(),UINT(desc.Width),desc.Height,rtv);
        Com<ID3D12Resource> readback;
        D3D12_PLACED_SUBRESOURCE_FOOTPRINT fp{};
        const bool sampleFE=!movieActive && !dome && frontEnd.Count() && (!capturedFirstDraw || (!capturedFrontEnd && frontEnd.Count()>2));
        const bool inspectFE=sampleFE && (validation.Get() || GetEnvironmentVariableW(L"UNLIMITED_VERIFY_FE",nullptr,0));
        const bool inspectSky=dome && (validation.Get() || GetEnvironmentVariableW(L"UNLIMITED_VERIFY_SKY",nullptr,0));
        if (verifyFilm || inspectFE || inspectSky) {
            UINT64 bytes=0;
            device->GetCopyableFootprints(&desc,0,1,0,&fp,nullptr,nullptr,&bytes);
            movie_pass::CreateResource12(device.Get(),movie_pass::Buffer12(bytes),D3D12_HEAP_TYPE_READBACK,
                D3D12_RESOURCE_STATE_COPY_DEST,readback);
            movie_pass::Transition12(commands.Get(),buffers[i].Get(),D3D12_RESOURCE_STATE_RENDER_TARGET,D3D12_RESOURCE_STATE_COPY_SOURCE);
            D3D12_TEXTURE_COPY_LOCATION src{},dst{};
            src.pResource=buffers[i].Get(); src.Type=D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
            dst.pResource=readback.Get(); dst.Type=D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT; dst.PlacedFootprint=fp;
            commands->CopyTextureRegion(&dst,0,0,0,&src,nullptr);
        }
        movie_pass::Transition12(commands.Get(), buffers[i].Get(), readback.Get() ? D3D12_RESOURCE_STATE_COPY_SOURCE :
            D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PRESENT);
        Require(commands->Close(), "Close startup clear");
        ID3D12CommandList* lists[]{commands.Get()};
        queue->ExecuteCommandLists(1, lists);
        // Present the isolated sky checkpoint before reporting the unsupported world pass.
        const HRESULT presented = swap.Get() ? swap->Present(0, 0) : S_OK;
        Require(presented, "Present startup clear");
        WaitForQueue();
        if (readback.Get()) {
            const BYTE* pixels=nullptr;
            Require(readback->Map(0,nullptr,(void**)&pixels),"Read game front-end pixels");
            UINT lit=0,visible=0,low=255,high=0;
            for (UINT y=0;y<desc.Height;++y) {
                const auto* row=reinterpret_cast<const UINT*>(pixels+y*fp.Footprint.RowPitch);
                for (UINT x=0;x<desc.Width;++x) {
                    const auto rgb=row[x];
                    if (rgb&0xffffff) ++lit;
                    const UINT luma=54*(rgb&255)+183*((rgb>>8)&255)+19*((rgb>>16)&255);
                    if (luma>32*256) ++visible;
                    low=std::min(low,luma>>8);
                    high=std::max(high,luma>>8);
                }
            }
            if (verifyFilm) {
                filmReadback=lit>0;
                if (log) std::fprintf(log,"VP6 readback: %u nonblack pixels in %ux%u target\n",lit,UINT(desc.Width),desc.Height);
            } else if (dome || (!capturedFirstDraw && lit) || visible>desc.Width*desc.Height/40) {
                wchar_t temp[MAX_PATH]{};
                const DWORD length=GetTempPathW(MAX_PATH,temp);
                if (!length || length>=MAX_PATH) throw std::runtime_error("Missing capture directory");
                const wchar_t* imageName=dome ? L"native-sky.bmp" : (capturedFirstDraw ? L"native-front-end.bmp" : L"native-first-draw.bmp");
                std::ofstream file(std::filesystem::path(temp)/imageName,std::ios::binary);
                file.exceptions(std::ios::badbit|std::ios::failbit);
                BITMAPINFOHEADER header{};
                header.biSize=sizeof(header); header.biWidth=LONG(desc.Width); header.biHeight=-LONG(desc.Height);
                header.biPlanes=1; header.biBitCount=32; header.biSizeImage=UINT(desc.Width)*desc.Height*4;
                BITMAPFILEHEADER bmp{};
                bmp.bfType=0x4d42; bmp.bfOffBits=sizeof(bmp)+sizeof(header); bmp.bfSize=bmp.bfOffBits+header.biSizeImage;
                file.write((const char*)&bmp,sizeof(bmp)); file.write((const char*)&header,sizeof(header));
                std::vector<UINT> converted(size_t(desc.Width));
                for (UINT y=0;y<desc.Height;++y) {
                    const auto* row=reinterpret_cast<const UINT*>(pixels+y*fp.Footprint.RowPitch);
                    for (UINT x=0;x<desc.Width;++x) converted[x]=(row[x]&0xff00ff00)|((row[x]&255)<<16)|((row[x]>>16)&255);
                    file.write((const char*)converted.data(),converted.size()*4);
                }
                file.close();
                if (dome) {
                    if (log) std::fprintf(log,"Sky readback: %u indexed draw(s), %u nonblack and %u visible pixels in %ux%u scene target\n",
                        skyDraws,lit,visible,UINT(desc.Width),desc.Height);
                } else {
                    if (log) std::fprintf(log,"FE readback: %zu textured polygons, %u nonblack pixels in %ux%u image\n",
                        frontEnd.Count(),lit,UINT(desc.Width),desc.Height);
                    capturedFrontEnd=capturedFirstDraw;
                    capturedFirstDraw=true;
                }
            }
            const D3D12_RANGE noWrite{0,0};
            readback->Unmap(0,&noWrite);
            CheckDiagnostics(log);
            if (dome && (!skyDraws || !lit || low==high)) throw std::runtime_error("Invalid or uniform sky target");
        }
        frontEnd.Finish();
        skyPresented=dome!=nullptr;
        if (presented==DXGI_STATUS_OCCLUDED && GetEnvironmentVariableW(L"UNLIMITED_OFFSCREEN_TEST",nullptr,0)) {
            if (log && readback.Get()) std::fputs("D3D12 offscreen verification, swap chain occluded\n",log);
        } else if (presented!=S_OK) throw std::runtime_error("Startup swap chain was occluded");
    }
};

} // namespace native_scene
