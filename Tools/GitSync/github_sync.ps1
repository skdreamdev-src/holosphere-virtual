<#
.SYNOPSIS
  Commit and push this repository, plus redacted Claude Code session transcripts, to GitHub.

.DESCRIPTION
  Called by the project Stop hook (.claude/settings.json) after every Claude Code turn, and by the
  daily scheduled sync prompt. It:
    1. copies this project's Claude Code transcripts (*.jsonl) into ClaudeSessions/, replacing every
       string listed in .git/info/sync-redactions.txt (local only, never pushed) with [REDACTED];
    2. commits all changes (if any) with the repository-local identity;
    3. creates the public GitHub repository on first run (if the owner account is logged in to gh);
    4. pushes, using the owner's gh token for this one command only (never written to disk/config), or,
       when gh has no session for the owner, the owner's Git Credential Manager sign-in (VS Code / git
       sign-in; non-interactive, so an expired sign-in is reported instead of prompting).

  It never blocks Claude: it always exits 0 and reports problems as a Stop-hook systemMessage.
#>
param(
  [string]$Owner    = 'skdreamdev-src',
  [string]$RepoName = 'holosphere-virtual',
  [string]$Branch   = 'main',
  [string]$Description = 'HOLOSPHERE VIRTUAL - virtual holography engineering, CGH studio and optics research simulator (Unreal Engine 5)'
)

$ErrorActionPreference = 'Continue'
$env:GIT_TERMINAL_PROMPT = '0'   # never wait for a username/password prompt
$env:GCM_INTERACTIVE     = 'never'

$RepoRoot = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..\..')).Path
$GitDir   = Join-Path $RepoRoot '.git'
$LogFile  = Join-Path $GitDir 'holo-sync.log'
$Messages = New-Object System.Collections.Generic.List[string]

function Write-Log([string]$Text) {
  $line = '{0:u} {1}' -f (Get-Date), $Text
  try { Add-Content -LiteralPath $LogFile -Value $line -Encoding UTF8 } catch { }
}

# Plain (non-advanced) function on purpose: git flags such as -c, -m, --cached must land in $args
# instead of being bound as PowerShell parameters.
function Invoke-Git {
  $out = & git -C $RepoRoot @args 2>&1 | ForEach-Object { "$_" }
  $script:GitExit = $LASTEXITCODE
  return ($out -join "`n")
}

function Finish {
  if ($Messages.Count -gt 0) {
    $msg = 'GitHub sync: ' + ($Messages -join ' | ')
    Write-Log $msg
    @{ systemMessage = $msg } | ConvertTo-Json -Compress
  }
  if ($script:Mutex) { try { $script:Mutex.ReleaseMutex() } catch { } }
  exit 0
}

# --- one sync at a time (Stop hook and daily job can overlap) -------------------------------------
$script:Mutex = New-Object System.Threading.Mutex($false, 'Global\HoloSphereGitSync')
try { $acquired = $script:Mutex.WaitOne(0) } catch [System.Threading.AbandonedMutexException] { $acquired = $true }
if (-not $acquired) { $script:Mutex = $null; exit 0 }

if (-not (Test-Path -LiteralPath $GitDir)) {
  Invoke-Git init -b $Branch | Out-Null
}

# --- 1. copy redacted Claude Code transcripts ---------------------------------------------------
try {
  $sanitized = $RepoRoot -replace '[^A-Za-z0-9]', '-'
  $transcriptDir = Join-Path $env:USERPROFILE ".claude\projects\$sanitized"
  if (Test-Path -LiteralPath $transcriptDir) {
    $redactFile = Join-Path $GitDir 'info\sync-redactions.txt'
    $redactions = @()
    if (Test-Path -LiteralPath $redactFile) {
      $redactions = @(Get-Content -LiteralPath $redactFile -Encoding UTF8 |
        ForEach-Object { $_.Trim() } |
        Where-Object { $_ -and -not $_.StartsWith('#') } |
        Sort-Object Length -Descending)
    }
    $destDir = Join-Path $RepoRoot 'ClaudeSessions'
    New-Item -ItemType Directory -Force -Path $destDir | Out-Null
    $utf8NoBom = New-Object System.Text.UTF8Encoding($false)

    foreach ($src in Get-ChildItem -LiteralPath $transcriptDir -Filter '*.jsonl' -File) {
      # The live transcript is open for appending; read it with shared access.
      $fs = [System.IO.File]::Open($src.FullName, 'Open', 'Read', 'ReadWrite')
      try { $reader = New-Object System.IO.StreamReader($fs, [System.Text.Encoding]::UTF8); $text = $reader.ReadToEnd() }
      finally { $fs.Dispose() }

      foreach ($r in $redactions) {
        # Word-ish boundaries, where a JSON escape such as \n, \t or \r before the term also counts
        # as a boundary (transcripts are JSON, so "...\nname" must still match). A hyphen is not a word
        # character here, so a term inside a hyphenated name (such as <term>-public) is masked as well.
        $pattern = '(?:(?<=\\[ntr])|(?<![A-Za-z0-9_]))' + [regex]::Escape($r) + '(?![A-Za-z0-9_])'
        $text = [regex]::Replace($text, $pattern, '[REDACTED]', 'IgnoreCase')
      }

      $bytes = $utf8NoBom.GetByteCount($text)
      if ($bytes -gt 90MB) { $Messages.Add("skipped transcript $($src.Name) ($([math]::Round($bytes/1MB)) MB > GitHub 100 MB limit)"); continue }

      $dest = Join-Path $destDir $src.Name
      $old = if (Test-Path -LiteralPath $dest) { [System.IO.File]::ReadAllText($dest, $utf8NoBom) } else { $null }
      if ($old -ne $text) { [System.IO.File]::WriteAllText($dest, $text, $utf8NoBom) }
    }
    if ($redactions.Count -eq 0) { $Messages.Add('WARNING: no redaction list at .git/info/sync-redactions.txt - transcripts pushed unredacted') }
  }
} catch {
  $Messages.Add("transcript copy failed: $($_.Exception.Message)")
}

