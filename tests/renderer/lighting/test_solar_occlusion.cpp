#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <d3dcompiler.h>
#include <filesystem>
#include <fstream>
#include <cstdio>
#include <numeric>
#include "../../../src/renderer/materials/world_depth_d3d9.hpp"
#include "../../../src/renderer/lighting/vehicle_lighting.hpp"
#include "../../../src/renderer/materials/material_occlusion_d3d9.hpp"

using solar_occlusion::Point;
using movie_pass::Com;
using movie_pass::Require;

void Check(bool condition,const char* error) {
    if (!condition) throw std::runtime_error(error);
}

solar_occlusion::Geometry ReadGeometry(const std::filesystem::path& source) {
    std::ifstream file(source,std::ios::binary);
    solar_occlusion::Header h{};
    file.read(reinterpret_cast<char*>(&h),sizeof(h));
    Check(file.good() && std::memcmp(h.magic,"USUN",4) == 0 && h.version == 1 &&
          h.groups && h.groups < 4096 && h.triangles && h.triangles < 250000,"Read solar asset");
    solar_occlusion::Geometry geometry;
    geometry.groups.resize(h.groups);
    geometry.triangles.resize(h.triangles);
    file.read(reinterpret_cast<char*>(geometry.groups.data()),h.groups*sizeof(solar_occlusion::Group));
    file.read(reinterpret_cast<char*>(geometry.triangles.data()),h.triangles*sizeof(solar_occlusion::Triangle));
    Check(file.good() && geometry.Valid(),"Validate original roof triangles");
    geometry.BuildRayIndex();
    return geometry;
}

void Compile(const char* text, const char* target, Com<ID3DBlob>& bytecode) {
    auto module = LoadLibraryW(L"d3dcompiler_47.dll");
    Check(module != nullptr,"Open compiled shader fixture's toolchain");
    const auto compile = reinterpret_cast<decltype(&D3DCompile)>(GetProcAddress(module,"D3DCompile"));
    Com<ID3DBlob> errors;
    Check(compile != nullptr,"Find compiler entry");
    Require(compile(text,std::strlen(text),nullptr,nullptr,nullptr,"main",target,D3DCOMPILE_OPTIMIZATION_LEVEL3,
                    0,bytecode.Put(),errors.Put()),"Compile shadow fixture");
}

std::vector<DWORD> ReadProgram(const std::filesystem::path& path) {
    std::ifstream input(path,std::ios::binary|std::ios::ate);
    const auto bytes=input.tellg();
    Check(bytes>0 && bytes<=65536 && bytes%4==0,"Read original shader fixture");
    std::vector<DWORD> program(size_t(bytes)/4);
    input.seekg(0);
    Check(bool(input.read(reinterpret_cast<char*>(program.data()),bytes)),"Load original shader fixture");
    return program;
}

