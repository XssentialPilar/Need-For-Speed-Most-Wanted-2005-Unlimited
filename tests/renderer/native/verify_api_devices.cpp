// Run from an isolated game directory. Break on device/factory entry before it executes.
#include "../../../src/renderer/movies/movie_d3d.hpp"
#include <initguid.h>
#include <dbgeng.h>
#include <map>
#include <string>
#include <filesystem>
#include <set>

struct ApiEntry { const char* symbol; unsigned api; bool required = false; };
struct WatchedEntry { ApiEntry entry; ULONG64 module; };
class DebugOutput final : public IDebugOutputCallbacks {
public:
    ULONG STDMETHODCALLTYPE AddRef() noexcept override {return 1;}
    ULONG STDMETHODCALLTYPE Release() noexcept override {return 1;}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id,void** out) noexcept override {
        *out=nullptr;
        if (id!=IID_IUnknown && id!=IID_IDebugOutputCallbacks) return E_NOINTERFACE;
        *out=this;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE Output(ULONG,PCSTR value) noexcept override { std::fputs(value,stderr); return S_OK; }
};
class Events final : public DebugBaseEventCallbacks {
public:
    ULONG64 loaded=0;
    ULONG64 unloaded=0;
    ULONG STDMETHODCALLTYPE AddRef() noexcept override { return 1; }
    ULONG STDMETHODCALLTYPE Release() noexcept override { return 1; }
    HRESULT STDMETHODCALLTYPE GetInterestMask(ULONG* mask) noexcept override {
        *mask=DEBUG_EVENT_CREATE_PROCESS|DEBUG_EVENT_EXIT_PROCESS|DEBUG_EVENT_BREAKPOINT|DEBUG_EVENT_EXCEPTION|
              DEBUG_EVENT_LOAD_MODULE|DEBUG_EVENT_UNLOAD_MODULE;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE CreateProcess(ULONG64,ULONG64,ULONG64,ULONG,PCSTR,PCSTR,ULONG,ULONG,ULONG64,ULONG64,ULONG64) noexcept override {
        return DEBUG_STATUS_BREAK;
    }
    HRESULT STDMETHODCALLTYPE ExitProcess(ULONG code) noexcept override {
        std::printf("Process exit: %lu\n",code);
        return DEBUG_STATUS_BREAK;
    }
    HRESULT STDMETHODCALLTYPE Breakpoint(IDebugBreakpoint*) noexcept override { return DEBUG_STATUS_BREAK; }
    HRESULT STDMETHODCALLTYPE LoadModule(ULONG64,ULONG64 base,ULONG,PCSTR,PCSTR,ULONG,ULONG) noexcept override {
        loaded=base;
        return DEBUG_STATUS_BREAK;
    }
    HRESULT STDMETHODCALLTYPE Exception(EXCEPTION_RECORD64* e,ULONG first) noexcept override {
        if (!first) std::fprintf(stderr,"Exception %08lx at 0x%llx\n",e->ExceptionCode,e->ExceptionAddress);
        return first ? DEBUG_STATUS_NO_CHANGE : DEBUG_STATUS_BREAK;
    }
    HRESULT STDMETHODCALLTYPE UnloadModule(PCSTR,ULONG64 base) noexcept override {
        unloaded=base;
        return DEBUG_STATUS_BREAK;
    }
};
constexpr ApiEntry entries[] = {
    {"d3d9!Direct3DCreate9",9,true},{"d3d9!Direct3DCreate9Ex",9},
    {"d3d9!Direct3DCreate9On12",0},{"d3d9!Direct3DCreate9On12Ex",0},
    {"d3d11!D3D11CreateDevice",11,true},{"d3d11!D3D11CreateDeviceAndSwapChain",11},
    {"d3d11!D3D11On12CreateDevice",0},{"d3d12!D3D12CreateDevice",12,true},
    {"vulkan_1!vkCreateDevice",13,true}
};

int main(int argc, char** argv) try {
    const bool worldSample=argc==3 && !strcmp(argv[1],"d3d9") && !strcmp(argv[2],"--world-sample");
    const bool reference=worldSample || (argc==3 && !strcmp(argv[1],"d3d9") && !strcmp(argv[2],"--model-sample"));
    const unsigned expected = reference ? 9 : argc==2 && !strcmp(argv[1],"d3d12") ? 12 :
        argc==2 && !strcmp(argv[1],"d3d11") ? 11 : argc==2 && !strcmp(argv[1],"vulkan") ? 13 : 0;
    if (!expected) throw std::invalid_argument("Usage: verify_api_devices d3d11|d3d12|vulkan or d3d9 --model-sample|--world-sample (game directory)");
    using movie_pass::Com;
    using movie_pass::Require;
    Events events;
    DebugOutput output;
    Com<IDebugClient> client;
    Require(DebugCreate(IID_IDebugClient,client.AsVoid()),"Create system debugger");
    Require(client->SetEventCallbacks(&events),"Subscribe to game launch and device breakpoints");
    Require(client->SetOutputCallbacks(&output),"Subscribe to debugger diagnostics");
    Com<IDebugControl> control;
    Require(client->QueryInterface(IID_IDebugControl,control.AsVoid()),"Acquire debug controls");
    Require(control->AddEngineOptions(DEBUG_ENGOPT_INITIAL_BREAK | DEBUG_ENGOPT_FINAL_BREAK),
            "Request process entry/exit stops");
    auto command=std::string("\"")+std::filesystem::absolute("speed.exe").string()+"\"";
    Require(control->Execute(DEBUG_OUTCTL_IGNORE,"sxe epr",DEBUG_EXECUTE_NOT_LOGGED),"Break on game exit");
    Require(client->CreateProcess(0,command.data(),DEBUG_ONLY_THIS_PROCESS),"Start isolated speed.exe");
    Require(control->WaitForEvent(0,30000),"Wait for initial breakpoint");
    std::map<ULONG,WatchedEntry> watched;
    Com<IDebugSymbols> symbols;
    Require(client->QueryInterface(IID_IDebugSymbols,symbols.AsVoid()),"Read module exports");
    Com<IDebugRegisters> registers;
    Com<IDebugDataSpaces> memory;
    ULONG modelBreakpoint=DEBUG_ANY_ID;
    ULONG64 executable=0;
    std::set<std::pair<ULONG,ULONG>> samples;
    unsigned submissions=0;
    bool sawWorldMaterial=false;
    auto read=[&](ULONG64 address,void* out,ULONG size) {
        ULONG copied=0;
        Require(memory->ReadVirtual(address,out,size,&copied),"Read engine reference record");
        if (copied!=size) throw std::runtime_error("Incomplete engine reference record");
    };
    if (reference) {
        Require(client->QueryInterface(IID_IDebugRegisters,registers.AsVoid()),"Read engine reference registers");
        Require(client->QueryInterface(IID_IDebugDataSpaces,memory.AsVoid()),"Read engine reference memory");
        Require(symbols->GetModuleByIndex(0,&executable),"Locate game executable");
        constexpr BYTE signature[]{0x55,0x8b,0xec,0x83,0xe4,0xf0,0x83,0xec,0x44};
        BYTE actual[sizeof(signature)]{};
        read(executable+0x2e0ab0,actual,sizeof(actual));
        if (memcmp(actual,signature,sizeof(actual))) throw std::runtime_error("Unsupported model submission entry");
        Com<IDebugBreakpoint> bp;
        Require(control->AddBreakpoint(DEBUG_BREAKPOINT_CODE,DEBUG_ANY_ID,bp.Put()),"Watch engine material submission");
        Require(bp->SetOffset(executable+0x2e0ab0),"Locate engine material submission");
        Require(bp->AddFlags(DEBUG_BREAKPOINT_ENABLED),"Enable model breakpoint");
        Require(bp->GetId(&modelBreakpoint),"Read model breakpoint ID");
    }
    // Optional diagnostic replay records secondary device calls and still returns
    // the same failed strict verdict. Never relax the legacy factory check.
    const bool trace=expected==13 && GetEnvironmentVariableW(L"UNLIMITED_TRACE_VK_WSI",nullptr,0);
    bool observed=false,mixed=false;
    for (;;) {
        if (events.unloaded) {
            for (auto it=watched.begin(); it!=watched.end();) {
                if (it->second.module != events.unloaded) { ++it; continue; }
                Com<IDebugBreakpoint> bp;
                if (SUCCEEDED(control->GetBreakpointById(it->first,bp.Put())))
                    Require(control->RemoveBreakpoint(bp.Get()),"Remove factory breakpoint from unloaded module");
                it=watched.erase(it);
            }
            events.unloaded=0;
        }
        if (events.loaded) {
            char module[256]{}, image[MAX_PATH]{};
            Require(symbols->GetModuleNames(DEBUG_ANY_ID,events.loaded,image,sizeof(image),nullptr,module,sizeof(module),nullptr,nullptr,0,nullptr),
                    "Identify loaded module");
            auto name=std::filesystem::path(image).stem().string();
            if (!_stricmp(name.c_str(),"vulkan-1")) name="vulkan_1";
            for (const auto& entry : entries) {
                const std::string entryName(entry.symbol);
                const auto separator=entryName.find('!');
                if (_stricmp(name.c_str(),entryName.substr(0,separator).c_str())) continue;
                const auto expression=std::string(module)+entryName.substr(separator);
                ULONG64 address=0;
                if (FAILED(symbols->GetOffsetByName(expression.c_str(),&address))) {
                    if (entry.required) throw std::runtime_error("Could not monitor required entry "+expression);
                    continue;
                }
                Com<IDebugBreakpoint> bp;
                Require(control->AddBreakpoint(DEBUG_BREAKPOINT_CODE,DEBUG_ANY_ID,bp.Put()),"Add factory breakpoint");
                Require(bp->SetOffset(address),"Set factory entry address");
                Require(bp->AddFlags(DEBUG_BREAKPOINT_ENABLED),"Enable factory breakpoint");
                ULONG id=0;
                Require(bp->GetId(&id),"Read breakpoint ID");
                watched.emplace(id,WatchedEntry{entry,events.loaded});
                std::printf("Watching %s\n",expression.c_str());
            }
            events.loaded=0;
        }
        Require(control->SetExecutionStatus(DEBUG_STATUS_GO),"Resume debuggee");
        HRESULT hit=control->WaitForEvent(0,INFINITE);
        if (hit!=S_OK) {
            std::fprintf(stderr,"WaitForEvent 0x%08lx\n",static_cast<unsigned long>(hit));
            throw std::runtime_error("Timed out or lost debuggee");
        }
        ULONG event=0,process=0,thread=0;
        union {
            DEBUG_LAST_EVENT_INFO_BREAKPOINT bp;
            DEBUG_LAST_EVENT_INFO_EXIT_PROCESS exit;
            DEBUG_LAST_EVENT_INFO_EXCEPTION exception;
        } info{};
        Require(control->GetLastEventInformation(&event,&process,&thread,&info,sizeof(info),nullptr,nullptr,0,nullptr),
                "Read debug event");
        if (event==DEBUG_EVENT_BREAKPOINT) {
            if (reference && info.bp.Id==modelBreakpoint) {
                ULONG64 sp=0;
                Require(registers->GetStackOffset(&sp),"Read model submission stack");
                ULONG args[10]{},solid{},effect{},diffuse{},indices{},flow{};
                read(sp,args,sizeof(args));
                read(args[2]+0x10,&solid,4);
                read(args[4]+4,&effect,4);
                read(args[5],&diffuse,4);
                read(args[1]+0x40,&indices,4);
                read(executable+0x525e90,&flow,4);
                if (samples.emplace(solid,effect).second) {
                    char texture[25]{};
                    if (diffuse) read(diffuse+0xc,texture,24);
                    std::printf("Reference model: flow=%lu solid=%08lx effect=%lu triangles=%lu diffuse=%.24s transform=%u flags=%08lx\n",
                                flow,solid,effect,indices,texture,unsigned(args[6]!=0),args[3]);
                    if (samples.size()<=5) control->OutputStackTrace(DEBUG_OUTCTL_ALL_CLIENTS,nullptr,12,DEBUG_STACK_FRAME_ADDRESSES);
                }
                sawWorldMaterial|=effect!=19;
                ++submissions;
                if ((!worldSample && submissions==128) || (worldSample && (samples.size()>=16 || submissions>=8192))) {
                    Require(client->TerminateProcesses(),"Close isolated reference after sample");
                    std::printf("Reference sample: %u submissions, %zu unique solid/material pairs\n",submissions,samples.size());
                    return observed && (!worldSample || sawWorldMaterial) ? 0 : 74;
                }
                continue;
            }
            const auto found=watched.find(info.bp.Id);
            if (found==watched.end()) throw std::runtime_error("Unexpected debug breakpoint");
            const auto& entry=found->second.entry;
            std::printf("Factory entry: %s, selected=%u\n",entry.symbol,expected);
            if (entry.api!=expected) {
                control->OutputStackTrace(DEBUG_OUTCTL_ALL_CLIENTS,nullptr,16,DEBUG_STACK_FRAME_ADDRESSES);
                if (trace && observed && entry.api==12) {
                    mixed=true;
                    std::puts("Diagnostic replay only: secondary D3D12 device call, strict verification failed");
                    continue;
                }
                Require(client->TerminateProcesses(),"Stop forbidden factory before execution");
                return 73;
            }
            observed=true;
        } else if (event==DEBUG_EVENT_EXIT_PROCESS) {
            std::printf("Game exit=%lu, selected API entry observed=%u\n",info.exit.ExitCode,observed);
            if (!observed || reference) return 74;
            if (mixed) return 73;
            return static_cast<int>(info.exit.ExitCode);
        } else if (event==DEBUG_EVENT_EXCEPTION && !info.exception.FirstChance &&
                   info.exception.ExceptionRecord.ExceptionCode!=EXCEPTION_BREAKPOINT) {
            control->OutputStackTrace(DEBUG_OUTCTL_ALL_CLIENTS,nullptr,16,DEBUG_STACK_FRAME_ADDRESSES);
            throw std::runtime_error("Unhandled game exception");
        }
    }
} catch (const std::exception& e) {
    std::fprintf(stderr,"%s\n",e.what());
    return 75;
}
