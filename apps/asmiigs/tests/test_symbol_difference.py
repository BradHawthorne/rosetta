#!/usr/bin/env python3
"""A difference of two addresses the assembler cannot cancel reaches the linker whole.

Ledger ASM-71.  `end-start` is a constant only once both ends are placed.
asmiigs could cancel two labels of the same segment and nothing else:

  dc.w Z-A1        import - local    PushLabel Z + (-offset of A1): A1's base lost
  dc.w A1-Z        local - import    A1 relocated, Z dropped
  dc.w PB_END-PA   two segments      the two offsets subtracted, no record
  dc.w Z-W         two imports       PushLabel Z, W dropped

GS.OS restart headers are this shape (Init1-4 `DC.W init_1_end-init_1_start`,
QuickConsole, the SCSI driver).  The linker's evaluator already folds
`rel - rel` to a constant when both terms share a layout, so the assembler's
job is to emit the expression with every term: an import or a name in
another segment as a label, a label of this segment as its segment
displacement ($87).

Two files are linked into one load segment and executed at two load
addresses.  The true addresses come back through plain `dc.l` fields, which
relocated correctly before; every difference is checked against them, and a
correct one is the same at both addresses.
"""
from __future__ import annotations

import argparse
import os
import re
import subprocess
import tempfile

MAIN = """         MACHINE M65816
         LONGA ON
         LONGI ON
HDR      PROC
         IMPORT Z,W,PB_END,PA
         stp
F1       dc.w  Z-A1
F2       dc.w  A1-Z
F3       dc.w  PB_END-PA
F4       dc.w  Z-W
F5       dc.l  Z-A1
F6       lda   #Z-A1
F7       dc.w  Z-A1+3
F8       dc.w  A2-A1
F9       lda   A1	-yes.
F10      dc.w  A1	-yes
TZ       dc.l  Z
TW       dc.l  W
TA1      dc.l  A1
TPA      dc.l  PA
TPB      dc.l  PB_END
         ds    $20
A1       dc.w  0
A2       dc.w  0
         ENDP
PA       PROC
         ds    $10
         ENDP
PB       PROC
         EXPORT PB_END
         ds    $8
PB_END   dc.w  0
         ENDP
         END
"""

OTHER = """         MACHINE M65816
OTHER    PROC
         EXPORT Z,W
         ds    $30
W        dc.w  0
         ds    $16
Z        dc.w  0
         ENDP
         END
"""

ROW = re.compile(r"^\s*\d+\s+([0-9A-F]{6})\s+(?:[0-9A-F]{2}\s)*\s*(\w+)\s")


def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True, errors="replace")


def labels(listing):
    off = {}
    with open(listing, encoding="utf-8", errors="replace") as fh:
        for line in fh:
            m = ROW.match(line)
            if m and m.group(2) not in off:
                off[m.group(2)] = int(m.group(1), 16)
    return off


