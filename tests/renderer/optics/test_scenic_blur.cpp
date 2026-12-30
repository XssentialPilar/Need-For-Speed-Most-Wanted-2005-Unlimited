#include "../../../src/renderer/optics/scenic_blur_d3d9.hpp"
#include "../../../src/renderer/ambient/ambient_occlusion_d3d9.hpp"
#include <cmath>

using movie_pass::Com;
using movie_pass::Require;

int main() try {
    constexpr UINT width = 1920, height = 1200;
    constexpr D3DCOLOR foreground = 0xffe03010, sky = 0xff507fb0, outside = 0xffb030b0;
    constexpr ambient_occlusion::Camera camera{0.95f, 0.61f, 1.00005f, -0.5f};
    const auto rawDepth = [&](float distance) { return camera.depthScale + camera.depthOffset / distance; };
    const HWND window = CreateWindowW(L"STATIC", L"", WS_POPUP, 0, 0, 48, 48,
                                      nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    if (!window) throw std::runtime_error("Scenic blur test window unavailable");
    Com<IDirect3D9Ex> api;
    Require(Direct3DCreate9Ex(D3D_SDK_VERSION,api.Put()), "Create test factory");
    D3DPRESENT_PARAMETERS pp{};
    pp.Windowed = TRUE;
    pp.BackBufferWidth = pp.BackBufferHeight = 48;
    pp.hDeviceWindow = window;
    pp.SwapEffect = D3DSWAPEFFECT_DISCARD;
    Com<IDirect3DDevice9> device;
    Require(api->CreateDevice(0, D3DDEVTYPE_HAL, window, D3DCREATE_SOFTWARE_VERTEXPROCESSING, &pp, device.Put()), "Create test device");
    D3DADAPTER_IDENTIFIER9 id{};
    Require(api->GetAdapterIdentifier(0, 0, &id), "Read test adapter");
    std::printf("GPU: %s\n", id.Description);

    Com<IDirect3DTexture9> depthTexture;
    Com<IDirect3DSurface9> color, multisampled, resolved, depth, readback;
    constexpr auto format = D3DFMT_A8R8G8B8;
    Require(device->CreateRenderTarget(width,height,format,D3DMULTISAMPLE_NONE,0,FALSE,color.Put(),nullptr), "Create color");
    Require(device->CreateOffscreenPlainSurface(width,height,format,D3DPOOL_SYSTEMMEM,readback.Put(),nullptr), "Create staging");
    Require(device->CreateTexture(width,height,1,D3DUSAGE_DEPTHSTENCIL,ambient_occlusion::readableDepth,
                                  D3DPOOL_DEFAULT,depthTexture.Put(),nullptr), "Create camera depth");
    Require(depthTexture->GetSurfaceLevel(0,depth.Put()), "Get camera depth");
    Require(device->SetRenderTarget(0,color.Get()), "Set color");
    Require(device->SetDepthStencilSurface(depth.Get()), "Set depth");
    const bool supportsMsaa = SUCCEEDED(api->CheckDeviceMultiSampleType(0,D3DDEVTYPE_HAL,format,TRUE,
                                                                       D3DMULTISAMPLE_4_SAMPLES,nullptr));
    if (supportsMsaa) {
        Require(device->CreateRenderTarget(width,height,format,D3DMULTISAMPLE_4_SAMPLES,0,
                                           FALSE,multisampled.Put(),nullptr), "Create 4x MSAA color");
        Require(device->CreateRenderTarget(width,height,format,D3DMULTISAMPLE_NONE,0,
                                           FALSE,resolved.Put(),nullptr), "Create MSAA resolve target");
    }
    scenic_blur::Pass pass;
    optical_effects::Pass optics;
    ambient_occlusion::Pass ambient;
    std::vector<DWORD> original, current;
    for (const D3DVIEWPORT9 view : {D3DVIEWPORT9{0,0,width,height,0,1}, D3DVIEWPORT9{67,31,1055,683,0,1},
                                  D3DVIEWPORT9{63,29,1697,715,0,1}}) {
        const auto paint = [](UINT l, UINT t, UINT r, UINT b) { return D3DRECT{LONG(l),LONG(t),LONG(r),LONG(b)}; };
        const UINT middle = view.Y + view.Height / 2;
        const UINT nearRoad = view.Y + 3 * view.Height / 4;
        const UINT skyEdge = view.Y + view.Height / 6;
        const UINT nearLeft = view.X + view.Width / 4, nearRight = nearLeft + 43;
        const UINT lightX = view.X + 3 * view.Width / 4, lightY = skyEdge + (middle - skyEdge) / 2;
        const auto area = paint(view.X, view.Y, view.X + view.Width, view.Y + view.Height);
        const auto skyArea = paint(view.X, view.Y, view.X + view.Width, skyEdge);
        const auto object = paint(nearLeft, skyEdge + 3, nearRight, middle + 4);
        const auto middleLayer = paint(view.X, middle, view.X + view.Width, nearRoad);
        const auto roadLayer = paint(view.X, nearRoad, view.X + view.Width, view.Y + view.Height);
        const auto lightArea = paint(lightX - 26, lightY - 12, lightX + 27, lightY + 13);
        const auto light = paint(lightX, lightY - 8, lightX + 1, lightY + 9);
        const auto clearScene = [&](bool writeDepth) {
            const DWORD flags = D3DCLEAR_TARGET | (writeDepth ? D3DCLEAR_ZBUFFER : 0);
            const D3DVIEWPORT9 surface{0,0,width,height,0,1};
            Require(device->SetViewport(&surface), "Configure test surface");
            Require(device->Clear(0,nullptr,flags,outside,0.999f,0), "Clear whole surface");
            Require(device->Clear(1,&area,flags,0xff464646,rawDepth(270.f),0), "Clear viewport");
            for (UINT x = view.X; x < view.X + view.Width; x += 4) {
                const auto stripe = paint(x, skyEdge, std::min<UINT>(view.X + view.Width, x + 2), view.Y + view.Height);
                Require(device->Clear(1,&stripe,D3DCLEAR_TARGET,0x91afafaf,0,0), "Draw facade/road detail");
            }
            Require(device->Clear(1,&lightArea,D3DCLEAR_TARGET,0xff464646,0,0), "Draw distant light background");
            Require(device->Clear(1,&light,D3DCLEAR_TARGET,0xffffffff,0,0), "Draw distant one-pixel light");
            Require(device->Clear(1,&skyArea,flags,sky,1.f,0), "Draw clear sky");
            Require(device->Clear(1,&object,flags,foreground,rawDepth(8.f),0), "Draw foreground silhouette");
            if (writeDepth) {
                Require(device->Clear(1,&middleLayer,D3DCLEAR_ZBUFFER,0,rawDepth(116.f),0), "Draw middle layer");
                Require(device->Clear(1,&roadLayer,D3DCLEAR_ZBUFFER,0,rawDepth(38.f),0), "Draw focused road");
                Require(device->Clear(1,&object,flags,foreground,rawDepth(8.f),0), "Restore foreground depth");
            }
            Require(device->SetViewport(&view), "Set camera viewport");
        };
        const auto readPixels = [&](IDirect3DSurface9* target, bool msaa, std::vector<DWORD>& data) {
            if (msaa) {
                Require(device->StretchRect(target,nullptr,resolved.Get(),nullptr,D3DTEXF_NONE), "Resolve MSAA output");
                target = resolved.Get();
            }
            Require(device->GetRenderTargetData(target, readback.Get()), "Read scenic blur output");
            D3DLOCKED_RECT locked{};
            Require(readback->LockRect(&locked,nullptr,D3DLOCK_READONLY), "Map test pixels");
            data.resize(width*height);
            for (UINT y=0; y<height; ++y) {
                const auto* row = static_cast<const BYTE*>(locked.pBits) + y*locked.Pitch;
                std::memcpy(data.data()+y*width,row,width*sizeof(DWORD));
            }
            Require(readback->UnlockRect(), "Unmap test pixels");
        };
        Require(device->SetRenderTarget(0,color.Get()), "Set test target");
        Require(device->SetDepthStencilSurface(depth.Get()), "Set test depth");
        if (!view.X && !view.Y) {
            using camera_treatment::ColorProfile;
            if (camera_treatment::World360Correction(false, ColorProfile::Original) ||
                camera_treatment::World360Correction(true, ColorProfile::NeoGrave) ||
                camera_treatment::World360Correction(true, ColorProfile::MrReal))
                throw std::runtime_error("Xbox correction leaked to a different profile");
            camera_treatment::Settings grade{};
            grade.world360Desaturation = camera_treatment::World360Correction(true, ColorProfile::Original);
            Require(device->Clear(0,nullptr,D3DCLEAR_TARGET,0xffdcb428,0,0), "Draw World360 color");
            Require(device->BeginScene(), "Begin World360 grade");
            const auto graded = optics.Draw(device.Get(),false,nullptr,0,{},grade);
            Require(device->EndScene(), "End World360 grade");
            readPixels(color.Get(), false, current);
            const auto value = current[width*height/2];
            const int r = (value >> 16) & 255, g = (value >> 8) & 255, b = value & 255;
            const float luminanceDrift = (r - 220)*0.2126f + (g - 180)*0.7152f + (b - 40)*0.0722f;
            std::printf("grade World360 rgb=%d/%d/%d luma drift=%.3f\n",r,g,b,luminanceDrift);
            if (graded != S_OK || std::abs(luminanceDrift) > 1.f || std::abs((r-b) - 165.6f) > 1.f)
                throw std::runtime_error("World360 grade missed chroma or luminance target");

            // A vertical ridge pattern behind a red foreground post. Test
            // geometry past the old cutoff and scenery with no depth writes.
            for (const float distance : {270.f, 2600.f, 4800.f, 8000.f, 0.f}) {
                clearScene(true);
                const auto mountains = paint(view.X, skyEdge, view.X + view.Width, middle);
                Require(device->Clear(1,&mountains,D3DCLEAR_ZBUFFER,0,distance ? rawDepth(distance) : 1.f,0),
                        "Set ridge depth");
                Require(device->Clear(1,&object,D3DCLEAR_ZBUFFER,0,rawDepth(8.f),0), "Restore post depth");
                Require(device->BeginScene(), "Begin mountain draw");
                const auto drawn = pass.Draw(device.Get(),color.Get(),depth.Get(),depthTexture.Get(),
                                             camera,scenic_blur::Mode::Adaptive);
                Require(device->EndScene(), "End mountain draw");
                readPixels(color.Get(),false,current);
                const auto pixel = [&](UINT x) { return current[lightY*width+x]; };
                const int delta = int(pixel(800)&255) - int(pixel(802)&255);
                std::printf("mountain %.0fm (0=clear) contrast=%d/105\n",distance,delta);
                const auto edge = pixel(nearLeft-1);
                if (drawn != S_OK || pixel(nearLeft) != foreground || pixel(nearRight-1) != foreground ||
                    std::abs(int(edge>>16&255) - int(edge&255)) > 1 || std::abs(delta) > (distance==270.f ? 82 : 45))
                    throw std::runtime_error("Ridge stayed sharp or bled into the foreground");
            }
        }
        if (!view.X && !view.Y) {
            // Exercise the installed composition order together. Timestamps
            // and CPU waits exist only in this standalone test harness.
            clearScene(true);
            auto compose = [&] {
                camera_treatment::Settings grade{};
                grade.world360Desaturation = camera_treatment::World360Correction(true, camera_treatment::ColorProfile::Original);
                const auto ao = ambient.Draw(device.Get(),depthTexture.Get(),camera,ambient_occlusion::Method::Horizon);
                const auto disk = pass.Draw(device.Get(),color.Get(),depth.Get(),depthTexture.Get(),camera,scenic_blur::Mode::Adaptive);
                const auto optical = optics.Draw(device.Get(),true,nullptr,0,{},grade);
                if (ao != S_OK || disk != S_OK || optical != S_OK) throw std::runtime_error("Combined camera missed a pass");
            };
            Require(device->BeginScene(),"Begin combined camera");
            compose();
            Require(device->EndScene(),"End combined camera");
            Com<IDirect3DQuery9> begin, end, frequency, disjoint;
            if (SUCCEEDED(device->CreateQuery(D3DQUERYTYPE_TIMESTAMP,begin.Put())) &&
                SUCCEEDED(device->CreateQuery(D3DQUERYTYPE_TIMESTAMP,end.Put())) &&
                SUCCEEDED(device->CreateQuery(D3DQUERYTYPE_TIMESTAMPFREQ,frequency.Put())) &&
                SUCCEEDED(device->CreateQuery(D3DQUERYTYPE_TIMESTAMPDISJOINT,disjoint.Put()))) {
                auto wait = [&](IDirect3DQuery9* query,auto& out) {
                    const auto deadline = GetTickCount64()+3000;
                    HRESULT result;
                    while ((result=query->GetData(&out,sizeof(out),D3DGETDATA_FLUSH))==S_FALSE &&
                           GetTickCount64()<deadline) Sleep(1);
                    return result==S_OK;
                };
                constexpr int frames = 24;
                for(int trial=0;trial<3;++trial) {
                    clearScene(true);
                    Require(device->BeginScene(),"Begin camera batch");
                    Require(disjoint->Issue(D3DISSUE_BEGIN),"Begin timestamps");
                    Require(frequency->Issue(D3DISSUE_END),"Timestamp frequency");
                    Require(begin->Issue(D3DISSUE_END),"Timestamp begin");
                    for(int i=0;i<frames;++i) compose();
                    Require(end->Issue(D3DISSUE_END),"Timestamp end");
                    Require(disjoint->Issue(D3DISSUE_END),"End timestamps");
                    Require(device->EndScene(),"End camera batch");
                    UINT64 t0{},t1{},hz{};
                    BOOL invalid{};
                    if (wait(disjoint.Get(),invalid) && !invalid && wait(frequency.Get(),hz) && hz &&
                        wait(begin.Get(),t0) && wait(end.Get(),t1) && t1>t0)
                        std::printf("combined HBAO DX9 + adaptive disk + World360 + bloom %d frames %.3f ms/frame\n",
                                    frames,1000.*double(t1-t0)/double(hz)/frames);
                }
            }
            pass.Reset();
            ambient.Reset();
            optics.Reset();
        }
        const UINT grooveX = view.X + view.Width / 2;
        const UINT sampleY = view.Y + view.Height / 2;
        const auto groove = paint(grooveX, sampleY - 12, grooveX + 1, sampleY + 13);
        const auto painted = paint(grooveX + 34, sampleY - 12, grooveX + 35, sampleY + 13);
        for (const auto method : {ambient_occlusion::Method::SSAO, ambient_occlusion::Method::GTAO,
                                  ambient_occlusion::Method::Horizon, ambient_occlusion::Method::Adaptive}) {
            constexpr DWORD flags = D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER;
            const D3DVIEWPORT9 surface{0,0,width,height,0,1};
            Require(device->SetViewport(&surface), "Set geometric detail fixture surface");
            Require(device->Clear(0,nullptr,flags,outside,1.f,0), "Clear geometric detail fixture");
            Require(device->Clear(1,&area,flags,0xffd0d0d0,rawDepth(16.f),0), "Draw flat stone");
            Require(device->Clear(1,&groove,D3DCLEAR_ZBUFFER,0,rawDepth(16.055f),0), "Cut one-pixel geometric recess");
            Require(device->Clear(1,&painted,D3DCLEAR_TARGET,0xff8c8c8c,0,0), "Paint a line on flat stone");
            Require(device->Clear(1,&skyArea,flags,sky,1.f,0), "Draw geometric fixture sky");
            Require(device->SetViewport(&view), "Set geometric detail viewport");
            Require(device->BeginScene(), "Begin ambient detail draw");
            const auto result = ambient.Draw(device.Get(),depthTexture.Get(),camera,method);
            Require(device->EndScene(), "End ambient detail draw");
            if (result != S_OK) Require(FAILED(result) ? result : E_FAIL, "Draw ambient detail");
            readPixels(color.Get(), false, current);
            const auto at = [&](UINT x, UINT y) { return current[y*width+x]; };
            const auto recess = unsigned(at(grooveX,sampleY) & 255);
            std::printf("AO geometric recess %lux%lu method=%u recess=%u flat=%lu painted=%lu\n",
                        view.Width, view.Height, unsigned(method), recess,
                        at(grooveX-10,sampleY)&255, at(grooveX+34,sampleY)&255);
            if (recess >= 193 || at(grooveX-10,sampleY) != 0xffd0d0d0 ||
                at(grooveX+34,sampleY) != 0xff8c8c8c || at(grooveX,skyEdge-1) != sky)
                throw std::runtime_error("Contact shading must resolve the recess and preserve flat albedo and sky");
        }
        if (!view.X && !view.Y) {
            // Broad contact wider than the detail shader's five-pixel reach.
            const auto stepArea = paint(0,0,width/2,height);
            for (auto method : {ambient_occlusion::Method::Horizon, ambient_occlusion::Method::Adaptive}) {
                const auto drawContact = [&](float strength) {
                    Require(device->Clear(0,nullptr,D3DCLEAR_TARGET|D3DCLEAR_ZBUFFER,0xffd0d0d0,rawDepth(16.f),0),"Draw wall");
                    Require(device->Clear(1,&stepArea,D3DCLEAR_ZBUFFER,0,rawDepth(15.45f),0),"Raise ledge");
                    Require(device->BeginScene(), "Begin native AO");
                    const auto hr = ambient.Draw(device.Get(),depthTexture.Get(),camera,method,nullptr,strength);
                    Require(device->EndScene(), "End native AO");
                    if (hr != (strength ? S_OK : S_FALSE)) throw std::runtime_error("Native AO skipped");
                    readPixels(color.Get(),false,current);
                    unsigned sum = 0;
                    for (UINT y=550; y<650; ++y) sum += current[y*width+width/2+10] & 255;
                    if (current[600*width+width/2+220] != 0xffd0d0d0)
                        throw std::runtime_error("AO darkened an isolated flat surface");
                    return sum;
                };
                const auto off = drawContact(0.f), half = drawContact(0.5f), full = drawContact(1.f);
                const auto reference = current;
                const auto repeated = drawContact(1.f);
                std::printf("native AO method=%u ledge=%.2f/%.2f/%.2f\n",unsigned(method),off/100.,half/100.,full/100.);
                if (off != 20800 || off <= half || half <= full || full != repeated || current != reference)
                    throw std::runtime_error("Native AO unstable or intensity ignored");
            }
        }
        clearScene(true);
        for (const bool msaa : {false,true}) {
            if (msaa && !supportsMsaa) continue;
            auto* target = msaa ? multisampled.Get() : color.Get();
            auto* attachedDepth = msaa ? nullptr : depth.Get();
            if (msaa) {
                Require(device->SetDepthStencilSurface(nullptr), "Detach depth for color resolve test");
                Require(device->SetRenderTarget(0,target), "Bind MSAA target");
                clearScene(false);
            }
            readPixels(target, msaa, original);
            for (const auto mode : {scenic_blur::Mode::Off, scenic_blur::Mode::Adaptive,
                                    scenic_blur::Mode::Soft, scenic_blur::Mode::Cinematic}) {
                clearScene(!msaa);
                Require(device->BeginScene(), "Begin camera scene");
                const auto result = pass.Draw(device.Get(),target,attachedDepth,depthTexture.Get(),camera,mode);
                Require(device->EndScene(), "End camera scene");
                const bool off = mode == scenic_blur::Mode::Off;
                if (result != (off ? S_FALSE : S_OK)) Require(FAILED(result) ? result : E_FAIL, "Submit scenic blur");
                Com<IDirect3DSurface9> restored;
                D3DVIEWPORT9 restoredView{};
                if (!msaa) Require(device->GetDepthStencilSurface(restored.Put()), "Restore depth attachment");
                Require(device->GetViewport(&restoredView), "Restore camera viewport");
                if (restored.Get() != attachedDepth || restoredView.X != view.X || restoredView.Y != view.Y ||
                    restoredView.Width != view.Width || restoredView.Height != view.Height)
                    throw std::runtime_error("Scene draw state changed");
                readPixels(target, msaa, current);
                double farDifference = 0, midDifference = 0;
                std::array<double, 2> farShade{};
                std::array<unsigned, 2> farCount{};
                unsigned midCount = 0;
                for (UINT y=0; y<height; ++y) for (UINT x=0; x<width; ++x) {
                    const DWORD pixel = current[y*width+x], before = original[y*width+x];
                    const bool inView = x >= view.X && x < view.X + view.Width && y >= skyEdge && y < view.Y + view.Height;
                    const bool nearObject = x >= nearLeft && x < nearRight && y >= skyEdge + 3 && y < middle + 4;
                    if (off || !inView || nearObject || y >= nearRoad) {
                        if (pixel != before) throw std::runtime_error("Scenic blur changed protected pixels");
                        continue;
                    }
                    const int red = int(pixel >> 16 & 255), green = int(pixel >> 8 & 255), blue = int(pixel & 255);
                    if (std::abs(red-green) > 1 || std::abs(green-blue) > 1 || (pixel >> 24) != (before >> 24))
                        throw std::runtime_error("Sky or foreground color leaked into the background");
                    if (y < middle) {
                        const bool nearLight = std::abs(int(x) - int(lightX)) < 35 && std::abs(int(y) - int(lightY)) < 20;
                        if (nearLight) continue;
                        const unsigned phase = (before & 255) == 175;
                        farShade[phase] += blue;
                        ++farCount[phase];
                        farDifference += std::abs(blue - int(before & 255));
                    } else {
                        midDifference += std::abs(blue - int(before & 255));
                        ++midCount;
                    }
                }
                if (off) continue;
                farDifference /= farCount[0] + farCount[1];
                midDifference /= midCount;
                const double contrast = (farShade[1] / farCount[1] - farShade[0] / farCount[0]) / 105.0;
                const int lightCenter = int(current[lightY*width+lightX] & 255);
                int lightNeighbor = 0;
                for (UINT x = lightX + 1; x <= lightX + 8; ++x)
                    lightNeighbor = std::max(lightNeighbor, int(current[lightY*width+x] & 255));
                std::printf("%lux%lu at %lu,%lu samples=%u mode=%u distant=%.2f mid=%.2f contrast=%.2f light=%d/%d\n",
                             view.Width, view.Height, view.X, view.Y, msaa ? 4u : 1u, unsigned(mode),
                             farDifference, midDifference, contrast, lightCenter, lightNeighbor);
                if (farDifference < 6 || farDifference < midDifference * 1.4)
                    throw std::runtime_error("Expected stronger softening as depth increases");
                const double minimumContrast = mode == scenic_blur::Mode::Cinematic ? 0.36 : 0.48;
                if (contrast < minimumContrast || contrast > 0.86)
                    throw std::runtime_error("Distant fine detail should soften and remain visible");
                if (lightCenter < 135 || lightCenter >= 245 || lightNeighbor < 75)
                    throw std::runtime_error("A thin distant highlight should retain its core and spread locally");
                const UINT tailOffset = mode == scenic_blur::Mode::Cinematic ? 4 : 2;
                if ((current[lightY*width+lightX+tailOffset] & 255) <= 71)
                    throw std::runtime_error("The distance blur should yield a continuous visible optical falloff");
            }

            const UINT roadY = nearRoad + 25;
            const auto roadPatch = paint(lightX - 35, roadY - 12, lightX + 36, roadY + 13);
            const auto roadLight = paint(lightX, roadY - 8, lightX + 1, roadY + 9);
            const auto drawMotionScene = [&] {
                clearScene(!msaa);
                Require(device->Clear(1,&roadPatch,D3DCLEAR_TARGET,0xff464646,0,0), "Draw near road patch");
                Require(device->Clear(1,&roadLight,D3DCLEAR_TARGET,0xffffffff,0,0), "Draw near road light");
            };
            drawMotionScene();
            readPixels(target, msaa, original);
            double normalSpread = 0;
            for (float nitrous : {0.f, 1.f}) {
                drawMotionScene();
                camera_treatment::Settings motion{};
                motion.panX = 0.042f;
                motion.blur = 1.f;
                motion.maximumTrail = 0.025f;
                motion.motionScale = 1.f;
                motion.nitrous = nitrous;
                Require(device->BeginScene(), "Begin motion blur scene");
                Require(optics.Draw(device.Get(),false,nullptr,0,{},motion,{depthTexture.Get(),camera}), "Draw motion blur");
                Require(device->EndScene(), "End motion blur scene");
                readPixels(target, msaa, current);
                int tail = 0, farTail = 0, moment = 0, farMoment = 0, previous = 255;
                for (int i = 1; i <= 16; ++i) {
                    const int level = int(current[roadY*width+lightX-i] & 255);
                    const int farLevel = int(current[lightY*width+lightX-i] & 255);
                    tail += level - 70;
                    farTail += farLevel - 70;
                    moment += i * (level - 70);
                    farMoment += i * (farLevel - 70);
                    if (i > 1 && level > previous + 2)
                        throw std::runtime_error("Motion trail contains a separated copy of the light");
                    previous = level;
                }
                for (UINT y=0; y<height; ++y) for (UINT x=0; x<width; ++x) {
                    const DWORD before = original[y*width+x], after = current[y*width+x];
                    const bool inView = x >= view.X && x < view.X + view.Width && y >= skyEdge && y < view.Y + view.Height;
                    if ((!inView && after != before) || (after >> 24) != (before >> 24))
                        throw std::runtime_error("Motion blur touched the sky, alpha or another viewport");
                }
                const double spread = double(moment) / std::max(1, tail);
                const double farSpread = double(farMoment) / std::max(1, farTail);
                std::printf("motion %lux%lu samples=%u boost=%.0f near=%.2f far=%.2f\n",
                            view.Width, view.Height, msaa ? 4u : 1u, nitrous, spread, farSpread);
                if (tail < 7 || farSpread + 0.3 >= spread)
                    throw std::runtime_error("Motion exposure should travel farther on near geometry");
                if (nitrous > 0.f && spread <= normalSpread + 0.45)
                    throw std::runtime_error("Nitrous should extend motion blur with chromatic aberration disabled");
                normalSpread = spread;
            }
        }
    }
    return 0;
} catch (const std::exception& error) {
    std::fprintf(stderr, "%s\n", error.what());
    return 1;
}
