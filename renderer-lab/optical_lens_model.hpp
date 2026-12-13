#pragma once

#include <algorithm>
#include <array>
#include <cmath>

namespace optical_effects {

constexpr unsigned maxLightSources = 12;
constexpr unsigned reflectionPaths = 3;

enum class EmitterProfile { Point, Sun, Headlamp, Signal, Beacon, Fixture, Bulb, Reflected };

struct LightSource {
    float x, y, strength, radius;
    float red, green, blue, profile;
    float halfAxisX = 0.f, halfAxisY = 0.f, motionX = 0.f, motionY = 0.f;
    float elevation = 0.f, coverage = 1.f, nativeSunCoverage = 0.f, fixtureReflection = 0.f;
};

struct CameraProjection {
    float tangentX = 0.f, tangentY = 0.f;
};

struct LensReflection {
    float x, y, radius, squeeze;
    float energy, dispersion, pupilClip, motionScale;
};

struct ReflectionSample {
    float travel, radius, energy, dispersion, pupilClip;
};

// Angular response of the virtual lens. Each row follows one pair of
// reflecting surfaces, from the optical axis to grazing incidence.
inline constexpr std::array<float, 5> fieldTangents{0.f, 0.23f, 0.47f, 0.75f, 1.12f};
inline constexpr ReflectionSample lensCurves[reflectionPaths][fieldTangents.size()]{
    {{0.32f, 0.052f, 0.140f, 0.11f, 0.00f}, {0.31f, 0.056f, 0.165f, 0.13f, 0.08f},
     {0.28f, 0.060f, 0.184f, 0.16f, 0.19f}, {0.23f, 0.066f, 0.136f, 0.22f, 0.31f},
     {0.18f, 0.069f, 0.056f, 0.27f, 0.54f}},
    {{1.64f, 0.067f, 0.136f, 0.10f, 0.00f}, {1.70f, 0.074f, 0.204f, 0.13f, 0.06f},
     {1.77f, 0.081f, 0.213f, 0.20f, 0.18f}, {1.82f, 0.088f, 0.153f, 0.25f, 0.32f},
     {1.86f, 0.094f, 0.048f, 0.30f, 0.54f}},
    {{1.36f, 0.019f, 0.074f, 0.04f, 0.00f}, {1.43f, 0.022f, 0.135f, 0.06f, 0.03f},
     {1.49f, 0.026f, 0.167f, 0.09f, 0.10f}, {1.55f, 0.030f, 0.125f, 0.13f, 0.22f},
     {1.64f, 0.035f, 0.045f, 0.17f, 0.44f}},
};

inline void PrepareLensReflections(const LightSource& source, float aspect, CameraProjection projection,
                                   LensReflection (&output)[reflectionPaths]) {
    const bool sun = source.profile == float(EmitterProfile::Sun);
    const bool headlamp = source.profile == float(EmitterProfile::Headlamp);
    const bool tube = source.profile == float(EmitterProfile::Fixture);
    const bool beacon = source.profile == float(EmitterProfile::Beacon);
    const bool reflected = source.profile == float(EmitterProfile::Reflected);
    if (!sun && !headlamp && !tube && !beacon && !reflected && source.profile != float(EmitterProfile::Bulb)) return;

    const float inwardX = (0.5f - source.x) * aspect;
    const float inwardY = 0.5f - source.y;
    const float distance = std::hypot(inwardX, inwardY);
    const float tangentX = projection.tangentX > 0.f ? projection.tangentX : 0.48f * aspect;
    const float tangentY = projection.tangentY > 0.f ? projection.tangentY : 0.48f;
    const float field = std::hypot((1.f - 2.f * source.x) * tangentX, (1.f - 2.f * source.y) * tangentY);
    const auto upper = std::clamp<std::size_t>(
        std::upper_bound(fieldTangents.begin(), fieldTangents.end(), field) - fieldTangents.begin(),
        1, fieldTangents.size() - 1);
    const auto lower = upper - 1;
    const float blend = std::clamp((field - fieldTangents[lower]) / (fieldTangents[upper] - fieldTangents[lower]), 0.f, 1.f);
    const auto mix = [blend](float a, float b) { return a + (b - a) * blend; };

    const float separation = std::clamp((distance - 0.012f) / 0.16f, 0.f, 1.f);
    const float strength = sun ? 1.f : headlamp ? 0.86f : tube ? source.fixtureReflection * 0.60f :
                           beacon ? 0.69f : reflected ? 0.33f : 0.78f;
    const float radiusScale = sun ? 1.f : source.radius * (tube ? 16.f : 19.f);
    const float maxTravel = headlamp ? 0.140f : tube ? 0.080f : reflected ? 0.054f : 0.089f;

    for (unsigned path = 0; path < reflectionPaths; ++path) {
        const auto& a = lensCurves[path][lower];
        const auto& b = lensCurves[path][upper];
        float travel = mix(a.travel, b.travel);
        if (!sun)
            travel = std::min(travel * (headlamp ? 0.21f : 0.16f), maxTravel / std::max(distance, 0.001f));
        const float clip = mix(a.pupilClip, b.pupilClip);
        const float energy = mix(a.energy, b.energy) * strength * separation;
        output[path] = {inwardX * travel, inwardY * travel,
                        mix(a.radius, b.radius) * radiusScale, 1.f + clip * 0.17f,
                        energy, mix(a.dispersion, b.dispersion), clip, 1.f - travel};
    }
}

} // namespace optical_effects
