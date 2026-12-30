# Installer source

For the modular **Unlimited Manager 1.1.2** build, see the [package inventory, upgrade paths and build instructions](manager/README.md). The older Standard and Full build recipes remain available below.

Run the commands in the [build guide](../docs/build.md) from the repository root. [build.ps1](build.ps1) prepares the selected assets, builds the native helper and invokes Inno Setup with [Unlimited.iss](Unlimited.iss). The script supplies generated file lists and the temporary payload path. Building the ISS file alone skips that preparation.

## Setup components

| Area | Source |
| --- | --- |
| Wizard and translations | [StudioWizard.iss](include/StudioWizard.iss), [Messages.iss](include/Messages.iss), [StudioMessages.iss](include/StudioMessages.iss) and [exported artwork](artwork/README.md) |
| Optional files and backups | [AssetImport.iss](include/AssetImport.iss) includes [ConsoleTrackImport.iss](include/ConsoleTrackImport.iss) for Standard. [VehicleImport.iss](include/VehicleImport.iss) handles vehicle archives. |
| Native helper | [setup_private.c](native/setup_private.c) shares the [PC executable layout](../src/runtime/nfs_game_layout.h) with the runtime. [setup_private.def](native/setup_private.def) lists DLL exports and [studio_meter.h](native/studio_meter.h) draws the progress bar. |
| Packaged defaults | [Game settings](NFSMW-Unlimited.ini), [release notice](ReleaseNotice.txt) and [original and HD interface checksums](upscaled-hud-checksums.tsv) |

## Asset tools

The Python files in this directory serve as both command-line tools and importable modules. Keep them together when running individual steps. For example, [stage_standard.py](stage_standard.py) imports the engine sound validator from [stage_console_audio.py](stage_console_audio.py), and [stage_ntsc_movies.py](stage_ntsc_movies.py) uses the packet definitions in [stage_console_movies.py](stage_console_movies.py). Several scripts also locate the project root from their own paths.

- **Standard Edition** uses [stage_standard.py](stage_standard.py) to check a clean reference installation, the track delta and staged assets.
- **Console assets** use the `stage_console_*.py` scripts for audio, movies, platforms, reflections, renderer files, shader textures, tracks and vault data.
- **Textures and lighting** share [compile_textures.py](compile_textures.py), [compile_console_materials.py](compile_console_materials.py) and [remaster_texture_bank.py](remaster_texture_bank.py). The `stage_material_*.py` scripts prepare occlusion inputs alongside [road surfaces](stage_road_variation.py) and [solar occluders](stage_solar_occluders.py).
- **Additional content** has separate tools for [4K cinematics](stage_4k_cinematics.py) and [vehicle archives](stage_vehicle_remaster.py).

## Verification

Start with the [compatibility tests](../docs/compatibility-tests.md). The [locale check](../tests/verify_installer_locales.py) reads the message tables without running Setup. The [wizard preview](../tests/preview_installer.ps1) renders pages in a temporary directory using [isolated fixtures](../tests/installer/). The [Standard package test](../tests/verify_standard_111.py) installs a candidate into disposable folders and compares file hashes.
