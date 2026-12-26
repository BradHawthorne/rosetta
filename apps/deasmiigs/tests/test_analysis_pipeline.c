/**
 * @file test_analysis_pipeline.c
 * @brief Integration tests for wired analysis modules
 *
 * Tests the five recently wired analysis modules using synthetic 65816 code:
 * - jump_tables.c: Jump table dispatch detection
 * - tail_calls.c: Tail call pattern detection
 * - call_analysis.c: Call site parameter analysis
 * - func_analysis.c: Register usage and calling conventions
 * - stack_frame.c: Stack frame reconstruction
 *
 * Each test constructs a minimal disasm_context_t with synthetic binary data
 * containing known patterns, then verifies the analysis functions produce
 * the expected results.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>

#include "disasm_internal.h"

/* Register usage flags (from func_analysis.c) */
#define REG_A_READ    0x01
#define REG_A_WRITE   0x02
#define REG_X_READ    0x04
#define REG_X_WRITE   0x08
#define REG_Y_READ    0x10
#define REG_Y_WRITE   0x20
#define REG_S_MODIFY  0x40
#define REG_P_MODIFY  0x80

static int tests_passed = 0;
static int tests_failed = 0;

#define TEST_ASSERT(cond, msg) do { \
    if (cond) { \
        tests_passed++; \
        printf("  PASS: %s\n", msg); \
    } else { \
        tests_failed++; \
        printf("  FAIL: %s (%s:%d)\n", msg, __FILE__, __LINE__); \
    } \
} while(0)

/*===========================================================================
 * Context Setup Helpers
 *===========================================================================*/

/**
 * Create a minimal context for testing analysis functions.
 * Caller must free with free_test_context().
 */
static disasm_context_t* create_test_context(const uint8_t *code, size_t code_size,
                                              uint32_t base_addr) {
    disasm_context_t *ctx = (disasm_context_t*)calloc(1, sizeof(disasm_context_t));
    if (!ctx) return NULL;

    ctx->data = (uint8_t*)malloc(code_size);
    if (!ctx->data) { free(ctx); return NULL; }
    memcpy(ctx->data, code, code_size);
    ctx->data_size = code_size;
    ctx->base_address = base_addr;

    /* Default CPU state: 16-bit A/X/Y (native mode) */
    ctx->cpu_state.m_flag = false;  /* 16-bit accumulator */
    ctx->cpu_state.x_flag = false;  /* 16-bit index */

    return ctx;
}

/**
 * Add function entries to context.
 */
static void add_functions(disasm_context_t *ctx, const uint32_t *entries, size_t count) {
    ctx->functions = (uint32_t*)calloc(count, sizeof(uint32_t));
    ctx->function_count = count;
    ctx->function_capacity = count;
    memcpy(ctx->functions, entries, count * sizeof(uint32_t));
}

/**
 * Add func_info entries to context.
 */
static void add_func_info(disasm_context_t *ctx, const func_info_t *infos, size_t count) {
    ctx->func_info = (func_info_t*)calloc(count, sizeof(func_info_t));
    ctx->func_info_count = count;
    ctx->func_info_capacity = count;
    memcpy(ctx->func_info, infos, count * sizeof(func_info_t));
}

static void free_test_context(disasm_context_t *ctx) {
    if (!ctx) return;
    if (ctx->liveness_results) {
        for (size_t i = 0; i < ctx->liveness_count; i++) {
            free(ctx->liveness_results[i].insts);
        }
    }
    free(ctx->data);
    free(ctx->functions);
    free(ctx->func_info);
    free(ctx->liveness_results);
    free(ctx->patterns);
    free(ctx->call_sites);
    free(ctx->stack_frames);
    free(ctx->tail_calls);
    free(ctx->jump_tables);
    free(ctx);
}

/*===========================================================================
 * Test: Jump Table Detection
 *
 * Binary layout (base=0x1000, size=0x80):
 *   0x1000: ASL A; TAX; JMP ($1060,X)   -- dispatch pattern
 *   0x1005: NOP padding
 *   ...
 *   0x1040: LDA #$01; RTS               -- target 1
 *   0x1044: LDA #$02; RTS               -- target 2
 *   0x1048: LDA #$03; RTS               -- target 3
 *   0x1060: jump table data (.DW $1040, $1044, $1048)
 *===========================================================================*/

