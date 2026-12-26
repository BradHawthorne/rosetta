/*
 * test_voldate.c — libdisk ProDOS volume-header creation date/time packing.
 *
 * Pre-fix: the volume-directory header (block 2) bytes +22..+25 (creation
 * date/time) were hard-coded zeros -> a minted GS/OS volume showed a blank
 * Finder creation date.  Post-fix: prodos_now() packs the real ProDOS bit
 * layout there.
 *
 * DETERMINISM: prodos_now() stamps from SOURCE_DATE_EPOCH (UTC seconds via
 * gmtime) when set, so the mint is reproducible and a disk-image golden stays
 * byte-identical.  This test pins that:
 *   (1) the date/time bytes are NON-ZERO (packing actually happened),
 *   (2) they EXACTLY match the ProDOS bit-pack recomputed from the same epoch
 *       (the canonical layout, not an arbitrary value),
 *   (3) two mints with the same SOURCE_DATE_EPOCH are byte-identical
 *       (deterministic — no wall-clock leak).
 */
#include "libdisk.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* A fixed, reproducible epoch: 2009-02-13 23:31:30 UTC. */
#define FIXED_EPOCH "1234567890"

static int fail(const char *msg) {
    fprintf(stderr, "test_voldate FAIL: %s\n", msg);
    return 1;
}

/* Recompute the canonical ProDOS date/time words from the same epoch, the way
 * a real ProDOS volume stores them (date = yyyyyyymmmmddddd, time =
 * 000hhhhh00mmmmmm).  Independent of the library's internal helper so a wrong
 * library pack is caught, not echoed. */
static void expected_pack(const char *epoch, uint16_t *date, uint16_t *time_) {
    time_t t = (time_t)strtoll(epoch, NULL, 10);
    struct tm *g = gmtime(&t);
    int yoff = (g->tm_year + 1900) - 1900;
    int mon  = g->tm_mon + 1;
    int day  = g->tm_mday;
    int hour = g->tm_hour;
    int min  = g->tm_min;
    *date = (uint16_t)((yoff << 9) | (mon << 5) | day);
    /* Ledger DSK-01.  This line used to read `(hour << 6) | min`, contradicting
     * the layout stated in this function's own comment three lines up.  The
     * comment was right: ProDOS puts minutes in the low byte and hours at bit
     * 8.  So a test written specifically so that "a wrong library pack is
     * caught, not echoed" echoed the library's wrong pack instead, and the
     * defect stayed green.  If these two ever disagree again, trust the
     * comment. */
    *time_ = (uint16_t)((hour << 8) | min);
}

int main(void) {
#ifdef _WIN32
    _putenv_s("SOURCE_DATE_EPOCH", FIXED_EPOCH);
#else
    setenv("SOURCE_DATE_EPOCH", FIXED_EPOCH, 1);
#endif

    uint16_t exp_date = 0, exp_time = 0;
    expected_pack(FIXED_EPOCH, &exp_date, &exp_time);
    if (exp_date == 0) return fail("expected date computed as zero (bad epoch)");

    /* First mint. */
    disk_image_t *d1 = libdisk_create(800, "DATEVOL");
    if (!d1) return fail("libdisk_create #1 failed");
    uint8_t b1[512];
    if (libdisk_read_block(d1, 2, b1) < 0) { libdisk_free(d1); return fail("read block2 #1"); }
    libdisk_free(d1);

    uint16_t got_date = (uint16_t)(b1[22] | (b1[23] << 8));
    uint16_t got_time = (uint16_t)(b1[24] | (b1[25] << 8));

    if (got_date == 0 && got_time == 0)
        return fail("volume creation date/time still zero (packing not wired)");
    if (got_date != exp_date)
        return fail("volume creation DATE does not match canonical ProDOS pack");
    if (got_time != exp_time)
        return fail("volume creation TIME does not match canonical ProDOS pack");

    /* Second mint, same epoch -> byte-identical block 2 (deterministic). */
    disk_image_t *d2 = libdisk_create(800, "DATEVOL");
    if (!d2) return fail("libdisk_create #2 failed");
    uint8_t b2[512];
    if (libdisk_read_block(d2, 2, b2) < 0) { libdisk_free(d2); return fail("read block2 #2"); }
    libdisk_free(d2);

    if (memcmp(b1, b2, 512) != 0)
        return fail("two mints with same SOURCE_DATE_EPOCH differ (nondeterministic)");

    printf("test_voldate PASS: date=$%04X time=$%04X (deterministic)\n",
           got_date, got_time);
    return 0;
}
