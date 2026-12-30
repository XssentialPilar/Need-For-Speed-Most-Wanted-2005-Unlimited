
#include <windows.h>
#include <d3d9.h>
#include <cstdlib>
#include <cmath>
#include <cstdio>
#include <vector>
#include "../../../src/renderer/optics/optical_effects_d3d9.hpp"

using movie_pass::Com;

void Check(HRESULT value, const char* stage) {
    if (FAILED(value)) {
        std::fprintf(stderr, "%s: 0x%08lx\n", stage, value);
        std::exit(2);
    }
}

constexpr unsigned Width = 960, Height = 600;
using Pixels = std::vector<DWORD>;

Pixels Draw(IDirect3DDevice9* device, IDirect3DSurface9* target, optical_effects::Pass& pass,
            bool bloom, bool flare, bool light, D3DMULTISAMPLE_TYPE msaa, bool brightStrip = false,
            int offset = 0, bool tiny = false, DWORD color = 0xfffaf5ec, bool preview = false,
            bool cool = false, unsigned fixture = 0, float lightProfile = -1.f, float elevation = .65f) {
    Check(device->SetRenderTarget(0, target), "render target");
    const D3DVIEWPORT9 viewport{0,0,Width,Height,0.f,1.f};
    Check(device->SetViewport(&viewport), "viewport");
    Check(device->SetSamplerState(0, D3DSAMP_ADDRESSU, D3DTADDRESS_WRAP), "original sampler");
    Check(device->Clear(0, nullptr, D3DCLEAR_TARGET, 0xff242424, 1.f, 0), "background");
    const D3DRECT bright = tiny ? D3DRECT{688 + offset,205,693 + offset,210} : D3DRECT{664 + offset,190,716 + offset,226};
    if (fixture == 1) {
        const D3DRECT tube{650,205,731,212};
        Check(device->Clear(1,&tube,D3DCLEAR_TARGET,0xffcaffde,1.f,0),"horizontal tube");
    } else if (fixture == 2) {
        for (int y=-30;y<=30;++y) {
            const D3DRECT tube{687+y,208+y,694+y,209+y};
            Check(device->Clear(1,&tube,D3DCLEAR_TARGET,0xffcaffde,1.f,0),"diagonal tube");
        }
    } else if (preview) {
        const int centerX = 690 + offset;
        const DWORD glowTint = cool ? 0xff4f79c7 : 0xffbb782e;
        // Cover the four disk probes in EmitterMain (0.008 * Height). The
        // local lamp probes use 0.0033 * Height and a smaller bright core.
        for (int radius : {14, 7, cool ? 3 : 6}) {
            const DWORD shade = radius == 14 ? 0xff33302d : radius == 7 ? glowTint : color;
            for (int y = -radius; y <= radius; ++y) {
                const int chord = int(std::sqrt(float(radius*radius-y*y)));
                const D3DRECT span{centerX-chord,208+y,centerX+chord+1,209+y};
                Check(device->Clear(1,&span,D3DCLEAR_TARGET,shade,1.f,0),"emitter profile");
            }
        }
    } else
    if (light) Check(device->Clear(1, &bright, D3DCLEAR_TARGET, color, 1.f, 0), "visible light");
    if (brightStrip) {
        const D3DRECT strip{0,120,Width,370};
        Check(device->Clear(1, &strip, D3DCLEAR_TARGET, 0xffdfdecf, 1.f, 0), "bright horizontal band");
    }
    Check(device->BeginScene(), "BeginScene");
    optical_effects::LightSource source = fixture ?
        optical_effects::LightSource{690.0f/Width, 208.0f/Height, 0.94f, .029f, .48f,.97f,.67f,
            float(optical_effects::EmitterProfile::Fixture)} : optical_effects::LightSource{(690.0f + offset) / Width, 208.0f / Height,
                                           cool ? .75f : 1.3f, cool ? .025f : .040f, cool ? .56f : 1.f,
                                           cool ? .75f : .92f, cool ? 1.f : .71f, lightProfile >= 0 ? lightProfile :
                                           float(cool ? optical_effects::EmitterProfile::Headlamp : optical_effects::EmitterProfile::Sun)};
    // Match the current runtime's projected light data. Zero elevation is a
    // horizon source and a fixture with zero extent has no physical length.
    if (source.profile == float(optical_effects::EmitterProfile::Sun)) source.elevation = elevation;
    if (fixture) {
        source.halfAxisX = (fixture == 1 ? 40.f : 30.f) / Width;
        source.halfAxisY = (fixture == 1 ? 0.f : 30.f) / Height;
    }
    const HRESULT result = pass.Draw(device, bloom, &source, flare ? 1 : 0);
    Check(result, "optical pass");
    if ((bloom || flare) && result != S_OK) std::exit(3);
    D3DVIEWPORT9 restored{};
    DWORD sampler = 0;
    Com<IDirect3DSurface9> restoredTarget;
    Check(device->GetViewport(&restored), "restored viewport");
    Check(device->GetRenderTarget(0, restoredTarget.Put()), "restored target");
    Check(device->GetSamplerState(0, D3DSAMP_ADDRESSU, &sampler), "restored sampler");
    if (restoredTarget.Get() != target || restored.Width != Width || restored.Height != Height ||
        sampler != D3DTADDRESS_WRAP) std::exit(4);
    Check(device->EndScene(), "EndScene");

    Com<IDirect3DSurface9> resolve, staging;
    if (msaa != D3DMULTISAMPLE_NONE) {
        Check(device->CreateRenderTarget(Width, Height, D3DFMT_X8R8G8B8, D3DMULTISAMPLE_NONE, 0,
                                         FALSE, resolve.Put(), nullptr), "test resolve target");
        Check(device->StretchRect(target, nullptr, resolve.Get(), nullptr, D3DTEXF_NONE), "test resolve");
        target = resolve.Get();
    }
    Check(device->CreateOffscreenPlainSurface(Width, Height, D3DFMT_X8R8G8B8, D3DPOOL_SYSTEMMEM,
                                              staging.Put(), nullptr), "staging");
    Check(device->GetRenderTargetData(target, staging.Get()), "readback");
    D3DLOCKED_RECT lock{};
    Check(staging->LockRect(&lock, nullptr, D3DLOCK_READONLY), "lock");
    Pixels pixels(Width*Height);
    for (unsigned row = 0; row < Height; ++row) {
        const auto* source = reinterpret_cast<const DWORD*>(static_cast<const BYTE*>(lock.pBits) + row*lock.Pitch);
        std::copy_n(source, Width, pixels.data() + row*Width);
    }
    Check(staging->UnlockRect(), "unlock");
    return pixels;
}

