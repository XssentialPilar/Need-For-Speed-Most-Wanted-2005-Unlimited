type
  TVehicleArchive = record
    Relative: string;
    StockHash: string;
    NeedsInstall: Boolean;
  end;

var
  VehicleArchives: array of TVehicleArchive;
  VehicleArchivesCompatible: Boolean;

function VehicleFileAttributes(Name: string): LongWord;
  external 'GetFileAttributesW@kernel32.dll stdcall setuponly';

function VehiclePathIsRedirected(Name: string): Boolean;
var
  Attributes: LongWord;
begin
  Attributes := VehicleFileAttributes(Name);
  Result := (Attributes <> $FFFFFFFF) and ((Attributes and $400) <> 0);
end;

procedure PrepareVehicleArchives;
var
  Lines: TArrayOfString;
  I, Separator: Integer;
  Root, Entry, Relative, StockHash, InstalledHash, Target, Digest: string;
begin
  VehicleArchivesCompatible := False;
  ExtractTemporaryFile('vehicle-archives.txt');
  if not LoadStringsFromFile(ExpandConstant('{tmp}\vehicle-archives.txt'), Lines) then
    RaiseException('The vehicle archive checklist could not be read.');
  Root := AddBackslash(WizardDirValue);
  SetArrayLength(VehicleArchives, GetArrayLength(Lines));
  for I := 0 to GetArrayLength(Lines) - 1 do begin
    Entry := Lines[I];
    Separator := Pos('|', Entry);
    Relative := Copy(Entry, 1, Separator - 1);
    Delete(Entry, 1, Separator);
    Separator := Pos('|', Entry);
    StockHash := Copy(Entry, 1, Separator - 1);
    InstalledHash := Copy(Entry, Separator + 1, Length(Entry));
    if (Relative = '') or (Length(StockHash) <> 64) or (Length(InstalledHash) <> 64) then
      RaiseException('The vehicle archive checklist is invalid.');
    Target := Root + Relative;
    if VehiclePathIsRedirected(Root + 'CARS') or VehiclePathIsRedirected(ExtractFileDir(Target)) or
       VehiclePathIsRedirected(Target) then begin
      Log('Vehicle remaster skipped because a vehicle path is redirected. ' + Relative);
      Exit;
    end;
    Digest := AssetDigest(Target);
    if (CompareText(Digest, StockHash) <> 0) and (CompareText(Digest, InstalledHash) <> 0) then begin
      Log('Vehicle remaster skipped because a vehicle archive is missing or locally modified. ' + Relative);
      Exit;
    end;
    VehicleArchives[I].Relative := Relative;
    VehicleArchives[I].StockHash := StockHash;
    VehicleArchives[I].NeedsInstall := CompareText(Digest, InstalledHash) <> 0;
  end;
  VehicleArchivesCompatible := True;
  Log('Vehicle remaster has a compatible set of archives.');
end;

function NeedsVehicleArchive(Index: Integer): Boolean;
begin
  Result := False;
  if VehicleArchivesCompatible then
    Result := VehicleArchives[Index].NeedsInstall;
end;

procedure BackupVehicleArchive(Index: Integer);
var
  Name, Target: string;
begin
  Name := VehicleArchives[Index].Relative;
  Target := AddBackslash(WizardDirValue) + Name;
  if CompareText(AssetDigest(Target), VehicleArchives[Index].StockHash) <> 0 then
    RaiseException('A vehicle archive changed during setup. ' + Name);
  BackupOriginal(Name);
end;
