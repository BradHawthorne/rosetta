#!/usr/bin/env python3
"""Linux-shaped C, run to its values: the GSnux regression list.

Each case is a minimal reproducer from GSnux's differential runs (Linux 7.3
kernel C compiled by cciigs and checked against host GCC).  A case stores its
results to bank 2 and stops; sim_runner checks the values, at -O0 and -O2.
Every case guards a specific fix; the comment above it names the defect.
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import test_builtin_values as values  # noqa: E402

HDR = "typedef unsigned long u32; static volatile u32 *o;\n"

# Linux-shaped C is GNU C: every case compiles in GNU mode (--std=gnu11), as
# GSnux does.  The ISO/ORCA-mode behaviour of the GNU items is locked in by
# test_gnu_mode_values.py.
GNU = ["--std=gnu11"]

# Enter main the way crt0 does (stdlib/runtime/crt0.s, ledger RT-04): DBR = the
# program bank, so a program loaded outside bank 0 reaches its near globals.
# At the harness's usual load address ($2000) this sets DBR=0, as before.
values.vh.WRAPPER = ("        LONGA ON\n        LONGI ON\n"
                     "start   START\n        IMPORT main\n        PHK\n        PLB\n"
                     "        JSL main\n        STP\n        END\n")


def gcase(name, src, asserts, load=0x2000, allow_writes=()):
    # allow_writes: bytes a case stores beyond its asserted results, declared
    # for value_harness's write footprint (ledger LOOPX-03)
    return {"name": name, "lang": "c", "runtime": True, "load": load, "cflags": GNU,
            "src": HDR + src, "asserts": asserts, "allow_writes": list(allow_writes)}


values.CASES = [
    # (void)-cast expression statements left their operand on the stack, so a
    # function containing `(void)x;` (Linux's own is_aligned() in sort) returned
    # through a corrupted frame.
    gcase("void_cast_stmt_param",
          "static u32 f(u32 x) { (void)x; return x + 1; }\n"
          "void main(void) { o = (volatile u32 *)0x20000L; o[0] = f(1); o[1] = f(2); o[2] = 0xC0DE; }",
          [(0x20000, 32, 2), (0x20004, 32, 3), (0x20008, 32, 0xC0DE)]),
    gcase("void_cast_stmt_call",
          "static u32 n; static u32 g(void) { n++; return 5; }\n"
          "static u32 f(u32 x) { (void)g(); return x + n; }\n"
          "void main(void) { o = (volatile u32 *)0x20000L; o[0] = f(1); o[1] = f(2); o[2] = 0xC0DE; }",
          [(0x20000, 32, 2), (0x20004, 32, 4), (0x20008, 32, 0xC0DE)]),
    gcase("void_cast_stmt_expr",
          "static u32 f(u32 x) { (void)(x * 3); return x + 1; }\n"
          "void main(void) { o = (volatile u32 *)0x20000L; o[0] = f(1); o[1] = f(2); o[2] = 0xC0DE; }",
          [(0x20000, 32, 2), (0x20004, 32, 3), (0x20008, 32, 0xC0DE)]),
    gcase("void_cast_callbacks",
          "struct n { u32 a; };\n"
          "static void cbv(struct n *x, struct n *y) { (void)x; (void)y; }\n"
          "static int cbi(struct n *x, struct n *y) { (void)x; (void)y; return 7; }\n"
          "static void callv(struct n *p, void (*f)(struct n *, struct n *)) { f(p, p); }\n"
          "static int calli(struct n *p, int (*f)(struct n *, struct n *)) { return f(p, p); }\n"
          "void main(void) { struct n z; o = (volatile u32 *)0x20000L; o[0] = calli(&z, cbi); o[1] = 0x11;"
          " callv(&z, cbv); o[2] = 0x22; o[3] = 0xC0DE; }",
          [(0x20000, 32, 7), (0x20004, 32, 0x11), (0x20008, 32, 0x22), (0x2000C, 32, 0xC0DE)]),
    # The comma operator's type is its right operand's (ISO C 6.5.17), but
    # cc_typeof_expr had no comma case and defaulted to int: a 32-bit right
    # operand was pushed as two words and consumed as one.
    gcase("comma_u32_init",
          "static u32 f(u32 x) { u32 y = (x, x + 2); return y; }\n"
          "void main(void) { o = (volatile u32 *)0x20000L; o[0] = f(1); o[1] = f(5); o[2] = 0xC0DE; }",
          [(0x20000, 32, 3), (0x20004, 32, 7), (0x20008, 32, 0xC0DE)]),
    gcase("comma_u32_return",
          "static u32 f(u32 x) { return (x, x + 2); }\n"
          "void main(void) { o = (volatile u32 *)0x20000L; o[0] = f(1); o[1] = f(5); o[2] = 0xC0DE; }",
          [(0x20000, 32, 3), (0x20004, 32, 7), (0x20008, 32, 0xC0DE)]),
    gcase("comma_void_left_u32",
          "static u32 f(u32 x) { u32 y; y = ((void)x, x + 2); return y; }\n"
          "void main(void) { o = (volatile u32 *)0x20000L; o[0] = f(1); o[1] = f(5); o[2] = 0xC0DE; }",
          [(0x20000, 32, 3), (0x20004, 32, 7), (0x20008, 32, 0xC0DE)]),
    gcase("comma_char_right_widened",
          "static u32 f(u32 x) { char c = 9; u32 y = (x, c); return y + x; }\n"
          "void main(void) { o = (volatile u32 *)0x20000L; o[0] = f(1); o[1] = f(0x10000L); o[2] = 0xC0DE; }",
          [(0x20000, 32, 10), (0x20004, 32, 0x10009), (0x20008, 32, 0xC0DE)]),
    # Subscripts and pointer +/- integer used PC_IXA: one 16-bit index added to
    # the pointer's low word.  A 32-bit index left its high word on the stack,
    # scaled offsets over 64 KB were truncated, and nothing carried into the
    # bank.  Linux's size_t subscripts and container_of hit it.
    gcase("subscript_u32_index",
          "static u32 t[4] = { 10, 20, 30, 40 };\n"
          "void main(void) { u32 i = 2; o = (volatile u32 *)0x20000L; o[0] = t[(int)i]; o[1] = t[i]; o[2] = 0xC0DE; }",
          [(0x20000, 32, 30), (0x20004, 32, 30), (0x20008, 32, 0xC0DE)]),
    gcase("ptr_minus_ulong",
          "static char buf[16];\n"
          "void main(void) { unsigned long k = 4; char *p = buf + 8; o = (volatile u32 *)0x20000L;"
          " o[0] = (p - (int)k) - buf; o[1] = (p - k) - buf; o[2] = 0xC0DE; }",
          [(0x20000, 32, 4), (0x20004, 32, 4), (0x20008, 32, 0xC0DE)]),
    gcase("ptr_plus_long_param",
          "static char buf[16];\n"
          "static void *vadd(void *p, long n) { return p + n; }\n"
          "static char *cadd(char *p, long n) { return p + n; }\n"
          "void main(void) { o = (volatile u32 *)0x20000L; o[0] = (char *)cadd(buf, 5) - buf;"
          " o[1] = (char *)vadd(buf, 5) - buf; o[2] = 0xC0DE; }",
          [(0x20000, 32, 5), (0x20004, 32, 5), (0x20008, 32, 0xC0DE)]),
    gcase("ptr_plus_ulong",
          "static char buf[16];\n"
          "void main(void) { unsigned long n = 5; char *p; void *v = buf; o = (volatile u32 *)0x20000L;"
          " p = buf + n; o[0] = p - buf; o[1] = (char *)(v + n) - buf; o[2] = 0xC0DE; }",
          [(0x20000, 32, 5), (0x20004, 32, 5), (0x20008, 32, 0xC0DE)]),
    gcase("container_of_ulong_offset",
          "struct inner { u32 x; }; struct outer { u32 a; u32 b; struct inner in; };\n"
          "static struct outer ob;\n"
          "void main(void) { struct inner *ip = &ob.in; unsigned long off = 8;"
          " struct outer *op = (struct outer *)((char *)ip - off); ob.b = 0x77; o = (volatile u32 *)0x20000L;"
          " o[0] = (op == &ob); o[1] = op->b; o[2] = 0xC0DE; }",
          [(0x20000, 32, 1), (0x20004, 32, 0x77), (0x20008, 32, 0xC0DE)]),
    gcase("index_crosses_bank",
          "void main(void) { volatile unsigned char *p = (unsigned char *)0x3FFF0L; long i = 0x20;"
          " int j = 0x10; o = (volatile u32 *)0x20000L; p[i] = 0x5A; p[j] = 0xA5;"
          " o[0] = *(volatile unsigned char *)0x40010L; o[1] = *(volatile unsigned char *)0x40000L;"
          " o[2] = (u32)(p + i) - 0x40010L; o[3] = 0xC0DE; }",
          [(0x20000, 32, 0x5A), (0x20004, 32, 0xA5), (0x20008, 32, 0), (0x2000C, 32, 0xC0DE)],
          allow_writes=[(0x40000, 0x40000), (0x40010, 0x40010)]),   # p[j], p[i]
    gcase("scaled_offset_over_64k",
          "void main(void) { volatile u32 *p = (u32 *)0x50000L; u32 i = 20000;"
          " o = (volatile u32 *)0x20000L; p[i] = 0x1234; o[0] = *(volatile u32 *)(0x50000L + 80000L);"
          " o[1] = (u32)(p + i) - 0x50000L; o[2] = 0xC0DE; }",
          [(0x20000, 32, 0x1234), (0x20004, 32, 80000), (0x20008, 32, 0xC0DE)],
          allow_writes=[(0x63880, 0x63883)]),                         # p[20000]
    gcase("negative_and_unsigned_word_index",
          "static u32 t[4] = { 10, 20, 30, 40 };\n"
          "void main(void) { u32 *p = &t[2]; int m = -1; unsigned int big = 0xFFFFu; signed char c = -2;"
          " o = (volatile u32 *)0x20000L; o[0] = p[m]; o[1] = p[c]; o[2] = (u32)((char *)0 + big);"
          " o[3] = 0xC0DE; }",
          [(0x20000, 32, 20), (0x20004, 32, 10), (0x20008, 32, 0xFFFF), (0x2000C, 32, 0xC0DE)]),
    gcase("array_2d_stride_values",
          "static int grid[3][4]; static u32 lg[2][3];\n"
          "void main(void) { int i, j; for (i = 0; i < 3; i++) for (j = 0; j < 4; j++) grid[i][j] = i * 10 + j;\n"
          " lg[1][2] = 0x12345678L; o = (volatile u32 *)0x20000L; o[0] = grid[2][3]; o[1] = grid[1][0];"
          " o[2] = (u32)((char *)&grid[2][0] - (char *)grid); o[3] = lg[1][2]; o[4] = 0xC0DE; }",
          [(0x20000, 32, 23), (0x20004, 32, 10), (0x20008, 32, 16), (0x2000C, 32, 0x12345678),
           (0x20010, 32, 0xC0DE)]),
    # Addresses of globals, functions and string literals carried an assumed
    # bank 0 (`PEA $0000 / PEA g`), so a program loaded outside bank 0 built
    # wrong pointers.  These run at load $12000 (bank 1).
    gcase("bank1_global_and_address",
          "static u32 g = 7;\n"
          "void main(void) { o = (volatile u32 *)0x20000L; o[0] = g; o[1] = (unsigned long)&g >> 16;"
          " o[2] = 0xC0DE; }",
          [(0x20000, 32, 7), (0x20004, 32, 1), (0x20008, 32, 0xC0DE)], load=0x12000),
    gcase("bank1_pointer_to_global",
          "static u32 g = 7;\n"
          "void main(void) { volatile u32 *p = &g; o = (volatile u32 *)0x20000L; *p = 0x55; o[0] = g;"
          " o[1] = *p; o[2] = 0xC0DE; }",
          [(0x20000, 32, 0x55), (0x20004, 32, 0x55), (0x20008, 32, 0xC0DE)], load=0x12000),
    gcase("bank1_array_decay",
          "static unsigned char a[4] = { 1, 2, 3, 4 };\n"
          "static u32 sum(unsigned char *p) { return p[0] + p[3]; }\n"
          "void main(void) { o = (volatile u32 *)0x20000L; o[0] = sum(a); o[1] = (unsigned long)a >> 16;"
          " o[2] = 0xC0DE; }",
          [(0x20000, 32, 5), (0x20004, 32, 1), (0x20008, 32, 0xC0DE)], load=0x12000),
    gcase("bank1_string_literal",
          "static u32 len(const char *s) { u32 n = 0; while (s[n]) n++; return n; }\n"
          "void main(void) { const char *s = \"abcde\"; o = (volatile u32 *)0x20000L; o[0] = len(s);"
          " o[1] = (unsigned long)s >> 16; o[2] = s[1]; o[3] = 0xC0DE; }",
          [(0x20000, 32, 5), (0x20004, 32, 1), (0x20008, 32, 0x62), (0x2000C, 32, 0xC0DE)], load=0x12000),
    gcase("bank1_function_pointer",
          "static int inc(int x) { return x + 1; }\n"
          "static int call(int (*f)(int), int v) { return f(v); }\n"
          "void main(void) { int (*f)(int) = inc; o = (volatile u32 *)0x20000L; o[0] = call(inc, 41);"
          " o[1] = (unsigned long)f >> 16; o[2] = f(9); o[3] = 0xC0DE; }",
          [(0x20000, 32, 42), (0x20004, 32, 1), (0x20008, 32, 10), (0x2000C, 32, 0xC0DE)], load=0x12000),
    # Address constants in static initializers (ISO C 6.6p9) lost their
    # symbol: a function pointer was emitted as 0, `buf + 2` as 2, a string
    # table as zeros, and `char *s = "..."` as a two-byte DC A2.  They are now
    # relocated DC I4s.  Run in bank 0 and bank 1.
    gcase("static_fnptr_init",
          "static int inc(int x) { return x + 1; }\n"
          "static int (*sfp)(int) = inc;\n"
          "void main(void) { o = (volatile u32 *)0x20000L; o[0] = (sfp == inc); o[1] = sfp(41); o[2] = 0xC0DE; }",
          [(0x20000, 32, 1), (0x20004, 32, 42), (0x20008, 32, 0xC0DE)]),
    gcase("static_dataptr_and_string_table",
          "static char buf[8] = { 1, 2, 3, 4, 5, 6, 7, 8 };\n"
          "static char *bp = buf + 2;\n"
          "static const char *strs[2] = { \"ab\", \"cd\" };\n"
          "void main(void) { o = (volatile u32 *)0x20000L; o[0] = (bp == buf + 2); o[1] = *bp;"
          " o[2] = strs[1][1]; o[3] = 0xC0DE; }",
          [(0x20000, 32, 1), (0x20004, 32, 3), (0x20008, 32, 0x64), (0x2000C, 32, 0xC0DE)]),
    gcase("static_string_pointer_is_four_bytes",
          "static const char *s = \"hello\"; static u32 after = 0x12345678L;\n"
          "void main(void) { o = (volatile u32 *)0x20000L; o[0] = s[4]; o[1] = after;"
          " o[2] = (unsigned long)s >> 16; o[3] = 0xC0DE; }",
          [(0x20000, 32, 0x6F), (0x20004, 32, 0x12345678), (0x20008, 32, 0), (0x2000C, 32, 0xC0DE)]),
    gcase("ops_table_struct",
          "struct ops { int (*a)(int); int k; int (*b)(int); };\n"
          "static int dbl(int x) { return x * 2; } static int neg(int x) { return -x; }\n"
          "static const struct ops ops = { dbl, 5, neg };\n"
          "static const struct ops table[2] = { { neg, 1, dbl }, { .b = neg, .a = dbl, .k = 2 } };\n"
          "void main(void) { o = (volatile u32 *)0x20000L; o[0] = ops.a(21); o[1] = ops.k; o[2] = (u32)ops.b(3);"
          " o[3] = table[0].b(4) + table[1].a(5) + table[1].k; o[4] = 0xC0DE; }",
          [(0x20000, 32, 42), (0x20004, 32, 5), (0x20008, 32, 0xFFFFFFFD), (0x2000C, 32, 20),
           (0x20010, 32, 0xC0DE)]),
    gcase("address_of_element_and_member",
          "struct pt { u32 x; u32 y; }; static struct pt pts[3] = { {1, 2}, {3, 4}, {5, 6} };\n"
          "static u32 *py = &pts[1].y; static struct pt *p2 = &pts[2]; static u32 *pend = (u32 *)(pts + 3) - 1;\n"
          "void main(void) { o = (volatile u32 *)0x20000L; o[0] = *py; o[1] = p2->x; o[2] = *pend; o[3] = 0xC0DE; }",
          [(0x20000, 32, 4), (0x20004, 32, 5), (0x20008, 32, 6), (0x2000C, 32, 0xC0DE)]),
    gcase("static_local_address_constants",
          "static int inc(int x) { return x + 1; }\n"
          "static u32 f(void) { static u32 v = 9; static u32 *pv = &v; static int (*fp)(int) = inc;"
          " static const char *names[2] = { \"x\", \"yz\" }; return *pv + fp(1) + names[1][1]; }\n"
          "void main(void) { o = (volatile u32 *)0x20000L; o[0] = f(); o[1] = 0xC0DE; }",
          [(0x20000, 32, 9 + 2 + 0x7A), (0x20004, 32, 0xC0DE)]),
    gcase("bank1_static_address_constants",
          "static int inc(int x) { return x + 1; }\n"
          "static int (*sfp)(int) = inc; static char buf[4] = { 7, 8, 9, 10 }; static char *bp = buf + 3;\n"
          "static const char *s = \"q\";\n"
          "void main(void) { o = (volatile u32 *)0x20000L; o[0] = sfp(41); o[1] = *bp; o[2] = s[0];"
          " o[3] = (unsigned long)bp >> 16; o[4] = 0xC0DE; }",
          [(0x20000, 32, 42), (0x20004, 32, 10), (0x20008, 32, 0x71), (0x2000C, 32, 1),
           (0x20010, 32, 0xC0DE)], load=0x12000),
    # An array of unknown size takes its size from its initializer (ISO C
    # 6.7.9p22).  Only `char s[] = "..."` did; an initializer list left the
    # size 0, so wide-element and block-scope arrays were never emitted (the
    # link failed) and sizeof read 0.
    gcase("unsized_arrays_from_init_lists",
          "static const char *strs[] = { \"ab\", \"cd\", \"efg\" };\n"
          "static int nums[] = { 1, 2, 3 }; static u32 wide[] = { 0x10000L, 0x20000L };\n"
          "static int desig[] = { [4] = 9, [1] = 2 };\n"
          "static u32 g(void) { static int ln[] = { 4, 5 }; static const char *ls[] = { \"q\" };"
          " return ln[1] + ls[0][0]; }\n"
          "void main(void) { o = (volatile u32 *)0x20000L; o[0] = strs[2][2]; o[1] = sizeof(strs);"
          " o[2] = sizeof(nums) + sizeof(wide); o[3] = wide[1]; o[4] = sizeof(desig) + desig[4];"
          " o[5] = g(); o[6] = 0xC0DE; }",
          [(0x20000, 32, 0x67), (0x20004, 32, 12), (0x20008, 32, 6 + 8), (0x2000C, 32, 0x20000),
           (0x20010, 32, 10 + 9), (0x20014, 32, 5 + 0x71), (0x20018, 32, 0xC0DE)]),
    # asmiigs: ALIGN padded relative to the segment's start but left the
    # segment's ALIGN header 0, so the linker could place the segment at any
    # address and the "aligned" label was not aligned at run time.  The first
    # segment here is 9 bytes long.
    {"name": "asm_align_raises_segment_alignment", "lang": "asm", "load": 0x2000,
     "src": ("        LONGA ON\n        LONGI ON\n"
             "start   START\n        IMPORT adat\n        IMPORT bdat\n"
             "        LDA #adat\n        STA >$020000\n        LDA #bdat\n        STA >$020002\n"
             "        STP\n        END\n"
             "dseg    START\n        EXPORT adat\n        EXPORT bdat\n"
             "        DC    I1'1'\n        ALIGN 4\nadat    DC    I4'$11223344'\n"
             "        DC    I1'2'\n        ALIGNFILL 8,$EA\nbdat    DC    I2'$5566'\n        END\n"),
     "asserts": [(0x20000, 16, 0x2014), (0x20002, 16, 0x2020)],
     # what the linker placed at the aligned addresses: read from the image by
     # design, so declared as layout (ledger LOOPX-03)
     "layout_asserts": [(0x2014, 32, 0x11223344), (0x2020, 16, 0x5566)]},
    # Data alignment.  There was none, and no way to ask for it: a static struct
    # array landed at 2 mod 4 and a u32 array at 3 mod 4, so Linux's
    # tag-in-low-bits idioms (rbtree's parent colour) broke.  ABI: members stay
    # packed unless aligned explicitly; static objects take their explicit or
    # natural alignment (capped at 4); _Alignas and aligned(N) are honoured.
    gcase("natural_alignment_of_static_objects",
          "static char c1; static struct n { u32 a; u32 b; } arr[2]; static char c2; static u32 w[2];\n"
          "static short s; static char c3; static long l;\n"
          "void main(void) { o = (volatile u32 *)0x20000L; c1 = 1; c2 = 2; c3 = 3;"
          " o[0] = (unsigned long)&arr[0] & 3; o[1] = (unsigned long)&w[0] & 3;"
          " o[2] = (unsigned long)&s & 1; o[3] = (unsigned long)&l & 3; o[4] = 0xC0DE; }",
          [(0x20000, 32, 0), (0x20004, 32, 0), (0x20008, 32, 0), (0x2000C, 32, 0),
           (0x20010, 32, 0xC0DE)]),
    gcase("aligned_attribute_on_types_members_objects",
          "struct rbn { unsigned long pc; struct rbn *l, *r; } __attribute__((aligned(sizeof(long))));\n"
          "struct a8 { char c; } __attribute__((aligned(8)));\n"
          "struct m { char c; u32 x __attribute__((aligned(4))); char d; };\n"
          "typedef u32 au32 __attribute__((aligned(8)));\n"
          "static char p1; static struct rbn nodes[3]; static char p2; static struct a8 e;\n"
          "static char p3; static au32 v; static char p4; static char buf[3] __attribute__((aligned(16)));\n"
          "static struct m mm;\n"
          "void main(void) { o = (volatile u32 *)0x20000L; p1 = 1; p2 = 2; p3 = 3; p4 = 4;"
          " o[0] = ((unsigned long)&nodes[0] | (unsigned long)&nodes[1] | (unsigned long)&nodes[2]) & 3;"
          " o[1] = (unsigned long)&e & 7; o[2] = sizeof(struct a8); o[3] = (unsigned long)&v & 7;"
          " o[4] = (unsigned long)buf & 15; o[5] = (u32)((char *)&mm.x - (char *)&mm); o[6] = sizeof(struct m);"
          " o[7] = 0xC0DE; }",
          [(0x20000, 32, 0), (0x20004, 32, 0), (0x20008, 32, 8), (0x2000C, 32, 0), (0x20010, 32, 0),
           (0x20014, 32, 4), (0x20018, 32, 12), (0x2001C, 32, 0xC0DE)]),
    gcase("alignas_and_alignof",
          "struct rbn { unsigned long pc; struct rbn *l; } __attribute__((aligned(4)));\n"
          "struct a8 { char c; } __attribute__((aligned(8)));\n"
          "static char q1; static _Alignas(16) char z[2]; static char q2; static _Alignas(long) char y;\n"
          "static u32 f(void) { static char q3; static _Alignas(8) char t; q3 = 1; return (unsigned long)&t & 7; }\n"
          "void main(void) { u32 k = 0; o = (volatile u32 *)0x20000L; q1 = 1; q2 = 2;"
          " o[0] = (unsigned long)z & 15; o[1] = (unsigned long)&y & 3; o[2] = f();"
          " o[3] = _Alignof(char) * 1000 + _Alignof(short) * 100 + _Alignof(long) * 10 + _Alignof(struct rbn);"
          " o[4] = __alignof__(struct a8) + __alignof__(k); o[5] = 0xC0DE; }",
          [(0x20000, 32, 0), (0x20004, 32, 0), (0x20008, 32, 0), (0x2000C, 32, 1244),
           (0x20010, 32, 12), (0x20014, 32, 0xC0DE)]),
    gcase("bank1_aligned_data",
          "struct rbn { unsigned long pc; struct rbn *l; } __attribute__((aligned(sizeof(long))));\n"
          "static char p1; static struct rbn nodes[2]; static char p2; static _Alignas(8) u32 v;\n"
          "void main(void) { o = (volatile u32 *)0x20000L; p1 = 1; p2 = 2;"
          " o[0] = ((unsigned long)&nodes[0] | (unsigned long)&nodes[1]) & 3; o[1] = (unsigned long)&v & 7;"
          " o[2] = (unsigned long)&v >> 16; o[3] = 0xC0DE; }",
          [(0x20000, 32, 0), (0x20004, 32, 0), (0x20008, 32, 1), (0x2000C, 32, 0xC0DE)], load=0x12000),
    # The frame was sized by a pre-scan of the body (calc_locals_size) that
    # missed locals declared in a branch that is itself a statement (the final
    # else of an else-if chain, a loop whose body is a bare if) and
    # volatile-assignment temporaries.  They landed beyond the frame, on the
    # saved D and the return address, and the function returned into garbage:
    # rb_erase's two-children path (an else-if chain whose last else declares
    # `struct rb_node *successor = child, *child2;`) never returned.  The frame
    # is now sized from what emission actually allocated.
    gcase("frame_counts_nested_multi_declarators",
          "static u32 f(u32 a) { u32 x = a; if (a) { u32 p = a + 1, q = a + 2, r = a + 3; x = p + q + r; }"
          " return x; }\n"
          "static u32 g(u32 a) { u32 s = 0; int i; for (i = 0; i < 2; i++) { u32 m = a, n = a * 2, k; k = m + n;"
          " s += k; } return s; }\n"
          "void main(void) { o = (volatile u32 *)0x20000L; o[0] = f(1); o[1] = f(5); o[2] = g(3);"
          " o[3] = 0xC0DE; }",
          [(0x20000, 32, 9), (0x20004, 32, 21), (0x20008, 32, 18), (0x2000C, 32, 0xC0DE)]),
    gcase("frame_counts_volatile_temporaries",
          "static volatile u32 g1, g2;\n"
          "static u32 f(u32 a) { u32 y = (g1 = a + 1); u32 z = (g2 = a + 2); return y + z; }\n"
          "void main(void) { o = (volatile u32 *)0x20000L; o[0] = f(1); o[1] = f(10); o[2] = g1 + g2;"
          " o[3] = 0xC0DE; }",
          [(0x20000, 32, 5), (0x20004, 32, 23), (0x20008, 32, 23), (0x2000C, 32, 0xC0DE)]),
    gcase("frame_counts_locals_in_else_if_chains",
          "static u32 h(u32 a) { u32 x = 0; if (a == 1) { x = 1; } else if (a == 2) { x = 2; }"
          " else { u32 p = a, q = a + 1; x = p * q; } return x; }\n"
          "static u32 w(u32 a) { u32 s = 0; while (a) if (a & 1) { u32 t = a, u = 2; s += t * u; a--; }"
          " else { a--; } return s; }\n"
          "void main(void) { o = (volatile u32 *)0x20000L; o[0] = h(1); o[1] = h(2); o[2] = h(5);"
          " o[3] = w(4); o[4] = 0xC0DE; }",
          [(0x20000, 32, 1), (0x20004, 32, 2), (0x20008, 32, 30), (0x2000C, 32, 8), (0x20010, 32, 0xC0DE)]),
    # GNU's escape \e (and \E) is ESC, 27.  It fell through to "return the
    # character": 'e', 0x65.  Linux's console code spells ANSI sequences "\e[".
    gcase("escape_e_is_esc",
          "static const char seq[] = \"\\e[0m\";\n"
          "void main(void) { o = (volatile u32 *)0x20000L; o[0] = '\\e'; o[1] = '\\E'; o[2] = seq[0];"
          " o[3] = sizeof(seq); o[4] = 0xC0DE; }",
          [(0x20000, 32, 27), (0x20004, 32, 27), (0x20008, 32, 27), (0x2000C, 32, 5), (0x20010, 32, 0xC0DE)]),
    # GNU C: sizeof(void) and sizeof of a function type are 1 (void-pointer
    # arithmetic steps by it).  cciigs gave 0; 111 kernel lines depend on it.
    gcase("sizeof_void_is_one",
          "typedef void V; static void fn(void) {}\n"
          "void main(void) { void *vp = (void *)0x1000L; o = (volatile u32 *)0x20000L; o[0] = sizeof(void);"
          " o[1] = sizeof(*vp); o[2] = sizeof(V); o[3] = sizeof(fn); o[4] = (u32)((char *)(vp + 3) - (char *)vp);"
          " o[5] = 0xC0DE; }",
          [(0x20000, 32, 1), (0x20004, 32, 1), (0x20008, 32, 1), (0x2000C, 32, 1), (0x20010, 32, 3),
           (0x20014, 32, 0xC0DE)]),
    # An enumerator that doesn't fit int takes a wider type (GNU C; ISO C23
    # 6.7.2.2), and so does its enum.  Every enumerator was typed int (16-bit
    # here): `enum { MID = 0x12345 }` read back as 0x2345.
    gcase("wide_enumerators",
          "enum { LOW = 5, MID = 0x12345, HIGH, NEG = -70000 };\n"
          "enum big { B1 = 70000, B2 }; enum small { S1 = 1, S2 };\n"
          "static enum big bv = B2; static enum small sv = S2;\n"
          "void main(void) { u32 x = MID; enum big lv = B1; o = (volatile u32 *)0x20000L; o[0] = x; o[1] = HIGH;"
          " o[2] = sizeof(enum big) * 10 + sizeof(enum small); o[3] = bv; o[4] = (MID > 0x10000) + (NEG < -65536);"
          " o[5] = LOW + sv; o[6] = lv; o[7] = (u32)NEG; o[8] = 0xC0DE; }",
          [(0x20000, 32, 0x12345), (0x20004, 32, 0x12346), (0x20008, 32, 42), (0x2000C, 32, 70001),
           (0x20010, 32, 2), (0x20014, 32, 7), (0x20018, 32, 70000), (0x2001C, 32, 0xFFFEEE90),
           (0x20020, 32, 0xC0DE)]),
    # `struct {...} __attribute__((packed));` compiled by declaring a function
    # named __attribute__ (census miscompile 8).  Attributes now parse in every
    # position the census found: after struct and enum bodies, on statements
    # (Linux's `fallthrough;`), after declarators.  A packed record keeps
    # alignment 1, so its objects are not padded to natural alignment.
    gcase("packed_attribute_and_attribute_positions",
          "struct pk { char c; u32 x; } __attribute__((packed));\n"
          "struct __attribute__((packed)) pk2 { char c; short s; };\n"
          "enum fl { F0, F1 = 3 } __attribute__((unused));\n"
          "static char p1; static struct pk a; static char p2; static struct pk b;\n"
          "static int sw(int v) { int r = 0; switch (v) { case 1: r += 1; __attribute__((fallthrough));"
          " case 2: r += 2; break; default: r = 9; } return r; }\n"
          "static int unused_param(int x __attribute__((unused)), int y) __attribute__((noinline));\n"
          "static int unused_param(int x __attribute__((unused)), int y) { return y; }\n"
          "void main(void) { o = (volatile u32 *)0x20000L; p1 = 1; p2 = 2; a.x = 0x11223344L;"
          " o[0] = sizeof(struct pk) * 10 + sizeof(struct pk2); o[1] = _Alignof(struct pk);"
          " o[2] = (u32)((char *)&b - (char *)&a); o[3] = a.x; o[4] = sw(1) * 10 + sw(2); o[5] = F1;"
          " o[6] = unused_param(5, 6); o[7] = 0xC0DE; }",
          [(0x20000, 32, 53), (0x20004, 32, 1), (0x20008, 32, 6), (0x2000C, 32, 0x11223344),
           (0x20010, 32, 32), (0x20014, 32, 3), (0x20018, 32, 6), (0x2001C, 32, 0xC0DE)]),
    # Findings T1 (DC I4'label' got no relocation) and T2 (#^label+n gave
    # load+n) were real in the stale build GSnux's capture ran (2026-08-11)
    # and are fixed in this source; these lock them in, in one segment and
    # across segments, at load $2000 and $12000.
    {"name": "asm_data_address_constants_and_bank_operands", "lang": "asm", "load": 0x2000,
     "src": ("        LONGA ON\n        LONGI ON\n"
             "start   START\n        IMPORT xtgt\n        IMPORT xtbl\n        PHK\n        PLB\n"
             "        LDA p1\n        STA >$020000\n        LDA p1+2\n        STA >$020002\n"
             "        LDA p2\n        STA >$020004\n        LDA #^tgt+4\n        STA >$020008\n"
             "        LDA #^xtgt+4\n        STA >$02000A\n        LDA >xtbl+4\n        STA >$02000C\n"
             "        LDA #xtgt+4\n        STA >$02000E\n        STP\n"
             "p1      DC    I4'tgt'\np2      DC    I4'tgt+4'\ntgt     DC    I2'1'\n        END\n"
             "dseg    START\n        EXPORT xtgt\n        EXPORT xtbl\n        DC    I1'0'\n"
             "xtgt    DC    I2'1'\nxtbl    DC    I4'xtgt'\n        DC    I4'xtgt+4'\n        END\n"),
     "asserts": [(0x20000, 16, 0x203D), (0x20002, 16, 0), (0x20004, 16, 0x2041), (0x20008, 16, 0),
                 (0x2000A, 16, 0), (0x2000C, 16, 0x2044), (0x2000E, 16, 0x2044)]},
    {"name": "asm_data_address_constants_and_bank_operands_bank1", "lang": "asm", "load": 0x12000,
     "src": ("        LONGA ON\n        LONGI ON\n"
             "start   START\n        IMPORT xtgt\n        IMPORT xtbl\n        PHK\n        PLB\n"
             "        LDA p1\n        STA >$020000\n        LDA p1+2\n        STA >$020002\n"
             "        LDA p2\n        STA >$020004\n        LDA #^tgt+4\n        STA >$020008\n"
             "        LDA #^xtgt+4\n        STA >$02000A\n        LDA >xtbl+4\n        STA >$02000C\n"
             "        LDA #xtgt+4\n        STA >$02000E\n        STP\n"
             "p1      DC    I4'tgt'\np2      DC    I4'tgt+4'\ntgt     DC    I2'1'\n        END\n"
             "dseg    START\n        EXPORT xtgt\n        EXPORT xtbl\n        DC    I1'0'\n"
             "xtgt    DC    I2'1'\nxtbl    DC    I4'xtgt'\n        DC    I4'xtgt+4'\n        END\n"),
     "asserts": [(0x20000, 16, 0x203D), (0x20002, 16, 1), (0x20004, 16, 0x2041), (0x20008, 16, 1),
                 (0x2000A, 16, 1), (0x2000C, 16, 0x2044), (0x2000E, 16, 0x2044)]},
    # A member that is an array decays to its address (ISO C 6.3.2.1p3).  As a
    # value, `s.arr` / `p->arr` loaded the array's first four bytes as if they
    # were the pointer, so sched_find_first_bit(array->bitmap) read garbage --
    # the GSnux differential's last failing case (lists rt.empty).
    gcase("member_array_decays_to_address",
          "struct rq { u32 bitmap[4]; u32 n; }; static struct rq rq;\n"
          "static u32 read2(const u32 *b) { return b[2]; }\n"
          "static u32 viaptr(struct rq *r) { return read2(r->bitmap); }\n"
          "void main(void) { u32 *p; o = (volatile u32 *)0x20000L; rq.bitmap[0] = 0x80000008UL;"
          " rq.bitmap[2] = 0x1234; p = rq.bitmap; o[0] = read2(rq.bitmap); o[1] = viaptr(&rq); o[2] = p[0];"
          " o[3] = (u32)((char *)rq.bitmap - (char *)&rq); o[4] = *(rq.bitmap + 2); o[5] = 0xC0DE; }",
          [(0x20000, 32, 0x1234), (0x20004, 32, 0x1234), (0x20008, 32, 0x80000008), (0x2000C, 32, 0),
           (0x20010, 32, 0x1234), (0x20014, 32, 0xC0DE)]),
    # Unary ~ and - on a derived 32-bit operand (`~(1UL << n)`, `-(a + b)`)
    # took the operand's type from ->type, which a derived node does not carry,
    # and fell back to 16 bits: the complement left the high word alone, so
    # `bitmap &= ~(1UL << n)` cleared bit 31 too (the GSnux sched dequeue).
    # Unary ~ and - on a derived 32-bit operand (`~(1UL << n)`, `-(a + b)`)
    # took the operand's type from ->type, which a derived node does not carry,
    # and fell back to 16 bits: the complement left the high word alone, so
    # `bitmap &= ~(1UL << n)` cleared bit 31 too (the GSnux sched dequeue).
    gcase("unary_ops_on_derived_32bit_operands",
          "void main(void) { u32 m = 0x80000008UL; int n = 3; long a = 70000L, b = 5;"
          " o = (volatile u32 *)0x20000L; o[0] = ~(1UL << n); m &= ~(1UL << n); o[1] = m;"
          " o[2] = (u32)-(a + b); o[3] = ~(m | 1UL); o[4] = 0xC0DE; }",
          [(0x20000, 32, 0xFFFFFFF7), (0x20004, 32, 0x80000000), (0x20008, 32, 0xFFFEEE8B),
           (0x2000C, 32, 0x7FFFFFFE), (0x20010, 32, 0xC0DE)]),
    # The bundled headers are found without -I (burn-down CC-09): cciigs had no
    # system include path, so `#include <stdarg.h>` failed ("cannot find
    # include file") unless the caller pointed -I at apps/cciigs/include/stdlib.
    gcase("system_headers_found_without_include_flag",
          "#include <stdarg.h>\n#include <stddef.h>\n"
          "static long lsum(int n, ...) { va_list ap; long s = 0; va_start(ap, n); while (n--) s += va_arg(ap, long);"
          " va_end(ap); return s; }\n"
          "static int isum(int n, ...) { va_list ap; int s = 0; va_start(ap, n); while (n--) s += va_arg(ap, int);"
          " va_end(ap); return s; }\n"
          "void main(void) { o = (volatile u32 *)0x20000L; o[0] = lsum(3, 1L, 2L, 70000L); o[1] = isum(4, 1, 2, 3, 4);"
          " o[2] = (NULL == 0); o[3] = 0xC0DE; }",
          [(0x20000, 32, 70003), (0x20004, 32, 10), (0x20008, 32, 1), (0x2000C, 32, 0xC0DE)]),
]


# Cases that need more than one translation unit: each source is compiled and
# assembled on its own, then linked with the entry stub and the runtime.
MULTI_TU_CASES = [
    # Internal linkage (CC-08): a static function, a file-scope static and a
    # static local keep their C names but must not collide across translation
    # units.  `static int helper()` was emitted as `EXPORT helper` in both, so
    # the link failed ("defined twice"), or with duplicates allowed one file's
    # calls bound to the other's helper.
    {"name": "static_names_are_per_translation_unit",
     "sources": {
         "tu_a.c": ("static int helper(void) { return 1; }\nstatic int counter = 10;\n"
                    "static int bump(void) { static int calls; return ++calls; }\n"
                    "int a_get(void) { static int n; n++; return helper() + counter + n; }\n"
                    "int a_bump(void) { return bump(); }\n"
                    "typedef int (*ifn)(void); ifn a_fp(void) { return helper; }\n"),
         "tu_b.c": ("typedef unsigned long u32;\n"
                    "static int helper(void) { return 2; }\nstatic int counter = 20;\n"
                    "static int bump(void) { static int calls; calls += 10; return calls; }\n"
                    "typedef int (*ifn)(void); int a_get(void); int a_bump(void); ifn a_fp(void);\n"
                    "static int (*mine)(void) = helper;\n"
                    "void main(void) { volatile u32 *o = (volatile u32 *)0x20000L; o[0] = a_get(); o[1] = helper() + counter;"
                    " o[2] = a_get(); o[3] = a_bump(); o[4] = bump(); o[5] = a_bump(); o[6] = a_fp()();"
                    " o[7] = mine(); o[8] = 0xC0DE; }\n"),
     },
     "asserts": [(0x20000, 32, 12), (0x20004, 32, 22), (0x20008, 32, 13), (0x2000C, 32, 1),
                 (0x20010, 32, 10), (0x20014, 32, 2), (0x20018, 32, 1), (0x2001C, 32, 2),
                 (0x20020, 32, 0xC0DE)]},
]


def run_multi_tu(case, opt):
    vh = values.vh
    import os
    import shutil
    import tempfile
    tmp = tempfile.mkdtemp(prefix="vhm_")
    log = []
    try:
        objs = []
        wpath, wo = os.path.join(tmp, "wrap.s"), os.path.join(tmp, "wrap.o")
        open(wpath, "w", newline="\n").write(vh.WRAPPER)
        if vh._sh([vh.AS, wpath, "-o", wo]).returncode:
            return False, "wrap asm failed"
        for fname, src in case["sources"].items():
            cpath = os.path.join(tmp, fname)
            open(cpath, "w", newline="\n").write(src)
            spath, opath = cpath[:-2] + ".s", cpath[:-2] + ".o"
            r = vh._sh([vh.CC, opt] + GNU + ["-I", vh.INCDIR, cpath, "-o", spath])
            log.append(f"cciigs[{fname}] rc={r.returncode} {r.stderr.strip()}")
            if r.returncode:
                return False, "\n".join(log)
            r = vh._sh([vh.AS, spath, "-o", opath])
            log.append(f"asmiigs[{fname}] rc={r.returncode} {r.stderr.strip()}")
            if r.returncode:
                return False, "\n".join(log)
            objs.append(opath)
        rt_o, err = vh._runtime_obj(tmp)
        if err:
            return False, err
        mpath = os.path.join(tmp, case["name"] + ".omf")
        r = vh._sh([vh.LN, wo] + objs + [rt_o, "-o", mpath])
        log.append(f"linkiigs rc={r.returncode} {(r.stdout + r.stderr).strip()}")
        if r.returncode:
            return False, "\n".join(log)
        asserts = [f"{a:X}:{w}={v & ((1 << w) - 1):X}" for (a, w, v) in case["asserts"]]
        r = vh._sh([vh.RUN, mpath, "2000"] + asserts)
        log.append(r.stdout.rstrip())
        return r.returncode == 0, "\n".join(log)
    finally:
        shutil.rmtree(tmp, ignore_errors=True)


def main():
    rc = values.main()
    failures = 0
    for opt in ("-O0", "-O2"):
        for case in MULTI_TU_CASES:
            ok, log = run_multi_tu(case, opt)
            print(f"{'PASS' if ok else 'FAIL'} {opt} {case['name']}")
            if not ok:
                failures += 1
                print(log)
    return 1 if (rc or failures) else 0


if __name__ == "__main__":
    sys.exit(main())
