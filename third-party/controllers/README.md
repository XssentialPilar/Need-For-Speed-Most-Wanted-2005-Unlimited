# Controller support in Unlimited

Unlimited uses the Win32 Xidi-SDL bridge to expose SDL3 gamepads to the game's DirectInput 8 input layer. The bridge supplies analog steering, the D-pad, and independent triggers. Unlimited integrates this input with the PC 1.3 controls menu and saves bindings through the game.

## Prompts and button names

- On the title screen, press **A** on Xbox, **Cross** on PlayStation, or **Enter** on a keyboard. Supported menu icons follow the active input. Switching back to the keyboard restores the PC prompts.
- **Options → Controls** shows the recognized controller name and labels both binding columns from the actual assignment. For example, Xbox triggers appear as **LT** and **RT**, and the PlayStation south button appears as **Cross**.
- Controller identification depends on the device SDL3 can see. Software that exposes a virtual Xbox controller can cause Xbox prompts to appear for that exposed device. Generic devices can retain generic binding names.

Windows needs to recognize the controller. An original DualShock 3 requires a compatible driver, such as DsHidMini on Windows 10 or 11. Vibration is enabled by default when the driver exposes compatible feedback. Set `Vibration=0` in `[Controller]` in `NFSMW-Unlimited.ini` to disable it. [DsHidMini documentation](https://docs.nefarius.at/projects/DsHidMini/v3/)

## Bundled components

- `dinput8.dll` and `Xidi.32.dll` come from the Win32 build of Xidi-SDL 1.0.1. [Xidi-SDL release](https://github.com/ProjectXsent/Xidi-SDL/releases/tag/Xidi-SDL3-v1.0.1)
- `SDL3.dll` comes from SDL 3.4.20. [SDL source](https://github.com/libsdl-org/SDL/tree/release-3.4.20)
- `Xidi.ini` defines the axes and the expected trigger resting positions.
- Setup installs `MWU_PadPrompts.tpk` under `GLOBAL`. It contains Xbox and PlayStation glyphs adapted from NFS-XtendedInput 1.22, with button artwork by AeroWidescreen. [Bundled notice](Licenses/NFS-XtendedInput.txt)

## Verification

Beta.4 carries these controller files in Compact, Full and Console Update. The installer tests compare the shipped glyph pack and Win32 bridge DLLs against the local release inputs. Hardware-specific behavior still depends on the controller and driver. [Beta.4 verification](../../docs/verification-1.1.0-beta.4.md)

Beta.3 fixes a crash when starting a race with a controller connected. Testing checked the title screen, main menu, live switching between keyboard and virtual Xbox and PlayStation input, and reassignment in both binding columns. Separate input and vibration tests exercised steering, triggers, disconnection, reconnection, and motor feedback through the bundled bridge. Use the physical-device diagnostic to verify what a particular controller and Windows driver expose. [Physical controller diagnostic](../../controller-lab/README.md) · [Beta.3 verification](../../docs/verification-1.1.0-beta.3.md)
