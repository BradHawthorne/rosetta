#!/usr/bin/env python3
"""A backward branch that pass 1 expands is a relaxation site.  Ledger ASM-79.

In pass 1 every forward branch reserves 5 bytes (inverted branch + BRL).  A
BACKWARD branch over such sites can look out of range in pass 1 and be
reserved 5 bytes too, but that path did not record it as a site.  The branch
relaxer therefore kept it 5 bytes in its model, while the settle walk measured
it in range and emitted 2.  Every label after it was then 3 bytes low in the
walk.  A FORWARD branch across it, whose settled displacement is exactly +127,
was evaluated at its real PC against the relaxer's stale (+3) target, expanded,
and the expansion then justified itself on every later walk.

Apple's GSFirmware/Applesoft: `BNE KLOOP` (backward, -122 in the final layout)
drifted the model, and `BMI DATLOP` at $DC1F (+127 in Apple's listing) and
`BNE FCERR` at $E119 (+126) came out as 5-byte `Bxx *+5 / BRL`: 6 bytes too
long, every later address shifted.

Checks:
  - the forward `BMI far` at +127 is the 2-byte 30 7F;
  - the backward `BNE top` is the 2-byte form and reaches `top`;
  - the segment is exactly the short-form length (130 bytes);
  - a backward branch that is out of range in the final layout still expands
    (BEQ *+5 / BRL) and the BRL reaches its target;
  - (GS/OS tree present) Apple's APPLESOFT.aii: segment ROMASOFT is $2800
    bytes, as Apple's Applesoft.obj.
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


def segments(path: Path) -> dict[str, tuple[int, bytes]]:
    """Segment name -> (LENGTH, the bytes of its first LCONST/CONST record)."""
    b = path.read_bytes() if path.exists() else b""
    out: dict[str, tuple[int, bytes]] = {}
    pos = 0
    while pos + 0x2C <= len(b):
        bytecnt = struct.unpack_from("<I", b, pos)[0]
        if bytecnt == 0:
            break
        length = struct.unpack_from("<I", b, pos + 8)[0]
        lablen = b[pos + 13]
        dispname, dispdata = struct.unpack_from("<HH", b, pos + 40)
        n = pos + dispname + 10
        name = (b[n + 1:n + 1 + b[n]] if lablen == 0 else b[n:n + lablen]).decode("latin-1").strip()
        code = b""
        r = pos + dispdata
        op = b[r] if r < pos + bytecnt else 0
        if op == 0xF2:
            ln = struct.unpack_from("<I", b, r + 1)[0]
            code = b[r + 5:r + 5 + ln]
        elif 0x01 <= op <= 0xDF:
            code = b[r + 1:r + 1 + op]
        out[name] = (length, code)
        pos += bytecnt
    return out


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    a = ap.parse_args()
    with tempfile.TemporaryDirectory(prefix="asm-backsite-") as t:
        tmp = Path(t)

        def assemble(stem: str, text: str):
            src = tmp / f"{stem}.aii"
            src.write_text(text, encoding="ascii", newline="\n")
            obj = tmp / f"{stem}.obj"
            r = subprocess.run([a.asmiigs, str(src), "-o", str(obj)], capture_output=True, text=True, timeout=60)
            flat = tmp / f"{stem}.bin"
            subprocess.run([a.asmiigs, str(src), "--format", "bin", "-o", str(flat)], capture_output=True,
                           text=True, timeout=60)
            return r, obj, (flat.read_bytes() if flat.exists() else b"")

        # q (2) + top (1 NOP) + 30 forward BEQs to the next line (60) + DS 39 + back (2) + DS 25 + far (1)
        # far - (q + 2) = 1 + 60 + 39 + 2 + 25 = 127.   top - (back + 2) = -(60 + 39 + 2) = -101.
        lines = ["\t\tMACHINE\tM65816", "rom\t\tPROC", "q\t\tBMI\tfar", "top\t\tNOP"]
        for k in range(30):
            lines += [f"\t\tBEQ\tl{k}", f"l{k}\t\tEQU\t*"]
        lines += ["\t\tDS.B\t39", "back\t\tBNE\ttop", "\t\tDS.B\t25", "far\t\tRTS", "\t\tENDP", "\t\tEND", ""]
        r, o, code = assemble("drift", "\n".join(lines))
        seg = segments(o).get("rom")
        check("assembles", r.returncode == 0, r.stderr.strip()[-200:])
        check("forward BMI at +127 is 30 7F", code[:2] == b"\x30\x7f", code[:6].hex())
        bk = 2 + 1 + 60 + 39
        check("backward BNE top is short and reaches top",
              code[bk:bk + 2] == bytes([0xD0, (2 - (bk + 2)) & 0xFF]), code[bk:bk + 5].hex())
        check("segment is the short-form length (130)", seg is not None and seg[0] == 130,
              f"len={seg[0] if seg else None}")

        far = ["\t\tMACHINE\tM65816", "rom\t\tPROC", "top\t\tNOP", "\t\tDS.B\t200", "\t\tBEQ\ttop",
               "\t\tRTS", "\t\tENDP", "\t\tEND", ""]
        r, o, code = assemble("far", "\n".join(far))
        site = 201
        brl = struct.unpack_from("<h", code, site + 3)[0] if len(code) >= site + 5 else None
        check("an out-of-range backward branch still expands, BRL reaches top",
              r.returncode == 0 and code[site:site + 3] == b"\xd0\x03\x82" and brl is not None
              and site + 5 + brl == 0, code[site:site + 6].hex())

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
            check("ROMASOFT length is Apple's ($2800)",
                  r.returncode == 0 and apple is not None and ours is not None and ours[0] == apple[0] == 0x2800,
                  f"apple=${apple[0] if apple else 0:X} ours=${ours[0] if ours else 0:X}")
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
