$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'
$folder = Join-Path ([IO.Path]::GetTempPath()) ([Guid]::NewGuid().ToString())
$archiveHash = '65372E8CB593C608186DCF1B7C717FBE46B2FE454F2EA5C3991DB4F0079AD660'
$msiHash = 'EC8D72167F9A2CEE52A001B462A980020DE120422ABDF6B55D76FCACD163F1AD'
$result = 1
try {
    $null = New-Item -ItemType Directory -Path $folder
    if ($offline) {
        Add-Type -AssemblyName System.Windows.Forms
        $picker = New-Object Windows.Forms.OpenFileDialog
        $picker.Filter = 'SK02 driver|*.zip;*.msi'
        if ($picker.ShowDialog() -ne 'OK') { exit 1602 }
        $archive = $picker.FileName
    } else {
        $archive = Join-Path $folder 'sk02.zip'
        $page = [Uri]'https://support.fosiaudio.com/products/sk02'
        $html = Invoke-WebRequest -UseBasicParsing -Uri $page -TimeoutSec 30
        $link = $html.Links | Where-Object { $_.href -match 'sk02(%20| )driver\.zip' } | Select-Object -First 1
        if (!$link) { throw 'Download missing' }
        $uri = [Uri]::new($page, [Net.WebUtility]::HtmlDecode($link.href))
        if ($uri.Scheme -ne 'https' -or $uri.Host -ne $page.Host) { throw 'Unexpected host' }
        Invoke-WebRequest -UseBasicParsing -Uri $uri -OutFile $archive -TimeoutSec 120
    }
    $msi = Join-Path $folder 'BravoHDSwPkgSetup.msi'
    if ([IO.Path]::GetExtension($archive) -eq '.msi') {
        Copy-Item -LiteralPath $archive -Destination $msi
    } else {
        if ((Get-FileHash -LiteralPath $archive -Algorithm SHA256).Hash -ne $archiveHash) { exit 13 }
        Add-Type -AssemblyName System.IO.Compression.FileSystem
        $zip = [IO.Compression.ZipFile]::OpenRead($archive)
        try {
            $entry = $zip.GetEntry('SaviAudioBravoHDSwPkg_HsDriverASIOiAP_20201231_v3p11p0p28/BravoHDSwPkgSetup.msi')
            [IO.Compression.ZipFileExtensions]::ExtractToFile($entry, $msi)
        } finally {
            $zip.Dispose()
        }
    }
    if ((Get-FileHash -LiteralPath $msi -Algorithm SHA256).Hash -ne $msiHash) { exit 13 }
    $arguments = '/i ' + [char]34 + $msi + [char]34 + ' /norestart'
    $install = Start-Process -FilePath (Join-Path ([Environment]::SystemDirectory) 'msiexec.exe') -ArgumentList $arguments -Wait -PassThru
    $result = $install.ExitCode
} finally {
    if (Test-Path -LiteralPath $folder) {
        Remove-Item -LiteralPath $folder -Recurse -Force -ErrorAction SilentlyContinue
    }
}
exit $result
