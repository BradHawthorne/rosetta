#!/usr/bin/env python3
"""The docs index actually indexes the docs.  Ledger DOC-11.

`docs/INDEX.md` declares `docs/README.md` canonical, and when the audit measured
it that canonical index held **12 link targets against 687 tracked `.md` files**,
omitted 14 of the 17 top-level `docs/*.md` (including `REFERENCE.md`), and left
`bugs/` and `rom-knowledge-base/` out of its structure block entirely.

An index that is merely incomplete is a smaller problem than an index that is
**believed** complete.  A reader who finds `docs/README.md`, sees a Directory
Structure block, and does not find `bugs/` in it concludes there is no `bugs/`.

Three properties, each of which failed at least once:

  1. every top-level `docs/*.md` is reachable from the index;
  2. every tracked subdirectory of `docs/` is named in it;
  3. no path the index advertises is missing from the tree -- which is how the
     `docs/gsos/` claim survived: `.gitignore` puts it on the publish deny-list,
     so `git ls-files docs/gsos` is empty and a public checkout has no such
     directory, while `CLAUDE.md` and `AGENTS.md` told the reader to look there.

Property 3 is the one worth having.  A stale link is visible the moment someone
clicks it; a link to something the *maintainer* can see and the *reader* cannot
is invisible from inside the repository.
"""
from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
from pathlib import Path

INDEX = "docs/README.md"

# Named in prose for a reason, not as navigation.
IGNORE_DIRS: set[str] = set()


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--root", required=True)
    args = ap.parse_args()
    root = Path(args.root)

    failures = []

    def check(label, ok, detail=""):
        # Detail only on failure: a PASS line that prints "no boundary section
        # found" beside it reads as a contradiction.  And encode defensively --
        # the structure block this script reads is full of box-drawing
        # characters and CTest gives it a cp1252 stdout on Windows.
        line = "  %s  %s" % ("PASS" if ok else "FAIL", label)
        if not ok and detail:
            line += "   " + str(detail)
        enc = getattr(sys.stdout, "encoding", None) or "utf-8"
        print(line.encode(enc, "replace").decode(enc, "replace"))
        if not ok:
            failures.append(label)

    try:
        listed = subprocess.run(["git", "ls-files", "docs"], cwd=root, text=True,
                                capture_output=True, check=True).stdout.split("\n")
    except Exception as exc:                                    # noqa: BLE001
        print("SKIP: git ls-files unavailable (%s)" % exc)
        return 0
    listed = [p.strip() for p in listed if p.strip()]

    idx = root / INDEX
    check("%s exists" % INDEX, idx.is_file())
    if not idx.is_file():
        return 1
    text = idx.read_text(encoding="utf-8", errors="replace")

    top = sorted(p[len("docs/"):] for p in listed
                 if re.fullmatch(r"docs/[^/]+\.md", p))
    subdirs = sorted({p[len("docs/"):].split("/", 1)[0] for p in listed
                      if "/" in p[len("docs/"):]} - IGNORE_DIRS)

    check("the tree still has enough docs to be worth indexing",
          len(listed) >= 100 and len(top) >= 10,
          "%d files, %d top-level" % (len(listed), len(top)))

    missing_top = [f for f in top if ("(%s)" % f) not in text and f not in ("README.md",)]
    check("every top-level docs/*.md is linked (%d checked)" % len(top),
          not missing_top, missing_top[:8])

    missing_dir = [d for d in subdirs if ("%s/" % d) not in text]
    check("every subdirectory is named (%d checked)" % len(subdirs),
          not missing_dir, missing_dir[:8])

    # Property 3, in two halves that fail for different reasons.
    #
    #   dangling  -- the target is not there at all.  An ordinary broken link.
    #   ignored   -- the target is on disk for the maintainer and on .gitignore's
    #                deny-list, so a reader who clones the repository never
    #                receives it.  This is the `docs/gsos/` shape, and it is the
    #                one that is invisible from inside the working tree: the
    #                author clicks the link and it works.
    #
    # An untracked-but-not-ignored file is fine: it is work in progress that has
    # simply not been `git add`ed yet, and failing on it would make the check
    # fire on every new document before its first commit.
    targets = []
    for m in re.finditer(r"\]\(([^)#][^)]*)\)", text):
        target = m.group(1).strip()
        if target.startswith(("http://", "https://", "#", "mailto:")):
            continue
        target = target.split("#", 1)[0].strip()
        if target:
            targets.append(target)

    dangling, ignored = [], []
    for target in dict.fromkeys(targets):
        rel = os.path.normpath(os.path.join("docs", target)).replace("\\", "/")
        p = root / rel
        if not (p.exists()):
            dangling.append(target)
            continue
        try:
            r = subprocess.run(["git", "check-ignore", "-q", rel],
                               cwd=root, capture_output=True)
            if r.returncode == 0:
                ignored.append(target)
        except Exception:                                       # noqa: BLE001
            pass

    check("no advertised path is missing from the tree", not dangling,
          dangling[:8])
    check("no advertised path is on the publish deny-list", not ignored,
          ignored[:8])
    check("  ...and enough links were checked to mean something",
          len(targets) >= 15, "%d link targets" % len(targets))

    # The boundary the audit found undocumented.
    # The private development tree keeps maintainer ledgers in docs/internal/.
    # The public tree does not ship that directory, and says so instead.
    boundary = ("internal/` versus `archive/" in text or
                "internal/` and `archive/" in text or
                "private development repository" in text)
    check("the internal/ vs archive/ boundary is stated", boundary,
          "no boundary section found")

    # And the deny-listed path is not advertised as if it were present.
    #
    # These files draw `docs/` as an ASCII tree, so the distinction that matters
    # is DEPTH, not the presence of the word "api" on the line: a `gsos/` entry
    # at the top level of the diagram claims `docs/gsos/`, which is deny-listed
    # and absent from a clone; the same entry indented under `api/` claims
    # `docs/api/gsos/`, which is the real, publishable directory.  Matching on
    # "does the line also say api/" cannot work -- in a tree diagram the parent
    # is on a different line.
    top_level_entry = re.compile(r"^(?:├──|└──|\|--)\s*gsos/")
    for f in ("CLAUDE.md", "AGENTS.md", INDEX):
        p = root / f
        if not p.is_file():
            continue
        body = p.read_text(encoding="utf-8", errors="replace")
        bad = [ln for ln in body.split("\n")
               if top_level_entry.match(ln.rstrip())
               or re.search(r"(?<![a-z/])docs/gsos/", ln)]
        bad = [ln for ln in bad if "NOTE" not in ln and "deny-list" not in ln]
        check("%s does not advertise the deny-listed docs/gsos/" % f,
              not bad, [b.strip()[:60] for b in bad[:3]])

    print()
    if failures:
        print("FAIL: docs_index - %d assertion(s): %s"
              % (len(failures), failures[:5]))
        return 1
    print("PASS: docs_index - the index covers the tree it indexes")
    return 0


if __name__ == "__main__":
    sys.exit(main())
