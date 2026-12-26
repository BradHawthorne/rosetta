#!/usr/bin/env python3
"""Size=2 immediate relocs force 16-bit decode under 8-bit walk. Ledger DSM-33.

QDAux's Fake* vector patch run is entered with 8-bit M/X from the linear walk.
Each `lda #<far` / `lda #>far` is three bytes in the object; read 8-bit they
become `lda #$xx` / `brk` noise and DSM-70 demotes the shift=-8 sites to
`DB $A9,$00,$00`, losing every I2/-8 in the run.

Asserted on the RECORDS: every shift=0 and shift=-8 size=2 cINTERSEG in SEGA
survives the round trip; emitted source contains `#>` / `#&SEGREF` (not bare
`DB $A9,$00,$00` for those sites); SEGA code bytes unchanged.

Negative control: a real 8-bit immediate `lda #$12` with no size=2 record must
stay one byte (no forced LONGA / no invented reloc).
"""
from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
import tempfile

SRC = """         MACHINE 65816
         LONGA OFF
         LONGI OFF
SEGA     PROC
         LONGA ON
         LONGI ON
         LDA  #<far
         STA  abs1+1
         LDA  #>far
         STA  abs1+2
         LDA  #<far2
         STA  abs2+1
         LDA  #>far2
         STA  abs2+2
         LDA  #$12
         RTL
abs1     JSL  $000000
abs2     JSL  $000000
         ENDP
SEGB     PROC
         ENTRY far
far      DB   1,2,3,4
         ENTRY far2
far2     DB   5,6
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
        s = os.path.join(td, "force.s")
        omf = os.path.join(td, "force.omf")
        out = os.path.join(td, "back.s")
        rt = os.path.join(td, "back.omf")
        with open(s, "w", newline="\n") as fh:
            fh.write(SRC)
        r = run([args.asmiigs, s, "-o", omf])
        if r.returncode != 0:
            print("FAIL: fixture did not assemble\n" + r.stdout + r.stderr)
            return 1
        rel_a, int_a = records(args.dumpiigs, omf, "SEGA")
        sel = [x for x in int_a if x[0] == 2 and x[1] == -8]
        low = [x for x in int_a if x[0] == 2 and x[1] == 0]
        if len(sel) < 2 or len(low) < 2:
            print(
                "FAIL: fixture should produce >=2 shift=-8 and >=2 shift=0 "
                "size=2 cINTERSEG in SEGA, got %r" % (int_a,)
            )
            return 1

        r = run([args.deasmiigs, omf, "-o", out, "--clean"])
        if r.returncode != 0:
            print("FAIL: deasmiigs refused the fixture\n" + r.stdout + r.stderr)
            return 1
        src_back = open(out, encoding="utf-8", errors="replace").read()
        if "#>" not in src_back and "#>&SEGREF" not in src_back:
            fails.append(
                "emitted source has no #> selector spelling after force-imm16\n"
                "---- emitted ----\n%s" % src_back
            )
        # The QDAux failure mode: entire lda #> collapsed to DB $A9,$00,$00
        # with no companion selector/DW naming. Count bare A9,00,00 DB runs.
        bare = re.findall(r"DB\s+\$A9,\s*\$00,\s*\$00", src_back, flags=re.I)
        if bare:
            fails.append(
                "emitted source still has DB $A9,$00,$00 (%d) -- DSM-70 demoted "
                "a size=2 immediate instead of forcing imm16\n---- emitted ----\n%s"
                % (len(bare), src_back)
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
        # Compare only size=2 intersegs (selector + low); abs stores may vary.
        def i2(xs):
            return sorted([x for x in xs if x[0] == 2])

        if i2(int_b) != i2(int_a):
            fails.append(
                "size=2 cINTERSEG records changed across the round trip "
                "(DSM-33 force-imm16 must keep shift=0 and shift=-8)\n"
                "    original    %r\n    reassembled %r" % (i2(int_a), i2(int_b))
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

    # Negative: bare 8-bit immediate without a size=2 record stays 8-bit.
    with tempfile.TemporaryDirectory() as td:
        s = os.path.join(td, "neg.s")
        omf = os.path.join(td, "neg.omf")
        out = os.path.join(td, "neg.out.s")
        with open(s, "w", newline="\n") as fh:
            fh.write(
                "         MACHINE 65816\n"
                "         LONGA OFF\n"
                "SEGA     PROC\n"
                "         LDA  #$12\n"
                "         RTL\n"
                "         ENDP\n"
            )
        r = run([args.asmiigs, s, "-o", omf])
        if r.returncode != 0:
            print("FAIL: negative-control fixture did not assemble")
            return 1
        r = run([args.deasmiigs, omf, "-o", out, "--clean"])
        if r.returncode != 0:
            print("FAIL: negative-control decompile refused")
            return 1
        neg = open(out, encoding="utf-8", errors="replace").read()
        if "LONGA ON" in neg and "#$0012" in neg.replace(" ", ""):
            print(
                "FAIL: negative control invented a 16-bit immediate for "
                "bare LDA #$12:\n%s" % neg
            )
            return 1
        rel_n, int_n = records(args.dumpiigs, omf, "SEGA")
        if rel_n or int_n:
            print(
                "FAIL: negative control should have no relocs, got %r %r"
                % (rel_n, int_n)
            )
            return 1

    if fails:
        print("FAIL: " + "\nFAIL: ".join(fails))
        return 1
    print(
        "PASS: size=2 immediate relocs force 16-bit decode; #>/#&SEGREF "
        "survive; bare #$12 stays 8-bit"
    )
    return 0


if __name__ == "__main__":
    sys.exit(main())
