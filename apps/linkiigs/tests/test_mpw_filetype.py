#!/usr/bin/env python3
"""MPW LinkIIGS spellings of the file type and aux type.  Orchard 6.1 plan defect O.

Apple's own make scripts (external/GSOS_6.0.1_source) pass the output file
type to LinkIIGS as a `$`-prefixed hex number or a ProDOS file-type name, and
the aux type with `-at`:

    LINKIIGS ace.asm.obj  -o tool029 -t TOL          (Scrap/IW tool makefiles)
    -t $BD -at 0                                      (make.pro.fst)
    LinkIIGS -o Start -t S16 -at $DB03 Startup.aii.obj
    ... -o ControlPanel.NDA.Load -t NDA

linkiigs parsed `-t` with the C-style radix-0 reader, so `-t $BD` and
`-t TOL` both failed with "Invalid numeric value for --filetype", and `-at`
was not an option at all.  The make scripts could not be replayed verbatim.

The value is observed where linkiigs records it: the ProDOS attribute
sidecar that `--format tool` writes (`file_type=` / `aux_type=`).
"""
from __future__ import annotations

import argparse
import subprocess
import sys
import tempfile
from pathlib import Path

SRC = ("        LONGA ON\n"
       "MAIN    START\n"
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
    tmp = Path(tempfile.mkdtemp(prefix="mpw_ftype_"))

    def run(exe, *a):
        return subprocess.run([str(exe), *a], capture_output=True, text=True,
                              cwd=tmp, timeout=60)

    (tmp / "m.s").write_text(SRC)
    r = run(asm, "m.s", "-o", "m.omf")
    if r.returncode != 0:
        print(f"FAIL: assembling\n{r.stdout}{r.stderr}")
        return 1

    def meta(*opts):
        out = tmp / "t.out"
        for p in (out, Path(str(out) + ".meta")):
            if p.exists():
                p.unlink()
        r = run(link, "m.omf", "-o", "t.out", "--format", "tool", "-T", "1", *opts)
        m = Path(str(out) + ".meta")
        text = m.read_text() if m.exists() else ""
        return r, text

    cases = [
        # (argv, expected file_type, expected aux_type, label)
        (["-t", "$BD"], 0xBD, 0x0000, "-t $BD (make.pro.fst)"),
        (["-t", "$bd"], 0xBD, 0x0000, "-t $bd (lower-case hex)"),
        (["-t", "TOL"], 0xBA, 0x0000, "-t TOL (Scrap makefile)"),
        (["-t", "tol"], 0xBA, 0x0000, "-t tol (case-insensitive name)"),
        (["-t", "NDA"], 0xB8, 0x0000, "-t NDA"),
        # Start's makefile says `-t S16 -at $DB03`; S16 is --format tool's
        # "not overridden" sentinel (it becomes $BA/$0000), so the aux type
        # is observed here with another named type.
        (["-t", "EXE", "-at", "$DB03"], 0xB5, 0xDB03, "-t EXE -at $DB03"),
        (["-t", "S16"], 0xBA, 0x0000, "-t S16 parses (tool default applies)"),
        (["-t", "$BD", "-at", "0"], 0xBD, 0x0000, "-t $BD -at 0"),
        (["-t", "$BB", "-at", "$0140"], 0xBB, 0x0140, "-t $BB -at $0140 (SCSI driver)"),
        (["-t", "CDA"], 0xB9, 0x0000, "-t CDA"),
        (["-t", "DVR"], 0xBB, 0x0000, "-t DVR"),
        (["-t", "FST"], 0xBD, 0x0000, "-t FST"),
        (["--filetype", "0xBD"], 0xBD, 0x0000, "--filetype 0xBD still works"),
        (["--filetype", "189"], 0xBD, 0x0000, "--filetype 189 (decimal) still works"),
        (["--auxtype", "$0140", "-t", "$BB"], 0xBB, 0x0140, "--auxtype $0140"),
        # Ledger LNK-20: the Mac HFS OSType form, 'p' ($70) + file type +
        # aux type, as 20 GS/OS make lines write it (ATRam `-t $70BB0203`,
        # the script's own `FileType = $BB  AuxType = $0203`; Teach `$70505445`).
        (["-t", "$70BB0203"], 0xBB, 0x0203, "-t $70BB0203 (ATRam: type $BB, aux $0203)"),
        (["-t", "$70505445"], 0x50, 0x5445, "-t $70505445 (Teach document)"),
        (["-t", "$70bb0110"], 0xBB, 0x0110, "-t $70bb0110 (lower-case hex)"),
        (["-t", "$70BB0203", "-at", "$0001"], 0xBB, 0x0001, "an explicit -at wins over the OSType aux"),
        (["-at", "$0001", "-t", "$70BB0203"], 0xBB, 0x0001, "...in either order"),
        # Ledger LNK-22: bare hex that is no ProDOS name.  ATResponder links
        # with `-t B6` and echoes `FileType = $B6` on the next line.
        (["-t", "B6"], 0xB6, 0x0000, "-t B6 (ATResponder: bare hex)"),
        (["-t", "b6"], 0xB6, 0x0000, "-t b6 (lower-case bare hex)"),
        (["-t", "BAD"], 0x01, 0x0000, "-t BAD is still the ProDOS name, not $BAD"),
        # Ledger LNK-53: the four-character OSType spelling, hex padded with
        # blanks.  GS.OS/MakeFiles/make.p8 links P8's parts with -t "06  " (BIN),
        # as its own SetFile line writes -t "FF  ".  "10  " is $10, not decimal.
        (["-t", "06  "], 0x06, 0x0000, "-t '06  ' (make.p8: padded OSType hex)"),
        (["-t", "FF  "], 0xFF, 0x0000, "-t 'FF  '"),
        (["-t", "10  "], 0x10, 0x0000, "-t '10  ' is $10"),
        (["-t", "TOL "], 0xBA, 0x0000, "-t 'TOL ' (padded name)"),
    ]
    print("MPW LinkIIGS -t / -at spellings reach the ProDOS attributes")
    for argv, ft, ax, label in cases:
        r, text = meta(*argv)
        want = [f"file_type=0x{ft:02X}", f"aux_type=0x{ax:04X}"]
        ok = r.returncode == 0 and all(w in text.splitlines() for w in want)
        check(label, ok, f"rc={r.returncode} {(r.stdout + r.stderr).strip()[-120:]!r} "
                         f"meta={text.strip().splitlines()[1:3]}")

    print("\nmalformed values are still rejected")
    for argv, label in ((["-t", "XYZ"], "-t XYZ (unknown name)"),
                        (["-t", "$"], "-t $ (no digits)"),
                        (["-t", "$1FFFF"], "-t $1FFFF (out of range)"),
                        (["-t", "$71BB0203"], "-t $71BB0203 (32 bits, not the 'p' OSType)"),
                        (["-t", "$70BB02030"], "-t $70BB02030 (more than 32 bits)"),
                        (["-t", "0G  "], "-t '0G  ' (padded, not hex)"),
                        (["-t", "    "], "-t four blanks"),
                        (["-t", "1 "], "-t '1 ' (padded, not four characters)"),
                        (["-at", "$1G"], "-at $1G (bad hex)")):
        r, _ = meta(*argv)
        check(label, r.returncode != 0, f"rc={r.returncode}")

    print()
    if failures:
        print(f"FAIL: mpw_filetype - {len(failures)} assertion(s): {failures}")
        return 1
    print("PASS: mpw_filetype - MPW -t/-at spellings accepted")
    return 0


if __name__ == "__main__":
    sys.exit(main())
