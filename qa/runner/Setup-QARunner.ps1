#Requires -Version 5.1
<#
  One-time, elevated setup for the QA self-hosted GitHub Actions runner.

  What it does (all reversible, all documented in qa\runner\README.md):
    1. verifies system-wide Git + Python are on the MACHINE PATH - the only
       PATH the runner account sees (fail closed if missing)
    2. downloads the official GitHub Actions runner to C:\QA-Runner
       (honors -Proxy, else the HTTPS_PROXY / HTTP_PROXY environment vars)
    3. registers it against this repository with your one-time token
    4. creates a dedicated local NON-administrator account (default qa-runner)
    5. grants the qa-runner account modify rights on that folder only
    6. plants a Startup shortcut so the runner starts when qa-runner logs in

  What it never does: installs no services, changes no OpenXR/runtime/game
  settings, touches no files outside C:\QA-Runner + the new account's Startup
  folder, and never writes your token to disk.

  Run elevated:  right-click Start > Terminal(Admin), then:
    powershell -NoProfile -ExecutionPolicy Bypass -File .\Setup-QARunner.ps1
#>
param(
    [string]$RepoUrl  = 'https://github.com/Neovolter/NFS-Most-Wanted-2005-PCVR-mod',
    [string]$RunnerDir = 'C:\QA-Runner',
    [string]$Account   = 'qa-runner',
    [string]$Proxy     = ''
)

$ErrorActionPreference = 'Stop'

# Proxy: explicit -Proxy wins, else honor the standard env vars. Set those
# MACHINE-wide (system properties) so the runner process, started by the
# qa-runner account, inherits them too (tester readiness finding: this
# machine reaches GitHub only via a local proxy).
if (-not $Proxy) {
    if ($env:HTTPS_PROXY) { $Proxy = $env:HTTPS_PROXY }
    elseif ($env:HTTP_PROXY) { $Proxy = $env:HTTP_PROXY }
}

# --- elevate once if needed ---------------------------------------------------
$isAdmin = ([Security.Principal.WindowsPrincipal] [Security.Principal.WindowsIdentity]::GetCurrent()
    ).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)
