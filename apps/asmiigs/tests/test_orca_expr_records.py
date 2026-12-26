#!/usr/bin/env python3
"""An ORCA/M or APW object writes every reference as an expression.  Ledger ASM-216.

Asm65816 2.1.0 keeps an operand's expression, not its value: FSntx EV5D hands
the operand to FKeep SKEXP, whose SKEXP2 writes a label of the segment being
assembled as its displacement ($87) and any other label as its name ($83), then
the rest of the expression.  ORCA Linker 2.0.3's pass 1 sends RELOC, INTERSEG,
cRELOC, cINTERSEG and SUPER to its invalid-record error (TermError 8), so an
object holding them does not link there at all.  Apple's APW objects (European
disk 0788, BusyBox O/UE.A) write `lda lastWindow+2` inside lastWindow's own
segment as EXPR 2: $87 $79, $81 2, $01, and from another segment as $83
lastWindow, $81 2, $01.

asmiigs --dialect-orca wrote cRELOC/cINTERSEG (and SUPER) for these.  The MPW
dialect is unchanged.  The record opcode (EXPR vs BKEXPR, FSntx EV5B) is a
separate item; this test checks the terms.

Checked: no relocation records in an ORCA object; the terms of each reference;
the MPW object still relocates; the linked image and relocation sites; a
grouped operand (`lab+(1)`) names its leading label.
"""
from __future__ import annotations

import argparse
import os
import re
import struct
import subprocess
import sys
import tempfile

ORCA = """seg1     start
         lda   lab+2
         lda   lab
         pea   lab|-16
         rts
lab      entry
         dc    i2'5'
         dc    a'lab'
         end
seg2     start
         jsr   seg1
         lda   lab+1
         rts
         end
"""
ORCA_GROUPED = """seg1     start
         rts
lab      entry
         dc    i2'5'
         end
seg2     start
         dc    a'lab+(1)'
         end
"""
MPW = """seg1     PROC  EXPORT
         lda   lab+2
         rts
lab      dc.w  5
         ENDP
         END
"""

RELOC_OPS = {0xE2: "RELOC", 0xE3: "INTERSEG", 0xF5: "cRELOC", 0xF6: "cINTERSEG", 0xF7: "SUPER"}


def expr_terms(b: bytes, p: int):
    """Decode one ORCA expression starting at p; return (terms, next p)."""
    terms = []
    while True:
        op = b[p]
        p += 1
        if op == 0x00:
            return terms, p
        if op in (0x81, 0x87):
            v, = struct.unpack_from("<i", b, p)
            p += 4
            terms.append(("val" if op == 0x81 else "segdisp", v))
        elif op == 0x83:
            n = b[p]
            terms.append(("label", b[p + 1:p + 1 + n].decode("latin1")))
            p += 1 + n
        elif op in (0x01, 0x02, 0x07):
            terms.append({0x01: "add", 0x02: "sub", 0x07: "shift"}[op])
        else:
            raise ValueError("expression op $%02X" % op)


def object_records(path: str):
    """{segment name: [(kind, offset, detail)]} for an OMF v2 object."""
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
        recs, pc, p = [], 0, dd
        while p < bc:
            op = b[p]
            p += 1
            if op == 0x00:
                break
            if op <= 0xDF:
                pc += op
                p += op
            elif op == 0xF2:
                k, = struct.unpack_from("<I", b, p)
                pc += k
                p += 4 + k
            elif op == 0xF1:
                k, = struct.unpack_from("<I", b, p)
                pc += k
                p += 4
            elif op == 0xE6:
                k = b[p]
                p += 1 + k + 4
            elif op in (0xEB, 0xEC, 0xED, 0xF3):
                size = b[p]
                terms, p = expr_terms(b, p + 1)
                recs.append(("expr", pc, (size, terms)))
                pc += size
            elif op in RELOC_OPS:
                recs.append((RELOC_OPS[op], pc, None))
                break
            else:
                recs.append(("other", pc, op))
                break
        out[name] = recs
        off += bc
    return out


def run(cmd):
    r = subprocess.run(cmd, capture_output=True, text=True, errors="replace", timeout=60)
    return r.returncode, (r.stdout + r.stderr).strip()


