#!/usr/bin/env python3
"""A name that stands for an import plus a constant keeps the import. Ledger ASM-70.

Two ways of naming a place in another module's storage lost the module:

- a typed import's fields: `import X:rec` then `sta >X.fb`, `lda X.fb`, and
  `with X` + `sta >fb` (GS.OS Init2/Init3, `Import jn_parms:jn_parmBlock` /
  `sta >jn_parms.name`);
- an equate over an import: `Y equ X+2` then `sta >Y`.

Each assembled as the bare constant -- a store to bank 0 at the field offset
-- and `dc.l` of either got a same-segment cRELOC of the constant.  Written
out, `sta >X+2` was always right: an EXPR of X plus 2.

The fixture links two files, places the image so that X+2 is in the next bank
after X, and reads every field back in the simulator against `dc.l X`.
"""
from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
import tempfile

MAIN = """         MACHINE M65816
         LONGA ON
         LONGI ON
rec      record 0
fa       ds.w  1
fb       ds.w  1
         endr
MAIN     PROC
         import X:rec
Y        equ   X+2
K        equ   6     the X store is not a term of this one
         stp
F1       sta   >X.fb
F2       lda   X.fb
F3       dc.l  X.fb
         with  X
F4       sta   >fb
         endwith
F5       sta   >Y
F6       dc.l  Y
F7       pea   ^Y
F8       dc.w  X.fa
F9       dc.w  K
TX       dc.l  X
         ENDP
         END
"""

OTHER = """         MACHINE M65816
         LONGA ON
OTHER    PROC
         EXPORT X
X        dc.w  $1111
         dc.w  $2222
         ENDP
         END
"""

NAMES = ("F1", "F2", "F3", "F4", "F5", "F6", "F7", "F8", "F9", "TX")


def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True, timeout=180,
                          errors="replace")


def rows(listing):
    out = {}
    for line in open(listing, encoding="latin-1"):
        m = re.match(r"^\s*\d+\s+([0-9A-F]{6})\s+(?:[0-9A-F]{2}\s)*\s*(\w+)\s", line)
        if m and m.group(2) in NAMES:
            out[m.group(2)] = int(m.group(1), 16)
    return out


def read_long(args, image, load, addr):
    r = run([args.sim, image, "%X" % load, "%X:16=0" % addr, "%X:16=0" % (addr + 2)])
    got = re.findall(r"\$([0-9A-F]+):16\s+expect \$[0-9A-F]+\s+got \$([0-9A-F]+)",
                     r.stdout + r.stderr)
    if len(got) != 2:
        return None, r.stdout + r.stderr
    return int(got[0][1], 16) | (int(got[1][1], 16) << 16), ""


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--linkiigs", required=True)
    ap.add_argument("--sim", required=True)
    args = ap.parse_args()

    fails = []
    with tempfile.TemporaryDirectory() as td:
        objs = []
        lst = os.path.join(td, "main.lst")
        for name, src in (("main", MAIN), ("other", OTHER)):
            p = os.path.join(td, name + ".s")
            with open(p, "w", newline="\n") as fh:
                fh.write(src)
            o = os.path.join(td, name + ".o")
            cmd = [args.asmiigs, p, "-o", o] + (["-l", lst] if name == "main" else [])
            r = run(cmd)
            if r.returncode != 0:
                print("FAIL: %s did not assemble\n%s%s" % (name, r.stdout, r.stderr))
                return 1
            objs.append(o)
        image = os.path.join(td, "prog")
        r = run([args.linkiigs] + objs + ["-o", image])
        if r.returncode != 0:
            print("FAIL: link failed\n" + r.stdout + r.stderr)
            return 1
        off = rows(lst)
        missing = [n for n in NAMES if n not in off]
        if missing:
            print("FAIL: listing rows not found for %s" % missing)
            return 1

        # Find X's offset in the image with a probe load, then load so that X
        # sits two bytes below a bank boundary.
        probe_load = 0x20000
        X0, err = read_long(args, image, probe_load, probe_load + off["TX"])
        if X0 is None:
            print("FAIL: could not read `dc.l X`\n" + err)
            return 1
        load = 0x30000 - 2 - (X0 - probe_load)
        X, err = read_long(args, image, load, load + off["TX"])
        if X is None or X != 0x30000 - 2:
            print("FAIL: `dc.l X` read back %r, want $02FFFE\n%s" % (X, err))
            return 1

        w16 = 0xFFFF
        checks = [  # (row, operand offset, width, value, source)
            ("F1", 1, 16, (X + 2) & w16, "sta >X.fb (low word)"),
            ("F1", 3, 8, (X + 2) >> 16, "sta >X.fb (bank)"),
            ("F2", 1, 16, (X + 2) & w16, "lda X.fb"),
            ("F3", 0, 16, (X + 2) & w16, "dc.l X.fb (low word)"),
            ("F3", 2, 16, (X + 2) >> 16, "dc.l X.fb (high word)"),
            ("F4", 1, 16, (X + 2) & w16, "with X / sta >fb (low word)"),
            ("F4", 3, 8, (X + 2) >> 16, "with X / sta >fb (bank)"),
            ("F5", 1, 16, (X + 2) & w16, "sta >Y (low word)"),
            ("F5", 3, 8, (X + 2) >> 16, "sta >Y (bank)"),
            ("F6", 0, 16, (X + 2) & w16, "dc.l Y (low word)"),
            ("F6", 2, 16, (X + 2) >> 16, "dc.l Y (high word)"),
            ("F7", 1, 16, (X + 2) >> 16, "pea ^Y"),
            ("F8", 0, 16, X & w16, "dc.w X.fa"),
            # An ORCA operand ends at white space: the comment's `X` is not
            # part of K, which stays the constant 6 (windmgr's `topwind equ
            # CurKind+2  ... top window structure.` beside `IMPORT Window`).
            ("F9", 0, 16, 6, "dc.w K (K equ 6 with X in its comment)"),
        ]
        argv = [args.sim, image, "%X" % load]
        for name, d, width, val, _ in checks:
            argv.append("%X:%d=%X" % (load + off[name] + d, width, val))
        r = run(argv)
        out = r.stdout + r.stderr
        res = re.findall(r"\[(PASS|FAIL)\] \$([0-9A-F]+):(\d+)\s+expect \$([0-9A-F]+)\s+got \$([0-9A-F]+)", out)
        if len(res) != len(checks):
            fails.append("the simulator reported %d of %d checks\n%s" % (len(res), len(checks), out))
        else:
            for (verdict, _a, _w, want, have), (_n, _d, _wd, _v, text) in zip(res, checks):
                if verdict != "PASS":
                    fails.append("`%s` with X at $%06X reads $%s, want $%s" % (text, X, have, want))

    if fails:
        for f in fails:
            print("FAIL: " + f)
        return 1
    print("PASS: %d fields named through an import plus a constant read back correctly"
          % len(checks))
    return 0


if __name__ == "__main__":
    sys.exit(main())
