#!/usr/bin/env python3
"""GS/OS assembly corpus check for asmiigs (the asm analog of cciigs's C corpus gate).

Runs every self-contained assembly module in an Apple GS/OS source tree through asmiigs
-- with the ORCA E16/M16 interfaces in ../../../interfaces/orca-ainclude/ on the
include path -- and tallies how many assemble clean. This is the hardening corpus
for asmiigs: 2026-06-19 baseline = 138/139 resolvable modules assemble (the lone
gap = an unrecognized `source` directive in PrintMgr/prchooser.asm).

Usage (PowerShell):
  $env:GSOS_SRC = "<path to the GS/OS source root>"
  $env:ASMIIGS  = "<...\\asmiigs.exe>"   # optional; auto-detected from build dirs
  python apps/asmiigs/tests/gsos_corpus.py

Notes:
  * asmiigs handles classic-Mac CR line endings + the `:folder:file` include syntax,
    and its include search is case-insensitive.
  * asmiigs caps the number of -I dirs, so this uses a LEAN, ORDERED -I (interfaces
    first), plus each file's own directory.
  * GSOS_CORPUS_SCOPE=toolbox (default) selects `.asm`, `.a` and `.aii`.
    `--suffixes .asm` preserves the historical zero-failure `.asm` gate.
    GSOS_CORPUS_SCOPE=gsos discovers extensionless GS/OS masters by source
    content and ignores `--suffixes`.
  * `--external-oracle DIR` compares each assembled object with a file in
    DIR. `Resource.a` uses `RESOURCE.MGR` when that name is present;
    every other module uses its source basename. The report is a
    differing-byte count and decimal offsets. `--require-external-oracle`
    exits 77, before assembly, when that directory and
    ROSETTA_GSOS_REFERENCE are both absent.
"""
import argparse, hashlib, json, os, re, sys, subprocess, tempfile
from collections import Counter

try:
    sys.stdout.reconfigure(encoding='utf-8', errors='replace')
except Exception:
    pass

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "..", "..", ".."))
sys.path.insert(0, os.path.join(REPO, "scripts"))
import corpus_location

# Ledger ASM-143: &SysDate / &SysTime are the build time unless SOURCE_DATE_EPOCH
# fixes them.  The baselines hold Apple's stamp, 06-May-93 16:11:47 (START.GS.OS,
# P8, RAM5), so ram5.aii, GQuit.src and MliSrc.aii hash the same every day.
os.environ.setdefault("SOURCE_DATE_EPOCH", "736704707")

# Explicit overrides remain authoritative, even when invalid. The shared
# resolver supplies the documented external/ defaults only without an override.
ORCA = (os.environ.get("ORCA_AINCLUDE", "").strip()
        or corpus_location.find_orca()
        or os.path.join(REPO, "interfaces", "orca-ainclude"))

# Exit 77, not 2, when a corpus root is absent: CTest is configured with
# SKIP_RETURN_CODE 77 for this gate, so a checkout without the (licensed, not
# redistributable) Apple and ORCA trees records a genuine Skipped instead of a
# pass.  A bare `return()`/exit 0 would score the missing input as a PASS --
# the same trap ledger TST-01 documents for the byte_diff gates.
SRC = os.environ.get("GSOS_SRC", "").strip() or corpus_location.find_corpus()
if not SRC or not os.path.isdir(SRC):
    print(corpus_location.missing_message())
    sys.exit(77)
