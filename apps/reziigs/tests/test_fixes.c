/*
 * test_fixes.c - runtime-value regression tests for three reziigs defects.
 *
 * These assert the actual emitted/parsed VALUES (not mere compile success),
 * and each FAILS on the pre-fix code:
 *
 *   (a) parser.c typed-template rejection must fail the compile. Rewinding to
 *       raw bytes after a type mismatch merely replaced empty output with
 *       a plausible payload that no longer obeyed the declared template.
 *
 *   (b) parser.c expression evaluator: it had no operator precedence
 *       ("1 + 2 * 3" folded to 9) and dropped the shift operators entirely
 *       ("(1 << 8)" aborted the compile; a bare "x << n" yielded x).  It must
 *       now honor C precedence: "1 + 2 * 3" == 7 and "(1 << 8)" == 256.
 *
 *   (c) lexer.c string escapes: escape sequences were copied verbatim, so
 *       "\n" went out as the two bytes '\','n'.  A string with "\n" must now
 *       encode the single 0x0A byte (and "\0x41" the single 0x41 byte).
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include "rez.h"

bool rez_parse(rez_file_t *rf, const char *source, size_t length,
               const rez_options_t *options);

static int tests_passed = 0;
static int tests_failed = 0;

#define RUN_TEST(name) do { \
    printf("  %-50s ", #name); \
    test_##name(); \
} while(0)

#define ASSERT(cond) do { \
    if (!(cond)) { \
        printf("FAIL at line %d: %s\n", __LINE__, #cond); \
        tests_failed++; \
        return; \
    } \
} while(0)

#define PASS() do { printf("PASS\n"); tests_passed++; } while(0)

static const rez_options_t OPTS = {
    .include_paths = NULL, .include_count = 0,
    .verbose = false, .debug = false, .output_format = "resource"
};

/* Ledger REZ-14a.  A IIGS resource type is a number (REZ-04): the
 * fixtures' made-up type names are #defined here, as Types.rez defines
 * Apple's.  Apple's canonical names (rMenuItem, rPString ...) need none. */
static bool parse_src(rez_file_t *rf, const char *src) {
    static const char pre[] =
        "#define rTest $8100\n"
        "#define rNums $8101\n"
        "#define rBlob $8102\n"
        "#define rArithmetic $8103\n"
        ;
    size_t n = strlen(pre) + strlen(src) + 1;
    char *buf = (char *)malloc(n);
    if (!buf) return false;
    snprintf(buf, n, "%s%s", pre, src);
    bool ok = rez_parse(rf, buf, strlen(buf), &OPTS);
    free(buf);
    return ok;
}

/* A string cannot silently replace a declared integer field. */
static void test_encodable_type_mismatch_is_refused(void) {
    const char *src =
        "type rNums {\n"
        "  integer;\n"
        "  integer;\n"
        "};\n"
        "resource rNums(1) {\n"
        "  \"hi\", 0x1234\n"
        "};\n";
    rez_file_t *rf = rez_file_create();
    ASSERT(!parse_src(rf, src));
    ASSERT(rf->count == 0);
    ASSERT(strstr(rez_get_error(rf), "rNums") != NULL);
    rez_file_free(rf);
    PASS();
}

static void test_raw_body_expressions_are_values(void) {
    const char *src =
        "#define kBase 5\n"
        "resource rCustomScheme(1) { 1 + 2, (kBase << 4) | 3, -2 };\n";
    const uint8_t expected[] = {3, 0, 83, 0, 254, 255};
    rez_file_t *rf = rez_file_create();
    ASSERT(parse_src(rf, src));
    ASSERT(rf->count == 1);
    ASSERT(rf->resources[0].data_size == sizeof(expected));
    ASSERT(memcmp(rf->resources[0].data, expected, sizeof(expected)) == 0);
    rez_file_free(rf);
    PASS();
}

