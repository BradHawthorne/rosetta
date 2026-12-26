/*
 * test_operand_at_end.c -- deasmiigs never reads past the end of its input.
 *
 * External audit 2026-12-17, ledger EXT-04.  An instruction in the last bytes
 * of the image had its operand read whether or not the bytes were there
 * (call_analysis.c:316, tail_calls.c:245 -> cpu_state.c:73, and the same
 * data[offset + N] shape at about 90 more sites).  The reads were 1-3 bytes
 * past a heap block, so a Release build did not crash: it analysed whatever
 * bytes sat next to the buffer.
 *
 * This test makes that observable in every build.  It installs an input
 * allocator (disasm_set_input_allocator) that places the image so its last
 * byte is the last readable byte before an unreadable guard page; one byte
 * further faults.  It then runs the whole pipeline -- disasm_create,
 * disasm_execute, the analysis-JSON and symbol exports, and the IR build --
 * on generated inputs: every opcode $00-$FF as the final instruction, with
 * 0, 1 and 2 of its operand bytes present, after six prefixes (none, REP
 * #$30, SEP #$30, a toolbox call setup, a JMP (abs,X) dispatch, a branch),
 * as raw binaries and as one-segment OMF objects, under 65816 native,
 * auto-width and emulation and 6502 settings, with the default options and
 * with every analysis and output format switched on.
 *
 * A fault prints the case being run and exits 1.  On d1fb81af (allocator
 * seam alone) it faults on the first truncated JSR.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <signal.h>

#include "disasm_internal.h"
#include "export_analysis.h"
#include "ir.h"
#include "prodos8.h"

#ifdef _WIN32
#include <windows.h>
#include <io.h>
#define write _write
#else
#include <sys/mman.h>
#include <unistd.h>
#endif

/* Under AddressSanitizer the input stays on ASan's heap, where a read past the
 * end is reported with a stack trace; ASan calls __asan_on_error, and this
 * test adds the case.  Elsewhere the guard page makes the read fault. */
#if defined(__SANITIZE_ADDRESS__)
#define OOB_ASAN 1
#elif defined(__has_feature)
#if __has_feature(address_sanitizer)
#define OOB_ASAN 1
#endif
#endif

/*--------------------------------------------------------------- guard pages */
typedef struct { uint8_t *user; uint8_t *base; size_t len; } guard_t;
static guard_t g_live[8];

static size_t page_size(void) {
#ifdef _WIN32
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    return si.dwPageSize;
#else
    return (size_t)sysconf(_SC_PAGESIZE);
#endif
}

static uint8_t *guard_alloc(size_t size) {
    size_t pg = page_size();
    size_t data_pages = (size + pg - 1) / pg;
    if (data_pages == 0) data_pages = 1;
    size_t len = (data_pages + 1) * pg;
#ifdef _WIN32
    uint8_t *base = (uint8_t *)VirtualAlloc(NULL, len, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!base) return NULL;
    DWORD old;
    VirtualProtect(base + data_pages * pg, pg, PAGE_NOACCESS, &old);
#else
    uint8_t *base = (uint8_t *)mmap(NULL, len, PROT_READ | PROT_WRITE,
                                    MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (base == MAP_FAILED) return NULL;
    mprotect(base + data_pages * pg, pg, PROT_NONE);
#endif
    uint8_t *user = base + data_pages * pg - size;     /* last byte abuts the guard */
    for (size_t i = 0; i < sizeof(g_live) / sizeof(g_live[0]); i++) {
        if (!g_live[i].base) {
            g_live[i].user = user;
            g_live[i].base = base;
            g_live[i].len = len;
            return user;
        }
    }
    fprintf(stderr, "test_operand_at_end: too many live input buffers\n");
    exit(2);
}

static void guard_free(uint8_t *data) {
    for (size_t i = 0; i < sizeof(g_live) / sizeof(g_live[0]); i++) {
        if (g_live[i].user == data && g_live[i].base) {
#ifdef _WIN32
            VirtualFree(g_live[i].base, 0, MEM_RELEASE);
#else
            munmap(g_live[i].base, g_live[i].len);
#endif
            g_live[i].base = NULL;
            return;
        }
    }
    fprintf(stderr, "test_operand_at_end: freeing an unknown input buffer\n");
    exit(2);
}

/*------------------------------------------------------------ fault reporting */
static char g_case[256];
static volatile unsigned g_asan_errors;

/* write(2) carries warn_unused_result under _FORTIFY_SOURCE (GCC 15 Release);
 * a fault report has nothing useful to do if the write fails, so ignore it. */
static void say(const char *s, size_t n) {
#ifdef _WIN32
    int written = write(2, s, (unsigned)n);
#else
    ssize_t written = write(2, s, n);
#endif
    (void)written;
}

static void on_fault(int sig) {
    static const char a[] = "\ntest_operand_at_end FAIL: read past the end of the input "
                            "(guard page fault) in case: ";
    (void)sig;
    say(a, sizeof(a) - 1);
    say(g_case, strlen(g_case));
    say("\n", 1);
    _exit(1);
}

#ifdef OOB_ASAN
void __asan_on_error(void);
void __asan_on_error(void) {
    static const char a[] = "test_operand_at_end: AddressSanitizer report above is for case: ";
    say(a, sizeof(a) - 1);
    say(g_case, strlen(g_case));
    say("\n", 1);
    g_asan_errors++;
}
#endif

/*------------------------------------------------------------------ inputs */
static int put_file(const char *path, const uint8_t *data, size_t n) {
    FILE *f = fopen(path, "wb");
    if (!f) return -1;
    size_t w = fwrite(data, 1, n, f);
    fclose(f);
    return w == n ? 0 : -1;
}

static void put32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
}

