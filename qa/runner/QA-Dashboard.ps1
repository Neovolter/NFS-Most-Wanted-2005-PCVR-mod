#Requires -Version 5.1
<#
  QA runner dashboard - small GUI for day-to-day management:
  runner status, start/stop, run the Phase 1 suite locally, open reports/logs.

  Run it as the qa-runner account for full functionality (Run QA now needs an
  interactive session so the D3D9 render tests have a GPU window). As any other
  account it still shows status and opens reports.
#>
param(
    [string]$RunnerDir = 'C:\QA-Runner'
)

Add-Type -AssemblyName System.Windows.Forms
Add-Type -AssemblyName System.Drawing
[System.Windows.Forms.Application]::EnableVisualStyles()

function Find-Workspace {
    $w = Join-Path $RunnerDir '_work'
    if (-not (Test-Path $w)) { return $null }
    $hit = Get-ChildItem $w -Recurse -Depth 4 -Filter 'phase1.ps1' -ErrorAction SilentlyContinue |
        Where-Object { $_.FullName -match '\\qa\\phase1\.ps1$' } |
        Select-Object -First 1
    if ($hit) { return (Split-Path (Split-Path $hit.FullName -Parent) -Parent) }
    return $null
}

function Get-RunnerState {
    $p = Get-Process -Name 'Runner.Listener' -ErrorAction SilentlyContinue
    if ($p) {
        $diag = Get-ChildItem (Join-Path $RunnerDir '_diag') -File -ErrorAction SilentlyContinue |
            Sort-Object LastWriteTime -Descending | Select-Object -First 1
        $last = if ($diag) { $diag.LastWriteTime.ToString('yyyy-MM-dd HH:mm:ss') } else { 'n/a' }
        return "RUNNING (listener pid $($p.Id)) - last log activity: $last"
    }
    if (Test-Path (Join-Path $RunnerDir '.runner')) {
        return 'STOPPED (registered, not running) - press Start runner'
    }
    return 'NOT SET UP - run Setup-QARunner.ps1 first'
}

$form = New-Object System.Windows.Forms.Form
$form.Text = 'NFSMW VR - QA runner dashboard'
$form.Size = New-Object System.Drawing.Size(620, 430)
$form.StartPosition = 'CenterScreen'
$form.FormBorderStyle = 'FixedSingle'
$form.MaximizeBox = $false

$lblStatus = New-Object System.Windows.Forms.Label
$lblStatus.Location = New-Object System.Drawing.Point(15, 15)
$lblStatus.Size = New-Object System.Drawing.Size(575, 45)
$lblStatus.Text = 'status: ' + (Get-RunnerState)
$form.Controls.Add($lblStatus)

$lblWs = New-Object System.Windows.Forms.Label
$lblWs.Location = New-Object System.Drawing.Point(15, 62)
$lblWs.Size = New-Object System.Drawing.Size(575, 32)
$ws = Find-Workspace
$lblWs.Text = if ($ws) { "workspace: $ws" } else { 'workspace: not found yet (runs after the first CI job)' }
$form.Controls.Add($lblWs)

function Add-Button([string]$Text, [int]$X, [int]$Y, [scriptblock]$Action) {
    $b = New-Object System.Windows.Forms.Button
    $b.Location = New-Object System.Drawing.Point($X, $Y)
    $b.Size = New-Object System.Drawing.Size(185, 34)
    $b.Text = $Text
    $b.Add_Click($Action)
    $script:form.Controls.Add($b)
}

Add-Button 'Start runner' 15 105 {
    if (-not (Test-Path (Join-Path $RunnerDir 'run.cmd'))) { [System.Windows.Forms.MessageBox]::Show('run.cmd not found in ' + $RunnerDir + '. Run Setup-QARunner.ps1 first.', 'QA') | Out-Null; return }
    Start-Process -FilePath 'cmd.exe' -ArgumentList '/k', "`"`"$RunnerDir\run.cmd`"`"" -WorkingDirectory $RunnerDir
    $lblStatus.Text = 'status: ' + (Get-RunnerState)
}
Add-Button 'Stop runner' 210 105 {
    Get-Process -Name 'Runner.Listener', 'Runner.Worker' -ErrorAction SilentlyContinue | Stop-Process -Force
    Start-Sleep -Seconds 1
    $lblStatus.Text = 'status: ' + (Get-RunnerState)
}
Add-Button 'Refresh status' 405 105 {
    $lblStatus.Text = 'status: ' + (Get-RunnerState)
    $w = Find-Workspace
    $lblWs.Text = if ($w) { "workspace: $w" } else { 'workspace: not found yet (runs after the first CI job)' }
    $script:ws = $w
}
Add-Button 'Run QA now (full suite)' 15 150 {
    $w = Find-Workspace
    if (-not $w) { [System.Windows.Forms.MessageBox]::Show('Workspace not found yet - it appears after the first CI job completes.', 'QA') | Out-Null; return }
    Start-Process -FilePath 'powershell.exe' `
        -ArgumentList '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', (Join-Path $w 'qa\phase1.ps1') `
        -WorkingDirectory $w
}
Add-Button 'Open QA report' 210 150 {
    $w = Find-Workspace
    $r = if ($w) { Join-Path $w 'qa\out\REPORT.md' } else { $null }
    if ($r -and (Test-Path $r)) { Start-Process $r }
    else { [System.Windows.Forms.MessageBox]::Show('No report yet - run QA first.', 'QA') | Out-Null }
}
Add-Button 'Open runner logs' 405 150 {
    $d = Join-Path $RunnerDir '_diag'
    if (Test-Path $d) { Start-Process explorer.exe $d }
    else { [System.Windows.Forms.MessageBox]::Show('No _diag folder yet.', 'QA') | Out-Null }
}
Add-Button 'Install autostart (this user)' 15 195 {
    $startup = [Environment]::GetFolderPath('Startup')
    $wsh = New-Object -ComObject WScript.Shell
    $lnk = $wsh.CreateShortcut((Join-Path $startup 'QA-Runner.lnk'))
    $lnk.TargetPath = 'cmd.exe'
    $lnk.Arguments = '/k ""' + (Join-Path $RunnerDir 'run.cmd') + '""'
    $lnk.WorkingDirectory = $RunnerDir
    $lnk.Description = 'QA self-hosted runner'
    $lnk.Save()
    [System.Windows.Forms.MessageBox]::Show("Autostart shortcut installed for $([Environment]::UserName).`n(Only useful when run as the qa-runner account.)", 'QA') | Out-Null
}
Add-Button 'Close' 405 195 { $form.Close() }

$lblHelp = New-Object System.Windows.Forms.Label
$lblHelp.Location = New-Object System.Drawing.Point(15, 245)
$lblHelp.Size = New-Object System.Drawing.Size(575, 130)
$lblHelp.Text = @"
Typical loop:
  1. qa-runner logged in, runner RUNNING (Idle on GitHub).
  2. Push to main / arena/**  ->  Actions 'QA Phase 1' runs automatically.
  3. Open the commit's check -> report in the job summary; files in the artifact.
  'Run QA now' executes the identical suite locally (qa\phase1.ps1).
Phase 1 never launches the game or touches OpenXR. See qa\SECURITY.md.
"@
$form.Controls.Add($lblHelp)

$timer = New-Object System.Windows.Forms.Timer
$timer.Interval = 5000
$timer.Add_Tick({ $lblStatus.Text = 'status: ' + (Get-RunnerState) })
$timer.Start()

[void]$form.ShowDialog()
