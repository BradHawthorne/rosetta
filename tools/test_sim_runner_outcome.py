#!/usr/bin/env python3
"""sim_runner_outcome -- the value oracle must report HOW a program stopped.

Ledger LOOPA-04 / LOOPAUDIT A07.  sim_runner treated only `!regs.stopped` as a
fault, but lib65816_sim_run sets `regs.stopped` on every exit -- cycle limit,
BRK, COP, WAI included -- so that check was dead.  A program that spun forever,
or ran off its end into zeroed memory (which decodes as BRK $00), passed
whenever the bytes it was asserted on already held the expected value.

Each case below stores a correct value at $7000 and then stops in a different
way, so the assert row PASSES in every case: the only thing that can fail a bad
stop is the stop itself.  That is what this test asserts.

Ledger LOOPX-03 extends it to the rest of the observable outcome vector:
registers and SP at exit, the image extent, the write set outside the image,
stack balance (--check-sp), the write footprint (--check-writes: no store into
executed bytes, none outside a declared window), --require-written, the
--writes NDJSON log and --patch.

Usage: test_sim_runner_outcome.py --as ASMIIGS --ln LINKIIGS --sim SIM_RUNNER
"""
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile


def arg(flag):
    if flag not in sys.argv:
        print(f"FATAL: {flag} is required", file=sys.stderr)
        sys.exit(2)
    p = sys.argv[sys.argv.index(flag) + 1]
    if not os.path.exists(p):
        print(f"FATAL: {flag} {p!r} does not exist", file=sys.stderr)
        sys.exit(2)
    return os.path.abspath(p)


AS, LN, SIM = arg("--as"), arg("--ln"), arg("--sim")

HEAD = ("        LONGA ON\n        LONGI ON\n"
        "t       START\n        LDA #$1234\n        STA $7000\n")
TAIL = "        END\n"

PROGRAMS = {
    "stp":    "        STP\n",
    "spin":   "spin    BRA spin\n",
    "brk":    "        BRK $00\n",
    "cop":    "        COP $00\n",
    "wai":    "        WAI\n",
    # no terminator: execution runs off the end into zeroed memory
    "runoff": "        NOP\n",
    # GS/OS QuitGS through the $E100A8 dispatcher: a clean termination
    "quitgs": "        JSL $E100A8\n        DC I2'$2029'\n        DC I4'0'\n",
    # LOOPX-03: right value, then a word left on the stack
    "push":   "        PHA\n        STP\n",
    # LOOPX-03: right value, then a store into its own executed code ($2000)
    "selfw":  "        LDA t\n        STA t\n        STP\n",
}

# (program, extra sim_runner options, assert, want_rc, stop reason, message regex)
CASES = [
    ("stp",    [],                     "7000:16=1234", 0, "stp",         None),
    ("quitgs", [],                     "7000:16=1234", 0, "quit-gsos",   None),
    ("spin",   ["--cycle-limit=200000"], "7000:16=1234", 1, "cycle-limit", r"FAULT stop=cycle-limit"),
    ("brk",    [],                     "7000:16=1234", 1, "brk",         r"FAULT stop=brk at \$"),
    ("cop",    [],                     "7000:16=1234", 1, "cop",         r"FAULT stop=cop at \$"),
    ("wai",    [],                     "7000:16=1234", 1, "wai",         r"FAULT stop=wai at \$"),
    ("runoff", [],                     "7000:16=1234", 1, "brk",         r"FAULT stop=brk at \$"),
    # A case may declare BRK as its terminator...
    ("brk",    ["--expect-stop=brk"],  "7000:16=1234", 0, "brk",         None),
    # ...and then STP is no longer an acceptable stop.
    ("stp",    ["--expect-stop=brk"],  "7000:16=1234", 1, "stp",         r"FAULT stop=stp"),
    # Negative control: a clean stop does not excuse a wrong value.
    ("stp",    [],                     "7000:16=1235", 1, "stp",         r"MISMATCH"),

    # ---- LOOPX-03: the observable outcome vector ------------------------
    # registers, SP at entry and exit, the image extent and the write set
    ("stp",    [],                     "7000:16=1234", 0, "stp",
     r"a=\$1234 x=\$0000 y=\$0000 p=\$\w\w sp=\$1FFF sp0=\$1FFF e=0 dbr=\$00 "
     r"image=\$002000-\$002006 writes=2 violations=2\s+WRITESET \$007000-\$007001\b"),
    # stack balance: without --check-sp an unbalanced program still passes
    # (other consumers' contract is unchanged); with it, it fails and says so
    ("push",   [],                     "7000:16=1234", 0, "stp",         r"sp=\$1FFD sp0=\$1FFF"),
    ("push",   ["--check-sp"],         "7000:16=1234", 1, "stp",
     r"FAULT stack imbalance: sp=\$1FFD at the stop, \$1FFF at entry \(\+2 bytes\)"),
    ("stp",    ["--check-sp"],         "7000:16=1234", 0, "stp",         None),
    # footprint: a store outside every declared window names its writer...
    ("stp",    ["--check-writes"],     "7000:16=1234", 1, "stp",
     r"FAULT footprint: 2 violation\(s\); first: write outside every permitted "
     r"window: \$007000 by pc \$002003"),
    # ...and is fine once the window is declared
    ("stp",    ["--check-writes", "--allow-write=7000-7001"], "7000:16=1234", 0, "stp", None),
    # a store into executed code is a violation even inside the image
    ("selfw",  ["--check-writes", "--allow-write=7000-7001"], "7000:16=1234", 1, "stp",
     r"first: write into executed byte \$002000 by pc \$00200\w"),
    # an expected 0 the run never stored is not satisfied by zeroed memory
    ("stp",    ["--require-written"],  "7002:16=0",    1, "stp",         r"NEVER WRITTEN"),
    ("stp",    ["--require-written"],  "7000:16=1234", 0, "stp",         None),
    # ...unless the assert declares its value comes from the loaded image
    ("stp",    ["--require-written"],  "2000:8=A9,loaded", 0, "stp",     None),
    ("stp",    [],                     "7000:16=1234,bogus", 1, "stp",   r"bad assert"),
    # --patch is applied after load: retargeting the STA moves the write set,
    # and NOPs over the LDA change the instruction count (3 -> 5)
    ("stp",    ["--patch=2003=8D0270"], "7002:16=1234", 0, "stp",        r"WRITESET \$007002-\$007003\b"),
    ("stp",    ["--patch=2000=EAEAEA"], "7000:16=0",    0, "stp",        r"insns=5 "),
    ("stp",    [],                      "7000:16=1234", 0, "stp",        r"insns=3 "),
]


