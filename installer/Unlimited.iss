#ifndef BuildPayload
  #error BuildPayload must point to the staged game and setup DLLs.
#endif
#if !Defined(EmbeddedHudPayload) && !Defined(RuntimeOnlyBuild) && !Defined(ConsoleUpdateOnly) && !Defined(ManagerBuild)
  #error The standard installer requires an embedded HD payload.
#endif

[Setup]
AppId=NFSMW-Unlimited
AppName=Need for Speed Most Wanted 2005 Unlimited
#ifdef ManagerBuild
AppVersion=1.1.2
AppVerName=Unlimited Manager 1.1.2
VersionInfoVersion=1.1.2.0
#else
AppVersion=1.1.1
#ifdef StandardBuild
AppVerName=Need for Speed Most Wanted 2005 Unlimited 1.1.1 - Standard Edition
#else
AppVerName=Need for Speed Most Wanted 2005 Unlimited 1.1.1
#endif
VersionInfoVersion=1.1.1.0
#endif
AppPublisher=XssentialPilar
AppPublisherURL=https://github.com/XssentialPilar/Need-For-Speed-Most-Wanted-2005-Unlimited
MinVersion=6.1sp1
DefaultDirName={code:FindGameFolder}
DisableDirPage=no
AppendDefaultDirName=no
AllowRootDirectory=yes
DisableProgramGroupPage=yes
DisableWelcomePage=no
#ifndef StandardBuild
InfoBeforeFile=ReleaseNotice.txt
#endif
DirExistsWarning=no
UsePreviousAppDir=no
ShowLanguageDialog=yes
LanguageDetectionMethod=uilanguage
PrivilegesRequired=admin
PrivilegesRequiredOverridesAllowed=commandline
CloseApplications=no
RestartApplications=no
Uninstallable=no
#ifdef ManagerBuild
OutputBaseFilename=Unlimited Manager 1.1.2
VersionInfoDescription=Unlimited Manager
Compression=lzma2/fast
#elif Defined(ConsoleUpdateOnly)
OutputBaseFilename=NFSMW-Unlimited-Console-Update
VersionInfoDescription=Unlimited Xbox 360 Integration Update
Compression=lzma2/fast
#elif Defined(StandardBuild)
OutputBaseFilename=NFSMW-Unlimited-Standard-Setup
VersionInfoDescription=Unlimited Standard Edition Setup
Compression=lzma2/fast
#elif Defined(RuntimeOnlyBuild)
OutputBaseFilename=NFSMW-Unlimited-Runtime-Setup
VersionInfoDescription=Unlimited Runtime Setup
Compression=lzma2/max
#else
OutputBaseFilename=NFSMW-Unlimited-Setup
#ifdef EmbeddedNtscMovies
VersionInfoDescription=Unlimited Full Setup with Xbox 360 NTSC Cutscenes
DiskSpanning=yes
DiskSliceSize=max
#else
VersionInfoDescription=Unlimited Setup with HD Interface
#endif
Compression=lzma2/fast
#endif
SolidCompression=yes
#ifdef StandardBuild
WizardStyle=modern dark hidebevels
WizardBackColor=#0a0c0e
WizardKeepAspectRatio=no
WizardSizePercent=150,130
WizardImageFile=
WizardSmallImageFile=
#else
WizardStyle=modern
#endif

[Languages]
Name: "en"; MessagesFile: "compiler:Default.isl"
Name: "es"; MessagesFile: "compiler:Languages\Spanish.isl"
Name: "fr"; MessagesFile: "compiler:Languages\French.isl"
Name: "de"; MessagesFile: "compiler:Languages\German.isl"
Name: "it"; MessagesFile: "compiler:Languages\Italian.isl"
Name: "nl"; MessagesFile: "compiler:Languages\Dutch.isl"
Name: "pt"; MessagesFile: "compiler:Languages\Portuguese.isl"
Name: "pl"; MessagesFile: "compiler:Languages\Polish.isl"
Name: "ru"; MessagesFile: "compiler:Languages\Russian.isl"
Name: "ja"; MessagesFile: "compiler:Languages\Japanese.isl"
Name: "sv"; MessagesFile: "compiler:Languages\Swedish.isl"
Name: "da"; MessagesFile: "compiler:Languages\Danish.isl"

#include "include\Messages.iss"
#include "include\StudioMessages.iss"

