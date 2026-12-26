#!/usr/bin/env python3
"""A LINKED load file's cINTERSEG sites must survive a decompile without
--coverage.  LOOPX-04.

`linkiigs --load-file` writes a two-segment load file whose first segment
references a label in the second through `$F6` cINTERSEG records.  deasmiigs
recovered them as `&SEGREF(SECOND,$0010)` only when an execution-coverage file
was supplied; without one it emitted `lda #$001E` / `lda #$00`, exited 0, and the
relinked FIRST carried no relocation records at all -- an image that loads and
then jumps to a fixed bank-0 address.

The cause is the DSM-49/50/81 placeholder guard ("emit `&SEGREF` only when the
stored field already equals the target"), which was written against OBJECTS,
where asmiigs stores the record's unshifted offset.  A linked load file stores
the target's link-time address instead (in the LOOPX-04 repro, `$001E` =
SECOND's flat base `$000E` + `$0010`, and its bank byte `$00` where the
object would hold `$10`).  `--coverage` waived the guard for executed
instructions, which is the only reason the coverage path recovered the sites.

The fixture covers every guarded form that can carry a cINTERSEG here:
16-bit immediate (shift 0, -8 and -16), 8-bit immediate bank byte,
absolute,X, absolute,Y, long,X, (absolute,X), and a DW and a DL table entry.
Asserted on the RECORDS of the relinked image -- (kind, size, shift) via
scripts/omf_sites.py plus the target segment and offset -- and on the relinked
image's bytes.  A planted edit that turns one `&SEGREF` back into a literal
must be reported, so the comparison itself can fail.
"""
from __future__ import annotations

import argparse
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "..", "..", "scripts"))
import omf_sites  # noqa: E402

MAIN = """ MACHINE 65816
 LONGA ON
 LONGI ON
Main PROC
 IMPORT helper
 LDA helper,X
 LDA helper,Y
 LDA >helper,X
 JSR (helper,X)
 LDA #>helper
 LDA #helper
 STA $60
 LDA #^helper
 STA $64
 SEP #$20
 LONGA OFF
 LDA #^helper
 STA $62
 JML [$0060]
 DC.W helper
 DC.L helper
 DS 256
 ENDP
"""
# `DS 256` puts SECOND's flat base above $FF, so every linked field -- the
# `#>helper` selector byte included -- differs from the object-form value and
# the old guard cannot pass any of them by coincidence.
HELPER = """ MACHINE 65816
 LONGA OFF
 LONGI OFF
HelperSeg PROC
 DS 16
 EXPORT helper
helper ANOP
 LDA #$42
 STA $0400
 STP
 DS 40
 ENDP
"""

# `$F6 cINTERSEG size=2 shift=0 off=$0001 seg=2 segoff=$0010`
# `$E3 INTERSEG size=3 shift=0 off=$00000013 file=1 seg=2 target=$00000010`
TARGET_RE = re.compile(
    r"\$(?:F6|E3)\s+\w+\s+size=\d+\s+shift=-?\d+\s+off=\$([0-9A-Fa-f]+)"
    r".*?\sseg=(\d+)\s+(?:segoff|target)=\$([0-9A-Fa-f]+)")
SEG_RE = re.compile(r"^  segment (\d+) ")
# GSOS61-44 packs load-file relocations into `$F7` SUPER records, which the
# dump prints as a type plus patch offsets and NO target.  The target of a
# 2-byte INTERSEG super type ($0E-$19) is segment (type-$0D) and the offset
# stored at the patched bytes, so recover both from the image itself.
SEGHDR_RE = re.compile(r"^  segment (\d+)\s+bytecnt=(\d+)\s+dispdata=(\d+)")
STYPE_RE = re.compile(r"^\s+super_type=\$([0-9A-Fa-f]{2})")
PATCH_RE = re.compile(r"^\s+page=\d+ off=\$[0-9A-Fa-f]+ abs=\$([0-9A-Fa-f]+)")
EXPECTED_SITES = 10


def run(cmd, cwd):
    return subprocess.run(cmd, capture_output=True, text=True, timeout=180,
                          errors="replace", cwd=cwd)


def site_table(dumpiigs, path):
    """{"seg:off": [kind, size, shift, target_seg, target_off]}"""
    text = omf_sites.dump_text(dumpiigs, path)
    sites = omf_sites.parse_sites(text)
    targets, cur = {}, -1
    data = open(path, "rb").read()
    seg_start, nxt, disp, stype = {}, 0, {}, None
    for line in text.splitlines():
        m = SEGHDR_RE.match(line)
        if m:
            idx = int(m.group(1))
            seg_start[idx], disp[idx] = nxt, int(m.group(3))
            nxt += int(m.group(2))
        m = SEG_RE.match(line)
        if m:
            cur, stype = int(m.group(1)), None
            continue
        m = STYPE_RE.match(line)
        if m:
            stype = int(m.group(1), 16)
            continue
        m = PATCH_RE.match(line)
        if m and stype is not None and 0x02 <= stype <= 0x25:
            # SUPER interseg: the target offset is the image word.  The segment is
            # the image's third byte (3-byte $02-$0D) or in the subtype ($0E-$19,
            # $1A-$25 shift -16).  LNK-36 packs even a lone site.
            at = seg_start[cur] + disp[cur] + 5 + int(m.group(1), 16)  # +5: LCONST opcode and length
            tseg = (data[at + 2] if stype <= 0x0D else
                    stype - 0x0D if stype <= 0x19 else stype - 0x19)
            targets[(cur, int(m.group(1), 16))] = (
                tseg, int.from_bytes(data[at:at + 2], "little"))
            continue
        m = TARGET_RE.search(line)
        if m:
            targets[(cur, int(m.group(1), 16))] = (int(m.group(2)),
                                                   int(m.group(3), 16))
    out = {}
    for key, sig in sites.items():
        tgt = targets.get(key, (None, None))
        out["%d:%04X" % key] = [sig[0], sig[1], sig[2], tgt[0], tgt[1]]
    return out


