#!/usr/bin/env python3
"""One MPW Make construct.  GSOS61-49.

``--mode`` is suffix, dirmap, define, catenate, duplicate, duplicateiigs,
doubledep, quotednames, setfile, rez, conditional, nowarn, colon, overlay, fill, buildiwem,
or makelib.
Each mode fails while scripts/mpwmake.py is absent or does not implement
that construct.
"""
from __future__ import annotations

import argparse
import json
import subprocess
import sys
import tempfile
from pathlib import Path

from corpus_roundtrip import segment_code

HDR = ("        MACHINE 65816\n"
       "        LONGA   ON\n"
       "        LONGI   ON\n")

F = "\u0192"  # MPW dependency


def run(argv: list[str], cwd: Path) -> subprocess.CompletedProcess[str]:
    return subprocess.run(argv, cwd=cwd, capture_output=True, text=True, timeout=120)


def meta(path: Path) -> dict:
    side = Path(str(path) + ".rosetta-meta")
    if not side.is_file():
        raise AssertionError(f"no file-type sidecar for {path.name}")
    return json.loads(side.read_text(encoding="utf-8"))


def code_bytes(path: Path) -> bytes:
    parsed = segment_code(path)
    if not parsed:
        raise AssertionError(f"no segment code in {path}")
    # asmiigs emits an empty leading segment before the named one.
    chunks = [chunk for _, chunk in parsed if chunk]
    if not chunks:
        raise AssertionError(f"no segment code in {path}")
    return b"".join(chunks)