# ORCA is OPTIONAL since ledger ORCA-01.  `stdlib/orca-compat/` is a generated
# compatibility layer that supplies the E16/M16 tool macros and interface
# constants, so ORCA-dialect source assembles with ORCA absent entirely.
#
# Until 2026-08-31 this gate skipped without ORCA, which meant the corpus was
# NEVER assembled against the compatibility layer by anything registered --
# while "147 of 157 byte-identical with ORCA absent" was quoted as fact in five
# files including both agent-instruction files.  That number came from a
# throwaway script that is not in the tree, so nothing could reproduce it.
# Ledger ORCA-02.  Set ROSETTA_ORCA_MODE=compat to force the layer even when a
# real ORCA is installed, which is what the `_orca_absent` gate does.
ORCA_COMPAT = os.path.join(REPO, "stdlib", "orca-compat")
ORCA_MODE = os.environ.get("ROSETTA_ORCA_MODE", "").strip().lower()
have_orca = os.path.isdir(ORCA) and any(os.scandir(ORCA))
if ORCA_MODE == "compat" or not have_orca:
    if not os.path.isdir(ORCA_COMPAT) or not any(os.scandir(ORCA_COMPAT)):
        print("SKIP: neither ORCA nor stdlib/orca-compat/ is available.")
        sys.exit(77)
    USING_COMPAT = True
    why = "forced by ROSETTA_ORCA_MODE=compat" if ORCA_MODE == "compat"           else "ORCA not installed"
    print("ORCA interfaces: stdlib/orca-compat/ (%s)" % why)
else:
    USING_COMPAT = False
    print("ORCA interfaces: %s" % ORCA)
GT = os.path.join(SRC, "GSToolbox")
SCOPE = os.environ.get("GSOS_CORPUS_SCOPE", "toolbox").strip().lower()
if SCOPE not in ("toolbox", "gsos"):
    print("GSOS_CORPUS_SCOPE must be 'toolbox' or 'gsos'.")
    sys.exit(2)
SCAN_ROOT = GT if SCOPE == "toolbox" else os.path.join(SRC, "GS.OS")
if not os.path.isdir(SCAN_ROOT):
    print("Corpus component root not found: %s" % SCAN_ROOT)
    sys.exit(2)

ASM = os.environ.get("ASMIIGS", "")
if not ASM or not os.path.exists(ASM):
    for c in [os.path.join(REPO, "build", "apps", "asmiigs", "asmiigs.exe"),
              os.path.join(REPO, "build", "apps", "asmiigs", "Release", "asmiigs.exe"),
              os.path.join(REPO, "build", "apps", "asmiigs", "asmiigs")]:
        if os.path.exists(c):
            ASM = c
            break
if not ASM or not os.path.exists(ASM):
    print("Set ASMIIGS to the asmiigs executable.")
    sys.exit(2)

ap = argparse.ArgumentParser()
ap.add_argument("--json-out", help="write the deterministic per-file report here")
ap.add_argument("--max-failures", type=int, default=0,
                help="successful exit when actionable failures do not exceed N")
ap.add_argument("--min-selected", type=int, default=1,
                help="fail if fewer than N modules are selected "
                     "(a gate over an empty corpus is not a pass)")
ap.add_argument("--max-absent", type=int, default=0,
                help="modules in the baseline that this run may legitimately "
                     "not select, e.g. those needing ORCA-only includes when "
                     "assembling against stdlib/orca-compat/.  A count ABOVE "
                     "this fails: the layer losing coverage must not look like "
                     "success.  MOVED hashes are never tolerated.")
ap.add_argument("--baseline",
                help="compare each module's OUTPUT hash against this blessed "
                     "JSON and fail on any difference")
ap.add_argument("--bless", action="store_true",
                help="rewrite --baseline from this run instead of comparing")
ap.add_argument("--fail-on-unsafe-warnings", action="store_true",
                help="count unresolved, MULTIDEF, and non-converged layout diagnostics as failures")
ap.add_argument("--suffixes", default=".asm,.a,.aii",
                help="toolbox scope only: comma-separated filename suffixes")
ap.add_argument("--external-oracle",
                help="compare assembled objects with files in this directory")
ap.add_argument("--external-budget", type=int, default=0,
                help="allowed differing bytes across the external oracle")
ap.add_argument("--require-external-oracle", action="store_true",
                help="exit 77 before assembly when no oracle directory is available")
args = ap.parse_args()


def normalized_suffixes(text):
    found = []
    for part in text.split(","):
        part = part.strip().lower()
        if not part:
            continue
        if not part.startswith("."):
            part = "." + part
        if part == "." or any(ch in part for ch in "/\\"):
            print("invalid --suffixes entry %r" % part)
            sys.exit(2)
        if part not in found:
            found.append(part)
    if not found:
        print("--suffixes selected no suffixes.")
        sys.exit(2)
    return tuple(found)


