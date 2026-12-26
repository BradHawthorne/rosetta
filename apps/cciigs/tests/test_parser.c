/**
 * @file test_parser.c
 * @brief Unit tests for cciigs parser, type system, and symbol table
 */

#include "cc_internal.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int tests_run = 0;
static int tests_passed = 0;

#define TEST(name) do { \
    tests_run++; \
    printf("  test %-50s ", #name); \
    if (test_##name()) { tests_passed++; printf("PASS\n"); } \
    else { printf("FAIL\n"); } \
} while(0)

#define ASSERT(cond) do { if (!(cond)) { \
    printf("\n    ASSERT FAILED: %s (line %d)\n", #cond, __LINE__); \
    return false; \
} } while(0)

/*===========================================================================
 * Type System Tests
 *===========================================================================*/

static bool test_base_types(void) {
    cc_types_init();
    ASSERT(cc_type_int() != NULL);
    ASSERT(cc_type_int()->kind == TYPE_INT);
    ASSERT(cc_type_int()->size == 2);  /* 16-bit on 65816 */
    ASSERT(cc_type_int()->is_signed == true);

    ASSERT(cc_type_char()->size == 1);
    ASSERT(cc_type_long()->size == 4);
    ASSERT(cc_type_void()->kind == TYPE_VOID);
    ASSERT(cc_type_double()->size == 8);
    return true;
}

static bool test_pointer_type(void) {
    cc_types_init();
    cc_type_t *ptr = cc_type_pointer(cc_type_int());
    ASSERT(ptr != NULL);
    ASSERT(ptr->kind == TYPE_POINTER);
    ASSERT(ptr->size == 4);  /* 24-bit + padding on 65816 */
    ASSERT(ptr->base == cc_type_int());
    return true;
}

static bool test_array_type(void) {
    cc_types_init();
    cc_type_t *arr = cc_type_array(cc_type_int(), 10);
    ASSERT(arr != NULL);
    ASSERT(arr->kind == TYPE_ARRAY);
    ASSERT(arr->array_size == 10);
    ASSERT(arr->size == 20);  /* 10 * 2 bytes */
    ASSERT(arr->base == cc_type_int());
    return true;
}

static bool test_struct_type(void) {
    cc_types_init();
    cc_type_t *s = cc_type_struct("point");
    ASSERT(s != NULL);
    ASSERT(s->kind == TYPE_STRUCT);
    cc_type_add_member(s, "x", cc_type_int());
    cc_type_add_member(s, "y", cc_type_int());
    ASSERT(s->member_count == 2);
    ASSERT(s->size == 4);  /* 2 + 2 bytes */

    cc_member_t *mx = cc_type_find_member(s, "x");
    ASSERT(mx != NULL);
    ASSERT(mx->offset == 0);

    cc_member_t *my = cc_type_find_member(s, "y");
    ASSERT(my != NULL);
    ASSERT(my->offset == 2);
    return true;
}

static bool test_union_type(void) {
    cc_types_init();
    cc_type_t *u = cc_type_union("value");
    cc_type_add_member(u, "i", cc_type_int());
    cc_type_add_member(u, "l", cc_type_long());
    ASSERT(u->size == 4);  /* max(2, 4) */
    cc_member_t *mi = cc_type_find_member(u, "i");
    ASSERT(mi->offset == 0);
    cc_member_t *ml = cc_type_find_member(u, "l");
    ASSERT(ml->offset == 0);
    return true;
}

static bool test_function_type(void) {
    cc_types_init();
    cc_type_t *params[2];
    params[0] = cc_type_int();
    params[1] = cc_type_pointer(cc_type_char());
    cc_type_t *ftype = cc_type_function(cc_type_int(), params, 2, false);
    ASSERT(ftype != NULL);
    ASSERT(ftype->kind == TYPE_FUNCTION);
    ASSERT(ftype->base == cc_type_int());  /* return type */
    ASSERT(ftype->param_count == 2);
    ASSERT(!ftype->is_variadic);
    return true;
}

