#!/usr/bin/env python3
"""The server must accept a real handshake and not flag ordinary code.  Ledger LSP-02.

Two independent reasons the server was unusable in an editor, either of which
alone would have been enough:

  * **The token pool was a fixed 1024 entries** at five call sites -- 252
    capability sub-objects parsed and 253 failed, a ceiling around 9.3 KB, while
    a real editor's `initialize` payload is tens of KB.  The handshake was
    rejected.

  * **The addressing-mode retry ladder tried only DIRECT_PAGE after ABSOLUTE.**
    A label operand parses as ABSOLUTE, so every relative branch fell through to
    "Invalid addressing mode": all ten of `BNE BEQ BCC BCS BMI BPL BVC BVS BRA
    BRL` were reported severity-1 on source asmiigs assembles cleanly.  That is
    a red squiggle on nearly every line of ordinary assembly.

The branch assertion is `== 0`, not "fewer than before": a partial ladder that
rescued some branches and not others would be just as unusable.
"""
from __future__ import annotations

import argparse
import json
import subprocess
import sys
from pathlib import Path

BRANCHES = ("        LONGA ON\n"
            "t       START\n"
            "lbl     NOP\n"
            + "".join(f"        {op} lbl\n" for op in
                      ("BNE", "BEQ", "BCC", "BCS", "BMI",
                       "BPL", "BVC", "BVS", "BRA", "BRL"))
            + "        RTL\n        END\n")

failures: list[str] = []


def check(label: str, ok: bool, detail: str = "") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def frame(obj) -> bytes:
    b = json.dumps(obj).encode()
    return b"Content-Length: %d\r\n\r\n%s" % (len(b), b)


def init(caps=None) -> bytes:
    return frame({"jsonrpc": "2.0", "id": 1, "method": "initialize",
                  "params": {"processId": None, "rootUri": None,
                             "capabilities": caps if caps is not None else {}}})


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--lspiigs", required=True)
    args = ap.parse_args()
    if not Path(args.lspiigs).exists():
        print("SKIP: lspiigs not present")
        return 0

    def talk(payload: bytes) -> bytes:
        return subprocess.run([args.lspiigs], input=payload,
                              capture_output=True).stdout

    print("LSP-02: a realistic initialize is accepted")
    for n in (100, 253, 400, 800):
        caps = {f"cap{i}": {"dynamicRegistration": True, "willSave": True,
                            "extra": [1, 2, 3]} for i in range(n)}
        payload = init(caps)
        out = talk(payload)
        check(f"{n} capability sub-objects ({len(payload) // 1024} KB) answered",
              b'"id":1' in out, f"{len(out)} bytes back")

    print("\nLSP-02: ordinary branch instructions produce no diagnostics")
    out = talk(init() + frame(
        {"jsonrpc": "2.0", "method": "textDocument/didOpen",
         "params": {"textDocument": {"uri": "file:///br.s", "languageId": "asm",
                                     "version": 1, "text": BRANCHES}}}))
    n = out.count(b"Invalid addressing mode")
    check("no 'Invalid addressing mode' on any of the ten branches", n == 0,
          f"{n} diagnostic(s)")

    print()
    if failures:
        print(f"FAIL: lsp_capabilities - {len(failures)} assertion(s): {failures}")
        return 1
    print("PASS: lsp_capabilities - the handshake parses and clean source stays clean")
    return 0


if __name__ == "__main__":
    sys.exit(main())
