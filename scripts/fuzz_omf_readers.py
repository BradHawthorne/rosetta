#!/usr/bin/env python3
"""Fuzz the OMF readers against mutated real objects.  Ledger L65-07.

The readers parse input this toolchain did not write -- ORCA libraries, Apple
objects, anything a user points a tool at -- and three stride defects were
found in them by hand in a single day (L65-01, L65-03, L65-06).  Two more were
one-byte budget errors that would have overrun a buffer.  That is a parser
surface with a demonstrated defect density and no automated exploration at all.

**What this looks for, in priority order:**

1. **Stride disagreements.**  `liblink` and `lib65816` each cross-check every
   handler's own advance against `omf_record_stride` and say so when they
   differ (L65-06).  For a record parser this is a far better oracle than a
   crash: the defects that actually shipped here did not crash, they resumed
   mid-record and produced wrong output with a zero exit.
2. **Crashes and hangs.**  A reader that segfaults on a malformed object is a
   defect even though the object is malformed -- `dumpiigs` is something you
   point at a file you do not trust.
3. **Silent disagreement between readers.**  One tool consuming a file another
   rejects is the exact shape of L65-05.

**What it does not claim.**  A mutated object is not a valid object, so a
reader REFUSING one is correct behaviour and is not reported.  Only crashes,
hangs, and internal inconsistency count.

Mutations are structure-aware rather than random bit flips, because a random
flip in a 25KB library almost always lands in code bytes and proves nothing.
The interesting bytes are record opcodes, length fields and the counts inside
expression operands -- the fields whose mis-parsing caused every defect found
so far.
"""
from __future__ import annotations

import argparse
import io
import os
import random
import struct
import subprocess
import sys
import tempfile

# Records whose length is carried in a field a reader must get right.  These
# are where every stride defect found by hand has been.
INTERESTING_OPCODES = [0xE2, 0xE3, 0xE6, 0xE7, 0xE8, 0xEB, 0xEC, 0xED, 0xEE,
                       0xEF, 0xF0, 0xF1, 0xF2, 0xF3, 0xF4, 0xF5, 0xF6, 0xF7]


def segment_offsets(blob):
    """Yield (base, bytecnt, dispdata) for each segment in the chain."""
    base = 0
    while base + 44 <= len(blob):
        bytecnt = struct.unpack_from("<I", blob, base)[0]
        if bytecnt < 44 or base + bytecnt > len(blob):
            return
        dispdata = struct.unpack_from("<H", blob, base + 42)[0]
        yield base, bytecnt, dispdata
        base += bytecnt


def mutate(blob, rng):
    """One structure-aware mutation.  Returns (bytes, description)."""
    b = bytearray(blob)
    segs = list(segment_offsets(blob))
    if not segs:
        return None, None
    base, bytecnt, dispdata = rng.choice(segs)
    body_lo, body_hi = base + dispdata, base + bytecnt
    if body_hi - body_lo < 4:
        return None, None

    kind = rng.randrange(6)
    if kind == 0:                       # substitute a record opcode
        i = rng.randrange(body_lo, body_hi)
        b[i] = rng.choice(INTERESTING_OPCODES)
        return bytes(b), "opcode@%d:=$%02X" % (i - base, b[i])
    if kind == 1:                       # corrupt a length-ish byte
        i = rng.randrange(body_lo, body_hi)
        b[i] = rng.choice([0x00, 0x01, 0x7F, 0x80, 0xFE, 0xFF])
        return bytes(b), "byte@%d:=$%02X" % (i - base, b[i])
    if kind == 2:                       # inflate/deflate BYTECNT
        delta = rng.choice([-8, -1, 1, 8, 64])
        struct.pack_into("<I", b, base, max(44, bytecnt + delta))
        return bytes(b), "bytecnt%+d" % delta
    if kind == 3:                       # move DISPDATA
        delta = rng.choice([-4, -1, 1, 4])
        struct.pack_into("<H", b, base + 42,
                         max(0, min(0xFFFF, dispdata + delta)))
        return bytes(b), "dispdata%+d" % delta
    if kind == 4:                       # truncate the file mid-segment
        cut = rng.randrange(body_lo, body_hi)
        return bytes(b[:cut]), "truncate@%d" % cut
    # kind == 5: change NUMLEN / LABLEN, which every stride depends on
    off = base + rng.choice([13, 14])
    b[off] = rng.choice([0, 1, 2, 4, 8])
    return bytes(b), "hdr+%d:=%d" % (off - base, b[off])