void Save(const char* filename, const Pixels& pixels) {
    BITMAPINFOHEADER bitmap{};
    bitmap.biSize=sizeof(bitmap);
    bitmap.biWidth=Width; bitmap.biHeight=-int(Height);
    bitmap.biPlanes=1; bitmap.biBitCount=32;
    bitmap.biSizeImage=Width*Height*sizeof(DWORD);
    BITMAPFILEHEADER file{};
    file.bfType=0x4d42;
    file.bfOffBits=sizeof(file)+sizeof(bitmap);
    file.bfSize=file.bfOffBits+bitmap.biSizeImage;
    FILE* handle=std::fopen(filename,"wb");
    if (!handle) std::exit(10);
    std::fwrite(&file,sizeof(file),1,handle);
    std::fwrite(&bitmap,sizeof(bitmap),1,handle);
    std::fwrite(pixels.data(),sizeof(DWORD),pixels.size(),handle);
    std::fclose(handle);
}

int Red(const Pixels& pixels, unsigned x, unsigned y) {
    return (pixels[y*Width+x] >> 16) & 255;
}

int main() {
    auto* factory = Direct3DCreate9(D3D_SDK_VERSION);
    if (!factory) return 2;
    HWND w = CreateWindowW(L"STATIC", L"Optical effects test", WS_POPUP, 0, 0, 64, 64, nullptr, nullptr,
                           GetModuleHandleW(nullptr), nullptr);
    D3DPRESENT_PARAMETERS flags{};
    flags.BackBufferWidth=64; flags.BackBufferHeight=64;
    flags.SwapEffect=D3DSWAPEFFECT_DISCARD; flags.Windowed=TRUE; flags.hDeviceWindow=w;
    UINT ordinal=0;
    for (UINT i=0; i<factory->GetAdapterCount(); ++i) {
        D3DADAPTER_IDENTIFIER9 id{};
        if (SUCCEEDED(factory->GetAdapterIdentifier(i,0,&id)) && id.VendorId == 0x10de) ordinal=i;
    }
    D3DADAPTER_IDENTIFIER9 adapter{};
    Check(factory->GetAdapterIdentifier(ordinal,0,&adapter), "test adapter");
    std::printf("D3D9 adapter %u: %s\n", ordinal, adapter.Description);
    Com<IDirect3DDevice9> device;
    Check(factory->CreateDevice(ordinal,D3DDEVTYPE_HAL,w,D3DCREATE_HARDWARE_VERTEXPROCESSING,&flags,device.Put()), "D3D9");
    optical_effects::Pass pass;
    for (const auto mode : {D3DMULTISAMPLE_NONE, D3DMULTISAMPLE_4_SAMPLES}) {
        if (mode != D3DMULTISAMPLE_NONE &&
            FAILED(factory->CheckDeviceMultiSampleType(ordinal,D3DDEVTYPE_HAL,D3DFMT_X8R8G8B8,TRUE,mode,nullptr))) {
            std::printf("MSAA=%u unavailable on this adapter\n", mode);
            continue;
        }
        Com<IDirect3DSurface9> target;
        Check(device->CreateRenderTarget(Width,Height,D3DFMT_X8R8G8B8,mode,0,FALSE,target.Put(),nullptr), "test target");
        const auto off = Draw(device.Get(),target.Get(),pass,false,false,true,mode);
        const auto bloom = Draw(device.Get(),target.Get(),pass,true,false,true,mode);
        const auto flare = Draw(device.Get(),target.Get(),pass,false,true,true,mode);
        const auto both = Draw(device.Get(),target.Get(),pass,true,true,true,mode);
        const auto covered = Draw(device.Get(),target.Get(),pass,true,true,false,mode);
        const int local = Red(bloom,656,210)-Red(off,656,210);
        const int flareNear = Red(flare,721,208)-Red(off,721,208);
        // The second reflection of the virtual lens crosses (340,361).
        // Its vertical mirror is away from both the reflections and the disk.
        const int farReflection = Red(flare,340,361)-Red(off,340,361);
        const int lensEmpty = Red(flare,340,239)-Red(off,340,239);
        const auto matteOff = Draw(device.Get(),target.Get(),pass,false,false,true,mode,false,0,false,0xff858585);
        const auto matteOn = Draw(device.Get(),target.Get(),pass,true,false,true,mode,false,0,false,0xff858585);
        const auto redLight = Draw(device.Get(),target.Get(),pass,true,false,true,mode,false,0,false,0xffff4020);
        const int redHalo = Red(redLight,656,210)-36;
        const int greenHalo = int((redLight[210*Width+656]>>8)&255)-36;
        const int combined = Red(both,721,208)-Red(off,721,208);
        std::printf("MSAA=%u bloom halo=%d flare near=%d flare empty=%d combined=%d matte unchanged=%d red/green halo=%d/%d\n",
                    mode, local, flareNear, lensEmpty, combined, matteOn==matteOff, redHalo, greenHalo);
        std::printf("Far lens reflection=%d\n",farReflection);
        if (local<4 || flareNear<4 || lensEmpty || farReflection<=0 || combined<=flareNear || matteOff!=matteOn ||
            redHalo<=greenHalo*3 || Red(covered,656,210)!=36) return 1;
        const auto broadNoBloom=Draw(device.Get(),target.Get(),pass,false,false,false,mode,true);
        const auto broadBloom=Draw(device.Get(),target.Get(),pass,true,false,false,mode,true);
        const int broadGain=Red(broadBloom,480,260)-Red(broadNoBloom,480,260);
        const int darkGain=Red(broadBloom,480,540)-Red(broadNoBloom,480,540);
        std::printf("Diffuse highlight gain=%d/255, unlit region gain=%d/255\n",broadGain,darkGain);
        if (broadGain > 5 || darkGain != 0 || local < broadGain + 4) return 14;
        if (mode == D3DMULTISAMPLE_NONE) {
            const auto solar = Draw(device.Get(),target.Get(),pass,false,true,false,mode,false,0,false,0xfffff5e3,true);
            const auto cool = Draw(device.Get(),target.Get(),pass,false,true,false,mode,false,0,false,0xffecf9ff,true,true);
            const auto opaque = Draw(device.Get(),target.Get(),pass,false,true,false,mode);
            const auto belowHorizon = Draw(device.Get(),target.Get(),pass,false,true,false,mode,false,0,false,
                                           0xfffff5e3,true,false,0,float(optical_effects::EmitterProfile::Sun),-.1f);
            const auto noSolarFlare = Draw(device.Get(),target.Get(),pass,false,false,false,mode,false,0,false,0xfffff5e3,true);
            const auto blue = [](const Pixels& pixels, int x, int y) {return int(pixels[y*Width+x]&255);};
            // SolarSource's first ray runs along (0.986, 0.167), 10 px
            // vertically at a horizontal displacement of 57 px.
            const int ray = Red(solar,747,218) - Red(solar,747,194);
            const int ghost = Red(solar,637,236)-36;
            const int coldStreak = blue(cool,718,208)-blue(cool,690,236);
            std::printf("Solar ray delta=%d, aperture reflection=%d, cold streak directionality=%d\n",
                        ray,ghost,coldStreak);
            if (ray<=10 || ghost<6 || coldStreak<5 || Red(opaque,747,218)!=36 || belowHorizon!=noSolarFlare ||
                Red(solar,925,208)!=36 || Red(cool,925,208)!=36) return 11;
            Save("01-solar.bmp",solar);
            Save("02-faro-frio.bmp",cool);
            const auto horizontal = Draw(device.Get(),target.Get(),pass,false,true,false,mode,false,0,false,0,false,false,1);
            const auto diagonal = Draw(device.Get(),target.Get(),pass,false,true,false,mode,false,0,false,0,false,false,2);
            const auto horizontalOff = Draw(device.Get(),target.Get(),pass,false,false,false,mode,false,0,false,0,false,false,1);
            const auto diagonalOff = Draw(device.Get(),target.Get(),pass,false,false,false,mode,false,0,false,0,false,false,2);
            const auto green = [](const Pixels& image, int x, int y) {return int((image[y*Width+x]>>8)&255);};
            // Measure just beyond the ends of the projected tubes at 50 px
            // from the center, with a perpendicular control at the same radius.
            const int horizontalGain=green(horizontal,740,208)-green(horizontalOff,740,208);
            const int verticalGain=green(horizontal,690,258)-green(horizontalOff,690,258);
            const int diagonalGain=green(diagonal,725,243)-green(diagonalOff,725,243);
            const int perpendicularGain=green(diagonal,725,173)-green(diagonalOff,725,173);
            std::printf("Tube horizontal/off-axis=%d/%d diagonal/off-axis=%d/%d\n",
                        horizontalGain,verticalGain,diagonalGain,perpendicularGain);
            if (horizontalGain-verticalGain<6 || diagonalGain-perpendicularGain<6) return 12;
            const auto beacon = Draw(device.Get(),target.Get(),pass,false,true,false,mode,false,0,false,0xffecf9ff,true,true,0,
                                     float(optical_effects::EmitterProfile::Beacon));
            const auto brake = Draw(device.Get(),target.Get(),pass,false,true,false,mode,false,0,false,0xffecf9ff,true,true,0,
                                    float(optical_effects::EmitterProfile::Signal));
            const auto noBeacon = Draw(device.Get(),target.Get(),pass,false,true,false,mode,false,0,false,0xffecf9ff,false,false,0,
                                       float(optical_effects::EmitterProfile::Beacon));
            // SignalFlare's beacon streak follows (0.91, 0.414). Compare
            // equal-distance samples at 20 px on the outer side of the lens
            // so the inward reflections cannot brighten the control.
            const int beaconGain=blue(beacon,708,216)-36;
            const int brakeGain=blue(brake,708,216)-36;
            const int perpendicular=blue(beacon,698,190)-36;
            std::printf("Beacon vs compact signal at 20 px: %d vs %d, off-axis=%d, dark beacon=%d\n",
                        beaconGain,brakeGain,perpendicular,blue(noBeacon,708,216)-36);
            if (beaconGain-brakeGain<4 || beaconGain-perpendicular<4 || blue(noBeacon,708,216)!=36) return 13;
            Save("03-tubo-horizontal.bmp",horizontal);
            Save("04-tubo-en-perspectiva.bmp",diagonal);
            int smallestHalo = 1000000, largestHalo = 0;
            for (int offset = 0; offset < 8; ++offset) {
                const auto raw = Draw(device.Get(), target.Get(), pass, false, false, true, mode, false, offset, true);
                const auto soft = Draw(device.Get(), target.Get(), pass, true, false, true, mode, false, offset, true);
                int sum = 0;
                for (unsigned y = 167; y < 248; ++y)
                    for (unsigned x = 644; x < 741; ++x)
                        sum += Red(soft, x, y) - Red(raw, x, y);
                smallestHalo = std::min(smallestHalo, sum);
                largestHalo = std::max(largestHalo, sum);
            }
            std::printf("5px source: halo preserved at all positions, maximum/minimum energy=%.3f\n",
                        float(largestHalo)/smallestHalo);
            if (smallestHalo < 1 || float(largestHalo)/smallestHalo > 1.35f) return 9;
        }
        pass.Reset();
    }
    DestroyWindow(w);
    factory->Release();
}
