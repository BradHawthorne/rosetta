/**
 * @file test_exec_omf_bridge.c
 * @brief Iteration 7 Tier 1: real OMF → sim bridge test
 *
 * First executable-correctness proof that goes through the actual
 * assembler.  CMake pre-assembles tests/fixtures/exec_minimal.s via
 * asmiigs; this test reads the resulting OMF, loads the code segment
 * into sim at $8000, runs it, and verifies the expected memory state.
 *
 * Complements test_exec_harness.c (hand-assembled byte tests) by
 * exercising the lib65816_sim_load_omf helper and confirming that
 * asmiigs-produced OMF data segments are loadable as-is for fixtures
 * that have no external or intersegment references.
 */

#include "lib65816_sim.h"
#include "lib65816_omf.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef OMF_FIXTURE_MINIMAL
#error "OMF_FIXTURE_MINIMAL must be defined by CMake"
#endif
#ifndef OMF_FIXTURE_JSL_SUB
#error "OMF_FIXTURE_JSL_SUB must be defined by CMake"
#endif

#define CHECK(x) do { \
    if (!(x)) { \
        fprintf(stderr, "FAILED at %s:%d: %s\n", __FILE__, __LINE__, #x); \
        exit(1); \
    } \
} while (0)

#define LOAD_ADDR 0x8000

/* Load an OMF fixture, reset sim, load segment, configure native mode,
 * run.  Returns the final ctx for caller inspection (caller destroys). */
static sim_context_t *run_fixture(const char *path, uint64_t cycle_limit) {
    omf_file_t *omf = omf_file_read(path);
    CHECK(omf != NULL);
    if (omf->has_error) {
        fprintf(stderr, "OMF parse error (%s): %s\n", path, omf->error);
        exit(1);
    }

    sim_context_t *ctx = lib65816_sim_create();
    CHECK(ctx != NULL);
    lib65816_sim_reset(ctx);

    uint32_t entry = 0;
    size_t loaded = lib65816_sim_load_omf(ctx, omf, LOAD_ADDR, &entry);
    CHECK(loaded > 0);
    printf("    loaded=%zu entry=$%X\n", loaded, entry);

    ctx->regs.e = false;
    ctx->regs.p = 0x00;
    ctx->regs.s = 0x01FF;
    ctx->regs.pc = (uint16_t)(LOAD_ADDR + entry);
    ctx->regs.pbr = 0x00;
    ctx->cycle_limit = cycle_limit;

    lib65816_sim_run(ctx);
    omf_file_free(omf);
    return ctx;
}

static void test_minimal(void) {
    printf("  minimal: ");
    fflush(stdout);
    sim_context_t *ctx = run_fixture(OMF_FIXTURE_MINIMAL, 200);
    CHECK(ctx->unknown_opcode == 0);
    CHECK(lib65816_sim_read16(ctx, 0x4000) == 0xBEEF);
    CHECK(ctx->regs.stopped);
    lib65816_sim_destroy(ctx);
    printf("OK\n");
}

static void test_jsl_sub(void) {
    printf("  jsl_sub: ");
    fflush(stdout);
    sim_context_t *ctx = run_fixture(OMF_FIXTURE_JSL_SUB, 500);
    if (ctx->unknown_opcode != 0) {
        fprintf(stderr, "\n    unknown opcode $%02X at $%06X\n",
                ctx->unknown_opcode, ctx->unknown_opcode_pc);
    }
    CHECK(ctx->unknown_opcode == 0);
    /* 5 + 3 = 8.  Sub wrote to $4000 via STA abs (DBR=0). */
    CHECK(lib65816_sim_read16(ctx, 0x4000) == 0x0008);
    CHECK(ctx->regs.stopped);
    CHECK(ctx->regs.s == 0x01FF);  /* stack balanced */
    lib65816_sim_destroy(ctx);
    printf("OK\n");
}

#ifdef OMF_FIXTURE_PCIIGS
/* End-to-end pciigs pipeline: Pascal source → pciigs → asmiigs
 * (multi-segment output) → sim bridge (loads all segments and
 * resolves intersegment refs).  Verifies r := 5 + 3 deposits $0008
 * in the global `r` cell, sweeping the loaded memory range. */
static void test_pciigs_add(void) {
    printf("  pciigs_add: ");
    fflush(stdout);
    sim_context_t *ctx = run_fixture(OMF_FIXTURE_PCIIGS, 2000);
    CHECK(ctx->unknown_opcode == 0);
    CHECK(ctx->regs.stopped);

    /* Byte-step sweep for $0008 — global `r` may be placed at an
     * odd address since asmiigs doesn't word-align DS directives in
     * the middle of a segment. */
    int found = 0;
    uint32_t found_addr = 0;
    for (uint32_t a = 0x8000; a < 0x8200; a++) {
        if (lib65816_sim_read16(ctx, a) == 0x0008) {
            found++;
            if (found == 1) found_addr = a;
        }
    }
    CHECK(found >= 1);
    lib65816_sim_destroy(ctx);
    printf("OK (r=$0008 at $%04X)\n", found_addr);
}
#endif

#ifdef OMF_FIXTURE_LINKED
/* linkiigs extern-ref test: two .s modules linked into a single
 * OMF segment.  linkiigs preserves extern_refs as EXPR records
 * (matching what GS/OS expects to resolve at load time); the sim
 * bridge resolves them against the segment's symbol records.
 * Without that resolution the JSL operand would stay zero and
 * execution would trap on bank 0. */
static void test_linked_extern(void) {
    printf("  linked_extern: ");
    fflush(stdout);
    sim_context_t *ctx = run_fixture(OMF_FIXTURE_LINKED, 500);
    if (ctx->unknown_opcode != 0) {
        fprintf(stderr, "\n    unknown opcode $%02X at $%06X\n",
                ctx->unknown_opcode, ctx->unknown_opcode_pc);
    }
    CHECK(ctx->unknown_opcode == 0);
    CHECK(ctx->regs.stopped);
    /* helper returns $CAFE in A; main STAs to $4000 then STPs. */
    CHECK(lib65816_sim_read16(ctx, 0x4000) == 0xCAFE);
    lib65816_sim_destroy(ctx);
    printf("OK\n");
}
#endif

#ifdef OMF_FIXTURE_CCIIGS
/* cciigs end-to-end pipeline mirror of the pciigs test.  Tiny C
 * program (`r = 5 + 3;`) compiled by cciigs, concat-assembled with
 * a wrapper that JSLs to `main`, executed in the sim.  Verifies r
 * contains 8 by sweeping the loaded memory range. */
static void test_cciigs_add(void) {
    printf("  cciigs_add: ");
    fflush(stdout);
    sim_context_t *ctx = run_fixture(OMF_FIXTURE_CCIIGS, 5000);
    if (ctx->unknown_opcode != 0) {
        fprintf(stderr, "\n    unknown opcode $%02X at $%06X\n",
                ctx->unknown_opcode, ctx->unknown_opcode_pc);
    }
    CHECK(ctx->unknown_opcode == 0);
    CHECK(ctx->regs.stopped);

    /* r == 0x600D ONLY if the int->long arg widening sign-extended -8 to the full
     * long -8 (the high word reached `check` as 0xFFFF, not stack garbage). */
    int found = 0;
    uint32_t found_addr = 0;
    for (uint32_t a = 0x8000; a < 0x8200; a++) {
        if (lib65816_sim_read16(ctx, a) == 0x600D) {
            found++;
            if (found == 1) found_addr = a;
        }
    }
    CHECK(found >= 1);
    lib65816_sim_destroy(ctx);
    printf("OK (r=$600D at $%04X)\n", found_addr);
}
#endif

/* Phase 11a — cciigs bit-field validation lives in offline codegen
 * inspection rather than a runtime fixture.  Bit-field write
 * sequences emit ~SHL16 / ~LSHR16 calls (right shift for the post-
 * write reload at sema.c:951), so a runtime fixture would need to
 * link against rt.s — not feasible with the bare cciigs wrapper.
 * The fix (cc_type_add_bit_member packing + parser look-ahead) is
 * verified via direct .s inspection: `struct {int a:4; int b:4; int c:8;}`
 * compiles to `DS 2` (was DS 6 pre-fix) with correct AND-masks
 * ($FFF0 / $FF0F / $00FF) and SHL counts (0 / 4 / 8) emitted at the
 * write sites.  See punch-list for the inspection details. */

/* Phase 4 — cciigs byref-struct ABI fixture intentionally NOT wired up.
 * Investigation this session showed:
 *   - Pre-existing: struct-by-value silently under-pushes (only 4
 *     bytes via PC_LOD LONG, even for larger structs).
 *   - A one-half fix (arg-push only) makes things worse because the
 *     receive-side address arithmetic assumes inline-struct semantics.
 *   - A full fix needs coordinated changes to: arg-push, receive-side
 *     param load, AST_MEMBER/SUBSCRIPT base-resolution, and the
 *     bare-metal wrapper's call-frame setup (which also has a 3-byte
 *     SP drift unrelated to structs).
 * Helper `cc_is_byref_struct` and a compile-time warning are in place
 * to surface the gap.  See AUDIT_FIX_PLAN Phase 4 for full design. */

#ifdef OMF_FIXTURE_CRT0
/* Full distribution layout: crt0 + pciigs's tiny program.  crt0 makes
 * three JSL $E10000 calls (TextStartUp/SANEStartUp/SANEShutDown — all
 * intercepted by the bank-$E1 trap) and one JSL $E100A8 (GS/OS dispatcher
 * — QuitGS, handled by the GS/OS-specific trap that stops the sim).
 * Verifies that production startup sequence runs to completion and the
 * pciigs computation deposits its result. */
static void test_crt0_pciigs(void) {
    printf("  crt0_pciigs: ");
    fflush(stdout);
    omf_file_t *omf = omf_file_read(OMF_FIXTURE_CRT0);
    CHECK(omf && !omf->has_error);

    sim_context_t *ctx = lib65816_sim_create();
    CHECK(ctx);
    lib65816_sim_reset(ctx);
    ctx->trap_bank_e1 = true;  /* enable toolbox + GS/OS trap */

    uint32_t entry = 0;
    size_t loaded = lib65816_sim_load_omf(ctx, omf, LOAD_ADDR, &entry);
    CHECK(loaded > 0);
    printf("    loaded=%zu entry=$%X\n", loaded, entry);

    ctx->regs.e = false;       /* native mode (matches XCE in crt0) */
    ctx->regs.p = 0x00;
    ctx->regs.s = 0x01FF;
    ctx->regs.pc = (uint16_t)(LOAD_ADDR + entry);
    ctx->regs.pbr = 0x00;
    ctx->cycle_limit = 5000;

    lib65816_sim_run(ctx);
    omf_file_free(omf);

    if (ctx->unknown_opcode != 0) {
        fprintf(stderr, "\n    unknown opcode $%02X at $%06X\n",
                ctx->unknown_opcode, ctx->unknown_opcode_pc);
    }
    CHECK(ctx->unknown_opcode == 0);
    CHECK(ctx->regs.stopped);
    /* QuitGS should be the last toolbox call (number $2029) */
    CHECK(ctx->last_tool_call == 0x2029);
    /* pciigs's tiny: r := 5+3 should have deposited $0008 somewhere. */
    int found = 0;
    for (uint32_t a = 0x8000; a < 0x8400; a++) {
        if (lib65816_sim_read16(ctx, a) == 0x0008) found++;
    }
    CHECK(found >= 1);
    /* Read the counter before the context is freed (ASan: use-after-free). */
    uint32_t calls = ctx->toolbox_call_count;
    lib65816_sim_destroy(ctx);
    printf("OK (toolbox calls=%u)\n", calls);
}
#endif

#ifdef OMF_FIXTURE_HELLO
/* Hello-world output capture: pciigs writeln('hello') compiled and
 * linked with crt0+rt, run with trap_bank_e1 capturing TextTools
 * WriteChar.
 *
 * Resolved chain (was "KNOWN BLOCKED"):
 *   - rt.s ~WriteString now wraps PHD/TCD/PLD around its body so DP
 *     points at this proc's _ptr/_len storage during the loop, not
 *     wherever the caller's DP happened to be (option (c)).
 *   - libcg emits 1-byte width (`I1'..'`) for the length-byte prefix
 *     and embedded non-printable chars, so Pascal-string layout is
 *     [length:1][char1:1]...[charN:1] as ~WriteString expects.
 *   - asmiigs scopes _-prefixed labels per segment but exempts ~MAIN
 *     so libcg's `_S0` (string constant in ~MAIN) is still resolved
 *     cross-segment from main's PROC. */
/* Helper: run a fixture through crt0+rt and return the captured output.
 * Caller must free *out_str (NULL on failure) and pass non-null buffers. */
static int run_runtime_fixture(const char *path, char *out_str, size_t out_cap,
                               uint32_t *toolbox_calls,
                               uint8_t *unk_op, uint32_t *unk_pc) {
    omf_file_t *omf = omf_file_read(path);
    if (!omf || omf->has_error) return -1;
    sim_context_t *ctx = lib65816_sim_create();
    if (!ctx) { omf_file_free(omf); return -1; }
    lib65816_sim_reset(ctx);
    ctx->trap_bank_e1 = true;
    uint32_t entry = 0;
    size_t loaded = lib65816_sim_load_omf(ctx, omf, LOAD_ADDR, &entry);
    if (!loaded) { omf_file_free(omf); lib65816_sim_destroy(ctx); return -1; }
    ctx->regs.e = false;
    ctx->regs.p = 0x00;
    ctx->regs.s = 0x01FF;
    ctx->regs.pc = (uint16_t)(LOAD_ADDR + entry);
    ctx->regs.pbr = 0x00;
    ctx->cycle_limit = 200000;
    lib65816_sim_run(ctx);
    omf_file_free(omf);
    /* `stopped` is also set when the cycle budget expires.  Treating that as
     * successful termination hid infinite loops as ordinary assertion
     * failures with empty output. */
    bool hit_cycle_limit = ctx->stop_reason == SIM_STOP_CYCLE_LIMIT;
    int rc = (ctx->unknown_opcode == 0 && ctx->regs.stopped &&
              (ctx->stop_reason == SIM_STOP_STP ||
               ctx->stop_reason == SIM_STOP_QUIT_GSOS ||
               ctx->stop_reason == SIM_STOP_BRK))
           ? 0 : -2;
    if (rc != 0 || (ctx->stop_reason == SIM_STOP_BRK &&
                    ctx->captured_output_len == 0)) {
        fprintf(stderr,
                "\n    simulator stopped: reason=%s cycles=%llu pc=$%02X:%04X "
                "sp=$%04X dp=$%04X%s\n",
                lib65816_sim_stop_reason_name(ctx->stop_reason),
                (unsigned long long)ctx->cycles, ctx->regs.pbr, ctx->regs.pc,
                (unsigned)ctx->regs.s, (unsigned)ctx->regs.dp,
                hit_cycle_limit ? " (budget exhausted)" : "");
    }
    if (out_str && out_cap > 0) {
        uint32_t n = ctx->captured_output_len;
        if (n >= out_cap) n = (uint32_t)out_cap - 1;
        memcpy(out_str, ctx->captured_output, n);
        out_str[n] = '\0';
    }
    if (toolbox_calls) *toolbox_calls = ctx->toolbox_call_count;
    if (unk_op) *unk_op = ctx->unknown_opcode;
    if (unk_pc) *unk_pc = ctx->unknown_opcode_pc;
    lib65816_sim_destroy(ctx);
    return rc;
}

#ifdef OMF_FIXTURE_WRITEW
/* Ledger PC-15: `write(x:w)` right-aligns in a field of w characters.  The
 * specifier used to be parsed, attached as fmt_width and then DROPPED -- the
 * runtime had no width-aware writer -- so this printed "[42][-7][12345]".
 * ISO 7185: a field narrower than the value is NOT truncated.
 * Expected: "[    42][   -7][12345]". */
static void test_writew_output(void) {
    printf("  writew_output: ");
    fflush(stdout);
    char captured[256] = {0};
    uint32_t tb_calls = 0;
    uint8_t unk_op = 0;
    uint32_t unk_pc = 0;
    int rc = run_runtime_fixture(OMF_FIXTURE_WRITEW, captured, sizeof(captured),
                                 &tb_calls, &unk_op, &unk_pc);
    if (rc != 0 || strstr(captured, "[    42][   -7][12345]") == NULL) {
        fprintf(stderr, "\n    rc=%d captured(%zu)=\"%s\"\n",
                rc, strlen(captured), captured);
    }
    CHECK(rc == 0);
    CHECK(strstr(captured, "[    42][   -7][12345]") != NULL);
    printf("OK (%s)\n", captured);
}
#endif

#ifdef OMF_FIXTURE_WRITEINT
/* Multi-function runtime exercise: write('ans=') + write(42) + writeln.
 * Verifies ~WriteString, ~WriteInt, and ~WriteLn all run end-to-end and
 * that segment-scoped `_loop`/`_done`/`_len` collisions across PROCs
 * don't break flow.  Expected captured output: "ans=42\r". */
static void test_writeint_output(void) {
    printf("  writeint_output: ");
    fflush(stdout);
    char captured[256] = {0};
    uint32_t tb_calls = 0;
    uint8_t unk_op = 0;
    uint32_t unk_pc = 0;
    int rc = run_runtime_fixture(OMF_FIXTURE_WRITEINT, captured, sizeof(captured),
                                 &tb_calls, &unk_op, &unk_pc);
    if (rc != 0) {
        fprintf(stderr, "\n    rc=%d captured(%zu)=\"", rc, strlen(captured));
        for (size_t i = 0; i < strlen(captured) && i < 32; i++) {
            unsigned char c = (unsigned char)captured[i];
            if (c >= 0x20 && c < 0x7F) fprintf(stderr, "%c", c);
            else fprintf(stderr, "\\x%02X", c);
        }
        fprintf(stderr, "\"\n    toolbox_calls=%u unknown_opcode=$%02X at $%06X\n",
                tb_calls, unk_op, unk_pc);
    }
    CHECK(rc == 0);
    CHECK(strstr(captured, "ans=42") != NULL);
    printf("OK (captured=\"%s\", toolbox=%u)\n", captured, tb_calls);
}
#endif

