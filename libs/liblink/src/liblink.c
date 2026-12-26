/**
 * @file liblink.c
 * @brief liblink Library Core - Initialization and Error Handling
 */

#include "liblink.h"
#include "omf_format.h"
#include "lib65816_omf_records.h"  /* S-CODEC: unified record-descriptor table */
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <string.h>

/* R1 hardening: validate a RELOC/INTERSEG/SUPER patch site on READ so a crafted
 * .omf with an offset near 0xFFFFFFFF cannot survive into the linker apply pass.
 * The check is done in size_t (64-bit on LP64/LLP64) so "offset + size" cannot
 * wrap below data_len.  Because OMF emits all DATA records before relocation
 * records, seg->data_len is final at reloc-read time, so a valid intra-segment
 * site always satisfies offset <= data_len && size <= data_len-offset; only a
 * genuinely-corrupt (wild) offset is rejected -> golden-neutral on valid input. */
static inline bool ll_reloc_site_in_bounds(uint32_t offset, uint8_t size,
                                           size_t data_len) {
    size_t off = (size_t)offset;
    if (off > data_len) return false;
    return (data_len - off) >= (size_t)size;
}

/*===========================================================================
 * Version
 *===========================================================================*/

static const char *version_string = "1.1.0";

const char* liblink_version(void) {
    return version_string;
}

uint32_t liblink_version_num(void) {
    return (LIBLINK_VERSION_MAJOR << 16) |
           (LIBLINK_VERSION_MINOR << 8) |
           LIBLINK_VERSION_PATCH;
}

/*===========================================================================
 * Library State
 *===========================================================================*/

static int init_count = 0;
static char error_buffer[1024] = {0};
static bool has_error_flag = false;

/*===========================================================================
 * Initialization
 *===========================================================================*/

int liblink_init(void) {
    if (init_count == 0) {
        /* Clear error state */
        error_buffer[0] = '\0';
        has_error_flag = false;
    }
    init_count++;
    return 0;
}

void liblink_shutdown(void) {
    if (init_count > 0) {
        init_count--;
    }
    if (init_count == 0) {
        /* Clean up any global state */
        error_buffer[0] = '\0';
        has_error_flag = false;
    }
}

/*===========================================================================
 * Error Handling
 *===========================================================================*/

const char* liblink_get_error(void) {
    return has_error_flag ? error_buffer : NULL;
}

void liblink_set_error(const char *fmt, ...) {
    if (!fmt) {
        error_buffer[0] = '\0';
        has_error_flag = false;
        return;
    }

    va_list args;
    va_start(args, fmt);
    vsnprintf(error_buffer, sizeof(error_buffer), fmt, args);
    va_end(args);

    has_error_flag = true;
}

void liblink_clear_error(void) {
    error_buffer[0] = '\0';
    has_error_flag = false;
}

/*===========================================================================
 * Symbol Table Implementation
 *===========================================================================*/

liblink_symbol_table_t *liblink_symbol_table_create(void) {
    liblink_symbol_table_t *table = calloc(1, sizeof(liblink_symbol_table_t));
    if (!table) return NULL;
    table->capacity = 64;
    table->entries = calloc(table->capacity, sizeof(liblink_symbol_entry_t));
    if (!table->entries) {
        free(table);
        return NULL;
    }
    return table;
}

void liblink_symbol_table_free(liblink_symbol_table_t *table) {
    if (!table) return;
    for (size_t i = 0; i < table->count; i++) {
        free(table->entries[i].name);
    }
    free(table->entries);
    free(table);
}

bool liblink_symbol_table_add(liblink_symbol_table_t *table, const char *name, uint32_t value,
                              uint16_t segment, liblink_symbol_type_t type) {
    if (!table || !name) return false;

    if (table->count >= table->capacity) {
        size_t new_cap = table->capacity * 2;
        liblink_symbol_entry_t *new_entries = realloc(table->entries,
                                              new_cap * sizeof(liblink_symbol_entry_t));
        if (!new_entries) return false;
        table->entries = new_entries;
        table->capacity = new_cap;
    }

    liblink_symbol_entry_t *entry = &table->entries[table->count];
    entry->name = liblink_strdup(name);
    if (!entry->name) return false;
    entry->value = value;
    entry->segment = segment;
    entry->type = type;
    entry->is_weak = false;
    table->count++;
    return true;
}

liblink_symbol_entry_t *liblink_symbol_table_find(const liblink_symbol_table_t *table, const char *name) {
    if (!table || !name) return NULL;
    for (size_t i = 0; i < table->count; i++) {
        if (strcmp(table->entries[i].name, name) == 0) {
            return &table->entries[i];
        }
    }
    return NULL;
}

/*===========================================================================
 * OMF File Implementation
 *===========================================================================*/

liblink_omf_file_t *liblink_omf_file_create(void) {
    liblink_omf_file_t *file = calloc(1, sizeof(liblink_omf_file_t));
    if (!file) return NULL;
    file->segment_capacity = 8;
    file->segments = calloc(file->segment_capacity, sizeof(liblink_segment_t*));
    if (!file->segments) {
        free(file);
        return NULL;
    }
    return file;
}

void liblink_omf_file_free(liblink_omf_file_t *file) {
    if (!file) return;
    for (size_t i = 0; i < file->segment_count; i++) {
        liblink_segment_t *seg = file->segments[i];
        if (seg) {
            free(seg->data);
            free(seg->records);
            free(seg->symbols);
            free(seg->relocs);
            free(seg->intersegs);
            free(seg->extern_refs);
            free(seg->expr_refs);
            free(seg->usings);
            free(seg->error);
            free(seg);
        }
    }
    free(file->segments);
    free(file->filename);
    free(file);
}

/*===========================================================================
 * S-CODEC: liblink-READ record dispatch.
 *
 * Each fixed-opcode body of parse_segment()'s record loop is extracted VERBATIM
 * into a static handler keyed by opcode and routed through the SAME unified
 * lib65816 record-descriptor table (the single opcode/name source). On entry
 * the opcode byte is already consumed (ctx->pos points PAST it, matching the
 * original `uint8_t rec = body[pos++]`). A handler returns true to continue the
 * loop, false to break it; on a parse error it sets ctx->parse_ok=false (exactly
 * as the original `parse_ok = false; break;`). The CONST range (0x01-0xDF), END
 * (0x00) and the unknown/default record stay inline (not single-opcode cells).
 *===========================================================================*/

typedef struct {
    liblink_segment_t *seg;
    const uint8_t     *body;
    size_t             body_len;
    size_t             pos;        /* in/out; already past the opcode byte */
    uint8_t            rec;        /* the opcode just consumed */
    bool               parse_ok;   /* out: false on a parse error */
    size_t             sym_tail;   /* L65-04: 4 = format layout, 5 = house */
    bool               standard_entry;
} liblink_read_ctx_t;

static bool ll_lconst(liblink_read_ctx_t *c) {
    liblink_segment_t *seg = c->seg; const uint8_t *body = c->body;
    size_t body_len = c->body_len, pos = c->pos;
    /* LCONST record: 4-byte length followed by data */
    if (pos + 4 > body_len) { c->parse_ok = false; c->pos = pos; return false; }
    uint32_t count = liblink_read_u32_le(body + pos);
    pos += 4;
    if (pos + count > body_len) { c->parse_ok = false; c->pos = pos; return false; }
    if (seg->data_len + count > seg->data_capacity) {
        size_t new_cap = seg->data_capacity * 2;
        while (new_cap < seg->data_len + count) new_cap *= 2;
        uint8_t *new_data = realloc(seg->data, new_cap);
        if (!new_data) { c->parse_ok = false; c->pos = pos; return false; }
        seg->data = new_data;
        seg->data_capacity = new_cap;
    }
    memcpy(seg->data + seg->data_len, body + pos, count);
    seg->data_len += count;
    pos += count;
    c->pos = pos; return true;
}

static bool ll_creloc(liblink_read_ctx_t *c) {
    liblink_segment_t *seg = c->seg; const uint8_t *body = c->body;
    size_t body_len = c->body_len, pos = c->pos;
    /* cRELOC ($F5): Bytes(1) Shift(1) Offset(2) Value(2) — size + shift SEPARATE bytes. */
    if (pos + 6 > body_len) { c->parse_ok = false; c->pos = pos; return false; }
    uint8_t rsize = body[pos++];
    uint8_t rshift = body[pos++];
    uint16_t offset = liblink_read_u16_le(body + pos);
    pos += 2;
    uint16_t value = liblink_read_u16_le(body + pos);
    pos += 2;
    /* Ledger LNK-08: $F5 had no bounds check at all, so a patched offset of
     * $FFFF in a 25-byte segment linked with rc=0 and was RE-EMITTED with the
     * bogus offset -- the GS/OS loader would then write past the segment. */
    if (!ll_reloc_site_in_bounds(offset, rsize, seg->data_len)) {
        fprintf(stderr, "liblink: warning: cRELOC ($F5) patch offset 0x%X size %u "
                "exceeds segment data length %zu in segment '%s' -> dropped\n",
                offset, (unsigned)rsize, seg->data_len, seg->seg_name);
        seg->dropped_relocs++;
        c->pos = pos; return true;
    }
    if (seg->reloc_count >= seg->reloc_capacity) {
        size_t new_cap = seg->reloc_capacity * 2;
        liblink_reloc_t *new_relocs = realloc(seg->relocs, new_cap * sizeof(liblink_reloc_t));
        if (!new_relocs) { c->parse_ok = false; c->pos = pos; return false; }
        seg->relocs = new_relocs;
        seg->reloc_capacity = new_cap;
    }
    liblink_reloc_t *r = &seg->relocs[seg->reloc_count++];
    r->size = rsize;
    r->shift = rshift;
    r->offset = offset;
    r->value = value;
    c->pos = pos; return true;
}

static bool ll_cinterseg(liblink_read_ctx_t *c) {
    liblink_segment_t *seg = c->seg; const uint8_t *body = c->body;
    size_t body_len = c->body_len, pos = c->pos;
    /* cINTERSEG ($F6): Bytes(1) Shift(1) Offset(2) SegNum(1) SegOffset(2). */
    if (pos + 7 > body_len) { c->parse_ok = false; c->pos = pos; return false; }
    uint8_t isize = body[pos++];
    uint8_t ishift = body[pos++];
    uint16_t offset = liblink_read_u16_le(body + pos);
    pos += 2;
    uint8_t seg_num = body[pos++];
    uint16_t target_offset = liblink_read_u16_le(body + pos);
    pos += 2;
    /* Ledger LNK-08: same gap as $F5. */
    if (!ll_reloc_site_in_bounds(offset, isize, seg->data_len)) {
        fprintf(stderr, "liblink: warning: cINTERSEG ($F6) patch offset 0x%X size %u "
                "exceeds segment data length %zu in segment '%s' -> dropped\n",
                offset, (unsigned)isize, seg->data_len, seg->seg_name);
        seg->dropped_relocs++;
        c->pos = pos; return true;
    }
    if (seg->interseg_count >= seg->interseg_capacity) {
        size_t new_cap = seg->interseg_capacity * 2;
        liblink_interseg_t *new_is = realloc(seg->intersegs, new_cap * sizeof(liblink_interseg_t));
        if (!new_is) { c->parse_ok = false; c->pos = pos; return false; }
        seg->intersegs = new_is;
        seg->interseg_capacity = new_cap;
    }
    liblink_interseg_t *is = &seg->intersegs[seg->interseg_count++];
    is->size = isize;
    is->shift = ishift;
    is->offset = offset;
    is->file_num = 1; /* cINTERSEG implicitly targets the current load file */
    is->seg_num = seg_num;
    is->seg_offset = target_offset;
    c->pos = pos; return true;
}

static bool ll_global_entry(liblink_read_ctx_t *c) {
    liblink_segment_t *seg = c->seg; const uint8_t *body = c->body;
    size_t body_len = c->body_len, pos = c->pos;
    uint8_t rec = c->rec;
    char name[LIBLINK_MAX_SYMBOL_NAME];
    uint32_t value;
    bool is_private = false;
    uint16_t lenattr = 0;            /* LNK-73 */
    uint8_t typeattr = 0;
    if (rec == 0xF4) {
        omf_rec_t entry;
        size_t n = omf_entry_decode(body + pos - 1, body_len - pos + 1,
                                    c->standard_entry, &entry);
        if (!n) { c->parse_ok = false; return false; }
        memcpy(name, entry.name, (size_t)entry.name_len + 1);
        value = entry.value;
        pos += n - 1;
    } else {
    if (pos >= body_len) { c->parse_ok = false; c->pos = pos; return false; }
    uint8_t sym_name_len = body[pos++];
    size_t record_tail = c->sym_tail;
    if (pos + sym_name_len + record_tail > body_len) { c->parse_ok = false; c->pos = pos; return false; }
    memcpy(name, body + pos, sym_name_len);
    name[sym_name_len] = '\0';
    pos += sym_name_len;
    /* Ledger L65-03/L65-04.  Two layouts follow the name:
     *   format : length(2) type(1) private(1)   -- address is the POSITION
     *   house  : type(1)   private(1) value(3)  -- address is the field
     * The type is an ASCII letter, so its POSITION says which one this is.
     * ENTRY has its own decoder above. */
    /* LNK-26: the private flag follows the type byte in both layouts. */
    if (c->sym_tail == 3) {          /* L65-19: OMF v1 -- length(1) type(1) private(1) */
        value = (uint32_t)seg->data_len;
        is_private = body[pos + 2] != 0;
        lenattr = body[pos];         /* LNK-73 */
        typeattr = body[pos + 1];
        pos += 3;
    } else if (c->sym_tail == 4) {
        value = (uint32_t)seg->data_len;   /* the record's own position */
        is_private = body[pos + 3] != 0;
        lenattr = (uint16_t)(body[pos] | (body[pos + 1] << 8));   /* LNK-73 */
        typeattr = body[pos + 2];
        pos += 4;
    } else {
        is_private = body[pos + 1] != 0;
        typeattr = body[pos];        /* LNK-73 */
        pos += 2; /* skip type/flags */
        value = liblink_read_u24_le(body + pos);
        pos += 3;
    }
    }

    if (rec == 0xF4 && (seg->kind & 0x1F) != LIBLINK_KIND_LIBDICT) {
        for (size_t i = 0; i < seg->symbol_count; i++) {
            liblink_omf_symbol_t *prior = &seg->symbols[i];
            if (!strcmp(prior->name, name) && prior->value == value &&
                !prior->is_absolute && !prior->is_entry) {
                prior->exported = true;
                c->pos = pos;
                return true;
            }
        }
    }
    if (seg->symbol_count >= seg->symbol_capacity) {
        size_t new_cap = seg->symbol_capacity * 2;
        liblink_omf_symbol_t *new_syms = realloc(seg->symbols, new_cap * sizeof(liblink_omf_symbol_t));
        if (!new_syms) { c->parse_ok = false; c->pos = pos; return false; }
        seg->symbols = new_syms;
        seg->symbol_capacity = new_cap;
    }
    liblink_omf_symbol_t *sym = &seg->symbols[seg->symbol_count++];
    memset(sym, 0, sizeof(*sym));
    liblink_strcpy(sym->name, name, LIBLINK_MAX_SYMBOL_NAME);
    sym->value = value;
    sym->is_entry = rec == 0xF4 && (seg->kind & 0x1F) == LIBLINK_KIND_LIBDICT;
    sym->exported = !sym->is_entry;
    sym->is_private = is_private;
    sym->length_attr = lenattr;      /* LNK-73 */
    sym->type_attr = typeattr;
    c->pos = pos; return true;
}

static bool ll_reloc(liblink_read_ctx_t *c) {
    liblink_segment_t *seg = c->seg; const uint8_t *body = c->body;
    size_t body_len = c->body_len, pos = c->pos;
    /* Full RELOC: size(1) + shift(1) + offset(4) + value(4) = 10 bytes */
    if (pos + 10 > body_len) { c->parse_ok = false; c->pos = pos; return false; }
    uint8_t reloc_size = body[pos++];
    uint8_t shift = body[pos++];
    uint32_t offset = liblink_read_u32_le(body + pos);
    pos += 4;
    uint32_t value = liblink_read_u32_le(body + pos);
    pos += 4;
    /* R1: reject a wild patch offset before it reaches the linker apply site. */
    if (!ll_reloc_site_in_bounds(offset, reloc_size, seg->data_len)) {
        fprintf(stderr, "liblink: warning: RELOC ($E2) patch offset 0x%X size %u "
                "exceeds segment data length %zu in segment '%s' -> dropped\n",
                offset, (unsigned)reloc_size, seg->data_len, seg->seg_name);
        seg->dropped_relocs++;          /* LNK-08: a dropped patch must reach the exit code */
        c->pos = pos; return true;
    }
    if (seg->reloc_count >= seg->reloc_capacity) {
        size_t new_cap = seg->reloc_capacity * 2;
        liblink_reloc_t *new_relocs = realloc(seg->relocs, new_cap * sizeof(liblink_reloc_t));
        if (!new_relocs) { c->parse_ok = false; c->pos = pos; return false; }
        seg->relocs = new_relocs;
        seg->reloc_capacity = new_cap;
    }
    liblink_reloc_t *r = &seg->relocs[seg->reloc_count++];
    r->size = reloc_size;
    r->shift = shift;
    r->offset = offset;
    r->value = value;
    c->pos = pos; return true;
}

