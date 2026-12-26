#!/usr/bin/env python3
"""Hash only the EMITTED CODE of every corpus module, ignoring records.

A corpus re-bless compares whole-object hashes, so it cannot tell "the code
changed" from "a record was added".  That distinction is the difference between
a regression and a metadata improvement, and getting it wrong is how an
inflated BYTECNT was blessed into the baselines earlier in this audit
(ledger L65-01).

This prints one hash per module over the concatenated segment data only.  Run
it with two different `asmiigs` builds and diff the output: identical hashes
prove the code is untouched whatever happened to the records.

Set `GSOS_SRC` and `ORCA_AINCLUDE` as for `asmiigs_gsos_corpus`.
"""
from __future__ import annotations

import argparse
import hashlib
import os
import subprocess
import sys
import tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from corpus_roundtrip import segment_code  # noqa: E402


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--limit", type=int, default=0)
    args = ap.parse_args()

    import corpus_location
    SRC = corpus_location.find_corpus() or ""
    ORCA = corpus_location.find_orca() or ""
    if not (SRC and ORCA and os.path.isdir(SRC) and os.path.isdir(ORCA)):
        import corpus_location
        print(corpus_location.missing_message())
        return 77

    GT = os.path.join(SRC, "GSToolbox")
    ordered = [os.path.join(ORCA, "AInclude"), os.path.join(ORCA, "AppleUtil"),
               os.path.join(ORCA, "m2defs"), os.path.join(SRC, "GS.OS", "Common"),
               os.path.join(SRC, "A.U.G", "Finder"),
               os.path.join(SRC, "GS.OS", "NetBoot", "Console"),
               os.path.join(SRC, "GS.OS", "NetBoot", "Logon"), SRC, GT]
    base_I = []
    for d in ordered:
        if os.path.isdir(d):
            base_I += ["-I", d]

    mods = []
    for root, _, files in os.walk(GT):
        for f in files:
            if f.lower().endswith(".asm"):
                mods.append(os.path.join(root, f))
    mods.sort()
    if args.limit:
        mods = mods[:args.limit]

    with tempfile.TemporaryDirectory() as td:
        for f in mods:
            name = os.path.splitext(os.path.basename(f))[0]
            out = os.path.join(td, name + ".omf")
            r = subprocess.run([args.asmiigs, f, "-o", out] + base_I +
                               ["-I", os.path.dirname(f)],
                               capture_output=True, text=True, timeout=300,
                               errors="replace")
            if r.returncode != 0 or not os.path.exists(out):
                print("%-28s ASSEMBLE_FAIL" % name)
                continue
            segs = segment_code(out)
            if segs is None:
                print("%-28s UNREADABLE" % name)
                continue
            h = hashlib.sha256()
            for sname, data in segs:
                h.update(sname.encode("latin-1", "replace"))
                h.update(data)
            print("%-28s %s" % (name, h.hexdigest()[:16]))
    return 0


if __name__ == "__main__":
    sys.exit(main())
