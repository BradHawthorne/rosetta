#!/usr/bin/env python3
"""Run an oracle byte-diff gate, or skip it when the private oracle is absent.

The Apple reference files under validation/references/ are not part of the
public repository.  Point ROSETTA_ORACLE_DIR at a private checkout that has
validation/references/ in the same layout.  A working tree that still contains
validation/references/ uses that directory.

Exit 77 is the declared CTest skip used by the other licensed-input gates.
"""
from __future__ import annotations

import os
import subprocess
import sys
from pathlib import Path


def main() -> int:
    if len(sys.argv) < 4 or sys.argv[2] != "--":
        print("usage: oracle_gate.py SOURCE_DIR -- COMMAND...", file=sys.stderr)
        return 2
    source = Path(sys.argv[1])
    command = sys.argv[3:]
    oracle = os.environ.get("ROSETTA_ORACLE_DIR", "").strip()
    if oracle:
        root = Path(oracle) / "validation" / "references"
    else:
        root = source / "validation" / "references"
    if not root.is_dir():
        print("SKIP: private oracle references are not available; "
              "set ROSETTA_ORACLE_DIR to a checkout that contains validation/references/")
        return 77
    return subprocess.run(command).returncode


if __name__ == "__main__":
    sys.exit(main())
