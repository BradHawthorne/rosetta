#!/usr/bin/env python3
"""ORCA's `//` modulo and the mac_roman relational glyphs.  Ledger ASM-35/37.

Apple's 6.0.1 sources are classic-Mac text and use ORCA/M's native spellings:

    IF DummyPC<B3>$FE THEN                       (StdFile/GlobalEqu.aii:165)
      AERROR 'WARNING...Direct page is or is getting TOO LARGE'
    if (((parms_end-parms_start)//2)<>0) then    (Drivers/UniDisk3.5:1758)
      aerror 'Uneven # of bytes in SmartPort parameter lists'

`<B3>` is a real greater-or-equal sign, `<B2>` less-or-equal, `<AD>` not-equal.
The evaluator knew none of them and simply STOPPED at the byte, leaving the
right-hand side unconsumed -- so `DummyPC >= $FE` degenerated to `DummyPC`,
true for any non-empty direct page, and Apple's own guard fired on every build
of sf.asm and sfmain.asm.  `//` was read as a single `/`, so the SmartPort guard
compared a QUOTIENT against zero instead of a remainder.

Both are the same failure shape and it is the dangerous one: an assertion whose
operator was dropped is an assertion that is not being made.  The quiet cases
here matter as much as the loud ones -- a build that answered "always true"
would satisfy a test that only checked the true direction.
"""
from __future__ import annotations

import io
import os
import re
import subprocess
import sys
import tempfile

ASM = os.environ.get("ASMIIGS_BIN")

LE = "\xb2"     # mac_roman less-or-equal
GE = "\xb3"     # mac_roman greater-or-equal
NE = "\xad"     # mac_roman not-equal

# name -> (expression, expected value)
CASES = [
    ("mod_odd",      "7//2",                 1),
    ("mod_even",     "8//2",                 0),
    ("mod_guard",    "((8-2)//2)<>0",        0),
    ("mod_guard_hit", "((9-2)//2)<>0",       1),
    ("mod_neg",      "(0-7)//2",             -1 & 0xFFFF),
    ("div_still",    "8/2",                  4),
    ("ge_true",      "$FE" + GE + "$FE",     1),
    ("ge_false",     "$FD" + GE + "$FE",     0),
    ("le_true",      "$100" + LE + "$200",   1),
    ("le_false",     "$300" + LE + "$200",   0),
    ("ne_true",      "$12" + NE + "$34",     1),
    ("ne_false",     "$12" + NE + "$12",     0),
    # UTF-8 spellings of the same glyphs, for a source re-saved by a modern editor
    ("ge_utf8",      "$FE≥$FE",         1),
    ("le_utf8_f",    "$300≤$200",       0),
    ("ne_utf8",      "$12≠$12",         0),
]


def build(encoding):
    lines = ["         MACHINE 65816", "         LONGA ON", "         START"]
    names = []
    for i, (name, expr, _want) in enumerate(CASES):
        if encoding == "latin-1" and ("≥" in expr or "≤" in expr
                                      or "≠" in expr):
            continue
        if encoding == "utf-8" and any(c in expr for c in (LE, GE, NE)):
            continue
        names.append((name, i))
        lines.append("         DC.W %s" % expr)
    lines += ["         END", ""]
    return "\n".join(lines), names


def main() -> int:
    if not ASM or not os.path.exists(ASM):
        print("SKIP: ASMIIGS_BIN not set or missing")
        return 77

    failures = []

    def ascii_safe(text):
        # stdout here is often cp1252; the whole point of these cases is that
        # they carry non-ASCII glyphs, so escape rather than crash on them.
        return str(text).encode("ascii", "backslashreplace").decode("ascii")

    def check(label, ok, detail=""):
        print("  %s  %s%s" % ("PASS" if ok else "FAIL", ascii_safe(label),
                              ("   " + ascii_safe(detail)) if detail else ""))
        if not ok:
            failures.append(ascii_safe(label))

    with tempfile.TemporaryDirectory() as td:
        for enc in ("latin-1", "utf-8"):
            src, names = build(enc)
            s = os.path.join(td, "ops_%s.s" % enc)
            with io.open(s, "w", encoding=enc, newline="\n") as fh:
                fh.write(src)
            lst = os.path.join(td, "ops_%s.lst" % enc)
            r = subprocess.run([ASM, s, "-o", os.path.join(td, "ops.omf"),
                                "-l", lst], capture_output=True, text=True,
                               timeout=120)
            out = r.stdout + r.stderr
            check("[%s] assembles" % enc, r.returncode == 0,
                  "rc=%d %s" % (r.returncode, out[:160]))
            listing = io.open(lst, encoding="utf-8", errors="replace").read()
            emitted = []
            for row in listing.splitlines():
                m = re.match(r"\s*\d+\s+[0-9A-F]{6}\s+([0-9A-F]{2}) ([0-9A-F]{2})\s+DC\.W",
                             row, re.I)
                if m:
                    emitted.append(int(m.group(2), 16) * 256 + int(m.group(1), 16))
            check("[%s] every DC.W emitted" % enc, len(emitted) == len(names),
                  "%d of %d" % (len(emitted), len(names)))
            for (name, idx), got in zip(names, emitted):
                want = CASES[idx][2]
                check("[%s] %s == %d" % (enc, name, want), got == want,
                      "got %d (%s)" % (got, CASES[idx][1]))

    print()
    if failures:
        print("FAIL: orca_operators - %d assertion(s): %s"
              % (len(failures), failures[:6]))
        return 1
    print("PASS: orca_operators - // is modulo and the mac_roman relations resolve")
    return 0


if __name__ == "__main__":
    sys.exit(main())
