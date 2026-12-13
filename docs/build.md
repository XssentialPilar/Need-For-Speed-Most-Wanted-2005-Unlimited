# Building Unlimited

Use a Windows machine with Git for Windows, PowerShell, LLVM-MinGW (including `i686-w64-mingw32-clang++` and `i686-w64-mingw32-windres` on PATH), the Vulkan SDK (`VULKAN_SDK` set), the Windows SDK x86 UCRT redistributables, and Inno Setup 6. For optional asset builds, install Python 3.10 or newer with Pillow, and ensure `py -3` and `tar.exe` are available. The build validates and caches its FFmpeg source and GNU Make downloads. The complete build also needs several gigabytes of temporary space.

Run the commands from the repository root.

## Runtime-only development build

```powershell
./installer/build.ps1 -RuntimeOnly -OutputDirectory ./dist/runtime-dev
Get-FileHash ./dist/runtime-dev/NFSMW-Unlimited-Runtime-Setup.exe -Algorithm SHA256
```

The installer includes the x86 runtime, controller helpers, XenonEffects and the replaceable DISCX decoder. FFmpeg is linked into the decoder. The matching source archive, adapter, build scripts and notices are included under `UnlimitedCommunity\Discx`. [Decoder implementation](../third-party/discx-codec/README.md)

Use `./build.ps1 -OutputFile ./dist/d3d9.dll` for the core runtime alone. Use `-Compiler` and `-LegacyUcrt` with the installer recipe if your Inno Setup or Windows SDK installation is outside the default location.

Use `-MaterialOcclusionPack <path-to-MaterialOcclusion.bin>` to include a verified material mask bank in a runtime, Compact, or Full setup. The builder validates the pack and stages it in `UnlimitedCommunity`. The installer backs up an existing pack.

Use `-SolarOccluderDirectory <prepared-directory>` to include the depth geometry for tunnels and other covered roads. The generator reads the installed track archives and writes the coverage report alongside the assets. [Solar geometry and verification](../renderer-lab/solar-occlusion.md)

## Complete local installer with optional assets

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

The second command creates `NFSMW-Unlimited-Console-Update.exe` for an existing installation with the Unlimited console texture bank. It carries the runtime, decoder and updated console renderer data. The build reports the specific source record or checksum that prevented staging if an input is incompatible. [Xbox 360 asset inventory and runtime settings](../xbox-360-integration.md)

### Full local build with Xbox 360 NTSC cutscenes



Pass `-NtscMovieBundle` with a directory containing the prepared `MOVIES_HD` folder and its `archivos.json` checksum manifest. The build requires a verified replacement for every original VP6 filename in the source game and checks the SHA-256 of every replacement before compiling.

```powershell
./installer/build.ps1 @consoleInputs -VerifiedTexturePack 'C:/Assets/UnlimitedTextures.bin' `
    -NtscMovieBundle 'C:/Assets/Prepared NTSC Cutscenes' -OutputDirectory ./dist/full-ntsc-local
