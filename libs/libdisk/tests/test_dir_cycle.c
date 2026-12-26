/*
 * test_dir_cycle.c — libdisk directory-chain cycle guard (hang / DoS).
 *
 * libdisk_list (and delete_directory_recursive) walk a ProDOS directory by
 * following each block's next-block pointer (+2..+3) until it reaches 0. A
 * crafted / corrupt image whose pointers form a CYCLE made libdisk_list spin
 * forever. Post-fix the walk is bounded (iterations < 1024), so it always
 * returns.
 *
 * The cycle is built by minting a normal 800K volume, saving it as a raw .po
 * (linear blocks, block N at byte N*512), then patching the volume-directory
 * key block (block 2) next-block pointer to point back at itself, and reloading.
 *
 * Regression semantics: pre-fix this test HANGS (the ctest TIMEOUT catches it);
 * post-fix it completes and libdisk_list returns 0.
 */
#include "libdisk.h"
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>

#define TMP_PATH "test_dir_cycle_tmp.po"

static int seen = 0;
static int count_cb(const libdisk_dirent_t *ent, void *ctx) {
    (void)ent; (void)ctx;
    seen++;
    return 0;
}

static int fail(const char *msg) {
    fprintf(stderr, "test_dir_cycle FAIL: %s\n", msg);
    remove(TMP_PATH);
    return 1;
}

int main(void) {
    disk_image_t *disk = libdisk_create(SIZE_800K, "CYCLEVOL");
    if (!disk) return fail("libdisk_create failed");

    uint8_t data[4] = { 1, 2, 3, 4 };
    if (libdisk_add_file(disk, "HELLO", data, sizeof(data), 0x06, 0) != 0) {
        libdisk_free(disk);
        return fail("add_file HELLO");
    }
    if (libdisk_save(disk, TMP_PATH, DISK_FMT_PO) < 0) {
        libdisk_free(disk);
        return fail("libdisk_save");
    }
    libdisk_free(disk);

    /* Patch block 2 (volume-dir key) next-block pointer (+2..+3) -> 2 (self). */
    FILE *f = fopen(TMP_PATH, "r+b");
    if (!f) return fail("reopen for patch");
    if (fseek(f, 2L * 512L + 2L, SEEK_SET) != 0) { fclose(f); return fail("fseek"); }
    uint8_t selfptr[2] = { 2, 0 };
    if (fwrite(selfptr, 1, 2, f) != 2) { fclose(f); return fail("fwrite patch"); }
    fclose(f);

    disk = libdisk_load(TMP_PATH);
    if (!disk) return fail("libdisk_load patched image");

    /* Would loop forever pre-fix; the iteration guard makes it return. */
    int rc = libdisk_list(disk, "", count_cb, NULL);
    libdisk_free(disk);
    remove(TMP_PATH);

    if (rc != 0) {
        fprintf(stderr, "libdisk_list rc=%d\n", rc);
        return fail("libdisk_list did not return 0");
    }

    printf("test_dir_cycle PASS: bounded walk over cyclic chain (cb hits=%d)\n", seen);
    return 0;
}
