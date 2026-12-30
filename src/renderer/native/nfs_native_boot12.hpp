#pragma once
#if __has_include(<renderdoc_app.h>)
#include <renderdoc_app.h>
#endif

// PC 1.3 verification build. These callbacks run at engine subsystem boundaries.
// The production runtime does not install them.
namespace strict_boot12 {
// The CPU material registry and display modes are common. Only Open() creates a DX12 device.
native_scene::Display12* display;
native_scene::FrontEndScene* alternate{};
const char* backend="native";
unsigned movieFrames{};
const BYTE* currentMovie{};
bool submittedMovie{};
bool testFE{}, alternateSkyPresented{};
UINT sceneWidth{}, sceneHeight{};
#if __has_include(<renderdoc_app.h>)
bool captureMovieFrame{};
RENDERDOC_API_1_0_0* StartGraphicsCapture() {
    RENDERDOC_API_1_0_0* capture=nullptr;
    auto module=GetModuleHandleW(L"renderdoc.dll");
    auto get=module ? reinterpret_cast<pRENDERDOC_GetAPI>(GetProcAddress(module,"RENDERDOC_GetAPI")) : nullptr;
    if (!get || !get(eRENDERDOC_API_Version_1_0_0,reinterpret_cast<void**>(&capture)))
        throw std::runtime_error("RenderDoc is unavailable for the requested capture");
    capture->StartFrameCapture(nullptr,GameValue<HWND>(0x582bf4));
    return capture;
}
void FinishGraphicsCapture(RENDERDOC_API_1_0_0* capture) {
    if (capture && !capture->EndFrameCapture(nullptr,GameValue<HWND>(0x582bf4)))
        throw std::runtime_error("RenderDoc could not save the requested frame");
}
#endif
constexpr DWORD unsupported = 72;
[[noreturn]] void Stop(const char* reason, DWORD status) {
    if (LogFile log; log.file) std::fprintf(log.file, "Strict %s: %s (exit=%lu)\n", backend, reason, status);
    // The successful checkpoints run on the submission thread, after the last fence.
    if (status==0) {
        delete alternate;
        delete display;
    }
    ExitProcess(status);
}

void* WINAPI Begin(UINT) {
    try {
        if (unlimited_console::openGameFile)
            unlimited_console::shaderTexturesSelected=unlimited_console::WorldTextureArchivesReady();
        if (GetEnvironmentVariableW(L"UNLIMITED_ISOLATE_WINDOWS_HOOKS",nullptr,0)) {
            PROCESS_MITIGATION_EXTENSION_POINT_DISABLE_POLICY policy{};
            policy.DisableExtensionPoints=1;
            using SetPolicy=BOOL(WINAPI*)(PROCESS_MITIGATION_POLICY,PVOID,SIZE_T);
            const auto setPolicy=reinterpret_cast<SetPolicy>(GetProcAddress(GetModuleHandleW(L"kernel32.dll"),"SetProcessMitigationPolicy"));
            if (!setPolicy || !setPolicy(ProcessExtensionPointDisablePolicy,&policy,sizeof(policy)))
                throw std::runtime_error("Could not isolate process graphics verification from global hooks");
        }
        display = new native_scene::Display12;
        testFE=GetEnvironmentVariableW(L"UNLIMITED_VERIFY_FE",nullptr,0)!=0;
        if (GetEnvironmentVariableW(L"UNLIMITED_OFFSCREEN_TEST",nullptr,0)) {
            // No text input during the noninteractive test on a private desktop.
            // Windows' touch tooltip can otherwise initialize its own D3D11 renderer.
            auto imm=LoadLibraryExW(L"imm32.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
            if (imm) {
                auto disable=reinterpret_cast<BOOL(WINAPI*)(DWORD)>(GetProcAddress(imm,"ImmDisableIME"));
                if (disable) disable(DWORD(-1));
                FreeLibrary(imm);
            }
        }
        switch (native_scene::SelectedBackend()) {
        case native_scene::Backend::DX12: backend="D3D12"; display->Open(); break;
        case native_scene::Backend::DX11: backend="D3D11"; alternate=new native_scene::FrontEnd11; break;
        case native_scene::Backend::Vulkan: backend="Vulkan"; alternate=new native_scene::FrontEndVk; break;
        }
        if (alternate) {
            alternate->Open(display->identity);
            movie_pass::Com<IDXGIFactory1> factory;
            movie_pass::Require(CreateDXGIFactory1(__uuidof(IDXGIFactory1),factory.AsVoid()),"Open monitor registry");
            display->ReadModes(factory.Get());
        }
        if (LogFile log; log.file) std::fprintf(log.file,
            "Strict %s: native adapter=%ls vendor=%04x GPU=%04x modes=%zu\n",backend,
            display->identity.Description, display->identity.VendorId, display->identity.DeviceId, display->modes.size());
    } catch (const std::exception& e) { Stop(e.what(), 70); }
    // Retail stores this value in its legacy factory slot. The modern backend owns the device.
    return nullptr;
}

void __cdecl ConfigureModes() {
    for (UINT i = 0; i < 6; ++i) {
        const UINT width = GameValue<UINT>(0x4f9414 + i * 4);
        const UINT height = GameValue<UINT>(0x4f942c + i * 4);
        UINT refresh = 0;
        for (const auto& mode : display->modes)
            if (mode.Width == width && mode.Height == height && mode.RefreshRate.Denominator)
                refresh = std::max(refresh, UINT(std::lround(double(mode.RefreshRate.Numerator) / mode.RefreshRate.Denominator)));
        GameValue<UINT>(0x53dbec + i * 4) = refresh != 0;
        GameValue<UINT>(0x5829fc + i * 4) = refresh;
    }
    GameValue<UINT>(0x53d898) = display->identity.VendorId;
    GameValue<UINT>(0x53d89c) = display->identity.DeviceId;
}

int __cdecl CreateSceneDevice() {
    try {
        const auto width = GameValue<UINT>(0x582be4), height = GameValue<UINT>(0x582be8);
        const HWND window = GameValue<HWND>(0x582bf4);
        if (alternate) {
            alternate->Attach(window,width,height);
            sceneWidth=width;
            sceneHeight=height;
            alternate->Present();
            if (LogFile log; log.file) std::fprintf(log.file,"Strict %s: %ux%u D32 startup clear (%s)\n",backend,width,height,native_scene::NativeHeadless() ? "headless" : "swapchain");
            return 0;
        }
        display->Attach(window, width, height);
        display->PresentStartupClear();
        if (LogFile log; log.file) std::fprintf(log.file,
            "Strict D3D12: HWND=%p %ux%u, %s RGBA8, depth D32, queue completed\n",
            reinterpret_cast<void*>(window), width, height,native_scene::NativeHeadless() ? "headless" : "swapchain");
    } catch (const std::exception& e) { Stop(e.what(), 71); }
    return 0;
}

void __cdecl ReadStandardInputs() {
    display->ReadStandardInputs();
}

void __cdecl CreateMaterialRegistry() {
    try {
        wchar_t exe[MAX_PATH]{};
        const DWORD size=GetModuleFileNameW(engine,exe,MAX_PATH);
        if (!size || size==MAX_PATH) throw std::runtime_error("Missing executable path for material pack");
        const auto passes=native_scene::LoadMaterialPack(std::filesystem::path(exe).parent_path()/L"NativeMaterials.dxilpack");
        // Run the engine's CPU constructors. Install() isolates this part from its
        // original caps queries, effect pool and transient legacy device objects.
        GameFunction<void (__cdecl*)()>(0x2d6000)();
        unsigned pipelines=0, fixed=0, bindings=0, usedParameters=0;
        for (UINT i=0; i < display->materialInputs.size(); ++i) {
            const auto offset = 0x4f9b60 + 0x90*i;
            display->materialInputs[i] = native_scene::ReadMaterialLayout(&GameValue<BYTE>(offset));
            const auto& layout = display->materialInputs[i];
            auto* object=GameValue<BYTE*>(0x53de78+i*4);
            if (!object) throw std::runtime_error("Engine did not construct its material object");
            auto* semantics=*reinterpret_cast<const native_scene::EngineSemantics* const*>(object+0x44);
            if (!semantics) throw std::runtime_error("Missing engine material semantic table");
            *reinterpret_cast<UINT*>(object+4)=i;
            *reinterpret_cast<UINT*>(object+8)=layout.stride;
            if (LogFile log; log.file) std::fprintf(log.file, "Material %u %s: elements=%u stride=%u\n",
                i, GameValue<const char*>(offset), layout.count, layout.stride);
            const auto name=GameValue<const char*>(offset+0x88);
            const auto resource=FindResourceA(engine,name,MAKEINTRESOURCEA(10));
            const auto data=resource ? LockResource(LoadResource(engine,resource)) : nullptr;
            if (!data) throw std::runtime_error("Missing engine material resource");
            const auto hash=native_scene::EffectHash(data,SizeofResource(engine,resource));
            unsigned found=0;
            for (const auto& pass : passes) if (pass.effect==name) {
                if (pass.sourceHash!=hash) throw std::runtime_error("Material pack belongs to a different resource");
                bindings += static_cast<unsigned>(display->PrepareMaterial(i,pass,*semantics,alternate!=nullptr));
                usedParameters += static_cast<unsigned>(pass.parameters.size());
                if (pass.vertex.empty()) ++fixed;
                else ++pipelines;
                ++found;
            }
            if (!found) throw std::runtime_error("Engine material missing from offline shader pack");
        }
        if (pipelines+fixed != passes.size()) throw std::runtime_error("Unexpected effect in material pack");
        display->ValidateTechniques();
        if (alternate) {
            if (LogFile log; log.file) std::fprintf(log.file,"Strict %s: %u CPU material bindings, FE and sky pipelines\n",backend,bindings);
            return;
        }
        { LogFile log; display->CheckDiagnostics(log.file); }
        if (LogFile log; log.file) std::fprintf(log.file,"Strict D3D12: %u programmable PSOs, %u fixed-function records\n",pipelines,fixed);
        if (LogFile log; log.file) std::fprintf(log.file,"Strict D3D12: %u/%u technique parameter references matched to engine semantics across %zu material objects\n",
                                               bindings,usedParameters,display->materialInputs.size());
    } catch (const std::exception& e) { Stop(e.what(), 71); }
}

void PublishMaterialChoices(unsigned detail, FILE* log) {
    // CPU profile selection also controls the retail time-of-day attributes.
    // Match programmable source techniques regardless of backend. The submit
    // path still rejects draws without a corresponding native pipeline.
    const auto family=GameValue<unsigned>(0x582c08);
    const auto shaderLimit=GameValue<int>(0x4fad24);
    unsigned active=0;
    for (UINT i=0; i<display->materialInputs.size(); ++i) {
        auto* object=GameValue<BYTE*>(0x53de78+i*4);
        auto word=[object](size_t offset)->int& { return *reinterpret_cast<int*>(object+offset); };
        word(0x38)=0;
        for (UINT level=0; level<=3; ++level) {
            const auto* choice=display->SelectTechnique(i,family,level,shaderLimit,native_scene::TechniqueUse::EngineProfile);
            const UINT tier=choice && choice->shadow ? (choice->shadow-1)%3+1 : 0;
            const bool exact=choice && tier==level;
            word(0x18+level*4)=exact ? int(choice->ordinal) : -1;
            word(0x28+level*4)=exact ? int(choice->shader) : -1;
            if (exact) word(0x38)=int(level);
        }
        const auto* selected=display->SelectTechnique(i,family,detail,shaderLimit,native_scene::TechniqueUse::EngineProfile);
        *reinterpret_cast<const native_scene::MaterialTechnique12**>(object+0x10)=selected;
        word(0xc)=selected ? int(selected->ordinal) : -1;
        word(0x14)=selected ? int(selected->passCount) : 0;
        word(0x3c)=selected && selected->shadow ? int((selected->shadow-1)%3+1) : 0;
        object[0x40]=selected && selected->shader>0;
        if (selected) ++active;
        if (log) std::fprintf(log,"Technique %u %s: %s ordinal=%d passes=%d tier=%d\n",i,
            GameValue<const char*>(0x4f9b60+0x90*i),selected ? selected->name.c_str() : "(unavailable)",
            word(0xc),word(0x14),word(0x3c));
    }
    if (log) std::fprintf(log,"Strict %s: %u/%zu CPU material choices, shadow family=%u quality=%u shader limit=%d\n",
                          backend,active,display->materialInputs.size(),family,detail,shaderLimit);
}

void __cdecl ConfigureDeviceSettings() {
    try {
        if (alternate) {
            // The retail sky loader tests the active technique before binding its model.
            GameValue<UINT>(0x582c08)=0;
            GameValue<BYTE>(0x582c40)=1;
            GameValue<UINT>(0x53d944)=0x2000;
            GameValue<UINT>(0x53d954)=0;
            GameValue<UINT>(0x53d958)=0x20400;
            PublishMaterialChoices(3,nullptr);
            GameFunction<void (__cdecl*)()>(0x2d2100)();
            GameValue<UINT>(0x501890)=0;
            GameValue<UINT>(0x582bfc)=1;
            return;
        }
        const auto color=DXGI_FORMAT_R8G8B8A8_UNORM;
        const auto sampled=D3D12_FORMAT_SUPPORT1_SHADER_SAMPLE;
        const bool comparison=display->SupportsFormat(DXGI_FORMAT_D24_UNORM_S8_UINT,D3D12_FORMAT_SUPPORT1_DEPTH_STENCIL)
            && display->SupportsFormat(DXGI_FORMAT_R24_UNORM_X8_TYPELESS,D3D12_FORMAT_SUPPORT1_SHADER_SAMPLE_COMPARISON);
        const bool depth16=display->SupportsFormat(DXGI_FORMAT_D16_UNORM,D3D12_FORMAT_SUPPORT1_DEPTH_STENCIL)
            && display->SupportsFormat(DXGI_FORMAT_R16_UNORM,sampled);
        GameValue<UINT>(0x582c08)=comparison ? 1 : (depth16 ? 2 : 0);
        GameValue<BYTE>(0x582c40)=1;
        // Three option-policy inputs consumed by the retail CPU routine. The
        // selected hardware feature level guarantees arbitrary texture sizes and anisotropy.
        GameValue<UINT>(0x53d944)=display->SupportsFormat(color,D3D12_FORMAT_SUPPORT1_BLENDABLE) ? 0x2000 : 0;
        GameValue<UINT>(0x53d954)=0;
        GameValue<UINT>(0x53d958)=display->SupportsFormat(color,sampled) ? 0x20400 : 0;
        unsigned maxSamples=1;
        for (unsigned count : {2u,4u,8u}) {
            if (!display->SampleLevels(color,count) || !display->SampleLevels(DXGI_FORMAT_D32_FLOAT,count)) break;
            maxSamples=count;
        }
        PublishMaterialChoices(3,nullptr);
        GameFunction<void (__cdecl*)()>(0x2d2100)();
        // This scene path currently allocates single-sample targets.
        GameValue<UINT>(0x501890)=0;
        GameValue<UINT>(0x582bfc)=1;
        if (LogFile log; log.file) std::fprintf(log.file,"Strict D3D12: hardware color+depth MSAA up to %ux; scene sampling 1x\n",maxSamples);
    } catch (const std::exception& e) { Stop(e.what(),71); }
}

void __cdecl SelectMaterials() {
    LogFile log;
    PublishMaterialChoices(std::clamp(GameValue<int>(0x501830),0,std::clamp(GameValue<int>(0x582c3c),0,3)),log.file);
}

void __fastcall InitializeVisibility(BYTE* object,void*) {
    try {
        std::memset(object,0,0x34);
        *reinterpret_cast<UINT*>(object+4)=1;
        *reinterpret_cast<float*>(object+8)=0.5f;
        *reinterpret_cast<UINT*>(object+12)=0x3f7ff972;
        *reinterpret_cast<float*>(object+0x18)=1.0f;
        if (!alternate) display->CreateVisibilityQueries();
    } catch (const std::exception& e) { Stop(e.what(),71); }
}

void __cdecl ConfigureCameras() {
    try {
        GameFunction<void (__cdecl*)()>(0x2bd0d0)();
        const auto& views=GameValue<native_scene::EngineCameraSurfaces>(0x53dab8);
        LogFile log;
        if (!alternate) display->SetCameraSurfaces(views,GameValue<UINT>(0x582c08),log.file);
        for (const auto& v : views) if (log.file) std::fprintf(log.file,"Camera %u view=%u size=%ux%u\n",v.slot,v.view,v.width,v.height);
        display->CheckDiagnostics(log.file);
    } catch (const std::exception& e) { Stop(e.what(),71); }
}

void __fastcall InitializeQuadBatch(BYTE* object,void*,const UINT*,const UINT* capacity) {
    try {
        if (!alternate) display->CreateQuadBatch(*capacity);
        std::memset(object,0,0x30);
        *reinterpret_cast<UINT*>(object+8)=*capacity;
        *reinterpret_cast<UINT*>(object+12)=4*(*capacity);
        *reinterpret_cast<UINT*>(object+0x20)=24;
        object[0x25]=1;
        if (LogFile log; log.file) std::fprintf(log.file,"Strict %s: native quad batch capacity=%u stride=24 indices=%u\n",backend,*capacity,6*(*capacity));
    } catch (const std::exception& e) { Stop(e.what(),71); }
}

void __fastcall UploadEngineTexture(BYTE* info,void*) {
    auto* platform=*reinterpret_cast<BYTE**>(info);
    if (!platform) Stop("missing texture platform metadata",71);
    const native_scene::EngineTextureData data{info,*reinterpret_cast<UINT*>(info+0x24),
        *reinterpret_cast<UINT*>(platform+0x14),*reinterpret_cast<UINT16*>(info+0x44),
        *reinterpret_cast<UINT16*>(info+0x46),info[0x4e],*reinterpret_cast<UINT*>(info+0x38),
        *reinterpret_cast<UINT*>(info+0x40),*reinterpret_cast<BYTE**>(info+0x70),
        *reinterpret_cast<UINT**>(info+0x74),*reinterpret_cast<UINT*>(info+0x3c)};
    try {
        if (alternate) { alternate->Upload(data); return; }
        if (!data.pixels) { display->textures.Remove(info); return; }
        display->textures.Upload(data);
        static std::atomic_uint total{};
        const unsigned count=++total;
        if (count<=5 || count%100==0) {
            if (LogFile log; log.file) std::fprintf(log.file,"Engine texture %u %.24s hash=%08x format=%08x %ux%u mips=%u\n",
                count,info+0xc,data.hash,data.encoding,data.width,data.height,data.levels);
        }
    } catch (const std::exception& e) {
        if (LogFile log; log.file) std::fprintf(log.file,"Texture %.24s format=%08x %ux%u mips=%u bytes=%u base=%u\n",
            info+0xc,data.encoding,data.width,data.height,data.levels,data.bytes,data.baseBytes);
        Stop(e.what(),71);
    }
}

void __fastcall ReleaseEngineTexture(BYTE* info,void*) {
    try { if (alternate) alternate->Remove(info); else display->textures.Remove(info); }
    catch (const std::exception& e) { Stop(e.what(),71); }
}

BYTE* __fastcall MapVehicleTexture(BYTE* info,void*,UINT) {
    try {
        static unsigned maps{};
        if (++maps<=8) if (LogFile log; log.file)
            std::fprintf(log.file,"Vehicle texture access: %.24s %ux%u\n",info+0xc,
                *reinterpret_cast<const UINT16*>(info+0x44),*reinterpret_cast<const UINT16*>(info+0x46));
        return alternate ? alternate->MapEngineBase(info) : display->textures.MapEngineBase(info);
    } catch (const std::exception& e) { Stop(e.what(),71); }
}

void __fastcall UnmapVehicleTexture(BYTE* info,void*,const BYTE* pixels) {
    try {
        if (alternate) alternate->UnmapEngineBase(info,pixels);
        else display->textures.UnmapEngineBase(info,pixels);
    }
    catch (const std::exception& e) { Stop(e.what(),71); }
}

int __fastcall LoadSolid(BYTE* solid,void*,const BYTE* chunk) {
    const int loaded=GameFunction<int(__thiscall*)(BYTE*,const BYTE*)>(0x2e3ee0)(solid,chunk);
    if (!loaded) return loaded;
    try {
        auto* mesh=*reinterpret_cast<BYTE**>(solid);
        const auto count=*reinterpret_cast<UINT*>(mesh+0x2c);
        if (!count) return loaded;
        const auto* indices=*reinterpret_cast<const UINT16**>(mesh+0x24);
        const auto groups=*reinterpret_cast<UINT*>(mesh+0x10);
        auto* records=*reinterpret_cast<BYTE**>(mesh+0x14);
        const auto begin=reinterpret_cast<uintptr_t>(chunk+8);
        const auto length=*reinterpret_cast<const UINT*>(chunk+4);
        auto contains=[begin,length](const void* p,UINT64 bytes) {
            const auto addr=reinterpret_cast<uintptr_t>(p);
            return addr>=begin && addr-begin<=length && bytes<=length-(addr-begin);
        };
        if (!groups || !records || !indices || !contains(records,UINT64(groups)*0x68) || !contains(indices,UINT64(count)*2))
            throw std::runtime_error("Solid geometry outside its engine chunk");
        if (alternate && (groups!=1 || *reinterpret_cast<UINT*>(records+0x30)!=19)) return loaded;
        auto geometry=std::make_unique<native_scene::Solid12>();
        std::vector<native_scene::GeometrySpan> streams;
        for (UINT i=0;i<groups;++i) {
            auto* rec=records+0x68*i;
            const UINT effect=*reinterpret_cast<UINT*>(rec+0x30);
            const UINT stride=display->materialInputs.at(effect).stride;
            if (!stride) throw std::runtime_error("Empty vertex layout");
            auto* vertices=*reinterpret_cast<BYTE**>(rec+0x4c);
            const auto bytes=*reinterpret_cast<UINT*>(rec+0x50);
            if (vertices && bytes) {
                if (!contains(vertices,bytes)) throw std::runtime_error("Vertex range outside its engine chunk");
                streams.push_back({vertices,bytes,stride});
            }
            if (streams.empty() || stride!=streams.back().stride) throw std::runtime_error("Unknown shared solid stream");
            *reinterpret_cast<UINT*>(rec+0x58)=streams.back().size/stride;
            const auto triangles=*reinterpret_cast<UINT*>(rec+0x40);
            if (triangles>count/3) throw std::runtime_error("Invalid solid triangle range");
            native_scene::MaterialGroup group{UINT(streams.size()-1),effect,*reinterpret_cast<UINT*>(rec+0x44),triangles*3,{}};
            std::memcpy(group.textureIndices.data(),rec+0x18,group.textureIndices.size());
            geometry->groups.push_back(group);
        }
        if (alternate)
            alternate->StoreSky(solid,display->materialInputs.at(19),geometry->groups.at(0),streams.at(0),indices,count);
        else display->StoreSolid(solid,std::move(geometry),indices,count,streams);
        static std::atomic_uint total{};
        const unsigned loadedSolids=++total;
        if (loadedSolids<=5 || loadedSolids%100==0)
            if (LogFile log; log.file) std::fprintf(log.file,"Engine solid %u hash=%08x streams=%zu groups=%u indices=%u\n",
                loadedSolids,*reinterpret_cast<UINT*>(solid+0x10),streams.size(),groups,count);
    } catch (const std::exception& e) { Stop(e.what(),71); }
    return loaded;
}

void __fastcall UnloadSolid(BYTE* solid,void*,const BYTE* chunk) {
    if (alternate) alternate->RemoveSky(solid);
    else display->RemoveSolid(solid);
    GameFunction<void(__thiscall*)(BYTE*,const BYTE*)>(0x2da900)(solid,chunk);
}

void __fastcall BindVisualTreatment(BYTE* state,void*) {
    constexpr struct { UINT field; const char* name; } bindings[]{
        {0x1fc,"BlackBloomIntensity"},{0x200,"ColourBloomIntensity"},{0x204,"ColourBloomTint"},
        {0x208,"Desaturation"},{0x210,"DetailMapIntensity"},{0x214,"VisualEffectBrightness"},
        {0x218,"VisualEffectRadialBlur"},{0x21c,"VisualEffectVignette"},{0x220,"RadialBlurOffset"},
        {0x224,"BlackBloomIntensity_0"},{0x228,"BlackBloomIntensity_1"},{0x22c,"Desaturation_0"},
        {0x230,"Desaturation_1"}};
    unsigned found=0;
    for (const auto& binding : bindings) {
        auto* value=display->FindGlobal(16,binding.name);
        *reinterpret_cast<void**>(state+binding.field)=value;
        if (value) ++found;
    }
    if (LogFile log; log.file) std::fprintf(log.file,"Visual treatment: %u/%zu named globals present in original effect\n",found,std::size(bindings));
}

void __cdecl RequestFrontEndSky() {
    GameFunction<void(__cdecl*)()>(0x1abad0)();
    // The Unlimited front-end skydome ships as a separate engine resource file.
    // Submit it to the PC streaming manager after global attributes are registered.
    static constexpr char file[]="FRONTEND\\PLATFORMS\\NextGenSky.BIN";
    if (GetFileAttributesA(file)==INVALID_FILE_ATTRIBUTES) return;
    using Open=void*(__cdecl*)(const char*,int,UINT,UINT,UINT);
    void* request=GameFunction<Open>(0x25fd30)(file,1,0,0,0);
    if (!request) Stop("Could not request authored front-end sky bundle",71);
    GameFunction<void(__thiscall*)(void*,void*,void*)>(0x2616f0)(request,nullptr,nullptr);
}

void __cdecl OnEnvironmentFace() {
    if (++GameValue<BYTE>(0x53e86c)<6) return;
    try {
        auto* fe=GameValue<BYTE*>(0x51cae0);
        if (!fe) throw std::runtime_error("Missing front-end environment selector");
        const UINT mode=*reinterpret_cast<const UINT*>(fe+0x18);
        const auto name=GameFunction<const char*(__thiscall*)(BYTE*,UINT)>(0x116e90)(fe,mode);
        std::array<const void*,6> owners{};
        for (UINT i=0;i<owners.size();++i) {
            const auto suffix=GameValue<const char*>(0x4f9314+4*i);
            const auto face=std::string(name)+"_"+suffix;
            const auto hash=GameFunction<UINT(__cdecl*)(const char*)>(0x60bf0)(face.c_str());
            const auto* info=GameFunction<const BYTE*(__cdecl*)(UINT,int,int)>(0x103400)(hash,1,0);
            if (!info || *reinterpret_cast<const UINT*>(info+0x24)!=hash)
                throw std::runtime_error("Missing named environment face");
            owners[i]=info;
        }
        if (alternate) return;
        display->textures.BuildEnvironment(owners);
        LogFile log;
        if (log.file) std::fprintf(log.file,"Front-end environment %s: loaded 6 authored cube faces\n",name);
        display->CheckDiagnostics(log.file);
    } catch (const std::exception& e) { Stop(e.what(),71); }
}

void __fastcall UploadDecodedMovie(void* player,void*,void*,const BYTE* info,void* frame) {
    auto* storage=GameValue<BYTE*>(movieFrameStorageRva);
    if (!storage || !info || !frame) Stop("Missing VP6 decoder frame",unsupported);
    const auto size=ReadMovieFrameSize(info);
    const auto bytes=*reinterpret_cast<const UINT*>(info+0x40);
    const auto payload=*reinterpret_cast<const UINT*>(storage+8);
    if (!size.width || !size.height || !payload || UINT64(size.width)*size.height*4!=bytes)
        Stop("Unsupported VP6 decoder frame layout",unsupported);
    using Convert=void(__thiscall*)(void*,void*,void*,UINT);
    GameFunction<Convert>(0x1176d0)(player,frame,storage,GameValue<UINT>(0x4faf18));
    try {
        const native_scene::EngineTextureData data{info,*reinterpret_cast<const UINT*>(info+0x24),22,
            size.width,size.height,1,bytes,bytes,storage+payload,nullptr,0};
        if (alternate) alternate->Upload(data); else display->textures.Upload(data,true);
        ++movieFrames;
        currentMovie=info;
        static unsigned frames{};
        if (++frames==1 || frames%300==0) {
            LogFile log;
            if (log.file) std::fprintf(log.file,"VP6 frame %u: %ux%u decoded pixels to native texture %08x\n",
                frames,size.width,size.height,data.hash);
        }
#if __has_include(<renderdoc_app.h>)
        if (frames==2 && GetEnvironmentVariableW(L"UNLIMITED_CAPTURE_VP6",nullptr,0)) captureMovieFrame=true;
#endif
    } catch (const std::exception& e) { Stop(e.what(),71); }
}

void __cdecl SubmitFrontEndQuad(const BYTE* poly,const BYTE* texture,UINT flag) {
    static unsigned calls{};
    const UINT hash=texture ? *reinterpret_cast<const UINT*>(texture+0x24) : 0;
    const bool stencil=GameValue<UINT>(0x582c04) &&
        (hash==0x40cdc515 || hash==0x1149c7da || poly[0x91]==0x72 || poly[0x91]==0x73);
    const bool supported=texture && !(poly[0x90]&~1) && !flag && !stencil && !GameValue<UINT>(0x582bc8);
    if (++calls<=3 || !supported) { LogFile log; if (log.file) std::fprintf(log.file,"FE quad: texture=%.24s hash=%08x flags=%u draw=%u x=%.1f y=%.1f\n",
        texture ? reinterpret_cast<const char*>(texture+0xc) : "(none)",texture ? *reinterpret_cast<const UINT*>(texture+0x24) : 0,
        UINT(poly[0x90]),flag,*reinterpret_cast<const float*>(poly),*reinterpret_cast<const float*>(poly+4)); }
    if (!supported)
        Stop("unmapped front-end polygon variant",unsupported);
    try {
        if (texture==currentMovie) submittedMovie=true;
        if (alternate) {
            alternate->Append(*reinterpret_cast<const native_scene::FrontEndPoly*>(poly),texture);
            return;
        }
        display->frontEnd.Append(*reinterpret_cast<const native_scene::FrontEndPoly*>(poly),display->textures.Acquire(texture),
            *reinterpret_cast<const UINT16*>(texture+0x44),*reinterpret_cast<const UINT16*>(texture+0x46));
    } catch (const std::exception& e) { Stop(e.what(),71); }
}

// The PC 1.3 scene traversal fills one compact array per camera before
// 0x723fa0 submits pass-filtered instances. The low two model bits encode LOD flags.
struct VisibleInstance {
    uintptr_t modelAndFlags;
    const float* transform;
    const BYTE* instance;
};
struct alignas(16) VisibilityFrame {
    struct View {
        BYTE frustum[0x80];
        const BYTE* camera;
        UINT flags;
        const VisibleInstance *begin,*end;
        BYTE rest[0x40];
    } views[12];
    UINT count;
    const VisibleInstance *pool,*cursor,*limit;
};
static_assert(sizeof(VisibleInstance)==12 && sizeof(VisibilityFrame::View)==0xd0);
static_assert(offsetof(VisibilityFrame,count)==0x9c0 && sizeof(VisibilityFrame)==0x9d0);

float atmosphere[5][4]{};
void __stdcall StoreAtmosphere(const BYTE* state) {
    constexpr UINT fields[]{0x40,0x90,0xb0,0xa0,0x70};
    for (UINT i=0;i<5;++i) {
        // The attribute routine only initializes the three scattering coefficients when fog is on.
        if (i>0 && i<4 && !GameValue<BYTE>(0x4fae38)) std::fill_n(atmosphere[i],4,0.f);
        else std::memcpy(atmosphere[i],state+fields[i],(i==4 ? 4 : 3)*sizeof(float));
    }
}

bool InstallAtmosphereReader() {
    // Replace the retail upload tail after the engine has evaluated the time-of-day attributes.
    constexpr BYTE expected[]{0x8b,0x35,0x78,0xde,0x93,0,0x8b,0x46,0x44,0x8b,0x88,0x3c,0x06,0,0};
    if (!MatchGameBytes(0x2d70f1,expected,sizeof(expected))) return false;
    BYTE capture[]{0x54,0xe8,0,0,0,0,0xe9,0,0,0,0,0x90,0x90,0x90,0x90};
    const uintptr_t start=reinterpret_cast<uintptr_t>(&GameValue<BYTE>(0x2d70f1));
    const UINT call=UINT(reinterpret_cast<uintptr_t>(&StoreAtmosphere)-(start+6));
    const UINT finish=0x2d71ba-(0x2d70f1+11);
    std::memcpy(capture+2,&call,4); std::memcpy(capture+7,&finish,4);
    return WriteGameBytes(0x2d70f1,capture,sizeof(capture));
}

bool NativeMaterialReady(UINT slot) {
    if (slot>=display->materialInputs.size()) return false;
    const auto* material=GameValue<const BYTE*>(0x53de78+slot*4);
    if (!material || !material[0x40]) return false;
    const auto* selected=*reinterpret_cast<const native_scene::MaterialTechnique12* const*>(material+0x10);
    // Check ownership before reading the technique supplied through the engine.
    const UINT ordinal=*reinterpret_cast<const UINT*>(material+0xc);
    return display->SupportsNativePasses(slot,ordinal,selected);
}

bool SkyResident(const void *solid) {
    return alternate ? alternate->HasSky(solid) : display->HasSolid(solid);
}

void SaveSkyReadback(const std::vector<BYTE> &rgba,FILE *log) {
    if (rgba.empty() || rgba.size()!=size_t(sceneWidth)*sceneHeight*4)
        throw std::runtime_error("Invalid sky readback extent");
    size_t lit=0;
    unsigned low=255,high=0;
    for (size_t i=0;i<rgba.size();i+=4) {
        const unsigned y=(54*rgba[i]+183*rgba[i+1]+19*rgba[i+2])>>8;
        low=std::min(low,y); high=std::max(high,y);
        lit+=y>0;
    }
    if (log) std::fprintf(log,"Sky readback: 1 indexed draw, %zu nonblack pixels in %ux%u, luma=%u..%u\n",
                          lit,sceneWidth,sceneHeight,low,high);
    if (!lit || low==high) throw std::runtime_error("Skydome has no spatial variation");
    wchar_t temp[MAX_PATH]{};
    const auto length=GetTempPathW(MAX_PATH,temp);
    if (!length || length>=MAX_PATH) throw std::runtime_error("Missing sky capture directory");
    std::ofstream output(std::filesystem::path(temp)/L"native-sky.bmp",std::ios::binary);
    output.exceptions(std::ios::badbit|std::ios::failbit);
    BITMAPINFOHEADER h{};
    h.biSize=sizeof(h); h.biWidth=LONG(sceneWidth); h.biHeight=-LONG(sceneHeight);
    h.biPlanes=1; h.biBitCount=32; h.biSizeImage=DWORD(rgba.size());
    BITMAPFILEHEADER bmp{};
    bmp.bfType=0x4d42; bmp.bfOffBits=sizeof(bmp)+sizeof(h); bmp.bfSize=bmp.bfOffBits+h.biSizeImage;
    output.write(reinterpret_cast<const char*>(&bmp),sizeof(bmp));
    output.write(reinterpret_cast<const char*>(&h),sizeof(h));
    auto bgra=rgba;
    for (size_t i=0;i<bgra.size();i+=4) std::swap(bgra[i],bgra[i+2]);
    output.write(reinterpret_cast<const char*>(bgra.data()),bgra.size());
    output.close();
}

void __fastcall SubmitSky(BYTE* view,void*,const BYTE* model,const float* world,void*,UINT flags,void*) try {
    const auto* solid=*reinterpret_cast<const BYTE* const*>(model+0xc);
    if (!SkyResident(solid) || flags!=0x20000) throw std::runtime_error("Unexpected sky submission");
    native_scene::SkyFrame12 frame{};
    std::array<const void*,4> owners{};
    const auto* mesh=*reinterpret_cast<const BYTE* const*>(solid);
    const auto* records=*reinterpret_cast<const BYTE* const*>(mesh+0x14);
    const auto* table=*reinterpret_cast<const BYTE* const*>(solid+0x2c);
    if (!records || !table || *reinterpret_cast<const UINT*>(mesh+0x10)!=1)
        throw std::runtime_error("Unsupported sky material group layout");
    const auto* diffuse=table+8*records[0x18];
    constexpr const char* authored[]{"SKY_NEXGEN_CLOUDS_A","SKY_NEXGEN_CAP_A","SKY_NEXGEN_CLOUDS_B","SKY_NEXGEN_CAP_B"};
    for (UINT i=0;i<4;++i) {
        const auto* info=i ? GameValue<const BYTE*>(0x5829f0+4*(i-1)) : *reinterpret_cast<const BYTE* const*>(diffuse+4);
        const UINT hash=GameFunction<UINT(__cdecl*)(const char*)>(0x60bf0)(authored[i]);
        if (!info || *reinterpret_cast<const UINT*>(info+0x24)!=hash) {
            if (LogFile log; log.file) std::fprintf(log.file,"Sky texture unavailable: %s\n",authored[i]);
            Stop("authored sky material not resident for selected asset profile",unsupported);
        }
        owners[i]=info;
        if (!alternate) frame.images[i]=display->textures.Acquire(info);
    }
    const auto* matrices=*reinterpret_cast<const float* const*>(view);
    const auto* camera=*reinterpret_cast<const BYTE* const*>(view+0x40);
    const auto* environment=GameValue<const float*>(0x5b392c);
    const auto* weather=*reinterpret_cast<const BYTE* const*>(view+0x68);
    if (!environment || !camera || !matrices || !weather) throw std::runtime_error("Incomplete sky view inputs");
    // The engine stores row-vector matrices. The sky vertex program takes a dot product per column.
    for (UINT col=0;col<4;++col) for (UINT row=0;row<4;++row) for (UINT k=0;k<4;++k)
        frame.transform[col][row]+=world[4*row+k]*matrices[32+4*k+col];
    alignas(16) float inverse[16]{};
    GameFunction<void(__cdecl*)(float*,const float*)>(0x2bde60)(inverse,world);
    const auto* position=reinterpret_cast<const float*>(camera+0x40);
    for (UINT col=0;col<3;++col) {
        frame.eye[col]=inverse[12+col];
        for (UINT k=0;k<3;++k) frame.eye[col]+=position[k]*inverse[4*k+col];
        for (UINT k=0;k<4;++k) frame.light[col]+=environment[0x180/4+k]*inverse[4*k+col];
    }
    const auto length=std::hypot(frame.light[0],frame.light[1],frame.light[2]);
    if (!std::isfinite(length) || length<=0) throw std::runtime_error("Invalid sky light vector");
    for (UINT i=0;i<3;++i) frame.light[i]/=length;
    GameFunction<void(__cdecl*)()>(0x2d6cf0)();
    std::memcpy(frame.fog,atmosphere,sizeof(frame.fog));
    const UINT tick=GameValue<UINT>(0x4f8310);
    if (tick!=GameValue<UINT>(0x58854c)) {
        GameValue<UINT>(0x58854c)=tick;
        GameValue<float>(0x588548)+=environment[0]*.5f*GameValue<float>(0x525970)*.04f;
    }
    frame.scroll=GameValue<float>(0x588548);
    float cloud=*reinterpret_cast<const float*>(weather+0x290);
    if (cloud==0) cloud=.1f;
    const float overrideValue=GameValue<float>(0x4fae40);
    if (overrideValue>=0) cloud=overrideValue;
    frame.intensity[0]=std::clamp(cloud*(10.f/3.f),0.f,1.f);
    frame.intensity[1]=std::clamp(2*cloud*cloud,0.f,.8f);
    frame.intensity[2]=std::clamp(cloud*cloud,0.f,.8f);
    LogFile log;
    if (log.file && GetEnvironmentVariableW(L"UNLIMITED_VERIFY_SKY",nullptr,0)) {
        auto row=[&](const char* label,const float* v) {
            std::fprintf(log.file,"Sky %s: %.8g %.8g %.8g %.8g\n",label,v[0],v[1],v[2],v[3]);
        };
        for (const auto& r:frame.transform) row("matrix",r);
        for (const auto& r:frame.fog) row("atmosphere",r);
        row("eye",frame.eye);
        row("weather",native_scene::SkyParameters(frame).weather);
    }
    if (log.file) std::fprintf(log.file,"Sky view %u: 4 authored textures, cloud=%.3f, fog=%.3f, light=(%.3f, %.3f, %.3f)\n",
        *reinterpret_cast<const UINT*>(view+4),cloud,frame.fog[4][3],frame.light[0],frame.light[1],frame.light[2]);
#if __has_include(<renderdoc_app.h>)
    auto* capture=GetEnvironmentVariableW(L"UNLIMITED_CAPTURE_SKY",nullptr,0) ? StartGraphicsCapture() : nullptr;
#endif
    if (alternate) {
        std::vector<BYTE> rgba;
        alternate->PresentSky(solid,frame,owners,rgba);
        SaveSkyReadback(rgba,log.file);
        alternateSkyPresented=true;
    } else display->DrawSkyLayer(solid,frame,log.file);
#if __has_include(<renderdoc_app.h>)
    FinishGraphicsCapture(capture);
#endif
} catch (const std::exception& e) { Stop(e.what(),71); }

void InspectWorldSubmission(FILE* log) {
    alignas(16) VisibilityFrame scene{};
    GameFunction<void(__cdecl*)(VisibilityFrame*)>(0x2bfdd0)(&scene);
    if (scene.count>std::size(scene.views)) throw std::runtime_error("Invalid scene camera count");
    if (log) std::fprintf(log,"World submission: flow=%u views=%u main=%u secondary=%u mirror=%u solids=%zu sky=%08x enabled=%u\n",
        GameValue<UINT>(0x525e90),scene.count,GameValue<BYTE>(0x519658),GameValue<BYTE>(0x5196c8),GameValue<BYTE>(0x519738),
        alternate ? alternate->SkyCount() : display->SolidCount(),GameValue<UINT>(0x586f58),GameValue<BYTE>(0x582bcc));
    const auto* sky=GameValue<const BYTE*>(0x586f5c);
    if (sky && SkyResident(sky)) {
        const auto* mesh=*reinterpret_cast<const BYTE* const*>(sky);
        const auto* records=*reinterpret_cast<const BYTE* const*>(mesh+0x14);
        const auto groups=*reinterpret_cast<const UINT*>(mesh+0x10);
        if (!records || groups!=1) throw std::runtime_error("Invalid sky group count");
        const auto* textures=*reinterpret_cast<const BYTE* const*>(sky+0x2c);
        for (UINT i=0;i<groups;++i) {
            const auto* rec=records+0x68*i;
            if (!textures) throw std::runtime_error("Missing engine sky texture table");
            const auto* info=*reinterpret_cast<const BYTE* const*>(textures+8*rec[0x18]+4);
            if (log) std::fprintf(log,"Sky material group %u: effect=%u triangles=%u diffuse=%.24s hash=%08x requested=%08x\n",
                i,*reinterpret_cast<const UINT*>(rec+0x30),*reinterpret_cast<const UINT*>(rec+0x40),
                info ? reinterpret_cast<const char*>(info+0xc) : "(none)",info ? *reinterpret_cast<const UINT*>(info+0x24) : 0,
                *reinterpret_cast<const UINT*>(textures+8*rec[0x18]));
            if (info && !alternate) (void)display->textures.Acquire(info);
        }
        auto* view=&GameValue<BYTE>(0x519650);
        if (view[8] && *reinterpret_cast<const void* const*>(view+0x40)) {
            if (!NativeMaterialReady(19)) Stop("sky technique has no native implementation",unsupported);
            GameFunction<void(__cdecl*)(BYTE*,int,float)>(0x2db310)(view,0,1.f);
        }
    }
    for (UINT i=0;i<scene.count;++i) {
        const auto& view=scene.views[i];
        // View ranges originate outside C++. A malformed byte span must never
        // enter a pointer loop whose termination requires an exact end address.
        const auto base=reinterpret_cast<uintptr_t>(scene.pool);
        const auto first=reinterpret_cast<uintptr_t>(view.begin);
        const auto last=reinterpret_cast<uintptr_t>(view.end);
        const auto limit=reinterpret_cast<uintptr_t>(scene.limit);
        if (!view.camera || (first!=last && !base) || first<base || last<first || last>limit ||
            first%alignof(VisibleInstance) || (first-base)%sizeof(VisibleInstance) || (last-first)%sizeof(VisibleInstance))
            throw std::runtime_error("Invalid engine visibility list extent");
        const size_t instances=(last-first)/sizeof(VisibleInstance);
        size_t transformed=0,resident=0;
        for (size_t j=0;j<instances;++j) {
            const auto* item=view.begin+j;
            const auto* model=reinterpret_cast<const BYTE*>(item->modelAndFlags & ~uintptr_t(3));
            if (!model || !item->instance) throw std::runtime_error("Invalid visible instance");
            const auto* solid=*reinterpret_cast<const BYTE* const*>(model+0xc);
            if (alternate ? alternate->HasSky(solid) : display->HasSolid(solid)) ++resident;
            if (item->transform) {
                for (UINT element=0;element<16;++element) if (!std::isfinite(item->transform[element]))
                    throw std::runtime_error("Nonfinite visible instance transform");
                ++transformed;
            }
        }
        if (log) std::fprintf(log,"Visible camera %u: %zu instances, %zu resident solids, %zu authored transforms\n",
            *reinterpret_cast<const UINT*>(view.camera+4),instances,resident,transformed);
    }
}

void __cdecl SubmitBootFrame() {
    try {
        static unsigned frames{};
        ++frames;
        const bool report=frames==1 || frames%600==0;
        LogFile log;
        if (!alternate) {
            const size_t images=display->textures.Flush(report ? log.file : nullptr);
            std::array<const float*,24> matrices{};
            unsigned count=0;
            for (UINT i=0;i<matrices.size();++i) {
                const auto offset=0x5195e0+0x70*i;
                if (!GameValue<BYTE>(offset+8) && i<18) continue;
                matrices[i]=GameValue<const float*>(offset);
                if (!matrices[i]) throw std::runtime_error("Missing current engine camera matrices");
                for (UINT j=0;j<48;++j) if (!std::isfinite(matrices[i][j]))
                    throw std::runtime_error("Nonfinite value in active engine camera");
                ++count;
            }
            display->WriteFrameCameras(matrices);
            if (report && log.file) std::fprintf(log.file,"Engine frame: %u current camera matrix sets, %zu resident textures, %zu resident solids, FE=%u worldView=%u\n",
                count,images,display->SolidCount(),GameValue<UINT>(0x4f374c),GameValue<BYTE>(0x519658));
            if (report) display->CheckDiagnostics(log.file);
            if (log.file) std::fflush(log.file);
        }
        // Retail suppresses the whole world traversal during full-screen movie playback.
        const bool movieOwnsView=GameFunction<bool(__cdecl*)()>(0x117a20)();
        if (!movieOwnsView && (GameValue<BYTE>(0x519658) || GameValue<BYTE>(0x5196c8) || GameValue<BYTE>(0x519738))) {
            // The front-end can enable its camera before the world pack arrives.
            // Hold the last complete frame while the retail loader services the request.
            static ULONGLONG skyWaitStart{};
            if (!GameValue<BYTE>(0x582bcc)) GameFunction<void(__cdecl*)()>(0x2d1cf0)();
            if (!GameValue<BYTE>(0x582bcc)) {
                const auto now=GetTickCount64();
                if (!skyWaitStart) {
                    skyWaitStart=now;
                    if (log.file) std::fputs("Waiting for engine sky geometry before presenting world\n",log.file);
                }
                if (now-skyWaitStart<5000) {
                    GameFunction<void(__cdecl*)()>(0x104d00)();
                    return;
                }
            }
            skyWaitStart=0;
            InspectWorldSubmission(log.file);
            if (!alternate) display->textures.Flush(log.file);
            if (log.file) std::fflush(log.file);
            const bool skyReady=alternate ? alternateSkyPresented : display->SkyPresented();
            if (GetEnvironmentVariableW(L"UNLIMITED_VERIFY_SKY",nullptr,0))
                Stop(skyReady ? "sky verification completed" : "sky submission missing",skyReady ? 0 : 71);
            if (skyReady) {
                delete alternate;
                alternate=nullptr;
                delete display;
                display=nullptr;
            }
            Stop("world or mirror camera requires native visible-object and material submission",unsupported);
        }
        submittedMovie=false;
        const UINT state=GameValue<UINT>(0x501794);
        const unsigned layer=GameFunction<UINT16(__cdecl*)(UINT,UINT)>(0x2e6380)(state,state);
        if (layer!=0x188) Stop("unmapped front-end layer",unsupported);
        auto* fe=GameValue<BYTE*>(0x51cae0);
        if (GameValue<UINT>(0x4f374c) && fe)
            reinterpret_cast<void(__thiscall*)(BYTE*)>(&GameValue<BYTE>(0x116f70))(fe);
        if (alternate) {
            const size_t quads=alternate->Count(),draws=alternate->Draws();
            static bool capturedFE=false,capturedFilm=false;
            const bool inspect=quads && ((!capturedFE && !movieFrames) || (!capturedFilm && submittedMovie && movieFrames>=2));
            std::vector<BYTE> rgba;
            alternate->Present(inspect ? &rgba : nullptr);
            if (inspect) {
                size_t lit=0;
                for (size_t i=0;i<rgba.size();i+=4)
                    if (rgba[i] || rgba[i+1] || rgba[i+2]) ++lit;
                if (lit) {
                    if (movieFrames) capturedFilm=true; else capturedFE=true;
                    if (log.file) {
                        std::fprintf(log.file,"Strict %s: FE readback frame=%u VP6=%u quads=%zu draws=%zu lit=%zu/%zu\n",
                            backend,frames,movieFrames,quads,draws,lit,rgba.size()/4);
                        std::fflush(log.file);
                    }
                }
            }
            if (testFE && capturedFE && capturedFilm) Stop("FE and film verification completed",0);
            if (testFE && frames>1200) Stop("FE or film readback missing",71);
            GameFunction<void(__cdecl*)()>(0x104d00)();
            return;
        }
        if (report && log.file) std::fprintf(log.file,"Front-end frame %u: %zu textured polygons\n",frames,display->frontEnd.Count());
        display->textures.Flush(nullptr);
#if __has_include(<renderdoc_app.h>)
        RENDERDOC_API_1_0_0* capture=nullptr;
        if (captureMovieFrame) {
            captureMovieFrame=false;
            capture=StartGraphicsCapture();
        }
#endif
        display->PresentBootFrame(log.file,testFE && submittedMovie && movieFrames>=3,movieFrames!=0);
        if (testFE && frames>1200 && (!display->InterfaceReadback() || !display->filmReadback))
            Stop("FE or film readback missing",71);
        if (testFE && display->InterfaceReadback() && display->filmReadback) {
            if (log.file) std::fflush(log.file);
            Stop("FE and film verification completed",0);
        }
#if __has_include(<renderdoc_app.h>)
        FinishGraphicsCapture(capture);
#endif
        GameFunction<void(__cdecl*)()>(0x104d00)();
    } catch (const std::exception& e) { Stop(e.what(),71); }
}

bool Install() {
    // Keep the engine chunk decoder, CPU material relocation and shared-stream
    // grouping. Register the original aligned payloads with D3D12 after decoding.
    constexpr BYTE indexDevice[]{0x8b,0x0d,0xdc,0x2b,0x98,0};
    constexpr BYTE keepIndices[]{0xe9,0x4c,0,0,0,0x90};
    constexpr BYTE streamMode[]{0xa0,0x90,0x2a,0x98,0};
    constexpr BYTE keepStream[]{0xe9,0x19,0,0,0};
    const auto size = GetTempPathW(MAX_PATH, logPath);
    if (!size || size >= MAX_PATH - 32) return false;
    wcscat(logPath, L"NFSMW-graphics.log");
    // The return value of the first GetAvailableTextureMem is discarded. Preserve
    // the stack adjustment for the preceding engine calls.
    constexpr BYTE query[]{0xa1,0xdc,0x2b,0x98,0x00,0x8b,0x08,0x83,0xc4,0x18,0x50,0xff,0x51,0x10};
    constexpr BYTE discard[]{0x83,0xc4,0x18,0x90,0x90,0x90,0x90,0x90,0x90,0x90,0x90,0x90,0x90,0x90};
    constexpr BYTE caps[]{0xa1,0xdc,0x2b,0x98,0x00,0x8b,0x08};
    constexpr BYTE memoryQuery[]{0xa1,0xdc,0x2b,0x98,0x00,0x8b,0x08,0x50,0xff,0x51,0x10};
    constexpr BYTE skipMemoryQuery[]{0x90,0x90,0x90,0x90,0x90,0x90,0x90,0x90,0x90,0x90,0x90};
    // Enter the CPU constructor loop at 0x6d6072 with ebp=0, then leave via
    // the retail exception-frame epilogue at 0x6d63fe with eax=0.
    constexpr BYTE enterConstructors[]{0x31,0xed,0xe9,0x42,0,0,0};
    constexpr BYTE finishConstructors[]{0x31,0xc0,0xe9,0x88,0,0,0};
    if (!MatchGameBytes(0x2e3fd1,indexDevice,sizeof(indexDevice)) || !MatchGameBytes(0x2e4095,streamMode,sizeof(streamMode)) ||
        !MatchGameBytes(0x2e6d5a, query, sizeof(query)) || !MatchGameBytes(0x2e6db7,memoryQuery,sizeof(memoryQuery)) ||
        !MatchGameBytes(0x2d6029,caps,sizeof(caps)) || !MatchGameBytes(0x2d636f,caps,sizeof(caps))) return false;
    constexpr BYTE oldFrame[]{0xa1,0xf0,0x17,0x90,0,0x33,0xff};
    constexpr BYTE finishFrame[]{0x31,0xff,0xe9,0x72,0x02,0,0};
    constexpr BYTE cubeCallback[]{0x68,0xa0,0xf5,0x6b,0};
    const auto nativeCallback=reinterpret_cast<uintptr_t>(&OnEnvironmentFace);
    if (!MatchGameBytes(0x2e73c8,oldFrame,sizeof(oldFrame)) ||
        !MatchGameBytes(0x2bf6ea,cubeCallback,sizeof(cubeCallback))) return false;
    for (const auto site : {0x33b052,0x33b36b,0x33b483,0x33b4a2,0x33b4c1,0x33b67a,0x33b687,0x33b696,
                            0x348b05,0x3496d4,0x349747})
        if (!RedirectCall(site,0x2bed80,reinterpret_cast<uintptr_t>(&MapVehicleTexture))) return false;
    for (const auto site : {0x33b34e,0x33b40d,0x33b616,0x33b623,0x33b62b,0x33b762,0x33b770,0x33b778,
                            0x3492d9,0x3492f6,0x3499b5,0x3499d9})
        if (!RedirectCall(site,0x2bedb0,reinterpret_cast<uintptr_t>(&UnmapVehicleTexture))) return false;
    return InstallAtmosphereReader() &&
        RedirectCall(0x2db6a7,0x2da9b0,reinterpret_cast<uintptr_t>(&SubmitSky)) &&
        RedirectCall(0x2660c5,0x1abad0,reinterpret_cast<uintptr_t>(&RequestFrontEndSky)) &&
        RedirectCall(0x2e6a40,0x3e7d52,reinterpret_cast<std::uintptr_t>(&Begin)) &&
        RedirectCall(0x2e6a61,0x2c1510,reinterpret_cast<std::uintptr_t>(&ConfigureModes)) &&
        RedirectCall(0x2e6d04,0x2bfbd0,reinterpret_cast<std::uintptr_t>(&CreateSceneDevice)) &&
        RedirectCall(0x2e6d32,0x2bfbd0,reinterpret_cast<std::uintptr_t>(&CreateSceneDevice)) &&
        WriteGameBytes(0x2e6d5a,discard,sizeof(discard)) &&
        WriteGameBytes(0x2d6029,enterConstructors,sizeof(enterConstructors)) &&
        WriteGameBytes(0x2d636f,finishConstructors,sizeof(finishConstructors)) &&
        RedirectCall(0x2e6d8a,0x2bf3e0,reinterpret_cast<std::uintptr_t>(&ReadStandardInputs)) &&
        RedirectCall(0x2e6d8f,0x2d6000,reinterpret_cast<std::uintptr_t>(&CreateMaterialRegistry)) &&
        RedirectCall(0x2e6d94,0x2df9c0,reinterpret_cast<std::uintptr_t>(&ConfigureDeviceSettings)) &&
        RedirectCall(0x2e6d9e,0x2d7500,reinterpret_cast<std::uintptr_t>(&SelectMaterials)) &&
        RedirectCall(0x2e6dad,0x2c00d0,reinterpret_cast<std::uintptr_t>(&InitializeVisibility)) &&
        RedirectCall(0x2e6db2,0x2bd7c0,reinterpret_cast<std::uintptr_t>(&ConfigureCameras)) &&
        WriteGameBytes(0x2e6db7,skipMemoryQuery,sizeof(skipMemoryQuery)) &&
        RedirectCall(0x2e6ddd,0x2c0e80,reinterpret_cast<std::uintptr_t>(&InitializeQuadBatch)) &&
        RedirectCall(0x0fce3f,0x2ddd90,reinterpret_cast<std::uintptr_t>(&UploadEngineTexture)) &&
        RedirectCall(0x2e1985,0x2ddd90,reinterpret_cast<std::uintptr_t>(&UploadEngineTexture)) &&
        RedirectCall(0x0fcf27,0x2dadf0,reinterpret_cast<std::uintptr_t>(&ReleaseEngineTexture)) &&
        WriteGameBytes(0x2e3fd1,keepIndices,sizeof(keepIndices)) && WriteGameBytes(0x2e4095,keepStream,sizeof(keepStream)) &&
        RedirectCall(0x107259,0x2e3ee0,reinterpret_cast<std::uintptr_t>(&LoadSolid)) &&
        RedirectCall(0x1074fa,0x2da900,reinterpret_cast<std::uintptr_t>(&UnloadSolid)) &&
        RedirectCall(0x2dc39c,0x2d4dc0,reinterpret_cast<std::uintptr_t>(&BindVisualTreatment)) &&
        RedirectCall(0x2e73c3,0x2cfce0,reinterpret_cast<std::uintptr_t>(&SubmitBootFrame)) &&
        WriteGameBytes(0x2e73c8,finishFrame,sizeof(finishFrame)) &&
        WriteGameBytes(0x2bf6eb,&nativeCallback,sizeof(nativeCallback)) &&
        RedirectCall(0x126030,movieUploadOriginal,reinterpret_cast<std::uintptr_t>(&UploadDecodedMovie)) &&
        RedirectCall(0x170553,0x2d1260,reinterpret_cast<std::uintptr_t>(&SubmitFrontEndQuad)) &&
        RedirectCall(0x2be70f,0x2d1260,reinterpret_cast<std::uintptr_t>(&SubmitFrontEndQuad)) &&
        RedirectCall(0x2e7251,0x2d7500,reinterpret_cast<std::uintptr_t>(&SelectMaterials)) &&
        RedirectCall(0x2e7279,0x2d7500,reinterpret_cast<std::uintptr_t>(&SelectMaterials)) &&
        RedirectCall(0x2e7260,0x2d4dc0,reinterpret_cast<std::uintptr_t>(&BindVisualTreatment)) &&
        RedirectCall(0x2e7288,0x2d4dc0,reinterpret_cast<std::uintptr_t>(&BindVisualTreatment));
}
} // namespace strict_boot12
