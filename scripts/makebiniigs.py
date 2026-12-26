#!/usr/bin/env python3
"""Split a GS/OS OMF load file into one binary per segment.

MakeBinIIGS, as `linkOS` drives it: segment 1 is ``out``, segment 2 is
``out.2``, and so on.  Relocation is applied the way the System Loader
applies it.  cRELOC and RELOC store the field as (load address + record
value), shifted and truncated to the field width.  SUPER reads the
16-bit word already in the image and adds a load address; type ``$01``
still writes three bytes, and types ``$02`` through ``$25`` are the
intersegment forms.

The load address is the segment header's ORG, including 0.  ``--orgmap``
(the file ``linkiigs --orgmap`` writes) replaces that per name, and a
name that is absent is an error.  ``ORG=$hex`` overrides every segment.
``ORG=name:$hex`` overrides one.  Nothing substitutes a silent ``$2000``.

APW's own command line is accepted, as the GS/OS makefiles write it
(ledger GSOS61-53): ``-org ADDR`` is ``ORG=ADDR``, ``-t TYPE`` records the
ProDOS file type in ``<out>.rosetta-meta`` (the record mpwmake's SetFile
writes), and one file with no ``-o`` is converted in place.

``--expect-segs N`` exits 2 when the file does not contain N segments.
Version other than 2, a non-zero LABLEN, a truncated segment, and an
empty file exit 1.
"""
from __future__ import annotations

import argparse
import json
import struct
import sys
from pathlib import Path

from corpus_roundtrip import omf_stride


class MakeBinError(Exception):
    def __init__(self, message: str, code: int = 1):
        super().__init__(message)
        self.code = code


def parse_hex(text: str) -> int:
    token = text.strip()
    if token.startswith("$"):
        return int(token[1:], 16)
    if token.lower().startswith("0x"):
        return int(token, 16)
    return int(token, 10)


def apply_value(base: int, value: int, shift: int, size: int) -> bytes:
    """System Loader field: add, signed-shift, keep the low ``size`` bytes."""
    patch = (base + value) & 0xFFFFFFFF
    amount = shift - 256 if shift >= 128 else shift
    if amount > 0:
        patch = (patch << amount) & 0xFFFFFFFF
    elif amount < 0:
        patch >>= -amount
    return (patch & ((1 << (8 * size)) - 1)).to_bytes(size, "little")


def super_offsets(payload: bytes) -> list[int]:
    """Page list after the SUPER type byte.  Count N means N+1 offsets."""
    offsets: list[int] = []
    pos = 0
    page = 0
    end = len(payload)
    while pos < end:
        count = payload[pos]
        pos += 1
        if count & 0x80:
            page += count & 0x7F
            continue
        number = count + 1
        if pos + number > end:
            raise MakeBinError("SUPER page list is truncated")
        for _ in range(number):
            offsets.append(page * 256 + payload[pos])
            pos += 1
        page += 1
    return offsets


class Reloc:
    def __init__(self, kind: str, offset: int, size: int, shift: int,
                 value: int = 0, file_num: int = 1, seg_num: int = 0):
        self.kind = kind
        self.offset = offset
        self.size = size
        self.shift = shift
        self.value = value
        self.file_num = file_num
        self.seg_num = seg_num


class Super:
    def __init__(self, payload: bytes):
        if not payload:
            raise MakeBinError("SUPER record has no type")
        self.super_type = payload[0]
        self.offsets = super_offsets(payload[1:])


class Segment:
    def __init__(self, name: str, org: int, seg_num: int, image: bytearray,
                 relocs: list[Reloc], supers: list[Super]):
        self.name = name
        self.org = org
        self.seg_num = seg_num
        self.image = image
        self.relocs = relocs
        self.supers = supers


def _u16(blob: bytes, pos: int) -> int:
    return struct.unpack_from("<H", blob, pos)[0]


def _u32(blob: bytes, pos: int) -> int:
    return struct.unpack_from("<I", blob, pos)[0]


