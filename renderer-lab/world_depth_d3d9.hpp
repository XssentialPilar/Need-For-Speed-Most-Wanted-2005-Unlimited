#pragma once
#include "material_solar_d3d9.hpp"

namespace solar_occlusion {

// Query conservative screen rectangles against the live camera Z. A zero result
// proves the entire tile is behind previously drawn opaque surfaces. Never wait
// for the GPU and never carry a visibility decision through a depth clear.
class WorldDepth9 {
    static constexpr unsigned cols=4, rows=3;
    static constexpr float testDepth=0.997f;
    struct Tile {
        movie_pass::Com<IDirect3DQuery9> query;
        bool pending{}, blocked{};
    };
    std::array<Tile,cols*rows> tiles{};
    unsigned samples{}, blocked{}, cooldown{}, savings{}, nextQuery{};
    D3DVIEWPORT9 view{};
    movie_pass::Com<IDirect3DSurface9> surface;
    bool busy{};
    struct Vertex { float x,y,z,w; DWORD color; };

    static bool State(IDirect3DDevice9* host,D3DRENDERSTATETYPE name,DWORD expected) {
        DWORD value{};
        return SUCCEEDED(host->GetRenderState(name,&value)) && value==expected;
    }

    bool Issue(IDirect3DDevice9* host) {
        movie_pass::Com<IDirect3DStateBlock9> restore;
        movie_pass::Com<IDirect3DVertexBuffer9> stream;
        UINT offset{}, stride{};
        if (FAILED(host->GetViewport(&view)) || !view.Width || !view.Height || view.MinZ!=0 || view.MaxZ!=1 ||
            FAILED(host->GetDepthStencilSurface(surface.Put())) || !surface.Get() ||
            FAILED(host->GetStreamSource(0,stream.Put(),&offset,&stride)) ||
            FAILED(host->CreateStateBlock(D3DSBT_ALL,restore.Put()))) return false;
        const auto set=[&](D3DRENDERSTATETYPE name,DWORD value) {
            return SUCCEEDED(host->SetRenderState(name,value));
        };
        // Only the primary color attachment is permitted.
        movie_pass::Com<IDirect3DSurface9> extra;
        D3DCAPS9 caps{};
        if (FAILED(host->GetDeviceCaps(&caps))) return false;
        for(UINT i=1;i<caps.NumSimultaneousRTs;++i)
            if (SUCCEEDED(host->GetRenderTarget(i,extra.Put())) && extra.Get()) return false;
        const bool ready=set(D3DRS_COLORWRITEENABLE,0) && set(D3DRS_ZWRITEENABLE,FALSE) &&
            set(D3DRS_ZENABLE,D3DZB_TRUE) && set(D3DRS_ZFUNC,D3DCMP_LESSEQUAL) &&
            set(D3DRS_ALPHATESTENABLE,FALSE) && set(D3DRS_ALPHABLENDENABLE,FALSE) &&
            set(D3DRS_STENCILENABLE,FALSE) && set(D3DRS_SCISSORTESTENABLE,FALSE) &&
            set(D3DRS_CULLMODE,D3DCULL_NONE) && set(D3DRS_FILLMODE,D3DFILL_SOLID) &&
            set(D3DRS_DEPTHBIAS,0) && set(D3DRS_SLOPESCALEDEPTHBIAS,0) &&
            set(D3DRS_CLIPPLANEENABLE,0) && set(D3DRS_MULTISAMPLEMASK,0xffffffffu) &&
            set(D3DRS_MULTISAMPLEANTIALIAS,TRUE) &&
            SUCCEEDED(host->SetVertexShader(nullptr)) && SUCCEEDED(host->SetPixelShader(nullptr)) &&
            SUCCEEDED(host->SetFVF(D3DFVF_XYZRHW|D3DFVF_DIFFUSE)) &&
            SUCCEEDED(host->SetTexture(0,nullptr)) &&
            SUCCEEDED(host->SetTextureStageState(0,D3DTSS_COLOROP,D3DTOP_SELECTARG1)) &&
            SUCCEEDED(host->SetTextureStageState(0,D3DTSS_COLORARG1,D3DTA_DIFFUSE)) &&
            SUCCEEDED(host->SetTextureStageState(0,D3DTSS_ALPHAOP,D3DTOP_DISABLE)) &&
            SUCCEEDED(host->SetTextureStageState(1,D3DTSS_COLOROP,D3DTOP_DISABLE));
        bool issued=false;
        if(ready) for(unsigned i=0;i<tiles.size();++i) {
            auto& tile=tiles[i];
            if (!tile.query.Get() && FAILED(host->CreateQuery(D3DQUERYTYPE_OCCLUSION,tile.query.Put()))) break;
            const float x=float(view.X+view.Width*(i%cols)/cols)-1.5f;
            const float y=float(view.Y+view.Height*(i/cols)/rows)-1.5f;
            const float u=float(view.X+view.Width*(i%cols+1)/cols)+1.5f;
            const float v=float(view.Y+view.Height*(i/cols+1)/rows)+1.5f;
            const Vertex quad[]{{x,y,testDepth,1,~0u},{u,y,testDepth,1,~0u},
                                {x,v,testDepth,1,~0u},{u,v,testDepth,1,~0u}};
            if (FAILED(tile.query->Issue(D3DISSUE_BEGIN))) continue;
            const auto draw=host->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP,2,quad,sizeof(Vertex));
            tile.pending=SUCCEEDED(tile.query->Issue(D3DISSUE_END)) && SUCCEEDED(draw);
            issued|=tile.pending;
        }
        const auto restored=restore->Apply();
        host->SetStreamSource(0,stream.Get(),offset,stride);
        return issued && SUCCEEDED(restored);
    }

