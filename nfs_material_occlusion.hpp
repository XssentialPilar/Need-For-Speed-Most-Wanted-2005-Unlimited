#pragma once
#include "renderer-lab/world_batch_d3d9.hpp"

namespace unlimited_material_occlusion {

using movie_pass::Com;
using CreateShader = HRESULT (WINAPI*)(IDirect3DDevice9*, const DWORD*, IDirect3DPixelShader9**);
using BindShader = HRESULT (WINAPI*)(IDirect3DDevice9*, IDirect3DPixelShader9*);
using DrawIndexed = HRESULT (WINAPI*)(IDirect3DDevice9*, D3DPRIMITIVETYPE, INT, UINT, UINT, UINT, UINT);
using Draw = HRESULT (WINAPI*)(IDirect3DDevice9*, D3DPRIMITIVETYPE, UINT, UINT);
CreateShader createShader{};
BindShader bindShader{};
using Receiver = bool (*)(IDirect3DDevice9*, IDirect3DTexture9*&, float*, float*, float*,
                          const solar_occlusion::Group*, bool&,unsigned,bool&);
Receiver receiverCoordinates{};
void (*restoreDepthBindings)(IDirect3DDevice9*){};
bool buildingReceiverMap{};
thread_local const solar_occlusion::Group* worldGroup{};
using DrawUp = HRESULT (WINAPI*)(IDirect3DDevice9*, D3DPRIMITIVETYPE, UINT, const void*, UINT);
using DrawIndexedUp = HRESULT (WINAPI*)(IDirect3DDevice9*, D3DPRIMITIVETYPE, UINT, UINT, UINT,
                                       const void*, D3DFORMAT, const void*, UINT);
DrawUp drawUp{};
DrawIndexedUp drawIndexedUp{};
DrawIndexed drawIndexed{};
Draw draw{};
using BeginState = HRESULT (WINAPI*)(IDirect3DDevice9*);
using EndState = HRESULT (WINAPI*)(IDirect3DDevice9*, IDirect3DStateBlock9**);
BeginState beginState{};
EndState endRecording{};
bool recording{};
bool enabled{};
bool RefreshBindings(IDirect3DDevice9* device);
float (*environmentScale)() = nullptr;

struct Variant {
    Com<IDirect3DPixelShader9> original, shaded, localLights;
    Com<IDirect3DPixelShader9> covered, coveredWithMask, sun, sunWithMask;
    bool usesNormal{};
};
auto& variants = *new std::map<IDirect3DPixelShader9*, Variant>;
struct ReceiverVertex {
    Com<IDirect3DVertexShader9> original, linked;
    unsigned screenOffset{};
};
auto& receiverVertices = *new std::map<IDirect3DVertexShader9*, ReceiverVertex>;
struct ShaderLookup {
    IDirect3DPixelShader9* shader{};
    const Variant* variant{};
};
std::array<ShaderLookup,128> shaderLookups{};

struct Mask {
    Com<IDirect3DTexture9> texture;
    ULONGLONG retry{}, lastUse{};
    bool queued{};
};
auto& masks = *new std::array<Mask, std::tuple_size_v<decltype(unlimited_textures::materialOcclusion.entries)>>;
std::array<unsigned, 64> pendingMasks{};
unsigned pendingStart{}, pendingCount{};
ULONGLONG lastTrim{};
// Only the queue head may own an outstanding read. Keep the kernel request
// alive through a skipped upload frame and cancel it before closing the file.
auto& maskRead = *new unlimited_streaming::ArchiveRead;
bool readingMask{};
std::array<const unlimited_textures::Entry*, 1024> maskLookup{};

void ResetMasks() {
    maskRead.Cancel();
    readingMask = false;
    auto& file = unlimited_textures::materialOcclusion.readAhead;
    if (file != INVALID_HANDLE_VALUE) {
        CloseHandle(file);
        file = INVALID_HANDLE_VALUE;
    }
    maskLookup.fill(nullptr);
    for (auto& mask : masks) {
        mask.texture.Reset();
        mask.retry = 0;
        mask.lastUse = 0;
        mask.queued = false;
    }
    pendingStart = pendingCount = 0;
    lastTrim = 0;
}

void ResetDevice() {
    ResetMasks();
    shaderLookups = {};
    receiverVertices.clear();
    variants.clear();
}

std::uint32_t MaterialId(IDirect3DBaseTexture9* texture) {
    std::uint32_t hash{};
    DWORD size = sizeof(hash);
    if (!texture || FAILED(texture->GetPrivateData(unlimited_textures::materialOcclusionKey, &hash, &size)) ||
        size != sizeof(hash)) return 0;
    return hash;
}

std::uint32_t ResolveMaterialHash(IDirect3DDevice9* device, std::uint32_t diffuse, bool usesNormal) {
    if (!usesNormal || !unlimited_textures::MaterialPairBegin(diffuse)) return diffuse;
    Com<IDirect3DBaseTexture9> normal;
    if (SUCCEEDED(device->GetTexture(1, normal.Put()))) {
        const auto matched = unlimited_textures::MaterialPairMask(diffuse, MaterialId(normal.Get()));
        if (matched) return matched;
    }
    return diffuse;
}

IDirect3DTexture9* MaterialMask(std::uint32_t hash) {
    auto& pack = unlimited_textures::materialOcclusion;
    // Draw batches repeatedly use the same small subset of an immutable pack.
    auto& entry = maskLookup[(hash * 2654435761u) >> 22];
    if (!entry || entry->hash != hash)
        entry = unlimited_textures::Find(pack.entries.data(), pack.count, hash);
    if (!entry) return nullptr;
    const auto index = static_cast<unsigned>(entry - pack.entries.data());
    auto& mask = masks[index];
    const auto now = GetTickCount64();
    mask.lastUse = now;
    if (!mask.texture.Get() && !mask.queued && now >= mask.retry && pendingCount < pendingMasks.size()) {
        pendingMasks[(pendingStart + pendingCount) % pendingMasks.size()] = index;
        ++pendingCount;
        mask.queued = true;
    }
    return mask.texture.Get();
}

bool BeginMaskRead(unsigned index, unsigned edgeLimit) {
    auto& pack = unlimited_textures::materialOcclusion;
    const auto& entry = pack.entries[index];
    unsigned width = entry.width, height = entry.height, offset = entry.offset, bytes = entry.bytes;
    for (unsigned levels = entry.levels; levels > 1 && std::max(width, height) > edgeLimit; --levels) {
        const auto skipped = unlimited_textures::Layout(static_cast<D3DFORMAT>(entry.format), width, height).Bytes();
        offset += skipped;
        bytes -= skipped;
        width = std::max(1u, width / 2);
        height = std::max(1u, height / 2);
    }
    // Small mip chains already use a single batched read. Bound additional
    // working memory on x86, including when a custom pack is supplied.
    if (bytes <= 128 * 1024 || bytes > 6 * 1024 * 1024) return false;
    if (pack.readAhead == INVALID_HANDLE_VALUE)
        pack.readAhead = ReOpenFile(pack.file, GENERIC_READ, FILE_SHARE_READ,
                                    FILE_FLAG_OVERLAPPED | FILE_FLAG_RANDOM_ACCESS);
    return maskRead.Start(pack.readAhead, offset, bytes);
}

void LoadMask(IDirect3DDevice9* device, unsigned index, unsigned edgeLimit,
              const unlimited_streaming::ArchiveRead* staged = nullptr) {
    auto& pack = unlimited_textures::materialOcclusion;
    const auto* entry = &pack.entries[index];
    auto& mask = masks[index];
    D3DSURFACE_DESC request{};
    request.Width = entry->width;
    request.Height = entry->height;
    request.Pool = D3DPOOL_MANAGED;
    *mask.texture.Put() = unlimited_textures::CreateOverride(device, request, entry, edgeLimit, &pack, nullptr, staged);
    if (mask.texture.Get()) return;

    // Ex devices use a system-memory upload and a default-pool sampled texture.
    Com<IDirect3DTexture9> upload, gpu;
    request.Pool = D3DPOOL_SYSTEMMEM;
    *upload.Put() = unlimited_textures::CreateOverride(device, request, entry, edgeLimit, &pack, nullptr, staged);
    D3DSURFACE_DESC actual{};
    if (!upload.Get() || FAILED(upload->GetLevelDesc(0, &actual))) return;
    unsigned bytes = 0;
    for (unsigned level = 0, width = actual.Width, height = actual.Height; level < upload.Get()->GetLevelCount(); ++level) {
        bytes += unlimited_textures::Layout(actual.Format, width, height).Bytes();
        width = std::max(1u, width / 2);
        height = std::max(1u, height / 2);
    }
    auto* charge = unlimited_textures::Reserve(bytes);
    if (!charge) return;
    if (SUCCEEDED(device->CreateTexture(actual.Width, actual.Height, upload->GetLevelCount(), 0, actual.Format,
                                       D3DPOOL_DEFAULT, gpu.Put(), nullptr)) &&
        SUCCEEDED(gpu->SetPrivateData(unlimited_textures::allocationKey, charge, sizeof(IUnknown*), D3DSPD_IUNKNOWN)) &&
        SUCCEEDED(device->UpdateTexture(upload.Get(), gpu.Get())))
        mask.texture.Swap(gpu);
    charge->Release();
}

void Service(IDirect3DDevice9* device, unsigned maxUploads = 2, unsigned edgeLimit = 2048) {
    const auto count = unlimited_textures::materialOcclusion.count;
    if (device != trackedDevice || GetCurrentThreadId() != displayDeviceThread) return;
    RefreshBindings(device);
    if (!count) return;
    const auto now = GetTickCount64();
    if (now - lastTrim >= 1000) {
        for (unsigned i = 0; i < count; ++i)
            if (masks[i].texture.Get() && now - masks[i].lastUse >= 12000)
                masks[i].texture.Reset();
        lastTrim = now;
    }
    // Begin the next read even if another texture used this frame's upload
    // slot. Never wait for pending I/O on the presentation thread.
    for (unsigned uploads = 0; pendingCount;) {
        const unsigned index = pendingMasks[pendingStart];
        auto& mask = masks[index];
        const bool wanted = now - mask.lastUse < 1000;
        if (wanted && !readingMask) readingMask = BeginMaskRead(index, edgeLimit);
        if (uploads >= maxUploads) break;
        const auto status = readingMask ? maskRead.Poll() : unlimited_streaming::ReadResult::Failed;
        if (status == unlimited_streaming::ReadResult::Pending) break;
        pendingStart = (pendingStart + 1) % pendingMasks.size();
        --pendingCount;
        mask.queued = false;
        if (wanted) {
            // Filesystems without overlapped I/O retain the synchronous path.
            LoadMask(device, index, edgeLimit, status == unlimited_streaming::ReadResult::Complete ? &maskRead : nullptr);
            mask.retry = mask.texture.Get() ? 0 : now + 5000;
            ++uploads;
        }
        if (readingMask) {
            maskRead.Cancel();
            readingMask = false;
        }
    }
}

template<class Shader>
bool ReadShaderProgram(Shader* shader, std::vector<DWORD>& program) {
    // D3D9 requires the caller to query the size before supplying a buffer.
    // Drivers can copy the entire shader even when the input size is smaller.
    constexpr UINT maxShaderBytes = 65536;
    UINT required{};
    if (!shader || FAILED(shader->GetFunction(nullptr, &required)) ||
        required < 2*sizeof(DWORD) || required > maxShaderBytes || required % sizeof(DWORD)) return false;

    program.resize(required / sizeof(DWORD));
    UINT written = required;
    return SUCCEEDED(shader->GetFunction(program.data(), &written)) && written == required &&
           program.back() == D3DSIO_END;
}

const Variant* CacheVariant(IDirect3DDevice9* device, IDirect3DPixelShader9* shader) {
    if (!shader) return nullptr;
    if (const auto found=variants.find(shader); found!=variants.end()) return &found->second;
    try {
        std::vector<DWORD> original, rewritten;
        if (!ReadShaderProgram(shader, original) || original.front() != 0xffff0300) return nullptr;
        Variant item{};
        const auto create = [&](Com<IDirect3DPixelShader9>& target, bool mask, bool cover, bool sun) {
            bool usesNormal{};
            if (material_occlusion::BuildVariant(original.data(), original.size(), rewritten, &usesNormal,
                                                 mask, cover, sun) &&
                SUCCEEDED(createShader(device, rewritten.data(), target.Put())) && mask)
                item.usesNormal = usesNormal;
        };
        if (unlimited_textures::materialOcclusion.count) create(item.shaded,true,false,false);
        if (environmentScale || receiverCoordinates) {
            create(item.covered,false,true,false);
            if (item.covered.Get() && item.shaded.Get()) create(item.coveredWithMask,true,true,false);
        }
        if (receiverCoordinates) {
            create(item.sun,false,false,true);
            if (item.sun.Get() && item.shaded.Get()) create(item.sunWithMask,true,false,true);
        }
        if (!item.shaded.Get() && !item.covered.Get() && !item.sun.Get()) {
            if (!material_occlusion::BranchLocalLights(original.data(),original.size(),rewritten) ||
                FAILED(createShader(device,rewritten.data(),item.localLights.Put()))) return nullptr;
        }
        auto& entry=variants.try_emplace(shader).first->second;
        Com<IDirect3DPixelShader9> originalRef(shader);
        entry.original.Swap(originalRef);
        entry.localLights.Swap(item.localLights);
        entry.shaded.Swap(item.shaded);
        entry.covered.Swap(item.covered);
        entry.coveredWithMask.Swap(item.coveredWithMask);
        entry.sun.Swap(item.sun);
        entry.sunWithMask.Swap(item.sunWithMask);
        entry.usesNormal=item.usesNormal;
        return &entry;
    } catch (const std::bad_alloc&) {
        return nullptr;
    }
}

ShaderLookup& LookupSlot(IDirect3DPixelShader9* shader) {
    return shaderLookups[(reinterpret_cast<std::uintptr_t>(shader)>>4) % shaderLookups.size()];
}

HRESULT WINAPI CreateVariant(IDirect3DDevice9* device, const DWORD* program, IDirect3DPixelShader9** result) {
    const auto status = createShader(device, program, result);
    if (SUCCEEDED(status) && device == trackedDevice && GetCurrentThreadId() == displayDeviceThread &&
        result && *result && program) {
        auto& found=LookupSlot(*result);
        found={*result, program[0] == 0xffff0300 ? CacheVariant(device,*result) : nullptr};
    }
    return status;
}

IDirect3DVertexShader9* LinkReceiver(IDirect3DDevice9* device, IDirect3DVertexShader9* shader,unsigned* offset=nullptr) {
    if (!shader) return nullptr;
    if (const auto found=receiverVertices.find(shader); found!=receiverVertices.end()) {
        if (offset) *offset=found->second.screenOffset;
        return found->second.linked.Get();
    }
    try {
        ReceiverVertex item;
        std::vector<DWORD> code, rewritten;
        if (ReadShaderProgram(shader, code) &&
            solar_occlusion::BuildReceiverVertex(code.data(),code.size(),rewritten,&item.screenOffset))
            device->CreateVertexShader(rewritten.data(),item.linked.Put());
        auto& entry=receiverVertices.try_emplace(shader).first->second;
        Com<IDirect3DVertexShader9> originalRef(shader);
        entry.original.Swap(originalRef);
        entry.linked.Swap(item.linked);
        entry.screenOffset=item.screenOffset;
        if(offset) *offset=entry.screenOffset;
        return entry.linked.Get();
    } catch (const std::bad_alloc&) {
        return nullptr;
    }
}

class DrawBinding {
public:
    explicit DrawBinding(IDirect3DDevice9* host) : device(host) {
        if (device != trackedDevice || buildingReceiverMap || GetCurrentThreadId() != displayDeviceThread ||
            FAILED(device->GetPixelShader(previousShader.Put())) || !previousShader.Get()) return;
        auto* original=previousShader.Get();
        auto& found=LookupSlot(original);
        if (found.shader!=original) found={original,CacheVariant(device,original)};
        const auto* activeVariant=found.variant;
        if (!activeVariant) return;
        if (activeVariant->localLights.Get()) {
            shaderBound=SUCCEEDED(bindShader(device,activeVariant->localLights.Get()));
            static bool reported=false;
            if (shaderBound && !reported) {
                reported=true;
                if (LogFile log; log.file) std::fputs("World lighting: GPU auxiliary light branches active\n",log.file);
            }
            return;
        }
        const bool vehicle = activeVariant->covered.Get() != nullptr;
        const bool hasSun=activeVariant->sun.Get()!=nullptr;
        const bool appliedSun=(hasSun || worldGroup) && receiverCoordinates && BindReceiver(vehicle,hasSun);
        if(culled) return;
        // Reject invisible draws and fully faded AO before touching the streaming queue.
        Com<IDirect3DBaseTexture9> base;
        std::uint32_t diffuse{};
        if (!(appliedSun && distant) && activeVariant->shaded.Get() && SUCCEEDED(device->GetTexture(0, base.Put())))
            diffuse = MaterialId(base.Get());
        auto* mask = diffuse ? MaterialMask(ResolveMaterialHash(device, diffuse, activeVariant->usesNormal)) : nullptr;
        auto* shader = mask ? activeVariant->shaded.Get() : nullptr;
        if (appliedSun) {
            if (!activeVariant->sunWithMask.Get()) mask=nullptr;
            shader = mask ? activeVariant->sunWithMask.Get() : activeVariant->sun.Get();
        } else if (vehicle && environmentScale) {
            auto* covered = mask ? activeVariant->coveredWithMask.Get() : activeVariant->covered.Get();
            const float scale = covered ? environmentScale() : 1.f;
            const float light[]{scale,1.f,1.f,0.f};
            if (scale < 0.999f && BindLight(light)) shader = covered;
        }
        if (!shader) return;
        if (mask && !BindMask(mask)) {
            if (!appliedSun || !activeVariant->sun.Get()) return;
            shader=activeVariant->sun.Get();
            mask=nullptr;
        }
        shaderBound = SUCCEEDED(bindShader(device, shader));
        if (shaderBound && appliedSun && lampsBound) {
            static bool reportedLamps=false;
            if (!reportedLamps) {
                reportedLamps=true;
                if (LogFile log; log.file) std::fputs("Vehicle lighting: local diffuse and tube reflections bound to paint\n",log.file);
            }
        }
        if (shaderBound && appliedSun) {
            static bool worldReported=false, vehicleReported=false;
            auto& reported = vehicle ? vehicleReported : worldReported;
            if (!reported) {
                reported=true;
                if (LogFile log; log.file) std::fputs(vehicle
                    ? "Solar geometry: projected on vehicle paint, diffuse and reflections\n"
                    : "Solar geometry: projected on world and road receivers\n",log.file);
            }
        }
        if (shaderBound && mask) {
            static bool worldReported = false, vehicleReported = false;
            auto& reported = vehicle ? vehicleReported : worldReported;
            if (!reported) {
                reported = true;
                if (LogFile log; log.file) std::fputs(vehicle
                    ? "Material AO: mask applied to vehicle reflections\n"
                    : "Material AO: mask applied to indirect lighting\n",log.file);
            }
        }
    }

