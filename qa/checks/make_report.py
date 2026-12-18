#!/usr/bin/env python3
"""Aggregate QA Phase 1 results into summary.json + REPORT.md.

Reads <out>/steps.json (written by qa/phase1.ps1) plus the detailed check
reports, writes:
  * <out>/summary.json  - machine-readable, stable schema (schema: 1)
  * <out>/REPORT.md      - human-readable report
  * appends REPORT.md to $GITHUB_STEP_SUMMARY when running in Actions

Exit code 0 if no step failed (skipped steps do not fail), 1 otherwise.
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
    args = ap.parse_args()
    out = Path(args.out).resolve()
    repo = out.parent.parent  # qa/out -> repo root

    steps = load_json(out / "steps.json", [])
    if isinstance(steps, dict):
        steps = [steps]
    integrity = load_json(out / "source_integrity.json", None)
    package = load_json(out / "package_verify.json", None)

    failed = [s for s in steps if s.get("status") == "fail"]
    skipped = [s for s in steps if s.get("status") == "skipped"]
    overall = not failed

    summary = {
        "schema": 1,
        "overall_pass": overall,
        "when_utc": datetime.now(timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ"),
        "commit": git(repo, "rev-parse", "--short", "HEAD"),
        "branch": git(repo, "rev-parse", "--abbrev-ref", "HEAD"),
        "describe": git(repo, "describe", "--tags", "--always", "--dirty"),
        "failed_steps": [s["step"] for s in failed],
        "skipped_steps": [s["step"] for s in skipped],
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
        "",
        f"_Generated {summary['when_utc']}_",
        "",
        "| Step | Status | Detail | Seconds |",
        "|---|---|---|---|",
    ]
    for s in steps:
        lines.append(f"| {s.get('step','?')} | {s.get('status','?').upper()} "
                     f"| {s.get('detail','')} | {s.get('seconds','')} |")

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
                  + ", ".join(f"`{s['step']}`" for s in skipped)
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
          f"{len(failed)} failed, {len(skipped)} skipped)")
    return 0 if overall else 1


if __name__ == "__main__":
    sys.exit(main())
