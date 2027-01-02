var
  RemoveSettings, PreservedFiles, SettingsFailed: Boolean;

procedure StoreStamp(Key, Stamp: String);
begin
  if not RegWriteStringValue(HKA, UninstallKey, Key, Stamp) then
    RaiseException('无法记录程序文件信息，请检查安装权限。');
end;

procedure RememberShortcut;
var
  Name, Stamp: String;
begin
  Name := LinkFile;
  Stamp := '';
  try
    if PlainDirectory(ExtractFileDir(Name)) then begin
      if Missing(Name) then begin
        CreateShellLink(Name, 'BravoDeck', ExpandConstant('{app}\BravoDeck.exe'), '',
          ExpandConstant('{app}'), '', 0, SW_SHOWNORMAL);
        Stamp := Fingerprint(Name, '', False);
      end else begin
        Stamp := Fingerprint(Name, '', False);
        { Older installers never recorded link identity. Even a link pointing
          to our executable may have been created or customized by its owner. }
        if Stamp <> PreviousShortcut then Stamp := '';
      end;
    end;
  except
    Log('Could not create shortcut. Preserving existing files.');
  end;
  StoreStamp('ShortcutStamp', Stamp);
  ShortcutCreated := Stamp <> '';
end;

procedure CurStepChanged(Step: TSetupStep);
var
  App, License, Uninstaller, Data: String;
begin
  if Step = ssInstall then begin
    App := ValidateDestination(ExpandConstant('{app}'));
    if App <> '' then RaiseException(App);
  end;
  if Step <> ssPostInstall then Exit;
  App := Fingerprint(ExpandConstant('{app}\BravoDeck.exe'), '', False);
  License := Fingerprint(ExpandConstant('{app}\LICENSE'), '', False);
  Uninstaller := Fingerprint(ExpandConstant('{uninstallexe}'), '', False);
  Data := Fingerprint(ChangeFileExt(ExpandConstant('{uninstallexe}'), '.dat'), '', False);
  if (Copy(App, 1, 64) <> Lowercase(ExeDigest)) or
     (Copy(License, 1, 64) <> Lowercase(LicenseHash)) or (Uninstaller = '') or (Data = '') then
    RaiseException('安装文件核对失败，已保留无法确认的文件。');
  StoreStamp('ProgramStamp', App);
  StoreStamp('LicenseStamp', License);
  StoreStamp('UninstallerStamp', Uninstaller);
  StoreStamp('DataStamp', Data);
  RememberShortcut;
end;

function UninstallOptions: Boolean;
var
  Form: TSetupForm;
  Clear: TNewCheckBox;
  Next, Cancel: TNewButton;
  Location: TNewEdit;
  Divider: TBevel;
  W, H, M, Line: Integer;
