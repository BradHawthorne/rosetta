#!/usr/bin/env python3
"""The PROC-scoping cases ROSETTA_PROC_SCOPE and ROSETTA_PROC_LOCAL_REF_ABS were
written for assemble correctly by default.  Ledger ASM-94.

Both switches were default OFF from the initial commit.  Their comments name
three GQuit failures:
  - a plain label reused across SEGs (`loop1`) binding to the wrong copy;
  - a self-modifying `sta goadr+2` binding to another PROC's `goadr`;
  - a forward `jsr` to a PROC keeping the PROC's pass-1 (all-long-branch) PC.
The default-ON ROSETTA_PLAIN_PROC_ALIAS and the layout settle now handle all
three, and neither switch changed any of the 323 corpus objects or their
decompile round-trips, so both were removed.  ROSETTA_PROC_SCOPE still acted
on one shape: a label outside any PROC defined twice (a duplicate global
label; no corpus source has one).  It bound per SEG there, but in two SECTIONs
of one segment it sent the first section's branch to the second's label.

Checks:
  - `loop1` in two SEGs: each `bne loop1` goes to its own PROC's copy;
  - `sta goadr+2` / `sta goadr+1` in the second of two PROCs that each define
    `goadr`: the records point at the second PROC's `jsl`;
  - `jsr P3` past four tightened forward branches: the operand is P3's address;
  - setting either retired variable to 1 changes no output, including for a
    top-level label defined in two SEGs;
  - ROSETTA_PLAIN_PROC_ALIAS=0 changes no output either: ledger ASM-184 removed
    it (before that, the first two cases bound wrongly with it, which showed
    the checks above test the binding).
"""
from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
import tempfile

SEGS = """\t\tMACHINE\tM65816
\t\tSEG\t'A'
P1\t\tPROC
loop1\t\tdex
\t\tbne\tloop1
\t\trtl
\t\tENDP
\t\tSEG\t'B'
P2\t\tPROC
\t\tnop
\t\tnop
loop1\t\tdey
\t\tbne\tloop1
\t\trtl
\t\tENDP
\t\tEND
"""
GOADR = """\t\tMACHINE\tM65816
\t\tSEG\t'A'
P1\t\tPROC
\t\tlda\t#0
\t\tsta\tgoadr+1
goadr\t\tjsl\tgoadr
\t\trtl
\t\tENDP
P2\t\tPROC
\t\tlda\t#0
\t\tsta\tgoadr+2
\t\tsta\tgoadr+1
goadr\t\tjsl\tgoadr
\t\trtl
\t\tENDP
\t\tEND
"""
JSR = """\t\tMACHINE\tM65816
\t\tSEG\t'A'
P1\t\tPROC
\t\tjsr\tP3
\t\tbne\tx2
\t\tbne\tx2
\t\tbne\tx2
\t\tbne\tx2
x2\t\trts
\t\tENDP
P3\t\tPROC
\t\trts
\t\tENDP
\t\tEND
"""
TOPLEVEL = """\t\tMACHINE\tM65816
\t\tSEG\t'A'
\t\tdex
loop1\t\tdex
\t\tbne\tloop1
\t\trtl
\t\tSEG\t'B'
\t\tnop
\t\tnop
loop1\t\tdey
\t\tbne\tloop1
\t\trtl
\t\tEND
"""
RETIRED = ("ROSETTA_PROC_SCOPE", "ROSETTA_PROC_LOCAL_REF_ABS")
RELOC_RE = re.compile(r"cRELOC\s+size=(\d) shift=0 off=\$([0-9A-F]+) val=\$([0-9A-F]+)")
GLOBAL_RE = re.compile(r"GLOBAL\s+sym=(\S+) .*val=\$([0-9A-F]+)")


