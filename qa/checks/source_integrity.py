#!/usr/bin/env python3
"""QA Phase 1 source-integrity checks (deterministic, stdlib only, no game).

Checks against the checked-out working tree:
  1. no merge-conflict markers under the source dirs
  2. brace/paren balance in every C++ source (comments and strings stripped)
  3. LF-only line endings in text files (CRLF regression guard - the repo is
     100% LF; a stray CRLF previously broke a multi-replace silently)
  4. KEEP symbols present (guard for the f78f6a3 diagnostic strip)
  5. forbidden symbols absent (probeBB was stripped in f78f6a3)

Exit code 0 = all checks pass, 1 = at least one failure.
Writes <out>/source_integrity.json and prints one line per check.
"""
import argparse
import json
import re
import subprocess
import sys
from pathlib import Path

SCAN_DIRS = ["vr/src", "vr/tests", "vr/tools", "qa", ".github"]
BALANCE_DIRS = ["vr/src", "vr/tests"]
TEXT_EXT = {".cpp", ".h", ".def", ".cmd", ".ps1", ".py", ".yml", ".yaml", ".md"}

# Verified present on main @ 46c1434 (grep -rl), keep in sync with vr/src.
KEEP = {
    "vr/src/game.cpp": ["DrivingUnpaused", "Game_MirrorShaderPatchOk"],
    "vr/src/game.h": ["DrivingUnpaused"],
    "vr/src/d3d9proxy.cpp": [
        "CountEyeDrawCall", "DumpEyes", "BridgeFrameToBB",
        "AdaptiveResizeActive", "TallySurface",
    ],
    "vr/src/common.h": ["hudProbe"],
    "vr/src/common.cpp": ["hudProbe"],
    "vr/src/hud_probe.cpp": ["hudProbe"],
}
FORBIDDEN = {"probeBB": "stripped in f78f6a3; must not return"}
CONFLICT_RE = re.compile(r"^(?:<{7} |>{7} )", re.M)


def code_only(text: str) -> str:
    """Strip comments, string and char literals (state machine, C++-flavoured)."""
    out = []
    i, n = 0, len(text)
    while i < n:
        c = text[i]
        nxt = text[i + 1] if i + 1 < n else ""
        if c == "/" and nxt == "/":
            while i < n and text[i] != "\n":
                i += 1
        elif c == "/" and nxt == "*":
            i += 2
            while i + 1 < n and not (text[i] == "*" and text[i + 1] == "/"):
                i += 1
            i += 2
        elif c == "R" and nxt == '"':
            # raw string: R"delim( ... )delim"
            j = text.find("(", i + 2)
            if j == -1:
                out.append(c)
                i += 1
                continue
            delim = text[i + 2:j]
            close = ")" + delim + '"'
            k = text.find(close, j)
            i = n if k == -1 else k + len(close)
        elif c == '"':
            i += 1
            while i < n and text[i] != '"':
                i += 2 if text[i] == "\\" else 1
            i += 1
        elif c == "'":
            i += 1
            while i < n and text[i] != "'":
                i += 2 if text[i] == "\\" else 1
            i += 1
        else:
            out.append(c)
            i += 1
    return "".join(out)


