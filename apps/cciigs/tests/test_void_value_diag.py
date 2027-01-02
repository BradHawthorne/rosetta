#!/usr/bin/env python3
"""A void expression's value may not be used (ledger CC-void-value).

ISO C 6.3.2.2p1: an expression of type void has no value.  cciigs 3.2.2
accepted emit() == 0, !emit(), int x = emit(); and every other use of a
void result, and generated code that consumed a result the void call never
pushed, so the caller's stack was corrupted.  For example, a simulated run of
u_write(...) == sizeof output reached BRK after main returned.

Each invalid case must fail with a diagnostic that names its line; each legal
case must compile.  With the simulator tools given, the legal cases and a
fixed u_write-style pattern (an int-returning write compared with a size) are
also run and their stored results checked.
"""
import argparse
from pathlib import Path
import re
import subprocess
import sys
import tempfile

HEAD = "extern void emit(void);\nextern void emit2(int);\n"

# (name, body lines, expected diagnostic substring)
INVALID = [
    ("cmp_eq", ["return emit() == 0 ? 0 : 1;"], "void value not ignored"),
    ("cmp_ne", ["return emit() != 0;"], "void value not ignored"),
    ("cmp_lt", ["return emit() < 1;"], "void value not ignored"),
    ("add", ["return emit() + 1;"], "void value not ignored"),
    ("not", ["return !emit();"], "void value not ignored"),
    ("land", ["return emit() && 1;"], "void value not ignored"),
    ("lor", ["return 1 || emit();"], "void value not ignored"),
    ("uminus", ["return -emit();"], "void value not ignored"),
    ("if_cond", ["if (emit()) return 1;", "return 0;"], "void value not ignored"),
    ("while_cond", ["while (emit()) { }", "return 0;"], "void value not ignored"),
    ("do_cond", ["do { } while (emit());", "return 0;"], "void value not ignored"),
    ("for_cond", ["for (; emit();) { }", "return 0;"], "void value not ignored"),
    ("switch_cond", ["switch (emit()) { default: break; }", "return 0;"], "void value not ignored"),
    ("tern_cond", ["return emit() ? 1 : 0;"], "void value not ignored"),
    ("arg", ["emit2(emit());", "return 0;"], "void value not ignored"),
    ("init", ["int x = emit();", "return x;"], "void value not ignored"),
    ("assign", ["int x;", "x = emit();", "return x;"], "void value not ignored"),
    ("ret_nonvoid", ["return emit();"], "void value not ignored"),
    ("subscript", ["int a[4];", "return a[emit()];"], "void value not ignored"),
    ("deref", ["return *emit();"], "void value not ignored"),
    ("comma_right_used", ["return (emit(), emit());"], "void value not ignored"),
    ("indirect_void_call", ["void (*fp)(void) = emit;", "return fp() == 0;"], "void value not ignored"),
    ("tern_mixed", ["return 1 ? emit() : 1;"], "conditional expression"),
    ("tern_mixed2", ["return 1 ? 1 : emit();"], "conditional expression"),
    ("tern_mixed_stmt", ["1 ? emit() : 1;", "return 0;"], "conditional expression"),
    ("cast_int", ["return (int)emit();"], "cast operand has void type"),
    ("cast_ptr", ["return (char *)emit() != 0;"], "cast operand has void type"),
    ("used_void_ternary", ["return (1 ? emit() : emit());"], "void value not ignored"),
]

# (name, source) -- must compile.
LEGAL = [
    ("stmt", HEAD + "int main(void) { emit(); return 0; }\n"),
    ("cast_void", HEAD + "int main(void) { (void)emit(); return 0; }\n"),
    # C99 6.8.6.4 makes this a constraint violation, but cciigs has always
    # accepted it (as GCC does with a warning); kept accepted.
    ("return_void_in_void_fn", HEAD + "void f(void) { return emit(); }\n"
                                     "int main(void) { f(); return 0; }\n"),
    ("void_ternary_stmt", HEAD + "int c; int main(void) { c ? emit() : emit(); return 0; }\n"),
    ("comma", HEAD + "int main(void) { return (emit(), 1); }\n"),
    ("comma_stmt", HEAD + "int main(void) { emit(), emit(); return 0; }\n"),
    ("for_init_step", HEAD + "int main(void) { for (emit(); ; emit()) break; return 0; }\n"),
    ("void_ptr_compare", "extern void *vp(void);\n"
                         "int main(void) { return vp() == 0; }\n"),
    ("cast_void_then_comma", HEAD + "int main(void) { return ((void)emit(), 1); }\n"),
    ("sizeof_void_call", HEAD + "int main(void) { return sizeof emit() > 0; }\n"),
]

