# Building Unlimited

For a fresh checkout, start with the [runtime-only installer](#runtime-only-development-build). The [Unlimited Manager build](#unlimited-manager-112) also requires game data and prepared assets outside this repository. Players can use the [installation guide](player-guide.md#install-or-update) without building from source.

Run the commands in PowerShell from the repository root on Windows.

- Put the LLVM-MinGW x86 tools `i686-w64-mingw32-clang`, `i686-w64-mingw32-clang++` and `i686-w64-mingw32-windres` on `PATH`. The core runtime build also reads the Vulkan headers under `VULKAN_SDK`.
- For Setup, install the Windows SDK x86 UCRT redistributables and Inno Setup 6. The Standard wizard was tested with Inno Setup 6.7.3. Use `-Compiler` to specify `ISCC.exe` and `-LegacyUcrt` to specify the directory containing the x86 `ucrtbase.dll` if they are outside the default locations.
- For a new DISCX build, install Git for Windows with Bash and make sure `curl.exe` and `tar.exe` are available. The builder verifies and caches FFmpeg source and GNU Make. Setup also downloads and verifies the NVIDIA HBAO+ libraries if local copies are unavailable.
- For asset preparation and the compatibility tests, use Python 3.11 or newer with Pillow. The scripts use both `py -3` and `python`. Reserve several gigabytes for temporary files.

## Runtime-only development build

```powershell
./installer/build.ps1 -RuntimeOnly -OutputDirectory ./dist/runtime-dev
Get-FileHash ./dist/runtime-dev/NFSMW-Unlimited-Runtime-Setup.exe -Algorithm SHA256
```

The installer includes the x86 runtime, controller helpers, XenonEffects and the replaceable DISCX decoder. FFmpeg is linked into the decoder. The matching source archive, adapter, build scripts and notices are included under `UnlimitedCommunity\Discx`. [Decoder implementation](../third-party/discx-codec/README.md)

See the [source map](../src/README.md) for module entry points. Use `./src/build.ps1` for the core runtime alone. It writes `d3d9.dll` to the repository root by default. Use `-OutputFile` to choose another path in an existing directory.

Use `-MaterialOcclusionPack <path-to-MaterialOcclusion.bin>` to include a verified material mask bank in a runtime, Standard, or Full setup. The builder validates the pack and stages it in `UnlimitedCommunity`. The installer backs up an existing pack.

Use `-SolarOccluderDirectory <prepared-directory>` to include the depth geometry for tunnels and other covered roads. The generator reads the installed track archives and writes the coverage report alongside the assets. [Solar geometry and verification](renderer/solar-occlusion.md)

## Unlimited Manager 1.1.2

Use the [Manager build script and input inventory](../installer/manager/README.md) with the production runtime. The first build stages the essentials and creates both unversioned ZIPs. Use `-ReuseResources` to rebuild the Manager against the existing catalogs. Distribute the Manager for updates and repairs as well as new installations. Run the [Manager checks](compatibility-tests.md#unlimited-manager-112) before distribution.

## Complete local installer with optional assets

The following sections document earlier packaging workflows for maintainers reproducing archived builds.

Start with a supported PC 1.3 installation whose HD resource files match the `HD` column in `installer/upscaled-hud-checksums.tsv`. The existing stable full installer can prepare those files. For console builds, the same source also needs the expected stock track, audio and vault inputs. The source is read by the build. Install and test the result on a separate copy of the game.

```powershell
./installer/build.ps1 -HudGameDirectory 'C:/Games/NFSMW Build Input'
```

The command outputs `NFSMW-Unlimited-Setup.exe`. Select compatible asset inputs as needed.

| Build argument | Input and output |
| --- | --- |
| `-TextureArchive` | Supplies the compatible 2.01 texture remaster as a 7z archive or an extracted directory. The output contains `GLOBAL/UnlimitedTextures.bin`. |
| `-VerifiedTexturePack` | Uses the already compiled 2.01 `GLOBAL/UnlimitedTextures.bin` from a verified complete installation. Setup staging checks the exact SHA-256. Use in place of `-TextureArchive`. |
| `-XboxComplexDirectory` | Supplies the extracted Complex Installation folder from Xbox 360 Stuff Pack 4.2. The output packages verified console resources and registers the supported rendering profiles. |
| `-XboxGlobal` | Supplies the matching external Xbox 360 `GlobalB.lzc` so the build can embed compatible headlight flare and rain inputs. |
| `-XboxAttribulator` | Supplies the x86 Windows Attribulator CLI or its managed DLL to build the optional console visual vaults. |
| `-XboxDotnet` | Supplies an explicit x86 .NET host when using the managed CLI. |
| `-XboxVaultDirectory` | Uses `ATTRIBUTE360.BIN` and `ATTRIBX36ALT.BIN` from the `GLOBAL` directory of a verified Unlimited installation. The build checks both SHA-256 hashes. Use in place of `-XboxAttribulator` and `-XboxDotnet`. |

```powershell
$consoleInputs = @{
    HudGameDirectory = 'C:/Games/NFSMW Build Input'
    XboxComplexDirectory = 'C:/Assets/Complex Installation'
    XboxGlobal = 'C:/Assets/Xbox360/GlobalB.lzc'
    XboxAttribulator = 'C:/Tools/Attribulator/Attribulator.CLI.dll'
    XboxDotnet = 'C:/Tools/dotnet-x86/dotnet.exe'
}
./installer/build.ps1 @consoleInputs -TextureArchive 'C:/Assets/8K Remade Textures V2.01.7z'
./installer/build.ps1 @consoleInputs -ConsoleUpdateOnly
```

The second command builds the historical Console Update format for an existing installation with the Unlimited console texture bank. Standard Edition 1.1.1 already includes the console integration. [Xbox 360 asset inventory and runtime settings](xbox-360-integration.md)

### Full local build with Xbox 360 NTSC cutscenes

Pass `-NtscMovieBundle` with a directory containing the prepared `MOVIES_HD` folder and its `archivos.json` checksum manifest. The build requires a verified replacement for every original VP6 filename in the source game and checks the SHA-256 of every replacement before compiling.

```powershell
./installer/build.ps1 @consoleInputs -VerifiedTexturePack 'C:/Assets/UnlimitedTextures.bin' `
    -NtscMovieBundle 'C:/Assets/Prepared NTSC Cutscenes' -OutputDirectory ./dist/full-ntsc-local
```

Keep `NFSMW-Unlimited-Setup.exe` and its `-1.bin` payload together, then run Setup. It installs each cutscene into `MOVIES_HD` when the matching filename exists in the installation's original `MOVIES` folder. It skips identical replacements and backs up existing files it replaces. The payload contains the prepared video with the original PC-language audio. Use the upstream terms when distributing the sources or derived packages. [Cutscene preparation and credits](xbox-360-integration.md#full-hd-cutscenes)

### Native vehicle remaster in the Full local build

Pass `-VehicleBundle` alongside `-NtscMovieBundle` to embed a prepared vehicle bundle with `manifest.json` and its `CARS` directory. The preparation script accepts a supported game directory, console geometry ZIP, vehicle texture ZIP, an extracted vinyl directory, and a new output directory. It preserves stock texture IDs when the replacement pack has no matching entry.

```powershell
py -3 installer/stage_vehicle_remaster.py 'C:/Games/NFSMW Build Input' 'C:/Assets/Vehicle Models.zip' 'C:/Assets/Vehicle Textures.zip' 'C:/Assets/Vinyls' 'C:/Assets/Prepared Vehicles'
./installer/build.ps1 @consoleInputs -VerifiedTexturePack 'C:/Assets/UnlimitedTextures.bin' `
    -NtscMovieBundle 'C:/Assets/Prepared NTSC Cutscenes' -VehicleBundle 'C:/Assets/Prepared Vehicles' `
    -OutputDirectory ./dist/full-local
```

The build checks stock and replacement SHA-256 values. Setup backs up verified stock archives before replacement and keeps the existing vehicle set if any expected archive is missing or locally modified. Use `installer/apply_vehicle_remaster.ps1 -Game <game-directory> -Payload <bundle-directory>` for a local import outside Setup. [Vehicle and package verification](verification-1.1.0.md)

### Packaging an already verified runtime

Use `-VerifiedRuntime` with `-VerifiedRuntimeSha256` to put the same tested `d3d9.dll` in every edition. Pass `-DiscxPayload` to reuse the complete DISCX directory from that installation, including its matching FFmpeg source. `-ScratchDirectory` accepts an existing writable directory on a separate volume. The build removes its temporary staging directory when it finishes.

For the optional HEVC opening, `-HevcBundle` takes a directory with `ealogo_spanish_pal.mp4` and a `codec` folder containing the matching x86 FFmpeg libraries, license, notice, source hash and build recipe. Pair it with a verified HEVC-enabled runtime or pass `-HevcInclude` to build against those libraries. For Standard Edition supply the matching 119-frame `-StandardOpeningVp6` or place it in the sibling `MOVIES_HD` directory. Setup keeps the stock movie and installs the paired files for the Spanish opening when the destination is compatible. It preserves local replacements and honors an explicitly selected VP6 import.

### HEVC cinematics

To package the complete Xbox 360 catalog, run `py -3 installer/stage_4k_cinematics.py <remaster-directory> <new-bundle-directory> <codec-directory>` with FFmpeg and FFprobe on the path. Pass the resulting bundle directory to the Full Edition build as `-HevcBundle`, alongside its matching `-NtscMovieBundle`. The builder checks each video and its localized companion and embeds each distinct video once.

Build the runtime with `-HevcInclude` pointing to the headers of the x86 FFmpeg build you will ship. Put the matching libraries in `MOVIES_HEVC/codec`. The decoder loads them only when it finds a cinematic. It checks the library versions against the headers used to compile the runtime.

Use [the minimal FFmpeg build recipe](../src/renderer/movies/build_hevc_codec.sh) with FFmpeg 8.1.4, Git Bash and LLVM-MinGW to produce the three decoder DLLs. Stage the FFmpeg headers under their library directories in a separate include folder.

Name each MP4 after its localized VP6 counterpart. For example, `MOVIES_HEVC/ealogo_spanish_pal.mp4` pairs with `MOVIES_HD/ealogo_spanish_pal.vp6`. The MP4 supplies one HEVC video track at up to 3840 × 2160 and 120 FPS. Keep the VP6 available for the localized audio, the game's movie lifecycle and compatibility fallback. The MP4 and VP6 durations must agree within 150 ms. Put the MP4 index at the start of the file when exporting.

The runtime decodes through DXVA2 and draws the frame in the game's D3D9 scene. A missing or unsupported decoder, invalid media or device reset leaves the localized VP6 available. The monitor and the game's presentation cadence determine how many frames can be displayed. `NFSMW-graphics.log` records when the game draws HEVC, falls back or releases the movie.

## Standard all-in-one installer

Use `-Standard` for Standard Edition 1.1.1. The older `-Compact` switch remains an alias. Setup reads the three exported PNGs in [installer/artwork](../installer/artwork/README.md). Photoshop and the layered master are only needed to edit the artwork.

### Build from the original asset inputs

Use the `$consoleInputs` table from the [local installer example](#complete-local-installer-with-optional-assets). This builds a development package. To include the release's optional lighting, road and movie data, supply `-MaterialOcclusionPack`, `-RoadSurfacesPack`, `-SolarOccluderDirectory`, `-HevcInclude`, `-HevcBundle` and `-StandardOpeningVp6` as appropriate.

```powershell
./installer/build.ps1 @consoleInputs -Standard -OutputDirectory ./dist/standard
```

### Reuse verified 1.1.0 assets

Prepare a [Compact 1.1.0 reference installation](compatibility-tests.md#standard-edition-111) with its original engine backups and Spanish HEVC opening. Supply the matching track delta, the 119-frame Spanish VP6, the HD HUD source and a 1.1.1 DLL built with console and HEVC support. The example uses the [1.1.1 runtime hash](verification-1.1.1.md#contents). For a different verified build, substitute the SHA-256 of that DLL.

```powershell
$inputs = @{
    StandardSource = 'C:/QA/Reference110'
    StandardTrackDelta = 'C:/QA/Install-Part-3.ups'
    StandardOpeningVp6 = 'C:/QA/Movies_HD/ealogo_spanish_pal.vp6'
    HudGameDirectory = 'C:/QA/HD'
    VerifiedRuntime = 'C:/QA/d3d9.dll'
    VerifiedRuntimeSha256 = 'f6358fad636c43c45a8351918415e3b63460090f8db95a3638ab8c1b3caee2b9'
    OutputDirectory = './dist/v1.1.1'
}
./installer/build.ps1 -Standard @inputs
```

Keep these inputs separate from `$consoleInputs`. The builder reads the lighting, road, ambient occlusion, DISCX and HEVC files from the reference installation by default. [stage_standard.py](../installer/stage_standard.py) verifies the console assets, all 87 original and replacement engine sound pairs and the track delta. It excludes the reference executable, old runtime, profiles and local settings.

### Verify the candidate before replacing a local build

The compiler writes to a temporary folder inside the output directory. The build script checks package metadata and updates the EXE entry in `SHA256SUMS.txt`, preserving other entries. The [1.1.1 release manifest](checksums/v1.1.1.txt) also covers the separately packaged download guide ZIP. Compiling Setup alone produces only the installer and its checksum entry.

To run installation checks before replacing a previous build, pass `-VerifyPackage` a script block that accepts the candidate installer and staged DLL paths. The callback should throw on failure. With the isolated reference described in the [installation checks](compatibility-tests.md), use this command in place of the final build command above.

```powershell
./installer/build.ps1 -Standard @inputs -VerifyPackage {
    param($candidate, $runtime)
    python -B tests/verify_standard_111.py --setup $candidate --runtime $runtime --reference C:/QA/Reference110 --retail C:/QA/PC13 --stock-hud C:/QA/Stock --logs C:/QA/Logs --opening-vp6 C:/QA/MOVIES_HD/ealogo_spanish_pal.vp6
    if ($LASTEXITCODE) { throw 'Setup verification failed' }
}
```

The standard build creates **NFSMW-Unlimited-Standard-Setup.exe**. It works on a supported PC 1.3 game directory and combines the HD interface, controller and DISCX support, console engine sounds, and the console updater's renderer, shaders, garage assets and visual databases in one installer.

Setup generates the alternate track archive from the included UPS delta and the verified stock PC stream. It retains an existing alternate archive and logs when an incompatible or missing stock stream prevents generation.

The 8K remaster, console soundtrack bank, embedded NTSC cinematic bundle and prepared vehicle remaster are Full Edition payloads. The Standard builder supports the separate HEVC opening through `-HevcBundle`, and the installer can import prepared VP6 films. It retains the texture quality selector. With Xbox 360 effects active, the profiles apply to the available console textures. Higher settings use the largest available mip level up to the existing console cap of 2048 pixels. The original PC soundtrack is used when a compatible console music bank is unavailable. Setup preserves previously installed optional banks.

The standard build stores each identical console mip chain once and keeps the full set of texture IDs. It includes the DISCX FFmpeg source and bundled third-party notices. The optional HEVC bundle carries its own license, source reference, and build recipe.

## Verification by area

Run `python -B tests/verify_source_layout.py` after moving sources or documentation. The [test index](../tests/README.md) groups the remaining checks by subsystem.

- Follow the [PC 1.3 compatibility checks](compatibility-tests.md) for optional HUD conflicts, keyboard and controller routing, dial calibration and isolated Setup runs.
- Run the [display target and adapter tests](compatibility-tests.md#display-targets-and-adapter-modes) for changes to startup presets, output sizes or device resets. These tests do not launch the game.
- Run the profile store test with a copy of a valid PC 1.3 profile and an output directory that does not yet exist. The test covers native size and checksum validation, interrupted writes, lock conflicts, history, and recovery paths.
- Install the built package into a separate supported game copy. Check the installer log, start the game, and verify the menu and a race before using a primary installation. Use `/LOG="C:\Temp\Unlimited-Setup.log"` to collect a setup log.
- For presentation or device changes, test menu, gameplay, reset, resolution changes, and the return to menus. Include a two-, three- and four-player race for changes to the split-screen renderer. [Renderer lab notes](renderer/README.md)

```powershell
i686-w64-mingw32-clang++ -std=c++17 -O2 -static -municode tests/runtime/profile_store.cpp -lbcrypt -o "$env:TEMP/profile-store-test.exe"
& "$env:TEMP/profile-store-test.exe" 'C:/QA/ValidProfileCopy' 'C:/QA/UnlimitedProfileTest-New'
```

The repository carries the source and build recipes. Prepare compatible retail data and asset packages locally. Setup includes the Unlimited MIT notice and the applicable notices for bundled components. Use the upstream terms for external inputs and their derived assets when distributing a build. [Project license](../LICENSE) · [Credits and licensing scope](CREDITS.md#licensing-scope)

## Earlier 1.1.0 packages

Full 1.1.0 shipped as an EXE and its matching BIN. The [Full checksums](checksums/v1.1.0-full.txt) identify that pair. The Full build combines the texture bank, vehicle bundle, localized NTSC movies and HEVC bundle. Keep both output files together when testing Setup.

The [historical GitHub installers](checksums/v1.1.0.txt) used `-Compact` or `-ConsoleUpdateOnly` with the 1.1.0 source. Neither package is a prerequisite for installing Standard. The reference-based build and the package comparison above use Compact 1.1.0 as a source of verified files.
