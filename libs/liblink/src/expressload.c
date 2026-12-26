/**
 * @file expressload.c
 * @brief ExpressLoad Format Support
 *
 * Ported from project_rosetta/linker/src/expressload.c
 * Adapted to use lib65816 APIs and liblink_ prefix.
 */

#include "liblink.h"
#include "omf_format.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <stdint.h>

/* OMF record types */
#define OMF_END         0x00
#define OMF_LCONST      0xF2

/* ExpressLoad name region is a FIXED 12 bytes by design (an ExpressLoad marker
 * byte + "ExpressL" + padding) — NOT the 10-byte LOADNAME + Pascal SEGNAME of a
 * normal segment. So DISPDATA here is OMF_FIXED_HEADER_SIZE + 12 = 56, a
 * deliberate constant, not OMF_FIXED_HEADER_SIZE + OMF_LOADNAME_LEN + 1 + namelen. */
#define EXPRESSLOAD_NAME_REGION  12
#define EXPRESSLOAD_HEADER_NAME  (OMF_FIXED_HEADER_SIZE + EXPRESSLOAD_NAME_REGION)  /* 56 */

/* Ledger LNK-06.  The OMF name region is LOADNAME (10 bytes) + SEGNAME (a
 * Pascal string: one length byte then the characters), so its size depends on
 * the NAME.  Every size computation in this file used the constant
 * EXPRESSLOAD_HEADER_NAME (44+12), which was only ever right for a one-character
 * name -- so BYTECNT, the index offsets and DISPDATA all disagreed with what was
 * written, and a segment-walking reader desynced at the first boundary.
 *
 * One function, so the writer and the size calculations cannot drift. */
#define EL_HDR_NAME "~ExpressLoad"

static uint32_t el_name_region(const char *segname) {
    size_t nl = segname ? strlen(segname) : 0;
    if (nl > 255) nl = 255;
    return (uint32_t)(OMF_FIXED_HEADER_SIZE + 10 + 1 + nl);
}

/* Full body-segment on-disk size: header+name + LCONST(5)+data + RelocDict + END(1). */
static uint32_t el_body_file_size(const liblink_express_entry_t *entry) {
    return el_name_region(entry->segname) + 5 + entry->file_size +
           entry->reloc_dict_len + 1;
}

/* Apple ExpressloadSeg LCONST (HET): SegCount is stored as N-1.
 * Layout: RefNum:u16, PathnameOffset:u16, SegCount:u16,
 *         HET_Entry[N]{SegOffset:u16, SegFlags:u16, SegHandle:u32},
 *         SegConversion[N]:u16,
 *         SegHeaderEntry[N](58) + Pascal SEGNAME each.
 * SegOffset is relative to the HET_Entry itself. */
#define EL_SEGHEADER_SIZE 58

static uint32_t el_segname_len(const char *segname) {
    size_t nl = segname ? strlen(segname) : 0;
    if (nl > 255) nl = 255;
    return (uint32_t)nl;
}

static uint32_t el_index_payload_size(const liblink_expressload_t *el) {
    uint32_t n = el->segment_count;
    uint32_t sz = 6u + 8u * n + 2u * n;
    for (uint32_t i = 0; i < n; i++) {
        sz += EL_SEGHEADER_SIZE + 1u + el_segname_len(el->entries[i].segname);
    }
    return sz;
}



/*===========================================================================
 * Helper Functions
 *===========================================================================*/

static void write_u8(FILE *f, uint8_t val) {
    fputc(val, f);
}

static void write_u16(FILE *f, uint16_t val) {
    fputc(val & 0xFF, f);
    fputc((val >> 8) & 0xFF, f);
}

static void write_u32(FILE *f, uint32_t val) {
    fputc(val & 0xFF, f);
    fputc((val >> 8) & 0xFF, f);
    fputc((val >> 16) & 0xFF, f);
    fputc((val >> 24) & 0xFF, f);
}

/*===========================================================================
 * Creation and Management
 *===========================================================================*/

liblink_expressload_t* liblink_expressload_create(void) {
    liblink_expressload_t *el = calloc(1, sizeof(liblink_expressload_t));
    if (!el) return NULL;

    el->segment_count = 0;
    el->entries = NULL;
    el->total_size = 0;
    el->index_size = 0;

    return el;
}

void liblink_expressload_free(liblink_expressload_t *el) {
    if (!el) return;

    for (uint32_t i = 0; i < el->segment_count; i++) {
        if (el->entries[i].data) {
            free(el->entries[i].data);
        }
        if (el->entries[i].reloc_dict) {
            free(el->entries[i].reloc_dict);
        }
    }

    free(el->entries);
    free(el);
}

