/**
 * @file test_omf.c
 * @brief Unit tests for OMF v2.1 reading and writing
 */

#include "lib65816.h"
#include "lib65816_omf.h"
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
 * OMF File Creation Tests
 *===========================================================================*/

TEST(create_destroy) {
    omf_file_t *omf = omf_file_create();
    ASSERT(omf != NULL);
    omf_file_free(omf);
}

TEST(segment_creation) {
    omf_file_t *omf = omf_file_create();
    ASSERT(omf != NULL);

    omf_segment_t *seg = omf_add_segment(omf, "~MAIN", OMF_KIND_CODE);
    ASSERT(seg != NULL);
    ASSERT(strcmp(seg->seg_name, "~MAIN") == 0);
    ASSERT(seg->seg_num == 1);  /* First segment is 1 */

    omf_segment_t *seg2 = omf_add_segment(omf, "DATA", OMF_KIND_DATA);
    ASSERT(seg2 != NULL);
    ASSERT(strcmp(seg2->seg_name, "DATA") == 0);
    ASSERT(seg2->seg_num == 2);

    omf_file_free(omf);
}

TEST(segment_data) {
    omf_file_t *omf = omf_file_create();
    omf_segment_t *seg = omf_add_segment(omf, "CODE", OMF_KIND_CODE);
    ASSERT(seg != NULL);

    uint8_t code[] = { 0xA9, 0x42, 0x60 };  /* LDA #$42; RTS */
    int ok = omf_segment_append(seg, code, sizeof(code));
    ASSERT(ok == 0);
    ASSERT(seg->data_len == 3);
    ASSERT(seg->data != NULL);
    ASSERT(memcmp(seg->data, code, 3) == 0);

    /* Add more data */
    uint8_t more[] = { 0xEA, 0xEA };  /* NOP; NOP */
    ok = omf_segment_append(seg, more, sizeof(more));
    ASSERT(ok == 0);
    ASSERT(seg->data_len == 5);

    omf_file_free(omf);
}

/*===========================================================================
 * Relocation Tests
 *===========================================================================*/

TEST(relocation_add) {
    omf_file_t *omf = omf_file_create();
    omf_segment_t *seg = omf_add_segment(omf, "CODE", OMF_KIND_CODE);

    uint8_t code[] = { 0x20, 0x00, 0x00 };  /* JSR $0000 (placeholder) */
    omf_segment_append(seg, code, sizeof(code));

    int ok = omf_segment_add_reloc(seg, 1, 2, 0, 0x1000);
    ASSERT(ok == 0);
    ASSERT(seg->reloc_count == 1);

    omf_file_free(omf);
}

/*===========================================================================
 * Symbol Record Tests
 *===========================================================================*/

TEST(symbol_records) {
    omf_file_t *omf = omf_file_create();
    omf_segment_t *seg = omf_add_segment(omf, "CODE", OMF_KIND_CODE);

    /* Add entry point (exported) */
    int ok = omf_segment_add_symbol(seg, "START", 0x0000, true);
    ASSERT(ok == 0);

    /* Add local symbol (not exported) */
    ok = omf_segment_add_symbol(seg, "_printf", 0x100, false);
    ASSERT(ok == 0);

    ASSERT(seg->symbol_count == 2);

    omf_file_free(omf);
}

/*===========================================================================
 * Segment Kind Tests
 *===========================================================================*/

TEST(segment_kinds) {
    omf_file_t *omf = omf_file_create();
    omf_segment_t *seg = omf_add_segment(omf, "CODE", OMF_KIND_CODE);

    ASSERT(seg->kind == OMF_KIND_CODE);
    seg->align = 0x100;  /* Page aligned */
    seg->org = 0x2000;

    ASSERT(seg->align == 0x100);
    ASSERT(seg->org == 0x2000);

    /* Test data segment */
    omf_segment_t *data_seg = omf_add_segment(omf, "DATA", OMF_KIND_DATA);
    ASSERT(data_seg != NULL);
    ASSERT(data_seg->kind == OMF_KIND_DATA);

    /* Test jump table segment */
    omf_segment_t *jt_seg = omf_add_segment(omf, "JUMPS", OMF_KIND_JUMP_TABLE);
    ASSERT(jt_seg != NULL);
    ASSERT(jt_seg->kind == OMF_KIND_JUMP_TABLE);

    omf_file_free(omf);
}

