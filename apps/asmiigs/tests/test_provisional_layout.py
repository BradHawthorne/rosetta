#!/usr/bin/env python3
"""A layout assertion is answered on the SETTLED layout.  Ledger ASM-43.

Pass 1 sizes every forward branch long, so a conditional-assembly guard that
measures a distance gets the conservative answer.  If the arm that answer
selects contains anything that errors, the run was self-sealing:

        if (settle_on && ctx->error_count > 0) settle_on = false;

meant those pass-1 errors disabled the layout-settle walk -- the one thing that
would have tightened the layout the guard was asking about -- so pass 2 reused
the provisional layout and reported the same errors again.  `GS.OS/P8/MliSrc.aii`
is the real instance: its ProcFour size guard expands a `writeln` macro under a
`machine m65C02` directive, giving *"Instruction 'PEA' requires 65816 or later"*
for a line the settled layout never assembles.

The fix runs the walk anyway and adopts its error count when the walk converges
and reports FEWER errors than pass 1 -- i.e. when a pass-1 diagnostic does not
recur on the settled layout.

The measurement that shaped this: the discriminator is NOT "did the layout
checksum move".  That checksum is taken after relaxation, so a guard that read a
provisional distance mid-pass-1 can be wrong about a layout that is already
final by the time the checksum exists.  The fixture below settles at iteration 0
and would be missed by a checksum test; it is here partly to keep that decision
from being quietly reverted.

Both directions are asserted, because "make layout assertions stop failing" is
satisfiable by never failing one:

  * `<>4` is TRUE of the provisional layout and FALSE of the settled one.  It
    must assemble clean.  This is the fix.
  * `<>3` and `<>5` are false of BOTH layouts -- genuinely violated assertions.
    They must still fail.  Without these two the fix could be "ignore every
    error a settle walk does not reproduce", which is a much worse defect than
    the one being repaired.
  * A skipped conditional arm containing an out-of-target instruction was always
    fine and must stay fine, so a regression there cannot hide behind the above.
"""
from __future__ import annotations

import os
import subprocess
import sys
import tempfile

ASM = os.environ.get("ASMIIGS_BIN")

T = "\t"

# `bra fwd` settles to 2 bytes; pass 1 sizes it 3.  So `_end-ps` is 5 while the
# guard is evaluated in pass 1 and 4 once the layout settles.
GUARD = """{T}{T}MACHINE 65816
{T}{T}START
ps
{T}{T}bra{T}fwd
{T}{T}nop
fwd
{T}{T}nop
_end
{T}{T}MACHINE 65C02
{T}{T}if (_end-ps)<>{n} then
{T}{T}pea{T}$1234
{T}{T}endif
{T}{T}MACHINE 65816
{T}{T}dc.w{T}_end-ps
{T}{T}END
"""

# Ledger ASM-11.  Pass 1 consumes the rest of the file as macro body and
# reports the unterminated definition at EOF.  A pass-2-shaped settle walk
# CANNOT re-raise it -- by then the macro is defined and `defining_macro` is
# false -- so the first version of the ASM-43 fix superseded it and this
# exited 0 again.  The structural EOF errors are a floor the walk may not
# lower; this fixture is what holds that.
UNTERMINATED_MACRO = """{T}{T}MACHINE 65816
{T}{T}START
mymac{T}{T}MACRO
{T}{T}nop
{T}{T}nop
"""

SKIPPED_IF = """{T}{T}MACHINE 65C02
{T}{T}START
{T}{T}if 0 then
{T}{T}pea{T}$1234
{T}{T}endif
{T}{T}nop
{T}{T}END
"""

SKIPPED_ELSE = """{T}{T}MACHINE 65C02
{T}{T}START
{T}{T}if 1 then
{T}{T}nop
{T}{T}else
{T}{T}pea{T}$1234
{T}{T}endif
{T}{T}END
"""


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
        def run(stem, src):
            p = os.path.join(td, stem + ".s")
            with open(p, "w", encoding="ascii", newline="\n") as fh:
                fh.write(src)
            r = subprocess.run([ASM, p, "-o", os.path.join(td, stem + ".omf")],
                               capture_output=True, text=True, timeout=120)
            return r, r.stdout + r.stderr

        # The assertion the settled layout satisfies.
        r, out = run("settled", GUARD.format(T=T, n=4))
        check("a guard true of the settled layout assembles", r.returncode == 0,
              "rc=%d %s" % (r.returncode, out.strip()[:130]))
        check("  ...and says which pass-1 errors it superseded",
              "provisional pass-1 layout" in out, out.strip()[:130])

        # The assertions no layout satisfies.  These are the control.
        for n in (3, 5):
            r, out = run("violated%d" % n, GUARD.format(T=T, n=n))
            check("a genuinely violated guard (<>%d) still fails" % n,
                  r.returncode != 0, "rc=%d" % r.returncode)

        # The floor: a pass-1-only structural error must survive the walk.
        r, out = run("unterminated", UNTERMINATED_MACRO.format(T=T))
        check("an unterminated MACRO is not superseded by the walk",
              r.returncode != 0, "rc=%d" % r.returncode)
        check("  ...and still says MEND is missing", "MEND" in out,
              out.strip()[:110])

        # A skipped arm was never checked and must stay unchecked.
        r, out = run("skipped_if", SKIPPED_IF.format(T=T))
        check("a skipped `if` arm is not instruction-checked", r.returncode == 0,
              "rc=%d %s" % (r.returncode, out.strip()[:110]))
        r, out = run("skipped_else", SKIPPED_ELSE.format(T=T))
        check("a skipped `else` arm is not instruction-checked",
              r.returncode == 0, "rc=%d %s" % (r.returncode, out.strip()[:110]))

    print()
    if failures:
        print("FAIL: asmiigs_provisional_layout - %d assertion(s): %s"
              % (len(failures), failures[:6]))
        return 1
    print("PASS: asmiigs_provisional_layout - layout guards are answered on the "
          "settled layout, and violated ones still fail")
    return 0


if __name__ == "__main__":
    sys.exit(main())
