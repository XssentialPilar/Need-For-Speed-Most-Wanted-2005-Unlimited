#pragma once
#include "renderer-lab/world_depth_d3d9.hpp"
#include "renderer-lab/vehicle_lighting.hpp"

namespace unlimited_solar {
using solar_occlusion::Point;
using solar_occlusion::Triangle;

auto& scene = *new solar_occlusion::Geometry;
struct Probe {
    Point eye{};
    DWORD frame{};
    ULONGLONG timestamp{};
    float cover{};
};
std::array<Probe, 5> probes{};
struct LightSample {
    Point center{};
    vehicle_lighting::Selection selected{};
    DWORD frame{};
    bool valid{};
};
std::array<vehicle_lighting::Emitters,5> vehicleEmitters{};
bool tunnelLightsReady{};
struct ReceiverView {
    std::array<LightSample,16> lightSamples{};
    unsigned nextLightSample{};
    solar_occlusion::ReceiverMap9 map;
    solar_occlusion::WorldDepth9 depth;
    solar_occlusion::CameraBasis basis{};
    Point eye{};
    DWORD frame{};
    bool sampled{}, ready{}, attempted{}, cameraReady{};
};
auto& receiverViews = *new std::array<ReceiverView, 5>;
struct VehicleSky {
    std::array<int,3> cell{};
    float visibility{1.f};
    bool valid{};
};
std::array<VehicleSky,256> vehicleSky{};

bool Loaded() { return !scene.groups.empty(); }

struct File {
    HANDLE handle = INVALID_HANDLE_VALUE;
    ~File() { if (handle != INVALID_HANDLE_VALUE) CloseHandle(handle); }

    bool Open(const wchar_t* relative) {
        const auto* separator = std::wcsrchr(settingsPath, L'\\');
        if (!separator) return false;
        const auto prefix = static_cast<size_t>(separator - settingsPath + 1);
        wchar_t path[MAX_PATH]{};
        if (prefix + std::wcslen(relative) >= std::size(path)) return false;
        std::wmemcpy(path, settingsPath, prefix);
        std::wcscat(path, relative);
        handle = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        return handle != INVALID_HANDLE_VALUE;
    }

    bool Read(void* into, DWORD bytes) const {
        DWORD received{};
        return ReadFile(handle, into, bytes, &received, nullptr) && received == bytes;
    }

