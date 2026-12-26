/*
 * test_lexer.c - Unit tests for the Rez lexer
 * Part of the Rosetta toolchain test suite
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>

/* Include the lexer source directly to access internal types */
#include "../src/lexer.c"

static int tests_passed = 0;
static int tests_failed = 0;

#define TEST(name) static void test_##name(void)
#define RUN_TEST(name) do { \
    printf("  %-50s ", #name); \
    test_##name(); \
    printf("PASS\n"); \
    tests_passed++; \
} while(0)

#define ASSERT(cond) do { \
    if (!(cond)) { \
        printf("FAIL at line %d: %s\n", __LINE__, #cond); \
        tests_failed++; \
        return; \
    } \
} while(0)

#define ASSERT_TOK(lex, expected_type) do { \
    ASSERT(rez_lexer_next(lex)); \
    ASSERT(rez_lexer_token(lex)->type == (expected_type)); \
} while(0)

/*=== Token Type Tests ===*/

TEST(empty_input) {
    rez_lexer_t *lex = rez_lexer_create("", 0);
    ASSERT(lex != NULL);
    ASSERT_TOK(lex, TOK_EOF);
    rez_lexer_free(lex);
}

TEST(whitespace_only) {
    rez_lexer_t *lex = rez_lexer_create("   \t\n  ", 7);
    ASSERT(lex != NULL);
    ASSERT_TOK(lex, TOK_EOF);
    rez_lexer_free(lex);
}

TEST(identifier) {
    rez_lexer_t *lex = rez_lexer_create("myLabel", 7);
    ASSERT(lex != NULL);
    ASSERT_TOK(lex, TOK_IDENTIFIER);
    ASSERT(strcmp(rez_lexer_token(lex)->text, "myLabel") == 0);
    ASSERT_TOK(lex, TOK_EOF);
    rez_lexer_free(lex);
}

TEST(identifier_with_underscore) {
    rez_lexer_t *lex = rez_lexer_create("_foo_bar2", 9);
    ASSERT(lex != NULL);
    ASSERT_TOK(lex, TOK_IDENTIFIER);
    ASSERT(strcmp(rez_lexer_token(lex)->text, "_foo_bar2") == 0);
    rez_lexer_free(lex);
}

TEST(keywords) {
    const char *src = "resource type include data read define ifdef ifndef else endif";
    rez_lexer_t *lex = rez_lexer_create(src, strlen(src));
    ASSERT(lex != NULL);

    ASSERT_TOK(lex, TOK_RESOURCE);
    ASSERT_TOK(lex, TOK_TYPE);
    ASSERT_TOK(lex, TOK_INCLUDE);
    ASSERT_TOK(lex, TOK_DATA);
    ASSERT_TOK(lex, TOK_READ);
    ASSERT_TOK(lex, TOK_DEFINE);
    ASSERT_TOK(lex, TOK_IFDEF);
    ASSERT_TOK(lex, TOK_IFNDEF);
    ASSERT_TOK(lex, TOK_ELSE);
    ASSERT_TOK(lex, TOK_ENDIF);
    ASSERT_TOK(lex, TOK_EOF);
    rez_lexer_free(lex);
}

TEST(keywords_case_insensitive) {
    const char *src = "RESOURCE Resource rEsOuRcE";
    rez_lexer_t *lex = rez_lexer_create(src, strlen(src));
    ASSERT(lex != NULL);
    ASSERT_TOK(lex, TOK_RESOURCE);
    ASSERT_TOK(lex, TOK_RESOURCE);
    ASSERT_TOK(lex, TOK_RESOURCE);
    rez_lexer_free(lex);
}

TEST(decimal_number) {
    rez_lexer_t *lex = rez_lexer_create("42", 2);
    ASSERT(lex != NULL);
    ASSERT_TOK(lex, TOK_NUMBER);
    ASSERT(rez_lexer_token(lex)->value == 42);
    rez_lexer_free(lex);
}

TEST(hex_dollar) {
    rez_lexer_t *lex = rez_lexer_create("$FF", 3);
    ASSERT(lex != NULL);
    ASSERT_TOK(lex, TOK_NUMBER);
    ASSERT(rez_lexer_token(lex)->value == 0xFF);
    rez_lexer_free(lex);
}

