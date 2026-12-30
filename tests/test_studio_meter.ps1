$ErrorActionPreference = 'Stop'
$test = Join-Path ([IO.Path]::GetTempPath()) ('unlimited-meter-' + [guid]::NewGuid() + '.exe')
try {
    & i686-w64-mingw32-clang.exe -std=c17 -O2 -Wall -Wextra -Werror -static (Join-Path $PSScriptRoot 'installer/studio_meter.c') -lgdi32 -luser32 -o $test
    if ($LASTEXITCODE) { throw "Meter test compilation failed ($LASTEXITCODE)" }
    & $test
    if ($LASTEXITCODE) { throw "Meter test failed ($LASTEXITCODE)" }
} finally {
    if (Test-Path -LiteralPath $test) { Remove-Item -LiteralPath $test }
}
