"""Does a decompile preserve RELOCATABILITY, not just the code bytes?

Code-identical is 106 of 141, whole-object round trip is 14 of 161, and the gap
has been waved at as "regenerated symbol records".  Some of it is: a decompile
invents its own label names, so symbol records legitimately differ.  Relocation
records are a different matter.  An operand that was relocatable and comes back
fixed is a program that loads at the wrong address -- byte-identical code and a
broken image -- and nothing in the tree looks at that.

Counts the relocation-bearing records on both sides, per module:

  $E2 RELOC   $E3 INTERSEG   $F5 cRELOC   $F6 cINTERSEG   $F7 SUPER

and, the number that matters, matches every patch SITE the original relocates
against the reassembly (`omf_sites.py`).  MISSING is a site the original
relocates and the reassembly does not; WRONGLY ADDED is the reverse; WRONG KIND
is a site both relocate but not the same way.

Ledger TST-15.  Until 2026-09-02 the site match keyed off explicit
`$E2/$E3/$F5/$F6` lines only, so every site carried by a `$F7` SUPER page list
was invisible on BOTH sides.  That mis-scored the work this gate steered: the
original -- asmiigs packs at eight or more relocations of one size per segment
-- is dense and packs, and a decompile that loses most of a segment's
relocations gets the survivors back EXPLICIT, where each correct recovery was
counted as a fabrication while the losses that caused the flip stayed unseen.
72 of the 83 "wrongly added" at 034e176 were correct recoveries; 628 real
losses had nothing watching.  The parser lives in `omf_sites.py` and is shared
with the diagnostic instruments so the four cannot drift apart again.
"""
from __future__ import annotations

import argparse
import collections
import os
import re
import subprocess
import sys
import tempfile

import corpus_location
import omf_sites

RELOC_RE = re.compile(r"\$(E2|E3|F5|F6|F7) ")


