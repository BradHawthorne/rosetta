/* fake_gssquared.c -- a NEGATIVE-CONTROL stand-in for GSSquared.exe.
 *
 * Ledger LOOPA-09 / LOOPX-01.  Every GSSquared-backed gate in this tree used to
 * decide its verdict from text on stdout, and text is something any process can
 * print.  This program prints that text -- copied in shape from a real
 * 0.11.1881+813914fe run, including its identity line -- and does none of the
 * work: it boots nothing, injects nothing, executes no 65816 code and writes no
 * artifact into A2GSPU_OUT_DIR.  A gate that passes against it is not reading
 * the oracle.
 *
 * It ignores its arguments.  The behaviour is chosen by ROSETTA_FAKE_GSQ_MODE
 * (the emulator driver strips only A2GSPU_* from the child environment):
 *
 *   silent      exit 0, print nothing
 *   transcript  a complete, plausible transcript for whatever the caller armed:
 *               the PINS identity line, `A2GSPU RUN: injected <size of the
 *               A2GSPU_RUN_BIN file>`, assert verdicts that answer the
 *               fixed-point value gate's positive spec PASS and its negative
 *               control FAIL, a final PC on the fixture's spin, and -- for a
 *               disk boot -- the toolbox/SPIKE/GSDIAG lines of a healthy
 *               Finder boot with the golden SHR hash
 *   brk         as transcript, but GSDIAG says the guest hit BRK after the
 *               result was stored (status=CRASH_BRK brk=N, wild final PC)
 *   selfpins    as transcript, but the PINS exe= is this file's own house-FNV,
 *               so the identity binding alone does not catch it and only the
 *               missing A2GSPU_OUT_DIR artifact can
 *   crash       print the start of a run, then die the way a missing DLL or
 *               access violation does (exit 0xC0000005 / 127)
 *
 * Registered as a CMake target only so the controls have a real native
 * executable to launch; it is never installed.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The identity line of the real consumer binary (build 0.11.1881+813914fe).
 * A forger copies a real log; the gate must still notice that exe= does not
 * describe the file it launched. */
static const char *PINS =
    "A2GSPU PINS: seed=1 faketime=1000000000 ramdisk=0 bram=default/16D173BDFCDAE583 "
    "pace=fast platform=5 frames=600 rom=131072/4E6B6EE5B32F63CF "
    "build=0.11.1881+813914fe(configure-time) exe=11D522E1D6484289 "
    "machine=8/p5 slots=3:second_sight,7:bazfast3";

static long file_size(const char *spec) {
    /* A2GSPU_RUN_BIN is "<path>@<hexaddr>"; the path may contain ':' (C:\...). */
    char path[4096];
    const char *at = strrchr(spec, '@');
    size_t n = at ? (size_t)(at - spec) : strlen(spec);
    FILE *f;
    long sz;
    if (n >= sizeof path) return 0;
    memcpy(path, spec, n);
    path[n] = 0;
    f = fopen(path, "rb");
    if (!f) return 0;
    fseek(f, 0, SEEK_END);
    sz = ftell(f);
    fclose(f);
    return sz;
}

/* House FNV-1a-64 of a file (house_fnv.hpp), for the selfpins mode. */
static int fnv_file(const char *path, unsigned long long *out) {
    unsigned long long h = 1469598103934665603ULL;
    unsigned char buf[65536];
    size_t n, k;
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    while ((n = fread(buf, 1, sizeof buf, f)) > 0)
        for (k = 0; k < n; k++) { h ^= buf[k]; h *= 1099511628211ULL; }
    fclose(f);
    *out = h;
    return 1;
}

int main(int argc, char **argv) {
    const char *mode = getenv("ROSETTA_FAKE_GSQ_MODE");
    const char *run_bin = getenv("A2GSPU_RUN_BIN");
    const char *assert_spec = getenv("A2GSPU_ASSERT");
    int is_brk, gate_fail = 0, nchk = 0, i;
    (void)argc;

    if (!mode) mode = "transcript";
    if (strcmp(mode, "silent") == 0) return 0;

    printf("Booting GSSquared!\n");
    printf("A2GSPU SPIKE: headless mode enabled, 600 frames\n");
    printf("=== A2GSPU HEADLESS SPIKE: running 600 frames ===\n");
    if (strcmp(mode, "selfpins") == 0) {
        /* A forger that hashes ITSELF, so the identity check alone cannot
         * catch it: only the missing spike_e1 artifact can. */
        unsigned long long h = 0;
        const char *exe = strstr(PINS, "exe=");
        if (!fnv_file(argv[0], &h)) return 126;
        printf("%.*sexe=%016llX%s\n", (int)(exe - PINS), PINS, h, exe + 4 + 16);
        mode = "transcript";
    } else {
        printf("%s\n", PINS);
    }
    fflush(stdout);
    if (strcmp(mode, "crash") == 0) {
        fprintf(stderr, "SDL3_ttf.dll: cannot open shared object file\n");
        return -1073741819;   /* 0xC0000005 STATUS_ACCESS_VIOLATION */
    }
    is_brk = strcmp(mode, "brk") == 0;

    if (run_bin) {
        long sz = file_size(run_bin);
        printf("A2GSPU RUN: injected %ld bytes at $7E/0000-$7E/%04lX (verified by read-back) "
               "after 0 boot frames; PC set.\n", sz, (sz - 1) & 0xFFFF);
        printf("A2GSPU RUN: final CPU full_pc=$%s (if ~= the inject addr, the injected code ran)\n",
               is_brk ? "00C073" : "7E003D");
        printf("SPIKE E1: wrote spike_e1.bin (64KB).\n");
        printf("SPIKE E1: SHR-window $2000-$9FFF nonzero=16384/32768 distinct=2 hash=6D9886E3B3EE0383\n");
    } else {
        for (i = 0; i < 1269; i++)
            printf("IIGS TOOLBOX: ret NewHandle ($0902) carry=%d err=$%04X\n",
                   i < 84 ? 1 : 0, i < 84 ? 0x0201 : 0);
        printf("SPIKE TRACE: wrote spike_trace.bin (39710 SHR writes) content-hash=0123456789ABCDEF\n");
        printf("SPIKE E1: wrote spike_e1.bin (64KB).\n");
        printf("SPIKE E1: SHR-window $2000-$9FFF nonzero=20000/32768 distinct=32 hash=2E304BF0147B220A\n");
    }

    if (assert_spec && *assert_spec) {
        /* Answer like the value gate expects: the broken-value control fails. */
        const char *p;
        for (p = assert_spec, nchk = 1; *p; p++) if (*p == ';') nchk++;
        gate_fail = strstr(assert_spec, "E11E02 == 0") != NULL;
        printf("IIGS ASSERT: %d checks -> %s\n", nchk, gate_fail ? "FAILED" : "ALL PASS");
    }
    printf("GSDIAG: status=%s rc=%d gate=%s gsos_err=$0000 brk=%d scb=640 hash=%s "
           "warnings=0 cycles=260088 insns=86325 stores=505 run=F24F549A98B6D8A3\n",
           gate_fail ? "GATE_FAIL" : is_brk ? "CRASH_BRK" : "OK",
           gate_fail, nchk ? (gate_fail ? "FAIL" : "PASS") : "none",
           is_brk ? 6350 : 0,
           run_bin ? "6D9886E3B3EE0383" : "2E304BF0147B220A");
    printf("=== SPIKE COMPLETE ===\n");
    fflush(stdout);
    return gate_fail;
}