static void test_jump_tables(void) {
    printf("\nTesting jump table detection...\n");

    uint8_t code[0x80];
    memset(code, 0xEA, sizeof(code));  /* Fill with NOP */

    /* 0x1000: ASL A; TAX; JMP ($1060,X) */
    code[0x00] = 0x0A;  /* ASL A */
    code[0x01] = 0xAA;  /* TAX */
    code[0x02] = 0x7C;  /* JMP (abs,X) */
    code[0x03] = 0x60;  /* low byte of $1060 */
    code[0x04] = 0x10;  /* high byte of $1060 */

    /* 0x1040: LDA #$01; RTS (target 1) */
    code[0x40] = 0xA9;  /* LDA # (8-bit since we'll use m_flag=true for this) */
    code[0x41] = 0x01;
    code[0x42] = 0x00;
    code[0x43] = 0x60;  /* RTS */

    /* 0x1044: LDA #$02; RTS (target 2) */
    code[0x44] = 0xA9;
    code[0x45] = 0x02;
    code[0x46] = 0x00;
    code[0x47] = 0x60;

    /* 0x1048: LDA #$03; RTS (target 3) */
    code[0x48] = 0xA9;
    code[0x49] = 0x03;
    code[0x4A] = 0x00;
    code[0x4B] = 0x60;

    /* 0x1060: Jump table - 2-byte entries */
    code[0x60] = 0x40; code[0x61] = 0x10;  /* $1040 */
    code[0x62] = 0x44; code[0x63] = 0x10;  /* $1044 */
    code[0x64] = 0x48; code[0x65] = 0x10;  /* $1048 */

    disasm_context_t *ctx = create_test_context(code, sizeof(code), 0x1000);
    TEST_ASSERT(ctx != NULL, "Context created");
    if (!ctx) return;

    /* Run jump table resolution */
    jump_table_t tables[8];
    int count = find_and_resolve_jump_tables(ctx, tables, 8);

    TEST_ASSERT(count >= 1, "Detected at least one jump table");

    if (count >= 1) {
        TEST_ASSERT(tables[0].dispatch_addr == 0x1000,
                    "Dispatch address is 0x1000 (ASL A)");
        TEST_ASSERT(tables[0].table_addr == 0x1060,
                    "Table address is 0x1060");
        TEST_ASSERT(tables[0].is_indirect == true,
                    "Table is indirect (JMP (abs,X))");
        TEST_ASSERT(tables[0].target_count == 3,
                    "Table has 3 entries");
        TEST_ASSERT(tables[0].entry_size == 2,
                    "Entry size is 2 bytes");

        if (tables[0].target_count >= 3) {
            TEST_ASSERT(tables[0].targets[0] == 0x1040,
                        "Target 0 is $1040");
            TEST_ASSERT(tables[0].targets[1] == 0x1044,
                        "Target 1 is $1044");
            TEST_ASSERT(tables[0].targets[2] == 0x1048,
                        "Target 2 is $1048");
        }
    }

    /* Test with NULL context */
    TEST_ASSERT(find_and_resolve_jump_tables(NULL, tables, 8) == 0,
                "NULL context returns 0");

    free_test_context(ctx);
}

/*===========================================================================
 * Test: Tail Call Detection
 *
 * Binary layout (base=0x1000, size=0x40):
 *   0x1000: func_a - has a tail call (JMP $1020)
 *     LDA #$01; STA $10; JMP $1020
 *   0x1020: func_b - normal function (target of tail call)
 *     LDA $10; INC A; RTS
 *===========================================================================*/

static void test_tail_calls(void) {
    printf("\nTesting tail call detection...\n");

    uint8_t code[0x40];
    memset(code, 0xEA, sizeof(code));

    /* 0x1000: func_a */
    code[0x00] = 0xA9; code[0x01] = 0x01; code[0x02] = 0x00;  /* LDA #$0001 */
    code[0x03] = 0x85; code[0x04] = 0x10;                      /* STA $10 */
    code[0x05] = 0x4C; code[0x06] = 0x20; code[0x07] = 0x10;  /* JMP $1020 */

    /* 0x1020: func_b */
    code[0x20] = 0xA5; code[0x21] = 0x10;  /* LDA $10 */
    code[0x22] = 0x1A;                      /* INC A */
    code[0x23] = 0x60;                      /* RTS */

    disasm_context_t *ctx = create_test_context(code, sizeof(code), 0x1000);
    TEST_ASSERT(ctx != NULL, "Context created");
    if (!ctx) return;

    /* Register func_b as a known function entry (required for tail call detection) */
    uint32_t funcs[] = { 0x1000, 0x1020 };
    add_functions(ctx, funcs, 2);

    /* Detect tail calls in func_a */
    tail_call_analysis_t analysis;
    int result = detect_tail_calls(ctx, 0x1000, &analysis);

    TEST_ASSERT(result > 0, "Detected tail calls in func_a");
    TEST_ASSERT(analysis.func_addr == 0x1000, "Analysis reports correct function");
    TEST_ASSERT(analysis.tail_call_count >= 1, "At least one tail call found");

    if (analysis.tail_call_count >= 1) {
        TEST_ASSERT(analysis.tail_calls[0].call_addr == 0x1005,
                    "Tail call at $1005 (JMP instruction)");
        TEST_ASSERT(analysis.tail_calls[0].target_addr == 0x1020,
                    "Tail call target is $1020");
        TEST_ASSERT(analysis.tail_calls[0].type == TAIL_JMP_DIRECT,
                    "Type is TAIL_JMP_DIRECT");
        TEST_ASSERT(analysis.tail_calls[0].is_conditional == false,
                    "Not conditional");
    }

    /* Detect tail calls in func_b (has normal return, no tail calls to known functions) */
    tail_call_analysis_t analysis_b;
    result = detect_tail_calls(ctx, 0x1020, &analysis_b);
    TEST_ASSERT(analysis_b.has_normal_return == true,
                "func_b has normal return (RTS)");

    /* NULL safety */
    TEST_ASSERT(detect_tail_calls(NULL, 0x1000, &analysis) == -1,
                "NULL context returns -1");
    TEST_ASSERT(detect_tail_calls(ctx, 0x1000, NULL) == -1,
                "NULL analysis returns -1");

    free_test_context(ctx);
}

/*===========================================================================
 * Test: Tail Call - JMP Indirect Pattern
 *
 * Tests JMP (abs) pattern as an indirect tail call.
 *===========================================================================*/

