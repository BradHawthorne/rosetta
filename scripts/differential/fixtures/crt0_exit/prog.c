/* crt0 exit-verdict fixture (ledger LOOPA-12, audit A38).
 *
 * Computes ten bytes, stores them at $E1/1E00 (the bank the SPIKE dumps),
 * then ends one of three ways:
 *   default      returns from main: crt0 calls SANEShutDown, then QuitGS
 *   -DEND_SPIN   parks on an endless loop (never exits)
 *   -DEND_BRK    calls into a BRK byte it wrote at $E1/1E40 (a crash)
 * The values are checked by test_crt0_exit_live.py against its own model.
 */
struct acc { long sum; int count; unsigned char x; long prod; };

static long sq_sum(int n)
{
    long s = 0;
    int i;
    for (i = 1; i <= n; i++)
        s += (long)i * i;
    return s;
}

static void fold(struct acc *a, int i)
{
    a->sum += (long)i * 100003L;
    a->count++;
    a->x ^= (unsigned char)(i * 7 + 3);
    a->prod = (a->prod * 31L + i) % 1000003L;
}

void main(void)
{
    struct acc a;
    int i;
    volatile unsigned char *out = (volatile unsigned char *)0xE11E00L;
    a.sum = 0; a.count = 0; a.x = 0; a.prod = 1;
    for (i = 0; i < 20; i++)
        fold(&a, i);
    a.sum += sq_sum(30);
    out[0] = (unsigned char)(a.sum);
    out[1] = (unsigned char)(a.sum >> 8);
    out[2] = (unsigned char)(a.sum >> 16);
    out[3] = (unsigned char)(a.sum >> 24);
    out[4] = (unsigned char)a.count;
    out[5] = a.x;
    out[6] = (unsigned char)(a.prod);
    out[7] = (unsigned char)(a.prod >> 8);
    out[8] = (unsigned char)(a.prod >> 16);
    out[9] = 0x5A;
#if defined(END_SPIN)
    for (;;)
        out[10] = out[10];
#elif defined(END_BRK)
    out[0x40] = 0x00;                /* BRK */
    out[0x41] = 0x00;
    ((void (*)(void))0xE11E40L)();
#endif
}
