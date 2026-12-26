#!/usr/bin/env python3
"""MPW LinkIIGS `-x`: do not write ExpressLoad format.  Ledger LNK-21.

Apple's makefiles say what the switch is:
  - GSToolbox/Sys.Resources/makefile: "All LinkIIGS commands for code
    resources should use the -x option to suppress generation of ExpressLoad
    format load files."
  - GS.OS/MakeFiles/make.ExpressLoad: "-x # no need to put THIS in ExpressLoad
    Format!"
It takes no value.  27 GS/OS link lines pass it, among them the CDEVs'
`linkiigs -x -lseg:$1000 AppleShare ...` and `LinkIIGS -x -lseg midi ...`.
linkiigs read `-x` as its short form of --auxtype, so it swallowed the next
token: "Invalid numeric value for --auxtype: '-lseg:$1000'".

Checks:
  - `-x -lseg:$1000 SEG` and `-x -lseg SEG` link, the -lseg is honoured, and
    the output equals the same link without `-x` (plain OMF is already the
    default here);
  - `-x` before an input file links that file;
  - `-E -x` and `-x -E` write no ~ExpressLoad segment (`-x` wins);
  - `--auxtype $0140` and `-at $0140` still set the aux type.
"""
from __future__ import annotations

import argparse
import subprocess
import sys
import tempfile
from pathlib import Path

SRC = ("        LONGA ON\n"
       "MAIN    START\n"
       "        LDA #$1234\n"
       "        RTL\n"
       "        END\n")

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--linkiigs", required=True)
    args = ap.parse_args()
    asm = Path(args.asmiigs).resolve()
    link = Path(args.linkiigs).resolve()
    with tempfile.TemporaryDirectory(prefix="mpw_nox_") as t:
        tmp = Path(t)

        def run(exe, *a):
            return subprocess.run([str(exe), *a], capture_output=True, text=True,
                                  cwd=tmp, timeout=60)

        (tmp / "m.s").write_text(SRC)
        r = run(asm, "m.s", "-o", "m.omf")
        if r.returncode != 0:
            print(f"FAIL: assembling\n{r.stdout}{r.stderr}")
            return 1

        def out(name, *opts):
            p = tmp / name
            if p.exists():
                p.unlink()
            r = run(link, *opts)
            data = p.read_bytes() if p.exists() else b""
            return r, data

        def detail(r):
            return f"rc={r.returncode} {(r.stdout + r.stderr).strip()[-120:]!r}"

        _, ref_lseg = out("ref1", "-lseg:$1000", "AppleShare", "m.omf", "-o", "ref1")
        _, ref_lseg2 = out("ref2", "-lseg", "midi", "m.omf", "-o", "ref2")
        _, ref_plain = out("ref3", "m.omf", "-o", "ref3")
        check("references link", bool(ref_lseg and ref_lseg2 and ref_plain))
        check("-lseg names the load segment", b"AppleShare" in ref_lseg and b"midi" in ref_lseg2)

        print("\n-x is a switch, not --auxtype")
        r, d = out("o1", "-x", "-lseg:$1000", "AppleShare", "m.omf", "-o", "o1")
        check("-x -lseg:$1000 AppleShare (AppleShareCDEV)", r.returncode == 0 and d == ref_lseg, detail(r))
        r, d = out("o2", "-x", "-lseg", "midi", "m.omf", "-o", "o2")
        check("-x -lseg midi (MIDICDEV)", r.returncode == 0 and d == ref_lseg2, detail(r))
        r, d = out("o3", "-x", "m.omf", "-o", "o3")
        check("-x before an input file", r.returncode == 0 and d == ref_plain, detail(r))
        r, d = out("o4", "m.omf", "-o", "o4", "-x")
        check("-x last", r.returncode == 0 and d == ref_plain, detail(r))

        print("\n-x suppresses ExpressLoad")
        _, e = out("e0", "-E", "m.omf", "-o", "e0")
        check("-E alone writes ~ExpressLoad (control)", b"~ExpressLoad" in e)
        for opts in (["-E", "-x"], ["-x", "-E"]):
            r, d = out("e1", *opts, "m.omf", "-o", "e1")
            check(f"{' '.join(opts)}: no ~ExpressLoad", r.returncode == 0 and d and b"~ExpressLoad" not in d,
                  detail(r))

        print("\nthe aux type keeps its spellings")
        for opts in (["--auxtype", "$0140"], ["-at", "$0140"]):
            meta = tmp / "t.out.meta"
            for p in (tmp / "t.out", meta):
                if p.exists():
                    p.unlink()
            r = run(link, "m.omf", "-o", "t.out", "--format", "tool", "-T", "1", "-t", "$BB", *opts)
            text = meta.read_text() if meta.exists() else ""
            check(f"{' '.join(opts)}", r.returncode == 0 and "aux_type=0x0140" in text.splitlines(), detail(r))

    print()
    if failures:
        print(f"FAIL: mpw_no_expressload - {len(failures)} assertion(s): {failures}")
        return 1
    print("PASS: mpw_no_expressload - MPW -x is the no-ExpressLoad switch")
    return 0


if __name__ == "__main__":
    sys.exit(main())
