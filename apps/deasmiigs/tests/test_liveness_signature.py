#!/usr/bin/env python3
"""Register parameters and returns reflect the code.  Ledger DSM-10.

Four defects, all of which made the emitted function signature a function of
the analyser's own assumptions rather than of the instructions:

1. **The dataflow had no control-flow graph.**  Propagation was
   `points[i-2].live_out |= points[i-1].live_in` -- the predecessor was array
   adjacency -- so a branch never reached its target, a back-edge did not exist,
   and the instruction before an `RTS` was treated as its predecessor.

2. **The seed was read back as a result.**  `live_out` was set to `A|X|Y` at the
   last point; `params_detected` came from `live_in` at entry, which that seed
   reached through every instruction that did not kill it, and
   `returns_detected` came from `live_out` at the exit, which IS the seed.  So
   a plain `LDX #0 / LDA tbl,X / STA out,X / INX / CPX / BNE` loop reported
   **params(Y)** for a register it never touches, and **every** function
   reported returning A, X and Y.

3. **The use table omitted every ALU read of A.**  It listed STA, PHA and the
   accumulator shifts and stopped.  ADC, SBC, AND, ORA, EOR and `CMP` -- which
   appeared in neither the use nor the def table -- all read A, as do the
   transfers and `CPX`/`CPY`.  A missing use is not a missing annotation: a
   parameter is a register read before it is written, so a routine whose first
   touch of A was `CMP #5` did not report A as a parameter at all.

4. **The walk stopped at the first `RTS`.**  It was a straight line from the
   entry, so a routine with an early return was analysed only up to it and
   everything past that point contributed nothing.  It now follows the real
   successors, carrying the M/X flags with each work item -- operand size
   depends on them, and a linear `state` was already wrong the moment the walk
   followed a branch.

The fixtures are minimal and chosen so that no single wrong rule passes them
all.  `loop` fails if the seed is read back; `param_y` and `param_a` fail if
parameters are simply reported as empty; `cmp_a` and `cpx` fail on the use-table
gap alone; `a_to_x` needs the transfer to both read and write; `early_return`
fails on the straight-line walk alone.  Together they pin the three answers a
register can have -- parameter, return, neither -- and require that a register
the code never mentions gets the third.
"""
from __future__ import annotations

import argparse
import io
import os
import re
import subprocess
import sys
import tempfile

# name -> (bytes, expected params, expected returns, what it is)
CASES = {
    # LDX #0 / LDA $1000,X / STA $2000,X / INX / CPX #$10 / BNE / RTS
    "loop": (bytes([0xA2, 0x00, 0xBD, 0x00, 0x10, 0x9D, 0x00, 0x20, 0xE8,
                    0xE0, 0x10, 0xD0, 0xF5, 0x60]),
             "", "AX",
             "Y is never mentioned; X and A are initialised before use"),
    # LDA ($10),Y / STA $2000 / RTS
    "param_y": (bytes([0xB1, 0x10, 0x8D, 0x00, 0x20, 0x60]),
                "Y", "A", "Y indexes before anything writes it"),
    # STA $2000 / RTS
    "param_a": (bytes([0x8D, 0x00, 0x20, 0x60]),
                "A", "", "A is stored before anything writes it"),
    # TAX / RTS
    "a_to_x": (bytes([0xAA, 0x60]),
               "A", "X", "the transfer reads A and writes X"),
    # CMP #5 / RTS -- CMP was in NEITHER the use nor the def table
    "cmp_a": (bytes([0xC9, 0x05, 0x60]),
              "A", "", "CMP reads A and writes none of A/X/Y"),
    # CPX #5 / RTS
    "cpx": (bytes([0xE0, 0x05, 0x60]),
            "X", "", "CPX reads X"),
    # LDA $10 / BNE +3 / LDA #0 / RTS / LDA $2000,Y / RTS
    #
    # The Y use sits AFTER the first RTS and is reachable only through the
    # branch.  The walk feeding liveness used to be a straight line from the
    # entry to the first return, so everything past it -- the real body of any
    # early-exit shape -- contributed nothing.  Pre-fix this reported
    # `returns(A)` with no parameter at all.
    "early_return": (bytes([0xA5, 0x10, 0xD0, 0x03, 0xA9, 0x00, 0x60,
                            0xB9, 0x00, 0x20, 0x60]),
                     "Y", "A", "the Y use is past the first RTS"),
}

SIG = re.compile(r"\$000800:((?:\s+(?:params|returns)\([AXY]+\))*)")


def parse_sig(text):
    """-> (params, returns) as sorted letter strings, or (None, None)."""
    for line in text.splitlines():
        if "$000800:" not in line:
            continue
        if "params(" not in line and "returns(" not in line:
            continue
        p = re.search(r"params\(([AXY]+)\)", line)
        r = re.search(r"returns\(([AXY]+)\)", line)
        return ("".join(sorted(p.group(1))) if p else "",
                "".join(sorted(r.group(1))) if r else "")
    return (None, None)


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
        for name, (blob, want_p, want_r, why) in CASES.items():
            binp = os.path.join(td, name + ".bin")
            with open(binp, "wb") as fh:
                fh.write(blob)
            outp = os.path.join(td, name + ".s")
            r = subprocess.run(
                [args.deasmiigs, binp, "--cpu", "65816", "--format", "binary",
                 "--load", "0x0800", "--entry", "0x0800", "-o", outp],
                capture_output=True, text=True, timeout=120)
            check("%s: analysed" % name, r.returncode == 0,
                  "rc=%d %s" % (r.returncode, (r.stdout + r.stderr)[:90]))
            try:
                text = io.open(outp, encoding="utf-8", errors="replace").read()
            except OSError as exc:
                check("%s: output readable" % name, False, str(exc))
                continue
            got_p, got_r = parse_sig(text)
            check("%s: params(%s) -- %s" % (name, want_p or "none", why),
                  got_p == want_p, "got params(%s)" % (got_p if got_p is not None
                                                       else "?"))
            check("%s: returns(%s)" % (name, want_r or "none"),
                  got_r == want_r, "got returns(%s)" % (got_r if got_r is not None
                                                        else "?"))

    print()
    if failures:
        print("FAIL: liveness_signature - %d assertion(s): %s"
              % (len(failures), failures[:6]))
        return 1
    print("PASS: liveness_signature - parameters and returns follow the "
          "instructions, not the seed")
    return 0


if __name__ == "__main__":
    sys.exit(main())
