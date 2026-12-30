# PC 1.3 compatibility, display and driving checks

These instructions reproduce the [Standard Edition 1.1.1 checks](verification-1.1.1.md) on Windows. Use disposable copies of the game and replace the example paths with your own. For normal installation, see the [player guide](player-guide.md#install-or-update).

## Standard Edition 1.1.1

Download the [Standard installer](https://github.com/XssentialPilar/Need-For-Speed-Most-Wanted-2005-Unlimited/releases/download/v1.1.1/NFSMW-Unlimited-Standard-Setup.exe) and compare its SHA-256 with [SHA256SUMS.txt](https://github.com/XssentialPilar/Need-For-Speed-Most-Wanted-2005-Unlimited/releases/download/v1.1.1/SHA256SUMS.txt). The [12-language guide](https://github.com/XssentialPilar/Need-For-Speed-Most-Wanted-2005-Unlimited/releases/download/v1.1.1/NFSMW-Unlimited-Download-Guide.zip) covers installation. For a local package, follow the [Standard build instructions](build.md#standard-all-in-one-installer) and keep the matching `d3d9.dll`.

Run the commands from the repository root on 64-bit Windows with Python 3.11 or newer, assertions enabled and the x86 LLVM-MinGW tools on `PATH`. The package comparison expects a clean **Compact 1.1.0** installation as its historical reference. Full Edition 1.1.0 and the historical Console Update have different contents and cannot serve as this reference.

1. Check the [archived checksum](checksums/v1.1.0.txt) for the [Compact 1.1.0 reference installer](https://github.com/XssentialPilar/Need-For-Speed-Most-Wanted-2005-Unlimited/releases/download/v1.1.0/NFSMW-Unlimited-Compact-Setup.exe).
2. Run that installer on a disposable folder containing the 295 stock HUD files, original `speed.exe`, 160 engine GINs, `TRACKS/STREAML2RA.BUN` and `MOVIES/ealogo_spanish_pal.vp6`. Keep the original backups and exclude unrelated files.
3. Pass this installation as `--reference`, a clean PC 1.3 source as `--retail` and the untouched HUD directory as `--stock-hud`. The reference must contain the LAA executable and its original backup. Choose a log directory outside all three folders.
4. Supply the 1.1.1 runtime as `--runtime`. For the release build, check its SHA-256 against the [runtime record](verification-1.1.1.md#contents). The optional import test also needs the approved 119-frame Spanish VP6. The track tests require the matching UPS delta and a verified alternate track.

```powershell
python -B tests/verify_standard_111.py --setup dist/v1.1.1/NFSMW-Unlimited-Standard-Setup.exe --runtime C:/QA/d3d9.dll --reference C:/QA/Reference110 --retail C:/QA/PC13 --stock-hud C:/QA/Stock --logs C:/QA/Logs --opening-vp6 C:/QA/MOVIES_HD/ealogo_spanish_pal.vp6
python -B tests/verify_game_layout.py --retail C:/QA/PC13 --delta C:/QA/Install-Part-3.ups --alternative C:/QA/Reference110/TRACKS/STREAML2X6.BUN
```

The first command verifies the version, resources and file contents. It runs a clean installation, an update with local changes, a first installation with a modified HUD, custom opening and read-only stock track, and a minimal installation with a modified timestamp and no optional media. It checks the 119-frame Spanish VP6 separately because 1.1.0 only supplied the HEVC companion. The `--opening-vp6` option adds a fifth installation with an explicit VP6 import, pre-existing optional files and an altered executable backup. See the [expected results](verification-1.1.1.md#installation-checks).

The second command builds the private Setup DLL and a small probe. With both track inputs it exercises 30 cases, including read-only sources, invalid track data, existing output and progress during writing and verification. Omit both `--delta` and `--alternative` to skip the six track cases. The minimal and malformed fixtures test Setup only.

## Display targets and adapter modes

[test_display_targets.ps1](../tests/test_display_targets.ps1) checks the hashes of the supplied game and renderer images and compiles [display_targets.cpp](../tests/runtime/display_targets.cpp) in a temporary directory. Use the original `speed.exe` and the Large Address Aware (LAA) copy from the reference installation in separate runs.

```powershell
$world = 'C:/QA/Reference110/UnlimitedCommunity/World360.dll'
./tests/test_display_targets.ps1 -GameExe C:/QA/PC13/speed.exe -WorldDll $world
./tests/test_display_targets.ps1 -GameExe C:/QA/Reference110/speed.exe -WorldDll $world
```

The test maps the images without running either entry point. It exercises their native size calculations and the current [display code](../src/display/nfs_display_targets.hpp) against a hidden Direct3D 9 device. It starts with an 800 × 600 viewport on a 1920 × 1200 backbuffer. Check that the first readback reports 1,824,000 uncovered pixels and every corrected readback reports zero.

The test cycles through ten sizes including portrait, ultrawide and 4K. It performs two resets per size and supported sampling mode and checks all six game resolution slots after each reset. It skips unsupported multisampling modes and only uses 4K with multisampling off. The [reference GPU results](verification-1.1.1.md#display-size-at-startup-and-after-a-reset) give counts for one device. Other adapters can produce different totals.

Use the separate [adapter test](../tests/runtime/test_adapter_modes.cpp) to check native and manual modes, refresh rates, fallback to another adapter and recovery after failed resolution updates. It simulates adapter data without a graphics device or game files.

```powershell
i686-w64-mingw32-clang++ -std=c++17 -O2 -Wall -Wextra -Werror -Wno-unused-function -static tests/runtime/test_adapter_modes.cpp -o "$env:TEMP/mw-adapter.exe"
& "$env:TEMP/mw-adapter.exe"
```

## Graphics exports and split-screen performance

Place a copy of the tested DLL in a separate test directory alongside the graphics test binaries. Run the following commands from the repository root with LLVM-MinGW. The split-screen benchmark checks HUD geometry, minimap lookups and capture reuse. Actual frame times and input latency require [in-game measurements](#in-game-checks-before-release).

```powershell
$flags = @('-std=c++17', '-O2', '-Wall', '-Wextra', '-Werror', '-static')
i686-w64-mingw32-clang++ @flags tests/runtime/graphics_exports.cpp -ld3d9 -o C:/QA/exports.exe
& C:/QA/exports.exe
i686-w64-mingw32-clang++ @flags tests/runtime/split_performance.cpp -o C:/QA/split.exe
& C:/QA/split.exe
i686-w64-mingw32-clang++ @flags tests/renderer/materials/test_material_occlusion.cpp -ld3d9 -ldxguid -luuid -lgdi32 -ld3dcompiler -o C:/QA/mask.exe
& C:/QA/mask.exe --mask-stream C:/QA/Reference110/UnlimitedCommunity
```

## Installer interface checks

Run the following commands on Windows with Inno Setup 6.7.3, Python 3.11 or later and LLVM-MinGW available. The preview scripts compile a separate hidden wizard without the game payload. Only temporary test files are created.

```powershell
python -B tests/verify_installer_locales.py
python -B tests/verify_asset_import.py
./tests/test_installer_publication.ps1
./tests/test_studio_meter.ps1
./tests/preview_installer.ps1 -AllLanguages
./tests/preview_installer.ps1 -AllLanguages -DialogFontSize 12
./tests/preview_installer.ps1 -AllLanguages -NoStyle
```

Each preview command prints a unique directory. For each language, check six pages plus three additional states covering missing game data, a preserved HUD and an incomplete installation. The logs record text sizes, overlaps and callback results. External dialogs and the final folder action use test substitutes. The 12-point run changes the wizard's dialog font without changing Windows display scaling. The system-style run passes `/NOSTYLE` to Setup.

The preview captures the progress page at 92%. It checks that the animation settles without overshooting, ignores invalid or decreasing samples and reserves 100% for successful completion. The separate asset tests cover file verification, staged byte counts, space constraints and rollback when a destination changes during installation.

Use the three directories in the same order to assemble the optional local review gallery.

```powershell
python -B tests/installer_gallery.py --standard C:/QA/Standard --large C:/QA/Large --system C:/QA/System --output dist/installer-review-1.1.1
```

The previews use test folders and simulated progress. Disk estimates reflect the test package. Local paths can contain a Windows username, so review images and logs before sharing. Check the language picker, high contrast, keyboard navigation, folder dialogs and multiple monitor scales separately on the target systems.

## Compatibility rules

Setup checks the PC 1.3 x86 layout, executable code, game directories and running game. Timestamps, alignment padding after the code, resources and trailing metadata can differ when the required mapped contents remain intact. The runtime also checks the loaded base, sections and an instruction signature before installing its hooks.

On 64-bit Windows, Setup can enable Large Address Aware for the recognized original `speed.exe` after verifying the backup in `UnlimitedCommunity\BeforeUnlimited`. If that backup has been modified or cannot be verified, Setup leaves the executable alone. Other compatible images keep their existing bytes.

Standard compares `d3d9.dll`, `dinput8.dll`, `Xidi.32.dll`, `SDL3.dll` and `GLOBAL\MWU_PadPrompts.tpk` with the SHA-256 values of the packaged files. An exact match skips both replacement and backup. A missing file can still be restored.

The HD HUD is one set of 295 files. A missing, modified, redirected or protected destination skips the set. Setup can still install the controller and split-screen components. Use `/MERGETASKS=!hdhud` to keep the current HUD explicitly in a build with embedded HD assets. Runtime Setup leaves the HUD in place unless an external source is selected. Use `/LOG="C:\QA\setup.log"` to see which optional files were skipped. If an embedded file is corrupt or a destination changes while being replaced, installation reports the error.

## Separate development builds

The following test expects two local development packages named `NFSMW-Unlimited-Runtime-Setup.exe` and `NFSMW-Unlimited-Setup.exe` in the builds directory. Keep these separate from the [Full Edition 1.1.0 files on Drive](player-guide.md#installing-full-from-google-drive), which include an EXE with the same name. Supply a matching DLL to check the installed binary. The movie option requires a valid VP6 file with a matching original under the retail directory. The script copies fixtures into a temporary directory and runs Setup there with the current user's permissions.

```powershell
python -B tests/verify_compatibility.py --builds C:/QA/Setup --retail C:/QA/PC13 --stock-hud C:/QA/Stock --hd C:/QA/HD --runtime C:/QA/d3d9.dll --movie C:/QA/VP6/ealogo_spanish_pal.vp6
```

## Input and instruments

Use LLVM-MinGW from the repository root. The split-screen test polls the production input code with simulated keys and controller data. The mapper test accepts formatting differences and rejects bindings that would change the button layout.

```powershell
$flags = @('-std=c++17', '-O2', '-Wall', '-Wextra', '-Werror', '-Wno-unused-function', '-static')
i686-w64-mingw32-clang++ @flags tests/controllers/test_split_input.cpp -o "$env:TEMP/mw-split.exe"
& "$env:TEMP/mw-split.exe"
i686-w64-mingw32-clang++ @flags tests/controllers/test_pad_route.cpp -ldxguid -o "$env:TEMP/mw-pad.exe"
& "$env:TEMP/mw-pad.exe" --mapper-only
./tests/test_tachometer.ps1 -GameExe C:/QA/PC13/speed.exe
```

The tachometer test only accepts the known original or LAA reference image. It maps the image without starting the game and exercises the native race and Drag calculations, instrument setters and the runtime's dial selection on synthetic instruments. It sweeps 0–12,000 RPM in both directions and checks interleaved acceleration, overrun, downshifts, idle and shutdown. It also tests the exact scale boundaries at 7,000, 8,000 and 9,000 RPM, unavailable artwork and custom gauges.

## In-game checks before release

1. Compare solo and two-, three- and four-player races with the same car and frame limit. Tap and reverse steering, hold throttle, brake, pause, switch focus, and test a shared keyboard and physical controllers. Check simultaneous key combinations on the actual keyboard.
2. Mix cars with different RPM limits. Check the printed scale, needle pivot and red sector during launch, gear changes, limiter operation, coasting, braking, reverse, a stop and a restart. An idling engine should still show its actual RPM. Only a zero engine reading should put the needle on zero.
3. Repeat with horizontal and vertical splits, Drag, the stock HUD and the HD HUD. Confirm that restarting a race leaves one gauge per player and that returning to solo restores the original layout. Measure end-to-end latency and frame times separately from the input polling tests.
4. On a fresh profile, check startup, the garage, Video options, a race and the return to menus. Repeat after changing resolution and switching among fullscreen, borderless and windowed modes. Verify that the scene fills the intended viewport and that manual choices survive a reset. Include a 1920 × 1200 display on the reported Radeon 760M configuration when available. Record the GPU, driver, Windows display scale, graphics API, Xbox 360 effects and antialiasing settings.
