#!/usr/bin/env python3
"""`ORG *-N` is the overlay idiom, not a gap.  Ledger ASM-44.

    DoSmartCal  jmp  0
                org  *-2
    sp_vector   ds.b 2          ;self-modified above

is how Apple's own ProDOS 8 loader (`GS.OS/P8/MliSrc.aii`) puts a label on a
JMP's operand field so the code can rewrite it at run time.  asmiigs refused it:

    Error: line 2224: ORG to $08F6 inside a segment leaves a gap.
           The emitted bytes had reached $08F8.

ASM-20 added that check for a genuine defect -- a FORWARD ORG leaves bytes
unemitted while `gen->pc` jumps, so relocation offsets stop matching the field's
real position -- but it tested `!=` rather than `>`, and a backward ORG has the
opposite property: it leaves nothing unemitted, it rewinds over bytes that
already exist so the following `DS` can re-cover them.

This defect was invisible until ASM-43 was fixed.  MliSrc.aii failed earlier, on
a size guard answered against the provisional pass-1 layout, and the run never
reached the ORG.  Two defects in one file, the second only reachable once the
first was gone.

The three assertions that matter are the three outcomes:

  * the overlay assembles, and emits the ORIGINAL byte count -- not `count + N`.
    A `DS` that emitted while rewound would both duplicate those bytes and push
    every later symbol out of phase, which is the failure ASM-20 exists to stop,
    reintroduced through the door being opened here.
  * the label lands on the operand field, which is the entire point of the
    idiom; a fix that accepted the source but put `sp_vector` after the JMP
    would satisfy "it assembles" and be useless.
  * a rewind that is never re-covered is still refused, and so is a forward ORG.
    Without these, the change reads as "stop checking ORG".
"""
from __future__ import annotations

import os
import re
import subprocess
import sys
import tempfile

ASM = os.environ.get("ASMIIGS_BIN")
DUMP = os.environ.get("DUMPIIGS_BIN")

T = "\t"

# jmp(3) + nop(1) = 4 bytes.  The org/ds pair must not change that.
OVERLAY = ("{T}{T}MACHINE 65816\n{T}{T}START\n"
           "DoSmartCal{T}jmp{T}0\n"
           "{T}{T}org{T}*-2\n"
           "sp_vector{T}ds.b{T}2\n"
           "{T}{T}nop\n"
           "{T}{T}dc.w{T}sp_vector-DoSmartCal\n"
           "{T}{T}END\n").format(T=T)

# Same code with no overlay: the baseline byte count, 4 + 2 for the dc.w.
PLAIN = ("{T}{T}MACHINE 65816\n{T}{T}START\n"
         "DoSmartCal{T}jmp{T}0\n"
         "{T}{T}nop\n"
         "{T}{T}dc.w{T}$0001\n"
         "{T}{T}END\n").format(T=T)

# Rewound and never re-covered: still an error.
UNCOVERED = ("{T}{T}MACHINE 65816\n{T}{T}START\n"
             "{T}{T}jmp{T}0\n"
             "{T}{T}org{T}*-2\n"
             "lbl{T}{T}nop\n"
             "{T}{T}END\n").format(T=T)

# Forward ORG: ASM-20's original defect, must stay refused.
FORWARD = ("{T}{T}MACHINE 65816\n{T}{T}START\n"
           "{T}{T}dc.b{T}$11\n"
           "{T}{T}org{T}$3000\n"
           "lbl{T}{T}dc.b{T}$22\n"
           "{T}{T}dc.w{T}lbl\n"
           "{T}{T}END\n").format(T=T)


def main() -> int:
    if not ASM or not os.path.exists(ASM):
        print("SKIP: ASMIIGS_BIN not set or missing")
        return 77

    failures = []

    def check(label, ok, detail=""):
        print("  %s  %s%s" % ("PASS" if ok else "FAIL", label,
                              ("   " + str(detail)) if detail else ""))
        if not ok:
            failures.append(label)

    with tempfile.TemporaryDirectory() as td:
        def run(stem, src):
            p = os.path.join(td, stem + ".s")
            with open(p, "w", encoding="ascii", newline="\n") as fh:
                fh.write(src)
            omf = os.path.join(td, stem + ".omf")
            lst = os.path.join(td, stem + ".lst")
            r = subprocess.run([ASM, p, "-o", omf, "-l", lst],
                               capture_output=True, text=True, timeout=120)
            try:
                listing = open(lst, encoding="utf-8", errors="replace").read()
            except OSError:
                listing = ""
            return r, r.stdout + r.stderr, omf, listing

        def const_len(omf):
            """Total CONST bytes in the OMF, via dumpiigs."""
            if not DUMP or not os.path.exists(DUMP):
                return None
            d = subprocess.run([DUMP, omf], capture_output=True, text=True,
                               timeout=120)
            return sum(int(m) for m in
                       re.findall(r"CONST\s+len=(\d+)", d.stdout + d.stderr))

        r, out, omf, listing = run("overlay", OVERLAY)
        check("the `org *-2 / ds.b 2` overlay assembles", r.returncode == 0,
              "rc=%d %s" % (r.returncode, out.strip()[:130]))

        rp, outp, omfp, _ = run("plain", PLAIN)
        check("  (control: the same code without the overlay assembles)",
              rp.returncode == 0, "rc=%d" % rp.returncode)

        n_over, n_plain = const_len(omf), const_len(omfp)
        if n_over is None:
            print("  ---   byte-count assertions skipped (DUMPIIGS_BIN unset)")
        else:
            check("  ...emitting the same byte count as the plain form, not 2 more",
                  n_over == n_plain, "overlay=%s plain=%s" % (n_over, n_plain))

        # The label must name the JMP's operand: sp_vector - DoSmartCal == 1.
        dcw = [l for l in listing.splitlines()
               if "dc.w" in l and re.match(r"\s*\d+\s+[0-9A-F]{6}\s", l)]
        emitted = re.search(r"[0-9A-F]{6}\s+([0-9A-F]{2}) ([0-9A-F]{2})",
                            dcw[-1]) if dcw else None
        check("sp_vector labels the JMP operand (offset 1)",
              emitted is not None and
              int(emitted.group(2) + emitted.group(1), 16) == 1,
              dcw[-1].strip()[:70] if dcw else "no dc.w line in the listing")

        r, out, _, _ = run("uncovered", UNCOVERED)
        check("a rewind that is never re-covered is refused",
              r.returncode != 0, "rc=%d" % r.returncode)
        check("  ...and says so in those terms",
              "never re-covered" in out, out.strip()[:110])

        r, out, _, _ = run("forward", FORWARD)
        check("a FORWARD ORG gap is still refused (ASM-20)",
              r.returncode != 0, "rc=%d" % r.returncode)
        check("  ...and still calls it a gap",
              "leaves a gap" in out, out.strip()[:110])

    print()
    if failures:
        print("FAIL: asmiigs_org_overlay - %d assertion(s): %s"
              % (len(failures), failures[:6]))
        return 1
    print("PASS: asmiigs_org_overlay - the backward-ORG overlay works; forward "
          "gaps and uncovered rewinds are still refused")
    return 0


if __name__ == "__main__":
    sys.exit(main())
