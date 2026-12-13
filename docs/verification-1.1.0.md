# Unlimited 1.1.0 verification

[Full Edition on Drive](https://drive.google.com/drive/folders/1DQrzy52llUevAgsKr4RMWC3SNps6bStw?usp=drive_link) · [SHA-256 for Full](checksums/v1.1.0-full.txt) · [SHA-256 manifest for GitHub installers](checksums/v1.1.0.txt)

| Package | Bytes | Isolated installation checks |
| --- | ---: | --- |
| Full EXE | 2251689 | Setup completed in an isolated PC 1.3 installation. Reinstallation preserved the entire vehicle set when a single archive was modified. |
| Full BIN | 14214792613 | Payload checks covered 209 vehicle files and stock backups, 8K bank, soundtrack, 69 localized VP6 entries and 32 distinct HEVC videos. |
| Compact | 776657283 | PC 1.3 executable, D3D9 runtime, controller assets, HD interface, road, solar and material occlusion data, localized HEVC opening |
| Console Update | 591129073 | Updated runtime and controller assets, preserved settings and VP6 content on an existing Xbox 360 setup |

The two SHA-256 values reported by Drive matched the local Full build. All three installers report product version 1.1.0. The runtime code section matched the tested controller build after the private build label was updated. The experimental native executable is excluded from the downloads.

## Scope

These checks cover installer output. Physical controller coverage, graphics quality during races and frame rates on other machines require separate testing. See the [controller lab](../controller-lab/README.md) for device checks and the [renderer lab](../renderer-lab/README.md) for graphics tests.

## Repeating the Compact and Console Update checks

Run python tests/verify_release_110.py --help with Python 3.11 or later on Windows. Supply the release folder, original HUD root, PC 1.3 input with Spanish VP6 files and a previous runtime, a reference installation of the published build with the optional HD movie sample, and the engine input directory containing GIN files. The script checks the published installer hashes before executing Setup and creates a disposable game directory under the release folder. Use an isolated test environment for installer runs.
