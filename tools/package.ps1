<#
Builds the release zip: dist/ModUpdater.zip, laid out to extract into the game's install folder
(the folder that holds PAYDAY3\, e.g. steamapps\common\PAYDAY3).

  PAYDAY3/Binaries/Win64/dsound.dll          loader stub
  PAYDAY3/Binaries/WinGDK/dsound.dll         loader stub (Xbox PC / Game Pass)
  PAYDAY3/Mods/ModUpdater/...                menu mod (from CrimeFactory) + Binaries/Win64/ModUpdaterAgent.dll
                                             and ModUpdaterCrashCheck.exe (crash dialog)
  README.txt

The dev ModUpdater.ini (fake server) is never included.
Usage: powershell -ExecutionPolicy Bypass -File tools/package.ps1 [-ForgedZip <path to CrimeFactory ModUpdater.zip>]
#>
param(
    [string]$ForgedZip = "$env:USERPROFILE\Desktop\PD3Modding\PD3-Modkit\Saved\ArchivedPlugins\Windows\ModUpdater.zip"
)
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
$dist = Join-Path $root "dist"
$stage = Join-Path $dist "stage"

if (-not (Test-Path $ForgedZip)) { throw "Forged menu mod not found: $ForgedZip (forge ModUpdater in CrimeFactory first)" }

Write-Host "Building Release..."
& cmake --build (Join-Path $root "build") --config Release --target ModUpdaterAgent ModUpdaterStub ModUpdaterCrashCheck | Out-Host
if ($LASTEXITCODE -ne 0) { throw "build failed" }
$agent = Join-Path $root "build\agent\Release\ModUpdaterAgent.dll"
$stub = Join-Path $root "build\stub\Release\dsound.dll"
$crash = Join-Path $root "build\agent\Release\ModUpdaterCrashCheck.exe"
foreach ($f in $agent, $stub, $crash) { if (-not (Test-Path $f)) { throw "missing build output: $f" } }

if (Test-Path $stage) { Remove-Item -Recurse -Force $stage }
$mod = Join-Path $stage "PAYDAY3\Mods\ModUpdater"
New-Item -ItemType Directory -Force $mod, (Join-Path $mod "Binaries\Win64") | Out-Null
foreach ($p in "Win64", "WinGDK") {
    $d = Join-Path $stage "PAYDAY3\Binaries\$p"
    New-Item -ItemType Directory -Force $d | Out-Null
    Copy-Item $stub (Join-Path $d "dsound.dll")
}
Expand-Archive -Path $ForgedZip -DestinationPath $mod
Copy-Item $agent (Join-Path $mod "Binaries\Win64\ModUpdaterAgent.dll")
Copy-Item $crash (Join-Path $mod "Binaries\Win64\ModUpdaterCrashCheck.exe")
Copy-Item (Join-Path $root "tools\README.txt") (Join-Path $stage "README.txt")

$ini = Get-ChildItem -Recurse -Path $stage -Filter "ModUpdater.ini"
if ($ini) { throw "dev ini leaked into the package: $($ini.FullName)" }
if (-not (Test-Path (Join-Path $mod "ModUpdater.uplugin"))) { throw "forged zip has no ModUpdater.uplugin at its root" }

$zip = Join-Path $dist "ModUpdater.zip"
if (Test-Path $zip) { Remove-Item -Force $zip }
# Not Compress-Archive: Windows PowerShell 5.1 writes backslash entry names, which other extractors mangle.
Add-Type -AssemblyName System.IO.Compression, System.IO.Compression.FileSystem
$z = [System.IO.Compression.ZipFile]::Open($zip, [System.IO.Compression.ZipArchiveMode]::Create)
try {
    Get-ChildItem -Recurse -File $stage | ForEach-Object {
        $entry = $_.FullName.Substring($stage.Length + 1).Replace('\', '/')
        [System.IO.Compression.ZipFileExtensions]::CreateEntryFromFile($z, $_.FullName, $entry) | Out-Null
    }
} finally { $z.Dispose() }
Write-Host "Wrote $zip"
Get-ChildItem -Recurse -File $stage | ForEach-Object { $_.FullName.Substring($stage.Length + 1) }
