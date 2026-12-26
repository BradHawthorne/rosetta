/**
 * @file test_parser.c
 * @brief pciigs Pascal Parser Unit Tests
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

static pc_ast_t *parse_source(const char *src) {
    pc_scanner_t scanner;
    pc_scanner_init(&scanner, src, strlen(src), "test.pas");
    pc_types_init();

    pc_parser_t *parser = pc_parser_create(&scanner);
    pc_ast_t *ast = pc_parse(parser);
    int errors = pc_parser_errors(parser);
    pc_parser_free(parser);
    pc_scanner_free(&scanner);

    if (errors > 0) {
        pc_ast_free(ast);
        return NULL;
    }
    return ast;
}

/*===========================================================================
 * Tests
 *===========================================================================*/

static void test_minimal_program(void) {
    pc_ast_t *ast = parse_source(
        "program Hello;\n"
        "begin\n"
        "end.\n"
    );
    assert(ast != NULL);
    assert(ast->kind == PC_AST_PROGRAM);
    assert(ast->name != NULL);
    assert(ast->body != NULL);
    assert(ast->body->kind == PC_AST_BLOCK);
    pc_ast_free(ast);
}

static void test_var_decl(void) {
    pc_ast_t *ast = parse_source(
        "program Test;\n"
        "var x, y: integer;\n"
        "begin\n"
        "end.\n"
    );
    assert(ast != NULL);
    assert(ast->body != NULL);
    /* Should have 2 var declarations */
    assert(ast->body->child_count == 2);
    assert(ast->body->children[0]->kind == PC_AST_VAR_DECL);
    assert(ast->body->children[1]->kind == PC_AST_VAR_DECL);
    pc_ast_free(ast);
}

static void test_const_decl(void) {
    pc_ast_t *ast = parse_source(
        "program Test;\n"
        "const MaxSize = 100;\n"
        "begin\n"
        "end.\n"
    );
    assert(ast != NULL);
    assert(ast->body != NULL);
    assert(ast->body->child_count == 1);
    assert(ast->body->children[0]->kind == PC_AST_CONST_DECL);
    pc_ast_free(ast);
}

static void test_type_decl(void) {
    pc_ast_t *ast = parse_source(
        "program Test;\n"
        "type MyArray = array[1..10] of integer;\n"
        "begin\n"
        "end.\n"
    );
    assert(ast != NULL);
    assert(ast->body != NULL);
    assert(ast->body->child_count == 1);
    assert(ast->body->children[0]->kind == PC_AST_TYPE_DECL);
    pc_ast_free(ast);
}

static void test_assignment(void) {
    pc_ast_t *ast = parse_source(
        "program Test;\n"
        "var x: integer;\n"
        "begin\n"
        "  x := 42\n"
        "end.\n"
    );
    assert(ast != NULL);
    pc_ast_t *body = ast->body->body;
    assert(body != NULL);
    assert(body->kind == PC_AST_COMPOUND);
    assert(body->child_count == 1);
    assert(body->children[0]->kind == PC_AST_ASSIGN);
    pc_ast_free(ast);
}

static void test_if_else(void) {
    pc_ast_t *ast = parse_source(
        "program Test;\n"
        "var x: integer;\n"
        "begin\n"
        "  if x > 0 then\n"
        "    x := 1\n"
        "  else\n"
        "    x := 0\n"
        "end.\n"
    );
    assert(ast != NULL);
    pc_ast_t *body = ast->body->body;
    assert(body->child_count == 1);
    assert(body->children[0]->kind == PC_AST_IF);
    assert(body->children[0]->cond != NULL);
    assert(body->children[0]->body != NULL);
    assert(body->children[0]->else_part != NULL);
    pc_ast_free(ast);
}

static void test_while_loop(void) {
    pc_ast_t *ast = parse_source(
        "program Test;\n"
        "var i: integer;\n"
        "begin\n"
        "  i := 0;\n"
        "  while i < 10 do\n"
        "    i := i + 1\n"
        "end.\n"
    );
    assert(ast != NULL);
    pc_ast_t *body = ast->body->body;
    assert(body->child_count == 2);
    assert(body->children[1]->kind == PC_AST_WHILE);
    pc_ast_free(ast);
}

