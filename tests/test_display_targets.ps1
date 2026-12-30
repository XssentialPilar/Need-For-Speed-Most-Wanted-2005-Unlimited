param([Parameter(Mandatory)][string]$GameExe, [Parameter(Mandatory)][string]$WorldDll)
$ErrorActionPreference = 'Stop'
$game = (Resolve-Path -LiteralPath $GameExe).Path
$world = (Resolve-Path -LiteralPath $WorldDll).Path
$output = Join-Path ([IO.Path]::GetTempPath()) ('unlimited-display-' + [guid]::NewGuid())
$gameFile = [IO.File]::Open($game, 'Open', 'Read', 'Read')
try {
    $worldFile = [IO.File]::Open($world, 'Open', 'Read', 'Read')
    $approved = @(
        '80774c2e5d619b4f120b48d4462896fd504c263399d203a238769cffde1d253c',
        'bde12bdd158b7f861078ad4527f5a656f34c6068e4a2120f28044f92f0fa158c'
    )
    if ((Get-FileHash -InputStream $gameFile).Hash -notin $approved -or
        (Get-FileHash -InputStream $worldFile).Hash -ne '8c9face28346afac33f08391570acdef76f5982573d3627ddea7e9ca2fdddb20') {
        throw 'The test requires the verified PC 1.3 and World360 images.'
    }
    [void][IO.Directory]::CreateDirectory($output)
    $test = Join-Path $output 'display.exe'
    & i686-w64-mingw32-clang++.exe -std=c++17 -Wall -Wextra -Werror -O2 -static -municode '-Wl,--image-base,0x20000000' (Join-Path $PSScriptRoot 'runtime/display_targets.cpp') -ld3d9 -o $test
    if ($LASTEXITCODE) { throw 'Could not compile the display test.' }
    for ($attempt = 0; $attempt -lt 32; ++$attempt) {
        & $test $game $world
        if ($LASTEXITCODE -ne 3) { break }
    }
    if ($LASTEXITCODE) { throw "Display test failed ($LASTEXITCODE)" }
} finally {
    $gameFile.Dispose()
    if ($worldFile) { $worldFile.Dispose() }
    if ($test -and (Test-Path -LiteralPath $test)) { Remove-Item -LiteralPath $test }
    if (Test-Path -LiteralPath $output) { Remove-Item -LiteralPath $output }
}
