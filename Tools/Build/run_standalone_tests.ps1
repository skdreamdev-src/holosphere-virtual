<#
.SYNOPSIS
  Compile and run the engine-agnostic science tests without Unreal Engine (ADR-008 / ADR-010).

.DESCRIPTION
  Compiles every Plugins/HoloSphere/Source/*/Private/Science/*.cpp (solver code + tests) together with
  Tests/Standalone/standalone_main.cpp using MSVC flags that mirror UnrealBuildTool's for these modules:
  C++20, /permissive-, /W4 /WX, exceptions disabled (_HAS_EXCEPTIONS=0), /fp:precise.
  Typical turnaround is seconds, versus ~75 s for an editor automation run.

.EXAMPLE
  powershell -ExecutionPolicy Bypass -File Tools/Build/run_standalone_tests.ps1
  powershell -ExecutionPolicy Bypass -File Tools/Build/run_standalone_tests.ps1 -Filter Wave -Verbose
#>
param(
  [string]$Filter = '',
  # Restrict compilation to these modules' science sources (HoloCore is always included). Default: all.
  [string[]]$Modules = @(),
  # Wildcard for test files in HoloTests/Private/Science. Default: all tests.
  [string]$TestFiles = 'Test*.cpp',
  [switch]$Verbose,
  [switch]$Debug,
  [switch]$NoRun
)
$ErrorActionPreference = 'Stop'
# 'powershell -File x.ps1 -Modules A,B' passes one string: split on commas.
$Modules = @($Modules | ForEach-Object { $_ -split ',' } | ForEach-Object { $_.Trim() } | Where-Object { $_ })
$Root = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..\..')).Path
$tag = if ($Modules.Count -gt 0) { ($Modules -join '_') } else { 'all' }
$OutDir = Join-Path $Root "Intermediate\StandaloneTests\$tag"
New-Item -ItemType Directory -Force -Path $OutDir | Out-Null

# --- MSVC environment (imported once from vcvars64.bat) ---------------------------------------------
if (-not (Get-Command cl.exe -ErrorAction SilentlyContinue)) {
  $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
  $vs = & $vswhere -products * -latest -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
  if (-not $vs) { throw 'MSVC (VC.Tools.x86.x64) not found via vswhere.' }
  $vcvars = Join-Path $vs 'VC\Auxiliary\Build\vcvars64.bat'
  $envDump = & cmd.exe /d /c "`"$vcvars`" >nul 2>&1 && set"
  foreach ($line in $envDump) {
    $i = $line.IndexOf('=')
    if ($i -gt 0) { [Environment]::SetEnvironmentVariable($line.Substring(0, $i), $line.Substring($i + 1), 'Process') }
  }
}

# --- sources and include paths ---------------------------------------------------------------------
$srcRoot = Join-Path $Root 'Plugins\HoloSphere\Source'
$testDir = Join-Path $srcRoot 'HoloTests\Private\Science'
$sources = @()
foreach ($m in Get-ChildItem -Path $srcRoot -Directory) {
  if ($m.Name -eq 'HoloTests') { continue }
  if ($Modules.Count -gt 0 -and $m.Name -ne 'HoloCore' -and ($Modules -notcontains $m.Name)) { continue }
  $sci = Join-Path $m.FullName 'Private\Science'
  if (Test-Path -LiteralPath $sci) { $sources += @(Get-ChildItem -LiteralPath $sci -Filter *.cpp | ForEach-Object { $_.FullName }) }
}
# -like supports [..] character classes (Get-ChildItem -Filter does not).
$sources += @(Get-ChildItem -LiteralPath $testDir -File | Where-Object { $_.Name -like $TestFiles } | ForEach-Object { $_.FullName })
$sources += (Join-Path $Root 'Tests\Standalone\standalone_main.cpp')
$includes = @()
foreach ($m in Get-ChildItem -Path $srcRoot -Directory) {
  foreach ($sub in 'Public', 'Private') {
    $p = Join-Path $m.FullName $sub
    if (Test-Path -LiteralPath $p) { $includes += "/I`"$p`"" }
  }
}

$opt = if ($Debug) { '/Od', '/Zi', '/RTC1' } else { '/O2' }
$flags = @('/nologo', '/std:c++20', '/permissive-', '/Zc:__cplusplus', '/Zc:preprocessor', '/utf-8', '/W4', '/WX',
  '/wd4100', '/wd4127', '/EHs-c-', '/D_HAS_EXCEPTIONS=0', '/fp:precise', '/MD', '/MP', '/DNOMINMAX', '/DHOLO_STANDALONE=1') + $opt

$exe = Join-Path $OutDir 'holo_science_tests.exe'
$rsp = Join-Path $OutDir 'compile.rsp'
$lines = $flags + $includes + ($sources | ForEach-Object { "`"$_`"" }) + @("/Fo`"$OutDir\\`"", "/Fe`"$exe`"", "/Fd`"$OutDir\\`"")
Set-Content -LiteralPath $rsp -Value $lines -Encoding ASCII

Write-Host "Compiling $($sources.Count) translation units..."
$sw = [Diagnostics.Stopwatch]::StartNew()
& cl.exe "@$rsp" 2>&1 | Where-Object { $_ -notmatch '^\S+\.cpp$' } | ForEach-Object { Write-Host $_ }
if ($LASTEXITCODE -ne 0) { Write-Host "BUILD FAILED ($([int]$sw.Elapsed.TotalSeconds) s)"; exit 2 }
Write-Host "Build OK ($([int]$sw.Elapsed.TotalSeconds) s)"
if ($NoRun) { exit 0 }

# Exporter fixtures for the model-import tests (TestDesignerFixtures.cpp).
$env:HOLO_FIXTURE_DIR = Join-Path $Root 'Tests\Fixtures'
$runArgs = @()
if ($Filter) { $runArgs += $Filter }
if ($Verbose) { $runArgs += '--verbose' }
& $exe @runArgs
exit $LASTEXITCODE
