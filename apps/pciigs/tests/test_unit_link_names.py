#!/usr/bin/env python3
"""What a pciigs unit exports, how it lays records out, and how `uses` finds units.

Ledger P-iface (GSOS61-106).  The four MPW Pascal products of GS/OS 6.0.1 (SetStart, GSCalc,
FindFileGS, Teach) stopped before their link step on these:

  PC-packed       `packed record` byte subranges took a word each (TimeRec.weekDay at +14,
                  not +7); a packed field of 0..255 is one byte.
  PC-sym-offsets  an imported variant record lost its overlap; `.sym` format 4 writes each
                  field's offset (`name@off`).
  PC-uses-order   a record field whose type comes from a unit used LATER stayed unbound
                  (TextEdit's TEStyle.styleFontID before Fonts); names rebind after `uses`.
  PC-unit-source  `uses CDEVIntF` with no CDEVIntF.sym but CDEVIntF.p beside the source:
                  the unit is compiled first (as MPW's Make rules would have).
  PC-nested-names Teach's uMenu nests a HitOne in two routines: two segments of one name;
                  a nested name that clashes is emitted as NAME~2.
  PC-private      a nested routine, or one declared only in a unit's implementation, is not
                  exported: uWindow and uImport both define MyFilterProc and MyDialogHook.
  PC-J            `{$J+}` makes the global variables declared under it external
                  (PutDialog640/GetDialog640, defined in MacRez.asm).
  PC-forward-use  a field typed T after `^T` but before T's declaration took the size-0
                  placeholder (the generated Rect's topLeft and botRight both at 0); refused.
"""
import os
import re
import subprocess
import sys
import tempfile

PC = os.environ.get("PCIIGS_BIN")
ASM = os.environ.get("ASMIIGS_BIN")
LNK = os.environ.get("LINKIIGS_BIN")
failures = []


def check(label, ok, detail=""):
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + ("" if ok else f"   {detail}"))
    if not ok:
        failures.append(label)


def write(d, name, text):
    p = os.path.join(d, name)
    with open(p, "w", newline="\n") as f:
        f.write(text)
    return p


def pc(d, src, out):
    r = subprocess.run([PC, "-I", d, "-o", os.path.join(d, out), os.path.join(d, src)],
                       capture_output=True, text=True, cwd=d)
    return r.returncode, r.stdout + r.stderr


UA = """unit UA;
interface
type PR = packed record a: 0..255; b: 0..255; c: integer end;
     VR = record case integer of 0: (lo, hi: integer); 1: (whole: longint) end;
var g: PR;
procedure Pub;
implementation
{$J+}
var ext1: integer;
{$J-}
var own1: integer;
procedure Hidden;
  procedure Inner; begin own1 := 1 end;
begin Inner end;
procedure Pub;
  procedure Inner; begin ext1 := 2 end;
begin Hidden; Inner end;
end.
"""

UF = """unit UF;
interface
type FID = packed record fam: integer; style: 0..255; size: 0..255 end;
implementation
end.
"""
UT = """unit UT;
interface
uses UF;
type TS = record f: FID; x: integer end;
implementation
end.
"""
PROG_ORDER = """program PO;
uses UT, UF;
var t: TS;
begin
  t.f.size := 12;
  t.x := t.f.fam
end.
"""

UZ = """unit UZ;
interface
function Twice(n: integer): integer;
implementation
function Twice(n: integer): integer; begin Twice := n + n end;
end.
"""
PROG_SRC = """program PS;
uses UZ;
var k: integer;
begin k := Twice(3) end.
"""

UR = """unit UR;
interface
type QP = ^Q;
     R = record p: Q; z: integer end;
     Q = record a, b: integer end;
implementation
end.
"""
UR_OK = UR.replace("     R = record p: Q; z: integer end;\n", "").replace(
    "implementation", "type R = record p: Q; z: integer; n: QP end;\nimplementation")

UP1 = """unit UP1;
interface
procedure One;
implementation
procedure Helper; begin end;
procedure One; begin Helper end;
end.
"""
UP2 = """unit UP2;
interface
procedure Two;
implementation
procedure Helper; begin end;
procedure Two; begin Helper end;
end.
"""


