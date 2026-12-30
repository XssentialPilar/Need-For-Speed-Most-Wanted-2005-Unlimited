#include "../../../src/renderer/materials/material_occlusion_d3d9.hpp"
#include "../../../src/renderer/movies/movie_d3d.hpp"
#include "../../../src/renderer/materials/material_solar_d3d9.hpp"
#include <dxgi1_4.h>
#include <atomic>
#include <filesystem>
#include <fstream>
#include <map>

// Supply the device and patch callbacks from the standalone renderer fixture.
IDirect3DDevice9* trackedDevice{};
DWORD displayDeviceThread{};
IDXGIAdapter3* adapter{};
bool nativeShadowComparison{};
wchar_t logPath[MAX_PATH]{};
struct LogFile { FILE* file = stdout; };
bool ReplaceMethod(void** table, size_t index, void* replacement) {
    DWORD protection{};
    auto** slot = table + index;
    if (!VirtualProtect(slot, sizeof(*slot), PAGE_READWRITE, &protection)) return false;
    *slot = replacement;
    DWORD ignored{};
    VirtualProtect(slot, sizeof(*slot), protection, &ignored);
    return true;
}
template<class T> T& GameValue(std::uintptr_t) { static T unused{}; return unused; }
bool WriteGameBytes(std::uintptr_t, const void*, size_t) { return false; }
#include "../../../src/assets/nfs_textures.hpp"
#include "../../../src/renderer/materials/nfs_material_occlusion.hpp"

using movie_pass::Com;
using movie_pass::Require;

__attribute__((naked)) HRESULT WINAPI DrawFixtureGroup(const BYTE*,IDirect3DDevice9*,void (*)()) {
    asm volatile("pushl %ebp\n"
                 "movl 8(%esp), %ebp\n"
                 "movl 12(%esp), %eax\n"
                 "movl 16(%esp), %edx\n"
                 "pushl $7\n"
                 "pushl $5\n"
                 "pushl $21\n"
                 "pushl $0\n"
                 "pushl $0\n"
                 "pushl $4\n"
                 "pushl %eax\n"
                 "call *%edx\n"
                 "popl %ebp\n"
                 "ret $12\n");
}

// Reproduce the retail loop's stack locals and nonvolatile register assignments.
__attribute__((naked)) HRESULT WINAPI DrawFixtureQueue(const world_batch::Item*,IDirect3DDevice9*,const world_batch::Key*,void (*)()) {
    asm volatile("pushl %ebp\n"
                 "pushl %esi\n"
                 "pushl %ebx\n"
                 "movl 16(%esp), %esi\n"
                 "movl 20(%esp), %eax\n"
                 "movl 24(%esp), %ecx\n"
                 "movl 28(%esp), %edx\n"
                 "movl (%esi), %ebp\n"
                 "movl $1, %ebx\n"
                 "subl $32, %esp\n"
                 "movl %ecx, 20(%esp)\n"
                 "movl $0, 28(%esp)\n"
                 "pushl $7\n"
                 "pushl $5\n"
                 "pushl $21\n"
                 "pushl $0\n"
                 "pushl $0\n"
                 "pushl $4\n"
                 "pushl %eax\n"
                 "call *%edx\n"
                 "cmpl $1, 28(%esp)\n"
                 "jne 1f\n"
                 "movl 56(%esp), %ecx\n"
                 "addl $8, %ecx\n"
                 "cmpl %ecx, 20(%esp)\n"
                 "je 2f\n"
                 "1: movl $0x8000ffff, %eax\n"
                 "2: addl $32, %esp\n"
                 "popl %ebx\n"
                 "popl %esi\n"
                 "popl %ebp\n"
                 "ret $16\n");
}

bool expectBatch{};
HRESULT WINAPI FixtureIndexedDraw(IDirect3DDevice9*,D3DPRIMITIVETYPE type,INT base,
                                  UINT minimum,UINT vertices,UINT index,UINT count) {
    const auto* group=unlimited_material_occlusion::worldGroup;
    return group && group->lower.x==-4.f && group->upper.z==(expectBatch ? 9.f : 6.f) && type==D3DPT_TRIANGLELIST &&
           base==0 && minimum==0 && vertices==21 && index==5 && count==(expectBatch ? 10u : 7u) ? S_OK : E_UNEXPECTED;
}

std::vector<DWORD> ReadShader(const char* path) {
    std::ifstream source(path, std::ios::binary | std::ios::ate);
    const auto size = source.tellg();
    if (size < 4 || size % 4 || size > 65536) throw std::runtime_error("Invalid fixture shader");
    std::vector<DWORD> words(static_cast<size_t>(size) / sizeof(DWORD));
    source.seekg(0);
    if (!source.read(reinterpret_cast<char*>(words.data()), size))
        throw std::runtime_error("Unreadable fixture shader");
    return words;
}

// The real renderer retries on the next frame. The fixture has no present
// loop, so allow pending archive reads to finish without an unbounded wait.
void DrainMasks(IDirect3DDevice9* device, unsigned uploads = 2, unsigned edge = 2048) {
    namespace ao = unlimited_material_occlusion;
    const auto start = GetTickCount64();
    do {
        const auto before = ao::pendingCount;
        const auto first = ao::pendingStart;
        ao::Service(device, uploads, edge);
        if (ao::pendingCount > before) throw std::runtime_error("Mask queue grew while draining");
        unsigned uploaded = 0;
        for (unsigned i = 0; i < before - ao::pendingCount; ++i) {
            const auto index = ao::pendingMasks[(first + i) % ao::pendingMasks.size()];
            if (ao::masks[index].texture.Get()) ++uploaded;
        }
        if (uploaded > uploads) throw std::runtime_error("Exceeded mask upload budget");
        if (!ao::pendingCount) return;
        if (GetTickCount64() - start > 10000) throw std::runtime_error("Mask queue timeout");
        if (before == ao::pendingCount) Sleep(1);
    } while (true);
}

struct ExpectedMask {
    unsigned width, height, levels, offset, bytes;
    bool Streamed() const { return bytes > 128 * 1024 && bytes <= 6 * 1024 * 1024; }
};

ExpectedMask Expected(const unlimited_textures::Entry& entry, unsigned limit) {
    if (entry.format != D3DFMT_L8) throw std::runtime_error("Expected authored L8 masks");
    ExpectedMask m{entry.width, entry.height, entry.levels, entry.offset, entry.bytes};
    while (m.levels > 1 && std::max(m.width, m.height) > limit) {
        const unsigned pixels = m.width * m.height;
        m.offset += pixels;
        m.bytes -= pixels;
        m.width = std::max(1u, m.width / 2);
        m.height = std::max(1u, m.height / 2);
        --m.levels;
    }
    return m;
}