#ifdef OMF_FIXTURE_CHARSTATS
/* CHARSTATS Pascal port — exercises records.  Output should contain
 * lv=5, hp=28/32, ac=4 and the six attribute=value pairs. */
static void test_charstats_output(void) {
    printf("  charstats_output: ");
    fflush(stdout);
    char captured[2048] = {0};
    uint32_t tb_calls = 0;
    int rc = run_runtime_fixture(OMF_FIXTURE_CHARSTATS, captured, sizeof(captured),
                                 &tb_calls, NULL, NULL);
    CHECK(rc == 0);
    CHECK(strstr(captured, "lv=5") != NULL);
    CHECK(strstr(captured, "hp=28/32") != NULL);
    CHECK(strstr(captured, "str=14") != NULL);
    CHECK(strstr(captured, "luk=10") != NULL);
    printf("OK (%zu bytes)\n", strlen(captured));
}
#endif

#ifdef OMF_FIXTURE_CHARBYTE
/* 1-byte char scalar store/load must not clobber adjacent variables
 * (libcg PC_SRO/PC_STR/PC_LDO/PC_LOD byte path). Pre-fix the 16-bit
 * STA/LDA spilled into the neighbour, producing "A/0/1"; correct is
 * "A/99/5". */
static void test_charbyte_output(void) {
    printf("  charbyte_output: ");
    fflush(stdout);
    char captured[2048] = {0};
    uint32_t tb_calls = 0;
    uint8_t unk_op = 0;
    uint32_t unk_pc = 0;
    int rc = run_runtime_fixture(OMF_FIXTURE_CHARBYTE, captured, sizeof(captured),
                                 &tb_calls, &unk_op, &unk_pc);
    if (rc != 0 || strstr(captured, "A/99/5") == NULL) {
        fprintf(stderr, "\n    rc=%d captured(%zu)=\"%s\" unk=$%02X@%06X\n",
                rc, strlen(captured), captured, unk_op, unk_pc);
    }
    CHECK(rc == 0);
    CHECK(strstr(captured, "A/99/5") != NULL);
    printf("OK (%zu bytes)\n", strlen(captured));
}
#endif

#ifdef OMF_FIXTURE_CFLOW_C
/* cciigs leak-in-function regressions: for-loop, switch, pointer init,
 * and array decay inside a non-main function. Pre-fix any of these
 * corrupted the function's return; correct output is "15/22/60/5". */
static void test_cflow_c_output(void) {
    printf("  cflow_c_output: ");
    fflush(stdout);
    char captured[2048] = {0};
    uint32_t tb_calls = 0;
    uint8_t unk_op = 0;
    uint32_t unk_pc = 0;
    int rc = run_runtime_fixture(OMF_FIXTURE_CFLOW_C, captured, sizeof(captured),
                                 &tb_calls, &unk_op, &unk_pc);
    if (rc != 0 || strstr(captured, "15/22/60/5") == NULL) {
        fprintf(stderr, "\n    rc=%d captured(%zu)=\"%s\" unk=$%02X@%06X\n",
                rc, strlen(captured), captured, unk_op, unk_pc);
    }
    CHECK(rc == 0);
    CHECK(strstr(captured, "15/22/60/5") != NULL);
    printf("OK (%zu bytes)\n", strlen(captured));
}
#endif

#ifdef OMF_FIXTURE_CHARSTATS_C
/* CHARSTATS C port — same source structure as charstats.p, in C.
 * Pascal records → C structs.  Validates struct field codegen
 * through cciigs+libcg. */
static void test_charstats_c_output(void) {
    printf("  charstats_c_output: ");
    fflush(stdout);
    char captured[2048] = {0};
    uint32_t tb_calls = 0;
    int rc = run_runtime_fixture(OMF_FIXTURE_CHARSTATS_C, captured, sizeof(captured),
                                 &tb_calls, NULL, NULL);
    CHECK(rc == 0);
    CHECK(strstr(captured, "lv=5") != NULL);
    CHECK(strstr(captured, "hp=28/32") != NULL);
    CHECK(strstr(captured, "str=14") != NULL);
    CHECK(strstr(captured, "luk=10") != NULL);
    printf("OK (%zu bytes)\n", strlen(captured));
}
#endif

#ifdef OMF_FIXTURE_MULTIDIM
/* MultiDim: 2D array indexed in nested for-loops.  Wizardry uses
 * 2D PACKED ARRAY[0..19,0..19] for the maze; this exercises the
 * row-major index codegen.  Expected: "grid[2,3]=23\r". */
static void test_multidim_output(void) {
    printf("  multidim_output: ");
    fflush(stdout);
    char captured[2048] = {0};
    uint32_t tb_calls = 0;
    int rc = run_runtime_fixture(OMF_FIXTURE_MULTIDIM, captured, sizeof(captured),
                                 &tb_calls, NULL, NULL);
    if (rc != 0 || strstr(captured, "grid[2,3]=23") == NULL) {
        fprintf(stderr, "\n    rc=%d captured(%zu)=\"%s\" toolbox=%u\n",
                rc, strlen(captured), captured, tb_calls);
    }
    CHECK(rc == 0);
    CHECK(strstr(captured, "grid[2,3]=23") != NULL);
    printf("OK (%zu bytes)\n", strlen(captured));
}
#endif

#ifdef OMF_FIXTURE_NESTED
/* Nested procedures: `inner` contains `deepest`; `inner` body calls
 * `deepest`, which increments global `outer`.  Main calls `inner`
 * twice, so deepest runs twice.  Pre-fix: pciigs's process_block_decls
 * recursed into nested decls before emitting the parent body, which
 * left current_func = -1 and silently dropped the parent's call to
 * deepest.  Result: outer stays at 5.  Post-fix: outer = 7. */
static void test_nested_output(void) {
    printf("  nested_output: ");
    fflush(stdout);
    char captured[2048] = {0};
    uint32_t tb_calls = 0;
    int rc = run_runtime_fixture(OMF_FIXTURE_NESTED, captured, sizeof(captured),
                                 &tb_calls, NULL, NULL);
    CHECK(rc == 0);
    CHECK(strstr(captured, "outer=7") != NULL);
    printf("OK (%zu bytes)\n", strlen(captured));
}
#endif

#ifdef OMF_FIXTURE_LONGINT1
/* Longint mixed arithmetic and signed comparisons.
 * a=100000, b=5, c=a+b=100005.  a > 50000, c > 100000, a (=-1000000) < 0.
 * Expected: "c=100005,gt,gtL,neg\r" */
static void test_longint1_output(void) {
    printf("  longint1_output: ");
    fflush(stdout);
    char captured[2048] = {0};
    uint32_t tb_calls = 0;
    uint8_t unk_op = 0;
    uint32_t unk_pc = 0;
    int rc = run_runtime_fixture(OMF_FIXTURE_LONGINT1, captured, sizeof(captured),
                                 &tb_calls, &unk_op, &unk_pc);
    if (rc != 0 || strstr(captured, "c=100005,gt,gtL,neg") == NULL) {
        fprintf(stderr, "\n    rc=%d captured(%zu)=\"%s\" unk=$%02X@%06X\n",
                rc, strlen(captured), captured, unk_op, unk_pc);
    }
    CHECK(rc == 0);
    CHECK(strstr(captured, "c=100005,gt,gtL,neg") != NULL);
    printf("OK (%zu bytes)\n", strlen(captured));
}
#endif

#ifdef OMF_FIXTURE_REC_SET_OP
/* Set ops (union, diff) on record's set field.
 * st.flags := [3,5]; flags+= [9]; flags-= [3].  Final: {5, 9}.
 * Expected: "9Y,5Y,3N\r" */
static void test_rec_set_op_output(void) {
    printf("  rec_set_op_output: ");
    fflush(stdout);
    char captured[2048] = {0};
    uint32_t tb_calls = 0;
    uint8_t unk_op = 0;
    uint32_t unk_pc = 0;
    int rc = run_runtime_fixture(OMF_FIXTURE_REC_SET_OP, captured, sizeof(captured),
                                 &tb_calls, &unk_op, &unk_pc);
    if (rc != 0 || strstr(captured, "9Y,5Y,3N") == NULL) {
        fprintf(stderr, "\n    rc=%d captured(%zu)=\"%s\" unk=$%02X@%06X\n",
                rc, strlen(captured), captured, unk_op, unk_pc);
    }
    CHECK(rc == 0);
    CHECK(strstr(captured, "9Y,5Y,3N") != NULL);
    printf("OK (%zu bytes)\n", strlen(captured));
}
#endif

#ifdef OMF_FIXTURE_REC_NEST
/* Nested record: outer.inner.field. o.n=1, o.sub.a=42, o.sub.b=99.
 * Expected: "n=1,a=42,b=99\r" */
static void test_rec_nest_output(void) {
    printf("  rec_nest_output: ");
    fflush(stdout);
    char captured[2048] = {0};
    uint32_t tb_calls = 0;
    uint8_t unk_op = 0;
    uint32_t unk_pc = 0;
    int rc = run_runtime_fixture(OMF_FIXTURE_REC_NEST, captured, sizeof(captured),
                                 &tb_calls, &unk_op, &unk_pc);
    if (rc != 0 || strstr(captured, "n=1,a=42,b=99") == NULL) {
        fprintf(stderr, "\n    rc=%d captured(%zu)=\"%s\" unk=$%02X@%06X\n",
                rc, strlen(captured), captured, unk_op, unk_pc);
    }
    CHECK(rc == 0);
    CHECK(strstr(captured, "n=1,a=42,b=99") != NULL);
    printf("OK (%zu bytes)\n", strlen(captured));
}
#endif

#ifdef OMF_FIXTURE_BIGREC
/* Function returning a 6-byte record: make(7,11,13).
 * Returns Triple{a:7, b:11, c:13}.
 * Expected: "a=7,b=11,c=13\r" */
static void test_bigrec_output(void) {
    printf("  bigrec_output: ");
    fflush(stdout);
    char captured[2048] = {0};
    uint32_t tb_calls = 0;
    uint8_t unk_op = 0;
    uint32_t unk_pc = 0;
    int rc = run_runtime_fixture(OMF_FIXTURE_BIGREC, captured, sizeof(captured),
                                 &tb_calls, &unk_op, &unk_pc);
    if (rc != 0 || strstr(captured, "a=7,b=11,c=13") == NULL) {
        fprintf(stderr, "\n    rc=%d captured(%zu)=\"%s\" unk=$%02X@%06X\n",
                rc, strlen(captured), captured, unk_op, unk_pc);
    }
    CHECK(rc == 0);
    CHECK(strstr(captured, "a=7,b=11,c=13") != NULL);
    printf("OK (%zu bytes)\n", strlen(captured));
}
#endif

#ifdef OMF_FIXTURE_PROC_PARAM
/* Procedural parameter: apply(3, 4, add) and apply(3, 4, mul).
 * apply takes a function as its third arg and calls it indirectly.
 * Expected: "add=7,mul=12\r" */
static void test_proc_param_output(void) {
    printf("  proc_param_output: ");
    fflush(stdout);
    char captured[2048] = {0};
    uint32_t tb_calls = 0;
    uint8_t unk_op = 0;
    uint32_t unk_pc = 0;
    int rc = run_runtime_fixture(OMF_FIXTURE_PROC_PARAM, captured, sizeof(captured),
                                 &tb_calls, &unk_op, &unk_pc);
    if (rc != 0 || strstr(captured, "add=7,mul=12") == NULL) {
        fprintf(stderr, "\n    rc=%d captured(%zu)=\"%s\" unk=$%02X@%06X\n",
                rc, strlen(captured), captured, unk_op, unk_pc);
    }
    CHECK(rc == 0);
    CHECK(strstr(captured, "add=7,mul=12") != NULL);
    printf("OK (%zu bytes)\n", strlen(captured));
}
#endif

#ifdef OMF_FIXTURE_LINKLIST_FWD
/* Phase 10 — cross-decl forward type reference: `NodePtr = ^Node; Node = record … next: NodePtr end;`.
 * Pre-fix the parser fell back to `^integer` for the forward ref,
 * breaking field offsets and pointer arithmetic.
 * Post-fix the parser allocates a VOID placeholder for the forward
 * `^Node` ref; parse_type_decl's lookup_local check then reuses and
 * mutates the placeholder when Node is declared.
 * Expected: "sum=6\r" (1+2+3). */
static void test_linklist_fwd_output(void) {
    printf("  linklist_fwd_output: ");
    fflush(stdout);
    char captured[2048] = {0};
    uint32_t tb_calls = 0;
    uint8_t unk_op = 0;
    uint32_t unk_pc = 0;
    int rc = run_runtime_fixture(OMF_FIXTURE_LINKLIST_FWD, captured, sizeof(captured),
                                 &tb_calls, &unk_op, &unk_pc);
    if (rc != 0 || strstr(captured, "sum=6") == NULL) {
        fprintf(stderr, "\n    rc=%d captured(%zu)=\"%s\" unk=$%02X@%06X\n",
                rc, strlen(captured), captured, unk_op, unk_pc);
    }
    CHECK(rc == 0);
    CHECK(strstr(captured, "sum=6") != NULL);
    printf("OK (%zu bytes)\n", strlen(captured));
}
#endif

#ifdef OMF_FIXTURE_UNIT_IDENT
/* Phase 22 — UNIT as ordinary identifier.  Pre-fix the scanner
 * unconditionally reserved "unit" as PC_TOK_UNIT; any program using UNIT
 * as a parameter / variable / field name (a common UCSD idiom; Wizardry
 * V uses `FUNCTION DISK_FIND_FILE( UNIT: INTEGER; ...)` for example)
 * failed parse with `expected COLON (got UNIT)`.  Post-fix the parser
 * recognises UNIT contextually only at the top-level compilation-unit
 * header via current_text_is.  Expected output: "u=7 r=42\r". */
static void test_unit_ident_output(void) {
    printf("  unit_ident_output: ");
    fflush(stdout);
    char captured[2048] = {0};
    uint32_t tb_calls = 0;
    uint8_t unk_op = 0;
    uint32_t unk_pc = 0;
    int rc = run_runtime_fixture(OMF_FIXTURE_UNIT_IDENT, captured, sizeof(captured),
                                 &tb_calls, &unk_op, &unk_pc);
    if (rc != 0 || strstr(captured, "u=7") == NULL ||
        strstr(captured, "r=42") == NULL) {
        fprintf(stderr, "\n    rc=%d captured(%zu)=\"%s\" unk=$%02X@%06X\n",
                rc, strlen(captured), captured, unk_op, unk_pc);
    }
    CHECK(rc == 0);
    CHECK(strstr(captured, "u=7") != NULL);
    CHECK(strstr(captured, "r=42") != NULL);
    printf("OK (%zu bytes)\n", strlen(captured));
}
#endif

#ifdef OMF_FIXTURE_SEGINC
/* Phase 11 — $I include directive + SEGMENT PROCEDURE/FUNCTION
 * keyword acceptance.  The main reads a sibling `.inc` file via
 * {$I exec_seginc_body.inc}; the include defines `segment procedure
 * greet` (writes "incOK") and `segment function addsegf(x): integer`
 * (returns x+35).  Pre-fix the $I directive was silently ignored, so
 * the referenced names were undefined and the compile failed.  Also
 * exercises the UCSD nested case where SEGMENT IDENT appears at the
 * start of what looks like a VAR-decl group: parse_var_decl now
 * breaks when it sees SEGMENT IDENT followed by PROCEDURE/FUNCTION.
 * Expected: "incOK n=42\r". */
static void test_seginc_output(void) {
    printf("  seginc_output: ");
    fflush(stdout);
    char captured[2048] = {0};
    uint32_t tb_calls = 0;
    uint8_t unk_op = 0;
    uint32_t unk_pc = 0;
    int rc = run_runtime_fixture(OMF_FIXTURE_SEGINC, captured, sizeof(captured),
                                 &tb_calls, &unk_op, &unk_pc);
    if (rc != 0 || strstr(captured, "incOK") == NULL ||
        strstr(captured, "n=42") == NULL) {
        fprintf(stderr, "\n    rc=%d captured(%zu)=\"%s\" unk=$%02X@%06X\n",
                rc, strlen(captured), captured, unk_op, unk_pc);
    }
    CHECK(rc == 0);
    CHECK(strstr(captured, "incOK") != NULL);
    CHECK(strstr(captured, "n=42") != NULL);
    printf("OK (%zu bytes)\n", strlen(captured));
}
#endif

#ifdef OMF_FIXTURE_LABEL_SCOPE
/* Phase 7 — P7: per-procedure Pascal label scoping.  Two procs each
 * declare `label 100; goto 100`.  Pre-fix global label namespace meant
 * both `100`s resolved to the same codegen ID; second proc's goto
 * jumped into first proc's frame.  Expected: "p1A:p2B:p1A:\r" */
