#!/usr/bin/env python3
"""Four server contracts the LSP stated and did not keep.  Ledger LSP-05.

Each of these is the same shape: the server answers, so it looks alive, and the
answer is wrong in a way only a careful reader of the protocol would notice.

1. **`hover` reported `Value: $0000 (0)` for every equate.** `analysis.c` stored
   a hard-coded zero for every symbol it collected, and `hover.c` printed it as
   fact. `wInContent equ $0013` hovered as zero. Literals are now evaluated at
   definition time; an operand the server cannot evaluate is marked
   `SYMF_FORWARD` and hover QUOTES it rather than inventing a number — which is
   the assertion that matters, because "always print the operand text" would
   also make the `$0000` go away while telling the reader nothing.

2. **`didClose` never cleared diagnostics.** The server dropped the document and
   told the client nothing, and the LSP contract puts clearing on the server —
   the client does not do it. Errors from a file you closed stayed on screen for
   the rest of the session, and re-opening it after an edit showed both sets.

3. **`completion` did `(void)params;`** and returned the same ~9.8 KB list of
   every mnemonic plus seven hard-coded directives, for every request in every
   file — never a name the programmer had written, which is the one thing they
   complete most often. It always answered with *something*, so the failure read
   as a short list rather than as a handler that never looked at its arguments.
   The document's own labels, equates and macros now come first, each with the
   right `CompletionItemKind`.

4. **`LSPIIGS_SYNC` could not override anything.** It was read first and then
   overwritten by the client's requested `change` kind, so the one thing an
   override exists for — reproducing a client's behaviour while debugging
   incremental-sync defects — was exactly what it could not do. Both directions
   are asserted, plus that an unrecognised value defers to the client and says
   so rather than being silently dropped.
"""
from __future__ import annotations

import argparse
import json
import os
import re
import subprocess
import sys

SRC = ("wInContent equ $0013\n"
       "count       equ 42\n"
       "mask        equ %1010_1010\n"
       "letter      equ 'A'\n"
       "derived     equ wInContent+4\n"
       "start       lda #wInContent\n")


def framed(obj):
    b = json.dumps(obj).encode()
    return b"Content-Length: " + str(len(b)).encode() + b"\r\n\r\n" + b


def run(server, requests, env_extra=None):
    env = dict(os.environ)
    if env_extra:
        for k, v in env_extra.items():
            if v is None:
                env.pop(k, None)
            else:
                env[k] = v
    else:
        env.pop("LSPIIGS_SYNC", None)
    p = subprocess.run([server], input=b"".join(framed(r) for r in requests),
                       capture_output=True, env=env, timeout=90)
    return (p.stdout.decode("utf-8", "replace"),
            p.stderr.decode("utf-8", "replace"))


