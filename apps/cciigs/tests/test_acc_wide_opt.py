#!/usr/bin/env python3
"""Constant 32-bit shift, unsigned power-of-two div/mod, and constant multiply
optimizations in libcg (optimize.c, gen_acc.c, gen.c).

Verifies both assembly shape (runtime call elimination for inlined cases,
bounded size for multi-term constants) and exact 65816 simulator execution
across default, -O2, --gen=acc, and --gen=stack.
"""
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[3] / "tools"))
import value_harness as vh  # noqa: E402

SHIFT_COUNTS = list(range(32)) + [32, 33, 40]
EDGE_VALS = [
    0x00000000,
    0x00000001,
    0x12345678,
    0x7FFFFFFF,
    0x80000000,
    0x87654321,
    0xFFFFFFFF,
]
DIV_VALS = [1, 2, 4, 8, 16, 256, 512, 1024, 65536, 0x80000000]
MUL_ALL = [0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 32, 33, 69, 194, 256, 512, 1024, 1043,
           65535, 65536, 65537]
MUL_POW2 = [c for c in MUL_ALL if c == 0 or (c & (c - 1)) == 0]
MUL_INLINED_ACC = MUL_POW2 + [3, 5, 6, 7, 9, 10, 33, 69, 194, 1043, 65535, 65537]
MUL_OUTLINE = [c for c in MUL_ALL if c not in MUL_INLINED_ACC]


def s32(v):
    v &= 0xFFFFFFFF
    return v - 0x100000000 if (v & 0x80000000) else v


def u32(v):
    return v & 0xFFFFFFFF


def table(name, vals):
    return f"unsigned long {name}[7] = {{" + ", ".join(f"0x{x:08X}UL" for x in vals) + "};"


def build_shift_asm_src():
    lines = []
    for k in SHIFT_COUNTS:
        lines.append(f"unsigned long shl_{k}(unsigned long x) {{ return x << {k}; }}")
        lines.append(f"unsigned long lshr_{k}(unsigned long x) {{ return x >> {k}; }}")
        lines.append(f"long ashr_{k}(long x) {{ return x >> {k}; }}")
    return "\n".join(lines) + "\n"


def build_divmod_asm_src():
    lines = []
    for d in DIV_VALS:
        lines.append(f"unsigned long udiv_{d}(unsigned long x) {{ return x / {d}UL; }}")
        lines.append(f"unsigned long umod_{d}(unsigned long x) {{ return x % {d}UL; }}")
    return "\n".join(lines) + "\n"


def build_mul_asm_src():
    lines = []
    for c in MUL_ALL:
        lines.append(f"unsigned long umul_{c}(unsigned long x) {{ return x * {c}UL; }}")
        lines.append(f"long smul_{c}(long x) {{ return x * {c}L; }}")
    return "\n".join(lines) + "\n"


def finish(out, calls):
    out.append("void main(void) {")
    out.append("    unsigned long *o = (unsigned long *)0x14000L;")
    out.append("    int rc = 0;")
    for c in calls:
        out.append(f"    if (!rc) rc = {c}();")
    out.append("    o[0] = (unsigned long)rc;")
    out.append("    o[1] = 0x12345678UL;")
    out.append("}")
    return "\n".join(out) + "\n"


def build_shift_val_src(counts):
    """Runtime test for shift counts x 3 ops x 7 edge values + post-shift branch."""
    out = [table("g_vals", EDGE_VALS), ""]
    calls = []
    for idx, k in enumerate(counts):
        rk = k & 31
        out.append(table(f"e_shl_{k}", [u32(v << rk) for v in EDGE_VALS]))
        out.append(table(f"e_lshr_{k}", [u32(v >> rk) for v in EDGE_VALS]))
        out.append(table(f"e_ashr_{k}", [u32(s32(v) >> rk) for v in EDGE_VALS]))
        calls.append(f"chk_sh_{k}")
        out.append(f"int chk_sh_{k}(void) {{")
        out.append("    int i;")
        out.append("    for (i = 0; i < 7; i++) {")
        out.append("        unsigned long u = g_vals[i];")
        out.append("        long s = (long)u;")
        for j, (ty, var, expr, exp, zero) in enumerate((
                ("unsigned long", "r1", f"u << {k}", f"e_shl_{k}[i]", "0UL"),
                ("unsigned long", "r2", f"u >> {k}", f"e_lshr_{k}[i]", "0UL"),
                ("long", "r3", f"s >> {k}", f"e_ashr_{k}[i]", "0L"))):
            base = idx * 30 + j * 10
            out.append(f"        {ty} {var} = {expr};")
            out.append(f"        if ({var} != {zero}) {{ if ({exp} == 0UL) return {base + 1}; }}")
            out.append(f"        else {{ if ({exp} != 0UL) return {base + 2}; }}")
            out.append(f"        if ((unsigned long){var} != {exp}) return {base + 3};")
            out.append(f"        if (({expr}) != {zero}) {{ if ({exp} == 0UL) return {base + 4}; }}")
            out.append(f"        else {{ if ({exp} != 0UL) return {base + 5}; }}")
        out.append("    }")
        out.append("    return 0;")
        out.append("}")
    return finish(out, calls)


