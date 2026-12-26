import json
import os
import subprocess
import sys
import tempfile
import threading
import time
from pathlib import Path


class StreamBuffer:
    def __init__(self, stream):
        self.stream = stream
        self.buf = bytearray()
        self.lock = threading.Lock()
        self.data_event = threading.Event()
        self.closed = False
        self.framing_errors = []   # TST-07: CRLF violations seen
        self.raw = bytearray()     # TST-07: every byte, unmodified
        self.thread = threading.Thread(target=self._reader, daemon=True)
        self.thread.start()

    def _reader(self):
        try:
            while True:
                if hasattr(self.stream, "read1"):
                    chunk = self.stream.read1(4096)
                else:
                    chunk = self.stream.read(4096)
                if not chunk:
                    break
                with self.lock:
                    self.buf.extend(chunk)
                    self.raw.extend(chunk)
                self.data_event.set()
        finally:
            self.closed = True
            self.data_event.set()

    # Ledger TST-07.  This used to split on b"\n" and `.rstrip(b"\r")`, which
    # made the harness ACCEPT bare-LF framing -- and bare-LF framing was
    # exactly the defect (LSP-01) that this suite existed to catch.  A
    # tolerant reader in a conformance harness is not robustness, it is
    # blindness: the one thing the harness must not do is repair its subject.
    #
    # The LSP base protocol requires CRLF.  Violations are recorded in
    # `framing_errors` so a test can assert on them, and the message is still
    # extracted so the failure is reported as "wrong framing" rather than as
    # a timeout with no explanation.
    def _extract_message(self):
        length = None
        idx = 0
        while True:
            nl = self.buf.find(b"\n", idx)
            if nl == -1:
                return None
            raw_line = self.buf[idx:nl]
            if not raw_line.endswith(b"\r"):
                self.framing_errors.append(
                    "header line not CRLF-terminated: %r" % bytes(raw_line[:60]))
            line = raw_line.rstrip(b"\r")
            idx = nl + 1
            if not line:
                break
            if line.lower().startswith(b"content-length:"):
                try:
                    length = int(line.split(b":", 1)[1].strip())
                except ValueError:
                    length = None
        if length is None:
            del self.buf[:idx]
            return None
        total = idx + length
        if len(self.buf) < total:
            return None
        body = bytes(self.buf[idx:total])
        del self.buf[:total]
        try:
            return json.loads(body.decode("utf-8"))
        except json.JSONDecodeError:
            return None

    def read_message(self, timeout=5.0):
        deadline = time.time() + timeout
        while True:
            with self.lock:
                msg = self._extract_message()
            if msg is not None:
                return msg
            if self.closed:
                return None
            if time.time() >= deadline:
                return None
            self.data_event.clear()
            with self.lock:
                msg = self._extract_message()
            if msg is not None:
                return msg
            remaining = deadline - time.time()
            if remaining <= 0:
                return None
            self.data_event.wait(remaining)


class LspClient:
    def __init__(self, exe, timeout):
        self.timeout = timeout
        env = os.environ.copy()
        env["LSPIIGS_SYNC"] = "incremental"
        self.proc = subprocess.Popen(
            [exe],
            stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,
            stderr=subprocess.DEVNULL,
            env=env,
            bufsize=0,
        )
        self.stdout = StreamBuffer(self.proc.stdout)
        self.pending = []

    def send(self, payload):
        data = json.dumps(payload).encode("utf-8")
        header = f"Content-Length: {len(data)}\r\n\r\n".encode("utf-8")
        self.proc.stdin.write(header + data)
        self.proc.stdin.flush()

    def _find_pending(self, predicate):
        for i, msg in enumerate(self.pending):
            if predicate(msg):
                return self.pending.pop(i)
        return None

    def wait_for(self, predicate, timeout=None):
        if timeout is None:
            timeout = self.timeout
        found = self._find_pending(predicate)
        if found is not None:
            return found
        deadline = time.time() + timeout
        while True:
            remaining = deadline - time.time()
            if remaining <= 0:
                return None
            msg = self.stdout.read_message(timeout=remaining)
            if msg is None:
                return None
            if predicate(msg):
                return msg
            self.pending.append(msg)

    def wait_for_id(self, want_id, timeout=None):
        return self.wait_for(lambda m: m.get("id") == want_id, timeout=timeout)

    def wait_for_method(self, method, timeout=None, predicate=None):
        def match(m):
            if m.get("method") != method:
                return False
            return predicate(m) if predicate else True
        return self.wait_for(match, timeout=timeout)

    def terminate(self):
        if self.proc.poll() is not None:
            return
        try:
            self.proc.terminate()
            self.proc.wait(timeout=2)
        except Exception:
            try:
                self.proc.kill()
            except Exception:
                return
            try:
                self.proc.wait(timeout=2)
            except Exception:
                return


