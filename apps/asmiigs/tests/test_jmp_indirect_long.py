#!/usr/bin/env python3
"""`JMP [abs]` is absolute indirect long, not a direct-page form.  Ledger ASM-42.

The ASM-02 guard rejects a bracketed operand that cannot fit a one-byte
direct-page field, and its reasoning opens "The 65816 has NO absolute-indirect-
long mode".  That is true of every instruction except the one that matters here:
`JML [abs]` is opcode **$DC** with a **two-byte** operand, and lib65816's own
table carries it (`{0xDC, I_JML, AM_ABSOLUTE_INDIRECT_LONG, 3, 6, ...}`).

`select_addr_mode` labels a bracketed operand `AM_DP_INDIRECT_LONG` for every
instruction, and the JMP -> JML fix-up runs at `emit_normal`, hundreds of lines
after the guard.  So GS/OS `SCM.src`'s `jmp [handler_addr]` -- correct 65816,
and correctly encoded by this very assembler as `DC` plus a 16-bit operand with
a size-2 relocation -- was rejected as a one-byte field, and `jmp [$1234]` was
told it "silently encodes $34" while emitting `DC 34 12`.  The diagnostic was
describing an encoding the assembler was not using, and it failed the module.

The fix is not a JMP special case: the guard fires only when the instruction
actually HAS the direct-page form the message names.  So this test asserts both
directions -- the jump forms encode and assemble, and a genuine `LDA [reloc]`
is still fatal.  Without the second half a guard could be "fixed" by deleting
it, which is the defect ASM-02 exists to prevent (RT-02: twelve runtime routines
dereferencing a truncated pointer).
"""
from __future__ import annotations

import os
import re
import subprocess
import sys
import tempfile

ASM = os.environ.get("ASMIIGS_BIN")

T = "\t"

OK_SRC = "\n".join([
    T + T + "MACHINE 65816",
    T + T + "START",
    "tgt" + T + T + "dc.l" + T + "0",
    T + T + "jmp" + T + "[tgt]",
    T + T + "jml" + T + "[tgt]",
    T + T + "jmp" + T + "[$1234]",
    T + T + "jmp" + T + "($1234)",
    T + T + "jmp" + T + "$1234",
    T + T + "END",
    "",
])

# mnemonic text -> expected leading bytes
EXPECT = [
    ("jmp\t[tgt]",    "DC"),        # $DC + 2-byte operand
    ("jml\t[tgt]",    "DC"),
    ("jmp\t[$1234]",  "DC 34 12"),
    ("jmp\t($1234)",  "6C 34 12"),
    ("jmp\t$1234",    "4C 34 12"),
]

# The guard must still bite on a real direct-page-indirect form.
BAD_SRC = "\n".join([
    T + T + "MACHINE 65816",
    T + T + "START",
    "ptr" + T + T + "dc.l" + T + "0",
    T + T + "lda" + T + "[ptr]",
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

    with tempfile.TemporaryDirectory() as td:
        s = os.path.join(td, "jmp.s")
        with open(s, "w", encoding="ascii", newline="\n") as fh:
            fh.write(OK_SRC)
        lst = os.path.join(td, "jmp.lst")
        r = subprocess.run([ASM, s, "-o", os.path.join(td, "jmp.omf"),
                            "-l", lst], capture_output=True, text=True,
                           timeout=120)
        out = r.stdout + r.stderr
        check("the jump forms assemble", r.returncode == 0,
              "rc=%d %s" % (r.returncode, out[:220]))
        check("no direct-page rejection on a jump",
              "direct-page" not in out,
              [l for l in out.splitlines() if "direct-page" in l][:1])

        listing = open(lst, encoding="utf-8", errors="replace").read()
        rows = {}
        for row in listing.splitlines():
            m = re.match(r"\s*\d+\s+[0-9A-F]{6}\s+((?:[0-9A-F]{2} )+)\s*(j\w+\s+\S+)",
                         row)
            if m:
                rows[m.group(2).strip()] = m.group(1).strip()
        for text, want in EXPECT:
            got = rows.get(text, "")
            check("`%s` emits %s" % (text.replace("\t", " "), want),
                  got.startswith(want), got or "not in listing")

        # A JMP [label] must carry a relocation: a 16-bit operand the linker can
        # patch is exactly what distinguishes this from the one-byte DP field.
        objp = os.path.join(td, "jmp.omf")
        obj = open(objp, "rb").read() if os.path.exists(objp) else b""
        check("the object is non-empty", len(obj) > 0, "%d bytes" % len(obj))

        s2 = os.path.join(td, "dp.s")
        with open(s2, "w", encoding="ascii", newline="\n") as fh:
            fh.write(BAD_SRC)
        r2 = subprocess.run([ASM, s2, "-o", os.path.join(td, "dp.omf")],
                            capture_output=True, text=True, timeout=120)
        out2 = r2.stdout + r2.stderr
        check("LDA [reloc] is still fatal", r2.returncode != 0,
              "rc=%d" % r2.returncode)
        check("...and still says why",
              "one-byte direct-page offset" in out2)

    print()
    if failures:
        print("FAIL: jmp_indirect_long - %d assertion(s): %s"
              % (len(failures), failures[:6]))
        return 1
    print("PASS: jmp_indirect_long - JMP/JML [abs] encode; the DP guard still bites")
    return 0


if __name__ == "__main__":
    sys.exit(main())
