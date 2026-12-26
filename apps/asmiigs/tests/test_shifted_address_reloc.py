#!/usr/bin/env python3
"""The bank, middle word or shifted half of an address must be relocated.  Ledger ASM-66.

Apple's sources take a piece of an address with a shift: `pea bigRect+4>>16`
(Scrap), the `PushPtr` macro's `dc.W (&addr)>>16` (Event Manager), `pea
Proc+$80000000>>16` (every filter-proc push), `lda #COut_1>>8` (Console),
`lda #(muReturn-1)<<8` (Memory Manager's RTL frame).  A relocation record can
carry each of them -- the loader computes (base + offset) shifted -- but only a
lone `Sym>>16` got one.  A label plus a constant was folded with no record, so
the bank was 0 wherever the segment loaded; `Sym>>8`, `Sym<<8` and `^Sym+2`
kept an UNSHIFTED record, adding the load address to a shifted value; an
import kept its EXPR without the shift (the low word of the symbol); a label
difference `E-S>>1`, a constant, was relocated as an address; and `dc.b` of
any of them carried no record at all.

The oracle is execution: the fixture is linked and loaded by the simulator two
bytes below a bank boundary, so a field that ignores the load address, the
addend, or the shift reads back wrong.  Every expected value is computed here
from the load address and the listing, not from asmiigs's output.  An EQU of a
shifted relocatable, which a symbol cannot represent, must be refused.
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
MAIN     PROC
         IMPORT X
         stp
D1       dc.w  L>>16
D2       dc.w  L+4>>16
D3       dc.w  L>>8
D4       dc.b  L>>16
D5       dc.w  (L+2)>>16
D6       dc.w  ^L+2
D7       dc.w  L<<8
D8       dc.w  X>>16
D9       dc.w  X+2>>8
D10      dc.b  X>>16
D11      dc.w  ^X+2
D12      dc.w  E-S>>16
D13      dc.w  E-S>>1
D14      dc.w  >L
D15      dc.l  >L
D16      dc.w  <L+2
D17      dc.b  <L+1
D18      dc    i2'>L+2'
D19      dc.w  >X
D20      dc.w  >$123456
P1       pea   L+4>>16
P2       pea   ^L+2
P3       lda   #L>>8
P4       lda   #(L-1)<<8
P5       pea   X+2>>16
P6       ldx   #X>>8
P7       lda   #X<<8
P8       pea   &SEGREF(SEG2,2)>>8
P9       pea   &SEGREF(SEG2,2)<<8
P10      lda   #^(L-1)
P11      lda   #^(L+6)
P12      lda   #<(L-1)
P13      ldx   #(L+2)
P14      lda   #^(X+2)
P15      lda   #^(L+$80000000)
P16      ldx   #(X+2)
P17      lda   >(X+2)
TX       dc.l  X
TY       dc.l  Y2
S        ds    6
E        dc.w  0
L        dc.w  0
         ENDP
SEG2     PROC
         ENTRY Y2
         dc.w  0
Y2       dc.w  0
         ENDP
         END
"""

OTHER = """         MACHINE M65816
OTHER    PROC
         EXPORT X
         ds    $20
X        dc.w  $1234
         ENDP
         END
"""

REFUSED = """         MACHINE M65816
MAIN     PROC
Y        equ   L+2>>16
         dc.w  Y
L        dc.w  0
         ENDP
         END
"""

ROW = re.compile(r"^\s*\d+\s+([0-9A-F]{6})\s+(?:[0-9A-F]{2}\s)*\s*(\w+)\s+(\S+)")


def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True, timeout=180,
                          errors="replace")