static void test_repeat_until(void) {
    pc_ast_t *ast = parse_source(
        "program Test;\n"
        "var i: integer;\n"
        "begin\n"
        "  i := 10;\n"
        "  repeat\n"
        "    i := i - 1\n"
        "  until i = 0\n"
        "end.\n"
    );
    assert(ast != NULL);
    pc_ast_t *body = ast->body->body;
    assert(body->child_count == 2);
    assert(body->children[1]->kind == PC_AST_REPEAT);
    pc_ast_free(ast);
}

static void test_for_loop(void) {
    pc_ast_t *ast = parse_source(
        "program Test;\n"
        "var i: integer;\n"
        "begin\n"
        "  for i := 1 to 10 do\n"
        "    writeln(i)\n"
        "end.\n"
    );
    assert(ast != NULL);
    pc_ast_t *body = ast->body->body;
    assert(body->child_count == 1);
    assert(body->children[0]->kind == PC_AST_FOR);
    assert(body->children[0]->for_downto == false);
    pc_ast_free(ast);
}

static void test_for_downto(void) {
    pc_ast_t *ast = parse_source(
        "program Test;\n"
        "var i: integer;\n"
        "begin\n"
        "  for i := 10 downto 1 do\n"
        "    writeln(i)\n"
        "end.\n"
    );
    assert(ast != NULL);
    pc_ast_t *body = ast->body->body;
    assert(body->child_count == 1);
    assert(body->children[0]->kind == PC_AST_FOR);
    assert(body->children[0]->for_downto == true);
    pc_ast_free(ast);
}

static void test_case_stmt(void) {
    pc_ast_t *ast = parse_source(
        "program Test;\n"
        "var x: integer;\n"
        "begin\n"
        "  case x of\n"
        "    1: writeln('one');\n"
        "    2: writeln('two');\n"
        "    otherwise: writeln('other')\n"
        "  end\n"
        "end.\n"
    );
    assert(ast != NULL);
    pc_ast_t *body = ast->body->body;
    assert(body->child_count == 1);
    assert(body->children[0]->kind == PC_AST_CASE);
    assert(body->children[0]->child_count == 2); /* 2 arms */
    assert(body->children[0]->else_part != NULL); /* otherwise */
    pc_ast_free(ast);
}

static void test_procedure_decl(void) {
    pc_ast_t *ast = parse_source(
        "program Test;\n"
        "procedure DoStuff(x: integer);\n"
        "begin\n"
        "  writeln(x)\n"
        "end;\n"
        "begin\n"
        "  DoStuff(42)\n"
        "end.\n"
    );
    assert(ast != NULL);
    assert(ast->body != NULL);
    /* Should have 1 proc declaration */
    bool found_proc = false;
    for (int i = 0; i < ast->body->child_count; i++) {
        if (ast->body->children[i]->kind == PC_AST_PROC_DECL)
            found_proc = true;
    }
    assert(found_proc);
    pc_ast_free(ast);
}

static void test_function_decl(void) {
    pc_ast_t *ast = parse_source(
        "program Test;\n"
        "function Twice(x: integer): integer;\n"
        "begin\n"
        "  Twice := x * 2\n"
        "end;\n"
        "begin\n"
        "  writeln(Twice(21))\n"
        "end.\n"
    );
    assert(ast != NULL);
    bool found_func = false;
    for (int i = 0; i < ast->body->child_count; i++) {
        if (ast->body->children[i]->kind == PC_AST_FUNC_DECL)
            found_func = true;
    }
    assert(found_func);
    pc_ast_free(ast);
}

static void test_record_type(void) {
    pc_ast_t *ast = parse_source(
        "program Test;\n"
        "type\n"
        "  Point = record\n"
        "    x: integer;\n"
        "    y: integer\n"
        "  end;\n"
        "begin\n"
        "end.\n"
    );
    assert(ast != NULL);
    assert(ast->body->child_count == 1);
    assert(ast->body->children[0]->kind == PC_AST_TYPE_DECL);
    assert(ast->body->children[0]->type != NULL);
    assert(ast->body->children[0]->type->kind == PC_TYPE_RECORD);
    assert(ast->body->children[0]->type->field_count == 2);
    pc_ast_free(ast);
}

static void test_array_type(void) {
    pc_ast_t *ast = parse_source(
        "program Test;\n"
        "var nums: array[1..100] of integer;\n"
        "begin\n"
        "end.\n"
    );
    assert(ast != NULL);
    assert(ast->body->child_count == 1);
    assert(ast->body->children[0]->type != NULL);
    assert(ast->body->children[0]->type->kind == PC_TYPE_ARRAY);
    pc_ast_free(ast);
}