```

Keep `NFSMW-Unlimited-Setup.exe` and its `-1.bin` payload together, then run Setup. It installs each cutscene into `MOVIES_HD` when the matching filename exists in the installation's original `MOVIES` folder. It skips identical replacements and backs up existing files it replaces. The payload contains the prepared video with the original PC-language audio. Use the upstream terms when distributing the sources or derived packages. [Cutscene preparation and credits](../xbox-360-integration.md#full-hd-cutscenes)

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

For the optional HEVC opening, `-HevcBundle` takes a directory with `ealogo_spanish_pal.mp4` and a `codec` folder containing the matching x86 FFmpeg libraries, license, notice, source hash and build recipe. Pair it with a verified HEVC-enabled runtime or pass `-HevcInclude` to build against those libraries. Setup installs the clip for a game directory with the corresponding Spanish VP6 filename.

### HEVC cinematics

To package the complete Xbox 360 catalog, run `py -3 installer/stage_4k_cinematics.py <remaster-directory> <new-bundle-directory> <codec-directory>` with FFmpeg and FFprobe on the path. Pass the resulting bundle directory to the Full Edition build as `-HevcBundle`, alongside its matching `-NtscMovieBundle`. The builder checks each video and its localized companion and embeds each distinct video once.

Build the runtime with `-HevcInclude` pointing to the headers of the x86 FFmpeg build you will ship. Put the matching libraries in `MOVIES_HEVC/codec`. The decoder loads them only when it finds a cinematic. It checks the library versions against the headers used to compile the runtime.

Use [the minimal FFmpeg build recipe](../renderer-lab/build_hevc_codec.sh) with FFmpeg 8.1.4, Git Bash and LLVM-MinGW to produce the three decoder DLLs. Stage the FFmpeg headers under their library directories in a separate include folder.

Name each MP4 after its localized VP6 counterpart. For example, `MOVIES_HEVC/ealogo_spanish_pal.mp4` pairs with `MOVIES_HD/ealogo_spanish_pal.vp6`. The MP4 supplies one HEVC video track at up to 3840 × 2160 and 120 FPS. Keep the VP6 available for the localized audio, the game's movie lifecycle and compatibility fallback. The MP4 and VP6 durations must agree within 150 ms. Put the MP4 index at the start of the file when exporting.

The runtime decodes through DXVA2 and draws the frame in the game's D3D9 scene. A missing or unsupported decoder, invalid media or device reset leaves the localized VP6 available. The monitor and the game's presentation cadence determine how many frames can be displayed. `NFSMW-graphics.log` records when the game draws HEVC, falls back or releases the movie.

## Compact all-in-one installer

Use the same console inputs as the complete build.

```powershell
./installer/build.ps1 @consoleInputs -Compact -OutputDirectory ./dist/compact
```

The compact build creates **NFSMW-Unlimited-Compact-Setup.exe**. It works on a supported PC 1.3 game directory and combines the HD interface, controller and DISCX support, console engine sounds, and the console updater's renderer, shaders, garage assets and visual databases in one installer.

Setup generates the alternate track archive from the included UPS delta and the verified stock PC stream. It retains an existing alternate archive and logs when an incompatible or missing stock stream prevents generation.

The 8K remaster, console soundtrack bank, embedded NTSC cinematic bundle and prepared vehicle remaster are Full Edition payloads. The Compact builder supports the separate HEVC opening through `-HevcBundle`, and the installer can import prepared VP6 films. It retains the texture quality selector. With Xbox 360 effects active, the profiles apply to the available console textures. Higher settings use the largest available mip level up to the existing console cap of 2048 pixels. The original PC soundtrack is used when a compatible console music bank is unavailable. Setup preserves previously installed optional banks.

The compact build stores each identical console mip chain once and keeps the full set of texture IDs. It includes the DISCX FFmpeg source and bundled third-party notices. The optional HEVC bundle carries its own license, source reference, and build recipe.

## Verification by area

- Run the profile store test with a copy of a valid PC 1.3 profile and an output directory that does not yet exist. The test covers native size and checksum validation, interrupted writes, lock conflicts, history, and recovery paths.
- Install the built package into a separate supported game copy. Check the installer log, start the game, and verify the menu and a race before using a primary installation. Use `/LOG="C:\Temp\Unlimited-Setup.log"` to collect a setup log.
- For presentation or device changes, test menu, gameplay, reset, resolution changes, and the return to menus. Include a two-, three- and four-player race for changes to the split-screen renderer. [Renderer lab notes](../renderer-lab/README.md)

```powershell
i686-w64-mingw32-clang++ -std=c++17 -O2 -static -municode tests/profile_store.cpp -lbcrypt -o "$env:TEMP/profile-store-test.exe"
& "$env:TEMP/profile-store-test.exe" 'C:/QA/ValidProfileCopy' 'C:/QA/UnlimitedProfileTest-New'
```

The repository carries the source and build recipes. Prepare compatible retail data and asset packages locally. Setup includes the Unlimited MIT notice and the applicable notices for bundled components. Use the upstream terms for external inputs and their derived assets when distributing a build. [Project license](../LICENSE) · [Credits and licensing scope](../CREDITS.md#licensing-scope)

## Stable release inputs

[Full 1.1.0](https://drive.google.com/drive/folders/1DQrzy52llUevAgsKr4RMWC3SNps6bStw?usp=drive_link) ships as an EXE and its matching BIN. The [Full checksums](checksums/v1.1.0-full.txt) identify that pair. The Full build combines the texture bank, vehicle bundle, localized NTSC movies and HEVC bundle. Keep both output files together when testing Setup.

The GitHub 1.1.0 installers use installer/build.ps1 with -Compact or -ConsoleUpdateOnly. Supply -MaterialOcclusionPack, -RoadSurfacesPack and -SolarOccluderDirectory from prepared resources and -DiscxPayload for the audio component. Compact also uses -HevcBundle for the localized intro. To reuse a validated runtime, pass -VerifiedRuntime and -VerifiedRuntimeSha256 together. See the installer staging scripts for input validation. Game data, external asset packs and local build outputs are separate from the public source tree.
