# QA Phase 2 — proposal (after Phase 1 is validated)

Status: **proposal only. Do not implement until Phase 1 has produced a run of
green CI cycles on the real runner.** Phase 3 (in-game CI) stays blocked until
Phase 2 is validated as well, per the agreed rollout order.

Goal: cut the tester's free-plan consumption further — reporting becomes
automatic, and the AI agent is invoked **only when something failed** (or when
novel investigation is requested), never for routine green runs.

## 2a. Automatic QA reporting

**What:** every relevant event ends with a machine- and human-readable result
on GitHub, without the tester spending turns collecting it.

| Piece | Design |
|---|---|
| PR comment summary | Add a `pull_request` trigger **guarded** by `if: github.event.pull_request.head.repo.full_name == github.repository` (same-repo PRs only — fork PR code still never executes) that posts `REPORT.md` as a PR comment (`pull-requests: write` permission, comment-only). |
| Stable check name | Keep job name `Build, tests, checks` so branch-protection can require it (already wired in `qa/SECURITY.md`). |
| Failure annotations | On FAIL, append a short `::error::` line per failed step → shows inline in the Checks UI. |
| Artifact mirroring | Optionally copy `summary.json` into a rolling `qa-last-green` artifact on `main` so the tester can diff two runs without opening either. |

**Rounds saved:** the tester's current "fetch logs, parse gate lines, build a
report" loop → 0 turns on green runs (read the PR comment / check only).

## 2b. Failure-triggered AI investigation

**What:** a failed run files the evidence; the agent is pinged exactly once to
diagnose.

Flow:

1. Phase 1 job fails → workflow (same push-only, same-repo rules) downloads
   its own artifacts and opens/updates a single tracking issue labelled
   `qa-failed`, containing: failing step list, `summary.json`, tail of the
   failing log (bounded, e.g. 400 lines), commit, and links.
   (`issues: write` — one narrow permission added; no code write.)
2. The tester/agent picks up `qa-failed` issues (one turn): reads the bundled
   evidence, decides code-fix vs harness-flake vs environment, and either
   pushes a fix (normal PR flow) or comments `not-reproducible` + closes with
   a reason.
3. Green runs close any open `qa-failed` issue for that branch automatically.

**Budget property:** the AI is invoked only on failure — routine green CI
costs zero agent turns; a pathological red streak caps at one investigation
per run (the single-issue update model prevents issue spam).

## Rollout gates (agreed order)

| Gate | Requirement before proceeding |
|---|---|
| Phase 1 → Phase 2 | N consecutive green CI runs on the real runner (suggest: 5), plus one deliberately-failed run proving the FAIL path reports correctly |
| Phase 2 → Phase 3 | Phase 2 reporting in use for a full tester cycle with zero manual report collection; then a **separate** Phase 3 proposal for in-game automation (game launch, VR) — explicit new approval required |

Binary SHA-256 in `summary.json`/`package_verify.json` is **workspace-scoped**
(embedded absolute PDB paths make builds differ across worktree paths —
observed in PR9 local runs). Any later phase must compare hashes only within
one workspace/run, never across checkouts.

## Explicit non-goals

- No OmO Desktop integration; no changes to the tester's OpenCode /
  computer-use-for-all-agents stack (their 68-run-proven game automation
  stays authoritative for anything in-game).
- No game launch, no OpenXR/SteamVR interaction, no changes to the game or
  mod directories in Phase 2.
- No workflow triggers from fork PRs under any circumstance.
