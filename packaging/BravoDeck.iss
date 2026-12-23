#define AppName "BravoDeck"
#define AppGuid "9164F24D-30C4-4FC9-B16D-F531D4572B0B"
[Setup]
AppId={{{#AppGuid}}
AppName={#AppName}
AppPublisher=BravoDeck contributors
AppVersion={#AppVersion}
VersionInfoVersion={#AppVersion}.0
AppSupportURL=https://github.com/WenqiOfficial/BravoDeck/issues
DefaultDirName={autopf}\BravoDeck
DefaultGroupName=BravoDeck
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog
UsePreviousPrivileges=yes
UsePreviousAppDir=yes
DisableDirPage=auto
MinVersion=10.0.19041
ArchitecturesAllowed=x64os
ArchitecturesInstallIn64BitMode=x64os
SetupIconFile=..\resources\BravoDeck.ico
UninstallDisplayIcon={app}\BravoDeck.exe
OutputDir=..\dist
OutputBaseFilename=BravoDeck-Windows-x64-Setup
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
; PrepareToInstall closes only this installation after the user confirms.
CloseApplications=no
RestartApplications=no
SetupMutex=Local\BravoDeck.Setup
AppMutex={code:UninstallMutexes}

[Messages]
SetupWindowTitle=BravoDeck {#AppVersion}
ButtonBack=上一步(&B)
ButtonNext=下一步(&N)
ButtonCancel=取消
ButtonFinish=完成(&F)
WizardPreparing=正在准备安装
PreparingDesc=检查程序文件是否可用。
WizardInstalling=正在安装 BravoDeck
InstallingLabel=正在写入程序文件，请稍候。
FinishedHeadingLabel=BravoDeck {#AppVersion} 安装完成
FinishedLabel=程序已安装到所选目录。
PrivilegesRequiredOverrideTitle=安装 BravoDeck
PrivilegesRequiredOverrideInstruction=谁可以使用 BravoDeck？
PrivilegesRequiredOverrideText2=为所有用户安装需要管理员权限。
PrivilegesRequiredOverrideCurrentUserRecommended=仅为我安装（推荐）(&M)%n默认位置为 AppData\Local\Programs\BravoDeck
PrivilegesRequiredOverrideAllUsers=为所有用户安装(&A)%n默认位置为 Program Files\BravoDeck

[Files]
Source: "{#AppExe}"; DestDir: "{app}"; Flags: replacesameversion
Source: "..\LICENSE"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{autoprograms}\BravoDeck"; Filename: "{app}\BravoDeck.exe"

[Run]
Filename: "{app}\BravoDeck.exe"; Parameters: "{code:LaunchParameters}"; Description: "打开 BravoDeck"; Flags: nowait postinstall skipifsilent

[UninstallRun]
Filename: "{app}\BravoDeck.exe"; Parameters: "--exit"; Flags: runhidden skipifdoesntexist; RunOnceId: "QuitBravoDeck"

[Code]
const
  UninstallKey = 'Software\Microsoft\Windows\CurrentVersion\Uninstall\{{#AppGuid}}_is1';
  PanelClass = 'BravoDeck.Panel';
  TrayClass = 'BravoDeck.Resident';
  WM_CLOSE = $0010;
  QueryAndWait = $00101000; { SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION }

type
  TInstallMode = (imNew, imUpdate, imRepair, imNewer);

var
  Mode: TInstallMode;
  PreviousVersion: String;

function GetWindowThreadProcessId(Wnd: HWND; var PID: Cardinal): Cardinal;
  external 'GetWindowThreadProcessId@user32.dll stdcall';
function OpenProcess(Access: Cardinal; Inherit: BOOL; PID: Cardinal): THandle;
  external 'OpenProcess@kernel32.dll stdcall';
function QueryFullProcessImageName(Process: THandle; Flags: Cardinal; Name: String;
  var Size: Cardinal): BOOL;
  external 'QueryFullProcessImageNameW@kernel32.dll stdcall';
function WaitForSingleObject(Handle: THandle; Milliseconds: Cardinal): Cardinal;
  external 'WaitForSingleObject@kernel32.dll stdcall';
function CloseHandle(Handle: THandle): BOOL;
  external 'CloseHandle@kernel32.dll stdcall';

{ Preserve the old uninstall guard without blocking Setup before wpReady. }
function UninstallMutexes(Param: String): String;
begin
  if IsUninstaller then
    Result := 'Local\BravoDeck.Tray,Local\BravoDeck.Panel'
  else
    Result := '';
end;

procedure DetectInstall;
var
  Dir, RegisteredDir, Exe: String;
  Installed, Package: Int64;
  Comparison: Integer;
begin
  Mode := imNew;
  PreviousVersion := '';
  Dir := AddBackslash(WizardDirValue);
  Exe := Dir + 'BravoDeck.exe';
  if not GetPackedVersion(Exe, Installed) then begin
    { An installation with a missing or damaged EXE can be repaired in place. }
    if not RegQueryStringValue(HKA, UninstallKey, 'InstallLocation', RegisteredDir) or
       (CompareText(AddBackslash(RegisteredDir), Dir) <> 0) or
       not RegQueryStringValue(HKA, UninstallKey, 'DisplayVersion', PreviousVersion) or
       not StrToVersion(PreviousVersion, Installed) then
      Exit;
  end;
  PreviousVersion := VersionToStr(Installed);
  if Copy(PreviousVersion, Length(PreviousVersion) - 1, 2) = '.0' then
    Delete(PreviousVersion, Length(PreviousVersion) - 1, 2);
  if not StrToVersion('{#AppVersion}', Package) then
    RaiseException('安装包版本无效。');
  Comparison := ComparePackedVersion(Installed, Package);
  if Comparison < 0 then
    Mode := imUpdate
  else if Comparison = 0 then
    Mode := imRepair
  else
    Mode := imNewer;
  Log(Format('BravoDeck %s -> {#AppVersion}, mode %d', [PreviousVersion, Ord(Mode)]));
end;

function UpdateReadyMemo(Space, NewLine, MemoUserInfoInfo, MemoDirInfo, MemoTypeInfo,
  MemoComponentsInfo, MemoGroupInfo, MemoTasksInfo: String): String;
begin
  DetectInstall;
  if IsAdminInstallMode then
    Result := '所有用户'
  else
    Result := '仅当前用户';
  Result := '安装范围    ' + Result + NewLine + NewLine +
            '安装位置    ' + WizardDirValue;
  if Mode in [imUpdate, imRepair] then
    Result := Result + NewLine + NewLine +
      '保留设置    开机启动、设备选择和音频偏好' + NewLine + NewLine +
      '无需卸载旧版或重新安装 BRAVO-HD 驱动。';
end;

procedure InitializeWizard;
begin
  WizardForm.ReadyMemo.WordWrap := True;
  WizardForm.ReadyMemo.BorderStyle := bsNone;
  WizardForm.ReadyMemo.Color := clWindow;
  WizardForm.ReadyMemo.Font.Name := 'Microsoft YaHei UI';
  WizardForm.ReadyMemo.Font.Size := 10;
end;

procedure CurPageChanged(CurPageID: Integer);
var
  Action: String;
begin
  if CurPageID = wpReady then begin
    case Mode of
      imNew: Action := '安装';
      imUpdate: Action := '更新';
      imRepair: Action := '修复';
      imNewer: Action := '已安装更高版本';
    end;
    WizardForm.PageNameLabel.Caption := Action + ' BravoDeck';
    WizardForm.PageDescriptionLabel.Caption := '版本 {#AppVersion}';
    if Mode = imUpdate then
      WizardForm.PageDescriptionLabel.Caption := '当前版本 ' + PreviousVersion + '    →    新版本 {#AppVersion}';
    if Mode in [imUpdate, imRepair] then
      WizardForm.ReadyLabel.Caption := '点击“' + Action + '”后，将自动关闭原目录中的 BravoDeck 面板和托盘。'
    else
      WizardForm.ReadyLabel.Caption := '确认以下信息后，点击“安装”继续。';
    if WizardForm.ReadyMemo.Lines.Count > 9 then
      WizardForm.ReadyMemo.ScrollBars := ssVertical
    else
      WizardForm.ReadyMemo.ScrollBars := ssNone;
    WizardForm.NextButton.Caption := Action;
    WizardForm.NextButton.Enabled := Mode <> imNewer;
    if Mode = imNewer then begin
      WizardForm.PageNameLabel.Caption := '已安装较新版本的 BravoDeck';
      WizardForm.ReadyLabel.Caption := '已安装 ' + PreviousVersion + '，为避免降级，请退出此安装程序。';
      WizardForm.NextButton.Caption := '更新';
    end;
  end else if (CurPageID = wpFinished) and (Mode in [imUpdate, imRepair]) then begin
    if Mode = imUpdate then
      WizardForm.FinishedHeadingLabel.Caption := 'BravoDeck 已更新至 {#AppVersion}'
    else
      WizardForm.FinishedHeadingLabel.Caption := 'BravoDeck {#AppVersion} 已修复';
    WizardForm.FinishedLabel.Caption := '已保留原有设置，可以重新打开 BravoDeck。';
  end;
end;

function LaunchParameters(Param: String): String;
begin
  if Mode = imNew then Result := '--first-run' else Result := '';
end;

{ Both released versions accept WM_CLOSE. Never run the old executable elevated
  or close a portable copy just because it has the same window class. }
function CloseWindowAtPath(const ClassName, Exe: String): Boolean;
var
  Wnd: HWND;
  PID, Size: Cardinal;
  Process: THandle;
  Image: String;
begin
  Wnd := FindWindowByClassName(ClassName);
  Result := Wnd = 0;
  if Result then Exit;
  if GetWindowThreadProcessId(Wnd, PID) = 0 then Exit;
  Process := OpenProcess(QueryAndWait, False, PID);
  if Process = 0 then Exit;
  try
    Size := 32768;
    SetLength(Image, Size);
    if not QueryFullProcessImageName(Process, 0, Image, Size) then Exit;
    if CompareText(Copy(Image, 1, Size), Exe) <> 0 then begin
      Result := True;
      Exit;
    end;
    { The tray also forwards WM_CLOSE to the panel. }
    if (ClassName = TrayClass) and (FindWindowByClassName(PanelClass) <> 0) then Exit;
    Log('Closing ' + ClassName);
    PostMessage(Wnd, WM_CLOSE, 0, 0);
    Result := WaitForSingleObject(Process, 3000) = 0;
  finally
    CloseHandle(Process);
  end;
end;

function PrepareToInstall(var NeedsRestart: Boolean): String;
var
  Exe: String;
  FileCheck: TFileStream;
begin
  Result := '';
  DetectInstall;
  if Mode = imNewer then begin
    Result := '已安装 BravoDeck ' + PreviousVersion + '，无法覆盖为较早版本 {#AppVersion}。';
    Exit;
  end;
  Exe := ExpandConstant('{app}\BravoDeck.exe');
  if not FileExists(Exe) then Exit;
  if not CloseWindowAtPath(PanelClass, Exe) or not CloseWindowAtPath(TrayClass, Exe) then begin
    Result := 'BravoDeck 尚未退出。请等待驱动安装或设备恢复结束，再重试。';
    Exit;
  end;
  try
    { Also catches an active recovery worker or a second logged-in session. }
    FileCheck := TFileStream.Create(Exe, fmOpenReadWrite or fmShareExclusive);
    FileCheck.Free;
  except
    Result := '无法替换 BravoDeck.exe。请确认文件未被占用且目录可写，再重试。';
  end;
end;

procedure CurUninstallStepChanged(Step: TUninstallStep);
var
  RunKey, Command: String;
begin
  RunKey := 'Software\Microsoft\Windows\CurrentVersion\Run';
  if (Step = usUninstall) and RegQueryStringValue(HKCU, RunKey, 'BravoDeck', Command) then
    if CompareText(Command, ExpandConstant('"{app}\BravoDeck.exe" --tray')) = 0 then
      RegDeleteValue(HKCU, RunKey, 'BravoDeck');
end;
