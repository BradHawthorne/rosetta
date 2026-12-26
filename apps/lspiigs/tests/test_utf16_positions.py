#!/usr/bin/env python3
"""LSP positions are UTF-16 code-unit offsets.  Ledger LSP-05.

The specification defines `Position.character` as an offset in **UTF-16 code
units**; lspiigs used it as a byte offset.  On a line containing any non-ASCII
character the two diverge, and the divergence is silent: the spec-correct index
lands mid-token and the server answers null, while the byte index -- which no
conforming client will ever send -- works.  Measured on

    "      LDA VAL   ; <three accented e's> VAL"

the spec index 22 returned nothing and byte index 25 hit.  Every editor sends the
former, so `definition` and `hover` were dead on any file with an accented
comment.

Two causes, and the second is the one that produces a *wrong answer* rather than
no answer: `is_asm_identifier_char` used `isalnum`, which is ASCII-only, so any
byte of a UTF-8 sequence terminated the identifier -- ` LDA CAFÉ` tokenised as
`CAF` and raised a false `Undefined symbol 'CAF'` on a valid line.

Both are asserted through the real server over the wire, because a unit test of
the conversion function alone would not have caught that the handlers never
called it.
"""
from __future__ import annotations

import json
import os
import subprocess
import sys
import tempfile
import threading
import time

LSP = os.environ.get("LSPIIGS_BIN")

# Column indices, counted two ways, for:  "      LDA VAL   ; ééé VAL"
#   bytes  : each é is two bytes
#   UTF-16 : each é is one code unit
LINE = "      LDA VAL   ; ééé VAL"
SRC = "VAL      EQU $1234\n" + LINE + "\n"

# The SECOND `VAL`, after the accented run.  `str.index` counts characters,
# which for this line equals UTF-16 code units (every character is in the
# BMP); the byte offset differs because each accented e is two bytes.
UTF16_COL = LINE.index("VAL", LINE.index(";"))
BYTE_COL = len(LINE[:UTF16_COL].encode("utf-8"))
assert BYTE_COL != UTF16_COL, "fixture must actually distinguish the two"


class Client:
    def __init__(self, path):
        self.p = subprocess.Popen([path], stdin=subprocess.PIPE,
                                  stdout=subprocess.PIPE,
                                  stderr=subprocess.DEVNULL)
        self.buf = bytearray()
        self.lock = threading.Lock()
        threading.Thread(target=self._read, daemon=True).start()

    def _read(self):
        while True:
            b = self.p.stdout.read(1)
            if not b:
                break
            with self.lock:
                self.buf.extend(b)

    def send(self, obj):
        body = json.dumps(obj).encode("utf-8")
        self.p.stdin.write(b"Content-Length: %d\r\n\r\n" % len(body) + body)
        self.p.stdin.flush()

    def wait_for_id(self, want, timeout=6.0):
        deadline = time.time() + timeout
        while time.time() < deadline:
            with self.lock:
                data = bytes(self.buf)
            idx = 0
            while True:
                h = data.find(b"\r\n\r\n", idx)
                if h < 0:
                    break
                head = data[idx:h].decode("ascii", "replace")
                n = 0
                for ln in head.split("\r\n"):
                    if ln.lower().startswith("content-length:"):
                        n = int(ln.split(":", 1)[1].strip())
                body = data[h + 4:h + 4 + n]
                if len(body) < n:
                    break
                try:
                    msg = json.loads(body.decode("utf-8"))
                    if msg.get("id") == want:
                        return msg
                except Exception:               # noqa: BLE001
                    pass
                idx = h + 4 + n
            time.sleep(0.05)
        return None

    def close(self):
        try:
            self.p.kill()
        except Exception:                       # noqa: BLE001
            pass


def main() -> int:
    if not LSP or not os.path.exists(LSP):
        print("SKIP: LSPIIGS_BIN not set or missing")
        return 77

    failures = []

    def check(label, ok, detail=""):
        print("  %s  %s%s" % ("PASS" if ok else "FAIL", label,
                              ("   " + str(detail)) if detail else ""))
        if not ok:
            failures.append(label)

    with tempfile.TemporaryDirectory() as td:
        src = os.path.join(td, "u.s")
        with open(src, "w", encoding="utf-8") as fh:
            fh.write(SRC)
        uri = "file:///" + src.replace("\\", "/").lstrip("/")

        c = Client(LSP)
        try:
            c.send({"jsonrpc": "2.0", "id": 1, "method": "initialize",
                    "params": {"processId": None, "rootUri": None,
                               "capabilities": {}}})
            check("server initializes", c.wait_for_id(1) is not None)
            c.send({"jsonrpc": "2.0", "method": "initialized", "params": {}})
            c.send({"jsonrpc": "2.0", "method": "textDocument/didOpen",
                    "params": {"textDocument": {"uri": uri, "languageId": "asm65816",
                                                "version": 1, "text": SRC}}})
            time.sleep(0.3)

            def definition_at(col, rid):
                c.send({"jsonrpc": "2.0", "id": rid,
                        "method": "textDocument/definition",
                        "params": {"textDocument": {"uri": uri},
                                   "position": {"line": 1, "character": col}}})
                return c.wait_for_id(rid)

            spec = definition_at(UTF16_COL, 10)
            check("the SPEC-correct UTF-16 column resolves (char %d)" % UTF16_COL,
                  bool(spec and spec.get("result")), spec)

            # And the byte column, which used to be the one that worked, must
            # now miss -- otherwise the conversion is a no-op that happens to
            # accept both.
            byte = definition_at(BYTE_COL, 11)
            check("  ...and the byte column (%d) no longer does" % BYTE_COL,
                  not (byte and byte.get("result")), byte)

            # Non-ASCII identifiers must not be split into false diagnostics.
            src2 = "CAFÉ     EQU $10\n         LDA CAFÉ\n"
            uri2 = uri + "2"
            c.send({"jsonrpc": "2.0", "method": "textDocument/didOpen",
                    "params": {"textDocument": {"uri": uri2,
                                                "languageId": "asm65816",
                                                "version": 1, "text": src2}}})
            time.sleep(0.3)
            with c.lock:
                seen = bytes(c.buf).decode("utf-8", "replace")
            # The LSP tokenizer must not split at the ASCII prefix.  The
            # remaining diagnostic names the WHOLE identifier, which is the
            # correct tokenisation -- that asmiigs's own line parser then
            # rejects a non-ASCII LABEL is an assembler question (its accepted
            # identifier charset), not an LSP one, and is left alone here rather
            # than changed on this test's say-so.
            check("no 'Undefined symbol' for the ASCII PREFIX of a UTF-8 name",
                  "symbol 'CAF'" not in seen,
                  [l for l in seen.split("Content-Length") if "CAF" in l][:1])

            c.send({"jsonrpc": "2.0", "id": 99, "method": "shutdown"})
            c.wait_for_id(99)
            c.send({"jsonrpc": "2.0", "method": "exit"})
        finally:
            c.close()

    print()
    if failures:
        print("FAIL: utf16_positions - %d assertion(s): %s"
              % (len(failures), failures[:5]))
        return 1
    print("PASS: utf16_positions - positions are UTF-16, identifiers are UTF-8")
    return 0


if __name__ == "__main__":
    sys.exit(main())