static void test_label_scope_output(void) {
    printf("  label_scope_output: ");
    fflush(stdout);
    char captured[2048] = {0};
    uint32_t tb_calls = 0;
    uint8_t unk_op = 0;
    uint32_t unk_pc = 0;
    int rc = run_runtime_fixture(OMF_FIXTURE_LABEL_SCOPE, captured, sizeof(captured),
                                 &tb_calls, &unk_op, &unk_pc);
    if (rc != 0 || strstr(captured, "p1A:p2B:p1A:") == NULL) {
        fprintf(stderr, "\n    rc=%d captured(%zu)=\"%s\" unk=$%02X@%06X\n",
                rc, strlen(captured), captured, unk_op, unk_pc);
    }
    CHECK(rc == 0);
    CHECK(strstr(captured, "p1A:p2B:p1A:") != NULL);
    printf("OK (%zu bytes)\n", strlen(captured));
}
#endif

#ifdef OMF_FIXTURE_WITH_MULTI
/* Phase 7 — P2: WITH-multi-designator field resolution.
 * `with rec1, rec2 do begin a := X; b := Y end` — `a` in rec1, `b` in
 * rec2.  Pre-fix BOTH writes used rec1's address as base, corrupting
 * memory and returning garbage on read.  Expected: "rec1.a=10,rec2.b=20\r" */
static void test_with_multi_output(void) {
    printf("  with_multi_output: ");
    fflush(stdout);
    char captured[2048] = {0};
    uint32_t tb_calls = 0;
    uint8_t unk_op = 0;
    uint32_t unk_pc = 0;
    int rc = run_runtime_fixture(OMF_FIXTURE_WITH_MULTI, captured, sizeof(captured),
                                 &tb_calls, &unk_op, &unk_pc);
    if (rc != 0 || strstr(captured, "rec1.a=10,rec2.b=20") == NULL) {
        fprintf(stderr, "\n    rc=%d captured(%zu)=\"%s\" unk=$%02X@%06X\n",
                rc, strlen(captured), captured, unk_op, unk_pc);
    }
    CHECK(rc == 0);
    CHECK(strstr(captured, "rec1.a=10,rec2.b=20") != NULL);
    printf("OK (%zu bytes)\n", strlen(captured));
}
#endif

#ifdef OMF_FIXTURE_SET_ENUM
/* Phase 6 — P3: set-of-enum constructor.  `s := [Mon, Wed, Fri]` —
 * pre-fix the IDENT-of-enum elements were silently skipped (SET_CTOR
 * only matched INT_LIT/CHAR_LIT), so the bitmap was 0 and `Mon in s`
 * always returned false.  Post-fix the IDENT-of-constant branch
 * resolves enum members via sym->const_value.
 * Expected: "MonY,TueN,WedY,ThuN,FriY\r" */
static void test_set_enum_output(void) {
    printf("  set_enum_output: ");
    fflush(stdout);
    char captured[2048] = {0};
    uint32_t tb_calls = 0;
    uint8_t unk_op = 0;
    uint32_t unk_pc = 0;
    int rc = run_runtime_fixture(OMF_FIXTURE_SET_ENUM, captured, sizeof(captured),
                                 &tb_calls, &unk_op, &unk_pc);
    if (rc != 0 || strstr(captured, "MonY,TueN,WedY,ThuN,FriY") == NULL) {
        fprintf(stderr, "\n    rc=%d captured(%zu)=\"%s\" unk=$%02X@%06X\n",
                rc, strlen(captured), captured, unk_op, unk_pc);
    }
    CHECK(rc == 0);
    CHECK(strstr(captured, "MonY,TueN,WedY,ThuN,FriY") != NULL);
    printf("OK (%zu bytes)\n", strlen(captured));
}
#endif

#ifdef OMF_FIXTURE_PROC_VAR
/* Phase 6 — P6: proc-typed variable assignment + indirect call.
 * `var f: IntFun; f := add; r := apply(1,2,f)` — pre-fix `f := add`
 * auto-called add (storing result instead of address), and apply read
 * only 2 of f's 4 bytes.  Post-fix: ASSIGN to proc-typed var pushes
 * address; IDENT-read of proc-typed var loads 4 bytes; CALL via
 * proc-typed VAR routes through ~CALLIND like proc-typed PARAM.
 * Expected: "add=7,mul=12\r" */
static void test_proc_var_output(void) {
    printf("  proc_var_output: ");
    fflush(stdout);
    char captured[2048] = {0};
    uint32_t tb_calls = 0;
    uint8_t unk_op = 0;
    uint32_t unk_pc = 0;
    int rc = run_runtime_fixture(OMF_FIXTURE_PROC_VAR, captured, sizeof(captured),
                                 &tb_calls, &unk_op, &unk_pc);
    if (rc != 0 || strstr(captured, "add=7,mul=12") == NULL) {
        fprintf(stderr, "\n    rc=%d captured(%zu)=\"%s\" unk=$%02X@%06X\n",
                rc, strlen(captured), captured, unk_op, unk_pc);
    }
    CHECK(rc == 0);
    CHECK(strstr(captured, "add=7,mul=12") != NULL);
    printf("OK (%zu bytes)\n", strlen(captured));
}
#endif

#ifdef OMF_FIXTURE_VARIANT_OVERLAY
/* Phase 5 — variant record arm overlay regression.  `case kind of 1:(i:integer);
 * 2:(c1,c2: char)` should overlay both arms at the same offset.  Writing
 * r.i = $4241 should make r.c1='A'($41), r.c2='B'($42).
 * Pre-fix: arms stacked sequentially, c1/c2 lived at offsets past i —
 * reads returned uninitialized garbage.
 * Expected: "AB\r" */
static void test_variant_overlay_output(void) {
    printf("  variant_overlay_output: ");
    fflush(stdout);
    char captured[2048] = {0};
    uint32_t tb_calls = 0;
    uint8_t unk_op = 0;
    uint32_t unk_pc = 0;
    int rc = run_runtime_fixture(OMF_FIXTURE_VARIANT_OVERLAY, captured, sizeof(captured),
                                 &tb_calls, &unk_op, &unk_pc);
    if (rc != 0 || strstr(captured, "AB") == NULL) {
        fprintf(stderr, "\n    rc=%d captured(%zu)=\"%s\" unk=$%02X@%06X\n",
                rc, strlen(captured), captured, unk_op, unk_pc);
    }
    CHECK(rc == 0);
    CHECK(strstr(captured, "AB") != NULL);
    printf("OK (%zu bytes)\n", strlen(captured));
}
#endif

#ifdef OMF_FIXTURE_UNIT_TYPE
/* Phase 3 — cross-unit TYPE/REC import.  Host program uses TypeUnit's
 * `TPoint = record x, y, z: integer end`; writes p.x=11, p.y=22, p.z=33;
 * reads each field back.  Pre-fix all three fields landed at the same
 * offset (=record size) because parser.c's REC handler called
 * pc_type_add_field with NULL ftype on top of an already-sized record,
 * so add_field's `offset = rec->size` captured the pre-existing size
 * and `rec->size += ftype ? ftype->size : 0` never grew it.
 * Expected: "x=11,y=22,z=33\r" */
static void test_unit_type_output(void) {
    printf("  unit_type_output: ");
    fflush(stdout);
    char captured[2048] = {0};
    uint32_t tb_calls = 0;
    uint8_t unk_op = 0;
    uint32_t unk_pc = 0;
    int rc = run_runtime_fixture(OMF_FIXTURE_UNIT_TYPE, captured, sizeof(captured),
                                 &tb_calls, &unk_op, &unk_pc);
    if (rc != 0 || strstr(captured, "x=11,y=22,z=33") == NULL) {
        fprintf(stderr, "\n    rc=%d captured(%zu)=\"%s\" unk=$%02X@%06X\n",
                rc, strlen(captured), captured, unk_op, unk_pc);
    }
    CHECK(rc == 0);
    CHECK(strstr(captured, "x=11,y=22,z=33") != NULL);
    printf("OK (%zu bytes)\n", strlen(captured));
}
#endif

#ifdef OMF_FIXTURE_STRING_OPS
/* Pascal string-ops regression for ~INSERT / ~DELETE / ~FILLCHAR /
 * ~MOVELEFT / ~MOVERIGHT wraps (Phase 1 batch 2) plus the ~INSERT
 * shift-loop byte-preservation fix.  Calls all 5 inside a procedure
 * with 300-byte stress frame to force non-zero DP.
 * Expected: "ins=heXYZllo,del=hlo,fill=AAAAA,ml=DCBA,mr=ABCD\r" */
static void test_string_ops_output(void) {
    printf("  string_ops_output: ");
    fflush(stdout);
    char captured[2048] = {0};
    uint32_t tb_calls = 0;
    uint8_t unk_op = 0;
    uint32_t unk_pc = 0;
    int rc = run_runtime_fixture(OMF_FIXTURE_STRING_OPS, captured, sizeof(captured),
                                 &tb_calls, &unk_op, &unk_pc);
    const char *expected = "ins=heXYZllo,del=hlo,fill=AAAAA,ml=DCBA,mr=ABCD";
    if (rc != 0 || strstr(captured, expected) == NULL) {
        fprintf(stderr, "\n    rc=%d captured(%zu)=\"%s\" unk=$%02X@%06X\n",
                rc, strlen(captured), captured, unk_op, unk_pc);
    }
    CHECK(rc == 0);
    CHECK(strstr(captured, expected) != NULL);
    printf("OK (%zu bytes)\n", strlen(captured));
}
#endif

#ifdef OMF_FIXTURE_DP_STRESS
/* DP-stress regression: deep procedure frame forces DP non-zero before
 * new() calls.  Pre-fix (crt0 not normalizing DP + ~malloc/~NEW relying
 * on a known DP), the [_handle] indirect-long DP-truncation collided
 * with frame memory, returning identical pointers from distinct new()s.
 * Expected: "a=11,b=22,c=33,distinct=1\r" */
static void test_dp_stress_output(void) {
    printf("  dp_stress_output: ");
    fflush(stdout);
    char captured[2048] = {0};
    uint32_t tb_calls = 0;
    uint8_t unk_op = 0;
    uint32_t unk_pc = 0;
    int rc = run_runtime_fixture(OMF_FIXTURE_DP_STRESS, captured, sizeof(captured),
                                 &tb_calls, &unk_op, &unk_pc);
    if (rc != 0 || strstr(captured, "a=11,b=22,c=33,distinct=1") == NULL) {
        fprintf(stderr, "\n    rc=%d captured(%zu)=\"%s\" unk=$%02X@%06X\n",
                rc, strlen(captured), captured, unk_op, unk_pc);
    }
    CHECK(rc == 0);
    CHECK(strstr(captured, "a=11,b=22,c=33,distinct=1") != NULL);
    printf("OK (%zu bytes)\n", strlen(captured));
}
#endif

#ifdef OMF_FIXTURE_PROC_PARAM_TD
/* Procedural parameter via TYPE alias: `type IntFun = function(a,b: integer): integer`.
 * apply(10, 4, add) and apply(10, 4, sub); op is declared `op: IntFun`.
 * Validates parse_type accepts FUNCTION as a type head and the alias is
 * ABI-compatible with the inline form.
 * Expected: "add=14,sub=6\r" */
static void test_proc_param_td_output(void) {
    printf("  proc_param_td_output: ");
    fflush(stdout);
    char captured[2048] = {0};
    uint32_t tb_calls = 0;
    uint8_t unk_op = 0;
    uint32_t unk_pc = 0;
    int rc = run_runtime_fixture(OMF_FIXTURE_PROC_PARAM_TD, captured, sizeof(captured),
                                 &tb_calls, &unk_op, &unk_pc);
    if (rc != 0 || strstr(captured, "add=14,sub=6") == NULL) {
        fprintf(stderr, "\n    rc=%d captured(%zu)=\"%s\" unk=$%02X@%06X\n",
                rc, strlen(captured), captured, unk_op, unk_pc);
    }
    CHECK(rc == 0);
    CHECK(strstr(captured, "add=14,sub=6") != NULL);
    printf("OK (%zu bytes)\n", strlen(captured));
}
#endif

#ifdef OMF_FIXTURE_UNIT_INIT
/* Unit with BEGIN ... END initialization block, called explicitly by host.
 * MyUnit_init sets counter := 100; bump increments; bump twice → counter=102.
 * Expected: "counter=102\r" */
static void test_unit_init_output(void) {
    printf("  unit_init_output: ");
    fflush(stdout);
    char captured[2048] = {0};
    uint32_t tb_calls = 0;
    uint8_t unk_op = 0;
    uint32_t unk_pc = 0;
    int rc = run_runtime_fixture(OMF_FIXTURE_UNIT_INIT, captured, sizeof(captured),
                                 &tb_calls, &unk_op, &unk_pc);
    if (rc != 0 || strstr(captured, "counter=102") == NULL) {
        fprintf(stderr, "\n    rc=%d captured(%zu)=\"%s\" unk=$%02X@%06X\n",
                rc, strlen(captured), captured, unk_op, unk_pc);
    }
    CHECK(rc == 0);
    CHECK(strstr(captured, "counter=102") != NULL);
    printf("OK (%zu bytes)\n", strlen(captured));
}
#endif

#ifdef OMF_FIXTURE_BIGREC_RECUR
/* Recursive function returning a 6-byte record.
 *   build(1) = (1,1,1)
 *   build(2) = (1+2, 1*2, 1+1) = (3,2,2)
 *   build(3) = (3+3, 2*2, 2+3) = (6,4,5)
 *   build(4) = (6+4, 4*2, 5+6) = (10,8,11)
 * Expected: "a=10,b=8,c=11\r" */
static void test_bigrec_recur_output(void) {
    printf("  bigrec_recur_output: ");
    fflush(stdout);
    char captured[2048] = {0};
    uint32_t tb_calls = 0;
    uint8_t unk_op = 0;
    uint32_t unk_pc = 0;
    int rc = run_runtime_fixture(OMF_FIXTURE_BIGREC_RECUR, captured, sizeof(captured),
                                 &tb_calls, &unk_op, &unk_pc);
    if (rc != 0 || strstr(captured, "a=10,b=8,c=11") == NULL) {
        fprintf(stderr, "\n    rc=%d captured(%zu)=\"%s\" unk=$%02X@%06X\n",
                rc, strlen(captured), captured, unk_op, unk_pc);
    }
    CHECK(rc == 0);
    CHECK(strstr(captured, "a=10,b=8,c=11") != NULL);
    printf("OK (%zu bytes)\n", strlen(captured));
}
#endif

#ifdef OMF_FIXTURE_PTR_REC
/* Pointer-to-record dereferenced field access: p^.val/p^.next.
 * After new(p), set p^.val=100, p^.next=200; new(q), q^.val=300, q^.next=400.
 * Then p^.val := p^.val + 1 = 101.
 * Expected: "p.v=100,p.n=200,q.v=300,q.n=400\rp.v2=101\r"
 *
 * Was: latent post-output crash — sim's tool trap didn't implement
 * FindHandle ($1A02), so ~DISPOSE's call to it left 8 bytes of junk
 * on the stack.  Two consecutive disposes compounded the leak past
 * the main epilogue's stack restoration, sending PC to data memory
 * ($00:9004) and triggering unknown opcode $04 (TSB dp).
 *
 * Fix: added FindHandle stub to the sim's tool trap (reverse-lookup
 * pointer→handle from the heap stub's bump-allocated table).  The
 * rc check is now tight again. */
static void test_ptr_rec_output(void) {
    printf("  ptr_rec_output: ");
    fflush(stdout);
    char captured[2048] = {0};
    uint32_t tb_calls = 0;
    uint8_t unk_op = 0;
    uint32_t unk_pc = 0;
    int rc = run_runtime_fixture(OMF_FIXTURE_PTR_REC, captured, sizeof(captured),
                                 &tb_calls, &unk_op, &unk_pc);
    if (rc != 0 ||
        strstr(captured, "p.v=100,p.n=200,q.v=300,q.n=400") == NULL ||
        strstr(captured, "p.v2=101") == NULL) {
        fprintf(stderr, "\n    rc=%d captured(%zu)=\"%s\" unk=$%02X@%06X\n",
                rc, strlen(captured), captured, unk_op, unk_pc);
    }
    CHECK(rc == 0);
    CHECK(strstr(captured, "p.v=100,p.n=200,q.v=300,q.n=400") != NULL);
    CHECK(strstr(captured, "p.v2=101") != NULL);
    printf("OK (%zu bytes)\n", strlen(captured));
}
#endif

#ifdef OMF_FIXTURE_BIGREC_ARR
/* Function returning record-with-array-field: fillStats(5) sets count=5
 * and items[1..5] = i*i.  st.items[3]=9, st.items[5]=25.
 * Expected: "n=5,i3=9,i5=25\r" */
static void test_bigrec_arr_output(void) {
    printf("  bigrec_arr_output: ");
    fflush(stdout);
    char captured[2048] = {0};
    uint32_t tb_calls = 0;
    uint8_t unk_op = 0;
    uint32_t unk_pc = 0;
    int rc = run_runtime_fixture(OMF_FIXTURE_BIGREC_ARR, captured, sizeof(captured),
                                 &tb_calls, &unk_op, &unk_pc);
    if (rc != 0 || strstr(captured, "n=5,i3=9,i5=25") == NULL) {
        fprintf(stderr, "\n    rc=%d captured(%zu)=\"%s\" unk=$%02X@%06X\n",
                rc, strlen(captured), captured, unk_op, unk_pc);
    }
    CHECK(rc == 0);
    CHECK(strstr(captured, "n=5,i3=9,i5=25") != NULL);
    printf("OK (%zu bytes)\n", strlen(captured));
}
#endif

#ifdef OMF_FIXTURE_BIGREC_CHAIN
/* Big-record return + VAR param mutation + value param read.
 * makeBox(2,3,4) returns {2,3,4}; volume = 24; doubleBox doubles all
 * fields via VAR; volume = 192.
 * Expected: "w=2,v=24,w2=4,v2=192\r" */
