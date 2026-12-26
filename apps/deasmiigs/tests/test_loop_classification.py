#!/usr/bin/env python3
"""Loops are classified by their actual shape.  Ledger DSM-09.

`refine_loop_structure` decided a loop's type from `loop->branch_opcode`.
**Nothing ever assigned that field** -- `cfg.c` memsets the slot and no code
path fills it -- so every test read 0.  `is_conditional_branch(0)` is false, so
`test_addr` became `header_addr` for every loop, and the classifier then
OVERWROTE the correct `LOOP_INFINITE` that `cfg.c` had already set from the
edge type with `LOOP_WHILE`.

Measured before the fix: `NOP / BRA *-1` -- an unconditional back-edge with no
way out -- was reported as a **while** loop in `--export-analysis` JSON.  The
one case that came out right, a real while loop, was right by accident: every
non-counted loop was reported as `while`.

The ledger row said `LOOP_WHILE` was unreachable and every conditional
back-edge became a do-while.  That is not what the tool did; the truth was the
mirror image, and this test asserts the four shapes so neither reading can come
back.

The second half of the fix is the one that makes `while` mean something: an
unconditional back-edge is INFINITE only when nothing inside the loop can leave
it.  The 65816 `while` shape is precisely a guard that branches FORWARD past
the loop with an unconditional branch back at the tail, so classifying every
`BRA` back-edge as infinite would be the same error pointing the other way.
Both are asserted, which is why the `infinite` and `while` fixtures differ by
exactly one conditional branch.
"""
from __future__ import annotations

import argparse
import json
import os
import subprocess
import sys
import tempfile

# name -> (bytes, expected type, what the shape is)
SHAPES = {
    # LDX #5 / NOP / DEX / BNE back / RTS -- a counted loop.  The counted
    # detector owns this one, and it must keep owning it.
    "counted": (bytes([0xA2, 0x05, 0xEA, 0xCA, 0xD0, 0xFC, 0x60]),
                "counted", "DEX/BNE counted loop"),
    # LDA $10 / CMP #5 / BNE back / RTS -- conditional back-edge, no counter.
    "do_while": (bytes([0xA5, 0x10, 0xC9, 0x05, 0xD0, 0xFA, 0x60]),
                 "do_while", "test at the tail, body always runs once"),
    # LDA $10 / BEQ exit / NOP / BRA header / RTS -- guard at the header
    # branches forward out; unconditional back-edge at the tail.
    "while": (bytes([0xA5, 0x10, 0xF0, 0x03, 0xEA, 0x80, 0xF9, 0x60]),
              "while", "guard at the header can skip the body"),
    # NOP / BRA header / RTS -- nothing can leave.
    "infinite": (bytes([0xEA, 0x80, 0xFD, 0x60]),
                 "infinite", "unconditional back-edge, no exit"),
}


# Ledger DSM-09 also objected that `calculate_loop_nesting` uses address-interval
# containment rather than dominators.  Measured on the shapes that occur, it gives
# the right answer -- loops are only ever detected from traced back-edges, so an
# interval-contained but unreachable block is not a loop at all and cannot be
# mis-nested.  These pin that, so a future change to the nesting rule has to keep
# them true.
NESTING = {
    # LDX #3 / outer: LDY #2 / inner: DEY / BNE inner / DEX / BNE outer / RTS
    "nested": (bytes([0xA2, 0x03, 0xA0, 0x02, 0x88, 0xD0, 0xFD, 0xCA,
                      0xD0, 0xF9, 0x60]), [0, 1]),
    # two loops in sequence -- neither contains the other
    "siblings": (bytes([0xA2, 0x03, 0xCA, 0xD0, 0xFD, 0xA0, 0x02, 0x88,
                        0xD0, 0xFD, 0x60]), [0, 0]),
    # three deep
    "triple": (bytes([0xA2, 0x03, 0xA0, 0x02, 0xA9, 0x01, 0x3A, 0xD0, 0xFD,
                      0x88, 0xD0, 0xF8, 0xCA, 0xD0, 0xF4, 0x60]), [0, 1, 2]),
}


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--deasmiigs", required=True)
    args = ap.parse_args()
    if not os.path.exists(args.deasmiigs):
        print("SKIP: deasmiigs not present")
        return 77

    failures = []

    def check(label, ok, detail=""):
        print("  %s  %s%s" % ("PASS" if ok else "FAIL", label,
                              ("   " + str(detail)) if detail else ""))
        if not ok:
            failures.append(label)

    with tempfile.TemporaryDirectory() as td:
        for name, (blob, want, shape) in SHAPES.items():
            binp = os.path.join(td, name + ".bin")
            with open(binp, "wb") as fh:
                fh.write(blob)
            jsonp = os.path.join(td, name + ".json")
            r = subprocess.run(
                [args.deasmiigs, binp, "--cpu", "65816", "--format", "binary",
                 "--load", "0x0800", "--entry", "0x0800",
                 "-o", os.path.join(td, name + ".s"),
                 "--export-analysis", jsonp],
                capture_output=True, text=True, timeout=120)
            check("%s: analysed" % name, r.returncode == 0,
                  "rc=%d %s" % (r.returncode, (r.stdout + r.stderr)[:100]))
            try:
                loops = json.load(open(jsonp, encoding="utf-8")).get("loops", [])
            except (OSError, ValueError) as exc:
                check("%s: JSON readable" % name, False, str(exc))
                continue
            check("%s: exactly one loop found" % name, len(loops) == 1,
                  "found %d" % len(loops))
            if len(loops) != 1:
                continue
            got = loops[0].get("type")
            check("%s: classified '%s' (%s)" % (name, want, shape), got == want,
                  "got '%s'" % got)

        for name, (blob, want) in NESTING.items():
            binp = os.path.join(td, "n_" + name + ".bin")
            with open(binp, "wb") as fh:
                fh.write(blob)
            jsonp = os.path.join(td, "n_" + name + ".json")
            r = subprocess.run(
                [args.deasmiigs, binp, "--cpu", "65816", "--format", "binary",
                 "--load", "0x0800", "--entry", "0x0800",
                 "-o", os.path.join(td, "n_" + name + ".s"),
                 "--export-analysis", jsonp],
                capture_output=True, text=True, timeout=120)
            try:
                loops = json.load(open(jsonp, encoding="utf-8")).get("loops", [])
            except (OSError, ValueError) as exc:
                check("nesting/%s: JSON readable" % name, False, str(exc))
                continue
            got = sorted(l.get("nesting", -1) for l in loops)
            check("nesting/%s -> %s" % (name, want), got == want,
                  "got %s from %d loop(s)" % (got, len(loops)))

        # The four expected types must be four DISTINCT answers.  Before the
        # fix every non-counted loop reported `while`, which would satisfy any
        # single-shape assertion above on its own.
        seen = set()
        for name, (_, want, _) in SHAPES.items():
            seen.add(want)
        check("the fixtures cover four distinct classifications",
              len(seen) == 4, sorted(seen))

    print()
    if failures:
        print("FAIL: loop_classification - %d assertion(s): %s"
              % (len(failures), failures[:6]))
        return 1
    print("PASS: loop_classification - counted, do-while, while and infinite "
          "are each recognised")
    return 0


if __name__ == "__main__":
    sys.exit(main())
