<#
.SYNOPSIS
  Builds the end-user download from a packaged build: Saved/Packages/Installer/HOLOSPHERE_VIRTUAL_Setup_<version>/
  and the same as a .zip.

.DESCRIPTION
  Layout of the download:
    Install HOLOSPHERE VIRTUAL.cmd   double-click to install for the current user (no administrator rights)
    README.txt
    setup\install.ps1, setup\uninstall.ps1   (Tools/Installer)
    Program\                         the packaged application (Tools/Build/package.ps1)
  Run Tools/Build/package.ps1 -Config Shipping first.
#>
param([ValidateSet('Shipping','Development')] [string]$Config = 'Shipping', [switch]$NoZip)
$ErrorActionPreference = 'Stop'
$Root = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..\..')).Path
$Package = Join-Path $Root "Saved\Packages\$Config\Windows"
if (-not (Test-Path -LiteralPath (Join-Path $Package 'HoloSphereVirtual.exe'))) { throw "No packaged build at $Package; run Tools/Build/package.ps1 first." }
$Version = ((Select-String -LiteralPath (Join-Path $Root 'Config\DefaultGame.ini') -Pattern '^ProjectVersion=(.+)$').Matches | Select-Object -First 1).Groups[1].Value.Trim()
if (-not $Version) { $Version = '1.0.0' }
$Out = Join-Path $Root 'Saved\Packages\Installer'
$Stage = Join-Path $Out "HOLOSPHERE_VIRTUAL_Setup_$Version"
if (Test-Path -LiteralPath $Stage) { Remove-Item -LiteralPath $Stage -Recurse -Force }
New-Item -ItemType Directory -Force -Path (Join-Path $Stage 'setup') | Out-Null
& robocopy.exe $Package (Join-Path $Stage 'Program') /MIR /R:2 /W:1 /NFL /NDL /NJH /NJS /NP | Out-Null
if ($LASTEXITCODE -ge 8) { throw "Copying the package failed (robocopy $LASTEXITCODE)." }
(Get-Content -LiteralPath (Join-Path $Root 'Tools\Installer\install.ps1') -Raw).Replace('@VERSION@', $Version) |
  Set-Content -LiteralPath (Join-Path $Stage 'setup\install.ps1') -Encoding UTF8
Copy-Item -LiteralPath (Join-Path $Root 'Tools\Installer\uninstall.ps1') -Destination (Join-Path $Stage 'setup\uninstall.ps1')
Set-Content -LiteralPath (Join-Path $Stage 'Install HOLOSPHERE VIRTUAL.cmd') -Encoding ASCII -Value @(
  '@echo off',
  'rem Installs HOLOSPHERE VIRTUAL for this Windows user (no administrator rights needed).',
  'powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0setup\install.ps1" %*',
  'if errorlevel 1 pause')
Set-Content -LiteralPath (Join-Path $Stage 'README.txt') -Encoding UTF8 -Value @(
  "HOLOSPHERE VIRTUAL $Version - virtual optics laboratory",
  '',
  'Install:   double-click "Install HOLOSPHERE VIRTUAL.cmd". The program is installed for your Windows user,',
  '           with shortcuts on the Desktop and in the Start menu (program, video guide, beginner''s guide).',
  'First start: a welcome panel offers the 3-minute video guide, the illustrated guide and a first experiment.',
  '           Help (F1) opens it again at any time.',
  'Uninstall: Start menu > HOLOSPHERE VIRTUAL > Uninstall, or Settings > Apps. Your projects in',
  '           Documents\HOLOSPHERE VIRTUAL are kept.',
  'Needs:     Windows 10/11 64-bit, a DirectX 11 graphics card. The Microsoft Visual C++ runtime is installed',
  '           automatically if missing (Windows asks for permission).',
  'Everything in HOLOSPHERE VIRTUAL is simulated; it does not describe or control any real hardware.')
$Zip = "$Stage.zip"
if (-not $NoZip) {
  if (Test-Path -LiteralPath $Zip) { Remove-Item -LiteralPath $Zip -Force }
  Add-Type -AssemblyName System.IO.Compression.FileSystem
  [IO.Compression.ZipFile]::CreateFromDirectory($Stage, $Zip, [IO.Compression.CompressionLevel]::Optimal, $true)
}
$sizeMb = (Get-ChildItem -LiteralPath $Stage -Recurse -File | Measure-Object Length -Sum).Sum / 1MB
Write-Host ("Installer folder: {0} ({1:N0} MB)" -f $Stage, $sizeMb)
if (-not $NoZip) { Write-Host ("Download: {0} ({1:N0} MB)" -f $Zip, ((Get-Item -LiteralPath $Zip).Length / 1MB)) }
exit 0