static void test_bigrec_chain_output(void) {
    printf("  bigrec_chain_output: ");
    fflush(stdout);
    char captured[2048] = {0};
    uint32_t tb_calls = 0;
    uint8_t unk_op = 0;
    uint32_t unk_pc = 0;
    int rc = run_runtime_fixture(OMF_FIXTURE_BIGREC_CHAIN, captured, sizeof(captured),
                                 &tb_calls, &unk_op, &unk_pc);
    if (rc != 0 || strstr(captured, "w=2,v=24,w2=4,v2=192") == NULL) {
        fprintf(stderr, "\n    rc=%d captured(%zu)=\"%s\" unk=$%02X@%06X\n",
                rc, strlen(captured), captured, unk_op, unk_pc);
    }
    CHECK(rc == 0);
    CHECK(strstr(captured, "w=2,v=24,w2=4,v2=192") != NULL);
    printf("OK (%zu bytes)\n", strlen(captured));
}
#endif

#ifdef OMF_FIXTURE_BIGREC_STR
/* Function returning record-with-string-field: makePerson(42, 'alice').
 * Returns Person{age:42, name:'alice'}.
 * Expected: "age=42,name=alice\r" */
static void test_bigrec_str_output(void) {
    printf("  bigrec_str_output: ");
    fflush(stdout);
    char captured[2048] = {0};
    uint32_t tb_calls = 0;
    uint8_t unk_op = 0;
    uint32_t unk_pc = 0;
    int rc = run_runtime_fixture(OMF_FIXTURE_BIGREC_STR, captured, sizeof(captured),
                                 &tb_calls, &unk_op, &unk_pc);
    if (rc != 0 || strstr(captured, "age=42,name=alice") == NULL) {
        fprintf(stderr, "\n    rc=%d captured(%zu)=\"%s\" unk=$%02X@%06X\n",
                rc, strlen(captured), captured, unk_op, unk_pc);
    }
    CHECK(rc == 0);
    CHECK(strstr(captured, "age=42,name=alice") != NULL);
    printf("OK (%zu bytes)\n", strlen(captured));
}
#endif

#ifdef OMF_FIXTURE_ARR_REC_NEST
/* Array of record-with-nested-record: bag[i].sub.a access.
 * bag[2].tag = 20, bag[3].sub.a = 300, bag[1].sub.b = 1000.
 * Expected: "t2=20,a3=300,b1=1000\r" */
static void test_arr_rec_nest_output(void) {
    printf("  arr_rec_nest_output: ");
    fflush(stdout);
    char captured[2048] = {0};
    uint32_t tb_calls = 0;
    uint8_t unk_op = 0;
    uint32_t unk_pc = 0;
    int rc = run_runtime_fixture(OMF_FIXTURE_ARR_REC_NEST, captured, sizeof(captured),
                                 &tb_calls, &unk_op, &unk_pc);
    if (rc != 0 || strstr(captured, "t2=20,a3=300,b1=1000") == NULL) {
        fprintf(stderr, "\n    rc=%d captured(%zu)=\"%s\" unk=$%02X@%06X\n",
                rc, strlen(captured), captured, unk_op, unk_pc);
    }
    CHECK(rc == 0);
    CHECK(strstr(captured, "t2=20,a3=300,b1=1000") != NULL);
    printf("OK (%zu bytes)\n", strlen(captured));
}
#endif

#ifdef OMF_FIXTURE_SET_VAL
/* SET passed by value: has5(s) tests `5 in s`.
 * Expected: "5Y,5N2\r" */
static void test_set_val_output(void) {
    printf("  set_val_output: ");
    fflush(stdout);
    char captured[2048] = {0};
    uint32_t tb_calls = 0;
    uint8_t unk_op = 0;
    uint32_t unk_pc = 0;
    int rc = run_runtime_fixture(OMF_FIXTURE_SET_VAL, captured, sizeof(captured),
                                 &tb_calls, &unk_op, &unk_pc);
    if (rc != 0 || strstr(captured, "5Y,5N2") == NULL) {
        fprintf(stderr, "\n    rc=%d captured(%zu)=\"%s\" unk=$%02X@%06X\n",
                rc, strlen(captured), captured, unk_op, unk_pc);
    }
    CHECK(rc == 0);
    CHECK(strstr(captured, "5Y,5N2") != NULL);
    printf("OK (%zu bytes)\n", strlen(captured));
}
#endif

#ifdef OMF_FIXTURE_FUNC_SET
/* Function returning a SET literal {0,2,4,6,8}; check 4 in / 5 in.
 * Expected: "4Y,5N\r" */
static void test_func_set_output(void) {
    printf("  func_set_output: ");
    fflush(stdout);
    char captured[2048] = {0};
    uint32_t tb_calls = 0;
    uint8_t unk_op = 0;
    uint32_t unk_pc = 0;
    int rc = run_runtime_fixture(OMF_FIXTURE_FUNC_SET, captured, sizeof(captured),
                                 &tb_calls, &unk_op, &unk_pc);
    if (rc != 0 || strstr(captured, "4Y,5N") == NULL) {
        fprintf(stderr, "\n    rc=%d captured(%zu)=\"%s\" unk=$%02X@%06X\n",
                rc, strlen(captured), captured, unk_op, unk_pc);
    }
    CHECK(rc == 0);
    CHECK(strstr(captured, "4Y,5N") != NULL);
    printf("OK (%zu bytes)\n", strlen(captured));
}
#endif

#ifdef OMF_FIXTURE_REC_SET
/* SET as a record field: assign st.f := [3,5,9], test membership.
 * Expected: "pos=7,has5=Y,has4=N\r" */
static void test_rec_set_output(void) {
    printf("  rec_set_output: ");
    fflush(stdout);
    char captured[2048] = {0};
    uint32_t tb_calls = 0;
    uint8_t unk_op = 0;
    uint32_t unk_pc = 0;
    int rc = run_runtime_fixture(OMF_FIXTURE_REC_SET, captured, sizeof(captured),
                                 &tb_calls, &unk_op, &unk_pc);
    if (rc != 0 || strstr(captured, "pos=7,has5=Y,has4=N") == NULL) {
        fprintf(stderr, "\n    rc=%d captured(%zu)=\"%s\" unk=$%02X@%06X\n",
                rc, strlen(captured), captured, unk_op, unk_pc);
    }
    CHECK(rc == 0);
    CHECK(strstr(captured, "pos=7,has5=Y,has4=N") != NULL);
    printf("OK (%zu bytes)\n", strlen(captured));
}
#endif

#ifdef OMF_FIXTURE_SET_VAR
/* SET passed as VAR — procedure adds vowels via union.
 * Initial s = {x, y}.  After add_vowels: s = {x, y, a, e, i, o, u}.
 * Tests: 'a' in s = yes, 'x' in s = yes, 'z' in s = no.
 * Expected: "a-yes x-yes z-no\r" */
static void test_set_var_output(void) {
    printf("  set_var_output: ");
    fflush(stdout);
    char captured[2048] = {0};
    uint32_t tb_calls = 0;
    uint8_t unk_op = 0;
    uint32_t unk_pc = 0;
    int rc = run_runtime_fixture(OMF_FIXTURE_SET_VAR, captured, sizeof(captured),
                                 &tb_calls, &unk_op, &unk_pc);
    if (rc != 0 || strstr(captured, "a-yes x-yes z-no") == NULL) {
        fprintf(stderr, "\n    rc=%d captured(%zu)=\"%s\" unk=$%02X@%06X\n",
                rc, strlen(captured), captured, unk_op, unk_pc);
    }
    CHECK(rc == 0);
    CHECK(strstr(captured, "a-yes x-yes z-no") != NULL);
    printf("OK (%zu bytes)\n", strlen(captured));
}
#endif

#ifdef OMF_FIXTURE_WITH_STR
/* WITH statement on record with string field.  name and hp accessed
 * via WITH context.  Expected: "fred/42\r" */
static void test_with_str_output(void) {
    printf("  with_str_output: ");
    fflush(stdout);
    char captured[2048] = {0};
    uint32_t tb_calls = 0;
    uint8_t unk_op = 0;
    uint32_t unk_pc = 0;
    int rc = run_runtime_fixture(OMF_FIXTURE_WITH_STR, captured, sizeof(captured),
                                 &tb_calls, &unk_op, &unk_pc);
    if (rc != 0 || strstr(captured, "fred/42") == NULL) {
        fprintf(stderr, "\n    rc=%d captured(%zu)=\"%s\" unk=$%02X@%06X\n",
                rc, strlen(captured), captured, unk_op, unk_pc);
    }
    CHECK(rc == 0);
    CHECK(strstr(captured, "fred/42") != NULL);
    printf("OK (%zu bytes)\n", strlen(captured));
}
#endif

#ifdef OMF_FIXTURE_ARR_REC_STR
/* Array of records with string field: party of heroes.
 * Expected: "fred:10 wilma:20 barney:15 \r" */
static void test_arr_rec_str_output(void) {
    printf("  arr_rec_str_output: ");
    fflush(stdout);
    char captured[2048] = {0};
    uint32_t tb_calls = 0;
    uint8_t unk_op = 0;
    uint32_t unk_pc = 0;
    int rc = run_runtime_fixture(OMF_FIXTURE_ARR_REC_STR, captured, sizeof(captured),
                                 &tb_calls, &unk_op, &unk_pc);
    if (rc != 0 || strstr(captured, "fred:10 wilma:20 barney:15") == NULL) {
        fprintf(stderr, "\n    rc=%d captured(%zu)=\"%s\" unk=$%02X@%06X\n",
                rc, strlen(captured), captured, unk_op, unk_pc);
    }
    CHECK(rc == 0);
    CHECK(strstr(captured, "fred:10 wilma:20 barney:15") != NULL);
    printf("OK (%zu bytes)\n", strlen(captured));
}
#endif

#ifdef OMF_FIXTURE_PTR_STR
/* Pointer to string: p := @s; writeln(p^).
 * Expected: "hello world\r" */
static void test_ptr_str_output(void) {
    printf("  ptr_str_output: ");
    fflush(stdout);
    char captured[2048] = {0};
    uint32_t tb_calls = 0;
    uint8_t unk_op = 0;
    uint32_t unk_pc = 0;
    int rc = run_runtime_fixture(OMF_FIXTURE_PTR_STR, captured, sizeof(captured),
                                 &tb_calls, &unk_op, &unk_pc);
    if (rc != 0 || strstr(captured, "hello world") == NULL) {
        fprintf(stderr, "\n    rc=%d captured(%zu)=\"%s\" unk=$%02X@%06X\n",
                rc, strlen(captured), captured, unk_op, unk_pc);
    }
    CHECK(rc == 0);
    CHECK(strstr(captured, "hello world") != NULL);
    printf("OK (%zu bytes)\n", strlen(captured));
}
#endif

#ifdef OMF_FIXTURE_ARR_STR
/* Array of string[10]: assign, iterate, write each element.
 * Expected: "alice bob carol \r" */
static void test_arr_str_output(void) {
    printf("  arr_str_output: ");
    fflush(stdout);
    char captured[2048] = {0};
    uint32_t tb_calls = 0;
    uint8_t unk_op = 0;
    uint32_t unk_pc = 0;
    int rc = run_runtime_fixture(OMF_FIXTURE_ARR_STR, captured, sizeof(captured),
                                 &tb_calls, &unk_op, &unk_pc);
    if (rc != 0 || strstr(captured, "alice bob carol") == NULL) {
        fprintf(stderr, "\n    rc=%d captured(%zu)=\"%s\" unk=$%02X@%06X\n",
                rc, strlen(captured), captured, unk_op, unk_pc);
    }
    CHECK(rc == 0);
    CHECK(strstr(captured, "alice bob carol") != NULL);
    printf("OK (%zu bytes)\n", strlen(captured));
}
#endif

#ifdef OMF_FIXTURE_REC_STR
/* Record with string field, init/show via VAR-param.
 * Expected: "Fred/42\r" */
static void test_rec_str_output(void) {
    printf("  rec_str_output: ");
    fflush(stdout);
    char captured[2048] = {0};
    uint32_t tb_calls = 0;
    uint8_t unk_op = 0;
    uint32_t unk_pc = 0;
    int rc = run_runtime_fixture(OMF_FIXTURE_REC_STR, captured, sizeof(captured),
                                 &tb_calls, &unk_op, &unk_pc);
    if (rc != 0 || strstr(captured, "Fred/42") == NULL) {
        fprintf(stderr, "\n    rc=%d captured(%zu)=\"%s\" unk=$%02X@%06X\n",
                rc, strlen(captured), captured, unk_op, unk_pc);
    }
    CHECK(rc == 0);
    CHECK(strstr(captured, "Fred/42") != NULL);
    printf("OK (%zu bytes)\n", strlen(captured));
}
#endif

#ifdef OMF_FIXTURE_STROPS1
/* Combined string ops: double_str(s) returns s+s (concat); len_of(s)
 * returns length(s).  Tests that two string-param functions chain.
 * Expected: "b=abcabc,n=6\r" */
static void test_strops1_output(void) {
    printf("  strops1_output: ");
    fflush(stdout);
    char captured[2048] = {0};
    uint32_t tb_calls = 0;
    uint8_t unk_op = 0;
    uint32_t unk_pc = 0;
    int rc = run_runtime_fixture(OMF_FIXTURE_STROPS1, captured, sizeof(captured),
                                 &tb_calls, &unk_op, &unk_pc);
    if (rc != 0 || strstr(captured, "b=abcabc,n=6") == NULL) {
        fprintf(stderr, "\n    rc=%d captured(%zu)=\"%s\" unk=$%02X@%06X\n",
                rc, strlen(captured), captured, unk_op, unk_pc);
    }
    CHECK(rc == 0);
    CHECK(strstr(captured, "b=abcabc,n=6") != NULL);
    printf("OK (%zu bytes)\n", strlen(captured));
}
#endif

#ifdef OMF_FIXTURE_FUNCSTR4
/* funcstr4: function returns its string param directly. */
static void test_funcstr4_output(void) {
    printf("  funcstr4_output: ");
    fflush(stdout);
    char captured[2048] = {0};
    uint32_t tb_calls = 0;
    uint8_t unk_op = 0;
    uint32_t unk_pc = 0;
    int rc = run_runtime_fixture(OMF_FIXTURE_FUNCSTR4, captured, sizeof(captured),
                                 &tb_calls, &unk_op, &unk_pc);
    if (rc != 0 || strstr(captured, "there") == NULL) {
        fprintf(stderr, "\n    rc=%d captured(%zu)=\"%s\" unk=$%02X@%06X\n",
                rc, strlen(captured), captured, unk_op, unk_pc);
    }
    CHECK(rc == 0);
    CHECK(strstr(captured, "there") != NULL);
    printf("OK (%zu bytes)\n", strlen(captured));
}
#endif

#ifdef OMF_FIXTURE_FUNCSTR3
/* funcstr3: function returns concat of two literals (no params). */
static void test_funcstr3_output(void) {
    printf("  funcstr3_output: ");
    fflush(stdout);
    char captured[2048] = {0};
    uint32_t tb_calls = 0;
    uint8_t unk_op = 0;
    uint32_t unk_pc = 0;
    int rc = run_runtime_fixture(OMF_FIXTURE_FUNCSTR3, captured, sizeof(captured),
                                 &tb_calls, &unk_op, &unk_pc);
    if (rc != 0 || strstr(captured, "hi there") == NULL) {
        fprintf(stderr, "\n    rc=%d captured(%zu)=\"%s\" unk=$%02X@%06X\n",
                rc, strlen(captured), captured, unk_op, unk_pc);
    }
    CHECK(rc == 0);
    CHECK(strstr(captured, "hi there") != NULL);
    printf("OK (%zu bytes)\n", strlen(captured));
}
#endif

#ifdef OMF_FIXTURE_FUNCSTR2
/* funcstr2: function returns string literal directly (no concat). */
static void test_funcstr2_output(void) {
    printf("  funcstr2_output: ");
    fflush(stdout);
    char captured[2048] = {0};
    uint32_t tb_calls = 0;
    uint8_t unk_op = 0;
    uint32_t unk_pc = 0;
    int rc = run_runtime_fixture(OMF_FIXTURE_FUNCSTR2, captured, sizeof(captured),
                                 &tb_calls, &unk_op, &unk_pc);
    if (rc != 0 || strstr(captured, "hello") == NULL) {
        fprintf(stderr, "\n    rc=%d captured(%zu)=\"%s\" unk=$%02X@%06X\n",
                rc, strlen(captured), captured, unk_op, unk_pc);
    }
    CHECK(rc == 0);
    CHECK(strstr(captured, "hello") != NULL);
    printf("OK (%zu bytes)\n", strlen(captured));
}
#endif

#ifdef OMF_FIXTURE_CONCAT1
/* String concat: s := 'hi ' + 'there' = 'hi there'. */
static void test_concat1_output(void) {
    printf("  concat1_output: ");
    fflush(stdout);
    char captured[2048] = {0};
    uint32_t tb_calls = 0;
    uint8_t unk_op = 0;
    uint32_t unk_pc = 0;
    int rc = run_runtime_fixture(OMF_FIXTURE_CONCAT1, captured, sizeof(captured),
                                 &tb_calls, &unk_op, &unk_pc);
    if (rc != 0 || strstr(captured, "hi there") == NULL) {
        fprintf(stderr, "\n    rc=%d captured(%zu)=\"%s\" unk=$%02X@%06X\n",
                rc, strlen(captured), captured, unk_op, unk_pc);
    }
    CHECK(rc == 0);
    CHECK(strstr(captured, "hi there") != NULL);
    printf("OK (%zu bytes)\n", strlen(captured));
}
#endif

