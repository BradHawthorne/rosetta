#include "libdisk.h"
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <stdbool.h>
#include <stdlib.h>

static int fail(const char *msg) {
    fprintf(stderr, "test_libdisk: %s\n", msg);
    return 1;
}

struct list_check_ctx {
    int count;
    bool saw_hello;
    bool saw_dir;
    bool saw_file;
};

static int list_check_cb(const libdisk_dirent_t *ent, void *ctx) {
    struct list_check_ctx *lc = (struct list_check_ctx *)ctx;
    if (!ent || !lc) return 1;
    lc->count++;
    if (strcmp(ent->name, "HELLO") == 0) lc->saw_hello = true;
    if (strcmp(ent->name, "DIR") == 0 && ent->is_dir) lc->saw_dir = true;
    if (strcmp(ent->name, "FILE") == 0) lc->saw_file = true;
    return 0;
}

/* tests/test_sparse_forks.c: sparse index pointers and zero key pointers
 * against an independent walker (ledger row for the boot-block-as-hole read). */
int test_sparse_forks(void);
/* tests/test_dir_extend.c: the volume directory is fixed-size (ProDOS $49);
 * subdirectories grow. */
int test_dir_extend(void);

static int run_existing(void);

int main(void) {
    int rc = run_existing();
    if (test_sparse_forks() != 0) rc = 1;
    if (test_dir_extend() != 0) rc = 1;
    return rc;
}

