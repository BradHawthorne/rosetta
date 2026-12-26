#!/usr/bin/env python3
"""Macro label parameters, empty comparisons and GBL* scope.  Ledger ASM-28.

Three defects found while trying to take `EQUSECT`/`ENDSECT`/`EQUORG`/`EQUDS`
off the macro-engine pin list.  Each is reachable from ordinary ORCA source and
each produced a wrong answer silently.

1. **The label parameter was identified by NAME.**  `macro_has_lab_param`
   compared the first parameter against a hardcoded {lab, lbl, l, label}, so a
   prototype written

        &sectname   EQUSECT  &Value,&propt

   did not have a label parameter as far as the expander was concerned:
   `&sectname` became an ordinary positional parameter and **ate the first
   argument**, leaving `&Value` empty.  The prototype parser already knows which
   parameter came from the label column; it now records that instead of letting
   the name decide.  Measured: `&LEN(&nm)` returned **5** -- `strlen("&nm")`,
   the unsubstituted text -- for both a labelled and an unlabelled call.

2. **A relational operator with an EMPTY left operand was absorbed into the
   token.**  In `extract_cond_token`, a leading `<` that was not an
   addressing-mode prefix fell through to the copy and became part of the
   operand, so `IF &sectname <> '' THEN` with an unset `&sectname` parsed as
   left=`<`, op=`>`, right=`''` -- and answered **true for an empty variable**.
   That is what made `EQUSECT` emit its `EQU` with no label, putting the operand
   in the mnemonic field: `Unknown instruction or macro: E10F6D`.

3. **`GBLA` re-zeroed its variable on every expansion.**  A GBL* declaration
   declares; if the global already exists it keeps its value.  This called
   `seta(name, 0)` unconditionally, so a macro whose body opens with
   `GBLA &CTR` and then increments it emitted **1, 1, 1** for three calls.
   ORCA's own `FillTo`/`EQUSECT` macros guard against it with
   `IF &FINDSYM(&SYSGLOBAL,'EQUSECTPC') = 0 THEN`, which is what a defect
   someone has already met looks like.  And globals now reset per **pass**:
   they must persist across expansions within one, but a global that survives
   into the next speculative layout walk accumulates, and the layout can then
   never converge.

4. **A macro with a SUFFIX parameter never matched at the override site.**
   `&lab EQUDS.&siz &count` is invoked as `EQUDS.W`, and the macro-over-directive
   reclassification looked the mnemonic up VERBATIM -- so `EQUDS.W` found no
   macro of that name and ran the BUILT-IN directive, while bare `EQUDS *` found
   the macro and ran that.  One section, two implementations, two separate
   counters: the built-in advanced its own `equsect_addr` and the macro its own
   `&EQUSECTPC`, so every address after the first suffixed call was wrong.  The
   same verbatim lookup in the label pre-pass pre-defined the label at the PC,
   making the body's `&lab equ ...` a silently ignored MULTIDEF -- which left the
   equate as a LABEL in the enclosing segment, so referencing it emitted an
   INTERSEG relocation against an absolute bank-$E1 hardware address.

5. **The prototype bound its parameters in the wrong ORDER.**  A prototype with
   both a label and a suffix was built as (suffix, lab, ...) while the invocation
   pushes the label argument first and the suffix second.  Every parameter landed
   in the wrong slot, and the last -- `&count` -- was bound to nothing, so
   `EQUDS *` reported ORCA's own "### Error: EQUDS found with invalid operand".

6. **`&I2S` ignored its length and radix arguments.**  ORCA's `&I2S(value,
   length, radix)` takes three; this evaluated the whole comma-separated text as
   one expression and rendered DECIMAL.  `&CONCAT('$',&TRIM(&I2S(&EQUSECTPC,6,1)))`
   therefore built `$14749549` out of $E10F6D -- the decimal digits re-read as
   hex.  A wrong address, silently, from source that assembles clean.

The empty-comparison rule is deliberately narrow -- only the `<>` pair -- and
that is asserted: a first attempt phrased as "operator unless the next character
can begin an operand" cost two corpus modules and nine moved hashes because `*`
was not in the list.  `<label`, `<$12` and `<*-1` must keep working.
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
Q = "'"


def prog(*lines):
    return NL.join([T + T + "MACHINE 65816"] + list(lines) + [T + T + "END", ""])


# --- 1. the label parameter binds positionally -------------------------------
LAB = prog(
    T + T + "MACRO",
    "&nm" + T + T + "LMAC" + T + "&Value",
    T + T + "DC.B" + T + "&LEN(&nm)",
    T + T + "MEND",
    T + T + "START",
    T + T + "LMAC" + T + "$1234",
    "LBL" + T + T + "LMAC" + T + "$1234",
)

# --- 2. an empty variable compares equal to '' -------------------------------
EMPTY = prog(
    T + T + "MACRO",
    "&nm" + T + T + "EMAC" + T + "&Value",
    T + T + "IF " + Q + "&nm" + Q + " <> " + Q + Q + " THEN",
    T + T + "DC.B" + T + "$A1",
    T + T + "ELSE",
    T + T + "DC.B" + T + "$B1",
    T + T + "ENDIF",
    T + T + "IF &nm <> " + Q + Q + " THEN",
    T + T + "DC.B" + T + "$A2",
    T + T + "ELSE",
    T + T + "DC.B" + T + "$B2",
    T + T + "ENDIF",
    T + T + "MEND",
    T + T + "START",
    T + T + "EMAC" + T + "$1234",
)

# ...and with a label, both arms must go the other way.
SET = EMPTY.replace(T + T + "EMAC" + T + "$1234", "LBL" + T + T + "EMAC" + T + "$1234")

# --- 3. GBLA persists across expansions, resets per pass ---------------------
GBL = prog(
    T + T + "MACRO",
    "&nm" + T + T + "BUMP",
    T + T + "GBLA" + T + "&CTR",
    "&CTR" + T + T + "SETA" + T + "&CTR+1",
    T + T + "DC.B" + T + "&CTR",
    T + T + "MEND",
    T + T + "START",
    T + T + "BUMP",
    T + T + "BUMP",
    T + T + "BUMP",
)

# --- 4/5/6. a suffixed macro shadowing a directive ---------------------------
# EQUSECT/EQUDS as ORCA declares them, cut to the parts under test.  The whole
# section must land at $E10F6D: HK at the base, then .W 1 advances 2 and .L 1
# advances 4, so RDA=$E10F6F and RDB=$E10F73.  Against the pre-fix build the
# suffixed calls run the BUILT-IN directive and the values are 0-based.
SUFFIX = prog(
    T + T + "MACRO",
    "&sectname" + T + T + "EQUSECT" + T + "&Value,&propt",
    T + T + "IF &FINDSYM(&SYSGLOBAL," + Q + "EQUSECTPC" + Q + ") = 0 THEN",
    T + T + "GBLA" + T + "&EQUSECTPC",
    T + T + "ENDIF",
    "&EQUSECTPC" + T + "SETA" + T + "&EVAL(&Value)",
    T + T + "MEND",
    T + T + "MACRO",
    "&lab" + T + T + "EQUDS.&siz" + T + "&count",
    T + T + "GBLA" + T + "&EQUSECTPC",
    T + T + "LCLA" + T + "&cnt",
    T + T + "IF &TRIM(&COUNT) = " + Q + "*" + Q + " THEN",
    "&lab" + T + T + "equ " + T + "&CONCAT(" + Q + "$" + Q + ",&TRIM(&I2S(&EQUSECTPC,6,1)))",
    T + T + "ELSE",
    "&cnt" + T + T + "SETA" + T + "&EVAL(&count)",
    T + T + "IF &lab <> " + Q + Q + " THEN",
    "&lab" + T + T + "equ " + T + "&CONCAT(" + Q + "$" + Q + ",&TRIM(&I2S(&EQUSECTPC,6,1)))",
    T + T + "ENDIF",
    T + T + "IF &UC(&siz) = " + Q + "W" + Q + " THEN",
    "&EQUSECTPC" + T + "SETA" + T + "&EQUSECTPC+(2*&cnt)",
    T + T + "ELSEIF &UC(&siz) = " + Q + "L" + Q + " THEN",
    "&EQUSECTPC" + T + "SETA" + T + "&EQUSECTPC+(4*&cnt)",
    T + T + "ENDIF",
    T + T + "ENDIF",
    T + T + "MEND",
    T + T + "START",
    T + T + "EQUSECT" + T + "$E10F6D",
    "HK" + T + T + "EQUDS" + T + "*",
    T + T + "EQUDS.W" + T + "1",
    "RDA" + T + T + "EQUDS.L" + T + "1",
    "RDB" + T + T + "EQUDS.L" + T + "1",
    T + T + "DC.L" + T + "HK",
    T + T + "DC.L" + T + "RDA",
    T + T + "DC.L" + T + "RDB",
    T + T + "STA" + T + "RDA,x",
)

# &I2S(value, length, radix) on its own: radix 1 is hex, a positive length
# right-justifies in spaces (which &TRIM then removes), a negative one
# left-justifies, and a lone argument stays decimal.
I2S = prog(
    T + T + "MACRO",
    "&nm" + T + T + "IMAC",
    T + T + "LCLA" + T + "&v",
    "&v" + T + T + "SETA" + T + "$ABC",
    T + T + "DC.B" + T + "&LEN(&CONCAT(" + Q + "$" + Q + ",&TRIM(&I2S(&v,6,1))))",
    T + T + "DC.B" + T + "&LEN(&I2S(&v,6,1))",
    T + T + "DC.B" + T + "&LEN(&I2S(&v,-6,1))",
    T + T + "DC.B" + T + "&LEN(&I2S(&v))",
    T + T + "MEND",
    T + T + "START",
    T + T + "IMAC",
)


# A suffix parameter on a macro whose name is NOT one of the five compound
# directives the parser hardcodes.  `process_mnemonic` kept `.W` only for
# DC/DS/DCB/EQUDS/DC.P and stripped it from everything else, so `&siz` arrived
# empty and the call looked unsuffixed.  This is the assertion that fails on the
# pre-fix build for a NON-pinned name -- the EQUDS fixture above cannot, because
# EQUDS was pinned to its built-in there and so never reached the macro at all.
USERSUF = prog(
    T + T + "MACRO",
    "&lab" + T + T + "PACK.&siz" + T + "&count",
    T + T + "DC.B" + T + "&LEN(&lab)",
    T + T + "DC.B" + T + "&LEN(&siz)",
    T + T + "DC.B" + T + "&LEN(&count)",
    T + T + "MEND",
    T + T + "START",
    T + T + "PACK.W" + T + "1",
    "LB" + T + T + "PACK.L" + T + "22",
)


# --- the guard: addressing-mode prefixes must still parse -------------------
PREFIX = prog(
    "work" + T + T + "equ" + T + "$12",
    T + T + "MACRO",
    "&nm" + T + T + "PMAC" + T + "&a",
    T + T + "IF &a <> " + Q + Q + " THEN",
    T + T + "DC.B" + T + "$C1",
    T + T + "ELSE",
    T + T + "DC.B" + T + "$C2",
    T + T + "ENDIF",
    T + T + "MEND",
    T + T + "START",
    T + T + "PMAC" + T + "<work",
    T + T + "PMAC" + T + "<$12",
    T + T + "PMAC" + T + "<*",
)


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
        def emitted(name, src):
            p = os.path.join(td, name + ".s")
            lst = os.path.join(td, name + ".lst")
            with open(p, "w", encoding="ascii", newline=NL) as fh:
                fh.write(src)
            r = subprocess.run([ASM, p, "-o", os.path.join(td, name + ".omf"),
                                "-l", lst], capture_output=True, text=True,
                               timeout=120)
            try:
                listing = open(lst, encoding="utf-8", errors="replace").read()
            except OSError:
                listing = ""
            vals = []
            for ln in listing.splitlines():
                m = re.match(r"\s*\d+\s+[0-9A-F]{6}\s+([0-9A-F]{2})\s", ln)
                if m and "DC.B" in ln.upper():
                    vals.append(int(m.group(1), 16))
            return r, vals

        r, v = emitted("lab", LAB)
        check("the label parameter binds positionally (0 then 3)",
              r.returncode == 0 and v == [0, 3],
              "rc=%d got %s" % (r.returncode, v))

        r, v = emitted("empty", EMPTY)
        check("an empty label compares equal to '' in both forms",
              r.returncode == 0 and v == [0xB1, 0xB2],
              "rc=%d got %s" % (r.returncode, [hex(x) for x in v]))

        r, v = emitted("set", SET)
        check("  ...and a set label compares unequal in both",
              r.returncode == 0 and v == [0xA1, 0xA2],
              "rc=%d got %s" % (r.returncode, [hex(x) for x in v]))

        r, v = emitted("gbl", GBL)
        check("GBLA persists across expansions and resets per pass (1 2 3)",
              r.returncode == 0 and v == [1, 2, 3],
              "rc=%d got %s" % (r.returncode, v))

        # 4/5/6.  The suffixed forms must run the MACRO, share ONE counter with
        # the bare form, and render hex -- so the section lands at $E10F6D.
        sp = os.path.join(td, "suffix.s")
        with open(sp, "w", encoding="ascii", newline=NL) as fh:
            fh.write(SUFFIX)
        slst = os.path.join(td, "suffix.lst")
        r = subprocess.run([ASM, sp, "-o", os.path.join(td, "suffix.omf"),
                            "-l", slst], capture_output=True, text=True,
                           timeout=120)
        try:
            listing = open(slst, encoding="utf-8", errors="replace").read()
        except OSError:
            listing = ""
        longs = []
        sta = ""
        for ln in listing.splitlines():
            m = re.match(r"\s*\d+\s+[0-9A-F]{6}\s+((?:[0-9A-F]{2} ){4})", ln)
            if not m:
                continue
            up = ln.upper()
            if "DC.L" in up:
                b = m.group(1).split()
                longs.append(int(b[3] + b[2] + b[1] + b[0], 16))
            elif "STA" in up:
                sta = " ".join(m.group(1).split())

        check("a suffixed macro shadows the directive and shares its counter",
              r.returncode == 0 and longs[:3] == [0xE10F6D, 0xE10F6F, 0xE10F73],
              "rc=%d got %s" % (r.returncode, [hex(x) for x in longs[:3]]))
        # ORCA's own diagnostic: `&count` bound to nothing made `EQUDS *` take
        # the invalid-operand arm.  It must not appear.
        check("  ...and `EQUDS *` is not reported as an invalid operand",
              "invalid operand" not in listing.lower(),
              [l.strip() for l in listing.splitlines()
               if "invalid operand" in l.lower()][:1])
        # A 24-bit equate is ABSOLUTE, so it takes long,X -- the same width the
        # identical value takes when written as a plain EQU.
        check("  ...and a 24-bit equate from the macro takes long,X ($9F)",
              sta.startswith("9F"), "got <%s>" % sta)

        r, v = emitted("usersuf", USERSUF)
        check("a suffix parameter works on a name the parser does NOT hardcode",
              r.returncode == 0 and v == [0, 1, 1, 2, 1, 2],
              "rc=%d got %s (want lab/siz/count = 0,1,1 then 2,1,2)"
              % (r.returncode, v))

        r, v = emitted("i2s", I2S)
        check("&I2S honours radix 1 (hex) and its field width",
              r.returncode == 0 and v == [4, 6, 6, 4],
              "rc=%d got %s (want $ABC -> '$ABC'=4, padded=6, padded=6, "
              "decimal 2748=4)" % (r.returncode, v))

        # The guard on the narrow rule: `<label`, `<$12` and `<*` are operands,
        # not operators, so all three are non-empty and take the THEN arm.
        r, v = emitted("prefix", PREFIX)
        check("addressing-mode prefixes are still operands (<label, <$12, <*)",
              r.returncode == 0 and v == [0xC1, 0xC1, 0xC1],
              "rc=%d got %s" % (r.returncode, [hex(x) for x in v]))

    print()
    if failures:
        print("FAIL: macro_scope - %d assertion(s): %s"
              % (len(failures), failures[:6]))
        return 1
    print("PASS: macro_scope - label parameters, empty comparisons and GBL* "
          "scope all behave")
    return 0


if __name__ == "__main__":
    sys.exit(main())
