# Player guide

Unlimited is a community patch for the original Windows PC 1.3 release of Need for Speed Most Wanted (2005). Its graphics enhancements build on the Xbox 360 edition and preserve the visual style of the original game.

Setup validates the executable and looks for the game's track and global resource directories. Launch the game through your usual shortcut or `speed.exe`.

## Choose a download

| Download | When to use it |
| --- | --- |
| [Compact Edition v1.1.0-beta.4](https://github.com/XssentialPilar/Need-For-Speed-Most-Wanted-2005-Unlimited/releases/download/v1.1.0-beta.4/NFSMW-Unlimited-Compact-Setup.exe) | Current GitHub installer for PC 1.3. Includes the beta.4 runtime, HD interface, Xbox 360 graphics and engine sounds, DISCX, local split screen, and the 4K HEVC EA opening for compatible Spanish installations. |
| [Full Edition v1.1.0-beta.4 on Google Drive](https://drive.google.com/drive/folders/1d2cEO2FweejIYquQroxGBVEHKVRUqqnp) | Install all Compact features plus the 8K texture pack, Xbox 360 soundtrack, 69 localized NTSC VP6 cinematics, and the 209-file native vehicle remaster. The setup EXE and matching BIN total 9.6 GB. |
| [Console Update v1.1.0-beta.4](https://github.com/XssentialPilar/Need-For-Speed-Most-Wanted-2005-Unlimited/releases/download/v1.1.0-beta.4/NFSMW-Unlimited-Console-Update.exe) | Updates an existing Unlimited installation with the Xbox 360 texture bank. It keeps installed optional assets and settings. |
| [Beta.4 installation guide ZIP, 12 languages](https://github.com/XssentialPilar/Need-For-Speed-Most-Wanted-2005-Unlimited/releases/download/v1.1.0-beta.4/NFSMW-Unlimited-Download-Guide.zip) | Download links, SHA-256 checks, and installation steps for each package. [Choose a language](installation/README.md) |

All three packages share the beta.4 runtime. Full Edition Setup backs up supported vehicle archives and preserves the existing vehicle set when it finds a missing or locally modified archive.

The Compact installer can update a compatible Full installation to the current Compact runtime while preserving the existing optional texture bank, soundtrack, and VP6 files. It keeps all seven texture quality choices and uses the assets available in the installation.

## Install or update

1. Close Most Wanted. Copy `Documents\NFS Most Wanted` and, if present, `Documents\Unlimited Save Recovery` somewhere safe.
2. Download the files for your edition. For the Full Edition, keep `NFSMW-Unlimited-Setup.exe` and `NFSMW-Unlimited-Setup-1.bin` together in one folder. Compare the SHA-256 value of each downloaded installer file with its matching manifest. [Compact and Console Update SHA-256](https://github.com/XssentialPilar/Need-For-Speed-Most-Wanted-2005-Unlimited/releases/download/v1.1.0-beta.4/SHA256SUMS.txt) · [Full Edition SHA-256](checksums/v1.1.0-beta.4-full.txt)
3. Run the installer EXE and select the folder containing the supported PC 1.3 `speed.exe`.
4. Launch the game. Select DirectX 9 and enable **Xbox 360 effects** in Video to use the console renderer. Restart after changing the render API, console effects, texture quality or audio output.

Setup retains an existing `NFSMW-Unlimited.ini` and user music. It keeps original copies of replaced files in `UnlimitedCommunity\BeforeUnlimited`. On supported 64-bit Windows, Setup enables Large Address Aware on the verified x86 executable and backs up the original. This allows the 32-bit process up to 4 GB of virtual address space.

### Verify the files in PowerShell

Open PowerShell in the download folder and run the command for the package you selected.

```powershell
# Compact Edition
Get-FileHash -LiteralPath '.\NFSMW-Unlimited-Compact-Setup.exe' -Algorithm SHA256

# Full Edition
Get-FileHash -LiteralPath '.\NFSMW-Unlimited-Setup.exe', '.\NFSMW-Unlimited-Setup-1.bin' -Algorithm SHA256

# Console Update
Get-FileHash -LiteralPath '.\NFSMW-Unlimited-Console-Update.exe' -Algorithm SHA256
```

If Full Setup asks for a disk or cannot find its data file, check that the BIN has finished downloading, retains its exact filename, and sits next to the matching beta.4 EXE. If a SHA-256 value differs from the manifest, download that file again from the edition's official link. If Setup rejects the game folder, select the installed PC 1.3 directory containing the original game executable and data.

## Quick Race difficulty

**Very Hard is experimental.** In supported solo Quick Race events, it selects AI rivals and applies compatible performance upgrades based on the player's car and the event. The AI behavior and balance are still being tuned.

## Title screen and controller prompts

Press **Enter**, **A** on Xbox, or **Cross** on PlayStation to continue from the title screen. The on-screen hint switches between PC and controller when you use the corresponding input. In **Options → Controls**, the active controller name and the primary and secondary binding names follow recognized hardware and actual assignments. [Controller support and verification](../third-party/controllers/README.md)

## Local split screen

Open **Quick Race → Split Screen** and choose two, three or four players. In supported Custom Race events, the player count is available during race setup. Connect controllers before joining or share a keyboard. Press **Enter** to join on keyboard and **Tab** to add another keyboard player. Use **Local controls** to assign devices and save independent bindings. Default driving layouts use the arrow keys, **WASD**, **IJKL**, and numpad **8/5/4/6**. Each pane has its own camera, position table, minimap and tachometer. The tachometer needle measures engine RPM. The numeric value displays vehicle speed.

With three players, two views appear on top and one below, with one AI opponent. Four players use four quadrants. Tollbooth events support one player. Split-screen Quick Race and Custom Race disable police and Speedbreaker.

The resolution scale in Advanced Effects applies to each pane's scene. The HUD uses the display resolution. Both installers include the Xbox 360 world renderer and its DirectX 9 shader profiles. [Xbox 360 settings](../xbox-360-integration.md)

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

- **Video → Frame limit** offers **30**, **40**, **60**, **70**, **90**, **144**, **Unlimited**, and **Automatic** for menus and races. Vertical sync and driver limits still apply. On systems with up to two logical processors available to the game, **Automatic** uses a 60 FPS cap. Those systems also use the original 60 Hz simulation step and cubemap refresh pattern and default to a scene scale of 0.8. Manual FPS and scene scale settings still apply.
- Use **Video → Advanced → Advanced effects** to adjust motion blur, game filters, mirror effects and **Resolution scale**. Scene scale ranges from **0.4** to **2.0**, with **1.0** as standard. Lowering it reduces rendering work while keeping the HUD at output resolution. Split screen applies the chosen scale to each view's adaptive scene resolution.
- **Video → Advanced → Advanced effects** includes separate **Bloom** and **Lens Flare** switches when the camera effects are available. Changes take effect during play. Bloom preserves bright halos around lamps and headlights while limiting spread across broad highlights. Lens Flare uses visible light sources and fades as local emitters move away or become obscured.
- Medium, High, Very High, and Ultra shadow quality request 1024, 2048, 3072, and 4096 px, respectively. The renderer can use a smaller supported size when allocation fails.
- **Video → Display mode** offers **Fullscreen**, **Windowed**, and **Borderless**. Changes to **Presentation API** take effect after restarting. DirectX 9 supports the Xbox 360 world shaders, and the DirectX 11, DirectX 12 and Vulkan presentation modes are experimental. [Technical details](../renderer-lab/presentation.md)
- Optional timing logs are written to `%TEMP%\NFSMW-graphics.log` after enabling `FrameStatistics=1` under `[Diagnostics]` in `NFSMW-Unlimited.ini`. Disable the option after collecting a trace.

## Textures, language and cutscenes

- In **Video → Advanced → Advanced effects → Textures**, choose **Very Low** (256 px), **Low** (512 px), **Medium** (1024 px), **High** (2048 px), **Very High** (4096 px), **Ultra** (8192 px), or **Original** (default), then restart. The pixel limits apply to the remaster in the full edition. The compact edition applies the same menu selections to the assets it has installed. Unlimited chooses smaller mip levels or uses the original resource when memory runs low. [Asset details](../xbox-360-integration.md)
- Open **Options → Languages** to select an installed language and toggle subtitles. Confirm to reload the interface language in the current session. The patch saves subtitle preferences per language. Spoken cutscene audio comes from the installed movies.
- The Compact installer can import a prepared folder of compatible 576p, 720p, or 1080p VP6 movies. Select the folder in Setup or pass `/HDMOVIES="C:\Games\HD Movies"`. Setup checks the filenames, frame rates, and packet structure before copying to `MOVIES_HD`. The Full Edition linked above already has the localized NTSC VP6 files.
- The beta.4 installers include a 4K HEVC EA opening when the matching Spanish VP6 exists in the game. The remastered cinematics draw as flat 2D images. Playback uses the localized VP6 for audio and falls back to VP6 video when HEVC is unavailable. [Cutscene requirements](../xbox-360-integration.md#full-hd-cutscenes) · [HEVC playback](build.md#hevc-cinematics)
- Controller vibration defaults to on when the driver exposes compatible motors. Set `Vibration=0` under `[Controller]` in `NFSMW-Unlimited.ini` to disable it. [Controller support](../third-party/controllers/README.md)

## Save recovery and problem reports

If a profile is rejected, use the recovery steps before restoring or replacing files manually. [Save recovery guide](save-recovery.md)

When reporting a problem, include the release tag, Windows version, resolution, presentation API, graphics options, reproduction steps, and a description of any optional asset packs. For races, include the track, mode and player count. Share only relevant log lines and remove personal paths and profile information. [Report an issue](https://github.com/XssentialPilar/Need-For-Speed-Most-Wanted-2005-Unlimited/issues/new)
