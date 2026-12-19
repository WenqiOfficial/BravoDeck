#define AppName "BravoDeck"
[Setup]
AppId={{9164F24D-30C4-4FC9-B16D-F531D4572B0B}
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
UsePreviousPrivileges=no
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
CloseApplications=yes
RestartApplications=no
AppMutex=Local\BravoDeck.Tray,Local\BravoDeck.Panel

[Messages]
PrivilegesRequiredOverrideTitle=安装 BravoDeck
PrivilegesRequiredOverrideInstruction=谁可以使用 BravoDeck？
PrivilegesRequiredOverrideText2=为所有用户安装需要管理员权限。
PrivilegesRequiredOverrideCurrentUserRecommended=仅为我安装（推荐）(&M)%n默认位置为 AppData\Local\Programs\BravoDeck
PrivilegesRequiredOverrideAllUsers=为所有用户安装(&A)%n默认位置为 Program Files\BravoDeck

[Files]
Source: "..\build\Release\BravoDeck.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\LICENSE"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{autoprograms}\BravoDeck"; Filename: "{app}\BravoDeck.exe"

[Run]
Filename: "{app}\BravoDeck.exe"; Description: "Open BravoDeck"; Flags: nowait postinstall skipifsilent; Check: HasDriver
Filename: "{app}\BravoDeck.exe"; Parameters: "--setup"; Description: "Open BravoDeck driver setup"; Flags: nowait postinstall skipifsilent; Check: not HasDriver

[UninstallRun]
Filename: "{app}\BravoDeck.exe"; Parameters: "--exit"; Flags: runhidden skipifdoesntexist; RunOnceId: "QuitBravoDeck"

[Code]
function HasDriver: Boolean;
begin
  Result := RegKeyExists(HKLM64, 'Software\ASIO\BRAVO-HD');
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