    ~DrawBinding() {
        if (shaderBound) bindShader(device, previousShader.Get());
        if (receiverBound) device->SetVertexShader(previousVertex.Get());
        if (receiverVsSet) device->SetVertexShaderConstantF(solar_occlusion::receiverConstants,previousReceiver,3);
        if (receiverPsSet) device->SetPixelShaderConstantF(material_occlusion::sunConstant,previousSun,1);
        if (sunTextureBound) {
            device->SetTexture(material_occlusion::sunSampler,previousSunTexture.Get());
            for (unsigned i=0; i<std::size(sunStates); ++i)
                if (sunStatesChanged & (1u<<i))
                    device->SetSamplerState(material_occlusion::sunSampler,sunStates[i],previousSunSampler[i]);
        }
        if (lampsBound) device->SetPixelShaderConstantF(material_occlusion::lampStart,previousLamps,material_occlusion::lampRegisters);
        if (lightBound) device->SetPixelShaderConstantF(material_occlusion::environmentConstant, previousLight, 1);
        if (!textureBound) return;
        device->SetTexture(material_occlusion::sampler, previousTexture.Get());
        for (unsigned i = 0; i < std::size(states); ++i)
            if (changedStates & (1u << i))
                device->SetSamplerState(material_occlusion::sampler, states[i], previous[i]);
    }

