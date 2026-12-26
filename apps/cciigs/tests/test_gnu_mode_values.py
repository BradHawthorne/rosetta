#!/usr/bin/env python3
"""GNU mode against the ISO/ORCA modes: the GNU semantics gsnux/r0 adopted, per mode, by value and by diagnostic.

Owner's guardrail: Linux compatibility is ADDED, without breaking MPW-IIgs and ORCA syntax.  gsnux/r0 had made four
GNU behaviours unconditional; they are now GNU mode's (--std=gnu*, -fgnu-extensions), and the default mode gives
what it always gave -- with the diagnostic ISO C requires where the source is not valid ISO C:

  item                       default (c89/c99/c11)                    GNU mode (and C23 where ISO agrees)
  '\\e' / '\\E'              'e' / 'E', as always; warning (unknown   ESC, 27
                             escape: ISO requires a diagnostic)
  sizeof(void), sizeof(fn)   0, as always; warning (constraint)       1
  enumerator outside int     int (truncated), enum 2 bytes; warning    long, enum 4 bytes (C23 too)
                             (constraint before C23)
  natural alignment          none: _Alignof 1, objects packed, as      objects naturally aligned (capped at 4);
                             always (valid: alignment is the            _Alignof reports it
                             implementation's)
Explicit alignment (_Alignas, aligned(N), packed) is a fix and holds in every mode.  cciigs_gsnux_values checks
GNU mode's side in Linux-shaped programs; this checks both sides and the diagnostics.

usage: test_gnu_mode_values.py --cc ... --as ... --ln ... --sim ... --rt ...
"""
import os
import subprocess
import sys
import tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))  # also under python -I
import test_builtin_values as values  # noqa: E402

GNU = ["--std=gnu11"]


def case(name, globals_src, body, asserts, cflags=()):
    return {"name": name, "lang": "c", "runtime": True, "cflags": list(cflags),
            "src": "static volatile unsigned int *o;\n" + globals_src
                   + "\nvoid main(void) { o = (volatile unsigned int *)VH_RESULT;\n" + body + "\n}",
            "asserts": asserts}


ESC = ("static const char seq[] = \"\\e[\";", "o[0] = '\\e'; o[1] = '\\E'; o[2] = seq[0];")
SIZEOF = ("typedef void V; static void fn(void) {}", "o[0] = sizeof(void); o[1] = sizeof(V); o[2] = sizeof(fn);")
ENUM = ("enum big { B1 = 70000, B2 }; enum e8 { E8 = 0x8000 }; enum small { S1 = 1 };",
        "o[0] = sizeof(enum big); o[1] = sizeof(enum e8); o[2] = sizeof(enum small); o[3] = (unsigned int)E8;"
        " o[4] = (unsigned int)((long)B2 >> 16);")
ALIGN = ("static char c1 = 1; static long l1 = 2; static char c2 = 3; static _Alignas(4) char z = 4;",
         "o[0] = _Alignof(long); o[1] = _Alignof(short); o[2] = (unsigned int)((char *)&l1 - (char *)&c1);"
         " o[3] = (unsigned int)((unsigned long)&z & 3); o[4] = c1 + c2 + z;")

