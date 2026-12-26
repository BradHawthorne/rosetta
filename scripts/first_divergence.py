"""Locate and classify the FIRST divergence in every corpus module that differs.

The round trip can only say "this module differs".  That was enough to find two
boundary defects only because I opened `shifts` and `mm` by hand.  This does
that for all of them: assemble, decompile, reassemble, find the first byte where
the segment data disagrees, and report the address with deasmiigs's own emitted
line there so the cause is visible rather than inferred.

A first attempt used the assembler's -l listing as a ground-truth boundary set.
It did not validate -- mapping listing addresses onto the concatenated image
matched 3 instructions and mis-placed 670 -- so it is not used.  This needs no
address mapping at all: both objects are produced by the same assembler from the
same segment structure, so segment N of one lines up with segment N of the other
by construction.
"""
from __future__ import annotations

import io
import os
import re
import subprocess
import sys
import tempfile
import collections

# Import the sibling helper by location, not by a checkout path.
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from corpus_roundtrip import segment_code  # noqa: E402

OUT_RE = re.compile(r"^([0-9A-F]{6})\s\s(.*)$")


def main() -> int:
    asmiigs, deasmiigs = sys.argv[1], sys.argv[2]
    SRC, ORCA = os.environ["GSOS_SRC"], os.environ["ORCA_AINCLUDE"]
    GT = os.path.join(SRC, "GSToolbox")
    ordered = [os.path.join(ORCA, "AInclude"), os.path.join(ORCA, "AppleUtil"),
               os.path.join(ORCA, "m2defs"), os.path.join(SRC, "GS.OS", "Common"),
               os.path.join(SRC, "A.U.G", "Finder"),
               os.path.join(SRC, "GS.OS", "NetBoot", "Console"),
               os.path.join(SRC, "GS.OS", "NetBoot", "Logon"), SRC, GT]
    inc = []
    for d in ordered:
        if os.path.isdir(d):
            inc += ["-I", d]

    mods = sorted(os.path.join(r, f) for r, _, fs in os.walk(GT) for f in fs
                  if f.lower().endswith(".asm"))
    kinds = collections.Counter()
    samples = collections.defaultdict(list)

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
            if subprocess.run([asmiigs, m, "-o", omf] + inc + ["-I", os.path.dirname(m)],
                              capture_output=True, text=True, timeout=300,
                              errors="replace").returncode != 0:
                continue
            # Two decompiles on purpose.  `-a` prepends an address column, which
            # is a LISTING and not assemblable source -- feeding it back scored
            # 139 modules as REASM_FAIL on the first run of this script, and the
            # pre-fix binary behaves the same way, so it is the flag's nature and
            # not a regression.  The round trip uses the plain output; the
            # addressed one is only read to find what sits at an address.
            s = os.path.join(td, name + ".s")
            sa = os.path.join(td, name + ".a.s")
            rt = os.path.join(td, name + ".rt.omf")
            d = subprocess.run([deasmiigs, omf, "-o", s], capture_output=True,
                               text=True, timeout=180, errors="replace")
            # Ledger TST-16.  Honour the exit code: a decompile deasmiigs REFUSED
            # (it names a symbol it never defined) still writes a file, and
            # classifying it attributes the refusal to whichever byte happens to
            # differ first.  `WindMgr/NewCalls.asm` was listed under
            # `opcode_byte_differs` while deasmiigs was saying `data_0007D1` has no
            # definition.  Third harness with this defect; corpus_roundtrip.py, the
            # registered gate, always had it right.
            if d.returncode != 0:
                kinds["DEASM_REFUSED"] += 1
                continue
            subprocess.run([deasmiigs, omf, "-a", "-o", sa], capture_output=True,
                           text=True, timeout=180, errors="replace")
            if not os.path.exists(s):
                continue
            if subprocess.run([asmiigs, s, "-o", rt], capture_output=True, text=True,
                              timeout=300, errors="replace").returncode != 0:
                kinds["REASM_FAIL"] += 1
                continue
            a, b = segment_code(omf), segment_code(rt)
            # Ledger DSM-47.  This bucket was called UNREADABLE, but its
            # condition is `len(a) != len(b)` -- a different SEGMENT COUNT, not
            # an object that failed to parse.  Probing for genuinely unparseable
            # objects finds zero, and the name hid two modules that were losing a
            # segment (DummyDrag, Equates).
            if not a or not b or len(a) != len(b):
                kinds["SEGMENT_COUNT_DIFFERS"] += 1
                continue

            # first differing byte, in concatenated-image coordinates
            acc, hit = 0, None
            for (n1, d1), (_n2, d2) in zip(a, b):
                if d1 != d2 or len(d1) != len(d2):
                    for i in range(min(len(d1), len(d2))):
                        if d1[i] != d2[i]:
                            hit = (n1, acc + i, d1, d2, i)
                            break
                    if hit is None:
                        hit = (n1, acc + min(len(d1), len(d2)), d1, d2,
                               min(len(d1), len(d2)))
                    break
                acc += len(d1)
            if hit is None:
                kinds["IDENTICAL"] += 1
                continue

            segname, flat, d1, d2, i = hit
            # what deasmiigs emitted at that address
            # The ENCLOSING line, not an exact address match.  Demanding an
            # exact match put 46 modules in a "no line here" bucket and invited
            # the conclusion that they were boundary errors.  A differing byte
            # with no line of its own is a byte INSIDE an emitted instruction --
            # which makes it an OPERAND, not a boundary.  Data cannot be the
            # cause either way: a DB run reassembles to the same bytes.
            line, best = "", -1
            for ln in io.open(sa, encoding="latin-1", errors="replace"):
                mm2 = OUT_RE.match(ln)
                if not mm2:
                    continue
                a2 = int(mm2.group(1), 16)
                if a2 <= flat and a2 > best:
                    best, line = a2, ln.rstrip()[:78]
                if a2 > flat:
                    break
            off_in = flat - best if best >= 0 else -1

            body = re.sub(r";.*$", "", line[8:] if len(line) > 8 else "")
            operand = body[12:]
            has_sym = bool(re.search(r"[A-Za-z_~][A-Za-z0-9_~.]{2,}", operand))
            if not line:
                kind = "no_enclosing_line"
            elif re.search(r"\\b(DB|DW|DS|ASC)\\b", body):
                kind = "in_data_directive"
            elif off_in == 0:
                kind = "opcode_byte_differs"
            elif has_sym:
                kind = "operand_is_a_symbol"
            else:
                kind = "operand_literal_differs"
            kinds[kind] += 1
            if len(samples[kind]) < 6:
                samples[kind].append("%s@%06X +%d  %s"
                                     % (name, flat, off_in, line.strip()[:44]))

    print("first divergence in every module that round-trips differently")
    for k, c in kinds.most_common():
        print("  %-24s %4d" % (k, c))
    print()
    for k in samples:
        print("  %s:" % k)
        for x in samples[k]:
            print("      " + x)
    return 0


if __name__ == "__main__":
    sys.exit(main())
