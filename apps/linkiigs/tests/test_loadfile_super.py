#!/usr/bin/env python3
"""Load-file SUPER packing.  Orchard 6.1 plan item GSOS61-44.

Shipped PRO.FST carries three SUPER ($F7) records and no cRELOC.  The
linker used to write one cRELOC per site, including the ExpressLoad
RelocDict (the 39,140-byte file).  A load file packs a class from one
patchable site up (LNK-36; it was two).  Object files stay individual records.

The oracle is the System Loader, not the file size:

  * cRELOC/RELOC replace the field with (load address + value), shifted.
  * SUPER adds the load address to the 16-bit word already in the image
    (type $01 still reads only that word, then writes 3 bytes).
  * An interseg SUPER adds the target segment's load address.

A second load segment without ``-org`` is the case where the image bytes
and the cRELOC value differ.  Packing must store the segment-relative
value.  File size is never asserted.
"""
from __future__ import annotations

import argparse
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

HDR = ("        MACHINE 65816\n"
       "        LONGA   ON\n"
       "        LONGI   ON\n")

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    text = f"  {'PASS' if ok else 'FAIL'}  {label}"
    if detail:
        text += f"   {detail}"
    print(text)
    if not ok:
        failures.append(label)


def run(exe: Path, args: list[str], cwd: Path) -> subprocess.CompletedProcess[str]:
    return subprocess.run([str(exe), *args], cwd=cwd, capture_output=True,
                          text=True, timeout=120)


def assemble(asm: Path, cwd: Path, name: str, source: str) -> bool:
    (cwd / name).write_text(source)
    stem = name[:-2] if name.endswith(".s") else name
    result = run(asm, [name, "-o", stem + ".omf"], cwd)
    if result.returncode != 0:
        check(f"assemble {name}", False, (result.stdout + result.stderr)[-400:])
        return False
    return True


def link(linkiigs: Path, cwd: Path, args: list[str]) -> subprocess.CompletedProcess[str]:
    return run(linkiigs, args, cwd)


class Rec:
    def __init__(self, kind: str, **kw):
        self.kind = kind
        self.__dict__.update(kw)


class Seg:
    def __init__(self, name: str, kind: int, org: int, segnum: int, data: bytes,
                 recs: list[Rec], opcodes: set[int]):
        self.name = name
        self.kind = kind
        self.org = org
        self.segnum = segnum
        self.data = data
        self.recs = recs
        self.opcodes = opcodes

    def supers(self) -> list[Rec]:
        return [r for r in self.recs if r.kind == "super"]

    def individuals(self) -> list[Rec]:
        return [r for r in self.recs if r.kind in ("creloc", "reloc", "cinter", "inter")]


def _skip_global(raw: bytes, pos: int) -> int:
    nlen = raw[pos + 1]
    marker = raw[pos + 2 + nlen]
    if (65 <= marker <= 90) or (97 <= marker <= 122):
        return pos + 7 + nlen
    return pos + 6 + nlen


def decode_super(payload: bytes) -> tuple[int, list[int]]:
    """payload is the SUPER length field: type byte plus page list."""
    if not payload:
        raise AssertionError("empty SUPER")
    super_type = payload[0]
    offsets: list[int] = []
    pos = 1
    page = 0
    end = len(payload)
    while pos < end:
        count = payload[pos]
        pos += 1
        if count & 0x80:
            page += count & 0x7F
            continue
        n = count + 1
        if pos + n > end:
            raise AssertionError("SUPER page list truncated")
        for _ in range(n):
            offsets.append(page * 256 + payload[pos])
            pos += 1
        page += 1
    return super_type, offsets


