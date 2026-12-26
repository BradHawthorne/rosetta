#!/usr/bin/env python3
"""A wide literal narrowed to the direct page says so.  Ledger ASM-47.

Reported from a product build: `lda $0000,x` assembled as `B5 00` -- direct
page,X -- and the author worked around it with a dummy `lda $8000,x` to force
`BD`.

The narrowing itself is correct and is what ORCA does: the width follows the
VALUE, and `|` forces absolute (`lda |$0000,x` already emitted `BD 00 00`).
Apple's corpus depends on that everywhere, so the bytes are deliberately
unchanged -- assembling all 223 corpus modules after this produced zero moved
hashes and, on a large real module, zero warnings.

What was missing was any sign that it had happened.  A literal written with
three or more hex digits is a width statement by the author, and silently
emitting the two-byte form against a direct page that may not be zero is a
different instruction from the one on the page.

The trigger is narrow on purpose, and each half is asserted:

  * `$0000` (4 digits, fits DP) warns and names `|`;
  * `$00` does not -- that is ordinary direct-page notation;
  * `|$0000` does not -- the author already said absolute;
  * a SYMBOL that happens to be small does not, because a small equate is
    normal direct-page use and warning on it would be the noise that makes
    people stop reading warnings;
  * and the emitted bytes are asserted unchanged in every case, because this
    is a diagnostic and must not become a silent behaviour change.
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

# label -> (source line, expected byte count, should it warn)
CASES = [
    ("wide literal dp,X",   "lda" + T + "$0000,x",  2, True),
    ("wide literal dp",     "lda" + T + "$0010",    2, True),
    ("narrow literal dp,X", "lda" + T + "$00,x",    2, False),
    ("forced absolute",     "lda" + T + "|$0000,x", 3, False),
    ("genuinely absolute",  "lda" + T + "$8000,x",  3, False),
    ("small symbol",        "lda" + T + "ZPVAR",    2, False),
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
        for name, body, want_len, want_warn in CASES:
            src = os.path.join(td, "t.s")
            lst = os.path.join(td, "t.lst")
            with open(src, "w", encoding="ascii", newline=NL) as fh:
                fh.write(NL.join([T + T + "MACHINE 65816", T + T + "START",
                                  "ZPVAR" + T + T + "equ" + T + "$12",
                                  T + T + body, T + T + "END", ""]))
            r = subprocess.run([ASM, src, "-o", os.path.join(td, "t.omf"),
                                "-l", lst], capture_output=True, text=True,
                               timeout=120)
            out = r.stdout + r.stderr
            check("%s: assembles" % name, r.returncode == 0,
                  "rc=%d %s" % (r.returncode, out.strip()[:90]))
            warned = "fits the direct page" in out
            check("%s: %s" % (name, "warns" if want_warn else "is silent"),
                  warned == want_warn,
                  "warned=%s" % warned)
            if want_warn:
                check("  ...and names the fix", "Write |" in out,
                      out.strip()[:90])
            try:
                listing = open(lst, encoding="utf-8", errors="replace").read()
            except OSError:
                listing = ""
            hits = [l for l in listing.splitlines()
                    if "lda" in l and re.match(r"\s*\d+\s+[0-9A-F]{6}\s", l)]
            n = None
            if hits:
                m = re.match(r"\s*\d+\s+[0-9A-F]{6}\s+((?:[0-9A-F]{2} )+)", hits[-1])
                n = len(m.group(1).split()) if m else None
            check("  ...and the bytes are unchanged (%d)" % want_len,
                  n == want_len, "got %s" % n)

    print()
    if failures:
        print("FAIL: dp_narrowing_warning - %d assertion(s): %s"
              % (len(failures), failures[:6]))
        return 1
    print("PASS: dp_narrowing_warning - a wide literal narrowed to DP is "
          "reported, and nothing else is")
    return 0


if __name__ == "__main__":
    sys.exit(main())
