/**
 * @file test_user_symbols.c
 * @brief Unit tests for User Symbol Database
 *
 * Part of Rosetta v2 Phase 3: Annotation Engine & User Symbols
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "user_symbols.h"

/*===========================================================================
 * Test Counters
 *===========================================================================*/

static int tests_run = 0;
static int tests_passed = 0;
static int tests_failed = 0;

static int write_text_file(const char *path, const char *text) {
    FILE *fp = fopen(path, "wb");
    if (!fp) return 0;
    fwrite(text, 1, strlen(text), fp);
    fclose(fp);
    return 1;
}

#define TEST(name) \
    do { \
        printf("  Testing %s... ", #name); \
        tests_run++; \
        if (test_##name()) { \
            printf("PASSED\n"); \
            tests_passed++; \
        } else { \
            printf("FAILED\n"); \
            tests_failed++; \
        } \
    } while(0)

#define ASSERT(cond) \
    do { \
        if (!(cond)) { \
            printf("ASSERT FAILED: %s at line %d\n", #cond, __LINE__); \
            return 0; \
        } \
    } while(0)

#define ASSERT_STR(expected, actual) \
    do { \
        if (strcmp((expected), (actual)) != 0) { \
            printf("ASSERT_STR FAILED: expected '%s', got '%s' at line %d\n", \
                   (expected), (actual), __LINE__); \
            return 0; \
        } \
    } while(0)

/*===========================================================================
 * Database Lifecycle Tests
 *===========================================================================*/

static int test_db_init(void) {
    user_symbol_db_t db;

    ASSERT(usym_db_init(&db) == true);
    ASSERT(db.symbols != NULL);
    ASSERT(db.count == 0);
    ASSERT(db.capacity > 0);
    ASSERT(db.dirty == false);

    usym_db_free(&db);
    return 1;
}

static int test_db_free(void) {
    user_symbol_db_t db;
    ASSERT(usym_db_init(&db) == true);

    usym_db_free(&db);
    ASSERT(db.symbols == NULL);
    ASSERT(db.count == 0);
    ASSERT(db.capacity == 0);

    /* Double free should be safe */
    usym_db_free(&db);
    return 1;
}

static int test_db_clear(void) {
    user_symbol_db_t db;
    ASSERT(usym_db_init(&db) == true);

    /* Add some symbols */
    usym_add(&db, 0x1000, 0, "Test1", USYM_LABEL);
    usym_add(&db, 0x2000, 0, "Test2", USYM_FUNCTION);
    ASSERT(db.count == 2);

    usym_db_clear(&db);
    ASSERT(db.count == 0);
    ASSERT(db.dirty == true);

    usym_db_free(&db);
    return 1;
}

/*===========================================================================
 * Symbol Management Tests
 *===========================================================================*/

static int test_add_symbol(void) {
    user_symbol_db_t db;
    ASSERT(usym_db_init(&db) == true);

    user_symbol_t *sym = usym_add(&db, 0x1000, 0, "MyFunction", USYM_FUNCTION);
    ASSERT(sym != NULL);
    ASSERT(sym->address == 0x1000);
    ASSERT(sym->bank == 0);
    ASSERT_STR("MyFunction", sym->name);
    ASSERT(sym->type == USYM_FUNCTION);
    ASSERT(db.count == 1);
    ASSERT(db.dirty == true);

    usym_db_free(&db);
    return 1;
}

static int test_add_multiple_symbols(void) {
    user_symbol_db_t db;
    ASSERT(usym_db_init(&db) == true);

    usym_add(&db, 0x1000, 0, "Func1", USYM_FUNCTION);
    usym_add(&db, 0x2000, 0, "Func2", USYM_FUNCTION);
    usym_add(&db, 0x3000, 0, "Label1", USYM_LABEL);
    usym_add(&db, 0x4000, 0, "Data1", USYM_DATA);

    ASSERT(db.count == 4);

    usym_db_free(&db);
    return 1;
}

static int test_add_duplicate_address(void) {
    user_symbol_db_t db;
    ASSERT(usym_db_init(&db) == true);

    usym_add(&db, 0x1000, 0, "Original", USYM_LABEL);
    ASSERT(db.count == 1);

    /* Adding at same address should update */
    user_symbol_t *sym = usym_add(&db, 0x1000, 0, "Updated", USYM_FUNCTION);
    ASSERT(sym != NULL);
    ASSERT_STR("Updated", sym->name);
    ASSERT(sym->type == USYM_FUNCTION);
    ASSERT(db.count == 1);  /* Still only one symbol */

    usym_db_free(&db);
    return 1;
}

static int test_add_different_banks(void) {
    user_symbol_db_t db;
    ASSERT(usym_db_init(&db) == true);

    usym_add(&db, 0x1000, 0, "Bank0", USYM_LABEL);
    usym_add(&db, 0x1000, 1, "Bank1", USYM_LABEL);
    usym_add(&db, 0x1000, 2, "Bank2", USYM_LABEL);

    ASSERT(db.count == 3);  /* Different banks = different symbols */

    usym_db_free(&db);
    return 1;
}

static int test_remove_symbol(void) {
    user_symbol_db_t db;
    ASSERT(usym_db_init(&db) == true);

    usym_add(&db, 0x1000, 0, "Keep1", USYM_LABEL);
    usym_add(&db, 0x2000, 0, "Remove", USYM_LABEL);
    usym_add(&db, 0x3000, 0, "Keep2", USYM_LABEL);
    ASSERT(db.count == 3);

    ASSERT(usym_remove(&db, 0x2000, 0) == true);
    ASSERT(db.count == 2);

    /* Verify correct symbol was removed */
    ASSERT(usym_find_by_addr(&db, 0x2000, 0) == NULL);
    ASSERT(usym_find_by_addr(&db, 0x1000, 0) != NULL);
    ASSERT(usym_find_by_addr(&db, 0x3000, 0) != NULL);

    usym_db_free(&db);
    return 1;
}

static int test_remove_nonexistent(void) {
    user_symbol_db_t db;
    ASSERT(usym_db_init(&db) == true);

    usym_add(&db, 0x1000, 0, "Test", USYM_LABEL);

    ASSERT(usym_remove(&db, 0x9999, 0) == false);
    ASSERT(db.count == 1);

    usym_db_free(&db);
    return 1;
}

/*===========================================================================
 * Lookup Tests
 *===========================================================================*/

static int test_find_by_addr(void) {
    user_symbol_db_t db;
    ASSERT(usym_db_init(&db) == true);

    usym_add(&db, 0x1000, 0, "Target", USYM_FUNCTION);
    usym_add(&db, 0x2000, 0, "Other", USYM_LABEL);

    user_symbol_t *sym = usym_find_by_addr(&db, 0x1000, 0);
    ASSERT(sym != NULL);
    ASSERT_STR("Target", sym->name);

    sym = usym_find_by_addr(&db, 0x9999, 0);
    ASSERT(sym == NULL);

    usym_db_free(&db);
    return 1;
}

static int test_find_by_name(void) {
    user_symbol_db_t db;
    ASSERT(usym_db_init(&db) == true);

    usym_add(&db, 0x1000, 0, "FindMe", USYM_FUNCTION);
    usym_add(&db, 0x2000, 0, "Other", USYM_LABEL);

    user_symbol_t *sym = usym_find_by_name(&db, "FindMe");
    ASSERT(sym != NULL);
    ASSERT(sym->address == 0x1000);

    /* Case insensitive */
    sym = usym_find_by_name(&db, "findme");
    ASSERT(sym != NULL);
    ASSERT(sym->address == 0x1000);

    sym = usym_find_by_name(&db, "FINDME");
    ASSERT(sym != NULL);

    sym = usym_find_by_name(&db, "NotFound");
    ASSERT(sym == NULL);

    usym_db_free(&db);
    return 1;
}

static int test_get_name(void) {
    user_symbol_db_t db;
    ASSERT(usym_db_init(&db) == true);

    usym_add(&db, 0x1000, 0, "TestName", USYM_LABEL);

    const char *name = usym_get_name(&db, 0x1000, 0);
    ASSERT(name != NULL);
    ASSERT_STR("TestName", name);

    name = usym_get_name(&db, 0x9999, 0);
    ASSERT(name == NULL);

    usym_db_free(&db);
    return 1;
}

static int test_has_symbol(void) {
    user_symbol_db_t db;
    ASSERT(usym_db_init(&db) == true);

    usym_add(&db, 0x1000, 0, "Test", USYM_LABEL);

    ASSERT(usym_has_symbol(&db, 0x1000, 0) == true);
    ASSERT(usym_has_symbol(&db, 0x2000, 0) == false);
    ASSERT(usym_has_symbol(&db, 0x1000, 1) == false);

    usym_db_free(&db);
    return 1;
}

/*===========================================================================
 * Symbol Properties Tests
 *===========================================================================*/

static int test_set_comment(void) {
    user_symbol_db_t db;
    ASSERT(usym_db_init(&db) == true);

    user_symbol_t *sym = usym_add(&db, 0x1000, 0, "Test", USYM_LABEL);
    ASSERT(sym != NULL);

    ASSERT(usym_set_comment(sym, "This is a comment") == true);
    ASSERT_STR("This is a comment", sym->comment);
    ASSERT(sym->modified == true);

    /* Clear comment */
    ASSERT(usym_set_comment(sym, NULL) == true);
    ASSERT(sym->comment[0] == '\0');

    usym_db_free(&db);
    return 1;
}

static int test_set_size(void) {
    user_symbol_db_t db;
    ASSERT(usym_db_init(&db) == true);

    user_symbol_t *sym = usym_add(&db, 0x1000, 0, "DataBlock", USYM_DATA);
    ASSERT(sym != NULL);

    ASSERT(usym_set_size(sym, 256) == true);
    ASSERT(sym->size == 256);
    ASSERT(sym->modified == true);

    usym_db_free(&db);
    return 1;
}

static int test_count(void) {
    user_symbol_db_t db;
    ASSERT(usym_db_init(&db) == true);

    ASSERT(usym_count(&db) == 0);

    usym_add(&db, 0x1000, 0, "One", USYM_LABEL);
    ASSERT(usym_count(&db) == 1);

    usym_add(&db, 0x2000, 0, "Two", USYM_LABEL);
    ASSERT(usym_count(&db) == 2);

    usym_db_free(&db);
    return 1;
}

/*===========================================================================
 * Validation Tests
 *===========================================================================*/

static int test_is_valid_name(void) {
    /* Valid names */
    ASSERT(usym_is_valid_name("MyFunction") == true);
    ASSERT(usym_is_valid_name("_private") == true);
    ASSERT(usym_is_valid_name("Func123") == true);
    ASSERT(usym_is_valid_name("a") == true);
    ASSERT(usym_is_valid_name("A_B_C") == true);

    /* Invalid names */
    ASSERT(usym_is_valid_name(NULL) == false);
    ASSERT(usym_is_valid_name("") == false);
    ASSERT(usym_is_valid_name("123abc") == false);  /* Starts with digit */
    ASSERT(usym_is_valid_name("my-func") == false); /* Contains hyphen */
    ASSERT(usym_is_valid_name("my func") == false); /* Contains space */
    ASSERT(usym_is_valid_name("my.func") == false); /* Contains dot */

    return 1;
}

static int test_sanitize_name(void) {
    char buf[64];

    usym_sanitize_name("ValidName", buf, sizeof(buf));
    ASSERT_STR("ValidName", buf);

    usym_sanitize_name("invalid-name", buf, sizeof(buf));
    ASSERT_STR("invalid_name", buf);

    usym_sanitize_name("has spaces", buf, sizeof(buf));
    ASSERT_STR("has_spaces", buf);

    usym_sanitize_name("123start", buf, sizeof(buf));
    ASSERT(buf[0] == '_' || (buf[0] >= 'a' && buf[0] <= 'z'));

    return 1;
}

static int test_generate_name(void) {
    char buf[64];

    int len = usym_generate_name(0x1234, USYM_FUNCTION, buf, sizeof(buf));
    ASSERT(len > 0);
    ASSERT(strstr(buf, "FN") != NULL);
    ASSERT(strstr(buf, "1234") != NULL);

    len = usym_generate_name(0x1234, USYM_LABEL, buf, sizeof(buf));
    ASSERT(strstr(buf, "LOC") != NULL);

    len = usym_generate_name(0x1234, USYM_DATA, buf, sizeof(buf));
    ASSERT(strstr(buf, "DATA") != NULL);

    return 1;
}

/*===========================================================================
 * Type Name Tests
 *===========================================================================*/

static int test_type_name(void) {
    ASSERT_STR("unknown", usym_type_name(USYM_UNKNOWN));
    ASSERT_STR("function", usym_type_name(USYM_FUNCTION));
    ASSERT_STR("label", usym_type_name(USYM_LABEL));
    ASSERT_STR("variable", usym_type_name(USYM_VARIABLE));
    ASSERT_STR("constant", usym_type_name(USYM_CONSTANT));
    ASSERT_STR("data", usym_type_name(USYM_DATA));
    ASSERT_STR("string", usym_type_name(USYM_STRING));
    ASSERT_STR("comment", usym_type_name(USYM_COMMENT));

    return 1;
}

static int test_type_parse(void) {
    ASSERT(usym_type_parse("function") == USYM_FUNCTION);
    ASSERT(usym_type_parse("FUNCTION") == USYM_FUNCTION);
    ASSERT(usym_type_parse("label") == USYM_LABEL);
    ASSERT(usym_type_parse("variable") == USYM_VARIABLE);
    ASSERT(usym_type_parse("data") == USYM_DATA);
    ASSERT(usym_type_parse("notavalidtype") == USYM_UNKNOWN);
    ASSERT(usym_type_parse(NULL) == USYM_UNKNOWN);

    return 1;
}

/*===========================================================================
 * Iteration Tests
 *===========================================================================*/

static int iteration_count;
static void count_callback(const user_symbol_t *sym, void *context) {
    (void)context;
    if (sym) iteration_count++;
}

static int test_foreach(void) {
    user_symbol_db_t db;
    ASSERT(usym_db_init(&db) == true);

    usym_add(&db, 0x1000, 0, "One", USYM_FUNCTION);
    usym_add(&db, 0x2000, 0, "Two", USYM_LABEL);
    usym_add(&db, 0x3000, 0, "Three", USYM_DATA);

    iteration_count = 0;
    usym_foreach(&db, count_callback, NULL);
    ASSERT(iteration_count == 3);

    usym_db_free(&db);
    return 1;
}

static int test_foreach_type(void) {
    user_symbol_db_t db;
    ASSERT(usym_db_init(&db) == true);

    usym_add(&db, 0x1000, 0, "Func1", USYM_FUNCTION);
    usym_add(&db, 0x2000, 0, "Func2", USYM_FUNCTION);
    usym_add(&db, 0x3000, 0, "Label1", USYM_LABEL);
    usym_add(&db, 0x4000, 0, "Data1", USYM_DATA);

    iteration_count = 0;
    usym_foreach_type(&db, USYM_FUNCTION, count_callback, NULL);
    ASSERT(iteration_count == 2);

    iteration_count = 0;
    usym_foreach_type(&db, USYM_LABEL, count_callback, NULL);
    ASSERT(iteration_count == 1);

    usym_db_free(&db);
    return 1;
}

static int test_foreach_range(void) {
    user_symbol_db_t db;
    ASSERT(usym_db_init(&db) == true);

    usym_add(&db, 0x1000, 0, "Before", USYM_LABEL);
    usym_add(&db, 0x2000, 0, "InRange1", USYM_LABEL);
    usym_add(&db, 0x2500, 0, "InRange2", USYM_LABEL);
    usym_add(&db, 0x3000, 0, "InRange3", USYM_LABEL);
    usym_add(&db, 0x4000, 0, "After", USYM_LABEL);

    iteration_count = 0;
    usym_foreach_range(&db, 0x2000, 0x3000, count_callback, NULL);
    ASSERT(iteration_count == 3);

    usym_db_free(&db);
    return 1;
}

/*===========================================================================
 * Edge Case Tests
 *===========================================================================*/

static int test_null_db(void) {
    ASSERT(usym_db_init(NULL) == false);
    ASSERT(usym_add(NULL, 0x1000, 0, "Test", USYM_LABEL) == NULL);
    ASSERT(usym_remove(NULL, 0x1000, 0) == false);
    ASSERT(usym_find_by_addr(NULL, 0x1000, 0) == NULL);
    ASSERT(usym_find_by_name(NULL, "Test") == NULL);
    ASSERT(usym_get_name(NULL, 0x1000, 0) == NULL);
    ASSERT(usym_has_symbol(NULL, 0x1000, 0) == false);
    ASSERT(usym_count(NULL) == 0);

    /* These should not crash */
    usym_db_free(NULL);
    usym_db_clear(NULL);
    usym_foreach(NULL, count_callback, NULL);

    return 1;
}

static int test_invalid_name_add(void) {
    user_symbol_db_t db;
    ASSERT(usym_db_init(&db) == true);

    /* Should reject invalid names */
    ASSERT(usym_add(&db, 0x1000, 0, NULL, USYM_LABEL) == NULL);
    ASSERT(usym_add(&db, 0x1000, 0, "", USYM_LABEL) == NULL);
    ASSERT(usym_add(&db, 0x1000, 0, "123invalid", USYM_LABEL) == NULL);
    ASSERT(db.count == 0);

    usym_db_free(&db);
    return 1;
}

static int test_capacity_growth(void) {
    user_symbol_db_t db;
    ASSERT(usym_db_init(&db) == true);

    /* Add many symbols to test growth */
    char name[32];
    for (int i = 0; i < 200; i++) {
        snprintf(name, sizeof(name), "Sym%d", i);
        user_symbol_t *sym = usym_add(&db, 0x1000 + i, 0, name, USYM_LABEL);
        ASSERT(sym != NULL);
    }

    ASSERT(db.count == 200);
    ASSERT(db.capacity >= 200);

    /* Verify all symbols are findable */
    user_symbol_t *sym = usym_find_by_name(&db, "Sym0");
    ASSERT(sym != NULL);
    sym = usym_find_by_name(&db, "Sym199");
    ASSERT(sym != NULL);

    usym_db_free(&db);
    return 1;
}

static int test_load_json_with_nested_unknown_values(void) {
    user_symbol_db_t db;
    char path[128];
    const char *json =
        "{"
        "\"symbols\":["
        "{"
        "\"address\":\"0x1000\","
        "\"name\":\"FuncNested\","
        "\"type\":\"function\","
        "\"meta\":{\"tags\":[\"a\",{\"deep\":true}],\"score\":7}"
        "}"
        "]"
        "}";

    ASSERT(usym_db_init(&db) == true);
    snprintf(path, sizeof(path), "test_user_symbols_nested_%d.json", rand());
    ASSERT(write_text_file(path, json) == 1);

    ASSERT(usym_load_json(&db, path) == true);
    ASSERT(db.count == 1);
    ASSERT(usym_find_by_name(&db, "FuncNested") != NULL);

    remove(path);
    usym_db_free(&db);
    return 1;
}

static int test_reject_malformed_json(void) {
    user_symbol_db_t db;
    char path[128];
    const char *json =
        "{"
        "\"symbols\":["
        "{"
        "\"address\":\"0x1000\","
        "\"name\":\"Broken\""
        "}";

    ASSERT(usym_db_init(&db) == true);
    snprintf(path, sizeof(path), "test_user_symbols_bad_%d.json", rand());
    ASSERT(write_text_file(path, json) == 1);

    ASSERT(usym_load_json(&db, path) == false);
    ASSERT(db.count == 0);

    remove(path);
    usym_db_free(&db);
    return 1;
}

/*===========================================================================
 * Main Test Runner
 *===========================================================================*/

int main(int argc, char *argv[]) {
    (void)argc;
    (void)argv;

    printf("=== User Symbols Unit Tests ===\n\n");

    printf("Database lifecycle tests:\n");
    TEST(db_init);
    TEST(db_free);
    TEST(db_clear);

    printf("\nSymbol management tests:\n");
    TEST(add_symbol);
    TEST(add_multiple_symbols);
    TEST(add_duplicate_address);
    TEST(add_different_banks);
    TEST(remove_symbol);
    TEST(remove_nonexistent);

    printf("\nLookup tests:\n");
    TEST(find_by_addr);
    TEST(find_by_name);
    TEST(get_name);
    TEST(has_symbol);

    printf("\nSymbol properties tests:\n");
    TEST(set_comment);
    TEST(set_size);
    TEST(count);

    printf("\nValidation tests:\n");
    TEST(is_valid_name);
    TEST(sanitize_name);
    TEST(generate_name);

    printf("\nType name tests:\n");
    TEST(type_name);
    TEST(type_parse);

    printf("\nIteration tests:\n");
    TEST(foreach);
    TEST(foreach_type);
    TEST(foreach_range);

    printf("\nEdge case tests:\n");
    TEST(null_db);
    TEST(invalid_name_add);
    TEST(capacity_growth);
    TEST(load_json_with_nested_unknown_values);
    TEST(reject_malformed_json);

    printf("\n=== Test Summary ===\n");
    printf("Tests run:    %d\n", tests_run);
    printf("Tests passed: %d\n", tests_passed);
    printf("Tests failed: %d\n", tests_failed);

    return tests_failed > 0 ? 1 : 0;
}