static bool ll_interseg(liblink_read_ctx_t *c) {
    liblink_segment_t *seg = c->seg; const uint8_t *body = c->body;
    size_t body_len = c->body_len, pos = c->pos;
    /* Full INTERSEG: size(1) + shift(1) + offset(4) + file(2) + seg(2) + target_offset(4) = 14 bytes */
    if (pos + 14 > body_len) { c->parse_ok = false; c->pos = pos; return false; }
    uint8_t interseg_size = body[pos++];
    uint8_t shift = body[pos++];
    uint32_t offset = liblink_read_u32_le(body + pos);
    pos += 4;
    uint16_t file_num = liblink_read_u16_le(body + pos);
    pos += 2;
    uint16_t target_seg = liblink_read_u16_le(body + pos);
    pos += 2;
    uint32_t target_offset = liblink_read_u32_le(body + pos);
    pos += 4;
    /* R1: reject a wild patch offset (size_t bounds, no uint32 wrap). */
    if (!ll_reloc_site_in_bounds(offset, interseg_size, seg->data_len)) {
        fprintf(stderr, "liblink: warning: INTERSEG ($E3) patch offset 0x%X size %u "
                "exceeds segment data length %zu in segment '%s' -> dropped\n",
                offset, (unsigned)interseg_size, seg->data_len, seg->seg_name);
        seg->dropped_relocs++;          /* LNK-08 */
        c->pos = pos; return true;
    }
    if (seg->interseg_count >= seg->interseg_capacity) {
        size_t new_cap = seg->interseg_capacity * 2;
        liblink_interseg_t *new_is = realloc(seg->intersegs, new_cap * sizeof(liblink_interseg_t));
        if (!new_is) { c->parse_ok = false; c->pos = pos; return false; }
        seg->intersegs = new_is;
        seg->interseg_capacity = new_cap;
    }
    liblink_interseg_t *is = &seg->intersegs[seg->interseg_count++];
    is->size = interseg_size;
    is->shift = shift;
    is->offset = offset;
    is->file_num = file_num;
    is->seg_num = target_seg;
    is->seg_offset = target_offset;
    c->pos = pos; return true;
}

static bool ll_super(liblink_read_ctx_t *c) {
    liblink_segment_t *seg = c->seg; const uint8_t *body = c->body;
    size_t body_len = c->body_len, pos = c->pos;
    bool parse_ok = c->parse_ok;
    /* SUPER record: 4-byte length + body */
    if (pos + 4 > body_len) { c->parse_ok = false; c->pos = pos; return false; }
    uint32_t super_len = liblink_read_u32_le(body + pos);
    pos += 4;
    if (super_len < 1 || pos + super_len > body_len) { c->parse_ok = false; c->pos = pos; return false; }
    uint8_t super_type = body[pos++];
    uint32_t page = 0;
    size_t super_end = pos + (super_len - 1);
    while (pos < super_end) {
        uint8_t count = body[pos++];
        if (count & 0x80) {
            page += (count & 0x7F);
        } else {
            /* Apple Do_SUPER / ExpressLoad: count byte N means N+1 offsets (N=0 => one site). */
            for (int i = 0; i <= count && pos < super_end; i++) {
                uint8_t off = body[pos++];
                uint32_t abs_offset = (page * 256) + off;
                if (super_type == 0x00 || super_type == 0x01) {
                    /* SUPER RELOC2/RELOC3 */
                    /* Ledger LNK-08: an out-of-range site used to be RECORDED
                     * with value 0 rather than rejected. */
                    if (!ll_reloc_site_in_bounds(abs_offset,
                                                 (super_type == 0x00) ? 2 : 3,
                                                 seg->data_len)) {
                        fprintf(stderr, "liblink: warning: SUPER ($F7) reloc offset 0x%X "
                                "exceeds segment data length %zu in segment '%s' -> dropped\n",
                                abs_offset, seg->data_len, seg->seg_name);
                        seg->dropped_relocs++;
                        continue;
                    }
                    if (seg->reloc_count >= seg->reloc_capacity) {
                        size_t new_cap = seg->reloc_capacity * 2;
                        liblink_reloc_t *nr = realloc(seg->relocs, new_cap * sizeof(liblink_reloc_t));
                        if (!nr) { parse_ok = false; break; }
                        seg->relocs = nr;
                        seg->reloc_capacity = new_cap;
                    }
                    liblink_reloc_t *r = &seg->relocs[seg->reloc_count++];
                    r->size = (super_type == 0x00) ? 2 : 3;
                    r->shift = 0;
                    r->offset = abs_offset;
                    /* SUPER records don't store values; the patch value has
                     * to be read back out of the code data.
                     *
                     * Ledger LNK-12.  What is stored there is the ABSOLUTE
                     * address the assembler resolved, not an intra-segment
                     * offset -- those differ by the segment's own ORG, and the
                     * comment here used to claim they were the same thing.
                     * That is true only for a segment ORG'd at 0, which is why
                     * it survived: every test in the tree links segments based
                     * at 0.  Apple's SERIAL firmware is `ORG $FF0000`, and
                     * there the linker computed
                     *     seg_addr + value = $FF0000 + $FF05DE = $1FE05DE
                     * which truncates to $FE05DE -- a long operand pointing one
                     * whole BANK below its target, silently, in 26 places.
                     *
                     * Subtract the origin so what is stored is the offset the
                     * replacement semantics expect.  For an ORG-0 segment this
                     * subtracts nothing and no output moves. */
                    if (abs_offset + r->size <= seg->data_len) {
                        uint32_t stored = (r->size == 2)
                            ? liblink_read_u16_le(seg->data + abs_offset)
                            : liblink_read_u24_le(seg->data + abs_offset);
                        uint32_t org_bias = (r->size == 2)
                            ? (seg->org & 0xFFFFu)
                            : (seg->org & 0xFFFFFFu);
                        r->value = stored - org_bias;
                    } else {
                        r->value = 0;
                    }
                } else if (super_type >= 0x02 && super_type <= 0x25) {
                    /* SUPER INTERSEG variants */
                    /* Ledger LNK-08: the size depends on the variant, and the
                     * narrowest is 2 bytes -- checking against 2 here rejects
                     * every genuinely wild offset without needing the variant
                     * decode below to run first. */
                    if (!ll_reloc_site_in_bounds(abs_offset, 2, seg->data_len)) {
                        fprintf(stderr, "liblink: warning: SUPER ($F7) interseg offset 0x%X "
                                "exceeds segment data length %zu in segment '%s' -> dropped\n",
                                abs_offset, seg->data_len, seg->seg_name);
                        seg->dropped_relocs++;
                        continue;
                    }
                    if (seg->interseg_count >= seg->interseg_capacity) {
                        size_t new_cap = seg->interseg_capacity * 2;
                        liblink_interseg_t *ni = realloc(seg->intersegs, new_cap * sizeof(liblink_interseg_t));
                        if (!ni) { parse_ok = false; break; }
                        seg->intersegs = ni;
                        seg->interseg_capacity = new_cap;
                    }
                    liblink_interseg_t *is = &seg->intersegs[seg->interseg_count++];
                    memset(is, 0, sizeof(*is));
                    is->offset = abs_offset;
                    if (super_type >= 0x02 && super_type <= 0x0D) {
                        /* Apple Loader Do_SUPER: file = type-1; seg in patch[2];
                         * offset = patch word[0]; size=3 shift=0. */
                        is->file_num = (uint16_t)(super_type - 0x01);
                        is->size = 3; is->shift = 0;
                        if (abs_offset + 3 <= seg->data_len) {
                            is->seg_offset = liblink_read_u16_le(seg->data + abs_offset);
                            is->seg_num = seg->data[abs_offset + 2];
                        }
                    } else if (super_type >= 0x0E && super_type <= 0x19) {
                        is->file_num = 1;
                        is->seg_num = super_type - 0x0D;
                        is->size = 2; is->shift = 0;
                        if (abs_offset + 2 <= seg->data_len)
                            is->seg_offset = liblink_read_u16_le(seg->data + abs_offset);
                    } else {
                        /* SUPER INTERSEG $1A-$25: file=1, seg=type-25, size=2,
                         * shift=-16 (0xF0). */
                        is->file_num = 1;
                        is->seg_num = super_type - 0x19;
                        is->size = 2; is->shift = (uint8_t)(-16);
                        if (abs_offset + 2 <= seg->data_len)
                            is->seg_offset = liblink_read_u16_le(seg->data + abs_offset);
                    }
                }
            }
            if (!parse_ok) break;
            page++;
        }
    }
    pos = super_end;
    c->pos = pos; c->parse_ok = parse_ok;
    /* VERBATIM control flow: the original 0xF7 branch never breaks the OUTER
     * record loop — even when an inner realloc fails (parse_ok=false) it sets
     * pos=super_end and falls through to the next outer iteration; parse_ok is
     * consumed only by the post-loop cleanup. So ALWAYS return true (continue);
     * c->parse_ok carries the flag for that post-loop check. */
    return true;
}

static bool ll_local(liblink_read_ctx_t *c) {
    liblink_segment_t *seg = c->seg; const uint8_t *body = c->body;
    size_t body_len = c->body_len, pos = c->pos;
    /* LOCAL symbol: same format as GLOBAL */
    if (pos >= body_len) { c->parse_ok = false; c->pos = pos; return false; }
    uint8_t sym_name_len = body[pos++];
    if (pos + sym_name_len + (c->sym_tail == 3 ? 3u : 5u) > body_len) { c->parse_ok = false; c->pos = pos; return false; }
    char name[LIBLINK_MAX_SYMBOL_NAME];
    memcpy(name, body + pos, sym_name_len);
    name[sym_name_len] = '\0';
    pos += sym_name_len;
    /* Ledger L65-03/L65-04: same two layouts as GLOBAL, and the same
     * per-segment probe decides which.  This handler kept its own copy of the
     * house stride, so ORCA's `signalCommon` -- whose locals are `type='A'
     * priv=1` in the format layout -- desynchronised the linker one byte in
     * and cost the segment its symbols. */
    uint32_t value;
    bool is_private;                 /* LNK-72: the private flag follows the type */
    uint16_t lenattr = 0;            /* LNK-73 */
    uint8_t typeattr = 0;
    if (c->sym_tail == 3) {          /* L65-19: OMF v1 -- length(1) type(1) private(1) */
        value = (uint32_t)seg->data_len;
        is_private = body[pos + 2] != 0;
        lenattr = body[pos];         /* LNK-73 */
        typeattr = body[pos + 1];
        pos += 3;
    } else if (c->sym_tail == 4) {
        value = (uint32_t)seg->data_len;   /* the record's own position */
        is_private = body[pos + 3] != 0;
        lenattr = (uint16_t)(body[pos] | (body[pos + 1] << 8));   /* LNK-73 */
        typeattr = body[pos + 2];
        pos += 4;
    } else {
        is_private = body[pos + 1] != 0;
        typeattr = body[pos];        /* LNK-73 */
        pos += 2; /* skip type/flags */
        value = liblink_read_u24_le(body + pos);
        pos += 3;
    }
    if (seg->symbol_count >= seg->symbol_capacity) {
        size_t new_cap = seg->symbol_capacity * 2;
        liblink_omf_symbol_t *new_syms = realloc(seg->symbols, new_cap * sizeof(liblink_omf_symbol_t));
        if (!new_syms) { c->parse_ok = false; c->pos = pos; return false; }
        seg->symbols = new_syms;
        seg->symbol_capacity = new_cap;
    }
    liblink_omf_symbol_t *sym = &seg->symbols[seg->symbol_count++];
    memset(sym, 0, sizeof(*sym));
    liblink_strcpy(sym->name, name, LIBLINK_MAX_SYMBOL_NAME);
    sym->value = value;
    sym->exported = false;
    sym->is_entry = false;
    sym->is_private = is_private;
    sym->is_local = true;            /* LNK-72 */
    sym->length_attr = lenattr;      /* LNK-73 */
    sym->type_attr = typeattr;
    c->pos = pos; return true;
}

static bool ll_ds(liblink_read_ctx_t *c) {
    liblink_segment_t *seg = c->seg; const uint8_t *body = c->body;
    size_t body_len = c->body_len, pos = c->pos;
    /* DS: 4-byte count of zero bytes to reserve */
    if (pos + 4 > body_len) { c->parse_ok = false; c->pos = pos; return false; }
    uint32_t count = liblink_read_u32_le(body + pos);
    pos += 4;
    /* Extend data with zeros */
    if (seg->data_len + count > seg->data_capacity) {
        size_t new_cap = seg->data_capacity * 2;
        while (new_cap < seg->data_len + count) new_cap *= 2;
        uint8_t *new_data = realloc(seg->data, new_cap);
        if (!new_data) { c->parse_ok = false; c->pos = pos; return false; }
        seg->data = new_data;
        seg->data_capacity = new_cap;
    }
    memset(seg->data + seg->data_len, 0, count);
    seg->data_len += count;
    c->pos = pos; return true;
}

static bool ll_align(liblink_read_ctx_t *c) {
    liblink_segment_t *seg = c->seg; const uint8_t *body = c->body;
    size_t body_len = c->body_len, pos = c->pos;
    /* ALIGN: 4-byte alignment value */
    if (pos + 4 > body_len) { c->parse_ok = false; c->pos = pos; return false; }
    uint32_t align_val = liblink_read_u32_le(body + pos);
    pos += 4;
    /* Pad data to alignment boundary */
    if (align_val > 0) {
        size_t remainder = seg->data_len % align_val;
        if (remainder > 0) {
            size_t pad = align_val - remainder;
            if (seg->data_len + pad > seg->data_capacity) {
                size_t new_cap = seg->data_capacity * 2;
                while (new_cap < seg->data_len + pad) new_cap *= 2;
                uint8_t *new_data = realloc(seg->data, new_cap);
                if (!new_data) { c->parse_ok = false; c->pos = pos; return false; }
                seg->data = new_data;
                seg->data_capacity = new_cap;
            }
            memset(seg->data + seg->data_len, 0, pad);
            seg->data_len += pad;
        }
    }
    c->pos = pos; return true;
}

