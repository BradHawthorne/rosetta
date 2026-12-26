#!/usr/bin/env python3
"""Public-release hygiene gate.

Checks the parts of the tree a first-time visitor reads, and the boundary that
keeps internal Apple reference material out of release archives:

  1. community files exist: LICENSE, NOTICE.md, CODE_OF_CONDUCT.md,
     CONTRIBUTING.md, and the .github issue and pull-request templates;
  2. LICENSE is the plain MIT text with the project's copyright line;
  3. relative markdown links and heading anchors resolve in the root *.md
     files, docs/README.md, docs/RELEASE_3.0.md, docs/guides/, docs/legal/
     and .github/;
  4. those public-facing documents carry no local machine paths
     (drive letters, C:\\Users, /home/<user>, /mnt/<drive>);
  4b. no tracked text file carries an e-mail address other than brad@aii.gs and
     brad@hawthorne.net, except the historical GEnie A2PRO contact
     a2pro@genie.geis.com where it is quoted in the period allocation notes
     under docs/archive/ and docs/reference/;
  5. no tracked text file carries an obvious credential (GitHub, AWS, Slack,
     private-key or generic API-token patterns);
  6. release packaging never installs the class (d) internal Apple oracle
     paths: validation/references/, docs/api/gsos/, docs/api/toolbox/source/
     and apps/romiigs/resources/extracted_symbols/.

Internal maintainer documents (CLAUDE.md, AGENTS.md, docs/internal/,
docs/archive/, docs/rom/) are outside the public-facing set on purpose; the
local-path findings there are recorded in docs/legal/PUBLIC_RELEASE_AUDIT.md.

Usage: python3 scripts/check_public_hygiene.py --root .
"""
from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
from pathlib import Path
from urllib.parse import unquote

REQUIRED = [
    "LICENSE",
    "NOTICE.md",
    "CODE_OF_CONDUCT.md",
    "CONTRIBUTING.md",
    ".github/ISSUE_TEMPLATE/bug_report.md",
    ".github/ISSUE_TEMPLATE/feature_request.md",
    ".github/ISSUE_TEMPLATE/config.yml",
    ".github/PULL_REQUEST_TEMPLATE.md",
    "scripts/package_release.py",
]

PUBLIC_DOC_DIRS = ("docs/guides/", "docs/legal/")
PUBLIC_DOC_FILES = {"docs/README.md", "docs/RELEASE_3.0.md"}

ORACLE_PATHS = (
    "validation/references",
    "docs/api/gsos",
    "docs/api/toolbox/source",
    "apps/romiigs/resources/extracted_symbols",
)

LOCAL_PATH = re.compile(
    r"(?<![A-Za-z0-9])[DPE]:[\\/]"
    r"|C:[\\/]Users[\\/]" + "X99"
    r"|/home/" + "x99"
    r"|/mnt/" + "p(?:/|$)"
)
EMAIL = re.compile(r"[A-Za-z0-9._%+-]+@[A-Za-z0-9.-]+\.[A-Za-z]{2,}")
ALLOWED_EMAILS = {"brad@aii.gs", "brad@hawthorne.net"}
# A period contact quoted in historical GEnie allocation notes. Allowed only in
# those directories, so the same address anywhere else is still reported.
HISTORICAL_EMAILS = {
    "a2pro@genie.geis.com": ("docs/archive/", "docs/reference/"),
}
SECRETS = [
    re.compile(r"gh[pousr]_[A-Za-z0-9]{30,}"),
    re.compile(r"github_pat_[A-Za-z0-9_]{30,}"),
    re.compile(r"AKIA[0-9A-Z]{16}"),
    re.compile(r"-----BEGIN [A-Z ]*PRIVATE KEY-----"),
    re.compile(r"xox[baprs]-[A-Za-z0-9-]{10,}"),
    re.compile(r"sk-[A-Za-z0-9]{32,}"),
    re.compile(r"AIza[0-9A-Za-z_\-]{35}"),
]
LINK = re.compile(r"\[([^\]]*)\]\((<[^>]+>|[^)\s]+)(?:\s+\"[^\"]*\")?\)")
FENCE = re.compile(r"^\s*(`{3,}|~{3,})")


