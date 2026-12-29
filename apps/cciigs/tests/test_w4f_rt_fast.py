#!/usr/bin/env python3
"""Wave 4f: behavioral tests for fast-path runtime helpers in rt_core1.s.

Covers ~UMUL16X16, ~MUL16X16, ~MUL16, ~UMUL16, ~SHL32/~LSHR32/~ASHR32,
~SHL64/~LSHR64/~ASHR64, ~MUL64/~UMUL64, and ~DIV64/~MOD64.
"""
import os, subprocess, sys, tempfile

C_SRC = r"""
typedef unsigned short u16;
typedef short s16;
typedef unsigned long u32;
typedef long s32;
typedef unsigned long long u64;
typedef long long s64;

static u32 umul16x16_v(u16 a, u16 b) { return (u32)a * (u32)b; }
static s32 smul16x16_v(s16 a, s16 b) { return (s32)a * (s32)b; }
static u16 umul16_v(u16 a, u16 b) { return (u16)(a * b); }
static u32 shl32_v(u32 a, int c) { return a << c; }
static u32 lshr32_v(u32 a, int c) { return a >> c; }
static s32 ashr32_v(s32 a, int c) { return a >> c; }
static u64 shl64_v(u64 a, int c) { return a << c; }
static u64 lshr64_v(u64 a, int c) { return a >> c; }
static s64 ashr64_v(s64 a, int c) { return a >> c; }
static u64 umul64_v(u64 a, u64 b) { return a * b; }
static s64 smul64_v(s64 a, s64 b) { return a * b; }
static s64 sdiv64_v(s64 a, s64 b) { return a / b; }
static s64 smod64_v(s64 a, s64 b) { return a % b; }

static volatile int fail = 0;
static void chk32(u32 got, u32 exp, int code) { if (got != exp && !fail) fail = code; }
static void chk64(u64 got, u64 exp, int code) { if (got != exp && !fail) fail = code; }

int main(void) {
    /* 1. ~UMUL16X16: b<256, a<256<=b (swap), and full 16x16 */
    chk32(umul16x16_v(12345u, 194u), 2394930UL, 1);
    chk32(umul16x16_v(0xFFFFu, 0x00FFu), 0x00FEFF01UL, 2);
    chk32(umul16x16_v(37u, 1043u), 38591UL, 3);
    chk32(umul16x16_v(255u, 624u), 159120UL, 4);
    chk32(umul16x16_v(0u, 1043u), 0UL, 5);
    chk32(umul16x16_v(1043u, 0u), 0UL, 6);
    chk32(umul16x16_v(1043u, 624u), 650832UL, 7);
    chk32(umul16x16_v(0xFFFFu, 0xFFFFu), 0xFFFE0001UL, 8);

    /* 2. ~MUL16X16: non-neg b<256, non-neg a<256<=b, and signed negatives */
    chk32((u32)smul16x16_v(1234, 93), (u32)114762L, 10);
    chk32((u32)smul16x16_v(42, 1043), (u32)43806L, 11);
    chk32((u32)smul16x16_v(-1234, 93), (u32)(-114762L), 12);
    chk32((u32)smul16x16_v(42, -1043), (u32)(-43806L), 13);
    chk32((u32)smul16x16_v(-300, -400), (u32)120000L, 14);
    chk32((u32)smul16x16_v(-32768, -32768), 0x40000000UL, 15);
    chk32((u32)smul16x16_v(-32768, 32767), (u32)(-1073709056L), 16);

    /* 3. ~UMUL16: b<256, a<256<=b, full */
    chk32(umul16_v(700u, 39u), 27300u, 20);
    chk32(umul16_v(19u, 1043u), 19817u, 21);
    chk32(umul16_v(300u, 300u), (u16)(90000UL & 0xFFFFu), 22);

    /* 4. 32-bit shifts across 0, 1, 7, 8, 9, 15, 16, 17, 24, 25, 31, 32 */
    {
        static const int sc[] = {0, 1, 7, 8, 9, 15, 16, 17, 24, 25, 31, 32};
        u32 ux = 0x12345678UL;
        s32 sx = -0x12345678L;
        int i;
        for (i = 0; i < 12; i++) {
            int c = sc[i];
            int m = c & 31;
            u32 eshl = m ? (ux << m) : ux;
            u32 elshr = m ? (ux >> m) : ux;
            s32 eashr = m ? (sx >> m) : sx;
            chk32(shl32_v(ux, c), eshl, 30 + i);
            chk32(lshr32_v(ux, c), elshr, 50 + i);
            chk32((u32)ashr32_v(sx, c), (u32)eashr, 70 + i);
        }
    }

    /* 5. 64-bit shifts across 0, 7, 8, 15, 16, 24, 32, 41, 48, 56, 63, 64 */
    {
        static const int sc64[] = {0, 7, 8, 15, 16, 24, 32, 41, 48, 56, 63, 64};
        u64 uq = 0x0123456789ABCDEFULL;
        s64 sq = -0x0123456789ABCDEFLL;
        int i;
        for (i = 0; i < 12; i++) {
            int c = sc64[i];
            int m = c & 63;
            u64 eshl = m ? (uq << m) : uq;
            u64 elshr = m ? (uq >> m) : uq;
            s64 eashr = m ? (sq >> m) : sq;
            chk64(shl64_v(uq, c), eshl, 90 + i);
            chk64(lshr64_v(uq, c), elshr, 110 + i);
            chk64((u64)ashr64_v(sq, c), (u64)eashr, 130 + i);
        }
    }

    /* 6. ~UMUL64 / ~MUL64: 64x16 (both orders) and 64x64 */
    chk64(umul64_v(0x0000123456789ABCULL, 1000ULL), 0x00471C71C71C6E60ULL, 150);
    chk64(umul64_v(1000ULL, 0x0000123456789ABCULL), 0x00471C71C71C6E60ULL, 151);
    chk64(umul64_v(0x0001000200030004ULL, 0x0000000100000002ULL), 0x0005000800060008ULL, 152);
    chk64((u64)smul64_v(-1000000000LL, 1234LL), (u64)(-1234000000000LL), 153);
    chk64((u64)smul64_v(1234LL, -1000000000LL), (u64)(-1234000000000LL), 154);

    /* 7. ~DIV64 / ~MOD64: signed 64/16 fast path + 64/64 fallback */
    chk64((u64)sdiv64_v(123456789012345LL, 1000LL), (u64)123456789012LL, 160);
    chk64((u64)smod64_v(123456789012345LL, 1000LL), (u64)345LL, 161);
    chk64((u64)sdiv64_v(-123456789012345LL, 1000LL), (u64)(-123456789012LL), 162);
    chk64((u64)smod64_v(-123456789012345LL, 1000LL), (u64)(-345LL), 163);
    chk64((u64)sdiv64_v(123456789012345LL, -1000LL), (u64)(-123456789012LL), 164);
    chk64((u64)smod64_v(123456789012345LL, -1000LL), (u64)345LL, 165);
    chk64((u64)sdiv64_v(-123456789012345LL, -1000LL), (u64)123456789012LL, 166);
    chk64((u64)smod64_v(-123456789012345LL, -1000LL), (u64)(-345LL), 167);
    chk64((u64)sdiv64_v(-900000000000000LL, 1000000000LL), (u64)(-900000LL), 168);
    chk64((u64)smod64_v(-900000000123456LL, 1000000000LL), (u64)(-123456LL), 169);

    return fail;
}
"""

