procedure InitializePackages(W, H, ButtonWidth: Integer);
var
  I, Y, RowHeight: Integer;
  Intro: TNewStaticText;
  Source, FileName, Requested: string;
begin
  WizardForm.TasksList.Visible := False;
  Source := AddBackslash(ExpandConstant('{src}'));
  Intro := CopyLine(WizardForm.SelectTasksPage,CustomMessage('PackHint'),0,0,W,10,PaperInk,False);
  Y := Intro.Height + ScaleY(8);
  RowHeight := (H - Y - ScaleY(40)) div 3;
  if RowHeight > ScaleY(39) then RowHeight := ScaleY(39);
  PackageName[1] := 'Pure 360 Package';
  PackageName[2] := 'Xtreme Package';
  for I := 0 to 2 do begin
    PackageRadio[I] := TNewRadioButton.Create(WizardForm);
    with PackageRadio[I] do begin
      Parent := WizardForm.SelectTasksPage;
      SetBounds(0,Y,W,RowHeight);
      Font.Name := 'Segoe UI';
      Font.Size := 10;
      if I = 0 then Caption := CustomMessage('Essentials')
      else begin
        if I = 1 then FileName := 'pure.txt' else FileName := 'xtreme.txt';
        ExtractTemporaryFile(FileName);
        if not LoadStringsFromFile(ExpandConstant('{tmp}\') + FileName, PackageLines[I]) then
          RaiseException(CustomMessage('PackInvalid'));
        PackageFile[I] := Source + PackageName[I] + '.zip';
        Caption := PackageName[I];
        Enabled := PackageMatches(I, PackageFile[I]);
        Log('Detected ' + PackageName[I] + ' = ' + IntToStr(Ord(Enabled)));
      end;
    end;
    Y := Y + RowHeight;
  end;
  PackageRadio[0].Checked := True;
  ActionButton(WizardForm.SelectTasksPage,WizardForm.DirBrowseButton.Caption,0,Y+ScaleY(6),
    ButtonWidth,@BrowsePackage);
  Requested := ExpandConstant('{param:PACKAGE|}');
  if Requested <> '' then begin
    if CompareText(Requested, 'pure') = 0 then Requested := PackageFile[1]
    else if CompareText(Requested, 'xtreme') = 0 then Requested := PackageFile[2];
    PackageInvalid := not AttachPackage(Requested);
  end;
end;