values.CASES = [
    case("escape_e_default", *ESC, [(values.RES, 16, 0x65), (values.RES + 0x02, 16, 0x45), (values.RES + 0x04, 16, 0x65)]),
    case("escape_e_gnu", *ESC, [(values.RES, 16, 27), (values.RES + 0x02, 16, 27), (values.RES + 0x04, 16, 27)], cflags=GNU),
    case("sizeof_void_default", *SIZEOF, [(values.RES, 16, 0), (values.RES + 0x02, 16, 0), (values.RES + 0x04, 16, 0)]),
    case("sizeof_void_gnu", *SIZEOF, [(values.RES, 16, 1), (values.RES + 0x02, 16, 1), (values.RES + 0x04, 16, 1)], cflags=GNU),
    # default: every enum stays 2 bytes and its enumerators are ints: 0x8000 keeps its bits, 70000 is truncated
    # (it was kept whole and loaded as a long where an int was used: stack garbage at run time)
    case("enum_wide_default", *ENUM, [(values.RES, 16, 2), (values.RES + 0x02, 16, 2), (values.RES + 0x04, 16, 2), (values.RES + 0x06, 16, 0x8000),
                                      (values.RES + 0x08, 16, 0)]),
    case("enum_wide_gnu", *ENUM, [(values.RES, 16, 4), (values.RES + 0x02, 16, 4), (values.RES + 0x04, 16, 2), (values.RES + 0x06, 16, 0x8000),
                                  (values.RES + 0x08, 16, 1)], cflags=GNU),
    case("enum_wide_c23", *ENUM, [(values.RES, 16, 4), (values.RES + 0x02, 16, 4), (values.RES + 0x04, 16, 2), (values.RES + 0x06, 16, 0x8000),
                                  (values.RES + 0x08, 16, 1)], cflags=["--std=c23"]),
    # default: _Alignof 1 and static objects packed, but an explicit _Alignas is honoured
    case("alignment_default", *ALIGN, [(values.RES, 16, 1), (values.RES + 0x02, 16, 1), (values.RES + 0x04, 16, 1), (values.RES + 0x06, 16, 0),
                                       (values.RES + 0x08, 16, 8)]),
    case("alignment_gnu", *ALIGN, [(values.RES, 16, 4), (values.RES + 0x02, 16, 2), (values.RES + 0x04, 16, 4), (values.RES + 0x06, 16, 0),
                                   (values.RES + 0x08, 16, 8)], cflags=GNU),
]

# (source, flags, diagnostic text that must appear -- or None for "no warning at all")
DIAGNOSTICS = [
    ("char a = '\\e';", [], "unknown escape sequence '\\e'"),
    ("char a = '\\e';", GNU, None),
    ("char a = '\\q';", GNU, "unknown escape sequence '\\q'"),
    ("#if 0\nchar a = '\\q';\n#endif\nint b;", [], None),        # nothing in an inactive group
    ("int a = sizeof(void);", [], "invalid application of sizeof to a void type"),
    ("void f(void); int a = sizeof(f);", [], "invalid application of sizeof to a function type"),
    ("int a = sizeof(void);", GNU, None),
    ("enum { W = 70000 };", [], "enumerator value 70000 is outside the range of int"),
    ("enum { W = 70000 };", GNU, None),
    ("enum { W = 70000 };", ["--std=c23"], None),
    ("int a; ;", [], "extra ';' outside a function"),
    ("struct s { int a;; };", [], "extra ';' in a struct or union"),
    ("int a; ;\nstruct s { int a;; };", GNU, None),
]


def diagnostics(cc):
    failures = 0
    with tempfile.TemporaryDirectory(prefix="gnumode_") as tmp:
        src, out = os.path.join(tmp, "d.c"), os.path.join(tmp, "d.s")
        for i, (text, flags, want) in enumerate(DIAGNOSTICS):
            with open(src, "w", newline="\n") as f:
                f.write(text + "\n")
            r = subprocess.run([cc, "-S"] + flags + [src, "-o", out], capture_output=True, text=True)
            err = r.stderr
            ok = r.returncode == 0 and (("warning:" not in err) if want is None else (want in err))
            print(f"{'PASS' if ok else 'FAIL'} diag {i} {flags or ['default']} {text.splitlines()[0]!r}")
            if not ok:
                failures += 1
                print(f"  rc={r.returncode} want={want!r}\n  stderr: {err.strip()}")
    return failures


if __name__ == "__main__":
    cc = sys.argv[sys.argv.index("--cc") + 1] if "--cc" in sys.argv else None
    bad = diagnostics(cc) if cc else 1
    rc = values.main()
    sys.exit(1 if (bad or rc) else 0)