TEST(hex_0x) {
    rez_lexer_t *lex = rez_lexer_create("0xABCD", 6);
    ASSERT(lex != NULL);
    ASSERT_TOK(lex, TOK_NUMBER);
    ASSERT(rez_lexer_token(lex)->value == 0xABCD);
    rez_lexer_free(lex);
}

TEST(binary_0b) {
    rez_lexer_t *lex = rez_lexer_create("0b1010", 6);
    ASSERT(lex != NULL);
    ASSERT_TOK(lex, TOK_NUMBER);
    ASSERT(rez_lexer_token(lex)->value == 10);
    rez_lexer_free(lex);
}

TEST(string_literal) {
    const char *src = "\"hello world\"";
    rez_lexer_t *lex = rez_lexer_create(src, strlen(src));
    ASSERT(lex != NULL);
    ASSERT_TOK(lex, TOK_STRING);
    ASSERT(strcmp(rez_lexer_token(lex)->text, "hello world") == 0);
    rez_lexer_free(lex);
}

TEST(string_with_escape) {
    const char *src = "\"line\\n\"";
    rez_lexer_t *lex = rez_lexer_create(src, strlen(src));
    ASSERT(lex != NULL);
    ASSERT_TOK(lex, TOK_STRING);
    /* Lexer DECODES escape sequences: "line\n" -> the 5 chars 'l','i','n','e'
       plus a single byte (not the literal backslash-n).  REZ-10: that byte
       is $0D, the IIGS return, as in shipped EASYMOUNT and SYS.RESOURCES. */
    ASSERT(strcmp(rez_lexer_token(lex)->text, "line\r") == 0);
    ASSERT(rez_lexer_token(lex)->text[4] == 0x0D);
    ASSERT(strlen(rez_lexer_token(lex)->text) == 5);
    rez_lexer_free(lex);
}

TEST(hex_data) {
    const char *src = "$\"DEADBEEF\"";
    rez_lexer_t *lex = rez_lexer_create(src, strlen(src));
    ASSERT(lex != NULL);
    ASSERT_TOK(lex, TOK_HEXDATA);
    ASSERT(strcmp(rez_lexer_token(lex)->text, "DEADBEEF") == 0);
    rez_lexer_free(lex);
}

TEST(operators) {
    const char *src = "( ) { } [ ] , ; : = + - * / | & ^ ~";
    rez_lexer_t *lex = rez_lexer_create(src, strlen(src));
    ASSERT(lex != NULL);
    ASSERT_TOK(lex, TOK_LPAREN);
    ASSERT_TOK(lex, TOK_RPAREN);
    ASSERT_TOK(lex, TOK_LBRACE);
    ASSERT_TOK(lex, TOK_RBRACE);
    ASSERT_TOK(lex, TOK_LBRACKET);
    ASSERT_TOK(lex, TOK_RBRACKET);
    ASSERT_TOK(lex, TOK_COMMA);
    ASSERT_TOK(lex, TOK_SEMICOLON);
    ASSERT_TOK(lex, TOK_COLON);
    ASSERT_TOK(lex, TOK_EQUALS);
    ASSERT_TOK(lex, TOK_PLUS);
    ASSERT_TOK(lex, TOK_MINUS);
    ASSERT_TOK(lex, TOK_STAR);
    ASSERT_TOK(lex, TOK_SLASH);
    ASSERT_TOK(lex, TOK_PIPE);
    ASSERT_TOK(lex, TOK_AMPERSAND);
    ASSERT_TOK(lex, TOK_CARET);
    ASSERT_TOK(lex, TOK_TILDE);
    ASSERT_TOK(lex, TOK_EOF);
    rez_lexer_free(lex);
}

TEST(shift_operators) {
    const char *src = "<< >>";
    rez_lexer_t *lex = rez_lexer_create(src, strlen(src));
    ASSERT(lex != NULL);
    ASSERT_TOK(lex, TOK_LSHIFT);
    ASSERT_TOK(lex, TOK_RSHIFT);
    rez_lexer_free(lex);
}

TEST(single_lt_gt) {
    const char *src = "< >";
    rez_lexer_t *lex = rez_lexer_create(src, strlen(src));
    ASSERT(lex != NULL);
    ASSERT_TOK(lex, TOK_LT);
    ASSERT_TOK(lex, TOK_GT);
    rez_lexer_free(lex);
}

