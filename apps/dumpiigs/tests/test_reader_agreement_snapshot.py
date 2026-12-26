#!/usr/bin/env python3
"""omf_reader_agreement reads a private snapshot of the build tree's objects.  Ledger TST-23.

test_reader_agreement.py globs every *.omf under the build directory.  Under
`ctest -j2` another test can delete its own temporary object between the glob
and the read: a full run on 2026-11-05 failed with FileNotFoundError on
`apps/asmiigs/_scope2/on.omf` and passed when rerun alone.

snapshot_corpus(paths, cutoff, dest) copies each object that still exists and
is new enough into `dest`, and skips one that vanished.  The readers then work
on the copies, which nothing else touches.

Checks:
  - a path that no longer exists is skipped, not raised;
  - an object older than the cutoff is left out;
  - a kept object is copied byte for byte into dest, with distinct names for
    objects that share a basename.
"""
from __future__ import annotations

import importlib.util
import os
import sys
import tempfile
from pathlib import Path

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def main() -> int:
    here = Path(__file__).resolve().parent
    spec = importlib.util.spec_from_file_location("reader_agreement", here / "test_reader_agreement.py")
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    snap = getattr(mod, "snapshot_corpus", None)
    check("test_reader_agreement.py provides snapshot_corpus", callable(snap))
    if not callable(snap):
        print("FAIL")
        return 1
    with tempfile.TemporaryDirectory(prefix="tst23_") as td:
        td = Path(td)
        (td / "a").mkdir(); (td / "b").mkdir(); (td / "out").mkdir()
        new1, new2, old = td / "a" / "x.omf", td / "b" / "x.omf", td / "a" / "old.omf"
        new1.write_bytes(b"one"); new2.write_bytes(b"two"); old.write_bytes(b"old")
        os.utime(old, (1_000_000, 1_000_000))
        gone = td / "a" / "gone.omf"
        try:
            got = snap([str(new1), str(gone), str(old), str(new2)], 2_000_000, str(td / "out"))
            raised = None
        except Exception as e:  # noqa: BLE001
            got, raised = [], e
        check("a vanished object is skipped, not raised", raised is None, repr(raised) if raised else "")
        contents = sorted(Path(p).read_bytes() for p in got)
        check("only the two new objects are kept, byte for byte",
              contents == [b"one", b"two"], str(contents))
        check("the copies live in dest under distinct names",
              len({os.path.basename(p) for p in got}) == len(got) == 2 and
              all(Path(p).parent == td / "out" for p in got), str(got))
    print("FAIL" if failures else "PASS", f"({len(failures)} failure(s))" if failures else "")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
