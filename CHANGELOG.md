# Changelog

## v1.1.1 · Standard Edition

[Release notes](docs/releases/v1.1.1.md) · [Installation guides](docs/installation/README.md) · [Seven changes in pictures](docs/images/v1.1.1/README.md) · [Checksums](docs/checksums/v1.1.1.txt)

- Kept the active screen size through startup quality presets and device resets to address a garage and menu rendering in the upper-left corner.
- The 50-segment progress bar has smoother edges, a transparent background and a short highlight that follows the transfer. Setup respects the Windows animation preference.
- Verified the original executable backup before enabling Large Address Aware. Updates skip identical runtime and controller libraries. Optional track generation reports both writing and verification.
- Redesigned Setup around game screenshots, combined optional components, added localized directory checks and a progress meter. The new preparation step checks temporary space and can extract individual HUD repairs. A failed build keeps the last working package.
- Renamed Compact to Standard Edition and combined the fixes with its existing assets in one installer.
- Accepted PC 1.3 executable variants with compatible code and data layouts. Setup preserves locally modified HUD sets and skips unavailable optional assets. It generates the alternate track with a bounded buffer.
- Removed the extra steering ramp for shared keyboards in split screen. The tachometer now selects its scale per car and shows engine RPM through deceleration, idle and shutdown.
- Reduced repeated minimap searches and HUD layout work. Improved capture cleanup on device reset and prefetching of large material masks.
- Forwarded Direct3D 9Ex creation and performance marker calls used by compatible graphics tools. [Verification and remaining checks](docs/verification-1.1.1.md)
- Paired the Spanish 4K opening with its 119-frame localized VP6 so playback can use the correct duration on a clean installation. Existing custom videos take priority.

## v1.1.0 · Stable

