#!/usr/bin/env python3
"""A forward `beq name` whose settled displacement is +125..+127 is the 2-byte short form (SIG-028 boundary), even when
another PROC defines a label of the same name (ProDOS.FST `beq no_master`, shipped bytes `F0 7D`); +128 needs the
5-byte inverted-branch + BRL form.  The rule "a plain label is PROC-local" is checked as well: the other PROC's label must
not change B's bytes (derived 2026-10-26: removing the pass-1 raw binding of a PROC_LOCAL symbol changed 0 of 853 sweep rows,
so the behavior is pinned here instead of changed).

usage: ASMIIGS_BIN=... test_branch_boundary_samename.py
"""
from __future__ import annotations

import os
import subprocess
import sys
import tempfile

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", ".."))
sys.path.insert(0, os.path.join(ROOT, "scripts"))
from corpus_roundtrip import segment_code  # noqa: E402

ASM = os.environ.get("ASMIIGS_BIN")


def src(pad, with_other):
    other = "A\tproc\n\tnop\nno_master\trts\n\tendp\n" if with_other else ""
    return ("\tmachine m65816\n" + other +
            "B\tproc\n\tbeq no_master\n" + "\tnop\n" * pad + "no_master\trts\n\tendp\n\tend\n")


def build(td, name, text):
    p = os.path.join(td, name + ".aii")
    with open(p, "w", newline="\n", encoding="ascii") as f:
        f.write(text)
    out = os.path.join(td, name + ".omf")
    r = subprocess.run([ASM, p, "-o", out], capture_output=True, text=True, timeout=120)
    code = segment_code(out) if r.returncode == 0 else None
    return r, ({n: bytes(d) for n, d in code} if code else None)


def main():
    if not ASM or not os.path.exists(ASM):
        print("SKIP: ASMIIGS_BIN not set or missing")
        return 77
    bad = 0
    with tempfile.TemporaryDirectory(prefix="brbound_") as td:
        for pad, want_head, want_len in ((125, b"\xf0\x7d", 2 + 125 + 1), (126, b"\xf0\x7e", 2 + 126 + 1),
                                         (127, b"\xf0\x7f", 2 + 127 + 1)):
            for other in (False, True):
                r, code = build(td, "t", src(pad, other))
                b = code.get("B") if code else None
                ok = b is not None and b[:2] == want_head and len(b) == want_len
                print("%s +%d same-named label in another PROC=%s -> %r" % ("PASS" if ok else "FAIL", pad, other, b[:6] if b else r.stderr[:200]))
                bad += not ok
        for other in (False, True):
            r, code = build(td, "t", src(128, other))
            b = code.get("B") if code else None
            ok = b is not None and b[0] == 0xD0 and b[1] == 0x03 and len(b) == 5 + 128 + 1
            print("%s +128 needs the 5-byte inverted branch + BRL (other PROC=%s) -> %r" % ("PASS" if ok else "FAIL", other, b[:6] if b else r.stderr[:200]))
            bad += not ok
    print("\n%s: asmiigs_branch_boundary_samename" % ("FAIL (%d)" % bad if bad else "PASS"))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
