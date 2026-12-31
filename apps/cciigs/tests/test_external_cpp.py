#!/usr/bin/env python3
"""cciigs's opt-in external-preprocessor mode (--cpp[=PATH], CCIIGS_CPP), and #line / GNU line markers.

The GSnux census's cut for GNU preprocessor forms: a real GNU cpp (gcc -E -undef -nostdinc with cciigs's own
predefines, -D/-I and system headers) preprocesses the unit, and cciigs compiles the .i -- honouring its line markers,
so a diagnostic names the original file and line.  Off by default: without --cpp nothing changes.

  * a GNU-preprocessor program compiled through the external cpp, run to its values (-O0 and -O2);
  * a diagnostic inside an included header names that header and line;
  * cciigs's predefines reach the external cpp (__CCIIGS__, __APPLE_IIGS__, the --std level);
  * -E with --cpp writes the external cpp's output;
  * #line N "file" (ISO, every mode, no --cpp) moves later diagnostics; it was skipped.

usage: test_external_cpp.py --cpp-tool PATH --cc ... --as ... --ln ... --sim ... --rt ...
       (no --cpp-tool, or one that cannot run: the external-cpp checks are skipped; #line is still checked)
"""
import os
import subprocess
import sys
import tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))  # also under python -I
import test_builtin_values as values  # noqa: E402


def arg(flag):
    return sys.argv[sys.argv.index(flag) + 1] if flag in sys.argv else None


CC, TOOL = arg("--cc"), arg("--cpp-tool")

PROGRAM = """\
static volatile unsigned int *o;
#define LOG(fmt, ...) logv(fmt, ##__VA_ARGS__)
#define OPT(a, ...) (a __VA_OPT__(+ 100))
#define P2(a, b) a ## b
#define P(a, b) P2(a, b)
static int logv(int n, ...) { return n; }
static int P(v, __COUNTER__) = 10;
static int P(v, __COUNTER__) = 20;
#if defined(__CCIIGS__) && defined(__APPLE_IIGS__) && __STDC_VERSION__ == 201112L && !defined(__GNUC__)
static int predef = 1;
#else
static int predef = 0;
#endif
void main(void) { o = (volatile unsigned int *)VH_RESULT;
  o[0] = LOG(5); o[1] = LOG(6, 1, 2); o[2] = OPT(1) + OPT(1, x); o[3] = v0 * 100 + v1; o[4] = predef;
}
"""


def run(cmd, **kw):
    return subprocess.run(cmd, capture_output=True, text=True, **kw)


def checks():
    """(name, ok, detail) for the non-harness checks."""
    out = []
    with tempfile.TemporaryDirectory(prefix="extcpp_") as tmp:
        c, s = os.path.join(tmp, "m.c"), os.path.join(tmp, "m.s")
        # #line, no --cpp, default mode
        with open(c, "w", newline="\n") as f:
            f.write('int a;\n#line 100 "renamed.c"\nint b = undeclared_name;\n')
        r = run([CC, "-S", c, "-o", s])
        out.append(("line_directive", "renamed.c:100:" in r.stderr, r.stderr.strip()))
        if not TOOL:
            return out
        with open(c, "w", newline="\n") as f:
            f.write("int is_hosted = __STDC_HOSTED__;\n")
        for flag, value in (("-ffreestanding", "0"), ("-fhosted", "1")):
            r = run([CC, "--cpp=" + TOOL, flag, "-E", c])
            out.append(("external_" + flag[2:], r.returncode == 0
                        and "intis_hosted=" + value + ";" in "".join(r.stdout.split())
                        and "redefined" not in r.stderr, r.stderr.strip() or r.stdout.strip()[-200:]))
        with open(os.path.join(tmp, "hdr.h"), "w", newline="\n") as f:
            f.write("/* line 1 */\n/* line 2 */\nint h = undeclared_in_header;\n")
        with open(c, "w", newline="\n") as f:
            f.write('#include "hdr.h"\nint main(void) { return 0; }\n')
        r = run([CC, "--cpp=" + TOOL, "--std=gnu11", "-S", c, "-o", s])
        out.append(("diagnostic_names_header_line", r.returncode != 0 and "hdr.h:3:" in r.stderr, r.stderr.strip()))
        with open(c, "w", newline="\n") as f:
            f.write("#define P(fmt, ...) f(fmt, ##__VA_ARGS__)\nP(x) P(x, 1) __CCIIGS__\n")
        r = run([CC, "--cpp=" + TOOL, "--std=gnu11", "-E", c])
        squeezed = "".join(r.stdout.split())
        out.append(("dash_E_output", r.returncode == 0 and "f(x)f(x,1)1" in squeezed, r.stdout.strip()[-200:]))
        # every predefine reaches the cpp, the ORCA set included, and none is
        # one the cpp already has: __STDC_HOSTED__ was, and the cpp warned
        # it was redefined (CC-41)
        with open(c, "w", newline="\n") as f:
            f.write("int v = __STDC_NO_VLA__ + __ORCAC__ + __ORCAC_HAS_LONG_LONG__;\n"
                    "char s[] = __VERSION__;\n")
        r = run([CC, "--cpp=" + TOOL, "--std=c99", "-S", c, "-o", s])
        out.append(("orca_predefines_clean", r.returncode == 0 and "redefined" not in r.stderr
                    and "undeclared" not in r.stderr, r.stderr.strip()))
        r = run([CC, "--cpp=" + TOOL + "-no-such-tool", "-S", c, "-o", s])
        out.append(("missing_tool_is_an_error", r.returncode != 0 and "external preprocessor" in r.stderr,
                    r.stderr.strip()))
    return out


def tool_works():
    if not TOOL:
        return False
    env = dict(os.environ)   # as cciigs does: the tool's own directory first (MSYS2's DLLs)
    env["PATH"] = os.path.dirname(TOOL) + os.pathsep + env.get("PATH", "")
    try:
        return run([TOOL, "--version"], timeout=60, env=env).returncode == 0
    except OSError:
        return False


if __name__ == "__main__":
    if TOOL and not tool_works():
        print(f"SKIP: the external cpp {TOOL!r} does not run; only #line is checked")
        TOOL = None
    bad = 0
    for name, ok, detail in checks():
        print(f"{'PASS' if ok else 'FAIL'} {name}")
        if not ok:
            bad += 1
            print("  " + detail)
    if TOOL:
        values.CASES = [{"name": "external_cpp_gnu_forms", "lang": "c", "runtime": True,
                         "cflags": ["--cpp=" + TOOL, "--std=gnu11"], "src": PROGRAM,
                         "asserts": [(values.RES, 16, 5), (values.RES + 0x02, 16, 6), (values.RES + 0x04, 16, 102), (values.RES + 0x06, 16, 1020),
                                     (values.RES + 0x08, 16, 1)]}]
        bad += 1 if values.main() else 0
    sys.exit(1 if bad else 0)
