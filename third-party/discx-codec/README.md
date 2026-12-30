# DISCX audio decoder

DISCX plays local files through the game's music mixer and displays track metadata and available front-cover art. Put music in `UnlimitedMusic`, then open **Options → DISCX** and refresh the library. [Supported formats and playback controls](../../docs/player-guide.md#discx-and-sound)

## Installed files and source

Setup installs the replaceable x86 decoder `UnlimitedDiscx.dll` under `UnlimitedCommunity/Discx`. The adapter links four FFmpeg 6.1.6 libraries and loads when the player opens the music library. Setup includes the corresponding source archive, adapter, build scripts, and LGPL 2.1 notices. [FFmpeg 6.1.6 source](https://ffmpeg.org/releases/ffmpeg-6.1.6.tar.xz)

The separate FFmpeg 8.1.4 libraries under `MOVIES_HEVC/codec` serve the HEVC cinematic player. [HEVC build and playback details](../../docs/build.md#hevc-cinematics)

Compact, Full and Console Update reuse the same verified decoder and source directory. To inspect the exact installed build, open the FFmpeg notice and the source archive under `UnlimitedCommunity/Discx`. [Installer verification](../../docs/verification-1.1.0-beta.4.md)

## Build

Run from this directory with PowerShell, Git for Windows, and LLVM-MinGW:

```powershell
./build.ps1 -Destination ../../dist/discx-codec
```

The recipe enables local audio formats and disables networking, GPL components, and nonfree components. The build verifies the FFmpeg source archive before compiling and creates the decoder and source bundle in a `Discx` subdirectory of the destination.
