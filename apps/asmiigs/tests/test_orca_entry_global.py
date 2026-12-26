#!/usr/bin/env python3
"""An ORCA/M or APW `label ENTRY` is a public GLOBAL of type N.  Ledger ASM-214.

ORCA/M 2.0 Assembler Reference p. 326: "The label field of the ENTRY statement
becomes a global label."  p. 332: symbols defined by ENTRY inside a PRIVATE (or
PRIVDATA) segment are private to the assembly; elsewhere they are visible to
other assemblies.  p. 494: the GLOBAL record's type byte "corresponds exactly to
the type attribute used by the assembler", and p. 345 gives N for a label on a
directive line.  Apple's APW sample objects (European disk 0788, BusyBox
O/UG.ROOT) record `userID entry` as GLOBAL type $4E, private 0.

asmiigs applied the MPW AsmIIGS reading (ledger ASM-124: private, type $4D) to
ORCA/APW files as well, so a program whose ENTRY was used from another source
file did not link ("Undefined symbol").  The MPW reading must not change.

Checked: the GLOBAL record's offset, type byte and private flag; and for the
two-file link, the load segment's bytes and its relocation.
"""
from __future__ import annotations

import argparse
import os
import struct
import subprocess
import sys
import tempfile

ORCA_START = ("glob     start\n         rts\nflag     entry\n         dc    i2'7'\n"
              "         end\n")
ORCA_PRIVATE = ("hid      private\n         rts\nsecret   entry\n         dc    i2'9'\n"
                "         end\n")
ORCA_PRIVDATA = "dat      privdata\nx        entry\n         dc    i2'9'\n         end\n"
ORCA_USER = "main     start\n         lda   flag\n         rts\n         end\n"
MPW_PROC = ("Foo      PROC  EXPORT\n         lda   #0\nAltEnt   ENTRY\n         rts\n"
            "         ENDP\n         END\n")

# (name, source, ORCA dialect?, label, expected (segment, offset, type, private))
CASES = [
    ("ORCA ENTRY in START: public, type N", ORCA_START, True, "flag", ("glob", 1, 0x4E, 0)),
    ("ORCA ENTRY in PRIVATE: private, type N", ORCA_PRIVATE, True, "secret", ("hid", 1, 0x4E, 1)),
    ("ORCA ENTRY in PRIVDATA: private, type N", ORCA_PRIVDATA, True, "x", ("dat", 0, 0x4E, 1)),
    ("MPW label-field ENTRY unchanged (ASM-124)", MPW_PROC, False, "AltEnt", ("Foo", 3, 0x4D, 1)),
]


def segments(path: str):
    """Yield (name, records) for an OMF v2 file; records are (op, payload)."""
    d = open(path, "rb").read()
    off = 0
    while off + 48 <= len(d):
        bc, = struct.unpack_from("<I", d, off)
        if bc == 0:
            break
        b = d[off:off + bc]
        lablen = b[13]
        dn, dd = struct.unpack_from("<HH", b, 0x28)
        p = dn + 10
        if lablen == 0:
            n = b[p]
            name = b[p + 1:p + 1 + n].decode("latin1")
        else:
            name = b[p:p + lablen].decode("latin1").rstrip()
        recs, pc, p = [], 0, dd

        def label(q):
            if lablen == 0:
                k = b[q]
                return b[q + 1:q + 1 + k].decode("latin1"), q + 1 + k
            return b[q:q + lablen].decode("latin1").rstrip(), q + lablen

        while p < bc:
            op = b[p]
            p += 1
            if op == 0x00:
                break
            if op <= 0xDF:
                recs.append(("bytes", pc, b[p:p + op]))
                pc += op
                p += op
            elif op == 0xF2:
                n, = struct.unpack_from("<I", b, p)
                recs.append(("bytes", pc, b[p + 4:p + 4 + n]))
                pc += n
                p += 4 + n
            elif op == 0xE6:
                nm, p = label(p)
                ln, ty, pr = struct.unpack_from("<HBB", b, p)
                p += 4
                recs.append(("global", pc, (nm, ty, pr)))
            elif op == 0xF5:
                n, sh, o, v = struct.unpack_from("<BBHH", b, p)
                p += 6
                recs.append(("reloc", o, (n, sh, v)))
            elif op == 0xE2:
                n, sh, o, v = struct.unpack_from("<BBII", b, p)
                p += 10
                recs.append(("reloc", o, (n, sh, v)))
            else:
                recs.append(("other", pc, op))
                break
        yield name, recs
        off += bc


def assemble(asm: str, tmp: str, stem: str, text: str, orca: bool):
    src = os.path.join(tmp, stem + ".asm")
    omf = os.path.join(tmp, stem + ".omf")
    with open(src, "w", newline="\n") as f:
        f.write(text)
    cmd = [asm] + (["--dialect-orca"] if orca else []) + [src, "-o", omf]
    r = subprocess.run(cmd, capture_output=True, text=True, errors="replace", timeout=60)
    return r.returncode, omf, (r.stdout + r.stderr).strip()


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--linkiigs", required=True)
    a = ap.parse_args()
    fails = 0
    with tempfile.TemporaryDirectory() as tmp:
        for i, (name, text, orca, lab, want) in enumerate(CASES):
            rc, omf, out = assemble(a.asmiigs, tmp, "c%d" % i, text, orca)
            got = None
            if rc == 0:
                for seg, recs in segments(omf):
                    for kind, at, val in recs:
                        if kind == "global" and val[0] == lab:
                            got = (seg, at, val[1], val[2])
            ok = rc == 0 and got == want
            fails += not ok
            print("%s  %s: got %r want %r%s" % ("PASS" if ok else "FAIL", name, got, want,
                                               "" if rc == 0 else " (rc %d: %s)" % (rc, out)))

        # Two ORCA files: the ENTRY in one is used from the other.
        rc1, user, out1 = assemble(a.asmiigs, tmp, "user", ORCA_USER, True)
        rc2, defn, out2 = assemble(a.asmiigs, tmp, "defn", ORCA_START, True)
        load = os.path.join(tmp, "prog.s16")
        r = subprocess.run([a.linkiigs, user, defn, "-o", load], capture_output=True, text=True,
                           errors="replace", timeout=60)
        image, relocs = b"", []
        if r.returncode == 0 and os.path.exists(load):
            segs = list(segments(load))
            if len(segs) == 1:
                for kind, at, val in segs[0][1]:
                    if kind == "bytes":
                        image += val
                    elif kind == "reloc":
                        relocs.append((at,) + val)
        # main: LDA flag (AD 05 00), RTS; glob: RTS; flag: DC I2'7'.  Operand relocated to offset 5.
        want_img, want_rel = bytes.fromhex("AD050060600700"), [(1, 2, 0, 5)]
        ok = rc1 == 0 and rc2 == 0 and r.returncode == 0 and image == want_img and relocs == want_rel
        fails += not ok
        print("%s  two-file link through ORCA ENTRY: rc %d image %s relocs %r (want %s %r)%s" % (
            "PASS" if ok else "FAIL", r.returncode, image.hex().upper(), relocs,
            want_img.hex().upper(), want_rel, "" if r.returncode == 0 else " " + (r.stdout + r.stderr).strip()))
    print("%d failure(s)" % fails)
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())