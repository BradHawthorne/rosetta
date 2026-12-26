#!/usr/bin/env python3
"""ORG overlays that re-cover with DATA, and a bare ORG that returns to the high-water mark.

AD3.5.data (Apple's AppleDisk 3.5 driver, lines 655-664) lays ten bytes of variables, then

        ORG   trk_ctr
  * The following overlay the above 10 bytes
  Mu_cmdmode dc.b 0 ... (seven fields, 1+1+1+2+2+2+1 = 10 bytes)
        ORG
  multi_err  dc.w 0

and Init.Equ.Src:112 states the meaning of the bare form: `org   ;reset assembler PC to max`.

Invariant: the location counter has a high-water mark.  `ORG <earlier address>` moves the PC back
onto bytes that already exist; whatever is emitted while the PC is behind the mark is written
IN PLACE (a DS only re-covers: it leaves the bytes), and the mark never moves back, so the segment
does not grow; a bare `ORG` puts the PC back on the mark.  ASM-44 accepted only the `ORG *-N` + `DS N`
shape and counted rewound bytes that only DS consumed, so the same overlay written with DC fields was
refused as "rewound N byte(s) that were never re-covered".

Bytes are read from `--format bin` (segment bodies verbatim).
usage: ASMIIGS_BIN=... test_org_overlay_fields.py
"""
import os
import subprocess
import sys
import tempfile

ASM = os.environ.get("ASMIIGS_BIN")
T = "\t"


def src(*lines):
    return ("\n".join(l.replace("~", T) for l in lines) + "\n")


HEAD = ["~~MACHINE 65816", "~~START"]
CASES = {
    # the AD3.5.data shape: ten bytes, overlaid by seven fields, then the PC returns
    "ad35": (src(*HEAD, "start~dc.w~1", "trk_ctr~dc.w~$1111", "b2~dc.w~$2222", "b3~dc.w~$3333", "b4~dc.w~$4444",
                 "b5~dc.w~$5555", "~~ORG~trk_ctr", "* the following overlay the above 10 bytes", "f1~dc.b~$A1",
                 "f2~dc.b~$A2", "~~dc.b~$A3", "f4~dc.w~$B4B4", "~~dc.w~$C5C5", "~~dc.w~$D6D6", "~~dc.b~$E7",
                 "~~ORG", "after~dc.w~f4-start,after-start,f2-start", "~~END"),
             "01 00 A1 A2 A3 B4 B4 C5 C5 D6 D6 E7 05 00 0C 00 03 00"),
    # an instruction re-covers code: the segment keeps its length
    "code": (src(*HEAD, "start~nop", "~~nop", "~~nop", "~~ORG~start", "~~jmp~$1234", "~~ORG", "after~dc.b~after-start"
                 , "~~END"),
             "4C 34 12 03"),
    # an overlay longer than what it covers extends the segment; the mark moves with it
    "extends": (src(*HEAD, "start~dc.b~1,2,3,4", "~~ORG~start+2", "~~dc.b~$A1,$A2,$A3,$A4", "after~dc.b~after-start", "~~END"),
                "01 02 A1 A2 A3 A4 06"),
    # two overlays in a row before the return: the mark stays at the highest PC reached
    "twice": (src(*HEAD, "start~dc.b~1,2,3,4,5,6", "~~ORG~start", "~~dc.b~$A1", "~~ORG~start+4", "~~dc.b~$A5",
                  "~~ORG", "after~dc.b~after-start", "~~END"),
              "A1 02 03 04 A5 06 06"),
    # bare ORG with no overlay in force: the PC is already on the mark
    "bare_noop": (src(*HEAD, "~~dc.b~1,2", "~~ORG", "~~dc.b~3", "~~END"), "01 02 03"),
    # the old shape still works: ORG *-N then DS N re-covers and leaves the bytes
    "ds_recover": (src(*HEAD, "start~jmp~$1234", "~~org~*-2", "vec~ds.b~2", "~~nop", "~~dc.b~vec-start", "~~END"),
                   "4C 34 12 EA 01"),
}

REFUSED = {
    # the overlay never returns to the mark: the data after it would name the wrong addresses
    "never_returns": (src(*HEAD, "start~dc.b~1,2,3,4", "~~ORG~start+1", "~~dc.b~$A1", "~~END"), "never re-covered"),
    # a forward ORG is still a gap
    "forward_gap": (src(*HEAD, "~~dc.b~$11", "~~ORG~$3000", "lbl~dc.b~$22", "~~dc.w~lbl", "~~END"), "leaves a gap"),
}


def assemble(td, name, text, fmt):
    p = os.path.join(td, name + ".aii")
    with open(p, "w", newline="\n", encoding="ascii") as f:
        f.write(text)
    out = os.path.join(td, name + (".bin" if fmt == "bin" else ".omf"))
    r = subprocess.run([ASM, p, "--format", fmt, "-o", out], capture_output=True, text=True, timeout=120)
    return r, out


def main():
    if not ASM or not os.path.exists(ASM):
        print("SKIP: ASMIIGS_BIN not set or missing")
        return 77
    bad = 0
    with tempfile.TemporaryDirectory(prefix="orgf_") as td:
        for name, (text, want) in CASES.items():
            r, out = assemble(td, name, text, "bin")
            got = ""
            if r.returncode == 0 and os.path.exists(out):
                got = " ".join("%02X" % b for b in open(out, "rb").read())
            ok = r.returncode == 0 and got == want
            print("%s %s%s" % ("PASS" if ok else "FAIL", name, "" if ok else "\n  want %s\n  got  %s\n  %s" % (
                want, got, (r.stderr or r.stdout).strip()[:300])))
            bad += not ok
            # the same source is a valid OMF too (the overlay is not a bin-only notion)
            r2, _ = assemble(td, name + "_omf", text, "omf")
            ok2 = r2.returncode == 0
            print("%s %s (omf)%s" % ("PASS" if ok2 else "FAIL", name, "" if ok2 else "  " + (r2.stderr or r2.stdout).strip()[:200]))
            bad += not ok2
        # the listing shows what an overlaid line wrote and where (it used to be blank)
        text = CASES["ad35"][0]
        lp = os.path.join(td, "ad35.aii")
        r = subprocess.run([ASM, lp, "-l", os.path.join(td, "ad35.lst"), "--format", "bin", "-o", os.path.join(td, "l.bin")],
                           capture_output=True, text=True, timeout=120)
        lst = open(os.path.join(td, "ad35.lst"), encoding="latin-1").read() if r.returncode == 0 else ""
        row = [l for l in lst.splitlines() if "f4" in l and "dc.w" in l]
        ok = bool(row) and "000005 B4 B4" in row[0]
        print("%s listing shows overlaid bytes%s" % ("PASS" if ok else "FAIL", "" if ok else "  %r" % row[:1]))
        bad += not ok
        for name, (text, frag) in REFUSED.items():
            r, _ = assemble(td, name, text, "omf")
            ok = r.returncode != 0 and frag in (r.stderr + r.stdout)
            print("%s %s refused%s" % ("PASS" if ok else "FAIL", name, "" if ok else "  rc=%d %s" % (
                r.returncode, (r.stderr + r.stdout).strip()[:200])))
            bad += not ok
    print("\n%s: asmiigs_org_overlay_fields" % ("FAIL (%d)" % bad if bad else "PASS"))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())