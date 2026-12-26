#!/usr/bin/env python3
"""The OMF readers must agree with each other.  Ledger L65-06.

This repository has THREE hand-maintained record-stride tables — one in
`libs/lib65816/src/omf.c`, one in `libs/liblink/src/liblink.c`, one in
`apps/dumpiigs/src/dump.c` — and until now nothing checked they agreed.  A
format correction therefore had to be applied three times, and on 2026-08-30
the same defect recurred **twice in one day** for exactly that reason:

  * **L65-01** corrected `$F3` LEXPR framing in `rd_lexpr` and in `dump.c`, and
    missed `ll_lexpr`.  The linker then desynchronised inside the first LEXPR of
    ORCA's `PasLib`, fell back to raw data, discarded that segment's
    relocations and symbols — and exited **zero**.
  * **L65-03** taught the symbol-layout probe to `ll_global_entry` and missed
    `ll_local`, which carried its own copy of the house stride.  ORCA's
    `signalCommon` desynchronised the linker one byte in.

Both misses were silent, and both were found by hand.  This is the check whose
absence let that happen: it drives every reader over the same objects and
requires them all to consume every record.

It found a THIRD the moment it existed, and one no whole-segment check could
see: **both** readers took `$EE` RELEXPR's ORIGIN field to be the start of its
expression and stopped four bytes in.  ORCALib's `fscanf` carries
`EE | 02 | 02 00 00 00 | 83 06 '~scanf'` -- two bytes to patch, origin 2, then
the label reference.  Neither reader aborted and neither fell back; the walk
simply resumed on a plausible byte.  That is why the linker now cross-checks
each handler's advance against `omf_record_stride` and this test asserts the
cross-check is silent.

`dumpiigs` reports `aborted=true` when its walk desynchronises; `linkiigs`
warns "record parsing stopped ... falling back to raw data".  Neither is a
non-zero exit, which is why a suite can be green while a reader is broken —
so this test reads the diagnostics rather than the exit codes.

The corpus is every object the build produced (pass `--build-dir`), plus ORCA's
own libraries when `ORCA_AINCLUDE` points at the licensed tree.  Those matter
most: they are the only OMF here that Rosetta did not write, so they are the
only inputs that can catch a reader agreeing with our own writer's quirks.

Exit codes: 0 pass, 1 disagreement, 77 tools or corpus absent (CTest SKIP).
"""
from __future__ import annotations

import argparse
import glob
import os
import shutil
import subprocess
import sys
import tempfile