static bool ll_expr(liblink_read_ctx_t *c) {
    liblink_segment_t *seg = c->seg; const uint8_t *body = c->body;
    size_t body_len = c->body_len, pos = c->pos;
    uint8_t rec = c->rec;
    /* EXPR/ZEXPR/BEXPR/RELEXPR.  Ledger L65-01: the SPEC framing is
     * `numbytes(1) <expr> $00`, where numbytes is the count of bytes to patch
     * and the record ends at the expression's own terminator.  The house
     * framing below -- `length(1) op_size(1) <expr>` -- is what Rosetta's own
     * writer emitted, and reading every object that way is why a foreign
     * object desynchronises (DMP-01's 104 aborts).  Discriminate first. */
    if (pos >= body_len) { c->parse_ok = false; c->pos = pos; return false; }
    if (rec != 0xEB || !omf_expr_is_legacy_extern(body + pos, body_len - pos)) {
        uint8_t numbytes = body[pos++];
        if (numbytes < 1 || numbytes > 4) { c->parse_ok = false; c->pos = pos; return false; }
        uint32_t origin = 0;
        /* Ledger L65-06: RELEXPR carries an ORIGIN between the byte count and
         * the expression.  Reading it AS the expression stopped four bytes in
         * and desynchronised SILENTLY -- no abort, no fallback, the walk just
         * resumed on a plausible byte.  ORCALib's `fscanf` has
         *     EE | 02 | 02 00 00 00 | 83 06 '~scanf'
         * -- two bytes to patch, origin 2, then the label reference. */
        if (rec == 0xEE) {
            if (body_len - pos < 4) { c->parse_ok = false; c->pos = pos; return false; }
            origin = liblink_read_u32_le(body + pos);
            pos += 4;
        }
        size_t span = omf_expr_span(body + pos, body_len - pos, 4, 0);
        if (span == 0) { c->parse_ok = false; c->pos = pos; return false; }
        char xname[256], xname2[256];
        uint32_t xoff = 0;
        uint8_t xshift = 0;
        if (omf_expr_decode_extern(body + pos, span, xname, sizeof(xname),
                                   xname2, sizeof(xname2), &xoff, &xshift) &&
            xoff == 0 && xname2[0] == '\0' && rec == 0xEB) {
            /* Ledger L65-04: the patch site is this record's position, and the
             * record occupies the bytes it patches -- so append them. */
            liblink_segment_add_extern_ref(seg, numbytes, xshift,
                                           (uint32_t)seg->data_len, xname);
            pos += span;
            for (uint8_t k = 0; k < numbytes; k++) {
                if (seg->data_len >= seg->data_capacity) {
                    size_t new_cap = seg->data_capacity * 2;
                    uint8_t *new_data = realloc(seg->data, new_cap);
                    if (!new_data) { c->parse_ok = false; c->pos = pos; return false; }
                    seg->data = new_data;
                    seg->data_capacity = new_cap;
                }
                seg->data[seg->data_len++] = 0;
            }
            c->pos = pos;
            return true;
        }
        uint32_t patch_off = (uint32_t)seg->data_len;
        if (!liblink_segment_add_expr_ref(seg, patch_off, numbytes, rec,
                                         body + pos, span)) {
            c->parse_ok = false; c->pos = pos; return false;
        }
        seg->expr_refs[seg->expr_ref_count - 1].origin = origin;
        pos += span;
        for (uint8_t k = 0; k < numbytes; k++) {
            if (seg->data_len >= seg->data_capacity) {
                size_t new_cap = seg->data_capacity * 2;
                uint8_t *new_data = realloc(seg->data, new_cap);
                if (!new_data) { c->parse_ok = false; c->pos = pos; return false; }
                seg->data = new_data;
                seg->data_capacity = new_cap;
            }
            seg->data[seg->data_len++] = 0;
        }
        c->pos = pos;
        return true;
    }
    uint8_t length = body[pos++];
    if (length < 1 || pos >= body_len) { c->parse_ok = false; c->pos = pos; return false; }
    uint8_t op_size = body[pos++];
    size_t expr_data_len = (size_t)(length - 1);
    if (pos + expr_data_len > body_len) { c->parse_ok = false; c->pos = pos; return false; }
    /* Check for custom extern ref format: op_size=0, first byte=0x83 */
    if (op_size == 0 && expr_data_len >= 8 && body[pos] == 0x83) {
        uint8_t shift = body[pos + 1];
        uint32_t ref_offset = liblink_read_u32_le(body + pos + 2);
        uint8_t ref_size = body[pos + 6];
        uint8_t name_len = body[pos + 7];
        if (8 + (size_t)name_len <= expr_data_len) {
            char name[256];
            size_t nlen = name_len < 255 ? name_len : 255;
            memcpy(name, body + pos + 8, nlen);
            name[nlen] = '\0';
            liblink_segment_add_extern_ref(seg, ref_size, shift, ref_offset, name);
        }
    } else {
        /* I-EXPR (ledger LNK-67: always; ROSETTA_EVAL_EXPR=0 is gone): record a
         * deferred expression patch site +
         * emit op_size placeholder bytes as the patch target. The actual
         * evaluation happens in the linker's process_relocations() apply pass
         * (it needs symbol addresses that are not known at read time), which
         * writes the value over these placeholder zeros or reports a located
         * error for an expression it cannot evaluate. */
        uint32_t patch_off = (uint32_t)seg->data_len;
        liblink_segment_add_expr_ref(seg, patch_off, op_size, rec,
                                     body + pos, expr_data_len);
        for (uint8_t i = 0; i < op_size; i++) {
            if (seg->data_len >= seg->data_capacity) {
                size_t new_cap = seg->data_capacity * 2;
                uint8_t *new_data = realloc(seg->data, new_cap);
                if (!new_data) { c->parse_ok = false; c->pos = pos; return false; }
                seg->data = new_data;
                seg->data_capacity = new_cap;
            }
            seg->data[seg->data_len++] = 0;
        }
    }
    pos += expr_data_len;
    c->pos = pos; return true;
}

static bool ll_lexpr(liblink_read_ctx_t *c) {
    liblink_segment_t *seg = c->seg; const uint8_t *body = c->body;
    size_t body_len = c->body_len, pos = c->pos;
    /* LEXPR.  Ledger L65-01: framed like EXPR -- `numbytes(1) <expr> $00` --
     * NOT with a four-byte record length and an op_size byte.  `rd_lexpr` in
     * lib65816 and the dumper were corrected; this one was missed, and it is
     * the reader that MATTERS for linking: pointed at ORCA's own PasLib the
     * linker desynchronised inside the first `$F3` and fell back to raw data,
     * discarding the segment's relocations and symbols with only a warning and
     * a zero exit.  Rosetta never emits LEXPR, so there is no legacy shape to
     * keep readable here. */
    if (pos >= body_len) { c->parse_ok = false; c->pos = pos; return false; }
    uint8_t op_size = body[pos++];
    if (op_size < 1 || op_size > 4) { c->parse_ok = false; c->pos = pos; return false; }
    size_t expr_data_len = omf_expr_span(body + pos, body_len - pos, 4, 0);
    if (expr_data_len == 0) { c->parse_ok = false; c->pos = pos; return false; }
    uint32_t length = (uint32_t)(expr_data_len + 1);
    (void)length;
    if (pos + expr_data_len > body_len) { c->parse_ok = false; c->pos = pos; return false; }
    /* I-EXPR: defer a LEXPR ($F3) tree the same way EXPR does, provided it fits
     * the capture buffer (ledger LNK-67: always; the ROSETTA_EVAL_EXPR=0 off
     * switch is gone).  An oversized tree keeps the warn+placeholder path. */
    if (expr_data_len <= LIBLINK_MAX_EXPR_BYTES) {
        uint32_t patch_off = (uint32_t)seg->data_len;
        liblink_segment_add_expr_ref(seg, patch_off, op_size, 0xF3,
                                     body + pos, expr_data_len);
    } else {
        fprintf(stderr,
            "liblink: warning: unevaluated OMF LEXPR record ($F3, "
            "op_size=%u) in segment '%s' -> %u placeholder zero "
            "byte(s); foreign long-expression trees are NOT evaluated "
            "and output bytes will be WRONG.\n",
            (unsigned)op_size, seg->seg_name, (unsigned)op_size);
    }
    /* Emit placeholder zeros */
    for (uint8_t i = 0; i < op_size; i++) {
        if (seg->data_len >= seg->data_capacity) {
            size_t new_cap = seg->data_capacity * 2;
            uint8_t *new_data = realloc(seg->data, new_cap);
            if (!new_data) { c->parse_ok = false; c->pos = pos; return false; }
            seg->data = new_data;
            seg->data_capacity = new_cap;
        }
        seg->data[seg->data_len++] = 0;
    }
    pos += expr_data_len;
    c->pos = pos; return true;
}

static bool ll_gequ_equ(liblink_read_ctx_t *c) {
    const uint8_t *body = c->body;
    size_t body_len = c->body_len, pos = c->pos;
    /* Ledger L65-02.  The canonical layout is the one this toolchain WRITES:
     * libs/lib65816/src/omf_records.c `enc_equ_at` emits
     *
     *     opcode  namelen(1)  name  lenattr(2)  type(1)  priv(1)  EXPRESSION
     *
     * and its sibling `dec_equ_at` reads exactly that back.  All three of the
     * other readers disagreed with it, each differently:
     *
     *   dump.c and liblink.c read `type(1) priv(1) value(4)` -- so they took the
     *     two LENGTH-attribute bytes for type and priv, read the real type/priv
     *     plus two expression bytes as a value, and strode FOUR BYTES SHORT.
     *     A short stride does not fail; it resumes mid-record and reinterprets
     *     the tail of one record as the head of the next.
     *   omf.c's rd_gequ got the 2-byte attribute right, then read TYPE as a
     *     value length and `length` bytes of value -- with type 0 that is zero
     *     bytes, leaving `priv $81 value(4) $00` to be re-parsed as records.
     *
     * The value lives in an EXPRESSION, not in a fixed field, so it is walked to
     * its $00 End rather than assumed to be four bytes. */
    if (pos >= body_len) { c->parse_ok = false; c->pos = pos; return false; }
    uint8_t rec_name_len = body[pos++];
    if (pos + (size_t)rec_name_len + 4 > body_len) { c->parse_ok = false; c->pos = pos; return false; }
    /* Ledger L65-04.  This used to STRIDE the record and register nothing, which
     * was harmless only while every exported symbol arrived as `$E6`.  The object
     * writer now emits `$E7` GEQU -- the record the format provides for a global
     * whose value is given rather than positional -- so the value has to be read
     * out and the symbol registered, or the linker resolves nothing. */
    char gname[LIBLINK_MAX_SYMBOL_NAME];
    size_t gcopy = rec_name_len < LIBLINK_MAX_SYMBOL_NAME - 1
                 ? rec_name_len : LIBLINK_MAX_SYMBOL_NAME - 1;
    memcpy(gname, body + pos, gcopy);
    gname[gcopy] = '\0';
    size_t attr_len = c->sym_tail == 3 ? 1 : 2;   /* L65-19: one byte in OMF v1 (p. 494) */
    uint8_t symbol_type = body[pos + (size_t)rec_name_len + attr_len];
    uint16_t symbol_len = attr_len == 1                     /* LNK-73 */
        ? body[pos + (size_t)rec_name_len]
        : (uint16_t)(body[pos + (size_t)rec_name_len] |
                     (body[pos + (size_t)rec_name_len + 1] << 8));
    bool symbol_priv = body[pos + (size_t)rec_name_len + attr_len + 1] != 0;
    pos += (size_t)rec_name_len + attr_len + 2;   /* name + lenattr + type(1) + priv(1) */
    size_t span = omf_expr_span(body + pos, body_len - pos, 4, 0);
    omf_expr_cell_t cell;
    int status = omf_expr_fold_equate(body + pos, span, (uint32_t)c->seg->data_len, &cell);
    if (status != OMF_EXPR_OK) {
        fprintf(stderr, "liblink: error: equate '%s' in segment '%s': "
                "invalid or unsupported expression (%d); deferred symbol/attribute "
                "or shifted equates cannot be folded\n", gname, c->seg->seg_name, status);
        c->parse_ok = false; c->pos = pos; return false;
    }
    bool legacy_label = c->rec == 0xE7 && symbol_type == 'N' && span == 6 && body[pos] == 0x81;
    pos += span;

    if (c->rec == 0xE7 || c->rec == 0xF0) {
        liblink_segment_t *gseg = c->seg;
        if (gseg->symbol_count >= gseg->symbol_capacity) {
            size_t new_cap = gseg->symbol_capacity * 2;
            liblink_omf_symbol_t *ns = realloc(gseg->symbols,
                                               new_cap * sizeof(liblink_omf_symbol_t));
            if (!ns) { c->parse_ok = false; c->pos = pos; return false; }
            gseg->symbols = ns;
            gseg->symbol_capacity = new_cap;
        }
        liblink_omf_symbol_t *gsym = &gseg->symbols[gseg->symbol_count++];
        memset(gsym, 0, sizeof(*gsym));
        liblink_strcpy(gsym->name, gname, LIBLINK_MAX_SYMBOL_NAME);
        gsym->value = (uint32_t)cell.value;
        gsym->length_attr = symbol_len;   /* LNK-73 */
        gsym->type_attr = symbol_type;
        gsym->exported = true;
        gsym->is_entry = false;
        gsym->is_absolute = !cell.reloc && !legacy_label;
        if (c->rec == 0xF0) {
            /* LNK-72: an EQU is a local of its data area (ORCA Linker 2.2.0
             * symbol.asm Define; Asm65816 FKeep keeps $F0 only there). */
            gsym->exported = false;
            gsym->is_local = true;
            gsym->is_private = symbol_priv;
            gsym->is_absolute = !cell.reloc;
        }
    }
    c->pos = pos; return true;
}

/* Ledger L65-02.  $E8 MEM had NO handler at all, so the record dispatcher fell
 * through and abandoned the segment -- a foreign object containing a MEM record
 * lost everything after it.  `omf_records.c` enc_mem writes `opcode + u32`. */
static bool ll_mem(liblink_read_ctx_t *c) {
    size_t body_len = c->body_len, pos = c->pos;
    if (pos + 4 > body_len) { c->parse_ok = false; c->pos = pos; return false; }
    pos += 4;
    c->pos = pos; return true;
}

static bool ll_using_strong(liblink_read_ctx_t *c) {
    const uint8_t *body = c->body;
    size_t body_len = c->body_len, pos = c->pos;
    /* USING/STRONG: a name.  LNK-72 keeps USING's (the data areas the segment
     * uses); STRONG ($E5) is still read and ignored. */
    if (pos >= body_len) { c->parse_ok = false; c->pos = pos; return false; }
    uint8_t rec_name_len = body[pos++];
    if (pos + rec_name_len > body_len) { c->parse_ok = false; c->pos = pos; return false; }
    if (c->rec == 0xE4) {
        liblink_segment_t *seg = c->seg;
        if (seg->using_count == seg->using_capacity) {
            size_t cap = seg->using_capacity ? seg->using_capacity * 2 : 4;
            liblink_using_t *u = realloc(seg->usings, cap * sizeof(*u));
            if (!u) { c->parse_ok = false; c->pos = pos; return false; }
            seg->usings = u;
            seg->using_capacity = cap;
        }
        liblink_using_t *u = &seg->usings[seg->using_count++];
        size_t n = rec_name_len < LIBLINK_MAX_SYMBOL_NAME - 1 ? rec_name_len
                                                             : LIBLINK_MAX_SYMBOL_NAME - 1;
        memcpy(u->name, body + pos, n);
        u->name[n] = '\0';
        u->pos = (uint32_t)seg->data_len;
    }
    pos += rec_name_len;
    c->pos = pos; return true;
}

static bool ll_org(liblink_read_ctx_t *c) {
    const uint8_t *body = c->body;
    size_t body_len = c->body_len, pos = c->pos;
    /* ORG: a SIGNED DISPLACEMENT of the location counter (GS/OS Reference;
     * ORCA/Linker 2.2.0 DoOrg -> DefineDS).  Ledger LNK-24: this used to warn
     * and drop a non-zero value, so the bytes after it placed short by the
     * gap.  Positive reserves zero bytes as DS does; negative is ORCA's
     * "ORG location has been passed" and refuses the input. */
    if (pos + 4 > body_len) { c->parse_ok = false; c->pos = pos; return false; }
    int32_t disp = (int32_t)liblink_read_u32_le(body + pos);
    if (disp < 0) {
        fprintf(stderr,
            "liblink: error: OMF ORG record ($E1) in segment '%s' moves the "
            "location counter back by %ld bytes (ORG location has been passed)\n",
            c->seg->seg_name, -(long)disp);
        c->parse_ok = false; c->pos = pos; return false;
    }
    /* The DS handler reads its count at c->pos and advances past it. */
    return ll_ds(c);
}

/* File-local dispatch table: opcode -> verbatim liblink-read handler. Routed
 * through the same unified omf_record_table opcode set. Single-opcode records
 * only; CONST range / END / unknown stay inline. */
typedef bool (*liblink_read_fn)(liblink_read_ctx_t *);
static liblink_read_fn liblink_read_handler(uint8_t rec) {
    switch (rec) {
        case 0xF2: return ll_lconst;
        case 0xF5: return ll_creloc;
        case 0xF6: return ll_cinterseg;
        case 0xE6:
        case 0xF4: return ll_global_entry;
        case 0xE2: return ll_reloc;
        case 0xE3: return ll_interseg;
        case 0xF7: return ll_super;
        case 0xEF: return ll_local;
        case 0xF1: return ll_ds;
        case 0xE0: return ll_align;
        case 0xEB:
        case 0xEC:
        case 0xED:
        case 0xEE: return ll_expr;
        case 0xF3: return ll_lexpr;
        case 0xE7:
        case 0xF0: return ll_gequ_equ;
        case 0xE8: return ll_mem;      /* Ledger L65-02 */
        case 0xE4:
        case 0xE5: return ll_using_strong;
        case 0xE1: return ll_org;
        default:   return NULL;
    }
}

