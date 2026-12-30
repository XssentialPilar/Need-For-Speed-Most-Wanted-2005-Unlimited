#pragma once

#include "../../src/ui/nfs_race_hud_layout.hpp"

namespace split_hud {

struct Pane { float x, y, w, h; };

constexpr Pane PlayerPane(int slot, int views, int layout) {
    if (views == 3 && slot == 2) return {0, .5f, 1, .5f};
    if (views >= 3) return {(slot & 1) * .5f, (slot >> 1) * .5f, .5f, .5f};
    if (layout == 1) return {slot * .5f, 0, .5f, 1};
    return {0, slot * .5f, 1, .5f};
}

enum class Piece { General, RacePanel, Speedbreaker, Pursuit, Gauge };

// FEng submits one quad per glyph, image or mask in its 640 x 480 space.
// Resolve the two scales and all edge offsets once per player package. Keep
// the native operation order in the vertex calculations to avoid pixel drift.
struct Projection {
    struct Placement {
        float scale;
        float x[3], y[2][3];
    };
    Placement regular, panel;
    float width, height, feX, feY;

    void Prepare(float outputWidth, float outputHeight, Pane pane) {
        width = outputWidth;
        height = outputHeight;
        if (!(width > 0 && height > 0)) return;
        const float w = width * pane.w, h = height * pane.h;
        const float left = width * pane.x, top = height * pane.y;
        const float aspect = width / height;
        feX = std::min(1.0f, (4.0f/3.0f) / aspect);
        feY = std::min(1.0f, aspect / (4.0f/3.0f));
        const auto place = [&](Placement& placement, float scale) {
            const float margin = std::max(0.f, race_hud_layout::SideInset(w, h) - 20.f * scale);
            const float topMargin = std::max(0.f, race_hud_layout::standingsTop * h -
                                                   race_hud_layout::authoredStandingsTop * scale);
            placement.scale = scale;
            placement.x[0] = left + margin;
            placement.x[1] = left + (w - 640*scale)*.5f;
            placement.x[2] = left + (w - margin - 640*scale);
            for (int right = 0; right < 2; ++right) {
                const float bottom = std::max(0.f, race_hud_layout::BottomInset(h, right != 0) - 20.f * scale);
                placement.y[right][0] = top + topMargin;
                placement.y[right][1] = top + (h - 480*scale)*.5f;
                placement.y[right][2] = top + (h - bottom - 480*scale);
            }
        };
        const float hudScale = std::min(w / 640.f, h / 480.f) * .89f;
        place(regular, hudScale);
        place(panel, hudScale * std::clamp(1.0f + .14f * (w / h - 4.f / 3.f), .90f, 1.05f));
    }
};

// Resolve the anchor from the first quad of an object, then reuse it for
// every remaining quad. Rotating gauges share the fixed bottom-right anchor.
struct Anchor {
    int x = -1, y = -1;

    void Transform(const Projection& projection, Piece piece, bool mapTile,
                   float* __restrict p, float* __restrict save) {
        if (!(projection.width > 0 && projection.height > 0)) {
            for (int v = 0; v < 4; ++v) { save[v*2] = p[v*4]; save[v*2+1] = p[v*4+1]; }
            return;
        }
        const bool racePanel = piece == Piece::RacePanel;
        if (x < 0) {
            if (piece == Piece::Gauge) { x = 2; y = 2; }
            else if (racePanel) { x = 2; y = 0; }
            else if (mapTile) { x = 0; y = 2; }
            else {
                const float centerX = (p[0] + p[4] + p[8] + p[12]) * .25f;
                const float centerY = (p[1] + p[5] + p[9] + p[13]) * .25f;
                x = centerX < 216 ? 0 : centerX > 424 ? 2 : 1;
                y = centerY > 310 ? 2 : centerY < 170 ? 0 : 1;
            }
        }
        const auto& placement = racePanel ? projection.panel : projection.regular;
        const float offsetX = placement.x[x], offsetY = placement.y[x == 2][y];
        const float width = projection.width, height = projection.height;
        const float feX = projection.feX, feY = projection.feY, scale = placement.scale;
        for (int v = 0; v < 4; ++v) {
            auto& px = p[v*4];
            auto& py = p[v*4+1];
            save[v*2] = px; save[v*2+1] = py;
            px = 320 + ((offsetX + px*scale) * 640 / width - 320) / feX;
            py = 240 + ((offsetY + py*scale) * 480 / height - 240) / feY;
        }
    }
};

} // namespace split_hud