static void test_tail_calls_indirect(void) {
    printf("\nTesting indirect tail call detection...\n");

    uint8_t code[0x20];
    memset(code, 0xEA, sizeof(code));

    /* 0x1000: func with JMP ($2000) -- indirect tail call */
    code[0x00] = 0xA9; code[0x01] = 0x01; code[0x02] = 0x00;  /* LDA #$0001 */
    code[0x03] = 0x6C; code[0x04] = 0x00; code[0x05] = 0x20;  /* JMP ($2000) */

    disasm_context_t *ctx = create_test_context(code, sizeof(code), 0x1000);
    if (!ctx) return;

    tail_call_analysis_t analysis;
    detect_tail_calls(ctx, 0x1000, &analysis);

    TEST_ASSERT(analysis.tail_call_count >= 1,
                "Detected indirect tail call");
    if (analysis.tail_call_count >= 1) {
        TEST_ASSERT(analysis.tail_calls[0].type == TAIL_JMP_INDIRECT,
                    "Type is TAIL_JMP_INDIRECT");
    }

    free_test_context(ctx);
}

/*===========================================================================
 * Test: Call Site Analysis
 *
 * Binary layout (base=0x1000, size=0x30):
 *   0x1000: LDA #$01; JSR $1020       -- call with register param
 *   0x1006: LDA #$02; JSL $001020     -- long call
 *   0x100D: RTS
 *   0x1020: target function
 *===========================================================================*/

static void test_call_analysis(void) {
    printf("\nTesting call site analysis...\n");

    uint8_t code[0x30];
    memset(code, 0xEA, sizeof(code));

    /* 0x1000: LDA #$0001 */
    code[0x00] = 0xA9; code[0x01] = 0x01; code[0x02] = 0x00;
    /* 0x1003: JSR $1020 */
    code[0x03] = 0x20; code[0x04] = 0x20; code[0x05] = 0x10;
    /* 0x1006: LDA #$0002 */
    code[0x06] = 0xA9; code[0x07] = 0x02; code[0x08] = 0x00;
    /* 0x1009: JSL $001020 */
    code[0x09] = 0x22; code[0x0A] = 0x20; code[0x0B] = 0x10; code[0x0C] = 0x00;
    /* 0x100D: RTS */
    code[0x0D] = 0x60;

    /* 0x1020: target function - LDA #$00; RTS */
    code[0x20] = 0xA9; code[0x21] = 0x00; code[0x22] = 0x00;
    code[0x23] = 0x60;

    disasm_context_t *ctx = create_test_context(code, sizeof(code), 0x1000);
    TEST_ASSERT(ctx != NULL, "Context created");
    if (!ctx) return;

    /* Run call site analysis */
    analyze_call_sites(ctx);

    TEST_ASSERT(ctx->call_site_count >= 2, "Detected at least 2 call sites");

    if (ctx->call_site_count >= 2) {
        /* First call: JSR $1020 */
        TEST_ASSERT(ctx->call_sites[0].call_addr == 0x1003,
                    "First call at $1003");
        TEST_ASSERT(ctx->call_sites[0].target_addr == 0x1020,
                    "First call target is $1020");
        TEST_ASSERT(ctx->call_sites[0].is_jsl == false,
                    "First call is JSR (not JSL)");

        /* Second call: JSL $001020 */
        TEST_ASSERT(ctx->call_sites[1].call_addr == 0x1009,
                    "Second call at $1009");
        TEST_ASSERT(ctx->call_sites[1].target_addr == 0x001020,
                    "Second call target is $001020");
        TEST_ASSERT(ctx->call_sites[1].is_jsl == true,
                    "Second call is JSL");
    }

    /* Verify parameter detection - LDA before JSR should be detected */
    if (ctx->call_site_count >= 1 && ctx->call_sites[0].param_count > 0) {
        TEST_ASSERT(ctx->call_sites[0].params[0].location == PARAM_LOC_REG_A,
                    "First call has A register parameter");
    }

    /* NULL safety */
    disasm_context_t null_ctx;
    memset(&null_ctx, 0, sizeof(null_ctx));
    analyze_call_sites(&null_ctx);  /* Should not crash */
    TEST_ASSERT(null_ctx.call_site_count == 0,
                "Empty context produces no call sites");

    free_test_context(ctx);
}

/*===========================================================================
 * Test: Function Register Usage Analysis
 *
 * Binary layout (base=0x1000, size=0x20):
 *   0x1000: func using A, X, Y registers
 *     LDA #$01; LDX #$02; LDY #$03; STA $10; RTS
 *===========================================================================*/

