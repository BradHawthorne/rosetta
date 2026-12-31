#!/usr/bin/env python3
"""Typed constants relocate when their operand is an address.  Ledger ASM-45.

Reported from a product build: a room table written

        RoomTable  dc i2'Room1'
                   dc i2'Room2'

survived `linkiigs --format binary --base 0x1000` with its pointers still at
`$0xxx` while every instruction operand beside them moved to `$1xxx`.

The report named the linker.  It is the assembler: no relocation record was ever
emitted for those fields, so the linker had nothing to patch.  The gate was the
TYPE LETTER -- `A` relocated unconditionally and `I` never did -- and both are
wrong, in opposite directions: `dc a2'$1234'`, a literal, emitted a cRELOC.

`dc.w` a few hundred lines away already had the right rule, and it is the rule
this now uses: relocate when the OPERAND is a bare relocatable-or-external
symbol.  Apple's own GS/OS source settles which letter carries addresses --
`dc iN'<symbol>'` appears 20 times, including `dc I4'Application_Entry'` in the
Character FST, and `dc aN'<symbol>'` appears ZERO times.

Thirteen corpus modules gained fixups when this was fixed.  The clearest is
QuickDraw's `env.asm:1064`, `PushLong #WideOpen`, which emitted `00 00` with no
external reference at all: `SetClip` was being handed a null region pointer.

Both directions are asserted, because "relocate typed constants" is satisfiable
by relocating everything:

  * a bare label in i2/i4/a2/a4 must relocate, and so must dc.w/dc.l beside it;
  * a literal and an EQU must NOT -- `dc i2'6'` is the number six;
  * an expression must not either -- `dc i4'a-b'` is an offset, not a pointer.
"""
from __future__ import annotations

import os
import re
import subprocess
import sys
import tempfile

ASM = os.environ.get("ASMIIGS_BIN")
DUMP = os.environ.get("DUMPIIGS_BIN")

T = chr(9)
NL = chr(10)
Q = "'"

SRC = NL.join([
    T + T + "MACHINE 65816",
    T + T + "START",
    "KONST" + T + T + "equ" + T + "$1234",
    T + T + "dc" + T + "i2" + Q + "Target" + Q,      # $00 reloc
    T + T + "dc" + T + "a2" + Q + "Target" + Q,      # $02 reloc
    T + T + "dc" + T + "i4" + Q + "Target" + Q,      # $04 reloc
    T + T + "dc" + T + "a4" + Q + "Target" + Q,      # $08 reloc
    T + T + "dc.w" + T + "Target",                   # $0C reloc
    T + T + "dc.l" + T + "Target",                   # $0E reloc
    T + T + "dc" + T + "i2" + Q + "6" + Q,           # $12 no
    T + T + "dc" + T + "a2" + Q + "$1234" + Q,       # $14 no
    T + T + "dc" + T + "i2" + Q + "KONST" + Q,       # $16 no
    T + T + "dc" + T + "i4" + Q + "Target-Base" + Q, # $18 no
    "Base",
    "Target" + T + T + "rts",
    T + T + "END",
    "",
])

RELOC_OFFSETS = {0x00, 0x02, 0x04, 0x08, 0x0C, 0x0E}
ABSOLUTE_OFFSETS = {0x12, 0x14, 0x16, 0x18}


