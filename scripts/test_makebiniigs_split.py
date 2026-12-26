#!/usr/bin/env python3
"""MakeBinIIGS split and load-time relocation.  GSOS61-49.

A load file becomes one binary per segment: ``out``, ``out.2``, ...
cRELOC replaces the field with (segment ORG + record value), truncated
to the field width.  SUPER reads the 16-bit word already in the image
and adds the load address (type $01 still writes 3 bytes, so the bank
survives).  An interseg SUPER adds the target segment's ORG.

ORG 0 is that origin.  A missing orgmap name is an error.  There is no
silent $2000.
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


def run(argv: list[str], cwd: Path) -> subprocess.CompletedProcess[str]:
    return subprocess.run(argv, cwd=cwd, capture_output=True, text=True, timeout=120)


def assemble(asm: Path, cwd: Path, name: str, source: str) -> bool:
    (cwd / name).write_text(source, encoding="ascii", newline="\n")
    stem = name[:-2]
    result = run([str(asm), name, "-o", stem + ".omf"], cwd)
    if result.returncode != 0:
        check(f"assemble {name}", False, (result.stdout + result.stderr)[-400:])
        return False
    return True


def link(linkiigs: Path, cwd: Path, args: list[str]) -> bool:
    result = run([str(linkiigs), *args], cwd)
    if result.returncode != 0:
        check("link " + args[-1], False, (result.stderr or result.stdout).strip()[:400])
        return False
    return True


def makebin(py: str, script: Path, cwd: Path, args: list[str]) -> subprocess.CompletedProcess[str]:
    return run([py, str(script), *args], cwd)


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--asmiigs", type=Path, required=True)
    parser.add_argument("--linkiigs", type=Path, required=True)
    parser.add_argument("--makebin", type=Path, required=True)
    parser.add_argument("--mpwmake", type=Path, required=True)
    args = parser.parse_args()
    if not args.makebin.is_file():
        check("makebiniigs.py exists", False, str(args.makebin))
        print(f"\n{len(failures)} failure(s)")
        return 1

    with tempfile.TemporaryDirectory(prefix="makebin-") as tmp:
        cwd = Path(tmp)
        sources = {
            "a.s": HDR + "A START\n        DC.W HERE\nHERE    DC.B $11\n        END\n",
            "b.s": HDR + "B START\n        DC.B $22\n        END\n",
            "sup.s": HDR + (
                "S START\n"
                "        DC.W W0\n        DC.W W1\n"
                "        DC.A P0\n        DC.A P1\n"
                "W0      DC.B $01\nW1      DC.B $02\n"
                "P0      DC.B $03\nP1      DC.B $04\n"
                "        END\n"
            ),
            "pea.s": HDR + (
                "A START\n        PEA ^Far\n        PEA ^Far\n        RTL\n        END\n"
            ),
            "far.s": HDR + (
                "B START\n        DC.B $99\n        EXPORT Far\n"
                "Far     ANOP\n        RTL\n        END\n"
            ),
            "z.s": HDR + "Z START\n        DC.W HERE\nHERE    DC.B $11\n        END\n",
        }
        if not all(assemble(args.asmiigs, cwd, name, src) for name, src in sources.items()):
            print(f"\n{len(failures)} failure(s)")
            return 1

        if not link(args.linkiigs, cwd, [
            "--load-file",
            "-lseg", "SegA", "-org", "$021000", "a.omf",
            "-lseg", "SegB", "-org", "$032000", "b.omf",
            "--orgmap", "split.map", "-o", "split.omf",
        ]):
            print(f"\n{len(failures)} failure(s)")
            return 1
        split = makebin(sys.executable, args.makebin, cwd, [
            "split.omf", "-o", "out", "--orgmap", "split.map",
        ])
        check("split exits 0", split.returncode == 0,
              (split.stderr or split.stdout).strip()[:300])
        out, out2 = cwd / "out", cwd / "out.2"
        if split.returncode == 0:
            check("first segment is unsuffixed and the second is .2",
                  out.is_file() and out2.is_file() and not (cwd / "out.1").exists()
                  and not (cwd / "out.3").exists())
            # DC.W HERE is value 2.  Size 2 keeps the low word of ORG+2.
            check("cRELOC adds the segment ORG",
                  out.read_bytes() == bytes([0x02, 0x10, 0x11]),
                  out.read_bytes().hex() if out.is_file() else "missing")
            check("second segment is its own file",
                  out2.read_bytes() == bytes([0x22]),
                  out2.read_bytes().hex() if out2.is_file() else "missing")
        (cwd / "force.map").write_text(
            "SegA $051100\nSegB $032000\n", encoding="ascii", newline="\n")
        forced = makebin(sys.executable, args.makebin, cwd, [
            "split.omf", "-o", "forced", "--orgmap", "force.map",
        ])
        check("orgmap replaces the header ORG", forced.returncode == 0,
              (forced.stderr or "").strip()[:200])
        if forced.returncode == 0:
            got = (cwd / "forced").read_bytes()
            check("the orgmap address is the one that was added",
                  got == bytes([0x02, 0x11, 0x11]), got.hex())

        if not link(args.linkiigs, cwd, [
            "--load-file", "-lseg", "Sup", "-org", "$021000", "sup.omf",
            "-o", "sup.omf",
        ]):
            print(f"\n{len(failures)} failure(s)")
            return 1
        sup = makebin(sys.executable, args.makebin, cwd, ["sup.omf", "-o", "sup.bin"])
        check("SUPER segment flattens from the header ORG", sup.returncode == 0,
              (sup.stderr or sup.stdout).strip()[:300])
        if sup.returncode == 0:
            got = (cwd / "sup.bin").read_bytes()
            # W0/W1 at 10/11, P0/P1 at 12/13.  $00 writes 2, $01 writes 3.
            # $021000+12 is $02100C, stored little-endian as 0C 10 02.
            want = bytes([
                0x0A, 0x10, 0x0B, 0x10,
                0x0C, 0x10, 0x02, 0x0D, 0x10, 0x02,
                0x01, 0x02, 0x03, 0x04,
            ])
            check("SUPER $00 and $01 add ORG, and $01 keeps the bank",
                  got == want, got.hex())

        if not link(args.linkiigs, cwd, [
            "--load-file",
            "-lseg", "SegA", "-org", "$021000", "pea.omf",
            "-lseg", "SegB", "-org", "$032000", "far.omf",
            "-o", "pea.omf",
        ]):
            print(f"\n{len(failures)} failure(s)")
            return 1
        pea = makebin(sys.executable, args.makebin, cwd, ["pea.omf", "-o", "pea.bin"])
        check("interseg SUPER flattens", pea.returncode == 0,
              (pea.stderr or pea.stdout).strip()[:300])
        if pea.returncode == 0:
            got = (cwd / "pea.bin").read_bytes()
            # Far is at offset 1 of SegB ($032000); `^` is its bank, $03.
            # Ledger ASM-64: this wanted the low word ($2001), which is what
            # asmiigs produced when it dropped the -16 shift from an
            # undeclared name's record -- pea.s never IMPORTs Far.
            want = bytes([0xF4, 0x03, 0x00, 0xF4, 0x03, 0x00, 0x6B])
            check("SUPER interseg adds the target segment ORG",
                  got == want, got.hex())

        if not link(args.linkiigs, cwd, [
            "--load-file", "-o", "zero.omf", "z.omf",
        ]):
            print(f"\n{len(failures)} failure(s)")
            return 1
        zero = makebin(sys.executable, args.makebin, cwd, ["zero.omf", "-o", "zero.bin"])
        check("header ORG 0 flattens", zero.returncode == 0,
              (zero.stderr or zero.stdout).strip()[:200])
        if zero.returncode == 0:
            got = (cwd / "zero.bin").read_bytes()
            check("ORG 0 is not replaced with $2000",
                  got == bytes([0x02, 0x00, 0x11]), got.hex())

        (cwd / "only-a.map").write_text("SegA $021000\n", encoding="ascii", newline="\n")
        missing = makebin(sys.executable, args.makebin, cwd, [
            "split.omf", "-o", "miss", "--orgmap", "only-a.map",
        ])
        check("a segment missing from the orgmap is an error", missing.returncode != 0)

        over = makebin(sys.executable, args.makebin, cwd, [
            "split.omf", "-o", "over", "--orgmap", "split.map", "--expect-segs", "3",
        ])
        check("expect-segs mismatch exits 2", over.returncode == 2, str(over.returncode))

        overridden = makebin(sys.executable, args.makebin, cwd, [
            "split.omf", "-o", "ovr", "ORG=SegA:$040100",
        ])
        check("ORG=name overrides the header", overridden.returncode == 0,
              (overridden.stderr or "").strip()[:200])
        if overridden.returncode == 0:
            got = (cwd / "ovr").read_bytes()
            check("named ORG is the address that was added",
                  got[:3] == bytes([0x02, 0x01, 0x11]), got.hex())

        raw = bytearray((cwd / "zero.omf").read_bytes())
        if len(raw) > 0x0F:
            raw[0x0F] = 1
            (cwd / "badver.omf").write_bytes(raw)
            bad = makebin(sys.executable, args.makebin, cwd, ["badver.omf", "-o", "bad.bin"])
            check("version other than 2 is rejected", bad.returncode != 0)
        else:
            check("version other than 2 is rejected", False, "object too small")

        (cwd / "short.omf").write_bytes(b"")
        empty = makebin(sys.executable, args.makebin, cwd, ["short.omf", "-o", "empty.bin"])
        check("empty input is rejected", empty.returncode != 0)

        chopped = bytearray((cwd / "zero.omf").read_bytes())
        struct.pack_into("<I", chopped, 0, 0x00FFFFFF)
        (cwd / "trunc.omf").write_bytes(chopped)
        trunc = makebin(sys.executable, args.makebin, cwd, ["trunc.omf", "-o", "trunc.bin"])
        check("truncated BYTECNT is rejected", trunc.returncode != 0)

        if args.mpwmake.is_file() and split.returncode == 0:
            (cwd / "Make").write_text(
                "flat \u0192 split.omf\n"
                "    MakeBinIIGS split.omf -o flat --orgmap split.map\n",
                encoding="utf-8", newline="\n")
            dispatched = run([
                sys.executable, str(args.mpwmake),
                "--file", "Make", "--target", "flat", "--root", str(cwd),
                "--makebin", str(args.makebin),
            ], cwd)
            check("mpwmake dispatches MakeBinIIGS", dispatched.returncode == 0,
                  (dispatched.stderr or dispatched.stdout).strip()[:300])
            if dispatched.returncode == 0:
                check("dispatched split matches the direct split",
                      (cwd / "flat").read_bytes() == out.read_bytes()
                      and (cwd / "flat.2").read_bytes() == out2.read_bytes())
        else:
            check("mpwmake dispatches MakeBinIIGS", False, "script or split missing")

    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