#ifdef OMF_FIXTURE_FUNCSTR
/* Function returning string: greet('there') = 'hi there'. */
static void test_funcstr_output(void) {
    printf("  funcstr_output: ");
    fflush(stdout);
    char captured[2048] = {0};
    uint32_t tb_calls = 0;
    uint8_t unk_op = 0;
    uint32_t unk_pc = 0;
    int rc = run_runtime_fixture(OMF_FIXTURE_FUNCSTR, captured, sizeof(captured),
                                 &tb_calls, &unk_op, &unk_pc);
    if (rc != 0 || strstr(captured, "hi there") == NULL) {
        fprintf(stderr, "\n    rc=%d captured(%zu)=\"%s\" unk=$%02X@%06X\n",
                rc, strlen(captured), captured, unk_op, unk_pc);
    }
    CHECK(rc == 0);
    CHECK(strstr(captured, "hi there") != NULL);
    printf("OK (%zu bytes)\n", strlen(captured));
}
#endif

#ifdef OMF_FIXTURE_NEGCONST
/* Negative consts + arithmetic edge cases.
 * NEG = -100; x = NEG + 50 = -50.  d = 100 div 3 = 33.
 * m = 14 mod 4 = 2.  a = abs(-42) = 42.
 * Expected: "x=-50,d=33,m=2,a=42\r" */
static void test_negconst_output(void) {
    printf("  negconst_output: ");
    fflush(stdout);
    char captured[2048] = {0};
    uint32_t tb_calls = 0;
    uint8_t unk_op = 0;
    uint32_t unk_pc = 0;
    int rc = run_runtime_fixture(OMF_FIXTURE_NEGCONST, captured, sizeof(captured),
                                 &tb_calls, &unk_op, &unk_pc);
    if (rc != 0 || strstr(captured, "x=-50,d=33,m=2,a=42") == NULL) {
        fprintf(stderr, "\n    rc=%d captured(%zu)=\"%s\" unk=$%02X@%06X\n",
                rc, strlen(captured), captured, unk_op, unk_pc);
    }
    CHECK(rc == 0);
    CHECK(strstr(captured, "x=-50,d=33,m=2,a=42") != NULL);
    printf("OK (%zu bytes)\n", strlen(captured));
}
#endif

#ifdef OMF_FIXTURE_STRPARM2
/* Simple by-value string param: show(t: string) calls length() and write(t).
 * Expected: "len=2,[hi]\rlen=4,[test]\r" */
static void test_strparm2_output(void) {
    printf("  strparm2_output: ");
    fflush(stdout);
    char captured[2048] = {0};
    uint32_t tb_calls = 0;
    uint8_t unk_op = 0;
    uint32_t unk_pc = 0;
    int rc = run_runtime_fixture(OMF_FIXTURE_STRPARM2, captured, sizeof(captured),
                                 &tb_calls, &unk_op, &unk_pc);
    if (rc != 0 ||
        strstr(captured, "len=2,[hi]") == NULL ||
        strstr(captured, "len=4,[test]") == NULL) {
        fprintf(stderr, "\n    rc=%d captured(%zu)=\"%s\" unk=$%02X@%06X\n",
                rc, strlen(captured), captured, unk_op, unk_pc);
    }
    CHECK(rc == 0);
    CHECK(strstr(captured, "len=2,[hi]") != NULL);
    CHECK(strstr(captured, "len=4,[test]") != NULL);
    printf("OK (%zu bytes)\n", strlen(captured));
}
#endif

#ifdef OMF_FIXTURE_STRPARM
/* String parameters: by-value (reverse_into copies src) and by-var
 * (upper_inplace mutates caller's buffer).  Expected: "HELLO,olleh\r" */
static void test_strparm_output(void) {
    printf("  strparm_output: ");
    fflush(stdout);
    char captured[2048] = {0};
    uint32_t tb_calls = 0;
    uint8_t unk_op = 0;
    uint32_t unk_pc = 0;
    int rc = run_runtime_fixture(OMF_FIXTURE_STRPARM, captured, sizeof(captured),
                                 &tb_calls, &unk_op, &unk_pc);
    if (rc != 0 || strstr(captured, "HELLO,olleh") == NULL) {
        fprintf(stderr, "\n    rc=%d captured(%zu)=\"%s\" unk=$%02X@%06X\n",
                rc, strlen(captured), captured, unk_op, unk_pc);
    }
    CHECK(rc == 0);
    CHECK(strstr(captured, "HELLO,olleh") != NULL);
    printf("OK (%zu bytes)\n", strlen(captured));
}
#endif

#ifdef OMF_FIXTURE_FUNCREC
/* Function returning a record: makept(3,4) returns Point{3,4}.
 * Expected: "x=3,y=4\r" */
static void test_funcrec_output(void) {
    printf("  funcrec_output: ");
    fflush(stdout);
    char captured[2048] = {0};
    uint32_t tb_calls = 0;
    uint8_t unk_op = 0;
    uint32_t unk_pc = 0;
    int rc = run_runtime_fixture(OMF_FIXTURE_FUNCREC, captured, sizeof(captured),
                                 &tb_calls, &unk_op, &unk_pc);
    if (rc != 0 || strstr(captured, "x=3,y=4") == NULL) {
        fprintf(stderr, "\n    rc=%d captured(%zu)=\"%s\" unk=$%02X@%06X\n",
                rc, strlen(captured), captured, unk_op, unk_pc);
    }
    CHECK(rc == 0);
    CHECK(strstr(captured, "x=3,y=4") != NULL);
    printf("OK (%zu bytes)\n", strlen(captured));
}
#endif

#ifdef OMF_FIXTURE_VARIANT1
/* Variant record: tagged union with int / char branches.
 * Sets v.k=KInt, v.i=42, prints; then v.k=KChar, v.c='X', prints.
 * Expected: "i=42,c=X\r" */
static void test_variant1_output(void) {
    printf("  variant1_output: ");
    fflush(stdout);
    char captured[2048] = {0};
    uint32_t tb_calls = 0;
    uint8_t unk_op = 0;
    uint32_t unk_pc = 0;
    int rc = run_runtime_fixture(OMF_FIXTURE_VARIANT1, captured, sizeof(captured),
                                 &tb_calls, &unk_op, &unk_pc);
    if (rc != 0 || strstr(captured, "i=42,c=X") == NULL) {
        fprintf(stderr, "\n    rc=%d captured(%zu)=\"%s\" unk=$%02X@%06X\n",
                rc, strlen(captured), captured, unk_op, unk_pc);
    }
    CHECK(rc == 0);
    CHECK(strstr(captured, "i=42,c=X") != NULL);
    printf("OK (%zu bytes)\n", strlen(captured));
}
#endif

#ifdef OMF_FIXTURE_FORCHAR
/* FOR with char loop variable: for c := 'A' to 'F' do write(c).
 * Expected: "ABCDEF\r" */
static void test_forchar_output(void) {
    printf("  forchar_output: ");
    fflush(stdout);
    char captured[2048] = {0};
    uint32_t tb_calls = 0;
    uint8_t unk_op = 0;
    uint32_t unk_pc = 0;
    int rc = run_runtime_fixture(OMF_FIXTURE_FORCHAR, captured, sizeof(captured),
                                 &tb_calls, &unk_op, &unk_pc);
    if (rc != 0 || strstr(captured, "ABCDEF") == NULL) {
        fprintf(stderr, "\n    rc=%d captured(%zu)=\"%s\" unk=$%02X@%06X\n",
                rc, strlen(captured), captured, unk_op, unk_pc);
    }
    CHECK(rc == 0);
    CHECK(strstr(captured, "ABCDEF") != NULL);
    printf("OK (%zu bytes)\n", strlen(captured));
}
#endif

#ifdef OMF_FIXTURE_CONST_STR
/* `const T = 'string'; var s: string[20]; s := T; write(length(s),...,s,...)`.
 * Pre-fix: silent failure — copied from address 0.  Expected: "len=5,[hello]" */
static void test_const_str_output(void) {
    printf("  const_str_output: ");
    fflush(stdout);
    char captured[2048] = {0};
    uint32_t tb_calls = 0;
    uint8_t unk_op = 0;
    uint32_t unk_pc = 0;
    int rc = run_runtime_fixture(OMF_FIXTURE_CONST_STR, captured, sizeof(captured),
                                 &tb_calls, &unk_op, &unk_pc);
    if (rc != 0 || strstr(captured, "len=5,[hello]") == NULL) {
        fprintf(stderr, "\n    rc=%d captured(%zu)=\"%s\" unk=$%02X@%06X\n",
                rc, strlen(captured), captured, unk_op, unk_pc);
    }
    CHECK(rc == 0);
    CHECK(strstr(captured, "len=5,[hello]") != NULL);
    printf("OK (%zu bytes)\n", strlen(captured));
}
#endif

#ifdef OMF_FIXTURE_SETCHAR5
/* String assignment from literal: s := 'hello'; write(length(s)); write(s) */
static void test_setchar5_output(void) {
    printf("  setchar5_output: ");
    fflush(stdout);
    char captured[2048] = {0};
    uint32_t tb_calls = 0;
    uint8_t unk_op = 0;
    uint32_t unk_pc = 0;
    int rc = run_runtime_fixture(OMF_FIXTURE_SETCHAR5, captured, sizeof(captured),
                                 &tb_calls, &unk_op, &unk_pc);
    if (rc != 0 || strstr(captured, "len=5,[hello]") == NULL) {
        fprintf(stderr, "\n    rc=%d captured(%zu)=\"%s\" unk=$%02X@%06X\n",
                rc, strlen(captured), captured, unk_op, unk_pc);
    }
    CHECK(rc == 0);
    CHECK(strstr(captured, "len=5,[hello]") != NULL);
    printf("OK (%zu bytes)\n", strlen(captured));
}
#endif

#ifdef OMF_FIXTURE_SETCHAR4
/* write(literal char), write(char var), ord(s[i]).
 * Expected: "lit:ab,var:c,s[1]ord=104,s[2]ord=101"
 * (104='h', 101='e') */
static void test_setchar4_output(void) {
    printf("  setchar4_output: ");
    fflush(stdout);
    char captured[2048] = {0};
    uint32_t tb_calls = 0;
    uint8_t unk_op = 0;
    uint32_t unk_pc = 0;
    int rc = run_runtime_fixture(OMF_FIXTURE_SETCHAR4, captured, sizeof(captured),
                                 &tb_calls, &unk_op, &unk_pc);
    if (rc != 0 ||
        strstr(captured, "lit:ab,var:c,s[1]ord=104,s[2]ord=101") == NULL) {
        fprintf(stderr, "\n    rc=%d captured(%zu)=\"%s\" unk=$%02X@%06X\n",
                rc, strlen(captured), captured, unk_op, unk_pc);
    }
    CHECK(rc == 0);
    CHECK(strstr(captured, "lit:ab,var:c,s[1]ord=104,s[2]ord=101") != NULL);
    printf("OK (%zu bytes)\n", strlen(captured));
}
#endif

#ifdef OMF_FIXTURE_SETCHAR3
/* Per-char iteration: for i := 1 to length(s) do write('[', s[i], ']'). */
static void test_setchar3_output(void) {
    printf("  setchar3_output: ");
    fflush(stdout);
    char captured[2048] = {0};
    uint32_t tb_calls = 0;
    uint8_t unk_op = 0;
    uint32_t unk_pc = 0;
    int rc = run_runtime_fixture(OMF_FIXTURE_SETCHAR3, captured, sizeof(captured),
                                 &tb_calls, &unk_op, &unk_pc);
    if (rc != 0 ||
        strstr(captured, "[h][e][l][l][o][ ][w][o][r][l][d]") == NULL) {
        fprintf(stderr, "\n    rc=%d captured(%zu)=\"%s\" unk=$%02X@%06X\n",
                rc, strlen(captured), captured, unk_op, unk_pc);
    }
    CHECK(rc == 0);
    CHECK(strstr(captured, "[h][e][l][l][o][ ][w][o][r][l][d]") != NULL);
    printf("OK (%zu bytes)\n", strlen(captured));
}
#endif

#ifdef OMF_FIXTURE_SETCHAR2
/* Mixed: length, set membership of literal, s[2] indexing, count loop.
 * Expected: "len=11,ein=Y,s[2]=e,s[2]in=Y,count=3" */
static void test_setchar2_output(void) {
    printf("  setchar2_output: ");
    fflush(stdout);
    char captured[2048] = {0};
    uint32_t tb_calls = 0;
    uint8_t unk_op = 0;
    uint32_t unk_pc = 0;
    int rc = run_runtime_fixture(OMF_FIXTURE_SETCHAR2, captured, sizeof(captured),
                                 &tb_calls, &unk_op, &unk_pc);
    if (rc != 0 ||
        strstr(captured, "len=11,ein=Y,s[2]=e,s[2]in=Y,count=3") == NULL) {
        fprintf(stderr, "\n    rc=%d captured(%zu)=\"%s\" unk=$%02X@%06X\n",
                rc, strlen(captured), captured, unk_op, unk_pc);
    }
    CHECK(rc == 0);
    CHECK(strstr(captured, "len=11,ein=Y,s[2]=e,s[2]in=Y,count=3") != NULL);
    printf("OK (%zu bytes)\n", strlen(captured));
}
#endif

#ifdef OMF_FIXTURE_SETCHAR
/* SET OF CHAR: count vowels in "hello world".
 * h-e-l-l-o-(space)-w-o-r-l-d → vowels {e, o, o} = 3.
 * Expected: "vowels=3\r" */
static void test_setchar_output(void) {
    printf("  setchar_output: ");
    fflush(stdout);
    char captured[2048] = {0};
    uint32_t tb_calls = 0;
    uint8_t unk_op = 0;
    uint32_t unk_pc = 0;
    int rc = run_runtime_fixture(OMF_FIXTURE_SETCHAR, captured, sizeof(captured),
                                 &tb_calls, &unk_op, &unk_pc);
    if (rc != 0 || strstr(captured, "vowels=3") == NULL) {
        fprintf(stderr, "\n    rc=%d captured(%zu)=\"%s\" unk=$%02X@%06X\n",
                rc, strlen(captured), captured, unk_op, unk_pc);
    }
    CHECK(rc == 0);
    CHECK(strstr(captured, "vowels=3") != NULL);
    printf("OK (%zu bytes)\n", strlen(captured));
}
#endif

#ifdef OMF_FIXTURE_CASERNG
/* CASE with range labels: case n of 1..3, 4..7, 8..10, else.
 * show(5) → medium, show(9) → large, show(15) → other, show(2) → small.
 * Expected: "5=medium,9=large,15=other,2=small,\r" */
static void test_caserng_output(void) {
    printf("  caserng_output: ");
    fflush(stdout);
    char captured[2048] = {0};
    uint32_t tb_calls = 0;
    uint8_t unk_op = 0;
    uint32_t unk_pc = 0;
    int rc = run_runtime_fixture(OMF_FIXTURE_CASERNG, captured, sizeof(captured),
                                 &tb_calls, &unk_op, &unk_pc);
    if (rc != 0 ||
        strstr(captured, "5=medium,9=large,15=other,2=small") == NULL) {
        fprintf(stderr, "\n    rc=%d captured(%zu)=\"%s\" unk=$%02X@%06X\n",
                rc, strlen(captured), captured, unk_op, unk_pc);
    }
    CHECK(rc == 0);
    CHECK(strstr(captured, "5=medium,9=large,15=other,2=small") != NULL);
    printf("OK (%zu bytes)\n", strlen(captured));
}
#endif

#ifdef OMF_FIXTURE_ENUM2
/* Enum as array index + case label.
 * Stat[c] indexed by enum, CASE c of dispatches on enum.
 * Set c := Mage, expect "Mage:str=10" (baseStr[Mage]=10). */
static void test_enum2_output(void) {
    printf("  enum2_output: ");
    fflush(stdout);
    char captured[2048] = {0};
    uint32_t tb_calls = 0;
    uint8_t unk_op = 0;
    uint32_t unk_pc = 0;
    int rc = run_runtime_fixture(OMF_FIXTURE_ENUM2, captured, sizeof(captured),
                                 &tb_calls, &unk_op, &unk_pc);
    if (rc != 0 || strstr(captured, "Mage:str=10") == NULL) {
        fprintf(stderr, "\n    rc=%d captured(%zu)=\"%s\" unk=$%02X@%06X\n",
                rc, strlen(captured), captured, unk_op, unk_pc);
    }
    CHECK(rc == 0);
    CHECK(strstr(captured, "Mage:str=10") != NULL);
    printf("OK (%zu bytes)\n", strlen(captured));
}
#endif

#ifdef OMF_FIXTURE_ENUM1
/* Enumerated type with ord(): CharClass = (Fighter, Mage, Cleric, Thief).
 * Reads back ord values 0..3.  Expected: "f=0,m=1,c=2,t=3\r" */
static void test_enum1_output(void) {
    printf("  enum1_output: ");
    fflush(stdout);
    char captured[2048] = {0};
    uint32_t tb_calls = 0;
    uint8_t unk_op = 0;
    uint32_t unk_pc = 0;
    int rc = run_runtime_fixture(OMF_FIXTURE_ENUM1, captured, sizeof(captured),
                                 &tb_calls, &unk_op, &unk_pc);
    if (rc != 0 || strstr(captured, "f=0,m=1,c=2,t=3") == NULL) {
        fprintf(stderr, "\n    rc=%d captured(%zu)=\"%s\" unk=$%02X@%06X\n",
                rc, strlen(captured), captured, unk_op, unk_pc);
    }
    CHECK(rc == 0);
    CHECK(strstr(captured, "f=0,m=1,c=2,t=3") != NULL);
    printf("OK (%zu bytes)\n", strlen(captured));
}
#endif

