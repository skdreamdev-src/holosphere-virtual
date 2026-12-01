<#
.SYNOPSIS
  Package HOLOSPHERE VIRTUAL for Win64 (BuildCookRun) into Saved/Packages/<Config>.
  -prereqs stages the engine's redistributable prerequisites (Engine\Extras\Redist\en-us: VC++ runtime) next to the
  game so a clean machine can install them; Tools\Build\audit_package.ps1 lists what the executable still needs.
  RunUAT's batch scripts mishandle paths containing parentheses, so the build goes through a junction (C:\HoloBuild).
  The editor (for cooking) and the game target are compiled first with Build.bat -WaitMutex, which queues behind any
  other UnrealBuildTool run on this machine (UBT and UAT allow one instance per engine); BuildCookRun (-WaitMutex) cooks, stages and
  archives with -skipbuild, and is retried while another UBT instance holds the lock. Exit code 0 only on success.
#>
param([ValidateSet('Shipping','Development')] [string]$Config = 'Shipping', [string]$EngineDir = 'C:\Program Files\Epic Games\UE_5.8',
  [string]$Junction = 'C:\HoloBuild', [int]$Retries = 6)
$ErrorActionPreference = 'Stop'
$Root = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..\..')).Path
if (-not (Test-Path -LiteralPath $Junction)) { cmd /c mklink /J "$Junction" "$Root" | Out-Null }
$Project = "$Junction\HoloSphereVirtual.uproject"
$Out = Join-Path $Junction "Saved\Packages\$Config"
$log = Join-Path $Root "Saved\Packages\package_$Config.log"
New-Item -ItemType Directory -Force -Path (Split-Path $log) | Out-Null
$sw = [Diagnostics.Stopwatch]::StartNew()
$build = Join-Path $EngineDir 'Engine\Build\BatchFiles\Build.bat'
foreach ($t in @(@('HoloSphereVirtualEditor', 'Development'), @('HoloSphereVirtual', $Config)))
{
  & $build $t[0] Win64 $t[1] "-Project=$Project" -WaitMutex *> "$log.build_$($t[0]).txt"
  if ($LASTEXITCODE -ne 0) { Write-Host "Build $($t[0]) $($t[1]) failed (exit $LASTEXITCODE); see $log.build_$($t[0]).txt"; exit $LASTEXITCODE }
}
$code = 1
for ($i = 1; $i -le $Retries; $i++)
{
  & (Join-Path $EngineDir 'Engine\Build\BatchFiles\RunUAT.bat') BuildCookRun "-project=$Project" -noP4 -platform=Win64 "-clientconfig=$Config" -skipbuild -cook -stage -pak -iostore -prereqs -archive "-archivedirectory=$Out" -utf8output -unattended -nodebuginfo -WaitMutex *> $log
  $code = $LASTEXITCODE
  $conflict = Select-String -LiteralPath $log -Pattern 'ConflictingInstance|conflicting instance' -Quiet
  if ($code -eq 0 -or -not $conflict) { break }
  Write-Host "Another UnrealBuildTool instance holds the lock; retry $i of $Retries in 60 s"
  Start-Sleep -Seconds 60
}
Write-Host ("BuildCookRun {0} exit {1} in {2:N0} s; log {3}" -f $Config, $code, $sw.Elapsed.TotalSeconds, $log)
exit $code
