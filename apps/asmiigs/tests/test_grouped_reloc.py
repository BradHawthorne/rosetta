#!/usr/bin/env python3
"""A grouped operand that is an address keeps its relocation.  Ledger ASM-217.

asmiigs decided whether an operand is an address in two places: a scan of the
whole expression's additive terms, which gave up at any parenthesis, and a
fallback that looks only at the operand's first label.  An operand that begins
with `(` reached neither, so `dc.w (lab)+1`, `lda #(lab)+1` and `(a-b)+c` were
written as absolute numbers with no relocation record: right at link address 0,
wrong once loaded anywhere else.  No error, no warning.  The ORCA form
`dc a'(lab)+1'` was the same.

The scan now treats a parenthesised group as part of the sum, the sign in front
of it applying to every term inside (as ledger ASM-140's difference scan does),
and a sum of several labels of one segment that nets to one label is that
segment's address plus a constant.

Checked: the field bytes and the relocation record of each form, in one segment
and across segments, both dialects; differences of grouped labels stay absolute.
"""
from __future__ import annotations

import argparse
import os
import struct
import subprocess
import sys
import tempfile

# seg1: rts at 0, lab at 1 (dc.w 5), lab2 at 3 (dc.w 6), the operand at 5.
MPW_ONE = "seg1     PROC\n         rts\nlab      dc.w 5\nlab2     dc.w 6\n         {op}\n         ENDP\n         END\n"
# (operand, field bytes, relocation (size, value) or None)
MPW_CASES = [
    ("dc.w  (lab)+1", "0200", (2, 2)),
    ("dc.w  ((lab))+2", "0300", (2, 3)),
    ("dc.w  (lab2-lab)+lab", "0300", (2, 3)),
    ("dc.w  -(lab-lab2)+lab", "0300", (2, 3)),
    ("dc.w  lab+(lab2-lab)", "0300", (2, 3)),
    ("dc.w  (lab2-lab)", "0200", None),
    ("dc.w  lab-(lab2)", "FEFF", None),
]
MPW_IMM = "seg1     PROC\n         rts\nlab      dc.w 5\n         lda   #(lab)+1\n         ENDP\n         END\n"
MPW_CROSS = ("seg1     PROC  EXPORT\n         rts\n         EXPORT other\nother    dc.w 5\n         ENDP\n"
             "seg2     PROC\n         dc.w  (other)+1\n         rts\n         ENDP\n         END\n")
# GQuit.src `ldy #(display_buffer AND $FFFF)+2`: a word operator inside a group is no sum of terms.
MPW_WORD = ("abs      equ   $E12345\nseg1     PROC\n         rts\n         lda   #(abs AND $FFFF)+2\n"
            "         ENDP\n         END\n")
ORCA = ("seg1     start\n         rts\nlab      entry\n         dc    i2'5'\n         dc    a'(lab)+1'\n"
        "         end\nseg2     start\n         dc    a'(lab)+1'\n         end\n")


