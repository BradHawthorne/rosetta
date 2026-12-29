#!/usr/bin/env python3
"""Wave 4b: 32-bit unsigned divide/mod by constant, fast /10 & /3, and fused ~UDIVMOD32."""
import re
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[3] / "tools"))
import value_harness as vh  # noqa: E402

EDGE_U32 = [
    0, 1, 2, 3, 4, 5, 9, 10, 11, 19, 20, 29, 30,
    99, 100, 101, 999, 1000, 1001,
    65534, 65535, 65536, 65537, 65540,
    0x0012D687,  # 1234567
    0x7FFFFFFF, 0x80000000,
    0xFFFFFFF5, 0xFFFFFFF6, 0xFFFFFFFE, 0xFFFFFFFF,
]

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
    return """
unsigned long div10(unsigned long x) { return x / 10UL; }
unsigned long mod10(unsigned long x) { return x % 10UL; }
unsigned long div100(unsigned long x) { return x / 100UL; }
unsigned long div1000(unsigned long x) { return x / 1000UL; }
unsigned long div3(unsigned long x) { return x / 3UL; }
unsigned long mod3(unsigned long x) { return x % 3UL; }
unsigned long pair_var(unsigned long a, unsigned long b) {
    unsigned long q, r;
    q = a / b;
    r = a % b;
    return q ^ r;
}
unsigned long pair_10(unsigned long a) {
    unsigned long q, r;
    r = a % 10UL;
    q = a / 10UL;
    return q + r;
}
char g_buf[16];
int c_num(unsigned long n) {
    int i = 0;
    do {
        g_buf[i++] = (char)('0' + (n % 10UL));
        n /= 10UL;
    } while (n);
    return i;
}
"""


def build_val_src():
    out = [
        "unsigned long g_vals[%d] = {" % len(EDGE_U32)
        + ", ".join(f"0x{x:08X}UL" for x in EDGE_U32) + "};",
        "unsigned long f_div10(unsigned long x) { return x / 10UL; }",
        "unsigned long f_mod10(unsigned long x) { return x % 10UL; }",
        "unsigned long f_div100(unsigned long x) { return x / 100UL; }",
        "unsigned long f_div1000(unsigned long x) { return x / 1000UL; }",
        "unsigned long f_div20(unsigned long x) { return x / 20UL; }",
        "unsigned long f_div3(unsigned long x) { return x / 3UL; }",
        "unsigned long f_mod3(unsigned long x) { return x % 3UL; }",
        "unsigned long f_div12(unsigned long x) { return x / 12UL; }",
        "unsigned long f_pair_var(unsigned long a, unsigned long b) {",
        "    unsigned long q, r;",
        "    q = a / b;",
        "    r = a % b;",
        "    return (q << 1) ^ r;",
        "}",
        "unsigned long f_pair_10(unsigned long a) {",
        "    unsigned long q, r;",
        "    r = a % 10UL;",
        "    q = a / 10UL;",
        "    return (q << 4) + r;",
        "}",
        "unsigned long f_no_fuse_overwrite(unsigned long a) {",
        "    unsigned long r;",
        "    a = a / 10UL;",
        "    r = a % 10UL;",
        "    return r;",
        "}",
        "char g_buf[16];",
        "int f_cnum(unsigned long n) {",
        "    int i = 0;",
        "    do {",
        "        g_buf[i++] = (char)('0' + (n % 10UL));",
        "        n /= 10UL;",
        "    } while (n);",
        "    return i;",
        "}",
        "void main(void) {",
        "    unsigned long *o = (unsigned long *)0x14000L;",
        "    int rc = 0;",
    ]
    code = 1
    for i, x in enumerate(EDGE_U32):
        for fn, exp in (
            ("f_div10", x // 10),
            ("f_mod10", x % 10),
            ("f_div100", x // 100),
            ("f_div1000", x // 1000),
            ("f_div20", x // 20),
            ("f_div3", x // 3),
            ("f_mod3", x % 3),
            ("f_div12", x // 12),
        ):
            out.append(f"    if (!rc && {fn}(g_vals[{i}]) != 0x{exp:08X}UL) rc = {code};")
            code += 1
        p10 = (((x // 10) << 4) + (x % 10)) & 0xFFFFFFFF
        out.append(f"    if (!rc && f_pair_10(g_vals[{i}]) != 0x{p10:08X}UL) rc = {code};")
        code += 1
        ov = (x // 10) % 10
        out.append(f"    if (!rc && f_no_fuse_overwrite(g_vals[{i}]) != 0x{ov:08X}UL) rc = {code};")
        code += 1
    for a, b in (
        (12345, 7), (1000000, 13), (0xFFFFFFF0, 0x80000001),
        (0xFFFFFFFF, 100000), (40000, 0x00010000), (0, 7),
    ):
        exp = (((a // b) << 1) ^ (a % b)) & 0xFFFFFFFF
        out.append(f"    if (!rc && f_pair_var(0x{a:08X}UL, 0x{b:08X}UL) != 0x{exp:08X}UL) rc = {code};")
        code += 1
    # Check c_num digit loop produces exact reversed decimal digits
    for n in (0, 9, 10, 65535, 65536, 1234567, 4294967295):
        s = str(n)[::-1]
        out.append(f"    if (!rc && f_cnum(0x{n:08X}UL) != {len(s)}) rc = {code};")
        code += 1
        for k, ch in enumerate(s):
            out.append(f"    if (!rc && g_buf[{k}] != '{ch}') rc = {code};")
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
            t = compile_asm(cc, td, "w4b", build_asm_src(), flags)
            if t is None:
                continue
            for fn, want in (
                ("div10", "~UDIVMOD10_32"),
                ("mod10", "~UMOD10_32"),
                ("div100", "~UDIVMOD10_32"),
                ("div1000", "~UDIVMOD10_32"),
                ("div3", "~UDIVMOD3_32"),
                ("mod3", "~UMOD3_32"),
                ("c_num", "~UDIVMOD10_32"),
            ):
                b = fn_body(t, fn)
                ok = (f"JSL {want}" in b) and ("~UDIV32" not in b) and ("~UMOD32" not in b)
                check(f"{fn} uses {want} without ~UDIV32/~UMOD32 ({label})", ok, b.strip()[:200])
            if "--gen=acc" in flags:
                for fn, want in (("pair_var", "~UDIVMOD32"), ("pair_10", "~UDIVMOD10_32")):
                    b = fn_body(t, fn)
                    ok = (f"JSL {want}" in b) and ("~UDIV32" not in b) and ("~UMOD32" not in b)
                    check(f"{fn} fused via {want} ({label})", ok, b.strip()[:200])

    asserts = [(0x14000, 32, 0), (0x14004, 32, 0x12345678)]
    src = build_val_src()
    for opt, label in (("--gen=acc", "acc"), ("--gen=stack", "stack"), ("-O2", "O2")):
        case = {"name": "w4b_divmod32", "lang": "c", "runtime": True,
                "load": 0x2000, "src": src, "asserts": asserts}
        ok, log = vh.run_case(case, opt=opt)
        if ok is None:
            print(log)
            return 77
        check(f"runtime divmod32 ({label})", bool(ok),
              "\n".join(ln for ln in log.splitlines()
                        if re.search(r"MISMATCH|REFUSED|violation|FAULT|error", ln, re.I))[:1500])

    print(f"\n{failures} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