static void test_func_analysis(void) {
    printf("\nTesting function register usage analysis...\n");

    uint8_t code[0x20];
    memset(code, 0xEA, sizeof(code));

    /* 0x1000: LDA #$0001 */
    code[0x00] = 0xA9; code[0x01] = 0x01; code[0x02] = 0x00;
    /* 0x1003: LDX #$0002 */
    code[0x03] = 0xA2; code[0x04] = 0x02; code[0x05] = 0x00;
    /* 0x1006: LDY #$0003 */
    code[0x06] = 0xA0; code[0x07] = 0x03; code[0x08] = 0x00;
    /* 0x1009: STA $10 */
    code[0x09] = 0x85; code[0x0A] = 0x10;
    /* 0x100B: RTS */
    code[0x0B] = 0x60;

    disasm_context_t *ctx = create_test_context(code, sizeof(code), 0x1000);
    TEST_ASSERT(ctx != NULL, "Context created");
    if (!ctx) return;

    /* Set up function info */
    func_info_t fi;
    memset(&fi, 0, sizeof(fi));
    fi.entry = 0x1000;
    fi.end = 0x100C;
    add_func_info(ctx, &fi, 1);

    /* Run register usage analysis */
    analyze_register_usage(ctx);

    /* Check that register usage was recorded.
     * get_opcode_reg_usage uses REG_*_READ/REG_*_WRITE flags (not reg_set_t).
     * LDA writes A, LDX writes X, LDY writes Y, STA reads A. */
    TEST_ASSERT(ctx->func_info[0].reg_usage != 0,
                "Register usage is non-zero");
    TEST_ASSERT((ctx->func_info[0].reg_usage & (REG_A_READ | REG_A_WRITE)) != 0,
                "A register detected as used");
    TEST_ASSERT((ctx->func_info[0].reg_usage & REG_X_WRITE) != 0,
                "X register detected as used");
    TEST_ASSERT((ctx->func_info[0].reg_usage & REG_Y_WRITE) != 0,
                "Y register detected as used");

    free_test_context(ctx);
}

/*===========================================================================
 * Test: Calling Convention Detection
 *
 * Binary layout (base=0x1000, size=0x30):
 *   0x1000: Register convention function (loads A, uses X/Y, RTS)
 *   0x1010: Stack convention function (PHx saves, PLx restores, RTS)
 *===========================================================================*/

static void test_calling_conventions(void) {
    printf("\nTesting calling convention detection...\n");

    uint8_t code[0x30];
    memset(code, 0xEA, sizeof(code));

    /* 0x1000: Register-style function */
    code[0x00] = 0xA9; code[0x01] = 0x01; code[0x02] = 0x00;  /* LDA #$0001 */
    code[0x03] = 0x85; code[0x04] = 0x10;                      /* STA $10 */
    code[0x05] = 0x60;                                          /* RTS */

    /* 0x1010: Stack-style function (save/restore) */
    code[0x10] = 0x48;                                          /* PHA */
    code[0x11] = 0xDA;                                          /* PHX */
    code[0x12] = 0xA9; code[0x13] = 0x02; code[0x14] = 0x00;  /* LDA #$0002 */
    code[0x15] = 0xFA;                                          /* PLX */
    code[0x16] = 0x68;                                          /* PLA */
    code[0x17] = 0x60;                                          /* RTS */

    disasm_context_t *ctx = create_test_context(code, sizeof(code), 0x1000);
    TEST_ASSERT(ctx != NULL, "Context created");
    if (!ctx) return;

    /* Set up function info for two functions */
    func_info_t fis[2];
    memset(fis, 0, sizeof(fis));
    fis[0].entry = 0x1000; fis[0].end = 0x1006;
    fis[1].entry = 0x1010; fis[1].end = 0x1018;
    add_func_info(ctx, fis, 2);

    /* Run calling convention analysis */
    analyze_register_usage(ctx);
    analyze_calling_conventions(ctx);

    /* Verify that calling conventions were detected */
    TEST_ASSERT(ctx->func_info[0].call_conv != 0xFF,
                "First function has detected convention");
    TEST_ASSERT(ctx->func_info[1].call_conv != 0xFF,
                "Second function has detected convention");

    free_test_context(ctx);
}

/*===========================================================================
 * Test: Stack Frame Detection (DP Standard)
 *
 * Binary layout (base=0x1000, size=0x40):
 *   0x1000: Standard DP frame function
 *     PHD; TSC; SEC; SBC #$0020; TCS; TCD; ... ; TDC; CLC; ADC #$0020; TCS; PLD; RTL
 *===========================================================================*/

static void test_stack_frame_dp_standard(void) {
    printf("\nTesting stack frame detection (DP standard)...\n");

    uint8_t code[0x40];
    memset(code, 0xEA, sizeof(code));

    /* 0x1000: PHD; TSC; SEC; SBC #$0020; TCS; TCD */
    code[0x00] = 0x0B;                      /* PHD */
    code[0x01] = 0x3B;                      /* TSC */
    code[0x02] = 0x38;                      /* SEC */
    code[0x03] = 0xE9; code[0x04] = 0x20; code[0x05] = 0x00;  /* SBC #$0020 */
    code[0x06] = 0x1B;                      /* TCS */
    code[0x07] = 0x5B;                      /* TCD */

    /* Function body: LDA #$01; STA $03 (DP access) */
    code[0x08] = 0xA9; code[0x09] = 0x01; code[0x0A] = 0x00;
    code[0x0B] = 0x85; code[0x0C] = 0x03;

    /* Epilogue: TDC; CLC; ADC #$0020; TCS; PLD; RTL */
    code[0x0D] = 0x7B;                      /* TDC */
    code[0x0E] = 0x18;                      /* CLC */
    code[0x0F] = 0x69; code[0x10] = 0x20; code[0x11] = 0x00;  /* ADC #$0020 */
    code[0x12] = 0x1B;                      /* TCS */
    code[0x13] = 0x2B;                      /* PLD */
    code[0x14] = 0x6B;                      /* RTL */

    disasm_context_t *ctx = create_test_context(code, sizeof(code), 0x1000);
    TEST_ASSERT(ctx != NULL, "Context created");
    if (!ctx) return;

    /* Register function */
    uint32_t funcs[] = { 0x1000 };
    add_functions(ctx, funcs, 1);

    func_info_t fi;
    memset(&fi, 0, sizeof(fi));
    fi.entry = 0x1000;
    fi.end = 0x1015;
    add_func_info(ctx, &fi, 1);

    /* Run stack frame analysis */
    analyze_stack_frames(ctx);

    TEST_ASSERT(ctx->stack_frame_count >= 1,
                "Detected at least one stack frame");

    if (ctx->stack_frame_count >= 1) {
        frame_info_t *frame = &ctx->stack_frames[0];
        TEST_ASSERT(frame->type == FRAME_DP_STANDARD,
                    "Frame type is DP_STANDARD");
        TEST_ASSERT(frame->local_size == 0x20,
                    "Local size is $20");
        TEST_ASSERT(frame->saves_dp == true,
                    "Saves DP register");
    }

    free_test_context(ctx);
}

