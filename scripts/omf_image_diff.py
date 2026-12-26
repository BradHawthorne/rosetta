#!/usr/bin/env python3
"""omf_image_diff.py — flat-memory-image comparison of two OMFs.

Loads each segment at its declared org address into a sparse byte map,
then byte-compares the maps.  This sidesteps OMF encoding choices
(LCONST vs DS, segment count, segment naming, forward-declaration
patterns) and asks the only question that matters semantically:
"does the loaded image have the same bytes at the same addresses?"

Used by byte-diff scenarios that expect process-equivalence
(loaded-image identity) rather than byte-OMF-identity.

Usage:
    omf_image_diff.py ours.omf reference.omf

Returns 0 if images match, 1 if any address has different bytes.
Prints address ranges of mismatches.
"""
import sys
import struct


def _body_image(data, start, end, symbol_tail):
    """Consume a complete body; a partial image must never become a verdict."""
    p = start
    body = bytearray()
    reloc_values = []

    def take(n):
        nonlocal p
        if n < 0 or p + n > end:
            raise ValueError(f"truncated OMF record at ${p:X}")
        value = data[p:p + n]
        p += n
        return value

    def number(n=4):
        return int.from_bytes(take(n), 'little')

    def name():
        take(number(1))

    def expression(evaluate=False):
        stack = []
        while True:
            token = number(1)
            if token == 0:
                if evaluate and len(stack) != 1:
                    raise ValueError(f"cannot evaluate image expression at ${p:X}")
                return stack[0] if evaluate else None
            if token in (0x81, 0x87):
                stack.append(number())
            elif token == 0x80:
                stack.append(len(body))
            elif 0x82 <= token <= 0x86:
                name()
                if evaluate:
                    raise ValueError("unresolved symbol expression in image comparison")
            elif token in (1, 2) and evaluate and len(stack) >= 2:
                rhs, lhs = stack.pop(), stack.pop()
                stack.append(lhs + rhs if token == 1 else lhs - rhs)
            elif 1 <= token <= 0x15 and not evaluate:
                pass
            else:
                raise ValueError(f"unsupported image expression token ${token:02X}")

    while p < end:
        op = number(1)
        if op == 0:
            if any(data[p:end]):
                raise ValueError(f"non-padding bytes after END at ${p:X}")
            return body, reloc_values
        if op <= 0xDF:
            body.extend(take(op))
        elif op in (0xF1, 0xF2, 0xE8):
            length = number()
            if length > 0x1000000 - len(body):
                raise ValueError("OMF image exceeds the 24-bit address space")
            body.extend(take(length) if op == 0xF2 else b'\0' * length)
        elif op in (0xE6, 0xEF, 0xF4):
            name()
            attrs = take(5 if op == 0xF4 else symbol_tail)
            type_index = 0 if len(attrs) == 5 else 2
            if not (65 <= attrs[type_index] <= 90 or 97 <= attrs[type_index] <= 122):
                raise ValueError("invalid OMF symbol operation attribute")
        elif op in (0xE7, 0xF0):
            name()
            take(4)
            expression()
        elif op in (0xF5, 0xE2):
            size = number(1)
            shift = int.from_bytes(take(1), 'little', signed=True)
            n = 2 if op == 0xF5 else 4
            reloc_values.append((number(n), size, shift, number(n)))
        elif op in (0xF6, 0xE3):
            take(7 if op == 0xF6 else 14)
        elif op == 0xF7:
            take(number())
        elif op in (0xEB, 0xF3):
            size = number(1)
            if op == 0xEB and p + 1 < end and data[p:p + 2] == b'\0\x83':
                take(size)  # legacy explicit-position reference; no image bytes
            else:
                value = expression(evaluate=True)
                if not 1 <= size <= 4:
                    raise ValueError("invalid image expression width")
                body.extend((value & ((1 << (size * 8)) - 1)).to_bytes(size, 'little'))
        else:
            raise ValueError(f"unsupported OMF record ${op:02X} at ${p - 1:X}")
    raise ValueError("OMF segment has no END record")


