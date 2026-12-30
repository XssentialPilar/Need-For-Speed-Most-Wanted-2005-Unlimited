#pragma once
#include "native_frontend_common.hpp"

namespace native_scene {
class FrontEnd11 final : public FrontEndScene {
    template <class T> using Com = movie_pass::Com<T>;
    Com<IDXGIAdapter1> adapter;
    Com<ID3D11Device> gpu;
    Com<ID3D11DeviceContext> ctx;
    Com<IDXGISwapChain1> swap;
    Com<ID3D11Texture2D> buffer, depth;
    Com<ID3D11RenderTargetView> color;
    Com<ID3D11DepthStencilView> dsv;
    Com<ID3D11InputLayout> layout;
    Com<ID3D11VertexShader> vs;
    Com<ID3D11PixelShader> ps;
    Com<ID3D11Buffer> vb, ib;
    Com<ID3D11BlendState> blend;
    Com<ID3D11RasterizerState> raster;
    Com<ID3D11SamplerState> sampler;
    struct Image {
        std::weak_ptr<FEImage> source;
        Com<ID3D11ShaderResourceView> view;
    };
    std::map<const FEImage *, Image> cache;
    D3D11_VIEWPORT viewport{};

  public:
    void Open(DXGI_ADAPTER_DESC1 &id) override {
        using movie_pass::Require;
        Com<IDXGIFactory6> factory;
        Require(CreateDXGIFactory1(__uuidof(IDXGIFactory6), factory.AsVoid()), "Open DXGI for D3D11");
        for (UINT i = 0;; ++i) {
            Require(factory->EnumAdapterByGpuPreference(i, DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE,
                                                        __uuidof(IDXGIAdapter1), adapter.AsVoid()),
                    "Find D3D11 hardware");
            Require(adapter->GetDesc1(&id), "Query D3D11 adapter");
            constexpr D3D_FEATURE_LEVEL level = D3D_FEATURE_LEVEL_11_0;
            if (!(id.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) &&
                SUCCEEDED(D3D11CreateDevice(adapter.Get(), D3D_DRIVER_TYPE_UNKNOWN, nullptr, 0, &level, 1,
                                            D3D11_SDK_VERSION, gpu.Put(), nullptr, ctx.Put())))
                break;
        }
    }
    void Attach(HWND window, UINT w, UINT h) override {
        using movie_pass::Require;
        if (NativeHeadless()) {
            D3D11_TEXTURE2D_DESC target{};
            target.Width=w; target.Height=h;
            target.MipLevels=target.ArraySize=target.SampleDesc.Count=1;
            target.Format=DXGI_FORMAT_R8G8B8A8_UNORM;
            target.BindFlags=D3D11_BIND_RENDER_TARGET;
            Require(gpu->CreateTexture2D(&target,nullptr,buffer.Put()),"Offscreen D3D11 color");
        } else {
            movie_pass::CreateMovieSwapChain(adapter.Get(), gpu.Get(), window, {w, h}, swap);
            Require(swap->GetBuffer(0, __uuidof(ID3D11Texture2D), buffer.AsVoid()), "D3D11 swap image");
        }
        Require(gpu->CreateRenderTargetView(buffer.Get(), nullptr, color.Put()), "D3D11 scene color");
        D3D11_TEXTURE2D_DESC desc{};
        buffer->GetDesc(&desc);
        desc.Format = DXGI_FORMAT_D32_FLOAT;
        desc.BindFlags = D3D11_BIND_DEPTH_STENCIL;
        desc.MiscFlags = 0;
        Require(gpu->CreateTexture2D(&desc, nullptr, depth.Put()), "D3D11 depth");
        Require(gpu->CreateDepthStencilView(depth.Get(), nullptr, dsv.Put()), "D3D11 depth view");
        viewport = {0, 0, float(w), float(h), 0, 1};
        Require(gpu->CreateVertexShader(VertexDXBC, sizeof(VertexDXBC), nullptr, vs.Put()), "FE vertex program");
        Require(gpu->CreatePixelShader(PixelDXBC, sizeof(PixelDXBC), nullptr, ps.Put()), "FE pixel program");
        const D3D11_INPUT_ELEMENT_DESC inputs[]{
            {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0},
            {"COLOR", 0, DXGI_FORMAT_R8G8B8A8_UNORM, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0},
            {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 16, D3D11_INPUT_PER_VERTEX_DATA, 0}};
        Require(gpu->CreateInputLayout(inputs, 3, VertexDXBC, sizeof(VertexDXBC), layout.Put()), "FE input layout");
        D3D11_BUFFER_DESC b{};
        b.ByteWidth = capacity * sizeof(FECorners);
        b.Usage = D3D11_USAGE_DYNAMIC;
        b.BindFlags = D3D11_BIND_VERTEX_BUFFER;
        b.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        Require(gpu->CreateBuffer(&b, nullptr, vb.Put()), "FE vertex buffer");
        auto indices = Indices();
        D3D11_SUBRESOURCE_DATA data{indices.data(), 0, 0};
        b.ByteWidth = UINT(indices.size() * 2);
        b.Usage = D3D11_USAGE_IMMUTABLE;
        b.BindFlags = D3D11_BIND_INDEX_BUFFER;
        b.CPUAccessFlags = 0;
        Require(gpu->CreateBuffer(&b, &data, ib.Put()), "FE index buffer");
        D3D11_RASTERIZER_DESC r{};
        r.FillMode = D3D11_FILL_SOLID;
        r.CullMode = D3D11_CULL_NONE;
        r.DepthClipEnable = TRUE;
        Require(gpu->CreateRasterizerState(&r, raster.Put()), "FE raster state");
        D3D11_BLEND_DESC a{};
        a.RenderTarget[0] = {TRUE,
                             D3D11_BLEND_SRC_ALPHA,
                             D3D11_BLEND_INV_SRC_ALPHA,
                             D3D11_BLEND_OP_ADD,
                             D3D11_BLEND_SRC_ALPHA,
                             D3D11_BLEND_INV_SRC_ALPHA,
                             D3D11_BLEND_OP_ADD,
                             D3D11_COLOR_WRITE_ENABLE_ALL};
        Require(gpu->CreateBlendState(&a, blend.Put()), "FE alpha state");
        D3D11_SAMPLER_DESC s{};
        s.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        s.AddressU = s.AddressV = s.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
        s.ComparisonFunc = D3D11_COMPARISON_ALWAYS;
        s.MaxAnisotropy = 1;
        Require(gpu->CreateSamplerState(&s, sampler.Put()), "FE sampler");
    }

