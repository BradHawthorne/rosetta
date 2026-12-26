#!/usr/bin/env python3
"""Does linkiigs patch relocations to the right addresses?

The linked image was promoted to the arbiter of round-trip correctness
(ledger DSM-33) without the linker itself having been checked adversarially.
If linkiigs mis-patches, that number measures the linker's defects as much as
the decompiler's -- so the arbiter gets checked too.

Each case is a fixture whose right answer is known by construction: a unique
marker sits at the target, so after linking the marker can be found and the
patched operand must equal its address.  No reference build and no licensed
tree required.

Two things this file is careful about, both learned by getting them wrong:

  * The code is located by its SHAPE, never by a guessed offset.  A linked
    image is not the segments in source order at offset 0 -- an ORG'd segment
    moves, the front can be padding, and a bare `find(0xAF)` happily matches a
    data byte.  A first version read padding and reported two failures that
    were not there.

  * Every case must DISCRIMINATE.  The operand before linking is compared with
    the expectation after, and a case where they already agree proves nothing
    about patching and is reported as USELESS rather than as a pass.
"""
from __future__ import annotations

import argparse
import os
import subprocess
import sys
import tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from corpus_roundtrip import segment_code  # noqa: E402

MARK = bytes([0xAA, 0xBB, 0xCC, 0xDD])
HEAD = ("         MACHINE 65816\n"
        "         LONGA OFF\n"
        "         LONGI OFF\n")


def seg(nm, body, entry=None, org=None):
    o = ("         ORG   %s\n" % org) if org else ""
    e = ("         ENTRY %s\n" % entry) if entry else ""
    return "%-8s PROC\n%s%s%s         ENDP\n" % (nm, o, e, body)


TGT = "         DB    $11,$22\ntgt      DB    $AA,$BB,$CC,$DD\n"

# Each case: (source, opcode of the reference, operand width, shift)
# shift -16 means the operand holds the bank byte of the target.
CASES = {
    "long_forward":   (HEAD + seg("SEGA", "         LDA  >tgt\n         RTL\n")
                       + seg("SEGB", TGT, "tgt"), 0xAF, 3, 0),
    # A leading filler keeps the target segment off offset 0.  Without it the
    # operand already holds the answer in the object and a linker that does
    # nothing passes -- which the discriminate check caught.
    "long_backward":  (HEAD + seg("SEG0", "         DB    $77,$88,$99\n")
                       + seg("SEGB", TGT, "tgt")
                       + seg("SEGA", "         LDA  >tgt\n         RTL\n"), 0xAF, 3, 0),
    "absolute_2byte": (HEAD + seg("SEGA", "         LDA  |tgt\n         RTL\n")
                       + seg("SEGB", TGT, "tgt"), 0xAD, 2, 0),
    "target_at_zero": (HEAD + seg("SEGA", "         LDA  >tgt\n         RTL\n")
                       + seg("SEGB", "tgt      DB    $AA,$BB,$CC,$DD\n", "tgt"), 0xAF, 3, 0),
    "segment_between": (HEAD + seg("SEGA", "         LDA  >tgt\n         RTL\n")
                        + seg("SEGM", "         DB    $01,$02,$03,$04,$05\n")
                        + seg("SEGB", TGT, "tgt"), 0xAF, 3, 0),
    "org_reference":  (HEAD + seg("SEGA", "         LDA  >tgt\n         RTL\n", org="$2000")
                       + seg("SEGB", TGT, "tgt"), 0xAF, 3, 0),
    # `org_target` was dropped: an ORG'd target has its final address
    # resolved at assembly time, so the operand is already correct in the
    # object and the case cannot tell a working linker from an idle one.
    # `org_reference` and `bank_byte` cover ORG placement between them.
    "bank_byte":      (HEAD + seg("SEGA", "         LDA  #^tgt\n         RTL\n")
                       + seg("SEGB", TGT, "tgt", org="$012000"), 0xA9, 1, -16),
}


def find_ref(img, opcode, width):
    """The reference by shape: opcode, operand, then the RTL that follows it."""
    for k in range(len(img) - (width + 1)):
        if img[k] == opcode and img[k + 1 + width] == 0x6B:
            return k
    return -1


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--linkiigs", required=True)
    args = ap.parse_args()

    bad = 0
    with tempfile.TemporaryDirectory() as td:
        for name, (src, opcode, width, shift) in CASES.items():
            s = os.path.join(td, name + ".s")
            o = os.path.join(td, name + ".omf")
            l = os.path.join(td, name + ".link")
            with open(s, "w", newline="\n") as fh:
                fh.write(src)
            r = subprocess.run([args.asmiigs, s, "-o", o], capture_output=True,
                               text=True, timeout=120, errors="replace")
            if r.returncode != 0:
                print("  FAIL %-16s assemble: %s" % (name, (r.stdout + r.stderr)[-120:]))
                bad += 1
                continue
            r = subprocess.run([args.linkiigs, o, "-o", l], capture_output=True,
                               text=True, timeout=120, errors="replace")
            if r.returncode != 0:
                print("  FAIL %-16s link: %s" % (name, (r.stdout + r.stderr)[-120:]))
                bad += 1
                continue
            pre = segment_code(o)
            post = segment_code(l)
            if not pre or not post:
                print("  FAIL %-16s unreadable object" % name)
                bad += 1
                continue
            pre_img = b"".join(d for _, d in pre)
            img = b"".join(d for _, d in post)

            at = img.find(MARK)
            k = find_ref(img, opcode, width)
            if at < 0 or k < 0:
                print("  FAIL %-16s marker or reference not found in linked image" % name)
                bad += 1
                continue
            want = ((at >> 16) & 0xFF) if shift == -16 else at
            got = int.from_bytes(img[k + 1:k + 1 + width], "little")

            # Does this case actually test patching?  If the operand already
            # held the answer before linking, a linker that does nothing passes.
            kp = find_ref(pre_img, opcode, width)
            unpatched = (int.from_bytes(pre_img[kp + 1:kp + 1 + width], "little")
                         if kp >= 0 else None)
            if unpatched == want:
                print("  USELESS %-13s operand already correct before linking" % name)
                bad += 1
                continue

            if got == want:
                print("  ok   %-16s target@0x%-6X operand=0x%-6X (was 0x%X)"
                      % (name, at, got, unpatched if unpatched is not None else 0))
            else:
                print("  FAIL %-16s target@0x%X expected 0x%X got 0x%X"
                      % (name, at, want, got))
                bad += 1

    print("linker relocation check: %d of %d correct" % (len(CASES) - bad, len(CASES)))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
