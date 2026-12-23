param(
    [string]$Tag,
    [string]$BuildDir = 'build',
    [string]$OutputDir = 'dist'
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
Push-Location $root
try {
    $build = (Get-Item -LiteralPath $BuildDir).FullName
    $source = (Select-String -LiteralPath (Join-Path $build 'CMakeCache.txt') -Pattern '^CMAKE_HOME_DIRECTORY:INTERNAL=(.+)$').Matches
    if (!$source -or (Get-Item -LiteralPath $source[0].Groups[1].Value).FullName -ne $root) {
        throw "Configure this checkout with cmake -S . -B $BuildDir first"
    }
    cmake --build $build --config Release --target BravoDeck --parallel
    if ($LASTEXITCODE) { throw 'Release build failed' }
    $app = Get-Item -LiteralPath (Join-Path $build 'Release/BravoDeck.exe')
    $version = $app.VersionInfo.ProductVersion
    if ($version -notmatch '^\d+\.\d+\.\d+$' -or ($Tag -and "v$version" -ne $Tag)) {
        throw "Version mismatch: exe $version, tag $Tag"
    }
    $archive = Join-Path $build 'inno.zip'
    $digest = 'F780898E402FF80612CC8D9FCB8C6E02932BD1CB4C900FFDAA31F9341CFB49F4'
    if (!(Test-Path $archive)) {
        $url = 'https://api.nuget.org/v3-flatcontainer/tools.innosetup/6.7.3/tools.innosetup.6.7.3.nupkg'
        Invoke-WebRequest -Uri $url -OutFile "$archive.part" -TimeoutSec 120
        Move-Item -LiteralPath "$archive.part" -Destination $archive -Force
    }
    if ((Get-FileHash $archive -Algorithm SHA256).Hash -ne $digest) {
        throw 'Invalid Inno Setup package checksum'
    }
    $tools = Join-Path $build 'inno'
    Expand-Archive -LiteralPath $archive -DestinationPath $tools -Force
    $out = (New-Item -ItemType Directory -Path $OutputDir -Force).FullName
    & (Join-Path $tools 'tools/ISCC.exe') /Qp "/O$out" "/DAppVersion=$version" "/DAppExe=$($app.FullName)" 'packaging/BravoDeck.iss'
    if ($LASTEXITCODE) { throw 'Installer build failed' }
    $portable = Join-Path $out 'BravoDeck-Windows-x64.zip'
    $setup = Join-Path $out 'BravoDeck-Windows-x64-Setup.exe'
    Compress-Archive -LiteralPath $app.FullName,'LICENSE','docs/QuickStart.md' -DestinationPath $portable -Force
    Get-FileHash -LiteralPath $portable,$setup -Algorithm SHA256 |
        ForEach-Object { '{0}  {1}' -f $_.Hash.ToLowerInvariant(),(Split-Path -Leaf $_.Path) } |
        Set-Content -LiteralPath (Join-Path $out 'SHA256SUMS.txt') -Encoding ascii
} finally {
    Pop-Location
}
