#!/usr/bin/env python3
"""Layout-dependent Rez expressions: $$Word(label), $$Countof, forward labels.

FIRST_PRINCIPLES 2.1 (R1).  A Rez template expression is evaluated when its
inputs exist, not when it is read:

  constant inputs (literals, #define macros)   -> at the declaration;
  label offsets, array counts, bytes of the     -> after the resource body has
  resource image ($$Word(label), $$Countof)       been laid out.

The old parser evaluated EVERY expression the moment it read the template, so
`hex string[2*$$Word(height)*$$Word(width)]` (rCursor, TypesIIGS.r:579) died at
the DECLARATION with "Undefined identifier '$$Word'" -- in the shared header,
before any resource used the type, which blocked every .r file that includes
TypesIIGS.r.  Only the adjacent `integer = $$Countof(NAME)` form was special
cased, as a one-slot backpatch.

Decoded with `-f binary`: u32 count, then per resource
u16 type, u16 attr, u32 id, u32 size, data (all little endian).
"""
from __future__ import annotations

import os
import struct
import subprocess
import sys
import tempfile

REZ = os.environ.get("REZIIGS_BIN")
# A IIGS resource type is a number (ledger REZ-04): the fixtures' type names
# are #defined, as Types.rez defines Apple's.
TYPE_DEFS = "#define tBad $8100\n#define tCnt $8101\n#define tElem $8102\n#define tEnd $8103\n#define tFwd $8104\n#define tIcon $8105\n#define tIdx $8106\n#define tOpt $8107\n#define tStr $8108\n#define tWords $8109\n"
HERE = os.path.dirname(os.path.abspath(__file__))
APW = os.path.normpath(os.path.join(HERE, "..", "..", "..", "external", "APW",
                                    "RIIGSIncludes"))


