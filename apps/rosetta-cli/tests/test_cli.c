/*
 * test_cli.c - Unit tests for rosetta-cli
 * Part of the Rosetta toolchain test suite
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>

/* Redirect main so we can include the source directly */
#define main cli_main
#include "../src/main.c"
#undef main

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

/*=== trim_whitespace Tests ===*/

TEST(trim_spaces) {
    char s[] = "  hello  ";
    trim_whitespace(s);
    ASSERT(strcmp(s, "hello") == 0);
}

TEST(trim_tabs) {
    char s[] = "\thello\t";
    trim_whitespace(s);
    ASSERT(strcmp(s, "hello") == 0);
}

TEST(trim_crlf) {
    char s[] = "hello\r\n";
    trim_whitespace(s);
    ASSERT(strcmp(s, "hello") == 0);
}

TEST(trim_empty) {
    char s[] = "   ";
    trim_whitespace(s);
    ASSERT(s[0] == '\0');
}

TEST(trim_null) {
    /* Should not crash */
    trim_whitespace(NULL);
}

TEST(trim_no_whitespace) {
    char s[] = "hello";
    trim_whitespace(s);
    ASSERT(strcmp(s, "hello") == 0);
}

/*=== read_config_value Tests ===*/

static const char *create_temp_config(const char *content) {
    static char path[256];
    snprintf(path, sizeof(path), "test_config_tmp.toml");
    FILE *f = fopen(path, "w");
    if (!f) return NULL;
    fputs(content, f);
    fclose(f);
    return path;
}

TEST(config_simple_key) {
    const char *path = create_temp_config("key = value\n");
    ASSERT(path != NULL);
    char out[256] = {0};
    ASSERT(read_config_value(path, "key", out, sizeof(out)));
    ASSERT(strcmp(out, "value") == 0);
    remove(path);
}

TEST(config_section_key) {
    const char *path = create_temp_config(
        "[toolchain]\n"
        "asmiigs = /usr/bin/asmiigs\n"
    );
    ASSERT(path != NULL);
    char out[256] = {0};
    ASSERT(read_config_value(path, "toolchain.asmiigs", out, sizeof(out)));
    ASSERT(strcmp(out, "/usr/bin/asmiigs") == 0);
    remove(path);
}

TEST(config_quoted_value) {
    const char *path = create_temp_config(
        "[toolchain]\n"
        "bin_dir = \"C:\\Program Files\\Rosetta\"\n"
    );
    ASSERT(path != NULL);
    char out[256] = {0};
    ASSERT(read_config_value(path, "toolchain.bin_dir", out, sizeof(out)));
    ASSERT(strcmp(out, "C:\\Program Files\\Rosetta") == 0);
    remove(path);
}

TEST(config_comment_skip) {
    const char *path = create_temp_config(
        "# this is a comment\n"
        "; so is this\n"
        "key = value\n"
    );
    ASSERT(path != NULL);
    char out[256] = {0};
    ASSERT(read_config_value(path, "key", out, sizeof(out)));
    ASSERT(strcmp(out, "value") == 0);
    remove(path);
}

TEST(config_key_not_found) {
    const char *path = create_temp_config("key = value\n");
    ASSERT(path != NULL);
    char out[256] = {0};
    ASSERT(!read_config_value(path, "nonexistent", out, sizeof(out)));
    remove(path);
}

TEST(config_missing_file) {
    char out[256] = {0};
    ASSERT(!read_config_value("nonexistent_file.toml", "key", out, sizeof(out)));
}

TEST(config_null_params) {
    char out[256];
    ASSERT(!read_config_value(NULL, "key", out, sizeof(out)));
    ASSERT(!read_config_value("file", NULL, out, sizeof(out)));
    ASSERT(!read_config_value("file", "key", NULL, 0));
    ASSERT(!read_config_value("file", "key", out, 0));
}

TEST(config_multiple_sections) {
    const char *path = create_temp_config(
        "[section1]\n"
        "key = val1\n"
        "[section2]\n"
        "key = val2\n"
    );
    ASSERT(path != NULL);
    char out[256] = {0};
    ASSERT(read_config_value(path, "section1.key", out, sizeof(out)));
    ASSERT(strcmp(out, "val1") == 0);
    ASSERT(read_config_value(path, "section2.key", out, sizeof(out)));
    ASSERT(strcmp(out, "val2") == 0);
    remove(path);
}

/*=== write_cache_value + readback Tests ===*/

TEST(write_and_read_cache) {
    const char *path = "test_cache_tmp.cache";
    remove(path); /* Clean slate */
    write_cache_value(path, "toolchain.asmiigs", "/bin/asmiigs");
    char out[256] = {0};
    ASSERT(read_config_value(path, "toolchain.asmiigs", out, sizeof(out)));
    ASSERT(strcmp(out, "/bin/asmiigs") == 0);
    remove(path);
}

/*=== dir_exists / file_exists Tests ===*/

TEST(dir_exists_current) {
    ASSERT(dir_exists("."));
}

TEST(dir_exists_missing) {
    ASSERT(!dir_exists("nonexistent_directory_xyz_12345"));
}

TEST(dir_exists_null) {
    ASSERT(!dir_exists(NULL));
    ASSERT(!dir_exists(""));
}

TEST(file_exists_null) {
    ASSERT(!file_exists(NULL));
    ASSERT(!file_exists(""));
}

int main(void) {
    printf("rosetta-cli tests\n");

    RUN_TEST(trim_spaces);
    RUN_TEST(trim_tabs);
    RUN_TEST(trim_crlf);
    RUN_TEST(trim_empty);
    RUN_TEST(trim_null);
    RUN_TEST(trim_no_whitespace);
    RUN_TEST(config_simple_key);
    RUN_TEST(config_section_key);
    RUN_TEST(config_quoted_value);
    RUN_TEST(config_comment_skip);
    RUN_TEST(config_key_not_found);
    RUN_TEST(config_missing_file);
    RUN_TEST(config_null_params);
    RUN_TEST(config_multiple_sections);
    RUN_TEST(write_and_read_cache);
    RUN_TEST(dir_exists_current);
    RUN_TEST(dir_exists_missing);
    RUN_TEST(dir_exists_null);
    RUN_TEST(file_exists_null);

    printf("\nResults: %d passed, %d failed\n", tests_passed, tests_failed);
    return tests_failed > 0 ? 1 : 0;
}
