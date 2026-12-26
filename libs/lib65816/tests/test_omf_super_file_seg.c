/* OMF-SUPER file/seg semantics (Apple Loader Relocation.a Do_SUPER).
 *
 * Types 2..13 encode FILE number (type-1); target segment is patch byte[2],
 * offset is patch word[0]. Types 14..25 encode seg=type-13 file=1 size=2.
 * Types 26..37 encode seg=type-25 file=1 size=2 shift=-16.
 *
 * Fail-before / pass-after: a pre-fix decoder treated type-1 as segment and
 * the 3 patch bytes as a 24-bit offset.
 */
#include "lib65816_omf.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failed, tested;

static void put16(uint8_t *p, unsigned v) { p[0]=(uint8_t)v; p[1]=(uint8_t)(v>>8); }
static void put32(uint8_t *p, unsigned v) { put16(p, v); put16(p+2, v>>16); }
static unsigned get16(const uint8_t *p) { return p[0] | (unsigned)p[1] << 8; }

static void expect(int cond, const char *msg) {
    tested++;
    if (!cond) { printf("FAIL: %s\n", msg); failed++; }
}

/* Build a minimal v2 segment: header + LCONST(data) + SUPER + END. */
static omf_file_t *read_super_seg(const uint8_t *data, size_t dlen,
                                  uint8_t super_type,
                                  const uint8_t *page_list, size_t plen) {
    size_t super_payload = 1 + plen; /* type + page list */
    size_t body = 5 + dlen + 5 + super_payload + 1; /* LCONST + SUPER + END */
    size_t total = 55 + body;
    uint8_t *buf = (uint8_t*)calloc(1, total);
    if (!buf) return NULL;
    put32(buf, (unsigned)total);
    put32(buf + 8, (unsigned)(total - 55)); /* spare as body-ish; bytecnt below */
    buf[14] = 4; buf[15] = 2;
    put32(buf + 16, 0x10000);
    put16(buf + 34, 1);
    put16(buf + 40, 44);
    put16(buf + 42, 55);
    memset(buf + 44, ' ', 10); buf[54] = 0;
    put32(buf, (unsigned)total);
    put32(buf + 8, (unsigned)body); /* bytecnt = body length after header */

    size_t p = 55;
    buf[p++] = 0xF2; put32(buf + p, (unsigned)dlen); p += 4;
    memcpy(buf + p, data, dlen); p += dlen;
    buf[p++] = 0xF7; put32(buf + p, (unsigned)super_payload); p += 4;
    buf[p++] = super_type;
    memcpy(buf + p, page_list, plen); p += plen;
    buf[p++] = 0x00; /* END */

    omf_file_t *omf = omf_file_read_mem(buf, total);
    free(buf);
    return omf;
}

/* Apply one interseg like Apple: resolved = base[file][seg] + offset, write size bytes. */
static void apply_interseg(uint8_t *img, const omf_interseg_t *is,
                           const uint32_t *bases /* [file*16 + seg] */, int files) {
    (void)files;
    uint32_t base = bases[(is->file_num) * 16 + (is->seg_num & 0xF)];
    uint32_t val = base + is->seg_offset;
    int8_t sh = (int8_t)is->shift;
    if (sh > 0) val <<= sh;
    else if (sh < 0) val >>= -sh;
    for (uint8_t i = 0; i < is->size; i++)
        img[is->offset + i] = (uint8_t)(val >> (8 * i));
}

