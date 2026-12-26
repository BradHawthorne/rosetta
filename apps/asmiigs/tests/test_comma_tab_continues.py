#!/usr/bin/env python3
"""Tabs after a comma continue an operand list, even before a name.  Ledger ASM-129.

Apple's GS.OS Loader, ExpressLoad.a line 745:

    		entry	alloc_mem,		do_alloc

declares both names.  Functions.a (line 1379) imports do_alloc and Files.a and Misc.a call
it; MPW's Loader links, so the list is two names.  asmiigs ended the operand at the tabs:
ASM-117 keeps a double tab after a comma in the operand, but the tab-separated comment
heuristic then saw `<tab>` + a letter and took `do_alloc` as a comment.  The same cut
dropped list items after `,<tab>name` in any directive (a `dc.w` lost its second word).

Checks: each spelling of the separator (`,<tab><tab>`, `,<tab>`, `, `) assembles to the
same object as `,`; the `dc.w` list is two words; a tab-separated comment after a complete
operand is still a comment.
"""
from __future__ import annotations

import argparse
import os
import subprocess
import sys
import tempfile

SRC = ("\t\tMACHINE\tM65816\n"
       "Other\t\tPROC\n\t\tSeg\t'A'\n"
       "\t\tentry\talloc_mem,{sep}do_alloc\n"
       "alloc_mem\tnop\ndo_alloc\trtl\n"
       "Tbl\t\tdc.w\talloc_mem,{sep}do_alloc\n"
       "\t\tENDP\n"
       "First\t\tPROC\tEXPORT\n\t\tSeg\t'B'\n"
       "\t\tjsl\tdo_alloc\n\t\tjsl\talloc_mem\n\t\trtl\n\t\tENDP\n\t\tEND\n")
COMMENT = ("\t\tMACHINE\tM65816\nMain\t\tPROC\n"
           "Tbl\t\tdc.w\t1\tsecond word is not here\n"
           "End\t\tdc.w\t2\n\t\tENDP\n\t\tEND\n")

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    asm = os.path.abspath(ap.parse_args().asmiigs)
    with tempfile.TemporaryDirectory(prefix="asm-commatab-") as tmp:
        def build(text: str, tag: str):
            d = os.path.join(tmp, tag)
            os.makedirs(d)
            with open(os.path.join(d, "t.aii"), "w", encoding="ascii", newline="\n") as fh:
                fh.write(text)
            r = subprocess.run([asm, "t.aii", "-o", "t.obj", "-l", "t.lst"], cwd=d,
                               capture_output=True, text=True, timeout=60)
            if r.returncode or not os.path.exists(os.path.join(d, "t.obj")):
                return None, None, (r.stderr + r.stdout).strip()[-200:]
            lst = open(os.path.join(d, "t.lst"), encoding="latin-1").read()
            return open(os.path.join(d, "t.obj"), "rb").read(), lst, ""

        ref, ref_lst, err = build(SRC.format(sep=""), "comma")
        if ref is None:
            check("the comma-only list assembles", False, err)
            return 1
        def listed_bytes(line: str) -> int:
            n = 0
            for tok in line.split()[2:]:
                if len(tok) != 2 or any(c not in "0123456789ABCDEF" for c in tok):
                    break
                n += 1
            return n

        tbl = [ln for ln in ref_lst.splitlines() if "Tbl" in ln and "dc.w" in ln]
        check("comma-only: the dc.w list is two words",
              bool(tbl) and listed_bytes(tbl[0]) == 4, tbl[0] if tbl else "no Tbl line")
        for tag, sep in (("tab-tab", "\t\t"), ("tab", "\t"), ("space", " ")):
            obj, _, err = build(SRC.format(sep=sep), tag)
            check(f"`,{sep!r}` assembles as `,`", obj == ref,
                  err or ("" if obj == ref else f"{len(obj)} vs {len(ref)} bytes"))
        obj, lst, err = build(COMMENT, "comment")
        tbl = [ln for ln in (lst or "").splitlines() if "Tbl" in ln and "dc.w" in ln]
        end = [ln for ln in (lst or "").splitlines() if "End" in ln and "dc.w" in ln]
        ok = bool(tbl and end) and int(end[0].split()[1], 16) - int(tbl[0].split()[1], 16) == 2
        check("a tab-separated comment after a complete operand stays a comment", ok,
              err or (tbl[0] if tbl else "no Tbl line"))
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
