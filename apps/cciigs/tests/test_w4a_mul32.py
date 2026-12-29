#!/usr/bin/env python3
"""Wave 4a: 32-bit constant multiply inlining and 16x16->32 range analysis."""
import re
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[3] / "tools"))
import value_harness as vh  # noqa: E402

CONST_MULS = [
    0, 1, -1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 12, 14, 15, 16, 17, 18, 20, 21,
    24, 25, 27, 28, 30, 31, 33, 35, 36, 40, 45, 48, 49, 50, 60, 80, 96,
    100, 120, 160, 200, 255, 257, 320, 400, 640, -3, -5, -12, -24,
    65535, 65537,
]

EDGE_VALS = [
    0x00000000,
    0x00000001,
    0x00007FFF,
    0x00008000,
    0x0000FFFF,
    0x12345678,
    0x7FFFFFFF,
    0x80000000,
    0xFFFFFFFF,
]

U16_EDGE = [0, 1, 2, 194, 1234, 32767, 32768, 65534, 65535]
S16_EDGE = [-32768, -32767, -1234, -1, 0, 1, 194, 1234, 32767]

failures = 0


def check(name, ok, detail=""):
    global failures
    if ok:
        print(f"  PASS  {name}")
    else:
        failures += 1
        print(f"  FAIL  {name}: {detail}")


def compile_asm(cc, td, name, src, flags):
    p_c = Path(td) / f"{name}.c"
    p_s = Path(td) / f"{name}.s"
    p_c.write_text(src)
    r = subprocess.run([cc] + flags + [str(p_c), "-o", str(p_s)],
                       capture_output=True, text=True)
    if r.returncode != 0:
        check(f"compile {name} ({' '.join(flags)})", False, r.stderr.strip()[:400])
        return None
    return p_s.read_text()


def fn_body(asm, fn):
    m = re.search(r"^%s\s+(?:PROC|START)\b.*?(?:ENDP|END)" % re.escape(fn), asm, re.M | re.S)
    return m.group(0) if m else ""


def build_asm_src():
    lines = [
        "struct S12 { long a[3]; };",
        "struct S20 { long a[5]; };",
        "struct S24 { long a[6]; };",
        "struct S48 { long a[12]; };",
        "struct S12 a12[8]; struct S20 a20[8]; struct S24 a24[8]; struct S48 a48[8];",
        "long idx12(int i) { return a12[i].a[0]; }",
        "long idx20(int i) { return a20[i].a[0]; }",
        "long idx24(int i) { return a24[i].a[0]; }",
        "long idx48(int i) { return a48[i].a[0]; }",
        "unsigned long expr12(unsigned long x) { return (x + 1UL) * 12UL; }",
        "unsigned long expr100(unsigned long x) { return (x + 3UL) * 100UL; }",
        "unsigned long u16x16(unsigned int a, unsigned int b) { return (unsigned long)a * (unsigned long)b; }",
        "long s16x16(int a, int b) { return (long)a * (long)b; }",
        "long s16_const194(int a) { return (long)a * 194L; }",
        "unsigned long u16_mask(unsigned long x, unsigned long y) { return (x & 0xFFFFUL) * (y & 0xFFFFUL); }",
        "unsigned long u16_shr(unsigned long x, unsigned long y) { return (x >> 16) * (y >> 16); }",
    ]
    for idx, c in enumerate(CONST_MULS):
        lines.append(f"long cmul_{idx}(long x) {{ return x * {c}L; }}")
    return "\n".join(lines) + "\n"


