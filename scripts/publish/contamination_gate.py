#!/usr/bin/env python3
"""Publish contamination gate — the pre-#73 guard on the docs/ subtree.

WHY THIS EXISTS
    The Rosetta public tree ships OUR owned re-authorings (`*.md`) of Apple GS/OS
    reference material. It must NOT ship the raw Apple/third-party *source* those
    annotations were derived from. Every `docs/**/*.md` file has been audited as an
    owned re-authoring (facts + our prose; zero verbatim Apple creative expression),
    but the SAME directories co-locate raw non-`.md` sibling sources (extensionless
    NiftyList `GS *` files, `.macros`, `.make`, `.i`, `.fst`, `.asm`, MakeFiles, …)
    that DO contain verbatim Apple/Dave-Lyons expression.

    A naive `git add .` at the #73 publish cutover would ship those raw files. The
    prior `.aii/.a/.src`-pattern scanner missed them (a documented false-clean). This
    gate is the real, extension-agnostic guard: under `docs/`, ONLY `*.md` and an
    explicit small allowlist may ship — everything else is a contamination violation.

RULE (the verified allowlist)
    SHIP under docs/:  **/*.md   +   the paths in DOCS_ALLOWLIST below
    DENY  under docs/:  every other file (the ~136 raw Apple-source siblings)

USAGE
    python scripts/publish/contamination_gate.py           # scan; exit 1 if dirty
    python scripts/publish/contamination_gate.py --list    # also list every violation
    python scripts/publish/contamination_gate.py --root <dir>   # scan a specific tree

    Exit 0 = clean (safe to publish the docs/ subtree).
    Exit 1 = contamination present (raw non-.md files under docs/) — do NOT publish.

    Wire into CI / the #73 pre-publish check. On the working DEV tree this is EXPECTED
    to FAIL (the raw sources are retained locally for reference); it must PASS on the
    pruned tree that is actually cut for publish.
"""
from __future__ import annotations

import argparse
import sys
from pathlib import Path

# Non-.md files under docs/ that ARE cleared to ship (owned facts, no Apple expression).
# Keep this list SMALL and explicit — every entry is a deliberate exception to .md-only.
DOCS_ALLOWLIST = {
    "docs/DISK_METHODS_MATRIX.json",  # owned facts: our disk-method capability matrix
}

# Whole subtrees under docs/ that must NOT ship *at all* — even their .md. These are
# superseded / duplicate / raw-source trees whose .md would otherwise pass the .md-only
# rule. Canonical replacements live elsewhere in the tree.
DENY_SUBTREES = (
    "docs/gsos/",           # superseded pre-merge GS/OS tree; canonical is docs/api/gsos (romiigs repointed)
    "docs/source/",         # annotated raw Apple GS/OS source (#81) — never ships (currently absent)
    "docs/reference/rom4/",  # ROM4 (Mark Twain) reference, not for distribution (currently absent)
)


def find_repo_root(explicit: str | None) -> Path:
    """Repo root = the explicit --root, else the parent of this script's scripts/ dir."""
    if explicit:
        return Path(explicit).resolve()
    # .../scripts/publish/contamination_gate.py -> repo root is two parents up.
    return Path(__file__).resolve().parents[2]


def scan_docs(root: Path) -> list[Path]:
    """Return every file under docs/ that is neither *.md nor explicitly allowlisted."""
    docs = root / "docs"
    if not docs.is_dir():
        return []
    violations: list[Path] = []
    for path in sorted(docs.rglob("*")):
        if not path.is_file():
            continue
        rel = path.relative_to(root).as_posix()
        # A fully-denied subtree loses even its .md (superseded/duplicate/raw-source).
        if any(rel.startswith(deny) for deny in DENY_SUBTREES):
            violations.append(path)
            continue
        if path.suffix.lower() == ".md":
            continue
        if rel in DOCS_ALLOWLIST:
            continue
        violations.append(path)
    return violations


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description="Publish contamination gate for docs/.")
    ap.add_argument("--root", help="Tree to scan (default: repo root inferred from this script).")
    ap.add_argument("--list", action="store_true", help="List every violating file.")
    args = ap.parse_args(argv)

    root = find_repo_root(args.root)
    violations = scan_docs(root)

    if not violations:
        print(f"[contamination-gate] CLEAN: no raw non-.md files under {root / 'docs'} "
              f"(allowlist: *.md + {len(DOCS_ALLOWLIST)} explicit).")
        return 0

    # Summarize by extension so the shape of the contamination is obvious.
    by_ext: dict[str, int] = {}
    for p in violations:
        key = p.suffix.lower() or "(extensionless)"
        by_ext[key] = by_ext.get(key, 0) + 1

    print(f"[contamination-gate] DIRTY: {len(violations)} file(s) under {root / 'docs'} "
          f"would ship but are not allowed (raw non-.md siblings + any file under a denied "
          f"subtree). Under docs/, only *.md outside the denied subtrees + the explicit "
          f"allowlist may be published.", file=sys.stderr)
    print("  by extension: "
          + ", ".join(f"{ext}={n}" for ext, n in sorted(by_ext.items(), key=lambda kv: -kv[1])),
          file=sys.stderr)
    if args.list:
        for p in violations:
            print(f"    {p.relative_to(root).as_posix()}", file=sys.stderr)
    else:
        print("  (re-run with --list to see every file)", file=sys.stderr)
    return 1


if __name__ == "__main__":
    raise SystemExit(main())
