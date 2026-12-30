# Runtime source

From the repository root, run `./src/build.ps1` to compile the x86 `d3d9.dll`. By default the DLL goes in the repository root. Pass `-OutputFile` to write to a different location. See the [build guide](../docs/build.md) for prerequisites and the [installer](../installer/README.md) for packaging.

[build.ps1](build.ps1) compiles the [runtime entry point](runtime/vram_probe.cpp), [DISCX](media/nfs_discx.cpp), [split-screen integration](../third-party/split-screen/main.cpp) and [CACAO](../third-party/ambient-occlusion/cacao/ffx_cacao.cpp). Many headers contain implementations that share state in the runtime translation unit. Follow the include order in `vram_probe.cpp` when tracing initialization.

## Where to make a change

| Area | Start here | Related checks |
| --- | --- | --- |
| [Runtime](runtime/) | [PC layout](runtime/nfs_game_layout.h), [settings](runtime/nfs_settings.hpp), [exports](runtime/d3d9.def) and [build identifier](runtime/Unlimited.rc) | [Executable layouts](../tests/verify_game_layout.py) |
| [Display](display/) | [Window mode](display/nfs_window_mode.hpp), [render targets](display/nfs_display_targets.hpp) and [frame pacing](display/nfs_frame_pacing.hpp) | [Display and adapter tests](../docs/compatibility-tests.md#display-targets-and-adapter-modes) |
| [Input](input/) | [Controller routing](input/nfs_controller.hpp), [stick precision](input/nfs_pad_precision.hpp) and [rumble](input/nfs_rumble.hpp) | [Controllers and shared keyboard](../tests/controllers/) |
| [Interface](ui/) | [Menus](ui/nfs_frontend_layout.hpp), [race HUD](ui/nfs_race_hud_layout.hpp), [tachometer](ui/nfs_tachometer.hpp) and [icon sources](../artwork/) | [Menu layout](../tests/ui/) and [instruments](../tests/test_tachometer.ps1) |
| [Saves](saves/) | [Profile storage](saves/nfs_save_store.hpp) and [game integration](saves/nfs_save_hooks.hpp) | [Profile recovery](../tests/runtime/profile_store.cpp) |
| [Media](media/) | [Audio](media/nfs_audio.hpp), [movie playback](media/nfs_movies.hpp) and [decoder](../third-party/discx-codec/README.md) | [Video presentation](../tests/renderer/presentation/) |
| [Assets](assets/) | [Console data](assets/nfs_console_assets.hpp) and [texture loading](assets/nfs_textures.hpp) | [Xbox 360 integration](../docs/xbox-360-integration.md) |
| [Renderer](renderer/) | [Game integration](renderer/integration/) and [frame presentation](renderer/presentation/) | [Renderer tests and results](../docs/renderer/README.md) |

## Renderer

- [Native startup](renderer/native/), [legacy shader translation](renderer/legacy/) and [scene passes](renderer/scene/) cover device initialization, the original effects, HUD composition and shadows.
- [Lighting](renderer/lighting/), [ambient occlusion](renderer/ambient/), [materials](renderer/materials/) and [optics](renderer/optics/) group the runtime code with its shader sources and generators.
- [Movie rendering](renderer/movies/) handles reconstruction and playback surfaces. [Scene passes](renderer/scene/) composite them with the HUD.

The build uses checked-in shader bytecode. When changing a shader, run its adjacent generator and review the corresponding `.inc` with the source. For example, the movie pass uses [scene_build_hud_shaders.ps1](renderer/scene/scene_build_hud_shaders.ps1) with `-Pass Movie` and includes the [shared reconstruction filter](renderer/movies/movie_reconstruction.hlsli).

Run the [source layout check](../tests/README.md) after moving files.
