# Render the Standard wizard without a game, deployment code or a visible window.
# Example: .\tests\preview_installer.ps1 -Language es,en,ja
# Use -AllLanguages for the complete set, or -NoStyle for the system style.
# Add -DialogFontSize 12 to stress the dialogs without changing system DPI.
param(
    [string]$Compiler = (Join-Path $env:LOCALAPPDATA 'Programs\Inno Setup 6\ISCC.exe'),
    [ValidatePattern('^[a-z]{2}$')][string[]]$Language = @('es'),
    [switch]$AllLanguages,
    [switch]$NoStyle,
    [ValidateRange(8,18)][int]$DialogFontSize,
    [string]$OutputRoot = [IO.Path]::GetTempPath()
)
$ErrorActionPreference = 'Stop'
$installer = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..\installer')).Path
$work = [IO.Directory]::CreateDirectory((Join-Path $OutputRoot ('wizard-' + [guid]::NewGuid().ToString('N')))).FullName
Write-Output "Wizard preview: $work"

function Select-PreviewSection([string]$Source, [string]$From, [string]$Until) {
    $start = $Source.IndexOf($From, [StringComparison]::Ordinal)
    if ($start -lt 0) { throw "Missing section: $From" }
    $end = $Source.IndexOf($Until, $start, [StringComparison]::Ordinal)
    if ($end -lt 0) { throw "Missing section: $Until" }
    $Source.Substring($start, $end - $start)
}

# Keep the real languages, messages, tasks and painted controls. Embed the
# meter DLL and three PNGs without bringing in any installation events.
$script = [IO.File]::ReadAllText((Join-Path $installer 'Unlimited.iss'))
$assets = [IO.File]::ReadAllText((Join-Path $installer 'include/AssetImport.iss'))
$header = Select-PreviewSection $script '#ifndef BuildPayload' '[Files]'
$header = $header.Replace('PrivilegesRequired=admin','PrivilegesRequired=lowest')
$header = $header.Replace('ShowLanguageDialog=yes','ShowLanguageDialog=no')
$header = $header.Replace('AppId=NFSMW-Unlimited','AppId=Unlimited-Preview')
$header = $header.Replace('DefaultDirName={code:FindGameFolder}','DefaultDirName={src}\Fixture')
if ($DialogFontSize) { $header += "`r`n[LangOptions]`r`nDialogFontSize=$DialogFontSize`r`n" }
$art = ($script -split '\r?\n' | Where-Object { $_ -match '^Source: "artwork\\\w+\.png"; Flags: dontcopy( solidbreak)?$' }) -join "`r`n"
$fields = Select-PreviewSection $assets 'type' 'function AssetAttributes'
$browse = Select-PreviewSection $assets 'procedure BrowseAssetFolder' '#ifndef EmbeddedNtscMovies'
$browse = $browse.Replace('BrowseForFolder(', 'MockBrowseForFolder(')
$wizard = Select-PreviewSection $script 'function GameError(' 'function PrepareToInstall'
$hook = Select-PreviewSection $script '#ifdef StudioPreview' '#endif'
$preview = @"
$header
[Files]
Source: "unlimited-setup-private.dll"; Flags: dontcopy
$art

[Code]
$fields
#include "installer_callbacks.iss"
$browse
function VerifyGameDirectory(Dir: string): LongWord;
begin
  if CompareText(Dir, ExpandConstant('{src}\Fixture')) = 0 then Result := 0 else Result := 1;
end;

