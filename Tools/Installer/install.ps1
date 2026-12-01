<#
.SYNOPSIS
  Installs HOLOSPHERE VIRTUAL for the current Windows user (no administrator rights needed).

.DESCRIPTION
  Started by "Install HOLOSPHERE VIRTUAL.cmd" next to this folder. Copies the program to
  %LOCALAPPDATA%\Programs\HOLOSPHERE VIRTUAL, installs the Microsoft Visual C++ runtime if it is missing (Windows
  asks for permission), creates Desktop and Start-menu shortcuts (program, video guide, beginner's guide, uninstall)
  and an entry in Settings > Apps so it can be removed like any other program. Projects in Documents\HOLOSPHERE
  VIRTUAL are never touched. Re-running it updates an existing installation.
#>
param([switch]$Quiet, [switch]$NoLaunch, [string]$InstallDir = (Join-Path $env:LOCALAPPDATA 'Programs\HOLOSPHERE VIRTUAL'))
$ErrorActionPreference = 'Stop'
$Name = 'HOLOSPHERE VIRTUAL'
$Version = '@VERSION@'
$Here = Split-Path -Parent $MyInvocation.MyCommand.Path
$Src = Join-Path (Split-Path -Parent $Here) 'Program'
function Say([string]$Message) { if (-not $Quiet) { Write-Host $Message } }

if (-not (Test-Path -LiteralPath (Join-Path $Src 'HoloSphereVirtual.exe'))) { throw "The program files were not found next to the installer ($Src). Unpack the whole download first." }
Say "Installing $Name $Version into $InstallDir ..."

# Close a running copy of this installation, then mirror the program files.
Get-Process -Name 'HoloSphereVirtual-Win64-Shipping', 'HoloSphereVirtual' -ErrorAction SilentlyContinue |
  Where-Object { $_.Path -and $_.Path.StartsWith($InstallDir, [StringComparison]::OrdinalIgnoreCase) } | Stop-Process -Force
New-Item -ItemType Directory -Force -Path $InstallDir | Out-Null
& robocopy.exe $Src $InstallDir /MIR /R:2 /W:1 /NFL /NDL /NJH /NJS /NP | Out-Null
if ($LASTEXITCODE -ge 8) { throw "Copying the program files failed (robocopy exit code $LASTEXITCODE)." }
$Uninstaller = Join-Path $InstallDir 'Uninstall HOLOSPHERE VIRTUAL.ps1'
Copy-Item -LiteralPath (Join-Path $Here 'uninstall.ps1') -Destination $Uninstaller -Force

# Microsoft Visual C++ runtime (the program needs it; the installer is shipped with the program).
$vc = Get-ItemProperty 'HKLM:\SOFTWARE\Microsoft\VisualStudio\14.0\VC\Runtimes\x64' -ErrorAction SilentlyContinue
if (-not ($vc -and $vc.Installed -eq 1)) {
  $redist = Get-ChildItem -LiteralPath $InstallDir -Recurse -Filter 'vc_redist.x64.exe' -ErrorAction SilentlyContinue | Select-Object -First 1
  if ($redist) {
    Say 'Installing the Microsoft Visual C++ runtime (Windows may ask for permission) ...'
    Start-Process -FilePath $redist.FullName -ArgumentList '/install', '/passive', '/norestart' -Wait
  }
}

# Shortcuts.
$Exe = Join-Path $InstallDir 'HoloSphereVirtual.exe'
$Guide = Join-Path $InstallDir 'HoloSphereVirtual\Documentation\User\Guide'
$PowerShellExe = Join-Path $env:WINDIR 'System32\WindowsPowerShell\v1.0\powershell.exe'
$WShell = New-Object -ComObject WScript.Shell
function New-Link([string]$Path, [string]$Target, [string]$Arguments, [string]$Description, [string]$Icon) {
  $l = $WShell.CreateShortcut($Path)
  $l.TargetPath = $Target
  if ($Arguments) { $l.Arguments = $Arguments }
  $l.WorkingDirectory = Split-Path -Parent $Target
  $l.Description = $Description
  if ($Icon) { $l.IconLocation = $Icon }
  $l.Save()
}
$Menu = Join-Path ([Environment]::GetFolderPath('Programs')) $Name
New-Item -ItemType Directory -Force -Path $Menu | Out-Null
New-Link (Join-Path ([Environment]::GetFolderPath('Desktop')) "$Name.lnk") $Exe '' 'Virtual optics laboratory' "$Exe,0"
New-Link (Join-Path $Menu "$Name.lnk") $Exe '' 'Virtual optics laboratory' "$Exe,0"
New-Link (Join-Path $Menu 'Video guide.lnk') (Join-Path $Guide 'video\holosphere_video_guide_720p.mp4') '' 'The 3-minute video guide' ''
New-Link (Join-Path $Menu "Beginner's guide.lnk") (Join-Path $Guide 'index.html') '' 'Illustrated beginner guide' ''
New-Link (Join-Path $Menu "Uninstall $Name.lnk") $PowerShellExe "-NoProfile -ExecutionPolicy Bypass -File `"$Uninstaller`"" "Remove $Name" ''

# Settings > Apps entry for the current user.
$Key = 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\HOLOSPHERE VIRTUAL'
New-Item -Path $Key -Force | Out-Null
$SizeKb = [int]((Get-ChildItem -LiteralPath $InstallDir -Recurse -File | Measure-Object Length -Sum).Sum / 1KB)
$Values = [ordered]@{
  DisplayName = $Name; DisplayVersion = $Version; Publisher = 'HOLOSPHERE VIRTUAL project'; InstallLocation = $InstallDir
  DisplayIcon = "$Exe,0"; InstallDate = (Get-Date -Format 'yyyyMMdd')
  UninstallString = "`"$PowerShellExe`" -NoProfile -ExecutionPolicy Bypass -File `"$Uninstaller`""
  QuietUninstallString = "`"$PowerShellExe`" -NoProfile -ExecutionPolicy Bypass -File `"$Uninstaller`" -Quiet"
}
foreach ($k in $Values.Keys) { Set-ItemProperty -Path $Key -Name $k -Value $Values[$k] }
foreach ($k in 'NoModify', 'NoRepair') { Set-ItemProperty -Path $Key -Name $k -Value 1 -Type DWord }
Set-ItemProperty -Path $Key -Name 'EstimatedSize' -Value $SizeKb -Type DWord

Say "Done. Start $Name from the Desktop or the Start menu. New here? Press Help (F1) in the program."
if (-not $NoLaunch) { Start-Process -FilePath $Exe }
exit 0
