# Unlimited player guide

## Unlimited Manager 1.1.2

[Download Unlimited Manager](https://github.com/XssentialPilar/Need-For-Speed-Most-Wanted-2005-Unlimited/releases/download/v1.1.2/Unlimited-Manager-1.1.2.exe) for **Most Wanted (2005) for Windows, PC 1.3**. The game must already be installed. Use the same EXE for new installations, updates and repairs.

[Guides in 12 languages](installation/README.md) · [Release checksums](https://github.com/XssentialPilar/Need-For-Speed-Most-Wanted-2005-Unlimited/releases/download/v1.1.2/SHA256SUMS.txt)

## Install or update

1. Close the game. Back up your saves and any customized game files. Verify your download before running it.
2. For an update or repair, use the existing game folder containing `speed.exe`. The Manager can restore missing essential files even when the runtime is current.
3. To install essentials, run the Manager on its own. To add resources, place `Pure 360 Package.zip` or `Xtreme Package.zip` beside the Manager. Leave the original filenames and contents intact. You can also select an archive elsewhere with **Browse**.
4. Select the game folder and review the resource choice. **Essentials only** stays selected until you choose a package. You can install one ZIP at a time. Xtreme already contains the Pure files.
5. Leave room for staging and backups. Wait for the final checks to finish. Keep `UnlimitedCommunity\BeforeUnlimited` for recovery. Existing settings are preserved.

On 64-bit Windows the Manager can enable Large Address Aware on a recognized original executable after checking its backup. Other compatible executables retain their existing setting.

### Resource profiles

| Optional download | Size | Included resources |
| --- | ---: | --- |
| [**Pure 360 Package**](https://drive.google.com/file/d/1zumuom7X5ruLYg8zluS2yS8pnPMkvtB6/view?usp=drivesdk) | 8.17 GB | Xbox 360 track and EA TRAX, localized VP6 scenes, 209 remastered vehicle files and the 295-file HD interface |
| [**Xtreme Package**](https://drive.google.com/file/d/1VYOx0rxTWez--XkmgPq1wbsMpwtSPT-Y/view?usp=drivesdk) | 14.95 GB | Everything in Pure 360 plus remastered textures, 4K/8K roads and 4K HEVC video |

**Download only one ZIP.** For the best available speed from [Google Drive](https://drive.google.com/drive/folders/1l_FDzXc2m_Aq71TXzJtKQNYlowg-eF3g?hl=es), we recommend [JDownloader 2](https://jdownloader.org/download/index). Copy the file link from the table into JDownloader and keep the ZIP intact. Speed depends on your connection and Google Drive limits.

[Compare all three installation options](../README.md#choose-your-resources).

For a new installation, Pure starts with High textures and Xtreme with Ultra. Both select Xbox 360 effects and track rendering under DirectX 9. Check these options manually when keeping an existing INI. To use the PC track if a race fails to load, set `X360Track=0` under `[Graphics]` in `NFSMW-Unlimited.ini` and restart.

Pure skips older remastered roads and HEVC movies. If the 8K texture bank is already present, use a separate clean PC 1.3 folder for Pure. Installing essentials on top of a previous pack does not uninstall the pack.

### Verify the files in PowerShell

Run this command in the download folder. Compare the result with the matching line in [SHA256SUMS.txt](https://github.com/XssentialPilar/Need-For-Speed-Most-Wanted-2005-Unlimited/releases/download/v1.1.2/SHA256SUMS.txt). If it differs, download that file again before running it.

```powershell
Get-FileHash -Algorithm SHA256 -LiteralPath '.\Unlimited-Manager-1.1.2.exe'
```

The Manager verifies either ZIP automatically. For a manual check, run the command for the file you downloaded and compare the result with the table.

```powershell
Get-FileHash -Algorithm SHA256 -LiteralPath '.\Pure 360 Package.zip'
Get-FileHash -Algorithm SHA256 -LiteralPath '.\Xtreme Package.zip'
```

| Resource archive | SHA-256 |
| --- | --- |
| `Pure 360 Package.zip` | `ca1ededb4ff1317b8f608ab6cd81dbe7d56356c1042b5349c7d4823711b2d0fd` |
| `Xtreme Package.zip` | `06473fee4ab1e12916fd9d66f23681c0e6d88f2c582df40eb03dba4f77dd269a` |

### If Setup reports a problem

- **ZIP rejected.** Check that the full archive finished downloading. A renamed file may require Browse. Repacking the ZIP changes its checksum. Use the matching resource archive or choose essentials.
- **Interface or vehicle files kept.** A conflicting file can cause the entire group to be skipped to avoid a partial replacement. Check the log before retrying.
- **Text is hard to read.** Launch the Manager with `/NOSTYLE` to use the system theme.
- **Game folder rejected.** Close any running copy of the game. Check that Setup can read `speed.exe`, the `TRACKS` directory and either `GLOBAL\GLOBALB.BUN` or `GLOBAL\GlobalB.lzc`. If another mod changed the executable, try a clean PC 1.3 installation. Some executable variants remain incompatible.
- **Optional content skipped or installation incomplete.** Run Setup again with `/LOG="C:\Temp\Unlimited.log"` after creating `C:\Temp`. Check the log for the affected path, available space and file access. If the installer reports an incomplete installation, resolve the error before playing. [Reporting a problem](#save-recovery-and-problem-reports)

## Controller setup

Connect the controller before launch. Check the device in **Options → Controls**, then test steering, throttle and braking in a race. If a mapper exposes a virtual controller, test one input path at a time. Both editions include the PlayStation controller fix. Vibration support depends on the device and driver.

## Quick Race difficulty

**Very Hard is experimental.** In supported solo Quick Race events, it selects AI rivals and applies compatible performance upgrades based on the player's car and the event. The AI behavior and balance are still being tuned.

## Title screen and controller prompts

Press **Enter**, **A** on Xbox, or **Cross** on PlayStation to continue from the title screen. The on-screen hint switches between PC and controller when you use the corresponding input. In **Options → Controls**, the active controller name and the primary and secondary binding names follow recognized hardware and actual assignments. [Controller support and verification](../third-party/controllers/README.md)

## Local split screen

In **Quick Race**, select **Custom Race** for one player or use the dedicated split-screen buttons for two, three or four players. Connect controllers before joining or share a keyboard. Press **Enter** to join on keyboard and **Tab** to add another keyboard player. Use **Local controls** to assign devices and save independent bindings. Default driving layouts use the arrow keys, **WASD**, **IJKL**, and numpad **8/5/4/6**. Each pane has its own camera, position table, minimap and tachometer. The tachometer needle measures engine RPM. The numeric value displays vehicle speed.

With three players, two views appear on top and one below, with one AI opponent. Four players use four quadrants. Tollbooth events support one player. Split-screen Quick Race and Custom Race disable police and Speedbreaker.

**Digital steering in split screen** starts at 18% and reaches full input after 160 ms. A release clears the input immediately. Analog steering keeps its normal travel. Compare the same car, track and frame limit when checking a tuning change. If a key stops registering only while several players hold other keys, try different combinations in **Local controls**. Some keyboards cannot register every combination.

If frame times rise with more players, lower **Video → Advanced → Advanced effects → Resolution scale** one step and repeat the race. The scale affects each pane's scene while the HUD stays at display resolution. Both editions include the Xbox 360 world renderer and its DirectX 9 shader profiles. [Xbox 360 settings](xbox-360-integration.md)

**If the RPM needle stays above zero**, check whether the engine is idling. The car can be stationary while the engine is running. A downshift can also raise RPM while road speed drops. The needle should reach zero when the engine reports zero RPM. If it sticks or jumps across the scale, note the car, gear, race mode and HUD version when [reporting the issue](#save-recovery-and-problem-reports).

## DISCX and sound

Place your audio files in `UnlimitedMusic`. Open **Options → DISCX**, use **Refresh** after changing the library, and select a track. You can browse by title, album, artist or composer. The card uses the current track's tags and embedded front cover. Tracks without readable artwork use the EA logo.

The **Sound** menu shows the toggle for the selected music source. To return to the original soundtrack, open **EA Trax** in the Options carousel. The game's licensed-music controls, volume and scene-specific filtering apply to DISCX. The interactive score retains priority in scenes that request it.

**Automatic** chooses a speaker configuration based on the Windows playback device. **Stereo** exposes **Unlimited Matrix**, which encodes the surround mix as two-channel Lt/Rt for a compatible matrix decoder. **Output** also offers **5.1** and **7.1** when supported by the Windows playback device. Restart after changing the output mode or Unlimited Matrix.

The player supports FLAC, WAV, MP3, Opus, Ogg Vorbis, AAC, M4A, AIFF, Monkey's Audio, and raw PCM. Use the playback controls to pause, stop, seek, skip or repeat, and turn on **Shuffle** to randomize the queue. Under **Advanced Effects → EA Trax**, **Enable all** adds all 26 tracks in the original PC bank to the menu and race playlists. New profiles start with all of them enabled.

Raw `.pcm` files default to stereo 44.1 kHz signed 16-bit little-endian audio. Put a sidecar such as `Track.pcm.ini` next to the audio file to specify another format or custom tags.

```ini
[PCM]
Format=s24le
SampleRate=48000
Channels=2
[Tags]
Title=My Track
Artist=My Artist
Album=My Album
Composer=My Composer
```

[DISCX decoder and FFmpeg source](../third-party/discx-codec/README.md)

## Display and performance

- **Video → Advanced → Graphics card** lists the GPUs available to the game and an **Automatic** option. Restart to use the selected GPU. On hybrid PCs the selection applies to this copy of the game through Windows graphics preferences. If the card is unavailable at launch, the game uses an available adapter and marks the selection as a fallback.
- **Video → Frame limit** offers **30**, **40**, **60**, **70**, **90**, **144**, **Unlimited**, and **Automatic** for menus and races. Vertical sync and driver limits still apply. **Automatic** uses a 60 FPS cap with lightweight rendering. Systems with up to two logical processors available to the game also use the original 60 Hz simulation step and cubemap refresh pattern. Manual FPS and scene scale settings take precedence.
- **Lightweight rendering** automatically activates with up to four available logical processors, at most 6 GiB of system RAM, or less than 2 GiB of detected dedicated graphics memory. It defaults to 0.8 scene scale and reduces the sampling resolution of native DirectX 9 SSAO, GTAO, HBAO DX9 and Adaptive AO DX9. Material masks are streamed from mip levels up to 512 px. To override automatic detection, set `PerformanceMode` under `[Graphics]` in `NFSMW-Unlimited.ini` and restart. Use `0` for automatic, `1` for lightweight, or `2` for full effects resolution.
- Use **Video → Advanced → Advanced effects** to adjust motion blur, game filters, mirror effects and **Resolution scale**. Scene scale ranges from **0.4** to **2.0**, with **1.0** as standard. Lowering it reduces rendering work while keeping the HUD at output resolution. Split screen applies the chosen scale to each view's adaptive scene resolution.
- **Blur intensity** adjusts camera-motion trails from **0%** to **200%**. The effect builds with speed and leaves more detail near the driving focus. The **Motion blur** switch disables the effect and retains the saved intensity. With the Xbox 360 renderer and **Game filters** active, the Original profile reduces saturation by 8% while preserving luminance.
- **Ambient occlusion** offers four direct camera-depth methods in DirectX 9. **HBAO DX9** uses eight horizon directions, and **Adaptive AO DX9** adjusts its sample count to local occlusion. **SSAO** and **GTAO** remain available. The separate **HBAO+** and **CACAO** options use the vendor implementations through DirectX 11 when running DirectX 9.
- **Video → Advanced → Advanced effects → Scenic blur** softens the far scenery using camera depth in DirectX 9. Choose **Soft** for a gentler background, **Adaptive** for a profile that changes with distance, or **Cinematic** for stronger aperture blur. The player car, nearby road and HUD keep their detail. [Research and implementation](renderer/scenic-blur.md)
- **Video → Advanced → Advanced effects** includes separate **Bloom** and **Lens Flare** switches when the camera effects are available. Changes take effect during play. Bloom preserves bright halos around lamps and headlights while limiting spread across broad highlights. Lens Flare uses visible light sources and fades as local emitters move away or become obscured.
- Medium, High, Very High, and Ultra shadow quality request 1024, 2048, 3072, and 4096 px, respectively. The renderer can use a smaller supported size when allocation fails.
- **Video → Display mode** offers **Fullscreen**, **Windowed**, and **Borderless**. Changes to **Presentation API** take effect after restarting. DirectX 9 supports the Xbox 360 world shaders, and the DirectX 11, DirectX 12 and Vulkan presentation modes are experimental. [Technical details](renderer/presentation.md)
- Optional timing logs are written to `%TEMP%\NFSMW-graphics.log` after enabling `FrameStatistics=1` under `[Diagnostics]` in `NFSMW-Unlimited.ini`. Disable the option after collecting a trace.
- During a single-player race, cubemap updates are spread across frames. Low and medium update two and three faces per frame, respectively. High uses three faces at fast presentation rates and all six at lower rates. Camera cuts and display resets refresh the full cubemap.

## Textures, language and cutscenes

- In **Video → Advanced → Advanced effects → Textures**, choose **Very Low** (256 px), **Low** (512 px), **Medium** (1024 px), **High** (2048 px), **Very High** (4096 px), **Ultra** (8192 px), or **Original**. Restart the game. The setting limits the size of installed textures. The remastered 8K bank is exclusive to Xtreme.
- Open **Options → Languages** to select an installed language and toggle subtitles. Confirm to reload the interface language in the current session. The patch saves subtitle preferences per language. Spoken cutscene audio comes from the installed movies.
- Both resource packs include 69 localized VP6 destinations across 32 scenes. The Manager uses only filenames matching originals in the game movie directory.
- Xtreme pairs these scenes with 4K HEVC video. Playback keeps localized VP6 audio and falls back to VP6 video when needed. [Cutscene requirements](xbox-360-integration.md#full-hd-cutscenes)
- Controller vibration defaults to on when the driver exposes compatible motors. Set `Vibration=0` under `[Controller]` in `NFSMW-Unlimited.ini` to disable it. [Controller support](../third-party/controllers/README.md)

## Save recovery and problem reports

If a profile is rejected, use the recovery steps before restoring or replacing files manually. [Save recovery guide](save-recovery.md)

When reporting a problem, include the release tag, Windows version, resolution, presentation API, graphics options, reproduction steps, and a description of any optional asset packs. For races, include the track, mode and player count. Share only relevant log lines and remove personal paths and profile information. [Report an issue](https://github.com/XssentialPilar/Need-For-Speed-Most-Wanted-2005-Unlimited/issues/new)
