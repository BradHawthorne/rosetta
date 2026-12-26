#!/usr/bin/env python3
"""A label difference across two PROCs is a constant fixed at link time.

ASM-SYMDIFF-ABS part 2, found walking GS.OS/Boot/ProBoot.src.

`DC.W getfstname-jump_table` names labels in two PROCs.  Each PROC is its own
segment here, so the assembler cannot know the distance and used to leave $0000
with no fixup; Apple's linker merges the PROCs and the shipped PRODOS holds
$03D4.  The assembler emits a two-label EXPR for a difference whose bases are
in different segments, and linkiigs evaluates it to a constant wherever it knows
the layout: a flat binary, or a load file whose two segments share one load
segment.  No relocation is added at any base.

This was ROSETTA_SYMDIFF_XSEG (default OFF) until ledger ASM-71 sent every
difference the assembler cannot cancel to the linker.  The flag is gone; a load
file used to refuse here because the linker would only fold a binary's layout.
"""
from __future__ import annotations

import os
import subprocess
import tempfile

ASM = os.environ.get("ASMIIGS_BIN")
LNK = os.environ.get("LINKIIGS_BIN")
GSOS_SRC = os.environ.get("GSOS_SRC")

SRC = """\
\tmachine m65816
first\tPROC
\tEXPORT first
\tDC.W second-first
\tDC.W first-second
\tDC.B 1,2,3
\tENDP
second\tPROC
\tEXPORT second
\tDC.B 9
\tENDP
\tEND
"""


def run(cmd, cwd):
    env = dict(os.environ)
    return subprocess.run(cmd, cwd=cwd, capture_output=True, text=True, timeout=120, env=env)


def main() -> int:
    if not ASM or not os.path.exists(ASM) or not LNK or not os.path.exists(LNK):
        print("SKIP: ASMIIGS_BIN or LINKIIGS_BIN not set or missing")
        return 77
    failures = []

    def check(label, ok, detail=""):
        print(("  PASS  " if ok else "  FAIL  ") + label + (("   " + detail) if detail else ""))
        if not ok:
            failures.append(label)

    with tempfile.TemporaryDirectory(prefix="rosetta-symdiff-xproc-") as td:
        p = os.path.join(td, "in.s")
        with open(p, "w", encoding="utf-8", newline="\n") as fh:
            fh.write(SRC)
        omf = os.path.join(td, "in.omf")
        q = run([ASM, p, "-o", omf], td)
        check("fixture assembles", q.returncode == 0, "exit %s" % q.returncode)

        for base in (0x2000, 0x8000):
            out = os.path.join(td, "o%x.bin" % base)
            q = run([LNK, omf, "--format", "binary", "--base", hex(base), "-o", out], td)
            ok = q.returncode == 0 and os.path.exists(out)
            check("binary link at $%04X" % base, ok, (q.stderr or q.stdout)[:200] if not ok else "")
            if not ok:
                continue
            b = open(out, "rb").read()
            # second is 2 + 2 + 3 = 7 bytes after first.
            check("DC.W second-first is $0007 at $%04X" % base, b[0:2] == bytes([7, 0]),
                  "got %s" % b[0:2].hex())
            check("DC.W first-second is $FFF9 at $%04X" % base, b[2:4] == bytes([0xF9, 0xFF]),
                  "got %s" % b[2:4].hex())

        # One load segment: the linker knows the distance and writes it.  The
        # first LCONST is the seven bytes of `first`.
        lnk = os.path.join(td, "o.lnk")
        q = run([LNK, omf, "-o", lnk], td)
        ok = q.returncode == 0 and os.path.exists(lnk)
        check("load-file link succeeds", ok, (q.stderr or q.stdout)[:200])
        if ok:
            b = open(lnk, "rb").read()
            at = b.find(bytes([0xF2, 7, 0, 0, 0]))
            got = b[at + 5:at + 9] if at >= 0 else b""
            check("load file holds $0007 and $FFF9", got == bytes([7, 0, 0xF9, 0xFF]),
                  "got %s" % got.hex())
        # A named load segment holding both PROCs is the same layout.
        q = run([LNK, "-lseg", "ONE", omf, "-o", os.path.join(td, "o2.lnk")], td)
        check("one -lseg holding both PROCs links", q.returncode == 0,
              (q.stderr or q.stdout)[:200])

        if GSOS_SRC:
            apple = os.path.join(GSOS_SRC, "GS.OS", "Boot", "ProBoot.src")
            if os.path.exists(apple):
                q = run([ASM, apple, "-o", os.path.join(td, "pb.omf")], td)
                out = os.path.join(td, "pb.bin")
                q2 = run([LNK, os.path.join(td, "pb.omf"), "--format", "binary",
                          "--base", "0x2000", "-o", out], td) if q.returncode == 0 else None
                if q2 is None or q2.returncode != 0 or not os.path.exists(out):
                    check("ProBoot.src assembles and links", False)
                else:
                    b = open(out, "rb").read()
                    check("ProBoot DC.W getfstname-jump_table is $03D4",
                          b[0x0A:0x0C] == bytes([0xD4, 0x03]), "got %s" % b[0x0A:0x0C].hex())
            else:
                print("  NOTE  ProBoot.src not found under GSOS_SRC")
        else:
            print("  NOTE  GSOS_SRC not set; Apple-file check skipped")

    if failures:
        print("FAILED %d" % len(failures))
        return 1
    print("PASS")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
