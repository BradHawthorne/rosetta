/**
 * @file test_scanner.c
 * @brief Unit tests for cciigs C89 scanner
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

/* Helper: scan source and return nth token */
static cc_token_t scan_nth(const char *src, int n) {
    cc_scanner_t s;
    cc_scanner_init(&s, src, strlen(src), "test");
    cc_token_t tok;
    memset(&tok, 0, sizeof(tok));
    for (int i = 0; i <= n; i++) {
        tok = cc_scan(&s);
    }
    cc_scanner_free(&s);
    return tok;
}

/* Helper: count tokens in source (excluding EOF) */
static int count_tokens(const char *src) {
    cc_scanner_t s;
    cc_scanner_init(&s, src, strlen(src), "test");
    int count = 0;
    for (;;) {
        cc_token_t tok = cc_scan(&s);
        if (tok.type == TOK_EOF) break;
        count++;
    }
    cc_scanner_free(&s);
    return count;
}

/*===========================================================================
 * Tests: Keywords
 *===========================================================================*/

static int test_keywords(void) {
    ASSERT(scan_nth("int", 0).type == TOK_INT);
    ASSERT(scan_nth("char", 0).type == TOK_CHAR);
    ASSERT(scan_nth("void", 0).type == TOK_VOID);
    ASSERT(scan_nth("return", 0).type == TOK_RETURN);
    ASSERT(scan_nth("if", 0).type == TOK_IF);
    ASSERT(scan_nth("else", 0).type == TOK_ELSE);
    ASSERT(scan_nth("while", 0).type == TOK_WHILE);
    ASSERT(scan_nth("for", 0).type == TOK_FOR);
    ASSERT(scan_nth("do", 0).type == TOK_DO);
    ASSERT(scan_nth("switch", 0).type == TOK_SWITCH);
    ASSERT(scan_nth("case", 0).type == TOK_CASE);
    ASSERT(scan_nth("break", 0).type == TOK_BREAK);
    ASSERT(scan_nth("continue", 0).type == TOK_CONTINUE);
    ASSERT(scan_nth("struct", 0).type == TOK_STRUCT);
    ASSERT(scan_nth("union", 0).type == TOK_UNION);
    ASSERT(scan_nth("enum", 0).type == TOK_ENUM);
    ASSERT(scan_nth("typedef", 0).type == TOK_TYPEDEF);
    ASSERT(scan_nth("sizeof", 0).type == TOK_SIZEOF);
    ASSERT(scan_nth("static", 0).type == TOK_STATIC);
    ASSERT(scan_nth("extern", 0).type == TOK_EXTERN);
    ASSERT(scan_nth("const", 0).type == TOK_CONST);
    ASSERT(scan_nth("volatile", 0).type == TOK_VOLATILE);
    ASSERT(scan_nth("auto", 0).type == TOK_AUTO);
    ASSERT(scan_nth("register", 0).type == TOK_REGISTER);
    ASSERT(scan_nth("signed", 0).type == TOK_SIGNED);
    ASSERT(scan_nth("unsigned", 0).type == TOK_UNSIGNED);
    ASSERT(scan_nth("short", 0).type == TOK_SHORT);
    ASSERT(scan_nth("long", 0).type == TOK_LONG);
    ASSERT(scan_nth("float", 0).type == TOK_FLOAT);
    ASSERT(scan_nth("double", 0).type == TOK_DOUBLE);
    ASSERT(scan_nth("goto", 0).type == TOK_GOTO);
    ASSERT(scan_nth("default", 0).type == TOK_DEFAULT);
    return 1;
}

/*===========================================================================
 * Tests: Identifiers
 *===========================================================================*/

static int test_identifiers(void) {
    ASSERT(scan_nth("myVar", 0).type == TOK_IDENT);
    ASSERT(scan_nth("_private", 0).type == TOK_IDENT);
    ASSERT(scan_nth("x123", 0).type == TOK_IDENT);
    ASSERT(scan_nth("__BUILTIN__", 0).type == TOK_IDENT);

    /* Not a keyword */
    ASSERT(scan_nth("integer", 0).type == TOK_IDENT);
    ASSERT(scan_nth("iff", 0).type == TOK_IDENT);
    return 1;
}

/*===========================================================================
 * Tests: Integer Literals
 *===========================================================================*/

