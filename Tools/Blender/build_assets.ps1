<#
.SYNOPSIS
  Build all HOLOSPHERE VIRTUAL procedural Blender assets (wrapper around Tools/Blender/build_all.py).

.DESCRIPTION
  Uses Blender's bundled Python to run build_all.py, which launches one headless Blender process per asset
  generator in Tools/Blender/assets/. Outputs go to Art/Models/<ASSET_ID>/ and Art/Models/build_report.json.
  Exit code is 0 only if every asset passed its validation gates.

.EXAMPLE
  powershell -ExecutionPolicy Bypass -File Tools/Blender/build_assets.ps1
  powershell -ExecutionPolicy Bypass -File Tools/Blender/build_assets.ps1 -Only HV_OPT_003 -Force
  powershell -ExecutionPolicy Bypass -File Tools/Blender/build_assets.ps1 -Jobs 2 -NoPreviews
#>
param(
  [string]$Blender = $(if ($env:HV_BLENDER) { $env:HV_BLENDER } else { 'C:\Program Files\Blender Foundation\Blender 5.3\blender.exe' }),
  [string]$Only = '',
  [switch]$Force,
  [int]$Jobs = 1,
  [switch]$NoPreviews,
  [int]$Samples = 0
)
$ErrorActionPreference = 'Stop'
if (-not (Test-Path -LiteralPath $Blender)) { throw "Blender not found: $Blender (pass -Blender or set HV_BLENDER)" }
$blenderDir = Split-Path -Parent $Blender
$python = Get-ChildItem -LiteralPath $blenderDir -Recurse -Filter python.exe -ErrorAction SilentlyContinue |
  Where-Object { $_.FullName -match '\\python\\bin\\python\.exe$' } | Select-Object -First 1
if (-not $python) { throw "Blender's bundled python.exe not found under $blenderDir" }

$script = Join-Path $PSScriptRoot 'build_all.py'
$argsList = @($script, '--blender', $Blender, '--jobs', $Jobs)
if ($Only) { $argsList += @('--only', $Only) }
if ($Force) { $argsList += '--force' }
if ($NoPreviews) { $argsList += '--no-previews' }
if ($Samples -gt 0) { $argsList += @('--samples', $Samples) }

& $python.FullName @argsList
exit $LASTEXITCODE