BOOT_ASM = """BOOT    START
        CLC
        XCE
        REP #$30
        PHK
        PLB
        JSL main
        STA >$030000
        STP
        ENDP
"""

def run_one(gen):
    cciigs, asmiigs, linkiigs, sim_runner, rt_omf = sys.argv[1:6]
    with tempfile.TemporaryDirectory() as td:
        c_p = os.path.join(td, "t.c")
        s_p = os.path.join(td, "t.s")
        o_p = os.path.join(td, "t.omf")
        b_s = os.path.join(td, "b.s")
        b_o = os.path.join(td, "b.omf")
        ex = os.path.join(td, "t.exe")
        open(c_p, "w").write(C_SRC)
        open(b_s, "w").write(BOOT_ASM)
        subprocess.run([cciigs, "-O2", f"--gen={gen}", "-S", c_p, "-o", s_p], check=True)
        subprocess.run([asmiigs, b_s, "-o", b_o], check=True)
        subprocess.run([asmiigs, s_p, "-o", o_p], check=True)
        subprocess.run([linkiigs, b_o, o_p, rt_omf, "-o", ex], check=True)
        res = subprocess.run([sim_runner, "--check-sp", ex, "010000", "030000:16=0000"],
                             capture_output=True, text=True)
        if res.returncode != 0:
            print(f"FAIL ({gen}): sim_runner rc={res.returncode} {res.stdout} {res.stderr}", file=sys.stderr)
            return 1
        print(f"PASS: cciigs_w4f_rt_fast (--gen={gen}) {res.stdout.strip()}")
        return 0

if __name__ == "__main__":
    sys.exit(run_one("acc") or run_one("stack"))
