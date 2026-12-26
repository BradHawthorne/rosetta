#!/usr/bin/env python3
"""The shipped IIgs record headers must have the sizes they document.  Ledger CC-01.

Three separate defects made `sizeof(<any toolbox record>)` unusable:

  * `<iigs/records.h>` includes only `<iigs/types.h>`, while the `tbByte`/`tbWord`/
    `tbLong` typedefs it uses for every field lived in `<iigs/tbox.h>` -- and
    `tbByte` was defined nowhere at all.
  * `parser.c` discarded a member whose type specifier was unknown **silently**,
    and `parser_sync` consumed far enough to take the remaining members with it.
    So one unknown type emptied the whole struct and `sizeof` came out 0.
  * `gen_records.py` emitted `tbByte f[1]` for a field of unknown width, adding a
    phantom byte -- and several records carry two such fields at the SAME
    offset, which C cannot express.  `ChangeVectorGSPB` is documented as 6 bytes
    and compiled to 14.

Including both headers together also exhausted the 1024-entry symbol table, so
the C-to-toolbox path could not be used even once the sizes were right.

The header states each record's size in a comment -- an interface fact -- so the
test compiles `sizeof` for a sample and compares against that comment.  Checking
against the header's own documented number is the point: a checker that recomputed
the size from the same struct would agree with any layout, right or wrong.
"""
from __future__ import annotations

import argparse
import re
import subprocess
import sys
import tempfile
from pathlib import Path

failures: list[str] = []


def check(label: str, ok: bool, detail: str = "") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--cciigs", required=True)
    ap.add_argument("--include", required=True)
    args = ap.parse_args()
    if not Path(args.cciigs).exists():
        print("SKIP: cciigs not present")
        return 0

    header = Path(args.include) / "iigs" / "records.h"
    if not header.exists():
        print(f"SKIP: {header} not present")
        return 0
    text = header.read_text(encoding="utf-8", errors="replace")
    documented = {m.group(1): int(m.group(2))
                  for m in re.finditer(r"/\* (\w+) -- (\d+) bytes \*/", text)}
    check("the header documents record sizes", len(documented) > 50,
          f"{len(documented)} records")

    tmp = Path(tempfile.mkdtemp(prefix="cc01_"))

    def compile_src(name: str, src: str):
        (tmp / f"{name}.c").write_text(src)
        return subprocess.run([args.cciigs, "-I", args.include,
                               f"{name}.c", "-o", f"{name}.s"],
                              capture_output=True, text=True, cwd=tmp)

    print("CC-01: records.h is self-contained")
    r = compile_src("alone", "#include <iigs/records.h>\n"
                             "volatile int*p=(int*)0x4000;\n"
                             "void main(void){ *p=sizeof(ConsoleOutGSPB); }\n")
    check("including records.h alone compiles", r.returncode == 0,
          (r.stdout + r.stderr).strip().splitlines()[:1])

    print("\nCC-01: both shipped headers can be included together")
    r = compile_src("both", "#include <iigs/tbox.h>\n#include <iigs/records.h>\n"
                            "volatile int*p=(int*)0x4000;\n"
                            "void main(void){ *p=sizeof(ConsoleOutGSPB); }\n")
    check("tbox.h + records.h compiles", r.returncode == 0,
          (r.stdout + r.stderr).strip().splitlines()[:1])

    print("\nCC-01: sizeof matches the documented size")
    # A sample that covers the shapes: plain, one with unknown-width fields
    # (ChangeVectorGSPB, the 6-vs-14 case), and a large record.
    sample = [n for n in ("ConsoleOutGSPB", "ChangeVectorGSPB", "Change_VectorPB",
                          "AuxWindInfoRecord") if n in documented]
    body = "".join(f"  p[{i}]=sizeof({n});\n" for i, n in enumerate(sample))
    r = compile_src("sizes", "#include <iigs/records.h>\n"
                             "volatile int*p=(int*)0x4000;\n"
                             f"void main(void){{\n{body}}}\n")
    if r.returncode != 0:
        check("the sizeof program compiles", False,
              (r.stdout + r.stderr).strip().splitlines()[:1])
    else:
        asm = (tmp / "sizes.s").read_text(encoding="utf-8", errors="replace")
        imms = [int(m, 16) for m in re.findall(r"LDA\s+#\$([0-9A-Fa-f]{4})", asm)]
        for n in sample:
            want = documented[n]
            check(f"sizeof({n}) == {want}", want in imms,
                  f"immediates emitted: {sorted(set(imms))[:8]}")

    print()
    if failures:
        print(f"FAIL: record_sizes - {len(failures)} assertion(s): {failures}")
        return 1
    print("PASS: record_sizes - the shipped records have the sizes they document")
    return 0


if __name__ == "__main__":
    sys.exit(main())
