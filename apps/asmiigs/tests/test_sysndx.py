#!/usr/bin/env python3
"""&SYSNDX is the per-expansion unique index.  Ledger GSOS61-47.

MPW and ORCA increment the system index once per macro invocation.  Every
&SYSNDX and &SYSCNT in that invocation sees the same number, and the next
invocation sees the next number.  The index is the pass-local expansion id,
so pass 1 and pass 2 agree.

Before the fix, &SYSNDX was not a name the preprocessor knew, so the text
survived into the label and the operand.  &SYSCNT existed and stayed at 1
for every expansion, because nothing stored the expansion id into it.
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


def prog(*lines):
    return NL.join([T + T + "MACHINE 65816"] + list(lines) + [T + T + "END", ""])


# Two calls.  Each body mentions the index twice (label and DC.B) and also
# names &SYSCNT, which must be the same slot.
SEQ = prog(
    T + T + "MACRO",
    "&lab" + T + T + "MARK",
    "Mark&SYSNDX" + T + "ANOP",
    T + T + "DC.B" + T + "&SYSNDX",
    T + T + "DC.B" + T + "&SYSCNT",
    T + T + "DC.B" + T + "&LEN(&CONCAT('fake',&SYSNDX,'.b'))",
    T + T + "MEND",
    T + T + "START",
    T + T + "MARK",
    T + T + "MARK",
)

# Outer is expansion 1.  The nested call is expansion 2.  The line after
# the nested call must still see Outer's index.
NEST = prog(
    T + T + "MACRO",
    T + T + "INNER",
    T + T + "DC.B" + T + "&SYSNDX",
    T + T + "MEND",
    T + T + "MACRO",
    T + T + "OUTER",
    T + T + "DC.B" + T + "&SYSNDX",
    T + T + "INNER",
    T + T + "DC.B" + T + "&SYSNDX",
    T + T + "MEND",
    T + T + "START",
    T + T + "OUTER",
)


def dc_bytes(listing):
    vals = []
    for ln in listing.splitlines():
        m = re.match(r"\s*\d+\s+[0-9A-F]{6}\s+([0-9A-F]{2})\s", ln)
        if m and "DC.B" in ln.upper():
            vals.append(int(m.group(1), 16))
    return vals


def assemble(td, name, src, env):
    p = os.path.join(td, name + ".s")
    lst = os.path.join(td, name + ".lst")
    with open(p, "w", encoding="ascii", newline=NL) as fh:
        fh.write(src)
    r = subprocess.run(
        [ASM, p, "-o", os.path.join(td, name + ".omf"), "-l", lst],
        capture_output=True, text=True, timeout=120, env=env,
    )
    try:
        listing = open(lst, encoding="utf-8", errors="replace").read()
    except OSError:
        listing = ""
    return r, listing


def main() -> int:
    if not ASM or not os.path.exists(ASM):
        print("SKIP: ASMIIGS_BIN not set or missing")
        return 77

    failures = []

    def check(label, ok, detail=""):
        print("  %s  %s%s" % (
            "PASS" if ok else "FAIL", label,
            ("   " + str(detail)) if detail else ""))
        if not ok:
            failures.append(label)

    base = os.environ.copy()
    base.pop("ROSETTA_MACRO_REENTRANT", None)

    with tempfile.TemporaryDirectory() as td:
        r, listing = assemble(td, "seq", SEQ, base)
        vals = dc_bytes(listing)
        # Per call: index, the same index via &SYSCNT, length of 'fakeN.b' (7).
        check("two expansions emit 1 then 2, and &SYSCNT matches &SYSNDX",
              r.returncode == 0 and vals == [1, 1, 7, 2, 2, 7],
              "rc=%d got %s" % (r.returncode, vals))
        up = listing.upper()
        check("the two label forms are Mark1 and Mark2",
              "MARK1" in up and "MARK2" in up and "MARK&SYSNDX" not in up,
              "MARK1=%s MARK2=%s raw=%s" % (
                  "MARK1" in up, "MARK2" in up, "MARK&SYSNDX" in up))

        r, listing = assemble(td, "nest", NEST, base)
        vals = dc_bytes(listing)
        check("a nested call keeps the parent's index (1, 2, 1)",
              r.returncode == 0 and vals == [1, 2, 1],
              "rc=%d got %s" % (r.returncode, vals))

    print()
    if failures:
        print("FAIL: sysndx - %d assertion(s): %s" % (len(failures), failures))
        return 1
    print("PASS: sysndx - &SYSNDX is one index per expansion")
    return 0


if __name__ == "__main__":
    sys.exit(main())
