# Need for Speed Most Wanted 2005 Unlimited

[![Need for Speed Most Wanted Unlimited • Standard Edition 1.1.1](docs/images/v1.1.1/rockport.jpg)](docs/images/v1.1.1/README.md)

[**Download Standard Edition 1.1.1**](https://github.com/XssentialPilar/Need-For-Speed-Most-Wanted-2005-Unlimited/releases/download/v1.1.1/NFSMW-Unlimited-Standard-Setup.exe) · [SHA-256](https://github.com/XssentialPilar/Need-For-Speed-Most-Wanted-2005-Unlimited/releases/download/v1.1.1/SHA256SUMS.txt) · [Release notes](https://github.com/XssentialPilar/Need-For-Speed-Most-Wanted-2005-Unlimited/releases/tag/v1.1.1) · [Player guide](docs/player-guide.md) · [Gallery](docs/images/v1.1.1/README.md)

Race three friends through Rockport on one PC. Play your own music through the game's sound system, turn on Xbox 360 lighting and keep the instruments sharp even when you lower the 3D resolution.

Unlimited is an unofficial patch by **XssentialPilar** for **Need for Speed Most Wanted (2005), PC 1.3**. Our goal is to keep Unlimited playable on the same low-end PCs that run the original game. [Find settings for your PC](#performance-settings-for-your-pc).

## What's new in 1.1.1

| [Startup and display resets](docs/images/v1.1.1/downtown.jpg) | [Shared keyboard steering](docs/images/v1.1.1/traffic.jpg) |
| --- | --- |
| [![The active resolution is retained at startup and after a reset](docs/images/v1.1.1/downtown.jpg)](docs/images/v1.1.1/downtown.jpg) | [![The first keyboard sample reaches the handling model](docs/images/v1.1.1/traffic.jpg)](docs/images/v1.1.1/traffic.jpg) |

The startup fix addresses a garage or menu that occupied only the top-left corner of the screen. Split screen now passes the first steering input from a shared keyboard directly to the game's handling model. The tachometer now follows the engine through downshifts and idle in both solo and local races.

[All seven illustrated changes](docs/images/v1.1.1/README.md) · [What we tested](docs/verification-1.1.1.md) · [Known testing limits](docs/verification-1.1.1.md#remaining-checks)

## Downloads and setup

You need a compatible installation of the original PC game on Windows 7 SP1 or later with support for 32-bit applications. Close the game and back up your saves before running either installer.

| What you want | What to install |
| --- | --- |
| A fresh installation or an update | [Standard Edition 1.1.1](https://github.com/XssentialPilar/Need-For-Speed-Most-Wanted-2005-Unlimited/releases/download/v1.1.1/NFSMW-Unlimited-Standard-Setup.exe) brings the runtime, controller support, local split screen, HD interface, Xbox 360 graphics, 87 engine sound replacements and DISCX together in one EXE. |
| 8K textures, 209 remastered vehicle files, the Xbox 360 soundtrack and 32 distinct 4K cinematics | Install [Full Edition 1.1.0 from Google Drive](https://drive.google.com/drive/folders/1DQrzy52llUevAgsKr4RMWC3SNps6bStw?usp=drive_link) **first**, then run Standard 1.1.1 in the same game folder. If you already have Full, run only Standard. |

**For Full**, download both `NFSMW-Unlimited-Setup.exe` and `NFSMW-Unlimited-Setup-1.bin` (14.22 GB total). Extract any ZIP archives, keep both files together with their original names and [check both hashes](docs/checksums/v1.1.0-full.txt). Run only the EXE. [Full installation guide](docs/player-guide.md#installing-full-from-google-drive)

**Standard replaces Compact.** You can skip the old Console Update. [Download the guides in 12 languages](https://github.com/XssentialPilar/Need-For-Speed-Most-Wanted-2005-Unlimited/releases/download/v1.1.1/NFSMW-Unlimited-Download-Guide.zip) or [read them online](docs/installation/README.md).

1. [Check the SHA-256 hash](docs/player-guide.md#verify-the-files-in-powershell) of the Standard installer against [SHA256SUMS.txt](https://github.com/XssentialPilar/Need-For-Speed-Most-Wanted-2005-Unlimited/releases/download/v1.1.1/SHA256SUMS.txt).
2. Run `NFSMW-Unlimited-Standard-Setup.exe`. Select the folder containing `speed.exe` and choose **Check folder**.
3. On **Options**, leave the HD HUD selected to install it if compatible, or clear it to keep your current interface. Leave **Optional cutscenes** blank unless you want to import compatible VP6 files.
4. Review the summary and select **Install**. The last page reports skipped content. Start the game with your usual shortcut.
5. For Xbox 360 lighting and shaders, choose **DirectX 9** and enable **Xbox 360 effects** in **Video**, then restart the game.

![Standard Setup showing installation progress](docs/images/v1.1.1/setup.png)

The progress bar tracks the transfer and reserves 100% for a successful finish. Additional checks and optional imports report their own progress. Use `/NOSTYLE` for the system appearance. Updates preserve settings, music and compatible Full assets and skip identical runtime and controller DLLs. If any of the 295 HD interface files is incompatible, Setup keeps the entire existing HUD.

On 64-bit Windows, Setup can give the game up to 4 GB of virtual address space by enabling **Large Address Aware**. It only does this for the recognized original `speed.exe` after verifying a backup under `UnlimitedCommunity\BeforeUnlimited`. Other compatible executables keep their existing setting. [Compatibility rules](docs/compatibility-tests.md#compatibility-rules)

## Local split screen

![Two, three and four players sharing one screen](docs/images/v1.1.1/local.jpg)

Open **Quick Race** and select two, three or four players. Connect controllers before joining, or press **Enter** to join on keyboard and **Tab** to add another keyboard player. Assign devices and change bindings in **Local controls**. Each driver gets a camera, minimap, position table and tachometer.

**New in 1.1.1** · Keyboard steering reaches the game's handling model on the first input sample. Split screen avoids repeated minimap searches and HUD layout calculations. In both solo and split screen, the tachometer scale follows each car's engine. A downshift can raise the needle while you slow down. At a stop it shows idle RPM, reaching zero when the engine reports zero.

Police and Speedbreaker are disabled in split-screen races. Tollbooth is solo only. **Very Hard** in solo Quick Race is experimental. [Layouts, default keys and troubleshooting](docs/player-guide.md#local-split-screen)

## Rockport on PC

![Rockport streets and skyline](docs/images/v1.1.1/skyline.jpg)

The seven illustrated changes use edited solo gameplay captures. The installer preview shows the actual wizard. [How the artwork was made](installer/artwork/README.md#rockport-photography-and-lettering)

Unlimited converts console textures, garage assets and lighting data into resources the PC engine can load. Adjust **Bloom** and **Lens Flare** independently, choose shadows up to 4096 pixels and switch between fullscreen, borderless and windowed play. On compatible Spanish installations, Standard also pairs the 4K EA opening with its matching 119-frame VP6 for localized audio and timing. [Xbox 360 integration](docs/xbox-360-integration.md)

Version 1.1.1 keeps the startup quality preset from switching the game back to a smaller resolution. The Xbox 360 renderer now sizes its buffers to the active DirectX 9 output after startup and display resets. This addresses a case where the garage and menus occupied only the upper-left corner. DirectX 11, DirectX 12 and Vulkan presentation remain experimental.

## DISCX and sound

![The in-game DISCX music menu](docs/images/v1.1.1/discx.jpg)

Put your music in `UnlimitedMusic` and select **Options → DISCX → Refresh**. Browse by artist, album or composer. The song card shows embedded cover art. The interactive score still takes priority when the game requests it. **Unlimited Matrix** sends surround sound over stereo to a compatible matrix decoder. [Audio formats and output settings](docs/player-guide.md#discx-and-sound)

## Performance settings for your PC

![A police pursuit in Rockport](docs/images/v1.1.1/pursuit.jpg)

Try the same pursuit or split-screen race after each change. Lower **Video → Advanced → Advanced effects → Resolution scale** to reduce the workload in each view while keeping the HUD at display resolution.

| Starting point | Resolution scale | Video → Frame limit |
| --- | --- | --- |
| Low-end PC | 0.8 | Try 30 FPS, then 40 if the race stays smooth. |
| Mid-range PC | 1.0 | Try 60 FPS and lower the scale if extra players slow things down. |
| High-refresh display | 1.0 | Try 90 or 144 FPS if the PC and display can sustain it. |

Automatic lightweight rendering starts at 0.8 scale and reduces ambient occlusion sampling on lower-spec hardware. **Automatic** caps the frame rate at 60 FPS in this mode. You can override both settings. [Hardware thresholds and manual settings](docs/player-guide.md#display-and-performance)

## Help and development

- [Save recovery](docs/save-recovery.md) explains how Unlimited checks writes, keeps profile revisions and recovers a damaged save.
- [Report a problem](https://github.com/XssentialPilar/Need-For-Speed-Most-Wanted-2005-Unlimited/issues/new) with the game version, graphics settings, track and player count. For steering issues, include the device and keys or buttons involved. Remove personal paths from logs.
- [Runtime source map](src/README.md) / [Installer components](installer/README.md) / [Test index](tests/README.md)
- [Build from source](docs/build.md) on Windows. Start with `./installer/build.ps1 -RuntimeOnly -OutputDirectory ./dist/runtime-dev` for a development installer. [Standard builds](docs/build.md#standard-all-in-one-installer) require additional game and asset inputs.
- [1.1.1 verification](docs/verification-1.1.1.md) · [Reproduce the checks](docs/compatibility-tests.md) · [Renderer lab](docs/renderer/README.md) · [Changelog](docs/CHANGELOG.md)

## Credits and licensing

**XssentialPilar** develops Unlimited's original features, engine integrations, conversion tools and installer. The local multiplayer work builds on **Abdullah374**’s split-screen restoration and four-player hooks. The **Xbox 360 Stuff Pack 4.2 team** supplied the renderer, shaders and resources behind the console integration.

The [MIT License](LICENSE) covers Unlimited's original code and documentation. Third-party code and assets retain their respective terms. [Full credits, upstream projects and licenses](docs/CREDITS.md)
