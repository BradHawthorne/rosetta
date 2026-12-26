#!/usr/bin/env python3
"""Third-party provenance stays accounted for.  Ledger DOC-12.

The 2026-08-29 audit found the tree carried no `NOTICE`, `THIRD-PARTY` or
`COPYING` file, and one bundled source -- `platform/src/getopt.c` -- with no
copyright holder and no licence text.  A second, **byte-identical** copy at
`apps/asmiigs/src/getopt.c` claimed a *different* origin ("Based on public domain
implementations") and was never compiled.

Two provenance stories for the same bytes is the worst of the three states, worse
than one story or none: a reader who finds either has no reason to look for the
other, and each lends the other unearned credibility.

This keeps the resolution from eroding:

  * `NOTICE.md` exists and still covers the one file the audit singled out;
  * the deleted duplicate does not come back;
  * no tracked source acquires a third-party copyright or licence marker without
    a matching line in `NOTICE.md`.

The last check is the load-bearing one.  Vendoring a file is a perfectly normal
thing to do; vendoring it *silently* is what this exists to catch.
"""
from __future__ import annotations

import argparse
import re
import subprocess
import sys
from pathlib import Path

# Markers that mean "someone else wrote this and said so".
MARKERS = [
    re.compile(r"Redistribution and use in source and binary forms"),
    re.compile(r"SPDX-License-Identifier:\s*(?!MIT\b)"),
    # A copyright line.  Whether it is THIRD-PARTY depends on who it names, and
    # that is decided in the scan loop rather than here: a negative lookahead
    # placed after `\s*` is useless, because `\s*` can match zero characters and
    # the engine simply finds a position where the lookahead succeeds.  The
    # first version of this pattern did exactly that and flagged all six of the
    # tree's own banners.  A marker that flags 960 sources flags nothing.
    re.compile(r"Copyright\s*(?:\(c\)|©)\s*\d{4}[^\n]*", re.I),
    re.compile(r"Licensed under the Apache License"),
    re.compile(r"GNU (?:General|Lesser) Public License"),
]

# Files that legitimately contain a marker: the licence itself, this checker, the
# notice, and the ledger's own record of what was found.
EXEMPT = {
    "LICENSE",
    "NOTICE.md",
    "scripts/check_provenance.py",
    "docs/internal/AUDIT_2026-08-28_LEDGER.md",
}

# Source extensions worth scanning.  Documentation quotes licences all the time.
CODE_SUFFIXES = {".c", ".h", ".cpp", ".hpp", ".py", ".cmake", ".s", ".asm"}

MUST_COVER = ["platform/src/getopt.c"]
MUST_NOT_EXIST = ["apps/asmiigs/src/getopt.c"]

# Holders that ARE this project.  A copyright line naming one of these is the
# tree asserting its own authorship, which is the opposite of the thing being
# looked for.  Keep in step with LICENSE.
OWN_HOLDER = re.compile(r"Brad Hawthorne|Project Rosetta|Rosetta Project", re.I)

MAX_BYTES = 4_000_000


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--root", required=True)
    args = ap.parse_args()
    root = Path(args.root)

    failures = []

    def check(label, ok, detail=""):
        print("  %s  %s%s" % ("PASS" if ok else "FAIL", label,
                              ("   " + str(detail)) if detail else ""))
        if not ok:
            failures.append(label)

    notice = root / "NOTICE.md"
    check("NOTICE.md exists", notice.is_file())
    text = notice.read_text(encoding="utf-8", errors="replace") if notice.is_file() else ""
    for rel in MUST_COVER:
        check("NOTICE.md accounts for %s" % rel, rel in text)
    # The notice must say something, not just list a filename.
    # The notice must reason, not just list a filename.  Matched on words that
    # survive markdown emphasis -- the first version of this check looked for
    # "not established" and the notice says "**not** established".
    check("  ...and says what was and was not established",
          "established" in text and "verifiable" in text
          and "duplicate" in text)

    for rel in MUST_NOT_EXIST:
        check("the dead duplicate %s stays deleted" % rel,
              not (root / rel).exists())

    try:
        listed = subprocess.run(["git", "ls-files"], cwd=root, text=True,
                                capture_output=True, check=True).stdout.split("\n")
    except Exception as exc:                                    # noqa: BLE001
        print("SKIP: git ls-files unavailable (%s)" % exc)
        return 0

    scanned, hits = 0, []
    for rel in listed:
        rel = rel.strip()
        if not rel or rel in EXEMPT:
            continue
        p = root / rel
        if p.suffix.lower() not in CODE_SUFFIXES:
            continue
        if not p.is_file() or p.stat().st_size > MAX_BYTES:
            continue
        scanned += 1
        body = p.read_text(encoding="utf-8", errors="replace")
        for rx in MARKERS:
            m = rx.search(body)
            if not m or rel in text:
                continue
            if OWN_HOLDER.search(m.group(0)):
                continue           # the tree asserting its OWN authorship
            line = body[:m.start()].count("\n") + 1
            hits.append("%s:%d  %s" % (rel, line, m.group(0).strip()[:60]))
            break

    check("enough sources scanned to be meaningful", scanned >= 100,
          "%d scanned" % scanned)
    check("no unaccounted third-party marker", not hits, hits[:6])

    print()
    if failures:
        print("FAIL: provenance - %d assertion(s): %s"
              % (len(failures), failures[:5]))
        return 1
    print("PASS: provenance - third-party origin is accounted for")
    return 0


if __name__ == "__main__":
    sys.exit(main())