if (-not $isAdmin) {
    $argList = "-NoProfile -ExecutionPolicy Bypass -File `"$PSCommandPath`"" +
               " -RepoUrl '$RepoUrl' -RunnerDir '$RunnerDir' -Account '$Account'"
    Start-Process powershell.exe -Verb RunAs -ArgumentList $argList
    exit 0
}

Write-Host '=== QA runner setup ===' -ForegroundColor Cyan
Write-Host "Repository : $RepoUrl"
Write-Host "Runner dir : $RunnerDir"
Write-Host "Account    : $Account"
if ($Proxy) { Write-Host "Proxy      : $Proxy" }
Write-Host ''

# --- prerequisites: qa-runner sees the MACHINE PATH only ----------------------
# Per-user installs (scoop shims, AppData) live under C:\Users\<setup-user>,
# whose ACL the runner account cannot even traverse - a runner configured
# against them dies at checkout/preflight. Fail closed here instead
# (tester readiness finding).
$machineDirs = ([Environment]::GetEnvironmentVariable('Path', 'Machine') -split ';') |
    Where-Object { $_ }
$machineGit = $null
$machinePy = $null
foreach ($d in $machineDirs) {
    $d = $d.Trim().Trim('"')
    if (-not $d) { continue }
    $g = Join-Path $d 'git.exe'
    if (-not $machineGit -and (Test-Path -LiteralPath $g -ErrorAction SilentlyContinue)) { $machineGit = $g }
    if (-not $machinePy) {
        foreach ($n in 'python.exe', 'py.exe') {
            $c = Join-Path $d $n
            if (Test-Path -LiteralPath $c -ErrorAction SilentlyContinue) { $machinePy = $c; break }
        }
    }
}
$missing = @()
if (-not $machineGit) { $missing += 'Git for Windows' }
if (-not $machinePy) { $missing += 'Python 3' }
if ($missing.Count -gt 0) {
    Write-Host "[FAIL] not on the MACHINE PATH: $($missing -join ', ')" -ForegroundColor Red
    Write-Host '  The runner account only sees the system PATH; per-user installs' -ForegroundColor Red
    Write-Host '  (scoop, AppData) cannot work for it. Install system-wide (keep the' -ForegroundColor Red
    Write-Host '  default "install for all users / add to PATH"), then re-run this' -ForegroundColor Red
    Write-Host '  script. See qa\runner\README.md prerequisites.' -ForegroundColor Red
    exit 1
}
Write-Host "[ok] machine PATH provides git ($machineGit)" -ForegroundColor Green
Write-Host "[ok] machine PATH provides python ($machinePy)" -ForegroundColor Green

# Membership helper: every local group the account belongs to EXCEPT the
# default Users group (S-1-5-32-545). SID-based, so localized Windows cannot
# dodge the check; the WinNT provider reads the account's own group list (no
# per-group member translation, which breaks on MSA/AAD principals). Throws
# when membership cannot be enumerated - callers fail closed (follow-up
# review finding 2: validate memberships, refuse if the check cannot run).
function Get-NonStandardGroupList([string]$UserName) {
    try {
        $account = [ADSI]"WinNT://./$UserName,user"
        $groups = @($account.Groups())
    } catch {
        throw "cannot enumerate memberships for '$UserName': $($_.Exception.Message)"
    }
    if ($groups.Count -eq 0) {
        throw "membership enumeration for '$UserName' returned 0 groups - cannot verify"
    }
    $offenders = @()
    foreach ($g in $groups) {
        try {
            $sid = New-Object System.Security.Principal.SecurityIdentifier(([ADSI]$g).objectSid, 0)
        } catch {
            throw "cannot resolve a group of '$UserName' to a SID: $($_.Exception.Message)"
        }
        if ($sid.Value -ne 'S-1-5-32-545') {
            $offenders += $sid.Value + ' (' + ([ADSI]$g).Name + ')'
        }
    }
    return $offenders
}

# --- 1. download the official runner -----------------------------------------
if (-not (Test-Path (Join-Path $RunnerDir '.runner'))) {
    New-Item -ItemType Directory -Force -Path $RunnerDir | Out-Null
    Write-Host '[..] downloading latest GitHub Actions runner release...'
    if ($Proxy) { Write-Host "    using proxy: $Proxy" }
    $irm = @{ Uri    = 'https://api.github.com/repos/actions/runner/releases/latest'
              Headers = @{ 'User-Agent' = 'qa-runner-setup' } }
    if ($Proxy) { $irm['Proxy'] = $Proxy }
    $rel = Invoke-RestMethod @irm
    $asset = $rel.assets | Where-Object { $_.name -like 'actions-runner-win-x64-*.zip' } | Select-Object -First 1
    if (-not $asset) { throw 'runner release asset not found' }
    $zip = Join-Path $env:TEMP $asset.name
    $iwr = @{ Uri = $asset.browser_download_url; OutFile = $zip }
    if ($Proxy) { $iwr['Proxy'] = $Proxy }
    Invoke-WebRequest @iwr
    Expand-Archive -Path $zip -DestinationPath $RunnerDir -Force
    Remove-Item $zip -Force
    Write-Host "[ok] runner $($rel.tag_name) extracted to $RunnerDir" -ForegroundColor Green
} else {
    Write-Host '[ok] runner already present in $RunnerDir (skipping download).' -ForegroundColor Green
}

# --- 2. register against the repository --------------------------------------
if (-not (Test-Path (Join-Path $RunnerDir '.runner'))) {
    Write-Host ''
    Write-Host 'Paste the runner registration token.' -ForegroundColor Yellow
    Write-Host 'GitHub > Settings > Actions > Runners > New runner > Windows x64 > copy the token'
    $token = Read-Host 'Token'
    if ([string]::IsNullOrWhiteSpace($token)) { throw 'no token provided' }
    Push-Location $RunnerDir
    try {
        cmd /c "config.cmd --unattended --url `"$RepoUrl`" --token `"$token`" --name `"$env:COMPUTERNAME-qa`" --replace 2>&1" |
            ForEach-Object { Write-Host "  $_" }
    } finally {
        Pop-Location
        $token = $null  # never persisted
    }
    if (-not (Test-Path (Join-Path $RunnerDir '.runner'))) { throw 'registration failed - see output above' }
    Write-Host '[ok] runner registered (interactive mode: NO Windows service, so render tests get a real GPU session).' -ForegroundColor Green
}

# --- 3. dedicated non-admin account ------------------------------------------
$plainPwd = $null
$existing = Get-LocalUser -Name $Account -ErrorAction SilentlyContinue
if ($existing) {
    # Reuse only when memberships are VERIFIED Users-only (qa/SECURITY.md):
    # catches any privileged group, not just Administrators (follow-up
    # review finding 2), and fails closed if the check cannot complete.
    try {
        $offenders = @(Get-NonStandardGroupList $Account)
    } catch {
        Write-Host "[FAIL] membership check could not be completed: $($_.Exception.Message)" -ForegroundColor Red
        Write-Host "  Fail-closed: the account is accepted only when its memberships" -ForegroundColor Red
        Write-Host "  can be verified as Users-only. Nothing was configured." -ForegroundColor Red
        exit 1
    }
    if ($offenders.Count -gt 0) {
        Write-Host "[FAIL] existing account '$Account' has memberships beyond Users:" -ForegroundColor Red
        foreach ($o in $offenders) { Write-Host "         $o" -ForegroundColor Red }
        Write-Host "  qa/SECURITY.md requires the runner account's only local membership" -ForegroundColor Red
        Write-Host "  to be Users. Fix: remove it from those groups (lusrmgr.msc) or delete" -ForegroundColor Red
        Write-Host "  the account, then re-run this script. Nothing was configured." -ForegroundColor Red
        exit 1
    }
    Write-Host "[ok] account '$Account' already exists - Users-only membership verified, reusing it." -ForegroundColor Green
} else {
    Write-Host ''
    Write-Host 'Press Enter to auto-generate a strong password for the new account, or type your own:' -ForegroundColor Yellow
    $typed = Read-Host
    if ([string]::IsNullOrWhiteSpace($typed)) {
        $bytes = New-Object byte[] 24
        [System.Security.Cryptography.RandomNumberGenerator]::Create().GetBytes($bytes)
        $alphabet = 'abcdefghijkmnopqrstuvwxyzABCDEFGHJKLMNPQRSTUVWXYZ23456789!@#$%^&*'
        $plainPwd = -join (0..23 | ForEach-Object { $alphabet[$bytes[$_] % $alphabet.Length] })
    } else {
        $plainPwd = $typed
    }
    net user $Account $plainPwd /add | Out-Null
    if ($LASTEXITCODE -ne 0) { throw "net user failed (exit $LASTEXITCODE). Use a password with upper+lower+digit+symbol, 12+ chars, no spaces." }
    # deliberately NOT added to any group: default Users membership only -
    # belt-and-suspenders: verify Users-only for real before going on; any
    # enumeration failure throws, so this fails closed too.
    try {
        $offenders = @(Get-NonStandardGroupList $Account)
    } catch {
        throw "membership check could not be completed after account creation: $($_.Exception.Message)"
    }
    if ($offenders.Count -gt 0) {
        throw "account '$Account' has non-Users memberships after creation: $($offenders -join ', ') - aborting before any runner config."
    }
    Write-Host "[ok] non-administrator account '$Account' created (Users-only verified)." -ForegroundColor Green
    Write-Host ''
    Write-Host '======================================================' -ForegroundColor Magenta
    Write-Host " ACCOUNT PASSWORD (shown once, store it now):" -ForegroundColor Magenta
    Write-Host "   user: $Account" -ForegroundColor Magenta
    Write-Host "   pass: $plainPwd" -ForegroundColor Magenta
    Write-Host "   (a later failure re-runs silently without re-showing this;" -ForegroundColor Magenta
    Write-Host "    if lost: elevate and run:  net user $Account *)" -ForegroundColor Magenta
    Write-Host '======================================================' -ForegroundColor Magenta
    Write-Host ''
}

# --- 4. folder ACL for the dedicated account only ----------------------------
icacls $RunnerDir /grant "${Account}:(OI)(CI)M" /T /C | Out-Null
Write-Host "[ok] modify rights granted to '$Account' on $RunnerDir" -ForegroundColor Green

# --- 5. Startup shortcut so the runner starts at qa-runner logon -------------
$startup = "C:\Users\$Account\AppData\Roaming\Microsoft\Windows\Start Menu\Programs\Startup"
New-Item -ItemType Directory -Force -Path $startup | Out-Null
# make sure the account owns its (pre-created) profile tree for first logon
icacls "C:\Users\$Account" /grant "${Account}:(OI)(CI)F" /T /C 2>$null | Out-Null
$wsh = New-Object -ComObject WScript.Shell
$lnk = $wsh.CreateShortcut((Join-Path $startup 'QA-Runner.lnk'))
$lnk.TargetPath = 'cmd.exe'
$lnk.Arguments = '/k ""' + (Join-Path $RunnerDir 'run.cmd') + '""'
$lnk.WorkingDirectory = $RunnerDir
$lnk.Description = 'QA self-hosted runner - starts when the qa-runner account logs in'
$lnk.Save()
Write-Host "[ok] autostart shortcut planted for '$Account'." -ForegroundColor Green

Write-Host ''
Write-Host '=== Setup complete. Next steps ===' -ForegroundColor Cyan
Write-Host @"
 1. Save the account password shown above (if one was generated).
 2. Press Win+L > Switch user > sign in as '$Account'.
    The QA-Runner console window starts automatically; leave it running and
    switch back - your own desktop session is untouched.
 3. Verify: GitHub > Settings > Actions > Runners should show '$env:COMPUTERNAME-qa' as Idle.
 4. Optional dashboard (status / local runs / reports), from a clone of the repo:
       powershell -NoProfile -ExecutionPolicy Bypass -File qa\runner\QA-Dashboard.ps1
 5. First test: push any commit to main or an arena/** branch, or run
    Actions > QA Phase 1 > Run workflow, then open the check on the commit.

 Security notes and manual GitHub settings: qa\SECURITY.md
 Full walkthrough + troubleshooting:            qa\runner\README.md
"@
