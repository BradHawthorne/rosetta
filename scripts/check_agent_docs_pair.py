#!/usr/bin/env python3
"""`CLAUDE.md` and `AGENTS.md` must agree on the facts.  Ledger DOC-09.

The two files are ~85% byte-identical **by design**: different agent harnesses
look for different filenames, so both must exist and both must be correct.
Neither is generated from the other, which means every correction has to be
applied twice -- and as of the 2026-08-28 audit four errors were unique to
`CLAUDE.md` because that did not happen.

Byte-identity is the wrong check: the title, the audience sentence and some
phrasing differ on purpose.  What must never differ is a *fact*.  This asserts
the small set of claims that are both load-bearing and easy to get wrong, and
cross-checks the ones that have a machine-readable source:

  * the CTest registration count, against a live `ctest -N` when one is given;
  * the canonical version, against `platform/include/rosetta_version.h`;
  * the tool and library counts;
  * that both point at the same active ledger.

A fact that appears in one file and not the other is a failure too -- that
asymmetry is exactly how the four unique errors arose.
"""
from __future__ import annotations

import argparse
import json
import re
import subprocess
import sys
from pathlib import Path

CTEST_TOTAL = r"\*\*(\d+) (?:CTest registrations|of \d+ passing)\*\*"
OPTIONAL_TESTS = {"romiigs_core", "romiigs_gui"}
# Registered only on Windows (CMakeLists.txt: if(WIN32 AND Python3_Interpreter_FOUND)).
# The documented total is the Windows inventory, so on other hosts these two are
# absent by design: 948 - 2 optional - 2 Windows-only = 944 on Ubuntu and macOS CI.
WINDOWS_ONLY_TESTS = {"platform_system_dlls_only", "platform_test_launcher"}

FACTS = [
    ("canonical version", r"\*\*3\.0\.2\*\*"),
    ("tool count", r"\*\*13 command-line tools\*\*"),
    ("library count", r"\*\*4 shared libraries\*\*"),
    ("CTest total", CTEST_TOTAL),
    ("registered count", r"(\d+) registered \|"),
    ("active ledger", r"AUDIT_2026-08-28_LEDGER\.md"),
]


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--root", required=True)
    ap.add_argument("--ctest-dir", default="",
                    help="build directory to count registrations in, by running "
                         "`ctest -N` there.  Ledger DOC-15: the CMake comment "
                         "claimed this cross-check ran, but nothing ever passed "
                         "--ctest-count, so the one check that catches a stale "
                         "test total in CLAUDE.md/AGENTS.md always SKIPPED -- "
                         "and the total was stale.")
    ap.add_argument("--ctest-count", type=int, default=0,
                    help="live `ctest -N` registration count, 0 to skip")
    ap.add_argument("--config", default="", help="CTest build configuration")
    args = ap.parse_args()

    root = Path(args.root)
    # The public repository ships AGENTS.md only.  When CLAUDE.md is absent,
    # AGENTS.md is checked on its own: every fact must still be stated, and the
    # version and test-count cross-checks still run.  A tree that has both
    # files is still checked as a pair.
    claude_path = root / "CLAUDE.md"
    if claude_path.is_file():
        claude = claude_path.read_text(encoding="utf-8", errors="replace")
    else:
        claude = (root / "AGENTS.md").read_text(encoding="utf-8", errors="replace")
        print("  NOTE  CLAUDE.md is not in this tree; checking AGENTS.md on its own")
    agents = (root / "AGENTS.md").read_text(encoding="utf-8", errors="replace")

    failures: list[str] = []

    def check(label, ok, detail=""):
        print("  %s  %s%s" % ("PASS" if ok else "FAIL", label,
                              ("   " + str(detail)) if detail else ""))
        if not ok:
            failures.append(label)

    for name, pat in FACTS:
        c = re.findall(pat, claude)
        a = re.findall(pat, agents)
        check("both files state the %s" % name, bool(c) and bool(a),
              "CLAUDE=%d AGENTS=%d" % (len(c), len(a)))
        check("  ...and they agree", c[:1] == a[:1], "%r vs %r" % (c[:1], a[:1]))

    # The overview and inventory block must agree. The inventory intentionally
    # makes no pass claim: executed verdicts belong in the dated report, where
    # skips and selected configurations can be stated without conflating them
    # with the number of registered tests.
    for label, text in (("CLAUDE.md", claude), ("AGENTS.md", agents)):
        mo = re.search(CTEST_TOTAL, text)
        mb = re.search(r"(\d+) registered \|", text)
        if mo and mb:
            check("%s: the overview total matches its own inventory block"
                  % label, mo.group(1) == mb.group(1),
                  "overview %s, block %s" % (mo.group(1), mb.group(1)))

    # Cross-check the version against its machine-readable source.
    hdr = (root / "platform" / "include" / "rosetta_version.h").read_text(
        encoding="utf-8", errors="replace")
    m = re.search(r'#define\s+ROSETTA_VERSION_STRING\s+"([^"]+)"', hdr)
    canonical = m.group(1) if m else "?"
    check("the stated version matches rosetta_version.h",
          canonical in claude and canonical in agents, canonical)

    # Cross-check the test count against a live ctest -N, when supplied.
    count = args.ctest_count
    absent_optional = set()
    if not count and args.ctest_dir:
        try:
            command = ["ctest", "--show-only=json-v1"]
            if args.config:
                command += ["-C", args.config]
            out = subprocess.run(command, cwd=args.ctest_dir,
                                 capture_output=True, text=True, timeout=120)
            if out.returncode:
                raise ValueError("ctest exited %d: %s" % (out.returncode, out.stderr))
            tests = json.loads(out.stdout)["tests"]
            names = {test["name"] for test in tests}
            count = len(tests)
            absent_optional = OPTIONAL_TESTS - names
            if sys.platform != "win32":
                absent_optional |= WINDOWS_ONLY_TESTS - names
            if args.config.lower() == "debug" and "release_package" not in names:
                # MSVC Debug CRT cannot be redistributed; that configuration
                # tests installation separately instead of staging a release.
                absent_optional.add("release_package")
            check("ctest listed a nonempty suite", count > 0)
        except (OSError, ValueError, KeyError, TypeError, subprocess.SubprocessError) as exc:
            check("live ctest cross-check completed", False, str(exc))
    if count:
        m = re.search(CTEST_TOTAL, claude)
        stated = int(m.group(1)) if m else -1
        # The documented count includes the two named Python suites. Their
        # registration depends on installed Python dependencies, not source
        # changes.  Outside Windows the two Windows-only platform tests are
        # subtracted as well.  Every other missing registration still fails
        # this gate.
        expected = stated - len(absent_optional)
        check("the stated CTest total matches `ctest -N`",
              expected == count,
              "stated %d, optional absent %s, registered %d"
              % (stated, sorted(absent_optional), count))
    elif not args.ctest_dir:
        print("  SKIP  live ctest cross-check (no --ctest-count given)")

    print()
    if failures:
        print("FAIL: agent_docs_pair - %d assertion(s): %s"
              % (len(failures), failures[:5]))
        return 1
    print("PASS: agent_docs_pair - CLAUDE.md and AGENTS.md agree on the facts")
    return 0


if __name__ == "__main__":
    sys.exit(main())