static int test_int_literals(void) {
    /* Decimal */
    cc_token_t t = scan_nth("42", 0);
    ASSERT(t.type == TOK_INT_LIT);
    ASSERT(t.val.int_val == 42);

    /* Zero */
    t = scan_nth("0", 0);
    ASSERT(t.type == TOK_INT_LIT);
    ASSERT(t.val.int_val == 0);

    /* Hex */
    t = scan_nth("0xFF", 0);
    ASSERT(t.type == TOK_INT_LIT);
    ASSERT(t.val.int_val == 255);

    t = scan_nth("0X1A2B", 0);
    ASSERT(t.type == TOK_INT_LIT);
    ASSERT(t.val.int_val == 0x1A2B);

    /* Octal */
    t = scan_nth("077", 0);
    ASSERT(t.type == TOK_INT_LIT);
    ASSERT(t.val.int_val == 63);

    /* Long suffix */
    t = scan_nth("42L", 0);
    ASSERT(t.type == TOK_LONG_LIT);

    /* Unsigned suffix */
    t = scan_nth("42U", 0);
    ASSERT(t.type == TOK_UINT_LIT);

    /* Unsigned long */
    t = scan_nth("42UL", 0);
    ASSERT(t.type == TOK_ULONG_LIT);

    return 1;
}

/*===========================================================================
 * Tests: Float Literals
 *===========================================================================*/

static int test_float_literals(void) {
    cc_token_t t = scan_nth("3.14", 0);
    ASSERT(t.type == TOK_DOUBLE_LIT);
    ASSERT(t.val.float_val > 3.13 && t.val.float_val < 3.15);

    t = scan_nth("1.0f", 0);
    ASSERT(t.type == TOK_FLOAT_LIT);

    t = scan_nth("1e10", 0);
    ASSERT(t.type == TOK_DOUBLE_LIT);

    t = scan_nth("2.5E-3", 0);
    ASSERT(t.type == TOK_DOUBLE_LIT);

    return 1;
}

/*===========================================================================
 * Tests: String Literals
 *===========================================================================*/

static int test_string_literals(void) {
    cc_token_t t = scan_nth("\"hello\"", 0);
    ASSERT(t.type == TOK_STRING_LIT);
    ASSERT(t.val.str.length == 5);
    ASSERT(memcmp(t.val.str.data, "hello", 5) == 0);
    free((void*)t.val.str.data);

    /* Escape sequences */
    t = scan_nth("\"a\\nb\"", 0);
    ASSERT(t.type == TOK_STRING_LIT);
    ASSERT(t.val.str.length == 3);
    ASSERT(t.val.str.data[0] == 'a');
    ASSERT(t.val.str.data[1] == '\n');
    ASSERT(t.val.str.data[2] == 'b');
    free((void*)t.val.str.data);

    /* Hex escape */
    t = scan_nth("\"\\x41\"", 0);
    ASSERT(t.type == TOK_STRING_LIT);
    ASSERT(t.val.str.length == 1);
    ASSERT(t.val.str.data[0] == 'A');
    free((void*)t.val.str.data);

    /* Empty string */
    t = scan_nth("\"\"", 0);
    ASSERT(t.type == TOK_STRING_LIT);
    ASSERT(t.val.str.length == 0);
    free((void*)t.val.str.data);

    return 1;
}

/*===========================================================================
 * Tests: Character Literals
 *===========================================================================*/

static int test_char_literals(void) {
    cc_token_t t = scan_nth("'a'", 0);
    ASSERT(t.type == TOK_CHAR_LIT);
    ASSERT(t.val.char_val == 'a');

    t = scan_nth("'\\n'", 0);
    ASSERT(t.type == TOK_CHAR_LIT);
    ASSERT(t.val.char_val == '\n');

    t = scan_nth("'\\0'", 0);
    ASSERT(t.type == TOK_CHAR_LIT);
    ASSERT(t.val.char_val == 0);

    t = scan_nth("'\\x41'", 0);
    ASSERT(t.type == TOK_CHAR_LIT);
    ASSERT(t.val.char_val == 'A');

    return 1;
}

/*===========================================================================
 * Tests: Operators
 *===========================================================================*/