#ifdef OMF_FIXTURE_ARRREC_V4
/* arrrec_v4: trace probe with for-loop body printing iteration count
 * and the value that gets written.  Validates that for-loop with
 * VAR-array writes runs the body and accesses params correctly. */
static void test_arrrec_v4_output(void) {
    printf("  arrrec_v4_output: ");
    fflush(stdout);
    char captured[2048] = {0};
    uint32_t tb_calls = 0;
    uint8_t unk_op = 0;
    uint32_t unk_pc = 0;
    int rc = run_runtime_fixture(OMF_FIXTURE_ARRREC_V4, captured, sizeof(captured),
                                 &tb_calls, &unk_op, &unk_pc);
    if (rc != 0 ||
        strstr(captured, "IN iter 1 v=25") == NULL ||
        strstr(captured, "OUT") == NULL ||
        strstr(captured, "hp=25") == NULL) {
        fprintf(stderr, "\n    rc=%d captured(%zu)=\"%s\" unk=$%02X@%06X\n",
                rc, strlen(captured), captured, unk_op, unk_pc);
    }
    CHECK(rc == 0);
    CHECK(strstr(captured, "IN iter 1 v=25") != NULL);
    CHECK(strstr(captured, "OUT") != NULL);
    CHECK(strstr(captured, "hp=25") != NULL);
    printf("OK (%zu bytes)\n", strlen(captured));
}
#endif

#ifdef OMF_FIXTURE_ARRREC_V3
/* arrrec_v3: outer for + direct VAR-array write (no inner-for, no
 * find-max).  heal2(p, 1) writes pp[2].hp := pp[2].maxhp = 25.
 * Expected: "hp=25\r" */
static void test_arrrec_v3_output(void) {
    printf("  arrrec_v3_output: ");
    fflush(stdout);
    char captured[2048] = {0};
    uint32_t tb_calls = 0;
    uint8_t unk_op = 0;
    uint32_t unk_pc = 0;
    int rc = run_runtime_fixture(OMF_FIXTURE_ARRREC_V3, captured, sizeof(captured),
                                 &tb_calls, &unk_op, &unk_pc);
    if (rc != 0 || strstr(captured, "hp=25") == NULL) {
        fprintf(stderr, "\n    rc=%d captured(%zu)=\"%s\" unk=$%02X@%06X\n",
                rc, strlen(captured), captured, unk_op, unk_pc);
    }
    CHECK(rc == 0);
    CHECK(strstr(captured, "hp=25") != NULL);
    printf("OK (%zu bytes)\n", strlen(captured));
}
#endif

#ifdef OMF_FIXTURE_ARRREC_V2
/* arrrec without the str:=-1 second write.  heal_strongest now does
 * a single write per outer iter.  Calls with n=1.  Should heal char 2
 * (max str=18) to maxhp=25.  Expected: "hp=10,25,10,15\r" */
static void test_arrrec_v2_output(void) {
    printf("  arrrec_v2_output: ");
    fflush(stdout);
    char captured[2048] = {0};
    uint32_t tb_calls = 0;
    uint8_t unk_op = 0;
    uint32_t unk_pc = 0;
    int rc = run_runtime_fixture(OMF_FIXTURE_ARRREC_V2, captured, sizeof(captured),
                                 &tb_calls, &unk_op, &unk_pc);
    if (rc != 0 || strstr(captured, "hp=10,25,10,15") == NULL) {
        fprintf(stderr, "\n    rc=%d captured(%zu)=\"%s\" unk=$%02X@%06X\n",
                rc, strlen(captured), captured, unk_op, unk_pc);
    }
    CHECK(rc == 0);
    CHECK(strstr(captured, "hp=10,25,10,15") != NULL);
    printf("OK (%zu bytes)\n", strlen(captured));
}
#endif

#ifdef OMF_FIXTURE_ARRREC_MAX
/* Find-max + write probe: setMax(x) finds index of max .b in array x,
 * sets pp[max].a := 99.  Tests inner FOR finding maximum then writing
 * to that index.  x[3].b=25 (max), so x[3].a should become 99.
 * Expected: "a3=99\r" */
static void test_arrrec_max_output(void) {
    printf("  arrrec_max_output: ");
    fflush(stdout);
    char captured[2048] = {0};
    uint32_t tb_calls = 0;
    uint8_t unk_op = 0;
    uint32_t unk_pc = 0;
    int rc = run_runtime_fixture(OMF_FIXTURE_ARRREC_MAX, captured, sizeof(captured),
                                 &tb_calls, &unk_op, &unk_pc);
    if (rc != 0 || strstr(captured, "a3=99") == NULL) {
        fprintf(stderr, "\n    rc=%d captured(%zu)=\"%s\" unk=$%02X@%06X\n",
                rc, strlen(captured), captured, unk_op, unk_pc);
    }
    CHECK(rc == 0);
    CHECK(strstr(captured, "a3=99") != NULL);
    printf("OK (%zu bytes)\n", strlen(captured));
}
#endif

#ifdef OMF_FIXTURE_ARRREC_MID
/* Intermediate VAR-array probe: FOR loop + conditional updates inside.
 * x[i].b is set to {5,10,15,20}; update sets x[i].a := x[i].b
 * for elements where b > 10.  Expected: "a=0,0,15,20\r" */
static void test_arrrec_mid_output(void) {
    printf("  arrrec_mid_output: ");
    fflush(stdout);
    char captured[2048] = {0};
    uint32_t tb_calls = 0;
    uint8_t unk_op = 0;
    uint32_t unk_pc = 0;
    int rc = run_runtime_fixture(OMF_FIXTURE_ARRREC_MID, captured, sizeof(captured),
                                 &tb_calls, &unk_op, &unk_pc);
    if (rc != 0 || strstr(captured, "a=0,0,15,20") == NULL) {
        fprintf(stderr, "\n    rc=%d captured(%zu)=\"%s\" unk=$%02X@%06X\n",
                rc, strlen(captured), captured, unk_op, unk_pc);
    }
    CHECK(rc == 0);
    CHECK(strstr(captured, "a=0,0,15,20") != NULL);
    printf("OK (%zu bytes)\n", strlen(captured));
}
#endif

#ifdef OMF_FIXTURE_ARRREC_MIN
/* Minimal VAR-array-of-records probe: pp[1].a := 99 inside proc.
 * Should propagate back through the VAR pointer.  Expected: "a=99". */
static void test_arrrec_min_output(void) {
    printf("  arrrec_min_output: ");
    fflush(stdout);
    char captured[2048] = {0};
    uint32_t tb_calls = 0;
    uint8_t unk_op = 0;
    uint32_t unk_pc = 0;
    int rc = run_runtime_fixture(OMF_FIXTURE_ARRREC_MIN, captured, sizeof(captured),
                                 &tb_calls, &unk_op, &unk_pc);
    if (rc != 0 || strstr(captured, "a=99") == NULL) {
        fprintf(stderr, "\n    rc=%d captured(%zu)=\"%s\" unk=$%02X@%06X\n",
                rc, strlen(captured), captured, unk_op, unk_pc);
    }
    CHECK(rc == 0);
    CHECK(strstr(captured, "a=99") != NULL);
    printf("OK (%zu bytes)\n", strlen(captured));
}
#endif

#ifdef OMF_FIXTURE_ARRREC
/* Array-of-records, Wizardry-like party scenario.
 * 4 chars take 5 dmg each, then top-2-by-str heal to maxhp.
 * After 5-dmg: hp = {10, 15, 10, 15} (init {15,20,15,20}).
 * Top-2 by str (init {5, 18, 8, 12}): char 2 (str=18) heals to 25;
 * then char 4 (str=12) heals to 22.
 * Expected: "char1=10,char2=25,char3=10,char4=22" */
static void test_arrrec_output(void) {
    printf("  arrrec_output: ");
    fflush(stdout);
    char captured[2048] = {0};
    uint32_t tb_calls = 0;
    uint8_t unk_op = 0;
    uint32_t unk_pc = 0;
    int rc = run_runtime_fixture(OMF_FIXTURE_ARRREC, captured, sizeof(captured),
                                 &tb_calls, &unk_op, &unk_pc);
    if (rc != 0 ||
        strstr(captured, "char1=10,char2=25,char3=10,char4=22") == NULL) {
        fprintf(stderr, "\n    rc=%d captured(%zu)=\"%s\" unk=$%02X@%06X\n",
                rc, strlen(captured), captured, unk_op, unk_pc);
    }
    CHECK(rc == 0);
    CHECK(strstr(captured, "char1=10,char2=25,char3=10,char4=22") != NULL);
    printf("OK (%zu bytes)\n", strlen(captured));
}
#endif

#ifdef OMF_FIXTURE_FORDOWN
/* FOR DOWNTO loop computing 10! = 3,628,800 with longint accumulator.
 * Tests DOWNTO direction codegen and 32-bit ~MUL32 runtime call. */
static void test_fordown_output(void) {
    printf("  fordown_output: ");
    fflush(stdout);
    char captured[2048] = {0};
    uint32_t tb_calls = 0;
    uint8_t unk_op = 0;
    uint32_t unk_pc = 0;
    int rc = run_runtime_fixture(OMF_FIXTURE_FORDOWN, captured, sizeof(captured),
                                 &tb_calls, &unk_op, &unk_pc);
    if (rc != 0 || strstr(captured, "fact=3628800") == NULL) {
        fprintf(stderr, "\n    rc=%d captured(%zu)=\"%s\" unk=$%02X@%06X\n",
                rc, strlen(captured), captured, unk_op, unk_pc);
    }
    CHECK(rc == 0);
    CHECK(strstr(captured, "fact=3628800") != NULL);
    printf("OK (%zu bytes)\n", strlen(captured));
}
#endif

#ifdef OMF_FIXTURE_REPEAT1
/* REPEAT…UNTIL loop with set membership test.
 * Sums 1..10 minus skip-set {1,4,7} = 2+3+5+6+8+9+10 = 43.
 * Wait — fixture sums 1..10 - {1,4,7} = 44 (includes those skipped).
 * Actually fixture: skip = {1,4,7}; sum += i if not (i in skip).
 * 2+3+5+6+8+9+10 = 43.  Hmm but fixture says expected sum=44.
 * Let me recount: i=1..10 excluding 1,4,7 → 2+3+5+6+8+9+10 = 43.
 * Recheck fixture comment claim with actual implementation. */
static void test_repeat1_output(void) {
    printf("  repeat1_output: ");
    fflush(stdout);
    char captured[2048] = {0};
    uint32_t tb_calls = 0;
    uint8_t unk_op = 0;
    uint32_t unk_pc = 0;
    int rc = run_runtime_fixture(OMF_FIXTURE_REPEAT1, captured, sizeof(captured),
                                 &tb_calls, &unk_op, &unk_pc);
    if (rc != 0 || strstr(captured, "sum=43") == NULL) {
        fprintf(stderr, "\n    rc=%d captured(%zu)=\"%s\" unk=$%02X@%06X\n",
                rc, strlen(captured), captured, unk_op, unk_pc);
    }
    CHECK(rc == 0);
    CHECK(strstr(captured, "sum=43") != NULL);
    printf("OK (%zu bytes)\n", strlen(captured));
}
#endif

#ifdef OMF_FIXTURE_WITH1
/* WITH statement: field accesses inside `with p do …` resolve via
 * the with-record context.  Reads/writes p.hp, p.str, p.lvl by
 * unqualified name. */
static void test_with1_output(void) {
    printf("  with1_output: ");
    fflush(stdout);
    char captured[2048] = {0};
    uint32_t tb_calls = 0;
    uint8_t unk_op = 0;
    uint32_t unk_pc = 0;
    int rc = run_runtime_fixture(OMF_FIXTURE_WITH1, captured, sizeof(captured),
                                 &tb_calls, &unk_op, &unk_pc);
    if (rc != 0 || strstr(captured, "name=fred,hp=15") == NULL) {
        fprintf(stderr, "\n    rc=%d captured(%zu)=\"%s\" unk=$%02X@%06X\n",
                rc, strlen(captured), captured, unk_op, unk_pc);
    }
    CHECK(rc == 0);
    CHECK(strstr(captured, "name=fred,hp=15") != NULL);
    printf("OK (%zu bytes)\n", strlen(captured));
}
#endif

#ifdef OMF_FIXTURE_LINKLIST
/* Singly-linked list: build 3 nodes via NEW, traverse with WHILE,
 * sum values.  Tests record-with-pointer field, NIL comparison,
 * WHILE loop, ^.field load+store, multiple allocations.
 * Expected: "sum=6\r" (1+2+3). */
static void test_linklist_output(void) {
    printf("  linklist_output: ");
    fflush(stdout);
    char captured[2048] = {0};
    uint32_t tb_calls = 0;
    uint8_t unk_op = 0;
    uint32_t unk_pc = 0;
    int rc = run_runtime_fixture(OMF_FIXTURE_LINKLIST, captured, sizeof(captured),
                                 &tb_calls, &unk_op, &unk_pc);
    if (rc != 0 || strstr(captured, "sum=6") == NULL) {
        fprintf(stderr, "\n    rc=%d captured(%zu)=\"%s\" unk=$%02X@%06X\n",
                rc, strlen(captured), captured, unk_op, unk_pc);
    }
    CHECK(rc == 0);
    CHECK(strstr(captured, "sum=6") != NULL);
    printf("OK (%zu bytes)\n", strlen(captured));
}
#endif

#ifdef OMF_FIXTURE_FWD1
/* FORWARD declaration + mutual recursion: is_even and is_odd
 * call each other.  Exercises forward-decl resolution.
 * Expected: "yes,no\r" (is_even(4)=true, is_even(3)=false). */
static void test_fwd1_output(void) {
    printf("  fwd1_output: ");
    fflush(stdout);
    char captured[2048] = {0};
    uint32_t tb_calls = 0;
    uint8_t unk_op = 0;
    uint32_t unk_pc = 0;
    int rc = run_runtime_fixture(OMF_FIXTURE_FWD1, captured, sizeof(captured),
                                 &tb_calls, &unk_op, &unk_pc);
    if (rc != 0 || strstr(captured, "yes,no") == NULL) {
        fprintf(stderr, "\n    rc=%d captured(%zu)=\"%s\" unk=$%02X@%06X\n",
                rc, strlen(captured), captured, unk_op, unk_pc);
    }
    CHECK(rc == 0);
    CHECK(strstr(captured, "yes,no") != NULL);
    printf("OK (%zu bytes)\n", strlen(captured));
}
#endif

#ifdef OMF_FIXTURE_PTR1
/* Pointer types: ^integer allocated via NEW, written/read via ^.
 * Validates pointer-deref load/store and NewHandle stub.
 * Expected: "p1=42,p2=99\r" */
static void test_ptr1_output(void) {
    printf("  ptr1_output: ");
    fflush(stdout);
    char captured[2048] = {0};
    uint32_t tb_calls = 0;
    uint8_t unk_op = 0;
    uint32_t unk_pc = 0;
    int rc = run_runtime_fixture(OMF_FIXTURE_PTR1, captured, sizeof(captured),
                                 &tb_calls, &unk_op, &unk_pc);
    if (rc != 0 || strstr(captured, "p1=42,p2=99") == NULL) {
        fprintf(stderr, "\n    rc=%d captured(%zu)=\"%s\" unk=$%02X@%06X\n",
                rc, strlen(captured), captured, unk_op, unk_pc);
    }
    CHECK(rc == 0);
    CHECK(strstr(captured, "p1=42,p2=99") != NULL);
    printf("OK (%zu bytes)\n", strlen(captured));
}
#endif

#ifdef OMF_FIXTURE_CASE1
/* CASE statement with ELSE default: dispatches show(c) on c=2,1,3,99.
 * Tests that pciigs accepts ELSE as an alternative to OTHERWISE for
 * the default branch, which Apple/Turbo/Borland/Free Pascal all use.
 * Expected: "got=cleric,got=fighter,got=mage,got=other,\r" */
static void test_case1_output(void) {
    printf("  case1_output: ");
    fflush(stdout);
    char captured[2048] = {0};
    uint32_t tb_calls = 0;
    uint8_t unk_op = 0;
    uint32_t unk_pc = 0;
    int rc = run_runtime_fixture(OMF_FIXTURE_CASE1, captured, sizeof(captured),
                                 &tb_calls, &unk_op, &unk_pc);
    if (rc != 0 ||
        strstr(captured, "got=cleric,got=fighter,got=mage,got=other") == NULL) {
        fprintf(stderr, "\n    rc=%d captured(%zu)=\"%s\" unk=$%02X@%06X\n",
                rc, strlen(captured), captured, unk_op, unk_pc);
    }
    CHECK(rc == 0);
    CHECK(strstr(captured, "got=cleric,got=fighter,got=mage,got=other") != NULL);
    printf("OK (%zu bytes)\n", strlen(captured));
}
#endif

#ifdef OMF_FIXTURE_RECORD1
/* Records: type Player = record hp,str,lvl: integer end.
 * Initializes fields, modifies them, reads back via field access.
 * Exercises field-offset codegen for both load and store paths.
 * Expected: "fred:hp=10,str=15,lvl=2\r". */
static void test_record1_output(void) {
    printf("  record1_output: ");
    fflush(stdout);
    char captured[2048] = {0};
    uint32_t tb_calls = 0;
    uint8_t unk_op = 0;
    uint32_t unk_pc = 0;
    int rc = run_runtime_fixture(OMF_FIXTURE_RECORD1, captured, sizeof(captured),
                                 &tb_calls, &unk_op, &unk_pc);
    if (rc != 0 || strstr(captured, "fred:hp=10,str=15,lvl=2") == NULL) {
        fprintf(stderr, "\n    rc=%d captured(%zu)=\"%s\" unk=$%02X@%06X\n",
                rc, strlen(captured), captured, unk_op, unk_pc);
    }
    CHECK(rc == 0);
    CHECK(strstr(captured, "fred:hp=10,str=15,lvl=2") != NULL);
    printf("OK (%zu bytes)\n", strlen(captured));
}
#endif

