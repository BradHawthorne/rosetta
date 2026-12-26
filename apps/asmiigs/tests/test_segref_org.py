#!/usr/bin/env python3
"""`&SEGREF(seg, off)` into an ORG'd segment is that segment's address.  Ledger ASM-92.

`&SEGREF(seg, off)` (DSM-32) names offset `off` of segment `seg` without
exporting a label.  It evaluated to the bare offset.  A label is an address --
its segment's ORG plus its offset -- and the INTERSEG path subtracts the
target's ORG to make the record's operand segment-relative (LNK-01).  For a
relocatable target (ORG 0) the two agree.  For an ORG'd one the record came
out as `off - ORG` ($0004 - $E1D200 = $FF1E2E04) and the field as `off`
alone.  deasmiigs writes `&SEGREF` for every intersegment operand, so every
such reference into GQuit's ORG'd `seg_e0` / `seg_e1` reassembled wrong, and
`jsl Hi` into an ORG $E0D000 segment came back `22 00 00 00`.

Checks (synthetic):
  - `lda !&SEGREF(sB,$0004)` with sB at ORG $E1D200: a cINTERSEG with
    segoff $0004, field bytes $D204;
  - the same into a relocatable segment: segoff $0004, field $0004
    (unchanged);
  - `jsl Hi` into ORG $E0D000, decompiled (deasmiigs writes
    `jsl >&SEGREF(Hi,$0000)`) and reassembled: the same bytes and record.
"""
from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
import tempfile

ORGD = ("\t\tMACHINE\tM65816\n\t\tLONGA\tON\n\t\tLONGI\tON\n"
        "sA\t\tPROC\tEXPORT,ORG $E0D000\n\t\tlda\t!&SEGREF(sB,$0004)\n\t\trtl\n\t\tENDP\n"
        "sB\t\tPROC\tEXPORT,ORG $E1D200\n\t\tnop\n\t\tnop\n\t\tnop\n\t\tnop\n"
        "\t\tdc.w\t0\n\t\tENDP\n\t\tEND\n")
RELOC = ORGD.replace(",ORG $E0D000", "").replace(",ORG $E1D200", "")
CALL = ("\t\tMACHINE\tM65816\n\t\tLONGA\tON\n\t\tLONGI\tON\n"
        "Lo\t\tPROC\tEXPORT,ORG $6800\n\t\tjsl\tHi\n\t\trts\n\t\tENDP\n"
        "Hi\t\tPROC\tEXPORT,ORG $E0D000\n\t\tnop\n\t\trtl\n\t\tENDP\n\t\tEND\n")

ISEG_RE = re.compile(r"cINTERSEG\s+size=(\d) shift=(-?\d+) off=\$([0-9A-F]+) seg=(\d+) segoff=\$([0-9A-F]+)")


def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True, timeout=300, errors="replace")


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--deasmiigs", required=True)
    ap.add_argument("--dumpiigs", required=True)
    a = ap.parse_args()
    sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)),
                                    "..", "..", "..", "scripts"))
    from corpus_roundtrip import segment_code  # noqa: E402

    fails = []
    with tempfile.TemporaryDirectory(prefix="asm92_") as td:
        def asm(tag, src):
            s, o = os.path.join(td, tag + ".s"), os.path.join(td, tag + ".omf")
            with open(s, "w", newline="\n") as fh:
                fh.write(src)
            r = run([a.asmiigs, s, "-o", o])
            if r.returncode:
                fails.append("%s did not assemble: %s" % (tag, (r.stderr or r.stdout)[-300:]))
                return None
            return o

        def isegs(o):
            return ISEG_RE.findall(run([a.dumpiigs, o]).stdout or "")

        for tag, src, field in (("orgd", ORGD, "ad04d26b"), ("reloc", RELOC, "ad04006b")):
            o = asm(tag, src)
            if not o:
                continue
            rec = isegs(o)
            if len(rec) != 1 or int(rec[0][4], 16) != 4:
                fails.append("%s: records %r, want one cINTERSEG with segoff $0004" % (tag, rec))
            got = dict(segment_code(o) or []).get("sA", b"").hex()
            if got != field:
                fails.append("%s: sA is %s, want %s" % (tag, got, field))

        o = asm("call", CALL)
        if o:
            out, rt = os.path.join(td, "call.dis.s"), os.path.join(td, "call.rt.omf")
            r = run([a.deasmiigs, o, "-o", out])
            if r.returncode:
                fails.append("deasmiigs failed: " + (r.stderr or r.stdout)[-300:])
            else:
                r = run([a.asmiigs, out, "-o", rt])
                if r.returncode:
                    fails.append("reassembly failed: " + (r.stderr or r.stdout)[-300:])
                else:
                    want = dict(segment_code(o) or []).get("Lo", b"")
                    got = dict(segment_code(rt) or []).get("Lo", b"")
                    if want.hex() != "2200d0e060":
                        fails.append("original Lo is %s, want 2200d0e060" % want.hex())
                    if got != want:
                        fails.append("Lo reassembled to %s, want %s" % (got.hex(), want.hex()))
                    if isegs(rt) != isegs(o):
                        fails.append("records %r, want %r" % (isegs(rt), isegs(o)))
    if fails:
        print("FAIL:")
        for f in fails:
            print(" -", f)
        return 1
    print("PASS: &SEGREF into an ORG'd segment is that segment's address")
    return 0


if __name__ == "__main__":
    sys.exit(main())
