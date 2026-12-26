#!/usr/bin/env python3
"""Round-trip fidelity measured on the LINKED image -- what actually runs.

Every other round-trip number in this tree compares the object's code bytes
before linking.  That is silent about relocations: an operand that was
relocatable and comes back fixed gives byte-identical code and an image that
loads at the wrong address (ledger DSM-32).  `mm` is the demonstration -- its
unlinked code is byte-identical and **340 bytes of its linked image differ**.

So: assemble, link.  Decompile, reassemble, link.  Compare the linked code.
This subsumes both axes, because the linker is what turns relocations into
addresses, and it is the closest thing available to "does the program still do
the same thing".

Exits 77 (Skipped) without the licensed trees, like the other corpus gates.
"""
from __future__ import annotations

import argparse
import collections
import os
import subprocess
import sys
import tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from corpus_roundtrip import segment_code  # noqa: E402


def link(linkiigs, obj, out):
    r = subprocess.run([linkiigs, obj, "-o", out], capture_output=True,
                       text=True, timeout=300, errors="replace")
    return r.returncode == 0 and os.path.exists(out)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--deasmiigs", required=True)
    ap.add_argument("--linkiigs", required=True)
    ap.add_argument("--min-identical", type=int, default=0,
                    help="ratchet: fail if fewer linked images match than this")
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
    inc = corpus_location.orca_utility_argument_flags(ORCA)
    for d in ordered:
        if os.path.isdir(d):
            inc += ["-I", d]

    mods = sorted(os.path.join(r, f) for r, _, fs in os.walk(GT) for f in fs
                  if f.lower().endswith(".asm"))

    kinds = collections.Counter()
    named = collections.defaultdict(list)
    worst = []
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
            if subprocess.run([args.asmiigs, m, "-o", omf] + inc +
                              ["-I", os.path.dirname(m)], capture_output=True,
                              text=True, timeout=300,
                              errors="replace").returncode != 0:
                continue
            s = os.path.join(td, name + ".s")
            rt = os.path.join(td, name + ".rt.omf")
            d = subprocess.run([args.deasmiigs, omf, "-o", s], capture_output=True,
                               text=True, timeout=180, errors="replace")
            # Honour the exit code.  Checking only that the file exists meant a
            # decompile deasmiigs had already REFUSED -- it names an undefined
            # symbol and exits 1 -- was reassembled and linked anyway, and the
            # resulting link failure was reported as its own category. It is not:
            # it is the refusal, one step downstream, wearing a misleading name.
            if d.returncode != 0 or not os.path.exists(s):
                kinds["DEASM_REFUSED"] += 1
                named["DEASM_REFUSED"].append(name)
                continue
            if subprocess.run([args.asmiigs, s, "-o", rt], capture_output=True,
                              text=True, timeout=300,
                              errors="replace").returncode != 0:
                kinds["REASM_FAIL"] += 1
                named["REASM_FAIL"].append(name)
                continue

            l1 = os.path.join(td, name + ".a.link")
            l2 = os.path.join(td, name + ".b.link")
            ok1, ok2 = link(args.linkiigs, omf, l1), link(args.linkiigs, rt, l2)
            if not ok1:
                kinds["ORIGINAL_WONT_LINK"] += 1
                named["ORIGINAL_WONT_LINK"].append(name)
                continue
            if not ok2:
                kinds["DECOMPILED_WONT_LINK"] += 1
                named["DECOMPILED_WONT_LINK"].append(name)
                continue
            a, b = segment_code(l1), segment_code(l2)
            if not a or not b:
                kinds["UNREADABLE"] += 1
                named["UNREADABLE"].append(name)
                continue
            ca = b"".join(d for _, d in a)
            cb = b"".join(d for _, d in b)
            if len(ca) != len(cb):
                kinds["LINKED_SIZE_DIFFERS"] += 1
                worst.append((abs(len(ca) - len(cb)), name, "size"))
            elif ca == cb:
                kinds["LINKED_IDENTICAL"] += 1
            else:
                n = sum(1 for x, y in zip(ca, cb) if x != y)
                kinds["LINKED_BYTES_DIFFER"] += 1
                # Split the cause.  If the UNLINKED code is byte-identical, the
                # difference is entirely relocation -- ledger DSM-32, closed as a
                # design limit -- and not a code defect at all.  `VD` and
                # `listmgr` are both that shape (0 and 2 unlinked bytes against
                # 455 and 427 linked), and knowing how general it is decides
                # whether the remaining gap is one deferred issue or many.
                oa = segment_code(omf)
                ob = segment_code(rt)
                ua = b"".join(d for _, d in oa) if oa else b""
                ub = b"".join(d for _, d in ob) if ob else b""
                undiff = (sum(1 for x, y in zip(ua, ub) if x != y)
                          + abs(len(ua) - len(ub)))
                kinds["  ...of those, code identical" if undiff == 0
                      else "  ...of those, code differs too"] += 1
                worst.append((n, name, "%d of %d bytes (unlinked diff %d)"
                                       % (n, len(ca), undiff)))

    worst.sort(reverse=True)
    # The "...of those, code identical/differs too" entries are a SPLIT of
    # LINKED_BYTES_DIFFER, not modules of their own; summing them inflated the
    # module count and made a real bucket shift look like a module vanishing.
    total = sum(v for k, v in kinds.items() if not k.startswith("  ..."))
    print("round trip measured on the LINKED image (%d modules)" % total)
    for k, c in kinds.most_common():
        print("  %-22s %4d" % (k, c))
    for k in ("DECOMPILED_WONT_LINK", "REASM_FAIL"):
        if named[k]:
            print("  %s: %s" % (k, ", ".join(named[k][:10])))
    print("  worst:")
    for n, name, what in worst[:10]:
        print("    %-22s %s" % (name, what))

    ident = kinds["LINKED_IDENTICAL"]
    if args.min_identical and ident < args.min_identical:
        print("FAIL: %d linked images identical, ratchet is %d"
              % (ident, args.min_identical))
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
