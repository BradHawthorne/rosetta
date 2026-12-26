#!/usr/bin/env python3
"""A label containing a dot must be DEFINED, not just referenceable.  ASM-53.

`expressions.c` explicitly scans `RECORD.field` in a reference -- and it must,
because ORCA's `RECORD` construct generates `<name>.RecordSize` and asmiigs
reads exactly such symbols out of OMF objects (`CustomTemplate.RecordSize`,
`GrowTemplate.RecordSize` in ControlMgr's).  The label field did not: it
stopped at the dot.

So the name could be referenced and never defined.  The reference scanned
whole, found nothing, and became an import; the assembler exited 0 and the
LINK failed.  A decompile of `ControlMgr/StatTextProc.asm` hit it with
`StatTextTemplate.RecordSize_L20`, defined and referenced in the SAME PROC.

The assertion is on the RELOCATION, not just on the exit code.  A reference
that resolves inside its own segment produces a `cRELOC`; one that became an
import produces an `EXPR` record and a link error.  Checking only that the
assembly succeeded would have passed against the broken build.

The undotted twin is the control: it must behave identically, which is what
says the dot is the only variable.
"""
from __future__ import annotations

import argparse
import os
import subprocess
import sys
import tempfile

SRC = """         MACHINE 65816
         LONGA OFF
         LONGI OFF
SEGA     PROC
         JSR  %s
         RTL
%s  LDA  $07,S
         RTS
         ENDP
"""


def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True, timeout=180,
                          errors="replace")


def build(args, td, name, label):
    s = os.path.join(td, name + ".s")
    o = os.path.join(td, name + ".omf")
    with open(s, "w", newline="\n") as fh:
        fh.write(SRC % (label, label))
    a = run([args.asmiigs, s, "-o", o])
    if a.returncode != 0:
        return None, None, "assemble failed: " + (a.stdout + a.stderr)[-200:]
    d = run([args.dumpiigs, o]).stdout
    lk = run([args.linkiigs, o, "-o", os.path.join(td, name + ".lnk")])
    return d, lk, None


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--linkiigs", required=True)
    ap.add_argument("--dumpiigs", required=True)
    args = ap.parse_args()

    fails = []
    with tempfile.TemporaryDirectory() as td:
        for name, label in (("plain", "Foo_Bar_L20"), ("dotted", "Foo.Bar_L20")):
            dump, lk, err = build(args, td, name, label)
            if err:
                fails.append("%s: %s" % (name, err))
                continue

            if "cRELOC" not in dump:
                fails.append(
                    "%s (`%s`): the same-segment reference did not produce a "
                    "cRELOC, so the label was never defined and the reference "
                    "became an import (ASM-53)" % (name, label))
            if "EXPR" in dump:
                fails.append(
                    "%s (`%s`): the object carries an EXPR record -- the "
                    "reference was treated as external" % (name, label))
            if lk.returncode != 0:
                fails.append("%s (`%s`): link failed: %s"
                             % (name, label, (lk.stdout + lk.stderr).strip()[:120]))

    if fails:
        for f in fails:
            print("FAIL: " + f)
        return 1
    print("PASS: a dotted label is defined and its reference relocates, "
          "identically to the undotted twin")
    return 0


if __name__ == "__main__":
    sys.exit(main())
