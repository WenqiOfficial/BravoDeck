{ File identity is stored only in this installation's uninstall key.
  No delete-by-name fallback. The hash and deletion use the same open handle. }
#define ProgramDigest GetSHA256OfFile(AppExe)
#define LicenseDigest GetSHA256OfFile(SourcePath + "..\LICENSE")
const
  ExeDigest = '{#ProgramDigest}';
  LicenseHash = '{#LicenseDigest}';
  SettingsKey = 'Software\BravoDeck';
  RunKey = 'Software\Microsoft\Windows\CurrentVersion\Run';
  RunValue = 'BravoDeck';
  AttrDirectory = $10;
  AttrReparse = $400;
  BadPath = '请选择本机的普通文件夹，不能使用链接或挂载点。';
  ForeignFolder = '这个文件夹已有其他文件。请选择空的 BravoDeck 文件夹或另一个位置。';
  Unverified = '无法确认原安装的归属。请检查安装位置和原文件，现有文件会保留。';

type
  TFileInfo = record
    Attributes, CreatedLow, CreatedHigh, AccessLow, AccessHigh, WriteLow, WriteHigh,
    Volume, SizeHigh, SizeLow, Links, IndexHigh, IndexLow: Cardinal;
  end;

function PathAttributes(Path: String): Integer;
  external 'GetFileAttributesW@kernel32.dll stdcall';
function DriveType(Root: String): Cardinal;
  external 'GetDriveTypeW@kernel32.dll stdcall';
function OpenFileHandle(Name: String; Access, Share, Security, Creation, Flags, Template: Cardinal): THandle;
  external 'CreateFileW@kernel32.dll stdcall';
function FileInfo(Handle: THandle; var Info: TFileInfo): Boolean;
  external 'GetFileInformationByHandle@kernel32.dll stdcall';
function SetDisposition(Handle: THandle; Kind: Cardinal; var Data: Cardinal; Size: Cardinal): Boolean;
  external 'SetFileInformationByHandle@kernel32.dll stdcall';

function LinkFile: String;
begin
  Result := ExpandConstant('{autoprograms}\BravoDeck.lnk');
end;

function Registered(Value: String): String;
begin
  if not RegQueryStringValue(HKA, UninstallKey, Value, Result) then Result := '';
end;

function Missing(Path: String): Boolean;
var
  Error: Integer;
begin
  Result := PathAttributes(Path) = -1;
  if Result then begin
    Error := DLLGetLastError;
    Result := (Error = 2) or (Error = 3);
  end;
end;

function PlainDirectory(Dir: String): Boolean;
var
  Path, Part: String;
  Attr, N: Integer;
