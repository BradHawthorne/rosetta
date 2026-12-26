#!/usr/bin/env python3
"""MPW LinkIIGS load-segment options.  Orchard 6.1 plan item GSOS61-43.

Apple's make scripts (GS.OS/MakeFiles/make.p8, GSToolbox/ROM/MakeFile,
GSToolbox/QD/makefile, GSToolbox/Sys.Resources/makefile, Scripts/linkOS)
pass forms linkiigs did not implement:

    -lseg:$3000 main
    -lseg:$2000 INIT
    -lseg:dynamic PopUpProc
    -lseg:Dynamic PREPFILE
    -lseg:code:nospecial:static Launcher
    -lseg RAM1 -org $000200
    -lseg bankFE -org $FE0000
    linkiigs file.obj -org $d742 -o out
    linkiigs -apw -o scm.lnk

Hex kinds were already accepted.  A named kind was rejected as a number,
``-org`` was read as ``-o`` (the address became an input filename), and
``-apw`` was an unknown ``-a``.  With no ``--segname`` and no ``-lseg``,
the one output segment was named ``~LINKED`` rather than the first input
segment that contains data.

Each mode is its own CTest.  Unknown kind and origin spellings must fail
with a diagnostic that names the bad text.  SUPER-record packing is
GSOS61-44 and is not asserted here.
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

LO = HDR + """
LO      START
        dc.l mark
mark    dc.w $1111
        END
"""

HI = HDR + """
HI      START
        dc.l mark
mark    dc.w $2222
        END
"""

MAIN_DYN = HDR + """
Main    PROC
        IMPORT  Dyn
        JSL     Dyn
        RTL
        ENDP
        END
"""

DYN = HDR + """
DynSeg  PROC
        DS      40
        EXPORT  Dyn
Dyn     ANOP
        LDA     #$0007
        RTL
        ENDP
        END
