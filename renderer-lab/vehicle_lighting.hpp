#pragma once
#include "solar_occlusion.hpp"

namespace vehicle_lighting {
using solar_occlusion::Point;
using solar_occlusion::Dot;

struct TunnelFixture {
    float center[3];
    float halfAxis[3];
};
#include "tunnel_fixture_geometry.inc"

struct Lamp {
    Point center{}, axis{}, color{};
    float energy{};
    bool headlamp{};
};
struct Selection {
    Lamp lamps[2]{};
    Point bounce{};
    unsigned count{};
};

// Reuse the main view's actual emitters for one frame. The engine can
// submit them after the body pass, or twice for the same optical source.
struct Emitters {
    std::array<Lamp,64> lights{};
    unsigned count{}, frame{};
    void Add(unsigned now,Point p,Point color,float energy,bool headlamp=false) {
        if (!solar_occlusion::ValidPoint(p) || energy<=0.f) return;
        if (now!=frame) { frame=now; count=0; }
        for(unsigned i=0;i<count;++i) {
            const auto delta=p-lights[i].center;
            if(Dot(delta,delta)<0.09f) {
                if(lights[i].energy<energy) lights[i]={p,{},color,energy,headlamp};
                return;
            }
        }
        if (count<lights.size()) lights[count++]={p,{},color,energy,headlamp};
    }
};

inline Selection Select(const solar_occlusion::Geometry& geometry,Point origin,bool fixtures,
                        const Emitters& dynamic,unsigned frame) {
    struct Candidate { Lamp lamp; float rating; };
    std::array<Candidate,8> nearest{};
    unsigned count=0;
    const auto consider=[&](Lamp lamp,bool tube) {
        const Point d=lamp.center-origin;
        const float d2=Dot(d,d);
        if (d2>=324.f || d2<0.25f || (tube && d.z<0.15f)) return;
        // A car's own headlights face away from its paint. Do not let
        // their flare quads displace overhead tubes in the light list.
        if(lamp.headlamp) lamp.energy*=std::clamp((d2-9.f)/12.f,0.f,1.f);
        const float fade=std::clamp((324.f-d2)/180.f,0.f,1.f);
        lamp.energy*=fade*fade*(3.f-2.f*fade);
        const float rating=lamp.energy/(1.f+0.048f*d2);
        if(rating<0.001f || (count==nearest.size() && rating<=nearest.back().rating)) return;
        if(count<nearest.size()) ++count;
        unsigned i=count-1;
        for(;i && nearest[i-1].rating<rating;--i) nearest[i]=nearest[i-1];
        nearest[i]={lamp,rating};
    };
    if(fixtures) {
        // Fixture geometry is sorted by world X in the asset.
        const auto first=std::lower_bound(std::begin(tunnelFixtures),std::end(tunnelFixtures),origin.x-18.f,
            [](const TunnelFixture& a,float x){return a.center[0]<x;});
        for(auto it=first;it!=std::end(tunnelFixtures) && it->center[0]<=origin.x+18.f;++it) {
            const auto* c=it->center;
            const auto* a=it->halfAxis;
            consider({{c[0],c[1],c[2]},{a[0],a[1],a[2]},{0.79f,1.f,0.93f},1.55f},true);
        }
    }
    if(frame-dynamic.frame<=1u)
        for(unsigned i=0;i<dynamic.count;++i) consider(dynamic.lights[i],false);
    Selection result{};
    for(unsigned i=0;i<count;++i) {
        const auto& candidate=nearest[i];
        const Point ray=candidate.lamp.center-origin;
        const float length=std::sqrt(Dot(ray,ray));
        if(geometry.Blocked(origin,ray*(1.f/length),length-0.48f)) continue;
        result.bounce=result.bounce+candidate.lamp.color*(0.043f*candidate.rating);
        if(result.count<2) result.lamps[result.count++]=candidate.lamp;
        else {
            // Fade competing sources to indirect illumination at the selection boundary.
            for(auto& light:result.lamps) {
                const auto delta=light.center-origin;
                const float rating=light.energy/(1.f+0.048f*Dot(delta,delta));
                light.energy*=std::clamp(5.f*(1.f-candidate.rating/rating),0.f,1.f);
            }
            break;
        }
    }
    return result;
}

// c160..169. Rotate into the orthonormal light basis of the current atlas.
// Subtraction before projection keeps precision at the limits of the map.
inline void Pack(float* out,const Selection& selection,const float* roof,const float* world,
                 Point origin,Point eye,float fade=1.f) {
    const Point axes[]{{roof[0]*112,roof[1]*112,roof[2]*112},
                       {roof[4]*112,roof[5]*112,roof[6]*112},
                       {roof[8]*720,roof[9]*720,roof[10]*720}};
    const auto project=[&](float* dest,Point delta) {
        for(unsigned i=0;i<3;++i) dest[i]=Dot(axes[i],delta);
    };
    for(unsigned i=0;i<3;++i) {
        for(unsigned k=0;k<3;++k)
            out[i*4+k]=Dot(axes[i],{world[k],world[4+k],world[8+k]});
        const float* row=roof+i*4;
        out[i*4+3]=Dot({row[0],row[1],row[2]},origin)+row[3];
    }
    project(out+12,eye-origin);
    out[15]=fade*std::min(0.12f,selection.bounce.x);
    for(unsigned i=0;i<2;++i) {
        const auto& lamp=selection.lamps[i];
        float* data=out+16+12*i;
        project(data,lamp.center-origin);
        data[3]=lamp.energy*fade;
        project(data+4,lamp.axis);
        data[7]=1.f/std::max(0.001f,Dot(lamp.axis,lamp.axis));
        data[8]=lamp.color.x; data[9]=lamp.color.y; data[10]=lamp.color.z;
        data[11]=fade*std::min(0.12f,i==0 ? selection.bounce.y : selection.bounce.z);
    }
}
} // namespace vehicle_lighting