def tracked_files(root: Path) -> list[str]:
    out = subprocess.run(["git", "ls-files", "-z"], cwd=root, capture_output=True,
                         check=True).stdout.decode("utf-8", "surrogateescape")
    files = [f for f in out.split("\0") if f]
    if files:
        return files
    found = []
    for dirpath, dirnames, filenames in os.walk(root):
        dirnames[:] = [d for d in dirnames if d != ".git"]
        for fn in filenames:
            found.append((Path(dirpath) / fn).relative_to(root).as_posix())
    return found


def strip_code(text: str) -> str:
    lines = []
    fence = None
    for line in text.splitlines():
        m = FENCE.match(line)
        if m:
            if fence is None:
                fence = m.group(1)[0]
            elif m.group(1)[0] == fence:
                fence = None
            lines.append("")
            continue
        lines.append("" if fence else re.sub(r"`[^`]*`", "", line))
    return "\n".join(lines)


def slug(heading: str) -> str:
    h = re.sub(r"\[([^\]]*)\]\([^)]*\)", r"\1", heading)
    h = re.sub(r"<[^>]+>", "", h)
    h = h.replace("`", "").strip().lower()
    h = re.sub(r"[^\w\- ]", "", h)
    return h.replace(" ", "-")


def anchors(path: Path) -> set[str]:
    body = path.read_text(encoding="utf-8", errors="replace")
    found: set[str] = set()
    seen: dict[str, int] = {}
    kept = []
    fence = None
    for raw in body.splitlines():
        fm = FENCE.match(raw)
        if fm:
            if fence is None:
                fence = fm.group(1)[0]
            elif fm.group(1)[0] == fence:
                fence = None
            continue
        if fence:
            continue
        kept.append(raw.replace(chr(96), ""))
    for line in kept:
        m = re.match(r"^(#{1,6})\s+(.*?)\s*#*\s*$", line)
        if not m:
            continue
        base = slug(m.group(2))
        n = seen.get(base, 0)
        seen[base] = n + 1
        found.add(base if n == 0 else f"{base}-{n}")
    for m in re.finditer(r"<a\s+(?:name|id)=\"([^\"]+)\"", body):
        found.add(m.group(1))
    return found