def run(cmd, env=None):
    return subprocess.run(cmd, capture_output=True, text=True, timeout=300,
                          errors="replace", env=env)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--dumpiigs", required=True)
    a = ap.parse_args()
    sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)),
                                    "..", "..", "..", "scripts"))
    from corpus_roundtrip import segment_code  # noqa: E402

    base = {k: v for k, v in os.environ.items()
            if k not in RETIRED and k != "ROSETTA_PLAIN_PROC_ALIAS"}
    fails = []
    with tempfile.TemporaryDirectory(prefix="asm94_") as td:
        def build(tag, src, env):
            s = os.path.join(td, tag + ".s")
            with open(s, "w", newline="\n") as fh:
                fh.write(src)
            o = os.path.join(td, "%s_%d.omf" % (tag, len(os.listdir(td))))
            r = run([a.asmiigs, s, "-o", o], env)
            if r.returncode or not os.path.exists(o):
                fails.append("%s: did not assemble: %s" % (tag, (r.stderr or r.stdout)[-300:]))
                return None
            return o

        def check_segs(o):
            code = dict(segment_code(o) or [])
            return (code.get("A") == bytes.fromhex("cad0fd6b") and
                    code.get("B") == bytes.fromhex("eaea88d0fd6b"), code)

        def check_goadr(o):
            relocs = sorted((int(m.group(2), 16), int(m.group(3), 16))
                            for m in RELOC_RE.finditer(run([a.dumpiigs, o]).stdout or ""))
            # P1: lda #0 / sta goadr+1 (operand $4) / goadr jsl goadr ($6, operand $7).
            # P2 at $B: lda #0 / sta goadr+2 ($F) / sta goadr+1 ($12) / goadr jsl ($14, operand $15).
            want = [(0x4, 0x7), (0x7, 0x6), (0xF, 0x16), (0x12, 0x15), (0x15, 0x14)]
            return relocs == want, relocs

        def check_jsr(o):
            g = {m.group(1): int(m.group(2), 16)
                 for m in GLOBAL_RE.finditer(run([a.dumpiigs, o]).stdout or "")}
            code = dict(segment_code(o) or []).get("A", b"")
            return (g.get("P3") == 0xC and code[:3] == bytes([0x20, 0x0C, 0x00]),
                    (g.get("P3"), code.hex()))

        # Outside any PROC, ROSETTA_PROC_SCOPE did act: a top-level label
        # defined in two SEGs (a duplicate global label) bound per
        # segment with the switch on.  Removed, it must change nothing there.
        o = build("toplevel", TOPLEVEL, base)
        if o:
            ref = open(o, "rb").read()
            for name in RETIRED:
                o2 = build("toplevel", TOPLEVEL, dict(base, **{name: "1"}))
                if o2 and open(o2, "rb").read() != ref:
                    fails.append("toplevel: %s=1 changes the output" % name)

        cases = (("segs", SEGS, check_segs), ("goadr", GOADR, check_goadr),
                 ("jsr", JSR, check_jsr))
        for tag, src, check in cases:
            o = build(tag, src, base)
            if not o:
                continue
            ok, got = check(o)
            if not ok:
                fails.append("%s: wrong by default: %r" % (tag, got))
            ref = open(o, "rb").read()
            for name in RETIRED:
                o2 = build(tag, src, dict(base, **{name: "1"}))
                if o2 and open(o2, "rb").read() != ref:
                    fails.append("%s: %s=1 changes the output" % (tag, name))
            o3 = build(tag, src, dict(base, ROSETTA_PLAIN_PROC_ALIAS="0"))
            if o3 and open(o3, "rb").read() != ref:
                fails.append("%s: ROSETTA_PLAIN_PROC_ALIAS=0 changes the output;"
                             " the switch was removed by ASM-184" % tag)
    if fails:
        print("FAIL:")
        for f in fails:
            print(" -", f)
        return 1
    print("PASS: reused PROC labels bind to their own PROC; the retired switches do nothing")
    return 0


if __name__ == "__main__":
    sys.exit(main())
