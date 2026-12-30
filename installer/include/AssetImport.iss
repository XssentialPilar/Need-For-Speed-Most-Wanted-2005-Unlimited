type
  TAsset = record
    Source: string;
    Relative: string;
    BeforeHash: string;
    AfterHash: string;
    #ifdef ManagerBuild
    PackageOffset, PackageSize: Int64;
    #endif
  end;

const
  ReplaceAndFlush = 9;

var
#ifndef EmbeddedNtscMovies
  AssetPage: TWizardPage;
#endif
  AssetEdits: array[0..1] of TNewEdit;
  Assets: array of TAsset;
  AssetImportError: Boolean;
  AssetErrorDetail: string;
  ConsoleEngineAssets: Integer;
  PreservedAsset: string;

function AssetAttributes(Name: string): LongWord;
  external 'GetFileAttributesW@kernel32.dll stdcall setuponly';

procedure PreserveAsset(Reason, Relative: string);
begin
  Log(Reason + ' ' + Relative);
  if PreservedAsset = '' then PreservedAsset := Relative;
end;

#ifndef StandardBuild
procedure CurPageChanged(PageID: Integer);
begin
  if (PageID = wpFinished) and (PreservedAsset <> '') and not AssetImportError then begin
    WizardForm.FinishedLabel.Caption := WizardForm.FinishedLabel.Caption + #13#10#13#10 +
      FmtMessage(CustomMessage('OptionalSkipped'), [PreservedAsset]);
    WizardForm.AdjustLabelHeight(WizardForm.FinishedLabel);
  end;
end;
#endif

function MoveAsset(Source, Target: string; Flags: LongWord): LongWord;
  external 'MoveFileExW@kernel32.dll stdcall setuponly';
function CreateAssetStage(Path: string; SecurityAttributes: LongWord): LongWord;
  external 'CreateDirectoryW@kernel32.dll stdcall setuponly';
function VerifyReplacementMovie(Path: string; Pal: LongWord): LongWord;
  external 'VerifyReplacementMovie@files:unlimited-setup-private.dll stdcall delayload setuponly';

procedure BrowseAssetFolder(Sender: TObject);
var
  Button: TNewButton;
  Folder: string;
begin
  Button := TNewButton(Sender);
  Folder := AssetEdits[Button.Tag].Text;
  if BrowseForFolder(SetupMessage(msgBrowseDialogTitle), Folder, False) then
    AssetEdits[Button.Tag].Text := Folder;
end;

#ifndef EmbeddedNtscMovies
#ifndef StandardBuild
procedure InitializeWizard;
var
  Instructions, LabelText: TNewStaticText;
  Browse: TNewButton;
  Top, I: Integer;
begin
  #ifdef EmbeddedHudPayload
  AssetPage := CreateCustomPage(wpSelectDir, CustomMessage('AssetTitle'), CustomMessage('EmbeddedHud'));
  #else
  AssetPage := CreateCustomPage(wpSelectDir, CustomMessage('AssetTitle'), CustomMessage('AssetSubtitle'));
  #endif
  Instructions := TNewStaticText.Create(AssetPage);
  Instructions.Parent := AssetPage.Surface;
  Instructions.AutoSize := False;
  Instructions.Width := AssetPage.SurfaceWidth;
  Instructions.WordWrap := True;
  #ifdef EmbeddedHudPayload
  Instructions.Caption := CustomMessage('EmbeddedHudInstructions');
  #else
  Instructions.Caption := CustomMessage('AssetInstructions');
  #endif
  WizardForm.AdjustLabelHeight(Instructions);
  Top := Instructions.Height + ScaleY(12);

  for I := 0 to 1 do begin
    #ifdef EmbeddedHudPayload
    if I = 0 then Continue;
    #endif
    LabelText := TNewStaticText.Create(AssetPage);
    LabelText.Parent := AssetPage.Surface;
    LabelText.Top := Top;
    if I = 0 then LabelText.Caption := CustomMessage('UpscaledHudSource')
    else LabelText.Caption := CustomMessage('HDCutsceneSource');
    Top := Top + LabelText.Height + ScaleY(4);
    Browse := TNewButton.Create(AssetPage);
    Browse.Parent := AssetPage.Surface;
    Browse.Caption := SetupMessage(msgButtonBrowse);
    Browse.SetBounds(AssetPage.SurfaceWidth - ScaleX(96), Top, ScaleX(96), ScaleY(24));
    Browse.Tag := I;
    Browse.OnClick := @BrowseAssetFolder;
    AssetEdits[I] := TNewEdit.Create(AssetPage);
    AssetEdits[I].Parent := AssetPage.Surface;
    AssetEdits[I].SetBounds(0, Top + ScaleY(1), Browse.Left - ScaleX(8), ScaleY(22));
    LabelText.FocusControl := AssetEdits[I];
    Top := Top + ScaleY(36);
  end;
  #ifndef EmbeddedHudPayload
  AssetEdits[0].Text := ExpandConstant('{param:HDHUD|}');
  #endif
  AssetEdits[1].Text := ExpandConstant('{param:HDMOVIES|}');
