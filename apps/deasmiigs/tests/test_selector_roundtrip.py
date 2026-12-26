#!/usr/bin/env python3
"""Immediate selector shift=-8 must round-trip. Ledger DSM-33 / ASM-SELECT.

ASM-SELECT established that `#>` shifts eight bits on a relocatable immediate
(`lda #>Label` -> cRELOC/cINTERSEG size=2 shift=-8). asmiigs stores
(target>>8) in the field and the full target in the record value.

Before recovery, deasmiigs either emitted those sites as `DB` (DSM-70 cleared
is_code after an 8-bit instr_starts scan that never applied XCE, so REP left
emulation widths unchanged) or as bare literals, losing the shift=-8 records.

Asserted on the RECORDS: the reassembled cRELOC/cINTERSEG set equals the
original, shift included; code bytes of SEGA are unchanged.

Negative control: bare `LDA #tgt` must stay shift=0 so a coincidental
shift=-8 from `#` cannot fake this gate.
"""
from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
import tempfile

SRC = """         MACHINE 65816
m1lbl    RTL
SEGA     PROC
         CLC
         XCE
         REP  #$30
         LONGA ON
         LONGI ON
         LDA  #>tgt
         LDX  #<tgt
         LDA  #^tgt
         LDA  #tgt
         LDA  #>far
         LDA  #<far
         RTL
tgt      DB   $AA,$BB,$CC
         ENDP
SEGB     PROC
         ENTRY far
far      DB   4,5
         RTL
         ENDP
"""

RELOC_RE = re.compile(
    r"cRELOC\s+size=(\d+)\s+shift=(-?\d+)\s+off=\$([0-9A-Fa-f]+)\s+val=\$([0-9A-Fa-f]+)"
)
INTER_RE = re.compile(
    r"cINTERSEG\s+size=(\d+)\s+shift=(-?\d+)\s+off=\$([0-9A-Fa-f]+)\s+seg=(\d+)\s+segoff=\$([0-9A-Fa-f]+)"
)
SEG_RE = re.compile(r'^  segment (\d+) .*name="([^"]*)"')


def run(cmd):
    return subprocess.run(
        cmd, capture_output=True, text=True, timeout=180, errors="replace"
    )


