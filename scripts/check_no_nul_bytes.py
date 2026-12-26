#!/usr/bin/env python3
"""No tracked TEXT file may contain a NUL byte.  Ledger DOC-13.

A `\\0` written through a shell heredoc can arrive with the backslash eaten,
leaving a real NUL byte in the source. It compiles to exactly the same thing --
`'<NUL>'` and `'\\0'` are both a character constant of value zero, and inside a
comment it changes nothing at all -- so no test, no build and no review catches
it.

What it does break is every tool that classifies files by content: `grep` reports
"Binary file ... matches" and silently declines to print the line, `git diff`
shows the file as binary, and editors and review tools follow suit. During the
2026-08-31 session `grep -n` skipped `apps/asmiigs/src/expressions.c` twice while
tracing an unrelated defect, which is the cost: a file that quietly stops being
searchable.

Found in **eight** tracked sources, ten bytes in total -- six were `'\\0'`
character constants in `asmiigs` and `deasmiigs`, and four were inside reziigs
comments where Rez's own `\\0x00` hex escape had been mangled to a NUL followed
by the text `x00`. The assembler and decompiler produce byte-identical output
before and after the repair, which is the point: it is invisible until you try to
read the file.

Only text files are checked, by extension allow-list, because the tree tracks
genuine binaries (`.omf`, `.bin`, `.lst`, `.res`) on purpose.
"""
from __future__ import annotations

import argparse
import os
import subprocess
import sys

# Extensions whose content is text by definition.  An allow-list rather than a
# deny-list: a new binary format added later must not start failing this gate.
TEXT_EXT = {
    ".c", ".h", ".cpp", ".hpp", ".cc", ".inc",
    ".py", ".sh", ".ps1", ".cmake", ".txt", ".in",
    ".md", ".rst", ".toml", ".yml", ".yaml", ".json",
    ".s", ".asm", ".aii", ".src", ".macros", ".equ", ".r",
}


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--root", required=True)
    args = ap.parse_args()

    try:
        out = subprocess.run(["git", "ls-files"], cwd=args.root,
                             capture_output=True, text=True, timeout=120)
    except OSError as exc:
        print("SKIP: git unavailable (%s)" % exc)
        return 0
    if out.returncode != 0:
        print("SKIP: not a git checkout")
        return 0

    offenders = []
    for rel in out.stdout.split("\n"):
        rel = rel.strip()
        if not rel:
            continue
        if os.path.splitext(rel)[1].lower() not in TEXT_EXT:
            continue
        path = os.path.join(args.root, rel)
        try:
            with open(path, "rb") as fh:
                data = fh.read()
        except OSError:
            continue
        if b"\x00" not in data:
            continue
        lines = []
        start = 0
        while True:
            i = data.find(b"\x00", start)
            if i < 0:
                break
            lines.append(data[:i].count(b"\n") + 1)
            start = i + 1
        offenders.append((rel, lines))

    if offenders:
        print("FAIL: %d tracked text file(s) contain a NUL byte." % len(offenders))
        for rel, lines in offenders:
            print("    %s  line(s): %s" % (rel, ", ".join(map(str, lines))))
        print()
        print("  A `\\0` written through a shell heredoc can lose its backslash and")
        print("  leave a real NUL. It compiles identically, so nothing else catches")
        print("  it -- but grep, git diff and editors all reclassify the file as")
        print("  binary and stop showing its contents. Replace each NUL with the")
        print("  two characters backslash-zero.")
        return 1

    print("PASS: no tracked text file contains a NUL byte")
    return 0


if __name__ == "__main__":
    sys.exit(main())