bool liblink_expressload_add_segment(
    liblink_expressload_t *el,
    const char *segname,
    uint16_t kind,
    uint32_t load_addr,
    const uint8_t *data,
    uint32_t data_size
) {
    if (!el || !data) return false;

    /* Allocate or reallocate entries */
    if (el->segment_count == 0) {
        el->entries = malloc(sizeof(liblink_express_entry_t) * 8);
        if (!el->entries) return false;
    } else if ((el->segment_count & (el->segment_count - 1)) == 0 && el->segment_count >= 8) {
        liblink_express_entry_t *new_entries = realloc(
            el->entries,
            sizeof(liblink_express_entry_t) * el->segment_count * 2
        );
        if (!new_entries) return false;
        el->entries = new_entries;
    }

    liblink_express_entry_t *entry = &el->entries[el->segment_count];
    memset(entry, 0, sizeof(liblink_express_entry_t));

    if (segname) {
        strncpy(entry->segname, segname, 255);
        entry->segname[255] = '\0';
    } else {
        snprintf(entry->segname, 255, "Segment%u", el->segment_count);
    }

    entry->data = malloc(data_size);
    if (!entry->data) return false;
    memcpy(entry->data, data, data_size);

    entry->file_size = data_size;
    entry->mem_size = data_size;
    entry->kind = kind;
    if (el->segment_count + 1 > UINT16_MAX) {
        free(entry->data);
        return false;
    }
    entry->segment_num = (uint16_t)(el->segment_count + 2); /* body segs: index is OMF seg 1 */
    entry->load_address = load_addr;
    entry->file_offset = 0;

    el->segment_count++;
    el->total_size += data_size;

    return true;
}

uint32_t liblink_expressload_calculate_size(const liblink_expressload_t *el) {
    if (!el) return 0;

    uint32_t header_size = el_name_region(EL_HDR_NAME);
    uint32_t index_data_size = el_index_payload_size(el);
    uint32_t lconst_header = 5;
    header_size += lconst_header + index_data_size + 1;

    uint32_t body_size = 0;
    for (uint32_t i = 0; i < el->segment_count; i++) {
        body_size += el_body_file_size(&el->entries[i]);
    }

    return header_size + body_size;
}

/*===========================================================================
 * Generation from Link Map
 *===========================================================================*/

liblink_expressload_t* liblink_expressload_from_map(
    const liblink_map_t *map,
    const liblink_symbol_table_t *symbols,
    const liblink_expressload_config_t *config
) {
    if (!map || !config) return NULL;

    (void)symbols;  /* For future symbol export */

    liblink_expressload_t *el = liblink_expressload_create();
    if (!el) return NULL;

    if (config->merge_segments) {
        /* Size the merge buffer from the actual segment data lengths.
         * map->total_size is the sum of segment LENGTH (memory) sizes, which
         * can be SMALLER than the copied data_len for forward-compat
         * unknown-record bodies (e.g. WOZIX_META) — sizing from it overflowed
         * the heap from untrusted input. */
        uint32_t total_size = 0;
        for (size_t i = 0; i < map->count; i++)
            total_size += (uint32_t)map->placements[i].segment->data_len;
        uint8_t *merged_data = malloc(total_size ? total_size : 1);
        if (!merged_data) {
            liblink_expressload_free(el);
            return NULL;
        }

        uint32_t offset = 0;
        for (size_t i = 0; i < map->count; i++) {
            const liblink_placement_t *place = &map->placements[i];
            if (offset + place->segment->data_len > total_size) break; /* defensive */
            memcpy(merged_data + offset, place->segment->data,
                   place->segment->data_len);
            offset += (uint32_t)place->segment->data_len;
        }

        if (!liblink_expressload_add_segment(
            el,
            "MERGED",
            LIBLINK_KIND_CODE | LIBLINK_KIND_DATA,
            config->base_address,
            merged_data,
            total_size
        )) {
            free(merged_data);
            liblink_expressload_free(el);
            return NULL;
        }

        free(merged_data);
    } else {
        for (size_t i = 0; i < map->count; i++) {
            const liblink_placement_t *place = &map->placements[i];
            liblink_segment_t *seg = place->segment;

            const char *segname = config->preserve_names ? seg->seg_name : NULL;

            if (!liblink_expressload_add_segment(
                el,
                segname,
                seg->kind,
                place->base_address,
                seg->data,
                (uint32_t)seg->data_len
            )) {
                liblink_expressload_free(el);
                return NULL;
            }
        }
    }

    return el;
}

