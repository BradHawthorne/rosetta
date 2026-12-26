#!/usr/bin/env python3
"""A block move's bank records do not contradict the width before it.  Ledger DSM-119.

`mvn`/`mvp` ($54/$44) take two one-byte bank operands, and a relocatable
`mvn src,dst` carries a one-byte record on EACH: one at opcode+1, one at
opcode+2.  DSM-104 taught DSM-70 that shape; the emitter's width walks
(DSM-90's record walk and the DSM-85 record test in the straddle lookahead)
still accepted only "one record at opcode+1 filling the operand", so the
16-bit reading of `lda #len / mvn` read its own `mvn` as a contradiction and
DSM-27 narrowed the immediate: ZIP's `zipinit` came out
`lda #$0A / brk #$54 / bit $24`, and both bank records were lost.

Checks (default options; the object enters `clc / xce / rep #$30`):
  - `Init` decodes `lda #$000A` followed by `mvn`;
  - the decompile reassembles to the same code bytes and keeps both
    one-byte bank records.
"""

from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
import tempfile
from dumpiigs_path import find_dumpiigs  # noqa: E402

SRC = """\t\tMACHINE\tM65816
Main\t\tPROC\tEXPORT
\t\tclc
\t\txce
\t\trep\t#$30
\t\tLONGA\tON
\t\tLONGI\tON
\t\tjsr\tInit
\t\trtl
Init\t\tstz\tZero
\t\tldx\t#Zero
\t\tldy\t#Zero+1
\t\tlda\t#ZEnd-Zero-2
\t\tmvn\tZero,Zero
\t\tstz\tList
\t\tstz\tList+2
\t\tstz\tList2
\t\tstz\tList2+2
\t\trts
Zero\t\tds.b\t12
ZEnd
List\t\tds.l\t1
List2\t\tds.l\t1
\t\tENDP
\t\tEND
"""


def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True, timeout=300,
                          errors="replace")


def code_lines(text):
    out = []
    for l in text.splitlines():
        if l.startswith(";"):
            continue
        s = re.sub(r"\s*;.*$", "", l).strip()
        if l[:1] not in ("", " ", "\t"):
            s = re.sub(r"^\S+\s*", "", s)
        if s and not s.startswith("LONG"):
            out.append(s)
    return out


def bank_records(dump):
    return len(re.findall(r"RELOC\s+size=1 shift=-16", dump))


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--deasmiigs", required=True)
    a = ap.parse_args()
    here = os.path.dirname(os.path.abspath(__file__))
    sys.path.insert(0, os.path.join(here, "..", "..", "..", "scripts"))
    from corpus_roundtrip import segment_code  # noqa: E402
    asm = os.path.abspath(a.asmiigs)
    dumpiigs = find_dumpiigs(asm)

    fails = []
    with tempfile.TemporaryDirectory(prefix="dsm119_") as td:
        s, o = os.path.join(td, "m.s"), os.path.join(td, "m.omf")
        d, r = os.path.join(td, "d.s"), os.path.join(td, "r.omf")
        with open(s, "w", newline="\n") as fh:
            fh.write(SRC)
        ra = run([a.asmiigs, s, "-o", o])
        if ra.returncode:
            print("FAIL: synthetic did not assemble: " + (ra.stderr or ra.stdout)[-300:])
            return 1
        if run([a.deasmiigs, o, "-o", d]).returncode or not os.path.exists(d):
            print("FAIL: did not decompile")
            return 1
        m = code_lines(open(d, encoding="utf-8", errors="replace").read())
        k = [i for i, x in enumerate(m) if re.match(r"lda\s+#\$000A$", x, re.I)]
        if not k or not re.match(r"mvn\s", m[k[0] + 1] if k[0] + 1 < len(m) else "", re.I):
            fails.append("Init is not `lda #$000A / mvn`: %r" %
                         [x for x in m if re.match(r"(lda\s+#|mvn|brk)", x, re.I)][:4])
        rr = run([a.asmiigs, d, "-o", r])
        if rr.returncode:
            fails.append("decompile did not reassemble: " + (rr.stderr or rr.stdout)[-300:])
        else:
            if [c for _, c in segment_code(o)] != [c for _, c in segment_code(r)]:
                fails.append("code bytes differ after the round trip")
            if os.path.exists(dumpiigs):
                want = bank_records(run([dumpiigs, o]).stdout)
                got = bank_records(run([dumpiigs, r]).stdout)
                if want != 2 or got != want:
                    fails.append("bank records: object %d, round trip %d" % (want, got))
            else:
                fails.append("dumpiigs not found at " + dumpiigs)

    if fails:
        print("FAIL:")
        for f in fails:
            print(" -", f)
        return 1
    print("PASS: lda #len / mvn keeps its width and both bank records")
    return 0


if __name__ == "__main__":
    sys.exit(main())