end;
#endif
#endif

function AssetDigest(Path: string): string;
begin
  Result := '';
  if FileExists(Path) then Result := Lowercase(GetSHA256OfFile(Path));
end;

function OptionalDigest(Path: string; var Digest: string): Boolean;
begin
  Result := False;
  try
    Digest := AssetDigest(Path);
    Result := Digest <> '';
  except
    Log('Could not read optional file: ' + Path + ' ' + GetExceptionMessage);
  end;
end;

{ Never follow an optional replacement through a redirected subdirectory.
  A missing, protected or busy local file is not a damaged installer. }
function CheckOptionalTarget(Root, Relative, InstalledHash: string; var Digest: string): Boolean;
var
  Path: string;
  Attributes: LongWord;
  ProtectedFile: Boolean;
begin
  Result := False;
  Digest := '';
  ProtectedFile := False;
  Path := Root + Relative;
  while Length(Path) > Length(Root) do begin
    Attributes := AssetAttributes(Path);
    if (Attributes = $FFFFFFFF) or ((Attributes and $400) <> 0) then Exit;
    if Path = Root + Relative then begin
      if (Attributes and $10) <> 0 then Exit;
      ProtectedFile := (Attributes and 1) <> 0;
      if ProtectedFile and (InstalledHash = '') then Exit;
    end else if (Attributes and $10) = 0 then Exit;
    Path := ExtractFileDir(Path);
  end;
  if not OptionalDigest(Root + Relative, Digest) then Exit;
  { A read-only file already at the requested revision needs no write. }
  Result := not ProtectedFile or (Digest = InstalledHash);
end;

function OptionalTarget(Root, Relative: string; var Digest: string): Boolean;
begin
  Result := CheckOptionalTarget(Root, Relative, '', Digest);
end;

procedure QueueAsset(Source, Relative, BeforeHash, AfterHash: string);
var
  Count: Integer;
begin
  if BeforeHash = AfterHash then Exit;
  Count := GetArrayLength(Assets);
  SetArrayLength(Assets, Count + 1);
  Assets[Count].Source := Source;
  Assets[Count].Relative := Relative;
  Assets[Count].BeforeHash := BeforeHash;
  Assets[Count].AfterHash := AfterHash;
end;

function VerifyHudFiles(SourceRoot, GameRoot: string; Status: TOutputProgressWizardPage): string;
var
  Manifest: TArrayOfString;
  Pending: array of TAsset;
  Relative, Source, Original, Expected, Current, Line: string;
  I, TabAt, CurrentCount, Count, Items: Integer;
  Embedded, Selective: Boolean;
  #ifdef EmbeddedHudBytes
  Available, Total: Int64;
  #endif