static liblink_segment_t *parse_segment(const uint8_t *data, size_t size) {
    if (size < OMF_MIN_SEGMENT_SIZE) return NULL;  /* header(44) + LOADNAME(10) + SEGNAME-len(1) */

    liblink_segment_t *seg = calloc(1, sizeof(liblink_segment_t));
    if (!seg) return NULL;

    /* Parse header - canonical OMF v2.1 field offsets (was a -1-shifted "lib65816" layout). */
    seg->bytecnt = liblink_read_u32_le(data + OMF_OFF_BYTECNT);
    seg->resspc = liblink_read_u32_le(data + OMF_OFF_RESSPC);
    seg->length = liblink_read_u32_le(data + OMF_OFF_LENGTH);
    /* OMF_OFF_RESERVED1 (oldKind) */
    seg->lablen = data[OMF_OFF_LABLEN];
    seg->numlen = data[OMF_OFF_NUMLEN];
    seg->version = data[OMF_OFF_VERSION];
    seg->banksize = liblink_read_u32_le(data + OMF_OFF_BANKSIZE);
    seg->kind = liblink_read_u16_le(data + OMF_OFF_KIND);
    seg->kind_attr = seg->kind;  /* Combined kind + attributes */
    seg->unused = liblink_read_u16_le(data + OMF_OFF_RESERVED2);
    seg->org = liblink_read_u32_le(data + OMF_OFF_ORG);
    seg->align = liblink_read_u32_le(data + OMF_OFF_ALIGN);
    seg->numsex = data[OMF_OFF_NUMSEX];
    /* OMF_OFF_LCBANK */
    seg->seg_num = liblink_read_u16_le(data + OMF_OFF_SEGNUM);
    seg->entry = liblink_read_u32_le(data + OMF_OFF_ENTRY);
    seg->dispname = liblink_read_u16_le(data + OMF_OFF_DISPNAME);
    seg->dispdata = liblink_read_u16_le(data + OMF_OFF_DISPDATA);

    /* Ledger L65-19: an OMF v1 segment is normalised here -- size in bytes,
     * KIND in the v2 encoding -- and marked version 2 in memory, because
     * liblink's writer emits the v2 header layout and would otherwise stamp
     * VERSION 1 on it.  The record layout is still read as v1 below. */
    uint8_t src_version = seg->version;
    if (src_version == 1) {
        uint32_t geo_size;
        uint16_t geo_kind;
        const char *geo_err;
        if (!omf_segment_geometry(data, size, &geo_size, &geo_kind, &geo_err) ||
            geo_size != size) {
            free(seg);
            return NULL;
        }
        seg->bytecnt = geo_size;
        seg->kind = geo_kind;
        seg->kind_attr = geo_kind;
        seg->version = 2;
    }
    size_t dispdata;
    size_t bytecnt = seg->bytecnt;

    /*
     * Real OMF v2.1 name region (at DISPNAME): 10-byte LOADNAME then a Pascal SEGNAME
     * (LABLEN=0). The body begins at DISPDATA.
     */
    size_t segname_off = (size_t)seg->dispname + OMF_LOADNAME_LEN;   /* SEGNAME len byte (after LOADNAME) */
    if (segname_off >= size) {
        free(seg);
        return NULL;
    }

    /* L65-20: a segment with LABLEN != 0 keeps SEGNAME in LABLEN bytes,
     * space-padded, with no length byte (APW 1.0 load files: DISPDATA =
     * DISPNAME + 10 + 10).  L65-21: in any version -- Merlin 16+ writes
     * version 2 load files so, and the GS/OS Loader reads them by LABLEN. */
    uint8_t name_lablen = seg->lablen;
    size_t name_bytes;
    if (name_lablen != 0) {
        name_bytes = omf_read_label(data + segname_off, size - segname_off, name_lablen,
                                    seg->seg_name, LIBLINK_MAX_SEGMENT_NAME);
        if (name_bytes == 0) {
            free(seg);
            return NULL;
        }
    } else {
        uint8_t raw_name_len = data[segname_off];
        uint8_t name_len = raw_name_len;
        if (name_len > 0 && segname_off + 1 + (size_t)name_len <= size) {
            /* A u8 length always fits: the buffer holds 255 chars + NUL. */
            _Static_assert(LIBLINK_MAX_SEGMENT_NAME - 1 >= 255,
                           "seg_name must hold any u8-length OMF name");
            memcpy(seg->seg_name, data + segname_off + 1, name_len);
            seg->seg_name[name_len] = '\0';
        }
        name_bytes = 1 + (size_t)raw_name_len;
    }
    /* LNK-30: LOADNAME, the 10 bytes at DISPNAME (segname_off < size above). */
    memcpy(seg->load_name, data + seg->dispname, OMF_LOADNAME_LEN);
    seg->load_name[OMF_LOADNAME_LEN] = '\0';
    for (int k = OMF_LOADNAME_LEN; k > 0
         && (seg->load_name[k - 1] == ' ' || seg->load_name[k - 1] == '\0'); k--)
        seg->load_name[k - 1] = '\0';

    /* Body starts right after the SEGNAME (DISPNAME + 10 LOADNAME + 1 len byte + name).
       Compute it from the ACTUAL name length so the reader stays robust if a producer
       writes a stale DISPDATA (which would otherwise mis-align us and silently drop the
       segment's relocation records). But a stale DISPDATA is a PRODUCER BUG, not a
       tolerable variance: the real GS/OS System Loader trusts the header DISPDATA and
       would mis-locate the body (error $1104). So we don't silently paper over it —
       flag it loudly here and let linkiigs --verify reject the load file. */
    dispdata = segname_off + name_bytes;
    /* L65-20: with a fixed-length SEGNAME the header has no slack -- a DISPDATA
     * other than DISPNAME + 10 + LABLEN means LABLEN or DISPDATA is wrong, and
     * reading the body from either guess would misread it.  Refuse. */
    if (name_lablen != 0 && (size_t)seg->dispdata != dispdata) {
        fprintf(stderr,
            "liblink: OMF segment '%s': DISPDATA %u is not DISPNAME + 10 + "
            "LABLEN %u (%zu)\n", seg->seg_name[0] ? seg->seg_name : "?",
            (unsigned)seg->dispdata, (unsigned)name_lablen, dispdata);
        free(seg);
        return NULL;
    }
    if ((size_t)seg->dispdata != dispdata) {
        seg->dispdata_stale = true;
        fprintf(stderr,
            "liblink WARN: segment '%s' header DISPDATA=%u but body offset recomputes to "
            "%zu (stale DISPDATA — GS/OS $1104 class; reject via linkiigs --verify)\n",
            seg->seg_name[0] ? seg->seg_name : "?", (unsigned)seg->dispdata, dispdata);
    }

    /* Parse body records (const/reloc) */
    if (dispdata < bytecnt) {
        size_t body_len = bytecnt - dispdata;
        if (dispdata + body_len > size) {
            free(seg);
            return NULL;
        }
        const uint8_t *body = data + dispdata;
        /* Ledger L65-04: symbol-record layout for THIS segment, decided by
         * which stride keeps the record stream landing on the segment end. */
        omf_record_layout_t record_layout;
        if (!omf_record_layout_for_version(body, body_len, 4, name_lablen, src_version,
                                           &record_layout)) {
            fprintf(stderr, "liblink: %s in segment '%s'\n", record_layout.entry_error, seg->seg_name);
            free(seg);
            return NULL;
        }
        if (record_layout.has_entry &&
            (seg->numlen != 4 || seg->lablen != 0 || seg->numsex != 0 ||
             (record_layout.standard_entry && (seg->kind & 0x1F) != LIBLINK_KIND_LIBDICT))) {
            fprintf(stderr, "liblink: ENTRY ($F4) requires a library dictionary and NUMLEN=4, LABLEN=0, NUMSEX=0; use GLOBAL for object exports\n");
            free(seg);
            return NULL;
        }
        size_t sym_tail = record_layout.sym_tail;
        /* L65-20: names are held variable-length from here on (the writer
         * emits LABLEN 0), and no record of this segment named a label. */
        seg->lablen = 0;   /* L65-21: any version */

        seg->data_len = 0;
        seg->data_capacity = 256;
        seg->data = malloc(seg->data_capacity);
        if (!seg->data) {
            free(seg);
            return NULL;
        }

        seg->reloc_capacity = 16;
        seg->relocs = calloc(seg->reloc_capacity, sizeof(liblink_reloc_t));
        seg->interseg_capacity = 16;
        seg->intersegs = calloc(seg->interseg_capacity, sizeof(liblink_interseg_t));
        seg->symbol_capacity = 16;
        seg->symbols = calloc(seg->symbol_capacity, sizeof(liblink_omf_symbol_t));
        if (!seg->relocs || !seg->intersegs || !seg->symbols) {
            free(seg->data);
            free(seg->relocs);
            free(seg->intersegs);
            free(seg->symbols);
            free(seg);
            return NULL;
        }

        size_t pos = 0;
        bool parse_ok = true;
        while (pos < body_len) {
            uint8_t rec = body[pos++];
            if (rec == 0x00) {
                break;
            } else if (rec >= 0x01 && rec <= 0xDF) {
                size_t count = rec;
                if (pos + count > body_len) { parse_ok = false; break; }
                if (seg->data_len + count > seg->data_capacity) {
                    size_t new_cap = seg->data_capacity * 2;
                    while (new_cap < seg->data_len + count) new_cap *= 2;
                    uint8_t *new_data = realloc(seg->data, new_cap);
                    if (!new_data) { parse_ok = false; break; }
                    seg->data = new_data;
                    seg->data_capacity = new_cap;
                }
                memcpy(seg->data + seg->data_len, body + pos, count);
                seg->data_len += count;
                pos += count;
            } else {
                /* S-CODEC: route every single-opcode record through the unified
                 * table dispatch. Handlers hold the VERBATIM bodies extracted
                 * above (opcode already consumed: pos is past it). Unknown /
                 * reserved opcodes fall through to the original forward-compat
                 * fallback. A handler returns false to break the loop and sets
                 * ctx.parse_ok on a parse error (exactly as the original). */
                liblink_read_fn fn = liblink_read_handler(rec);
                if (fn) {
                    size_t rec_start = pos - 1;   /* the opcode byte */
                    liblink_read_ctx_t ctx;
                    ctx.seg = seg; ctx.body = body; ctx.body_len = body_len;
                    ctx.pos = pos; ctx.rec = rec; ctx.parse_ok = parse_ok;
                    ctx.sym_tail = sym_tail;
                    ctx.standard_entry = record_layout.standard_entry;
                    bool cont = fn(&ctx);
                    /* Ledger L65-06.  Cross-check this handler's own advance
                     * against the canonical record stride.  The readers here
                     * each walk records in their own loop, and twice in one day
                     * a format fix reached two of them and not this one --
                     * silently, because a wrong stride just resumes mid-record
                     * and the fallback still exits zero.  A handler that
                     * disagrees with `omf_record_stride` is now LOUD, on every
                     * input, not only the ones a test happens to cover.  This
                     * is what found the RELEXPR origin above. */
                    if (cont && ctx.parse_ok) {
                        size_t want = omf_record_stride_ex(body + rec_start,
                                                        body_len - rec_start,
                                                        4, &record_layout);
                        if (want != 0 && ctx.pos - rec_start != want) {
                            fprintf(stderr,
                                "liblink: warning: record $%02X in segment '%s' "
                                "advanced %zu bytes but the canonical stride is "
                                "%zu -- the readers disagree (ledger L65-06)\n",
                                rec, seg->seg_name,
                                (size_t)(ctx.pos - rec_start), want);
                        }
                    }
                    pos = ctx.pos;
                    parse_ok = ctx.parse_ok;
                    if (!cont) break;
                } else {
                    /* Phase 13 — L1: unknown OMF record.  Pre-fix this
                     * silently set parse_ok=false, dropped all already-
                     * parsed RELOC/INTERSEG/symbol records, and dumped the
                     * whole segment body as raw data — visibly breaking
                     * forward-compatibility for record types like WOZIX_META.
                     * Surface the record byte and position so users can
                     * diagnose; keep the fallback (data-as-raw-bytes) so
                     * existing flows that DO want best-effort load aren't
                     * regressed, but the warning makes the silent failure
                     * mode visible. */
                    fprintf(stderr,
                        "liblink: warning: unknown OMF record $%02X at body "
                        "position %zu in segment '%s' — abandoning parsed "
                        "RELOC/INTERSEG/symbol records and treating remaining "
                        "body as raw data (forward-compat fallback)\n",
                        rec, pos - 1, seg->seg_name);
                    parse_ok = false;
                    break;
                }
            }
        }

        if (!parse_ok) {
            /* Ledger LNK-10: this fallback throws away every relocation,
             * interseg and symbol parsed so far and re-reads the record stream
             * as raw data.  Corrupting one CONST length byte gave rc=0, a
             * 253-byte output with the relocations gone, and ZERO stderr --
             * only the unknown-opcode path warned.  Say so, and record it so
             * the caller can refuse rather than ship a stripped object. */
            fprintf(stderr,
                    "liblink: warning: segment '%s': record parsing stopped at byte %zu of %zu -- falling back to raw data, discarding %zu reloc, %zu interseg and %zu symbol record(s)\n",
                    seg->seg_name, pos, body_len,
                    seg->reloc_count, seg->interseg_count, seg->symbol_count);
            seg->parse_degraded = true;
            free(seg->data);
            seg->reloc_count = 0;
            seg->interseg_count = 0;
            seg->symbol_count = 0;
            seg->data_len = body_len;
            seg->data = malloc(seg->data_len);
            if (!seg->data) {
                free(seg->relocs);
                free(seg->intersegs);
                free(seg);
                return NULL;
            }
            memcpy(seg->data, body, seg->data_len);
        }
    }

    return seg;
}

liblink_omf_file_t *liblink_omf_file_read(const char *filename) {
    if (!filename) return NULL;

    FILE *fp = fopen(filename, "rb");
    if (!fp) {
        liblink_set_error("Cannot open file: %s", filename);
        return NULL;
    }

    fseek(fp, 0, SEEK_END);
    long file_size = ftell(fp);
    fseek(fp, 0, SEEK_SET);

    if (file_size <= 0) {
        fclose(fp);
        liblink_set_error("Empty or invalid file: %s", filename);
        return NULL;
    }

    uint8_t *buffer = malloc((size_t)file_size);
    if (!buffer) {
        fclose(fp);
        liblink_set_error("Out of memory");
        return NULL;
    }

    size_t bytes_read = fread(buffer, 1, (size_t)file_size, fp);
    fclose(fp);

    if (bytes_read != (size_t)file_size) {
        free(buffer);
        liblink_set_error("Read error: %s", filename);
        return NULL;
    }

    liblink_omf_file_t *omf = liblink_omf_file_read_mem(buffer, (size_t)file_size);
    free(buffer);

    if (omf) {
        omf->filename = liblink_strdup(filename);
        /* read_mem returns a partially-parsed file on a mid-stream parse error
         * (has_error set) rather than NULL, so the accumulated segment set is
         * truncated. Surface it through the library error string so callers that
         * only check liblink_get_error() (instead of omf->has_error) still see
         * the failure and do not treat the truncated file as complete. */
        if (omf->has_error) {
            liblink_set_error("%s: %s", filename,
                              omf->error[0] ? omf->error : "OMF parse error");
        }
    }

    return omf;
}

liblink_omf_file_t *liblink_omf_file_read_mem(const uint8_t *data, size_t size) {
    if (!data || size < 48) {
        liblink_set_error("Invalid OMF data");
        return NULL;
    }

    liblink_omf_file_t *file = liblink_omf_file_create();
    if (!file) {
        liblink_set_error("Out of memory");
        return NULL;
    }

    const uint8_t *p = data;
    const uint8_t *end = data + size;

    while (p + 48 <= end) {
        /* Ledger L65-19: OMF v1 counts 512-byte blocks (ORCA/M 2.0 p. 489). */
        uint32_t bytecnt;
        {
            uint16_t geo_kind;
            const char *geo_err;
            if (!omf_segment_geometry(p, (size_t)(end - p), &bytecnt, &geo_kind, &geo_err)) {
                file->has_error = true;
                snprintf(file->error, sizeof(file->error), "%s (segment at offset %ld)",
                         geo_err, (long)(p - data));
                break;
            }
        }
        /* Ledger LNK-05: this used to `break` WITHOUT setting has_error, so a
         * truncated or corrupt object returned a silently shortened segment
         * list and the linker produced an empty program with rc=0.
         *
         * Measured: `head -c 100 org.omf > trunc.omf` (of 354 bytes) linked to a
         * 63-byte output containing only the empty `~MAIN` segment -- the whole
         * program gone, no message. A 128-byte all-zero file, a crafted
         * BYTECNT=$FFFFFFF0 and a crafted DISPNAME=$FFFF all did the same.
         *
         * A segment header that does not fit the file is not "the end of the
         * segments", it is a damaged file, and the difference has to reach the
         * caller. */
        if (bytecnt < 48 || p + bytecnt > end) {
            file->has_error = true;
            snprintf(file->error, sizeof(file->error),
                     "truncated or corrupt OMF: segment at offset %ld declares "
                     "BYTECNT %u, but only %ld bytes remain",
                     (long)(p - data), (unsigned)bytecnt, (long)(end - p));
            break;
        }

        liblink_segment_t *seg = parse_segment(p, bytecnt);
        if (!seg) {
            file->has_error = true;
            snprintf(file->error, sizeof(file->error), "Failed to parse segment");
            break;
        }

        /* Add segment to file */
        if (file->segment_count >= file->segment_capacity) {
            size_t new_cap = file->segment_capacity * 2;
            liblink_segment_t **new_segs = realloc(file->segments,
                                               new_cap * sizeof(liblink_segment_t*));
            if (!new_segs) {
                free(seg->data);
                free(seg);
                file->has_error = true;
                snprintf(file->error, sizeof(file->error), "Out of memory");
                break;
            }
            file->segments = new_segs;
            file->segment_capacity = new_cap;
        }

        file->segments[file->segment_count++] = seg;
        p += bytecnt;
    }

    /* Ledger LNK-05, the case the header check above cannot see. A file cut
     * mid-segment leaves fewer than 48 bytes after the last complete segment,
     * so the `p + 48 <= end` loop condition ends the walk normally and the
     * truncation looks like "no more segments".
     *
     * Measured: the first 100 bytes of a 147-byte object contain the whole
     * 61-byte `~MAIN` segment, so parsing "succeeded" and the linker emitted a
     * 63-byte image with the program's real segment silently absent.
     *
     * An OMF file is a sequence of segments with nothing between or after them:
     * any trailing bytes are a truncated segment. */
    if (!file->has_error && p != end) {
        file->has_error = true;
        snprintf(file->error, sizeof(file->error),
                 "truncated OMF: %ld trailing byte(s) after the last complete "
                 "segment -- the file ends mid-segment",
                 (long)(end - p));
    }

    return file;
}