def main():
    if not PC or not os.path.exists(PC):
        print("PCIIGS_BIN not set")
        return 77
    with tempfile.TemporaryDirectory() as td:
        # ---- one unit: layout, .sym, names, exports ----
        write(td, "UA.p", UA)
        rc, out = pc(td, "UA.p", "UA.s")
        check("UA compiles", rc == 0, out[-300:])
        sym = open(os.path.join(td, "UA.sym")).read() if rc == 0 else ""
        s = open(os.path.join(td, "UA.s")).read() if rc == 0 else ""
        check("PC-packed: PR is 4 bytes (a, b one byte each)", "TYPE;PR;rec;4;" in sym, sym)
        check("PC-packed: a@0 b@1 c@2", re.search(r"REC;PR;a@0:[^;]*;b@1:[^;]*;c@2:", sym) is not None, sym)
        check("PC-sym-offsets: the variant arm overlaps (whole@0)", "whole@0:" in sym and "hi@2:" in sym, sym)
        check("PC-sym-offsets: the format is 5 (4 added offsets, 5 TOOL/PRODOS)", sym.startswith("PCSYM;5"), sym[:20])
        check("PC-nested-names: the two Inner routines get distinct names",
              re.search(r"^Inner PROC", s, re.M) is not None and re.search(r"^Inner~2 PROC", s, re.M) is not None)
        check("PC-nested-names: Pub calls its own Inner", "JSL Inner~2" in s)
        check("PC-private: the interface routine is exported", re.search(r"EXPORT Pub\s*\n\s*Pub PROC", s) is not None)
        check("PC-private: implementation-only and nested routines are not",
              not re.search(r"EXPORT (Hidden|Inner)", s))
        check("PC-J: a {$J+} variable has no storage here", not re.search(r"^ext1\s+DS", s, re.M))
        check("PC-J: {$J-} ends it", re.search(r"^own1\s+DS 2", s, re.M) is not None)
        if ASM and os.path.exists(ASM) and rc == 0:
            r = subprocess.run([ASM, os.path.join(td, "UA.s"), "-o", os.path.join(td, "UA.obj")],
                               capture_output=True, text=True)
            check("UA.s assembles (no duplicate segment)", r.returncode == 0, (r.stdout + r.stderr)[-300:])

        # ---- uses order ----
        for n, t in (("UF.p", UF), ("UT.p", UT), ("PO.p", PROG_ORDER)):
            write(td, n, t)
        rc1, o1 = pc(td, "UF.p", "UF.s")
        rc2, o2 = pc(td, "UT.p", "UT.s")
        rc3, o3 = pc(td, "PO.p", "PO.s")
        check("PC-uses-order: a field typed from a unit used later binds",
              rc1 == 0 and rc2 == 0 and rc3 == 0, (o1 + o2 + o3)[-300:])

        # ---- unit from source ----
        sd = os.path.join(td, "src")
        os.mkdir(sd)
        write(sd, "uz.p", UZ)             # file-name case differs from the unit name
        write(sd, "PS.p", PROG_SRC)
        rc, out = pc(sd, "PS.p", "PS.s")
        check("PC-unit-source: `uses UZ` compiles uz.p when there is no UZ.sym", rc == 0, out[-300:])
        check("PC-unit-source: the unit's .sym is written beside the output",
              any(f.lower() == "uz.sym" for f in os.listdir(sd)), str(os.listdir(sd)))

        # ---- a type used before its declaration ----
        write(td, "UR.p", UR)
        rc, out = pc(td, "UR.p", "UR.s")
        check("PC-forward-use: a field of a type declared later is refused",
              rc != 0 and "used before its declaration" in out, out[-300:])
        write(td, "UR.p", UR_OK)
        rc, out = pc(td, "UR.p", "UR.s")
        sym = open(os.path.join(td, "UR.sym")).read() if rc == 0 else ""
        check("PC-forward-use: declared first, the field has its size (z@4, n@6)",
              rc == 0 and "z@4:" in sym and "n@6:" in sym, out[-200:] + sym)

        # ---- two units with one private name link ----
        if ASM and LNK and os.path.exists(ASM) and os.path.exists(LNK):
            objs = []
            for n, t in (("UP1", UP1), ("UP2", UP2)):
                write(td, n + ".p", t)
                rc, out = pc(td, n + ".p", n + ".s")
                r = subprocess.run([ASM, os.path.join(td, n + ".s"), "-o", os.path.join(td, n + ".obj")],
                                   capture_output=True, text=True)
                objs.append(os.path.join(td, n + ".obj"))
            r = subprocess.run([LNK, *objs, "-o", os.path.join(td, "up.out")], capture_output=True, text=True)
            check("PC-private: two units each with a private Helper link", r.returncode == 0,
                  (r.stdout + r.stderr)[-300:])
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
