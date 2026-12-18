# QA Phase 1 — security model and required manual settings

## What Phase 1 executes, and where

| Surface | Reality |
|---|---|
| Trigger | `push` to same-repo branches (`main`, `arena/**`) + manual `workflow_dispatch`. **No `pull_request` trigger** → code from fork PRs never reaches the runner. |
| Workspace | Only the runner's own workspace (`C:\QA-Runner\_work\<repo>\...`), wiped by `actions/checkout` (`clean: true`) between runs. Never `N:\GAME`, never the mod install, never the tester's tooling. |
| Actions used | Exactly two, both official GitHub, **pinned to full commit SHAs**: `actions/checkout@3d3c42e…` (v7.0.1), `actions/upload-artifact@cf430e0…` (v7.0.2). No third-party actions. |
| Token scope | Workflow declares `permissions: contents: read` — the job token cannot write code, comment, label, or manage issues. |
| Secrets | None used. The runner registration token is entered once during setup, consumed by `config.cmd`, never written to any repo file or log by our scripts. |
| Concurrency | `concurrency: qa-phase1-<ref>` with `cancel-in-progress: false` → runs are serialized; one job at a time on the machine (also guarantees a build can never overlap a game test session). |
| Process | Dedicated local **non-administrator** account `qa-runner`, no group memberships beyond default Users, no personal logins, no browser use. |
| Game / VR | Phase 1 scripts hard-limit themselves to build + compile-time tests + file checks. No game launch, no OpenXR, no Pico 4, no Screen Control. |

## Threat model

| Threat | Status |
|---|---|
| Attacker opens a fork PR with malicious workflow | **Blocked** — no `pull_request`/`pull_request_target` trigger exists; fork code never runs. Belt-and-braces: enable "Require approval for first-time contributors" (setting below). |
| Contributor with write access pushes a malicious workflow edit | **Partially mitigated** — they could already push code (inherent to write access). Mitigations: require-PR ruleset on `main` (below) so every workflow change is at least a visible PR; workflow runs with `contents: read` only; actions pinned to SHAs; runner account has no credentials and only `C:\QA-Runner` write access. **Honest limitation:** in a solo repository GitHub cannot enforce a second human's review of your own PRs — required-CODEOWNERS review would deadlock (you cannot approve your own PR). The PR record + CI gate is the practical ceiling. |
| Stolen/leaked runner registration token | Tokens are short-lived and single-use; `config.cmd` consumes it. The persisted credential lives in `C:\QA-Runner\.runner`, which only Administrators and `qa-runner` can read (ACL applied by setup). Rotate by removing the runner in the GitHub UI and re-running setup. |
| Runner workspace poisoning between runs | `actions/checkout` performs `git clean -ffdx` by default → each run starts from a pristine tree. |
| Artifact exfiltration | Artifacts are **outputs only** (binaries, logs, JSON/MD reports), uploaded with `contents: read`-only token, 14-day retention. No secrets exist in the job to steal. |
| Supply chain (actions) | Two official actions, SHA-pinned. Runner itself is downloaded from GitHub's official `actions/runner` releases at setup time (HTTPS + GitHub API). |

## Manual GitHub settings (owner, one time)

The API token available to the agent cannot change repository settings, so
apply these in the UI:

1. **Settings → Actions → General → Workflow permissions**
   → select **"Read repository contents permissions"** → Save.
   (Our workflow also self-restricts with `permissions: contents: read`;
   this makes read the repo-wide default for any future workflow.)
2. **Settings → Actions → General → Pull request approvals**
   → enable **"Require approval for first-time contributors"**.
3. **Settings → Rules → Rulesets → New ruleset → Branch ruleset**:
   - Name: `protect-main`, Enforcement: **Active**, Applies to: `main`
   - Rules: ☑ **Require a pull request before merging** (required approvals: 0)
     — blocks direct pushes to `main` so every change (including workflow
     edits) is a visible PR.
   - Optional but recommended: ☑ **Require status checks to pass** → add
     `Build, tests, checks` (the Phase 1 job name) — merges wait for green QA.
4. **CODEOWNERS (optional, informational):** a `.github/CODEOWNERS` entry
   listing `@Neovolter` for `/.github/` documents intent; do **not** enable
   "Require review from Code Owners" on a solo repo (deadlock — you cannot
   approve your own PR).

## Runner-side hygiene (enforced by setup, verify once)

- `qa-runner` is in **no** privileged group; its only writable area is
  `C:\QA-Runner`.
- The account never signs into Microsoft/GitHub/browser services; use it only
  for the runner console + dashboard.
- Windows Defender defaults stay on; no exclusions are added.
- Your personal account remains the only interactive day-to-day session;
  `qa-runner` is reached via Fast User Switching (your session is preserved).

## Phase boundaries

- **Phase 1 (this document):** build, warnings, source integrity, existing
  headless tests, D3D9 render tests (interactive session only), package
  verification, reports. No game, no VR, no tester-tool changes.
- **Phase 2 (proposal only):** automatic QA reporting to PRs and
  failure-triggered AI investigation — see `qa/PHASE2-PROPOSAL.md`.
- **Phase 3 (in-game CI):** explicitly deferred until Phases 1–2 are
  validated. Not implemented, not proposed yet.
