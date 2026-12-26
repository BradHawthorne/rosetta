#!/usr/bin/env python3
"""Mac OS Roman letters are letters in a label.  ASM-62.

ORCA/M's SALID table (Forml.asm) classes 56 bytes above $7F as alphabetic,
the accented Latin letters and Greek-looking symbols of Mac OS Roman, and
ORCA/C's charKinds (Table.asm) takes those and 17 more: the capitals and
dotless i that later Mac OS Roman put at $D9, $E5-$EF and $F1-$F5.  asmiigs
classed every byte above $7F as nothing, so `\\x80 GEQU 3` was "Expected
mnemonic or directive", and a C program ORCA/C compiles -- its conformance
test C24.0.3 names variables this way -- could not be assembled.

The assertions are on the object's BYTES, not the exit code:
  * A-umlaut ($80) and a-umlaut ($8A) are two names with two values: the
    case-insensitive fold covers a-z only, as ORCA/M's SHIFT does;
  * `\\x80\\xB32` is A-umlaut >= 2: $B3 is the mac_roman glyph, not a letter;
  * a segment named r(e-acute)sum(e-acute) carries those bytes in its name;
  * $F5 (dotless i), one of ORCA/C's 17, is a letter;
  * $A9 (copyright) is not, and stays an error as a label.
"""
from __future__ import annotations

import argparse
import os
import subprocess
import sys
import tempfile

SRC = (b"         MACHINE 65816\n"
       b"\x80       GEQU 3\n"
       b"\x8a       GEQU 5\n"
       b"x\xf5      GEQU 7\n"
       b"SEGA     START\n"
       b"         DC   I2'\x80'\n"
       b"         DC   I2'\x8a'\n"
       b"         DC   I2'\x80\xb32'\n"
       b"         DC   I2'x\xf5'\n"
       b"         JSL  r\x8esum\x8e\n"
       b"         RTL\n"
       b"         END\n"
       b"r\x8esum\x8e   START\n"
       b"         RTL\n"
       b"         END\n")

# The twin check: the same program with ASCII names must give the same
# records.  A name the definition side and the reference side classed
# differently was defined under one scope key and looked up under another,
# and `LDA \x80` came back as a constant 0 with no relocation; `JSL` to a
# segment named that way got no INTERSEG.
TWIN = (b"         MACHINE 65816\n"
        b"DAT      START\n"
        b"%(a)s       DC   I2'1'\n"
        b"         END\n"
        b"G        START\n"
        b"         LDA  %(a)s\n"
        b"         JSL  %(r)s\n"
        b"         RTL\n"
        b"         END\n"
        b"%(r)s       START\n"
        b"         RTL\n"
        b"         END\n")
MAC = {b"a": b"\x80\x8a", b"r": b"r\x8e"}
ASCII = {b"a": b"Aa", b"r": b"rE"}

BAD = (b"         MACHINE 65816\n"
       b"\xa9x      GEQU 1\n"
       b"SEGA     START\n"
       b"         RTL\n"
       b"         END\n")


def run(cmd):
    return subprocess.run(cmd, capture_output=True, timeout=180)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--dumpiigs", required=True)
    args = ap.parse_args()

    fails = []
    with tempfile.TemporaryDirectory() as td:
        s = os.path.join(td, "mr.s")
        o = os.path.join(td, "mr.omf")
        with open(s, "wb") as fh:
            fh.write(SRC)
        a = run([args.asmiigs, s, "-o", o])
        if a.returncode != 0:
            fails.append("Mac OS Roman labels did not assemble: %r"
                         % (a.stdout + a.stderr)[-300:])
        else:
            obj = open(o, "rb").read()
            # 3, 5, (3 >= 2) = 1, 7: the first four words of SEGA's data
            data = bytes([3, 0, 5, 0, 1, 0, 7, 0])
            if data not in obj:
                fails.append("SEGA's words are not 3, 5, 1, 7: A-umlaut and "
                             "a-umlaut were folded, or $B3 was read as a letter")
            if b"\x06r\x8esum\x8e" not in obj:
                fails.append("no name r(e-acute)sum(e-acute) in the object")

        dumps = {}
        for tag, names in (("mac", MAC), ("ascii", ASCII)):
            st = os.path.join(td, tag + ".s")
            ot = os.path.join(td, tag + ".omf")
            with open(st, "wb") as fh:
                fh.write(TWIN % names)
            r = run([args.asmiigs, st, "-o", ot])
            if r.returncode != 0:
                fails.append("%s twin did not assemble" % tag)
                continue
            d = run([args.dumpiigs, ot]).stdout
            for k in (b"a", b"r"):
                d = d.replace(names[k], b"<" + k + b">")
            dumps[tag] = [ln.strip() for ln in d.splitlines()[1:] if ln.strip()]
        if len(dumps) == 2 and dumps["mac"] != dumps["ascii"]:
            fails.append("Mac OS Roman names gave different records from their "
                         "ASCII twins:\n  mac:   %r\n  ascii: %r"
                         % (dumps["mac"], dumps["ascii"]))
        if "ascii" in dumps and not any(b"INTERSEG" in ln for ln in dumps["ascii"]):
            fails.append("the ASCII twin has no INTERSEG: the control is broken")

        s2 = os.path.join(td, "bad.s")
        with open(s2, "wb") as fh:
            fh.write(BAD)
        b = run([args.asmiigs, s2, "-o", os.path.join(td, "bad.omf")])
        if b.returncode == 0:
            fails.append("$A9 (copyright) was accepted as a label start")

    if fails:
        for f in fails:
            print("FAIL:", f)
        return 1
    print("asmiigs Mac OS Roman labels: PASS")
    return 0


if __name__ == "__main__":
    sys.exit(main())
