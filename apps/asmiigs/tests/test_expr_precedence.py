#!/usr/bin/env python3
"""The asmiigs expression dialect is pinned, not merely described.  Ledger DOC-05.

Precedence, the `<`/`>`/`^` prefixes, `**` as bitwise AND, the dotted `.AND.`
family versus the bare word forms and the `&FUNCTION` set are **dialect
decisions**.  Until 2026-08-29 they existed only in code comments -- two of which
stated the opposite of the code -- and in no test at all.  A comment cannot fail,
so nothing stopped a refactor from quietly changing any of them.

The level that matters most is `parse_bitwise`: asmiigs collapses `&`, `|`, `^`,
`<<` and `>>` into ONE left-to-right level where C has four.  The trap is that the
divergence is not uniform.  Five of the twelve mixed expressions below agree with
C *by coincidence*, so a reader cannot learn "this dialect differs" and apply it
as a rule -- which is exactly why the agreeing cases are asserted here too.  If a
future change made the dialect C-shaped, only the diverging rows would move, and a
test carrying only those would report "fixed" for what is actually a silent
breaking change to every existing source.
"""
from __future__ import annotations

import os
import re
import subprocess
import sys
import tempfile

ASM = os.environ.get("ASMIIGS_BIN")

# (expression, expected asmiigs value, expected C value)
# Divergent rows are the ones where the two columns differ.
CASES = [
    ("1|2&4",       0x0000, 1),        # C: & binds tighter
    ("4|1<<2",      0x0014, 4),        # C: << binds tighter than |
    ("1&3<<1",      0x0002, 0),        # C: 1 & (3<<1) = 0
    ("6|3^5",       0x0002, 6),        # C: 6 | (3^5) = 6
    ("1^2&3",       0x0003, 3),        # agrees with C by coincidence
    ("4|2^1",       0x0007, 7),        # agrees
    ("8>>1&3",      0x0000, 0),        # agrees
    ("1&2|4",       0x0004, 4),        # agrees
    ("5&3^1",       0x0000, 0),        # agrees
    ("1<<2+3",      0x0020, 32),       # agrees: + binds tighter than << in BOTH
    ("8>>1+1",      0x0002, 2),        # agrees, same reason
    ("6**3",        0x0002, None),     # ORCA `**` is bitwise AND, not power
]

# Prefix operators are VALUE operators (ledger ASM-22): low / high / bank byte.
PREFIX = [("<$1234", 0x0034), (">$1234", 0x0012), ("^$123456", 0x0012)]

# The dotted operators boolean-NORMALISE their operands; the bare `&` does not.
DOTTED = [("5 .AND. 2", 1), ("5&2", 0), ("0 .OR. 4", 1), ("2 .EOR. 3", 0)]


def emit(asm, exprs):
    """Assemble `DC.W <expr>` for each and return the 16-bit values, in order."""
    with tempfile.TemporaryDirectory() as td:
        s = os.path.join(td, "p.s")
        lst = os.path.join(td, "p.lst")
        with open(s, "w", encoding="ascii") as fh:
            fh.write("         ORG $0800\n")
            for e in exprs:
                fh.write("         DC.W %s\n" % e)
            fh.write("         END\n")
        r = subprocess.run([asm, s, "-o", os.path.join(td, "p.omf"), "-l", lst],
                           capture_output=True, text=True, timeout=120)
        if r.returncode != 0:
            return None, (r.stdout + r.stderr)
        text = open(lst, "r", encoding="utf-8", errors="replace").read()
        vals = {}
        for row in text.splitlines():
            m = re.match(r"\s*(\d+)\s+[0-9A-F]{6}\s+([0-9A-F]{2}) ([0-9A-F]{2})\s+DC\.W",
                         row)
            if m:
                # source line 2 is the first expression
                vals[int(m.group(1)) - 2] = int(m.group(3), 16) * 256 + int(m.group(2), 16)
        return vals, ""


def main() -> int:
    if not ASM or not os.path.exists(ASM):
        print("SKIP: ASMIIGS_BIN not set or missing")
        return 77

    failures = []

    def check(label, ok, detail=""):
        print("  %s  %s%s" % ("PASS" if ok else "FAIL", label,
                              ("   " + str(detail)) if detail else ""))
        if not ok:
            failures.append(label)

    vals, err = emit(ASM, [c[0] for c in CASES])
    check("the precedence corpus assembles", vals is not None, err[:200])
    if vals is None:
        return 1

    diverge = agree = 0
    for i, (expr, want, cval) in enumerate(CASES):
        got = vals.get(i)
        check("%-10s = $%04X" % (expr, want), got == want,
              "got $%04X" % got if got is not None else "no value emitted")
        if cval is not None:
            if cval != want:
                diverge += 1
            else:
                agree += 1

    # Both halves must be represented, or the "partial agreement is the trap"
    # property this test exists to pin is not actually being tested.
    check("the corpus contains diverging cases", diverge >= 4, "%d" % diverge)
    check("the corpus contains agreeing cases", agree >= 5, "%d" % agree)

    vals, err = emit(ASM, [p[0] for p in PREFIX])
    check("the prefix corpus assembles", vals is not None, err[:200])
    if vals is not None:
        for i, (expr, want) in enumerate(PREFIX):
            check("prefix %-10s = $%04X" % (expr, want), vals.get(i) == want,
                  "got %s" % vals.get(i))

    vals, err = emit(ASM, [d[0] for d in DOTTED])
    check("the dotted corpus assembles", vals is not None, err[:200])
    if vals is not None:
        for i, (expr, want) in enumerate(DOTTED):
            check("dotted %-12s = %d" % (expr, want), vals.get(i) == want,
                  "got %s" % vals.get(i))

    print()
    if failures:
        print("FAIL: expr_precedence - %d assertion(s): %s"
              % (len(failures), failures[:6]))
        return 1
    print("PASS: expr_precedence - the dialect matches its specification")
    return 0


if __name__ == "__main__":
    sys.exit(main())