/*===========================================================================
 * Test: Stack Frame Detection (Push Only)
 *
 * Binary layout (base=0x1000, size=0x20):
 *   0x1000: Push-only frame function
 *     PHX; PHY; ... ; PLY; PLX; RTS
 *===========================================================================*/

static void test_stack_frame_push_only(void) {
    printf("\nTesting stack frame detection (push only)...\n");

    uint8_t code[0x20];
    memset(code, 0xEA, sizeof(code));

    /* 0x1000: PHX; PHY */
    code[0x00] = 0xDA;  /* PHX */
    code[0x01] = 0x5A;  /* PHY */

    /* Body: LDA #$01 */
    code[0x02] = 0xA9; code[0x03] = 0x01; code[0x04] = 0x00;

    /* Epilogue: PLY; PLX; RTS */
    code[0x05] = 0x7A;  /* PLY */
    code[0x06] = 0xFA;  /* PLX */
    code[0x07] = 0x60;  /* RTS */

    disasm_context_t *ctx = create_test_context(code, sizeof(code), 0x1000);
    if (!ctx) return;

    uint32_t funcs[] = { 0x1000 };
    add_functions(ctx, funcs, 1);

    func_info_t fi;
    memset(&fi, 0, sizeof(fi));
    fi.entry = 0x1000;
    fi.end = 0x1008;
    add_func_info(ctx, &fi, 1);

    analyze_stack_frames(ctx);

    TEST_ASSERT(ctx->stack_frame_count >= 1,
                "Detected push-only frame");

    if (ctx->stack_frame_count >= 1) {
        frame_info_t *frame = &ctx->stack_frames[0];
        TEST_ASSERT(frame->type == FRAME_PUSH_ONLY,
                    "Frame type is PUSH_ONLY");
        TEST_ASSERT(frame->saves_x == true, "Saves X");
        TEST_ASSERT(frame->saves_y == true, "Saves Y");
    }

    free_test_context(ctx);
}

/*===========================================================================
 * Test: Stack Frame Detection (No Frame)
 *
 * A simple function with no prologue should produce FRAME_NONE.
 *===========================================================================*/

static void test_stack_frame_none(void) {
    printf("\nTesting stack frame detection (no frame)...\n");

    uint8_t code[0x10];
    memset(code, 0xEA, sizeof(code));

    /* 0x1000: LDA #$01; RTS (no frame) */
    code[0x00] = 0xA9; code[0x01] = 0x01; code[0x02] = 0x00;
    code[0x03] = 0x60;

    disasm_context_t *ctx = create_test_context(code, sizeof(code), 0x1000);
    if (!ctx) return;

    uint32_t funcs[] = { 0x1000 };
    add_functions(ctx, funcs, 1);

    func_info_t fi;
    memset(&fi, 0, sizeof(fi));
    fi.entry = 0x1000;
    fi.end = 0x1004;
    add_func_info(ctx, &fi, 1);

    analyze_stack_frames(ctx);

    TEST_ASSERT(ctx->stack_frame_count >= 1,
                "Frame entry created for function");

    if (ctx->stack_frame_count >= 1) {
        TEST_ASSERT(ctx->stack_frames[0].type == FRAME_NONE,
                    "Frame type is FRAME_NONE");
    }

    free_test_context(ctx);
}

/*===========================================================================
 * Test: Jump Table - Direct JMP (abs,X) without ASL prefix
 *===========================================================================*/

static void test_jump_table_direct(void) {
    printf("\nTesting direct JMP (abs,X) jump table...\n");

    uint8_t code[0x40];
    memset(code, 0xEA, sizeof(code));

    /* 0x1000: JMP ($1020,X) -- direct indexed indirect */
    code[0x00] = 0x7C;
    code[0x01] = 0x20;  /* low byte of $1020 */
    code[0x02] = 0x10;  /* high byte of $1020 */

    /* 0x1010: target 1 - LDA; RTS */
    code[0x10] = 0xA9; code[0x11] = 0x01; code[0x12] = 0x00;
    code[0x13] = 0x60;

    /* 0x1014: target 2 - LDX; RTS */
    code[0x14] = 0xA2; code[0x15] = 0x02; code[0x16] = 0x00;
    code[0x17] = 0x60;

    /* 0x1020: Jump table data */
    code[0x20] = 0x10; code[0x21] = 0x10;  /* $1010 */
    code[0x22] = 0x14; code[0x23] = 0x10;  /* $1014 */

    disasm_context_t *ctx = create_test_context(code, sizeof(code), 0x1000);
    if (!ctx) return;

    jump_table_t tables[8];
    int count = find_and_resolve_jump_tables(ctx, tables, 8);

    TEST_ASSERT(count >= 1, "Found direct jump table");
    if (count >= 1) {
        TEST_ASSERT(tables[0].target_count == 2, "Has 2 targets");
        TEST_ASSERT(tables[0].dispatch_addr == 0x1000,
                    "Dispatch at $1000");
    }

    free_test_context(ctx);
}

