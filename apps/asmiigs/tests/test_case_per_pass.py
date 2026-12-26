#!/usr/bin/env python3
"""A CASE directive applies from where it stands, on every pass.  Ledger ASM-case-pass.

Teach's MacRez.asm (ToolBoxMisc/Teach, GS/OS 6.0.1) branches `bne Decompress` to the label
`decompress` 27 lines on, and says `case on` some 450 lines later.  asmiigs left the symbol
table case-sensitive at the end of pass 1, so pass 2 began case-sensitive: `Decompress` no
longer matched `decompress`, became an external reference, and the BNE was "out of range".
Each pass now starts in the command line's case mode (case-insensitive unless -c).

Checks:
  - a branch to a label spelled in other letter case, before a later CASE ON, resolves
    (no external reference) and assembles as the same branch as the file without CASE ON;
  - under CASE ON from the start the two spellings stay distinct (the external is reported);
  - -c on the command line still makes the first walk case-sensitive.
"""
import os
import subprocess
import sys
import tempfile

ASM = os.environ.get("ASMIIGS_BIN")
failures = []


def check(label, ok, detail=""):
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def asm(td, name, text, *flags):
    src = os.path.join(td, name + ".aii")
    with open(src, "w", newline="\n") as f:
        f.write(text)
    out = os.path.join(td, name + ".obj")
    r = subprocess.run([ASM, *flags, src, "-o", out], capture_output=True, text=True)
    data = open(out, "rb").read() if os.path.exists(out) else b""
    return r, data


BODY = "A\tPROC\n\tbne Target\n\tnop\ntarget\trts\n\tENDP\n"


def main():
    if not ASM or not os.path.exists(ASM):
        print("ASMIIGS_BIN not set")
        return 77
    with tempfile.TemporaryDirectory() as td:
        r1, o1 = asm(td, "later_case_on", BODY + "\tcase on\nB\tPROC\n\trts\n\tENDP\n\tEND\n")
        out1 = r1.stdout + r1.stderr
        check("a later CASE ON leaves an earlier `Target`/`target` branch resolved",
              r1.returncode == 0 and "External reference" not in out1, out1.strip()[-200:])
        r2, o2 = asm(td, "no_case", BODY + "\tEND\n")
        # The BNE in A: D0 01 (over the NOP) in both objects.
        check("the branch is BNE +1 in both files", b"\xd0\x01\xea\x60" in o1 and b"\xd0\x01\xea\x60" in o2)
        r3, _ = asm(td, "case_on_first", "\tcase on\n" + BODY + "\tEND\n")
        check("CASE ON from the start keeps `Target` and `target` distinct",
              "External reference: Target" in r3.stdout + r3.stderr, (r3.stdout + r3.stderr).strip()[-200:])
        r4, _ = asm(td, "flag_c", BODY + "\tEND\n", "-c")
        check("-c makes the walk case-sensitive", "External reference: Target" in r4.stdout + r4.stderr,
              (r4.stdout + r4.stderr).strip()[-200:])
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
