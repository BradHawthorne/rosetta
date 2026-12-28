#!/usr/bin/env python3
"""Wave 3: Inline 32-bit comparisons (gen_acc.c coverage + gen.c inline compare/fusion)
and targeted 64-bit constant folding, strength reduction, identity elimination,
word-aligned constant shifts, and zero comparisons.

Verifies both assembly shape (zero ~CMP32/~CMPU32 calls, gen_acc retention for
PC_LCA-before-ternary and pointer-vs-array comparisons, zero ~SHL64/~LSHR64/
~ASHR64/~CMP64/~CMPU64 for inlined 64-bit cases) and exact 65816 simulator
execution across -O0, -O2, --gen=acc, and --gen=stack.
"""
import re
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[3] / "tools"))
import value_harness as vh  # noqa: E402

EDGE_VALS = [
    0x00000000,
    0x00000001,
    0x0000FFFF,
    0x00010000,
    0x00010001,
    0x7FFF0000,
    0x7FFFFFFF,
    0x80000000,
    0x8000FFFF,
    0xFFFF0000,
    0xFFFFFFFF,
]


def s32(v):
    v &= 0xFFFFFFFF
    return v - 0x100000000 if (v & 0x80000000) else v


def u32(v):
    return v & 0xFFFFFFFF


def s64(v):
    v &= 0xFFFFFFFFFFFFFFFF
    return v - 0x10000000000000000 if (v & 0x8000000000000000) else v


def u64(v):
    return v & 0xFFFFFFFFFFFFFFFF


def compile_asm(cc, td, name, src, flags):
    cpath = Path(td) / f"{name}.c"
    spath = Path(td) / f"{name}.s"
    cpath.write_text(src)
    r = subprocess.run([cc, *flags, str(cpath), "-o", str(spath)],
                       capture_output=True, text=True)
    if r.returncode != 0:
        return None, r.stderr
    return spath.read_text(), ""


def build_cmp32_asm_src():
    return """static char stage[16];
static int sink;
void n_err(const char *tag, const char *p, long code) { sink = (int)code + tag[0] + p[0]; }

int acc_ternary_lca(int flag, const char *out, long w) {
    if (w < 0) n_err("curl", flag ? out : "stdout", w);
    return w == 0 ? 1 : (w > 50000L ? 2 : 0);
}

int acc_ptr_array_cmp(const char *dst, long fd) {
    char lbuf[8];
    if (dst == stage) return 1;
    if (dst != stage && fd >= 0) return 2;
    if (dst == lbuf) return 3;
    return 0;
}

int cmp_s_eq(long a, long b) { return a == b; }
int cmp_s_ne(long a, long b) { return a != b; }
int cmp_s_lt(long a, long b) { return a < b; }
int cmp_s_le(long a, long b) { return a <= b; }
int cmp_s_gt(long a, long b) { return a > b; }
int cmp_s_ge(long a, long b) { return a >= b; }

int cmp_u_eq(unsigned long a, unsigned long b) { return a == b; }
int cmp_u_ne(unsigned long a, unsigned long b) { return a != b; }
int cmp_u_lt(unsigned long a, unsigned long b) { return a < b; }
int cmp_u_le(unsigned long a, unsigned long b) { return a <= b; }
int cmp_u_gt(unsigned long a, unsigned long b) { return a > b; }
int cmp_u_ge(unsigned long a, unsigned long b) { return a >= b; }

int br_const(long a, unsigned long u) {
    int r = 0;
    if (a == 0L) r += 1;
    if (a != 0L) r += 2;
    if (a < 0L) r += 4;
    if (a >= 0L) r += 8;
    if (a > 50000L) r += 16;
    if (a <= 50000L) r += 32;
    if (u == 0x9C40UL) r += 64;
    if (u < 512UL) r += 128;
    if (u >= 0x10000UL) r += 256;
    return r;
}
"""


def build_q64_asm_src():
    return """unsigned long long q_shl16(unsigned long long x) { return x << 16; }
unsigned long long q_shl32(unsigned long long x) { return x << 32; }
unsigned long long q_shl48(unsigned long long x) { return x << 48; }
unsigned long long q_lshr16(unsigned long long x) { return x >> 16; }
unsigned long long q_lshr32(unsigned long long x) { return x >> 32; }
unsigned long long q_lshr48(unsigned long long x) { return x >> 48; }
long long q_ashr16(long long x) { return x >> 16; }
long long q_ashr32(long long x) { return x >> 32; }
long long q_ashr48(long long x) { return x >> 48; }
unsigned long long q_umul_pow2(unsigned long long x) { return x * 65536ULL; }
unsigned long long q_udiv_pow2(unsigned long long x) { return x / 4294967296ULL; }
unsigned long long q_id(unsigned long long x) {
    return (((x + 0ULL) - 0ULL) | 0ULL) ^ 0ULL;
}
int q_eq0(unsigned long long x) { return x == 0ULL; }
int q_ne0(unsigned long long x) { return x != 0ULL; }
int q_lt0(long long x) { return x < 0LL; }
int q_ge0(long long x) { return x >= 0LL; }
int q_br0(long long x) {
    if (x == 0LL) return 1;
    if (x < 0LL) return 2;
    return 3;
}
"""