static void test_invalid_arithmetic_is_refused(void) {
    const char *sources[] = {
        "resource rCustomScheme(7 / 0) { 1 };",
        "resource rCustomScheme(1 << 64) { 1 };",
        "resource rCustomScheme(1 >> -1) { 1 };",
        "type rArithmetic { integer; }; resource rArithmetic(1) { 7 / 0 };",
        "resource rCustomScheme(1) { 1 << 64 };"
    };
    for (size_t i = 0; i < sizeof(sources) / sizeof(sources[0]); ++i) {
        rez_file_t *rf = rez_file_create();
        ASSERT(!parse_src(rf, sources[i]));
        ASSERT(rez_get_error(rf) != NULL);
        rez_file_free(rf);
    }
    PASS();
}

/*=== (b) expression precedence: "1 + 2 * 3" == 7 (not 9). ===================
 * The resource ID is parsed via the expression evaluator, so it is the
 * observable runtime value of the folded expression. */
static void test_expr_precedence_mul_over_add(void) {
    const char *src = "resource rPString(1 + 2 * 3) { $\"01 41\" };";
    rez_file_t *rf = rez_file_create();
    ASSERT(parse_src(rf, src));
    ASSERT(rf->count == 1);
    ASSERT(rf->resources[0].id == 7);
    rez_file_free(rf);
    PASS();
}

/*=== (b) shift operator: "(1 << 8)" == 256. =================================
 * Pre-fix this aborted the compile (the fold range excluded << / >>), so
 * rez_parse returned false; post-fix it evaluates to 256. */
static void test_expr_left_shift(void) {
    const char *src = "resource rPString((1 << 8)) { $\"01 41\" };";
    rez_file_t *rf = rez_file_create();
    ASSERT(parse_src(rf, src));
    ASSERT(rf->count == 1);
    ASSERT(rf->resources[0].id == 256);
    rez_file_free(rf);
    PASS();
}

/*=== (b) combined precedence with shift: "1 | 2 << 4" == 33. ================
 * << (prec 4) binds tighter than | (prec 1): 2<<4 = 32, 1|32 = 33. */
static void test_expr_shift_below_or(void) {
    const char *src = "resource rPString(1 | 2 << 4) { $\"01 41\" };";
    rez_file_t *rf = rez_file_create();
    ASSERT(parse_src(rf, src));
    ASSERT(rf->count == 1);
    ASSERT(rf->resources[0].id == 33);
    rez_file_free(rf);
    PASS();
}

/*=== (c) "\n" decodes to the single 0x0D byte (REZ-10). ==============================
 * rCString is untemplated -> the raw path emits the string's bytes verbatim,
 * so the emitted data is exactly the decoded string content. */
static void test_string_escape_newline(void) {
    const char *src = "resource rCString(1) { \"\\n\" };";
    rez_file_t *rf = rez_file_create();
    ASSERT(parse_src(rf, src));
    ASSERT(rf->count == 1);
    ASSERT(rf->resources[0].data_size == 1);
    ASSERT(rf->resources[0].data[0] == 0x0D);   /* REZ-10: the IIGS return */
    rez_file_free(rf);
    PASS();
}

/*=== (c) "\0x41" decodes to the single 0x41 byte. ==========================*/
static void test_string_escape_hex(void) {
    const char *src = "resource rCString(2) { \"\\0x41\" };";
    rez_file_t *rf = rez_file_create();
    ASSERT(parse_src(rf, src));
    ASSERT(rf->count == 1);
    ASSERT(rf->resources[0].data_size == 1);
    ASSERT(rf->resources[0].data[0] == 0x41);
    rez_file_free(rf);
    PASS();
}

