#!/usr/bin/env python3
"""A malformed message must not kill the language server.  Ledger LSP-04, LSP-03.

`lsp_read_message()` returned NULL for both a clean EOF and a malformed message,
and `main()` broke out of its loop on NULL -- so a truncated body,
`Content-Length: -5`, a saturating huge value, a header block with no
Content-Length, and an over-cap message each **killed the process with exit 0**,
no error response and no resynchronisation.

Each case here sends the malformed message FIRST and a well-formed `initialize`
SECOND.  The assertion is that the second one is answered: that is what proves
the server survived and resynchronised, rather than merely that it did not
crash.

The framing is written as raw bytes with explicit CRLF, because the defect is in
the framing itself -- using a helper that builds correct headers would test the
helper.
"""
from __future__ import annotations

import argparse
import json
import re
import subprocess
import sys
from pathlib import Path

INIT = json.dumps({"jsonrpc": "2.0", "id": 1, "method": "initialize",
                   "params": {"capabilities": {}}}).encode()
SHUTDOWN = json.dumps({"jsonrpc": "2.0", "id": 99, "method": "shutdown"}).encode()


def framed(payload: bytes) -> bytes:
    return b"Content-Length: %d\r\n\r\n%s" % (len(payload), payload)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--lspiigs", required=True)
    args = ap.parse_args()
    if not Path(args.lspiigs).exists():
        print("SKIP: lspiigs not present")
        return 0

    failures: list[str] = []

    def check(label, ok, detail=""):
        print("  %s  %s%s" % ("PASS" if ok else "FAIL", label,
                              ("   " + str(detail)) if detail else ""))
        if not ok:
            failures.append(label)

    def run(payload: bytes):
        p = subprocess.run([args.lspiigs], input=payload,
                           capture_output=True, timeout=30)
        return p.stdout.decode("utf-8", "replace")

    # Control: a well-formed request on its own is answered.
    out = run(framed(INIT) + framed(SHUTDOWN))
    check("a well-formed initialize is answered",
          '"id":1' in out.replace(" ", ""), out[:80])

    cases = {
        "a negative Content-Length":
            b"Content-Length: -5\r\n\r\n{}",
        "a saturating Content-Length":
            b"Content-Length: 99999999999999999999\r\n\r\n{}",
        "a header block with no Content-Length":
            b"Content-Type: application/json\r\n\r\n",
        "a message over the 10 MiB cap":
            b"Content-Length: 11534336\r\n\r\n{}",
    }
    for label, bad in cases.items():
        out = run(bad + framed(INIT) + framed(SHUTDOWN))
        answered = '"id":1' in out.replace(" ", "")
        check("%s does not kill the server" % label, answered,
              out[:70] if not answered else "")

    # A body SHORTER than its declared length is different in kind and gets its
    # own assertion: the lying length consumes whatever follows, so no later
    # message can be recovered -- that is the stream's fault, not a bug.  What
    # must not happen is the old behaviour, exiting 0 with nothing said.
    p = subprocess.run([args.lspiigs],
                       input=b"Content-Length: 500\r\n\r\n{\"jsonrpc\":\"2.0\"}",
                       capture_output=True, timeout=30)
    err = p.stderr.decode("utf-8", "replace")
    check("a truncated body is reported, not silently swallowed",
          "malformed" in err.lower() or "Malformed" in
          p.stdout.decode("utf-8", "replace"),
          err.strip().splitlines()[-1:])

    print()
    if failures:
        print("FAIL: lsp_malformed_framing - %d assertion(s): %s"
              % (len(failures), failures))
        return 1
    print("PASS: lsp_malformed_framing - malformed framing is answered, not fatal")
    return 0


if __name__ == "__main__":
    sys.exit(main())
