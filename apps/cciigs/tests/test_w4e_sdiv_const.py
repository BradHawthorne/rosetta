#!/usr/bin/env python3
"""Wave 4e correctness & codegen test: signed 16/32-bit constant div/mod & fusion,
hot GS/NUX constant divisors (5, 60, 100, 400, 3600, 86400), runtime pow2 fast path,
and generalized c_num-style div+mod fusion in both --gen=acc and --gen=stack."""

import os, subprocess, sys, tempfile

CCIIGS = sys.argv[1]
ASMIIGS = sys.argv[2]
LINKIIGS = sys.argv[3]
SIM_RUNNER = sys.argv[4]
RT_OMF = sys.argv[5]

SRC = r'''
typedef unsigned long u32;
typedef long s32;
typedef unsigned int u16;
typedef int s16;

/* Signed 32-bit constant div/mod */
s32 sd32_10(s32 x)   { return x / 10L; }
s32 sm32_10(s32 x)   { return x % 10L; }
s32 sd32_100(s32 x)  { return x / 100L; }
s32 sd32_1000(s32 x) { return x / 1000L; }
s32 sd32_3(s32 x)    { return x / 3L; }
s32 sm32_3(s32 x)    { return x % 3L; }
s32 sd32_8(s32 x)    { return x / 8L; }
s32 sm32_8(s32 x)    { return x % 8L; }
s32 sd32_256(s32 x)  { return x / 256L; }
s32 sm32_256(s32 x)  { return x % 256L; }

/* Signed 16-bit constant div/mod */
s16 sd16_10(s16 x)   { return x / 10; }
s16 sm16_10(s16 x)   { return x % 10; }
s16 sd16_100(s16 x)  { return x / 100; }
s16 sd16_1000(s16 x) { return x / 1000; }
s16 sd16_3(s16 x)    { return x / 3; }
s16 sm16_3(s16 x)    { return x % 3; }
s16 sd16_8(s16 x)    { return x / 8; }
s16 sm16_8(s16 x)    { return x % 8; }

/* Unsigned 32-bit & 16-bit new constant divisors */
u32 ud32_5(u32 x)     { return x / 5UL; }
u32 um32_5(u32 x)     { return x % 5UL; }
u32 ud32_60(u32 x)    { return x / 60UL; }
u32 um32_60(u32 x)    { return x % 60UL; }
u32 um32_100(u32 x)   { return x % 100UL; }
u32 um32_400(u32 x)   { return x % 400UL; }
u32 ud32_3600(u32 x)  { return x / 3600UL; }
u32 ud32_86400(u32 x) { return x / 86400UL; }
u32 ud32_12(u32 x)    { return x / 12UL; }
u32 ud32_24(u32 x)    { return x / 24UL; }
u16 ud16_5(u16 x)     { return x / 5U; }
u16 um16_5(u16 x)     { return x % 5U; }
u16 ud16_60(u16 x)    { return x / 60U; }
u16 um16_60(u16 x)    { return x % 60U; }

/* Runtime power-of-two variable 32-bit div/mod */
u32 ud32_var(u32 x, u32 b) { return x / b; }
u32 um32_var(u32 x, u32 b) { return x % b; }

/* Signed paired div+mod fusion (32-bit & 16-bit) */
s32 sfuse32_10(s32 x) { s32 q = x / 10L; s32 r = x % 10L; return q * 10L + r; }
s32 sfuse32_var(s32 x, s32 y) { s32 q = x / y; s32 r = x % y; return q * y + r; }
s16 sfuse16_10(s16 x) { s16 q = x / 10; s16 r = x % 10; return q * 10 + r; }
s16 sfuse16_var(s16 x, s16 y) { s16 q = x / y; s16 r = x % y; return q * y + r; }

/* Real GS/NUX c_num loop pattern (intervening buffer store + n++) */
static char cbuf[16];
u16 c_num_real(u32 v) {
    u16 n = 0;
    do { cbuf[n] = (char)(48U + (u16)(v % 10UL)); n++; v /= 10UL; } while (v != 0UL);
    return n;
}

int main(void) {
    s32 smin = -2147483647L - 1L;
    s32 smax = 2147483647L;
    s16 wmin = -32767 - 1;

    if (sd32_10(0L) != 0L || sm32_10(0L) != 0L) return 1;
    if (sd32_10(-20L) != -2L || sm32_10(-20L) != 0L) return 2;
    if (sd32_10(-27L) != -2L || sm32_10(-27L) != -7L) return 3;
    if (sd32_10(smin) != -214748364L || sm32_10(smin) != -8L) return 4;
    if (sd32_10(smax) != 214748364L || sm32_10(smax) != 7L) return 5;
    if (sd32_100(-12345L) != -123L || sd32_1000(-123456L) != -123L) return 6;
    if (sd32_3(-10L) != -3L || sm32_3(-10L) != -1L) return 7;
    if (sd32_3(-9L) != -3L || sm32_3(-9L) != 0L) return 8;
    if (sd32_3(smin) != -715827882L || sm32_3(smin) != -2L) return 9;
    if (sd32_8(-9L) != -1L || sm32_8(-9L) != -1L) return 10;
    if (sd32_8(-8L) != -1L || sm32_8(-8L) != 0L) return 11;
    if (sd32_256(-257L) != -1L || sm32_256(-257L) != -1L) return 12;
    if (sd32_256(smin) != -8388608L || sm32_256(smin) != 0L) return 13;

    if (sd16_10(-27) != -2 || sm16_10(-27) != -7) return 14;
    if (sd16_10(-20) != -2 || sm16_10(-20) != 0) return 15;
    if (sd16_10(wmin) != -3276 || sm16_10(wmin) != -8) return 16;
    if (sd16_100(-1234) != -12 || sd16_1000(-12345) != -12) return 17;
    if (sd16_3(-10) != -3 || sm16_3(-10) != -1) return 18;
    if (sd16_3(wmin) != -10922 || sm16_3(wmin) != -2) return 19;
    if (sd16_8(-9) != -1 || sm16_8(-9) != -1) return 20;
    if (sd16_8(-8) != -1 || sm16_8(-8) != 0) return 21;
    if (sd16_8(wmin) != -4096 || sm16_8(wmin) != 0) return 22;

    if (ud32_5(0xFFFFFFFFUL) != 858993459UL || um32_5(0xFFFFFFFFUL) != 0UL) return 23;
    if (ud32_5(123456789UL) != 24691357UL || um32_5(123456789UL) != 4UL) return 24;
    if (ud32_60(0xFFFFFFFFUL) != 71582788UL || um32_60(0xFFFFFFFFUL) != 15UL) return 25;
    if (ud32_60(3661UL) != 61UL || um32_60(3661UL) != 1UL) return 26;
    if (um32_100(0xFFFFFFFFUL) != 95UL || um32_100(12345UL) != 45UL) return 27;
    if (um32_400(2026UL) != 26UL || um32_400(2000UL) != 0UL || um32_400(0xFFFFFFFFUL) != 95UL) return 28;
    if (ud32_3600(86400UL) != 24UL || ud32_3600(0xFFFFFFFFUL) != 1193046UL) return 29;
    if (ud32_86400(1728000UL) != 20UL || ud32_86400(0xFFFFFFFFUL) != 49710UL) return 30;
    if (ud32_12(1234567UL) != 102880UL || ud32_24(1234567UL) != 51440UL) return 31;
    if (ud16_5(65535U) != 13107U || um16_5(65534U) != 4U) return 32;
    if (ud16_60(65535U) != 1092U || um16_60(65535U) != 15U) return 33;

    if (ud32_var(0x12345678UL, 512UL) != 0x00091A2BUL) return 34;
    if (um32_var(0x12345678UL, 512UL) != 0x78UL) return 35;
    if (ud32_var(0x12345678UL, 4096UL) != 0x00012345UL) return 36;
    if (um32_var(0x12345678UL, 4096UL) != 0x678UL) return 37;
    if (ud32_var(0x12345678UL, 1UL) != 0x12345678UL) return 38;
    if (ud32_var(0x12345678UL, 16UL) != 0x01234567UL) return 39;
    if (ud32_var(0x12345678UL, 256UL) != 0x00123456UL) return 40;

    if (sfuse32_10(-123456L) != -123456L || sfuse32_10(smin) != smin) return 41;
    if (sfuse32_var(-123456L, 13L) != -123456L || sfuse32_var(123456L, -13L) != 123456L) return 42;
    if (sfuse16_10(-12345) != -12345 || sfuse16_10(wmin) != wmin) return 43;
    if (sfuse16_var(-12345, 13) != -12345 || sfuse16_var(12345, -13) != 12345) return 44;

    if (c_num_real(123456789UL) != 9U) return 45;
    if (cbuf[0] != 57 || cbuf[8] != 49) return 46;
    return 0;
}
'''

