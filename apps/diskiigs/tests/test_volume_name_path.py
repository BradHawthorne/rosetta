#!/usr/bin/env python3
"""A path that starts with /<volume name> is the ProDOS absolute path (EXT-06).

External audit 2026-12-17, ledger EXT-06.  In ProDOS, /MYVOL/SUB names SUB in
the volume directory of the volume MYVOL.  diskiigs read every path as
volume-relative after dropping the leading slash, so on a volume named MYVOL,
'mkdir img /MYVOL/SUB' created a folder MYVOL in the root and SUB inside it,
and exited 0.

The rule (docs/internal/AUDIT_2026-08-28_LEDGER.md, EXT-06):
  * '/NAME/...' where NAME equals the volume name (case-insensitive) is
    absolute: NAME is dropped and the rest is taken from the volume directory;
    '/NAME' alone is the volume directory.
  * If the volume directory ALSO holds an entry called NAME, '/NAME/...' is
    ambiguous (it meant that entry before this fix) and is refused with an
    error that says how to write either meaning; nothing is changed.
  * Paths without a leading slash are volume-relative, as before, and so are
    '/OTHER/...' paths whose first component is not the volume name (the
    tree's documented and tested forms: SYSTEM/START, /LEAD/X).
"""
import argparse
import hashlib
import subprocess
import sys
import tempfile
from pathlib import Path

failures = []


def check(label, ok, detail=""):
    print(("  PASS  " if ok else "  FAIL  ") + label + (("   " + detail) if detail and not ok else ""))
    if not ok:
        failures.append(label)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--diskiigs", required=True)
    a = ap.parse_args()
    dk = str(Path(a.diskiigs).resolve())
    with tempfile.TemporaryDirectory(prefix="dsk-volpath-") as t:
        tmp = Path(t)
        (tmp / "f.bin").write_bytes(b"volume-name path\n")
        img = tmp / "v.po"

        def run(*args):
            return subprocess.run([dk, *map(str, args)], capture_output=True, text=True,
                                  errors="replace", timeout=60, cwd=tmp)

        def tree():
            r = run("list", img, "-R")
            return [line.strip().upper() for line in r.stdout.splitlines() if line.strip()]

        r = run("create", img, 280, "MYVOL")
        check("create volume MYVOL", r.returncode == 0, r.stderr[-200:])

        r = run("mkdir", img, "/MYVOL/SUB")
        check("mkdir /MYVOL/SUB succeeds", r.returncode == 0, r.stderr[-200:])
        t1 = tree()
        check("/MYVOL/SUB is SUB in the volume directory (no MYVOL folder)",
              "SUB" in t1 and not any(x.startswith("MYVOL") for x in t1), str(t1))

        r = run("add", img, tmp / "f.bin", "/myvol/SUB/F1", "06", "0000")
        check("add /myvol/SUB/F1 (case-insensitive volume name)", r.returncode == 0, r.stderr[-200:])
        check("F1 landed in SUB", "SUB/F1" in tree(), str(tree()))

        r = run("add", img, tmp / "f.bin", "/MYVOL/TOP", "06", "0000", "--mkdirs")
        check("add /MYVOL/TOP --mkdirs (parent is the volume directory)", r.returncode == 0,
              r.stderr[-200:])
        check("TOP is at the root", "TOP" in tree(), str(tree()))

        r = run("list", img, "/MYVOL")
        names = [x.strip().upper() for x in r.stdout.splitlines()]
        check("list /MYVOL lists the volume directory", r.returncode == 0 and "SUB" in names
              and "TOP" in names, r.stdout + r.stderr)

        out = tmp / "f1.out"
        r = run("extract", img, "/MYVOL/SUB/F1", out)
        check("extract /MYVOL/SUB/F1", r.returncode == 0 and out.is_file()
              and out.read_bytes() == b"volume-name path\n", r.stderr[-200:])

        # Unchanged forms: no leading slash, and a leading slash before a name
        # that is not the volume's.
        r = run("mkdir", img, "/LEAD/X")
        check("/LEAD/X is still volume-relative", r.returncode == 0 and "LEAD/X" in tree(),
              r.stderr[-200:])
        r = run("mkdir", img, "MYVOL/INNER")
        check("MYVOL/INNER (no slash) still names a folder MYVOL in the root",
              r.returncode == 0 and "MYVOL/INNER" in tree(), r.stderr[-200:] + str(tree()))

        # Now the root holds an entry named like the volume: the absolute form is ambiguous.
        before = hashlib.sha256(img.read_bytes()).hexdigest()
        r = run("mkdir", img, "/MYVOL/AMBIG")
        check("/MYVOL/AMBIG is refused once the root holds MYVOL", r.returncode != 0,
              r.stdout + r.stderr)
        check("the refusal explains the ambiguity", "ambiguous" in r.stderr.lower(), r.stderr[-300:])
        check("nothing was changed", hashlib.sha256(img.read_bytes()).hexdigest() == before)
        r = run("list", img, "/MYVOL/INNER")
        check("list /MYVOL/INNER is refused too (no silent guess)", r.returncode != 0
              and "ambiguous" in r.stderr.lower(), r.stdout + r.stderr)
        r = run("delete", img, "/MYVOL/SUB/F1")
        check("delete /MYVOL/SUB/F1 is refused too", r.returncode != 0
              and hashlib.sha256(img.read_bytes()).hexdigest() == before, r.stderr[-200:])
        r = run("delete", img, "SUB/F1")
        check("the volume-relative form still works", r.returncode == 0 and "SUB/F1" not in tree(),
              r.stderr[-200:])

    print(f"{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
