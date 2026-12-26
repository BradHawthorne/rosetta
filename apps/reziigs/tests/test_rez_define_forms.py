#!/usr/bin/env python3
"""`#define` body forms reziigs must not mis-read (missing-library audit, 2026-10-25).

APW's TypesIIGS.r (Apple, 1992) uses three `#define` shapes the parser read
as numeric expressions:

* an EMPTY body (`#define _mybase_`) -- the parser took the NEXT LINE's first
  token as the body, so when that token was `#define` or a `#`-line it failed
  with "Malformed numeric literal";
* a type-keyword alias (`#define word integer`) -- `integer` is not a macro,
  so it stopped with "Undefined identifier 'integer'";
* numeric bodies, which must keep working.

Plus the defect under all three: ANY `#define` (or `#include`) inside an
INCLUDED file failed with "Malformed numeric literal at line N".  The lexer
hands the parser a stray `#` as TOK_ERROR before `define`; the file-scope loop
knows to ignore it (see the comment in rez_parse), the include loop did not.
No include that defines a name could ever compile -- which is every real Rez
header, TypesIIGS.r among them.

The refusal that protects real data stays: a name defined as an unknown
identifier and then USED as a number is still an error, not a silent 0.
"""
from __future__ import annotations

import os
import re
import subprocess
import sys
import tempfile

REZ = os.environ.get("REZIIGS_BIN")
# A IIGS resource type is a number (ledger REZ-04): the fixtures' type names
# are #defined, as Types.rez defines Apple's.
TYPE_DEFS = "#define rT $8100\n#define rTw $8101\n"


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
        def compile_r(src, name="t"):
            p = os.path.join(td, name + ".r")
            out = os.path.join(td, name + ".res")
            if os.path.exists(out):
                os.remove(out)
            with open(p, "w", encoding="ascii", newline="\n") as fh:
                fh.write(TYPE_DEFS + src)
            r = subprocess.run([REZ, "-v", p, "-o", out], capture_output=True,
                               text=True, timeout=120, cwd=td)
            blob = b""
            if os.path.exists(out):
                with open(out, "rb") as fh:
                    blob = fh.read()
            return r, blob

        def ids(blob):
            got, i = [], 0
            while True:
                j = blob.find(b"\x29\x80", i)
                if j < 0 or j + 4 > len(blob):
                    break
                got.append(blob[j + 2] | (blob[j + 3] << 8))
                i = j + 2
            return sorted(set(got))

        def res(n):
            return 'resource rVersion (%s) { $"%02X" };\n' % (n, 0x11)

        r, b = compile_r("#define EMPTY\n#define K 7\n" + res("K"))
        check("empty #define followed by a #define line",
              r.returncode == 0 and ids(b) == [7],
              "rc=%d ids=%s %s" % (r.returncode, ids(b), (r.stdout + r.stderr).strip()[-70:]))
        r, b = compile_r("#define EMPTY\n/* comment */\n#define K 9\n" + res("K"))
        check("empty #define, comment, then #define",
              r.returncode == 0 and ids(b) == [9], "rc=%d" % r.returncode)
        r, b = compile_r("#define K 3\n#define EMPTY\n" + res("K"))
        check("empty #define before a resource (keyword token)",
              r.returncode == 0 and ids(b) == [3], "rc=%d" % r.returncode)

        # #define / #include inside an INCLUDED file
        def write(name, text):
            with open(os.path.join(td, name), "w", encoding="ascii", newline="\n") as fh:
                fh.write(text)
        write("inc_def.r", "#define K 7\n#define EMPTY\n")
        r, b = compile_r('#include "inc_def.r"\n' + res("K"), "m1")
        check("#define inside an included file reaches the includer",
              r.returncode == 0 and ids(b) == [7],
              "rc=%d ids=%s %s" % (r.returncode, ids(b), (r.stdout + r.stderr).strip()[-70:]))
        write("inc_outer.r", '#include "inc_def.r"\n#define L K + 1\n')
        r, b = compile_r('#include "inc_outer.r"\n' + res("L"), "m2")
        check("nested #include + #define through two levels (L = K + 1 = 8)",
              r.returncode == 0 and ids(b) == [8],
              "rc=%d ids=%s %s" % (r.returncode, ids(b), (r.stdout + r.stderr).strip()[-70:]))
        write("inc_res.r", "#define M 5\n" + res("M"))
        r, b = compile_r('include "inc_res.r";\n' + res(6), "m3")
        check("included file with #define AND a resource emits both",
              r.returncode == 0 and ids(b) == [5, 6], "rc=%d ids=%s" % (r.returncode, ids(b)))
        write("inc_bad.r", 'type rT { integer; };\nresource rT (1) { 0x };\n')
        r, b = compile_r('#include "inc_bad.r"\n', "m4")
        check("a malformed literal inside an include is STILL rejected",
              r.returncode != 0, "rc=%d" % r.returncode)

        # type-keyword alias, used by a template
        src = ("#define word integer\n"
               "type rTw {\n  word;\n  word;\n};\n"
               "resource rTw (5) { 1, 2 };\n")
        r, b = compile_r(src)
        check("`#define word integer` then a template using `word`",
              r.returncode == 0 and bytes([1, 0, 2, 0]) in b,
              "rc=%d %s" % (r.returncode, (r.stdout + r.stderr).strip()[-70:]))

        # enum-list body with line continuations (TypesIIGS.r `#define Region`)
        r, b = compile_r("#define Region verUS, verFrance, verBritain,\t\\\n"
                         "\t\tverItaly = 6, verSpain,\t\\\n"
                         "\t\tverDenmark\n" + res(2), "enum")
        check("enum-list #define with `\\` continuations is skipped whole",
              r.returncode == 0 and ids(b) == [2],
              "rc=%d ids=%s %s" % (r.returncode, ids(b), (r.stdout + r.stderr).strip()[-70:]))
        r, b = compile_r("#define Region verUS, verFrance\n" + res("Region"), "enum2")
        check("...but using that list-valued name as a number is still an error",
              r.returncode != 0, "rc=%d" % r.returncode)
        r, b = compile_r("#define K 4 + 1 \\\n + 2\n" + res("K"), "cont")
        check("numeric body with a `\\` continuation is not mistaken for a new line",
              r.returncode == 0 and ids(b) == [7],
              "rc=%d ids=%s %s" % (r.returncode, ids(b), (r.stdout + r.stderr).strip()[-70:]))

        # numeric defines still resolve
        r, b = compile_r("#define A 2\n#define B A + 1\n" + res("B"))
        check("numeric define chain still resolves (B = A + 1 = 3)",
              r.returncode == 0 and ids(b) == [3], "rc=%d ids=%s" % (r.returncode, ids(b)))

        # the refusal stays: a non-numeric define USED as a number is an error
        r, b = compile_r("#define Q mystery\n" + res("Q"))
        check("name defined as an unknown identifier, then used as a number -> error",
              r.returncode != 0, "rc=%d" % r.returncode)
        check("  ...and it says the identifier is undefined",
              "Undefined identifier" in (r.stdout + r.stderr),
              (r.stdout + r.stderr).strip()[-80:])

    print()
    if failures:
        print("FAIL: rez_define_forms - %d assertion(s): %s" % (len(failures), failures[:6]))
        return 1
    print("PASS: rez_define_forms - empty, alias and numeric #define bodies")
    return 0


if __name__ == "__main__":
    sys.exit(main())