#!/usr/bin/env python3
"""A relocatable value below its segment's ORG is still rebased.  Ledger ASM-82.

LNK-01: an OMF relocation's value is segment-relative; the linker or loader adds
the segment's address.  codegen_seg_relative() rebased a value only when it was
at or above the segment's ORG, taking anything lower as "not an address in this
segment".  Apple's Applesoft (`ROMASOFT PROC ORG $D000`) has
`LDA #>RESLST-$100` with RESLST = $D0D0: the value $CFD0 is below $D000, was
written un-rebased, and the link added $D000 again -- $9F where Apple's binary
has $CF (two bytes, +$597 and +$741).

Checks (assemble, link, MakeBinIIGS):
  - `LDA #>top-$100` in `p PROC ORG $1000` reads $0F;
  - `LDA #<top-$10` reads $F0, `DC.W top-$10` holds $0FF0;
  - an operand at/above ORG (`DC.W top+2`) is unchanged ($1002);
  - (GS/OS tree present) AsmIIGS -> LinkIIGS -> MakeBinIIGS on Apple's
    APPLESOFT.aii equals Apple's shipped Applesoft byte for byte.
"""
from __future__ import annotations

import argparse
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve()
SCRIPTS = HERE.parents[3] / "scripts"
sys.path.insert(0, str(SCRIPTS))
import corpus_location  # noqa: E402

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


SRC = """\t\tMACHINE\tM65816
\t\tLONGA\tOFF
p\t\tPROC\tORG $1000
top\t\tLDA\t#>top-$100
\t\tLDA\t#<top-$10
\t\tDC.W\ttop-$10
\t\tDC.W\ttop+2
\t\tENDP
\t\tEND
"""


def chain(asm: str, link: str, src: Path, tmp: Path, name: str, cwd: Path) -> tuple[bytes, str]:
    obj, rel, binf = tmp / f"{name}.obj", tmp / f"{name}.rel", tmp / f"{name}.bin"
    r1 = subprocess.run([asm, str(src), "-o", str(obj)], capture_output=True, text=True, timeout=120, cwd=cwd)
    r2 = subprocess.run([link, str(obj), "-o", str(rel)], capture_output=True, text=True, timeout=120)
    r3 = subprocess.run([sys.executable, "-E", "-s", str(SCRIPTS / "makebiniigs.py"), str(rel), "-o", str(binf)],
                        capture_output=True, text=True, timeout=120)
    err = (r1.stderr + r2.stderr + r3.stderr).strip()[-200:]
    return (binf.read_bytes() if binf.exists() else b""), err


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--linkiigs", required=True)
    a = ap.parse_args()
    with tempfile.TemporaryDirectory(prefix="asm-below-") as t:
        tmp = Path(t)
        src = tmp / "b.aii"
        src.write_text(SRC, encoding="ascii", newline="\n")
        b, err = chain(a.asmiigs, a.linkiigs, src, tmp, "b", tmp)
        check("links to 8 bytes", len(b) == 8, f"{b.hex()} {err}")
        check("LDA #>top-$100 reads $0F", b[0:2] == b"\xa9\x0f", b[0:2].hex())
        check("LDA #<top-$10 reads $F0", b[2:4] == b"\xa9\xf0", b[2:4].hex())
        check("DC.W top-$10 holds $0FF0", b[4:6] == b"\xf0\x0f", b[4:6].hex())
        check("DC.W top+2 holds $1002 (at/above ORG, unchanged)", b[6:8] == b"\x02\x10", b[6:8].hex())

        print("\nApple's Applesoft.make chain")
        root = corpus_location.find_corpus()
        d = Path(root) / "GSFirmware" / "Applesoft" if root else None
        if not (d and (d / "Applesoft.aii").is_file() and (d / "Applesoft").is_file()):
            print("  SKIP  GS/OS tree not present")
        else:
            ours, err = chain(a.asmiigs, a.linkiigs, d / "Applesoft.aii", tmp, "Applesoft", d)
            apple = (d / "Applesoft").read_bytes()
            diff = [i for i, (x, y) in enumerate(zip(ours, apple)) if x != y]
            check("AsmIIGS -> LinkIIGS -> MakeBinIIGS equals Apple's Applesoft", ours == apple,
                  f"ours {len(ours)} bytes, apple {len(apple)}, differ at {[hex(i) for i in diff[:6]]} {err}")
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