/* Ledger LNK-10 test seam (default-OFF).  Every fwrite in the OMF writer went
 * unchecked, and so did the fclose, so a short write reported SUCCESS and left
 * a truncated object on disk.  A real short write is not portably reproducible,
 * so ROSETTA_LINK_WRITE_FAIL_AT=<n> makes the n-th write (0-based) fail; the
 * variable is read once per liblink_omf_file_write() call. */
static long ll_write_fail_at = -1;

static bool ll_wr(const void *p, size_t n, FILE *fp) {
    if (ll_write_fail_at == 0) { ll_write_fail_at = -1; return false; }
    if (ll_write_fail_at > 0) ll_write_fail_at--;
    return fwrite(p, 1, n, fp) == n;
}

typedef struct {
    size_t index;
    uint32_t value;
} ll_symbol_position_t;

static int ll_compare_symbol_positions(const void *a, const void *b) {
    const ll_symbol_position_t *x = a, *y = b;
    if (x->value != y->value) return x->value < y->value ? -1 : 1;
    return x->index < y->index ? -1 : x->index != y->index;
}

/* Load-file SUPER (GSOS61-44).  The System Loader adds the segment's load
 * address to the 16-bit word already stored at the patch (Do_SUPER).  cRELOC
 * instead replaces the field with (load address + record value).  Those agree
 * only when the image word IS the record value, so every site that lands in a
 * SUPER record is rewritten to that displacement.  Object files are not packed
 * here: asmiigs keeps its own threshold of 8 and its one-type preference.
 * Ledger LNK-36: MPW LinkIIGS packs even a single site.  Apple's shipped files
 * hold 54 one-site SUPER records (subtypes 1, 2, 15..19, 21, 27..31, 33) and no
 * single record a SUPER subtype could hold (TOOL015 MainTool+$146 `JML`). */
#define LL_LOAD_SUPER_MIN 1


typedef struct {
    uint8_t *p;
    size_t n;
    size_t cap;
} ll_bytes;

static bool ll_bytes_add(ll_bytes *b, const void *src, size_t n) {
    if (n == 0) return true;
    if (b->n + n > b->cap) {
        size_t nc = b->cap ? b->cap : 64;
        while (nc < b->n + n) {
            if (nc > (SIZE_MAX / 2)) return false;
            nc *= 2;
        }
        uint8_t *np = (uint8_t *)realloc(b->p, nc);
        if (!np) return false;
        b->p = np;
        b->cap = nc;
    }
    memcpy(b->p + b->n, src, n);
    b->n += n;
    return true;
}

static int ll_cmp_u32(const void *a, const void *b) {
    uint32_t x = *(const uint32_t *)a;
    uint32_t y = *(const uint32_t *)b;
    return (x > y) - (x < y);
}

static bool ll_off_dup(const uint32_t *sorted, size_t n, uint32_t off) {
    const uint32_t *found;
    size_t i;
    if (!sorted || n == 0) return false;
    found = (const uint32_t *)bsearch(&off, sorted, n, sizeof(uint32_t), ll_cmp_u32);
    if (!found) return false;
    i = (size_t)(found - sorted);
    if (i > 0 && sorted[i - 1] == off) return true;
    if (i + 1 < n && sorted[i + 1] == off) return true;
    return false;
}

static bool ll_site_fits(const uint8_t *image, size_t image_len,
                         uint32_t offset, unsigned size) {
    if (!image || size == 0) return false;
    if ((size_t)offset > image_len) return false;
    return (image_len - (size_t)offset) >= size;
}

/* Byte-identical to omf_super_emit_pagelist_tracked.  offsets are sorted
 * ascending.  A site that does not fit the one-group-per-page rule, or the
 * body's cap (sized by ll_emit_one_super to hold every site, LNK-43), stays
 * landed=false so the caller emits it individually. */
static size_t ll_super_emit_pagelist_tracked(uint8_t *body, size_t cap, size_t start,
                                             const uint32_t *offsets, size_t n,
                                             bool *landed) {
    size_t len = start;
    uint32_t current_page = 0;
    size_t i;
    for (i = 0; i < n; i++) landed[i] = false;
    for (size_t idx = 0; idx < n; idx++) {
        uint32_t page = offsets[idx] / 256;
        while (current_page < page && len < cap - 2) {
            uint32_t skip = page - current_page;
            if (skip > 127) skip = 127;
            body[len++] = (uint8_t)(0x80 | skip);
            current_page += skip;
        }
        if (current_page < page) break;
        size_t count = 1;
        while (idx + count < n &&
               offsets[idx + count] / 256 == page &&
               count < 128 &&
               len + count + 1 < cap) {
            count++;
        }
        if (len + 1 + count > cap) break;
        body[len++] = (uint8_t)(count - 1);
        for (size_t j = 0; j < count; j++) {
            body[len++] = (uint8_t)(offsets[idx + j] % 256);
            landed[idx + j] = true;
        }
        size_t next = idx + count;
        while (next < n && offsets[next] / 256 == page) {
            landed[next] = false;
            next++;
        }
        idx = next - 1;
        current_page = page + 1;
    }
    return len;
}

/* Inverse of Apple Loader Do_SUPER.  0 means this record stays individual. */
static uint8_t ll_super_interseg_subtype(uint8_t size, uint8_t shift,
                                         uint16_t file_num, uint16_t seg_num) {
    if (size == 3 && shift == 0) {
        if (file_num < 1 || file_num > 12) return 0;
        if (seg_num < 1 || seg_num > 0xFF) return 0;
        return (uint8_t)(0x01 + file_num);
    }
    if (file_num != 1) return 0;
    if (seg_num < 1 || seg_num > 12) return 0;
    if (size == 2 && shift == 0) return (uint8_t)(0x0D + seg_num);
    if (size == 2 && shift == (uint8_t)(-16)) return (uint8_t)(0x19 + seg_num);
    return 0;
}

/* Ledger LNK-43.  The body holds every site the page rule allows: the type
 * byte, one byte per site, one count byte per page group and the page skips
 * (at most one per group plus one per 127 skipped pages).  It was a 4,096-byte
 * buffer, and the sites past it became single cRELOC records; Apple's shipped
 * ATP2.ATRAM and ARCHIVER hold 4,467- and 4,127-byte SUPER bodies, and no
 * shipped segment holds a cRELOC (2,0). */
static bool ll_emit_one_super(ll_bytes *out, uint8_t type,
                              const uint32_t *offsets, size_t n, bool *landed) {
    uint8_t *body;
    size_t cap;
    uint8_t hdr[5];
    size_t plen;
    size_t landed_n = 0;
    bool ok;
    if (n < LL_LOAD_SUPER_MIN) {
        for (size_t i = 0; i < n; i++) landed[i] = false;
        return true;
    }
    cap = 16 + 3 * n + (size_t)(offsets[n - 1] >> 8) / 127;
    body = (uint8_t *)malloc(cap);
    if (!body) return false;
    body[0] = type;
    plen = ll_super_emit_pagelist_tracked(body, cap, 1, offsets, n, landed);
    for (size_t i = 0; i < n; i++) if (landed[i]) landed_n++;
    if (landed_n == 0 || plen <= 1) {
        free(body);
        return true;
    }
    hdr[0] = 0xF7;
    liblink_write_u32_le(hdr + 1, (uint32_t)plen);
    ok = ll_bytes_add(out, hdr, 5) && ll_bytes_add(out, body, plen);
    free(body);
    return ok;
}

static bool ll_emit_one_reloc(ll_bytes *out, const liblink_reloc_t *rel) {
    if (rel->offset > 0xFFFF || rel->value > 0xFFFF) {
        uint8_t rec[OMF_RELOC_FULL_SIZE];
        rec[0] = 0xE2;
        rec[1] = rel->size;
        rec[2] = rel->shift;
        liblink_write_u32_le(rec + 3, rel->offset);
        liblink_write_u32_le(rec + 7, rel->value);
        return ll_bytes_add(out, rec, OMF_RELOC_FULL_SIZE);
    }
    uint8_t rec[OMF_CRELOC_SIZE];
    rec[0] = 0xF5;
    rec[1] = (uint8_t)rel->size;
    rec[2] = (uint8_t)rel->shift;
    liblink_write_u16_le(rec + 3, (uint16_t)rel->offset);
    liblink_write_u16_le(rec + 5, (uint16_t)rel->value);
    return ll_bytes_add(out, rec, OMF_CRELOC_SIZE);
}

static bool ll_emit_one_interseg(ll_bytes *out, const liblink_interseg_t *is) {
    if (is->seg_num > 0xFF || is->offset > 0xFFFF || is->seg_offset > 0xFFFF
        || is->file_num != 1) {
        uint8_t rec[OMF_INTERSEG_FULL_SIZE];
        rec[0] = 0xE3;
        rec[1] = is->size;
        rec[2] = is->shift;
        liblink_write_u32_le(rec + 3, is->offset);
        liblink_write_u16_le(rec + 7, is->file_num);
        liblink_write_u16_le(rec + 9, is->seg_num);
        liblink_write_u32_le(rec + 11, is->seg_offset);
        return ll_bytes_add(out, rec, OMF_INTERSEG_FULL_SIZE);
    }
    uint8_t rec[OMF_CINTERSEG_SIZE];
    rec[0] = 0xF6;
    rec[1] = (uint8_t)is->size;
    rec[2] = (uint8_t)is->shift;
    liblink_write_u16_le(rec + 3, (uint16_t)is->offset);
    rec[5] = (uint8_t)is->seg_num;
    liblink_write_u16_le(rec + 6, (uint16_t)is->seg_offset);
    return ll_bytes_add(out, rec, OMF_CINTERSEG_SIZE);
}

typedef struct {
    uint32_t offset;
    size_t index;
} ll_ord;

static int ll_cmp_ord(const void *a, const void *b) {
    const ll_ord *x = (const ll_ord *)a;
    const ll_ord *y = (const ll_ord *)b;
    if (x->offset != y->offset) return x->offset < y->offset ? -1 : 1;
    if (x->index != y->index) return x->index < y->index ? -1 : 1;
    return 0;
}

static void ll_patch_u16(uint8_t *image, uint32_t offset, uint32_t value) {
    image[offset] = (uint8_t)value;
    image[offset + 1] = (uint8_t)(value >> 8);
}

static bool ll_pack_reloc_class(ll_bytes *out, uint8_t *image, size_t image_len,
                                const liblink_reloc_t *relocs, size_t reloc_count,
                                const uint32_t *dups, size_t dup_n,
                                uint8_t type, bool *packed) {
    ll_ord *ord = NULL;
    uint32_t *offsets = NULL;
    bool *landed = NULL;
    size_t n = 0;
    bool ok = true;
    if (reloc_count == 0) return true;
    ord = (ll_ord *)malloc(reloc_count * sizeof(ll_ord));
    if (!ord) return false;
    for (size_t i = 0; i < reloc_count; i++) {
        const liblink_reloc_t *r = &relocs[i];
        uint8_t want = 0;
        if (r->shift != 0 || r->offset > 0xFFFF || r->value > 0xFFFF) continue;
        if (r->size == 2) want = 0x00;
        else if (r->size == 3) want = 0x01;
        /* LNK-32: a 4-byte site whose value fits 16 bits is RELOC3, as MPW
         * LinkIIGS packs a tool's `DC.L label` dispatch table (TOOL028): the
         * loader patches 3 bytes and the fourth stays the 0 written below. */
        else if (r->size == 4) want = 0x01;
        else continue;
        if (want != type) continue;
        if (!ll_site_fits(image, image_len, r->offset, r->size)) continue;
        if (ll_off_dup(dups, dup_n, r->offset)) continue;
        ord[n].offset = r->offset;
        ord[n].index = i;
        n++;
    }
    if (n < LL_LOAD_SUPER_MIN) goto done;
    qsort(ord, n, sizeof(ll_ord), ll_cmp_ord);
    offsets = (uint32_t *)malloc(n * sizeof(uint32_t));
    landed = (bool *)malloc(n * sizeof(bool));
    if (!offsets || !landed) { ok = false; goto done; }
    for (size_t i = 0; i < n; i++) offsets[i] = ord[i].offset;
    if (!ll_emit_one_super(out, type, offsets, n, landed)) { ok = false; goto done; }
    for (size_t i = 0; i < n; i++) {
        const liblink_reloc_t *r;
        if (!landed[i]) continue;
        r = &relocs[ord[i].index];
        packed[ord[i].index] = true;
        ll_patch_u16(image, r->offset, r->value);
        if (type == 0x01) image[r->offset + 2] = 0;
        if (r->size == 4) image[r->offset + 3] = 0;
    }
done:
    free(ord);
    free(offsets);
    free(landed);
    return ok;
}

static bool ll_pack_interseg_class(ll_bytes *out, uint8_t *image, size_t image_len,
                                   const liblink_interseg_t *intersegs, size_t interseg_count,
                                   const uint32_t *dups, size_t dup_n,
                                   uint8_t type, bool *packed) {
    ll_ord *ord = NULL;
    uint32_t *offsets = NULL;
    bool *landed = NULL;
    size_t n = 0;
    bool ok = true;
    unsigned width = (type >= 0x02 && type <= 0x0D) ? 3u : 2u;
    if (interseg_count == 0) return true;
    ord = (ll_ord *)malloc(interseg_count * sizeof(ll_ord));
    if (!ord) return false;
    for (size_t i = 0; i < interseg_count; i++) {
        const liblink_interseg_t *is = &intersegs[i];
        uint8_t st = ll_super_interseg_subtype(is->size, is->shift, is->file_num, is->seg_num);
        if (st != type) continue;
        if (is->offset > 0xFFFF || is->seg_offset > 0xFFFF) continue;
        if (!ll_site_fits(image, image_len, is->offset, width)) continue;
        if (ll_off_dup(dups, dup_n, is->offset)) continue;
        ord[n].offset = is->offset;
        ord[n].index = i;
        n++;
    }
    if (n < LL_LOAD_SUPER_MIN) goto done;
    qsort(ord, n, sizeof(ll_ord), ll_cmp_ord);
    offsets = (uint32_t *)malloc(n * sizeof(uint32_t));
    landed = (bool *)malloc(n * sizeof(bool));
    if (!offsets || !landed) { ok = false; goto done; }
    for (size_t i = 0; i < n; i++) offsets[i] = ord[i].offset;
    if (!ll_emit_one_super(out, type, offsets, n, landed)) { ok = false; goto done; }
    for (size_t i = 0; i < n; i++) {
        const liblink_interseg_t *is;
        if (!landed[i]) continue;
        is = &intersegs[ord[i].index];
        packed[ord[i].index] = true;
        ll_patch_u16(image, is->offset, is->seg_offset);
        if (width == 3) image[is->offset + 2] = (uint8_t)is->seg_num;
    }
done:
    free(ord);
    free(offsets);
    free(landed);
    return ok;
}

/* Ledgers LNK-29, LNK-33.  In a load file linked at 0, MPW LinkIIGS writes a
 * relocation record's value, unshifted and cut to the field size, into the
 * site: the bank site of `PEA #^label` holds label's offset, not 0 (cRELOC,
 * network.Load); `lda #^(cfEventHook+$80000000)` holds $1CBB, not $8000 (a
 * full RELOC, TOOL027).  The loader overwrites these sites, so no loaded byte
 * changes.  SUPER sites were written by the packer; INTERSEG sites hold zero
 * (LNK-38). */
