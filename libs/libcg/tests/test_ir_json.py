#!/usr/bin/env python3
"""Assert on the p-code IR as data, not as prose.  Ledger INT-06.

Why this test exists
--------------------
CG-01 (signed 32/64-bit comparisons return the inverted answer) and CG-02
(`-O1`/`-O2` miscompile every program tested) are both lowering defects, and
neither was observed by any oracle in this tree.  The value harness runs only at
`-O0` and asserts on final values; when it goes red it says "the program printed
the wrong number", which is true and nearly useless for locating the pass at
fault.

An IR assertion is the cheap complement: it is orders of magnitude faster than a
value run, it needs no simulator or emulator, and when it moves it names the
construct whose lowering changed.

What it asserts, and what it deliberately does not
--------------------------------------------------
NOT a whole-file golden.  A byte-exact golden over every node would go red on
any unrelated change to any pass, and a test that cries wolf gets deleted or
ignored -- the tree already has four drivers that cannot fail, and adding one
that always fails is the mirror mistake.

Instead: the *shape* of a handful of lowerings that must not silently change,
plus the two properties the format itself has to have (well-formed, and
deterministic run to run).  Each assertion names what a failure would mean.
"""
from __future__ import annotations

import argparse
import json
import subprocess
import sys
import tempfile
from pathlib import Path

failures: list[str] = []


def check(label: str, ok: bool, detail: str = "") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def compile_ir(cc: str, src: Path, out_json: Path, extra: list[str] | None = None):
    cmd = [cc, str(src), "-o", str(src.with_suffix(".s")),
           "--dump-ir-json", str(out_json)] + (extra or [])
    r = subprocess.run(cmd, capture_output=True, text=True)
    if not out_json.exists():
        return None, r
    try:
        return json.loads(out_json.read_text(encoding="utf-8")), r
    except json.JSONDecodeError as e:
        print(f"      invalid JSON: {e}")
        return None, r


def ops(fn: dict) -> list[str]:
    return [n["op"] for n in fn["nodes"]]


def find_fn(doc: dict, name: str) -> dict | None:
    return next((f for f in doc["functions"] if f["name"] == name), None)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--cciigs", required=True)
    args = ap.parse_args()
    if not Path(args.cciigs).exists():
        print(f"SKIP: cciigs not present ({args.cciigs})")
        return 0

    tmp = Path(tempfile.mkdtemp(prefix="irjson_"))
    src = tmp / "t.c"
    src.write_text(
        "int g = 7;\n"
        "int add(int a, int b) { return a + b; }\n"
        "long cmp_signed(long a, long b) { return a < b; }\n"
        "void main(void) { volatile int *p = (int*)0x4000; *p = add(g, 5); }\n",
        encoding="utf-8")

    doc, r = compile_ir(args.cciigs, src, tmp / "ir.json")
    if doc is None:
        print(f"FAIL: no IR JSON produced\n{r.stdout}\n{r.stderr}")
        return 1

    print("FORMAT")
    check("schema is declared", doc.get("schema") == "rosetta-pcode-ir-v1",
          str(doc.get("schema")))
    check("totals present", set(doc.get("totals", {})) ==
          {"functions", "globals", "strings", "nodes"})
    check("every node has the uniform shape",
          all(set(n) >= {"i", "op", "type", "q", "r", "s", "str", "operand", "line"}
              for f in doc["functions"] for n in f["nodes"]),
          "a consumer must not need an opcode switch to parse this")

    print("\nDETERMINISM -- a golden is worthless if the emitter is not stable")
    doc2, _ = compile_ir(args.cciigs, src, tmp / "ir2.json")
    check("two runs produce identical IR",
          (tmp / "ir.json").read_bytes() == (tmp / "ir2.json").read_bytes())

    print("\nLOWERING SHAPE -- these must not change silently")
    add = find_fn(doc, "add")
    check("add() was lowered", add is not None)
    if add:
        o = ops(add)
        check("add(): two param loads then an integer add",
              o[:4] == ["PC_ENT", "PC_LOP", "PC_LOP", "PC_ADI"], " ".join(o[:5]))
        check("add(): the two params are at distinct offsets",
              add["nodes"][1]["q"] != add["nodes"][2]["q"],
              f'q={add["nodes"][1]["q"]},{add["nodes"][2]["q"]}')
        check("add(): returns", "PC_RET" in o)

    mn = find_fn(doc, "main")
    check("main() was lowered", mn is not None)
    if mn:
        ldc = [n for n in mn["nodes"] if n["op"] == "PC_LDC"]
        check("main(): the 0x4000 literal survives as a constant",
              any(n["operand"] == 0x4000 for n in ldc),
              str([n["operand"] for n in ldc]))
        check("main(): the call to add() is present and named",
              any(n["op"].startswith("PC_C") and n["str"] == "add"
                  for n in mn["nodes"]),
              str([(n["op"], n["str"]) for n in mn["nodes"] if n["str"]]))

    cs = find_fn(doc, "cmp_signed")
    check("cmp_signed() was lowered", cs is not None)
    if cs:
        # Ledger CG-01 lives downstream of this node, in gen.c's handling of the
        # runtime comparator's result.  Asserting the p-code shape here means a
        # change in WHICH comparison is emitted shows up as an IR diff rather
        # than as a wrong number three stages later.
        o = ops(cs)
        check("cmp_signed(): emits a less-than comparison",
              any("LES" in x or "LT" in x for x in o), " ".join(o))

    print("\nGLOBALS")
    check("the global is recorded with its size",
          any(g["name"] == "g" and g["bytes"] == 2 for g in doc["globals"]),
          str(doc["globals"]))

    print()
    if failures:
        print(f"FAIL: ir-json - {len(failures)} assertion(s): {failures}")
        return 1
    print("PASS: ir-json - format uniform, emitter deterministic, "
          "lowering shapes intact")
    return 0


if __name__ == "__main__":
    sys.exit(main())
