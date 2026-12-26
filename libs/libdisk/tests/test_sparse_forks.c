/* Sparse ProDOS forks read back through libdisk, compared with an independent
 * walker written here (a port of the Orchard 6.1 inventory's prodos_walk.py).
 *
 * ProDOS stores a hole in a file as a ZERO block pointer: a zero entry in a
 * sapling's index block is 512 bytes of zeros, and a zero entry in a tree's
 * master index block is 256 * 512 bytes of zeros.  Block 0 is the boot block
 * and is never part of a file.  read_fork_data() asked only whether a pointer
 * was < total_blocks, which 0 always is, so every hole came back as a copy of
 * the BOOT BLOCK, and a zero master entry was read as if block 0 were an index
 * block.  Measured on the shipped GS/OS 6.0.1 system disk: /SYSTEM/FSTS/PRO.FST
 * (file blocks 2 and 3 sparse) extracted with the wrong SHA-256.
 *
 * libdisk_create() leaves block 0 zero, which would make a boot-block copy
 * indistinguishable from a correct hole, so the test fills blocks 0 and 1 with
 * a pattern first.  It then writes real files through libdisk, punches holes
 * into their index blocks directly in the saved image bytes, reloads, and
 * compares every fork libdisk returns with what the walker below reads from
 * the same bytes.  The walker never calls libdisk.
 *
 * A zero KEY pointer (seedling data block, sapling index block, tree master
 * block, extended key block, or a fork's key in a mini-entry) with a non-zero
 * EOF is not a hole: no ProDOS writer produces it, and reading block 0 there
 * returned the boot block as file content.  Those reads must fail. */
#include "libdisk.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define BS 512u
#define TMP_PATH "test_libdisk_sparse_tmp.po"

static int g_failures = 0;

static void check(int ok, const char *what) {
    if (!ok) {
        fprintf(stderr, "test_libdisk(sparse): FAIL: %s\n", what);
        g_failures++;
    }
}

/* ---------------------------------------------------------------------
 * Independent walker over raw image bytes.
 * ------------------------------------------------------------------- */
static uint8_t *w_img = NULL;
static size_t w_size = 0;

static const uint8_t *wblk(uint32_t n) {
    static const uint8_t zero[BS];
    if ((size_t)(n + 1) * BS > w_size) return zero;
    return w_img + (size_t)n * BS;
}

static uint32_t u16(const uint8_t *p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8); }
static uint32_t u24(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16);
}

/* prodos_walk.py fork(): returns eof bytes (malloc'd). */
static uint8_t *walk_fork(int storage, uint32_t key, uint32_t eof) {
    uint8_t *out = calloc(eof ? eof : 1, 1);
    if (!out) return NULL;
    size_t pos = 0;
#define EMIT(src) do { size_t n_ = eof - pos < BS ? eof - pos : BS;             \
                       const uint8_t *s_ = (src);                    \
                       if (pos < eof) { if (s_) memcpy(out + pos, s_, n_); \
                                        pos += n_; } } while (0)
    if (storage == 1) {
        EMIT(wblk(key));
    } else if (storage == 2) {
        const uint8_t *ib = wblk(key);
        for (int i = 0; i < 256 && pos < eof; i++) {
            uint32_t n = ib[i] | ((uint32_t)ib[256 + i] << 8);
            EMIT(n ? wblk(n) : NULL);
        }
    } else if (storage == 3) {
        const uint8_t *mb = wblk(key);
        for (int j = 0; j < 128 && pos < eof; j++) {
            uint32_t m = mb[j] | ((uint32_t)mb[256 + j] << 8);
            if (!m) {
                for (int i = 0; i < 256 && pos < eof; i++) EMIT(NULL);
                continue;
            }
            const uint8_t *ib = wblk(m);
            for (int i = 0; i < 256 && pos < eof; i++) {
                uint32_t n = ib[i] | ((uint32_t)ib[256 + i] << 8);
                EMIT(n ? wblk(n) : NULL);
            }
        }
    }
#undef EMIT
    return out;
}

/* Find NAME in the volume directory; return the byte offset of its entry in
 * the image (0 if absent). */
