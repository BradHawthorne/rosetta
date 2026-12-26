/*
 * test_dir_robustness.c — libdisk ProDOS directory-entry correctness &
 * path-resolution robustness.
 *
 * Covers two audit findings:
 *
 *  (A) create_directory left a freshly minted subdirectory's directory-entry
 *      EOF (entry +0x15..0x17) at 0 instead of 0x200 (one directory block).
 *      Real ProDOS reports a subdirectory's EOF as 0x200. Post-fix the entry
 *      carries 0x200, which libdisk_stat surfaces as size == 512.
 *
 *  (B) resolve_directory() silently TRUNCATED an over-long (>15 char) path
 *      component to 15 chars instead of rejecting it (unlike resolve_dir_path,
 *      which returns false). That let a 16-char component alias an existing
 *      15-char directory and resolve into it. Post-fix an over-long component
 *      makes resolution fail, so the operation is rejected (-1).
 */
#include "libdisk.h"
#include <stdio.h>
#include <stdint.h>
#include <string.h>

static int fail(const char *msg) {
    fprintf(stderr, "test_dir_robustness FAIL: %s\n", msg);
    return 1;
}

int main(void) {
    disk_image_t *disk = libdisk_create(SIZE_800K, "ROBUSTVOL");
    if (!disk) return fail("libdisk_create failed");

    /* --- (A) subdirectory EOF == 0x200 ------------------------------------ */
    if (libdisk_make_dir(disk, "SUBDIR") < 0) { libdisk_free(disk); return fail("mkdir SUBDIR"); }

    libdisk_dirent_t st;
    if (libdisk_stat(disk, "SUBDIR", &st) < 0) { libdisk_free(disk); return fail("stat SUBDIR"); }
    if (!st.is_dir) { libdisk_free(disk); return fail("SUBDIR not reported as directory"); }
    if (st.size != 0x200) {
        fprintf(stderr, "SUBDIR EOF=%u expected=512\n", st.size);
        libdisk_free(disk);
        return fail("subdirectory EOF not 0x200");
    }

    /* --- (B) over-long intermediate path component is rejected ------------- */
    /* A real 15-char directory: */
    if (libdisk_make_dir(disk, "ABCDEFGHIJKLMNO") < 0) { libdisk_free(disk); return fail("mkdir 15-char dir"); }

    uint8_t data[4] = { 0xDE, 0xAD, 0xBE, 0xEF };

    /* Sanity: the legal 15-char path still resolves and accepts a file. */
    if (libdisk_add_file(disk, "ABCDEFGHIJKLMNO/GOOD", data, sizeof(data), 0x06, 0) != 0) {
        libdisk_free(disk);
        return fail("add_file into legal 15-char dir should succeed");
    }

    /* A 16-char component truncates to the existing 15-char dir pre-fix and is
     * wrongly accepted; post-fix resolution rejects it. */
    if (libdisk_add_file(disk, "ABCDEFGHIJKLMNOP/BAD", data, sizeof(data), 0x06, 0) != -1) {
        libdisk_free(disk);
        return fail("over-long path component must be rejected (-1)");
    }

    /* And the phantom file must NOT have been created inside the aliased dir. */
    if (libdisk_stat(disk, "ABCDEFGHIJKLMNO/BAD", &st) == 0) {
        libdisk_free(disk);
        return fail("truncated-alias write leaked a file into the 15-char dir");
    }

    libdisk_free(disk);
    printf("test_dir_robustness PASS: subdir EOF=0x200; over-long component rejected\n");
    return 0;
}
