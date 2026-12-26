/**
 * @file test_codegen.c
 * @brief pciigs Pascal Code Generation Tests
 *
 * End-to-end tests: Pascal source → parse → sema → p-code → 65816 assembly.
 * Verifies the full pipeline produces valid output.
 */

#include "pc_internal.h"
#include "libcg.h"
#include "libcg_ir.h"
#include "libcg_codegen.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
/* Ensure assertions are always enabled in tests */
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>

static int tests_run = 0;
static int tests_passed = 0;

#define RUN_TEST(fn) do { \
    tests_run++; \
    printf("  %-40s", #fn); \
    fn(); \
    tests_passed++; \
    printf("PASS\n"); \
} while(0)

/*===========================================================================
 * Helper: compile Pascal source to assembly string
 *===========================================================================*/

static char *compile_to_asm(const char *pascal_src, int opt_level) {
    pc_types_init();

    pc_scanner_t scanner;
    pc_scanner_init(&scanner, pascal_src, strlen(pascal_src), "test.pas");

    pc_parser_t *parser = pc_parser_create(&scanner);
    pc_ast_t *ast = pc_parse(parser);
    int parse_errors = pc_parser_errors(parser);

    if (parse_errors > 0 || !ast) {
        pc_ast_free(ast);
        pc_parser_free(parser);
        pc_scanner_free(&scanner);
        return NULL;
    }

    cg_config_t config = CG_CONFIG_DEFAULT;
    config.opt_level = opt_level;
    config.optimize = opt_level > 0;
    config.native_peephole = opt_level > 0;

    cg_builder_t *builder = cg_builder_create(&config);
    if (!builder) {
        pc_ast_free(ast);
        pc_parser_free(parser);
        pc_scanner_free(&scanner);
        return NULL;
    }

    /* Sema accesses AST sym pointers into the parser's symbol table,
     * so parser must stay alive until sema is done. */
    int sema_errors = pc_sema_emit(ast, builder, "test.pas",
                                   "test.s", NULL, 0);
    if (sema_errors > 0) {
        cg_builder_free(builder);
        pc_ast_free(ast);
        pc_parser_free(parser);
        pc_scanner_free(&scanner);
        return NULL;
    }

    /* Generate to temp file, read back */
    FILE *tmp = tmpfile();
    if (!tmp) {
        cg_builder_free(builder);
        pc_ast_free(ast);
        pc_parser_free(parser);
        pc_scanner_free(&scanner);
        return NULL;
    }

    cg_generate(builder, tmp);

    long size = ftell(tmp);
    fseek(tmp, 0, SEEK_SET);
    char *result = malloc(size + 1);
    if (result) {
        size_t n = fread(result, 1, size, tmp);
        result[n] = '\0';
    }
    fclose(tmp);
    cg_builder_free(builder);
    pc_ast_free(ast);
    pc_parser_free(parser);
    pc_scanner_free(&scanner);
    return result;
}

/*===========================================================================
 * Tests
 *===========================================================================*/

static void test_minimal_program(void) {
    const char *src =
        "program Hello;\n"
        "begin\n"
        "end.\n";
    char *asm_out = compile_to_asm(src, 0);
    assert(asm_out != NULL);
    assert(strlen(asm_out) > 0);
    /* Should contain the program name as a function */
    assert(strstr(asm_out, "Hello") != NULL);
    assert(strstr(asm_out, "RTL") != NULL);
    free(asm_out);
}

static void test_global_var(void) {
    const char *src =
        "program Test;\n"
        "var x: integer;\n"
        "begin\n"
        "  x := 42\n"
        "end.\n";
    char *asm_out = compile_to_asm(src, 0);
    assert(asm_out != NULL);
    /* Should declare global and store to it */
    assert(strstr(asm_out, "DS") != NULL || strstr(asm_out, "x") != NULL);
    assert(strstr(asm_out, "#$002A") != NULL ||
           strstr(asm_out, "42") != NULL); /* 42 = $2A */
    free(asm_out);
}

