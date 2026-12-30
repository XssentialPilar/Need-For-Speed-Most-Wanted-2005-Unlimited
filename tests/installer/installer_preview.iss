{ Included only in the isolated preview build made by preview_installer.ps1. }
type
  TPreviewRect = record
    L, T, R, B: Integer;
  end;

function MeasureCaption(DC: Integer; Text: string; Count: Integer; var Bounds: TPreviewRect; Flags: Integer): Integer;
  external 'DrawTextW@user32.dll stdcall';
function SaveDC(DC: Integer): Integer; external 'SaveDC@gdi32.dll stdcall';
function RestoreDC(DC, State: Integer): Boolean; external 'RestoreDC@gdi32.dll stdcall';
function SetViewportOrgEx(DC, X, Y, Prev: Integer): Boolean; external 'SetViewportOrgEx@gdi32.dll stdcall';
function IntersectClipRect(DC, L, T, R, B: Integer): Integer; external 'IntersectClipRect@gdi32.dll stdcall';
function CreateCompatibleDC(DC: Integer): Integer; external 'CreateCompatibleDC@gdi32.dll stdcall';
function CreateCompatibleBitmap(DC, W, H: Integer): Integer; external 'CreateCompatibleBitmap@gdi32.dll stdcall';
function SelectObject(DC, Obj: Integer): Integer; external 'SelectObject@gdi32.dll stdcall';
function DeleteObject(Obj: Integer): Boolean; external 'DeleteObject@gdi32.dll stdcall';
function DeleteDC(DC: Integer): Boolean; external 'DeleteDC@gdi32.dll stdcall';
function BitBlt(DC, X, Y, W, H, Source, SX, SY, ROP: Integer): Boolean; external 'BitBlt@gdi32.dll stdcall';

procedure CheckCaption(DC: Integer; C: TWinControl; Font: TFont; Kind, Text: string;
    Flags, HorizontalMargin, VerticalMargin: Integer);
var
  Old: Integer;
  Bounds: TPreviewRect;
  Info: string;
begin
  if Text = '' then Exit;
  Bounds.L := 0;
  Bounds.T := 0;
  Bounds.R := C.ClientWidth - HorizontalMargin;
  Bounds.B := 0;
  Old := SelectObject(DC, Font.Handle);
  if Old = 0 then RaiseException('Could not select ' + Font.Name);
  try
    { DT_CALCRECT, DT_EXPANDTABS. The button's & accelerator is interpreted
      by Windows, including escaped && and localized accelerators like (&N). }
    if MeasureCaption(DC, Text, -1, Bounds, $440 or Flags) = 0 then
      RaiseException('Could not measure ' + Text);
  finally
    SelectObject(DC, Old);
  end;
  Info := Kind + ' (' + Font.Name + ' ' + IntToStr(Font.Size) + 'pt) ' +
    IntToStr(Bounds.R) + 'x' + IntToStr(Bounds.B) + ' in ' +
    IntToStr(C.ClientWidth) + 'x' + IntToStr(C.ClientHeight) + ' ' + Text;
  Log('Preview metrics: ' + Info);
  if (Bounds.R + HorizontalMargin > C.ClientWidth) or
     (Bounds.B + VerticalMargin > C.ClientHeight) then
    Log('Preview layout: tight ' + Info);
end;

procedure CheckControlText(DC: Integer; C: TWinControl);
var
  Flags, I: Integer;
  L: TNewStaticText;
  B: TNewButton;
  List: TNewCheckListBox;
begin
  if C is TNewButton then begin
    B := TNewButton(C);
    { Allow a minimum of 6 logical pixels per side and 2 above and below. }
    CheckCaption(DC, B, B.Font, 'button', B.Caption, $20, ScaleX(12), ScaleY(4));
  end else if C is TNewStaticText then begin
    L := TNewStaticText(C);
    Flags := 0;
    if not L.ShowAccelChar then Flags := $800; { DT_NOPREFIX }
    if L.WordWrap then Flags := Flags or $10; { DT_WORDBREAK }
    CheckCaption(DC, L, L.Font, 'label', L.Caption, Flags, 0, 0);
  end else if C is TNewCheckListBox then begin
    List := TNewCheckListBox(C);
    for I := 0 to List.Items.Count - 1 do
      CheckCaption(DC, List, List.Font, 'option', List.ItemCaption[I], $10, ScaleX(28), ScaleY(4));
  end;
end;

function PreviewItem(C: TControl): string;
begin
  Result := '';
  if not C.Visible then Exit;
  if C is TNewStaticText then Result := TNewStaticText(C).Caption
  else if C is TNewButton then Result := TNewButton(C).Caption
  else if C is TWinControl then Result := C.Name;
end;

