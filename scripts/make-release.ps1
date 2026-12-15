# Builds Lapa for Windows in Release x64 and packs it into release\Lapa-<version>-win-x64.zip.
# Needs Visual Studio 2026 with the .NET desktop and C++ desktop workloads, and the Swift toolchain for Windows.
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot

$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$msbuild = & $vswhere -latest -products * -requires Microsoft.Component.MSBuild -find 'MSBuild\**\Bin\MSBuild.exe' | Select-Object -First 1
if (-not $msbuild) { throw 'MSBuild was not found. Install Visual Studio with the C++ and .NET desktop workloads.' }

& $msbuild (Join-Path $root 'Lapa.slnx') /t:Restore,Rebuild /p:Configuration=Release /p:Platform=x64 /m /nologo /v:m
if ($LASTEXITCODE -ne 0) { throw "Build failed ($LASTEXITCODE)." }

$out = Join-Path $root 'Lapa\bin\Release\net8.0-windows'
[xml]$proj = Get-Content (Join-Path $root 'Lapa\Lapa.csproj')
$version = ($proj.Project.PropertyGroup | Where-Object { $_.Version } | Select-Object -First 1).Version

$stage = Join-Path $root "release\Lapa-$version-win-x64"
if (Test-Path $stage) { Remove-Item $stage -Recurse -Force }
New-Item -ItemType Directory -Force $stage | Out-Null

$files = 'Lapa.exe', 'Lapa.dll', 'Lapa.runtimeconfig.json', 'Lapa.deps.json', 'lapa_native.dll', 'snow_core.dll'
foreach ($f in $files) {
    $src = Join-Path $out $f
    if (-not (Test-Path $src)) { throw "Missing build output: $f" }
    Copy-Item $src $stage
}
Copy-Item (Join-Path $root 'README.md'), (Join-Path $root 'LICENSE') $stage

$zip = "$stage.zip"
if (Test-Path $zip) { Remove-Item $zip -Force }
Compress-Archive -Path (Join-Path $stage '*') -DestinationPath $zip
Remove-Item $stage -Recurse -Force
"Packed $zip ($([math]::Round((Get-Item $zip).Length / 1KB)) KB)"
