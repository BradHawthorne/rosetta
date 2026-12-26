/**
 * @file test_omf_entry_overread.c
 * @brief Memory-safety regression: rd_entry() (omf.c) must NOT read a 4th byte
 *        for the 3-byte ENTRY value field. The pre-fix code used
 *        read_u32_le(body+body_pos) & 0xFFFFFF, a 1-byte heap over-read when a
 *        crafted ENTRY record ends exactly at the segment body buffer end.
 *
 * Method: a guarded-buffer harness. We hand-craft a minimal single-segment OMF
 * whose ONLY body record is an ENTRY record whose 3-byte value occupies the very
 * last 3 bytes of the buffer. We copy it so the byte AT data[size] is the first
 * byte of a no-access guard page (VirtualAlloc PAGE_NOACCESS on Windows, mmap +
 * PROT_NONE on POSIX). omf_file_read_mem() is then called on the guarded buffer:
 *
 *   BEFORE the fix: rd_entry reads body[body_pos+3] == data[size] -> touches the
 *                   guard page -> access violation / SIGSEGV -> process dies ->
 *                   ctest reports FAILURE.
 *   AFTER  the fix: read_u24_le reads exactly 3 in-bounds bytes -> clean parse ->
 *                   we assert the ENTRY value decoded correctly -> PASS.
 *
 * The masked 4th byte never changed the decoded value, so a value-only assertion
 * cannot distinguish the two versions; the guard page is what makes the over-read
 * observable and the test fail-before / pass-after.
 */

#include "lib65816_omf.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

#if defined(_WIN32)
#  include <windows.h>
#else
#  include <sys/mman.h>
#  include <unistd.h>
#endif

/* ENTRY value we encode into the last 3 bytes of the buffer (0x123456). */
#define ENTRY_VALUE 0x123456u

/* Build the crafted OMF into `out` (must hold >= 66 bytes). Returns its size. */
static size_t build_entry_overread_omf(uint8_t *out) {
    /* header_size = fixed(44) + LOADNAME(10) + SEGNAME pstring(1 length byte,
     * empty name) = 55.  Single ENTRY record body = 11 bytes.  byte_count = 66. */
    const uint16_t dispname  = 44;
    const uint16_t dispdata  = 55;   /* header_size */
    const uint32_t byte_count = 66;  /* == total buffer size (single segment) */

    memset(out, 0, byte_count);

    /* --- fixed 44-byte OMF v2.1 header --- */
    out[0] = (uint8_t)(byte_count & 0xFF);          /* +00 BYTECNT (LE) */
    out[1] = (uint8_t)((byte_count >> 8) & 0xFF);
    out[2] = (uint8_t)((byte_count >> 16) & 0xFF);
    out[3] = (uint8_t)((byte_count >> 24) & 0xFF);
    /* +04 RESSPC, +08 LENGTH already zero */
    out[14] = 4;              /* +0E NUMLEN */
    out[15] = OMF_VERSION;    /* +0F VERSION */
    /* +10 BANKSIZE .. +24 ALIGN, seg_num, entry all zero */
    out[40] = (uint8_t)(dispname & 0xFF);   /* +28 DISPNAME (LE) */
    out[41] = (uint8_t)(dispname >> 8);
    out[42] = (uint8_t)(dispdata & 0xFF);   /* +2A DISPDATA (LE) */
    out[43] = (uint8_t)(dispdata >> 8);

    /* +44 LOADNAME (10 bytes) left zero == empty load name. */
    /* +54 SEGNAME pascal-string length byte == 0 (empty). */

    /* --- body @ dispdata(55): one ENTRY record ending at buffer end --- */
    size_t p = dispdata;
    out[p++] = OMF_REC_ENTRY;  /* 0xF4 */
    out[p++] = 4;              /* name_len */
    out[p++] = 'E';
    out[p++] = 'N';
    out[p++] = 'T';
    out[p++] = 'X';
    out[p++] = 'N';            /* type */
    out[p++] = 0;              /* private */
    out[p++] = (uint8_t)(ENTRY_VALUE & 0xFF);         /* value[0] */
    out[p++] = (uint8_t)((ENTRY_VALUE >> 8) & 0xFF);  /* value[1] */
    out[p++] = (uint8_t)((ENTRY_VALUE >> 16) & 0xFF); /* value[2] == last byte */
    /* p == byte_count (66): value's final byte is the last byte of the buffer. */

    return byte_count;
}

/* Place `size` bytes at the end of a readable page immediately followed by a
 * no-access guard page, so a read at ptr[size] faults. Returns NULL on setup
 * failure (caller then skips gracefully rather than false-failing). */
