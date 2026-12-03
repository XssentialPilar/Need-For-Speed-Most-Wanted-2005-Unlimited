# v1.1.0-beta.2 verification

## Shadows and display

Tests used Direct3D 9 at 1920 × 1200 on a 180 Hz display. The PC renderer allocated a 2048 × 2048 surface at High. The Xbox 360 renderer allocated 4096 × 2048, 6144 × 3072 and 8192 × 4096 at High, Very High and Ultra respectively. These are the dimensions of its two-column atlas.

A separate menu run checked the Spanish shadow labels, changed the draft setting from High to Ultra, applied it, and then disabled shadows. The log confirmed a 4096-pixel allocation at Ultra and zero active shadow-map size after disabling shadows. The validation measured allocated dimensions. Scene-wide shadow coverage and split-screen combinations need additional testing.

## Movies

The reference NTSC set contains 32 scenes at 30 FPS. Across the installed PC edition's languages, the preparation tool produced 69 files. All 69 passed the Setup verifier and complete audio and video decoding. Packet digests matched the source NTSC video and the corresponding source PC audio. Game playback checks opened the Spanish EA logo, advisory and attract film with the Xbox 360 renderer active.

## Resource use

A same-scene comparison used the Xbox 360 renderer and Ultra shadows. The two comparable warm runs measured 187.27 FPS with the old allocation and 187.28 FPS after removing the unused auxiliary depth surface. The optimization reduces the set of requested graphics resources. The comparison found no sustained FPS gain.

## Installers

Clean Compact and Full installs into isolated PC 1.3 fixtures verified the HD asset manifest, original file backups, Xbox 360 runtime, and two Spanish NTSC cutscene imports. The Full installation also confirmed the 8K bank digest and the presence of the Xbox 360 music bank. A Console Update run preserved the existing configuration, executable, texture bank and imported films. Release binaries report product version `1.1.0-beta.2` and Windows file version `1.1.0.2`.
