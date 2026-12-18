#Requires -Version 5.1
<#
  One-time, elevated setup for the QA self-hosted GitHub Actions runner.

  What it does (all reversible, all documented in qa\runner\README.md):
    1. creates a dedicated local NON-administrator account (default qa-runner)
    2. downloads the official GitHub Actions runner to C:\QA-Runner
    3. registers it against this repository with your one-time token
    4. grants the qa-runner account modify rights on that folder only
    5. plants a Startup shortcut so the runner starts when qa-runner logs in

  What it never does: installs no services, changes no OpenXR/runtime/game
  settings, touches no files outside C:\QA-Runner + the new account's Startup
  folder, and never writes your token to disk.

  Run elevated:  right-click Start > Terminal(Admin), then:
    powershell -NoProfile -ExecutionPolicy Bypass -File .\Setup-QARunner.ps1
#>
param(
    [string]$RepoUrl  = 'https://github.com/Neovolter/NFS-Most-Wanted-2005-PCVR-mod',
    [string]$RunnerDir = 'C:\QA-Runner',
    [string]$Account   = 'qa-runner'
)

$ErrorActionPreference = 'Stop'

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
Write-Host ''

# --- prerequisites ------------------------------------------------------------
foreach ($need in @('git')) {
    if (-not (Get-Command $need -ErrorAction SilentlyContinue)) {
        Write-Warning "$need not found on PATH. Install Git for Windows (system-wide) before the first QA run; builds can proceed without it but git describe versioning will fall back to 'dev'."
    }
}
$py = $null
foreach ($c in 'py', 'python', 'python3') { if (Get-Command $c -ErrorAction SilentlyContinue) { $py = $c; break } }
if (-not $py) { Write-Warning 'Python 3 not found on PATH. Install Python 3 (system-wide) - the QA checks require it.' }

# --- 1. dedicated non-admin account ------------------------------------------
$plainPwd = $null
$existing = Get-LocalUser -Name $Account -ErrorAction SilentlyContinue
if ($existing) {
    # Reuse only a STANDARD user: a privileged pre-existing account would give
    # every QA job admin rights (review finding 1). SID lookup is locale-proof
    # (localized Windows names the Administrators group in the local language).
    $admins = Get-LocalGroup -SID 'S-1-5-32-544' -ErrorAction SilentlyContinue
    $isAdmin = $false
    if ($admins) {
        $isAdmin = [bool](Get-LocalGroupMember -Group $admins -ErrorAction SilentlyContinue |
            Where-Object { $_.Name -like "*\$Account" })
    }
    if ($isAdmin) {
        Write-Host "[FAIL] existing account '$Account' is a member of Administrators." -ForegroundColor Red
        Write-Host "  The QA runner must be a dedicated standard user (qa/SECURITY.md)." -ForegroundColor Red
        Write-Host "  Fix: remove it from Administrators (lusrmgr.msc) or delete the account," -ForegroundColor Red
        Write-Host "  then re-run this script. Nothing was configured." -ForegroundColor Red
        exit 1
    }
    Write-Host "[ok] account '$Account' already exists - standard user, reusing it." -ForegroundColor Green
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
    # belt-and-suspenders: verify it actually is not privileged before going on.
    $admins = Get-LocalGroup -SID 'S-1-5-32-544' -ErrorAction SilentlyContinue
    if ($admins -and (Get-LocalGroupMember -Group $admins -ErrorAction SilentlyContinue |
            Where-Object { $_.Name -like "*\$Account" })) {
        throw "account '$Account' unexpectedly landed in Administrators - aborting before any runner config."
    }
    Write-Host "[ok] non-administrator account '$Account' created." -ForegroundColor Green
    Write-Host ''
    Write-Host '======================================================' -ForegroundColor Magenta
    Write-Host " ACCOUNT PASSWORD (shown once, store it now):" -ForegroundColor Magenta
    Write-Host "   user: $Account" -ForegroundColor Magenta
    Write-Host "   pass: $plainPwd" -ForegroundColor Magenta
    Write-Host '======================================================' -ForegroundColor Magenta
    Write-Host ''
}

# --- 2. download the official runner -----------------------------------------
if (-not (Test-Path (Join-Path $RunnerDir '.runner'))) {
    New-Item -ItemType Directory -Force -Path $RunnerDir | Out-Null
    Write-Host '[..] downloading latest GitHub Actions runner release...'
    $rel = Invoke-RestMethod -Uri 'https://api.github.com/repos/actions/runner/releases/latest' `
                             -Headers @{ 'User-Agent' = 'qa-runner-setup' }
    $asset = $rel.assets | Where-Object { $_.name -like 'actions-runner-win-x64-*.zip' } | Select-Object -First 1
    if (-not $asset) { throw 'runner release asset not found' }
    $zip = Join-Path $env:TEMP $asset.name
    Invoke-WebRequest -Uri $asset.browser_download_url -OutFile $zip
    Expand-Archive -Path $zip -DestinationPath $RunnerDir -Force
    Remove-Item $zip -Force
    Write-Host "[ok] runner $($rel.tag_name) extracted to $RunnerDir" -ForegroundColor Green
} else {
    Write-Host '[ok] runner already present in $RunnerDir (skipping download).' -ForegroundColor Green
}

# --- 3. register against the repository --------------------------------------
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
