<#
.SYNOPSIS
  Dependency audit of a packaged HOLOSPHERE VIRTUAL build (stand-in for a clean-machine install test).

  Lists every DLL that the packaged executables and DLLs import (dumpbin /dependents) and classifies each one:
    packaged     shipped inside the package
    windows      Windows API set or a DLL whose version resource says it is part of the Windows operating system
    vc-runtime   Microsoft Visual C++ runtime: installed by the staged vc_redist.x64.exe prerequisite
    other        present on this machine but not part of Windows (would be missing on a clean machine)
    missing      not found anywhere
  Delay-loaded imports are reported separately (they are optional at start-up).
  Exit code 1 when a non-delay-loaded import is 'other' or 'missing', or the prerequisite installer is not staged.
#>
param(
	[ValidateSet('Shipping','Development')] [string]$Config = 'Shipping',
	[string]$PackageDir
)
$ErrorActionPreference = 'Stop'
$Root = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..\..')).Path
if (-not $PackageDir) { $PackageDir = Join-Path $Root "Saved\Packages\$Config\Windows" }
if (-not (Test-Path -LiteralPath $PackageDir)) { throw "Package folder not found: $PackageDir (run Tools\Build\package.ps1 first)" }

$dumpbin = Get-ChildItem -Path 'C:\Program Files*\Microsoft Visual Studio\*\*\VC\Tools\MSVC\*\bin\Hostx64\x64\dumpbin.exe' -ErrorAction SilentlyContinue |
	Sort-Object FullName -Descending | Select-Object -First 1
if (-not $dumpbin) { throw 'dumpbin.exe not found (install the MSVC build tools).' }

$binaries = Get-ChildItem -LiteralPath $PackageDir -Recurse -File | Where-Object { $_.Extension -in @('.exe', '.dll') }
$packaged = @{}
foreach ($b in $binaries) { $packaged[$b.Name.ToLowerInvariant()] = $b.FullName }

$deps = @{}   # name -> @{ Delay = $true only if every importer delay-loads it; Importers = list }
foreach ($b in $binaries) {
	$section = ''
	foreach ($line in (& $dumpbin.FullName /nologo /dependents $b.FullName)) {
		if ($line -match 'following dependencies') { $section = 'load'; continue }
		if ($line -match 'following delay load dependencies') { $section = 'delay'; continue }
		if ($line -match '^\s*Summary') { break }
		$name = $line.Trim()
		if (-not $section -or $name -notmatch '\.(dll|drv|sys)$') { continue }
		$key = $name.ToLowerInvariant()
		if (-not $deps.ContainsKey($key)) { $deps[$key] = @{ Name = $name; Delay = $true; Importers = New-Object System.Collections.Generic.List[string] } }
		if ($section -eq 'load') { $deps[$key].Delay = $false }
		$deps[$key].Importers.Add($b.Name)
	}
}

function Get-Class([string]$key) {
	if ($packaged.ContainsKey($key)) { return 'packaged', '' }
	if ($key -match '^(api|ext)-ms-') { return 'windows', 'API set' }
	foreach ($dir in @("$env:WINDIR\System32", "$env:WINDIR")) {
		$p = Join-Path $dir $key
		if (Test-Path -LiteralPath $p) {
			$vi = (Get-Item -LiteralPath $p).VersionInfo
			$product = "$($vi.ProductName)".Trim()
			if ($product -match 'Windows.*Operating System|^Windows Installer|^Internet Explorer') { return 'windows', $product }
			if ($product -match 'Visual Studio|Visual C\+\+' -or $key -match '^(msvcp|vcruntime|concrt|vccorlib|vcomp)1[0-9]') { return 'vc-runtime', $product }
			return 'other', ($(if ($product) { $product } else { 'no product name' }))
		}
	}
	return 'missing', ''
}

$rows = foreach ($key in ($deps.Keys | Sort-Object)) {
	$cls, $detail = Get-Class $key
	[pscustomobject]@{
		Dll = $deps[$key].Name; Class = $cls; DelayLoad = $deps[$key].Delay; Detail = $detail
		ImportedBy = (($deps[$key].Importers | Sort-Object -Unique) -join ', ')
	}
}

$prereq = Get-ChildItem -LiteralPath $PackageDir -Recurse -File | Where-Object { $_.Name -in @('vc_redist.x64.exe', 'UEPrereqSetup_x64.exe') }
$blocking = @($rows | Where-Object { -not $_.DelayLoad -and $_.Class -in @('other', 'missing') })

$report = Join-Path (Split-Path $PackageDir) 'dependency_audit.txt'
$lines = New-Object System.Collections.Generic.List[string]
$lines.Add("HOLOSPHERE VIRTUAL package dependency audit ($Config), $(Get-Date -Format 'yyyy-MM-dd HH:mm')")
$lines.Add("Package: $PackageDir")
$lines.Add("Binaries scanned: $($binaries.Count); distinct imports: $($rows.Count); tool: $($dumpbin.FullName)")
$lines.Add("Prerequisite installer staged: $(if ($prereq) { ($prereq | ForEach-Object { $_.FullName.Substring($PackageDir.Length + 1) }) -join ', ' } else { 'NO' })")
$lines.Add('')
foreach ($g in ($rows | Group-Object Class | Sort-Object Name)) {
	$lines.Add("[$($g.Name)] $($g.Count)")
	foreach ($r in ($g.Group | Sort-Object Dll)) {
		$lines.Add(("  {0,-40} {1}{2}  <- {3}" -f $r.Dll, $(if ($r.DelayLoad) { '(delay-load) ' } else { '' }), $r.Detail, $r.ImportedBy))
	}
}
$lines.Add('')
$lines.Add($(if ($blocking.Count -eq 0 -and $prereq) { 'RESULT: PASS - every start-up import is packaged, part of Windows, or installed by the staged VC++ prerequisite.' }
	else { "RESULT: FAIL - $($blocking.Count) start-up import(s) would be missing on a clean machine$(if (-not $prereq) { '; prerequisite installer not staged' })." }))
$lines | Set-Content -LiteralPath $report -Encoding utf8
$lines | Select-Object -First 4 | Write-Host
($rows | Group-Object Class | ForEach-Object { "$($_.Name): $($_.Count)" }) -join '; ' | Write-Host
$blocking | ForEach-Object { Write-Host ("  blocking: {0} [{1}] {2} <- {3}" -f $_.Dll, $_.Class, $_.Detail, $_.ImportedBy) }
Write-Host $lines[-1]
Write-Host "Report: $report"
exit $(if ($blocking.Count -eq 0 -and $prereq) { 0 } else { 1 })
