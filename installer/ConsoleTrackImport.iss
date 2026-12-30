function StageConsoleTrack(Source, Delta, Output: string): LongWord;
  external 'StageConsoleTrack@files:unlimited-setup-private.dll stdcall delayload setuponly';
function StageConsoleTrackProgress(Source, Delta, Output: string; Callback: LongWord): LongWord;
  external 'StageConsoleTrackProgress@files:unlimited-setup-private.dll stdcall delayload setuponly';

var
  TrackStatus: TOutputProgressWizardPage;
  TrackFeedbackFailed: Boolean;

procedure ReportTrackProgress(Written, Verified, Size: LongWord);
var
  Phase: string;
  Percent: Int64;
begin
  { Never unwind through the native copy or change its result on a UI error. }
  try
    if TrackFeedbackFailed or (TrackStatus = nil) or (Size = 0) then Exit;
    if Verified = 0 then Phase := '1 / 2' else Phase := '2 / 2';
    Percent := (Int64(Written) + Verified) * 100 div (2 * Size);
    TrackStatus.SetText(CustomMessage('InstallingNow') + '   ' + Phase + '   ' + IntToStr(Percent) + '%',
      'TRACKS\STREAML2X6.BUN');
    TrackStatus.SetProgress(Written + Verified, 2 * Size);
  except
    TrackFeedbackFailed := True;
  end;
end;

function GenerateConsoleTrack(Source, Delta, Output: string): Boolean;
var
  Callback: LongWord;
begin
  if WizardSilent then begin
    Result := StageConsoleTrack(Source, Delta, Output) <> 0;
    Exit;
  end;
  TrackStatus := nil;
  TrackFeedbackFailed := False;
  try
    try
      Callback := CreateCallback(@ReportTrackProgress);
      TrackStatus := CreateOutputProgressPage(CustomMessage('InstallingNow'), '');
      TrackStatus.Show;
    except
      Callback := 0;
      Log('Track progress unavailable: ' + GetExceptionMessage);
    end;
    if Callback <> 0 then
      Result := StageConsoleTrackProgress(Source, Delta, Output, Callback) <> 0
    else
      Result := StageConsoleTrack(Source, Delta, Output) <> 0;
  finally
    if TrackStatus <> nil then begin
      try
        TrackStatus.Hide;
      except
        Log('Could not hide track progress: ' + GetExceptionMessage);
      end;
      TrackStatus := nil;
    end;
  end;
end;

procedure InstallConsoleTrack;
var
  Root, Source, Target, Stage, Temporary: string;
begin
  Root := AddBackslash(WizardDirValue);
  Source := Root + 'TRACKS\STREAML2RA.BUN';
  Target := Root + 'TRACKS\STREAML2X6.BUN';
  if FileExists(Target) then begin
    Log('Existing alternate console track retained.');
    Exit;
  end;
  if (AssetAttributes(Root + 'TRACKS') and $400) <> 0 then begin
    PreserveAsset('Optional track skipped, redirected directory:', 'TRACKS');
    Exit;
  end;
  if not FileExists(Source) then begin
    Log('Optional console track skipped: the stock PC track archive is missing.');
    Exit;
  end;
  ExtractTemporaryFile('ConsoleTrack.ups');
  Stage := Root + 'UnlimitedCommunity\SetupTrack-' + GetDateTimeString('yyyymmddhhnnss', '/', ':');
  if CreateAssetStage(Stage, 0) = 0 then begin
    Log('Optional console track skipped: could not create a staging directory.');
    Exit;
  end;
  Temporary := AddBackslash(Stage) + 'track.new';
  try
    if GenerateConsoleTrack(Source, ExpandConstant('{tmp}\ConsoleTrack.ups'), Temporary) and
      (MoveAsset(Temporary, Target, 8) <> 0) then
      Log('Verified optional console track generated from the stock PC track archive.')
    else
      Log('Optional console track skipped: incompatible source archive or write failure.');
  finally
    DeleteFile(Temporary);
    RemoveDir(Stage);
  end;
end;