def build_const_val_src():
    out = [
        "unsigned long g_vals[9] = {" + ", ".join(f"0x{x:08X}UL" for x in EDGE_VALS) + "};",
        "struct S24 { long a[6]; };",
        "struct S24 g_s24[8];",
        "long f_idx24(int i) { return g_s24[i].a[2]; }",
        "unsigned long f_expr12(unsigned long x) { return (x + 1UL) * 12UL; }",
        "unsigned long f_expr100(unsigned long x) { return (x + 3UL) * 100UL; }",
    ]
    for idx, c in enumerate(CONST_MULS):
        out.append(f"unsigned long f_cmul_{idx}(unsigned long x) {{ return x * 0x{c & 0xFFFFFFFF:08X}UL; }}")
    out.append("void main(void) {")
    out.append("    unsigned long *o = (unsigned long *)0x14000L;")
    out.append("    int rc = 0;")
    out.append("    g_s24[5].a[2] = 0x55AA33CCL;")
    out.append("    if (f_idx24(5) != 0x55AA33CCL) rc = 1;")
    out.append("    if (!rc && f_expr12(12345UL) != 148152UL) rc = 2;")
    out.append("    if (!rc && f_expr100(12345UL) != 1234800UL) rc = 3;")
    code = 10
    for idx, c in enumerate(CONST_MULS):
        for vi, x in enumerate(EDGE_VALS):
            exp = (x * (c & 0xFFFFFFFF)) & 0xFFFFFFFF
            out.append(f"    if (!rc && f_cmul_{idx}(g_vals[{vi}]) != 0x{exp:08X}UL) rc = {code};")
            code += 1
    out.append("    o[0] = (unsigned long)rc;")
    out.append("    o[1] = 0x12345678UL;")
    out.append("}")
    return "\n".join(out) + "\n"


def build_16x16_val_src():
    out = [
        "unsigned int g_u16[9] = {" + ", ".join(f"{x}U" for x in U16_EDGE) + "};",
        "int g_s16[9] = {" + ", ".join(f"{x}" for x in S16_EDGE) + "};",
        "unsigned char g_u8[4] = {0, 1, 127, 255};",
        "signed char g_s8[4] = {-128, -1, 0, 127};",
        "unsigned long f_uu(unsigned int a, unsigned int b) { return (unsigned long)a * (unsigned long)b; }",
        "long f_ss(int a, int b) { return (long)a * (long)b; }",
        "long f_s194(int a) { return (long)a * 194L; }",
        "unsigned long f_u8u16(unsigned char a, unsigned int b) { return (unsigned long)a * (unsigned long)b; }",
        "long f_s8s16(signed char a, int b) { return (long)a * (long)b; }",
        "long f_mixed(unsigned int a, int b) { return (long)(unsigned long)a * (long)b; }",
        "unsigned long f_mask(unsigned long x, unsigned long y) { return (x & 0xFFFFUL) * (y & 0xFFFFUL); }",
        "unsigned long f_shr(unsigned long x, unsigned long y) { return (x >> 16) * (y >> 16); }",
        "void main(void) {",
        "    unsigned long *o = (unsigned long *)0x14000L;",
        "    int rc = 0;",
    ]
    code = 1
    for i, a in enumerate(U16_EDGE):
        for j, b in enumerate(U16_EDGE):
            exp = (a * b) & 0xFFFFFFFF
            out.append(f"    if (!rc && f_uu(g_u16[{i}], g_u16[{j}]) != 0x{exp:08X}UL) rc = {code};")
            code += 1
    for i, a in enumerate(S16_EDGE):
        for j, b in enumerate(S16_EDGE):
            exp = (a * b) & 0xFFFFFFFF
            out.append(f"    if (!rc && (unsigned long)f_ss(g_s16[{i}], g_s16[{j}]) != 0x{exp:08X}UL) rc = {code};")
            code += 1
    for i, a in enumerate(S16_EDGE):
        exp = (a * 194) & 0xFFFFFFFF
        out.append(f"    if (!rc && (unsigned long)f_s194(g_s16[{i}]) != 0x{exp:08X}UL) rc = {code};")
        code += 1
    for i, a in enumerate([0, 1, 127, 255]):
        for j in (0, 1, 6, 8):
            exp = (a * U16_EDGE[j]) & 0xFFFFFFFF
            out.append(f"    if (!rc && f_u8u16(g_u8[{i}], g_u16[{j}]) != 0x{exp:08X}UL) rc = {code};")
            code += 1
    for i, a in enumerate([-128, -1, 0, 127]):
        for j in (0, 3, 4, 8):
            exp = (a * S16_EDGE[j]) & 0xFFFFFFFF
            out.append(f"    if (!rc && (unsigned long)f_s8s16(g_s8[{i}], g_s16[{j}]) != 0x{exp:08X}UL) rc = {code};")
            code += 1
    for a_i, b_i in ((8, 3), (8, 0), (6, 3), (6, 8)):
        exp = (U16_EDGE[a_i] * S16_EDGE[b_i]) & 0xFFFFFFFF
        out.append(f"    if (!rc && (unsigned long)f_mixed(g_u16[{a_i}], g_s16[{b_i}]) != 0x{exp:08X}UL) rc = {code};")
        code += 1
    out.append(f"    if (!rc && f_mask(0xDEAD1234UL, 0xBEEF5678UL) != 0x{(0x1234 * 0x5678):08X}UL) rc = {code};")
    code += 1
    out.append(f"    if (!rc && f_shr(0x1234DEADUL, 0x5678BEEFUL) != 0x{(0x1234 * 0x5678):08X}UL) rc = {code};")
    out.append("    o[0] = (unsigned long)rc;")
    out.append("    o[1] = 0x12345678UL;")
    out.append("}")
    return "\n".join(out) + "\n"