#ifdef OMF_FIXTURE_RECURSE
/* Recursive function: factorial(5) = 120.
 * Exercises self-recursive call, parameter passing, function-result
 * variable, ~MUL16 runtime, and stack frame setup for recursive
 * unwinding.  Wizardry uses heavy recursion for dungeon descents. */
static void test_recurse_output(void) {
    printf("  recurse_output: ");
    fflush(stdout);
    char captured[2048] = {0};
    uint32_t tb_calls = 0;
    uint8_t unk_op = 0;
    uint32_t unk_pc = 0;
    int rc = run_runtime_fixture(OMF_FIXTURE_RECURSE, captured, sizeof(captured),
                                 &tb_calls, &unk_op, &unk_pc);
    if (rc != 0 || strstr(captured, "f=120") == NULL) {
        fprintf(stderr, "\n    rc=%d captured(%zu)=\"%s\" unk=$%02X@%06X\n",
                rc, strlen(captured), captured, unk_op, unk_pc);
    }
    CHECK(rc == 0);
    CHECK(strstr(captured, "f=120") != NULL);
    printf("OK (%zu bytes)\n", strlen(captured));
}
#endif

#ifdef OMF_FIXTURE_NESTED3
/* 3-level nested static-link chain: inner (level 3) reads/writes
 * outer's local `a` (2 hops up) and middle's local `b` (1 hop up).
 * Validates multi-hop SL chasing through proc_at_level[].
 * Expected sequence: outer.a 1→2, middle.b 11→21,
 * globA := outer.a after = 2, globB := middle.b after = 21.
 * Output: "a=2,b=21\r". */
static void test_nested3_output(void) {
    printf("  nested3_output: ");
    fflush(stdout);
    char captured[2048] = {0};
    uint32_t tb_calls = 0;
    uint8_t unk_op = 0;
    uint32_t unk_pc = 0;
    int rc = run_runtime_fixture(OMF_FIXTURE_NESTED3, captured, sizeof(captured),
                                 &tb_calls, &unk_op, &unk_pc);
    if (rc != 0 || strstr(captured, "a=2,b=21") == NULL) {
        fprintf(stderr, "\n    rc=%d captured(%zu)=\"%s\" unk=$%02X@%06X\n",
                rc, strlen(captured), captured, unk_op, unk_pc);
    }
    CHECK(rc == 0);
    CHECK(strstr(captured, "a=2,b=21") != NULL);
    printf("OK (%zu bytes)\n", strlen(captured));
}
#endif

#ifdef OMF_FIXTURE_NESTED_SL
/* Nested-with-static-link: `deepest` reads/writes `inner`'s local
 * `tally` via static-link chain.  Validates that JSL deepest from
 * inner pushes the static link (4 bytes) and that deepest follows
 * the chain to dereference tally.  inner runs deepest twice
 * (tally 0→1→2), then writes tally to global `last`.  Expected:
 * "last=2". */
static void test_nested_sl_output(void) {
    printf("  nested_sl_output: ");
    fflush(stdout);
    char captured[2048] = {0};
    uint32_t tb_calls = 0;
    uint8_t unk_op = 0;
    uint32_t unk_pc = 0;
    int rc = run_runtime_fixture(OMF_FIXTURE_NESTED_SL, captured, sizeof(captured),
                                 &tb_calls, &unk_op, &unk_pc);
    if (rc != 0 || strstr(captured, "last=2") == NULL) {
        fprintf(stderr, "\n    rc=%d captured(%zu)=\"%s\" unk=$%02X@%06X\n",
                rc, strlen(captured), captured, unk_op, unk_pc);
    }
    CHECK(rc == 0);
    CHECK(strstr(captured, "last=2") != NULL);
    printf("OK (%zu bytes)\n", strlen(captured));
}
#endif

#ifdef OMF_FIXTURE_STRPOS
/* StrPos: exercises ~POS for substring search.
 * `pos('llo', 'hello world')` → 3 (1-based).  Expected: "p=3\r". */
static void test_strpos_output(void) {
    printf("  strpos_output: ");
    fflush(stdout);
    char captured[2048] = {0};
    uint32_t tb_calls = 0;
    int rc = run_runtime_fixture(OMF_FIXTURE_STRPOS, captured, sizeof(captured),
                                 &tb_calls, NULL, NULL);
    CHECK(rc == 0);
    CHECK(strstr(captured, "p=3") != NULL);
    printf("OK (%zu bytes)\n", strlen(captured));
}
#endif

#ifdef OMF_FIXTURE_STRCONCAT
/* StrConcat: exercises ~COPY + ~CONCAT for `c := a + b`.
 * Expected: "hello, world!\r". */
static void test_strconcat_output(void) {
    printf("  strconcat_output: ");
    fflush(stdout);
    char captured[2048] = {0};
    uint32_t tb_calls = 0;
    int rc = run_runtime_fixture(OMF_FIXTURE_STRCONCAT, captured, sizeof(captured),
                                 &tb_calls, NULL, NULL);
    CHECK(rc == 0);
    CHECK(strstr(captured, "hello, world!") != NULL);
    printf("OK (%zu bytes)\n", strlen(captured));
}
#endif

#ifdef OMF_FIXTURE_STRCMP
/* StrCmp: exercises ~SCMP through Pascal `if s1 = s2`.  Tests both
 * equal-pass and unequal-fail to catch fake-passes.  Expected:
 * "eq\rne\r" — first compare ('hello'='hello') hits eq branch;
 * second ('hello'='world') hits ne branch. */
static void test_strcmp_output(void) {
    printf("  strcmp_output: ");
    fflush(stdout);
    char captured[2048] = {0};
    uint32_t tb_calls = 0;
    int rc = run_runtime_fixture(OMF_FIXTURE_STRCMP, captured, sizeof(captured),
                                 &tb_calls, NULL, NULL);
    CHECK(rc == 0);
    CHECK(strstr(captured, "eq") != NULL);
    CHECK(strstr(captured, "ne") != NULL);
    CHECK(strstr(captured, "NEEQ") == NULL);
    CHECK(strstr(captured, "EQNE") == NULL);
    printf("OK (%zu bytes)\n", strlen(captured));
}
#endif

#ifdef OMF_FIXTURE_SETS
/* Sets: exercises Pascal SET OF + IN + UNION through ~SET* runtime.
 * Surfaced four bugs:
 *   - rt.s ~BLKMOV used DP-indirect-long with abs-label operand (DP
 *     bug like ~WriteString); fixed with PHD/TCD/PLD wrap
 *   - rt.s ~SETUNION/INTER/DIFF/EQ/IN/SUBSET/SUPSET — same DP bug;
 *     same fix in each
 *   - sim missing AND/ORA/EOR memory forms + dp-direct + CPX/CPY imm
 *   - pciigs emit_expr loaded SET-typed identifiers as 4-byte content
 *     instead of pushing 4-byte address; runtime then dereferenced
 *     content as address.  Fixed by routing SET IDENT through
 *     emit_lvalue_addr.
 * Expected: "y\r" — 'b' IS in {a, b, c}. */
static void test_sets_output(void) {
    printf("  sets_output: ");
    fflush(stdout);
    char captured[2048] = {0};
    uint32_t tb_calls = 0;
    int rc = run_runtime_fixture(OMF_FIXTURE_SETS, captured, sizeof(captured),
                                 &tb_calls, NULL, NULL);
    CHECK(rc == 0);
    CHECK(strstr(captured, "y") != NULL);
    printf("OK (%zu bytes)\n", strlen(captured));
}
#endif

#ifdef OMF_FIXTURE_HEAP
/* Heap: exercises Pascal new(p)/dispose(p) + pointer dereference.
 * Surfaced sim opcode gaps (STX/STY/LDX/LDY dp) and required a
 * NewHandle/DisposeHandle stub in the bank-$E1 trap.
 * Expected: "val=42\r". */
static void test_heap_output(void) {
    printf("  heap_output: ");
    fflush(stdout);
    char captured[2048] = {0};
    uint32_t tb_calls = 0;
    int rc = run_runtime_fixture(OMF_FIXTURE_HEAP, captured, sizeof(captured),
                                 &tb_calls, NULL, NULL);
    CHECK(rc == 0);
    CHECK(strstr(captured, "val=42") != NULL);
    printf("OK (%zu bytes)\n", strlen(captured));
}
#endif

#ifdef OMF_FIXTURE_LONGINT
/* LongInt: exercises ~WriteLong's 32-bit decimal conversion path.
 * Surfaced sim opcode gaps for ORA/AND/EOR memory forms (the rt.s
 * decimal conversion uses bit operations on absolute-addressed
 * longint storage).  Expected: "x=1000000\r". */
static void test_longint_output(void) {
    printf("  longint_output: ");
    fflush(stdout);
    char captured[2048] = {0};
    uint32_t tb_calls = 0;
    int rc = run_runtime_fixture(OMF_FIXTURE_LONGINT, captured, sizeof(captured),
                                 &tb_calls, NULL, NULL);
    CHECK(rc == 0);
    CHECK(strstr(captured, "x=1000000") != NULL);
    printf("OK (%zu bytes)\n", strlen(captured));
}
#endif

#ifdef OMF_FIXTURE_LEVELUP
/* LEVELUP Pascal port — exercises VAR parameter mutating a record.
 * Expected: "lv=6 hp=40/40\r" after LevelUp(hero) bumps level by 1
 * and resets hp to (maxhp+8). */
static void test_levelup_output(void) {
    printf("  levelup_output: ");
    fflush(stdout);
    char captured[2048] = {0};
    uint32_t tb_calls = 0;
    int rc = run_runtime_fixture(OMF_FIXTURE_LEVELUP, captured, sizeof(captured),
                                 &tb_calls, NULL, NULL);
    CHECK(rc == 0);
    CHECK(strstr(captured, "lv=6") != NULL);
    CHECK(strstr(captured, "hp=40/40") != NULL);
    printf("OK (%zu bytes)\n", strlen(captured));
}
#endif

#ifdef OMF_FIXTURE_LEVELUP_C
/* LEVELUP C port — pointer-to-struct equivalent of Pascal VAR param. */
static void test_levelup_c_output(void) {
    printf("  levelup_c_output: ");
    fflush(stdout);
    char captured[2048] = {0};
    uint32_t tb_calls = 0;
    int rc = run_runtime_fixture(OMF_FIXTURE_LEVELUP_C, captured, sizeof(captured),
                                 &tb_calls, NULL, NULL);
    CHECK(rc == 0);
    CHECK(strstr(captured, "lv=6") != NULL);
    CHECK(strstr(captured, "hp=40/40") != NULL);
    printf("OK (%zu bytes)\n", strlen(captured));
}
#endif

#ifdef OMF_FIXTURE_CLASSBONUS
/* CLASSBONUS Pascal port — exercises enum + CASE + user fn return.
 * Expected output: "F=5 M=1 P=3 T=2\r". */
static void test_classbonus_output(void) {
    printf("  classbonus_output: ");
    fflush(stdout);
    char captured[2048] = {0};
    uint32_t tb_calls = 0;
    int rc = run_runtime_fixture(OMF_FIXTURE_CLASSBONUS, captured, sizeof(captured),
                                 &tb_calls, NULL, NULL);
    CHECK(rc == 0);
    CHECK(strstr(captured, "F=5") != NULL);
    CHECK(strstr(captured, "M=1") != NULL);
    CHECK(strstr(captured, "P=3") != NULL);
    CHECK(strstr(captured, "T=2") != NULL);
    printf("OK (%zu bytes)\n", strlen(captured));
}
#endif

#ifdef OMF_FIXTURE_CLASSBONUS_C
/* CLASSBONUS C port — same source as classbonus.p, in C with switch. */
static void test_classbonus_c_output(void) {
    printf("  classbonus_c_output: ");
    fflush(stdout);
    char captured[2048] = {0};
    uint32_t tb_calls = 0;
    int rc = run_runtime_fixture(OMF_FIXTURE_CLASSBONUS_C, captured, sizeof(captured),
                                 &tb_calls, NULL, NULL);
    CHECK(rc == 0);
    CHECK(strstr(captured, "F=5") != NULL);
    CHECK(strstr(captured, "M=1") != NULL);
    CHECK(strstr(captured, "P=3") != NULL);
    CHECK(strstr(captured, "T=2") != NULL);
    printf("OK (%zu bytes)\n", strlen(captured));
}
#endif

#ifdef OMF_FIXTURE_OPTIONS_C
/* Wizardry I OPTIONS port — C edition.  Same source as options.p,
 * compiled by cciigs through the shared libcg backend.  Verifies that
 * the C port produces the same captured output content as the Pascal
 * port (modulo formatting differences in gotoxy escape codes). */
static void test_options_c_output(void) {
    printf("  options_c_output: ");
    fflush(stdout);
    char captured[2048] = {0};
    uint32_t tb_calls = 0;
    uint8_t unk_op = 0;
    uint32_t unk_pc = 0;
    int rc = run_runtime_fixture(OMF_FIXTURE_OPTIONS_C, captured, sizeof(captured),
                                 &tb_calls, &unk_op, &unk_pc);
    CHECK(rc == 0);
    CHECK(unk_op == 0);
    /* Strings match the genericized options.c (C) fixture's captured console
       output (title + code-generator/runtime description block). */
    CHECK(strstr(captured, "VALIDATION FIXTURE") != NULL);
    CHECK(strstr(captured, "UCSD-COMPAT") != NULL);
    CHECK(strstr(captured, "C_BRIDGE") != NULL);
    printf("OK (%zu bytes captured)\n", strlen(captured));
}
#endif

#ifdef OMF_FIXTURE_OPTIONS
/* Wizardry I OPTIONS port — first real-world UCSD-Pascal-via-translator
 * compiled fixture.  Tests pciigs + ucsd_compat unit + linker against
 * 48 lines of vintage Pascal.  Expected output starts with the form-feed
 * byte (HOMECLR=$0C) and contains the copyright notice. */
static void test_options_output(void) {
    printf("  options_output: ");
    fflush(stdout);
    char captured[2048] = {0};
    uint32_t tb_calls = 0;
    uint8_t unk_op = 0;
    uint32_t unk_pc = 0;
    int rc = run_runtime_fixture(OMF_FIXTURE_OPTIONS, captured, sizeof(captured),
                                 &tb_calls, &unk_op, &unk_pc);
    if (rc != 0) {
        fprintf(stderr, "\n    rc=%d toolbox=%u unknown=$%02X at $%06X cap_len=%zu\n",
                rc, tb_calls, unk_op, unk_pc, strlen(captured));
        fprintf(stderr, "    captured prefix: ");
        for (size_t i = 0; i < 64 && i < strlen(captured); i++) {
            unsigned char c = (unsigned char)captured[i];
            if (c >= 0x20 && c < 0x7F) fprintf(stderr, "%c", c);
            else fprintf(stderr, "\\x%02X", c);
        }
        fprintf(stderr, "\n");
    }
    CHECK(rc == 0);
    /* Strings match the genericized options fixture's captured console output
       (title + code-generator/runtime description block, printed before the
       gotoxy cursor move). The original game's title/version/menu strings were
       replaced with this neutral placeholder text. */
    CHECK(strstr(captured, "VALIDATION FIXTURE") != NULL);
    CHECK(strstr(captured, "INTEGER TEST") != NULL);
    CHECK(strstr(captured, "UCSD-COMPAT") != NULL);
    printf("OK (%zu bytes captured)\n", strlen(captured));
}
#endif

#ifdef OMF_FIXTURE_BOOL
/* Boolean writes through ~WriteBool.  Expected: "TRUE\rFALSE\r". */
static void test_bool_output(void) {
    printf("  bool_output: ");
    fflush(stdout);
    char captured[256] = {0};
    uint32_t tb_calls = 0;
    uint8_t unk_op = 0;
    uint32_t unk_pc = 0;
    int rc = run_runtime_fixture(OMF_FIXTURE_BOOL, captured, sizeof(captured),
                                 &tb_calls, &unk_op, &unk_pc);
    if (rc != 0) {
        fprintf(stderr, "\n    rc=%d captured=\"%s\" toolbox=%u "
                "unknown_opcode=$%02X at $%06X\n",
                rc, captured, tb_calls, unk_op, unk_pc);
    }
    CHECK(rc == 0);
    CHECK(strstr(captured, "TRUE") != NULL);
    CHECK(strstr(captured, "FALSE") != NULL);
    printf("OK (captured len=%zu)\n", strlen(captured));
}
#endif

#ifdef OMF_FIXTURE_ARITH
/* Arithmetic + control-flow exercise: for-loop summing 1..5.
 * Verifies integer add, comparison, conditional branches, and globals
 * survive the round-trip from pciigs through linkiigs to sim.
 * Expected captured output: "sum=15\r". */
static void test_arith_output(void) {
    printf("  arith_output: ");
    fflush(stdout);
    char captured[256] = {0};
    uint32_t tb_calls = 0;
    uint8_t unk_op = 0;
    uint32_t unk_pc = 0;
    int rc = run_runtime_fixture(OMF_FIXTURE_ARITH, captured, sizeof(captured),
                                 &tb_calls, &unk_op, &unk_pc);
    if (rc != 0) {
        fprintf(stderr, "\n    rc=%d captured=\"%s\" toolbox=%u "
                "unknown_opcode=$%02X at $%06X\n",
                rc, captured, tb_calls, unk_op, unk_pc);
    }
    CHECK(rc == 0);
    CHECK(strstr(captured, "sum=15") != NULL);
    printf("OK (captured=\"%s\")\n", captured);
}
#endif