static bool test_type_queries(void) {
    cc_types_init();
    ASSERT(cc_type_is_integer(cc_type_int()));
    ASSERT(cc_type_is_integer(cc_type_char()));
    ASSERT(cc_type_is_integer(cc_type_long()));
    ASSERT(!cc_type_is_integer(cc_type_float()));
    ASSERT(!cc_type_is_integer(cc_type_void()));

    ASSERT(cc_type_is_floating(cc_type_float()));
    ASSERT(cc_type_is_floating(cc_type_double()));
    ASSERT(!cc_type_is_floating(cc_type_int()));

    ASSERT(cc_type_is_arithmetic(cc_type_int()));
    ASSERT(cc_type_is_arithmetic(cc_type_float()));

    ASSERT(cc_type_is_scalar(cc_type_int()));
    ASSERT(cc_type_is_scalar(cc_type_pointer(cc_type_int())));
    ASSERT(!cc_type_is_scalar(cc_type_struct("foo")));
    return true;
}

static bool test_type_promotion(void) {
    cc_types_init();
    /* char promotes to int */
    ASSERT(cc_type_promote(cc_type_char()) == cc_type_int());
    /* short promotes to int */
    ASSERT(cc_type_promote(cc_type_short()) == cc_type_int());
    /* int stays int */
    ASSERT(cc_type_promote(cc_type_int()) == cc_type_int());
    /* long stays long */
    ASSERT(cc_type_promote(cc_type_long()) == cc_type_long());
    return true;
}

static bool test_type_common(void) {
    cc_types_init();
    /* int + double = double */
    ASSERT(cc_type_common(cc_type_int(), cc_type_double()) == cc_type_double());
    /* int + float = float */
    ASSERT(cc_type_common(cc_type_int(), cc_type_float()) == cc_type_float());
    /* int + long = long */
    ASSERT(cc_type_common(cc_type_int(), cc_type_long()) == cc_type_long());
    /* unsigned int + int = unsigned int */
    ASSERT(cc_type_common(cc_type_uint(), cc_type_int()) == cc_type_uint());
    return true;
}

static bool test_type_to_str(void) {
    cc_types_init();
    const char *s;
    s = cc_type_to_str(cc_type_int());
    ASSERT(strcmp(s, "int") == 0);

    s = cc_type_to_str(cc_type_pointer(cc_type_char()));
    ASSERT(strcmp(s, "char *") == 0);

    s = cc_type_to_str(cc_type_void());
    ASSERT(strcmp(s, "void") == 0);
    return true;
}

static bool test_type_to_str_overflow(void) {
    /* Regression: type_to_str_inner accumulated snprintf's would-have-written
     * return value without clamping.  A type string longer than the 256-byte
     * static buffer drove `size - *pos` negative, which was then passed as a
     * huge size_t to the next snprintf — an out-of-bounds write.  Build a
     * deeply nested pointer type whose rendered form far exceeds 256 bytes and
     * confirm the result stays inside the buffer and is NUL-terminated. */
    cc_types_init();
    cc_type_t *t = cc_type_int();
    for (int i = 0; i < 200; i++)  /* 200 * " *" = 400 chars, > 256 */
        t = cc_type_pointer(t);
    const char *s = cc_type_to_str(t);
    ASSERT(s != NULL);
    size_t len = strlen(s);
    ASSERT(len < 256);                  /* clamped, no overflow */
    ASSERT(strncmp(s, "int", 3) == 0);  /* base still rendered first */
    return true;
}

/*===========================================================================
 * Symbol Table Tests
 *===========================================================================*/

static bool test_symtab_basic(void) {
    cc_types_init();
    cc_symtab_t *tab = cc_symtab_create();
    ASSERT(tab != NULL);
    ASSERT(cc_symtab_scope_depth(tab) == 0);

    cc_symbol_t *sym = cc_symtab_add(tab, "x", SYM_VARIABLE, cc_type_int());
    ASSERT(sym != NULL);
    ASSERT(strcmp(sym->name, "x") == 0);
    ASSERT(sym->kind == SYM_VARIABLE);

    cc_symbol_t *found = cc_symtab_lookup(tab, "x");
    ASSERT(found == sym);

    ASSERT(cc_symtab_lookup(tab, "y") == NULL);
    cc_symtab_free(tab);
    return true;
}