def walk(path: Path) -> list[Seg]:
    raw = path.read_bytes()
    out: list[Seg] = []
    at = 0
    while at + 44 <= len(raw):
        size = struct.unpack_from("<I", raw, at)[0]
        if size < 48 or at + size > len(raw):
            raise AssertionError(f"bad segment BYTECNT {size} at {at}")
        kind = struct.unpack_from("<H", raw, at + 0x14)[0]
        org = struct.unpack_from("<I", raw, at + 0x18)[0]
        segnum = struct.unpack_from("<H", raw, at + 0x22)[0]
        name_at, data_at = struct.unpack_from("<HH", raw, at + 40)
        name_at += at + 10
        nlen = raw[name_at]
        name = raw[name_at + 1:name_at + 1 + nlen].decode("latin-1")
        pos = at + data_at
        end = at + size
        data = bytearray()
        recs: list[Rec] = []
        opcodes: set[int] = set()
        while pos < end:
            op = raw[pos]
            opcodes.add(op)
            if op == 0x00:
                break
            if op <= 0xDF:
                data.extend(raw[pos + 1:pos + 1 + op])
                pos += 1 + op
            elif op == 0xF2:
                count = struct.unpack_from("<I", raw, pos + 1)[0]
                data.extend(raw[pos + 5:pos + 5 + count])
                pos += 5 + count
            elif op == 0xF1:
                count = struct.unpack_from("<I", raw, pos + 1)[0]
                data.extend(bytes(count))
                pos += 5
            elif op == 0xF5:
                sz, sh, off, val = struct.unpack_from("<BBHH", raw, pos + 1)
                recs.append(Rec("creloc", size=sz, shift=_signed(sh),
                                offset=off, value=val))
                pos += 7
            elif op == 0xE2:
                sz, sh = raw[pos + 1], raw[pos + 2]
                off, val = struct.unpack_from("<II", raw, pos + 3)
                recs.append(Rec("reloc", size=sz, shift=_signed(sh),
                                offset=off, value=val))
                pos += 11
            elif op == 0xF6:
                sz, sh, off, sn, so = struct.unpack_from("<BBHBH", raw, pos + 1)
                recs.append(Rec("cinter", size=sz, shift=_signed(sh), offset=off,
                                file=1, seg=sn, segoff=so))
                pos += 8
            elif op == 0xE3:
                sz, sh = raw[pos + 1], raw[pos + 2]
                off, fn, sn, so = struct.unpack_from("<IHHI", raw, pos + 3)
                recs.append(Rec("inter", size=sz, shift=_signed(sh), offset=off,
                                file=fn, seg=sn, segoff=so))
                pos += 15
            elif op == 0xF7:
                plen = struct.unpack_from("<I", raw, pos + 1)[0]
                payload = raw[pos + 5:pos + 5 + plen]
                if len(payload) != plen:
                    raise AssertionError("SUPER truncated")
                st, offs = decode_super(payload)
                recs.append(Rec("super", super_type=st, offsets=offs))
                pos += 5 + plen
            elif op == 0xE6:
                pos = _skip_global(raw, pos)
            elif op == 0xE7:
                pos += 2 + raw[pos + 1] + 9
            elif op == 0xEB:
                pos += 2 + raw[pos + 1]
            elif op == 0xF4:
                pos += 2 + raw[pos + 1] + 4
            else:
                raise AssertionError(f"unhandled record ${op:02X} in {name}")
        out.append(Seg(name, kind, org, segnum, bytes(data), recs, opcodes))
        at += size
    if at != len(raw):
        raise AssertionError(f"segments ended at {at}, file is {len(raw)}")
    return out


def _signed(shift: int) -> int:
    return shift - 256 if shift >= 128 else shift


def field(addr: int, size: int) -> bytes:
    return (addr & ((1 << (8 * size)) - 1)).to_bytes(size, "little")


def apply_shift(base: int, value: int, shift: int, size: int) -> bytes:
    patch = (base + value) & 0xFFFFFFFF
    if shift == 0:
        pass
    elif shift in (-16, 0xF0):
        patch = (patch >> 16) & 0xFFFF
    else:
        raise AssertionError(f"unmodelled shift {shift}")
    mask = (1 << (8 * size)) - 1
    return (patch & mask).to_bytes(size, "little")