def main() -> int:
    ap = argparse.ArgumentParser()
    for tool in ("asmiigs", "linkiigs", "deasmiigs", "dumpiigs"):
        ap.add_argument("--" + tool, required=True)
    ap.add_argument("--work", help="retain artifacts here (wiped first)")
    args = ap.parse_args()
    for tool in ("asmiigs", "linkiigs", "deasmiigs", "dumpiigs"):
        setattr(args, tool, os.path.abspath(getattr(args, tool)))

    if args.work:
        shutil.rmtree(args.work, ignore_errors=True)
        os.makedirs(args.work)
        work = os.path.abspath(args.work)
        cleanup = None
    else:
        cleanup = tempfile.TemporaryDirectory()
        work = cleanup.name

    def step(tool, *argv, expect_ok=True):
        r = run([os.path.abspath(getattr(args, tool)), *argv], work)
        if (r.returncode == 0) != expect_ok:
            print("FAIL: %s %s exited %d\n%s%s" % (tool, " ".join(argv),
                                                 r.returncode, r.stdout[-2000:],
                                                 r.stderr[-2000:]))
            sys.exit(1)
        return r

    def relink(src, stem):
        step("asmiigs", src, "-o", stem + ".omf")
        step("linkiigs", "--load-file", "-lseg", "FIRST", stem + ".omf(FIRST)",
             "-lseg", "SECOND", stem + ".omf(SECOND)", "-o", stem + "_linked.omf")
        return os.path.join(work, stem + "_linked.omf")

    with open(os.path.join(work, "main.s"), "w", newline="\n") as fh:
        fh.write(MAIN)
    with open(os.path.join(work, "helper.s"), "w", newline="\n") as fh:
        fh.write(HELPER)
    step("asmiigs", "main.s", "-o", "main.omf")
    step("asmiigs", "helper.s", "-o", "helper.omf")
    step("linkiigs", "--load-file", "-lseg", "FIRST", "main.omf",
         "-lseg", "SECOND", "helper.omf", "-o", "image.omf")
    image = os.path.join(work, "image.omf")

    orig = site_table(args.dumpiigs, image)
    with open(os.path.join(work, "orig_sites.json"), "w") as fh:
        json.dump(orig, fh, indent=2, sort_keys=True)
    inter = {k: v for k, v in orig.items() if v[0] == "I"}
    if len(inter) != EXPECTED_SITES or any(v[3] != 2 or v[4] != 0x10
                                           for v in inter.values()):
        print("FAIL: the fixture no longer produces %d cINTERSEG sites into "
              "SECOND+$0010, so it does not exercise LOOPX-04: %r"
              % (EXPECTED_SITES, orig))
        return 1

    # No --coverage, no project file: the static path is what is under test.
    step("deasmiigs", "image.omf", "-o", "recovered.s")
    text = open(os.path.join(work, "recovered.s"), encoding="utf-8",
                errors="replace").read()
    n = text.count("&SEGREF(SECOND,$0010)")
    if n != EXPECTED_SITES:
        print("FAIL: without --coverage only %d of %d cINTERSEG operands came "
              "back as &SEGREF(SECOND,$0010) (LOOPX-04)" % (n, EXPECTED_SITES))
        for line in text.splitlines():
            low = line.lower()
            if low.startswith(";") or not low.strip():
                continue
            if "lda" in low or " db " in low:
                print("    " + line.rstrip())
        return 1

    relinked = relink("recovered.s", "recovered")
    back = site_table(args.dumpiigs, relinked)
    with open(os.path.join(work, "relinked_sites.json"), "w") as fh:
        json.dump(back, fh, indent=2, sort_keys=True)
    if back != orig:
        print("FAIL: the relinked image's relocation set differs (LOOPX-04)")
        print("  original %s" % json.dumps(orig, sort_keys=True))
        print("  relinked %s" % json.dumps(back, sort_keys=True))
        return 1
    if open(image, "rb").read() != open(relinked, "rb").read():
        print("FAIL: relocation sets agree but the relinked image's bytes "
              "differ from the original load file")
        return 1

    # Negative control: the comparison must see a single lost record.  The
    # literal keeps the instruction's size, so only the record goes away.
    planted = text.replace("#&SEGREF(SECOND,$0010)", "#$0010", 1)
    if planted == text:
        print("FAIL: negative control could not plant its edit")
        return 1
    with open(os.path.join(work, "planted.s"), "w", newline="\n") as fh:
        fh.write(planted)
    pl = site_table(args.dumpiigs, relink("planted.s", "planted"))
    lost = sorted(set(orig) - set(pl))
    if pl == orig or len(lost) != 1:
        print("FAIL: negative control -- dropping one &SEGREF was not seen as "
              "exactly one lost site: %r" % (lost,))
        return 1

    print("PASS: %d cINTERSEG sites survive a decompile without --coverage "
          "with identical (kind, size, shift, target); relinked image is "
          "byte-identical; a planted lost site is detected" % EXPECTED_SITES)
    if cleanup:
        cleanup.cleanup()
    return 0


if __name__ == "__main__":
    sys.exit(main())
