#!/usr/bin/env python3
"""A printed error sets the exit code and suppresses the object.  Ledger ASM-46.

Reported from a product build: asmiigs printed an error and **exited 0**, so
`build.cmd` kept going and linked the result.

The `codegen_error` class -- roughly 200 directive-level sites, including
`INCBIN: cannot open`, `FILL: count exceeds 64KB` and the DCB size guards --
incremented `gen->errors`, which was reconciled into the exit status only when
`ASM_FAIL_ON_CODEGEN_ERROR` was set.  It defaulted OFF, and the comment at the
site said so plainly: the tool "prints the error to stderr, still writes the
OMF, and exits 0".

So `INCBIN "missing.bin"` printed `Error at line N: INCBIN: cannot open
'missing.bin'`, wrote an object with the asset silently absent, and reported
success.  A diagnostic the tool prints and then does not act on is worse than no
diagnostic: it is visible only in a log nobody reads, because the exit code said
the build was fine.

The default is now ON.  Both directions are asserted:

  * each failing form exits non-zero AND leaves no object -- a non-zero exit
    that still wrote a stale object would let an incremental build link it;
  * a valid program still exits 0 and still writes one, so "fail on everything"
    does not pass;
  * there is no way to keep going (ledger ASM-199): the option
    `--no-fail-on-codegen-error` (ASM-197) is refused like any unknown option,
    and the environment variable `ASM_FAIL_ON_CODEGEN_ERROR=0` before it changes
    nothing.  Nothing in the corpus, the tests or any build script used either.
"""
from __future__ import annotations

import os
import subprocess
import sys
import tempfile

ASM = os.environ.get("ASMIIGS_BIN")

T = chr(9)
NL = chr(10)

# label -> (body line, the text the diagnostic must contain)
FAILING = {
    "incbin_missing": ('INCBIN "no_such_file_here.bin"', "INCBIN"),
    "fill_overflow": ("FILL $FFFFFFF", "FILL"),
}

VALID = "nop"


def program(body):
    return NL.join([T + T + "MACHINE 65816", T + T + "START",
                    T + T + body, T + T + "END", ""])


def main() -> int:
    if not ASM or not os.path.exists(ASM):
        print("SKIP: ASMIIGS_BIN not set or missing")
        return 77

    failures = []

    def check(label, ok, detail=""):
        print("  %s  %s%s" % ("PASS" if ok else "FAIL", label,
                              ("   " + str(detail)) if detail else ""))
        if not ok:
            failures.append(label)

    with tempfile.TemporaryDirectory() as td:
        def run(body, env_extra=None, args=()):
            src = os.path.join(td, "t.s")
            omf = os.path.join(td, "t.omf")
            if os.path.exists(omf):
                os.remove(omf)
            with open(src, "w", encoding="ascii", newline=NL) as fh:
                fh.write(program(body))
            env = dict(os.environ)
            if env_extra:
                env.update(env_extra)
            r = subprocess.run([ASM, *args, src, "-o", omf], capture_output=True,
                               text=True, timeout=120, env=env)
            return r, os.path.exists(omf)

        for name, (body, needle) in FAILING.items():
            r, wrote = run(body)
            out = r.stdout + r.stderr
            check("%s: exits non-zero" % name, r.returncode != 0,
                  "rc=%d %s" % (r.returncode, out.strip()[:100]))
            check("  ...and names the construct (%s)" % needle, needle in out,
                  out.strip()[:100])
            check("  ...and writes no object", not wrote,
                  "object was written anyway")

        # The control: a valid program is unaffected.
        r, wrote = run(VALID)
        check("a valid program still exits 0", r.returncode == 0,
              "rc=%d %s" % (r.returncode, (r.stdout + r.stderr).strip()[:100]))
        check("  ...and still writes its object", wrote)

        # ASM-199: the escape is gone.  The option is refused before assembling.
        r, wrote = run(FAILING["incbin_missing"][0],
                       args=("--no-fail-on-codegen-error",))
        out = r.stdout + r.stderr
        check("--no-fail-on-codegen-error is refused",
              r.returncode != 0 and not wrote and "INCBIN" not in out,
              "rc=%d wrote=%s" % (r.returncode, wrote))
        # The environment variable before it changes nothing either.
        r, wrote = run(FAILING["incbin_missing"][0],
                       {"ASM_FAIL_ON_CODEGEN_ERROR": "0"})
        check("ASM_FAIL_ON_CODEGEN_ERROR=0 no longer keeps going",
              r.returncode != 0 and not wrote,
              "rc=%d wrote=%s" % (r.returncode, wrote))

    print()
    if failures:
        print("FAIL: codegen_error_exit - %d assertion(s): %s"
              % (len(failures), failures[:6]))
        return 1
    print("PASS: codegen_error_exit - a printed error fails the build and "
          "leaves no object")
    return 0


if __name__ == "__main__":
    sys.exit(main())