/*===========================================================================
 * Test: Liveness Pipeline Preserves Caller Buffers
 *
 * Ensures analyze_register_liveness does not drop preallocated inst buffers
 * when called through analyze_all_liveness.
 *===========================================================================*/

static void test_liveness_pipeline_buffers(void) {
    printf("\nTesting liveness pipeline buffer ownership...\n");

    uint8_t code[0x20];
    memset(code, 0xEA, sizeof(code));

    /* Function 1 at $1000: LDA #$0001; RTS */
    code[0x00] = 0xA9; code[0x01] = 0x01; code[0x02] = 0x00;
    code[0x03] = 0x60;

    /* Function 2 at $1010: LDX #$0002; RTS */
    code[0x10] = 0xA2; code[0x11] = 0x02; code[0x12] = 0x00;
    code[0x13] = 0x60;

    disasm_context_t *ctx = create_test_context(code, sizeof(code), 0x1000);
    if (!ctx) return;

    uint32_t funcs[] = { 0x1000, 0x1010 };
    add_functions(ctx, funcs, 2);

    analyze_all_liveness(ctx);

    TEST_ASSERT(ctx->liveness_count == 2, "Generated liveness result per function");

    for (size_t i = 0; i < ctx->liveness_count; i++) {
        TEST_ASSERT(ctx->liveness_results[i].insts != NULL,
                    "Liveness result retains instruction buffer");
        TEST_ASSERT(ctx->liveness_results[i].inst_capacity == 256,
                    "Liveness result preserves caller-provided capacity");
        TEST_ASSERT(ctx->liveness_results[i].inst_count > 0,
                    "Liveness result contains instruction entries");
    }

    free_test_context(ctx);
}

/*===========================================================================
 * Test: Jump Table - JSL Dispatch Table
 *===========================================================================*/

static void test_jump_table_jsl_dispatch(void) {
    printf("\nTesting JSL dispatch table detection...\n");

    uint8_t code[0x60];
    memset(code, 0xEA, sizeof(code));

    /* 0x2000: JSL $002010 (dispatch table start) */
    code[0x00] = 0x22;
    code[0x01] = 0x10;  /* low byte */
    code[0x02] = 0x20;  /* high byte */
    code[0x03] = 0x00;  /* bank */

    /* 0x2010: JSL $003000, JSL $003010, JSL $003020 */
    code[0x10] = 0x22; code[0x11] = 0x00; code[0x12] = 0x30; code[0x13] = 0x00;
    code[0x14] = 0x22; code[0x15] = 0x10; code[0x16] = 0x30; code[0x17] = 0x00;
    code[0x18] = 0x22; code[0x19] = 0x20; code[0x1A] = 0x30; code[0x1B] = 0x00;

    disasm_context_t *ctx = create_test_context(code, sizeof(code), 0x2000);
    if (!ctx) return;

    jump_table_t tables[8];
    int count = find_and_resolve_jump_tables(ctx, tables, 8);

    TEST_ASSERT(count >= 1, "Found JSL dispatch table");
    if (count >= 1) {
        TEST_ASSERT(tables[0].table_addr == 0x2010, "Table address is $2010");
        TEST_ASSERT(tables[0].entry_size == 4, "Entry size is 4 bytes");
        TEST_ASSERT(tables[0].target_count == 3, "Has 3 targets");
    }

    free_test_context(ctx);
}

/*===========================================================================
 * Test: Call Analysis - Toolbox Call Pattern
 *
 * Tests JSL $E10000 (Toolbox dispatch) detection.
 *===========================================================================*/

static void test_call_analysis_toolbox(void) {
    printf("\nTesting toolbox call detection...\n");

    uint8_t code[0x20];
    memset(code, 0xEA, sizeof(code));

    /* Push tool number then JSL $E10000 */
    /* 0x1000: PEA $0901 (NewHandle) */
    code[0x00] = 0xF4; code[0x01] = 0x01; code[0x02] = 0x09;
    /* 0x1003: JSL $E10000 */
    code[0x03] = 0x22; code[0x04] = 0x00; code[0x05] = 0x00; code[0x06] = 0xE1;
    /* 0x1007: RTS */
    code[0x07] = 0x60;

    disasm_context_t *ctx = create_test_context(code, sizeof(code), 0x1000);
    if (!ctx) return;

    analyze_call_sites(ctx);

    TEST_ASSERT(ctx->call_site_count >= 1, "Detected call site");
    if (ctx->call_site_count >= 1) {
        TEST_ASSERT(ctx->call_sites[0].target_addr == 0xE10000,
                    "Target is Toolbox dispatch ($E10000)");
        TEST_ASSERT(ctx->call_sites[0].is_jsl == true,
                    "Call is JSL");
        TEST_ASSERT(ctx->call_sites[0].is_toolbox_call == true,
                    "Identified as Toolbox call");
    }

    free_test_context(ctx);
}

/*===========================================================================
 * Test: Multiple functions with mixed patterns
 *
 * Integration test combining multiple analysis types on one binary.
 *===========================================================================*/

