param([string]$Tag)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
Push-Location $root
try {
    $version = (Get-Item 'build/Release/BravoDeck.exe').VersionInfo.ProductVersion
    if ($version -notmatch '^\d+\.\d+\.\d+$' -or ($Tag -and "v$version" -ne $Tag)) {
        throw "Version mismatch: exe $version, tag $Tag"
    }
    $archive = 'build/inno.zip'
    $digest = 'F780898E402FF80612CC8D9FCB8C6E02932BD1CB4C900FFDAA31F9341CFB49F4'
    if (!(Test-Path $archive)) {
        $url = 'https://api.nuget.org/v3-flatcontainer/tools.innosetup/6.7.3/tools.innosetup.6.7.3.nupkg'
        Invoke-WebRequest -Uri $url -OutFile "$archive.part" -TimeoutSec 120
        Move-Item -LiteralPath "$archive.part" -Destination $archive -Force
    }
    if ((Get-FileHash $archive -Algorithm SHA256).Hash -ne $digest) {
        throw 'Invalid Inno Setup package checksum'
    }
    Expand-Archive -LiteralPath $archive -DestinationPath 'build/inno' -Force
    $null = New-Item -ItemType Directory -Path dist -Force
    & 'build/inno/tools/ISCC.exe' /Qp "/DAppVersion=$version" 'packaging/BravoDeck.iss'
    if ($LASTEXITCODE) { throw 'Installer build failed' }
    $portable = 'dist/BravoDeck-Windows-x64.zip'
    $setup = 'dist/BravoDeck-Windows-x64-Setup.exe'
    Compress-Archive -LiteralPath 'build/Release/BravoDeck.exe','LICENSE','docs/QuickStart.md' -DestinationPath $portable -Force
    Get-FileHash -LiteralPath $portable,$setup -Algorithm SHA256 |
        ForEach-Object { '{0}  {1}' -f $_.Hash.ToLowerInvariant(),(Split-Path -Leaf $_.Path) } |
        Set-Content -LiteralPath 'dist/SHA256SUMS.txt' -Encoding ascii
} finally {
    Pop-Location
}
