{ Standard Edition. Retain Inno's page routing, accelerator keys and task state. }
const
  GoldInk = $0063C8FA;
  PaperInk = $00E6F1F7;
  MutedInk = $00C9CFCA;
var
  SceneName: string;
  ArtworkDisabled: Boolean;
  StepNumber, CheckStatus, ProgressText, EditionLabel: TNewStaticText;
  CheckButton, FilmBrowse, FolderButton, NotesButton: TNewButton;
  PreviousDirChange: TNotifyEvent;
  TachStrip: TBitmapImage;
  MeterGoal, MeterDrawn, MeterFades: Integer;
  MeterTimer, MeterCallback: LongWord;
  MeterBusy, MeterStarted: Boolean;

function LayoutX(N: Integer): Integer;
begin
  Result := MulDiv(WizardForm.ClientWidth, N, 1600);
end;

function LayoutY(N: Integer): Integer;
begin
  Result := MulDiv(WizardForm.ClientHeight, N, 1000);
end;

procedure StyleText(L: TNewStaticText; Size: Integer; Ink: TColor; Strong: Boolean);
begin
  L.StyleElements := [seClient, seBorder];
  L.Font.Name := 'Segoe UI';
  L.Font.Size := Size;
  if Strong then L.Font.Style := [fsBold] else L.Font.Style := [];
  if IsDarkInstallMode then L.Font.Color := Ink else L.Font.Color := clWindowText;
  L.ShowAccelChar := False;
end;

function RenderStudioMeter(W,H,Value,Pulse: Integer): Integer;
  external 'RenderStudioMeter@files:unlimited-setup-private.dll stdcall delayload setuponly';
function StartMeterTimer(Wnd, ID, Interval, Callback: LongWord): LongWord;
  external 'SetTimer@user32.dll stdcall setuponly';
function StopMeterTimer(Wnd, ID: LongWord): Boolean;
  external 'KillTimer@user32.dll stdcall setuponly';
function ClientAnimation(Action, Param: LongWord; var Value: LongWord; Flags: LongWord): Boolean;
  external 'SystemParametersInfoW@user32.dll stdcall setuponly';

procedure PaintMeter(Value, Pulse: Integer);
var
  Frame: Integer;
begin
  if ArtworkDisabled or not TachStrip.Visible then Exit;
  Frame := RenderStudioMeter(TachStrip.Width,TachStrip.Height,Value,Pulse);
  if Frame = 0 then RaiseException('Meter surface unavailable');
  { TBitmap owns the DIB after assignment and releases the previous frame. }
  TachStrip.Bitmap.Handle := Frame;
  TachStrip.Bitmap.AlphaFormat := afPremultiplied;
  TachStrip.Invalidate;
end;

procedure EndMeter;
begin
  if MeterTimer <> 0 then begin
    StopMeterTimer(0,MeterTimer);
    MeterTimer := 0;
  end;
end;

procedure PlainMeter;
begin
  EndMeter;
  TachStrip.Visible := False;
  WizardForm.ProgressGauge.Visible := True;
end;

procedure AdvanceMeter;
var
  Pulse, Delta: Integer;
begin
  if MeterDrawn < MeterGoal then begin
    Delta := (MeterGoal-MeterDrawn+2) div 3;
    MeterDrawn := MeterDrawn + Delta;
    MeterFades := 24;
  end else if MeterFades > 0 then
    MeterFades := MeterFades-1
  else Exit;
  Pulse := MeterFades;
  PaintMeter(MeterDrawn,Pulse);
end;

procedure MeterFrame(Wnd, Msg, TimerID, Time: LongWord);
begin
  if (MeterTimer = 0) or (MeterTimer <> TimerID) or MeterBusy then Exit;
  MeterBusy := True;
  try
    try
      AdvanceMeter;
    except
      PlainMeter;
    end;
  finally
    MeterBusy := False;
  end;
end;

procedure SetMeter(Value: Integer);
begin
  if Value <= MeterGoal then Exit;
  if (MeterGoal < 0) or (Value div 10 <> MeterGoal div 10) then
    ProgressText.Caption := IntToStr(Value div 10) + '%';
  MeterGoal := Value;
  if (MeterTimer = 0) and TachStrip.Visible then begin
    MeterDrawn := Value;
    try
      PaintMeter(Value,0);
    except
      PlainMeter;
    end;
  end;
end;

procedure BeginMeter;
var
  Animations: LongWord;
begin
  EndMeter;
  MeterStarted := True;
  MeterGoal := -1;
  MeterDrawn := 0;
  MeterFades := 0;
  TachStrip.Visible := not ArtworkDisabled;
  WizardForm.ProgressGauge.Visible := ArtworkDisabled;
  SetMeter(0);
  { Respect Windows' reduced-motion setting. The timer animates the light
    only up to the last reported value. It never advances the counter. }
  Animations := 0;
  if TachStrip.Visible and not WizardSilent and
     ClientAnimation($1042,0,Animations,0) and (Animations <> 0) then begin
    if MeterCallback = 0 then MeterCallback := CreateCallback(@MeterFrame);
    MeterTimer := StartMeterTimer(0,0,33,MeterCallback);
  end;
end;

procedure CompleteTransfer;
begin
  EndMeter;
  if not AssetImportError then SetMeter(1000);
end;

procedure DeinitializeSetup;
begin
  #ifdef ManagerBuild
  ReleasePackage;
  #endif
  EndMeter;
end;

function CopyLine(Parent: TWinControl; Value: string; X, Y, W, Size: Integer;
                  Ink: TColor; Strong: Boolean): TNewStaticText;
begin
  Result := TNewStaticText.Create(WizardForm);
  Result.Parent := Parent;
  Result.AutoSize := False;
  Result.WordWrap := True;
  StyleText(Result, Size, Ink, Strong);
  Result.Caption := Value;
  Result.SetBounds(X, Y, W, ScaleY(18));
  Result.AdjustHeight;
end;

function ActionButton(Parent: TWinControl; Value: string; X,Y,W: Integer;
                      Handler: TNotifyEvent): TNewButton;
begin
  Result := TNewButton.Create(WizardForm);
  Result.Parent := Parent;
  Result.Caption := Value;
  Result.SetBounds(X, Y, W, ScaleY(28));
  Result.OnClick := Handler;
end;

procedure LoadScene(Name: string);
var
  Images: array of TGraphic;
  NewScene: TPngImage;
begin
  #ifndef StudioPreview
  if WizardSilent then Exit;
  #endif
  if ArtworkDisabled or (SceneName = Name) then Exit;
  try
    NewScene := TPngImage.Create;
    try
      if not FileExists(ExpandConstant('{tmp}\') + Name) then ExtractTemporaryFile(Name);
      NewScene.LoadFromFile(ExpandConstant('{tmp}\') + Name);
      Images := [NewScene];
      WizardSetBackImage(Images, True, True, 255);
      SceneName := Name;
    finally
      NewScene.Free;
    end;
  except
    Log('Setup artwork unavailable: ' + GetExceptionMessage);
    ArtworkDisabled := True;
    if SceneName <> '' then begin
      SceneName := '';
      WizardSetBackImage([], True, True, 255);
    end;
  end;
end;

procedure ShowGameStatus(ErrorText: string);
begin
  if ErrorText = '' then begin
    CheckStatus.Font.Color := $00B4E895;
    CheckStatus.Caption := CustomMessage('ValidGame');
  end else begin
    CheckStatus.Font.Color := $0083B2FF;
    CheckStatus.Caption := ErrorText;
  end;
  if not IsDarkInstallMode then CheckStatus.Font.Color := clWindowText;
  CheckStatus.AdjustHeight;
end;

procedure FolderEdited(Sender: TObject);
begin
  if PreviousDirChange <> nil then PreviousDirChange(Sender);
  CheckStatus.Caption := '';
end;

procedure InspectFolder(Sender: TObject);
begin
  ShowGameStatus(GameError(Trim(WizardForm.DirEdit.Text)));
end;

procedure OpenInstalledFolder(Sender: TObject);
var
  Code: Integer;
begin
  if not ShellExecAsOriginalUser('open', ExpandConstant('{app}'), '', '', SW_SHOWNORMAL, ewNoWait, Code) then
    MsgBox(SysErrorMessage(Code), mbError, MB_OK);
end;

procedure ReadHighlights(Sender: TObject);
begin
  #ifdef ManagerBuild
  MsgBox(CustomMessage('PackNews'), mbInformation, MB_OK);
  #else
  MsgBox(CustomMessage('Highlights'), mbInformation, MB_OK);
  #endif
end;

#ifdef ManagerBuild
#include "..\manager\Picker.iss"
#endif

procedure InitializeWizard;
var
  X,W,Y,B,BodyH,FontSize: Integer;
  #ifndef ManagerBuild
  FilmNote, Title: TNewStaticText;
  #endif
begin
  X := LayoutX(80);
  W := LayoutX(874);
  Y := LayoutY(300);
  BodyH := LayoutY(805) - Y;
  FontSize := 10;
  ArtworkDisabled := not IsDarkInstallMode;
  with WizardForm do begin
    MainPanel.Visible := False;
    Bevel.Visible := False;
    Bevel1.Visible := False;
    InnerNotebook.SetBounds(X, Y, W, BodyH);
    PageNameLabel.Parent := InnerPage;
    PageNameLabel.SetBounds(X,LayoutY(174),W,LayoutY(107));
    StyleText(PageNameLabel, 20, PaperInk, True);
    StepNumber := CopyLine(InnerPage, '', LayoutX(705),LayoutY(76),LayoutX(230),10,GoldInk,True);
    StepNumber.Alignment := taRightJustify;
    StepNumber.Font.Name := 'Consolas';

    #ifdef ManagerBuild
    EditionLabel := CopyLine(WizardForm,'UNLIMITED MANAGER    /    1.1.2',X,LayoutY(909),LayoutX(630),9,MutedInk,True);
    #else
    EditionLabel := CopyLine(WizardForm,'STANDARD EDITION    /    1.1.1',X,LayoutY(909),LayoutX(551),9,MutedInk,True);
    #endif
    EditionLabel.Font.Name := 'Consolas';
    WelcomeLabel1.Visible := False;
    WelcomeLabel2.SetBounds(X, LayoutY(584), LayoutX(593), LayoutY(170));
    WelcomeLabel2.Caption := CustomMessage('WelcomeLead');
    StyleText(WelcomeLabel2,10,PaperInk,False);
    WelcomeLabel2.AdjustHeight;
    B := CalculateButtonWidth([CustomMessage('ReviewChanges'),CustomMessage('OpenFolder')]) + ScaleX(16);
    NotesButton := ActionButton(WelcomePage,CustomMessage('ReviewChanges'), X,LayoutY(752),B,@ReadHighlights);

    SelectDirBitmapImage.Visible := False;
    SelectDirLabel.Visible := False;
    SelectDirBrowseLabel.Caption := CustomMessage('PickRoot');
    SelectDirBrowseLabel.SetBounds(0,0,W,ScaleY(36));
    StyleText(SelectDirBrowseLabel,FontSize,PaperInk,False);
    SelectDirBrowseLabel.AdjustHeight;
    B := CalculateButtonWidth([DirBrowseButton.Caption]) + ScaleX(10);
    Y := SelectDirBrowseLabel.Top + SelectDirBrowseLabel.Height + ScaleY(12);
    DirEdit.SetBounds(0,Y+ScaleY(3),W-B-ScaleX(8),ScaleY(24));
    DirBrowseButton.SetBounds(W-B,Y,B,ScaleY(28));
    CheckButton := ActionButton(SelectDirPage,CustomMessage('CheckGame'),0,Y+ScaleY(46),
      CalculateButtonWidth([CustomMessage('CheckGame')])+ScaleX(10),@InspectFolder);
    CheckStatus := CopyLine(SelectDirPage,'',0,Y+ScaleY(84),W,10,GoldInk,True);
    DiskSpaceLabel.SetBounds(0,BodyH-ScaleY(36),W,ScaleY(35));
    StyleText(DiskSpaceLabel,9,MutedInk,False);
    PreviousDirChange := DirEdit.OnChange;
    DirEdit.OnChange := @FolderEdited;

    SelectTasksLabel.Visible := False;
    #ifdef ManagerBuild
    InitializePackages(W,BodyH,B);
    #else
    TasksList.SetBounds(0,0,W,ScaleY(48));
    Title := CopyLine(SelectTasksPage,CustomMessage('OptionalFilms'),0,ScaleY(70),W,11,GoldInk,True);
    FilmNote := CopyLine(SelectTasksPage,CustomMessage('KeepMovies'),0,Title.Top+Title.Height+ScaleY(6),W,FontSize,PaperInk,False);
    Y := FilmNote.Top+FilmNote.Height+ScaleY(10);
    AssetEdits[1] := TNewEdit.Create(WizardForm);
    AssetEdits[1].Parent := SelectTasksPage;
    AssetEdits[1].SetBounds(0,Y+ScaleY(3),W-B-ScaleX(8),ScaleY(24));
    AssetEdits[1].Text := ExpandConstant('{param:HDMOVIES|}');
    Title.FocusControl := AssetEdits[1];
    FilmBrowse := ActionButton(SelectTasksPage,DirBrowseButton.Caption,W-B,Y,B,@BrowseAssetFolder);
    FilmBrowse.Tag := 1;
    #endif
    ReadyLabel.Visible := False;
    ReadyMemo.SetBounds(0,0,W,BodyH-ScaleY(68));
    ReadyMemo.ScrollBars := ssVertical;
    ReadyMemo.WordWrap := True;
    CopyLine(ReadyPage,CustomMessage('ReadySafe'),0,BodyH-ScaleY(57),W,9,MutedInk,False);
    StatusLabel.SetBounds(0,0,W,ScaleY(32));
    FilenameLabel.SetBounds(0,ScaleY(38),W,ScaleY(22));
    ProgressGauge.SetBounds(0,ScaleY(80),W,ScaleY(22));
    ProgressGauge.Visible := ArtworkDisabled;
    TachStrip := TBitmapImage.Create(WizardForm);
    TachStrip.Parent := InstallingPage;
    TachStrip.Visible := not ArtworkDisabled;
    TachStrip.AutoSize := False;
    TachStrip.SetBounds(0,ScaleY(80)-ScaleY(6),W,ScaleY(22)+2*ScaleY(6));
    TachStrip.BackColor := clNone;
    ProgressText := CopyLine(InstallingPage,'0%',0,ScaleY(120),W,18,GoldInk,True);
    StyleText(StatusLabel,FontSize,PaperInk,True);
    StyleText(FilenameLabel,9,MutedInk,False);
    FolderButton := ActionButton(FinishedPage,CustomMessage('OpenFolder'),X,LayoutY(729),
      CalculateButtonWidth([CustomMessage('OpenFolder')])+ScaleX(16),@OpenInstalledFolder);
  end;
end;

function UpdateReadyMemo(Space, NewLine, UserInfoInfo, DirInfo, TypeInfo, ComponentsInfo,
                         GroupInfo, TasksInfo: string): string;
begin
  Result := DirInfo;
  #ifdef ManagerBuild
  Result := Result + NewLine + NewLine;
  if UseBuiltInGraphics then Result := Result + CustomMessage('Essentials');
  if WantPure then Result := Result + PackageName[1] + NewLine + Space + PackageFile[1];
  if WantXtreme then Result := Result + PackageName[2] + NewLine + Space + PackageFile[2];
  #else
  if TasksInfo <> '' then Result := Result + NewLine + NewLine + TasksInfo;
  if Trim(AssetEdits[1].Text) <> '' then
    Result := Result + NewLine + NewLine + CustomMessage('OptionalFilms') + NewLine +
      Space + Trim(AssetEdits[1].Text);
  #endif

end;

procedure CurInstallProgressChanged(CurProgress, MaxProgress: Integer);
var
  Completed: Int64;
begin
  #ifndef StudioPreview
  if WizardSilent then Exit;
  #endif
  if (MaxProgress <= 0) or (CurProgress < 0) then Exit;
  Completed := CurProgress;
  Completed := (Completed * 1000) div MaxProgress;
  { Inno finishes copying before the optional files have been committed. }
  if Completed > 999 then Completed := 999;
  SetMeter(Completed);
end;

procedure CurPageChanged(PageID: Integer);
var
  B, Y, R: Integer;
  Heading, Sub: string;
begin
  if PageID <> wpInstalling then EndMeter;
  with WizardForm do begin
    B := CalculateButtonWidth([NextButton.Caption, BackButton.Caption, CancelButton.Caption]) + ScaleX(12);
    if B < ScaleX(94) then B := ScaleX(94);
    R := ClientWidth - LayoutX(80);
    Y := LayoutY(934) - ScaleY(15);
    CancelButton.SetBounds(R-B,Y,B,ScaleY(30));
    CancelButton.BringToFront;
    if CancelButton.Visible then R := R - B - ScaleX(10);
    NextButton.SetBounds(R-B,Y,B,ScaleY(30));
    BackButton.SetBounds(R-B*2-ScaleX(10),Y,B,ScaleY(30));
    NextButton.BringToFront;
    BackButton.BringToFront;
    if PageID = wpWelcome then begin
      LoadScene('garage.png');
      WelcomeLabel1.Visible := ArtworkDisabled;
      if ArtworkDisabled then begin
        #ifdef ManagerBuild
        WelcomeLabel1.Caption := 'Need for Speed Most Wanted 2005' + #13#10 + 'Unlimited Manager';
        #else
        WelcomeLabel1.Caption := 'Need for Speed Most Wanted 2005' + #13#10 + 'Unlimited Standard Edition';
        #endif
        WelcomeLabel1.SetBounds(LayoutX(80),LayoutY(222),LayoutX(1440),LayoutY(300));
        StyleText(WelcomeLabel1,20,PaperInk,True);
        WelcomeLabel1.AdjustHeight;
      end;
      WelcomeLabel2.Caption := CustomMessage('WelcomeLead');
      WelcomeLabel2.AdjustHeight;
      Exit;
    end;
    if PageID = wpFinished then begin
      LoadScene('grid.png');
      Heading := CustomMessage('InstallDone');
      Sub := CustomMessage('StartGame');
      if AssetImportError then begin
        Heading := CustomMessage('InstallStopped');
        Sub := AssetErrorDetail;
        if Sub = '' then Sub := CustomMessage('AssetImportFailed');
      end else if PreservedAsset <> '' then
        Sub := Sub + #13#10#13#10 +
          FmtMessage(CustomMessage('OptionalSkipped'),[MinimizePathName(PreservedAsset,FinishedLabel.Font,LayoutX(560))]);
      FinishedHeadingLabel.SetBounds(LayoutX(80),LayoutY(211),LayoutX(580),LayoutY(144));
      FinishedHeadingLabel.Caption := Heading;
      StyleText(FinishedHeadingLabel,18,GoldInk,True);
      FinishedHeadingLabel.AdjustHeight;
      Y := FinishedHeadingLabel.Top+FinishedHeadingLabel.Height+ScaleY(14);
      FinishedLabel.SetBounds(LayoutX(80),Y,LayoutX(595),LayoutY(705)-Y);
      FinishedLabel.Caption := Sub;
      StyleText(FinishedLabel,10,PaperInk,False);
      FinishedLabel.AdjustHeight;
      if FinishedLabel.Top + FinishedLabel.Height + ScaleY(8) > FolderButton.Top then begin
        FinishedLabel.Font.Size := 9;
        FinishedLabel.AdjustHeight;
      end;
      if AssetImportError and (FinishedLabel.Top+FinishedLabel.Height > LayoutY(842)) then begin
        FinishedLabel.Caption := CustomMessage('InstallStopped');
        FinishedLabel.AdjustHeight;
      end;
      FolderButton.Visible := not AssetImportError;
      Exit;
    end;
    LoadScene('workshop.png');
    Heading := PageNameLabel.Caption;
    case PageID of
      wpSelectDir: begin
        Heading := CustomMessage('GameFolder');
        StepNumber.Caption := '01   /   03';
        #ifndef StudioPreview
        if not WizardSilent then InspectFolder(nil);
        #else
        InspectFolder(nil);
        #endif
      end;
      wpSelectTasks: begin
        Heading := CustomMessage('Customize');
        StepNumber.Caption := '02   /   03';
      end;
      wpReady: begin
        Heading := CustomMessage('Summary');
        StepNumber.Caption := '03   /   03';
      end;
      wpInstalling: begin
        Heading := CustomMessage('InstallingNow');
        StepNumber.Caption := '';
        #ifndef StudioPreview
        if not WizardSilent and not MeterStarted then BeginMeter;
        #else
        BeginMeter;
        #endif
      end;
    else
      StepNumber.Caption := '';
    end;
    StepNumber.AdjustHeight;
    PageNameLabel.Caption := Heading;
    PageNameLabel.AdjustHeight;
  end;
end;
