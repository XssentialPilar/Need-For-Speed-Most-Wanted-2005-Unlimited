#pragma once

#include "ambient_occlusion_effects11.hpp"
#include <memory>

namespace ambient_occlusion {

#include "ambient_occlusion_interop_shaders.inc"

class SharedDepthEffects : public SharedEffect {
    struct BridgeImage {
        Com<IDirect3DTexture9> legacy;
        Com<IDirect3DSurface9> target, systemMemory;
        Com<ID3D11Texture2D> shared;
        Com<ID3D11ShaderResourceView> read;
        Com<ID3D11RenderTargetView> write;

        void Open(IDirect3DDevice9* owner, ID3D11Device* peer, UINT width, UINT height) {
            using movie_pass::Require;
            HANDLE handle = nullptr;
            Require(owner->CreateTexture(width, height, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A16B16G16R16F,
                                         D3DPOOL_DEFAULT, legacy.Put(), &handle), "Share AO surface from Direct3D 9");
            if (!handle) throw std::runtime_error("The Direct3D 9 device did not export an AO surface handle");
            Require(legacy->GetSurfaceLevel(0, target.Put()), "Get AO bridge render target");
            Require(peer->OpenSharedResource(handle, __uuidof(ID3D11Texture2D), shared.AsVoid()), "Open shared AO target in Direct3D 11");
            Require(peer->CreateShaderResourceView(shared.Get(), nullptr, read.Put()), "Read shared AO texture");
            Require(peer->CreateRenderTargetView(shared.Get(), nullptr, write.Put()), "Write shared AO texture");
        }