def main():
    tmp = tempfile.mkdtemp(prefix="sro_")
    failures = 0
    try:
        omfs = {}
        for name, body in PROGRAMS.items():
            s = os.path.join(tmp, name + ".s")
            o = os.path.join(tmp, name + ".o")
            m = os.path.join(tmp, name + ".omf")
            with open(s, "w", newline="\n") as f:
                f.write(HEAD + body + TAIL)
            for cmd in ([AS, s, "-o", o], [LN, o, "-o", m]):
                r = subprocess.run(cmd, capture_output=True, text=True)
                if r.returncode:
                    print(f"FAIL build {name}: {cmd[0]} rc={r.returncode}\n{r.stdout}{r.stderr}")
                    return 1
            omfs[name] = m

        for prog, opts, assertion, want_rc, reason, msg in CASES:
            r = subprocess.run([SIM] + opts + [omfs[prog], "2000", assertion],
                               capture_output=True, text=True, timeout=120)
            out = r.stdout + r.stderr
            problems = []
            if r.returncode != want_rc:
                problems.append(f"rc={r.returncode}, want {want_rc}")
            m = re.search(r"SIMSTAT stop=(\S+)", r.stdout)
            if not m:
                problems.append("no SIMSTAT stop= line")
            elif m.group(1) != reason:
                problems.append(f"stop={m.group(1)}, want {reason}")
            if msg and not re.search(msg, out):
                problems.append(f"output lacks /{msg}/")
            label = f"{prog} {' '.join(opts) or '(default)'} {assertion}"
            if problems:
                failures += 1
                print(f"FAIL {label}: {'; '.join(problems)}")
                for line in out.splitlines():
                    print("      " + line)
            else:
                print(f"PASS {label}")

        # --writes: the NDJSON write log carries the writer PC of each byte.
        total = len(CASES) + 1
        wlog = os.path.join(tmp, "w.ndjson")
        r = subprocess.run([SIM, "--writes=" + wlog, omfs["stp"], "2000", "7000:16=1234"],
                           capture_output=True, text=True, timeout=120)
        rows = []
        try:
            with open(wlog) as f:
                rows = [json.loads(line) for line in f if line.strip()]
        except (OSError, ValueError) as e:
            rows = [{"error": str(e)}]
        want = [{"pc": "$002003", "addr": "$007000", "val": "$34", "stub": False},
                {"pc": "$002003", "addr": "$007001", "val": "$12", "stub": False}]
        if r.returncode != 0 or rows != want:
            failures += 1
            print(f"FAIL --writes NDJSON: rc={r.returncode} rows={rows!r} want {want!r}")
        else:
            print("PASS --writes NDJSON")
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    print(f"\nsim_runner_outcome: {total - failures}/{total} correct")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
