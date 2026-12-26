#!/usr/bin/env python3
"""A CRLF document must survive editing byte-identically.  Ledger LSP-04.

The line index recorded *where* each line started and threw away *how* it ended:
`build_line_index` overwrote both the `\\r` and the `\\n` with NUL and nothing
remembered which had been there.  Two consequences, and the second corrupts an
edit rather than merely reformatting one.

  * `lsp_doc_to_string` rejoined every line with `\\n`, so the first edit to a
    CRLF document silently rewrote the whole file to LF.  `formatting` returns a
    **whole-document** edit and joined with LF too, so merely formatting a file
    did it -- and it shows up as a diff on every line of the file.

  * `lsp_doc_position_offset` added `strlen(line) + 1` for every preceding line,
    i.e. it assumed a one-byte terminator.

**Those two defects CANCELLED, and the ledger's claim about the second was too
strong.**  `lsp_doc_apply_change` computes offsets against the string
`lsp_doc_to_string` produces -- which was LF-only -- so `+ 1` per line was
correct *for that string*.  Measured against a build with the fix disabled: the
edit-position assertions below PASS on both builds, and only the line-ending
ones fail (3 of 10).  Positions were never mispositioned; they were consistent
with a document the server had already rewritten.  Both halves still had to be
fixed together, because fixing either alone breaks the other: emitting CRLF
while counting one byte per terminator would put every edit N bytes early for
real.  The position assertions stay for exactly that reason -- they are the
guard against half a fix, not evidence of the original defect.
"""
from __future__ import annotations

import argparse
import json
import os
import re
import subprocess
import sys


def framed(obj):
    b = json.dumps(obj).encode()
    return b"Content-Length: " + str(len(b)).encode() + b"\r\n\r\n" + b


def run(server, requests):
    env = dict(os.environ)
    env.pop("LSPIIGS_SYNC", None)
    p = subprocess.run([server], input=b"".join(framed(r) for r in requests),
                       capture_output=True, env=env, timeout=90)
    return p.stdout.decode("utf-8", "replace")


def formatted_text(out):
    """The newText of the last formatting response, unescaped."""
    hits = re.findall(r'"newText":"((?:[^"\\]|\\.)*)"', out)
    if not hits:
        return None
    return json.loads('"' + hits[-1] + '"')


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--lspiigs", required=True)
    args = ap.parse_args()
    if not os.path.exists(args.lspiigs):
        print("SKIP: lspiigs not present")
        return 77

    failures = []

    def check(label, ok, detail=""):
        print("  %s  %s%s" % ("PASS" if ok else "FAIL", label,
                              ("   " + str(detail)) if detail else ""))
        if not ok:
            failures.append(label)

    # Deep enough that a one-byte-per-line drift cannot be mistaken for anything
    # else: the marker sits on line 12, so the old offset arithmetic was 12
    # bytes short of it.
    LINES = ["lbl%02d   nop" % i for i in range(12)] + ["target  nop", "        rts"]

    for eol_name, eol in (("CRLF", "\r\n"), ("LF", "\n")):
        text = eol.join(LINES) + eol
        uri = "file:///%s.s" % eol_name.lower()

        # 1. Round trip with no edit at all: formatting returns a whole-document
        #    edit, so its newText IS the server's idea of the file.
        reqs = [{"jsonrpc": "2.0", "id": 1, "method": "initialize",
                 "params": {"capabilities": {}}},
                {"jsonrpc": "2.0", "method": "textDocument/didOpen",
                 "params": {"textDocument": {"uri": uri, "languageId": "asm",
                                             "version": 1, "text": text}}},
                {"jsonrpc": "2.0", "id": 2, "method": "textDocument/formatting",
                 "params": {"textDocument": {"uri": uri},
                            "options": {"tabSize": 4, "insertSpaces": True}}}]
        got = formatted_text(run(args.lspiigs, reqs))
        check("[%s] formatting preserves the line endings" % eol_name,
              got is not None and (eol in got) and
              (("\r" in got) == (eol == "\r\n")),
              repr(got[:40]) if got else None)
        if got is not None:
            check("[%s] ...and does not mix terminators" % eol_name,
                  got.count("\r") == (got.count("\n") if eol == "\r\n" else 0),
                  (got.count("\r"), got.count("\n")))

        # 2. An incremental edit deep in the document must land where the client
        #    said.  Replace the label on line 12 ("target") with "EDITED".
        reqs = [{"jsonrpc": "2.0", "id": 1, "method": "initialize",
                 "params": {"capabilities": {"textDocument":
                            {"synchronization": {"change": 2}}}}},
                {"jsonrpc": "2.0", "method": "textDocument/didOpen",
                 "params": {"textDocument": {"uri": uri, "languageId": "asm",
                                             "version": 1, "text": text}}},
                {"jsonrpc": "2.0", "method": "textDocument/didChange",
                 "params": {"textDocument": {"uri": uri, "version": 2},
                            "contentChanges": [
                                {"range": {"start": {"line": 12, "character": 0},
                                           "end": {"line": 12, "character": 6}},
                                 "text": "EDITED"}]}},
                {"jsonrpc": "2.0", "id": 2, "method": "textDocument/formatting",
                 "params": {"textDocument": {"uri": uri},
                            "options": {"tabSize": 4, "insertSpaces": True}}}]
        got = formatted_text(run(args.lspiigs, reqs))
        lines = (got or "").replace("\r\n", "\n").split("\n")
        check("[%s] the edit lands on the line the client named" % eol_name,
              len(lines) > 12 and lines[12].startswith("EDITED"),
              lines[10:14] if len(lines) > 13 else lines)
        check("[%s] no earlier line was damaged" % eol_name,
              len(lines) > 12 and all(lines[i].startswith("lbl%02d" % i)
                                      for i in range(12)),
              [l for i, l in enumerate(lines[:12])
               if not l.startswith("lbl%02d" % i)][:3])
        check("[%s] the edit did not change the line endings" % eol_name,
              got is not None and (("\r" in got) == (eol == "\r\n")),
              repr((got or "")[:40]))

    print()
    if failures:
        print("FAIL: lsp_crlf_document - %d assertion(s): %s"
              % (len(failures), failures[:6]))
        return 1
    print("PASS: lsp_crlf_document - CRLF survives formatting and editing")
    return 0


if __name__ == "__main__":
    sys.exit(main())
