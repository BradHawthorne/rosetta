/**
 * @file test_reloc_collect.c
 * @brief Regression tests for the relocation-collection + bank-fit fixes.
 *
 * Two MEDIUM/LOW audit findings are pinned here:
 *
 *  1. liblink_reloc_collect_from_segment() used to iterate seg->records[],
 *     which the OMF reader NEVER populates, so it silently collected zero
 *     relocations for any real loaded segment. It now reads seg->relocs[] and
 *     seg->intersegs[] (the arrays the reader actually fills). This test loads
 *     a real round-tripped OMF and asserts a non-zero collected count.
 *
 *  2. liblink_fits_in_bank() computed address+size (and bank_start+BANK_SIZE)
 *     in uint32 with no overflow guard, so a segment near the top of the
 *     address space wrapped and wrongly reported as fitting. The overflow-safe
 *     form is asserted below.
 */

#include "liblink.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fail(const char *msg) {
    fprintf(stderr, "test_reloc_collect: %s\n", msg);
    return 1;
}

static int test_collect_from_real_segment(void) {
    liblink_omf_file_t *omf = liblink_omf_file_create();
    if (!omf) return fail("create file");

    liblink_segment_t *seg = liblink_omf_add_segment(omf, "CODE", LIBLINK_KIND_CODE);
    if (!seg) { liblink_omf_file_free(omf); return fail("add segment"); }

    uint8_t data[8] = {0xEA, 0xEA, 0xEA, 0xEA, 0x00, 0x00, 0x00, 0x00};
    if (!liblink_segment_append(seg, data, sizeof(data)))
        { liblink_omf_file_free(omf); return fail("append data"); }

    /* Two intra-segment relocs and one inter-segment reloc. */
    if (!liblink_segment_add_reloc(seg, 2, 0, 0, 0x1234))
        { liblink_omf_file_free(omf); return fail("add reloc 0"); }
    if (!liblink_segment_add_reloc(seg, 2, 0, 2, 0x5678))
        { liblink_omf_file_free(omf); return fail("add reloc 1"); }
    if (!liblink_segment_add_interseg(seg, 2, 0, 4, 1, 1, 0x0042))
        { liblink_omf_file_free(omf); return fail("add interseg"); }

    /* Round-trip through the real writer + reader so seg->relocs[] /
     * seg->intersegs[] are populated exactly as a loaded object would be. */
    char path[L_tmpnam];
    if (!tmpnam(path)) { liblink_omf_file_free(omf); return fail("tmpnam"); }
    if (!liblink_omf_file_write(omf, path))
        { liblink_omf_file_free(omf); remove(path); return fail("write"); }
    liblink_omf_file_free(omf);

    liblink_omf_file_t *rd = liblink_omf_file_read(path);
    remove(path);
    if (!rd) return fail("read back");
    if (rd->segment_count != 1) { liblink_omf_file_free(rd); return fail("segment count"); }

    liblink_segment_t *rseg = rd->segments[0];
    if (rseg->reloc_count != 2 || rseg->interseg_count != 1)
        { liblink_omf_file_free(rd); return fail("reader did not populate reloc arrays"); }

    liblink_reloc_table_t *table = liblink_reloc_table_create();
    if (!table) { liblink_omf_file_free(rd); return fail("table create"); }

    if (!liblink_reloc_collect_from_segment(table, rseg))
        { liblink_reloc_table_free(table); liblink_omf_file_free(rd); return fail("collect"); }

    /* The core regression assertion: collection is NON-ZERO and matches the
     * reader-populated arrays (2 RELOC + 1 INTERSEG). Pre-fix this was 0. */
    if (table->count != 3)
        { liblink_reloc_table_free(table); liblink_omf_file_free(rd);
          return fail("collected count != 3 (records[] regression)"); }

    /* Types must be classified from the correct source arrays. */
    size_t abs_n = 0, seg_n = 0;
    for (size_t i = 0; i < table->count; i++) {
        if (table->entries[i].type == LIBLINK_RELOC_ABSOLUTE) abs_n++;
        else if (table->entries[i].type == LIBLINK_RELOC_INTERSEG) seg_n++;
    }
    if (abs_n != 2 || seg_n != 1)
        { liblink_reloc_table_free(table); liblink_omf_file_free(rd);
          return fail("collected reloc types mismatch"); }

    liblink_reloc_table_free(table);
    liblink_omf_file_free(rd);
    return 0;
}

static int test_fits_in_bank_overflow(void) {
    /* Small in-bank cases still behave. */
    if (!liblink_fits_in_bank(0x010000, 0x8000)) return fail("mid-bank should fit");
    if (liblink_fits_in_bank(0x018000, 0x9000))  return fail("bank spill should not fit");

    /* size 0 always fits, even at the very top of the address space. */
    if (!liblink_fits_in_bank(0xFFFFFFFFu, 0))   return fail("size 0 at top should fit");

    /* One byte at the last address fits (it is the bank's last byte). */
    if (!liblink_fits_in_bank(0xFFFFFFFFu, 1))   return fail("1 byte at top should fit");

    /* The overflow trap: address+size wraps to a small value. Pre-fix this
     * wrongly reported "fits"; the overflow-safe form must reject it. */
    if (liblink_fits_in_bank(0xFFFFFFFFu, 2))    return fail("wrap must NOT report fitting");
    if (liblink_fits_in_bank(0xFFFF8000u, 0x9000)) return fail("top-bank spill must not fit");

    return 0;
}

int main(void) {
    liblink_init();
    int rc = 0;
    rc |= test_collect_from_real_segment();
    rc |= test_fits_in_bank_overflow();
    liblink_shutdown();
    if (rc == 0) printf("test_reloc_collect: all passed\n");
    return rc;
}
