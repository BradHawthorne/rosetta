#!/usr/bin/env python3
"""A SEG after the PROCs leaves the PROCs as they were.  Ledger ASM-seg-reset.

MPW IIGS C puts a unit's data after its code, in SEG '~globals' and SEG '~arrays' (Apple's
FOLDERPRIV; ledger CG-mpw-data).  Source of that shape -- PROCs, then a SEG holding data --
assembled wrong:

  * pass 1 gave each PROC its own segment and defined a PROC's `_` labels in it;
  * the SEG set `in_section`, which nothing cleared, so pass 2 began inside the section:
    each PROC was taken for a label in it, its code went into `~MAIN`, and its `_` labels were
    looked up under `~MAIN`'s number.  A forward branch to one (`BRA _L1`) found nothing and
    became an external reference ("External reference: _L1 (treated as external)"), which no
    link can resolve.

Each walk now starts outside any section, as it starts in `~MAIN`.

Asserted, with the SEG and (control) without:
  * no external-reference warning and no EXPR naming `_L1`;
  * the PROC's code is in its own segment `main`, not `~MAIN`;
  * with the SEG, the data is in segment `~globals`, and `main` reaches it by a cINTERSEG;
  * the object links with no unresolved reference.
"""
from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
import tempfile

SRC = """        LONGA ON
        LONGI ON
        EXPORT main
main    PROC
        BRA _L1
        NOP
_L1     LDA d1
        RTL
        ENDP
{seg}d1      DC I2'5'
        END
"""


def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True, timeout=180, errors="replace")


def segments(dump):
    """{name: [record lines]} from dumpiigs output."""
    out, cur = {}, None
    for ln in dump.splitlines():
        m = re.match(r'\s*segment \d+ .*name="([^"]*)"', ln)
        if m:
            cur = m.group(1)
            out[cur] = []
        elif cur is not None:
            out[cur].append(ln)
    return out


def check(args, with_seg, fails):
    label = "with SEG" if with_seg else "without SEG"
    src = SRC.format(seg="        SEG '~globals'\n" if with_seg else "")
    with tempfile.TemporaryDirectory() as td:
        s, o, b = (os.path.join(td, n) for n in ("t.s", "t.omf", "t.bin"))
        with open(s, "w", newline="\n") as fh:
            fh.write(src)
        r = run([args.asmiigs, s, "-o", o])
        if r.returncode != 0:
            fails.append("%s: did not assemble\n%s%s" % (label, r.stdout, r.stderr))
            return
        if "External reference" in r.stdout + r.stderr:
            fails.append("%s: %s" % (label, (r.stdout + r.stderr).strip()))
        dump = run([args.dumpiigs, o]).stdout
        if "label=_L1" in dump:
            fails.append("%s: `BRA _L1` was emitted as an expression naming _L1" % label)
        segs = segments(dump)
        code = segs.get("main", [])
        if not any("CONST" in ln for ln in code):
            fails.append("%s: the PROC's code is not in segment `main`: %s" % (
                label, {k: [x.strip() for x in v] for k, v in segs.items()}))
        if any("CONST" in ln for ln in segs.get("~MAIN", [])) and with_seg:
            fails.append("%s: code or data in ~MAIN" % label)
        if with_seg:
            if not any("CONST" in ln for ln in segs.get("~globals", [])):
                fails.append("%s: d1 is not in segment ~globals" % label)
            if not any("cINTERSEG" in ln for ln in code):
                fails.append("%s: `LDA d1` is not a cINTERSEG to ~globals" % label)
        r = run([args.linkiigs, o, "-o", b])
        if r.returncode != 0:
            fails.append("%s: link failed\n%s%s" % (label, r.stdout, r.stderr))
    print("  %s  %s" % ("FAIL" if fails else "PASS", label))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--dumpiigs", required=True)
    ap.add_argument("--linkiigs", required=True)
    args = ap.parse_args()
    fails: list[str] = []
    check(args, False, fails)
    check(args, True, fails)
    for f in fails:
        print("FAIL:", f)
    print("%d failure(s)" % len(fails))
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
