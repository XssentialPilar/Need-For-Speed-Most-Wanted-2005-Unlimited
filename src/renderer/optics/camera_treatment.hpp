#pragma once

#include <algorithm>
#include <cmath>
#include <d3d9.h>

namespace camera_treatment {

enum class ColorProfile { LegacyDefault = 0, Original = 1, NeoGrave = 2, MrReal = 3 };

struct Settings {
    float panX{}, panY{}, radial{}, blur{};
    float maximumTrail{}, contrast{}, chroma{};
    float dispersion{}, nitrous{}, motionScale{};
    float elevationX{}, elevationY{0.65f}, elevationZ{};

    float world360Desaturation{};
    ColorProfile colorProfile = ColorProfile::Original;

    bool HasMotion() const { return motionScale > 0.f && (blur > 0.f || nitrous > 0.f); }
    bool Active() const { return HasMotion() || world360Desaturation > 0.f || contrast > 0.f || colorProfile == ColorProfile::MrReal || dispersion > 0.f; }
};

inline float World360Correction(bool filters, ColorProfile profile) {
    return filters && profile == ColorProfile::Original ? 0.08f : 0.f;
}

inline float NitrousExposure(float exposure, bool firing, float seconds) {
    const float target = firing ? 1.f : 0.f;
    const float response = firing ? 0.036f : 0.105f;
    const float next = target + (exposure - target) * std::exp(-seconds / response);
    return !firing && next < 0.005f ? 0.f : next;
}

inline Settings ForCamera(const D3DMATRIX* projection, const float* velocity, unsigned strength,
                          ColorProfile profile, bool aberration = false, float nitrousExposure = 0.f) {
    Settings result{};
    result.colorProfile = profile;
    if (profile == ColorProfile::NeoGrave) {
        result.contrast = 0.34f;
        result.chroma = 0.095f;
        if (projection) {
            const float right = std::hypot(projection->_11, projection->_21, projection->_31);
            const float up = std::hypot(projection->_12, projection->_22, projection->_32);
            const float forward = std::hypot(projection->_14, projection->_24, projection->_34);
            // For a camera ray, invert the projection scale along each basis vector.
            // The Z components then give elevation relative to the game's world-up axis.
            if (right > 0.001f && up > 0.001f && forward > 0.001f &&
                std::isfinite(right + up + forward)) {
                result.elevationX = projection->_31 / right * std::min(3.f, forward / right);
                result.elevationY = projection->_32 / up * std::min(3.f, forward / up);
                result.elevationZ = projection->_34 / forward;
            }
        }
    }
    if (aberration) result.dispersion = 0.0021f;
    if ((!strength && !nitrousExposure) || !projection || !velocity) return result;
    const float metersPerSecond = std::hypot(velocity[0], velocity[1], velocity[2]);
    // The engine supplies world-space camera velocity in metres per second.
    // Fade out pedestrian-speed motion and reject discontinuities on camera cuts.
    if (!(metersPerSecond > 7.f && metersPerSecond < 155.f)) return result;
    const float x = velocity[0] * projection->_11 + velocity[1] * projection->_21 + velocity[2] * projection->_31;
    const float y = velocity[0] * projection->_12 + velocity[1] * projection->_22 + velocity[2] * projection->_32;
    const float z = velocity[0] * projection->_14 + velocity[1] * projection->_24 + velocity[2] * projection->_34;
    if (!std::isfinite(x + y + z) || std::max({std::abs(x), std::abs(y), std::abs(z)}) > 700.f) return result;

    const float normalized = std::clamp((metersPerSecond - 13.f) / 60.f, 0.f, 1.f);
    const float intensity = std::min(strength, 200u) * 0.01f;
    const float boostSpeed = std::clamp((metersPerSecond - 7.f) / 36.f, 0.f, 1.f);
    result.nitrous = nitrousExposure * boostSpeed * (2.f - boostSpeed);
    // Fixed exposure in seconds and approximate reference distance in metres.
    // Scale from velocity, so refresh rate and missed frames cannot lengthen a trail.
    const float exposureOverDistance = 0.011f / 12.f;
    result.panX = -0.5f * x * exposureOverDistance;
    result.panY = 0.5f * y * exposureOverDistance;
    result.radial = z * exposureOverDistance;
    const float speedBlur = normalized * normalized * (3.f - 2.f * normalized);
    result.blur = strength ? speedBlur : 0.f;
    result.maximumTrail = std::min(0.040f, 0.025f * intensity);
    result.motionScale = intensity;
    return result;
}

} // namespace camera_treatment
