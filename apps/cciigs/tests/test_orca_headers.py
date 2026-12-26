#!/usr/bin/env python3
"""cciigs finds the ORCA/C interface headers by their ORCA names.  Ledgers C-iface, CC-point-arg.

Owner decision 9 (gsos61 DECISIONS 9): the GS/OS C deliverables are built with cciigs,
ORCA/MPW compatible.  Their sources include the ORCA/C (APW C) interface headers by name,
`#include <Types.h>`, `<Control.h>`, `<QDAUX.h>`; cciigs had only <iigs/...>, so
FolderPriv and Logon stopped at the first include.  tools/gen_orca_c.py now generates
those headers from the owned fact tables into apps/cciigs/include/orca, which cciigs
searches after its stdlib.

Checks:
  - the committed headers are what the generator makes now (no hand edits, no drift);
  - every ORCA header name, and the case variants GS/OS sources use, resolves with no -I;
  - record sizes are the fact tables' (CtlRec 40, ItemTemplate 24, DialogTemplate 46,
    ParamList 78, ListCtlRec 56, OpenRecGS 58, GSString255 257, ResultBuf255 259, Str32 33);
  - the facts FolderPriv and Logon use: Boolean is 2 bytes; refIsResource 2;
    listControl $89000000 through <Control.h>; boldButton and LERecHndl through
    <Dialog.h> alone; String(n) has textLength; `struct OpenRecGS` is a tag with eof;
    WmTaskRec has .what and .where; ParamList.wColor takes an address constant;
  - CC-point-arg: FindControl(&h, e->where, w), a Point by value for the toolbox's two
    words, pushes &h, then the Point high word first (h, then v), then w; a call with a
    plain missing argument is still refused; an equal-count call keeps its frame.

Run: python -I test_orca_headers.py --cciigs CCIIGS --include apps/cciigs/include --gen tools/gen_orca_c.py
"""
from __future__ import annotations

