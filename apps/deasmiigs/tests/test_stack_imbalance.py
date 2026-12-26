#!/usr/bin/env python3
"""Stack balance is analysed, reported and attributed correctly.  DSM-08/20/21.

Three defects in one code path, each of which hid the next.

**DSM-08 — the report was unreachable.**  `analyze_stack_balance` ended
`return analysis->is_balanced ? 0 : -1;`, conflating "the analysis failed" with
"the analysis succeeded and the answer is no".  Its caller cached and printed only
inside `if (... == 0)`, so `ctx->stack_analyses` held balanced functions ONLY; the
`!is_balanced` print, `output.c`'s `[IMBALANCED]` marker and `ai_assist.c`'s "no"
were all unreachable, and `tail_calls.c` reported failure for a successful
analysis whose answer was "unbalanced".

**DSM-20 — with the report reachable, it was inverted.**  The balance summed the
raw per-instruction hardware effects, which answers a different question.  A `JSR`
pushes a return address the *callee* pops, and the terminating `RTS` pops the one
this function's *caller* pushed; charging both to this function's balance made
`JSR JSR RTS` read "final balance -2, UNBALANCED" and `PHA PLA RTS` read
"final balance 2, UNBALANCED", while the genuinely leaking `PHA PHA RTS` read
BALANCED.  Exactly inverted, on all three.

**DSM-21 — the surviving annotation went to the wrong function.**
`func_info.end` is exclusive and every consumer treats it so, except
`find_containing_func`, which tested `addr <= end`.  Each function's range
therefore claimed the first byte of the next one, and since the search returns the
first match, a query for the entry of any function directly following another
returned the PREVIOUS function -- dropping every annotation gated on
`fi->entry == addr`.

The fixture is three functions, deliberately: one that only calls, one that
pushes and pulls, one that leaks.  Asserting the leak alone would pass against an
implementation that marks everything imbalanced -- the same error mirrored.  Two
adjacent functions are required for DSM-21 to be visible at all.
"""
from __future__ import annotations

import os
import re
import subprocess
import sys
import tempfile

DEASM = os.environ.get("DEASMIIGS_BIN")

# $0800 JSR $0808   -- calls the balanced function
# $0803 JSR $080B   -- calls the leaking one
# $0806 RTS         -- calls only: balanced (DSM-20 read this as -2)
# $0807 NOP         (pad)
# $0808 PHA PLA RTS -- balanced   (DSM-20 read this as +2)
# $080B PHA PHA RTS -- UNBALANCED (DSM-20 read this as 0), and starts exactly
#                      where $0808's function ends, which is what exposes DSM-21
IMAGE = bytes([
    0x20, 0x08, 0x08,
    0x20, 0x0B, 0x08,
    0x60,
    0xEA,
    0x48, 0x68, 0x60,
    0x48, 0x48, 0x60,
])
CALLER = 0x0800
BALANCED = 0x0808
UNBALANCED = 0x080B


def main() -> int:
    if not DEASM or not os.path.exists(DEASM):
        print("SKIP: DEASMIIGS_BIN not set or missing")
        return 77

    failures = []

    def check(label, ok, detail=""):
        print("  %s  %s%s" % ("PASS" if ok else "FAIL", label,
                              ("   " + str(detail)) if detail else ""))
        if not ok:
            failures.append(label)

    with tempfile.TemporaryDirectory() as td:
        binp = os.path.join(td, "sb.bin")
        with open(binp, "wb") as fh:
            fh.write(IMAGE)
        out = os.path.join(td, "sb.s")
        r = subprocess.run([DEASM, binp, "--cpu", "6502", "--format", "binary",
                            "--load", "0x0800", "--entry", "0x0800",
                            "-o", out],
                           capture_output=True, text=True, timeout=180)
        check("deasmiigs completes", r.returncode == 0,
              "rc=%d %s" % (r.returncode, (r.stdout + r.stderr)[-160:]))
        try:
            text = open(out, "r", encoding="utf-8", errors="replace").read()
        except OSError as exc:
            check("source was written", False, exc)
            return 1

        # --- DSM-08: the block exists at all. -------------------------------
        check("a Stack Balance Analysis block is emitted",
              "Stack Balance Analysis" in text)

        blocks = re.findall(
            r"; === Stack Balance Analysis ===\n"
            r"; Function at \$([0-9A-F]{6})\n"
            r"; Max stack depth: (-?\d+) bytes\n"
            r"; Final balance: (-?\d+)\n"
            r"; Status: (\w+)\n", text)
        reported = {int(a, 16): (st, int(bal)) for a, _d, bal, st in blocks}
        shown = {hex(k): v for k, v in reported.items()}

        # --- DSM-20: the right function, with the right balance. ------------
        check("the leaking function is reported", UNBALANCED in reported, shown)
        check("  ...as UNBALANCED",
              reported.get(UNBALANCED, ("", 0))[0] == "UNBALANCED", shown)
        check("  ...with final balance -2 (two PHA, no PLA)",
              reported.get(UNBALANCED, ("", 0))[1] == -2, shown)
        check("the push/pull function is not reported unbalanced",
              reported.get(BALANCED, ("BALANCED",))[0] != "UNBALANCED", shown)
        check("the call-only function is not reported unbalanced",
              reported.get(CALLER, ("BALANCED",))[0] != "UNBALANCED", shown)

        # --- DSM-21: both adjacent functions keep their annotation. ---------
        marks = re.findall(r"; Stack: (-?\d+) bytes max( \[IMBALANCED\])?", text)
        check("both annotated functions get a `; Stack:` line", len(marks) == 2,
              "found %d: %r" % (len(marks), marks))
        flagged = [m for m in marks if m[1]]
        check("exactly one carries [IMBALANCED]", len(flagged) == 1,
              "%r" % (marks,))
        check("  ...and it is the 2-byte one", flagged and flagged[0][0] == "2",
              "%r" % (flagged,))

    print()
    if failures:
        print("FAIL: stack_imbalance - %d assertion(s): %s"
              % (len(failures), failures[:6]))
        return 1
    print("PASS: stack_imbalance - balance is computed, reported and attributed")
    return 0


if __name__ == "__main__":
    sys.exit(main())
