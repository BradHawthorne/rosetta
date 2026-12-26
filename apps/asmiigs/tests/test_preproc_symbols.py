#!/usr/bin/env python3
"""The macro preprocessor resolves bare assembler symbols.  Ledger ASM-28.

`FillTo`'s body ends in

        &expr   SETC  &CONCAT('(',&Addr,')','-',&Here)
        &PCadrs SETA  &EVAL(&expr)
        DCB.B   &PCadrs,&val

so when the argument is a symbol expression -- `FillTo A35DRIVER+A35LGTH`, the
AD3.5 driver's "fill allotted space" -- `&EVAL` is handed the string
`(A35DRIVER+A35LGTH)-<here>`.

`parse_atom` handled `*`, `(`, `C:`, `&name`, `$hex` and decimals, and
everything else fell to a bare `return 0` **that did not consume the
characters**, so the caller stopped at the first letter and the rest of the
expression was discarded.  `FillTo` therefore computed a fill of zero and
emitted nothing.

A LITERAL argument (`FillTo $C796`) always worked, which is why the macro
looked correct on `Port7.aii` -- the one module with an Apple-built reference --
and why `FILLTO` sat pinned to the built-in for so long.

The assertions come in pairs, because "make the symbol case work" is
satisfiable by breaking the literal case beside it:

  * a symbol expression and a literal expression must give the SAME answer for
    the same value.
  * an unresolved name must still yield 0 -- but the rest of the expression
    must survive, which is the half that failed before: not consuming the
    identifier truncated everything after it.
  * `~` and `.` are ORCA identifier characters (`Rel~Org`, `Bnk~Org` in the
    firmware's own macros), so a name containing them must resolve too.
"""
from __future__ import annotations

import os
import re
import subprocess
import sys
import tempfile

ASM = os.environ.get("ASMIIGS_BIN")

T = chr(9)
NL = chr(10)

PROLOGUE = [
    T + T + "MACHINE 65816",
    T + T + "MACRO",
    T + T + "SHOW" + T + "&Addr",
    T + T + "LCLA" + T + "&n",
    T + T + "LCLC" + T + "&e",
    "&e" + T + T + "SETC" + T + "&CONCAT('(',&Addr,')','-','4')",
    "&n" + T + T + "SETA" + T + "&EVAL(&e)",
    T + T + "DC.W" + T + "&n",
    T + T + "MEND",
    T + T + "START",
    "BASE" + T + T + "equ" + T + "$100",
    "LEN" + T + T + "equ" + T + "$20",
    "Rel~Org" + T + "equ" + T + "$40",
]

# label -> (macro argument, expected DC.W value)
CASES = [
    ("a literal still works",              "$124",          0x120),
    ("a symbol resolves",                  "BASE",          0x0FC),
    ("a symbol expression resolves",       "BASE+LEN",      0x11C),
    ("a `~` name resolves",                "Rel~Org",       0x03C),
    ("symbols mix with literals",          "BASE+$10",      0x10C),
    # The unresolved case: 0 for the name, but the `+$30` after it must NOT be
    # dropped -- that is the half the missing consume broke.
    ("an unknown name is 0 and the rest survives", "NoSuchSym+$30", 0x02C),
]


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

    with tempfile.TemporaryDirectory() as td:
        src = os.path.join(td, "p.s")
        lst = os.path.join(td, "p.lst")
        body = PROLOGUE + [T + T + "SHOW" + T + a for _, a, _ in CASES] + \
               [T + T + "END", ""]
        with open(src, "w", encoding="ascii", newline=NL) as fh:
            fh.write(NL.join(body))
        r = subprocess.run([ASM, src, "-o", os.path.join(td, "p.omf"),
                            "-l", lst], capture_output=True, text=True,
                           timeout=120)
        check("the fixture assembles", r.returncode == 0,
              "rc=%d %s" % (r.returncode, (r.stdout + r.stderr).strip()[:110]))
        try:
            listing = open(lst, encoding="utf-8", errors="replace").read()
        except OSError:
            listing = ""

        got = []
        for ln in listing.splitlines():
            m = re.match(r"\s*\d+\s+[0-9A-F]{6}\s+([0-9A-F]{2}) ([0-9A-F]{2})"
                         r"\s+DC\.W", ln)
            if m:
                got.append(int(m.group(2) + m.group(1), 16))
        # The listing carries the settle walk as well as pass 2; take the last
        # run of len(CASES) values.
        got = got[-len(CASES):]
        check("all %d expansions emitted a word" % len(CASES),
              len(got) == len(CASES), "got %d" % len(got))
        if len(got) == len(CASES):
            for (label, arg, want), have in zip(CASES, got):
                check("%s (`%s`)" % (label, arg), have == want,
                      "got $%03X, wanted $%03X" % (have, want))

    print()
    if failures:
        print("FAIL: preproc_symbols - %d assertion(s): %s"
              % (len(failures), failures[:6]))
        return 1
    print("PASS: preproc_symbols - bare symbols resolve in &EVAL, literals are "
          "unchanged, and an unknown name no longer truncates the expression")
    return 0


if __name__ == "__main__":
    sys.exit(main())