def load_image(seg: Seg, base: int, seg_bases: dict[int, int]) -> bytearray:
    """Apply records the way the System Loader does.  SUPER reads the image
    word first; cRELOC ignores the bytes that were in the file."""
    image = bytearray(seg.data)
    for rec in seg.recs:
        if rec.kind in ("creloc", "reloc"):
            blob = apply_shift(base, rec.value, rec.shift, rec.size)
            image[rec.offset:rec.offset + rec.size] = blob
        elif rec.kind in ("cinter", "inter"):
            blob = apply_shift(seg_bases[rec.seg], rec.segoff, rec.shift, rec.size)
            image[rec.offset:rec.offset + rec.size] = blob
        elif rec.kind == "super":
            st = rec.super_type
            for off in rec.offsets:
                if st in (0, 1):
                    value = int.from_bytes(image[off:off + 2], "little")
                    size = 2 if st == 0 else 3
                    image[off:off + size] = apply_shift(base, value, 0, size)
                elif 0x02 <= st <= 0x0D:
                    segoff = int.from_bytes(image[off:off + 2], "little")
                    segn = image[off + 2]
                    image[off:off + 3] = apply_shift(seg_bases[segn], segoff, 0, 3)
                elif 0x0E <= st <= 0x19:
                    segoff = int.from_bytes(image[off:off + 2], "little")
                    segn = st - 0x0D
                    image[off:off + 2] = apply_shift(seg_bases[segn], segoff, 0, 2)
                elif 0x1A <= st <= 0x25:
                    segoff = int.from_bytes(image[off:off + 2], "little")
                    segn = st - 0x19
                    image[off:off + 2] = apply_shift(seg_bases[segn], segoff, -16, 2)
                else:
                    raise AssertionError(f"unknown SUPER type ${st:02X}")
    return image


def super_map(seg: Seg) -> dict[int, list[int]]:
    out: dict[int, list[int]] = {}
    for rec in seg.supers():
        out.setdefault(rec.super_type, []).extend(rec.offsets)
    return out


def stored_words(seg: Seg, offsets: list[int]) -> list[int]:
    return [int.from_bytes(seg.data[o:o + 2], "little") for o in offsets]


