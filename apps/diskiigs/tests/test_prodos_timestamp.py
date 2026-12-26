#!/usr/bin/env python3
"""ProDOS date/time words must use the real bit layout.  Ledger DSK-01.

`pack_prodos_time()` returned `(hour << 6) | minute`, putting the hour at bits
6-10.  ProDOS packs a time word as `000hhhhh00mmmmmm` -- minutes in the low byte
(bits 0-5), hours in the high byte (bits 8-12).  So the stored hour read back as
hour/4 and the stored minute picked up the hour's low two bits: **every**
timestamp the library wrote was wrong.

The correct layout was already stated in the same file, in the comment on the
volume-header minting code.  Two halves of one file disagreed, and the half with
the comment was right.

The test pins the epoch with SOURCE_DATE_EPOCH -- which libdisk already honours
for reproducible images -- so the expected word is computable rather than
whatever the wall clock happens to say.
"""
from __future__ import annotations

import argparse
import os
import struct
import subprocess
import sys
import tempfile
import time
from pathlib import Path

EPOCH = 1700000000          # 2023-11-14 22:13:20 UTC

# ProDOS directory entry, offsets from the start of the 39-byte entry.
ENT_CREATE_TIME = 0x1A
ENT_MOD_TIME = 0x23

failures: list[str] = []


def check(label: str, ok: bool, detail: str = "") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def entry_offset(image: Path, name: bytes) -> int | None:
    """Locate a directory entry in the volume directory key block (block 2)."""
    blk = image.read_bytes()[0x400:0x600]
    i = blk.find(name)
    return (i - 1) if i > 0 else None


def word_at(image: Path, ent: int, off: int) -> int:
    blk = image.read_bytes()[0x400:0x600]
    return struct.unpack_from("<H", blk, ent + off)[0]


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--diskiigs", required=True)
    args = ap.parse_args()
    if not Path(args.diskiigs).exists():
        print(f"SKIP: diskiigs not present ({args.diskiigs})")
        return 0

    env = dict(os.environ)
    env["SOURCE_DATE_EPOCH"] = str(EPOCH)
    # libdisk stamps from UTC so that a pinned epoch gives a pinned image.
    utc = time.gmtime(EPOCH)
    want = ((utc.tm_hour & 0x1F) << 8) | (utc.tm_min & 0x3F)
    print(f"epoch {EPOCH} -> {utc.tm_hour:02d}:{utc.tm_min:02d} UTC, "
          f"expected time word ${want:04X}")

    tmp = Path(tempfile.mkdtemp(prefix="dsk01_"))
    img = tmp / "t.po"
    src = tmp / "f.txt"
    src.write_bytes(b"hello world")

    for cmd in ([args.diskiigs, "create", str(img), "280", "TEST"],
                [args.diskiigs, "add", str(img), str(src), "F.TXT"]):
        r = subprocess.run(cmd, capture_output=True, text=True, env=env, cwd=tmp)
        if r.returncode != 0:
            print(f"FAIL: {' '.join(cmd)} -> rc={r.returncode}\n{r.stdout}{r.stderr}")
            return 1

    ent = entry_offset(img, b"F.TXT")
    if ent is None:
        print("FAIL: no F.TXT directory entry found in block 2")
        return 1

    ct = word_at(img, ent, ENT_CREATE_TIME)
    mt = word_at(img, ent, ENT_MOD_TIME)

    check("creation time uses the ProDOS bit layout", ct == want,
          f"got ${ct:04X}, want ${want:04X}")
    check("last-modified time uses the ProDOS bit layout", mt == want,
          f"got ${mt:04X}, want ${want:04X}")
    # The old packing is a specific wrong value; naming it makes a regression
    # obvious rather than merely "not equal".
    old = ((utc.tm_hour & 0x1F) << 6) | (utc.tm_min & 0x3F)
    check("not the old (hour << 6) packing", ct != old, f"old form would be ${old:04X}")
    check("hour survives the round trip", ((ct >> 8) & 0x1F) == utc.tm_hour,
          f"decoded hour {(ct >> 8) & 0x1F}")
    check("minute survives the round trip", (ct & 0x3F) == utc.tm_min,
          f"decoded minute {ct & 0x3F}")

    print()
    if failures:
        print(f"FAIL: prodos_timestamp - {len(failures)} assertion(s): {failures}")
        return 1
    print("PASS: prodos_timestamp - date/time words match the ProDOS layout")
    return 0


if __name__ == "__main__":
    sys.exit(main())