DIAG = re.compile(r"^(.*?):(\d+): error: (.*)$")


def compile_src(cciigs, path, std):
    return subprocess.run([cciigs, "--std=" + std, "-O2", "-S", str(path),
                           "-o", str(path) + ".s"],
                          capture_output=True, text=True)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--cciigs", required=True)
    ap.add_argument("--asmiigs")
    ap.add_argument("--linkiigs")
    ap.add_argument("--sim")
    ap.add_argument("--rt")
    args = ap.parse_args()
    failures = 0
    with tempfile.TemporaryDirectory() as td:
        tmp = Path(td)
        for std in ("c99", "gnu99"):
            for name, body, want in INVALID:
                lines = [HEAD.rstrip("\n"), "int main(void)", "{"]
                lines += ["  " + b for b in body]
                lines += ["}", ""]
                src = "\n".join(lines)
                idx = 4
                while body[idx - 4].startswith(("int a[", "int x;", "void (*fp)")):
                    idx += 1
                p = tmp / (name + ".c")
                p.write_text(src)
                r = compile_src(args.cciigs, p, std)
                errs = [DIAG.match(l) for l in r.stderr.splitlines()]
                errs = [m for m in errs if m]
                ok = (r.returncode != 0 and errs and want in errs[0].group(3)
                      and int(errs[0].group(2)) == idx + 1)
                print(("PASS" if ok else "FAIL") + f" {std} invalid {name}")
                if not ok:
                    failures += 1
                    print(f"  rc={r.returncode} expected line {idx + 1} '{want}'")
                    print(r.stderr)
            for name, src in LEGAL:
                p = tmp / (name + ".c")
                p.write_text(src)
                r = compile_src(args.cciigs, p, std)
                ok = r.returncode == 0
                print(("PASS" if ok else "FAIL") + f" {std} legal {name}")
                if not ok:
                    failures += 1
                    print(r.stderr)

    if args.sim and args.asmiigs and args.linkiigs and args.rt:
        # value_harness reads the tool paths from sys.argv when imported.
        sys.argv = [sys.argv[0], "--cc", args.cciigs, "--as", args.asmiigs,
                    "--ln", args.linkiigs, "--sim", args.sim, "--rt", args.rt]
        sys.path.insert(0, str(Path(__file__).resolve().parent))
        import test_builtin_values as values
        o = "(volatile unsigned int *)0x20000L"
        values.CASES = [
            {"name": "void_legal_forms", "lang": "c", "runtime": True, "load": 0x2000,
             "src": "static int n;\nstatic void emit(void) { n++; }\n"
                    "static void f(void) { return emit(); }\n"
                    "void main(void) { volatile unsigned int *o = " + o + ";\n"
                    "  emit(); (void)emit(); f(); n ? emit() : emit();\n"
                    "  o[0] = (emit(), 7); emit(), emit();\n"
                    "  for (emit(); ; emit()) break;\n"
                    "  o[1] = n; o[2] = 0xC0DE; }\n",
             "asserts": [(0x20000, 16, 7), (0x20002, 16, 8), (0x20004, 16, 0xC0DE)],
             "allow_writes": []},
            # The fixed form of the failing comparison: the write returns the
            # count, which is compared with the size.
            {"name": "uwrite_style_compare", "lang": "c", "runtime": True, "load": 0x2000,
             "src": "static unsigned int u_write(const char *b, unsigned int n) {\n"
                    "  return b[0] ? n : 0; }\n"
                    "void main(void) { static const char output[5] = \"abcd\";\n"
                    "  volatile unsigned int *o = " + o + ";\n"
                    "  o[0] = u_write(output, sizeof output) == sizeof output;\n"
                    "  o[1] = u_write(\"\", sizeof output) == sizeof output;\n"
                    "  o[2] = 0xC0DE; }\n",
             "asserts": [(0x20000, 16, 1), (0x20002, 16, 0), (0x20004, 16, 0xC0DE)],
             "allow_writes": []},
        ]
        if values.main() != 0:
            failures += 1
    print("failures:", failures)
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