static void test_type2_file1_multi_seg(void) {
    /* Eight 3-byte sites: file=1 (type $02), alternating segs 2 and 5. */
    uint8_t data[64];
    memset(data, 0x11, sizeof(data));
    uint32_t offs[8] = {0,4,8,12,16,20,24,28};
    uint16_t segs[8] = {2,5,2,5,2,5,2,5};
    uint16_t toffs[8] = {0x10,0x20,0x30,0x40,0x50,0x60,0x70,0x80};
    for (int i = 0; i < 8; i++) {
        put16(data + offs[i], toffs[i]);
        data[offs[i] + 2] = (uint8_t)segs[i];
    }
    uint8_t page[1 + 8];
    page[0] = 8; /* count */
    for (int i = 0; i < 8; i++) page[1 + i] = (uint8_t)offs[i];

    omf_file_t *omf = read_super_seg(data, sizeof(data), 0x02, page, sizeof(page));
    expect(omf && omf->segment_count == 1, "type2: read segment");
    if (!omf) return;
    omf_segment_t *seg = &omf->segments[0];
    expect(seg->has_super_records, "type2: has_super_records");
    expect(seg->interseg_count == 8, "type2: 8 intersegs expanded");

    int ok_fields = 1;
    for (size_t i = 0; i < seg->interseg_count; i++) {
        const omf_interseg_t *is = &seg->intersegs[i];
        if (is->file_num != 1 || is->size != 3 || is->shift != 0) ok_fields = 0;
        /* Must NOT treat type-1 as segment (old bug => seg_num always 1). */
        if (is->seg_num != segs[i] || is->seg_offset != toffs[i] ||
            is->offset != offs[i]) ok_fields = 0;
    }
    expect(ok_fields, "type2: file=1, seg from patch, offset from patch word");

    /* Uncompressed equivalent: full INTERSEG fields must match SUPER decode. */
    omf_file_t *equiv = omf_file_create();
    omf_segment_t *es = omf_add_segment(equiv, "EQ", OMF_KIND_CODE);
    omf_segment_append(es, data, sizeof(data));
    for (int i = 0; i < 8; i++) {
        omf_segment_add_interseg(es, offs[i], 3, 0, segs[i], toffs[i]);
        /* file stays 1 via API default */
    }
    int match = (es->interseg_count == seg->interseg_count);
    for (size_t i = 0; match && i < seg->interseg_count; i++) {
        const omf_interseg_t *a = &seg->intersegs[i];
        const omf_interseg_t *b = &es->intersegs[i];
        if (a->file_num != b->file_num || a->seg_num != b->seg_num ||
            a->seg_offset != b->seg_offset || a->offset != b->offset ||
            a->size != b->size || a->shift != b->shift) match = 0;
    }
    expect(match, "type2: SUPER decode == uncompressed INTERSEG fields");

    /* Execute at separate segment bases; SUPER vs uncompressed must match. */
    uint32_t bases[16 * 4];
    memset(bases, 0, sizeof(bases));
    bases[1 * 16 + 2] = 0x020000;
    bases[1 * 16 + 5] = 0x050000;
    uint8_t img_s[64], img_e[64];
    memcpy(img_s, data, 64); memcpy(img_e, data, 64);
    for (size_t i = 0; i < seg->interseg_count; i++) {
        apply_interseg(img_s, &seg->intersegs[i], bases, 2);
        apply_interseg(img_e, &es->intersegs[i], bases, 2);
    }
    expect(memcmp(img_s, img_e, 64) == 0, "type2: applied image SUPER == INTERSEG");
    /* Spot-check resolved long at first site: base(seg2)+0x10 */
    expect(img_s[0] == 0x10 && img_s[1] == 0x00 && img_s[2] == 0x02,
           "type2: first patch resolved to $0210");

    omf_file_free(omf);
    omf_file_free(equiv);
}

static void test_type4_file3_external(void) {
    /* SUPER type $04 => file 3; two sites to seg 7. */
    uint8_t data[16];
    memset(data, 0, sizeof(data));
    put16(data + 0, 0xABC); data[2] = 7;
    put16(data + 4, 0x100); data[6] = 7;
    uint8_t page[3] = {2, 0, 4};
    omf_file_t *omf = read_super_seg(data, sizeof(data), 0x04, page, sizeof(page));
    expect(omf && omf->segment_count == 1, "type4: read");
    if (!omf) return;
    omf_segment_t *seg = &omf->segments[0];
    expect(seg->interseg_count == 2, "type4: 2 intersegs");
    int ok = 1;
    for (size_t i = 0; i < seg->interseg_count; i++) {
        const omf_interseg_t *is = &seg->intersegs[i];
        if (is->file_num != 3 || is->seg_num != 7 || is->size != 3) ok = 0;
    }
    expect(ok, "type4: file_num=3 (not seg), seg from patch");
    /* Old bug would have set seg_num=3 and toff with high byte 7. */
    expect(seg->intersegs[0].seg_offset == 0xABC &&
           seg->intersegs[1].seg_offset == 0x100, "type4: offsets are words");

    uint32_t bases[16 * 4];
    memset(bases, 0, sizeof(bases));
    bases[3 * 16 + 7] = 0x330000;
    uint8_t img[16];
    memcpy(img, data, 16);
    apply_interseg(img, &seg->intersegs[0], bases, 4);
    expect(img[0] == 0xBC && img[1] == 0x0A && img[2] == 0x33,
           "type4: multi-file apply at file3/seg7 base");
    omf_file_free(omf);
}

