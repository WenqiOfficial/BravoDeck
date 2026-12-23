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
WizardStyle=modern windows11 dynamic
WizardSizePercent=110,100
; PrepareToInstall closes only this installation after the user confirms.
CloseApplications=no
RestartApplications=no
SetupMutex=Local\BravoDeck.Setup
AppMutex={code:UninstallMutexes}

[Messages]
SetupWindowTitle=BravoDeck 安装程序
SetupAlreadyRunning=BravoDeck 安装程序已在运行。
ErrorTitle=安装程序错误
ConfirmTitle=确认
ExitSetupTitle=退出安装程序
ExitSetupMessage=确定要退出吗？本次操作尚未完成。
ButtonBack=上一步(&B)
ButtonNext=下一步(&N)
ButtonBrowse=浏览(&B)…
ButtonWizardBrowse=浏览(&R)…
ButtonNewFolder=新建文件夹(&N)
ButtonInstall=安装(&I)
ButtonOK=确定
ButtonYes=是(&Y)
ButtonNo=否(&N)
ButtonCancel=取消
ButtonFinish=完成
BrowseDialogTitle=选择安装位置
BrowseDialogLabel=请选择一个文件夹，然后点击“确定”。
NewFolderName=新建文件夹
InvalidPath=请输入完整的安装路径，例如 C:\Apps\BravoDeck。
InvalidDrive=无法访问此驱动器。请另选安装位置。
InvalidDirName=文件夹名称无效。请另选安装位置。
DirNameTooLong=安装路径过长。请选择路径较短的文件夹。
BadDirName32=文件夹名称不能包含以下字符。%n%n%1
CannotInstallToUNCPath=请在本机选择安装位置。
CannotInstallToNetworkDrive=无法安装到网络驱动器。请在本机选择安装位置。
DiskSpaceWarningTitle=磁盘空间不足
DiskSpaceWarning=安装需要 %1 KB 可用空间，所选驱动器仅剩 %2 KB。要继续吗？
DirExistsTitle=文件夹已存在
DirExists=文件夹 %1 已存在。是否安装到此位置？
WizardSelectDir=安装位置
SelectDirDesc=选择 BravoDeck 的安装位置。
SelectDirLabel3=安装位置
SelectDirBrowseLabel=如需更改位置，请点击“浏览”。
DiskSpaceMBLabel=需要 [mb] MB 可用空间
DiskSpaceGBLabel=需要 [gb] GB 可用空间
WizardPreparing=正在准备安装
PreparingDesc=检查程序文件是否可用。
CannotContinue=请返回重试，或关闭安装程序。
PreviousInstallNotCompleted=上一次安装或卸载尚未完成。
PrepareToInstallNeedsRestart=请在重启 Windows 后重新运行安装程序。现在重启吗？
WizardInstalling=正在安装 BravoDeck
InstallingLabel=正在写入程序文件，请稍候。
FinishedHeadingLabel=BravoDeck {#AppVersion} 安装完成
FinishedLabel=程序已安装到所选目录。
FinishedLabelNoIcons=程序已安装到所选目录。
FinishedRestartLabel=重启 Windows 后更改才会生效。现在重启吗？
YesRadio=立即重启(&Y)
NoRadio=稍后重启(&N)
StatusCreateDirs=正在创建安装目录…
StatusExtractFiles=正在复制程序文件…
StatusCreateIcons=正在创建快捷方式…
StatusCreateRegistryEntries=正在保存安装信息…
StatusSavingUninstall=正在保存卸载信息…
StatusRunProgram=正在完成安装…
StatusRollback=正在撤销更改…
PrivilegesRequiredOverrideTitle=安装 BravoDeck
PrivilegesRequiredOverrideInstruction=为谁安装 BravoDeck？
PrivilegesRequiredOverrideText2=下一步可以选择安装位置。
PrivilegesRequiredOverrideCurrentUserRecommended=仅为我安装（推荐）(&M)%n仅当前账户可用，无需管理员权限。
PrivilegesRequiredOverrideAllUsers=为所有用户安装(&A)%n所有账户均可用，需要管理员权限。

[Files]
Source: "..\resources\BravoDeck.ico"; Flags: dontcopy
Source: "{#AppExe}"; DestDir: "{app}"; Flags: replacesameversion
Source: "..\LICENSE"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{autoprograms}\BravoDeck"; Filename: "{app}\BravoDeck.exe"

[Run]
Filename: "{app}\BravoDeck.exe"; Parameters: "{code:LaunchParameters}"; Description: "启动 BravoDeck"; Flags: nowait postinstall skipifsilent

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

#include "Wizard.iss"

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
    Result := 'BravoDeck 尚未退出。请等待驱动安装或设备恢复结束。';
    Exit;
  end;
  try
    { Also catches an active recovery worker or a second logged-in session. }
    FileCheck := TFileStream.Create(Exe, fmOpenReadWrite or fmShareExclusive);
    FileCheck.Free;
  except
    Result := '无法替换 BravoDeck.exe。请确认文件未被占用，且安装目录可写。';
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