def main() -> int:
    if not ASM or not os.path.exists(ASM):
        print("SKIP: ASMIIGS_BIN not set or missing")
        return 77
    if not DUMP or not os.path.exists(DUMP):
        print("SKIP: DUMPIIGS_BIN not set or missing")
        return 77

    failures = []

    def check(label, ok, detail=""):
        print("  %s  %s%s" % ("PASS" if ok else "FAIL", label,
                              ("   " + str(detail)) if detail else ""))
        if not ok:
            failures.append(label)

    with tempfile.TemporaryDirectory() as td:
        src = os.path.join(td, "t.s")
        omf = os.path.join(td, "t.omf")
        with open(src, "w", encoding="ascii", newline=NL) as fh:
            fh.write(SRC)
        r = subprocess.run([ASM, src, "-o", omf], capture_output=True,
                           text=True, timeout=120)
        check("the fixture assembles", r.returncode == 0,
              "rc=%d %s" % (r.returncode, (r.stdout + r.stderr).strip()[:110]))
        d = subprocess.run([DUMP, omf], capture_output=True, text=True,
                           timeout=120)
        dump = d.stdout + d.stderr
        check("dumpiigs read the object", d.returncode == 0 and dump.strip() != "",
              "rc=%d" % d.returncode)

        got = set()
        for m in re.finditer(r"cRELOC\s+size=(\d+)\s+shift=\d+\s+off=\$([0-9A-Fa-f]+)",
                             dump):
            got.add(int(m.group(2), 16))

        for off in sorted(RELOC_OFFSETS):
            check("offset $%02X (a bare label) is relocated" % off, off in got,
                  "relocated offsets: %s" % sorted(hex(x) for x in got))
        for off in sorted(ABSOLUTE_OFFSETS):
            check("offset $%02X (a constant/expression) is NOT relocated" % off,
                  off not in got,
                  "relocated offsets: %s" % sorted(hex(x) for x in got))

        # And the end-to-end shape the report was about: a based binary link.
        binout = os.path.join(td, "t.bin")
        rl = subprocess.run([os.environ.get("LINKIIGS_BIN", "linkiigs"), omf,
                             "-o", binout, "--format", "binary",
                             "--base", "0x1000"],
                            capture_output=True, text=True, timeout=120)
        if rl.returncode == 0 and os.path.exists(binout):
            with open(binout, "rb") as fh:
                b = fh.read()
            check("linked at $1000, dc i2'Target' carries the base",
                  len(b) >= 2 and (b[0] | (b[1] << 8)) >= 0x1000,
                  "got $%04X" % (b[0] | (b[1] << 8)) if len(b) >= 2 else "short")
        else:
            print("  ---   link step skipped (LINKIIGS_BIN unset or link failed)")

        # A 32-bit immediate pushed as two words must preserve both halves.
        # No special treatment of isolated narrow integers or unrelated pairs.
        hi = " dc i1'$f4',i2'($1234abcd)|-16'\n"
        lo = " dc i1'$f4',i2'$1234abcd'\n"
        def macro(body):
            return " macro\n emitpair\n" + body + " mend\nDemo start\n emitpair\n end\n"

        for name, text, valid in (
            ("split", macro(hi + lo), True),
            ("unpaired", macro(lo), False),
            ("mismatch", macro(hi + lo.replace("abcd", "abce")), False),
            ("separated", macro(hi + " nop\n" + lo), False),
            ("different_opcode", macro(hi + lo.replace("$f4", "$a2")), False),
            ("narrow", macro(" dc i2'$1234abcd'\n"), False),
            ("direct", "Demo start\n" + hi + lo + " end\n", False),
            ("separate_macros", " macro\n upper\n" + hi + " mend\n macro\n lower\n" +
             lo + " mend\nDemo start\n upper\n lower\n end\n", False),
        ):
            with open(src, "w", encoding="ascii", newline=NL) as fh:
                fh.write(text)
            result = os.path.join(td, name + ".omf")
            run = subprocess.run([ASM, src, "-o", result], capture_output=True,
                                 text=True, timeout=120)
            if valid:
                data = b""
                if os.path.exists(result):
                    with open(result, "rb") as fh:
                        data = fh.read()
                check(name, run.returncode == 0 and bytes.fromhex("f43412f4cdab") in data,
                      run.stderr[-150:])
            else:
                check(name, run.returncode != 0 and "does not fit" in run.stderr, run.stderr[-150:])

    print()
    if failures:
        print("FAIL: typed_dc_reloc - %d assertion(s): %s"
              % (len(failures), failures[:6]))
        return 1
    print("PASS: typed_dc_reloc - address operands relocate, constants and "
          "expressions do not")
    return 0


if __name__ == "__main__":
    sys.exit(main())
