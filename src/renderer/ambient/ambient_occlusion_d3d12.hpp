#pragma once

#include "../scene/scene_hud_d3d12.hpp"
#include "ambient_occlusion_commands12.hpp"

namespace ambient_occlusion {

// Adapter for cameras that still belong to the original PC scene renderer.
class Pass12 {
public:
    explicit Pass12(ID3D12Device* device, ID3D12CommandQueue* queue = nullptr)
        : submission(device, queue), commands(device, submission.Queue()) {}
    ~Pass12() { submission.Drain(); }
    ID3D12Device* Device() const { return submission.Device(); }

    bool Draw(scene_hud::Interop* interop, IDirect3DSurface9* color, const D3DSURFACE_DESC& legacy,
              IDirect3DSurface9* depth, const D3DVIEWPORT9& view, const Camera& camera, Method method,
              float strength, bool& executed) {
        if (!depth || !color || method == Method::Off || unsigned(method) >= unsigned(Method::Count) ||
            strength <= 0.f || view.MinZ != 0.f || view.MaxZ != 1.f) return false;
        scene_hud::TargetLease source(interop, depth, submission.Queue());
        const auto desc = source.resource->GetDesc();
        const RenderRegion area{view.X, view.Y, view.Width, view.Height};
        if (!Commands12::SupportsDepth(desc, area)) return false;
        const auto state = Commands12::InputState(desc);
        return submission.DrawSurface(interop, color, legacy,
            [&](unsigned slot, ID3D12GraphicsCommandList* list, DXGI_FORMAT format, DXGI_SAMPLE_DESC samples,
                D3D12_CPU_DESCRIPTOR_HANDLE target, ID3D12Resource*) {
                commands.Record(slot, list, source.resource.Get(), state, format, samples, target, area,
                                camera, method, strength);
            }, nullptr, &executed, 0, &source, state);
    }

private:
    scene_hud::NativeHudPass submission;
    Commands12 commands;
};

} // namespace ambient_occlusion
