/* One S16 for the C float cases the raw lane routes out (toolbox calls).
 * Each case is its own function. Results leave as integer arguments.
 * The assembly side formats them. cciigs turned a function-local
 * static digit string into a zero word, so this file does not format. */
#include <math.h>
#include <iigs/tbox.h>
extern void report1(unsigned int id, unsigned long v);
extern void report2(unsigned int id, unsigned long a, unsigned long b);
extern void wdm_sentinel(void);

static unsigned long g_a, g_b;

static unsigned long bits(float f)
{
    union { float f; unsigned long u; } x;
    x.f = f;
    return x.u;
}

static unsigned long float_const_store(void)
{
    volatile float v = 1.0f;
    return bits(v);
}

static unsigned long cc03_float_mul(void)
{
    volatile float a = 2.5f, b = 4.0f;
    return bits(a * b);
}

static unsigned long float_add(void)
{
    volatile float a = 2.5f, b = 4.0f;
    return bits(a + b);
}

static unsigned long float_sub(void)
{
    volatile float a = 2.5f, b = 4.0f;
    return bits(a - b);
}

static unsigned long float_div(void)
{
    volatile float a = 10.0f, b = 4.0f;
    return bits(a / b);
}

static void cc03_float_locals_distinct(void)
{
    volatile float a = 2.5f, b = 4.0f;
    g_a = bits(a);
    g_b = bits(b);
}

static unsigned long float_int_roundtrip(void)
{
    volatile int i = 7;
    volatile float f = (float)i;
    return (unsigned long)(int)(f * 3.0f);
}

static unsigned long float_compare(void)
{
    volatile float a = 2.5f, b = 4.0f;
    return (a < b) ? 1UL : 0UL;
}

static void loopx03_slot_clear_of_runtime(void)
{
    volatile long a = 5;
    volatile float f;
    g_a = 0x1000UL;
    f = (float)a;
    g_b = (unsigned long)(int)f;
}

static unsigned long sane_elems_sin(void)
{
    return (unsigned long)(int)(sin(0.5) * 10000.0);
}

static unsigned long sane_elems_cos(void)
{
    return (unsigned long)(int)(cos(0.5) * 10000.0);
}

static unsigned long sane_elems_atan(void)
{
    return (unsigned long)(int)(atan(0.5) * 10000.0);
}

static unsigned long sane_long_roundtrip(void)
{
    volatile long l = 100000;
    volatile double d = (double)l;
    return (unsigned long)(long)(d * 3.0);
}

static void sane_double_store(void)
{
    union { double d; unsigned long w[2]; } x;
    volatile double a = 1.25;
    x.d = a * 2.0;
    g_a = x.w[0];
    g_b = x.w[1];
}

/* Non-SANE toolbox calls, IntMath (tool 11) in the ROM. cciigs lowers
 * each to the sigdb toolglue frame (LDX #func / JSL $E10000). */
static unsigned long tb_multiply(void)
{
    volatile unsigned int a = 300, b = 500;
    return (unsigned long)Multiply(a, b);
}

static unsigned long tb_fixmul(void)
{
    volatile unsigned long a = 0x00018000UL, b = 0x00028000UL;
    return (unsigned long)FixMul(a, b);
}

void main(void)
{
    report1(0, float_const_store());
    report1(1, cc03_float_mul());
    report1(2, float_add());
    report1(3, float_sub());
    report1(4, float_div());
    cc03_float_locals_distinct();
    report2(5, g_a, g_b);
    report1(6, float_int_roundtrip());
    report1(7, float_compare());
    loopx03_slot_clear_of_runtime();
    report2(8, g_a, g_b);
    report1(9, sane_elems_sin());
    report1(10, sane_elems_cos());
    report1(11, sane_elems_atan());
    report1(12, sane_long_roundtrip());
    sane_double_store();
    report2(13, g_a, g_b);
    report1(20, tb_multiply());
    report1(21, tb_fixmul());
    wdm_sentinel();
    for (;;)
        ;
}
