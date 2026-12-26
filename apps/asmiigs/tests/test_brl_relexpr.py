#!/usr/bin/env python3
"""A BRL into another segment is a RELEXPR naming its target.  Ledger ASM-156.

GSOS61-36 carried such a BRL as a 2-byte cINTERSEG (or EXPR) on the operand,
and linkiigs told it from an address word only by the $82 in front of it.
HFS.FST (GS.OS/FSTs/HFS) has `DC.W i_devname+offset2+terminate_flag` = $8219
followed by `DC.W ih_ref_num`, a word in another segment: the linker took the
$82 for a BRL and wrote $0381, the displacement, where Apple's HFS.FST has
$130A, the address, and dropped its relocation.  OMF has a record for a branch
displacement, RELEXPR ($EE), which asmiigs already wrote for short branches
(ASM-137) and imports (ASM-65).

Checks:
  * `brl Far` and `brl Far+4` (Far an EXPORT PROC) are RELEXPRs, origin 2,
    `Far` and `Far+4`; no INTERSEG; linked, each lands on its target.
  * `brl &SEGREF(Far,$0002)` is written against Far: `Far+2`.
  * `brl &SEGREF(Second,$0002)`, Second a PROC without EXPORT: `Second+2`
    (its private GLOBAL, which the linker resolves within this file), and it
    lands there.
"""
from __future__ import annotations

import argparse
import os
import struct
import subprocess
import sys
import tempfile

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)),
                                "..", "..", "..", "scripts"))
import omf_sites  # noqa: E402

TAIL = ("\t\tRTL\n\t\tENDP\nSecond\t\tPROC\n\t\tLDA\t#1\n\t\tRTL\n\t\tENDP\n"
        "Far\t\tPROC\tEXPORT\n\t\tNOP\n\t\tNOP\n\t\tNOP\n\t\tNOP\n\t\tRTL\n\t\tENDP\n\t\tEND\n")
SRC = "\t\tMACHINE\tM65816\nFirst\t\tPROC\tEXPORT\n\t\tbrl\tFar\n\t\tbrl\tFar+4\n" + TAIL
SEGREF_OK = "\t\tMACHINE\tM65816\nFirst\t\tPROC\tEXPORT\n\t\tbrl\t&SEGREF(Far,$0002)\n" + TAIL
SEGREF_PRIV = "\t\tMACHINE\tM65816\nFirst\t\tPROC\tEXPORT\n\t\tbrl\t&SEGREF(Second,$0002)\n" + TAIL

# PushLabel "Far" ... End, as omf_sites.expr_records gives the expression bytes.
FAR = "8303466172"
FAR_PLUS = FAR + "81%02x00000001" + "00"
SECOND_PLUS_2 = "83065365636f6e64" + "8102000000" + "0100"

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def image(path: str) -> bytes:
    """The memory image of the first segment of a load file."""
    d = open(path, "rb").read()
    p, img = struct.unpack_from("<H", d, 42)[0], bytearray()
    end = struct.unpack_from("<I", d, 0)[0]
    while p < end and d[p]:
        op = d[p]
        if op <= 0xDF:
            img += d[p + 1:p + 1 + op]; p += 1 + op
        elif op == 0xF2:
            k = struct.unpack_from("<I", d, p + 1)[0]; img += d[p + 5:p + 5 + k]; p += 5 + k
        elif op == 0xE6:
            p += 2 + d[p + 1] + 4
        else:
            break
    return bytes(img)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--linkiigs", required=True)
    ap.add_argument("--dumpiigs", required=True)
    a = ap.parse_args()
    asm, lnk, dump = (os.path.abspath(p) for p in (a.asmiigs, a.linkiigs, a.dumpiigs))
    with tempfile.TemporaryDirectory(prefix="asm-brl-relexpr-") as tmp:
        def assemble(name: str, src: str) -> subprocess.CompletedProcess:
            with open(os.path.join(tmp, name + ".aii"), "w", encoding="ascii", newline="\n") as f:
                f.write(src)
            return subprocess.run([asm, name + ".aii", "-o", name + ".omf"], cwd=tmp,
                                  capture_output=True, text=True, timeout=60)

        r = assemble("a", SRC)
        check("assembles", r.returncode == 0, (r.stdout + r.stderr)[-200:])
        obj = os.path.join(tmp, "a.omf")
        ex = omf_sites.expr_records(obj)
        sites = omf_sites.parse_sites(omf_sites.dump_text(dump, obj))
        check("brl Far: RELEXPR origin 2 naming Far at +1",
              any(e[1] == 1 and e[2] == 0xEE and e[4] == 2 and e[5] == FAR + "00" for e in ex), ex)
        check("brl Far+4: RELEXPR origin 2, Far+4, at +4",
              any(e[1] == 4 and e[2] == 0xEE and e[4] == 2 and e[5] == FAR_PLUS % 4 for e in ex), ex)
        check("no INTERSEG or RELOC on either BRL", not any(k[0] == 1 for k in sites), sites)
        def link(name: str) -> tuple[subprocess.CompletedProcess, bytes]:
            out = os.path.join(tmp, name + ".load")
            r = subprocess.run([lnk, "-x", os.path.join(tmp, name + ".omf"), "-o", out],
                               capture_output=True, text=True, timeout=60)
            return r, (image(out) if r.returncode == 0 else b"")

        r, img = link("a")
        far = img.find(bytes.fromhex("eaeaeaea6b"))

        def lands(at: int) -> int:
            return at + 3 + struct.unpack_from("<h", img, at + 1)[0] if len(img) > at + 2 else -1

        check("linked: brl Far lands on Far", far > 0 and lands(0) == far, f"{lands(0)} vs {far}")
        check("linked: brl Far+4 lands on Far+4", far > 0 and lands(3) == far + 4,
              f"{lands(3)} vs {far + 4} " + (r.stdout + r.stderr)[-160:])

        r = assemble("b", SEGREF_OK)
        ex = omf_sites.expr_records(os.path.join(tmp, "b.omf")) if r.returncode == 0 else []
        check("brl &SEGREF(Far,$0002): RELEXPR Far+2",
              any(e[1] == 1 and e[2] == 0xEE and e[5] == FAR_PLUS % 2 for e in ex),
              ex or (r.stdout + r.stderr)[-200:])
        r = assemble("c", SEGREF_PRIV)
        ex = omf_sites.expr_records(os.path.join(tmp, "c.omf")) if r.returncode == 0 else []
        check("brl &SEGREF(Second,$0002), Second without EXPORT: RELEXPR Second+2",
              any(e[1] == 1 and e[2] == 0xEE and e[5] == SECOND_PLUS_2 for e in ex),
              ex or (r.stdout + r.stderr)[-200:])
        r, img = link("c")
        second = img.find(bytes.fromhex("a901006b"))   # LDA #1 / RTL (16-bit A)
        check("linked: it lands on Second+2", second > 0 and lands(0) == second + 2,
              f"{lands(0)} vs {second + 2} " + (r.stdout + r.stderr)[-160:])
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