void liblink_load_fields_unshifted(uint8_t *image, size_t image_len,
                                   const uint8_t *recs, size_t rec_len) {
    size_t rp = 0;
    if (!image || !recs) return;
    while (rp < rec_len) {
        uint8_t op = recs[rp];
        uint8_t size = 0;
        uint32_t off = 0, val = 0;
        if (op == 0xF5 && rp + 7 <= rec_len) {
            size = recs[rp + 1];
            off = liblink_read_u16_le(recs + rp + 3);
            val = liblink_read_u16_le(recs + rp + 5);
            rp += 7;
        } else if (op == 0xE2 && rp + 11 <= rec_len) {
            size = recs[rp + 1];
            off = liblink_read_u32_le(recs + rp + 3);
            val = liblink_read_u32_le(recs + rp + 7);
            rp += 11;
        } else if (op == 0xF6 && rp + 8 <= rec_len) {
            /* Ledger LNK-38.  An INTERSEG site holds zero: all 438 single
             * cINTERSEG/INTERSEG sites in Apple's shipped load files do
             * (TOOL016's `ldx #>label` into StatText and Pics).  The loader
             * writes the target's address there. */
            size = recs[rp + 1];
            off = liblink_read_u16_le(recs + rp + 3);
            val = 0;
            rp += 8;
        } else if (op == 0xE3 && rp + 15 <= rec_len) {
            size = recs[rp + 1];
            off = liblink_read_u32_le(recs + rp + 3);
            val = 0;
            rp += 15;
        }
        else if (op == 0xF7 && rp + 5 <= rec_len) { rp += 5 + liblink_read_u32_le(recs + rp + 1); continue; }
        else break;
        if (size >= 1 && size <= 4 && (size_t)off + size <= image_len) {
            for (uint8_t b = 0; b < size; b++)
                image[off + b] = (uint8_t)(val >> (8 * b));
        }
    }
}

bool liblink_emit_load_reloc_records(uint8_t *image, size_t image_len,
                                     const liblink_reloc_t *relocs, size_t reloc_count,
                                     const liblink_interseg_t *intersegs, size_t interseg_count,
                                     uint8_t **out, size_t *out_len) {
    return liblink_emit_load_reloc_records_seg(image, image_len, relocs, reloc_count,
                                               intersegs, interseg_count, 0, out, out_len);
}

/* Ledger LNK-32.  MPW LinkIIGS packs a 2-byte, shift -16 relocation (`LDA
 * #^label`, the bank of a label in this segment) as SUPER INTERSEG25+n, a
 * reference to the file's own segment n, and leaves the unshifted offset in
 * the field (TOOL028: SUPER $1B for segment 2).  With `own_seg` 1..12 such
 * relocations are offered to the INTERSEG packer; one that does not land in a
 * SUPER record stays the cRELOC it was. */
bool liblink_emit_load_reloc_records_seg(uint8_t *image, size_t image_len,
                                         const liblink_reloc_t *relocs, size_t reloc_count,
                                         const liblink_interseg_t *intersegs0, size_t interseg_count0,
                                         uint16_t own_seg,
                                         uint8_t **out, size_t *out_len) {
    liblink_interseg_t *merged = NULL;
    size_t *bank_from = NULL;   /* merged index -> reloc index for converted entries */
    const liblink_interseg_t *intersegs = intersegs0;
    size_t interseg_count = interseg_count0;
    if (own_seg >= 1 && own_seg <= 12 && reloc_count && relocs) {
        size_t nb = 0;
        for (size_t i = 0; i < reloc_count; i++)
            if (relocs[i].size == 2 && relocs[i].shift == (uint8_t)(-16) && relocs[i].value <= 0xFFFF) nb++;
        if (nb) {
            merged = (liblink_interseg_t *)calloc(interseg_count0 + nb, sizeof(*merged));
            bank_from = (size_t *)malloc((interseg_count0 + nb) * sizeof(size_t));
            if (!merged || !bank_from) { free(merged); free(bank_from); return false; }
            for (size_t i = 0; i < interseg_count0; i++) {
                merged[i] = intersegs0[i];
                bank_from[i] = (size_t)-1;
            }
            size_t k = interseg_count0;
            for (size_t i = 0; i < reloc_count; i++) {
                const liblink_reloc_t *r = &relocs[i];
                if (!(r->size == 2 && r->shift == (uint8_t)(-16) && r->value <= 0xFFFF)) continue;
                merged[k].offset = r->offset;
                merged[k].size = 2;
                merged[k].shift = r->shift;
                merged[k].file_num = 1;
                merged[k].seg_num = own_seg;
                merged[k].seg_offset = r->value;
                bank_from[k] = i;
                k++;
            }
            intersegs = merged;
            interseg_count = k;
        }
    }
    uint32_t *dups = NULL;
    bool *reloc_packed = NULL;
    bool *inter_packed = NULL;
    ll_bytes buf;
    ll_bytes sup;   /* LNK-29: SUPER records, written after the single ones */
    size_t all_n;
    bool ok = false;
    if (!out || !out_len) { free(merged); free(bank_from); return false; }
    *out = NULL;
    *out_len = 0;
    if ((reloc_count && !relocs) || (interseg_count && !intersegs) || (image_len && !image)) {
        free(merged); free(bank_from); return false;
    }

    memset(&buf, 0, sizeof(buf));
    memset(&sup, 0, sizeof(sup));
    /* The duplicate-offset guard counts each SITE once: a converted bank
     * relocation (LNK-32) is the same site as its reloc entry. */
    all_n = reloc_count + interseg_count0;
    if (all_n == 0) { free(merged); free(bank_from); return true; }

    dups = (uint32_t *)malloc(all_n * sizeof(uint32_t));
    reloc_packed = (bool *)calloc(reloc_count ? reloc_count : 1, sizeof(bool));
    inter_packed = (bool *)calloc(interseg_count ? interseg_count : 1, sizeof(bool));
    if (!dups || !reloc_packed || !inter_packed) goto fail;
    for (size_t i = 0; i < reloc_count; i++) dups[i] = relocs[i].offset;
    for (size_t i = 0; i < interseg_count0; i++) dups[reloc_count + i] = intersegs0[i].offset;
    qsort(dups, all_n, sizeof(uint32_t), ll_cmp_u32);

    if (!ll_pack_reloc_class(&sup, image, image_len, relocs, reloc_count,
                             dups, all_n, 0x00, reloc_packed)) goto fail;
    if (!ll_pack_reloc_class(&sup, image, image_len, relocs, reloc_count,
                             dups, all_n, 0x01, reloc_packed)) goto fail;
    for (uint8_t st = 0x02; st <= 0x25; st++) {
        if (!ll_pack_interseg_class(&sup, image, image_len, intersegs, interseg_count,
                                    dups, all_n, st, inter_packed)) goto fail;
    }
    if (bank_from) {
        for (size_t i = interseg_count0; i < interseg_count; i++)
            if (inter_packed[i]) reloc_packed[bank_from[i]] = true;
    }
    /* Ledger LNK-29.  MPW LinkIIGS writes the single records first and the
     * SUPER records after them (Apple's network.Load, ReqProc.Load).  The
     * loader applies each record on its own, so the order does not change
     * what loads.
     * Ledger LNK-34.  The single records go in one ascending order of site
     * offset, RELOC and INTERSEG kinds merged: so are all 60 such load
     * segments in Apple's shipped files (TOOL023: a reference into a later
     * segment resolves late, and its record used to come late too). */
    {
        size_t left_n = 0;
        ll_ord *left = (ll_ord *)malloc((reloc_count + interseg_count0 + 1) * sizeof(ll_ord));
        if (!left) goto fail;
        for (size_t i = 0; i < reloc_count; i++) {
            if (reloc_packed[i]) continue;
            left[left_n].offset = relocs[i].offset;
            left[left_n].index = i;
            left_n++;
        }
        for (size_t i = 0; i < interseg_count0; i++) {
            if (inter_packed[i]) continue;
            left[left_n].offset = intersegs[i].offset;
            left[left_n].index = reloc_count + i;
            left_n++;
        }
        qsort(left, left_n, sizeof(ll_ord), ll_cmp_ord);
        for (size_t k = 0; k < left_n; k++) {
            size_t i = left[k].index;
            bool emitted = i < reloc_count ? ll_emit_one_reloc(&buf, &relocs[i])
                                           : ll_emit_one_interseg(&buf, &intersegs[i - reloc_count]);
            if (!emitted) { free(left); goto fail; }
        }
        free(left);
    }
    if (sup.n && !ll_bytes_add(&buf, sup.p, sup.n)) goto fail;
    free(sup.p);
    *out = buf.p;
    *out_len = buf.n;
    ok = true;
    goto cleanup;
fail:
    free(buf.p);
    free(sup.p);
    *out = NULL;
    *out_len = 0;
cleanup:
    free(dups);
    free(reloc_packed);
    free(inter_packed);
    free(merged);
    free(bank_from);
    return ok;
}