static size_t walk_find_root(const char *name) {
    uint32_t b = 2;
    int first = 1, guard = 0;
    while (b && guard++ < 64) {
        const uint8_t *d = wblk(b);
        for (int i = first ? 1 : 0; i < 13; i++) {
            const uint8_t *e = d + 4 + 39 * i;
            int nl = e[0] & 15;
            if ((e[0] >> 4) == 0) continue;
            if ((size_t)nl == strlen(name) && memcmp(e + 1, name, (size_t)nl) == 0)
                return (size_t)(e - w_img);
        }
        first = 0;
        b = u16(d + 2);
    }
    return 0;
}

/* Walk one fork of a named root file: which = 0 data, 1 resource. */
static uint8_t *walk_named(const char *name, int which, uint32_t *out_eof) {
    size_t off = walk_find_root(name);
    if (!off) return NULL;
    const uint8_t *e = w_img + off;
    int st = e[0] >> 4;
    uint32_t key = u16(e + 0x11), eof = u24(e + 0x15);
    if (st == 5) {
        const uint8_t *kb = wblk(key) + (which ? 256 : 0);
        *out_eof = u24(kb + 5);
        return walk_fork(kb[0], u16(kb + 1), *out_eof);
    }
    if (which) return NULL;
    *out_eof = eof;
    return walk_fork(st, key, eof);
}

/* ---------------------------------------------------------------------
 * Raw-image patch helpers.
 * ------------------------------------------------------------------- */
static uint32_t entry_key(const char *name) {
    size_t off = walk_find_root(name);
    return off ? u16(w_img + off + 0x11) : 0;
}

static void zero_ptr(uint32_t index_block, int slot) {
    uint8_t *ib = w_img + (size_t)index_block * BS;
    ib[slot] = 0;
    ib[slot + 256] = 0;
}

static uint32_t get_ptr(uint32_t index_block, int slot) {
    const uint8_t *ib = wblk(index_block);
    return ib[slot] | ((uint32_t)ib[slot + 256] << 8);
}

static void zero_entry_key(const char *name) {
    size_t off = walk_find_root(name);
    if (off) { w_img[off + 0x11] = 0; w_img[off + 0x12] = 0; }
}

/* Extended key block of a $5 file; mini-entry base 0 (data) or 256 (rsrc). */
static uint32_t mini_key(const char *name, int base) {
    return u16(wblk(entry_key(name)) + base + 1);
}

static uint8_t *pattern(size_t n, unsigned seed) {
    uint8_t *p = malloc(n ? n : 1);
    if (!p) return NULL;
    uint32_t x = 0x9E3779B9u * (seed + 1);
    for (size_t i = 0; i < n; i++) {
        x ^= x << 13; x ^= x >> 17; x ^= x << 5;
        p[i] = (uint8_t)(x | 1);             /* never zero: a hole is visible */
    }
    return p;
}

static int add_plain(disk_image_t *d, const char *name, size_t n, unsigned seed) {
    uint8_t *p = pattern(n, seed);
    int rc = p ? libdisk_add_file(d, name, p, n, 0x06, 0) : -1;
    free(p);
    return rc;
}

static int add_forked(disk_image_t *d, const char *name, size_t dn, size_t rn, unsigned seed) {
    uint8_t *dp = pattern(dn, seed), *rp = pattern(rn, seed + 100);
    int rc = (dp && rp) ? libdisk_add_forked_file(d, name, dp, dn, rp, rn, 0xB3, 0) : -1;
    free(dp);
    free(rp);
    return rc;
}

/* libdisk's fork must equal the walker's, byte for byte, and the walker's
 * holes must be zero where we punched them (so the test is able to fail). */
static void compare_fork(disk_image_t *d, const char *name, int which,
                         const char *label) {
    char msg[160];
    uint32_t eof = 0;
    uint8_t *want = walk_named(name, which, &eof);
    uint8_t *got = NULL;
    size_t got_n = 0;
    int rc = libdisk_read_fork(d, name, which ? LIBDISK_FORK_RSRC : LIBDISK_FORK_DATA,
                               &got, &got_n, NULL, NULL);
    snprintf(msg, sizeof(msg), "%s: libdisk_read_fork succeeds", label);
    check(rc == 0, msg);
    snprintf(msg, sizeof(msg), "%s: walker found the fork", label);
    check(want != NULL, msg);
    if (rc == 0 && want) {
        snprintf(msg, sizeof(msg), "%s: size %zu == walker EOF %u", label, got_n, eof);
        check(got_n == eof, msg);
        if (got_n == eof) {
            size_t first_bad = (size_t)-1;
            for (size_t i = 0; i < eof; i++)
                if (got[i] != want[i]) { first_bad = i; break; }
            snprintf(msg, sizeof(msg),
                     "%s: bytes match the independent walk (first difference at "
                     "file offset %lld, file block %lld)", label,
                     first_bad == (size_t)-1 ? -1LL : (long long)first_bad,
                     first_bad == (size_t)-1 ? -1LL : (long long)(first_bad / BS));
            check(first_bad == (size_t)-1, msg);
        }
    }
    free(want);
    free(got);
}