    void Resolve() {
        // Consume the submitted prefix only. While the GPU is working on
        // one tile, avoid polling all later queries in the same command stream.
        for (;nextQuery<tiles.size();++nextQuery) {
            auto& tile=tiles[nextQuery];
            if (!tile.pending) continue;
            DWORD count{};
            const auto result=tile.query->GetData(&count,sizeof(count),0);
            if(result==S_FALSE) break;
            tile.pending=false;
            tile.blocked=result==S_OK && !count;
            blocked+=unsigned(tile.blocked);
        }
    }

public:
    void Invalidate() {
        if (busy || (!samples && !surface.Get())) return;
        if (surface.Get() && !savings) cooldown=30; // Back off when the GPU is behind or the view is open.
        surface.Reset();
        samples=blocked=savings=nextQuery=0;
        for(auto& tile:tiles) tile.pending=tile.blocked=false;
    }
    void Reset() {
        Invalidate();
        cooldown=0;
        for(auto& tile:tiles) tile.query.Reset();
    }
    void BeginFrame() {
        Invalidate();
        if(cooldown) --cooldown;
    }

    bool Hidden(IDirect3DDevice9* host,const Group& group,const float* m,unsigned offsetRegister) {
        if (busy || cooldown) return false;
        if (++samples==96) {
            busy=true;
            if(!Issue(host)) cooldown=120;
            busy=false;
            return false;
        }
        if (!surface.Get()) return false;
        if (nextQuery<tiles.size() && (samples&15)==0) Resolve();
        if (!blocked || !ValidPoint(group.lower) || !ValidPoint(group.upper) ||
            group.lower.x>group.upper.x || group.lower.y>group.upper.y || group.lower.z>group.upper.z ||
            Dot(group.upper-group.lower,group.upper-group.lower)<0.00001f) return false;
        // Fast rejection against the query plane before projecting eight
        // corners. A box crossing the plane must always be drawn.
        constexpr float plane=testDepth+0.0003f;
        const auto support=[&](unsigned i,float lo,float hi) {
            const float k=m[8+i]-plane*m[12+i];
            return k>=0 ? lo : hi;
        };
        const Point nearest{support(0,group.lower.x,group.upper.x),
                            support(1,group.lower.y,group.upper.y),
                            support(2,group.lower.z,group.upper.z)};
        const auto atNearest=[&](unsigned r) {
            return m[r]*nearest.x + m[r+1]*nearest.y + m[r+2]*nearest.z + m[r+3];
        };
        if (!(atNearest(8)>plane*atNearest(12))) return false;
        float left=1,right=-1,top=1,bottom=-1;
        for(unsigned i=0;i<8;++i) {
            const Point p{i&1?group.upper.x:group.lower.x,i&2?group.upper.y:group.lower.y,i&4?group.upper.z:group.lower.z};
            const auto row=[&](unsigned r){return m[r]*p.x+m[r+1]*p.y+m[r+2]*p.z+m[r+3];};
            const float w=row(12);
            if (!(w>1 && row(8)>plane*w)) return false;
            const float x=row(0)/w,y=-row(4)/w;
            if(!(std::abs(x)<1.1f && std::abs(y)<1.1f)) return false;
            left=std::min(left,x); right=std::max(right,x);
            top=std::min(top,y); bottom=std::max(bottom,y);
        }
        // ScreenOffset in the audited VS is either c4 or c11. The caller
        // supplies the actual offset register; the extra pixel covers raster rounding.
        const auto cell=[](float v,unsigned n) {return unsigned(std::clamp((v+1.f)*0.5f*n,0.f,float(n-1)));};
        const float dx=0.025f+2.f/view.Width, dy=0.025f+2.f/view.Height;
        for(unsigned y=cell(top-dy,rows);y<=cell(bottom+dy,rows);++y)
            for(unsigned x=cell(left-dx,cols);x<=cell(right+dx,cols);++x)
                if(!tiles[y*cols+x].blocked) return false;
        D3DVIEWPORT9 current{};
        movie_pass::Com<IDirect3DSurface9> bound;
        if(FAILED(host->GetViewport(&current)) || std::memcmp(&view,&current,sizeof(view)) ||
           FAILED(host->GetDepthStencilSurface(bound.Put())) || surface.Get()!=bound.Get() ||
           !State(host,D3DRS_ZENABLE,D3DZB_TRUE) ||
           !(State(host,D3DRS_ZFUNC,D3DCMP_LESSEQUAL)||State(host,D3DRS_ZFUNC,D3DCMP_LESS)) ||
           !State(host,D3DRS_DEPTHBIAS,0) || !State(host,D3DRS_SLOPESCALEDEPTHBIAS,0) ||
           !State(host,D3DRS_STENCILENABLE,FALSE)) return false;
        float offset[4]{};
        if (!offsetRegister || FAILED(host->GetVertexShaderConstantF(offsetRegister,offset,1)) ||
            !(std::abs(offset[0])<0.025f && std::abs(offset[1])<0.025f)) return false;
        ++savings;
        return true;
    }
};

} // namespace solar_occlusion
