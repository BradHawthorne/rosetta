#!/usr/bin/env python3
"""LinkIIGS `-lseg:KIND NAME` keeps NAME as the segment name.  GSOS61-64.

A.U.G/CtlPanel/NetworkCDEV links with `linkiigs -x -lseg:$1000 network ...`.  mpwmake
passed `-lseg` and its value through only when the flag was exactly `-lseg`, so after
`-lseg:$1000` the name `network` was read as a file and translated to a host path, and the
load segment was named `C:\\...\\network`.  Apple's own network.Load, in the same
directory, names it `network` with kind $1000.  `-lseg Darryl:$1000` (SlotsCDEV) is a
name, colon and all: the shipped SLOTS rCDEVCode segment is named `Darryl:$1000`.

Checks (segment name and kind read from the load file):
  - `-lseg:$1000 network` -> name `network`, kind $1000;
  - `-lseg Darryl:$1000`  -> name `Darryl:$1000`;
  - `-lseg gen`           -> name `gen`.
"""
from __future__ import annotations

import argparse
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

SRC = "         MACHINE 65816\nmain     PROC\n         LDA #1\n         RTL\n         ENDP\n         END\n"
MAKE = (
    "kind ƒ a.aii.obj\n"
    "    LinkIIGS -x -lseg:$1000 network a.aii.obj -o k.Load\n"
    "colon ƒ a.aii.obj\n"
    "    LinkIIGS -x -lseg Darryl:$1000 a.aii.obj -o c.Load\n"
    "plain ƒ a.aii.obj\n"
    "    LinkIIGS -x -lseg gen a.aii.obj -o p.Load\n"
    "a.aii.obj ƒ a.aii\n"
    "    AsmIIGS a.aii\n"
)

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def first_segment(path: Path):
    d = path.read_bytes()
    kind = struct.unpack_from("<H", d, 20)[0]
    dispname, dispdata = struct.unpack_from("<HH", d, 40)
    raw = d[dispname + 10:dispdata]
    name = raw[1:1 + raw[0]].decode("latin-1") if raw else ""
    return name, kind


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", type=Path, required=True)
    ap.add_argument("--linkiigs", type=Path, required=True)
    ap.add_argument("--mpwmake", type=Path, required=True)
    a = ap.parse_args()
    with tempfile.TemporaryDirectory(prefix="mpwmake-lseg-") as tmp:
        cwd = Path(tmp)
        (cwd / "a.aii").write_text(SRC, encoding="ascii", newline="\n")
        (cwd / "Makefile").write_text(MAKE, encoding="utf-8", newline="\n")
        for target, out, want_name, want_kind in (("kind", "k.Load", "network", 0x1000),
                                                  ("colon", "c.Load", "Darryl:$1000", None),
                                                  ("plain", "p.Load", "gen", None)):
            r = subprocess.run([sys.executable, str(a.mpwmake.resolve()), "--file", "Makefile",
                                "--target", target, "--root", str(cwd),
                                "--asmiigs", str(a.asmiigs.resolve()),
                                "--linkiigs", str(a.linkiigs.resolve())],
                               cwd=cwd, capture_output=True, text=True, timeout=120)
            msg = (r.stderr + r.stdout).strip()
            check(f"{target}: the link runs", r.returncode == 0 and (cwd / out).is_file(), msg[-200:])
            if (cwd / out).is_file():
                name, kind = first_segment(cwd / out)
                check(f"  segment name is {want_name!r}", name == want_name, repr(name))
                if want_kind is not None:
                    check(f"  kind is ${want_kind:04X}", kind == want_kind, f"${kind:04X}")
    if failures:
        print(f"\nFAILED {len(failures)}: " + "; ".join(failures))
        return 1
    print("\nAll -lseg checks passed.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