static bool test_symtab_scoping(void) {
    cc_types_init();
    cc_symtab_t *tab = cc_symtab_create();

    /* File scope */
    cc_symtab_add(tab, "global", SYM_VARIABLE, cc_type_int());
    ASSERT(cc_symtab_lookup(tab, "global") != NULL);

    /* Push block scope */
    cc_symtab_push_scope(tab);
    ASSERT(cc_symtab_scope_depth(tab) == 1);
    cc_symtab_add(tab, "local", SYM_VARIABLE, cc_type_int());
    ASSERT(cc_symtab_lookup(tab, "local") != NULL);
    ASSERT(cc_symtab_lookup(tab, "global") != NULL);  /* Still visible */

    /* Pop scope: local disappears */
    cc_symtab_pop_scope(tab);
    ASSERT(cc_symtab_scope_depth(tab) == 0);
    ASSERT(cc_symtab_lookup(tab, "local") == NULL);
    ASSERT(cc_symtab_lookup(tab, "global") != NULL);

    cc_symtab_free(tab);
    return true;
}

static bool test_symtab_shadowing(void) {
    cc_types_init();
    cc_symtab_t *tab = cc_symtab_create();

    cc_symbol_t *outer = cc_symtab_add(tab, "x", SYM_VARIABLE, cc_type_int());
    cc_symtab_push_scope(tab);
    cc_symbol_t *inner = cc_symtab_add(tab, "x", SYM_VARIABLE, cc_type_long());

    /* Inner scope shadows outer */
    ASSERT(cc_symtab_lookup(tab, "x") == inner);
    ASSERT(inner->type == cc_type_long());

    cc_symtab_pop_scope(tab);
    /* Back to outer */
    ASSERT(cc_symtab_lookup(tab, "x") == outer);
    ASSERT(outer->type == cc_type_int());

    cc_symtab_free(tab);
    return true;
}

static bool test_symtab_tags(void) {
    cc_types_init();
    cc_symtab_t *tab = cc_symtab_create();

    cc_type_t *stype = cc_type_struct("point");
    cc_symtab_add(tab, "point", SYM_STRUCT_TAG, stype);

    /* Regular lookup shouldn't find tags */
    ASSERT(cc_symtab_lookup(tab, "point") == NULL);
    /* Tag lookup should find it */
    cc_symbol_t *tag = cc_symtab_lookup_tag(tab, "point");
    ASSERT(tag != NULL);
    ASSERT(tag->kind == SYM_STRUCT_TAG);

    cc_symtab_free(tab);
    return true;
}

static bool test_symtab_local_lookup(void) {
    cc_types_init();
    cc_symtab_t *tab = cc_symtab_create();
    cc_symtab_add(tab, "x", SYM_VARIABLE, cc_type_int());

    cc_symtab_push_scope(tab);
    /* x is not in current scope */
    ASSERT(cc_symtab_lookup_local(tab, "x") == NULL);
    /* But is visible via global lookup */
    ASSERT(cc_symtab_lookup(tab, "x") != NULL);

    cc_symtab_add(tab, "y", SYM_VARIABLE, cc_type_int());
    ASSERT(cc_symtab_lookup_local(tab, "y") != NULL);

    cc_symtab_pop_scope(tab);
    cc_symtab_free(tab);
    return true;
}

/*===========================================================================
 * Parser Tests
 *===========================================================================*/

/* Helper: parse source and return AST */
static cc_ast_t *parse_source(const char *src, int *errors) {
    cc_scanner_t scanner;
    cc_scanner_init(&scanner, src, strlen(src), "test.c");
    cc_parser_t *parser = cc_parser_create(&scanner);
    cc_ast_t *ast = cc_parse(parser);
    if (errors) *errors = cc_parser_errors(parser);
    cc_parser_free(parser);
    cc_scanner_free(&scanner);
    return ast;
}

static bool test_parse_empty(void) {
    int errors;
    cc_ast_t *ast = parse_source("", &errors);
    ASSERT(ast != NULL);
    ASSERT(ast->kind == AST_TRANSLATION_UNIT);
    ASSERT(ast->child_count == 0);
    ASSERT(errors == 0);
    return true;
}

static bool test_parse_simple_function(void) {
    int errors;
    cc_ast_t *ast = parse_source(
        "int main(void) {\n"
        "    return 0;\n"
        "}\n",
        &errors);
    ASSERT(ast != NULL);
    ASSERT(ast->kind == AST_TRANSLATION_UNIT);
    ASSERT(errors == 0);
    ASSERT(ast->child_count == 1);

    cc_ast_t *func = ast->children[0];
    ASSERT(func->kind == AST_FUNC_DECL);
    ASSERT(func->name != NULL);
    ASSERT(strcmp(func->name, "main") == 0);
    ASSERT(func->type != NULL);
    ASSERT(func->type->kind == TYPE_FUNCTION);
    ASSERT(func->type->base == cc_type_int());  /* return type */
    return true;
}

