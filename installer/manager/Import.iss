{ A catalog is embedded in Manager, never read from the user's ZIP. }
var
  PackageRadio: array[0..2] of TNewRadioButton;
  PackageFile, PackageName: array[1..2] of string;
  PackageLines: array[1..2] of TArrayOfString;
  PackageHandle: LongWord;
  PackageInvalid: Boolean;
  PackageStatus: TOutputProgressWizardPage;

function OpenResourcePackage(Path: string; Size: Int64; Expected: string; Callback: LongWord): LongWord;
  external 'OpenResourcePackage@files:unlimited-setup-private.dll stdcall delayload setuponly';
function CopyResourceSlice(Handle: LongWord; Dest: string; Offset, Size: Int64): LongWord;
  external 'CopyResourceSlice@files:unlimited-setup-private.dll stdcall delayload setuponly';
function CloseResourceHandle(Handle: LongWord): LongWord;
  external 'CloseHandle@kernel32.dll stdcall setuponly';

procedure ReleasePackage;
begin
  if PackageHandle <> 0 then CloseResourceHandle(PackageHandle);
  PackageHandle := 0;
end;

function WantPure: Boolean;
begin
  Result := PackageRadio[1].Checked;
end;

function WantXtreme: Boolean;
begin
  Result := PackageRadio[2].Checked;
end;

function UseBuiltInGraphics: Boolean;
begin
  Result := PackageRadio[0].Checked;
end;

function TakeField(var Line: string): string;
var
  P: Integer;
begin
  P := Pos('|', Line);
  if P = 0 then RaiseException(CustomMessage('PackInvalid'));
  Result := Copy(Line, 1, P - 1);
  Delete(Line, 1, P);
end;

function CatalogNumber(Value: string): Int64;
var
  I: Integer;
begin
  if (Length(Value) < 1) or (Length(Value) > 16) then RaiseException(CustomMessage('PackInvalid'));
  Result := 0;
  for I := 1 to Length(Value) do begin
    if (Value[I] < '0') or (Value[I] > '9') then RaiseException(CustomMessage('PackInvalid'));
    Result := Result * 10 + (Ord(Value[I]) - 48);
  end;
end;

function PackageMatches(Index: Integer; Path: string): Boolean;
var
  Size: Int64;
  Header: string;
begin
  Header := PackageLines[Index][0];
  Result := FileSize64(Path, Size) and (Size = CatalogNumber(TakeField(Header)));
end;

function AttachPackage(Path: string): Boolean;
var
  I: Integer;
begin
  Result := False;
  for I := 1 to 2 do
    if PackageMatches(I, Path) then begin
      PackageFile[I] := Path;
      PackageRadio[I].Enabled := True;
      PackageRadio[I].Checked := True;
      Result := True;
      Exit;
    end;
end;

procedure BrowsePackage(Sender: TObject);
var
  Path: string;
begin
  Path := '';
  if GetOpenFileName(CustomMessage('Customize'), Path, ExpandConstant('{src}'),
      'Unlimited (*.zip)|*.zip', 'zip') then begin
    PackageInvalid := not AttachPackage(Path);
    if PackageInvalid then begin
      PackageRadio[0].Checked := True;
      PackageInvalid := False;
      MsgBox(CustomMessage('PackInvalid'), mbError, MB_OK);
    end;
  end;
end;

procedure ReportPackageProgress(DoneKiB, TotalKiB: LongWord);
begin
  try
    PackageStatus.SetProgress(DoneKiB, TotalKiB);
  except
    Log('Package progress unavailable.');
  end;
end;

{ Check every existing parent, including when the final target is absent. }
function ResourcePathSafe(Root, Relative: string): Boolean;
var
  Path: string;
  Attr: LongWord;
begin
  Result := False;
  Path := Root + Relative;
  while Length(Path) > Length(Root) do begin
    Attr := AssetAttributes(Path);
    if Attr = $FFFFFFFF then begin
      if not MissingAssetPath then Exit;
    end else if ((Attr and $400) <> 0) or
      (((Attr and $10) <> 0) = (Path = Root + Relative)) then Exit;
    Path := ExtractFileDir(Path);
  end;
  Result := True;
end;

function PreparePackage(Root: string): string;
var
  Index, I, First, N, Items: Integer;
  Header, Line, Kind, Group, Relative, Before, Expected, Current, Conflict, Pair: string;
  Size, Offset: Int64;
  Callback: LongWord;
  Skip: Boolean;
begin
  ReleasePackage;
  Result := CustomMessage('PackInvalid');
  if PackageInvalid or (Ord(UseBuiltInGraphics) + Ord(WantPure) + Ord(WantXtreme) <> 1) then Exit;
  if UseBuiltInGraphics then begin
    Result := '';
    Exit;
  end;
  if WantPure then Index := 1 else Index := 2;
  if WantPure and FileExists(Root + 'GLOBAL\UnlimitedTextures.bin') then begin
    Result := CustomMessage('PackConflict');
    Exit;
  end;
  if not PackageMatches(Index, PackageFile[Index]) then Exit;
  Header := PackageLines[Index][0];
  Size := CatalogNumber(TakeField(Header));
  PackageStatus := CreateOutputProgressPage(CustomMessage('Customize'), SetupMessage(msgWizardPreparing));
  PackageStatus.Show;
  try
    PackageStatus.SetText(SetupMessage(msgWizardPreparing), PackageName[Index]);
    Callback := 0;
    if not WizardSilent then Callback := CreateCallback(@ReportPackageProgress);
    PackageHandle := OpenResourcePackage(PackageFile[Index], Size, Header, Callback);
    if PackageHandle = 0 then Exit;
    Log('Verified resource package: ' + PackageName[Index] + ' ' + Header);
    Group := '';
    Skip := False;
    First := 0;
    Items := GetArrayLength(PackageLines[Index]);
    for I := 1 to Items - 1 do begin
      Line := PackageLines[Index][I];
      if Line = '' then Continue;
      Kind := TakeField(Line);
      Relative := TakeField(Line);
      Before := TakeField(Line);
      Expected := TakeField(Line);
      Offset := CatalogNumber(TakeField(Line));
      Size := CatalogNumber(Line);
      Pair := Kind;
      if Kind = 'engine' then Pair := Relative;
      if Kind = 'movies' then Pair := Lowercase(ChangeFileExt(ExtractFileName(Relative), '.vp6'));
      if Pair <> Group then begin
        First := GetArrayLength(Assets);
        Group := Pair;
        Skip := (Kind = 'movies') and not FileExists(Root + 'MOVIES\' + Pair);
      end;
      if Skip then Continue;
      PackageStatus.SetText(PackageName[Index], Relative);
      PackageStatus.SetProgress(I, Items);
      Current := '';
      Conflict := '';
      if not ResourcePathSafe(Root, Relative) or
         not ResourcePathSafe(Root, 'UnlimitedCommunity\BeforeUnlimited\' + Relative) then
        Conflict := Relative
      else if FileExists(Root + Relative) then begin
        if not CheckOptionalTarget(Root, Relative, Expected, Current) then Conflict := Relative
        else if Current = Expected then Continue
        else if Current <> Before then Conflict := Relative;
      end else if Before <> '-' then Conflict := Relative;
      if Conflict <> '' then begin
        if Kind = 'engine' then begin
          Log('Kept missing or modified engine sound: ' + Relative);
          Continue;
        end;
        if (Kind = 'hud') or (Kind = 'cars') or (Kind = 'movies') or (Kind = 'music') then begin
          SetArrayLength(Assets, First);
          PreserveAsset('Kept complete local group ' + Group + ' due to conflict:', Relative);
          Skip := True;
          Continue;
        end;
        Result := FmtMessage(CustomMessage('AssetConflict'), [Relative]);
        Exit;
      end;
      N := GetArrayLength(Assets);
      QueueAsset('', Relative, Current, Expected);
      Assets[N].PackageOffset := Offset;
      Assets[N].PackageSize := Size;
      if Kind = 'engine' then ConsoleEngineAssets := ConsoleEngineAssets + 1;
    end;
    { The profile is the final transaction entry. A failed import leaves the
      previous profile in effect. Never remove a player's older road or film files. }
    Relative := 'UnlimitedCommunity\Resources.ini';
    if not ResourcePathSafe(Root, Relative) or
       not ResourcePathSafe(Root, 'UnlimitedCommunity\BeforeUnlimited\' + Relative) then Exit;
    Current := '';
    if FileExists(Root + Relative) and not OptionalTarget(Root, Relative, Current) then Exit;
    Line := ExpandConstant('{tmp}\Resources.ini');
    if not SaveStringToFile(Line, '[Resources]' + #13#10 + 'Pure360=' + IntToStr(Ord(WantPure)) + #13#10, False) then Exit;
    QueueAsset(Line, Relative, Current, AssetDigest(Line));
    Log('Package resources queued: ' + IntToStr(GetArrayLength(Assets)));
    Result := '';
  finally
    PackageStatus.Hide;
    if Result <> '' then ReleasePackage;
  end;
end;
