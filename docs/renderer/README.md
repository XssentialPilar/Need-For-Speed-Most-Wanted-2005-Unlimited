# Renderer lab

The [renderer tests](../../tests/renderer/) cover video playback, display layout, presentation backends, and shadow shaders in the 32-bit PC 1.3 runtime. The [renderer source](../../src/renderer/) includes shader generators and the compiled bytecode used in regular builds. [Beta.3 verification](../verification-1.1.0-beta.3.md)

## Standalone presentation tests

The standalone test renders a decoded BGRA frame with custom shaders in DirectX 11, DirectX 12, and Vulkan. It preserves the aspect ratio, fills unused space with black, and compares each RGBA pixel returned by the GPU with the expected result.

All 24 tests passed in a 32-bit process. Each API ran four cases on the RTX 5050 and four on the Radeon 760M. Cases include 4:3, ultrawide, portrait, and a padded 1920 × 1080 input frame rendered to a 1920 × 1200 target. The test also rejects truncated frames.

### Reproduce the test

Run these commands from `tests/renderer` with PowerShell, 32-bit LLVM-MinGW, and `VULKAN_SDK` set to the SDK directory.

```powershell
$renderSources = (Get-Location).Path
$renderScratch = Join-Path $env:TEMP 'unlimited-renderer-lab'
[void][IO.Directory]::CreateDirectory($renderScratch)
glslangValidator -V (Join-Path $renderSources 'presentation/movie.vert') -o (Join-Path $renderScratch 'movie-vs.spv')
if ($LASTEXITCODE -ne 0) { throw 'Vertex shader build failed' }
glslangValidator -V (Join-Path $renderSources 'presentation/movie.frag') -o (Join-Path $renderScratch 'movie-fs.spv')
if ($LASTEXITCODE -ne 0) { throw 'Pixel shader build failed' }
i686-w64-mingw32-clang++ -std=c++17 -Wall -Wextra -Werror -O2 -static -I (Join-Path $env:VULKAN_SDK 'Include') (Join-Path $renderSources 'presentation/test_native_movie.cpp') -ld3d11 -ld3d12 -ld3dcompiler_47 -ldxgi -o (Join-Path $renderScratch 'test_native_movie.exe')
if ($LASTEXITCODE -ne 0) { throw 'Test build failed' }
Push-Location -LiteralPath $renderScratch
try {
    .\test_native_movie.exe
    if ($LASTEXITCODE -ne 0) { throw 'GPU test failed' }
} finally {
    Pop-Location
}
```

## Video playback in the game

The PC 1.3 renderer draws cutscenes through Direct3D 9. The runtime reuses upload and rendering objects between frames. It accepts validated EA VP6 replacements under `MOVIES_HD` and can pair a localized VP6 with an HEVC MP4 in `MOVIES_HEVC`. The MP4 supplies video and the localized VP6 supplies audio and fallback playback.

