/**
 * @file test_scanner.c
 * @brief pciigs Pascal Scanner Unit Tests
 */

#include "pc_internal.h"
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
 * Helper
 *===========================================================================*/

static pc_token_t scan_one(const char *src) {
    pc_scanner_t s;
    pc_scanner_init(&s, src, strlen(src), "test");
    pc_token_t tok = pc_scan(&s);
    pc_scanner_free(&s);
    return tok;
}

static void scan_all(const char *src, pc_token_type_t *types, int max, int *count) {
    pc_scanner_t s;
    pc_scanner_init(&s, src, strlen(src), "test");
    *count = 0;
    for (;;) {
        pc_token_t tok = pc_scan(&s);
        if (tok.type == PC_TOK_EOF) break;
        if (tok.type == PC_TOK_STRING_LIT) free((void *)tok.val.str.data);
        if (*count < max) types[(*count)++] = tok.type;
    }
    pc_scanner_free(&s);
}

/*===========================================================================
 * Tests
 *===========================================================================*/

static void test_integer_literal(void) {
    pc_token_t tok = scan_one("42");
    assert(tok.type == PC_TOK_INT_LIT);
    assert(tok.val.int_val == 42);
}

static void test_hex_literal(void) {
    pc_token_t tok = scan_one("$FF");
    assert(tok.type == PC_TOK_INT_LIT);
    assert(tok.val.int_val == 255);
}

static void test_real_literal(void) {
    pc_token_t tok = scan_one("3.14");
    assert(tok.type == PC_TOK_REAL_LIT);
    assert(tok.val.real_val > 3.13 && tok.val.real_val < 3.15);
}

static void test_real_exponent(void) {
    pc_token_t tok = scan_one("1.0E5");
    assert(tok.type == PC_TOK_REAL_LIT);
    assert(tok.val.real_val > 99999.0 && tok.val.real_val < 100001.0);
}

static void test_string_literal(void) {
    pc_token_t tok = scan_one("'Hello World'");
    assert(tok.type == PC_TOK_STRING_LIT);
    assert(strcmp(tok.val.str.data, "Hello World") == 0);
    free((void *)tok.val.str.data);
}

static void test_char_literal(void) {
    pc_token_t tok = scan_one("'A'");
    assert(tok.type == PC_TOK_CHAR_LIT);
    assert(tok.val.char_val == 'A');
}

static void test_char_ordinal(void) {
    pc_token_t tok = scan_one("#65");
    assert(tok.type == PC_TOK_CHAR_LIT);
    assert(tok.val.char_val == 65);
}

static void test_escaped_quote(void) {
    pc_token_t tok = scan_one("'it''s'");
    assert(tok.type == PC_TOK_STRING_LIT);
    assert(strcmp(tok.val.str.data, "it's") == 0);
    free((void *)tok.val.str.data);
}

static void test_keywords(void) {
    pc_token_t tok;
    tok = scan_one("BEGIN");  assert(tok.type == PC_TOK_BEGIN);
    tok = scan_one("begin");  assert(tok.type == PC_TOK_BEGIN);
    tok = scan_one("Begin");  assert(tok.type == PC_TOK_BEGIN);
    tok = scan_one("end");    assert(tok.type == PC_TOK_END);
    tok = scan_one("if");     assert(tok.type == PC_TOK_IF);
    tok = scan_one("then");   assert(tok.type == PC_TOK_THEN);
    tok = scan_one("else");   assert(tok.type == PC_TOK_ELSE);
    tok = scan_one("while");  assert(tok.type == PC_TOK_WHILE);
    tok = scan_one("repeat"); assert(tok.type == PC_TOK_REPEAT);
    tok = scan_one("until");  assert(tok.type == PC_TOK_UNTIL);
    tok = scan_one("for");    assert(tok.type == PC_TOK_FOR);
    tok = scan_one("to");     assert(tok.type == PC_TOK_TO);
    tok = scan_one("downto"); assert(tok.type == PC_TOK_DOWNTO);
    tok = scan_one("case");   assert(tok.type == PC_TOK_CASE);
    tok = scan_one("of");     assert(tok.type == PC_TOK_OF);
    tok = scan_one("procedure"); assert(tok.type == PC_TOK_PROCEDURE);
    tok = scan_one("function");  assert(tok.type == PC_TOK_FUNCTION);
    tok = scan_one("var");    assert(tok.type == PC_TOK_VAR);
    tok = scan_one("const");  assert(tok.type == PC_TOK_CONST);
    tok = scan_one("type");   assert(tok.type == PC_TOK_TYPE);
    tok = scan_one("array");  assert(tok.type == PC_TOK_ARRAY);
    tok = scan_one("record"); assert(tok.type == PC_TOK_RECORD);
    tok = scan_one("set");    assert(tok.type == PC_TOK_SET);
    tok = scan_one("nil");    assert(tok.type == PC_TOK_NIL);
    tok = scan_one("true");   assert(tok.type == PC_TOK_TRUE);
    tok = scan_one("false");  assert(tok.type == PC_TOK_FALSE);
}