void CheckMask(unsigned index, unsigned edge) {
    namespace ao = unlimited_material_occlusion;
    const auto& entry = unlimited_textures::materialOcclusion.entries[index];
    const auto& mask = ao::masks[index];
    const auto expected = Expected(entry, edge);
    auto* texture = mask.texture.Get();
    if (!texture || mask.queued || mask.retry || ao::MaterialMask(entry.hash) != texture)
        throw std::runtime_error("Completed mask was missing, retried or requeued");
    D3DSURFACE_DESC desc{};
    Require(texture->GetLevelDesc(0, &desc), "Describe streamed mask");
    if (desc.Width != expected.width || desc.Height != expected.height || desc.Format != D3DFMT_L8 ||
        texture->GetLevelCount() != expected.levels)
        throw std::runtime_error("Wrong streamed mask size, format or mip count");
}

void CheckMaskReset() {
    namespace ao = unlimited_material_occlusion;
    ao::ResetDevice();
    if (ao::pendingCount || ao::pendingStart || ao::readingMask || ao::maskRead.Data() ||
        unlimited_textures::materialOcclusion.readAhead != INVALID_HANDLE_VALUE ||
        unlimited_textures::allocated != 0)
        throw std::runtime_error("Read, allocation or queue survived reset");
    for (auto& mask : ao::masks)
        if (mask.queued || mask.retry || mask.lastUse || mask.texture.Get())
            throw std::runtime_error("Stale mask after reset");
    for (auto* cached : ao::maskLookup)
        if (cached) throw std::runtime_error("Stale lookup after reset");
}

void TestMaskStream(IDirect3DDevice9* device, D3DPRESENT_PARAMETERS& pp, const std::filesystem::path& folder) {
    static_assert(sizeof(void*) == 4);
    namespace ao = unlimited_material_occlusion;
    using unlimited_streaming::ReadResult;
    auto& pack = unlimited_textures::materialOcclusion;
    const auto fixture = (std::filesystem::absolute(folder) / "NFSMW-Unlimited.ini").wstring();
    unlimited_textures::OpenPack(pack, fixture.c_str(), L"MaterialOcclusion.bin");
    if (pack.count != 462) throw std::runtime_error("Expected the 462-mask PC pack");
    std::ifstream archive(folder / "MaterialOcclusion.bin", std::ios::binary);
    if (!archive) throw std::runtime_error("Unreadable mask archive");
    trackedDevice = device;
    displayDeviceThread = GetCurrentThreadId();
    const auto& entries = pack.entries;
    const auto large = std::find_if(entries.begin(), entries.begin() + pack.count, [](const auto& e) {
        return e.width > 512 && Expected(e, 512).Streamed();
    });
    if (large == entries.begin() + pack.count) throw std::runtime_error("No large mask in fixture");
    for (const unsigned edge : {512u, 2048u}) {
        const unsigned budget = edge == 512 ? 1 : 2;
        if (ao::MaterialMask(0) || ao::pendingCount) throw std::runtime_error("Unknown mask entered queue");
        ao::MaterialMask(large->hash);
        ao::Service(device, 0, edge);
        if (!ao::readingMask || !ao::maskRead.Data() || ao::pendingCount != 1 || ao::MaterialMask(large->hash))
            throw std::runtime_error("Zero-budget frame did not defer the upload");
        CheckMaskReset(); // Cancel before polling, including an outstanding kernel operation.
        Require(device->Reset(&pp), "Reset hidden D3D9 device after pending read");
        // A car or scenery item can leave the view while its request is in
        // flight. Expiry must release the head, leaving its budget for the next mask.
        const unsigned old = static_cast<unsigned>(large - entries.begin());
        const unsigned next = (old + 1) % pack.count;
        ao::MaterialMask(large->hash);
        ao::Service(device, 0, edge);
        ao::masks[old].lastUse = GetTickCount64() - 1500;
        ao::MaterialMask(entries[next].hash);
        DrainMasks(device, 1, edge);
        // A stale request doesn't count as an upload.
        if (ao::masks[old].queued || ao::masks[old].texture.Get() || ao::masks[old].retry || ao::readingMask)
            throw std::runtime_error("Expired read loaded a stale mask");
        CheckMask(next, edge);
        ao::masks[next].lastUse = GetTickCount64() - 13000;
        ao::lastTrim = GetTickCount64() - 1100;
        ao::Service(device, 0, edge);
        if (ao::masks[next].texture.Get()) throw std::runtime_error("Idle mask was not trimmed");
        CheckMaskReset();
        unsigned prefetches = 0, pending = 0;
        std::vector<BYTE> reference;
        const auto started = GetTickCount64();
        for (unsigned base = 0; base < pack.count; base += ao::pendingMasks.size()) {
            const unsigned end = std::min(pack.count, base + unsigned(ao::pendingMasks.size()));
            for (unsigned i = base; i < end; ++i) {
                if (ao::MaterialMask(entries[i].hash) || ao::MaterialMask(entries[i].hash) ||
                    ao::pendingCount != i - base + 1)
                    throw std::runtime_error("Cache collision or duplicate queue entry");
            }
            if (end < pack.count && (ao::MaterialMask(entries[end].hash) || ao::masks[end].queued ||
                                     ao::pendingCount != ao::pendingMasks.size()))
                throw std::runtime_error("Queue overflow corrupted the next mask");
            for (unsigned i = base; i < end; ++i) {
                const auto expected = Expected(entries[i], edge);
                const auto before = ao::pendingCount;
                ao::MaterialMask(entries[i].hash);
                ao::Service(device, 0, edge);
                if (ao::pendingCount != before || ao::pendingMasks[ao::pendingStart] != i ||
                    ao::readingMask != expected.Streamed() || ao::masks[i].texture.Get())
                    throw std::runtime_error("Unexpected prefetch state");
                if (ao::readingMask) {
                    ++prefetches;
                    const auto start = GetTickCount64();
                    while (ao::maskRead.Poll() == ReadResult::Pending) {
                        ++pending;
                        if (GetTickCount64() - start > 5000) throw std::runtime_error("Mask read timeout");
                        ao::Service(device, 0, edge);
                        Sleep(1);
                    }
                    reference.resize(expected.bytes);
                    archive.seekg(expected.offset);
                    if (ao::maskRead.Poll() != ReadResult::Complete || ao::maskRead.Offset() != expected.offset ||
                        ao::maskRead.Size() != expected.bytes ||
                        !archive.read(reinterpret_cast<char*>(reference.data()), expected.bytes) ||
                        std::memcmp(reference.data(), ao::maskRead.Data(), expected.bytes))
                        throw std::runtime_error("Prefetched mip bytes differ from the archive");
                    ao::Service(device, 0, edge);
                    if (ao::masks[i].texture.Get() || ao::pendingCount != before)
                        throw std::runtime_error("Ready read bypassed zero upload budget");
                }
                ao::Service(device, 1, edge);
                CheckMask(i, edge);
                if (ao::pendingCount + 1 != before) throw std::runtime_error("Wrong upload count");
            }
        }
        for (unsigned i = pack.count; i; --i) CheckMask(i - 1, edge);
        if (ao::pendingCount || ao::readingMask || !prefetches)
            throw std::runtime_error("Nonempty queue after reverse cache traversal");
        std::printf("PASS edge %u, %u masks, %u prefetched byte comparisons, %u pending polls, %llu ms\n",
                    edge, pack.count, prefetches, pending, GetTickCount64() - started);
        CheckMaskReset();
        for (unsigned i = 0; i < ao::pendingMasks.size(); ++i) ao::MaterialMask(entries[i].hash);
        DrainMasks(device, budget, edge);
        for (unsigned i = 0; i < ao::pendingMasks.size(); ++i) CheckMask(i, edge);
        CheckMaskReset();
    }
    CloseHandle(pack.file);
    pack.file = INVALID_HANDLE_VALUE;
    std::puts("PASS overflow, deduplication, zero-budget reads, upload limits, cache hits and D3D9 reset");
}

