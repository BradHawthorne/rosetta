#!/usr/bin/env python3
"""Every substituted symbol must be defined.  Ledger DSM-03.

Four independent defects funnelled into one outcome -- wrong bytes, success
reported by both tools -- because asmiigs resolves an undefined symbol to 0 with
a warning and exit 0, and freezes the first of duplicate EQUs with a warning and
exit 0.  Neither ever reaches an exit code.

  1. `lookup_equate_name()` masked the target to 16 bits to find a NAME while
     `track_equate()` recorded the full 24-bit ADDRESS, so one name reached the
     equate block twice:  `SPKR EQU $C030` and `SPKR EQU $E0C030`.  asmiigs froze
     the first, and the bank byte of an `LDAL` silently became $00.
  3. `-s SYMFILE` names were substituted into operands and never defined.
  4. `.dproj` names likewise.

Every assertion here is a byte comparison against the original binary, because
the tools' own exit codes were 0 throughout.  The last block covers the backstop:
with the definitions suppressed (a documented test hook -- there is otherwise no
way to produce output the check should reject), deasmiigs must refuse to exit 0.
"""
from __future__ import annotations

import argparse
import json
import os
import subprocess
import sys
import tempfile
from pathlib import Path

failures: list[str] = []


def check(label: str, ok: bool, detail: str = "") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--deasmiigs", required=True)
    args = ap.parse_args()
    for t in ("asmiigs", "deasmiigs"):
        if not Path(getattr(args, t)).exists():
            print(f"SKIP: {t} not present")
            return 0

    tmp = Path(tempfile.mkdtemp(prefix="dsm03_"))

    def roundtrip(stem: str, blob: bytes, extra: list[str], env_extra=None):
        (tmp / f"{stem}.bin").write_bytes(blob)
        env = dict(os.environ)
        if env_extra:
            env.update(env_extra)
        d = subprocess.run(
            [args.deasmiigs, f"{stem}.bin", "--format", "binary", "--load", "0x0800",
             "--entry", "0x0800", "--clean", *extra, "-o", f"{stem}.s"],
            capture_output=True, text=True, cwd=tmp, env=env)
        a = subprocess.run(
            [args.asmiigs, f"{stem}.s", "-o", f"{stem}.out", "--format", "bin"],
            capture_output=True, text=True, cwd=tmp)
        out = tmp / f"{stem}.out"
        rebuilt = out.read_bytes() if out.exists() else b""
        return d, a, rebuilt

    def hexs(b: bytes) -> str:
        return b.hex() or "<none>"

    # ---- cause 1: one name, two addresses ---------------------------------
    print("DSM-03: a bank-shadowed address does not collide with its bank-0 twin")
    blob = bytes([0xAD, 0x30, 0xC0, 0xAF, 0x30, 0xC0, 0xE0, 0x60])
    d, a, rebuilt = roundtrip("eq", blob, ["--equates"])
    src = (tmp / "eq.s").read_text()
    check("the two equates get distinct names",
          src.count("EQU $C030") == 1 and "SPKR_E0" in src,
          [l.strip() for l in src.splitlines() if "EQU" in l][:3])
    check("asmiigs reports no MULTIDEF", "MULTIDEF" not in (a.stdout + a.stderr),
          [l for l in (a.stdout + a.stderr).splitlines() if "MULTIDEF" in l][:1])
    check("round-trips byte-identically", rebuilt == blob,
          f"{hexs(blob)} -> {hexs(rebuilt)}")

    # ---- cause 3: -s SYMFILE ----------------------------------------------
    print("\nDSM-03: a -s symbol is defined, not just substituted")
    blob = bytes([0xAD, 0x00, 0x09, 0xBD, 0x00, 0x09, 0x60])
    (tmp / "syms.txt").write_text("0900 0 myvar data 2\n")
    d, a, rebuilt = roundtrip("sym", blob, ["-s", "syms.txt"])
    src = (tmp / "sym.s").read_text()
    check("the name is substituted", "myvar" in src)
    check("and defined", any(l.startswith("myvar") for l in src.splitlines()),
          [l.strip() for l in src.splitlines() if "myvar" in l][:2])
    check("asmiigs resolves it", "Unresolved" not in (a.stdout + a.stderr),
          [l for l in (a.stdout + a.stderr).splitlines() if "Unresolved" in l][:1])
    check("round-trips byte-identically", rebuilt == blob,
          f"{hexs(blob)} -> {hexs(rebuilt)}")

    # ---- cause 4: .dproj ---------------------------------------------------
    print("\nDSM-03: a .dproj name is defined too")
    (tmp / "pj.bin.dproj").write_text(json.dumps(
        {"version": 1, "tool": "deasmiigs", "annotations": [
            {"address": "$000900", "user_name": "gamevar", "comment": "a global"}]},
        indent=2))
    d, a, rebuilt = roundtrip("pj", blob, [])
    src = (tmp / "pj.s").read_text()
    check("the name is defined", any(l.startswith("gamevar") for l in src.splitlines()),
          [l.strip() for l in src.splitlines() if "gamevar" in l][:2])
    check("round-trips byte-identically", rebuilt == blob,
          f"{hexs(blob)} -> {hexs(rebuilt)}")

    # ---- the backstop ------------------------------------------------------
    print("\nDSM-03: the self-check refuses to exit 0 on an undefined reference")
    d, _, _ = roundtrip("sc", bytes([0xAD, 0x00, 0x09, 0xBD, 0x00, 0x09, 0x60]),
                        ["-s", "syms.txt"],
                        {"DEASM_TEST_SUPPRESS_USER_EQUATES": "1"})
    check("exits non-zero when a reference has no definition", d.returncode != 0,
          f"rc={d.returncode}")
    check("and names the symbol", "myvar" in d.stderr and "no definition" in d.stderr,
          [l for l in d.stderr.splitlines() if "no definition" in l][:1])
    d, _, _ = roundtrip("ok", bytes([0xAD, 0x00, 0x09, 0xBD, 0x00, 0x09, 0x60]),
                        ["-s", "syms.txt"])
    check("and stays quiet when everything is defined",
          d.returncode == 0 and "no definition" not in d.stderr, f"rc={d.returncode}")

    print()
    if failures:
        print(f"FAIL: symbol_definitions - {len(failures)} assertion(s): {failures}")
        return 1
    print("PASS: symbol_definitions - every substituted symbol has exactly one definition")
    return 0


if __name__ == "__main__":
    sys.exit(main())