/* One OMF v2 code segment "MAIN" at ORG $2000 holding code[0..n) as LCONST. */
static size_t make_omf(const uint8_t *code, size_t n, uint8_t *out) {
    uint8_t *h = out;
    memset(h, 0, 59);
    size_t body = 5 + n + 1;
    put32(h + 0, (uint32_t)(59 + body));         /* BYTECNT */
    put32(h + 8, (uint32_t)n);                   /* LENGTH */
    h[14] = 4;                                   /* NUMLEN */
    h[15] = 2;                                   /* VERSION */
    put32(h + 16, 0x10000);                      /* BANKSIZE */
    put32(h + 24, 0x2000);                       /* ORG */
    h[34] = 1;                                   /* SEGNUM */
    h[40] = 44; h[41] = 0;                       /* DISPNAME */
    h[42] = 59; h[43] = 0;                       /* DISPDATA */
    memcpy(h + 44, "MAIN      ", 10);            /* LOADNAME */
    h[54] = 4; memcpy(h + 55, "MAIN", 4);        /* SEGNAME */
    uint8_t *b = out + 59;
    b[0] = 0xF2;                                 /* LCONST */
    put32(b + 1, (uint32_t)n);
    memcpy(b + 5, code, n);
    b[5 + n] = 0x00;                             /* END */
    return 59 + body;
}

typedef struct { const char *name; uint8_t bytes[8]; size_t len; } prefix_t;
static const prefix_t PREFIXES[] = {
    {"none",     {0}, 0},
    {"rep30",    {0xC2, 0x30}, 2},
    {"sep30",    {0xE2, 0x30}, 2},
    {"toolcall", {0xC2, 0x30, 0xA2, 0x03, 0x02, 0x22, 0x00, 0x00}, 8},   /* ldx #$0203; jsl $00.. */
    {"dispatch", {0x0A, 0xAA, 0x7C, 0x00, 0x20}, 5},                     /* asl; tax; jmp ($2000,x) */
    {"branch",   {0x80, 0x00}, 2},                                       /* bra *+2 */
};

static const char *temp_dir(void) {
    const char *t = getenv("TMPDIR");
    if (!t) t = getenv("TEMP");
    if (!t) t = getenv("TMP");
#ifdef _WIN32
    if (!t) t = ".";
#else
    if (!t) t = "/tmp";
#endif
    return t;
}