bool liblink_omf_file_write(const liblink_omf_file_t *file, const char *filename) {
    if (!file || !filename) return false;
    for (size_t s = 0; s < file->segment_count; s++) {
        const liblink_segment_t *seg = file->segments[s];
        if (!seg) continue;
        for (size_t i = 0; i < seg->symbol_count; i++) {
            const liblink_omf_symbol_t *sym = &seg->symbols[i];
            if (!sym->is_entry || (seg->kind & 0x1F) != LIBLINK_KIND_LIBDICT) continue;
            omf_rec_t entry; memset(&entry, 0, sizeof(entry));
            entry.name_len = (uint8_t)strlen(sym->name);
            memcpy(entry.name, sym->name, entry.name_len);
            entry.value = sym->value;
            if (seg->lablen != 0 || !omf_entry_write_supported(&entry)) {
                liblink_set_error("Cannot write ENTRY '%s': ambiguous dictionary record or unsupported LABLEN", sym->name);
                return false;
            }
        }
    }
    bool wr_ok = true;          /* Ledger LNK-10 */
    {
        const char *v = getenv("ROSETTA_LINK_WRITE_FAIL_AT");
        ll_write_fail_at = (v && v[0]) ? atol(v) : -1;
    }

    FILE *fp = fopen(filename, "wb");
    if (!fp) {
        liblink_set_error("Cannot create file: %s", filename);
        return false;
    }

    for (size_t i = 0; i < file->segment_count; i++) {
        liblink_segment_t *seg = file->segments[i];
        if (!seg) continue;

        /* Build body records */
        ll_symbol_position_t *symbol_order = NULL;
        size_t positional_count = 0;
        if (!file->is_load_file && seg->symbol_count) {
            symbol_order = malloc(seg->symbol_count * sizeof(*symbol_order));
            if (!symbol_order) {
                fclose(fp);
                liblink_set_error("Out of memory");
                return false;
            }
            for (size_t s = 0; s < seg->symbol_count; s++) {
                const liblink_omf_symbol_t *sym = &seg->symbols[s];
                if (sym->exported && !(sym->is_entry && (seg->kind & 0x1F) == LIBLINK_KIND_LIBDICT)
                    && !sym->is_absolute && sym->value <= seg->data_len) {
                    symbol_order[positional_count].index = s;
                    symbol_order[positional_count++].value = sym->value;
                }
            }
            qsort(symbol_order, positional_count, sizeof(*symbol_order),
                  ll_compare_symbol_positions);
        }
        size_t chunk_overhead = 5 * (positional_count + 1);
        size_t symbol_bytes = 0;
        for (size_t s = 0; s < seg->symbol_count; s++) {
            liblink_omf_symbol_t *sym = &seg->symbols[s];
            size_t name_len = strlen(sym->name);
            if (name_len > 255) name_len = 255;
            /* R6: the emit loop writes a $E6 record for `exported` AND a $F4
               record for `is_entry` — two records for an add_entry symbol
               (which sets both). Reserve +1 record's bytes for EACH record that
               will actually be emitted, instead of once for (exported||is_entry).
               Previously the under-count was masked only by the +16 slack. */
            if (sym->exported) {
                /* Ledger L65-04: budget the LARGER of the two records this
                 * loop can emit -- `$E6` is name_len+7, `$E7` GEQU is
                 * name_len+12 (length attr, type, private, `$81 value(4)`,
                 * terminator).  A size calculation running in parallel with
                 * an emitter is exactly what shipped an inflated BYTECNT
                 * earlier today; here it would overrun the buffer. */
                symbol_bytes += 1 + 1 + name_len + 2 + 1 + 1 + 1 + 4 + 1;
            }
            if (sym->is_entry && (seg->kind & 0x1F) == LIBLINK_KIND_LIBDICT) {
                symbol_bytes += 1 + 4 + 1 + name_len;  /* canonical $F4 */
            }
        }
        size_t extern_ref_bytes = 0;
        for (size_t e = 0; e < seg->extern_ref_count; e++) {
            size_t ename_len = strlen(seg->extern_refs[e].name);
            if (ename_len > 245) ename_len = 245;
            extern_ref_bytes += 11 + ename_len;
        }
        size_t body_cap = seg->data_len + chunk_overhead +
                          seg->reloc_count * 11 + seg->interseg_count * 15 +
                          extern_ref_bytes + symbol_bytes + 16;
        uint8_t *body = malloc(body_cap);
        if (!body) {
            free(symbol_order);
            fclose(fp);
            liblink_set_error("Out of memory");
            return false;
        }
        size_t body_len = 0;

        /* A load file gets one LCONST; relinkable objects split that data at
           exported labels. Both use the Loader-compatible LCONST encoding. */
        size_t data_pos = 0, symbol_next = 0;
        for (;;) {
            while (symbol_next < positional_count &&
                   symbol_order[symbol_next].value == data_pos) {
                const liblink_omf_symbol_t *sym =
                    &seg->symbols[symbol_order[symbol_next++].index];
                size_t n = strlen(sym->name);
                if (n > 255) n = 255;
                body[body_len++] = 0xE6;
                body[body_len++] = (uint8_t)n;
                memcpy(body + body_len, sym->name, n);
                body_len += n;
                body[body_len++] = 0; /* length low */
                body[body_len++] = 0; /* length high */
                body[body_len++] = 'N';
                body[body_len++] = sym->is_private ? 1 : 0; /* LNK-26 */
            }
            if (data_pos == seg->data_len) break;
            size_t next = symbol_next < positional_count
                        ? symbol_order[symbol_next].value : seg->data_len;
            size_t length = next - data_pos;
            body[body_len++] = 0xF2;
            liblink_write_u32_le(body + body_len, (uint32_t)length);
            body_len += 4;
            memcpy(body + body_len, seg->data + data_pos, length);
            body_len += length;
            data_pos = next;
        }
        free(symbol_order);

        /* A load file is one LCONST plus relocation records.  Pack dense
         * runs into SUPER and rewrite those patch bytes to the displacement
         * the loader adds.  Any other body shape keeps the record-per-site
         * writer below (relinkable objects, and a load file we did not
         * recognise as a single LCONST). */
        bool wrote_load_relocs = false;
        if (file->is_load_file && seg->data && body_len >= 5
            && body_len == 5 + seg->data_len
            && body[0] == 0xF2
            && liblink_read_u32_le(body + 1) == (uint32_t)seg->data_len) {
            uint8_t *recs = NULL;
            size_t rec_len = 0;
            if (!liblink_emit_load_reloc_records_seg(
                    body + 5, seg->data_len,
                    seg->relocs, seg->reloc_count,
                    seg->intersegs, seg->interseg_count,
                    seg->seg_num,           /* LNK-32 */
                    &recs, &rec_len)) {
                free(body);
                fclose(fp);
                liblink_set_error("Out of memory encoding load-file relocations");
                return false;
            }
            /* Ledger LNK-29.  In an image linked at 0, a cRELOC site holds the
             * record's value unshifted, as MPW LinkIIGS writes it: the
             * bank-byte site of `PEA #^label` holds label's offset, not 0
             * (Apple's network.Load, ReqProc.Load).  The loader overwrites a
             * cRELOC site, so this does not change what loads.  An image
             * linked at a base (--base) keeps its base-relative bytes. */
            if (file->image_base == 0)
                liblink_load_fields_unshifted(body + 5, seg->data_len, recs, rec_len);
            if (rec_len > 0) {
                if (body_len + rec_len > body_cap) {
                    uint8_t *nb = (uint8_t *)realloc(body, body_len + rec_len);
                    if (!nb) {
                        free(recs);
                        free(body);
                        fclose(fp);
                        liblink_set_error("Out of memory encoding load-file relocations");
                        return false;
                    }
                    body = nb;
                    body_cap = body_len + rec_len;
                }
                memcpy(body + body_len, recs, rec_len);
                body_len += rec_len;
            }
            free(recs);
            wrote_load_relocs = true;
        }

        if (!wrote_load_relocs) {
        for (size_t r = 0; r < seg->reloc_count; r++) {
            liblink_reloc_t *rel = &seg->relocs[r];
            if (rel->offset > 0xFFFF || rel->value > 0xFFFF) {
                /* Use full RELOC format for large values */
                uint8_t rec[OMF_RELOC_FULL_SIZE];
                rec[0] = 0xE2;  /* Full RELOC */
                rec[1] = rel->size;
                rec[2] = rel->shift;
                liblink_write_u32_le(rec + 3, rel->offset);
                liblink_write_u32_le(rec + 7, rel->value);
                memcpy(body + body_len, rec, OMF_RELOC_FULL_SIZE);
                body_len += OMF_RELOC_FULL_SIZE;
            } else {
                /* cRELOC ($F5): Bytes(1) Shift(1) Offset(2) Value(2) — size and shift are SEPARATE
                   bytes (shift is signed: -16/$F0 for bank-byte fixups). The old nibble-pack
                   (size<<4)|(shift&0x0F) silently dropped the sign -> the GS/OS loader patched the
                   wrong bank (error $110A). */
                uint8_t rec[OMF_CRELOC_SIZE];
                rec[0] = 0xF5;
                rec[1] = (uint8_t)rel->size;
                rec[2] = (uint8_t)rel->shift;
                liblink_write_u16_le(rec + 3, (uint16_t)rel->offset);
                liblink_write_u16_le(rec + 5, (uint16_t)rel->value);
                memcpy(body + body_len, rec, sizeof(rec));
                body_len += sizeof(rec);
            }
        }

        for (size_t r = 0; r < seg->interseg_count; r++) {
            liblink_interseg_t *is = &seg->intersegs[r];
            if (is->seg_num > 0xFF || is->offset > 0xFFFF || is->seg_offset > 0xFFFF || is->file_num != 1) {
                /* Use full INTERSEG format for large values */
                uint8_t rec[OMF_INTERSEG_FULL_SIZE];
                rec[0] = 0xE3;  /* Full INTERSEG */
                rec[1] = is->size;
                rec[2] = is->shift;
                liblink_write_u32_le(rec + 3, is->offset);
                liblink_write_u16_le(rec + 7, is->file_num);
                liblink_write_u16_le(rec + 9, is->seg_num);
                liblink_write_u32_le(rec + 11, is->seg_offset);
                memcpy(body + body_len, rec, OMF_INTERSEG_FULL_SIZE);
                body_len += OMF_INTERSEG_FULL_SIZE;
            } else {
                /* cINTERSEG ($F6): Bytes(1) Shift(1) Offset(2) SegNum(1) SegOffset(2) — size and
                   shift SEPARATE bytes (was nibble-packed, dropping the signed bank shift). */
                uint8_t rec[OMF_CINTERSEG_SIZE];
                rec[0] = 0xF6;
                rec[1] = (uint8_t)is->size;
                rec[2] = (uint8_t)is->shift;
                liblink_write_u16_le(rec + 3, (uint16_t)is->offset);
                rec[5] = (uint8_t)is->seg_num;
                liblink_write_u16_le(rec + 6, (uint16_t)is->seg_offset);
                memcpy(body + body_len, rec, sizeof(rec));
                body_len += sizeof(rec);
            }
        }
        } /* !wrote_load_relocs */

        /* Symbol-definition and external-reference records (EXPR $EB / GLOBAL $E6)
           belong in a relinkable OMF object; ENTRY $F4 belongs in a runtime
           library dictionary. A final GS/OS executable LOAD file
           must NOT contain them — the System Loader walks the body expecting only
           LCONST/DS/RELOC/cRELOC/INTERSEG/cINTERSEG/SUPER/END, hits the $E6/$F4/$EB
           opcode, and rejects the whole file with error $110A (this is what stopped
           m0app's S16 from running even after the relocations were emitted correctly).
           The load file's entry point is carried in the header ENTRY field instead. */
        if (!file->is_load_file || (seg->kind & 0x1F) == LIBLINK_KIND_LIBDICT) {
        /* Write external reference records (EXPR format with op_size=0) */
        for (size_t e = 0; e < seg->extern_ref_count; e++) {
            liblink_extern_ref_t *ref = &seg->extern_refs[e];
            size_t ref_name_len = strlen(ref->name);
            if (ref_name_len > 245) ref_name_len = 245;
            uint8_t expr_data_len = (uint8_t)(1 + 1 + 4 + 1 + 1 + ref_name_len);
            body[body_len++] = 0xEB;  /* EXPR record */
            body[body_len++] = (uint8_t)(expr_data_len + 1);  /* length includes op_size */
            body[body_len++] = 0x00;  /* op_size=0: no data bytes emitted */
            body[body_len++] = 0x83;  /* push-symbol-by-name opcode */
            body[body_len++] = ref->shift;
            liblink_write_u32_le(body + body_len, ref->offset);
            body_len += 4;
            body[body_len++] = ref->size;
            body[body_len++] = (uint8_t)ref_name_len;
            memcpy(body + body_len, ref->name, ref_name_len);
            body_len += ref_name_len;
        }

        for (size_t s = 0; s < seg->symbol_count; s++) {
            liblink_omf_symbol_t *sym = &seg->symbols[s];
            size_t name_len = strlen(sym->name);
            if (name_len > 255) name_len = 255;
            bool dictionary_entry = sym->is_entry && (seg->kind & 0x1F) == LIBLINK_KIND_LIBDICT;
            if (sym->exported && !dictionary_entry && (sym->is_absolute ||
                                  sym->value > seg->data_len)) {
                /* Positional labels are already in the data stream. Keep
                 * constants and out-of-image addresses as Value/SegDisp GEQU
                 * (the house GLOBAL value field went with L65-18). */
                {
                    body[body_len++] = 0xE7;          /* GEQU */
                    body[body_len++] = (uint8_t)name_len;
                    memcpy(body + body_len, sym->name, name_len);
                    body_len += name_len;
                    body[body_len++] = 0;             /* length attr, low  */
                    body[body_len++] = 0;             /* length attr, high */
                    body[body_len++] = 'G';          /* equate operation */
                    body[body_len++] = 0;             /* private           */
                    body[body_len++] = sym->is_absolute ? 0x81 : 0x87; /* Value / SegDisp */
                    body[body_len++] = (uint8_t)(sym->value & 0xFF);
                    body[body_len++] = (uint8_t)((sym->value >> 8) & 0xFF);
                    body[body_len++] = (uint8_t)((sym->value >> 16) & 0xFF);
                    body[body_len++] = (uint8_t)((sym->value >> 24) & 0xFF);
                    body[body_len++] = 0x00;          /* End of expression */
                }
            }
            if (dictionary_entry) {
                omf_rec_t entry; memset(&entry, 0, sizeof(entry));
                entry.opcode = OMF_REC_ENTRY;
                entry.name_len = (uint8_t)name_len;
                memcpy(entry.name, sym->name, name_len);
                entry.value = sym->value;
                const omf_record_desc_t *desc = omf_record_lookup(OMF_REC_ENTRY);
                body_len += desc->encode(&entry, body + body_len, body_cap - body_len);
            }
        }  /* close per-symbol loop (load-file gate) */
        }

        body[body_len++] = 0x00; /* END */

        /* Build the canonical OMF v2.1 segment header. Field offsets below are
         * the byte positions written into header[] (and read back by
         * parse_segment) — they MUST match the liblink_write_* calls beneath:
         *   +00 BYTECNT   +0D LABLEN    +18 ORG      +24 ENTRY
         *   +04 RESSPC    +0E NUMLEN    +1C ALIGN    +28 DISPNAME (=44 -> LOADNAME)
         *   +08 LENGTH    +0F VERSION   +20 NUMSEX   +2A DISPDATA (-> body)
         *   +0C reserved  +10 BANKSIZE  +21 LCBANK
         *   +14 KIND      +16 reserved  +22 SEGNUM
         * Then LOADNAME(10)@+2C, Pascal SEGNAME (LABLEN=0), body@DISPDATA.
         * (The old lib65816 50-byte layout — ORG@23, SEGNAME-len@49, body after
         * SEGNAME, no DISPNAME/DISPDATA pair — is WRONG: the System Loader can't
         * find the body => $1104. Do not re-seed it from this comment.)
         */
        seg->length = (uint32_t)(seg->data_len + seg->resspc);
        size_t seg_name_len = strlen(seg->seg_name);
        if (seg_name_len > 255) seg_name_len = 255;
        /* Canonical OMF v2.1 segment header: 44-byte fixed header + 10-byte LOADNAME +
           Pascal SEGNAME (LABLEN=0) + body. DISPNAME=44 (to LOADNAME), DISPDATA=44+10+1+namelen
           (to the body). The old "lib65816" 50-byte header omitted the +0C reserved byte and the
           DISPNAME/DISPDATA word pair, so the GS/OS System Loader could not locate the body
           (error $1104). Template = expressload.c:236-254. */
        uint16_t dispname = OMF_FIXED_HEADER_SIZE;
        uint16_t dispdata = (uint16_t)(OMF_FIXED_HEADER_SIZE + OMF_LOADNAME_LEN + 1 + seg_name_len);
        uint32_t bytecnt = (uint32_t)(dispdata + body_len);
        seg->bytecnt = bytecnt;
        seg->dispname = dispname;
        seg->dispdata = dispdata;

        uint8_t header[OMF_FIXED_HEADER_SIZE];
        memset(header, 0, sizeof(header));
        liblink_write_u32_le(header + OMF_OFF_BYTECNT, bytecnt);
        liblink_write_u32_le(header + OMF_OFF_RESSPC, seg->resspc);
        /* LNK-69: LENGTH counts RESSPC.  The GS/OS System Loader allocates
         * and zeroes LENGTH bytes and does not read RESSPC, so a LENGTH that
         * left it out under-allocated the reserved space. */
        liblink_write_u32_le(header + OMF_OFF_LENGTH,
                             (uint32_t)(seg->data_len + seg->resspc));
        header[OMF_OFF_RESERVED1] = 0;                            /* oldKind */
        header[OMF_OFF_LABLEN] = 0;
        header[OMF_OFF_NUMLEN] = 4;
        header[OMF_OFF_VERSION] = seg->version ? seg->version : 2;
        liblink_write_u32_le(header + OMF_OFF_BANKSIZE, file->is_load_file
            ? liblink_load_banksize(seg->kind, seg->banksize) : seg->banksize);   /* LNK-42 */
        liblink_write_u16_le(header + OMF_OFF_KIND, seg->kind);
        /* LNK-29: +$16 is Rosetta's CPU tag for objects; MPW load files hold 0. */
        liblink_write_u16_le(header + OMF_OFF_RESERVED2, file->is_load_file ? 0 : seg->unused);
        liblink_write_u32_le(header + OMF_OFF_ORG, seg->org);
        liblink_write_u32_le(header + OMF_OFF_ALIGN, seg->align);
        header[OMF_OFF_NUMSEX] = 0;                               /* LE */
        header[OMF_OFF_LCBANK] = 0;
        liblink_write_u16_le(header + OMF_OFF_SEGNUM, seg->seg_num);
        liblink_write_u32_le(header + OMF_OFF_ENTRY, seg->entry);
        liblink_write_u16_le(header + OMF_OFF_DISPNAME, dispname);
        liblink_write_u16_le(header + OMF_OFF_DISPDATA, dispdata);

        /* Ledger LNK-10: every fwrite here was unchecked and so was the
         * fclose, so a full disk or a short write reported SUCCESS and left a
         * truncated object behind -- the same class as L-3, which was closed
         * for the tool path only. */
        wr_ok = wr_ok && ll_wr(header, OMF_FIXED_HEADER_SIZE, fp);
        uint8_t loadname[OMF_LOADNAME_LEN];
        /* LOADNAME at DISPNAME: space-padded in an object, as AsmIIGS writes
         * it; zero in a load file, as MPW LinkIIGS writes it (LNK-29). */
        memset(loadname, file->is_load_file ? 0 : ' ', sizeof(loadname));
        wr_ok = wr_ok && ll_wr(loadname, OMF_LOADNAME_LEN, fp);
        uint8_t namelen = (uint8_t)seg_name_len;                 /* +36 SEGNAME (Pascal, LABLEN=0) */
        wr_ok = wr_ok && ll_wr(&namelen, 1, fp);
        if (seg_name_len > 0) {
            wr_ok = wr_ok && ll_wr(seg->seg_name, (size_t)seg_name_len, fp);
        }
        wr_ok = wr_ok && ll_wr(body, body_len, fp);
        free(body);
    }

    if (fclose(fp) != 0) wr_ok = false;
    if (!wr_ok) {
        liblink_set_error("Short write to %s (disk full?)", filename);
        remove(filename);        /* never leave a truncated object behind */
        return false;
    }
    return true;
}

/* Ledger LNK-70.  The load file APW 1.0's linker writes, as its own output
 * shows: all 19 APW-linked load files ingested (Apple's BusyBox, the APDA
 * samples, SYSTEM.SETUP's SOUND.INIT and ATLOAD.0, c.accesspriv), 28
 * segments.  Every one: VERSION 1, LABLEN 10, NUMLEN 4, RESSPC 0, header
 * bytes $14-$21 zero, DISPNAME 44, DISPDATA 64, LOADNAME ten spaces, SEGNAME
 * ten space-padded bytes; the data first (LCONST, DS), then every relocation
 * record in ascending offset order, cRELOC and cINTERSEG interleaved; END; zero
 * fill to BLOCKCOUNT * 512.  A relocated field holds the record's value
 * shifted (1591 of 1591 cINTERSEG sites; BusyBox's three bank-byte cRELOC
 * sites hold 0).  MPW LinkIIGS stores the unshifted value there (LNK-29); the
 * loader overwrites both. */
typedef struct {
    uint32_t offset;
    uint8_t  inter;     /* 0 cRELOC/RELOC, 1 cINTERSEG/INTERSEG */
    size_t   index;
} ll_apw1_site_t;

static int ll_apw1_site_cmp(const void *a, const void *b) {
    const ll_apw1_site_t *x = (const ll_apw1_site_t *)a, *y = (const ll_apw1_site_t *)b;
    if (x->offset != y->offset) return x->offset < y->offset ? -1 : 1;
    if (x->inter != y->inter) return x->inter < y->inter ? -1 : 1;
    return x->index < y->index ? -1 : (x->index > y->index);
}

static uint32_t ll_apw1_field(uint32_t value, uint8_t shift) {
    int s = (int8_t)shift;
    if (s <= -32 || s >= 32) return 0;
    return s < 0 ? value >> (-s) : value << s;
}

