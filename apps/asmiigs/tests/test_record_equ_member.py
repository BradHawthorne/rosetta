#!/usr/bin/env python3
"""An EQU inside a RECORD template is a member visible by its plain name, like
a DS member.  Ledger ASM-80.

Apple's GSFirmware/Applesoft/APPLESOFT.aii declares its zero page as
`ZPage RECORD 0` / `ORG $50` / ... / `FAC: EQU *` / `FACEXP: DS.B 1` ... /
`DSCTMP EQU FAC`, then `WITH ZPage` inside the PROC.  A DS member got a weak
bare alias; an EQU member was stored only as `ZPage.FAC`, so `DSCTMP EQU FAC`
inside the record did not resolve and became 0 with no diagnostic.  The 17
`DSCTMP` operands (`STA DSCTMP` = 85 9D in Apple's listing) assembled as 85 00.

Checks:
  - `DSCTMP EQU FAC` (FAC: EQU *) inside the record is $51, so `STA DSCTMP` is 85 51;
  - `STA FAC`, an EQU of a DS member and an EQU of an EQU member are right;
  - `LDA #DSCTMP+1` is A9 52 00 (an absolute member, not a relocatable address);
  - the qualified `ZPage.DSCTMP` is $51 too;
  - (GS/OS tree present) asmiigs's flat binary of Apple's APPLESOFT.aii equals
    Apple's shipped GSFirmware/Applesoft/Applesoft byte for byte.
"""
from __future__ import annotations

import argparse
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve()
sys.path.insert(0, str(HERE.parents[3] / "scripts"))
import corpus_location  # noqa: E402

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


SRC = """\t\tMACHINE\tM65816
ZPage\t\tRECORD\t0
\t\tORG\t$50
A1\t\tDS.B\t1
FAC:\t\tEQU\t*
B1\t\tDS.B\t6
DSCTMP\t\tEQU\tFAC
OTHER\t\tEQU\tA1
SECOND\t\tEQU\tDSCTMP+2
\t\tENDR
rom\t\tPROC
\t\tWITH\tZPage
\t\tSTA\tDSCTMP
\t\tSTA\tFAC
\t\tSTA\tOTHER
\t\tSTA\tSECOND
\t\tLDA\t#DSCTMP+1
\t\tSTA\tZPage.DSCTMP
\t\tRTS
\t\tENDP
\t\tEND
"""


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    a = ap.parse_args()
    with tempfile.TemporaryDirectory(prefix="asm-receq-") as t:
        tmp = Path(t)
        src = tmp / "r.aii"
        src.write_text(SRC, encoding="ascii", newline="\n")
        out = tmp / "r.bin"
        r = subprocess.run([a.asmiigs, str(src), "--format", "bin", "-o", str(out)], capture_output=True,
                           text=True, timeout=60)
        code = out.read_bytes() if out.exists() else b""
        check("assembles", r.returncode == 0, (r.stderr + r.stdout).strip()[-200:])
        check("STA DSCTMP (EQU of an EQU * member) is 85 51", code[0:2] == b"\x85\x51", code[:2].hex())
        check("STA FAC is 85 51", code[2:4] == b"\x85\x51", code[2:4].hex())
        check("STA OTHER (EQU of a DS member) is 85 50", code[4:6] == b"\x85\x50", code[4:6].hex())
        check("STA SECOND (EQU DSCTMP+2) is 85 53", code[6:8] == b"\x85\x53", code[6:8].hex())
        check("LDA #DSCTMP+1 is A9 52 00 (16-bit A)", code[8:11] == b"\xa9\x52\x00", code[8:11].hex())
        check("STA ZPage.DSCTMP is 85 51", code[11:13] == b"\x85\x51", code[11:13].hex())

        print("\nApple's APPLESOFT.aii")
        root = corpus_location.find_corpus()
        d = Path(root) / "GSFirmware" / "Applesoft" if root else None
        if not (d and (d / "Applesoft.aii").is_file() and (d / "Applesoft").is_file()):
            print("  SKIP  GS/OS tree not present")
        else:
            flat = tmp / "as.bin"
            r = subprocess.run([a.asmiigs, str(d / "Applesoft.aii"), "--format", "bin", "-o", str(flat)],
                               capture_output=True, text=True, timeout=120, cwd=d)
            ours = flat.read_bytes() if flat.exists() else b""
            apple = (d / "Applesoft").read_bytes()
            ndiff = sum(1 for x, y in zip(ours, apple) if x != y) + abs(len(ours) - len(apple))
            check("flat binary equals Apple's Applesoft", r.returncode == 0 and ours == apple,
                  f"ours {len(ours)} bytes, apple {len(apple)}, {ndiff} differ")
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