static bool test_parse_variable_decl(void) {
    int errors;
    cc_ast_t *ast = parse_source(
        "int main(void) {\n"
        "    int x = 42;\n"
        "    return x;\n"
        "}\n",
        &errors);
    ASSERT(errors == 0);
    ASSERT(ast->child_count == 1);

    cc_ast_t *func = ast->children[0];
    ASSERT(func->kind == AST_FUNC_DECL);
    ASSERT(func->body != NULL);
    ASSERT(func->body->kind == AST_COMPOUND);
    ASSERT(func->body->child_count == 2);  /* var decl + return */

    cc_ast_t *decl = func->body->children[0];
    ASSERT(decl->kind == AST_VAR_DECL);
    ASSERT(strcmp(decl->name, "x") == 0);
    ASSERT(decl->init != NULL);
    ASSERT(decl->init->kind == AST_INT_LIT);
    ASSERT(decl->init->val.int_val == 42);
    return true;
}

static bool test_parse_if_else(void) {
    int errors;
    cc_ast_t *ast = parse_source(
        "int main(void) {\n"
        "    int x = 1;\n"
        "    if (x > 0) {\n"
        "        x = 2;\n"
        "    } else {\n"
        "        x = 3;\n"
        "    }\n"
        "    return x;\n"
        "}\n",
        &errors);
    ASSERT(errors == 0);

    cc_ast_t *func = ast->children[0];
    ASSERT(func->body->child_count == 3);  /* decl, if, return */

    cc_ast_t *ifstmt = func->body->children[1];
    ASSERT(ifstmt->kind == AST_IF);
    ASSERT(ifstmt->cond != NULL);
    ASSERT(ifstmt->cond->kind == AST_BINARY);
    ASSERT(ifstmt->cond->op == TOK_GT);
    ASSERT(ifstmt->left != NULL);   /* then branch */
    ASSERT(ifstmt->right != NULL);  /* else branch */
    return true;
}

static bool test_parse_while_loop(void) {
    int errors;
    cc_ast_t *ast = parse_source(
        "void f(void) {\n"
        "    int i = 0;\n"
        "    while (i < 10) {\n"
        "        i = i + 1;\n"
        "    }\n"
        "}\n",
        &errors);
    ASSERT(errors == 0);

    cc_ast_t *func = ast->children[0];
    cc_ast_t *loop = func->body->children[1];
    ASSERT(loop->kind == AST_WHILE);
    ASSERT(loop->cond != NULL);
    ASSERT(loop->body != NULL);
    return true;
}

static bool test_parse_for_loop(void) {
    int errors;
    cc_ast_t *ast = parse_source(
        "void f(void) {\n"
        "    int i;\n"
        "    for (i = 0; i < 10; i = i + 1) {\n"
        "        ;\n"
        "    }\n"
        "}\n",
        &errors);
    ASSERT(errors == 0);

    cc_ast_t *func = ast->children[0];
    cc_ast_t *forstmt = func->body->children[1];
    ASSERT(forstmt->kind == AST_FOR);
    ASSERT(forstmt->init != NULL);
    ASSERT(forstmt->cond != NULL);
    ASSERT(forstmt->step != NULL);
    ASSERT(forstmt->body != NULL);
    return true;
}

static bool test_parse_do_while(void) {
    int errors;
    cc_ast_t *ast = parse_source(
        "void f(void) {\n"
        "    int x = 1;\n"
        "    do {\n"
        "        x = x + 1;\n"
        "    } while (x < 10);\n"
        "}\n",
        &errors);
    ASSERT(errors == 0);

    cc_ast_t *func = ast->children[0];
    cc_ast_t *dowhile = func->body->children[1];
    ASSERT(dowhile->kind == AST_DO_WHILE);
    ASSERT(dowhile->body != NULL);
    ASSERT(dowhile->cond != NULL);
    return true;
}

