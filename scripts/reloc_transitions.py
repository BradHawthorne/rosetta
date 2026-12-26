"""Per-SITE relocation transitions, not per-type counts.

Three attempts at DSM-32 have been reverted, each judged on aggregate counts
($F5 total, $F6 total).  Counts cannot say WHICH references changed, and the
hypothesis they suggested -- that ENTRY converts same-segment references to
interseg -- was checked and disproved.

So: match relocations by their patch site (segment, offset) between the original
object and the reassembled one, and classify every site.

Sites are read through `omf_sites.py` (ledger TST-15), so a site carried by
a `$F7` SUPER page list is seen on both sides.  Each site is named by its
signature -- kind (I intersegment, R same-segment), size, shift, and `*` when
the record is SUPER-packed:

  I3->I3     kept as a cross-segment reference
  I3*->I3    kept; the original packed it into SUPER and the reassembly did
             not (the emitted segment fell below asmiigs's packing threshold)
  I3->R3     became intra-segment            <-- a WRONG reference (DSM-77)
  I3->gone   the reference was not regenerated
  new->R3    a site the original did not relocate at all

    python scripts/reloc_transitions.py <asmiigs> <deasmiigs> <dumpiigs> <module.asm> <scratch-dir>
"""
from __future__ import annotations

import collections
import os
import re
import subprocess
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import corpus_location
import omf_sites

# $EB/$EC/$ED/$EE/$F3 are EXPRession records -- an unresolved reference the
# linker must evaluate.  Tracked so that "the relocation vanished" can be told
# apart from "it became an unresolved external", which are different defects
# with different fixes.
EXPR = re.compile(r"\$(EB|EC|ED|EE|F3) ")


def sites(dumpiigs, path):
    """{(segment, offset): signature string}, plus the EXPR record count."""
    text = omf_sites.dump_text(dumpiigs, path)
    out = {k: omf_sites.sig_str(v) for k, v in omf_sites.parse_sites(text).items()}
    out[("EXPR_COUNT", 0)] = len(EXPR.findall(text))
    return out


def main() -> int:
    asmiigs, deasmiigs, dumpiigs, mod, td = sys.argv[1:6]
    SRC, ORCA = corpus_location.find_corpus(), corpus_location.find_orca()
    if not (SRC and ORCA):
        print(corpus_location.missing_message())
        return 77
    inc = []
    for d in [os.path.join(ORCA, "AInclude"), os.path.join(ORCA, "AppleUtil"),
              os.path.join(ORCA, "m2defs"), os.path.join(SRC, "GS.OS", "Common"),
              os.path.join(SRC, "A.U.G", "Finder"), SRC,
              os.path.join(SRC, "GSToolbox"), os.path.dirname(mod)]:
        if os.path.isdir(d):
            inc += ["-I", d]
    os.makedirs(td, exist_ok=True)
    omf = os.path.join(td, "a.omf")
    s = os.path.join(td, "a.s")
    rt = os.path.join(td, "a.rt.omf")
    for cmd in ([asmiigs, mod, "-o", omf] + inc,
                [deasmiigs, omf, "-o", s],
                [asmiigs, s, "-o", rt]):
        subprocess.run(cmd, capture_output=True, text=True, timeout=300,
                       errors="replace")
    a, b = sites(dumpiigs, omf), sites(dumpiigs, rt)
    ea, eb = a.pop(("EXPR_COUNT", 0), 0), b.pop(("EXPR_COUNT", 0), 0)
    trans = collections.Counter()
    examples = collections.defaultdict(list)
    for k, t in a.items():
        u = b.get(k)
        key = "%s->%s" % (t, u if u else "gone")
        trans[key] += 1
        if len(examples[key]) < 5:
            examples[key].append("seg%d+%04X" % k)
    for k, u in b.items():
        if k not in a:
            trans["new->%s" % u] += 1
            if len(examples["new->%s" % u]) < 5:
                examples["new->%s" % u].append("seg%d+%04X" % k)
    print("%s: %d original relocation sites, %d reassembled  (EXPR records %d -> %d)"
          % (os.path.basename(mod), len(a), len(b), ea, eb))
    for k, c in trans.most_common():
        print("  %-12s %5d   %s" % (k, c, ", ".join(examples[k])))
    return 0


if __name__ == "__main__":
    sys.exit(main())