int main(int argc, char** argv) try {
    Check(argc == 2 || argc == 3,"Pass the track geometry and optionally the world shader fixture directory");
    auto geometry = ReadGeometry(std::filesystem::path(argv[1]));
    constexpr Point highway{-85.215f,2112.365f,231.996f};
    constexpr Point highlands{1543.442f,4417.850f,216.685f};
    Check(solar_occlusion::QualityTileEdge(0,false)==512,
          "Structural occlusion remains available when stock shadows are disabled");
    const auto reversed=solar_occlusion::DirectionTowardSun({-0.6f,0,-0.8f},{60,0,80});
    const auto fallback=solar_occlusion::DirectionTowardSun({0,0,0},{60,0,80});
    Check(reversed.z>0.79f && fallback.z>0.79f,"Use the direction toward the sun for either engine convention");
    constexpr float camera[]{
        0,1,0,0, 0,0,1,0, 1,0,0,0, 1,0,0,0
    };
    const auto contributors=solar_occlusion::SweptReceivers(camera,{0,0,1},720.f);
    constexpr solar_occlusion::Group offCameraRoof{{20,-1,78},{22,1,82},0,1};
    constexpr solar_occlusion::Group behindCamera{{-102,-1,2},{-100,1,4},0,1};
    constexpr solar_occlusion::Group acrossEdge{{20,19,0},{22,38,2},0,1};
    Check(!solar_occlusion::VisibleMaterialGroup(offCameraRoof,camera) && contributors.MayReceiveFrom(offCameraRoof),
          "Keep an off-camera roof only when it can still cast a visible shadow");
    Check(!contributors.MayReceiveFrom(behindCamera) && solar_occlusion::VisibleMaterialGroup(acrossEdge,camera),
          "Reject irrelevant shadow geometry and preserve a partially visible submesh");
    Check(geometry.Shelter(highway) > 0.8f && geometry.Shelter(highlands) > 0.8f,
          "Two known tunnel locations must be sheltered");
    Check(geometry.Shelter(highway + Point{0,0,25}) == 0.f,"Space above the tunnel must see the sky");
    Check(geometry.SkyVisibility(highway) < 0.3f && geometry.SkyVisibility(highway + Point{0,0,25}) > 0.9f,
          "The vehicle sky probe must distinguish a roof from the road above it");

    using namespace vehicle_lighting;
    Emitters dynamic{};
    const auto nearby=Select(geometry,highway+Point{0,0,0.65f},true,dynamic,7);
    Check(nearby.count>0 && nearby.lamps[0].energy>0.7f,"Detect the real overhead Rockport fixture");
    Check(!Select(geometry,highway+Point{0,0,25},true,dynamic,7).count,"Never light the road above a tunnel");
    Check(!Select(geometry,highway,false,dynamic,7).count,"Unrecognized asset must skip the fixture table");
    dynamic.Add(7,highway+Point{0,0,12},{1,0,0},1.f);
    Check(!Select(geometry,highway,false,dynamic,7).count,"A ceiling must block lights on another floor");
    dynamic.Add(7,highway+Point{0,0,1.4f},{1,0,0},1.f);
    dynamic.Add(7,highway+Point{0,0,1.4f},{1,0,0},0.2f);
    Check(Select(geometry,highway,false,dynamic,8).count==1 && !Select(geometry,highway,false,dynamic,9).count,
          "Deduplicate optical quads and expire previous emitter data");
    Emitters ownLights{};
    ownLights.Add(7,highway+Point{1.7f,0,0},{1,1,1},1.f,true);
    Check(!Select(geometry,highway,false,ownLights,7).count,"Do not light a car from its own headlamp flares");
    unsigned recognized=0, occluded=0;
    for(const auto& fixture:tunnelFixtures) {
        const Point center{fixture.center[0],fixture.center[1],fixture.center[2]};
        occluded+=geometry.Blocked(center-Point{0,0,2.5f},{0,0,1},2.02f);
        const auto below=Select(geometry,center-Point{0,0,2.5f},true,{},1);
        for(unsigned i=0;i<below.count;++i) {
            const auto diff=below.lamps[i].center-center;
            if(Dot(diff,diff)<0.001f && below.lamps[i].energy>0.f) ++recognized;
        }
    }
    std::printf("Lamp geometry: %u/%zu with line of sight 2.5 m below the fixture\n",recognized,std::size(tunnelFixtures));
    std::printf("Lamp geometry: %u ray hits on opaque track triangles\n",occluded);
    Check(recognized+occluded==std::size(tunnelFixtures),"Every unobstructed fixture must reach a probe below it");
    float worst=0.f;
    for(int step=0;step<720;++step) {
        const float angle=step*0.008726646f, c=std::cos(angle), s=std::sin(angle);
        const float rows[]{-s,c,0,5500*s-4891*c, 0,0,1.6f,-366.4f,
                           c,s,0,-5500*c-4891*s-0.1f, c,s,0,-5500*c-4891*s};
        float wvp[16],world[12]{};
        std::copy_n(rows,16,wvp);
        for(unsigned i=0;i<4;++i) wvp[4*i+3]+=rows[4*i]*5515+rows[4*i+1]*4900+rows[4*i+2]*230;
        solar_occlusion::CameraBasis basis;
        Check(basis.Set(rows) && basis.World(wvp,world),"Stable translated camera");
        worst=std::max({worst,std::abs(world[3]-5515),std::abs(world[7]-4900),std::abs(world[11]-230)});
        wvp[11]+=0.1f;
        Check(!basis.World(wvp,world),"Reject foreign depth convention");
    }
    Check(worst<0.002f,"World coordinates must remain accurate throughout camera rotation");
    std::printf("720 camera angles at 5.5 km, max error %.6f m\n",worst);
    constexpr UINT edge = 128;
    const HWND window = CreateWindowW(L"STATIC",L"",WS_POPUP,0,0,edge,edge,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    Check(window != nullptr,"Create hidden test window");
    {
        Com<IDirect3D9Ex> api;
        Require(Direct3DCreate9Ex(D3D_SDK_VERSION,api.Put()),"Create native DX9 test");
        D3DADAPTER_IDENTIFIER9 id{};
        Require(api->GetAdapterIdentifier(0,0,&id),"Identify GPU");
        std::printf("GPU: %s\n",id.Description);
        D3DPRESENT_PARAMETERS pp{};
        pp.Windowed = TRUE;
        pp.hDeviceWindow = window;
        pp.SwapEffect = D3DSWAPEFFECT_DISCARD;
        pp.BackBufferFormat = D3DFMT_A8R8G8B8;
        pp.BackBufferWidth = edge;
        pp.BackBufferHeight = edge;
        pp.EnableAutoDepthStencil = TRUE;
        pp.AutoDepthStencilFormat = D3DFMT_D24S8;
        Com<IDirect3DDevice9> device;
        Require(api->CreateDevice(0,D3DDEVTYPE_HAL,window,D3DCREATE_SOFTWARE_VERTEXPROCESSING,&pp,device.Put()),
                "Create hidden DX9 draw target");
        Com<ID3DBlob> vsCode, psCode;
        Compile("float4x4 m:register(c0);float4 main(float3 p:POSITION):POSITION{return mul(m,float4(p,1));}",
                "vs_3_0",vsCode);
        Compile("float4 main():COLOR0{return float4(1,1,1,1);}", "ps_3_0",psCode);
        Com<IDirect3DVertexShader9> vs;
        Com<IDirect3DPixelShader9> ps;
        Require(device->CreateVertexShader(static_cast<const DWORD*>(vsCode.Get()->GetBufferPointer()),vs.Put()),
                "Create depth fixture vertex shader");
        Require(device->CreatePixelShader(static_cast<const DWORD*>(psCode.Get()->GetBufferPointer()),ps.Put()),
                "Create depth fixture pixel shader");
        Require(device->SetVertexShader(vs.Get()),"Bind fixture vertex shader");
        Require(device->SetPixelShader(ps.Get()),"Bind fixture pixel shader");
        Require(device->SetFVF(D3DFVF_XYZ),"Bind position layout");
        Require(device->SetRenderState(D3DRS_CULLMODE,D3DCULL_NONE),"Draw both sides of occluders");
        Require(device->SetRenderState(D3DRS_ZENABLE,TRUE),"Enable sunlight depth");
        Require(device->SetRenderState(D3DRS_ZWRITEENABLE,TRUE),"Enable sunlight depth writes");
        Require(device->SetRenderState(D3DRS_ZFUNC,D3DCMP_LESSEQUAL),"Compare sunlight depth");
        constexpr float extent = 45.f;
        // HLSL stores float4x4 by columns. The captured gameplay registers
        // later use the equivalent row-wise dot products for frustum culling.
        const float columns[]{1/extent,0,0,0, 0,1/extent,0,0, 0,0,-1/18.f,0,
                              -highway.x/extent,-highway.y/extent,1+highway.z/18.f,1};
        const float rows[]{1/extent,0,0,-highway.x/extent, 0,1/extent,0,-highway.y/extent,
                           0,0,-1/18.f,1+highway.z/18.f, 0,0,0,1};
        Require(device->SetVertexShaderConstantF(0,columns,4),"Bind vertical shadow projection");
        const Point receiver[]{
            {highway.x-extent,highway.y-extent,highway.z},
            {highway.x+extent,highway.y-extent,highway.z},
            {highway.x-extent,highway.y+extent,highway.z},
            {highway.x+extent,highway.y+extent,highway.z}
        };
        Com<IDirect3DSurface9> color, cpu;
        Require(device->GetRenderTarget(0,color.Put()),"Get shadow fixture output");
        Require(device->CreateOffscreenPlainSurface(edge,edge,D3DFMT_A8R8G8B8,D3DPOOL_SYSTEMMEM,cpu.Put(),nullptr),
                "Create fixture readback");
        solar_occlusion::DepthCasters9 casters;
        const auto render = [&](bool cover) {
            Require(device->Clear(0,nullptr,D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER,0xff000000,1.f,0),"Clear shadow fixture");
            Require(device->BeginScene(),"Begin shadow fixture");
            if (cover) {
                Require(device->SetRenderState(D3DRS_COLORWRITEENABLE,0),"Only write the roof depth");
                Check(casters.Draw(device.Get(),geometry,highway,rows)>0,"Real roof triangles reached the GPU");
            }
            Require(device->SetRenderState(D3DRS_COLORWRITEENABLE,15),"Enable light on the receiver");
            Require(device->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP,2,receiver,sizeof(Point)),"Draw receiver under a roof and in the open");
            Require(device->EndScene(),"End shadow fixture");
            Require(device->GetRenderTargetData(color.Get(),cpu.Get()),"Read shadowed receiver");
            std::array<DWORD,edge*edge> pixels{};
            D3DLOCKED_RECT map{};
            Require(cpu->LockRect(&map,nullptr,D3DLOCK_READONLY),"Map shadow test result");
            for (unsigned y=0;y<edge;++y)
                std::memcpy(pixels.data()+y*edge,static_cast<const BYTE*>(map.pBits)+y*map.Pitch,edge*sizeof(DWORD));
            Require(cpu->UnlockRect(),"Unmap shadow test result");
            return pixels;
        };
        {
            solar_occlusion::WorldDepth9 visibility;
            const float projected[]{1,0,0,0,0,1,0,0,0,0,0,9.99f,0,0,0,10};
            constexpr solar_occlusion::Group hidden{{-8,-1,0},{-7,1,1},0,1};
            constexpr solar_occlusion::Group partial{{-8,-1,0},{3,1,1},0,1};
            const float zero[4]{};
            Require(device->SetVertexShaderConstantF(4,zero,1),"Zero screen offset");
            Require(device->Clear(0,nullptr,D3DCLEAR_TARGET|D3DCLEAR_ZBUFFER,0xff123456,1,0),"Clear occlusion fixture");
            D3DRECT left{0,0,72,128};
            Require(device->Clear(1,&left,D3DCLEAR_ZBUFFER,0,0.5f,0),"Occlude left half");
            Require(device->BeginScene(),"Issue depth queries");
            for(unsigned i=0;i<96;++i) Check(!visibility.Hidden(device.Get(),hidden,projected,4),"Never use pending depth");
            Require(device->EndScene(),"Submit depth QA");
            // Color readback alone need not wait for a color-masked depth query.
            // Fence only the test harness. Production always lets unresolved groups through.
            Com<IDirect3DQuery9> fence;
            Require(device->CreateQuery(D3DQUERYTYPE_EVENT,fence.Put()),"Create fixture fence");
            Require(fence->Issue(D3DISSUE_END),"Fence query completion");
            const auto deadline=GetTickCount64()+3000;
            HRESULT finished{};
            while((finished=fence->GetData(nullptr,0,D3DGETDATA_FLUSH))==S_FALSE && GetTickCount64()<deadline)
                Sleep(1);
            Check(finished==S_OK,"Wait for isolated visibility fixture");
            Require(device->GetRenderTargetData(color.Get(),cpu.Get()),"Check masked draw");
            D3DLOCKED_RECT read{};
            Require(cpu->LockRect(&read,nullptr,D3DLOCK_READONLY),"Read masked color");
            Check(*static_cast<DWORD*>(read.pBits)==0xff123456,"Visibility pass must leave color untouched");
            Require(cpu->UnlockRect(),"Release masked color");
            bool rejected=false;
            for(unsigned i=0;i<192;++i) {
                rejected|=visibility.Hidden(device.Get(),hidden,projected,4);
                Check(!visibility.Hidden(device.Get(),partial,projected,4),"Never drop a partially visible group");
            }
            Check(rejected,"Fully hidden world mesh was not culled");
            const float crossing[]{1,0,0,0,0,1,0,0,0,0,-0.05f,9.99f,0,0,0,10};
            Check(!visibility.Hidden(device.Get(),hidden,crossing,4),"Keep geometry crossing the GPU query plane");
            Require(device->SetRenderState(D3DRS_ZFUNC,D3DCMP_ALWAYS),"Disable depth rejection");
            Check(!visibility.Hidden(device.Get(),hidden,projected,4),"Always-pass material must draw");
            Require(device->SetRenderState(D3DRS_ZFUNC,D3DCMP_LESSEQUAL),"Restore depth rejection");
            visibility.Invalidate();
            Check(!visibility.Hidden(device.Get(),hidden,projected,4),"Depth clear must immediately reset visibility");
            DWORD write{};
            Require(device->GetRenderState(D3DRS_ZWRITEENABLE,&write),"Read depth write state");
            Check(write==TRUE,"Occlusion queries must restore depth writes");
            std::puts("Current Z rejects hidden groups, retains partial groups, resets on clear");
        }
        const auto sunlight = render(false);
        const auto shadowed = render(true);
        constexpr unsigned center = (edge/2)*edge+edge/2;
        Check((sunlight[center]&255) == 255 && (shadowed[center]&255) == 0,"Sunlight must be occluded underneath the real highway roof");
        unsigned visible = 0, shadow = 0;
        for (unsigned i=0;i<shadowed.size();++i) {
            visible += (shadowed[i]&255) == 255;
            shadow += (sunlight[i]&255) == 255 && (shadowed[i]&255) == 0;
        }
        Check(shadow>500 && visible>500,"Cover must leave open sky receivers lit");
        std::printf("Rockport ceiling depth: %u pixels occluded, %u exposed receivers remain lit\n",shadow,visible);
        if (argc == 3) {
            const auto shaderDir=std::filesystem::path(argv[2]);
            for (const auto* name : {"worldnormalmap-4274-ps.bin","worldnormalmap-6755-ps.bin","world-3937-ps.bin",
                                     "worldreflect-4700-ps.bin","worldreflect-7290-ps.bin","worldreflect-10767-ps.bin",
                                     "U36L-worldreflect-7490-ps.bin","U36L-worldreflect-10658-ps.bin","U36L-worldnormalmap-6955-ps.bin",
                                     "U36S-worldreflect-7290-ps.bin","U36S-worldreflect-13262-ps.bin","U36S-worldnormalmap-6755-ps.bin",
                                     "car-4923-ps.bin","car-6526-ps.bin","carnormalmap-4280-ps.bin","carnormalmap-5389-ps.bin"}) {
                const auto input=ReadProgram(shaderDir/name);
                std::vector<DWORD> linked;
                Com<IDirect3DPixelShader9> candidate;
                if (!material_occlusion::BuildVariant(input.data(),input.size(),linked,nullptr,true,false,true))
                    throw std::runtime_error(std::string("No solar and AO link for ")+name);
                Require(device->CreatePixelShader(linked.data(),candidate.Put()),name);
            }
            for (const auto* name : {"worldnormalmap-4377-vs.bin","worldnormalmap-7457-vs.bin","world-4460-vs.bin",
                                     "worldreflect-4845-vs.bin","worldreflect-8071-vs.bin",
                                     "car-5632-vs.bin","car-7436-vs.bin","carnormalmap-4386-vs.bin","carnormalmap-6421-vs.bin"}) {
                const auto input=ReadProgram(shaderDir/name);
                std::vector<DWORD> linked;
                Com<IDirect3DVertexShader9> candidate;
                unsigned offsetRegister{};
                Check(solar_occlusion::BuildReceiverVertex(input.data(),input.size(),linked,&offsetRegister),"Link world projection to the roof map");
                if(std::strstr(name,"world"))
                    Check(offsetRegister==4 || offsetRegister==11,"Verify clip offset for occlusion");
                Require(device->CreateVertexShader(linked.data(),candidate.Put()),name);
            }
            const auto lowVs=ReadProgram(shaderDir/"worldreflect-4845-vs.bin");
            const auto lowPs=ReadProgram(shaderDir/"worldreflect-4700-ps.bin");
            Com<IDirect3DVertexShader9> roadVs, shadowVs;
            Com<IDirect3DPixelShader9> roadPs, shadowPs, shadowAoPs;
            std::vector<DWORD> linked;
            Require(device->CreateVertexShader(lowVs.data(),roadVs.Put()),"Create stock road vertex program");
            Require(device->CreatePixelShader(lowPs.data(),roadPs.Put()),"Create stock road pixel program");
            Check(solar_occlusion::BuildReceiverVertex(lowVs.data(),lowVs.size(),linked),"Link the road vertex program");
            Require(device->CreateVertexShader(linked.data(),shadowVs.Put()),"Create lit road receiver vertex program");
            Check(material_occlusion::BuildVariant(lowPs.data(),lowPs.size(),linked,nullptr,false,false,true),"Link road to roof depth");
            Require(device->CreatePixelShader(linked.data(),shadowPs.Put()),"Create covered road program");
            Check(material_occlusion::BuildVariant(lowPs.data(),lowPs.size(),linked,nullptr,true,false,true),"Combine mask with roof depth");
            Require(device->CreatePixelShader(linked.data(),shadowAoPs.Put()),"Create covered road and material AO program");

            solar_occlusion::ReceiverMap9 roof;
            Require(device->BeginScene(),"Begin independent roof pass");
            Check(roof.Refresh(device.Get(),geometry,highway,{0,0,1}),"Draw independent roof pass into a floating-point map");
            Require(device->EndScene(),"End independent roof pass");
            const auto completeGeometry=roof.DrawnTriangles();
            const float viewRows[]{0,1,0,-highway.y, 0,0,1,-highway.z,
                                   1,0,0,40-highway.x, 1,0,0,40-highway.x};
            solar_occlusion::ReceiverMap9 visibleRoof;
            Require(device->SetRenderState(D3DRS_CULLMODE,D3DCULL_CW),"Set native winding before the atlas pass");
            Require(device->BeginScene(),"Begin visible caster filter");
            Check(visibleRoof.Refresh(device.Get(),geometry,highway,{0,0,1},viewRows,
                                      solar_occlusion::QualityTileEdge(1,false)),"Build reduced visible caster map");
            Check(visibleRoof.Refresh(device.Get(),geometry,highway+Point{0.15f,0,0},{0,0,1},viewRows,
                                      solar_occlusion::QualityTileEdge(1,false)) && visibleRoof.Updates()==1,
                  "Camera sub-texel motion must preserve the cached projection");
            Require(device->EndScene(),"End visible caster filter");
            DWORD winding{};
            Require(device->GetRenderState(D3DRS_CULLMODE,&winding),"Read native winding after atlas pass");
            Check(winding==D3DCULL_CW,"Both-sided roof casting must restore the native backface state");
            Require(device->SetRenderState(D3DRS_CULLMODE,D3DCULL_NONE),"Restore fixture winding");
            Check(visibleRoof.Edge()==512 && visibleRoof.DrawnTriangles()<completeGeometry,
                  "Lower graphics setting and visibility must reduce shadow work");
            Check(visibleRoof.DrawCalls()<=solar_occlusion::receiverTiles,
                  "Visible casters share one indexed draw per shadow tile");
            std::printf("Caster triangles: %u full, %u visible, shadow tile %u px, %u batched draws\n",
                        completeGeometry,visibleRoof.DrawnTriangles(),visibleRoof.Edge(),visibleRoof.DrawCalls());
            Com<IDirect3DTexture9> tex, ao;
            const auto flatTexture=[&](DWORD value,Com<IDirect3DTexture9>& result) {
                Com<IDirect3DTexture9> upload;
                Require(device->CreateTexture(1,1,1,0,D3DFMT_A8R8G8B8,D3DPOOL_SYSTEMMEM,upload.Put(),nullptr),"Allocate fixture upload");
                D3DLOCKED_RECT lock{};
                Require(upload->LockRect(0,&lock,nullptr,0),"Map fixture pixel");
                *static_cast<DWORD*>(lock.pBits)=value;
                Require(upload->UnlockRect(0),"Unmap fixture pixel");
                Require(device->CreateTexture(1,1,1,0,D3DFMT_A8R8G8B8,D3DPOOL_DEFAULT,result.Put(),nullptr),"Allocate fixture texture");
                Require(device->UpdateTexture(upload.Get(),result.Get()),"Upload fixture texture");
            };
            flatTexture(0xffa0a0a0,tex);
            flatTexture(0xff808080,ao);
            Require(device->SetTexture(0,tex.Get()),"Bind road diffuse");
            Require(device->SetTexture(1,tex.Get()),"Bind road specular");
            Require(device->SetTexture(material_occlusion::sunSampler,roof.Texture()),"Bind roof shadow to road");
            Require(device->SetTexture(material_occlusion::sampler,ao.Get()),"Bind local material AO");
            Require(device->SetSamplerState(material_occlusion::sunSampler,D3DSAMP_MINFILTER,D3DTEXF_POINT),"Compare original roof samples");
            Require(device->SetSamplerState(material_occlusion::sunSampler,D3DSAMP_MAGFILTER,D3DTEXF_POINT),"Compare original roof samples");
            Require(device->SetFVF(D3DFVF_XYZ|D3DFVF_NORMAL|D3DFVF_DIFFUSE|D3DFVF_TEX1),"Set real road shader vertex layout");
            struct Road { Point p, n; DWORD color; float u,v; float tangent[4]; };
            Road mesh[]{
                {receiver[0],{0,0,1},0xffffffff,0,0,{1,0,0,1}},
                {receiver[1],{0,0,1},0xffffffff,1,0,{1,0,0,1}},
                {receiver[2],{0,0,1},0xffffffff,0,1,{1,0,0,1}},
                {receiver[3],{0,0,1},0xffffffff,1,1,{1,0,0,1}}
            };
            const float vertexParameters[]{
                1/extent,0,0,-highway.x/extent, 0,1/extent,0,-highway.y/extent, 0,0,0,0.5f, 0,0,0,1,
                0,0,0,0, 0,0,1,0, 0.72f,0.69f,0.52f,0, 0.24f,0.22f,0.17f,0, 4,0,0,0,
                highway.x,highway.y,highway.z+40.f,1, 0,0,0,0
            };
            const float pixelParameters[]{1,0,0,0, 0.30f,0.32f,0.34f,0};
            Require(device->SetVertexShaderConstantF(0,vertexParameters,11),"Bind gameplay road lighting and projection");
            Require(device->SetVertexShaderConstantF(solar_occlusion::receiverConstants,roof.Rows(),3),"Project receivers onto real geometry");
            Require(device->SetPixelShaderConstantF(0,pixelParameters,2),"Bind road indirect light and luminance");
            Require(device->SetPixelShaderConstantF(material_occlusion::sunConstant,solar_occlusion::receiverParameters,1),
                    "Adjust visibility and skylight");
            const auto sample=[&](IDirect3DVertexShader9* vertex,IDirect3DPixelShader9* pixel) {
                Require(device->SetVertexShader(vertex),"Bind tested road vertex program");
                Require(device->SetPixelShader(pixel),"Bind tested road pixel program");
                Require(device->Clear(0,nullptr,D3DCLEAR_TARGET|D3DCLEAR_ZBUFFER,0,1.f,0),"Clear road target");
                Require(device->BeginScene(),"Begin road render");
                Require(device->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP,2,mesh,sizeof(Road)),"Draw world material");
                Require(device->EndScene(),"End road render");
                Require(device->GetRenderTargetData(color.Get(),cpu.Get()),"Read independent road lighting");
                D3DLOCKED_RECT read{};
                Require(cpu->LockRect(&read,nullptr,D3DLOCK_READONLY),"Map road samples");
                std::vector<DWORD> pixels(edge*edge);
                for (unsigned y=0;y<edge;++y)
                    std::memcpy(pixels.data()+y*edge,static_cast<const BYTE*>(read.pBits)+y*read.Pitch,edge*sizeof(DWORD));
                Require(cpu->UnlockRect(),"Unmap road samples");
                return pixels;
            };
            const auto openRoad=sample(roadVs.Get(),roadPs.Get());
            const auto roofRoad=sample(shadowVs.Get(),shadowPs.Get());
            const auto roofAo=sample(shadowVs.Get(),shadowAoPs.Get());
            Check((openRoad[center]&255) > (roofRoad[center]&255)+80 &&
                  (roofRoad[center]&255) > (roofAo[center]&255)+10 && (roofAo[center]&255)>0,
                  "The roof must remove direct sun and AO must reduce indirect light in the same road draw");
            const auto unchanged=std::inner_product(openRoad.begin(),openRoad.end(),roofRoad.begin(),0u,
                std::plus<unsigned>{},[](DWORD before,DWORD after) { return before==after && (before&255)>100; });
            Check(unchanged>500,"Open road pixels must keep their original lighting");
            std::printf("Road under roof: open %lu, sheltered %lu, sheltered with material AO %lu, %u open pixels preserved\n",
                openRoad[center]&255,roofRoad[center]&255,roofAo[center]&255,unchanged);
            float lowTuning[4]{};
            visibleRoof.Parameters(lowTuning);
            Require(device->SetTexture(material_occlusion::sunSampler,visibleRoof.Texture()),"Bind visible caster atlas");
            Require(device->SetVertexShaderConstantF(solar_occlusion::receiverConstants,visibleRoof.Rows(),3),"Bind visible caster coordinates");
            Require(device->SetPixelShaderConstantF(material_occlusion::sunConstant,lowTuning,1),"Use lower shadow quality");
            const auto visibleRoad=sample(shadowVs.Get(),shadowPs.Get());
            Check(std::abs(int(visibleRoad[center]&255)-int(roofRoad[center]&255))<5,
                  "The low visible-only pass must preserve the roof shadow on the road");
            Require(device->SetTexture(material_occlusion::sunSampler,roof.Texture()),"Restore normal shadow quality");
            Require(device->SetPixelShaderConstantF(material_occlusion::sunConstant,solar_occlusion::receiverParameters,1),
                    "Restore normal shadow parameters");
            std::array<float,16> distantProjection{};
            std::copy_n(vertexParameters,16,distantProjection.begin());
            for (auto& value : distantProjection) value*=300.f;
            Require(device->SetVertexShaderConstantF(0,distantProjection.data(),4),"Move the sample beyond the detail-fade range");
            const auto distantWithoutMask=sample(shadowVs.Get(),shadowPs.Get());
            const auto distantWithMask=sample(shadowVs.Get(),shadowAoPs.Get());
            Check(std::abs(int(distantWithoutMask[center]&255)-int(distantWithMask[center]&255)) <= 1 &&
                  (openRoad[center]&255) > (distantWithMask[center]&255)+75,
                  "Only the fine AO detail fades with distance");
            std::printf("Distant fine AO fades while roof shadow stays visible, blue channel %lu\n",distantWithMask[center]&255);
            Require(device->SetVertexShaderConstantF(0,vertexParameters,4),"Restore near camera projection");
            for (float distance : {46.f,94.f,205.f,270.f,460.f,590.f}) {
                const Point distantEye=highway+Point{distance,0,0};
                Require(device->BeginScene(),"Begin distant solar tile");
                Check(roof.Refresh(device.Get(),geometry,distantEye,{0,0,1}),"Keep distant tunnel casters throughout the atlas");
                Require(device->EndScene(),"End distant solar tile");
                Require(device->SetVertexShaderConstantF(solar_occlusion::receiverConstants,roof.Rows(),3),"Bind cascade projection");
                const auto remote=sample(shadowVs.Get(),shadowPs.Get());
                Check((openRoad[center]&255) > (remote[center]&255)+75,"An overhead crossing must cast shadows in every cascade");
                std::printf("Road shadow at %.0f m, blue channel %lu\n",distance,remote[center]&255);
            }
            // A thin roof only 5 cm above a receiver was inside the old 10 cm
            // bias. Move across several atlas refreshes at the lowest setting.
            {
                solar_occlusion::Geometry contact;
                const Point a=highway+Point{-8,-8,0.05f}, b=highway+Point{0.04f,-8,0.05f};
                const Point c=highway+Point{-8,8,0.05f}, d=highway+Point{0.04f,8,0.05f};
                contact.triangles={{{a,b,c}},{{c,b,d}}};
                contact.groups={{a,d,0,2}};
                solar_occlusion::ReceiverMap9 seam;
                float params[4]{};
                unsigned low=255,high=0;
                for(int i=0;i<25;++i) {
                    const auto eye=highway+Point{i*0.75f-9.f,0,0};
                    Require(device->SetTexture(material_occlusion::sunSampler,nullptr),"Unbind sampler before refresh");
                    Require(device->BeginScene(),"Begin moving seam");
                    Check(seam.Refresh(device.Get(),contact,eye,{0,0,1},nullptr,512),"Render narrow seam");
                    Require(device->EndScene(),"End moving seam");
                    seam.Parameters(params,eye);
                    Require(device->SetVertexShaderConstantF(solar_occlusion::receiverConstants,seam.Rows(),3),"Bind moving seam");
                    Require(device->SetPixelShaderConstantF(material_occlusion::sunConstant,params,1),"Set moving eye");
                    Require(device->SetTexture(material_occlusion::sunSampler,seam.Texture()),"Bind contact texture");
                    const auto pixels=sample(shadowVs.Get(),shadowPs.Get());
                    const unsigned value=pixels[center]&255;
                    low=std::min(low,value); high=std::max(high,value);
                    Check(pixels[center+2]==openRoad[center+2],"Preserve daylight on the open side of the seam");
                }
                std::printf("Roof seam 5 cm, 25 views, %u rebuilds, blue %u-%u\n",seam.Updates(),low,high);
                Check(seam.Updates()>1 && high-low<=2 && high<55,"No light leak at a thin roof during camera travel");
                Require(device->SetTexture(material_occlusion::sunSampler,roof.Texture()),"Restore angled test atlas");
                Require(device->SetPixelShaderConstantF(material_occlusion::sunConstant,solar_occlusion::receiverParameters,1),
                        "Restore solar tuning after seam test");
            }
            const Point angledSun{0.6f,0,0.8f};
            Check(geometry.Blocked(highway,angledSun,40.f),"The roof is on the path of angled sunlight");
            Require(device->BeginScene(),"Begin angled sun test");
            Check(roof.Refresh(device.Get(),geometry,highway,angledSun),"Project casters with an angled sun");
            Require(device->EndScene(),"End angled sun test");
            Require(device->SetVertexShaderConstantF(solar_occlusion::receiverConstants,roof.Rows(),3),"Bind angled projection");
            const auto angled=sample(shadowVs.Get(),shadowPs.Get());
            Check((openRoad[center]&255) > (angled[center]&255)+75,"An angled sun ray must respect the real roof");

            solar_occlusion::Geometry slope;
            std::array<Point,4> raised{};
            for (unsigned i=0;i<4;++i) {
                raised[i]=receiver[i];
                raised[i].z+=(receiver[i].x-highway.x)*0.72f+(receiver[i].y-highway.y)*0.38f;
                mesh[i].p=raised[i];
            }
            slope.triangles={{{raised[0],raised[1],raised[2]}},{{raised[2],raised[1],raised[3]}}};
            slope.groups={{{receiver[0].x,receiver[0].y,raised[0].z},{receiver[3].x,receiver[3].y,raised[3].z},0,2}};
            solar_occlusion::ReceiverMap9 inclinedRoof;
            Require(device->BeginScene(),"Begin coplanar slope shadow tile");
            Check(inclinedRoof.Refresh(device.Get(),slope,highway,{0,0,1}),"Draw the same sloping surface into the shadow tile");
            Require(device->EndScene(),"End coplanar slope shadow tile");
            Require(device->SetTexture(material_occlusion::sunSampler,inclinedRoof.Texture()),"Bind coplanar shadow depth");
            Require(device->SetVertexShaderConstantF(solar_occlusion::receiverConstants,inclinedRoof.Rows(),3),"Bind coordinates on slope");
            const auto unshelteredSlope=sample(roadVs.Get(),roadPs.Get());
            const auto filteredSlope=sample(shadowVs.Get(),shadowPs.Get());
            unsigned bands=0;
            for (unsigned y=5;y<edge-5;++y) for (unsigned x=5;x<edge-5;++x)
                bands+=(unshelteredSlope[y*edge+x]&255) > (filteredSlope[y*edge+x]&255)+2;
            Check(bands==0,"A coplanar sloping surface must stay free of dark bands");
            std::puts("Sloped coplanar surface stayed free of bands");
            for (unsigned i=0;i<4;++i) mesh[i].p=receiver[i];
            Require(device->BeginScene(),"Restore the near solar tile");
            Check(roof.Refresh(device.Get(),geometry,highway,{0,0,1}),"Rebuild the nearby geometry after far sampling");
            Require(device->EndScene(),"Complete the near solar tile");
            Require(device->SetTexture(material_occlusion::sunSampler,roof.Texture()),"Restore repeated tunnel fixtures");
            Require(device->SetVertexShaderConstantF(solar_occlusion::receiverConstants,roof.Rows(),3),"Restore tunnel UV projection");

            const auto carVertex=ReadProgram(shaderDir/"carnormalmap-4386-vs.bin");
            const auto carPixel=ReadProgram(shaderDir/"carnormalmap-4280-ps.bin");
            Com<IDirect3DVertexShader9> carVs, linkedCarVs;
            Com<IDirect3DPixelShader9> carPs, linkedCarPs, carWithAo;
            Require(device->CreateVertexShader(carVertex.data(),carVs.Put()),"Create stock vehicle vertices");
            Require(device->CreatePixelShader(carPixel.data(),carPs.Put()),"Create stock vehicle material");
            Check(solar_occlusion::BuildReceiverVertex(carVertex.data(),carVertex.size(),linked),"Link vehicle projection");
            Require(device->CreateVertexShader(linked.data(),linkedCarVs.Put()),"Create linked vehicle vertices");
            Check(material_occlusion::BuildVariant(carPixel.data(),carPixel.size(),linked,nullptr,false,false,true),"Link vehicle sunlight");
            Require(device->CreatePixelShader(linked.data(),linkedCarPs.Put()),"Create linked vehicle sunlight");
            Check(material_occlusion::BuildVariant(carPixel.data(),carPixel.size(),linked,nullptr,true,false,true),"Link vehicle material AO");
            Require(device->CreatePixelShader(linked.data(),carWithAo.Put()),"Create linked vehicle with AO");
            Com<IDirect3DCubeTexture9> envUpload, env;
            Require(device->CreateCubeTexture(1,1,0,D3DFMT_A8R8G8B8,D3DPOOL_SYSTEMMEM,envUpload.Put(),nullptr),"Make test cubemap");
            for (unsigned face=0; face<6; ++face) {
                D3DLOCKED_RECT lock{};
                const auto side=static_cast<D3DCUBEMAP_FACES>(face);
                Require(envUpload->LockRect(side,0,&lock,nullptr,0),"Map cubemap face");
                *static_cast<DWORD*>(lock.pBits)=0xffd0d0d0;
                Require(envUpload->UnlockRect(side,0),"Unmap cubemap face");
            }
            Require(device->CreateCubeTexture(1,1,0,D3DFMT_A8R8G8B8,D3DPOOL_DEFAULT,env.Put(),nullptr),"Make sampled cubemap");
            Require(device->UpdateTexture(envUpload.Get(),env.Get()),"Upload cubemap");
            Require(device->SetTexture(1,env.Get()),"Bind reflections to vehicle");
            float carConstants[27][4]{};
            std::memcpy(carConstants,vertexParameters,4*4*sizeof(float));
            carConstants[7][3]=1;
            for (unsigned i=0;i<3;++i) {
                carConstants[8+i][i]=1;
                carConstants[11+i][0]=1;
                carConstants[19][i]=0.46f;
                carConstants[21][i]=0.16f;
            }
            carConstants[14][2]=1;
            carConstants[17][0]=highway.x; carConstants[17][1]=highway.y; carConstants[17][2]=highway.z+30;
            carConstants[19][3]=0.8f; carConstants[23][0]=0.18f;
            carConstants[25][0]=4; carConstants[26][0]=4;
            for (unsigned i=0;i<4;++i) mesh[i].p.z+=0.7f;
            Require(device->SetVertexShaderConstantF(0,&carConstants[0][0],27),"Set validated vehicle material parameters");
            const float carLight[]{0.35f,0.45f,0.94f,0.f};
            Require(device->SetPixelShaderConstantF(material_occlusion::environmentConstant,carLight,1),"Bind vehicle ambient and reflected light");
            const auto stockCar = sample(carVs.Get(),carPs.Get());
            const auto roofCar = sample(linkedCarVs.Get(),linkedCarPs.Get());
            const auto carAo = sample(linkedCarVs.Get(),carWithAo.Get());
            Check((stockCar[center]&255) > (roofCar[center]&255)+55 &&
                  (roofCar[center]&255) > (carAo[center]&255)+3 && (carAo[center]&255)>0 &&
                  stockCar[center]>>24 == carAo[center]>>24,"Vehicle must receive directional shadow and material AO together without changing alpha");
            std::printf("Vehicle under roof: stock %lu, sheltered %lu, sheltered with material AO %lu\n",
                stockCar[center]&255,roofCar[center]&255,carAo[center]&255);
            const float identity[]{1,0,0,0,0,1,0,0,0,0,1,0};
            auto litCar=[&](const Selection& sources,Point eye,IDirect3DPixelShader9* ps) {
                float params[40]{};
                Pack(params,sources,roof.Rows(),identity,highway,eye);
                const float lit[]{0.72f,0.56f,0.78f,float(sources.count)};
                Require(device->SetPixelShaderConstantF(160,params,10),"Set selected lamps");
                Require(device->SetPixelShaderConstantF(223,lit,1),"Set local light count");
                return sample(linkedCarVs.Get(),ps);
            };
            const Point overhead=highway+Point{0,0,5};
            const auto idle=litCar({},overhead,linkedCarPs.Get());
            const auto lamps=litCar(nearby,overhead,linkedCarPs.Get());
            const auto angledCar=litCar(nearby,highway+Point{0,6,2},linkedCarPs.Get());
            const auto masked=litCar(nearby,overhead,carWithAo.Get());
            const auto green=[](DWORD c){ return int((c>>8)&255); };
            int mean=0, specular=0, angleChange=0;
            for(unsigned y=0;y<edge;++y) for(unsigned x=0;x<edge;++x) {
                const auto k=y*edge+x;
                Check(lamps[k]>>24==idle[k]>>24 && masked[k]>>24==idle[k]>>24,"Preserve stock body alpha");
                if(std::abs(int(x)-64)<3 && std::abs(int(y)-64)<3) {
                    mean+=green(lamps[k])-green(idle[k]);
                    specular=std::max(specular,green(lamps[k])-green(idle[k]));
                    angleChange=std::max(angleChange,green(lamps[k])-green(angledCar[k]));
                }
            }
            std::printf("Lamp test stock=%d prior=%d new base=%d light=%d masked=%d delta=%.2f peak=%d angle=%d\n",
                green(stockCar[center]),green(roofCar[center]),green(idle[center]),green(lamps[center]),
                green(masked[center]),mean/25.f,specular,angleChange);
            Check(mean>250 && specular>20 && angleChange>4 && green(masked[center])<green(lamps[center]),
                  "Lamp must add diffuse and moving reflection and preserve AO");
            Check(lamps==litCar(nearby,overhead,linkedCarPs.Get()),"Stable lamp on repeated draws");
            const auto redOnly=litCar(Select(geometry,highway,false,dynamic,7),overhead,linkedCarPs.Get());
            Check(green(redOnly[center])==green(idle[center]) && redOnly[center]>idle[center],"Emitter color");
            for (unsigned i=0;i<4;++i) mesh[i].p=receiver[i];
            Require(device->SetTexture(1,tex.Get()),"Restore road specular");
            Require(device->SetVertexShaderConstantF(0,vertexParameters,11),"Restore road material parameters");

            const auto waterVs=ReadProgram(shaderDir/"worldreflect-8071-vs.bin");
            const auto waterPs=ReadProgram(shaderDir/"worldreflect-7290-ps.bin");
            Require(device->CreateVertexShader(waterVs.data(),roadVs.Put()),"Create stock reflective road vertices");
            Require(device->CreatePixelShader(waterPs.data(),roadPs.Put()),"Create stock reflective road shading");
            Check(solar_occlusion::BuildReceiverVertex(waterVs.data(),waterVs.size(),linked),"Link reflective road vertices");
            Require(device->CreateVertexShader(linked.data(),shadowVs.Put()),"Create sheltered reflective road vertices");
            Check(material_occlusion::BuildVariant(waterPs.data(),waterPs.size(),linked,nullptr,false,false,true),"Link reflective road sunlight");
            Require(device->CreatePixelShader(linked.data(),shadowPs.Put()),"Create sheltered reflective road shading");
            Check(material_occlusion::BuildVariant(waterPs.data(),waterPs.size(),linked,nullptr,true,false,true),"Link reflective road AO");
            Require(device->CreatePixelShader(linked.data(),shadowAoPs.Put()),"Create sheltered reflective road and AO shading");
            const D3DVERTEXELEMENT9 layout[]{
                {0,0,D3DDECLTYPE_FLOAT3,D3DDECLMETHOD_DEFAULT,D3DDECLUSAGE_POSITION,0},
                {0,12,D3DDECLTYPE_FLOAT3,D3DDECLMETHOD_DEFAULT,D3DDECLUSAGE_NORMAL,0},
                {0,24,D3DDECLTYPE_D3DCOLOR,D3DDECLMETHOD_DEFAULT,D3DDECLUSAGE_COLOR,0},
                {0,28,D3DDECLTYPE_FLOAT2,D3DDECLMETHOD_DEFAULT,D3DDECLUSAGE_TEXCOORD,0},
                {0,36,D3DDECLTYPE_FLOAT4,D3DDECLMETHOD_DEFAULT,D3DDECLUSAGE_TANGENT,0}, D3DDECL_END()
            };
            Com<IDirect3DVertexDeclaration9> declaration;
            Require(device->CreateVertexDeclaration(layout,declaration.Put()),"Create stock normal-mapped vertex layout");
            Require(device->SetVertexDeclaration(declaration.Get()),"Bind normal-mapped vertex layout");
            Com<IDirect3DTexture9> normal, reflection;
            flatTexture(0xff8080ff,normal);
            flatTexture(0xffffc276,reflection);
            Require(device->SetTexture(1,normal.Get()),"Bind road tangential normal");
            Require(device->SetTexture(2,tex.Get()),"Bind road specular material");
            Require(device->SetTexture(3,reflection.Get()),"Bind bright environment reflection");
            Require(device->SetTexture(4,tex.Get()),"Bind rain disturbance input");
            Require(device->SetTexture(5,tex.Get()),"Bind neutral engine shadow input");
            const float reflectiveVertex[]{
                1/extent,0,0,-highway.x/extent, 0,1/extent,0,-highway.y/extent, 0,0,0,0.5f, 0,0,0,1,
                0,0,0,0, 0,0,0,0, 0,0,0,0, 0,0,0,1,
                0,0,0,0, 0,0,0,0, 0,0,0,1, 0,0,0,0,
                0,0,0,0, 1,1,1,1, 0,0,0,0, 0,0,0,0,
                1,1,0,0, 99,0,0,0, 1,0,0,0, 0,0,1,0, highway.x,highway.y,highway.z+40,1, 0.3f,0.3f,0.3f,1
            };
            const float reflectivePixel[]{
                1,0,0,0, 0.85f,0,0,0, 0,0,0,0, 0.58f,0.58f,0.58f,0, 0.28f,0.24f,0.17f,0,
                8,0,0,0, 0,0,0,0, 0,0,0,0, 1/512.f,0,0,0, 1/512.f,0,0,0, 0,0,0,0
            };
            Require(device->SetVertexShaderConstantF(0,reflectiveVertex,22),"Bind reflective road environment");
            Require(device->SetPixelShaderConstantF(0,reflectivePixel,11),"Bind reflective road with legacy shadows disabled");
            const auto bright=sample(roadVs.Get(),roadPs.Get());
            const auto covered=sample(shadowVs.Get(),shadowPs.Get());
            const auto combined=sample(shadowVs.Get(),shadowAoPs.Get());
            Check((bright[center]>>16&255) > (covered[center]>>16&255)+80 &&
                  (covered[center]>>16&255) > (combined[center]>>16&255)+8,
                  "Roof must block the separate environment reflection and preserve material AO");
            std::printf("Reflective road red: open %lu, sheltered %lu, sheltered with material AO %lu\n",
                bright[center]>>16&255,covered[center]>>16&255,combined[center]>>16&255);
            const auto localVs=ReadProgram(shaderDir/"worldnormalmap-5924-vs.bin");
            Require(device->CreateVertexShader(localVs.data(),roadVs.Put()),"Local lighting vertex");
            float lights[36][4]{};
            std::copy_n(vertexParameters,16,&lights[23][0]);
            lights[28][0]=highway.x; lights[28][1]=highway.y; lights[28][2]=highway.z+10;
            for(int i=0;i<6;++i) {
                lights[i*4][0]=highway.x+i;
                lights[i*4+1][0]=highway.y;
                lights[i*4+2][0]=highway.z+8;
                for(int j=0;j<3;++j) lights[i*4+j][2]=4.f+i;
                if(i<5) lights[i*4+3][2]=1;
            }
            Require(device->SetVertexShaderConstantF(0,&lights[0][0],36),"Set light locations");
            for(const auto* name:{"worldnormalmap-5019-ps.bin","worldreflect-5554-ps.bin","worldreflect-9031-ps.bin"}) {
                const auto original=ReadProgram(shaderDir/name);
                Check(material_occlusion::BranchLocalLights(original.data(),original.size(),linked),"Match light blocks");
                Require(device->CreatePixelShader(linked.data(),shadowPs.Put()),"GPU light branching");
                Require(device->CreatePixelShader(original.data(),roadPs.Put()),"Stock light shader");
            }
            lights[23][2]=1.f; // PS attenuation shares a number with VS projection.
            DWORD minLight=255,maxLight=0;
            for(unsigned mask=0;mask<64;++mask) {
                for(unsigned i=0;i<6;++i) lights[24+i][0]=float((mask>>i)&1);
                Require(device->SetVertexShaderConstantF(30,lights[24],6),"Set local VS mask");
                Require(device->SetPixelShaderConstantF(0,lights[0],30),"Set local PS mask");
                const auto reference=sample(roadVs.Get(),roadPs.Get());
                const auto optimized=sample(roadVs.Get(),shadowPs.Get());
                Check(reference==optimized,"Local light culling changed output");
                minLight=std::min(minLight,(reference[center]>>16)&255ul);
                maxLight=std::max(maxLight,(reference[center]>>16)&255ul);
            }
            Check(maxLight>minLight+10,"Light variation must reach color target");
            std::printf("All 64 light masks identical, red range %lu-%lu\n",minLight,maxLight);
        }
    }
    DestroyWindow(window);
    return 0;
} catch (const std::exception& error) {
    std::fprintf(stderr,"%s\n",error.what());
    return 1;
}
