# Need for Speed Most Wanted 2005 Unlimited

[![Most Wanted Unlimited · Unlimited Manager 1.1.2](docs/images/v1.1.2/rockport.jpg)](https://github.com/XssentialPilar/Need-For-Speed-Most-Wanted-2005-Unlimited/releases/tag/v1.1.2)

Race through Rockport with up to three friends on one PC. Bring Xbox 360 lighting to the streets, play your library through DISCX and adjust 3D resolution independently of the HUD. Unlimited is an unofficial patch by **XssentialPilar** for **Need for Speed Most Wanted (2005), Windows PC 1.3**. The game must already be installed.

## Downloads

[**Download Unlimited Manager 1.1.2**](https://github.com/XssentialPilar/Need-For-Speed-Most-Wanted-2005-Unlimited/releases/download/v1.1.2/Unlimited-Manager-1.1.2.exe) · 262.2 MB · Windows PC 1.3

| Optional download | Size | Included resources |
| --- | ---: | --- |
| [**Pure 360 Package**](https://drive.google.com/file/d/1zumuom7X5ruLYg8zluS2yS8pnPMkvtB6/view?usp=drivesdk) | 8.17 GB | Xbox 360 track and EA TRAX, localized VP6 scenes, 209 remastered vehicle files and the 295-file HD interface |
| [**Xtreme Package**](https://drive.google.com/file/d/1VYOx0rxTWez--XkmgPq1wbsMpwtSPT-Y/view?usp=drivesdk) | 14.95 GB | Everything in Pure 360 plus remastered textures, 4K/8K roads and 4K HEVC video |

**Download only one ZIP.** For the best available speed from [Google Drive](https://drive.google.com/drive/folders/1l_FDzXc2m_Aq71TXzJtKQNYlowg-eF3g?hl=es), we recommend [JDownloader 2](https://jdownloader.org/download/index). Copy the file link from the table into JDownloader and keep the ZIP intact. Speed depends on your connection and Google Drive limits.

[Installation in 12 languages](https://github.com/XssentialPilar/Need-For-Speed-Most-Wanted-2005-Unlimited/releases/download/v1.1.2/Unlimited-Installation-Guides-1.1.2.zip) · [SHA-256](https://github.com/XssentialPilar/Need-For-Speed-Most-Wanted-2005-Unlimited/releases/download/v1.1.2/SHA256SUMS.txt) · [Release notes](docs/releases/v1.1.2.md) · [Player guide](docs/player-guide.md)

Use the same installer for a new installation, an update or a repair. **Already playing Unlimited?** Close the game, back up your saves and run the Manager in your existing game folder. Leave **Essentials only** selected to update the runtime and restore missing essential files while keeping your settings. You can run it again even if the game already reports 1.1.2.

## What's new on the road

In 1.1.1 a short steering tap in split screen could send full lock on the first sample. In 1.1.2 a key or digital steering button starts at **18%** on the first sample and reaches full input after **160 ms** of continuous pressure. Release to clear it immediately. Reverse to start again in the other direction.

Each player has a separate input curve. Analog sticks retain their travel. The game still determines how the car reacts through its handling, upgrades and tuning. [Input tests and limits](docs/verification-1.1.2.md)

## Choose your resources

Close the game, back up your saves and point Manager at the folder containing `speed.exe`. **Essentials only** is preselected, even with both archives present. For an optional pack, keep the ZIP intact beside the EXE or use **Browse**. Select **one** pack and review the summary before installation.

| Component | Essentials | Pure 360 Package | Xtreme Package |
| --- | :---: | :---: | :---: |
| Split screen, controller support, DISCX and 87 engine sounds | ✓ | ✓ | ✓ |
| Xbox 360 lighting, occlusion and 722 textures including 42 road maps | ✓ | ✓ | ✓ |
| Xbox 360 track | From compatible PC data | Included | Included |
| HD interface (295 files) and remastered vehicles (209 files) | — | ✓ | ✓ |
| Console EA TRAX and localized VP6 scenes | — | ✓ | ✓ |
| Remastered texture bank, 4K/8K roads and 4K HEVC video | — | — | ✓ |

[Package inventory](installer/manager/README.md) · [Folder checks and backups](docs/player-guide.md#install-or-update)

## Local split screen

![Two, three and four players sharing one screen](docs/images/v1.1.1/local.jpg)

Open **Quick Race** and select two, three or four players. Connect controllers before joining, or press **Enter** to join on keyboard and **Tab** to add another keyboard player. Assign devices and change bindings in **Local controls**. Each driver gets a camera, minimap, position table and tachometer.

Split screen avoids repeated minimap searches and HUD layout calculations. In both solo and split screen, the tachometer scale follows each car's engine. A downshift can raise the needle while you slow down. At a stop it shows idle RPM, reaching zero when the engine reports zero.

Police and Speedbreaker are disabled in split-screen races. Tollbooth is solo only. **Very Hard** in solo Quick Race is experimental. [Layouts, default keys and troubleshooting](docs/player-guide.md#local-split-screen)

## Rockport on PC

![Rockport streets and skyline](docs/images/v1.1.1/skyline.jpg)

Unlimited converts console textures, garage assets and lighting data into resources the PC engine can load. Adjust **Bloom** and **Lens Flare** independently, choose shadows up to 4096 pixels and switch between fullscreen, borderless and windowed play. [Xbox 360 integration](docs/xbox-360-integration.md)

Unlimited keeps the startup quality preset from switching the game back to a smaller resolution. The Xbox 360 renderer now sizes its buffers to the active DirectX 9 output after startup and display resets. This addresses a case where the garage and menus occupied only the upper-left corner. DirectX 11, DirectX 12 and Vulkan presentation remain experimental.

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
- [Build from source](docs/build.md) on Windows. Start with `./installer/build.ps1 -RuntimeOnly -OutputDirectory ./dist/runtime-dev` for a development installer. [Manager builds](installer/manager/README.md) require additional local inputs.
- [1.1.2 verification](docs/verification-1.1.2.md) · [Reproduce the checks](docs/compatibility-tests.md) · [Renderer lab](docs/renderer/README.md) · [Changelog](docs/CHANGELOG.md)

## Credits and licensing

**XssentialPilar** develops Unlimited's original features, engine integrations, conversion tools and installer. The local multiplayer work builds on **Abdullah374**’s split-screen restoration and four-player hooks. The **Xbox 360 Stuff Pack 4.2 team** supplied the renderer, shaders and resources behind the console integration.

The [MIT License](LICENSE) covers Unlimited's original code and documentation. Third-party code and assets retain their respective terms. [Full credits, upstream projects and licenses](docs/CREDITS.md)