/*===========================================================================
 * File Write Tests
 *===========================================================================*/

TEST(write_to_file) {
    omf_file_t *omf = omf_file_create();
    omf_segment_t *seg = omf_add_segment(omf, "TEST", OMF_KIND_CODE);

    uint8_t code[] = { 0xA9, 0x00, 0x60 };
    omf_segment_append(seg, code, sizeof(code));

    /* Write to a temporary file */
    const char *tmpfile = "test_omf_output.omf";
    int result = omf_file_write(omf, tmpfile);
    ASSERT(result == 0);

    /* Clean up temp file */
    remove(tmpfile);

    omf_file_free(omf);
}

TEST(segment_finalize) {
    omf_file_t *omf = omf_file_create();
    omf_segment_t *seg = omf_add_segment(omf, "MAIN", OMF_KIND_CODE);
    seg->org = 0x2000;

    uint8_t code[] = { 0x18, 0xFB, 0xC2, 0x30 };  /* CLC; XCE; REP #$30 */
    omf_segment_append(seg, code, sizeof(code));

    /* Finalize updates length field */
    int result = omf_segment_finalize(seg);
    ASSERT(result == 0);
    ASSERT(seg->length == 4);

    omf_file_free(omf);
}

TEST(segment_reserved_field_roundtrip) {
    omf_file_t *omf = omf_file_create();
    omf_segment_t *seg = omf_add_segment(omf, "CPU", OMF_KIND_CODE);
    ASSERT(seg != NULL);

    seg->unused = 0x0008;

    uint8_t code[] = { 0xEA, 0x60 };
    omf_segment_append(seg, code, sizeof(code));

    const char *tmpfile = "test_omf_reserved.omf";
    ASSERT(omf_file_write(omf, tmpfile) == 0);
    omf_file_free(omf);

    omf = omf_file_read(tmpfile);
    remove(tmpfile);
    ASSERT(omf != NULL);
    ASSERT(omf->segment_count == 1);
    ASSERT(omf->segments[0].unused == 0x0008);

    omf_file_free(omf);
}

TEST(extern_addend_roundtrip) {
    omf_file_t *omf = omf_file_create();
    omf_segment_t *seg = omf_add_segment(omf, "REFS", OMF_KIND_CODE);
    ASSERT(seg != NULL);
    const int32_t addends[] = {0, 0x12345, -0x12345};
    const uint8_t shifts[] = {0, (uint8_t)-8, (uint8_t)-16};
    uint32_t offset = 0;
    for (uint8_t size = 1; size <= 4; size++) {
        for (size_t a = 0; a < 3; a++) {
            for (size_t sh = 0; sh < 3; sh++) {
                ASSERT(omf_segment_add_extern_ref_addend(seg, offset, size,
                    shifts[sh], "target", addends[a]) == 0);
                for (uint8_t b = 0; b < size; b++)
                    ASSERT(omf_segment_append_byte(seg, 0) == 0);
                offset += size;
            }
        }
    }
    ASSERT(omf_segment_add_symdiff(seg, offset, 2, 0, "end", "start") == 0);
    seg->extern_refs[seg->extern_ref_count - 1].addend = -7;
    ASSERT(omf_segment_append_byte(seg, 0) == 0);
    ASSERT(omf_segment_append_byte(seg, 0) == 0);
    ASSERT(omf_segment_add_extern_ref(seg, offset + 2, 1, 0, "plain") == 0);
    ASSERT(seg->extern_refs[seg->extern_ref_count - 1].addend == 0);
    ASSERT(omf_segment_append_byte(seg, 0) == 0);
    const char *path = "test_omf_extern_addend.omf";
    for (int pass = 0; pass < 2; pass++) {
        ASSERT(omf_file_write(omf, path) == 0);
        omf_file_t *read = omf_file_read(path);
        remove(path);
        ASSERT(read != NULL && read->segment_count == 1);
        omf_segment_t *got = &read->segments[0];
        ASSERT(got->extern_ref_count == 38);
        ASSERT(got->data_len == seg->data_len);
        for (size_t e = 0; e < got->extern_ref_count; e++) {
            const omf_extern_ref_t *a = &seg->extern_refs[e], *b = &got->extern_refs[e];
            ASSERT(a->offset == b->offset && a->size == b->size && a->shift == b->shift);
            ASSERT(a->addend == b->addend);
            ASSERT(strcmp(a->name, b->name) == 0 && strcmp(a->name2, b->name2) == 0);
        }
        omf_file_free(omf);
        omf = read;
        seg = got;
    }
    omf_file_free(omf);
}