procedure CheckPreviewLayout(Parent: TWinControl; Index: Integer);
var
  A, B: TControl;
  I: Integer;
  Name: string;
begin
  A := Parent.Controls[Index];
  Name := PreviewItem(A);
  if Name = '' then Exit;
  if (A.Left < 0) or (A.Top < 0) or (A.Left + A.Width > Parent.ClientWidth) or
     (A.Top + A.Height > Parent.ClientHeight) then
    Log('Preview layout: outside ' + Parent.Name + ': ' + Name);
  for I := 0 to Index - 1 do begin
    B := Parent.Controls[I];
    if (PreviewItem(B) <> '') and (A.Left < B.Left + B.Width) and
       (B.Left < A.Left + A.Width) and (A.Top < B.Top + B.Height) and
       (B.Top < A.Top + A.Height) then
      Log('Preview layout: overlap in ' + Parent.Name + ': ' + Name + ' / ' + PreviewItem(B));
  end;
end;

{ The form stays hidden, so its children do not receive automatic paint
  messages. Render just this control tree into our own memory DC. }
procedure RenderPreviewControl(Parent: TWinControl; DC, X, Y: Integer);
var
  I, State: Integer;
  Child: TControl;
begin
  State := SaveDC(DC);
  if State = 0 then RaiseException('Unable to save preview context');
  try
    SetViewportOrgEx(DC, X, Y, 0);
    IntersectClipRect(DC, 0, 0, Parent.Width, Parent.Height);
    CheckControlText(DC, Parent);
    SaveDC(DC);
    if IsDarkInstallMode and ((Parent is TNewButton) or (Parent is TNewStaticText)) then begin
      { Use VCL's styled paint path. WM_PRINT alone loses dark button styles
        and paints an opaque box behind otherwise transparent captions. }
      SendMessage(Parent.Handle, $0014, DC, 0); { WM_ERASEBKGND }
      SendMessage(Parent.Handle, $000F, DC, 0); { WM_PAINT }
    end else if Parent is TCustomEdit then
      SendMessage(Parent.Handle, $0317, DC, $0e) { include the edit border }
    else
      SendMessage(Parent.Handle, $0317, DC, $0c); { WM_PRINT, client + background }
    RestoreDC(DC, -1);
    for I := 0 to Parent.ControlCount - 1 do begin
      Child := Parent.Controls[I];
      if Child.Visible and (Child is TWinControl) then begin
        CheckPreviewLayout(Parent, I);
        RenderPreviewControl(TWinControl(Child), DC, X + Child.Left, Y + Child.Top);
      end;
    end;
  finally
    RestoreDC(DC, State);
  end;
end;

{ No dialog callbacks, shell operations or simulated input. Only the current
  preview fixture is accepted by VerifyGameDirectory. }
procedure CheckFolderStatus;
var
  I: Integer;
  Errors: array of string;
  Handler: TNotifyEvent;
begin
  if (CheckButton.OnClick = nil) or (FilmBrowse.OnClick = nil) or
     (NotesButton.OnClick = nil) or (FolderButton.OnClick = nil) or
     (WizardForm.DirEdit.OnChange = nil) then
    RaiseException('Missing wizard callback');
  Errors := ['GameOpen','NoSpeed','MissingData','ReadIssue','WrongGame'];
  for I := 0 to GetArrayLength(Errors) - 1 do begin
    ShowGameStatus(CustomMessage(Errors[I]));
    if CheckStatus.Caption <> CustomMessage(Errors[I]) then
      RaiseException('Wrong folder error: ' + Errors[I]);
    if CheckStatus.Top + CheckStatus.Height > WizardForm.DiskSpaceLabel.Top then
      Log('Preview layout: folder error overlaps disk space: ' + Errors[I]);
  end;
  FolderEdited(WizardForm.DirEdit);
  if CheckStatus.Caption <> '' then RaiseException('Stale folder status');
  Handler := CheckButton.OnClick;
  Handler(CheckButton);
  if CheckStatus.Caption <> CustomMessage('ValidGame') then RaiseException('Missing success status');
end;

<event('InitializeSetup')>
function RequireHiddenPreview: Boolean;
var
  I: Integer;
begin
  Result := False;
  for I := 1 to ParamCount do
    if CompareText(ParamStr(I), '/VERYSILENT') = 0 then Result := True;
end;

procedure SaveWizardPage(Name: string);
var
  Buffer: TBitmap;
  Image: TPngImage;
  DC, Surface, Old: Integer;
