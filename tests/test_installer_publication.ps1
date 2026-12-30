# Compile tiny Inno fixtures under TEMP. Never run the installers or touch dist.
param([string]$Compiler = (Join-Path $env:LOCALAPPDATA 'Programs\Inno Setup 6\ISCC.exe'))
$ErrorActionPreference = 'Stop'
$script = Join-Path $PSScriptRoot '..\installer\build.ps1'
$errors = $null
$ast = [Management.Automation.Language.Parser]::ParseFile($script, [ref]$null, [ref]$errors)
if ($errors) { throw $errors[0] }
# Load only the function under test, without resolving any production assets.
$publish = $ast.Find({param($node)
    $node -is [Management.Automation.Language.FunctionDefinitionAst] -and $node.Name -eq 'Publish-UnlimitedSetup'
}, $false)
. ([scriptblock]::Create($publish.Extent.Text))

function Assert-Inventory($folder, $expected) {
    $actual = @(Get-ChildItem -LiteralPath $folder -Force)
    if ($actual.Count -ne $expected.Count) { throw "Unexpected output: $($actual.Name)" }
    foreach ($file in $actual) {
        if ($file.PSIsContainer -or (Get-FileHash -LiteralPath $file.FullName).Hash -ne $expected[$file.Name]) {
            throw "Output changed: $($file.Name)"
        }
    }
}

function Test-BlockedPublication($options, $expected, $label) {
    $failed = $false
    try { Publish-UnlimitedSetup @options | Out-Null } catch { $failed = $true }
    if (!$failed) { throw "Unexpectedly published: $label" }
    Assert-Inventory $options.Destination $expected
    Write-Output "PASS $label"
}

$temp = [IO.Path]::GetTempPath()
$root = Join-Path $temp ('unlimited-publication-' + [guid]::NewGuid().ToString('N'))
$out = Join-Path $root 'Setup output'
[void][IO.Directory]::CreateDirectory($out)
try {
    $iss = Join-Path $root 'sample.iss'
    $standard = 'NFSMW-Unlimited-Standard-Setup'
    $exe = "$standard.exe"
    $sums = Join-Path $out 'SHA256SUMS.txt'
    $unrelated = ('a' * 64) + '  Other.exe'
    $runtime = Join-Path $root 'runtime.dat'
    [IO.File]::WriteAllText($runtime, 'example')
    $recipe = @"
[Setup]
AppName=Publication test
AppVersion=1.1.1
VersionInfoVersion=1.1.1.0
VersionInfoDescription=Unlimited Standard Edition Setup
DefaultDirName={tmp}\example
OutputBaseFilename=$standard
Uninstallable=no
Compression=none
[Files]
Source: "runtime.dat"; DestDir: "{app}"
"@
    $options = @{
        Compiler=$Compiler; Defines=@('/Q'); ScriptPath=$iss; Destination=$out
        Filename=$exe; RuntimePath=$runtime; Standard=$true; Spanned=$false
    }
    [IO.File]::WriteAllLines($sums, @($unrelated, (('0' * 64) + "  $exe")))
    [IO.File]::WriteAllText((Join-Path $out $exe), 'previous package')
    $before = @{}
    foreach ($file in Get-ChildItem -LiteralPath $out) { $before[$file.Name]=(Get-FileHash $file.FullName).Hash }
    [IO.File]::WriteAllText($iss, '[Setup]')
    Test-BlockedPublication $options $before 'compiler failure'
    [IO.File]::WriteAllText($iss, $recipe)
    $options.VerifyPackage = { throw 'rejected by fixture' }
    Test-BlockedPublication $options $before 'throwing verifier'
    $options.VerifyPackage = { & powershell.exe -NoProfile -NonInteractive -Command 'exit 9' }
    Test-BlockedPublication $options $before 'native verifier failure'
    $options.VerifyPackage = { param($package) [IO.File]::AppendAllText($package, 'changed') }
    Test-BlockedPublication $options $before 'package changed during verification'
    $options.VerifyPackage = { param($package, $dll)
        if (!(Test-Path -LiteralPath $package -PathType Leaf) -or [IO.File]::ReadAllText($dll) -ne 'example') {
            throw 'Incorrect callback arguments'
        }
    }
    $held = [IO.File]::Open($sums, 'Open', 'Read', 'Read')
    try {
        Test-BlockedPublication $options $before 'locked manifest restores previous EXE'
    } finally { $held.Dispose() }
    Publish-UnlimitedSetup @options | Out-Null
    $hash = (Get-FileHash -LiteralPath (Join-Path $out $exe)).Hash.ToLowerInvariant()
    $lines = [IO.File]::ReadAllLines($sums)
    if ($lines.Count -ne 2 -or $lines[0] -ne $unrelated -or $lines[1] -cne "$hash  $exe") {
        throw 'Standard manifest did not match package'
    }
    Write-Output 'PASS Standard replacement and checksum merge'

    $full = 'NFSMW-Unlimited-Setup'
    $options.Standard = $false
    $options.Spanned = $true
    $options.Filename = "$full.exe"
    $options.Remove('VerifyPackage')
    $recipe = $recipe.Replace($standard, $full)
    [IO.File]::WriteAllText($iss, $recipe.Replace('Compression=none', "DiskSpanning=yes$([Environment]::NewLine)DiskSliceSize=max"))
    Publish-UnlimitedSetup @options | Out-Null
    $fullExe = Join-Path $out "$full.exe"
    if (!(Test-Path -LiteralPath (Join-Path $out "$full-1.bin"))) { throw 'Missing first data slice' }
    $before = @{}
    foreach ($file in Get-ChildItem -LiteralPath $out) { $before[$file.Name]=(Get-FileHash $file.FullName).Hash }
    [IO.File]::WriteAllText($runtime, 'updated sample')
    $held = [IO.File]::Open($fullExe, 'Open', 'Read', 'Read')
    try {
        Test-BlockedPublication $options $before 'locked Full EXE restores previous BIN'
    } finally { $held.Dispose() }
    [IO.File]::WriteAllText($iss, $recipe)
    Test-BlockedPublication $options $before 'missing Full slice'
} finally {
    $resolved = (Resolve-Path -LiteralPath $root).Path
    if ((Split-Path -Parent $resolved) -eq $temp.TrimEnd('\') -and
        (Split-Path -Leaf $resolved) -match '^unlimited-publication-[0-9a-f]{32}$') {
        Remove-Item -LiteralPath $resolved -Force -Recurse
    }
}
