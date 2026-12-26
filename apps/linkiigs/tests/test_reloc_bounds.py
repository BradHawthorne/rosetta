#!/usr/bin/env python3
"""A relocation whose patch site is outside its segment must not link.  LNK-08.

`ll_reloc_site_in_bounds()` was applied to `$E2` RELOC and `$E3` INTERSEG only.
The three compressed forms -- `$F5` cRELOC, `$F6` cINTERSEG and `$F7` SUPER --
had no check at all, and at apply time an out-of-range site was skipped
*silently* while `generate_output()` re-emitted the record with the bogus
offset.  A cRELOC offset patched to a wild value in a 13-byte segment linked
with rc=0, no diagnostic, and shipped a relocation the GS/OS loader would apply
past the end of the segment.

Both directions are asserted: the untouched object must still link, so the guard
cannot be satisfied by refusing everything.
"""
from __future__ import annotations

import argparse
import subprocess
import sys
import tempfile
from pathlib import Path

SRC = """        LONGA ON
main    START
        LDA >tbl
        RTL
tbl     DC I4'main'
        DC I4'tbl'
        END
"""


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--linkiigs", required=True)
    args = ap.parse_args()
    for tool in (args.asmiigs, args.linkiigs):
        if not Path(tool).exists():
            print("SKIP: %s not present" % tool)
            return 0

    tmp = Path(tempfile.mkdtemp(prefix="lnk08_"))
    (tmp / "m.s").write_text(SRC)

    failures: list[str] = []

    def check(label, ok, detail=""):
        print("  %s  %s%s" % ("PASS" if ok else "FAIL", label,
                              ("   " + str(detail)) if detail else ""))
        if not ok:
            failures.append(label)

    r = subprocess.run([args.asmiigs, "m.s", "-o", "m.omf"],
                       capture_output=True, text=True, cwd=tmp)
    if r.returncode != 0 or not (tmp / "m.omf").exists():
        print("FAIL: fixture did not assemble (rc=%d)" % r.returncode)
        print((r.stdout + r.stderr)[-1500:])
        return 1

    obj = bytearray((tmp / "m.omf").read_bytes())

    # cRELOC ($F5): type(1) size(1) shift(1) offset(2) value(2)
    i = -1
    for k in range(len(obj) - 7):
        if obj[k] == 0xF5 and obj[k + 1] in (2, 3, 4) and obj[k + 2] == 0:
            i = k
            break
    if i < 0:
        print("FAIL: fixture produced no cRELOC to corrupt")
        return 1

    good = tmp / "good.out"
    r = subprocess.run([args.linkiigs, "m.omf", "-o", good.name],
                       capture_output=True, text=True, cwd=tmp)
    check("the untouched object links", r.returncode == 0 and good.exists(),
          "rc=%d" % r.returncode)

    obj[i + 3] = 0xFF
    obj[i + 4] = 0xFF          # offset := $FFFF, far past a 13-byte segment
    (tmp / "bad.omf").write_bytes(bytes(obj))

    bad = tmp / "bad.out"
    if bad.exists():
        bad.unlink()
    r = subprocess.run([args.linkiigs, "bad.omf", "-o", bad.name],
                       capture_output=True, text=True, cwd=tmp)
    combined = r.stdout + r.stderr
    check("a wild cRELOC offset exits non-zero", r.returncode != 0,
          "rc=%d" % r.returncode)
    check("  ...and writes no output", not bad.exists())
    check("  ...and liblink names the record it dropped",
          "cRELOC ($F5)" in combined,
          combined.strip().splitlines()[:1])
    check("  ...and linkiigs says why it refused",
          "truncated relocation set" in combined,
          combined.strip().splitlines()[-1:])

    print()
    if failures:
        print("FAIL: linkiigs_reloc_bounds - %d assertion(s): %s"
              % (len(failures), failures))
        return 1
    print("PASS: linkiigs_reloc_bounds - an out-of-range patch site is refused")
    return 0


if __name__ == "__main__":
    sys.exit(main())
