#!/usr/bin/env python3
"""`--validate` scratch files are private to the process.  Ledger DSM-97.

Without an output directory (`-o`), the validator wrote its decompile, rebuilt object and
listing to `%TEMP%/val_<stem>_<fnv1a(stem)>.{asm,omf,lst}`, a name derived only
from the input's file name.  Two validations of same-named inputs running at
once -- `ctest -j2`, or two corpus measurements side by side -- wrote each
other's files: on 2026-11-05 two concurrent corpus round trips swapped 30
verdicts between them (`ControlMgr_CtlCustomEqus` ROUNDTRIP_OK in one and
NO_VERDICT in the other), and neither reproduced alone.

The scratch names now carry the process id.  The check is deterministic: a
DIRECTORY is planted at the old fixed `.asm` path inside a private TEMP, which
a process using that name cannot write over.
  - default: validation passes despite the planted path;
  - default: no `val_*` scratch file is left behind;
  - an explicit output directory (`--validate --validate-keep -o DIR`) keeps
    its stable names (`<stem>.asm`).
"""
from __future__ import annotations

import argparse
import os
import subprocess
import sys
import tempfile
from pathlib import Path

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


SRC = """\t\tMACHINE\tM65816
\t\tLONGA\tON
\t\tLONGI\tON
p\t\tPROC
\t\tlda\t#$1234
\t\tldx\t#$0002
\t\tsta\t$10
\t\trtl
\t\tENDP
\t\tEND
"""


def fnv1a(s: str) -> int:
    h = 2166136261
    for c in s.encode("latin-1"):
        h = ((h ^ c) * 16777619) & 0xFFFFFFFF
    return h


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--deasmiigs", required=True)
    a = ap.parse_args()

    with tempfile.TemporaryDirectory(prefix="dsm97_") as td:
        td = Path(td)
        src, omf = td / "dsm97mod.asm", td / "dsm97mod.omf"
        src.write_text(SRC, newline="\n")
        r = subprocess.run([a.asmiigs, str(src), "-o", str(omf)], capture_output=True, text=True)
        if r.returncode:
            print("FAIL: assemble fixture\n" + r.stdout + r.stderr)
            return 1

        priv = td / "tmp"
        priv.mkdir()
        stem = "dsm97mod_%08x" % fnv1a("dsm97mod")
        planted = priv / ("val_%s.asm" % stem)
        planted.mkdir()
        env = dict(os.environ, TEMP=str(priv), TMP=str(priv))
        v = subprocess.run([a.deasmiigs, str(omf), "--validate"], capture_output=True,
                           text=True, errors="replace", env=env, timeout=120)
        out = v.stdout + v.stderr
        check("default: validation passes with the old fixed path occupied",
              "VALIDATION PASSED" in out, out.strip()[-300:])
        left = sorted(p.name for p in priv.iterdir() if p != planted)
        check("default: no val_* scratch file left behind", not left, str(left))

        od = td / "od"
        od.mkdir()
        v = subprocess.run([a.deasmiigs, str(omf), "--validate", "--validate-keep", "-o", str(od)],
                           capture_output=True, text=True, errors="replace", env=env, timeout=120)
        names = sorted(p.name for p in od.iterdir())
        check("-o DIR keeps stable names (<stem>.asm)",
              "VALIDATION PASSED" in (v.stdout + v.stderr) and (stem + ".asm") in names, str(names))

    print("FAIL" if failures else "PASS", f"({len(failures)} failure(s))" if failures else "")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
