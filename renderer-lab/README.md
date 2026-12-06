# Renderer lab

This directory contains tests for video playback, display layout, presentation backends, and shadow shaders in the 32-bit PC 1.3 runtime. [Beta.3 verification](../docs/verification-1.1.0-beta.3.md)

## Standalone presentation tests

The standalone test renders a decoded BGRA frame with custom shaders in DirectX 11, DirectX 12, and Vulkan. It preserves the aspect ratio, fills unused space with black, and compares each RGBA pixel returned by the GPU with the expected result.

All 24 tests passed in a 32-bit process. Each API ran four cases on the RTX 5050 and four on the Radeon 760M. Cases include 4:3, ultrawide, portrait, and a padded 1920 × 1080 input frame rendered to a 1920 × 1200 target. The test also rejects truncated frames.

### Reproduce the test

Run these commands from `renderer-lab` with PowerShell, 32-bit LLVM-MinGW, and `VULKAN_SDK` set to the SDK directory.

```powershell
$renderSources = (Get-Location).Path
$renderScratch = Join-Path $env:TEMP 'unlimited-renderer-lab'
[void][IO.Directory]::CreateDirectory($renderScratch)
glslangValidator -V (Join-Path $renderSources 'movie.vert') -o (Join-Path $renderScratch 'movie-vs.spv')
if ($LASTEXITCODE -ne 0) { throw 'Vertex shader build failed' }
glslangValidator -V (Join-Path $renderSources 'movie.frag') -o (Join-Path $renderScratch 'movie-fs.spv')
if ($LASTEXITCODE -ne 0) { throw 'Pixel shader build failed' }
i686-w64-mingw32-clang++ -std=c++17 -Wall -Wextra -Werror -O2 -static -I (Join-Path $env:VULKAN_SDK 'Include') (Join-Path $renderSources 'test_native_movie.cpp') -ld3d11 -ld3d12 -ld3dcompiler_47 -ldxgi -o (Join-Path $renderScratch 'test_native_movie.exe')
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

Beta.4 retains the verified 4K Spanish EA opening and draws remastered movies in the flat 2D pass. [test_hevc_d3d9.cpp](test_hevc_d3d9.cpp) is a separate GPU decode test that takes a matching codec directory and a 3840 × 2160, 120 FPS MP4. It checks the first three seconds of decoded frames and reads the output texture back from the GPU. The shipped movie retains its own frame rate. [Compatible media, dependencies, and build recipe](../docs/build.md#hevc-cinematics)

The experimental [DirectX 11, DirectX 12, and Vulkan presentation backends](presentation.md) present the composed frame. Much of the game scene, HUD, and menus still runs through Direct3D 9.

## Frontend layout and title-screen tests

[test_frontend_layout.cpp](test_frontend_layout.cpp) checks responsive settings rows and title-screen geometry against a supported PC 1.3 executable fixture. The 24 title layout cases cover different aspect ratios, texture proportions, text and decoration bounds, and the feathered artwork perimeter. The game test also captured the three artworks and an in-progress fade and verified the keyboard and virtual-controller prompts. [Beta.3 verification](../docs/verification-1.1.0-beta.3.md)

## Direct3D 9 camera optics

[optical_effects.hlsl](optical_effects.hlsl) defines the highlight, blur, emitter, flare, and composite passes. The filter preserves local highlight energy while reducing the broad contribution from already bright surfaces. [optical_effects_d3d9.hpp](optical_effects_d3d9.hpp) manages the passes before rearview and HUD rendering. The runtime uses typed lights, depth queries, and the fixture positions and half-axes from compatible Rockport track data. Local emitters fade to zero at 65 world units. The directional sun uses separate visibility and optical response.

The checked-in [optical shader bytecode](optical_effects_shaders.inc) targets `ps_3_0`. Compile the six entry points `HighlightMain`, `GaussianMain`, `WideBloomMain`, `EmitterMain`, `FlareMain`, and `CompositeMain` with the Windows SDK's `fxc /T ps_3_0 /O3 /WX`. The [vehicle contact shader](vehicle_contact.hlsl) uses `VehicleContactPixel` and its own generated [bytecode header](vehicle_contact_shader.inc).

Run the synthetic test from the repository root with LLVM-MinGW. Close the game before starting the test so the test can create its own Direct3D 9 device.

```powershell
$opticsTest = Join-Path $env:TEMP 'unlimited-test-adaptive-optics.exe'
i686-w64-mingw32-clang++ -std=c++17 -Wall -Wextra -Werror -O2 -static renderer-lab/test_adaptive_optics.cpp -ld3d9 -lgdi32 -o $opticsTest
if ($LASTEXITCODE -ne 0) { throw 'Camera optics test build failed.' }
Push-Location $env:TEMP
try {
    & $opticsTest
    if ($LASTEXITCODE -ne 0) { throw 'Camera optics test failed.' }
} finally {
    Pop-Location
}
```

The test measures a compact highlight, a broad uniform highlight, solar rays, headlight streaks, tube orientation, and beacon response. It repeats the intensity checks with 4× MSAA when supported. [Beta.4 verification](../docs/verification-1.1.0-beta.4.md)

## Porting shadow effects

The inventory reads the local PC 1.3 executable's resources. It identifies 31 effects, 76 techniques, and 87 passes with the parameters, profiles, and render states applied to each pass at its initial values. Runtime values still require verification. [Vertex and pixel shader conversion](shader-conversion.md)

The `IDI_SHADOW_MAP_MESH_DEPTH_FX` and `IDI_SHADOW_MAP_MESH_FX` ports share a vertex transformation. The DirectX 11 test compares both outputs with the original effects, including perspective depth, occlusion, and write masks. All three HLSL entry points also compile to DXIL and validated SPIR-V for Vulkan 1.1.

Run the inventory and comparison tests from `renderer-lab` with 32-bit LLVM-MinGW and the DirectX runtimes installed. Set `$gameExe` to your installed PC 1.3 executable.

```powershell
$gameExe = 'C:/Games/Need for Speed Most Wanted/speed.exe'
$effectScratch = Join-Path $env:TEMP 'unlimited-effects'
[void][IO.Directory]::CreateDirectory($effectScratch)
$inventory = Join-Path $effectScratch 'inspect_legacy_effects.exe'
$shadowTest = Join-Path $effectScratch 'test_shadow_mesh_d3d11.exe'
i686-w64-mingw32-clang++ -std=c++17 -Wall -Wextra -Werror -O2 -static -municode inspect_legacy_effects.cpp -ld3dx9_43 -ld3d9 -o $inventory
if ($LASTEXITCODE -ne 0) { throw 'Inventory tool build failed' }
& $inventory $gameExe
if ($LASTEXITCODE -ne 0) { throw 'Could not read the effects' }
i686-w64-mingw32-clang++ -std=c++17 -Wall -Wextra -Werror -O2 -static -municode test_shadow_mesh_d3d11.cpp -ld3d9 -ld3dx9_43 -ld3d11 -ld3dcompiler_47 -ldxgi -o $shadowTest
if ($LASTEXITCODE -ne 0) { throw 'Shadow test build failed' }
& $shadowTest $gameExe shadow_mesh.hlsl
if ($LASTEXITCODE -ne 0) { throw 'Shadow comparison failed' }
```
