#!/usr/bin/env python3
"""An exported code label nothing in the object reaches is traced.  Ledger DSM-121.

GQuit's `p16quit` is its own PROC, entered from outside by GS/OS's quit call
(`longa on / longi on`), and nothing in the object branches or calls to it.
DSM-116 seeds such a label only when a traced instruction that ends the flow
ends exactly at it; `p16quit` follows the tail of a block that is copied to
$0200 and run there, so the bytes before it are data, DSM-112 seeds only a
segment's START, and the heuristic entry scan is skipped once most of the
object is traced.  It and everything only it reaches came out DB.

The fixture: enough traced code to pass the heuristics' coverage gate, a
copied block ending `clc / xce / rtl / DC.B 1,0`, then exported `Quit2`
(16/16, a SEP/REP pair inside).  Checks (default options):
  - `Quit2` decodes `tya / sta >Save`, and its `lda #$1234` is 16-bit;
  - the decompile reassembles to the same code bytes.
"""

from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
import tempfile


def source() -> str:
    lines = ["\t\tMACHINE\tM65816", "Main\t\tPROC\tEXPORT", "\t\tEXPORT\tQuit2",
             "\t\tclc", "\t\txce", "\t\trep\t#$30", "\t\tLONGA\tON", "\t\tLONGI\tON"]
    for i in range(1, 31):
        lines += ["\t\tlda\t#$%04X" % (i * 257), "\t\tsta\t>Save+6"]
    lines += ["\t\tldx\t#Blk", "\t\tldy\t#$0200", "\t\tlda\t#BlkEnd-Blk-1",
              "\t\tmvn\tBlk,0", "\t\tjsl\t$000200", "\t\trtl",
              "Blk\t\tdc.b\t$38,$FB,$20,$00,$BF,$C7,$02,$0D,$18,$FB,$6B,$01,$00",
              "BlkEnd",
              "Quit2\t\ttya", "\t\tsta\t>Save", "\t\ttxa", "\t\tsta\t>Save+2",
              "\t\tsep\t#$30", "\t\tLONGA\tOFF", "\t\tLONGI\tOFF",
              "\t\tlda\t#$1E", "\t\tsta\t>Save+4",
              "\t\trep\t#$30", "\t\tLONGA\tON", "\t\tLONGI\tON",
              "\t\tlda\t#$1234", "\t\tsta\t>Save+6", "\t\trtl",
              "Save\t\tds.b\t8", "\t\tENDP", "\t\tEND"]
    return "\n".join(lines) + "\n"


def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True, timeout=300,
                          errors="replace")


def after(text, label, n):
    """`n` code lines from `label` on (comments stripped, label removed)."""
    out, on = [], False
    for l in text.splitlines():
        if l.startswith(";"):
            continue
        if re.match(r"^%s\b" % re.escape(label), l):
            on = True
            l = l[len(label):]
        if on:
            s = re.sub(r"\s*;.*$", "", l).strip()
            if s and not s.startswith("LONG"):
                out.append(s)
            if len(out) >= n:
                break
    return out


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--deasmiigs", required=True)
    a = ap.parse_args()
    sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)),
                                    "..", "..", "..", "scripts"))
    from corpus_roundtrip import segment_code  # noqa: E402

    fails = []
    with tempfile.TemporaryDirectory(prefix="dsm121_") as td:
        s, o = os.path.join(td, "q.s"), os.path.join(td, "q.omf")
        d, r = os.path.join(td, "d.s"), os.path.join(td, "r.omf")
        with open(s, "w", newline="\n") as fh:
            fh.write(source())
        ra = run([a.asmiigs, s, "-o", o])
        if ra.returncode:
            print("FAIL: synthetic did not assemble: " + (ra.stderr or ra.stdout)[-300:])
            return 1
        if run([a.deasmiigs, o, "-o", d]).returncode or not os.path.exists(d):
            print("FAIL: did not decompile")
            return 1
        q = after(open(d, encoding="utf-8", errors="replace").read(), "Quit2", 11)
        if len(q) < 2 or q[0] != "tya" or not q[1].startswith("sta"):
            fails.append("Quit2 is not decoded: %r" % q[:4])
        elif not any(re.match(r"lda\s+#\$1234$", x, re.I) for x in q):
            fails.append("Quit2's lda #$1234 is not 16-bit: %r" % q)
        rr = run([a.asmiigs, d, "-o", r])
        if rr.returncode:
            fails.append("decompile did not reassemble: " + (rr.stderr or rr.stdout)[-300:])
        elif [c for _, c in segment_code(o)] != [c for _, c in segment_code(r)]:
            fails.append("code bytes differ after the round trip")

    if fails:
        print("FAIL:")
        for f in fails:
            print(" -", f)
        return 1
    print("PASS: an unreached exported code label is traced")
    return 0


if __name__ == "__main__":
    sys.exit(main())
