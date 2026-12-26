#!/usr/bin/env python3
"""A block move's label operand is relocated to its bank.  ASM-63.

MVN and MVP take two addresses and keep their banks.  ORCA/M emits each operand
as an expression shifted right sixteen bits (Asm65816 FSntx.asm, MV3: BSHIFT
-16), so a label's bank is fixed at load time like any other relocated address.
asmiigs evaluated the operands to numbers. A label in a relocatable segment
assembled as the low byte of its OFFSET with no relocation record:
`mvn ourcmds,$e10000` in Apple's ATPatch drivers moved its command table out of
bank $5A, not out of the driver's own bank. An operand naming another segment
did the same, and an imported name inside arithmetic (`ext+$10000`) folded to
a constant.

The assertions are on the object's records, not the exit code:
  * a same-segment label gets a one-byte cRELOC with shift -16 for each field,
    destination bank first in memory, as the instruction encodes them;
  * a segment name gets a one-byte cINTERSEG with shift -16;
  * a literal address (`mvn 0,$E10000`) is a constant `54 E1 00` with no record;
  * an import, alone or with an addend, is a one-byte EXPR that shifts it;
  * an undeclared name is still refused.
"""
from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
import tempfile

SRC = (b"MAIN     START\n"
       b"         mvn  buf,buf\n"           # 0: 54 dst src
       b"         mvp  buf,OTHER2\n"        # 3: 44 dst=OTHER2 src=buf
       b"         mvn  0,$E10000\n"         # 6: 54 E1 00
       b"         rtl\n"                    # 9
       b"buf      ds   4\n"                 # 10
       b"         END\n"
       b"OTHER2   START\n"
       b"         ds   2\n"
       b"         END\n")

EXT = (b"MAIN     START\n"
       b"         IMPORT ext\n"
       b"         mvn  ext,ext+$10000\n"
       b"         rtl\n"
       b"         END\n")

BAD = (b"MAIN     START\n"
       b"         mvn  nowhere,0\n"
       b"         rtl\n"
       b"         END\n")

REC = re.compile(rb"\$(F5|F6) (cRELOC|cINTERSEG)\s+size=(\d+) shift=(-?\d+) off=\$([0-9A-F]+)"
                 rb"(?: val=\$([0-9A-F]+))?(?: seg=(\d+) segoff=\$([0-9A-F]+))?")


def run(cmd):
    return subprocess.run(cmd, capture_output=True, timeout=180)


def segment_of(dump: bytes, name: bytes) -> bytes:
    m = re.search(rb'segment \d+ .*name="' + re.escape(name) + rb'"(.*?)(?=\n  segment |\Z)',
                  dump, re.S)
    return m.group(1) if m else b""


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--dumpiigs", required=True)
    args = ap.parse_args()

    fails = []
    with tempfile.TemporaryDirectory() as td:
        def assemble(tag, text):
            s = os.path.join(td, tag + ".s")
            o = os.path.join(td, tag + ".omf")
            with open(s, "wb") as fh:
                fh.write(text)
            return run([args.asmiigs, s, "-o", o]), o

        a, o = assemble("mv", SRC)
        if a.returncode != 0:
            fails.append("block moves did not assemble: %r" % (a.stdout + a.stderr)[-300:])
        else:
            obj = open(o, "rb").read()
            if bytes([0x54, 0xE1, 0x00]) not in obj:
                fails.append("`mvn 0,$E10000` is not 54 E1 00")
            main_seg = segment_of(run([args.dumpiigs, o]).stdout, b"MAIN")
            recs = {}
            for m in REC.finditer(main_seg):
                recs[int(m.group(5), 16)] = (m.group(2), int(m.group(3)), int(m.group(4)),
                                             m.group(6), m.group(7))
            want = {1: (b"cRELOC", b"000A"), 2: (b"cRELOC", b"000A"),
                    4: (b"cINTERSEG", None), 5: (b"cRELOC", b"000A")}
            for off, (kind, val) in want.items():
                r = recs.get(off)
                if not r:
                    fails.append("no relocation for the block-move field at offset %d" % off)
                    continue
                if r[0] != kind or r[1] != 1 or r[2] != -16:
                    fails.append("offset %d: %s size=%d shift=%d, want %s size=1 shift=-16"
                                 % (off, r[0].decode(), r[1], r[2], kind.decode()))
                if val is not None and r[3] != val:
                    fails.append("offset %d: value %r, want $%s (buf)" % (off, r[3], val.decode()))
            if 4 in recs and recs[4][4] != b"3":
                fails.append("offset 4: INTERSEG names segment %r, want 3 (OTHER2)" % recs[4][4])
            for off in (7, 8):
                if off in recs:
                    fails.append("the literal `mvn 0,$E10000` got a relocation at %d" % off)

        a, o = assemble("ext", EXT)
        if a.returncode != 0:
            fails.append("an imported block-move operand did not assemble: %r"
                         % (a.stdout + a.stderr)[-300:])
        else:
            seg = segment_of(run([args.dumpiigs, o]).stdout, b"MAIN")
            exprs = re.findall(rb"\$EB EXPR\s+numbytes=1(.*?)End", seg, re.S)
            if len(exprs) != 2:
                fails.append("want two one-byte EXPR records for `mvn ext,ext+$10000`, got %d"
                             % len(exprs))
            else:
                dst, src = exprs
                for name, e in (("destination", dst), ("source", src)):
                    if b"label=ext" not in e or b"$FFFFFFF0" not in e or b"Shift" not in e:
                        fails.append("the %s EXPR does not shift ext right 16: %r" % (name, e))
                if b"$00010000" not in dst:
                    fails.append("the destination EXPR lost the +$10000 addend: %r" % dst)

        a, _ = assemble("bad", BAD)
        if a.returncode == 0:
            fails.append("an undeclared block-move operand was accepted")

    if fails:
        for f in fails:
            print("FAIL:", f)
        return 1
    print("asmiigs block-move relocations: PASS")
    return 0


if __name__ == "__main__":
    sys.exit(main())
