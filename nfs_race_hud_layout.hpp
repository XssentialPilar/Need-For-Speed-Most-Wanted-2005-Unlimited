#pragma once

#include <algorithm>

namespace race_hud_layout {

constexpr float standingsTop = 0.093f;
constexpr float mirrorTop = 0.083f;
constexpr float authoredStandingsTop = 28.f;
constexpr float authoredMirrorTop = 19.f;

constexpr float SideInset(float width, float height) {
    return 0.05f * std::min(width, height * (16.f / 9.f));
}

constexpr float BottomInset(float height, bool right) {
    return height * (right ? 0.075f : 0.09f);
}

} // namespace race_hud_layout
