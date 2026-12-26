#!/usr/bin/env python3
"""diskiigs build --manifest names a full volume (ROS-4).

Building the Christmas 2026 disk overflowed the 800K volume and diskiigs said
only "manifest: cannot add XMAS2026" -- it read like a bad path.  A file that
does not fit now reports "volume full (needs N blocks, M free of T)", with the
ProDOS block count of its forks; a file that fits still builds.
"""
from __future__ import annotations

import argparse
import json
import re
import subprocess
import sys
import tempfile
from pathlib import Path


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--diskiigs", required=True, type=Path)
    args = ap.parse_args()
    fails = []
    with tempfile.TemporaryDirectory() as td:
        d = Path(td)
        (d / "small").write_bytes(bytes(range(256)) * 8)        # 2048 bytes: 4 + 1 index
        (d / "big").write_bytes(b"\xA5" * (300 * 1024))         # 600 blocks + 1 index + master
        (d / "rs").write_bytes(b"R" * 700)

        def build(name, files, blocks=280):
            m = {"volume": "FULL", "blocks": blocks, "bootable": False, "files": files}
            (d / (name + ".json")).write_text(json.dumps(m))
            return subprocess.run([str(args.diskiigs), "build", "--manifest", str(d / (name + ".json")),
                                   "-o", str(d / (name + ".po"))], capture_output=True, text=True, timeout=60)

        ok = build("fits", [{"path": "SMALL", "data": "small", "type": "06", "aux": "0000"}])
        if ok.returncode != 0:
            fails.append("a file that fits did not build: " + ok.stderr.strip())
        r = build("full", [{"path": "SMALL", "data": "small", "type": "06", "aux": "0000"},
                           {"path": "BIG", "data": "big", "type": "06", "aux": "0000"}])
        m = re.search(r"cannot add BIG: volume full \(needs (\d+) blocks, (\d+) free of 280\)", r.stderr)
        if r.returncode == 0 or not m:
            fails.append("data fork overflow not named: rc=%d %r" % (r.returncode, r.stderr.strip()))
        elif int(m.group(1)) != 600 + 1 + 3 or int(m.group(2)) >= 280:
            fails.append("wrong block counts: " + m.group(0))
        r = build("fullrs", [{"path": "BIGF", "data": "big", "rsrc": "rs", "type": "06", "aux": "0000"}])
        m = re.search(r"cannot add BIGF: volume full \(needs (\d+) blocks", r.stderr)
        if r.returncode == 0 or not m or int(m.group(1)) != 604 + 3 + 1:
            fails.append("forked overflow not named or miscounted: %r" % r.stderr.strip())
    for f in fails:
        print("FAIL  " + f)
    if fails:
        return 1
    print("PASS: a full volume is named with its block counts; a fitting file builds")
    return 0


if __name__ == "__main__":
    sys.exit(main())
