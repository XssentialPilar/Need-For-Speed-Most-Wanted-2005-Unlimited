#pragma once

namespace {
namespace unlimited_console {

std::uintptr_t rendererBase = 0;

using ScenePass = void (__cdecl*)();
ScenePass previousConfigureViews = nullptr;
ScenePass previousDrawViews = nullptr;

bool UsesMultipleWorldViews() {
    // The loader enters the two-view mode before the race and its second
    // render target exist. The native PC controller owns that transition.
    const int renderMode = GameValue<int>(0x582b40);
    const int overrideMode = GameValue<int>(0x582b44);
    const int currentMode = GameValue<int>(0x582b3c);
    return renderMode >= 3 || currentMode >= 3 || overrideMode >= 3 || unlimited_split_screen::RaceActive();
}

void __cdecl ConfigureWorldViews() {
    if (UsesMultipleWorldViews()) previousConfigureViews();
    else reinterpret_cast<ScenePass>(rendererBase + 0x2fd80)();
}

void __cdecl DrawWorldViews() {
    unlimited_material_occlusion::RefreshBindings(trackedDevice);
    const auto draw = reinterpret_cast<ScenePass>(rendererBase + 0x2ff20);
    if (unlimited_split_screen::DrawingPlayerPane()) {
        // Each Unlimited pane owns view 1 for the duration of its render. Use
        // the console single-view passes before the split compositor captures it.
        auto& mode = GameValue<int>(0x582b3c);
        const int saved = mode;
        mode = 2;
        draw();
        mode = saved;
    } else if (UsesMultipleWorldViews()) {
        previousDrawViews();
    } else {
        draw();
    }
}

void __cdecl SetWorldFrontendMatrix(D3DMATRIX* matrix, int view) {
    using SetMatrix = void (__cdecl*)(D3DMATRIX*, int);
    reinterpret_cast<SetMatrix>(rendererBase + 0x2e9a0)(matrix, view);
    // The frontend submits 640 x 480 coordinates. The HUD, mouse and FE
    // share Unlimited's fitted canvas, including when it is split into panes.
    const auto width = requestedDisplay.BackBufferWidth, height = requestedDisplay.BackBufferHeight;
    if (!width || !height) return;
    const auto layout = MakeAspectLayout(width, height);
    D3DMATRIX fitted{};
    fitted._11 = layout.hudX;
    fitted._22 = layout.hudY;
    fitted._33 = fitted._44 = 1;
    fitted._41 = -1.0f / width;
    fitted._42 = 1.0f / height;
    *reinterpret_cast<D3DMATRIX*>(rendererBase + 0x61568) = fitted;
}

void __cdecl InitializeWorldScene() {
    GameFunction<void (__cdecl*)()>(0x1abad0)();
    // These materials reference the live attribute vault. The renderer loads
    // the FE sky model here, after the engine registers global resources.
    reinterpret_cast<void (__cdecl*)()>(rendererBase + 0x384d0)();
    if (LogFile log; log.file) std::fprintf(log.file, "World scene: frontend sky and lighting initialized\n");
}

bool SkipUnusedWorldShadowSurface() {
    if (!rendererBase) return false;
    // This component only stores and releases this standalone surface.
    // The shadow views use the engine's matched render/depth atlas.
    auto* instruction = reinterpret_cast<std::uint8_t*>(rendererBase + 0x3540c);
    std::uint8_t expected[]{
        0x8b,0x0d,0xdc,0x2b,0x98,0x00, 0xa1,0xb1,0x86,0x6c,0x00, 0x6a,0x00,
        0x68,0,0,0,0, 0x8b,0x11, 0x6a,0x00, 0x6a,0x00, 0x6a,0x00, 0x6a,0x4b,
        0x50,0x50,0x51, 0xff,0x52,0x74
    };
    const auto slot = rendererBase + 0x61120;
    std::memcpy(expected + 14, &slot, sizeof(slot));
    constexpr std::uint8_t jump[]{0xeb, sizeof(expected) - 2};
    return std::memcmp(instruction, expected, sizeof(expected)) == 0 &&
           WriteCodeBytes(instruction, jump, sizeof(jump));
}

void __cdecl ReleaseWorldDisplayBindings() {
    // The component releases its own references to these render textures,
    // but its D3DX effect parameters keep independent references.
    constexpr struct { std::uintptr_t owner, handle, texture; } bindings[] = {
        {0x5e388, 0x5e40c, 0x61144}, {0x5da50, 0x5dad4, 0x61144},
        {0x5cb90, 0x5cc14, 0x61158}, {0x5e560, 0x5e5e4, 0x61158},
        {0x5e738, 0x5e798, 0x61124},
    };
    using ReadTexture = HRESULT (WINAPI*)(void*, const char*, IDirect3DBaseTexture9**);
    for (const auto& binding : bindings) {
        auto* texture = *reinterpret_cast<IDirect3DBaseTexture9* const*>(rendererBase + binding.texture);
        auto* owner = *reinterpret_cast<const char* const* const*>(rendererBase + binding.owner);
        auto* handle = *reinterpret_cast<const char* const*>(rendererBase + binding.handle);
        if (!texture || !owner || !*owner || !handle) continue;
        auto* effect = *reinterpret_cast<void* const*>(*owner + 0x48);
        if (!effect) continue;
        auto** methods = *reinterpret_cast<void***>(effect);
        movie_pass::Com<IDirect3DBaseTexture9> bound;
        if (SUCCEEDED(reinterpret_cast<ReadTexture>(methods[0xd4 / sizeof(void*)])(effect, handle, bound.Put())) &&
            bound.Get() == texture)
            reinterpret_cast<unlimited_textures::EffectBind>(methods[0xd0 / sizeof(void*)])(effect, handle, nullptr);
    }
}

bool RouteWorldDisplayRecovery() {
    // The original World360 wrapper rebinds textures even if Reset fails.
    // Move its post-reset work into the common rebuild for both callers.
    constexpr std::uintptr_t wrapper = 0x35110;
    constexpr std::uintptr_t rebind = 0x35170;
    constexpr std::uint8_t expected[] = {
        0x51,0xb8,0xd0,0xb0,0x6d,0,0xff,0xd0,0xe8,0x53,0,0,0,0x59,0xc3
    };
    const auto image = rendererBase;
    if (!image) return false;
    if (std::memcmp(reinterpret_cast<const void*>(image + wrapper), expected, sizeof(expected)) ||
        !RedirectCall(0x2e72c1, image + wrapper - reinterpret_cast<std::uintptr_t>(engine),
                      reinterpret_cast<std::uintptr_t>(&RebuildGameDisplay))) return false;
    releaseWorldDisplayBindings = &ReleaseWorldDisplayBindings;
    restoreWorldDisplayBindings = reinterpret_cast<ScenePass>(image + rebind);
    return true;
}

const char* SelectWorldRenderer() {
    if (!openGameFile || nativePassesAtStartup != 9) return "PC";
    const unsigned profile = GetPrivateProfileIntW(L"Graphics", L"X360WorldShaders", 1, settingsPath);
    constexpr const char* profiles[] = {"", "U360", "U36L", "U36T", "U36S"};
    if (profile == 0 || profile >= std::size(profiles)) return "PC";
    if (GetModuleHandleW(L"X360Stuff.asi")) return "standalone renderer present";
    if (!WorldTextureArchivesReady()) return "incomplete world textures";
    WIN32_FILE_ATTRIBUTE_DATA sky{};
    if (!GetFileAttributesExA("FRONTEND\\PLATFORMS\\NextGenSky.BIN", GetFileExInfoStandard, &sky) ||
        (sky.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || !sky.nFileSizeLow) return "missing frontend sky";
    constexpr const char* programs[] = {"car", "carnormalmap", "debugPoly", "glassreflectshader", "grass", "hdr",
        "particles", "shadowscreenfilter", "shadowvolume", "sky", "standard", "trees", "visualtreatment",
        "waterseashader", "world", "worldbone", "worldnormalmap", "worldreflect"};
    for (auto* program : programs) {
        char path[80]{};
        std::snprintf(path, sizeof(path), "FX\\%s\\%s.fx.o", profiles[profile], program);
        WIN32_FILE_ATTRIBUTE_DATA file{};
        if (!GetFileAttributesExA(path, GetFileExInfoStandard, &file) ||
            (file.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || !file.nFileSizeLow) return "incomplete shader set";
    }
    constexpr char component[] = "UnlimitedCommunity\\World360.dll";
    if (!MatchConsoleAsset(component, 402944, 0xde34f543)) return "missing or incompatible component";
    wchar_t path[MAX_PATH]{};
    const auto length = GetFullPathNameW(L"UnlimitedCommunity\\World360.dll", MAX_PATH, path, nullptr);
    if (!length || length >= MAX_PATH) return "component path unavailable";
    auto* module = LoadLibraryW(path);
    if (!module) return "component loading failed";
    const auto image = reinterpret_cast<std::uintptr_t>(module);
    if (!display_targets::InstallWorldSize(image)) {
        FreeLibrary(module);
        return "incompatible world target sizing";
    }
    auto* cfg = reinterpret_cast<char*>(image + 0x60fb8);
    const auto configLength = GetFullPathNameA("UnlimitedCommunity\\World360.ini", MAX_PATH, cfg, nullptr);
    if (!configLength || configLength >= MAX_PATH) { FreeLibrary(module); return "configuration path unavailable"; }
    if (profile != 1) {
        for (const auto rva : {0x4b618u, 0x4bee8u}) {
            auto* name = reinterpret_cast<char*>(image + rva + 3);
            DWORD oldProtect = 0;
            if (!VirtualProtect(name, 4, PAGE_READWRITE, &oldProtect)) {
                FreeLibrary(module);
                return "shader profile unavailable";
            }
            std::memcpy(name, profiles[profile], 4);
            VirtualProtect(name, 4, oldProtect, &oldProtect);
        }
    }
    // Only the cubemap glass uses the PC bezel coordinates. Other frontend
    // elements retain the scaling profile chosen in the component configuration.
    auto* mirrorLayout = reinterpret_cast<std::uint8_t*>(image + 0x34397);
    const auto scalingOption = image + 0x5bff4;
    constexpr std::uint8_t pcMirrorLayout[] = {0xb8, 2, 0, 0, 0};
    if (mirrorLayout[0] != 0xa1 || std::memcmp(mirrorLayout + 1, &scalingOption, 4) != 0 ||
        !WriteCodeBytes(mirrorLayout, pcMirrorLayout, sizeof(pcMirrorLayout))) {
        FreeLibrary(module);
        return "mirror layout unavailable";
    }
    auto** effectImport = reinterpret_cast<void**>(image + 0x401b0);
    const auto d3dx = GetModuleHandleW(L"d3dx9_26.dll");
    const auto create = d3dx ? GetProcAddress(d3dx, "D3DXCreateEffect") : nullptr;
    if (!create || *effectImport != reinterpret_cast<void*>(create)) {
        FreeLibrary(module);
        return "incompatible D3DX effect interface";
    }
    unlimited_textures::nativeMemoryEffect = reinterpret_cast<unlimited_textures::CreateMemoryEffect>(
        reinterpret_cast<std::uintptr_t>(create));
    if (!ReplaceMethod(effectImport, 0, reinterpret_cast<void*>(&unlimited_textures::CreateWorldEffect))) {
        FreeLibrary(module);
        return "effect binding unavailable";
    }
    if (!RedirectCall(0x2660c5, 0x1abad0, reinterpret_cast<std::uintptr_t>(&InitializeWorldScene))) {
        FreeLibrary(module);
        return "world scene initialization unavailable";
    }
    shaderTexturesSelected = true;
    rendererBase = image;
    using Init = void (__cdecl*)();
    reinterpret_cast<Init>(image + 0x2be30)();
    // The authored renderer has a second 60 Hz frontend limiter. Unlimited
    // advances frontend animations on their own clock and paces all game views.
    *reinterpret_cast<std::uint8_t*>(image + 0x5bffc) = 0;
    reinterpret_cast<Init>(image + 0x38930)();
    // The console passes populate the reflection faces and run the exposure chain.
    // Its saved callees include the previously installed Unlimited view controller.
    previousConfigureViews = *reinterpret_cast<ScenePass*>(image + 0x61180);
    previousDrawViews = *reinterpret_cast<ScenePass*>(image + 0x611cc);
    const auto game = reinterpret_cast<std::uintptr_t>(engine);
    RedirectCall(0x2e7300, image+0x2fd80-game, reinterpret_cast<std::uintptr_t>(&ConfigureWorldViews));
    RedirectCall(0x2e759c, image+0x2ff20-game, reinterpret_cast<std::uintptr_t>(&DrawWorldViews));
    RedirectCall(0x2e6fb7, image+0x2e9a0-game, reinterpret_cast<std::uintptr_t>(&SetWorldFrontendMatrix));
    return profiles[profile];
}

} // namespace unlimited_console
} // namespace
