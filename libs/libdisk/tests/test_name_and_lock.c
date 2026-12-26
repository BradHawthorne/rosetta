/* Ledger DSK-06 and DSK-07.
 *
 * DSK-06: `normalize_name()` only upcased and truncated to 15 -- nothing
 * enforced the ProDOS character set (1-15 chars, first a letter, then letters,
 * digits or '.').  So `add test.po small.bin "9BAD NAME!"` wrote that name
 * verbatim, and `rename ren.po SMALL "../../etc/passwd"` turned the entry into
 * `../../ETC/PASSW`.  `extract-all` on such an image then fails wholesale, and
 * the ProDOS extract callback -- unlike the DOS 3.3 and 3.2 ones -- fed the raw
 * on-disk name straight to join_path().
 *
 * DSK-07: 2IMG flags bit 31 is the LOCKED bit.  It was read, stored and written
 * back and never consulted, so a write to a locked image succeeded and rewrote
 * the header with the bit still set -- an image that claims to be
 * write-protected and is not.
 *
 * Every rejection is asserted next to an acceptance, so neither guard can be
 * satisfied by refusing everything.
 */
#include "libdisk.h"
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <stdlib.h>

static int failures = 0;

static void check(const char *label, int ok) {
    printf("  %s  %s\n", ok ? "PASS" : "FAIL", label);
    if (!ok) failures++;
}

int main(void) {
    /* ---- DSK-06: the validator itself ---------------------------------- */
    printf("DSK-06: ProDOS name validation\n");
    check("a plain name is valid",            libdisk_name_is_valid("HELLO"));
    check("digits and '.' after a letter",    libdisk_name_is_valid("A1.B2"));
    check("15 characters is the limit",       libdisk_name_is_valid("ABCDEFGHIJKLMNO"));
    check("16 characters is rejected",       !libdisk_name_is_valid("ABCDEFGHIJKLMNOP"));
    check("a leading digit is rejected",     !libdisk_name_is_valid("9BAD"));
    check("a space is rejected",             !libdisk_name_is_valid("BAD NAME"));
    check("'!' is rejected",                 !libdisk_name_is_valid("BAD!"));
    check("a path separator is rejected",    !libdisk_name_is_valid("../ETC"));
    check("the empty name is rejected",      !libdisk_name_is_valid(""));
    check("NULL is rejected",                !libdisk_name_is_valid(NULL));

    /* ---- DSK-06: the entry points enforce it ---------------------------- */
    printf("\nDSK-06: add and rename reject what the validator rejects\n");
    disk_image_t *disk = libdisk_create(SIZE_140K, "TEST");
    if (!disk) { fprintf(stderr, "create failed\n"); return 1; }
    uint8_t data[4] = {1, 2, 3, 4};
    check("a valid name is accepted",
          libdisk_add_file(disk, "GOOD", data, sizeof(data), 0x06, 0) == 0);
    check("a leading-digit name is refused",
          libdisk_add_file(disk, "9BAD NAME!", data, sizeof(data), 0x06, 0) < 0);
    check("a traversal-shaped rename is refused",
          libdisk_rename_file(disk, "GOOD", "../../etc/passwd") < 0);
    check("  ...while an ordinary rename still works",
          libdisk_rename_file(disk, "GOOD", "BETTER") == 0);
    libdisk_free(disk);

    /* ---- DSK-07: the locked bit is honoured ----------------------------- */
    printf("\nDSK-07: a LOCKED 2IMG is not silently rewritten\n");
    disk = libdisk_create(SIZE_140K, "LOCKTEST");
    if (!disk) { fprintf(stderr, "create failed\n"); return 1; }
    if (libdisk_add_file(disk, "F", data, sizeof(data), 0x06, 0) < 0) {
        libdisk_free(disk);
        fprintf(stderr, "add failed\n");
        return 1;
    }
    char path[L_tmpnam];
    if (!tmpnam(path)) { libdisk_free(disk); return 1; }
    int saved = libdisk_save(disk, path, DISK_FMT_2MG);
    libdisk_free(disk);
    check("an unlocked 2IMG saves", saved == 0);

    /* Set flags bit 31 in the on-disk header (+16, little-endian). */
    FILE *fp = fopen(path, "r+b");
    if (!fp) { remove(path); fprintf(stderr, "reopen failed\n"); return 1; }
    if (fseek(fp, 16 + 3, SEEK_SET) != 0) { fclose(fp); remove(path); return 1; }
    fputc(0x80, fp);
    fclose(fp);

    disk = libdisk_load(path);
    check("the locked image still LOADS", disk != NULL);
    if (disk) {
        char out[L_tmpnam];
        int wrote = tmpnam(out) ? libdisk_save(disk, out, DISK_FMT_2MG) : 0;
        check("  ...but writing it is refused", wrote < 0);
        libdisk_free(disk);
        remove(out);
    }
    remove(path);

    printf("\n");
    if (failures) {
        printf("FAIL: test_name_and_lock - %d assertion(s)\n", failures);
        return 1;
    }
    printf("PASS: test_name_and_lock\n");
    return 0;
}