$wizard
$hook
#endif
"@
[IO.File]::WriteAllText((Join-Path $work 'preview.iss'), $preview, [Text.UTF8Encoding]::new($true))
[IO.File]::WriteAllText((Join-Path $work 'empty.iss'), '')
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'installer/installer_preview.iss') -Destination $work
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'installer/installer_callbacks.iss') -Destination $work
$include = [IO.Directory]::CreateDirectory((Join-Path $work 'include')).FullName
foreach ($source in 'Messages.iss','StudioMessages.iss') {
    Copy-Item -LiteralPath (Join-Path $installer ('include/' + $source)) -Destination $include
}
# Main events run last, so register the original handler first as an event.
$studio = [IO.File]::ReadAllText((Join-Path $installer 'include/StudioWizard.iss'))
$studio = $studio.Replace('ShellExecAsOriginalUser(', 'MockOpenFolder(')
$studio = $studio.Replace("MsgBox(CustomMessage('Highlights'), mbInformation, MB_OK);", "MockHighlights(CustomMessage('Highlights'));")
if ($studio -match 'ShellExecAsOriginalUser|MsgBox\s*\(\s*CustomMessage\s*\(\s*''Highlights''' -or
    $browse -match '\bBrowseForFolder\s*\(' -or $studio -notmatch 'MockOpenFolder\(' -or
    $studio -notmatch 'MockHighlights\(' -or $browse -notmatch 'MockBrowseForFolder\(') {
    throw 'The preview callbacks could not be isolated.'
}
$studio = $studio.Replace('procedure CurPageChanged(', "<event('CurPageChanged')>`r`nprocedure LayoutPreviewPage(")
[IO.File]::WriteAllText((Join-Path $include 'StudioWizard.iss'), $studio, [Text.UTF8Encoding]::new($true))
$artwork = [IO.Directory]::CreateDirectory((Join-Path $work 'artwork')).FullName
Copy-Item -Path (Join-Path $installer 'artwork\*.png') -Destination $artwork
$setupDll = Join-Path $work 'unlimited-setup-private.dll'
& i686-w64-mingw32-clang.exe -std=c17 -O2 -Wall -Wextra -Werror -nostdlib -shared -fno-stack-protector '-Wl,--entry,_DllMain@12' (Join-Path $installer 'native/setup_private.c') (Join-Path $installer 'native/setup_private.def') -lkernel32 -lbcrypt -lgdi32 -o $setupDll
if ($LASTEXITCODE) { throw "Preview DLL compilation failed ($LASTEXITCODE)" }
& $Compiler /Q /DStandardBuild /DBuildPayload=. /DEmbeddedHudPayload=empty.iss /DStudioPreview=installer_preview.iss "/O$work" /FPreview (Join-Path $work 'preview.iss')
if ($LASTEXITCODE) { throw "Preview compile failed: $LASTEXITCODE" }
$exe = Join-Path $work 'Preview.exe'
$fixture = [IO.Directory]::CreateDirectory((Join-Path $work 'Fixture')).FullName
if ($AllLanguages) {
    $Language = [regex]::Matches($header, '(?m)^Name: "([a-z]{2})"; MessagesFile:') | ForEach-Object { $_.Groups[1].Value }
    if (-not $Language) { throw 'No wizard languages found' }
}
$layoutWarnings = 0
foreach ($lang in $Language) {
    if ($header -notmatch ('Name: "' + $lang + '"')) { throw "Unsupported language: $lang" }
    $log = Join-Path $work "$lang.log"
    $options = @('/VERYSILENT','/CURRENTUSER','/SUPPRESSMSGBOXES','/SP-','/NORESTART',"/LANG=$lang",('/LOG="' + $log + '"'))
    if ($NoStyle) { $options += '/NOSTYLE' }
    $process = Start-Process -FilePath $exe -ArgumentList $options -WindowStyle Hidden -WorkingDirectory $work -Wait -PassThru
    if ($process.ExitCode -or (Get-ChildItem -LiteralPath $fixture -Force)) {
        throw "Unexpected preview deployment or error: $($process.ExitCode). See $log"
    }
    if (-not (Select-String -LiteralPath $log -SimpleMatch 'Preview actions passed')) {
        throw "Preview actions did not complete. See $log"
    }
    $pages = @(Get-ChildItem -LiteralPath $work -Filter "$lang-*.png")
    $pages += @(Get-ChildItem -LiteralPath $work -Filter "state-*-$lang.png")
    $unique = @($pages | Get-FileHash | Select-Object -ExpandProperty Hash -Unique)
    if ($unique.Count -ne 9 -or (Select-String -LiteralPath $log -Pattern 'Setup artwork unavailable')) {
        throw "Missing artwork or duplicated preview pages. See $log"
    }
    $issues = @(Select-String -LiteralPath $log -Pattern 'Preview layout:')
    foreach ($issue in $issues) { Write-Warning "$lang $($issue.Line)" }
    $layoutWarnings += $issues.Count
    Write-Output "$lang ($($pages.Count) pages, $($issues.Count) layout warnings)"
}
Remove-Item -LiteralPath $exe
if ($layoutWarnings) { throw "$layoutWarnings potential layout errors. See images and logs in $work" }
