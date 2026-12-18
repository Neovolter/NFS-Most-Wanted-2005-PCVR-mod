#Requires -Version 5.1
<#
  QA Phase 1 orchestrator - build, deterministic tests, source/package checks,
  machine-readable summary.json + human-readable REPORT.md.

  Runs two ways with identical logic:
    CI:    .github/workflows/qa-phase1.yml on the self-hosted runner
    Local: qa\runner\QA-Dashboard.ps1 "Run QA now", or: .\qa\phase1.ps1

  Hard limits (Phase 1): never launches the game, never touches OpenXR/SteamVR,
  never reads or writes outside this repository working tree.
#>
param(
    [switch]$SkipRenderTests
)

$ErrorActionPreference = 'Continue'
$repoRoot = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
Set-Location $repoRoot
$outDir = Join-Path $repoRoot 'qa\out'
New-Item -ItemType Directory -Force -Path $outDir | Out-Null
Get-ChildItem $outDir -File -ErrorAction SilentlyContinue | Remove-Item -Force

$steps = @()
function Add-Step([string]$Name, [string]$Status, [string]$Detail, [double]$Seconds) {
    $script:steps += [pscustomobject]@{
        step    = $Name
        status  = $Status      # pass | fail | skipped
        detail  = $Detail
        seconds = [math]::Round($Seconds, 1)
    }
    Write-Host ("[{0}] {1} - {2}" -f $Status.ToUpper(), $Name, $Detail)
}
function Write-Utf8NoBom([string]$Path, [string]$Text) {
    [System.IO.File]::WriteAllText($Path, $Text, (New-Object System.Text.UTF8Encoding($false)))
}

# --- python discovery (checks and report are stdlib-only Python 3) ------------
$pyExe = $null
$pyArgs = @()
if (Get-Command py -ErrorAction SilentlyContinue) {
    $pyExe = 'py'; $pyArgs = @('-3')
} elseif (Get-Command python -ErrorAction SilentlyContinue) {
    $pyExe = 'python'
} elseif (Get-Command python3 -ErrorAction SilentlyContinue) {
    $pyExe = 'python3'
}
if (-not $pyExe) {
    $msg = 'Python 3 not found (py -3 / python). Install Python 3 and re-run.'
    Add-Step 'preflight-python' 'fail' $msg 0
    Write-Utf8NoBom (Join-Path $outDir 'steps.json') (ConvertTo-Json -InputObject @($steps) -Depth 5)
    Write-Utf8NoBom (Join-Path $outDir 'REPORT.md') ("# QA Phase 1`n`n**FAIL** - $msg`n")
    exit 1
}
$pyVer = (& $pyExe @pyArgs --version 2>&1 | Out-String).Trim()
Add-Step 'preflight-python' 'pass' $pyVer 0

# --- 1. source integrity -------------------------------------------------------
$sw = [System.Diagnostics.Stopwatch]::StartNew()
& $pyExe @pyArgs (Join-Path $repoRoot 'qa\checks\source_integrity.py') --repo $repoRoot --out (Join-Path $outDir 'source_integrity.json')
$rc = $LASTEXITCODE
$sw.Stop()
if ($rc -eq 0) {
    Add-Step 'source-integrity' 'pass' 'balance, conflict markers, LF endings, KEEP/forbidden symbols - see source_integrity.json' $sw.Elapsed.TotalSeconds
} else {
    Add-Step 'source-integrity' 'fail' "exit=$rc - see qa/out/source_integrity.json" $sw.Elapsed.TotalSeconds
}

# --- 2. build: vr\build.cmd -> bin\d3d9.dll (x86), host (x64), crashdump (x86)
$sw = [System.Diagnostics.Stopwatch]::StartNew()
$buildLog = Join-Path $outDir 'build.log'
Push-Location (Join-Path $repoRoot 'vr')
cmd /c ".\build.cmd 2>&1" | Tee-Object -FilePath $buildLog
$buildRc = $LASTEXITCODE
Pop-Location
$sw.Stop()
$warnCount = @(Select-String -Path $buildLog -Pattern ': warning [A-Za-z]+\d+' -ErrorAction SilentlyContinue).Count
if ($buildRc -ne 0) {
    Add-Step 'build' 'fail' "build.cmd exit=$buildRc - see qa/out/build.log" $sw.Elapsed.TotalSeconds
} elseif ($warnCount -gt 0) {
    Add-Step 'build' 'fail' "$warnCount compiler/linker warnings (policy: 0) - see qa/out/build.log" $sw.Elapsed.TotalSeconds
} else {
    Add-Step 'build' 'pass' 'exit=0, 0 warnings: d3d9.dll + nfsmw_vr_host.exe + nfsmw_crashdump.exe' $sw.Elapsed.TotalSeconds
}