static int run_existing(void) {
    disk_image_t *disk = libdisk_create(SIZE_140K, "TEST");
    if (!disk) return fail("libdisk_create failed");

    uint8_t data = 0x00;
    bool saw_failure = false;

    for (int i = 0; i < 2000; i++) {
        char name[16];
        snprintf(name, sizeof(name), "F%02d", i);

        uint32_t free_before = libdisk_get_free_blocks(disk);
        int res = libdisk_add_file(disk, name, &data, 1, 0x06, 0x0000);
        if (res < 0) {
            uint32_t free_after = libdisk_get_free_blocks(disk);
            if (free_before != free_after) {
                libdisk_free(disk);
                return fail("free block count changed on failed add");
            }
            saw_failure = true;
            break;
        }
    }

    libdisk_free(disk);
    if (!saw_failure) return fail("did not hit disk-full condition");

    disk = libdisk_create(SIZE_800K, "TEST2");
    if (!disk) return fail("libdisk_create failed for 800k");

    uint32_t free_before = libdisk_get_free_blocks(disk);
    size_t big_size = 200 * 1024;
    uint8_t *big = calloc(big_size, 1);
    if (!big) {
        libdisk_free(disk);
        return fail("alloc big");
    }
    if (libdisk_add_file(disk, "BIGFILE", big, big_size, 0x06, 0x0000) < 0) {
        free(big);
        libdisk_free(disk);
        return fail("add big file");
    }
    free(big);

    if (libdisk_rename_file(disk, "BIGFILE", "BIGREN") < 0) {
        libdisk_free(disk);
        return fail("rename big file");
    }

    if (libdisk_delete_file(disk, "BIGREN") < 0) {
        libdisk_free(disk);
        return fail("delete big file");
    }

    uint32_t free_after = libdisk_get_free_blocks(disk);
    libdisk_free(disk);
    if (free_after != free_before) return fail("free blocks mismatch after delete");

    disk = libdisk_create(SIZE_800K, "TEST3");
    if (!disk) return fail("libdisk_create failed for mkdir");

    uint32_t base_free = libdisk_get_free_blocks(disk);
    if (libdisk_make_dir(disk, "DIR/SUB") < 0) {
        libdisk_free(disk);
        return fail("mkdir failed");
    }

    uint8_t data2[4] = {1,2,3,4};
    if (libdisk_add_file(disk, "DIR/SUB/FILE", data2, sizeof(data2), 0x06, 0x0000) < 0) {
        libdisk_free(disk);
        return fail("add file in dir failed");
    }

    if (libdisk_delete_path(disk, "DIR", true) < 0) {
        libdisk_free(disk);
        return fail("recursive delete failed");
    }

    uint32_t base_after = libdisk_get_free_blocks(disk);
    libdisk_free(disk);
    if (base_after != base_free) return fail("free blocks mismatch after recursive delete");

    disk = libdisk_create(SIZE_140K, "LIST");
    if (!disk) return fail("libdisk_create failed for list/read");
    if (!libdisk_is_prodos(disk)) {
        libdisk_free(disk);
        return fail("new disk not prodos");
    }

    uint8_t hello[] = {0x10, 0x20, 0x30};
    if (libdisk_add_file(disk, "HELLO", hello, sizeof(hello), 0x06, 0x0000) < 0) {
        libdisk_free(disk);
        return fail("add hello failed");
    }
    if (libdisk_make_dir(disk, "DIR") < 0) {
        libdisk_free(disk);
        return fail("mkdir for list failed");
    }
    uint8_t file_data[] = {0xAA, 0xBB, 0xCC, 0xDD};
    if (libdisk_add_file(disk, "DIR/FILE", file_data, sizeof(file_data), 0x06, 0x0000) < 0) {
        libdisk_free(disk);
        return fail("add file in dir for list failed");
    }

    struct list_check_ctx lc = {0};
    if (libdisk_list(disk, NULL, list_check_cb, &lc) < 0) {
        libdisk_free(disk);
        return fail("list root failed");
    }
    if (!lc.saw_hello || !lc.saw_dir) {
        libdisk_free(disk);
        return fail("list root missing entries");
    }

    struct list_check_ctx lc2 = {0};
    if (libdisk_list(disk, "DIR", list_check_cb, &lc2) < 0) {
        libdisk_free(disk);
        return fail("list dir failed");
    }
    if (!lc2.saw_file) {
        libdisk_free(disk);
        return fail("list dir missing file");
    }

    uint8_t *out = NULL;
    size_t out_size = 0;
    uint8_t out_type = 0;
    uint16_t out_aux = 0;
    if (libdisk_read_file(disk, "HELLO", &out, &out_size, &out_type, &out_aux) < 0) {
        libdisk_free(disk);
        return fail("read hello failed");
    }
    if (out_size != sizeof(hello) || memcmp(out, hello, sizeof(hello)) != 0) {
        free(out);
        libdisk_free(disk);
        return fail("read hello mismatch");
    }
    free(out);

    out = NULL;
    out_size = 0;
    if (libdisk_read_file(disk, "DIR/FILE", &out, &out_size, NULL, NULL) < 0) {
        libdisk_free(disk);
        return fail("read dir/file failed");
    }
    if (out_size != sizeof(file_data) || memcmp(out, file_data, sizeof(file_data)) != 0) {
        free(out);
        libdisk_free(disk);
        return fail("read dir/file mismatch");
    }
    free(out);

    libdisk_dirent_t ent;
    if (libdisk_stat(disk, "HELLO", &ent) < 0) {
        libdisk_free(disk);
        return fail("stat hello failed");
    }
    if (strcmp(ent.name, "HELLO") != 0 || ent.size != sizeof(hello) || ent.is_dir) {
        libdisk_free(disk);
        return fail("stat hello mismatch");
    }
    if (libdisk_stat(disk, "DIR", &ent) < 0) {
        libdisk_free(disk);
        return fail("stat dir failed");
    }
    if (!ent.is_dir) {
        libdisk_free(disk);
        return fail("stat dir not directory");
    }
    libdisk_free(disk);

    /* Forked file ($5 extended) round-trip: mint a file with both a data fork
     * and a resource fork, then confirm libdisk_read_file returns the DATA fork
     * (not the resource fork) and libdisk_stat reports the extended storage type.
     * Exercises libdisk_add_forked_file (write) + the storage==0x05 read path. */
    disk = libdisk_create(SIZE_800K, "FORK");
    if (!disk) return fail("libdisk_create failed for forked");

    size_t df_size = 1500;  /* > 512 => sapling data fork */
    size_t rf_size = 40;    /* small  => seedling resource fork, DISTINCT bytes */
    uint8_t *df = malloc(df_size);
    uint8_t *rf = malloc(rf_size);
    if (!df || !rf) {
        free(df); free(rf);
        libdisk_free(disk);
        return fail("alloc forks");
    }
    for (size_t i = 0; i < df_size; i++) df[i] = (uint8_t)(i * 7 + 1);
    for (size_t i = 0; i < rf_size; i++) rf[i] = (uint8_t)(0xF0 - i);

    if (libdisk_add_forked_file(disk, "FORKED", df, df_size, rf, rf_size, 0x50, 0x5445) < 0) {
        free(df); free(rf);
        libdisk_free(disk);
        return fail("add forked file failed");
    }

    libdisk_dirent_t fent;
    if (libdisk_stat(disk, "FORKED", &fent) < 0) {
        free(df); free(rf);
        libdisk_free(disk);
        return fail("stat forked failed");
    }
    if (fent.storage_type != 0x05) {
        free(df); free(rf);
        libdisk_free(disk);
        return fail("forked storage type not 0x05");
    }

    uint8_t *fout = NULL;
    size_t fout_size = 0;
    uint8_t fout_type = 0;
    uint16_t fout_aux = 0;
    if (libdisk_read_file(disk, "FORKED", &fout, &fout_size, &fout_type, &fout_aux) < 0) {
        free(df); free(rf);
        libdisk_free(disk);
        return fail("read forked failed");
    }
    if (fout_size != df_size || memcmp(fout, df, df_size) != 0) {
        free(fout); free(df); free(rf);
        libdisk_free(disk);
        return fail("forked read != data fork");
    }
    if (fout_type != 0x50 || fout_aux != 0x5445) {
        free(fout); free(df); free(rf);
        libdisk_free(disk);
        return fail("forked type/aux mismatch");
    }
    free(fout);

    /* Resource fork read-back: libdisk_read_fork(RSRC) must return the resource
     * fork bytes (the data and resource forks are distinct, proving the $100
     * mini-entry is parsed, not the $000 one). */
    uint8_t *rout = NULL;
    size_t rout_size = 0;
    if (libdisk_read_fork(disk, "FORKED", LIBDISK_FORK_RSRC, &rout, &rout_size, NULL, NULL) < 0) {
        free(df); free(rf);
        libdisk_free(disk);
        return fail("read forked resource fork failed");
    }
    if (rout_size != rf_size || memcmp(rout, rf, rf_size) != 0) {
        free(rout); free(df); free(rf);
        libdisk_free(disk);
        return fail("forked resource fork mismatch");
    }
    free(rout);
    free(df); free(rf);

    /* Second forked file: small DATA fork (seedling) + a SAPLING resource fork
     * (>512 bytes => multi-block, exercises the $100 mini-entry sapling index).
     * A common resource-app deploy shape is exactly this: a tiny/empty data fork and a
     * larger resource fork. Both forks must round-trip byte-exact. */
    {
        size_t df2_size = 40;    /* seedling data fork           */
        size_t rf2_size = 600;   /* > 512 => SAPLING resource fork */
        uint8_t *df2 = malloc(df2_size);
        uint8_t *rf2 = malloc(rf2_size);
        if (!df2 || !rf2) {
            free(df2); free(rf2);
            libdisk_free(disk);
            return fail("alloc forks2");
        }
        for (size_t i = 0; i < df2_size; i++) df2[i] = (uint8_t)(0x5A ^ (i * 3));
        for (size_t i = 0; i < rf2_size; i++) rf2[i] = (uint8_t)(i * 11 + 0x21);

        if (libdisk_add_forked_file(disk, "SAPRFORK", df2, df2_size, rf2, rf2_size, 0x50, 0x5445) < 0) {
            free(df2); free(rf2);
            libdisk_free(disk);
            return fail("add forked file (sapling rsrc) failed");
        }

        libdisk_dirent_t fent2;
        if (libdisk_stat(disk, "SAPRFORK", &fent2) < 0 || fent2.storage_type != 0x05) {
            free(df2); free(rf2);
            libdisk_free(disk);
            return fail("sapling-rfork stat/storage not 0x05");
        }

        uint8_t *d2 = NULL; size_t d2sz = 0;
        if (libdisk_read_fork(disk, "SAPRFORK", LIBDISK_FORK_DATA, &d2, &d2sz, NULL, NULL) < 0 ||
            d2sz != df2_size || memcmp(d2, df2, df2_size) != 0) {
            free(d2); free(df2); free(rf2);
            libdisk_free(disk);
            return fail("sapling-rfork data fork mismatch");
        }
        free(d2);

        uint8_t *r2 = NULL; size_t r2sz = 0;
        if (libdisk_read_fork(disk, "SAPRFORK", LIBDISK_FORK_RSRC, &r2, &r2sz, NULL, NULL) < 0 ||
            r2sz != rf2_size || memcmp(r2, rf2, rf2_size) != 0) {
            free(r2); free(df2); free(rf2);
            libdisk_free(disk);
            return fail("sapling-rfork resource fork (multi-block) mismatch");
        }
        free(r2);
        free(df2); free(rf2);
    }

    libdisk_free(disk);

    return 0;
}