static void test_operators(void) {
    pc_token_type_t types[32];
    int count;
    scan_all(":= <> <= >= + - * / = < > .. ^", types, 32, &count);
    assert(count == 13);
    assert(types[0] == PC_TOK_ASSIGN);
    assert(types[1] == PC_TOK_NE);
    assert(types[2] == PC_TOK_LE);
    assert(types[3] == PC_TOK_GE);
    assert(types[4] == PC_TOK_PLUS);
    assert(types[5] == PC_TOK_MINUS);
    assert(types[6] == PC_TOK_STAR);
    assert(types[7] == PC_TOK_SLASH);
    assert(types[8] == PC_TOK_EQ);
    assert(types[9] == PC_TOK_LT);
    assert(types[10] == PC_TOK_GT);
    assert(types[11] == PC_TOK_DOTDOT);
    assert(types[12] == PC_TOK_CARET);
}

static void test_delimiters(void) {
    pc_token_type_t types[32];
    int count;
    scan_all("( ) [ ] . , ; :", types, 32, &count);
    assert(count == 8);
    assert(types[0] == PC_TOK_LPAREN);
    assert(types[1] == PC_TOK_RPAREN);
    assert(types[2] == PC_TOK_LBRACKET);
    assert(types[3] == PC_TOK_RBRACKET);
    assert(types[4] == PC_TOK_DOT);
    assert(types[5] == PC_TOK_COMMA);
    assert(types[6] == PC_TOK_SEMICOLON);
    assert(types[7] == PC_TOK_COLON);
}

static void test_brace_comment(void) {
    pc_token_type_t types[32];
    int count;
    scan_all("begin { this is a comment } end", types, 32, &count);
    assert(count == 2);
    assert(types[0] == PC_TOK_BEGIN);
    assert(types[1] == PC_TOK_END);
}

static void test_paren_star_comment(void) {
    pc_token_type_t types[32];
    int count;
    scan_all("begin (* comment *) end", types, 32, &count);
    assert(count == 2);
    assert(types[0] == PC_TOK_BEGIN);
    assert(types[1] == PC_TOK_END);
}

static void test_line_comment(void) {
    pc_token_type_t types[32];
    int count;
    scan_all("begin // comment\nend", types, 32, &count);
    assert(count == 2);
    assert(types[0] == PC_TOK_BEGIN);
    assert(types[1] == PC_TOK_END);
}

static void test_program_header(void) {
    pc_token_type_t types[32];
    int count;
    scan_all("program Hello;", types, 32, &count);
    assert(count == 3);
    assert(types[0] == PC_TOK_PROGRAM);
    assert(types[1] == PC_TOK_IDENT);
    assert(types[2] == PC_TOK_SEMICOLON);
}

static void test_identifier(void) {
    pc_token_t tok = scan_one("MyVariable");
    assert(tok.type == PC_TOK_IDENT);
    char *text = pc_token_text(&tok);
    assert(strcmp(text, "MyVariable") == 0);
    free(text);
}

static void test_case_insensitive_keyword(void) {
    pc_token_t tok;
    tok = scan_one("PROGRAM");  assert(tok.type == PC_TOK_PROGRAM);
    tok = scan_one("program");  assert(tok.type == PC_TOK_PROGRAM);
    tok = scan_one("Program");  assert(tok.type == PC_TOK_PROGRAM);
    tok = scan_one("pRoGrAm");  assert(tok.type == PC_TOK_PROGRAM);
}

