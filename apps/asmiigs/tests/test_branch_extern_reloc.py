#!/usr/bin/env python3
"""A branch to an external symbol is a relative expression.  ASM-65.

The assembler cannot know the displacement of a branch to a symbol another
object defines.  ORCA/M keeps it for the linker as a $EE RELEXPR record whose
origin is the length of the displacement field (Asm65816 FSntx.asm RL7 ->
FKeep.asm SKREL), and linkiigs stores target - (patch PC + origin).  asmiigs
computed a displacement from the import's placeholder value 0 and wrote it with
no record, exit 0: `brl ext` branched to offset 0 of its own segment, as did
`bra`, `beq` and `per`.  Apple's TextEdit tail-calls its siblings that way
(`brl SetRecordLong`).

The assertions:
  * each branch form carries a RELEXPR naming the symbol with its addend, the
    origin being the field's length (1 for Bcc/BRA, 2 for BRL/PER, 2 for the
    BRL of a relaxed Bcc);
  * the listing shows the zero field the object holds;
  * linked after an object that exports the symbol, every branch lands on the
    symbol (or symbol+2), measured in the linked image;
  * the linker refuses the two placements no displacement can express: the
    symbol in a different load segment, and the symbol in another bank of a
    fixed binary, where a 16-bit displacement that "fits" still wraps inside
    the program bank and lands in the wrong one.
"""
from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
import tempfile

MAIN = (b"MAIN     START\n"
        b"         IMPORT ext\n"
        b"         bra  ext\n"          # 0: 2 bytes
        b"         beq  ext\n"          # 2: 2 bytes
        b"         brl  ext+2\n"        # 4: 3 bytes
        b"         per  ext\n"          # 7: 3 bytes
        b"         ds   200\n"          # 10
        b"         bne  ext\n"          # 210: out of reach -> beq *+5 / brl ext
        b"         rtl\n"               # 215
        b"         END\n")
EXTS = (b"EXTS     START\n"
        b"         EXPORT ext\n"
        b"         nop\n"
        b"         nop\n"
        b"ext      rtl\n"
        b"         rtl\n"
        b"         END\n")

# Linked EXTS first: ext is at 2 and MAIN starts at 4, so the short branches
# reach back to it while the far bne still needs the relaxed form.
BASE = 4
EXT = 2

# Bank crossing: GAP fills bank 0 to $FFF0, FAR's `brl ext` sits at $FFF0, PAD
# ends the bank, and EXTS starts bank 1 with ext at $10002 -- a displacement of
# $0F from $FFF3 that the CPU applies within bank 0, reaching $00:0002.
GAP = (b"GAP      START\n"
       b"         ds   65520\n"
       b"         END\n")
FAR = (b"FAR      START\n"
       b"         IMPORT ext\n"
       b"         brl  ext\n"
       b"         rtl\n"
       b"         END\n")
PAD = (b"PAD      START\n"
       b"         ds   12\n"
       b"         END\n")

REL = re.compile(r"\$EE RELEXPR\s+origin=\$([0-9A-F]+)\s+numbytes=(\d+)((?:\n\s+\. .*)+)")


