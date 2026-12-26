/**
 * @file test_omf_reader_hardening.c
 * @brief R4 regression: the lib65816 OMF reader (omf_file_read_mem) must reject
 *        a crafted object with out-of-range DISPNAME/DISPDATA instead of reading
 *        ~64 KB past the header / underflowing body_len to ~2^64 and walking
 *        wildly out of bounds.
 *
 * Method: build a VALID single-segment OMF through the public API, then mutate
 * the header DISPNAME (hdr+40) / DISPDATA (hdr+42) words to hostile values and
 * confirm omf_file_read_mem() returns NULL (rejected) rather than crashing or
 * returning a garbage segment.  The unmodified buffer must still read back
 * cleanly (proves the guard is golden-neutral on valid input).
 *
 * BEFORE the fix every mutated case caused an OOB read / size_t underflow (ASAN
 * abort / segfault / silent garbage).  AFTER the fix each is cleanly rejected.
 */

#include "lib65816_omf.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures = 0;

static void put_u16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static uint16_t get_u16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }

/* Build a valid OMF into a malloc'd buffer; caller frees. Returns size or 0. */
static uint8_t *make_valid_omf(size_t *out_size) {
    omf_file_t *f = omf_file_create();
    if (!f) return NULL;
    omf_segment_t *seg = omf_add_segment(f, "HARDEN", OMF_KIND_CODE);
    if (!seg) { omf_file_free(f); return NULL; }
    uint8_t code[32];
    memset(code, 0x77, sizeof(code));
    omf_segment_append(seg, code, sizeof(code));
    omf_segment_add_reloc(seg, 0, 2, 0, 0);

    const char *path = "_test_harden_valid.omf";
    if (omf_file_write(f, path) != 0) { omf_file_free(f); return NULL; }
    omf_file_free(f);

    FILE *fp = fopen(path, "rb");
    if (!fp) return NULL;
    fseek(fp, 0, SEEK_END); long sz = ftell(fp); fseek(fp, 0, SEEK_SET);
    uint8_t *buf = (uint8_t *)malloc((size_t)sz);
    if (!buf || fread(buf, 1, (size_t)sz, fp) != (size_t)sz) { fclose(fp); free(buf); return NULL; }
    fclose(fp);
    remove(path);
    *out_size = (size_t)sz;
    return buf;
}

/* Mutate a copy of `valid` per a callback, then assert read_mem REJECTS it. */
static void expect_reject(const char *label, const uint8_t *valid, size_t size,
                          void (*mutate)(uint8_t *)) {
    uint8_t *copy = (uint8_t *)malloc(size);
    if (!copy) { printf("FAIL: %s: malloc\n", label); failures++; return; }
    memcpy(copy, valid, size);
    mutate(copy);
    omf_file_t *rf = omf_file_read_mem(copy, size);
    if (rf != NULL) {
        printf("FAIL: %s: malformed header accepted (expected reject)\n", label);
        omf_file_free(rf);
        failures++;
    } else {
        printf("PASS: %s: malformed header rejected\n", label);
    }
    free(copy);
}

static void m_dispname_huge(uint8_t *h)  { put_u16(h + 40, 0xFFFF); }            /* DISPNAME OOB */
static void m_dispdata_past(uint8_t *h)  { /* DISPDATA > byte_count */
    uint32_t bc = (uint32_t)(h[0] | (h[1] << 8) | (h[2] << 16) | ((uint32_t)h[3] << 24));
    put_u16(h + 42, (uint16_t)(bc + 1));                                          /* underflow body_len */
}
static void m_dispdata_lt_name(uint8_t *h) { put_u16(h + 42, 0); }                /* DISPDATA < DISPNAME */

int main(void) {
    size_t size = 0;
    uint8_t *valid = make_valid_omf(&size);
    if (!valid) { printf("FAIL: could not build valid OMF\n"); return 1; }

    /* Sanity: the valid buffer reads back cleanly (golden-neutral guard). */
    {
        omf_file_t *rf = omf_file_read_mem(valid, size);
        if (!rf || rf->segment_count != 1) {
            printf("FAIL: valid OMF did not read back cleanly\n");
            failures++;
        } else {
            printf("PASS: valid OMF reads back (guard is golden-neutral)\n");
        }
        if (rf) omf_file_free(rf);
    }
    /* Confirm DISPNAME/DISPDATA are where we think (44 / header_size). */
    {
        uint16_t dn = get_u16(valid + 40);
        if (dn != 44) printf("NOTE: DISPNAME=%u (expected 44)\n", dn);
    }

    expect_reject("R4_dispname_0xFFFF",      valid, size, m_dispname_huge);
    expect_reject("R4_dispdata_gt_bytecount", valid, size, m_dispdata_past);
    expect_reject("R4_dispdata_lt_dispname",  valid, size, m_dispdata_lt_name);

    free(valid);

    if (failures == 0) { printf("test_omf_reader_hardening: ALL PASS\n"); return 0; }
    printf("test_omf_reader_hardening: %d FAILURE(S)\n", failures);
    return 1;
}
