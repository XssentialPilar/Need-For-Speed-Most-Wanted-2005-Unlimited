# Unlimited Standard Edition 1.1.1 verification

Standard Edition targets Need for Speed Most Wanted (2005) PC 1.3 on Windows. It replaces Compact. The [1.1.1 manifest](checksums/v1.1.1.txt) lists the SHA-256 values for `NFSMW-Unlimited-Standard-Setup.exe` and the optional `NFSMW-Unlimited-Download-Guide.zip`. Only the EXE is required for installation. [Full Edition 1.1.0](checksums/v1.1.0-full.txt) has its own manifest.

This report collects checks run during 1.1.1 development. The installer previews, native code tests and graphics measurements use separate test programs. See [remaining checks](#remaining-checks) for the limits of that coverage.

## Contents

Setup includes the 1.1.1 runtime, split screen, controller libraries and prompts, 295 HD interface files, 87 engine sound replacements, the console texture bank, 72 compiled shaders, five platform archives, the alternate track delta, lighting and road data, the Spanish opening, DISCX and bundled notices. The original PC game is required. The 8K bank, complete vehicle remaster, soundtrack and complete cinematic collection remain separate Full Edition content.

The SHA-256 of the packaged `d3d9.dll` is `f6358fad636c43c45a8351918415e3b63460090f8db95a3638ab8c1b3caee2b9`. The package test checks the 1.1.1 version in Setup and the DLL and compares the three embedded console resources with the verified 1.1.0 reference.

## Installer interface

The Standard wizard combines interface and movie options on one page. It checks the selected directory, displays a summary and reports retained files. The progress bar animates toward the reported transfer progress with a neon glow. The percentage stays below 100% until the post-install steps finish successfully. HUD checks, file staging and alternate track generation report their own progress. The final folder button is available only after a successful installation. High contrast and the system style use a text heading and the standard progress control.

The three [installer backgrounds](../installer/artwork/README.md) use two original garage screenshots and the project's race capture. Compositions 18–20 in the local Photoshop master retain 76 layers, nine masks and three Camera Raw smart filters in embedded objects. Only the exported PNGs go into Setup.

| Check | Coverage |
| --- | --- |
| Languages | English, Spanish, French, German, Italian, Dutch, Portuguese, Polish, Russian, Japanese, Swedish and Danish. Checked 444 custom entries and 3,514 entries from Inno Setup 6.7.3. |
| Layout | 324 offscreen renders. Each language covered six pages and three extra states under normal styling, 12-point dialog text and `/NOSTYLE`. The 936 button measurements left at least 30 px of spare width and 13 px of spare height in total on this PC. No clipping or overlap warnings. |
| [Progress bar](../tests/installer/studio_meter.c) | Each run checked 4,975 bitmaps, including 1,001 progress values at each of two sizes. The checks cover transparent margins, antialiased edges, premultiplied alpha, 50 segments, a fixed fill boundary during the highlight and GDI object release. |
| Actions | 36 hidden wizard runs exercised folder validation, release notes, video selection and cancellation, progress and the final folder action. The test substitutes the external dialogs and Explorer. It checks missing game data, a preserved HUD and a failed install separately. |
| Backend | Nine isolated asset transactions and eight publication cases exercised low space, file changes during installation, recovery and rollback. The publication tests passed under Windows PowerShell 5.1 and PowerShell 7. |

The tests paint the wizard's client area and measure its controls. They do not exercise physical mouse or keyboard navigation, the Windows language picker, a live Explorer window, or different display DPI values. The [preview instructions](compatibility-tests.md#installer-interface-checks) explain how to repeat them.

## Installation checks

The [package checks](compatibility-tests.md#standard-edition-111) use temporary game directories and an isolated installation of [Compact 1.1.0](checksums/v1.1.0.txt) as a reference. The first three cases compare every installed path, including original files and backups. The comparison normalizes Windows and Unix line endings in a short list of repository text files. Binary files, local edits and backups must match byte for byte. The last two cases check selected files and log entries.

| Starting condition | What the test checks |
| --- | --- |
| Clean PC 1.3 fixture | Setup installs the runtime, controller files, HD HUD, engine sounds, shaders, alternate track and paired Spanish VP6 and 4K opening. |
| Previous runtime with local settings and modifications | Setup backs up the old runtime, avoids redundant backups of matching controller DLLs and repairs missing button prompts and a reverted engine file. It retains the modified HUD, local engine sound, settings, alternate track, movies and original backups. |
| First install with a modified HUD, a custom 4K opening and a read-only original track | Setup keeps the complete local HUD, custom movie and read-only attribute. It generates the alternate track. |
| Modified executable timestamp, alternate global filename, HD HUD disabled and missing optional inputs | Setup preserves the executable bytes, installs the runtime and controller files and skips unavailable assets. |
| Manual VP6 import and a modified executable backup | Setup installs the matching VP6 and 4K companion, retains the original movie and preserves four optional files. It leaves both the executable and the altered backup unchanged. |

The native setup tests covered **30 cases** with the track inputs provided. They exercised the original and Large Address Aware (LAA) executables, alternative global names, realigned file sections, truncated sections, overlaps, changed code and invalid instrument tables. The track tests covered an existing output, read-only input, invalid source data and progress during writing and verification. Automatic LAA conversion on 64-bit Windows requires the recognized original executable and a verified backup.

## Driving and instruments

- Simulated shared keyboard inputs for two, three and four players covered taps as short as one poll, sustained turns, reversal, simultaneous opposite keys, braking, rebinding, loss of focus and menu transitions. The extra steering ramp was removed. The game still processes each sample through its own driving model.
- Four simulated controllers matched the solo stick and trigger filters. Tests included disconnection, trigger release, radial dead zones, mapped buttons and vibration timing at 30, 60, 120 and 240 Hz.
- For **each** of the original and LAA executables, the instrument test verified 634,360 native needle angles and 4,032 dial updates. It exercised race and Drag calculations, 12 limits, four interleaved streams, acceleration, downshifts, deceleration, idle and shutdown. The displayed RPM follows the engine, so a stationary car at idle can show a positive reading.
- Profile storage tests used disposable copies and exercised interrupted writes, lock conflicts, conflicting edits, damaged backups, deletion, recovery and history rotation.

## Rendering and performance

### Display size at startup and after a reset

A startup quality preset could select 800 × 600 after Direct3D 9 had created a 1920 × 1200 backbuffer. The Xbox 360 renderer could then draw the garage and menus in the upper-left corner. The fix keeps the active resolution when applying the startup preset and uses the confirmed backbuffer dimensions for the renderer's targets after device creation or reset.

The [isolated display test](compatibility-tests.md#display-targets-and-adapter-modes) mapped the original PC 1.3 and LAA executables separately with `World360.dll` on an NVIDIA GeForce RTX 5050 Laptop GPU. **Each executable** completed 347 native size calculations and 56 Direct3D 9 resets across ten resolutions from 640 × 480 to 3840 × 2160. Pixel readback in the 1920 × 1200 test showed 1,824,000 pixels outside the 800 × 600 viewport before the fix and zero uncovered pixels afterward.

This test uses solid colors and a hidden Direct3D device. It does not launch the game or render the garage. The reported AMD Radeon 760M configuration still needs an in-game check.

### Other graphics and performance checks

The graphics checks ran on an NVIDIA GeForce RTX 5050 Laptop GPU. The local DLL supported eight cycles of Direct3D 9 and 9Ex factory creation, the original ordinal and seven profiling imports. Tests exercised scenery blur, depth at ceilings, solar occlusion, bloom, lens reflections, tunnel lights and beacons. The optics test uses the current solar elevation and light shape inputs and ran with MSAA off and at 4×.

| Check | Result |
| --- | --- |
| Split-screen HUD and captures | 349,272 vertex comparisons, 10,000 minimap scenarios and 1,000 simulated captures. Reusing the capture surface required one surface query in the steady-state test. |
| Minimap cache | Median of nine runs for 100,000 searches with 16 resident tiles fell from 30.97 ms to 9.30 ms. This measures the lookup alone. |
| Material masks | 462 masks loaded in each of two profiles, 924 loads in total. Streaming checks included 402 byte comparisons, stale requests, queue limits, cancellation and reset. Large reads use up to 6 MiB of additional staging memory. |
| Alternate track | A 1 MiB work buffer replaces the previous mapping of the roughly 508 MiB track. The generated file matched the reference, including with a read-only source. |
| Spanish opening | The localized 1280 × 720 VP6 and the 3840 × 2160 HEVC file share 119 frames at 30 FPS. The game file lookup selected the paired clock and the GPU test decoded and converted all 119 frames. |

## Remaining checks

These results cover the tested PC 1.3 layouts and this GPU. Other executable layouts, third-party mods, unusual keyboard combinations and different drivers can change the result. An incompatible optional asset is preserved where possible. The installer rejects incompatible executable code and unsafe layout changes.

Live solo and split-screen races, physical keyboard rollover, physical controllers, end-to-end latency and sustained frame times remain unmeasured. Follow the [in-game checklist](compatibility-tests.md#in-game-checks-before-release) before labeling the build stable.
