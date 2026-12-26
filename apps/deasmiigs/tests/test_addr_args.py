#!/usr/bin/env python3
"""`--load`/`--entry` are validated, and the input filename never reaches a shell.

Ledger DSM-16, both halves.

**Half one: silent address parsing.**  `--load` and `--entry` used
`(uint32_t)strtol(optarg, NULL, 0)` with the end pointer discarded and `errno`
unchecked.  Every malformed value was accepted and produced a disassembly at the
wrong address, with exit 0 and nothing on stderr:

    --load $2000       -> 0    ($ is the ORCA/Merlin hex sigil, and the natural
                                spelling in this domain -- so the most likely
                                thing a user types was the most silently wrong)
    --load notanumber  -> 0
    --load 2000junk    -> 2000, tail ignored
    --load 0xFFFFFFFF  -> LONG_MAX, saturated then truncated
    --load -1          -> 0xFFFFFFFF after the cast

A load address of 0 does not look wrong -- plenty of images load at 0 -- so this
surfaced as a disassembly full of wrong operands rather than as an error.

**Half two: the filename reached popen().**  The reassembly step builds a command
string containing temp paths derived from the input's basename.  Quoting is not
protection: cmd.exe expands `%NAME%` *inside* double quotes, so `a%PATH%b.bin`
named a file that was never written and the validator reported a reassembly
failure for its own bookkeeping error; a `"` in the name closes the quoting on
either platform.

Both halves are asserted against their VALID NEIGHBOURS.  A rejection test that
only feeds bad input passes just as well against a build that rejects everything,
so each rejected spelling here sits beside an accepted one that must still work
and must still produce the right address.
"""
from __future__ import annotations

import os
import re
import subprocess
import sys
import tempfile

DEASM = os.environ.get("DEASMIIGS_BIN")

IMAGE = bytes([0xA9, 0x01, 0x60])       # LDA #$01 / RTS

# spelling -> expected ORG value.  These must ALL be accepted.
ACCEPT = {
    "0x0800": 0x0800,
    "$0800": 0x0800,
    "$800": 0x0800,
    "2048": 0x0800,
    "%100000000000": 0x0800,
    "$2000": 0x2000,                    # the case that silently became 0
    "0xFFFFFF": 0xFFFFFF,               # the top of the 65816 address space
    "0": 0x0000,
}

# spelling -> a distinctive fragment of the message it must produce.
REJECT = {
    "notanumber": "not a number",
    "2000junk": "trailing text",
    "0xFFFFFFFF": "outside the 65816 address space",
    "0x1000000": "outside the 65816 address space",
    "-1": "not an unsigned address",
    "$": "no digits",
    "": "requires an address",
}


def run(args, td):
    return subprocess.run([DEASM] + args, capture_output=True, text=True,
                          timeout=120, cwd=td)


def main() -> int:
    if not DEASM or not os.path.exists(DEASM):
        print("SKIP: DEASMIIGS_BIN not set or missing")
        return 77

    failures = []

    def check(label, ok, detail=""):
        print("  %s  %s%s" % ("PASS" if ok else "FAIL", label,
                              ("   " + str(detail)) if detail else ""))
        if not ok:
            failures.append(label)

    with tempfile.TemporaryDirectory() as td:
        binp = os.path.join(td, "a.bin")
        with open(binp, "wb") as fh:
            fh.write(IMAGE)

        for flag in ("--load", "--entry"):
            for spelling, want in sorted(ACCEPT.items()):
                out = os.path.join(td, "o.s")
                other = "--entry" if flag == "--load" else "--load"
                r = run([binp, "--cpu", "6502", "--format", "binary",
                         flag, spelling, other, "0x0800", "-o", out], td)
                ok = r.returncode == 0
                check("%s %-14s is accepted" % (flag, spelling), ok,
                      "rc=%d %s" % (r.returncode, (r.stdout + r.stderr)[:120]))
                # Origin 0 is the emitter's default and it omits the ORG
                # directive entirely for it, so there is nothing to read back.
                # It stays in ACCEPT because "0 is refused" would be a real
                # regression -- it is a legal load address.
                if ok and flag == "--load" and want != 0:
                    try:
                        text = open(out, "r", encoding="utf-8",
                                    errors="replace").read()
                    except OSError:
                        text = ""
                    m = re.search(r"ORG\s+\$([0-9A-Fa-f]+)", text)
                    got = int(m.group(1), 16) if m else None
                    check("  ...and loads at $%06X" % want, got == want,
                          "got %s" % (("$%06X" % got) if got is not None else "no ORG"))

            for spelling, fragment in sorted(REJECT.items()):
                other = "--entry" if flag == "--load" else "--load"
                r = run([binp, "--cpu", "6502", "--format", "binary",
                         flag, spelling, other, "0x0800",
                         "-o", os.path.join(td, "o.s")], td)
                msg = r.stdout + r.stderr
                check("%s %-14s is refused" % (flag, repr(spelling)),
                      r.returncode != 0, "rc=%d" % r.returncode)
                check("  ...saying why", fragment in msg,
                      "want %r, got %r" % (fragment, msg.strip()[:120]))

        # ---- half two: the filename must not reach the shell ---------------
        hostile = os.path.join(td, "a%PATH%b.bin")
        with open(hostile, "wb") as fh:
            fh.write(IMAGE)
        r = run([hostile, "--cpu", "6502", "--format", "binary",
                 "--load", "0x0800", "--entry", "0x0800", "--validate", "-v"], td)
        msg = r.stdout + r.stderr
        # Require a path-shaped capture: `Rebuilt: 3 bytes` also matches the
        # label, and a bare "3" would satisfy the metacharacter check for free.
        paths = re.findall(r"(?:ASM output|Rebuilt):\s+(\S*[\\/]\S*)", msg)
        check("the validator names its temp files", bool(paths), msg[:200])
        check("no temp path carries a shell metacharacter",
              all(not set(p) & set('%"&|<>^`$') for p in paths), paths)
        check("the derived name is still traceable to the input",
              any("a_PATH_b" in p for p in paths), paths)
        # Distinct inputs that sanitise to the same text must not collide.
        check("  ...and carries a disambiguating hash",
              any(re.search(r"a_PATH_b_[0-9a-f]{8}", p) for p in paths), paths)

    print()
    if failures:
        print("FAIL: addr_args - %d assertion(s): %s"
              % (len(failures), failures[:6]))
        return 1
    print("PASS: addr_args - addresses are validated and filenames are inert")
    return 0


if __name__ == "__main__":
    sys.exit(main())
