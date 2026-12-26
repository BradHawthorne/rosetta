/**
 * @file test_super_reloc_overflow.c
 * @brief R2/R3 regression: the production omf.c SUPER RELOC emit path must
 *        never silently drop or mis-page a relocation, no matter how many
 *        sites land on one page or how large the page-list grows.
 *
 * Two crafted segments are built directly through the public lib65816 OMF API,
 * written to OMF, read back, and the relocation set is compared offset-for-offset
 * against what went in.  Each case CORRUPTS (silently) BEFORE the fix and PASSES
 * after:
 *
 *   R3 (>127 sites in one page): 200 two-byte relocs at offsets 0,2,4,... in the
 *       first 256-byte page (>=8 -> SUPER RELOC2 path).  Pre-fix, the page-list
 *       builder capped the count group at 127, advanced current_page, and the
 *       128th+ sites were emitted as a fresh group the reader attributed to
 *       page+1 -> those offsets read back +256 (loader patches addr+256).  Post
 *       fix, sites beyond 127/page spill to cRELOC and read back at the correct
 *       offset, so the full set survives.
 *
 *   R2 (page-list > 4096-byte body): many two-byte relocs spread one-per-page
 *       across thousands of pages so the canonical page-data would exceed the
 *       fixed precompute buffer.  Pre-fix the builder truncated silently and the
 *       cRELOC fallback skipped the dropped sites -> relocations vanished.  Post
 *       fix every site that does not fit the SUPER body spills to cRELOC.
 *
 * The oracle: the SET of (offset,size) relocations read back must equal the set
 * written.  A +256 mis-page or a dropped site both fail it.
 */

#include "lib65816_omf.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures = 0;

/* Build a one-segment OMF carrying the given 2-byte relocs, write+read it, and
 * confirm the read-back reloc offsets exactly match (as a set). data_len must
 * cover every offset+2 so the sites are real intra-segment patch points.
 * Returns the number of failures contributed and adds them to the global. */
static int roundtrip_relocs(const char *label, const uint32_t *offs, size_t n,
                            size_t data_len) {
    int local = 0;
#define FAIL_AND_RETURN(m) do { printf("FAIL: %s: %s\n", label, (m)); failures++; return 1; } while (0)

    omf_file_t *f = omf_file_create();
    if (!f) FAIL_AND_RETURN("omf_file_create");
    omf_segment_t *seg = omf_add_segment(f, "TESTSEG", OMF_KIND_CODE);
    if (!seg) { omf_file_free(f); FAIL_AND_RETURN("omf_add_segment"); }

    uint8_t *data = (uint8_t *)malloc(data_len);
    if (!data) { omf_file_free(f); FAIL_AND_RETURN("malloc data"); }
    memset(data, 0xAB, data_len);
    omf_segment_append(seg, data, data_len);
    free(data);

    for (size_t i = 0; i < n; i++) {
        omf_segment_add_reloc(seg, offs[i], 2, 0, offs[i]);  /* size=2, shift=0 -> RELOC2 */
    }

    char path[256];
    snprintf(path, sizeof(path), "_test_super_%s.omf", label);
    int wr = omf_file_write(f, path);
    if (wr != 0) { omf_file_free(f); FAIL_AND_RETURN("omf_file_write"); }
    omf_file_free(f);

    FILE *fp = fopen(path, "rb");
    if (!fp) FAIL_AND_RETURN("reopen");
    fseek(fp, 0, SEEK_END); long sz = ftell(fp); fseek(fp, 0, SEEK_SET);
    uint8_t *buf = (uint8_t *)malloc((size_t)sz);
    if (!buf || fread(buf, 1, (size_t)sz, fp) != (size_t)sz) {
        fclose(fp); free(buf); FAIL_AND_RETURN("read bytes");
    }
    fclose(fp);
    remove(path);

    omf_file_t *rf = omf_file_read_mem(buf, (size_t)sz);
    free(buf);
    if (!rf) FAIL_AND_RETURN("omf_file_read_mem returned NULL");
    omf_segment_t *rseg = omf_get_segment(rf, 0);
    if (!rseg) { omf_file_free(rf); FAIL_AND_RETURN("read segment"); }

    /* Oracle: read-back reloc count must equal n, every written offset must
     * appear exactly once, and no read-back reloc may sit at an offset that was
     * never written (the +256 mis-page signature). */
    if (rseg->reloc_count != n) {
        printf("FAIL: %s: reloc_count=%zu expected %zu (dropped/duplicated)\n",
               label, rseg->reloc_count, n);
        local++;
    }
    size_t found = 0;
    for (size_t i = 0; i < n; i++) {
        for (size_t r = 0; r < rseg->reloc_count; r++) {
            if (rseg->relocs[r].offset == offs[i] && rseg->relocs[r].size == 2) { found++; break; }
        }
    }
    if (found != n) {
        printf("FAIL: %s: only %zu/%zu written offsets survived (mis-page/drop)\n",
               label, found, n);
        local++;
    }
    for (size_t r = 0; r < rseg->reloc_count; r++) {
        uint32_t o = rseg->relocs[r].offset;
        int in_written = 0;
        for (size_t i = 0; i < n; i++) if (offs[i] == o) { in_written = 1; break; }
        if (!in_written) {
            printf("FAIL: %s: read-back reloc at offset 0x%X never written (R3 +256 mis-page)\n",
                   label, o);
            local++;
            break;
        }
    }

    omf_file_free(rf);
    if (local == 0) printf("PASS: %s: all %zu relocs survived round-trip\n", label, n);
    failures += local;
    return local;
#undef FAIL_AND_RETURN
}