TEST(single_line_comment) {
    const char *src = "42 // this is a comment\n55";
    rez_lexer_t *lex = rez_lexer_create(src, strlen(src));
    ASSERT(lex != NULL);
    ASSERT_TOK(lex, TOK_NUMBER);
    ASSERT(rez_lexer_token(lex)->value == 42);
    ASSERT_TOK(lex, TOK_NUMBER);
    ASSERT(rez_lexer_token(lex)->value == 55);
    rez_lexer_free(lex);
}

TEST(multi_line_comment) {
    const char *src = "42 /* multi\nline\ncomment */ 55";
    rez_lexer_t *lex = rez_lexer_create(src, strlen(src));
    ASSERT(lex != NULL);
    ASSERT_TOK(lex, TOK_NUMBER);
    ASSERT(rez_lexer_token(lex)->value == 42);
    ASSERT_TOK(lex, TOK_NUMBER);
    ASSERT(rez_lexer_token(lex)->value == 55);
    rez_lexer_free(lex);
}

TEST(line_tracking) {
    const char *src = "a\nb\nc";
    rez_lexer_t *lex = rez_lexer_create(src, strlen(src));
    ASSERT(lex != NULL);
    ASSERT_TOK(lex, TOK_IDENTIFIER);
    ASSERT(rez_lexer_token(lex)->line == 1);
    ASSERT_TOK(lex, TOK_IDENTIFIER);
    ASSERT(rez_lexer_token(lex)->line == 2);
    ASSERT_TOK(lex, TOK_IDENTIFIER);
    ASSERT(rez_lexer_token(lex)->line == 3);
    rez_lexer_free(lex);
}

TEST(resource_declaration) {
    const char *src = "resource rPString(1) { \"Hello\" };";
    rez_lexer_t *lex = rez_lexer_create(src, strlen(src));
    ASSERT(lex != NULL);
    ASSERT_TOK(lex, TOK_RESOURCE);
    ASSERT_TOK(lex, TOK_IDENTIFIER); /* rPString */
    ASSERT(strcmp(rez_lexer_token(lex)->text, "rPString") == 0);
    ASSERT_TOK(lex, TOK_LPAREN);
    ASSERT_TOK(lex, TOK_NUMBER);
    ASSERT(rez_lexer_token(lex)->value == 1);
    ASSERT_TOK(lex, TOK_RPAREN);
    ASSERT_TOK(lex, TOK_LBRACE);
    ASSERT_TOK(lex, TOK_STRING);
    ASSERT(strcmp(rez_lexer_token(lex)->text, "Hello") == 0);
    ASSERT_TOK(lex, TOK_RBRACE);
    ASSERT_TOK(lex, TOK_SEMICOLON);
    ASSERT_TOK(lex, TOK_EOF);
    rez_lexer_free(lex);
}

TEST(error_token) {
    const char *src = "@";
    rez_lexer_t *lex = rez_lexer_create(src, strlen(src));
    ASSERT(lex != NULL);
    ASSERT_TOK(lex, TOK_ERROR);
    rez_lexer_free(lex);
}

TEST(null_create) {
    /* NULL source should still work (length 0) */
    rez_lexer_t *lex = rez_lexer_create("", 0);
    ASSERT(lex != NULL);
    ASSERT_TOK(lex, TOK_EOF);
    rez_lexer_free(lex);

    /* Free NULL should not crash */
    rez_lexer_free(NULL);
}

int main(void) {
    printf("reziigs lexer tests\n");

    RUN_TEST(empty_input);
    RUN_TEST(whitespace_only);
    RUN_TEST(identifier);
    RUN_TEST(identifier_with_underscore);
    RUN_TEST(keywords);
    RUN_TEST(keywords_case_insensitive);
    RUN_TEST(decimal_number);
    RUN_TEST(hex_dollar);
    RUN_TEST(hex_0x);
    RUN_TEST(binary_0b);
    RUN_TEST(string_literal);
    RUN_TEST(string_with_escape);
    RUN_TEST(hex_data);
    RUN_TEST(operators);
    RUN_TEST(shift_operators);
    RUN_TEST(single_lt_gt);
    RUN_TEST(single_line_comment);
    RUN_TEST(multi_line_comment);
    RUN_TEST(line_tracking);
    RUN_TEST(resource_declaration);
    RUN_TEST(error_token);
    RUN_TEST(null_create);

    printf("\nResults: %d passed, %d failed\n", tests_passed, tests_failed);
    return tests_failed > 0 ? 1 : 0;
}
