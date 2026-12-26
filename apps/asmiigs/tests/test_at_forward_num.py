#!/usr/bin/env python3
"""`@<digits>` is a label when its scope defines it - before OR after the use.

First-principles unit: the forward `@N` reference question (ROSETTA_ATLOCAL_NUM).

`@10` is lexically ambiguous (ORCA octal literal vs @-local label).  The rule is
"a label of that name in the current @ scope is authoritative; otherwise it is an
octal literal", and a token's meaning must not depend on which pass reads it.  It
used to: pass 1 sees a FORWARD label as not yet defined, read `bcc @10` as octal 8
(target address 8), sized the branch as out of range and expanded it, and every
later pass kept that size - the branch came out 5 bytes instead of 2 and the
whole routine shifted.  Also, `@5_2` is one identifier lexeme (not octal `@5`
followed by junk).  An unbound all-octal token is still the octal literal, and a
label in ANOTHER scope does not capture it.

Flat (file-scope, no PROC) code is the same: its @ locals used to be bare
globals, so a forward `bcc @1` was read as octal and branched to address 1
(GSToolbox/Sound/EndCall.aii: `90 FB` instead of `90 03`), a named forward
`bcc @a` stayed a 5-byte expansion, and two routines reusing `@1` collided.
"""
from __future__ import annotations

import os
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "scripts"))
from corpus_roundtrip import segment_code  # noqa: E402

ASM = os.environ.get("ASMIIGS_BIN")
HEAD = "\tmachine m65816\n\tlonga on\n\tlongi on\n"

SRC = HEAD + """\
Main\tPROC
\tds\t300
\tbcc\t@10
\tnop
@10\trol\ta
\tbra\t@5_2
\tnop
@5_2\trts
\tdc.b\t@77
\tbne\t@07
\tnop
@07\tdc.b\t$AA
\tENDP
Other\tPROC
\tdc.b\t@10
\tdc.b\t@7
\tENDP
\tEND
"""
# Main (after the 300 filler bytes): bcc +1 over nop, rol a, bra +1 over nop, rts,
#   dc.b @77 (unbound-by-label: octal 63 = $3F), bne +1 over nop, @07 label = dc.b $AA.
# Other: @10 is Main's label, not Other's -> octal 8; @7 -> octal 7.
WANT_MAIN = bytes.fromhex("90 01 EA 2A 80 01 EA 60 3F D0 01 EA AA")
WANT_OTHER = bytes.fromhex("08 07")

# File-scope code, no PROC (EndCall.aii shape).
FLAT = HEAD + """\
Endcall
\ttya
\tcmp\t#1
\tbcc\t@1
\tora\t#$1234
@1
\trtl
\tEND
"""
WANT_FLAT = bytes.fromhex("98 C9 01 00 90 03 09 34 12 6B")
FLAT_NAMED = FLAT.replace("@1", "@a")
FLAT_REUSE = HEAD + """\
First
\tbne\t@1
\tnop
@1\trts
Second
\tbne\t@1
\tnop
@1\trts
\tEND
"""
WANT_REUSE = bytes.fromhex("D0 01 EA 60 D0 01 EA 60")
# `@N EQU *` is an @ label too (ROM source style): its forward reference must
# see the settled position, in flat code exactly as inside a PROC.
FLAT_EQU = HEAD + "Main\n\tbcs\t@2\n\ttrb\t$1234\n@2\tequ\t*\n\trts\n\tEND\n"
FLAT_EQU_NAMED = FLAT_EQU.replace("@2", "@a")
WANT_EQU = bytes.fromhex("B0 03 1C 34 12 60")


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

    with tempfile.TemporaryDirectory(prefix="rosetta-at-fwd-") as td:
        src = os.path.join(td, "f.s")
        omf = os.path.join(td, "f.omf")
        with open(src, "w", encoding="ascii", newline="\n") as fh:
            fh.write(SRC)
        env = dict(os.environ)
        env.pop("ROSETTA_ATLOCAL_NUM", None)
        r = subprocess.run([ASM, src, "-o", omf], capture_output=True, text=True,
                           errors="replace", timeout=60, env=env)
        text = (r.stdout + r.stderr).strip()
        check("assembles", r.returncode == 0 and os.path.exists(omf),
              "rc=%d %s" % (r.returncode, text[-200:]))
        check("no warning", "arning" not in text, text[-200:])
        segs = segment_code(omf) if r.returncode == 0 and os.path.exists(omf) else []
        by = {n.upper(): c for n, c in segs}
        main_code = by.get("MAIN")
        tail = main_code[300:] if main_code is not None else None
        check("Main: forward @10/@5_2 labels, @77 octal, bne @07",
              tail == WANT_MAIN,
              "want %s got %s" % (WANT_MAIN.hex(" ").upper(),
                                  tail.hex(" ").upper() if tail is not None else "missing"))
        other = by.get("OTHER")
        check("Other: a label in another scope does not capture @10",
              other == WANT_OTHER,
              "want %s got %s" % (WANT_OTHER.hex(" ").upper(),
                                  other.hex(" ").upper() if other is not None else "missing"))

        # The old ROSETTA_ATLOCAL_NUM switch ("@digits is always a label") is gone:
        # setting it must change nothing, in particular `@77` stays octal 63.
        env2 = dict(env)
        env2["ROSETTA_ATLOCAL_NUM"] = "1"
        omf2 = os.path.join(td, "f2.omf")
        r2 = subprocess.run([ASM, src, "-o", omf2], capture_output=True, text=True,
                            errors="replace", timeout=60, env=env2)
        by2 = {n.upper(): c for n, c in segment_code(omf2)} if r2.returncode == 0 and os.path.exists(omf2) else {}
        check("retired ROSETTA_ATLOCAL_NUM=1 changes nothing",
              by2.get("MAIN") == main_code and by2.get("OTHER") == other,
              "rc=%d" % r2.returncode)

        for name, text, want in (
                ("flat: forward @1 over an ORA", FLAT, WANT_FLAT),
                ("flat: forward named @a stays short", FLAT_NAMED, WANT_FLAT),
                ("flat: @1 reused by two routines", FLAT_REUSE, WANT_REUSE),
                ("flat: forward @2 over `@2 equ *`", FLAT_EQU, WANT_EQU),
                ("flat: forward @a over `@a equ *`", FLAT_EQU_NAMED, WANT_EQU)):
            fs = os.path.join(td, "flat.s")
            fo = os.path.join(td, "flat.omf")
            if os.path.exists(fo):
                os.remove(fo)
            with open(fs, "w", encoding="ascii", newline="\n") as fh:
                fh.write(text)
            rr = subprocess.run([ASM, fs, "-o", fo], capture_output=True, text=True,
                                errors="replace", timeout=60, env=env)
            got = b"".join(c for _, c in segment_code(fo)) if rr.returncode == 0 and os.path.exists(fo) else None
            check(name, got == want and "arning" not in rr.stdout + rr.stderr,
                  "want %s got %s %s" % (want.hex(" ").upper(),
                                         got.hex(" ").upper() if got is not None else "missing",
                                         (rr.stdout + rr.stderr).strip()[-120:]))

    print()
    if failures:
        print("FAIL: at_forward_num - %d assertion(s)" % len(failures))
        return 1
    print("PASS: at_forward_num")
    return 0


if __name__ == "__main__":
    sys.exit(main())
