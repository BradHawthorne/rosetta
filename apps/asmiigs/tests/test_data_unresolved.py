#!/usr/bin/env python3
"""An unresolved name in a DATA directive must not assemble to zeros.  ASM-52.

ASM-51 fixed this for instruction operands: an undefined name assembled to
zeros, the object carried no external reference, the link succeeded, and a
wrong object shipped with every stage exiting 0.  The data directives still
did it.  `DW nowhere`, with `nowhere` in no symbol table anywhere, emitted
CONST $0000 -- no EXPR record, no diagnostic, exit 0.

The check that should have caught it, `dd_expr_strict`, was already in the
file and gated behind an env var that is off by default, so nothing in the
tree had ever run it.  That is why this test drives the DEFAULT invocation:
a test that had to set `ASM_EXPR_STRICT` would have passed for years while
every real build stayed silent.

ORCA's scoping rule reaches the same place from a second direction, and the
fourth case below is it: a label inside a PROC is not visible outside it
unless ENTRY'd, so `DW inner` into another segment lands on the same path.
The ENTRY case is the control -- it must still produce a real cINTERSEG, or
the fix has broken legitimate cross-segment references, which is the more
expensive failure of the two.
"""
from __future__ import annotations

import argparse
import os
import subprocess
import sys
import tempfile

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)),
                                "..", "..", "..", "scripts"))
from corpus_roundtrip import segment_code  # noqa: E402

HEAD = "         MACHINE 65816\n         LONGA OFF\n         LONGI OFF\n"

UNDEFINED = HEAD + "SEGA     PROC\n         DW    nowhere\n         ENDP\n"

CROSS_PROC = (HEAD +
              "SEGA     PROC\n         DW    inner\n         ENDP\n"
              "SEGB     PROC\n         DB    $11,$22,$33\n"
              "inner    DB    $AA,$BB\n         ENDP\n")

WITH_ENTRY = (HEAD +
              "SEGA     PROC\n         DW    inner\n         ENDP\n"
              "SEGB     PROC\n         ENTRY inner\n         DB    $11,$22,$33\n"
              "inner    DB    $AA,$BB\n         ENDP\n")


def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True, timeout=180,
                          errors="replace")


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--linkiigs", required=True)
    ap.add_argument("--dumpiigs", required=True)
    args = ap.parse_args()

    fails = []
    with tempfile.TemporaryDirectory() as td:
        def build(name, src, extra=()):
            s = os.path.join(td, name + ".s")
            o = os.path.join(td, name + ".omf")
            with open(s, "w", newline="\n") as fh:
                fh.write(src)
            r = run([args.asmiigs, s, "-o", o] + list(extra))
            return o, r

        # 1. A name defined nowhere must be reported, and must reach the object
        #    as an external reference rather than as two zero bytes.
        o, r = build("undef", UNDEFINED)
        text = r.stdout + r.stderr
        if "nowhere" not in text:
            fails.append("DW to an undefined name assembled with no diagnostic "
                         "(ASM-52).  output: %r" % text[-200:])
        d = run([args.dumpiigs, o]).stdout
        if "nowhere" not in d:
            fails.append("the object carries no external reference for "
                         "'nowhere'; the value was silently zeroed (ASM-52)")

        # 2. ...and the LINKER must then refuse it.  This is the assertion that
        #    matters: before the fix the link SUCCEEDED on a wrong object.
        lk = run([args.linkiigs, o, "-o", os.path.join(td, "undef.lnk")])
        if lk.returncode == 0:
            fails.append("the link SUCCEEDED with 'nowhere' unresolved -- a "
                         "wrong object shipped with every stage exiting 0")
        elif "nowhere" not in (lk.stdout + lk.stderr):
            fails.append("the link failed without naming 'nowhere'")

        # 3. --strict-symbols promotes it to an assembly error, as for
        #    instruction operands.
        _, rs = build("strict", UNDEFINED, ["--strict-symbols"])
        if rs.returncode == 0:
            fails.append("--strict-symbols did not fail the assembly (ASM-52)")

        # 4. A label in another PROC is not visible without ENTRY, and takes the
        #    same path.
        o2, r2 = build("cross", CROSS_PROC)
        if "inner" not in (r2.stdout + r2.stderr):
            fails.append("DW to a label in another PROC assembled silently")
        lk2 = run([args.linkiigs, o2, "-o", os.path.join(td, "cross.lnk")])
        if lk2.returncode == 0:
            fails.append("the link SUCCEEDED with a cross-PROC 'inner' that is "
                         "not exported")

        # 5. CONTROL.  With ENTRY it is a legitimate cross-segment reference and
        #    must still relocate -- and must NOT warn.
        o3, r3 = build("entry", WITH_ENTRY)
        if r3.returncode != 0:
            fails.append("the ENTRY form no longer assembles: %s"
                         % (r3.stdout + r3.stderr)[-200:])
        else:
            d3 = run([args.dumpiigs, o3]).stdout
            if "INTERSEG" not in d3:
                fails.append("the ENTRY form lost its INTERSEG relocation -- "
                             "legitimate cross-segment references are broken")
            if "External reference: inner" in (r3.stdout + r3.stderr):
                fails.append("the ENTRY form warns; an exported label is "
                             "resolved, not external")
            segs = segment_code(o3)
            if not segs:
                fails.append("the ENTRY form produced an unreadable object")

    if fails:
        for f in fails:
            print("FAIL: " + f)
        return 1
    print("PASS: unresolved data operands are reported, reach the object as "
          "imports, and the linker refuses them")
    return 0


if __name__ == "__main__":
    sys.exit(main())