import argparse
import filecmp
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--cciigs", required=True)
    ap.add_argument("--include", required=True)
    ap.add_argument("--gen", required=True)
    a = ap.parse_args()
    orca = Path(a.include) / "orca"
    tmp = Path(tempfile.mkdtemp(prefix="orcah_"))

    print("the committed headers are the generator's")
    out = tmp / "gen"
    r = subprocess.run([sys.executable, "-I", a.gen, "--out", str(out)], capture_output=True, text=True)
    check("gen_orca_c.py runs", r.returncode == 0, (r.stderr or r.stdout).strip()[-200:])
    made = sorted(p.name for p in out.glob("*.h"))
    have = sorted(p.name for p in orca.glob("*.h"))
    check("the same header names", made == have, f"{len(made)} made, {len(have)} committed")
    differ = [n for n in made if n in have and not filecmp.cmp(out / n, orca / n, shallow=False)]
    check("each committed header equals the regenerated one", not differ, ", ".join(differ[:5]))

    def cc(name: str, src: str):
        (tmp / f"{name}.c").write_text(src)
        r = subprocess.run([a.cciigs, "-S", "--std=c89", f"{name}.c", "-o", f"{name}.s"],
                           capture_output=True, text=True, cwd=tmp)
        asm = (tmp / f"{name}.s").read_text(encoding="utf-8", errors="replace") if r.returncode == 0 else ""
        return r, asm

    print("\nevery ORCA name resolves with no -I")
    names = [n for n in have if n != "OrcaRecords.h"]
    variants = ["types.h", "QDAUX.h", "Quickdraw.h", "Stdfile.h", "control.h", "misctool.h", "resources.h"]
    r, _ = cc("all", "".join(f"#include <{n}>\n" for n in names + variants) + "int x;\n")
    check(f"{len(names)} headers and {len(variants)} case variants in one file",
          r.returncode == 0, (r.stdout + r.stderr).strip().splitlines()[:2])

    print("\nrecord sizes are the fact tables'")
    for rec, size, hdr in [("CtlRec", 40, "Control"), ("ItemTemplate", 24, "Dialog"),
                           ("DialogTemplate", 46, "Dialog"), ("AlertTemplate", 46, "Dialog"),
                           ("ParamList", 78, "Window"), ("ListCtlRec", 56, "List"), ("ListRec", 40, "List"),
                           ("OpenRecGS", 58, "GSOS"), ("GSString255", 257, "GSOS"),
                           ("ResultBuf255", 259, "GSOS"), ("Str32", 33, "Types"), ("Str255", 256, "Types"),
                           ("WmTaskRec", 24, "Window"), ("EventRecord", 16, "Event"), ("Boolean", 2, "Types")]:
        r, asm = cc("sz", f"#include <{hdr}.h>\nint f(void) {{ return sizeof({rec}); }}\n")
        got = [int(m, 16) for m in re.findall(r"LDA\s+#\$([0-9A-Fa-f]{4})", asm)]
        # the function's first load is the size (a trailing segment loads #$0000)
        check(f"sizeof({rec}) == {size}", r.returncode == 0 and got[:1] == [size],
              (r.stdout + r.stderr).strip().splitlines()[:1] or got)

    print("\nthe facts FolderPriv and Logon use")
    r, asm = cc("facts", "\n".join([
        "#include <types.h>", "#include <dialog.h>", "#include <locator.h>", "#include <control.h>",
        "#include <gsos.h>", "#include <window.h>", "#include <QDAUX.h>",
        "typedef String(31) str31;",
        "str31 name;",
        "extern struct OpenRecGS myOpen;",
        "WindColor myWindColor;",
        "ParamList pl = { 78, 0, nil, nil, 0,0,0,0, &myWindColor, 0 };",
        "ItemTemplate it = { 1, 30,50,90,300, 0, nil, 0, boldButton, nil };",
        "LERecHndl le; DlgTempPtr dt; CursorPtr cp; WmTaskRec ev;",
        "int f(void) { return refIsResource + name.textLength + (int)myOpen.eof + ev.what + ev.where.v; }",
        "long g(void) { return listControl; }",
        "int k(void) { return refIsResource; }", ""]))
    check("the Logon/FolderPriv interface uses compile", r.returncode == 0,
          (r.stdout + r.stderr).strip().splitlines()[:2])
    f_body = asm.split("f PROC", 1)[-1].split("ENDP", 1)[0]
    g_body = asm.split("g PROC", 1)[-1].split("ENDP", 1)[0]
    k_body = asm.split("k PROC", 1)[-1].split("ENDP", 1)[0]
    # Either generator: the stack generator pushes the constant (PEA), the
    # accumulator generator loads it into A (and X for a long's high word).
    check("refIsResource is 2", re.search(r"(PEA|LDA) #?\$0002", k_body) is not None,
          k_body.strip().splitlines()[-12:])
    check("listControl is $89000000",
          ("PEA $8900" in g_body and "PEA $0000" in g_body) or
          ("LDX #$8900" in g_body and "LDA #$0000" in g_body), g_body.strip().splitlines()[-12:])

    print("\nCC-point-arg: a Point by value for two toolbox words")
    pre = "#include <Types.h>\n#include <Event.h>\n#include <Control.h>\n"
    r, asm = cc("pt", pre + "Word f(EventRecord *e, void *w) { CtlRecHndl h; return FindControl(&h, e->where, w); }\n")
    frame = asm.split("toolbox $1310", 1)[1].split("JSL $E10000", 1)[0] if "toolbox $1310" in asm else ""
    loads = [int(x) for x in re.findall(r"LDA\s+(\d+),S", frame)]
    check("FindControl(&h, e->where, w) compiles", r.returncode == 0, (r.stdout + r.stderr).strip().splitlines()[:1])
    # C args at 1,S (&h), 5,S (where: v, then h at 7), 9,S (w); one result word is reserved first.
    check("frame: &h hi/lo, where h then v, w hi/lo", loads == [5, 5, 13, 13, 21, 21], loads)
    r, asm = cc("pt2", pre + "Word f(EventRecord *e, CtlRecHndl h) { return TrackControl(e->where, (void *)-1L, h); }\n")
    check("TrackControl(e->where, proc, h) compiles", r.returncode == 0, (r.stdout + r.stderr).strip().splitlines()[:1])
    r, _ = cc("pt3", pre + "Word f(void *w) { CtlRecHndl h; return FindControl(&h, w); }\n")
    check("FindControl(&h, w) is still refused", r.returncode != 0 and "expects 4 argument" in r.stdout + r.stderr,
          (r.stdout + r.stderr).strip().splitlines()[:1])
    r, asm = cc("pt4", "#include <QuickDraw.h>\nvoid f(Rect *r) { SetRect(r, 1, 2, 3, 4); }\n")
    frame = asm.split("toolbox $4A04", 1)[1].split("JSL $E10000", 1)[0] if "toolbox $4A04" in asm else ""
    check("SetRect (equal counts) keeps its per-parameter frame", r.returncode == 0 and
          # r at 1,S (pushed hi then lo), then the words at 5,7,9,11 plus the bytes pushed so far
          re.findall(r"LDA\s+(\d+),S", frame) == ["3", "3", "9", "13", "17", "21"],
          re.findall(r"LDA\s+(\d+),S", frame))

    shutil.rmtree(tmp, ignore_errors=True)
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
