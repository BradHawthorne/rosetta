#include "liblink.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fail(const char *msg) {
    fprintf(stderr, "test_omf_roundtrip: %s\n", msg);
    return 1;
}

int main(void) {
    liblink_omf_file_t *omf = liblink_omf_file_create();
    if (!omf) return fail("create file");

    liblink_segment_t *seg = liblink_omf_add_segment(omf, "CODE", LIBLINK_KIND_CODE);
    if (!seg) {
        liblink_omf_file_free(omf);
        return fail("add segment");
    }
    seg->unused = 0x0008;

    uint8_t data[8] = {0xEA, 0xEA, 0xEA, 0xEA, 0x00, 0x00, 0x00, 0x00};
    if (!liblink_segment_append(seg, data, sizeof(data))) {
        liblink_omf_file_free(omf);
        return fail("append data");
    }

    if (!liblink_segment_add_reloc(seg, 2, 0, 4, 0x1234)) {
        liblink_omf_file_free(omf);
        return fail("add reloc");
    }

    if (!liblink_segment_add_interseg(seg, 2, 0, 6, 1, 1, 0x0042)) {
        liblink_omf_file_free(omf);
        return fail("add interseg");
    }

    if (!liblink_segment_add_symbol(seg, "EXPORTED", 0x0002, true)) {
        liblink_omf_file_free(omf);
        return fail("add symbol");
    }
    if (!liblink_segment_add_entry(seg, "START", 0x0000)) {
        liblink_omf_file_free(omf);
        return fail("add entry");
    }

    char path[L_tmpnam];
    if (!tmpnam(path)) {
        liblink_omf_file_free(omf);
        return fail("tmpnam");
    }

    if (!liblink_omf_file_write(omf, path)) {
        liblink_omf_file_free(omf);
        return fail("write");
    }

    liblink_omf_file_t *read = liblink_omf_file_read(path);
    remove(path);
    liblink_omf_file_free(omf);
    if (!read) return fail("read");

    if (read->segment_count != 1) {
        liblink_omf_file_free(read);
        return fail("segment count");
    }

    liblink_segment_t *seg2 = read->segments[0];
    if (!seg2 || seg2->data_len != sizeof(data)) {
        liblink_omf_file_free(read);
        return fail("data len");
    }
    if (memcmp(seg2->data, data, sizeof(data)) != 0) {
        liblink_omf_file_free(read);
        return fail("data mismatch");
    }
    if (seg2->reloc_count != 1 || seg2->interseg_count != 1) {
        liblink_omf_file_free(read);
        return fail("reloc counts");
    }
    if (seg2->symbol_count < 2) {
        liblink_omf_file_free(read);
        return fail("symbol count");
    }
    if (seg2->unused != 0x0008) {
        liblink_omf_file_free(read);
        return fail("reserved field mismatch");
    }

    liblink_omf_file_free(read);

    /* ---- Phase 2: on-disk record-size + bank-byte-shift witnesses ----------
     * Pins the exact OMF encoding the GS/OS System Loader expects, independent
     * of the reader (which could drift in lockstep with the writer). Guards the
     * fixed bug class: the old nibble-pack (size<<4)|(shift&0x0F) made cRELOC a
     * 6-byte record and DROPPED the signed bank-byte shift ($F0 = -16), so the
     * loader patched the wrong bank ($110A). We assert the real strides
     * (cRELOC=7, cINTERSEG=8) and that shift survives as a separate byte. */
    liblink_omf_file_t *w = liblink_omf_file_create();
    if (!w) return fail("phase2 create");
    liblink_segment_t *ws = liblink_omf_add_segment(w, "CODE", LIBLINK_KIND_CODE);
    if (!ws) { liblink_omf_file_free(w); return fail("phase2 add segment"); }
    uint8_t wdata[4] = {0xEA, 0xEA, 0xEA, 0xEA};   /* no $F5/$F6 in the data */
    if (!liblink_segment_append(ws, wdata, sizeof(wdata)))
        { liblink_omf_file_free(w); return fail("phase2 append"); }
    /* exactly one bank-byte cRELOC (size=1, shift=$F0) then one cINTERSEG */
    if (!liblink_segment_add_reloc(ws, 1, 0xF0, 0x0001, 0x0002))
        { liblink_omf_file_free(w); return fail("phase2 add bank reloc"); }
    if (!liblink_segment_add_interseg(ws, 2, 0, 0x0003, 1, 1, 0x0042))
        { liblink_omf_file_free(w); return fail("phase2 add interseg"); }

    char wpath[L_tmpnam];
    if (!tmpnam(wpath)) { liblink_omf_file_free(w); return fail("phase2 tmpnam"); }
    if (!liblink_omf_file_write(w, wpath)) { liblink_omf_file_free(w); return fail("phase2 write"); }

    /* slurp the raw file */
    FILE *fp = fopen(wpath, "rb");
    if (!fp) { liblink_omf_file_free(w); remove(wpath); return fail("phase2 reopen"); }
    fseek(fp, 0, SEEK_END);
    long flen = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    if (flen < 64) { fclose(fp); liblink_omf_file_free(w); remove(wpath); return fail("phase2 file too short"); }
    uint8_t *raw = (uint8_t *)malloc((size_t)flen);
    if (!raw || fread(raw, 1, (size_t)flen, fp) != (size_t)flen)
        { free(raw); fclose(fp); liblink_omf_file_free(w); remove(wpath); return fail("phase2 read raw"); }
    fclose(fp);

    /* first segment header is at file offset 0; DISPDATA@+0x2A points to the body.
     * body layout: LCONST($F2)+len(4)+data(4) | cRELOC | cINTERSEG | END($00). */
    uint16_t dispdata = (uint16_t)(raw[0x2A] | (raw[0x2B] << 8));
    long crel = dispdata + 1 + 4 + (long)sizeof(wdata);  /* offset of the cRELOC opcode */
    int p2_ok = 1;
    if (crel + 7 + 8 >= flen)                       p2_ok = 0, fail("phase2 body bounds");
    else if (raw[crel] != 0xF5)                     p2_ok = 0, fail("phase2 expected cRELOC $F5");
    else if (raw[crel + 2] != 0xF0)                 p2_ok = 0, fail("phase2 bank-byte shift not $F0 (nibble-pack regression)");
    else if (raw[crel + 7] != 0xF6)                 p2_ok = 0, fail("phase2 cRELOC stride != 7 (next record not cINTERSEG $F6)");
    else if (raw[crel + 7 + 8] != 0x00)             p2_ok = 0, fail("phase2 cINTERSEG stride != 8 (no END after)");
    free(raw);

    /* and the bank-byte shift must survive a full read back */
    liblink_omf_file_t *wr = liblink_omf_file_read(wpath);
    remove(wpath);
    liblink_omf_file_free(w);
    if (!wr) { return fail("phase2 reread"); }
    if (wr->segment_count != 1 || wr->segments[0]->reloc_count != 1
        || wr->segments[0]->relocs[0].shift != 0xF0) {
        liblink_omf_file_free(wr);
        return fail("phase2 bank-byte shift not preserved on read");
    }
    liblink_omf_file_free(wr);
    if (!p2_ok) return 1;

    return 0;
}