    bool SizeIs(std::uint64_t size) const {
        LARGE_INTEGER value{};
        return GetFileSizeEx(handle,&value) && static_cast<std::uint64_t>(value.QuadPart) == size;
    }
};

bool LoadProfile(bool console) {
    File asset, track;
    const wchar_t* data = console ? L"UnlimitedCommunity\\SolarOccluders360.bin" : L"UnlimitedCommunity\\SolarOccluders.bin";
    if (!asset.Open(data)) return false;
    solar_occlusion::Header header{};
    if (!asset.Read(&header,sizeof(header)) || std::memcmp(header.magic,"USUN",4) || header.version != 1 ||
        !header.groups || header.groups > 4096 || !header.triangles || header.triangles > 250000) return false;
    const DWORD groupsBytes = header.groups * sizeof(solar_occlusion::Group);
    const DWORD triangleBytes = header.triangles * sizeof(Triangle);
    if (!asset.SizeIs(sizeof(header) + groupsBytes + triangleBytes) ||
        !track.Open(console ? L"TRACKS\\STREAML2X6.BUN" : L"TRACKS\\STREAML2RA.BUN") ||
        !track.SizeIs(header.trackBytes)) return false;
    std::array<std::uint8_t,65536> prefix{};
    if (!track.Read(prefix.data(),DWORD(prefix.size())) ||
        solar_occlusion::Crc32(prefix.data(),unsigned(prefix.size())) != header.trackPrefixCrc) return false;
    try {
        solar_occlusion::Geometry candidate;
        candidate.groups.resize(header.groups);
        candidate.triangles.resize(header.triangles);
        if (!asset.Read(candidate.groups.data(),groupsBytes) ||
            !asset.Read(candidate.triangles.data(),triangleBytes) || !candidate.Valid()) return false;
        candidate.BuildRayIndex();
        scene = std::move(candidate);
    } catch (const std::bad_alloc&) {
        return false;
    }
    if (LogFile log; log.file)
        std::fprintf(log.file,"Solar geometry: %u structures, %u opaque triangles, console=%u\n",
                     unsigned(header.groups),unsigned(header.triangles),console);
    return true;
}

bool Load() {
    if (!settingsPath[0] || !GetPrivateProfileIntW(L"Graphics",L"SolarOcclusion",1,settingsPath)) return false;
    const bool console = GetPrivateProfileIntW(L"Graphics",L"X360Track",0,settingsPath) == 1;
    File consoleStream;
    const bool useConsole = console && consoleStream.Open(L"TRACKS\\STREAML2X6.BUN") && consoleStream.SizeIs(532663556);
    return LoadProfile(useConsole);
}

Point ReadPoint(const void* source) {
    Point result{};
    if (source) std::memcpy(&result,source,sizeof(result));
    return result;
}

bool ActiveEye(Point& position) {
    if (!Loaded() || GameValue<unsigned>(gameFlowStateRva) != 6) return false;
    const auto* camera = GameValue<const std::uint8_t*>(0x519690);
    if (!camera) return false;
    position = ReadPoint(camera + 0x40);
    return solar_occlusion::ValidPoint(position);
}

float ReflectionScale() {
    Point eye{};
    if (!ActiveEye(eye)) return 1.f;
    const auto slot = unlimited_split_screen::CameraSlot();
    if (slot >= probes.size()) return 1.f;
    auto& probe = probes[slot];
    const DWORD frame = GameValue<DWORD>(0x582b78);
    if (!probe.timestamp || probe.frame != frame) {
        const auto now = GetTickCount64();
        const auto target = scene.Shelter(eye);
        const auto delta = eye - probe.eye;
        const auto age = now - probe.timestamp;
        if (!probe.timestamp || age > 120 || solar_occlusion::Dot(delta,delta) > 225.f) probe.cover = target;
        else probe.cover += (target - probe.cover) * std::min(1.f,float(age)/55.f);
        probe.eye = eye;
        probe.timestamp = now;
        probe.frame = frame;
    }
    return 1.f - 0.35f * probe.cover;
}

bool BlocksVisibleSun(Point eye, Point sun) {
    if (!Loaded() || GameValue<unsigned>(gameFlowStateRva) != 6 ||
        !solar_occlusion::ValidPoint(eye)) return false;
    const auto delta = sun - eye;
    const auto distance = std::sqrt(solar_occlusion::Dot(delta,delta));
    return std::isfinite(distance) && distance > 1.f &&
           scene.Blocked(eye,delta * (1.f / distance),std::min(distance,200.f));
}

float VehicleSkyCell(const std::array<int,3>& cell) {
    const auto hash = std::uint32_t(cell[0])*73856093u ^ std::uint32_t(cell[1])*19349663u ^
                      std::uint32_t(cell[2])*83492791u;
    auto& entry = vehicleSky[hash % vehicleSky.size()];
    if (!entry.valid || entry.cell != cell) {
        const Point center{cell[0]*1.5f,cell[1]*1.5f,cell[2] + 0.65f};
        entry = {cell,scene.SkyVisibility(center),true};
    }
    return entry.visibility;
}

float VehicleSkyVisibility(Point origin) {
    const float x=origin.x/1.5f, y=origin.y/1.5f, z=origin.z;
    const int ix=int(std::floor(x)), iy=int(std::floor(y)), iz=int(std::floor(z));
    const float fx=x-ix, fy=y-iy;
    const auto slice=[&](int level) {
        const float a=VehicleSkyCell({ix,iy,level}), b=VehicleSkyCell({ix+1,iy,level});
        const float c=VehicleSkyCell({ix,iy+1,level}), d=VehicleSkyCell({ix+1,iy+1,level});
        const float first=a+(b-a)*fx, second=c+(d-c)*fx;
        return first+(second-first)*fy;
    };
    const float lower=slice(iz);
    return lower+(slice(iz+1)-lower)*(z-iz);
}

bool BuildViewMap(IDirect3DDevice9* device,ReceiverView& view,unsigned slot) {
    const auto stockQuality=GameValue<unsigned>(shadowSetting);
    // Structural sunlight occlusion is enabled independently in Graphics/SolarOcclusion.
    // The retail menu selects resolution when enabled and low cost when set to off.
    const auto quality=std::max(1u,stockQuality);
    const auto* atmosphere=GameValue<const std::uint8_t*>(0x5b392c);
    if (!atmosphere) return false;
    auto ray=solar_occlusion::DirectionTowardSun(ReadPoint(atmosphere+0x180),
                                                 ReadPoint(atmosphere+0x170)-view.eye);
    if (ray.z <= 0.f) return false;
    if (consoleShadowAngleActive && ray.z < 0.7f) {
        ray.z=0.7f;
        ray=ray*(1.f/std::sqrt(solar_occlusion::Dot(ray,ray)));
    }
    const auto edge=solar_occlusion::QualityTileEdge(quality,lightweightRendering);
    const auto updates=view.map.Updates();
    if (!view.map.Refresh(device,scene,view.eye,ray,view.basis.clip,edge)) return false;
    if (view.map.Updates()!=updates && (updates==0 || (frameStatistics && view.map.Updates()%60==0)))
        if (LogFile log; log.file)
            std::fprintf(log.file,"Solar visibility: view=%u game_quality=%u tile=%u submitted=%u draws=%u updates=%u\n",
                         slot,stockQuality,view.map.Edge(),view.map.DrawnTriangles(),view.map.DrawCalls(),view.map.Updates());
    return true;
}

bool depthTracking{};
bool depthCulling=true;
void DepthChanged() {
    for(auto& view:receiverViews) view.depth.Invalidate();
}

bool ReceiverCoordinates(IDirect3DDevice9* device, IDirect3DTexture9*& texture, float* coordinates,
                         float* tuning, float* vehicleLight, const solar_occlusion::Group* bounds, bool& culled,unsigned offsetRegister,bool& distant) {
    const auto slot=unlimited_split_screen::CameraSlot();
    if (slot >= receiverViews.size()) return false;
    auto& view=receiverViews[slot];
    const auto frame=GameValue<DWORD>(0x582b78);
    if (!view.sampled || view.frame != frame) {
        view.depth.BeginFrame();
        view.sampled=true;
        view.frame=frame;
        view.ready=view.attempted=view.cameraReady=false;
        if (!ActiveEye(view.eye)) return false;
        const auto* camera=GameValue<const std::uint8_t*>(0x519650);
        if (!camera) return false;
        const auto* projection=reinterpret_cast<const D3DMATRIX*>(camera+0x80);
        float rows[16]{};
        for (unsigned i=0;i<4;++i) for(unsigned j=0;j<4;++j) rows[i*4+j]=projection->m[j][i];
        view.cameraReady=view.basis.Set(rows);
    }
    float wvp[16]{},world[12]{};
    if (!view.cameraReady || (view.attempted && !view.ready && !bounds) ||
        FAILED(device->GetVertexShaderConstantF(0,wvp,4)) || !view.basis.World(wvp,world)) return false;
    culled = bounds && !solar_occlusion::VisibleMaterialGroup(*bounds,wvp);
    if (culled) return false;
    if (bounds && offsetRegister && depthTracking && depthCulling && view.depth.Hidden(device,*bounds,wvp,offsetRegister)) {
        culled=true;
        static bool reported=false;
        if (!reported) {
            reported=true;
            if(LogFile log;log.file) std::fputs("World visibility: current camera depth rejected a hidden material group\n",log.file);
        }
        return false;
    }
    if (!view.attempted) {
        // A reflection face must never build the main view's atlas into its render pass.
        view.attempted=true;
        view.ready=BuildViewMap(device,view,unsigned(slot));
    }
    if (!view.ready) return false;
    if (bounds) {
        const auto& lo=bounds->lower;
        const auto& hi=bounds->upper;
        const float nearest=wvp[15]+std::min(wvp[12]*lo.x,wvp[12]*hi.x)+
            std::min(wvp[13]*lo.y,wvp[13]*hi.y)+std::min(wvp[14]*lo.z,wvp[14]*hi.z);
        distant=nearest>280.1f && solar_occlusion::ValidPoint(lo) && solar_occlusion::ValidPoint(hi) &&
            lo.x<=hi.x && lo.y<=hi.y && lo.z<=hi.z;
    }
    const auto* roof=view.map.Rows();
    for (unsigned row=0;row<3;++row) for(unsigned col=0;col<4;++col) {
        double value=col==3 ? roof[4*row+3] : 0.f;
        for(unsigned k=0;k<3;++k) value+=double(roof[4*row+k])*world[k*4+col];
        coordinates[row*4+col]=float(value);
    }
    if (vehicleLight) {
        const Point position{world[3],world[7],world[11]};
        if (!solar_occlusion::ValidPoint(position)) return false;
        const float sky = VehicleSkyVisibility(position);
        // The cubemap already contains the tunnel. Only the directional
        // sun term should disappear when the car drives under a ceiling.
        vehicleLight[0] = 0.72f + 0.28f*sky;
        vehicleLight[1] = 0.56f + 0.12f*sky;
        vehicleLight[2] = 0.78f + 0.22f*sky;
        vehicleLight[3] = 0.f;
        const Point toCamera=view.eye-position;
        const float cameraD2=Dot(toCamera,toCamera);
        if(cameraD2<80.f*80.f) {
            const Point sample=position+Point{0,0,0.65f};
            auto it=std::find_if(view.lightSamples.begin(),view.lightSamples.end(),[&](const LightSample& old) {
                const auto diff=sample-old.center;
                return old.valid && old.frame==frame && Dot(diff,diff)<0.09f;
            });
            if(it==view.lightSamples.end()) {
                it=view.lightSamples.begin()+(view.nextLightSample++%view.lightSamples.size());
                *it={sample,vehicle_lighting::Select(scene,sample,tunnelLightsReady,vehicleEmitters[slot],frame),frame,true};
            }
            if(it->selected.count) {
                const float fade=std::clamp((6400.f-cameraD2)/2800.f,0.f,1.f);
                vehicle_lighting::Pack(vehicleLight+4,it->selected,roof,world,position,view.eye,fade);
                vehicleLight[3]=float(it->selected.count);
            }
        }
    }
    texture=view.map.Texture();
    if (texture) view.map.Parameters(tuning,view.eye);
    return texture != nullptr;
}

void ResetDevice() {
    probes = {};
    vehicleSky = {};
    vehicleEmitters = {};
    for (auto& view : receiverViews) {
        view.lightSamples = {};
        view.map.Reset();
        view.depth.Reset();
        view.sampled=view.ready=view.cameraReady=false;
    }
}

} // namespace unlimited_solar
