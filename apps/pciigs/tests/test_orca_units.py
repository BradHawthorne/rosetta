#!/usr/bin/env python3
"""The owned ORCA/MPW Pascal interface units: generated from the fact base, and they compile.

Ledger P-iface (GSOS61-106, decision 9).  apps/pciigs/include/orca/*.p is what MPW Pascal
sources name in `uses` (Types, QuickDraw, Events, Controls, Windows, Menus, Dialogs, Fonts,
TextEdit, StdFile, ...).  tools/gen_orca_p.py writes them from the same facts as the C
headers (data/orca_ctypes.tsv, orca_records.tsv, orca_variants.tsv, equates.tsv, the
signature database), so C and Pascal declare one layout.

Checks:
  - regenerating into a scratch directory reproduces the committed units byte for byte;
  - scripts/build_orca_units.py compiles every unit, in `uses` order, with pciigs;
  - a few layouts the products depend on, read back from the .sym files:
      Rect has both arms (top/left/bottom/right and topLeft/botRight), 8 bytes;
      FontID is 4 bytes with fontStyle@2 and fontSize@3 (one byte each);
      TEStyle.styleFontID is a FontID at 0, and the record is 12 bytes.
"""
import filecmp
import os
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", "..", ".."))
PC = os.environ.get("PCIIGS_BIN")
UNITS = os.path.join(ROOT, "apps", "pciigs", "include", "orca")
failures = []


def check(label, ok, detail=""):
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + ("" if ok else f"   {detail}"))
    if not ok:
        failures.append(label)


def sym_lines(d, unit):
    for f in os.listdir(d):
        if f.lower() == unit.lower() + ".sym":
            return open(os.path.join(d, f), encoding="utf-8").read().splitlines()
    return []


def rec(lines, name):
    for ln in lines:
        if ln.startswith("REC;%s;" % name):
            return ln
    return ""


def tsize(lines, name):
    for ln in lines:
        if ln.startswith("TYPE;%s;" % name):
            return ln.split(";")[3]
    return ""