static void test_peek(void) {
    pc_scanner_t s;
    const char *src = "begin end";
    pc_scanner_init(&s, src, strlen(src), "test");
    pc_token_t peeked = pc_peek(&s);
    assert(peeked.type == PC_TOK_BEGIN);
    pc_token_t consumed = pc_scan(&s);
    assert(consumed.type == PC_TOK_BEGIN);
    pc_token_t next = pc_scan(&s);
    assert(next.type == PC_TOK_END);
    pc_scanner_free(&s);
}

/* Phase 19: regression for $I-include use-after-free.  Pre-fix, popping
 * an $I include freed the include's source/filename strings — but tokens
 * scanned from inside the include still held tok.file / tok.start
 * pointers into that freed memory.  Sema (running after parsing) would
 * then dereference dangling pointers, producing garbled error attribution
 * like "\:782: error: ...".  Post-fix the strings live in a scanner-level
 * pool until pc_scanner_free.  Test: scan past an $I, save a token's
 * file pointer, pop, verify the saved pointer still resolves to the
 * include filename. */
static void test_dollar_i_no_uaf(void) {
    /* Create a temp include file with one identifier */
    const char *inc_path = "test_scanner_dollar_i_inc.tmp";
    FILE *f = fopen(inc_path, "wb");
    assert(f);
    fputs("UAFsentinel ", f);
    fclose(f);

    pc_scanner_t s;
    const char *main_src = "x {$I test_scanner_dollar_i_inc.tmp} y";
    pc_scanner_init(&s, main_src, strlen(main_src), "test_main");

    /* Read x (from main), then UAFsentinel (from include), then y (back
     * in main).  Save the token from inside the include — it must outlive
     * the implicit pop that happens before the parser reads y. */
    pc_token_t t1 = pc_scan(&s);  /* x */
    assert(t1.type == PC_TOK_IDENT);

    pc_token_t saved_inc_tok = pc_scan(&s);  /* UAFsentinel */
    assert(saved_inc_tok.type == PC_TOK_IDENT);
    assert(saved_inc_tok.length == 11);
    /* The token's file pointer should reference the include file. */
    assert(saved_inc_tok.file != NULL);
    assert(strstr(saved_inc_tok.file, "test_scanner_dollar_i_inc") != NULL);

    pc_token_t t3 = pc_scan(&s);  /* y — pop happens here automatically */
    assert(t3.type == PC_TOK_IDENT);
    assert(s.include_depth == 0);  /* popped */

    /* Critical: AFTER the pop, the saved token's file pointer must still
     * point at the same string.  Pre-fix this read freed memory. */
    assert(saved_inc_tok.file != NULL);
    assert(strstr(saved_inc_tok.file, "test_scanner_dollar_i_inc") != NULL);
    /* And tok.start must still point at the original 'U' from the
     * included source — same safety story. */
    assert(saved_inc_tok.start != NULL);
    assert(saved_inc_tok.start[0] == 'U');

    pc_scanner_free(&s);
    remove(inc_path);
}

/*===========================================================================
 * Main
 *===========================================================================*/

int main(void) {
    printf("pciigs scanner tests:\n");

    RUN_TEST(test_integer_literal);
    RUN_TEST(test_hex_literal);
    RUN_TEST(test_real_literal);
    RUN_TEST(test_real_exponent);
    RUN_TEST(test_string_literal);
    RUN_TEST(test_char_literal);
    RUN_TEST(test_char_ordinal);
    RUN_TEST(test_escaped_quote);
    RUN_TEST(test_keywords);
    RUN_TEST(test_operators);
    RUN_TEST(test_delimiters);
    RUN_TEST(test_brace_comment);
    RUN_TEST(test_paren_star_comment);
    RUN_TEST(test_line_comment);
    RUN_TEST(test_program_header);
    RUN_TEST(test_identifier);
    RUN_TEST(test_case_insensitive_keyword);
    RUN_TEST(test_peek);
    RUN_TEST(test_dollar_i_no_uaf);

    printf("\n%d/%d tests passed\n", tests_passed, tests_run);
    return tests_passed == tests_run ? 0 : 1;
}