static void test_string_type(void) {
    pc_ast_t *ast = parse_source(
        "program Test;\n"
        "var name: string[80];\n"
        "begin\n"
        "end.\n"
    );
    assert(ast != NULL);
    assert(ast->body->child_count == 1);
    assert(ast->body->children[0]->type != NULL);
    assert(ast->body->children[0]->type->kind == PC_TYPE_STRING);
    assert(ast->body->children[0]->type->string_max == 80);
    pc_ast_free(ast);
}

static void test_expression_arithmetic(void) {
    pc_ast_t *ast = parse_source(
        "program Test;\n"
        "var x: integer;\n"
        "begin\n"
        "  x := 2 + 3 * 4\n"
        "end.\n"
    );
    assert(ast != NULL);
    pc_ast_t *assign = ast->body->body->children[0];
    assert(assign->kind == PC_AST_ASSIGN);
    /* RHS should be binary + with nested binary * */
    assert(assign->right != NULL);
    assert(assign->right->kind == PC_AST_BINARY);
    assert(assign->right->op == PC_TOK_PLUS);
    assert(assign->right->right->kind == PC_AST_BINARY);
    assert(assign->right->right->op == PC_TOK_STAR);
    pc_ast_free(ast);
}

static void test_expression_relational(void) {
    pc_ast_t *ast = parse_source(
        "program Test;\n"
        "var x: integer;\n"
        "begin\n"
        "  if x >= 10 then\n"
        "    x := 0\n"
        "end.\n"
    );
    assert(ast != NULL);
    pc_ast_t *if_stmt = ast->body->body->children[0];
    assert(if_stmt->kind == PC_AST_IF);
    assert(if_stmt->cond->kind == PC_AST_BINARY);
    assert(if_stmt->cond->op == PC_TOK_GE);
    pc_ast_free(ast);
}

static void test_boolean_ops(void) {
    pc_ast_t *ast = parse_source(
        "program Test;\n"
        "var a, b: boolean;\n"
        "begin\n"
        "  if a and b then\n"
        "    writeln('yes')\n"
        "end.\n"
    );
    assert(ast != NULL);
    pc_ast_t *if_stmt = ast->body->body->children[0];
    assert(if_stmt->cond->kind == PC_AST_BINARY);
    assert(if_stmt->cond->op == PC_TOK_AND);
    pc_ast_free(ast);
}

static void test_nested_procs(void) {
    pc_ast_t *ast = parse_source(
        "program Test;\n"
        "procedure Outer;\n"
        "  procedure Inner;\n"
        "  begin\n"
        "    writeln('inner')\n"
        "  end;\n"
        "begin\n"
        "  Inner\n"
        "end;\n"
        "begin\n"
        "  Outer\n"
        "end.\n"
    );
    assert(ast != NULL);
    pc_ast_free(ast);
}

static void test_program_with_file_list(void) {
    pc_ast_t *ast = parse_source(
        "program FileTest(input, output);\n"
        "begin\n"
        "end.\n"
    );
    assert(ast != NULL);
    assert(ast->kind == PC_AST_PROGRAM);
    pc_ast_free(ast);
}

/*===========================================================================
 * Main
 *===========================================================================*/

int main(void) {
    printf("pciigs parser tests:\n");

    RUN_TEST(test_minimal_program);
    RUN_TEST(test_var_decl);
    RUN_TEST(test_const_decl);
    RUN_TEST(test_type_decl);
    RUN_TEST(test_assignment);
    RUN_TEST(test_if_else);
    RUN_TEST(test_while_loop);
    RUN_TEST(test_repeat_until);
    RUN_TEST(test_for_loop);
    RUN_TEST(test_for_downto);
    RUN_TEST(test_case_stmt);
    RUN_TEST(test_procedure_decl);
    RUN_TEST(test_function_decl);
    RUN_TEST(test_record_type);
    RUN_TEST(test_array_type);
    RUN_TEST(test_string_type);
    RUN_TEST(test_expression_arithmetic);
    RUN_TEST(test_expression_relational);
    RUN_TEST(test_boolean_ops);
    RUN_TEST(test_nested_procs);
    RUN_TEST(test_program_with_file_list);

    printf("\n%d/%d tests passed\n", tests_passed, tests_run);
    return tests_passed == tests_run ? 0 : 1;
}