def parse_load_file(path: Path) -> list[Segment]:
    try:
        blob = path.read_bytes()
    except OSError as exc:
        raise MakeBinError(f"cannot read {path}: {exc}") from exc
    if len(blob) < 44:
        raise MakeBinError(f"{path} is shorter than an OMF segment header")

    segments: list[Segment] = []
    base = 0
    while base + 4 <= len(blob):
        bytecnt = _u32(blob, base)
        if bytecnt == 0:
            break
        if bytecnt < 44 or base + bytecnt > len(blob):
            raise MakeBinError(f"truncated segment at {base:#x} in {path}")
        if base + 44 > len(blob):
            raise MakeBinError(f"truncated segment header at {base:#x}")
        lablen = blob[base + 0x0D]
        numlen = blob[base + 0x0E]
        version = blob[base + 0x0F]
        if version != 2:
            raise MakeBinError(f"OMF version {version} is not 2")
        if lablen != 0:
            raise MakeBinError(f"LABLEN {lablen} is not 0")
        if numlen != 4:
            raise MakeBinError(f"NUMLEN {numlen} is not 4")
        length = _u32(blob, base + 0x08)
        org = _u32(blob, base + 0x18)
        seg_num = _u16(blob, base + 0x22)
        dispname = _u16(blob, base + 0x28)
        dispdata = _u16(blob, base + 0x2A)
        name_at = base + dispname + 10
        if (dispname > bytecnt or dispdata > bytecnt or
                name_at >= base + bytecnt or name_at >= len(blob)):
            raise MakeBinError("segment name is outside the segment")
        name_len = blob[name_at]
        name_end = name_at + 1 + name_len
        if name_end > base + bytecnt or name_end > len(blob):
            raise MakeBinError("segment name is truncated")
        name = blob[name_at + 1:name_end].decode("latin-1")

        data = bytearray()
        relocs: list[Reloc] = []
        supers: list[Super] = []
        end = base + bytecnt
        index = base + dispdata
        while index < end:
            op = blob[index]
            stride = omf_stride(blob, index, end, numlen)
            if stride is None or index + stride > end:
                raise MakeBinError(f"truncated record ${op:02X} at {index:#x}")
            if op == 0x00:
                break
            if 1 <= op <= 0xDF:
                data += blob[index + 1:index + 1 + op]
            elif op == 0xF2:
                count = _u32(blob, index + 1)
                payload = index + 1 + numlen
                if payload + count > end:
                    raise MakeBinError("LCONST extends past the segment")
                data += blob[payload:payload + count]
            elif op == 0xF1:
                data += bytes(_u32(blob, index + 1))
            elif op in (0xEB, 0xEC, 0xED, 0xEE, 0xF3):
                # Ledger TST-22.  The System Loader processes no expression
                # record; the linker resolves them.  This zero-filled one --
                # and for $EE read its width from the origin, reserving
                # nothing -- so an unlinked object flattened silently wrong.
                raise MakeBinError(
                    f"expression record ${op:02X} at {index:#x} in segment "
                    f"'{name}': a load file holds none; link the object first")
            elif op == 0xF5:
                relocs.append(Reloc("reloc", _u16(blob, index + 3), blob[index + 1],
                                     blob[index + 2], _u16(blob, index + 5)))
            elif op == 0xE2:
                relocs.append(Reloc("reloc", _u32(blob, index + 3), blob[index + 1],
                                     blob[index + 2], _u32(blob, index + 7)))
            elif op == 0xF6:
                relocs.append(Reloc("inter", _u16(blob, index + 3), blob[index + 1],
                                     blob[index + 2], _u16(blob, index + 6),
                                     1, blob[index + 5]))
            elif op == 0xE3:
                relocs.append(Reloc("inter", _u32(blob, index + 3), blob[index + 1],
                                     blob[index + 2], _u32(blob, index + 11),
                                     _u16(blob, index + 7), _u16(blob, index + 9)))
            elif op == 0xF7:
                count = _u32(blob, index + 1)
                supers.append(Super(blob[index + 1 + numlen:index + 1 + numlen + count]))
            index += stride

        if len(data) < length:
            data += bytes(length - len(data))
        elif len(data) > length:
            del data[length:]
        segments.append(Segment(name, org, seg_num, data, relocs, supers))
        base += bytecnt
        if base == len(blob):
            break
    if not segments:
        raise MakeBinError(f"{path} contains no segment")
    if base != len(blob) and not (base + 4 <= len(blob) and _u32(blob, base) == 0):
        if base != len(blob):
            raise MakeBinError(f"{path} has {len(blob) - base} trailing byte(s)")
    return segments


