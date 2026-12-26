#!/usr/bin/env python3
"""`&LEN(&param)` is the length of the parameter's value; `&LEN('lit')` of a literal.

First-principles unit A2 (DCI `&LEN` of a macro argument).

The contract is in Apple's own macro (GSFirmware/Firmware.macros.aii, DCI):

    &slen SETA &LEN(&string)
    IF &slen > 3 THEN
        DC.B &CONCAT(&string[1:&slen-2],'''')     ; chars 1..len-2 ...
        DC.B &CONCAT('''',&string[&slen-1:2])     ; ... and the last two
    ELSEIF &slen = 3 THEN
        DC.B &string                              ; 1 byte string + 2 delimiters

and the sibling macros that subtract the delimiters back out
(`dc.w (&len(&string)-2) ;must allow for string delimiters`).  A macro parameter
holds the text of its actual argument, delimiters included, so `&LEN(&string)`
for `DCI 'Hello'` is 7.  The old code substituted `&string` first and then
measured the result, and a result that began with a quote was measured INSIDE the
quotes: 5.  The substring bounds then cut `'Hell` and `o'` wrongly, the CONCAT
quote-closing produced an unterminated string, and Monitor failed with
"DB string: unterminated string literal".

The rule is one rule: the length of a variable's value is the length of the value
the variable holds.  A QUOTED LITERAL has no value but its characters
(`dcb.b 31-&len('CONSOLE'),' '` pads 24 blanks, so `&len('CONSOLE')` is 7).  An
ORCA-policy parameter holds the decoded characters (5) -- unchanged.
"""
from __future__ import annotations

import os
import subprocess
import sys
import tempfile

ASM = os.environ.get("ASMIIGS_BIN")

M1 = (" MACRO\n M1 &string\n LCLA &slen\n&slen SETA &LEN(&string)\n"
      " DC.W &slen\n MEND\n")

# GSFirmware/Firmware.macros.aii, verbatim apart from the leading blanks.
DCI = """\
 MACRO
 DCI &string
 LCLA &slen
 LCLC &msbset
 LCLC &sset
&sset SETC &SETTING('STRING')
&msbset SETC &SETTING('MSB')
&slen SETA &LEN(&string)
 STRING ASIS
 IF &slen > 3 THEN
 MSB OFF
 DC.B &CONCAT(&string[1:&slen-2],'''')
 MSB ON
 DC.B &CONCAT('''',&string[&slen-1:2])
 ELSEIF &slen = 3 THEN
 MSB ON
 DC.B &string ; 1 byte string + 2 delimiters
 ELSE
 WRITELN '### DCI string argument too short: string =>',&string
 ENDIF
 MSB &msbset
 STRING &sset
 MEND
"""


