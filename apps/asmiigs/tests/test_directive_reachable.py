#!/usr/bin/env python3
"""Every directive with a handler is reachable from source.  Ledger ASM-24.

asmiigs named its directives in TWO tables: the dispatcher's `{"NAME", DIR_x}`
rows in `directives.c`, and `parser.c`'s `directives[]` whitelist that decides
whether a mnemonic is routed to the dispatcher at all.  224 names were in the
first and not the second, so their handlers could not be reached by any source
-- `REPT`/`TIMES`/`ENDREP` among them, and whole handlers (`DIR_SETDP`,
`DIR_LOCAL`, `DIR_CRC16`, ...) were dead code.

The parity test blessed all 224 in `directive_parity_baseline.txt`, which is the
shape this ledger keeps objecting to: a baseline reads as "known and accepted"
when it means "never tried".  `REPT 3 / nop / ENDR` sat on that list while it
assembled its body ONCE.

A second hand-maintained list cannot be kept in step with the first, so
`is_directive` now asks the dispatch table directly.  This test is the
behavioural check that replaces the text-level one: it DRIVES every name in the
dispatch table through the assembler and asserts none of them is reported as
unknown.

Two controls, because "no name is unknown" is trivially satisfiable:

  * a name that is genuinely not a directive MUST still be rejected.  Without
    this, an `is_directive` that returned true for everything would pass.
  * the reverse direction is checked too: a name in the whitelist with no
    dispatch handler is the "accepts the line and silently does nothing"
    failure, which is worse than a rejection.
"""
from __future__ import annotations

import os
import re
import subprocess
import sys
import tempfile

ASM = os.environ.get("ASMIIGS_BIN")
DIRECTIVES_C = os.environ.get("DIRECTIVES_C")
PARSER_C = os.environ.get("PARSER_C")

TAB = chr(9)
NL = chr(10)

UNKNOWN = re.compile(r"Unknown instruction or macro|Unknown directive")

# Names that are deliberately NOT reachable as bare mnemonics.  Each needs a
# reason; an empty list is the goal and is what this currently is.
EXPECTED_UNREACHABLE: dict[str, str] = {}

# Whitelisted names with no dispatch row.  These are NOT drift: `assembler.c`
# intercepts the loop and conditional constructs before `process_directive` is
# reached, exactly as it does for `USE`.  The exception is proven rather than
# assumed -- each is driven below and must NOT report "unknown", which is what
# distinguishes "handled somewhere else" from "handled nowhere".  `IFE`, `IFN`
# and `IFNE` used to sit here and were removed from the whitelist instead:
# they reported `Unknown directive`, and their semantics differ between
# assembler families, so implementing them would have meant guessing.
HANDLED_BEFORE_DISPATCH = {
    "WHILE":    "assembler.c collects the loop body; there is no dispatch row",
    "ENDWHILE": "closes the above, same machinery",
    "ELSEIF":   "conditional-assembly state in assembler.c, like ELSE/ENDIF",
}


def dispatch_names(path):
    src = open(path, encoding="utf-8", errors="replace").read()
    return sorted(set(re.findall(r'\{\s*"([^"]+)"\s*,\s*DIR_', src)))


def whitelist_names(path):
    src = open(path, encoding="utf-8", errors="replace").read()
    i = src.index("static const char *directives[] = {")
    # Stop at the NULL sentinel, not at the first `};`: quoted text inside the
    # array's own comments would otherwise be scraped as directive names.
    j = src.index("NULL", i)
    return sorted(set(n for n in re.findall(r'"([^"]*)"', src[i:j])
                      if n and " " not in n))


def main() -> int:
    if not ASM or not os.path.exists(ASM):
        print("SKIP: ASMIIGS_BIN not set or missing")
        return 77
    if not DIRECTIVES_C or not os.path.exists(DIRECTIVES_C):
        print("SKIP: DIRECTIVES_C not set or missing")
        return 77

    failures = []

    def check(label, ok, detail=""):
        print("  %s  %s%s" % ("PASS" if ok else "FAIL", label,
                              ("   " + str(detail)) if detail else ""))
        if not ok:
            failures.append(label)

    names = dispatch_names(DIRECTIVES_C)
    check("the dispatch table was located", len(names) > 100,
          "%d names" % len(names))

    unreachable = []
    with tempfile.TemporaryDirectory() as td:
        src = os.path.join(td, "t.s")
        omf = os.path.join(td, "t.omf")

        def drive(mnemonic):
            with open(src, "w", encoding="ascii", newline="\n") as fh:
                fh.write("\t\tMACHINE 65816\n\t\tSTART\n\t\t%s\n\t\tEND\n"
                         % mnemonic)
            r = subprocess.run([ASM, src, "-o", omf], capture_output=True,
                               text=True, timeout=60)
            return r.stdout + r.stderr

        for n in names:
            if UNKNOWN.search(drive(n)):
                unreachable.append(n)

        # The control.  If this does NOT report unknown, the assertion above
        # proves nothing.
        bogus = drive("NOTADIRECTIVEATALL")
        check("a genuinely unknown mnemonic is still rejected",
              bool(UNKNOWN.search(bogus)), bogus.strip()[:110])

    unexpected = [n for n in unreachable if n not in EXPECTED_UNREACHABLE]
    check("every dispatch-table name reaches its handler (%d names)" % len(names),
          not unexpected,
          "%d unreachable: %s" % (len(unexpected), unexpected[:12]))

    # Reverse direction: whitelisted but not dispatched = accepted and ignored.
    if PARSER_C and os.path.exists(PARSER_C):
        dispatch = set(n.upper().lstrip(".") for n in names)
        orphans = [n for n in whitelist_names(PARSER_C)
                   if n.upper().lstrip(".") not in dispatch]
        unexplained = [n for n in orphans
                       if n.upper() not in HANDLED_BEFORE_DISPATCH]
        check("every whitelisted name is dispatched or documented",
              not unexplained,
              "%d undocumented orphan(s): %s" % (len(unexplained),
                                                 unexplained[:12]))
        # An exception is only worth having if it is true.  Drive each one:
        # "handled before dispatch" and "handled nowhere" look identical in the
        # tables and completely different here.
        with tempfile.TemporaryDirectory() as td2:
            src2 = os.path.join(td2, "u.s")
            omf2 = os.path.join(td2, "u.omf")
            for n, why in sorted(HANDLED_BEFORE_DISPATCH.items()):
                with open(src2, "w", encoding="ascii",
                          newline=NL) as fh:
                    fh.write(TAB + TAB + "MACHINE 65816" + NL +
                             TAB + TAB + "START" + NL +
                             TAB + TAB + n + NL +
                             TAB + TAB + "END" + NL)
                r = subprocess.run([ASM, src2, "-o", omf2],
                                   capture_output=True, text=True, timeout=60)
                out = r.stdout + r.stderr
                check("  %s is handled before dispatch (%s)" % (n, why),
                      not UNKNOWN.search(out), out.strip()[:100])
    else:
        print("  ---   reverse direction skipped (PARSER_C unset)")

    print()
    if failures:
        print("FAIL: directive_reachable - %d assertion(s): %s"
              % (len(failures), failures[:6]))
        return 1
    print("PASS: directive_reachable - all %d dispatch-table directives are "
          "reachable" % len(names))
    return 0


if __name__ == "__main__":
    sys.exit(main())