/*===========================================================================
 * Error Handling Tests
 *===========================================================================*/

TEST(null_handling) {
    omf_file_free(NULL);  /* Should not crash */

    ASSERT(omf_add_segment(NULL, "TEST", OMF_KIND_CODE) == NULL);
    ASSERT(omf_segment_append(NULL, NULL, 0) != 0);

    /* Note: omf_add_segment with NULL name is allowed (creates segment with empty name) */
    omf_file_t *omf = omf_file_create();
    omf_file_free(omf);
}

/*===========================================================================
 * Multi-Segment Tests
 *===========================================================================*/

TEST(multi_segment) {
    omf_file_t *omf = omf_file_create();

    /* Create multiple segments */
    omf_segment_t *code = omf_add_segment(omf, "CODE", OMF_KIND_CODE);
    omf_segment_t *data = omf_add_segment(omf, "DATA", OMF_KIND_DATA);
    omf_segment_t *init = omf_add_segment(omf, "INIT", OMF_KIND_INIT);

    ASSERT(code != NULL);
    ASSERT(data != NULL);
    ASSERT(init != NULL);

    /* Verify segment numbers */
    ASSERT(code->seg_num == 1);
    ASSERT(data->seg_num == 2);
    ASSERT(init->seg_num == 3);

    /* Add data to each */
    uint8_t code_bytes[] = { 0x20, 0x00, 0x10 };
    uint8_t data_bytes[] = { 0x48, 0x65, 0x6C, 0x6C, 0x6F, 0x00 };
    uint8_t init_bytes[] = { 0xA9, 0x01, 0x60 };

    omf_segment_append(code, code_bytes, sizeof(code_bytes));
    omf_segment_append(data, data_bytes, sizeof(data_bytes));
    omf_segment_append(init, init_bytes, sizeof(init_bytes));

    ASSERT(code->data_len == 3);
    ASSERT(data->data_len == 6);
    ASSERT(init->data_len == 3);

    omf_file_free(omf);
}

TEST(interseg_reference) {
    omf_file_t *omf = omf_file_create();

    omf_segment_t *seg1 = omf_add_segment(omf, "SEG1", OMF_KIND_CODE);
    omf_segment_t *seg2 = omf_add_segment(omf, "SEG2", OMF_KIND_CODE);

    /* Add code with intersegment reference */
    uint8_t code[] = { 0x22, 0x00, 0x00, 0x00 };  /* JSL placeholder */
    omf_segment_append(seg1, code, sizeof(code));

    /* Add intersegment reference to SEG2 */
    int result = omf_segment_add_interseg(seg1, 1, 3, 0, seg2->seg_num, 0x0000);
    ASSERT(result == 0);
    ASSERT(seg1->interseg_count == 1);

    omf_file_free(omf);
}

/*===========================================================================
 * Main
 *===========================================================================*/

int main(void) {
    printf("lib65816 OMF tests\n");
    printf("==================\n");

    lib65816_init();

    RUN_TEST(create_destroy);
    RUN_TEST(segment_creation);
    RUN_TEST(segment_data);
    RUN_TEST(relocation_add);
    RUN_TEST(symbol_records);
    RUN_TEST(segment_kinds);
    RUN_TEST(write_to_file);
    RUN_TEST(segment_finalize);
    RUN_TEST(segment_reserved_field_roundtrip);
    RUN_TEST(extern_addend_roundtrip);
    RUN_TEST(null_handling);
    RUN_TEST(multi_segment);
    RUN_TEST(interseg_reference);

    lib65816_cleanup();

    printf("==================\n");
    printf("Results: %d passed, %d failed\n", tests_passed, tests_failed);

    return tests_failed > 0 ? 1 : 0;
}
