#!/usr/bin/env python3
"""The SANE built-ins must be typed and called the way rt.s declares them.

Ledger PC-13 and RT-03.

  * PC-13.  `trunc`, `round`, `sin`, `cos`, `sqrt`, `exp`, `ln` and `arctan` had
    no symbol-table entry, so a call kept the VOID type and
    `pascal_to_cg_type(VOID)` fell through to `CG_TYPE_WORD`.  `n := trunc(r)`
    pushed four bytes through `~FTOL` and popped **one word**, leaking two bytes
    per call; `write(sqrt(x))` dispatched to the INTEGER writer.

  * RT-03.  `rt.s` declares these routines `ABI => S`: the callee adjusts the
    stack and the RESULT is left where the arguments were -- ten bytes in place
    for the transcendentals, two for `~Round` (which pops eight of its ten).
    libcg called them through the plain "result in A" path, which discarded a
    ten-byte value outright and left `~Round`'s stack eight bytes high.  rt.s
    says in its own NOTE for each routine that the compiler is the side to
    change, because a ten-byte value has no register to return in.

This reads the EMITTED ASSEMBLY rather than running the program, and that is a
deliberate choice: the simulator stubs bank $E1, so no program that reaches SANE
produces a value there (tracked as the `sane_through_sim_stub` xfail in the value
harness).  Asserting on the instruction stream is the strongest check available
until bank $E1 is emulated.
"""
from __future__ import annotations

import argparse
import re
import subprocess
import sys
import tempfile
from pathlib import Path

SRC = """program t;
var
  r, q : real;
  n : longint;
  i : integer;
begin
  r := 3.0;
  n := trunc(r);
  i := round(r);
  q := sqrt(r);
  write(sqrt(r))
end.
"""


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--pciigs", required=True)
    args = ap.parse_args()
    if not Path(args.pciigs).exists():
        print("SKIP: pciigs not present")
        return 0

    tmp = Path(tempfile.mkdtemp(prefix="pc13_"))
    (tmp / "t.p").write_text(SRC)
    out = tmp / "t.s"
    r = subprocess.run([args.pciigs, "t.p", "-o", "t.s"],
                       capture_output=True, text=True, cwd=tmp)
    if r.returncode != 0 or not out.exists():
        print("FAIL: pciigs rc=%d" % r.returncode)
        print((r.stdout + r.stderr)[-1500:])
        return 1

    lines = [l.strip() for l in out.read_text(encoding="utf-8",
                                              errors="replace").splitlines()]
    text = "\n".join(lines)
    failures: list[str] = []

    def check(label, ok, detail=""):
        print("  %s  %s%s" % ("PASS" if ok else "FAIL", label,
                              ("   " + str(detail)) if detail else ""))
        if not ok:
            failures.append(label)

    def after(mnemonic, n=6):
        """The n instruction lines following the first JSL to `mnemonic`."""
        for k, l in enumerate(lines):
            if l == "JSL " + mnemonic:
                return [x for x in lines[k + 1:k + 1 + n] if x and not x.startswith(";")]
        return []

    # --- PC-13: trunc's four-byte result is fully consumed -------------------
    ftol = after("~FTOL", 8)
    # `n` is a longint, so all four bytes ~FTOL leaves must reach it: two pops
    # storing `n` and `n+2`.  Typed as it used to be (void -> CG_TYPE_WORD) the
    # sequence was a single `PLA` + `STA n`, leaking the high word every call.
    check("~FTOL's 4-byte result is stored in full",
          ftol[:4] == ["PLA", "STA n", "PLA", "STA n+2"], ftol[:4])
    check("  ...so the high word is not left on the stack",
          "STA n+2" in ftol[:4], ftol[:4])

    # --- RT-03: the SANE routines leave their result on the stack ------------
    for name in ("~Sqrt", "~Round"):
        seq = after(name, 6)
        check("%s is not followed by the result-in-A sequence" % name,
              "TAY" not in seq[:1], seq[:3])
        check("  ...and its arguments are not popped by the caller",
              not (len(seq) >= 3 and seq[0] == "TSC" and "ADC" in seq[2]),
              seq[:3])

    # --- PC-13: write() dispatches on the real type --------------------------
    check("write(sqrt(r)) reaches the REAL writer", "JSL ~WriteReal" in text)
    check("  ...and not the integer writer",
          "JSL ~WriteInt" not in text,
          [l for l in lines if "WriteInt" in l][:2])
    check("~WriteReal's 10 argument bytes are removed by the caller",
          any(l == "ADC #$000A" for l in after("~WriteReal", 4)),
          after("~WriteReal", 4))

    # --- the whole thing still assembles cleanly through pciigs --------------
    check("the compile itself succeeds", r.returncode == 0)

    print()
    if failures:
        print("FAIL: pciigs_sane_abi - %d assertion(s): %s"
              % (len(failures), failures))
        return 1
    print("PASS: pciigs_sane_abi - SANE built-ins are typed and called correctly")
    return 0


if __name__ == "__main__":
    sys.exit(main())
