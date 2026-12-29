#!/usr/bin/env python3
"""(uint8_t)(v >> 8k) on the stack generator must leave a word-sized slot.

Wave 4g selected the byte in place inside the 32-bit stack slot and skipped
the conversion to byte.  That conversion also dropped the high word, so the
slot stayed four bytes wide.  Later arguments were displaced and a function
returned to the wrong address.  GS/NUX hit this in gs_mli_call.
"""
import os, subprocess, sys, tempfile

C_SRC = r"""
typedef unsigned char u8;
typedef unsigned long u32;

static u8 byte1(u32 v) { return (u8)(v >> 8); }
static u8 byte2(u32 v) { return (u8)(v >> 16); }
static u8 byte3(u32 v) { return (u8)(v >> 24); }
static signed char sbyte1(u32 v) { return (signed char)(v >> 8); }

/* Explicit masks follow a separate path from the casts above. */
static unsigned short masked_byte2(u32 v) { return (v >> 16) & 255; }
static u32 alternate_bytes(u32 v) { return (v >> 8) & 0x00FF00FFUL; }
static u32 mixed_mask(u32 v) { return (v >> 8) & 0x00FF000FUL; }

static volatile u8 sink;

/* The extracted byte is an argument, so a slot that is still 32 bits wide
 * shifts the following arguments and unbalances the caller. */
static u8 mix(u8 a, u8 b, u8 c) { return (u8)(a + (u8)(b << 1) + (u8)(c << 2)); }

int main(void) {
    u32 v = 0x89ABCDEFUL;
    u8 r;
    if (byte1(v) != 0xCD) return 1;
    if (byte2(v) != 0xAB) return 2;
    if (byte3(v) != 0x89) return 3;
    if (sbyte1(v) != (signed char)0xCD) return 4;
    r = mix(0x11, byte1(v), 0x22);
    if (r != (u8)(0x11 + (u8)(0xCD << 1) + (u8)(0x22 << 2))) return 5;
    sink = byte1(0x00001200UL);
    if (sink != 0x12) return 6;
    if (masked_byte2(v) != 0x00AB) return 7;
    if (alternate_bytes(v) != 0x008900CDUL) return 8;
    if (mixed_mask(v) != 0x0089000DUL) return 9;
    return 0;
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
        flags = [] if gen == "default" else ["--gen=" + gen]
        c = subprocess.run([cciigs, "-O2", *flags, "-S", c_p, "-o", s_p],
                           capture_output=True, text=True)
        if c.returncode != 0:
            print("FAIL compile", gen, c.stderr)
            return 1
        subprocess.run([asmiigs, b_s, "-o", b_o], check=True)
        a = subprocess.run([asmiigs, s_p, "-o", o_p], capture_output=True, text=True)
        if a.returncode != 0:
            print("FAIL asm", gen, a.stdout, a.stderr)
            return 1
        l = subprocess.run([linkiigs, b_o, o_p, rt_omf, "-o", ex], capture_output=True, text=True)
        if l.returncode != 0:
            print("FAIL link", gen, l.stdout, l.stderr)
            return 1
        res = subprocess.run([sim_runner, "--check-sp", ex, "010000", "030000:16=0000"],
                             capture_output=True, text=True)
        if res.returncode != 0:
            print("FAIL (%s): rc=%d\n%s%s" % (gen, res.returncode, res.stdout, res.stderr))
            return 1
        print("PASS: byte extraction stack slot (%s)" % gen)
        return 0

if __name__ == "__main__":
    sys.exit(run_one("stack") or run_one("acc") or run_one("default"))