begin
  { Same base client width as Inno's wizard. WizardSizePercent scales both. }
  Form := CreateCustomForm(497, 332, False, False);
  try
    Form.Caption := '卸载 BravoDeck';
    W := Form.ClientWidth;
    H := Form.ClientHeight;
    M := ScaleX(28);
    Line := H - ScaleY(48);
    CreateBanner(Form, W, ScaleY(94), M);
    Heading.Caption := '卸载 BravoDeck';
    Subtitle.Caption := '版本 {#AppVersion}   ·   Windows x64';
    LocationLabel := CaptionAt(Form, M, 118, W - 2 * M, 24, 10);
    LocationLabel.Caption := '安装位置  ·  ' + ScopeText;
    LocationLabel.Font.Style := [fsBold];
    Location := TNewEdit.Create(Form);
    Location.Parent := Form;
    Location.ReadOnly := True;
    Location.Font.Name := BodyFont;
    Location.Font.Size := 10;
    Location.SetBounds(M, ScaleY(151), W - 2 * M, ScaleY(30));
    SetLocation(Location, ExpandConstant('{app}'));
    Clear := TNewCheckBox.Create(Form);
    Clear.Parent := Form;
    Clear.Checked := False;
    Clear.Font.Name := BodyFont;
    Clear.Font.Size := 10;
    Clear.SetBounds(M, ScaleY(185), W - 2 * M, ScaleY(30));
    Clear.Caption := '同时清除我的设置、场景和恢复记录';
    if IsAdminInstallMode then
      Clear.Caption := '同时清除 ' + ExpandConstant('{username}') + ' 的设置、场景和恢复记录';
    CaptionAt(Form, M, 222, W - 2 * M, 40, 10).Caption := '声卡驱动和个人文件会保留。';
    Divider := TBevel.Create(Form);
    Divider.Parent := Form;
    Divider.Shape := bsTopLine;
    Divider.SetBounds(0, H - ScaleY(64), W, 2);
    Cancel := TNewButton.Create(Form);
    Cancel.Parent := Form;
    Cancel.Caption := '取消';
    Cancel.Cancel := True;
    Cancel.ModalResult := mrCancel;
    SetupButton(Cancel, W - M, Line);
    Next := TNewButton.Create(Form);
    Next.Parent := Form;
    Next.Caption := '下一步';
    Next.ModalResult := mrOK;
    SetupButton(Next, Cancel.Left - ScaleX(10), Line);
    Form.ActiveControl := Cancel;
    Result := Form.ShowModal = mrOK;
    RemoveSettings := Result and Clear.Checked;
  finally
    Form.Free;
  end;
end;

function ValidUninstaller: Boolean;
var
  Dir, Exe, Stamp: String;
begin
  Result := False;
  Dir := ExpandConstant('{app}');
  if not PlainDirectory(Dir) then Exit;
  Exe := RegisteredUninstaller(Dir);
  if (Exe = '') or (CompareText(Exe, ExpandConstant('{uninstallexe}')) <> 0) then Exit;
  Stamp := Registered('UninstallerStamp');
  Result := (Stamp <> '') and (Fingerprint(Exe, '', False) = Stamp) and
    OriginalLog(ChangeFileExt(Exe, '.dat')) and Missing(ChangeFileExt(Exe, '.msg'));
end;

function InitializeUninstall: Boolean;
begin
  Result := ValidUninstaller;
  if not Result then begin
    Log(Unverified);
    if not UninstallSilent then MsgBox(Unverified, mbError, MB_OK);
  end else if not UninstallSilent then
    Result := UninstallOptions;
end;

procedure InitializeUninstallProgressForm;
var
  W, Margin: Integer;
begin
  with UninstallProgressForm do begin
    ClientHeight := ScaleY(332);
    W := ClientWidth;
    Margin := ScaleX(28);
    MainPanel.Hide;
    Bevel1.Hide;
    Bevel.Hide;
    CancelButton.Hide;
    OuterNotebook.SetBounds(0, ScaleY(94), W, ScaleY(238));
    InnerNotebook.SetBounds(Margin, 0, W - 2 * Margin, ScaleY(238));
    CreateBanner(UninstallProgressForm, W, ScaleY(94), Margin);
    Heading.Caption := '正在卸载 BravoDeck';
    Subtitle.Caption := '版本 {#AppVersion}   ·   Windows x64';
    StatusLabel.Font.Name := BodyFont;
    StatusLabel.Font.Size := 10;
    StatusLabel.SetBounds(0, ScaleY(48), W - 2 * Margin, ScaleY(30));
    ProgressBar.SetBounds(0, ScaleY(86), W - 2 * Margin, ScaleY(24));
  end;
end;

procedure RemoveOwned(Name, StampKey: String);
var
  Stamp: String;
begin
  if Missing(Name) then Exit;
  Stamp := Registered(StampKey);
  if (StampKey = 'ProgramStamp') and (Copy(Stamp, 1, 64) <> Lowercase(ExeDigest)) then Stamp := '';
  if (StampKey = 'LicenseStamp') and (Copy(Stamp, 1, 64) <> Lowercase(LicenseHash)) then Stamp := '';
  if (Stamp = '') or (Fingerprint(Name, Stamp, True) = '') then begin
    PreservedFiles := True;
    Log('Preserving unverified or occupied file: ' + ExtractFileName(Name));
  end;
end;

procedure ClearPreferences;
var
  Names: TArrayOfString;
  I: Integer;
begin
  Names := ['Device', 'AutoRecover', 'AutoUpdateSetup', 'UpdateAttemptUtc', 'PanelLayoutV1',
            'RecoveryHistoryV1', 'SceneV1_1', 'SceneV1_2', 'SceneV1_3'];
  for I := 0 to GetArrayLength(Names) - 1 do
    if RegValueExists(HKCU, SettingsKey, Names[I]) and
       not RegDeleteValue(HKCU, SettingsKey, Names[I]) then begin
      SettingsFailed := True;
      Log('Could not clear preference: ' + Names[I]);
    end;
  RegDeleteKeyIfEmpty(HKCU, SettingsKey);
end;

procedure CurUninstallStepChanged(Step: TUninstallStep);
var
  Command, Exe, Stamp: String;
begin
  if Step = usUninstall then begin
    if not ValidUninstaller then RaiseException(Unverified);
    Exe := ExpandConstant('{app}\BravoDeck.exe');
    Stamp := Registered('ProgramStamp');
    if (Copy(Stamp, 1, 64) = Lowercase(ExeDigest)) and (Fingerprint(Exe, '', False) = Stamp) then
      if not CloseWindowAtPath(PanelClass, Exe) or not CloseWindowAtPath(TrayClass, Exe) then
        RaiseException('请先退出 BravoDeck 并等待设备操作结束。');
    RemoveOwned(Exe, 'ProgramStamp');
    RemoveOwned(ExpandConstant('{app}\LICENSE'), 'LicenseStamp');
    RemoveOwned(LinkFile, 'ShortcutStamp');
    if RegQueryStringValue(HKCU, RunKey, RunValue, Command) and
       (CompareText(Command, '"' + Exe + '" --tray') = 0) then
      SettingsFailed := not RegDeleteValue(HKCU, RunKey, RunValue);
  end else if Step = usPostUninstall then begin
    if RemoveSettings then ClearPreferences;
    if SettingsFailed and not UninstallSilent then
      MsgBox('部分个人设置或启动项未能清除。', mbError, MB_OK);
    if PreservedFiles and not UninstallSilent then
      MsgBox('部分文件无法确认归属或正在使用，已保留在原位置。', mbInformation, MB_OK);
  end;
end;