The 4K remastered movies use the selected modern API to draw the HEVC texture without CPU readback. DXVA2 handles decoding and the original VP6 stream supplies audio. [test_hevc_d3d9.cpp](../../tests/renderer/presentation/test_hevc_d3d9.cpp) checks the first three seconds of a 3840 × 2160, 120 FPS MP4 using a matching codec directory. [Compatible media, dependencies, and build recipe](../build.md#hevc-cinematics)

The experimental [DirectX 11, DirectX 12, and Vulkan backends](presentation.md) present the frame and run dedicated passes for cinematics and camera effects. Much of the game scene, HUD, and menus still runs through Direct3D 9.

## Frontend layout and title-screen tests

[test_frontend_layout.cpp](../../tests/ui/test_frontend_layout.cpp) checks responsive settings rows and title-screen geometry against a supported PC 1.3 executable fixture. The 24 title layout cases cover different aspect ratios, texture proportions, text and decoration bounds, and the feathered artwork perimeter. The game test also captured the three artworks and an in-progress fade and verified the keyboard and virtual-controller prompts. [Beta.3 verification](../verification-1.1.0-beta.3.md)

## Direct3D 9 camera optics

The camera treatment projects the engine's world-space camera velocity and uses scene depth to scale the resulting exposure at each pixel. One filter handles normal driving and nitrous, with sample spacing based on the actual pixel travel and weights that reject depth discontinuities. The exposure stays independent of frame rate, tapers around the chase-car focus, and uses a shorter color-guided exposure when readable depth is unavailable. The scene supplies camera velocity, so independently moving objects do not have their own velocity fields. [Camera exposure reconstruction](https://developer.nvidia.com/gpugems/gpugems3/part-iv-image-effects/chapter-27-motion-blur-post-processing-effect) · [Feature-aware filtering](https://research.nvidia.com/sites/default/files/pubs/2013-11_A-Fast-and/Guertin2013MotionBlur-small.pdf)

Camera treatment and the Direct3D 9 optics can share one capture and final composite. In a synthetic 1920 × 1200 test on the RTX 5050 Laptop GPU, treatment and Bloom took 0.381 ms per frame together and 0.472 ms in separate passes, using the median of three 96-frame GPU timestamp runs. The test also checked 4× MSAA, stationary and moving views, and identical output after rebuilding the effect resources. The 32-bit runtime returned to the course with Xbox 360 color treatment and velocity blur active. [Direct3D 9 timestamp queries](https://learn.microsoft.com/en-us/windows/win32/direct3d9/d3dquerytype)

## Frame pacing and cubemap updates

The frame limiter preserves fractional clock ticks, adapts its wake margin to normal timer latency, and restarts its deadline after a display transition. The Windows timing APIs are queried on the render thread. [High-resolution waitable timers](https://learn.microsoft.com/en-us/windows/win32/api/synchapi/nf-synchapi-createwaitabletimerexw) · [Performance counter](https://learn.microsoft.com/en-us/windows/win32/sysinfo/acquiring-high-resolution-time-stamps)

The High reflection comparison alternated full and staggered cubemaps during one moving Rockport session at 1920 × 1200 on the RTX 5050 Laptop GPU, with the Xbox 360 renderer selected and uncapped presentation. Each mode contributed 570 measured frames. Full updates averaged 129.12 FPS with a 10.576 ms p99 frame time. Staggered updates averaged 144.14 FPS with a 9.496 ms p99. This comparison measures the reflection change in one workload, with the same cubemap face resolution, shadows and camera effects.

[optical_effects.hlsl](../../src/renderer/optics/optical_effects.hlsl) defines the highlight, blur, emitter, flare, and composite passes. The filter preserves local highlight energy while reducing the broad contribution from already bright surfaces. [optical_effects_d3d9.hpp](../../src/renderer/optics/optical_effects_d3d9.hpp) manages the passes before rearview and HUD rendering. The runtime uses typed lights, depth queries, and the fixture positions and half-axes from compatible Rockport track data. Local emitters fade to zero at 65 world units. The directional sun uses separate visibility and optical response.

The checked-in [optical shader bytecode](../../src/renderer/optics/optical_effects_shaders.inc) targets `ps_3_0`. Compile the six entry points `HighlightMain`, `GaussianMain`, `WideBloomMain`, `EmitterMain`, `FlareMain`, and `CompositeMain` with the Windows SDK's `fxc /T ps_3_0 /O3 /WX`. The [vehicle contact shader](../../src/renderer/lighting/vehicle_contact.hlsl) uses `VehicleContactPixel` and its own generated [bytecode header](../../src/renderer/lighting/vehicle_contact_shader.inc).

Run the synthetic test from the repository root with LLVM-MinGW. Close the game before starting the test so the test can create its own Direct3D 9 device.

```powershell
$opticsTest = Join-Path $env:TEMP 'unlimited-test-adaptive-optics.exe'
i686-w64-mingw32-clang++ -std=c++17 -Wall -Wextra -Werror -O2 -static tests/renderer/optics/test_adaptive_optics.cpp -ld3d9 -lgdi32 -o $opticsTest
if ($LASTEXITCODE -ne 0) { throw 'Camera optics test build failed.' }
Push-Location $env:TEMP
try {
    & $opticsTest
    if ($LASTEXITCODE -ne 0) { throw 'Camera optics test failed.' }
} finally {
    Pop-Location
}
```

The test measures a compact highlight, a broad uniform highlight, solar rays, headlight streaks, tube orientation, and beacon response. It repeats the intensity checks with 4× MSAA when supported. [1.1.0 verification](../verification-1.1.0.md)

## Porting shadow effects

The inventory reads the local PC 1.3 executable's resources. It identifies 31 effects, 76 techniques, and 87 passes with the parameters, profiles, and render states applied to each pass at its initial values. Runtime values still require verification. [Vertex and pixel shader conversion](shader-conversion.md)

The `IDI_SHADOW_MAP_MESH_DEPTH_FX` and `IDI_SHADOW_MAP_MESH_FX` ports share a vertex transformation. The DirectX 11 test compares both outputs with the original effects, including perspective depth, occlusion, and write masks. All three HLSL entry points also compile to DXIL and validated SPIR-V for Vulkan 1.1.

Run the inventory and comparison tests from `tests/renderer` with 32-bit LLVM-MinGW and the DirectX runtimes installed. Set `$gameExe` to your installed PC 1.3 executable.

```powershell
$gameExe = 'C:/Games/Need for Speed Most Wanted/speed.exe'
$effectScratch = Join-Path $env:TEMP 'unlimited-effects'
[void][IO.Directory]::CreateDirectory($effectScratch)
$inventory = Join-Path $effectScratch 'inspect_legacy_effects.exe'
$shadowTest = Join-Path $effectScratch 'test_shadow_mesh_d3d11.exe'
i686-w64-mingw32-clang++ -std=c++17 -Wall -Wextra -Werror -O2 -static -municode legacy/inspect_legacy_effects.cpp -ld3dx9_43 -ld3d9 -o $inventory
if ($LASTEXITCODE -ne 0) { throw 'Inventory tool build failed' }
& $inventory $gameExe
if ($LASTEXITCODE -ne 0) { throw 'Could not read the effects' }
i686-w64-mingw32-clang++ -std=c++17 -Wall -Wextra -Werror -O2 -static -municode legacy/test_shadow_mesh_d3d11.cpp -ld3d9 -ld3dx9_43 -ld3d11 -ld3dcompiler_47 -ldxgi -o $shadowTest
if ($LASTEXITCODE -ne 0) { throw 'Shadow test build failed' }
& $shadowTest $gameExe legacy/shadow_mesh.hlsl
if ($LASTEXITCODE -ne 0) { throw 'Shadow comparison failed' }
```