static int all_zero(const uint8_t *p, size_t n) {
    for (size_t i = 0; i < n; i++) if (p[i]) return 0;
    return 1;
}

/* The walker's own holes, asserted against the punch list: if the walker were
 * reading block 0 too, both sides would agree and the comparison would prove
 * nothing. */
static void check_hole(const char *name, int which, size_t file_block, size_t nblocks,
                       const char *label) {
    uint32_t eof = 0;
    uint8_t *w = walk_named(name, which, &eof);
    char msg[160];
    snprintf(msg, sizeof(msg), "%s: walker reads file blocks %zu..%zu as zeros",
             label, file_block, file_block + nblocks - 1);
    size_t start = file_block * BS, len = nblocks * BS;
    if (start + len > eof) len = eof > start ? eof - start : 0;
    check(w && len && all_zero(w + start, len), msg);
    free(w);
}

static void expect_read_fails(disk_image_t *d, const char *name, int which, const char *label) {
    uint8_t *got = NULL;
    size_t n = 0;
    int rc = libdisk_read_fork(d, name, which ? LIBDISK_FORK_RSRC : LIBDISK_FORK_DATA,
                               &got, &n, NULL, NULL);
    char msg[200];
    snprintf(msg, sizeof(msg),
             "%s: a zero key pointer with a non-zero EOF is refused (rc=%d; "
             "pre-fix this returned the boot block as file content)", label, rc);
    check(rc < 0, msg);
    if (rc == 0) free(got);
}

static int load_image_bytes(void) {
    FILE *f = fopen(TMP_PATH, "rb");
    if (!f) return -1;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    free(w_img);
    w_img = malloc((size_t)n);
    if (!w_img) { fclose(f); return -1; }
    w_size = fread(w_img, 1, (size_t)n, f);
    fclose(f);
    return w_size == (size_t)n ? 0 : -1;
}

static int store_image_bytes(void) {
    FILE *f = fopen(TMP_PATH, "wb");
    if (!f) return -1;
    size_t n = fwrite(w_img, 1, w_size, f);
    fclose(f);
    return n == w_size ? 0 : -1;
}