def read16(sim, image, load, addrs):
    argv = [sim, image, "%X" % load] + ["%X:16=0" % a for a in addrs]
    r = run(argv)
    got = re.findall(r"\$([0-9A-F]+):16\s+expect \$[0-9A-F]+\s+got \$([0-9A-F]+)",
                     r.stdout + r.stderr)
    if len(got) != len(addrs):
        raise RuntimeError("simulator read %d of %d\n%s%s"
                           % (len(got), len(addrs), r.stdout, r.stderr))
    return [int(v, 16) for _a, v in got]


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--linkiigs", required=True)
    ap.add_argument("--sim", required=True)
    args = ap.parse_args()

    fails = []
    with tempfile.TemporaryDirectory() as td:
        for name, src in (("main", MAIN), ("other", OTHER)):
            with open(os.path.join(td, name + ".s"), "w", newline="\n") as fh:
                fh.write(src)
        lst = os.path.join(td, "main.lst")
        for name in ("main", "other"):
            cmd = [args.asmiigs, os.path.join(td, name + ".s"),
                   "-o", os.path.join(td, name + ".o")]
            if name == "main":
                cmd += ["-l", lst]
            r = run(cmd)
            if r.returncode != 0:
                print("FAIL: %s did not assemble\n%s%s" % (name, r.stdout, r.stderr))
                return 1
        mo, oo = os.path.join(td, "main.o"), os.path.join(td, "other.o")
        images = []
        for tag, extra in (("plain", [mo, oo]), ("one -lseg", ["-lseg", "ONE", mo, oo])):
            image = os.path.join(td, "prog_" + tag.replace(" ", "_"))
            r = run([args.linkiigs] + extra + ["-o", image])
            if r.returncode != 0:
                print("FAIL: %s link failed\n%s%s" % (tag, r.stdout, r.stderr))
                return 1
            images.append((tag, image))
        # A symbol holds one value, so an equate of such a difference must say
        # it cannot carry it rather than leave every use of the name wrong.
        eq = os.path.join(td, "eq.s")
        with open(eq, "w", newline="\n") as fh:
            fh.write("         MACHINE M65816\nE        PROC\n         IMPORT Z\n"
                     "D        equ   Z-A1\nA1       dc.w  D\n         ENDP\n         END\n")
        r = run([args.asmiigs, eq, "-o", os.path.join(td, "eq.o")])
        if "distance only the linker" not in r.stdout + r.stderr:
            fails.append("`D equ Z-A1` gave no diagnostic; uses of D lose the difference\n"
                         + r.stdout + r.stderr)
        # A record's field is a label of the record's segment that nothing
        # exports: no record can name it to the linker, so the line is refused.
        rf = os.path.join(td, "rf.s")
        with open(rf, "w", newline="\n") as fh:
            fh.write("         MACHINE M65816\nDT       RECORD\nX1       dc.w  0\n"
                     "X2       dc.w  0\n         ENDR\nP2       PROC\nF        dc.w  F-X2\n"
                     "         ENDP\n         END\n")
        r = run([args.asmiigs, rf, "-o", os.path.join(td, "rf.o")])
        if r.returncode == 0 or "X2" not in r.stdout + r.stderr:
            fails.append("`dc.w F-X2` with X2 a field of another segment's record "
                         "assembled (exit %d); the distance cannot reach the linker\n"
                         % r.returncode + r.stdout + r.stderr)
        # Two load segments are placed independently: no constant exists.
        r = run([args.linkiigs, "-lseg", "ONE", mo, "-lseg", "TWO", oo,
                 "-o", os.path.join(td, "split")])
        if r.returncode == 0:
            fails.append("a difference between two load segments linked; it has no value")
        off = labels(lst)
        need = ["F%d" % i for i in range(1, 11)] + ["TZ", "TW", "TA1", "TPA", "TPB"]
        missing = [n for n in need if n not in off]
        if missing:
            print("FAIL: listing rows not found for %s" % missing)
            return 1

        w16 = 0xFFFF
        for (tag, image), load in [(i, l) for i in images for l in (0x2000, 0x13456)]:
            try:
                t = read16(args.sim, image, load,
                           [load + off[n] + k for n in ("TZ", "TW", "TA1", "TPA", "TPB")
                            for k in (0, 2)])
            except RuntimeError as e:
                fails.append(str(e))
                continue
            Z, W, A1, PA, PB = (t[i] | (t[i + 1] << 16) for i in range(0, 10, 2))
            A2 = A1 + 2
            checks = [
                ("F1", 0, (Z - A1) & w16, "dc.w Z-A1 (import - local)"),
                ("F2", 0, (A1 - Z) & w16, "dc.w A1-Z (local - import)"),
                ("F3", 0, (PB - PA) & w16, "dc.w PB_END-PA (two segments)"),
                ("F4", 0, (Z - W) & w16, "dc.w Z-W (two imports)"),
                ("F5", 0, (Z - A1) & w16, "dc.l Z-A1 (low word)"),
                ("F5", 2, ((Z - A1) >> 16) & w16, "dc.l Z-A1 (high word)"),
                ("F6", 1, (Z - A1) & w16, "lda #Z-A1"),
                ("F7", 0, (Z - A1 + 3) & w16, "dc.w Z-A1+3"),
                ("F8", 0, (A2 - A1) & w16, "dc.w A2-A1 (same segment, a control)"),
                ("F9", 1, A1 & w16, "lda A1<TAB>-yes. (an ORCA comment)"),
                ("F10", 0, A1 & w16, "dc.w A1<TAB>-yes (an ORCA comment)"),
            ]
            try:
                got = read16(args.sim, image, load, [load + off[n] + d for n, d, _v, _s in checks])
            except RuntimeError as e:
                fails.append(str(e))
                continue
            for (name, _d, want, src), have in zip(checks, got):
                if have != want:
                    fails.append("`%s` (%s link) loaded at $%05X reads $%X, want $%X"
                                 % (src, tag, load, have, want))

    if fails:
        for f in fails:
            print("FAIL: " + f)
        return 1
    print("PASS: 9 symbol differences and 2 sign-led comments read back as the distance between their ends "
          "in two link modes at two load addresses; split load segments refused")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
