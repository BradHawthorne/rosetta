#!/usr/bin/env python3
"""Wave 4c: 16-bit mul/div/mod tuning and constant/simple-operand 16-bit shifts."""
import re
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[3] / "tools"))
import value_harness as vh  # noqa: E402

W_MULS = [0, 1, -1, 3, 5, 6, 7, 9, 10, 12, 14, 15, 17, 20, 24, 25, 40, 48, 50,
          80, 100, 160, 255, 257, 320, 640, -3, -12]
U16_EDGE = [0, 1, 2, 3, 9, 10, 11, 99, 100, 999, 1000, 12345, 32767, 32768, 65534, 65535]
S16_EDGE = [-32768, -32767, -100, -17, -9, -8, -7, -3, -2, -1, 0, 1, 2, 3, 7, 8, 9, 17, 100, 32767]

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
        "unsigned int udiv10(unsigned int x) { return x / 10U; }",
        "unsigned int umod10(unsigned int x) { return x % 10U; }",
        "unsigned int udiv100(unsigned int x) { return x / 100U; }",
        "unsigned int udiv3(unsigned int x) { return x / 3U; }",
        "unsigned int umod3(unsigned int x) { return x % 3U; }",
        "int sdiv2(int x) { return x / 2; }",
        "int sdiv8(int x) { return x / 8; }",
        "unsigned int shl_1n(int n) { return 1U << n; }",
        "unsigned int shl_xn(unsigned int x, int n) { return x << n; }",
        "unsigned int shr_xn(unsigned int x, int n) { return x >> n; }",
        "int asr_xn(int x, int n) { return x >> n; }",
        "unsigned int shl_16(unsigned int x) { return x << 16; }",
        "unsigned int pair16(unsigned int a, unsigned int b) { unsigned int q = a / b; unsigned int r = a % b; return q ^ r; }",
        "unsigned int pair16_10(unsigned int a) { unsigned int r = a % 10U; unsigned int q = a / 10U; return q + r; }",
    ]
    for i, c in enumerate(W_MULS):
        lines.append(f"int wmul_{i}(int x) {{ return x * {c}; }}")
    return "\n".join(lines) + "\n"