def parse_omf_segments(path, materialize_reloc_values=False):
    """Return list of (org, body_bytes) for each non-empty segment.

    Reads CANONICAL OMF v2.1 segment headers (the format real Apple GS/OS
    binaries use and that asmiigs/linkiigs now emit). The header is 44 fixed
    bytes; the body starts at DISPDATA. Field offsets (from the segment start):
        +0  BYTECNT(u32)   +4 RESSPC(u32)   +8 LENGTH(u32)   +0C reserved(1)
        +0D LABLEN(1)      +0E NUMLEN(1)    +0F VERSION(1)   +10 BANKSIZE(u32)
        +14 KIND(u16)      +18 ORG(u32)     +1C ALIGN(u32)   +20 NUMSEX(1)
        +22 SEGNUM(u16)    +24 ENTRY(u32)   +28 DISPNAME(u16) +2A DISPDATA(u16)
    LOADNAME(10) sits at +DISPNAME, the Pascal SEGNAME at +DISPNAME+10, the
    body record stream at +DISPDATA.
    (Was the lib65816 layout: org@+23, segname-len@+49, body@+50, cRELOC=6 —
    every field shifted -1 and missing the +0C byte, so it mis-parsed real OMF.)
    """
    with open(path, 'rb') as f:
        data = f.read()
    segs = []
    pos = 0
    while pos < len(data):
        # Minimum to read DISPDATA(@+2A) = 44 header bytes.
        if pos + 44 > len(data):
            break
        byte_count = struct.unpack_from('<I', data, pos)[0]
        if byte_count == 0:
            # Skip padding/gaps; scan forward for next plausible header
            # (NUMLEN@+0E==4, VERSION@+0F==2 for canonical OMF v2.1).
            scan = pos + 1
            found = False
            while scan + 44 < len(data) and scan - pos < 0x1000:
                bc = struct.unpack_from('<I', data, scan)[0]
                if bc > 44 and bc < 0x1_000_000 and \
                   data[scan + 14] == 4 and data[scan + 15] == 2:
                    pos = scan
                    byte_count = bc
                    found = True
                    break
                scan += 1
            if not found:
                break

        org = struct.unpack_from('<I', data, pos + 0x18)[0]
        dispname = struct.unpack_from('<H', data, pos + 0x28)[0]
        dispdata = struct.unpack_from('<H', data, pos + 0x2A)[0]
        # Guard against a non-canonical/legacy header: implausible DISPNAME/
        # DISPDATA (e.g. an old lib65816 file read at v2.1 offsets) -> bail
        # cleanly instead of an IndexError. Canonical headers keep these small.
        if (dispname > 0x1000 or dispdata > 0x1000 or
                pos + dispname + 11 > len(data) or pos + dispdata > len(data)):
            break
        # Pascal SEGNAME length lives right after the 10-byte LOADNAME.
        seg_name_len = data[pos + dispname + 10]
        body_pos = pos + dispdata
        body_end = pos + byte_count

        if body_end > len(data) or body_pos > body_end:
            raise ValueError("segment BYTECNT crosses file boundary")
        # Prefer the format's four attribute bytes. Legacy records are accepted
        # only when that complete record walk fails, never by skipping one byte
        # opportunistically inside an otherwise valid stream.
        try:
            body, reloc_values = _body_image(data, body_pos, body_end, 4)
        except ValueError as spec_error:
            try:
                body, reloc_values = _body_image(data, body_pos, body_end, 5)
            except ValueError:
                raise spec_error

        if materialize_reloc_values:
            # Normalize explicit RELOC/cRELOC sites to their link-origin-zero
            # target values. SUPER relocations deliberately remain as stored:
            # SUPER omits a value and applies the segment load base to the
            # addend already present in the bytes. This makes explicit Rosetta
            # relocations comparable with Apple's SUPER-compressed form.
            for off, size, shift, val in reloc_values:
                # Canonicalize the relocation ADDEND, not its load-time result.
                # Apple's SUPER encoding stores the unshifted addend in the
                # patch bytes even for bank-byte (shift=-16) relocations;
                # explicit cRELOC carries that same addend in its value field
                # while often leaving zero placeholder bytes.
                if 0 < size <= 4 and off + size <= len(body):
                    for i in range(size):
                        body[off + i] = (val >> (8 * i)) & 0xFF

        if len(body) > 0:
            segs.append((org, bytes(body)))
        pos = pos + byte_count
    # Ledger TST-02: report how much of the file was NOT consumed.  Every bail-out
    # above (`break`) keeps whatever partial body it had and returns normally, so
    # the caller could not tell a fully-parsed file from one abandoned at byte 0.
    return segs, len(data) - pos