def main() -> int:
    if not REZ or not os.path.exists(REZ):
        print("SKIP: REZIIGS_BIN not set or missing")
        return 77
    failures = []

    def check(label, ok, detail=""):
        print("  %s  %s%s" % ("PASS" if ok else "FAIL", label,
                              ("   " + str(detail)) if detail else ""))
        if not ok:
            failures.append(label)

    with tempfile.TemporaryDirectory() as td:
        def compile_r(src, name="t", incl=()):
            p = os.path.join(td, name + ".r")
            out = os.path.join(td, name + ".bin")
            if os.path.exists(out):
                os.remove(out)
            with open(p, "w", encoding="ascii", newline="\n") as fh:
                fh.write(TYPE_DEFS + src)
            cmd = [REZ, "-f", "binary"]
            for d in incl:
                cmd += ["-I", d]
            cmd += [p, "-o", out]
            r = subprocess.run(cmd, capture_output=True, text=True,
                               timeout=120, cwd=td)
            res = []
            if r.returncode == 0 and os.path.exists(out):
                blob = open(out, "rb").read()
                n = struct.unpack_from("<I", blob, 0)[0]
                off = 4
                for _ in range(n):
                    t, a, rid, sz = struct.unpack_from("<HHII", blob, off)
                    off += 12
                    res.append((t, rid, blob[off:off + sz]))
                    off += sz
            return r, res

        def data_of(res):
            return res[0][2] if res else None

        def hx(b):
            return None if b is None else b.hex(" ")

        def msg(r):
            return (r.stdout + r.stderr).strip()

        def expect_bytes(label, src, want, **kw):
            r, res = compile_r(src, **kw)
            got = data_of(res)
            check(label, r.returncode == 0 and got == bytes.fromhex(want),
                  "rc=%d got=[%s] want=[%s] %s" % (
                      r.returncode, hx(got), want, "" if r.returncode == 0
                      else msg(r)[-160:]))

        def expect_refusal(label, src, *needles, **kw):
            r, res = compile_r(src, **kw)
            m = msg(r)
            ok = r.returncode != 0 and not res and all(
                n.lower() in m.lower() for n in needles)
            check(label, ok, "rc=%d needles=%s msg=%s" % (
                r.returncode, needles, m[-200:]))

        # 1. The rCursor shape: a string length reads two words laid out
        #    BEFORE it (backward labels).  Declaration must not evaluate it.
        expect_bytes(
            "string[$$Word(h)*$$Word(w)] reads labelled words of the image",
            "type tWords { h: hex integer; w: hex integer; "
            "hex string[$$Word(h)*$$Word(w)]; };\n"
            "resource tWords (1) { $0001, $0002, $\"0102\" };\n",
            "01 00 02 00 01 02")
        expect_bytes(
            "the computed length pads short data (3 = 1*3)",
            "type tWords { h: hex integer; w: hex integer; "
            "hex string[$$Word(h)*$$Word(w)]; };\n"
            "resource tWords (1) { $0001, $0003, $\"0102\" };\n",
            "01 00 03 00 01 02 00")
        expect_bytes(
            "a #define in a layout-dependent length is read where it is declared",
            "#define W 3\n"
            "type tWords { h: integer; hex string[W + $$Word(h)]; };\n"
            "resource tWords (1) { 2, $\"0102030405\" };\n",
            "02 00 01 02 03 04 05")

        # 2. A default may reference a label that comes LATER (forward).
        expect_bytes(
            "forward label in a default: integer = (list-start)/8",
            "type tFwd { start: integer; integer = (list-start)/8; "
            "list: integer; };\n"
            "resource tFwd (1) { 7, 9 };\n",
            "07 00 04 00 09 00")
        expect_bytes(
            "forward label, string between the labels",
            "type tStr { integer = (b - a)/8; a: hex string[4]; "
            "b: integer; };\n"
            "resource tStr (1) { $\"01020304\", 7 };\n",
            "04 00 01 02 03 04 07 00")

        # 3. $$Countof as an expression, not only the adjacent single slot.
        expect_bytes(
            "$$Countof inside an expression (3 + count)",
            "type tCnt { integer = 3 + $$Countof(A); array A { integer; }; };\n"
            "resource tCnt (1) { { 5, 6 } };\n",
            "05 00 05 00 06 00")
        expect_bytes(
            "$$Countof counts an array that is not adjacent",
            "type tCnt { integer = $$Countof(A) * 2; integer; "
            "array A { integer; }; };\n"
            "resource tCnt (1) { 9, { 5, 6 } };\n",
            "04 00 09 00 05 00 06 00")
        expect_bytes(
            "the plain adjacent $$Countof form still works",
            "type tCnt { integer = $$Countof(A); array A { integer; }; };\n"
            "resource tCnt (1) { { 5, 6, 7 } };\n",
            "03 00 05 00 06 00 07 00")

        # 4. The rIcon shape: the size word is computed from labels around a
        #    string whose length is read back from that very word.  The data
        #    determines the layout; the expression is then a CHECK on it.
        icon = ("type tIcon { hex integer; image: integer = (mask-image)/8 - 6;"
                " integer; integer; hex string[$$Word(image)]; "
                "mask: hex string; };\n")
        expect_bytes(
            "length read back from a field computed from labels (rIcon)",
            icon + "resource tIcon (1) { 0, 2, 2, $\"AABBCCDD\", $\"1122\" };\n",
            "00 00 04 00 02 00 02 00 aa bb cc dd 11 22")

        # 5. Refusals name the cause.
        expect_refusal(
            "an identifier that is neither macro nor label of the type",
            "type tBad { integer = bogus + 1; };\n"
            "resource tBad (1) { };\n", "bogus", "Undefined identifier")
        expect_refusal(
            "a forward value that decides the LAYOUT cannot be satisfied",
            "type tBad { hex string[$$Word(later)]; later: integer; };\n"
            "resource tBad (1) { $\"0102\", 5 };\n", "later")
        expect_refusal(
            "$$optionalcount is named, not 'Undefined identifier'",
            "type tOpt { integer = 3+$$optionalcount(F); "
            "array F { integer; }; };\n"
            "resource tOpt (1) { { 5, 6 } };\n", "optionalcount", "optional")
        expect_refusal(
            "$$ArrayIndex is named",
            "type tIdx { integer = $$ArrayIndex(A); array A { integer; }; };\n"
            "resource tIdx (1) { { 5 } };\n", "ArrayIndex")
        # REZ-11: labels inside an array element are modelled per element.
        expect_bytes(
            "a label inside an array element, indexed by $$ArrayIndex",
            "type tElem { array A { s: integer; "
            "integer = (e[$$ArrayIndex(A)] - s[$$ArrayIndex(A)])/8; "
            "e: integer; }; };\n"
            "resource tElem (1) { { 1, 2 } };\n", "01 00 04 00 02 00")
        expect_refusal(
            "a read past the end of the resource is an error, not a zero",
            "type tEnd { integer = $$Word(e); integer; e: };\n"
            "resource tEnd (1) { 1 };\n", "past the end")

        # 6. The real thing: TypesIIGS.r itself, and a resource of rCursor / rIcon.
        if os.path.isdir(APW):
            cur = ('#include "TypesIIGS.r"\n'
                   'resource rCursor (1) { $0002, $0001, $"AABBCCDD", '
                   '$"11223344", $0000, $0001, $0002 };\n')
            expect_bytes(
                "TypesIIGS.r parses; rCursor 2x1 -> 4-byte image and mask",
                cur,
                "02 00 01 00 aa bb cc dd 11 22 33 44 00 00 01 00 02 00 "
                "00 00 00 00 00 00 00 00", incl=(APW,))
            expect_bytes(
                "TypesIIGS.r rIcon: computed size word",
                '#include "TypesIIGS.r"\n'
                'resource rIcon (1) { 0, 2, 2, $"AABBCCDD", $"1122" };\n',
                "00 00 04 00 02 00 02 00 aa bb cc dd 11 22", incl=(APW,))
        else:
            print("  SKIP  TypesIIGS.r not present at %s" % APW)

    if failures:
        print("\nFAILED %d: %s" % (len(failures), "; ".join(failures)))
        return 1
    print("\nAll layout-dependent expression checks passed.")
    return 0


if __name__ == "__main__":
    sys.exit(main())