#!/usr/bin/env python3
"""The dataflow propagates its computed states.  Ledger DSM-09.

`dataflow_state_t.valid` was doing two jobs: "this slot is taken" and "this slot
holds a computed state".  `get_dataflow_state()` sets it the moment it
**allocates** an entry, so in the propagation loop

    succ_state = get_dataflow_state(ctx, succ);
    if (!succ_state->valid) {        /* first arrival -- copy the state */
        *succ_state = out_state;
        ...
    }
    merge_dataflow_state(succ_state, &out_state);

the first-arrival branch could **never run**: the lookup had just marked the
fresh entry valid.  Every successor therefore went to the merge, which folded a
blank all-unknown state over the real one and unknown won.

The analysis computed correct out-states -- `update_dataflow` handles
`LDX #imm` exactly right -- and then discarded every one of them.  Anything
reading `get_dataflow_state` downstream saw unknowns, which is why `output.c`'s
effective-address annotation looked "dead": it was reachable and correct, and
the data it asked for was never there.  This is not one annotation; it is the
whole inter-instruction dataflow.

Asserted through the annotation because that is the user-visible consequence,
and in both directions:

  * `LDX #$10 / LDA $1234,X` must annotate the effective address $1244 and the
    register value -- this fails on the pre-fix build, where the state is
    unknown and nothing is emitted;
  * a program whose index register is genuinely unknown on entry must NOT be
    annotated, so "always annotate" does not pass;
  * the annotation must be absent in `--clean` output, because that mode exists
    to produce reassemblable source and a stray comment is a different kind of
    wrong.
"""
from __future__ import annotations

import argparse
import io
import os
import re
import subprocess
import sys
import tempfile

# LDX #$10 / LDA $1234,X / RTS  -- X is known at the indexed load
KNOWN = bytes([0xA2, 0x10, 0xBD, 0x34, 0x12, 0x60])

# LDA $1234,X / RTS -- nothing set X; it is unknown on entry
UNKNOWN = bytes([0xBD, 0x34, 0x12, 0x60])

# LDY #$04 / LDA $2000,Y / RTS -- the Y-indexed arm of the same code
KNOWN_Y = bytes([0xA0, 0x04, 0xB9, 0x00, 0x20, 0x60])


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
        def run(name, blob, extra=None):
            binp = os.path.join(td, name + ".bin")
            with open(binp, "wb") as fh:
                fh.write(blob)
            outp = os.path.join(td, name + ".s")
            cmd = [args.deasmiigs, binp, "--cpu", "65816", "--format", "binary",
                   "--load", "0x0800", "--entry", "0x0800", "-o", outp, "-vv"]
            if extra:
                cmd += extra
            r = subprocess.run(cmd, capture_output=True, text=True, timeout=120)
            try:
                text = io.open(outp, encoding="utf-8", errors="replace").read()
            except OSError:
                text = ""
            return r, text

        r, text = run("known", KNOWN)
        check("the X-indexed program disassembles", r.returncode == 0,
              "rc=%d" % r.returncode)
        check("the effective address is annotated ($1234 + $10 = $1244)",
              "-> $1244" in text,
              [l.strip() for l in text.splitlines() if "lda" in l][:1])

        r, text = run("known_y", KNOWN_Y)
        check("the Y-indexed arm annotates too ($2000 + $04 = $2004)",
              "-> $2004" in text,
              [l.strip() for l in text.splitlines() if "lda" in l][:1])

        # The control: an unknown index must NOT be annotated.  Without this,
        # "always print operand + 0" would pass the assertions above.
        r, text = run("unknown", UNKNOWN)
        check("an unknown index register is NOT annotated",
              "-> $" not in text,
              [l.strip() for l in text.splitlines() if "lda" in l][:1])

        # --clean is reassemblable source; the annotation must stay out of it.
        r, text = run("clean", KNOWN, ["--clean"])
        check("--clean output carries no annotation", "-> $" not in text,
              [l.strip() for l in text.splitlines() if "lda" in l][:1])

    print()
    if failures:
        print("FAIL: dataflow_propagation - %d assertion(s): %s"
              % (len(failures), failures[:6]))
        return 1
    print("PASS: dataflow_propagation - computed states reach their successors")
    return 0


if __name__ == "__main__":
    sys.exit(main())