    bool Culled() const { return culled; }

private:
    bool BindLight(const float* light) {
        const auto reg = material_occlusion::environmentConstant;
        if (!lightBound && FAILED(device->GetPixelShaderConstantF(reg,previousLight,1))) return false;
        if (FAILED(device->SetPixelShaderConstantF(reg,light,1))) return false;
        lightBound = true;
        return true;
    }

    bool BindReceiver(bool vehicle,bool bindSun) {
        if (FAILED(device->GetVertexShader(previousVertex.Put()))) return false;
        unsigned screenOffset{};
        auto* linked=LinkReceiver(device,previousVertex.Get(),&screenOffset);
        if (!linked) return false;
        IDirect3DTexture9* map{};
        float coordinates[12]{};
        float tuning[4]{};
        float light[4+4*material_occlusion::lampRegisters]{};
        buildingReceiverMap=true;
        const bool ready=receiverCoordinates(device,map,coordinates,tuning,vehicle ? light : nullptr,vehicle ? nullptr : worldGroup,culled,screenOffset,distant);
        buildingReceiverMap=false;
        if (!ready || !bindSun ||
            FAILED(device->GetTexture(material_occlusion::sunSampler,previousSunTexture.Put())) ||
            FAILED(device->GetVertexShaderConstantF(solar_occlusion::receiverConstants,previousReceiver,3)) ||
            FAILED(device->GetPixelShaderConstantF(material_occlusion::sunConstant,previousSun,1))) return false;
        for (unsigned i=0; i<std::size(sunStates); ++i)
            if (FAILED(device->GetSamplerState(material_occlusion::sunSampler,sunStates[i],&previousSunSampler[i]))) return false;
        if (FAILED(device->SetTexture(material_occlusion::sunSampler,map))) return false;
        sunTextureBound=true;
        constexpr DWORD values[]{D3DTADDRESS_CLAMP,D3DTADDRESS_CLAMP,D3DTEXF_POINT,D3DTEXF_POINT,0};
        for (unsigned i=0; i<std::size(sunStates); ++i) {
            if (values[i]==previousSunSampler[i]) continue;
            if (FAILED(device->SetSamplerState(material_occlusion::sunSampler,sunStates[i],values[i]))) return false;
            sunStatesChanged|=1u<<i;
        }
        receiverPsSet=SUCCEEDED(device->SetPixelShaderConstantF(material_occlusion::sunConstant,tuning,1));
        receiverVsSet=receiverPsSet &&
            SUCCEEDED(device->SetVertexShaderConstantF(solar_occlusion::receiverConstants,coordinates,3));
        receiverBound=receiverVsSet && SUCCEEDED(device->SetVertexShader(linked));
        if (!receiverBound || !vehicle) return receiverBound;
        if (light[3]>0.f) {
            constexpr auto first=material_occlusion::lampStart, count=material_occlusion::lampRegisters;
            lampsBound=SUCCEEDED(device->GetPixelShaderConstantF(first,previousLamps,count)) &&
                       SUCCEEDED(device->SetPixelShaderConstantF(first,light+4,count));
            if (!lampsBound) light[3]=0.f;
        }
        return BindLight(light);
    }