def build_cmp32_val_src():
    # Compute expected checksums over all 11x11 = 121 pairs for signed & unsigned
    # in both branch and value-producing contexts, plus constant-RHS and pointer tests.
    exp_s_val = 0
    exp_s_br = 0
    exp_u_val = 0
    exp_u_br = 0
    for i, a in enumerate(EDGE_VALS):
        for j, b in enumerate(EDGE_VALS):
            sa, sb = s32(a), s32(b)
            ua, ub = u32(a), u32(b)
            sv = ((1 if sa == sb else 0)
                  | ((1 if sa != sb else 0) << 1)
                  | ((1 if sa < sb else 0) << 2)
                  | ((1 if sa <= sb else 0) << 3)
                  | ((1 if sa > sb else 0) << 4)
                  | ((1 if sa >= sb else 0) << 5))
            uv = ((1 if ua == ub else 0)
                  | ((1 if ua != ub else 0) << 1)
                  | ((1 if ua < ub else 0) << 2)
                  | ((1 if ua <= ub else 0) << 3)
                  | ((1 if ua > ub else 0) << 4)
                  | ((1 if ua >= ub else 0) << 5))
            w = (i * 13 + j * 7 + 1) & 0xFFFF
            exp_s_val = (exp_s_val + sv * w) & 0xFFFFFFFF
            exp_s_br = (exp_s_br + sv * (w + 3)) & 0xFFFFFFFF
            exp_u_val = (exp_u_val + uv * w) & 0xFFFFFFFF
            exp_u_br = (exp_u_br + uv * (w + 3)) & 0xFFFFFFFF

    exp_const = 0
    for i, a in enumerate(EDGE_VALS):
        sa, ua = s32(a), u32(a)
        m = 0
        if sa == 0: m |= 1
        if sa != 0: m |= 2
        if sa < 0: m |= 4
        if sa >= 0: m |= 8
        if sa > 0: m |= 16
        if sa <= 0: m |= 32
        if sa > 50000: m |= 64
        if sa <= 50000: m |= 128
        if ua == 0x00010000: m |= 256
        if ua < 0x00010000: m |= 512
        if ua >= 0x80000000: m |= 1024
        if ua > 0x0000FFFF: m |= 2048
        exp_const = (exp_const + m * (i + 1)) & 0xFFFFFFFF

    tbl = ", ".join(f"0x{x:08X}UL" for x in EDGE_VALS)
    return f"""unsigned long vals[11] = {{ {tbl} }};
static char g_stage[8];
static char g_other[8];
static int g_tag;

void rec_err(const char *tag, const char *p, long code) {{
    g_tag += (int)tag[0] + (int)p[0] + (code < 0 ? 1 : 0);
}}

int check_acc_patterns(int flag, const char *out, long w) {{
    char lbuf[8];
    const char *p1 = g_stage;
    const char *p2 = g_other;
    const char *p3 = lbuf;
    int r = 0;
    rec_err("wc", flag ? out : "stdin", w);
    if (p1 == g_stage) r |= 1;
    if (p2 == g_stage) r |= 2;
    if (p2 != g_stage) r |= 4;
    if (p3 == lbuf) r |= 8;
    if (p1 == lbuf) r |= 16;
    return r;
}}

int main(void) {{
    unsigned long s_val = 0, s_br = 0, u_val = 0, u_br = 0, c_acc = 0;
    unsigned i, j;
    unsigned long fails = 0;

    for (i = 0; i < 11u; i++) {{
        long sa = (long)vals[i];
        unsigned long ua = vals[i];
        unsigned cm = 0;
        if (sa == 0L) cm |= 1u;
        if (sa != 0L) cm |= 2u;
        if (sa < 0L) cm |= 4u;
        if (sa >= 0L) cm |= 8u;
        if (sa > 0L) cm |= 16u;
        if (sa <= 0L) cm |= 32u;
        if (sa > 50000L) cm |= 64u;
        if (sa <= 50000L) cm |= 128u;
        if (ua == 0x00010000UL) cm |= 256u;
        if (ua < 0x00010000UL) cm |= 512u;
        if (ua >= 0x80000000UL) cm |= 1024u;
        if (ua > 0x0000FFFFUL) cm |= 2048u;
        c_acc += (unsigned long)cm * (unsigned long)(i + 1u);

        for (j = 0; j < 11u; j++) {{
            long sb = (long)vals[j];
            unsigned long ub = vals[j];
            unsigned sv = 0, sbm = 0, uv = 0, ubm = 0;
            unsigned w = i * 13u + j * 7u + 1u;

            sv = (unsigned)(sa == sb)
               | ((unsigned)(sa != sb) << 1)
               | ((unsigned)(sa < sb) << 2)
               | ((unsigned)(sa <= sb) << 3)
               | ((unsigned)(sa > sb) << 4)
               | ((unsigned)(sa >= sb) << 5);
            if (sa == sb) sbm |= 1u;
            if (sa != sb) sbm |= 2u;
            if (sa < sb)  sbm |= 4u;
            if (sa <= sb) sbm |= 8u;
            if (sa > sb)  sbm |= 16u;
            if (sa >= sb) sbm |= 32u;

            uv = (unsigned)(ua == ub)
               | ((unsigned)(ua != ub) << 1)
               | ((unsigned)(ua < ub) << 2)
               | ((unsigned)(ua <= ub) << 3)
               | ((unsigned)(ua > ub) << 4)
               | ((unsigned)(ua >= ub) << 5);
            if (ua == ub) ubm |= 1u;
            if (ua != ub) ubm |= 2u;
            if (ua < ub)  ubm |= 4u;
            if (ua <= ub) ubm |= 8u;
            if (ua > ub)  ubm |= 16u;
            if (ua >= ub) ubm |= 32u;

            s_val += (unsigned long)sv * (unsigned long)w;
            s_br  += (unsigned long)sbm * (unsigned long)(w + 3u);
            u_val += (unsigned long)uv * (unsigned long)w;
            u_br  += (unsigned long)ubm * (unsigned long)(w + 3u);
        }}
    }}

    if (s_val != 0x{exp_s_val:08X}UL) fails |= 1UL;
    if (s_br  != 0x{exp_s_br:08X}UL)  fails |= 2UL;
    if (u_val != 0x{exp_u_val:08X}UL) fails |= 4UL;
    if (u_br  != 0x{exp_u_br:08X}UL)  fails |= 8UL;
    if (c_acc != 0x{exp_const:08X}UL) fails |= 16UL;

    g_tag = 0;
    if (check_acc_patterns(0, "abc", -5L) != 13) fails |= 32UL;
    if (check_acc_patterns(1, "abc", 5L) != 13) fails |= 64UL;
    /* 'w' + 's' + 1 + 'w' + 'a' + 0 = 119+115+1+119+97 = 451 */
    if (g_tag != 451) fails |= 128UL;

    *(unsigned long *)0x014000 = fails;
    *(unsigned long *)0x014004 = 0x12345678UL;
    return 0;
}}
"""


