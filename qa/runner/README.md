# QA self-hosted runner — setup guide (Windows 11 Pro)

Beginner walkthrough for **Phase 1**: deterministic build + tests + checks on
your own machine, driven by GitHub Actions. Phase 1 **never** launches the
game, never touches the Pico 4 / OpenXR / SteamVR, and never reads or writes
outside the runner's workspace folder.

## What you need once

| Prerequisite | Notes |
|---|---|
| Visual Studio / Build Tools with C++ | already present (your tester builds with it; `vr\build.cmd` detects VS 18/2022/2017) |
| Python 3 | `py -3` on PATH, system-wide (checks are stdlib-only) |
| Git for Windows | system-wide; without it builds still work but version falls back to `dev` |
| GitHub owner access to this repo | Settings → Actions → Runners |
| ~10 minutes + one password you save | |

## Setup (once, elevated)

1. Clone (or use an existing clone of) this repository anywhere — e.g.
   `C:\src\NFS-Most-Wanted-2005-PCVR-mod`.
2. Open **Terminal (Admin)** (right-click Start) and run:

   ```
   powershell -NoProfile -ExecutionPolicy Bypass -File C:\src\NFS-Most-Wanted-2005-PCVR-mod\qa\runner\Setup-QARunner.ps1
   ```

3. The script:
   - creates the dedicated **non-administrator** account `qa-runner`
     (auto-generates and shows the password **once** — store it),
   - downloads the official runner to `C:\QA-Runner`,
   - asks for the **registration token**:
     GitHub → **Settings → Actions → Runners → New runner → Windows x64** → copy token,
   - registers the runner (interactive mode — no Windows service, so the GPU
     render tests get a real desktop session),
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