def snapshot_corpus(paths, cutoff, dest):
    """Copy each object that still exists and is new enough into `dest`.

    Ledger TST-23.  Under `ctest -j2` another test can delete its own
    temporary object between the glob and the read (2026-11-05: a full run
    failed with FileNotFoundError on apps/asmiigs/_scope2/on.omf).  An object
    that vanished is skipped; the readers work on private copies.  `cutoff`
    None keeps every object regardless of age."""
    kept = []
    for i, p in enumerate(paths):
        try:
            if cutoff is not None and os.path.getmtime(p) < cutoff:
                continue
            q = os.path.join(dest, "%04d_%s" % (i, os.path.basename(p)))
            shutil.copyfile(p, q)
        except FileNotFoundError:
            continue
        kept.append(q)
    return kept


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--dumpiigs", required=True)
    ap.add_argument("--linkiigs", required=True)
    ap.add_argument("--build-dir", required=True)
    args = ap.parse_args()

    if not (os.path.exists(args.dumpiigs) and os.path.exists(args.linkiigs)):
        print("SKIP: dumpiigs / linkiigs not present")
        return 77

    corpus = sorted(glob.glob(os.path.join(args.build_dir, "**", "*.omf"),
                              recursive=True))
    # Only objects this build actually produced -- a stale artefact from an
    # older writer is not evidence about today's readers.
    stdlib_rt = os.path.join(args.build_dir, "stdlib", "rt.omf")
    cutoff = (os.path.getmtime(stdlib_rt) - 5
              if os.path.exists(stdlib_rt) else None)
    snap_dir = tempfile.TemporaryDirectory(prefix="reader_agreement_")
    corpus = snapshot_corpus(corpus, cutoff, snap_dir.name)

    orca = os.environ.get("ORCA_AINCLUDE")
    foreign = []
    if orca:
        root = (os.path.dirname(orca.rstrip("/\\"))
                if os.path.basename(orca.rstrip("/\\")).lower() == "ainclude"
                else orca)
        for cand in ("PasLib", "BASICLib", "ORCALib"):
            p = os.path.join(root, cand)
            if os.path.exists(p):
                foreign.append(p)

    if not corpus and not foreign:
        print("SKIP: no objects to compare readers over")
        return 77

    failures = []

    def check(label, ok, detail=""):
        print("  %s  %s%s" % ("PASS" if ok else "FAIL", label,
                              ("   " + str(detail)) if detail else ""))
        if not ok:
            failures.append(label)

    with tempfile.TemporaryDirectory() as td:
        def read_both(path):
            """Return (dump_ok, link_ok, detail)."""
            r1 = subprocess.run([args.dumpiigs, path], capture_output=True,
                                text=True, timeout=300)
            out = r1.stdout or ""
            dump_ok = "aborted=false" in out
            r2 = subprocess.run(
                [args.linkiigs, path, "-o",
                 os.path.join(td, os.path.basename(path) + ".linked")],
                capture_output=True, text=True, timeout=300)
            err = r2.stderr or ""
            stopped = err.count("record parsing stopped")
            # Ledger L65-06.  The linker cross-checks each handler's own advance
            # against `omf_record_stride` and says so when they differ.  This is
            # the sharper signal: a wrong stride that happens to resume on a
            # plausible byte produces NO fallback at all.  It is what caught the
            # RELEXPR origin -- both readers were taking the origin as the
            # expression and stopping four bytes in, on files that otherwise
            # looked clean.
            disagreed = err.count("readers disagree")
            return (dump_ok, stopped == 0 and disagreed == 0,
                    "dump_aborted=%s link_fallbacks=%d stride_disagreements=%d"
                    % (not dump_ok, stopped, disagreed))

        # --- the objects this build produced ---------------------------------
        bad_dump, bad_link, disagree = [], [], []
        for p in corpus:
            d_ok, l_ok, _ = read_both(p)
            if not d_ok:
                bad_dump.append(os.path.basename(p))
            if not l_ok:
                bad_link.append(os.path.basename(p))
            if d_ok != l_ok:
                disagree.append(os.path.basename(p))

        check("every object this build produced is read by dumpiigs",
              not bad_dump, "%d bad: %s" % (len(bad_dump), bad_dump[:4]))
        check("...and by linkiigs, with no fallback to raw data",
              not bad_link, "%d bad: %s" % (len(bad_link), bad_link[:4]))
        # The agreement assertion proper: one reader succeeding where another
        # fails is the exact shape of both defects this test exists for.
        check("...and the two readers AGREE on every one (%d objects)"
              % len(corpus),
              not disagree, "%d disagree: %s" % (len(disagree), disagree[:4]))

        # --- objects Rosetta did NOT write -----------------------------------
        if not foreign:
            print("  SKIP  ORCA libraries not found (set ORCA_AINCLUDE) -- the "
                  "foreign-object leg did not run, and it is the leg that "
                  "catches a reader agreeing with our own writer's quirks")
        for p in foreign:
            d_ok, l_ok, detail = read_both(p)
            name = os.path.basename(p)
            check("ORCA's %s is read by dumpiigs" % name, d_ok, detail)
            check("  ...and by linkiigs, with no fallback to raw data",
                  l_ok, detail)

    print()
    if failures:
        print("FAIL: reader_agreement - %d assertion(s): %s"
              % (len(failures), failures[:6]))
        return 1
    print("PASS: reader_agreement - every reader consumes every record of "
          "every object, ours and ORCA's")
    return 0


if __name__ == "__main__":
    sys.exit(main())
