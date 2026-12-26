#!/usr/bin/env python3
"""`#if EXPR` conditionals in reziigs (missing-library audit, 2026-10-25).

APW's own `TypesIIGS.r` (Apple, 1992) opens with

    #if !defined(_mybase_)
        #if DeRezIIGS==1
            #define _mybase_ hex
        #else
            #define _mybase_
        #endif
    #endif

and guards three array terminators with `#if RezIIGS == 1`.  The lexer treated
every `#if EXPR` as TRUE ("its body is compiled, as before"), so the nested
`#if DeRezIIGS==1` took its THEN arm, the parser met `#define _mybase_ hex` in
live text and stopped with "Undefined identifier 'hex'" -- every one of the 37
Rez sources in the GS/OS 6.0.1 tree that includes TypesIIGS.r failed on a file
that exists and is correct.  The lexer now evaluates the expression: integer
literals ($hex, 0xhex, decimal), `defined(X)` / `defined X`, names (value of a
numeric `#define`, 0 when undefined or non-numeric; `RezIIGS` is 1 and
`DeRezIIGS` is 0, as under APW Rez), `! - ( )`, `== != < > <= >= && ||`.

Every case has its opposite beside it: taken AND not taken, `#define` in the
dead arm must not run (that is the failing pattern), nesting inside a dead arm.
"""
from __future__ import annotations

import os
import re
import subprocess
import sys
import tempfile

REZ = os.environ.get("REZIIGS_BIN")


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
                fh.write(src)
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
            return 'resource rVersion (%d) { $"%02X" };\n' % (n, n)

        def arms(cond, pre=""):
            return (pre + res(1) + "#if " + cond + "\n" + res(2) +
                    "#else\n" + res(3) + "#endif\n" + res(4))

        for label, src, want in [
            ("#if 1 -> then", arms("1"), [1, 2, 4]),
            ("#if 0 -> else", arms("0"), [1, 3, 4]),
            ("undefined name is 0", arms("NOPE"), [1, 3, 4]),
            ("DeRezIIGS==1 is false under Rez", arms("DeRezIIGS==1"), [1, 3, 4]),
            ("RezIIGS == 1 is true under Rez", arms("RezIIGS == 1"), [1, 2, 4]),
            ("numeric #define compared", arms("N == 2", "#define N 2\n"), [1, 2, 4]),
            ("numeric #define compared, false", arms("N == 3", "#define N 2\n"), [1, 3, 4]),
            ("relational", arms("N > 1 && N <= 2", "#define N 2\n"), [1, 2, 4]),
            ("hex literal", arms("N == $10", "#define N 16\n"), [1, 2, 4]),
            ("0x literal", arms("N == 0x10", "#define N $10\n"), [1, 2, 4]),
            ("!defined(X), X undefined", arms("!defined(X)"), [1, 2, 4]),
            ("!defined(X), X defined", arms("!defined(X)", "#define X\n"), [1, 3, 4]),
            ("defined X (no parens)", arms("defined X", "#define X 1\n"), [1, 2, 4]),
            ("|| and parentheses", arms("(0 || defined(X)) && !0", "#define X\n"), [1, 2, 4]),
            ("!= operator", arms("N != 2", "#define N 2\n"), [1, 3, 4]),
            ("unary minus", arms("-1 < 0"), [1, 2, 4]),
        ]:
            r, blob = compile_r(src)
            check("%s -> ids %s" % (label, want),
                  r.returncode == 0 and ids(blob) == want,
                  "rc=%d ids=%s %s" % (r.returncode, ids(blob),
                                       (r.stdout + r.stderr).strip()[-80:]))

        # The TypesIIGS.r prologue, verbatim in structure.
        PRO = ("#if !defined(_mybase_)\n\t#if DeRezIIGS==1\n\t\t#define _mybase_ hex\n"
               "\t#else\n\t\t#define _mybase_\n\t#endif\n#endif\n")
        r, blob = compile_r(PRO + res(1) + res(2))
        check("TypesIIGS.r prologue compiles; dead `#define _mybase_ hex` is not run",
              r.returncode == 0 and ids(blob) == [1, 2],
              "rc=%d %s" % (r.returncode, (r.stdout + r.stderr).strip()[-80:]))
        # ...and with the guard name pre-defined the whole block is skipped.
        r, blob = compile_r("#define _mybase_\n" + PRO + res(1))
        check("prologue skipped when _mybase_ is already defined",
              r.returncode == 0 and ids(blob) == [1],
              "rc=%d" % r.returncode)
        # The dead arm's `#define` must really not take effect.
        r, blob = compile_r("#if 0\n#define K 1\n#endif\n" + arms("defined(K)"))
        check("a #define in a dead arm does not define the name",
              r.returncode == 0 and ids(blob) == [1, 3, 4],
              "rc=%d ids=%s" % (r.returncode, ids(blob)))
        # Nested #if inside a dead arm stays dead through its own #else.
        src = (res(1) + "#if 0\n#if 1\n" + res(2) + "#else\n" + res(3) +
               "#endif\n" + res(5) + "#else\n" + res(6) + "#endif\n" + res(7))
        r, blob = compile_r(src)
        check("nested #if inside a dead arm is skipped whole -> ids [1, 6, 7]",
              r.returncode == 0 and ids(blob) == [1, 6, 7],
              "rc=%d ids=%s" % (r.returncode, ids(blob)))

    print()
    if failures:
        print("FAIL: rez_if_expr - %d assertion(s): %s" % (len(failures), failures[:6]))
        return 1
    print("PASS: rez_if_expr - #if EXPR is evaluated")
    return 0


if __name__ == "__main__":
    sys.exit(main())