/*===========================================================================
 * File Writing
 *===========================================================================*/

bool liblink_expressload_write_header(FILE *f, const liblink_expressload_t *el) {
    if (!f || !el) return false;

    uint32_t n = el->segment_count;
    uint32_t index_data_size = el_index_payload_size(el);
    uint32_t lconst_size = 5 + index_data_size;
    uint32_t bytecnt = el_name_region(EL_HDR_NAME) + lconst_size + 1;

    /* OMF header for ~ExpressLoad index segment (SEGNUM 1, KIND DATA|dynamic). */
    write_u32(f, bytecnt);
    write_u32(f, 0);                /* RESSPC */
    write_u32(f, index_data_size);  /* LENGTH */
    write_u8(f, 0);
    write_u8(f, 0);
    write_u8(f, 4);
    write_u8(f, 2);
    write_u32(f, 0);                /* BANKSIZE */
    write_u16(f, LIBLINK_KIND_DATA | 0x8000);  /* KIND */
    write_u16(f, 0);
    write_u32(f, 0);                /* ORG */
    write_u32(f, 0);                /* ALIGNMENT */
    write_u8(f, 0);
    write_u8(f, 0);
    write_u16(f, 1);                /* SEGNUM = 1 (ExpressLoad index) */
    write_u32(f, 0);                /* ENTRY */
    {
        static const char hdr_name[] = EL_HDR_NAME;
        const size_t hdr_len = sizeof(hdr_name) - 1;
        write_u16(f, OMF_FIXED_HEADER_SIZE);
        write_u16(f, (uint16_t)(OMF_FIXED_HEADER_SIZE + 10 + 1 + hdr_len));
        /* LNK-31: LOADNAME is zero in a load file, as MPW LinkIIGS writes it
         * (Apple's Applesoft.rel, Installer.Load). */
        for (int k = 0; k < 10; k++) write_u8(f, 0);
        write_u8(f, (uint8_t)hdr_len);
        fwrite(hdr_name, 1, hdr_len, f);
    }

    write_u8(f, OMF_LCONST);
    write_u32(f, index_data_size);

    /* ---- ExpressloadSeg / HET payload (Apple Loader.Equates) ---- */
    write_u16(f, 0);                         /* RefNum */
    write_u16(f, 0);                         /* PathnameOffset (none) */
    write_u16(f, n == 0 ? 0 : (uint16_t)(n - 1)); /* SegCount stored as N-1 */

    /* Precompute header absolute offsets within the LCONST payload. */
    uint32_t het_end = 6 + 8 * n;
    uint32_t headers_start = het_end + 2 * n;
    uint32_t *hdr_abs = NULL;
    if (n > 0) {
        hdr_abs = (uint32_t *)calloc(n, sizeof(uint32_t));
        if (!hdr_abs) return false;
    }
    uint32_t cursor = headers_start;
    for (uint32_t i = 0; i < n; i++) {
        hdr_abs[i] = cursor;
        cursor += EL_SEGHEADER_SIZE + 1 + el_segname_len(el->entries[i].segname);
    }

    /* HET_Entry[N] */
    for (uint32_t i = 0; i < n; i++) {
        uint32_t eoff = 6 + i * 8;
        uint16_t seg_off = (uint16_t)(hdr_abs[i] - eoff);
        write_u16(f, seg_off);   /* SegOffset relative to this HET_Entry */
        write_u16(f, 0);         /* SegFlags (runtime fills in-memory bit) */
        write_u32(f, 0);         /* SegHandle */
    }

    /* SegConversion[N] = OMF segment numbers (body starts at 2) */
    for (uint32_t i = 0; i < n; i++) {
        write_u16(f, el->entries[i].segment_num ? el->entries[i].segment_num
                                                 : (uint16_t)(i + 2));
    }

    /* File offsets of body LCONST payloads / reloc dicts */
    uint32_t file_off = bytecnt;
    for (uint32_t i = 0; i < n; i++) {
        const liblink_express_entry_t *entry = &el->entries[i];
        uint32_t name_reg = el_name_region(entry->segname);
        uint32_t lconst_mark = file_off + name_reg + 5; /* after F2 + len */
        uint32_t lconst_len = entry->file_size;
        uint32_t reloc_mark = 0;
        uint32_t reloc_len = entry->reloc_dict_len;
        if (reloc_len > 0) {
            reloc_mark = lconst_mark + lconst_len;
        }

        /* SegHeaderEntry (58 bytes) + Pascal name */
        write_u32(f, lconst_mark);
        write_u32(f, lconst_len);
        write_u32(f, reloc_mark);
        write_u32(f, reloc_len);
        write_u8(f, 0);             /* reserved */
        write_u8(f, 0);             /* LabLen */
        write_u8(f, 4);             /* NumLen */
        write_u8(f, 2);             /* Version */
        write_u32(f, liblink_load_banksize(entry->kind, 0x10000));   /* BankSize (LNK-42) */
        write_u16(f, entry->kind);  /* Kind */
        write_u16(f, 0);            /* reserved */
        write_u32(f, entry->load_address); /* Org */
        write_u32(f, entry->align); /* Align (LNK-49: APPLEDISK5.25 $100) */
        write_u8(f, 0);             /* NumSex */
        write_u8(f, 0);             /* reserved */
        write_u16(f, entry->segment_num ? entry->segment_num : (uint16_t)(i + 2));
        write_u32(f, 0);            /* Entry */
        write_u16(f, OMF_FIXED_HEADER_SIZE); /* DispName */
        write_u32(f, 0);            /* RelocDict_Hndl */
        for (int k = 0; k < 8; k++) write_u8(f, 0); /* reserved */

        uint32_t nl = el_segname_len(entry->segname);
        write_u8(f, (uint8_t)nl);
        if (nl) fwrite(entry->segname, 1, nl, f);

        file_off += el_body_file_size(entry);
    }

    free(hdr_abs);

    write_u8(f, OMF_END);
    return true;
}