def main() -> int:
    if not ASM or not os.path.exists(ASM):
        print("SKIP: ASMIIGS_BIN not set or missing")
        return 77
    failures = []

    def check(label, ok, detail=""):
        print("  %s  %s%s" % ("PASS" if ok else "FAIL", label,
                              ("   " + detail) if detail else ""))
        if not ok:
            failures.append(label)

    with tempfile.TemporaryDirectory(prefix="rosetta-macro-len-") as td:
        def run(name, defs, body, want, flags=()):
            src = os.path.join(td, name + ".s")
            out = os.path.join(td, name + ".bin")
            if os.path.exists(out):
                os.remove(out)
            with open(src, "w", encoding="ascii", newline="\n") as fh:
                fh.write(" MACHINE 65816\n" + defs + "Probe PROC\n" + body + " ENDP\n")
            r = subprocess.run([ASM, src, "--format", "bin", "-o", out, *flags],
                               capture_output=True, text=True, errors="replace",
                               timeout=60)
            got = open(out, "rb").read() if os.path.exists(out) else None
            msg = (r.stdout + r.stderr).strip()
            check(name, r.returncode == 0 and got == want,
                  "rc=%d want=%s got=%s %s" % (
                      r.returncode, want.hex(" "),
                      got.hex(" ") if got is not None else "none",
                      "" if r.returncode == 0 else msg[-160:]))

        w = lambda *v: b"".join(x.to_bytes(2, "little") for x in v)

        # The parameter keeps its delimiters.
        run("param_quoted_is_7", M1, " M1 'Hello'\n", w(7))
        run("param_unquoted_is_3", M1, " M1 abc\n", w(3))
        run("param_two_char_quoted_is_4", M1, " M1 'Hi'\n", w(4))
        run("param_explicit_MPW_policy", " _MACRO_ARGS MPW\n" + M1, " M1 'Hello'\n", w(7))
        # An ORCA-policy parameter holds the decoded characters: unchanged.
        run("param_ORCA_policy_is_5", " _MACRO_ARGS ORCA\n" + M1, " M1 'Hello'\n", w(5))
        # The idiom that subtracts the delimiters back out.
        run("param_minus_2_is_5",
            " MACRO\n M2 &s\n DC.W &LEN(&s)-2\n MEND\n", " M2 'Hello'\n", w(5))
        run("param_in_dcb_count",
            " MACRO\n M3 &s\n DCB.B 10-(&LEN(&s)-2),$20\n MEND\n", " M3 'Hello'\n",
            b" " * 5)

        # A quoted LITERAL has the value of its characters.
        run("literal_is_7", "", " DC.W &LEN('CONSOLE')\n", w(7))
        run("literal_pads_31", "", " DCB.B 31-&LEN('CONSOLE'),$20\n", b" " * 24)
        run("literal_inside_macro",
            " MACRO\n M4\n DC.W &LEN('CONSOLE')\n MEND\n", " M4\n", w(7))
        # A character VARIABLE holds characters, not delimiters.
        run("setc_variable_is_3",
            " MACRO\n M5\n LCLC &v\n&v SETC 'abc'\n DC.W &LEN(&v)\n MEND\n", " M5\n",
            w(3))

        # Two more rules DCI depends on, each pinned on its own.
        # `&v[start:length]`: `length` characters from `start` (not an end
        # position: `[2:3]` of 'Hello' is `Hel`, 3 characters, not `He`).
        run("substring_start_length",
            " MACRO\n M6 &s\n DC.W &LEN(&s[2:3])\n MEND\n", " M6 'Hello'\n", w(3))
        run("substring_to_end",
            " MACRO\n M6 &s\n DC.W &LEN(&s[2:255])\n MEND\n", " M6 'Hello'\n", w(6))
        run("substring_one_char",
            " MACRO\n M7 &s\n DC.W &LEN(&s[2:1])\n MEND\n", " M7 'Hello'\n", w(1))
        # A doubled delimiter in a quoted literal is ONE character, so
        # &CONCAT('x','''') is the two characters x' (it was three).
        run("concat_doubled_quote_is_one_char",
            " MACRO\n M8\n DC.W &LEN(&CONCAT('x',''''))\n MEND\n", " M8\n", w(2))
        run("concat_plain_literals_unchanged",
            " MACRO\n M9\n DC.W &LEN(&CONCAT('ab','cd'))\n MEND\n", " M9\n", w(4))

        # The consumer: Apple's DCI, byte for byte.
        run("DCI_1_char", DCI, " DCI 'A'\n", bytes([0xC1]))
        run("DCI_2_char", DCI, " DCI 'AB'\n", bytes([0x41, 0xC2]))
        run("DCI_3_char", DCI, " DCI 'ABC'\n", bytes([0x41, 0x42, 0xC3]))
        run("DCI_5_char", DCI, " DCI 'Hello'\n", bytes([0x48, 0x65, 0x6C, 0x6C, 0xEF]))

    print()
    if failures:
        print("FAIL: macro_len_param - %d assertion(s)" % len(failures))
        return 1
    print("PASS: macro_len_param")
    return 0


if __name__ == "__main__":
    sys.exit(main())