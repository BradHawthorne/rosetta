#!/usr/bin/env python3
"""apps/asmiigs/include/sigdb_gen.h: every record table is laid out consistently.

_GSOSREC (dir_rosetta.c) places each named field at the offset and width this
table gives, so a wrong row is silently wrong bytes in a parameter block.

Before 2026-12-16 (ledger ROS-2) the checked-in table split 'char *name' as type
'char', name '*name', width 1 or 0, so every later field of 30 records sat at the
wrong offset; gsos.h's 'Longint' (DirEntryRecGS eof) and records embedded by value
were 0 wide; and SIG_NSTRUCTS said 146 for 145 rows, so sigdb_struct_lookup read
one row past the end for an unknown name.

Checks:
  - SIG_NTOOLS / SIG_NGSOS / SIG_NSTRUCTS / SIG_NCONSTS equal their row counts;
  - each record's field count equals its rows; field names are C identifiers;
  - no field is 0 wide; fields do not overlap; the record size is the end of the
    last field;
  - anchored facts from the GS/OS reference: DirEntryRecGS (GetDirEntry, $201C)
    is 62 bytes with eof at $12, blockCount at $16, createDateTime at $1A and
    resourceBlocks at $3A; ResultBuf255 is 259 bytes; WindRec embeds a 170-byte
    GrafPort (quickdraw.h portSize $AA).

usage: check_sigdb_struct_layout.py --header PATH
"""
from __future__ import annotations

import argparse
import re
import sys

failures: list[str] = []


def check(label: str, ok: bool, detail: str = "") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail and not ok else ""))
    if not ok:
        failures.append(label)


def rows_of(text: str, opener: str) -> list[str]:
    a = text.index(opener)
    b = text.index("};", a)
    return [l for l in text[a:b].splitlines()[1:] if l.strip().startswith("{")]


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--header", required=True)
    t = open(ap.parse_args().header, encoding="utf-8").read()

    def define(name: str) -> int:
        return int(re.search(r"#define %s (\d+)" % name, t).group(1))

    for opener, name in (("static const sig_tool_t sig_tools[] = {", "SIG_NTOOLS"),
                         ("static const sig_gsos_t sig_gsos[] = {", "SIG_NGSOS"),
                         ("static const sig_struct_t sig_structs[] = {", "SIG_NSTRUCTS"),
                         ("static const sig_const_t sig_consts[] = {", "SIG_NCONSTS")):
        n = len(rows_of(t, opener))
        check(f"{name} equals its rows", define(name) == n, f"{define(name)} vs {n}")

    fields = {}
    for m in re.finditer(r"static const sig_field_t (sig_sf_\d+)\[\] = \{\n(.*?)\n\};", t, re.S):
        rows = []
        for l in m.group(2).splitlines():
            mm = re.match(r'\s*\{ "([^"]*)", "([^"]*)", (\d+), (\d+) \},', l)
            if mm:
                rows.append((mm.group(1), mm.group(2), int(mm.group(3)), int(mm.group(4))))
        fields[m.group(1)] = rows
    structs = {}
    bad = []
    for l in rows_of(t, "static const sig_struct_t sig_structs[] = {"):
        name, size, n, sf = re.match(r'\s*\{ "([^"]+)", (\d+), (\d+), (sig_sf_\d+) \}', l).groups()
        rows = fields[sf]
        structs[name] = (int(size), {r[1]: (r[2], r[3]) for r in rows})
        if int(n) != len(rows):
            bad.append(f"{name}: {n} fields, {len(rows)} rows")
        end = 0
        for ty, fn, off, w in rows:
            if not re.match(r"^[A-Za-z_]\w*(\[\])?$", fn):
                bad.append(f"{name}.{fn}: not an identifier")
            if w == 0:
                bad.append(f"{name}.{fn} ({ty}): 0 wide")
            if off < end:
                bad.append(f"{name}.{fn}: overlaps at {off} < {end}")
            end = max(end, off + w)
        if end != int(size):
            bad.append(f"{name}: size {size}, fields end at {end}")
    check(f"{len(structs)} records laid out consistently", not bad, "; ".join(bad[:8]))

    def fact(rec: str, field: str | None, want: tuple[int, int] | int) -> None:
        if rec not in structs:
            check(f"{rec} present", False)
            return
        size, fl = structs[rec]
        got = size if field is None else fl.get(field)
        check(f"{rec}{'.' + field if field else ''} = {want}", got == want, str(got))

    fact("DirEntryRecGS", None, 62)
    fact("DirEntryRecGS", "eof", (0x12, 4))
    fact("DirEntryRecGS", "blockCount", (0x16, 4))
    fact("DirEntryRecGS", "createDateTime", (0x1A, 8))
    fact("DirEntryRecGS", "resourceBlocks", (0x3A, 4))
    fact("ResultBuf255", None, 259)
    fact("WindRec", "port", (structs.get("WindRec", (0, {}))[1].get("port", (0, 0))[0], 0xAA))
    if failures:
        print(f"FAILED: {len(failures)}")
        return 1
    print("OK")
    return 0


if __name__ == "__main__":
    sys.exit(main())