def records(dumpiigs, path, segname):
    relocs, inters, cur = [], [], None
    for line in run([dumpiigs, path]).stdout.splitlines():
        m = SEG_RE.match(line)
        if m:
            cur = m.group(2)
            continue
        if cur != segname:
            continue
        m = RELOC_RE.search(line)
        if m:
            relocs.append(
                (
                    int(m.group(1)),
                    int(m.group(2)),
                    int(m.group(3), 16),
                    int(m.group(4), 16),
                )
            )
        m = INTER_RE.search(line)
        if m:
            inters.append(
                (
                    int(m.group(1)),
                    int(m.group(2)),
                    int(m.group(3), 16),
                    int(m.group(4)),
                    int(m.group(5), 16),
                )
            )
    return sorted(relocs), sorted(inters)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--deasmiigs", required=True)
    ap.add_argument("--dumpiigs", required=True)
    args = ap.parse_args()

    sys.path.insert(
        0,
        os.path.join(
            os.path.dirname(os.path.abspath(__file__)), "..", "..", "..", "scripts"
        ),
    )
    from corpus_roundtrip import segment_code  # noqa: E402

    fails = []
    with tempfile.TemporaryDirectory() as td:
        s = os.path.join(td, "sel.s")
        omf = os.path.join(td, "sel.omf")
        out = os.path.join(td, "back.s")
        rt = os.path.join(td, "back.omf")
        with open(s, "w", newline="\n") as fh:
            fh.write(SRC)
        r = run([args.asmiigs, s, "-o", omf])
        if r.returncode != 0:
            print("FAIL: fixture did not assemble\n" + r.stdout + r.stderr)
            return 1
        rel_a, int_a = records(args.dumpiigs, omf, "SEGA")
        sel_r = [x for x in rel_a if x[1] == -8]
        sel_i = [x for x in int_a if x[1] == -8]
        if len(sel_r) != 1 or len(sel_i) != 1:
            print(
                "FAIL: fixture should produce one local and one interseg "
                "shift=-8 record in SEGA, got relocs=%r inters=%r"
                % (rel_a, int_a)
            )
            return 1
        if not any(x[1] == -16 for x in rel_a):
            print("FAIL: fixture lost its shift=-16 companion (got %r)" % (rel_a,))
            return 1

        r = run([args.deasmiigs, omf, "-o", out, "--clean"])
        if r.returncode != 0:
            print("FAIL: deasmiigs refused the fixture\n" + r.stdout + r.stderr)
            return 1
        src_back = open(out, encoding="utf-8", errors="replace").read()
        if "#>" not in src_back and "#>&SEGREF" not in src_back:
            fails.append(
                "emitted source has no #> selector spelling; deasmiigs did not "
                "recover shift=-8 immediates\n---- emitted ----\n%s" % src_back
            )

        r = run([args.asmiigs, out, "-o", rt])
        if r.returncode != 0:
            print(
                "FAIL: emitted source did not reassemble\n"
                + r.stdout
                + r.stderr
                + "\n---- emitted ----\n"
                + src_back
            )
            return 1
        rel_b, int_b = records(args.dumpiigs, rt, "SEGA")
        if rel_b != rel_a:
            fails.append(
                "cRELOC records changed across the round trip (DSM-33: a "
                "shift=-8 high-byte immediate must come back as shift=-8)\n"
                "    original    %r\n    reassembled %r" % (rel_a, rel_b)
            )
        if int_b != int_a:
            fails.append(
                "cINTERSEG records changed across the round trip (DSM-33: "
                "`#>&SEGREF` must carry shift=-8 foreign high-byte immediates)\n"
                "    original    %r\n    reassembled %r" % (int_a, int_b)
            )
        ca = segment_code(omf)
        cb = segment_code(rt)
        sa = next((d for n, d in ca if n == "SEGA"), None) if ca else None
        sb = next((d for n, d in cb if n == "SEGA"), None) if cb else None
        if sa is None or sb is None:
            fails.append("SEGA not found in one of the objects")
        elif sa != sb:
            fails.append(
                "SEGA's code bytes changed\n    original    %s\n    reassembled %s"
                % (sa.hex(), sb.hex())
            )

    # Negative control: bare #Label must stay shift=0.
    with tempfile.TemporaryDirectory() as td:
        s = os.path.join(td, "neg.s")
        omf = os.path.join(td, "neg.omf")
        with open(s, "w", newline="\n") as fh:
            fh.write(
                "         MACHINE 65816\n"
                "SEGA     PROC\n"
                "         CLC\n"
                "         XCE\n"
                "         REP  #$30\n"
                "         LONGA ON\n"
                "         LDA  #tgt\n"
                "         RTL\n"
                "tgt      DB   1\n"
                "         ENDP\n"
            )
        r = run([args.asmiigs, s, "-o", omf])
        if r.returncode != 0:
            print("FAIL: negative-control fixture did not assemble")
            return 1
        rel_n, _ = records(args.dumpiigs, omf, "SEGA")
        if any(x[1] == -8 for x in rel_n):
            print(
                "FAIL: negative control `LDA #tgt` unexpectedly emitted "
                "shift=-8: %r" % (rel_n,)
            )
            return 1
        if not any(x[1] == 0 and x[0] == 2 for x in rel_n):
            print(
                "FAIL: negative control should emit a shift=0 size=2 cRELOC, "
                "got %r" % (rel_n,)
            )
            return 1

    if fails:
        print("FAIL: " + "\nFAIL: ".join(fails))
        return 1
    print(
        "PASS: shift=-8 immediate selectors (#>/#>&SEGREF) keep their records "
        "across the round trip; bare # stays shift=0"
    )
    return 0


if __name__ == "__main__":
    sys.exit(main())
