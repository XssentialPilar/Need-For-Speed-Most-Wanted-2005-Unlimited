param(
    [string]$Reference,
    [string]$TrackDelta,
    [Parameter(Mandatory)][string]$Runtime,
    [string]$Full,
    [string]$Stock,
    [string]$Output = (Join-Path $PSScriptRoot '../../dist/Unlimited-Manager'),
    [string]$Work = (Join-Path $PSScriptRoot '../../dist/manager-work'),
    [string]$Compiler = (Join-Path $env:LOCALAPPDATA 'Programs/Inno Setup 6/ISCC.exe'),
    [string]$LegacyUcrt = (Join-Path ${env:ProgramFiles(x86)} 'Windows Kits/10/Redist/10.0.19041.0/ucrt/DLLs/x86'),
    [switch]$ReuseResources,
    [switch]$CoreOnly
)
$ErrorActionPreference = 'Stop'
$installer = Split-Path $PSScriptRoot
$stage = Join-Path $Work 'payload'
foreach ($dir in @($stage,$Output)) {
    [void][IO.Directory]::CreateDirectory($dir)
}
$stage = (Resolve-Path -LiteralPath $stage).Path
$Output = (Resolve-Path -LiteralPath $Output).Path
Copy-Item -LiteralPath $Runtime -Destination "$stage/d3d9.dll" -Force
& i686-w64-mingw32-clang.exe -std=c17 -O2 -Wall -Wextra -Werror -nostdlib -shared -fno-stack-protector '-Wl,--entry,_DllMain@12' "$installer/native/setup_private.c" "$installer/native/setup_private.def" -lkernel32 -lbcrypt -lgdi32 -o "$stage/unlimited-setup-private.dll"
if ($LASTEXITCODE) { throw 'Setup helper build failed.' }
if ($CoreOnly) {
    $updates = Join-Path (Split-Path $Output) 'updates'
    [void][IO.Directory]::CreateDirectory($updates)
    & $Compiler /Q "/DBuildPayload=$stage" "/O$updates" "$PSScriptRoot/Core.iss"
    if ($LASTEXITCODE) { throw 'Core update compilation failed.' }
    return
}
if (!$ReuseResources) {
    if (!$Full -or !$Stock -or !$Reference -or !$TrackDelta) { throw 'Supply Full, stock PC and clean reference folders and the track delta.' }
    foreach ($file in @('Discx','AmbientOcclusion','RoadSurfaces.bin','MaterialOcclusion.bin','SolarOccluders.bin','SolarOccluders360.bin')) {
        Copy-Item -LiteralPath "$Reference/UnlimitedCommunity/$file" -Destination $stage -Force -Recurse
    }
    Copy-Item -LiteralPath "$Reference/MOVIES_HEVC" -Destination $stage -Force -Recurse
    & python -B "$installer/stage_standard.py" $Reference $TrackDelta $stage
    if ($LASTEXITCODE) { throw 'Failed to validate reference data.' }
    & python -B "$PSScriptRoot/packages.py" $Reference $Full $Stock $Output $Work
    if ($LASTEXITCODE) { throw 'Failed to assemble resources.' }
}
foreach ($name in @('pure','xtreme')) {
    Copy-Item -LiteralPath "$Work/$name.txt" -Destination $stage -Force
}
$profile = [IO.File]::ReadAllText("$installer/NFSMW-Unlimited.ini").Replace('XenonEffects=0','XenonEffects=1').Replace('X360Track=0','X360Track=1')
[IO.File]::WriteAllText("$stage/Pure.ini",$profile.Replace('TextureQuality=0','TextureQuality=6'))
[IO.File]::WriteAllText("$stage/Xtreme.ini",$profile.Replace('TextureQuality=0','TextureQuality=2'))
$defines = @("/DBuildPayload=$stage", "/DLegacyUcrt=$LegacyUcrt", '/DStandardBuild', '/DManagerBuild',
    '/DEmbeddedConsolePack', '/DEmbeddedConsolePlatforms', '/DEmbeddedConsoleVault', '/DEmbeddedMaterialOcclusion',
    '/DEmbeddedSolarOccluders', '/DEmbeddedConsoleSolarOccluders', '/DEmbeddedHevcOpening')
& $Compiler /Q @defines "/O$Output" "$installer/Unlimited.iss"
if ($LASTEXITCODE) { throw 'Manager compilation failed.' }