bool liblink_expressload_write_body(FILE *f, const liblink_expressload_t *el) {
    if (!f || !el) return false;

    for (uint32_t i = 0; i < el->segment_count; i++) {
        const liblink_express_entry_t *entry = &el->entries[i];
        /* BYTECNT is the FULL OMF block size: 44-byte header + 12-byte name
         * region (DISPNAME=44, DISPDATA=56) + 5-byte LCONST header + data +
         * 1-byte END.  The previous value (5 + file_size + 1) omitted the
         * 56-byte header+name, so any segment-walking loader desynced after
         * the first block — and since this is the first segment, the file was
         * unparseable from its very first boundary. */
        uint32_t bytecnt = el_body_file_size(entry);

        /* OMF header */
        write_u32(f, bytecnt);
        write_u32(f, entry->resspc);        /* RESSPC (preserve ORCA/omf) */
        write_u32(f, entry->mem_size);  /* LENGTH */
        write_u8(f, 0);
        write_u8(f, 0);
        write_u8(f, 4);
        write_u8(f, 2);
        /* Apple System.Disk TOOL016/018 body segs: BANKSIZE=$10000, ALIGN=0,
         * KIND without forced dynamic ($8000). Index stays DATA|dynamic. */
        write_u32(f, liblink_load_banksize(entry->kind, 0x10000));   /* BANKSIZE (LNK-42) */
        write_u16(f, entry->kind);      /* KIND (do not force dynamic) */
        write_u16(f, 0);
        write_u32(f, entry->load_address);
        write_u32(f, entry->align);     /* ALIGNMENT (LNK-49) */
        write_u8(f, 0);
        write_u8(f, 0);
        write_u16(f, entry->segment_num);
        write_u32(f, 0);
        /* Ledger LNK-06: LOADNAME (10, space-padded) then SEGNAME as a PASCAL
         * string, with DISPDATA computed from the real name length.  Writing a
         * bare 10-byte name plus two zeroes left the segment nameless
         * (`dumpiigs` showed name="") and put the body one byte before the
         * offset the header declared. */
        {
            size_t nl = strlen(entry->segname);
            if (nl > 255) nl = 255;
            write_u16(f, OMF_FIXED_HEADER_SIZE);                 /* DISPNAME */
            write_u16(f, (uint16_t)(OMF_FIXED_HEADER_SIZE + 10 + 1 + nl));
            for (int k = 0; k < 10; k++) write_u8(f, 0);         /* LOADNAME: zero (LNK-31) */
            write_u8(f, (uint8_t)nl);                            /* SEGNAME len */
            if (nl) fwrite(entry->segname, 1, nl, f);
        }

        /* LCONST with data */
        write_u8(f, OMF_LCONST);
        write_u32(f, entry->file_size);
        fwrite(entry->data, 1, entry->file_size, f);

        /* RelocDict: Apple ExpressLoad keeps reloc records after LCONST
         * (Process_Reloc walks them like a load-file body). */
        if (entry->reloc_dict && entry->reloc_dict_len > 0) {
            fwrite(entry->reloc_dict, 1, entry->reloc_dict_len, f);
        }

        /* END */
        write_u8(f, OMF_END);
    }

    return true;
}

