#pragma once

#include "../movies/movie_d3d.hpp"
#include "ambient_occlusion_camera.hpp"
#include <array>
#include <memory>
#include "../../../third-party/ambient-occlusion/cacao/ffx_cacao.h"
#include "../../../third-party/ambient-occlusion/cacao/ffx_cacao_defines.h"

#define GFSDK_SSAO_DYNAMIC_LOAD_LIBRARY 1
#include "../../../third-party/ambient-occlusion/hbao/GFSDK_SSAO.h"
#undef GFSDK_SSAO_DYNAMIC_LOAD_LIBRARY

namespace ambient_occlusion {

using movie_pass::Com;
#include "ambient_occlusion_cacao_shaders.inc"

inline GFSDK_SSAO_Parameters HbaoSettings() {
    GFSDK_SSAO_Parameters settings{};
    settings.Radius = tuning[unsigned(Method::HBAOPlus)].radius;
    settings.Bias = 0.115f;
    settings.SmallScaleAO = 1.22f;
    settings.LargeScaleAO = 0.94f;
    settings.PowerExponent = 1.52f;
    settings.DepthStorage = GFSDK_SSAO_FP32_VIEW_DEPTHS;
    settings.Blur.Radius = GFSDK_SSAO_BLUR_RADIUS_2;
    return settings;
}

inline FFX_CACAO_Settings CacaoSettings() {
    auto settings = FFX_CACAO_DEFAULT_SETTINGS;
    settings.radius = tuning[unsigned(Method::CACAO)].radius;
    settings.shadowMultiplier = 0.86f;
    settings.shadowPower = 1.32f;
    settings.detailShadowStrength = 0.58f;
    settings.fadeOutFrom = 72.f;
    settings.fadeOutTo = 135.f;
    settings.qualityLevel = FFX_CACAO_QUALITY_MEDIUM;
    settings.generateNormals = FFX_CACAO_TRUE;
    settings.blurPassCount = 0;
    return settings;
}

} // namespace ambient_occlusion
