// Standalone x86 regression checks. No game process, files or Direct3D device required.
#include "../../third-party/split-screen/split_hud_layout.hpp"
#include "../../third-party/split-screen/split_map_tiles.hpp"
#include <array>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <random>

namespace {
using split_hud::Piece;

// Compare with direct FEng placement, including the distinct bottom/right insets.
void CheckProjections() {
    constexpr int sizes[][2] = {{640,480}, {1024,768}, {1280,720}, {1365,767}, {1920,1080},
                                {2560,1080}, {3840,2160}, {5120,1440}, {1080,1920}};
    unsigned checks = 0;
    for (const auto& size : sizes) for (int views : {2, 3, 4}) for (int layout : {0, 1}) {
        if (views > 2 && layout) continue;
        for (int slot = 0; slot < views; ++slot) {
            const auto pane = split_hud::PlayerPane(slot, views, layout);
            const float width = float(size[0]), height = float(size[1]);
            const float w = width * pane.w, h = height * pane.h;
            split_hud::Projection projection;
            projection.Prepare(width, height, pane);
            for (Piece piece : {Piece::General, Piece::RacePanel, Piece::Gauge})
            for (bool map : {false, true})
            for (float cx : {0.f, 215.f, 216.f, 320.f, 424.f, 425.f, 638.f})
            for (float cy : {0.f, 169.f, 170.f, 240.f, 310.f, 311.f, 478.f}) {
                const bool panel = piece == Piece::RacePanel, gauge = piece == Piece::Gauge;
                const int ax = panel || gauge ? 2 : map || cx < 216 ? 0 : cx > 424 ? 2 : 1;
                const int ay = gauge ? 2 : panel ? 0 : map || cy > 310 ? 2 : cy < 170 ? 0 : 1;
                const float scale = std::min(w / 640.f, h / 480.f) * .89f *
                    (panel ? std::clamp(1.f + .14f * (w / h - 4.f / 3.f), .9f, 1.05f) : 1.f);
                const float margin = std::max(0.f, race_hud_layout::SideInset(w, h) - 20.f * scale);
                const float top = std::max(0.f, race_hud_layout::standingsTop * h -
                                                   race_hud_layout::authoredStandingsTop * scale);
                const float bottom = std::max(0.f, race_hud_layout::BottomInset(h, ax == 2) - 20.f * scale);
                const float ox = ax == 0 ? margin : ax == 2 ? w-margin-640*scale : (w-640*scale)*.5f;
                const float oy = ay == 0 ? top : ay == 2 ? h-bottom-480*scale : (h-480*scale)*.5f;
                const float feX = std::min(1.f, (4.f/3.f)/(width/height));
                const float feY = std::min(1.f, (width/height)/(4.f/3.f));
                split_hud::Anchor anchor;
                for (int glyph = 0; glyph < 3; ++glyph) {
                    // Even when subsequent glyphs cross a boundary they retain their object's anchor.
                    std::array<float, 16> original{};
                    for (int i = 0; i < 4; ++i) {
                        original[4*i] = cx + (i & 1 ? 3 : -3) + 120*glyph;
                        original[4*i+1] = cy + (i & 2 ? 7 : -7) - 160*glyph;
                    }
                    auto p = original;
                    float saved[8]{};
                    anchor.Transform(projection, piece, map, p.data(), saved);
                    assert(anchor.x == ax && anchor.y == ay);
                    for (int i = 0; i < 4; ++i) {
                        assert(saved[2*i] == original[4*i] && saved[2*i+1] == original[4*i+1]);
                        assert(p[4*i] == 320 + ((width*pane.x+ox+saved[2*i]*scale)*640/width-320)/feX);
                        assert(p[4*i+1] == 240 + ((height*pane.y+oy+saved[2*i+1]*scale)*480/height-240)/feY);
                        ++checks;
                    }
                }
            }
            projection.Prepare(0, 0, pane);
            float p[16]{1, 2}, saved[8]{};
            split_hud::Anchor{}.Transform(projection, Piece::General, false, p, saved);
            assert(p[0] == 1 && p[1] == 2 && saved[0] == 1 && saved[1] == 2);
        }
    }
    std::printf("PASS %u HUD vertices, exact coordinates and object anchors\n", checks);
}

void CheckMap() {
    std::mt19937 random(539);
    for (int i = 0; i < 10000; ++i) {
        split_map::Request requested;
        std::array<short, split_map::maxRequested> expected{};
        int count = 0;
        for (int player = 0; player < 4; ++player) {
            short sectors[4];
            for (auto& id : sectors) {
                id = static_cast<short>(random() % 68 - 2);
                if (id >= 0 && id < 64 && std::find(expected.begin(), expected.begin()+count, id) == expected.begin()+count)
                    expected[count++] = id;
            }
            requested.Append(sectors);
        }
        assert(requested.count == count && std::equal(expected.begin(), expected.begin()+count, requested.ids));
        split_map::Tile tiles[split_map::slots]{};
        for (int j = 0; j < count; ++j) tiles[j] = {expected[j], &tiles[j], 99};
        split_map::Resident resident(tiles, split_map::slots, requested);
        assert(!resident.evict && resident.mask == requested.mask && resident.count == count);
        if (count > 0) {
            tiles[0].buffer = nullptr;
            split_map::Resident missing(tiles, split_map::slots, requested);
            assert(!missing.evict && missing.mask != requested.mask);
        }
        tiles[count] = {64, &tiles[count], 100};
        split_map::Resident stale(tiles, split_map::slots, requested);
        assert(stale.evict && stale.count == std::max(0, count-1));
    }
    std::puts("PASS 10000 map updates including duplicates, eviction, missing and invalid tiles");
}

// Simulate allocation, failed surface access, device loss and reset.
using HRESULT = int;
constexpr int D3DUSAGE_RENDERTARGET = 1, D3DPOOL_DEFAULT = 0, D3DTEXF_NONE = 0, D3DERR_INVALIDCALL = -1;
bool FAILED(int result) { return result < 0; }
bool SUCCEEDED(int result) { return !FAILED(result); }
struct D3DSURFACE_DESC { int Width, Height, Format; };
struct IDirect3DSurface9 {
    int references = 0;
    void Release() { assert(references == 1); --references; }
};
struct IDirect3DTexture9 {
    IDirect3DSurface9 level;
    int references = 0, queries = 0;
    bool fail = false;
    HRESULT GetSurfaceLevel(int layer, IDirect3DSurface9** out) {
        assert(layer == 0 && references == 1);
        ++queries;
        if (fail) return -1;
        *out = &level;
        ++level.references;
        return 0;
    }
    void Release() { assert(level.references == 0 && references == 1); --references; }
};
struct IDirect3DDevice9 {
    IDirect3DTexture9 texture;
    bool lost = false;
    int copies = 0;
    HRESULT CreateTexture(int w, int h, int, int, int, int, IDirect3DTexture9** out, void*) {
        assert(w == 1920 && h == 1080 && !texture.references);
        if (lost) return -1;
        *out = &texture;
        ++texture.references;
        return 0;
    }
    HRESULT StretchRect(IDirect3DSurface9*, void*, IDirect3DSurface9* surface, void*, int filter) {
        assert(surface == &texture.level && surface->references == 1 && filter == D3DTEXF_NONE);
        ++copies;
        return lost ? -1 : 0;
    }
};
#include "../../third-party/split-screen/split_capture.inc"

void CheckCapture() {
    IDirect3DDevice9 device;
    IDirect3DSurface9 source;
    D3DSURFACE_DESC desc{1920,1080,1};
    SplitCapture capture;
    for (int frame = 0; frame < 1000; ++frame) {
        capture.BeginFrame();
        assert(!capture.attempted && !capture.captured);
        assert(capture.Copy(&device, &source, desc) == 0 && capture.attempted && capture.captured);
    }
    assert(device.texture.queries == 1 && device.copies == 1000);
    device.lost = true;
    assert(FAILED(capture.Copy(&device, &source, desc)) && capture.attempted && !capture.captured);
    capture.Release();
    assert(FAILED(capture.Copy(&device, &source, desc)) && capture.attempted && !capture.captured);
    device.lost = false;
    device.texture.fail = true;
    assert(FAILED(capture.Copy(&device, &source, desc)) && !device.texture.references);
    device.texture.fail = false;
    assert(SUCCEEDED(capture.Copy(&device, &source, desc)) && capture.captured);
    capture.Release();
    capture.Release();
    assert(!device.texture.references && !device.texture.level.references);
    std::puts("PASS 1000 captures, one surface query, clean failure, retry and release");
}
} // namespace

int main() {
    CheckProjections();
    CheckMap();
    CheckCapture();
}