def is_public_doc(rel: str) -> bool:
    if "/" not in rel and rel.lower().endswith(".md"):
        return True
    if rel in PUBLIC_DOC_FILES or rel.startswith(PUBLIC_DOC_DIRS):
        return True
    return rel.startswith(".github/") and rel.endswith(".md")


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--root", required=True)
    args = ap.parse_args()
    root = Path(args.root).resolve()
    problems: list[str] = []
    notes: list[str] = []

    def ok(label: str) -> None:
        print(f"  PASS  {label}")

    def bad(label: str, detail: str = "") -> None:
        problems.append(label)
        print(f"  FAIL  {label}" + (f"   {detail}" if detail else ""))

    missing = [r for r in REQUIRED if not (root / r).is_file()]
    if missing:
        bad("community files exist", ", ".join(missing))
    else:
        ok(f"community files exist ({len(REQUIRED)} checked)")

    lic = (root / "LICENSE").read_text(encoding="utf-8", errors="replace") if (root / "LICENSE").is_file() else ""
    lic_ok = (lic.lstrip().startswith("MIT License")
              and "Copyright (c) 2026 Brad Hawthorne <brad@aii.gs>" in lic
              and "Permission is hereby granted" in lic
              and "THE SOFTWARE IS PROVIDED" in lic)
    (ok if lic_ok else bad)("LICENSE is the MIT text with the project copyright line")

    coc = root / "CODE_OF_CONDUCT.md"
    if coc.is_file() and "brad@aii.gs" in coc.read_text(encoding="utf-8", errors="replace"):
        ok("CODE_OF_CONDUCT.md names the contact brad@aii.gs")
    else:
        bad("CODE_OF_CONDUCT.md names the contact brad@aii.gs")

    files = tracked_files(root)
    for r in REQUIRED + ["docs/legal/PUBLIC_RELEASE_AUDIT.md", "scripts/check_public_hygiene.py"]:
        if (root / r).is_file() and r not in files:
            files.append(r)

    public = sorted(f for f in files if f.lower().endswith(".md") and (root / f).is_file())

    broken: list[str] = []
    checked = 0
    for rel in public:
        text = strip_code((root / rel).read_text(encoding="utf-8", errors="replace"))
        for m in LINK.finditer(text):
            tgt = m.group(2).strip("<>")
            if re.match(r"^[A-Za-z][A-Za-z0-9+.-]*:", tgt):
                gm = re.match(r"https://github\.com/BradHawthorne/rosetta/blob/main/([^#]+)(?:#(.*))?$", tgt, re.I)
                if not gm:
                    continue
                path, anchor = unquote(gm.group(1)), gm.group(2)
                target = root / path
            else:
                path, _, anchor = tgt.partition("#")
                path = unquote(path)
                if not path:
                    target = root / rel
                else:
                    target = (root / path.lstrip("/")) if path.startswith("/") else (root / rel).parent / path
            checked += 1
            if not target.exists():
                broken.append(f"{rel} -> {tgt}")
                continue
            if anchor and target.is_file() and target.suffix.lower() == ".md":
                if unquote(anchor).lower() not in anchors(target):
                    broken.append(f"{rel} -> {tgt} (no such heading)")
    if broken:
        bad(f"tracked markdown links resolve ({checked} checked)", "; ".join(broken[:8]))
    else:
        ok(f"tracked markdown links resolve ({checked} checked in {len(public)} files)")

    leaks: list[str] = []
    for rel in files:
        fp = root / rel
        if not fp.is_file() or fp.stat().st_size > 8_000_000:
            continue
        data = fp.read_bytes()
        if b"\0" in data[:8000]:
            continue
        text = data.decode("utf-8", "replace")
        for i, line in enumerate(text.splitlines(), 1):
            if LOCAL_PATH.search(line):
                leaks.append(f"{rel}:{i}")
    if leaks:
        bad(f"tracked files carry no local machine paths ({len(leaks)} hits)", "; ".join(leaks[:12]))
    else:
        ok(f"tracked files carry no local machine paths ({len(files)} listed)")

    emails: list[str] = []
    for rel in files:
        fp = root / rel
        if not fp.is_file() or fp.stat().st_size > 8_000_000:
            continue
        data = fp.read_bytes()
        if b"\0" in data[:8000]:
            continue
        text = data.decode("utf-8", "replace")
        for i, line in enumerate(text.splitlines(), 1):
            for found in EMAIL.findall(line):
                addr = found.lower().rstrip(".")
                if addr in ALLOWED_EMAILS:
                    continue
                prefixes = HISTORICAL_EMAILS.get(addr)
                if rel == "scripts/check_public_hygiene.py" and prefixes:
                    continue
                if prefixes and rel.replace("\\", "/").startswith(prefixes):
                    continue
                emails.append(f"{rel}:{i}: {found}")
    if emails:
        bad(f"tracked files carry no unapproved e-mail addresses ({len(emails)} hits)", "; ".join(emails[:12]))
    else:
        ok(f"tracked files carry no unapproved e-mail addresses ({len(files)} listed)")

    secrets: list[str] = []
    scanned = 0
    for rel in files:
        p = root / rel
        if not p.is_file() or p.stat().st_size > 4_000_000:
            continue
        data = p.read_bytes()
        if b"\0" in data[:8000]:
            continue
        scanned += 1
        text = data.decode("utf-8", "replace")
        for rx in SECRETS:
            if rx.search(text):
                secrets.append(rel)
                break
    if secrets:
        bad("no credential patterns in tracked text files", ", ".join(secrets[:8]))
    else:
        ok(f"no credential patterns in tracked text files ({scanned} scanned)")

    pkg = (root / "scripts/package_release.py").read_text(encoding="utf-8", errors="replace")
    cmake = (root / "CMakeLists.txt").read_text(encoding="utf-8", errors="replace")
    install_blocks = re.findall(r"install\s*\((.*?)\)", cmake, flags=re.S)
    offenders = []
    for block in install_blocks:
        for o in ORACLE_PATHS:
            if o in block:
                offenders.append(f"CMakeLists.txt install(): {o}")
        if re.search(r"DIRECTORY\s+(\$\{CMAKE_SOURCE_DIR\}/|\./)?\s*$", block.strip()):
            offenders.append("CMakeLists.txt installs the whole source tree")
    for o in ORACLE_PATHS:
        if o in pkg:
            offenders.append(f"scripts/package_release.py: {o}")
    copies = re.findall(r"copytree\(\s*source\s*/\s*\"([^\"]+)\"", pkg)
    if "interfaces" not in copies:
        offenders.append("scripts/package_release.py copytree set changed; re-check it")
    for c in copies:
        for o in ORACLE_PATHS:
            if o.startswith(c) or c.startswith(o):
                offenders.append(f"scripts/package_release.py copies {c}")
    if re.search(r"copytree\(\s*source\s*[,)]", pkg):
        offenders.append("scripts/package_release.py copies the source tree")
    if offenders:
        bad("release packaging excludes the class (d) oracle paths", "; ".join(offenders))
    else:
        ok(f"release packaging excludes the class (d) oracle paths ({len(install_blocks)} install rules, {len(ORACLE_PATHS)} paths)")

    tree_hits = [o for o in ORACLE_PATHS if (root / o).exists()]
    if tree_hits:
        bad("class (d) oracle paths are absent from the tree", ", ".join(tree_hits))
    else:
        ok("class (d) oracle paths are absent from the tree")

    hist = subprocess.run(["git", "rev-list", "--all", "--objects"], cwd=root, capture_output=True, text=True)
    if hist.returncode != 0:
        bad("class (d) oracle paths are absent from git history", (hist.stderr or "git rev-list failed").strip()[:200])
    else:
        hist_hits = []
        disk_hits = []
        for line in hist.stdout.splitlines():
            parts = line.split(" ", 1)
            if len(parts) < 2:
                continue
            path = parts[1].replace("\\", "/")
            for o in ORACLE_PATHS:
                if path == o or path.startswith(o + "/"):
                    hist_hits.append(path)
                    break
            low = path.lower()
            if low.endswith(".po") or low.endswith(".2mg"):
                disk_hits.append(path)
        if hist_hits:
            bad("class (d) oracle paths are absent from git history", "; ".join(hist_hits[:8]))
        else:
            ok("class (d) oracle paths are absent from git history")
        if disk_hits:
            bad("no .po or .2mg disk images in git history", "; ".join(disk_hits[:8]))
        else:
            ok("no .po or .2mg disk images in git history")

    internal_broken = 0
    for rel in files:
        if not rel.lower().endswith(".md") or rel in public or not (root / rel).is_file():
            continue
        text = strip_code((root / rel).read_text(encoding="utf-8", errors="replace"))
        for m in LINK.finditer(text):
            tgt = m.group(2).strip("<>")
            if re.match(r"^[A-Za-z][A-Za-z0-9+.-]*:", tgt) or tgt.startswith("#"):
                continue
            path = unquote(tgt.split("#")[0])
            if not path:
                continue
            target = (root / path.lstrip("/")) if path.startswith("/") else (root / rel).parent / path
            if not target.exists():
                internal_broken += 1
    notes.append(f"broken relative links outside the public-facing set: {internal_broken}")

    # Opus 5.6 audit (v3.0.1): apps/romiigs/assembled_serial.s (a disassembly of
    # Apple IIgs firmware) and apps/rosetta-cli/src/main.c.pre_unicode_bak were
    # tracked although .gitignore named an old path.  Refuse backup files and
    # that disassembly by name, wherever they sit.
    banned = []
    for rel in files:
        low = rel.lower()
        base = low.rsplit("/", 1)[-1]
        if base == "assembled_serial.s" or low.endswith(".bak") or ".bak." in base \
                or low.endswith(".pre_unicode_bak") or base.endswith("~") \
                or low.endswith(".orig"):
            banned.append(rel)
    if banned:
        bad("no firmware disassembly or backup files are tracked", ", ".join(banned[:8]))
    else:
        ok(f"no firmware disassembly or backup files are tracked ({len(files)} listed)")

    print()
    for n in notes:
        print("  NOTE  " + n)
    if problems:
        print(f"FAIL: public_hygiene - {len(problems)} check(s): {problems}")
        return 1
    print("PASS: public_hygiene - public docs, community files and release boundary are clean")
    return 0


if __name__ == "__main__":
    sys.exit(main())