def run(cmd):
    return subprocess.run(cmd, capture_output=True, timeout=180)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--linkiigs", required=True)
    ap.add_argument("--dumpiigs", required=True)
    a = ap.parse_args()
    bad = 0

    def check(ok, msg):
        nonlocal bad
        print(("PASS " if ok else "FAIL ") + msg)
        bad += 0 if ok else 1

    with tempfile.TemporaryDirectory(prefix="brext_") as t:
        objs = []
        for name, src in (("main", MAIN), ("exts", EXTS), ("gap", GAP), ("far", FAR),
                          ("pad", PAD)):
            s = os.path.join(t, name + ".s")
            o = os.path.join(t, name + ".omf")
            with open(s, "wb") as f:
                f.write(src)
            r = run([a.asmiigs, s, "-o", o, "-l", os.path.join(t, name + ".lst")])
            check(r.returncode == 0, f"{name} assembles (rc={r.returncode})")
            objs.append(o)

        dump = run([a.dumpiigs, objs[0]]).stdout.decode("latin-1").replace("\r\n", "\n")
        got = []
        for m in REL.finditer(dump):
            body = m.group(3)
            label = re.search(r"label=(\S+)", body)
            add = re.search(r"value=\$([0-9A-F]+)\s*\n\s*\. Add", body)
            got.append((int(m.group(1), 16), int(m.group(2)),
                        label.group(1) if label else None,
                        int(add.group(1), 16) if add else 0))
        want = [(1, 1, "ext", 0), (1, 1, "ext", 0), (2, 2, "ext", 2),
                (2, 2, "ext", 0), (2, 2, "ext", 0)]
        check(got == want, f"RELEXPR (origin, bytes, label, addend) per branch: {got}")

        lst = open(os.path.join(t, "main.lst"), encoding="latin-1").read()
        check(re.search(r"000000 80 00\s+bra\s+ext", lst) is not None and
              re.search(r"000004 82 00 00\s+brl\s+ext\+2", lst) is not None,
              "the listing shows the zero field the object holds")

        out = os.path.join(t, "out.bin")
        r = run([a.linkiigs, "--format", "binary", objs[1], objs[0], "-o", out])
        check(r.returncode == 0 and os.path.exists(out),
              f"links after the exporting object (rc={r.returncode})")
        if os.path.exists(out):
            img = open(out, "rb").read()

            def s8(b):
                return b - 256 if b > 127 else b

            def s16(lo, hi):
                v = lo | hi << 8
                return v - 65536 if v > 32767 else v

            B = BASE
            check(len(img) >= B + 216 and img[EXT] == 0x6B and img[B] == 0x80,
                  f"ext is the RTL at ${EXT:04X} and MAIN starts at ${B:04X}")
            if len(img) >= B + 216:
                check(img[B + 210] == 0xF0 and img[B + 211] == 3 and img[B + 212] == 0x82,
                      "the far bne relaxed to beq *+5 / brl")
                for what, target, want_t in (
                        ("bra ext", B + 2 + s8(img[B + 1]), EXT),
                        ("beq ext", B + 4 + s8(img[B + 3]), EXT),
                        ("brl ext+2", B + 7 + s16(img[B + 5], img[B + 6]), EXT + 2),
                        ("per ext", B + 10 + s16(img[B + 8], img[B + 9]), EXT),
                        ("bne ext (relaxed)", B + 215 + s16(img[B + 213], img[B + 214]), EXT)):
                    check(target == want_t,
                          f"{what} lands on ${want_t:04X} (got ${target:04X})")

        split = os.path.join(t, "split.omf")
        r = run([a.linkiigs, "-lseg", "ONE", objs[0], "-lseg", "TWO", objs[1],
                 "-o", split])
        msg = (r.stdout + r.stderr).decode("latin-1")
        check(r.returncode != 0 and not os.path.exists(split) and
              "different load segment" in msg,
              f"a branch into another load segment is refused (rc={r.returncode})")

        # Ledger LNK-18: with nothing exporting ext, every RELEXPR is
        # unresolved, and the linker says which name -- it printed only
        # "status -6", while the same import through an EXPR names it.
        alone = os.path.join(t, "alone.omf")
        r = run([a.linkiigs, objs[0], "-o", alone])
        msg = (r.stdout + r.stderr).decode("latin-1")
        check(r.returncode != 0 and not os.path.exists(alone) and
              "Undefined symbol 'ext'" in msg,
              f"an unresolved branch target is named (rc={r.returncode})")

        banks = os.path.join(t, "banks.bin")
        r = run([a.linkiigs, "--format", "binary", objs[2], objs[3], objs[4], objs[1],
                 "-o", banks])
        msg = (r.stdout + r.stderr).decode("latin-1")
        check(r.returncode != 0 and not os.path.exists(banks) and
              "not inside one bank" in msg,
              f"a branch into another bank of a fixed binary is refused (rc={r.returncode})")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
