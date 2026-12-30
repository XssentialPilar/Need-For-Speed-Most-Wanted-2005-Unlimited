#pragma once

namespace ambient_occlusion {

enum class Method { Off = 0, SSAO = 1, GTAO = 2, HBAOPlus = 3, CACAO = 4, Horizon = 5, Adaptive = 6, Count };

inline constexpr Method ForD3D12(Method method) {
    return method == Method::Horizon ? Method::HBAOPlus :
           method == Method::Adaptive ? Method::CACAO : method;
}

struct Tuning {
    float radius;
    float gain;
};

inline constexpr Tuning tuning[]{
    {0.f, 0.f}, {2.30f, 1.06f}, {2.75f, 1.22f}, {2.05f, 1.06f}, {2.15f, 1.04f},
    {2.05f, 1.06f}, {2.15f, 1.04f}
};
static_assert(sizeof(tuning) / sizeof(tuning[0]) == unsigned(Method::Count));

struct Camera {
    float tangentX, tangentY, depthScale, depthOffset;
};

} // namespace ambient_occlusion