def build_q64_val_src():
    return """unsigned long long qvals[4] = {
    0x0000000000000000ULL,
    0x0123456789ABCDEFULL,
    0x7FFF00018000FFFFULL,
    0x8000123456789ABCULL
};

int main(void) {
    unsigned long fails = 0;

    /* Word-aligned constant shifts */
    if ((qvals[1] << 0)  != 0x0123456789ABCDEFULL) fails |= 1UL;
    if ((qvals[1] << 16) != 0x456789ABCDEF0000ULL) fails |= 2UL;
    if ((qvals[1] << 32) != 0x89ABCDEF00000000ULL) fails |= 4UL;
    if ((qvals[1] << 48) != 0xCDEF000000000000ULL) fails |= 8UL;

    if ((qvals[1] >> 0)  != 0x0123456789ABCDEFULL) fails |= 16UL;
    if ((qvals[1] >> 16) != 0x00000123456789ABULL) fails |= 32UL;
    if ((qvals[1] >> 32) != 0x0000000001234567ULL) fails |= 64UL;
    if ((qvals[1] >> 48) != 0x0000000000000123ULL) fails |= 128UL;

    /* Signed arithmetic right shifts (positive and negative) */
    if (((long long)qvals[2] >> 16) != 0x00007FFF00018000LL) fails |= 256UL;
    if (((long long)qvals[2] >> 32) != 0x000000007FFF0001LL) fails |= 512UL;
    if (((long long)qvals[2] >> 48) != 0x0000000000007FFFLL) fails |= 1024UL;
    if (((long long)qvals[3] >> 16) != (long long)0xFFFF800012345678ULL) fails |= 2048UL;
    if (((long long)qvals[3] >> 32) != (long long)0xFFFFFFFF80001234ULL) fails |= 4096UL;
    if (((long long)qvals[3] >> 48) != (long long)0xFFFFFFFFFFFF8000ULL) fails |= 8192UL;

    /* 64-bit zero comparisons (branch and value) */
    if (!(qvals[0] == 0ULL)) fails |= 16384UL;
    if (qvals[0] != 0ULL)    fails |= 32768UL;
    if (qvals[1] == 0ULL)    fails |= 65536UL;
    if (!(qvals[1] != 0ULL)) fails |= 131072UL;
    if (((long long)qvals[2] < 0LL) != 0)  fails |= 262144UL;
    if (((long long)qvals[2] >= 0LL) != 1) fails |= 524288UL;
    if (((long long)qvals[3] < 0LL) != 1)  fails |= 1048576UL;
    if (((long long)qvals[3] >= 0LL) != 0) fails |= 2097152UL;

    /* 64-bit strength reduction & identity */
    if ((qvals[1] * 65536ULL) != 0x456789ABCDEF0000ULL) fails |= 4194304UL;
    if ((qvals[1] / 4294967296ULL) != 0x0000000001234567ULL) fails |= 8388608UL;
    if ((qvals[1] % 65536ULL) != 0x000000000000CDEFULL) fails |= 16777216UL;
    if ((((qvals[1] + 0ULL) - 0ULL) * 1ULL) != qvals[1]) fails |= 33554432UL;

    /* 64-bit constant folding */
    if ((0x0000000100000002ULL + 0x0000000300000004ULL) != 0x0000000400000006ULL) fails |= 67108864UL;
    if ((0x0123456789ABCDEFULL >> 32) != 0x01234567ULL) fails |= 134217728UL;

    *(unsigned long *)0x014000 = fails;
    *(unsigned long *)0x014004 = 0x12345678UL;
    return 0;
}
"""