def load_orgmap(path: Path) -> dict[str, int]:
    try:
        text = path.read_text(encoding="utf-8")
    except OSError as exc:
        raise MakeBinError(f"cannot read orgmap {path}: {exc}") from exc
    found: dict[str, int] = {}
    for line in text.splitlines():
        part = line.split("#", 1)[0].strip()
        if not part:
            continue
        pieces = part.split()
        if len(pieces) != 2 or not pieces[1].startswith("$"):
            raise MakeBinError(f"orgmap line is not 'name $hex': {line!r}")
        name = pieces[0]
        if name in found:
            raise MakeBinError(f"orgmap names {name} twice")
        found[name] = int(pieces[1][1:], 16)
    return found


def resolve_loads(segments: list[Segment], orgmap: dict[str, int] | None,
                  org_all: int | None, org_named: dict[str, int]) -> dict[int, int]:
    by_seg: dict[int, int] = {}
    for seg in segments:
        if orgmap is not None:
            if seg.name not in orgmap:
                raise MakeBinError(
                    f"segment {seg.name!r} is not in the orgmap")
            load = orgmap[seg.name]
        else:
            load = seg.org
        if org_all is not None:
            load = org_all
        if seg.name in org_named:
            load = org_named[seg.name]
        by_seg[seg.seg_num] = load
    return by_seg


def flatten(seg: Segment, loads: dict[int, int]) -> bytes:
    image = bytearray(seg.image)
    own = loads[seg.seg_num]
    for reloc in seg.relocs:
        if reloc.file_num != 1:
            raise MakeBinError(
                f"interseg file {reloc.file_num} is outside this load file")
        if reloc.kind == "inter":
            if reloc.seg_num not in loads:
                raise MakeBinError(
                    f"interseg target segment {reloc.seg_num} is not in this file")
            base = loads[reloc.seg_num]
        else:
            base = own
        if reloc.offset + reloc.size > len(image):
            raise MakeBinError(
                f"relocation at {reloc.offset:#x} extends past {seg.name}")
        image[reloc.offset:reloc.offset + reloc.size] = apply_value(
            base, reloc.value, reloc.shift, reloc.size)
    for record in seg.supers:
        kind = record.super_type
        for offset in record.offsets:
            if kind in (0x00, 0x01):
                size = 2 if kind == 0x00 else 3
                if offset + 2 > len(image) or offset + size > len(image):
                    raise MakeBinError(f"SUPER ${kind:02X} at {offset:#x} extends past {seg.name}")
                value = int.from_bytes(image[offset:offset + 2], "little")
                image[offset:offset + size] = apply_value(own, value, 0, size)
            elif 0x02 <= kind <= 0x0D:
                file_num = kind - 0x01
                if file_num != 1:
                    raise MakeBinError(f"SUPER ${kind:02X} names file {file_num}")
                if offset + 3 > len(image):
                    raise MakeBinError(f"SUPER ${kind:02X} at {offset:#x} extends past {seg.name}")
                value = int.from_bytes(image[offset:offset + 2], "little")
                target = image[offset + 2]
                if target not in loads:
                    raise MakeBinError(f"SUPER ${kind:02X} target segment {target} is not in this file")
                image[offset:offset + 3] = apply_value(loads[target], value, 0, 3)
            elif 0x0E <= kind <= 0x19:
                target = kind - 0x0D
                if offset + 2 > len(image):
                    raise MakeBinError(f"SUPER ${kind:02X} at {offset:#x} extends past {seg.name}")
                if target not in loads:
                    raise MakeBinError(f"SUPER ${kind:02X} target segment {target} is not in this file")
                value = int.from_bytes(image[offset:offset + 2], "little")
                image[offset:offset + 2] = apply_value(loads[target], value, 0, 2)
            elif 0x1A <= kind <= 0x25:
                target = kind - 0x19
                if offset + 2 > len(image):
                    raise MakeBinError(f"SUPER ${kind:02X} at {offset:#x} extends past {seg.name}")
                if target not in loads:
                    raise MakeBinError(f"SUPER ${kind:02X} target segment {target} is not in this file")
                value = int.from_bytes(image[offset:offset + 2], "little")
                image[offset:offset + 2] = apply_value(loads[target], value, -16, 2)
            else:
                raise MakeBinError(f"unknown SUPER type ${kind:02X}")
    return bytes(image)