def assemble(asm, tmp, stem, text, orca):
    src = os.path.join(tmp, stem + ".asm")
    omf = os.path.join(tmp, stem + ".omf")
    with open(src, "w", newline="\n") as f:
        f.write(text)
    rc, out = run([asm] + (["--dialect-orca"] if orca else []) + [src, "-o", omf])
    return rc, omf, out


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--linkiigs", required=True)
    ap.add_argument("--dumpiigs", required=True)
    a = ap.parse_args()
    fails = 0

    def check(ok, what, detail=""):
        nonlocal fails
        fails += not ok
        print("%s  %s%s" % ("PASS" if ok else "FAIL", what, "" if ok else ": " + detail))

    with tempfile.TemporaryDirectory() as tmp:
        rc, omf, out = assemble(a.asmiigs, tmp, "orca", ORCA, True)
        check(rc == 0, "ORCA source assembles", out)
        segs = object_records(omf) if rc == 0 else {}
        kinds = sorted({k for recs in segs.values() for k, _, _ in recs})
        check(kinds == ["expr"], "ORCA object has expression records only", repr(kinds))
        got1 = [(o, d) for k, o, d in segs.get("seg1", []) if k == "expr"]
        want1 = [
            (1, (2, [("segdisp", 0x0A), ("val", 2), "add"])),        # lda lab+2
            (4, (2, [("segdisp", 0x0A)])),                           # lda lab
            (7, (2, [("segdisp", 0x0A), ("val", -16), "shift"])),    # pea lab|-16
            (0x0C, (2, [("segdisp", 0x0A)])),                        # dc a'lab'
        ]
        check(got1 == want1, "same-segment references are $87 displacement + constant",
              "got %r want %r" % (got1, want1))
        got2 = [(o, d) for k, o, d in segs.get("seg2", []) if k == "expr"]
        want2 = [
            (1, (2, [("label", "seg1")])),                           # jsr seg1
            (4, (2, [("label", "lab"), ("val", 1), "add"])),         # lda lab+1
        ]
        check(got2 == want2, "other-segment references are $83 name + constant",
              "got %r want %r" % (got2, want2))

        # Linked: the same program the relocation records described.
        load = os.path.join(tmp, "orca.s16")
        rc, out = run([a.linkiigs, omf, "-o", load])
        check(rc == 0, "ORCA object links", out)
        if rc == 0:
            txt = subprocess.run([a.dumpiigs, load], capture_output=True, text=True).stdout
            image = b""
            d = open(load, "rb").read()
            off = 0
            while off + 48 <= len(d):
                bc, = struct.unpack_from("<I", d, off)
                if bc == 0:
                    break
                dd, = struct.unpack_from("<H", d, off + 0x2A)
                p = off + dd
                while d[p] != 0:
                    op = d[p]
                    if op <= 0xDF:
                        image += d[p + 1:p + 1 + op]
                        p += 1 + op
                    elif op == 0xF2:
                        k, = struct.unpack_from("<I", d, p + 1)
                        image += d[p + 5:p + 5 + k]
                        p += 5 + k
                    elif op == 0xE6:
                        p += 2 + d[p + 1] + 4
                    else:
                        break
                off += bc
            want_img = bytes.fromhex("AD0C00AD0A00F4000060" "05000A00" "200000AD0B0060")
            check(image == want_img, "linked image", "got %s want %s" % (image.hex().upper(),
                                                                      want_img.hex().upper()))
            sites = sorted(int(x, 16) for x in re.findall(r"(?:off=\$|abs=\$)([0-9A-F]+)", txt))
            check(sites == [1, 4, 7, 0x0C, 0x0F, 0x12], "linked relocation sites",
                  "got %r\n%s" % (sites, txt))

        rc, omf, out = assemble(a.asmiigs, tmp, "grouped", ORCA_GROUPED, True)
        want = [("expr", 0, (2, [("label", "lab"), ("val", 1), "add"]))]
        got = [(k, o, d) for k, o, d in object_records(omf).get("seg2", [])] if rc == 0 else out
        check(got == want, "grouped operand lab+(1) in another segment names lab", "got %r" % (got,))

        rc, omf, out = assemble(a.asmiigs, tmp, "mpw", MPW, False)
        kinds = sorted({k for recs in object_records(omf).values() for k, _, _ in recs}) if rc == 0 else []
        check(rc == 0 and kinds == ["cRELOC"], "MPW dialect still writes cRELOC", "rc %d %r %s" % (rc, kinds, out))
    print("%d failure(s)" % fails)
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
