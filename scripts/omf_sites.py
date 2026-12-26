#!/usr/bin/env python3
"""Relocation PATCH SITES of an OMF object, with `$F7` SUPER records expanded.

Ledger TST-15.  Four instruments -- `reloc_fidelity.py` (the gate),
`reloc_nearmiss.py`, `reloc_invented_sites.py`, `reloc_transitions.py` -- keyed
relocation sites off the explicit `$E2/$E3/$F5/$F6` lines of a `dumpiigs`
listing and nothing else.  A `$F7` SUPER record carries its sites as a page
list that `dumpiigs` prints underneath it, and `omf.c`'s reader expands that
list into the same `relocs[]`/`intersegs[]` deasmiigs consumes -- so deasmiigs
SAW those sites and the instruments judging it did not.

That was not neutral noise.  `asmiigs` packs a segment's relocations into SUPER
only when it holds at least eight of one size, so the original -- dense --
packs, and a decompile that loses most of a segment's relocations drops the
survivors below eight and they come back explicit, where the old key scored
each correct recovery as WRONGLY ADDED while the losses that caused the flip
stayed invisible.  Measured at 034e176: 72 of the gate's 83 "wrongly added"
were sites the original relocates through SUPER, and 628 SUPER-carried sites
were lost with nothing watching.

The same key discarded record TYPE, so an INTERSEG that came back as an
intra-segment RELOC at the same offset -- a wrong reference, ledger DSM-77 --
scored CORRECT.  Sites here carry a signature, and `compare()` reports a
signature change as its own class.

One parser, imported by all four, so the next blind spot is fixed in one place.
"""
from __future__ import annotations

import re
import subprocess

SEG_RE = re.compile(r"^  segment (\d+) ")
# `$F5 cRELOC size=2 shift=0 off=$0001 val=$0003`
# `$F6 cINTERSEG size=3 shift=0 off=$0013 seg=32 segoff=$0000`
# `$E2 RELOC size=2 shift=0 off=$00000001 val=$00000003`
# `$E3 INTERSEG size=3 shift=0 off=$00000013 file=1 seg=32 target=$00000000`
SITE_RE = re.compile(
    r"\$(E2|E3|F5|F6)\s+\w+\s+size=(\d+)\s+shift=(-?\d+)\s+off=\$([0-9A-Fa-f]+)")
# Under `$F7 SUPER len=N`:
#   `        super_type=$01 (RELOC3)`
#   `          page=0 off=$4A abs=$00004A`
STYPE_RE = re.compile(r"^\s+super_type=\$([0-9A-Fa-f]{2})")
PATCH_RE = re.compile(r"^\s+page=\d+ off=\$[0-9A-Fa-f]+ abs=\$([0-9A-Fa-f]+)")

KIND = {"E2": "R", "F5": "R", "E3": "I", "F6": "I"}


def super_signature(stype):
    """(kind, size, shift) for a SUPER type, exactly as `omf.c` `rd_super` and
    `liblink.c` `ll_super` decode it.  R = same-segment RELOC, I = INTERSEG."""
    if stype == 0x00:
        return ("R", 2, 0)
    if stype == 0x01:
        return ("R", 3, 0)
    if 0x02 <= stype <= 0x0D:
        return ("I", 3, 0)
    if 0x0E <= stype <= 0x19:
        return ("I", 2, 0)
    if 0x1A <= stype <= 0x25:
        return ("I", 2, -16)
    return None


def parse_sites(text):
    """{(segment, offset): (kind, size, shift, packed)} from `dumpiigs` text.

    Segment numbers are `dumpiigs`'s, 0-based.  `packed` is True when the site
    is carried by a `$F7` SUPER record; it is NOT part of the signature
    `compare()` matches on -- packing is the writer's choice and the loader
    patches the same bytes either way."""
    out, cur, stype = {}, -1, None
    for line in text.splitlines():
        m = SEG_RE.match(line)
        if m:
            cur, stype = int(m.group(1)), None
            continue
        m = SITE_RE.search(line)
        if m:
            out[(cur, int(m.group(4), 16))] = (
                KIND[m.group(1)], int(m.group(2)), int(m.group(3)), False)
            continue
        m = STYPE_RE.match(line)
        if m:
            stype = int(m.group(1), 16)
            continue
        m = PATCH_RE.match(line)
        if m and stype is not None:
            sig = super_signature(stype)
            if sig is not None:
                out[(cur, int(m.group(1), 16))] = sig + (True,)
    return out


def dump_text(dumpiigs, path, timeout=300):
    r = subprocess.run([dumpiigs, path], capture_output=True, text=True,
                       timeout=timeout, errors="replace")
    return r.stdout or ""


def reloc_sites(dumpiigs, path, timeout=300):
    """{(segment, offset): (kind, size, shift, packed)} that the object relocates."""
    return parse_sites(dump_text(dumpiigs, path, timeout))


def sig_str(site):
    """`I3`, `R2`, `I2/-16`; a trailing `*` marks a SUPER-packed site."""
    kind, size, shift, packed = site
    s = "%s%d" % (kind, size)
    if shift:
        s += "/%d" % shift
    if packed:
        s += "*"
    return s


def compare(a, b):
    """Classify every site of original `a` against reassembly `b`.

    Returns (correct, missing, wrongly_added, wrong_kind), each a sorted list
    of (segment, offset).  `wrong_kind` is a site both objects relocate with a
    DIFFERENT (kind, size, shift): the address is patched, but not as the
    original patched it -- which is a wrong reference, not a kept one."""
    correct, wrong_kind = [], []
    for k, sa in a.items():
        sb = b.get(k)
        if sb is None:
            continue
        (correct if sa[:3] == sb[:3] else wrong_kind).append(k)
    missing = sorted(k for k in a if k not in b)
    added = sorted(k for k in b if k not in a)
    return sorted(correct), missing, added, sorted(wrong_kind)


def expr_records(path):
    """The expression records of an object, as a list of
    (segment, data offset, op, width, origin, expression hex).

    Ledger DSM-94.  An import is not a relocation: the object names it in an
    `$EB` EXPR (operand or data word), `$EC`/`$ED` ZEXPR/BEXPR, `$F3` LEXPR or
    `$EE` RELEXPR (a branch displacement, ASM-65), and the patch sites above
    never see one -- a decompile that lost every import scored perfectly.
    Read from the bytes: `dumpiigs` prints the record but not its data offset.
    `origin` is the RELEXPR's origin field and None for the others."""
    from corpus_roundtrip import omf_stride
    b = open(path, "rb").read()
    out, base, seg = [], 0, 0
    while base + 44 <= len(b):
        bytecnt = int.from_bytes(b[base:base + 4], "little")
        if bytecnt < 44:
            break
        numlen = b[base + 14]
        dispdata = int.from_bytes(b[base + 42:base + 44], "little")
        end, i, logical = base + bytecnt, base + dispdata, 0
        while i < end:
            op = b[i]
            n = omf_stride(b, i, end, numlen)
            if n is None or op == 0x00:
                break
            if 1 <= op <= 0xDF:
                logical += op
            elif op in (0xF1, 0xF2):
                logical += int.from_bytes(b[i + 1:i + 5], "little")
            elif op in (0xEB, 0xEC, 0xED, 0xEE, 0xF3):
                width = b[i + 1]
                origin, j = None, i + 2
                if op == 0xEE:
                    origin = int.from_bytes(b[j:j + numlen], "little")
                    j += numlen
                out.append((seg, logical, op, width, origin, b[j:i + n].hex()))
                logical += width
            i += n
        base += bytecnt
        seg += 1
    return out