def output_path(base: Path, index: int) -> Path:
    """Segment 1 keeps ``base``.  Segment N (N>=2) is ``base.N``."""
    if index == 1:
        return base
    return Path(str(base) + f".{index}")


def build_parser() -> argparse.ArgumentParser:
    # allow_abbrev off and an explicit -org: otherwise argparse reads
    # `-org $800` as `-o rg` and takes `$800` for the input (GSOS61-53).
    parser = argparse.ArgumentParser(description="Split an OMF load file into binaries",
                                     allow_abbrev=False)
    parser.add_argument("-o", "--output", type=Path, help="first segment's output path")
    parser.add_argument("-org", dest="org", help="APW: load address of every segment (ORG=)")
    parser.add_argument("-t", dest="filetype", help="APW: ProDOS file type of the output")
    parser.add_argument("--orgmap", type=Path, help="name $org lines from linkiigs --orgmap")
    parser.add_argument("--expect-segs", type=int, help="require this many segments (exit 2)")
    parser.add_argument("inputs", nargs="*", help="input.omf [output] [ORG=...]")
    return parser


def main(argv: list[str] | None = None) -> int:
    # ORG= tokens are positionals and may follow -o.  A nargs='*'
    # positional is finished once an option has been seen, so the
    # ordinary parser reports those tokens as unrecognized.
    args = build_parser().parse_intermixed_args(argv)
    org_all: int | None = None
    org_named: dict[str, int] = {}
    file_type: int | None = None
    try:
        if args.org is not None:
            org_all = parse_hex(args.org)
        if args.filetype is not None:
            file_type = parse_hex(args.filetype)
            if not 0 <= file_type <= 0xFF:
                raise ValueError(args.filetype)
    except ValueError:
        print("makebiniigs: bad -org or -t value", file=sys.stderr)
        return 2
    files: list[str] = []
    for item in args.inputs:
        if item.startswith("ORG="):
            spec = item[4:]
            if ":" in spec and not spec.startswith("$"):
                name, addr = spec.split(":", 1)
                org_named[name] = parse_hex(addr)
            else:
                org_all = parse_hex(spec)
        else:
            files.append(item)
    if not files:
        print("makebiniigs: missing input file", file=sys.stderr)
        return 2
    source = Path(files[0])
    if args.output is not None:
        destination = args.output
    elif len(files) >= 2:
        destination = Path(files[1])
    else:
        destination = source   # APW: one file, converted in place
    try:
        # Ledger GSOS61-60.  An ExpressLoad file starts with the ~ExpressLoad
        # index segment; it is loader metadata, not part of the program.
        # Apple's Applesoft.rel is ~ExpressLoad + `main`, and MakeBinIIgs
        # made `Applesoft` from `main` alone.  Segment numbers (for
        # intersegment relocation) are kept; only the output numbering skips it.
        segments = [s for s in parse_load_file(source)
                    if s.name.strip().lower() != "~expressload"]
        if args.expect_segs is not None and len(segments) != args.expect_segs:
            raise MakeBinError(
                f"expected {args.expect_segs} segment(s), found {len(segments)}",
                code=2)
        orgmap = load_orgmap(args.orgmap) if args.orgmap else None
        loads = resolve_loads(segments, orgmap, org_all, org_named)
        for index, seg in enumerate(segments, start=1):
            path = output_path(destination, index)
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(flatten(seg, loads))
        if file_type is not None:
            Path(str(destination) + ".rosetta-meta").write_text(json.dumps(
                {"creator": "", "type": file_type, "aux": 0}), encoding="utf-8")
    except MakeBinError as exc:
        print(f"makebiniigs: {exc}", file=sys.stderr)
        return exc.code
    return 0


if __name__ == "__main__":
    sys.exit(main())
