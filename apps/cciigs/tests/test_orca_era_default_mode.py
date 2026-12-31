#!/usr/bin/env python3
"""An ORCA/C-era unit in the default mode: its output must not change (the owner's guardrail).

"We're adding compatibility for Linux without breaking compatibility for MPW-IIGS and ORCA syntaxes."
orca_era/orca_era.c uses as ordinary names what GNU mode reserves (asm, __const, __inline, __alignof__,
__extension__, __COUNTER__, __has_attribute as its own macro, ...) and ORCA forms (pascal, extended, comp, #pragma,
enumerators in 0x8000..0xFFFF, toolbox-style records, mixed-size adjacent globals).  Compiled in the default mode its
assembly must equal orca_era/orca_era.expected.s.

The golden was made by this branch's cciigs and checked against build-baseline (5e6c1a2, before the GNU work): the
data is byte-identical (no ALIGN, no DS padding, 2-byte enums), and the code differs only by fixes -- the bank of a
global's address (PEA ^gr, GSnux R0 6), 32-bit subscripts (R0 1, 2), and tfTop/tfAll pushed as the ints they are
(baseline pushed four bytes where an int was used).  rosetta/next before this branch rejected the unit outright
(__alignof__ had become a keyword in every mode).

If a deliberate codegen change moves this output, regenerate the golden with
  cciigs -S orca_era/orca_era.c -o orca_era/orca_era.expected.s
and say why in the commit.  GNU mode is checked to reject the unit: there, those names are keywords.

usage: test_orca_era_default_mode.py --cc PATH
"""
import os
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.join(HERE, "orca_era", "orca_era.c")
GOLDEN = os.path.join(HERE, "orca_era", "orca_era.expected.s")


def norm(text):
    return [l.rstrip() for l in text.splitlines() if l.strip() and not l.lstrip().startswith(";")]


# An ORCA type and an ordinary C identifier in the same translation unit.
# Compare with the identical program using an unambiguous variable name.
COMP_NAMES = """
comp wide;
signed comp total;
_Static_assert(sizeof(total) == 8, "signed comp");
_Static_assert(sizeof(signed comp) == 8, "signed comp type");
_Static_assert(sizeof(comp) == 8, "ORCA comp");
_Static_assert(sizeof(comp *) == sizeof(void *), "pointer to comp");
struct pair { int NAME; };
int by_sign(void) {
    unsigned NAME = 2;
    return NAME;
}
int read_value(const unsigned char *p) {
    const unsigned char *NAME = p + 1;
    return *NAME;
}
int sum(struct pair *p, int NAME) {
    return p->NAME + (NAME);
}
int run(void) {
    int value, NAME;
    NAME = 5;
    value = sizeof(NAME);
    return NAME + value;
}
comp const after_shadow = (comp)7;
"""


def check_comp_names(cc, tmp, out, flags):
    src = os.path.join(tmp, "component.c")
    outputs = []
    for name in ("component", "comp"):
        with open(src, "w") as f:
            f.write(COMP_NAMES.replace("NAME", name))
        r = subprocess.run([cc, *flags, "-Werror", "-S", src, "-o", out],
                           capture_output=True, text=True)
        if r.returncode:
            print(r.stderr)
            return False
        with open(out) as f:
            outputs.append(norm(f.read()))
    return outputs[0] == outputs[1]


def main():
    cc = sys.argv[sys.argv.index("--cc") + 1]
    bad = 0
    with tempfile.TemporaryDirectory(prefix="orcaera_") as tmp:
        out = os.path.join(tmp, "o.s")
        r = subprocess.run([cc, "-S", SRC, "-o", out], capture_output=True, text=True)
        errors = [l for l in r.stderr.splitlines() if "error" in l]
        ok = r.returncode == 0 and not errors
        print(f"{'PASS' if ok else 'FAIL'} default mode compiles")
        if not ok:
            bad += 1
            print(r.stderr)
        else:
            got, want = norm(open(out).read()), norm(open(GOLDEN).read())
            same = got == want
            print(f"{'PASS' if same else 'FAIL'} default-mode output unchanged ({len(got)} lines)")
            if not same:
                bad += 1
                for i, (a, b) in enumerate(zip(want, got)):
                    if a != b:
                        print(f"  first difference at line {i + 1}: want {a!r}, got {b!r}")
                        break
                else:
                    print(f"  lengths differ: want {len(want)}, got {len(got)}")
        r = subprocess.run([cc, "--std=gnu11", "-S", SRC, "-o", out], capture_output=True, text=True)
        ok = r.returncode != 0
        print(f"{'PASS' if ok else 'FAIL'} GNU mode reserves those names (rejects the unit)")
        bad += 0 if ok else 1
        for flags in ([], ["--std=c99"], ["--std=gnu11"]):
            ok = check_comp_names(cc, tmp, out, flags)
            print(f"{'PASS' if ok else 'FAIL'} comp type and identifiers ({' '.join(flags) or 'default'})")
            bad += 0 if ok else 1
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
