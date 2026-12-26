#!/usr/bin/env python3
"""Fetch the test prerequisites into `external/`.  Ledger DOC-07, ORCA-01.

Five gates need Apple's GS/OS 6.0.1 source -- the assembler's only external
oracle and every round-trip quality number this project quotes. That source is
Apple's and is deliberately **not redistributed** here, which keeps the
repository free of third-party code while still allowing the toolchain to be
validated against real programs. This makes obtaining it one command instead of
a manual download-and-unpack.

    python scripts/fetch_prereqs.py            # what is present, what is not
    python scripts/fetch_prereqs.py --fetch    # download and unpack

Nothing is downloaded unless `--fetch` is given: a test run that silently
reached the network would be a surprise, and would fail confusingly offline or
in CI. `external/` is git-ignored, so nothing fetched can be committed.

WHAT IS AND IS NOT FETCHABLE
----------------------------
**The GS/OS corpus is** -- `archive.org/details/GSOS_6.0.1_source` publishes
`IIGS.601.SRC.tar` (~44 MB), and this resolves the download URL through the
archive.org metadata API rather than hard-coding a path that may move.

**ORCA's assembler includes are not.** ByteWorks publish ORCA's libraries and
compilers at `github.com/orgs/byteworksinc/repositories` -- ORCA-C,
ORCA-Pascal, ORCALib, PasLib, Shell, SysLib -- but the `AInclude/`
and `AppleUtil/` macro files ship with the ORCA *product* and are not in those
repositories (checked: only `m16.int64` appears, in ORCALib). So ORCA cannot be
fetched here, and that is exactly why `stdlib/orca-compat/` exists: it assembles
**181 of 223** corpus modules to byte-identical objects with ORCA absent
entirely, which `asmiigs_corpus_orca_absent` and its masters twin now gate. The
remaining 42 need includes that ship only with the ORCA product, and are the
only thing an ORCA installation still buys.
"""
from __future__ import annotations

import argparse
import json
import os
import shutil
import sys
import tarfile
import urllib.request

ARCHIVE_ID = "GSOS_6.0.1_source"
ARCHIVE_PAGE = "https://archive.org/details/" + ARCHIVE_ID
METADATA_API = "https://archive.org/metadata/" + ARCHIVE_ID
BYTEWORKS = "https://github.com/orgs/byteworksinc/repositories"
UA = {"User-Agent": "rosetta-fetch-prereqs"}


def repo_root():
    return os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def corpus_dir():
    return os.path.join(repo_root(), "external", ARCHIVE_ID)


def have_corpus():
    return os.path.isdir(os.path.join(corpus_dir(), "GSToolbox"))


def have_orca():
    for base in (os.path.join(repo_root(), "external", "ORCA", "Libraries"),
                 os.environ.get("ORCA_AINCLUDE", "")):
        if base and os.path.isdir(os.path.join(base, "AInclude")):
            return base
    return None


def resolve_download():
    """Ask archive.org which file to take, rather than hard-coding one."""
    req = urllib.request.Request(METADATA_API, headers=UA)
    with urllib.request.urlopen(req, timeout=60) as r:
        meta = json.load(r)
    best = None
    for f in meta.get("files", []):
        name = f.get("name", "")
        if name.lower().endswith((".tar", ".tar.gz", ".tgz", ".zip")):
            size = int(f.get("size") or 0)
            if best is None or size > best[1]:
                best = (name, size)
    if not best:
        raise RuntimeError("no archive file listed at " + METADATA_API)
    return "https://archive.org/download/%s/%s" % (ARCHIVE_ID, best[0]), best[1]


def report_progress(done, total):
    if not total:
        return
    pct = done * 100 // total
    sys.stdout.write("\r    %d%%  (%.1f of %.1f MB)"
                     % (pct, done / 1048576.0, total / 1048576.0))
    sys.stdout.flush()