def build_val_src():
    out = [
        "unsigned int g_u16[%d] = {" % len(U16_EDGE) + ", ".join(f"{x}U" for x in U16_EDGE) + "};",
        "int g_s16[%d] = {" % len(S16_EDGE) + ", ".join(f"{x}" for x in S16_EDGE) + "};",
        "unsigned int f_udiv10(unsigned int x) { return x / 10U; }",
        "unsigned int f_umod10(unsigned int x) { return x % 10U; }",
        "unsigned int f_udiv100(unsigned int x) { return x / 100U; }",
        "unsigned int f_udiv1000(unsigned int x) { return x / 1000U; }",
        "unsigned int f_udiv20(unsigned int x) { return x / 20U; }",
        "unsigned int f_udiv3(unsigned int x) { return x / 3U; }",
        "unsigned int f_umod3(unsigned int x) { return x % 3U; }",
        "unsigned int f_udiv12(unsigned int x) { return x / 12U; }",
        "int f_sdiv2(int x) { return x / 2; }",
        "int f_sdiv8(int x) { return x / 8; }",
        "int f_sdiv256(int x) { return x / 256; }",
        "unsigned int f_shl1(int n) { return 1U << n; }",
        "unsigned int f_shl_xn(unsigned int x, int n) { return x << n; }",
        "unsigned int f_shl_expr(unsigned int x, int n) { return (x + 1U) << n; }",
        "unsigned int f_shr_xn(unsigned int x, int n) { return x >> n; }",
        "int f_asr_xn(int x, int n) { return x >> n; }",
        "unsigned int f_pair16(unsigned int a, unsigned int b) { unsigned int q = a / b; unsigned int r = a % b; return (q << 1) ^ r; }",
        "unsigned int f_pair16_10(unsigned int a) { unsigned int r = a % 10U; unsigned int q = a / 10U; return (q << 4) + r; }",
    ]
    for i, c in enumerate(W_MULS):
        out.append(f"unsigned int f_wmul_{i}(unsigned int x) {{ return x * {c & 0xFFFF}U; }}")
    out.append("void main(void) {")
    out.append("    unsigned long *o = (unsigned long *)0x14000L;")
    out.append("    int rc = 0;")
    code = 1
    for i, c in enumerate(W_MULS):
        for vi in (0, 1, 5, 11, 12, 13, 15):
            x = U16_EDGE[vi]
            exp = (x * (c & 0xFFFF)) & 0xFFFF
            out.append(f"    if (!rc && f_wmul_{i}(g_u16[{vi}]) != {exp}U) rc = {code};")
            code += 1
    for vi, x in enumerate(U16_EDGE):
        for fn, exp in (
            ("f_udiv10", x // 10),
            ("f_umod10", x % 10),
            ("f_udiv100", x // 100),
            ("f_udiv1000", x // 1000),
            ("f_udiv20", x // 20),
            ("f_udiv3", x // 3),
            ("f_umod3", x % 3),
            ("f_udiv12", x // 12),
            ("f_pair16_10", (((x // 10) << 4) + (x % 10)) & 0xFFFF),
        ):
            out.append(f"    if (!rc && {fn}(g_u16[{vi}]) != {exp}U) rc = {code};")
            code += 1
    for vi, x in enumerate(S16_EDGE):
        for fn, d in (("f_sdiv2", 2), ("f_sdiv8", 8), ("f_sdiv256", 256)):
            q = -(abs(x) // d) if x < 0 else (x // d)
            out.append(f"    if (!rc && f_{fn[2:]}(g_s16[{vi}]) != {q}) rc = {code};")
            code += 1
    for n in (0, 1, 4, 7, 8, 12, 15, 16, 19):
        sh = n & 15
        out.append(f"    if (!rc && f_shl1({n}) != {(1 << sh) & 0xFFFF}U) rc = {code};")
        code += 1
        out.append(f"    if (!rc && f_shl_xn(0x1234U, {n}) != {(0x1234 << sh) & 0xFFFF}U) rc = {code};")
        code += 1
        out.append(f"    if (!rc && f_shl_expr(0x1233U, {n}) != {(0x1234 << sh) & 0xFFFF}U) rc = {code};")
        code += 1
        out.append(f"    if (!rc && f_shr_xn(0xABCDU, {n}) != {(0xABCD >> sh) & 0xFFFF}U) rc = {code};")
        code += 1
        sv = (-0x1234) >> sh
        out.append(f"    if (!rc && f_asr_xn(-0x1234, {n}) != {sv}) rc = {code};")
        code += 1
    for a, b in ((12345, 7), (65535, 13), (0, 7), (65535, 65535)):
        exp = (((a // b) << 1) ^ (a % b)) & 0xFFFF
        out.append(f"    if (!rc && f_pair16({a}U, {b}U) != {exp}U) rc = {code};")
        code += 1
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
            t = compile_asm(cc, td, "w4c", build_asm_src(), flags)
            if t is None:
                continue
            bad = [f"wmul_{i}" for i in range(len(W_MULS))
                   if not fn_body(t, f"wmul_{i}") or "JSL ~MUL16" in fn_body(t, f"wmul_{i}")
                   or "JSL ~UMUL16" in fn_body(t, f"wmul_{i}")]
            check(f"all 16-bit constant muls inlined ({label})", not bad, str(bad))
            for fn, want in (
                ("udiv10", "~UDIVMOD10_16"),
                ("umod10", "~UMOD10_16"),
                ("udiv100", "~UDIVMOD10_16"),
                ("udiv3", "~UDIVMOD3_16"),
                ("umod3", "~UMOD3_16"),
            ):
                b = fn_body(t, fn)
                ok = (f"JSL {want}" in b) and ("~UDIV16" not in b) and ("~UMOD16" not in b)
                check(f"{fn} uses {want} ({label})", ok, b.strip()[:200])
            for fn in ("sdiv2", "sdiv8"):
                b = fn_body(t, fn)
                check(f"{fn} eliminates ~DIV16 ({label})", b and "~DIV16" not in b, b.strip()[:200])
            if "--gen=acc" in flags:
                for fn in ("shl_1n", "shl_xn", "shr_xn", "asr_xn", "shl_16"):
                    b = fn_body(t, fn)
                    ok = b and ("~SHL16" not in b) and ("~LSHR16" not in b) and ("~ASHR16" not in b)
                    check(f"{fn} eliminates 16-bit shift helper ({label})", ok, b.strip()[:200])
                for fn, want in (("pair16", "~UDIVMOD16"), ("pair16_10", "~UDIVMOD10_16")):
                    b = fn_body(t, fn)
                    ok = (f"JSL {want}" in b) and ("~UDIV16" not in b) and ("~UMOD16" not in b)
                    check(f"{fn} fused via {want} ({label})", ok, b.strip()[:200])

    asserts = [(0x14000, 32, 0), (0x14004, 32, 0x12345678)]
    src = build_val_src()
    for opt, label in (("--gen=acc", "acc"), ("--gen=stack", "stack"), ("-O2", "O2")):
        case = {"name": "w4c_word_shift", "lang": "c", "runtime": True,
                "load": 0x2000, "src": src, "asserts": asserts}
        ok, log = vh.run_case(case, opt=opt)
        if ok is None:
            print(log)
            return 77
        check(f"runtime word_shift ({label})", bool(ok),
              "\n".join(ln for ln in log.splitlines()
                        if re.search(r"MISMATCH|REFUSED|violation|FAULT|error", ln, re.I))[:1500])

    print(f"\n{failures} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
