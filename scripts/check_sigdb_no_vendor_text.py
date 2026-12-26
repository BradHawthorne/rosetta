#!/usr/bin/env python3
"""`sigdb_gen.h` must contain interface FACTS, never vendor declaration text.

Ledger DOC-14.

The distinction this gate enforces, because it is the one that matters and it is
easy to lose:

  * A call number, a dispatcher address, a field's byte offset and width, and
    the interface's own names are **facts with exactly one correct value**.
    Matching the vendor on those is convergence on the only right answer -- and
    the names in particular MUST match, or source written against the real
    interface will not assemble. That is not third-party expression and this
    gate does not touch it.

  * A fragment of someone else's source -- a declaration, a comment, a macro
    body -- is **expression**, and it has no business in a generated fact table.

`sigdb_gen.h` shipped three rows of the second kind, inside a table for `FILE`
(ORCA's private C-stdio struct). The extractor never split a multi-declarator
line, so `unsigned char *_ptr, *_base, *_end;` became a TYPE column reading
`"unsigned char *_ptr, *_base,"` with `*_end` as the name. The same failure lost
`_ptr` and `_base` entirely, gave `next` and `_end` the same offset, and left
three of five widths at 0 -- which `_GSOSREC` rejects outright -- so the table
was unusable as well as poisoned. It was removed; a C library's internals are
not a GS/OS record type, and nothing in the tree or the 194-module corpus
referenced it.

What the checks below look for, and why each is a reliable signal of *source*
rather than *fact*:

  * a comma in a TYPE column -- C only puts one there to separate declarators;
  * a semicolon or brace anywhere in a column -- statement or block punctuation;
  * a comment marker -- prose;
  * an implausibly long column -- a fact is a type name or an identifier.

Deliberately NOT flagged: a leading `*` on a field name (`{"void", "*procPtr"}`)
is C declarator syntax and the ordinary way this table spells a pointer field,
and multi-word C type names (`unsigned long`) are single types, not declarations.
"""
from __future__ import annotations

import argparse
import re
import sys

ROW = re.compile(r'\{\s*"([^"]*)"\s*,\s*"([^"]*)"\s*,\s*(\d+)\s*,\s*(\d+)\s*\}')
MAX_COL = 40


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--header", required=True)
    args = ap.parse_args()

    try:
        text = open(args.header, encoding="utf-8", errors="replace").read()
    except OSError as exc:
        print("FAIL: cannot read %s (%s)" % (args.header, exc))
        return 1

    rows = ROW.findall(text)
    if not rows:
        print("FAIL: no field rows parsed from %s -- the gate is not looking at "
              "what it thinks it is" % args.header)
        return 1

    bad = []
    for typ, name, off, width in rows:
        why = None
        if "," in typ:
            why = "TYPE holds a comma: an unsplit multi-declarator line"
        elif any(c in typ or c in name for c in ";{}"):
            why = "statement or block punctuation in a column"
        elif "/*" in typ or "//" in typ or "/*" in name or "//" in name:
            why = "a comment marker: prose, not a fact"
        elif len(typ) > MAX_COL or len(name) > MAX_COL:
            why = "column longer than %d chars: not a type or identifier" % MAX_COL
        if why:
            bad.append((typ, name, off, width, why))

    if bad:
        print("FAIL: %d row(s) in %s carry declaration text rather than facts."
              % (len(bad), args.header))
        for typ, name, off, width, why in bad:
            print('    { "%s", "%s", %s, %s }' % (typ, name, off, width))
            print("        -> %s" % why)
        print()
        print("  Facts (names, call numbers, offsets, widths) are expected to")
        print("  match the vendor exactly -- there is one correct value and the")
        print("  names must match for source to assemble. A fragment of vendor")
        print("  SOURCE is a different thing and must not ship. Fix the")
        print("  extractor to split declarators, or drop the entry.")
        return 1

    print("PASS: %d field rows, all facts -- no vendor declaration text" % len(rows))
    return 0


if __name__ == "__main__":
    sys.exit(main())