#ifdef ManagerBuild
#include "manager\Messages.iss"
[Tasks]
Name: "manager"; Description: "Unlimited Manager"; Flags: checkedonce
#define LocalGraphics "; Check: UseBuiltInGraphics"
#define MovieCodec "; Check: WantXtreme"
#else
#define LocalGraphics ""
#define MovieCodec ""
#endif

#ifdef EmbeddedHudPayload
[Tasks]
Name: "hdhud"; Description: "{cm:InstallHud}"
#endif

[Files]
Source: "{#BuildPayload}\unlimited-setup-private.dll"; Flags: dontcopy
#ifdef StandardBuild
Source: "artwork\garage.png"; Flags: dontcopy solidbreak
Source: "artwork\workshop.png"; Flags: dontcopy solidbreak
Source: "artwork\grid.png"; Flags: dontcopy solidbreak
#endif
#ifdef ManagerBuild
Source: "{#BuildPayload}\pure.txt"; Flags: dontcopy solidbreak
Source: "{#BuildPayload}\xtreme.txt"; Flags: dontcopy solidbreak
#elif !Defined(ConsoleUpdateOnly)
Source: "upscaled-hud-checksums.tsv"; Flags: dontcopy solidbreak
#endif
#ifdef EmbeddedHudPayload
#include EmbeddedHudPayload
#endif
#ifdef EmbeddedTextures
#ifdef EmbeddedNtscMovies
Source: "{#BuildPayload}\UnlimitedTextures.bin"; DestDir: "{app}\GLOBAL"; Flags: ignoreversion solidbreak nocompression
#else
Source: "{#BuildPayload}\UnlimitedTextures.bin"; DestDir: "{app}\GLOBAL"; Flags: ignoreversion solidbreak
#endif
#endif
#ifdef EmbeddedConsolePack
Source: "{#BuildPayload}\UnlimitedXboxTextures.bin"; DestDir: "{app}\GLOBAL"; Flags: ignoreversion solidbreak{#LocalGraphics}
#ifndef StandardBuild
Source: "{#BuildPayload}\X3_Music.mpf"; DestDir: "{app}\SOUND\PFDATA"; Flags: ignoreversion
#ifdef EmbeddedNtscMovies
Source: "{#BuildPayload}\X3_Music.mus"; DestDir: "{app}\SOUND\PFDATA"; Flags: ignoreversion solidbreak nocompression
#else
Source: "{#BuildPayload}\X3_Music.mus"; DestDir: "{app}\SOUND\PFDATA"; Flags: ignoreversion solidbreak
#endif
#endif
Source: "{#BuildPayload}\console-engine-checksums.tsv"; Flags: dontcopy solidbreak
Source: "{#BuildPayload}\*.xgin"; Flags: dontcopy
#ifndef StandardBuild
Source: "{#BuildPayload}\Xbox360Stuff-LICENSE.txt"; DestDir: "{app}\UnlimitedCommunity"; Flags: ignoreversion
#endif
#endif
#ifdef StandardBuild
Source: "{#BuildPayload}\ConsoleTrack.ups"; Flags: dontcopy solidbreak
#endif
#ifdef EmbeddedConsoleTrack
Source: "{#BuildPayload}\STREAML2X6.BUN"; DestDir: "{app}\TRACKS"; Flags: ignoreversion solidbreak
#endif
#ifdef EmbeddedConsolePlatforms
Source: "{#BuildPayload}\WorldRenderer\World360.dll"; DestDir: "{app}\UnlimitedCommunity"; Flags: ignoreversion solidbreak
Source: "{#BuildPayload}\WorldRenderer\World360.ini"; DestDir: "{app}\UnlimitedCommunity"; Flags: onlyifdoesntexist
Source: "{#BuildPayload}\WorldRenderer\Xbox360Stuff-LICENSE.txt"; DestDir: "{app}\UnlimitedCommunity\World360"; Flags: ignoreversion
Source: "{#BuildPayload}\WorldRenderer\FX\*"; DestDir: "{app}\FX"; Flags: ignoreversion recursesubdirs createallsubdirs{#LocalGraphics}
Source: "{#BuildPayload}\GLOB36B.LZC"; DestDir: "{app}\GLOBAL"; Flags: ignoreversion solidbreak{#LocalGraphics}
Source: "{#BuildPayload}\INGAM36A.BUN"; DestDir: "{app}\GLOBAL"; Flags: ignoreversion solidbreak{#LocalGraphics}
Source: "{#BuildPayload}\DYNTEX36.BIN"; DestDir: "{app}\GLOBAL"; Flags: ignoreversion solidbreak{#LocalGraphics}
Source: "{#BuildPayload}\ConsolePlatforms\*.BIN"; DestDir: "{app}\FRONTEND\PLATFORMS\Unlimited360"; Flags: ignoreversion solidbreak{#LocalGraphics}
#endif
#ifdef EmbeddedConsoleVault
Source: "{#BuildPayload}\ATTRIBUTE360.BIN"; DestDir: "{app}\GLOBAL"; Flags: ignoreversion{#LocalGraphics}
Source: "{#BuildPayload}\ATTRIBX36ALT.BIN"; DestDir: "{app}\GLOBAL"; Flags: ignoreversion{#LocalGraphics}
#endif
#ifdef EmbeddedNtscMovies
#include EmbeddedNtscMovies
#endif
#ifdef EmbeddedVehicleArchives
Source: "{#BuildPayload}\vehicle-archives.txt"; Flags: dontcopy
#include EmbeddedVehicleArchives
#endif
#ifdef EmbeddedHevcOpening
#ifndef ManagerBuild
#ifdef EmbeddedHevcCatalog
#include EmbeddedHevcCatalog
#elif Defined(StandardVp6Hash)
Source: "{#BuildPayload}\ealogo_spanish_pal.vp6"; DestDir: "{app}\MOVIES_HD"; Flags: onlyifdoesntexist; Check: CanInstallStandardOpening(False)
Source: "{#BuildPayload}\MOVIES_HEVC\ealogo_spanish_pal.mp4"; DestDir: "{app}\MOVIES_HEVC"; Flags: onlyifdoesntexist; Check: CanInstallStandardOpening(True)
#else
Source: "{#BuildPayload}\MOVIES_HEVC\ealogo_spanish_pal.mp4"; DestDir: "{app}\MOVIES_HEVC"; Flags: ignoreversion; Check: HasSpanishOpening; BeforeInstall: BackupOriginal('MOVIES_HEVC\ealogo_spanish_pal.mp4')
#endif
#endif
Source: "{#BuildPayload}\MOVIES_HEVC\codec\avcodec-62.dll"; DestDir: "{app}\MOVIES_HEVC\codec"; Flags: ignoreversion; BeforeInstall: BackupOriginal('MOVIES_HEVC\codec\avcodec-62.dll'){#MovieCodec}
Source: "{#BuildPayload}\MOVIES_HEVC\codec\avformat-62.dll"; DestDir: "{app}\MOVIES_HEVC\codec"; Flags: ignoreversion; BeforeInstall: BackupOriginal('MOVIES_HEVC\codec\avformat-62.dll'){#MovieCodec}
Source: "{#BuildPayload}\MOVIES_HEVC\codec\avutil-60.dll"; DestDir: "{app}\MOVIES_HEVC\codec"; Flags: ignoreversion; BeforeInstall: BackupOriginal('MOVIES_HEVC\codec\avutil-60.dll'){#MovieCodec}
Source: "{#BuildPayload}\MOVIES_HEVC\codec\COPYING.LGPLv2.1"; DestDir: "{app}\MOVIES_HEVC\codec"; Flags: ignoreversion{#MovieCodec}
Source: "{#BuildPayload}\MOVIES_HEVC\codec\FFmpeg-NOTICE.txt"; DestDir: "{app}\MOVIES_HEVC\codec"; Flags: ignoreversion{#MovieCodec}
Source: "{#BuildPayload}\MOVIES_HEVC\codec\FFmpeg-source.sha256"; DestDir: "{app}\MOVIES_HEVC\codec"; Flags: ignoreversion{#MovieCodec}
Source: "{#BuildPayload}\MOVIES_HEVC\codec\build_hevc_codec.sh"; DestDir: "{app}\MOVIES_HEVC\codec"; Flags: ignoreversion{#MovieCodec}
#endif
#ifdef ManagerBuild
Source: "manager\ReleaseNotice.txt"; DestDir: "{app}\UnlimitedCommunity"; Flags: ignoreversion solidbreak
#else
Source: "ReleaseNotice.txt"; DestDir: "{app}\UnlimitedCommunity"; Flags: ignoreversion solidbreak
#endif
#define ControllerRoot "..\third-party\controllers"
#ifdef StandardBuild
  #define RuntimeCheck(str Root, str Relative) \
    "Check: NeedsRuntimeFile('" + Relative + "', '" + GetSHA256OfFile(AddBackslash(Root) + ExtractFileName(Relative)) + "'); "
#else
  #define RuntimeCheck(str Root, str Relative) ""
#endif
#define RuntimeBackup(str Root, str Relative) RuntimeCheck(Root, Relative) + "BeforeInstall: BackupOriginal('" + Relative + "')"
Source: "{#BuildPayload}\d3d9.dll"; DestDir: "{app}"; Flags: ignoreversion; {#RuntimeBackup(BuildPayload, "d3d9.dll")}
Source: "{#BuildPayload}\AmbientOcclusion\*"; DestDir: "{app}\UnlimitedCommunity\AmbientOcclusion"; Flags: ignoreversion
#ifdef EmbeddedMaterialOcclusion
Source: "{#BuildPayload}\MaterialOcclusion.bin"; DestDir: "{app}\UnlimitedCommunity"; Flags: ignoreversion solidbreak; BeforeInstall: BackupOriginal('UnlimitedCommunity\MaterialOcclusion.bin')
#endif
#ifdef EmbeddedRoadSurfaces
Source: "{#BuildPayload}\RoadSurfaces.bin"; DestDir: "{app}\UnlimitedCommunity"; Flags: ignoreversion solidbreak; BeforeInstall: BackupOriginal('UnlimitedCommunity\RoadSurfaces.bin')
#endif
#ifdef EmbeddedSolarOccluders
Source: "{#BuildPayload}\SolarOccluders.bin"; DestDir: "{app}\UnlimitedCommunity"; Flags: ignoreversion; BeforeInstall: BackupOriginal('UnlimitedCommunity\SolarOccluders.bin')
#endif
#ifdef EmbeddedConsoleSolarOccluders
Source: "{#BuildPayload}\SolarOccluders360.bin"; DestDir: "{app}\UnlimitedCommunity"; Flags: ignoreversion; BeforeInstall: BackupOriginal('UnlimitedCommunity\SolarOccluders360.bin'){#LocalGraphics}
#endif
Source: "{#BuildPayload}\Discx\*"; DestDir: "{app}\UnlimitedCommunity\Discx"; Flags: ignoreversion recursesubdirs
Source: "..\LICENSE"; DestDir: "{app}\UnlimitedCommunity"; DestName: "Unlimited-LICENSE.txt"; Flags: ignoreversion
Source: "..\third-party\split-screen\LICENSE"; DestDir: "{app}\UnlimitedCommunity"; DestName: "SplitScreen-LICENSE.txt"; Flags: ignoreversion
Source: "{#ControllerRoot}\dinput8.dll"; DestDir: "{app}"; Flags: ignoreversion; {#RuntimeBackup(ControllerRoot, "dinput8.dll")}
Source: "{#ControllerRoot}\Xidi.32.dll"; DestDir: "{app}"; Flags: ignoreversion; {#RuntimeBackup(ControllerRoot, "Xidi.32.dll")}
Source: "{#ControllerRoot}\SDL3.dll"; DestDir: "{app}"; Flags: ignoreversion; {#RuntimeBackup(ControllerRoot, "SDL3.dll")}
Source: "..\third-party\controllers\Xidi.ini"; DestDir: "{app}"; Flags: onlyifdoesntexist
Source: "{#ControllerRoot}\MWU_PadPrompts.tpk"; DestDir: "{app}\GLOBAL"; Flags: ignoreversion; {#RuntimeBackup(ControllerRoot, "GLOBAL\MWU_PadPrompts.tpk")}
Source: "..\third-party\controllers\Licenses\*.txt"; DestDir: "{app}\UnlimitedCommunity\ControllerLicenses"; Flags: ignoreversion
#ifndef ConsoleUpdateOnly
#ifdef ManagerBuild
Source: "{#BuildPayload}\Pure.ini"; DestDir: "{app}"; DestName: "NFSMW-Unlimited.ini"; Flags: onlyifdoesntexist; Check: WantPure
Source: "{#BuildPayload}\Xtreme.ini"; DestDir: "{app}"; DestName: "NFSMW-Unlimited.ini"; Flags: onlyifdoesntexist; Check: WantXtreme
#endif
Source: "NFSMW-Unlimited.ini"; DestDir: "{app}"; Flags: onlyifdoesntexist{#LocalGraphics}
Source: "..\third-party\xenon\NFSMW_XenonEffects.asi"; DestDir: "{app}\UnlimitedCommunity"; Flags: ignoreversion
Source: "..\third-party\xenon\XenonEffects.tpk"; DestDir: "{app}\GLOBAL"; Flags: ignoreversion{#LocalGraphics}
Source: "..\third-party\xenon\NFSMW_XenonEffects.ini"; DestDir: "{app}"; Flags: onlyifdoesntexist
Source: "..\third-party\xenon\LICENSE"; DestDir: "{app}\UnlimitedCommunity"; DestName: "NFSMW_XenonEffects-LICENSE.txt"; Flags: ignoreversion
Source: "{#LegacyUcrt}\*.dll"; DestDir: "{app}"; Flags: onlyifdoesntexist; OnlyBelowVersion: 10.0

[Dirs]
Name: "{app}\UnlimitedMusic"; Permissions: users-modify; Flags: uninsneveruninstall
#endif

[Code]
function VerifyGameDirectory(Dir: string): LongWord;
  external 'VerifyGameDirectory@files:unlimited-setup-private.dll stdcall delayload setuponly';

procedure BackupOriginal(FileName: string); forward;
#ifdef StandardBuild
procedure CompleteTransfer; forward;
#endif

#ifdef StandardBuild
function NeedsRuntimeFile(Relative, ExpectedHash: string): Boolean;
var
  Path: string;
begin
  { Only a verified match may bypass the normal backup and replacement. }
  Result := True;
  Path := AddBackslash(WizardDirValue) + Relative;
  if not FileExists(Path) then Exit;
  try
    Result := CompareText(GetSHA256OfFile(Path), ExpectedHash) <> 0;
  except
    Log('Could not compare runtime file ' + Relative + ' ' + GetExceptionMessage);
  end;
end;
#endif

#ifndef ConsoleUpdateOnly
#include "include\AssetImport.iss"
#endif
#ifdef EmbeddedVehicleArchives
#include "include\VehicleImport.iss"
#endif

#if Defined(EmbeddedNtscMovies) || Defined(EmbeddedHevcCatalog)
function NeedsMovie(Relative, Companion, ExpectedHash: string): Boolean;
var
  Root, Current: string;
begin
  Result := False;
  Root := AddBackslash(WizardDirValue);
  if not FileExists(Root + 'MOVIES\' + Companion) then Exit;
  if not MovieTarget(Root, Relative, Current) then begin
    PreserveAsset('Optional movie skipped, file unavailable:', Relative);
    Exit;
  end;
  Result := CompareText(Current, ExpectedHash) <> 0;
end;
#endif

#ifdef EmbeddedNtscMovies
function NeedsEmbeddedMovie(Name, ExpectedHash: string): Boolean;
begin
  Result := NeedsMovie('MOVIES_HD\' + Name, Name, ExpectedHash);
end;
#endif

#ifdef EmbeddedHevcOpening
#ifdef EmbeddedHevcCatalog
function NeedsHevcMovie(Name, Companion, ExpectedHash: string): Boolean;
begin
  Result := NeedsMovie('MOVIES_HEVC\' + Name, Companion, ExpectedHash);
end;
#elif Defined(StandardVp6Hash)
function CanInstallStandardOpening(IsVideo: Boolean): Boolean;
var
  Root, Current, Localized, Video: string;
  I: Integer;
  Imported: Boolean;
begin
  Result := False;
  Root := AddBackslash(WizardDirValue);
  if not FileExists(Root + 'MOVIES\ealogo_spanish_pal.vp6') then Exit;
  Localized := 'MOVIES_HD\ealogo_spanish_pal.vp6';
  Video := 'MOVIES_HEVC\ealogo_spanish_pal.mp4';
  { Let the import commit its VP6 exactly once. Only pair a known clock. }
  Imported := False;
  for I := 0 to GetArrayLength(Assets) - 1 do begin
    if CompareText(Assets[I].Relative, Localized) <> 0 then Continue;
    if not IsVideo or (Assets[I].AfterHash <> '{#StandardVp6Hash}') then Exit;
    Imported := True;
    Break;
  end;
  if not Imported then begin
    if not MovieTarget(Root, Localized, Current) or
      ((Current <> '') and (Current <> '{#StandardVp6Hash}')) then begin
      PreserveAsset('Kept local opening, unavailable or different timing:', Localized);
      Exit;
    end;
  end;
  if not MovieTarget(Root, Video, Current) or
    ((Current <> '') and (Current <> '{#StandardMp4Hash}')) then begin
    PreserveAsset('Kept local opening, unavailable or different timing:', Video);
    Exit;
  end;
  Result := True;
end;
#else
function HasSpanishOpening: Boolean;
#ifndef ConsoleUpdateOnly
var
  Current: string;
#endif
begin
  Result := FileExists(AddBackslash(WizardDirValue) + 'MOVIES\ealogo_spanish_pal.vp6');
  #ifndef ConsoleUpdateOnly
  if Result and not MovieTarget(AddBackslash(WizardDirValue), 'MOVIES_HEVC\ealogo_spanish_pal.mp4', Current) then begin
    PreserveAsset('Optional opening skipped, file unavailable:', 'MOVIES_HEVC\ealogo_spanish_pal.mp4');
    Result := False;
  end;
  #endif
end;
#endif
#endif

function FindGameFolder(Param: string): string;
var
  LocalRoot: string;
begin
  LocalRoot := ExpandConstant('{src}');
  if FileExists(AddBackslash(LocalRoot) + 'speed.exe') and DirExists(AddBackslash(LocalRoot) + 'TRACKS') then begin
    Result := LocalRoot;
    Exit;
  end;
  if RegQueryStringValue(HKLM32, 'SOFTWARE\EA GAMES\Need for Speed Most Wanted', 'Install Dir', Result) and
     FileExists(AddBackslash(Result) + 'speed.exe') then Exit;
  if RegQueryStringValue(HKCU32, 'SOFTWARE\EA GAMES\Need for Speed Most Wanted', 'Install Dir', Result) and
     FileExists(AddBackslash(Result) + 'speed.exe') then Exit;
  Result := ExpandConstant('{pf32}\Need for Speed Most Wanted 2005');
end;

function GameError(Dir: string): string;
begin
  case VerifyGameDirectory(Dir) of
    0: Result := '';
    2: Result := CustomMessage('GameOpen');
    3: Result := CustomMessage('NoSpeed');
    4: Result := CustomMessage('MissingData');
    5: Result := CustomMessage('ReadIssue');
  else
    Result := CustomMessage('WrongGame');
  end;
  #ifdef ConsoleUpdateOnly
  if (Result = '') and
     (((not FileExists(AddBackslash(Dir) + 'NFSMW-Unlimited.ini')) and
       (not FileExists(AddBackslash(Dir) + 'd3d9.dll'))) or
      (not FileExists(AddBackslash(Dir) + 'GLOBAL\UnlimitedXboxTextures.bin'))) then
    Result := 'Install Unlimited with the Xbox 360 asset pack before applying this update.';
  #endif
end;

#ifdef StandardBuild
#include "include\StudioWizard.iss"
#endif

function NextButtonClick(PageID: Integer): Boolean;
var
  ErrorText: string;
begin
  Result := True;
  if PageID = wpSelectDir then begin
    ErrorText := GameError(WizardDirValue);
    Result := ErrorText = '';
    #ifdef StandardBuild
    if not WizardSilent then ShowGameStatus(ErrorText)
    else
    #endif
    if not Result then
      SuppressibleMsgBox(ErrorText, mbError, MB_OK, IDOK);
  end;
end;

function PrepareToInstall(var NeedsRestart: Boolean): string;
begin
  Log('Unlimited setup language: ' + ActiveLanguage);
  Result := GameError(WizardDirValue);
  #ifndef ConsoleUpdateOnly
  if Result = '' then
    Result := PrepareAssetImport;
  #endif
  #ifdef EmbeddedVehicleArchives
  if Result = '' then
    PrepareVehicleArchives;
  #endif
end;

procedure BackupOriginal(FileName: string);
var
  Original, BackupDir, Backup: string;
begin
  Original := AddBackslash(WizardDirValue) + FileName;
  if not FileExists(Original) then Exit;
  BackupDir := AddBackslash(WizardDirValue) + 'UnlimitedCommunity\BeforeUnlimited';
  Backup := AddBackslash(BackupDir) + FileName;
  if FileExists(Backup) then Exit;
  if not ForceDirectories(ExtractFileDir(Backup)) or not CopyFile(Original, Backup, True) then
    RaiseException(FmtMessage(CustomMessage('BackupFailed'), [FileName]));
end;

#ifdef StudioPreview
#include StudioPreview
#endif
