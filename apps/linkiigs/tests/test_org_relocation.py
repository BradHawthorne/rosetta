#!/usr/bin/env python3
"""ORG'd segments must not double-count their origin.  Ledger LNK-01.

OMF relocation operands and GLOBAL values are SEGMENT-RELATIVE: the segment
header carries `ORG`, and the linker (or the System Loader) adds the segment's
actual load address.  asmiigs emitted them ORG-ABSOLUTE, so the origin was
counted twice -- `ofunc` at $1000 in a segment ORG'd to $1000 linked to $2000.

The tell was inside a single record.  `cRELOC off=$0003 val=$1000` has its
OFFSET segment-relative (fixed earlier, `codegen_reloc_cursor`) and its VALUE
ORG-absolute: two coordinate spaces in one record.  Nothing compared them,
because no registered test assembled a non-zero-ORG segment at all.

Assertions, in the order they matter:
  1. object: a label at the start of an ORG'd segment relocates to 0, not $1000
  2. linked: the same reference resolves to $1000, not $2000
  3. an absolute GEQU export stays absolute -- the rebase must not touch a
     symbol that never had a segment (the over-correction this invites)
  4. a zero-ORG segment is untouched, which is the whole relocatable corpus

`dumpiigs` is the reader, deliberately: parsing the OMF here with the same
understanding that produced the bug is how a self-consistent format defect
stays invisible (cf. DSK-04).
"""
from __future__ import annotations

import argparse
import re
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

failures: list[str] = []


def check(label: str, ok: bool, detail: str = "") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def reloc_vals(dump: str) -> list[int]:
    return [int(m, 16) for m in re.findall(r"cRELOC.*?val=\$([0-9A-Fa-f]+)", dump)]


def global_val(dump: str, name: str) -> int | None:
    # Ledger L65-04: exports are `$E7` GEQU records now (a GLOBAL has no value
    # field in the format).  dumpiigs prints the equate value for both, so the
    # assertion below is unchanged -- only which opcode carries it.
    m = re.search(rf"(?:GLOBAL|GEQU)\s+sym={re.escape(name)}\s.*?val=\$([0-9A-Fa-f]+)",
                  dump)
    return int(m.group(1), 16) if m else None


def main() -> int:
    ap = argparse.ArgumentParser()
    for t in ("asmiigs", "linkiigs", "dumpiigs"):
        ap.add_argument(f"--{t}", required=True)
    args = ap.parse_args()
    for t in ("asmiigs", "linkiigs", "dumpiigs"):
        if not Path(getattr(args, t)).exists():
            print(f"SKIP: {t} not present")
            return 0

    tmp = Path(tempfile.mkdtemp(prefix="lnk01_"))

    def run(exe, *a):
        return subprocess.run([exe, *a], capture_output=True, text=True, cwd=tmp)

    def asm(name: str, src: str) -> str:
        (tmp / f"{name}.s").write_text(src)
        r = run(args.asmiigs, f"{name}.s", "-o", f"{name}.omf")
        if r.returncode != 0:
            print(f"FAIL: assembling {name} -> rc={r.returncode}\n{r.stdout}{r.stderr}")
            sys.exit(1)
        return run(args.dumpiigs, f"{name}.omf").stdout

    print("LNK-01: a label at the start of an ORG'd segment")
    d = asm("org", "        LONGA ON\n"
                   "OSEG    START\n"
                   "        ORG   $1000\n"
                   "        EXPORT ofunc\n"
                   "ofunc   LDA   #$01\n"
                   "        DC.L  ofunc\n"
                   "        END\n")
    vals = reloc_vals(d)
    check("cRELOC operand is segment-relative", vals == [0x0000],
          f"got {[hex(v) for v in vals]}, want [0x0]")
    g = global_val(d, "ofunc")
    check("GLOBAL value is segment-relative", g == 0x0000,
          f"got {hex(g) if g is not None else None}, want 0x0")

    r = run(args.linkiigs, "org.omf", "-o", "org.out")
    check("link succeeds", r.returncode == 0, f"rc={r.returncode}")
    # LNK-24/LNK-27: every segment that places bytes has an ORG, so the
    # output is a fixed-address image at $1000: no relocation records, and
    # the DC.L holds the label's real address in the bytes themselves.
    out = (tmp / "org.out").read_bytes()
    org = struct.unpack_from("<I", out, 24)[0]
    body = out[struct.unpack_from("<H", out, 42)[0]:]
    data = body[5:5 + struct.unpack_from("<I", body, 1)[0]] if body[:1] == b"\xf2" else b""
    check("the linked image is fixed at the segment's ORG", org == 0x1000, f"org {hex(org)}")
    check("linked reference resolves to the label's real address",
          data[3:7] == b"\x00\x10\x00\x00" and not reloc_vals(run(args.dumpiigs, "org.out").stdout),
          f"DC.L bytes {data[3:7].hex()}, want 00100000 and no relocation")

    print("\nLNK-01: the rebase must not reach an absolute export")
    d = asm("equ", "        LONGA ON\n"
                   "ESEG    START\n"
                   "        ORG   $1000\n"
                   "        EXPORT MYCONST\n"
                   "MYCONST GEQU  $00C030\n"
                   "efunc   LDA   #$01\n"
                   "        END\n")
    g = global_val(d, "MYCONST")
    check("an absolute GEQU export keeps its value", g == 0xC030,
          f"got {hex(g) if g is not None else None}, want 0xc030")

    print("\nLNK-01: a zero-ORG segment is unaffected")
    d = asm("noorg", "        LONGA ON\n"
                     "NSEG    START\n"
                     "        EXPORT nfunc\n"
                     "nfunc   LDA   #$01\n"
                     "        DC.L  nfunc\n"
                     "        END\n")
    vals = reloc_vals(d)
    check("cRELOC operand still 0", vals == [0x0000],
          f"got {[hex(v) for v in vals]}")
    check("GLOBAL still 0", global_val(d, "nfunc") == 0x0000)

    print()
    if failures:
        print(f"FAIL: org_relocation - {len(failures)} assertion(s): {failures}")
        return 1
    print("PASS: org_relocation - the origin is counted exactly once")
    return 0


if __name__ == "__main__":
    sys.exit(main())
