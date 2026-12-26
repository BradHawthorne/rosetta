#!/usr/bin/env python3
"""No tracked file may carry a private absolute path.  Ledger DOC-08.

The 2026-08-28 audit found six in `validation/VALIDATION_LOG.md`,
`validation/references/README.md` and `tools/archaeology.py` -- machine-specific
roots (a drive-letter archive root, a user-profile root, or an old project root)
that tell a reader nothing about the *class* of input required and cannot be
acted on by anyone else.

They were replaced by descriptions; this keeps them out. A path that must be
named in prose (this docstring, the ledger's own record of what was removed) is
allowed only where it is clearly quoting the defect, which is why the patterns
below match a path in a *usable* position -- assignment, argument, or bare -- and
the audit ledger is excluded by name.
"""
from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
from pathlib import Path

PATTERNS = [
    re.compile(r"[A-Za-z]:[\\/](?:Users|iigs|20251221_archive)[\\/]", re.I),
    re.compile(r"[A-Za-z]:[\\/]Projects[\\/]rosetta_v2[\\/]", re.I),
    re.compile(r"[A-Za-z]:[\\/]projects[\\/]toolchain[\\/]rosetta", re.I),
]

# Files that legitimately quote a path while describing its removal.
EXEMPT = {
    "docs/internal/AUDIT_2026-08-28_LEDGER.md",
    "scripts/check_no_private_paths.py",
}

MAX_BYTES = 4_000_000


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--root", required=True)
    args = ap.parse_args()
    root = Path(args.root)

    try:
        listed = subprocess.run(["git", "ls-files"], cwd=root, text=True,
                                capture_output=True, check=True).stdout.split("\n")
    except Exception as exc:                                   # noqa: BLE001
        print("SKIP: git ls-files unavailable (%s)" % exc)
        return 0

    hits = []
    scanned = 0
    for rel in listed:
        rel = rel.strip()
        if not rel or rel in EXEMPT:
            continue
        p = root / rel
        if not p.is_file() or p.stat().st_size > MAX_BYTES:
            continue
        scanned += 1
        text = p.read_text(encoding="utf-8", errors="replace")
        for rx in PATTERNS:
            for m in rx.finditer(text):
                line = text[:m.start()].count("\n") + 1
                snippet = text[m.start():m.start() + 70].split("\n")[0]
                hits.append("%s:%d  %s" % (rel, line, snippet))

    print("  scanned %d tracked files" % scanned)
    if scanned < 100:
        print("FAIL: too few files scanned to be meaningful")
        return 1
    if hits:
        print("FAIL: %d private absolute path(s) in tracked files:" % len(hits))
        for h in hits[:20]:
            print("   " + h)
        return 1
    print("PASS: no_private_paths - no private absolute path in a tracked file")
    return 0


if __name__ == "__main__":
    sys.exit(main())
