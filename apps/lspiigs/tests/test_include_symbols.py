#!/usr/bin/env python3
"""Symbols from an INCLUDEd file are not reported undefined.  Ledger LSP-05.

The analyser only ever saw the buffer the editor had open, so every file that
pulls in `stdlib/include/*.equ` was blanketed with `Undefined symbol` hints --
one on every hardware equate it used.  That is worse than having no hints at
all: it trains the reader to ignore the problem list, which is where the real
diagnostics also live.

`INCLUDE`/`COPY`/`PUT`/`USE` operands are now resolved against the including
file's own directory and against a `stdlib/include` directory found by walking
up from it, and the included file's labels are merged into the symbol table --
recursively, depth-capped, with the included symbols marked unresolved so hover
still declines to state a value the server never computed.

Both directions are asserted, because "stop emitting undefined-symbol hints" is
satisfiable by deleting the check:

  * a name defined ONLY in the included file must produce no hint;
  * a name defined nowhere must STILL produce one;
  * an include the server cannot find must leave the hints exactly as they were
    and must not invent a diagnostic about the missing path -- a missing
    include is a build-configuration fact this server does not have.

The nested case is separate because the shipped equates include each other, and
a one-level implementation would look correct on the flat fixture.
"""
from __future__ import annotations

import argparse
import json
import os
import re
import subprocess
import sys
import tempfile


def framed(obj):
    b = json.dumps(obj).encode()
    return b"Content-Length: " + str(len(b)).encode() + b"\r\n\r\n" + b


def run(server, requests):
    env = dict(os.environ)
    env.pop("LSPIIGS_SYNC", None)
    p = subprocess.run([server], input=b"".join(framed(r) for r in requests),
                       capture_output=True, env=env, timeout=90)
    return p.stdout.decode("utf-8", "replace")


def undefined_names(out):
    """Every name the server called undefined, across all publishes."""
    return set(re.findall(r"Undefined symbol '([^']+)'", out))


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

    def analyse(path, text):
        uri = "file:///" + path.replace("\\", "/").lstrip("/")
        reqs = [{"jsonrpc": "2.0", "id": 1, "method": "initialize",
                 "params": {"capabilities": {}}},
                {"jsonrpc": "2.0", "method": "textDocument/didOpen",
                 "params": {"textDocument": {"uri": uri, "languageId": "asm",
                                             "version": 1, "text": text}}}]
        return undefined_names(run(args.lspiigs, reqs))

    with tempfile.TemporaryDirectory() as td:
        # equates.equ defines KBD and includes more.equ, which defines SPKR.
        with open(os.path.join(td, "more.equ"), "w", newline="\n") as fh:
            fh.write("SPKR     equ $C030\n")
        with open(os.path.join(td, "equates.equ"), "w", newline="\n") as fh:
            fh.write("KBD      equ $C000\n"
                     "         include 'more.equ'\n")

        main_path = os.path.join(td, "main.s")
        SRC = ("         include 'equates.equ'\n"
               "         lda KBD\n"
               "         sta SPKR\n"
               "         lda NoSuchThing\n"
               "         rts\n")
        with open(main_path, "w", newline="\n") as fh:
            fh.write(SRC)

        undef = analyse(main_path, SRC)
        check("a symbol from the included file is not flagged (KBD)",
              "KBD" not in undef, sorted(undef))
        check("a symbol from a NESTED include is not flagged (SPKR)",
              "SPKR" not in undef, sorted(undef))
        check("a genuinely undefined name is still flagged (NoSuchThing)",
              "NoSuchThing" in undef, sorted(undef))

        # The control: with the include line removed, KBD and SPKR come back.
        NOINC = SRC.replace("         include 'equates.equ'\n", "")
        undef2 = analyse(main_path, NOINC)
        check("  ...and without the include they ARE flagged",
              "KBD" in undef2 and "SPKR" in undef2, sorted(undef2))

        # An unresolvable include changes nothing and invents no diagnostic.
        MISSING = SRC.replace("equates.equ", "nosuchfile.equ")
        out = run(args.lspiigs, [
            {"jsonrpc": "2.0", "id": 1, "method": "initialize",
             "params": {"capabilities": {}}},
            {"jsonrpc": "2.0", "method": "textDocument/didOpen",
             "params": {"textDocument": {
                 "uri": "file:///" + main_path.replace("\\", "/").lstrip("/"),
                 "languageId": "asm", "version": 1, "text": MISSING}}}])
        undef3 = undefined_names(out)
        check("a missing include leaves the hints unchanged",
              "KBD" in undef3 and "NoSuchThing" in undef3, sorted(undef3))
        check("  ...and invents no diagnostic about the path",
              "nosuchfile" not in out, "")

        # A local definition must still win: same name defined in the document.
        LOCAL = ("KBD      equ $1234\n"
                 "         include 'equates.equ'\n"
                 "         lda KBD\n"
                 "         rts\n")
        out2 = run(args.lspiigs, [
            {"jsonrpc": "2.0", "id": 1, "method": "initialize",
             "params": {"capabilities": {}}},
            {"jsonrpc": "2.0", "method": "textDocument/didOpen",
             "params": {"textDocument": {
                 "uri": "file:///" + main_path.replace("\\", "/").lstrip("/"),
                 "languageId": "asm", "version": 1, "text": LOCAL}}}])
        check("a local definition is not reported as a duplicate of an include",
              "Duplicate symbol 'KBD'" not in out2, "")

    print()
    if failures:
        print("FAIL: include_symbols - %d assertion(s): %s"
              % (len(failures), failures[:6]))
        return 1
    print("PASS: include_symbols - included symbols resolve, unknown names "
          "still do not, and a missing include changes nothing")
    return 0


if __name__ == "__main__":
    sys.exit(main())
