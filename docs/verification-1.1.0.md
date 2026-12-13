# Unlimited 1.1.0 verification

[SHA-256 manifest for GitHub installers](checksums/v1.1.0.txt)

| Package | Bytes | Isolated installation checks |
| --- | ---: | --- |
| Compact | 776657283 | PC 1.3 executable, D3D9 runtime, controller assets, HD interface, road, solar and material occlusion data, localized HEVC opening |
| Console Update | 591129073 | Updated runtime and controller assets, preserved settings and VP6 content on an existing Xbox 360 setup |

Both installers report product version 1.1.0. The runtime code section matched the tested controller build after the private build label was updated. The experimental native executable is excluded from the downloads.

## Scope

These checks cover installer output. Physical controller coverage, graphics quality during races and frame rates on other machines require separate testing. See the [controller lab](../controller-lab/README.md) for device checks and the [renderer lab](../renderer-lab/README.md) for graphics tests.

## Repeating the installer checks

Run python tests/verify_release_110.py --help with Python 3.11 or later on Windows. Supply the release folder, original HUD root, PC 1.3 input with Spanish VP6 files and a previous runtime, a reference installation of the published build with the optional HD movie sample, and the engine input directory containing GIN files. The script checks the published installer hashes before executing Setup and creates a disposable game directory under the release folder. Use an isolated test environment for installer runs.
