/**
 * @file test_faillout.c
 * @brief F-FAILLOUD library-side regression guard (master-plan item F-FAILLOUD,
 *        m0/ROSETTA_MASTER_PLAN.md).
 *
 * Registered OUTSIDE the `asmiigs|liblink|linkiigs` ctest regex group (test name
 * `test_faillout`, mirroring lib65816's `test_omf_records` #31 and asmiigs's
 * `test_ingest`) so the golden 35/35 count is preserved.
 *
 * BACKGROUND: the >64K cRELOC offset/value case was INVESTIGATED as a fail-loud
 * target and INTENTIONALLY left out of the F-FAILLOUD ladder. The PREREQ "site
 * is dead on the 20 owned boot files" does NOT hold, and BOTH a >64K value AND a
 * >64K offset are BYTE-CORRECT to truncate in real corpus code (the loader
 * supplies the bank/ORG high bits; e.g. AppleDisk3.5's absolute-ORG'd bank-1
 * `read1to1` segment emits off=$1BD1C / val=$1BC86 and boots golden). A naive
 * fail-loud here is a FALSE POSITIVE; that case belongs to F-BYTEID's
 * --wide-reloc, which has the segment-base model to handle it correctly.
 *
 * This test is the standing REGRESSION GUARD for that decision: it proves the
 * OMF writer accepts >64K-offset AND >64K-value relocations and writes a
 * non-empty object — so no future "tempting" fail-loud re-breaks AppleDisk3.5.
 * The ENV gate is set during the test to prove that even a strict environment
 * does NOT change this (the OMF writer reads no such gate). The asmiigs-side
 * codegen sites (DP-direct overflow / abs-long bank discard / ACTR) were covered
 * end-to-end by the faillout_e2e CTest, retired by ledger ASM-196 when MNOTE, its
 * last reachable site, moved to ORCA/M error levels (asmiigs_mnote_merr).
 */
#include "lib65816_omf.h"
#include "lib65816_util.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#  define SETENV(k, v) _putenv(k "=" v)
#  define UNSETENV(k)  _putenv(k "=")
#else
#  define SETENV(k, v) setenv(k, v, 1)
#  define UNSETENV(k)  unsetenv(k)
#endif

static int g_fail = 0;
#define CHECK(cond, msg) do { \
    if (!(cond)) { fprintf(stderr, "FAIL: %s\n", (msg)); g_fail++; } \
    else { fprintf(stderr, "ok: %s\n", (msg)); } \
} while (0)

/* Build a one-segment OMF carrying a single cRELOC-class reloc (size 2, shift 0)
 * at the given offset/value, write it to a temp file, return the byte size of
 * the written object (0 = nothing written / write failed). */
static long write_with_reloc(uint32_t offset, uint32_t value) {
    omf_file_t *omf = omf_file_create();
    if (!omf) return -1;
    omf_segment_t *seg = omf_add_segment(omf, "TESTSEG", 0 /* CODE */);
    if (!seg) { omf_file_free(omf); return -1; }

    uint8_t body[8] = { 0, 0, 0, 0, 0, 0, 0, 0 };
    omf_segment_append(seg, body, sizeof(body));
    omf_segment_add_reloc(seg, offset, 2, 0, value);
    omf_segment_finalize(seg);

    const char *tmp = getenv("TEMP");
    if (!tmp) tmp = getenv("TMP");
    if (!tmp) tmp = ".";
    char path[512];
    snprintf(path, sizeof(path), "%s/_faillout_omf_test.obj", tmp);
    FILE *fp = fopen(path, "wb");
    if (!fp) { omf_file_free(omf); return -1; }

    clear_error();
    int rc = omf_file_write_fp(omf, fp);
    fclose(fp);
    omf_file_free(omf);

    long sz = 0;
    if (rc >= 0) {
        FILE *rf = fopen(path, "rb");
        if (rf) { fseek(rf, 0, SEEK_END); sz = ftell(rf); fclose(rf); }
    }
    remove(path);
    return (rc >= 0) ? sz : -1;
}

int main(void) {
    /* The OMF writer must accept >64K offsets/values in EVERY environment,
     * including a strict one — it reads no fail-loud gate (the >64K cRELOC case
     * is byte-correct on absolute-ORG'd corpus segments; F-BYTEID owns it). */
    UNSETENV("ROSETTA_STRICT_EMIT");

    /* ---- baseline: a small in-range reloc writes a non-empty object ---- */
    {
        long sz = write_with_reloc(0x0040, 0x1234);
        CHECK(sz > 0, "in-range cRELOC writes a non-empty object");
    }

    /* ---- a >64K VALUE (the AppleDisk3.5 val=$1BC86 class) writes fine ---- */
    {
        long sz = write_with_reloc(0x0040, 0x1BC86);
        CHECK(sz > 0, ">64K-value reloc writes (byte-correct, NOT fail-loud)");
    }

    /* ---- a >64K OFFSET (the AppleDisk3.5 off=$1BD1C class) writes fine ---- */
    {
        long sz = write_with_reloc(0x1BD1C, 0x1BC86);
        CHECK(sz > 0, ">64K-offset reloc writes (absolute-ORG'd seg, NOT fail-loud)");
    }

    /* ---- and STILL writes under a strict environment (no gate consumed) ---- */
    SETENV("ROSETTA_STRICT_EMIT", "1");
    {
        long sz = write_with_reloc(0x1BD1C, 0x1BC86);
        CHECK(sz > 0, "ROSETTA_STRICT_EMIT=1: >64K reloc STILL writes "
                      "(no OMF-writer false positive on AppleDisk3.5's class)");
    }
    UNSETENV("ROSETTA_STRICT_EMIT");

    if (g_fail) {
        fprintf(stderr, "\ntest_faillout: %d CHECK(s) FAILED\n", g_fail);
        return 1;
    }
    fprintf(stderr, "\ntest_faillout: ALL CHECKS PASSED\n");
    return 0;
}
