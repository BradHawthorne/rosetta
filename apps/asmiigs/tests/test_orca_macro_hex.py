#!/usr/bin/env python3
"""The ORCA `hex` macro must emit the bytes it was given.  Ledger ASM-36/38/39.

Every GS/OS pixel map -- the Scrap speaker icon, QDAux's binIcon, the Finder's
icon set -- is written through one macro that Apple ships in `all.macros`:

        MACRO
        hex     &arg
        lclc    &bytes,&hexStr
; put the arg into a local variable
&hexStr         setc    &arg
; make sure we've got an even # of bytes
        if      (&len(&hexStr) AND 1) <> 0 then
        aerror  'Odd number of bytes in HEX directive'
&hexStr         setc    &concat(&hexstr,'0')
        endif
&bytes          setc    &concat('$',&substr(&hexStr,1,2))
&hexStr         setc    &substr(&hexStr,3, &len(&hexStr)-2)
; while there's something in the supplied argument string...
        while   &len(&hexStr)>0 do
&bytes          setc    &concat(&bytes,',$',&substr(&hexStr,1,2))
&hexStr         setc    &substr(&hexStr,3, &len(&hexStr)-2)
        endwhile
        dc.b    &bytes
        MEND

Four independent defects met inside it, and every one of them was silent:

  ASM-36  `&LEN` -- ORCA's spelling -- was not implemented, and `&STRLEN` of an
          UNQUOTED argument returned 0 "for now", which is the only form a macro
          ever produces.  The evenness guard could not run.
  ASM-36  the macro condition evaluator read one token, found `AND` where it
          wanted a relational operator, and answered from that token alone --
          `(12 AND 1) <> 0` became "12 is non-zero, therefore true".
  ASM-38  `&concat`'s argument scanner tracked parentheses but not quotes, so
          the separator `',$'` split at its own comma and the accumulated string
          came out `$FF'$'FF'$'FF...`; `dc.b` took the first byte and stopped.
  ASM-38  a macro parameter that strtol could consume was stored as a NUMBER,
          so a row of `0000000000000000000000000000` became the integer 0 and
          measured one character long.
  ASM-38  assignments inside a NOT-taken macro IF branch executed anyway, so the
          odd-length pad `&hexStr setc &concat(&hexstr,'0')` ran on every row.
  ASM-39  `is_preproc_directive` skips the "label field" by stepping over the
          first run of non-blank characters -- which for a comment line steps
          over the `;` -- so `; while there's something in the supplied argument
          string...` was executed as a WHILE, opening a loop that never closed.

Net effect before the fixes: a 28-character row emitted ONE byte, or with the
comment present, NONE, with rc 0.

The oracle is Apple's own declared geometry.  scrap.asm writes

    speakerIcon dc.w $8000
                dc.w spkrMask-spkrImage
                dc.w 20,28

-- 20 rows of 28 pixels, 14 bytes per row -- so `spkrMask-spkrImage` must come
out 280.  The fixture below reproduces that shape and asserts the same identity,
which is why it cannot be satisfied by an implementation that merely agrees with
itself.
"""
from __future__ import annotations

import os
import re
import subprocess
import sys
import tempfile

ASM = os.environ.get("ASMIIGS_BIN")

T = "\t"

MACRO = "\n".join([
    T + T + "MACRO",
    T + T + "hex" + T + "&arg",
    T + T + "lclc" + T + "&bytes,&hexStr",
    "; put the arg into a local variable",
    "&hexStr" + T + T + "setc" + T + "&arg",
    "; make sure we've got an even # of bytes",
    T + T + "if" + T + "(&len(&hexStr) AND 1) <> 0 then",
    T + T + "aerror" + T + "'Odd number of bytes in HEX directive'",
    "&hexStr" + T + T + "setc" + T + "&concat(&hexstr,'0')",
    T + T + "endif",
    "; start the dc.b argument string",
    "&bytes" + T + T + "setc" + T + "&concat('$',&substr(&hexStr,1,2))",
    "&hexStr" + T + T + "setc" + T + "&substr(&hexStr,3, &len(&hexStr)-2)",
    "; while there's something in the supplied argument string...",
    T + T + "while" + T + "&len(&hexStr)>0" + T + "do",
    "; copy 2 digits from the string to the dc.b string...",
    "&bytes" + T + T + "setc" + T + "&concat(&bytes,',$',&substr(&hexStr,1,2))",
    "; then remove the first two digits from the supplied string",
    "&hexStr" + T + T + "setc" + T + "&substr(&hexStr,3, &len(&hexStr)-2)",
    T + T + "endwhile",
    "; produce the actual bytes",
    T + T + "dc.b" + T + "&bytes",
    T + T + "MEND",
])

