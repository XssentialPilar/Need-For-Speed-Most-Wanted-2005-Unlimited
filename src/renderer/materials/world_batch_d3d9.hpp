#pragma once
#include "material_solar_d3d9.hpp"

namespace world_batch {
struct Key { DWORD index, sort; };
struct Iterator { const Key* current; DWORD mesh; DWORD position; };
struct Item {
    const BYTE* group;
    DWORD state[16];
};
static_assert(sizeof(Item)==0x44 && sizeof(Iterator)==12,"Retail x86 queue");

inline DWORD Field(const BYTE* group,unsigned at) {
    DWORD field;
    std::memcpy(&field,group+at,4);
    return field;
}
inline bool World(DWORD effect) {
    return effect==0 || effect==1 || effect==3 || effect==7 || effect==8 || effect==17;
}
inline bool Bounds(const BYTE* group,solar_occlusion::Group& box) {
    std::memcpy(&box.lower,group,12);
    std::memcpy(&box.upper,group+12,12);
    return solar_occlusion::ValidPoint(box.lower) && solar_occlusion::ValidPoint(box.upper) &&
        box.lower.x<=box.upper.x && box.lower.y<=box.upper.y && box.lower.z<=box.upper.z &&
        solar_occlusion::Dot(box.upper-box.lower,box.upper-box.lower)>0.00001f;
}

// Keep the native queue order. Every field used by the material, transform,
// light, effect and texture setters must match, including the mesh owner.
// Merge only adjacent ranges of the same index and vertex buffers.
inline unsigned Extend(const Item* queue,unsigned size,const Iterator& it,const Item* item,
                       UINT index,UINT vertices,UINT& triangles,solar_occlusion::Group& box) {
    if (!queue || !it.current || size>4096 || it.position>=size || it.position+1>=size ||
        it.current->index>=4096 || item!=queue+it.current->index || !item->group ||
        item->state[0] || item->state[7] || !triangles || triangles>65535 ||
        index>0x7fffffffu || !vertices || !Bounds(item->group,box)) return 0;
    const BYTE* a=item->group;
    if (!World(Field(a,0x30)) || Field(a,0x44)!=index || Field(a,0x40)!=triangles ||
        !Field(a,0x54) || Field(a,0x58)!=vertices) return 0;
    unsigned extra=0;
    for(unsigned i=1;i<16 && i<size-it.position;++i) {
        const auto& key=it.current[i];
        if(key.index>=4096) break;
        const auto& candidate=queue[key.index];
        if(std::memcmp(item->state,candidate.state,sizeof(item->state))) break;
        const BYTE* b=candidate.group;
        if(!b || Field(a,0x54)!=Field(b,0x54) || Field(b,0x58)!=vertices ||
           Field(b,0x44)!=index+triangles*3 || Field(b,0x3c)>=65535 ||
           std::memcmp(a+0x18,b+0x18,0x24)) break;
        const DWORD more=Field(b,0x40);
        solar_occlusion::Group next{};
        if(!more || more>65535-triangles || !Bounds(b,next)) break;
        auto& l=box.lower; auto& u=box.upper;
        l={std::min(l.x,next.lower.x),std::min(l.y,next.lower.y),std::min(l.z,next.lower.z)};
        u={std::max(u.x,next.upper.x),std::max(u.y,next.upper.y),std::max(u.z,next.upper.z)};
        triangles+=more;
        ++extra;
    }
    return extra;
}
} // namespace world_batch
