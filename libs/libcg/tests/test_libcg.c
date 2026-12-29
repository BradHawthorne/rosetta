/**
 * @file test_libcg.c
 * @brief Unit tests for libcg code generator library
 *
 * Tests the p-code IR builder and 65816 assembly output.
 */

#include "libcg.h"
#include "libcg_codegen.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int tests_run = 0;
static int tests_passed = 0;

#define TEST(name) do { \
    tests_run++; \
    printf("  %-50s ", #name); \
    if (test_##name()) { \
        tests_passed++; \
        printf("PASS\n"); \
    } else { \
        printf("FAIL\n"); \
    } \
} while(0)

#define ASSERT(cond) do { if (!(cond)) { printf("[line %d: %s] ", __LINE__, #cond); return 0; } } while(0)

static int count_line_range(const char *start, const char *end, const char *line);
static int range_has(const char *start, const char *end, const char *needle);

/*===========================================================================
 * Helper: capture assembly output as string
 *===========================================================================*/

static char *generate_to_string(cg_builder_t *b) {
    /* Write to temp file, then read back */
    const char *tmpname = "test_libcg_output.tmp";
    FILE *f = fopen(tmpname, "w+b");
    if (!f) return NULL;

    int rc = cg_generate(b, f);
    if (rc != 0) {
        fclose(f);
        remove(tmpname);
        return NULL;
    }

    long size = ftell(f);
    fseek(f, 0, SEEK_SET);

    char *buf = malloc(size + 1);
    if (buf) {
        size_t got = fread(buf, 1, size, f);
        buf[got] = '\0';
    }
    fclose(f);
    remove(tmpname);
    return buf;
}

/*===========================================================================
 * Test: Library version
 *===========================================================================*/

static int test_version(void) {
    const char *v = libcg_version();
    ASSERT(v != NULL);
    ASSERT(strcmp(v, "0.1.0") == 0);

    uint32_t num = libcg_version_num();
    ASSERT(num == 0x000100);  /* 0.1.0 */
    return 1;
}

/*===========================================================================
 * Test: Builder create/free
 *===========================================================================*/

static int test_builder_lifecycle(void) {
    cg_config_t cfg = CG_CONFIG_DEFAULT;
    cg_builder_t *b = cg_builder_create(&cfg);
    ASSERT(b != NULL);

    /* Should start with zero IR nodes */
    ASSERT(cg_ir_count(b) == 0);

    cg_builder_free(b);
    return 1;
}

/*===========================================================================
 * Test: P-code name lookup
 *===========================================================================*/

static int test_pcode_names(void) {
    ASSERT(strcmp(cg_pcode_name(PC_ENT), "PC_ENT") == 0);
    ASSERT(strcmp(cg_pcode_name(PC_RET), "PC_RET") == 0);
    ASSERT(strcmp(cg_pcode_name(PC_LDC), "PC_LDC") == 0);
    ASSERT(strcmp(cg_pcode_name(PC_ADI), "PC_ADI") == 0);
    ASSERT(strcmp(cg_pcode_name(DC_GLB), "DC_GLB") == 0);
    ASSERT(strcmp(cg_pcode_name(DC_LAB), "DC_LAB") == 0);
    return 1;
}

/*===========================================================================
 * Test: New label allocation
 *===========================================================================*/

static int test_label_alloc(void) {
    cg_config_t cfg = CG_CONFIG_DEFAULT;
    cg_builder_t *b = cg_builder_create(&cfg);
    ASSERT(b != NULL);

    int l1 = cg_new_label(b);
    int l2 = cg_new_label(b);
    int l3 = cg_new_label(b);
    ASSERT(l1 >= 0);
    ASSERT(l2 == l1 + 1);
    ASSERT(l3 == l2 + 1);

    cg_builder_free(b);
    return 1;
}

/*===========================================================================
 * Test: IR node creation (load constant + store local + return)
 *===========================================================================*/

static int test_ir_build(void) {
    cg_config_t cfg = CG_CONFIG_DEFAULT;
    cg_builder_t *b = cg_builder_create(&cfg);

    cg_begin_function(b, "test_func", 2, 0);
    ASSERT(cg_ir_count(b) > 0);  /* PC_ENT should be emitted */

    cg_emit_ldc_word(b, 42);
    cg_emit_store_local(b, 1, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    /* Should have several IR nodes now */
    ASSERT(cg_ir_count(b) > 3);

    cg_builder_free(b);
    return 1;
}

/*===========================================================================
 * Test: Simple function generates valid assembly
 *
 * Build: int test(void) { return 42; }
 * Expected assembly includes: PROC, LDA #$002A, RTL, ENDP
 *===========================================================================*/

static int test_simple_return(void) {
    cg_config_t cfg = CG_CONFIG_DEFAULT;
    cg_builder_t *b = cg_builder_create(&cfg);

    cg_begin_function(b, "test", 0, 0);
    cg_emit_ldc_word(b, 42);       /* Push 42 */
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    char *asm_out = generate_to_string(b);
    ASSERT(asm_out != NULL);

    /* Verify key elements of the assembly */
    ASSERT(strstr(asm_out, "test") != NULL);        /* Function name */
    ASSERT(strstr(asm_out, "PROC") != NULL);         /* PROC directive */
    /* Peephole may convert LDA #imm + PHA → PEA #imm */
    ASSERT(strstr(asm_out, "#$002A") != NULL);       /* Value 42 present */
    ASSERT(strstr(asm_out, "RTL") != NULL);           /* Return */
    ASSERT(strstr(asm_out, "ENDP") != NULL);          /* ENDP directive */
    ASSERT(strstr(asm_out, "END") != NULL);           /* File footer */

    free(asm_out);
    cg_builder_free(b);
    return 1;
}

/*===========================================================================
 * Test: Function with local variable
 *
 * Build: void set_local(void) { int x = 10; }
 * Expected: stack frame setup, LDA #10, STA dp_offset
 *===========================================================================*/

static int test_local_variable(void) {
    cg_config_t cfg = CG_CONFIG_DEFAULT;
    cg_builder_t *b = cg_builder_create(&cfg);

    cg_begin_function(b, "set_local", 2, 0);  /* 2 bytes of locals */
    cg_emit_ldc_word(b, 10);
    cg_emit_store_local(b, 1, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    char *asm_out = generate_to_string(b);
    ASSERT(asm_out != NULL);

    /* Verify stack frame prologue/epilogue */
    ASSERT(strstr(asm_out, "TSC") != NULL);
    ASSERT(strstr(asm_out, "SBC") != NULL);
    ASSERT(strstr(asm_out, "PHD") != NULL);
    ASSERT(strstr(asm_out, "TCD") != NULL);
    ASSERT(strstr(asm_out, "PLD") != NULL);

    /* Verify constant load and local store */
    ASSERT(strstr(asm_out, "LDA #$000A") != NULL);  /* 10 */
    ASSERT(strstr(asm_out, "STA 1") != NULL);        /* Store to DP offset 1 */

    free(asm_out);
    cg_builder_free(b);
    return 1;
}

/*===========================================================================
 * Test: Global variable declaration and access
 *===========================================================================*/

static int test_global_variable(void) {
    cg_config_t cfg = CG_CONFIG_DEFAULT;
    cg_builder_t *b = cg_builder_create(&cfg);

    cg_decl_global(b, "counter", CG_TYPE_WORD, 2);

    cg_begin_function(b, "inc_counter", 0, 0);
    cg_emit_load_global(b, "counter", CG_TYPE_WORD);
    cg_emit_inc(b, 1, CG_TYPE_WORD);
    cg_emit_store_global(b, "counter", CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    char *asm_out = generate_to_string(b);
    ASSERT(asm_out != NULL);

    /* Global should appear as DS directive */
    ASSERT(strstr(asm_out, "counter") != NULL);
    ASSERT(strstr(asm_out, "DS 2") != NULL);

    /* Should load/store the global */
    ASSERT(strstr(asm_out, "LDA counter") != NULL);
    ASSERT(strstr(asm_out, "STA counter") != NULL);

    free(asm_out);
    cg_builder_free(b);
    return 1;
}

/*===========================================================================
 * Test: FAR global variable (Phase 6 far-data MVP)
 *
 * A far global must be accessed with forced-LONG addressing (LDAL/STAL,
 * the `>label` long-force) so the access is bank-independent under the
 * DBR=$00 data model — NOT plain DBR-relative absolute that wraps to bank 0.
 * Near globals must stay byte-identical (additive guarantee).
 *===========================================================================*/

static int test_far_global_variable(void) {
    cg_config_t cfg = CG_CONFIG_DEFAULT;
    cg_builder_t *b = cg_builder_create(&cfg);

    cg_decl_global(b, "farctr", CG_TYPE_WORD, 2);

    cg_begin_function(b, "inc_far", 0, 0);
    cg_emit_load_global_far(b, "farctr", CG_TYPE_WORD);
    cg_emit_inc(b, 1, CG_TYPE_WORD);
    cg_emit_store_global_far(b, "farctr", CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    char *asm_out = generate_to_string(b);
    ASSERT(asm_out != NULL);

    /* Hand reference: far load/store MUST use the `>` long-force prefix so
     * asmiigs assembles LDAL ($AF) / STAL ($8F), not absolute ($AD/$8D). */
    ASSERT(strstr(asm_out, "LDA >farctr") != NULL);
    ASSERT(strstr(asm_out, "STA >farctr") != NULL);
    /* And it must NOT emit the near (DBR-relative) form for this global. */
    ASSERT(strstr(asm_out, "LDA farctr\n") == NULL);
    ASSERT(strstr(asm_out, "STA farctr\n") == NULL);

    free(asm_out);
    cg_builder_free(b);
    return 1;
}

/* Additive guarantee: the NEAR global path is byte-identical (no `>`). */
static int test_near_global_unchanged(void) {
    cg_config_t cfg = CG_CONFIG_DEFAULT;
    cg_builder_t *b = cg_builder_create(&cfg);

    cg_decl_global(b, "nearctr", CG_TYPE_WORD, 2);
    cg_begin_function(b, "inc_near", 0, 0);
    cg_emit_load_global(b, "nearctr", CG_TYPE_WORD);
    cg_emit_store_global(b, "nearctr", CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    char *asm_out = generate_to_string(b);
    ASSERT(asm_out != NULL);
    ASSERT(strstr(asm_out, "LDA nearctr") != NULL);
    ASSERT(strstr(asm_out, "STA nearctr") != NULL);
    ASSERT(strstr(asm_out, ">nearctr") == NULL);   /* never forced-long */

    free(asm_out);
    cg_builder_free(b);
    return 1;
}

/*===========================================================================
 * Test: Arithmetic (add two locals)
 *
 * Build: int add(int a, int b) { return a + b; }
 *===========================================================================*/

/* Word subtract used to copy b through X and back onto the stack
 * (PLA / TAX / PLA / PHX / SEC / SBC 1,S / PLX / PHA): 9 bytes.
 * The subtract itself only needs a at 3,S and b at 1,S. */
static int test_word_sub_inplace(void) {
    cg_config_t cfg = CG_CONFIG_DEFAULT;
    cfg.native_peephole = false;
    cg_builder_t *b = cg_builder_create(&cfg);
    ASSERT(b != NULL);

    cg_begin_function(b, "sub", 0, 4);
    cg_emit_load_local(b, 1, CG_TYPE_WORD);
    cg_emit_load_local(b, 3, CG_TYPE_WORD);
    cg_emit_binop(b, PC_SBI, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    char *asm_out = generate_to_string(b);
    ASSERT(asm_out != NULL);
    ASSERT(strstr(asm_out,
        "        LDA 3,S\n"
        "        SEC\n"
        "        SBC 1,S\n"
        "        STA 3,S\n"
        "        PLA\n") != NULL);
    ASSERT(strstr(asm_out, "        TAX\n") == NULL);
    ASSERT(strstr(asm_out, "        PHX\n") == NULL);

    free(asm_out);
    cg_builder_free(b);
    return 1;
}

static int test_arithmetic(void) {
    cg_config_t cfg = CG_CONFIG_DEFAULT;
    cg_builder_t *b = cg_builder_create(&cfg);

    cg_begin_function(b, "add", 0, 4);   /* No locals, 4 bytes of params */
    cg_emit_load_local(b, 1, CG_TYPE_WORD);   /* Load a */
    cg_emit_load_local(b, 3, CG_TYPE_WORD);   /* Load b */
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);   /* a + b */
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    char *asm_out = generate_to_string(b);
    ASSERT(asm_out != NULL);

    /* Should have CLC/ADC sequence for addition */
    ASSERT(strstr(asm_out, "CLC") != NULL);
    ASSERT(strstr(asm_out, "ADC") != NULL);

    free(asm_out);
    cg_builder_free(b);
    return 1;
}

/*===========================================================================
 * Test: Control flow (if/else pattern)
 *
 * Build: if (x == 0) goto L1; ... L1:
 *===========================================================================*/

static int test_control_flow(void) {
    cg_config_t cfg = CG_CONFIG_DEFAULT;
    cg_builder_t *b = cg_builder_create(&cfg);

    int l_else = cg_new_label(b);
    int l_end = cg_new_label(b);

    cg_begin_function(b, "branch_test", 2, 0);
    cg_emit_load_local(b, 1, CG_TYPE_WORD);
    cg_emit_fjp(b, l_else);                    /* if (x == 0) goto else */
    cg_emit_ldc_word(b, 1);
    cg_emit_store_local(b, 1, CG_TYPE_WORD);
    cg_emit_ujp(b, l_end);                     /* goto end */
    cg_emit_label(b, l_else);
    cg_emit_ldc_word(b, 0);
    cg_emit_store_local(b, 1, CG_TYPE_WORD);
    cg_emit_label(b, l_end);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    char *asm_out = generate_to_string(b);
    ASSERT(asm_out != NULL);

    /* Should contain branch and labels */
    ASSERT(strstr(asm_out, "BEQ") != NULL || strstr(asm_out, "BNE") != NULL);
    ASSERT(strstr(asm_out, "_L") != NULL);   /* Local labels */
    ASSERT(strstr(asm_out, "BRA") != NULL || strstr(asm_out, "JMP") != NULL);

    free(asm_out);
    cg_builder_free(b);
    return 1;
}

/*===========================================================================
 * Test: Function call
 *===========================================================================*/

static int test_function_call(void) {
    cg_config_t cfg = CG_CONFIG_DEFAULT;
    cg_builder_t *b = cg_builder_create(&cfg);

    cg_begin_function(b, "caller", 0, 0);
    cg_emit_ldc_word(b, 5);
    cg_emit_call(b, "callee", 2, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    char *asm_out = generate_to_string(b);
    ASSERT(asm_out != NULL);

    /* Should emit JSL to the callee */
    ASSERT(strstr(asm_out, "JSL callee") != NULL);

    free(asm_out);
    cg_builder_free(b);
    return 1;
}

/*===========================================================================
 * Test: String constant
 *===========================================================================*/

static int test_string_constant(void) {
    cg_config_t cfg = CG_CONFIG_DEFAULT;
    cg_builder_t *b = cg_builder_create(&cfg);

    int sid = cg_decl_string(b, "Hello", 5);
    ASSERT(sid >= 0);

    cg_begin_function(b, "get_str", 0, 0);
    cg_emit_load_string(b, sid);
    cg_emit_return(b, CG_TYPE_POINTER);
    cg_end_function(b);

    char *asm_out = generate_to_string(b);
    ASSERT(asm_out != NULL);

    /* Should have string data somewhere */
    ASSERT(strstr(asm_out, "Hello") != NULL);
    /* Should reference the string label */
    ASSERT(strstr(asm_out, "_str") != NULL);

    free(asm_out);
    cg_builder_free(b);
    return 1;
}

/*===========================================================================
 * Test: Multiple functions
 *===========================================================================*/

static int test_multiple_functions(void) {
    cg_config_t cfg = CG_CONFIG_DEFAULT;
    cg_builder_t *b = cg_builder_create(&cfg);

    /* Function 1 */
    cg_begin_function(b, "func_a", 0, 0);
    cg_emit_ldc_word(b, 1);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    /* Function 2 */
    cg_begin_function(b, "func_b", 0, 0);
    cg_emit_ldc_word(b, 2);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    char *asm_out = generate_to_string(b);
    ASSERT(asm_out != NULL);

    /* Both functions should appear */
    ASSERT(strstr(asm_out, "func_a") != NULL);
    ASSERT(strstr(asm_out, "func_b") != NULL);

    /* Should have two PROC/ENDP pairs */
    char *p1 = strstr(asm_out, "PROC");
    ASSERT(p1 != NULL);
    char *p2 = strstr(p1 + 4, "PROC");
    ASSERT(p2 != NULL);

    free(asm_out);
    cg_builder_free(b);
    return 1;
}

/*===========================================================================
 * Test: IR dump (human-readable)
 *===========================================================================*/

static int test_ir_dump(void) {
    cg_config_t cfg = CG_CONFIG_DEFAULT;
    cg_builder_t *b = cg_builder_create(&cfg);

    cg_begin_function(b, "dump_test", 2, 0);
    cg_emit_ldc_word(b, 99);
    cg_emit_store_local(b, 1, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    /* Dump to temp file and verify it produces output */
    const char *dumpfile = "test_libcg_dump.tmp";
    FILE *f = fopen(dumpfile, "w+b");
    ASSERT(f != NULL);

    cg_dump_ir(b, f);

    long size = ftell(f);
    ASSERT(size > 0);

    fseek(f, 0, SEEK_SET);
    char buf[4096];
    size_t n = fread(buf, 1, sizeof(buf) - 1, f);
    buf[n] = '\0';
    fclose(f);
    remove(dumpfile);

    /* IR dump should contain function name and p-code names */
    ASSERT(strstr(buf, "dump_test") != NULL);
    ASSERT(strstr(buf, "PC_ENT") != NULL || strstr(buf, "PC_LDC") != NULL);

    cg_builder_free(b);
    return 1;
}

/*===========================================================================
 * Test: File header/footer format
 *===========================================================================*/

static int test_file_format(void) {
    cg_config_t cfg = CG_CONFIG_DEFAULT;
    cg_builder_t *b = cg_builder_create(&cfg);

    /* Minimal: just one empty function */
    cg_begin_function(b, "minimal", 0, 0);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    char *asm_out = generate_to_string(b);
    ASSERT(asm_out != NULL);

    /* File header */
    ASSERT(strstr(asm_out, "; Generated by") != NULL);
    ASSERT(strstr(asm_out, "LONGA ON") != NULL);
    ASSERT(strstr(asm_out, "LONGI ON") != NULL);

    /* File footer */
    ASSERT(strstr(asm_out, "END") != NULL);

    free(asm_out);
    cg_builder_free(b);
    return 1;
}

/*===========================================================================
 * Helper: count lines in a string
 *===========================================================================*/

static int count_lines(const char *s) {
    int n = 0;
    while (*s) {
        if (*s == '\n') n++;
        s++;
    }
    return n;
}

/*===========================================================================
 * Helper: generate assembly with specific optimization level
 *===========================================================================*/

static char *generate_with_opt(cg_builder_t *b, int opt_level) {
    (void)opt_level;
    /* The builder's opt_level was set at creation — just generate */
    return generate_to_string(b);
}

/*===========================================================================
 * Helper: build constant-folding test program at a given opt level
 *
 * int fold_test(void) { return 3 + 4 * 2; }
 * Without optimization: LDC 3, LDC 4, LDC 2, MPI, ADI → PHA, stack ops
 * With optimization: LDC 11 → PHA, done
 *===========================================================================*/

static char *build_const_fold_program(int opt_level) {
    cg_config_t cfg = CG_CONFIG_DEFAULT;
    cfg.opt_level = opt_level;
    cfg.optimize = (opt_level > 0);

    cg_builder_t *b = cg_builder_create(&cfg);
    if (!b) return NULL;

    cg_begin_function(b, "fold_test", 0, 0);
    cg_emit_ldc_word(b, 3);      /* Push 3 */
    cg_emit_ldc_word(b, 4);      /* Push 4 */
    cg_emit_ldc_word(b, 2);      /* Push 2 */
    cg_emit_binop(b, PC_MPI, CG_TYPE_WORD);  /* 4*2 = 8 */
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);  /* 3+8 = 11 */
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    char *out = generate_with_opt(b, opt_level);
    cg_builder_free(b);
    return out;
}

/*===========================================================================
 * Test: Constant folding produces correct result
 *===========================================================================*/

static int test_const_fold_result(void) {
    char *asm_o1 = build_const_fold_program(1);
    ASSERT(asm_o1 != NULL);

    /* Optimized version should have LDA #$000B (11 = 3 + 4*2) */
    ASSERT(strstr(asm_o1, "#$000B") != NULL);

    free(asm_o1);
    return 1;
}

/*===========================================================================
 * Test: a constant widened to a longer integer type is folded (CG-14)
 *===========================================================================*/

static char *build_widen_program(int opt_level) {
    cg_config_t cfg = CG_CONFIG_DEFAULT;
    cfg.opt_level = opt_level;
    cfg.optimize = (opt_level > 0);
    cg_builder_t *b = cg_builder_create(&cfg);
    if (!b) return NULL;
    cg_decl_global(b, "wq", CG_TYPE_LLONG, 8);
    cg_decl_global(b, "wu", CG_TYPE_ULLONG, 8);
    cg_decl_global(b, "wl", CG_TYPE_LONG, 4);
    cg_begin_function(b, "widen", 0, 0);
    cg_emit_ldc_word(b, -5);
    cg_emit_convert(b, CG_TYPE_WORD, CG_TYPE_LLONG);
    cg_emit_store_global(b, "wq", CG_TYPE_LLONG);
    cg_emit_ldc_long(b, -2);
    cg_emit_convert(b, CG_TYPE_LONG, CG_TYPE_ULLONG);
    cg_emit_store_global(b, "wu", CG_TYPE_ULLONG);
    cg_emit_ldc_word(b, -7);
    cg_emit_convert(b, CG_TYPE_WORD, CG_TYPE_LONG);
    cg_emit_store_global(b, "wl", CG_TYPE_LONG);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);
    char *out = generate_to_string(b);
    cg_builder_free(b);
    return out;
}

static int test_const_widen_fold(void) {
    char *o0 = build_widen_program(0);
    char *o1 = build_widen_program(1);
    ASSERT(o0 != NULL && o1 != NULL);
    /* unoptimized: each widening is done at run time */
    ASSERT(strstr(o0, "sign extend word to quad") != NULL);
    ASSERT(strstr(o0, "sign extend long to quad") != NULL);
    ASSERT(strstr(o0, "sign extend word to long") != NULL);
    /* optimized: none is; the folded constants carry the sign */
    ASSERT(strstr(o1, "extend") == NULL);
    ASSERT(strstr(o1, "$FFFB") != NULL);
    ASSERT(strstr(o1, "$FFFE") != NULL);
    ASSERT(strstr(o1, "$FFF9") != NULL);
    free(o0);
    free(o1);
    return 1;
}

/*===========================================================================
 * Test: Constant folding reduces line count
 *===========================================================================*/

static int test_const_fold_smaller(void) {
    char *asm_o0 = build_const_fold_program(0);
    char *asm_o1 = build_const_fold_program(1);
    ASSERT(asm_o0 != NULL);
    ASSERT(asm_o1 != NULL);

    int lines_o0 = count_lines(asm_o0);
    int lines_o1 = count_lines(asm_o1);

    /* O1 should have fewer lines (folded constants reduce stack ops) */
    ASSERT(lines_o1 < lines_o0);

    free(asm_o0);
    free(asm_o1);
    return 1;
}

/*===========================================================================
 * Test: Strength reduction (multiply by power of 2 → shift)
 *===========================================================================*/

static int test_strength_reduce(void) {
    cg_config_t cfg = CG_CONFIG_DEFAULT;
    cfg.opt_level = 1;
    cg_builder_t *b = cg_builder_create(&cfg);
    ASSERT(b != NULL);

    /* x * 8 should become x << 3 */
    cg_begin_function(b, "shift_test", 2, 0);
    cg_emit_load_local(b, 1, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 8);     /* multiply by 8 */
    cg_emit_binop(b, PC_MPI, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    char *asm_out = generate_to_string(b);
    ASSERT(asm_out != NULL);

    /* LDC 8 + MPI becomes three ASL A. The count is not pushed. */
    ASSERT(count_line_range(asm_out, asm_out + strlen(asm_out),
                            "        ASL A\n") == 3);
    ASSERT(strstr(asm_out, "~MUL16") == NULL);
    ASSERT(strstr(asm_out, "~SHL16") == NULL);

    free(asm_out);
    cg_builder_free(b);
    return 1;
}

/*===========================================================================
 * Test: Identity elimination (add 0, multiply by 1)
 *===========================================================================*/

static int test_identity_elim(void) {
    cg_config_t cfg = CG_CONFIG_DEFAULT;
    cfg.opt_level = 1;
    cg_builder_t *b = cg_builder_create(&cfg);
    ASSERT(b != NULL);

    /* x + 0 should just be x (LDC 0 + ADI removed) */
    cg_begin_function(b, "identity_test", 2, 0);
    cg_emit_load_local(b, 1, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 0);
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 1);
    cg_emit_binop(b, PC_MPI, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    char *asm_out = generate_to_string(b);
    ASSERT(asm_out != NULL);

    /* Should NOT contain #$0000 (the add-0 was eliminated) */
    /* The function should just load x and return it */
    /* Verify function has a load and return but no CLC/ADC #$0000 pair */
    ASSERT(strstr(asm_out, "LDA 1") != NULL);   /* Load local */
    ASSERT(strstr(asm_out, "RTL") != NULL);      /* Return */

    /* No ADC #$0000 or STA for multiply by 1 */
    ASSERT(strstr(asm_out, "ADC #$0000") == NULL);

    free(asm_out);
    cg_builder_free(b);
    return 1;
}

/*===========================================================================
 * Test: Branch simplification (jump to next label)
 *===========================================================================*/

static int test_branch_simplify(void) {
    cg_config_t cfg = CG_CONFIG_DEFAULT;
    cfg.opt_level = 1;
    cg_builder_t *b = cg_builder_create(&cfg);
    ASSERT(b != NULL);

    int label = cg_new_label(b);

    cg_begin_function(b, "branch_test", 0, 0);
    /* UJP to immediately following label — should be eliminated */
    cg_emit_ujp(b, label);
    cg_emit_label(b, label);
    cg_emit_ldc_word(b, 42);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    char *asm_out = generate_to_string(b);
    ASSERT(asm_out != NULL);

    /* The UJP to next label should be eliminated — no BRA/JMP needed */
    /* Should just have the label and load 42 */
    ASSERT(strstr(asm_out, "#$002A") != NULL);  /* Load 42 */

    free(asm_out);
    cg_builder_free(b);
    return 1;
}

/*===========================================================================
 * Test: Dead code after unconditional jump removed
 *===========================================================================*/

static int test_dead_code_removal(void) {
    cg_config_t cfg = CG_CONFIG_DEFAULT;
    cfg.opt_level = 1;
    cg_builder_t *b = cg_builder_create(&cfg);
    ASSERT(b != NULL);

    int l_end = cg_new_label(b);

    cg_begin_function(b, "dead_code_test", 0, 0);
    cg_emit_ldc_word(b, 1);
    cg_emit_return(b, CG_TYPE_WORD);
    /* These should be eliminated as dead code after RET */
    cg_emit_ldc_word(b, 99);
    cg_emit_ldc_word(b, 100);
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);
    cg_emit_label(b, l_end);
    cg_emit_ldc_word(b, 0);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    char *asm_out = generate_to_string(b);
    ASSERT(asm_out != NULL);

    /* Should NOT contain #$0063 (99) or #$0064 (100) — dead code removed */
    ASSERT(strstr(asm_out, "#$0063") == NULL);
    ASSERT(strstr(asm_out, "#$0064") == NULL);

    /* Should contain #$0001 (the live return) */
    ASSERT(strstr(asm_out, "#$0001") != NULL);

    free(asm_out);
    cg_builder_free(b);
    return 1;
}

/*===========================================================================
 * Test: Comparison folding (3 > 2 → 1)
 *===========================================================================*/

static int test_comparison_fold(void) {
    cg_config_t cfg = CG_CONFIG_DEFAULT;
    cfg.opt_level = 1;
    cg_builder_t *b = cg_builder_create(&cfg);
    ASSERT(b != NULL);

    cg_begin_function(b, "cmp_fold", 0, 0);
    cg_emit_ldc_word(b, 3);
    cg_emit_ldc_word(b, 2);
    cg_emit_compare(b, PC_GRT, CG_TYPE_WORD);  /* 3 > 2 → 1 */
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    char *asm_out = generate_to_string(b);
    ASSERT(asm_out != NULL);

    /* Should fold to LDA #$0001 (true) */
    ASSERT(strstr(asm_out, "#$0001") != NULL);

    /* Should NOT have #$0003 or #$0002 (they were folded away) */
    ASSERT(strstr(asm_out, "#$0003") == NULL);
    ASSERT(strstr(asm_out, "#$0002") == NULL);

    free(asm_out);
    cg_builder_free(b);
    return 1;
}

/*===========================================================================
 * Test: Unsigned comparison folding respects signedness
 *
 * Regression for optimize.c relational constant folding, which used to fold
 * <,<=,>,>= with SIGNED int16_t arithmetic regardless of the operand type.
 * For an UNSIGNED comparison the operands must be read as uint16_t:
 *   (unsigned)0xFFFF > (unsigned)1  →  TRUE (1)
 * whereas the buggy signed reading gives (-1 > 1) → FALSE (0).
 * Assert the folded constant is the correct unsigned result.
 *===========================================================================*/

static int test_unsigned_comparison_fold(void) {
    cg_config_t cfg = CG_CONFIG_DEFAULT;
    cfg.opt_level = 1;
    cg_builder_t *b = cg_builder_create(&cfg);
    ASSERT(b != NULL);

    cg_begin_function(b, "ucmp_fold", 0, 0);
    cg_emit_ldc_word(b, (int16_t)0xFFFF);          /* 65535 as unsigned, -1 as signed */
    cg_emit_ldc_word(b, 1);
    cg_emit_compare(b, PC_GRT, CG_TYPE_UWORD);     /* 0xFFFF > 1 (unsigned) → 1 */
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    char *asm_out = generate_to_string(b);
    ASSERT(asm_out != NULL);

    /* Must fold to TRUE ($0001).  Before the fix it folded (signed) to
     * $0000, so this assertion FAILS pre-fix and PASSES post-fix. */
    ASSERT(strstr(asm_out, "#$0001") != NULL);

    /* Operands must have been folded away (not left as raw pushes). */
    ASSERT(strstr(asm_out, "#$FFFF") == NULL);

    free(asm_out);
    cg_builder_free(b);
    return 1;
}

/*===========================================================================
 * Test: Chained constant folding (2+3+4 → 9 across multiple iterations)
 *===========================================================================*/

static int test_chained_fold(void) {
    cg_config_t cfg = CG_CONFIG_DEFAULT;
    cfg.opt_level = 1;
    cg_builder_t *b = cg_builder_create(&cfg);
    ASSERT(b != NULL);

    cg_begin_function(b, "chain_fold", 0, 0);
    cg_emit_ldc_word(b, 2);
    cg_emit_ldc_word(b, 3);
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);  /* 2+3=5 */
    cg_emit_ldc_word(b, 4);
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);  /* 5+4=9 */
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    char *asm_out = generate_to_string(b);
    ASSERT(asm_out != NULL);

    /* Should fold to LDA #$0009 (9) */
    ASSERT(strstr(asm_out, "#$0009") != NULL);

    free(asm_out);
    cg_builder_free(b);
    return 1;
}

/*===========================================================================
 * Test: Native peephole LDA #imm + PHA → PEA
 *===========================================================================*/

static int test_peephole_lda_pha_to_pea(void) {
    cg_config_t cfg = CG_CONFIG_DEFAULT;
    cfg.opt_level = 1;
    cfg.native_peephole = true;
    cg_builder_t *b = cg_builder_create(&cfg);
    ASSERT(b != NULL);

    /* Declare a global so the optimizer can't constant-fold */
    cg_decl_global(b, "gval", CG_TYPE_WORD, 2);

    cg_begin_function(b, "pea_test", 0, 0);
    /* Two consecutive pushes: first LDA+PHA becomes PEA because
     * PHA is followed by LDA (not PLA), so PHA+PLA elim doesn't fire.
     * Use global load (not foldable) + constant to prevent IR folding. */
    cg_emit_ldc_word(b, 42);       /* LDA #42 + PHA → PEA #$002A */
    cg_emit_load_global(b, "gval", CG_TYPE_WORD);  /* LDA gval + PHA */
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);  /* PLA + CLC + ADC 1,S */
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    char *asm_out = generate_to_string(b);
    ASSERT(asm_out != NULL);

    /* Should contain PEA instead of LDA+PHA pair */
    ASSERT(strstr(asm_out, "PEA #$002A") != NULL);

    free(asm_out);
    cg_builder_free(b);
    return 1;
}

/*===========================================================================
 * Test: Native peephole STA dp + LDA dp → just STA dp
 *===========================================================================*/

static int test_peephole_store_load_dp(void) {
    cg_config_t cfg = CG_CONFIG_DEFAULT;
    cfg.opt_level = 1;
    cfg.native_peephole = true;
    cg_builder_t *b = cg_builder_create(&cfg);
    ASSERT(b != NULL);

    cg_begin_function(b, "sta_lda_test", 2, 0);
    cg_emit_ldc_word(b, 10);
    cg_emit_store_local(b, 1, CG_TYPE_WORD);  /* STA 1 */
    cg_emit_load_local(b, 1, CG_TYPE_WORD);   /* LDA 1 (redundant) */
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    char *asm_out = generate_to_string(b);
    ASSERT(asm_out != NULL);

    /* Count occurrences of "LDA 1\n" — there should be none after
     * the store, because the peephole removes STA dp / LDA dp.
     * The store itself (STA 1) should remain. */
    /* Actually, the code gen emits: PLA, STA 1, LDA 1, PHA
     * Peephole: STA 1 / LDA 1 → STA 1 (remove LDA 1) */
    ASSERT(strstr(asm_out, "STA 1") != NULL);   /* Store kept */

    free(asm_out);
    cg_builder_free(b);
    return 1;
}

/*===========================================================================
 * Test: Native peephole reduces total code size
 *===========================================================================*/

static int test_peephole_smaller(void) {
    /* Generate with peephole off.
     * The constant store is already LDA # / STA at -O0. The reload
     * is still PEI and the return pops it. The peephole deletes that
     * push and pop: the return overwrites N/Z, and A still holds the
     * stored word. */
    cg_config_t cfg0 = CG_CONFIG_DEFAULT;
    cfg0.opt_level = 0;
    cfg0.native_peephole = false;
    cg_builder_t *b0 = cg_builder_create(&cfg0);
    ASSERT(b0 != NULL);

    cg_begin_function(b0, "size_test", 2, 0);
    cg_emit_ldc_word(b0, 10);
    cg_emit_store_local(b0, 1, CG_TYPE_WORD);
    cg_emit_load_local(b0, 1, CG_TYPE_WORD);
    cg_emit_return(b0, CG_TYPE_WORD);
    cg_end_function(b0);

    char *out0 = generate_to_string(b0);
    ASSERT(out0 != NULL);
    int lines0 = count_lines(out0);
    free(out0);
    cg_builder_free(b0);

    /* Generate with peephole on */
    cg_config_t cfg1 = CG_CONFIG_DEFAULT;
    cfg1.opt_level = 1;
    cfg1.native_peephole = true;
    cg_builder_t *b1 = cg_builder_create(&cfg1);
    ASSERT(b1 != NULL);

    cg_begin_function(b1, "size_test", 2, 0);
    cg_emit_ldc_word(b1, 10);
    cg_emit_store_local(b1, 1, CG_TYPE_WORD);
    cg_emit_load_local(b1, 1, CG_TYPE_WORD);
    cg_emit_return(b1, CG_TYPE_WORD);
    cg_end_function(b1);

    char *out1 = generate_to_string(b1);
    ASSERT(out1 != NULL);
    int lines1 = count_lines(out1);
    free(out1);
    cg_builder_free(b1);

    /* Optimized should be smaller */
    ASSERT(lines1 < lines0);

    return 1;
}

/*===========================================================================
 * Helper: Build a small IR linked list directly for DAG tests
 * (avoids fragile struct layout casting of cg_builder_t internals)
 *===========================================================================*/

static cg_ir_node_t *make_node(pcode_t op, cg_type_t type, int q) {
    cg_ir_node_t *n = calloc(1, sizeof(*n));
    n->opcode = op;
    n->optype = type;
    n->q = q;
    return n;
}

static void free_ir_list(cg_ir_node_t *head) {
    while (head) {
        cg_ir_node_t *next = head->next;
        free(head);
        head = next;
    }
}

static void append_node(cg_ir_node_t **head, cg_ir_node_t **tail, cg_ir_node_t *n) {
    if (*tail) { (*tail)->next = n; } else { *head = n; }
    *tail = n;
}

/*===========================================================================
 * Test: DAG basic block splitting
 *===========================================================================*/

static int test_dag_basic_blocks(void) {
    /* Build: ENT; LOD 1; FJP L1; LDC 1; STR 1; UJP L2; LAB L1; LDC 0; STR 1; LAB L2; RET; ENP */
    cg_ir_node_t *head = NULL, *tail = NULL;

    append_node(&head, &tail, make_node(PC_ENT, CG_TYPE_VOID, 2));
    append_node(&head, &tail, make_node(PC_LOD, CG_TYPE_WORD, 1));
    append_node(&head, &tail, make_node(PC_FJP, CG_TYPE_VOID, 1)); /* jump to label 1 */
    append_node(&head, &tail, make_node(PC_LDC, CG_TYPE_WORD, 0));
    tail->operand.word_val = 1;
    append_node(&head, &tail, make_node(PC_STR, CG_TYPE_WORD, 1));
    append_node(&head, &tail, make_node(PC_UJP, CG_TYPE_VOID, 2)); /* jump to label 2 */
    append_node(&head, &tail, make_node(DC_LAB, CG_TYPE_VOID, 1)); /* label 1 */
    append_node(&head, &tail, make_node(PC_LDC, CG_TYPE_WORD, 0));
    tail->operand.word_val = 0;
    append_node(&head, &tail, make_node(PC_STR, CG_TYPE_WORD, 1));
    append_node(&head, &tail, make_node(DC_LAB, CG_TYPE_VOID, 2)); /* label 2 */
    append_node(&head, &tail, make_node(PC_RET, CG_TYPE_VOID, 0));
    append_node(&head, &tail, make_node(DC_ENP, CG_TYPE_VOID, 0));

    void *dag_ctx = NULL;
    int nblocks = cg_dag_build_blocks(head, tail, &dag_ctx);
    ASSERT(dag_ctx != NULL);
    ASSERT(nblocks >= 3);  /* at least: entry, else, end */

    int nc, sc, pc;
    cg_dag_get_block_info(dag_ctx, 0, &nc, &sc, &pc);
    ASSERT(nc > 0);     /* First block has nodes */
    ASSERT(sc > 0);     /* First block has successors */

    cg_dag_free(dag_ctx);
    free_ir_list(head);
    return 1;
}

/*===========================================================================
 * Test: Dominator tree computation
 *===========================================================================*/

static int test_dag_dominators(void) {
    cg_ir_node_t *head = NULL, *tail = NULL;

    append_node(&head, &tail, make_node(PC_ENT, CG_TYPE_VOID, 2));
    append_node(&head, &tail, make_node(PC_LOD, CG_TYPE_WORD, 1));
    append_node(&head, &tail, make_node(PC_FJP, CG_TYPE_VOID, 1));
    append_node(&head, &tail, make_node(PC_LDC, CG_TYPE_WORD, 0));
    tail->operand.word_val = 1;
    append_node(&head, &tail, make_node(PC_STR, CG_TYPE_WORD, 1));
    append_node(&head, &tail, make_node(PC_UJP, CG_TYPE_VOID, 2));
    append_node(&head, &tail, make_node(DC_LAB, CG_TYPE_VOID, 1));
    append_node(&head, &tail, make_node(PC_LDC, CG_TYPE_WORD, 0));
    tail->operand.word_val = 0;
    append_node(&head, &tail, make_node(PC_STR, CG_TYPE_WORD, 1));
    append_node(&head, &tail, make_node(DC_LAB, CG_TYPE_VOID, 2));
    append_node(&head, &tail, make_node(PC_RET, CG_TYPE_VOID, 0));
    append_node(&head, &tail, make_node(DC_ENP, CG_TYPE_VOID, 0));

    void *dag_ctx = NULL;
    int nblocks = cg_dag_build_blocks(head, tail, &dag_ctx);
    ASSERT(nblocks >= 3);

    cg_dag_compute_dominators(dag_ctx);

    /* Block 0 should dominate itself */
    int idom0 = cg_dag_get_block_idom(dag_ctx, 0);
    ASSERT(idom0 == 0);

    /* Blocks with predecessors should have idom >= 0 (reachable) */
    for (int i = 1; i < nblocks; i++) {
        int nc2, sc2, pc2;
        cg_dag_get_block_info(dag_ctx, i, &nc2, &sc2, &pc2);
        if (pc2 > 0) {
            int idom = cg_dag_get_block_idom(dag_ctx, i);
            ASSERT(idom >= 0);
        }
    }

    cg_dag_free(dag_ctx);
    free_ir_list(head);
    return 1;
}

/*===========================================================================
 * Test: SSA constant propagation
 *===========================================================================*/

static int test_ssa_const_prop(void) {
    cg_config_t cfg = CG_CONFIG_DEFAULT;
    cfg.opt_level = 2;
    cfg.optimize = true;
    cg_builder_t *b = cg_builder_create(&cfg);

    /* x = 10; y = x + 5; return y;
     * After const prop: y = 10 + 5 = 15 */
    cg_begin_function(b, "const_prop_test", 4, 0);
    cg_emit_ldc_word(b, 10);
    cg_emit_store_local(b, 1, CG_TYPE_WORD);
    cg_emit_load_local(b, 1, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 5);
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);
    cg_emit_store_local(b, 3, CG_TYPE_WORD);
    cg_emit_load_local(b, 3, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    char *asm_out = generate_to_string(b);
    ASSERT(asm_out != NULL);
    ASSERT(strlen(asm_out) > 0);

    /* With full optimization the constant should be folded to 15 = $000F */
    ASSERT(strstr(asm_out, "#$000F") != NULL);

    free(asm_out);
    cg_builder_free(b);
    return 1;
}

/*===========================================================================
 * Test: SSA dead store elimination
 *===========================================================================*/

static int test_ssa_dead_store(void) {
    cg_config_t cfg = CG_CONFIG_DEFAULT;
    cfg.opt_level = 2;
    cfg.optimize = true;
    cg_builder_t *b = cg_builder_create(&cfg);

    /* x = 10; x = 20; return x;
     * First store (x=10) is dead */
    cg_begin_function(b, "dead_store_test", 2, 0);
    cg_emit_ldc_word(b, 10);
    cg_emit_store_local(b, 1, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 20);
    cg_emit_store_local(b, 1, CG_TYPE_WORD);
    cg_emit_load_local(b, 1, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    char *asm_out = generate_to_string(b);
    ASSERT(asm_out != NULL);

    /* Should return 20 ($0014) */
    ASSERT(strstr(asm_out, "#$0014") != NULL);

    free(asm_out);
    cg_builder_free(b);
    return 1;
}

/*===========================================================================
 * Test: O2 optimization produces valid output
 *===========================================================================*/

static int test_ssa_o2_produces_output(void) {
    cg_config_t cfg = CG_CONFIG_DEFAULT;
    cfg.opt_level = 2;
    cfg.optimize = true;
    cfg.native_peephole = true;
    cg_builder_t *b = cg_builder_create(&cfg);

    /* Non-trivial function with control flow */
    int l_else = cg_new_label(b);
    int l_end = cg_new_label(b);

    cg_begin_function(b, "o2_test", 4, 0);
    cg_emit_ldc_word(b, 5);
    cg_emit_store_local(b, 1, CG_TYPE_WORD);
    cg_emit_load_local(b, 1, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 0);
    cg_emit_compare(b, PC_GRT, CG_TYPE_WORD);
    cg_emit_fjp(b, l_else);
    cg_emit_ldc_word(b, 1);
    cg_emit_store_local(b, 3, CG_TYPE_WORD);
    cg_emit_ujp(b, l_end);
    cg_emit_label(b, l_else);
    cg_emit_ldc_word(b, 0);
    cg_emit_store_local(b, 3, CG_TYPE_WORD);
    cg_emit_label(b, l_end);
    cg_emit_load_local(b, 3, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    char *asm_out = generate_to_string(b);
    ASSERT(asm_out != NULL);
    ASSERT(strlen(asm_out) > 0);
    ASSERT(strstr(asm_out, "o2_test") != NULL);
    ASSERT(strstr(asm_out, "PROC") != NULL);
    ASSERT(strstr(asm_out, "RTL") != NULL);
    ASSERT(strstr(asm_out, "ENDP") != NULL);

    free(asm_out);
    cg_builder_free(b);
    return 1;
}

/*===========================================================================
 * Test: Peephole CMP #$0000 elimination after PLA
 *===========================================================================*/

static int test_peephole_cmp_zero_elim(void) {
    /* Feed synthetic assembly lines to the peephole */
    cg_peephole_begin();
    cg_peephole_add_line("        PLA\n");
    cg_peephole_add_line("        CMP #$0000\n");
    cg_peephole_add_line("        BEQ _L5\n");

    int changes = cg_peephole_optimize();
    ASSERT(changes > 0);  /* CMP #$0000 should be removed */

    /* Emit to temp file and check */
    const char *tmpname = "test_peep_cmp.tmp";
    FILE *f = fopen(tmpname, "w+b");
    ASSERT(f != NULL);
    cg_peephole_emit(f);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *buf = malloc(sz + 1);
    if (!buf) { fclose(f); return 0; }
    size_t got = fread(buf, 1, sz, f);
    buf[got] = '\0';
    fclose(f);
    remove(tmpname);

    /* CMP should be gone */
    ASSERT(strstr(buf, "CMP") == NULL);
    /* PLA and BEQ should remain */
    ASSERT(strstr(buf, "PLA") != NULL);
    ASSERT(strstr(buf, "BEQ") != NULL);

    free(buf);
    cg_peephole_end();
    return 1;
}

/*===========================================================================
 * Test: Peephole extended redundant load elimination
 *===========================================================================*/

static int test_peephole_redundant_load(void) {
    cg_peephole_begin();
    cg_peephole_add_line("        LDA 3\n");       /* Load local 3 */
    cg_peephole_add_line("        STA 5\n");       /* Store to local 5 (A unchanged) */
    cg_peephole_add_line("        LDA 3\n");       /* Redundant reload */
    cg_peephole_add_line("        PHA\n");

    int changes = cg_peephole_optimize();
    ASSERT(changes > 0);  /* Second LDA 3 should be removed */

    const char *tmpname = "test_peep_reload.tmp";
    FILE *f = fopen(tmpname, "w+b");
    ASSERT(f != NULL);
    cg_peephole_emit(f);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *buf = malloc(sz + 1);
    if (!buf) { fclose(f); return 0; }
    size_t got = fread(buf, 1, sz, f);
    buf[got] = '\0';
    fclose(f);
    remove(tmpname);

    /* Should have exactly one LDA 3, not two */
    char *first = strstr(buf, "LDA 3");
    ASSERT(first != NULL);
    char *second = strstr(first + 5, "LDA 3");
    ASSERT(second == NULL);  /* No second LDA 3 */

    free(buf);
    cg_peephole_end();
    return 1;
}

/*===========================================================================
 * Test: Peephole PLA;PHA ("peek TOS into A") liveness guard
 *
 * PLA;PHA loads TOS into A (and sets N/Z) then restores the stack.  Deleting
 * the pair is only legal when the loaded A value AND its N/Z flags are dead.
 *===========================================================================*/

/* Helper: run the peephole over the given lines, capture emitted text. */
static int peep_run(const char **lines, int n, char *out, size_t outsz) {
    cg_peephole_begin();
    for (int i = 0; i < n; i++) cg_peephole_add_line(lines[i]);
    int changes = cg_peephole_optimize();
    const char *tmpname = "test_peep_live.tmp";
    FILE *f = fopen(tmpname, "w+b");
    if (!f) { cg_peephole_end(); return -1; }
    cg_peephole_emit(f);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if ((size_t)sz >= outsz) sz = (long)outsz - 1;
    size_t rd = fread(out, 1, (size_t)sz, f);
    out[rd] = '\0';
    fclose(f);
    remove(tmpname);
    cg_peephole_end();
    return changes;
}

static int test_peephole_pla_pha_keep_a_live(void) {
    /* PLA peeks TOS into A; STA 5 then READS A — A is live, must keep pair. */
    const char *lines[] = {
        "        PLA\n",
        "        PHA\n",
        "        STA 5\n",
    };
    char buf[512];
    peep_run(lines, 3, buf, sizeof(buf));
    ASSERT(strstr(buf, "PLA") != NULL);   /* pair preserved */
    ASSERT(strstr(buf, "PHA") != NULL);
    ASSERT(strstr(buf, "STA 5") != NULL);
    return 1;
}

static int test_peephole_pla_pha_delete_a_dead(void) {
    /* LDA 5 redefines A before any read, and nothing reads N/Z — pair is dead. */
    const char *lines[] = {
        "        PLA\n",
        "        PHA\n",
        "        LDA 5\n",
        "        STA 9\n",
    };
    char buf[512];
    peep_run(lines, 4, buf, sizeof(buf));
    ASSERT(strstr(buf, "PLA") == NULL);   /* pair removed */
    ASSERT(strstr(buf, "PHA") == NULL);
    ASSERT(strstr(buf, "LDA 5") != NULL);
    return 1;
}

static int test_peephole_pha_pla_keep_flags_live(void) {
    /* PHA;PLA preserves A's value but PLA sets N/Z; BEQ reads them — must keep. */
    const char *lines[] = {
        "        PHA\n",
        "        PLA\n",
        "        BEQ _L1\n",
    };
    char buf[512];
    peep_run(lines, 3, buf, sizeof(buf));
    ASSERT(strstr(buf, "PHA") != NULL);   /* pair preserved (flags carried) */
    ASSERT(strstr(buf, "PLA") != NULL);
    ASSERT(strstr(buf, "BEQ") != NULL);
    return 1;
}

static int test_peephole_pha_pla_delete_flags_dead(void) {
    /* LDA 7 redefines N/Z before any branch — pair is safe to delete. */
    const char *lines[] = {
        "        PHA\n",
        "        PLA\n",
        "        LDA 7\n",
        "        STA 9\n",
    };
    char buf[512];
    peep_run(lines, 4, buf, sizeof(buf));
    ASSERT(strstr(buf, "PHA") == NULL);   /* pair removed */
    ASSERT(strstr(buf, "PLA") == NULL);
    ASSERT(strstr(buf, "LDA 7") != NULL);
    return 1;
}

static int test_peephole_pla_pha_formed_by_deletion(void) {
    /* opt_redundant_cmp_zero deletes the CMP between PLA and PHA, FORMING an
     * adjacent PLA;PHA on a later fixed-point iteration.  TAY then reads A, so
     * the freshly-formed pair must still be KEPT (A is live). */
    const char *lines[] = {
        "        PLA\n",
        "        CMP #$0000\n",
        "        PHA\n",
        "        TAY\n",
    };
    char buf[512];
    peep_run(lines, 4, buf, sizeof(buf));
    ASSERT(strstr(buf, "CMP") == NULL);   /* earlier pass formed adjacency */
    ASSERT(strstr(buf, "PLA") != NULL);   /* but the formed pair is kept    */
    ASSERT(strstr(buf, "PHA") != NULL);
    ASSERT(strstr(buf, "TAY") != NULL);
    return 1;
}

/*===========================================================================
 * Test: Peephole STA dp / LDA dp N/Z liveness guard
 *
 * STA leaves A intact, so LDA dp is redundant for the *value* — but LDA sets
 * N/Z and STA does not.  Eliding the LDA drops those flags, so it is only legal
 * when the flags are provably dead.  Regression for the redundant-load pass,
 * which used to delete the LDA unconditionally (miscompiling a following
 * branch whose flags an intervening op had clobbered).
 *===========================================================================*/

static int test_peephole_store_load_dp_keep_flags_live(void) {
    /* BEQ reads the N/Z the LDA sets — the LDA must be KEPT. */
    const char *lines[] = {
        "        STA 1\n",
        "        LDA 1\n",
        "        BEQ _L1\n",
    };
    char buf[512];
    peep_run(lines, 3, buf, sizeof(buf));
    ASSERT(strstr(buf, "STA 1") != NULL);
    ASSERT(strstr(buf, "LDA 1") != NULL);   /* flags live: LDA preserved */
    ASSERT(strstr(buf, "BEQ") != NULL);
    return 1;
}

static int test_peephole_store_load_dp_delete_flags_dead(void) {
    /* LDA 5 redefines N/Z before any reader, so the redundant LDA 1's flags
     * are dead and it can be safely elided. */
    const char *lines[] = {
        "        STA 1\n",
        "        LDA 1\n",
        "        LDA 5\n",
        "        STA 9\n",
    };
    char buf[512];
    peep_run(lines, 4, buf, sizeof(buf));
    ASSERT(strstr(buf, "STA 1") != NULL);
    ASSERT(strstr(buf, "LDA 1") == NULL);   /* flags dead: redundant LDA removed */
    ASSERT(strstr(buf, "LDA 5") != NULL);
    return 1;
}

/*===========================================================================
 * Test: Direct BYTE->LONG conversion sign-extends the byte first
 *
 * A signed BYTE arrives zero-extended in the low 8 bits.  The word->long
 * extension inspects bit 15, so the byte's bit-7 sign must first be promoted
 * into the full word (CMP #$0080 marks that byte sign test) BEFORE the word
 * extension (CPX #$8000).  Pre-fix a negative char ($FF = -1) zero-extended to
 * a positive long (+255).
 *===========================================================================*/

static int test_cnv_byte_to_long_sign_extend(void) {
    cg_config_t cfg = CG_CONFIG_DEFAULT;
    cfg.opt_level = 0;
    cfg.native_peephole = false;
    cg_builder_t *b = cg_builder_create(&cfg);
    ASSERT(b != NULL);

    cg_begin_function(b, "b2l", 0, 0);
    cg_emit_ldc_word(b, 0x00FF);                    /* a value on the stack */
    cg_emit_convert(b, CG_TYPE_BYTE, CG_TYPE_LONG); /* direct BYTE->LONG */
    cg_emit_return(b, CG_TYPE_LONG);
    cg_end_function(b);

    char *asm_out = generate_to_string(b);
    ASSERT(asm_out != NULL);

    char *byte_test = strstr(asm_out, "CMP #$0080");  /* byte sign-bit test */
    char *word_ext  = strstr(asm_out, "CPX #$8000");  /* word->long extend  */
    ASSERT(byte_test != NULL);
    ASSERT(word_ext != NULL);
    ASSERT(byte_test < word_ext);   /* byte sign-extend precedes word extend */

    free(asm_out);
    cg_builder_free(b);
    return 1;
}

/*===========================================================================
 * Test: Peephole verifies end-to-end with control flow (FJP)
 *        CMP #$0000 after PLA in branch codegen should be removed
 *===========================================================================*/

static int test_peephole_branch_cmp_elim(void) {
    cg_config_t cfg = CG_CONFIG_DEFAULT;
    cfg.opt_level = 1;
    cfg.native_peephole = true;
    cg_builder_t *b = cg_builder_create(&cfg);
    ASSERT(b != NULL);

    /* if (x) return 1; else return 0; */
    int l_else = cg_new_label(b);
    (void)cg_new_label(b); /* l_end — unused */
    cg_begin_function(b, "branch_opt_test", 2, 0);
    cg_emit_load_local(b, 1, CG_TYPE_WORD);
    cg_emit_fjp(b, l_else);    /* PLA + CMP #0 + BEQ — CMP should be eliminated */
    cg_emit_ldc_word(b, 1);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_emit_label(b, l_else);
    cg_emit_ldc_word(b, 0);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    char *asm_out = generate_to_string(b);
    ASSERT(asm_out != NULL);

    /* CMP #$0000 should have been optimized away */
    ASSERT(strstr(asm_out, "CMP #$0000") == NULL);
    /* But the branch should remain */
    ASSERT(strstr(asm_out, "BEQ") != NULL);

    free(asm_out);
    cg_builder_free(b);
    return 1;
}

/* -O0 does not run the peephole. The emitter itself has to push a
 * direct-page word with PEI, or the default compile stays LDA/PHA. */
/* A constant buried under a later push stays on the stack. PEA is
 * the push. The pre-fix emitter wrote LDA # / PHA, and the peephole
 * that rewrites that pair does not run at -O0. */
static int test_emit_pea_kept_const(void) {
    cg_config_t cfg = CG_CONFIG_DEFAULT;
    cfg.native_peephole = false;
    cfg.opt_level = 0;
    cg_builder_t *b = cg_builder_create(&cfg);
    ASSERT(b != NULL);

    cg_decl_global(b, "gval", CG_TYPE_WORD, 2);
    cg_begin_function(b, "pea_kept", 0, 0);
    cg_emit_ldc_word(b, 42);
    cg_emit_load_global(b, "gval", CG_TYPE_WORD);
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    char *asm_out = generate_to_string(b);
    ASSERT(asm_out != NULL);
    ASSERT(strstr(asm_out, "        PEA #$002A\n") != NULL);
    ASSERT(strstr(asm_out, "        LDA #$002A\n") == NULL);
    free(asm_out);
    cg_builder_free(b);
    return 1;
}

/* A word constant on top of add, subtract, or a bitwise op is the
 * immediate. The pre-fix emitter pushed it and then popped it back. */
static int test_emit_const_alu(void) {
    cg_config_t cfg = CG_CONFIG_DEFAULT;
    cfg.native_peephole = false;
    cfg.opt_level = 0;
    cg_builder_t *b = cg_builder_create(&cfg);
    ASSERT(b != NULL);

    cg_begin_function(b, "addk", 2, 0);
    cg_emit_load_local(b, 1, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 0x0011);
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    cg_begin_function(b, "subk", 2, 0);
    cg_emit_load_local(b, 1, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 0x0010);
    cg_emit_binop(b, PC_SBI, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    cg_begin_function(b, "andk", 2, 0);
    cg_emit_load_local(b, 1, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 0x0FF0);
    cg_emit_binop(b, PC_BAD, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    cg_begin_function(b, "ork", 2, 0);
    cg_emit_load_local(b, 1, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 0x000F);
    cg_emit_binop(b, PC_BIO, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    cg_begin_function(b, "xork", 2, 0);
    cg_emit_load_local(b, 1, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 0x00FF);
    cg_emit_binop(b, PC_BXR, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    /* Two stack words stay stack-relative. The immediate form would
     * subtract the wrong operand if it fired here. */
    cg_begin_function(b, "addv", 4, 0);
    cg_emit_load_local(b, 1, CG_TYPE_WORD);
    cg_emit_load_local(b, 3, CG_TYPE_WORD);
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    char *asm_out = generate_to_string(b);
    ASSERT(asm_out != NULL);
    char *addk = strstr(asm_out, "Function: addk");
    char *subk = strstr(asm_out, "Function: subk");
    char *andk = strstr(asm_out, "Function: andk");
    char *ork = strstr(asm_out, "Function: ork");
    char *xork = strstr(asm_out, "Function: xork");
    char *addv = strstr(asm_out, "Function: addv");
    char *end = asm_out + strlen(asm_out);
    ASSERT(addk && subk && andk && ork && xork && addv);
    ASSERT(addk < subk && subk < andk && andk < ork && ork < xork && xork < addv);

    ASSERT(range_has(addk, subk,
        "        LDA 1,S\n"
        "        CLC\n"
        "        ADC #$0011\n"
        "        STA 1,S\n"));
    ASSERT(!range_has(addk, subk, "PHA"));
    ASSERT(range_has(subk, andk,
        "        LDA 1,S\n"
        "        SEC\n"
        "        SBC #$0010\n"
        "        STA 1,S\n"));
    ASSERT(!range_has(subk, andk, "PEA"));
    ASSERT(range_has(andk, ork,
        "        LDA 1,S\n"
        "        AND #$0FF0\n"
        "        STA 1,S\n"));
    ASSERT(range_has(ork, xork,
        "        LDA 1,S\n"
        "        ORA #$000F\n"
        "        STA 1,S\n"));
    ASSERT(range_has(xork, addv,
        "        LDA 1,S\n"
        "        EOR #$00FF\n"
        "        STA 1,S\n"));
    ASSERT(range_has(addv, end, "        ADC 1,S\n"));

    free(asm_out);
    cg_builder_free(b);
    return 1;
}

/* A word constant under negate or complement is that result.
 * 0x8000 stays 0x8000. A run of those ops folds together, and
 * the result is then an immediate add, and, or shift count.
 * A variable still uses EOR #$FFFF / INA. */
static int test_emit_const_unary(void) {
    cg_config_t cfg = CG_CONFIG_DEFAULT;
    cfg.native_peephole = false;
    cfg.opt_level = 0;
    cg_builder_t *b = cg_builder_create(&cfg);
    ASSERT(b != NULL);

    cg_begin_function(b, "negret", 0, 0);
    cg_emit_ldc_word(b, 1);
    cg_emit_unop(b, PC_NGI, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    cg_begin_function(b, "notkept", 0, 0);
    cg_emit_ldc_word(b, 0x0FF0);
    cg_emit_unop(b, PC_BNT, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 2);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    cg_begin_function(b, "both", 0, 0);
    cg_emit_ldc_word(b, 0x0FF0);
    cg_emit_unop(b, PC_BNT, CG_TYPE_WORD);
    cg_emit_unop(b, PC_BNT, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    cg_begin_function(b, "negnot", 0, 0);
    cg_emit_ldc_word(b, 1);
    cg_emit_unop(b, PC_BNT, CG_TYPE_WORD);
    cg_emit_unop(b, PC_NGI, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    cg_begin_function(b, "minneg", 0, 0);
    cg_emit_ldc_word(b, (int16_t)0x8000);
    cg_emit_unop(b, PC_NGI, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    cg_begin_function(b, "negvar", 2, 0);
    cg_emit_load_local(b, 1, CG_TYPE_WORD);
    cg_emit_unop(b, PC_NGI, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    cg_begin_function(b, "negadd", 2, 0);
    cg_emit_load_local(b, 1, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 5);
    cg_emit_unop(b, PC_NGI, CG_TYPE_WORD);
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    cg_begin_function(b, "notand", 2, 0);
    cg_emit_load_local(b, 1, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 0x000F);
    cg_emit_unop(b, PC_BNT, CG_TYPE_WORD);
    cg_emit_binop(b, PC_BAD, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    /* -1 masked to four bits is 15, the same rule as ~SHL16. */
    cg_begin_function(b, "negshl", 2, 0);
    cg_emit_load_local(b, 1, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 1);
    cg_emit_unop(b, PC_NGI, CG_TYPE_WORD);
    cg_emit_binop(b, PC_SHL, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    char *asm_out = generate_to_string(b);
    ASSERT(asm_out != NULL);
    char *negret = strstr(asm_out, "Function: negret");
    char *notkept = strstr(asm_out, "Function: notkept");
    char *both = strstr(asm_out, "Function: both");
    char *negnot = strstr(asm_out, "Function: negnot");
    char *minneg = strstr(asm_out, "Function: minneg");
    char *negvar = strstr(asm_out, "Function: negvar");
    char *negadd = strstr(asm_out, "Function: negadd");
    char *notand = strstr(asm_out, "Function: notand");
    char *negshl = strstr(asm_out, "Function: negshl");
    char *end = asm_out + strlen(asm_out);
    ASSERT(negret && notkept && both && negnot && minneg &&
           negvar && negadd && notand && negshl);
    ASSERT(negret < notkept && notkept < both && both < negnot &&
           negnot < minneg && minneg < negvar && negvar < negadd &&
           negadd < notand && notand < negshl);

    ASSERT(range_has(negret, notkept, "        LDA #$FFFF\n"));
    ASSERT(range_has(negret, notkept, "        PHA\n"));
    ASSERT(!range_has(negret, notkept, "EOR #$FFFF"));
    ASSERT(!range_has(negret, notkept, "INA"));

    ASSERT(range_has(notkept, both, "        PEA #$F00F\n"));
    ASSERT(!range_has(notkept, both, "EOR #$FFFF"));

    ASSERT(range_has(both, negnot, "        LDA #$0FF0\n"));
    ASSERT(!range_has(both, negnot, "EOR #$FFFF"));

    ASSERT(range_has(negnot, minneg, "        LDA #$0002\n"));
    ASSERT(!range_has(negnot, minneg, "EOR #$FFFF"));
    ASSERT(!range_has(negnot, minneg, "INA"));

    ASSERT(range_has(minneg, negvar, "        LDA #$8000\n"));
    ASSERT(!range_has(minneg, negvar, "EOR #$FFFF"));
    ASSERT(!range_has(minneg, negvar, "INA"));

    ASSERT(range_has(negvar, negadd, "        EOR #$FFFF\n"));
    ASSERT(range_has(negvar, negadd, "        INA\n"));

    ASSERT(range_has(negadd, notand,
        "        LDA 1,S\n"
        "        CLC\n"
        "        ADC #$FFFB\n"
        "        STA 1,S\n"));
    ASSERT(!range_has(negadd, notand, "EOR #$FFFF"));
    ASSERT(!range_has(negadd, notand, "INA"));

    ASSERT(range_has(notand, negshl,
        "        LDA 1,S\n"
        "        AND #$FFF0\n"
        "        STA 1,S\n"));
    ASSERT(!range_has(notand, negshl, "EOR #$FFFF"));

    ASSERT(count_line_range(negshl, end, "        ASL A\n") == 15);
    ASSERT(!range_has(negshl, end, "~SHL16"));

    free(asm_out);
    cg_builder_free(b);
    return 1;
}

/* A constant on the right of a word compare is the immediate.
 * Signed inequalities subtract it, so V is the overflow of that
 * subtraction. Equality and unsigned compares use CMP, except a
 * zero unsigned compare, which must stay SBC: the peephole
 * deletes CMP #$0000 after PLA and would drop the carry.
 * Two stack operands, and a constant on the left, stay the
 * direct-page subtract. */
static int test_emit_const_cmp(void) {
    cg_config_t cfg = CG_CONFIG_DEFAULT;
    cfg.native_peephole = false;
    cfg.opt_level = 0;
    cg_builder_t *b = cg_builder_create(&cfg);
    ASSERT(b != NULL);

    cg_begin_function(b, "sgt", 2, 0);
    cg_emit_load_local(b, 1, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 1);
    cg_emit_compare(b, PC_GRT, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    cg_begin_function(b, "eq5", 2, 0);
    cg_emit_load_local(b, 1, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 5);
    cg_emit_compare(b, PC_EQU, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    cg_begin_function(b, "ugt", 2, 0);
    cg_emit_load_local(b, 1, CG_TYPE_UWORD);
    cg_emit_ldc_word(b, 1);
    cg_emit_compare(b, PC_GRT, CG_TYPE_UWORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    cg_begin_function(b, "ugt0", 2, 0);
    cg_emit_load_local(b, 1, CG_TYPE_UWORD);
    cg_emit_ldc_word(b, 0);
    cg_emit_compare(b, PC_GRT, CG_TYPE_UWORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    cg_begin_function(b, "sgtn", 2, 0);
    cg_emit_load_local(b, 1, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 1);
    cg_emit_unop(b, PC_NGI, CG_TYPE_WORD);
    cg_emit_compare(b, PC_GRT, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    cg_begin_function(b, "left", 2, 0);
    cg_emit_ldc_word(b, 1);
    cg_emit_load_local(b, 1, CG_TYPE_WORD);
    cg_emit_compare(b, PC_GRT, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    cg_begin_function(b, "vars", 4, 0);
    cg_emit_load_local(b, 1, CG_TYPE_WORD);
    cg_emit_load_local(b, 3, CG_TYPE_WORD);
    cg_emit_compare(b, PC_GRT, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    char *asm_out = generate_to_string(b);
    ASSERT(asm_out != NULL);
    char *sgt = strstr(asm_out, "Function: sgt");
    char *eq5 = strstr(asm_out, "Function: eq5");
    char *ugt = strstr(asm_out, "Function: ugt");
    char *ugt0 = strstr(asm_out, "Function: ugt0");
    char *sgtn = strstr(asm_out, "Function: sgtn");
    char *left = strstr(asm_out, "Function: left");
    char *vars = strstr(asm_out, "Function: vars");
    char *end = asm_out + strlen(asm_out);
    ASSERT(sgt && eq5 && ugt && ugt0 && sgtn && left && vars);
    ASSERT(sgt < eq5 && eq5 < ugt && ugt < ugt0 && ugt0 < sgtn &&
           sgtn < left && left < vars);

    ASSERT(range_has(sgt, eq5,
        "        PLA\n"
        "        SEC\n"
        "        SBC #$0001\n"));
    ASSERT(!range_has(sgt, eq5, "STA 4"));
    ASSERT(!range_has(sgt, eq5, "SBC 4"));

    ASSERT(range_has(eq5, ugt,
        "        PLA\n"
        "        CMP #$0005\n"));
    /* The frame prologue is SEC / SBC #locals. The compare itself
     * must not park the operand in the direct-page scratch. */
    ASSERT(!range_has(eq5, ugt, "STA 4"));
    ASSERT(!range_has(eq5, ugt, "SBC 4"));

    ASSERT(range_has(ugt, ugt0,
        "        PLA\n"
        "        CMP #$0001\n"));
    ASSERT(!range_has(ugt, ugt0, "STA 4"));

    ASSERT(range_has(ugt0, sgtn,
        "        PLA\n"
        "        SEC\n"
        "        SBC #$0000\n"));
    ASSERT(!range_has(ugt0, sgtn, "CMP #$0000"));

    ASSERT(range_has(sgtn, left,
        "        PLA\n"
        "        SEC\n"
        "        SBC #$FFFF\n"));
    ASSERT(!range_has(sgtn, left, "EOR #$FFFF"));

    ASSERT(range_has(left, vars, "        PEA #$0001\n"));
    ASSERT(range_has(left, vars, "        STA 4\n"));
    ASSERT(range_has(left, vars, "        SBC 4\n"));
    ASSERT(!range_has(left, vars, "SBC #$0001"));

    ASSERT(range_has(vars, end, "        STA 4\n"));
    ASSERT(range_has(vars, end, "        SBC 4\n"));
    ASSERT(!range_has(vars, end, "CMP #"));

    free(asm_out);
    cg_builder_free(b);

    /* -O1 deletes CMP #$0000 after PLA. The carry must still come
     * from the subtract. */
    cfg.native_peephole = true;
    cfg.opt_level = 1;
    b = cg_builder_create(&cfg);
    ASSERT(b != NULL);
    cg_begin_function(b, "ugt0o", 2, 0);
    cg_emit_load_local(b, 1, CG_TYPE_UWORD);
    cg_emit_ldc_word(b, 0);
    cg_emit_compare(b, PC_GRT, CG_TYPE_UWORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);
    asm_out = generate_to_string(b);
    ASSERT(asm_out != NULL);
    ASSERT(strstr(asm_out, "        SBC #$0000\n") != NULL);
    ASSERT(strstr(asm_out, "CMP #$0000") == NULL);
    free(asm_out);
    cg_builder_free(b);
    return 1;
}

/* Logical NOT of a word constant is 0 or 1. A constant false jump
 * is BRA, and a constant true jump is nothing. A variable condition
 * still tests the popped word. */
static int test_emit_const_cond(void) {
    cg_config_t cfg = CG_CONFIG_DEFAULT;
    cfg.native_peephole = false;
    cfg.opt_level = 0;
    cg_builder_t *b = cg_builder_create(&cfg);
    ASSERT(b != NULL);

    int l0 = cg_new_label(b);
    cg_begin_function(b, "fjp0", 0, 0);
    cg_emit_ldc_word(b, 0);
    cg_emit_fjp(b, l0);
    cg_emit_label(b, l0);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    int l1 = cg_new_label(b);
    cg_begin_function(b, "fjp1", 0, 0);
    cg_emit_ldc_word(b, 1);
    cg_emit_fjp(b, l1);
    cg_emit_label(b, l1);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    int l2 = cg_new_label(b);
    cg_begin_function(b, "notfjp", 0, 0);
    cg_emit_ldc_word(b, 0);
    cg_emit_unop(b, PC_NOT, CG_TYPE_WORD);
    cg_emit_fjp(b, l2);
    cg_emit_label(b, l2);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    int l3 = cg_new_label(b);
    cg_begin_function(b, "notfjp1", 0, 0);
    cg_emit_ldc_word(b, 1);
    cg_emit_unop(b, PC_NOT, CG_TYPE_WORD);
    cg_emit_fjp(b, l3);
    cg_emit_label(b, l3);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    int l4 = cg_new_label(b);
    cg_begin_function(b, "bang0", 0, 0);
    cg_emit_ldc_word(b, 0);
    cg_emit_unop(b, PC_NOT, CG_TYPE_WORD);
    cg_emit_unop(b, PC_NOT, CG_TYPE_WORD);
    cg_emit_fjp(b, l4);
    cg_emit_label(b, l4);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    int l5 = cg_new_label(b);
    cg_begin_function(b, "tilde", 0, 0);
    cg_emit_ldc_word(b, 0);
    cg_emit_unop(b, PC_BNT, CG_TYPE_WORD);
    cg_emit_fjp(b, l5);
    cg_emit_label(b, l5);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    int l6 = cg_new_label(b);
    cg_begin_function(b, "tjp1", 0, 0);
    cg_emit_ldc_word(b, 1);
    cg_emit_tjp(b, l6);
    cg_emit_label(b, l6);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    int l7 = cg_new_label(b);
    cg_begin_function(b, "tjp0", 0, 0);
    cg_emit_ldc_word(b, 0);
    cg_emit_tjp(b, l7);
    cg_emit_label(b, l7);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "not5", 0, 0);
    cg_emit_ldc_word(b, 5);
    cg_emit_unop(b, PC_NOT, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    cg_begin_function(b, "notadd", 2, 0);
    cg_emit_load_local(b, 1, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 5);
    cg_emit_unop(b, PC_NOT, CG_TYPE_WORD);
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    int l8 = cg_new_label(b);
    cg_begin_function(b, "varfjp", 2, 0);
    cg_emit_load_local(b, 1, CG_TYPE_WORD);
    cg_emit_fjp(b, l8);
    cg_emit_label(b, l8);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "varnot", 2, 0);
    cg_emit_load_local(b, 1, CG_TYPE_WORD);
    cg_emit_unop(b, PC_NOT, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    char *asm_out = generate_to_string(b);
    ASSERT(asm_out != NULL);
    char *fjp0 = strstr(asm_out, "Function: fjp0");
    char *fjp1 = strstr(asm_out, "Function: fjp1");
    char *notfjp = strstr(asm_out, "Function: notfjp");
    char *notfjp1 = strstr(asm_out, "Function: notfjp1");
    char *bang0 = strstr(asm_out, "Function: bang0");
    char *tilde = strstr(asm_out, "Function: tilde");
    char *tjp1 = strstr(asm_out, "Function: tjp1");
    char *tjp0 = strstr(asm_out, "Function: tjp0");
    char *not5 = strstr(asm_out, "Function: not5");
    char *notadd = strstr(asm_out, "Function: notadd");
    char *varfjp = strstr(asm_out, "Function: varfjp");
    char *varnot = strstr(asm_out, "Function: varnot");
    char *end = asm_out + strlen(asm_out);
    ASSERT(fjp0 && fjp1 && notfjp && notfjp1 && bang0 && tilde &&
           tjp1 && tjp0 && not5 && notadd && varfjp && varnot);
    ASSERT(fjp0 < fjp1 && fjp1 < notfjp && notfjp < notfjp1 &&
           notfjp1 < bang0 && bang0 < tilde && tilde < tjp1 &&
           tjp1 < tjp0 && tjp0 < not5 && not5 < notadd &&
           notadd < varfjp && varfjp < varnot);

    ASSERT(range_has(fjp0, fjp1, "        BRA _L"));
    ASSERT(!range_has(fjp0, fjp1, "BEQ"));
    ASSERT(!range_has(fjp0, fjp1, "CMP"));

    ASSERT(!range_has(fjp1, notfjp, "BRA"));
    ASSERT(!range_has(fjp1, notfjp, "BEQ"));
    ASSERT(!range_has(fjp1, notfjp, "CMP"));

    ASSERT(!range_has(notfjp, notfjp1, "BRA"));
    ASSERT(!range_has(notfjp, notfjp1, "BEQ"));
    ASSERT(!range_has(notfjp, notfjp1, "CMP"));

    ASSERT(range_has(notfjp1, bang0, "        BRA _L"));
    ASSERT(!range_has(notfjp1, bang0, "CMP"));

    ASSERT(range_has(bang0, tilde, "        BRA _L"));
    ASSERT(!range_has(bang0, tilde, "CMP"));

    ASSERT(!range_has(tilde, tjp1, "BRA"));
    ASSERT(!range_has(tilde, tjp1, "EOR"));

    ASSERT(range_has(tjp1, tjp0, "        BRA _L"));
    ASSERT(!range_has(tjp1, tjp0, "BNE"));

    ASSERT(!range_has(tjp0, not5, "BRA"));
    ASSERT(!range_has(tjp0, not5, "BNE"));

    ASSERT(range_has(not5, notadd, "        LDA #$0000\n"));
    ASSERT(!range_has(not5, notadd, "BNE"));
    ASSERT(!range_has(not5, notadd, "CMP"));

    ASSERT(range_has(notadd, varfjp,
        "        LDA 1,S\n"
        "        CLC\n"
        "        ADC #$0000\n"
        "        STA 1,S\n"));
    ASSERT(!range_has(notadd, varfjp, "BNE"));

    ASSERT(range_has(varfjp, varnot,
        "        PLA\n"
        "        CMP #$0000\n"
        "        BEQ _L"));
    ASSERT(range_has(varnot, end, "        BNE _NOTF"));
    ASSERT(range_has(varnot, end, "        CMP #$0000\n"));

    free(asm_out);
    cg_builder_free(b);
    return 1;
}

/* A word constant stored into a frame slot or a named global is
 * LDA # / STA. The address is not built and the value is not
 * pushed. A word constant stored through a direct-page pointer
 * is LDA # / STA [dp]: the pointer's own three bytes are the
 * long indirect. A computed address, a byte store, and a
 * variable value stay indirect. */
static int test_emit_const_store(void) {
    cg_config_t cfg = CG_CONFIG_DEFAULT;
    cfg.native_peephole = false;
    cfg.opt_level = 0;
    cg_builder_t *b = cg_builder_create(&cfg);
    ASSERT(b != NULL);
    cg_decl_global(b, "gval", CG_TYPE_WORD, 2);
    cg_decl_global(b, "gfar", CG_TYPE_WORD, 2);

    cg_begin_function(b, "stlocal", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_ldc_word(b, 0x1234);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "stnot", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_ldc_word(b, 5);
    cg_emit_unop(b, PC_NOT, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "stwide", 0, 0);
    cg_emit_addr_local(b, 300);
    cg_emit_ldc_word(b, 1);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "stglob", 0, 0);
    cg_emit_addr_global(b, "gval");
    cg_emit_ldc_word(b, 7);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "stfar", 0, 0);
    cg_emit_addr_global_far(b, "gfar");
    cg_emit_ldc_word(b, 7);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "ststr", 0, 0);
    cg_emit_ldc_word(b, 0x42);
    cg_emit_store_local(b, 18, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "stsro", 0, 0);
    cg_emit_ldc_word(b, 9);
    cg_emit_store_global(b, "gval", CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "stvar", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 18, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "stbyte", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_ldc_word(b, 0x1234);
    cg_emit_store_indirect(b, CG_TYPE_BYTE);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "stptr", 0, 0);
    cg_emit_load_local(b, 16, CG_TYPE_POINTER);
    cg_emit_ldc_word(b, 7);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    char *asm_out = generate_to_string(b);
    ASSERT(asm_out != NULL);
    char *stlocal = strstr(asm_out, "Function: stlocal");
    char *stnot = strstr(asm_out, "Function: stnot");
    char *stwide = strstr(asm_out, "Function: stwide");
    char *stglob = strstr(asm_out, "Function: stglob");
    char *stfar = strstr(asm_out, "Function: stfar");
    char *ststr = strstr(asm_out, "Function: ststr");
    char *stsro = strstr(asm_out, "Function: stsro");
    char *stvar = strstr(asm_out, "Function: stvar");
    char *stbyte = strstr(asm_out, "Function: stbyte");
    char *stptr = strstr(asm_out, "Function: stptr");
    char *end = asm_out + strlen(asm_out);
    ASSERT(stlocal && stnot && stwide && stglob && stfar && ststr &&
           stsro && stvar && stbyte && stptr);
    ASSERT(stlocal < stnot && stnot < stwide && stwide < stglob &&
           stglob < stfar && stfar < ststr && ststr < stsro &&
           stsro < stvar && stvar < stbyte && stbyte < stptr);

    ASSERT(range_has(stlocal, stnot,
        "        LDA #$1234\n"
        "        STA 16\n"));
    ASSERT(!range_has(stlocal, stnot, "TDC"));
    ASSERT(!range_has(stlocal, stnot, "PHA"));
    ASSERT(!range_has(stlocal, stnot, "[$02]"));

    ASSERT(range_has(stnot, stwide,
        "        LDA #$0000\n"
        "        STA 16\n"));
    ASSERT(!range_has(stnot, stwide, "TDC"));
    ASSERT(!range_has(stnot, stwide, "BNE"));

    ASSERT(range_has(stwide, stglob, "        LDY #$012C\n"));
    ASSERT(range_has(stwide, stglob, "        STA [$0C],Y\n"));
    ASSERT(!range_has(stwide, stglob, "TDC"));

    ASSERT(range_has(stglob, stfar,
        "        LDA #$0007\n"
        "        STA gval\n"));
    ASSERT(!range_has(stglob, stfar, "PEA"));
    ASSERT(!range_has(stglob, stfar, "[$02]"));

    ASSERT(range_has(stfar, ststr,
        "        LDA #$0007\n"
        "        STA >gfar\n"));
    ASSERT(!range_has(stfar, ststr, "[$02]"));

    ASSERT(range_has(ststr, stsro,
        "        LDA #$0042\n"
        "        STA 18\n"));
    ASSERT(!range_has(ststr, stsro, "PHA"));

    ASSERT(range_has(stsro, stvar,
        "        LDA #$0009\n"
        "        STA gval\n"));
    ASSERT(!range_has(stsro, stvar, "PHA"));

    ASSERT(range_has(stvar, stbyte,
        "        LDA 18\n"
        "        STA 16\n"));
    ASSERT(!range_has(stvar, stbyte, "STA [$02]"));
    ASSERT(!range_has(stvar, stbyte, "TDC"));

    /* CG-04: a store through the local's address is a store to its slot. */
    ASSERT(!range_has(stbyte, stptr, "STA [$02]"));
    ASSERT(!range_has(stbyte, stptr, "TDC"));
    ASSERT(range_has(stbyte, stptr, "        SEP #$20\n"));

    ASSERT(range_has(stptr, end,
        "        LDA #$0007\n"
        "        STA [16]\n"));
    ASSERT(!range_has(stptr, end, "STA [$02]"));
    ASSERT(!range_has(stptr, end, "        PEI 16\n"));
    ASSERT(!range_has(stptr, end, "        STA 16\n"));

    free(asm_out);
    cg_builder_free(b);
    return 1;
}

/* A word constant stored through a pointer that already lives in
 * the direct page is LDA # / STA [dp]. The three bytes at that
 * slot are the long indirect, so the bank is the pointer's bank.
 * A long constant copies the pointer to $02 first, then stores
 * the low word and the high word through STA [$02],Y. A long
 * value, a pointer past the direct page, and a global pointer
 * stay the copy through $02. A direct word value is LDA of that
 * word and STA [dp]. */
static int test_emit_ptr_kstore(void) {
    cg_config_t cfg = CG_CONFIG_DEFAULT;
    cfg.native_peephole = false;
    cfg.opt_level = 0;
    cg_builder_t *b = cg_builder_create(&cfg);
    ASSERT(b != NULL);
    cg_decl_global(b, "gpk", CG_TYPE_POINTER, 4);

    cg_begin_function(b, "pk5", 0, 0);
    cg_emit_load_local(b, 16, CG_TYPE_POINTER);
    cg_emit_ldc_word(b, 5);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "pkneg", 0, 0);
    cg_emit_load_local(b, 16, CG_TYPE_POINTER);
    cg_emit_ldc_word(b, 5);
    cg_emit_unop(b, PC_NGI, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "pkparm", 16, 4);
    cg_emit_load_param(b, 0, CG_TYPE_POINTER);
    cg_emit_ldc_word(b, 7);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "pkbyte", 0, 0);
    cg_emit_load_local(b, 16, CG_TYPE_POINTER);
    cg_emit_ldc_word(b, 0x5A);
    cg_emit_store_indirect(b, CG_TYPE_BYTE);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "pklong", 0, 0);
    cg_emit_load_local(b, 16, CG_TYPE_POINTER);
    cg_emit_ldc_long(b, 0x12345678);
    cg_emit_store_indirect(b, CG_TYPE_LONG);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "pkwide", 0, 0);
    cg_emit_load_local(b, 300, CG_TYPE_POINTER);
    cg_emit_ldc_word(b, 7);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "pkglob", 0, 0);
    cg_emit_load_global(b, "gpk", CG_TYPE_POINTER);
    cg_emit_ldc_word(b, 7);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "pkvar", 0, 0);
    cg_emit_load_local(b, 16, CG_TYPE_POINTER);
    cg_emit_load_local(b, 20, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    char *asm_out = generate_to_string(b);
    ASSERT(asm_out != NULL);
    char *pk5 = strstr(asm_out, "Function: pk5");
    char *pkneg = strstr(asm_out, "Function: pkneg");
    char *pkparm = strstr(asm_out, "Function: pkparm");
    char *pkbyte = strstr(asm_out, "Function: pkbyte");
    char *pklong = strstr(asm_out, "Function: pklong");
    char *pkwide = strstr(asm_out, "Function: pkwide");
    char *pkglob = strstr(asm_out, "Function: pkglob");
    char *pkvar = strstr(asm_out, "Function: pkvar");
    char *end = asm_out + strlen(asm_out);
    ASSERT(pk5 && pkneg && pkparm && pkbyte && pklong && pkwide &&
           pkglob && pkvar);
    ASSERT(pk5 < pkneg && pkneg < pkparm && pkparm < pkbyte &&
           pkbyte < pklong && pklong < pkwide && pkwide < pkglob &&
           pkglob < pkvar);

    ASSERT(range_has(pk5, pkneg,
        "        LDA #$0005\n"
        "        STA [16]\n"));
    ASSERT(!range_has(pk5, pkneg, "STA [$02]"));
    ASSERT(!range_has(pk5, pkneg, "        PEI 16\n"));
    ASSERT(!range_has(pk5, pkneg, "        STA 16\n"));

    ASSERT(range_has(pkneg, pkparm,
        "        LDA #$FFFB\n"
        "        STA [16]\n"));
    ASSERT(!range_has(pkneg, pkparm, "STA [$02]"));

    ASSERT(range_has(pkparm, pkbyte,
        "        LDA #$0007\n"
        "        STA [20]\n"));
    ASSERT(!range_has(pkparm, pkbyte, "STA [$02]"));

    ASSERT(range_has(pkbyte, pklong,
        "        LDA #$005A\n"
        "        SEP #$20\n"
        "        STA [16]\n"
        "        REP #$20\n"));
    ASSERT(!range_has(pkbyte, pklong, "STA [$02]"));

    ASSERT(range_has(pklong, pkwide,
        "        LDA 16\n"
        "        STA 2\n"
        "        LDA 18\n"
        "        STA 4\n"
        "        LDA #$5678\n"
        "        STA [$02]\n"
        "        LDA #$1234\n"
        "        LDY #$0002\n"
        "        STA [$02],Y\n"));
    ASSERT(!range_has(pklong, pkwide, "STA [16]"));

    ASSERT(range_has(pkwide, pkglob, "        LDY #$012C\n"));
    ASSERT(range_has(pkwide, pkglob, "STA [$02]"));
    ASSERT(!range_has(pkwide, pkglob, "STA [300]"));

    ASSERT(range_has(pkglob, pkvar, "STA [$02]"));
    ASSERT(range_has(pkglob, pkvar, "        LDA gpk\n"));
    ASSERT(!range_has(pkglob, pkvar, "STA [16]"));

    ASSERT(range_has(pkvar, end,
        "        LDA 20\n"
        "        STA [16]\n"));
    ASSERT(!range_has(pkvar, end, "STA [$02]"));
    ASSERT(!range_has(pkvar, end, "        PEI 20\n"));

    free(asm_out);
    cg_builder_free(b);
    return 1;
}

/* A direct word stored through a direct-page pointer is LDA of
 * the word and STA [dp]. The pointer is not copied to $02.
 * A direct byte is SEP, LDA, STA [dp], REP. A direct long copies
 * the pointer to $02 first, then stores both words through
 * STA [$02],Y. A pointer past the direct page stays the copy. */
static int test_emit_ptr_vstore(void) {
    cg_config_t cfg = CG_CONFIG_DEFAULT;
    cfg.native_peephole = false;
    cfg.opt_level = 0;
    cg_builder_t *b = cg_builder_create(&cfg);
    ASSERT(b != NULL);
    cg_decl_global(b, "gpv", CG_TYPE_WORD, 2);

    cg_begin_function(b, "pvparm", 16, 6);
    cg_emit_load_param(b, 0, CG_TYPE_POINTER);
    cg_emit_load_param(b, 4, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "pvwide", 0, 0);
    cg_emit_load_local(b, 16, CG_TYPE_POINTER);
    cg_emit_load_local(b, 300, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "pvgsrc", 0, 0);
    cg_emit_load_local(b, 16, CG_TYPE_POINTER);
    cg_emit_load_global(b, "gpv", CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "pvcnv", 0, 0);
    cg_emit_load_local(b, 16, CG_TYPE_POINTER);
    cg_emit_load_local(b, 18, CG_TYPE_WORD);
    cg_emit_convert(b, CG_TYPE_WORD, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "pvbyte", 0, 0);
    cg_emit_load_local(b, 16, CG_TYPE_POINTER);
    cg_emit_load_local(b, 22, CG_TYPE_UBYTE);
    cg_emit_store_indirect(b, CG_TYPE_BYTE);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "pvlong", 0, 0);
    cg_emit_load_local(b, 16, CG_TYPE_POINTER);
    cg_emit_load_local(b, 20, CG_TYPE_LONG);
    cg_emit_store_indirect(b, CG_TYPE_LONG);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "pvwidep", 0, 0);
    cg_emit_load_local(b, 300, CG_TYPE_POINTER);
    cg_emit_load_local(b, 16, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    char *asm_out = generate_to_string(b);
    ASSERT(asm_out != NULL);
    char *pvparm = strstr(asm_out, "Function: pvparm");
    char *pvwide = strstr(asm_out, "Function: pvwide");
    char *pvgsrc = strstr(asm_out, "Function: pvgsrc");
    char *pvcnv = strstr(asm_out, "Function: pvcnv");
    char *pvbyte = strstr(asm_out, "Function: pvbyte");
    char *pvlong = strstr(asm_out, "Function: pvlong");
    char *pvwidep = strstr(asm_out, "Function: pvwidep");
    char *end = asm_out + strlen(asm_out);
    ASSERT(pvparm && pvwide && pvgsrc && pvcnv && pvbyte && pvlong && pvwidep);
    ASSERT(pvparm < pvwide && pvwide < pvgsrc && pvgsrc < pvcnv &&
           pvcnv < pvbyte && pvbyte < pvlong && pvlong < pvwidep);

    ASSERT(range_has(pvparm, pvwide,
        "        LDA 24\n"
        "        STA [20]\n"));
    ASSERT(!range_has(pvparm, pvwide, "STA [$02]"));

    ASSERT(range_has(pvwide, pvgsrc, "        LDY #$012C\n"));
    ASSERT(range_has(pvwide, pvgsrc, "        LDA [$0C],Y\n"));
    ASSERT(range_has(pvwide, pvgsrc, "        STA [16]\n"));
    ASSERT(!range_has(pvwide, pvgsrc, "STA [$02]"));

    ASSERT(range_has(pvgsrc, pvcnv,
        "        LDA gpv\n"
        "        STA [16]\n"));
    ASSERT(!range_has(pvgsrc, pvcnv, "STA [$02]"));

    ASSERT(range_has(pvcnv, pvbyte,
        "        LDA 18\n"
        "        STA [16]\n"));
    ASSERT(!range_has(pvcnv, pvbyte, "STA [$02]"));

    ASSERT(range_has(pvbyte, pvlong,
        "        SEP #$20\n"
        "        LDA 22\n"
        "        STA [16]\n"
        "        REP #$20\n"));
    ASSERT(!range_has(pvbyte, pvlong, "STA [$02]"));

    ASSERT(range_has(pvlong, pvwidep,
        "        LDA 16\n"
        "        STA 2\n"
        "        LDA 18\n"
        "        STA 4\n"
        "        LDA 20\n"
        "        STA [$02]\n"
        "        LDA 22\n"
        "        LDY #$0002\n"
        "        STA [$02],Y\n"));
    ASSERT(!range_has(pvlong, pvwidep, "STA [16]"));

    ASSERT(range_has(pvwidep, end, "        LDY #$012C\n"));
    ASSERT(range_has(pvwidep, end, "STA [$02]"));
    ASSERT(!range_has(pvwidep, end, "STA [16]"));
    ASSERT(range_has(pvwidep, end, "        PEI 16\n"));

    free(asm_out);
    cg_builder_free(b);
    return 1;
}

/* A byte constant stored through a direct-page pointer is LDA #,
 * SEP, STA [dp], REP. The pointer's bank is kept. A convert of
 * the constant to a byte stores the low byte. A byte variable
 * and a pointer past the direct page stay the copy through $02. */
static int test_emit_ptr_bstore(void) {
    cg_config_t cfg = CG_CONFIG_DEFAULT;
    cfg.native_peephole = false;
    cfg.opt_level = 0;
    cg_builder_t *b = cg_builder_create(&cfg);
    ASSERT(b != NULL);

    cg_begin_function(b, "pbcnv", 0, 0);
    cg_emit_load_local(b, 16, CG_TYPE_POINTER);
    cg_emit_ldc_word(b, 0x15A);
    cg_emit_convert(b, CG_TYPE_WORD, CG_TYPE_UBYTE);
    cg_emit_store_indirect(b, CG_TYPE_UBYTE);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "pbparm", 16, 4);
    cg_emit_load_param(b, 0, CG_TYPE_POINTER);
    cg_emit_ldc_word(b, 0x81);
    cg_emit_store_indirect(b, CG_TYPE_BYTE);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "pbvar", 0, 0);
    cg_emit_load_local(b, 16, CG_TYPE_POINTER);
    cg_emit_load_local(b, 22, CG_TYPE_UBYTE);
    cg_emit_store_indirect(b, CG_TYPE_BYTE);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "pbwide", 0, 0);
    cg_emit_load_local(b, 300, CG_TYPE_POINTER);
    cg_emit_ldc_word(b, 0x5A);
    cg_emit_store_indirect(b, CG_TYPE_BYTE);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    char *asm_out = generate_to_string(b);
    ASSERT(asm_out != NULL);
    char *pbcnv = strstr(asm_out, "Function: pbcnv");
    char *pbparm = strstr(asm_out, "Function: pbparm");
    char *pbvar = strstr(asm_out, "Function: pbvar");
    char *pbwide = strstr(asm_out, "Function: pbwide");
    char *end = asm_out + strlen(asm_out);
    ASSERT(pbcnv && pbparm && pbvar && pbwide);
    ASSERT(pbcnv < pbparm && pbparm < pbvar && pbvar < pbwide);

    ASSERT(range_has(pbcnv, pbparm,
        "        LDA #$015A\n"
        "        SEP #$20\n"
        "        STA [16]\n"
        "        REP #$20\n"));
    ASSERT(!range_has(pbcnv, pbparm, "STA [$02]"));

    ASSERT(range_has(pbparm, pbvar,
        "        LDA #$0081\n"
        "        SEP #$20\n"
        "        STA [20]\n"
        "        REP #$20\n"));
    ASSERT(!range_has(pbparm, pbvar, "STA [$02]"));

    ASSERT(range_has(pbvar, pbwide,
        "        SEP #$20\n"
        "        LDA 22\n"
        "        STA [16]\n"
        "        REP #$20\n"));
    ASSERT(!range_has(pbvar, pbwide, "STA [$02]"));

    ASSERT(range_has(pbwide, end, "        LDY #$012C\n"));
    ASSERT(range_has(pbwide, end, "        SEP #$20\n"));
    ASSERT(range_has(pbwide, end, "STA [$02]"));
    ASSERT(!range_has(pbwide, end, "STA [300]"));

    free(asm_out);
    cg_builder_free(b);
    return 1;
}

/* A direct byte stored through a direct-page pointer is SEP,
 * LDA of that byte, STA [dp], REP. The pointer is not copied
 * to $02. A pointer past the direct page stays the copy. */
static int test_emit_ptr_bvstore(void) {
    cg_config_t cfg = CG_CONFIG_DEFAULT;
    cfg.native_peephole = false;
    cfg.opt_level = 0;
    cg_builder_t *b = cg_builder_create(&cfg);
    ASSERT(b != NULL);
    cg_decl_global(b, "gbv", CG_TYPE_UBYTE, 1);

    cg_begin_function(b, "pbvparm", 16, 6);
    cg_emit_load_param(b, 0, CG_TYPE_POINTER);
    cg_emit_load_param(b, 4, CG_TYPE_UBYTE);
    cg_emit_store_indirect(b, CG_TYPE_BYTE);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "pbvgsrc", 0, 0);
    cg_emit_load_local(b, 16, CG_TYPE_POINTER);
    cg_emit_load_global(b, "gbv", CG_TYPE_UBYTE);
    cg_emit_store_indirect(b, CG_TYPE_BYTE);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "pbvwide", 0, 0);
    cg_emit_load_local(b, 16, CG_TYPE_POINTER);
    cg_emit_load_local(b, 300, CG_TYPE_UBYTE);
    cg_emit_store_indirect(b, CG_TYPE_BYTE);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "pbvwidep", 0, 0);
    cg_emit_load_local(b, 300, CG_TYPE_POINTER);
    cg_emit_load_local(b, 22, CG_TYPE_UBYTE);
    cg_emit_store_indirect(b, CG_TYPE_BYTE);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    char *asm_out = generate_to_string(b);
    ASSERT(asm_out != NULL);
    char *pbvparm = strstr(asm_out, "Function: pbvparm");
    char *pbvgsrc = strstr(asm_out, "Function: pbvgsrc");
    char *pbvwide = strstr(asm_out, "Function: pbvwide");
    char *pbvwidep = strstr(asm_out, "Function: pbvwidep");
    char *end = asm_out + strlen(asm_out);
    ASSERT(pbvparm && pbvgsrc && pbvwide && pbvwidep);
    ASSERT(pbvparm < pbvgsrc && pbvgsrc < pbvwide && pbvwide < pbvwidep);

    ASSERT(range_has(pbvparm, pbvgsrc,
        "        SEP #$20\n"
        "        LDA 24\n"
        "        STA [20]\n"
        "        REP #$20\n"));
    ASSERT(!range_has(pbvparm, pbvgsrc, "STA [$02]"));

    ASSERT(range_has(pbvgsrc, pbvwide,
        "        SEP #$20\n"
        "        LDA gbv\n"
        "        STA [16]\n"
        "        REP #$20\n"));
    ASSERT(!range_has(pbvgsrc, pbvwide, "STA [$02]"));

    ASSERT(range_has(pbvwide, pbvwidep, "        LDY #$012C\n"));
    ASSERT(range_has(pbvwide, pbvwidep, "        LDA [$0C],Y\n"));
    ASSERT(range_has(pbvwide, pbvwidep, "        STA [16]\n"));
    ASSERT(range_has(pbvwide, pbvwidep, "        SEP #$20\n"));
    ASSERT(!range_has(pbvwide, pbvwidep, "STA [$02]"));

    ASSERT(range_has(pbvwidep, end, "        SEP #$20\n"));
    ASSERT(range_has(pbvwidep, end, "STA [$02]"));
    ASSERT(!range_has(pbvwidep, end, "STA [16]"));

    free(asm_out);
    cg_builder_free(b);
    return 1;
}

/* A long constant stored through a direct-page pointer copies
 * the pointer to $02, then writes the low word at STA [$02]
 * and the high word at STA [$02],Y. A pointer past the direct
 * page stays the copy. */
static int test_emit_ptr_lstore(void) {
    cg_config_t cfg = CG_CONFIG_DEFAULT;
    cfg.native_peephole = false;
    cfg.opt_level = 0;
    cg_builder_t *b = cg_builder_create(&cfg);
    ASSERT(b != NULL);

    cg_begin_function(b, "plparm", 16, 4);
    cg_emit_load_param(b, 0, CG_TYPE_POINTER);
    cg_emit_ldc_long(b, 0x12345678);
    cg_emit_store_indirect(b, CG_TYPE_LONG);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "plneg", 0, 0);
    cg_emit_load_local(b, 16, CG_TYPE_POINTER);
    cg_emit_ldc_long(b, (int32_t)0x80000000);
    cg_emit_store_indirect(b, CG_TYPE_LONG);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "plwide", 0, 0);
    cg_emit_load_local(b, 300, CG_TYPE_POINTER);
    cg_emit_ldc_long(b, 0x12345678);
    cg_emit_store_indirect(b, CG_TYPE_LONG);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    char *asm_out = generate_to_string(b);
    ASSERT(asm_out != NULL);
    char *plparm = strstr(asm_out, "Function: plparm");
    char *plneg = strstr(asm_out, "Function: plneg");
    char *plwide = strstr(asm_out, "Function: plwide");
    char *end = asm_out + strlen(asm_out);
    ASSERT(plparm && plneg && plwide);
    ASSERT(plparm < plneg && plneg < plwide);

    ASSERT(range_has(plparm, plneg,
        "        LDA 20\n"
        "        STA 2\n"
        "        LDA 22\n"
        "        STA 4\n"
        "        LDA #$5678\n"
        "        STA [$02]\n"
        "        LDA #$1234\n"
        "        LDY #$0002\n"
        "        STA [$02],Y\n"));
    ASSERT(!range_has(plparm, plneg, "STA [20]"));

    ASSERT(range_has(plneg, plwide,
        "        LDA 16\n"
        "        STA 2\n"
        "        LDA 18\n"
        "        STA 4\n"
        "        LDA #$0000\n"
        "        STA [$02]\n"
        "        LDA #$8000\n"
        "        LDY #$0002\n"
        "        STA [$02],Y\n"));
    ASSERT(!range_has(plneg, plwide, "STA [16]"));

    ASSERT(range_has(plwide, end, "        LDY #$012C\n"));
    ASSERT(range_has(plwide, end, "STA [$02]"));
    ASSERT(range_has(plwide, end, "        STA [$02],Y\n"));
    ASSERT(!range_has(plwide, end, "STA [300]"));

    free(asm_out);
    cg_builder_free(b);
    return 1;
}

/* A direct long stored through a direct-page pointer copies the
 * pointer to $02, then LDA of the low word, STA [$02], LDA of
 * the high word, and STA [$02],Y. A pointer past the direct
 * page stays the copy. */
static int test_emit_ptr_lvstore(void) {
    cg_config_t cfg = CG_CONFIG_DEFAULT;
    cfg.native_peephole = false;
    cfg.opt_level = 0;
    cg_builder_t *b = cg_builder_create(&cfg);
    ASSERT(b != NULL);
    cg_decl_global(b, "gpl", CG_TYPE_LONG, 4);
    cg_decl_global(b, "gplf", CG_TYPE_LONG, 4);

    cg_begin_function(b, "plvparm", 16, 8);
    cg_emit_load_param(b, 0, CG_TYPE_POINTER);
    cg_emit_load_param(b, 4, CG_TYPE_LONG);
    cg_emit_store_indirect(b, CG_TYPE_LONG);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "plvgsrc", 0, 0);
    cg_emit_load_local(b, 16, CG_TYPE_POINTER);
    cg_emit_load_global(b, "gpl", CG_TYPE_LONG);
    cg_emit_store_indirect(b, CG_TYPE_LONG);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "plvfar", 0, 0);
    cg_emit_load_local(b, 16, CG_TYPE_POINTER);
    cg_emit_load_global_far(b, "gplf", CG_TYPE_LONG);
    cg_emit_store_indirect(b, CG_TYPE_LONG);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "plvwide", 0, 0);
    cg_emit_load_local(b, 16, CG_TYPE_POINTER);
    cg_emit_load_local(b, 300, CG_TYPE_LONG);
    cg_emit_store_indirect(b, CG_TYPE_LONG);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "plvwidep", 0, 0);
    cg_emit_load_local(b, 300, CG_TYPE_POINTER);
    cg_emit_load_local(b, 20, CG_TYPE_LONG);
    cg_emit_store_indirect(b, CG_TYPE_LONG);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    char *asm_out = generate_to_string(b);
    ASSERT(asm_out != NULL);
    char *plvparm = strstr(asm_out, "Function: plvparm");
    char *plvgsrc = strstr(asm_out, "Function: plvgsrc");
    char *plvfar = strstr(asm_out, "Function: plvfar");
    char *plvwide = strstr(asm_out, "Function: plvwide");
    char *plvwidep = strstr(asm_out, "Function: plvwidep");
    char *end = asm_out + strlen(asm_out);
    ASSERT(plvparm && plvgsrc && plvfar && plvwide && plvwidep);
    ASSERT(plvparm < plvgsrc && plvgsrc < plvfar && plvfar < plvwide &&
           plvwide < plvwidep);

    ASSERT(range_has(plvparm, plvgsrc,
        "        LDA 20\n"
        "        STA 2\n"
        "        LDA 22\n"
        "        STA 4\n"
        "        LDA 24\n"
        "        STA [$02]\n"
        "        LDA 26\n"
        "        LDY #$0002\n"
        "        STA [$02],Y\n"));
    ASSERT(!range_has(plvparm, plvgsrc, "STA [20]"));

    ASSERT(range_has(plvgsrc, plvfar,
        "        LDA 16\n"
        "        STA 2\n"
        "        LDA 18\n"
        "        STA 4\n"
        "        LDA gpl\n"
        "        STA [$02]\n"
        "        LDA gpl+2\n"
        "        LDY #$0002\n"
        "        STA [$02],Y\n"));
    ASSERT(!range_has(plvgsrc, plvfar, "STA [16]"));

    ASSERT(range_has(plvfar, plvwide,
        "        LDA 16\n"
        "        STA 2\n"
        "        LDA 18\n"
        "        STA 4\n"
        "        LDA >gplf\n"
        "        STA [$02]\n"
        "        LDA >gplf+2\n"
        "        LDY #$0002\n"
        "        STA [$02],Y\n"));
    ASSERT(!range_has(plvfar, plvwide, "STA [16]"));

    ASSERT(range_has(plvwide, plvwidep,
        "        LDA 16\n"
        "        STA 2\n"
        "        LDA 18\n"
        "        STA 4\n"
        "        LDY #$012C\n"
        "        LDA [$0C],Y\n"
        "        STA [$02]\n"
        "        LDY #$012E\n"
        "        LDA [$0C],Y\n"
        "        LDY #$0002\n"
        "        STA [$02],Y\n"));
    ASSERT(!range_has(plvwide, plvwidep, "STA [16]"));

    ASSERT(range_has(plvwidep, end, "        LDY #$012C\n"));
    ASSERT(range_has(plvwidep, end, "STA [$02]"));
    ASSERT(range_has(plvwidep, end, "        STA [$02],Y\n"));
    ASSERT(!range_has(plvwidep, end, "STA [16]"));

    free(asm_out);
    cg_builder_free(b);
    return 1;
}

/* The low byte of a direct word, stored through a direct-page
 * pointer, is LDA of the word, SEP, STA [dp], REP. The pointer
 * is not copied to $02. A pointer past the direct page stays
 * the copy. */
static int test_emit_ptr_bwstore(void) {
    cg_config_t cfg = CG_CONFIG_DEFAULT;
    cfg.native_peephole = false;
    cfg.opt_level = 0;
    cg_builder_t *b = cg_builder_create(&cfg);
    ASSERT(b != NULL);
    cg_decl_global(b, "gbw", CG_TYPE_WORD, 2);

    cg_begin_function(b, "pbw", 0, 0);
    cg_emit_load_local(b, 16, CG_TYPE_POINTER);
    cg_emit_load_local(b, 20, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_UBYTE);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "pbwcnv", 0, 0);
    cg_emit_load_local(b, 16, CG_TYPE_POINTER);
    cg_emit_load_local(b, 20, CG_TYPE_WORD);
    cg_emit_convert(b, CG_TYPE_WORD, CG_TYPE_UBYTE);
    cg_emit_store_indirect(b, CG_TYPE_UBYTE);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "pbwparm", 16, 6);
    cg_emit_load_param(b, 0, CG_TYPE_POINTER);
    cg_emit_load_param(b, 4, CG_TYPE_WORD);
    cg_emit_convert(b, CG_TYPE_WORD, CG_TYPE_UBYTE);
    cg_emit_store_indirect(b, CG_TYPE_UBYTE);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "pbwglob", 0, 0);
    cg_emit_load_local(b, 16, CG_TYPE_POINTER);
    cg_emit_load_global(b, "gbw", CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_UBYTE);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "pbwwide", 0, 0);
    cg_emit_load_local(b, 300, CG_TYPE_POINTER);
    cg_emit_load_local(b, 20, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_UBYTE);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    char *asm_out = generate_to_string(b);
    ASSERT(asm_out != NULL);
    char *pbw = strstr(asm_out, "Function: pbw");
    char *pbwcnv = strstr(asm_out, "Function: pbwcnv");
    char *pbwparm = strstr(asm_out, "Function: pbwparm");
    char *pbwglob = strstr(asm_out, "Function: pbwglob");
    char *pbwwide = strstr(asm_out, "Function: pbwwide");
    char *end = asm_out + strlen(asm_out);
    ASSERT(pbw && pbwcnv && pbwparm && pbwglob && pbwwide);
    ASSERT(pbw < pbwcnv && pbwcnv < pbwparm && pbwparm < pbwglob &&
           pbwglob < pbwwide);

    ASSERT(range_has(pbw, pbwcnv,
        "        LDA 20\n"
        "        SEP #$20\n"
        "        STA [16]\n"
        "        REP #$20\n"));
    ASSERT(!range_has(pbw, pbwcnv, "STA [$02]"));

    ASSERT(range_has(pbwcnv, pbwparm,
        "        LDA 20\n"
        "        SEP #$20\n"
        "        STA [16]\n"
        "        REP #$20\n"));
    ASSERT(!range_has(pbwcnv, pbwparm, "STA [$02]"));
    ASSERT(!range_has(pbwcnv, pbwparm, "AND #$00FF"));

    ASSERT(range_has(pbwparm, pbwglob,
        "        LDA 24\n"
        "        SEP #$20\n"
        "        STA [20]\n"
        "        REP #$20\n"));
    ASSERT(!range_has(pbwparm, pbwglob, "STA [$02]"));

    ASSERT(range_has(pbwglob, pbwwide,
        "        LDA gbw\n"
        "        SEP #$20\n"
        "        STA [16]\n"
        "        REP #$20\n"));
    ASSERT(!range_has(pbwglob, pbwwide, "STA [$02]"));

    ASSERT(range_has(pbwwide, end, "        LDY #$012C\n"));
    ASSERT(range_has(pbwwide, end, "        SEP #$20\n"));
    ASSERT(range_has(pbwwide, end, "STA [$02]"));
    ASSERT(!range_has(pbwwide, end, "STA [16]"));

    free(asm_out);
    cg_builder_free(b);
    return 1;
}

/* A quad constant stored through a direct-page pointer copies
 * the pointer to $02, then writes four words, low to high, at
 * STA [$02] and STA [$02],Y. A pointer past the direct page
 * stays the copy. */
static int test_emit_ptr_qstore(void) {
    cg_config_t cfg = CG_CONFIG_DEFAULT;
    cfg.native_peephole = false;
    cfg.opt_level = 0;
    cg_builder_t *b = cg_builder_create(&cfg);
    ASSERT(b != NULL);

    cg_begin_function(b, "pq", 0, 0);
    cg_emit_load_local(b, 16, CG_TYPE_POINTER);
    cg_emit_ldc_quad(b, 0x123456789ABCDEF0LL);
    cg_emit_store_indirect(b, CG_TYPE_LLONG);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "pqparm", 16, 4);
    cg_emit_load_param(b, 0, CG_TYPE_POINTER);
    cg_emit_ldc_quad(b, 0x123456789ABCDEF0LL);
    cg_emit_store_indirect(b, CG_TYPE_LLONG);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "pqwide", 0, 0);
    cg_emit_load_local(b, 300, CG_TYPE_POINTER);
    cg_emit_ldc_quad(b, 0x123456789ABCDEF0LL);
    cg_emit_store_indirect(b, CG_TYPE_LLONG);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    char *asm_out = generate_to_string(b);
    ASSERT(asm_out != NULL);
    char *pq = strstr(asm_out, "Function: pq ---");
    char *pqparm = strstr(asm_out, "Function: pqparm");
    char *pqwide = strstr(asm_out, "Function: pqwide");
    char *end = asm_out + strlen(asm_out);
    ASSERT(pq && pqparm && pqwide);
    ASSERT(pq < pqparm && pqparm < pqwide);

    ASSERT(range_has(pq, pqparm,
        "        LDA 16\n"
        "        STA 2\n"
        "        LDA 18\n"
        "        STA 4\n"
        "        LDA #$DEF0\n"
        "        STA [$02]\n"
        "        LDA #$9ABC\n"
        "        LDY #$0002\n"
        "        STA [$02],Y\n"
        "        LDA #$5678\n"
        "        LDY #$0004\n"
        "        STA [$02],Y\n"
        "        LDA #$1234\n"
        "        LDY #$0006\n"
        "        STA [$02],Y\n"));
    ASSERT(!range_has(pq, pqparm, "STA [16]"));

    ASSERT(range_has(pqparm, pqwide,
        "        LDA 20\n"
        "        STA 2\n"
        "        LDA 22\n"
        "        STA 4\n"
        "        LDA #$DEF0\n"
        "        STA [$02]\n"
        "        LDA #$9ABC\n"
        "        LDY #$0002\n"
        "        STA [$02],Y\n"
        "        LDA #$5678\n"
        "        LDY #$0004\n"
        "        STA [$02],Y\n"
        "        LDA #$1234\n"
        "        LDY #$0006\n"
        "        STA [$02],Y\n"));
    ASSERT(!range_has(pqparm, pqwide, "STA [20]"));

    ASSERT(range_has(pqwide, end, "        LDY #$012C\n"));
    ASSERT(range_has(pqwide, end, "STA [$02]"));
    ASSERT(range_has(pqwide, end, "        STA [$02],Y\n"));
    ASSERT(!range_has(pqwide, end, "STA [300]"));

    free(asm_out);
    cg_builder_free(b);
    return 1;
}

/* A direct quad stored through a direct-page pointer copies the
 * pointer to $02, then writes four words, low to high, at
 * STA [$02] and STA [$02],Y. A pointer past the direct page
 * stays the copy. */
static int test_emit_ptr_qvstore(void) {
    cg_config_t cfg = CG_CONFIG_DEFAULT;
    cfg.native_peephole = false;
    cfg.opt_level = 0;
    cg_builder_t *b = cg_builder_create(&cfg);
    ASSERT(b != NULL);
    cg_decl_global(b, "gpq", CG_TYPE_LLONG, 8);

    cg_begin_function(b, "pqv", 0, 0);
    cg_emit_load_local(b, 16, CG_TYPE_POINTER);
    cg_emit_load_local(b, 20, CG_TYPE_LLONG);
    cg_emit_store_indirect(b, CG_TYPE_LLONG);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "pqvparm", 16, 12);
    cg_emit_load_param(b, 0, CG_TYPE_POINTER);
    cg_emit_load_param(b, 4, CG_TYPE_LLONG);
    cg_emit_store_indirect(b, CG_TYPE_LLONG);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "pqvglob", 0, 0);
    cg_emit_load_local(b, 16, CG_TYPE_POINTER);
    cg_emit_load_global(b, "gpq", CG_TYPE_LLONG);
    cg_emit_store_indirect(b, CG_TYPE_LLONG);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "pqvwidep", 0, 0);
    cg_emit_load_local(b, 300, CG_TYPE_POINTER);
    cg_emit_load_local(b, 20, CG_TYPE_LLONG);
    cg_emit_store_indirect(b, CG_TYPE_LLONG);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    char *asm_out = generate_to_string(b);
    ASSERT(asm_out != NULL);
    char *pqv = strstr(asm_out, "Function: pqv ---");
    char *pqvparm = strstr(asm_out, "Function: pqvparm");
    char *pqvglob = strstr(asm_out, "Function: pqvglob");
    char *pqvwidep = strstr(asm_out, "Function: pqvwidep");
    char *end = asm_out + strlen(asm_out);
    ASSERT(pqv && pqvparm && pqvglob && pqvwidep);
    ASSERT(pqv < pqvparm && pqvparm < pqvglob && pqvglob < pqvwidep);

    ASSERT(range_has(pqv, pqvparm,
        "        LDA 16\n"
        "        STA 2\n"
        "        LDA 18\n"
        "        STA 4\n"
        "        LDA 20\n"
        "        STA [$02]\n"
        "        LDA 22\n"
        "        LDY #$0002\n"
        "        STA [$02],Y\n"
        "        LDA 24\n"
        "        LDY #$0004\n"
        "        STA [$02],Y\n"
        "        LDA 26\n"
        "        LDY #$0006\n"
        "        STA [$02],Y\n"));
    ASSERT(!range_has(pqv, pqvparm, "STA [16]"));

    ASSERT(range_has(pqvparm, pqvglob,
        "        LDA 20\n"
        "        STA 2\n"
        "        LDA 22\n"
        "        STA 4\n"
        "        LDA 24\n"
        "        STA [$02]\n"
        "        LDA 26\n"
        "        LDY #$0002\n"
        "        STA [$02],Y\n"
        "        LDA 28\n"
        "        LDY #$0004\n"
        "        STA [$02],Y\n"
        "        LDA 30\n"
        "        LDY #$0006\n"
        "        STA [$02],Y\n"));
    ASSERT(!range_has(pqvparm, pqvglob, "STA [20]"));

    ASSERT(range_has(pqvglob, pqvwidep,
        "        LDA 16\n"
        "        STA 2\n"
        "        LDA 18\n"
        "        STA 4\n"
        "        LDA gpq\n"
        "        STA [$02]\n"
        "        LDA gpq+2\n"
        "        LDY #$0002\n"
        "        STA [$02],Y\n"
        "        LDA gpq+4\n"
        "        LDY #$0004\n"
        "        STA [$02],Y\n"
        "        LDA gpq+6\n"
        "        LDY #$0006\n"
        "        STA [$02],Y\n"));
    ASSERT(!range_has(pqvglob, pqvwidep, "STA [16]"));

    ASSERT(range_has(pqvwidep, end, "        LDY #$012C\n"));
    ASSERT(range_has(pqvwidep, end, "STA [$02]"));
    ASSERT(range_has(pqvwidep, end, "        STA [$02],Y\n"));
    ASSERT(!range_has(pqvwidep, end, "STA [16]"));

    free(asm_out);
    cg_builder_free(b);
    return 1;
}

/* A word loaded through a direct-page pointer and stored to a
 * direct cell is LDA [dp] / STA of that cell. The pointer's bank
 * stays in its slot. A pointer past the page, a global pointer,
 * and a non-zero offset stay the copy through $02. A long that
 * does not cover the pointer is LDA [dp], STA, LDY #2,
 * LDA [dp],Y, STA. A byte load is SEP, LDA [dp], STA, REP. A
 * kept word return is LDA [dp] / TAY. */
static int test_emit_ptr_wload(void) {
    cg_config_t cfg = CG_CONFIG_DEFAULT;
    cfg.native_peephole = false;
    cfg.opt_level = 0;
    cg_builder_t *b = cg_builder_create(&cfg);
    ASSERT(b != NULL);
    cg_decl_global(b, "gval", CG_TYPE_WORD, 2);
    cg_decl_global(b, "gfar", CG_TYPE_WORD, 2);
    cg_decl_global(b, "gpk", CG_TYPE_POINTER, 4);

    cg_begin_function(b, "ldp", 0, 0);
    cg_emit_addr_local(b, 20);
    cg_emit_load_local(b, 16, CG_TYPE_POINTER);
    cg_emit_load_indirect(b, 0, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "ldpparm", 16, 4);
    cg_emit_addr_local(b, 16);
    cg_emit_load_param(b, 0, CG_TYPE_POINTER);
    cg_emit_load_indirect(b, 0, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "ldpglob", 0, 0);
    cg_emit_addr_global(b, "gval");
    cg_emit_load_local(b, 16, CG_TYPE_POINTER);
    cg_emit_load_indirect(b, 0, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "ldpfar", 0, 0);
    cg_emit_addr_global_far(b, "gfar");
    cg_emit_load_local(b, 16, CG_TYPE_POINTER);
    cg_emit_load_indirect(b, 0, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "ldpwide", 0, 0);
    cg_emit_addr_local(b, 300);
    cg_emit_load_local(b, 16, CG_TYPE_POINTER);
    cg_emit_load_indirect(b, 0, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "ldpcnv", 0, 0);
    cg_emit_addr_local(b, 20);
    cg_emit_load_local(b, 16, CG_TYPE_POINTER);
    cg_emit_load_indirect(b, 0, CG_TYPE_WORD);
    cg_emit_convert(b, CG_TYPE_WORD, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "ldpwidep", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 300, CG_TYPE_POINTER);
    cg_emit_load_indirect(b, 0, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "ldpgsrc", 0, 0);
    cg_emit_addr_local(b, 18);
    cg_emit_load_global(b, "gpk", CG_TYPE_POINTER);
    cg_emit_load_indirect(b, 0, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "ldpoff", 0, 0);
    cg_emit_addr_local(b, 20);
    cg_emit_load_local(b, 16, CG_TYPE_POINTER);
    cg_emit_load_indirect(b, 2, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "ldpbyte", 0, 0);
    cg_emit_addr_local(b, 20);
    cg_emit_load_local(b, 16, CG_TYPE_POINTER);
    cg_emit_load_indirect(b, 0, CG_TYPE_BYTE);
    cg_emit_store_indirect(b, CG_TYPE_BYTE);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "ldplong", 0, 0);
    cg_emit_addr_local(b, 20);
    cg_emit_load_local(b, 16, CG_TYPE_POINTER);
    cg_emit_load_indirect(b, 0, CG_TYPE_LONG);
    cg_emit_store_indirect(b, CG_TYPE_LONG);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "ldpret", 0, 0);
    cg_emit_load_local(b, 16, CG_TYPE_POINTER);
    cg_emit_load_indirect(b, 0, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    char *asm_out = generate_to_string(b);
    ASSERT(asm_out != NULL);
    char *ldp = strstr(asm_out, "Function: ldp ---");
    char *ldpparm = strstr(asm_out, "Function: ldpparm ---");
    char *ldpglob = strstr(asm_out, "Function: ldpglob ---");
    char *ldpfar = strstr(asm_out, "Function: ldpfar ---");
    char *ldpwide = strstr(asm_out, "Function: ldpwide ---");
    char *ldpcnv = strstr(asm_out, "Function: ldpcnv ---");
    char *ldpwidep = strstr(asm_out, "Function: ldpwidep ---");
    char *ldpgsrc = strstr(asm_out, "Function: ldpgsrc ---");
    char *ldpoff = strstr(asm_out, "Function: ldpoff ---");
    char *ldpbyte = strstr(asm_out, "Function: ldpbyte ---");
    char *ldplong = strstr(asm_out, "Function: ldplong ---");
    char *ldpret = strstr(asm_out, "Function: ldpret ---");
    char *end = asm_out + strlen(asm_out);
    ASSERT(ldp && ldpparm && ldpglob && ldpfar && ldpwide && ldpcnv &&
           ldpwidep && ldpgsrc && ldpoff && ldpbyte && ldplong && ldpret);
    ASSERT(ldp < ldpparm && ldpparm < ldpglob && ldpglob < ldpfar &&
           ldpfar < ldpwide && ldpwide < ldpcnv && ldpcnv < ldpwidep &&
           ldpwidep < ldpgsrc && ldpgsrc < ldpoff && ldpoff < ldpbyte &&
           ldpbyte < ldplong && ldplong < ldpret);

    ASSERT(range_has(ldp, ldpparm,
        "        LDA [16]\n"
        "        STA 20\n"));
    ASSERT(!range_has(ldp, ldpparm, "STA [$02]"));

    ASSERT(range_has(ldpparm, ldpglob,
        "        LDA [20]\n"
        "        STA 16\n"));
    ASSERT(!range_has(ldpparm, ldpglob, "STA [$02]"));

    ASSERT(range_has(ldpglob, ldpfar,
        "        LDA [16]\n"
        "        STA gval\n"));
    ASSERT(!range_has(ldpglob, ldpfar, "STA [$02]"));

    ASSERT(range_has(ldpfar, ldpwide,
        "        LDA [16]\n"
        "        STA >gfar\n"));
    ASSERT(!range_has(ldpfar, ldpwide, "STA [$02]"));

    ASSERT(range_has(ldpwide, ldpcnv,
        "        LDA [16]\n"
        "        LDY #$012C\n"
        "        STA [$0C],Y\n"));
    ASSERT(!range_has(ldpwide, ldpcnv, "STA [$02]"));

    ASSERT(range_has(ldpcnv, ldpwidep,
        "        LDA [16]\n"
        "        STA 20\n"));
    ASSERT(!range_has(ldpcnv, ldpwidep, "STA [$02]"));

    ASSERT(range_has(ldpwidep, ldpgsrc, "        LDY #$012C\n"));
    /* CG-04: a store through the local's address is a store to its slot. */
    ASSERT(!range_has(ldpwidep, ldpgsrc, "STA [$02]"));
    ASSERT(!range_has(ldpwidep, ldpgsrc, "TDC"));
    ASSERT(range_has(ldpwidep, ldpgsrc, "LDA [$02]"));
    ASSERT(!range_has(ldpwidep, ldpgsrc, "LDA [16]"));

    ASSERT(range_has(ldpgsrc, ldpoff, "LDA gpk"));
    /* CG-04: a store through the local's address is a store to its slot. */
    ASSERT(!range_has(ldpgsrc, ldpoff, "STA [$02]"));
    ASSERT(!range_has(ldpgsrc, ldpoff, "TDC"));
    ASSERT(range_has(ldpgsrc, ldpoff, "LDA [$02]"));
    ASSERT(!range_has(ldpgsrc, ldpoff, "LDA [18]"));

    ASSERT(range_has(ldpoff, ldpbyte, "ADC #$0002"));
    ASSERT(range_has(ldpoff, ldpbyte, "LDA [$02]"));
    ASSERT(!range_has(ldpoff, ldpbyte, "LDA [16]"));

    ASSERT(range_has(ldpbyte, ldplong,
        "        SEP #$20\n"
        "        LDA [16]\n"
        "        STA 20\n"
        "        REP #$20\n"));
    ASSERT(!range_has(ldpbyte, ldplong, "LDA [$02]"));

    ASSERT(range_has(ldplong, ldpret,
        "        LDA [16]\n"
        "        STA 20\n"
        "        LDY #$0002\n"
        "        LDA [16],Y\n"
        "        STA 22\n"));
    ASSERT(!range_has(ldplong, ldpret, "LDA [$02]"));

    ASSERT(range_has(ldpret, end,
        "        LDA [16]\n"
        "        TAY\n"));
    ASSERT(range_has(ldpret, end, "        TYA\n"));
    ASSERT(!range_has(ldpret, end, "        PLA\n"));
    ASSERT(!range_has(ldpret, end, "        STA 2\n"));

    free(asm_out);
    cg_builder_free(b);
    return 1;
}

/* p->field is LDY #offset / LDA|STA [dp],Y. The pointer stays in
 * its slot, and Y carries into the bank. A global pointer and a
 * variable offset stay the stack add. */
static int test_emit_field_word(void) {
    cg_config_t cfg = CG_CONFIG_DEFAULT;
    cfg.native_peephole = false;
    cfg.opt_level = 0;
    cg_builder_t *b = cg_builder_create(&cfg);
    ASSERT(b != NULL);
    cg_decl_global(b, "gpk", CG_TYPE_POINTER, 4);

    cg_begin_function(b, "getb", 16, 4);
    cg_emit_load_param(b, 0, CG_TYPE_POINTER);
    cg_emit_ldc_word(b, 2);
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);
    cg_emit_load_indirect(b, 0, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    cg_begin_function(b, "setb", 16, 6);
    cg_emit_load_param(b, 0, CG_TYPE_POINTER);
    cg_emit_ldc_word(b, 2);
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);
    cg_emit_load_param(b, 4, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "setk", 16, 4);
    cg_emit_load_param(b, 0, CG_TYPE_POINTER);
    cg_emit_ldc_word(b, 2);
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 7);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "getglob", 16, 0);
    cg_emit_load_global(b, "gpk", CG_TYPE_POINTER);
    cg_emit_ldc_word(b, 2);
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);
    cg_emit_load_indirect(b, 0, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    cg_begin_function(b, "getvar", 16, 4);
    cg_emit_load_param(b, 0, CG_TYPE_POINTER);
    cg_emit_load_local(b, 16, CG_TYPE_WORD);
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);
    cg_emit_load_indirect(b, 0, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    char *asm_out = generate_to_string(b);
    ASSERT(asm_out != NULL);
    char *getb = strstr(asm_out, "Function: getb ---");
    char *setb = strstr(asm_out, "Function: setb ---");
    char *setk = strstr(asm_out, "Function: setk ---");
    char *getglob = strstr(asm_out, "Function: getglob ---");
    char *getvar = strstr(asm_out, "Function: getvar ---");
    char *end = asm_out + strlen(asm_out);
    ASSERT(getb && setb && setk && getglob && getvar);
    ASSERT(getb < setb && setb < setk && setk < getglob && getglob < getvar);

    ASSERT(range_has(getb, setb,
        "        LDY #$0002\n"
        "        LDA [20],Y\n"
        "        TAY\n"));
    ASSERT(!range_has(getb, setb, "ADC #$0002"));
    ASSERT(!range_has(getb, setb, "STA [$02]"));

    ASSERT(range_has(setb, setk,
        "        LDA 24\n"
        "        LDY #$0002\n"
        "        STA [20],Y\n"));
    ASSERT(!range_has(setb, setk, "ADC #$0002"));

    ASSERT(range_has(setk, getglob,
        "        LDA #$0007\n"
        "        LDY #$0002\n"
        "        STA [20],Y\n"));
    ASSERT(!range_has(setk, getglob, "ADC #$0002"));

    ASSERT(range_has(getglob, getvar, "ADC #$0002"));
    ASSERT(range_has(getglob, getvar, "LDA [$02]"));
    ASSERT(!range_has(getglob, getvar, "LDA [16],Y"));

    ASSERT(range_has(getvar, end, "ADC 1,S"));
    ASSERT(!range_has(getvar, end, "LDA [20],Y"));

    free(asm_out);
    cg_builder_free(b);
    return 1;
}

/* A byte field uses the same Y index under SEP. A word field of
 * a local is the frame slot itself: no pointer is built. */
static int test_emit_field_more(void) {
    cg_config_t cfg = CG_CONFIG_DEFAULT;
    cfg.native_peephole = false;
    cfg.opt_level = 0;
    cg_builder_t *b = cg_builder_create(&cfg);
    ASSERT(b != NULL);

    cg_begin_function(b, "getbyte", 16, 4);
    cg_emit_load_param(b, 0, CG_TYPE_POINTER);
    cg_emit_ldc_word(b, 1);
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);
    cg_emit_load_indirect(b, 0, CG_TYPE_BYTE);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    cg_begin_function(b, "setbyte", 16, 6);
    cg_emit_load_param(b, 0, CG_TYPE_POINTER);
    cg_emit_ldc_word(b, 1);
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);
    cg_emit_load_param(b, 4, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_BYTE);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "mem", 20, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_ldc_word(b, 2);
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);
    cg_emit_load_indirect(b, 0, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    cg_begin_function(b, "memset", 20, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_ldc_word(b, 2);
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 7);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    char *asm_out = generate_to_string(b);
    ASSERT(asm_out != NULL);
    char *getbyte = strstr(asm_out, "Function: getbyte ---");
    char *setbyte = strstr(asm_out, "Function: setbyte ---");
    char *mem = strstr(asm_out, "Function: mem ---");
    char *memset = strstr(asm_out, "Function: memset ---");
    char *end = asm_out + strlen(asm_out);
    ASSERT(getbyte && setbyte && mem && memset);
    ASSERT(getbyte < setbyte && setbyte < mem && mem < memset);

    ASSERT(range_has(getbyte, setbyte,
        "        LDY #$0001\n"
        "        SEP #$20\n"
        "        LDA [20],Y\n"
        "        REP #$20\n"
        "        AND #$00FF\n"
        "        TAY\n"));
    ASSERT(!range_has(getbyte, setbyte, "ADC #$0001"));

    ASSERT(range_has(setbyte, mem,
        "        LDA 24\n"
        "        LDY #$0001\n"
        "        SEP #$20\n"
        "        STA [20],Y\n"
        "        REP #$20\n"));
    ASSERT(!range_has(setbyte, mem, "STA [$02]"));

    ASSERT(range_has(mem, memset,
        "        LDA 18\n"
        "        TAY\n"));
    ASSERT(!range_has(mem, memset, "ADC #$0002"));
    ASSERT(!range_has(mem, memset, "LDA [$02]"));

    ASSERT(range_has(memset, end,
        "        LDA #$0007\n"
        "        STA 18\n"));
    ASSERT(!range_has(memset, end, "STA [$02]"));

    free(asm_out);
    cg_builder_free(b);
    return 1;
}

/* A long field is two indexed words. The low word is in Y and
 * the high word is in X for a return. A long field of a local
 * is the two frame slots. */
static int test_emit_field_long(void) {
    cg_config_t cfg = CG_CONFIG_DEFAULT;
    cfg.native_peephole = false;
    cfg.opt_level = 0;
    cg_builder_t *b = cg_builder_create(&cfg);
    ASSERT(b != NULL);

    cg_begin_function(b, "getl", 16, 4);
    cg_emit_load_param(b, 0, CG_TYPE_POINTER);
    cg_emit_ldc_word(b, 4);
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);
    cg_emit_load_indirect(b, 0, CG_TYPE_LONG);
    cg_emit_return(b, CG_TYPE_LONG);
    cg_end_function(b);

    cg_begin_function(b, "setl", 16, 8);
    cg_emit_load_param(b, 0, CG_TYPE_POINTER);
    cg_emit_ldc_word(b, 4);
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);
    cg_emit_load_param(b, 4, CG_TYPE_LONG);
    cg_emit_store_indirect(b, CG_TYPE_LONG);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "setkl", 16, 4);
    cg_emit_load_param(b, 0, CG_TYPE_POINTER);
    cg_emit_ldc_word(b, 4);
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);
    cg_emit_ldc_long(b, 0x12345678);
    cg_emit_store_indirect(b, CG_TYPE_LONG);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "meml", 24, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_ldc_word(b, 4);
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);
    cg_emit_load_indirect(b, 0, CG_TYPE_LONG);
    cg_emit_return(b, CG_TYPE_LONG);
    cg_end_function(b);

    cg_begin_function(b, "memkl", 24, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_ldc_word(b, 4);
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);
    cg_emit_ldc_long(b, 0x12345678);
    cg_emit_store_indirect(b, CG_TYPE_LONG);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    char *asm_out = generate_to_string(b);
    ASSERT(asm_out != NULL);
    char *getl = strstr(asm_out, "Function: getl ---");
    char *setl = strstr(asm_out, "Function: setl ---");
    char *setkl = strstr(asm_out, "Function: setkl ---");
    char *meml = strstr(asm_out, "Function: meml ---");
    char *memkl = strstr(asm_out, "Function: memkl ---");
    char *end = asm_out + strlen(asm_out);
    ASSERT(getl && setl && setkl && meml && memkl);
    ASSERT(getl < setl && setl < setkl && setkl < meml && meml < memkl);

    ASSERT(range_has(getl, setl,
        "        LDY #$0006\n"
        "        LDA [20],Y\n"
        "        TAX\n"
        "        LDY #$0004\n"
        "        LDA [20],Y\n"
        "        TAY\n"));
    ASSERT(!range_has(getl, setl, "ADC #$0004"));
    ASSERT(!range_has(getl, setl, "PLA"));

    ASSERT(range_has(setl, setkl,
        "        LDA 24\n"
        "        LDY #$0004\n"
        "        STA [20],Y\n"
        "        LDA 26\n"
        "        LDY #$0006\n"
        "        STA [20],Y\n"));
    ASSERT(!range_has(setl, setkl, "STA [$02]"));

    ASSERT(range_has(setkl, meml,
        "        LDA #$5678\n"
        "        LDY #$0004\n"
        "        STA [20],Y\n"
        "        LDA #$1234\n"
        "        LDY #$0006\n"
        "        STA [20],Y\n"));

    ASSERT(range_has(meml, memkl,
        "        LDA 22\n"
        "        TAX\n"
        "        LDA 20\n"
        "        TAY\n"));
    ASSERT(!range_has(meml, memkl, "LDA [$02]"));

    ASSERT(range_has(memkl, end,
        "        LDA #$5678\n"
        "        STA 20\n"
        "        LDA #$1234\n"
        "        STA 22\n"));
    ASSERT(!range_has(memkl, end, "STA [$02]"));

    free(asm_out);
    cg_builder_free(b);
    return 1;
}

/* A quad field is four words. A store from a direct quad uses
 * the field index. A copy into another direct pointer uses the
 * field index to load and a zero-based index to store. */
static int test_emit_field_quad(void) {
    cg_config_t cfg = CG_CONFIG_DEFAULT;
    cfg.native_peephole = false;
    cfg.opt_level = 0;
    cg_builder_t *b = cg_builder_create(&cfg);
    ASSERT(b != NULL);

    cg_begin_function(b, "setq", 16, 12);
    cg_emit_load_param(b, 0, CG_TYPE_POINTER);
    cg_emit_ldc_word(b, 2);
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);
    cg_emit_load_param(b, 4, CG_TYPE_LLONG);
    cg_emit_store_indirect(b, CG_TYPE_LLONG);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "getq", 16, 8);
    cg_emit_load_param(b, 4, CG_TYPE_POINTER);
    cg_emit_load_param(b, 0, CG_TYPE_POINTER);
    cg_emit_ldc_word(b, 2);
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);
    cg_emit_load_indirect(b, 0, CG_TYPE_LLONG);
    cg_emit_store_indirect(b, CG_TYPE_LLONG);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "memq", 32, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_ldc_word(b, 2);
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);
    cg_emit_ldc_quad(b, 0x123456789ABCDEF0LL);
    cg_emit_store_indirect(b, CG_TYPE_LLONG);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    char *asm_out = generate_to_string(b);
    ASSERT(asm_out != NULL);
    char *setq = strstr(asm_out, "Function: setq ---");
    char *getq = strstr(asm_out, "Function: getq ---");
    char *memq = strstr(asm_out, "Function: memq ---");
    char *end = asm_out + strlen(asm_out);
    ASSERT(setq && getq && memq);
    ASSERT(setq < getq && getq < memq);

    ASSERT(range_has(setq, getq,
        "        LDA 24\n"
        "        LDY #$0002\n"
        "        STA [20],Y\n"
        "        LDA 26\n"
        "        LDY #$0004\n"
        "        STA [20],Y\n"
        "        LDA 28\n"
        "        LDY #$0006\n"
        "        STA [20],Y\n"
        "        LDA 30\n"
        "        LDY #$0008\n"
        "        STA [20],Y\n"));
    ASSERT(!range_has(setq, getq, "ADC #$0002"));

    ASSERT(range_has(getq, memq,
        "        LDY #$0002\n"
        "        LDA [20],Y\n"
        "        LDY #$0000\n"
        "        STA [24],Y\n"));
    ASSERT(range_has(getq, memq,
        "        LDY #$0008\n"
        "        LDA [20],Y\n"
        "        LDY #$0006\n"
        "        STA [24],Y\n"));
    ASSERT(!range_has(getq, memq, "STA [$02]"));

    ASSERT(range_has(memq, end,
        "        LDA #$DEF0\n"
        "        STA 18\n"
        "        LDA #$9ABC\n"
        "        STA 20\n"
        "        LDA #$5678\n"
        "        STA 22\n"
        "        LDA #$1234\n"
        "        STA 24\n"));
    ASSERT(!range_has(memq, end, "STA [$02]"));

    free(asm_out);
    cg_builder_free(b);
    return 1;
}

/* An int stored into a quad field is sign-extended in place.
 * A constant needs no test: the high words are 0 or $FFFF. */
static int test_emit_field_widen(void) {
    cg_config_t cfg = CG_CONFIG_DEFAULT;
    cfg.native_peephole = false;
    cfg.opt_level = 0;
    cg_builder_t *b = cg_builder_create(&cfg);
    ASSERT(b != NULL);

    cg_begin_function(b, "memneg", 24, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_ldc_word(b, 2);
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);
    cg_emit_ldc_word(b, -2);
    cg_emit_convert(b, CG_TYPE_WORD, CG_TYPE_LLONG);
    cg_emit_store_indirect(b, CG_TYPE_LLONG);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "mempos", 24, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_ldc_word(b, 2);
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 2);
    cg_emit_convert(b, CG_TYPE_WORD, CG_TYPE_LLONG);
    cg_emit_store_indirect(b, CG_TYPE_LLONG);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "setn", 16, 6);
    cg_emit_load_param(b, 0, CG_TYPE_POINTER);
    cg_emit_ldc_word(b, 2);
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);
    cg_emit_load_param(b, 4, CG_TYPE_WORD);
    cg_emit_convert(b, CG_TYPE_WORD, CG_TYPE_LLONG);
    cg_emit_store_indirect(b, CG_TYPE_LLONG);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "setu", 16, 6);
    cg_emit_load_param(b, 0, CG_TYPE_POINTER);
    cg_emit_ldc_word(b, 2);
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);
    cg_emit_ldc_word(b, -32768);
    cg_emit_convert(b, CG_TYPE_UWORD, CG_TYPE_ULLONG);
    cg_emit_store_indirect(b, CG_TYPE_LLONG);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    char *asm_out = generate_to_string(b);
    ASSERT(asm_out != NULL);
    char *memneg = strstr(asm_out, "Function: memneg ---");
    char *mempos = strstr(asm_out, "Function: mempos ---");
    char *setn = strstr(asm_out, "Function: setn ---");
    char *setu = strstr(asm_out, "Function: setu ---");
    char *end = asm_out + strlen(asm_out);
    ASSERT(memneg && mempos && setn && setu);
    ASSERT(memneg < mempos && mempos < setn && setn < setu);

    ASSERT(range_has(memneg, mempos,
        "        LDA #$FFFE\n"
        "        STA 18\n"
        "        LDA #$FFFF\n"
        "        STA 20\n"
        "        STA 22\n"
        "        STA 24\n"));
    ASSERT(!range_has(memneg, mempos, "CPX #$8000"));
    ASSERT(!range_has(memneg, mempos, "PHA"));

    ASSERT(range_has(mempos, setn,
        "        LDA #$0002\n"
        "        STA 18\n"
        "        LDA #$0000\n"
        "        STA 20\n"));
    ASSERT(!range_has(mempos, setn, "CPX #$8000"));

    ASSERT(range_has(setn, setu,
        "        LDA 24\n"
        "        LDY #$0002\n"
        "        STA [20],Y\n"));
    ASSERT(range_has(setn, setu, "        CPX #$8000\n"));
    ASSERT(range_has(setn, setu, "        LDY #$0008\n"));
    ASSERT(range_has(setn, setu, "        STA [20],Y\n"));
    ASSERT(!range_has(setn, setu, "PHA"));

    ASSERT(range_has(setu, end,
        "        LDA #$8000\n"
        "        LDY #$0002\n"
        "        STA [20],Y\n"
        "        LDA #$0000\n"
        "        LDY #$0004\n"
        "        STA [20],Y\n"));
    ASSERT(!range_has(setu, end, "CPX #$8000"));

    free(asm_out);
    cg_builder_free(b);
    return 1;
}

/* A byte loaded through a direct-page pointer and stored to a
 * direct byte is SEP, LDA [dp], STA, REP. The pointer's bank
 * stays in its slot. A pointer past the page and a global
 * pointer stay the copy through $02. */
static int test_emit_ptr_bload(void) {
    cg_config_t cfg = CG_CONFIG_DEFAULT;
    cfg.native_peephole = false;
    cfg.opt_level = 0;
    cg_builder_t *b = cg_builder_create(&cfg);
    ASSERT(b != NULL);
    cg_decl_global(b, "gb", CG_TYPE_UBYTE, 1);
    cg_decl_global(b, "gbf", CG_TYPE_UBYTE, 1);
    cg_decl_global(b, "gpb", CG_TYPE_POINTER, 4);

    cg_begin_function(b, "lbp", 0, 0);
    cg_emit_addr_local(b, 20);
    cg_emit_load_local(b, 16, CG_TYPE_POINTER);
    cg_emit_load_indirect(b, 0, CG_TYPE_BYTE);
    cg_emit_store_indirect(b, CG_TYPE_BYTE);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "lbpparm", 16, 4);
    cg_emit_addr_local(b, 16);
    cg_emit_load_param(b, 0, CG_TYPE_POINTER);
    cg_emit_load_indirect(b, 0, CG_TYPE_BYTE);
    cg_emit_store_indirect(b, CG_TYPE_BYTE);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "lbpglob", 0, 0);
    cg_emit_addr_global(b, "gb");
    cg_emit_load_local(b, 16, CG_TYPE_POINTER);
    cg_emit_load_indirect(b, 0, CG_TYPE_BYTE);
    cg_emit_store_indirect(b, CG_TYPE_BYTE);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "lbpfar", 0, 0);
    cg_emit_addr_global_far(b, "gbf");
    cg_emit_load_local(b, 16, CG_TYPE_POINTER);
    cg_emit_load_indirect(b, 0, CG_TYPE_BYTE);
    cg_emit_store_indirect(b, CG_TYPE_BYTE);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "lbpwide", 0, 0);
    cg_emit_addr_local(b, 300);
    cg_emit_load_local(b, 16, CG_TYPE_POINTER);
    cg_emit_load_indirect(b, 0, CG_TYPE_BYTE);
    cg_emit_store_indirect(b, CG_TYPE_BYTE);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "lbpwidep", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 300, CG_TYPE_POINTER);
    cg_emit_load_indirect(b, 0, CG_TYPE_BYTE);
    cg_emit_store_indirect(b, CG_TYPE_BYTE);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "lbpgsrc", 0, 0);
    cg_emit_addr_local(b, 18);
    cg_emit_load_global(b, "gpb", CG_TYPE_POINTER);
    cg_emit_load_indirect(b, 0, CG_TYPE_BYTE);
    cg_emit_store_indirect(b, CG_TYPE_BYTE);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    char *asm_out = generate_to_string(b);
    ASSERT(asm_out != NULL);
    char *lbp = strstr(asm_out, "Function: lbp ---");
    char *lbpparm = strstr(asm_out, "Function: lbpparm ---");
    char *lbpglob = strstr(asm_out, "Function: lbpglob ---");
    char *lbpfar = strstr(asm_out, "Function: lbpfar ---");
    char *lbpwide = strstr(asm_out, "Function: lbpwide ---");
    char *lbpwidep = strstr(asm_out, "Function: lbpwidep ---");
    char *lbpgsrc = strstr(asm_out, "Function: lbpgsrc ---");
    char *end = asm_out + strlen(asm_out);
    ASSERT(lbp && lbpparm && lbpglob && lbpfar && lbpwide && lbpwidep && lbpgsrc);
    ASSERT(lbp < lbpparm && lbpparm < lbpglob && lbpglob < lbpfar &&
           lbpfar < lbpwide && lbpwide < lbpwidep && lbpwidep < lbpgsrc);

    ASSERT(range_has(lbp, lbpparm,
        "        SEP #$20\n"
        "        LDA [16]\n"
        "        STA 20\n"
        "        REP #$20\n"));
    ASSERT(!range_has(lbp, lbpparm, "LDA [$02]"));

    ASSERT(range_has(lbpparm, lbpglob,
        "        SEP #$20\n"
        "        LDA [20]\n"
        "        STA 16\n"
        "        REP #$20\n"));
    ASSERT(!range_has(lbpparm, lbpglob, "LDA [$02]"));

    ASSERT(range_has(lbpglob, lbpfar,
        "        SEP #$20\n"
        "        LDA [16]\n"
        "        STA gb\n"
        "        REP #$20\n"));
    ASSERT(!range_has(lbpglob, lbpfar, "LDA [$02]"));

    ASSERT(range_has(lbpfar, lbpwide,
        "        SEP #$20\n"
        "        LDA [16]\n"
        "        STA >gbf\n"
        "        REP #$20\n"));
    ASSERT(!range_has(lbpfar, lbpwide, "LDA [$02]"));

    ASSERT(range_has(lbpwide, lbpwidep,
        "        SEP #$20\n"
        "        LDA [16]\n"
        "        LDY #$012C\n"
        "        STA [$0C],Y\n"
        "        REP #$20\n"));
    ASSERT(!range_has(lbpwide, lbpwidep, "LDA [$02]"));

    ASSERT(range_has(lbpwidep, lbpgsrc, "        LDY #$012C\n"));
    ASSERT(range_has(lbpwidep, lbpgsrc, "LDA [$02]"));
    ASSERT(!range_has(lbpwidep, lbpgsrc, "LDA [16]"));

    ASSERT(range_has(lbpgsrc, end, "LDA gpb"));
    ASSERT(range_has(lbpgsrc, end, "LDA [$02]"));
    ASSERT(!range_has(lbpgsrc, end, "LDA [18]"));

    free(asm_out);
    cg_builder_free(b);
    return 1;
}

/* A word returned through a direct-page pointer is LDA [dp] / TAY.
 * The epilogue still moves Y back to A. A pointer past the page,
 * a global pointer, a non-zero offset, a byte, and a convert
 * between the load and the return stay the copy through $02. */
static int test_emit_ptr_wret(void) {
    cg_config_t cfg = CG_CONFIG_DEFAULT;
    cfg.native_peephole = false;
    cfg.opt_level = 0;
    cg_builder_t *b = cg_builder_create(&cfg);
    ASSERT(b != NULL);
    cg_decl_global(b, "gpk", CG_TYPE_POINTER, 4);

    cg_begin_function(b, "lrp", 0, 0);
    cg_emit_load_local(b, 16, CG_TYPE_POINTER);
    cg_emit_load_indirect(b, 0, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    cg_begin_function(b, "lrpparm", 0, 4);
    cg_emit_load_param(b, 0, CG_TYPE_POINTER);
    cg_emit_load_indirect(b, 0, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    cg_begin_function(b, "lrpwidep", 0, 0);
    cg_emit_load_local(b, 300, CG_TYPE_POINTER);
    cg_emit_load_indirect(b, 0, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    cg_begin_function(b, "lrpglob", 0, 0);
    cg_emit_load_global(b, "gpk", CG_TYPE_POINTER);
    cg_emit_load_indirect(b, 0, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    cg_begin_function(b, "lrpoff", 0, 0);
    cg_emit_load_local(b, 16, CG_TYPE_POINTER);
    cg_emit_load_indirect(b, 2, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    cg_begin_function(b, "lrpbyte", 0, 0);
    cg_emit_load_local(b, 16, CG_TYPE_POINTER);
    cg_emit_load_indirect(b, 0, CG_TYPE_BYTE);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    cg_begin_function(b, "lrpcnv", 0, 0);
    cg_emit_load_local(b, 16, CG_TYPE_POINTER);
    cg_emit_load_indirect(b, 0, CG_TYPE_WORD);
    cg_emit_convert(b, CG_TYPE_WORD, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    cg_begin_function(b, "lrplong", 0, 0);
    cg_emit_load_local(b, 16, CG_TYPE_POINTER);
    cg_emit_load_indirect(b, 0, CG_TYPE_LONG);
    cg_emit_return(b, CG_TYPE_LONG);
    cg_end_function(b);

    char *asm_out = generate_to_string(b);
    ASSERT(asm_out != NULL);
    char *lrp = strstr(asm_out, "Function: lrp ---");
    char *lrpparm = strstr(asm_out, "Function: lrpparm ---");
    char *lrpwidep = strstr(asm_out, "Function: lrpwidep ---");
    char *lrpglob = strstr(asm_out, "Function: lrpglob ---");
    char *lrpoff = strstr(asm_out, "Function: lrpoff ---");
    char *lrpbyte = strstr(asm_out, "Function: lrpbyte ---");
    char *lrpcnv = strstr(asm_out, "Function: lrpcnv ---");
    char *lrplong = strstr(asm_out, "Function: lrplong ---");
    char *end = asm_out + strlen(asm_out);
    ASSERT(lrp && lrpparm && lrpwidep && lrpglob && lrpoff && lrpbyte && lrpcnv &&
           lrplong);
    ASSERT(lrp < lrpparm && lrpparm < lrpwidep && lrpwidep < lrpglob &&
           lrpglob < lrpoff && lrpoff < lrpbyte && lrpbyte < lrpcnv &&
           lrpcnv < lrplong);

    ASSERT(range_has(lrp, lrpparm,
        "        LDA [16]\n"
        "        TAY\n"));
    ASSERT(range_has(lrp, lrpparm, "        TYA\n"));
    ASSERT(!range_has(lrp, lrpparm, "        PLA\n"));
    ASSERT(!range_has(lrp, lrpparm, "        STA 2\n"));

    ASSERT(range_has(lrpparm, lrpwidep,
        "        LDA [4]\n"
        "        TAY\n"));
    ASSERT(range_has(lrpparm, lrpwidep, "        TYA\n"));
    ASSERT(!range_has(lrpparm, lrpwidep, "        PLA\n"));
    ASSERT(!range_has(lrpparm, lrpwidep, "        STA 2\n"));

    ASSERT(range_has(lrpwidep, lrpglob, "        LDY #$012C\n"));
    ASSERT(range_has(lrpwidep, lrpglob, "LDA [$02]"));
    ASSERT(range_has(lrpwidep, lrpglob, "        PLA\n"));
    ASSERT(!range_has(lrpwidep, lrpglob, "LDA [16]"));

    ASSERT(range_has(lrpglob, lrpoff,
        "        LDA gpk\n"
        "        STA 2\n"
        "        LDA gpk+2\n"
        "        STA 4\n"
        "        LDA [$02]\n"
        "        TAY\n"));
    ASSERT(!range_has(lrpglob, lrpoff, "        PLA\n"));
    ASSERT(!range_has(lrpglob, lrpoff, "LDA [16]"));

    ASSERT(range_has(lrpoff, lrpbyte, "ADC #$0002"));
    ASSERT(range_has(lrpoff, lrpbyte, "LDA [$02]"));
    ASSERT(!range_has(lrpoff, lrpbyte, "LDA [16]"));

    ASSERT(range_has(lrpbyte, lrpcnv,
        "        SEP #$20\n"
        "        LDA [16]\n"
        "        REP #$20\n"
        "        AND #$00FF\n"
        "        TAY\n"));
    ASSERT(!range_has(lrpbyte, lrpcnv, "LDA [$02]"));
    ASSERT(!range_has(lrpbyte, lrpcnv, "        PLA\n"));

    ASSERT(range_has(lrpcnv, lrplong, "        STA 2\n"));
    ASSERT(range_has(lrpcnv, lrplong, "LDA [$02]"));
    ASSERT(range_has(lrpcnv, lrplong, "        PLA\n"));
    ASSERT(!range_has(lrpcnv, lrplong, "LDA [16]"));

    ASSERT(range_has(lrplong, end,
        "        LDY #$0002\n"
        "        LDA [16],Y\n"
        "        TAX\n"
        "        LDA [16]\n"
        "        TAY\n"));
    ASSERT(range_has(lrplong, end, "        TYA\n"));
    ASSERT(!range_has(lrplong, end, "        PLA\n"));
    ASSERT(!range_has(lrplong, end, "LDA [$02]"));

    free(asm_out);
    cg_builder_free(b);
    return 1;
}

/* gp[i] parks the global, then indexes it. A negative constant
 * is added into the scratch so the bank is correct. */
static int test_emit_global_index(void) {
    cg_config_t cfg = CG_CONFIG_DEFAULT;
    cfg.native_peephole = false;
    cfg.opt_level = 0;
    cg_builder_t *b = cg_builder_create(&cfg);
    ASSERT(b != NULL);
    cg_decl_global(b, "gp", CG_TYPE_POINTER, 4);

    cg_begin_function(b, "get2", 16, 0);
    cg_emit_load_global(b, "gp", CG_TYPE_POINTER);
    cg_emit_ldc_word(b, 2);
    cg_emit_convert(b, CG_TYPE_WORD, CG_TYPE_LONG);
    cg_emit_ptr_offset(b, 2, false);
    cg_emit_load_indirect(b, 0, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    cg_begin_function(b, "getneg", 16, 0);
    cg_emit_load_global(b, "gp", CG_TYPE_POINTER);
    cg_emit_ldc_word(b, -1);
    cg_emit_convert(b, CG_TYPE_WORD, CG_TYPE_LONG);
    cg_emit_ptr_offset(b, 2, false);
    cg_emit_load_indirect(b, 0, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    cg_begin_function(b, "set2", 16, 2);
    cg_emit_load_global(b, "gp", CG_TYPE_POINTER);
    cg_emit_ldc_word(b, 2);
    cg_emit_convert(b, CG_TYPE_WORD, CG_TYPE_LONG);
    cg_emit_ptr_offset(b, 2, false);
    cg_emit_load_param(b, 0, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    char *asm_out = generate_to_string(b);
    ASSERT(asm_out != NULL);
    char *get2 = strstr(asm_out, "Function: get2 ---");
    char *getneg = strstr(asm_out, "Function: getneg ---");
    char *set2 = strstr(asm_out, "Function: set2 ---");
    char *end = asm_out + strlen(asm_out);
    ASSERT(get2 && getneg && set2);
    ASSERT(get2 < getneg && getneg < set2);

    ASSERT(range_has(get2, getneg,
        "        LDA gp\n"
        "        STA 2\n"
        "        LDA gp+2\n"
        "        STA 4\n"
        "        LDY #$0004\n"
        "        LDA [$02],Y\n"
        "        TAY\n"));
    ASSERT(!range_has(get2, getneg, "STA 1,S"));

    ASSERT(range_has(getneg, set2, "        LDA #$FFFE\n"));
    ASSERT(range_has(getneg, set2, "        LDA #$FFFF\n"));
    ASSERT(range_has(getneg, set2, "        ADC 4\n"));
    ASSERT(range_has(getneg, set2, "        LDA [$02]\n"));
    ASSERT(!range_has(getneg, set2, "STA 1,S"));

    ASSERT(range_has(set2, end,
        "        LDA 20\n"
        "        LDY #$0004\n"
        "        STA [$02],Y\n"));
    ASSERT(!range_has(set2, end, "STA 1,S"));

    free(asm_out);
    cg_builder_free(b);
    return 1;
}

/* *gp parks the global in the $02 scratch, then uses that. */
static int test_emit_global_ptr(void) {
    cg_config_t cfg = CG_CONFIG_DEFAULT;
    cfg.native_peephole = false;
    cfg.opt_level = 0;
    cg_builder_t *b = cg_builder_create(&cfg);
    ASSERT(b != NULL);
    cg_decl_global(b, "gp", CG_TYPE_POINTER, 4);
    cg_decl_global(b, "gpf", CG_TYPE_POINTER, 4);

    cg_begin_function(b, "getw", 16, 0);
    cg_emit_load_global(b, "gp", CG_TYPE_POINTER);
    cg_emit_load_indirect(b, 0, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    cg_begin_function(b, "getfar", 16, 0);
    cg_emit_load_global_far(b, "gpf", CG_TYPE_POINTER);
    cg_emit_load_indirect(b, 0, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    cg_begin_function(b, "setk", 16, 0);
    cg_emit_load_global(b, "gp", CG_TYPE_POINTER);
    cg_emit_ldc_word(b, 7);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    char *asm_out = generate_to_string(b);
    ASSERT(asm_out != NULL);
    char *getw = strstr(asm_out, "Function: getw ---");
    char *getfar = strstr(asm_out, "Function: getfar ---");
    char *setk = strstr(asm_out, "Function: setk ---");
    char *end = asm_out + strlen(asm_out);
    ASSERT(getw && getfar && setk);
    ASSERT(getw < getfar && getfar < setk);

    ASSERT(range_has(getw, getfar,
        "        LDA gp\n"
        "        STA 2\n"
        "        LDA gp+2\n"
        "        STA 4\n"
        "        LDA [$02]\n"
        "        TAY\n"));
    ASSERT(!range_has(getw, getfar, "        PHA\n"));

    ASSERT(range_has(getfar, setk,
        "        LDA >gpf\n"
        "        STA 2\n"
        "        LDA >gpf+2\n"
        "        STA 4\n"));

    ASSERT(range_has(setk, end,
        "        LDA #$0007\n"
        "        STA [$02]\n"));
    ASSERT(!range_has(setk, end, "        PHA\n"));

    free(asm_out);
    cg_builder_free(b);
    return 1;
}

/* A pointer past direct-page 253 is loaded through the frame
 * self-pointer and dereferenced from the $02 scratch. */
static int test_emit_wide_ptr(void) {
    cg_config_t cfg = CG_CONFIG_DEFAULT;
    cfg.native_peephole = false;
    cfg.opt_level = 0;
    cg_builder_t *b = cg_builder_create(&cfg);
    ASSERT(b != NULL);

    cg_begin_function(b, "retw", 320, 0);
    cg_emit_load_local(b, 300, CG_TYPE_POINTER);
    cg_emit_load_indirect(b, 0, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    cg_begin_function(b, "setk", 320, 0);
    cg_emit_load_local(b, 300, CG_TYPE_POINTER);
    cg_emit_ldc_word(b, 7);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "noself", 16, 0);
    cg_emit_load_local(b, 300, CG_TYPE_POINTER);
    cg_emit_load_indirect(b, 0, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    char *asm_out = generate_to_string(b);
    ASSERT(asm_out != NULL);
    char *retw = strstr(asm_out, "Function: retw ---");
    char *setk = strstr(asm_out, "Function: setk ---");
    char *noself = strstr(asm_out, "Function: noself ---");
    char *end = asm_out + strlen(asm_out);
    ASSERT(retw && setk && noself);
    ASSERT(retw < setk && setk < noself);

    ASSERT(range_has(retw, setk,
        "        LDY #$012C\n"
        "        LDA [$0C],Y\n"
        "        STA 2\n"
        "        LDY #$012E\n"
        "        LDA [$0C],Y\n"
        "        STA 4\n"
        "        LDA [$02]\n"
        "        TAY\n"));
    ASSERT(!range_has(retw, setk, "        PLA\n"));

    ASSERT(range_has(setk, noself,
        "        LDA #$0007\n"
        "        STA [$02]\n"));
    ASSERT(!range_has(setk, noself, "STA 1,S"));

    ASSERT(range_has(noself, end, "        PLA\n"));

    free(asm_out);
    cg_builder_free(b);
    return 1;
}

/* A stored single assigned to a stored double calls ~S2X then
 * ~X2D and stores the double from the cell. The reverse calls
 * ~D2X then ~X2S. A same-type copy does not call a converter.
 * A cell in $02 stays the stack store. */
static int test_emit_float_s2d(void) {
    cg_config_t cfg = CG_CONFIG_DEFAULT;
    cfg.native_peephole = false;
    cfg.opt_level = 0;
    cg_builder_t *b = cg_builder_create(&cfg);
    ASSERT(b != NULL);
    cg_decl_global(b, "gs", CG_TYPE_REAL, 4);
    cg_decl_global(b, "gd", CG_TYPE_DOUBLE, 8);

    cg_begin_function(b, "s2d", 0, 0);
    cg_emit_addr_local(b, 20);
    cg_emit_load_local(b, 16, CG_TYPE_REAL);
    cg_emit_convert(b, CG_TYPE_REAL, CG_TYPE_EXTENDED);
    cg_emit_convert(b, CG_TYPE_EXTENDED, CG_TYPE_DOUBLE);
    cg_emit_store_indirect(b, CG_TYPE_DOUBLE);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "d2s", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 20, CG_TYPE_DOUBLE);
    cg_emit_convert(b, CG_TYPE_DOUBLE, CG_TYPE_EXTENDED);
    cg_emit_convert(b, CG_TYPE_EXTENDED, CG_TYPE_REAL);
    cg_emit_store_indirect(b, CG_TYPE_REAL);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "over", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_addr_local(b, 16);
    cg_emit_load_indirect(b, 0, CG_TYPE_REAL);
    cg_emit_convert(b, CG_TYPE_REAL, CG_TYPE_EXTENDED);
    cg_emit_convert(b, CG_TYPE_EXTENDED, CG_TYPE_DOUBLE);
    cg_emit_store_indirect(b, CG_TYPE_DOUBLE);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "fld", 16, 8);
    cg_emit_load_param(b, 4, CG_TYPE_POINTER);
    cg_emit_ldc_word(b, 2);
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);
    cg_emit_load_param(b, 0, CG_TYPE_POINTER);
    cg_emit_ldc_word(b, 2);
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);
    cg_emit_load_indirect(b, 0, CG_TYPE_REAL);
    cg_emit_convert(b, CG_TYPE_REAL, CG_TYPE_EXTENDED);
    cg_emit_convert(b, CG_TYPE_EXTENDED, CG_TYPE_DOUBLE);
    cg_emit_store_indirect(b, CG_TYPE_DOUBLE);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "glob", 0, 0);
    cg_emit_addr_global(b, "gd");
    cg_emit_load_global(b, "gs", CG_TYPE_REAL);
    cg_emit_convert(b, CG_TYPE_REAL, CG_TYPE_EXTENDED);
    cg_emit_convert(b, CG_TYPE_EXTENDED, CG_TYPE_DOUBLE);
    cg_emit_store_indirect(b, CG_TYPE_DOUBLE);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "same", 16, 8);
    cg_emit_load_param(b, 0, CG_TYPE_POINTER);
    cg_emit_ldc_word(b, 2);
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);
    cg_emit_load_param(b, 4, CG_TYPE_POINTER);
    cg_emit_ldc_word(b, 2);
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);
    cg_emit_load_indirect(b, 0, CG_TYPE_REAL);
    cg_emit_convert(b, CG_TYPE_REAL, CG_TYPE_EXTENDED);
    cg_emit_convert(b, CG_TYPE_EXTENDED, CG_TYPE_REAL);
    cg_emit_store_indirect(b, CG_TYPE_REAL);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "xnarrow", 16, 4);
    cg_emit_load_param(b, 0, CG_TYPE_POINTER);
    cg_emit_ldc_word(b, 2);
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);
    cg_emit_load_local(b, 16, CG_TYPE_EXTENDED);
    cg_emit_convert(b, CG_TYPE_EXTENDED, CG_TYPE_REAL);
    cg_emit_store_indirect(b, CG_TYPE_REAL);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "scratch", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 2, CG_TYPE_REAL);
    cg_emit_convert(b, CG_TYPE_REAL, CG_TYPE_EXTENDED);
    cg_emit_convert(b, CG_TYPE_EXTENDED, CG_TYPE_DOUBLE);
    cg_emit_store_indirect(b, CG_TYPE_DOUBLE);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    char *asm_out = generate_to_string(b);
    ASSERT(asm_out != NULL);
    char *s2d = strstr(asm_out, "Function: s2d ---");
    char *d2s = strstr(asm_out, "Function: d2s ---");
    char *over = strstr(asm_out, "Function: over ---");
    char *fld = strstr(asm_out, "Function: fld ---");
    char *glob = strstr(asm_out, "Function: glob ---");
    char *same = strstr(asm_out, "Function: same ---");
    char *xnarrow = strstr(asm_out, "Function: xnarrow ---");
    char *scratch = strstr(asm_out, "Function: scratch ---");
    char *end = asm_out + strlen(asm_out);
    ASSERT(s2d && d2s && over && fld && glob && same && xnarrow && scratch);
    ASSERT(s2d < d2s && d2s < over && over < fld && fld < glob &&
           glob < same && same < xnarrow && xnarrow < scratch);

    ASSERT(range_has(s2d, d2s,
        "        LDA 18\n"
        "        PHA\n"
        "        LDA 16\n"
        "        PHA\n"));
    ASSERT(range_has(s2d, d2s, "JSL ~S2X"));
    ASSERT(range_has(s2d, d2s, "JSL ~X2D"));
    ASSERT(range_has(s2d, d2s,
        "        PLA\n"
        "        STA 20\n"
        "        PLA\n"
        "        STA 22\n"
        "        PLA\n"
        "        STA 24\n"
        "        PLA\n"
        "        STA 26\n"));
    ASSERT(!range_has(s2d, d2s, "STA 1,S"));
    ASSERT(!range_has(s2d, d2s, "STA [$02]"));

    ASSERT(range_has(d2s, over,
        "        LDA 26\n"
        "        PHA\n"
        "        LDA 24\n"
        "        PHA\n"
        "        LDA 22\n"
        "        PHA\n"
        "        LDA 20\n"
        "        PHA\n"));
    ASSERT(range_has(d2s, over, "JSL ~D2X"));
    ASSERT(range_has(d2s, over, "JSL ~X2S"));
    ASSERT(range_has(d2s, over,
        "        PLA\n"
        "        STA 16\n"
        "        PLA\n"
        "        STA 18\n"));
    ASSERT(!range_has(d2s, over, "STA [$02]"));

    ASSERT(range_has(over, fld,
        "        LDA 18\n"
        "        PHA\n"
        "        LDA 16\n"
        "        PHA\n"));
    ASSERT(range_has(over, fld, "JSL ~S2X"));
    ASSERT(range_has(over, fld, "JSL ~X2D"));
    ASSERT(range_has(over, fld,
        "        PLA\n"
        "        STA 16\n"));
    ASSERT(!range_has(over, fld, "STA [$02]"));

    ASSERT(range_has(fld, glob, "JSL ~S2X"));
    ASSERT(range_has(fld, glob, "JSL ~X2D"));
    ASSERT(range_has(fld, glob, "LDA [20],Y"));
    ASSERT(range_has(fld, glob, "STA [24],Y"));
    ASSERT(!range_has(fld, glob, "STA [$02]"));

    ASSERT(range_has(glob, same,
        "        LDA gs+2\n"
        "        PHA\n"
        "        LDA gs\n"
        "        PHA\n"));
    ASSERT(range_has(glob, same, "JSL ~S2X"));
    ASSERT(range_has(glob, same, "JSL ~X2D"));
    ASSERT(range_has(glob, same,
        "        PLA\n"
        "        STA gd\n"));
    ASSERT(!range_has(glob, same, "STA [$02]"));

    ASSERT(!range_has(same, xnarrow, "JSL ~S2X"));
    ASSERT(!range_has(same, xnarrow, "JSL ~X2S"));
    ASSERT(!range_has(same, xnarrow, "JSL ~D2X"));
    ASSERT(!range_has(same, xnarrow, "JSL ~X2D"));

    ASSERT(range_has(xnarrow, scratch, "JSL ~X2S"));
    ASSERT(!range_has(xnarrow, scratch, "JSL ~S2X"));
    ASSERT(!range_has(xnarrow, scratch, "STA [$02]"));

    ASSERT(range_has(scratch, end, "STA [$02]"));

    free(asm_out);
    cg_builder_free(b);
    return 1;
}

/* A float or double field written from an extended value keeps
 * the narrowing call and stores the result at the field. */
static int test_emit_float_narrow(void) {
    cg_config_t cfg = CG_CONFIG_DEFAULT;
    cfg.native_peephole = false;
    cfg.opt_level = 0;
    cg_builder_t *b = cg_builder_create(&cfg);
    ASSERT(b != NULL);

    cg_begin_function(b, "setf", 16, 14);
    cg_emit_load_param(b, 0, CG_TYPE_POINTER);
    cg_emit_ldc_word(b, 2);
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);
    cg_emit_load_param(b, 4, CG_TYPE_EXTENDED);
    cg_emit_convert(b, CG_TYPE_EXTENDED, CG_TYPE_REAL);
    cg_emit_store_indirect(b, CG_TYPE_REAL);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "setc", 22, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_ldc_word(b, 2);
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);
    cg_emit_ldc_real(b, 1.0);
    cg_emit_convert(b, CG_TYPE_EXTENDED, CG_TYPE_REAL);
    cg_emit_store_indirect(b, CG_TYPE_REAL);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    char *asm_out = generate_to_string(b);
    ASSERT(asm_out != NULL);
    char *setf = strstr(asm_out, "Function: setf ---");
    char *setc = strstr(asm_out, "Function: setc ---");
    char *end = asm_out + strlen(asm_out);
    ASSERT(setf && setc && setf < setc);

    ASSERT(range_has(setf, setc, "JSL ~X2S"));
    ASSERT(range_has(setf, setc,
        "        LDY #$0002\n"
        "        STA [20],Y\n"));
    ASSERT(range_has(setf, setc,
        "        LDY #$0004\n"
        "        STA [20],Y\n"));
    ASSERT(!range_has(setf, setc, "STA 1,S"));

    ASSERT(range_has(setc, end, "JSL ~X2S"));
    ASSERT(range_has(setc, end, "        STA 18\n"));
    ASSERT(range_has(setc, end, "        STA 20\n"));
    ASSERT(!range_has(setc, end, "STA [$02]"));

    free(asm_out);
    cg_builder_free(b);
    return 1;
}

/* Same-type float and double field assignment copies the stored
 * words. It does not widen to extended and narrow back. */
static int test_emit_float_copy(void) {
    cg_config_t cfg = CG_CONFIG_DEFAULT;
    cfg.native_peephole = false;
    cfg.opt_level = 0;
    cg_builder_t *b = cg_builder_create(&cfg);
    ASSERT(b != NULL);

    cg_begin_function(b, "copyf", 16, 8);
    cg_emit_load_param(b, 0, CG_TYPE_POINTER);
    cg_emit_ldc_word(b, 2);
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);
    cg_emit_load_param(b, 4, CG_TYPE_POINTER);
    cg_emit_ldc_word(b, 2);
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);
    cg_emit_load_indirect(b, 0, CG_TYPE_REAL);
    cg_emit_convert(b, CG_TYPE_REAL, CG_TYPE_EXTENDED);
    cg_emit_convert(b, CG_TYPE_EXTENDED, CG_TYPE_REAL);
    cg_emit_store_indirect(b, CG_TYPE_REAL);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "copyd", 16, 8);
    cg_emit_addr_local(b, 16);
    cg_emit_ldc_word(b, 2);
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);
    cg_emit_addr_local(b, 24);
    cg_emit_ldc_word(b, 2);
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);
    cg_emit_load_indirect(b, 0, CG_TYPE_DOUBLE);
    cg_emit_convert(b, CG_TYPE_DOUBLE, CG_TYPE_EXTENDED);
    cg_emit_convert(b, CG_TYPE_EXTENDED, CG_TYPE_DOUBLE);
    cg_emit_store_indirect(b, CG_TYPE_DOUBLE);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    char *asm_out = generate_to_string(b);
    ASSERT(asm_out != NULL);
    char *copyf = strstr(asm_out, "Function: copyf ---");
    char *copyd = strstr(asm_out, "Function: copyd ---");
    char *end = asm_out + strlen(asm_out);
    ASSERT(copyf && copyd && copyf < copyd);

    ASSERT(range_has(copyf, copyd,
        "        LDY #$0002\n"
        "        LDA [24],Y\n"
        "        LDY #$0002\n"
        "        STA [20],Y\n"));
    ASSERT(range_has(copyf, copyd,
        "        LDY #$0004\n"
        "        LDA [24],Y\n"
        "        LDY #$0004\n"
        "        STA [20],Y\n"));
    ASSERT(!range_has(copyf, copyd, "JSL ~S2X"));
    ASSERT(!range_has(copyf, copyd, "JSL ~X2S"));

    ASSERT(range_has(copyd, end,
        "        LDA 32\n"
        "        STA 24\n"));
    ASSERT(range_has(copyd, end,
        "        LDA 26\n"
        "        STA 18\n"));
    ASSERT(!range_has(copyd, end, "JSL ~D2X"));
    ASSERT(!range_has(copyd, end, "JSL ~X2D"));

    free(asm_out);
    cg_builder_free(b);
    return 1;
}

/* Ledger CG-12.  ~ITOF/~LTOF produce, and ~FTOI/~FTOL take, the extended
 * compute format.  An integer converted to a REAL or DOUBLE storage type is
 * narrowed after it; a REAL or DOUBLE value converted to an integer is
 * widened before it.  An EXTENDED one is neither. */
static int test_emit_int_float_storage(void) {
    static const struct {
        const char *fn; cg_type_t from, to; const char *first, *second;
    } cases[] = {
        { "w2d", CG_TYPE_WORD,     CG_TYPE_DOUBLE, "JSL ~ITOF", "JSL ~X2D" },
        { "w2r", CG_TYPE_WORD,     CG_TYPE_REAL,   "JSL ~ITOF", "JSL ~X2S" },
        { "l2d", CG_TYPE_LONG,     CG_TYPE_DOUBLE, "JSL ~LTOF", "JSL ~X2D" },
        { "d2w", CG_TYPE_DOUBLE,   CG_TYPE_WORD,   "JSL ~D2X",  "JSL ~FTOI" },
        { "r2l", CG_TYPE_REAL,     CG_TYPE_LONG,   "JSL ~S2X",  "JSL ~FTOL" },
        { "w2x", CG_TYPE_WORD,     CG_TYPE_EXTENDED, "JSL ~ITOF", NULL },
        { "x2w", CG_TYPE_EXTENDED, CG_TYPE_WORD,   "JSL ~FTOI", NULL },
    };
    const size_t n = sizeof(cases) / sizeof(cases[0]);
    cg_config_t cfg = CG_CONFIG_DEFAULT;
    cfg.native_peephole = false;
    cfg.opt_level = 0;
    cg_builder_t *b = cg_builder_create(&cfg);
    ASSERT(b != NULL);
    for (size_t i = 0; i < n; i++) {
        cg_begin_function(b, cases[i].fn, 0, 0);
        cg_emit_convert(b, cases[i].from, cases[i].to);
        cg_emit_return(b, CG_TYPE_VOID);
        cg_end_function(b);
    }
    char *asm_out = generate_to_string(b);
    ASSERT(asm_out != NULL);
    char *end = asm_out + strlen(asm_out);
    for (size_t i = 0; i < n; i++) {
        char head[64], nexthead[64];
        snprintf(head, sizeof(head), "Function: %s ---", cases[i].fn);
        char *at = strstr(asm_out, head);
        ASSERT(at != NULL);
        char *stop = end;
        if (i + 1 < n) {
            snprintf(nexthead, sizeof(nexthead), "Function: %s ---", cases[i + 1].fn);
            stop = strstr(at, nexthead);
            ASSERT(stop != NULL);
        }
        char *first = strstr(at, cases[i].first);
        ASSERT(first != NULL && first < stop);
        if (cases[i].second) {
            char *second = strstr(first, cases[i].second);
            ASSERT(second != NULL && second < stop);
        } else {
            ASSERT(!range_has(at, stop, "JSL ~X2D"));
            ASSERT(!range_has(at, stop, "JSL ~X2S"));
            ASSERT(!range_has(at, stop, "JSL ~D2X"));
            ASSERT(!range_has(at, stop, "JSL ~S2X"));
        }
    }
    free(asm_out);
    cg_builder_free(b);
    return 1;
}

/* A long stored into a quad field. The extension follows bit 31. */
static int test_emit_long_widen(void) {
    cg_config_t cfg = CG_CONFIG_DEFAULT;
    cfg.native_peephole = false;
    cfg.opt_level = 0;
    cg_builder_t *b = cg_builder_create(&cfg);
    ASSERT(b != NULL);
    cg_decl_global(b, "s", CG_TYPE_LLONG, 10);

    cg_begin_function(b, "setpos", 16, 0);
    cg_emit_addr_global(b, "s");
    cg_emit_ldc_word(b, 2);
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);
    cg_emit_ldc_long(b, 0x8000);
    cg_emit_convert(b, CG_TYPE_LONG, CG_TYPE_LLONG);
    cg_emit_store_indirect(b, CG_TYPE_LLONG);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "setneg", 16, 0);
    cg_emit_addr_global(b, "s");
    cg_emit_ldc_word(b, 2);
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);
    cg_emit_ldc_long(b, 0x10000);
    cg_emit_unop(b, PC_NGL, CG_TYPE_LONG);
    cg_emit_convert(b, CG_TYPE_LONG, CG_TYPE_LLONG);
    cg_emit_store_indirect(b, CG_TYPE_LLONG);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "setv", 16, 8);
    cg_emit_load_param(b, 0, CG_TYPE_POINTER);
    cg_emit_ldc_word(b, 2);
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);
    cg_emit_load_param(b, 4, CG_TYPE_LONG);
    cg_emit_convert(b, CG_TYPE_LONG, CG_TYPE_LLONG);
    cg_emit_store_indirect(b, CG_TYPE_LLONG);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    char *asm_out = generate_to_string(b);
    ASSERT(asm_out != NULL);
    char *setpos = strstr(asm_out, "Function: setpos ---");
    char *setneg = strstr(asm_out, "Function: setneg ---");
    char *setv = strstr(asm_out, "Function: setv ---");
    char *end = asm_out + strlen(asm_out);
    ASSERT(setpos && setneg && setv);
    ASSERT(setpos < setneg && setneg < setv);

    ASSERT(range_has(setpos, setneg,
        "        LDA #$8000\n"
        "        STA s+2\n"
        "        LDA #$0000\n"
        "        STA s+4\n"));
    ASSERT(range_has(setpos, setneg,
        "        LDA #$0000\n"
        "        STA s+6\n"
        "        LDA #$0000\n"
        "        STA s+8\n"));
    ASSERT(!range_has(setpos, setneg, "CPX #$8000"));

    ASSERT(range_has(setneg, setv,
        "        LDA #$0000\n"
        "        STA s+2\n"
        "        LDA #$FFFF\n"
        "        STA s+4\n"));
    ASSERT(range_has(setneg, setv,
        "        LDA #$FFFF\n"
        "        STA s+6\n"
        "        LDA #$FFFF\n"
        "        STA s+8\n"));
    ASSERT(!range_has(setneg, setv, "JSL ~NEG32"));

    ASSERT(range_has(setv, end, "        LDA 24\n"));
    ASSERT(range_has(setv, end, "        LDY #$0002\n"));
    ASSERT(range_has(setv, end, "        STA [20],Y\n"));
    ASSERT(range_has(setv, end, "        LDA 26\n"));
    ASSERT(range_has(setv, end, "        CPX #$8000\n"));
    ASSERT(range_has(setv, end, "        LDY #$0008\n"));
    ASSERT(!range_has(setv, end, "JSL ~NEG32"));

    free(asm_out);
    cg_builder_free(b);
    return 1;
}

/* g.member is LDA/STA of the absolute label plus the offset. */
static int test_emit_global_field(void) {
    cg_config_t cfg = CG_CONFIG_DEFAULT;
    cfg.native_peephole = false;
    cfg.opt_level = 0;
    cg_builder_t *b = cg_builder_create(&cfg);
    ASSERT(b != NULL);
    cg_decl_global(b, "gw", CG_TYPE_WORD, 4);
    cg_decl_global(b, "gwf", CG_TYPE_WORD, 4);
    cg_decl_global(b, "gb", CG_TYPE_UBYTE, 2);
    cg_decl_global(b, "gl", CG_TYPE_LONG, 8);

    cg_begin_function(b, "getw", 16, 0);
    cg_emit_addr_global(b, "gw");
    cg_emit_ldc_word(b, 2);
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);
    cg_emit_load_indirect(b, 0, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    cg_begin_function(b, "getfar", 16, 0);
    cg_emit_addr_global_far(b, "gwf");
    cg_emit_ldc_word(b, 2);
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);
    cg_emit_load_indirect(b, 0, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    cg_begin_function(b, "setw", 16, 2);
    cg_emit_addr_global(b, "gw");
    cg_emit_ldc_word(b, 2);
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);
    cg_emit_load_param(b, 0, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "getb", 16, 0);
    cg_emit_addr_global(b, "gb");
    cg_emit_ldc_word(b, 1);
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);
    cg_emit_load_indirect(b, 0, CG_TYPE_BYTE);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    cg_begin_function(b, "getl", 16, 0);
    cg_emit_addr_global(b, "gl");
    cg_emit_ldc_word(b, 4);
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);
    cg_emit_load_indirect(b, 0, CG_TYPE_LONG);
    cg_emit_return(b, CG_TYPE_LONG);
    cg_end_function(b);

    char *asm_out = generate_to_string(b);
    ASSERT(asm_out != NULL);
    char *getw = strstr(asm_out, "Function: getw ---");
    char *getfar = strstr(asm_out, "Function: getfar ---");
    char *setw = strstr(asm_out, "Function: setw ---");
    char *getb = strstr(asm_out, "Function: getb ---");
    char *getl = strstr(asm_out, "Function: getl ---");
    char *end = asm_out + strlen(asm_out);
    ASSERT(getw && getfar && setw && getb && getl);
    ASSERT(getw < getfar && getfar < setw && setw < getb && getb < getl);

    ASSERT(range_has(getw, getfar,
        "        LDA gw+2\n"
        "        TAY\n"));
    ASSERT(!range_has(getw, getfar, "STA 1,S"));

    ASSERT(range_has(getfar, setw,
        "        LDA >gwf+2\n"
        "        TAY\n"));

    ASSERT(range_has(setw, getb,
        "        LDA 20\n"
        "        STA gw+2\n"));
    ASSERT(!range_has(setw, getb, "STA [$02]"));

    ASSERT(range_has(getb, getl,
        "        SEP #$20\n"
        "        LDA gb+1\n"
        "        REP #$20\n"
        "        AND #$00FF\n"
        "        TAY\n"));

    ASSERT(range_has(getl, end,
        "        LDA gl+6\n"
        "        TAX\n"
        "        LDA gl+4\n"
        "        TAY\n"));
    ASSERT(!range_has(getl, end, "LDA [$02]"));

    free(asm_out);
    cg_builder_free(b);
    return 1;
}

/* p[i]. An unsigned byte index is LDY. A signed int index is a
 * 24-bit add into the $02 scratch so a negative index carries
 * into the bank. */
static int test_emit_index(void) {
    cg_config_t cfg = CG_CONFIG_DEFAULT;
    cfg.native_peephole = false;
    cfg.opt_level = 0;
    cg_builder_t *b = cg_builder_create(&cfg);
    ASSERT(b != NULL);

    cg_begin_function(b, "getb", 16, 6);
    cg_emit_load_param(b, 0, CG_TYPE_POINTER);
    cg_emit_load_param(b, 4, CG_TYPE_UWORD);
    cg_emit_convert(b, CG_TYPE_UWORD, CG_TYPE_ULONG);
    cg_emit_ptr_offset(b, 1, false);
    cg_emit_load_indirect(b, 0, CG_TYPE_BYTE);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    cg_begin_function(b, "getw", 16, 6);
    cg_emit_load_param(b, 0, CG_TYPE_POINTER);
    cg_emit_load_param(b, 4, CG_TYPE_WORD);
    cg_emit_convert(b, CG_TYPE_WORD, CG_TYPE_LONG);
    cg_emit_ptr_offset(b, 2, false);
    cg_emit_load_indirect(b, 0, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    cg_begin_function(b, "setw", 16, 8);
    cg_emit_load_param(b, 0, CG_TYPE_POINTER);
    cg_emit_load_param(b, 4, CG_TYPE_WORD);
    cg_emit_convert(b, CG_TYPE_WORD, CG_TYPE_LONG);
    cg_emit_ptr_offset(b, 2, false);
    cg_emit_load_param(b, 6, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    char *asm_out = generate_to_string(b);
    ASSERT(asm_out != NULL);
    char *getb = strstr(asm_out, "Function: getb ---");
    char *getw = strstr(asm_out, "Function: getw ---");
    char *setw = strstr(asm_out, "Function: setw ---");
    char *end = asm_out + strlen(asm_out);
    ASSERT(getb && getw && setw);
    ASSERT(getb < getw && getw < setw);

    ASSERT(range_has(getb, getw,
        "        LDY 24\n"
        "        SEP #$20\n"
        "        LDA [20],Y\n"
        "        REP #$20\n"
        "        AND #$00FF\n"
        "        TAY\n"));
    ASSERT(!range_has(getb, getw, "STA 1,S"));

    ASSERT(range_has(getw, setw, "        CPX #$8000\n"));
    ASSERT(range_has(getw, setw, "        ASL A\n"));
    ASSERT(range_has(getw, setw, "        ADC 20\n"));
    ASSERT(range_has(getw, setw, "        LDA [$02]\n"));
    ASSERT(!range_has(getw, setw, "STA 1,S"));

    ASSERT(range_has(setw, end, "        LDA 26\n"));
    ASSERT(range_has(setw, end, "        STA [$02]\n"));
    ASSERT(!range_has(setw, end, "STA 1,S"));

    free(asm_out);
    cg_builder_free(b);
    return 1;
}

/* p[-k] negates the index, then adds a 24-bit offset into $02.
 * p[-1] is the same add of the scaled constant. A non-negative
 * constant stays LDY and leaves the pointer in its slot.
 * gp[-k] parks the global, then uses the same negate. */
static int test_emit_neg_index(void) {
    cg_config_t cfg = CG_CONFIG_DEFAULT;
    cfg.native_peephole = false;
    cfg.opt_level = 0;
    cg_builder_t *b = cg_builder_create(&cfg);
    ASSERT(b != NULL);
    cg_decl_global(b, "gp", CG_TYPE_POINTER, 4);

    cg_begin_function(b, "getnk", 16, 6);
    cg_emit_load_param(b, 0, CG_TYPE_POINTER);
    cg_emit_load_param(b, 4, CG_TYPE_WORD);
    cg_emit_unop(b, PC_NGI, CG_TYPE_WORD);
    cg_emit_convert(b, CG_TYPE_WORD, CG_TYPE_LONG);
    cg_emit_ptr_offset(b, 2, false);
    cg_emit_load_indirect(b, 0, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    cg_begin_function(b, "getc", 16, 4);
    cg_emit_load_param(b, 0, CG_TYPE_POINTER);
    cg_emit_ldc_word(b, -1);
    cg_emit_convert(b, CG_TYPE_WORD, CG_TYPE_LONG);
    cg_emit_ptr_offset(b, 2, false);
    cg_emit_load_indirect(b, 0, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    cg_begin_function(b, "setc", 16, 4);
    cg_emit_load_param(b, 0, CG_TYPE_POINTER);
    cg_emit_ldc_word(b, -1);
    cg_emit_convert(b, CG_TYPE_WORD, CG_TYPE_LONG);
    cg_emit_ptr_offset(b, 2, false);
    cg_emit_ldc_word(b, 7);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "get2", 16, 4);
    cg_emit_load_param(b, 0, CG_TYPE_POINTER);
    cg_emit_ldc_word(b, 2);
    cg_emit_convert(b, CG_TYPE_WORD, CG_TYPE_LONG);
    cg_emit_ptr_offset(b, 2, false);
    cg_emit_load_indirect(b, 0, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    cg_begin_function(b, "getgk", 16, 2);
    cg_emit_load_global(b, "gp", CG_TYPE_POINTER);
    cg_emit_load_param(b, 0, CG_TYPE_WORD);
    cg_emit_unop(b, PC_NGI, CG_TYPE_WORD);
    cg_emit_convert(b, CG_TYPE_WORD, CG_TYPE_LONG);
    cg_emit_ptr_offset(b, 2, false);
    cg_emit_load_indirect(b, 0, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    char *asm_out = generate_to_string(b);
    ASSERT(asm_out != NULL);
    char *getnk = strstr(asm_out, "Function: getnk ---");
    char *getc = strstr(asm_out, "Function: getc ---");
    char *setc = strstr(asm_out, "Function: setc ---");
    char *get2 = strstr(asm_out, "Function: get2 ---");
    char *getgk = strstr(asm_out, "Function: getgk ---");
    char *end = asm_out + strlen(asm_out);
    ASSERT(getnk && getc && setc && get2 && getgk);
    ASSERT(getnk < getc && getc < setc && setc < get2 && get2 < getgk);

    ASSERT(range_has(getnk, getc, "        EOR #$FFFF\n"));
    ASSERT(range_has(getnk, getc, "        INA\n"));
    ASSERT(range_has(getnk, getc, "        CPX #$8000\n"));
    ASSERT(range_has(getnk, getc, "        ASL A\n"));
    ASSERT(range_has(getnk, getc, "        ADC 20\n"));
    ASSERT(range_has(getnk, getc, "        LDA [$02]\n"));
    ASSERT(range_has(getnk, getc, "        TAY\n"));
    ASSERT(!range_has(getnk, getc, "STA 1,S"));

    ASSERT(range_has(getc, setc,
        "        LDA 20\n"
        "        STA 2\n"
        "        LDA 22\n"
        "        STA 4\n"
        "        LDA #$FFFE\n"));
    ASSERT(range_has(getc, setc, "        LDA #$FFFF\n"));
    ASSERT(range_has(getc, setc, "        ADC 4\n"));
    ASSERT(range_has(getc, setc, "        LDA [$02]\n"));
    ASSERT(range_has(getc, setc, "        TAY\n"));
    ASSERT(!range_has(getc, setc, "STA 1,S"));
    ASSERT(!range_has(getc, setc, "ADC #$FFFF"));

    ASSERT(range_has(setc, get2, "        LDA #$FFFE\n"));
    ASSERT(range_has(setc, get2, "        LDA #$0007\n"));
    ASSERT(range_has(setc, get2, "        STA [$02]\n"));
    ASSERT(!range_has(setc, get2, "STA 1,S"));

    ASSERT(range_has(get2, getgk,
        "        LDY #$0004\n"
        "        LDA [20],Y\n"
        "        TAY\n"));
    ASSERT(!range_has(get2, getgk, "STA 2"));

    ASSERT(range_has(getgk, end, "        LDA gp\n"));
    ASSERT(range_has(getgk, end, "        STA 2\n"));
    ASSERT(range_has(getgk, end, "        EOR #$FFFF\n"));
    ASSERT(range_has(getgk, end, "        INA\n"));
    ASSERT(range_has(getgk, end, "        LDA [$02]\n"));
    ASSERT(range_has(getgk, end, "        TAY\n"));
    ASSERT(!range_has(getgk, end, "STA 1,S"));

    free(asm_out);
    cg_builder_free(b);
    return 1;
}

/* p[k] for a long k adds both words of k, scaled, to the
 * pointer. A negative long reaches the bank. A constant long
 * uses Y when the scaled offset fits. */
static int test_emit_long_index(void) {
    cg_config_t cfg = CG_CONFIG_DEFAULT;
    cfg.native_peephole = false;
    cfg.opt_level = 0;
    cg_builder_t *b = cg_builder_create(&cfg);
    ASSERT(b != NULL);
    cg_decl_global(b, "gp", CG_TYPE_POINTER, 4);

    cg_begin_function(b, "getl", 16, 8);
    cg_emit_load_param(b, 0, CG_TYPE_POINTER);
    cg_emit_load_param(b, 4, CG_TYPE_LONG);
    cg_emit_ptr_offset(b, 2, false);
    cg_emit_load_indirect(b, 0, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    cg_begin_function(b, "getc", 16, 4);
    cg_emit_load_param(b, 0, CG_TYPE_POINTER);
    cg_emit_ldc_long(b, 2);
    cg_emit_ptr_offset(b, 2, false);
    cg_emit_load_indirect(b, 0, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    cg_begin_function(b, "getneg", 16, 4);
    cg_emit_load_param(b, 0, CG_TYPE_POINTER);
    cg_emit_ldc_long(b, -1);
    cg_emit_ptr_offset(b, 2, false);
    cg_emit_load_indirect(b, 0, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    cg_begin_function(b, "getgk", 16, 4);
    cg_emit_load_global(b, "gp", CG_TYPE_POINTER);
    cg_emit_load_param(b, 0, CG_TYPE_LONG);
    cg_emit_ptr_offset(b, 2, false);
    cg_emit_load_indirect(b, 0, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    cg_begin_function(b, "setl", 16, 10);
    cg_emit_load_param(b, 0, CG_TYPE_POINTER);
    cg_emit_load_param(b, 4, CG_TYPE_LONG);
    cg_emit_ptr_offset(b, 2, false);
    cg_emit_load_param(b, 8, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    char *asm_out = generate_to_string(b);
    ASSERT(asm_out != NULL);
    char *getl = strstr(asm_out, "Function: getl ---");
    char *getc = strstr(asm_out, "Function: getc ---");
    char *getneg = strstr(asm_out, "Function: getneg ---");
    char *getgk = strstr(asm_out, "Function: getgk ---");
    char *setl = strstr(asm_out, "Function: setl ---");
    char *end = asm_out + strlen(asm_out);
    ASSERT(getl && getc && getneg && getgk && setl);
    ASSERT(getl < getc && getc < getneg && getneg < getgk && getgk < setl);

    ASSERT(range_has(getl, getc,
        "        LDA 24\n"
        "        TAX\n"
        "        LDA 26\n"
        "        STA 6\n"
        "        TXA\n"
        "        ASL A\n"
        "        ROL 6\n"));
    ASSERT(range_has(getl, getc, "        ADC 20\n"));
    ASSERT(range_has(getl, getc, "        ADC 6\n"));
    ASSERT(range_has(getl, getc, "        LDA [$02]\n"));
    ASSERT(range_has(getl, getc, "        TAY\n"));
    ASSERT(!range_has(getl, getc, "STA 1,S"));
    ASSERT(!range_has(getl, getc, "CPX #$8000"));

    ASSERT(range_has(getc, getneg,
        "        LDY #$0004\n"
        "        LDA [20],Y\n"
        "        TAY\n"));
    ASSERT(!range_has(getc, getneg, "STA 2"));

    ASSERT(range_has(getneg, getgk, "        LDA #$FFFE\n"));
    ASSERT(range_has(getneg, getgk, "        LDA #$FFFF\n"));
    ASSERT(range_has(getneg, getgk, "        ADC 4\n"));
    ASSERT(range_has(getneg, getgk, "        LDA [$02]\n"));
    ASSERT(!range_has(getneg, getgk, "STA 1,S"));

    ASSERT(range_has(getgk, setl, "        LDA gp\n"));
    ASSERT(range_has(getgk, setl, "        STA 2\n"));
    ASSERT(range_has(getgk, setl,
        "        LDA 20\n"
        "        TAX\n"
        "        LDA 22\n"
        "        STA 6\n"));
    ASSERT(range_has(getgk, setl, "        ADC 2\n"));
    ASSERT(range_has(getgk, setl, "        LDA [$02]\n"));
    ASSERT(!range_has(getgk, setl, "STA 1,S"));

    ASSERT(range_has(setl, end, "        ADC 20\n"));
    ASSERT(range_has(setl, end, "        LDA 28\n"));
    ASSERT(range_has(setl, end, "        STA [$02]\n"));
    ASSERT(!range_has(setl, end, "STA 1,S"));

    free(asm_out);
    cg_builder_free(b);
    return 1;
}

/* p - k scales the index, then subtracts that 24-bit offset.
 * p - 1 is the constant form of the same subtract. */
static int test_emit_ptr_sub(void) {
    cg_config_t cfg = CG_CONFIG_DEFAULT;
    cfg.native_peephole = false;
    cfg.opt_level = 0;
    cg_builder_t *b = cg_builder_create(&cfg);
    ASSERT(b != NULL);
    cg_decl_global(b, "gp", CG_TYPE_POINTER, 4);

    cg_begin_function(b, "getsk", 16, 6);
    cg_emit_load_param(b, 0, CG_TYPE_POINTER);
    cg_emit_load_param(b, 4, CG_TYPE_WORD);
    cg_emit_convert(b, CG_TYPE_WORD, CG_TYPE_LONG);
    cg_emit_ptr_offset(b, 2, true);
    cg_emit_load_indirect(b, 0, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    cg_begin_function(b, "getc", 16, 4);
    cg_emit_load_param(b, 0, CG_TYPE_POINTER);
    cg_emit_ldc_word(b, 1);
    cg_emit_convert(b, CG_TYPE_WORD, CG_TYPE_LONG);
    cg_emit_ptr_offset(b, 2, true);
    cg_emit_load_indirect(b, 0, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    cg_begin_function(b, "setc", 16, 4);
    cg_emit_load_param(b, 0, CG_TYPE_POINTER);
    cg_emit_ldc_word(b, 1);
    cg_emit_convert(b, CG_TYPE_WORD, CG_TYPE_LONG);
    cg_emit_ptr_offset(b, 2, true);
    cg_emit_ldc_word(b, 7);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "getgk", 16, 2);
    cg_emit_load_global(b, "gp", CG_TYPE_POINTER);
    cg_emit_load_param(b, 0, CG_TYPE_WORD);
    cg_emit_convert(b, CG_TYPE_WORD, CG_TYPE_LONG);
    cg_emit_ptr_offset(b, 2, true);
    cg_emit_load_indirect(b, 0, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    char *asm_out = generate_to_string(b);
    ASSERT(asm_out != NULL);
    char *getsk = strstr(asm_out, "Function: getsk ---");
    char *getc = strstr(asm_out, "Function: getc ---");
    char *setc = strstr(asm_out, "Function: setc ---");
    char *getgk = strstr(asm_out, "Function: getgk ---");
    char *end = asm_out + strlen(asm_out);
    ASSERT(getsk && getc && setc && getgk);
    ASSERT(getsk < getc && getc < setc && setc < getgk);

    ASSERT(range_has(getsk, getc,
        "        ASL A\n"
        "        ROL 6\n"
        "        EOR #$FFFF\n"
        "        SEC\n"
        "        ADC #$0000\n"));
    ASSERT(range_has(getsk, getc, "        ADC 20\n"));
    ASSERT(range_has(getsk, getc, "        LDA [$02]\n"));
    ASSERT(range_has(getsk, getc, "        TAY\n"));
    ASSERT(!range_has(getsk, getc, "STA 1,S"));

    ASSERT(range_has(getc, setc,
        "        LDA 20\n"
        "        STA 2\n"
        "        LDA 22\n"
        "        STA 4\n"
        "        LDA #$FFFE\n"));
    ASSERT(range_has(getc, setc, "        LDA #$FFFF\n"));
    ASSERT(range_has(getc, setc, "        ADC 4\n"));
    ASSERT(range_has(getc, setc, "        LDA [$02]\n"));
    ASSERT(!range_has(getc, setc, "STA 1,S"));

    ASSERT(range_has(setc, getgk, "        LDA #$0007\n"));
    ASSERT(range_has(setc, getgk, "        STA [$02]\n"));
    ASSERT(!range_has(setc, getgk, "STA 1,S"));

    ASSERT(range_has(getgk, end, "        LDA gp\n"));
    ASSERT(range_has(getgk, end, "        STA 2\n"));
    ASSERT(range_has(getgk, end,
        "        ASL A\n"
        "        ROL 6\n"
        "        EOR #$FFFF\n"));
    ASSERT(range_has(getgk, end, "        ADC 2\n"));
    ASSERT(range_has(getgk, end, "        LDA [$02]\n"));
    ASSERT(!range_has(getgk, end, "STA 1,S"));

    free(asm_out);
    cg_builder_free(b);
    return 1;
}

/* *s.p reads the pointer field from its frame slot into $02.
 * *b->p reads it with LDY. The field offset is not a 16-bit add. */
static int test_emit_ptr_field(void) {
    cg_config_t cfg = CG_CONFIG_DEFAULT;
    cfg.native_peephole = false;
    cfg.opt_level = 0;
    cg_builder_t *b = cg_builder_create(&cfg);
    ASSERT(b != NULL);

    cg_begin_function(b, "getf", 320, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_ldc_word(b, 300);
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);
    cg_emit_load_indirect(b, 0, CG_TYPE_POINTER);
    cg_emit_load_indirect(b, 0, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    cg_begin_function(b, "getp", 16, 4);
    cg_emit_load_param(b, 0, CG_TYPE_POINTER);
    cg_emit_ldc_word(b, 300);
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);
    cg_emit_load_indirect(b, 0, CG_TYPE_POINTER);
    cg_emit_load_indirect(b, 0, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    cg_begin_function(b, "setf", 320, 2);
    cg_emit_addr_local(b, 16);
    cg_emit_ldc_word(b, 300);
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);
    cg_emit_load_indirect(b, 0, CG_TYPE_POINTER);
    cg_emit_load_param(b, 0, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    char *asm_out = generate_to_string(b);
    ASSERT(asm_out != NULL);
    char *getf = strstr(asm_out, "Function: getf ---");
    char *getp = strstr(asm_out, "Function: getp ---");
    char *setf = strstr(asm_out, "Function: setf ---");
    char *end = asm_out + strlen(asm_out);
    ASSERT(getf && getp && setf);
    ASSERT(getf < getp && getp < setf);

    ASSERT(range_has(getf, getp,
        "        LDY #$013E\n"
        "        LDA [$0C],Y\n"
        "        TAX\n"
        "        LDY #$013C\n"
        "        LDA [$0C],Y\n"
        "        STA 2\n"
        "        TXA\n"
        "        STA 4\n"
        "        LDA [$02]\n"
        "        TAY\n"));
    ASSERT(!range_has(getf, getp, "ADC #$012C"));

    ASSERT(range_has(getp, setf,
        "        LDY #$012E\n"
        "        LDA [20],Y\n"
        "        STA 4\n"
        "        LDY #$012C\n"
        "        LDA [20],Y\n"
        "        STA 2\n"
        "        LDA [$02]\n"
        "        TAY\n"));
    ASSERT(!range_has(getp, setf, "ADC #$012C"));

    ASSERT(range_has(setf, end, "        LDY #$013E\n"));
    ASSERT(range_has(setf, end, "        STA 2\n"));
    ASSERT(range_has(setf, end,
        "        LDY #$0144\n"
        "        LDA [$0C],Y\n"
        "        STA [$02]\n"));
    ASSERT(!range_has(setf, end, "ADC #$012C"));

    free(asm_out);
    cg_builder_free(b);
    return 1;
}

/* A long loaded through a direct-page pointer into a direct long
 * is LDA [dp], STA, LDY #2, LDA [dp],Y, STA. A destination that
 * covers the pointer reads both halves before either store.
 * A pointer past the page, a global pointer, and a non-zero
 * offset stay the copy through $02. */
static int test_emit_ptr_lload(void) {
    cg_config_t cfg = CG_CONFIG_DEFAULT;
    cfg.native_peephole = false;
    cfg.opt_level = 0;
    cg_builder_t *b = cg_builder_create(&cfg);
    ASSERT(b != NULL);
    cg_decl_global(b, "gll", CG_TYPE_LONG, 4);
    cg_decl_global(b, "gllf", CG_TYPE_LONG, 4);
    cg_decl_global(b, "gpk", CG_TYPE_POINTER, 4);

    cg_begin_function(b, "llp", 0, 0);
    cg_emit_addr_local(b, 20);
    cg_emit_load_local(b, 16, CG_TYPE_POINTER);
    cg_emit_load_indirect(b, 0, CG_TYPE_LONG);
    cg_emit_store_indirect(b, CG_TYPE_LONG);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "llpparm", 0, 4);
    cg_emit_addr_local(b, 16);
    cg_emit_load_param(b, 0, CG_TYPE_POINTER);
    cg_emit_load_indirect(b, 0, CG_TYPE_LONG);
    cg_emit_store_indirect(b, CG_TYPE_LONG);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "llpglob", 0, 0);
    cg_emit_addr_global(b, "gll");
    cg_emit_load_local(b, 16, CG_TYPE_POINTER);
    cg_emit_load_indirect(b, 0, CG_TYPE_LONG);
    cg_emit_store_indirect(b, CG_TYPE_LONG);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "llpfar", 0, 0);
    cg_emit_addr_global_far(b, "gllf");
    cg_emit_load_local(b, 16, CG_TYPE_POINTER);
    cg_emit_load_indirect(b, 0, CG_TYPE_LONG);
    cg_emit_store_indirect(b, CG_TYPE_LONG);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "llpwide", 0, 0);
    cg_emit_addr_local(b, 300);
    cg_emit_load_local(b, 16, CG_TYPE_POINTER);
    cg_emit_load_indirect(b, 0, CG_TYPE_LONG);
    cg_emit_store_indirect(b, CG_TYPE_LONG);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "llpover", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 16, CG_TYPE_POINTER);
    cg_emit_load_indirect(b, 0, CG_TYPE_LONG);
    cg_emit_store_indirect(b, CG_TYPE_LONG);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "llppart", 0, 0);
    cg_emit_addr_local(b, 18);
    cg_emit_load_local(b, 16, CG_TYPE_POINTER);
    cg_emit_load_indirect(b, 0, CG_TYPE_LONG);
    cg_emit_store_indirect(b, CG_TYPE_LONG);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "llpwidep", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 300, CG_TYPE_POINTER);
    cg_emit_load_indirect(b, 0, CG_TYPE_LONG);
    cg_emit_store_indirect(b, CG_TYPE_LONG);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "llpgsrc", 0, 0);
    cg_emit_addr_local(b, 20);
    cg_emit_load_global(b, "gpk", CG_TYPE_POINTER);
    cg_emit_load_indirect(b, 0, CG_TYPE_LONG);
    cg_emit_store_indirect(b, CG_TYPE_LONG);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "llpoff", 0, 0);
    cg_emit_addr_local(b, 20);
    cg_emit_load_local(b, 16, CG_TYPE_POINTER);
    cg_emit_load_indirect(b, 2, CG_TYPE_LONG);
    cg_emit_store_indirect(b, CG_TYPE_LONG);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    char *asm_out = generate_to_string(b);
    ASSERT(asm_out != NULL);
    char *llp = strstr(asm_out, "Function: llp ---");
    char *llpparm = strstr(asm_out, "Function: llpparm ---");
    char *llpglob = strstr(asm_out, "Function: llpglob ---");
    char *llpfar = strstr(asm_out, "Function: llpfar ---");
    char *llpwide = strstr(asm_out, "Function: llpwide ---");
    char *llpover = strstr(asm_out, "Function: llpover ---");
    char *llppart = strstr(asm_out, "Function: llppart ---");
    char *llpwidep = strstr(asm_out, "Function: llpwidep ---");
    char *llpgsrc = strstr(asm_out, "Function: llpgsrc ---");
    char *llpoff = strstr(asm_out, "Function: llpoff ---");
    char *end = asm_out + strlen(asm_out);
    ASSERT(llp && llpparm && llpglob && llpfar && llpwide && llpover &&
           llppart && llpwidep && llpgsrc && llpoff);
    ASSERT(llp < llpparm && llpparm < llpglob && llpglob < llpfar &&
           llpfar < llpwide && llpwide < llpover && llpover < llppart &&
           llppart < llpwidep && llpwidep < llpgsrc && llpgsrc < llpoff);

    ASSERT(range_has(llp, llpparm,
        "        LDA [16]\n"
        "        STA 20\n"
        "        LDY #$0002\n"
        "        LDA [16],Y\n"
        "        STA 22\n"));
    ASSERT(!range_has(llp, llpparm, "LDA [$02]"));

    ASSERT(range_has(llpparm, llpglob,
        "        LDA [4]\n"
        "        STA 16\n"
        "        LDY #$0002\n"
        "        LDA [4],Y\n"
        "        STA 18\n"));
    ASSERT(!range_has(llpparm, llpglob, "LDA [$02]"));

    ASSERT(range_has(llpglob, llpfar,
        "        LDA [16]\n"
        "        STA gll\n"
        "        LDY #$0002\n"
        "        LDA [16],Y\n"
        "        STA gll+2\n"));
    ASSERT(!range_has(llpglob, llpfar, "LDA [$02]"));

    ASSERT(range_has(llpfar, llpwide,
        "        LDA [16]\n"
        "        STA >gllf\n"
        "        LDY #$0002\n"
        "        LDA [16],Y\n"
        "        STA >gllf+2\n"));
    ASSERT(!range_has(llpfar, llpwide, "LDA [$02]"));

    ASSERT(range_has(llpwide, llpover,
        "        LDA [16]\n"
        "        LDY #$012C\n"
        "        STA [$0C],Y\n"
        "        LDY #$0002\n"
        "        LDA [16],Y\n"
        "        LDY #$012E\n"
        "        STA [$0C],Y\n"));
    ASSERT(!range_has(llpwide, llpover, "LDA [$02]"));

    ASSERT(range_has(llpover, llppart,
        "        LDA [16]\n"
        "        TAX\n"
        "        LDY #$0002\n"
        "        LDA [16],Y\n"
        "        STA 18\n"
        "        TXA\n"
        "        STA 16\n"));
    ASSERT(!range_has(llpover, llppart, "LDA [$02]"));

    ASSERT(range_has(llppart, llpwidep,
        "        LDA [16]\n"
        "        TAX\n"
        "        LDY #$0002\n"
        "        LDA [16],Y\n"
        "        STA 20\n"
        "        TXA\n"
        "        STA 18\n"));
    ASSERT(!range_has(llppart, llpwidep, "LDA [$02]"));

    ASSERT(range_has(llpwidep, llpgsrc, "        LDY #$012C\n"));
    ASSERT(range_has(llpwidep, llpgsrc, "LDA [$02],Y"));
    ASSERT(!range_has(llpwidep, llpgsrc, "LDA [16]"));

    ASSERT(range_has(llpgsrc, llpoff, "LDA gpk"));
    ASSERT(range_has(llpgsrc, llpoff, "LDA [$02],Y"));
    ASSERT(!range_has(llpgsrc, llpoff, "LDA [16]"));

    ASSERT(range_has(llpoff, end, "ADC #$0002"));
    ASSERT(range_has(llpoff, end, "LDA [$02]"));
    ASSERT(!range_has(llpoff, end, "LDA [16]"));

    free(asm_out);
    cg_builder_free(b);
    return 1;
}

/* A quad loaded through a direct-page pointer is four direct
 * words. A destination that covers the pointer parks the words
 * before any store. */
static int test_emit_ptr_qload(void) {
    cg_config_t cfg = CG_CONFIG_DEFAULT;
    cfg.native_peephole = false;
    cfg.opt_level = 0;
    cg_builder_t *b = cg_builder_create(&cfg);
    ASSERT(b != NULL);

    cg_begin_function(b, "qlp", 0, 0);
    cg_emit_addr_local(b, 24);
    cg_emit_load_local(b, 16, CG_TYPE_POINTER);
    cg_emit_load_indirect(b, 0, CG_TYPE_LLONG);
    cg_emit_store_indirect(b, CG_TYPE_LLONG);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "qover", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 16, CG_TYPE_POINTER);
    cg_emit_load_indirect(b, 0, CG_TYPE_LLONG);
    cg_emit_store_indirect(b, CG_TYPE_LLONG);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "qpart", 0, 0);
    cg_emit_addr_local(b, 18);
    cg_emit_load_local(b, 16, CG_TYPE_POINTER);
    cg_emit_load_indirect(b, 0, CG_TYPE_LLONG);
    cg_emit_store_indirect(b, CG_TYPE_LLONG);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    char *asm_out = generate_to_string(b);
    ASSERT(asm_out != NULL);
    char *qlp = strstr(asm_out, "Function: qlp ---");
    char *qover = strstr(asm_out, "Function: qover ---");
    char *qpart = strstr(asm_out, "Function: qpart ---");
    char *end = asm_out + strlen(asm_out);
    ASSERT(qlp && qover && qpart);
    ASSERT(qlp < qover && qover < qpart);

    ASSERT(range_has(qlp, qover,
        "        LDA [16]\n"
        "        STA 24\n"
        "        LDY #$0002\n"
        "        LDA [16],Y\n"
        "        STA 26\n"
        "        LDY #$0004\n"
        "        LDA [16],Y\n"
        "        STA 28\n"
        "        LDY #$0006\n"
        "        LDA [16],Y\n"
        "        STA 30\n"));
    ASSERT(!range_has(qlp, qover, "LDA [$02]"));

    ASSERT(range_has(qover, qpart,
        "        LDA [16]\n"
        "        STA 2\n"
        "        LDY #$0002\n"
        "        LDA [16],Y\n"
        "        STA 4\n"
        "        LDY #$0004\n"
        "        LDA [16],Y\n"
        "        STA 6\n"
        "        LDY #$0006\n"
        "        LDA [16],Y\n"
        "        STA 22\n"
        "        LDA 6\n"
        "        STA 20\n"
        "        LDA 4\n"
        "        STA 18\n"
        "        LDA 2\n"
        "        STA 16\n"));
    ASSERT(!range_has(qover, qpart, "LDA [$02]"));

    ASSERT(range_has(qpart, end, "        STA 6\n"));
    ASSERT(range_has(qpart, end, "        STA 24\n"));
    ASSERT(range_has(qpart, end, "        STA 18\n"));
    ASSERT(!range_has(qpart, end, "LDA [$02]"));

    free(asm_out);
    cg_builder_free(b);
    return 1;
}

/* A word times a one-bit constant is a left shift of the word
 * already on the stack. The constant is not pushed. Any other
 * multiplier, a constant on the left, and a 32-bit multiply stay
 * the call. */
static int test_emit_const_mul(void) {
    cg_config_t cfg = CG_CONFIG_DEFAULT;
    cfg.native_peephole = false;
    cfg.opt_level = 0;
    cg_builder_t *b = cg_builder_create(&cfg);
    ASSERT(b != NULL);

    cg_begin_function(b, "mul8", 2, 0);
    cg_emit_load_local(b, 1, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 8);
    cg_emit_binop(b, PC_MPI, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    cg_begin_function(b, "mulu", 2, 0);
    cg_emit_load_local(b, 1, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 4);
    cg_emit_binop(b, PC_UMI, CG_TYPE_UWORD);
    cg_emit_return(b, CG_TYPE_UWORD);
    cg_end_function(b);

    cg_begin_function(b, "mulone", 2, 0);
    cg_emit_load_local(b, 1, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 1);
    cg_emit_binop(b, PC_MPI, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    cg_begin_function(b, "mulhi", 2, 0);
    cg_emit_load_local(b, 1, CG_TYPE_WORD);
    cg_emit_ldc_word(b, (int16_t)0x8000);
    cg_emit_binop(b, PC_MPI, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    cg_begin_function(b, "mul3", 2, 0);
    cg_emit_load_local(b, 1, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 3);
    cg_emit_binop(b, PC_MPI, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    cg_begin_function(b, "mulleft", 2, 0);
    cg_emit_ldc_word(b, 8);
    cg_emit_load_local(b, 1, CG_TYPE_WORD);
    cg_emit_binop(b, PC_MPI, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    cg_begin_function(b, "mullong", 0, 0);
    cg_emit_ldc_word(b, 8);
    cg_emit_binop(b, PC_MPL, CG_TYPE_LONG);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    char *asm_out = generate_to_string(b);
    ASSERT(asm_out != NULL);
    char *mul8 = strstr(asm_out, "Function: mul8");
    char *mulu = strstr(asm_out, "Function: mulu");
    char *mulone = strstr(asm_out, "Function: mulone");
    char *mulhi = strstr(asm_out, "Function: mulhi");
    char *mul3 = strstr(asm_out, "Function: mul3");
    char *mulleft = strstr(asm_out, "Function: mulleft");
    char *mullong = strstr(asm_out, "Function: mullong");
    char *end = asm_out + strlen(asm_out);
    ASSERT(mul8 && mulu && mulone && mulhi && mul3 && mulleft && mullong);
    ASSERT(mul8 < mulu && mulu < mulone && mulone < mulhi &&
           mulhi < mul3 && mul3 < mulleft && mulleft < mullong);

    ASSERT(count_line_range(mul8, mulu, "        ASL A\n") == 3);
    ASSERT(!range_has(mul8, mulu, "~MUL16"));
    ASSERT(!range_has(mul8, mulu, "~SHL16"));

    ASSERT(count_line_range(mulu, mulone, "        ASL A\n") == 2);
    ASSERT(!range_has(mulu, mulone, "~UMUL16"));

    ASSERT(count_line_range(mulone, mulhi, "        ASL A\n") == 0);
    ASSERT(!range_has(mulone, mulhi, "~MUL16"));

    ASSERT(count_line_range(mulhi, mul3, "        ASL A\n") == 15);
    ASSERT(!range_has(mulhi, mul3, "~MUL16"));

    /* Wave 4c: x * 3 inlines as shift-add instead of calling ~MUL16. */
    ASSERT(!range_has(mul3, mulleft, "~MUL16"));
    ASSERT(count_line_range(mul3, mulleft, "        ASL A\n") == 1);

    ASSERT(range_has(mulleft, mullong, "~MUL16"));
    ASSERT(count_line_range(mulleft, mullong, "        ASL A\n") == 0);

    ASSERT(range_has(mullong, end, "~MUL32"));
    ASSERT(count_line_range(mullong, end, "        ASL A\n") == 0);

    free(asm_out);
    cg_builder_free(b);
    return 1;
}

/* Unsigned divide by a one-bit constant is a logical right shift.
 * The remainder is the low bits. Divide by zero stays the call:
 * that call records the divide-by-zero result. A signed divide
 * stays the call too, because a right shift rounds away from zero. */
static int test_emit_const_div(void) {
    cg_config_t cfg = CG_CONFIG_DEFAULT;
    cfg.native_peephole = false;
    cfg.opt_level = 0;
    cg_builder_t *b = cg_builder_create(&cfg);
    ASSERT(b != NULL);

    cg_begin_function(b, "div8", 2, 0);
    cg_emit_load_local(b, 1, CG_TYPE_UWORD);
    cg_emit_ldc_word(b, 8);
    cg_emit_binop(b, PC_UDI, CG_TYPE_UWORD);
    cg_emit_return(b, CG_TYPE_UWORD);
    cg_end_function(b);

    cg_begin_function(b, "div1", 2, 0);
    cg_emit_load_local(b, 1, CG_TYPE_UWORD);
    cg_emit_ldc_word(b, 1);
    cg_emit_binop(b, PC_UDI, CG_TYPE_UWORD);
    cg_emit_return(b, CG_TYPE_UWORD);
    cg_end_function(b);

    cg_begin_function(b, "divhi", 2, 0);
    cg_emit_load_local(b, 1, CG_TYPE_UWORD);
    cg_emit_ldc_word(b, (int16_t)0x8000);
    cg_emit_binop(b, PC_UDI, CG_TYPE_UWORD);
    cg_emit_return(b, CG_TYPE_UWORD);
    cg_end_function(b);

    cg_begin_function(b, "div3", 2, 0);
    cg_emit_load_local(b, 1, CG_TYPE_UWORD);
    cg_emit_ldc_word(b, 3);
    cg_emit_binop(b, PC_UDI, CG_TYPE_UWORD);
    cg_emit_return(b, CG_TYPE_UWORD);
    cg_end_function(b);

    cg_begin_function(b, "div0", 2, 0);
    cg_emit_load_local(b, 1, CG_TYPE_UWORD);
    cg_emit_ldc_word(b, 0);
    cg_emit_binop(b, PC_UDI, CG_TYPE_UWORD);
    cg_emit_return(b, CG_TYPE_UWORD);
    cg_end_function(b);

    cg_begin_function(b, "divleft", 2, 0);
    cg_emit_ldc_word(b, 8);
    cg_emit_load_local(b, 1, CG_TYPE_UWORD);
    cg_emit_binop(b, PC_UDI, CG_TYPE_UWORD);
    cg_emit_return(b, CG_TYPE_UWORD);
    cg_end_function(b);

    cg_begin_function(b, "divsgn", 2, 0);
    cg_emit_load_local(b, 1, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 8);
    cg_emit_binop(b, PC_DVI, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    cg_begin_function(b, "mod8", 2, 0);
    cg_emit_load_local(b, 1, CG_TYPE_UWORD);
    cg_emit_ldc_word(b, 8);
    cg_emit_binop(b, PC_UIM, CG_TYPE_UWORD);
    cg_emit_return(b, CG_TYPE_UWORD);
    cg_end_function(b);

    cg_begin_function(b, "mod1", 2, 0);
    cg_emit_load_local(b, 1, CG_TYPE_UWORD);
    cg_emit_ldc_word(b, 1);
    cg_emit_binop(b, PC_UIM, CG_TYPE_UWORD);
    cg_emit_return(b, CG_TYPE_UWORD);
    cg_end_function(b);

    cg_begin_function(b, "mod3", 2, 0);
    cg_emit_load_local(b, 1, CG_TYPE_UWORD);
    cg_emit_ldc_word(b, 3);
    cg_emit_binop(b, PC_UIM, CG_TYPE_UWORD);
    cg_emit_return(b, CG_TYPE_UWORD);
    cg_end_function(b);

    cg_begin_function(b, "modsgn", 2, 0);
    cg_emit_load_local(b, 1, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 8);
    cg_emit_binop(b, PC_MOD, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    cg_begin_function(b, "divlong", 0, 0);
    cg_emit_ldc_word(b, 8);
    cg_emit_binop(b, PC_UDL, CG_TYPE_ULONG);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    char *asm_out = generate_to_string(b);
    ASSERT(asm_out != NULL);
    char *div8 = strstr(asm_out, "Function: div8");
    char *div1 = strstr(asm_out, "Function: div1");
    char *divhi = strstr(asm_out, "Function: divhi");
    char *div3 = strstr(asm_out, "Function: div3");
    char *div0 = strstr(asm_out, "Function: div0");
    char *divleft = strstr(asm_out, "Function: divleft");
    char *divsgn = strstr(asm_out, "Function: divsgn");
    char *mod8 = strstr(asm_out, "Function: mod8");
    char *mod1 = strstr(asm_out, "Function: mod1");
    char *mod3 = strstr(asm_out, "Function: mod3");
    char *modsgn = strstr(asm_out, "Function: modsgn");
    char *divlong = strstr(asm_out, "Function: divlong");
    char *end = asm_out + strlen(asm_out);
    ASSERT(div8 && div1 && divhi && div3 && div0 && divleft && divsgn &&
           mod8 && mod1 && mod3 && modsgn && divlong);
    ASSERT(div8 < div1 && div1 < divhi && divhi < div3 && div3 < div0 &&
           div0 < divleft && divleft < divsgn && divsgn < mod8 &&
           mod8 < mod1 && mod1 < mod3 && mod3 < modsgn && modsgn < divlong);

    ASSERT(count_line_range(div8, div1, "        LSR A\n") == 3);
    ASSERT(!range_has(div8, div1, "~UDIV16"));

    ASSERT(count_line_range(div1, divhi, "        LSR A\n") == 0);
    ASSERT(!range_has(div1, divhi, "~UDIV16"));

    ASSERT(count_line_range(divhi, div3, "        LSR A\n") == 15);
    ASSERT(!range_has(divhi, div3, "~UDIV16"));

    /* Wave 4c: unsigned / 3 routes to exact reciprocal ~UDIVMOD3_16. */
    ASSERT(range_has(div3, div0, "~UDIVMOD3_16"));
    ASSERT(!range_has(div3, div0, "~UDIV16"));
    ASSERT(count_line_range(div3, div0, "        LSR A\n") == 0);

    ASSERT(range_has(div0, divleft, "~UDIV16"));
    ASSERT(count_line_range(div0, divleft, "        LSR A\n") == 0);

    ASSERT(range_has(divleft, divsgn, "~UDIV16"));
    ASSERT(count_line_range(divleft, divsgn, "        LSR A\n") == 0);

    ASSERT(range_has(divsgn, mod8, "        BPL _SDV"));
    ASSERT(count_line_range(divsgn, mod8, "        ROR A\n") == 3);
    ASSERT(count_line_range(divsgn, mod8, "        LSR A\n") == 0);
    ASSERT(!range_has(divsgn, mod8, "~DIV16"));

    ASSERT(range_has(mod8, mod1,
        "        LDA 1,S\n"
        "        AND #$0007\n"
        "        STA 1,S\n"));
    ASSERT(!range_has(mod8, mod1, "~UMOD16"));

    ASSERT(range_has(mod1, mod3,
        "        LDA 1,S\n"
        "        AND #$0000\n"
        "        STA 1,S\n"));
    ASSERT(!range_has(mod1, mod3, "~UMOD16"));

    /* Wave 4c: unsigned % 3 routes to exact reciprocal ~UMOD3_16. */
    ASSERT(range_has(mod3, modsgn, "~UMOD3_16"));
    ASSERT(!range_has(mod3, modsgn, "~UMOD16"));
    ASSERT(!range_has(mod3, modsgn, "AND #"));

    /* Wave 4e: signed % 8 inlines as sign-preserving mask. */
    ASSERT(!range_has(modsgn, divlong, "~MOD16"));
    ASSERT(range_has(modsgn, divlong, "AND #"));

    ASSERT(range_has(divlong, end, "~UDIV32"));
    ASSERT(count_line_range(divlong, end, "        LSR A\n") == 0);

    free(asm_out);
    cg_builder_free(b);
    return 1;
}

/* A signed divide by a positive power of two adds the low mask when
 * the dividend is negative, then shifts right. That rounds toward
 * zero. An arithmetic shift alone rounds the other way. Divide by
 * one is already the word. The sign bit, zero, a multi-bit divisor,
 * a divisor on the left, a signed remainder, and a 32-bit divide
 * stay the call. */
static int test_emit_const_sdiv(void) {
    cg_config_t cfg = CG_CONFIG_DEFAULT;
    cfg.native_peephole = false;
    cfg.opt_level = 0;
    cg_builder_t *b = cg_builder_create(&cfg);
    ASSERT(b != NULL);

    cg_begin_function(b, "sdiv8", 2, 0);
    cg_emit_load_local(b, 1, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 8);
    cg_emit_binop(b, PC_DVI, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    cg_begin_function(b, "sdiv1", 2, 0);
    cg_emit_load_local(b, 1, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 1);
    cg_emit_binop(b, PC_DVI, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    cg_begin_function(b, "sdiv2", 2, 0);
    cg_emit_load_local(b, 1, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 2);
    cg_emit_binop(b, PC_DVI, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    cg_begin_function(b, "sdivbig", 2, 0);
    cg_emit_load_local(b, 1, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 16384);
    cg_emit_binop(b, PC_DVI, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    cg_begin_function(b, "sdivmin", 2, 0);
    cg_emit_load_local(b, 1, CG_TYPE_WORD);
    cg_emit_ldc_word(b, (int16_t)0x8000);
    cg_emit_binop(b, PC_DVI, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    cg_begin_function(b, "sdiv3", 2, 0);
    cg_emit_load_local(b, 1, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 3);
    cg_emit_binop(b, PC_DVI, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    cg_begin_function(b, "sdiv0", 2, 0);
    cg_emit_load_local(b, 1, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 0);
    cg_emit_binop(b, PC_DVI, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    cg_begin_function(b, "sdivleft", 2, 0);
    cg_emit_ldc_word(b, 8);
    cg_emit_load_local(b, 1, CG_TYPE_WORD);
    cg_emit_binop(b, PC_DVI, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    cg_begin_function(b, "sdivneg", 2, 0);
    cg_emit_load_local(b, 1, CG_TYPE_WORD);
    cg_emit_ldc_word(b, -2);
    cg_emit_binop(b, PC_DVI, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    cg_begin_function(b, "sdivmod", 2, 0);
    cg_emit_load_local(b, 1, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 8);
    cg_emit_binop(b, PC_MOD, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    cg_begin_function(b, "sdivlong", 0, 0);
    cg_emit_ldc_word(b, 8);
    cg_emit_binop(b, PC_DVL, CG_TYPE_LONG);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    char *asm_out = generate_to_string(b);
    ASSERT(asm_out != NULL);
    char *sdiv8 = strstr(asm_out, "Function: sdiv8");
    char *sdiv1 = strstr(asm_out, "Function: sdiv1");
    char *sdiv2 = strstr(asm_out, "Function: sdiv2");
    char *sdivbig = strstr(asm_out, "Function: sdivbig");
    char *sdivmin = strstr(asm_out, "Function: sdivmin");
    char *sdiv3 = strstr(asm_out, "Function: sdiv3");
    char *sdiv0 = strstr(asm_out, "Function: sdiv0");
    char *sdivleft = strstr(asm_out, "Function: sdivleft");
    char *sdivneg = strstr(asm_out, "Function: sdivneg");
    char *sdivmod = strstr(asm_out, "Function: sdivmod");
    char *sdivlong = strstr(asm_out, "Function: sdivlong");
    char *end = asm_out + strlen(asm_out);
    ASSERT(sdiv8 && sdiv1 && sdiv2 && sdivbig && sdivmin && sdiv3 &&
           sdiv0 && sdivleft && sdivneg && sdivmod && sdivlong);
    ASSERT(sdiv8 < sdiv1 && sdiv1 < sdiv2 && sdiv2 < sdivbig &&
           sdivbig < sdivmin && sdivmin < sdiv3 && sdiv3 < sdiv0 &&
           sdiv0 < sdivleft && sdivleft < sdivneg && sdivneg < sdivmod &&
           sdivmod < sdivlong);

    ASSERT(range_has(sdiv8, sdiv1, "        BPL _SDV"));
    ASSERT(range_has(sdiv8, sdiv1, "        ADC #$0007\n"));
    ASSERT(count_line_range(sdiv8, sdiv1, "        CMP #$8000\n") == 3);
    ASSERT(count_line_range(sdiv8, sdiv1, "        ROR A\n") == 3);
    ASSERT(!range_has(sdiv8, sdiv1, "~DIV16"));

    ASSERT(count_line_range(sdiv1, sdiv2, "        ROR A\n") == 0);
    ASSERT(!range_has(sdiv1, sdiv2, "        BPL _SDV"));
    ASSERT(!range_has(sdiv1, sdiv2, "~DIV16"));

    ASSERT(range_has(sdiv2, sdivbig, "        ADC #$0001\n"));
    ASSERT(count_line_range(sdiv2, sdivbig, "        ROR A\n") == 1);
    ASSERT(!range_has(sdiv2, sdivbig, "~DIV16"));

    ASSERT(range_has(sdivbig, sdivmin, "        ADC #$3FFF\n"));
    ASSERT(count_line_range(sdivbig, sdivmin, "        ROR A\n") == 14);
    ASSERT(!range_has(sdivbig, sdivmin, "~DIV16"));

    ASSERT(range_has(sdivmin, sdiv3, "~DIV16"));
    ASSERT(count_line_range(sdivmin, sdiv3, "        ROR A\n") == 0);

    /* Wave 4e: signed / 3 routes to ~SDIVMOD3_16. */
    ASSERT(range_has(sdiv3, sdiv0, "~SDIVMOD3_16"));
    ASSERT(!range_has(sdiv3, sdiv0, "~DIV16"));
    ASSERT(count_line_range(sdiv3, sdiv0, "        ROR A\n") == 0);

    ASSERT(range_has(sdiv0, sdivleft, "~DIV16"));
    ASSERT(count_line_range(sdiv0, sdivleft, "        ROR A\n") == 0);

    ASSERT(range_has(sdivleft, sdivneg, "~DIV16"));
    ASSERT(count_line_range(sdivleft, sdivneg, "        ROR A\n") == 0);

    ASSERT(range_has(sdivneg, sdivmod, "~DIV16"));
    ASSERT(count_line_range(sdivneg, sdivmod, "        ROR A\n") == 0);

    /* Wave 4e: signed 16-bit % 8 and signed 32-bit / 8 both inline. */
    ASSERT(!range_has(sdivmod, sdivlong, "~MOD16"));
    ASSERT(count_line_range(sdivmod, sdivlong, "        ROR A\n") == 0);

    ASSERT(range_has(sdivlong, end, "~DIV32"));
    ASSERT(count_line_range(sdivlong, end, "        ROR A\n") == 0);

    free(asm_out);
    cg_builder_free(b);
    return 1;
}

/* ++ and -- of a direct cell are INC or DEC. A byte is one byte,
 * so the neighbor stays. A kept prefix reloads the cell. A kept
 * postfix leaves the old word. An offset past 255, a step other
 * than one, a long, a different cell, and a far global stay the
 * address sequence: INC has no long form. */
static int test_emit_direct_rmw(void) {
    cg_config_t cfg = CG_CONFIG_DEFAULT;
    cfg.native_peephole = false;
    cfg.opt_level = 0;
    cg_builder_t *b = cg_builder_create(&cfg);
    ASSERT(b != NULL);
    cg_decl_global(b, "gw", CG_TYPE_WORD, 2);
    cg_decl_global(b, "gf", CG_TYPE_WORD, 2);

    cg_begin_function(b, "incw", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 16, CG_TYPE_WORD);
    cg_emit_inc(b, 1, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "decw", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 16, CG_TYPE_WORD);
    cg_emit_dec(b, 1, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "incb", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 16, CG_TYPE_BYTE);
    cg_emit_inc(b, 1, CG_TYPE_BYTE);
    cg_emit_store_indirect(b, CG_TYPE_BYTE);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "incpost", 0, 0);
    cg_emit_load_local(b, 16, CG_TYPE_WORD);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 16, CG_TYPE_WORD);
    cg_emit_inc(b, 1, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    cg_begin_function(b, "incpre", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 16, CG_TYPE_WORD);
    cg_emit_inc(b, 1, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_load_local(b, 16, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    cg_begin_function(b, "incwide", 0, 0);
    cg_emit_addr_local(b, 300);
    cg_emit_load_local(b, 300, CG_TYPE_WORD);
    cg_emit_inc(b, 1, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "incstep", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 16, CG_TYPE_WORD);
    cg_emit_inc(b, 2, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "inclong", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 16, CG_TYPE_LONG);
    cg_emit_inc(b, 1, CG_TYPE_LONG);
    cg_emit_store_indirect(b, CG_TYPE_LONG);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "incmix", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 18, CG_TYPE_WORD);
    cg_emit_inc(b, 1, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "incg", 0, 0);
    cg_emit_addr_global(b, "gw");
    cg_emit_load_global(b, "gw", CG_TYPE_WORD);
    cg_emit_inc(b, 1, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "incfar", 0, 0);
    cg_emit_addr_global_far(b, "gf");
    cg_emit_load_global_far(b, "gf", CG_TYPE_WORD);
    cg_emit_inc(b, 1, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "incparm", 0, 2);
    cg_emit_addr_param(b, 0);
    cg_emit_load_param(b, 0, CG_TYPE_WORD);
    cg_emit_inc(b, 1, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    char *asm_out = generate_to_string(b);
    ASSERT(asm_out != NULL);
    char *incw = strstr(asm_out, "Function: incw");
    char *decw = strstr(asm_out, "Function: decw");
    char *incb = strstr(asm_out, "Function: incb");
    char *incpost = strstr(asm_out, "Function: incpost");
    char *incpre = strstr(asm_out, "Function: incpre");
    char *incwide = strstr(asm_out, "Function: incwide");
    char *incstep = strstr(asm_out, "Function: incstep");
    char *inclong = strstr(asm_out, "Function: inclong");
    char *incmix = strstr(asm_out, "Function: incmix");
    char *incg = strstr(asm_out, "Function: incg");
    char *incfar = strstr(asm_out, "Function: incfar");
    char *incparm = strstr(asm_out, "Function: incparm");
    char *end = asm_out + strlen(asm_out);
    ASSERT(incw && decw && incb && incpost && incpre && incwide &&
           incstep && inclong && incmix && incg && incfar && incparm);
    ASSERT(incw < decw && decw < incb && incb < incpost &&
           incpost < incpre && incpre < incwide && incwide < incstep &&
           incstep < inclong && inclong < incmix && incmix < incg &&
           incg < incfar && incfar < incparm);

    ASSERT(range_has(incw, decw, "        INC 16\n"));
    ASSERT(!range_has(incw, decw, "STA [$02]"));
    ASSERT(!range_has(incw, decw, "        PEI 16\n"));

    ASSERT(range_has(decw, incb, "        DEC 16\n"));
    ASSERT(!range_has(decw, incb, "STA [$02]"));

    ASSERT(range_has(incb, incpost,
        "        SEP #$20\n"
        "        INC 16\n"
        "        REP #$20\n"));
    ASSERT(!range_has(incb, incpost, "STA [$02]"));

    ASSERT(count_line_range(incpost, incpre, "        PEI 16\n") == 1);
    ASSERT(range_has(incpost, incpre, "        INC 16\n"));
    ASSERT(!range_has(incpost, incpre, "STA [$02]"));

    ASSERT(count_line_range(incpre, incwide, "        PEI 16\n") == 0);
    ASSERT(range_has(incpre, incwide,
        "        LDA 16\n"
        "        TAY\n"));
    ASSERT(!range_has(incpre, incwide, "        PLA\n"));
    ASSERT(range_has(incpre, incwide, "        INC 16\n"));
    ASSERT(!range_has(incpre, incwide, "STA [$02]"));

    /* CG-04: a store through the local's address is a store to its slot. */
    ASSERT(!range_has(incwide, incstep, "STA [$02]"));
    ASSERT(!range_has(incwide, incstep, "TDC"));
    ASSERT(!range_has(incwide, incstep, "        INC "));

    ASSERT(range_has(incstep, inclong, "        ADC #$0002\n"));
    ASSERT(!range_has(incstep, inclong, "        INC "));

    ASSERT(range_has(inclong, incmix, "        ADC #$0001\n"));
    ASSERT(!range_has(inclong, incmix, "        INC "));

    /* CG-04: a store through the local's address is a store to its slot. */
    ASSERT(!range_has(incmix, incg, "STA [$02]"));
    ASSERT(!range_has(incmix, incg, "TDC"));
    ASSERT(!range_has(incmix, incg, "        INC "));

    ASSERT(range_has(incg, incfar, "        INC gw\n"));
    ASSERT(!range_has(incg, incfar, "STA [$02]"));

    ASSERT(range_has(incfar, incparm, "LDA >gf"));
    ASSERT(!range_has(incfar, incparm, "        INC "));

    ASSERT(range_has(incparm, end, "        INC 4\n"));
    ASSERT(!range_has(incparm, end, "STA [$02]"));

    free(asm_out);
    cg_builder_free(b);
    return 1;
}

/* A direct cell updated by a constant is that update in place.
 * Add one and subtract one are INC and DEC. A negated constant
 * is the wrapped immediate. A kept result reloads the cell.
 * A wide offset uses the frame pointer. A different cell is
 * that cell plus the immediate, stored to the destination.
 * A long and a far global stay the address sequence. */
static int test_emit_cell_alu(void) {
    cg_config_t cfg = CG_CONFIG_DEFAULT;
    cfg.native_peephole = false;
    cfg.opt_level = 0;
    cg_builder_t *b = cg_builder_create(&cfg);
    ASSERT(b != NULL);
    cg_decl_global(b, "gau", CG_TYPE_WORD, 2);
    cg_decl_global(b, "gaf", CG_TYPE_WORD, 2);

    cg_begin_function(b, "aluadd", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 16, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 5);
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "alusub", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 16, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 3);
    cg_emit_binop(b, PC_SBI, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "aluand", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 16, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 0x0FF0);
    cg_emit_binop(b, PC_BAD, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "aluor", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 16, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 2);
    cg_emit_binop(b, PC_BIO, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "aluxor", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 16, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 1);
    cg_emit_binop(b, PC_BXR, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "aluinc", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 16, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 1);
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "aludec", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 16, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 1);
    cg_emit_binop(b, PC_SBI, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "alum1", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 16, CG_TYPE_WORD);
    cg_emit_ldc_word(b, -1);
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "aluneg", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 16, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 5);
    cg_emit_unop(b, PC_NGI, CG_TYPE_WORD);
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "alukept", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 16, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 5);
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_load_local(b, 16, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    cg_begin_function(b, "aluwide", 0, 0);
    cg_emit_addr_local(b, 300);
    cg_emit_load_local(b, 300, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 5);
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "alumix", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 18, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 5);
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "alulong", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 16, CG_TYPE_LONG);
    cg_emit_ldc_word(b, 5);
    cg_emit_binop(b, PC_ADL, CG_TYPE_LONG);
    cg_emit_store_indirect(b, CG_TYPE_LONG);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "alug", 0, 0);
    cg_emit_addr_global(b, "gau");
    cg_emit_load_global(b, "gau", CG_TYPE_WORD);
    cg_emit_ldc_word(b, 5);
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "alufar", 0, 0);
    cg_emit_addr_global_far(b, "gaf");
    cg_emit_load_global_far(b, "gaf", CG_TYPE_WORD);
    cg_emit_ldc_word(b, 5);
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "aluparm", 0, 2);
    cg_emit_addr_param(b, 0);
    cg_emit_load_param(b, 0, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 5);
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    char *asm_out = generate_to_string(b);
    ASSERT(asm_out != NULL);
    char *aluadd = strstr(asm_out, "Function: aluadd");
    char *alusub = strstr(asm_out, "Function: alusub");
    char *aluand = strstr(asm_out, "Function: aluand");
    char *aluor = strstr(asm_out, "Function: aluor");
    char *aluxor = strstr(asm_out, "Function: aluxor");
    char *aluinc = strstr(asm_out, "Function: aluinc");
    char *aludec = strstr(asm_out, "Function: aludec");
    char *alum1 = strstr(asm_out, "Function: alum1");
    char *aluneg = strstr(asm_out, "Function: aluneg");
    char *alukept = strstr(asm_out, "Function: alukept");
    char *aluwide = strstr(asm_out, "Function: aluwide");
    char *alumix = strstr(asm_out, "Function: alumix");
    char *alulong = strstr(asm_out, "Function: alulong");
    char *alug = strstr(asm_out, "Function: alug");
    char *alufar = strstr(asm_out, "Function: alufar");
    char *aluparm = strstr(asm_out, "Function: aluparm");
    char *end = asm_out + strlen(asm_out);
    ASSERT(aluadd && alusub && aluand && aluor && aluxor && aluinc &&
           aludec && alum1 && aluneg && alukept && aluwide && alumix &&
           alulong && alug && alufar && aluparm);
    ASSERT(aluadd < alusub && alusub < aluand && aluand < aluor &&
           aluor < aluxor && aluxor < aluinc && aluinc < aludec &&
           aludec < alum1 && alum1 < aluneg && aluneg < alukept &&
           alukept < aluwide && aluwide < alumix && alumix < alulong &&
           alulong < alug && alug < alufar && alufar < aluparm);

    ASSERT(range_has(aluadd, alusub,
        "        LDA 16\n"
        "        CLC\n"
        "        ADC #$0005\n"
        "        STA 16\n"));
    ASSERT(!range_has(aluadd, alusub, "STA [$02]"));

    ASSERT(range_has(alusub, aluand,
        "        LDA 16\n"
        "        SEC\n"
        "        SBC #$0003\n"
        "        STA 16\n"));

    ASSERT(range_has(aluand, aluor,
        "        LDA 16\n"
        "        AND #$0FF0\n"
        "        STA 16\n"));

    ASSERT(range_has(aluor, aluxor,
        "        LDA 16\n"
        "        ORA #$0002\n"
        "        STA 16\n"));

    ASSERT(range_has(aluxor, aluinc,
        "        LDA 16\n"
        "        EOR #$0001\n"
        "        STA 16\n"));

    ASSERT(range_has(aluinc, aludec, "        INC 16\n"));
    ASSERT(!range_has(aluinc, aludec, "ADC #$0001"));

    ASSERT(range_has(aludec, alum1, "        DEC 16\n"));
    ASSERT(!range_has(aludec, alum1, "SBC #$0001"));

    ASSERT(range_has(alum1, aluneg, "        DEC 16\n"));
    ASSERT(!range_has(alum1, aluneg, "ADC #$FFFF"));

    ASSERT(range_has(aluneg, alukept, "        ADC #$FFFB\n"));
    ASSERT(!range_has(aluneg, alukept, "        INA\n"));

    ASSERT(count_line_range(alukept, aluwide, "        PEI 16\n") == 0);
    ASSERT(range_has(alukept, aluwide,
        "        LDA 16\n"
        "        TAY\n"));
    ASSERT(!range_has(alukept, aluwide, "        PLA\n"));
    ASSERT(range_has(alukept, aluwide, "        ADC #$0005\n"));
    ASSERT(range_has(alukept, aluwide, "        STA 16\n"));

    ASSERT(range_has(aluwide, alumix, "        LDY #$012C\n"));
    ASSERT(range_has(aluwide, alumix, "        ADC #$0005\n"));
    ASSERT(range_has(aluwide, alumix, "        STA [$0C],Y\n"));
    ASSERT(!range_has(aluwide, alumix, "STA [$02]"));

    ASSERT(range_has(alumix, alulong,
        "        LDA 18\n"
        "        CLC\n"
        "        ADC #$0005\n"
        "        STA 16\n"));
    ASSERT(!range_has(alumix, alulong, "STA [$02]"));

    ASSERT(range_has(alulong, alug, "        TDC\n"));
    ASSERT(!range_has(alulong, alug, "        STA 16\n"));

    ASSERT(range_has(alug, alufar,
        "        LDA gau\n"
        "        CLC\n"
        "        ADC #$0005\n"
        "        STA gau\n"));

    ASSERT(range_has(alufar, aluparm, "LDA >gaf"));
    ASSERT(!range_has(alufar, aluparm, "        STA gaf\n"));

    ASSERT(range_has(aluparm, end,
        "        LDA 4\n"
        "        CLC\n"
        "        ADC #$0005\n"
        "        STA 4\n"));

    free(asm_out);
    cg_builder_free(b);
    return 1;
}

/* A direct word shifted by a constant is that shift of the cell.
 * The count is masked to four bits, the same rule as ~SHL16.
 * One logical shift is ASL or LSR. An arithmetic shift and a
 * longer count load the word, shift A, and store it once.
 * A word-to-word convert of the count changes no bits. A
 * variable count, a byte, and a long stay the address sequence.
 * A different cell is LDA of the source, the shift of A, and STA
 * of the destination. One logical bit of the same near cell is
 * ASL or LSR of that cell. A far cell has no memory shift, so
 * that bit uses A. */
static int test_emit_cell_shift(void) {
    cg_config_t cfg = CG_CONFIG_DEFAULT;
    cfg.native_peephole = false;
    cfg.opt_level = 0;
    cg_builder_t *b = cg_builder_create(&cfg);
    ASSERT(b != NULL);
    cg_decl_global(b, "gsh", CG_TYPE_WORD, 2);
    cg_decl_global(b, "gsf", CG_TYPE_WORD, 2);

    cg_begin_function(b, "shl3", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 16, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 3);
    cg_emit_binop(b, PC_SHL, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "shl1", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 16, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 1);
    cg_emit_binop(b, PC_SHL, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "shr1", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 16, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 1);
    cg_emit_binop(b, PC_SHR, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "asr1", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 16, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 1);
    cg_emit_binop(b, PC_ASR, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "asr3", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 16, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 3);
    cg_emit_binop(b, PC_ASR, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "sh0", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 16, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 0);
    cg_emit_binop(b, PC_SHL, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "sh16", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 16, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 16);
    cg_emit_binop(b, PC_SHL, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "sh19", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 16, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 19);
    cg_emit_binop(b, PC_SHL, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "shneg", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 16, CG_TYPE_WORD);
    cg_emit_ldc_word(b, -1);
    cg_emit_binop(b, PC_SHL, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "shfold", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 16, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 3);
    cg_emit_unop(b, PC_NGI, CG_TYPE_WORD);
    cg_emit_binop(b, PC_SHL, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "shcnv", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 16, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 1);
    cg_emit_convert(b, CG_TYPE_WORD, CG_TYPE_UWORD);
    cg_emit_binop(b, PC_SHR, CG_TYPE_UWORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "shkept", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 16, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 3);
    cg_emit_binop(b, PC_SHL, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_load_local(b, 16, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    cg_begin_function(b, "shwide", 0, 0);
    cg_emit_addr_local(b, 300);
    cg_emit_load_local(b, 300, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 1);
    cg_emit_binop(b, PC_SHL, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "shmix", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 18, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 1);
    cg_emit_binop(b, PC_SHL, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "shlong", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 16, CG_TYPE_LONG);
    cg_emit_ldc_word(b, 1);
    cg_emit_binop(b, PC_SLL, CG_TYPE_LONG);
    cg_emit_store_indirect(b, CG_TYPE_LONG);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "shvar", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 16, CG_TYPE_WORD);
    cg_emit_load_local(b, 18, CG_TYPE_WORD);
    cg_emit_binop(b, PC_SHL, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "shbyte", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 16, CG_TYPE_UBYTE);
    cg_emit_ldc_word(b, 1);
    cg_emit_binop(b, PC_SHL, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_UBYTE);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "shg", 0, 0);
    cg_emit_addr_global(b, "gsh");
    cg_emit_load_global(b, "gsh", CG_TYPE_WORD);
    cg_emit_ldc_word(b, 3);
    cg_emit_binop(b, PC_SHL, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "shg1", 0, 0);
    cg_emit_addr_global(b, "gsh");
    cg_emit_load_global(b, "gsh", CG_TYPE_WORD);
    cg_emit_ldc_word(b, 1);
    cg_emit_binop(b, PC_SHL, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "shfar", 0, 0);
    cg_emit_addr_global_far(b, "gsf");
    cg_emit_load_global_far(b, "gsf", CG_TYPE_WORD);
    cg_emit_ldc_word(b, 1);
    cg_emit_binop(b, PC_SHL, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "shparm", 0, 2);
    cg_emit_addr_param(b, 0);
    cg_emit_load_param(b, 0, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 2);
    cg_emit_binop(b, PC_SHL, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    char *asm_out = generate_to_string(b);
    ASSERT(asm_out != NULL);
    char *shl3 = strstr(asm_out, "Function: shl3");
    char *shl1 = strstr(asm_out, "Function: shl1");
    char *shr1 = strstr(asm_out, "Function: shr1");
    char *asr1 = strstr(asm_out, "Function: asr1");
    char *asr3 = strstr(asm_out, "Function: asr3");
    char *sh0 = strstr(asm_out, "Function: sh0");
    char *sh16 = strstr(asm_out, "Function: sh16");
    char *sh19 = strstr(asm_out, "Function: sh19");
    char *shneg = strstr(asm_out, "Function: shneg");
    char *shfold = strstr(asm_out, "Function: shfold");
    char *shcnv = strstr(asm_out, "Function: shcnv");
    char *shkept = strstr(asm_out, "Function: shkept");
    char *shwide = strstr(asm_out, "Function: shwide");
    char *shmix = strstr(asm_out, "Function: shmix");
    char *shlong = strstr(asm_out, "Function: shlong");
    char *shvar = strstr(asm_out, "Function: shvar");
    char *shbyte = strstr(asm_out, "Function: shbyte");
    char *shg = strstr(asm_out, "Function: shg");
    char *shg1 = strstr(asm_out, "Function: shg1");
    char *shfar = strstr(asm_out, "Function: shfar");
    char *shparm = strstr(asm_out, "Function: shparm");
    char *end = asm_out + strlen(asm_out);
    ASSERT(shl3 && shl1 && shr1 && asr1 && asr3 && sh0 && sh16 && sh19 &&
           shneg && shfold && shcnv && shkept && shwide && shmix && shlong &&
           shvar && shbyte && shg && shg1 && shfar && shparm);
    ASSERT(shl3 < shl1 && shl1 < shr1 && shr1 < asr1 && asr1 < asr3 &&
           asr3 < sh0 && sh0 < sh16 && sh16 < sh19 && sh19 < shneg &&
           shneg < shfold && shfold < shcnv && shcnv < shkept &&
           shkept < shwide && shwide < shmix && shmix < shlong &&
           shlong < shvar && shvar < shbyte && shbyte < shg &&
           shg < shg1 && shg1 < shfar && shfar < shparm);

    ASSERT(range_has(shl3, shl1,
        "        LDA 16\n"
        "        ASL A\n"
        "        ASL A\n"
        "        ASL A\n"
        "        STA 16\n"));
    ASSERT(!range_has(shl3, shl1, "STA [$02]"));
    ASSERT(count_line_range(shl3, shl1, "        ASL A\n") == 3);

    ASSERT(range_has(shl1, shr1, "        ASL 16\n"));
    ASSERT(count_line_range(shl1, shr1, "        ASL A\n") == 0);
    ASSERT(!range_has(shl1, shr1, "STA [$02]"));

    ASSERT(range_has(shr1, asr1, "        LSR 16\n"));
    ASSERT(!range_has(shr1, asr1, "STA [$02]"));

    ASSERT(range_has(asr1, asr3,
        "        LDA 16\n"
        "        CMP #$8000\n"
        "        ROR A\n"
        "        STA 16\n"));
    ASSERT(!range_has(asr1, asr3, "        LSR 16\n"));

    ASSERT(count_line_range(asr3, sh0, "        CMP #$8000\n") == 3);
    ASSERT(count_line_range(asr3, sh0, "        ROR A\n") == 3);
    ASSERT(range_has(asr3, sh0, "        STA 16\n"));

    ASSERT(range_has(sh0, sh16,
        "        LDA 16\n"
        "        STA 16\n"));
    ASSERT(count_line_range(sh0, sh16, "        ASL A\n") == 0);
    ASSERT(!range_has(sh0, sh16, "STA [$02]"));

    ASSERT(range_has(sh16, sh19,
        "        LDA 16\n"
        "        STA 16\n"));
    ASSERT(count_line_range(sh16, sh19, "        ASL A\n") == 0);

    ASSERT(count_line_range(sh19, shneg, "        ASL A\n") == 3);
    ASSERT(range_has(sh19, shneg, "        STA 16\n"));

    ASSERT(count_line_range(shneg, shfold, "        ASL A\n") == 15);
    ASSERT(!range_has(shneg, shfold, "~SHL16"));

    ASSERT(count_line_range(shfold, shcnv, "        ASL A\n") == 13);
    ASSERT(!range_has(shfold, shcnv, "        INA\n"));

    ASSERT(range_has(shcnv, shkept, "        LSR 16\n"));
    ASSERT(!range_has(shcnv, shkept, "~LSHR16"));

    ASSERT(count_line_range(shkept, shwide, "        PEI 16\n") == 0);
    ASSERT(range_has(shkept, shwide,
        "        LDA 16\n"
        "        TAY\n"));
    ASSERT(!range_has(shkept, shwide, "        PLA\n"));
    ASSERT(count_line_range(shkept, shwide, "        ASL A\n") == 3);
    ASSERT(range_has(shkept, shwide, "        STA 16\n"));

    ASSERT(count_line_range(shwide, shmix, "        LDY #$012C\n") == 2);
    ASSERT(range_has(shwide, shmix, "        ASL A\n"));
    ASSERT(range_has(shwide, shmix, "        STA [$0C],Y\n"));
    ASSERT(!range_has(shwide, shmix, "STA [$02]"));

    ASSERT(range_has(shmix, shlong,
        "        LDA 18\n"
        "        ASL A\n"
        "        STA 16\n"));
    ASSERT(!range_has(shmix, shlong, "STA [$02]"));
    ASSERT(!range_has(shmix, shlong, "        ASL 16\n"));
    ASSERT(!range_has(shmix, shlong, "        ASL 18\n"));

    ASSERT(range_has(shlong, shvar, "        TDC\n"));
    ASSERT(!range_has(shlong, shvar, "        STA 16\n"));

    ASSERT(range_has(shvar, shbyte, "~SHL16"));
    /* CG-04: a store through the local's address is a store to its slot. */
    ASSERT(!range_has(shvar, shbyte, "STA [$02]"));
    ASSERT(!range_has(shvar, shbyte, "TDC"));

    /* CG-04: a store through the local's address is a store to its slot. */
    ASSERT(!range_has(shbyte, shg, "STA [$02]"));
    ASSERT(!range_has(shbyte, shg, "TDC"));
    ASSERT(!range_has(shbyte, shg, "        ASL 16\n"));

    ASSERT(range_has(shg, shg1,
        "        LDA gsh\n"
        "        ASL A\n"
        "        ASL A\n"
        "        ASL A\n"
        "        STA gsh\n"));

    ASSERT(range_has(shg1, shfar, "        ASL gsh\n"));
    ASSERT(count_line_range(shg1, shfar, "        ASL A\n") == 0);

    ASSERT(range_has(shfar, shparm,
        "        LDA >gsf\n"
        "        ASL A\n"
        "        STA >gsf\n"));
    ASSERT(!range_has(shfar, shparm, "STA [$02]"));
    ASSERT(!range_has(shfar, shparm, "        ASL gsf\n"));

    ASSERT(range_has(shparm, end,
        "        LDA 4\n"
        "        ASL A\n"
        "        ASL A\n"
        "        STA 4\n"));

    free(asm_out);
    cg_builder_free(b);
    return 1;
}

/* A word copied from one direct cell to another is LDA and STA.
 * The source may be a local, a parameter, or a global, near or
 * far. A wide offset uses the frame pointer. A byte, a long, a
 * pointer stay the address sequence: a 16-bit copy would
 * touch the next slot. A negated word is that negation, not
 * a copy. */
static int test_emit_cell_copy(void) {
    cg_config_t cfg = CG_CONFIG_DEFAULT;
    cfg.native_peephole = false;
    cfg.opt_level = 0;
    cg_builder_t *b = cg_builder_create(&cfg);
    ASSERT(b != NULL);
    cg_decl_global(b, "gcv", CG_TYPE_WORD, 2);
    cg_decl_global(b, "gcf", CG_TYPE_WORD, 2);

    cg_begin_function(b, "cpyloc", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 18, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "cpysame", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 16, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "cpywide", 0, 0);
    cg_emit_addr_local(b, 300);
    cg_emit_load_local(b, 302, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "cpyfromp", 0, 2);
    cg_emit_addr_local(b, 16);
    cg_emit_load_param(b, 0, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "cpytop", 0, 2);
    cg_emit_addr_param(b, 0);
    cg_emit_load_local(b, 16, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "cpyg", 0, 0);
    cg_emit_addr_global(b, "gcv");
    cg_emit_load_local(b, 16, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "cpyfromg", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_global(b, "gcv", CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "cpyfar", 0, 0);
    cg_emit_addr_global_far(b, "gcf");
    cg_emit_load_local(b, 16, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "cpyfromf", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_global_far(b, "gcf", CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "cpykept", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 18, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_load_local(b, 16, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    cg_begin_function(b, "cpyneg", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 18, CG_TYPE_WORD);
    cg_emit_unop(b, PC_NGI, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "cpybyte", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 18, CG_TYPE_UBYTE);
    cg_emit_store_indirect(b, CG_TYPE_UBYTE);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "cpylong", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 18, CG_TYPE_LONG);
    cg_emit_store_indirect(b, CG_TYPE_LONG);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    char *asm_out = generate_to_string(b);
    ASSERT(asm_out != NULL);
    char *cpyloc = strstr(asm_out, "Function: cpyloc");
    char *cpysame = strstr(asm_out, "Function: cpysame");
    char *cpywide = strstr(asm_out, "Function: cpywide");
    char *cpyfromp = strstr(asm_out, "Function: cpyfromp");
    char *cpytop = strstr(asm_out, "Function: cpytop");
    char *cpyg = strstr(asm_out, "Function: cpyg");
    char *cpyfromg = strstr(asm_out, "Function: cpyfromg");
    char *cpyfar = strstr(asm_out, "Function: cpyfar");
    char *cpyfromf = strstr(asm_out, "Function: cpyfromf");
    char *cpykept = strstr(asm_out, "Function: cpykept");
    char *cpyneg = strstr(asm_out, "Function: cpyneg");
    char *cpybyte = strstr(asm_out, "Function: cpybyte");
    char *cpylong = strstr(asm_out, "Function: cpylong");
    char *end = asm_out + strlen(asm_out);
    ASSERT(cpyloc && cpysame && cpywide && cpyfromp && cpytop && cpyg &&
           cpyfromg && cpyfar && cpyfromf && cpykept && cpyneg && cpybyte &&
           cpylong);
    ASSERT(cpyloc < cpysame && cpysame < cpywide && cpywide < cpyfromp &&
           cpyfromp < cpytop && cpytop < cpyg && cpyg < cpyfromg &&
           cpyfromg < cpyfar && cpyfar < cpyfromf && cpyfromf < cpykept &&
           cpykept < cpyneg && cpyneg < cpybyte && cpybyte < cpylong);

    ASSERT(range_has(cpyloc, cpysame,
        "        LDA 18\n"
        "        STA 16\n"));
    ASSERT(!range_has(cpyloc, cpysame, "STA [$02]"));
    ASSERT(!range_has(cpyloc, cpysame, "TDC"));

    ASSERT(range_has(cpysame, cpywide,
        "        LDA 16\n"
        "        STA 16\n"));
    ASSERT(!range_has(cpysame, cpywide, "STA [$02]"));

    ASSERT(range_has(cpywide, cpyfromp, "        LDY #$012E\n"));
    ASSERT(range_has(cpywide, cpyfromp, "        LDA [$0C],Y\n"));
    ASSERT(range_has(cpywide, cpyfromp, "        LDY #$012C\n"));
    ASSERT(range_has(cpywide, cpyfromp, "        STA [$0C],Y\n"));
    ASSERT(!range_has(cpywide, cpyfromp, "STA [$02]"));
    ASSERT(!range_has(cpywide, cpyfromp, "TDC"));

    ASSERT(range_has(cpyfromp, cpytop,
        "        LDA 4\n"
        "        STA 16\n"));
    ASSERT(!range_has(cpyfromp, cpytop, "STA [$02]"));

    ASSERT(range_has(cpytop, cpyg,
        "        LDA 16\n"
        "        STA 4\n"));
    ASSERT(!range_has(cpytop, cpyg, "STA [$02]"));

    ASSERT(range_has(cpyg, cpyfromg,
        "        LDA 16\n"
        "        STA gcv\n"));
    ASSERT(!range_has(cpyg, cpyfromg, "STA [$02]"));

    ASSERT(range_has(cpyfromg, cpyfar,
        "        LDA gcv\n"
        "        STA 16\n"));

    ASSERT(range_has(cpyfar, cpyfromf,
        "        LDA 16\n"
        "        STA >gcf\n"));
    ASSERT(!range_has(cpyfar, cpyfromf, "STA [$02]"));

    ASSERT(range_has(cpyfromf, cpykept,
        "        LDA >gcf\n"
        "        STA 16\n"));
    ASSERT(!range_has(cpyfromf, cpykept, "STA [$02]"));

    ASSERT(count_line_range(cpykept, cpyneg, "        PEI 16\n") == 0);
    ASSERT(range_has(cpykept, cpyneg,
        "        LDA 16\n"
        "        TAY\n"));
    ASSERT(!range_has(cpykept, cpyneg, "        PLA\n"));
    ASSERT(range_has(cpykept, cpyneg,
        "        LDA 18\n"
        "        STA 16\n"));

    ASSERT(range_has(cpyneg, cpybyte,
        "        LDA 18\n"
        "        EOR #$FFFF\n"
        "        INA\n"
        "        STA 16\n"));
    ASSERT(!range_has(cpyneg, cpybyte, "STA [$02]"));

    ASSERT(range_has(cpybyte, cpylong, "        SEP #$20\n"));
    /* CG-04: a store through the local's address is a store to its slot. */
    ASSERT(!range_has(cpybyte, cpylong, "STA [$02]"));
    ASSERT(!range_has(cpybyte, cpylong, "TDC"));
    ASSERT(range_has(cpybyte, cpylong, "        STA 16\n"));

    /* CG-04: a store through the local's address is a store to its slot. */
    ASSERT(!range_has(cpylong, end, "STA [$02]"));
    ASSERT(!range_has(cpylong, end, "TDC"));
    ASSERT(range_has(cpylong, end, "        STA 16\n"));

    free(asm_out);
    cg_builder_free(b);
    return 1;
}

/* A word op of two direct cells, stored to a direct cell, is LDA,
 * the operation, and STA. Subtract keeps the left cell in A.
 * A word-to-word convert of the right cell changes no bits.
 * A constant on the left stays the address sequence, and so do
 * a constant on the right, a byte, and a long. */
static int test_emit_cell_binop(void) {
    cg_config_t cfg = CG_CONFIG_DEFAULT;
    cfg.native_peephole = false;
    cfg.opt_level = 0;
    cg_builder_t *b = cg_builder_create(&cfg);
    ASSERT(b != NULL);
    cg_decl_global(b, "gbv", CG_TYPE_WORD, 2);
    cg_decl_global(b, "gbw", CG_TYPE_WORD, 2);
    cg_decl_global(b, "gbf", CG_TYPE_WORD, 2);

    cg_begin_function(b, "addloc", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 16, CG_TYPE_WORD);
    cg_emit_load_local(b, 18, CG_TYPE_WORD);
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "subloc", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 16, CG_TYPE_WORD);
    cg_emit_load_local(b, 18, CG_TYPE_WORD);
    cg_emit_binop(b, PC_SBI, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "andloc", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 16, CG_TYPE_WORD);
    cg_emit_load_local(b, 18, CG_TYPE_WORD);
    cg_emit_binop(b, PC_BAD, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "orloc", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 16, CG_TYPE_WORD);
    cg_emit_load_local(b, 18, CG_TYPE_WORD);
    cg_emit_binop(b, PC_BIO, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "xorloc", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 16, CG_TYPE_WORD);
    cg_emit_load_local(b, 18, CG_TYPE_WORD);
    cg_emit_binop(b, PC_BXR, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "sumloc", 0, 0);
    cg_emit_addr_local(b, 20);
    cg_emit_load_local(b, 16, CG_TYPE_WORD);
    cg_emit_load_local(b, 18, CG_TYPE_WORD);
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "diffloc", 0, 0);
    cg_emit_addr_local(b, 20);
    cg_emit_load_local(b, 16, CG_TYPE_WORD);
    cg_emit_load_local(b, 18, CG_TYPE_WORD);
    cg_emit_binop(b, PC_SBI, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "selfadd", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 16, CG_TYPE_WORD);
    cg_emit_load_local(b, 16, CG_TYPE_WORD);
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "addwide", 0, 0);
    cg_emit_addr_local(b, 300);
    cg_emit_load_local(b, 300, CG_TYPE_WORD);
    cg_emit_load_local(b, 302, CG_TYPE_WORD);
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "addparm", 0, 4);
    cg_emit_addr_param(b, 0);
    cg_emit_load_param(b, 0, CG_TYPE_WORD);
    cg_emit_load_param(b, 2, CG_TYPE_WORD);
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "addg", 0, 0);
    cg_emit_addr_global(b, "gbv");
    cg_emit_load_global(b, "gbv", CG_TYPE_WORD);
    cg_emit_load_global(b, "gbw", CG_TYPE_WORD);
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "addfar", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 16, CG_TYPE_WORD);
    cg_emit_load_global_far(b, "gbf", CG_TYPE_WORD);
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "addkept", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 16, CG_TYPE_WORD);
    cg_emit_load_local(b, 18, CG_TYPE_WORD);
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_load_local(b, 16, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    cg_begin_function(b, "orcnv", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 16, CG_TYPE_UWORD);
    cg_emit_load_local(b, 18, CG_TYPE_WORD);
    cg_emit_convert(b, CG_TYPE_WORD, CG_TYPE_UWORD);
    cg_emit_binop(b, PC_BIO, CG_TYPE_UWORD);
    cg_emit_store_indirect(b, CG_TYPE_UWORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "leftk", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_ldc_word(b, 5);
    cg_emit_load_local(b, 18, CG_TYPE_WORD);
    cg_emit_binop(b, PC_SBI, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "rightk", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 18, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 5);
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "addbyte", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 16, CG_TYPE_UBYTE);
    cg_emit_load_local(b, 18, CG_TYPE_UBYTE);
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_UBYTE);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "addlong", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 16, CG_TYPE_LONG);
    cg_emit_load_local(b, 20, CG_TYPE_LONG);
    cg_emit_binop(b, PC_ADL, CG_TYPE_LONG);
    cg_emit_store_indirect(b, CG_TYPE_LONG);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    char *asm_out = generate_to_string(b);
    ASSERT(asm_out != NULL);
    char *addloc = strstr(asm_out, "Function: addloc");
    char *subloc = strstr(asm_out, "Function: subloc");
    char *andloc = strstr(asm_out, "Function: andloc");
    char *orloc = strstr(asm_out, "Function: orloc");
    char *xorloc = strstr(asm_out, "Function: xorloc");
    char *sumloc = strstr(asm_out, "Function: sumloc");
    char *diffloc = strstr(asm_out, "Function: diffloc");
    char *selfadd = strstr(asm_out, "Function: selfadd");
    char *addwide = strstr(asm_out, "Function: addwide");
    char *addparm = strstr(asm_out, "Function: addparm");
    char *addg = strstr(asm_out, "Function: addg");
    char *addfar = strstr(asm_out, "Function: addfar");
    char *addkept = strstr(asm_out, "Function: addkept");
    char *orcnv = strstr(asm_out, "Function: orcnv");
    char *leftk = strstr(asm_out, "Function: leftk");
    char *rightk = strstr(asm_out, "Function: rightk");
    char *addbyte = strstr(asm_out, "Function: addbyte");
    char *addlong = strstr(asm_out, "Function: addlong");
    char *end = asm_out + strlen(asm_out);
    ASSERT(addloc && subloc && andloc && orloc && xorloc && sumloc &&
           diffloc && selfadd && addwide && addparm && addg && addfar &&
           addkept && orcnv && leftk && rightk && addbyte && addlong);
    ASSERT(addloc < subloc && subloc < andloc && andloc < orloc &&
           orloc < xorloc && xorloc < sumloc && sumloc < diffloc &&
           diffloc < selfadd && selfadd < addwide && addwide < addparm &&
           addparm < addg && addg < addfar && addfar < addkept &&
           addkept < orcnv && orcnv < leftk && leftk < rightk &&
           rightk < addbyte && addbyte < addlong);

    ASSERT(range_has(addloc, subloc,
        "        LDA 16\n"
        "        CLC\n"
        "        ADC 18\n"
        "        STA 16\n"));
    ASSERT(!range_has(addloc, subloc, "STA [$02]"));

    ASSERT(range_has(subloc, andloc,
        "        LDA 16\n"
        "        SEC\n"
        "        SBC 18\n"
        "        STA 16\n"));

    ASSERT(range_has(andloc, orloc,
        "        LDA 16\n"
        "        AND 18\n"
        "        STA 16\n"));

    ASSERT(range_has(orloc, xorloc,
        "        LDA 16\n"
        "        ORA 18\n"
        "        STA 16\n"));

    ASSERT(range_has(xorloc, sumloc,
        "        LDA 16\n"
        "        EOR 18\n"
        "        STA 16\n"));

    ASSERT(range_has(sumloc, diffloc,
        "        LDA 16\n"
        "        CLC\n"
        "        ADC 18\n"
        "        STA 20\n"));
    ASSERT(!range_has(sumloc, diffloc, "STA [$02]"));

    ASSERT(range_has(diffloc, selfadd,
        "        LDA 16\n"
        "        SEC\n"
        "        SBC 18\n"
        "        STA 20\n"));

    ASSERT(range_has(selfadd, addwide,
        "        LDA 16\n"
        "        CLC\n"
        "        ADC 16\n"
        "        STA 16\n"));

    ASSERT(range_has(addwide, addparm, "        LDY #$012C\n"));
    ASSERT(range_has(addwide, addparm, "        LDA [$0C],Y\n"));
    ASSERT(range_has(addwide, addparm, "        LDY #$012E\n"));
    ASSERT(range_has(addwide, addparm, "        ADC [$0C],Y\n"));
    ASSERT(range_has(addwide, addparm, "        STA [$0C],Y\n"));
    ASSERT(!range_has(addwide, addparm, "STA [$02]"));

    ASSERT(range_has(addparm, addg,
        "        LDA 4\n"
        "        CLC\n"
        "        ADC 6\n"
        "        STA 4\n"));

    ASSERT(range_has(addg, addfar,
        "        LDA gbv\n"
        "        CLC\n"
        "        ADC gbw\n"
        "        STA gbv\n"));

    ASSERT(range_has(addfar, addkept,
        "        LDA 16\n"
        "        CLC\n"
        "        ADC >gbf\n"
        "        STA 16\n"));
    ASSERT(!range_has(addfar, addkept, "STA [$02]"));

    ASSERT(count_line_range(addkept, orcnv, "        PEI 16\n") == 0);
    ASSERT(range_has(addkept, orcnv,
        "        LDA 16\n"
        "        TAY\n"));
    ASSERT(!range_has(addkept, orcnv, "        PLA\n"));
    ASSERT(range_has(addkept, orcnv, "        ADC 18\n"));
    ASSERT(range_has(addkept, orcnv, "        STA 16\n"));

    ASSERT(range_has(orcnv, leftk,
        "        LDA 16\n"
        "        ORA 18\n"
        "        STA 16\n"));
    ASSERT(!range_has(orcnv, leftk, "STA [$02]"));

    ASSERT(range_has(leftk, rightk,
        "        LDA 18\n"
        "        SEC\n"
        "        SBC #$0005\n"
        "        EOR #$FFFF\n"
        "        INA\n"
        "        STA 16\n"));
    ASSERT(!range_has(leftk, rightk, "STA [$02]"));
    ASSERT(!range_has(leftk, rightk, "        SBC 18\n"));

    ASSERT(range_has(rightk, addbyte,
        "        LDA 18\n"
        "        CLC\n"
        "        ADC #$0005\n"
        "        STA 16\n"));
    ASSERT(!range_has(rightk, addbyte, "STA [$02]"));

    ASSERT(range_has(addbyte, addlong, "        SEP #$20\n"));
    /* CG-04: a store through the local's address is a store to its slot. */
    ASSERT(!range_has(addbyte, addlong, "STA [$02]"));
    ASSERT(!range_has(addbyte, addlong, "TDC"));
    ASSERT(range_has(addbyte, addlong, "        STA 16\n"));

    /* CG-04: a store through the local's address is a store to its slot. */
    ASSERT(!range_has(addlong, end, "STA [$02]"));
    ASSERT(!range_has(addlong, end, "TDC"));
    ASSERT(range_has(addlong, end, "        STA 16\n"));

    free(asm_out);
    cg_builder_free(b);
    return 1;
}

/* A direct word combined with a constant and stored to a direct
 * cell is LDA, the immediate operation, and STA. The constant is
 * the right operand. Adding one to the same cell stays INC.
 * A byte and a long stay the address sequence. */
static int test_emit_cell_kbin(void) {
    cg_config_t cfg = CG_CONFIG_DEFAULT;
    cfg.native_peephole = false;
    cfg.opt_level = 0;
    cg_builder_t *b = cg_builder_create(&cfg);
    ASSERT(b != NULL);
    cg_decl_global(b, "gkv", CG_TYPE_WORD, 2);
    cg_decl_global(b, "gkf", CG_TYPE_WORD, 2);

    cg_begin_function(b, "kadd", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 18, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 5);
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "ksub", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 18, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 3);
    cg_emit_binop(b, PC_SBI, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "kand", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 18, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 0x0FF0);
    cg_emit_binop(b, PC_BAD, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "kor", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 18, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 2);
    cg_emit_binop(b, PC_BIO, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "kxor", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 18, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 1);
    cg_emit_binop(b, PC_BXR, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "kneg", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 18, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 5);
    cg_emit_unop(b, PC_NGI, CG_TYPE_WORD);
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "kcnv", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 18, CG_TYPE_UWORD);
    cg_emit_ldc_word(b, 5);
    cg_emit_convert(b, CG_TYPE_WORD, CG_TYPE_UWORD);
    cg_emit_binop(b, PC_ADI, CG_TYPE_UWORD);
    cg_emit_store_indirect(b, CG_TYPE_UWORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "kwide", 0, 0);
    cg_emit_addr_local(b, 300);
    cg_emit_load_local(b, 302, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 5);
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "kparm", 0, 2);
    cg_emit_addr_param(b, 0);
    cg_emit_load_local(b, 16, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 5);
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "kg", 0, 0);
    cg_emit_addr_global(b, "gkv");
    cg_emit_load_local(b, 16, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 5);
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "kfar", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_global_far(b, "gkf", CG_TYPE_WORD);
    cg_emit_ldc_word(b, 5);
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "kkept", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 18, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 5);
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_load_local(b, 16, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    cg_begin_function(b, "ksame", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 16, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 1);
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "kleft", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_ldc_word(b, 5);
    cg_emit_load_local(b, 18, CG_TYPE_WORD);
    cg_emit_binop(b, PC_SBI, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "kbyte", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 18, CG_TYPE_UBYTE);
    cg_emit_ldc_word(b, 1);
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_UBYTE);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "klong", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 18, CG_TYPE_LONG);
    cg_emit_ldc_word(b, 1);
    cg_emit_binop(b, PC_ADL, CG_TYPE_LONG);
    cg_emit_store_indirect(b, CG_TYPE_LONG);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    char *asm_out = generate_to_string(b);
    ASSERT(asm_out != NULL);
    char *kadd = strstr(asm_out, "Function: kadd");
    char *ksub = strstr(asm_out, "Function: ksub");
    char *kand = strstr(asm_out, "Function: kand");
    char *kor = strstr(asm_out, "Function: kor");
    char *kxor = strstr(asm_out, "Function: kxor");
    char *kneg = strstr(asm_out, "Function: kneg");
    char *kcnv = strstr(asm_out, "Function: kcnv");
    char *kwide = strstr(asm_out, "Function: kwide");
    char *kparm = strstr(asm_out, "Function: kparm");
    char *kg = strstr(asm_out, "Function: kg");
    char *kfar = strstr(asm_out, "Function: kfar");
    char *kkept = strstr(asm_out, "Function: kkept");
    char *ksame = strstr(asm_out, "Function: ksame");
    char *kleft = strstr(asm_out, "Function: kleft");
    char *kbyte = strstr(asm_out, "Function: kbyte");
    char *klong = strstr(asm_out, "Function: klong");
    char *end = asm_out + strlen(asm_out);
    ASSERT(kadd && ksub && kand && kor && kxor && kneg && kcnv && kwide &&
           kparm && kg && kfar && kkept && ksame && kleft && kbyte && klong);
    ASSERT(kadd < ksub && ksub < kand && kand < kor && kor < kxor &&
           kxor < kneg && kneg < kcnv && kcnv < kwide && kwide < kparm &&
           kparm < kg && kg < kfar && kfar < kkept && kkept < ksame &&
           ksame < kleft && kleft < kbyte && kbyte < klong);

    ASSERT(range_has(kadd, ksub,
        "        LDA 18\n"
        "        CLC\n"
        "        ADC #$0005\n"
        "        STA 16\n"));
    ASSERT(!range_has(kadd, ksub, "STA [$02]"));

    ASSERT(range_has(ksub, kand,
        "        LDA 18\n"
        "        SEC\n"
        "        SBC #$0003\n"
        "        STA 16\n"));

    ASSERT(range_has(kand, kor,
        "        LDA 18\n"
        "        AND #$0FF0\n"
        "        STA 16\n"));

    ASSERT(range_has(kor, kxor,
        "        LDA 18\n"
        "        ORA #$0002\n"
        "        STA 16\n"));

    ASSERT(range_has(kxor, kneg,
        "        LDA 18\n"
        "        EOR #$0001\n"
        "        STA 16\n"));

    ASSERT(range_has(kneg, kcnv, "        ADC #$FFFB\n"));
    ASSERT(!range_has(kneg, kcnv, "        INA\n"));
    ASSERT(range_has(kneg, kcnv, "        STA 16\n"));

    ASSERT(range_has(kcnv, kwide,
        "        LDA 18\n"
        "        CLC\n"
        "        ADC #$0005\n"
        "        STA 16\n"));
    ASSERT(!range_has(kcnv, kwide, "STA [$02]"));

    ASSERT(range_has(kwide, kparm, "        LDY #$012E\n"));
    ASSERT(range_has(kwide, kparm, "        LDA [$0C],Y\n"));
    ASSERT(range_has(kwide, kparm, "        ADC #$0005\n"));
    ASSERT(range_has(kwide, kparm, "        LDY #$012C\n"));
    ASSERT(range_has(kwide, kparm, "        STA [$0C],Y\n"));
    ASSERT(!range_has(kwide, kparm, "STA [$02]"));

    ASSERT(range_has(kparm, kg,
        "        LDA 16\n"
        "        CLC\n"
        "        ADC #$0005\n"
        "        STA 4\n"));

    ASSERT(range_has(kg, kfar,
        "        LDA 16\n"
        "        CLC\n"
        "        ADC #$0005\n"
        "        STA gkv\n"));

    ASSERT(range_has(kfar, kkept,
        "        LDA >gkf\n"
        "        CLC\n"
        "        ADC #$0005\n"
        "        STA 16\n"));
    ASSERT(!range_has(kfar, kkept, "STA [$02]"));

    ASSERT(count_line_range(kkept, ksame, "        PEI 16\n") == 0);
    ASSERT(range_has(kkept, ksame,
        "        LDA 16\n"
        "        TAY\n"));
    ASSERT(!range_has(kkept, ksame, "        PLA\n"));
    ASSERT(range_has(kkept, ksame, "        ADC #$0005\n"));
    ASSERT(range_has(kkept, ksame, "        STA 16\n"));

    ASSERT(range_has(ksame, kleft, "        INC 16\n"));
    ASSERT(!range_has(ksame, kleft, "ADC #$0001"));

    ASSERT(range_has(kleft, kbyte,
        "        LDA 18\n"
        "        SEC\n"
        "        SBC #$0005\n"
        "        EOR #$FFFF\n"
        "        INA\n"
        "        STA 16\n"));
    ASSERT(!range_has(kleft, kbyte, "STA [$02]"));
    ASSERT(!range_has(kleft, kbyte, "        SBC 18\n"));

    ASSERT(range_has(kbyte, klong, "        SEP #$20\n"));
    /* CG-04: a store through the local's address is a store to its slot. */
    ASSERT(!range_has(kbyte, klong, "STA [$02]"));
    ASSERT(!range_has(kbyte, klong, "TDC"));
    ASSERT(range_has(kbyte, klong, "        STA 16\n"));

    ASSERT(range_has(klong, end, "        TDC\n"));
    ASSERT(!range_has(klong, end, "        STA 16\n"));

    free(asm_out);
    cg_builder_free(b);
    return 1;
}

/* A direct word shifted by a constant and stored to another direct
 * cell is LDA of the source, the shift of A, and STA of the
 * destination. One logical bit does not ASL or LSR either cell:
 * that would change the source, or shift the destination's old
 * value. The same near cell shifted by one bit stays that memory
 * op. The count is the low four bits. A constant on the left, a
 * variable count, a byte, and a long stay the address sequence. */
static int test_emit_cell_kshift(void) {
    cg_config_t cfg = CG_CONFIG_DEFAULT;
    cfg.native_peephole = false;
    cfg.opt_level = 0;
    cg_builder_t *b = cg_builder_create(&cfg);
    ASSERT(b != NULL);
    cg_decl_global(b, "gks", CG_TYPE_WORD, 2);
    cg_decl_global(b, "gkt", CG_TYPE_WORD, 2);

    cg_begin_function(b, "kshl3", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 18, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 3);
    cg_emit_binop(b, PC_SHL, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "kshr1", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 18, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 1);
    cg_emit_binop(b, PC_SHR, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "kasr1", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 18, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 1);
    cg_emit_binop(b, PC_ASR, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "kasr3", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 18, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 3);
    cg_emit_binop(b, PC_ASR, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "ksh0", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 18, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 0);
    cg_emit_binop(b, PC_SHL, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "ksh16", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 18, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 16);
    cg_emit_binop(b, PC_SHL, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "kwide", 0, 0);
    cg_emit_addr_local(b, 300);
    cg_emit_load_local(b, 302, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 1);
    cg_emit_binop(b, PC_SHL, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "kparm", 0, 2);
    cg_emit_addr_param(b, 0);
    cg_emit_load_local(b, 16, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 2);
    cg_emit_binop(b, PC_SHL, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "kg", 0, 0);
    cg_emit_addr_global(b, "gks");
    cg_emit_load_local(b, 16, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 3);
    cg_emit_binop(b, PC_SHL, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "kfar", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_global_far(b, "gkt", CG_TYPE_WORD);
    cg_emit_ldc_word(b, 1);
    cg_emit_binop(b, PC_SHL, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "ksamefar", 0, 0);
    cg_emit_addr_global_far(b, "gkt");
    cg_emit_load_global_far(b, "gkt", CG_TYPE_WORD);
    cg_emit_ldc_word(b, 1);
    cg_emit_binop(b, PC_SHL, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "kkept", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 18, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 3);
    cg_emit_binop(b, PC_SHL, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_load_local(b, 16, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    cg_begin_function(b, "ksmem", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 16, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 1);
    cg_emit_binop(b, PC_SHL, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "kleft", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_ldc_word(b, 1);
    cg_emit_load_local(b, 18, CG_TYPE_WORD);
    cg_emit_binop(b, PC_SHL, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "kvar", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 16, CG_TYPE_WORD);
    cg_emit_load_local(b, 18, CG_TYPE_WORD);
    cg_emit_binop(b, PC_SHL, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "kbyte", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 18, CG_TYPE_UBYTE);
    cg_emit_ldc_word(b, 1);
    cg_emit_binop(b, PC_SHL, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_UBYTE);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "klong", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 18, CG_TYPE_LONG);
    cg_emit_ldc_word(b, 1);
    cg_emit_binop(b, PC_SLL, CG_TYPE_LONG);
    cg_emit_store_indirect(b, CG_TYPE_LONG);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    char *asm_out = generate_to_string(b);
    ASSERT(asm_out != NULL);
    char *kshl3 = strstr(asm_out, "Function: kshl3");
    char *kshr1 = strstr(asm_out, "Function: kshr1");
    char *kasr1 = strstr(asm_out, "Function: kasr1");
    char *kasr3 = strstr(asm_out, "Function: kasr3");
    char *ksh0 = strstr(asm_out, "Function: ksh0");
    char *ksh16 = strstr(asm_out, "Function: ksh16");
    char *kwide = strstr(asm_out, "Function: kwide");
    char *kparm = strstr(asm_out, "Function: kparm");
    char *kg = strstr(asm_out, "Function: kg");
    char *kfar = strstr(asm_out, "Function: kfar");
    char *ksamefar = strstr(asm_out, "Function: ksamefar");
    char *kkept = strstr(asm_out, "Function: kkept");
    char *ksmem = strstr(asm_out, "Function: ksmem");
    char *kleft = strstr(asm_out, "Function: kleft");
    char *kvar = strstr(asm_out, "Function: kvar");
    char *kbyte = strstr(asm_out, "Function: kbyte");
    char *klong = strstr(asm_out, "Function: klong");
    char *end = asm_out + strlen(asm_out);
    ASSERT(kshl3 && kshr1 && kasr1 && kasr3 && ksh0 && ksh16 && kwide &&
           kparm && kg && kfar && ksamefar && kkept && ksmem && kleft &&
           kvar && kbyte && klong);
    ASSERT(kshl3 < kshr1 && kshr1 < kasr1 && kasr1 < kasr3 && kasr3 < ksh0 &&
           ksh0 < ksh16 && ksh16 < kwide && kwide < kparm && kparm < kg &&
           kg < kfar && kfar < ksamefar && ksamefar < kkept &&
           kkept < ksmem && ksmem < kleft && kleft < kvar &&
           kvar < kbyte && kbyte < klong);

    ASSERT(range_has(kshl3, kshr1,
        "        LDA 18\n"
        "        ASL A\n"
        "        ASL A\n"
        "        ASL A\n"
        "        STA 16\n"));
    ASSERT(count_line_range(kshl3, kshr1, "        ASL A\n") == 3);
    ASSERT(!range_has(kshl3, kshr1, "STA [$02]"));
    ASSERT(!range_has(kshl3, kshr1, "        ASL 18\n"));

    ASSERT(range_has(kshr1, kasr1,
        "        LDA 18\n"
        "        LSR A\n"
        "        STA 16\n"));
    ASSERT(!range_has(kshr1, kasr1, "        LSR 18\n"));
    ASSERT(!range_has(kshr1, kasr1, "        LSR 16\n"));

    ASSERT(range_has(kasr1, kasr3,
        "        LDA 18\n"
        "        CMP #$8000\n"
        "        ROR A\n"
        "        STA 16\n"));
    ASSERT(!range_has(kasr1, kasr3, "        LSR A\n"));

    ASSERT(count_line_range(kasr3, ksh0, "        CMP #$8000\n") == 3);
    ASSERT(count_line_range(kasr3, ksh0, "        ROR A\n") == 3);
    ASSERT(range_has(kasr3, ksh0, "        STA 16\n"));

    ASSERT(range_has(ksh0, ksh16,
        "        LDA 18\n"
        "        STA 16\n"));
    ASSERT(count_line_range(ksh0, ksh16, "        ASL A\n") == 0);
    ASSERT(!range_has(ksh0, ksh16, "STA [$02]"));

    ASSERT(range_has(ksh16, kwide,
        "        LDA 18\n"
        "        STA 16\n"));
    ASSERT(count_line_range(ksh16, kwide, "        ASL A\n") == 0);

    ASSERT(range_has(kwide, kparm, "        LDY #$012E\n"));
    ASSERT(range_has(kwide, kparm, "        LDA [$0C],Y\n"));
    ASSERT(range_has(kwide, kparm, "        ASL A\n"));
    ASSERT(range_has(kwide, kparm, "        LDY #$012C\n"));
    ASSERT(range_has(kwide, kparm, "        STA [$0C],Y\n"));
    ASSERT(!range_has(kwide, kparm, "STA [$02]"));

    ASSERT(range_has(kparm, kg,
        "        LDA 16\n"
        "        ASL A\n"
        "        ASL A\n"
        "        STA 4\n"));

    ASSERT(range_has(kg, kfar,
        "        LDA 16\n"
        "        ASL A\n"
        "        ASL A\n"
        "        ASL A\n"
        "        STA gks\n"));

    ASSERT(range_has(kfar, ksamefar,
        "        LDA >gkt\n"
        "        ASL A\n"
        "        STA 16\n"));
    ASSERT(!range_has(kfar, ksamefar, "STA [$02]"));

    ASSERT(range_has(ksamefar, kkept,
        "        LDA >gkt\n"
        "        ASL A\n"
        "        STA >gkt\n"));
    ASSERT(!range_has(ksamefar, kkept, "        ASL gkt\n"));
    ASSERT(!range_has(ksamefar, kkept, "STA [$02]"));

    ASSERT(count_line_range(kkept, ksmem, "        PEI 16\n") == 0);
    ASSERT(range_has(kkept, ksmem,
        "        LDA 16\n"
        "        TAY\n"));
    ASSERT(!range_has(kkept, ksmem, "        PLA\n"));
    ASSERT(count_line_range(kkept, ksmem, "        ASL A\n") == 3);
    ASSERT(range_has(kkept, ksmem, "        STA 16\n"));

    ASSERT(range_has(ksmem, kleft, "        ASL 16\n"));
    ASSERT(count_line_range(ksmem, kleft, "        ASL A\n") == 0);

    ASSERT(range_has(kleft, kvar, "~SHL16"));
    /* CG-04: a store through the local's address is a store to its slot. */
    ASSERT(!range_has(kleft, kvar, "STA [$02]"));
    ASSERT(!range_has(kleft, kvar, "TDC"));
    ASSERT(range_has(kleft, kvar, "        STA 16\n"));

    ASSERT(range_has(kvar, kbyte, "~SHL16"));
    /* CG-04: a store through the local's address is a store to its slot. */
    ASSERT(!range_has(kvar, kbyte, "STA [$02]"));
    ASSERT(!range_has(kvar, kbyte, "TDC"));

    ASSERT(range_has(kbyte, klong, "        SEP #$20\n"));
    /* CG-04: a store through the local's address is a store to its slot. */
    ASSERT(!range_has(kbyte, klong, "STA [$02]"));
    ASSERT(!range_has(kbyte, klong, "TDC"));
    ASSERT(range_has(kbyte, klong, "        STA 16\n"));

    ASSERT(range_has(klong, end, "        TDC\n"));
    ASSERT(!range_has(klong, end, "        STA 16\n"));

    free(asm_out);
    cg_builder_free(b);
    return 1;
}

/* A direct word scaled by a one-bit constant and stored to a direct
 * cell is that shift, that unsigned remainder mask, or that
 * toward-zero signed divide. Multiply and unsigned divide by two
 * of the same near cell are ASL or LSR of the cell. A longer
 * count loads the source, shifts A, and stores once. Signed
 * divide biases a negative dividend, then uses ROR. A one-bit
 * multiply with the constant on the left is that same shift.
 * Divide by zero, a multi-bit constant, a negative divisor,
 * 0x8000 as a signed divisor, a divide or remainder with the
 * constant on the left, a signed remainder, a byte, and a long
 * stay the address sequence. */
static int test_emit_cell_scale(void) {
    cg_config_t cfg = CG_CONFIG_DEFAULT;
    cfg.native_peephole = false;
    cfg.opt_level = 0;
    cg_builder_t *b = cg_builder_create(&cfg);
    ASSERT(b != NULL);
    cg_decl_global(b, "gsc", CG_TYPE_WORD, 2);
    cg_decl_global(b, "gsf", CG_TYPE_WORD, 2);

    cg_begin_function(b, "scm8", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 18, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 8);
    cg_emit_binop(b, PC_MPI, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "scmd2", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 18, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 2);
    cg_emit_binop(b, PC_MPI, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "scm2", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 16, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 2);
    cg_emit_binop(b, PC_MPI, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "scm1", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 18, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 1);
    cg_emit_binop(b, PC_MPI, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "scmhi", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 18, CG_TYPE_WORD);
    cg_emit_ldc_word(b, (int16_t)0x8000);
    cg_emit_binop(b, PC_MPI, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "scm3", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 18, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 3);
    cg_emit_binop(b, PC_MPI, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "scmleft", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_ldc_word(b, 8);
    cg_emit_load_local(b, 18, CG_TYPE_WORD);
    cg_emit_binop(b, PC_MPI, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "scu8", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 18, CG_TYPE_UWORD);
    cg_emit_ldc_word(b, 8);
    cg_emit_binop(b, PC_UDI, CG_TYPE_UWORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "scu2", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 16, CG_TYPE_UWORD);
    cg_emit_ldc_word(b, 2);
    cg_emit_binop(b, PC_UDI, CG_TYPE_UWORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "scu0", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 18, CG_TYPE_UWORD);
    cg_emit_ldc_word(b, 0);
    cg_emit_binop(b, PC_UDI, CG_TYPE_UWORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "scum8", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 18, CG_TYPE_UWORD);
    cg_emit_ldc_word(b, 8);
    cg_emit_binop(b, PC_UIM, CG_TYPE_UWORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "scum1", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 18, CG_TYPE_UWORD);
    cg_emit_ldc_word(b, 1);
    cg_emit_binop(b, PC_UIM, CG_TYPE_UWORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "scs2", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 18, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 2);
    cg_emit_binop(b, PC_DVI, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "scs8", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 18, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 8);
    cg_emit_binop(b, PC_DVI, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "scs1", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 18, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 1);
    cg_emit_binop(b, PC_DVI, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "scsmin", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 18, CG_TYPE_WORD);
    cg_emit_ldc_word(b, (int16_t)0x8000);
    cg_emit_binop(b, PC_DVI, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "scsneg", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 18, CG_TYPE_WORD);
    cg_emit_ldc_word(b, -2);
    cg_emit_binop(b, PC_DVI, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "scsleft", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_ldc_word(b, 8);
    cg_emit_load_local(b, 18, CG_TYPE_WORD);
    cg_emit_binop(b, PC_DVI, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "scmod", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 18, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 2);
    cg_emit_binop(b, PC_MOD, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "scwide", 0, 0);
    cg_emit_addr_local(b, 300);
    cg_emit_load_local(b, 302, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 8);
    cg_emit_binop(b, PC_MPI, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "scparm", 0, 2);
    cg_emit_addr_param(b, 0);
    cg_emit_load_local(b, 16, CG_TYPE_UWORD);
    cg_emit_ldc_word(b, 4);
    cg_emit_binop(b, PC_UDI, CG_TYPE_UWORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "scg", 0, 0);
    cg_emit_addr_global(b, "gsc");
    cg_emit_load_local(b, 16, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 2);
    cg_emit_binop(b, PC_MPI, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "scfar", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_global_far(b, "gsf", CG_TYPE_WORD);
    cg_emit_ldc_word(b, 2);
    cg_emit_binop(b, PC_MPI, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "sckept", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 18, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 8);
    cg_emit_binop(b, PC_MPI, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_load_local(b, 16, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    cg_begin_function(b, "sccnv", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 18, CG_TYPE_UWORD);
    cg_emit_ldc_word(b, 8);
    cg_emit_convert(b, CG_TYPE_WORD, CG_TYPE_UWORD);
    cg_emit_binop(b, PC_UMI, CG_TYPE_UWORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "scbyte", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 18, CG_TYPE_UBYTE);
    cg_emit_ldc_word(b, 2);
    cg_emit_binop(b, PC_MPI, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_UBYTE);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "sclong", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 18, CG_TYPE_LONG);
    cg_emit_ldc_word(b, 8);
    cg_emit_binop(b, PC_MPL, CG_TYPE_LONG);
    cg_emit_store_indirect(b, CG_TYPE_LONG);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    char *asm_out = generate_to_string(b);
    ASSERT(asm_out != NULL);
    char *scm8 = strstr(asm_out, "Function: scm8");
    char *scmd2 = strstr(asm_out, "Function: scmd2");
    char *scm2 = strstr(asm_out, "Function: scm2");
    char *scm1 = strstr(asm_out, "Function: scm1");
    char *scmhi = strstr(asm_out, "Function: scmhi");
    char *scm3 = strstr(asm_out, "Function: scm3");
    char *scmleft = strstr(asm_out, "Function: scmleft");
    char *scu8 = strstr(asm_out, "Function: scu8");
    char *scu2 = strstr(asm_out, "Function: scu2");
    char *scu0 = strstr(asm_out, "Function: scu0");
    char *scum8 = strstr(asm_out, "Function: scum8");
    char *scum1 = strstr(asm_out, "Function: scum1");
    char *scs2 = strstr(asm_out, "Function: scs2");
    char *scs8 = strstr(asm_out, "Function: scs8");
    char *scs1 = strstr(asm_out, "Function: scs1");
    char *scsmin = strstr(asm_out, "Function: scsmin");
    char *scsneg = strstr(asm_out, "Function: scsneg");
    char *scsleft = strstr(asm_out, "Function: scsleft");
    char *scmod = strstr(asm_out, "Function: scmod");
    char *scwide = strstr(asm_out, "Function: scwide");
    char *scparm = strstr(asm_out, "Function: scparm");
    char *scg = strstr(asm_out, "Function: scg");
    char *scfar = strstr(asm_out, "Function: scfar");
    char *sckept = strstr(asm_out, "Function: sckept");
    char *sccnv = strstr(asm_out, "Function: sccnv");
    char *scbyte = strstr(asm_out, "Function: scbyte");
    char *sclong = strstr(asm_out, "Function: sclong");
    char *end = asm_out + strlen(asm_out);
    ASSERT(scm8 && scmd2 && scm2 && scm1 && scmhi && scm3 && scmleft &&
           scu8 && scu2 && scu0 && scum8 && scum1 && scs2 && scs8 &&
           scs1 && scsmin && scsneg && scsleft && scmod && scwide &&
           scparm && scg && scfar && sckept && sccnv && scbyte && sclong);
    ASSERT(scm8 < scmd2 && scmd2 < scm2 && scm2 < scm1 && scm1 < scmhi &&
           scmhi < scm3 && scm3 < scmleft && scmleft < scu8 && scu8 < scu2 &&
           scu2 < scu0 && scu0 < scum8 && scum8 < scum1 && scum1 < scs2 &&
           scs2 < scs8 && scs8 < scs1 && scs1 < scsmin && scsmin < scsneg &&
           scsneg < scsleft && scsleft < scmod && scmod < scwide &&
           scwide < scparm && scparm < scg && scg < scfar &&
           scfar < sckept && sckept < sccnv && sccnv < scbyte &&
           scbyte < sclong);

    ASSERT(range_has(scm8, scmd2,
        "        LDA 18\n"
        "        ASL A\n"
        "        ASL A\n"
        "        ASL A\n"
        "        STA 16\n"));
    ASSERT(count_line_range(scm8, scmd2, "        ASL A\n") == 3);
    ASSERT(!range_has(scm8, scmd2, "STA [$02]"));
    ASSERT(!range_has(scm8, scmd2, "~MUL16"));
    ASSERT(!range_has(scm8, scmd2, "        ASL 18\n"));

    ASSERT(range_has(scmd2, scm2,
        "        LDA 18\n"
        "        ASL A\n"
        "        STA 16\n"));
    ASSERT(!range_has(scmd2, scm2, "        ASL 18\n"));
    ASSERT(!range_has(scmd2, scm2, "        ASL 16\n"));

    ASSERT(range_has(scm2, scm1, "        ASL 16\n"));
    ASSERT(count_line_range(scm2, scm1, "        ASL A\n") == 0);
    ASSERT(!range_has(scm2, scm1, "~MUL16"));

    ASSERT(range_has(scm1, scmhi,
        "        LDA 18\n"
        "        STA 16\n"));
    ASSERT(count_line_range(scm1, scmhi, "        ASL A\n") == 0);
    ASSERT(!range_has(scm1, scmhi, "~MUL16"));

    ASSERT(count_line_range(scmhi, scm3, "        ASL A\n") == 15);
    ASSERT(range_has(scmhi, scm3, "        STA 16\n"));
    ASSERT(!range_has(scmhi, scm3, "~MUL16"));

    /* Wave 4c: x * 3 inlines as shift-add instead of calling ~MUL16. */
    ASSERT(!range_has(scm3, scmleft, "~MUL16"));
    /* CG-04: a store through the local's address is a store to its slot. */
    ASSERT(!range_has(scm3, scmleft, "STA [$02]"));
    ASSERT(!range_has(scm3, scmleft, "TDC"));
    ASSERT(range_has(scm3, scmleft, "        STA 16\n"));

    ASSERT(range_has(scmleft, scu8,
        "        LDA 18\n"
        "        ASL A\n"
        "        ASL A\n"
        "        ASL A\n"
        "        STA 16\n"));
    ASSERT(!range_has(scmleft, scu8, "~MUL16"));
    ASSERT(!range_has(scmleft, scu8, "STA [$02]"));

    ASSERT(count_line_range(scu8, scu2, "        LSR A\n") == 3);
    ASSERT(range_has(scu8, scu2, "        STA 16\n"));
    ASSERT(!range_has(scu8, scu2, "~UDIV16"));

    ASSERT(range_has(scu2, scu0, "        LSR 16\n"));
    ASSERT(count_line_range(scu2, scu0, "        LSR A\n") == 0);
    ASSERT(!range_has(scu2, scu0, "~UDIV16"));

    ASSERT(range_has(scu0, scum8, "~UDIV16"));
    /* CG-04: a store through the local's address is a store to its slot. */
    ASSERT(!range_has(scu0, scum8, "STA [$02]"));
    ASSERT(!range_has(scu0, scum8, "TDC"));

    ASSERT(range_has(scum8, scum1,
        "        LDA 18\n"
        "        AND #$0007\n"
        "        STA 16\n"));
    ASSERT(!range_has(scum8, scum1, "~UMOD16"));

    ASSERT(range_has(scum1, scs2,
        "        LDA 18\n"
        "        AND #$0000\n"
        "        STA 16\n"));

    ASSERT(range_has(scs2, scs8, "        BPL _SDV"));
    ASSERT(range_has(scs2, scs8, "        ADC #$0001\n"));
    ASSERT(count_line_range(scs2, scs8, "        ROR A\n") == 1);
    ASSERT(range_has(scs2, scs8, "        STA 16\n"));
    ASSERT(!range_has(scs2, scs8, "~DIV16"));
    ASSERT(!range_has(scs2, scs8, "        LSR A\n"));

    ASSERT(range_has(scs8, scs1, "        ADC #$0007\n"));
    ASSERT(count_line_range(scs8, scs1, "        ROR A\n") == 3);
    ASSERT(!range_has(scs8, scs1, "~DIV16"));

    ASSERT(range_has(scs1, scsmin,
        "        LDA 18\n"
        "        STA 16\n"));
    ASSERT(!range_has(scs1, scsmin, "        BPL _SDV"));
    ASSERT(!range_has(scs1, scsmin, "~DIV16"));

    ASSERT(range_has(scsmin, scsneg, "~DIV16"));
    /* CG-04: a store through the local's address is a store to its slot. */
    ASSERT(!range_has(scsmin, scsneg, "STA [$02]"));
    ASSERT(!range_has(scsmin, scsneg, "TDC"));
    ASSERT(count_line_range(scsmin, scsneg, "        ROR A\n") == 0);

    ASSERT(range_has(scsneg, scsleft, "~DIV16"));
    ASSERT(count_line_range(scsneg, scsleft, "        ROR A\n") == 0);

    ASSERT(range_has(scsleft, scmod, "~DIV16"));
    /* CG-04: a store through the local's address is a store to its slot. */
    ASSERT(!range_has(scsleft, scmod, "STA [$02]"));
    ASSERT(!range_has(scsleft, scmod, "TDC"));
    ASSERT(range_has(scsleft, scmod, "        STA 16\n"));

    /* Wave 4e: signed % 8 inlines as sign-preserving mask. */
    ASSERT(!range_has(scmod, scwide, "~MOD16"));
    /* CG-04: a store through the local's address is a store to its slot. */
    ASSERT(!range_has(scmod, scwide, "STA [$02]"));
    ASSERT(!range_has(scmod, scwide, "TDC"));
    ASSERT(range_has(scmod, scwide, "        STA 16\n"));

    ASSERT(range_has(scwide, scparm, "        LDY #$012E\n"));
    ASSERT(count_line_range(scwide, scparm, "        ASL A\n") == 3);
    ASSERT(range_has(scwide, scparm, "        LDY #$012C\n"));
    ASSERT(range_has(scwide, scparm, "        STA [$0C],Y\n"));
    ASSERT(!range_has(scwide, scparm, "STA [$02]"));

    ASSERT(range_has(scparm, scg,
        "        LDA 16\n"
        "        LSR A\n"
        "        LSR A\n"
        "        STA 4\n"));

    ASSERT(range_has(scg, scfar,
        "        LDA 16\n"
        "        ASL A\n"
        "        STA gsc\n"));
    ASSERT(!range_has(scg, scfar, "        ASL gsc\n"));

    ASSERT(range_has(scfar, sckept,
        "        LDA >gsf\n"
        "        ASL A\n"
        "        STA 16\n"));
    ASSERT(!range_has(scfar, sckept, "STA [$02]"));

    ASSERT(count_line_range(sckept, sccnv, "        PEI 16\n") == 0);
    ASSERT(range_has(sckept, sccnv,
        "        LDA 16\n"
        "        TAY\n"));
    ASSERT(!range_has(sckept, sccnv, "        PLA\n"));
    ASSERT(count_line_range(sckept, sccnv, "        ASL A\n") == 3);
    ASSERT(range_has(sckept, sccnv, "        STA 16\n"));

    ASSERT(count_line_range(sccnv, scbyte, "        ASL A\n") == 3);
    ASSERT(range_has(sccnv, scbyte, "        STA 16\n"));
    ASSERT(!range_has(sccnv, scbyte, "~UMUL16"));

    ASSERT(range_has(scbyte, sclong, "        SEP #$20\n"));
    /* CG-04: a store through the local's address is a store to its slot. */
    ASSERT(!range_has(scbyte, sclong, "STA [$02]"));
    ASSERT(!range_has(scbyte, sclong, "TDC"));
    ASSERT(range_has(scbyte, sclong, "        STA 16\n"));

    ASSERT(range_has(sclong, end, "        TDC\n"));
    ASSERT(!range_has(sclong, end, "        STA 16\n"));

    free(asm_out);
    cg_builder_free(b);
    return 1;
}

/* Multiply is commutative, so a one-bit constant on the left is
 * the same shift. The same near cell times two is ASL of that
 * cell. Times one is a copy. A multi-bit constant stays the
 * call. Divide with the constant on the left stays the call.
 * A multiply that is not stored stays the call. A byte and a
 * long stay the address sequence. */
static int test_emit_cell_mleft(void) {
    cg_config_t cfg = CG_CONFIG_DEFAULT;
    cfg.native_peephole = false;
    cfg.opt_level = 0;
    cg_builder_t *b = cg_builder_create(&cfg);
    ASSERT(b != NULL);
    cg_decl_global(b, "smf", CG_TYPE_WORD, 2);

    cg_begin_function(b, "sml8", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_ldc_word(b, 8);
    cg_emit_load_local(b, 18, CG_TYPE_WORD);
    cg_emit_binop(b, PC_MPI, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "sml2", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_ldc_word(b, 2);
    cg_emit_load_local(b, 16, CG_TYPE_WORD);
    cg_emit_binop(b, PC_MPI, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "sml1", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_ldc_word(b, 1);
    cg_emit_load_local(b, 18, CG_TYPE_WORD);
    cg_emit_binop(b, PC_MPI, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "smlhi", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_ldc_word(b, (int16_t)0x8000);
    cg_emit_load_local(b, 18, CG_TYPE_WORD);
    cg_emit_binop(b, PC_MPI, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "sml3", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_ldc_word(b, 3);
    cg_emit_load_local(b, 18, CG_TYPE_WORD);
    cg_emit_binop(b, PC_MPI, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "smlu", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_ldc_word(b, 8);
    cg_emit_load_local(b, 18, CG_TYPE_UWORD);
    cg_emit_binop(b, PC_UMI, CG_TYPE_UWORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "smldiv", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_ldc_word(b, 8);
    cg_emit_load_local(b, 18, CG_TYPE_WORD);
    cg_emit_binop(b, PC_DVI, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "smlwide", 0, 0);
    cg_emit_addr_local(b, 0x12C);
    cg_emit_ldc_word(b, 8);
    cg_emit_load_local(b, 0x12E, CG_TYPE_WORD);
    cg_emit_binop(b, PC_MPI, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "smlparm", 0, 2);
    cg_emit_addr_local(b, 16);
    cg_emit_ldc_word(b, 8);
    cg_emit_load_param(b, 0, CG_TYPE_WORD);
    cg_emit_binop(b, PC_MPI, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "smlfar", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_ldc_word(b, 8);
    cg_emit_load_global_far(b, "smf", CG_TYPE_WORD);
    cg_emit_binop(b, PC_MPI, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "smlbyte", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_ldc_word(b, 2);
    cg_emit_load_local(b, 22, CG_TYPE_BYTE);
    cg_emit_binop(b, PC_MPI, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "smllong", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_ldc_word(b, 8);
    cg_emit_load_local(b, 18, CG_TYPE_LONG);
    cg_emit_binop(b, PC_MPL, CG_TYPE_LONG);
    cg_emit_store_indirect(b, CG_TYPE_LONG);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "smlkept", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_ldc_word(b, 8);
    cg_emit_load_local(b, 18, CG_TYPE_WORD);
    cg_emit_binop(b, PC_MPI, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_load_local(b, 16, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    cg_begin_function(b, "smlret", 0, 0);
    cg_emit_ldc_word(b, 8);
    cg_emit_load_local(b, 18, CG_TYPE_WORD);
    cg_emit_binop(b, PC_MPI, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    char *asm_out = generate_to_string(b);
    ASSERT(asm_out != NULL);
    char *sml8 = strstr(asm_out, "Function: sml8");
    char *sml2 = strstr(asm_out, "Function: sml2");
    char *sml1 = strstr(asm_out, "Function: sml1");
    char *smlhi = strstr(asm_out, "Function: smlhi");
    char *sml3 = strstr(asm_out, "Function: sml3");
    char *smlu = strstr(asm_out, "Function: smlu");
    char *smldiv = strstr(asm_out, "Function: smldiv");
    char *smlwide = strstr(asm_out, "Function: smlwide");
    char *smlparm = strstr(asm_out, "Function: smlparm");
    char *smlfar = strstr(asm_out, "Function: smlfar");
    char *smlbyte = strstr(asm_out, "Function: smlbyte");
    char *smllong = strstr(asm_out, "Function: smllong");
    char *smlkept = strstr(asm_out, "Function: smlkept");
    char *smlret = strstr(asm_out, "Function: smlret");
    char *end = asm_out + strlen(asm_out);
    ASSERT(sml8 && sml2 && sml1 && smlhi && sml3 && smlu && smldiv &&
           smlwide && smlparm && smlfar && smlbyte && smllong &&
           smlkept && smlret);
    ASSERT(sml8 < sml2 && sml2 < sml1 && sml1 < smlhi && smlhi < sml3 &&
           sml3 < smlu && smlu < smldiv && smldiv < smlwide &&
           smlwide < smlparm && smlparm < smlfar && smlfar < smlbyte &&
           smlbyte < smllong && smllong < smlkept && smlkept < smlret);

    ASSERT(range_has(sml8, sml2,
        "        LDA 18\n"
        "        ASL A\n"
        "        ASL A\n"
        "        ASL A\n"
        "        STA 16\n"));
    ASSERT(!range_has(sml8, sml2, "~MUL16"));
    ASSERT(!range_has(sml8, sml2, "STA [$02]"));

    ASSERT(range_has(sml2, sml1, "        ASL 16\n"));
    ASSERT(count_line_range(sml2, sml1, "        ASL A\n") == 0);
    ASSERT(!range_has(sml2, sml1, "        LDA 16\n"));
    ASSERT(!range_has(sml2, sml1, "~MUL16"));

    ASSERT(range_has(sml1, smlhi,
        "        LDA 18\n"
        "        STA 16\n"));
    ASSERT(count_line_range(sml1, smlhi, "        ASL A\n") == 0);
    ASSERT(!range_has(sml1, smlhi, "~MUL16"));

    ASSERT(count_line_range(smlhi, sml3, "        ASL A\n") == 15);
    ASSERT(range_has(smlhi, sml3, "        STA 16\n"));
    ASSERT(!range_has(smlhi, sml3, "~MUL16"));

    ASSERT(range_has(sml3, smlu, "~MUL16"));
    /* CG-04: a store through the local's address is a store to its slot. */
    ASSERT(!range_has(sml3, smlu, "STA [$02]"));
    ASSERT(!range_has(sml3, smlu, "TDC"));
    ASSERT(range_has(sml3, smlu, "        STA 16\n"));

    ASSERT(range_has(smlu, smldiv,
        "        LDA 18\n"
        "        ASL A\n"
        "        ASL A\n"
        "        ASL A\n"
        "        STA 16\n"));
    ASSERT(!range_has(smlu, smldiv, "~UMUL16"));
    ASSERT(!range_has(smlu, smldiv, "STA [$02]"));

    ASSERT(range_has(smldiv, smlwide, "~DIV16"));
    /* CG-04: a store through the local's address is a store to its slot. */
    ASSERT(!range_has(smldiv, smlwide, "STA [$02]"));
    ASSERT(!range_has(smldiv, smlwide, "TDC"));
    ASSERT(range_has(smldiv, smlwide, "        STA 16\n"));
    ASSERT(count_line_range(smldiv, smlwide, "        ASL A\n") == 0);

    ASSERT(range_has(smlwide, smlparm,
        "        LDY #$012E\n"
        "        LDA [$0C],Y\n"
        "        ASL A\n"
        "        ASL A\n"
        "        ASL A\n"
        "        LDY #$012C\n"
        "        STA [$0C],Y\n"));
    ASSERT(!range_has(smlwide, smlparm, "~MUL16"));

    ASSERT(range_has(smlparm, smlfar,
        "        LDA 4\n"
        "        ASL A\n"
        "        ASL A\n"
        "        ASL A\n"
        "        STA 16\n"));
    ASSERT(!range_has(smlparm, smlfar, "~MUL16"));

    ASSERT(range_has(smlfar, smlbyte,
        "        LDA >smf\n"
        "        ASL A\n"
        "        ASL A\n"
        "        ASL A\n"
        "        STA 16\n"));
    ASSERT(!range_has(smlfar, smlbyte, "~MUL16"));
    ASSERT(!range_has(smlfar, smlbyte, "STA [$02]"));

    ASSERT(range_has(smlbyte, smllong, "        SEP #$20\n"));
    ASSERT(range_has(smlbyte, smllong, "~MUL16"));
    /* CG-04: a store through the local's address is a store to its slot. */
    ASSERT(range_has(smlbyte, smllong, "        STA 16\n"));
    ASSERT(!range_has(smlbyte, smllong, "STA [$02]"));

    ASSERT(range_has(smllong, smlkept, "~MUL32"));
    ASSERT(!range_has(smllong, smlkept, "        STA 16\n"));

    ASSERT(count_line_range(smlkept, smlret, "        PEI 16\n") == 0);
    ASSERT(range_has(smlkept, smlret,
        "        LDA 16\n"
        "        TAY\n"));
    ASSERT(!range_has(smlkept, smlret, "        PLA\n"));
    ASSERT(count_line_range(smlkept, smlret, "        ASL A\n") == 3);
    ASSERT(range_has(smlkept, smlret, "        STA 16\n"));

    ASSERT(range_has(smlret, end, "~MUL16"));
    ASSERT(count_line_range(smlret, end, "        ASL A\n") == 0);
    ASSERT(!range_has(smlret, end, "        STA 16\n"));

    free(asm_out);
    cg_builder_free(b);
    return 1;
}

/* Add, and, or, and xor commute, so a constant on the left of a
 * direct word is the same immediate as a constant on the right.
 * The same near cell plus or minus one is INC or DEC. Subtract
 * does not commute. A byte, a long, and an unstored add stay the
 * address sequence. */
static int test_emit_cell_lad(void) {
    cg_config_t cfg = CG_CONFIG_DEFAULT;
    cfg.native_peephole = false;
    cfg.opt_level = 0;
    cg_builder_t *b = cg_builder_create(&cfg);
    ASSERT(b != NULL);
    cg_decl_global(b, "lag", CG_TYPE_WORD, 2);
    cg_decl_global(b, "laf", CG_TYPE_WORD, 2);

    cg_begin_function(b, "la5", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_ldc_word(b, 5);
    cg_emit_load_local(b, 18, CG_TYPE_WORD);
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "land", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_ldc_word(b, 0x0FF0);
    cg_emit_load_local(b, 18, CG_TYPE_WORD);
    cg_emit_binop(b, PC_BAD, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "lor", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_ldc_word(b, 2);
    cg_emit_load_local(b, 18, CG_TYPE_WORD);
    cg_emit_binop(b, PC_BIO, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "lxor", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_ldc_word(b, 1);
    cg_emit_load_local(b, 18, CG_TYPE_WORD);
    cg_emit_binop(b, PC_BXR, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "laneg", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_ldc_word(b, 5);
    cg_emit_unop(b, PC_NGI, CG_TYPE_WORD);
    cg_emit_load_local(b, 18, CG_TYPE_WORD);
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "lacnv", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_ldc_word(b, 5);
    cg_emit_load_local(b, 18, CG_TYPE_UWORD);
    cg_emit_convert(b, CG_TYPE_WORD, CG_TYPE_UWORD);
    cg_emit_binop(b, PC_ADI, CG_TYPE_UWORD);
    cg_emit_store_indirect(b, CG_TYPE_UWORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "lasame", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_ldc_word(b, 5);
    cg_emit_load_local(b, 16, CG_TYPE_WORD);
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "lainc", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_ldc_word(b, 1);
    cg_emit_load_local(b, 16, CG_TYPE_WORD);
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "ladec", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_ldc_word(b, -1);
    cg_emit_load_local(b, 16, CG_TYPE_WORD);
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "laone", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_ldc_word(b, 1);
    cg_emit_load_local(b, 18, CG_TYPE_WORD);
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "lan1", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_ldc_word(b, -1);
    cg_emit_load_local(b, 18, CG_TYPE_WORD);
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "lasub", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_ldc_word(b, 5);
    cg_emit_load_local(b, 18, CG_TYPE_WORD);
    cg_emit_binop(b, PC_SBI, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "lawide", 0, 0);
    cg_emit_addr_local(b, 300);
    cg_emit_ldc_word(b, 5);
    cg_emit_load_local(b, 302, CG_TYPE_WORD);
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "laparm", 0, 2);
    cg_emit_addr_param(b, 0);
    cg_emit_ldc_word(b, 5);
    cg_emit_load_local(b, 16, CG_TYPE_WORD);
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "laglb", 0, 0);
    cg_emit_addr_global(b, "lag");
    cg_emit_ldc_word(b, 5);
    cg_emit_load_local(b, 16, CG_TYPE_WORD);
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "laginc", 0, 0);
    cg_emit_addr_global(b, "lag");
    cg_emit_ldc_word(b, 1);
    cg_emit_load_global(b, "lag", CG_TYPE_WORD);
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "lafar", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_ldc_word(b, 5);
    cg_emit_load_global_far(b, "laf", CG_TYPE_WORD);
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "labyte", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_ldc_word(b, 1);
    cg_emit_load_local(b, 22, CG_TYPE_UBYTE);
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_UBYTE);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "lalong", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_ldc_word(b, 1);
    cg_emit_load_local(b, 18, CG_TYPE_LONG);
    cg_emit_binop(b, PC_ADL, CG_TYPE_LONG);
    cg_emit_store_indirect(b, CG_TYPE_LONG);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "lakept", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_ldc_word(b, 5);
    cg_emit_load_local(b, 18, CG_TYPE_WORD);
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_load_local(b, 16, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    cg_begin_function(b, "laret", 0, 0);
    cg_emit_ldc_word(b, 5);
    cg_emit_load_local(b, 18, CG_TYPE_WORD);
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    char *asm_out = generate_to_string(b);
    ASSERT(asm_out != NULL);
    char *la5 = strstr(asm_out, "Function: la5");
    char *land = strstr(asm_out, "Function: land");
    char *lor = strstr(asm_out, "Function: lor");
    char *lxor = strstr(asm_out, "Function: lxor");
    char *laneg = strstr(asm_out, "Function: laneg");
    char *lacnv = strstr(asm_out, "Function: lacnv");
    char *lasame = strstr(asm_out, "Function: lasame");
    char *lainc = strstr(asm_out, "Function: lainc");
    char *ladec = strstr(asm_out, "Function: ladec");
    char *laone = strstr(asm_out, "Function: laone");
    char *lan1 = strstr(asm_out, "Function: lan1");
    char *lasub = strstr(asm_out, "Function: lasub");
    char *lawide = strstr(asm_out, "Function: lawide");
    char *laparm = strstr(asm_out, "Function: laparm");
    char *laglb = strstr(asm_out, "Function: laglb");
    char *laginc = strstr(asm_out, "Function: laginc");
    char *lafar = strstr(asm_out, "Function: lafar");
    char *labyte = strstr(asm_out, "Function: labyte");
    char *lalong = strstr(asm_out, "Function: lalong");
    char *lakept = strstr(asm_out, "Function: lakept");
    char *laret = strstr(asm_out, "Function: laret");
    char *end = asm_out + strlen(asm_out);
    ASSERT(la5 && land && lor && lxor && laneg && lacnv && lasame &&
           lainc && ladec && laone && lan1 && lasub && lawide && laparm &&
           laglb && laginc && lafar && labyte && lalong && lakept && laret);
    ASSERT(la5 < land && land < lor && lor < lxor && lxor < laneg &&
           laneg < lacnv && lacnv < lasame && lasame < lainc &&
           lainc < ladec && ladec < laone && laone < lan1 && lan1 < lasub &&
           lasub < lawide && lawide < laparm && laparm < laglb &&
           laglb < laginc && laginc < lafar && lafar < labyte &&
           labyte < lalong && lalong < lakept && lakept < laret);

    ASSERT(range_has(la5, land,
        "        LDA 18\n"
        "        CLC\n"
        "        ADC #$0005\n"
        "        STA 16\n"));
    ASSERT(!range_has(la5, land, "STA [$02]"));
    ASSERT(!range_has(la5, land, "PEA"));

    ASSERT(range_has(land, lor,
        "        LDA 18\n"
        "        AND #$0FF0\n"
        "        STA 16\n"));
    ASSERT(!range_has(land, lor, "CLC"));
    ASSERT(!range_has(land, lor, "STA [$02]"));

    ASSERT(range_has(lor, lxor,
        "        LDA 18\n"
        "        ORA #$0002\n"
        "        STA 16\n"));
    ASSERT(!range_has(lor, lxor, "STA [$02]"));

    ASSERT(range_has(lxor, laneg,
        "        LDA 18\n"
        "        EOR #$0001\n"
        "        STA 16\n"));
    ASSERT(!range_has(lxor, laneg, "CLC"));
    ASSERT(!range_has(lxor, laneg, "STA [$02]"));

    ASSERT(range_has(laneg, lacnv, "        ADC #$FFFB\n"));
    ASSERT(range_has(laneg, lacnv, "        STA 16\n"));
    ASSERT(!range_has(laneg, lacnv, "STA [$02]"));

    ASSERT(range_has(lacnv, lasame,
        "        LDA 18\n"
        "        CLC\n"
        "        ADC #$0005\n"
        "        STA 16\n"));
    ASSERT(!range_has(lacnv, lasame, "STA [$02]"));

    ASSERT(range_has(lasame, lainc,
        "        LDA 16\n"
        "        CLC\n"
        "        ADC #$0005\n"
        "        STA 16\n"));
    ASSERT(!range_has(lasame, lainc, "        INC 16\n"));

    ASSERT(range_has(lainc, ladec, "        INC 16\n"));
    ASSERT(!range_has(lainc, ladec, "ADC #$0001"));
    ASSERT(!range_has(lainc, ladec, "        LDA 16\n"));

    ASSERT(range_has(ladec, laone, "        DEC 16\n"));
    ASSERT(!range_has(ladec, laone, "ADC #$FFFF"));

    ASSERT(range_has(laone, lan1,
        "        LDA 18\n"
        "        CLC\n"
        "        ADC #$0001\n"
        "        STA 16\n"));
    ASSERT(!range_has(laone, lan1, "        INC 16\n"));
    ASSERT(!range_has(laone, lan1, "        INC 18\n"));

    ASSERT(range_has(lan1, lasub,
        "        LDA 18\n"
        "        CLC\n"
        "        ADC #$FFFF\n"
        "        STA 16\n"));
    ASSERT(!range_has(lan1, lasub, "        DEC 16\n"));
    ASSERT(!range_has(lan1, lasub, "        DEC 18\n"));

    ASSERT(range_has(lasub, lawide,
        "        LDA 18\n"
        "        SEC\n"
        "        SBC #$0005\n"
        "        EOR #$FFFF\n"
        "        INA\n"
        "        STA 16\n"));
    ASSERT(!range_has(lasub, lawide, "STA [$02]"));
    ASSERT(!range_has(lasub, lawide, "        SBC 18\n"));

    ASSERT(range_has(lawide, laparm, "        LDY #$012E\n"));
    ASSERT(range_has(lawide, laparm, "        LDA [$0C],Y\n"));
    ASSERT(range_has(lawide, laparm, "        ADC #$0005\n"));
    ASSERT(range_has(lawide, laparm, "        LDY #$012C\n"));
    ASSERT(range_has(lawide, laparm, "        STA [$0C],Y\n"));
    ASSERT(!range_has(lawide, laparm, "STA [$02]"));

    ASSERT(range_has(laparm, laglb,
        "        LDA 16\n"
        "        CLC\n"
        "        ADC #$0005\n"
        "        STA 4\n"));

    ASSERT(range_has(laglb, laginc,
        "        LDA 16\n"
        "        CLC\n"
        "        ADC #$0005\n"
        "        STA lag\n"));
    ASSERT(!range_has(laglb, laginc, "STA [$02]"));

    ASSERT(range_has(laginc, lafar, "        INC lag\n"));
    ASSERT(!range_has(laginc, lafar, "ADC #$0001"));

    ASSERT(range_has(lafar, labyte,
        "        LDA >laf\n"
        "        CLC\n"
        "        ADC #$0005\n"
        "        STA 16\n"));
    ASSERT(!range_has(lafar, labyte, "STA [$02]"));

    ASSERT(range_has(labyte, lalong, "        SEP #$20\n"));
    /* CG-04: a store through the local's address is a store to its slot. */
    ASSERT(!range_has(labyte, lalong, "STA [$02]"));
    ASSERT(!range_has(labyte, lalong, "TDC"));
    ASSERT(range_has(labyte, lalong, "        STA 16\n"));

    ASSERT(range_has(lalong, lakept, "~ADD32"));
    ASSERT(!range_has(lalong, lakept, "        STA 16\n"));

    ASSERT(range_has(lakept, laret, "        ADC #$0005\n"));
    ASSERT(range_has(lakept, laret, "        STA 16\n"));
    ASSERT(count_line_range(lakept, laret, "        PEI 16\n") == 0);
    ASSERT(range_has(lakept, laret,
        "        LDA 16\n"
        "        TAY\n"));
    ASSERT(!range_has(lakept, laret, "        PLA\n"));
    ASSERT(!range_has(lakept, laret, "STA [$02]"));

    ASSERT(range_has(laret, end, "        ADC 1,S\n"));
    ASSERT(!range_has(laret, end, "        STA 16\n"));

    free(asm_out);
    cg_builder_free(b);
    return 1;
}

/* 5-a is the negation of a-5. LDA the cell, subtract the
 * immediate, then EOR #$FFFF / INA. A byte, a long, and a
 * subtract that is not stored stay the address sequence. */
static int test_emit_cell_sleft(void) {
    cg_config_t cfg = CG_CONFIG_DEFAULT;
    cfg.native_peephole = false;
    cfg.opt_level = 0;
    cg_builder_t *b = cg_builder_create(&cfg);
    ASSERT(b != NULL);

    cg_begin_function(b, "sl5", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_ldc_word(b, 5);
    cg_emit_load_local(b, 18, CG_TYPE_WORD);
    cg_emit_binop(b, PC_SBI, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "slbyte", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_ldc_word(b, 1);
    cg_emit_load_local(b, 22, CG_TYPE_UBYTE);
    cg_emit_binop(b, PC_SBI, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_UBYTE);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "sllong", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_ldc_word(b, 1);
    cg_emit_load_local(b, 18, CG_TYPE_LONG);
    cg_emit_binop(b, PC_SBL, CG_TYPE_LONG);
    cg_emit_store_indirect(b, CG_TYPE_LONG);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "slret", 0, 0);
    cg_emit_ldc_word(b, 5);
    cg_emit_load_local(b, 18, CG_TYPE_WORD);
    cg_emit_binop(b, PC_SBI, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    char *asm_out = generate_to_string(b);
    ASSERT(asm_out != NULL);
    char *sl5 = strstr(asm_out, "Function: sl5");
    char *slbyte = strstr(asm_out, "Function: slbyte");
    char *sllong = strstr(asm_out, "Function: sllong");
    char *slret = strstr(asm_out, "Function: slret");
    char *end = asm_out + strlen(asm_out);
    ASSERT(sl5 && slbyte && sllong && slret);
    ASSERT(sl5 < slbyte && slbyte < sllong && sllong < slret);

    ASSERT(range_has(sl5, slbyte,
        "        LDA 18\n"
        "        SEC\n"
        "        SBC #$0005\n"
        "        EOR #$FFFF\n"
        "        INA\n"
        "        STA 16\n"));
    ASSERT(!range_has(sl5, slbyte, "STA [$02]"));

    ASSERT(range_has(slbyte, sllong, "        SEP #$20\n"));
    /* CG-04: a store through the local's address is a store to its slot. */
    ASSERT(!range_has(slbyte, sllong, "STA [$02]"));
    ASSERT(!range_has(slbyte, sllong, "TDC"));
    ASSERT(range_has(slbyte, sllong, "        STA 16\n"));

    ASSERT(range_has(sllong, slret, "~SUB32"));
    ASSERT(!range_has(sllong, slret, "        STA 16\n"));

    ASSERT(range_has(slret, end, "        SBC 1,S\n"));
    ASSERT(count_line_range(slret, end, "        INA\n") == 0);
    ASSERT(!range_has(slret, end, "        STA 16\n"));

    free(asm_out);
    cg_builder_free(b);
    return 1;
}

/* A direct word whose consumer is the word return is LDA and
 * TAY. The epilogue clobbers A, so Y holds the result. A byte,
 * a long, and a value that is not the returned cell stay on
 * the stack. */
static int test_emit_cell_ret(void) {
    cg_config_t cfg = CG_CONFIG_DEFAULT;
    cfg.native_peephole = false;
    cfg.opt_level = 0;
    cg_builder_t *b = cg_builder_create(&cfg);
    ASSERT(b != NULL);
    cg_decl_global(b, "rag", CG_TYPE_WORD, 2);
    cg_decl_global(b, "raf", CG_TYPE_WORD, 2);

    cg_begin_function(b, "retloc", 0, 0);
    cg_emit_load_local(b, 16, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    cg_begin_function(b, "retparm", 0, 2);
    cg_emit_load_param(b, 0, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    cg_begin_function(b, "retwide", 0, 0);
    cg_emit_load_local(b, 300, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    cg_begin_function(b, "retglb", 0, 0);
    cg_emit_load_global(b, "rag", CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    cg_begin_function(b, "retfar", 0, 0);
    cg_emit_load_global_far(b, "raf", CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    cg_begin_function(b, "retbyte", 0, 0);
    cg_emit_load_local(b, 22, CG_TYPE_UBYTE);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    cg_begin_function(b, "retlong", 0, 0);
    cg_emit_load_local(b, 16, CG_TYPE_LONG);
    cg_emit_return(b, CG_TYPE_LONG);
    cg_end_function(b);

    cg_begin_function(b, "retadd", 0, 0);
    cg_emit_ldc_word(b, 5);
    cg_emit_load_local(b, 18, CG_TYPE_WORD);
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    char *asm_out = generate_to_string(b);
    ASSERT(asm_out != NULL);
    char *retloc = strstr(asm_out, "Function: retloc");
    char *retparm = strstr(asm_out, "Function: retparm");
    char *retwide = strstr(asm_out, "Function: retwide");
    char *retglb = strstr(asm_out, "Function: retglb");
    char *retfar = strstr(asm_out, "Function: retfar");
    char *retbyte = strstr(asm_out, "Function: retbyte");
    char *retlong = strstr(asm_out, "Function: retlong");
    char *retadd = strstr(asm_out, "Function: retadd");
    char *end = asm_out + strlen(asm_out);
    ASSERT(retloc && retparm && retwide && retglb && retfar &&
           retbyte && retlong && retadd);
    ASSERT(retloc < retparm && retparm < retwide && retwide < retglb &&
           retglb < retfar && retfar < retbyte && retbyte < retlong &&
           retlong < retadd);

    ASSERT(range_has(retloc, retparm,
        "        LDA 16\n"
        "        TAY\n"));
    ASSERT(count_line_range(retloc, retparm, "        PEI 16\n") == 0);
    ASSERT(!range_has(retloc, retparm, "        PLA\n"));

    ASSERT(range_has(retparm, retwide,
        "        LDA 4\n"
        "        TAY\n"));
    ASSERT(!range_has(retparm, retwide, "        PLA\n"));

    ASSERT(range_has(retwide, retglb, "        LDY #$012C\n"));
    ASSERT(range_has(retwide, retglb, "        LDA [$0C],Y\n"));
    ASSERT(range_has(retwide, retglb, "        TAY\n"));
    ASSERT(!range_has(retwide, retglb, "        PLA\n"));

    ASSERT(range_has(retglb, retfar,
        "        LDA rag\n"
        "        TAY\n"));
    ASSERT(!range_has(retglb, retfar, "        PLA\n"));

    ASSERT(range_has(retfar, retbyte,
        "        LDA >raf\n"
        "        TAY\n"));
    ASSERT(!range_has(retfar, retbyte, "        PLA\n"));

    ASSERT(range_has(retbyte, retlong, "        SEP #$20\n"));
    ASSERT(range_has(retbyte, retlong, "        PLA\n"));
    ASSERT(!range_has(retbyte, retlong,
        "        LDA 16\n"
        "        TAY\n"));

    ASSERT(range_has(retlong, retadd, "        PLX\n"));
    ASSERT(range_has(retlong, retadd, "        PLA\n"));

    ASSERT(range_has(retadd, end, "        ADC 1,S\n"));
    ASSERT(range_has(retadd, end, "        PLA\n"));
    ASSERT(!range_has(retadd, end,
        "        LDA 18\n"
        "        TAY\n"));

    free(asm_out);
    cg_builder_free(b);
    return 1;
}

/* A direct word negated or complemented and stored to a direct
 * cell is LDA, that operation on A, and STA. Two negations, or
 * two complements, are a copy. Negate then complement is one
 * less. Complement then negate is one more. Logical not stays
 * 0 or 1. A byte and a long stay the address sequence. */
static int test_emit_cell_unary(void) {
    cg_config_t cfg = CG_CONFIG_DEFAULT;
    cfg.native_peephole = false;
    cfg.opt_level = 0;
    cg_builder_t *b = cg_builder_create(&cfg);
    ASSERT(b != NULL);
    cg_decl_global(b, "gun", CG_TYPE_WORD, 2);
    cg_decl_global(b, "guf", CG_TYPE_WORD, 2);

    cg_begin_function(b, "uneg1", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 18, CG_TYPE_WORD);
    cg_emit_unop(b, PC_NGI, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "ucpl1", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 18, CG_TYPE_WORD);
    cg_emit_unop(b, PC_BNT, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "usame", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 16, CG_TYPE_WORD);
    cg_emit_unop(b, PC_NGI, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "udneg", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 18, CG_TYPE_WORD);
    cg_emit_unop(b, PC_NGI, CG_TYPE_WORD);
    cg_emit_unop(b, PC_NGI, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "udcpl", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 18, CG_TYPE_WORD);
    cg_emit_unop(b, PC_BNT, CG_TYPE_WORD);
    cg_emit_unop(b, PC_BNT, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "unegc", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 18, CG_TYPE_WORD);
    cg_emit_unop(b, PC_NGI, CG_TYPE_WORD);
    cg_emit_unop(b, PC_BNT, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "ucpln", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 18, CG_TYPE_WORD);
    cg_emit_unop(b, PC_BNT, CG_TYPE_WORD);
    cg_emit_unop(b, PC_NGI, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "uwide", 0, 0);
    cg_emit_addr_local(b, 300);
    cg_emit_load_local(b, 302, CG_TYPE_WORD);
    cg_emit_unop(b, PC_NGI, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "uparm", 0, 2);
    cg_emit_addr_param(b, 0);
    cg_emit_load_local(b, 16, CG_TYPE_WORD);
    cg_emit_unop(b, PC_BNT, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "uglb", 0, 0);
    cg_emit_addr_global(b, "gun");
    cg_emit_load_local(b, 16, CG_TYPE_WORD);
    cg_emit_unop(b, PC_NGI, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "ufar", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_global_far(b, "guf", CG_TYPE_WORD);
    cg_emit_unop(b, PC_NGI, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "ukept", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 18, CG_TYPE_WORD);
    cg_emit_unop(b, PC_NGI, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_load_local(b, 16, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    cg_begin_function(b, "ulog", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 18, CG_TYPE_WORD);
    cg_emit_unop(b, PC_NOT, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "ubyte", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 18, CG_TYPE_UBYTE);
    cg_emit_unop(b, PC_NGI, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_UBYTE);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "ulong", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 18, CG_TYPE_LONG);
    cg_emit_unop(b, PC_NGI, CG_TYPE_LONG);
    cg_emit_store_indirect(b, CG_TYPE_LONG);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    char *asm_out = generate_to_string(b);
    ASSERT(asm_out != NULL);
    char *uneg1 = strstr(asm_out, "Function: uneg1");
    char *ucpl1 = strstr(asm_out, "Function: ucpl1");
    char *usame = strstr(asm_out, "Function: usame");
    char *udneg = strstr(asm_out, "Function: udneg");
    char *udcpl = strstr(asm_out, "Function: udcpl");
    char *unegc = strstr(asm_out, "Function: unegc");
    char *ucpln = strstr(asm_out, "Function: ucpln");
    char *uwide = strstr(asm_out, "Function: uwide");
    char *uparm = strstr(asm_out, "Function: uparm");
    char *uglb = strstr(asm_out, "Function: uglb");
    char *ufar = strstr(asm_out, "Function: ufar");
    char *ukept = strstr(asm_out, "Function: ukept");
    char *ulog = strstr(asm_out, "Function: ulog");
    char *ubyte = strstr(asm_out, "Function: ubyte");
    char *ulong = strstr(asm_out, "Function: ulong");
    char *end = asm_out + strlen(asm_out);
    ASSERT(uneg1 && ucpl1 && usame && udneg && udcpl && unegc && ucpln &&
           uwide && uparm && uglb && ufar && ukept && ulog && ubyte && ulong);
    ASSERT(uneg1 < ucpl1 && ucpl1 < usame && usame < udneg && udneg < udcpl &&
           udcpl < unegc && unegc < ucpln && ucpln < uwide && uwide < uparm &&
           uparm < uglb && uglb < ufar && ufar < ukept && ukept < ulog &&
           ulog < ubyte && ubyte < ulong);

    ASSERT(range_has(uneg1, ucpl1,
        "        LDA 18\n"
        "        EOR #$FFFF\n"
        "        INA\n"
        "        STA 16\n"));
    ASSERT(!range_has(uneg1, ucpl1, "STA [$02]"));

    ASSERT(range_has(ucpl1, usame,
        "        LDA 18\n"
        "        EOR #$FFFF\n"
        "        STA 16\n"));
    ASSERT(count_line_range(ucpl1, usame, "        INA\n") == 0);

    ASSERT(range_has(usame, udneg,
        "        LDA 16\n"
        "        EOR #$FFFF\n"
        "        INA\n"
        "        STA 16\n"));

    ASSERT(range_has(udneg, udcpl,
        "        LDA 18\n"
        "        STA 16\n"));
    ASSERT(count_line_range(udneg, udcpl, "        EOR #$FFFF\n") == 0);
    ASSERT(count_line_range(udneg, udcpl, "        INA\n") == 0);

    ASSERT(range_has(udcpl, unegc,
        "        LDA 18\n"
        "        STA 16\n"));
    ASSERT(count_line_range(udcpl, unegc, "        EOR #$FFFF\n") == 0);

    ASSERT(range_has(unegc, ucpln,
        "        LDA 18\n"
        "        DEA\n"
        "        STA 16\n"));
    ASSERT(count_line_range(unegc, ucpln, "        EOR #$FFFF\n") == 0);

    ASSERT(range_has(ucpln, uwide,
        "        LDA 18\n"
        "        INA\n"
        "        STA 16\n"));
    ASSERT(count_line_range(ucpln, uwide, "        EOR #$FFFF\n") == 0);

    ASSERT(range_has(uwide, uparm, "        LDY #$012E\n"));
    ASSERT(range_has(uwide, uparm, "        EOR #$FFFF\n"));
    ASSERT(range_has(uwide, uparm, "        INA\n"));
    ASSERT(range_has(uwide, uparm, "        LDY #$012C\n"));
    ASSERT(range_has(uwide, uparm, "        STA [$0C],Y\n"));
    ASSERT(!range_has(uwide, uparm, "STA [$02]"));

    ASSERT(range_has(uparm, uglb,
        "        LDA 16\n"
        "        EOR #$FFFF\n"
        "        STA 4\n"));
    ASSERT(count_line_range(uparm, uglb, "        INA\n") == 0);

    ASSERT(range_has(uglb, ufar,
        "        LDA 16\n"
        "        EOR #$FFFF\n"
        "        INA\n"
        "        STA gun\n"));

    ASSERT(range_has(ufar, ukept,
        "        LDA >guf\n"
        "        EOR #$FFFF\n"
        "        INA\n"
        "        STA 16\n"));
    ASSERT(!range_has(ufar, ukept, "STA [$02]"));

    ASSERT(count_line_range(ukept, ulog, "        PEI 16\n") == 0);
    ASSERT(range_has(ukept, ulog,
        "        LDA 16\n"
        "        TAY\n"));
    ASSERT(!range_has(ukept, ulog, "        PLA\n"));
    ASSERT(range_has(ukept, ulog, "        EOR #$FFFF\n"));
    ASSERT(range_has(ukept, ulog, "        STA 16\n"));

    ASSERT(range_has(ulog, ubyte, "        CMP #$0000\n"));
    /* CG-04: a store through the local's address is a store to its slot. */
    ASSERT(!range_has(ulog, ubyte, "STA [$02]"));
    ASSERT(!range_has(ulog, ubyte, "TDC"));
    ASSERT(range_has(ulog, ubyte, "        STA 16\n"));

    ASSERT(range_has(ubyte, ulong, "        SEP #$20\n"));
    /* CG-04: a store through the local's address is a store to its slot. */
    ASSERT(!range_has(ubyte, ulong, "STA [$02]"));
    ASSERT(!range_has(ubyte, ulong, "TDC"));
    ASSERT(range_has(ubyte, ulong, "        STA 16\n"));

    ASSERT(range_has(ulong, end, "        TDC\n"));
    ASSERT(!range_has(ulong, end, "        STA 16\n"));

    free(asm_out);
    cg_builder_free(b);
    return 1;
}

/* Two direct words compare in place. A branch reads the flags.
 * A store of the boolean is 0 or 1 in A, then STA of that cell.
 * Equality and an unsigned compare use CMP. A signed inequality
 * subtracts, so V is the subtraction's V. A constant operand, a
 * logical not, a kept word, a byte, and a long stay the stack
 * sequence. */
/* 5>a is a<5. A constant on the left of a direct-word compare
 * is that swapped relation: LDA the cell, compare the immediate.
 * Equality and an unsigned compare use CMP. A signed inequality
 * subtracts. A compare that is returned, and a byte, stay on
 * the stack. */
static int test_emit_cell_lcmp(void) {
    cg_config_t cfg = CG_CONFIG_DEFAULT;
    cfg.native_peephole = false;
    cfg.opt_level = 0;
    cg_builder_t *b = cg_builder_create(&cfg);
    ASSERT(b != NULL);

    int eq = cg_new_label(b);
    cg_begin_function(b, "lceq", 0, 0);
    cg_emit_ldc_word(b, 5);
    cg_emit_load_local(b, 16, CG_TYPE_WORD);
    cg_emit_binop(b, PC_EQU, CG_TYPE_WORD);
    cg_emit_fjp(b, eq);
    cg_emit_label(b, eq);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    int ug = cg_new_label(b);
    cg_begin_function(b, "lcugt", 0, 0);
    cg_emit_ldc_word(b, 5);
    cg_emit_load_local(b, 16, CG_TYPE_UWORD);
    cg_emit_binop(b, PC_GRT, CG_TYPE_UWORD);
    cg_emit_fjp(b, ug);
    cg_emit_label(b, ug);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "lcsto", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_ldc_word(b, 5);
    cg_emit_load_local(b, 18, CG_TYPE_WORD);
    cg_emit_binop(b, PC_GRT, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "lcret", 0, 0);
    cg_emit_ldc_word(b, 5);
    cg_emit_load_local(b, 16, CG_TYPE_WORD);
    cg_emit_binop(b, PC_GRT, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    int by = cg_new_label(b);
    cg_begin_function(b, "lcbyte", 0, 0);
    cg_emit_ldc_word(b, 1);
    cg_emit_load_local(b, 22, CG_TYPE_UBYTE);
    cg_emit_binop(b, PC_GRT, CG_TYPE_WORD);
    cg_emit_fjp(b, by);
    cg_emit_label(b, by);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    char *asm_out = generate_to_string(b);
    ASSERT(asm_out != NULL);
    char *lceq = strstr(asm_out, "Function: lceq");
    char *lcugt = strstr(asm_out, "Function: lcugt");
    char *lcsto = strstr(asm_out, "Function: lcsto");
    char *lcret = strstr(asm_out, "Function: lcret");
    char *lcbyte = strstr(asm_out, "Function: lcbyte");
    char *end = asm_out + strlen(asm_out);
    ASSERT(lceq && lcugt && lcsto && lcret && lcbyte);
    ASSERT(lceq < lcugt && lcugt < lcsto && lcsto < lcret && lcret < lcbyte);

    ASSERT(range_has(lceq, lcugt,
        "        LDA 16\n"
        "        CMP #$0005\n"));
    ASSERT(range_has(lceq, lcugt, "        BNE _L"));
    ASSERT(!range_has(lceq, lcugt, "SEC"));
    ASSERT(!range_has(lceq, lcugt, "PEI"));

    ASSERT(range_has(lcugt, lcsto,
        "        LDA 16\n"
        "        CMP #$0005\n"));
    ASSERT(range_has(lcugt, lcsto, "        BCS _L"));
    ASSERT(!range_has(lcugt, lcsto, "SEC"));
    ASSERT(!range_has(lcugt, lcsto, "PEI"));

    ASSERT(range_has(lcsto, lcret,
        "        LDA 18\n"
        "        SEC\n"
        "        SBC #$0005\n"));
    ASSERT(range_has(lcsto, lcret, "LDA #$0001"));
    ASSERT(range_has(lcsto, lcret, "LDA #$0000"));
    ASSERT(range_has(lcsto, lcret, "        STA 16\n"));
    ASSERT(!range_has(lcsto, lcret, "PHA"));
    ASSERT(!range_has(lcsto, lcret, "STA [$02]"));

    ASSERT(range_has(lcret, lcbyte, "        STA 4\n"));
    ASSERT(range_has(lcret, lcbyte, "        PLA\n"));
    ASSERT(!range_has(lcret, lcbyte, "SBC #$0005"));

    ASSERT(range_has(lcbyte, end, "        SEP #$20\n"));
    ASSERT(range_has(lcbyte, end, "        STA 4\n"));

    free(asm_out);
    cg_builder_free(b);
    return 1;
}

static int test_emit_cell_cmp(void) {
    cg_config_t cfg = CG_CONFIG_DEFAULT;
    cfg.native_peephole = false;
    cfg.opt_level = 0;
    cg_builder_t *b = cg_builder_create(&cfg);
    ASSERT(b != NULL);
    cg_decl_global(b, "gsrc", CG_TYPE_WORD, 2);
    cg_decl_global(b, "gdst", CG_TYPE_WORD, 2);
    cg_decl_global(b, "gcf", CG_TYPE_WORD, 2);

    int sgt = cg_new_label(b);
    cg_begin_function(b, "csgt", 0, 0);
    cg_emit_load_local(b, 18, CG_TYPE_WORD);
    cg_emit_load_local(b, 16, CG_TYPE_WORD);
    cg_emit_binop(b, PC_GRT, CG_TYPE_WORD);
    cg_emit_fjp(b, sgt);
    cg_emit_label(b, sgt);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    int sge = cg_new_label(b);
    cg_begin_function(b, "csge", 0, 0);
    cg_emit_load_local(b, 18, CG_TYPE_WORD);
    cg_emit_load_local(b, 16, CG_TYPE_WORD);
    cg_emit_binop(b, PC_GEQ, CG_TYPE_WORD);
    cg_emit_tjp(b, sge);
    cg_emit_label(b, sge);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    int seq = cg_new_label(b);
    cg_begin_function(b, "cseq", 0, 0);
    cg_emit_load_local(b, 18, CG_TYPE_WORD);
    cg_emit_load_local(b, 16, CG_TYPE_WORD);
    cg_emit_binop(b, PC_EQU, CG_TYPE_WORD);
    cg_emit_fjp(b, seq);
    cg_emit_label(b, seq);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    int ugt = cg_new_label(b);
    cg_begin_function(b, "cugt", 0, 0);
    cg_emit_load_local(b, 18, CG_TYPE_UWORD);
    cg_emit_load_local(b, 16, CG_TYPE_UWORD);
    cg_emit_binop(b, PC_GRT, CG_TYPE_UWORD);
    cg_emit_fjp(b, ugt);
    cg_emit_label(b, ugt);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    int ueq = cg_new_label(b);
    cg_begin_function(b, "cueq", 0, 0);
    cg_emit_load_local(b, 18, CG_TYPE_UWORD);
    cg_emit_load_local(b, 16, CG_TYPE_UWORD);
    cg_emit_binop(b, PC_EQU, CG_TYPE_UWORD);
    cg_emit_fjp(b, ueq);
    cg_emit_label(b, ueq);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "cstore", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 18, CG_TYPE_WORD);
    cg_emit_load_local(b, 20, CG_TYPE_WORD);
    cg_emit_binop(b, PC_LES, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "custr", 0, 0);
    cg_emit_addr_local(b, 16);
    cg_emit_load_local(b, 18, CG_TYPE_UWORD);
    cg_emit_load_local(b, 20, CG_TYPE_UWORD);
    cg_emit_binop(b, PC_GEQ, CG_TYPE_UWORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    int wide = cg_new_label(b);
    cg_begin_function(b, "cwide", 0, 0);
    cg_emit_load_local(b, 0x12E, CG_TYPE_WORD);
    cg_emit_load_local(b, 0x12C, CG_TYPE_WORD);
    cg_emit_binop(b, PC_GRT, CG_TYPE_WORD);
    cg_emit_fjp(b, wide);
    cg_emit_label(b, wide);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    int parm = cg_new_label(b);
    cg_begin_function(b, "cparm", 0, 4);
    cg_emit_load_param(b, 0, CG_TYPE_WORD);
    cg_emit_load_param(b, 2, CG_TYPE_WORD);
    cg_emit_binop(b, PC_GRT, CG_TYPE_WORD);
    cg_emit_fjp(b, parm);
    cg_emit_label(b, parm);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "cglob", 0, 0);
    cg_emit_addr_global(b, "gdst");
    cg_emit_load_global(b, "gsrc", CG_TYPE_WORD);
    cg_emit_load_local(b, 16, CG_TYPE_WORD);
    cg_emit_binop(b, PC_GRT, CG_TYPE_WORD);
    cg_emit_store_indirect(b, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    int far = cg_new_label(b);
    cg_begin_function(b, "cfar", 0, 0);
    cg_emit_load_global_far(b, "gcf", CG_TYPE_WORD);
    cg_emit_load_local(b, 16, CG_TYPE_WORD);
    cg_emit_binop(b, PC_GRT, CG_TYPE_WORD);
    cg_emit_fjp(b, far);
    cg_emit_label(b, far);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    int cnv = cg_new_label(b);
    cg_begin_function(b, "ccnv", 0, 0);
    cg_emit_load_local(b, 18, CG_TYPE_WORD);
    cg_emit_convert(b, CG_TYPE_WORD, CG_TYPE_UWORD);
    cg_emit_load_local(b, 20, CG_TYPE_UWORD);
    cg_emit_binop(b, PC_GRT, CG_TYPE_UWORD);
    cg_emit_fjp(b, cnv);
    cg_emit_label(b, cnv);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    int byt = cg_new_label(b);
    cg_begin_function(b, "cbyte", 0, 0);
    cg_emit_load_local(b, 16, CG_TYPE_BYTE);
    cg_emit_load_local(b, 17, CG_TYPE_BYTE);
    cg_emit_binop(b, PC_GRT, CG_TYPE_WORD);
    cg_emit_fjp(b, byt);
    cg_emit_label(b, byt);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    int lng = cg_new_label(b);
    cg_begin_function(b, "clong", 0, 0);
    cg_emit_load_local(b, 16, CG_TYPE_LONG);
    cg_emit_load_local(b, 20, CG_TYPE_LONG);
    cg_emit_binop(b, PC_GRT, CG_TYPE_LONG);
    cg_emit_fjp(b, lng);
    cg_emit_label(b, lng);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    int nt = cg_new_label(b);
    cg_begin_function(b, "cnot", 0, 0);
    cg_emit_load_local(b, 18, CG_TYPE_WORD);
    cg_emit_load_local(b, 16, CG_TYPE_WORD);
    cg_emit_binop(b, PC_GRT, CG_TYPE_WORD);
    cg_emit_unop(b, PC_NOT, CG_TYPE_WORD);
    cg_emit_fjp(b, nt);
    cg_emit_label(b, nt);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    int kl = cg_new_label(b);
    cg_begin_function(b, "ckleft", 0, 0);
    cg_emit_ldc_word(b, 5);
    cg_emit_load_local(b, 16, CG_TYPE_WORD);
    cg_emit_binop(b, PC_GRT, CG_TYPE_WORD);
    cg_emit_fjp(b, kl);
    cg_emit_label(b, kl);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    int kr = cg_new_label(b);
    cg_begin_function(b, "cright", 0, 0);
    cg_emit_load_local(b, 16, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 5);
    cg_emit_binop(b, PC_EQU, CG_TYPE_WORD);
    cg_emit_fjp(b, kr);
    cg_emit_label(b, kr);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "ckept", 0, 0);
    cg_emit_load_local(b, 18, CG_TYPE_WORD);
    cg_emit_load_local(b, 16, CG_TYPE_WORD);
    cg_emit_binop(b, PC_GRT, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    char *asm_out = generate_to_string(b);
    ASSERT(asm_out != NULL);
    char *csgt = strstr(asm_out, "Function: csgt");
    char *csge = strstr(asm_out, "Function: csge");
    char *cseq = strstr(asm_out, "Function: cseq");
    char *cugt = strstr(asm_out, "Function: cugt");
    char *cueq = strstr(asm_out, "Function: cueq");
    char *cstore = strstr(asm_out, "Function: cstore");
    char *custr = strstr(asm_out, "Function: custr");
    char *cwide = strstr(asm_out, "Function: cwide");
    char *cparm = strstr(asm_out, "Function: cparm");
    char *cglob = strstr(asm_out, "Function: cglob");
    char *cfar = strstr(asm_out, "Function: cfar");
    char *ccnv = strstr(asm_out, "Function: ccnv");
    char *cbyte = strstr(asm_out, "Function: cbyte");
    char *clong = strstr(asm_out, "Function: clong");
    char *cnot = strstr(asm_out, "Function: cnot");
    char *ckleft = strstr(asm_out, "Function: ckleft");
    char *cright = strstr(asm_out, "Function: cright");
    char *ckept = strstr(asm_out, "Function: ckept");
    char *end = asm_out + strlen(asm_out);
    ASSERT(csgt && csge && cseq && cugt && cueq && cstore && custr &&
           cwide && cparm && cglob && cfar && ccnv && cbyte && clong &&
           cnot && ckleft && cright && ckept);
    ASSERT(csgt < csge && csge < cseq && cseq < cugt && cugt < cueq &&
           cueq < cstore && cstore < custr && custr < cwide &&
           cwide < cparm && cparm < cglob && cglob < cfar && cfar < ccnv &&
           ccnv < cbyte && cbyte < clong && clong < cnot && cnot < ckleft &&
           ckleft < cright && cright < ckept);

    char line[40];
    snprintf(line, sizeof(line), "        BMI _L%d\n", sgt);
    ASSERT(range_has(csgt, csge,
        "        LDA 18\n"
        "        SEC\n"
        "        SBC 16\n"));
    ASSERT(range_has(csgt, csge, line));
    snprintf(line, sizeof(line), "        BEQ _L%d\n", sgt);
    ASSERT(range_has(csgt, csge, line));
    ASSERT(!range_has(csgt, csge, "        STA 4\n"));
    ASSERT(!range_has(csgt, csge, "LDA #$0001"));
    ASSERT(!range_has(csgt, csge, "PEI"));

    snprintf(line, sizeof(line), "        BPL _L%d\n", sge);
    ASSERT(range_has(csge, cseq,
        "        LDA 18\n"
        "        SEC\n"
        "        SBC 16\n"));
    ASSERT(range_has(csge, cseq, line));
    ASSERT(range_has(csge, cseq, "        EOR #$8000\n"));

    snprintf(line, sizeof(line), "        BNE _L%d\n", seq);
    ASSERT(range_has(cseq, cugt,
        "        LDA 18\n"
        "        CMP 16\n"));
    ASSERT(range_has(cseq, cugt, line));
    ASSERT(!range_has(cseq, cugt, "SEC"));
    ASSERT(!range_has(cseq, cugt, "SBC"));

    snprintf(line, sizeof(line), "        BCC _L%d\n", ugt);
    ASSERT(range_has(cugt, cueq,
        "        LDA 18\n"
        "        CMP 16\n"));
    ASSERT(range_has(cugt, cueq, line));
    snprintf(line, sizeof(line), "        BEQ _L%d\n", ugt);
    ASSERT(range_has(cugt, cueq, line));
    ASSERT(!range_has(cugt, cueq, "SEC"));
    ASSERT(!range_has(cugt, cueq, "SBC"));

    snprintf(line, sizeof(line), "        BNE _L%d\n", ueq);
    ASSERT(range_has(cueq, cstore,
        "        LDA 18\n"
        "        CMP 16\n"));
    ASSERT(range_has(cueq, cstore, line));
    ASSERT(!range_has(cueq, cstore, "SEC"));

    ASSERT(range_has(cstore, custr,
        "        LDA 18\n"
        "        SEC\n"
        "        SBC 20\n"));
    ASSERT(range_has(cstore, custr, "        EOR #$8000\n"));
    ASSERT(range_has(cstore, custr, "LDA #$0001"));
    ASSERT(range_has(cstore, custr, "LDA #$0000"));
    ASSERT(range_has(cstore, custr, "        STA 16\n"));
    ASSERT(!range_has(cstore, custr, "PHA"));
    ASSERT(!range_has(cstore, custr, "STA [$02]"));
    ASSERT(!range_has(cstore, custr, "        STA 4\n"));

    ASSERT(range_has(custr, cwide,
        "        LDA 18\n"
        "        CMP 20\n"));
    ASSERT(range_has(custr, cwide, "LDA #$0001"));
    ASSERT(range_has(custr, cwide, "        STA 16\n"));
    ASSERT(!range_has(custr, cwide, "SEC"));
    ASSERT(!range_has(custr, cwide, "SBC"));
    ASSERT(!range_has(custr, cwide, "PHA"));
    ASSERT(!range_has(custr, cwide, "STA [$02]"));

    ASSERT(range_has(cwide, cparm,
        "        LDY #$012E\n"
        "        LDA [$0C],Y\n"
        "        SEC\n"
        "        LDY #$012C\n"
        "        SBC [$0C],Y\n"));
    ASSERT(!range_has(cwide, cparm, "        STA 4\n"));
    ASSERT(!range_has(cwide, cparm, "PEI"));

    ASSERT(range_has(cparm, cglob,
        "        LDA 4\n"
        "        SEC\n"
        "        SBC 6\n"));
    ASSERT(!range_has(cparm, cglob, "        STA 4\n"));
    ASSERT(!range_has(cparm, cglob, "PEI"));

    ASSERT(range_has(cglob, cfar, "        LDA gsrc\n"));
    ASSERT(range_has(cglob, cfar, "        SEC\n"));
    ASSERT(range_has(cglob, cfar, "        SBC 16\n"));
    ASSERT(range_has(cglob, cfar, "        STA gdst\n"));
    ASSERT(!range_has(cglob, cfar, "STA [$02]"));
    ASSERT(!range_has(cglob, cfar, "PHA"));

    ASSERT(range_has(cfar, ccnv,
        "        LDA >gcf\n"
        "        SEC\n"
        "        SBC 16\n"));
    ASSERT(!range_has(cfar, ccnv, "        STA 4\n"));
    ASSERT(!range_has(cfar, ccnv, "STA [$02]"));

    ASSERT(range_has(ccnv, cbyte,
        "        LDA 18\n"
        "        CMP 20\n"));
    ASSERT(!range_has(ccnv, cbyte, "SEC"));
    ASSERT(!range_has(ccnv, cbyte, "        STA 4\n"));

    ASSERT(range_has(cbyte, clong, "        SEP #$20\n"));
    ASSERT(range_has(cbyte, clong, "        STA 4\n"));

    ASSERT(!range_has(clong, cnot, "~CMP32"));
    ASSERT(range_has(clong, cnot, "        SBC 6\n"));
    ASSERT(!range_has(clong, cnot, "LDA #$0001"));

    ASSERT(range_has(cnot, ckleft, "        STA 4\n"));
    ASSERT(range_has(cnot, ckleft, "        CMP #$0000\n"));

    ASSERT(range_has(ckleft, cright,
        "        LDA 16\n"
        "        SEC\n"
        "        SBC #$0005\n"));
    ASSERT(range_has(ckleft, cright, "        EOR #$8000\n"));
    ASSERT(range_has(ckleft, cright, "        BPL _L"));
    ASSERT(!range_has(ckleft, cright, "        PEI 16\n"));
    ASSERT(!range_has(ckleft, cright, "        STA 4\n"));

    snprintf(line, sizeof(line), "        BNE _L%d\n", kr);
    ASSERT(range_has(cright, ckept, "        CMP #$0005\n"));
    ASSERT(range_has(cright, ckept, line));
    ASSERT(!range_has(cright, ckept, "        SBC 16\n"));

    ASSERT(range_has(ckept, end, "        STA 4\n"));
    ASSERT(range_has(ckept, end, "PHA"));
    ASSERT(range_has(ckept, end, "        PLA\n"));

    free(asm_out);
    cg_builder_free(b);
    return 1;
}

/* A compare whose only consumer is a branch uses the flags it just
 * set. It does not push 0 or 1 and test that word. A compare whose
 * value is kept, a logical NOT of that value, and a 32-bit compare
 * still materialize the boolean. Two direct cells compare in place. */
static int test_emit_cmp_branch(void) {
    cg_config_t cfg = CG_CONFIG_DEFAULT;
    cfg.native_peephole = false;
    cfg.opt_level = 0;
    cg_builder_t *b = cg_builder_create(&cfg);
    ASSERT(b != NULL);

    int gt = cg_new_label(b);
    cg_begin_function(b, "brgt", 2, 0);
    cg_emit_load_local(b, 1, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 1);
    cg_emit_binop(b, PC_GRT, CG_TYPE_WORD);
    cg_emit_fjp(b, gt);
    cg_emit_label(b, gt);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    int geu = cg_new_label(b);
    cg_begin_function(b, "brgeu", 2, 0);
    cg_emit_load_local(b, 1, CG_TYPE_UWORD);
    cg_emit_ldc_word(b, 1);
    cg_emit_binop(b, PC_GEQ, CG_TYPE_UWORD);
    cg_emit_tjp(b, geu);
    cg_emit_label(b, geu);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    int eq = cg_new_label(b);
    cg_begin_function(b, "breq", 2, 0);
    cg_emit_load_local(b, 1, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 5);
    cg_emit_binop(b, PC_EQU, CG_TYPE_WORD);
    cg_emit_fjp(b, eq);
    cg_emit_label(b, eq);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    int ugt0 = cg_new_label(b);
    cg_begin_function(b, "brugt0", 2, 0);
    cg_emit_load_local(b, 1, CG_TYPE_UWORD);
    cg_emit_ldc_word(b, 0);
    cg_emit_binop(b, PC_GRT, CG_TYPE_UWORD);
    cg_emit_fjp(b, ugt0);
    cg_emit_label(b, ugt0);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    int var = cg_new_label(b);
    cg_begin_function(b, "brvar", 4, 0);
    cg_emit_load_local(b, 1, CG_TYPE_WORD);
    cg_emit_load_local(b, 3, CG_TYPE_WORD);
    cg_emit_binop(b, PC_GRT, CG_TYPE_WORD);
    cg_emit_fjp(b, var);
    cg_emit_label(b, var);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    cg_begin_function(b, "brval", 4, 0);
    cg_emit_load_local(b, 1, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 1);
    cg_emit_binop(b, PC_GRT, CG_TYPE_WORD);
    cg_emit_store_local(b, 3, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    int nt = cg_new_label(b);
    cg_begin_function(b, "brnot", 2, 0);
    cg_emit_load_local(b, 1, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 1);
    cg_emit_binop(b, PC_GRT, CG_TYPE_WORD);
    cg_emit_unop(b, PC_NOT, CG_TYPE_WORD);
    cg_emit_fjp(b, nt);
    cg_emit_label(b, nt);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    int lng = cg_new_label(b);
    cg_begin_function(b, "brlong", 8, 0);
    cg_emit_load_local(b, 1, CG_TYPE_LONG);
    cg_emit_load_local(b, 5, CG_TYPE_LONG);
    cg_emit_binop(b, PC_GRT, CG_TYPE_LONG);
    cg_emit_fjp(b, lng);
    cg_emit_label(b, lng);
    cg_emit_return(b, CG_TYPE_VOID);
    cg_end_function(b);

    char *asm_out = generate_to_string(b);
    ASSERT(asm_out != NULL);
    char *brgt = strstr(asm_out, "Function: brgt");
    char *brgeu = strstr(asm_out, "Function: brgeu");
    char *breq = strstr(asm_out, "Function: breq");
    char *brugt0 = strstr(asm_out, "Function: brugt0");
    char *brvar = strstr(asm_out, "Function: brvar");
    char *brval = strstr(asm_out, "Function: brval");
    char *brnot = strstr(asm_out, "Function: brnot");
    char *brlong = strstr(asm_out, "Function: brlong");
    char *end = asm_out + strlen(asm_out);
    ASSERT(brgt && brgeu && breq && brugt0 && brvar && brval && brnot &&
           brlong);
    ASSERT(brgt < brgeu && brgeu < breq && breq < brugt0 && brugt0 < brvar &&
           brvar < brval && brval < brnot && brnot < brlong);

    char line[40];
    snprintf(line, sizeof(line), "        BMI _L%d\n", gt);
    ASSERT(range_has(brgt, brgeu, "        SBC #$0001\n"));
    ASSERT(range_has(brgt, brgeu, line));
    snprintf(line, sizeof(line), "        BEQ _L%d\n", gt);
    ASSERT(range_has(brgt, brgeu, line));
    ASSERT(range_has(brgt, brgeu, "        EOR #$8000\n"));
    ASSERT(!range_has(brgt, brgeu, "LDA #$0000"));
    ASSERT(!range_has(brgt, brgeu, "LDA #$0001"));
    ASSERT(!range_has(brgt, brgeu, "PHA"));

    snprintf(line, sizeof(line), "        BCS _L%d\n", geu);
    ASSERT(range_has(brgeu, breq, "        CMP #$0001\n"));
    ASSERT(range_has(brgeu, breq, line));
    ASSERT(!range_has(brgeu, breq, "LDA #$0000"));
    ASSERT(!range_has(brgeu, breq, "LDA #$0001"));

    snprintf(line, sizeof(line), "        BNE _L%d\n", eq);
    ASSERT(range_has(breq, brugt0, "        CMP #$0005\n"));
    ASSERT(range_has(breq, brugt0, line));
    ASSERT(!range_has(breq, brugt0, "LDA #$0000"));

    snprintf(line, sizeof(line), "        BCC _L%d\n", ugt0);
    ASSERT(range_has(brugt0, brvar, "        SBC #$0000\n"));
    ASSERT(range_has(brugt0, brvar, line));
    snprintf(line, sizeof(line), "        BEQ _L%d\n", ugt0);
    ASSERT(range_has(brugt0, brvar, line));
    ASSERT(!range_has(brugt0, brvar, "CMP #$0000"));

    snprintf(line, sizeof(line), "        BMI _L%d\n", var);
    ASSERT(range_has(brvar, brval,
        "        LDA 1\n"
        "        SEC\n"
        "        SBC 3\n"));
    ASSERT(range_has(brvar, brval, line));
    ASSERT(!range_has(brvar, brval, "LDA #$0001"));
    ASSERT(!range_has(brvar, brval, "        SBC 4\n"));
    ASSERT(!range_has(brvar, brval, "        STA 4\n"));
    ASSERT(!range_has(brvar, brval, "PEI"));

    ASSERT(range_has(brval, brnot, "LDA #$0001"));
    ASSERT(range_has(brval, brnot, "LDA #$0000"));

    ASSERT(range_has(brnot, brlong, "LDA #$0001"));
    ASSERT(range_has(brnot, brlong, "        CMP #$0000\n"));

    ASSERT(!range_has(brlong, end, "~CMP32"));
    ASSERT(range_has(brlong, end, "        SBC 6\n"));
    ASSERT(!range_has(brlong, end, "LDA #$0001"));

    free(asm_out);
    cg_builder_free(b);
    return 1;
}

/* A global plus a constant is the same immediate add. The constant
 * is not pushed. */
static int test_emit_global_const_add(void) {
    cg_config_t cfg = CG_CONFIG_DEFAULT;
    cfg.native_peephole = false;
    cfg.opt_level = 0;
    cg_builder_t *b = cg_builder_create(&cfg);
    ASSERT(b != NULL);

    cg_decl_global(b, "gval", CG_TYPE_WORD, 2);
    cg_begin_function(b, "pea_popped", 0, 0);
    cg_emit_load_global(b, "gval", CG_TYPE_WORD);
    cg_emit_ldc_word(b, 42);
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    char *asm_out = generate_to_string(b);
    ASSERT(asm_out != NULL);
    ASSERT(strstr(asm_out,
        "        LDA 1,S\n"
        "        CLC\n"
        "        ADC #$002A\n"
        "        STA 1,S\n") != NULL);
    /* The global is still pushed. The constant is not. */
    ASSERT(strstr(asm_out, "LDA #$002A") == NULL);
    ASSERT(strstr(asm_out, "PEA #$002A") == NULL);
    free(asm_out);
    cg_builder_free(b);
    return 1;
}

/* Count a whole instruction line in [start, end). */
static int count_line_range(const char *start, const char *end, const char *line) {
    int n = 0;
    size_t len = strlen(line);
    for (const char *p = start; p < end; ) {
        const char *hit = strstr(p, line);
        if (!hit || hit >= end) break;
        n++;
        p = hit + len;
    }
    return n;
}

static int range_has(const char *start, const char *end, const char *needle) {
    const char *hit = strstr(start, needle);
    return hit && hit < end;
}

/* Constant word shifts are the operation itself. The pre-fix emitter
 * pushed the count and called ~SHL16/~LSHR16/~ASHR16. */
static int test_emit_const_shift(void) {
    cg_config_t cfg = CG_CONFIG_DEFAULT;
    cfg.native_peephole = false;
    cfg.opt_level = 0;
    cg_builder_t *b = cg_builder_create(&cfg);
    ASSERT(b != NULL);

    cg_begin_function(b, "shl1", 2, 0);
    cg_emit_load_local(b, 1, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 1);
    cg_emit_binop(b, PC_SHL, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    cg_begin_function(b, "shr4", 2, 0);
    cg_emit_load_local(b, 1, CG_TYPE_UWORD);
    cg_emit_ldc_word(b, 4);
    cg_emit_binop(b, PC_SHR, CG_TYPE_UWORD);
    cg_emit_return(b, CG_TYPE_UWORD);
    cg_end_function(b);

    cg_begin_function(b, "asr2", 2, 0);
    cg_emit_load_local(b, 1, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 2);
    cg_emit_binop(b, PC_ASR, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    /* ~SHL16 masks the count to 4 bits, so 16 shifts as 0. */
    cg_begin_function(b, "shl16", 2, 0);
    cg_emit_load_local(b, 1, CG_TYPE_WORD);
    cg_emit_ldc_word(b, 16);
    cg_emit_binop(b, PC_SHL, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    cg_begin_function(b, "shlvar", 4, 0);
    cg_emit_load_local(b, 1, CG_TYPE_WORD);
    cg_emit_load_local(b, 3, CG_TYPE_WORD);
    cg_emit_binop(b, PC_SHL, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    char *asm_out = generate_to_string(b);
    ASSERT(asm_out != NULL);

    char *shl1 = strstr(asm_out, "Function: shl1");
    char *shr4 = strstr(asm_out, "Function: shr4");
    char *asr2 = strstr(asm_out, "Function: asr2");
    char *shl16 = strstr(asm_out, "Function: shl16");
    char *shlvar = strstr(asm_out, "Function: shlvar");
    ASSERT(shl1 && shr4 && asr2 && shl16 && shlvar);
    ASSERT(shl1 < shr4 && shr4 < asr2 && asr2 < shl16 && shl16 < shlvar);

    ASSERT(count_line_range(shl1, shr4, "        ASL A\n") == 1);
    ASSERT(!range_has(shl1, shr4, "~SHL16"));
    ASSERT(count_line_range(shr4, asr2, "        LSR A\n") == 4);
    ASSERT(!range_has(shr4, asr2, "~LSHR16"));
    ASSERT(count_line_range(asr2, shl16, "        CMP #$8000\n") == 2);
    ASSERT(count_line_range(asr2, shl16, "        ROR A\n") == 2);
    ASSERT(!range_has(asr2, shl16, "~ASHR16"));
    ASSERT(count_line_range(shl16, shlvar, "        ASL A\n") == 0);
    ASSERT(!range_has(shl16, shlvar, "~SHL16"));
    ASSERT(range_has(shlvar, asm_out + strlen(asm_out), "~SHL16"));

    free(asm_out);
    cg_builder_free(b);
    return 1;
}

static int test_emit_pei_local(void) {
    cg_config_t cfg = CG_CONFIG_DEFAULT;
    cfg.native_peephole = false;
    cfg.opt_level = 0;
    cg_builder_t *b = cg_builder_create(&cfg);
    ASSERT(b != NULL);

    cg_begin_function(b, "pei_emit", 4, 0);
    cg_emit_load_local(b, 1, CG_TYPE_WORD);
    cg_emit_load_local(b, 3, CG_TYPE_WORD);
    cg_emit_binop(b, PC_ADI, CG_TYPE_WORD);
    cg_emit_return(b, CG_TYPE_WORD);
    cg_end_function(b);

    char *asm_out = generate_to_string(b);
    ASSERT(asm_out != NULL);
    ASSERT(strstr(asm_out, "        PEI 1\n") != NULL);
    ASSERT(strstr(asm_out, "        PEI 3\n") != NULL);
    ASSERT(strstr(asm_out, "        LDA 1\n") == NULL);
    ASSERT(strstr(asm_out, "        LDA 3\n") == NULL);

    free(asm_out);
    cg_builder_free(b);
    return 1;
}

/* A fresh DP load is LDA dp / PHA. PEI dp is that push in one instruction
 * when nothing still needs A or the N/Z flags LDA set. */
static int test_peephole_pei_local(void) {
    /* The push stays live: the next instruction is another push, not PLA. */
    const char *lines[] = {
        "        LDA 1\n",
        "        PHA\n",
        "        LDA #$0002\n",
        "        PHA\n",
        "        LDA #$0003\n",
    };
    char buf[512];
    int changes = peep_run(lines, 5, buf, sizeof(buf));
    ASSERT(changes > 0);
    ASSERT(strstr(buf, "        PEI 1\n") != NULL);
    ASSERT(strstr(buf, "        PEA #$0002\n") != NULL);
    ASSERT(strstr(buf, "LDA 1") == NULL);
    ASSERT(strstr(buf, "PHA") == NULL);
    return 1;
}

/* A push that the next instruction pops is not a push. PEI/PLA is LDA. */
static int test_peephole_pei_pla_to_lda(void) {
    const char *lines[] = {
        "        PEI 1\n",
        "        PLA\n",
        "        TAY\n",
    };
    char buf[512];
    peep_run(lines, 3, buf, sizeof(buf));
    ASSERT(strstr(buf, "        LDA 1\n") != NULL);
    ASSERT(strstr(buf, "PEI") == NULL);
    ASSERT(strstr(buf, "PLA") == NULL);
    ASSERT(strstr(buf, "TAY") != NULL);
    return 1;
}

/* Store then reload: A already holds the word, so PEI becomes PHA and the
 * PHA/PLA round trip drops once TAY defines the flags. */
static int test_peephole_sta_pei_to_pha(void) {
    const char *lines[] = {
        "        STA 1\n",
        "        PEI 1\n",
        "        PLA\n",
        "        TAY\n",
    };
    char buf[512];
    peep_run(lines, 4, buf, sizeof(buf));
    ASSERT(strstr(buf, "STA 1") != NULL);
    ASSERT(strstr(buf, "TAY") != NULL);
    ASSERT(strstr(buf, "PEI") == NULL);
    ASSERT(strstr(buf, "PHA") == NULL);
    ASSERT(strstr(buf, "PLA") == NULL);
    return 1;
}

/* BEQ reads the N/Z flags LDA set and PHA preserved. PEI would drop them. */
static int test_peephole_pei_keep_flags(void) {
    const char *lines[] = {
        "        LDA 1\n",
        "        PHA\n",
        "        BEQ _L1\n",
    };
    char buf[512];
    peep_run(lines, 3, buf, sizeof(buf));
    ASSERT(strstr(buf, "LDA 1") != NULL);
    ASSERT(strstr(buf, "PHA") != NULL);
    ASSERT(strstr(buf, "PEI") == NULL);
    return 1;
}

/* STA dp / LDA dp / PHA folds the reload away and keeps PHA. PHA is one
 * byte and A already holds the stored word; PEI would be a longer reload. */
static int test_peephole_store_reload_stays_pha(void) {
    const char *lines[] = {
        "        STA 1\n",
        "        LDA 1\n",
        "        PHA\n",
        "        PLA\n",
    };
    char buf[512];
    peep_run(lines, 4, buf, sizeof(buf));
    ASSERT(strstr(buf, "STA 1") != NULL);
    ASSERT(strstr(buf, "PHA") != NULL);
    ASSERT(strstr(buf, "LDA 1") == NULL);
    ASSERT(strstr(buf, "PEI") == NULL);
    return 1;
}

/*===========================================================================
 * Main
 *===========================================================================*/

int main(void) {
    printf("libcg unit tests\n");
    printf("================\n\n");

    TEST(version);
    TEST(builder_lifecycle);
    TEST(pcode_names);
    TEST(label_alloc);
    TEST(ir_build);
    TEST(simple_return);
    TEST(local_variable);
    TEST(global_variable);
    TEST(far_global_variable);
    TEST(near_global_unchanged);
    TEST(word_sub_inplace);
    TEST(arithmetic);
    TEST(control_flow);
    TEST(function_call);
    TEST(string_constant);
    TEST(multiple_functions);
    TEST(ir_dump);
    TEST(file_format);

    /* P-code optimizer tests */
    TEST(const_fold_result);
    TEST(const_fold_smaller);
    TEST(const_widen_fold);
    TEST(strength_reduce);
    TEST(identity_elim);
    TEST(branch_simplify);
    TEST(dead_code_removal);
    TEST(comparison_fold);
    TEST(unsigned_comparison_fold);
    TEST(chained_fold);

    /* Native peephole tests */
    TEST(peephole_lda_pha_to_pea);
    TEST(peephole_store_load_dp);
    TEST(peephole_smaller);
    TEST(peephole_cmp_zero_elim);
    TEST(peephole_redundant_load);
    TEST(peephole_pla_pha_keep_a_live);
    TEST(peephole_pla_pha_delete_a_dead);
    TEST(peephole_pha_pla_keep_flags_live);
    TEST(peephole_pha_pla_delete_flags_dead);
    TEST(peephole_pla_pha_formed_by_deletion);
    TEST(peephole_store_load_dp_keep_flags_live);
    TEST(peephole_store_load_dp_delete_flags_dead);
    TEST(peephole_branch_cmp_elim);

    TEST(peephole_pei_local);
    TEST(peephole_pei_keep_flags);
    TEST(peephole_pei_pla_to_lda);
    TEST(peephole_sta_pei_to_pha);
    TEST(peephole_store_reload_stays_pha);
    TEST(emit_pei_local);
    TEST(emit_const_shift);
    TEST(emit_const_alu);
    TEST(emit_const_unary);
    TEST(emit_const_cmp);
    TEST(emit_const_cond);
    TEST(emit_const_store);
    TEST(emit_ptr_kstore);
    TEST(emit_ptr_vstore);
    TEST(emit_ptr_bstore);
    TEST(emit_ptr_bvstore);
    TEST(emit_ptr_lstore);
    TEST(emit_ptr_lvstore);
    TEST(emit_ptr_bwstore);
    TEST(emit_ptr_qstore);
    TEST(emit_ptr_qvstore);
    TEST(emit_ptr_wload);
    TEST(emit_field_word);
    TEST(emit_field_more);
    TEST(emit_field_long);
    TEST(emit_field_quad);
    TEST(emit_field_widen);
    TEST(emit_ptr_bload);
    TEST(emit_ptr_wret);
    TEST(emit_index);
    TEST(emit_neg_index);
    TEST(emit_ptr_sub);
    TEST(emit_long_index);
    TEST(emit_ptr_field);
    TEST(emit_global_field);
    TEST(emit_long_widen);
    TEST(emit_float_copy);
    TEST(emit_int_float_storage);
    TEST(emit_float_s2d);
    TEST(emit_float_narrow);
    TEST(emit_wide_ptr);
    TEST(emit_global_ptr);
    TEST(emit_global_index);
    TEST(emit_ptr_lload);
    TEST(emit_ptr_qload);
    TEST(emit_const_mul);
    TEST(emit_const_div);
    TEST(emit_const_sdiv);
    TEST(emit_direct_rmw);
    TEST(emit_cell_alu);
    TEST(emit_cell_shift);
    TEST(emit_cell_kshift);
    TEST(emit_cell_scale);
    TEST(emit_cell_mleft);
    TEST(emit_cell_lad);
    TEST(emit_cell_sleft);
    TEST(emit_cell_ret);
    TEST(emit_cell_unary);
    TEST(emit_cell_cmp);
    TEST(emit_cell_lcmp);
    TEST(emit_cell_copy);
    TEST(emit_cell_binop);
    TEST(emit_cell_kbin);
    TEST(emit_cmp_branch);
    TEST(emit_pea_kept_const);
    TEST(emit_global_const_add);

    /* Type-conversion codegen tests */
    TEST(cnv_byte_to_long_sign_extend);

    /* SSA optimization tests */
    TEST(ssa_const_prop);
    TEST(ssa_dead_store);
    TEST(ssa_o2_produces_output);

    /* DAG tests (use raw IR nodes) */
    TEST(dag_basic_blocks);
    TEST(dag_dominators);

    printf("\n%d/%d tests passed\n", tests_passed, tests_run);
    return (tests_passed == tests_run) ? 0 : 1;
}
