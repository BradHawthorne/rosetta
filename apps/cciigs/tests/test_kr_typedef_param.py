#!/usr/bin/env python3
"""A K&R parameter that reuses a typedef name.  Ledger CC-kr-typedef.

Logon (decision 9's C control panel) has, in Dialog2.c,

    void BlinkControl(handle)
    CtlRecHndl handle;
    {   HiliteControl(2,handle); HiliteControl(0,handle); }

`handle` is also a type: <Types.h> has `typedef char **handle;`.  MPW IIGS C took the
identifier list's `handle` as the parameter's name and the declaration list as its type.
cciigs read `(handle)` as one unnamed parameter OF type handle, so `CtlRecHndl handle;`
matched no parameter, the body's `handle` was not a local, and the code loaded a global
`handle`: Logon's link reported `handle` undefined.

Cases (at -O0 and -O2), each with <Types.h> so `handle` is a typedef:
  - a K&R parameter named `handle`, declared `long handle;` (after `long` the name is the
    declarator, not a second type), read twice;
  - two K&R parameters, the second a typedef name, so the frame offsets are checked;
  - Logon's exact form: the declaration list names the parameter with another typedef;
  - the control: a prototype with an unnamed `handle` parameter still means the type.
"""
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[3] / "tools"))
import value_harness as vh  # noqa: E402

HDR = "#include <orca/Types.h>\nunsigned long *const o = (unsigned long *)0x14000;\n"

CASES = [
    {"name": "kr_param_named_typedef", "lang": "c", "runtime": True, "load": 0x2000,
     "src": HDR + "long twice(handle)\nlong handle;\n{ return handle + handle; }\n"
                  "void main(void) { o[0] = twice(0x12345L); }\n",
     "asserts": [(0x14000, 32, 0x2468A)]},
    {"name": "kr_two_params_second_typedef", "lang": "c", "runtime": True, "load": 0x2000,
     "src": HDR + "long sub(a, handle)\nint a;\nlong handle;\n{ return handle - a; }\n"
                  "void main(void) { o[0] = sub(5, 0x10000L); o[1] = sub(-3, 7L); }\n",
     "asserts": [(0x14000, 32, 0xFFFB), (0x14004, 32, 10)]},
    {"name": "kr_param_named_typedef_declared_by_typedef", "lang": "c", "runtime": True,
     "load": 0x2000,
     "src": HDR + "typedef struct CtlRec **CtlRecHndl;\n"
                  "unsigned long addr(handle)\nCtlRecHndl handle;\n"
                  "{ return (unsigned long)handle; }\n"
                  "void main(void) { o[0] = addr((CtlRecHndl)0x00ABCDEFL); }\n",
     "asserts": [(0x14000, 32, 0x00ABCDEF)]},
    {"name": "prototype_unnamed_typedef_param", "lang": "c", "runtime": True, "load": 0x2000,
     "src": HDR + "long width(handle);\nlong width(handle h) { return sizeof(h) + (h != 0); }\n"
                  "void main(void) { o[0] = width((handle)0); }\n",
     "asserts": [(0x14000, 32, 4)]},
]


def main():
    for flag in ("--cc", "--as", "--ln", "--sim", "--rt"):
        if flag not in sys.argv:
            print("ERROR: required tool/runtime argument missing: " + flag)
            return 2
    runtime = vh._explicit("--rt")
    vh._runtime_obj = lambda tmp: (runtime, None)
    failures = 0
    for opt in ("-O0", "-O2"):
        for item in CASES:
            ok, log = vh.run_case(item, opt=opt)
            if ok is None:
                print(log)
                return 77
            print(f"{'PASS' if ok else 'FAIL'} {opt} {item['name']}")
            if not ok:
                failures += 1
                print(log)
    print(f"\n{failures} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