/*=== (c) mixed escapes + literals: "A\tB\\C" -> 'A',0x09,'B','\\','C'. ======*/
static void test_string_escape_mixed(void) {
    const char *src = "resource rCString(3) { \"A\\tB\\\\C\" };";
    rez_file_t *rf = rez_file_create();
    ASSERT(parse_src(rf, src));
    ASSERT(rf->count == 1);
    const uint8_t exp[] = { 'A', 0x09, 'B', '\\', 'C' };
    ASSERT(rf->resources[0].data_size == sizeof exp);
    ASSERT(memcmp(rf->resources[0].data, exp, sizeof exp) == 0);
    rez_file_free(rf);
    PASS();
}

/*=== (d) duplicate (type,id) is REAL last-wins, not a silent append. ========
 * Pre-fix: the second rez_add_resource() APPENDED a second entry, so count==2
 * and rez_find_resource() returned the FIRST (stale) copy — "last wins" was
 * never delivered and the emitted fork carried two index entries for one
 * (type,id).  Post-fix: exactly one entry survives and it holds the LAST
 * definition's data. */
static void test_duplicate_resource_last_wins(void) {
    rez_file_t *rf = rez_file_create();
    ASSERT(rf != NULL);
    const uint8_t first[]  = { 0xAA };
    const uint8_t second[] = { 0xBB, 0xCC };
    ASSERT(rez_add_resource(rf, rPString, 1, "first",  0, first,  sizeof first));
    ASSERT(rez_add_resource(rf, rPString, 1, "second", 0, second, sizeof second));
    /* Exactly one index entry per (type,id): the append is gone. */
    ASSERT(rf->count == 1);
    ASSERT(rf->warning_count == 1);
    rez_resource_t *r = rez_find_resource(rf, rPString, 1);
    ASSERT(r != NULL);
    /* The surviving entry is the LAST definition. */
    ASSERT(r->data_size == sizeof second);
    ASSERT(memcmp(r->data, second, sizeof second) == 0);
    ASSERT(r->name && strcmp(r->name, "second") == 0);
    rez_file_free(rf);
    PASS();
}

/*=== (e) rez_type_from_name understands the '$' hex sigil. ===================
 * Pre-fix the "$"-prefixed path used strtol(name, NULL, 0), which does NOT
 * understand '$' and returned 0 for every "$XXXX" type code.  Named lookups
 * and the C-style "0x" form must keep working. */
static void test_type_from_name_dollar_hex(void) {
    ASSERT(rez_type_from_name("$8001") == 0x8001);
    ASSERT(rez_type_from_name("$C003") == 0xC003);
    ASSERT(rez_type_from_name("0x8002") == 0x8002);   /* 0x form unaffected */
    ASSERT(rez_type_from_name("rMenu")  == rMenu);    /* named lookup intact */
    PASS();
}

/*=== (f) an array element that consumes ZERO body values cannot blow up. =====
 * `array { fill byte; }` has an element template that pulls nothing from the
 * body, so before the non-advance guard the encoder spun to REZ_MAX_ARRAY_ELEMS
 * (100000) emitting bogus zero bytes. The non-advance guard bounds the work;
 * the remaining values must now be rejected instead of silently discarded. */
static void test_array_zero_consume_element_bounded(void) {
    const char *src =
        "type rBlob {\n"
        "  array {\n"
        "    fill byte;\n"
        "  };\n"
        "};\n"
        "resource rBlob(1) {\n"
        "  { 1, 2, 3 }\n"
        "};\n";
    rez_file_t *rf = rez_file_create();
    ASSERT(!parse_src(rf, src));
    ASSERT(rf->count == 0);
    ASSERT(strstr(rez_get_error(rf), "rBlob") != NULL);
    rez_file_free(rf);
    PASS();
}

/* Assert resource[0].data == expected[explen], printing both on a mismatch. */
static bool rez_data_eq(rez_file_t *rf, const unsigned char *exp, size_t explen) {
    if (rf->count != 1) { printf("[count=%zu] ", rf->count); return false; }
    rez_resource_t *r = &rf->resources[0];
    if (r->data_size != explen || memcmp(r->data, exp, explen) != 0) {
        printf("\n    got:  ");
        for (size_t i = 0; i < r->data_size; i++) printf("%02X ", r->data[i]);
        printf("\n    want: ");
        for (size_t i = 0; i < explen; i++) printf("%02X ", exp[i]);
        printf("\n    ");
        return false;
    }
    return true;
}