static bool test_parse_switch(void) {
    int errors;
    cc_ast_t *ast = parse_source(
        "void f(void) {\n"
        "    int x = 1;\n"
        "    switch (x) {\n"
        "        case 1: x = 10; break;\n"
        "        case 2: x = 20; break;\n"
        "        default: x = 0; break;\n"
        "    }\n"
        "}\n",
        &errors);
    ASSERT(errors == 0);

    cc_ast_t *func = ast->children[0];
    cc_ast_t *sw = func->body->children[1];
    ASSERT(sw->kind == AST_SWITCH);
    ASSERT(sw->cond != NULL);
    ASSERT(sw->body != NULL);
    return true;
}

static bool test_parse_pointer_decl(void) {
    int errors;
    cc_ast_t *ast = parse_source(
        "int main(void) {\n"
        "    char *msg = \"hello\";\n"
        "    return 0;\n"
        "}\n",
        &errors);
    ASSERT(errors == 0);

    cc_ast_t *func = ast->children[0];
    cc_ast_t *decl = func->body->children[0];
    ASSERT(decl->kind == AST_VAR_DECL);
    ASSERT(decl->type != NULL);
    ASSERT(decl->type->kind == TYPE_POINTER);
    ASSERT(decl->type->base->kind == TYPE_CHAR);
    return true;
}

static bool test_parse_struct_decl(void) {
    int errors;
    cc_ast_t *ast = parse_source(
        "struct point { int x; int y; };\n"
        "int main(void) { return 0; }\n",
        &errors);
    ASSERT(errors == 0);
    ASSERT(ast->child_count >= 1);
    return true;
}

static bool test_parse_enum_decl(void) {
    int errors;
    cc_ast_t *ast = parse_source(
        "enum color { RED, GREEN = 5, BLUE };\n"
        "int main(void) { return 0; }\n",
        &errors);
    ASSERT(errors == 0);
    ASSERT(ast->child_count >= 1);
    return true;
}

static bool test_parse_expressions(void) {
    int errors;
    cc_ast_t *ast = parse_source(
        "int main(void) {\n"
        "    int a = 1 + 2 * 3;\n"
        "    return a;\n"
        "}\n",
        &errors);
    ASSERT(errors == 0);

    cc_ast_t *func = ast->children[0];
    cc_ast_t *decl = func->body->children[0];
    ASSERT(decl->init != NULL);
    /* 1 + (2 * 3): top-level should be + */
    ASSERT(decl->init->kind == AST_BINARY);
    ASSERT(decl->init->op == TOK_PLUS);
    /* Right child should be * */
    ASSERT(decl->init->right->kind == AST_BINARY);
    ASSERT(decl->init->right->op == TOK_STAR);
    return true;
}

static bool test_parse_assignment(void) {
    int errors;
    cc_ast_t *ast = parse_source(
        "int main(void) {\n"
        "    int x;\n"
        "    x = 42;\n"
        "    return x;\n"
        "}\n",
        &errors);
    ASSERT(errors == 0);

    cc_ast_t *func = ast->children[0];
    cc_ast_t *expr_stmt = func->body->children[1];
    ASSERT(expr_stmt->kind == AST_EXPR_STMT);
    ASSERT(expr_stmt->left != NULL);
    ASSERT(expr_stmt->left->kind == AST_ASSIGN);
    return true;
}

static bool test_parse_function_call(void) {
    int errors;
    cc_ast_t *ast = parse_source(
        "int foo(int a, int b);\n"
        "int main(void) {\n"
        "    int r = foo(1, 2);\n"
        "    return r;\n"
        "}\n",
        &errors);
    ASSERT(errors == 0);
    ASSERT(ast->child_count == 2);  /* prototype + main */

    cc_ast_t *func = ast->children[1];
    cc_ast_t *decl = func->body->children[0];
    ASSERT(decl->init != NULL);
    ASSERT(decl->init->kind == AST_CALL);
    ASSERT(decl->init->child_count == 2);  /* 2 args */
    return true;
}

static bool test_parse_unary_ops(void) {
    int errors;
    cc_ast_t *ast = parse_source(
        "int main(void) {\n"
        "    int x = 5;\n"
        "    int y = -x;\n"
        "    int z = !y;\n"
        "    return z;\n"
        "}\n",
        &errors);
    ASSERT(errors == 0);

    cc_ast_t *func = ast->children[0];
    /* y = -x */
    cc_ast_t *y_decl = func->body->children[1];
    ASSERT(y_decl->init->kind == AST_UNARY);
    ASSERT(y_decl->init->op == TOK_MINUS);

    /* z = !y */
    cc_ast_t *z_decl = func->body->children[2];
    ASSERT(z_decl->init->kind == AST_UNARY);
    ASSERT(z_decl->init->op == TOK_BANG);
    return true;
}

