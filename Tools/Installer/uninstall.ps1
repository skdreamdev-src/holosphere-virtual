<#
.SYNOPSIS
  Removes HOLOSPHERE VIRTUAL for the current user (installed by install.ps1). Projects and exports in
  Documents\HOLOSPHERE VIRTUAL and the settings in %LOCALAPPDATA%\HoloSphereVirtual are kept.
#>
param([switch]$Quiet)
$ErrorActionPreference = 'Stop'
$Name = 'HOLOSPHERE VIRTUAL'
$Key = 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\HOLOSPHERE VIRTUAL'
$Dir = (Get-ItemProperty -Path $Key -ErrorAction SilentlyContinue).InstallLocation
if (-not $Dir) { $Dir = Split-Path -Parent $MyInvocation.MyCommand.Path }

if (-not $Quiet) {
  Add-Type -AssemblyName PresentationFramework
  $answer = [System.Windows.MessageBox]::Show("Remove $Name from this computer?`n`nYour projects in Documents\HOLOSPHERE VIRTUAL are kept.", "Uninstall $Name", 'YesNo', 'Question')
  if ($answer -ne 'Yes') { exit 1 }
}

# Only ever delete a folder that really is a HOLOSPHERE VIRTUAL installation.
$IsInstall = (Test-Path -LiteralPath (Join-Path $Dir 'HoloSphereVirtual.exe')) -and ((Split-Path -Leaf $Dir) -eq $Name)
Get-Process -Name 'HoloSphereVirtual-Win64-Shipping', 'HoloSphereVirtual' -ErrorAction SilentlyContinue |
  Where-Object { $_.Path -and $_.Path.StartsWith($Dir, [StringComparison]::OrdinalIgnoreCase) } | Stop-Process -Force
Remove-Item -LiteralPath (Join-Path ([Environment]::GetFolderPath('Desktop')) "$Name.lnk") -Force -ErrorAction SilentlyContinue
Remove-Item -LiteralPath (Join-Path ([Environment]::GetFolderPath('Programs')) $Name) -Recurse -Force -ErrorAction SilentlyContinue
Remove-Item -Path $Key -Recurse -Force -ErrorAction SilentlyContinue
if ($IsInstall) { Remove-Item -LiteralPath $Dir -Recurse -Force -ErrorAction SilentlyContinue }

if (-not $Quiet) { [System.Windows.MessageBox]::Show("$Name was removed. Your projects are still in Documents\HOLOSPHERE VIRTUAL.", "Uninstall $Name") | Out-Null }
exit 0
