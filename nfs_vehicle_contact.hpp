#pragma once
#include "renderer-lab/vehicle_contact_shader.inc"

namespace {

struct ContactVertex {
    float x, y, z;
    DWORD color;
    float u, v;
};
static_assert(sizeof(ContactVertex) == 24);

struct GroundSample {
    float x, y, height, separation;
};
struct VehicleContactGrid {
    std::array<GroundSample, 16> points{};
    unsigned count = 0;
};
thread_local VehicleContactGrid vehicleContactGrid;

constexpr DWORD contactVertexTag = 0x000033d5;
constexpr float contactRange = 1.4f;
IDirect3DPixelShader9* vehicleContactShader = nullptr;
IDirect3DDevice9* vehicleContactShaderDevice = nullptr;

void ReleaseVehicleContactShader() {
    if (vehicleContactShader) vehicleContactShader->Release();
    vehicleContactShader = nullptr;
    vehicleContactShaderDevice = nullptr;
}

void __cdecl BeginVehicleContactProjection(void* output, const void* matrix, const void* point) {
    vehicleContactGrid.count = 0;
    GameFunction<void (__cdecl*)(void*, const void*, const void*)>(0x2bd940)(output, matrix, point);
}

float __fastcall SampleVehicleGround(void* collision, void*, const float* world) {
    const float ground = GameFunction<float (__thiscall*)(void*, const float*)>(0x368200)(collision, world);
    auto& grid = vehicleContactGrid;
    if (grid.count < grid.points.size()) {
        // The collision query's axes are (-Y, Z, X), while the decal uses (X,Y,Z).
        grid.points[grid.count++] = {world[2], -world[0], ground, world[1] - ground};
    }
    return ground;
}

int __cdecl QueueVehicleContact(void* view) {
    constexpr unsigned stripVertices = 8;
    const auto& grid = vehicleContactGrid;
    auto* packet = GameValue<std::uint8_t*>(0x582ac4);
    if (packet && GameValue<unsigned>(0x582ad0) == stripVertices && grid.count == grid.points.size()) {
        auto* vertices = reinterpret_cast<ContactVertex*>(packet + sizeof(DWORD));
        for (unsigned i = 0; i < stripVertices; ++i) {
            auto& vertex = vertices[i];
            const auto fit = std::find_if(grid.points.begin(), grid.points.end(), [&](const auto& point) {
                return std::abs(point.x - vertex.x) < 0.002f && std::abs(point.y - vertex.y) < 0.002f;
            });
            // A rejected terrain hit can leave the engine's fallback height.
            // At those vertices taper contact away while retaining the stock mesh.
            const float separation = fit != grid.points.end() && std::isfinite(fit->separation) &&
                std::abs(fit->height - vertex.z) < 0.12f ? fit->separation : contactRange;
            const auto encoded = static_cast<DWORD>(std::clamp(separation / contactRange, 0.0f, 1.0f) * 255.0f + 0.5f);
            vertex.color = (vertex.color & 0xff000000) | (encoded << 16) | contactVertexTag;
        }
    }
    return GameFunction<int (__cdecl*)(void*)>(0x2cf930)(view);
}

HRESULT WINAPI DrawVehicleContact(IDirect3DDevice9* device, D3DPRIMITIVETYPE topology, UINT primitives,
                                  const void* source, UINT stride) {
    if (!source || device != trackedDevice || topology != D3DPT_TRIANGLESTRIP || primitives != 6 ||
        stride != sizeof(ContactVertex))
        return device->DrawPrimitiveUP(topology, primitives, source, stride);
    const auto* vertices = static_cast<const ContactVertex*>(source);
    if (!std::all_of(vertices, vertices + 8, [](const auto& vertex) {
        return (vertex.color & 0xffff) == contactVertexTag;
    })) return device->DrawPrimitiveUP(topology, primitives, source, stride);

    const int quality = std::clamp(GameValue<int>(shadowSetting), 0, 4);
    if (!quality) {
        // DrawPrimitiveUP clears stream zero after submission.
        device->SetStreamSource(0, nullptr, 0, 0);
        static bool reportedOff = false;
        if (!reportedOff) {
            reportedOff = true;
            if (LogFile log; log.file) std::fputs("Vehicle contact shadow: disabled by shadow setting\n", log.file);
        }
        return D3D_OK;
    }
    if (vehicleContactShaderDevice != device) {
        ReleaseVehicleContactShader();
        vehicleContactShaderDevice = device;
        device->CreatePixelShader(VehicleContactPixelCode, &vehicleContactShader);
    }
    if (vehicleContactShader) {
        constexpr float profiles[4][4]{
            {0.30f, 0.15f, 0, 0}, {0.28f, 0.125f, 0, 0},
            {0.26f, 0.10f, 0, 0}, {0.245f, 0.085f, 0, 0},
        };
        movie_pass::Com<IDirect3DPixelShader9> previous;
        float previousProfile[4]{};
        if (SUCCEEDED(device->GetPixelShader(previous.Put())) &&
            SUCCEEDED(device->GetPixelShaderConstantF(1, previousProfile, 1)) &&
            SUCCEEDED(device->SetPixelShader(vehicleContactShader))) {
            if (SUCCEEDED(device->SetPixelShaderConstantF(1, profiles[quality - 1], 1))) {
                const HRESULT result = device->DrawPrimitiveUP(topology, primitives, source, stride);
                device->SetPixelShader(previous.Get());
                device->SetPixelShaderConstantF(1, previousProfile, 1);
                static unsigned reported = 0;
                const auto bit = 1u << quality;
                if (SUCCEEDED(result) && !(reported & bit)) {
                    reported |= bit;
                    if (LogFile log; log.file) std::fprintf(log.file,
                        "Vehicle contact shadow: live terrain projection, quality=%d\n", quality);
                }
                return result;
            }
            device->SetPixelShader(previous.Get());
        }
    }

    // Match the native vertex colour when the game device rejects the shader.
    std::array<ContactVertex, 8> fallback;
    std::copy_n(vertices, fallback.size(), fallback.begin());
    for (auto& vertex : fallback) vertex.color = (vertex.color & 0xff000000) | 0x00808080;
    return device->DrawPrimitiveUP(topology, primitives, fallback.data(), stride);
}

bool InstallVehicleContactPass() {
    struct Site { std::uintptr_t offset; std::array<BYTE, 6> before; std::uintptr_t handler; unsigned bytes; };
    const Site sites[]{
        {0x34434f, {0xe8,0xec,0x95,0xf7,0xff}, reinterpret_cast<std::uintptr_t>(&BeginVehicleContactProjection), 5},
        {0x3443c0, {0xe8,0x3b,0x3e,0x02,0x00}, reinterpret_cast<std::uintptr_t>(&SampleVehicleGround), 5},
        {0x34457c, {0xe8,0xaf,0xb3,0xf8,0xff}, reinterpret_cast<std::uintptr_t>(&QueueVehicleContact), 5},
        {0x2e0675, {0xff,0x91,0x4c,0x01,0x00,0x00}, reinterpret_cast<std::uintptr_t>(&DrawVehicleContact), 6},
    };
    for (const auto& site : sites)
        if (!MatchGameBytes(site.offset, site.before.data(), site.bytes)) return false;
    for (unsigned i = 0; i < std::size(sites); ++i) {
        const auto& site = sites[i];
        BYTE call[]{0xe8,0,0,0,0,0x90};
        const auto relative = static_cast<DWORD>(site.handler - reinterpret_cast<std::uintptr_t>(engine) - site.offset - 5);
        std::memcpy(call + 1, &relative, sizeof(relative));
        if (WriteGameBytes(site.offset, call, site.bytes)) continue;
        for (unsigned restored = 0; restored <= i; ++restored)
            WriteGameBytes(sites[restored].offset, sites[restored].before.data(), sites[restored].bytes);
        return false;
    }
    return true;
}
} // namespace

