#!/usr/bin/env python3
"""`name PROC ORG expr` takes a symbolic ORG.  Ledger ASM-78.

Apple's GSFirmware/Applesoft/APPLESOFT.aii says `ROMLOC EQU $D000` and then
`ROMASOFT PROC ORG ROMLOC`.  Apple's Applesoft.obj has segment ROMASOFT with
ORG $D000.  asmiigs read the PROC attribute with strtoul, so a leading
identifier gave ORG 0: the segment was relocatable, the link relocated it,
and every absolute address in the binary was off by $D000.  (A PROC inside a
SEG already evaluated the expression; the top-level PROC path did not.)

Checks:
  - `PROC ORG ROMLOC` (ROMLOC EQU $D000): segment ORG $D000, and `JMP *`
    assembles 4C 00 D0;
  - `PROC ORG ROMLOC+$100`: ORG $D100;
  - `PROC EXPORT ORG $C700` (attribute order, numeric): ORG $C700, public;
  - `PROC TEMPORG BASE` keeps the segment relocatable (ORG 0) and assembles
    `JMP *` to the temporary address (4C 00 08);
  - an ORG symbol that cannot be resolved is an error, not a silent ORG 0;
  - (GS/OS tree present) Apple's APPLESOFT.aii assembles to segment ROMASOFT
    with ORG $D000, as Apple's Applesoft.obj.
"""
from __future__ import annotations

import argparse
import struct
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


def segments(path: Path) -> dict[str, tuple[int, int]]:
    """Segment name -> (ORG, KIND)."""
    b = path.read_bytes() if path.exists() else b""
    out: dict[str, tuple[int, int]] = {}
    pos = 0
    while pos + 0x2C <= len(b):
        bytecnt = struct.unpack_from("<I", b, pos)[0]
        if bytecnt == 0:
            break
        kind = struct.unpack_from("<H", b, pos + 20)[0]
        org = struct.unpack_from("<I", b, pos + 24)[0]
        dispname = struct.unpack_from("<H", b, pos + 40)[0]
        lablen = b[pos + 13]
        n = pos + dispname + 10
        if lablen == 0:
            name = b[n + 1:n + 1 + b[n]].decode("latin-1")
        else:
            name = b[n:n + lablen].decode("latin-1")
        out[name.strip()] = (org, kind)
        pos += bytecnt
    return out


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    a = ap.parse_args()
    with tempfile.TemporaryDirectory(prefix="asm-procorg-") as t:
        tmp = Path(t)

        def assemble(stem: str, text: str):
            src = tmp / f"{stem}.aii"
            src.write_text(text, encoding="ascii", newline="\n")
            obj = tmp / f"{stem}.obj"
            r = subprocess.run([a.asmiigs, str(src), "-o", str(obj)], capture_output=True, text=True, timeout=60)
            return r, obj

        head = "\t\tMACHINE\tM65816\nROMLOC\t\tEQU\t$D000\nBASE\t\tEQU\t$0800\n"
        r, o = assemble("sym", head + "rom\t\tPROC\tORG ROMLOC\nhere\t\tJMP\there\n\t\tENDP\n\t\tEND\n")
        s = segments(o).get("rom")
        data = o.read_bytes() if o.exists() else b""
        check("PROC ORG ROMLOC: ORG $D000", r.returncode == 0 and s is not None and s[0] == 0xD000,
              f"rc={r.returncode} {segments(o)} {r.stderr.strip()[-160:]}")
        check("  JMP * assembles to $D000", b"\x4c\x00\xd0" in data)

        r, o = assemble("sum", head + "rom\t\tPROC\tORG ROMLOC+$100\n\t\tRTL\n\t\tENDP\n\t\tEND\n")
        s = segments(o).get("rom")
        check("PROC ORG ROMLOC+$100: ORG $D100", r.returncode == 0 and s is not None and s[0] == 0xD100,
              f"{segments(o)}")

        r, o = assemble("num", head + "card\t\tPROC\tEXPORT ORG $C700\n\t\tRTL\n\t\tENDP\n\t\tEND\n")
        s = segments(o).get("card")
        check("PROC EXPORT ORG $C700: ORG $C700, public",
              r.returncode == 0 and s is not None and s[0] == 0xC700 and s[1] & 0x4000 == 0, f"{segments(o)}")

        r, o = assemble("tmp", head + "boot\t\tPROC\tTEMPORG BASE\nhere\t\tJMP\there\n\t\tENDP\n\t\tEND\n")
        s = segments(o).get("boot")
        data = o.read_bytes() if o.exists() else b""
        check("PROC TEMPORG BASE: relocatable, JMP * at $0800",
              r.returncode == 0 and s is not None and s[0] == 0 and b"\x4c\x00\x08" in data,
              f"{segments(o)}")

        r, o = assemble("bad", "\t\tMACHINE\tM65816\nrom\t\tPROC\tORG NOWHERE\n\t\tRTL\n\t\tENDP\n\t\tEND\n")
        check("an unresolved ORG symbol is an error", r.returncode != 0 and "NOWHERE" in (r.stderr + r.stdout),
              f"rc={r.returncode} {(r.stderr + r.stdout).strip()[-160:]}")

        print("\nApple's APPLESOFT.aii")
        root = corpus_location.find_corpus()
        src = Path(root) / "GSFirmware" / "Applesoft" if root else None
        if not (src and (src / "Applesoft.aii").is_file() and (src / "Applesoft.obj").is_file()):
            print("  SKIP  GS/OS tree not present")
        else:
            apple = segments(src / "Applesoft.obj").get("ROMASOFT")
            obj = tmp / "as.obj"
            r = subprocess.run([a.asmiigs, str(src / "Applesoft.aii"), "-o", str(obj)], capture_output=True,
                               text=True, timeout=120, cwd=src)
            ours = segments(obj).get("ROMASOFT")
            check("ROMASOFT ORG is Apple's", r.returncode == 0 and apple is not None and ours is not None
                  and ours[0] == apple[0] == 0xD000, f"apple={apple} ours={ours}")
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