static bool test_parse_return_types(void) {
    int errors;
    cc_ast_t *ast = parse_source(
        "void f(void) { return; }\n"
        "int g(void) { return 42; }\n",
        &errors);
    ASSERT(errors == 0);
    ASSERT(ast->child_count == 2);

    /* void function */
    cc_ast_t *f = ast->children[0];
    ASSERT(f->type->base == cc_type_void());

    /* int function */
    cc_ast_t *g = ast->children[1];
    ASSERT(g->type->base == cc_type_int());
    return true;
}

static bool test_parse_hello_c(void) {
    /* Test the actual hello.c file content */
    int errors;
    cc_ast_t *ast = parse_source(
        "int main(void) {\n"
        "    int x = 42;\n"
        "    char *msg = \"Hello, IIgs!\";\n"
        "    if (x > 0) {\n"
        "        x = x + 1;\n"
        "    }\n"
        "    return 0;\n"
        "}\n",
        &errors);
    ASSERT(errors == 0);
    ASSERT(ast->child_count == 1);

    cc_ast_t *main_fn = ast->children[0];
    ASSERT(main_fn->kind == AST_FUNC_DECL);
    ASSERT(strcmp(main_fn->name, "main") == 0);
    ASSERT(main_fn->body->child_count == 4);  /* x decl, msg decl, if, return */
    return true;
}

static bool test_parse_ternary(void) {
    int errors;
    cc_ast_t *ast = parse_source(
        "int main(void) {\n"
        "    int x = 1;\n"
        "    int y = x > 0 ? 10 : 20;\n"
        "    return y;\n"
        "}\n",
        &errors);
    ASSERT(errors == 0);

    cc_ast_t *func = ast->children[0];
    cc_ast_t *y_decl = func->body->children[1];
    ASSERT(y_decl->init != NULL);
    ASSERT(y_decl->init->kind == AST_TERNARY);
    ASSERT(y_decl->init->cond != NULL);
    ASSERT(y_decl->init->left != NULL);
    ASSERT(y_decl->init->right != NULL);
    return true;
}

static bool test_parse_goto_label(void) {
    int errors;
    cc_ast_t *ast = parse_source(
        "void f(void) {\n"
        "    goto end;\n"
        "    end: return;\n"
        "}\n",
        &errors);
    ASSERT(errors == 0);

    cc_ast_t *func = ast->children[0];
    cc_ast_t *gto = func->body->children[0];
    ASSERT(gto->kind == AST_GOTO);
    ASSERT(strcmp(gto->name, "end") == 0);

    cc_ast_t *lbl = func->body->children[1];
    ASSERT(lbl->kind == AST_LABEL);
    ASSERT(strcmp(lbl->name, "end") == 0);
    return true;
}

static bool test_parse_array_subscript(void) {
    int errors;
    cc_ast_t *ast = parse_source(
        "int main(void) {\n"
        "    int arr[5];\n"
        "    arr[0] = 42;\n"
        "    return arr[0];\n"
        "}\n",
        &errors);
    ASSERT(errors == 0);

    cc_ast_t *func = ast->children[0];
    /* arr[5] declaration */
    cc_ast_t *decl = func->body->children[0];
    ASSERT(decl->type->kind == TYPE_ARRAY);
    ASSERT(decl->type->array_size == 5);

    /* arr[0] = 42 */
    cc_ast_t *assign_stmt = func->body->children[1];
    ASSERT(assign_stmt->left->kind == AST_ASSIGN);
    ASSERT(assign_stmt->left->left->kind == AST_SUBSCRIPT);
    return true;
}

static bool test_parse_global_var(void) {
    int errors;
    cc_ast_t *ast = parse_source(
        "int counter;\n"
        "int main(void) { return counter; }\n",
        &errors);
    ASSERT(errors == 0);
    ASSERT(ast->child_count == 2);

    cc_ast_t *gvar = ast->children[0];
    ASSERT(gvar->kind == AST_VAR_DECL);
    ASSERT(strcmp(gvar->name, "counter") == 0);
    return true;
}