static int test_operators(void) {
    ASSERT(scan_nth("+", 0).type == TOK_PLUS);
    ASSERT(scan_nth("-", 0).type == TOK_MINUS);
    ASSERT(scan_nth("*", 0).type == TOK_STAR);
    ASSERT(scan_nth("/", 0).type == TOK_SLASH);
    ASSERT(scan_nth("%", 0).type == TOK_PERCENT);

    ASSERT(scan_nth("++", 0).type == TOK_PLUS_PLUS);
    ASSERT(scan_nth("--", 0).type == TOK_MINUS_MINUS);

    ASSERT(scan_nth("==", 0).type == TOK_EQ_EQ);
    ASSERT(scan_nth("!=", 0).type == TOK_BANG_EQ);
    ASSERT(scan_nth("<=", 0).type == TOK_LT_EQ);
    ASSERT(scan_nth(">=", 0).type == TOK_GT_EQ);
    ASSERT(scan_nth("<", 0).type == TOK_LT);
    ASSERT(scan_nth(">", 0).type == TOK_GT);

    ASSERT(scan_nth("&&", 0).type == TOK_AND_AND);
    ASSERT(scan_nth("||", 0).type == TOK_OR_OR);
    ASSERT(scan_nth("!", 0).type == TOK_BANG);

    ASSERT(scan_nth("&", 0).type == TOK_AMP);
    ASSERT(scan_nth("|", 0).type == TOK_PIPE);
    ASSERT(scan_nth("^", 0).type == TOK_CARET);
    ASSERT(scan_nth("~", 0).type == TOK_TILDE);
    ASSERT(scan_nth("<<", 0).type == TOK_LSHIFT);
    ASSERT(scan_nth(">>", 0).type == TOK_RSHIFT);

    ASSERT(scan_nth("=", 0).type == TOK_ASSIGN);
    ASSERT(scan_nth("+=", 0).type == TOK_PLUS_EQ);
    ASSERT(scan_nth("-=", 0).type == TOK_MINUS_EQ);
    ASSERT(scan_nth("*=", 0).type == TOK_STAR_EQ);
    ASSERT(scan_nth("/=", 0).type == TOK_SLASH_EQ);
    ASSERT(scan_nth("<<=", 0).type == TOK_LSHIFT_EQ);
    ASSERT(scan_nth(">>=", 0).type == TOK_RSHIFT_EQ);

    ASSERT(scan_nth("->", 0).type == TOK_ARROW);
    ASSERT(scan_nth(".", 0).type == TOK_DOT);
    ASSERT(scan_nth("?", 0).type == TOK_QUESTION);
    ASSERT(scan_nth(":", 0).type == TOK_COLON);
    ASSERT(scan_nth("...", 0).type == TOK_ELLIPSIS);

    return 1;
}

/*===========================================================================
 * Tests: Delimiters
 *===========================================================================*/

static int test_delimiters(void) {
    ASSERT(scan_nth("(", 0).type == TOK_LPAREN);
    ASSERT(scan_nth(")", 0).type == TOK_RPAREN);
    ASSERT(scan_nth("[", 0).type == TOK_LBRACKET);
    ASSERT(scan_nth("]", 0).type == TOK_RBRACKET);
    ASSERT(scan_nth("{", 0).type == TOK_LBRACE);
    ASSERT(scan_nth("}", 0).type == TOK_RBRACE);
    ASSERT(scan_nth(";", 0).type == TOK_SEMICOLON);
    ASSERT(scan_nth(",", 0).type == TOK_COMMA);
    return 1;
}

/*===========================================================================
 * Tests: Comments
 *===========================================================================*/

static int test_comments(void) {
    /* Block comment */
    ASSERT(count_tokens("/* comment */ x") == 1);

    /* Line comment */
    ASSERT(count_tokens("// comment\nx") == 1);

    /* Nested-looking block comment */
    ASSERT(count_tokens("/* a /* b */ x") == 1);

    return 1;
}

/*===========================================================================
 * Tests: Whitespace handling
 *===========================================================================*/

static int test_whitespace(void) {
    ASSERT(count_tokens("  \t\n  x  \n  y  ") == 2);
    ASSERT(count_tokens("") == 0);
    ASSERT(count_tokens("   ") == 0);
    return 1;
}

/*===========================================================================
 * Tests: Full expression
 *===========================================================================*/

static int test_expression(void) {
    const char *src = "x = a + b * 3;";
    cc_scanner_t s;
    cc_scanner_init(&s, src, strlen(src), "test");

    ASSERT(cc_scan(&s).type == TOK_IDENT);      /* x */
    ASSERT(cc_scan(&s).type == TOK_ASSIGN);      /* = */
    ASSERT(cc_scan(&s).type == TOK_IDENT);       /* a */
    ASSERT(cc_scan(&s).type == TOK_PLUS);        /* + */
    ASSERT(cc_scan(&s).type == TOK_IDENT);       /* b */
    ASSERT(cc_scan(&s).type == TOK_STAR);        /* * */
    ASSERT(cc_scan(&s).type == TOK_INT_LIT);     /* 3 */
    ASSERT(cc_scan(&s).type == TOK_SEMICOLON);   /* ; */
    ASSERT(cc_scan(&s).type == TOK_EOF);

    cc_scanner_free(&s);
    return 1;
}

