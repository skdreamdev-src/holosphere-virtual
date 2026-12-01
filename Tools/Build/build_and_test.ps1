<#
.SYNOPSIS
  Build HoloSphereVirtual (editor target) and run the automation test suites headless.

.DESCRIPTION
  1. Standalone science tests (seconds).                      -SkipStandalone to skip
  2. UnrealBuildTool: HoloSphereVirtualEditor Win64 Development. -SkipBuild to skip
  3. UE automation tests with -nullrhi (default filter "HoloSphere"). -SkipAutomation to skip
  Writes logs and a JSON summary to Saved/TestReports/<timestamp>/.

.EXAMPLE
  powershell -ExecutionPolicy Bypass -File Tools/Build/build_and_test.ps1
  powershell -ExecutionPolicy Bypass -File Tools/Build/build_and_test.ps1 -Filter HoloSphere.Core -SkipStandalone
#>
param(
  [string]$Filter = 'HoloSphere',
  [string]$EngineDir = 'C:\Program Files\Epic Games\UE_5.8',
  [switch]$SkipStandalone,
  [switch]$SkipBuild,
  [switch]$SkipAutomation,
  [switch]$RenderOffscreen   # run automation with a real RHI (needed for GPU tests) instead of -nullrhi
)
$ErrorActionPreference = 'Stop'
$Root = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..\..')).Path
$Project = Join-Path $Root 'HoloSphereVirtual.uproject'
$stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
$ReportDir = Join-Path $Root "Saved\TestReports\$stamp"
New-Item -ItemType Directory -Force -Path $ReportDir | Out-Null
$summary = [ordered]@{ timestamp = (Get-Date).ToUniversalTime().ToString('o'); engine = $EngineDir; steps = @() }
$failed = $false

function Add-Step($name, $ok, $seconds, $detail) {
  $script:summary.steps += [ordered]@{ name = $name; ok = $ok; seconds = [math]::Round($seconds, 1); detail = $detail }
  if (-not $ok) { $script:failed = $true }
  Write-Host ("[{0}] {1} ({2:N0} s) {3}" -f ($(if ($ok) { 'PASS' } else { 'FAIL' })), $name, $seconds, $detail)
}

if (-not $SkipStandalone) {
  $sw = [Diagnostics.Stopwatch]::StartNew()
  $log = Join-Path $ReportDir 'standalone.log'
  & powershell -NoProfile -ExecutionPolicy Bypass -File (Join-Path $PSScriptRoot 'run_standalone_tests.ps1') *> $log
  $code = $LASTEXITCODE
  $tail = (Get-Content -LiteralPath $log | Select-Object -Last 1)
  Add-Step 'standalone science tests' ($code -eq 0) $sw.Elapsed.TotalSeconds $tail
}

if (-not $SkipBuild) {
  $sw = [Diagnostics.Stopwatch]::StartNew()
  $log = Join-Path $ReportDir 'build.log'
  & (Join-Path $EngineDir 'Engine\Build\BatchFiles\Build.bat') HoloSphereVirtualEditor Win64 Development "-Project=$Project" -WaitMutex -NoHotReloadFromIDE *> $log
  $code = $LASTEXITCODE
  $errors = @(Select-String -LiteralPath $log -Pattern ' error [A-Z]+\d+:|error :' | Select-Object -First 20 | ForEach-Object { $_.Line.Trim() })
  Add-Step 'UBT HoloSphereVirtualEditor Win64 Development' ($code -eq 0) $sw.Elapsed.TotalSeconds ($(if ($code -eq 0) { 'ok' } else { "exit $code; " + ($errors -join ' | ') }))
  if ($code -ne 0) { $SkipAutomation = $true }
}

if (-not $SkipAutomation) {
  $sw = [Diagnostics.Stopwatch]::StartNew()
  $log = Join-Path $ReportDir 'automation.log'
  $json = Join-Path $ReportDir 'automation'
  $rhi = if ($RenderOffscreen) { '-RenderOffscreen' } else { '-nullrhi' }
  & (Join-Path $EngineDir 'Engine\Binaries\Win64\UnrealEditor-Cmd.exe') $Project "-ExecCmds=Automation RunTests $Filter;Quit" $rhi -unattended -nopause -nosplash -NoSound "-ReportExportPath=$json" "-abslog=$log" -stdout -FullStdOutLogOutput *> (Join-Path $ReportDir 'automation.stdout.txt')
  $code = $LASTEXITCODE
  $results = Select-String -LiteralPath $log -Pattern 'Test Completed\. Result=\{(\w+)\} Name=\{([^}]*)\}' -AllMatches
  $pass = @($results | Where-Object { $_.Matches[0].Groups[1].Value -eq 'Success' }).Count
  $fail = @($results | Where-Object { $_.Matches[0].Groups[1].Value -ne 'Success' })
  $detail = "$pass passed, $($fail.Count) failed"
  if ($fail.Count -gt 0) { $detail += ': ' + (($fail | ForEach-Object { $_.Matches[0].Groups[2].Value }) -join ', ') }
  Add-Step "UE automation '$Filter' ($rhi)" (($code -eq 0) -and ($fail.Count -eq 0) -and ($pass -gt 0)) $sw.Elapsed.TotalSeconds $detail
}

$summary.ok = -not $failed
$summary | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath (Join-Path $ReportDir 'summary.json') -Encoding UTF8
Write-Host "Reports: $ReportDir"
exit $(if ($failed) { 1 } else { 0 })
