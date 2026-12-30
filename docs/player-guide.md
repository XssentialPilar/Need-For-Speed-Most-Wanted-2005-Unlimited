# Player guide

Unlimited is a community patch for **Need for Speed Most Wanted (2005) for Windows, PC version 1.3**. You need the installed game. The graphics improvements draw on the Xbox 360 edition.

## Choose a download

| Edition | What to download |
| --- | --- |
| [Standard Edition 1.1.1 on GitHub](https://github.com/XssentialPilar/Need-For-Speed-Most-Wanted-2005-Unlimited/releases/download/v1.1.1/NFSMW-Unlimited-Standard-Setup.exe) | One EXE for a new installation or an update. Includes the runtime, controller support, local split screen, HD interface, Xbox 360 graphics and engine sounds, DISCX and a Spanish EA opening for compatible installations. [SHA256SUMS.txt](https://github.com/XssentialPilar/Need-For-Speed-Most-Wanted-2005-Unlimited/releases/download/v1.1.1/SHA256SUMS.txt) |
| [Full Edition 1.1.0 on Google Drive](https://drive.google.com/drive/folders/1DQrzy52llUevAgsKr4RMWC3SNps6bStw?usp=drive_link) | Both the EXE and BIN, 14.22 GB in total. Includes the 1.1.0 runtime, 8K textures, the Xbox 360 soundtrack, 4K cinematics and 209 vehicle files. [Full checksums](checksums/v1.1.0-full.txt) |

The [download and installation guide in 12 languages](https://github.com/XssentialPilar/Need-For-Speed-Most-Wanted-2005-Unlimited/releases/download/v1.1.1/NFSMW-Unlimited-Download-Guide.zip) is an optional ZIP. You can also [choose a language online](installation/README.md).

**Previous releases.** Standard replaces Compact. The [1.1.0 Console Update](https://github.com/XssentialPilar/Need-For-Speed-Most-Wanted-2005-Unlimited/releases/tag/v1.1.0) was for existing installations with the Xbox 360 texture bank. Skip it when installing Standard.

## Standard Edition 1.1.1

Keyboard steering in split screen now responds on the first input sample. The tachometer uses a scale suited to each car and shows actual engine RPM, including idle. Setup checks whether it can install the complete HD interface before replacing any part of it. [What was tested](verification-1.1.1.md)

If you already have Full Edition 1.1.0, you can run Standard on the same compatible installation to update the runtime. Standard keeps the existing Full texture bank, soundtrack and vehicle remaster. To get both the Full assets and the newer runtime on a fresh installation, install Full first, then Standard. Leave the optional cutscene field empty to avoid importing replacement videos.

## Install or update

1. Close the game. Back up `Documents\NFS Most Wanted` and, if present, `Documents\Unlimited Save Recovery`. If you use mods, also back up your game folder.
2. [Check the downloaded files](#verify-the-files-in-powershell) against the manifest for your edition. Run the EXE. The following steps describe Standard.
3. Select your language. **What’s new** on the welcome page summarizes the changes. Under **Game folder**, select the folder containing `speed.exe` and choose **Check folder**.
4. On **Options**, leave **Install the HD HUD if the game files are compatible** selected to try the HD interface. Clear it to keep your existing HUD. Under **Optional cutscenes**, leave the field blank or browse to a folder of [compatible VP6 files](#textures-language-and-cutscenes).
5. Review **Summary** and choose **Install**. Read the final page for any skipped content. After a successful installation, **Open folder** takes you to the game directory.
6. Start `speed.exe` or use your usual shortcut. To use the Xbox 360 renderer, select DirectX 9 and enable **Xbox 360 effects** in Video. Restart after changing the presentation API, console effects, texture quality or audio output.

Setup keeps your existing `NFSMW-Unlimited.ini` and user music. It stores backups of supported replacements under `UnlimitedCommunity\BeforeUnlimited`. On 64-bit Windows, Setup can enable Large Address Aware on the recognized original executable after backing it up. This gives the 32-bit game up to 4 GB of virtual address space.

### Verify the files in PowerShell

Open PowerShell in the download folder and run the command for your edition.

```powershell
# Standard Edition 1.1.1
Get-FileHash -LiteralPath '.\NFSMW-Unlimited-Standard-Setup.exe' -Algorithm SHA256

# Full Edition 1.1.0
Get-FileHash -LiteralPath '.\NFSMW-Unlimited-Setup.exe', '.\NFSMW-Unlimited-Setup-1.bin' -Algorithm SHA256
```

Compare each hash with the matching filename in the [Standard manifest](https://github.com/XssentialPilar/Need-For-Speed-Most-Wanted-2005-Unlimited/releases/download/v1.1.1/SHA256SUMS.txt) or the [Full manifest](checksums/v1.1.0-full.txt). If a value differs, download that file again and verify it before running Setup.

### If Setup reports a problem

- **Text is hard to read.** Start Standard Setup with `/NOSTYLE` to use the system style and a text heading. The installation options stay the same.
- **Game folder rejected.** Close any running copy of the game. Check that Setup can read `speed.exe`, the `TRACKS` directory and either `GLOBAL\GLOBALB.BUN` or `GLOBAL\GlobalB.lzc`. If another mod changed the executable, try a clean PC 1.3 installation. Some executable variants remain incompatible.
- **HD interface skipped.** If a file is missing, modified or protected, Setup keeps the entire existing HUD. Other compatible components can still install. To keep your HUD deliberately, clear the HD option or start Setup with `/MERGETASKS=!hdhud`.
- **Optional content skipped or installation incomplete.** Run Setup again with `/LOG="C:\Temp\Unlimited.log"` after creating `C:\Temp`. Check the log for the affected path, available space and file access. If the installer reports an incomplete installation, resolve the error before playing. [Reporting a problem](#save-recovery-and-problem-reports)

### Installing Full from Google Drive

Keep `NFSMW-Unlimited-Setup.exe` and `NFSMW-Unlimited-Setup-1.bin` in the same folder with their original names. If Drive supplies ZIP archives, extract them first. Run only the EXE. If Setup asks for a disk, confirm that the BIN finished downloading and matches the 1.1.0 EXE.

Full installs its assets in one pass. It backs up supported vehicle archives and keeps the existing vehicle set if an archive is missing or modified. If Setup skips the vehicle pack, check the log for the affected file.

### Checking cinematics and audio

Full Edition includes 32 distinct HEVC scenes at 3840 × 2160 and 30 FPS. The 69 localized names let the game match scenes to the original movie files. English and Spanish voices depend on the matching files already present in `MOVIES`. Keep `MOVIES_HD` and `MOVIES_HEVC` alongside it. Changing the interface language alone cannot add a missing dub.

## Controller setup

Connect the controller before launch. Check the device in **Options → Controls**, then test steering, throttle and braking in a race. If a mapper exposes a virtual controller, test one input path at a time. Both editions include the PlayStation controller fix. Vibration support depends on the device and driver.

## Quick Race difficulty

**Very Hard is experimental.** In supported solo Quick Race events, it selects AI rivals and applies compatible performance upgrades based on the player's car and the event. The AI behavior and balance are still being tuned.

## Title screen and controller prompts

Press **Enter**, **A** on Xbox, or **Cross** on PlayStation to continue from the title screen. The on-screen hint switches between PC and controller when you use the corresponding input. In **Options → Controls**, the active controller name and the primary and secondary binding names follow recognized hardware and actual assignments. [Controller support and verification](../third-party/controllers/README.md)

## Local split screen

In **Quick Race**, select **Custom Race** for one player or use the dedicated split-screen buttons for two, three or four players. Connect controllers before joining or share a keyboard. Press **Enter** to join on keyboard and **Tab** to add another keyboard player. Use **Local controls** to assign devices and save independent bindings. Default driving layouts use the arrow keys, **WASD**, **IJKL**, and numpad **8/5/4/6**. Each pane has its own camera, position table, minimap and tachometer. The tachometer needle measures engine RPM. The numeric value displays vehicle speed.

With three players, two views appear on top and one below, with one AI opponent. Four players use four quadrants. Tollbooth events support one player. Split-screen Quick Race and Custom Race disable police and Speedbreaker.

**If steering feels heavy**, try the same car, track and frame limit in solo and split screen. Version 1.1.1 removes the extra delay that gradually applied keyboard steering in split screen. The game's own handling still affects how quickly a car turns. If a key stops registering only while several players hold other keys, try different combinations in **Local controls**. Some keyboards cannot register every combination.

If frame times rise with more players, lower **Video → Advanced → Advanced effects → Resolution scale** one step and repeat the race. The scale affects each pane's scene while the HUD stays at display resolution. Both editions include the Xbox 360 world renderer and its DirectX 9 shader profiles. [Xbox 360 settings](../xbox-360-integration.md)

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
- **Video → Advanced → Advanced effects → Scenic blur** softens the far scenery using camera depth in DirectX 9. Choose **Soft** for a gentler background, **Adaptive** for a profile that changes with distance, or **Cinematic** for stronger aperture blur. The player car, nearby road and HUD keep their detail. [Research and implementation](../renderer-lab/scenic-blur.md)
- **Video → Advanced → Advanced effects** includes separate **Bloom** and **Lens Flare** switches when the camera effects are available. Changes take effect during play. Bloom preserves bright halos around lamps and headlights while limiting spread across broad highlights. Lens Flare uses visible light sources and fades as local emitters move away or become obscured.
- Medium, High, Very High, and Ultra shadow quality request 1024, 2048, 3072, and 4096 px, respectively. The renderer can use a smaller supported size when allocation fails.
- **Video → Display mode** offers **Fullscreen**, **Windowed**, and **Borderless**. Changes to **Presentation API** take effect after restarting. DirectX 9 supports the Xbox 360 world shaders, and the DirectX 11, DirectX 12 and Vulkan presentation modes are experimental. [Technical details](../renderer-lab/presentation.md)
- Optional timing logs are written to `%TEMP%\NFSMW-graphics.log` after enabling `FrameStatistics=1` under `[Diagnostics]` in `NFSMW-Unlimited.ini`. Disable the option after collecting a trace.
- During a single-player race, cubemap updates are spread across frames. Low and medium update two and three faces per frame, respectively. High uses three faces at fast presentation rates and all six at lower rates. Camera cuts and display resets refresh the full cubemap.

## Textures, language and cutscenes

- In **Video → Advanced → Advanced effects → Textures**, choose **Very Low** (256 px), **Low** (512 px), **Medium** (1024 px), **High** (2048 px), **Very High** (4096 px), **Ultra** (8192 px), or **Original** (default), then restart. These values are upper limits. Standard offers the same settings as Full but can only use the installed assets. The 8K texture bank comes with Full. Unlimited chooses smaller mip levels or uses the original resource when memory runs low. [Asset details](../xbox-360-integration.md)
- Open **Options → Languages** to select an installed language and toggle subtitles. Confirm to reload the interface language in the current session. The patch saves subtitle preferences per language. Spoken cutscene audio comes from the installed movies.
- Standard can import compatible 576p, 720p or 1080p VP6 movies. Select their folder in Setup or pass `/HDMOVIES="C:\Games\HD Movies"`. Each replacement needs a matching original filename in `MOVIES`. Setup checks the filename, frame rate and packet structure before copying to `MOVIES_HD`. Full already includes localized NTSC VP6 files.
- Standard includes a 720p VP6 and a 4K HEVC version of the EA opening for installations with `MOVIES\ealogo_spanish_pal.vp6`. Setup can skip the 4K companion if the existing VP6 has different timing. Playback uses the localized VP6 for audio and falls back to VP6 video when HEVC is unavailable. The remastered cinematics display as flat 2D images. [Cutscene requirements](../xbox-360-integration.md#full-hd-cutscenes) · [HEVC playback](build.md#hevc-cinematics)
- Controller vibration defaults to on when the driver exposes compatible motors. Set `Vibration=0` under `[Controller]` in `NFSMW-Unlimited.ini` to disable it. [Controller support](../third-party/controllers/README.md)

## Save recovery and problem reports

If a profile is rejected, use the recovery steps before restoring or replacing files manually. [Save recovery guide](save-recovery.md)

When reporting a problem, include the release tag, Windows version, resolution, presentation API, graphics options, reproduction steps, and a description of any optional asset packs. For races, include the track, mode and player count. Share only relevant log lines and remove personal paths and profile information. [Report an issue](https://github.com/XssentialPilar/Need-For-Speed-Most-Wanted-2005-Unlimited/issues/new)