def labels(listing):
    out = {}
    for line in open(listing, encoding="latin-1"):
        m = re.match(r"^\s*\d+\s+([0-9A-F]{6})\s+(.*)$", line.rstrip("\n"))
        if not m:
            continue
        body = m.group(2)
        # The label column follows the hex bytes; listing rows are
        # `ADDR  BYTES...  LABEL  OP  OPERAND`.
        toks = re.split(r"\s{2,}|\t", body.strip())
        for t in toks:
            w = t.split()[0] if t.split() else ""
            if re.fullmatch(r"(D\d+|P\d+|TX|TY|S|E|L)", w):
                out[w] = int(m.group(1), 16)
                break
    return out


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--linkiigs", required=True)
    ap.add_argument("--sim", required=True)
    args = ap.parse_args()

    fails = []
    with tempfile.TemporaryDirectory() as td:
        paths = {}
        for name, src in (("main", MAIN), ("other", OTHER), ("refused", REFUSED)):
            p = os.path.join(td, name + ".s")
            with open(p, "w", newline="\n") as fh:
                fh.write(src)
            paths[name] = p
        lst = os.path.join(td, "main.lst")
        for name in ("main", "other"):
            cmd = [args.asmiigs, paths[name], "-o", os.path.join(td, name + ".o")]
            if name == "main":
                cmd += ["-l", lst]
            r = run(cmd)
            if r.returncode != 0:
                print("FAIL: %s did not assemble\n%s%s" % (name, r.stdout, r.stderr))
                return 1
        image = os.path.join(td, "prog")
        r = run([args.linkiigs, os.path.join(td, "main.o"), os.path.join(td, "other.o"),
                 "-o", image])
        if r.returncode != 0:
            print("FAIL: link failed\n" + r.stdout + r.stderr)
            return 1

        off = labels(lst)
        need = ["D%d" % i for i in range(1, 21)] + ["P%d" % i for i in range(1, 18)] + \
            ["TX", "TY", "S", "E", "L"]
        missing = [n for n in need if n not in off]
        if missing:
            print("FAIL: listing rows not found for %s" % missing)
            return 1

        # L two bytes below a bank boundary: L+2 and L+4 are in the next bank.
        load = 0x30000 - 2 - off["L"]
        L = load + off["L"]
        dist = off["E"] - off["S"]

        # X's loaded address comes from the plain `dc.l X`, which carried a
        # correct record before this change; the shifted forms are checked
        # against it.
        probe = run([args.sim, image, "%X" % load,
                     "%X:16=0" % (load + off["TX"]), "%X:16=0" % (load + off["TX"] + 2),
                     "%X:16=0" % (load + off["TY"]), "%X:16=0" % (load + off["TY"] + 2)])
        got = re.findall(r"\$([0-9A-F]+):16\s+expect \$[0-9A-F]+\s+got \$([0-9A-F]+)",
                         probe.stdout + probe.stderr)
        if len(got) != 4:
            print("FAIL: could not read `dc.l X` / `dc.l Y2` back\n" + probe.stdout + probe.stderr)
            return 1
        X = int(got[0][1], 16) | (int(got[1][1], 16) << 16)
        Y2 = int(got[2][1], 16) | (int(got[3][1], 16) << 16)
        if X - load < off["L"]:
            fails.append("`dc.l X` read back $%06X, inside MAIN" % X)

        w16 = 0xFFFF
        checks = [  # (name, operand offset in the row, width, value, source)
            ("D1", 0, 16, (L >> 16) & w16, "dc.w L>>16"),
            ("D2", 0, 16, ((L + 4) >> 16) & w16, "dc.w L+4>>16"),
            ("D3", 0, 16, (L >> 8) & w16, "dc.w L>>8"),
            ("D4", 0, 8, (L >> 16) & 0xFF, "dc.b L>>16"),
            ("D5", 0, 16, ((L + 2) >> 16) & w16, "dc.w (L+2)>>16"),
            ("D6", 0, 16, ((L + 2) >> 16) & w16, "dc.w ^L+2"),
            ("D7", 0, 16, (L << 8) & w16, "dc.w L<<8"),
            ("D8", 0, 16, (X >> 16) & w16, "dc.w X>>16"),
            ("D9", 0, 16, ((X + 2) >> 8) & w16, "dc.w X+2>>8"),
            ("D10", 0, 8, (X >> 16) & 0xFF, "dc.b X>>16"),
            ("D11", 0, 16, ((X + 2) >> 16) & w16, "dc.w ^X+2"),
            ("D12", 0, 16, (dist >> 16) & w16, "dc.w E-S>>16"),
            ("D13", 0, 16, (dist >> 1) & w16, "dc.w E-S>>1"),
            # ASM-68: in a data item a leading `>` is `>>8` of the whole
            # expression and `<` is the expression itself (ORCA DC, LBSH).
            ("D14", 0, 16, (L >> 8) & w16, "dc.w >L"),
            ("D15", 0, 16, (L >> 8) & w16, "dc.l >L (low word)"),
            ("D15", 2, 16, (L >> 24) & w16, "dc.l >L (high word)"),
            ("D16", 0, 16, (L + 2) & w16, "dc.w <L+2"),
            ("D17", 0, 8, (L + 1) & 0xFF, "dc.b <L+1"),
            ("D18", 0, 16, ((L + 2) >> 8) & w16, "dc i2'>L+2'"),
            ("D19", 0, 16, (X >> 8) & w16, "dc.w >X"),
            ("D20", 0, 16, 0x34, "dc.w >$123456 (a constant keeps the byte select)"),
            ("P1", 1, 16, ((L + 4) >> 16) & w16, "pea L+4>>16"),
            ("P2", 1, 16, ((L + 2) >> 16) & w16, "pea ^L+2"),
            ("P3", 1, 16, (L >> 8) & w16, "lda #L>>8"),
            ("P4", 1, 16, ((L - 1) << 8) & w16, "lda #(L-1)<<8"),
            ("P5", 1, 16, ((X + 2) >> 16) & w16, "pea X+2>>16"),
            ("P6", 1, 16, (X >> 8) & w16, "ldx #X>>8"),
            ("P7", 1, 16, (X << 8) & w16, "lda #X<<8"),
            ("P8", 1, 16, (Y2 >> 8) & w16, "pea &SEGREF(SEG2,2)>>8"),
            ("P9", 1, 16, (Y2 << 8) & w16, "pea &SEGREF(SEG2,2)<<8"),
            # ASM-67: a select or parentheses ahead of the base hid it from
            # the identifier scan; the default build emitted the bank as 0
            # and the low word with no record (IW, printloop, fm, Loader).
            ("P10", 1, 16, ((L - 1) >> 16) & w16, "lda #^(L-1)"),
            ("P11", 1, 16, ((L + 6) >> 16) & w16, "lda #^(L+6)"),
            ("P12", 1, 16, (L - 1) & w16, "lda #<(L-1)"),
            ("P13", 1, 16, (L + 2) & w16, "ldx #(L+2)"),
            ("P14", 1, 16, ((X + 2) >> 16) & w16, "lda #^(X+2)"),
            ("P15", 1, 16, ((L + 0x80000000) >> 16) & w16, "lda #^(L+$80000000)"),
            # The import in parentheses had no record at all: the operand
            # was the addend (TABASCO `lda #(GetPict-1)`, PFI `#^(NDT_NAME-2)`).
            ("P16", 1, 16, (X + 2) & w16, "ldx #(X+2)"),
            ("P17", 1, 16, (X + 2) & w16, "lda >(X+2) (low word)"),
            ("P17", 3, 8, ((X + 2) >> 16) & 0xFF, "lda >(X+2) (bank)"),
        ]
        argv = [args.sim, image, "%X" % load]
        for name, d, width, val, _ in checks:
            argv.append("%X:%d=%X" % (load + off[name] + d, width, val))
        r = run(argv)
        out = r.stdout + r.stderr
        rows = re.findall(r"\[(PASS|FAIL)\] \$([0-9A-F]+):(\d+)\s+expect \$([0-9A-F]+)\s+got \$([0-9A-F]+)", out)
        if len(rows) != len(checks):
            fails.append("the simulator reported %d of %d checks\n%s" % (len(rows), len(checks), out))
        else:
            for (verdict, _a, _w, want, have), (name, _d, _wd, _v, src) in zip(rows, checks):
                if verdict != "PASS":
                    fails.append("`%s` loaded at $%06X reads $%s, want $%s"
                                 % (src, load, have, want))

        r = run([args.asmiigs, paths["refused"], "-o", os.path.join(td, "refused.o")])
        if r.returncode == 0 or "EQU cannot hold a shifted relocatable" not in r.stdout + r.stderr:
            fails.append("`Y equ L+2>>16` must be refused (a symbol cannot carry a shift); "
                         "rc=%d\n%s%s" % (r.returncode, r.stdout, r.stderr))

    if fails:
        for f in fails:
            print("FAIL: " + f)
        return 1
    print("PASS: %d shifted-address fields read back correctly after loading at a bank "
          "boundary; a shifted EQU is refused" % len(checks))
    return 0


if __name__ == "__main__":
    sys.exit(main())
