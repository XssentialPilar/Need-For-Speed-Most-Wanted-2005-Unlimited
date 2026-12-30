#pragma once

#include "scene_shadow_state.hpp"
#include "../presentation/shared_device11.hpp"
#include <deque>

namespace scene_shadow {
#include "scene_shadow_shaders.inc"
#include "scene_shadow_layers_d3d.inc"

inline constexpr GUID CachedGeometry11{0x08176cc3,0x22ba,0x474f,{0xb6,0xcb,0xe4,0x06,0x90,0x33,0x81,0xac}};

struct ShadowHandle {
    HANDLE value{};
    ~ShadowHandle() { if (value) CloseHandle(value); }
};

class Draw11 {
    struct Geometry {
        Com<ID3D11Buffer> buffer;
        UINT vertexBytes{}, indices{};
    };
    struct Frame {
        Com<ID3D12Resource> ownerColor, ownerDepth;
        Com<ID3D11RenderTargetView> color, packed;
        Com<ID3D11DepthStencilView> depth;
        Com<ID3D11ShaderResourceView> depthView;
        DXGI_FORMAT format = DXGI_FORMAT_UNKNOWN;
    };
public:
    Draw11(ID3D12Device* owner, ID3D12Fence* fence) : owner(owner) {
        movie_pass::CreatePeer11(owner, device, context);
        ShadowHandle handle;
        Require(owner->CreateSharedHandle(fence, nullptr, GENERIC_ALL, nullptr, &handle.value), "Export shadow timeline to D3D11");
        Require(device->OpenSharedFence(handle.value, __uuidof(ID3D11Fence), timeline.AsVoid()), "Import shadow timeline in D3D11");
        Require(device->CreateVertexShader(ShadowVertex, sizeof ShadowVertex, nullptr, vertices.Put()), "Create D3D11 shadow vertex shader");
        Require(device->CreatePixelShader(ShadowPixel, sizeof ShadowPixel, nullptr, depthColor.Put()), "Create D3D11 shadow pixel shader");
        Require(device->CreatePixelShader(ShadowMarker, sizeof ShadowMarker, nullptr, markColor.Put()), "Create D3D11 shadow marker");
        Require(device->CreateVertexShader(ShadowLayerVertex, sizeof ShadowLayerVertex, nullptr, packVertices.Put()),
                "Create D3D11 depth transfer vertex shader");
        Require(device->CreatePixelShader(ShadowPackDepth, sizeof ShadowPackDepth, nullptr, packDepth.Put()),
                "Create D3D11 depth transfer pixel shader");
        const D3D11_INPUT_ELEMENT_DESC position{"POSITION",0,DXGI_FORMAT_R32G32B32_FLOAT,0,0,D3D11_INPUT_PER_VERTEX_DATA,0};
        Require(device->CreateInputLayout(&position, 1, ShadowVertex, sizeof ShadowVertex, layout.Put()), "Create D3D11 shadow input");
        D3D11_BUFFER_DESC desc{};
        desc.ByteWidth = 80;
        desc.Usage = D3D11_USAGE_DYNAMIC;
        desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        Require(device->CreateBuffer(&desc, nullptr, transforms.Put()), "Allocate D3D11 shadow constants");
        D3D11_RASTERIZER_DESC raster{};
        raster.FillMode = D3D11_FILL_SOLID;
        raster.CullMode = D3D11_CULL_NONE;
        raster.DepthClipEnable = TRUE;
        Require(device->CreateRasterizerState(&raster, packRaster.Put()), "Create D3D11 depth transfer rasterizer");
        D3D11_DEPTH_STENCIL_DESC test{};
        test.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
        test.DepthFunc = D3D11_COMPARISON_ALWAYS;
        Require(device->CreateDepthStencilState(&test, packTest.Put()), "Create D3D11 depth transfer state");
    }

