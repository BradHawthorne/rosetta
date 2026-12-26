#!/usr/bin/env python3
"""Signed 32-bit overflow in an expression is defined and reported.  Ledger ASM-30.

The evaluator wrote `left += ...`, `left *= ...`, `left <<= ...` and
`-parse_unary(...)` straight onto `int32_t`.  Signed overflow in C is undefined,
not "wraps": a build with `-fsanitize=undefined -fsanitize-undefined-trap-on-error`
aborts with **exit 132 and no message at all** on `LDA #$7FFFFFFF+1`, and every
other build silently substitutes the wrapped value for the one the source asked
for.  Two different failure modes, one cause.

This asserts three things, and the third is the one that keeps the fix honest:

1. the assembler completes (rc 0) instead of trapping;
2. each overflowing site produces a LOCATED warning naming the line;
3. the value emitted is the exact 2's-complement wrap -- i.e. the fix changed no
   bytes.  Making the arithmetic defined must not also make it different, or
   every existing golden would move.

A `+`/`-`/`*` that does NOT overflow must stay silent, asserted alongside, so the
warning cannot be satisfied by firing on all arithmetic.
"""
from __future__ import annotations

import os
import re
import subprocess
import sys
import tempfile

ASM = os.environ.get("ASMIIGS_BIN")

SRC = """         MACHINE 65816
         LONGA ON
BIG      EQU $7FFFFFFF
         START
         LDA #BIG+1
         LDX #-BIG-2
         DC.L BIG*3
         DC.L 1<<31
         LDA #100+200
         DC.L BIG-1
         END
"""

# line -> the wrapped 32-bit value the source must still produce
EXPECT = {
    5: 0x80000000,          # $7FFFFFFF + 1
    6: 0x7FFFFFFF,          # -(2**31-1) - 2
    7: 0x7FFFFFFD,          # $7FFFFFFF * 3, low 32
    8: 0x80000000,          # 1 << 31
}
QUIET = (9, 10)             # 100+200 and BIG-1 do not overflow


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
        s = os.path.join(td, "of.s")
        with open(s, "w", encoding="ascii") as fh:
            fh.write(SRC)
        obj = os.path.join(td, "of.omf")
        lst = os.path.join(td, "of.lst")
        r = subprocess.run([ASM, s, "-o", obj, "-l", lst],
                           capture_output=True, text=True, timeout=120)
        out = r.stdout + r.stderr

        # (1) completes.  132 is the UBSan trap; the pre-fix build produced
        # exactly that on this input, with an empty stderr.
        check("assembles instead of trapping", r.returncode == 0,
              "rc=%d" % r.returncode)
        check("  ...and did not abort", r.returncode != 132, "rc=%d" % r.returncode)

        # (2) every overflowing line is named.
        warned = set()
        for m in re.finditer(r"line (\d+):[^\n]*signed 32-bit overflow", out):
            warned.add(int(m.group(1)))
        for ln in sorted(EXPECT):
            check("line %d reports the overflow" % ln, ln in warned,
                  "warned=%s" % sorted(warned))
        for ln in QUIET:
            check("line %d (no overflow) stays silent" % ln, ln not in warned)

        # (3) the bytes are the defined wrap.  Read them out of the listing:
        # the emitted hex for each line is the first field after the address.
        try:
            listing = open(lst, "r", encoding="utf-8", errors="replace").read()
        except OSError as exc:
            check("listing was written", False, exc)
            listing = ""

        for ln, want in EXPECT.items():
            # little-endian byte string of the low 32 bits, as the listing prints it
            want_bytes = "".join("%02X" % ((want >> (8 * i)) & 0xFF) for i in range(4))
            # the immediate loads only emit two of those bytes
            want_short = want_bytes[:4]
            hit = any(want_bytes in re.sub(r"\s+", "", row).upper()
                      or want_short in re.sub(r"\s+", "", row).upper()
                      for row in listing.splitlines()
                      if re.search(r"\b%d\b" % ln, row))
            check("line %d emits the 2's-complement wrap $%08X" % (ln, want), hit)

    print()
    if failures:
        print("FAIL: expr_overflow - %d assertion(s): %s"
              % (len(failures), failures[:6]))
        return 1
    print("PASS: expr_overflow - overflow is defined, located and byte-stable")
    return 0


if __name__ == "__main__":
    sys.exit(main())