begin
  Result := '';
  ExtractTemporaryFile('upscaled-hud-checksums.tsv');
  if not LoadStringsFromFile(ExpandConstant('{tmp}\upscaled-hud-checksums.tsv'), Manifest) then
    RaiseException(CustomMessage('AssetImportFailed'));
  Embedded := SourceRoot = '';
  CurrentCount := 0;
  Count := 0;
  Items := GetArrayLength(Manifest);
  SetArrayLength(Pending, Items);
  if not Embedded then SourceRoot := AddBackslash(SourceRoot);
  { The memory tables, textures and minimaps form one set. Preflight the
    entire destination before extracting or queuing any replacements. }
  Status.SetProgress(0, Items);
  for I := 0 to Items - 1 do begin
    Line := Manifest[I];
    if Line = '' then Continue;
    TabAt := Pos(#9, Line);
    if (TabAt < 2) or (Length(Line) <> TabAt + 129) or (Copy(Line, TabAt + 65, 1) <> #9) then
      RaiseException(CustomMessage('AssetImportFailed'));
    Relative := Copy(Line, 1, TabAt - 1);
    Status.SetText(SetupMessage(msgWizardPreparing) + '   ' + IntToStr(I + 1) + ' / ' + IntToStr(Items), Relative);
    Original := Copy(Line, TabAt + 1, 64);
    Expected := Copy(Line, TabAt + 66, 64);
    if not CheckOptionalTarget(GameRoot, Relative, Expected, Current) then begin
      PreserveAsset('HD HUD skipped, missing or unavailable target:', Relative);
      Exit;
    end;
    if Current = Expected then begin
      CurrentCount := CurrentCount + 1;
      Status.SetProgress(I + 1, Items);
      Continue;
    end;
    if Current <> Original then begin
      PreserveAsset('HD HUD skipped, unrecognized local file:', Relative);
      Exit;
    end;
    Pending[Count].Relative := Relative;
    Pending[Count].BeforeHash := Current;
    Pending[Count].AfterHash := Expected;
    Count := Count + 1;
    Status.SetProgress(I + 1, Items);
  end;
  { Avoid expanding the entire archive for small repairs. Extracting the
    whole set in one pass remains faster for a solid-compressed clean install. }
  Selective := Count <= 8;
  if Embedded and (Count > 0) then begin
    #ifdef EmbeddedHudBytes
    if GetSpaceOnDisk64(ExpandConstant('{tmp}'), Available, Total) and (Available < {#EmbeddedHudBytes}) then begin
      if CurrentCount = 0 then begin
        PreserveAsset('HD HUD skipped, insufficient temporary storage:', Pending[0].Relative);
        Exit;
      end;
      Selective := True;
    end;
    #endif
    if not Selective then begin
      Status.SetText(SetupMessage(msgStatusExtractFiles), CustomMessage('AssetTitle'));
      { Inno does not report progress inside this bulk extraction. }
      Status.SetProgress(0, 0);
      ExtractTemporaryFiles('*.hdasset');
    end;
  end;
  for I := 0 to Count - 1 do begin
    Relative := Pending[I].Relative;
    Expected := Pending[I].AfterHash;
    Status.SetText(CustomMessage('AssetTitle') + '   ' + IntToStr(I + 1) + ' / ' + IntToStr(Count), Relative);
    if I = 0 then Status.SetProgress(0, Count);
    if Embedded then begin
      Source := ExpandConstant('{tmp}\') + Expected + '.hdasset';
      if Selective and not FileExists(Source) then ExtractTemporaryFile(Expected + '.hdasset');
    end
    else Source := SourceRoot + Relative;
    if not OptionalDigest(Source, Current) or (Current <> Expected) then begin
      if Embedded then Result := FmtMessage(CustomMessage('WrongHudSource'), [Relative])
      else PreserveAsset('HD HUD skipped, invalid external source:', Relative);
      Exit;
    end;
    Pending[I].Source := Source;
    Status.SetProgress(I + 1, Count);
  end;
  for I := 0 to Count - 1 do
    QueueAsset(Pending[I].Source, Pending[I].Relative, Pending[I].BeforeHash, Pending[I].AfterHash);
  Log('Verified HD interface files already installed: ' + IntToStr(CurrentCount));
  Log('Verified HD interface files queued: ' + IntToStr(Count));
end;

function PrepareHudImport(SourceRoot, GameRoot: string): string;
var
  Status: TOutputProgressWizardPage;
begin
  Status := CreateOutputProgressPage(CustomMessage('AssetTitle'), '');
  Status.Show;
  try
    Result := VerifyHudFiles(SourceRoot, GameRoot, Status);
  finally
    Status.Hide;
  end;
end;

function MissingAssetPath: Boolean;
var
  ErrorCode: LongWord;
begin
  ErrorCode := DLLGetLastError;
  Result := (ErrorCode = 2) or (ErrorCode = 3);
end;

function MovieTarget(GameRoot, Relative: string; var Current: string): Boolean;
var
  Attributes: LongWord;
begin
  Result := False;
  Current := '';
  Attributes := AssetAttributes(ExtractFileDir(GameRoot + Relative));
  if Attributes = $FFFFFFFF then begin
    Result := MissingAssetPath;
    Exit;
  end;
  if (Attributes and $410) <> $10 then Exit;
  if AssetAttributes(GameRoot + Relative) = $FFFFFFFF then Result := MissingAssetPath
  else Result := OptionalTarget(GameRoot, Relative, Current);
end;

function PrepareMovieImport(SourceRoot, GameRoot: string): string;
var
  Match: TFindRec;
  Name, Source, Relative, Expected, Current: string;
  Pal, Valid: Boolean;
begin
  Result := '';
  SourceRoot := AddBackslash(SourceRoot);
  if not FindFirst(SourceRoot + '*.vp6', Match) then begin
    PreserveAsset('No optional VP6 movies found:', 'MOVIES_HD');
    Exit;
  end;
  try
    repeat
      if (Match.Attributes and FILE_ATTRIBUTE_DIRECTORY) = 0 then begin
        Name := Lowercase(Match.Name);
        Source := SourceRoot + Match.Name;
        Pal := Copy(Name, Length(Name) - 7, 8) = '_pal.vp6';
        Valid := Pal or (Copy(Name, Length(Name) - 8, 9) = '_ntsc.vp6');
        if not Valid or not FileExists(GameRoot + 'MOVIES\' + Match.Name) or
          (VerifyReplacementMovie(Source, Ord(Pal)) = 0) then begin
          PreserveAsset('Optional VP6 skipped, invalid file or no local companion:', Match.Name);
          Continue;
        end;
        Relative := 'MOVIES_HD\' + Match.Name;
        if not OptionalDigest(Source, Expected) or
           not MovieTarget(GameRoot, Relative, Current) then begin
          PreserveAsset('Optional VP6 skipped, file unavailable:', Match.Name);
          Continue;
        end;
        QueueAsset(Source, Relative, Current, Expected);
      end;
    until not FindNext(Match);
  finally
    FindClose(Match);
  end;
end;

#ifdef EmbeddedConsolePack
procedure PrepareConsoleEngineImport(GameRoot: string);
var
  Manifest: TArrayOfString;
  I, TabAt: Integer;
  Line, Relative, Original, Expected, Current, Source: string;
  Extracted: Boolean;
begin
  ExtractTemporaryFile('console-engine-checksums.tsv');
  if not LoadStringsFromFile(ExpandConstant('{tmp}\console-engine-checksums.tsv'), Manifest) then
    RaiseException(CustomMessage('AssetImportFailed'));
  Extracted := False;
  for I := 0 to GetArrayLength(Manifest) - 1 do begin
    Line := Manifest[I];
    if Line = '' then Continue;
    TabAt := Pos(#9, Line);
    Relative := Copy(Line, 1, TabAt - 1);
    Original := Copy(Line, TabAt + 1, 64);
    Expected := Copy(Line, TabAt + 66, 64);
    if not OptionalTarget(GameRoot, Relative, Current) then begin
      Log('Kept missing or unavailable engine sound: ' + Relative);
      Continue;
    end;
    if Current = Expected then Continue;
    if Current <> Original then begin
      Log('Kept engine sound outside the supported PC baseline: ' + Relative);
      Continue;
    end;
    if not Extracted then begin
      ExtractTemporaryFiles('*.xgin');
      Extracted := True;
    end;
    Source := ExpandConstant('{tmp}\') + Expected + '.xgin';
    if AssetDigest(Source) <> Expected then
      RaiseException(FmtMessage(CustomMessage('AssetConflict'), [Relative]));
    QueueAsset(Source, Relative, Current, Expected);
    ConsoleEngineAssets := ConsoleEngineAssets + 1;
  end;
end;
#endif

{ Account for new files, rollback snapshots and only the original backups
  that are not yet on disk. Inno's own size estimate covers [Files] only. }
#ifdef ManagerBuild
#include "..\manager\Import.iss"
#endif

function AssetStageBytes(GameRoot: string): Int64;
var
  I: Integer;
  Size: Int64;
begin
  Result := 0;
  for I := 0 to GetArrayLength(Assets) - 1 do begin
    #ifdef ManagerBuild
    if Assets[I].PackageSize > 0 then Size := Assets[I].PackageSize
    else
    #endif
    if not FileSize64(Assets[I].Source, Size) then begin
      Result := -1;
      Exit;
    end;
    Result := Result + Size;
    if Assets[I].BeforeHash <> '' then begin
      if not FileSize64(GameRoot + Assets[I].Relative, Size) then begin
        Result := -1;
        Exit;
      end;
      Result := Result + Size;
      if not FileExists(GameRoot + 'UnlimitedCommunity\BeforeUnlimited\' + Assets[I].Relative) then
        Result := Result + Size;
    end;
  end;
end;

procedure ApplyAssetBudget(Required, Available: Int64);
begin
  Log('Optional staging bytes required: ' + IntToStr(Required) + ', available: ' + IntToStr(Available));
  if Required <= Available then Exit;
  #ifdef ManagerBuild
  if not UseBuiltInGraphics then RaiseException(CustomMessage('PackSpace'));
  #endif
  PreserveAsset('Insufficient space for optional files and their backups. Kept local files:', Assets[0].Relative);
  SetArrayLength(Assets, 0);
  ConsoleEngineAssets := 0;
end;

function CheckAssetSpace(GameRoot: string): Int64;
var
  Available, Total: Int64;
begin
  Result := 0;
  if GetArrayLength(Assets) = 0 then Exit;
  Result := AssetStageBytes(GameRoot);
  if (Result < 0) or not GetSpaceOnDisk64(GameRoot, Available, Total) then begin
    Log('Optional staging size unavailable. Copy and integrity checks remain active.');
    Exit;
  end;
  ApplyAssetBudget(Result, Available);
  if GetArrayLength(Assets) = 0 then Result := 0;
end;

function PrepareAssetImport: string;
var
  #ifdef ManagerBuild
  Required, Available, Total: Int64;
  #endif
  GameRoot: string;
begin
  SetArrayLength(Assets, 0);
  ConsoleEngineAssets := 0;
  PreservedAsset := '';
  Result := '';
  GameRoot := AddBackslash(WizardDirValue);
  try
    #ifdef ManagerBuild
    Result := PreparePackage(GameRoot);
    #else
    #ifdef EmbeddedHudPayload
    if WizardIsTaskSelected('hdhud') then
      Result := PrepareHudImport('', GameRoot)
    else
      Log('HD HUD skipped by user.');
    #else
    if Trim(AssetEdits[0].Text) <> '' then
      Result := PrepareHudImport(Trim(AssetEdits[0].Text), GameRoot);
    #endif
    #ifndef EmbeddedNtscMovies
    if (Result = '') and (Trim(AssetEdits[1].Text) <> '') then
      Result := PrepareMovieImport(Trim(AssetEdits[1].Text), GameRoot);
    #endif
    #endif
    #ifdef EmbeddedConsolePack
    #ifdef ManagerBuild
    if (Result = '') and UseBuiltInGraphics then PrepareConsoleEngineImport(GameRoot);
    #else
    if Result = '' then PrepareConsoleEngineImport(GameRoot);
    #endif
    #endif
    #ifdef ManagerBuild
    if (Result = '') and not UseBuiltInGraphics then begin
      Required := AssetStageBytes(GameRoot);
      if (Required < 0) or not GetSpaceOnDisk64(GameRoot, Available, Total) or
          (Required + Int64(500000000) > Available) then Result := CustomMessage('PackSpace');
    end else
    #endif
    if Result = '' then CheckAssetSpace(GameRoot);
  except
    Log('Asset preparation failed: ' + GetExceptionMessage);
    Result := CustomMessage('AssetImportFailed');
  end;
end;

function SetAssetAttributes(Name: string; Attributes: LongWord): LongWord;
  external 'SetFileAttributesW@kernel32.dll stdcall setuponly';

function StageAsset(Source, Temporary, Expected: string): Boolean;
var
  Attributes: LongWord;
begin
  Result := False;
  if not CopyFile(Source, Temporary, True) then Exit;
  { CopyFile inherits read-only from a source on protected media. Normalize
    only the new staging copy so later updates and rollback remain possible. }
  Attributes := AssetAttributes(Temporary);
  if (Attributes = $FFFFFFFF) or ((Attributes and $410) <> 0) then Exit;
  if ((Attributes and 1) <> 0) and (SetAssetAttributes(Temporary, $80) = 0) then Exit;
  Result := AssetDigest(Temporary) = Expected;
end;

{ Count only copies which passed their digest check. If the byte budget
  becomes unreliable, leave the file name visible without a guessed ratio. }
procedure ConfirmStagedBytes(Status: TOutputProgressWizardPage; Path: string; var Done, Total: Int64);
var
  Size: Int64;
  Position: Integer;
begin
  if Total <= 0 then Exit;
  if not FileSize64(Path, Size) or (Size > Total - Done) then begin
    Total := -1;
    Status.SetProgress(0, 0);
    Exit;
  end;
  Done := Done + Size;
  { The native progress control takes 32-bit integers. Keep the arithmetic
    in Int64 and reserve the last tick until every staging operation succeeds. }
  Position := (Done * 1000) div Total;
  if Position >= 1000 then Position := 999;
  Status.SetProgress(Position, 1000);
end;

procedure ApplyAssetImport;
var
  GameRoot, Stage, Target, Backup, Temporary, Previous, Current, BackupCopy, Failure: string;
  Status: TOutputProgressWizardPage;
  I, Count, Applied: Integer;
  Staged, StageTotal: Int64;
  Flags: LongWord;
  KeepStage: Boolean;
begin
  GameRoot := AddBackslash(WizardDirValue);
  { Recheck after Setup has written the main package. }
  StageTotal := CheckAssetSpace(GameRoot);
  Staged := 0;
  Count := GetArrayLength(Assets);
  if Count = 0 then Exit;
  Stage := GameRoot + 'UnlimitedCommunity\SetupAssets-' + GetDateTimeString('yyyymmddhhnnss', '/', ':');
  if CreateAssetStage(Stage, 0) = 0 then RaiseException(CustomMessage('AssetImportFailed'));
  Applied := 0;
  KeepStage := False;
  Failure := '';
  Status := CreateOutputProgressPage(CustomMessage('AssetTitle'), CustomMessage('AssetProgress'));
  Status.Show;
  try
    try
      // Copy and verify every asset before changing any installed file.
      if StageTotal > 0 then Status.SetProgress(0, 1000)
      else Status.SetProgress(0, 0);
      for I := 0 to Count - 1 do begin
        Status.SetText(SetupMessage(msgWizardPreparing), Assets[I].Relative);
        Target := GameRoot + Assets[I].Relative;
        Temporary := AddBackslash(Stage) + IntToStr(I) + '.new';
        #ifdef ManagerBuild
        if Assets[I].PackageSize > 0 then begin
          if (CopyResourceSlice(PackageHandle, Temporary, Assets[I].PackageOffset, Assets[I].PackageSize) = 0) or
             (AssetDigest(Temporary) <> Assets[I].AfterHash) then
            RaiseException(FmtMessage(CustomMessage('AssetConflict'), [Assets[I].Relative]));
        end else
        #endif
        if not StageAsset(Assets[I].Source, Temporary, Assets[I].AfterHash) then
          RaiseException(FmtMessage(CustomMessage('AssetConflict'), [Assets[I].Relative]));
        ConfirmStagedBytes(Status, Temporary, Staged, StageTotal);
        if Assets[I].BeforeHash <> '' then begin
          Previous := AddBackslash(Stage) + IntToStr(I) + '.old';
          Backup := GameRoot + 'UnlimitedCommunity\BeforeUnlimited\' + Assets[I].Relative;
          if not StageAsset(Target, Previous, Assets[I].BeforeHash) then
            RaiseException(FmtMessage(CustomMessage('BackupFailed'), [Assets[I].Relative]));
          ConfirmStagedBytes(Status, Previous, Staged, StageTotal);
          if not FileExists(Backup) then begin
            BackupCopy := AddBackslash(Stage) + 'backup.new';
            if not ForceDirectories(ExtractFileDir(Backup)) or
              not StageAsset(Previous, BackupCopy, Assets[I].BeforeHash) or
              (MoveAsset(BackupCopy, Backup, 8) = 0) then
              RaiseException(FmtMessage(CustomMessage('BackupFailed'), [Assets[I].Relative]));
            ConfirmStagedBytes(Status, Backup, Staged, StageTotal);
          end;
        end;
      end;
      if (Staged = StageTotal) and (StageTotal > 0) then Status.SetProgress(1000, 1000);
      for I := 0 to Count - 1 do begin
        Status.SetText(CustomMessage('AssetProgress') + '   ' + IntToStr(I + 1) + ' / ' + IntToStr(Count), Assets[I].Relative);
        if I = 0 then Status.SetProgress(0, Count);
        Target := GameRoot + Assets[I].Relative;
        Temporary := AddBackslash(Stage) + IntToStr(I) + '.new';
        #ifdef ManagerBuild
        if not ResourcePathSafe(GameRoot, Assets[I].Relative) then
          RaiseException(FmtMessage(CustomMessage('AssetConflict'), [Assets[I].Relative]));
        #endif
        Flags := ReplaceAndFlush;
        if Assets[I].BeforeHash = '' then begin
          { A new movie must never overwrite a file created after preflight. }
          Flags := 8;
          if not MovieTarget(GameRoot, Assets[I].Relative, Current) then
            RaiseException(FmtMessage(CustomMessage('AssetConflict'), [Assets[I].Relative]));
        end else if not OptionalTarget(GameRoot, Assets[I].Relative, Current) then
          RaiseException(FmtMessage(CustomMessage('AssetConflict'), [Assets[I].Relative]));
        if (Current <> Assets[I].BeforeHash) or not ForceDirectories(ExtractFileDir(Target)) or
          (MoveAsset(Temporary, Target, Flags) = 0) then
          RaiseException(FmtMessage(CustomMessage('AssetConflict'), [Assets[I].Relative]));
        Applied := Applied + 1;
        Status.SetProgress(Applied, Count);
      end;
      #ifdef ManagerBuild
      Log('Verified package assets installed: ' + IntToStr(Applied - ConsoleEngineAssets));
      #else
      Log('Verified HD assets installed: ' + IntToStr(Applied - ConsoleEngineAssets));
      #endif
      if ConsoleEngineAssets > 0 then
        Log('Verified console engine sounds installed: ' + IntToStr(ConsoleEngineAssets));
    except
      Failure := GetExceptionMessage;
      if Failure = '' then Failure := CustomMessage('AssetImportFailed');
      Log('Rolling back ' + IntToStr(Applied) + ' optional files: ' + Failure);
      for I := Applied - 1 downto 0 do begin
        Target := GameRoot + Assets[I].Relative;
        Previous := AddBackslash(Stage) + IntToStr(I) + '.old';
        if not OptionalTarget(GameRoot, Assets[I].Relative, Current) or (Current <> Assets[I].AfterHash) then begin
          KeepStage := True;
          Log('Kept concurrent change during rollback: ' + Assets[I].Relative);
          Continue;
        end;
        if Assets[I].BeforeHash <> '' then begin
          if MoveAsset(Previous, Target, ReplaceAndFlush) = 0 then KeepStage := True;
        end else if not DeleteFile(Target) then KeepStage := True;
      end;
    end;
  finally
    Status.Hide;
    if KeepStage then
      Log('Recovery files retained in ' + Stage)
    else begin
      DeleteFile(AddBackslash(Stage) + 'backup.new');
      for I := 0 to Count - 1 do begin
        DeleteFile(AddBackslash(Stage) + IntToStr(I) + '.new');
        DeleteFile(AddBackslash(Stage) + IntToStr(I) + '.old');
      end;
      RemoveDir(Stage);
    end;
  end;
  { Re-raise outside the nested handler so the post-install event gets the
    original failure and unattended setups return the custom failure code. }
  if Failure <> '' then RaiseException(Failure);
end;

function EnableLargeAddressCopy(Path: string): LongWord;
  external 'EnableLargeAddressCopy@files:unlimited-setup-private.dll stdcall delayload setuponly';

const
  OriginalHash = '80774c2e5d619b4f120b48d4462896fd504c263399d203a238769cffde1d253c';
  EnabledHash = 'bde12bdd158b7f861078ad4527f5a656f34c6068e4a2120f28044f92f0fa158c';

procedure EnableLargeAddressMode;
var
  Root, Target, Stage, Temporary, CurrentHash, BackupName, Backup, BackupCopy: string;
  BackupReady: Boolean;
begin
  if not IsWin64 then Exit;
  Root := AddBackslash(WizardDirValue);
  Target := Root + 'speed.exe';
  if not OptionalTarget(Root, 'speed.exe', CurrentHash) then begin
    Log('Preserved unavailable or read-only speed.exe without changing address mode.');
    Exit;
  end;
  if CurrentHash = EnabledHash then begin
    Log('Large address mode is already enabled.');
    Exit;
  end;
  if CurrentHash <> OriginalHash then begin
    Log('Compatible PC 1.3 variant. Preserved speed.exe without changing address mode.');
    Exit;
  end;
  BackupName := 'UnlimitedCommunity\BeforeUnlimited\speed.exe';
  Backup := Root + BackupName;
  if (AssetAttributes(Root + 'UnlimitedCommunity') and $410) <> $10 then begin
    PreserveAsset('Large address mode skipped, unavailable recovery directory:', BackupName);
    Exit;
  end;
  Stage := Root + 'UnlimitedCommunity\SetupExe-' + GetDateTimeString('yyyymmddhhnnss', '/', ':');
  if CreateAssetStage(Stage, 0) = 0 then begin
    Log('Could not stage large address mode. Original executable retained.');
    Exit;
  end;
  Temporary := AddBackslash(Stage) + 'speed.new';
  BackupCopy := AddBackslash(Stage) + 'backup.new';
  try
    try
      { Publish only a complete, verified backup. Never replace an earlier one. }
      BackupReady := FileExists(Backup);
      if not BackupReady then
        BackupReady := ForceDirectories(ExtractFileDir(Backup)) and
          ((AssetAttributes(ExtractFileDir(Backup)) and $410) = $10) and
          StageAsset(Target, BackupCopy, OriginalHash) and (MoveAsset(BackupCopy, Backup, 8) <> 0);
      if not BackupReady or not CheckOptionalTarget(Root, BackupName, OriginalHash, CurrentHash) or
        (CurrentHash <> OriginalHash) then
        PreserveAsset('Large address mode skipped, invalid or unavailable backup:', BackupName)
      else if not CopyFile(Target, Temporary, True) or (EnableLargeAddressCopy(Temporary) = 0) or
        (VerifyGameDirectory(WizardDirValue) <> 0) or
        not OptionalTarget(Root, 'speed.exe', CurrentHash) or (CurrentHash <> OriginalHash) or
        (MoveAsset(Temporary, Target, ReplaceAndFlush) = 0) then
        Log('Could not enable large address mode. Original executable retained.')
      else
        Log('Enabled large address mode for the verified PC 1.3 executable.');
    except
      Log('Large address mode skipped. Original executable retained. ' + GetExceptionMessage);
    end;
  finally
    DeleteFile(BackupCopy);
    DeleteFile(Temporary);
    RemoveDir(Stage);
  end;
end;

#ifdef StandardBuild
#include "ConsoleTrackImport.iss"
#endif

procedure CurStepChanged(Step: TSetupStep);
begin
  if Step = ssPostInstall then
    try
      ApplyAssetImport;
      #ifdef ManagerBuild
      ReleasePackage;
      #endif
      EnableLargeAddressMode;
      #ifdef StandardBuild
      #ifdef ManagerBuild
      if UseBuiltInGraphics then InstallConsoleTrack;
      #else
      InstallConsoleTrack;
      #endif
      if not WizardSilent then CompleteTransfer;
      #endif
    except
      AssetImportError := True;
      AssetErrorDetail := GetExceptionMessage;
      Log('Post-install step failed: ' + AssetErrorDetail);
      SuppressibleMsgBox(AssetErrorDetail, mbError, MB_OK, IDOK);
    end;
end;

function GetCustomSetupExitCode: Integer;
begin
  Result := 0;
  if AssetImportError then Result := 10;
end;
