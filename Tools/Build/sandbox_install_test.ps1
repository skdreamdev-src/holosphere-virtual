<#
.SYNOPSIS
  Clean-machine install test of the packaged build inside Windows Sandbox (a fresh Windows image without the VC++
  runtime or any developer tools).

.DESCRIPTION
  One-time setup (administrator PowerShell, then reboot):
    Enable-WindowsOptionalFeature -Online -FeatureName Containers-DisposableClientVM -All
  Then, as a normal user:
    powershell -ExecutionPolicy Bypass -File Tools/Build/sandbox_install_test.ps1 [-Config Shipping] [-TimeoutMinutes 20]

  The package folder is mapped read-only into the sandbox. Inside, the logon script:
    1. copies the package to C:\HoloInstall;
    2. installs the staged prerequisite (Engine\Extras\Redist\en-us\vc_redist.x64.exe /install /quiet /norestart);
    3. runs HoloSphereVirtual.exe -HoloScreenshotTour -unattended (software rendering if no GPU is shared);
    4. copies the screenshots, the exit codes and a file listing to the mapped results folder.
  The host waits for result.json and prints it. Results: Saved/SandboxInstallTest/<timestamp>/.
  Status: prepared but not yet run (Windows Sandbox was not enabled on the development PC).
#>
param([ValidateSet('Shipping','Development')] [string]$Config = 'Shipping', [int]$TimeoutMinutes = 20)
$ErrorActionPreference = 'Stop'
$Root = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..\..')).Path
$Package = Join-Path $Root "Saved\Packages\$Config\Windows"
if (-not (Test-Path -LiteralPath (Join-Path $Package 'HoloSphereVirtual.exe'))) { throw "No packaged build at $Package; run Tools/Build/package.ps1 first." }
if (-not (Test-Path "$env:windir\System32\WindowsSandbox.exe")) {
  Write-Host 'Windows Sandbox is not enabled. In an administrator PowerShell run:'
  Write-Host '  Enable-WindowsOptionalFeature -Online -FeatureName Containers-DisposableClientVM -All'
  Write-Host 'then reboot and run this script again.'
  exit 2
}
$Stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
$Results = Join-Path $Root "Saved\SandboxInstallTest\$Stamp"
New-Item -ItemType Directory -Force -Path $Results | Out-Null

$guestPkg = 'C:\Users\WDAGUtilityAccount\Desktop\Package'
$guestOut = 'C:\Users\WDAGUtilityAccount\Desktop\Results'
$inner = @'
$ErrorActionPreference = 'Continue'
$out = 'C:\Users\WDAGUtilityAccount\Desktop\Results'
$r = [ordered]@{ started = (Get-Date).ToString('o'); os = (Get-CimInstance Win32_OperatingSystem).Caption }
$r.vcruntime_before = Test-Path "$env:windir\System32\vcruntime140.dll"
Copy-Item -Recurse -Force 'C:\Users\WDAGUtilityAccount\Desktop\Package' 'C:\HoloInstall'
$redist = Get-ChildItem 'C:\HoloInstall' -Recurse -Filter vc_redist.x64.exe | Select-Object -First 1
if ($redist) { $p = Start-Process $redist.FullName -ArgumentList '/install','/quiet','/norestart' -Wait -PassThru; $r.vcredist_exit = $p.ExitCode } else { $r.vcredist_exit = 'not staged' }
$r.vcruntime_after = Test-Path "$env:windir\System32\vcruntime140.dll"
$sw = [Diagnostics.Stopwatch]::StartNew()
$g = Start-Process 'C:\HoloInstall\HoloSphereVirtual.exe' -ArgumentList '-HoloScreenshotTour','-unattended','-windowed','-ResX=1280','-ResY=720' -PassThru
if (-not $g.WaitForExit(900000)) { Stop-Process -Id $g.Id -Force; $r.app_exit = 'timeout' } else { $r.app_exit = $g.ExitCode }
$r.app_seconds = [int]$sw.Elapsed.TotalSeconds
$shots = Join-Path $env:LOCALAPPDATA 'HoloSphereVirtual\Saved\HoloSphere\Screenshots'
if (Test-Path $shots) { Copy-Item "$shots\*.png" $out -Force; $r.screenshots = @(Get-ChildItem $shots -Filter *.png).Count } else { $r.screenshots = 0 }
$logs = Join-Path $env:LOCALAPPDATA 'HoloSphereVirtual\Saved\Logs'
if (Test-Path $logs) { Copy-Item "$logs\*" $out -Force -ErrorAction SilentlyContinue }
$r.finished = (Get-Date).ToString('o')
$r | ConvertTo-Json | Set-Content -Encoding utf8 (Join-Path $out 'result.json')
'@
Set-Content -LiteralPath (Join-Path $Results 'sandbox_run.ps1') -Value $inner -Encoding UTF8
$wsb = @"
<Configuration>
  <MemoryInMB>8192</MemoryInMB>
  <Networking>Disable</Networking>
  <MappedFolders>
    <MappedFolder><HostFolder>$Package</HostFolder><SandboxFolder>$guestPkg</SandboxFolder><ReadOnly>true</ReadOnly></MappedFolder>
    <MappedFolder><HostFolder>$Results</HostFolder><SandboxFolder>$guestOut</SandboxFolder><ReadOnly>false</ReadOnly></MappedFolder>
  </MappedFolders>
  <LogonCommand><Command>powershell.exe -ExecutionPolicy Bypass -File $guestOut\sandbox_run.ps1</Command></LogonCommand>
</Configuration>
"@
$wsbPath = Join-Path $Results 'install_test.wsb'
Set-Content -LiteralPath $wsbPath -Value $wsb -Encoding UTF8
Start-Process -FilePath $wsbPath
$deadline = (Get-Date).AddMinutes($TimeoutMinutes)
$result = Join-Path $Results 'result.json'
while (-not (Test-Path -LiteralPath $result) -and (Get-Date) -lt $deadline) { Start-Sleep -Seconds 10 }
if (-not (Test-Path -LiteralPath $result)) { Write-Host "No result after $TimeoutMinutes minutes; see $Results"; exit 1 }
Get-Content -LiteralPath $result -Raw
$j = Get-Content -LiteralPath $result -Raw | ConvertFrom-Json
if ($j.app_exit -eq 0 -and $j.screenshots -ge 8) { Write-Host "CLEAN INSTALL TEST: PASS ($Results)"; exit 0 }
Write-Host "CLEAN INSTALL TEST: FAIL ($Results)"
exit 1