def main():
    for flag in ("--cc", "--as", "--ln", "--sim", "--rt"):
        if flag not in sys.argv:
            print("ERROR: required tool/runtime argument missing: " + flag)
            return 2
    cc = vh._explicit("--cc")
    runtime = vh._explicit("--rt")
    vh._runtime_obj = lambda tmp: (runtime, None)

    with tempfile.TemporaryDirectory() as td:
        for flags in (["--gen=acc", "-O2"], ["--gen=stack", "-O2"]):
            label = " ".join(flags)
            t = compile_asm(cc, td, "w4a", build_asm_src(), flags)
            if t is None:
                continue
            bad = []
            for fn in ("idx12", "idx20", "idx24", "idx48", "expr12", "expr100") + tuple(
                f"cmul_{i}" for i in range(len(CONST_MULS))
            ):
                b = fn_body(t, fn)
                if not b or "JSL ~MUL32" in b or "JSL ~UMUL32" in b:
                    bad.append(fn)
            check(f"all constant 32-bit muls and struct indexes inlined ({label})", not bad, str(bad))
            if "--gen=acc" in flags:
                for fn, sym in (
                    ("u16x16", "~UMUL16X16"),
                    ("s16x16", "~MUL16X16"),
                ):
                    b = fn_body(t, fn)
                    ok = (f"JSL {sym}" in b) and ("~MUL32" not in b) and ("~UMUL32" not in b)
                    check(f"{fn} uses {sym} ({label})", ok, b.strip()[:200])
                b = fn_body(t, "s16_const194")
                check(f"s16_const194 constant multiply inlined ({label})",
                      bool(b) and "JSL ~" not in b, b.strip()[:200])
                for fn, sym in (
                    ("u16_mask", "~UMUL16X16"),
                    ("u16_shr", "~UMUL16X16"),
                ):
                    b = fn_body(t, fn)
                    ok = (f"JSL {sym}" in b) and ("~MUL32" not in b) and ("~UMUL32" not in b)
                    check(f"{fn} uses {sym} ({label})", ok, b.strip()[:200])

    asserts = [(0x14000, 32, 0), (0x14004, 32, 0x12345678)]
    for opt, label in (("--gen=acc", "acc"), ("--gen=stack", "stack"), ("-O2", "O2")):
        for cname, src in (("const_mul32", build_const_val_src()), ("mul16x16", build_16x16_val_src())):
            case = {"name": "w4a_" + cname, "lang": "c", "runtime": True,
                    "load": 0x2000, "src": src, "asserts": asserts}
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