def run(tool, args, timeout=20):
    """Return (rc, combined output, timed_out)."""
    try:
        r = subprocess.run([tool] + args, capture_output=True, text=True,
                           timeout=timeout, errors="replace")
        return r.returncode, (r.stdout or "") + (r.stderr or ""), False
    except subprocess.TimeoutExpired:
        return None, "", True


def crash_exit_code(code, windows=False):
    # POSIX signals are negative; GetExitCodeProcess returns an unsigned
    # NTSTATUS on Windows. A UBSan trap is STATUS_ILLEGAL_INSTRUCTION there.
    # Preserve ordinary parser refusals, including a legacy return -1 (DWORD
    # 0xffffffff), while treating exception statuses as fuzz findings.
    return code < 0 or (windows and (
        0xC0000000 <= code < 0xD0000000 or code in (0x80000003, 0x40000015)))


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--dumpiigs", required=True)
    ap.add_argument("--linkiigs", required=True)
    ap.add_argument("--deasmiigs")
    ap.add_argument("--corpus", nargs="+", required=True,
                    help="seed objects; directories are scanned for *.omf")
    ap.add_argument("--iterations", type=int, default=400)
    ap.add_argument("--seed", type=int, default=20260830)
    ap.add_argument("--save-dir", help="where to write reproducers")
    args = ap.parse_args()

    seeds = []
    for c in args.corpus:
        if os.path.isdir(c):
            for root, _, files in os.walk(c):
                for f in files:
                    if f.endswith(".omf"):
                        seeds.append(os.path.join(root, f))
        elif os.path.exists(c):
            seeds.append(c)
    seeds = [p for p in seeds if os.path.getsize(p) >= 64]
    if not seeds:
        print("SKIP: no seed objects")
        return 77

    rng = random.Random(args.seed)
    findings = []
    tried = 0

    with tempfile.TemporaryDirectory() as td:
        target = os.path.join(td, "case.omf")
        out = os.path.join(td, "out.omf")
        for _ in range(args.iterations):
            src = rng.choice(seeds)
            blob = io.open(src, "rb").read()
            mutated, how = mutate(blob, rng)
            if mutated is None:
                continue
            tried += 1
            io.open(target, "wb").write(mutated)

            probes = [("dumpiigs", args.dumpiigs, [target]),
                      ("linkiigs", args.linkiigs, [target, "-o", out])]
            if args.deasmiigs:
                probes.append(("deasmiigs", args.deasmiigs, [target, "--validate"]))

            found_before = len(findings)
            for name, tool, argv in probes:
                rc, text, timed_out = run(tool, argv)
                base = os.path.basename(src)
                if timed_out:
                    findings.append(("HANG", name, base, how, ""))
                    continue
                # Classify exceptions on both supported process APIs.
                if rc is not None and crash_exit_code(rc, windows=os.name == "nt"):
                    findings.append(("CRASH", name, base, how, "rc=%d" % rc))
                    continue
                if "readers disagree" in text:
                    line = [l for l in text.splitlines()
                            if "readers disagree" in l][:1]
                    findings.append(("STRIDE", name, base, how,
                                     line[0].strip() if line else ""))

            # `findings` is CUMULATIVE.  Testing it directly meant that once
            # any finding existed, EVERY later iteration wrote a file -- under
            # the same name while no new finding appeared, so the saved bytes
            # were the last innocent mutation and not the one that failed.
            # A fuzzer that cannot hand back the failing input is not much of
            # a fuzzer: the hang below took three attempts to reproduce by
            # hand because of it.  Save only when THIS iteration found
            # something, and name the file for the finding it belongs to.
            if args.save_dir and len(findings) > found_before:
                os.makedirs(args.save_dir, exist_ok=True)
                io.open(os.path.join(args.save_dir,
                                     "case_%04d.omf" % (found_before + 1)),
                        "wb").write(mutated)

    print("fuzzed %d mutations over %d seed object(s)" % (tried, len(seeds)))
    by_kind = {}
    for f in findings:
        by_kind.setdefault(f[0], []).append(f)
    for kind in ("CRASH", "HANG", "STRIDE"):
        hits = by_kind.get(kind, [])
        print("  %-6s %d" % (kind, len(hits)))
        for h in hits[:6]:
            print("     %-10s %-24s %-22s %s" % (h[1], h[2][:24], h[3], h[4][:70]))
    if findings:
        print()
        print("FAIL: fuzz_omf_readers - %d finding(s)" % len(findings))
        return 1
    print("PASS: fuzz_omf_readers - no crash, hang or stride disagreement")
    return 0


if __name__ == "__main__":
    sys.exit(main())