int test_sparse_forks(void) {
    g_failures = 0;
    disk_image_t *d = libdisk_create(SIZE_800K, "SPARSE");
    if (!d) { check(0, "libdisk_create"); return 1; }

    /* A boot block that cannot be mistaken for a hole. */
    uint8_t boot[BS];
    for (unsigned i = 0; i < BS; i++) boot[i] = (uint8_t)(0xB0 ^ i) | 0x01;
    check(libdisk_write_block(d, 0, boot) == 0, "write pattern into block 0");
    check(libdisk_write_block(d, 1, boot) == 0, "write pattern into block 1");

    /* Files to punch holes in. */
    check(add_plain(d, "SAP", 6 * BS - 100, 1) == 0, "add SAP (6-block sapling)");
    check(add_plain(d, "TREE", 300 * BS, 2) == 0, "add TREE (300-block tree, 2 index blocks)");
    check(add_plain(d, "MASTER", 600 * BS - 7, 3) == 0, "add MASTER (600-block tree, 3 index blocks)");
    check(add_forked(d, "EXT", 4 * BS - 48, 6 * BS - 300, 4) == 0, "add EXT (sapling data + sapling rsrc)");
    check(add_forked(d, "EXTTREE", 100, 300 * BS - 1, 5) == 0, "add EXTTREE (seedling data + tree rsrc)");
    /* Files whose KEY pointer will be zeroed. */
    check(add_plain(d, "BADSEED", 100, 6) == 0, "add BADSEED");
    check(add_plain(d, "BADSAP", 3 * BS, 7) == 0, "add BADSAP");
    check(add_plain(d, "BADTREE", 260 * BS, 8) == 0, "add BADTREE");
    check(add_forked(d, "BADEXT", 50, 60, 9) == 0, "add BADEXT");
    check(add_forked(d, "BADMINI", 50, 2 * BS, 10) == 0, "add BADMINI");
    check(libdisk_save(d, TMP_PATH, DISK_FMT_PO) == 0, "save image");
    libdisk_free(d);
    d = NULL;

    if (g_failures || load_image_bytes() < 0) {
        check(0, "set-up failed; sparse comparisons not run");
        remove(TMP_PATH);
        free(w_img); w_img = NULL;
        return 1;
    }

    /* Punch the holes, in the image bytes. */
    uint32_t k = entry_key("SAP");                      /* sapling index */
    zero_ptr(k, 1); zero_ptr(k, 2);

    k = entry_key("TREE");                              /* tree master   */
    zero_ptr(get_ptr(k, 0), 5);
    zero_ptr(get_ptr(k, 1), 10);

    k = entry_key("MASTER");
    zero_ptr(k, 1);                                     /* a whole 128 KB hole */

    k = mini_key("EXT", 0);                             /* data fork sapling   */
    zero_ptr(k, 0);
    k = mini_key("EXT", 256);                           /* rsrc fork sapling   */
    zero_ptr(k, 2); zero_ptr(k, 5);                     /* 5 = the partial last block */

    k = mini_key("EXTTREE", 256);                       /* rsrc fork tree      */
    zero_ptr(get_ptr(k, 0), 7);
    zero_ptr(k, 1);                                     /* blocks 256..299     */

    zero_entry_key("BADSEED");
    zero_entry_key("BADSAP");
    zero_entry_key("BADTREE");
    zero_entry_key("BADEXT");
    {   /* resource mini-entry key -> 0, its EOF left at 1024 */
        uint8_t *kb = w_img + (size_t)entry_key("BADMINI") * BS;
        kb[256 + 1] = 0; kb[256 + 2] = 0;
    }

    if (store_image_bytes() < 0) {
        check(0, "rewrite patched image");
        remove(TMP_PATH);
        free(w_img); w_img = NULL;
        return 1;
    }

    /* The walker's holes are where we put them. */
    check_hole("SAP", 0, 1, 2, "SAP");
    check_hole("TREE", 0, 5, 1, "TREE index 0");
    check_hole("TREE", 0, 256 + 10, 1, "TREE index 1");
    check_hole("MASTER", 0, 256, 256, "MASTER master entry 1");
    check_hole("EXT", 0, 0, 1, "EXT data");
    check_hole("EXT", 1, 2, 1, "EXT rsrc block 2");
    check_hole("EXT", 1, 5, 1, "EXT rsrc partial last block");
    check_hole("EXTTREE", 1, 7, 1, "EXTTREE rsrc index 0");
    check_hole("EXTTREE", 1, 256, 44, "EXTTREE rsrc master entry 1");

    d = libdisk_load(TMP_PATH);
    check(d && libdisk_is_prodos(d), "reload patched image as ProDOS");
    if (d) {
        compare_fork(d, "SAP", 0, "sparse sapling");
        compare_fork(d, "TREE", 0, "sparse tree (zero data pointers)");
        compare_fork(d, "MASTER", 0, "tree with a zero master entry");
        compare_fork(d, "EXT", 0, "extended file, sparse data fork");
        compare_fork(d, "EXT", 1, "extended file, sparse resource fork");
        compare_fork(d, "EXTTREE", 0, "extended file, seedling data fork");
        compare_fork(d, "EXTTREE", 1, "extended file, sparse tree resource fork");

        expect_read_fails(d, "BADSEED", 0, "seedling key 0");
        expect_read_fails(d, "BADSAP", 0, "sapling index key 0");
        expect_read_fails(d, "BADTREE", 0, "tree master key 0");
        expect_read_fails(d, "BADEXT", 0, "extended key block 0 (data)");
        expect_read_fails(d, "BADEXT", 1, "extended key block 0 (rsrc)");
        expect_read_fails(d, "BADMINI", 1, "resource mini-entry key 0");
        compare_fork(d, "BADMINI", 0, "BADMINI data fork still reads");
        libdisk_free(d);
    }

    remove(TMP_PATH);
    free(w_img);
    w_img = NULL;
    w_size = 0;
    if (g_failures)
        fprintf(stderr, "test_libdisk(sparse): %d assertion(s) failed\n", g_failures);
    else
        printf("test_libdisk(sparse): all sparse-fork comparisons passed\n");
    return g_failures ? 1 : 0;
}
