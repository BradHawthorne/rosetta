#!/usr/bin/env python3
"""A SUPER INTERSEG1-12 site in a linked load file decompiles to `&SEGREF`.  Ledger DSM-139.

MPW LinkIIGS packs a 3-byte reference into another segment (`lda >label,X`,
`jml label`) as SUPER INTERSEG1-12 ($F7 subtype $02-$0D), and the loader reads
the target from the field itself: offset in the low word, segment number in the
third byte (Apple Relocation.a Do_SUPER).  deasmiigs's LOOPX-04 guard accepted a
linked field only in the cINTERSEG form (the target's flat link-time address), so
`lda >helper,X` packed this way came back as the literal `lda >$020010,X` and
the relinked image lost the relocation.  The 6.0.1 linker packs even one site
(LNK-36), which is how deasmiigs_interseg_nocov met it; two sites pack with or
without that rule.

Checks, on FIRST = `lda >helper,X` / `lda >helper+2,X` into SECOND, linked
--load-file, decompiled WITHOUT coverage:
  - the load file carries a SUPER subtype $02 with both sites;
  - both operands come back as `>&SEGREF(SECOND,...),X`;
  - reassembled and relinked, the image is byte-identical.
"""
from __future__ import annotations

import argparse
import os
import struct
import subprocess
import sys
import tempfile

MAIN = """ MACHINE 65816
 LONGA ON
 LONGI ON
Main PROC
 IMPORT helper
 LDA >helper,X
 LDA >helper+2,X
 RTL
 DS 256
 ENDP
"""
HELPER = """ MACHINE 65816
HelperSeg PROC
 DS 16
 EXPORT helper
helper ANOP
 DC.W 1,2
 ENDP
"""

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def super_types(path: str) -> dict[int, int]:
    """{subtype: site count} over every segment of a load file."""
    d, pos, out = open(path, "rb").read(), 0, {}
    while pos + 0x2C <= len(d):
        bc = struct.unpack_from("<I", d, pos)[0]
        if bc < 0x2C or bc > len(d) - pos:
            break
        i, end = pos + struct.unpack_from("<H", d, pos + 0x2A)[0], pos + bc
        while i < end and d[i] != 0:
            op = d[i]
            if op == 0xF2:
                i += 5 + struct.unpack_from("<I", d, i + 1)[0]
            elif op == 0xF7:
                n = struct.unpack_from("<I", d, i + 1)[0]
                body, k, sites = d[i + 6:i + 5 + n], 0, 0
                while k < len(body):
                    c = body[k]
                    if c & 0x80:
                        k += 1
                        continue
                    sites += c + 1
                    k += 2 + c
                out[d[i + 5]] = out.get(d[i + 5], 0) + sites
                i += 5 + n
            else:
                i += {0xF5: 7, 0xF6: 8, 0xE2: 11, 0xE3: 15}.get(op, len(d))
        pos += bc
    return out


def main() -> int:
    ap = argparse.ArgumentParser()
    for tool in ("asmiigs", "linkiigs", "deasmiigs"):
        ap.add_argument("--" + tool, required=True)
    a = ap.parse_args()
    with tempfile.TemporaryDirectory(prefix="dsm139-") as work:
        def run(*argv):
            return subprocess.run(list(argv), cwd=work, capture_output=True, text=True, timeout=180,
                                  errors="replace")
        for name, src in (("main", MAIN), ("helper", HELPER)):
            open(os.path.join(work, name + ".s"), "w").write(src)
            run(a.asmiigs, name + ".s", "-o", name + ".omf")
        r = run(a.linkiigs, "--load-file", "-lseg", "FIRST", "main.omf", "-lseg", "SECOND", "helper.omf",
                "-o", "image.omf")
        image = os.path.join(work, "image.omf")
        st = super_types(image) if os.path.exists(image) else {}
        check("the load file has a SUPER INTERSEG1 ($02) with two sites", st.get(2) == 2,
              f"{st} {(r.stdout + r.stderr).strip()[-120:]}")
        run(a.deasmiigs, "image.omf", "-o", "rec.s")
        text = open(os.path.join(work, "rec.s"), errors="replace").read() \
            if os.path.exists(os.path.join(work, "rec.s")) else ""
        n = text.count(">&SEGREF(SECOND,")
        check("without coverage both long,X operands are >&SEGREF(SECOND,...),X", n == 2,
              [l.strip() for l in text.splitlines() if "lda" in l.lower()][:3])
        run(a.asmiigs, "rec.s", "-o", "rec.omf")
        run(a.linkiigs, "--load-file", "-lseg", "FIRST", "rec.omf(FIRST)", "-lseg", "SECOND", "rec.omf(SECOND)",
            "-o", "rec_linked.omf")
        rl = os.path.join(work, "rec_linked.omf")
        check("relinked image is byte-identical",
              os.path.exists(rl) and open(rl, "rb").read() == open(image, "rb").read())
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