# --- 2. commit ----------------------------------------------------------------------------------
Invoke-Git add -A | Out-Null
Invoke-Git diff --cached --quiet | Out-Null
$committed = $false
if ($script:GitExit -ne 0) {
  $stamp = Get-Date -Format 'yyyy-MM-dd HH:mm:ss zzz'
  $out = Invoke-Git commit -q -m "Auto-sync $stamp" -m "Automatic sync of project files and Claude Code session transcripts." -m "Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>"
  if ($script:GitExit -eq 0) { $committed = $true } else { $Messages.Add("commit failed: $out"); Finish }
}

# --- 3. GitHub repository + remote --------------------------------------------------------------
$token = (& gh auth token --hostname github.com --user $Owner 2>$null | Select-Object -First 1)
if ($LASTEXITCODE -ne 0) { $token = $null }
$useGcm = $false
if (-not $token) {
  # Fallback: the owner's sign-in stored by Git Credential Manager (git / VS Code sign-in).
  $gcmAccounts = & git credential-manager github list 2>$null | ForEach-Object { "$_".Trim() }
  if ($LASTEXITCODE -eq 0 -and ($gcmAccounts -contains $Owner)) { $useGcm = $true }
  else {
    $Messages.Add("PENDING - committed locally, not pushed: no GitHub sign-in for '$Owner' (gh or Git Credential Manager). Run: gh auth login -h github.com -p https -w   (sign in as $Owner)")
    Finish
  }
}
$gcmArgs = @('-c', 'credential.helper=', '-c', 'credential.helper=manager', '-c', "credential.https://github.com.username=$Owner")

$remote = Invoke-Git remote get-url origin
if ($script:GitExit -ne 0) {
  if ($useGcm) {
    # gh is needed to create the repository; with only a Git Credential Manager sign-in it must already exist.
    $null = Invoke-Git @gcmArgs ls-remote "https://github.com/$Owner/$RepoName.git"
    if ($script:GitExit -ne 0) { $Messages.Add("PENDING - $Owner/$RepoName does not exist yet; create it (public, empty) or sign in with gh: gh auth login -h github.com -p https -w"); Finish }
  } else {
    $env:GH_TOKEN = $token
    try {
      & gh repo view "$Owner/$RepoName" --json name 2>$null | Out-Null
      if ($LASTEXITCODE -ne 0) {
        $out = & gh repo create "$Owner/$RepoName" --public --description $Description 2>&1 | ForEach-Object { "$_" }
        if ($LASTEXITCODE -ne 0) { $Messages.Add("could not create $Owner/${RepoName}: $($out -join ' ')"); Finish }
        $Messages.Add("created public repo https://github.com/$Owner/$RepoName")
      }
    } finally { Remove-Item Env:\GH_TOKEN -ErrorAction SilentlyContinue }
  }
  Invoke-Git remote add origin "https://github.com/$Owner/$RepoName.git" | Out-Null
}

# --- 4. push (gh token via env for this command only, or the owner's GCM sign-in; other helpers bypassed) --
if ($useGcm) {
  $out = Invoke-Git @gcmArgs push -u origin $Branch
  $pushExit = $script:GitExit
} else {
  $env:GH_SYNC_TOKEN = $token
  try {
    $helper = '!f() { test $1 = get && echo username=x-access-token && echo password=$GH_SYNC_TOKEN; }; f'
    $out = Invoke-Git -c credential.helper= -c "credential.helper=$helper" push -u origin $Branch
    $pushExit = $script:GitExit
  } finally { Remove-Item Env:\GH_SYNC_TOKEN -ErrorAction SilentlyContinue }
}

if ($pushExit -ne 0) {
  $Messages.Add("push failed: $($out -replace '\s+', ' ')")
} elseif ($committed) {
  $sha = (Invoke-Git rev-parse --short HEAD).Trim()
  $Messages.Add("pushed $sha to https://github.com/$Owner/$RepoName")
}
Finish
