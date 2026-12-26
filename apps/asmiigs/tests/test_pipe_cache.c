#include "expression.h"
#include <stdio.h>
#include <string.h>
void expr_cache_init(void);
int expr_evaluate_cached(const char *, const expr_context_t *, expr_result_t *, uint32_t);
static int checks, failed;
#define CHECK(x) do { ++checks; if (!(x)) { ++failed; printf("FAIL line %d: %s\n", __LINE__, #x); } } while(0)
static void value(int32_t expected) {
    expr_context_t ctx = {0}; expr_result_t result;
    CHECK(expr_evaluate_cached("2|1", &ctx, &result, 0x2000) == 0);
    CHECK(result.is_resolved && result.value == expected);
}
int main(void) {
    expr_cache_init();
    CHECK(expr_get_pipe_binding() == EXPR_PIPE_OR); value(3);
    expr_pipe_binding_t outer = expr_set_pipe_binding(EXPR_PIPE_SHIFT);
    CHECK(outer == EXPR_PIPE_OR); CHECK(expr_get_pipe_binding() == EXPR_PIPE_SHIFT); value(4);
    expr_pipe_binding_t inner = expr_set_pipe_binding(EXPR_PIPE_OR);
    CHECK(inner == EXPR_PIPE_SHIFT); value(3);
    CHECK(expr_set_pipe_binding(inner) == EXPR_PIPE_OR); value(4);
    CHECK(expr_set_pipe_binding(outer) == EXPR_PIPE_SHIFT); value(3);
    CHECK(expr_get_pipe_binding() == EXPR_PIPE_OR);
    CHECK(expr_set_pipe_binding((expr_pipe_binding_t)99) == EXPR_PIPE_OR);
    CHECK(expr_get_pipe_binding() == EXPR_PIPE_OR); value(3);
    expr_context_t ctx = {0}; expr_result_t result;
    expr_set_pipe_binding(EXPR_PIPE_SHIFT); expr_cache_init();
    for (int i = 0; i < 2; ++i) {
        expr_reset_pipe_errors();
        CHECK(expr_evaluate_cached("missing|-8", &ctx, &result, 0x2100) == -1);
        CHECK(!result.is_resolved);
        CHECK(expr_get_pipe_errors() == 1);
    }
    expr_reset_pipe_errors(); ctx.pass1 = true;
    CHECK(expr_evaluate_cached("forward|-8", &ctx, &result, 0x2200) == -1);
    CHECK(expr_get_pipe_errors() == 0);
    ctx.pass1 = false; ctx.symbols = symtab_create(32, false);
    CHECK(ctx.symbols != NULL);
    CHECK(symtab_define(ctx.symbols, "forward", 0x12345678, SYM_EQUATE, SYMF_ABSOLUTE) != NULL);
    CHECK(expr_evaluate_cached("forward|-8", &ctx, &result, 0x2200) == 0);
    CHECK(result.is_resolved && result.value == 0x123456);
    CHECK(expr_get_pipe_errors() == 0);
    /* A previously absolute symbol in another evaluation context must not
     * let the cache bypass the dependent-expression refusal. */
    symbol_table_t *other_symbols = symtab_create(32, false);
    CHECK(other_symbols != NULL);
    symbol_t *relative = symtab_define(other_symbols, "forward", 0x1234,
                                      SYM_LABEL, SYMF_NONE);
    CHECK(relative != NULL);
    relative->segment = 1;
    symbol_table_t *absolute_symbols = ctx.symbols;
    ctx.symbols = other_symbols;
    expr_reset_pipe_errors();
    /* ASM-178 (gsos601, 16 Nov 2026): a relocatable `label|-8` is now the ORCA shift, emitted as a relocation
     * record (shift -8 on the label's own offset).  The cache must still not hand back the absolute context's value. */
    CHECK(expr_evaluate_cached("forward|-8", &ctx, &result, 0x2200) == 0);
    CHECK(result.is_resolved && result.value == 0x1234 && result.reloc_shift == -8 && result.segment == 1);
    CHECK(expr_get_pipe_errors() == 0);
    symtab_free(absolute_symbols); symtab_free(other_symbols);
    expr_set_pipe_binding(EXPR_PIPE_OR);
    printf("%d checks, %d failures\n", checks, failed); return failed != 0;
}
