; Small runtime-only delivery for current installations.
#define TargetSHA GetSHA256OfFile(AddBackslash(BuildPayload) + "d3d9.dll")
[Setup]
AppId=NFSMW-Unlimited-Core
AppName=Unlimited Manager
AppVersion=1.1.2
AppVerName=Unlimited Manager 1.1.2 - Core Update
VersionInfoVersion=1.1.2.0
VersionInfoDescription=Unlimited Manager - Core Update
AppPublisher=XssentialPilar
MinVersion=6.1sp1
DefaultDirName={pf32}\Need for Speed Most Wanted 2005
AppendDefaultDirName=no
DisableProgramGroupPage=yes
DisableDirPage=no
DirExistsWarning=no
UsePreviousAppDir=no
ShowLanguageDialog=yes
PrivilegesRequired=admin
PrivilegesRequiredOverridesAllowed=commandline
CloseApplications=no
RestartApplications=no
Uninstallable=no
OutputBaseFilename=Unlimited Core Update 1.1.2
WizardStyle=modern dark
Compression=lzma2/max
SolidCompression=yes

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

#include "..\include\Messages.iss"
#include "..\include\StudioMessages.iss"

[Files]
Source: "{#BuildPayload}\unlimited-setup-private.dll"; Flags: dontcopy
Source: "{#BuildPayload}\d3d9.dll"; Flags: dontcopy

[Code]
function VerifyGameDirectory(Dir: string): LongWord;
  external 'VerifyGameDirectory@files:unlimited-setup-private.dll stdcall delayload setuponly';
function ReplaceCore(Source, Target: string; Flags: LongWord): LongWord;
  external 'MoveFileExW@kernel32.dll stdcall setuponly';
function CoreAttributes(Path: string): LongWord;
  external 'GetFileAttributesW@kernel32.dll stdcall setuponly';

function PrepareToInstall(var NeedsRestart: Boolean): string;
var
  Root, Runtime, Before, Backup, Temp, Source: string;
begin
  Result := CustomMessage('WrongGame');
  case VerifyGameDirectory(WizardDirValue) of
    0: Result := '';
    2: Result := CustomMessage('GameOpen');
    3: Result := CustomMessage('NoSpeed');
    4: Result := CustomMessage('MissingData');
    5: Result := CustomMessage('ReadIssue');
  end;
  if Result <> '' then Exit;
  Root := AddBackslash(WizardDirValue);
  Runtime := Root + 'd3d9.dll';
  Result := FmtMessage(CustomMessage('AssetConflict'), ['d3d9.dll (Unlimited 1.1.0 / 1.1.1)']);
  if not FileExists(Runtime) or ((CoreAttributes(Runtime) and $410) <> 0) then Exit;
  Before := Lowercase(GetSHA256OfFile(Runtime));
  if Before = Lowercase('{#TargetSHA}') then begin
    Result := '';
    Exit;
  end;
  if (Before <> '6c2c139db7da29349f4ad781b5653b0ef77256e4a53e9358879adce5ce8ce06b') and
     (Before <> 'f6358fad636c43c45a8351918415e3b63460090f8db95a3638ab8c1b3caee2b9') then Exit;
  ExtractTemporaryFile('d3d9.dll');
  Source := ExpandConstant('{tmp}\d3d9.dll');
  Backup := Root + 'd3d9.' + Copy(Before,1,12) + '.bak';
  if (not FileExists(Backup) and not CopyFile(Runtime, Backup, True)) or
     ((CoreAttributes(Backup) and $410) <> 0) or (Lowercase(GetSHA256OfFile(Backup)) <> Before) then begin
    Result := FmtMessage(CustomMessage('BackupFailed'), ['d3d9.dll']);
    Exit;
  end;
  Temp := Runtime + '.new';
  if not CopyFile(Source, Temp, True) then Exit;
  try
    if (CompareText(GetSHA256OfFile(Temp), '{#TargetSHA}') <> 0) or
       (VerifyGameDirectory(WizardDirValue) <> 0) or (Lowercase(GetSHA256OfFile(Runtime)) <> Before) then Exit;
    if ReplaceCore(Temp, Runtime, 9) <> 0 then Result := '';
  finally
    DeleteFile(Temp);
  end;
end;
