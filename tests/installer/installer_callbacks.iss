{ Only the preview includes these substitutes for the OS dialogs and Explorer. }
var
  PreviewNotes, PreviewOpen, PreviewPicker: Boolean;

procedure MockHighlights(Value: string);
begin
  if (Value = '') or (Pos(#10,Value) = 0) or (Pos('%n',Value) > 0) then
    RaiseException('Release notes are missing or not expanded');
  PreviewNotes := True;
end;

function MockOpenFolder(const Verb, FileName, Params, WorkingDir: string;
    const ShowCmd: Integer; const Wait: TExecWait; var ErrorCode: Integer): Boolean;
begin
  PreviewOpen := (Verb = 'open') and (FileName = ExpandConstant('{app}')) and
    (Params = '') and (Wait = ewNoWait);
  ErrorCode := 0;
  Result := True;
end;

function MockBrowseForFolder(const Prompt: string; var Directory: string;
    const NewFolderButton: Boolean): Boolean;
begin
  Directory := 'D:\Prueba de vídeo\VP6';
  Result := not PreviewPicker;
  PreviewPicker := True;
end;

procedure VerifyActions(PageID: Integer; Notes, Films, Folder: TNewButton);
var
  OldPath: string;
  Callback: TNotifyEvent;
begin
  if WizardForm.Visible then RaiseException('Preview requires a hidden wizard');
  case PageID of
    wpWelcome: begin
      Callback := Notes.OnClick;
      Callback(Notes);
      if not PreviewNotes then RaiseException('Release notes action not bound');
    end;
    wpSelectTasks: begin
      OldPath := AssetEdits[1].Text;
      Callback := Films.OnClick;
      Callback(Films);
      if AssetEdits[1].Text <> 'D:\Prueba de vídeo\VP6' then RaiseException('Movie picker lost its path');
      AssetEdits[1].Text := OldPath;
      Callback(Films);
      if AssetEdits[1].Text <> OldPath then RaiseException('Cancel changed the movie selection');
    end;
    wpFinished: begin
      Callback := Folder.OnClick;
      Callback(Folder);
      if not (PreviewNotes and PreviewPicker and PreviewOpen) then RaiseException('Actions incomplete');
      Log('Preview actions passed');
    end;
  end;
end;