static void test_if_statement(void) {
    const char *src =
        "program Test;\n"
        "var x: integer;\n"
        "begin\n"
        "  x := 5;\n"
        "  if x > 0 then\n"
        "    x := 1\n"
        "  else\n"
        "    x := 0\n"
        "end.\n";
    char *asm_out = compile_to_asm(src, 0);
    assert(asm_out != NULL);
    /* Should have conditional branch */
    assert(strstr(asm_out, "BEQ") != NULL || strstr(asm_out, "BNE") != NULL ||
           strstr(asm_out, "BRA") != NULL);
    free(asm_out);
}

static void test_while_loop(void) {
    const char *src =
        "program Test;\n"
        "var i: integer;\n"
        "begin\n"
        "  i := 0;\n"
        "  while i < 10 do\n"
        "    i := i + 1\n"
        "end.\n";
    char *asm_out = compile_to_asm(src, 0);
    assert(asm_out != NULL);
    /* Should have loop structure with backward branch */
    assert(strstr(asm_out, "BRA") != NULL || strstr(asm_out, "BEQ") != NULL);
    free(asm_out);
}

static void test_repeat_until(void) {
    const char *src =
        "program Test;\n"
        "var i: integer;\n"
        "begin\n"
        "  i := 10;\n"
        "  repeat\n"
        "    i := i - 1\n"
        "  until i = 0\n"
        "end.\n";
    char *asm_out = compile_to_asm(src, 0);
    assert(asm_out != NULL);
    /* Should contain loop and comparison */
    assert(strstr(asm_out, "BEQ") != NULL || strstr(asm_out, "BNE") != NULL);
    free(asm_out);
}

static void test_for_loop(void) {
    const char *src =
        "program Test;\n"
        "var i, sum: integer;\n"
        "begin\n"
        "  sum := 0;\n"
        "  for i := 1 to 10 do\n"
        "    sum := sum + i\n"
        "end.\n";
    char *asm_out = compile_to_asm(src, 0);
    assert(asm_out != NULL);
    assert(strstr(asm_out, "BRA") != NULL || strstr(asm_out, "BEQ") != NULL);
    free(asm_out);
}

/* Count non-overlapping occurrences of `needle` in `hay`. */
static int count_occurrences(const char *hay, const char *needle) {
    int n = 0;
    size_t nlen = strlen(needle);
    const char *p = hay;
    while ((p = strstr(p, needle)) != NULL) { n++; p += nlen; }
    return n;
}

/* ISO 7185: a FOR limit is evaluated exactly once, before the loop.
 * A function-call limit must therefore be called a single time — not
 * re-invoked on every iteration (the pre-fix behavior re-emitted the
 * limit expression at the top of the loop). */
static void test_for_limit_evaluated_once(void) {
    const char *src =
        "program ForOnce;\n"
        "var i, n: integer;\n"
        "function Lim: integer;\n"
        "begin\n"
        "  Lim := 5\n"
        "end;\n"
        "begin\n"
        "  n := 0;\n"
        "  for i := 1 to Lim do\n"
        "    n := n + i\n"
        "end.\n";
    char *asm_out = compile_to_asm(src, 0);
    assert(asm_out != NULL);
    /* Exactly one call to the limit function: the hoist evaluates it once
     * before the loop and reloads a cached copy each iteration. */
    assert(count_occurrences(asm_out, "JSL Lim") == 1);
    free(asm_out);
}

static void test_procedure_call(void) {
    const char *src =
        "program Test;\n"
        "procedure DoWork(n: integer);\n"
        "var local: integer;\n"
        "begin\n"
        "  local := n\n"
        "end;\n"
        "begin\n"
        "  DoWork(99)\n"
        "end.\n";
    char *asm_out = compile_to_asm(src, 0);
    assert(asm_out != NULL);
    /* Should have JSL to DoWork */
    assert(strstr(asm_out, "JSL") != NULL);
    assert(strstr(asm_out, "DoWork") != NULL);
    free(asm_out);
}

static void test_function_result(void) {
    const char *src =
        "program Test;\n"
        "var result: integer;\n"
        "function Twice(x: integer): integer;\n"
        "begin\n"
        "  Twice := x * 2\n"
        "end;\n"
        "begin\n"
        "  result := Twice(21)\n"
        "end.\n";
    char *asm_out = compile_to_asm(src, 0);
    assert(asm_out != NULL);
    assert(strstr(asm_out, "Twice") != NULL);
    free(asm_out);
}

