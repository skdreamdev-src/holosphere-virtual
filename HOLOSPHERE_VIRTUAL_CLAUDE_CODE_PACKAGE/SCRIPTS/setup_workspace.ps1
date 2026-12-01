param(
  [string]$ProjectPath = "."
)
$ErrorActionPreference = "Stop"
Write-Host "HOLOSPHERE VIRTUAL workspace preparation"
Write-Host "Target: $ProjectPath"
if (!(Test-Path $ProjectPath)) {
  New-Item -ItemType Directory -Path $ProjectPath | Out-Null
}
Write-Host "Next: open this folder in Claude Code and follow START_HERE_CLAUDE_CODE.md"
