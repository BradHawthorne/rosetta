#!/usr/bin/env python3
"""`SETC` holds a character VALUE, and `SETA` evaluates a substituted operand.
Ledger ASM-28.

Two defects in the macro engine's assignment directives, both silent.

**`SETC` stored a character literal WITH its delimiters.**  In ORCA a character
value does not carry its quotes: `&val SETC '0'` holds the one character `0`, so
`DCB.B &n,&val` fills with the NUMBER zero.  Storing `'0'` verbatim made the
operand a character literal and the fill came out `$30`.  Worse, the same
substitution reaches operands where a quoted string is not a literal at all --
GS/OS `ace.asm` builds addressing modes this way, and

    ora  'New3BExpIPoint',x

assembled as `1F 74 6E 69`: opcode `ORA long,X` with the operand bytes taken
from the STRING'S OWN ASCII (`t`, `n`, `i`).  A label reference became a
24-bit address made of its own characters, with rc 0.  It should be, and now
is, `1D 22 04` -- `ORA abs,X` at the label's real address.

**`SETA` evaluated its operand RAW while `SETC` substituted first.**  So a
`&`-function on the right of a `SETA` reached an evaluator that knows arithmetic
and nothing else, and produced 0.  That is the last link in GS/OS `FillTo`:

    &PCadrs SETA *-Rel~Org+Bnk~Org      -- worked
    &Here   SETC &I2S(&PCAdrs)          -- worked
    &expr   SETC &CONCAT('(',&Addr,')','-',&Here)
    &PCadrs SETA &EVAL(&expr)           -- 0

so `DCB.B &PCadrs,&val` emitted nothing.  Every other link in that chain had
already been fixed, which made the whole macro read as though none of them had.

The `FillTo` shape is reproduced here in full rather than in pieces, because
each piece worked in isolation -- that is precisely what made the defect hard to
place.
"""
from __future__ import annotations

import os
import re
import subprocess
import sys
import tempfile

ASM = os.environ.get("ASMIIGS_BIN")

T = "\t"

# The GS/OS FillTo macro, verbatim in shape but under a different NAME:
# `FILLTO` is one of the five names pinned to asmiigs's built-in
# (`asm_directive_macro_engine_gap`), so calling it that would exercise the
# built-in and prove nothing about the macro engine.  The shape is what matters:
# a defaulted character parameter, the PC captured through SETA, rendered with
# &I2S, concatenated into an expression, and evaluated back into a number that
# drives DCB.B.
FILLTO = "\n".join([
    T + T + "MACRO" + T,
    T + T + "PadTo" + T + "&Addr,&Value",
    T + T + "LCLA" + T + "&PCadrs",
    T + T + "LCLC" + T + "&Here",
    T + T + "LCLC" + T + "&expr",
    T + T + "LCLC" + T + "&val",
    T + T + "IF &TRIM(&Value) = '' THEN",
    "&val" + T + T + "SETC" + T + "'0'",
    T + T + "ELSE",
    "&Val" + T + T + "SETC" + T + "&Value",
    T + T + "ENDIF",
    "&PCadrs" + T + T + "SETA" + T + "*-Rel~Org+Bnk~Org",
    "&Here" + T + T + "SETC" + T + "&I2S(&PCAdrs)",
    "&expr" + T + T + "SETC" + T + "&CONCAT('(',&Addr,')','-',&Here)",
    "&PCadrs" + T + T + "SETA" + T + "&EVAL(&expr)",
    T + "IF &PCadrs > 0 THEN",
    T + T + "DCB.B" + T + "&PCadrs,&val",
    T + "ENDIF",
    T + T + "MEND",
])

SRC = "\n".join([
    FILLTO, "",
    T + T + "MACHINE 65816",
    "Rel~Org" + T + "EQU" + T + "0",
    "Bnk~Org" + T + "EQU" + T + "0",
    T + T + "START",
    T + T + "nop",
    T + T + "nop",
    T + T + "nop",
    T + "PadTo $10",
    "marker" + T + "dc.b $AA",
    T + T + "END",
    "",
])

