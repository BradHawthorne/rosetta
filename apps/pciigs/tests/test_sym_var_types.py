#!/usr/bin/env python3
"""An imported variable keeps its declared type; a `.sym` carries a format version.

First-principles unit 4a (P1).  Pascal separate compilation: a unit's interface is
the DECLARATIONS it exports, and an importing unit must type-check against exactly
those.  The `.sym` wrote `VAR;name;size` -- size only -- so the importer rebuilt
every variable as char/integer/longint by size:

    UA: var d : boolean;     UB: d := true            -> "cannot assign Boolean to Integer"
    UA: var r : Rec;         UB: with r do headLink   -> "undeclared identifier 'headLink'"
    UA: var p : PInt;        UB: p^ := 3              -> not a pointer
    UA: var s : str255;      UB: s := 'abc'           -> string seen as a 256-byte integer slot

A VAR now carries `VAR;name;size;kindtag;typename`: the kind tag (the same tags
FUNC/PROC use, never the enum ordinal) and, when the variable was declared with a
named type of the interface, that name, which the importer resolves to the TYPE it
already imported (so a record keeps its fields).

The format is a HARD bump: line 1 of every `.sym` is `PCSYM;<n>`.  A file with no
header (written before the bump) or another version is refused, naming the unit
and the remedy, instead of silently importing variables without types again.  All
`.sym` files are build products of the same compiler, so rebuilding is free.
"""
from __future__ import annotations

import os
import subprocess
import sys
import tempfile

PC = os.environ.get("PCIIGS_BIN")
failures = 0


def check(name, ok, detail=""):
    global failures
    print("  %s  %s  %s" % ("PASS" if ok else "FAIL", name, "" if ok else detail))
    if not ok:
        failures += 1


UA = """unit UA;
interface
type str255 = string[255]; PInt = ^integer;
     Rec = record a: integer; headLink: integer end;
var d: boolean; c: char; n: longint; x: real; p: PInt; s: str255; r: Rec;
procedure Touch;
implementation
procedure Touch;
begin
d := false;
end;
end.
"""

# name -> body of UB's procedure (declared locals first); each must compile.
GOOD = {
    "boolean var assigned":    ("", "d := true"),
    "boolean var as condition": ("var k: integer;", "if d then k := 1"),
    "boolean from comparison": ("", "d := n > 0"),
    "char var":                ("", "c := 'a'"),
    "longint var":             ("", "n := 100000"),
    "real var":                ("", "x := 1.5"),
    "record field via with":   ("var k: integer;", "with r do if headLink <> 0 then k := headLink"),
    "record field by dot":     ("", "r.headLink := 3"),
    "named pointer var":       ("", "p^ := 3"),
    "named string var":        ("", "s := 'abc'"),
}


def run(args, **kw):
    return subprocess.run([PC] + args, capture_output=True, text=True,
                          errors="replace", timeout=120, **kw)