TOOLBOX_SUFFIXES = normalized_suffixes(args.suffixes)
oracle_dir = (args.external_oracle or "").strip()
if args.require_external_oracle and not oracle_dir:
    oracle_dir = os.environ.get("ROSETTA_GSOS_REFERENCE", "").strip()
if args.require_external_oracle and (not oracle_dir or not os.path.isdir(oracle_dir)):
    print("SKIP: ROSETTA_GSOS_REFERENCE is absent.")
    sys.exit(77)
if oracle_dir and not os.path.isdir(oracle_dir):
    print("ERROR: external oracle directory does not exist: %s" % oracle_dir)
    sys.exit(2)
oracle_index = {}
if oracle_dir:
    for name in os.listdir(oracle_dir):
        if os.path.isfile(os.path.join(oracle_dir, name)):
            oracle_index.setdefault(name.lower(), name)


def oracle_reference_name(rel):
    base = os.path.basename(rel).lower()
    if base == "resource.a" and "resource.mgr" in oracle_index:
        return oracle_index["resource.mgr"]
    return oracle_index.get(base)


def differing_offsets(left, right):
    with open(left, "rb") as fp:
        produced = fp.read()
    with open(right, "rb") as fp:
        reference = fp.read()
    count = max(len(produced), len(reference))
    offsets = []
    for index in range(count):
        got = produced[index] if index < len(produced) else None
        want = reference[index] if index < len(reference) else None
        if got != want:
            offsets.append(index)
    return offsets


def format_external(name, offsets):
    if not offsets:
        return "external: %s 0 differing bytes" % name
    shown = ",".join(str(offset) for offset in offsets[:24])
    if len(offsets) > 24:
        shown += ",..."
    return "external: %s %d differing bytes at %s" % (name, len(offsets), shown)

# Index present basenames (GS/OS tree + the ORCA interfaces) and collect
# candidates.  Extensionless source is normal under GS.OS, so that scope uses
# content signatures and explicitly rejects derived/history artifacts.
present = set()
asm_files = []
# Index the interface root actually in use: with the compatibility layer the
# ORCA tree may not exist at all, and a stale index would mark every E16/M16
# include ABSENT, silently emptying the self-contained selection.
for base in (SRC, (ORCA_COMPAT if USING_COMPAT else ORCA)):
    for root, dirs, files in os.walk(base):
        for fn in files:
            present.add(fn.lower())
            path = os.path.join(root, fn)
            if base is not SRC:
                continue
            # normcase BOTH sides: commonpath normalises the separator and
            # .lower() does not, so a forward-slash GSOS_SRC used to filter
            # every candidate out and the gate passed over zero files.
            if (os.path.normcase(os.path.commonpath((SCAN_ROOT, path)))
                    != os.path.normcase(SCAN_ROOT)):
                continue
            low = fn.lower()
            if SCOPE == "toolbox":
                if low.endswith(TOOLBOX_SUFFIXES):
                    asm_files.append(path)
                continue
            if low.endswith((".lst", ".bak")) or ".seam" in low or "history" in low:
                continue
            try:
                sample = open(path, 'rb').read(65536)
            except OSError:
                continue
            if not sample or b'\0' in sample:
                continue
            text = sample.decode('mac_roman', errors='replace').replace('\r\n', '\n').replace('\r', '\n')
            if re.search(r"(?im)^\s*(?:include|mcopy)\s+", text) and \
               re.search(r"(?im)^\s*(?:[A-Za-z_~.@][^;\r\n]*\s+)?(?:proc|start|data|private)\b", text):
                asm_files.append(path)

inc_re = re.compile(r"\s*(?:INCLUDE|USE|APPEND|MCOPY)\s+['\"]?([^\s'\"]+)", re.I)

def includes_of(p):
    out = []
    for l in re.split(r'\r\n|\r|\n', open(p, 'rb').read().decode('latin-1')):
        m = inc_re.match(l)
        if m:
            b = m.group(1).replace(':', '/').split('/')[-1]
            if b:
                out.append(b)
    return out