int main(int argc, char** argv) try {
    const bool testMasks = argc == 3 && std::string_view(argv[1]) == "--mask-stream";
    const bool testVertexRead = argc == 5 && std::string_view(argv[1]) == "--vertex-read";
    const bool testRepaved = argc == 13 && std::string(argv[10]) == "--repaved";
    const bool testSolar = testRepaved || (argc == 13 && std::string(argv[10]) == "--solar");
    const bool testStreaming = argc == 14 && std::string(argv[10]) == "--streaming";
    const bool testRelief = testStreaming || testSolar || (argc == 13 && std::string(argv[10]) == "--relief");
    const bool testPairs = testRelief || (argc == 13 && std::string(argv[10]) == "--pairs");
    const bool testCracks = testPairs || (argc == 11 && std::string(argv[10]) == "--cracks");
    if (argc != 10 && !testCracks && !testVertexRead && !testMasks)
        throw std::runtime_error("Pass four world shaders, four car shaders and the pack folder. Use --mask-stream <UnlimitedCommunity>, --vertex-read with two large supported vertex shaders and one unsupported vertex shader, or a material test mode.");
    constexpr UINT width = 64, height = 32;
    const HWND window = CreateWindowW(L"STATIC", L"", WS_POPUP, 0, 0, width, height,
                                      nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    if (!window) throw std::runtime_error("Could not create the offscreen test window");
    Com<IDirect3D9Ex> api;
    Require(Direct3DCreate9Ex(D3D_SDK_VERSION, api.Put()), "Create D3D9Ex");
    D3DPRESENT_PARAMETERS pp{};
    pp.Windowed = TRUE;
    pp.hDeviceWindow = window;
    pp.BackBufferWidth = width;
    pp.BackBufferHeight = height;
    pp.SwapEffect = D3DSWAPEFFECT_DISCARD;
    pp.BackBufferFormat = D3DFMT_A8R8G8B8;
    Com<IDirect3DDevice9> device;
    Require(api->CreateDevice(0,D3DDEVTYPE_HAL,window,D3DCREATE_SOFTWARE_VERTEXPROCESSING,&pp,device.Put()),"Create device");
    D3DADAPTER_IDENTIFIER9 gpu{};
    Require(api->GetAdapterIdentifier(0,0,&gpu), "Identify test GPU");
    std::printf("GPU: %s\n", gpu.Description);

    if (testMasks) {
        TestMaskStream(device.Get(), pp, argv[2]);
        DestroyWindow(window);
        return 0;
    }

    if (testVertexRead) {
        for (int i = 2; i < argc; ++i) {
            const auto words = ReadShader(argv[i]);
            Com<IDirect3DVertexShader9> native;
            Require(device->CreateVertexShader(words.data(),native.Put()), "Create the original large vertex shader");
            UINT size{};
            Require(native->GetFunction(nullptr,&size), "Query native shader byte count");
            if (size <= 2048) throw std::runtime_error("The shader must exceed the previous stack buffer");
            auto* linked = unlimited_material_occlusion::LinkReceiver(device.Get(),native.Get());
            if ((linked != nullptr) != (i < 4) ||
                linked != unlimited_material_occlusion::LinkReceiver(device.Get(),native.Get()))
                throw std::runtime_error("Large solar receiver must be linked or skipped consistently");
            std::printf("Read %u native bytes, %s\n", size, linked ? "solar receiver linked" : "stock vertex shader preserved");
        }
        // The stock call site uses EBP for the material-group record.
        void* vtable[83]{};
        vtable[82]=reinterpret_cast<void*>(&FixtureIndexedDraw);
        void** fakeDevice=vtable;
        BYTE record[0x68]{};
        constexpr float bounds[]{-4,-3,-2,4,5,6};
        std::memcpy(record,bounds,sizeof(bounds));
        Require(DrawFixtureGroup(record,reinterpret_cast<IDirect3DDevice9*>(&fakeDevice),
                                 &unlimited_material_occlusion::SubmitWorldGroup),"Forward the selected geometry with its authored bounds");
        if (unlimited_material_occlusion::worldGroup) throw std::runtime_error("Draw scope leaked");
        std::puts("Original x86 draw arguments and material group scope verified");
        BYTE second[0x68]{};
        const auto set=[](BYTE* entry,unsigned offset,DWORD n){std::memcpy(entry+offset,&n,4);};
        set(record,0x40,7); set(record,0x44,5); set(record,0x54,1); set(record,0x58,21);
        std::memcpy(second,record,sizeof(record));
        const float z=9.f;
        std::memcpy(second+20,&z,4);
        set(second,0x40,3); set(second,0x44,26);
        world_batch::Item queue[]{{record,{}},{second,{}}};
        const world_batch::Key keys[]{{0,0},{1,0}};
        DWORD size=2;
        trackedDevice=reinterpret_cast<IDirect3DDevice9*>(&fakeDevice);
        displayDeviceThread=GetCurrentThreadId();
        unlimited_material_occlusion::nativeQueue=queue;
        unlimited_material_occlusion::nativeQueueSize=&size;
        expectBatch=true;
        Require(DrawFixtureQueue(queue,trackedDevice,keys,&unlimited_material_occlusion::SubmitQueuedGroup),
                "Native queue advance, combined draw and union of mesh bounds");
        solar_occlusion::Group box{};
        UINT count=7;
        for(unsigned field=0;field<16;++field) {
            queue[1].state[field]=1;
            if(world_batch::Extend(queue,size,{keys,0,0},queue,5,21,count,box) || count!=7)
                throw std::runtime_error("Different material states must not merge");
            queue[1].state[field]=0;
        }
        set(second,0x44,27);
        if(world_batch::Extend(queue,size,{keys,0,0},queue,5,21,count,box) || count!=7)
            throw std::runtime_error("Noncontiguous geometry must not merge");
        std::puts("Native queue merged two ranges and rejected incompatible state or indices");
        unlimited_material_occlusion::ResetDevice();
        DestroyWindow(window);
        return 0;
    }

    Com<IDirect3DPixelShader9> original, variant, carOriginal, carVariant;
    for (int i = 1; i <= 8; ++i) {
        const auto words = ReadShader(argv[i]);
        std::vector<DWORD> rewritten;
        if (!material_occlusion::BuildVariant(words.data(), words.size(), rewritten))
            throw std::runtime_error("Could not identify the ambient term");
        Com<IDirect3DPixelShader9> native, shaded;
        Require(device->CreatePixelShader(words.data(), native.Put()), "Create original world shader");
        Require(device->CreatePixelShader(rewritten.data(), shaded.Put()), "Create material AO shader");
        if (i == 1) {
            original.Swap(native);
            variant.Swap(shaded);
        } else if (i == 7) {
            carOriginal.Swap(native);
            carVariant.Swap(shaded);
        }
        if (i == 2 || i == 3 || i == 5 || i == 6 || i == 8) {
            DWORD fingerprint = 2166136261u;
            for (DWORD word : words) fingerprint = (fingerprint ^ word) * 16777619u;
            const auto& recipes = unlimited_shadow_filter::comparisonShaders;
            const auto match = std::find_if(std::begin(recipes), std::end(recipes),
                [&](const auto& recipe) { return recipe.fingerprint == fingerprint && recipe.words == words.size(); });
            std::vector<DWORD> shadows;
            if (match == std::end(recipes) || !unlimited_shadow_filter::BuildComparisonShader(words.data(), *match, shadows) ||
                !material_occlusion::BuildVariant(shadows.data(), shadows.size(), rewritten))
                throw std::runtime_error("Material AO must compose with the fractional shadow filter");
            Require(device->CreatePixelShader(rewritten.data(), shaded.Put()), "Create combined shadow/material shader");
        }
        std::printf("Validated material variant %d\n", i);
    }

    Com<IDirect3DSurface9> target, staging;
    Require(device->GetRenderTarget(0,target.Put()), "Get draw target");
    Require(device->CreateOffscreenPlainSurface(width,height,pp.BackBufferFormat,D3DPOOL_SYSTEMMEM,staging.Put(),nullptr),
            "Create color readback");
    Com<IDirect3DTexture9> base, mask;
    const auto upload = [&](D3DFORMAT format, auto pixels, Com<IDirect3DTexture9>& texture) {
        Com<IDirect3DTexture9> source;
        Require(device->CreateTexture(2,1,1,0,format,D3DPOOL_SYSTEMMEM,source.Put(),nullptr), "Create texture upload");
        D3DLOCKED_RECT mapped{};
        Require(source->LockRect(0,&mapped,nullptr,0), "Map pixels");
        std::memcpy(mapped.pBits,pixels.data(),sizeof(pixels));
        Require(source->UnlockRect(0), "Unmap pixels");
        Require(device->CreateTexture(2,1,1,0,format,D3DPOOL_DEFAULT,texture.Put(),nullptr), "Create sampled texture");
        Require(device->UpdateTexture(source.Get(),texture.Get()), "Upload pixels");
    };
    upload(D3DFMT_A8R8G8B8,std::array<DWORD,2>{0x75a0a0a0,0x75a0a0a0},base);
    upload(D3DFMT_L8,std::array<BYTE,2>{64,255},mask);
    Require(device->SetTexture(0,base.Get()),"Bind base color");
    Require(device->SetTexture(material_occlusion::sampler,mask.Get()),"Bind ambient visibility");
    const float parameters[]{1,0,0,0,0.3f,0.3f,0.3f,0.0f};
    Require(device->SetPixelShaderConstantF(0,parameters,2), "Set separated ambient lighting");
    Require(device->SetFVF(D3DFVF_XYZRHW | D3DFVF_TEX2 | D3DFVF_TEXCOORDSIZE4(0) | D3DFVF_TEXCOORDSIZE3(1)),
            "Set fixture vertex layout");
    struct Vertex { float x,y,z,w,u,v,q,bias,r,g,b; };
    const Vertex quad[]{
        {-0.5f,-0.5f,0,1,0,0,0,0,0.25f,0.25f,0.25f},
        {width-0.5f,-0.5f,0,1,1,0,0,0,0.25f,0.25f,0.25f},
        {-0.5f,height-0.5f,0,1,0,1,0,0,0.25f,0.25f,0.25f},
        {width-0.5f,height-0.5f,0,1,1,1,0,0,0.25f,0.25f,0.25f}
    };
    const auto drawMaterial = [&](IDirect3DPixelShader9* shader, const void* data, UINT stride, bool useHook) {
        Require(device->SetPixelShader(shader), "Bind fixture shader");
        Require(device->BeginScene(), "Begin material fixture");
        const auto draw = useHook ? device->DrawPrimitive(D3DPT_TRIANGLESTRIP,0,2) :
                                    unlimited_material_occlusion::drawUp ? unlimited_material_occlusion::drawUp(
                                        device.Get(),D3DPT_TRIANGLESTRIP,2,data,stride) :
                                        device->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP,2,data,stride);
        Require(draw, "Draw material fixture");
        Require(device->EndScene(), "End material fixture");
        Require(device->GetRenderTargetData(target.Get(),staging.Get()), "Read rendered material");
        D3DLOCKED_RECT mapped{};
        Require(staging->LockRect(&mapped,nullptr,D3DLOCK_READONLY), "Map rendered material");
        std::array<DWORD, width*height> pixels{};
        for (UINT y = 0; y < height; ++y)
            std::memcpy(pixels.data() + width*y, static_cast<const BYTE*>(mapped.pBits) + y*mapped.Pitch,
                        width * sizeof(DWORD));
        Require(staging->UnlockRect(), "Unmap rendered material");
        return pixels;
    };
    const auto render = [&](IDirect3DPixelShader9* shader, bool useHook = false) {
        return drawMaterial(shader,quad,sizeof(Vertex),useHook);
    };
    const auto before = render(original.Get());
    const auto after = render(variant.Get());
    constexpr size_t left = (height/2)*width + width/4, right = (height/2)*width + width*3/4;
    auto light = [](DWORD pixel) { return int(pixel & 255); };
    std::printf("Material AO: recess %d -> %d, neutral %d -> %d, alpha %02lx -> %02lx\n",
                light(before[left]),light(after[left]),light(before[right]),light(after[right]),before[left]>>24,after[left]>>24);
    if (before[left] != before[right] || before[right] != after[right] ||
        std::abs(light(before[left])-88) > 1 || std::abs(light(after[left])-52) > 1 ||
        before[left] >> 24 != after[left] >> 24)
        throw std::runtime_error("Material AO altered direct light, neutral pixels or alpha");

    Com<IDirect3DCubeTexture9> cube, cubeUpload;
    Require(device->CreateCubeTexture(1,1,0,D3DFMT_A8R8G8B8,D3DPOOL_SYSTEMMEM,cubeUpload.Put(),nullptr),
            "Create car environment upload");
    for (unsigned face = 0; face < 6; ++face) {
        const auto index = static_cast<D3DCUBEMAP_FACES>(face);
        D3DLOCKED_RECT mapped{};
        Require(cubeUpload->LockRect(index,0,&mapped,nullptr,0), "Map environment face");
        *static_cast<DWORD*>(mapped.pBits) = 0xff404040;
        Require(cubeUpload->UnlockRect(index,0), "Unmap environment face");
    }
    Require(device->CreateCubeTexture(1,1,0,D3DFMT_A8R8G8B8,D3DPOOL_DEFAULT,cube.Put(),nullptr),
            "Create sampled car environment");
    Require(device->UpdateTexture(cubeUpload.Get(),cube.Get()), "Upload car environment");
    Require(device->SetTexture(1,cube.Get()), "Bind car environment");
    const DWORD carLayout = D3DFVF_XYZRHW | D3DFVF_DIFFUSE | D3DFVF_SPECULAR | D3DFVF_TEX2 | D3DFVF_TEXCOORDSIZE3(0);
    Require(device->SetFVF(carLayout), "Set car fixture vertex layout");
    struct CarVertex { float x,y,z,w; DWORD diffuse,specular; float cubeX,cubeY,cubeZ,u,v; };
    const CarVertex carQuad[]{
        {-0.5f,-0.5f,0,1,0xff404040,0xff000000,0,0,1,0,0},
        {width-0.5f,-0.5f,0,1,0xff404040,0xff000000,0,0,1,1,0},
        {-0.5f,height-0.5f,0,1,0xff404040,0xff000000,0,0,1,0,1},
        {width-0.5f,height-0.5f,0,1,0xff404040,0xff000000,0,0,1,1,1}
    };
    const auto carBefore = drawMaterial(carOriginal.Get(),carQuad,sizeof(CarVertex),false);
    const auto carAfter = drawMaterial(carVariant.Get(),carQuad,sizeof(CarVertex),false);
    std::printf("Vehicle environment: recessed %d -> %d, neutral %d -> %d\n",
                light(carBefore[left]), light(carAfter[left]), light(carBefore[right]), light(carAfter[right]));
    if (std::abs(light(carBefore[left])-104) > 1 || std::abs(light(carAfter[left])-56) > 1 ||
        carBefore[right] != carAfter[right] || carBefore[left] >> 24 != carAfter[left] >> 24)
        throw std::runtime_error("Vehicle AO should attenuate environment reflection without darkening direct color");
    if (testSolar) {
        const auto car = ReadShader(argv[7]);
        for (bool ambientMask : {false,true}) {
            std::vector<DWORD> program;
            Com<IDirect3DPixelShader9> covered;
            if (!material_occlusion::BuildVariant(car.data(),car.size(),program,nullptr,ambientMask,true))
                throw std::runtime_error("Could not isolate the car environment for shelter");
            Require(device->CreatePixelShader(program.data(),covered.Put()),"Create shelter reflection shader");
            const float outside[]{1,1,1,1}, inside[]{0.25f,0.25f,0.25f,0.25f};
            Require(device->SetPixelShaderConstantF(material_occlusion::environmentConstant,outside,1),"Set open-air reflection");
            if (drawMaterial(covered.Get(),carQuad,sizeof(CarVertex),false) != (ambientMask ? carAfter : carBefore))
                throw std::runtime_error("Shelter shader changed reflections outside");
            Require(device->SetPixelShaderConstantF(material_occlusion::environmentConstant,inside,1),"Set covered reflection");
            const auto shaded = drawMaterial(covered.Get(),carQuad,sizeof(CarVertex),false);
            if (std::abs(light(shaded[left]) - (ambientMask ? 44 : 56)) > 1 ||
                std::abs(light(shaded[right]) - 56) > 1 || shaded[left] >> 24 != carBefore[left] >> 24)
                throw std::runtime_error("Shelter pass must preserve direct illumination and alpha");
        }
        std::printf("Shelter reflection: open 104, covered 56, covered with material AO 44\n");
    }
    Require(device->SetTexture(1,nullptr), "Clear car environment");
    Require(device->SetFVF(D3DFVF_XYZRHW | D3DFVF_TEX2 | D3DFVF_TEXCOORDSIZE4(0) | D3DFVF_TEXCOORDSIZE3(1)),
            "Restore world fixture vertex layout");

    const auto fixture = (std::filesystem::absolute(argv[9]) / "NFSMW-Unlimited.ini").wstring();
    auto& pack = unlimited_textures::materialOcclusion;
    unlimited_textures::OpenPack(pack, fixture.c_str(), L"MaterialOcclusion.bin");
    if (!pack.count) throw std::runtime_error("Could not load the authored pack");
    trackedDevice = device.Get();
    displayDeviceThread = GetCurrentThreadId();
    static float testEnvironmentScale = 1.f;
    unlimited_material_occlusion::Install(device.Get(),testSolar ? +[] { return testEnvironmentScale; } : nullptr);
    const auto words = ReadShader(argv[1]);
    Require(device->CreatePixelShader(words.data(), original.Put()), "Create original shader through game hook");
    Com<IDirect3DVertexBuffer9> vertices;
    Require(device->CreateVertexBuffer(sizeof(quad),D3DUSAGE_WRITEONLY,0,D3DPOOL_DEFAULT,vertices.Put(),nullptr),
            "Create streamed world vertices");
    void* mapped{};
    Require(vertices->Lock(0,sizeof(quad),&mapped,0), "Map streamed vertices");
    std::memcpy(mapped,quad,sizeof(quad));
    Require(vertices->Unlock(), "Unmap streamed vertices");
    Require(device->SetStreamSource(0,vertices.Get(),0,sizeof(Vertex)), "Bind world vertex stream");
    if (render(original.Get(),true) != before) throw std::runtime_error("Material without a map changed");
    unlimited_textures::TagMaterial(base.Get(),0x4b729211);
    if (render(original.Get(),true) != before)
        throw std::runtime_error("A pending material mask modified the frame");
    DrainMasks(device.Get());
    const auto tagged = render(original.Get(),true);
    unsigned shaded{};
    for (size_t i = 0; i < tagged.size(); ++i) {
        if (tagged[i] >> 24 != before[i] >> 24 || light(tagged[i]) > light(before[i]))
            throw std::runtime_error("Authored mask altered alpha or added light");
        shaded += light(tagged[i]) < light(before[i]);
    }
    Com<IDirect3DBaseTexture9> restored;
    Require(device->GetTexture(material_occlusion::sampler,restored.Put()), "Check restoration of the original texture");
    if (!shaded || restored.Get() != mask.Get())
        throw std::runtime_error("Tagged material did not draw or left its AO texture bound");
    // D3DX effects may restore a recorded shader without calling SetPixelShader.
    Com<IDirect3DStateBlock9> recorded;
    Require(device->SetPixelShader(carOriginal.Get()), "Start the state recording with a different pixel shader");
    Require(device->BeginStateBlock(), "Record the original material shader");
    Require(device->SetPixelShader(original.Get()), "Record the real world shader");
    Require(device->EndStateBlock(recorded.Put()), "Finish recording the world shader");
    Require(device->SetPixelShader(carOriginal.Get()), "Change shader before effect restoration");
    Require(recorded.Get()->Apply(), "Restore the world shader through D3D9 state block");
    Com<IDirect3DPixelShader9> afterState;
    Require(device->GetPixelShader(afterState.Put()), "Inspect the recorded shader binding");
    if (afterState.Get()!=original.Get()) throw std::runtime_error("Fixture state block did not restore the world shader");
    Require(device->BeginScene(), "Begin restored material draw");
    auto* methods = *reinterpret_cast<void* volatile**>(device.Get());
    const auto submit=reinterpret_cast<unlimited_material_occlusion::DrawUp>(methods[83]);
    if (submit!=&unlimited_material_occlusion::DrawMaterialUp) throw std::runtime_error("Missing user-memory draw hook");
    Require(submit(device.Get(),D3DPT_TRIANGLESTRIP,2,quad,sizeof(Vertex)), "Draw the restored world material");
    Require(device->EndScene(), "End restored material draw");
    Require(device->GetRenderTargetData(target.Get(),staging.Get()), "Read restored material output");
    D3DLOCKED_RECT stateRead{};
    Require(staging->LockRect(&stateRead,nullptr,D3DLOCK_READONLY), "Map restored shader output");
    bool matches=true;
    for (unsigned y=0; y<height; ++y)
        matches = matches && std::memcmp(tagged.data()+width*y,
            static_cast<const BYTE*>(stateRead.pBits)+y*stateRead.Pitch,width*sizeof(DWORD))==0;
    Require(staging->UnlockRect(), "Unmap restored shader output");
    if (!matches) throw std::runtime_error("Effect state restoration skipped material AO");
    Require(device->SetStreamSource(0,vertices.Get(),0,sizeof(Vertex)), "Restore buffered world vertices");
    std::puts("Material AO reached the shader restored by a D3D9 state block and a user-memory draw");

    unlimited_textures::TagMaterial(base.Get(),0);
    if (render(original.Get(),true) != before)
        throw std::runtime_error("A reused texture kept the previous material mask");
    std::printf("Runtime material package: %u IDs, %u shaded vent pixels, texture state restored\n", pack.count, shaded);

    const auto validateApplication = [&](const auto& unshaded, const auto& shadedPixels) {
        unsigned affected{};
        for (size_t i = 0; i < shadedPixels.size(); ++i) {
            if (shadedPixels[i] >> 24 != unshaded[i] >> 24 || light(shadedPixels[i]) > light(unshaded[i]))
                throw std::runtime_error("Streamed AO changed alpha or added light");
            affected += light(shadedPixels[i]) < light(unshaded[i]);
        }
        return affected;
    };
    unlimited_textures::TagMaterial(base.Get(),0x84950648); // OBJ_GUARDRAILSA
    render(original.Get(),true);
    DrainMasks(device.Get());
    const auto trackPixels = validateApplication(before,render(original.Get(),true));
    if (!trackPixels) throw std::runtime_error("No authored guardrail mask reached the world draw");
    if (testRelief) {
        unlimited_textures::TagMaterial(base.Get(),0x032ea50d); // TRN_OLDCONCRETE_SIMPLE
        render(original.Get(),true);
        DrainMasks(device.Get());
        const auto concrete = validateApplication(before,render(original.Get(),true));
        if (!concrete || concrete >= before.size() * 3 / 4)
            throw std::runtime_error("The concrete repair must darken local relief");
        std::printf("Recovered old concrete: %u affected pixels\n", concrete);
    }

    const auto carWords = ReadShader(argv[7]);
    Require(device->CreatePixelShader(carWords.data(),carOriginal.Put()), "Create car shader through game hook");
    Com<IDirect3DVertexBuffer9> carVertices;
    Require(device->CreateVertexBuffer(sizeof(carQuad),D3DUSAGE_WRITEONLY,0,D3DPOOL_DEFAULT,carVertices.Put(),nullptr),
            "Create streamed car vertices");
    Require(carVertices->Lock(0,sizeof(carQuad),&mapped,0), "Map car vertex stream");
    std::memcpy(mapped,carQuad,sizeof(carQuad));
    Require(carVertices->Unlock(), "Unmap car vertex stream");
    Require(device->SetStreamSource(0,carVertices.Get(),0,sizeof(CarVertex)), "Bind car vertex stream");
    Require(device->SetFVF(carLayout), "Bind car vertex layout");
    Require(device->SetTexture(1,cube.Get()), "Bind runtime car environment");
    unlimited_textures::TagMaterial(base.Get(),0xe7b0e36c); // BMWM3GTRE46_MISC
    if (drawMaterial(carOriginal.Get(),carQuad,sizeof(CarVertex),true) != carBefore)
        throw std::runtime_error("A pending car mask modified the draw");
    DrainMasks(device.Get());
    const auto carPixels = validateApplication(carBefore,drawMaterial(carOriginal.Get(),carQuad,sizeof(CarVertex),true));
    if (!carPixels) throw std::runtime_error("No BMW body-detail mask reached the car draw");
    std::printf("Streamed guardrail shade at %u pixels and BMW body-detail shade at %u pixels\n", trackPixels, carPixels);
    if (testSolar) {
        unlimited_textures::TagMaterial(base.Get(),0);
        const float sentinel[]{0.77f,0.66f,0.55f,0.44f};
        Require(device->SetPixelShaderConstantF(material_occlusion::environmentConstant,sentinel,1),
                "Set unrelated engine constant");
        testEnvironmentScale = 0.25f;
        const auto underRoof = drawMaterial(carOriginal.Get(),carQuad,sizeof(CarVertex),true);
        testEnvironmentScale = 1.f;
        float restoredConstant[4]{};
        Require(device->GetPixelShaderConstantF(material_occlusion::environmentConstant,restoredConstant,1),
                "Read restored environment constant");
        if (std::abs(light(underRoof[left])-56) > 1 ||
            !std::equal(std::begin(sentinel),std::end(sentinel),restoredConstant) ||
            drawMaterial(carOriginal.Get(),carQuad,sizeof(CarVertex),true) != carBefore)
            throw std::runtime_error("Shelter reflection hook changed unrelated rendering state");
    }
    if (testRelief) {
        unlimited_textures::TagMaterial(base.Get(),0x6451fb8c); // COPSPORT_TIRE hub
        drawMaterial(carOriginal.Get(),carQuad,sizeof(CarVertex),true);
        DrainMasks(device.Get());
        const auto hub = validateApplication(carBefore,drawMaterial(carOriginal.Get(),carQuad,sizeof(CarVertex),true));
        if (!hub || hub >= carBefore.size() / 3)
            throw std::runtime_error("The recovered wheel must keep the relief limited to the hub");
        unlimited_textures::TagMaterial(base.Get(),0x08976dae); // Printed police lettering
        if (drawMaterial(carOriginal.Get(),carQuad,sizeof(CarVertex),true) != carBefore)
            throw std::runtime_error("Printed police lettering received artificial relief");
        std::printf("Recovered wheel hub: %u affected pixels, printed police decal unchanged\n", hub);
    }

    if (testCracks) {
        const auto reflect = ReadShader(argv[4]);
        Com<IDirect3DPixelShader9> road;
        Require(device->CreatePixelShader(reflect.data(), road.Put()), "Create road shader through game hook");
        const DWORD roadLayout = D3DFVF_XYZRHW | D3DFVF_DIFFUSE | D3DFVF_TEX3 |
            D3DFVF_TEXCOORDSIZE4(0) | D3DFVF_TEXCOORDSIZE3(1) | D3DFVF_TEXCOORDSIZE3(2);
        const struct RoadVertex {
            float x,y,z,w;
            DWORD diffuse;
            float u,v,q,bias, r,g,b, specR,specG,specB;
        } roadQuad[]{
            {-0.5f,-0.5f,0,1,0xffffffff,0,0,0,0,0.25f,0.25f,0.25f,0,0,0},
            {width-0.5f,-0.5f,0,1,0xffffffff,1,0,0,0,0.25f,0.25f,0.25f,0,0,0},
            {-0.5f,height-0.5f,0,1,0xffffffff,0,0.25f,0,0,0.25f,0.25f,0.25f,0,0,0},
            {width-0.5f,height-0.5f,0,1,0xffffffff,1,0.25f,0,0,0.25f,0.25f,0.25f,0,0,0},
        };
        Com<IDirect3DVertexBuffer9> roadVertices;
        Require(device->CreateVertexBuffer(sizeof(roadQuad),D3DUSAGE_WRITEONLY,0,D3DPOOL_DEFAULT,roadVertices.Put(),nullptr),
                "Create streamed road vertices");
        Require(roadVertices->Lock(0,sizeof(roadQuad),&mapped,0), "Map road vertices");
        std::memcpy(mapped,roadQuad,sizeof(roadQuad));
        Require(roadVertices->Unlock(), "Unmap road vertices");
        Require(device->SetStreamSource(0,roadVertices.Get(),0,sizeof(RoadVertex)), "Bind road vertex stream");
        Require(device->SetFVF(roadLayout), "Bind road fixture vertex layout");
        Require(device->SetTexture(1,base.Get()), "Bind neutral road specular texture");
        unlimited_textures::TagMaterial(base.Get(),0);
        const auto unshadedRoad = drawMaterial(road.Get(),roadQuad,sizeof(RoadVertex),true);
        unlimited_textures::TagMaterial(base.Get(),0x4921de2e); // TRNS_ALL_LA_PAVEMENTA_YL_01
        if (drawMaterial(road.Get(),roadQuad,sizeof(RoadVertex),true) != unshadedRoad)
            throw std::runtime_error("A pending crack mask modified the road draw");
        DrainMasks(device.Get());
        const auto shadedRoad = drawMaterial(road.Get(),roadQuad,sizeof(RoadVertex),true);
        const auto crackPixels = validateApplication(unshadedRoad,shadedRoad);
        unsigned maximumDrop{};
        for (size_t i = 0; i < shadedRoad.size(); ++i)
            maximumDrop = std::max(maximumDrop, static_cast<unsigned>(light(unshadedRoad[i])-light(shadedRoad[i])));
        std::printf("Streamed road cracks: %u affected pixels, strongest ambient reduction %u/255\n",
                    crackPixels, maximumDrop);
        const bool expectedRelief = testRepaved ? maximumDrop > 0 && maximumDrop <= 26 : maximumDrop >= 16;
        if (crackPixels < 12 || crackPixels > shadedRoad.size()/4 || !expectedRelief)
            throw std::runtime_error("The streamed road crack mask has incorrect strength or footprint");
    }

    if (testPairs) {
        for (int i = 11; i <= 12; ++i) {
            const auto program = ReadShader(argv[i]);
            Com<IDirect3DPixelShader9> high;
            Require(device->CreatePixelShader(program.data(), high.Put()), "Create high road shader through hook");
            const auto variant = unlimited_material_occlusion::variants.find(high.Get());
            if (variant == unlimited_material_occlusion::variants.end() || !variant->second.usesNormal)
                throw std::runtime_error("High road shader did not use the normal-map binding");
            DWORD fingerprint = 2166136261u;
            for (DWORD word : program) fingerprint = (fingerprint ^ word) * 16777619u;
            const auto& recipes = unlimited_shadow_filter::comparisonShaders;
            const auto shadow = std::find_if(std::begin(recipes), std::end(recipes),
                [&](const auto& item) { return item.fingerprint == fingerprint && item.words == program.size(); });
            std::vector<DWORD> shadowProgram, composed;
            if (shadow == std::end(recipes) ||
                !unlimited_shadow_filter::BuildComparisonShader(program.data(), *shadow, shadowProgram) ||
                !material_occlusion::BuildVariant(shadowProgram.data(), shadowProgram.size(), composed))
                throw std::runtime_error("High road AO did not compose with fractional shadows");
            Require(device->CreatePixelShader(composed.data(), high.Put()), "Create high road shadow/AO shader");
        }
        const auto* begin = unlimited_textures::materialPairs.data();
        const auto* end = begin + unlimited_textures::materialPairCount;
        const auto* first = std::adjacent_find(begin, end, [](const auto& a, const auto& b) {
            return a.diffuse == b.diffuse && a.mask != b.mask;
        });
        if (first == end) throw std::runtime_error("Fixture requires one diffuse with multiple paired masks");
        Require(device->SetTexture(1,base.Get()), "Bind paired normal texture");
        IDirect3DTexture9* prior = nullptr;
        for (const auto* pair : {first, first + 1}) {
            unlimited_textures::TagMaterial(base.Get(),pair->normal);
            const auto selected = unlimited_material_occlusion::ResolveMaterialHash(device.Get(),pair->diffuse,true);
            if (selected != pair->mask) throw std::runtime_error("Wrong mask selected for the bound normal");
            unlimited_material_occlusion::MaterialMask(selected);
            DrainMasks(device.Get());
            auto* texture = unlimited_material_occlusion::MaterialMask(selected);
            if (!texture || texture == prior)
                throw std::runtime_error("Paired masks must upload as separate textures");
            prior = texture;
        }
        unlimited_textures::TagMaterial(base.Get(),0);
        if (unlimited_material_occlusion::ResolveMaterialHash(device.Get(),first->diffuse,true) != first->diffuse)
            throw std::runtime_error("An untagged normal did not fall back to the diffuse ID");
        std::printf("High road shaders and %u paired normal bindings verified on device\n",
                    unlimited_textures::materialPairCount);
    }

    if (testStreaming) {
        using namespace unlimited_textures;
        const auto* roadMask = Find(pack.entries.data(),pack.count,0x4921de2e);
        if (!roadMask || roadMask->height <= 512) throw std::runtime_error("Missing full-size road mask fixture");
        D3DSURFACE_DESC maskRequest{};
        maskRequest.Width = roadMask->width;
        maskRequest.Height = roadMask->height;
        maskRequest.Pool = D3DPOOL_SYSTEMMEM;
        Com<IDirect3DTexture9> lightMask;
        *lightMask.Put() = CreateOverride(device.Get(),maskRequest,roadMask,512,&pack);
        D3DSURFACE_DESC maskDimensions{};
        if (!lightMask.Get() || FAILED(lightMask.Get()->GetLevelDesc(0,&maskDimensions)) ||
            std::max(maskDimensions.Width,maskDimensions.Height) != 512 ||
            maskDimensions.Width * roadMask->height != maskDimensions.Height * roadMask->width)
            throw std::runtime_error("Lightweight mask did not select an aligned 512-pixel mip");
        std::printf("Material mask: %ux%u -> %ux%u, aspect ratio preserved\n",
                    unsigned(roadMask->width),unsigned(roadMask->height),
                    unsigned(maskDimensions.Width),unsigned(maskDimensions.Height));
        const auto archive = (std::filesystem::absolute(argv[13]) / "NFSMW-Unlimited.ini").wstring();
        OpenPack(remaster, archive.c_str(), L"UnlimitedTextures.bin");
        const auto* chosen = Find(remaster.entries.data(), remaster.count, 0x4921de2e);
        if (!chosen || chosen->height != 8192) throw std::runtime_error("Missing real 8K road fixture");
        D3DSURFACE_DESC request{};
        request.Width = 128;
        request.Height = 1024;
        request.Pool = D3DPOOL_SYSTEMMEM;
        IUnknown* demand = new Demand(chosen,request,8192,&remaster);
        Require(base.Get()->SetPrivateData(demandKey,demand,sizeof(demand),D3DSPD_IUNKNOWN), "Tag the original road texture");
        demand->Release();
        demandActive = true;
        if (FindDemandImage(base.Get()) || ServiceDemand(device.Get(),false) || !readingDemand)
            throw std::runtime_error("The game started an upload before the archive read");
        const auto start = GetTickCount64();
        while (demandRead.Poll() == unlimited_streaming::ReadResult::Pending && GetTickCount64()-start < 5000)
            Sleep(1);
        if (ServiceDemand(device.Get(),false) || FindDemandImage(base.Get()))
            throw std::runtime_error("The read-ahead request ignored the upload budget");
        if (!ServiceDemand(device.Get(),true)) throw std::runtime_error("Ready 8K payload did not upload");
        Com<IDirect3DTexture9> streamed, direct;
        *streamed.Put() = FindDemandImage(base.Get());
        *direct.Put() = CreateOverride(device.Get(),request,chosen,8192,&remaster);
        if (!streamed.Get() || !direct.Get() || streamed.Get()->GetLevelCount() != direct.Get()->GetLevelCount())
            throw std::runtime_error("Streamed replacement has the wrong mip count");
        for (unsigned level = 0; level < direct.Get()->GetLevelCount(); ++level) {
            D3DSURFACE_DESC desc{};
            Require(direct.Get()->GetLevelDesc(level,&desc),"Describe original mip");
            const auto layout = Layout(desc.Format,desc.Width,desc.Height);
            D3DLOCKED_RECT actual{}, expected{};
            Require(streamed.Get()->LockRect(level,&actual,nullptr,D3DLOCK_READONLY),"Map streamed mip");
            Require(direct.Get()->LockRect(level,&expected,nullptr,D3DLOCK_READONLY),"Map direct mip");
            bool identical = true;
            for (unsigned row = 0; row < layout.rows && identical; ++row)
                identical = std::memcmp(static_cast<const BYTE*>(actual.pBits)+row*actual.Pitch,
                                        static_cast<const BYTE*>(expected.pBits)+row*expected.Pitch,layout.pitch) == 0;
            Require(streamed.Get()->UnlockRect(level),"Unmap streamed mip");
            Require(direct.Get()->UnlockRect(level),"Unmap direct mip");
            if (!identical) throw std::runtime_error("Prefetched texture differs from archive pixels");
        }
        std::printf("8K texture: %lu bytes and %u mip levels matched, deferred upload respected\n",
                    static_cast<unsigned long>(chosen->bytes),static_cast<unsigned>(streamed.Get()->GetLevelCount()));
        ClearDemand();
        CloseHandle(remaster.file);
    }
    unlimited_material_occlusion::ResetDevice();
    CloseHandle(pack.file);
    DestroyWindow(window);
    return 0;
} catch (const std::exception& error) {
    std::fprintf(stderr,"%s\n",error.what());
    return 1;
}
