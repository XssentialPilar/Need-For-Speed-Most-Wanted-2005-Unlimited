# Verification

Run from the repository root unless a test specifies another working directory. The [build guide](../docs/build.md) lists the Windows toolchain and the [compatibility guide](../docs/compatibility-tests.md) describes the fixtures and manual checks.

## Source checkout

```powershell
python -B tests/verify_source_layout.py
python -B tests/verify_installer_locales.py
```

The first command checks case-sensitive paths in source includes, build scripts and local Markdown links. The second checks the wizard message tables and language files. Neither requires a game installation.

## By subsystem

| Area | Files and commands |
| --- | --- |
| [Runtime](runtime/) | [Display targets](test_display_targets.ps1), [adapter modes](runtime/test_adapter_modes.cpp), [graphics exports](runtime/graphics_exports.cpp), [split-screen performance](runtime/split_performance.cpp), [profiles](runtime/profile_store.cpp) and [dial calibration](test_tachometer.ps1) |
| [Controllers](controllers/) | [Simulated keyboard and gamepads](../docs/compatibility-tests.md#input-and-instruments) and [physical device diagnostics](controllers/README.md) |
| [User interface](ui/) | [Artwork](ui/test_frontend_artwork.cpp), [menu layout](ui/test_frontend_layout.cpp) and [language selection](ui/test_language_chevrons.cpp) |
| [Renderer](renderer/) | [Presentation](renderer/presentation/), [native startup](renderer/native/), [legacy effects](renderer/legacy/), [materials](renderer/materials/), [lighting](renderer/lighting/), [optics](renderer/optics/) and [scene composition](renderer/scene/). Follow the [renderer guide](../docs/renderer/README.md) for working directories and GPU requirements. |
| [Installer fixtures](installer/) | [Wizard previews](preview_installer.ps1), [progress meter](test_studio_meter.ps1), [asset import](verify_asset_import.py), [game detection](verify_game_layout.py) and [publication rollback](test_installer_publication.ps1) |
| Packages | [Manager and Core Update 1.1.2](verify_manager.py), [Standard 1.1.1](verify_standard_111.py), [1.1.0](verify_release_110.py) and [compatibility](verify_compatibility.py) |

Use a disposable game copy for installation and gameplay checks. The [pre-release checklist](../docs/compatibility-tests.md#in-game-checks-before-release) covers the measurements that need a running game.
