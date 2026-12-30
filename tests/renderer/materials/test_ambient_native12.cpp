#include "../../../src/renderer/ambient/ambient_occlusion_commands12.hpp"
#include <algorithm>
#include <d3d12sdklayers.h>
#include <dxgi1_4.h>

using namespace ambient_occlusion;
using movie_pass::Require;

struct DebugLog {
    Com<ID3D12InfoQueue> queue;
    bool Errors() {
        if (!queue.Get()) return false;
        bool issue=false;
        for (UINT64 i=0; i<queue->GetNumStoredMessages(); ++i) {
            SIZE_T len=0;
            queue->GetMessage(i,nullptr,&len);
            std::vector<char> bytes(len);
            auto* message=reinterpret_cast<D3D12_MESSAGE*>(bytes.data());
            if (FAILED(queue->GetMessage(i,message,&len))) continue;
            if (message->Severity <= D3D12_MESSAGE_SEVERITY_ERROR) {
                std::fprintf(stderr,"D3D12: %s\n",message->pDescription);
                issue=true;
            }
        }
        return issue;
    }
};

int main() try {
    constexpr UINT width=320, height=240;
    const auto library=LoadLibraryExW(L"d3d12.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!library) throw std::runtime_error("D3D12 unavailable");
    const auto getDebug=reinterpret_cast<decltype(&D3D12GetDebugInterface)>(GetProcAddress(library,"D3D12GetDebugInterface"));
    Com<ID3D12Debug> debug;
    if (getDebug && SUCCEEDED(getDebug(__uuidof(ID3D12Debug),debug.AsVoid()))) debug->EnableDebugLayer();
    const auto createDevice=reinterpret_cast<decltype(&D3D12CreateDevice)>(GetProcAddress(library,"D3D12CreateDevice"));
    Com<ID3D12Device> device;
    Require(createDevice(nullptr,D3D_FEATURE_LEVEL_11_0,__uuidof(ID3D12Device),device.AsVoid()),"Create headless device");
    DebugLog debugLog;
    device->QueryInterface(__uuidof(ID3D12InfoQueue),debugLog.queue.AsVoid());
    Com<ID3D12CommandQueue> queue;
    const D3D12_COMMAND_QUEUE_DESC queueDesc{};
    Require(device->CreateCommandQueue(&queueDesc,__uuidof(ID3D12CommandQueue),queue.AsVoid()),"Producer queue");
    Com<ID3D12CommandAllocator> allocator;
    Com<ID3D12GraphicsCommandList> commands;
    Require(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,__uuidof(ID3D12CommandAllocator),
                                           allocator.AsVoid()),"Allocator");
    Require(device->CreateCommandList(0,D3D12_COMMAND_LIST_TYPE_DIRECT,allocator.Get(),nullptr,
                                      __uuidof(ID3D12GraphicsCommandList),commands.AsVoid()),"Command list");
    Require(commands->Close(),"Close initial list");
    Commands12 pass(device.Get(), queue.Get());
    Com<ID3D12Fence> completed;
    UINT64 generation = 0;
    Require(device->CreateFence(0,D3D12_FENCE_FLAG_NONE,__uuidof(ID3D12Fence),completed.AsVoid()),"Producer fence");

    auto image=[](DXGI_FORMAT format, D3D12_RESOURCE_FLAGS flags, UINT samples) {
        D3D12_RESOURCE_DESC desc{};
        desc.Dimension=D3D12_RESOURCE_DIMENSION_TEXTURE2D;
        desc.Width=width; desc.Height=height;
        desc.MipLevels=desc.DepthOrArraySize=1;
        desc.SampleDesc.Count=samples;
        desc.Format=format; desc.Flags=flags;
        return desc;
    };
    const auto copyDesc=image(DXGI_FORMAT_R8G8B8A8_UNORM,D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET,1);
    D3D12_PLACED_SUBRESOURCE_FOOTPRINT footprint{};
    UINT64 mappedSize{};
    device->GetCopyableFootprints(&copyDesc,0,1,0,&footprint,nullptr,nullptr,&mappedSize);
    Com<ID3D12Resource> staging, resolved;
    movie_pass::CreateResource12(device.Get(),movie_pass::Buffer12(mappedSize),D3D12_HEAP_TYPE_READBACK,
                                 D3D12_RESOURCE_STATE_COPY_DEST,staging);
    movie_pass::CreateResource12(device.Get(),copyDesc,D3D12_HEAP_TYPE_DEFAULT,D3D12_RESOURCE_STATE_COMMON,resolved);
    Com<ID3D12DescriptorHeap> depthHeap, colorHeap;
    movie_pass::MakeHeap12(device.Get(),D3D12_DESCRIPTOR_HEAP_TYPE_DSV,D3D12_DESCRIPTOR_HEAP_FLAG_NONE,depthHeap);
    movie_pass::MakeHeap12(device.Get(),D3D12_DESCRIPTOR_HEAP_TYPE_RTV,D3D12_DESCRIPTOR_HEAP_FLAG_NONE,colorHeap);
    const auto dsv=depthHeap->GetCPUDescriptorHandleForHeapStart();
    const auto rtv=colorHeap->GetCPUDescriptorHandleForHeapStart();
    const auto transition=[&](ID3D12Resource* resource,D3D12_RESOURCE_STATES before,D3D12_RESOURCE_STATES after) {
        movie_pass::Transition12(commands.Get(),resource,before,after);
    };
    const auto open=[&] {
        Require(allocator->Reset(),"Reset allocator");
        Require(commands->Reset(allocator.Get(),nullptr),"Reset producer list");
    };
    const auto submit=[&] {
        Require(commands->Close(),"Close producer list");
        ID3D12CommandList* work[]{commands.Get()};
        queue->ExecuteCommandLists(1,work);
        Require(queue->Signal(completed.Get(),++generation),"Producer signal");
    };
    const auto finish=[&] {
        Require(completed->SetEventOnCompletion(generation,nullptr),"Wait for native commands");
    };

    constexpr Camera camera{0.88f,0.66f,1.0001f,-0.30f};
    const float clear[]{208.f/255,208.f/255,208.f/255,1};
    for (const bool direct : {false,true}) for (const UINT ms : {1u,4u}) {
        Com<ID3D12Resource> depth,color;
        movie_pass::CreateResource12(device.Get(),image(direct ? DXGI_FORMAT_R24G8_TYPELESS : DXGI_FORMAT_D24_UNORM_S8_UINT,
              direct ? D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL : D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL | D3D12_RESOURCE_FLAG_DENY_SHADER_RESOURCE,ms),
              D3D12_HEAP_TYPE_DEFAULT,D3D12_RESOURCE_STATE_COMMON,depth);
        movie_pass::CreateResource12(device.Get(),image(DXGI_FORMAT_R8G8B8A8_UNORM,D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET,ms),
                                     D3D12_HEAP_TYPE_DEFAULT,D3D12_RESOURCE_STATE_COMMON,color);
        D3D12_DEPTH_STENCIL_VIEW_DESC depthView{};
        depthView.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
        depthView.ViewDimension = ms == 1 ? D3D12_DSV_DIMENSION_TEXTURE2D : D3D12_DSV_DIMENSION_TEXTURE2DMS;
        device->CreateDepthStencilView(depth.Get(),&depthView,dsv);
        device->CreateRenderTargetView(color.Get(),nullptr,rtv);
        const D3D12_RECT occluder{154,70,215,167}, sky{0,0,width,30}, groove{84,82,85,120};
        // Offset viewport exercises split-screen depth sampling and native SDK view origins.
        const RenderRegion view{8,10,width-18,height-26};
        for (const auto method : {Method::SSAO, Method::GTAO, Method::HBAOPlus, Method::CACAO}) {
            open();
            transition(depth.Get(),D3D12_RESOURCE_STATE_COMMON,D3D12_RESOURCE_STATE_DEPTH_WRITE);
            transition(color.Get(),D3D12_RESOURCE_STATE_COMMON,D3D12_RESOURCE_STATE_RENDER_TARGET);
            commands->ClearRenderTargetView(rtv,clear,0,nullptr);
            commands->ClearDepthStencilView(dsv,D3D12_CLEAR_FLAG_DEPTH,camera.depthScale+camera.depthOffset/9.f,0,0,nullptr);
            commands->ClearDepthStencilView(dsv,D3D12_CLEAR_FLAG_DEPTH,camera.depthScale+camera.depthOffset/8.35f,0,1,&occluder);
            commands->ClearDepthStencilView(dsv,D3D12_CLEAR_FLAG_DEPTH,camera.depthScale+camera.depthOffset/9.09f,0,1,&groove);
            commands->ClearDepthStencilView(dsv,D3D12_CLEAR_FLAG_DEPTH,1,0,1,&sky);
            const auto input = Commands12::InputState(depth->GetDesc());
            transition(depth.Get(),D3D12_RESOURCE_STATE_DEPTH_WRITE,input);
            pass.Record(0,commands.Get(),depth.Get(),input,copyDesc.Format,color->GetDesc().SampleDesc,rtv,
                        view,camera,method,1.f);
            transition(depth.Get(),input,D3D12_RESOURCE_STATE_COMMON);
            transition(color.Get(),D3D12_RESOURCE_STATE_RENDER_TARGET,D3D12_RESOURCE_STATE_COMMON);
            ID3D12Resource* output=color.Get();
            if (ms>1) {
                transition(color.Get(),D3D12_RESOURCE_STATE_COMMON,D3D12_RESOURCE_STATE_RESOLVE_SOURCE);
                transition(resolved.Get(),D3D12_RESOURCE_STATE_COMMON,D3D12_RESOURCE_STATE_RESOLVE_DEST);
                commands->ResolveSubresource(resolved.Get(),0,color.Get(),0,copyDesc.Format);
                transition(color.Get(),D3D12_RESOURCE_STATE_RESOLVE_SOURCE,D3D12_RESOURCE_STATE_COMMON);
                transition(resolved.Get(),D3D12_RESOURCE_STATE_RESOLVE_DEST,D3D12_RESOURCE_STATE_COPY_SOURCE);
                output=resolved.Get();
            } else transition(output,D3D12_RESOURCE_STATE_COMMON,D3D12_RESOURCE_STATE_COPY_SOURCE);
            D3D12_TEXTURE_COPY_LOCATION from{}, to{};
            from.pResource=output;
            from.Type=D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
            to.pResource=staging.Get();
            to.Type=D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
            to.PlacedFootprint=footprint;
            commands->CopyTextureRegion(&to,0,0,0,&from,nullptr);
            transition(output,D3D12_RESOURCE_STATE_COPY_SOURCE,D3D12_RESOURCE_STATE_COMMON);
            submit();
            finish();
            BYTE* data=nullptr;
            Require(staging->Map(0,nullptr,reinterpret_cast<void**>(&data)),"Read AO test result");
            const auto load=[&](unsigned x,unsigned y) { return unsigned(data[y*footprint.Footprint.RowPitch+4*x]); };
            unsigned contact=255;
            for (unsigned y=82;y<150;++y) for (unsigned x=144;x<152;++x) contact=std::min(contact,load(x,y));
            const unsigned flat=load(60,100), clearSky=load(160,15), outside=load(2,120), wall=load(200,120);
            const unsigned recess=load(84,100), shoulder=load(96,100);
            staging->Unmap(0,nullptr);
            std::printf("D3D12 %s %ux %s: contact=%u flat=%u sky=%u outside=%u wall=%u recess=%u shoulder=%u\n",direct ? "direct" : "copy",ms,
                        method==Method::SSAO?"SSAO":method==Method::GTAO?"GTAO":method==Method::HBAOPlus?"HBAO+":"CACAO",
                        contact,flat,clearSky,outside,wall,recess,shoulder);
            if (contact>=205 || flat!=208 || clearSky!=208 || outside!=208 || wall!=208 ||
                recess>=193 || shoulder<202) return 4;
        }
    }
    if (GetModuleHandleW(L"d3d9.dll") || GetModuleHandleW(L"d3d9on12.dll")) {
        std::fprintf(stderr,"The native D3D12 AO test loaded a D3D9 runtime.\n");
        return 6;
    }
    return debugLog.Errors() ? 5 : 0;
} catch (const std::exception& err) {
    std::fprintf(stderr,"%s\n",err.what());
    return 2;
}