bool liblink_expressload_write_file(const char *filename, const liblink_expressload_t *el) {
    if (!filename || !el) return false;

    FILE *f = fopen(filename, "wb");
    if (!f) {
        fprintf(stderr, "Error: Cannot open '%s' for writing\n", filename);
        return false;
    }

    bool success = true;
    if (!liblink_expressload_write_header(f, el)) {
        fprintf(stderr, "Error: Failed to write ExpressLoad header\n");
        success = false;
    }

    if (success && !liblink_expressload_write_body(f, el)) {
        fprintf(stderr, "Error: Failed to write ExpressLoad body\n");
        success = false;
    }

    fclose(f);
    return success;
}


bool liblink_expressload_set_reloc_dict(
    liblink_expressload_t *el,
    uint32_t segment_index,
    const uint8_t *dict,
    uint32_t dict_len
) {
    if (!el || segment_index >= el->segment_count) return false;
    liblink_express_entry_t *entry = &el->entries[segment_index];
    if (entry->reloc_dict) {
        free(entry->reloc_dict);
        entry->reloc_dict = NULL;
        entry->reloc_dict_len = 0;
    }
    if (dict_len == 0 || !dict) {
        return true;
    }
    entry->reloc_dict = malloc(dict_len);
    if (!entry->reloc_dict) return false;
    memcpy(entry->reloc_dict, dict, dict_len);
    entry->reloc_dict_len = dict_len;
    return true;
}
bool liblink_expressload_set_mem_meta(
    liblink_expressload_t *el,
    uint32_t segment_index,
    uint32_t mem_size,
    uint32_t resspc
) {
    if (!el || segment_index >= el->segment_count) return false;
    liblink_express_entry_t *entry = &el->entries[segment_index];
    if (mem_size != 0) {
        if (mem_size < entry->file_size) return false;
        entry->mem_size = mem_size;
    }
    entry->resspc = resspc;
    return true;
}


/*===========================================================================
 * Validation
 *===========================================================================*/

bool liblink_expressload_validate(const liblink_expressload_t *el) {
    if (!el) {
        fprintf(stderr, "Error: NULL ExpressLoad structure\n");
        return false;
    }

    if (el->segment_count == 0) {
        fprintf(stderr, "Error: No segments in ExpressLoad\n");
        return false;
    }

    for (uint32_t i = 0; i < el->segment_count; i++) {
        const liblink_express_entry_t *entry = &el->entries[i];

        if (!entry->data) {
            fprintf(stderr, "Error: Segment %u has NULL data\n", i);
            return false;
        }

        if (entry->file_size == 0) {
            fprintf(stderr, "Error: Segment %u has zero size\n", i);
            return false;
        }

        if (entry->mem_size < entry->file_size) {
            fprintf(stderr, "Error: Segment %u mem_size < file_size\n", i);
            return false;
        }
    }

    return true;
}

void liblink_expressload_print(const liblink_expressload_t *el, bool verbose) {
    if (!el) {
        printf("NULL ExpressLoad\n");
        return;
    }

    printf("ExpressLoad Index:\n");
    printf("  Segments: %u\n", el->segment_count);
    printf("  Total size: %u bytes\n", el->total_size);
    printf("  Index size: %u bytes\n", el_index_payload_size(el));
    printf("  File size: %u bytes\n", liblink_expressload_calculate_size(el));

    if (verbose) {
        printf("\n  Segments:\n");
        for (uint32_t i = 0; i < el->segment_count; i++) {
            const liblink_express_entry_t *entry = &el->entries[i];
            printf("    [%u] %-12s  KIND=$%04X  Load=$%06X  Size=%u\n",
                   entry->segment_num,
                   entry->segname,
                   entry->kind,
                   entry->load_address,
                   entry->file_size);
        }
    }
}

/*===========================================================================
 * Helpers
 *===========================================================================*/

uint32_t liblink_expressload_get_segment_offset(
    const liblink_expressload_t *el,
    uint32_t segment_index
) {
    if (!el || segment_index >= el->segment_count) {
        return 0;
    }
    return el->entries[segment_index].file_offset;
}

liblink_express_entry_t* liblink_expressload_find_segment(
    const liblink_expressload_t *el,
    const char *segname
) {
    if (!el || !segname) return NULL;

    for (uint32_t i = 0; i < el->segment_count; i++) {
        if (strcmp(el->entries[i].segname, segname) == 0) {
            return &el->entries[i];
        }
    }

    return NULL;
}
