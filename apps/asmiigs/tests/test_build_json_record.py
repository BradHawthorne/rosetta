#!/usr/bin/env python3
"""`--build-json` writes a valid JSON build record.  Ledger ASM-84.

The record (ledger INT-05) printed every string with a bare `"%s"`: the output
path, each input path, segment names and symbol names.  A Windows path's `\\`
then made the file invalid JSON (`\\b`, `\\t` and `\\U` are taken as escapes or
rejected); a `"` in a segment name ended the string; a Mac Roman byte >= 0x80 in
a name was not UTF-8.

Checks, on one assembly whose output sits under a directory path with
backslashes and whose source names a segment `a"b\\c` plus one with byte 0x8E
(Mac Roman e-acute):
  - the record parses as strict UTF-8 JSON;
  - `output` and `inputs[0].file` equal the paths given on the command line;
  - the segment names round-trip: `a"b\\c`, and U+008E for the 0x8E byte;
  - each symbol's `segment` names one of the segments.
"""
from __future__ import annotations

import argparse
import json
import subprocess
import sys
import tempfile
from pathlib import Path

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


SRC = (b"\t\tMACHINE\tM65816\n"
       b"\t\tSEG\t'a\"b\\c'\n"
       b"first\t\tPROC\tEXPORT\n"
       b"\t\trts\n"
       b"\t\tENDP\n"
       b"\t\tSEG\t'caf\x8e'\n"
       b"second\t\tPROC\tEXPORT\n"
       b"\t\trtl\n"
       b"\t\tENDP\n"
       b"\t\tEND\n")


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    a = ap.parse_args()

    with tempfile.TemporaryDirectory(prefix="asm84_") as td:
        # A subdirectory whose name starts with characters JSON reads as escapes
        # after a backslash (`\b`, `\t`, `\u`).
        sub = Path(td) / "build" / "tmp" / "unit"
        sub.mkdir(parents=True)
        src = sub / "rec.asm"
        src.write_bytes(SRC)
        obj = sub / "rec.obj"
        rec = sub / "rec.json"
        src_arg, obj_arg = str(src), str(obj)
        r = subprocess.run([a.asmiigs, "-o", obj_arg, "--build-json", str(rec), src_arg],
                           capture_output=True, text=True, errors="replace")
        check("assembly succeeds", r.returncode == 0 and obj.exists(),
              (r.stdout + r.stderr).strip()[-300:])
        if not rec.exists():
            check("record written", False)
            return 1

        raw = rec.read_bytes()
        try:
            d = json.loads(raw.decode("utf-8", errors="strict"))
        except (UnicodeDecodeError, json.JSONDecodeError) as e:
            check("record is strict UTF-8 JSON", False, str(e)[:200])
            return 1
        check("record is strict UTF-8 JSON", True)

        check("output path round-trips", d.get("output") == obj_arg,
              f"{d.get('output')!r} vs {obj_arg!r}")
        files = [i.get("file") for i in d.get("inputs") or []]
        check("input path round-trips", files == [src_arg], f"{files!r}")

        names = [s.get("name") for s in d.get("segments") or []]
        check('segment name with " and \\ round-trips', 'a"b\\c' in names, f"{names!r}")
        check("segment name with Mac Roman 0x8E round-trips as U+008E",
              "caf\u008e" in names, f"{names!r}")
        syms = d.get("symbols") or []
        check("symbols listed", {"first", "second"} <= {s.get("name") for s in syms},
              f"{[s.get('name') for s in syms]!r}")
        check("each symbol's segment is a listed segment",
              all(s.get("segment") in names for s in syms))

    print("FAIL" if failures else "PASS", f"({len(failures)} failure(s))" if failures else "")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
