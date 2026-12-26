/**
 * @file test_archive.c
 * @brief Unit tests for liblink archive module
 */

#include "liblink.h"
#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#include <process.h>
#define test_pid _getpid
#else
#include <unistd.h>
#define test_pid getpid
#endif

static int tests_passed = 0;
static int tests_failed = 0;

#define TEST(name) static void test_##name(void)
#define RUN_TEST(name) do { \
    int prior_failures = tests_failed; \
    printf("  Running %s...", #name); \
    test_##name(); \
    if (tests_failed == prior_failures) { \
        printf(" PASS\n"); \
        tests_passed++; \
    } \
} while(0)

#define ASSERT(cond) do { \
    if (!(cond)) { \
        printf(" FAIL\n"); \
        printf("    Assertion failed: %s\n", #cond); \
        printf("    At %s:%d\n", __FILE__, __LINE__); \
        tests_failed++; \
        return; \
    } \
} while(0)

/*===========================================================================
 * Tests
 *===========================================================================*/

TEST(search_paths_create) {
    liblink_search_paths_t *paths = liblink_paths_create();
    ASSERT(paths != NULL);
    ASSERT(paths->count == 0);
    liblink_paths_free(paths);
}

TEST(search_paths_add) {
    liblink_search_paths_t *paths = liblink_paths_create();
    ASSERT(paths != NULL);

    ASSERT(liblink_paths_add(paths, "/usr/lib"));
    ASSERT(paths->count == 1);

    ASSERT(liblink_paths_add(paths, "/opt/lib"));
    ASSERT(paths->count == 2);

    liblink_paths_free(paths);
}

TEST(archive_null_handling) {
    /* Should handle NULL gracefully */
    ASSERT(liblink_archive_find_symbol(NULL, "test") == NULL);
    ASSERT(!liblink_archive_has_symbol(NULL, "test"));
    liblink_archive_close(NULL);  /* Should not crash */
}

TEST(archive_nonexistent_file) {
    liblink_archive_t *archive = liblink_archive_open("/nonexistent/file.lib");
    bool rejected = archive == NULL;
    liblink_archive_close(archive);
    ASSERT(rejected); /* Documented NULL-on-error contract. */
}

/* Independent minimal MakeLib dictionary. Do not generate this with the
 * production writer: the three-LCONST framing and offset index are the oracle.
 * Dictionary at 0, leaf segment at 104, code A9 42 00 6B. */
static size_t wire_header(uint8_t *p, const char *name, uint16_t kind,
                          uint32_t length, uint32_t size) {
    size_t n = strlen(name), data = 55 + n;
    memset(p, 0, data);
    liblink_write_u32_le(p, size);
    liblink_write_u32_le(p + 8, length);
    p[14] = 4; p[15] = 2;
    liblink_write_u16_le(p + 20, kind);
    liblink_write_u16_le(p + 40, 44);
    liblink_write_u16_le(p + 42, (uint16_t)data);
    p[54] = (uint8_t)n;
    memcpy(p + 55, name, n);
    return data;
}

static size_t canonical_fixture(uint8_t *b) {
    size_t p = wire_header(b, "LIBRARY", 8, 0, 104);
    b[p++] = 0xF2; liblink_write_u32_le(b + p, 9); p += 4;
    b[p++] = 7; b[p++] = 0; b[p++] = 6; memcpy(b + p, "wire.a", 6); p += 6;
    b[p++] = 0xF2; liblink_write_u32_le(b + p, 12); p += 4;
    liblink_write_u32_le(b + p, 0); p += 4;
    liblink_write_u16_le(b + p, 7); p += 2;
    liblink_write_u16_le(b + p, 0); p += 2;
    liblink_write_u32_le(b + p, 104); p += 4;
    b[p++] = 0xF2; liblink_write_u32_le(b + p, 5); p += 4;
    b[p++] = 4; memcpy(b + p, "leaf", 4); p += 4; b[p++] = 0;
    p += wire_header(b + p, "leaf", 0, 4, 65);
    b[p++] = 4; b[p++] = 0xA9; b[p++] = 0x42; b[p++] = 0; b[p++] = 0x6B;
    b[p++] = 0;
    return p;
}

static bool write_fixture(const char *path, const uint8_t *b, size_t size) {
    FILE *fp = fopen(path, "wb");
    if (!fp) return false;
    bool ok = fwrite(b, 1, size, fp) == size;
    return fclose(fp) == 0 && ok;
}

TEST(canonical_archive_api) {
    uint8_t b[256];
    char path[96];
    snprintf(path, sizeof(path), "archive-wire-%ld.lib", (long)test_pid());
    size_t size = canonical_fixture(b);
    ASSERT(size == 169);
    ASSERT(write_fixture(path, b, size));
    liblink_archive_t *archive = liblink_archive_open(path);
    bool valid = archive != NULL && liblink_archive_get_error(archive) == NULL;
    const liblink_archive_symbol_t *sym = valid ?
        liblink_archive_find_symbol(archive, "leaf") : NULL;
    bool index_ok = sym && sym->file_num == 7 && sym->segment_num == 0 && !sym->is_private;
    liblink_omf_file_t *omf = index_ok ? liblink_archive_extract_for_symbol(archive, "leaf") : NULL;
    bool extracted = omf && !omf->has_error && omf->segment_count == 1 &&
        strcmp(omf->segments[0]->seg_name, "leaf") == 0 &&
        omf->segments[0]->data_len == 4 &&
        memcmp(omf->segments[0]->data, "\xA9\x42\x00\x6B", 4) == 0;
    if (omf) liblink_omf_file_free(omf);
    liblink_archive_close(archive);
    remove(path);
    ASSERT(valid);
    ASSERT(index_ok);
    ASSERT(extracted);
}