def iter_text_files(root: Path):
    for d in SCAN_DIRS:
        base = root / d
        if not base.is_dir():
            continue
        for p in sorted(base.rglob("*")):
            if not p.is_file() or p.suffix.lower() not in TEXT_EXT:
                continue
            rel = p.relative_to(root).as_posix()
            if rel.startswith("qa/out/"):
                continue
            yield rel, p


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--repo", default=".")
    ap.add_argument("--out", default="qa/out/source_integrity.json")
    args = ap.parse_args()
    root = Path(args.repo).resolve()

    checks = []

    def add(name, ok, detail):
        checks.append({"name": name, "ok": bool(ok), "detail": detail})

    files = list(iter_text_files(root))
    texts = {}
    decode_failures = []
    for rel, p in files:
        raw = p.read_bytes()
        try:
            texts[rel] = raw.decode("utf-8")
        except UnicodeDecodeError:
            decode_failures.append(rel)

    # 1. conflict markers
    hits = [rel for rel, t in texts.items() if CONFLICT_RE.search(t)]
    add("no-conflict-markers", not hits,
        "clean" if not hits else "markers in: " + ", ".join(hits))

    # 2. brace/paren balance in C++ sources
    unbalanced = []
    for d in BALANCE_DIRS:
        base = root / d
        if not base.is_dir():
            continue
        for p in sorted(base.rglob("*")):
            if p.suffix.lower() not in (".cpp", ".h") or not p.is_file():
                continue
            rel = p.relative_to(root).as_posix()
            try:
                code = code_only(p.read_bytes().decode("utf-8"))
            except UnicodeDecodeError:
                decode_failures.append(rel)
                continue
            b, br = code.count("{"), code.count("}")
            po, pc = code.count("("), code.count(")")
            if b != br or po != pc:
                unbalanced.append(f"{rel} ({{={b}/{br} (= {po}/{pc})")
    add("cpp-balance", not unbalanced,
        "all balanced" if not unbalanced else "; ".join(unbalanced))

    # 3. LF-only endings - checked on INDEX content (committed/staged), not disk
    # bytes: a runner's core.autocrlf=true smudges the worktree to CRLF without
    # touching the index (PR9 Run 1 false-positived all 74 disk files; the blobs
    # were clean). Index EOL is the config-independent ground truth; untracked
    # files (no index entry yet) fall back to disk bytes.
    index_bad, smudged, untracked_bad = [], [], []
    tracked_paths = set()
    index_available = True
    try:
        r = subprocess.run(["git", "ls-files", "--eol", "-z", "--", *SCAN_DIRS],
                           cwd=root, capture_output=True, timeout=30)
        if r.returncode != 0:
            raise OSError("git ls-files --eol failed")
        for entry in filter(None, r.stdout.decode("utf-8", "replace").split("\0")):
            meta, _, path = entry.partition("\t")
            fields = meta.split()
            if not path or path.startswith("qa/out/"):
                continue
            if Path(path).suffix.lower() not in TEXT_EXT:
                continue
            tracked_paths.add(path)
            i_stat = next((f[2:] for f in fields if f.startswith("i/")), "")
            w_stat = next((f[2:] for f in fields if f.startswith("w/")), "")
            if i_stat in ("crlf", "mixed"):
                index_bad.append(f"{path} (index {i_stat})")
            elif w_stat in ("crlf", "mixed"):
                smudged.append(path)
    except (OSError, subprocess.SubprocessError):
        index_available = False

    if not index_available:
        crlf = [rel for rel, p in files if b"\r\n" in p.read_bytes()]
        add("lf-only-endings", not crlf,
            f"git unavailable - checked disk bytes: {len(files)} text files"
            if not crlf else "CRLF on disk: " + ", ".join(crlf))
    else:
        for rel, p in files:
            if rel in tracked_paths:
                continue
            if b"\r\n" in p.read_bytes():
                untracked_bad.append(rel)
        if not index_bad and not untracked_bad:
            note = f"{len(tracked_paths)} tracked text files index-LF"
            if smudged:
                note += (f"; {len(smudged)} CRLF on disk (core.autocrlf smudge, "
                         "harmless - index is what gets committed)")
            add("lf-only-endings", True, note)
        else:
            parts = []
            if index_bad:
                parts.append("index CRLF (would commit CRLF): " + ", ".join(index_bad))
            if untracked_bad:
                parts.append("untracked CRLF on disk: " + ", ".join(untracked_bad))
            add("lf-only-endings", False, "; ".join(parts))

    # 4. KEEP symbols
    missing = []
    for rel, symbols in KEEP.items():
        p = root / rel
        if not p.is_file():
            missing.append(f"{rel} (file missing)")
            continue
        t = p.read_text(encoding="utf-8", errors="replace")
        for s in symbols:
            if s not in t:
                missing.append(f"{rel}: {s}")
    add("keep-symbols", not missing,
        "all present" if not missing else "missing: " + ", ".join(missing))

    # 5. forbidden symbols
    found = []
    for d in ("vr/src", "vr/tests"):
        base = root / d
        if not base.is_dir():
            continue
        for p in sorted(base.rglob("*")):
            if p.suffix.lower() not in (".cpp", ".h") or not p.is_file():
                continue
            t = p.read_text(encoding="utf-8", errors="replace")
            for sym, why in FORBIDDEN.items():
                if sym in t:
                    found.append(f"{p.relative_to(root).as_posix()}: {sym} ({why})")
    add("forbidden-symbols", not found,
        "absent" if not found else "; ".join(found))

    if decode_failures:
        add("utf8-readable", False, "not valid UTF-8: " + ", ".join(sorted(set(decode_failures))))

    ok = all(c["ok"] for c in checks)
    out = Path(args.out)
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(json.dumps({"ok": ok, "checks": checks}, indent=2) + "\n",
                   encoding="utf-8")
    for c in checks:
        print(f"source_integrity [{'PASS' if c['ok'] else 'FAIL'}] {c['name']}: {c['detail']}")
    print(f"source_integrity: {'PASS' if ok else 'FAIL'} ({sum(c['ok'] for c in checks)}/{len(checks)} checks)")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