static void test_combined_analysis(void) {
    printf("\nTesting combined analysis on multi-function binary...\n");

    uint8_t code[0x100];
    memset(code, 0xEA, sizeof(code));

    /* func_main at 0x1000: has frame + call */
    code[0x00] = 0x0B;                      /* PHD */
    code[0x01] = 0x3B;                      /* TSC */
    code[0x02] = 0x38;                      /* SEC */
    code[0x03] = 0xE9; code[0x04] = 0x10; code[0x05] = 0x00;  /* SBC #$0010 */
    code[0x06] = 0x1B;                      /* TCS */
    code[0x07] = 0x5B;                      /* TCD */
    code[0x08] = 0x20; code[0x09] = 0x30; code[0x0A] = 0x10;  /* JSR $1030 */
    code[0x0B] = 0x2B;                      /* PLD */
    code[0x0C] = 0x6B;                      /* RTL */

    /* func_dispatch at 0x1030: jump table */
    code[0x30] = 0x0A;                      /* ASL A */
    code[0x31] = 0xAA;                      /* TAX */
    code[0x32] = 0x7C; code[0x33] = 0x80; code[0x34] = 0x10;  /* JMP ($1080,X) */

    /* func_handler1 at 0x1050 */
    code[0x50] = 0xA9; code[0x51] = 0x01; code[0x52] = 0x00;  /* LDA #$0001 */
    code[0x53] = 0x60;                      /* RTS */

    /* func_handler2 at 0x1060: tail call to handler1 */
    code[0x60] = 0xA9; code[0x61] = 0x02; code[0x62] = 0x00;  /* LDA #$0002 */
    code[0x63] = 0x4C; code[0x64] = 0x50; code[0x65] = 0x10;  /* JMP $1050 */

    /* Jump table at 0x1080 */
    code[0x80] = 0x50; code[0x81] = 0x10;  /* $1050 */
    code[0x82] = 0x60; code[0x83] = 0x10;  /* $1060 */

    disasm_context_t *ctx = create_test_context(code, sizeof(code), 0x1000);
    if (!ctx) return;

    uint32_t funcs[] = { 0x1000, 0x1030, 0x1050, 0x1060 };
    add_functions(ctx, funcs, 4);

    func_info_t fis[4];
    memset(fis, 0, sizeof(fis));
    fis[0].entry = 0x1000; fis[0].end = 0x100D;
    fis[1].entry = 0x1030; fis[1].end = 0x1035;
    fis[2].entry = 0x1050; fis[2].end = 0x1054;
    fis[3].entry = 0x1060; fis[3].end = 0x1066;
    add_func_info(ctx, fis, 4);

    /* Run all analyses */
    jump_table_t tables[8];
    int jt_count = find_and_resolve_jump_tables(ctx, tables, 8);

    tail_call_analysis_t tail_result;
    detect_tail_calls(ctx, 0x1060, &tail_result);

    analyze_call_sites(ctx);
    analyze_register_usage(ctx);
    analyze_calling_conventions(ctx);
    analyze_stack_frames(ctx);

    /* Verify jump table */
    TEST_ASSERT(jt_count >= 1, "Jump table detected in combined binary");
    if (jt_count >= 1) {
        TEST_ASSERT(tables[0].target_count == 2,
                    "Jump table has 2 entries");
    }

    /* Verify tail call */
    TEST_ASSERT(tail_result.tail_call_count >= 1,
                "Tail call detected in func_handler2");

    /* Verify call sites */
    TEST_ASSERT(ctx->call_site_count >= 1,
                "Call sites detected (JSR in func_main)");

    /* Verify stack frames */
    TEST_ASSERT(ctx->stack_frame_count >= 1,
                "Stack frames detected");

    /* Verify func analysis ran */
    TEST_ASSERT(ctx->func_info[0].reg_usage != 0 ||
                ctx->func_info[2].reg_usage != 0,
                "Register usage analyzed for at least one function");

    free_test_context(ctx);
}

/*===========================================================================
 * Test: Edge Cases
 *===========================================================================*/

static void test_edge_cases(void) {
    printf("\nTesting edge cases...\n");

    /* Empty context */
    disasm_context_t *ctx = create_test_context((uint8_t[]){0x60}, 1, 0x1000);
    if (!ctx) return;

    jump_table_t tables[4];
    TEST_ASSERT(find_and_resolve_jump_tables(ctx, tables, 4) == 0,
                "No jump tables in minimal binary");

    analyze_call_sites(ctx);
    TEST_ASSERT(ctx->call_site_count == 0,
                "No call sites in RTS-only binary");

    /* Stack frames with no functions registered */
    analyze_stack_frames(ctx);
    TEST_ASSERT(ctx->stack_frame_count == 0,
                "No frames without function entries");

    free_test_context(ctx);

    /* resolve_jump_table with out-of-range address */
    ctx = create_test_context((uint8_t[]){0xEA, 0xEA}, 2, 0x1000);
    if (!ctx) return;

    jump_table_t single;
    TEST_ASSERT(resolve_jump_table(ctx, 0x9000, 2, 8, &single) == 0,
                "Out-of-range table addr returns 0");
    TEST_ASSERT(resolve_jump_table(ctx, 0x1000, 2, 8, &single) == 0,
                "Table pointing to NOPs returns 0");

    free_test_context(ctx);

    /* Incomplete ASL/TAX/JMP pattern near end should not read out of bounds */
    ctx = create_test_context((uint8_t[]){0x0A, 0xAA, 0x7C, 0x20}, 4, 0x1000);
    if (!ctx) return;
    TEST_ASSERT(find_and_resolve_jump_tables(ctx, tables, 4) == 0,
                "Incomplete jump table pattern does not overread");
    free_test_context(ctx);
}