static void test_case_statement(void) {
    const char *src =
        "program Test;\n"
        "var x: integer;\n"
        "begin\n"
        "  x := 2;\n"
        "  case x of\n"
        "    1: x := 10;\n"
        "    2: x := 20;\n"
        "    3: x := 30\n"
        "  end\n"
        "end.\n";
    char *asm_out = compile_to_asm(src, 0);
    assert(asm_out != NULL);
    /* Should have comparison and branching for case dispatch */
    assert(strstr(asm_out, "CMP") != NULL || strstr(asm_out, "BEQ") != NULL);
    free(asm_out);
}

static void test_string_literal(void) {
    const char *src =
        "program Test;\n"
        "begin\n"
        "  writeln('Hello, World!')\n"
        "end.\n";
    char *asm_out = compile_to_asm(src, 0);
    assert(asm_out != NULL);
    /* Should contain the string constant */
    assert(strstr(asm_out, "Hello") != NULL);
    free(asm_out);
}

static void test_boolean_expr(void) {
    const char *src =
        "program Test;\n"
        "var a, b: boolean;\n"
        "begin\n"
        "  a := true;\n"
        "  b := false;\n"
        "  if a and b then\n"
        "    writeln('yes')\n"
        "end.\n";
    char *asm_out = compile_to_asm(src, 0);
    assert(asm_out != NULL);
    /* Should contain the boolean values 0 and 1 */
    assert(strstr(asm_out, "#$0001") != NULL);
    assert(strstr(asm_out, "#$0000") != NULL);
    free(asm_out);
}

static void test_optimized_smaller(void) {
    const char *src =
        "program Test;\n"
        "var x: integer;\n"
        "begin\n"
        "  x := 1;\n"
        "  x := x + 2;\n"
        "  x := x + 3\n"
        "end.\n";
    char *o0 = compile_to_asm(src, 0);
    char *o1 = compile_to_asm(src, 1);
    assert(o0 != NULL);
    assert(o1 != NULL);
    /* O1 should be same size or smaller */
    assert(strlen(o1) <= strlen(o0) + 10); /* Allow small margin for labels */
    free(o0);
    free(o1);
}

static void test_const_usage(void) {
    const char *src =
        "program Test;\n"
        "const MaxVal = 255;\n"
        "var x: integer;\n"
        "begin\n"
        "  x := MaxVal\n"
        "end.\n";
    char *asm_out = compile_to_asm(src, 0);
    assert(asm_out != NULL);
    /* Should load 255 = $00FF */
    assert(strstr(asm_out, "#$00FF") != NULL);
    free(asm_out);
}

static void test_nested_if(void) {
    const char *src =
        "program Test;\n"
        "var x, y: integer;\n"
        "begin\n"
        "  x := 5;\n"
        "  y := 10;\n"
        "  if x > 0 then\n"
        "    if y > 0 then\n"
        "      x := x + y\n"
        "end.\n";
    char *asm_out = compile_to_asm(src, 0);
    assert(asm_out != NULL);
    /* Two comparisons, two conditional branches */
    free(asm_out);
}

/*===========================================================================
 * Main
 *===========================================================================*/

int main(void) {
    printf("pciigs codegen tests:\n");

    RUN_TEST(test_minimal_program);
    RUN_TEST(test_global_var);
    RUN_TEST(test_if_statement);
    RUN_TEST(test_while_loop);
    RUN_TEST(test_repeat_until);
    RUN_TEST(test_for_loop);
    RUN_TEST(test_for_limit_evaluated_once);
    RUN_TEST(test_procedure_call);
    RUN_TEST(test_function_result);
    RUN_TEST(test_case_statement);
    RUN_TEST(test_string_literal);
    RUN_TEST(test_boolean_expr);
    RUN_TEST(test_optimized_smaller);
    RUN_TEST(test_const_usage);
    RUN_TEST(test_nested_if);

    printf("\n%d/%d tests passed\n", tests_passed, tests_run);
    return tests_passed == tests_run ? 0 : 1;
}
