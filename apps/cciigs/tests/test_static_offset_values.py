#!/usr/bin/env python3
"""Integer static initializers computed from addresses: member offsets and element distances.

`int off_l = (char *)&r1.l - (char *)&r1;` is an integer constant expression in practice (the difference of two
address constants into the same object), as is offsetof's classic spelling `(int)&((struct R *)0)->l`.  cciigs's
constant evaluator knew only integers and folded every one of them to 0, silently, in every mode -- found by the
ORCA/Opus corpus regression check, present in build-baseline as well.  Each case reads the value back at run time.

usage: test_static_offset_values.py --cc ... --as ... --ln ... --sim ... --rt ...
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))  # also under python -I
import test_builtin_values as values  # noqa: E402

GLOBALS = """\
struct R { char c; int i; long l; char t[5]; };
struct R r1;
struct R ra[3];
static struct R rs;
int off_l = (char *)&r1.l - (char *)&r1;
int off_i = (char *)&r1.i - (char *)&r1.c;
int off_t3 = (char *)&r1.t[3] - (char *)&r1;
int dist_a = (char *)&ra[2] - (char *)&ra[0];
int elems = &ra[2] - &ra[0];
int off_s = (char *)&rs.l - (char *)&rs;
int off_m = (int)&((struct R *)0)->l;
long off_ml = (long)&((struct R *)0)->t[1];
struct { int a, b; } pair = { (char *)&r1.i - (char *)&r1, (char *)&r1.t - (char *)&r1 };
"""


def case(name, globals_src, body, asserts, cflags=()):
    return {"name": name, "lang": "c", "runtime": True, "cflags": list(cflags),
            "src": "static volatile unsigned int *o;\n" + globals_src
                   + "\nvoid main(void) { o = (volatile unsigned int *)VH_RESULT;\n" + body + "\n}",
            "asserts": asserts}


BODY = ("o[0] = off_l; o[1] = off_i; o[2] = off_t3; o[3] = dist_a; o[4] = elems; o[5] = off_s; o[6] = off_m;"
        " o[7] = (unsigned int)off_ml; o[8] = pair.a; o[9] = pair.b;")
# struct R is packed in every mode: c@0 i@1 l@3 t@7, size 12
WANT = [(values.RES, 16, 3), (values.RES + 0x02, 16, 1), (values.RES + 0x04, 16, 10), (values.RES + 0x06, 16, 24), (values.RES + 0x08, 16, 2), (values.RES + 0x0A, 16, 3),
        (values.RES + 0x0C, 16, 3), (values.RES + 0x0E, 16, 8), (values.RES + 0x10, 16, 1), (values.RES + 0x12, 16, 7)]

values.CASES = [
    case("static_offsets_default", GLOBALS, BODY, WANT),
    case("static_offsets_gnu", GLOBALS, BODY, WANT, cflags=["--std=gnu11"]),
]

if __name__ == "__main__":
    sys.exit(values.main())