/*=== Ledger REZ-01: `_` is a digit-group separator, not a terminator. ===
 *
 * The number scanner stopped at `_`, so `0b1111_1111` lexed as the binary
 * number 1111 -- FIFTEEN -- and the remaining `_1111` became a separate
 * identifier token.  A literal silently one sixteenth of what was written,
 * with rc 0.  `asmiigs` documents the same separator for `$1234_5678` and
 * `%1010_1010`, so a Rez author has every reason to expect it.  Asserted
 * against the EMITTED BYTES, not against the lexer, because the emitted bytes
 * are where the wrong value landed. */
static void test_digit_separators(void) {
    const char *src =
        "type rTest {\n  integer;\n  integer;\n  integer;\n  integer;\n};\n"
        "resource rTest(1) {\n"
        "  0b1111_1111, $12_34, 0x00_FF, 1_000\n"
        "};\n";
    rez_file_t *rf = rez_file_create();
    ASSERT(parse_src(rf, src));
    const unsigned char exp[] = {
        0xFF, 0x00,       /* 0b1111_1111 == 255, not 15 */
        0x34, 0x12,       /* $12_34 */
        0xFF, 0x00,       /* 0x00_FF */
        0xE8, 0x03        /* 1_000 */
    };
    ASSERT(rez_data_eq(rf, exp, sizeof exp));
    rez_file_free(rf);
    PASS();
}
/* A separator is legal only BETWEEN digits, and a prefix with no digits at all
 * is not a number.  `$_12`, `$` and `0x` used to fall out of the digit loop with
 * value 0 and be handed back as the NUMBER ZERO -- a resource ID or mask
 * silently zeroed by a typo, which is the failure this entry is about. */
static void test_prefix_without_digits_is_an_error(void) {
    static const char *srcs[] = {
        "type rTest {\n  integer;\n};\nresource rTest(1) {\n  $_12\n};\n",
        "type rTest {\n  integer;\n};\nresource rTest(1) {\n  0x\n};\n",
        "type rTest {\n  integer;\n};\nresource rTest(1) {\n  0b\n};\n",
    };
    for (size_t i = 0; i < sizeof srcs / sizeof srcs[0]; i++) {
        rez_file_t *rf = rez_file_create();
        bool ok = parse_src(rf, srcs[i]);
        rez_file_free(rf);
        ASSERT(!ok);
    }
    PASS();
}

/*=== Ledger REZ-01: an undefined identifier must not encode as 0. ===
 *
 * Unresolved identifiers "evaluated to 0 so expressions still parse
 * structurally" -- so a typo'd enum name, or a constant from an include the
 * compiler could not find, became the number ZERO in the emitted resource fork,
 * with rc 0 and nothing said.  A resource ID, a bit mask or a rectangle
 * silently zeroed is exactly the failure this entry is about. */
static void test_undefined_identifier_is_an_error(void) {
    const char *src =
        "type rTest {\n  integer;\n};\n"
        "resource rTest(1) {\n  kNoSuchConstant\n};\n";
    rez_file_t *rf = rez_file_create();
    ASSERT(!parse_src(rf, src));
    rez_file_free(rf);
    PASS();
}

/* ...and a DEFINED one still resolves, so the guard cannot be satisfied by
 * rejecting every identifier. */
static void test_defined_identifier_still_resolves(void) {
    const char *src =
        "#define kAnswer 42\n"
        "type rTest {\n  integer;\n};\n"
        "resource rTest(1) {\n  kAnswer\n};\n";
    rez_file_t *rf = rez_file_create();
    ASSERT(parse_src(rf, src));
    const unsigned char exp[] = { 0x2A, 0x00 };
    ASSERT(rez_data_eq(rf, exp, sizeof exp));
    rez_file_free(rf);
    PASS();
}

