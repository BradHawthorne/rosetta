/**
 * @file test_preproc.c
 * @brief Unit tests for cciigs C preprocessor
 */

#include "cc_internal.h"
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

/* Helper: preprocess and collect token types */
static int preproc_collect(const char *src, cc_token_type_t *out, int max) {
    cc_scanner_t scanner;
    cc_scanner_init(&scanner, src, strlen(src), "test");
    cc_preproc_t *pp = cc_preproc_create(&scanner);

    int count = 0;
    for (;;) {
        cc_token_t tok = cc_preproc_next(pp);
        if (tok.type == TOK_EOF) break;
        if (tok.type == TOK_STRING_LIT) free((void*)tok.val.str.data);
        if (count < max) out[count] = tok.type;
        count++;
    }

    cc_preproc_free(pp);
    cc_scanner_free(&scanner);
    return count;
}

/*===========================================================================
 * Tests
 *===========================================================================*/

static int test_passthrough(void) {
    /* No directives: tokens pass through unchanged */
    cc_token_type_t types[10];
    int n = preproc_collect("int x;", types, 10);
    ASSERT(n == 3);
    ASSERT(types[0] == TOK_INT);
    ASSERT(types[1] == TOK_IDENT);
    ASSERT(types[2] == TOK_SEMICOLON);
    return 1;
}

static int test_ifdef_defined(void) {
    const char *src =
        "#define FOO\n"
        "#ifdef FOO\n"
        "int x;\n"
        "#endif\n";
    cc_token_type_t types[10];
    int n = preproc_collect(src, types, 10);
    ASSERT(n == 3);  /* int x ; */
    ASSERT(types[0] == TOK_INT);
    return 1;
}

static int test_ifdef_undefined(void) {
    const char *src =
        "#ifdef FOO\n"
        "int x;\n"
        "#endif\n"
        "char y;\n";
    cc_token_type_t types[10];
    int n = preproc_collect(src, types, 10);
    ASSERT(n == 3);  /* char y ; */
    ASSERT(types[0] == TOK_CHAR);
    return 1;
}

static int test_ifndef(void) {
    const char *src =
        "#ifndef GUARD\n"
        "#define GUARD\n"
        "int x;\n"
        "#endif\n";
    cc_token_type_t types[10];
    int n = preproc_collect(src, types, 10);
    ASSERT(n == 3);  /* int x ; */
    ASSERT(types[0] == TOK_INT);
    return 1;
}

static int test_ifdef_else(void) {
    const char *src =
        "#ifdef FOO\n"
        "int x;\n"
        "#else\n"
        "char y;\n"
        "#endif\n";
    cc_token_type_t types[10];
    int n = preproc_collect(src, types, 10);
    ASSERT(n == 3);  /* char y ; */
    ASSERT(types[0] == TOK_CHAR);
    return 1;
}

static int test_undef(void) {
    const char *src =
        "#define FOO\n"
        "#undef FOO\n"
        "#ifdef FOO\n"
        "int x;\n"
        "#endif\n"
        "char y;\n";
    cc_token_type_t types[10];
    int n = preproc_collect(src, types, 10);
    ASSERT(n == 3);  /* char y ; */
    ASSERT(types[0] == TOK_CHAR);
    return 1;
}

static int test_nested_ifdef(void) {
    const char *src =
        "#define A\n"
        "#define B\n"
        "#ifdef A\n"
        "#ifdef B\n"
        "int x;\n"
        "#endif\n"
        "#endif\n";
    cc_token_type_t types[10];
    int n = preproc_collect(src, types, 10);
    ASSERT(n == 3);  /* int x ; */
    ASSERT(types[0] == TOK_INT);
    return 1;
}

static int test_predefined_macros(void) {
    cc_scanner_t scanner;
    const char *src = "";
    cc_scanner_init(&scanner, src, 0, "test");
    cc_preproc_t *pp = cc_preproc_create(&scanner);

    ASSERT(cc_preproc_defined(pp, "__CCIIGS__"));
    ASSERT(cc_preproc_defined(pp, "__APPLE_IIGS__"));
    ASSERT(cc_preproc_defined(pp, "__STDC__"));
    ASSERT(!cc_preproc_defined(pp, "__NONEXISTENT__"));

    cc_preproc_free(pp);
    cc_scanner_free(&scanner);
    return 1;
}

static int test_define_api(void) {
    cc_scanner_t scanner;
    const char *src = "";
    cc_scanner_init(&scanner, src, 0, "test");
    cc_preproc_t *pp = cc_preproc_create(&scanner);

    cc_preproc_define(pp, "MY_MACRO", "42");
    ASSERT(cc_preproc_defined(pp, "MY_MACRO"));

    cc_preproc_undef(pp, "MY_MACRO");
    ASSERT(!cc_preproc_defined(pp, "MY_MACRO"));

    cc_preproc_free(pp);
    cc_scanner_free(&scanner);
    return 1;
}

static int test_long_if_expr_not_truncated(void) {
    /* Regression: read_to_eol() used a fixed 4096-byte buffer that silently
     * truncated long #if/#elif expressions.  Build a #if whose expression is
     * well over 4 KB ("N == 1+1+...+1", exactly N ones).  Fully read it
     * evaluates true and the guarded block is emitted; if the tail is
     * truncated the sum is short of N, the comparison is false, and the block
     * is dropped — so the token count distinguishes the two. */
    const int N = 2100;                       /* "N == " + N*2 chars of "1+" > 4 KB */
    size_t bufsz = (size_t)N * 2 + 128;
    char *src = malloc(bufsz);
    ASSERT(src != NULL);
    int off = 0;
    off += snprintf(src + off, bufsz - off, "#if %d == ", N);
    for (int i = 0; i < N; i++)
        off += snprintf(src + off, bufsz - (size_t)off, "%s1", i ? "+" : "");
    off += snprintf(src + off, bufsz - (size_t)off, "\nint x;\n#endif\n");

    cc_token_type_t types[10];
    int n = preproc_collect(src, types, 10);
    free(src);
    ASSERT(n == 3);                 /* int x ; — full expression evaluated true */
    ASSERT(types[0] == TOK_INT);
    return 1;
}

/*===========================================================================
 * Main
 *===========================================================================*/

int main(void) {
    printf("cciigs preprocessor tests\n");
    printf("=========================\n\n");

    TEST(passthrough);
    TEST(ifdef_defined);
    TEST(ifdef_undefined);
    TEST(ifndef);
    TEST(ifdef_else);
    TEST(undef);
    TEST(nested_ifdef);
    TEST(predefined_macros);
    TEST(define_api);
    TEST(long_if_expr_not_truncated);

    printf("\n%d/%d tests passed\n", tests_passed, tests_run);
    return (tests_passed == tests_run) ? 0 : 1;
}