def main():
    if not PC or not os.path.exists(PC):
        print("PCIIGS_BIN not set")
        return 77
    with tempfile.TemporaryDirectory() as td:
        gen = os.path.join(td, "gen")
        r = subprocess.run([sys.executable, "-I", os.path.join(ROOT, "tools", "gen_orca_p.py"), "--out", gen],
                           capture_output=True, text=True)
        check("gen_orca_p runs", r.returncode == 0, (r.stdout + r.stderr)[-300:])
        committed = sorted(f for f in os.listdir(UNITS) if f.endswith(".p"))
        made = sorted(f for f in os.listdir(gen) if f.endswith(".p")) if os.path.isdir(gen) else []
        check("the same unit files (%d)" % len(committed), committed == made,
              str(sorted(set(committed) ^ set(made))))
        diff = [f for f in committed if f in made and
                not filecmp.cmp(os.path.join(UNITS, f), os.path.join(gen, f), shallow=False)]
        check("each committed unit is the generator's output", not diff, str(diff))

        out = os.path.join(td, "units")
        r = subprocess.run([sys.executable, "-I", os.path.join(ROOT, "scripts", "build_orca_units.py"),
                            "--pciigs", PC, "--src", UNITS, "--out", out], capture_output=True, text=True)
        check("every unit compiles", r.returncode == 0, (r.stdout + r.stderr)[-400:])
        if r.returncode == 0:
            types = sym_lines(out, "Types")
            rect = rec(types, "Rect")
            check("Rect is 8 bytes", tsize(types, "Rect") == "8", tsize(types, "Rect"))
            check("Rect has both arms", all(f in rect for f in
                  ("top@0:", "left@2:", "bottom@4:", "right@6:", "topLeft@0:", "botRight@4:")), rect)
            fonts = sym_lines(out, "Fonts")
            fid = rec(fonts, "FontID")
            check("FontID is 4 bytes", tsize(fonts, "FontID") == "4", tsize(fonts, "FontID"))
            check("FontID: famNum@0 fontStyle@2 fontSize@3",
                  "famNum@0:" in fid and "fontStyle@2:sub:1" in fid and "fontSize@3:sub:1" in fid, fid)
            te = sym_lines(out, "TextEdit")
            ts = rec(te, "TEStyle")
            check("TEStyle is 12 bytes", tsize(te, "TEStyle") == "12", tsize(te, "TEStyle"))
            check("TEStyle.styleFontID is a FontID at 0", "styleFontID@0:rec:4:FontID" in ts, ts)
            # Ledger P-iface-types: names GSCalc and Teach use that the units lacked (each
            # compiled as an external call: `PatternPtr(...)^`, `TEFormatPtr(p)^.rulerListLength`).
            qd = sym_lines(out, "QuickDraw")
            check("QuickDraw Pattern is 32 bytes", tsize(qd, "Pattern") == "32", tsize(qd, "Pattern"))
            check("QuickDraw PatternPtr is declared", tsize(qd, "PatternPtr") == "4", tsize(qd, "PatternPtr"))
            tef = rec(te, "TEFormat")
            check("TEFormat: version@0, rulerListLength@2 (Teach's TEFversion/TEFrulerListLength)",
                  "version@0:" in tef and "rulerListLength@2:" in tef, tef)
            for n in ("TEFormatPtr", "TEFormatHndl", "TEStyleGroupPtr", "TEStyleGroupHndl"):
                check(f"TextEdit {n} is declared", tsize(te, n) == "4", tsize(te, n))
            prog = os.path.join(out, "usetypes.p")
            with open(prog, "w", encoding="ascii", newline="\n") as f:
                f.write("program usetypes;\nuses Types, QuickDraw, TextEdit;\n"
                        "var p: Ptr; h: Handle; n: LongInt; g: TEStyleGroupHndl;\nbegin\n"
                        "  SetBackPat(PatternPtr(LongInt(p)+4*32)^);\n"          # GSCalc
                        "  n := TEFormatPtr(p)^.rulerListLength;\n"              # Teach
                        "  g := TEStyleGroupHndl(h)\nend.\n")
            r = subprocess.run([PC, "-I", out, "-o", os.path.join(out, "usetypes.s"), prog],
                               capture_output=True, text=True)
            check("GSCalc's and Teach's uses of the new types compile", r.returncode == 0,
                  (r.stdout + r.stderr)[-300:])
            # Ledger PC-tool-rec: IntMath declares LongDivide ($0D0B) with its LongDivRec result
            # (data/orca_record_calls.tsv); GSCalc's `divResult := LongDivide(XLong,$10)`.
            im = sym_lines(out, "IntMath")
            check("IntMath.sym records LongDivide as tool call $0D0B",
                  any(ln.upper() == "TOOL;LONGDIVIDE;$0D0B" for ln in im),
                  [ln for ln in im if "ongDiv" in ln])
            prog = os.path.join(out, "usediv.p")
            with open(prog, "w", encoding="ascii", newline="\n") as f:
                # GSCalc's shape: a UNIT (an NDA), a local LongDivRec, the call in a FOR loop.
                f.write("unit usediv;\ninterface\nuses Types, IntMath;\n"
                        "procedure Conv;\nimplementation\n"
                        "var XLong, q: LongInt;\n"
                        "procedure Conv;\nvar divResult: LongDivRec; l: integer;\nbegin\n"
                        "  for l := 1 to 8 do begin\n"
                        "    divResult := LongDivide(XLong,$10);\n    q := divResult.quotient\n"
                        "  end\nend;\nend.\n")
            s_out = os.path.join(out, "usediv.s")
            r = subprocess.run([PC, "-I", out, "-o", s_out, prog], capture_output=True, text=True)
            check("GSCalc's LongDivide statement compiles", r.returncode == 0, (r.stdout + r.stderr)[-300:])
            if r.returncode == 0:
                asm = [ln.split(";")[0].strip() for ln in open(s_out, encoding="utf-8")]
                at = next((i for i, ln in enumerate(asm) if ln.replace(" ", "") == "LDX#$0D0B"), -1)
                pre = [ln for ln in asm[:at] if ln]
                arg = next((i for i, ln in enumerate(pre) if ln.startswith("LDA XLong")), -1)
                # The four lines before the first argument load reserve the 8-byte result;
                # before the fix they were PEA $0000 twice (a 4-byte value's space).
                check("LongDivide: four result-space words before the arguments, then LDX #$0D0B",
                      at > 0 and arg >= 4 and pre[arg - 4:arg] == ["PHA"] * 4
                      and "JSL $E10000" in asm[at + 1:at + 2], pre[max(0, arg - 6):arg + 1])
                # The result is copied into a compiler buffer; with LongDivide from a unit's
                # .sym the buffer was referenced but never defined (GSCalc: '~PCRETBUF'
                # undefined at link).
                used = {w.split("+")[0] for ln in asm for w in ln.split()[1:2] if w.startswith("~PC")}
                defined = {ln.split()[0] for ln in asm if len(ln.split()) > 2 and ln.split()[1] == "DS"}
                check("the record-result buffer LongDivide's result goes through is defined",
                      used and used <= defined, f"used {sorted(used)} defined {sorted(defined)}")
            # Ledger P-sane-dec: SANE declares MPW's Num2Str and Str2Num (data/orca_pascal_lib.tsv);
            # the runtime defines them.  GSCalc's two statements compile to calls of them.
            sn = sym_lines(out, "SANE")
            check("SANE.sym declares Num2Str(f: DecForm; x: Extended; var s: DecStr)",
                  "PROC;Num2Str;18;rec:4:0,ext:10:0,str:256:1" in sn,
                  [ln for ln in sn if "2Str" in ln])
            check("SANE.sym declares Str2Num(s: DecStr): Extended",
                  "FUNC;Str2Num;10;4;ext;str:256:0" in sn, [ln for ln in sn if "2Num" in ln])
            prog = os.path.join(out, "usedec.p")
            with open(prog, "w", encoding="ascii", newline="\n") as f:
                f.write("program usedec;\nuses Types, SANE;\n"
                        "var theFormat: decform; MyReal2: extended; DataString: DecStr;\nbegin\n"
                        "  theFormat.style := FLOATDECIMAL;\n"
                        "  Num2Str(theFormat, MyReal2, DataString);\n"
                        "  MyReal2 := Str2Num(DataString)\nend.\n")
            s_out = os.path.join(out, "usedec.s")
            r = subprocess.run([PC, "-I", out, "-o", s_out, prog], capture_output=True, text=True)
            check("GSCalc's Num2Str and Str2Num statements compile", r.returncode == 0,
                  (r.stdout + r.stderr)[-300:])
            if r.returncode == 0:
                asm = [ln.split(";")[0].strip() for ln in open(s_out, encoding="utf-8")]
                check("they call the runtime's Num2Str and Str2Num",
                      "JSL Num2Str" in asm and "JSL Str2Num" in asm,
                      [ln for ln in asm if ln.startswith("JSL")])
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