def dc_words(n: int, label: str = "T") -> str:
    lines = [f"        DC.W {label}{i}" for i in range(n)]
    lines += [f"{label}{i}   DC.B ${i + 1:02X}" for i in range(n)]
    return "\n".join(lines) + "\n"


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--asmiigs", required=True)
    parser.add_argument("--linkiigs", required=True)
    args = parser.parse_args()
    asm = Path(args.asmiigs)
    linkiigs = Path(args.linkiigs)
    if not asm.exists() or not linkiigs.exists():
        print("FAIL: tool missing")
        return 1

    cwd = Path(tempfile.mkdtemp(prefix="gsos61-44-"))
    print(f"work {cwd}")

    two = HDR + "A START\n" + dc_words(2) + "        END\n"
    one = HDR + "A START\n        DC.W Only\nOnly    DC.B $11\n        END\n"
    # Eight DC.W then eight DC.A, then their targets.  W0 is at offset 40.
    both_lines = ["A       START"]
    for i in range(8):
        both_lines.append(f"        DC.W W{i}")
    for i in range(8):
        both_lines.append(f"        DC.A A{i}")
    for i in range(8):
        both_lines.append(f"W{i}     DC.B ${i + 1:02X}")
    for i in range(8):
        both_lines.append(f"A{i}     DC.B ${0x40 + i:02X}")
    both_lines.append("        END")
    both = HDR + "\n".join(both_lines) + "\n"

    mixed = HDR + """
A       START
        PEA ^Mark
        DC.W Mark
        DC.W Mark
        DC.W Mark
        DC.W Mark
        DC.W Mark
        DC.W Mark
        DC.W Mark
        DC.W Mark
        DC.L Mark
Mark    DC.B $5A
        END
"""
    one_pad = HDR + "ONE START\n" + "".join(
        f"        DC.B ${i:02X}\n" for i in range(40)) + "        END\n"
    two_seg = HDR + "TWO START\n" + dc_words(2) + "        END\n"
    calls = HDR + """
A       START
        JSL Far
        JSL Far
        JSL Far
        JSL Far
        JSL Far
        JSL Far
        JSL Far
        JSL Far
        PEA ^Far
        PEA ^Far
        RTL
        END
"""
    far = HDR + """
B       START
        DC.B $99
        EXPORT Far
Far     ANOP
        RTL
        END
"""
    one_jsl = HDR + """
A       START
        JSL Far
        RTL
        END
"""
    express = HDR + "BODY START\n" + dc_words(8) + "        END\n"
    spill_lines = ["BODY    START", "T       ANOP"]
    spill_lines += ["        DC.W T"] * 4096
    spill_lines.append("        END")
    spill = HDR + "\n".join(spill_lines) + "\n"

    sources = {
        "two.s": two, "one.s": one, "both.s": both, "mixed.s": mixed,
        "onepad.s": one_pad, "twoseg.s": two_seg, "calls.s": calls,
        "far.s": far, "onejsl.s": one_jsl, "express.s": express,
        "spill.s": spill,
    }
    for name, source in sources.items():
        if not assemble(asm, cwd, name, source):
            print(f"\n{len(failures)} failed")
            return 1

    # --- 1. two sites pack; one site does not --------------------------------
    result = link(linkiigs, cwd, ["--load-file", "two.omf", "-o", "two.s16"])
    check("two DC.W load file links", result.returncode == 0,
          (result.stderr or result.stdout).strip()[:200])
    if result.returncode == 0:
        seg = walk(cwd / "two.s16")[0]
        sm = super_map(seg)
        check("two DC.W become one SUPER type $00",
              list(sm) == [0] and len(sm[0]) == 2 and not seg.individuals(),
              {f"${k:02X}": v for k, v in sm.items()})
        if 0 in sm:
            check("stored words are the relative targets 4 and 5",
                  stored_words(seg, sm[0]) == [4, 5], stored_words(seg, sm[0]))
            loaded = load_image(seg, 0x09ABC0, {seg.segnum: 0x09ABC0})
            check("loaded at $09ABC0 is base+target",
                  loaded[0:2] == field(0x09ABC4, 2)
                  and loaded[2:4] == field(0x09ABC5, 2),
                  loaded[:4].hex())

    result = link(linkiigs, cwd, ["--load-file", "one.omf", "-o", "one.s16"])
    check("one DC.W load file links", result.returncode == 0)
    if result.returncode == 0:
        seg = walk(cwd / "one.s16")[0]
        # LNK-36: MPW LinkIIGS packs even one site (54 one-site SUPERs shipped).
        sm = super_map(seg)
        check("one site packs as a one-site SUPER RELOC2 (LNK-36)",
              list(sm) == [0] and len(sm[0]) == 1 and not seg.individuals(),
              f"supers={ {k: len(v) for k, v in sm.items()} }")

    # --- 3. both widths, and -apw --------------------------------------------
    for label, extra, out in (
            ("--load-file", ["--load-file"], "both.s16"),
            ("-apw", ["-apw"], "both.apw")):
        result = link(linkiigs, cwd, [*extra, "both.omf", "-o", out])
        check(f"{label} both-widths links", result.returncode == 0,
              (result.stderr or result.stdout).strip()[:200])
        if result.returncode != 0:
            continue
        segs = walk(cwd / out)
        check(f"{label} is one segment, not ExpressLoad",
              len(segs) == 1 and segs[0].name != "~ExpressLoad")
        seg = segs[0]
        sm = super_map(seg)
        check(f"{label} emits SUPER $00 and $01 together",
              set(sm) == {0, 1} and len(sm.get(0, [])) == 8
              and len(sm.get(1, [])) == 8 and not seg.individuals(),
              {f"${k:02X}": len(v) for k, v in sm.items()})
        if set(sm) == {0, 1}:
            base = 0x09ABC0
            loaded = load_image(seg, base, {seg.segnum: base})
            # 8*DC.W (16) + 8*DC.A (24) = 40; W0 is at 40, A0 at 48.
            expect = bytearray(seg.data)
            for i in range(8):
                expect[2 * i:2 * i + 2] = field(base + 40 + i, 2)
                expect[16 + 3 * i:16 + 3 * i + 3] = field(base + 48 + i, 3)
            check(f"{label} loaded image matches base+target",
                  loaded == expect, loaded[:20].hex())

    # --- 4. object file is not packed ----------------------------------------
    result = link(linkiigs, cwd, ["both.omf", "-o", "both.omf.out"])
    check("object link succeeds", result.returncode == 0,
          (result.stderr or result.stdout).strip()[:200])
    if result.returncode == 0:
        seg = walk(cwd / "both.omf.out")[0]
        check("without --load-file there is no SUPER",
              0xF7 not in seg.opcodes, sorted(f"${op:02X}" for op in seg.opcodes))

    # --- 5. second segment, no -org ------------------------------------------
    result = link(linkiigs, cwd, [
        "--load-file", "-lseg", "ONE", "onepad.omf",
        "-lseg", "TWO", "twoseg.omf", "-o", "multi.s16"])
    check("two load segments link", result.returncode == 0,
          (result.stderr or result.stdout).strip()[:240])
    if result.returncode == 0:
        segs = {s.name: s for s in walk(cwd / "multi.s16")}
        two_s = segs.get("TWO")
        check("TWO is present", two_s is not None, list(segs))
        if two_s is not None:
            sm = super_map(two_s)
            words = stored_words(two_s, sm.get(0, []))
            check("TWO stores relative 4 and 5, not the link-wide address",
                  list(sm) == [0] and words == [4, 5],
                  f"words={words} data={two_s.data[:8].hex()}")
            loaded = load_image(two_s, 0x09ABC0, {two_s.segnum: 0x09ABC0})
            check("TWO loaded at $09ABC0 is $ABC4/$ABC5",
                  loaded[0:2] == field(0x09ABC4, 2)
                  and loaded[2:4] == field(0x09ABC5, 2),
                  loaded[:4].hex())

    # --- 6. -org is not baked into the displacement --------------------------
    result = link(linkiigs, cwd, [
        "--load-file", "-lseg", "BODY", "-org", "$012000", "two.omf",
        "-o", "org.s16"])
    check("-org load file links", result.returncode == 0,
          (result.stderr or result.stdout).strip()[:200])
    if result.returncode == 0:
        seg = walk(cwd / "org.s16")[0]
        sm = super_map(seg)
        words = stored_words(seg, sm.get(0, []))
        check("header ORG is $012000 and the stored words stay relative",
              seg.org == 0x012000 and words == [4, 5],
              f"org=${seg.org:06X} words={words}")
        for base in (0x012000, 0x09ABC0):
            loaded = load_image(seg, base, {seg.segnum: base})
            check(f"load at ${base:06X} is base+relative",
                  loaded[0:2] == field(base + 4, 2)
                  and loaded[2:4] == field(base + 5, 2),
                  loaded[:4].hex())

    # --- 7. size 4 and same-segment bank stay individual ---------------------
    result = link(linkiigs, cwd, ["--load-file", "mixed.omf", "-o", "mixed.s16"])
    check("mixed load file links", result.returncode == 0,
          (result.stderr or result.stdout).strip()[:200])
    if result.returncode == 0:
        seg = walk(cwd / "mixed.s16")[0]
        sm = super_map(seg)
        indiv = seg.individuals()
        # LNK-32 + LNK-36: the lone DC.L is a one-site RELOC3 ($01) and the lone
        # same-segment PEA ^ a one-site 2-byte shift -16 interseg to its own
        # segment ($19+segnum); nothing stays individual.
        check("eight DC.W pack; DC.L and PEA ^ are one-site SUPERs",
              sorted(sm) == [0, 1, 0x19 + seg.segnum] and len(sm[0]) == 8
              and len(sm[1]) == 1 and len(sm[0x19 + seg.segnum]) == 1 and not indiv,
              f"supers={ {k: len(v) for k, v in sm.items()} } "
              f"indiv={[(r.kind, r.size, r.shift) for r in indiv]}")
        base = 0x09ABC0
        loaded = load_image(seg, base, {seg.segnum: base})
        ok = True
        for rec in indiv:
            blob = apply_shift(base, rec.value, rec.shift, rec.size)
            ok = ok and loaded[rec.offset:rec.offset + rec.size] == blob
        if 0 in sm:
            for off, word in zip(sm[0], stored_words(seg, sm[0])):
                ok = ok and loaded[off:off + 2] == field(base + word, 2)
        for st in (1, 0x19 + seg.segnum):
            for off in sm.get(st, []):
                ok = ok and loaded[off:off + (3 if st == 1 else 2)] == (
                    field(base + int.from_bytes(seg.data[off:off + 2], "little"), 3) if st == 1
                    else apply_shift(base, int.from_bytes(seg.data[off:off + 2], "little"), -16, 2))
        check("mixed loaded bytes follow Common_Reloc", ok, loaded[:24].hex())

    # --- 8. interseg SUPER ---------------------------------------------------
    result = link(linkiigs, cwd, [
        "--load-file", "-lseg", "A", "calls.omf", "-lseg", "B", "far.omf",
        "-o", "calls.s16"])
    check("cross-segment calls link", result.returncode == 0,
          (result.stderr or result.stdout).strip()[:240])
    if result.returncode == 0:
        segs = {s.name: s for s in walk(cwd / "calls.s16")}
        a, b = segs.get("A"), segs.get("B")
        check("A and B both present", a is not None and b is not None, list(segs))
        if a is not None and b is not None:
            sm = super_map(a)
            bnum = b.segnum
            # Ledger ASM-64.  `^` is the bank, as it is for the same-segment
            # `PEA ^Mark` in section 7.  This read "(not the bank type)" and
            # wanted the low word loaded: `calls.s` leaves Far undeclared, and
            # asmiigs used to drop the -16 shift from an undeclared name's
            # record -- the defect, recorded as the expectation.
            jsl_type, pea_type = 0x02, 0x19 + bnum
            check("eight JSL pack as file-1 SUPER $02 and two PEA ^Far as "
                  f"type ${pea_type:02X} (the bank type)",
                  sm.get(jsl_type) and len(sm[jsl_type]) == 8
                  and sm.get(pea_type) and len(sm[pea_type]) == 2
                  and (0x0D + bnum) not in sm
                  and not a.individuals(),
                  {f"${k:02X}": v for k, v in sm.items()})
            if jsl_type in sm:
                patches = [a.data[o:o + 3] for o in sm[jsl_type]]
                check("JSL patch is [segoff 1][seg B]",
                      all(p == bytes([1, 0, bnum]) for p in patches),
                      [p.hex() for p in patches])
            if pea_type in sm:
                # the field holds the unshifted offset; the record's shift
                # is what makes the loader store the bank
                check("PEA ^Far stores Far's offset for the loader to shift",
                      stored_words(a, sm[pea_type]) == [1, 1],
                      stored_words(a, sm[pea_type]))
            bases = {a.segnum: 0x031000, bnum: 0x09ABC0}
            loaded = load_image(a, bases[a.segnum], bases)
            jsl_ok = all(loaded[1 + 4 * i:4 + 4 * i] == bytes([0xC1, 0xAB, 0x09])
                         for i in range(8))
            # two PEA follow the eight JSL (32 bytes): operands at 33 and 36.
            pea_ok = (loaded[33:35] == (0x09ABC1 >> 16).to_bytes(2, "little")
                      and loaded[36:38] == (0x09ABC1 >> 16).to_bytes(2, "little"))
            check("loaded JSL is B's base+$1 and PEA ^ is its bank",
                  jsl_ok and pea_ok, loaded[:40].hex())

    result = link(linkiigs, cwd, [
        "--load-file", "-lseg", "A", "onejsl.omf", "-lseg", "B", "far.omf",
        "-o", "onejsl.s16"])
    check("one JSL links", result.returncode == 0)
    if result.returncode == 0:
        a = {s.name: s for s in walk(cwd / "onejsl.s16")}["A"]
        sm = super_map(a)
        check("one interseg packs as a one-site SUPER INTERSEG1 (LNK-36)",
              list(sm) == [2] and len(sm[2]) == 1 and not a.individuals(),
              f"supers={ {k: len(v) for k, v in sm.items()} }")

    # --- 9. ExpressLoad dictionary is the measured path ----------------------
    result = link(linkiigs, cwd, ["--load-file", "-E", "express.omf", "-o", "ex.s16"])
    check("ExpressLoad link succeeds", result.returncode == 0,
          (result.stderr or result.stdout).strip()[:200])
    if result.returncode == 0:
        segs = walk(cwd / "ex.s16")
        check("ExpressLoad index plus a code segment",
              len(segs) >= 2 and segs[0].name == "~ExpressLoad",
              [(s.segnum, s.name) for s in segs])
        code = [s for s in segs if s.name != "~ExpressLoad"]
        if code:
            sm = super_map(code[0])
            check("ExpressLoad code segment packs eight DC.W as SUPER $00",
                  list(sm) == [0] and len(sm[0]) == 8 and not code[0].individuals(),
                  {f"${k:02X}": len(v) for k, v in sm.items()})
            base = 0x09ABC0
            loaded = load_image(code[0], base, {code[0].segnum: base})
            # T0 is at offset 16 (eight DC.W), then one byte each.
            expect_ok = all(
                loaded[2 * i:2 * i + 2] == field(base + 16 + i, 2)
                for i in range(8))
            check("ExpressLoad image loads as base+target", expect_ok,
                  loaded[:16].hex())

    # --- 10. a 4096-site class keeps every site --------------------------------
    # Ledger LNK-43: the SUPER body is no longer capped at 4,096 bytes, so all
    # 4096 sites land in SUPER records (it spilled ~120 to single cRELOC before).
    result = link(linkiigs, cwd, ["--load-file", "spill.omf", "-o", "spill.s16"])
    check("4096-site load file links", result.returncode == 0,
          (result.stderr or result.stdout).strip()[:200])
    if result.returncode == 0:
        seg = walk(cwd / "spill.s16")[0]
        super_offs = [o for rec in seg.supers() for o in rec.offsets]
        indiv_offs = [r.offset for r in seg.individuals()]
        all_offs = super_offs + indiv_offs
        check("SUPER records hold all 4096 sites, no single record (LNK-43)",
              seg.supers() and not seg.individuals()
              and len(all_offs) == 4096 and len(set(all_offs)) == 4096
              and set(all_offs) == set(range(0, 8192, 2)),
              f"super={len(super_offs)} indiv={len(indiv_offs)} "
              f"types={sorted(super_map(seg))}")
        loaded = load_image(seg, 0x012345, {seg.segnum: 0x012345})
        want = (0x2345).to_bytes(2, "little")
        bad = next((o for o in range(0, 8192, 2) if loaded[o:o + 2] != want), None)
        check("every spilled and packed site loads as $2345", bad is None,
              f"first bad offset {bad}")

    # --- 11. --verify on an ORG-0 dense load file ----------------------------
    result = link(linkiigs, cwd, ["--verify", str(cwd / "two.s16")])
    check("--verify accepts the ORG-0 SUPER load file", result.returncode == 0,
          (result.stderr or result.stdout).strip()[:200])

    print(f"\n{len(failures)} failed")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
