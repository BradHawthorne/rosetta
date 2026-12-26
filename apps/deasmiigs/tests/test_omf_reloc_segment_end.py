#!/usr/bin/env python3
"""A reference to a segment's own end keeps its record.  Ledger DSM-136.

Selector's copy loop reads `lda ZPLabel,X`, where `ZPLabel` sits after the
segment's last byte, the start of the next segment (`ZPLoaderORG`).  The
cRELOC's target is the segment's length.  The anchor speller declined a
target that already had a name, and at the segment's end that name is the
NEXT segment's, so no speller named it and the operand fell to the literal
`!$05BE,X` without its record.  The anchor walk now takes the segment end,
starting from the byte before it.

Checks (default options):
  - every cRELOC (offset, size, shift, value) round-trips;
  - the decompile reassembles to the same code bytes.
"""
from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
import tempfile
from dumpiigs_path import find_dumpiigs  # noqa: E402

SRC = """		MACHINE	M65816
		LONGA	OFF
		LONGI	OFF
Code		PROC	EXPORT
		ldx	#0
loop		lda	EndL,X
		sta	$1000,X
		inx
		cpx	#4
		bne	loop
		rtl
msg		dc.b	'HELLO'
EndL
		ENDP
Next		PROC
		dc.b	1,2,3,4
		ENDP
		END
"""


def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True, timeout=300,
                          errors="replace")


def relocs(dumpiigs, path):
    out = []
    for line in run([dumpiigs, path]).stdout.splitlines():
        m = re.search(r"\$(?:E2 RELOC|F5 cRELOC)\s+size=(\d+) shift=(-?\d+) "
                      r"off=\$([0-9A-F]+) val=\$([0-9A-F]+)", line)
        if m:
            out.append(("R", int(m.group(3), 16), int(m.group(1))))
            continue
        m = re.search(r"page=(\d+) off=\$([0-9A-F]+) abs=\$([0-9A-F]+)", line)
        if m:
            out.append(("S", int(m.group(3), 16), 2))
    return sorted(out)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--deasmiigs", required=True)
    ap.add_argument("--dumpiigs", default=None)
    a = ap.parse_args()
    dump = a.dumpiigs or find_dumpiigs(a.asmiigs)
    if not os.path.exists(dump):
        print("FAIL: dumpiigs not found at %s" % dump)
        return 1
    sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)),
                                    "..", "..", "..", "scripts"))
    from corpus_roundtrip import segment_code  # noqa: E402

    fails = []
    with tempfile.TemporaryDirectory(prefix="dsm136_") as td:
        s, o = os.path.join(td, "u.s"), os.path.join(td, "u.omf")
        d, r = os.path.join(td, "d.s"), os.path.join(td, "r.omf")
        with open(s, "w", newline="\n") as fh:
            fh.write(SRC)
        ra = run([a.asmiigs, s, "-o", o])
        if ra.returncode:
            print("FAIL: synthetic did not assemble: " + (ra.stderr or ra.stdout)[-300:])
            return 1
        orig = relocs(dump, o)
        if orig != [("R", 3, 2)]:
            print("FAIL: fixture needs one size-2 record at $0003 (lda EndL,X), got %r" % (orig,))
            return 1
        if run([a.deasmiigs, o, "-o", d]).returncode or not os.path.exists(d):
            print("FAIL: did not decompile")
            return 1
        rr = run([a.asmiigs, d, "-o", r])
        if rr.returncode:
            fails.append("decompile did not reassemble: " + (rr.stderr or rr.stdout)[-300:])
        else:
            back = relocs(dump, r)
            if [x[1:] for x in back] != [x[1:] for x in orig]:
                fails.append("relocation sites did not round-trip\n    orig %r\n    back %r"
                             % (orig, back))
            if [c for _, c in segment_code(o)] != [c for _, c in segment_code(r)]:
                fails.append("code bytes differ after the round trip")
    if fails:
        print("FAIL:")
        for f in fails:
            print(" -", f)
        return 1
    print("PASS: a reference to the segment end keeps its record")
    return 0


if __name__ == "__main__":
    sys.exit(main())