def build_image(segs):
    """Build a dict mapping address → byte for each loaded segment."""
    image = {}
    for org, body in segs:
        for i, b in enumerate(body):
            image[org + i] = b
    return image


def main():
    if len(sys.argv) != 3:
        print(f"Usage: {sys.argv[0]} ours.omf reference.omf")
        return 2

    try:
        ours_segs, ours_left = parse_omf_segments(sys.argv[1])
        ref_segs, ref_left = parse_omf_segments(sys.argv[2])
    except (OSError, ValueError) as e:
        print(f"FAIL: image comparison could not consume its input: {e}")
        return 1

    # Ledger TST-02.  main() used to build two sparse dicts, diff the union of
    # their keys, and return 0 when the diff list was empty -- with nothing
    # asserting that either file produced an image at all.  Two files of 64
    # random bytes reported `OK: image identity (0 bytes; 0 our segs, 0 ref
    # segs)` and exited 0; two EMPTY files did the same.  This comparator backs
    # IMAGE_IDENTITY=ON, i.e. both byte_diff_ad35driver and
    # byte_diff_atalk_port7, so an OMF layout shift or an unreadable emission
    # would have passed both gates.
    for label, segs in (("ours", ours_segs), ("reference", ref_segs)):
        if not segs:
            print(f"FAIL: {label} parsed to ZERO segments -- "
                  f"an empty image is not an identity match")
            return 1
    if len(ours_segs) != len(ref_segs):
        print(f"FAIL: segment count differs -- ours {len(ours_segs)}, "
              f"reference {len(ref_segs)}")
        return 1
    for label, left in (("ours", ours_left), ("reference", ref_left)):
        if left > 0:
            print(f"FAIL: {label} has {left} trailing byte(s) the parser could "
                  f"not read -- the comparison would cover only part of the file")
            return 1

    ours_img = build_image(ours_segs)
    ref_img = build_image(ref_segs)

    if not ours_img or not ref_img:
        print("FAIL: one side produced an EMPTY image")
        return 1

    addrs = sorted(set(ours_img.keys()) | set(ref_img.keys()))
    diffs = []  # list of (addr, ours_byte, ref_byte)
    for a in addrs:
        ob = ours_img.get(a)
        rb = ref_img.get(a)
        if ob != rb:
            diffs.append((a, ob, rb))

    if not diffs:
        print(f"OK: image identity ({len(ours_img)} bytes; "
              f"{len(ours_segs)} our segs, {len(ref_segs)} ref segs)")
        return 0

    # Group adjacent diffs into ranges for compact reporting
    ranges = []
    cur = None
    for a, ob, rb in diffs:
        if cur is None or a != cur[1] + 1:
            if cur:
                ranges.append(cur)
            cur = [a, a, [(a, ob, rb)]]
        else:
            cur[1] = a
            cur[2].append((a, ob, rb))
    if cur:
        ranges.append(cur)

    print(f"DIFF: {len(diffs)} byte differences in {len(ranges)} ranges")
    for start, end, items in ranges[:20]:
        if start == end:
            a, ob, rb = items[0]
            print(f"  ${a:06X}: ours={ob if ob is None else f'${ob:02X}'} "
                  f"ref={rb if rb is None else f'${rb:02X}'}")
        else:
            print(f"  ${start:06X}-${end:06X} ({end-start+1} bytes)")
    if len(ranges) > 20:
        print(f"  ... and {len(ranges) - 20} more ranges")
    return 1


if __name__ == '__main__':
    sys.exit(main())