begin
  if WizardForm.Visible then RaiseException('The preview must stay hidden');
  Buffer := TBitmap.Create;
  try
    Buffer.Width := WizardForm.ClientWidth;
    Buffer.Height := WizardForm.ClientHeight;
    { Delphi may release the TBitmap canvas handle while creating child
      controls. Keep an independent surface until the entire page is painted. }
    DC := CreateCompatibleDC(Buffer.Canvas.Handle);
    Surface := CreateCompatibleBitmap(Buffer.Canvas.Handle, Buffer.Width, Buffer.Height);
    Old := SelectObject(DC, Surface);
    try
      if (DC = 0) or (Surface = 0) or (Old = 0) then RaiseException('No preview surface');
      RenderPreviewControl(WizardForm, DC, 0, 0);
      if not BitBlt(Buffer.Canvas.Handle, 0, 0, Buffer.Width, Buffer.Height, DC, 0, 0, $CC0020) then
        RaiseException('Unable to render preview');
    finally
      SelectObject(DC, Old);
      DeleteObject(Surface);
      DeleteDC(DC);
    end;
    Image := TPngImage.Create;
    try
      Image.Assign(Buffer);
      if Pos('state-', Name) = 1 then
        Image.SaveToFile(ExpandConstant('{src}\') + Name + '-' + ActiveLanguage + '.png')
      else
        Image.SaveToFile(ExpandConstant('{src}\') + ActiveLanguage + '-' + Name + '.png');
    finally
      Image.Free;
    end;
  finally
    Buffer.Free;
  end;
end;

<event('CurPageChanged')>
procedure CaptureWizardPage(PageID: Integer);
var
  Step, Previous: Integer;
begin
  Log('Preview page ' + IntToStr(PageID));
  case PageID of
    wpWelcome: SaveWizardPage('01-welcome');
    wpSelectDir: begin
      CheckFolderStatus;
      ShowGameStatus(CustomMessage('MissingData'));
      SaveWizardPage('state-missing');
      InspectFolder(nil);
      SaveWizardPage('02-directory');
    end;
    wpSelectTasks: SaveWizardPage('03-tasks');
    wpReady: SaveWizardPage('04-ready');
    wpInstalling: begin
      { Exercise the real progress callback without copying any files. }
      CurInstallProgressChanged(0, 0);
      CurInstallProgressChanged(-1, 100);
      if MeterGoal <> 0 then RaiseException('Invalid progress sample');
      CurInstallProgressChanged(1, 1000);
      if (MeterGoal <> 1) or (ProgressText.Caption <> '0%') then RaiseException('Fractional progress');
      CurInstallProgressChanged(92, 100);
      if ProgressText.Caption <> '92%' then RaiseException('Wrong progress');
      if not ArtworkDisabled then begin
        if not TachStrip.Visible then RaiseException('Indicator unexpectedly disabled');
        MeterDrawn := 0;
        for Step := 1 to 48 do begin
          Previous := MeterDrawn;
          AdvanceMeter;
          if (MeterDrawn < Previous) or (MeterDrawn > MeterGoal) then RaiseException('Animation overshoot');
        end;
        if (MeterDrawn <> 920) or (MeterFades <> 0) then RaiseException('Indicator failed to settle');
      end;
      SaveWizardPage('05-installing');
      CurInstallProgressChanged(2,3);
      if MeterGoal <> 920 then RaiseException('Unexpected decrease');
      CurInstallProgressChanged(2147483646,2147483647);
      CurInstallProgressChanged(100,100);
      if ProgressText.Caption <> '99%' then RaiseException('Premature completion');
      AssetImportError := True;
      CompleteTransfer;
      if MeterGoal <> 999 then RaiseException('Incorrect result after failure');
      AssetImportError := False;
      CompleteTransfer;
      if ProgressText.Caption <> '100%' then RaiseException('Completion missing');
    end;
    wpFinished: begin
      SaveWizardPage('06-finished');
      PreservedAsset := 'GLOBAL\InGameMemoryFile.bin';
      LayoutPreviewPage(wpFinished);
      if Pos('InGameMemoryFile.bin',WizardForm.FinishedLabel.Caption) = 0 then
        RaiseException('No retained file in finish message');
      SaveWizardPage('state-preserved');
      PreservedAsset := '';
      AssetImportError := True;
      AssetErrorDetail := FmtMessage(CustomMessage('AssetConflict'),['GLOBAL\InGameMemoryFile.bin']);
      LayoutPreviewPage(wpFinished);
      if FolderButton.Visible or (WizardForm.FinishedHeadingLabel.Caption <> CustomMessage('InstallStopped')) then
        RaiseException('Incorrect finish state after a failure');
      SaveWizardPage('state-error');
      AssetImportError := False;
      AssetErrorDetail := '';
      LayoutPreviewPage(wpFinished);
    end;
  end;
  VerifyActions(PageID, NotesButton, FilmBrowse, FolderButton);
end;
