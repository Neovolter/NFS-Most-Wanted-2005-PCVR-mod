#!/usr/bin/env python3
"""QA Phase 1 package verification (stdlib only, no game, no GPU).

Verifies the build outputs in vr/bin:
  * d3d9.dll            - PE32 (machine 0x14C), export table is a superset of
                          vr/src/d3d9.def, size floor, SHA-256
  * nfsmw_vr_host.exe   - PE32+ (machine 0x8664), size floor, SHA-256
  * nfsmw_crashdump.exe - PE32 (machine 0x14C), size floor, SHA-256
  * nfsmw_vr.pdb / nfsmw_crashdump.pdb - present

SHA-256 identifies outputs WITHIN one workspace only: builds embed absolute
PDB paths, so the same commit built from two different worktree paths yields
different hashes (verified in PR9 local runs). Never gate on cross-workspace
hash equality.

Exit code 0 = all outputs valid, 1 = failure.
Writes <out>/package_verify.json and prints one line per output.
"""
import argparse
import hashlib
import json
import struct
import sys
from pathlib import Path

EXPECTED = [
    {"file": "d3d9.dll", "machine": 0x14C, "min_size": 50_000, "exports_from_def": True},
    {"file": "nfsmw_vr_host.exe", "machine": 0x8664, "min_size": 20_000, "exports_from_def": False},
    {"file": "nfsmw_crashdump.exe", "machine": 0x14C, "min_size": 20_000, "exports_from_def": False},
    {"file": "nfsmw_vr.pdb", "machine": None, "min_size": 1, "exports_from_def": False},
    {"file": "nfsmw_crashdump.pdb", "machine": None, "min_size": 1, "exports_from_def": False},
]


def parse_def_exports(path: Path) -> set:
    names = set()
    in_exports = False
    for line in path.read_text(encoding="utf-8", errors="replace").splitlines():
        s = line.strip()
        if not s or s.startswith(";"):
            continue
        if s.upper() == "EXPORTS":
            in_exports = True
            continue
        if in_exports:
            if s.upper().startswith("LIBRARY"):
                continue
            names.add(s.split("=")[0].strip())
    return names


def pe_info(data: bytes) -> dict:
    if data[:2] != b"MZ":
        raise ValueError("missing MZ header")
    e = struct.unpack_from("<I", data, 0x3C)[0]
    if e + 24 > len(data) or data[e:e + 4] != b"PE\0\0":
        raise ValueError("missing PE signature")
    coff = e + 4
    machine, nsec, _, _, _, optsz, _ = struct.unpack_from("<HHIIIHH", data, coff)
    opt = coff + 20
    magic = struct.unpack_from("<H", data, opt)[0]
    if magic == 0x10B:
        dd = opt + 96
    elif magic == 0x20B:
        dd = opt + 112
    else:
        raise ValueError(f"unknown optional-header magic {magic:#x}")
    exp_rva = struct.unpack_from("<I", data, dd)[0]
    secs = []
    so = opt + optsz
    for i in range(nsec):
        _, vs, va, rs, pr = struct.unpack_from("<8sIIII", data, so + i * 40)
        secs.append((va, vs, rs, pr))

    def rva2off(rva):
        for va, vs, rs, pr in secs:
            span = max(vs, rs)
            if va <= rva < va + span:
                off = rva - va + pr
                if off >= len(data):
                    raise ValueError(f"RVA {rva:#x} beyond file")
                return off
        raise ValueError(f"RVA {rva:#x} not in any section")

    exports = set()
    if exp_rva:
        eo = rva2off(exp_rva)
        nnames = struct.unpack_from("<I", data, eo + 24)[0]
        aon = struct.unpack_from("<I", data, eo + 32)[0]
        no = rva2off(aon)
        for i in range(nnames):
            name_rva = struct.unpack_from("<I", data, no + i * 4)[0]
            so_ = rva2off(name_rva)
            end = data.index(b"\0", so_)
            exports.add(data[so_:end].decode("ascii", "replace"))
    return {"machine": machine, "exports": exports}


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--bin", default="vr/bin")
    ap.add_argument("--def-file", dest="def_file", default="vr/src/d3d9.def")
    ap.add_argument("--out", default="qa/out/package_verify.json")
    args = ap.parse_args()
    bin_dir = Path(args.bin)
    def_path = Path(args.def_file)

    def_exports = parse_def_exports(def_path) if def_path.is_file() else set()
    results = []
    for spec in EXPECTED:
        p = bin_dir / spec["file"]
        entry = {"file": spec["file"], "ok": False, "error": None,
                 "size": None, "machine": None, "sha256": None,
                 "missing_exports": []}
        if not p.is_file():
            entry["error"] = "missing (run vr/build.cmd first)"
        else:
            data = p.read_bytes()
            entry["size"] = len(data)
            entry["sha256"] = hashlib.sha256(data).hexdigest()
            if len(data) < spec["min_size"]:
                entry["error"] = f"size {len(data)} < floor {spec['min_size']}"
            elif spec["machine"] is not None:
                try:
                    info = pe_info(data)
                    entry["machine"] = info["machine"]
                    if info["machine"] != spec["machine"]:
                        entry["error"] = (f"machine {info['machine']:#x} "
                                          f"!= expected {spec['machine']:#x}")
                    elif spec["exports_from_def"]:
                        missing = sorted(def_exports - info["exports"])
                        entry["missing_exports"] = missing
                        if missing:
                            entry["error"] = "missing exports: " + ", ".join(missing)
                        else:
                            entry["ok"] = True
                    else:
                        entry["ok"] = True
                except (ValueError, struct.error) as e:
                    entry["error"] = f"PE parse: {e}"
            else:
                entry["ok"] = True  # pdb: presence + size floor only
        results.append(entry)

    ok = all(r["ok"] for r in results)
    out = Path(args.out)
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(json.dumps({"ok": ok, "def_exports": sorted(def_exports),
                               "files": results}, indent=2) + "\n",
                   encoding="utf-8")
    for r in results:
        state = "PASS" if r["ok"] else "FAIL"
        extra = r["error"] or f"size={r['size']} sha256={str(r['sha256'])[:12]}"
        print(f"package_verify [{state}] {r['file']}: {extra}")
    print(f"package_verify: {'PASS' if ok else 'FAIL'} ({sum(r['ok'] for r in results)}/{len(results)} outputs)")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
