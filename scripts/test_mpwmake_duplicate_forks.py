#!/usr/bin/env python3
"""MPW `Duplicate -d` copies only the data fork and `-r` only the resource fork.  GSOS61-77.

A.U.G/Finder/EasyMount/EasyMount.make and A.U.G/CtlPanel/CtlPanelNDA/makefile put the product
together from two halves:

        delete -i EasyMount
        duplicate -y -d EasyMount.DataFork EasyMount
        duplicate -y -r EasyMount.RezFork  EasyMount

mpwmake took `-d`/`-r` as file names ("Duplicate expects a source and a destination").  A
resource fork is the `NAME.rsrc` file beside NAME, as `diskiigs extract --rsrc` names it.

Checks:
  - `duplicate -y -d D.data P` then `duplicate -y -r R.rez P`: P holds D.data's data fork and
    P.rsrc holds R.rez's resource fork (not R.rez's data fork);
  - `-d` keeps an existing destination resource fork;
  - `-r` into a missing destination makes an empty data fork;
  - plain `duplicate -y A B` still copies both forks.
"""
from __future__ import annotations

import argparse
import subprocess
import sys
import tempfile
from pathlib import Path

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", type=Path, required=True)
    ap.add_argument("--linkiigs", type=Path, required=True)
    ap.add_argument("--mpwmake", type=Path, required=True)
    a = ap.parse_args()
    with tempfile.TemporaryDirectory(prefix="mpwmake-dupf-") as tmp:
        cwd = Path(tmp)
        (cwd / "D.data").write_bytes(b"DATA")
        (cwd / "D.data.rsrc").write_bytes(b"WRONG-RSRC")
        (cwd / "R.rez").write_bytes(b"WRONG-DATA")
        (cwd / "R.rez.rsrc").write_bytes(b"RSRC")
        (cwd / "A").write_bytes(b"a-data")
        (cwd / "A.rsrc").write_bytes(b"a-rsrc")
        (cwd / "Makefile").write_text(
            "P ƒ D.data R.rez\n"
            "\tdelete -i P\n"
            "\tduplicate -y -d \tD.data \tP\n"
            "\tduplicate -y -r \tR.rez \tP\n"
            "keep ƒ\n\tduplicate -y -d D.data K\n"
            "fresh ƒ\n\tduplicate -y -r R.rez F\n"
            "both ƒ\n\tduplicate -y A B\n", encoding="utf-8", newline="\n")

        def run(target: str) -> subprocess.CompletedProcess:
            return subprocess.run([sys.executable, str(a.mpwmake.resolve()), "--file", "Makefile",
                                   "--target", target, "--root", str(cwd),
                                   "--asmiigs", str(a.asmiigs.resolve()),
                                   "--linkiigs", str(a.linkiigs.resolve())],
                                  cwd=cwd, capture_output=True, text=True, timeout=120)

        def rd(name: str):
            p = cwd / name
            return p.read_bytes() if p.is_file() else None

        r = run("P")
        msg = (r.stderr + r.stdout).strip()[-160:]
        check("-d then -r: P = D.data's data fork, P.rsrc = R.rez's resource fork",
              r.returncode == 0 and rd("P") == b"DATA" and rd("P.rsrc") == b"RSRC", msg)
        (cwd / "K.rsrc").write_bytes(b"K-RSRC")
        r = run("keep")
        check("-d keeps the destination's resource fork",
              r.returncode == 0 and rd("K") == b"DATA" and rd("K.rsrc") == b"K-RSRC",
              (r.stderr + r.stdout).strip()[-160:])
        r = run("fresh")
        check("-r into a missing destination: empty data fork, resource fork copied",
              r.returncode == 0 and rd("F") == b"" and rd("F.rsrc") == b"RSRC",
              (r.stderr + r.stdout).strip()[-160:])
        r = run("both")
        check("plain duplicate copies both forks",
              r.returncode == 0 and rd("B") == b"a-data" and rd("B.rsrc") == b"a-rsrc",
              (r.stderr + r.stdout).strip()[-160:])
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