def parse(path):
    """{segment: (data bytes, [(kind, offset, detail)])} for an OMF v2 object."""
    d = open(path, "rb").read()
    out, off = {}, 0
    while off + 48 <= len(d):
        bc, = struct.unpack_from("<I", d, off)
        if bc == 0:
            break
        b = d[off:off + bc]
        dn, dd = struct.unpack_from("<HH", b, 0x28)
        n = b[dn + 10]
        name = b[dn + 11:dn + 11 + n].decode("latin1")
        data, recs, p = b"", [], dd
        while p < bc:
            op = b[p]
            p += 1
            if op == 0x00:
                break
            if op <= 0xDF:
                data += b[p:p + op]
                p += op
            elif op == 0xF2:
                k, = struct.unpack_from("<I", b, p)
                data += b[p + 4:p + 4 + k]
                p += 4 + k
            elif op == 0xE6:
                p += 1 + b[p] + 4
            elif op == 0xF5:
                sz, sh, o, v = struct.unpack_from("<BBHH", b, p)
                recs.append(("cRELOC", o, (sz, v)))
                p += 6
            elif op == 0xF6:
                sz, sh, o, sg, so = struct.unpack_from("<BBHBH", b, p)
                recs.append(("cINTERSEG", o, (sz, so)))
                p += 7
            elif op == 0xEB:
                sz = b[p]
                q, terms = p + 1, []
                while b[q] != 0:
                    t = b[q]
                    if t in (0x81, 0x87):
                        terms.append((t, struct.unpack_from("<i", b, q + 1)[0]))
                        q += 5
                    elif t == 0x83:
                        terms.append((t, b[q + 2:q + 2 + b[q + 1]].decode("latin1")))
                        q += 2 + b[q + 1]
                    else:
                        terms.append(t)
                        q += 1
                recs.append(("EXPR", len(data), tuple(terms)))
                data += b"\0" * sz
                p = q + 1
            else:
                recs.append(("other", len(data), op))
                break
        out[name] = (data, recs)
        off += bc
    return out


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    a = ap.parse_args()
    fails = 0

    def check(ok, what, detail=""):
        nonlocal fails
        fails += not ok
        print("%s  %s%s" % ("PASS" if ok else "FAIL", what, "" if ok else ": " + detail))

    with tempfile.TemporaryDirectory() as tmp:
        def asm(text, orca=False):
            src, omf = os.path.join(tmp, "t.asm"), os.path.join(tmp, "t.omf")
            if os.path.exists(omf):
                os.remove(omf)
            with open(src, "w", newline="\n") as f:
                f.write(text)
            r = subprocess.run([a.asmiigs] + (["--dialect-orca"] if orca else []) + [src, "-o", omf],
                               capture_output=True, text=True, errors="replace", timeout=60)
            return r.returncode, (parse(omf) if r.returncode == 0 else {}), (r.stdout + r.stderr).strip()

        for op, field, rel in MPW_CASES:
            rc, segs, out = asm(MPW_ONE.format(op=op))
            data, recs = segs.get("seg1", (b"", []))
            got = (data[5:7].hex().upper(), [(o, d) for k, o, d in recs if k == "cRELOC"])
            want = (field, [(5, rel)] if rel else [])
            check(rc == 0 and got == want, "MPW `%s`" % op, "rc %d got %r want %r %s" % (rc, got, want, out))

        rc, segs, out = asm(MPW_IMM)
        data, recs = segs.get("seg1", (b"", []))
        got = (data[3:6].hex().upper(), recs)
        want = ("A90200", [("cRELOC", 4, (2, 2))])
        check(rc == 0 and got == want, "MPW `lda #(lab)+1`", "rc %d got %r want %r %s" % (rc, got, want, out))

        rc, segs, out = asm(MPW_CROSS)
        data, recs = segs.get("seg2", (b"", []))
        check(rc == 0 and recs == [("cINTERSEG", 0, (2, 2))], "MPW `(other)+1` from another segment",
              "rc %d got %r %s" % (rc, recs, out))

        rc, segs, out = asm(MPW_WORD)
        data, recs = segs.get("seg1", (b"", []))
        got = (data[1:4].hex().upper(), recs)
        check(rc == 0 and got == ("A94723", []), "MPW `lda #(abs AND $FFFF)+2` stays absolute",
              "rc %d got %r %s" % (rc, got, out))

        rc, segs, out = asm(ORCA, orca=True)
        own = [r for r in segs.get("seg1", (b"", []))[1] if r[0] == "EXPR"]
        other = [r for r in segs.get("seg2", (b"", []))[1] if r[0] == "EXPR"]
        check(rc == 0 and own == [("EXPR", 3, ((0x87, 1), (0x81, 1), 0x01))],
              "ORCA `dc a'(lab)+1'` in lab's segment", "rc %d got %r %s" % (rc, own, out))
        check(rc == 0 and other == [("EXPR", 0, ((0x83, "lab"), (0x81, 1), 0x01))],
              "ORCA `dc a'(lab)+1'` from another segment", "rc %d got %r %s" % (rc, other, out))
    print("%d failure(s)" % fails)
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