"""

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    text = f"  {'PASS' if ok else 'FAIL'}  {label}"
    if detail:
        text += f"   {detail}"
    print(text)
    if not ok:
        failures.append(label)


def run(exe: Path, *args: str, cwd: Path) -> subprocess.CompletedProcess[str]:
    return subprocess.run([str(exe), *args], cwd=cwd, capture_output=True,
                          text=True, timeout=60)


class Seg:
    def __init__(self, name: str, kind: int, org: int, data: bytes,
                 relocs: list[tuple[int, int, int]], opcodes: set[int]):
        self.name = name
        self.kind = kind
        self.org = org
        self.data = data
        self.relocs = relocs  # (offset, size, value)
        self.opcodes = opcodes


def walk(path: Path) -> list[Seg]:
    raw = path.read_bytes()
    out: list[Seg] = []
    at = 0
    while at < len(raw):
        size = struct.unpack_from("<I", raw, at)[0]
        if size < 48 or at + size > len(raw):
            raise AssertionError(f"bad segment BYTECNT {size} at {at}")
        kind = struct.unpack_from("<H", raw, at + 0x14)[0]
        org = struct.unpack_from("<I", raw, at + 0x18)[0]
        name_at, data_at = struct.unpack_from("<HH", raw, at + 40)
        name_at += at + 10
        nlen = raw[name_at]
        name = raw[name_at + 1:name_at + 1 + nlen].decode("ascii")
        pos = at + data_at
        end = at + size
        data = bytearray()
        relocs: list[tuple[int, int, int]] = []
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
                sz, _sh, off, val = struct.unpack_from("<BBHH", raw, pos + 1)
                relocs.append((off, sz, val))
                pos += 7
            elif op == 0xE2:
                sz = raw[pos + 1]
                off, val = struct.unpack_from("<II", raw, pos + 3)
                relocs.append((off, sz, val))
                pos += 11
            elif op == 0xF6:
                pos += 8
            elif op == 0xE3:
                pos += 15
            elif op == 0xF7:
                # LNK-36: SUPER packs even one site.  RELOC2/RELOC3 sites become
                # (offset, size, displacement in the image) like a cRELOC.
                count = struct.unpack_from("<I", raw, pos + 1)[0]
                stype = raw[pos + 5]
                body, i, page = raw[pos + 6:pos + 5 + count], 0, 0
                while i < len(body):
                    c = body[i]
                    if c & 0x80:
                        page += c & 0x7F
                        i += 1
                        continue
                    for b in body[i + 1:i + 2 + c]:
                        off = page * 256 + b
                        if stype in (0, 1):
                            relocs.append((off, 2 if stype == 0 else 3,
                                           struct.unpack_from("<H", data, off)[0]))
                    page += 1
                    i += 2 + c
                pos += 5 + count
            elif op == 0xE6:
                # Two layouts follow the name (L65-03).  An ASCII type byte
                # is the house form (type, private, value24).  Anything else
                # is the format form (length16, type, private).
                nlen = raw[pos + 1]
                marker = raw[pos + 2 + nlen]
                if (65 <= marker <= 90) or (97 <= marker <= 122):
                    pos += 7 + nlen
                else:
                    pos += 6 + nlen
            elif op == 0xE7:
                pos += 2 + raw[pos + 1] + 9
            elif op == 0xEB:
                pos += 2 + raw[pos + 1]
            elif op == 0xF4:
                pos += 2 + raw[pos + 1] + 4
            else:
                raise AssertionError(f"unhandled record ${op:02X} in {name}")
        out.append(Seg(name, kind, org, bytes(data), relocs, opcodes))
        at += size
    if at != len(raw):
        raise AssertionError("segments did not cover the file")
    return out


def loaded(seg: Seg) -> bytes:
    """Place the segment at its header ORG the way the System Loader does:
    each relocation adds the load address to a field that already holds the
    segment-relative target."""
    data = bytearray(seg.data)
    for off, size, value in seg.relocs:
        if size == 0 or off + size > len(data):
            raise AssertionError(f"reloc off=${off:X} size={size} past {seg.name}")
        raw = int.from_bytes(data[off:off + size], "little")
        if raw != value:
            raise AssertionError(
                f"{seg.name} patch at ${off:X} is ${raw:X}, reloc value ${value:X}")
        mask = (1 << (8 * size)) - 1
        data[off:off + size] = ((raw + seg.org) & mask).to_bytes(size, "little")
    return bytes(data)


def assemble(asm: Path, cwd: Path, name: str, source: str) -> None:
    (cwd / name).write_text(source)
    stem = name[:-2] if name.endswith(".s") else name
    result = run(asm, name, "-o", stem + ".omf", cwd=cwd)
    if result.returncode != 0:
        print(result.stdout + result.stderr)
        raise SystemExit(f"assemble {name} failed")


def link(linkiigs: Path, cwd: Path, args: list[str]) -> subprocess.CompletedProcess[str]:
    return run(linkiigs, *args, cwd=cwd)


def mode_kind(asm: Path, linkiigs: Path, cwd: Path) -> None:
    assemble(asm, cwd, "pay.s", LO)
    assemble(asm, cwd, "main.s", MAIN_DYN)
    assemble(asm, cwd, "dyn.s", DYN)
    cases = [
        (["-lseg:$3000", "MAIN", "pay.omf", "-o", "k3000.omf"], "MAIN", 0x3000),
        (["-lseg:$2000", "INIT", "pay.omf", "-o", "k2000.omf"], "INIT", 0x2000),
        (["-lseg:dynamic", "PopUp", "pay.omf", "-o", "kdyn.omf"], "PopUp", 0x8000),
        (["-lseg:Dynamic", "PREP", "pay.omf", "-o", "kdyn2.omf"], "PREP", 0x8000),
        # LNK-39: `static` sets no bit.  Apple's Sys.Resources Launcher, linked
        # with -lseg:code:nospecial:static, has KIND $1000 (rCodeResource $07FF0001).
        (["-lseg:code:nospecial:static", "Launcher", "pay.omf", "-o", "kname.omf"],
         "Launcher", 0x1000),
        (["-lseg:CODE:NoSpecial:Static", "Launcher", "pay.omf", "-o", "kname2.omf"],
         "Launcher", 0x1000),
        (["-lseg:code:static", "Launcher", "pay.omf", "-o", "kname3.omf"], "Launcher", 0x0000),
    ]
    for args, name, kind in cases:
        result = link(linkiigs, cwd, args)
        check(" ".join(args[:2]) + " links", result.returncode == 0,
              (result.stderr or result.stdout).strip().splitlines()[:2])
        if result.returncode != 0:
            continue
        segs = walk(cwd / args[args.index("-o") + 1])
        body = [s for s in segs if s.name != "~JumpTable"]
        check(f"{name} kind ${kind:04X}",
              len(body) == 1 and body[0].name == name and body[0].kind == kind,
              [(s.name, f"${s.kind:04X}") for s in segs])
        if body and body[0].relocs:
            image = loaded(body[0])
            check(f"{name} loaded image keeps the word",
                  image[4:6] == b"\x11\x11", image[:8].hex())

    bad = link(linkiigs, cwd, ["-lseg:nope", "X", "pay.omf", "-o", "bad.omf"])
    err = bad.stderr + bad.stdout
    check("unknown kind fails",
          bad.returncode != 0 and "unknown" in err.lower() and "nope" in err,
          err.strip()[:180])
    both = link(linkiigs, cwd, ["-lseg:code:data", "X", "pay.omf", "-o", "bad2.omf"])
    err = both.stderr + both.stdout
    check("two segment types fail",
          both.returncode != 0 and "second segment type" in err and "data" in err,
          err.strip()[:180])

    result = link(linkiigs, cwd, ["--load-file", "-lseg", "MAIN", "main.omf",
                                  "-lseg:dynamic", "DYN", "dyn.omf", "-o", "jt.omf"])
    check(":dynamic cross-segment link", result.returncode == 0,
          (result.stderr or result.stdout).strip().splitlines()[:3])
    if result.returncode == 0:
        segs = walk(cwd / "jt.omf")
        dyn = [s for s in segs if s.name == "DYN"]
        jt = [s for s in segs if s.name == "~JumpTable"]
        check("DYN is kind $8000 and a ~JumpTable was built",
              len(dyn) == 1 and dyn[0].kind == 0x8000 and len(jt) == 1,
              [(s.name, f"${s.kind:04X}") for s in segs])


def mode_org(asm: Path, linkiigs: Path, cwd: Path) -> None:
    assemble(asm, cwd, "lo.s", LO)
    assemble(asm, cwd, "hi.s", HI)
    result = link(linkiigs, cwd, [
        "-lseg", "LO", "-org", "$2000", "lo.omf",
        "-lseg", "HI", "-org", "$FFC100", "hi.omf",
        "-o", "orgs.omf"])
    check("per-lseg -org links", result.returncode == 0,
          (result.stderr or result.stdout).strip().splitlines()[:3])
    if result.returncode == 0:
        segs = {s.name: s for s in walk(cwd / "orgs.omf")}
        check("LO ORG $2000 and HI ORG $FFC100",
              segs.get("LO") and segs["LO"].org == 0x2000
              and segs.get("HI") and segs["HI"].org == 0xFFC100,
              {n: f"${s.org:06X}" for n, s in segs.items()})
        if "LO" in segs and "HI" in segs:
            lo, hi = loaded(segs["LO"]), loaded(segs["HI"])
            check("LO loads at $2000 (long is $2004, word $1111)",
                  lo[:6] == bytes.fromhex("04200000 1111"), lo[:6].hex())
            check("HI loads at $FFC100 (long is $FFC104, word $2222)",
                  hi[:6] == bytes.fromhex("04C1FF00 2222"), hi[:6].hex())

    # make.p8: the object comes first and -org is a single-segment origin.
    result = link(linkiigs, cwd, ["lo.omf", "-org", "$d742", "-o", "clock.omf"])
    check("bare -org after the object links", result.returncode == 0,
          (result.stderr or result.stdout).strip().splitlines()[:3])
    if result.returncode == 0:
        segs = walk(cwd / "clock.omf")
        check("single segment ORG $D742",
              len(segs) == 1 and segs[0].org == 0xD742, 
              [(s.name, f"${s.org:06X}") for s in segs])
        if len(segs) == 1 and segs[0].relocs:
            image = loaded(segs[0])
            check("single segment loads at $D742",
                  image[:4] == bytes.fromhex("46D70000"), image[:4].hex())

    bad = link(linkiigs, cwd, ["lo.omf", "-org", "zz", "-o", "bad.omf"])
    err = bad.stderr + bad.stdout
    check("bad -org fails as an origin, not a filename",
          bad.returncode != 0 and "-org" in err and "zz" in err
          and "Cannot read input file" not in err, err.strip()[:180])
    clash = link(linkiigs, cwd, ["-lseg", "LO", "-org", "$2000", "-org", "$3000",
                                 "lo.omf", "-o", "clash.omf"])
    err = clash.stderr + clash.stdout
    check("two origins on one segment fail",
          clash.returncode != 0 and "2000" in err.upper() and "3000" in err.upper()
          and "Cannot read input file" not in err, err.strip()[:180])


def mode_apw(asm: Path, linkiigs: Path, cwd: Path) -> None:
    assemble(asm, cwd, "lo.s", LO)
    result = link(linkiigs, cwd, ["-apw", "--segname", "APWSEG", "lo.omf", "-o", "apw.omf"])
    check("-apw links", result.returncode == 0,
          (result.stderr or result.stdout).strip().splitlines()[:3])
    if result.returncode == 0:
        segs = walk(cwd / "apw.omf")
        check("-apw is one OMF segment, not ~ExpressLoad",
              len(segs) == 1 and segs[0].name == "APWSEG"
              and all(s.name != "~ExpressLoad" for s in segs),
              [(s.name, f"${s.kind:04X}") for s in segs])
        if segs:
            check("-apw load file has no GLOBAL/ENTRY/EXPR",
                  not (segs[0].opcodes & {0xE6, 0xF4, 0xEB}),
                  sorted(f"${op:02X}" for op in segs[0].opcodes))
            check("-apw keeps the segment body",
                  segs[0].data[4:6] == b"\x11\x11", segs[0].data[:8].hex())
    express = link(linkiigs, cwd, ["-E", "--segname", "APWSEG", "lo.omf", "-o", "el.omf"])
    check("-E still writes ~ExpressLoad",
          express.returncode == 0
          and any(s.name == "~ExpressLoad" for s in walk(cwd / "el.omf")),
          (express.stderr or express.stdout).strip()[:120])
    after = link(linkiigs, cwd, ["-E", "-apw", "--segname", "APWSEG", "lo.omf", "-o", "after.omf"])
    check("-apw after -E suppresses ExpressLoad",
          after.returncode == 0
          and not any(s.name == "~ExpressLoad" for s in walk(cwd / "after.omf")))


def mode_name(asm: Path, linkiigs: Path, cwd: Path) -> None:
    assemble(asm, cwd, "lo.s", LO)
    assemble(asm, cwd, "hi.s", HI)
    result = link(linkiigs, cwd, ["lo.omf", "-o", "def.omf"])
    check("default link", result.returncode == 0,
          (result.stderr or result.stdout).strip().splitlines()[:2])
    if result.returncode == 0:
        segs = walk(cwd / "def.omf")
        check("default name is the first segment with data",
              len(segs) == 1 and segs[0].name == "LO",
              [s.name for s in segs])
    keep = link(linkiigs, cwd, ["--segname", "KEEP", "lo.omf", "-o", "keep.omf"])
    check("--segname still wins",
          keep.returncode == 0 and walk(cwd / "keep.omf")[0].name == "KEEP")
    both = link(linkiigs, cwd, ["hi.omf", "lo.omf", "-o", "both.omf"])
    check("first file's segment names the output",
          both.returncode == 0 and walk(cwd / "both.omf")[0].name == "HI",
          [s.name for s in walk(cwd / "both.omf")] if both.returncode == 0 else "")
    custom = link(linkiigs, cwd, ["-lseg", "CUSTOM", "lo.omf", "-o", "custom.omf"])
    check("-lseg name is the load-segment name",
          custom.returncode == 0 and walk(cwd / "custom.omf")[0].name == "CUSTOM")


MODES = {
    "kind": mode_kind,
    "org": mode_org,
    "apw": mode_apw,
    "name": mode_name,
}


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--asmiigs", type=Path, required=True)
    parser.add_argument("--linkiigs", type=Path, required=True)
    parser.add_argument("--mode", choices=sorted(MODES), required=True)
    args = parser.parse_args()
    asm, lnk = args.asmiigs.resolve(), args.linkiigs.resolve()
    with tempfile.TemporaryDirectory(prefix=f"mpw-link-{args.mode}-") as td:
        MODES[args.mode](asm, lnk, Path(td))
    if failures:
        print(f"FAIL {args.mode}: {len(failures)} check(s)")
        return 1
    print(f"ok {args.mode}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