        void Stage(IDirect3DDevice9* owner, ID3D11Device* peer, UINT width, UINT height) {
            using movie_pass::Require;
            Require(owner->CreateTexture(width, height, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8,
                    D3DPOOL_DEFAULT, legacy.Put(), nullptr), "Create D3D9 AO transfer texture");
            Require(legacy->GetSurfaceLevel(0, target.Put()), "Get D3D9 AO transfer target");
            Require(owner->CreateOffscreenPlainSurface(width,height,D3DFMT_A8R8G8B8,D3DPOOL_SYSTEMMEM,
                    systemMemory.Put(), nullptr), "Create D3D9 AO staging surface");
            D3D11_TEXTURE2D_DESC desc{};
            desc.Width = width;
            desc.Height = height;
            desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
            desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
            desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
            Require(peer->CreateTexture2D(&desc,nullptr,shared.Put()), "Create D3D11 AO transfer texture");
            Require(peer->CreateShaderResourceView(shared.Get(),nullptr,read.Put()), "Read D3D11 AO texture");
            Require(peer->CreateRenderTargetView(shared.Get(),nullptr,write.Put()), "Write D3D11 AO texture");
        }
    };

public:
    SharedDepthEffects(IDirect3DDevice9* owner, UINT width, UINT height) : width(width), height(height) {
        using movie_pass::Require;
        static const auto dxgi = LoadLibraryExW(L"dxgi.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        static const auto d3d11 = LoadLibraryExW(L"d3d11.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        const auto createFactory = dxgi ? reinterpret_cast<decltype(&CreateDXGIFactory1)>(GetProcAddress(dxgi, "CreateDXGIFactory1")) : nullptr;
        const auto createDevice = d3d11 ? reinterpret_cast<decltype(&D3D11CreateDevice)>(GetProcAddress(d3d11, "D3D11CreateDevice")) : nullptr;
        if (!createFactory || !createDevice) throw std::runtime_error("Direct3D 11 interop unavailable");
        Com<IDirect3D9> sourceFactory;
        Com<IDirect3D9Ex> sourceEx;
        D3DDEVICE_CREATION_PARAMETERS creation{};
        D3DADAPTER_IDENTIFIER9 source{};
        LUID luid{};
        Require(owner->GetDirect3D(sourceFactory.Put()), "Find D3D9 AO adapter");
        Require(owner->GetCreationParameters(&creation), "Get D3D9 AO adapter index");
        Require(sourceFactory->GetAdapterIdentifier(creation.AdapterOrdinal, 0, &source), "Get D3D9 adapter ID");
        const bool haveLuid = SUCCEEDED(sourceFactory->QueryInterface(__uuidof(IDirect3D9Ex), sourceEx.AsVoid())) &&
            SUCCEEDED(sourceEx->GetAdapterLUID(creation.AdapterOrdinal, &luid));
        Com<IDXGIFactory1> factory;
        Com<IDXGIAdapter1> adapter;
        Require(createFactory(__uuidof(IDXGIFactory1), factory.AsVoid()), "Create AO adapter factory");
        for (UINT i = 0; SUCCEEDED(factory->EnumAdapters1(i, adapter.Put())); ++i) {
            DXGI_ADAPTER_DESC1 desc{};
            if (FAILED(adapter->GetDesc1(&desc))) continue;
            const bool same = haveLuid ? (desc.AdapterLuid.LowPart == luid.LowPart && desc.AdapterLuid.HighPart == luid.HighPart)
                                       : (desc.VendorId == source.VendorId && desc.DeviceId == source.DeviceId);
            if (same) break;
        }
        if (!adapter.Get()) throw std::runtime_error("Could not match the game's graphics adapter");
        constexpr D3D_FEATURE_LEVEL level = D3D_FEATURE_LEVEL_11_0;
        Require(createDevice(adapter.Get(), D3D_DRIVER_TYPE_UNKNOWN, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, &level, 1, D3D11_SDK_VERSION,
                             device.Put(), nullptr, context.Put()), "Create AO D3D11 device");

        try {
            input.Open(owner, device.Get(), width, height);
            output.Open(owner, device.Get(), width, height);
        } catch (const movie_pass::D3DError&) {
            staged = true;
            input.Stage(owner, device.Get(), width, height);
            output.Stage(owner, device.Get(), width, height);
            D3D11_TEXTURE2D_DESC buffer{};
            output.shared->GetDesc(&buffer);
            buffer.Usage = D3D11_USAGE_STAGING;
            buffer.BindFlags = 0;
            buffer.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
            Require(device->CreateTexture2D(&buffer, nullptr, readback.Put()), "Create D3D11 AO staging surface");
        }
        legacyOwner = owner;
        D3D11_TEXTURE2D_DESC map{};
        map.Width = width;
        map.Height = height;
        map.MipLevels = map.ArraySize = map.SampleDesc.Count = 1;
        map.Format = DXGI_FORMAT_R32_FLOAT;
        map.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
        Com<ID3D11Texture2D> rawDepth;
        Require(device->CreateTexture2D(&map, nullptr, rawDepth.Put()), "Create camera depth receiver");
        Require(device->CreateShaderResourceView(rawDepth.Get(), nullptr, depthInput.Put()), "Read camera depth in D3D11");
        Require(device->CreateRenderTargetView(rawDepth.Get(), nullptr, depthOutput.Put()), "Write camera depth in D3D11");
        Require(device->CreateVertexShader(AoFullscreenCode, sizeof AoFullscreenCode, nullptr, vertices.Put()), "Create AO interop vertex shader");
        Require(device->CreatePixelShader(staged ? AoUnpackBytesCode : AoUnpackCode,
                staged ? sizeof AoUnpackBytesCode : sizeof AoUnpackCode, nullptr, unpack.Put()), "Unpack camera depth");
        Require(device->CreatePixelShader(AoCopyCode, sizeof AoCopyCode, nullptr, copy.Put()), "Transfer AO mask");
        const D3D11_QUERY_DESC event{D3D11_QUERY_EVENT, 0};
        Require(owner->CreateQuery(D3DQUERYTYPE_EVENT, legacyDone.Put()), "Create D3D9 AO completion event");
        Require(device->CreateQuery(&event, modernDone.Put()), "Create D3D11 AO completion event");
        D3D11_RASTERIZER_DESC raster{};
        raster.FillMode = D3D11_FILL_SOLID;
        raster.CullMode = D3D11_CULL_NONE;
        raster.DepthClipEnable = TRUE;
        Require(device->CreateRasterizerState(&raster, rasterizer.Put()), "Create AO interop rasterizer");
    }

    bool Matches(UINT x, UINT y) const { return width == x && height == y; }
    IDirect3DSurface9* Target() const override { return input.target.Get(); }
    IDirect3DTexture9* Mask() const override { return output.legacy.Get(); }
    bool PackedBytes() const override { return staged; }

    bool Ready() override {
        if (queuedLegacy && legacyDone->GetData(nullptr, 0, D3DGETDATA_FLUSH) != S_OK) return false;
        if (queuedModern && context->GetData(modernDone.Get(), nullptr, 0, 0) != S_OK) return false;
        queuedLegacy = queuedModern = false;
        return true;
    }

    HRESULT Draw(const Camera& camera, Method method) override {
        using movie_pass::Require;
        if (staged) {
            Require(legacyOwner->GetRenderTargetData(input.target.Get(), input.systemMemory.Get()), "Read staged D3D9 camera depth");
            D3DLOCKED_RECT mapped{};
            Require(input.systemMemory->LockRect(&mapped, nullptr, D3DLOCK_READONLY), "Lock staged D3D9 depth");
            context->UpdateSubresource(input.shared.Get(), 0, nullptr, mapped.pBits, mapped.Pitch, 0);
            input.systemMemory->UnlockRect();
        } else {
            Require(legacyDone->Issue(D3DISSUE_END), "Signal game depth export");
            queuedLegacy = true;
            if (!Wait([&] { return legacyDone->GetData(nullptr, 0, D3DGETDATA_FLUSH); })) return S_FALSE;
            queuedLegacy = false;
        }
        const auto projection = ProjectionMatrix(camera);
        Fullscreen(unpack.Get(), input.read.Get(), depthOutput.Get());
        if (method == Method::HBAOPlus) {
            if (!hbao) {
                auto candidate = std::make_unique<Hbao11>();
                if (!candidate->Open(device.Get())) return D3DERR_NOTAVAILABLE;
                hbao.swap(candidate);
            }
            if (!hbao->Draw(context.Get(), depthInput.Get(), output.write.Get(), projection)) return D3DERR_NOTAVAILABLE;
        } else {
            if (!cacao) cacao = std::make_unique<Cacao11>(device.Get(), width, height);
            Fullscreen(copy.Get(), cacao->Draw(context.Get(), depthInput.Get(), projection), output.write.Get());
        }
        if (staged) context->CopyResource(readback.Get(), output.shared.Get());
        context->End(modernDone.Get());
        context->Flush();
        queuedModern = true;
        if (!Wait([&] { return context->GetData(modernDone.Get(), nullptr, 0, 0); })) return S_FALSE;
        queuedModern = false;
        if (!staged) return S_OK;

        D3D11_MAPPED_SUBRESOURCE mapped{};
        Require(context->Map(readback.Get(), 0, D3D11_MAP_READ, 0, &mapped), "Map D3D11 AO mask");
        D3DLOCKED_RECT legacyMap{};
        const auto locked = output.systemMemory->LockRect(&legacyMap, nullptr, 0);
        if (SUCCEEDED(locked)) {
            const auto* source = static_cast<const std::uint8_t*>(mapped.pData);
            auto* destination = static_cast<std::uint8_t*>(legacyMap.pBits);
            for (unsigned row = 0; row < height; ++row)
                std::memcpy(destination + row * legacyMap.Pitch, source + row * mapped.RowPitch, width * 4);
            output.systemMemory->UnlockRect();
        }
        context->Unmap(readback.Get(), 0);
        if (FAILED(locked)) return locked;
        return legacyOwner->UpdateSurface(output.systemMemory.Get(), nullptr, output.target.Get(), nullptr);
    }

private:
    template<class Query> static bool Wait(Query&& query) {
        LARGE_INTEGER start{}, now{}, frequency{};
        QueryPerformanceFrequency(&frequency);
        QueryPerformanceCounter(&start);
        for (;;) {
            const auto result = query();
            if (result != S_FALSE) return result == S_OK;
            QueryPerformanceCounter(&now);
            if ((now.QuadPart - start.QuadPart) * 250 >= frequency.QuadPart) return false;
            SwitchToThread();
        }
    }

    void Fullscreen(ID3D11PixelShader* program, ID3D11ShaderResourceView* read, ID3D11RenderTargetView* write) {
        const D3D11_VIEWPORT viewport{0.f, 0.f, float(width), float(height), 0.f, 1.f};
        context->RSSetState(rasterizer.Get());
        context->RSSetViewports(1, &viewport);
        context->OMSetRenderTargets(1, &write, nullptr);
        context->OMSetBlendState(nullptr, nullptr, ~0u);
        context->OMSetDepthStencilState(nullptr, 0);
        context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        context->VSSetShader(vertices.Get(), nullptr, 0);
        context->PSSetShader(program, nullptr, 0);
        context->PSSetShaderResources(0, 1, &read);
        context->Draw(3, 0);
        read = nullptr;
        context->PSSetShaderResources(0, 1, &read);
        context->OMSetRenderTargets(0, nullptr, nullptr);
    }

    const UINT width, height;
    IDirect3DDevice9* legacyOwner{};
    BridgeImage input, output;
    Com<ID3D11Texture2D> readback;
    bool staged{};
    Com<IDirect3DQuery9> legacyDone;
    Com<ID3D11Device> device;
    Com<ID3D11DeviceContext> context;
    Com<ID3D11Query> modernDone;
    Com<ID3D11ShaderResourceView> depthInput;
    Com<ID3D11RenderTargetView> depthOutput;
    Com<ID3D11VertexShader> vertices;
    Com<ID3D11PixelShader> unpack, copy;
    Com<ID3D11RasterizerState> rasterizer;
    bool queuedLegacy{}, queuedModern{};
    std::unique_ptr<Cacao11> cacao;
    std::unique_ptr<Hbao11> hbao;
};

} // namespace ambient_occlusion