self_contained = sorted(
    [f for f in asm_files
     if (lambda i: i and all(b.lower() in present for b in i))(includes_of(f))],
    key=lambda p: os.path.relpath(p, SRC).replace('\\', '/').lower())

def sha256_file(path):
    h = hashlib.sha256()
    with open(path, 'rb') as fp:
        for block in iter(lambda: fp.read(1024 * 1024), b''):
            h.update(block)
    return h.hexdigest()

def obsolete_marker(path):
    with open(path, 'rb') as fp:
        first = fp.readline().rstrip(b'\r\n').decode('mac_roman', errors='replace')
    return "no longer being used" in first.lower()

# LEAN, ORDERED -I (interfaces first).  NetBoot masters deliberately share
# console macros/equates and Logon fragments across sibling directories; the
# corpus inventory already treats those basenames as present, so the execution
# environment must expose the same source topology to the assembler.
orca_dirs = ([ORCA_COMPAT] if USING_COMPAT else
             [os.path.join(ORCA, "AInclude"), os.path.join(ORCA, "AppleUtil"),
              os.path.join(ORCA, "m2defs")])
ordered = orca_dirs + [os.path.join(SRC, "GS.OS", "Common"),
           os.path.join(SRC, "A.U.G", "Finder"),
           os.path.join(SRC, "GS.OS", "NetBoot", "Console"),
           os.path.join(SRC, "GS.OS", "NetBoot", "Logon"), SRC, GT]
macro_argument_flags = ([] if USING_COMPAT else
                        corpus_location.orca_utility_argument_flags(ORCA))
base_I = list(macro_argument_flags)
for d in ordered:
    if os.path.isdir(d):
        base_I += ["-I", d]

ok = 0
fail = 0
excluded = 0
external_total = 0
unsafe_warning_files = 0
unsafe_diagnostic_files = 0
errs = Counter()
samples = []
records = []
with tempfile.TemporaryDirectory(prefix="rosetta-gsos-corpus-") as tmp:
  for ordinal, f in enumerate(self_contained):
    rel = os.path.relpath(f, SRC).replace('\\', '/')
    record = {"path": rel, "sha256": sha256_file(f)}
    if obsolete_marker(f):
        excluded += 1
        record.update(status="excluded", reason="source marks itself obsolete")
        records.append(record)
        continue
    out = os.path.join(tmp, "%04d.omf" % ordinal)
    cmd = [ASM, f, "-o", out] + base_I + corpus_location.makefile_defines(f) + ["-I", os.path.dirname(f)]
    try:
        r = subprocess.run(cmd, capture_output=True, text=True, timeout=30,
                           encoding='utf-8', errors='replace')
        combined = r.stderr + "\n" + r.stdout
    except subprocess.TimeoutExpired as exc:
        fail += 1
        key = "timeout"
        errs[key] += 1
        record.update(status="failed", returncode=None, reason=key,
                      diagnostics=(exc.stderr or "")[-4000:])
        records.append(record)
        continue
    unsafe_lines = [line.strip() for line in combined.splitlines()
                    if re.search(r"(?i)(unresolved expression|\bMULTIDEF\b|layout did not reach a fixpoint)", line)]
    if unsafe_lines:
        unsafe_diagnostic_files += 1
    if r.returncode == 0 and (not unsafe_lines or not args.fail_on_unsafe_warnings):
        ok += 1
        record.update(status="passed", returncode=0,
                      output_sha256=sha256_file(out) if os.path.exists(out) else None,
                      unsafe_diagnostics=unsafe_lines[:50])
        ref_name = oracle_reference_name(rel) if oracle_index else None
        if ref_name and os.path.exists(out):
            offsets = differing_offsets(out, os.path.join(oracle_dir, ref_name))
            external_total += len(offsets)
            print(format_external(ref_name, offsets))
    else:
        fail += 1
        if r.returncode == 0:
            unsafe_warning_files += 1
            primary = "unsafe assembler diagnostics: " + unsafe_lines[0]
            key = re.sub(r"^[A-Za-z]:\\[^:]+:\d+(?::\d+)?:\s*", "", primary)[:100]
            errs[key] += 1
            record.update(status="failed", returncode=0, reason=key,
                          diagnostics="\n".join(unsafe_lines[:50]),
                          output_sha256=sha256_file(out) if os.path.exists(out) else None)
            if len(samples) < 15:
                samples.append((rel, key))
            records.append(record)
            continue
        diagnostic_lines = []
        for line in combined.splitlines():
            low = line.lower()
            if ('strict-emit:' in low or re.search(r'\berror(?: at|:)', low)) and \
               'error(s)' not in low:
                diagnostic_lines.append(line.strip())
        # Ledger ASM-43.  asmiigs prints pass-1 diagnostics before it can
        # know whether they survive the layout settle, and says so
        # afterwards.  Taking diagnostic_lines[0] regardless made this
        # report name a SUPERSEDED error as the failure reason:
        # MliSrc.aii was filed under a 65C02/PEA complaint at line 8118
        # that the final layout never assembles, while its real failure
        # -- a backwards ORG -- sat 5,900 lines earlier and unmentioned.
        # When that note appears, prefer the LAST diagnostic: it is the
        # one the final layout produced.
        superseded = "measured on the provisional pass-1 layout" in combined
        if diagnostic_lines:
            primary = diagnostic_lines[-1] if superseded else diagnostic_lines[0]
        else:
            primary = "nonzero exit without located diagnostic"
        key = re.sub(r"^(?:[A-Za-z]:\\[^:]+|[^:]+):\d+(?::\d+)?:\s*", "", primary)
        key = re.sub(r"['\"][^'\"]*['\"]", "'X'", key)[:100]
        errs[key] += 1
        record.update(status="failed", returncode=r.returncode, reason=key,
                      diagnostics="\n".join(diagnostic_lines[:50]))
        if len(samples) < 15:
            samples.append((rel, key))
    records.append(record)