/*=== Ledger REZ-01: `cstring` emits its terminator. ========================
 *
 * `cstring`/`string` were in the unsupported set, so a template using either
 * was refused; before that refusal existed they fell through to the raw path
 * and emitted the characters with NO terminator.  For a C string that is the
 * difference between a resource and a buffer overrun in whatever reads it.
 *
 * The fixed-width forms are asserted too, and deliberately: a `cstring[6]`
 * whose text filled all six bytes with no NUL would be the original defect
 * moved into a new place.  `string` sits beside it as the control that says
 * the terminator belongs to `cstring` specifically and is not sprayed on
 * every text field -- the trailing $FF sentinel is what shows where each
 * field actually ends. */
static void test_cstring_is_terminated(void) {
    const char *src =
        "type rTest {\n  cstring;\n\n};\n"
        "resource rTest(1) {\n  \"ABC\"\n};\n";
    rez_file_t *rf = rez_file_create();
    ASSERT(parse_src(rf, src));
    const unsigned char exp[] = { 0x41, 0x42, 0x43, 0x00 };
    ASSERT(rez_data_eq(rf, exp, sizeof exp));
    rez_file_free(rf);
    PASS();
}

static void test_cstring_fixed_width_still_terminated(void) {
    const char *src =
        "type rTest {\n  cstring[6];\n\n};\n"
        "resource rTest(1) {\n  \"ABC\"\n};\n";
    rez_file_t *rf = rez_file_create();
    ASSERT(parse_src(rf, src));
    const unsigned char exp[] = { 0x41, 0x42, 0x43, 0x00, 0x00, 0x00 };
    ASSERT(rez_data_eq(rf, exp, sizeof exp));
    rez_file_free(rf);
    PASS();
}

static void test_string_has_no_count_and_no_terminator(void) {
    const char *src =
        "type rTest {\n  string;\n  byte = 255;\n\n};\n"
        "resource rTest(1) {\n  \"ABC\"\n};\n";
    rez_file_t *rf = rez_file_create();
    ASSERT(parse_src(rf, src));
    const unsigned char exp[] = { 0x41, 0x42, 0x43, 0xFF };
    ASSERT(rez_data_eq(rf, exp, sizeof exp));
    rez_file_free(rf);
    PASS();
}

static void test_string_fixed_width_pads(void) {
    const char *src =
        "type rTest {\n  string[5];\n  byte = 255;\n\n};\n"
        "resource rTest(1) {\n  \"ABC\"\n};\n";
    rez_file_t *rf = rez_file_create();
    ASSERT(parse_src(rf, src));
    const unsigned char exp[] = { 0x41, 0x42, 0x43, 0x00, 0x00, 0xFF };
    ASSERT(rez_data_eq(rf, exp, sizeof exp));
    rez_file_free(rf);
    PASS();
}

/* ...and `wstring` is STILL refused, by name.  Implementing two of the three
 * must not quietly widen into 'text fields are fine now': the word-length
 * framing is not something to guess at, and a refusal that names the
 * construct is the documented outcome for it. */
static void test_wstring_is_still_refused(void) {
    const char *src =
        /* REZ-17: plain wstring is now measured (Apple's Installer
         * rDiskNames) and encoded; the fixed-length form is not. */
        "type rTest {\n  wstring[4];\n};\n"
        "resource rTest(1) {\n  \"ABC\"\n};\n";
    rez_file_t *rf = rez_file_create();
    ASSERT(!parse_src(rf, src));
    ASSERT(rf->error && strstr(rf->error, "wstring") != NULL);
    rez_file_free(rf);
    PASS();
}

