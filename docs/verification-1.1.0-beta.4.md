# v1.1.0-beta.4 verification

The Compact, Full and Console Update installers report file version 1.1.0.4. Each installed the same x86 runtime in a separate supported PC 1.3 fixture. The installed game also reached the title screen at 1920 × 1200 using Direct3D 9 with both optical effects enabled.

## Camera effects

The hardware test measured a local red-channel halo gain of 88 out of 255 against a dark background. The equivalent previous calibration measured 82. The selected probes in a broad uniform highlight and an unlit region gained zero. The results were the same with MSAA disabled and with 4× MSAA.

The solar test exercised rays and aperture reflections. The vehicle light test checked a directional streak and distinguished a beacon from a compact signal. The fluorescent test checked horizontal and diagonal tubes and confirmed that covered and inactive emitters produced no flare. A prior in-game drive through Camden Tunnel exercised fixture positioning and the transition toward daylight. These checks cover a limited set of cameras, scenes, hardware and presentation modes.

## Installer contents

| Package | Checks |
| --- | --- |
| Compact | Verified HD interface files, shared runtime, controller glyphs and bridge, HEVC decoder and Spanish 4K EA opening. |
| Console Update | Verified shared runtime and controller assets. Preserved the existing configuration, console texture bank and installed VP6 replacement. |
| Full | Verified the 8K texture bank, Xbox 360 soundtrack, all 69 localized VP6 replacements and 209 native vehicle archives against their input hashes. Original vehicle backups matched the stock hashes. Reinstalling over a modified vehicle archive preserved the entire installed vehicle set. |

The SHA-256 values and file sizes reported by Google Drive for the Full setup EXE and BIN match the tested package. [Full Edition download](https://drive.google.com/drive/folders/1d2cEO2FweejIYquQroxGBVEHKVRUqqnp) · [Full Edition SHA-256](checksums/v1.1.0-beta.4-full.txt)

Every installer displays the experimental notice for Very Hard in Quick Race. Physical controller coverage from earlier builds is documented separately. [Controller verification](../third-party/controllers/README.md) · [Installer inputs](build.md)
