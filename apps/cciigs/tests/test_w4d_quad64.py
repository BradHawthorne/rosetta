#!/usr/bin/env python3
"""Wave 4d correctness and codegen test: 64-bit shifts, bitwise, small add/sub,
compare-to-zero, and constant unsigned divide/mod (10, 100, 512, 1000, 4096, 65535)."""

import os, subprocess, sys, tempfile

CCIIGS = os.environ.get("CCIIGS", sys.argv[1] if len(sys.argv) > 1 else "cciigs")
ASMIIGS = os.environ.get("ASMIIGS", sys.argv[2] if len(sys.argv) > 2 else "asmiigs")
LINKIIGS = os.environ.get("LINKIIGS", sys.argv[3] if len(sys.argv) > 3 else "linkiigs")
SIM_RUNNER = os.environ.get("SIM_RUNNER", sys.argv[4] if len(sys.argv) > 4 else "sim_runner")
CRT0 = os.environ.get("CRT0", sys.argv[5] if len(sys.argv) > 5 else "crt0.omf")
RT_OMF = os.environ.get("RT_OMF", sys.argv[6] if len(sys.argv) > 6 else "rt.omf")

SRC = r'''
typedef unsigned long long u64;
typedef long long s64;

u64 q_shl1(u64 x)  { return x << 1; }
u64 q_shl7(u64 x)  { return x << 7; }
u64 q_shl8(u64 x)  { return x << 8; }
u64 q_shl9(u64 x)  { return x << 9; }
u64 q_shl12(u64 x) { return x << 12; }
u64 q_shl24(u64 x) { return x << 24; }
u64 q_shl33(u64 x) { return x << 33; }
u64 q_shl56(u64 x) { return x << 56; }
u64 q_shl63(u64 x) { return x << 63; }

u64 q_shr1(u64 x)  { return x >> 1; }
u64 q_shr7(u64 x)  { return x >> 7; }
u64 q_shr8(u64 x)  { return x >> 8; }
u64 q_shr9(u64 x)  { return x >> 9; }
u64 q_shr12(u64 x) { return x >> 12; }
u64 q_shr24(u64 x) { return x >> 24; }
u64 q_shr33(u64 x) { return x >> 33; }
u64 q_shr56(u64 x) { return x >> 56; }
u64 q_shr63(u64 x) { return x >> 63; }

s64 q_sar1(s64 x)  { return x >> 1; }
s64 q_sar8(s64 x)  { return x >> 8; }
s64 q_sar9(s64 x)  { return x >> 9; }
s64 q_sar12(s64 x) { return x >> 12; }
s64 q_sar24(s64 x) { return x >> 24; }
s64 q_sar33(s64 x) { return x >> 33; }
s64 q_sar56(s64 x) { return x >> 56; }
s64 q_sar63(s64 x) { return x >> 63; }

u64 q_div512(u64 x)  { return x / 512ULL; }
u64 q_mod512(u64 x)  { return x % 512ULL; }
u64 q_div4096(u64 x) { return x / 4096ULL; }
u64 q_mod4096(u64 x) { return x % 4096ULL; }
u64 q_div10(u64 x)   { return x / 10ULL; }
u64 q_mod10(u64 x)   { return x % 10ULL; }
u64 q_div100(u64 x)  { return x / 100ULL; }
u64 q_div1000(u64 x) { return x / 1000ULL; }
u64 q_mod1000(u64 x) { return x % 1000ULL; }
u64 q_div65535(u64 x){ return x / 65535ULL; }
u64 q_mod65535(u64 x){ return x % 65535ULL; }
u64 q_divbig(u64 x)  { return x / 0x100000001ULL; }
u64 q_modbig(u64 x)  { return x % 0x100000001ULL; }

u64 q_and(u64 x) { return x & 0x00FF0000FFFF01FFULL; }
u64 q_or(u64 x)  { return x | 0x0000FFFF00000001ULL; }
u64 q_xor(u64 x) { return x ^ 0xFFFF000000FF0001ULL; }

u64 q_add1(u64 x)   { return x + 1ULL; }
u64 q_add512(u64 x) { return x + 512ULL; }
u64 q_sub1(u64 x)   { return x - 1ULL; }
u64 q_sub4096(u64 x){ return x - 4096ULL; }

int q_ueq0(u64 x) { return x == 0ULL; }
int q_une0(u64 x) { return x != 0ULL; }
int q_ugt0(u64 x) { return x > 0ULL; }
int q_ule0(u64 x) { return x <= 0ULL; }
int q_ult0(u64 x) { return x < 0ULL; }
int q_uge0(u64 x) { return x >= 0ULL; }
int q_slt0(s64 x) { return x < 0LL; }
int q_sge0(s64 x) { return x >= 0LL; }
int q_sgt0(s64 x) { return x > 0LL; }
int q_sle0(s64 x) { return x <= 0LL; }
int q_sgt0_br(s64 x) { if (x > 0LL) return 7; return 3; }
int q_sle0_br(s64 x) { if (x <= 0LL) return 9; return 4; }

int main(void) {
    u64 a = 0x0123456789ABCDEFULL;
    u64 b = 0xFEDCBA9876543210ULL;
    u64 m = 0xFFFFFFFFFFFFFFFFULL;
    s64 neg = (s64)0x8000000000000000ULL;
    s64 neg1 = -1LL;
    s64 pos = 0x0000000100000000LL;

    if (q_shl1(a)  != 0x02468ACF13579BDEULL) return 1;
    if (q_shl7(a)  != 0x91A2B3C4D5E6F780ULL) return 2;
    if (q_shl8(a)  != 0x23456789ABCDEF00ULL) return 3;
    if (q_shl9(a)  != 0x468ACF13579BDE00ULL) return 4;
    if (q_shl12(a) != 0x3456789ABCDEF000ULL) return 5;
    if (q_shl24(a) != 0x6789ABCDEF000000ULL) return 6;
    if (q_shl33(a) != 0x13579BDE00000000ULL) return 7;
    if (q_shl56(a) != 0xEF00000000000000ULL) return 8;
    if (q_shl63(a) != 0x8000000000000000ULL) return 9;

    if (q_shr1(b)  != 0x7F6E5D4C3B2A1908ULL) return 10;
    if (q_shr7(b)  != 0x01FDB97530ECA864ULL) return 11;
    if (q_shr8(b)  != 0x00FEDCBA98765432ULL) return 12;
    if (q_shr9(b)  != 0x007F6E5D4C3B2A19ULL) return 13;
    if (q_shr12(b) != 0x000FEDCBA9876543ULL) return 14;
    if (q_shr24(b) != 0x000000FEDCBA9876ULL) return 15;
    if (q_shr33(b) != 0x000000007F6E5D4CULL) return 16;
    if (q_shr56(b) != 0x00000000000000FEULL) return 17;
    if (q_shr63(b) != 0x0000000000000001ULL) return 18;

    if (q_sar1(neg)  != (s64)0xC000000000000000ULL) return 20;
    if (q_sar8(neg)  != (s64)0xFF80000000000000ULL) return 21;
    if (q_sar9(neg)  != (s64)0xFFC0000000000000ULL) return 22;
    if (q_sar12(neg) != (s64)0xFFF8000000000000ULL) return 23;
    if (q_sar24((s64)b) != (s64)0xFFFFFFFEDCBA9876ULL) return 24;
    if (q_sar33((s64)b) != (s64)0xFFFFFFFFFF6E5D4CULL) return 25;
    if (q_sar56((s64)b) != (s64)0xFFFFFFFFFFFFFFFEULL) return 26;
    if (q_sar63(neg) != -1LL) return 27;
    if (q_sar63(pos) != 0LL) return 28;
    if (q_sar9((s64)a) != (s64)0x000091A2B3C4D5E6ULL) return 29;

    if (q_div512(a)  != (a >> 9)) return 30;
    if (q_mod512(a)  != 0x1EFULL) return 31;
    if (q_div4096(a) != (a >> 12)) return 32;
    if (q_mod4096(a) != 0xDEFULL) return 33;
    if (q_div10(0ULL) != 0ULL) return 34;
    if (q_mod10(0ULL) != 0ULL) return 35;
    if (q_div10(123456789ULL) != 12345678ULL) return 36;
    if (q_mod10(123456789ULL) != 9ULL) return 37;
    if (q_div10(m) != 1844674407370955161ULL) return 38;
    if (q_mod10(m) != 5ULL) return 39;
    if (q_div100(m) != 184467440737095516ULL) return 40;
    if (q_div1000(m) != 18446744073709551ULL) return 41;
    if (q_mod1000(m) != 615ULL) return 42;
    if (q_div65535(m) != 0x0001000100010001ULL) return 43;
    if (q_mod65535(m) != 0ULL) return 44;
    if (q_div65535(a) != 0x00000123468AD036ULL) return 45;
    if (q_mod65535(a) != 0x9E25ULL) return 46;
    if (q_divbig(m) != 0xFFFFFFFFULL) return 47;
    if (q_modbig(m) != 0ULL) return 48;

    if (q_and(a) != 0x0023000089AB01EFULL) return 50;
    if (q_or(a)  != 0x0123FFFF89ABCDEFULL) return 51;
    if (q_xor(a) != 0xFEDC45678954CDEEULL) return 52;

    if (q_add1(0x0000FFFFFFFFFFFFULL) != 0x0001000000000000ULL) return 53;
    if (q_add1(m) != 0ULL) return 54;
    if (q_add512(0x00000000FFFFFE00ULL) != 0x0000000100000000ULL) return 55;
    if (q_sub1(0x0001000000000000ULL) != 0x0000FFFFFFFFFFFFULL) return 56;
    if (q_sub1(0ULL) != m) return 57;
    if (q_sub4096(0x0000000100000000ULL) != 0x00000000FFFFF000ULL) return 58;

    if (q_ueq0(0ULL) != 1 || q_ueq0(pos) != 0) return 60;
    if (q_une0(0ULL) != 0 || q_une0(pos) != 1) return 61;
    if (q_ugt0(0ULL) != 0 || q_ugt0(pos) != 1 || q_ugt0(m) != 1) return 62;
    if (q_ule0(0ULL) != 1 || q_ule0(pos) != 0 || q_ule0(m) != 0) return 63;
    if (q_ult0(0ULL) != 0 || q_ult0(m) != 0) return 64;
    if (q_uge0(0ULL) != 1 || q_uge0(m) != 1) return 65;
    if (q_slt0(neg) != 1 || q_slt0(neg1) != 1 || q_slt0(0LL) != 0 || q_slt0(pos) != 0) return 66;
    if (q_sge0(neg) != 0 || q_sge0(neg1) != 0 || q_sge0(0LL) != 1 || q_sge0(pos) != 1) return 67;
    if (q_sgt0(neg) != 0 || q_sgt0(neg1) != 0 || q_sgt0(0LL) != 0 || q_sgt0(pos) != 1) return 68;
    if (q_sle0(neg) != 1 || q_sle0(neg1) != 1 || q_sle0(0LL) != 1 || q_sle0(pos) != 0) return 69;
    if (q_sgt0_br(neg) != 3 || q_sgt0_br(0LL) != 3 || q_sgt0_br(pos) != 7) return 70;
    if (q_sle0_br(neg) != 9 || q_sle0_br(0LL) != 9 || q_sle0_br(pos) != 4) return 71;

    return 0;
}
'''