TEST(canonical_malformed_api) {
    uint8_t b[384];
    char path[96];
    snprintf(path, sizeof(path), "archive-invalid-%ld.lib", (long)test_pid());
    for (int which = 0; which < 26; ++which) {
        size_t size = canonical_fixture(b);
        switch (which) {
            case 0: b[62] = 0xF1; break;              /* wrong LCONST */
            case 1: liblink_write_u32_le(b + 63, UINT32_MAX); break;
            case 2: liblink_write_u32_le(b + 77, 11); break; /* entry stride */
            case 3: liblink_write_u32_le(b + 81, 1); break;  /* inside name */
            case 4: b[99] = 0; break;                /* embedded NUL */
            case 5: liblink_write_u32_le(b + 89, 0); break; /* dictionary */
            case 6: liblink_write_u32_le(b + 89, 105); break; /* header interior */
            case 7: liblink_write_u32_le(b + 89, 170); break; /* past EOF */
            case 8: b[98] = 255; break;              /* truncated name */
            case 9: b[103] = 0xF2; break;            /* no END */
            case 10: size = 11; break;              /* no complete header */
            case 11: b[size++] = 0xFF; break;        /* unexplained tail */
            case 12: memset(b + size, 0, 47); size += 47; break;
            case 13: b[14] = 3; break;              /* unsupported numeric width */
            case 14: b[15] = 9; break;              /* unsupported version */
            case 15: b[32] = 1; break;              /* unsupported numeric sex */
            case 16: liblink_write_u32_le(b + 140, 0x100); break;
            case 17: liblink_write_u32_le(b + 140, UINT32_MAX); break;
            case 18: liblink_write_u32_le(b + 108, UINT32_MAX); break;
            case 19: b[15] = 1; break;              /* v1 requires conversion */
            case 20: b[20] = 0; break;              /* missing leading dictionary */
            case 21: memcpy(b + size, b, 104); size += 104; break;
            case 22: b[158] = 255; break;           /* truncated segment name */
            case 23: b[159] = 0; break;             /* NUL in segment name */
            case 24: b[13] = 10; break;             /* unsupported dictionary LABLEN */
            case 25: b[117] = 10; break;            /* unsupported member LABLEN */
        }
        ASSERT(write_fixture(path, b, size));
        liblink_archive_t *archive = liblink_archive_open(path);
        bool rejected = archive == NULL;
        liblink_archive_close(archive);
        remove(path);
        if (!rejected) printf(" malformed case %d", which);
        ASSERT(rejected); /* No error-bearing partially indexed handle. */
    }
}

TEST(canonical_entry_extent_api) {
    uint8_t b[256];
    char path[96];
    snprintf(path, sizeof(path), "archive-extent-%ld.lib", (long)test_pid());
    /* A named segment can identify an end label, empty storage, or reserved
     * data. These are valid address definitions, not promises of runnable code. */
    const uint32_t entries[] = {4, 0, 8, 16};
    for (size_t which = 0; which < sizeof(entries) / sizeof(entries[0]); ++which) {
        size_t size = canonical_fixture(b);
        liblink_write_u32_le(b + 140, entries[which]);
        if (which > 0) {
            liblink_write_u32_le(b + 104, 60); /* header, name, END */
            liblink_write_u32_le(b + 112, 0); /* no emitted bytes */
            b[163] = 0; size = 164;
            if (which > 1) liblink_write_u32_le(b + 108, 16); /* RESSPC */
        }
        ASSERT(write_fixture(path, b, size));
        liblink_archive_t *archive = liblink_archive_open(path);
        bool valid = archive && !liblink_archive_get_error(archive);
        liblink_omf_file_t *omf = valid ? liblink_archive_extract_for_symbol(archive, "leaf") : NULL;
        bool correct = false;
        if (omf && omf->segment_count == 1) {
            liblink_segment_t *seg = omf->segments[0];
            for (size_t i = 0; i < seg->symbol_count; ++i)
                if (strcmp(seg->symbols[i].name, "leaf") == 0 &&
                    seg->symbols[i].exported && seg->symbols[i].value == entries[which])
                    correct = true;
        }
        if (omf) liblink_omf_file_free(omf);
        liblink_archive_close(archive);
        remove(path);
        ASSERT(valid);
        ASSERT(correct);
    }
}

TEST(canonical_private_api) {
    uint8_t b[256];
    char path[96];
    snprintf(path, sizeof(path), "archive-private-%ld.lib", (long)test_pid());
    size_t size = canonical_fixture(b);
    liblink_write_u16_le(b + 87, 0x100); /* Full 16-bit private field. */
    ASSERT(write_fixture(path, b, size));
    liblink_archive_t *archive = liblink_archive_open(path);
    bool valid = archive && !liblink_archive_get_error(archive);
    bool hidden = valid && !liblink_archive_has_symbol(archive, "leaf");
    liblink_archive_close(archive);
    remove(path);
    ASSERT(valid);
    ASSERT(hidden);
}

/*===========================================================================
 * Main
 *===========================================================================*/

int main(void) {
    printf("liblink Archive Tests\n");
    printf("======================\n\n");

    liblink_init();

    RUN_TEST(search_paths_create);
    RUN_TEST(search_paths_add);
    RUN_TEST(archive_null_handling);
    RUN_TEST(archive_nonexistent_file);
    RUN_TEST(canonical_archive_api);
    RUN_TEST(canonical_malformed_api);
    RUN_TEST(canonical_private_api);
    RUN_TEST(canonical_entry_extent_api);

    liblink_shutdown();

    printf("\n======================\n");
    printf("Results: %d passed, %d failed\n", tests_passed, tests_failed);

    return tests_failed > 0 ? 1 : 0;
}
