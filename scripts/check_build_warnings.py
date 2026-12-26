#!/usr/bin/env python3
"""Fail when a GCC/Clang build log carries compiler warnings (known issue 5).

The 3.0 clean -Wall -Wextra -Wpedantic build was triaged from 100 unique
warnings down to none: real bugs were fixed and the rest rewritten so the
compiler can see they are safe (docs/RELEASE_3.0.md, known issue 5).  This
keeps it there.  Feed it the output of a clean build:

    cmake --build build --clean-first 2>&1 | tee build.log
    python3 scripts/check_build_warnings.py build.log

Only one warning family is accepted, and it is a linker note, not a compiler
diagnostic: glibc's "the use of 'tmpnam' is dangerous" from test executables.
The tests that use tmpnam() must also build with MSVC on Windows CI, which has
no mkstemp(); the temp files are private to one test run, so the TOCTOU race
the note describes is not a threat there.  Shipped tools do not use tmpnam.
"""
import re
import sys

WARN = re.compile(r'^(?P<loc>[^\s:][^:]*:\d+)(?::\d+)?: warning: (?P<msg>.*)$')
ACCEPTED = (re.compile(r"the use of .tmpnam. is dangerous"),)


def scan(text):
    found = {}
    for line in text.splitlines():
        if not re.search(r': warning: ', line):
            continue
        if any(p.search(line) for p in ACCEPTED):
            continue
        m = WARN.match(line.strip())
        key = (m.group('loc'), m.group('msg')) if m else (line.strip(), '')
        loc = re.sub(r'^.*?/(apps|libs|tools|tests|scripts)/', r'\1/', key[0])
        found[(loc, key[1])] = True
    return sorted(found)


def main(argv):
    if len(argv) != 2:
        print('usage: check_build_warnings.py BUILD_LOG', file=sys.stderr)
        return 2
    with open(argv[1], encoding='utf-8', errors='replace') as f:
        warnings = scan(f.read())
    for loc, msg in warnings:
        print('%s: %s' % (loc, msg))
    if warnings:
        print('FAIL: %d unique compiler warning(s); fix them or justify an '
              'exception in this script' % len(warnings))
        return 1
    print('OK: no compiler warnings')
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
