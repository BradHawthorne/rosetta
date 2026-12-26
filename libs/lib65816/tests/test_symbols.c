/**
 * @file test_symbols.c
 * @brief Unit tests for symbol table
 */

#include "lib65816.h"
#include "lib65816_symbols.h"
#include <stdio.h>
#include <string.h>
#include <assert.h>

static int tests_passed = 0;
static int tests_failed = 0;

#define TEST(name) static void test_##name(void)
#define RUN_TEST(name) do { \
    printf("  Testing " #name "... "); \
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

/*===========================================================================
 * Basic Symbol Table Tests
 *===========================================================================*/

TEST(create_destroy) {
    symbol_table_t *table = symtab_create(0, true);
    ASSERT(table != NULL);
    symtab_free(table);
}

TEST(define_lookup) {
    symbol_table_t *table = symtab_create(0, true);
    ASSERT(table != NULL);

    symbol_t *sym = symtab_define(table, "START", 0x2000, SYM_LABEL, 0);
    ASSERT(sym != NULL);
    ASSERT(sym->value == 0x2000);
    ASSERT(sym->type == SYM_LABEL);
    ASSERT(strcmp(sym->name, "START") == 0);

    symbol_t *found = symtab_lookup(table, "START");
    ASSERT(found == sym);

    symbol_t *notfound = symtab_lookup(table, "NOTEXIST");
    ASSERT(notfound == NULL);

    symtab_free(table);
}

TEST(case_sensitive) {
    symbol_table_t *table = symtab_create(0, true);  /* Case sensitive */

    symtab_define(table, "Start", 0x1000, SYM_LABEL, 0);
    symtab_define(table, "START", 0x2000, SYM_LABEL, 0);
    symtab_define(table, "start", 0x3000, SYM_LABEL, 0);

    symbol_t *s1 = symtab_lookup(table, "Start");
    symbol_t *s2 = symtab_lookup(table, "START");
    symbol_t *s3 = symtab_lookup(table, "start");

    ASSERT(s1 != NULL && s1->value == 0x1000);
    ASSERT(s2 != NULL && s2->value == 0x2000);
    ASSERT(s3 != NULL && s3->value == 0x3000);
    ASSERT(s1 != s2 && s2 != s3);

    symtab_free(table);
}

TEST(case_insensitive) {
    symbol_table_t *table = symtab_create(0, false);  /* Case insensitive */

    symtab_define(table, "Start", 0x1000, SYM_LABEL, 0);

    symbol_t *s1 = symtab_lookup(table, "Start");
    symbol_t *s2 = symtab_lookup(table, "START");
    symbol_t *s3 = symtab_lookup(table, "start");

    ASSERT(s1 != NULL && s1->value == 0x1000);
    ASSERT(s1 == s2);
    ASSERT(s2 == s3);

    symtab_free(table);
}

/*===========================================================================
 * Forward Reference Tests
 *===========================================================================*/

TEST(forward_reference) {
    symbol_table_t *table = symtab_create(0, true);

    /* Create forward reference */
    symbol_t *fwd = symtab_forward_ref(table, "FUTURE");
    ASSERT(fwd != NULL);
    ASSERT(fwd->flags & SYMF_FORWARD);
    ASSERT(!(fwd->flags & SYMF_DEFINED));

    /* Resolve forward reference */
    symbol_t *def = symtab_define(table, "FUTURE", 0x5000, SYM_LABEL, 0);
    ASSERT(def == fwd);  /* Same symbol */
    ASSERT(def->value == 0x5000);
    ASSERT(def->flags & SYMF_DEFINED);
    ASSERT(!(def->flags & SYMF_FORWARD));

    symtab_free(table);
}

/*===========================================================================
 * SET Variable Tests
 *===========================================================================*/

TEST(set_variable) {
    symbol_table_t *table = symtab_create(0, true);

    /* Define SET variable */
    symbol_t *s1 = symtab_define(table, "COUNT", 1, SYM_SET, 0);
    ASSERT(s1 != NULL);
    ASSERT(s1->value == 1);

    /* Redefine SET variable (should be allowed) */
    symbol_t *s2 = symtab_define(table, "COUNT", 2, SYM_SET, 0);
    ASSERT(s2 == s1);
    ASSERT(s2->value == 2);

    /* Redefine again */
    symbol_t *s3 = symtab_define(table, "COUNT", 100, SYM_SET, 0);
    ASSERT(s3 == s1);
    ASSERT(s3->value == 100);

    symtab_free(table);
}

/*===========================================================================
 * Value Retrieval Tests
 *===========================================================================*/

TEST(get_value) {
    symbol_table_t *table = symtab_create(0, true);

    symtab_define(table, "ADDR", 0x8000, SYM_EQUATE, 0);

    uint32_t value;
    bool found = symtab_get_value(table, "ADDR", &value);
    ASSERT(found);
    ASSERT(value == 0x8000);

    found = symtab_get_value(table, "NOTEXIST", &value);
    ASSERT(!found);

    symtab_free(table);
}

TEST(is_defined) {
    symbol_table_t *table = symtab_create(0, true);

    symtab_define(table, "DEFINED", 0x1234, SYM_LABEL, 0);
    symtab_forward_ref(table, "FORWARD");

    ASSERT(symtab_is_defined(table, "DEFINED"));
    ASSERT(!symtab_is_defined(table, "FORWARD"));
    ASSERT(!symtab_is_defined(table, "NOTEXIST"));

    symtab_free(table);
}

/*===========================================================================
 * Export Tests
 *===========================================================================*/

TEST(exports) {
    symbol_table_t *table = symtab_create(0, true);

    symtab_define(table, "LOCAL1", 0x1000, SYM_LABEL, 0);
    symtab_define(table, "EXPORT1", 0x2000, SYM_LABEL, SYMF_EXPORTED);
    symtab_define(table, "LOCAL2", 0x3000, SYM_LABEL, 0);
    symtab_define(table, "EXPORT2", 0x4000, SYM_LABEL, SYMF_EXPORTED);

    symbol_t *exports[10];
    size_t count = symtab_get_exports(table, exports, 10);
    ASSERT(count == 2);

    symtab_free(table);
}

/*===========================================================================
 * Undefined Symbol Tests
 *===========================================================================*/

TEST(undefined) {
    symbol_table_t *table = symtab_create(0, true);

    symtab_define(table, "DEF1", 0x1000, SYM_LABEL, 0);
    symtab_forward_ref(table, "UNDEF1");
    symtab_forward_ref(table, "UNDEF2");
    symtab_define(table, "DEF2", 0x2000, SYM_LABEL, 0);

    symbol_t *undefined[10];
    size_t count = symtab_get_undefined(table, undefined, 10);
    ASSERT(count == 2);

    symtab_free(table);
}

/*===========================================================================
 * Clear Tests
 *===========================================================================*/

TEST(clear) {
    symbol_table_t *table = symtab_create(0, true);

    symtab_define(table, "SYM1", 0x1000, SYM_LABEL, 0);
    symtab_define(table, "SYM2", 0x2000, SYM_LABEL, 0);

    ASSERT(symtab_lookup(table, "SYM1") != NULL);
    ASSERT(symtab_lookup(table, "SYM2") != NULL);

    symtab_clear(table);

    ASSERT(symtab_lookup(table, "SYM1") == NULL);
    ASSERT(symtab_lookup(table, "SYM2") == NULL);

    /* Should be able to add new symbols after clear */
    symtab_define(table, "SYM3", 0x3000, SYM_LABEL, 0);
    ASSERT(symtab_lookup(table, "SYM3") != NULL);

    symtab_free(table);
}

/*===========================================================================
 * Main
 *===========================================================================*/

int main(void) {
    printf("lib65816 symbol table tests\n");
    printf("===========================\n");

    lib65816_init();

    RUN_TEST(create_destroy);
    RUN_TEST(define_lookup);
    RUN_TEST(case_sensitive);
    RUN_TEST(case_insensitive);
    RUN_TEST(forward_reference);
    RUN_TEST(set_variable);
    RUN_TEST(get_value);
    RUN_TEST(is_defined);
    RUN_TEST(exports);
    RUN_TEST(undefined);
    RUN_TEST(clear);

    lib65816_cleanup();

    printf("===========================\n");
    printf("Results: %d passed, %d failed\n", tests_passed, tests_failed);

    return tests_failed > 0 ? 1 : 0;
}