def invoke(mpw: Path, cwd: Path, target: str, asmiigs: Path | None,
           linkiigs: Path | None = None) -> subprocess.CompletedProcess[str]:
    cmd = [sys.executable, str(mpw), "--file", "Make", "--target", target,
           "--root", str(cwd)]
    if asmiigs is not None:
        cmd.extend(["--asmiigs", str(asmiigs)])
    if linkiigs is not None:
        cmd.extend(["--linkiigs", str(linkiigs)])
    return run(cmd, cwd)


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--mode", required=True)
    parser.add_argument("--mpwmake", type=Path, required=True)
    parser.add_argument("--asmiigs", type=Path)
    parser.add_argument("--linkiigs", type=Path)
    args = parser.parse_args()
    if not args.mpwmake.is_file():
        print(f"FAIL  mpwmake.py exists  {args.mpwmake}")
        return 1

    with tempfile.TemporaryDirectory(prefix=f"mpw-{args.mode}-") as tmp:
        cwd = Path(tmp)
        mode = args.mode
        if mode == "suffix":
            (cwd / "prog.s").write_text(
                HDR + "PROG START\n        DC.B $3C\n        END\n",
                encoding="ascii", newline="\n")
            (cwd / "Make").write_text(
                f".obj {F} .s\n"
                "    asmiigs {depdir}{default}.s -o {targdir}{default}.obj\n",
                encoding="utf-8", newline="\n")
            result = invoke(args.mpwmake, cwd, "prog.obj", args.asmiigs)
            if result.returncode != 0:
                print("FAIL  suffix rule", (result.stderr or result.stdout)[-400:])
                return 1
            got = code_bytes(cwd / "prog.obj")
            if got != bytes([0x3C]):
                print(f"FAIL  suffix rule assembled the source  {got.hex()}")
                return 1
        elif mode == "dirmap":
            (cwd / "src").mkdir()
            (cwd / "src" / "prog.s").write_text(
                HDR + "PROG START\n        DC.B $5A\n        END\n",
                encoding="ascii", newline="\n")
            (cwd / "Make").write_text(
                "Obj = obj:\n"
                "Src = src:\n"
                f"{{Obj}} {F} {{Src}}\n"
                f".obj {F} .s\n"
                "    asmiigs {depdir}{default}.s -o {targdir}{default}.obj\n",
                encoding="utf-8", newline="\n")
            result = invoke(args.mpwmake, cwd, "obj:prog.obj", args.asmiigs)
            if result.returncode != 0:
                print("FAIL  directory map", (result.stderr or result.stdout)[-400:])
                return 1
            got = code_bytes(cwd / "obj" / "prog.obj")
            if got != bytes([0x5A]):
                print(f"FAIL  directory map found src:prog.s  {got.hex()}")
                return 1
        elif mode == "define":
            (cwd / "prog.s").write_text(
                HDR + "PROG START\n        DC.B DEMO\n        END\n",
                encoding="ascii", newline="\n")
            (cwd / "Make").write_text(
                f".obj {F} .s\n"
                "    asmiigs {depdir}{default}.s -o {targdir}{default}.obj -d DEMO=65\n",
                encoding="utf-8", newline="\n")
            result = invoke(args.mpwmake, cwd, "prog.obj", args.asmiigs)
            if result.returncode != 0:
                print("FAIL  -d define", (result.stderr or result.stdout)[-400:])
                return 1
            got = code_bytes(cwd / "prog.obj")
            if got != bytes([65]):
                print(f"FAIL  -d DEMO=65 became an equate  {got.hex()}")
                return 1
        elif mode == "catenate":
            (cwd / "a.txt").write_bytes(b"AAA")
            (cwd / "b.txt").write_bytes(b"BBB")
            (cwd / "c.txt").write_bytes(b"CCC")
            (cwd / "Make").write_text(
                f"out {F} a.txt b.txt c.txt\n"
                "    Catenate a.txt b.txt > out\n"
                "    Catenate c.txt >> out\n",
                encoding="utf-8", newline="\n")
            result = invoke(args.mpwmake, cwd, "out", None)
            if result.returncode != 0 or (cwd / "out").read_bytes() != b"AAABBBCCC":
                print("FAIL  Catenate", (result.stderr or result.stdout)[-300:],
                      (cwd / "out").read_bytes() if (cwd / "out").is_file() else "missing")
                return 1
        elif mode == "duplicate":
            (cwd / "src").write_bytes(b"payload")
            (cwd / "Make").write_text(
                f"dst {F} src\n"
                "    SetFile src -t BIN -c pdos\n"
                "    Duplicate src dst\n",
                encoding="utf-8", newline="\n")
            result = invoke(args.mpwmake, cwd, "dst", None)
            if result.returncode != 0:
                print("FAIL  Duplicate", (result.stderr or result.stdout)[-300:])
                return 1
            try:
                info = meta(cwd / "dst")
            except AssertionError as exc:
                print(f"FAIL  Duplicate preserves the file type  {exc}")
                return 1
            if (cwd / "dst").read_bytes() != b"payload" or info.get("type") != 0x06 or info.get("creator") != "pdos":
                print(f"FAIL  Duplicate preserves bytes and type  {info}")
                return 1
        elif mode == "duplicateiigs":
            # DuplicateIIGS is MPW Duplicate for IIgs files.  The scripts call it as
            #   DuplicateIIGS -y -mac Debug.Init :              (into the current directory)
            #   duplicateiigs -y -m SCSICD.Driver SCSICD.Driver (onto itself)
            #   DuplicateIIGS BASIC.SYSTEM -Mac -Y BASIC.SYSTEM (flags in any order and case)
            # The file bytes and the type sidecar are the whole IIgs identity here, so the
            # Mac-compatible form (-m / -mac) changes nothing; a copy onto the same file is a no-op.
            (cwd / "src").write_bytes(b"payload")
            (cwd / "sub").mkdir()
            (cwd / "sub" / "prog").write_bytes(b"inner")
            (cwd / "Make").write_text(
                f"onto {F} src\n"
                "    SetFile src -t BIN -c pdos\n"
                "    duplicateiigs -y -m src src\n"
                f"copy {F} src\n"
                "    SetFile src -t BIN -c pdos\n"
                "    DuplicateIIGS -y -mac src copy\n"
                f"flags {F} src\n"
                "    DuplicateIIGS src -Mac -Y flagged\n"
                f"intocwd {F}\n"
                "    DuplicateIIGS -y -mac :sub:prog :\n"
                f"guarded {F} src\n"
                "    if {AutoDuplicate} == 1\n"
                "        DuplicateIIGS -y -mac nothere :\n"
                "    End\n"
                f"refuse {F} src\n"
                "    DuplicateIIGS -mac src exists\n"
                f"badflag {F} src\n"
                "    DuplicateIIGS -y -zz src bad\n"
                f"nosrc {F}\n"
                "    DuplicateIIGS -y -mac absent gone\n",
                encoding="utf-8", newline="\n")
            (cwd / "exists").write_bytes(b"old")
            for target in ("onto", "copy", "flags", "intocwd", "guarded"):
                result = invoke(args.mpwmake, cwd, target, None)
                if result.returncode != 0:
                    print(f"FAIL  DuplicateIIGS {target}", (result.stderr or result.stdout)[-300:])
                    return 1
            if (cwd / "src").read_bytes() != b"payload" or meta(cwd / "src").get("type") != 0x06:
                print("FAIL  DuplicateIIGS onto itself keeps the bytes and the type")
                return 1
            if (cwd / "copy").read_bytes() != b"payload" or meta(cwd / "copy").get("creator") != "pdos":
                print("FAIL  DuplicateIIGS copy keeps bytes and the type sidecar")
                return 1
            if (cwd / "flagged").read_bytes() != b"payload":
                print("FAIL  DuplicateIIGS flags in any order and case")
                return 1
            if (cwd / "prog").read_bytes() != b"inner":
                print("FAIL  DuplicateIIGS into ':' (the current directory)")
                return 1
            if (cwd / "nothere").exists():
                print("FAIL  an unset {AutoDuplicate} guard ran its body")
                return 1
            for target, needle in (("refuse", "overwrite"), ("badflag", "-zz"), ("nosrc", "absent")):
                result = invoke(args.mpwmake, cwd, target, None)
                text = (result.stderr or "") + (result.stdout or "")
                if result.returncode == 0 or needle not in text or "MISSING-TOOL" in text:
                    print(f"FAIL  DuplicateIIGS {target} is an error that names {needle}", text[-200:])
                    return 1
            if (cwd / "exists").read_bytes() != b"old":
                print("FAIL  DuplicateIIGS without -y overwrote an existing file")
                return 1
        elif mode == "doubledep":
            # `target \u0192\u0192 deps` is the MPW double dependency: every such rule for a target keeps its own
            # dependencies and commands, and (no timestamps here) each one runs, in file order.  With no
            # dependencies it always runs.  The GS/OS scripts use it as `SCSICD.Driver \u0192\u0192 objs`.
            (cwd / "a.txt").write_bytes(b"A")
            (cwd / "b.txt").write_bytes(b"B")
            (cwd / "Make").write_text(
                f"all {F}{F} a.txt\n"
                "    Catenate a.txt > all.out\n"
                f"all {F}{F} b.txt\n"
                "    Catenate b.txt >> all.out\n"
                f"top {F}{F} mid\n"
                "    Catenate mid > top.out\n"
                f"mid {F} a.txt\n"
                "    Catenate a.txt > mid\n"
                f"always {F}{F}\n"
                "    Catenate b.txt > always.out\n"
                f"missing {F}{F} nope.txt\n"
                "    Catenate a.txt > missing.out\n",
                encoding="utf-8", newline="\n")
            for target in ("all", "top", "always"):
                result = invoke(args.mpwmake, cwd, target, None)
                if result.returncode != 0:
                    print(f"FAIL  double dependency {target}", (result.stderr or result.stdout)[-300:])
                    return 1
            if (cwd / "all.out").read_bytes() != b"AB":
                print("FAIL  both double-dependency rules ran in order", (cwd / "all.out").read_bytes())
                return 1
            if (cwd / "top.out").read_bytes() != b"A":
                print("FAIL  a double-dependency rule builds its dependency first")
                return 1
            if (cwd / "always.out").read_bytes() != b"B":
                print("FAIL  a double-dependency rule with no dependencies always runs")
                return 1
            result = invoke(args.mpwmake, cwd, "missing", None)
            if result.returncode == 0 or "nope.txt" not in (result.stderr or ""):
                print("FAIL  a missing double dependency is an error that names it")
                return 1
        elif mode == "quotednames":
            # A name with blanks is quoted in the rule line too: `'SCSI Driver main' \u0192 'SCSICD.Driver.make'`.
            (cwd / "in put").write_bytes(b"Q")
            (cwd / "Make").write_text(
                f"'out put' {F} 'in put'\n"
                "    Catenate 'in put' > 'out put'\n",
                encoding="utf-8", newline="\n")
            result = invoke(args.mpwmake, cwd, "out put", None)
            if result.returncode != 0 or (cwd / "out put").read_bytes() != b"Q":
                print("FAIL  quoted target and dependency names", (result.stderr or result.stdout)[-300:])
                return 1
        elif mode == "setfile":
            (cwd / "word").write_bytes(b"w")
            (cwd / "hexed").write_bytes(b"h")
            (cwd / "Make").write_text(
                f"word {F}\n"
                "    SetFile word -t S16 -c pdos\n"
                "    SetFile hexed -t $B3 -a $0007\n",
                encoding="utf-8", newline="\n")
            result = invoke(args.mpwmake, cwd, "word", None)
            if result.returncode != 0:
                print("FAIL  SetFile", (result.stderr or result.stdout)[-300:])
                return 1
            try:
                word, hexed = meta(cwd / "word"), meta(cwd / "hexed")
            except AssertionError as exc:
                print(f"FAIL  SetFile wrote a sidecar  {exc}")
                return 1
            if word.get("type") != 0xB3 or word.get("creator") != "pdos":
                print(f"FAIL  SetFile -t S16  {word}")
                return 1
            if hexed.get("type") != 0xB3 or hexed.get("aux") != 7:
                print(f"FAIL  SetFile -t $B3 -a $0007  {hexed}")
                return 1
            (cwd / "cdev").write_bytes(b"d")
            (cwd / "Make").write_text(
                f"cdev {F}\n"
                "    SetFile cdev -t CDEV\n",
                encoding="utf-8", newline="\n")
            result = invoke(args.mpwmake, cwd, "cdev", None)
            if result.returncode != 0:
                print("FAIL  SetFile -t CDEV", (result.stderr or result.stdout)[-300:])
                return 1
            try:
                cdev = meta(cwd / "cdev")
            except AssertionError as exc:
                print(f"FAIL  SetFile -t CDEV wrote a sidecar  {exc}")
                return 1
            if cdev.get("type") != 0xC7:
                print(f"FAIL  CDEV is type $C7  {cdev}")
                return 1
            (cwd / "bad").write_bytes(b"b")
            (cwd / "Make").write_text(
                f"bad {F}\n"
                "    SetFile bad -t START\n",
                encoding="utf-8", newline="\n")
            result = invoke(args.mpwmake, cwd, "bad", None)
            if result.returncode == 0:
                print("FAIL  SetFile -t START was accepted")
                return 1
        elif mode == "rez":
            (cwd / "stamped").write_bytes(b"x")
            (cwd / "plain").write_bytes(b"y")
            (cwd / "Make").write_text(
                f"stamped {F}\n"
                '    echo "foo" | rez -o stamped -m -c pdos -t $70f90007\n'
                "    rez -o plain -m -c pdos -t $70f90000\n",
                encoding="utf-8", newline="\n")
            result = invoke(args.mpwmake, cwd, "stamped", None)
            if result.returncode != 0:
                print("FAIL  Rez type stamp", (result.stderr or result.stdout)[-300:])
                return 1
            try:
                stamped, plain = meta(cwd / "stamped"), meta(cwd / "plain")
            except AssertionError as exc:
                print(f"FAIL  Rez stamp wrote a sidecar  {exc}")
                return 1
            if stamped.get("creator") != "pdos" or stamped.get("type") != 0xF9 or stamped.get("aux") != 7:
                print(f"FAIL  $70f90007 is type $F9 aux $0007  {stamped}")
                return 1
            if plain.get("type") != 0xF9 or plain.get("aux") != 0:
                print(f"FAIL  $70f90000 is type $F9 aux $0000  {plain}")
                return 1
        elif mode == "conditional":
            (cwd / "yes.txt").write_bytes(b"YES")
            (cwd / "no.txt").write_bytes(b"NO")
            (cwd / "inner.txt").write_bytes(b"IN")
            (cwd / "skip.txt").write_bytes(b"SKIP")
            (cwd / "Make").write_text(
                "Flag = 0\n"
                "Inner = 1\n"
                f"out {F}\n"
                "    If {Flag} == 1\n"
                "        Catenate yes.txt > out\n"
                "        If {Inner} == 1\n"
                "            Catenate inner.txt >> out\n"
                "        End\n"
                "    Else\n"
                "        Catenate no.txt > out\n"
                "        If {Inner} == 1\n"
                "            Catenate inner.txt >> out\n"
                "        Else\n"
                "            Catenate skip.txt >> out\n"
                "        End\n"
                "    End\n"
                f"missing {F}\n"
                '    If {NotSet} == 1 || "{AlsoMissing}"\n'
                "        Catenate yes.txt > missing\n"
                "    Else\n"
                "        Catenate no.txt > missing\n"
                "    End\n",
                encoding="utf-8", newline="\n")
            result = invoke(args.mpwmake, cwd, "out", None)
            got = (cwd / "out").read_bytes() if (cwd / "out").is_file() else b""
            if result.returncode != 0 or got != b"NOIN":
                print("FAIL  If/Else/End took the wrong branch",
                      (result.stderr or result.stdout)[-400:], got)
                return 1
            result = invoke(args.mpwmake, cwd, "missing", None)
            got = (cwd / "missing").read_bytes() if (cwd / "missing").is_file() else b""
            if result.returncode != 0 or got != b"NO":
                print("FAIL  an unset {Name} is false",
                      (result.stderr or result.stdout)[-300:], got)
                return 1
        elif mode == "nowarn":
            import mpwmake
            driver = mpwmake.Driver(mpwmake.Makefile(), cwd, args.asmiigs,
                                    None, cwd / "makebiniigs.py")
            translated = driver.translate_asm(
                ["Asmiigs", "prog.s", "-o", "prog.obj", "nowarn"])
            if any(Path(arg).name.lower() == "nowarn" for arg in translated):
                print(f"FAIL  nowarn is not an input file  {translated}")
                return 1
            (cwd / "prog.s").write_text(
                HDR + "PROG START\n        DC.B $11\n        END\n",
                encoding="ascii", newline="\n")
            (cwd / "Make").write_text(
                f"prog.obj {F} prog.s\n"
                "    Asmiigs prog.s -o prog.obj nowarn\n",
                encoding="utf-8", newline="\n")
            result = invoke(args.mpwmake, cwd, "prog.obj", args.asmiigs)
            if result.returncode != 0:
                print("FAIL  nowarn is not an input file",
                      (result.stderr or result.stdout)[-400:])
                return 1
            got = code_bytes(cwd / "prog.obj")
            if got != bytes([0x11]):
                print(f"FAIL  nowarn recipe assembled the source  {got.hex()}")
                return 1
        elif mode == "colon":
            desk = cwd / "GSToolbox" / "Desk"
            patch3 = cwd / "GSToolbox" / "Patch" / "Patch3"
            desk.mkdir(parents=True)
            patch3.mkdir(parents=True)
            (desk / "keep.s").write_text(
                HDR + "PROG START\n        DC.B $21\n        END\n",
                encoding="ascii", newline="\n")
            (patch3 / "Make").write_text(
                f"keep.obj {F}\n"
                "    asmiigs :::Desk:keep.s -o keep.obj\n",
                encoding="utf-8", newline="\n")
            result = invoke(args.mpwmake, patch3, "keep.obj", args.asmiigs)
            obj = patch3 / "keep.obj"
            if result.returncode != 0 or not obj.is_file():
                print("FAIL  :::Desk:keep.s is two parents up",
                      (result.stderr or result.stdout)[-400:])
                return 1
            got = code_bytes(obj)
            if got != bytes([0x21]):
                print(f"FAIL  colon parent path assembled Desk/keep.s  {got.hex()}")
                return 1
            toolbox = cwd / "GSToolbox"
            (toolbox / "Make").write_text(
                f"keep.obj {F}\n"
                "    asmiigs Desk:keep.s -o keep.obj\n",
                encoding="utf-8", newline="\n")
            result = invoke(args.mpwmake, toolbox, "keep.obj", args.asmiigs)
            obj = toolbox / "keep.obj"
            if result.returncode != 0 or not obj.is_file():
                print("FAIL  Desk:keep.s stays a child, not a parent",
                      (result.stderr or result.stdout)[-400:])
                return 1
            got = code_bytes(obj)
            if got != bytes([0x21]):
                print(f"FAIL  Desk:keep.s assembled the child  {got.hex()}")
                return 1
        elif mode == "overlay":
            (cwd / "frag").write_bytes(b"AB")
            (cwd / "base").write_bytes(b"xxxx")
            (cwd / "short").write_bytes(b"Z")
            (cwd / "Make").write_text(
                f"out {F}\n"
                "    OverlayIIGS frag base -a $1\n"
                "    OverlayIIGS frag short -a $3\n"
                "    Catenate base short > out\n",
                encoding="utf-8", newline="\n")
            result = invoke(args.mpwmake, cwd, "out", None)
            got = (cwd / "out").read_bytes() if (cwd / "out").is_file() else b""
            if result.returncode != 0 or got != b"xABx" + b"Z\x00\x00AB":
                print("FAIL  OverlayIIGS", (result.stderr or result.stdout)[-300:], got)
                return 1
        elif mode == "fill":
            (cwd / "short.bin").write_bytes(b"ABCD")
            (cwd / "Make").write_text(
                f"done {F}\n"
                "    FillIIGS rom.fe\n"
                "    FillIIGS short.bin -s $8\n"
                "    FillIIGS fresh.bin -c -s $4\n"
                "    Catenate fresh.bin > done\n",
                encoding="utf-8", newline="\n")
            result = invoke(args.mpwmake, cwd, "done", None)
            rom = (cwd / "rom.fe").read_bytes() if (cwd / "rom.fe").is_file() else b""
            short = (cwd / "short.bin").read_bytes() if (cwd / "short.bin").is_file() else b""
            fresh = (cwd / "fresh.bin").read_bytes() if (cwd / "fresh.bin").is_file() else b""
            if (result.returncode != 0 or len(rom) != 0x10000 or any(rom)
                    or short != b"ABCD" + bytes(4) or fresh != bytes(4)):
                print("FAIL  FillIIGS", (result.stderr or result.stdout)[-300:],
                      len(rom), short, fresh)
                return 1
        elif mode == "buildiwem":
            (cwd / "demo.src").write_bytes(b"% note\n( hello )\nsetfont now\n")
            (cwd / "Make").write_text(
                f"demo {F} demo.src\n"
                "    BuildIWEm demo.src\n",
                encoding="utf-8", newline="\n")
            result = invoke(args.mpwmake, cwd, "demo", None)
            got = (cwd / "demo").read_bytes() if (cwd / "demo").is_file() else b""
            # GSOS61-74: the MPW editor writes Mac returns.  Apple's shipped
            # SYSTEM/DRIVERS/IWEM ends its 302 lines with CR, not LF.
            expect = (b'%!PS-Adobe-2.0\r%%BeginProcSet "IWEM"\r'
                      b"( hello )setfont\r%%Begin ExitServer\rnow\r"
                      b"\r\r%%End ExitServer\r%%EndProcSet \r")
            if result.returncode != 0 or got != expect:
                print("FAIL  BuildIWEm", (result.stderr or result.stdout)[-300:], got)
                return 1
        elif mode == "makelib":
            (cwd / "lib.s").write_text(
                "        LONGA ON\n"
                "LIBSEG  START\n"
                "        EXPORT libfn\n"
                "libfn   LDA #$0042\n"
                "        RTL\n"
                "        END\n",
                encoding="ascii", newline="\n")
            (cwd / "prog.s").write_text(
                "        LONGA ON\n"
                "MAIN    START\n"
                "        IMPORT libfn\n"
                "        JSL libfn\n"
                "        RTL\n"
                "        END\n",
                encoding="ascii", newline="\n")
            (cwd / "Make").write_text(
                f"out {F} lib.s prog.s\n"
                "    asmiigs lib.s -o lib.obj\n"
                "    asmiigs prog.s -o prog.obj\n"
                "    MakeLibIIGS -l my.lib -r lib.obj\n"
                "    linkiigs prog.obj -o out -L . -l my -v\n",
                encoding="utf-8", newline="\n")
            result = invoke(args.mpwmake, cwd, "out", args.asmiigs, args.linkiigs)
            text = (result.stdout or "") + (result.stderr or "")
            linked = (cwd / "out").read_bytes() if (cwd / "out").is_file() else b""
            # A successful tool's transcript is not the make status.  The
            # member's LDA #$0042 / RTL in the linked image is the pull.
            if (result.returncode != 0 or not (cwd / "my.lib").is_file()
                    or b"\xA9\x42\x00\x6B" not in linked):
                print("FAIL  MakeLibIIGS", text[-500:],
                      "lib" if (cwd / "my.lib").is_file() else "no-lib",
                      linked.hex()[-80:])
                return 1
        else:
            print(f"FAIL  unknown mode {mode}")
            return 1

    print(f"PASS  mpwmake {args.mode}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