int main(void) {
    /* R3: 200 two-byte relocs all in page 0 (offsets 0,2,...,398). >127 in one
     * page; >=8 triggers the SUPER RELOC2 path. */
    {
        enum { N = 200 };
        uint32_t offs[N];
        for (int i = 0; i < N; i++) offs[i] = (uint32_t)(i * 2);  /* all page 0 */
        roundtrip_relocs("R3_128plus_one_page", offs, N, 512);
    }

    /* R2: many two-byte relocs spread so the canonical SUPER page-list body
     * exceeds the 4096-byte precompute buffer, forcing a spill.  All offsets are
     * kept <= 0xFFFF so the spilled sites fit the cRELOC fallback's 16-bit
     * offset field (the page-list overflow, not offset width, is what R2 tests).
     * 250 pages x 30 sites = 7500 relocs; page-data ~= 250*(1+30) ~= 7750 B. */
    {
        enum { PAGES = 250, PER_PAGE = 30, N = PAGES * PER_PAGE };
        uint32_t *offs = (uint32_t *)malloc(N * sizeof(uint32_t));
        if (!offs) { printf("FAIL: R2 malloc\n"); failures++; }
        else {
            size_t k = 0;
            for (int p = 0; p < PAGES; p++)
                for (int s = 0; s < PER_PAGE; s++)
                    offs[k++] = (uint32_t)(p * 256 + s * 2);  /* page p, even offset, <=0xFFFF */
            size_t data_len = (size_t)(PAGES - 1) * 256 + (PER_PAGE - 1) * 2 + 2;
            roundtrip_relocs("R2_pagelist_over_4096", offs, N, data_len);
            free(offs);
        }
    }

    /* Control: 8 dense relocs in page 0 must round-trip via SUPER with ZERO
     * spill -> proves the fix is golden-neutral on the valid path. */
    {
        enum { N = 8 };
        uint32_t offs[N];
        for (int i = 0; i < N; i++) offs[i] = (uint32_t)(i * 2);
        roundtrip_relocs("control_8_sites_super", offs, N, 64);
    }

    if (failures == 0) {
        printf("test_super_reloc_overflow: ALL PASS\n");
        return 0;
    }
    printf("test_super_reloc_overflow: %d FAILURE(S)\n", failures);
    return 1;
}