def run():
    with tempfile.TemporaryDirectory() as td:
        c_path = os.path.join(td, "t.c")
        s_path = os.path.join(td, "t.s")
        o_path = os.path.join(td, "t.omf")
        exe_path = os.path.join(td, "t.exe")
        with open(c_path, "w") as f:
            f.write(SRC)
        subprocess.run([CCIIGS, "-O2", "-S", c_path, "-o", s_path], check=True)
        asm = open(s_path).read()
        helpers_asm = asm.split("main")[0]
        for forbidden in ("~SHL64", "~LSHR64", "~ASHR64", "~AND64", "~OR64", "~XOR64",
                          "~ADD64", "~SUB64", "~CMP64", "~CMPU64"):
            if forbidden in helpers_asm:
                print(f"FAIL: unexpected {forbidden} call in Wave 4d asm")
                return 1
        if "~UDIVMOD10_64" not in asm or "~UMOD10_64" not in asm:
            print("FAIL: expected ~UDIVMOD10_64 and ~UMOD10_64 calls")
            return 1
        boot_s = os.path.join(td, "boot.s")
        boot_o = os.path.join(td, "boot.omf")
        with open(boot_s, "w") as f:
            f.write("BOOT    START\n        CLC\n        XCE\n        REP #$30\n        JSL main\n        STA >$030000\n        STP\n        ENDP\n")
        subprocess.run([ASMIIGS, boot_s, "-o", boot_o], check=True)
        subprocess.run([ASMIIGS, s_path, "-o", o_path], check=True)
        subprocess.run([LINKIIGS, boot_o, o_path, RT_OMF, "-o", exe_path], check=True)
        res = subprocess.run([SIM_RUNNER, "--check-sp", "--check-below-sp", exe_path, "010000", "030000:16=0000"],
                             capture_output=True, text=True)
        if res.returncode != 0:
            print(f"FAIL: sim_runner rc={res.returncode}\n{res.stdout}\n{res.stderr}")
            return 1
        print("PASS: cciigs_w4d_quad64 (all 64-bit shifts, div/mod, bitwise, add/sub, cmp0 exact + SP/below-SP clean)")
        return 0

if __name__ == "__main__":
    sys.exit(run())