/*=== Ledger REZ-01: a duplicate resource is reported, and --strict fails. ==
 *
 * The duplicate branch put its message in `rf->error` -- the channel a FAILED
 * compile is read from -- bumped a `warning_count` that `main.c` never read,
 * and returned true.  So one of two definitions of the same (type,id) was
 * discarded with NOTHING on stderr and rc 0, and a later genuine write
 * failure printed this stale message as its own reason.
 *
 * Last-wins stays the default (the comment at the site claims ORCA Rez does
 * that, and settling it needs the manual), but silence is not a property of
 * last-wins.  `--strict` -- which already means 'fail on the thing that would
 * otherwise be quietly dropped' for attribute names -- makes it fatal. */
static void test_duplicate_under_strict_is_refused(void) {
    rez_file_t *rf = rez_file_create();
    ASSERT(rf != NULL);
    rf->strict = true;
    const uint8_t first[]  = { 0xAA };
    const uint8_t second[] = { 0xBB };
    ASSERT(rez_add_resource(rf, rPString, 1, NULL, 0, first, sizeof first));
    ASSERT(!rez_add_resource(rf, rPString, 1, NULL, 0, second, sizeof second));
    /* The refusal must reach the error channel, and the FIRST definition
     * must survive intact -- a strict refusal that had already overwritten
     * would be the silent discard wearing an error message. */
    ASSERT(rf->error && strstr(rf->error, "Duplicate") != NULL);
    ASSERT(rf->count == 1);
    rez_resource_t *r = rez_find_resource(rf, rPString, 1);
    ASSERT(r && r->data_size == sizeof first && r->data[0] == 0xAA);
    rez_file_free(rf);
    PASS();
}

/* ...and a distinct (type,id) is untouched by strict mode, so the check
 * cannot be satisfied by refusing every second resource. */
static void test_strict_allows_distinct_ids(void) {
    rez_file_t *rf = rez_file_create();
    ASSERT(rf != NULL);
    rf->strict = true;
    const uint8_t d[] = { 0xAA };
    ASSERT(rez_add_resource(rf, rPString, 1, NULL, 0, d, sizeof d));
    ASSERT(rez_add_resource(rf, rPString, 2, NULL, 0, d, sizeof d));
    ASSERT(rez_add_resource(rf, rCString, 1, NULL, 0, d, sizeof d));
    ASSERT(rf->count == 3);
    ASSERT(rf->warning_count == 0);
    rez_file_free(rf);
    PASS();
}

int main(void) {
    printf("reziigs defect-fix regression tests\n");
    RUN_TEST(encodable_type_mismatch_is_refused);
    RUN_TEST(raw_body_expressions_are_values);
    RUN_TEST(invalid_arithmetic_is_refused);
    RUN_TEST(expr_precedence_mul_over_add);
    RUN_TEST(expr_left_shift);
    RUN_TEST(expr_shift_below_or);
    RUN_TEST(string_escape_newline);
    RUN_TEST(string_escape_hex);
    RUN_TEST(string_escape_mixed);
    RUN_TEST(duplicate_resource_last_wins);
    RUN_TEST(type_from_name_dollar_hex);
    RUN_TEST(array_zero_consume_element_bounded);
    RUN_TEST(digit_separators);
    RUN_TEST(prefix_without_digits_is_an_error);
    RUN_TEST(undefined_identifier_is_an_error);
    RUN_TEST(defined_identifier_still_resolves);
    RUN_TEST(cstring_is_terminated);
    RUN_TEST(cstring_fixed_width_still_terminated);
    RUN_TEST(string_has_no_count_and_no_terminator);
    RUN_TEST(string_fixed_width_pads);
    RUN_TEST(wstring_is_still_refused);
    RUN_TEST(duplicate_under_strict_is_refused);
    RUN_TEST(strict_allows_distinct_ids);
    printf("\nResults: %d passed, %d failed\n", tests_passed, tests_failed);
    return tests_failed > 0 ? 1 : 0;
}