def main():
    if not PC or not os.path.exists(PC):
        print("SKIP: PCIIGS_BIN not set")
        return 77
    with tempfile.TemporaryDirectory() as td:
        def w(name, text):
            p = os.path.join(td, name)
            with open(p, "w", newline="\n") as fh:
                fh.write(text)
            return p

        ua = w("UA.pas", UA)
        r = run([ua, "-o", os.path.join(td, "UA.s")])
        check("UA compiles", r.returncode == 0, (r.stdout + r.stderr)[-200:])
        sym_path = os.path.join(td, "UA.sym")
        sym = open(sym_path).read() if os.path.exists(sym_path) else ""
        lines = sym.splitlines()
        check("header: line 1 is PCSYM;5", bool(lines) and lines[0] == "PCSYM;5", repr(lines[:1]))
        for want in ("VAR;d;2;bool:2:", "VAR;c;1;char:1:", "VAR;n;4;long:4:", "VAR;x;",
                     "VAR;p;4;ptr:4:PInt", "VAR;s;256;str:256:str255", "VAR;r;4;rec:4:Rec"):
            check("VAR line %s" % want, any(l.startswith(want) for l in lines),
                  "\n".join(l for l in lines if l.startswith("VAR")))

        for name, (decl, body) in GOOD.items():
            ub = w("UB.pas", "unit UB;\ninterface\nuses UA;\nprocedure Bar;\nimplementation\n"
                   "procedure Bar;\n%s\nbegin\n%s;\nend;\nend.\n" % (decl, body))
            r = run([ub, "-I", td, "-o", os.path.join(td, "UB.s")])
            check("import: " + name, r.returncode == 0, (r.stdout + r.stderr).strip()[-200:])

        # Negative control: a type error on an imported variable is still an error.
        ub = w("UB.pas", "unit UB;\ninterface\nuses UA;\nprocedure Bar;\nimplementation\n"
               "procedure Bar;\nbegin\nd := 5;\nend;\nend.\n")
        r = run([ub, "-I", td, "-o", os.path.join(td, "UB.s")])
        check("imported boolean still rejects an integer", r.returncode != 0,
              "rc=0: imported type is not checked at all")

        # Hard version bump: stale and future files are refused with the cause named.
        ub = w("UB.pas", "unit UB;\ninterface\nuses UA;\nprocedure Bar;\nimplementation\n"
               "procedure Bar;\nbegin\nd := true;\nend;\nend.\n")
        body = [l for l in lines if not l.startswith("PCSYM;")]
        for label, text in (("no header (pre-bump format)", "\n".join(body) + "\n"),
                            ("previous format 2 (VAR without TYPE structure)",
                             "\n".join(["PCSYM;2"] + body) + "\n"),
                            ("older format 3 (REC fields without offsets)",
                             "\n".join(["PCSYM;3"] + body) + "\n"),
                            ("future version", "\n".join(["PCSYM;99"] + body) + "\n")):
            with open(sym_path, "w", newline="\n") as fh:
                fh.write(text)
            r = run([ub, "-I", td, "-o", os.path.join(td, "UB.s")])
            out = r.stdout + r.stderr
            check("refused: " + label,
                  r.returncode != 0 and "UA" in out and "rebuild" in out.lower()
                  and "format" in out.lower(), out.strip()[-200:])

        # Under the current format an unreadable record is an error naming the
        # unit and the line, not a silently dropped declaration.
        for label, bad in (("VAR without type reference", "VAR;d;2"),
                           ("TYPE without base/bounds", "TYPE;T;int;2"),
                           ("REC field without type reference", "TYPE;R;rec;2;void:0:;0;0\nREC;R;f"),
                           ("VAR with unknown kind tag", "VAR;d;2;wombat:2:"),
                           ("FUNC without return tag", "FUNC;f;2;0")):
            with open(sym_path, "w", newline="\n") as fh:
                fh.write("\n".join(["PCSYM;5", "UNIT;UA", bad]) + "\n")
            r = run([ub, "-I", td, "-o", os.path.join(td, "UB.s")])
            out = r.stdout + r.stderr
            check("malformed: " + label,
                  r.returncode != 0 and "UA.sym" in out and "malformed" in out.lower()
                  and bad.splitlines()[-1] in out, out.strip()[-200:])

        # Structure of imported TYPES: pointer target, array element/bounds, a
        # record field declared with a named record type, and a pointer that names
        # a type declared AFTER it.  The TYPE record carried kind and size only, so
        # `PartitionPtr = ^PartitionRec` pointed at nothing (`with p^ do` ->
        # "undeclared identifier"), an imported array had no element type, and a
        # record-typed field was an anonymous record that no Point could be
        # assigned to.
        ut = w("UT.pas", "unit UT;\ninterface\ntype PNode = ^Node;\n"
               "     Node = record val: integer; next: PNode end;\n"
               "     IntVec = array[1..4] of integer;\n"
               "     Pt = record h, v: integer end;\n"
               "     Win = record where: Pt; id: longint end; PWin = ^Win;\n"
               "var head: PNode; vec: IntVec; w: Win; pw: PWin;\n"
               "implementation\nend.\n")
        r = run([ut, "-o", os.path.join(td, "UT.s")])
        check("UT compiles", r.returncode == 0, (r.stdout + r.stderr)[-200:])
        STRUCT = {
            "pointer target field":        ("", "head^.val := 1"),
            "with pointer target":         ("", "with head^ do val := 2"),
            "forward-declared pointer chain": ("", "head^.next^.val := 3"),
            "array element":               ("var k: integer;", "k := vec[2]; vec[3] := k"),
            "record-typed field assigned a record": ("var q: Pt;", "w.where := q"),
            "nested field of record field": ("", "w.where.h := 5"),
            "pointer to record with record field": ("var q: Pt;", "pw^.where := q"),
        }
        for name, (decl, body) in STRUCT.items():
            ub = w("UB.pas", "unit UB;\ninterface\nuses UT;\nprocedure Bar;\nimplementation\n"
                   "procedure Bar;\n%s\nbegin\n%s;\nend;\nend.\n" % (decl, body))
            r = run([ub, "-I", td, "-o", os.path.join(td, "UB.s")])
            check("import structure: " + name, r.returncode == 0, (r.stdout + r.stderr).strip()[-200:])
        ub = w("UB.pas", "unit UB;\ninterface\nuses UT;\nprocedure Bar;\nimplementation\n"
               "procedure Bar;\nbegin\nhead^.val := true;\nend;\nend.\n")
        r = run([ub, "-I", td, "-o", os.path.join(td, "UB.s")])
        check("imported pointer target is type-checked", r.returncode != 0,
              "rc=0: head^.val := true accepted")
        # Element addressing comes from the imported element type and bounds: the
        # code for vec[3] must equal the code with the array declared in place.
        def bar_body(path):
            ls = open(path).read().splitlines()
            i = next(k for k, l in enumerate(ls) if l.strip() == "Bar PROC")
            j = next(k for k in range(i, len(ls)) if ls[k].strip() == "RTL")
            return [l for l in ls[i:j + 1] if not l.strip().startswith(";")]
        ub = w("UB.pas", "unit UB;\ninterface\nuses UT;\nprocedure Bar;\nimplementation\n"
               "procedure Bar;\nbegin\nvec[3] := 9;\nend;\nend.\n")
        r1 = run([ub, "-I", td, "-o", os.path.join(td, "UB.s")])
        uo = w("UO.pas", "unit UO;\ninterface\nvar vec: array[1..4] of integer;\n"
               "procedure Bar;\nimplementation\nprocedure Bar;\nbegin\nvec[3] := 9;\nend;\nend.\n")
        r2 = run([uo, "-o", os.path.join(td, "UO.s")])
        ok = r1.returncode == 0 and r2.returncode == 0
        check("imported array: code for vec[3] equals the in-place array's", ok and
              bar_body(os.path.join(td, "UB.s")) == bar_body(os.path.join(td, "UO.s")),
              (r1.stdout + r1.stderr + r2.stdout + r2.stderr)[-200:])

        # Anonymous aggregates export their structure inline: `var tab: array[1..4]
        # of Pt` imports with its element type, and an anonymous pointer with its
        # target, so `with tab[i] do` and `q^.h` work in the importer.
        ua2 = w("UAn.pas", "unit UAn;\ninterface\ntype Pt = record h, v: integer end;\n"
                "var tab: array[1..4] of Pt; q: ^Pt; grid: array[0..2] of array[1..3] of integer;\n"
                "implementation\nend.\n")
        r = run([ua2, "-o", os.path.join(td, "UAn.s")])
        check("UAn compiles", r.returncode == 0, (r.stdout + r.stderr)[-200:])
        ANON = {
            "with element of anonymous array":  ("var k: integer;", "with tab[2] do k := h"),
            "field of element":                 ("", "tab[3].v := 1"),
            "anonymous pointer target":         ("", "q^.h := 4"),
            "anonymous array of array":         ("var k: integer;", "k := grid[1][2]"),
        }
        for name, (decl, body) in ANON.items():
            ub = w("UB.pas", "unit UB;\ninterface\nuses UAn;\nprocedure Bar;\nimplementation\n"
                   "procedure Bar;\n%s\nbegin\n%s;\nend;\nend.\n" % (decl, body))
            r = run([ub, "-I", td, "-o", os.path.join(td, "UB.s")])
            check("import anonymous: " + name, r.returncode == 0, (r.stdout + r.stderr).strip()[-200:])

        # A `.sym` record has no length bound.  The readers used a 512-byte line
        # buffer, so a REC of a record with many fields was cut mid-field and the
        # remaining fields silently disappeared (`undeclared identifier`/offset 0).
        fields = ["f%02d_%s" % (i, "x" * 20) for i in range(40)]      # REC line > 1 KB
        big = ("unit UBig;\ninterface\ntype Big = record %s end;\nvar b: Big;\n"
               "implementation\nend.\n") % "; ".join(f + ": integer" for f in fields)
        ubig = w("UBig.pas", big)
        r = run([ubig, "-o", os.path.join(td, "UBig.s")])
        check("long record unit compiles", r.returncode == 0, (r.stdout + r.stderr)[-200:])
        rec = [l for l in open(os.path.join(td, "UBig.sym")).read().splitlines()
               if l.startswith("REC;Big")]
        check("REC line exceeds the old 512-byte buffer", bool(rec) and len(rec[0]) > 1024,
              str(len(rec[0]) if rec else 0))
        ucl = w("UCl.pas", "unit UCl;\ninterface\nuses UBig;\nprocedure Bar;\nimplementation\n"
                "procedure Bar;\nbegin\nb.%s := 1;\nb.%s := 2;\nend;\nend.\n" % (fields[0], fields[-1]))
        r = run([ucl, "-I", td, "-o", os.path.join(td, "UCl.s")])
        check("first and LAST field of a >1 KB REC import", r.returncode == 0,
              (r.stdout + r.stderr).strip()[-200:])
        asm = open(os.path.join(td, "UCl.s")).read() if os.path.exists(os.path.join(td, "UCl.s")) else ""
        check("fields stored at their own offsets: first `b`, last `b+78`",
              "STA b+78" in asm and any(l.strip() == "STA b" for l in asm.splitlines()),
              asm[-300:])
    print()
    if failures:
        print("FAIL: sym_var_types - %d assertion(s)" % failures)
        return 1
    print("PASS: sym_var_types")
    return 0


if __name__ == "__main__":
    sys.exit(main())