#!/usr/bin/env python3
"""The counted repeat block assembles its body N times.  Ledger ASM-24.

`REPT`/`TIMES` were present in `directives.c`'s dispatch table and **rejected by
`parser.c`'s whitelist**, `ENDREP` likewise, and `REPEAT` parsed without
repeating.  So

        REPT    3
        nop
        ENDR

emitted ONE `nop`, and the diagnostics named the wrong construct entirely --
`Unknown instruction or macro: REPT. Did you mean 'REP'?` followed by
`ENDR without matching RECORD`.  A reader would conclude the source was wrong
about `REPT`, not that the assembler had a table entry it refused to reach.

`asmiigs_directive_parity` blessed all of this through
`tests/directive_parity_baseline.txt`, which is the shape the ledger objects to:
a baseline reads as "known and accepted" when it means "never tried".

A repeat is a WHILE whose condition is a countdown, so the implementation reuses
that machinery -- collect the body, replay it N times.  The interesting cases
are the boundaries, and they are what this asserts:

  * `REPT 0` is a legal repeat that assembles nothing.  It is NOT an error, and
    the frame must still be closeable -- which is why the frame carries
    `is_repeat` and not merely a count.
  * `ENDR` closes a RECORD *or* a repeat.  The innermost open construct wins,
    as in ORCA, so a record's `ENDR` must be untouched.  That is asserted
    directly, because widening `ENDR` is exactly how this change could break
    every RECORD in the corpus.
  * An unresolvable count is an error, not a zero-iteration loop.  The count
    decides how many times the body is assembled; guessing zero would delete
    code silently, which is the failure mode this whole ledger is about.
"""
from __future__ import annotations

import os
import re
import subprocess
import sys
import tempfile

ASM = os.environ.get("ASMIIGS_BIN")

T = "\t"


def program(body):
    return "\n".join([T + T + "MACHINE 65816", T + T + "START"] + body +
                     [T + T + "END", ""])


# name -> (body, expected address of the trailing marker, expected rc)
CASES = {
    # REPT/ENDR: the ORCA spelling that was rejected outright.
    "rept_endr": ([T + T + "REPT" + T + "3", T + T + "nop", T + T + "ENDR",
                   T + T + "dc.b $AA"], "000003", 0),
    # REPEAT/ENDREP: parsed, but did not repeat.
    "repeat_endrep": ([T + T + "REPEAT" + T + "3", T + T + "nop",
                       T + T + "ENDREP", T + T + "dc.b $AA"], "000003", 0),
    # TIMES: in the table, rejected by the whitelist.
    "times": ([T + T + "TIMES" + T + "5", T + T + "nop", T + T + "ENDREP",
               T + T + "dc.b $AA"], "000005", 0),
    # Nested: 2 x 3.
    "nested": ([T + T + "REPT" + T + "2", T + T + "REPT" + T + "3",
                T + T + "nop", T + T + "ENDR", T + T + "ENDR",
                T + T + "dc.b $AA"], "000006", 0),
    # A count that is an expression, not a literal.
    "expression": (["N" + T + "equ" + T + "4", T + T + "REPT" + T + "N-1",
                    T + T + "nop", T + T + "ENDR", T + T + "dc.b $AA"],
                   "000003", 0),
    # Zero repetitions: legal, assembles nothing, still closes.
    "zero": ([T + T + "REPT" + T + "0", T + T + "nop", T + T + "ENDR",
              T + T + "dc.b $AA"], "000000", 0),
    # A RECORD's ENDR is untouched -- the guard against breaking every record.
    "record_endr": (["Rec" + T + "record 0", "m1" + T + "ds 2",
                     "m2" + T + "ds 4", T + T + "endr",
                     T + T + "dc.w Rec.m2", T + T + "dc.b $AA"],
                    "000002", 0),
    # An unresolvable count deletes code if it is guessed at.  Refuse.
    "unresolved": ([T + T + "REPT" + T + "NoSuchSymbol", T + T + "nop",
                    T + T + "ENDR", T + T + "dc.b $AA"], None, 1),
}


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
        for name, (body, want_addr, want_rc) in CASES.items():
            s = os.path.join(td, name + ".s")
            with open(s, "w", encoding="ascii", newline="\n") as fh:
                fh.write(program(body))
            lst = os.path.join(td, name + ".lst")
            r = subprocess.run([ASM, s, "-o", os.path.join(td, name + ".omf"),
                                "-l", lst], capture_output=True, text=True,
                               timeout=120)
            check("%s: rc=%d" % (name, want_rc), r.returncode == want_rc,
                  "got rc=%d %s" % (r.returncode,
                                    (r.stdout + r.stderr).strip()[:110]))
            if want_addr is None:
                continue
            try:
                listing = open(lst, encoding="utf-8", errors="replace").read()
            except OSError:
                listing = ""
            marker = [l for l in listing.splitlines()
                      if "dc.b $AA" in l
                      and re.match(r"\s*\d+\s+[0-9A-F]{6}\s", l)]
            addr = (re.match(r"\s*\d+\s+([0-9A-F]{6})", marker[-1]).group(1)
                    if marker else None)
            check("%s: body assembled %s times" %
                  (name, {"000000": "0", "000003": "3", "000005": "5",
                          "000006": "6", "000002": "n/a"}[want_addr]),
                  addr == want_addr, "marker at %s, wanted %s" % (addr, want_addr))

    print()
    if failures:
        print("FAIL: repeat_block - %d assertion(s): %s"
              % (len(failures), failures[:6]))
        return 1
    print("PASS: repeat_block - REPT/REPEAT/TIMES assemble the body N times")
    return 0


if __name__ == "__main__":
    sys.exit(main())