bool liblink_omf_file_write_apw1(const liblink_omf_file_t *file, const char *filename) {
    if (!file || !filename) return false;
    for (size_t i = 0; i < file->segment_count; i++) {
        const liblink_segment_t *seg = file->segments[i];
        if (!seg) continue;
        uint16_t attrs = seg->kind & 0x1F00;
        bool abs_bank = attrs == LIBLINK_ATTR_ABSOLUTE_BANK && (seg->kind & 0x1F) == 0;
        if (attrs != 0 && !abs_bank) {
            liblink_set_error("segment '%s' KIND $%04X has attributes OMF version 1 cannot "
                              "state (only position-independent, private and dynamic)",
                              seg->seg_name, (unsigned)seg->kind);
            return false;
        }
        if ((seg->kind & 0x1F) == LIBLINK_KIND_LIBDICT) {
            liblink_set_error("segment '%s' is a library dictionary; an OMF version 1 load "
                              "file does not carry one", seg->seg_name);
            return false;
        }
        if (strlen(seg->seg_name) > 10) {
            liblink_set_error("segment name '%s' is longer than LABLEN 10", seg->seg_name);
            return false;
        }
        for (size_t r = 0; r < seg->reloc_count; r++)
            if (seg->relocs[r].size < 1 || seg->relocs[r].size > 4) {
                liblink_set_error("segment '%s': relocation of %u bytes", seg->seg_name,
                                  (unsigned)seg->relocs[r].size);
                return false;
            }
        for (size_t r = 0; r < seg->interseg_count; r++)
            if (seg->intersegs[r].size < 1 || seg->intersegs[r].size > 4) {
                liblink_set_error("segment '%s': relocation of %u bytes", seg->seg_name,
                                  (unsigned)seg->intersegs[r].size);
                return false;
            }
    }
    FILE *fp = fopen(filename, "wb");
    if (!fp) {
        liblink_set_error("Cannot create file: %s", filename);
        return false;
    }
    bool ok = true;
    for (size_t i = 0; ok && i < file->segment_count; i++) {
        const liblink_segment_t *seg = file->segments[i];
        if (!seg) continue;
        size_t nsites = seg->reloc_count + seg->interseg_count;
        size_t cap = 5 + seg->data_len + 5 + seg->reloc_count * 11 + seg->interseg_count * 15 + 1;
        uint8_t *body = (uint8_t *)malloc(cap);
        ll_apw1_site_t *sites = nsites ? (ll_apw1_site_t *)malloc(nsites * sizeof(*sites)) : NULL;
        if (!body || (nsites && !sites)) {
            free(body); free(sites);
            liblink_set_error("Out of memory");
            ok = false;
            break;
        }
        size_t n = 0, k = 0;
        for (size_t r = 0; r < seg->reloc_count; r++)
            sites[k++] = (ll_apw1_site_t){ seg->relocs[r].offset, 0, r };
        for (size_t r = 0; r < seg->interseg_count; r++)
            sites[k++] = (ll_apw1_site_t){ seg->intersegs[r].offset, 1, r };
        if (nsites) qsort(sites, nsites, sizeof(*sites), ll_apw1_site_cmp);

        if (seg->data_len) {
            body[n++] = 0xF2;
            liblink_write_u32_le(body + n, (uint32_t)seg->data_len);
            n += 4;
            memcpy(body + n, seg->data, seg->data_len);
            /* A relocated field holds its shifted value (image linked at 0 only;
             * an image linked at a --base keeps its bytes, as LNK-29). */
            if (file->image_base == 0) {
                uint8_t *img = body + n;
                for (size_t s = 0; s < nsites; s++) {
                    uint32_t off, v;
                    uint8_t size;
                    if (sites[s].inter) {
                        const liblink_interseg_t *is = &seg->intersegs[sites[s].index];
                        off = is->offset; size = is->size;
                        v = ll_apw1_field(is->seg_offset, is->shift);
                    } else {
                        const liblink_reloc_t *rl = &seg->relocs[sites[s].index];
                        off = rl->offset; size = rl->size;
                        v = ll_apw1_field(rl->value, rl->shift);
                    }
                    if ((uint64_t)off + size > seg->data_len) {
                        liblink_set_error("segment '%s': relocation at $%X past its data",
                                          seg->seg_name, (unsigned)off);
                        ok = false;
                        break;
                    }
                    for (uint8_t b = 0; b < size; b++) img[off + b] = (uint8_t)(v >> (8 * b));
                }
            }
            n += seg->data_len;
        }
        if (ok && seg->resspc) {
            body[n++] = 0xF1;                       /* DS: reserved space */
            liblink_write_u32_le(body + n, seg->resspc);
            n += 4;
        }
        for (size_t s = 0; ok && s < nsites; s++) {
            if (sites[s].inter) {
                const liblink_interseg_t *is = &seg->intersegs[sites[s].index];
                if (is->seg_num > 0xFF || is->offset > 0xFFFF || is->seg_offset > 0xFFFF ||
                    is->file_num != 1) {
                    body[n++] = 0xE3;
                    body[n++] = is->size;
                    body[n++] = is->shift;
                    liblink_write_u32_le(body + n, is->offset); n += 4;
                    liblink_write_u16_le(body + n, is->file_num); n += 2;
                    liblink_write_u16_le(body + n, is->seg_num); n += 2;
                    liblink_write_u32_le(body + n, is->seg_offset); n += 4;
                } else {
                    body[n++] = 0xF6;
                    body[n++] = is->size;
                    body[n++] = is->shift;
                    liblink_write_u16_le(body + n, (uint16_t)is->offset); n += 2;
                    body[n++] = (uint8_t)is->seg_num;
                    liblink_write_u16_le(body + n, (uint16_t)is->seg_offset); n += 2;
                }
            } else {
                const liblink_reloc_t *rl = &seg->relocs[sites[s].index];
                if (rl->offset > 0xFFFF || rl->value > 0xFFFF) {
                    body[n++] = 0xE2;
                    body[n++] = rl->size;
                    body[n++] = rl->shift;
                    liblink_write_u32_le(body + n, rl->offset); n += 4;
                    liblink_write_u32_le(body + n, rl->value); n += 4;
                } else {
                    body[n++] = 0xF5;
                    body[n++] = rl->size;
                    body[n++] = rl->shift;
                    liblink_write_u16_le(body + n, (uint16_t)rl->offset); n += 2;
                    liblink_write_u16_le(body + n, (uint16_t)rl->value); n += 2;
                }
            }
        }
        body[n++] = 0x00;                           /* END */
        free(sites);
        if (!ok) { free(body); break; }

        uint8_t hdr[64];
        memset(hdr, 0, sizeof(hdr));
        size_t total = sizeof(hdr) + n;
        uint32_t blocks = (uint32_t)((total + 511) / 512);
        uint8_t type = (uint8_t)((seg->kind & 0x1F) | ((seg->kind >> 8) & 0xE0));
        if (seg->kind & LIBLINK_ATTR_ABSOLUTE_BANK) type = (uint8_t)(0x11 | ((seg->kind >> 8) & 0xE0));
        liblink_write_u32_le(hdr + 0, blocks);                  /* BLOCKCOUNT */
        liblink_write_u32_le(hdr + 4, 0);                       /* RESSPC: written as DS */
        liblink_write_u32_le(hdr + 8, (uint32_t)(seg->data_len + seg->resspc)); /* LENGTH */
        hdr[12] = type;                                         /* TYPE */
        hdr[13] = 10;                                           /* LABLEN */
        hdr[14] = 4;                                            /* NUMLEN */
        hdr[15] = 1;                                            /* VERSION */
        liblink_write_u32_le(hdr + 16, liblink_load_banksize(seg->kind, 0x10000));
        liblink_write_u32_le(hdr + 24, seg->org);
        liblink_write_u32_le(hdr + 28, seg->align);
        liblink_write_u16_le(hdr + 34, seg->seg_num);
        liblink_write_u32_le(hdr + 36, seg->entry);
        liblink_write_u16_le(hdr + 40, 44);                     /* DISPNAME */
        liblink_write_u16_le(hdr + 42, 64);                     /* DISPDATA */
        memset(hdr + 44, ' ', 20);                              /* LOADNAME, SEGNAME */
        memcpy(hdr + 54, seg->seg_name, strlen(seg->seg_name));
        static const uint8_t zeros[512];
        if (fwrite(hdr, 1, sizeof(hdr), fp) != sizeof(hdr) ||
            fwrite(body, 1, n, fp) != n ||
            fwrite(zeros, 1, (size_t)blocks * 512 - total, fp) != (size_t)blocks * 512 - total) {
            liblink_set_error("Write failed: %s", filename);
            ok = false;
        }
        free(body);
    }
    if (fclose(fp) != 0 && ok) {
        liblink_set_error("Write failed: %s", filename);
        ok = false;
    }
    if (!ok) remove(filename);
    return ok;
}

bool liblink_omf_file_write_binary(const liblink_omf_file_t *file, const char *filename) {
    if (!file || !filename) return false;
    if (file->segment_count == 0) {
        liblink_set_error("No segments to write");
        return false;
    }

    /* Find address range across all segments */
    uint32_t min_addr = UINT32_MAX;
    uint32_t max_addr = 0;

    for (size_t i = 0; i < file->segment_count; i++) {
        liblink_segment_t *seg = file->segments[i];
        if (!seg || seg->data_len == 0) continue;

        uint32_t seg_start = seg->org;
        uint32_t seg_end = seg_start + (uint32_t)seg->data_len;

        if (seg_start < min_addr) min_addr = seg_start;
        if (seg_end > max_addr) max_addr = seg_end;
    }

    if (min_addr >= max_addr) {
        liblink_set_error("No data to write");
        return false;
    }

    /* Allocate buffer for entire address range */
    size_t total_size = max_addr - min_addr;
    uint8_t *buffer = calloc(1, total_size);
    if (!buffer) {
        liblink_set_error("Out of memory for binary output (%zu bytes)", total_size);
        return false;
    }

    /* Copy each segment's data to its proper location */
    for (size_t i = 0; i < file->segment_count; i++) {
        liblink_segment_t *seg = file->segments[i];
        if (!seg || seg->data_len == 0) continue;

        uint32_t offset = seg->org - min_addr;
        memcpy(buffer + offset, seg->data, seg->data_len);
    }

    /* Write to file */
    FILE *fp = fopen(filename, "wb");
    if (!fp) {
        free(buffer);
        liblink_set_error("Cannot create file: %s", filename);
        return false;
    }

    size_t written = fwrite(buffer, 1, total_size, fp);
    fclose(fp);
    free(buffer);

    if (written != total_size) {
        liblink_set_error("Write error: wrote %zu of %zu bytes", written, total_size);
        return false;
    }

    return true;
}

/*===========================================================================
 * OMF Segment Functions
 *===========================================================================*/

liblink_segment_t *liblink_omf_add_segment(liblink_omf_file_t *file, const char *name, uint16_t kind) {
    if (!file || !name) return NULL;

    /* Expand segments array if needed */
    if (file->segment_count >= file->segment_capacity) {
        size_t new_cap = file->segment_capacity * 2;
        liblink_segment_t **new_segs = realloc(file->segments,
                                           new_cap * sizeof(liblink_segment_t*));
        if (!new_segs) return NULL;
        file->segments = new_segs;
        file->segment_capacity = new_cap;
    }

    liblink_segment_t *seg = calloc(1, sizeof(liblink_segment_t));
    if (!seg) return NULL;

    /* Initialize segment */
    liblink_strcpy(seg->seg_name, name, LIBLINK_MAX_SEGMENT_NAME);
    seg->kind = kind;
    seg->kind_attr = kind;
    seg->unused = 0;
    seg->seg_num = (uint16_t)(file->segment_count + 1);
    seg->version = 2;
    seg->banksize = 0x10000;  /* 64KB default */
    seg->dispname = 44;
    seg->dispdata = 56;

    /* Initial data capacity */
    seg->data_capacity = 256;
    seg->data = malloc(seg->data_capacity);
    if (!seg->data) {
        free(seg);
        return NULL;
    }

    /* Initial symbol capacity */
    seg->symbol_capacity = 16;
    seg->symbols = calloc(seg->symbol_capacity, sizeof(liblink_omf_symbol_t));
    if (!seg->symbols) {
        free(seg->data);
        free(seg);
        return NULL;
    }

    file->segments[file->segment_count++] = seg;
    return seg;
}

bool liblink_segment_append_byte(liblink_segment_t *seg, uint8_t byte) {
    if (!seg) return false;

    if (seg->data_len >= seg->data_capacity) {
        size_t new_cap = seg->data_capacity * 2;
        if (new_cap < 256) new_cap = 256;
        uint8_t *new_data = realloc(seg->data, new_cap);
        if (!new_data) return false;
        seg->data = new_data;
        seg->data_capacity = new_cap;
    }

    seg->data[seg->data_len++] = byte;
    seg->length = (uint32_t)seg->data_len;
    return true;
}

bool liblink_segment_append(liblink_segment_t *seg, const uint8_t *data, size_t len) {
    if (!seg || !data || len == 0) return false;

    /* Ensure capacity */
    size_t needed = seg->data_len + len;
    if (needed > seg->data_capacity) {
        size_t new_cap = seg->data_capacity * 2;
        while (new_cap < needed) new_cap *= 2;
        uint8_t *new_data = realloc(seg->data, new_cap);
        if (!new_data) return false;
        seg->data = new_data;
        seg->data_capacity = new_cap;
    }

    memcpy(seg->data + seg->data_len, data, len);
    seg->data_len += len;
    seg->length = (uint32_t)seg->data_len;
    return true;
}

bool liblink_segment_add_symbol(liblink_segment_t *seg, const char *name, uint32_t value, bool exported) {
    if (!seg || !name) return false;

    /* Ensure capacity */
    if (seg->symbol_count >= seg->symbol_capacity) {
        size_t new_cap = seg->symbol_capacity * 2;
        if (new_cap < 16) new_cap = 16;
        liblink_omf_symbol_t *new_syms = realloc(seg->symbols, new_cap * sizeof(liblink_omf_symbol_t));
        if (!new_syms) return false;
        seg->symbols = new_syms;
        seg->symbol_capacity = new_cap;
    }

    liblink_omf_symbol_t *sym = &seg->symbols[seg->symbol_count++];
    memset(sym, 0, sizeof(liblink_omf_symbol_t));
    liblink_strcpy(sym->name, name, LIBLINK_MAX_SYMBOL_NAME);
    sym->value = value;
    sym->exported = exported;
    sym->imported = false;
    sym->is_entry = false;

    return true;
}

bool liblink_segment_add_entry(liblink_segment_t *seg, const char *name, uint32_t value) {
    if (!seg || !name) return false;

    /* ORCA's linker rejects F4 in ordinary objects. Multiple object ENTRY
     * declarations are exported labels; the caller selects the single startup
     * address in seg->entry. Only a library dictionary stores F4 records. */
    bool dictionary = (seg->kind & 0x1F) == LIBLINK_KIND_LIBDICT;

    for (size_t i = 0; i < seg->symbol_count; i++) {
        if (strcmp(seg->symbols[i].name, name) == 0) {
            seg->symbols[i].is_entry = dictionary;
            seg->symbols[i].exported = !dictionary;
            return true;
        }
    }

    if (!liblink_segment_add_symbol(seg, name, value, !dictionary)) return false;
    seg->symbols[seg->symbol_count - 1].is_entry = dictionary;
    return true;
}

bool liblink_segment_add_reloc(liblink_segment_t *seg, uint8_t size, uint8_t shift,
                               uint32_t offset, uint32_t value) {
    if (!seg) return false;

    if (seg->reloc_count >= seg->reloc_capacity) {
        size_t new_cap = seg->reloc_capacity ? seg->reloc_capacity * 2 : 16;
        liblink_reloc_t *new_relocs = realloc(seg->relocs, new_cap * sizeof(liblink_reloc_t));
        if (!new_relocs) return false;
        seg->relocs = new_relocs;
        seg->reloc_capacity = new_cap;
    }

    liblink_reloc_t *rel = &seg->relocs[seg->reloc_count++];
    rel->size = size;
    rel->shift = shift;
    rel->offset = offset;
    rel->value = value;
    return true;
}

bool liblink_segment_add_interseg(liblink_segment_t *seg, uint8_t size, uint8_t shift,
                                  uint32_t offset, uint16_t file_num,
                                  uint16_t seg_num, uint32_t seg_offset) {
    if (!seg) return false;

    if (seg->interseg_count >= seg->interseg_capacity) {
        size_t new_cap = seg->interseg_capacity ? seg->interseg_capacity * 2 : 16;
        liblink_interseg_t *new_is = realloc(seg->intersegs, new_cap * sizeof(liblink_interseg_t));
        if (!new_is) return false;
        seg->intersegs = new_is;
        seg->interseg_capacity = new_cap;
    }

    liblink_interseg_t *is = &seg->intersegs[seg->interseg_count++];
    is->size = size;
    is->shift = shift;
    is->offset = offset;
    is->file_num = file_num;
    is->seg_num = seg_num;
    is->seg_offset = seg_offset;
    return true;
}

bool liblink_segment_add_extern_ref(liblink_segment_t *seg, uint8_t size, uint8_t shift,
                                     uint32_t offset, const char *name) {
    if (!seg || !name) return false;

    if (seg->extern_ref_count >= seg->extern_ref_capacity) {
        size_t new_cap = seg->extern_ref_capacity ? seg->extern_ref_capacity * 2 : 16;
        liblink_extern_ref_t *new_refs = realloc(seg->extern_refs, new_cap * sizeof(liblink_extern_ref_t));
        if (!new_refs) return false;
        seg->extern_refs = new_refs;
        seg->extern_ref_capacity = new_cap;
    }

    liblink_extern_ref_t *ref = &seg->extern_refs[seg->extern_ref_count++];
    ref->size = size;
    ref->shift = shift;
    ref->offset = offset;
    liblink_strcpy(ref->name, name, sizeof(ref->name));
    return true;
}

bool liblink_segment_add_expr_ref(liblink_segment_t *seg, uint32_t patch_offset,
                                  uint8_t op_size, uint8_t record_type,
                                  const uint8_t *expr_bytes, size_t expr_len) {
    if (!seg || !expr_bytes) return false;
    if (expr_len > LIBLINK_MAX_EXPR_BYTES) return false;  /* fail-loud on overlong tree */

    if (seg->expr_ref_count >= seg->expr_ref_capacity) {
        size_t new_cap = seg->expr_ref_capacity ? seg->expr_ref_capacity * 2 : 8;
        liblink_expr_ref_t *new_refs = realloc(seg->expr_refs, new_cap * sizeof(liblink_expr_ref_t));
        if (!new_refs) return false;
        seg->expr_refs = new_refs;
        seg->expr_ref_capacity = new_cap;
    }

    liblink_expr_ref_t *ref = &seg->expr_refs[seg->expr_ref_count++];
    ref->patch_offset = patch_offset;
    ref->origin = 0;
    ref->op_size = op_size;
    ref->record_type = record_type;
    ref->expr_len = (uint16_t)expr_len;
    memcpy(ref->expr_bytes, expr_bytes, expr_len);
    return true;
}
