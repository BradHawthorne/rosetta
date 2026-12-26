/*
 * test_subdir_parent.c — libdisk ProDOS subdirectory-header parent linkage.
 *
 * Pre-fix: create_directory() minted the subdir KEY block via init_subdir_block
 * but NEVER wrote the subdir-header parent linkage (+39..40 parent_pointer,
 * +41 parent_entry_number, +42 parent_entry_length) -> every minted directory
 * was spec-non-conformant ProDOS (a real IIgs / CiderPress relies on these to
 * walk back up the tree).  Post-fix: the linkage is stamped from the actual
 * parent slot once it is known.
 *
 * This test mints BOTH a root-level directory and a NESTED directory, then for
 * each independently derives the ground-truth parent block + entry number by
 * scanning the parent directory itself, and asserts the subdir header carries
 * exactly those values (plus +42 == 0x27, the entry length).  Pre-fix these
 * bytes are all zero, so every assertion fails.
 */
#include "libdisk.h"
#include <stdio.h>
#include <stdint.h>
#include <string.h>

#define DIR_ENTRY_LEN 39

static int fail(const char *msg) {
    fprintf(stderr, "test_subdir_parent FAIL: %s\n", msg);
    return 1;
}

/* Scan the directory whose key block is dir_key for an entry named `name`.
 * On success returns 0 and fills the block that holds the entry, the 1-based
 * ProDOS entry number within that block, and the entry's key-block pointer.
 * Independent of libdisk internals so a wrong library value is caught. */
static int find_dir_entry(disk_image_t *disk, uint32_t dir_key, const char *name,
                          uint32_t *out_entry_block, int *out_entry_num,
                          uint16_t *out_key_block) {
    uint32_t current = dir_key;
    int iter = 0;
    while (current != 0 && iter++ < 1024) {
        uint8_t buf[512];
        if (libdisk_read_block(disk, current, buf) < 0) return -1;
        /* The key block's first slot (offset 4) is the dir header, so file
         * entries there start at offset 43; other blocks start at offset 4. */
        int start = (current == dir_key) ? 43 : 4;
        for (int off = start; off + DIR_ENTRY_LEN <= 512; off += DIR_ENTRY_LEN) {
            uint8_t sto = buf[off] >> 4;
            int nlen = buf[off] & 0x0F;
            if (sto == 0 || nlen == 0 || nlen > 15) continue;
            char nm[16];
            memcpy(nm, buf + off + 1, (size_t)nlen);
            nm[nlen] = '\0';
            if (strcmp(nm, name) == 0) {
                *out_entry_block = current;
                *out_entry_num = (off - 4) / DIR_ENTRY_LEN + 1;
                *out_key_block = (uint16_t)(buf[off + 0x11] | (buf[off + 0x12] << 8));
                return 0;
            }
        }
        current = (uint32_t)(buf[2] | (buf[3] << 8));
    }
    return -1;
}

/* Read the subdir at key block `sub_key` and assert its header parent linkage
 * matches the expected parent block + 1-based entry number. */
static int check_subdir_header(disk_image_t *disk, uint16_t sub_key,
                               uint32_t expect_parent_block, int expect_entry_num,
                               const char *tag) {
    uint8_t hdr[512];
    if (libdisk_read_block(disk, sub_key, hdr) < 0) return fail("read subdir header block");

    uint16_t parent_ptr = (uint16_t)(hdr[39] | (hdr[40] << 8));
    if (parent_ptr == 0) {
        fprintf(stderr, "[%s] ", tag);
        return fail("parent_pointer (+39..40) is zero -- linkage not written");
    }
    if (parent_ptr != (uint16_t)expect_parent_block) {
        fprintf(stderr, "[%s] parent_pointer=%u expected=%u\n",
                tag, parent_ptr, expect_parent_block);
        return fail("parent_pointer mismatch");
    }
    if (hdr[41] != (uint8_t)expect_entry_num) {
        fprintf(stderr, "[%s] parent_entry_number=%u expected=%d\n",
                tag, hdr[41], expect_entry_num);
        return fail("parent_entry_number mismatch");
    }
    if (hdr[42] != 0x27) {
        fprintf(stderr, "[%s] parent_entry_length=$%02X expected=$27\n", tag, hdr[42]);
        return fail("parent_entry_length (+42) not 0x27");
    }
    return 0;
}

int main(void) {
    disk_image_t *disk = libdisk_create(SIZE_800K, "PARENTVOL");
    if (!disk) return fail("libdisk_create failed");

    if (libdisk_make_dir(disk, "PARENT") < 0) { libdisk_free(disk); return fail("mkdir PARENT"); }
    if (libdisk_make_dir(disk, "PARENT/CHILD") < 0) { libdisk_free(disk); return fail("mkdir PARENT/CHILD"); }

    /* Root-level directory: its entry lives in the volume dir (key block 2). */
    uint32_t parent_entry_block = 0;
    int parent_entry_num = 0;
    uint16_t parent_key = 0;
    if (find_dir_entry(disk, 2, "PARENT", &parent_entry_block, &parent_entry_num, &parent_key) < 0) {
        libdisk_free(disk);
        return fail("could not locate PARENT in volume dir");
    }
    if (parent_key == 0) { libdisk_free(disk); return fail("PARENT key block is zero"); }
    if (check_subdir_header(disk, parent_key, parent_entry_block, parent_entry_num, "PARENT") != 0) {
        libdisk_free(disk);
        return 1;
    }

    /* Nested directory: its entry lives inside PARENT's directory. */
    uint32_t child_entry_block = 0;
    int child_entry_num = 0;
    uint16_t child_key = 0;
    if (find_dir_entry(disk, parent_key, "CHILD", &child_entry_block, &child_entry_num, &child_key) < 0) {
        libdisk_free(disk);
        return fail("could not locate CHILD in PARENT");
    }
    if (child_key == 0) { libdisk_free(disk); return fail("CHILD key block is zero"); }
    if (check_subdir_header(disk, child_key, child_entry_block, child_entry_num, "CHILD") != 0) {
        libdisk_free(disk);
        return 1;
    }

    libdisk_free(disk);
    printf("test_subdir_parent PASS: PARENT@blk%u#%d CHILD@blk%u#%d\n",
           parent_entry_block, parent_entry_num, child_entry_block, child_entry_num);
    return 0;
}
