/* R6 regression: liblink OMF writer reserve-vs-emit heap overflow.
 *
 * Historically add_entry set BOTH `exported` and `is_entry`, and emitted
 * TWO body records ($E6 GLOBAL + $F4 ENTRY), each name_len+7 bytes. The old
 * reservation counted (exported||is_entry) ONCE and relied on a static +16 byte
 * slack to absorb the difference. A single entry symbol whose name is >9 chars
 * makes the second record's name_len+7 bytes exceed the 16-byte slack, so the
 * writer wrote past the malloc'd body buffer (heap overflow).
 *
 * This test creates a relinkable OMF (is_load_file=false, the default) with two
 * long-named entry symbols and NO segment image, maximizing the under-reserve.
 * Built with the AddressSanitizer leg (or just a hardened malloc) the old code
 * trips a heap-buffer-overflow; with the fix the reserve sizes to the real emit
 * count and the round-trip succeeds.
 */
#include "liblink.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fail(const char *msg) {
    fprintf(stderr, "test_omf_writer_overflow: %s\n", msg);
    return 1;
}

int main(void) {
    liblink_omf_file_t *omf = liblink_omf_file_create();
    if (!omf) return fail("create file");
    /* default is_load_file == false: the $E6/$F4 records ARE emitted. */

    liblink_segment_t *seg = liblink_omf_add_segment(omf, "CODE", LIBLINK_KIND_CODE);
    if (!seg) { liblink_omf_file_free(omf); return fail("add segment"); }

    /* No segment image at all -> data_len 0, so the only body bytes are the
     * symbol records + END. Two long entry names = two (name_len+7) $E6 records
     * AND two (name_len+7) $F4 records: 4 records total. The old reserve counted
     * 2 (one per symbol) + 16 slack -> short by 2*(name_len+7) - 16. */
    const char *n1 = "A_VERY_LONG_ENTRY_SYMBOL_NAME_NUMBER_ONE";   /* 40 chars */
    const char *n2 = "ANOTHER_QUITE_LONG_ENTRY_SYMBOL_NAME_TWO";   /* 40 chars */

    if (!liblink_segment_add_entry(seg, n1, 0x0000)) {
        liblink_omf_file_free(omf); return fail("add entry 1");
    }
    if (!liblink_segment_add_entry(seg, n2, 0x0004)) {
        liblink_omf_file_free(omf); return fail("add entry 2");
    }

    char path[L_tmpnam];
    if (!tmpnam(path)) { liblink_omf_file_free(omf); return fail("tmpnam"); }

    /* The write is where the overflow happened. */
    if (!liblink_omf_file_write(omf, path)) {
        liblink_omf_file_free(omf); return fail("write");
    }

    /* Ordinary object entries now emit one exported label each; F4 belongs
     * only to a runtime dictionary. Keep these long names as a bounds guard. */
    liblink_omf_file_t *rd = liblink_omf_file_read(path);
    remove(path);
    liblink_omf_file_free(omf);
    if (!rd) return fail("read");
    if (rd->segment_count != 1) { liblink_omf_file_free(rd); return fail("seg count"); }

    liblink_segment_t *s2 = rd->segments[0];
    int seen1 = 0, seen2 = 0;
    for (size_t i = 0; i < s2->symbol_count; i++) {
        if (strcmp(s2->symbols[i].name, n1) == 0) seen1 = 1;
        if (strcmp(s2->symbols[i].name, n2) == 0) seen2 = 1;
    }
    liblink_omf_file_free(rd);
    if (!seen1 || !seen2) return fail("entry symbol names not round-tripped");

    printf("test_omf_writer_overflow: PASS\n");
    return 0;
}
