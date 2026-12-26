/* ProDOS directory extension rules.
 *
 * The VOLUME directory is fixed-size: ProDOS 8 (MliSrc `xtndir`: "make sure it
 * is a sub directory!!!" else `dirfull`) and the GS/OS ProDOS FST
 * (`extend_subdir`: "is this the root directory?" -> vol_dir_full) both return
 * error $49 rather than extend it.  libdisk's dir_find_free_slot() and
 * create_directory() extended the root anyway, chaining a fifth block onto it
 * -- a volume directory stock ProDOS does not write and cannot be relied on to
 * catalogue.  A full root must refuse the add, allocate nothing, and leave the
 * four-block chain alone.  Subdirectories still grow. */
#include "libdisk.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_fail = 0;

static void check(int ok, const char *what) {
    if (!ok) {
        fprintf(stderr, "test_libdisk(dir_extend): FAIL: %s\n", what);
        g_fail++;
    }
}

static uint32_t u16(const uint8_t *p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8); }

/* Number of blocks in the directory chain starting at key. */
static int chain_len(disk_image_t *d, uint32_t key) {
    uint8_t b[512];
    int n = 0;
    while (key && n < 64) {
        if (libdisk_read_block(d, key, b) < 0) return -1;
        n++;
        key = u16(b + 2);
    }
    return n;
}

struct count_ctx { int n; };
static int count_cb(const libdisk_dirent_t *e, void *c) {
    (void)e;
    ((struct count_ctx *)c)->n++;
    return 0;
}

static int list_count(disk_image_t *d, const char *path) {
    struct count_ctx c = {0};
    if (libdisk_list(d, path, count_cb, &c) < 0) return -1;
    return c.n;
}