print("=== asmiigs vs the self-contained GS/OS asm corpus ===")
print("self-contained files: %d" % len(self_contained))
print("  excluded obsolete:       %d" % excluded)
print("  assembled (accepted):   %d" % ok)
print("  failed:                 %d" % fail)
print("  unsafe-diagnostic files:%d" % unsafe_diagnostic_files)
if args.fail_on_unsafe_warnings:
    print("    failed by strict mode: %d" % unsafe_warning_files)
print("\n=== distinct failure reasons (the asmiigs hardening worklist) ===")
for k, n in errs.most_common(25):
    print("   %3d  %s" % (n, k))
print("\n=== sample failures ===")
for rel, key in samples:
    print("   %-44s %s" % (rel[:44], key))

report = {
    "schema": "rosetta-gsos-corpus-v1",
    "scope": SCOPE,
    "fail_on_unsafe_warnings": args.fail_on_unsafe_warnings,
    "gsos_root": os.path.abspath(SRC),
    "orca_ainclude_root": os.path.abspath(ORCA),
    "assembler": os.path.abspath(ASM),
    "macro_argument_flags": macro_argument_flags,
    "counts": {"selected": len(self_contained), "excluded": excluded,
               "passed": ok, "failed": fail,
               "unsafe_diagnostic_files": unsafe_diagnostic_files,
               "unsafe_warning_failures": unsafe_warning_files},
    "files": records,
}
if args.json_out:
    parent = os.path.dirname(os.path.abspath(args.json_out))
    if parent:
        os.makedirs(parent, exist_ok=True)
    with open(args.json_out, 'w', encoding='utf-8', newline='\n') as fp:
        json.dump(report, fp, indent=2, sort_keys=True)
        fp.write('\n')

if len(self_contained) < args.min_selected:
    # A gate that selects nothing must not report success.  GSOS_SRC and
    # ORCA_AINCLUDE were both validated as directories above, so an empty
    # selection is a defect in this script or a wrong root -- never a pass.
    print("\nERROR: %d self-contained modules selected, expected at least %d."
          % (len(self_contained), args.min_selected))
    print("       %d candidate files were scanned under %s." % (len(asm_files), SCAN_ROOT))
    sys.exit(2)
