#!/usr/bin/env python3
"""Every built tool reports the canonical version.  Ledger DOC-03.

Measured before the fix: linkiigs was the only tool reporting 3.0.0; asmiigs and
deasmiigs said 2.0.0, diskiigs 2.2.0, cciigs and pciigs 0.1.0, rosetta-cli
hard-coded "v1.0.0"; dumpiigs answered `--version` with its usage text and exit
2, fesextract with "unknown arg", runiigs with "Unknown option"; and
`lspiigs --version` **ignored the flag and started the language server**, so a
caller probing for a version hung on a JSON-RPC stream that never came.

reziigs is the one deliberate exception: it versions with the Rez *language
level* it implements, not with the toolchain release, and its string now says so
rather than leaving a reader to guess.
"""
from __future__ import annotations

import argparse
import re
import subprocess
import sys
from pathlib import Path

CANONICAL_RE = re.compile(r"\b(\d+)\.(\d+)\.(\d+)\b")
COMMIT_RE = re.compile(r"commit (?:[0-9a-f]{7,40}(?:-dirty)?|unknown|[0-9A-Za-z._-]+)")


def read_canonical(root: Path) -> str:
    hdr = root / "platform" / "include" / "rosetta_version.h"
    text = hdr.read_text(encoding="utf-8", errors="replace")
    m = re.search(r'#define\s+ROSETTA_VERSION_STRING\s+"([^"]+)"', text)
    if not m:
        raise SystemExit("cannot find ROSETTA_VERSION_STRING in %s" % hdr)
    return m.group(1)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--root", required=True, help="repository root")
    ap.add_argument("--tool", action="append", default=[],
                    help="path to a built tool (repeatable)")
    args = ap.parse_args()

    canonical = read_canonical(Path(args.root))
    print("canonical version: %s" % canonical)

    failures: list[str] = []

    def check(label, ok, detail=""):
        print("  %s  %s%s" % ("PASS" if ok else "FAIL", label,
                              ("   " + str(detail)) if detail else ""))
        if not ok:
            failures.append(label)

    seen = 0
    for path in args.tool:
        p = Path(path)
        if not p.exists():
            continue
        seen += 1
        name = p.stem
        r = subprocess.run([str(p), "--version"], capture_output=True,
                           text=True, timeout=30)
        out = (r.stdout + r.stderr).strip()
        first = out.splitlines()[0] if out else ""
        check("%s --version exits 0" % name, r.returncode == 0,
              "rc=%d" % r.returncode)
        # ROS-3: every tool names the git commit it was built from, as a line
        # "commit <hash>[-dirty]" ("unknown" for a tree with no .git and no
        # -DROSETTA_GIT_COMMIT).
        check("  %s --version names its commit" % name,
              any(COMMIT_RE.fullmatch(ln.strip()) for ln in out.splitlines()),
              out.splitlines()[-1] if out else "")
        if name == "reziigs":
            # The deliberate exception: it must SAY that it versions separately,
            # and still name the toolchain release it ships with.
            check("  reziigs explains its independent version",
                  "independently" in out and canonical in out, first)
            continue
        check("  %s reports the canonical %s" % (name, canonical),
              canonical in first, first)

        r = subprocess.run([str(p), "--help"], capture_output=True,
                           text=True, timeout=30)
        check("  %s --help exits 0" % name, r.returncode == 0,
              "rc=%d" % r.returncode)

    check("at least eight tools were checked", seen >= 8, "%d found" % seen)

    print()
    if failures:
        print("FAIL: tool_versions - %d assertion(s): %s"
              % (len(failures), failures[:6]))
        return 1
    print("PASS: tool_versions - every tool reports the canonical version")
    return 0


if __name__ == "__main__":
    sys.exit(main())