begin
  Result := False;
  Dir := RemoveBackslashUnlessRoot(Dir);
  if (Length(Dir) < 4) or (Length(Dir) > 220) or
     (Copy(Dir, 2, 2) <> ':\') or (DriveType(Copy(Dir, 1, 3)) <> 3) then Exit;
  Path := Copy(Dir, 1, 3);
  Delete(Dir, 1, 3);
  while Dir <> '' do begin
    N := Pos('\', Dir);
    if N = 0 then N := Length(Dir) + 1;
    Part := Copy(Dir, 1, N - 1);
    Delete(Dir, 1, N);
    { Trim in Inno 6.7.3 can round-trip through the system code page.
      Check the original UTF-16 characters without rewriting the target. }
    if Part = '' then Exit;
    if (Part[1] <= ' ') or (Part[Length(Part)] <= ' ') or
       (Part[Length(Part)] = '.') or (Pos(':', Part) > 0) or (Pos('/', Part) > 0) then Exit;
    Path := AddBackslash(Path) + Part;
    Attr := PathAttributes(Path);
    if Attr = -1 then begin
      if not Missing(Path) then Exit;
    end else if (Attr and (AttrDirectory or AttrReparse)) <> AttrDirectory then Exit;
  end;
  Result := True;
end;

function DedicatedDir(Dir: String): String;
begin
  Result := RemoveBackslashUnlessRoot(Dir);
  if (Result <> '') and (CompareText(ExtractFileName(Result), 'BravoDeck') <> 0) then
    Result := AddBackslash(Result) + 'BravoDeck';
end;

function EmptyDestination(Dir: String): Boolean;
var
  Found: TFindRec;
begin
  Result := Missing(Dir);
  if Result or not FindFirst(AddBackslash(Dir) + '*', Found) then Exit;
  try
    repeat
      if (Found.Name <> '.') and (Found.Name <> '..') then Exit;
    until not FindNext(Found);
    Result := True;
  finally
    FindClose(Found);
  end;
end;

function FileIdentity(Info: TFileInfo): String;
begin
  Result := Format('%x-%x-%x-%x-%x', [Info.Volume, Info.IndexHigh, Info.IndexLow,
    Info.CreatedHigh, Info.CreatedLow]);
end;

{ The uninstall engine holds the data file exclusively at this point. Open
  for metadata only, to reject a copied log, reparse point or extra hard link. }
function OriginalLog(Name: String): Boolean;
var
  Handle: THandle;
  Info: TFileInfo;
begin
  Result := False;
  Handle := OpenFileHandle(Name, 0, 7, 0, 3, $00200000, 0);
  if Integer(Handle) = -1 then Exit;
  try
    Result := FileInfo(Handle, Info) and (Info.Links = 1) and
      ((Info.Attributes and (AttrDirectory or AttrReparse)) = 0) and
      (Copy(Registered('DataStamp'), 66, 100) = FileIdentity(Info));
  finally
    CloseHandle(Handle);
  end;
end;

function Fingerprint(Name: String; Expected: String; Remove: Boolean): String;
var
  Handle: THandle;
  Stream: THandleStream;
  Info: TFileInfo;
  Access, Disposition: Cardinal;
  Stamp: String;
begin
  Result := '';
  if not PlainDirectory(ExtractFileDir(Name)) then Exit;
  Access := $80000000; { GENERIC_READ }
  if Remove then Access := Access or $10000; { DELETE }
  { OPEN_EXISTING / OPEN_REPARSE_POINT. Deny concurrent writes and renames. }
  Handle := OpenFileHandle(Name, Access, 1, 0, 3, $00200000, 0);
  if Integer(Handle) = -1 then Exit;
  try
    if not FileInfo(Handle, Info) or (Info.Links <> 1) or
       ((Info.Attributes and (AttrDirectory or AttrReparse)) <> 0) or
       (Info.SizeHigh <> 0) or (Info.SizeLow > 32 * 1024 * 1024) then Exit;
    Stream := THandleStream.Create(Handle);
    try
      Stamp := Lowercase(GetSHA256OfStream(Stream)) + ':' + FileIdentity(Info);
    finally
      Stream.Free;
    end;
    if Remove then begin
      if (Expected = '') or (Stamp <> Expected) then Exit;
      Disposition := 1;
      if not SetDisposition(Handle, 4, Disposition, 4) then Exit;
    end;
    Result := Stamp;
  finally
    CloseHandle(Handle);
  end;
end;

#include "Legacy.iss"

function RegisteredUninstaller(Dir: String): String;
var
  Path, Name, Command: String;
begin
  Result := '';
  Command := Registered('UninstallString');
  Path := RemoveQuotes(Command);
  Name := ExtractFileName(Path);
  if (Length(Name) <> 12) or (CompareText(Copy(Name, 1, 5), 'unins') <> 0) or
     (StrToIntDef(Copy(Name, 6, 3), -1) < 0) or (CompareText(Copy(Name, 9, 4), '.exe') <> 0) then Exit;
  if (CompareText(AddBackslash(Dir), AddBackslash(Registered('InstallLocation'))) <> 0) or
     (CompareText(AddBackslash(Dir), AddBackslash(Registered('Inno Setup: App Path'))) <> 0) or
     (CompareText(AddBackslash(Dir) + Name, Path) <> 0) then Exit;
  Result := Path;
end;

function ValidateDestination(Dir: String): String;
var
  Uninstaller, App, License, Version, Original, Stamp: String;
  Installed, Actual: Int64;
  Header: AnsiString;
  Legacy: Boolean;
begin
  Result := BadPath;
  if not PlainDirectory(Dir) then Exit;
  if not RegKeyExists(HKA, UninstallKey) then begin
    if CompareText(Dir, DedicatedDir(Dir)) <> 0 then Exit;
    Result := ForeignFolder;
    if EmptyDestination(Dir) then Result := '';
    Exit;
  end;
  Result := Unverified;
  Uninstaller := RegisteredUninstaller(Dir);
  if Uninstaller = '' then Exit;
  Version := Registered('DisplayVersion');
  if not StrToVersion(Version, Installed) then Exit;
  Legacy := LegacyDigest(Version) <> '';
  Original := Fingerprint(Uninstaller, '', False);
  if (Original = '') or (not Legacy and (Original <> Registered('UninstallerStamp'))) then Exit;
  Stamp := Fingerprint(ChangeFileExt(Uninstaller, '.dat'), '', False);
  if (Stamp = '') or (not Legacy and (Stamp <> Registered('DataStamp'))) then Exit;
  if Legacy then begin
    { Older packages used the same 64-bit Inno log layout, without stamps. }
    if not GetPackedVersion(Uninstaller, Actual) or
       (VersionToStr(Actual) <> '51.1054.0.0') or
       not LoadStringFromFile(ChangeFileExt(Uninstaller, '.dat'), Header) or
       (Copy(Header, 1, 35) <> 'Inno Setup Uninstall Log (b) 64-bit') or
       (CompareText(String(Copy(Header, 65, 38)), '{{#AppGuid}}') <> 0) then Exit;
  end;
  if not Missing(ChangeFileExt(Uninstaller, '.msg')) then Exit;
  App := AddBackslash(Dir) + 'BravoDeck.exe';
  License := AddBackslash(Dir) + 'LICENSE';
  if not Missing(App) then begin
    Stamp := Fingerprint(App, '', False);
    if (Stamp = '') or not GetPackedVersion(App, Actual) or (Installed <> Actual) then Exit;
    if Legacy then begin
      if Copy(Stamp, 1, 64) <> LegacyDigest(Version) then Exit;
    end else if Stamp <> Registered('ProgramStamp') then Exit;
  end;
  if not Missing(License) then begin
    Stamp := Fingerprint(License, '', False);
    if Stamp = '' then Exit;
    if Legacy then begin
      if not LegacyLicense(Copy(Stamp, 1, 64)) then Exit;
    end else if Stamp <> Registered('LicenseStamp') then Exit;
  end;
  Result := '';
end;
