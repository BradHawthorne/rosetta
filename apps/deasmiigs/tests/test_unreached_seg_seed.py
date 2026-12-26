#!/usr/bin/env python3
"""A segment nothing in the object reaches is decoded when its bytes show code.
Ledger DSM-112.

An exported routine called only from another object, or a handler entered
through a vector, has no call site in its own object, so the tracer never
seeded it and it came out as a `DB` run with its relocations unnamed.
DSM-86 rejected seeding every segment start because some PROCs are tables of
pointers.  DSM-112 seeds an untraced segment's start, after every other entry
pass, only when a straight decode from it reaches a return or jump with no
BRK/COP/WDM/STP on the way and every relocation record before that point
starts on an operand of its own size (at least one such record).

Checks (default options):
  - `Other PROC EXPORT / ldx #$1234 / jsr Sub / rtl`, called by nothing: its
    instructions are decoded (`ldx #$1234`, `jsr`);
  - `Table PROC EXPORT / dc.l Main / dc.l Other`: no instruction is decoded
    at `Table` (its first bytes are a record, not an operand);
  - the decompile reassembles to the same code bytes.
"""
from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
import tempfile

SRC = """\t\tMACHINE\tM65816
\t\tLONGA\tON
\t\tLONGI\tON
Main\t\tPROC\tEXPORT
\t\tlda\t#1
\t\trtl
\t\tENDP
Table\t\tPROC\tEXPORT
\t\tdc.l\tMain
\t\tdc.l\tOther
\t\tENDP
Other\t\tPROC\tEXPORT
\t\tldx\t#$1234
\t\tjsr\tSub
\t\trtl
\t\tENDP
Sub\t\tPROC
\t\trts
\t\tENDP
\t\tEND
"""


def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True, timeout=300,
                          errors="replace")


def body_after(text, name):
    """The first non-directive line after `name PROC` (label stripped)."""
    lines = [l for l in text.splitlines() if not l.lstrip().startswith(";")]
    for k, l in enumerate(lines):
        if re.match(r"^%s\s+PROC\b" % re.escape(name), l):
            for nxt in lines[k + 1:k + 8]:
                s = re.sub(r"\s*;.*$", "", nxt).strip()
                s = re.sub(r"^%s\b\s*" % re.escape(name), "", s)
                if s and not s.startswith("LONG"):
                    return s
    return ""


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--deasmiigs", required=True)
    a = ap.parse_args()
    sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)),
                                    "..", "..", "..", "scripts"))
    from corpus_roundtrip import segment_code  # noqa: E402

    fails = []
    with tempfile.TemporaryDirectory(prefix="dsm112_") as td:
        s, o = os.path.join(td, "u.s"), os.path.join(td, "u.omf")
        d, r = os.path.join(td, "d.s"), os.path.join(td, "r.omf")
        with open(s, "w", newline="\n") as fh:
            fh.write(SRC)
        if run([a.asmiigs, s, "-o", o]).returncode:
            print("FAIL: synthetic did not assemble")
            return 1
        if run([a.deasmiigs, o, "-o", d]).returncode or not os.path.exists(d):
            print("FAIL: did not decompile")
            return 1
        text = open(d, encoding="utf-8", errors="replace").read()
        other = body_after(text, "Other")
        if not other.startswith("ldx") or "#$1234" not in other:
            fails.append("Other opens with %r, want ldx #$1234" % other)
        table = body_after(text, "Table")
        if re.match(r"^[a-z]{3}\b", table):
            fails.append("Table decoded as an instruction: %r" % table)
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
    print("PASS: an unreached segment that opens with code is decoded; a table is not")
    return 0


if __name__ == "__main__":
    sys.exit(main())