# =============================================================================
# Ledger TST-10, second half.  This gate recorded a SHA-256 per file and NEVER
# COMPARED IT -- the audit called that out, and it is why the corpus counted as
# a *syntax* proof only: it established that asmiigs ACCEPTS 223 modules of
# untouched Apple source, and nothing about the bytes it emitted for them.
#
# With --baseline it now compares.  What that buys, stated precisely so the
# claim is not over-read: the baseline is Rosetta's OWN output, so this proves
# **byte-stability over time**, not byte-identity with Apple's assembler.  It is
# category (b) in CLAUDE.md's Trust Level section, the same category as
# `byte_diff_ad35driver` -- and category (b) is worth a great deal here, because
# an assembler change that silently moves a byte in 223 modules of real source
# is exactly the failure this repository keeps finding after the fact.
#
# --bless rewrites the baseline.  Blessing is a deliberate act: a diff means
# either a fix (bless it, and say in the commit which modules moved and why) or
# a regression (do not).
baseline_mismatch = 0
if args.baseline:
    fresh = {f["path"]: f.get("output_sha256")
             for f in records if f.get("status") == "passed"}
    if args.bless:
        parent = os.path.dirname(os.path.abspath(args.baseline))
        if parent:
            os.makedirs(parent, exist_ok=True)
        with open(args.baseline, 'w', encoding='utf-8', newline='\n') as fp:
            json.dump({"scope": SCOPE, "outputs": fresh}, fp,
                      indent=2, sort_keys=True)
            fp.write('\n')
        print("\nBLESSED %d output hashes into %s" % (len(fresh), args.baseline))
    elif not os.path.isfile(args.baseline):
        print("\nERROR: --baseline %s does not exist; run with --bless once."
              % args.baseline)
        sys.exit(2)
    else:
        with open(args.baseline, encoding='utf-8') as fp:
            base = json.load(fp)
        prev = base.get("outputs", {})
        moved  = sorted(p for p in set(prev) & set(fresh) if prev[p] != fresh[p])
        gone   = sorted(set(prev) - set(fresh))
        arrived = sorted(set(fresh) - set(prev))
        print("\n=== output-hash comparison against the blessed baseline ===")
        print("  compared:  %d" % len(set(prev) & set(fresh)))
        print("  identical: %d" % (len(set(prev) & set(fresh)) - len(moved)))
        print("  MOVED:     %d" % len(moved))
        for p in moved[:12]:
            print("     %s" % p)
            print("        was %s" % (prev[p] or "")[:16])
            print("        now %s" % (fresh[p] or "")[:16])
        if gone:
            print("  no longer passing (%d): %s" % (len(gone), gone[:6]))
        if arrived:
            print("  newly passing (%d): %s" % (len(arrived), arrived[:6]))
        # A module that STOPPED passing is already counted as a failure above.
        # A module that newly passes is good news and never fails this gate.
        #
        # Ledger ORCA-02.  `--max-absent` exists for the ORCA-absent gates: when
        # the corpus is assembled against `stdlib/orca-compat/`, the modules
        # whose includes ship only with the ORCA product cannot be SELECTED at
        # all, so they appear here as `gone` without anything being wrong.  They
        # are still bounded -- a count above the allowance fails -- because the
        # compatibility layer quietly covering less than it did is exactly the
        # regression these gates exist to catch.  A MOVED hash is never
        # tolerated in either mode: that is a change in emitted bytes.
        absent_ok = len(gone) <= args.max_absent
        if args.max_absent and gone:
            print("  (%d of an allowed %d absent -- modules this configuration "
                  "cannot select)" % (len(gone), args.max_absent))
        baseline_mismatch = len(moved) + (0 if absent_ok else len(gone))
        if baseline_mismatch:
            print("\n  A moved hash is a CHANGE IN EMITTED BYTES for untouched")
            print("  Apple source.  Either it is a fix -- re-bless and say which")
            print("  modules moved and why -- or it is a regression.")

external_over = oracle_dir and external_total > args.external_budget
if external_over:
    print("\nERROR: %d external-oracle bytes differ, budget %d."
          % (external_total, args.external_budget))
if fail > args.max_failures or baseline_mismatch or external_over:
    sys.exit(1)
sys.exit(0)
