<#
.SYNOPSIS
  Package HOLOSPHERE VIRTUAL for Win64 (BuildCookRun) into Saved/Packages/<Config>.
  RunUAT's batch scripts mishandle paths containing parentheses, so the build goes through a junction (C:\HoloBuild).
#>
param([ValidateSet('Shipping','Development')] [string]$Config = 'Shipping', [string]$EngineDir = 'C:\Program Files\Epic Games\UE_5.8', [string]$Junction = 'C:\HoloBuild')
$ErrorActionPreference = 'Stop'
$Root = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..\..')).Path
if (-not (Test-Path -LiteralPath $Junction)) { cmd /c mklink /J "$Junction" "$Root" | Out-Null }
$Out = Join-Path $Junction "Saved\Packages\$Config"
$log = Join-Path $Root "Saved\Packages\package_$Config.log"
New-Item -ItemType Directory -Force -Path (Split-Path $log) | Out-Null
$sw = [Diagnostics.Stopwatch]::StartNew()
& (Join-Path $EngineDir 'Engine\Build\BatchFiles\RunUAT.bat') BuildCookRun "-project=$Junction\HoloSphereVirtual.uproject" -noP4 -platform=Win64 "-clientconfig=$Config" -build -cook -stage -pak -iostore -archive "-archivedirectory=$Out" -utf8output -unattended -nodebuginfo *> $log
$code = $LASTEXITCODE
Write-Host ("BuildCookRun {0} exit {1} in {2:N0} s; log {3}" -f $Config, $code, $sw.Elapsed.TotalSeconds, $log)
exit $code
