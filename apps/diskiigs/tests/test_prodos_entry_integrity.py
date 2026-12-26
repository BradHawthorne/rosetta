#!/usr/bin/env python3
"""ProDOS directory-entry and block-ownership integrity.  Ledger DSK-02, DSK-03.

DSK-02 -- deleting an extended (forked) file leaked every one of its blocks.
`libdisk_delete_file()` and `delete_directory_recursive()` both dispatched on
storage types $01/$02/$03 only, so type $05 fell through: no fork blocks, no
index blocks and no extended key block were freed, while the directory entry was
still cleared and file_count decremented.  `libdisk_add_forked_file()` writes
such files, so the library could create what it could not delete -- and the
delete returned rc=0.

DSK-03 -- `header_pointer` at entry +$25..$26 was never written.  The entry is
zero-initialised and all three writers stopped at +$24, so every file,
subdirectory and extended file shipped with header_pointer = 0.  ProDOS 8, GS/OS
and CiderPress read that as a damaged entry, and a real ProDOS delete would
decrement file_count in the wrong directory header.

The free-block count is the assertion for DSK-02 precisely because the delete
*succeeded*: rc was 0 and the file vanished from the listing.  Only the volume's
own accounting shows the leak.
"""
from __future__ import annotations

import argparse
import os
import re
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

ENT_KEY_BLOCK = 0x11
ENT_HEADER_PTR = 0x25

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
    tmp = Path(tempfile.mkdtemp(prefix="dsk0203_"))

    def run(*cmd):
        return subprocess.run([exe, *cmd], capture_output=True, text=True,
                              env=env, cwd=tmp)

    def free_blocks(img: str) -> int | None:
        m = re.search(r"Free blocks:\s*(\d+)", run("info", img).stdout)
        return int(m.group(1)) if m else None

    (tmp / "d.bin").write_bytes(b"D" * 5000)     # multi-block data fork
    (tmp / "r.bin").write_bytes(b"R" * 600)      # multi-block resource fork
    (tmp / "f.txt").write_bytes(b"hello")

    # ---- DSK-02: forked create/delete must be block-neutral ---------------
    print("DSK-02: forked files free their blocks on delete")
    run("create", "a.po", "280", "TEST")
    base = free_blocks("a.po")
    run("add-forked", "a.po", "d.bin", "r.bin", "FORKED")
    used = free_blocks("a.po")
    check("adding a forked file consumes blocks", used is not None and used < base,
          f"{base} -> {used}")
    r = run("delete", "a.po", "FORKED")
    after = free_blocks("a.po")
    check("delete reports success", r.returncode == 0, f"rc={r.returncode}")
    check("delete returns the volume to its original free count",
          after == base, f"{base} -> {used} -> {after}")

    # ---- DSK-02: the same gap existed in the recursive deleter ------------
    print("\nDSK-02: recursive delete frees a forked file inside a directory")
    run("create", "b.po", "280", "TEST")
    base2 = free_blocks("b.po")
    run("mkdir", "b.po", "SUB")
    run("add-forked", "b.po", "d.bin", "r.bin", "SUB/FORKED")
    used2 = free_blocks("b.po")
    run("delete", "b.po", "SUB", "-r")
    after2 = free_blocks("b.po")
    check("recursive delete is block-neutral", after2 == base2,
          f"{base2} -> {used2} -> {after2}")

    # ---- DSK-03: header_pointer on every entry ---------------------------
    print("\nDSK-03: every entry carries its owning directory's key block")
    run("create", "c.po", "280", "TEST")
    run("add", "c.po", "f.txt", "F.TXT")
    run("mkdir", "c.po", "SUBDIR")
    run("add", "c.po", "f.txt", "SUBDIR/INNER")
    img = (tmp / "c.po").read_bytes()

    def entry_in(block: int, name: bytes):
        d = img[block * 512:(block + 1) * 512]
        i = d.find(name)
        return (d, i - 1) if i > 0 else (d, None)

    root, e = entry_in(2, b"F.TXT")
    check("root file header_pointer == 2",
          e is not None and struct.unpack_from("<H", root, e + ENT_HEADER_PTR)[0] == 2,
          "" if e is None else f"got {struct.unpack_from('<H', root, e + ENT_HEADER_PTR)[0]}")

    root, e = entry_in(2, b"SUBDIR")
    sub_key = struct.unpack_from("<H", root, e + ENT_KEY_BLOCK)[0] if e else None
    check("subdirectory header_pointer == 2",
          e is not None and struct.unpack_from("<H", root, e + ENT_HEADER_PTR)[0] == 2,
          "" if e is None else f"got {struct.unpack_from('<H', root, e + ENT_HEADER_PTR)[0]}")

    if sub_key:
        sd, e2 = entry_in(sub_key, b"INNER")
        got = struct.unpack_from("<H", sd, e2 + ENT_HEADER_PTR)[0] if e2 else None
        check("nested file header_pointer == its parent's key block",
              got == sub_key, f"got {got}, want {sub_key}")

    print()
    if failures:
        print(f"FAIL: prodos_entry_integrity - {len(failures)} assertion(s): {failures}")
        return 1
    print("PASS: prodos_entry_integrity - forked deletes are block-neutral and "
          "every entry names its owning directory")
    return 0


if __name__ == "__main__":
    sys.exit(main())