/*===========================================================================
 * Test: get_opcode_reg_usage utility
 *===========================================================================*/

static void test_opcode_reg_usage(void) {
    printf("\nTesting get_opcode_reg_usage...\n");

    /* LDA # writes A */
    uint8_t usage = get_opcode_reg_usage(0xA9);  /* LDA # */
    TEST_ASSERT((usage & REG_A_WRITE) != 0, "LDA # writes A register");

    /* LDX # writes X */
    usage = get_opcode_reg_usage(0xA2);  /* LDX # */
    TEST_ASSERT((usage & REG_X_WRITE) != 0, "LDX # writes X register");

    /* LDY # writes Y */
    usage = get_opcode_reg_usage(0xA0);  /* LDY # */
    TEST_ASSERT((usage & REG_Y_WRITE) != 0, "LDY # writes Y register");

    /* PHA reads A and modifies S */
    usage = get_opcode_reg_usage(0x48);  /* PHA */
    TEST_ASSERT((usage & REG_A_READ) != 0, "PHA reads A register");
    TEST_ASSERT((usage & REG_S_MODIFY) != 0, "PHA modifies stack");

    /* Ledger DSM-10.  The classification was by OPCODE only, so `LDA $1234,X`
     * recorded REG_A_WRITE and NOT that X was read.  Anything asking "is X live
     * here?" -- parameter detection, the emitted signature, dead-store analysis
     * -- was told that a loop indexing through a table does not use X, which is
     * where X is most obviously alive.  The index register a form reads is a
     * property of the addressing MODE, so it is derived from the opcode table
     * rather than by extending the case list by forty entries.
     *
     * The unindexed neighbours are asserted alongside: a rule that marks every
     * opcode as reading X would satisfy the first three assertions on its own. */
    usage = get_opcode_reg_usage(0xBD);  /* LDA abs,X */
    TEST_ASSERT((usage & REG_X_READ) != 0, "LDA abs,X reads X");
    TEST_ASSERT((usage & REG_A_WRITE) != 0, "LDA abs,X still writes A");
    usage = get_opcode_reg_usage(0xB9);  /* LDA abs,Y */
    TEST_ASSERT((usage & REG_Y_READ) != 0, "LDA abs,Y reads Y");
    usage = get_opcode_reg_usage(0x91);  /* STA (dp),Y */
    TEST_ASSERT((usage & REG_Y_READ) != 0, "STA (dp),Y reads Y");
    TEST_ASSERT((usage & REG_A_READ) != 0, "STA (dp),Y still reads A");
    usage = get_opcode_reg_usage(0xA1);  /* LDA (dp,X) */
    TEST_ASSERT((usage & REG_X_READ) != 0, "LDA (dp,X) reads X");

    usage = get_opcode_reg_usage(0xAD);  /* LDA abs -- no index */
    TEST_ASSERT((usage & REG_X_READ) == 0, "LDA abs does NOT read X");
    TEST_ASSERT((usage & REG_Y_READ) == 0, "LDA abs does NOT read Y");
    usage = get_opcode_reg_usage(0xA9);  /* LDA # -- no index */
    TEST_ASSERT((usage & (REG_X_READ | REG_Y_READ)) == 0,
                "LDA # does NOT read an index register");

    /* TAX reads A and writes X */
    usage = get_opcode_reg_usage(0xAA);  /* TAX */
    TEST_ASSERT((usage & REG_A_READ) != 0, "TAX reads A register");
    TEST_ASSERT((usage & REG_X_WRITE) != 0, "TAX writes X register");

    /* STA reads A */
    usage = get_opcode_reg_usage(0x85);  /* STA dp */
    TEST_ASSERT((usage & REG_A_READ) != 0, "STA reads A register");

    /* ADC reads and writes A, modifies P */
    usage = get_opcode_reg_usage(0x69);  /* ADC # */
    TEST_ASSERT((usage & REG_A_READ) != 0, "ADC reads A register");
    TEST_ASSERT((usage & REG_A_WRITE) != 0, "ADC writes A register");
    TEST_ASSERT((usage & REG_P_MODIFY) != 0, "ADC modifies flags");
}

/*===========================================================================
 * Main
 *===========================================================================*/

int main(void) {
    printf("=== Analysis Pipeline Integration Tests ===\n");

    /* Jump table tests */
    test_jump_tables();
    test_jump_table_direct();
    test_jump_table_jsl_dispatch();

    /* Tail call tests */
    test_tail_calls();
    test_tail_calls_indirect();

    /* Call analysis tests */
    test_call_analysis();
    test_call_analysis_toolbox();

    /* Function analysis tests */
    test_func_analysis();
    test_calling_conventions();
    test_opcode_reg_usage();

    /* Stack frame tests */
    test_stack_frame_dp_standard();
    test_stack_frame_push_only();
    test_stack_frame_none();
    test_liveness_pipeline_buffers();

    /* Combined integration test */
    test_combined_analysis();

    /* Edge cases */
    test_edge_cases();

    printf("\n=== Results ===\n");
    printf("Passed: %d\n", tests_passed);
    printf("Failed: %d\n", tests_failed);

    return tests_failed > 0 ? 1 : 0;
}
