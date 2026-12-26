#!/usr/bin/env python3
"""One meaning for ROSETTA_REQUIRE_GSSQUARED, and a run that cannot hide a skipped oracle.

Ledger LOOPX-01 part D.  Two defects:

  * Five scripts parsed the variable themselves and disagreed: two compared
    case-sensitively and none but emulator.py knew "off", so
    ROSETTA_REQUIRE_GSSQUARED=OFF made ctrl_session and run_all strict while
    every other gate skipped.  Every reader must now go through
    emulator.require_gssquared().
  * Nothing let a machine that HAS the oracle say so.  -DROSETTA_ORACLE_MACHINE=ON
    sets the variable in every gssquared-labelled test's ENVIRONMENT and lists
    those tests in oracle_machine_tests.txt; check_ctest_coverage.py
    --oracle-tests rejects a log in which any of them skipped or did not run.

Needs neither a compiler nor GSSquared.
"""
from __future__ import annotations

import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent
CHECKER = ROOT / "scripts" / "check_ctest_coverage.py"
sys.path.insert(0, str(HERE))

failures: list[str] = []


def expect(label: str, ok: bool, detail: str = "") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}")
    if not ok:
        failures.append(label)
        if detail:
            print("        " + detail.replace("\n", "\n        "))


# 1. Nobody but the helper reads the variable.
READ = re.compile(r"""environ(?:\.get\(|\[)\s*(?:["']ROSETTA_REQUIRE_GSSQUARED["']|REQUIRE_ENV)""")
offenders = []
for p in sorted((ROOT / "scripts").rglob("*.py")):
    if p.name == Path(__file__).name:
        continue
    func = None
    for n, line in enumerate(p.read_text(encoding="utf-8", errors="replace").splitlines(), 1):
        m = re.match(r"def (\w+)", line)
        if m:
            func = m.group(1)
        if READ.search(line) and not (p.name == "emulator.py" and func == "require_gssquared"):
            offenders.append(f"{p.relative_to(ROOT)}:{n}: {line.strip()}")
expect("only emulator.require_gssquared() reads ROSETTA_REQUIRE_GSSQUARED",
       not offenders, "\n".join(offenders))

# 2. Its truth table.
from emulator import require_gssquared  # noqa: E402

table = {"": False, "0": False, "no": False, "No": False, "false": False, " FALSE ": False,
         "off": False, "OFF": False, "1": True, "true": True, "TRUE": True, "yes": True,
         "Yes": True, "on": True}
bad = []
for value, want in table.items():
    os.environ["ROSETTA_REQUIRE_GSSQUARED"] = value
    if require_gssquared() is not want:
        bad.append(f"{value!r}: got {not want}, want {want}")
os.environ.pop("ROSETTA_REQUIRE_GSSQUARED", None)
expect("require_gssquared() truth table", not bad, "\n".join(bad))

# 3. The coverage checker under --oracle-tests.
LOG_OK = """\
1/3 Test #1: alpha ............................   Passed    0.10 sec
2/3 Test #2: gsq_one ..........................   Passed    0.10 sec
3/3 Test #3: gsq_two ..........................   Passed    0.10 sec

100% tests passed out of 3
"""
LOG_SKIP = LOG_OK.replace("gsq_two ..........................   Passed",
                          "gsq_two ..........................***Skipped")
LOG_GONE = """\
1/2 Test #1: alpha ............................   Passed    0.10 sec
2/2 Test #2: gsq_one ..........................   Passed    0.10 sec

100% tests passed out of 2
"""


def checker(log: str, oracle: str | None, extra=()) -> tuple[int, str]:
    with tempfile.TemporaryDirectory(prefix="rosetta-oracle-") as tmp:
        lp = Path(tmp) / "ctest.log"
        lp.write_text(log, encoding="utf-8")
        cmd = [sys.executable, "-I", str(CHECKER), "--log", str(lp), *extra]
        if oracle is not None:
            op = Path(tmp) / "oracle_machine_tests.txt"
            op.write_text(oracle, encoding="utf-8")
            cmd += ["--oracle-tests", str(op)]
        proc = subprocess.run(cmd, capture_output=True, text=True, timeout=60)
        return proc.returncode, proc.stdout + proc.stderr


rc, out = checker(LOG_OK, "gsq_one\ngsq_two\n")
expect("every oracle test ran: the checker passes", rc == 0, out)
rc, out = checker(LOG_SKIP, "gsq_one\ngsq_two\n")
expect("a skipped oracle test fails the run, even though it is not a declared skip",
       rc == 1 and "gsq_two" in out, out)
rc, out = checker(LOG_GONE, "gsq_one\ngsq_two\n")
expect("an oracle test absent from the log fails the run", rc == 1 and "gsq_two" in out, out)
rc, out = checker(LOG_OK, "")
expect("an empty oracle list is refused (ORACLE_MACHINE configured with no oracle tests)",
       rc == 1, out)
rc, out = checker(LOG_SKIP.replace("gsq_two", "byte_diff_ad35driver"), None)
expect("without --oracle-tests a declared skip still passes (unchanged behaviour)", rc == 0, out)

print()
if failures:
    print(f"FAIL: oracle_machine_contract - {len(failures)}: {failures}")
    sys.exit(1)
print("PASS: oracle_machine_contract - one REQUIRE parser; a skipped or missing oracle "
      "test fails an ORACLE_MACHINE run")