def reloc_counts(text):
    """Per-record-type counts.  A `$F7` SUPER record counts ONCE however many
    sites it packs, which is why this feeds only the coarse deviation ratchet."""
    c = collections.Counter()
    for m in RELOC_RE.finditer(text):
        c[m.group(1)] += 1
    return c


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--deasmiigs", required=True)
    ap.add_argument("--dumpiigs", required=True)
    # Measured 2026-09-01: every record type is UNDER-represented in the
    # reassembly (F6 8877->7032, F5 2279->1126, F7 143->112, E3 16->14,
    # E2 8->7), so removing any emitted record -- including a FABRICATED one --
    # moves its type further below the original and adds exactly 1 to this
    # number.  On this corpus deviation is monotonically hostile to removing
    # fabrications and cannot be tightened by fixing them.  Use --max-lost and
    # --max-invented to judge a change; this one guards against gross
    # regression only.  Ledger DSM-67.
    ap.add_argument("--max-deviation", type=int, default=None,
                    help="ratchet on total |reassembled - original| summed over "
                         "record types. Ledger DSM-35: the old --max-losing "
                         "counted modules that LOSE relocations, which punishes "
                         "removing SPURIOUS ones -- $F5 went 2949 -> 2096 against "
                         "an original 2095, unambiguously better, and the old "
                         "metric called it a regression.")
    ap.add_argument("--max-wrongly-added", "--max-invented", dest="max_wrongly_added",
                    type=int, default=None,
                    help="ratchet: fail if more relocation SITES are invented "
                         "than this (omit to not gate; 0 is a real ratchet)")
    ap.add_argument("--max-missing", "--max-lost", dest="max_missing",
                    type=int, default=None,
                    help="ratchet: fail if more relocation SITES are lost than "
                         "this (omit to not gate; 0 is a real ratchet).  This is the headline DSM-33 "
                         "number and was ungated until 2026-08-31 (DOC-16): "
                         "--max-deviation counts RECORDS and --max-invented "
                         "counts fabrications, so nothing pinned the metric the "
                         "whole effort is measured by, and the 5392 -> 3207 "
                         "improvement could have regressed unnoticed.")
    ap.add_argument("--max-missing-non-super", type=int, default=None,
                    help="ratchet: fail if more NON-SUPER missing sites than this. "
                         "OMF-SUPER ($F7) losses stay reported but are not counted "
                         "as DSM-33 fidelity until SUPER file/segment semantics are "
                         "corrected (queue OMF-SUPER). Prefer this over --max-missing "
                         "when SUPER would otherwise inflate the honesty claim.")
    ap.add_argument("--max-wrong-kind", type=int, default=None,
                    help="ratchet: fail if more sites than this are relocated "
                         "on both sides with a DIFFERENT kind, size or shift "
                         "(omit to not gate; 0 is a real ratchet).  Ledger DSM-77: an INTERSEG that "
                         "comes back as a same-segment RELOC at the same offset "
                         "is a wrong reference, and the old key scored it "
                         "CORRECT.")
    ap.add_argument("--min-correct", type=int, default=None,
                    help="floor: fail if fewer sites than this are kept "
                         "(omit to not gate; 0 is a real ratchet).  The three maxima above cannot see "
                         "a shrunken denominator -- a mis-set ORCA_AINCLUDE "
                         "turns 4 assemble failures into 66 and every count "
                         "FALLS, which reads as improvement.  A floor on the "
                         "successes is the only one of the five that fails "
                         "when the corpus quietly gets smaller.")
    # Ledger DSM-94.  An import is an expression record, not a relocation, so
    # none of the site counts above can see one: a decompile that emitted the
    # placeholder `jsl >$000000` for every imported name passed every ratchet.
    # Keyed like a site: (segment, offset, record, width, origin, expression).
    ap.add_argument("--min-expr-kept", type=int, default=None,
                    help="floor on expression records (imports) the reassembly "
                         "reproduces exactly")
    ap.add_argument("--max-expr-added", type=int, default=None,
                    help="ceiling on expression records the reassembly has and "
                         "the original does not")
    ap.add_argument("--max-losing", type=int, default=None,
                    help="ratchet: fail if more modules than this lose "
                         "relocations (omit to not gate)")
    args = ap.parse_args()
    asmiigs, deasmiigs, dumpiigs = args.asmiigs, args.deasmiigs, args.dumpiigs
    # The corpus is found the way every other gate finds it (ledger DOC-07):
    # GSOS_SRC / ORCA_AINCLUDE if set, else the `external/` defaults.  ORCA is
    # still REQUIRED here, unlike the `*_orca_absent` assembler gates: without
    # its includes 42 modules do not assemble, and a ratchet measured over 161
    # modules would then be judging 119 -- a smaller corpus that passes every
    # maximum and means something else.
    SRC, ORCA = corpus_location.find_corpus(), corpus_location.find_orca()
    if not (SRC and ORCA):
        print(corpus_location.missing_message())
        return 77
    GT = os.path.join(SRC, "GSToolbox")
    ordered = [os.path.join(ORCA, "AInclude"), os.path.join(ORCA, "AppleUtil"),
               os.path.join(ORCA, "m2defs"), os.path.join(SRC, "GS.OS", "Common"),
               os.path.join(SRC, "A.U.G", "Finder"),
               os.path.join(SRC, "GS.OS", "NetBoot", "Console"),
               os.path.join(SRC, "GS.OS", "NetBoot", "Logon"), SRC, GT]
    inc = corpus_location.orca_utility_argument_flags(ORCA)
    for d in ordered:
        if os.path.isdir(d):
            inc += ["-I", d]

    mods = sorted(os.path.join(r, f) for r, _, fs in os.walk(GT) for f in fs
                  if f.lower().endswith(".asm"))

    tot_orig = collections.Counter()
    tot_back = collections.Counter()
    lost_mods, gained_mods, clean = [], [], 0
    wrongly_added_mods = []   # (n, module) -- see the print below
    missing_mods = []
    wrong_kind_sites = []     # (module, seg, off, was, now)
    sites_lost = sites_made = sites_kept = sites_wrong = 0
    packed_lost = unpacked_kept = 0
    wrong_by_kind = collections.Counter()
    missing_by_kind = collections.Counter()
    added_by_kind = collections.Counter()
    measured = 0
    expr_kept = expr_missing = expr_added = 0
    expr_missing_mods = []
    with tempfile.TemporaryDirectory() as td:
        for m in mods:
            # Ledger TST-11.  The corpus has 13 DUPLICATE basenames (adb, mm,
            # misc.tools, text, common, slabs, ...).  Keying scratch files by
            # basename made the second of each pair overwrite the first -- and,
            # worse, deasmiigs writes a `<input>.dproj` sidecar and AUTO-LOADS
            # one if it is there, so the second module inherited the first's
            # annotations and renames.  That is DSM-05's failure mode, inside the
            # measuring apparatus.  The key is the module's path, so each gets its
            # own scratch space.
            name = os.path.splitext(os.path.relpath(m, GT))[0].replace(os.sep, "_")
            omf = os.path.join(td, name + ".omf")
            if subprocess.run([asmiigs, m, "-o", omf] + inc + corpus_location.makefile_defines(m) + ["-I", os.path.dirname(m)],
                              capture_output=True, text=True, timeout=300,
                              errors="replace").returncode != 0:
                continue
            s = os.path.join(td, name + ".s")
            rt = os.path.join(td, name + ".rt.omf")
            d = subprocess.run([deasmiigs, omf, "-o", s], capture_output=True,
                               text=True, timeout=180, errors="replace")
            # Honour the exit code.  Checking only that the file EXISTS measured
            # decompiles deasmiigs had already REFUSED -- it names an undefined symbol
            # and exits 1 -- and then counted the relocations of an object built from
            # source its own producer called invalid.  `PrinterDrivers/LW/lw.asm` is one:
            # 1776 symbolic DW entries, refused, and it contributed 1185 to the
            # deviation.  Same defect linked_roundtrip.py records fixing.
            if d.returncode != 0 or not os.path.exists(s):
                continue
            if subprocess.run([asmiigs, s, "-o", rt], capture_output=True, text=True,
                              timeout=300, errors="replace").returncode != 0:
                continue
            measured += 1
            ta, tb = omf_sites.dump_text(dumpiigs, omf), omf_sites.dump_text(dumpiigs, rt)
            sa, sb = omf_sites.parse_sites(ta), omf_sites.parse_sites(tb)
            correct, missing, added, wrong = omf_sites.compare(sa, sb)
            sites_kept += len(correct)
            sites_lost += len(missing)
            sites_made += len(added)
            sites_wrong += len(wrong)
            packed_lost += sum(1 for k in missing if sa[k][3])
            unpacked_kept += sum(1 for k in correct if sa[k][3] and not sb[k][3])
            if added:
                wrongly_added_mods.append((len(added), name))
            if missing:
                missing_mods.append((len(missing), name))
            for k in wrong:
                wrong_kind_sites.append((name, k[0], k[1], omf_sites.sig_str(sa[k]),
                                         omf_sites.sig_str(sb[k])))
                wrong_by_kind["%s->%s" % (omf_sites.sig_str(sa[k][:3] + (False,)),
                                          omf_sites.sig_str(sb[k][:3] + (False,)))] += 1
            for k in missing:
                missing_by_kind[omf_sites.sig_str(sa[k][:3] + (False,))] += 1
            for k in added:
                added_by_kind[omf_sites.sig_str(sb[k][:3] + (False,))] += 1
            ea = collections.Counter(omf_sites.expr_records(omf))
            eb = collections.Counter(omf_sites.expr_records(rt))
            expr_kept += sum((ea & eb).values())
            em = sum((ea - eb).values())
            expr_missing += em
            expr_added += sum((eb - ea).values())
            if em:
                expr_missing_mods.append((em, name))
            a, b = reloc_counts(ta), reloc_counts(tb)
            if not a and not b:
                continue
            tot_orig.update(a)
            tot_back.update(b)
            lost = sum(max(0, a[k] - b[k]) for k in set(a) | set(b))
            gained = sum(max(0, b[k] - a[k]) for k in set(a) | set(b))
            if lost:
                lost_mods.append((lost, name, dict(a), dict(b)))
            if gained:
                gained_mods.append((gained, name))
            if not lost and not gained:
                clean += 1

    lost_mods.sort(reverse=True)
    print("relocation fidelity across the corpus")
    print("  modules measured (assembled, decompiled, reassembled): %d" % measured)
    print("  original :", dict(tot_orig))
    print("  reassembled:", dict(tot_back))
    print("  modules with identical relocation counts : %d" % clean)
    print("  modules LOSING relocations               : %d" % len(lost_mods))
    print("  modules gaining relocations              : %d" % len(gained_mods))
    for lost, name, a, b in lost_mods[:12]:
        print("    %-22s lost %4d   orig=%s back=%s" % (name, lost, a, b))
    dev = sum(abs(tot_orig[k] - tot_back[k]) for k in set(tot_orig) | set(tot_back))
    print("  total deviation from the original      : %d" % dev)
    print("  relocation sites correct / MISSING / WRONGLY ADDED / WRONG KIND : "
          "%d / %d / %d / %d" % (sites_kept, sites_lost, sites_made, sites_wrong))
    # The SUPER view, for the reader who remembers the pre-TST-15 numbers: how
    # many of the losses were packed in the original (invisible before), and
    # how many kept sites came back explicit (each scored as a fabrication
    # before).  Diagnostic only.
    print("  ...of the MISSING, carried by a $F7 SUPER record in the original: %d"
          % packed_lost)
    print("  ...of the MISSING, NOT SUPER-carried (DSM-33 non-SUPER ratchet view): %d"
          % (sites_lost - packed_lost))
    print("  ...of the correct, SUPER-packed in the original but explicit in "
          "the reassembly: %d" % unpacked_kept)
    # By signature, so a class can be attributed: `R3` is a same-segment
    # 3-byte site, `I2/-16` the bank word of an intersegment address.
    def _by_kind(label, c):
        if c:
            print("  %s by kind: %s" % (label, ", ".join(
                "%s %d" % (k, n) for k, n in c.most_common())))
    _by_kind("MISSING", missing_by_kind)
    _by_kind("WRONGLY ADDED", added_by_kind)
    _by_kind("WRONG KIND", wrong_by_kind)
    # A total says a number moved; it does not say where to look, and this
    # ledger has three rows (DSM-35, DSM-39, DSM-46) whose wrong turn began
    # with a count nobody could attribute.  An INVENTED site is a fabricated
    # address in an object that will be loaded, so name the worst offenders.
    if wrongly_added_mods:
        wrongly_added_mods.sort(reverse=True)
        print("  worst for WRONGLY ADDED relocations -- the object gets a")
        print("  relocation the original does not have, so the loader")
        print("  overwrites data the program needs:")
        for n, name in wrongly_added_mods[:8]:
            print("    %-22s %d" % (name, n))
    if missing_mods:
        missing_mods.sort(reverse=True)
        print("  worst for MISSING relocations:")
        for n, name in missing_mods[:8]:
            print("    %-22s %d" % (name, n))
    if wrong_kind_sites:
        print("  WRONG KIND -- relocated on both sides, but not the same way")
        print("  (ledger DSM-77: usually an INTERSEG re-emitted as a local reference):")
        for name, seg, off, was, now in wrong_kind_sites[:12]:
            print("    %-30s seg %2d off $%04X  %s -> %s" % (name, seg, off, was, now))
    print("  expression records (imports) kept / MISSING / WRONGLY ADDED : "
          "%d / %d / %d" % (expr_kept, expr_missing, expr_added))
    if expr_missing_mods:
        expr_missing_mods.sort(reverse=True)
        print("  worst for MISSING expression records:")
        for n, name in expr_missing_mods[:8]:
            print("    %-22s %d" % (name, n))
    non_super_missing = sites_lost - packed_lost
    if args.max_missing_non_super is not None and non_super_missing > args.max_missing_non_super:
        print("FAIL: %d non-SUPER relocation sites MISSING (DSM-33 view; "
              "SUPER-carried %d reported separately, OMF-SUPER open), ratchet is %d"
              % (non_super_missing, packed_lost, args.max_missing_non_super))
        return 1
    if args.max_missing is not None and sites_lost > args.max_missing:
        print("FAIL: %d relocation sites MISSING (the address is never "
              "fixed up at load), ratchet is %d"
              % (sites_lost, args.max_missing))
        return 1
    if args.max_losing is not None and len(lost_mods) > args.max_losing:
        print("FAIL: %d modules lose relocations, ratchet is %d"
              % (len(lost_mods), args.max_losing))
        return 1
    if args.max_deviation is not None and dev > args.max_deviation:
        print("FAIL: deviation %d, ratchet is %d" % (dev, args.max_deviation))
        return 1
    # Ledger DSM-39.  The deviation number above counts RECORDS and so cannot
    # tell a lost relocation from a removed FABRICATION -- it scored the removal
    # of 2874 invented intersegment pointers as a regression.  This gate counts
    # patch SITES the reassembly relocates and the original does NOT, which is
    # unambiguous: the original is the authority on what is an address.
    if args.max_wrongly_added is not None and sites_made > args.max_wrongly_added:
        print("FAIL: %d relocation sites WRONGLY ADDED (the loader would "
              "overwrite data), ratchet is %d"
              % (sites_made, args.max_wrongly_added))
        return 1
    if args.max_wrong_kind is not None and sites_wrong > args.max_wrong_kind:
        print("FAIL: %d relocation sites of the WRONG KIND (relocated, but "
              "not as the original relocates them), ratchet is %d"
              % (sites_wrong, args.max_wrong_kind))
        return 1
    if args.min_correct is not None and sites_kept < args.min_correct:
        print("FAIL: only %d relocation sites correct, floor is %d -- either "
              "a regression or a smaller corpus (check the module count above)"
              % (sites_kept, args.min_correct))
        return 1
    if args.min_expr_kept is not None and expr_kept < args.min_expr_kept:
        print("FAIL: only %d expression records kept, floor is %d -- an import "
              "the decompile no longer names" % (expr_kept, args.min_expr_kept))
        return 1
    if args.max_expr_added is not None and expr_added > args.max_expr_added:
        print("FAIL: %d expression records WRONGLY ADDED, ratchet is %d"
              % (expr_added, args.max_expr_added))
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