static uint8_t *make_guarded_copy(const uint8_t *src, size_t size, void **region_out,
                                  size_t *region_size_out) {
#if defined(_WIN32)
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    size_t pg = si.dwPageSize;
    if (size > pg) return NULL;
    uint8_t *region = (uint8_t *)VirtualAlloc(NULL, 2 * pg, MEM_RESERVE | MEM_COMMIT,
                                              PAGE_READWRITE);
    if (!region) return NULL;
    DWORD old = 0;
    if (!VirtualProtect(region + pg, pg, PAGE_NOACCESS, &old)) {
        VirtualFree(region, 0, MEM_RELEASE);
        return NULL;
    }
    uint8_t *buf = region + pg - size;
    memcpy(buf, src, size);
    *region_out = region;
    *region_size_out = 2 * pg;
    return buf;
#else
    long pgl = sysconf(_SC_PAGESIZE);
    if (pgl <= 0) return NULL;
    size_t pg = (size_t)pgl;
    if (size > pg) return NULL;
    uint8_t *region = (uint8_t *)mmap(NULL, 2 * pg, PROT_READ | PROT_WRITE,
                                      MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (region == MAP_FAILED) return NULL;
    if (mprotect(region + pg, pg, PROT_NONE) != 0) {
        munmap(region, 2 * pg);
        return NULL;
    }
    uint8_t *buf = region + pg - size;
    memcpy(buf, src, size);
    *region_out = region;
    *region_size_out = 2 * pg;
    return buf;
#endif
}

static void free_guarded(void *region, size_t region_size) {
    if (!region) return;
#if defined(_WIN32)
    (void)region_size;
    VirtualFree(region, 0, MEM_RELEASE);
#else
    munmap(region, region_size);
#endif
}

int main(void) {
    int failures = 0;

    uint8_t omf[66];
    size_t size = build_entry_overread_omf(omf);

    void *region = NULL;
    size_t region_size = 0;
    uint8_t *guarded = make_guarded_copy(omf, size, &region, &region_size);

    if (!guarded) {
        /* Could not set up guard pages: fall back to a plain heap copy so the
         * reader still runs (ASAN, if enabled, catches the over-read here). */
        printf("NOTE: guard-page setup unavailable; using plain heap copy\n");
        guarded = (uint8_t *)malloc(size);
        if (!guarded) { printf("FAIL: malloc\n"); return 1; }
        memcpy(guarded, omf, size);
    }

    /* Before the fix this call reads guarded[size] (the guard page) and the
     * process dies here. After the fix it returns cleanly. */
    omf_file_t *f = omf_file_read_mem(guarded, size);

    if (!f) {
        printf("FAIL: crafted ENTRY OMF was rejected (expected accept)\n");
        failures++;
    } else if (f->segment_count != 1) {
        printf("FAIL: segment_count=%zu (expected 1)\n", f->segment_count);
        failures++;
    } else {
        omf_segment_t *seg = &f->segments[0];
        omf_symbol_t *sym = NULL;
        for (size_t s = 0; s < seg->symbol_count; s++) {
            if (strcmp(seg->symbols[s].name, "ENTX") == 0) { sym = &seg->symbols[s]; break; }
        }
        if (!sym) {
            printf("FAIL: ENTRY symbol 'ENTX' not found (symbol_count=%zu)\n",
                   seg->symbol_count);
            failures++;
        } else if (sym->value != ENTRY_VALUE) {
            printf("FAIL: ENTRY value=0x%06X (expected 0x%06X)\n",
                   (unsigned)sym->value, (unsigned)ENTRY_VALUE);
            failures++;
        } else {
            printf("PASS: rd_entry decoded value 0x%06X with no over-read\n",
                   (unsigned)ENTRY_VALUE);
        }
    }
    if (f) omf_file_free(f);

    if (region) free_guarded(region, region_size);
    else free(guarded);

    /* RELEXPR must bound the four-byte origin before forming the expression
     * span. Each truncated origin ends exactly at the readable boundary. */
    for (size_t origin_bytes=0; origin_bytes<4; origin_bytes++) {
        uint8_t truncated[61] = {0};
        size_t n = 57 + origin_bytes;
        truncated[0] = (uint8_t)n;
        truncated[14] = 4; truncated[15] = OMF_VERSION;
        truncated[40] = 44; truncated[42] = 55;
        truncated[55] = OMF_REC_RELEXPR; truncated[56] = 2;
        region = NULL; region_size = 0;
        guarded = make_guarded_copy(truncated, n, &region, &region_size);
        if (!guarded) { printf("FAIL: expression boundary setup unavailable\n"); return 1; }
        f = omf_file_read_mem(guarded, n);
        if (f) { printf("FAIL: truncated RELEXPR origin accepted\n"); failures++; }
        else printf("PASS: truncated RELEXPR origin (%zu bytes) refused\n", origin_bytes);
        omf_file_free(f);
        free_guarded(region, region_size);
    }

    if (failures == 0) { printf("test_omf_entry_overread: ALL PASS\n"); return 0; }
    printf("test_omf_entry_overread: %d FAILURE(S)\n", failures);
    return 1;
}