def decode_tokens(data):
    tokens = []
    line = 0
    start = 0
    for i in range(0, len(data), 5):
        delta_line, delta_start, length, tok_type, mods = data[i:i + 5]
        line += delta_line
        start = start + delta_start if delta_line == 0 else delta_start
        tokens.append({"line": line, "start": start, "length": length, "type": tok_type, "mods": mods})
    return tokens


def parse_args(argv):
    timeout = 10.0
    exe = None
    i = 0
    while i < len(argv):
        arg = argv[i]
        if arg == "--timeout":
            i += 1
            if i >= len(argv):
                raise ValueError("Missing timeout value")
            timeout = float(argv[i])
        else:
            if exe is not None:
                raise ValueError("Multiple executables provided")
            exe = arg
        i += 1
    if not exe:
        raise ValueError("Missing lspiigs path")
    return exe, timeout


def main():
    try:
        exe, timeout = parse_args(sys.argv[1:])
    except ValueError as exc:
        print(f"Usage: test_integration.py <lspiigs> [--timeout SECONDS] ({exc})", file=sys.stderr)
        return 1

    root_dir = Path(tempfile.mkdtemp(prefix="lspiigs-"))
    root_uri = root_dir.as_uri()
    doc_uri = (root_dir / "test.s").as_uri()

    init = {
        "jsonrpc": "2.0",
        "id": 1,
        "method": "initialize",
        "params": {
            "rootUri": root_uri,
            "capabilities": {
                "textDocument": {
                    "synchronization": {"change": 2}
                }
            },
        },
    }

    client = LspClient(exe, timeout)
    try:
        client.send(init)
        resp = client.wait_for_id(1)
        if not resp or "result" not in resp:
            print("initialize failed", file=sys.stderr)
            return 1

        client.send({"jsonrpc": "2.0", "method": "initialized", "params": {}})

        did_open = {
            "jsonrpc": "2.0",
            "method": "textDocument/didOpen",
            "params": {
                "textDocument": {
                    "uri": doc_uri,
                    "languageId": "asm",
                    "version": 1,
                    "text": "LABEL: LDA #$01\nEQUATE EQU $10\nBAD: FOO #$02\n",
                }
            },
        }
        client.send(did_open)
        diag_msg = client.wait_for_method("textDocument/publishDiagnostics")
        if not diag_msg:
            print("diagnostics missing", file=sys.stderr)
            return 1
        diagnostics = diag_msg.get("params", {}).get("diagnostics", [])
        if not diagnostics:
            print("expected diagnostics but got none", file=sys.stderr)
            return 1

        hover = {
            "jsonrpc": "2.0",
            "id": 2,
            "method": "textDocument/hover",
            "params": {
                "textDocument": {"uri": doc_uri},
                "position": {"line": 0, "character": 8},
            },
        }
        client.send(hover)
        hover_resp = client.wait_for_id(2)
        if not hover_resp or not hover_resp.get("result"):
            print("hover failed", file=sys.stderr)
            return 1

        hover_label = {
            "jsonrpc": "2.0",
            "id": 7,
            "method": "textDocument/hover",
            "params": {
                "textDocument": {"uri": doc_uri},
                "position": {"line": 0, "character": 1},
            },
        }
        client.send(hover_label)
        hover_label_resp = client.wait_for_id(7)
        if not hover_label_resp:
            print("label hover failed", file=sys.stderr)
            return 1
        label_result = hover_label_resp.get("result")
        if not label_result:
            print("label hover should return symbol info", file=sys.stderr)
            return 1
        label_hover_value = label_result.get("contents", {}).get("value", "")
        if "LABEL" not in label_hover_value:
            print("label hover missing symbol name", file=sys.stderr)
            return 1

        completion = {
            "jsonrpc": "2.0",
            "id": 3,
            "method": "textDocument/completion",
            "params": {"textDocument": {"uri": doc_uri}, "position": {"line": 0, "character": 0}},
        }
        client.send(completion)
        if not client.wait_for_id(3):
            print("completion failed", file=sys.stderr)
            return 1

        formatting = {
            "jsonrpc": "2.0",
            "id": 4,
            "method": "textDocument/formatting",
            "params": {"textDocument": {"uri": doc_uri}, "options": {}},
        }
        client.send(formatting)
        if not client.wait_for_id(4):
            print("formatting failed", file=sys.stderr)
            return 1

        tokens = {
            "jsonrpc": "2.0",
            "id": 5,
            "method": "textDocument/semanticTokens/full",
            "params": {"textDocument": {"uri": doc_uri}},
        }
        client.send(tokens)
        tokens_resp = client.wait_for_id(5)
        if not tokens_resp or "result" not in tokens_resp:
            print("semantic tokens failed", file=sys.stderr)
            return 1
        data = tokens_resp["result"].get("data", [])
        decoded = decode_tokens(data)
        lines = ["LABEL: LDA #$01", "EQUATE EQU $10", "BAD: FOO #$02"]
        token_texts = []
        for tok in decoded:
            if tok["line"] < len(lines):
                text = lines[tok["line"]][tok["start"]:tok["start"] + tok["length"]]
                token_texts.append((text, tok["type"]))
        if ("LDA", 0) not in token_texts:
            print("expected mnemonic token missing", file=sys.stderr)
            return 1
        if not any(text.startswith("LABEL") and tok_type == 6 for text, tok_type in token_texts):
            print("expected label token missing", file=sys.stderr)
            return 1
        if ("$01", 3) not in token_texts:
            print("expected numeric token missing", file=sys.stderr)
            return 1
        if ("EQUATE", 6) not in token_texts:
            print("expected equate label token missing", file=sys.stderr)
            return 1

        did_change = {
            "jsonrpc": "2.0",
            "method": "textDocument/didChange",
            "params": {
                "textDocument": {"uri": doc_uri, "version": 2},
                "contentChanges": [{"text": "LABEL: LDA #$01\nEQUATE EQU $10\nNOP\n"}],
            },
        }
        client.send(did_change)
        diag_after = client.wait_for_method("textDocument/publishDiagnostics")
        if not diag_after:
            print("diagnostics update missing", file=sys.stderr)
            return 1
        if diag_after.get("params", {}).get("diagnostics"):
            print("expected diagnostics to clear", file=sys.stderr)
            return 1

        # Phase 24: opening a Pascal source URI must not produce bogus
        # assembler-style "Unknown instruction or macro" diagnostics.
        # Pre-fix, lspiigs ran every document through the asm line parser
        # regardless of languageId / URI extension, so Pascal `program`,
        # `var`, etc. were all flagged as unknown opcodes.  Empty
        # diagnostics is more useful than wrong ones until per-language
        # front-ends land.
        pascal_uri = "file:///tmp/lspiigs_phase24_test.p"
        did_open_pas = {
            "jsonrpc": "2.0",
            "method": "textDocument/didOpen",
            "params": {
                "textDocument": {
                    "uri": pascal_uri,
                    "languageId": "pascal",
                    "version": 1,
                    "text": "program foo;\nvar x: integer;\nbegin x := 7 end.\n",
                }
            },
        }
        client.send(did_open_pas)
        diag_pas = client.wait_for_method(
            "textDocument/publishDiagnostics",
            predicate=lambda m: m.get("params", {}).get("uri") == pascal_uri,
        )
        if not diag_pas:
            print("Pascal didOpen produced no diagnostics message", file=sys.stderr)
            return 1
        if diag_pas.get("params", {}).get("diagnostics"):
            print(
                "Pascal URI should yield empty diagnostics; got "
                + str(diag_pas.get("params", {}).get("diagnostics")),
                file=sys.stderr,
            )
            return 1

        shutdown = {"jsonrpc": "2.0", "id": 6, "method": "shutdown"}
        client.send(shutdown)
        if not client.wait_for_id(6):
            print("shutdown failed", file=sys.stderr)
            return 1

        client.send({"jsonrpc": "2.0", "method": "exit"})
        try:
            client.proc.wait(timeout=5)
        except subprocess.TimeoutExpired:
            client.terminate()
            return 1

        # --- Ledger TST-07 / LSP-01 -------------------------------------
        # Assert on the RAW BYTES the process wrote, not on what the reader
        # was willing to accept.  Until 2026-08-29 this harness split on
        # b"\n" and stripped b"\r", so a server that mis-framed every
        # single response looked perfect to it -- the harness repaired the
        # defect it existed to detect.
        if client.stdout.framing_errors:
            print("LSP framing violations: "
                  + "; ".join(client.stdout.framing_errors[:5]), file=sys.stderr)
            return 1
        raw = bytes(client.stdout.raw)
        if not raw:
            print("server produced no output at all", file=sys.stderr)
            return 1
        if not raw.startswith(b"Content-Length: "):
            print("first bytes are not a Content-Length header: %r" % raw[:60],
                  file=sys.stderr)
            return 1
        # The header block must end with a blank CRLF line, and the count of
        # CRLF must equal the count of LF -- a single bare LF anywhere fails.
        if raw.count(b"\r\n") != raw.count(b"\n"):
            print("bare LF in the response stream (%d LF, %d CRLF)"
                  % (raw.count(b"\n"), raw.count(b"\r\n")), file=sys.stderr)
            return 1
        if b"\r\n\r\n" not in raw:
            print("no CRLFCRLF header terminator in the stream", file=sys.stderr)
            return 1
        return 0
    finally:
        client.terminate()


if __name__ == "__main__":
    sys.exit(main())