    void Draw(unsigned slot, ID3D12Resource* color, ID3D12Resource* packed, DXGI_FORMAT format,
              const State& state, const std::vector<Mesh>& meshes, UINT64 signal) {
        auto& frame = frames[slot];
        Prepare(frame, color, packed, format);
        PrepareState(state, format);
        batch.clear();
        for (const auto& mesh : meshes) LoadMesh(mesh, batch.emplace_back());
        D3D11_MAPPED_SUBRESOURCE map{};
        Require(context->Map(transforms.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &map), "Map D3D11 shadow transform");
        std::memcpy(map.pData, state.constants, sizeof state.constants);
        context->Unmap(transforms.Get(), 0);

        const float transparent[4]{};
        context->ClearRenderTargetView(frame.color.Get(), transparent);
        context->ClearDepthStencilView(frame.depth.Get(), D3D11_CLEAR_DEPTH, 1.f, 0);
        auto* target = frame.color.Get();
        context->OMSetRenderTargets(1, &target, frame.depth.Get());
        context->OMSetDepthStencilState(shadowTest.Get(), 0);
        context->RSSetState(shadowRaster.Get());
        const auto& v = state.viewport;
        const D3D11_VIEWPORT vp{float(v.X), float(v.Y), float(v.Width), float(v.Height), v.MinZ, v.MaxZ};
        context->RSSetViewports(1, &vp);
        context->RSSetScissorRects(1, &state.clip);
        context->IASetInputLayout(layout.Get());
        context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        context->VSSetShader(vertices.Get(), nullptr, 0);
        auto* cb = transforms.Get();
        context->VSSetConstantBuffers(0, 1, &cb);
        context->PSSetShader(state.marker ? markColor.Get() : depthColor.Get(), nullptr, 0);
        for (const auto& mesh : batch) {
            const UINT stride = 12, offset = 0;
            auto* buffer = mesh.buffer.Get();
            context->IASetVertexBuffers(0, 1, &buffer, &stride, &offset);
            context->IASetIndexBuffer(buffer, DXGI_FORMAT_R16_UINT, mesh.vertexBytes);
            context->DrawIndexed(mesh.indices, 0, 0);
        }
        auto* out = frame.packed.Get();
        context->OMSetRenderTargets(1, &out, nullptr);
        context->OMSetDepthStencilState(packTest.Get(), 0);
        const auto extent = color->GetDesc();
        const D3D11_VIEWPORT full{0, 0, float(extent.Width), float(extent.Height), 0, 1};
        context->RSSetViewports(1, &full);
        context->RSSetState(packRaster.Get());
        context->IASetInputLayout(nullptr);
        context->VSSetShader(packVertices.Get(), nullptr, 0);
        context->PSSetShader(packDepth.Get(), nullptr, 0);
        auto* read = frame.depthView.Get();
        context->PSSetShaderResources(0, 1, &read);
        context->Draw(3, 0);
        read = nullptr;
        context->PSSetShaderResources(0, 1, &read);
        context->OMSetRenderTargets(0, nullptr, nullptr);
        Require(context->Signal(timeline.Get(), signal), "Signal native D3D11 shadow layer");
        context->Flush();
    }

private:
    void Prepare(Frame& frame, ID3D12Resource* color, ID3D12Resource* packed, DXGI_FORMAT format) {
        if (frame.ownerColor.Get() == color && frame.ownerDepth.Get() == packed && frame.format == format) return;
        OpenTarget(color, frame.color);
        OpenTarget(packed, frame.packed);
        const bool shortDepth = format == DXGI_FORMAT_D16_UNORM;
        const auto extent = color->GetDesc();
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width = UINT(extent.Width);
        desc.Height = extent.Height;
        desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
        desc.Format = shortDepth ? DXGI_FORMAT_R16_TYPELESS : DXGI_FORMAT_R24G8_TYPELESS;
        desc.BindFlags = D3D11_BIND_DEPTH_STENCIL | D3D11_BIND_SHADER_RESOURCE;
        Com<ID3D11Texture2D> depth;
        Require(device->CreateTexture2D(&desc, nullptr, depth.Put()), "Allocate D3D11 shadow depth");
        D3D11_DEPTH_STENCIL_VIEW_DESC depthView{};
        depthView.Format = format;
        depthView.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D;
        Require(device->CreateDepthStencilView(depth.Get(), &depthView, frame.depth.Put()), "Create D3D11 shadow depth attachment");
        D3D11_SHADER_RESOURCE_VIEW_DESC read{};
        read.Format = shortDepth ? DXGI_FORMAT_R16_UNORM : DXGI_FORMAT_R24_UNORM_X8_TYPELESS;
        read.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
        read.Texture2D.MipLevels = 1;
        Require(device->CreateShaderResourceView(depth.Get(), &read, frame.depthView.Put()), "Read D3D11 shadow depth");
        Com<ID3D12Resource> keepColor(color), keepPacked(packed);
        frame.ownerColor.Swap(keepColor);
        frame.ownerDepth.Swap(keepPacked);
        frame.format = format;
    }