def hover_values(out):
    """id -> the markdown body of each hover result."""
    found = {}
    for chunk in out.split("Content-Length:"):
        m = re.search(r'"id":(\d+),"result":\s*\{"contents".*?"value":\s*"(.*?)"\}\s*\}',
                      chunk, re.S)
        if m:
            found[int(m.group(1))] = m.group(2)
    return found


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

    # --- 1. hover values -------------------------------------------------
    reqs = [{"jsonrpc": "2.0", "id": 1, "method": "initialize",
             "params": {"capabilities": {}}},
            {"jsonrpc": "2.0", "method": "textDocument/didOpen",
             "params": {"textDocument": {"uri": "file:///t.s", "languageId": "asm",
                                         "version": 1, "text": SRC}}}]
    for ln in range(6):
        reqs.append({"jsonrpc": "2.0", "id": 10 + ln, "method": "textDocument/hover",
                     "params": {"textDocument": {"uri": "file:///t.s"},
                                "position": {"line": ln, "character": 2}}})
    out, _err = run(args.lspiigs, reqs)
    hov = hover_values(out)
    check("every hover is answered", len(hov) >= 6, sorted(hov))

    WANT = {10: ("$0013", 19), 11: ("$002A", 42), 12: ("$00AA", 170),
            13: ("$0041", 65)}
    for rid, (hexs, dec) in WANT.items():
        body = hov.get(rid, "")
        check("hover on line %d reports %s (%d)" % (rid - 10 + 1, hexs, dec),
              ("Value: %s (%d)" % (hexs, dec)) in body, body[:90])
    # The defect was a literal zero printed as fact; make that impossible to
    # satisfy by accident.
    check("no equate hovers as $0000 (0)",
          not any("Value: $0000 (0)" in b for b in hov.values()),
          [b[:60] for b in hov.values() if "Value: $0000 (0)" in b])
    # An expression is quoted, not invented.
    expr_body = hov.get(14, "")
    check("an expression operand is quoted, not evaluated",
          "wInContent+4" in expr_body and "not evaluated" in expr_body,
          expr_body[:110])
    # A plain label claims no value at all.
    check("a plain label reports no Value line",
          "Value:" not in hov.get(15, ""), hov.get(15, "")[:80])

    # --- 1b. completion offers the document's own symbols ----------------
    #
    # `handle_completion` did `(void)params;` and returned the same list of every
    # mnemonic plus seven hard-coded directives for every request in every file.
    # It always answered with SOMETHING, so the failure read as a short list
    # rather than a handler that never looked at its arguments.
    CSRC = ("wInContent equ $0013\n"
            "myLabel     nop\n"
            "MyMac       macro\n"
            "            endm\n")
    reqs = [{"jsonrpc": "2.0", "id": 1, "method": "initialize",
             "params": {"capabilities": {}}},
            {"jsonrpc": "2.0", "method": "textDocument/didOpen",
             "params": {"textDocument": {"uri": "file:///c.s", "languageId": "asm",
                                         "version": 1, "text": CSRC}}},
            {"jsonrpc": "2.0", "id": 5, "method": "textDocument/completion",
             "params": {"textDocument": {"uri": "file:///c.s"},
                        "position": {"line": 1, "character": 0}}},
            {"jsonrpc": "2.0", "id": 6, "method": "completionItem/resolve",
             "params": {"label": "wInContent", "data": "symbol:wInContent"}}]
    out, _err = run(args.lspiigs, reqs)
    body = [c for c in out.split("Content-Length:") if '"id":5' in c]
    items = re.findall(r'\{"label":"(.*?)","kind":(\d+),"detail":"(.*?)"',
                       body[0] if body else "")
    by_name = {n: (int(k), d) for n, k, d in items}
    check("completion answers", bool(items), len(items))
    check("the document's equate is offered, typed as one",
          by_name.get("wInContent") == (12, "Equate"), by_name.get("wInContent"))
    check("the document's label is offered",
          by_name.get("myLabel") == (14, "Label"), by_name.get("myLabel"))
    check("a macro is offered AS a macro, not a label",
          by_name.get("MyMac") == (3, "Macro"), by_name.get("MyMac"))
    check("the instruction set is still offered",
          by_name.get("LDA", (0, ""))[1] == "65816 Opcode", by_name.get("LDA"))
    # Document symbols must come first: a client that respects sortText should
    # show the name you wrote before 200-odd mnemonics.
    names = [n for n, _k, _d in items]
    doc_idx = [names.index(n) for n in ("wInContent", "myLabel", "MyMac")
               if n in names]
    op_idx = [i for i, (_n, _k, d) in enumerate(items) if d == "65816 Opcode"]
    check("document symbols precede the instruction set",
          bool(doc_idx) and bool(op_idx) and max(doc_idx) < min(op_idx),
          (doc_idx, op_idx[:2]))
    resolved = [c for c in out.split("Content-Length:") if '"id":6' in c]
    check("completionItem/resolve understands a document symbol",
          bool(resolved) and "Defined in this document" in resolved[0],
          resolved[0].strip()[:90] if resolved else "")

    # --- 2. didClose clears diagnostics ----------------------------------
    reqs = [{"jsonrpc": "2.0", "id": 1, "method": "initialize",
             "params": {"capabilities": {}}},
            {"jsonrpc": "2.0", "method": "textDocument/didOpen",
             "params": {"textDocument": {"uri": "file:///bad.s", "languageId": "asm",
                                         "version": 1, "text": "        ??? bogus\n"}}},
            {"jsonrpc": "2.0", "method": "textDocument/didClose",
             "params": {"textDocument": {"uri": "file:///bad.s"}}}]
    out, _err = run(args.lspiigs, reqs)
    pubs = re.findall(r'"diagnostics":\[(.*?)\]\}', out, re.S)
    check("the open document published diagnostics", bool(pubs) and pubs[0].strip(),
          len(pubs))
    check("didClose publishes an EMPTY diagnostics array",
          len(pubs) >= 2 and not pubs[-1].strip(),
          [("empty" if not p.strip() else "nonempty") for p in pubs])

    # --- 3. LSPIIGS_SYNC actually overrides ------------------------------
    def sync_kind(env_val, client_change):
        caps = {"textDocument": {"synchronization": {"change": client_change}}}
        out, err = run(args.lspiigs,
                       [{"jsonrpc": "2.0", "id": 1, "method": "initialize",
                         "params": {"capabilities": caps}}],
                       {"LSPIIGS_SYNC": env_val})
        m = re.search(r'"change":(\d)', out)
        return (int(m.group(1)) if m else -1), err

    k, _ = sync_kind(None, 2)
    check("with no override the client's choice stands", k == 2, k)
    k, _ = sync_kind("full", 2)
    check("LSPIIGS_SYNC=full beats a client asking for incremental", k == 1, k)
    k, _ = sync_kind("incremental", 1)
    check("LSPIIGS_SYNC=incremental beats a client asking for full", k == 2, k)
    k, err = sync_kind("bogus", 1)
    check("an unrecognised LSPIIGS_SYNC defers to the client", k == 1, k)
    check("...and says so rather than dropping it silently",
          "LSPIIGS_SYNC" in err, err.strip().splitlines()[-1][:80] if err.strip() else "")

    print()
    if failures:
        print("FAIL: lsp_server_contracts - %d assertion(s): %s"
              % (len(failures), failures[:6]))
        return 1
    print("PASS: lsp_server_contracts - hover values, didClose clearing, sync override")
    return 0


if __name__ == "__main__":
    sys.exit(main())