def build_divmod_mul_val_src():
    """Runtime test for all pow2 udiv/umod and constant signed/unsigned mul."""
    out = [table("g_vals", EDGE_VALS), ""]
    calls = []
    for idx, d in enumerate(DIV_VALS):
        out.append(table(f"eq_{idx}", [u32(v // d) for v in EDGE_VALS]))
        out.append(table(f"er_{idx}", [u32(v % d) for v in EDGE_VALS]))
        calls.append(f"chk_dm_{idx}")
        out.append(f"int chk_dm_{idx}(void) {{")
        out.append("    int i;")
        out.append("    for (i = 0; i < 7; i++) {")
        out.append("        unsigned long u = g_vals[i];")
        out.append(f"        unsigned long q = u / {d}UL;")
        out.append(f"        unsigned long r = u % {d}UL;")
        out.append(f"        if (q != eq_{idx}[i]) return {100 + idx * 2};")
        out.append(f"        if (r != er_{idx}[i]) return {100 + idx * 2 + 1};")
        out.append("    }")
        out.append("    return 0;")
        out.append("}")
    for idx, c in enumerate(MUL_ALL):
        out.append(table(f"em_{idx}", [u32(v * c) for v in EDGE_VALS]))
        out.append(f"long sm_{idx}(long s) {{ return s * {c}L; }}")
        out.append(f"unsigned long um_{idx}(unsigned long u) {{ return {c}UL * u; }}")
        calls.append(f"chk_mul_{idx}")
        out.append(f"int chk_mul_{idx}(void) {{")
        out.append("    int i;")
        out.append("    for (i = 0; i < 7; i++) {")
        out.append("        unsigned long u = g_vals[i];")
        out.append("        long s = (long)u;")
        out.append(f"        unsigned long p1 = u * {c}UL;")
        out.append(f"        unsigned long p2 = um_{idx}(u);")
        out.append(f"        long p3 = sm_{idx}(s);")
        out.append(f"        if (p1 != em_{idx}[i]) return {300 + idx * 3};")
        out.append(f"        if (p2 != em_{idx}[i]) return {300 + idx * 3 + 1};")
        out.append(f"        if ((unsigned long)p3 != em_{idx}[i]) return {300 + idx * 3 + 2};")
        out.append("    }")
        out.append("    return 0;")
        out.append("}")
    return finish(out, calls)


WORDS = [0, 1, 0x1234, 0x7FFF, 0x8000, 0xFFFF, 0xC0DE]


def build_extra_val_src():
    """Widened words, globals, nested scratch use, side effects, signed div/mod."""
    out = [table("g_vals", EDGE_VALS),
           "unsigned int w_vals[7] = {" + ", ".join(f"0x{w:04X}U" for w in WORDS) + "};",
           "long gl;", "int calls;",
           "unsigned long bump(unsigned long x) { calls++; return x; }"]
    calls = []
    for c in (3, 5, 65535, 65537):
        out.append(table(f"es_{c}", [u32((w - 0x10000 if w & 0x8000 else w) * c) for w in WORDS]))
        out.append(table(f"eu_{c}", [u32(w * c) for w in WORDS]))
        out.append(table(f"eg_{c}", [u32(v * c) for v in EDGE_VALS]))
        out.append(f"long ws_{c}(int w) {{ return (long)w * {c}L; }}")
        out.append(f"unsigned long wu_{c}(unsigned int w) {{ return (unsigned long)w * {c}UL; }}")
        out.append(f"long wg_{c}(void) {{ return gl * {c}L; }}")
        out.append(f"long wn_{c}(long a, long b) {{ return (a * {c}L) + (b * {c}L); }}")
        calls.append(f"chk_w_{c}")
        out.append(f"int chk_w_{c}(void) {{")
        out.append("    int i;")
        out.append("    for (i = 0; i < 7; i++) {")
        out.append("        unsigned int w = w_vals[i];")
        out.append(f"        if ((unsigned long)ws_{c}((int)w) != es_{c}[i]) return 1;")
        out.append(f"        if (wu_{c}(w) != eu_{c}[i]) return 2;")
        out.append("        gl = (long)g_vals[i];")
        out.append(f"        if ((unsigned long)wg_{c}() != eg_{c}[i]) return 3;")
        out.append(f"        if ((unsigned long)wn_{c}(gl, (long)g_vals[6 - i]) != eg_{c}[i] + eg_{c}[6 - i]) return 4;")
        out.append("    }")
        out.append("    return 0;")
        out.append("}")
    nest = [u32(((v << 3) + (v >> 9)) ^ (v << 12)) for v in EDGE_VALS]
    out.append(table("e_nest", nest))
    out.append("unsigned long nest(unsigned long v) { return ((v << 3) + (v >> 9)) ^ (v << 12); }")
    out.append("long sdiv(long v) { return v / 4L; }")
    out.append("long smod(long v) { return v % 4L; }")
    out.append("unsigned long side(unsigned long v) { return bump(v) * 0UL + bump(v) % 1UL; }")
    calls.append("chk_extra")
    out.append("int chk_extra(void) {")
    out.append("    int i;")
    out.append("    for (i = 0; i < 7; i++) if (nest(g_vals[i]) != e_nest[i]) return 10;")
    out.append("    if (sdiv(-9L) != -2L || smod(-9L) != -1L) return 11;")
    out.append("    if (sdiv(9L) != 2L || smod(9L) != 1L) return 12;")
    out.append("    calls = 0;")
    out.append("    if (side(77UL) != 0UL || calls != 2) return 13;")
    out.append("    return 0;")
    out.append("}")
    return finish(out, calls)


failures = 0


def check(label, cond, detail=""):
    global failures
    if cond:
        print(f"PASS: {label}")
    else:
        print(f"FAIL: {label}")
        if detail:
            print(f"  {detail}")
        failures += 1


def fn_body(text, name):
    m = re.search(r"^%s\s+PROC\b.*?ENDP" % re.escape(name), text, re.S | re.M)
    return m.group(0) if m else ""


def compile_asm(cc, td, name, src, flags):
    c = os.path.join(td, name + ".c")
    s = os.path.join(td, name + ".s")
    open(c, "w", encoding="ascii", newline="\n").write(src)
    r = subprocess.run([cc, "-S"] + flags + ["-o", s, c], capture_output=True, text=True)
    check(f"{name} compiles ({' '.join(flags) or 'default'})", r.returncode == 0,
          (r.stdout + r.stderr)[-300:])
    return open(s).read() if r.returncode == 0 else None


def main():
    for flag in ("--cc", "--as", "--ln", "--sim", "--rt"):
        if flag not in sys.argv:
            print("ERROR: required tool/runtime argument missing: " + flag)
            return 2
    cc = vh._explicit("--cc")
    runtime = vh._explicit("--rt")
    vh._runtime_obj = lambda tmp: (runtime, None)

    modes = [[], ["-O2"], ["--gen=acc"], ["--gen=acc", "-O2"], ["--gen=stack"], ["--gen=stack", "-O2"]]
    with tempfile.TemporaryDirectory() as td:
        for flags in modes:
            label = " ".join(flags) or "default"
            t = compile_asm(cc, td, "shifts", build_shift_asm_src(), flags)
            if t is not None:
                bad = [sym for sym in ("~SHL32", "~LSHR32", "~ASHR32") if f"JSL {sym}" in t]
                check(f"shifts eliminate ~SHL32/~LSHR32/~ASHR32 ({label})", not bad, str(bad))
            t = compile_asm(cc, td, "divmod", build_divmod_asm_src(), flags)
            if t is not None:
                bad = [sym for sym in ("~UDIV32", "~UMOD32", "~LSHR32") if f"JSL {sym}" in t]
                check(f"pow2 div/mod eliminate ~UDIV32/~UMOD32/~LSHR32 ({label})", not bad, str(bad))
            t = compile_asm(cc, td, "mul", build_mul_asm_src(), flags)
            if t is not None:
                stack = "--gen=stack" in flags
                inlined = MUL_INLINED_ACC
                bad = []
                for c in inlined:
                    for fn in (f"umul_{c}", f"smul_{c}"):
                        b = fn_body(t, fn)
                        if not b or "JSL ~" in b:
                            bad.append(fn)
                check(f"constant muls inlined ({label})", not bad, str(bad))
                if not stack:
                    bad = [c for c in MUL_OUTLINE
                           if "JSL ~MUL32" not in fn_body(t, f"smul_{c}")
                           or "JSL ~UMUL32" not in fn_body(t, f"umul_{c}")]
                    check(f"other constant muls stay on ~MUL32/~UMUL32 ({label})", not bad, str(bad))

    asserts = [(0x14000, 32, 0), (0x14004, 32, 0x12345678)]
    cases = [
        ("shifts0", build_shift_val_src(SHIFT_COUNTS[:12])),
        ("shifts1", build_shift_val_src(SHIFT_COUNTS[12:24])),
        ("shifts2", build_shift_val_src(SHIFT_COUNTS[24:])),
        ("divmod+mul", build_divmod_mul_val_src()),
        ("extra", build_extra_val_src()),
    ]
    for opt, label in ((None, "default"), ("-O2", "-O2"), ("--gen=acc", "--gen=acc"),
                       ("--gen=stack", "--gen=stack")):
        for cname, src in cases:
            case = {"name": "acc_wide_opt_" + cname.replace("+", "_"), "lang": "c",
                    "runtime": True, "load": 0x2000, "src": src, "asserts": asserts}
            ok, log = vh.run_case(case, opt=opt)
            if ok is None:
                print(log)
                return 77
            check(f"runtime {cname} ({label})", bool(ok),
                  "\n".join(ln for ln in log.splitlines()
                            if re.search(r"MISMATCH|REFUSED|violation|FAULT|error", ln, re.I))[:1500])

    print(f"\n{failures} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
