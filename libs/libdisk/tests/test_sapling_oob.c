/* R8 regression: ProDOS sapling EOF OOB read in libdisk_read_fork.
 *
 * A ProDOS sapling fork has a SINGLE 512-byte index block holding 256
 * data-block pointers (lo byte at index_data[i], hi byte at index_data[i+256]),
 * so its maximum size is 256*512 = 128 KB. The read path computed
 * data_blocks = (size+511)/512 from the file's 3-byte EOF and walked
 * index_data[i + 256] for i in [0, data_blocks). A crafted image declaring a
 * sapling storage type but an EOF > 128 KB (e.g. 0xFFFFFF) drives data_blocks
 * up to 32768, so i+256 reads thousands of bytes past the 512-byte stack
 * index buffer -> stack OOB read / crash / garbage block numbers.
 *
 * This test builds a valid 140K ProDOS image with one small file, then patches
 * that file's directory entry on the raw blocks to claim storage-type sapling
 * with a 0xFFFFFF EOF, reloads, and reads it. Before the fix the index walk
 * runs OOB; after the fix read_fork_data rejects the over-large sapling and
 * libdisk_read_file returns -1 with no OOB access.
 */
#include "libdisk.h"
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <stdlib.h>

#define BLK 512

static int fail(const char *msg) {
    fprintf(stderr, "test_sapling_oob: %s\n", msg);
    return 1;
}

int main(void) {
    /* 1. Build a real, valid ProDOS volume with one small file. */
    disk_image_t *disk = libdisk_create(SIZE_140K, "TEST");
    if (!disk) return fail("create");

    uint8_t data[4] = {0xAA, 0xBB, 0xCC, 0xDD};
    if (libdisk_add_file(disk, "F", data, sizeof(data), 0x06, 0x0000) < 0) {
        libdisk_free(disk);
        return fail("add_file");
    }

    char path[L_tmpnam];
    if (!tmpnam(path)) { libdisk_free(disk); return fail("tmpnam"); }
    if (libdisk_save(disk, path, DISK_FMT_PO) < 0) {
        libdisk_free(disk);
        return fail("save");
    }
    libdisk_free(disk);

    /* 2. Patch the raw .po file. The root volume directory key block is block 2;
     *    the first file entry is at offset 43 within it. Byte 0 of an entry is
     *    (storage_type<<4)|name_len; the 3-byte EOF is at entry offset 0x15. */
    FILE *fp = fopen(path, "r+b");
    if (!fp) { remove(path); return fail("reopen"); }

    long entry_off = 2L * BLK + 43;   /* block 2, entry 0 */
    if (fseek(fp, entry_off, SEEK_SET) != 0) { fclose(fp); remove(path); return fail("seek0"); }
    int storage_namelen = fgetc(fp);
    if (storage_namelen < 0) { fclose(fp); remove(path); return fail("readbyte"); }
    int name_len = storage_namelen & 0x0F;
    /* Force storage type = 0x2 (sapling), keep the name length. */
    uint8_t patched = (uint8_t)(0x20 | name_len);
    if (fseek(fp, entry_off, SEEK_SET) != 0) { fclose(fp); remove(path); return fail("seek1"); }
    if (fputc(patched, fp) == EOF) { fclose(fp); remove(path); return fail("write storage"); }

    /* Set the 3-byte EOF (entry +0x15..0x17) to 0xFFFFFF (~16 MB >> 128 KB). */
    if (fseek(fp, entry_off + 0x15, SEEK_SET) != 0) { fclose(fp); remove(path); return fail("seek2"); }
    uint8_t eof3[3] = {0xFF, 0xFF, 0xFF};
    if (fwrite(eof3, 1, 3, fp) != 3) { fclose(fp); remove(path); return fail("write eof"); }
    fclose(fp);

    /* 3. Reload and read. Must NOT crash; must reject the over-large sapling. */
    disk = libdisk_load(path);
    remove(path);
    if (!disk) return fail("reload");

    uint8_t *out = NULL;
    size_t out_size = 0;
    int rc = libdisk_read_file(disk, "F", &out, &out_size, NULL, NULL);
    if (out) free(out);
    libdisk_free(disk);

    if (rc == 0) {
        /* The fix rejects the bogus sapling; a 0 return would mean the OOB walk
         * was performed (pre-fix behavior). */
        return fail("over-large sapling was accepted (expected rejection)");
    }

    printf("test_sapling_oob: read path PASS (rejected, rc=%d)\n", rc);

    /* ------------------------------------------------------------------
     * Ledger DSK-05: the DELETE path had the same defect and never got the
     * guard.  `free_sapling()` derived its block count from the same 3-byte
     * EOF and walked it into a 512-byte stack buffer -- 32768 iterations for
     * EOF $FFFFFF -- calling mark_free() on stack garbage.  Under the UBSan
     * build that is `Illegal instruction`, exit 132; under a normal build it
     * silently frees arbitrary blocks.
     *
     * Rebuild the same crafted image and delete the file.  The assertions are
     * about the VOLUME staying coherent, because that is what the wild
     * mark_free() destroys and it is observable without UBSan.
     * ------------------------------------------------------------------ */
    disk = libdisk_create(SIZE_140K, "TEST");
    if (!disk) return fail("create (delete path)");
    if (libdisk_add_file(disk, "F", data, sizeof(data), 0x06, 0x0000) < 0) {
        libdisk_free(disk);
        return fail("add_file (delete path)");
    }
    char dpath[L_tmpnam];
    if (!tmpnam(dpath)) { libdisk_free(disk); return fail("tmpnam (delete path)"); }
    if (libdisk_save(disk, dpath, DISK_FMT_PO) < 0) {
        libdisk_free(disk);
        return fail("save (delete path)");
    }
    libdisk_free(disk);

    fp = fopen(dpath, "r+b");
    if (!fp) { remove(dpath); return fail("reopen (delete path)"); }
    if (fseek(fp, entry_off, SEEK_SET) != 0) { fclose(fp); remove(dpath); return fail("seek0d"); }
    if (fputc(patched, fp) == EOF) { fclose(fp); remove(dpath); return fail("write storage d"); }
    if (fseek(fp, entry_off + 0x15, SEEK_SET) != 0) { fclose(fp); remove(dpath); return fail("seek2d"); }
    if (fwrite(eof3, 1, 3, fp) != 3) { fclose(fp); remove(dpath); return fail("write eof d"); }
    fclose(fp);

    disk = libdisk_load(dpath);
    remove(dpath);
    if (!disk) return fail("reload (delete path)");

    uint32_t free_before = libdisk_get_free_blocks(disk);
    int drc = libdisk_delete_file(disk, "F");
    uint32_t free_after = libdisk_get_free_blocks(disk);
    libdisk_free(disk);

    /* A 140K volume is 280 blocks, so the free count can never exceed that --
     * and deleting a 4-byte file can free at most the sapling maximum (256
     * data blocks + 1 index block).  Pre-fix the walk freed stack garbage. */
    if (free_after > 280u)
        return fail("delete freed more blocks than the volume has");
    if (free_after < free_before)
        return fail("delete LOST free blocks");
    if (free_after - free_before > 257u)
        return fail("delete freed more than a sapling can own");

    printf("test_sapling_oob: delete path PASS (rc=%d, free %u -> %u)\n",
           drc, (unsigned)free_before, (unsigned)free_after);
    return 0;
}
