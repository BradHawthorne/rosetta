/*
 * test_add_file_size.c — libdisk ProDOS single-fork size limit.
 *
 * ProDOS stores a file's EOF in a 3-byte field (directory entry +0x15..0x17),
 * so the largest representable size is 0xFFFFFF (16 MB - 1). Pre-fix,
 * libdisk_add_file wrote only the low 3 bytes of `size` and SILENTLY truncated
 * anything larger, so a >16 MB file read back with a wrong (much smaller) EOF
 * and lost data. Post-fix the oversized add is rejected up front (-1) while the
 * exact 0xFFFFFF boundary is still accepted.
 *
 * Uses a 32 MB volume (65535 blocks) so the oversized file would otherwise FIT
 * by free-block count -- isolating the size check from a spurious out-of-space
 * rejection.
 */
#include "libdisk.h"
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>

static int fail(const char *msg) {
    fprintf(stderr, "test_add_file_size FAIL: %s\n", msg);
    return 1;
}

int main(void) {
    disk_image_t *disk = libdisk_create(SIZE_32MB, "BIGVOL");
    if (!disk) return fail("libdisk_create(SIZE_32MB) failed");

    /* One byte past the 3-byte EOF maximum. */
    size_t over = 0x1000000; /* 16 MB */
    uint8_t *buf = calloc(over, 1);
    if (!buf) { libdisk_free(disk); return fail("calloc 16MB failed"); }

    /* The 32 MB volume has ample free blocks, so pre-fix this would be ADDED
     * (with a truncated EOF) rather than refused for space. */
    if (libdisk_add_file(disk, "TOOBIG", buf, over, 0x06, 0) != -1) {
        free(buf);
        libdisk_free(disk);
        return fail("size > 0xFFFFFF must be rejected (-1)");
    }

    /* The exact boundary (0xFFFFFF) must still succeed and round-trip its EOF. */
    size_t maxsz = 0xFFFFFF;
    if (libdisk_add_file(disk, "MAXFILE", buf, maxsz, 0x06, 0) != 0) {
        free(buf);
        libdisk_free(disk);
        return fail("size == 0xFFFFFF should be accepted");
    }

    libdisk_dirent_t st;
    if (libdisk_stat(disk, "MAXFILE", &st) != 0) {
        free(buf);
        libdisk_free(disk);
        return fail("stat MAXFILE failed");
    }
    if (st.size != maxsz) {
        fprintf(stderr, "MAXFILE EOF=%u expected=%u\n", st.size, (unsigned)maxsz);
        free(buf);
        libdisk_free(disk);
        return fail("boundary file EOF did not round-trip");
    }

    free(buf);
    libdisk_free(disk);
    printf("test_add_file_size PASS: >16MB rejected; 0xFFFFFF boundary round-trips\n");
    return 0;
}