int main(void) {
    lib65816_init();
    prodos8_init();
#ifndef OOB_ASAN
    signal(SIGSEGV, on_fault);
#ifdef SIGBUS
    signal(SIGBUS, on_fault);
#endif
    disasm_set_input_allocator(guard_alloc, guard_free);
#else
    (void)guard_alloc;
    (void)guard_free;
    (void)on_fault;
#endif

    char in_path[512], out_path[512], json_path[512], xj_path[512], xh_path[512];
    char proj_path[600];
    const char *t = temp_dir();
    unsigned tag = (unsigned)rand() ^ (unsigned)(uintptr_t)&tag;
    snprintf(in_path, sizeof in_path, "%s/dsm_oob_%08x.in", t, tag);
    snprintf(out_path, sizeof out_path, "%s/dsm_oob_%08x.s", t, tag);
    snprintf(json_path, sizeof json_path, "%s/dsm_oob_%08x.json", t, tag);
    snprintf(xj_path, sizeof xj_path, "%s/dsm_oob_%08x.xref.json", t, tag);
    snprintf(xh_path, sizeof xh_path, "%s/dsm_oob_%08x.xref.html", t, tag);
    /* disasm_execute auto-loads (and can save) <input>.dproj; every case must
     * start without one. */
    snprintf(proj_path, sizeof proj_path, "%s.dproj", in_path);

    unsigned runs = 0, failures = 0;
    g_asan_errors = 0;
    uint8_t code[32], omf[128];
    for (int op = 0; op < 256; op++) {
        for (size_t pi = 0; pi < sizeof(PREFIXES) / sizeof(PREFIXES[0]); pi++) {
            for (int trunc = 0; trunc < 3; trunc++) {
                for (int as_omf = 0; as_omf < 2; as_omf++) {
                    for (int full = 0; full < 2; full++) {
                        const prefix_t *pf = &PREFIXES[pi];
                        size_t n = 0;
                        memcpy(code, pf->bytes, pf->len);
                        n = pf->len;
                        code[n++] = (uint8_t)op;
                        for (int k = 0; k < trunc; k++) code[n++] = (uint8_t)(0x12 + k);
                        int rc;
                        remove(proj_path);
                        if (as_omf) {
                            size_t m = make_omf(code, n, omf);
                            rc = put_file(in_path, omf, m);
                        } else {
                            rc = put_file(in_path, code, n);
                        }
                        if (rc < 0) {
                            fprintf(stderr, "cannot write %s\n", in_path);
                            return 2;
                        }
                        int mode = (op + (int)pi + trunc) % 4;
                        disasm_options_t o;
                        memset(&o, 0, sizeof o);
                        o.input_file = in_path;
                        o.output_file = out_path;
                        o.trace_flow = true;
                        o.auto_symbols = true;
                        o.verbosity_level = 2;
                        o.show_struct_access = true;
                        o.cpu_target = CPU_65816;
                        o.input_format = as_omf ? DISASM_INPUT_OMF : DISASM_INPUT_BINARY;
                        o.load_address = as_omf ? 0 : 0x2000;
                        if (mode == 0) { o.start_native = true; o.start_long_a = true; o.start_long_i = true; }
                        if (mode == 2) o.force_emulation = true;
                        if (mode == 3) o.cpu_target = CPU_6502;
                        if (full) {
                            o.verbosity_level = 3;
                            o.show_pseudocode = true;
                            o.detect_data = true;
                            o.show_bytes = true;
                            o.show_addresses = true;
                            o.emit_equates = true;
                            o.quality_report = true;
                            o.auto_inline_strings = true;
                            o.bload_report = true;
                            o.xref_json_file = xj_path;
                            o.xref_html_file = xh_path;
                            o.output_format = (op + trunc) % 6;
                        }
                        snprintf(g_case, sizeof g_case,
                                 "opcode $%02X after '%s', %d operand byte(s) present, %s, mode %d, %s",
                                 op, pf->name, trunc, as_omf ? "OMF" : "raw", mode,
                                 full ? "all analyses" : "default options");
                        disasm_context_t *ctx = disasm_create(&o);
                        if (!ctx) {
                            fprintf(stderr, "disasm_create failed: %s\n", g_case);
                            return 2;
                        }
                        int er = disasm_execute(ctx);
                        if (er == 0 && full) {
                            export_analysis_json(ctx, json_path);
                            disasm_export_symbols_json(ctx, json_path);
                            ir_module_t *ir = ir_build_from_disasm(ctx);
                            if (ir) {
                                FILE *f = fopen(json_path, "w");
                                if (f) {
                                    ir_print(ir, f);
                                    ir_print_json(ir, f);
                                    fclose(f);
                                }
                                ir_module_free(ir);
                            }
                        }
                        disasm_free(ctx);
                        runs++;
                    }
                }
            }
        }
    }
    remove(proj_path);
    remove(in_path); remove(out_path); remove(json_path); remove(xj_path); remove(xh_path);
    for (size_t i = 0; i < sizeof(g_live) / sizeof(g_live[0]); i++) {
        if (g_live[i].base) {
            fprintf(stderr, "test_operand_at_end FAIL: an input buffer was not freed\n");
            failures++;
        }
    }
    if (g_asan_errors) {
        fprintf(stderr, "test_operand_at_end FAIL: %u AddressSanitizer report(s)\n",
                (unsigned)g_asan_errors);
        failures += (unsigned)g_asan_errors;
    }
    printf("test_operand_at_end: %u runs, %u failure(s)\n", runs, failures);
    lib65816_cleanup();
    return failures ? 1 : 0;
}
