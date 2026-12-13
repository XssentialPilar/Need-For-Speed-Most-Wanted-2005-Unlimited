# Need for Speed Most Wanted 2005 Unlimited

**Our goal is to make Unlimited playable on any PC that can run the original game.** We designed and optimized the mod for everything from very low-end PCs to high-end gaming rigs. [Find settings for your PC](#performance-settings-for-your-pc)

Unlimited is an unofficial engine patch for Need for Speed: Most Wanted (2005), PC 1.3, developed by XssentialPilar. It is for players who want Rockport to feel the way it did in 2005, with the Xbox 360 edition as the visual reference. Higher-resolution textures, refined shadows, and camera effects are tuned to preserve the original art direction, color palette, and atmosphere.

The patch integrates compatible Xbox 360 and remastered assets into the PC game's own loading and rendering systems. It also extends local split screen and adds DISCX, modern display controls, and protection against save corruption.

You can tune the 3D rendering workload independently of the HUD, so menus and instruments stay sharp as you lower scene resolution.

[Full Edition on Google Drive](https://drive.google.com/drive/folders/1DQrzy52llUevAgsKr4RMWC3SNps6bStw?usp=drive_link) · [Latest GitHub release](https://github.com/XssentialPilar/Need-For-Speed-Most-Wanted-2005-Unlimited/releases/latest) · [Player guide](docs/player-guide.md) · [Changelog](CHANGELOG.md) · [Credits](CREDITS.md) · [MIT license](LICENSE)

## Stable release 1.1.0

Choose **Full** for the complete remaster, **Compact** for a smaller installation, or **Console Update** to refresh an existing Unlimited installation with the Xbox 360 texture bank. All three include the SDL3 controller fix, analog input and rumble refinements, updated vehicle lighting and material occlusion. The experimental native executable is excluded. [Verification](docs/verification-1.1.0.md)

## What makes Unlimited different

### Native integration of external assets

Unlimited converts compatible files from external packs into resources the PC game loads directly. Its build tools map textures to PC resource IDs, compile the Xbox 360 and optional 8K texture banks, prepare garage archives and lighting databases, and validate console audio for the game's sound banks. Unlimited adapts the upstream renderer's startup and shader lookup so the game can load it in-process on DirectX 9. The original packs serve as build inputs. Setup installs the converted resources, and players launch the game through the usual `speed.exe` and control the effects from the Video menu. [Xbox 360 integration and asset inventory](xbox-360-integration.md) · [Build pipeline](docs/build.md)

Unlimited offers native shadow settings at 2048, 3072 and 4096 pixels. The movie player can open validated Xbox 360 NTSC VP6 films at 30 FPS using the existing localized filename. Full pairs 32 distinct 4K videos at 30 FPS with 69 localized filenames. The installed movie files determine which English or Spanish audio tracks Setup can use. Compact supports importing a prepared VP6 folder. [Xbox 360 movie import](xbox-360-integration.md#full-hd-cutscenes)

### Camera effects and shadows

1.1.0 adds independent **Bloom** and **Lens Flare** controls in Advanced Effects. Bloom limits the spread from broad highlights to retain road and sky detail. Lens Flare follows visible light sources and distinguishes sunlight, vehicle lights and tunnel tubes. Vehicle contact shadows are rendered live, and remastered cinematics use the flat 2D presentation. [Player settings](docs/player-guide.md#display-and-performance) · [1.1.0 verification](docs/verification-1.1.0.md)

### Title screen, controls, and Quick Race

The title screen rotates through three original game artworks with soft crossfades, feathered edges, and animated police lights. Press Enter to continue. Xbox and PlayStation prompts follow the device in use, and Controls shows binding names for recognized controllers. Beta.3 fixes a crash when starting a race with a controller connected. **Very Hard in solo Quick Race is experimental.** Rival selection, upgrades, and AI behavior depend on the car and event. [Controller support](third-party/controllers/README.md) · [Beta.3 verification](docs/verification-1.1.0-beta.3.md)

### Local split screen

Unlimited builds on Abdullah374's restoration of the PC split-screen code and his four-player engine hooks. It adapts race setup for **two, three and four players** in supported Quick Race and Custom Race events, with **Local controls** for device assignment, independent bindings and shared keyboard play. Unlimited scales the race HUD to each viewport and updates each driver's minimap and tachometer independently. On DirectX 9 it runs the Xbox 360 world passes per view with separate reflection and post-processing state. Adaptive scene resolution reduces the rendering cost while each HUD draws at full output resolution. [Split-screen captures](renderer-lab/xbox360-split-screen.jpg) · [Development and upstream credits](CREDITS.md)

### DISCX, display and save recovery

- **DISCX and Unlimited Matrix.** Play your own music through the game's mixer, song controls and native song card with embedded cover art. The interactive score retains priority when requested by the game. Stereo output offers **Unlimited Matrix**, which encodes the 5.1 mix as stereo Lt/Rt for compatible matrix decoders. [Music and audio settings](docs/player-guide.md#discx-and-sound)
- **Display and interface.** Choose fullscreen, windowed or borderless mode, set an FPS cap or select **Unlimited**, and change the 3D scene resolution independently of the HUD. The HD interface scales with the display, and the in-game language selector can reload installed languages and save subtitle preferences. [Display and performance](docs/player-guide.md#display-and-performance)
- **Save protection.** Unlimited prevents failed or incomplete writes from corrupting your save and costing you career progress. It validates each manual save and autosave before replacing the active profile and checks for conflicting external edits. If the active file is damaged, Unlimited can recover progress from a verified, compatible revision. [Save recovery guide](docs/save-recovery.md)

### Stability, performance and load times

Unlimited fixes a crash during save error handling, improves texture streaming during graphics resets, and groups resource reads to reduce loading overhead. In the beta's tested DirectX 9 setup, median menu frame time fell from 16.67 ms to 5.55 ms with vertical sync on, and time to gameplay fell from 4.32 s to 4.21 s with vertical sync off and a warm file cache. Work continues on stability, frame pacing and load times across hardware and graphics settings. [Beta measurements and test conditions](docs/verification-1.1.0-beta.1.md)

### Performance settings for your PC

> **Tip for very low-end PCs**
> If the frame rate fluctuates throughout a race, try **Video → Frame limit → 30 FPS**. Choosing a limit your PC can sustain may improve frame pacing and reduce GPU load. If the game often drops below 30 FPS, lower **Video → Advanced → Advanced effects → Resolution scale** and test the same race again.

| Hardware | Suggested starting point |
| --- | --- |
| Entry-level | Start with **0.8** resolution scale and **30 FPS**. Try **40 FPS** if your PC maintains it through traffic and pursuits. |
| Mid-range | Try **1.0** scale and **60 FPS**. If performance dips in split screen, reduce the scene scale and check each player's view. |
| High-end | Start at **1.0** and try **90** or **144 FPS** on a compatible display. Increase the scale above **1.0** for finer detail if your GPU has headroom. |

**Automatic lightweight rendering** activates when the game detects four or fewer available logical processors, 6 GiB or less of system RAM, or less than 2 GiB of dedicated graphics memory. It defaults to **0.8** scene scale and reduces the sampling resolution of several ambient occlusion effects. With this mode active, the **Automatic** frame limit targets 60 FPS. You can still select a lower cap manually.

These settings are starting points. Test them during a pursuit or a split-screen race, where the workload can differ from the menus. [Display settings and manual overrides](docs/player-guide.md#display-and-performance)

## Downloads and setup

Unlimited requires a compatible installation of **Need for Speed: Most Wanted (2005), PC 1.3** on Windows 7 SP1 or later with x86 application support.

| Download | What it installs |
| --- | --- |
| [Full Edition v1.1.0 (14.22 GB) · Google Drive](https://drive.google.com/drive/folders/1DQrzy52llUevAgsKr4RMWC3SNps6bStw?usp=drive_link) | Includes Compact plus 8K textures, the Xbox 360 soundtrack, 4K cinematics and 209 vehicle files. Download both the EXE and BIN. |
| [Compact Edition v1.1.0 (776.66 MB)](https://github.com/XssentialPilar/Need-For-Speed-Most-Wanted-2005-Unlimited/releases/download/v1.1.0/NFSMW-Unlimited-Compact-Setup.exe) | Current GitHub installer for PC 1.3. Includes the 1.1.0 runtime, HD interface, Xbox 360 graphics and engine sounds, DISCX, local split screen, and the 4K HEVC EA opening for compatible Spanish installations. |
| [Console Update v1.1.0 (591.13 MB)](https://github.com/XssentialPilar/Need-For-Speed-Most-Wanted-2005-Unlimited/releases/download/v1.1.0/NFSMW-Unlimited-Console-Update.exe) | Updates an existing Unlimited installation with the Xbox 360 texture bank. It keeps installed optional assets and settings. |
| [1.1.0 installation guide ZIP, 12 languages](https://github.com/XssentialPilar/Need-For-Speed-Most-Wanted-2005-Unlimited/releases/download/v1.1.0/NFSMW-Unlimited-Download-Guide.zip) | Download links, SHA-256 checks, and installation steps for each package. [Read the guides online](docs/installation/README.md) |

**Installing Full**

Keep `NFSMW-Unlimited-Setup.exe` and `NFSMW-Unlimited-Setup-1.bin` in the same folder with their original names. Run only the EXE. If Drive packages the download into ZIP files, extract both setup files before launching. Check both hashes against the [Full manifest](docs/checksums/v1.1.0-full.txt). You can install Full directly over a supported PC 1.3 installation.

**Steps for all editions**

1. Close the game and back up your profiles.
2. Download the edition you need and verify its files. [Full SHA-256](docs/checksums/v1.1.0-full.txt) · [Compact and Console Update SHA-256](https://github.com/XssentialPilar/Need-For-Speed-Most-Wanted-2005-Unlimited/releases/download/v1.1.0/SHA256SUMS.txt)
3. Run Setup, select the folder containing the supported PC 1.3 `speed.exe`, and launch the game from your usual shortcut.
4. To use the Xbox 360 world shaders, select **DirectX 9**, enable **Xbox 360 effects** in the Video menu, and restart.

For Full, keep `MOVIES`, `MOVIES_HD` and `MOVIES_HEVC` together in the game directory. The player uses localized audio and can fall back to VP6 video. If Setup finds a missing or modified vehicle archive, it preserves the entire installed vehicle set.

The Compact installer keeps compatible optional assets already installed by the Full Edition. Setup backs up replaced files under `UnlimitedCommunity/BeforeUnlimited`. The DirectX 11, DirectX 12, and Vulkan presentation modes are experimental. [Player guide](docs/player-guide.md) · [Release notes](https://github.com/XssentialPilar/Need-For-Speed-Most-Wanted-2005-Unlimited/releases/tag/v1.1.0)

## Credits and licensing

XssentialPilar develops Unlimited's original features, in-engine adaptations, asset conversion tools and installer. The credits list the upstream code and assets that support each area. The **MIT License** covers Unlimited's original code and documentation. Third-party components retain their own terms. [Credits and upstream sources](CREDITS.md) · [Project license](LICENSE)

## Help and development

- [Player guide](docs/player-guide.md) · [Save recovery](docs/save-recovery.md) · [Report an issue](https://github.com/XssentialPilar/Need-For-Speed-Most-Wanted-2005-Unlimited/issues/new)
- [Build guide](docs/build.md) · [Xbox 360 integration](xbox-360-integration.md) · [Renderer lab](renderer-lab/README.md) · [Changelog](CHANGELOG.md)
