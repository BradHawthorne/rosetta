#!/usr/bin/env python3
"""The LSP transport must frame responses byte-exactly.  Ledger LSP-01, TST-07.

On Windows the CRT opens stdin/stdout in TEXT mode, expanding every LF into
CR LF.  The transport writes `Content-Length: N` CR LF CR LF, so what actually
left the process was `Content-Length: 639` CR CR LF CR CR LF -- the spec's
four-byte separator never appeared.  The Content-Length itself was always
correct, which is why nothing else looked wrong.

**Why CI was green.**  `tests/test_integration.py` splits on `\n` and strips a
trailing `\r`, so it cannot see a doubled CR; `tests/test_transport.c` compares
against a `tmpfile()` rather than the process's stdout, so it never exercises the
mode at all.  Both harnesses are structurally blind to the one thing that was
broken -- this test therefore reads the **raw bytes of a real child process**,
and asserts on their absence as well as their presence.

The stdin half is covered too: CRLF inside the JSON body is legal, and with
stdin in text mode the body byte count came out short, swallowing the next
message's header.
"""
from __future__ import annotations

import argparse
import json
import subprocess
import sys
from pathlib import Path

failures: list[str] = []


def check(label: str, ok: bool, detail: str = "") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def frame(obj) -> bytes:
    body = json.dumps(obj).encode()
    return b"Content-Length: %d\r\n\r\n%s" % (len(body), body)


INIT = {"jsonrpc": "2.0", "id": 1, "method": "initialize",
        "params": {"processId": None, "rootUri": None, "capabilities": {}}}
SHUTDOWN = {"jsonrpc": "2.0", "id": 2, "method": "shutdown"}


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--lspiigs", required=True)
    args = ap.parse_args()
    if not Path(args.lspiigs).exists():
        print("SKIP: lspiigs not present")
        return 0

    print("LSP-01: the response separator is exactly CR LF CR LF")
    out = subprocess.run([args.lspiigs], input=frame(INIT),
                         capture_output=True).stdout
    check("stdout contains the four-byte separator", b"\r\n\r\n" in out,
          repr(out[:40]))
    check("stdout contains no doubled CR", b"\r\r\n" not in out, repr(out[:40]))
    check("no bare LF appears in the header",
          b"\n" not in out.split(b"\r\n\r\n")[0] if b"\r\n\r\n" in out else False)

    if b"\r\n\r\n" in out:
        i = out.index(b"\r\n\r\n") + 4
        header = out[:i].decode("ascii", "replace")
        declared = int(header.split(":")[1].split("\r")[0])
        check("Content-Length matches the bytes that follow",
              declared == len(out) - i, f"declared {declared}, got {len(out) - i}")
        try:
            json.loads(out[i:i + declared].decode())
            check("the body is parseable JSON", True)
        except Exception as e:                                   # noqa: BLE001
            check("the body is parseable JSON", False, str(e)[:60])

    print("\nLSP-01: CRLF inside a body does not desynchronise the stream")
    # A pretty-printed body is legal JSON and contains CRLF; with stdin in text
    # mode the byte count came out short and the next header was swallowed.
    pretty = json.dumps(INIT, indent=2).replace("\n", "\r\n").encode()
    stream = b"Content-Length: %d\r\n\r\n%s" % (len(pretty), pretty) + frame(SHUTDOWN)
    out = subprocess.run([args.lspiigs], input=stream, capture_output=True).stdout
    check("both messages are answered", out.count(b"Content-Length:") >= 2,
          f"{out.count(b'Content-Length:')} response(s)")

    print()
    if failures:
        print(f"FAIL: lsp_framing - {len(failures)} assertion(s): {failures}")
        return 1
    print("PASS: lsp_framing - responses are framed exactly as the protocol requires")
    return 0


if __name__ == "__main__":
    sys.exit(main())