static void test_hello_output(void) {
    printf("  hello_output: ");
    fflush(stdout);
    omf_file_t *omf = omf_file_read(OMF_FIXTURE_HELLO);
    CHECK(omf && !omf->has_error);
    sim_context_t *ctx = lib65816_sim_create();
    CHECK(ctx);
    lib65816_sim_reset(ctx);
    ctx->trap_bank_e1 = true;
    uint32_t entry = 0;
    size_t loaded = lib65816_sim_load_omf(ctx, omf, LOAD_ADDR, &entry);
    CHECK(loaded > 0);
    ctx->regs.e = false;
    ctx->regs.p = 0x00;
    ctx->regs.s = 0x01FF;
    ctx->regs.pc = (uint16_t)(LOAD_ADDR + entry);
    ctx->regs.pbr = 0x00;
    ctx->cycle_limit = 50000;
    lib65816_sim_run(ctx);
    omf_file_free(omf);
    if (ctx->unknown_opcode != 0) {
        fprintf(stderr, "\n    unknown opcode $%02X at $%06X\n",
                ctx->unknown_opcode, ctx->unknown_opcode_pc);
    }
    CHECK(ctx->unknown_opcode == 0);
    CHECK(ctx->regs.stopped);
    CHECK(strstr(ctx->captured_output, "hello") != NULL);
    printf("OK (captured=\"%.32s\")\n", ctx->captured_output);
    lib65816_sim_destroy(ctx);
}
#endif

int main(void) {
    printf("=== lib65816 OMF bridge tests ===\n");
    test_minimal();
    test_jsl_sub();
#ifdef OMF_FIXTURE_PCIIGS
    test_pciigs_add();
#else
    printf("  pciigs_add: SKIPPED (pciigs not available)\n");
#endif
#ifdef OMF_FIXTURE_CCIIGS
    test_cciigs_add();
#else
    printf("  cciigs_add: SKIPPED (cciigs not available)\n");
#endif
/* cciigs_bitfield test intentionally absent — see Phase 11a notes
 * near function declarations.  Validated via offline .s inspection. */
/* cciigs_struct_arg test intentionally absent — see Phase 4 notes
 * near function declarations. */
#ifdef OMF_FIXTURE_LINKED
    test_linked_extern();
#else
    printf("  linked_extern: SKIPPED (linkiigs not available)\n");
#endif
#ifdef OMF_FIXTURE_CRT0
    test_crt0_pciigs();
#else
    printf("  crt0_pciigs: SKIPPED (runtime not available)\n");
#endif
#ifdef OMF_FIXTURE_HELLO
    test_hello_output();
#else
    printf("  hello_output: SKIPPED (runtime not available)\n");
#endif
#ifdef OMF_FIXTURE_WRITEINT
    test_writeint_output();
#else
    printf("  writeint_output: SKIPPED (runtime not available)\n");
#endif
#ifdef OMF_FIXTURE_WRITEW
    test_writew_output();
#else
    printf("  writew_output: SKIPPED (runtime not available)\n");
#endif
#ifdef OMF_FIXTURE_ARITH
    test_arith_output();
#else
    printf("  arith_output: SKIPPED (runtime not available)\n");
#endif
#ifdef OMF_FIXTURE_BOOL
    test_bool_output();
#else
    printf("  bool_output: SKIPPED (runtime not available)\n");
#endif
#ifdef OMF_FIXTURE_OPTIONS
    test_options_output();
#else
    printf("  options_output: SKIPPED (wizardry port not available)\n");
#endif
#ifdef OMF_FIXTURE_OPTIONS_C
    test_options_c_output();
#else
    printf("  options_c_output: SKIPPED (wizardry C port not available)\n");
#endif
#ifdef OMF_FIXTURE_CHARSTATS
    test_charstats_output();
#else
    printf("  charstats_output: SKIPPED\n");
#endif
#ifdef OMF_FIXTURE_CHARBYTE
    test_charbyte_output();
#else
    printf("  charbyte_output: SKIPPED\n");
#endif
#ifdef OMF_FIXTURE_CFLOW_C
    test_cflow_c_output();
#else
    printf("  cflow_c_output: SKIPPED\n");
#endif
#ifdef OMF_FIXTURE_CHARSTATS_C
    test_charstats_c_output();
#else
    printf("  charstats_c_output: SKIPPED\n");
#endif
#ifdef OMF_FIXTURE_CLASSBONUS
    test_classbonus_output();
#else
    printf("  classbonus_output: SKIPPED\n");
#endif
#ifdef OMF_FIXTURE_CLASSBONUS_C
    test_classbonus_c_output();
#else
    printf("  classbonus_c_output: SKIPPED\n");
#endif
#ifdef OMF_FIXTURE_LEVELUP
    test_levelup_output();
#else
    printf("  levelup_output: SKIPPED\n");
#endif
#ifdef OMF_FIXTURE_LEVELUP_C
    test_levelup_c_output();
#else
    printf("  levelup_c_output: SKIPPED\n");
#endif
#ifdef OMF_FIXTURE_LONGINT
    test_longint_output();
#else
    printf("  longint_output: SKIPPED\n");
#endif
#ifdef OMF_FIXTURE_HEAP
    test_heap_output();
#else
    printf("  heap_output: SKIPPED\n");
#endif
#ifdef OMF_FIXTURE_SETS
    test_sets_output();
#else
    printf("  sets_output: SKIPPED\n");
#endif
#ifdef OMF_FIXTURE_STRCMP
    test_strcmp_output();
#else
    printf("  strcmp_output: SKIPPED\n");
#endif
#ifdef OMF_FIXTURE_STRCONCAT
    test_strconcat_output();
#else
    printf("  strconcat_output: SKIPPED\n");
#endif
#ifdef OMF_FIXTURE_STRPOS
    test_strpos_output();
#else
    printf("  strpos_output: SKIPPED\n");
#endif
#ifdef OMF_FIXTURE_MULTIDIM
    test_multidim_output();
#else
    printf("  multidim_output: SKIPPED\n");
#endif
#ifdef OMF_FIXTURE_NESTED
    test_nested_output();
#else
    printf("  nested_output: SKIPPED\n");
#endif
#ifdef OMF_FIXTURE_NESTED_SL
    test_nested_sl_output();
#else
    printf("  nested_sl_output: SKIPPED\n");
#endif
#ifdef OMF_FIXTURE_NESTED3
    test_nested3_output();
#else
    printf("  nested3_output: SKIPPED\n");
#endif
#ifdef OMF_FIXTURE_RECURSE
    test_recurse_output();
#else
    printf("  recurse_output: SKIPPED\n");
#endif
#ifdef OMF_FIXTURE_RECORD1
    test_record1_output();
#else
    printf("  record1_output: SKIPPED\n");
#endif
#ifdef OMF_FIXTURE_CASE1
    test_case1_output();
#else
    printf("  case1_output: SKIPPED\n");
#endif
#ifdef OMF_FIXTURE_PTR1
    test_ptr1_output();
#else
    printf("  ptr1_output: SKIPPED\n");
#endif
#ifdef OMF_FIXTURE_FWD1
    test_fwd1_output();
#else
    printf("  fwd1_output: SKIPPED\n");
#endif
#ifdef OMF_FIXTURE_LINKLIST
    test_linklist_output();
#else
    printf("  linklist_output: SKIPPED\n");
#endif
#ifdef OMF_FIXTURE_WITH1
    test_with1_output();
#else
    printf("  with1_output: SKIPPED\n");
#endif
#ifdef OMF_FIXTURE_REPEAT1
    test_repeat1_output();
#else
    printf("  repeat1_output: SKIPPED\n");
#endif
#ifdef OMF_FIXTURE_FORDOWN
    test_fordown_output();
#else
    printf("  fordown_output: SKIPPED\n");
#endif
#ifdef OMF_FIXTURE_ARRREC_MIN
    test_arrrec_min_output();
#else
    printf("  arrrec_min_output: SKIPPED\n");
#endif
#ifdef OMF_FIXTURE_ARRREC_MID
    test_arrrec_mid_output();
#else
    printf("  arrrec_mid_output: SKIPPED\n");
#endif
#ifdef OMF_FIXTURE_ARRREC_MAX
    test_arrrec_max_output();
#else
    printf("  arrrec_max_output: SKIPPED\n");
#endif
#ifdef OMF_FIXTURE_ENUM1
    test_enum1_output();
#else
    printf("  enum1_output: SKIPPED\n");
#endif
#ifdef OMF_FIXTURE_ENUM2
    test_enum2_output();
#else
    printf("  enum2_output: SKIPPED\n");
#endif
#ifdef OMF_FIXTURE_CASERNG
    test_caserng_output();
#else
    printf("  caserng_output: SKIPPED\n");
#endif
#ifdef OMF_FIXTURE_SETCHAR
    test_setchar_output();
#else
    printf("  setchar_output: SKIPPED\n");
#endif
#ifdef OMF_FIXTURE_SETCHAR2
    test_setchar2_output();
#else
    printf("  setchar2_output: SKIPPED\n");
#endif
#ifdef OMF_FIXTURE_SETCHAR3
    test_setchar3_output();
#else
    printf("  setchar3_output: SKIPPED\n");
#endif
#ifdef OMF_FIXTURE_SETCHAR4
    test_setchar4_output();
#else
    printf("  setchar4_output: SKIPPED\n");
#endif
#ifdef OMF_FIXTURE_SETCHAR5
    test_setchar5_output();
#else
    printf("  setchar5_output: SKIPPED\n");
#endif
#ifdef OMF_FIXTURE_CONST_STR
    test_const_str_output();
#else
    printf("  const_str_output: SKIPPED\n");
#endif
#ifdef OMF_FIXTURE_FORCHAR
    test_forchar_output();
#else
    printf("  forchar_output: SKIPPED\n");
#endif
#ifdef OMF_FIXTURE_VARIANT1
    test_variant1_output();
#else
    printf("  variant1_output: SKIPPED\n");
#endif
#ifdef OMF_FIXTURE_FUNCREC
    test_funcrec_output();
#else
    printf("  funcrec_output: SKIPPED\n");
#endif
#ifdef OMF_FIXTURE_STRPARM2
    test_strparm2_output();
#else
    printf("  strparm2_output: SKIPPED\n");
#endif
#ifdef OMF_FIXTURE_NEGCONST
    test_negconst_output();
#else
    printf("  negconst_output: SKIPPED\n");
#endif
#ifdef OMF_FIXTURE_FUNCSTR
    test_funcstr_output();
#else
    printf("  funcstr_output: SKIPPED\n");
#endif
#ifdef OMF_FIXTURE_CONCAT1
    test_concat1_output();
#else
    printf("  concat1_output: SKIPPED\n");
#endif
#ifdef OMF_FIXTURE_FUNCSTR2
    test_funcstr2_output();
#else
    printf("  funcstr2_output: SKIPPED\n");
#endif
#ifdef OMF_FIXTURE_FUNCSTR3
    test_funcstr3_output();
#else
    printf("  funcstr3_output: SKIPPED\n");
#endif
#ifdef OMF_FIXTURE_FUNCSTR4
    test_funcstr4_output();
#else
    printf("  funcstr4_output: SKIPPED\n");
#endif
#ifdef OMF_FIXTURE_STROPS1
    test_strops1_output();
#else
    printf("  strops1_output: SKIPPED\n");
#endif
#ifdef OMF_FIXTURE_REC_STR
    test_rec_str_output();
#else
    printf("  rec_str_output: SKIPPED\n");
#endif
#ifdef OMF_FIXTURE_ARR_STR
    test_arr_str_output();
#else
    printf("  arr_str_output: SKIPPED\n");
#endif
#ifdef OMF_FIXTURE_PTR_STR
    test_ptr_str_output();
#else
    printf("  ptr_str_output: SKIPPED\n");
#endif
#ifdef OMF_FIXTURE_ARR_REC_STR
    test_arr_rec_str_output();
#else
    printf("  arr_rec_str_output: SKIPPED\n");
#endif
#ifdef OMF_FIXTURE_WITH_STR
    test_with_str_output();
#else
    printf("  with_str_output: SKIPPED\n");
#endif
#ifdef OMF_FIXTURE_SET_VAR
    test_set_var_output();
#else
    printf("  set_var_output: SKIPPED\n");
#endif
#ifdef OMF_FIXTURE_REC_SET
    test_rec_set_output();
#else
    printf("  rec_set_output: SKIPPED\n");
#endif
#ifdef OMF_FIXTURE_FUNC_SET
    test_func_set_output();
#else
    printf("  func_set_output: SKIPPED\n");
#endif
#ifdef OMF_FIXTURE_SET_VAL
    test_set_val_output();
#else
    printf("  set_val_output: SKIPPED\n");
#endif
#ifdef OMF_FIXTURE_REC_SET_OP
    test_rec_set_op_output();
#else
    printf("  rec_set_op_output: SKIPPED\n");
#endif
#ifdef OMF_FIXTURE_LONGINT1
    test_longint1_output();
#else
    printf("  longint1_output: SKIPPED\n");
#endif
#ifdef OMF_FIXTURE_REC_NEST
    test_rec_nest_output();
#else
    printf("  rec_nest_output: SKIPPED\n");
#endif
#ifdef OMF_FIXTURE_ARR_REC_NEST
    test_arr_rec_nest_output();
#else
    printf("  arr_rec_nest_output: SKIPPED\n");
#endif
#ifdef OMF_FIXTURE_BIGREC
    test_bigrec_output();
#else
    printf("  bigrec_output: SKIPPED\n");
#endif
#ifdef OMF_FIXTURE_BIGREC_STR
    test_bigrec_str_output();
#else
    printf("  bigrec_str_output: SKIPPED\n");
#endif
#ifdef OMF_FIXTURE_BIGREC_CHAIN
    test_bigrec_chain_output();
#else
    printf("  bigrec_chain_output: SKIPPED\n");
#endif
#ifdef OMF_FIXTURE_BIGREC_ARR
    test_bigrec_arr_output();
#else
    printf("  bigrec_arr_output: SKIPPED\n");
#endif
#ifdef OMF_FIXTURE_PTR_REC
    test_ptr_rec_output();
#else
    printf("  ptr_rec_output: SKIPPED\n");
#endif
#ifdef OMF_FIXTURE_BIGREC_RECUR
    test_bigrec_recur_output();
#else
    printf("  bigrec_recur_output: SKIPPED\n");
#endif
#ifdef OMF_FIXTURE_UNIT_INIT
    test_unit_init_output();
#else
    printf("  unit_init_output: SKIPPED\n");
#endif
#ifdef OMF_FIXTURE_PROC_PARAM
    test_proc_param_output();
#else
    printf("  proc_param_output: SKIPPED\n");
#endif
#ifdef OMF_FIXTURE_PROC_PARAM_TD
    test_proc_param_td_output();
#else
    printf("  proc_param_td_output: SKIPPED\n");
#endif
#ifdef OMF_FIXTURE_DP_STRESS
    test_dp_stress_output();
#else
    printf("  dp_stress_output: SKIPPED\n");
#endif
#ifdef OMF_FIXTURE_STRING_OPS
    test_string_ops_output();
#else
    printf("  string_ops_output: SKIPPED\n");
#endif
#ifdef OMF_FIXTURE_UNIT_TYPE
    test_unit_type_output();
#else
    printf("  unit_type_output: SKIPPED\n");
#endif
#ifdef OMF_FIXTURE_VARIANT_OVERLAY
    test_variant_overlay_output();
#else
    printf("  variant_overlay_output: SKIPPED\n");
#endif
#ifdef OMF_FIXTURE_SET_ENUM
    test_set_enum_output();
#else
    printf("  set_enum_output: SKIPPED\n");
#endif
#ifdef OMF_FIXTURE_PROC_VAR
    test_proc_var_output();
#else
    printf("  proc_var_output: SKIPPED\n");
#endif
#ifdef OMF_FIXTURE_LABEL_SCOPE
    test_label_scope_output();
#else
    printf("  label_scope_output: SKIPPED\n");
#endif
#ifdef OMF_FIXTURE_WITH_MULTI
    test_with_multi_output();
#else
    printf("  with_multi_output: SKIPPED\n");
#endif
#ifdef OMF_FIXTURE_LINKLIST_FWD
    test_linklist_fwd_output();
#else
    printf("  linklist_fwd_output: SKIPPED\n");
#endif
#ifdef OMF_FIXTURE_SEGINC
    test_seginc_output();
#else
    printf("  seginc_output: SKIPPED\n");
#endif
#ifdef OMF_FIXTURE_UNIT_IDENT
    test_unit_ident_output();
#else
    printf("  unit_ident_output: SKIPPED\n");
#endif
#ifdef OMF_FIXTURE_STRPARM
    test_strparm_output();
#else
    printf("  strparm_output: SKIPPED\n");
#endif
#ifdef OMF_FIXTURE_ARRREC_V4
    test_arrrec_v4_output();
#else
    printf("  arrrec_v4_output: SKIPPED\n");
#endif
#ifdef OMF_FIXTURE_ARRREC_V3
    test_arrrec_v3_output();
#else
    printf("  arrrec_v3_output: SKIPPED\n");
#endif
#ifdef OMF_FIXTURE_ARRREC_V2
    test_arrrec_v2_output();
#else
    printf("  arrrec_v2_output: SKIPPED\n");
#endif
#ifdef OMF_FIXTURE_ARRREC
    test_arrrec_output();
#else
    printf("  arrrec_output: SKIPPED\n");
#endif
    printf("All OMF bridge tests passed.\n");
    return 0;
}
