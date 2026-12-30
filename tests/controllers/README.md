# Physical controller diagnostics

Use this diagnostic to see how the bundled 32-bit SDL3 library detects a controller. By default it lists SDL devices and their vendor and product IDs. With `--pulse VID:PID` it sends a 125 ms pulse to each motor separately, or a single pulse through the haptic interface if the driver exposes one. It checks whether the driver accepts both the pulse and stop commands. Check the controller itself to verify the physical response.

Run the following in PowerShell from `tests/controllers` with LLVM-MinGW and the SDL3 headers. Set `$sdlHeaders` to your SDL3 include directory.

```powershell
$sdlHeaders = 'C:/Libraries/SDL3/include'
$probe = Join-Path $env:TEMP 'check_physical_pad.exe'
i686-w64-mingw32-clang++ -std=c++17 -O2 -Wall -Wextra -Werror -static -municode -I $sdlHeaders check_physical_pad.cpp -o $probe
if ($LASTEXITCODE -ne 0) { throw 'Controller diagnostic build failed.' }
$gameSdl = (Resolve-Path -LiteralPath '../../third-party/controllers/SDL3.dll').Path
& $probe $gameSdl
```

To test a physical controller, close the game and pass `--pulse` followed by the VID:PID shown in the device list. The diagnostic requires exactly one matching controller and skips virtual SDL controllers.

For a game report, record the controller model, connection type, VID:PID, and whether Steam Input or another mapper is active. Test the title prompt, the controller name under **Options → Controls**, and a changed binding in each column. The standalone diagnostic exercises SDL device detection and feedback. The in-game checks cover menu prompts and binding names. For 1.1.0, also join a race with the controller already connected, then alternate between controller and keyboard in the menus. Record whether Windows exposes the physical controller or a mapped virtual device. [Controller support and bundled components](../../third-party/controllers/README.md)
