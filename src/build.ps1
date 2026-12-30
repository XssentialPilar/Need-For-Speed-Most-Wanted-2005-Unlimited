param([string]$OutputFile = (Join-Path $PSScriptRoot '../d3d9.dll'), [string]$XboxGlobal,
      [string]$XboxMaterials, [string]$XboxBarriers, [string]$XboxPlatformLights, [string]$XboxWorldGlobal, [string]$HevcInclude,
      [switch]$StrictBoot12, [string]$RenderDocInclude, [string]$XboxCompiledEffects)
$ErrorActionPreference = 'Stop'
if ($StrictBoot12 -and !$PSBoundParameters.ContainsKey('OutputFile')) {
    throw 'Specify -OutputFile inside the isolated game or staging directory for the strict D3D12 build.'
}
$toolDir = Split-Path (Get-Command i686-w64-mingw32-windres.exe).Source
$resource = Join-Path ([IO.Path]::GetTempPath()) ("unlimited-" + [guid]::NewGuid() + ".o")
$script = Join-Path $PSScriptRoot 'runtime/Unlimited.rc'
$generated = [IO.Path]::ChangeExtension($resource, '.rc')
$effects = [IO.Path]::ChangeExtension($resource, '.bin')
try {
    $extra = @()
    if ($XboxCompiledEffects) {
        if ($XboxGlobal -or $XboxBarriers -or $XboxWorldGlobal) { throw 'Choose compiled effects or texture sources.' }
        $effectPath = (Resolve-Path -LiteralPath $XboxCompiledEffects).Path.Replace('\','/')
        $extra += '201 RCDATA "{0}"' -f $effectPath
    }
    if ($XboxGlobal -or $XboxBarriers) {
        $effectSource = if ($XboxGlobal) { $XboxGlobal } else { $XboxBarriers }
        $effectArgs = @()
        if ($XboxGlobal) { $effectArgs += '--xbox-effects' }
        if ($XboxBarriers) { $effectArgs += @('--xbox-barriers', $XboxBarriers) }
        if ($XboxWorldGlobal) { $effectArgs += @('--world-global', $XboxWorldGlobal) }
        & py.exe -3 (Join-Path $PSScriptRoot '../installer/compile_textures.py') $effectSource $effects @effectArgs
        if ($LASTEXITCODE) { throw "Console texture compilation failed ($LASTEXITCODE)" }
        $extra += '201 RCDATA "{0}"' -f $effects.Replace('\','/')
    }
    if ($XboxMaterials) {
        $materialPath = (Resolve-Path -LiteralPath $XboxMaterials).Path.Replace('\','/')
        $extra += '202 RCDATA "{0}"' -f $materialPath
    }
    if ($XboxPlatformLights) {
        $platformLightPath = (Resolve-Path -LiteralPath $XboxPlatformLights).Path.Replace('\','/')
        $extra += '203 RCDATA "{0}"' -f $platformLightPath
    }
    if ($extra.Count) {
        [IO.File]::WriteAllText($generated, ([IO.File]::ReadAllText($script) + "`r`n" + ($extra -join "`r`n") + "`r`n"))
        $script = $generated
    }
    & (Join-Path $toolDir 'i686-w64-mingw32-windres.exe') -i $script -O coff -o $resource
    if ($LASTEXITCODE) { throw "Resource compilation failed ($LASTEXITCODE)" }
    $vkInclude = Join-Path $env:VULKAN_SDK 'Include'
    $splitScreen = Join-Path $PSScriptRoot '../third-party/split-screen/main.cpp'
    $cacao = Join-Path $PSScriptRoot '../third-party/ambient-occlusion/cacao/ffx_cacao.cpp'
    $movieOptions = @()
    $nativeOptions = @()
    if ($StrictBoot12) { $nativeOptions = @('-DUNLIMITED_STRICT_BOOT12','-ld3d12','-ld3d11','-ldxgi') }
    if ($RenderDocInclude) {
        $captureHeaders = (Resolve-Path -LiteralPath $RenderDocInclude).Path
        if (!$StrictBoot12 -or !(Test-Path -LiteralPath (Join-Path $captureHeaders 'renderdoc_app.h') -PathType Leaf)) {
            throw 'RenderDocInclude requires the strict build and the directory containing renderdoc_app.h.'
        }
        $nativeOptions += @('-I', $captureHeaders)
    }
    if ($HevcInclude) {
        $headers = (Resolve-Path -LiteralPath $HevcInclude).Path
        if (-not (Test-Path -LiteralPath (Join-Path $headers 'libavformat/avformat.h') -PathType Leaf)) {
            throw 'HevcInclude must point to the matching FFmpeg include directory.'
        }
        $movieOptions = @('-DUNLIMITED_HEVC', '-isystem', $headers)
    }
    & (Join-Path $toolDir 'i686-w64-mingw32-clang++.exe') @movieOptions -std=c++17 -Wall -Wextra -Werror -O2 -static -shared -idirafter $vkInclude (Join-Path $PSScriptRoot 'runtime/vram_probe.cpp') (Join-Path $PSScriptRoot 'media/nfs_discx.cpp') $splitScreen $cacao (Join-Path $PSScriptRoot 'runtime/d3d9.def') $resource @nativeOptions -lgdi32 -lcomctl32 -lole32 -lwindowscodecs -luuid -o $OutputFile
    if ($LASTEXITCODE) { throw "DLL compilation failed ($LASTEXITCODE)" }
} finally {
    foreach ($file in @($resource, $generated, $effects)) {
        if (Test-Path -LiteralPath $file) { Remove-Item -LiteralPath $file }
    }
}
