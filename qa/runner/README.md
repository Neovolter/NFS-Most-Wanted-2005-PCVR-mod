# QA self-hosted runner — setup guide (Windows 11 Pro)

Beginner walkthrough for **Phase 1**: deterministic build + tests + checks on
your own machine, driven by GitHub Actions. Phase 1 **never** launches the
game, never touches the Pico 4 / OpenXR / SteamVR, and never reads or writes
outside the runner's workspace folder.

## What you need once

| Prerequisite | Notes |
|---|---|
| Visual Studio / Build Tools with C++ | already present (your tester builds with it; `vr\build.cmd` detects VS 18/2022/2017) |
| Python 3 | **system-wide** ("install for all users", keep add-to-PATH) - setup **fails closed** if only per-user |
| Git for Windows | **system-wide** (same) - required: `actions/checkout` needs git on the machine PATH |
| GitHub owner access to this repo | Settings → Actions → Runners (registration token) |
| GitHub reachable via proxy (this machine) | set `HTTPS_PROXY` **machine-wide** before setup - see "Proxy" below |
| ~10 minutes + one password you save | |

## Who does what

| Who | What |
|---|---|
| **Owner** (repo admin, at the keyboard) | the 3 repository settings in [`qa/SECURITY.md`](../SECURITY.md); machine-wide proxy variables + system-wide Git/Python installs; running the elevated setup (UAC + two prompts: password, token); **Win+L → switch user** to start the runner |
| **Tester** (shell, no elevation) | pre-checks (machine PATH, GitHub reachability), confirming runs are green, reading artifacts/reports, day-to-day dashboard, writing test reports |

The elevation boundary is a Windows security feature: a non-elevated shell
cannot drive UAC or the setup console, so those steps stay with the person
at the keyboard. Everything after setup is scriptable.

## Setup (once, elevated)

1. Clone (or use an existing clone of) this repository anywhere — e.g.
   `C:\src\NFS-Most-Wanted-2005-PCVR-mod`.
2. Open **Terminal (Admin)** (right-click Start) and run:

   ```
   powershell -NoProfile -ExecutionPolicy Bypass -File C:\src\NFS-Most-Wanted-2005-PCVR-mod\qa\runner\Setup-QARunner.ps1
   ```

3. The script, in order (fail-closed at every step):
   - verifies **Git + Python are on the machine PATH** (the only PATH the
     runner account sees - per-user installs under `C:\Users\...` are
     invisible to it) and stops with instructions if not,
   - downloads the official runner to `C:\QA-Runner` (honors `-Proxy` or the
     `HTTPS_PROXY`/`HTTP_PROXY` environment variables),
   - asks for the **registration token**:
     GitHub → **Settings → Actions → Runners → New runner → Windows x64** → copy token,
     and registers the runner (interactive mode - no Windows service, so the
     GPU render tests get a real desktop session),
   - creates the dedicated **non-administrator** account `qa-runner`
     (auto-generates and shows the password **once** - store it; a later
     failure re-runs silently without re-showing it),
   - grants `qa-runner` modify rights on `C:\QA-Runner` only,
   - plants a Startup shortcut so the runner starts when `qa-runner` logs in.

## Go live (once)

4. **Win+L → Switch user → sign in as `qa-runner`** (first login creates its
   profile). A console window opens running the runner — leave it, switch back.
   Your own desktop session is never touched.
5. Confirm: GitHub → Settings → Actions → Runners → `<COMPUTERNAME>-qa` shows
   **Idle**.
6. Trigger the first run: push any commit to `main` or an `arena/**` branch
   (or Actions → **QA Phase 1** → Run workflow).

## Reading results

| Where | What |
|---|---|
| Commit **Checks** tab | the `Build, tests, checks` check (pass/fail) |
| Job **Summary** page | human-readable `REPORT.md` rendered inline |
| Job **Artifacts** | `qa-phase1-<run>` — `summary.json`, all logs, `d3d9.dll` + host + crashdump (14-day retention; no obj/, no PDBs) |
| On disk (after a run) | `<repo>\qa\out\` — `summary.json` (machine), `REPORT.md`, every log |

## Dashboard

```
powershell -NoProfile -ExecutionPolicy Bypass -File qa\runner\QA-Dashboard.ps1
```

Buttons: runner status, Start/Stop runner, **Run QA now** (identical suite,
locally), open report, open runner logs, install autostart for the current
account.

## Proxy (this machine reaches GitHub only via a local proxy)

Elevated PowerShell, once (adjust the port to your proxy's real listen port):

```powershell
[Environment]::SetEnvironmentVariable('HTTP_PROXY',  'http://127.0.0.1:7897', 'Machine')
[Environment]::SetEnvironmentVariable('HTTPS_PROXY', 'http://127.0.0.1:7897', 'Machine')
[Environment]::SetEnvironmentVariable('NO_PROXY',    'localhost,127.0.0.1',    'Machine')
```

Start the proxy app **before** QA runs: setup uses these variables for its
download, and the runner process (started by `qa-runner`) inherits them.

## Troubleshooting

| Symptom | Cause / fix |
|---|---|
| Job sits **Queued** forever | runner offline → sign in as `qa-runner` (Startup should start it) or press **Start runner** in the dashboard |
| `render-tests` shows **SKIPPED** (non-interactive session) | runner not in a logged-in session; run as `qa-runner` desktop session, or run `.\qa\phase1.ps1` locally |
| `vcvars32.bat not found` | VS C++ not installed system-wide, or a non-detected edition — `vr\build.cmd` lists the four paths it probes |
| `Python 3 not found` | install Python 3 system-wide so both your account and `qa-runner` see it (check PATH) |
| `git describe` → version `dev` | Git missing for `qa-runner` — install system-wide |
| Runner shows Offline after reboot | accounts don't auto-login; sign in to `qa-runner` once after boot (or keep the machine awake) |
| Token invalid on re-setup | delete the runner in the GitHub UI first, then re-run setup (it passes `--replace`) |
| Setup: `[FAIL] not on the MACHINE PATH` | per-user Git/Python - install system-wide ("for all users"), re-run setup |
| Setup: download or token step times out | proxy not running or not set - start it, set machine `HTTPS_PROXY` (see Proxy), re-run |
| Password lost (account already exists) | elevated: `net user qa-runner *` sets a new one; setup never re-shows a password |
| Want a clean slate | GitHub UI → remove runner; admin: `C:\QA-Runner\config.cmd remove --unattended`; optionally `net user qa-runner /delete` |

## Uninstall

1. GitHub → Settings → Actions → Runners → **Remove** the runner.
2. Elevated: `cd C:\QA-Runner && config.cmd remove --unattended`, delete `C:\QA-Runner`.
3. Optional: `net user qa-runner /delete` (also deletes the profile on prompt).

## Boundaries (Phase 1)

- Runs **only** inside `C:\QA-Runner\_work\...` (the repo workspace).
- No game launch, no `N:\GAME`, no mod installation, no OpenXR/SteamVR
  changes, no Screen Control / test harness — the tester's 68-run game
  automation stays exactly as it is (Phase 2 may *report*; it will not drive).
- Workflow triggers only on same-repo pushes — fork PR code never executes.
  Full threat model: [`qa/SECURITY.md`](../SECURITY.md).
