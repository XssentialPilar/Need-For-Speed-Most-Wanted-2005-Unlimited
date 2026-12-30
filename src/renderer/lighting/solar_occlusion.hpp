#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace solar_occlusion {
struct Point {
    float x, y, z;
};
struct Triangle {
    Point vertices[3];
};
struct Group {
    Point lower, upper;
    std::uint32_t first, count;
};
struct Header {
    char magic[4];
    std::uint32_t version, trackBytes, trackPrefixCrc, groups, triangles;
};
static_assert(sizeof(Header) == 24 && sizeof(Group) == 32 && sizeof(Triangle) == 36);

inline Point operator+(Point a, Point b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline Point operator-(Point a, Point b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline Point operator*(Point a, float b) { return {a.x * b, a.y * b, a.z * b}; }
inline float Dot(Point a, Point b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Point Cross(Point a, Point b) { return {a.y*b.z-a.z*b.y, a.z*b.x-a.x*b.z, a.x*b.y-a.y*b.x}; }
inline bool ValidPoint(Point point) {
    return std::isfinite(point.x) && std::isfinite(point.y) && std::isfinite(point.z) &&
           std::max({std::fabs(point.x),std::fabs(point.y),std::fabs(point.z)}) < 16000.f;
}

inline Point DirectionTowardSun(Point engineDirection,Point emitterDelta) {
    const auto normalized=[](Point v) {
        const float squared=Dot(v,v);
        return std::isfinite(squared) && squared>0.000001f ? v*(1.f/std::sqrt(squared)) : Point{};
    };
    auto authored=normalized(engineDirection);
    const auto emitter=normalized(emitterDelta);
    if (Dot(authored,emitter)<0.f) authored=authored*(-1.f);
    if (authored.z>0.f && (emitter.z<=0.f || Dot(authored,emitter)>0.85f)) return authored;
    return emitter.z>0.f ? emitter : Point{};
}

inline float AreaDistanceSquared(const Group& group, Point position) {
    const float x = position.x - std::clamp(position.x,group.lower.x,group.upper.x);
    const float y = position.y - std::clamp(position.y,group.lower.y,group.upper.y);
    return x*x + y*y;
}

struct Plane {
    Point normal;
    float offset;
};

inline bool OutsidePlane(const Group& group, const Plane& plane) {
    const auto n = plane.normal;
    const Point positive{n.x < 0.f ? group.lower.x : group.upper.x,
                         n.y < 0.f ? group.lower.y : group.upper.y,
                         n.z < 0.f ? group.lower.z : group.upper.z};
    return Dot(n,positive) + plane.offset < 0.f;
}

inline bool VisibleMaterialGroup(const Group& group,const float* rows) {
    if (!ValidPoint(group.lower) || !ValidPoint(group.upper) || group.lower.x>group.upper.x ||
        group.lower.y>group.upper.y || group.lower.z>group.upper.z ||
        Dot(group.upper-group.lower,group.upper-group.lower)<0.00001f) return true;
    for (unsigned i=0;i<16;++i) if (!std::isfinite(rows[i])) return true;
    const auto* w=rows+12;
    // Preserve clip-space screen offsets used by the original material shaders.
    constexpr float guard=1.12f;
    for (unsigned axis=0;axis<3;++axis) for(float sign : {-1.f,1.f}) {
        const auto* s=rows+axis*4;
        if (OutsidePlane(group,{{guard*w[0]+sign*s[0],guard*w[1]+sign*s[1],guard*w[2]+sign*s[2]},
                                guard*w[3]+sign*s[3]})) return false;
    }
    return true;
}

// Invert just the three independent rows of a perspective camera. Recovering
// translation via inverse(Z,W) loses precision when Z and W are both thousands
// of metres from the origin and differ by little more than the near plane.
struct CameraBasis {
    double inverse[3][3]{};
    float clip[16]{};

    bool Set(const float* rows) {
        for (unsigned i=0;i<16;++i) {
            if (!std::isfinite(rows[i])) return false;
            clip[i]=rows[i];
        }
        const auto xyz=[](const float* r){return Point{r[0],r[1],r[2]};};
        const Point x=xyz(rows), y=xyz(rows+4), w=xyz(rows+12);
        const Point col[]={Cross(y,w),Cross(w,x),Cross(x,y)};
        const double determinant=Dot(x,col[0]);
        if (!std::isfinite(determinant) || std::abs(determinant)<1e-6) return false;
        for(unsigned j=0;j<3;++j) {
            inverse[0][j]=col[j].x/determinant;
            inverse[1][j]=col[j].y/determinant;
            inverse[2][j]=col[j].z/determinant;
        }
        return true;
    }

    bool World(const float* wvp,float* world) const {
        for(unsigned c=0;c<4;++c) {
            const double x=double(wvp[c])-(c==3 ? clip[3] : 0.f);
            const double y=double(wvp[4+c])-(c==3 ? clip[7] : 0.f);
            const double w=double(wvp[12+c])-(c==3 ? clip[15] : 0.f);
            double z=c==3 ? clip[11] : 0.f;
            for(unsigned r=0;r<3;++r) {
                const auto* v=inverse[r];
                const double a=v[0]*x+v[1]*y+v[2]*w;
                if (!std::isfinite(a) || std::abs(a)>32000.) return false;
                world[4*r+c]=float(a);
                z+=clip[8+r]*a;
            }
            // Reject incompatible depth transforms, including orthographic passes.
            if (!std::isfinite(wvp[8+c]) || std::abs(z-wvp[8+c])>(c==3 ? 0.006 : 0.00004)) return false;
        }
        return true;
    }
};

struct VisibleReceivers {
    std::array<Plane,5> planes{};
    unsigned count{};

    bool MayReceiveFrom(const Group& group) const {
        for (unsigned i=0;i<count;++i)
            if (OutsidePlane(group,planes[i])) return false;
        return true;
    }
};

// Rows of the actual camera transform, expressed as dot products with (x,y,z,1).
// Sweep the padded receiver frustum toward the light to retain off-screen casters.
inline VisibleReceivers SweptReceivers(const float* rows,Point sun,float rayLength) {
    VisibleReceivers result;
    if (!rows) return result;
    const auto add = [&](Plane plane) {
        const float norm = std::sqrt(Dot(plane.normal,plane.normal));
        if (!std::isfinite(norm) || norm < 0.00001f || !std::isfinite(plane.offset)) return;
        plane.normal = plane.normal * (1.f/norm);
        plane.offset = plane.offset/norm + 24.f + std::max(0.f,-Dot(plane.normal,sun)*rayLength);
        result.planes[result.count++] = plane;
    };
    const auto asPoint = [](const float* row) { return Point{row[0],row[1],row[2]}; };
    const auto* w = rows+12;
    constexpr float guard = 1.45f;
    for (unsigned axis=0;axis<2;++axis) for (float sign : {-1.f,1.f}) {
        const auto* side = rows+axis*4;
        add({asPoint(w)*guard + asPoint(side)*sign,w[3]*guard + side[3]*sign});
    }
    add({asPoint(w),w[3]});
    return result;
}

inline bool InShadowFrustum(const Group& group, const float* transform) {
    const auto* w = transform+12;
    const auto outside = [&](unsigned row,float sign) {
        const auto* side = transform+row*4;
        return OutsidePlane(group,{{w[0]+sign*side[0],w[1]+sign*side[1],w[2]+sign*side[2]},w[3]+sign*side[3]});
    };
    const auto* z = transform+8;
    return !outside(0,1) && !outside(0,-1) && !outside(1,1) && !outside(1,-1) &&
           !OutsidePlane(group,{{z[0],z[1],z[2]},z[3]}) && !outside(2,-1);
}

inline bool Intersects(Point origin, Point direction, const Triangle& triangle, float distance) {
    const auto edge1 = triangle.vertices[1] - triangle.vertices[0];
    const auto edge2 = triangle.vertices[2] - triangle.vertices[0];
    const auto p = Cross(direction,edge2);
    const auto determinant = Dot(edge1,p);
    if (std::fabs(determinant) < 0.00001f) return false;
    const auto reciprocal = 1.f / determinant;
    const auto relative = origin - triangle.vertices[0];
    const auto u = Dot(relative,p) * reciprocal;
    if (u < 0.f || u > 1.f) return false;
    const auto q = Cross(relative,edge1);
    const auto v = Dot(direction,q) * reciprocal;
    if (v < 0.f || u + v > 1.f) return false;
    const auto ray = Dot(edge2,q) * reciprocal;
    return ray > 0.1f && ray < distance;
}

class Geometry {
public:
    std::vector<Group> groups;
    std::vector<Triangle> triangles;

    bool Valid() const {
        std::uint32_t first = 0;
        for (const auto& group : groups) {
            if (!ValidPoint(group.lower) || !ValidPoint(group.upper) || group.lower.x > group.upper.x ||
                group.lower.y > group.upper.y || group.lower.z > group.upper.z ||
                !group.count || group.first != first || group.count > triangles.size() - first) return false;
            const auto limit = first + group.count;
            for (; first < limit; ++first) for (Point p : triangles[first].vertices)
                if (!ValidPoint(p) || p.x < group.lower.x || p.y < group.lower.y || p.z < group.lower.z ||
                    p.x > group.upper.x || p.y > group.upper.y || p.z > group.upper.z) return false;
        }
        return first != 0 && first == triangles.size();
    }

    bool Blocked(Point origin, Point direction, float distance) const {
        const Point end = origin + direction * distance;
        const auto overlaps = [&](const Group& group) {
            return group.lower.x <= std::max(origin.x,end.x) && group.upper.x >= std::min(origin.x,end.x) &&
                   group.lower.y <= std::max(origin.y,end.y) && group.upper.y >= std::min(origin.y,end.y) &&
                   group.lower.z <= std::max(origin.z,end.z) && group.upper.z >= std::min(origin.z,end.z);
        };
        const auto hits = [&](const Group& group) {
            if (!overlaps(group)) return false;
            for (unsigned i = 0; i < group.count; ++i)
                if (Intersects(origin,direction,triangles[group.first+i],distance)) return true;
            return false;
        };
        if (rayNodes.empty()) return std::any_of(groups.begin(),groups.end(),hits);
        for (size_t i=0;i<rayNodes.size();) {
            const auto& node=rayNodes[i];
            if (!overlaps(node.bounds)) {
                i=node.next;
                continue;
            }
            for (unsigned j=0;j<node.bounds.count;++j)
                if (hits(groups[rayGroups[node.bounds.first+j]])) return true;
            ++i;
        }
        return false;
    }

    void BuildRayIndex() {
        rayNodes.clear();
        rayGroups.resize(groups.size());
        for (unsigned i=0;i<groups.size();++i) rayGroups[i]=i;
        if (!groups.empty()) AddRayNode(0,unsigned(groups.size()));
    }

    float Shelter(Point origin) const {
        if (!Blocked(origin,{0,0,1},18.f)) return 0.f;
        constexpr Point rays[]{{0.64f,0,0.77f},{-0.64f,0,0.77f},{0,0.64f,0.77f},{0,-0.64f,0.77f}};
        unsigned blocked = 0;
        for (auto ray : rays) blocked += Blocked(origin,ray,20.f);
        return 0.15f + 0.85f * (blocked / 4.f);
    }

    float SkyVisibility(Point origin) const {
        // Interior walls and ceilings block different parts of the sky hemisphere.
        constexpr Point rays[]{
            {0,0,1}, {0.52f,0,0.854f}, {-0.52f,0,0.854f}, {0,0.52f,0.854f}, {0,-0.52f,0.854f},
            {0.5f,0.5f,0.707f}, {-0.5f,0.5f,0.707f}, {0.5f,-0.5f,0.707f}, {-0.5f,-0.5f,0.707f}
        };
        unsigned blocked = Blocked(origin,rays[0],40.f) ? 4 : 0;
        for (unsigned i=1; i<std::size(rays); ++i) blocked += Blocked(origin,rays[i],40.f);
        return 1.f - blocked / 12.f;
    }

private:
    struct RayNode { Group bounds; size_t next; };
    std::vector<RayNode> rayNodes;
    std::vector<unsigned> rayGroups;

    void AddRayNode(unsigned first,unsigned last) {
        auto bounds=groups[rayGroups[first]];
        for (unsigned i=first+1;i<last;++i) {
            const auto& g=groups[rayGroups[i]];
            bounds.lower={std::min(g.lower.x,bounds.lower.x),std::min(g.lower.y,bounds.lower.y),std::min(g.lower.z,bounds.lower.z)};
            bounds.upper={std::max(g.upper.x,bounds.upper.x),std::max(g.upper.y,bounds.upper.y),std::max(g.upper.z,bounds.upper.z)};
        }
        const size_t node=rayNodes.size();
        bounds.first=first;
        bounds.count=last-first <= 8 ? last-first : 0;
        rayNodes.push_back({bounds,0});
        if (!bounds.count) {
            const auto size=bounds.upper-bounds.lower;
            const unsigned axis=size.x>=size.y && size.x>=size.z ? 0 : size.y>=size.z ? 1 : 2;
            const auto center=[&](unsigned index) {
                const auto& g=groups[index];
                const auto p=g.lower+g.upper;
                return axis==0 ? p.x : axis==1 ? p.y : p.z;
            };
            const unsigned mid=first+(last-first)/2;
            std::nth_element(rayGroups.begin()+first,rayGroups.begin()+mid,rayGroups.begin()+last,
                             [&](unsigned a,unsigned b) { return center(a)<center(b); });
            AddRayNode(first,mid);
            AddRayNode(mid,last);
        }
        rayNodes[node].next=rayNodes.size();
    }
};

inline std::uint32_t Crc32(const std::uint8_t* bytes, unsigned count) {
    std::uint32_t crc = 0xffffffff;
    for (unsigned i = 0; i < count; ++i) {
        crc ^= bytes[i];
        for (unsigned bit = 0; bit < 8; ++bit)
            crc = (crc >> 1) ^ ((crc & 1) ? 0xedb88320 : 0);
    }
    return ~crc;
}

} // namespace solar_occlusion