def main():
    for flag in ("--cc", "--as", "--ln", "--sim", "--rt"):
        if flag not in sys.argv:
            print("ERROR: required tool/runtime argument missing: " + flag)
            return 2
    cc = vh._explicit("--cc")
    runtime = vh._explicit("--rt")
    vh._runtime_obj = lambda tmp: (runtime, None)
    failures = 0

    def check(label, ok, detail=""):
        nonlocal failures
        if ok:
            print(f"  PASS  {label}")
        else:
            failures += 1
            print(f"  FAIL  {label}: {detail}")

    with tempfile.TemporaryDirectory() as td:
        for flags in ([], ["-O0"], ["-O2"], ["--gen=acc"], ["--gen=stack"], ["-O0", "--gen=stack"]):
            label = " ".join(flags) or "default"
            asm, err = compile_asm(cc, td, "cmp32", build_cmp32_asm_src(), flags)
            check(f"compile cmp32 ({label})", asm is not None, err[:400])
            if asm is not None:
                bad = [s for s in ("~CMP32", "~CMPU32") if f"JSL {s}" in asm]
                check(f"zero ~CMP32/~CMPU32 ({label})", not bad, str(bad))
                if "--gen=stack" not in flags:
                    check(f"gen_acc retains PC_LCA ternary & ptr==arr ({label})",
                          "accumulator generator:" not in asm,
                          "\n".join(l for l in asm.splitlines() if "accumulator generator:" in l)[:300])

        for flags in (["-O0"], ["-O2"], ["--gen=stack"]):
            label = " ".join(flags)
            asm, err = compile_asm(cc, td, "q64", build_q64_asm_src(), flags)
            check(f"compile q64 ({label})", asm is not None, err[:400])
            if asm is not None:
                bad = [s for s in ("~SHL64", "~LSHR64", "~ASHR64", "~CMP64", "~CMPU64")
                       if f"JSL {s}" in asm]
                if "-O2" in flags:
                    bad += [s for s in ("~UMUL64", "~UDIV64", "~ADD64", "~SUB64")
                            if f"JSL {s}" in asm]
                check(f"inlined 64-bit shifts/zero-cmp ({label})", not bad, str(bad))

    asserts = [(0x14000, 32, 0), (0x14004, 32, 0x12345678)]
    cmp_src = build_cmp32_val_src()
    q64_src = build_q64_val_src()
    for opt, label in (("-O0", "-O0"), ("-O2", "-O2"),
                       ("--gen=acc", "--gen=acc"), ("--gen=stack", "--gen=stack")):
        for cname, src in (("cmp32", cmp_src), ("q64", q64_src)):
            case = {"name": f"acc_cmp32_{cname}", "lang": "c",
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
