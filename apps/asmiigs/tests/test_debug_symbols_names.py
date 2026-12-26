#!/usr/bin/env python3
"""DEBUG_SYMBOLS file-name parsing: both spellings, blanks, and a malformed name refused.

CI run 49703091195, Unit Tests job: apps/asmiigs/tests/unit/37 has
'DEBUG_SYMBOLS ROSETTA "rosetta_directives.json"' (a format word, then a quoted name).
The directive only knew 'filename[,format]', so it kept the whole operand, quotes
included, as the name and wrote a file literally named 'ROSETTA "rosetta_directives.json"'.
Now: FORMAT "name" and "name"[,FORMAT] both work, blanks around the name and the comma
are trimmed, a comma inside the quotes stays part of the name, and a name that still
holds a quote after unquoting is an error rather than a strange file.
"""
from __future__ import annotations

import argparse
import json
import os
import subprocess
import sys
import tempfile

T = "\t"
failures: list[str] = []


def check(label: str, ok: bool, detail: str = "") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail and not ok else ""))
    if not ok:
        failures.append(label)


def assemble(asm: str, d: str, name: str, directive: str) -> subprocess.CompletedProcess:
    src = os.path.join(d, name + ".asm")
    with open(src, "w") as f:
        f.write(f"{T}{T}ORG{T}$0200\n{T}{T}{directive}\nlab{T}{T}NOP\n{T}{T}END\n")
    return subprocess.run([asm, "-o", os.path.join(d, name + ".omf"), src], cwd=d,
                          stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    a = ap.parse_args()
    asm = os.path.abspath(a.asmiigs)
    with tempfile.TemporaryDirectory() as d:
        cases = [
            ("fmt_first", 'DEBUG_SYMBOLS ROSETTA "a.json"', "a.json", "json"),
            ("fmt_first_lower", "DEBUG_SYMBOLS mame 'b.sym'", "b.sym", "mame"),
            ("name_comma_fmt", 'DEBUG_SYMBOLS "c.sym",MAME', "c.sym", "mame"),
            ("blanks", 'DEBUG_SYMBOLS "d d.json" , JSON', "d d.json", "json"),
            ("comma_in_quotes", 'DEBUG_SYMBOLS "e,f.json"', "e,f.json", "json"),
            ("bare_name", "DEBUG_SYMBOLS g.json", "g.json", "json"),
        ]
        for label, directive, fname, kind in cases:
            before = set(os.listdir(d))
            r = assemble(asm, d, label, directive)
            check(f"{label}: assembles", r.returncode == 0, r.stdout[-300:])
            path = os.path.join(d, fname)
            check(f"{label}: writes {fname!r}", os.path.isfile(path),
                  str(sorted(set(os.listdir(d)) - before)))
            if not os.path.isfile(path):
                continue
            text = open(path, encoding="utf-8").read()
            if kind == "json":
                try:
                    j = json.loads(text)
                    ok = any(s.get("name") == "lab" and s.get("address") == 0x200 for s in j.get("symbols", []))
                except ValueError:
                    ok = False
                check(f"{label}: JSON names lab at $0200", ok, text[:200])
            else:
                check(f"{label}: MAME line", "000200 lab" in text, text[:200])
        stray = [n for n in os.listdir(d) if '"' in n or "'" in n]
        check("no file name holds a quote", not stray, str(stray))
        r = assemble(asm, d, "bad", 'DEBUG_SYMBOLS "bad"x"')
        check("a name with a quote inside is an error", r.returncode != 0 and "malformed file name" in r.stdout,
              r.stdout[-300:])
    if failures:
        print(f"FAILED: {len(failures)}")
        return 1
    print("OK")
    return 0


if __name__ == "__main__":
    sys.exit(main())
