#!/usr/bin/env python3
"""lib65816_cpu_differential must fail on any divergence it was not told about.

Ledger LOOPA-09 (audit A22-A24).  run_cpu_differential.py used to return 0
whenever both sides ran: a TAX that copied A+1, an inverted Z flag (56 of 103
vectors different) and an ADC that added one all exited 0, so the accepted
LOOP-04 figure (103 / 100 identical / 3 state / 0 cycle) was defended by
nothing.  The script now checks every STATE/CYCLE row against an allowlist
keyed by (vector, exact expected difference).

This drives the script's --replay-compare hook over the outputs recorded from a
real run (fixtures/cpu_differential/{ros,gsq}.txt), unmodified and with planted
divergences, so it needs neither a compiler nor a GSSquared build.
"""
from __future__ import annotations

import json
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
SCRIPT = HERE / "run_cpu_differential.py"
FIX = HERE / "fixtures" / "cpu_differential"
ALLOW = HERE / "fixtures" / "cpu_differential_allow.json"


def lines(name: str) -> list[str]:
    return (FIX / name).read_text(encoding="utf-8").splitlines()


def field_edit(line: str, field: str, value: str) -> str:
    out = []
    for tok in line.split(" "):
        if tok.startswith(field + "="):
            tok = f"{field}={value}"
        out.append(tok)
    return " ".join(out)


def replay(work: Path, tag: str, ros: list[str], gsq: list[str],
           allow: dict | None = None) -> tuple[int, str]:
    d = work / tag
    d.mkdir()
    (d / "ros.txt").write_text("\n".join(ros) + "\n", encoding="utf-8")
    (d / "gsq.txt").write_text("\n".join(gsq) + "\n", encoding="utf-8")
    allow_path = ALLOW
    if allow is not None:
        allow_path = d / "allow.json"
        allow_path.write_text(json.dumps(allow), encoding="utf-8")
    proc = subprocess.run(
        [sys.executable, "-I", str(SCRIPT), "--replay-compare",
         str(d / "ros.txt"), str(d / "gsq.txt"), "--allow", str(allow_path)],
        capture_output=True, text=True, timeout=120,
        env={"PATH": "", "SYSTEMROOT": __import__("os").environ.get("SYSTEMROOT", "")})
    return proc.returncode, (proc.stdout or "") + (proc.stderr or "")


def main() -> int:
    ros, gsq = lines("ros.txt"), lines("gsq.txt")
    allow = json.loads(ALLOW.read_text(encoding="utf-8"))
    index = {ln.split("  ")[0].strip(): i for i, ln in enumerate(ros)}
    failures: list[str] = []

    def expect(label, got, want_rc, must_say=""):
        rc, out = got
        ok = rc == want_rc and (not must_say or must_say in out)
        print(f"  {'PASS' if ok else 'FAIL'}  {label}: rc={rc} (want {want_rc})")
        if not ok:
            failures.append(label)
            print("        " + "\n        ".join(out.strip().splitlines()[-10:]))

    # The recorded run's shape comes from the fixture and the allowlist, not
    # from constants: re-record both together when the vector set changes.
    n_allowed = len(allow["known_differences"])
    n_ident = len(ros) - n_allowed
    shape = f"{n_ident}/{n_allowed}/0"

    with tempfile.TemporaryDirectory(prefix="rosetta-cpu-allow-") as tmp:
        work = Path(tmp)
        expect(f"the recorded real run ({n_ident} identical + {n_allowed} allowed) passes",
               replay(work, "recorded", ros, gsq), 0, f"identical={n_ident}")

        r = list(ros)
        i = index["TAX m8x16"]
        r[i] = field_edit(r[i], "X", "1235")          # TAX copying A+1 (audit A22)
        expect("a planted TAX divergence in lib65816 fails",
               replay(work, "tax", r, gsq), 1, "TAX m8x16")

        g = list(gsq)
        i = index["COP 12 native"]
        g[i] = field_edit(g[i], "PC", "4002")
        expect("an allowed vector whose difference CHANGES fails",
               replay(work, "cop_changed", ros, g), 1, "COP 12 native")

        g = list(gsq)
        i = index["BRK native"]
        g[i] = ros[i]
        expect("an allowance that no longer differs fails (tighten the list)",
               replay(work, "brk_fixed", ros, g), 1, "BRK native")

        g = list(gsq)
        i = index["ADC dec8 19+28"]
        g[i] = field_edit(g[i], "CYC", "7")
        expect("a new cycle-only divergence fails",
               replay(work, "cycle", ros, g), 1, "ADC dec8 19+28")

        expect("a dropped vector (line-count mismatch) fails",
               replay(work, "short", ros[:-1], gsq[:-1]), 1, "vectors")

        a = dict(allow, vectors=len(ros) + 1)
        expect("an allowlist expecting a different vector count fails",
               replay(work, "count", ros, gsq, a), 1, "vectors")

        a = json.loads(json.dumps(allow))
        a["known_differences"][0]["fields"] = ["PC"]
        expect("an allowance naming a different field set fails",
               replay(work, "fields", ros, gsq, a), 1, "COP 12 native")

        g = list(gsq)
        g[0] = "garbage line"
        expect("an unparseable line fails",
               replay(work, "parse", ros, g), 1)

        # Discovery contract shared with the other gssquared gates (A36/A47).
        # PATH is emptied so no compiler is found: the run stops at the first
        # unavailable prerequisite without building anything.
        def run_env(extra: dict) -> tuple[int, str]:
            import os
            env = {"PATH": "", "SYSTEMROOT": os.environ.get("SYSTEMROOT", ""),
                   "ROSETTA_CPU_DIFF_WORKDIR": str(work / "env")}
            env.update(extra)
            proc = subprocess.run([sys.executable, "-I", str(SCRIPT)],
                                  capture_output=True, text=True, timeout=120, env=env)
            return proc.returncode, (proc.stdout or "") + (proc.stderr or "")

        expect("an unavailable reference lane is a declared skip (77)",
               run_env({}), 77, "SKIP:")
        expect("ROSETTA_REQUIRE_GSSQUARED=true makes it a failure (as for every gate)",
               run_env({"ROSETTA_REQUIRE_GSSQUARED": "true"}), 1)
        expect("ROSETTA_REQUIRE_GSSQUARED=yes makes it a failure",
               run_env({"ROSETTA_REQUIRE_GSSQUARED": "yes"}), 1)
        missing = str(work / "no-such-gssquared")
        expect("a nonexistent ROSETTA_GSSQUARED is a failure, never a skip (INT-16)",
               run_env({"ROSETTA_GSSQUARED": missing}), 1, "not a directory")
        expect("a nonexistent ROSETTA_GSSQUARED_BUILD is a failure, never a skip",
               run_env({"ROSETTA_GSSQUARED_BUILD": missing}), 1, "not a directory")

    print()
    if failures:
        print(f"FAIL: lib65816_cpu_differential allowlist - {len(failures)}: {failures}")
        return 1
    print("PASS: lib65816_cpu_differential allowlist - every unlisted or changed "
          f"divergence fails; the recorded {shape} passes")
    return 0


if __name__ == "__main__":
    sys.exit(main())
