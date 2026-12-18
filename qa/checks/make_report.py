#!/usr/bin/env python3
"""Aggregate QA Phase 1 results into summary.json + REPORT.md.

Reads <out>/steps.json (written by qa/phase1.ps1) plus the detailed check
reports, writes:
  * <out>/summary.json  - machine-readable, stable schema (schema: 1)
  * <out>/REPORT.md      - human-readable report
  * appends REPORT.md to $GITHUB_STEP_SUMMARY when running in Actions

Exit code 0 only when steps.json is complete (all required steps present)
and no step failed; 1 otherwise - missing/empty/partial input always fails,
never a vacuous green. Skipped steps do not fail.
"""
import argparse
import json
import subprocess
import sys
from datetime import datetime, timezone
from pathlib import Path


def git(repo: Path, *args) -> str:
    try:
        r = subprocess.run(["git", *args], cwd=repo, capture_output=True,
                           text=True, timeout=15)
        return r.stdout.strip() if r.returncode == 0 else ""
    except OSError:
        return ""


def load_json(path: Path, default):
    try:
        return json.loads(path.read_text(encoding="utf-8"))
    except (OSError, ValueError):
        return default


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", default="qa/out")
    ap.add_argument("--repo", default=None,
                    help="repository to stamp into the report; default: "
                         "inferred from --out (grandparent + git search)")
    args = ap.parse_args()
    out = Path(args.out).resolve()
    # Footnote hardening: allow pinning the repo explicitly; the default
    # inference follows git's upward search and could otherwise pick up an
    # unrelated repository that happens to contain the --out directory.
    repo = Path(args.repo).resolve() if args.repo else out.parent.parent

    # steps.json is REQUIRED: a missing/empty/partial run must never report
    # green (review finding 3: defaulting to [] let an empty dir PASS 0 steps).
    REQUIRED_STEPS = ("preflight-python", "source-integrity", "build",
                      "unit-tests", "render-tests", "package-verify")
    # Follow-up review #1: skipped is only legitimate for steps phase1 can
    # actually skip (session gate / -SkipRenderTests); everyone else must be
    # pass or fail - an unknown/missing status can never count as green.
    SKIPPABLE_STEPS = {"render-tests"}
    steps = []
    input_error = None
    spath = out / "steps.json"
    if not spath.is_file():
        input_error = "steps.json missing - the orchestrator never finished"
    else:
        try:
            steps = json.loads(spath.read_text(encoding="utf-8"))
        except (OSError, ValueError) as e:
            input_error = f"steps.json unreadable/invalid: {e}"
            steps = []
        else:
            if isinstance(steps, dict):
                steps = [steps]
            if not isinstance(steps, list) or not steps:
                input_error = "steps.json is empty"
                steps = []
            else:
                problems = []
                present = {}
                for i, s in enumerate(steps):
                    if not isinstance(s, dict):
                        problems.append(f"entry #{i} is not an object")
                        continue
                    name = s.get("step")
                    st = s.get("status")
                    if not isinstance(name, str) or not name:
                        problems.append(f"entry #{i} has no step name")
                        continue
                    if name in present:
                        problems.append(f"duplicate step entry: {name}")
                    present[name] = True
                    if st not in ("pass", "fail", "skipped"):
                        problems.append(
                            f"{name}: status={st!r} (must be pass/fail/skipped)")
                    elif st == "skipped" and name not in SKIPPABLE_STEPS:
                        problems.append(
                            f"{name}: skipped is only allowed for "
                            + "/".join(sorted(SKIPPABLE_STEPS)))
                missing = [n for n in REQUIRED_STEPS if n not in present]
                if missing:
                    problems.insert(0, "missing required steps: "
                                   + ", ".join(missing))
                if problems:
                    input_error = "steps.json invalid: " + "; ".join(problems)
    steps = [s for s in steps if isinstance(s, dict)]  # junk already reported
    integrity = load_json(out / "source_integrity.json", None)
    package = load_json(out / "package_verify.json", None)

    failed = [s for s in steps if s.get("status") == "fail"]
    skipped = [s for s in steps if s.get("status") == "skipped"]
    overall = input_error is None and not failed

    summary = {
        "schema": 1,
        "overall_pass": overall,
        "input_error": input_error,
        "when_utc": datetime.now(timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ"),
        "commit": git(repo, "rev-parse", "--short", "HEAD"),
        "branch": git(repo, "rev-parse", "--abbrev-ref", "HEAD"),
        "describe": git(repo, "describe", "--tags", "--always", "--dirty"),
        "failed_steps": [s.get("step") or "<unnamed>" for s in failed],
        "skipped_steps": [s.get("step") or "<unnamed>" for s in skipped],
        "steps": steps,
        "details": {
            "source_integrity": integrity,
            "package_verify": package,
        },
    }
    (out / "summary.json").write_text(
        json.dumps(summary, indent=2) + "\n", encoding="utf-8")

    # --- REPORT.md -----------------------------------------------------------
    verdict = "PASS" if overall else "FAIL"
    lines = [
        "# QA Phase 1 report",
        "",
        f"**{verdict}** - commit `{summary['commit']}` ({summary['branch']})"
        + (f", `{summary['describe']}`" if summary["describe"] else ""),
    ]
    if input_error:
        lines += ["",
                  f"**Input error:** {input_error} - an incomplete QA run is "
                  "reported as FAIL, never as green."]
    lines += [
        "",
        f"_Generated {summary['when_utc']}_",
        "",
        "| Step | Status | Detail | Seconds |",
        "|---|---|---|---|",
    ]
    for s in steps:
        # Safe formatting: a malformed row (missing/non-string step, null
        # status) must still render - input_error already fails the report;
        # a traceback here would suppress the diagnostic report itself.
        name = s.get("step")
        if not isinstance(name, str) or not name:
            name = "?"
        st = s.get("status")
        st = st.upper() if isinstance(st, str) and st else "?"
        detail = s.get("detail")
        detail = "" if detail is None else str(detail)
        sec = s.get("seconds")
        sec = "" if sec is None else str(sec)
        lines.append(f"| {name} | {st} | {detail} | {sec} |")

    if integrity is not None:
        lines += ["", "## Source integrity", ""]
        for c in integrity.get("checks", []):
            mark = "x" if c["ok"] else " "
            lines.append(f"- [{mark}] **{c['name']}** - {c['detail']}")

    if package is not None:
        lines += ["", "## Package verification", "", "| Output | Status | Size | SHA-256 (12) | Note |",
                  "|---|---|---|---|---|"]
        for f in package.get("files", []):
            st = "PASS" if f["ok"] else "FAIL"
            sha = (f.get("sha256") or "")[:12]
            note = f.get("error") or ""
            lines.append(f"| {f['file']} | {st} | {f.get('size')} | `{sha}` | {note} |")

    if skipped:
        lines += ["", "> Skipped steps: "
                  + ", ".join(f"`{s.get('step') or '<unnamed>'}`"
                              for s in skipped)
                  + " - skipped is visible, not a pass. See each detail above."]

    lines += ["", "---",
              "Reproduce locally: ` .\\qa\\phase1.ps1 ` (full suite, no game).",
              "Raw outputs: `qa/out/` (summary.json is the machine-readable form).",
              ""]
    report = "\n".join(lines)
    (out / "REPORT.md").write_text(report, encoding="utf-8")

    ghs = __import__("os").environ.get("GITHUB_STEP_SUMMARY")
    if ghs:
        with open(ghs, "a", encoding="utf-8") as fh:
            fh.write(report + "\n")

    print(f"make_report: {verdict} ({len(steps)} steps, "
          f"{len(failed)} failed, {len(skipped)} skipped)"
          + (f" - INPUT ERROR: {input_error}" if input_error else ""))
    return 0 if overall else 1


if __name__ == "__main__":
    sys.exit(main())
