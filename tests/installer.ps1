# Run only after package.ps1, in a disposable Windows test environment.
# This fixture has a private AppId, registry namespace and Start menu directory.
param([string]$BuildDir = 'build', [switch]$AllUsers)
$ErrorActionPreference = 'Stop'
if ($AllUsers -and ![Security.Principal.WindowsPrincipal]::new([Security.Principal.WindowsIdentity]::GetCurrent()).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
    throw 'The all-users test requires an already elevated disposable runner.'
}
$build = (Resolve-Path $BuildDir).Path
$source = Split-Path $PSScriptRoot -Parent
$iscc = Join-Path $build 'inno/tools/ISCC.exe'
$app = Get-Item (Join-Path $build 'Release/BravoDeck.exe')
$version = $app.VersionInfo.ProductVersion.Trim()
$id = [guid]::NewGuid().ToString('D')
# Hosted workspaces can sit behind a junction. The positive cases must start
# on an ordinary local path, with a separate junction for the rejection case.
function Test-PlainBase([IO.DirectoryInfo]$Dir) {
    if ([IO.DriveInfo]::new($Dir.Root.Name).DriveType -ne 'Fixed') {
        Write-Host "Not a fixed drive: $($Dir.Root)"
        return $false
    }
    while ($Dir.Parent) {
        if (!$Dir.Exists -or ($Dir.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
            Write-Host "Unsuitable fixture ancestor: $Dir ($($Dir.Attributes))"
            return $false
        }
        $Dir = $Dir.Parent
    }
    return $true
}
$base = $build
if (!(Test-PlainBase $base)) {
    $base = [Environment]::GetFolderPath('LocalApplicationData')
    if (!$base -or !(Test-PlainBase $base)) { throw 'No ordinary local fixture directory' }
}
$root = Join-Path $base "installer-$id"
$hive = if ($AllUsers) { 'HKLM:' } else { 'HKCU:' }
$scope = if ($AllUsers) { '/ALLUSERS' } else { '/CURRENTUSER' }
$key = "$hive\Software\Microsoft\Windows\CurrentVersion\Uninstall\{$id}_is1"
$prefs = "HKCU:\Software\BravoDeck.Test.$id"
$link = "$root\Menu\BravoDeck.lnk"
$parent = "$root\音乐 tools"
$dir = "$parent\BravoDeck"
$setup = "$root\Setup.exe"
if ((Test-Path $key) -or (Test-Path $prefs) -or (Test-Path -LiteralPath $root)) { throw 'Fixture collision' }
New-Item -Type Directory -Path "$root\packaging","$root\resources","$root\Menu",$parent | Out-Null
Copy-Item -LiteralPath "$source\LICENSE" -Destination $root
Copy-Item -LiteralPath "$source\resources\BravoDeck.ico" -Destination "$root\resources"
foreach ($file in Get-ChildItem "$source\packaging" -Filter '*.iss') {
    $text = Get-Content -LiteralPath $file.FullName -Raw
    $text = $text.Replace('9164F24D-30C4-4FC9-B16D-F531D4572B0B', $id)
    $text = $text.Replace('BravoDeck.Panel',"Test.Panel.$id").Replace('BravoDeck.Resident',"Test.Tray.$id")
    $text = $text.Replace('Local\BravoDeck.Setup',"Local\Test.Setup.$id")
    $text = $text.Replace('{autopf}\BravoDeck',"$root\Default\BravoDeck").Replace('{autoprograms}\BravoDeck.lnk', $link)
    $text = $text.Replace('Software\BravoDeck',"Software\BravoDeck.Test.$id")
    $text = $text.Replace('Software\Microsoft\Windows\CurrentVersion\Run',"Software\BravoDeck.Test.$id\Run")
    $text = $text -replace '(?s)\[Run\].*?\[Code\]', '[Code]'
    if ($text -match '9164F24D|\[Run\]|\[UninstallRun\]|\{autoprograms\}|CurrentVersion\\Run|BravoDeck\.Resident|BravoDeck\.Panel') {
        throw 'Isolation failed'
    }
    Set-Content -LiteralPath "$root\packaging\$($file.Name)" -Value $text -Encoding utf8
}
function Build-Fixture {
    & $iscc /Qp "/O$root" /FSetup "/DAppVersion=$version" "/DAppExe=$($app.FullName)" "$root\packaging\BravoDeck.iss"
    if ($LASTEXITCODE) { throw 'Fixture compilation failed' }
}
function Assert-True($Condition, $Message) {
    if (!$Condition) { throw "$Message in $root" }
}
function Invoke-Fixture([string]$Target, [string]$Name, [switch]$Reject, [switch]$Uninstall) {
    $log = "$root\$Name.log"
    $arguments = "/VERYSILENT /NORESTART /SUPPRESSMSGBOXES /LOG=""$log"""
    if ($Uninstall) {
        $exe = "$Target\unins000.exe"
        Assert-True ((Get-ItemProperty -LiteralPath $key).InstallLocation.TrimEnd('\') -eq $Target) 'Wrong test target'
    } else {
        $exe = $setup
        $arguments += " $scope /DIR=""$Target"""
    }
    Assert-True ($exe.StartsWith("$root\") -and $Target.StartsWith("$root\")) 'Outside test tree'
    $result = Start-Process -FilePath $exe -ArgumentList $arguments -WindowStyle Hidden -Wait -PassThru
    if (($result.ExitCode -eq 0) -eq $Reject.IsPresent) {
        Write-Host "Unexpected result for $scope $Target"
        Get-Content -LiteralPath $log -Tail 16
        throw "$Name returned $($result.ExitCode) in $root"
    }
    Write-Host "PASS $Name"
}
Build-Fixture
Write-Host "Testing $scope in $root"
$program = "$dir\BravoDeck.exe"
$license = "$dir\LICENSE"
$notes = "$dir\作品.txt"
$external = "$root\outside"
$keep = '用户文件 / keep'
New-Item -ItemType Directory -Path $external | Out-Null
Set-Content -LiteralPath "$external\data" -Value $keep
$junction = "$root\redirect"
New-Item -ItemType Junction -Path $junction -Target $external | Out-Null
try {
    Invoke-Fixture $junction junction -Reject
    Assert-True (!(Test-Path "$external\BravoDeck")) 'Followed a junction'
} finally {
    if ((Get-Item -LiteralPath $junction).LinkType -eq 'Junction') {
        [IO.Directory]::Delete($junction, $false)
    }
}
New-Item -ItemType Directory -Path $dir | Out-Null
Set-Content -LiteralPath $license -Value $keep
Invoke-Fixture $parent occupied -Reject
Assert-True ((Get-Content -LiteralPath $license) -ceq $keep) 'Overwrote LICENSE'
Remove-Item -LiteralPath $license
Copy-Item -LiteralPath $app.FullName -Destination $program
Invoke-Fixture $dir portable -Reject
Assert-True (!(Test-Path $key) -and (Get-FileHash $program).Hash -eq (Get-FileHash $app.FullName).Hash) 'Claimed a portable copy'
Remove-Item -LiteralPath $program
Set-Content -LiteralPath "$root\Menu\BravoDeck.url" -Value $keep
Invoke-Fixture $parent parent
Assert-True ((Test-Path $program) -and (Test-Path $link) -and !(Test-Path "$dir\BravoDeck")) 'Wrong directory'
Set-Content -LiteralPath $notes -Value $keep
New-Item -ItemType Directory -Path "$dir\Personal" | Out-Null
New-Item -ItemType Junction -Path "$dir\Personal\Archive" -Target $external | Out-Null
Set-Content -LiteralPath "$dir\Personal\LICENSE" -Value $keep
New-Item -Path $prefs -Force | Out-Null
New-ItemProperty -LiteralPath $prefs -Name Device -Value 'simulated' | Out-Null
New-ItemProperty -LiteralPath $prefs -Name Unrelated -Value $keep | Out-Null
New-Item -Path "$prefs\Run" -Force | Out-Null
New-ItemProperty -LiteralPath "$prefs\Run" -Name BravoDeck -Value '"D:\Other\BravoDeck.exe" --tray' | Out-Null
Invoke-Fixture "$root\Other\BravoDeck" wrongLocation -Reject
$locked = [IO.File]::Open($program, 'Open', 'Read', 'None')
try { Invoke-Fixture $dir locked -Reject } finally { $locked.Dispose() }
$meta = (Get-ItemProperty -LiteralPath $key).DisplayVersion
try {
    Set-ItemProperty -LiteralPath $key -Name DisplayVersion -Value '0.0.2'
    Invoke-Fixture $dir versionMismatch -Reject
} finally {
    Set-ItemProperty -LiteralPath $key -Name DisplayVersion -Value $meta
}
Invoke-Fixture $dir repair
Assert-True ((Get-ChildItem -LiteralPath $dir -Filter 'unins*.dat').Count -eq 1) 'Duplicate uninstall log'
Remove-Item -LiteralPath $program
Invoke-Fixture $dir repairMissing
Assert-True ((Get-FileHash $program).Hash -eq (Get-FileHash $app.FullName).Hash) 'Repair failed'
& $iscc /Qp "/O$root" /FOlder '/DAppVersion=0.0.1' "/DAppExe=$($app.FullName)" "$root\packaging\BravoDeck.iss"
if ($LASTEXITCODE) { throw 'Older fixture failed' }
$setup = "$root\Older.exe"
Invoke-Fixture $dir downgrade -Reject
$setup = "$root\Setup.exe"
Set-Content -LiteralPath "$dir\unins000.msg" -Value $keep
Invoke-Fixture $dir unexpectedMessage -Reject
Invoke-Fixture $dir protectMessage -Uninstall -Reject
Assert-True ((Get-Content -LiteralPath "$dir\unins000.msg") -ceq $keep) 'Removed unrelated language file'
Remove-Item -LiteralPath "$dir\unins000.msg"
$logPath = "$dir\unins000.dat"
Move-Item -LiteralPath $logPath -Destination "$root\original.dat"
try {
    Copy-Item -LiteralPath "$root\original.dat" -Destination $logPath
    Invoke-Fixture $dir protectCopiedLog -Uninstall -Reject
    Assert-True ((Get-FileHash $logPath).Hash -eq (Get-FileHash "$root\original.dat").Hash) 'Lost copied log'
} finally {
    Move-Item -LiteralPath "$root\original.dat" -Destination $logPath -Force
}
Invoke-Fixture $dir uninstall -Uninstall
Assert-True ((Get-Item -LiteralPath "$dir\Personal\Archive").LinkType -eq 'Junction') 'Lost nested junction'
Assert-True ((Get-Content "$dir\Personal\Archive\data") -ceq $keep) 'Touched linked documents'
[IO.Directory]::Delete("$dir\Personal\Archive", $false)
Assert-True (!(Test-Path $key) -and !(Test-Path $program) -and !(Test-Path $license) -and !(Test-Path $link)) 'Owned files remain'
Assert-True ((Get-ItemProperty "$prefs\Run").BravoDeck -eq '"D:\Other\BravoDeck.exe" --tray') 'Removed another installation startup entry'
Assert-True ((Get-ItemProperty $prefs).Device -eq 'simulated') 'Unexpected settings cleanup'
Assert-True ((Get-Content $notes) -ceq $keep -and (Get-Content "$dir\Personal\LICENSE") -ceq $keep) 'Lost documents'
Assert-True ((Get-Content "$root\Menu\BravoDeck.url") -ceq $keep) 'Touched same-name shortcut'
$second = "$root\second\BravoDeck"
Set-Content -LiteralPath $link -Value $keep
Invoke-Fixture $second withForeignLink
Assert-True ((Get-Content $link) -ceq $keep) 'Overwrote a foreign link'
Move-Item -LiteralPath "$second\BravoDeck.exe" -Destination "$second\original"
Copy-Item -LiteralPath "$second\original" -Destination "$second\BravoDeck.exe"
Invoke-Fixture $second sameBytesDifferentFile -Reject
Set-Content -LiteralPath "$second\LICENSE" -Value $keep
Invoke-Fixture $second preserveReplacements -Uninstall
Assert-True ((Get-Content "$second\LICENSE") -ceq $keep -and (Get-Content $link) -ceq $keep) 'Lost replacement files'
Assert-True ((Get-FileHash "$second\BravoDeck.exe").Hash -eq (Get-FileHash $app.FullName).Hash) 'Lost identical copy'
Remove-Item -LiteralPath $link
$third = "$root\third\BravoDeck"
Invoke-Fixture $third third
New-Item -ItemType HardLink -Path "$external\linked" -Target "$third\LICENSE" | Out-Null
$hash = (Get-FileHash "$external\linked").Hash
Invoke-Fixture $third hardLink -Reject
Set-Content -LiteralPath $link -Value $keep
Invoke-Fixture $third preserveLinks -Uninstall
Assert-True ((Get-Content $link) -ceq $keep -and (Test-Path "$third\LICENSE") -and (Get-FileHash "$external\linked").Hash -eq $hash) 'Lost links'
Assert-True ((Get-Content "$external\data") -ceq $keep -and !(Test-Path $key)) 'Incorrect cleanup'
$fourth = "$root\fourth\BravoDeck"
Invoke-Fixture $fourth fourth
Set-ItemProperty -LiteralPath "$prefs\Run" -Name BravoDeck -Value """$fourth\BravoDeck.exe"" --tray"
Set-Content -LiteralPath "$fourth\LICENSE" -Value $keep
Invoke-Fixture $fourth changedLicense -Reject
Assert-True ((Get-Content "$fourth\LICENSE") -ceq $keep) 'Changed license was overwritten'
Invoke-Fixture $fourth preserveLicense -Uninstall
Assert-True ((Get-Content "$fourth\LICENSE") -ceq $keep) 'Changed license was removed'
Assert-True (!(Get-ItemProperty "$prefs\Run").BravoDeck) 'Owned startup entry remains'
Remove-Item -LiteralPath "$prefs\Run"
Remove-Item -LiteralPath $prefs
Write-Host 'PASS file preservation and registry boundaries'