def fetch():
    if have_corpus():
        print("  corpus already present at %s" % corpus_dir())
        return 0
    url, size = resolve_download()
    print("  source : %s" % ARCHIVE_PAGE)
    print("  file   : %s (%.1f MB)" % (url.rsplit("/", 1)[-1], size / 1048576.0))
    dest = corpus_dir()
    os.makedirs(dest, exist_ok=True)
    tmp = os.path.join(dest, ".download.tmp")
    req = urllib.request.Request(url, headers=UA)
    with urllib.request.urlopen(req, timeout=120) as r, open(tmp, "wb") as fh:
        total = int(r.headers.get("Content-Length") or size)
        done = 0
        while True:
            chunk = r.read(1 << 20)
            if not chunk:
                break
            fh.write(chunk)
            done += len(chunk)
            report_progress(done, total)
    print()
    print("  unpacking...")
    with tarfile.open(tmp) as tf:
        # Refuse a member that would escape the destination.  A tarball from a
        # third party is untrusted input, and `..` in a member path is the
        # classic way one writes outside the directory it was told to use.
        base = os.path.abspath(dest)
        for m in tf.getmembers():
            target = os.path.abspath(os.path.join(dest, m.name))
            if not target.startswith(base + os.sep) and target != base:
                raise RuntimeError("refusing tar member outside the destination: %s"
                                   % m.name)
        tf.extractall(dest)
    os.remove(tmp)

    # The tar may unpack a single top-level directory; hoist it so that
    # external/<id>/GSToolbox exists, which is what everything looks for.
    if not have_corpus():
        entries = [e for e in os.listdir(dest) if not e.startswith(".")]
        if len(entries) == 1:
            inner = os.path.join(dest, entries[0])
            if os.path.isdir(os.path.join(inner, "GSToolbox")):
                for item in os.listdir(inner):
                    shutil.move(os.path.join(inner, item), os.path.join(dest, item))
                os.rmdir(inner)
    if not have_corpus():
        print("  FAIL: unpacked, but %s/GSToolbox is still missing -- the archive "
              "layout is not what was expected." % dest)
        return 1
    print("  corpus ready: %s" % corpus_dir())
    return 0


def status():
    ok = have_corpus()
    print("Rosetta test prerequisites")
    print()
    print("  GS/OS 6.0.1 corpus : %s" % ("present" if ok else "MISSING"))
    print("      %s" % corpus_dir())
    if not ok:
        print("      Fetch it with:  python scripts/fetch_prereqs.py --fetch")
        print("      Or download by hand from %s" % ARCHIVE_PAGE)
    orca = have_orca()
    print()
    print("  ORCA includes      : %s (optional)"
          % ("present" if orca else "not installed"))
    if orca:
        print("      %s" % orca)
    else:
        print("      Not required for 181 of 223 corpus modules -- "
              "stdlib/orca-compat/")
        print("      covers those byte-identically.  The remaining 42 use")
        print("      includes that ship with the ORCA product and are NOT in")
        print("      ByteWorks' repositories: %s" % BYTEWORKS)
    print()
    if ok:
        print("Seven oracled gates can run -- five needing ORCA too, and two")
        print("(asmiigs_corpus_orca_absent and its masters twin) needing only")
        print("this corpus.  Without it they report Skipped,")
        print("and `scripts/check_ctest_coverage.py` fails CI on any UNDECLARED skip.")
    return 0 if ok else 0


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--fetch", action="store_true",
                    help="download and unpack the GS/OS corpus into external/")
    args = ap.parse_args()
    if not args.fetch:
        return status()
    try:
        return fetch()
    except Exception as exc:                      # noqa: BLE001
        print("  FAIL: %s: %s" % (type(exc).__name__, exc))
        print("  Download by hand from %s and unpack so that" % ARCHIVE_PAGE)
        print("  %s/GSToolbox exists." % corpus_dir())
        return 1


if __name__ == "__main__":
    sys.exit(main())