static bool test_parse_cast_expr(void) {
    int errors;
    cc_ast_t *ast = parse_source(
        "int main(void) {\n"
        "    long x = 100;\n"
        "    int y = (int)x;\n"
        "    return y;\n"
        "}\n",
        &errors);
    ASSERT(errors == 0);

    cc_ast_t *func = ast->children[0];
    /* y = (int)x */
    cc_ast_t *y_decl = func->body->children[1];
    ASSERT(y_decl->kind == AST_VAR_DECL);
    ASSERT(y_decl->init != NULL);
    ASSERT(y_decl->init->kind == AST_CAST);
    ASSERT(y_decl->init->type != NULL);
    ASSERT(y_decl->init->type->kind == TYPE_INT);
    ASSERT(y_decl->init->left != NULL);
    ASSERT(y_decl->init->left->kind == AST_IDENT);
    return true;
}

static bool test_parse_init_list(void) {
    int errors;
    cc_ast_t *ast = parse_source(
        "int arr[3] = {10, 20, 30};\n"
        "int main(void) { return 0; }\n",
        &errors);
    ASSERT(errors == 0);
    ASSERT(ast->child_count == 2);

    cc_ast_t *arr = ast->children[0];
    ASSERT(arr->kind == AST_VAR_DECL);
    ASSERT(arr->init != NULL);
    ASSERT(arr->init->kind == AST_INIT_LIST);
    ASSERT(arr->init->child_count == 3);
    ASSERT(arr->init->children[0]->kind == AST_INT_LIT);
    ASSERT(arr->init->children[0]->val.int_val == 10);
    ASSERT(arr->init->children[1]->val.int_val == 20);
    ASSERT(arr->init->children[2]->val.int_val == 30);
    return true;
}

static bool test_parse_global_init(void) {
    int errors;
    cc_ast_t *ast = parse_source(
        "int counter = 42;\n"
        "int main(void) { return 0; }\n",
        &errors);
    ASSERT(errors == 0);
    ASSERT(ast->child_count == 2);

    cc_ast_t *gvar = ast->children[0];
    ASSERT(gvar->kind == AST_VAR_DECL);
    ASSERT(strcmp(gvar->name, "counter") == 0);
    ASSERT(gvar->init != NULL);
    ASSERT(gvar->init->kind == AST_INT_LIT);
    ASSERT(gvar->init->val.int_val == 42);
    return true;
}

/*===========================================================================
 * Main
 *===========================================================================*/

int main(void) {
    printf("cciigs parser tests\n");
    printf("====================\n");

    /* Type system */
    printf("\nType System:\n");
    TEST(base_types);
    TEST(pointer_type);
    TEST(array_type);
    TEST(struct_type);
    TEST(union_type);
    TEST(function_type);
    TEST(type_queries);
    TEST(type_promotion);
    TEST(type_common);
    TEST(type_to_str);
    TEST(type_to_str_overflow);

    /* Symbol table */
    printf("\nSymbol Table:\n");
    TEST(symtab_basic);
    TEST(symtab_scoping);
    TEST(symtab_shadowing);
    TEST(symtab_tags);
    TEST(symtab_local_lookup);

    /* Parser */
    printf("\nParser:\n");
    TEST(parse_empty);
    TEST(parse_simple_function);
    TEST(parse_variable_decl);
    TEST(parse_if_else);
    TEST(parse_while_loop);
    TEST(parse_for_loop);
    TEST(parse_do_while);
    TEST(parse_switch);
    TEST(parse_pointer_decl);
    TEST(parse_struct_decl);
    TEST(parse_enum_decl);
    TEST(parse_expressions);
    TEST(parse_assignment);
    TEST(parse_function_call);
    TEST(parse_unary_ops);
    TEST(parse_return_types);
    TEST(parse_hello_c);
    TEST(parse_ternary);
    TEST(parse_goto_label);
    TEST(parse_array_subscript);
    TEST(parse_global_var);
    TEST(parse_cast_expr);
    TEST(parse_init_list);
    TEST(parse_global_init);

    printf("\n====================\n");
    printf("Results: %d/%d passed\n", tests_passed, tests_run);

    return tests_passed == tests_run ? 0 : 1;
}
