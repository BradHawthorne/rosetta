"""Regression test for .dproj JSON schema.

Runs deasmiigs on a small binary and asserts the emitted .dproj
sidecar has the expected structure:
  - Valid JSON
  - Expected top-level keys
  - call_graph: array of {from, to, kind} with kind in {jsr, jsl}
  - data_edges: array of {from, to, kind} with kind in {read, write}
  - No synthetic caller=0 entries
  - No duplicate edges

Uses the existing testrom shipped fixture if available (skips if
absent — not every checkout carries the binary).
"""

from __future__ import annotations

import argparse
import json
import os
import subprocess
import sys
import tempfile
from pathlib import Path


HEX_RE = r"^0x[0-9A-Fa-f]{6}$"


def fail(msg: str) -> None:
    print(f"FAIL: {msg}", file=sys.stderr)
    sys.exit(1)


def check_edge_entry(e: dict, allowed_kinds: tuple[str, ...], context: str) -> None:
    import re
    for key in ("from", "to", "kind"):
        if key not in e:
            fail(f"{context}: missing key '{key}' in edge {e}")
    if not re.match(HEX_RE, e["from"]):
        fail(f"{context}: 'from' not hex: {e['from']!r}")
    if not re.match(HEX_RE, e["to"]):
        fail(f"{context}: 'to' not hex: {e['to']!r}")
    if e["kind"] not in allowed_kinds:
        fail(f"{context}: unexpected kind {e['kind']!r}; expected one of {allowed_kinds}")


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--deasmiigs", required=True)
    ap.add_argument("--fixture", required=True,
                    help="Path to the testrom shipped .bin fixture")
    args = ap.parse_args()

    if not Path(args.deasmiigs).is_file():
        print(f"SKIP: deasmiigs binary not found: {args.deasmiigs}")
        return 0
    if not Path(args.fixture).is_file():
        print(f"SKIP: fixture not found: {args.fixture}")
        return 0

    with tempfile.TemporaryDirectory() as td:
        out_s = Path(td) / "out.s"
        # deasmiigs writes the .dproj as a sibling of the input binary.
        # Use a staged copy so we control where the sidecar lands.
        staged = Path(td) / "testrom_shipped.bin"
        staged.write_bytes(Path(args.fixture).read_bytes())

        rc = subprocess.call([
            args.deasmiigs, str(staged),
            "--cpu", "65816", "--format", "binary",
            "--load", "0xF800", "--entry", "0xF800",
            "--apple2-rom", "--equates", "--clean",
            "-o", str(out_s),
        ])
        if rc != 0:
            fail(f"deasmiigs exited {rc} on fixture {args.fixture}")

        dproj_path = staged.with_name(staged.name + ".dproj")
        if not dproj_path.is_file():
            fail(f"deasmiigs didn't produce expected .dproj at {dproj_path}")

        with open(dproj_path) as f:
            try:
                d = json.load(f)
            except json.JSONDecodeError as e:
                fail(f".dproj is not valid JSON: {e}")

    # Schema assertions
    for required_key in ("meta", "files", "annotations"):
        if required_key not in d:
            fail(f"missing required top-level key: {required_key}")

    # call_graph present for this fixture (testrom has
    # clear call edges so this must be non-empty).
    if "call_graph" not in d:
        fail("missing 'call_graph' section in .dproj")
    if not isinstance(d["call_graph"], list):
        fail(f"'call_graph' is not a list: {type(d['call_graph'])}")
    if len(d["call_graph"]) == 0:
        fail("'call_graph' is empty — testrom has multiple call edges")

    # No caller=0 (bug fixed in commit a396647)
    for e in d["call_graph"]:
        if e["from"] == "0x000000":
            fail(f"spurious caller=0x000000 edge: {e}")

    # Schema sanity on each entry
    for i, e in enumerate(d["call_graph"]):
        check_edge_entry(e, ("jsr", "jsl"), f"call_graph[{i}]")

    # data_edges is optional but testrom emits some (SWITCHTBL/HEXTBL/LNTBL)
    if "data_edges" in d:
        if not isinstance(d["data_edges"], list):
            fail(f"'data_edges' is not a list: {type(d['data_edges'])}")
        for i, e in enumerate(d["data_edges"]):
            check_edge_entry(e, ("read", "write"), f"data_edges[{i}]")

    # No duplicate edges
    call_keys = set()
    for e in d["call_graph"]:
        k = (e["from"], e["to"], e["kind"])
        if k in call_keys:
            fail(f"duplicate call_graph edge: {k}")
        call_keys.add(k)

    if "data_edges" in d:
        data_keys = set()
        for e in d["data_edges"]:
            k = (e["from"], e["to"], e["kind"])
            if k in data_keys:
                fail(f"duplicate data_edges entry: {k}")
            data_keys.add(k)

    print(f"PASS: .dproj schema valid for {args.fixture}")
    print(f"  call_graph: {len(d['call_graph'])} edges")
    print(f"  data_edges: {len(d.get('data_edges', []))} edges")
    return 0


if __name__ == "__main__":
    sys.exit(main())