static void test_type14_and_26(void) {
    uint8_t data[8];
    memset(data, 0, sizeof(data));
    put16(data + 0, 0x55AA);
    put16(data + 2, 0x1234);
    uint8_t page[2] = {1, 0};
    omf_file_t *a = read_super_seg(data, sizeof(data), 0x0E, page, sizeof(page)); /* seg 1 */
    expect(a && a->segments[0].interseg_count == 1, "type14: one interseg");
    if (a) {
        const omf_interseg_t *is = &a->segments[0].intersegs[0];
        expect(is->file_num == 1 && is->seg_num == 1 && is->size == 2 &&
               is->shift == 0 && is->seg_offset == 0x55AA, "type14: file1 seg1 word");
        omf_file_free(a);
    }
    uint8_t page2[2] = {1, 2};
    omf_file_t *b = read_super_seg(data, sizeof(data), 0x1A, page2, sizeof(page2)); /* seg1 shift-16 */
    expect(b && b->segments[0].interseg_count == 1, "type26: one interseg");
    if (b) {
        const omf_interseg_t *is = &b->segments[0].intersegs[0];
        expect(is->file_num == 1 && is->seg_num == 1 && is->size == 2 &&
               is->shift == (uint8_t)(-16) && is->seg_offset == 0x1234 &&
               is->offset == 2, "type26: file1 seg1 shift-16");
        omf_file_free(b);
    }
}

static void test_writer_buckets_by_file(void) {
    /* Eight size=3 intersegs, file=2, various segs -> one SUPER type $03. */
    omf_file_t *omf = omf_file_create();
    omf_segment_t *seg = omf_add_segment(omf, "W", OMF_KIND_CODE);
    uint8_t code[64];
    memset(code, 0, sizeof(code));
    omf_segment_append(seg, code, sizeof(code));
    for (int i = 0; i < 8; i++) {
        omf_segment_add_interseg(seg, (uint32_t)(i * 4), 3, 0,
                                 (uint16_t)(2 + (i & 1)), (uint32_t)(0x100 + i));
        seg->intersegs[seg->interseg_count - 1].file_num = 2;
    }
    omf_write_opts_t opts = {0};
    opts.super_interseg = true;
    FILE *fp = tmpfile();
    expect(fp != NULL, "writer: tmpfile");
    expect(omf_file_write_fp_opts(omf, fp, &opts) == 0, "writer: write ok");
    long end = ftell(fp);
    expect(end > 0 && fseek(fp, 0, SEEK_SET) == 0, "writer: rewind");
    uint8_t *bytes = (uint8_t*)malloc((size_t)end);
    expect(bytes && fread(bytes, 1, (size_t)end, fp) == (size_t)end, "writer: readback");
    fclose(fp);
    int found_super03 = 0, found_bad = 0;
    if (bytes) {
        size_t p = get16(bytes + 42), n = (size_t)end;
        while (p < n && bytes[p]) {
            size_t step = omf_record_stride(bytes + p, n - p, 4, 4);
            if (!step) break;
            if (bytes[p] == OMF_REC_SUPER) {
                uint8_t st = bytes[p + 5];
                if (st == 0x03) found_super03++;
                else if (st >= 0x02 && st <= 0x0D) found_bad++;
            }
            p += step;
        }
        free(bytes);
    }
    expect(found_super03 == 1 && found_bad == 0,
           "writer: single SUPER type $03 for file=2 (not per-seg types)");

    /* Round-trip through reader */
    /* Re-write to mem via second pass using API read of freshly written file is
     * covered by found_super03; also materialize patch layout: */
    expect(seg->data[0] == 0x00 && seg->data[1] == 0x01 && seg->data[2] == 2,
           "writer: materialized [offset:2][seg:1] at first site");
    omf_file_free(omf);
}

int main(void) {
    test_type2_file1_multi_seg();
    test_type4_file3_external();
    test_type14_and_26();
    test_writer_buckets_by_file();
    printf("%d SUPER file/seg cases, %d failures\n", tested, failed);
    return failed ? 1 : 0;
}
