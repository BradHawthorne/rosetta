#!/usr/bin/env python3
"""An imported name in a direct-page operand is a ZEXPR the linker checks.

Ledger ASM-75.  Since ASM-64 an undeclared name is an import in every
operand form, and the direct-page indirect guard (RT-02) refused any
relocatable operand, so `lda [buff_ptr],y` with `buff_ptr` defined in
another module was "no relocation can carry it" (28 GS/OS sources in the
gsos61 R6 sweep: the SCSI drivers, the firmware monitor, NuMustang).  An
import's value is decided at link time and is commonly an absolute
direct-page equate.  The operand is now a ZEXPR ($EC): the linker resolves
it and requires an absolute value whose truncated bytes are zero.  Before,
the direct forms (`lda <bp`) wrote an EXPR, which truncates, so a value past
$FF was silently cut to its low byte.

Checks:
  - `[bp],y`, `(bp+2),y` and `<bp` against `bp equ $40` exported by a second
    module read B7 40 / B1 42 / A5 40 in the simulator;
  - the object holds three ZEXPR records;
  - with `bp equ $140` the link fails, and writes no image;
  - with `bp` a label of the second module (relocatable) $100 bytes into the
    output segment the link fails (LNK-61: a relocatable offset that fits the
    byte links, as in Apple's SCSI.MANAGER; see
    apps/linkiigs/tests/test_zexpr_relocatable_offset.py);
  - a relocatable label of the same module in `[dp],y` is still refused
    at assembly (RT-02).
"""
from __future__ import annotations

import argparse
import os
import re
import subprocess
import tempfile

USER = """         MACHINE M65816
P        PROC
         IMPORT bp
         lda   [bp],y
         lda   (bp+2),y
         lda   <bp
         stp
         ENDP
         END
"""
EQUATE = """         MACHINE M65816
         EXPORT bp
bp       equ   $%X
Q        PROC
         rtl
         ENDP
         END
"""
LABEL = """         MACHINE M65816
Q        PROC
         EXPORT bp
         ds.b  $100
bp       dc.w  0
         rtl
         ENDP
         END
"""
LOCAL = """         MACHINE M65816
P        PROC
         lda   [Loc],y
         rtl
Loc      dc.l  0
         ENDP
         END
"""
WANT = [(0x2000, 0x40B7), (0x2002, 0x42B1), (0x2004, 0x40A5)]


def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True, timeout=120)


def write(td, name, text):
    path = os.path.join(td, name)
    with open(path, "w", newline="\n") as fh:
        fh.write(text)
    return path


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--linkiigs", required=True)
    ap.add_argument("--sim", required=True)
    args = ap.parse_args()
    fails = []
    with tempfile.TemporaryDirectory(prefix="rosetta-asm75-") as td:
        objs = {}
        for name, text in (("user", USER), ("dp", EQUATE % 0x40), ("far", EQUATE % 0x140),
                           ("label", LABEL)):
            obj = os.path.join(td, name + ".o")
            r = run([args.asmiigs, write(td, name + ".s", text), "-o", obj])
            if r.returncode != 0:
                print("FAIL: assembly of %s\n%s" % (name, r.stdout + r.stderr))
                return 1
            objs[name] = obj
        with open(objs["user"], "rb") as fh:
            zexprs = fh.read().count(b"\xEC\x01\x83")
        if zexprs != 3:
            fails.append("the object holds %d ZEXPR records, want 3" % zexprs)

        image = os.path.join(td, "ok.lnk")
        r = run([args.linkiigs, objs["user"], objs["dp"], "-o", image])
        if r.returncode != 0:
            fails.append("link against bp equ $40 failed\n" + r.stdout + r.stderr)
        else:
            r = run([args.sim, image, "2000"] + ["%X:16=0" % a for a, _v in WANT])
            got = re.findall(r"\$([0-9A-F]+):16\s+expect \$[0-9A-F]+\s+got \$([0-9A-F]+)",
                             r.stdout + r.stderr)
            if len(got) != len(WANT):
                fails.append("sim_runner gave %d reads\n%s" % (len(got), r.stdout + r.stderr))
            for (addr, want), (_a, v) in zip(WANT, got):
                if int(v, 16) != want:
                    fails.append("$%04X: got $%s, want $%04X" % (addr, v, want))

        for other, why in (("far", "bp equ $140"), ("label", "bp a relocatable label")):
            bad = os.path.join(td, other + ".lnk")
            r = run([args.linkiigs, objs["user"], objs[other], "-o", bad])
            out = r.stdout + r.stderr
            if r.returncode == 0 or "ZEXPR" not in out or os.path.exists(bad):
                fails.append("link with %s was not refused (exit %d)\n%s" % (why, r.returncode, out))

        r = run([args.asmiigs, write(td, "local.s", LOCAL), "-o", os.path.join(td, "local.o")])
        out = r.stdout + r.stderr
        if r.returncode == 0 or "direct-page offset" not in out:
            fails.append("a local relocatable label in [dp],y was not refused (exit %d)\n%s"
                         % (r.returncode, out))
    for f in fails:
        print("FAIL: " + f)
    if fails:
        return 1
    print("PASS: an imported direct-page name is a ZEXPR: resolved through an equate, "
          "refused past $FF and for a relocatable label; a local label still refused")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