    void OpenTarget(ID3D12Resource* resource, Com<ID3D11RenderTargetView>& target) {
        ShadowHandle handle;
        Require(owner->CreateSharedHandle(resource, nullptr, GENERIC_ALL, nullptr, &handle.value), "Export D3D11 shadow target");
        Com<ID3D11Texture2D> texture;
        Require(device->OpenSharedResource1(handle.value, __uuidof(ID3D11Texture2D), texture.AsVoid()), "Open D3D11 shadow target");
        Require(device->CreateRenderTargetView(texture.Get(), nullptr, target.Put()), "Create D3D11 shadow render target");
    }

    void LoadMesh(const Mesh& mesh, Geometry& entry) {
        const auto size = SizeMesh(mesh);
        entry.vertexBytes = size.vertices;
        entry.indices = mesh.indexCount;
        DWORD length = sizeof(ID3D11Buffer*);
        if (SUCCEEDED(mesh.vertices->GetPrivateData(CachedGeometry11, entry.buffer.Put(), &length)) && entry.buffer.Get()) {
            D3D11_BUFFER_DESC desc{};
            Com<ID3D11Device> cachedDevice;
            entry.buffer->GetDevice(cachedDevice.Put());
            entry.buffer->GetDesc(&desc);
            if (cachedDevice.Get() == device.Get() && desc.ByteWidth == size.Total()) return;
        }
        upload.resize(size.Total());
        EngineGeometry::Upload(mesh, size, upload.data());
        D3D11_BUFFER_DESC desc{};
        desc.ByteWidth = size.Total();
        desc.Usage = D3D11_USAGE_IMMUTABLE;
        desc.BindFlags = D3D11_BIND_VERTEX_BUFFER | D3D11_BIND_INDEX_BUFFER;
        const D3D11_SUBRESOURCE_DATA contents{upload.data(), 0, 0};
        Require(device->CreateBuffer(&desc, &contents, entry.buffer.Put()), "Upload static D3D11 shadow mesh");
        mesh.vertices->SetPrivateData(CachedGeometry11, entry.buffer.Get(), sizeof(IUnknown*), D3DSPD_IUNKNOWN);
    }

    void PrepareState(const State& state, DXGI_FORMAT format) {
        const auto bias = IntegerDepthBias(state, format);
        if (!shadowRaster.Get() || bias != oldBias || state.slopeBias != oldSlope) {
            D3D11_RASTERIZER_DESC desc{};
            desc.FillMode = D3D11_FILL_SOLID;
            desc.CullMode = D3D11_CULL_NONE;
            desc.DepthClipEnable = desc.ScissorEnable = TRUE;
            desc.DepthBias = bias;
            desc.SlopeScaledDepthBias = state.slopeBias;
            Require(device->CreateRasterizerState(&desc, shadowRaster.Put()), "Create D3D11 shadow rasterizer");
            oldBias = bias;
            oldSlope = state.slopeBias;
        }
        if (!shadowTest.Get() || state.compare != oldCompare) {
            D3D11_DEPTH_STENCIL_DESC desc{};
            desc.DepthEnable = TRUE;
            desc.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL;
            desc.DepthFunc = D3D11_COMPARISON_FUNC(state.compare);
            Require(device->CreateDepthStencilState(&desc, shadowTest.Put()), "Create D3D11 shadow depth state");
            oldCompare = state.compare;
        }
    }

    ID3D12Device* owner;
    Com<ID3D11Device5> device;
    Com<ID3D11DeviceContext4> context;
    Com<ID3D11Fence> timeline;
    Com<ID3D11VertexShader> vertices, packVertices;
    Com<ID3D11PixelShader> depthColor, markColor, packDepth;
    Com<ID3D11InputLayout> layout;
    Com<ID3D11Buffer> transforms;
    Com<ID3D11RasterizerState> shadowRaster, packRaster;
    Com<ID3D11DepthStencilState> shadowTest, packTest;
    std::array<Frame, 3> frames;
    std::deque<Geometry> batch;
    std::vector<BYTE> upload;
    D3D12_COMPARISON_FUNC oldCompare{};
    INT oldBias{};
    float oldSlope{};
};
} // namespace scene_shadow