int test_dir_extend(void) {
    g_fail = 0;
    char msg[160];
    uint8_t one = 0x42;

    disk_image_t *d = libdisk_create(SIZE_800K, "ROOTFULL");
    if (!d) { check(0, "libdisk_create"); return 1; }
    check(chain_len(d, 2) == 4, "a new volume directory is 4 blocks");

    /* 4 blocks hold 12 + 13 * 3 = 51 entries. */
    int added = 0;
    for (int i = 0; i < 51; i++) {
        char name[16];
        snprintf(name, sizeof(name), "F%02d", i);
        if (libdisk_add_file(d, name, &one, 1, 0x06, 0) == 0) added++;
    }
    snprintf(msg, sizeof(msg), "51 files fill the volume directory (added %d)", added);
    check(added == 51, msg);

    uint32_t free_before = libdisk_get_free_blocks(d);
    int rc = libdisk_add_file(d, "F51", &one, 1, 0x06, 0);
    check(rc < 0, "the 52nd root file is refused: volume directory full (ProDOS $49)");
    check(libdisk_get_free_blocks(d) == free_before,
          "a refused root add allocates nothing");
    snprintf(msg, sizeof(msg), "the volume directory is still 4 blocks (chain=%d)",
             chain_len(d, 2));
    check(chain_len(d, 2) == 4, msg);

    uint8_t two[700];
    memset(two, 0x5A, sizeof(two));
    rc = libdisk_add_forked_file(d, "FORK", two, sizeof(two), two, 10, 0xB3, 0);
    check(rc < 0, "a forked file into a full root is refused");
    check(libdisk_get_free_blocks(d) == free_before,
          "a refused root add-forked allocates nothing");

    rc = libdisk_make_dir(d, "NEWDIR");
    check(rc < 0, "mkdir in a full root is refused");
    check(libdisk_get_free_blocks(d) == free_before, "a refused root mkdir allocates nothing");
    check(chain_len(d, 2) == 4, "the volume directory is still 4 blocks after mkdir");
    snprintf(msg, sizeof(msg), "the root lists 51 entries (lists %d)", list_count(d, ""));
    check(list_count(d, "") == 51, msg);

    /* Deleting one frees a slot, which the next add reuses. */
    check(libdisk_delete_file(d, "F10") == 0, "delete F10");
    check(libdisk_add_file(d, "AGAIN", &one, 1, 0x06, 0) == 0, "a freed root slot is reused");
    check(chain_len(d, 2) == 4, "reuse does not extend the root");
    libdisk_free(d);

    /* Subdirectories still grow: a key block holds 12 entries, so the 13th
     * file chains a second block. */
    d = libdisk_create(SIZE_800K, "SUBGROW");
    if (!d) { check(0, "libdisk_create (sub)"); return 1; }
    check(libdisk_make_dir(d, "SUB") == 0, "mkdir SUB");
    added = 0;
    for (int i = 0; i < 30; i++) {
        char name[24];
        snprintf(name, sizeof(name), "SUB/G%02d", i);
        if (libdisk_add_file(d, name, &one, 1, 0x06, 0) == 0) added++;
    }
    snprintf(msg, sizeof(msg), "30 files fit in a subdirectory (added %d)", added);
    check(added == 30, msg);
    snprintf(msg, sizeof(msg), "SUB lists 30 entries (lists %d)", list_count(d, "SUB"));
    check(list_count(d, "SUB") == 30, msg);

    /* 12 + 13 + 13 entries: SUB is now three blocks.  ProDOS records that in
     * SUB's own entry in the parent -- blocks_used + 1 and EOF + $200 per
     * extension (P8 `xtndir` via dinctbl; the GS/OS FST's update_parent) --
     * and the real GS/OS 6.0.1 disk's two-block SYSTEM directory carries
     * blocks=2, EOF=1024.  libdisk left the entry at 1 block / $200. */
    {
        libdisk_dirent_t st;
        int sc = libdisk_stat(d, "SUB", &st);
        int chain = 0;
        uint8_t hb[512];
        /* find SUB's key block through the root entry */
        if (libdisk_read_block(d, 2, hb) == 0) {
            for (int i = 1; i < 13; i++) {
                const uint8_t *e = hb + 4 + 39 * i;
                if ((e[0] >> 4) == 0x0D && (e[0] & 15) == 3 && memcmp(e + 1, "SUB", 3) == 0)
                    chain = chain_len(d, u16(e + 0x11));
            }
        }
        snprintf(msg, sizeof(msg), "SUB chain is 3 blocks (chain=%d)", chain);
        check(chain == 3, msg);

        /* Subdirectory header +$10 (block +$14): ProDOS 8 writes $75 there
         * (MliSrc create: `cmvpass` copies `pass DC.B $75` to gbuf+4+$10) and
         * the ProDOS 8 Technical Reference requires it; GS/OS writes $76.
         * libdisk wrote $00. */
        for (int i = 1; i < 13; i++) {
            const uint8_t *e = hb + 4 + 39 * i;
            if ((e[0] >> 4) == 0x0D && (e[0] & 15) == 3 && memcmp(e + 1, "SUB", 3) == 0) {
                uint8_t kb[512];
                if (libdisk_read_block(d, u16(e + 0x11), kb) == 0) {
                    snprintf(msg, sizeof(msg),
                             "SUB's header carries the $75 marker at +$14 (has $%02X)", kb[0x14]);
                    check(kb[0x14] == 0x75, msg);
                }
            }
        }
        snprintf(msg, sizeof(msg),
                 "SUB's parent entry says blocks_used=3 EOF=1536 (blocks=%u size=%u)",
                 sc == 0 ? st.blocks : 0, sc == 0 ? st.size : 0);
        check(sc == 0 && st.blocks == 3 && st.size == 3 * 512, msg);
    }
    check(libdisk_make_dir(d, "SUB/DEEP") == 0, "mkdir inside a grown subdirectory");
    libdisk_free(d);

    if (g_fail)
        fprintf(stderr, "test_libdisk(dir_extend): %d assertion(s) failed\n", g_fail);
    else
        printf("test_libdisk(dir_extend): directory extension rules hold\n");
    return g_fail ? 1 : 0;
}
