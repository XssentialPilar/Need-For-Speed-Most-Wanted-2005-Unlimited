#include "../../../src/renderer/native/native_frontend11.hpp"
#include "../../../src/renderer/native/native_frontend_vk.hpp"

using namespace native_scene;
void Check(bool ok) {
    if (!ok)
        throw std::runtime_error("FE test assertion failed");
}
void Render(FrontEndScene &scene) {
    DXGI_ADAPTER_DESC1 id{};
    scene.Open(id);
    HWND window = CreateWindowExW(WS_EX_NOACTIVATE, L"STATIC", L"Front end test", WS_POPUP, 0, 0, 320, 240, nullptr,
                                  nullptr, GetModuleHandleW(nullptr), nullptr);
    Check(window != nullptr);
    scene.Attach(window, 320, 240);
    std::vector<BYTE> pixels;
    scene.Present(&pixels);
    Check(pixels.size() == 320 * 240 * 4 && !pixels[0] && !pixels[1] && !pixels[2]);
    UINT texels[4]{};
    EngineTextureData data{texels, 0, 22, 2, 2, 1, 16, 16, (const BYTE *)texels, nullptr, 0};
    auto quad = [](float x, float y, float w, float h) {
        FrontEndPoly q{};
        for (UINT i = 0; i < 4; ++i) {
            bool right = i == 1 || i == 2, bottom = i >= 2;
            q.positions[i][0] = x + w * right;
            q.positions[i][1] = y + h * bottom;
            q.uv[i][0] = right;
            q.uv[i][1] = bottom;
            q.rgba[i][0] = q.rgba[i][1] = q.rgba[i][2] = 128;
            q.rgba[i][3] = 255;
        }
        return q;
    };
    for (int i = 0; i < 10; ++i) {
        std::fill_n(texels, 4, 0x00fc0000u);
        scene.Upload(data);
        scene.Append(quad(0, 0, 320, 480), texels);
        scene.Append(quad(320, 0, 320, 480), texels);
        std::fill_n(texels, 4, 0x000000fcu);
        scene.Upload(data);
        auto overlay = quad(0, 0, 320, 240);
        for (auto &c : overlay.rgba)
            c[3] = 128;
        scene.Append(overlay, texels);
        scene.Remove(texels);
        Check(scene.Draws() == 2 && scene.Count() == 3);
        scene.Present(&pixels);
        auto p = [&](int x, int y) { return pixels.data() + (x + y * 320) * 4; };
        Check(p(40, 50)[0] >= 124 && p(40, 50)[0] < 130 && p(40, 50)[2] >= 124 && p(40, 50)[2] < 130);
        Check(p(260, 20)[0] > 249 && p(260, 20)[2] == 0 && p(10, 180)[0] > 249);
    }
    // The left draw must keep the old image while the right draw sees the edit.
    UINT palette[256]{0xffff0000,0xff0000ff};
    BYTE index=0;
    const EngineTextureData indexed{&index,0,41,1,1,1,1,1,&index,palette,sizeof(palette)};
    scene.Upload(indexed);
    scene.Append(quad(0,0,320,480),&index);
    auto* edit=scene.MapEngineBase(&index);
    Check(*edit==0);
    bool duplicate=false,badRelease=false;
    try { scene.MapEngineBase(&index); } catch (const std::runtime_error&) { duplicate=true; }
    try { scene.UnmapEngineBase(&index,&index); } catch (const std::runtime_error&) { badRelease=true; }
    Check(duplicate && badRelease);
    *edit=1;
    scene.UnmapEngineBase(&index,edit);
    scene.Append(quad(320,0,320,480),&index);
    scene.Present(&pixels);
    Check(pixels[0]>250 && pixels[2]==0 && pixels[4*260]==0 && pixels[4*260+2]>250);
    edit=scene.MapEngineBase(&index);
    Check(*edit==1);
    scene.Remove(&index);
    scene.Upload(indexed);
    scene.UnmapEngineBase(&index,edit);
    edit=scene.MapEngineBase(&index);
    Check(*edit==0);
    scene.UnmapEngineBase(&index,edit);
    scene.Remove(&index);
    scene.Upload(data);
    edit=scene.MapEngineBase(texels);
    edit[0]=123;
    scene.UnmapEngineBase(texels,edit);
    edit=scene.MapEngineBase(texels);
    Check(edit[0]==123 && edit[3]==255);
    scene.UnmapEngineBase(texels,edit);
    scene.Remove(texels);
    std::puts("Vehicle texture edit: indexed, BGRA, queued draws, key recycling and unmatched access OK");
    MaterialLayout12 layout;
    layout.Append(2,0); layout.Append(1,3); layout.Append(1,4);
    const SkyVertex dome[]{
        {{-1,-1,.5f},{0,0},{0,0}},{{-1,1,.5f},{0,1},{0,1}},
        {{1,1,.5f},{1,1},{1,1}},{{1,-1,.5f},{1,0},{1,0}}};
    const UINT16 indices[]{0,1,2,0,2,3};
    const GeometrySpan stream{reinterpret_cast<const BYTE*>(dome),sizeof(dome),sizeof(SkyVertex)};
    const MaterialGroup g{0,19,0,6,{}};
    try {
        scene.StoreSky(dome,layout,g,stream,indices,5);
        throw std::logic_error("Accepted truncated sky indices");
    } catch (const std::invalid_argument &) {}
    auto invalidLayout=layout;
    invalidLayout.count=UINT(invalidLayout.elements.size()+1);
    try {
        scene.StoreSky(dome,invalidLayout,g,stream,indices,6);
        throw std::logic_error("Accepted overlong sky declaration");
    } catch (const std::invalid_argument &) {}
    auto invalidGroup=g;
    invalidGroup.stream=1;
    try {
        scene.StoreSky(dome,layout,invalidGroup,stream,indices,6);
        throw std::logic_error("Accepted missing sky vertex stream");
    } catch (const std::invalid_argument &) {}
    Check(!scene.HasSky(dome));
    scene.StoreSky(dome,layout,g,stream,indices,6);
    SkyFrame12 frame{};
    for (int i=0;i<4;++i) frame.transform[i][i]=1;
    frame.eye[2]=2;
    frame.light[2]=1;
    frame.fog[4][1]=1;
    UINT colors[]{0xffff0000,0xff0000ff,0xff00ff00,0xffffffff};
    std::array<const void*,4> keys{};
    for (int i=0;i<4;++i) {
        keys[i]=&colors[i];
        scene.Upload({keys[i],0,21,1,1,1,4,4,reinterpret_cast<const BYTE*>(keys[i]),nullptr,0});
    }
    auto sample=[&](int r,int g,int b){
        scene.PresentSky(dome,frame,keys,pixels);
        for (size_t offset=0;offset<pixels.size();offset+=4)
            Check(std::abs(int(pixels[offset])-r)<=2 && std::abs(int(pixels[offset+1])-g)<=2 &&
                  std::abs(int(pixels[offset+2])-b)<=2);
    };
    frame.intensity[0]=.5f;
    sample(128,0,128);
    frame.intensity[1]=.5f;
    sample(64,128,64);
    frame.intensity[2]=.5f;
    sample(160,191,160);
    // A sky-only image may enter the FE later without a duplicate GPU upload.
    scene.Append(quad(0,0,640,480),keys[0]);
    scene.Present(&pixels);
    Check(pixels[0]>250 && pixels[1]==0 && pixels[2]==0);
    sample(160,191,160);
    for (const auto* key:keys) scene.Remove(key);
    scene.RemoveSky(dome);
    Check(!scene.HasSky(dome));
    try {
        scene.PresentSky(dome,frame,keys,pixels);
        throw std::logic_error("Accepted retired mesh");
    } catch (const std::out_of_range &) {}
    scene.Present(&pixels);
    Check(!pixels[0] && !pixels[1] && !pixels[2]);
    std::puts("Sky: 3 layer checks, coverage, invalid index range, retirement and clear OK");
    data.baseBytes = 15;
    try {
        scene.Upload(data);
        throw std::logic_error("Accepted short texture");
    } catch (const std::runtime_error &) {
    }
    std::printf("%ls: clear, orientation, 10 frames, 30 quads, 20 draws, alpha, key replacement, truncated input OK\n",
                id.Description);
    std::fflush(stdout);
    DestroyWindow(window);
}
int main() try {
    SetEnvironmentVariableW(L"UNLIMITED_NATIVE_API", nullptr);
    Check(SelectedBackend() == Backend::DX12);
    SetEnvironmentVariableW(L"UNLIMITED_NATIVE_API", L"dx9");
    try {
        SelectedBackend();
        throw std::logic_error("Accepted legacy fallback");
    } catch (const std::invalid_argument &) {
    }
    SetEnvironmentVariableW(L"UNLIMITED_NATIVE_API", L"VULKAN");
    Check(SelectedBackend() == Backend::Vulkan);
    SetEnvironmentVariableW(L"UNLIMITED_NATIVE_API", L"d3d11");
    Check(SelectedBackend() == Backend::DX11);
    {
        FrontEnd11 d;
        Render(d);
    }
    {
        FrontEndVk d;
        Render(d);
    }
    return 0;
} catch (const std::exception &e) {
    std::fprintf(stderr, "%s\n", e.what());
    return 1;
}