    bool BindMask(IDirect3DTexture9* mask) {
        if (FAILED(device->GetTexture(material_occlusion::sampler, previousTexture.Put()))) return false;
        DWORD imported[std::size(states)]{};
        for (unsigned i = 0; i < std::size(states); ++i)
            if (FAILED(device->GetSamplerState(material_occlusion::sampler, states[i], &previous[i]))) return false;
        // AO is linear. Read the remaining properties from the original sampler.
        for (unsigned i = 0; i + 1 < std::size(states); ++i)
            if (FAILED(device->GetSamplerState(0, states[i], &imported[i]))) return false;
        if (FAILED(device->SetTexture(material_occlusion::sampler, mask))) return false;
        textureBound = true;
        for (unsigned i = 0; i < std::size(states); ++i) {
            if (previous[i] == imported[i]) continue;
            if (FAILED(device->SetSamplerState(material_occlusion::sampler, states[i], imported[i]))) return false;
            changedStates |= 1u << i;
        }
        return true;
    }

    static constexpr D3DSAMPLERSTATETYPE states[]{D3DSAMP_ADDRESSU, D3DSAMP_ADDRESSV,
        D3DSAMP_BORDERCOLOR, D3DSAMP_MINFILTER, D3DSAMP_MAGFILTER, D3DSAMP_MIPFILTER,
        D3DSAMP_MIPMAPLODBIAS, D3DSAMP_MAXMIPLEVEL, D3DSAMP_MAXANISOTROPY, D3DSAMP_SRGBTEXTURE};
    static constexpr D3DSAMPLERSTATETYPE sunStates[]{D3DSAMP_ADDRESSU,D3DSAMP_ADDRESSV,
        D3DSAMP_MINFILTER,D3DSAMP_MAGFILTER,D3DSAMP_SRGBTEXTURE};
    IDirect3DDevice9* device;
    Com<IDirect3DVertexShader9> previousVertex;
    Com<IDirect3DBaseTexture9> previousSunTexture;
    DWORD previousSunSampler[std::size(sunStates)]{};
    float previousReceiver[12]{}, previousSun[4]{};
    unsigned sunStatesChanged{};
    bool receiverBound{}, receiverVsSet{}, receiverPsSet{}, sunTextureBound{}, culled{}, distant{};
    DWORD previous[std::size(states)]{};
    float previousLight[4]{}, previousLamps[4*material_occlusion::lampRegisters]{};
    bool lampsBound{};
    Com<IDirect3DPixelShader9> previousShader;
    Com<IDirect3DBaseTexture9> previousTexture;
    unsigned changedStates{};
    bool textureBound{}, shaderBound{}, lightBound{};
};

HRESULT WINAPI DrawMaterialIndexed(IDirect3DDevice9* device, D3DPRIMITIVETYPE type, INT start,
                                   UINT minimum, UINT vertices, UINT index, UINT count) {
    DrawBinding material(device);
    if (material.Culled()) return D3D_OK;
    return drawIndexed(device, type, start, minimum, vertices, index, count);
}

extern "C" __attribute__((used)) HRESULT WINAPI NfsmwWorldGroupDraw(
    const BYTE* group,IDirect3DDevice9* device,D3DPRIMITIVETYPE type,INT start,
    UINT minimum,UINT vertices,UINT index,UINT count) {
    solar_occlusion::Group bounds{};
    DWORD effect{};
    std::memcpy(&effect,group+0x30,sizeof(effect));
    const bool opaqueWorld = world_batch::World(effect);
    const auto* previous=worldGroup;
    if (opaqueWorld) {
        std::memcpy(&bounds.lower,group,sizeof(bounds.lower));
        std::memcpy(&bounds.upper,group+sizeof(bounds.lower),sizeof(bounds.upper));
        worldGroup=&bounds;
    }
    const auto status=device->DrawIndexedPrimitive(type,start,minimum,vertices,index,count);
    worldGroup=previous;
    return status;
}

__attribute__((naked)) void SubmitWorldGroup() {
    // This draw site keeps its authored material-group record in EBP.
    asm volatile("popl %eax\n"
                 "pushl %ebp\n"
                 "pushl %eax\n"
                 "jmp _NfsmwWorldGroupDraw@32\n");
}

const world_batch::Item* nativeQueue{};
const DWORD* nativeQueueSize{};

extern "C" __attribute__((used)) HRESULT WINAPI NfsmwQueuedDraw(
    world_batch::Iterator* it,const world_batch::Item* item,DWORD passes,
    const BYTE* group,IDirect3DDevice9* device,D3DPRIMITIVETYPE type,INT start,
    UINT minimum,UINT vertices,UINT index,UINT count) {
    if(nativeQueue && nativeQueueSize && device==trackedDevice && passes==1 &&
       type==D3DPT_TRIANGLELIST && !start && !minimum && item && item->group==group &&
       !recording && GetCurrentThreadId()==displayDeviceThread) {
        solar_occlusion::Group box{};
        UINT combined=count;
        const auto extra=world_batch::Extend(nativeQueue,*nativeQueueSize,*it,item,index,vertices,combined,box);
        if(extra) {
            const auto* previous=worldGroup;
            worldGroup=&box;
            const auto result=device->DrawIndexedPrimitive(type,start,minimum,vertices,index,combined);
            worldGroup=previous;
            if(SUCCEEDED(result)) {
                it->current+=extra;
                it->position+=extra;
                static bool reported=false;
                if(!reported) {
                    reported=true;
                    if(LogFile log;log.file) std::fprintf(log.file,"World batching: %u groups, %u triangles\n",extra+1,combined);
                }
                return result;
            }
        }
    }
    return NfsmwWorldGroupDraw(group,device,type,start,minimum,vertices,index,count);
}

__attribute__((naked)) void SubmitQueuedGroup() {
    // On entry: return address, 7 stdcall arguments, then the caller's locals.
    // Iterator starts at offset 0x14 in the verified render loop's local frame.
    asm volatile("leal 0x34(%esp), %edx\n"
                 "popl %eax\n"
                 "pushl %ebp\n"
                 "pushl %ebx\n"
                 "pushl %esi\n"
                 "pushl %edx\n"
                 "pushl %eax\n"
                 "jmp _NfsmwQueuedDraw@44\n");
}

HRESULT WINAPI DrawMaterial(IDirect3DDevice9* device, D3DPRIMITIVETYPE type, UINT start, UINT count) {
    DrawBinding material(device);
    return draw(device, type, start, count);
}

HRESULT WINAPI DrawMaterialUp(IDirect3DDevice9* device,D3DPRIMITIVETYPE type,UINT count,const void* vertices,UINT stride) {
    DrawBinding material(device);
    return drawUp(device,type,count,vertices,stride);
}

HRESULT WINAPI DrawMaterialIndexedUp(IDirect3DDevice9* device,D3DPRIMITIVETYPE type,UINT begin,UINT vertices,UINT count,
                                     const void* indices,D3DFORMAT format,const void* data,UINT stride) {
    DrawBinding material(device);
    return drawIndexedUp(device,type,begin,vertices,count,indices,format,data,stride);
}

template<class Method>
bool ReplaceIfNeeded(void** table, unsigned slot, Method hook, Method& original) {
    const auto current=reinterpret_cast<Method>(table[slot]);
    if (current==hook) return true;
    if (!ReplaceMethod(table,slot,reinterpret_cast<void*>(hook))) return false;
    original=current;
    return true;
}

HRESULT WINAPI FinishRecording(IDirect3DDevice9* device, IDirect3DStateBlock9** result) {
    const auto status=endRecording(device,result);
    if (device==trackedDevice && SUCCEEDED(status)) {
        recording=false;
        RefreshBindings(device);
        if (restoreDepthBindings) restoreDepthBindings(device);
    }
    return status;
}

HRESULT WINAPI BeginRecording(IDirect3DDevice9* device) {
    const auto status=beginState(device);
    if (device==trackedDevice && SUCCEEDED(status)) {
        // The D3D9 runtime replaces its dispatch entries while recording.
        // Attach only to EndStateBlock until the recording has been completed.
        auto** table=*reinterpret_cast<void***>(device);
        recording=ReplaceIfNeeded(table,61,&FinishRecording,endRecording);
    }
    return status;
}

bool RefreshBindings(IDirect3DDevice9* device) {
    if (!enabled || recording || !device) return false;
    auto** table=*reinterpret_cast<void***>(device);
    bindShader=reinterpret_cast<BindShader>(table[107]);
    return ReplaceIfNeeded(table,106,&CreateVariant,createShader) &&
           ReplaceIfNeeded(table,81,&DrawMaterial,draw) &&
           ReplaceIfNeeded(table,82,&DrawMaterialIndexed,drawIndexed) &&
           ReplaceIfNeeded(table,83,&DrawMaterialUp,drawUp) &&
           ReplaceIfNeeded(table,84,&DrawMaterialIndexedUp,drawIndexedUp) &&
           ReplaceIfNeeded(table,60,&BeginRecording,beginState);
}

void Install(IDirect3DDevice9* device, float (*coverScale)() = nullptr, Receiver receiver = nullptr,
             void (*restoreDepth)(IDirect3DDevice9*) = nullptr) {
    if (!unlimited_textures::materialOcclusion.count && !coverScale && !receiver) return;
    environmentScale=coverScale;
    receiverCoordinates=receiver;
    restoreDepthBindings=restoreDepth;
    enabled=true;
    recording=false;
    if (RefreshBindings(device))
        if (LogFile log; log.file) std::fputs("Material AO: draw bindings installed\n",log.file);
}

} // namespace unlimited_material_occlusion