# A SETC'd label name used as an addressing-mode operand: the ace.asm shape.
# There the name is stored QUOTED -- `&NewExpIPoint SETC 'New3BExpIPoint'` --
# and later used as `ora &NewExpIPoint,x`.  Keeping the quotes turns a label
# reference into a 24-bit address built from the name's own ASCII.
ADDR_SRC = "\n".join([
    T + T + "MACRO" + T,
    T + T + "UseIt" + T + "&Sym",
    T + T + "LCLC" + T + "&n",
    "&n" + T + T + "SETC" + T + "'&Sym'",
    T + T + "ora" + T + "&n,x",
    T + T + "MEND",
    "",
    T + T + "MACHINE 65816",
    T + T + "LONGA OFF",
    T + T + "LONGI OFF",
    T + T + "START",
    T + T + "nop",
    "TheLabel" + T + "dc.b 0",
    T + "UseIt TheLabel",
    T + T + "END",
    "",
])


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

    def build(td, name, text):
        s = os.path.join(td, name + ".s")
        with open(s, "w", encoding="ascii", newline="\n") as fh:
            fh.write(text)
        lst = os.path.join(td, name + ".lst")
        r = subprocess.run([ASM, s, "-o", os.path.join(td, name + ".omf"),
                            "-l", lst], capture_output=True, text=True,
                           timeout=120)
        try:
            listing = open(lst, encoding="utf-8", errors="replace").read()
        except OSError:
            listing = ""
        return r, listing

    with tempfile.TemporaryDirectory() as td:
        r, listing = build(td, "fillto", SRC)
        out = r.stdout + r.stderr
        check("the FillTo fixture assembles", r.returncode == 0,
              "rc=%d %s" % (r.returncode, out[:200]))

        # The whole point: the fill must happen, with the right count and the
        # right byte, and the label after it must land on the requested address.
        dcb = [l for l in listing.splitlines()
               if re.search(r"DCB\.B", l, re.I)
               and re.match(r"\s*\d+\s+[0-9A-F]{6}\s", l)]
        check("the fill is emitted at all", bool(dcb),
              "" if dcb else "SETA did not evaluate &EVAL(&expr)")
        if dcb:
            m = re.search(r"DCB\.B\s+(\d+)\s*,\s*(\S+)", dcb[-1])
            check("the fill count is computed (13 = $10 - 3)",
                  bool(m) and m.group(1) == "13", m.group(1) if m else dcb[-1])
            check("the default fill byte is 0, not the character '0'",
                  bool(m) and m.group(2).rstrip("'\"") in ("0", "$0", "$00"),
                  m.group(2) if m else "")
        marker = [l for l in listing.splitlines()
                  if "dc.b $AA" in l and re.match(r"\s*\d+\s+[0-9A-F]{6}\s", l)]
        addr = (re.match(r"\s*\d+\s+([0-9A-F]{6})", marker[-1]).group(1)
                if marker else None)
        check("the label after the fill lands on $000010", addr == "000010", addr)

        # The ace.asm shape: a SETC'd symbol name must stay a symbol.
        r2, listing2 = build(td, "addr", ADDR_SRC)
        check("the addressing-mode fixture assembles", r2.returncode == 0,
              "rc=%d %s" % (r2.returncode, (r2.stdout + r2.stderr)[:200]))
        ora = [l for l in listing2.splitlines()
               if re.search(r"\bora\b", l, re.I)
               and re.match(r"\s*\d+\s+[0-9A-F]{6}\s", l)]
        got = ora[-1].split(None, 2)[2][:8].strip() if ora else ""
        check("a SETC'd label is an ADDRESS, not its own ASCII",
              got.startswith("1D"), got if got.startswith("1D") else "%s -- 1F is ORA long,X on the string's own bytes" % got)

    print()
    if failures:
        print("FAIL: macro_setc_seta - %d assertion(s): %s"
              % (len(failures), failures[:6]))
        return 1
    print("PASS: macro_setc_seta - SETC holds a value, SETA substitutes first")
    return 0


if __name__ == "__main__":
    sys.exit(main())