def run_one(gen):
    with tempfile.TemporaryDirectory() as td:
        c_p = os.path.join(td, "t.c")
        s_p = os.path.join(td, "t.s")
        o_p = os.path.join(td, "t.omf")
        b_s = os.path.join(td, "b.s")
        b_o = os.path.join(td, "b.omf")
        ex = os.path.join(td, "t.exe")
        open(c_p, "w").write(SRC)
        open(b_s, "w").write("BOOT    START\n        CLC\n        XCE\n        REP #$30\n        PHK\n        PLB\n        JSL main\n        STA >$030000\n        STP\n        ENDP\n")
        subprocess.run([CCIIGS, "-O2", f"--gen={gen}", "-S", c_p, "-o", s_p], check=True)
        asm = open(s_p).read()
        if gen == "acc":
            cnum_sec = asm.split("c_num_real PROC")[1].split("ENDP")[0]
            if "~UMOD10_32" in cnum_sec or cnum_sec.count("~UDIVMOD10_32") != 1:
                print(f"FAIL: c_num_real did not fuse to 1 ~UDIVMOD10_32 in --gen=acc:\n{cnum_sec}")
                return 1
        subprocess.run([ASMIIGS, b_s, "-o", b_o], check=True)
        subprocess.run([ASMIIGS, s_p, "-o", o_p], check=True)
        subprocess.run([LINKIIGS, b_o, o_p, RT_OMF, "-o", ex], check=True)
        res = subprocess.run([SIM_RUNNER, "--check-sp", ex, "010000", "030000:16=0000"],
                             capture_output=True, text=True)
        if res.returncode != 0:
            print(f"FAIL ({gen}): sim_runner rc={res.returncode}\n{res.stdout}\n{res.stderr}")
            return 1
        print(f"PASS: cciigs_w4e_sdiv_const (--gen={gen})")
        return 0

if __name__ == "__main__":
    sys.exit(run_one("acc") or run_one("stack"))