  private:
    ID3D11ShaderResourceView *View(const std::shared_ptr<FEImage> &image) {
        using movie_pass::Require;
        auto &entry = cache[image.get()];
        if (!entry.view.Get()) {
            const auto &t = *image;
            Com<ID3D11Texture2D> tex;
            const D3D11_TEXTURE2D_DESC desc{
                t.width, t.height, 1, 1, t.dx, {1, 0}, D3D11_USAGE_IMMUTABLE, D3D11_BIND_SHADER_RESOURCE, 0, 0};
            const D3D11_SUBRESOURCE_DATA data{t.pixels.data(), t.pitch, 0};
            Require(gpu->CreateTexture2D(&desc, &data, tex.Put()), "Upload FE texture");
            Require(gpu->CreateShaderResourceView(tex.Get(), nullptr, entry.view.Put()), "FE texture view");
            entry.source = image;
        }
        return entry.view.Get();
    }
    Com<ID3D11VertexShader> skyVS;
    Com<ID3D11PixelShader> skyPS;
    Com<ID3D11InputLayout> skyLayout;
    Com<ID3D11SamplerState> wrap;
    Com<ID3D11Buffer> skyVB, skyIB, uniforms;
    std::weak_ptr<const SkyMesh> mesh;
    void DrawSky(const SkySubmission &sky) {
        using movie_pass::Require;
        if (!uniforms.Get()) {
            Require(gpu->CreateVertexShader(SkyVertexDXBC,sizeof(SkyVertexDXBC),nullptr,skyVS.Put()),"Sky vertex");
            Require(gpu->CreatePixelShader(SkyPixelDXBC,sizeof(SkyPixelDXBC),nullptr,skyPS.Put()),"Sky pixel");
            const D3D11_INPUT_ELEMENT_DESC attributes[]{
                {"POSITION",0,DXGI_FORMAT_R32G32B32_FLOAT,0,0,D3D11_INPUT_PER_VERTEX_DATA,0},
                {"TEXCOORD",0,DXGI_FORMAT_R32G32_FLOAT,0,12,D3D11_INPUT_PER_VERTEX_DATA,0},
                {"TEXCOORD",1,DXGI_FORMAT_R32G32_FLOAT,0,20,D3D11_INPUT_PER_VERTEX_DATA,0}};
            Require(gpu->CreateInputLayout(attributes,3,SkyVertexDXBC,sizeof(SkyVertexDXBC),skyLayout.Put()),"Sky input");
            D3D11_SAMPLER_DESC s{};
            sampler->GetDesc(&s);
            s.AddressU=s.AddressV=s.AddressW=D3D11_TEXTURE_ADDRESS_WRAP;
            Require(gpu->CreateSamplerState(&s,wrap.Put()),"Sky wrap");
            D3D11_BUFFER_DESC u{};
            u.ByteWidth=sizeof(SkyUniforms);
            u.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
            Require(gpu->CreateBuffer(&u,nullptr,uniforms.Put()),"Sky uniforms");
        }
        if (mesh.lock()!=sky.mesh) {
            auto upload=[&](ID3D11Buffer **out, UINT bind, const void *p, UINT bytes) {
                D3D11_BUFFER_DESC desc{};
                desc.ByteWidth=bytes;
                desc.BindFlags=bind;
                desc.Usage=D3D11_USAGE_IMMUTABLE;
                D3D11_SUBRESOURCE_DATA initial{p,0,0};
                Require(gpu->CreateBuffer(&desc,&initial,out),"Upload skydome");
            };
            const auto &m=*sky.mesh;
            skyVB.Reset(); skyIB.Reset();
            upload(skyVB.Put(),D3D11_BIND_VERTEX_BUFFER,m.vertices.data(),UINT(m.vertices.size()*sizeof(SkyVertex)));
            upload(skyIB.Put(),D3D11_BIND_INDEX_BUFFER,m.indices.data(),UINT(m.indices.size()*2));
            mesh=sky.mesh;
        }
        ctx->UpdateSubresource(uniforms.Get(),0,nullptr,&sky.constants,0,0);
        auto *cb=uniforms.Get();
        auto *stream=skyVB.Get();
        auto *sample=wrap.Get();
        const UINT stride=sizeof(SkyVertex),offset=0;
        ctx->OMSetBlendState(nullptr,nullptr,UINT_MAX);
        ctx->IASetInputLayout(skyLayout.Get());
        ctx->IASetVertexBuffers(0,1,&stream,&stride,&offset);
        ctx->IASetIndexBuffer(skyIB.Get(),DXGI_FORMAT_R16_UINT,0);
        ctx->VSSetShader(skyVS.Get(),nullptr,0);
        ctx->PSSetShader(skyPS.Get(),nullptr,0);
        ctx->VSSetConstantBuffers(5,1,&cb);
        ctx->PSSetConstantBuffers(5,1,&cb);
        ctx->PSSetSamplers(4,1,&sample);
        ID3D11ShaderResourceView *views[4]{};
        for (UINT i=0;i<4;++i) views[i]=View(sky.images[i]);
        ctx->PSSetShaderResources(0,4,views);
        ctx->DrawIndexed(UINT(sky.mesh->indices.size()),0,0);
        std::fill_n(views,4,nullptr);
        ctx->PSSetShaderResources(0,4,views);
    }
    void Submit(std::vector<BYTE> *rgba, const SkySubmission *sky) override {
        using movie_pass::Require;
        for (auto it = cache.begin(); it != cache.end();)
            if (it->second.source.expired())
                it = cache.erase(it);
            else
                ++it;
        const float black[]{0.f, 0.f, 0.f, 1.f};
        ctx->ClearRenderTargetView(color.Get(), black);
        ctx->ClearDepthStencilView(dsv.Get(), D3D11_CLEAR_DEPTH, 1.f, 0);
        auto *target = color.Get();
        ctx->OMSetRenderTargets(1, &target, nullptr);
        ctx->OMSetBlendState(blend.Get(), nullptr, UINT_MAX);
        ctx->RSSetState(raster.Get());
        ctx->RSSetViewports(1, &viewport);
        if (!vertices.empty()) {
            D3D11_MAPPED_SUBRESOURCE map{};
            Require(ctx->Map(vb.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &map), "Map FE vertices");
            std::memcpy(map.pData, vertices.data(), vertices.size() * sizeof(FECorners));
            ctx->Unmap(vb.Get(), 0);
        }
        auto *stream = vb.Get();
        auto *linear = sampler.Get();
        const UINT stride = sizeof(FEVertex), offset = 0;
        ctx->IASetInputLayout(layout.Get());
        ctx->IASetVertexBuffers(0, 1, &stream, &stride, &offset);
        ctx->IASetIndexBuffer(ib.Get(), DXGI_FORMAT_R16_UINT, 0);
        ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        ctx->VSSetShader(vs.Get(), nullptr, 0);
        ctx->PSSetShader(ps.Get(), nullptr, 0);
        ctx->PSSetSamplers(1, 1, &linear);
        for (const auto &batch : batches) {
            auto *srv = View(batch.image);
            ctx->PSSetShaderResources(0, 1, &srv);
            ctx->DrawIndexed(batch.count, batch.first, 0);
        }
        if (sky) DrawSky(*sky);
        if (rgba) {
            D3D11_TEXTURE2D_DESC d{};
            buffer->GetDesc(&d);
            d.Usage = D3D11_USAGE_STAGING;
            d.BindFlags = d.MiscFlags = 0;
            d.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
            Com<ID3D11Texture2D> staging;
            Require(gpu->CreateTexture2D(&d, nullptr, staging.Put()), "FE readback");
            ctx->CopyResource(staging.Get(), buffer.Get());
            rgba->resize(d.Width * d.Height * 4);
            D3D11_MAPPED_SUBRESOURCE m{};
            Require(ctx->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &m), "Read FE target");
            for (UINT y = 0; y < d.Height; ++y)
                std::memcpy(rgba->data() + y * d.Width * 4, static_cast<BYTE *>(m.pData) + y * m.RowPitch, d.Width * 4);
            ctx->Unmap(staging.Get(), 0);
        }
        if (swap.Get()) Require(swap->Present(1, 0), "Present D3D11 scene");
    }
};
} // namespace native_scene
