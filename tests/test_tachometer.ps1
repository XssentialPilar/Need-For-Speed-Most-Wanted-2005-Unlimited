param([Parameter(Mandatory)][string]$GameExe)
$ErrorActionPreference = 'Stop'
$source = (Resolve-Path -LiteralPath $GameExe).Path
$test = Join-Path ([IO.Path]::GetTempPath()) ('unlimited-rpm-' + [guid]::NewGuid() + '.exe')
$file = [IO.File]::Open($source, 'Open', 'Read', 'Read')
try {
    $known = @(
        '80774c2e5d619b4f120b48d4462896fd504c263399d203a238769cffde1d253c',
        'bde12bdd158b7f861078ad4527f5a656f34c6068e4a2120f28044f92f0fa158c'
    )
    if ((Get-FileHash -InputStream $file -Algorithm SHA256).Hash -notin $known) {
        throw 'The native RPM reference test requires a verified PC 1.3 image.'
    }
    & i686-w64-mingw32-clang++.exe -std=c++17 -Wall -Wextra -Werror -O2 -static -municode '-Wl,--image-base,0x10000000' (Join-Path $PSScriptRoot 'runtime/tachometer.cpp') -o $test
    if ($LASTEXITCODE) { throw 'Could not compile the RPM test.' }
    # ASLR can occupy 0x400000. Retry in a fresh process only if the image moved.
    for ($attempt = 0; $attempt -lt 32; ++$attempt) {
        & $test $source
        if ($LASTEXITCODE -ne 3) { break }
    }
    if ($LASTEXITCODE -eq 3) { throw 'Windows could not load the reference image at 0x400000.' }
    if ($LASTEXITCODE) { throw "RPM test failed ($LASTEXITCODE)" }
} finally {
    $file.Dispose()
    if (Test-Path -LiteralPath $test) { Remove-Item -LiteralPath $test }
}