[Full Edition](https://drive.google.com/drive/folders/1DQrzy52llUevAgsKr4RMWC3SNps6bStw?usp=drive_link) · [GitHub downloads](https://github.com/XssentialPilar/Need-For-Speed-Most-Wanted-2005-Unlimited/releases/tag/v1.1.0) · [Installation guides](https://github.com/XssentialPilar/Need-For-Speed-Most-Wanted-2005-Unlimited/blob/v1.1.0/docs/installation/README.md) · [Verification](docs/verification-1.1.0.md)

- Integrated the SDL3 controller routing fix for PlayStation and other supported gamepads, with refreshed device polling, analog response and rumble adjustments.
- Updated material occlusion, solar shadow receivers, vehicle lighting, depth handling and scenic blur. Added regression tests for ceiling artifacts, lighting and controller routing.
- Published Full on Google Drive with 8K textures, 209 vehicle files, the Xbox 360 soundtrack and 32 distinct 4K scenes mapped to 69 localized movie names. [Full checksums](docs/checksums/v1.1.0-full.txt)
- Refreshed the Compact installer and Console Update. All three editions use the PC 1.3 D3D9 runtime. Native graphics experiments remain in the source lab. Very Hard in solo Quick Race remains experimental.

## v1.1.0-beta.4

[GitHub release](https://github.com/XssentialPilar/Need-For-Speed-Most-Wanted-2005-Unlimited/releases/tag/v1.1.0-beta.4) · [Full Edition on Google Drive](https://drive.google.com/drive/folders/1d2cEO2FweejIYquQroxGBVEHKVRUqqnp) · [Verification](docs/verification-1.1.0-beta.4.md)

### Bloom and Lens Flare

- Added independent **Bloom** and **Lens Flare** switches under **Video → Advanced → Advanced effects**. Both default to off, with changes applied in-game and saved in the video preferences.
- Added a Direct3D 9 camera pass for the PC and compatible Xbox 360 rendering paths. It composites the 3D scene before the rearview mirror and HUD. The pass releases and recreates its resources when the device changes or resets.
- Bloom uses a soft brightness threshold, three blur scales, and an adaptive filter that reduces spill from broad bright surfaces. Bright lamps and headlights keep a defined halo while the filter limits added glow across skies and reflective roads. The final local intensity setting is approximately 8% higher than the preceding test calibration. When enabled, custom Bloom also reduces the native World360 glare contribution to limit stacking.
- Lens Flare uses actual scene emitters and depth queries. The sun has its own profile with rays and lens reflections. Headlights, signals, beacons, and tunnel fixtures have separate profiles. Local emitters keep their distance weighting through 18 world units and fade to zero at 65. The sun has a separate visibility calculation.
- Added positions and half-axes for 846 tunnel luminaires from supported Rockport track data. Fluorescent streaks follow the fixture orientation, and occlusion and brightness checks reduce or suppress the flare when the light is blocked or inactive. [Renderer details and test commands](renderer-lab/README.md#direct3d-9-camera-optics)

### Shadows, reflections, and startup

- Added fractional percentage-closer filtering for recognized world shaders on the verified NVIDIA D24S8 shadow path. Filtered depth samples retain partial edge coverage, and rejected shader replacements fall back to the original effect. The existing shadow quality settings control allocation as before.
- Reworked the vehicle contact shadow as a live terrain projection. It uses the game's ground samples and fades with separation from the surface. The four enabled shadow levels adjust the shape and softness. Turning shadows off also disables the contact pass.
- Fixed a startup failure caused by mismatched source and destination sizes during reflection cubemap uploads. The upload now checks each face's dimensions and resamples when needed.
- Added a Direct3D 9 startup retry on device creation failure. The retry uses one back buffer with standard presentation settings and multisampling disabled. A failed exclusive fullscreen attempt can recover in borderless mode.

### Cutscenes, input, and Quick Race

- The remastered cinematics use the flat 2D presentation. All three packages carry the Spanish 4K HEVC EA opening and decoder. Compatible installations use the localized VP6 for audio and fallback video.
- This release carries forward the beta.3 animated title gallery, Enter-to-continue fix, and Xbox and PlayStation prompts and binding labels. The interface switches back to keyboard prompts when keyboard input takes over. The beta.3 fix for entering a race with a controller connected is also included. [Controller behavior and coverage](third-party/controllers/README.md)
- **Very Hard in solo Quick Race remains experimental.** The installer notice explains that rival selection, upgrades, and AI behavior can vary by car and event while difficulty balance is tuned.

### Installers and vehicle remaster

- **Compact Edition (512 MB)** includes the HD interface, Xbox 360 graphics and engine sounds, DISCX, and local split screen in a single EXE. The 8K texture bank, Xbox 360 soundtrack, localized NTSC bundle, and vehicle remaster are supplied by Full Edition. Compact preserves compatible optional content already installed.
- **Full Edition (9.6 GB)** includes the 8K texture bank, Xbox 360 soundtrack, 69 localized Xbox 360 NTSC VP6 files across 32 scenes, and the native vehicle remaster. Keep `NFSMW-Unlimited-Setup.exe` and `NFSMW-Unlimited-Setup-1.bin` together when installing. [Google Drive files](https://drive.google.com/drive/folders/1d2cEO2FweejIYquQroxGBVEHKVRUqqnp) · [Full Edition SHA-256](docs/checksums/v1.1.0-beta.4-full.txt)
- The remaster includes 84 model archives, 82 vehicle texture archives, 42 vinyl archives, and one shared texture archive. The preparation tool retains original texture IDs that lack a compatible replacement. The build verifies stock and replacement SHA-256 values. Setup backs up compatible stock archives and preserves the whole installed vehicle set when a file is missing, redirected, or locally modified.
- **Console Update (268 MB)** updates the runtime and compatible Xbox 360 renderer files on existing Unlimited installations with the Xbox 360 texture bank. It retains existing settings and optional packs. All three installers share the same tested x86 runtime and report Windows file version `1.1.0.4`. [Installer SHA-256 for Compact and Console Update](https://github.com/XssentialPilar/Need-For-Speed-Most-Wanted-2005-Unlimited/releases/download/v1.1.0-beta.4/SHA256SUMS.txt)

### Verification and installation guides

- The installed game reached the title screen at 1920 × 1200 in Direct3D 9 with both optical effects enabled. In the hardware test, a local red-channel halo gained 88 levels out of 255, up from 82 in the prior calibration. The sampled broad highlight and dark region gained zero, with the same result at 0× and 4× MSAA. Lens Flare tests exercised solar rays, headlights, beacons, directional tubes, and occluded or inactive emitters. An earlier in-game run checked the fluorescent fixtures and the transition to daylight in Camden Tunnel. These results describe the scenes and hardware tested.
- Installed all three packages into isolated PC 1.3 fixtures. Checked shared runtime and controller assets, HEVC files, all 69 Full Edition movies, and all 209 remastered vehicle archives and their stock backups. A separate Full reinstall preserved a modified vehicle set. The sizes and SHA-256 values of the Full EXE and BIN on Google Drive match the verified package. [Verification report](docs/verification-1.1.0-beta.4.md)
- Updated the README and player guide to explain the Xbox 360 visual reference and the current package choices. Published installation and download guides in 12 languages with edition-specific links, PowerShell SHA-256 checks, and Full EXE/BIN placement instructions. [Language index](docs/installation/README.md) · [Guide ZIP](https://github.com/XssentialPilar/Need-For-Speed-Most-Wanted-2005-Unlimited/releases/download/v1.1.0-beta.4/NFSMW-Unlimited-Download-Guide.zip)

## v1.1.0-beta.3

[Compact release](https://github.com/XssentialPilar/Need-For-Speed-Most-Wanted-2005-Unlimited/releases/tag/v1.1.0-beta.3)

- Updated the native title gallery with three game artworks, feathered edges, synchronized crossfades and animated pursuit lights.
- Fixed Enter on the title screen. Keyboard, Xbox and PlayStation prompts follow the active input.
- Updated controller identification and binding labels, including controller fixes for entering a race.
- Added **Very Hard (experimental)** to Quick Race. Rival selection, upgrades and AI behaviour vary by car and event while the mode is being tuned.
- The full setup includes all 69 localized Xbox 360 NTSC VP6 replacements. The installers also include the verified HEVC Spanish EA opening and its decoder.

## v1.1.0-beta.2

[Downloads](https://github.com/XssentialPilar/Need-For-Speed-Most-Wanted-2005-Unlimited/releases/tag/v1.1.0-beta.2)

### Graphics and display recovery

- Added High at 2048, Very High at 3072, and Ultra at 4096 to the native shadow detail row. The allocation adapts to device capabilities and falls back to a supported size when necessary.
- Preserved the PC shadow surface and the Xbox 360 renderer's two-column atlas. Verified Direct3D allocations and changing the setting through the in-game menu.
- Deferred Direct3D 9 resets while a window is minimized or a display transition is already in progress. Rebuilt graphics resources after the device and window became available again.
- Removed an unused auxiliary depth surface from the supported Xbox 360 renderer build. Comparable race runs stayed around 187 FPS.

### Cutscenes and installation

- Fixed movie framing and texture coordinates with the Xbox 360 renderer active.
- Added a preparation tool for Xbox 360 NTSC VP6 video with the corresponding original PC audio. Accepted the validated NTSC frame cadence under localized PAL filenames.
- Verified 69 localized replacements across 32 scenes. The renderer opened and drew the Spanish startup films in game. The VP6 files are a separate, optional import.
- Updated the compact and full editions, the console update, the checksums, and the 12-language download guide.

## v1.1.0-beta.1

This beta introduces native save recovery, Xbox 360 world effects in local split screen, and updates to the display and soundtrack controls. The release offers the compact all-in-one installer and a 12-language guide to the full installer and console update. [Downloads](https://github.com/XssentialPilar/Need-For-Speed-Most-Wanted-2005-Unlimited/releases/tag/v1.1.0-beta.1)

### Compact distribution

- Combines the HD interface, runtime, Xbox 360 graphics and engine sounds, and the console update in a single 501.7 MB installer.
- The complete edition supplies the optional 8K remaster and Xbox 360 soundtrack. The compact edition retains all seven texture quality choices and applies the saved profile to installed textures.
- The compact installer generates the verified alternate track from a small delta against the stock PC track archive and shares storage for byte-identical console mip chains. [Current build instructions](docs/build.md#standard-all-in-one-installer)

### Save integrity and recovery

- Manual saves and autosaves now stage and validate the native PC profile before replacing the previous save. A failed or incomplete write leaves the previous profile available.
- The save layer checks the native file size and integrity fields. An intact backup can take over automatically when the current file fails those checks.
- Keeps up to three recent valid revisions and the first and latest saves the game successfully decoded for each supported layout and database.
- A second load attempt can offer a matching confirmed copy when the game rejects an intact profile. The previous file is preserved when the recovered session is saved.
- Detects edits made outside the game after a profile was loaded or saved. Conflicting saves retain the on-disk version and attempt to preserve the pending progress separately.
- Fixed a crash when a save error occurred without an active save screen and a false corruption warning when switching between the supported PC and Xbox 360 visual databases.
- Profile deletion remains intentional. Recreating the name starts a fresh recovery history. [Save and recovery guide](docs/save-recovery.md)

### Graphics, display and performance

- Removed the Xbox 360 renderer's separate 60 FPS menu cap. The in-game frame limit controls menu and gameplay presentation, subject to the display and driver settings.
- In the tested menu at 1920 × 1200 and 180 Hz, performance rose from 60 to 180 FPS and median frame time dropped from 16.67 ms to 5.55 ms. With sync off, the startup screen exceeded 1,000 FPS in a separate run.
- Profiled startup, gameplay and frame times separately. Larger sequential reads reduce the cost of verifying packaged resources while preserving the expected CRC results.
- Texture uploads cache budget queries briefly, account for pending reservations, and group small mip reads. Texture streaming releases unused high-resolution resources and handles a graphics reset without leaving stale demand queued.
- Improved native display mode selection so the display menu can include the active monitor's native resolution. Updated the advanced video list navigation and kept the labels, values and arrows aligned.
- Fixed broken accent encoding in the FPS menu and restored original EA TRAX naming when that soundtrack is selected.
- Made frame timing diagnostics opt-in via `[Diagnostics] FrameStatistics=1`. [Measured results](docs/verification-1.1.0-beta.1.md)

### Split screen and HUD

- Applied console world passes separately to each complete player view while retaining the engine's multiview setup during loading and composition.
- Updated viewport placement for rearview mirrors, race standings and pursuit panels across aspect ratios. Rearview visibility also respects the gameplay setting in exterior single-player cameras.
- Preserved distinct cameras, HUDs, standings, minimaps and engine RPM for the selected cars. Tested races with two, three and four local players.
- Kept music notices on the game's native UI path in both the frontend and gameplay. The runtime uses the correct TRAX or DISCX tab as the source changes.

### DISCX and audio

- Standardized the feature's visible name to **DISCX**. Updated the icon and fitted the card to the game's artwork and typography.
- Uses the current track's embedded front cover and metadata. The card falls back to the original EA badge when artwork cannot be read and restores the stock badge and tab when EA TRAX resumes.
- Uses the native song notice scheduler and animation for menu and race transitions. The tested race showed the same five-second delay for both music sources.
- The Sound menu presents the toggle for the active music source. Verified pause, resume, seeking and track changes with the revised card path.
- Automatic output uses the selected Windows device's speaker configuration. Stereo offers **Unlimited Matrix**, which encodes the surround mix as stereo Lt/Rt.
- Combined the four FFmpeg components inside the replaceable x86 DISCX decoder. The distribution includes corresponding source and build recipes. The controller helpers remain part of the distribution.

### Optional Xbox 360 and remastered assets

- Added build recipes for the compatible Xbox 360 Stuff Pack 4.2 DirectX 9 renderer, with Standard, Lower-cost, Sharp Trees and Soft Shadows profiles.
- Added validated native inputs for cloud layers, sun, noise, water and vehicle normals. Restored matching lighting, reflections and materials in the five supported garage layouts.
- Added compilation and validation for the standard and alternate visual databases, optional track delta, console soundtrack bank and compatible engine files.
- Added Very Low, Low, Medium, High, Very High and Ultra settings for the optional 2.01 remaster. Original remains available. The runtime can select lower mips or the installed PC resource under memory pressure.
- Documented the optional assets, expected input paths, validation and restart requirements. [Xbox 360 integration](xbox-360-integration.md) · [Build guide](docs/build.md)

### Installation, testing and known issues

- The public installer targets a supported PC 1.3 installation. It keeps existing Unlimited preferences and user music. Setup checks the game folder and supports optional local import of matching HD resources and compatible VP6 movies.
- The complete build verified 295 HD assets and their originals, 87 engine sounds, two console music files, 722 console texture records, four shader profiles and two visual databases. The console update preserved the tested executable, texture bank and settings.
- The same benchmark showed lower race FPS with vertical sync active. In the tested scene, it fell from 156.5 to 147.3 FPS. The sync-off run rose from 143.9 to 145.8 FPS. These are measurements from the tested machine and scene.
- DirectX 11, DirectX 12 and Vulkan presentation remain experimental. Coverage for physical controllers, all courses and every weather and graphics combination remains limited.
- The optional alternate track archive defaults to off due to known compatibility issues in some modes. The beta is intended for testing with a backup of your profile. [Player guide](docs/player-guide.md) · [Verification](docs/verification-1.1.0-beta.1.md)

## v1.0.1

This maintenance release fixes audio dropouts in **EAX Discx** during gameplay and at automatic track changes.

### EAX Discx fixes

- The decoder refills the playback buffer without blocking the game mixer. A larger buffer absorbs short decoder stalls.
- The next track is buffered before the current one ends. Discx also keeps playing when the original EA Trax stream cycles.
- The decoder preserves pending input samples when resampling audio.

### Installation

Close the game and run **NFSMW-Unlimited-Setup.exe** over your current Unlimited installation. For a fresh installation, select the original PC game folder with a supported 1.3 `speed.exe`. Setup includes the 295 HD resource files and preserves existing settings and music. Use **SHA256SUMS.txt** to verify the download.

### Verification

A two-player split-screen race logged zero dropped PCM frames across 1,059,456 frames and six automatic track changes, including a forced restart of the EA Trax stream. A separate test logged zero missing frames during an injected 450 ms decoder stall. The complete installer passed offline installation and reinstall checks.

## v1.0.0

The first official release of **Need for Speed Most Wanted 2005 Unlimited** brings the HD interface, local split screen, and custom music together in one offline installer for the original PC game.

### Installation

1. Download **NFSMW-Unlimited-Setup.exe** from the release assets. The installer targets Windows 7 SP1 and later on systems that can run x86 applications.
2. Close the game, run Setup, and select the original game folder containing a supported PC 1.3 `speed.exe`. Setup checks the executable and the files it replaces.
3. Launch the game normally. Setup preserves existing settings and music and keeps backups under `UnlimitedCommunity/BeforeUnlimited` inside the game folder.

Setup includes the patch, controller libraries, and 295 HD resource files. English, Spanish, French, German, Italian, Dutch, Portuguese, Polish, Russian, Japanese, Swedish, and Danish are available in Setup. The release includes **SHA256SUMS.txt** for download verification.

### Highlights

- **HD interface and scalable HUD.** The original visual style is preserved. The minimap, tachometer, pursuit panel, and music card adapt to the viewport, and the title screen preserves its artwork proportions.
- **Local split screen.** Play Quick Race and supported Custom Race events with two, three, or four players. Each driver gets an independent camera, minimap, and HUD. Each tachometer now follows its own car's RPM. The 3D scene scales per view while the HUD draws at output resolution.
- **Graphics and display.** Choose Fullscreen, Windowed, or Borderless. Set a frame limit of 30, 40, 60, 70, 90, or 144 FPS, or choose Unlimited. Advanced options include game filters, motion blur with adjustable intensity, and scene resolution scaling from 0.4× to 2.0×. The patch includes higher-resolution shadows, revised reflections, and optional Xbox 360-inspired effects.
- **EAX Discx.** Put your own audio files in `UnlimitedMusic`, then open **Options → EAX Discx**. Browse by song, album, artist, or composer. Supported formats include FLAC, WAV, MP3, Opus, and PCM. The music card reads embedded tags and cover art and uses the EA logo when a track has no readable cover. Starting a custom track makes **EAX Discx** the music toggle in **Sound**. Opening **EA Trax** switches back to the original soundtrack.
- **Audio, languages, and controls.** Sound output offers Automatic, Stereo, 5.1, and 7.1, subject to device support. Change the game language from the title menu and save subtitle preferences per language. Local controls support per-player keyboard and controller bindings, with vibration on supported devices.

### Compatibility and limitations

- **DirectX 9 remains the default.** DirectX 11, DirectX 12, and Vulkan are experimental presentation options. Most scene rendering still uses Direct3D 9. The game can fall back to DirectX 9, and presentation changes require a restart.
- **Discx uses the game's music routing, volume controls, and next-track command.** EA Trax runs silently in the background to retain native transitions. Discx uses a shared queue for menu and race contexts. The original interactive score continues to take priority where the game enables it.
- **Controller vibration was tested with virtual devices.** Physical controller coverage is still pending and depends on the device driver and exposed motor support.
- **Full HD cutscenes are optional imports.** Supply compatible VP6 files separately to install them. The installer preserves the original movies.

### Verification

The release installer passed an offline clean installation and reinstall. The test verified all 295 HD files, backups, controller libraries, Discx codecs, and preservation of the user's music folder. In-game checks covered the Discx sound switch in Options and while paused, native track advance and music volume, embedded cover art and the EA fallback, and independent tachometer movement for two, three, and four players.

### Credits and support

- HD interface work builds on [Upscaled HUD by LunicAura106](https://nfsmods.xyz/mod/1096). Local split screen builds on [Abdullah374's split-screen mod](https://github.com/Abdullah374/NFS_MW_SplitScreenMOD/tree/v2.4.1).
- [Installation and usage guide](https://github.com/XssentialPilar/Need-For-Speed-Most-Wanted-2005-Unlimited/blob/v1.0.0/README.md) · [Rendering notes](https://github.com/XssentialPilar/Need-For-Speed-Most-Wanted-2005-Unlimited/blob/v1.0.0/renderer-lab/presentation.md) · [Report an issue](https://github.com/XssentialPilar/Need-For-Speed-Most-Wanted-2005-Unlimited/issues/new)
