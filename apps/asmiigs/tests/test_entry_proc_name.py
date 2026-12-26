#!/usr/bin/env python3
"""A file-scope `ENTRY name` does not take a private label over a PROC named `name`.

First-principles unit 17 (X3 candidate; repro gsos61 evidence/repro/entry_shadow.aii).

    entry upd            <- file scope: a declaration
    A    PROC  ... bne upd ... upd nop ... ENDP      (A's own private `upd`)
    B    PROC  jsr upd                               (another PROC calls `upd`)
    upd  PROC  rts                                   (the PROC named upd)

`jsr upd` in B assembled to `20 07 00` (A's private label, the first definition in the file) instead of `20 00 00`
(PROC upd).  A PROC name is a public definition of its own.  So the ENTRY declaration is satisfied by the PROC, and
A's `upd` stays what a bare label always is: local to its PROC.  The ENTRY only has to name a label inside some PROC
when no PROC of that name exists; that case is unchanged (the file-scope lists in the toolbox sources name PROC-internal
labels; see test_entry_inproc_binding / test_entry_file_scope).

Checked by the code image: the source with the ENTRY line must assemble to exactly what the same source without it does.
usage: ASMIIGS_BIN=... test_entry_proc_name.py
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

BODY = """\
\tmachine m65816
%s\
A\tproc
\tnop
\tbne upd
\tlda upd
\tnop
upd\tnop
\trts
\tendp
B\tproc
\tjsr upd
\trts
\tendp
upd\tproc
\trts
\tendp
\tend
"""

# no PROC named `shared`: the file-scope ENTRY names the label inside A, and B calls it
NOPROC = """\
\tmachine m65816
\tentry shared
A\tproc
\tnop
shared\tnop
\trts
\tendp
B\tproc
\tjsr shared
\trts
\tendp
\tend
"""


def build(td, name, text):
    p = os.path.join(td, name + ".aii")
    with open(p, "w", newline="\n", encoding="ascii") as f:
        f.write(text)
    out = os.path.join(td, name + ".omf")
    r = subprocess.run([ASM, p, "-o", out], capture_output=True, text=True, timeout=120)
    return r, (segment_code(out) if r.returncode == 0 and os.path.exists(out) else None)


def main():
    if not ASM or not os.path.exists(ASM):
        print("SKIP: ASMIIGS_BIN not set or missing")
        return 77
    bad = 0

    def report(name, ok, detail=""):
        nonlocal bad
        print("%s %s%s" % ("PASS" if ok else "FAIL", name, "" if ok else "\n  " + detail))
        bad += not ok

    with tempfile.TemporaryDirectory(prefix="entryproc_") as td:
        r1, with_entry = build(td, "with", BODY % "\tentry upd\n")
        r2, without = build(td, "without", BODY % "")
        report("both assemble", with_entry is not None and without is not None,
               (r1.stderr or r1.stdout)[:200] + (r2.stderr or r2.stdout)[:200])
        report("the ENTRY line does not change the code image", with_entry == without and with_entry is not None,
               "with %r\n  without %r" % (with_entry, without))
        wd = {n: bytes(d) for n, d in with_entry} if with_entry else {}
        report("B calls the PROC named upd (offset 0), A's own references stay on A's label",
               wd.get("B", b"")[:3] == b"\x20\x00\x00" and wd.get("A", b"")[:1] == b"\xea",
               repr(wd))
        report("no MULTIDEF for the name", "MULTIDEF" not in (r1.stdout + r1.stderr), (r1.stdout + r1.stderr)[:300])
        # with the file-scope ENTRY and no PROC of that name, B reaches A's label (unchanged behavior)
        r3, a = build(td, "noproc", NOPROC)
        ok = a is not None and any(b"\x20" in bytes(d) for _, d in a)
        data = {n: bytes(d) for n, d in a} if a else {}
        b_seg = data.get("B")
        a_seg = data.get("A")
        report("file-scope ENTRY of an in-PROC label with no PROC of that name: B's jsr lands on A's label",
               b_seg is not None and a_seg is not None and b_seg[0] == 0x20 and b_seg[1:3] == b"\x01\x00",
               "A=%r B=%r" % (a_seg, b_seg))
    print("\n%s: asmiigs_entry_proc_name" % ("FAIL (%d)" % bad if bad else "PASS"))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())