#!/usr/bin/env python3
"""A diskiigs-minted ProDOS volume must be recognised as ProDOS.  Ledger DSK-04.

`diskiigs` carried its own copy of `prodos_header_valid`, reading
entry_length@+37, entries_per_block@+38 and bit_map_pointer@+41 -- each offset
two bytes too high.  libdisk's copy was corrected to +35/+36/+39, the real
ProDOS offsets, and the duplicate was not.  Every genuine ProDOS volume was
therefore rejected by the tool that had just written it.

The finding underneath is the duplication, not the offsets: two copies of one
predicate guarantee this class of drift.  There is now one, exported as
`libdisk_prodos_header_valid()`, and this test covers the four user-visible
surfaces that were wrong.
"""
from __future__ import annotations

import argparse
import os
import subprocess
import sys
import tempfile
from pathlib import Path

failures: list[str] = []


def check(label: str, ok: bool, detail: str = "") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--diskiigs", required=True)
    args = ap.parse_args()
    exe = args.diskiigs
    if not Path(exe).exists():
        print(f"SKIP: diskiigs not present ({exe})")
        return 0

    env = dict(os.environ)
    env.setdefault("SOURCE_DATE_EPOCH", "1700000000")
    tmp = Path(tempfile.mkdtemp(prefix="dsk04_"))

    def run(*cmd):
        return subprocess.run([exe, *cmd], capture_output=True, text=True,
                              env=env, cwd=tmp)

    img = "v.2mg"
    r = run("create", img, "280", "TEST")
    if r.returncode != 0:
        print(f"FAIL: create -> rc={r.returncode}\n{r.stdout}{r.stderr}")
        return 1

    out = run("img2-info", img).stdout
    check("img2-info reports the ProDOS header present",
          "ProDOS header: present" in out,
          [l for l in out.splitlines() if "ProDOS header" in l][:1])

    out = run("rwts-scan", img, "--json").stdout
    check("rwts-scan --json reports valid", '"valid":true' in out.replace(" ", ""),
          out.strip()[:60])

    r = run("rwts-extract", img, "out")
    check("rwts-extract succeeds", r.returncode == 0, f"rc={r.returncode}")

    # SmartPort partition classification: the wrong offsets made a real ProDOS
    # partition come out as Apple_Free, which also makes smartport-extract skip
    # it unless --all is passed.
    run("create", "p.po", "280", "PART")
    out = run("smartport-build", "sp.2mg", "p.po").stdout
    check("smartport-build classifies the partition as ProDOS",
          "Apple_PRODOS" in out, [l for l in out.splitlines() if "type=" in l][:1])
    check("  ...and not Apple_Free", "Apple_Free" not in out)

    out = run("smartport-info", "sp.2mg").stdout
    check("smartport-info reports fs=ProDOS", "fs=ProDOS" in out,
          [l for l in out.splitlines() if "Apple_" in l][-1:])

    print()
    if failures:
        print(f"FAIL: prodos_header_detect - {len(failures)} assertion(s): {failures}")
        return 1
    print("PASS: prodos_header_detect - a minted ProDOS volume is recognised as ProDOS")
    return 0


if __name__ == "__main__":
    sys.exit(main())