/*===========================================================================
 * Tests: Function declaration
 *===========================================================================*/

static int test_function_decl(void) {
    const char *src = "int main(void) { return 0; }";
    cc_scanner_t s;
    cc_scanner_init(&s, src, strlen(src), "test");

    ASSERT(cc_scan(&s).type == TOK_INT);
    ASSERT(cc_scan(&s).type == TOK_IDENT);       /* main */
    ASSERT(cc_scan(&s).type == TOK_LPAREN);
    ASSERT(cc_scan(&s).type == TOK_VOID);
    ASSERT(cc_scan(&s).type == TOK_RPAREN);
    ASSERT(cc_scan(&s).type == TOK_LBRACE);
    ASSERT(cc_scan(&s).type == TOK_RETURN);
    ASSERT(cc_scan(&s).type == TOK_INT_LIT);
    ASSERT(cc_scan(&s).type == TOK_SEMICOLON);
    ASSERT(cc_scan(&s).type == TOK_RBRACE);
    ASSERT(cc_scan(&s).type == TOK_EOF);

    cc_scanner_free(&s);
    return 1;
}

/*===========================================================================
 * Tests: Token text extraction
 *===========================================================================*/

static int test_token_text(void) {
    cc_scanner_t s;
    const char *src = "myVariable 42 \"hello\"";
    cc_scanner_init(&s, src, strlen(src), "test");

    cc_token_t t = cc_scan(&s);
    char *text = cc_token_text(&t);
    ASSERT(strcmp(text, "myVariable") == 0);
    free(text);

    t = cc_scan(&s);
    text = cc_token_text(&t);
    ASSERT(strcmp(text, "42") == 0);
    free(text);

    t = cc_scan(&s);
    ASSERT(t.type == TOK_STRING_LIT);
    free((void*)t.val.str.data);

    cc_scanner_free(&s);
    return 1;
}

/*===========================================================================
 * Tests: Line/col tracking
 *===========================================================================*/

static int test_line_col(void) {
    const char *src = "a\nb\n  c";
    cc_scanner_t s;
    cc_scanner_init(&s, src, strlen(src), "test");

    cc_token_t t = cc_scan(&s);  /* a */
    ASSERT(t.line == 1);
    ASSERT(t.col == 1);

    t = cc_scan(&s);  /* b */
    ASSERT(t.line == 2);
    ASSERT(t.col == 1);

    t = cc_scan(&s);  /* c */
    ASSERT(t.line == 3);
    ASSERT(t.col == 3);

    cc_scanner_free(&s);
    return 1;
}

/*===========================================================================
 * Tests: Peek
 *===========================================================================*/

static int test_peek(void) {
    const char *src = "int x";
    cc_scanner_t s;
    cc_scanner_init(&s, src, strlen(src), "test");

    cc_token_t p = cc_peek(&s);
    ASSERT(p.type == TOK_INT);

    /* Peek again should return same token */
    p = cc_peek(&s);
    ASSERT(p.type == TOK_INT);

    /* Scan should return peeked token */
    cc_token_t t = cc_scan(&s);
    ASSERT(t.type == TOK_INT);

    /* Next token */
    t = cc_scan(&s);
    ASSERT(t.type == TOK_IDENT);

    cc_scanner_free(&s);
    return 1;
}

/*===========================================================================
 * Tests: Token name lookup
 *===========================================================================*/

static int test_token_names(void) {
    ASSERT(strcmp(cc_token_name(TOK_EOF), "EOF") == 0);
    ASSERT(strcmp(cc_token_name(TOK_INT), "int") == 0);
    ASSERT(strcmp(cc_token_name(TOK_PLUS), "+") == 0);
    ASSERT(strcmp(cc_token_name(TOK_AND_AND), "&&") == 0);
    ASSERT(strcmp(cc_token_name(TOK_IDENT), "IDENT") == 0);
    return 1;
}

/*===========================================================================
 * Main
 *===========================================================================*/

int main(void) {
    printf("cciigs scanner tests\n");
    printf("====================\n\n");

    TEST(keywords);
    TEST(identifiers);
    TEST(int_literals);
    TEST(float_literals);
    TEST(string_literals);
    TEST(char_literals);
    TEST(operators);
    TEST(delimiters);
    TEST(comments);
    TEST(whitespace);
    TEST(expression);
    TEST(function_decl);
    TEST(token_text);
    TEST(line_col);
    TEST(peek);
    TEST(token_names);

    printf("\n%d/%d tests passed\n", tests_passed, tests_run);
    return (tests_passed == tests_run) ? 0 : 1;
}
