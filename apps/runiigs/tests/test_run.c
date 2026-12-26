/*
 * test_run.c - Unit tests for runiigs
 * Part of the Rosetta toolchain test suite
 *
 * Tests file operations and basic functionality without
 * including main.c directly (avoids libdisk init conflicts).
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <stdint.h>

#ifdef _WIN32
#include <windows.h>
#else
#include <sys/stat.h>
#include <unistd.h>
#endif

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

/* Re-implement the utility functions we want to test
 * (matching runiigs/src/main.c implementations) */

static bool test_file_exists(const char *path) {
    if (!path || !*path) return false;
#ifdef _WIN32
    DWORD attrs = GetFileAttributesA(path);
    return (attrs != INVALID_FILE_ATTRIBUTES) && !(attrs & FILE_ATTRIBUTE_DIRECTORY);
#else
    struct stat st;
    return (stat(path, &st) == 0) && S_ISREG(st.st_mode);
#endif
}

static bool test_dir_exists(const char *path) {
    if (!path || !*path) return false;
#ifdef _WIN32
    DWORD attrs = GetFileAttributesA(path);
    return (attrs != INVALID_FILE_ATTRIBUTES) && (attrs & FILE_ATTRIBUTE_DIRECTORY);
#else
    struct stat st;
    return (stat(path, &st) == 0) && S_ISDIR(st.st_mode);
#endif
}

static bool test_copy_file(const char *src, const char *dst) {
    FILE *in = fopen(src, "rb");
    if (!in) return false;
    FILE *out = fopen(dst, "wb");
    if (!out) {
        fclose(in);
        return false;
    }
    char buf[8192];
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), in)) > 0) {
        if (fwrite(buf, 1, n, out) != n) {
            fclose(in);
            fclose(out);
            return false;
        }
    }
    fclose(in);
    fclose(out);
    return true;
}

/*=== file_exists Tests ===*/

TEST(file_exists_real) {
    const char *path = "test_run_tmp.txt";
    FILE *f = fopen(path, "w");
    ASSERT(f != NULL);
    fputs("test", f);
    fclose(f);
    ASSERT(test_file_exists(path));
    remove(path);
}

TEST(file_exists_missing) {
    ASSERT(!test_file_exists("nonexistent_file_xyz_67890.txt"));
}

TEST(file_exists_null) {
    ASSERT(!test_file_exists(NULL));
    ASSERT(!test_file_exists(""));
}

/*=== dir_exists Tests ===*/

TEST(dir_exists_current) {
    ASSERT(test_dir_exists("."));
}

TEST(dir_exists_missing) {
    ASSERT(!test_dir_exists("nonexistent_dir_xyz_67890"));
}

TEST(dir_exists_null) {
    ASSERT(!test_dir_exists(NULL));
    ASSERT(!test_dir_exists(""));
}

/*=== copy_file Tests ===*/

TEST(copy_file_success) {
    const char *src = "test_run_copy_src.tmp";
    const char *dst = "test_run_copy_dst.tmp";
    FILE *f = fopen(src, "wb");
    ASSERT(f != NULL);
    uint8_t data[] = { 0x01, 0x02, 0x03, 0x04, 0x05 };
    fwrite(data, 1, sizeof(data), f);
    fclose(f);

    ASSERT(test_copy_file(src, dst));

    f = fopen(dst, "rb");
    ASSERT(f != NULL);
    uint8_t buf[16];
    size_t n = fread(buf, 1, sizeof(buf), f);
    fclose(f);
    ASSERT(n == sizeof(data));
    ASSERT(memcmp(buf, data, sizeof(data)) == 0);

    remove(src);
    remove(dst);
}

TEST(copy_file_missing_src) {
    ASSERT(!test_copy_file("nonexistent_source_xyz.tmp", "dst.tmp"));
}

/*=== File Type Detection Tests ===*/
/* These test the extension-to-ProDOS-type mapping logic from runiigs */

static uint8_t detect_filetype(const char *ext, uint16_t *aux) {
    *aux = 0x0000;
    if (!ext) return 0x06;
    if (strcmp(ext, ".sys16") == 0 || strcmp(ext, ".s16") == 0) {
        return 0xB3; /* S16 */
    } else if (strcmp(ext, ".sys") == 0) {
        *aux = 0x2000;
        return 0xFF; /* SYS */
    }
    return 0x06; /* BIN */
}

TEST(filetype_default) {
    uint16_t aux;
    ASSERT(detect_filetype(".omf", &aux) == 0x06);
    ASSERT(aux == 0x0000);
}

TEST(filetype_s16) {
    uint16_t aux;
    ASSERT(detect_filetype(".s16", &aux) == 0xB3);
    ASSERT(detect_filetype(".sys16", &aux) == 0xB3);
}

TEST(filetype_sys) {
    uint16_t aux;
    ASSERT(detect_filetype(".sys", &aux) == 0xFF);
    ASSERT(aux == 0x2000);
}

TEST(filetype_null) {
    uint16_t aux;
    ASSERT(detect_filetype(NULL, &aux) == 0x06);
}

int main(void) {
    printf("runiigs tests\n");

    RUN_TEST(file_exists_real);
    RUN_TEST(file_exists_missing);
    RUN_TEST(file_exists_null);
    RUN_TEST(dir_exists_current);
    RUN_TEST(dir_exists_missing);
    RUN_TEST(dir_exists_null);
    RUN_TEST(copy_file_success);
    RUN_TEST(copy_file_missing_src);
    RUN_TEST(filetype_default);
    RUN_TEST(filetype_s16);
    RUN_TEST(filetype_sys);
    RUN_TEST(filetype_null);

    printf("\nResults: %d passed, %d failed\n", tests_passed, tests_failed);
    return tests_failed > 0 ? 1 : 0;
}
