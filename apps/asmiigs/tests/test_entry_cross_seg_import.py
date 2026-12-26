#!/usr/bin/env python3
"""An ENTRY label defined in one SEG is reachable from an IMPORT in another SEG.

GSOS61-39 made ENTRY file-scope: the label is no longer an OMF GLOBAL, so
another segment of the same assembly can only reach it as a cINTERSEG.  Apple's
SERIAL.aii does exactly that -- `ENTRY GETSTAT` in one `SEG`, `import GETSTAT`
and `jsr GETSTAT` in another -- and it stopped linking ("unresolved external
GETSTAT", byte_diff_serial red since badb56f).

Cause: inside a SEG/SECTION block the per-PROC alias path
(`reuse_plain_fallback` in codegen_define_label) treats an existing FORWARD raw
symbol as a "top-level ENTRY declaration that a same-named LOCAL must not
consume" and reuses it instead of defining the label.  Here the label IS the
ENTRY name, so the ENTRY's own forward symbol was never defined: it stayed an
undefined forward reference with segment 0, the importing SEG saw an
unresolved external, and asmiigs emitted `$EB EXPR PushLabel GETSTAT` -- which
no linker can satisfy because the name is no longer a GLOBAL.

Asserted, per fixture:
  * the importing SEG's `jsr GETSTAT` is a cINTERSEG to the defining SEG at the
    label's offset (not an EXPR/PushLabel to an unresolvable name);
  * the label is not emitted as a GLOBAL (GSOS61-39 stays in force);
  * the object links with no unresolved external.
The control fixture (no SEG directives, one segment per PROC) must keep
working: it did before the fix.
"""
from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
import tempfile

SRC_SEG = """  SEG 'S1'
A PROC EXPORT
  ENTRY GETSTAT
  longa off
  nop
GETSTAT rts
  ENDP
  SEG 'S2'
B PROC EXPORT
  import GETSTAT
  jsr GETSTAT
  rts
  ENDP
"""

SRC_NOSEG = SRC_SEG.replace("  SEG 'S1'\n", "").replace("  SEG 'S2'\n", "")

LABEL_OFF = 0x01  # `nop` then GETSTAT
INTER_RE = re.compile(
    r"cINTERSEG\s+size=2\s+shift=0\s+off=\$0001\s+seg=\d+\s+segoff=\$([0-9A-Fa-f]+)")


def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True, timeout=180,
                          errors="replace")


def check(args, src, label, fails):
    with tempfile.TemporaryDirectory() as td:
        s = os.path.join(td, "e.s")
        o = os.path.join(td, "e.omf")
        b = os.path.join(td, "e.bin")
        with open(s, "w", newline="\n") as fh:
            fh.write(src)
        r = run([args.asmiigs, s, "-o", o])
        if r.returncode != 0:
            fails.append("%s: fixture did not assemble\n%s%s" % (label, r.stdout, r.stderr))
            return
        d = run([args.dumpiigs, o])
        dump = d.stdout
        # ASM-124: a private GLOBAL (priv=1) is file scope; only a public one fails.
        if re.search(r"GLOBAL\s+sym=GETSTAT\s+type=\S+\s+priv=0", dump):
            fails.append("%s: ENTRY GETSTAT was emitted as a GLOBAL (GSOS61-39)" % label)
        if "PushLabel" in dump or re.search(r"EXPR\s+numbytes=2", dump):
            fails.append("%s: `jsr GETSTAT` was emitted as an EXPR reference "
                         "to an unresolvable name instead of a cINTERSEG" % label)
        m = INTER_RE.search(dump)
        if not m:
            fails.append("%s: `jsr GETSTAT` emitted no cINTERSEG at $0001\n%s" % (label, dump))
        elif int(m.group(1), 16) != LABEL_OFF:
            fails.append("%s: cINTERSEG targets $%s, the label is at $%02X"
                         % (label, m.group(1), LABEL_OFF))
        lk = run([args.linkiigs, "--format", "binary", "--base", "0xFF0000", o, "-o", b])
        if lk.returncode != 0 or "nresolved" in (lk.stdout + lk.stderr):
            fails.append("%s: link failed (rc=%d)\n%s%s"
                         % (label, lk.returncode, lk.stdout, lk.stderr))


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--dumpiigs", required=True)
    ap.add_argument("--linkiigs", required=True)
    args = ap.parse_args()
    fails = []
    check(args, SRC_SEG, "ENTRY across SEG", fails)
    check(args, SRC_NOSEG, "ENTRY across PROC segments (control)", fails)
    if fails:
        for f in fails:
            print("FAIL: " + f)
        return 1
    print("PASS: an ENTRY label is reachable from another segment's IMPORT as a cINTERSEG")
    return 0


if __name__ == "__main__":
    sys.exit(main())