ROWS_FF = 3
ROWS_00 = 2
SRC = "\n".join([MACRO, "",
                 T + T + "MACHINE 65816",
                 T + T + "START",
                 T + "dc.w spkrMask-spkrImage",
                 "spkrImage" + T + "hex FFFFFFFFFFFFFFFFFFFFFFFFFFFF" + T + ";image"]
                + [T + "hex FFFFFFFFFFFFFFFFFFFFFFFFFFFF"] * (ROWS_FF - 1)
                + ["spkrMask" + T + "hex 0000000000000000000000000000" + T + ";mask"]
                + [T + "hex 0000000000000000000000000000"] * (ROWS_00 - 1)
                + [T + "hex 0F1E2D3C4B5A69788796A5B4C3D2",   # mixed nibbles
                   T + T + "END", ""])

BYTES_PER_ROW = 14
EXPECT_DIFF = ROWS_FF * BYTES_PER_ROW          # spkrMask - spkrImage

# An ODD row must still be caught -- the guard has to work in both directions.
ODD_SRC = "\n".join([MACRO, "",
                     T + T + "MACHINE 65816",
                     T + T + "START",
                     T + "hex FFFFFFFFFFFFFFFFFFFFFFFFFFF",   # 27 chars
                     T + T + "END", ""])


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
        s = os.path.join(td, "hexmac.s")
        with open(s, "w", encoding="ascii", newline="\n") as fh:
            fh.write(SRC)
        obj = os.path.join(td, "hexmac.omf")
        lst = os.path.join(td, "hexmac.lst")
        r = subprocess.run([ASM, s, "-o", obj, "-l", lst],
                           capture_output=True, text=True, timeout=120)
        out = r.stdout + r.stderr
        check("assembles", r.returncode == 0, "rc=%d %s" % (r.returncode, out[:200]))
        check("the evenness guard does not fire on even rows",
              "Odd number of bytes" not in out)

        listing = open(lst, "r", encoding="utf-8", errors="replace").read()
        rows = []
        for row in listing.splitlines():
            m = re.search(r"dc\.b\s+(\$[0-9A-Fa-f]{2}(?:,\$[0-9A-Fa-f]{2})*)\s*$", row)
            if m and re.match(r"\s*\d+\s+[0-9A-F]{6}\s", row):
                rows.append(m.group(1).split(","))
        want_rows = ROWS_FF + ROWS_00 + 1
        check("every hex row expands", len(rows) == want_rows,
              "%d rows, wanted %d" % (len(rows), want_rows))
        for i, row in enumerate(rows):
            check("row %d emits %d bytes" % (i, BYTES_PER_ROW),
                  len(row) == BYTES_PER_ROW, "got %d: %s" % (len(row), row[:4]))
        if len(rows) == want_rows:
            check("the all-zero row is not collapsed to the number 0",
                  rows[ROWS_FF] == ["$00"] * BYTES_PER_ROW, rows[ROWS_FF][:4])
            check("mixed nibbles survive",
                  rows[-1][:3] == ["$0F", "$1E", "$2D"], rows[-1][:4])

        # Apple's own geometry: dc.w 20,28 means 14 bytes x N rows.
        diff_row = [l for l in listing.splitlines()
                    if "dc.w spkrMask-spkrImage" in l
                    and re.match(r"\s*\d+\s+[0-9A-F]{6}\s", l)]
        got = None
        if diff_row:
            m = re.match(r"\s*\d+\s+[0-9A-F]{6}\s+([0-9A-F]{2}) ([0-9A-F]{2})",
                         diff_row[0])
            if m:
                got = int(m.group(2), 16) * 256 + int(m.group(1), 16)
        check("spkrMask-spkrImage == %d (rows x 14)" % EXPECT_DIFF,
              got == EXPECT_DIFF, "got %s" % got)

        # And the guard still bites on a genuinely odd row.
        s2 = os.path.join(td, "odd.s")
        with open(s2, "w", encoding="ascii", newline="\n") as fh:
            fh.write(ODD_SRC)
        r2 = subprocess.run([ASM, s2, "-o", os.path.join(td, "odd.omf")],
                            capture_output=True, text=True, timeout=120)
        out2 = r2.stdout + r2.stderr
        check("an ODD row still fails the assembly", r2.returncode != 0,
              "rc=%d" % r2.returncode)
        check("...and says why", "Odd number of bytes" in out2)

    print()
    if failures:
        print("FAIL: orca_macro_hex - %d assertion(s): %s"
              % (len(failures), failures[:6]))
        return 1
    print("PASS: orca_macro_hex - the hex macro emits the bytes it was given")
    return 0


if __name__ == "__main__":
    sys.exit(main())