# --- 3. existing unit tests (vr\tests\run.cmd - no game, no GPU) --------------
$sw = [System.Diagnostics.Stopwatch]::StartNew()
$unitLog = Join-Path $outDir 'run_unit.log'
Push-Location (Join-Path $repoRoot 'vr\tests')
cmd /c "run.cmd 2>&1" | Tee-Object -FilePath $unitLog
$unitRc = $LASTEXITCODE
Pop-Location
$sw.Stop()
$skips = @(Select-String -Path $unitLog -Pattern '^SKIP ' -ErrorAction SilentlyContinue | ForEach-Object { $_.Line })
$skipNote = if ($skips.Count -gt 0) { (" ({0})" -f ($skips -join '; ')) } else { '' }
if ($unitRc -eq 0) {
    Add-Step 'unit-tests' 'pass' "exit=0$skipNote - see qa/out/run_unit.log" $sw.Elapsed.TotalSeconds
} else {
    Add-Step 'unit-tests' 'fail' "exit=$unitRc - see qa/out/run_unit.log" $sw.Elapsed.TotalSeconds
}

# --- 4. existing render tests (D3D9 HAL + window: need an interactive session) -
if ($SkipRenderTests) {
    Add-Step 'render-tests' 'skipped' 'switch -SkipRenderTests' 0
} elseif ($env:SESSIONNAME -eq 'Services') {
    Add-Step 'render-tests' 'skipped' 'non-interactive session0 (service mode): D3D9 HAL tests need a logged-in session - start the runner from the qa-runner desktop, or run .\qa\phase1.ps1 locally' 0
} else {
    $sw = [System.Diagnostics.Stopwatch]::StartNew()
    Push-Location (Join-Path $repoRoot 'vr\tests')
    cmd /c "hud_probe_run.cmd 2>&1"     | Tee-Object -FilePath (Join-Path $outDir 'hud_probe_render.log')
    $r1 = $LASTEXITCODE
    cmd /c "spectator_render_run.cmd 2>&1" | Tee-Object -FilePath (Join-Path $outDir 'spectator_render.log')
    $r2 = $LASTEXITCODE
    Pop-Location
    $sw.Stop()
    if ($r1 -eq 0 -and $r2 -eq 0) {
        Add-Step 'render-tests' 'pass' 'hud_probe_render_tests + spectator_render_tests exit=0' $sw.Elapsed.TotalSeconds
    } else {
        Add-Step 'render-tests' 'fail' "hud_probe=$r1 spectator=$r2 - see qa/out/*_render.log" $sw.Elapsed.TotalSeconds
    }
}

# --- 5. package verification (PE machine, exports vs d3d9.def, sizes, SHA-256)
$sw = [System.Diagnostics.Stopwatch]::StartNew()
& $pyExe @pyArgs (Join-Path $repoRoot 'qa\checks\package_verify.py') --bin vr/bin --def-file vr/src/d3d9.def --out (Join-Path $outDir 'package_verify.json')
$rc = $LASTEXITCODE
$sw.Stop()
if ($rc -eq 0) {
    Add-Step 'package-verify' 'pass' 'PE machine types, export table, sizes, SHA-256 - see package_verify.json' $sw.Elapsed.TotalSeconds
} else {
    Add-Step 'package-verify' 'fail' "exit=$rc - see qa/out/package_verify.json" $sw.Elapsed.TotalSeconds
}

# --- 6. aggregate: steps.json + summary.json + REPORT.md + job summary --------
$json = ConvertTo-Json -InputObject @($steps) -Depth 5
Write-Utf8NoBom (Join-Path $outDir 'steps.json') $json
& $pyExe @pyArgs (Join-Path $repoRoot 'qa\checks\make_report.py') --out $outDir
exit $LASTEXITCODE
