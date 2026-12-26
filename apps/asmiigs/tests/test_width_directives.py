#!/usr/bin/env python3
"""SHORTA/SHORTI/M8/M16/X8/X16 actually change the operand width.  Ledger ASM-24.

`SHORTA` and `SHORTI` had rows in the dispatch table pointing at `DIR_LONGA_OFF`
and `DIR_LONGI_OFF`, whose ONLY implementations lived in `dir_disabled.c` -- a
file whose entire contents sit inside `#if 0` and are not compiled.  The routing
switch in `directives.c` did not list those ids either, so they fell through to
the default arm.  The result:

        SHORTA
        lda #1          ; assembled A9 01 00 -- three bytes, 16-bit form

every other 65816 assembler emits two, and asmiigs exited 0.  ORCA's own
spellings `M8`/`M16`/`X8`/`X16` were worse off still: whitelisted in `parser.c`
with no dispatch row at all, so they reported `Unknown directive`.

This is the assertion the reachability test cannot make.  `asmiigs_directive_
reachable` proves a name is not reported as unknown; a directive that reaches a
handler and does nothing passes that and fails this.  Width is checked by the
only thing that settles it -- the emitted byte count.

`LONGA ON`/`LONGA OFF` are included as the control: they always worked, so if
they were to break, the failure would be in the shared `cpu_state_set_*` path
rather than in this fix.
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

# directive -> (instruction, expected operand bytes)
#   2 = 8-bit immediate (opcode + 1), 3 = 16-bit immediate (opcode + 2)
CASES = [
    ("LONGA ON",  "lda #1", 3, "control: always worked"),
    ("LONGA OFF", "lda #1", 2, "control: always worked"),
    ("LONGI ON",  "ldx #1", 3, "control: always worked"),
    ("LONGI OFF", "ldx #1", 2, "control: always worked"),
    ("SHORTA",    "lda #1", 2, "dispatched to an uncompiled handler"),
    ("SHORTI",    "ldx #1", 2, "dispatched to an uncompiled handler"),
    ("LONGA_ON",  "lda #1", 3, "dispatched to an uncompiled handler"),
    ("LONGA_OFF", "lda #1", 2, "dispatched to an uncompiled handler"),
    ("LONGI_ON",  "ldx #1", 3, "dispatched to an uncompiled handler"),
    ("LONGI_OFF", "ldx #1", 2, "dispatched to an uncompiled handler"),
    ("M16",       "lda #1", 3, "ORCA spelling, no dispatch row"),
    ("M8",        "lda #1", 2, "ORCA spelling, no dispatch row"),
    ("X16",       "ldx #1", 3, "ORCA spelling, no dispatch row"),
    ("X8",        "ldx #1", 2, "ORCA spelling, no dispatch row"),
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
        src = os.path.join(td, "w.s")
        lst = os.path.join(td, "w.lst")

        def widths(directive, insn):
            body = (T + T + "MACHINE 65816" + NL + T + T + "START" + NL +
                    T + T + "LONGA ON" + NL + T + T + "LONGI ON" + NL +
                    T + T + directive + NL + T + T + insn + NL +
                    T + T + "END" + NL)
            with open(src, "w", encoding="ascii", newline=NL) as fh:
                fh.write(body)
            r = subprocess.run([ASM, src, "-o", os.path.join(td, "w.omf"),
                                "-l", lst], capture_output=True, text=True,
                               timeout=60)
            try:
                listing = open(lst, encoding="utf-8", errors="replace").read()
            except OSError:
                listing = ""
            hits = [l for l in listing.splitlines()
                    if insn in l and re.match(r"\s*\d+\s+[0-9A-F]{6}\s", l)]
            if not hits:
                return r, None
            m = re.match(r"\s*\d+\s+[0-9A-F]{6}\s+((?:[0-9A-F]{2} )+)", hits[-1])
            return r, (len(m.group(1).split()) if m else None)

        for directive, insn, want, why in CASES:
            r, n = widths(directive, insn)
            check("%-10s then `%s` is %d bytes (%s)" % (directive, insn, want, why),
                  n == want and r.returncode == 0,
                  "got %s bytes, rc=%d %s" % (n, r.returncode,
                                              (r.stdout + r.stderr).strip()[:80]))

    print()
    if failures:
        print("FAIL: width_directives - %d assertion(s): %s"
              % (len(failures), failures[:6]))
        return 1
    print("PASS: width_directives - all %d width spellings change the operand "
          "size" % len(CASES))
    return 0


if __name__ == "__main__":
    sys.exit(main())
