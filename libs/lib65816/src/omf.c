/**
 * @file omf.c
 * @brief OMF v2.1 Format Handling - Unified Reading and Writing
 *
 * This is the SINGLE SOURCE OF TRUTH for Apple IIgs OMF format handling.
 */

#include "lib65816_omf.h"
#include "lib65816_omf_records.h"
#include "lib65816_util.h"
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>

/* Ledger L65-14: an OMF symbol type is an ASCII letter ('N', 'S', 'A', ...).
 * Spelled out rather than using isalpha(), which is locale-dependent and would
 * make a format probe answer differently on different machines. */
#define OMF_IS_ALPHA(c) (((c) >= 'A' && (c) <= 'Z') || ((c) >= 'a' && (c) <= 'z'))

/*===========================================================================
 * Segment Name Hash Cache (Iteration 49)
 * O(1) segment lookup by name instead of O(n) linear search
 * Uses a simple per-file cache that's rebuilt when segments change
 *===========================================================================*/

#define SEG_HASH_SIZE 127  /* Prime, sized for files with many PROCs */
#define SEG_CACHE_MAX 512  /* Support files with up to 512 segments */

typedef struct seg_hash_entry {
    struct seg_hash_entry *next;
    size_t                 seg_index;
    const char            *name;
} seg_hash_entry_t;

typedef struct {
    omf_file_t       *cached_omf;
    size_t            cached_count;  /* segment count when cache was built */
    seg_hash_entry_t *buckets[SEG_HASH_SIZE];
    seg_hash_entry_t  entries[SEG_CACHE_MAX];
    size_t            entry_count;
} seg_hash_cache_t;

static seg_hash_cache_t g_seg_cache = {0};

/* F-FAILLOUD (master-plan item F-FAILLOUD) — INVESTIGATED, INTENTIONALLY NOT
 * WIRED. The cRELOC ($F5) record packs the relocation offset+value into 16-bit
 * fields, so superficially a >64K offset/value looks silent-lossy and a tempting
 * fail-loud target. The PREREQ "site is dead on the 20 owned boot files" FAILS,
 * though, and BOTH fields are byte-correct to truncate in real corpus code:
 *   - cRELOC VALUE > 0xFFFF is normal (the loader applies the relevant 16 bits
 *     at the patch site; the bank comes from the segment).
 *   - cRELOC OFFSET > 0xFFFF occurs on ABSOLUTE-ORG'd segments (AppleDisk3.5's
 *     bank-1 `read1to1` seg ORG'd at $1BC00 emits off=$1BD1C / val=$1BC86) where
 *     the high bits are the segment ORG/bank, supplied by the loader — the
 *     low-16 cRELOC offset is exactly right, and the file boots golden.
 * Distinguishing a genuinely unrepresentable >64K-DATA segment from an
 * absolute-ORG'd small one needs segment-base awareness — out of scope for a
 * pure stderr/exit sliver, and a naive offset/value check is a FALSE POSITIVE on
 * AppleDisk3.5. So the OMF-writer >64K case is left to F-BYTEID's --wide-reloc
 * (which has the segment model to do it correctly); F-FAILLOUD covers only the
 * asmiigs-side sites it can prove dead (DP-direct overflow / abs-long bank
 * discard / ACTR-noop; MNOTE left by ASM-196). */

static unsigned int seg_name_hash(const char *name) {
    unsigned int hash = 5381;
    int c;
    while ((c = (unsigned char)*name++)) {
        hash = ((hash << 5) + hash) + c;
    }
    return hash % SEG_HASH_SIZE;
}

/* Iteration 53: Incrementally add new segments to cache instead of full rebuild */
static void update_seg_cache(omf_file_t *omf) {
    /* Add only the new segments since last cache update */
    for (size_t i = g_seg_cache.cached_count;
         i < omf->segment_count && g_seg_cache.entry_count < SEG_CACHE_MAX; i++) {
        const char *name = omf->segments[i].seg_name;
        if (name[0]) {
            unsigned int bucket = seg_name_hash(name);
            seg_hash_entry_t *entry = &g_seg_cache.entries[g_seg_cache.entry_count++];
            entry->seg_index = i;
            entry->name = name;
            entry->next = g_seg_cache.buckets[bucket];
            g_seg_cache.buckets[bucket] = entry;
        }
    }
    g_seg_cache.cached_count = omf->segment_count;
}

static void rebuild_seg_cache(omf_file_t *omf) {
    /* Clear cache */
    memset(g_seg_cache.buckets, 0, sizeof(g_seg_cache.buckets));
    g_seg_cache.entry_count = 0;
    g_seg_cache.cached_omf = omf;
    g_seg_cache.cached_count = 0;

    /* Build hash table via incremental update */
    update_seg_cache(omf);
}

static omf_segment_t* find_segment_cached(omf_file_t *omf, const char *name) {
    /* Iteration 53: Smart cache invalidation - only rebuild if OMF changed */
    if (g_seg_cache.cached_omf != omf) {
        /* Different OMF file - full rebuild needed */
        rebuild_seg_cache(omf);
    } else if (g_seg_cache.cached_count < omf->segment_count) {
        /* Same OMF, more segments added - incremental update */
        update_seg_cache(omf);
    }
    /* If cached_count > segment_count, segments were removed - need rebuild */
    else if (g_seg_cache.cached_count > omf->segment_count) {
        rebuild_seg_cache(omf);
    }

    /* O(1) hash lookup.
     *
     * Compare against the CURRENT seg_name via seg_index (not the cached
     * name pointer): the omf->segments array is realloc'd as it grows,
     * so the `entry->name` pointer stored at insertion time becomes
     * stale once a realloc happens.  A stale pointer may still be
     * readable — but it no longer reflects the segment it was meant to
     * name, so a strcmp() against it silently returns wrong results
     * and the lookup misses the real segment.  This miss then causes
     * dir_segment.c to allocate a DUPLICATE segment with a new seg_num,
     * which breaks segment-scoped local-label resolution between
     * passes (symptom: forward @-labels "undefined" in pass 2 even
     * though pass 1 defined them). */
    unsigned int bucket = seg_name_hash(name);
    seg_hash_entry_t *entry = g_seg_cache.buckets[bucket];

    while (entry) {
        if (entry->seg_index < omf->segment_count) {
            const char *current_name = omf->segments[entry->seg_index].seg_name;
            if (current_name && strcmp(current_name, name) == 0) {
                return &omf->segments[entry->seg_index];
            }
        }
        entry = entry->next;
    }

    /* Fallback: the cache is a fixed-size LUT (SEG_CACHE_MAX). Large files
     * (e.g. GS.OS/OS/SCM/SCM.src with 500+ segments across its records and
     * SEG directives) can overflow it, leaving later segments uncached.
     * A missed lookup then causes directive handlers to allocate a new
     * duplicate segment with a fresh seg_num, which breaks segment-scoped
     * local-label resolution between passes. Linear-scan the tail end of
     * the segments array as a fallback so every named segment is findable. */
    if (omf->segment_count > SEG_CACHE_MAX) {
        for (size_t i = SEG_CACHE_MAX; i < omf->segment_count; i++) {
            if (omf->segments[i].seg_name[0] &&
                strcmp(omf->segments[i].seg_name, name) == 0) {
                return &omf->segments[i];
            }
        }
    }

    return NULL;
}

/*===========================================================================
 * Constants
 *===========================================================================*/

#define INITIAL_SEGMENT_CAPACITY 8
#define INITIAL_DATA_CAPACITY    4096
#define INITIAL_RELOC_CAPACITY   64
#define INITIAL_SYMBOL_CAPACITY  64

/*===========================================================================
 * OMF Write Buffer (Iteration 51)
 * Batches multiple small fwrite() calls into single buffered writes
 * Reduces system call overhead by 95%+
 *===========================================================================*/

#define OMF_WRITE_BUF_SIZE 8192

/* Ledger L65-04.  `fp == NULL` puts the buffer in COUNTING mode: it swallows
 * every write and reports the total in `written`.  That lets the segment
 * body be emitted TWICE by the same code -- once to measure, once to write
 * -- so the BYTECNT in the header can never disagree with the bytes that
 * follow it.
 *
 * It used to be a hand-maintained ESTIMATE running in parallel with the
 * emitter, with comments admitting as much (`cRELOC: size varies,
 * estimate`).  That is not a hypothetical hazard: making the extern-ref
 * record variable-length while the estimate still charged a fixed size
 * wrote 27 corpus modules with an inflated BYTECNT, and every test passed.
 * One code path cannot drift from itself. */
typedef struct {
    FILE    *fp;
    uint8_t  buffer[OMF_WRITE_BUF_SIZE];
    size_t   pos;
    size_t   written;    /* total bytes accepted, both modes */
    bool     error;
} omf_write_buf_t;

static void omf_buf_init(omf_write_buf_t *buf, FILE *fp) {
    buf->fp = fp;
    buf->pos = 0;
    buf->written = 0;
    buf->error = false;
}

static void omf_buf_flush(omf_write_buf_t *buf) {
    if (buf->pos > 0 && !buf->error) {
        if (buf->fp && fwrite(buf->buffer, 1, buf->pos, buf->fp) != buf->pos) {
            buf->error = true;
        }
        buf->pos = 0;
    }
}

static void omf_buf_write(omf_write_buf_t *buf, const void *data, size_t len) {
    if (buf->error) return;

    const uint8_t *src = (const uint8_t*)data;

    buf->written += len;

    /* Large writes go directly to file */
    if (len >= OMF_WRITE_BUF_SIZE) {
        omf_buf_flush(buf);
        if (buf->fp && fwrite(src, 1, len, buf->fp) != len) {
            buf->error = true;
        }
        return;
    }

    /* Buffer small writes */
    while (len > 0) {
        size_t avail = OMF_WRITE_BUF_SIZE - buf->pos;
        size_t chunk = (len < avail) ? len : avail;

        memcpy(buf->buffer + buf->pos, src, chunk);
        buf->pos += chunk;
        src += chunk;
        len -= chunk;

        if (buf->pos >= OMF_WRITE_BUF_SIZE) {
            omf_buf_flush(buf);
        }
    }
}

/* Convenience functions for common write patterns */

static void omf_buf_write_byte(omf_write_buf_t *buf, uint8_t val) {
    omf_buf_write(buf, &val, 1);
}

static void omf_buf_write_long(omf_write_buf_t *buf, uint32_t val) {
    uint8_t bytes[4] = {
        val & 0xFF, (val >> 8) & 0xFF,
        (val >> 16) & 0xFF, (val >> 24) & 0xFF
    };
    omf_buf_write(buf, bytes, 4);
}

/* Ledger L65-04.  An external reference is POSITIONAL: the `$EB` record sits in
 * the data stream at the address it patches and OCCUPIES the bytes it patches.
 * There is no record in the format that carries an explicit patch site for an
 * external symbol -- that is what the house record invented, and why nothing
 * else could read a Rosetta object.
 *
 * Symbols do NOT need this: `$E7` GEQU carries a value, so they stay at the end
 * of the segment.  That split is what makes this tractable -- an earlier attempt
 * made BOTH positional and failed on the one symbol whose value is not its
 * position.
 *
 *     $EB numbytes $83 namelen name [$83 n2 name2 $02]
 *         [$81 addend(4) $01] [$81 shift(4) $07] $00
 *
 * Returns the number of data bytes the record consumes. */
static size_t omf_emit_extern_ref(omf_write_buf_t *ob, const omf_extern_ref_t *ref) {
    uint8_t v4[4];
    size_t nl = strlen(ref->name);
    if (nl > 245) nl = 245;
    int is_symdiff = (ref->name2[0] != '\0');
    size_t n2 = 0;
    if (is_symdiff) {
        n2 = strlen(ref->name2);
        if (n2 > 245) n2 = 245;
    }
    if (ref->rel_origin) {
        /* ASM-65: RELEXPR carries a four-byte origin between the count and
         * the expression, as ORCA/M's SKREL writes it. */
        omf_buf_write_byte(ob, OMF_REC_RELEXPR);
        omf_buf_write_byte(ob, ref->size);
        write_u32_le(v4, ref->rel_origin);
        omf_buf_write(ob, v4, 4);
    } else {
        omf_buf_write_byte(ob, ref->expr_op ? ref->expr_op                     /* ASM-220 */
                               : ref->zexpr ? OMF_REC_ZEXPR : OMF_REC_EXPR);   /* ASM-75 */
        omf_buf_write_byte(ob, ref->size);        /* bytes to patch */
    }
    if (ref->postfix_len) {                       /* ASM-229: Asm65816's own postfix */
        omf_buf_write(ob, ref->postfix, ref->postfix_len);
        if (ref->shift != 0) {
            omf_buf_write_byte(ob, 0x81);
            write_u32_le(v4, (uint32_t)(int32_t)(int8_t)ref->shift);
            omf_buf_write(ob, v4, 4);
            omf_buf_write_byte(ob, 0x07);
        }
        omf_buf_write_byte(ob, 0x00);
        return ref->size;
    }
    if (ref->segdisp & 1) {
        omf_buf_write_byte(ob, 0x87);             /* ASM-71: displacement here */
        write_u32_le(v4, ref->disp[0]);
        omf_buf_write(ob, v4, 4);
    } else {
        omf_buf_write_byte(ob, ref->weak ? 0x82 : 0x83);   /* label reference (ASM-225) */
        omf_buf_write_byte(ob, (uint8_t)nl);
        omf_buf_write(ob, ref->name, nl);
    }
    if (ref->segdisp & 2) {
        omf_buf_write_byte(ob, 0x87);
        write_u32_le(v4, ref->disp[1]);
        omf_buf_write(ob, v4, 4);
        omf_buf_write_byte(ob, 0x02);             /* subtract */
    } else if (is_symdiff) {
        omf_buf_write_byte(ob, ref->weak ? 0x82 : 0x83);
        omf_buf_write_byte(ob, (uint8_t)n2);
        omf_buf_write(ob, ref->name2, n2);
        omf_buf_write_byte(ob, 0x02);             /* subtract */
    }
    if (ref->addend != 0) {
        omf_buf_write_byte(ob, 0x81);             /* Value */
        write_u32_le(v4, (uint32_t)ref->addend);
        omf_buf_write(ob, v4, 4);
        omf_buf_write_byte(ob, 0x01);             /* add before byte selection */
    }
    if (ref->shift != 0) {
        omf_buf_write_byte(ob, 0x81);             /* Value */
        write_u32_le(v4, (uint32_t)(int32_t)(int8_t)ref->shift);
        omf_buf_write(ob, v4, 4);
        omf_buf_write_byte(ob, 0x07);             /* shift */
    }
    omf_buf_write_byte(ob, 0x00);                 /* end of expression */
    return ref->size;
}




/*===========================================================================
 * OMF Kind/Record Names
 *===========================================================================*/

static const char* kind_names[] = {
    "CODE", "DATA", "JUMP_TABLE", NULL, "PATHNAME",
    NULL, NULL, NULL, "LIBRARY", NULL,
    NULL, NULL, NULL, NULL, NULL,
    NULL, "INIT", NULL, "DP_STACK", NULL,
    "ABSOLUTE"
};

const char* omf_kind_str(uint16_t kind) {
    uint8_t base = kind & 0xFF;
    if (base < sizeof(kind_names)/sizeof(kind_names[0]) && kind_names[base]) {
        return kind_names[base];
    }
    return "UNKNOWN";
}

const char* omf_record_str(uint8_t rec) {
    /* S-CODEC: the unified record-descriptor table is the single name source. */
    return omf_record_name(rec);
}

/*===========================================================================
 * OMF File Creation/Destruction
 *===========================================================================*/

omf_file_t* omf_file_create(void) {
    omf_file_t *omf = (omf_file_t*)alloc_zero(sizeof(omf_file_t));
    if (!omf) {
        return NULL;
    }

    omf->segments = (omf_segment_t*)alloc_zero(INITIAL_SEGMENT_CAPACITY * sizeof(omf_segment_t));
    if (!omf->segments) {
        free(omf);
        return NULL;
    }

    omf->segment_count = 0;
    omf->segment_capacity = INITIAL_SEGMENT_CAPACITY;
    omf->has_error = false;
    omf->error[0] = '\0';

    return omf;
}

static void free_segment_contents(omf_segment_t *seg) {
    if (!seg) return;
    free(seg->data);
    free(seg->relocs);
    free(seg->intersegs);
    free(seg->symbols);
    free(seg->extern_refs);
    free(seg->def_recs);   /* ASM-227 */
}

void omf_file_free(omf_file_t *omf) {
    if (!omf) {
        return;
    }

    /* Invalidate segment cache if it references this OMF file */
    if (g_seg_cache.cached_omf == omf) {
        memset(g_seg_cache.buckets, 0, sizeof(g_seg_cache.buckets));
        g_seg_cache.entry_count = 0;
        g_seg_cache.cached_omf = NULL;
        g_seg_cache.cached_count = 0;
    }

    for (size_t i = 0; i < omf->segment_count; i++) {
        free_segment_contents(&omf->segments[i]);
    }

    free(omf->segments);
    free(omf);
}

const char* omf_file_get_error(const omf_file_t *omf) {
    if (!omf || !omf->has_error) {
        return NULL;
    }
    return omf->error;
}

/*===========================================================================
 * Segment Functions
 *===========================================================================*/

omf_segment_t* omf_add_segment(omf_file_t *omf, const char *name, uint16_t kind) {
    if (!omf) {
        return NULL;
    }

    /* Ensure capacity */
    if (omf->segment_count >= omf->segment_capacity) {
        size_t new_capacity = omf->segment_capacity * 2;
        omf_segment_t *new_segs = (omf_segment_t*)realloc_safe(
            omf->segments, new_capacity * sizeof(omf_segment_t));
        if (!new_segs) {
            return NULL;
        }
        omf->segments = new_segs;
        omf->segment_capacity = new_capacity;
        /* Zero new entries */
        memset(&omf->segments[omf->segment_count], 0,
               (new_capacity - omf->segment_count) * sizeof(omf_segment_t));
    }

    omf_segment_t *seg = &omf->segments[omf->segment_count];
    memset(seg, 0, sizeof(omf_segment_t));

    /* Initialize header fields */
    seg->version = OMF_VERSION;
    seg->rev = OMF_REVISION;
    seg->num_len = 4;
    seg->bank_size = 0x10000;
    seg->kind = kind;
    seg->seg_num = (uint16_t)(omf->segment_count + 1);

    /* Copy name and cache lengths (Iteration 51) */
    if (name) {
        safe_strcpy(seg->seg_name, name, sizeof(seg->seg_name));
        safe_strcpy(seg->load_name, name, sizeof(seg->load_name));
        seg->seg_name_len = (uint8_t)strlen(seg->seg_name);
        seg->load_name_len = (uint8_t)strlen(seg->load_name);
    } else {
        seg->seg_name_len = 0;
        seg->load_name_len = 0;
    }

    /* Allocate data buffer */
    seg->data = (uint8_t*)malloc(INITIAL_DATA_CAPACITY);
    if (!seg->data) {
        return NULL;
    }
    seg->data_size = INITIAL_DATA_CAPACITY;
    seg->data_len = 0;

    omf->segment_count++;
    return seg;
}

omf_segment_t* omf_get_segment(omf_file_t *omf, size_t index) {
    if (!omf || index >= omf->segment_count) {
        return NULL;
    }
    return &omf->segments[index];
}

omf_segment_t* omf_find_segment(omf_file_t *omf, const char *name) {
    if (!omf || !name) {
        return NULL;
    }

    /* Use cached O(1) lookup (Iteration 49) */
    return find_segment_cached(omf, name);
}

/*===========================================================================
 * Segment Data Functions
 *===========================================================================*/

static int ensure_data_capacity(omf_segment_t *seg, size_t additional) {
    size_t needed = seg->data_len + additional;
    if (needed <= seg->data_size) {
        return 0;
    }

    size_t new_size = seg->data_size * 2;
    if (new_size < needed) {
        new_size = needed;
    }

    uint8_t *new_data = (uint8_t*)realloc_safe(seg->data, new_size);
    if (!new_data) {
        return -1;
    }

    seg->data = new_data;
    seg->data_size = new_size;
    return 0;
}

int omf_segment_append(omf_segment_t *seg, const uint8_t *data, size_t len) {
    if (!seg || (!data && len > 0)) {
        return -1;
    }

    if (len == 0) {
        return 0;
    }

    if (ensure_data_capacity(seg, len) < 0) {
        return -1;
    }

    memcpy(seg->data + seg->data_len, data, len);
    seg->data_len += len;
    return 0;
}

int omf_segment_append_byte(omf_segment_t *seg, uint8_t byte) {
    return omf_segment_append(seg, &byte, 1);
}

/*===========================================================================
 * Relocation Functions
 *===========================================================================*/

int omf_segment_add_reloc(omf_segment_t *seg, uint32_t offset,
                          uint8_t size, uint8_t shift, uint32_t value) {
    if (!seg) {
        return -1;
    }

    /* Ensure capacity */
    if (seg->reloc_count >= seg->reloc_capacity) {
        size_t new_cap = seg->reloc_capacity ? seg->reloc_capacity * 2 : INITIAL_RELOC_CAPACITY;
        omf_reloc_t *new_relocs = (omf_reloc_t*)realloc_safe(
            seg->relocs, new_cap * sizeof(omf_reloc_t));
        if (!new_relocs) {
            return -1;
        }
        seg->relocs = new_relocs;
        seg->reloc_capacity = new_cap;
    }

    omf_reloc_t *r = &seg->relocs[seg->reloc_count];
    r->offset = offset;
    r->size = size;
    r->shift = shift;
    r->value = value;

    seg->reloc_count++;
    return 0;
}

int omf_segment_add_interseg(omf_segment_t *seg, uint32_t offset,
                             uint8_t size, uint8_t shift,
                             uint16_t target_seg, uint32_t target_offset) {
    if (!seg) {
        return -1;
    }

    /* Ensure capacity */
    if (seg->interseg_count >= seg->interseg_capacity) {
        size_t new_cap = seg->interseg_capacity ? seg->interseg_capacity * 2 : INITIAL_RELOC_CAPACITY;
        omf_interseg_t *new_ints = (omf_interseg_t*)realloc_safe(
            seg->intersegs, new_cap * sizeof(omf_interseg_t));
        if (!new_ints) {
            return -1;
        }
        seg->intersegs = new_ints;
        seg->interseg_capacity = new_cap;
    }

    omf_interseg_t *is = &seg->intersegs[seg->interseg_count];
    is->offset = offset;
    is->size = size;
    is->shift = shift;
    is->seg_num = target_seg;
    is->seg_offset = target_offset;
    is->file_num = 1;  /* cINTERSEG/API references are within the current file. */

    seg->interseg_count++;
    return 0;
}

int omf_segment_add_symbol(omf_segment_t *seg, const char *name,
                           uint32_t value, bool exported) {
    if (!seg || !name) {
        return -1;
    }

    /* Ensure capacity */
    if (seg->symbol_count >= seg->symbol_capacity) {
        size_t new_cap = seg->symbol_capacity ? seg->symbol_capacity * 2 : INITIAL_SYMBOL_CAPACITY;
        omf_symbol_t *new_syms = (omf_symbol_t*)realloc_safe(
            seg->symbols, new_cap * sizeof(omf_symbol_t));
        if (!new_syms) {
            return -1;
        }
        seg->symbols = new_syms;
        seg->symbol_capacity = new_cap;
    }

    omf_symbol_t *s = &seg->symbols[seg->symbol_count];
    safe_strcpy(s->name, name, sizeof(s->name));
    s->name_len = (uint8_t)strlen(s->name);  /* Iteration 51: Cache length */
    s->value = value;
    s->exported = exported;
    s->type = 'N';
    s->seg_num = 0;
    s->is_absolute = false;
    s->is_entry = false;
    s->is_private = false;

    seg->symbol_count++;
    return 0;
}

int omf_segment_add_extern_ref(omf_segment_t *seg, uint32_t offset,
                                uint8_t size, uint8_t shift, const char *name) {
    return omf_segment_add_extern_ref_addend(seg, offset, size, shift, name, 0);
}

int omf_segment_mark_extern_zexpr(omf_segment_t *seg, uint32_t offset) {
    if (!seg) return -1;
    for (size_t i = 0; i < seg->extern_ref_count; i++) {
        omf_extern_ref_t *r = &seg->extern_refs[i];
        if (r->offset == offset && r->rel_origin == 0 && r->name2[0] == '\0' &&
            r->segdisp == 0) {
            r->zexpr = 1;
            return 0;
        }
    }
    return -1;
}

int omf_segment_add_def_record(omf_segment_t *seg, const omf_def_record_t *d) {
    if (!seg || !d) return -1;
    if (seg->def_rec_count >= seg->def_rec_capacity) {
        size_t new_cap = seg->def_rec_capacity ? seg->def_rec_capacity * 2 : 16;
        omf_def_record_t *n = (omf_def_record_t*)realloc_safe(
            seg->def_recs, new_cap * sizeof(omf_def_record_t));
        if (!n) return -1;
        seg->def_recs = n;
        seg->def_rec_capacity = new_cap;
    }
    seg->def_recs[seg->def_rec_count++] = *d;
    return 0;
}

int omf_segment_add_extern_ref_addend(omf_segment_t *seg, uint32_t offset,
                                     uint8_t size, uint8_t shift,
                                     const char *name, int32_t addend) {
    if (!seg || !name) {
        return -1;
    }

    /* A patch site has one external relocation.  Multi-pass assembly and
     * expression lowering can rediscover the same reference; serializing it
     * twice produces duplicate load-time relocations and makes otherwise
     * deterministic OMF depend on phase history. */
    for (size_t i = 0; i < seg->extern_ref_count; i++) {
        const omf_extern_ref_t *existing = &seg->extern_refs[i];
        if (existing->offset == offset && existing->size == size &&
            existing->shift == shift && existing->addend == addend &&
            existing->name2[0] == '\0' && existing->rel_origin == 0 &&
            existing->segdisp == 0 && existing->postfix_len == 0 &&   /* ASM-229 */
            strcmp(existing->name, name) == 0) {
            return 0;
        }
    }

    /* Ensure capacity */
    if (seg->extern_ref_count >= seg->extern_ref_capacity) {
        size_t new_cap = seg->extern_ref_capacity ? seg->extern_ref_capacity * 2 : 16;
        omf_extern_ref_t *new_refs = (omf_extern_ref_t*)realloc_safe(
            seg->extern_refs, new_cap * sizeof(omf_extern_ref_t));
        if (!new_refs) {
            return -1;
        }
        seg->extern_refs = new_refs;
        seg->extern_ref_capacity = new_cap;
    }

    omf_extern_ref_t *ref = &seg->extern_refs[seg->extern_ref_count];
    ref->offset = offset;
    ref->size = size;
    ref->shift = shift;
    ref->addend = addend;
    safe_strcpy(ref->name, name, sizeof(ref->name));
    ref->name2[0] = '\0';   /* single-symbol by default (realloc'd mem is dirty) */
    ref->rel_origin = 0;
    ref->segdisp = 0;
    ref->disp[0] = ref->disp[1] = 0;
    ref->zexpr = 0;
    ref->expr_op = 0;
    ref->weak = 0;          /* ASM-225 */
    ref->postfix_len = 0;   /* ASM-229 */

    seg->extern_ref_count++;
    return 0;
}

int omf_segment_add_extern_postfix(omf_segment_t *seg, uint32_t offset, uint8_t size,
                                   uint8_t shift, const char *name,
                                   const uint8_t *postfix, uint8_t postfix_len) {
    if (!seg || !name || !postfix || !postfix_len || postfix_len > sizeof(seg->extern_refs[0].postfix))
        return -1;
    for (size_t i = 0; i < seg->extern_ref_count; i++) {   /* one record per patch site */
        const omf_extern_ref_t *e = &seg->extern_refs[i];
        if (e->offset == offset && e->size == size && e->shift == shift &&
            e->postfix_len == postfix_len && memcmp(e->postfix, postfix, postfix_len) == 0)
            return 0;
    }
    size_t before = seg->extern_ref_count;
    /* A placeholder addend keeps the base routine from merging it with a plain
     * reference at the same site; the postfix replaces it below. */
    if (omf_segment_add_extern_ref_addend(seg, offset, size, shift, name, 0x7FFFFFFF) != 0)
        return -1;
    if (seg->extern_ref_count != before + 1) return -1;
    omf_extern_ref_t *ref = &seg->extern_refs[before];
    ref->addend = 0;
    ref->postfix_len = postfix_len;
    memcpy(ref->postfix, postfix, postfix_len);
    return 0;
}

int omf_segment_add_extern_relref(omf_segment_t *seg, uint32_t offset,
                                  uint8_t size, const char *name,
                                  int32_t addend, uint8_t origin) {
    if (!seg || !name || origin == 0) return -1;
    for (size_t i = 0; i < seg->extern_ref_count; i++) {
        const omf_extern_ref_t *existing = &seg->extern_refs[i];
        if (existing->offset == offset && existing->rel_origin == origin &&
            existing->size == size && existing->addend == addend &&
            strcmp(existing->name, name) == 0)
            return 0;
    }
    /* Appended through the ordinary adder, whose duplicate check never
     * matches a relative reference, then marked relative. */
    size_t before = seg->extern_ref_count;
    if (omf_segment_add_extern_ref_addend(seg, offset, size, 0, name, addend) != 0)
        return -1;
    if (seg->extern_ref_count == before) return -1;
    seg->extern_refs[seg->extern_ref_count - 1].rel_origin = origin;
    return 0;
}

/* Record a two-symbol difference (`plus - minus`) as an extern_ref carrying the
 * subtracted base in name2. The writer emits it as PushLabel(plus)
 * [+shift/off/size] PushLabel(minus) Sub.  No asmiigs caller since ledger
 * ASM-185. */
int omf_segment_add_symdiff(omf_segment_t *seg, uint32_t offset,
                            uint8_t size, uint8_t shift,
                            const char *plus, const char *minus) {
    if (!seg || !plus || !minus) return -1;
    if (omf_segment_add_extern_ref(seg, offset, size, shift, plus) != 0) return -1;
    omf_extern_ref_t *ref = &seg->extern_refs[seg->extern_ref_count - 1];
    safe_strcpy(ref->name2, minus, sizeof(ref->name2));
    return 0;
}

int omf_segment_add_diff_ref(omf_segment_t *seg, uint32_t offset, uint8_t size,
                             uint8_t shift, const char *plus, uint32_t plus_disp,
                             const char *minus, uint32_t minus_disp,
                             int32_t addend) {
    if (!seg || (!plus && !minus)) return -1;
    for (size_t i = 0; i < seg->extern_ref_count; i++) {
        const omf_extern_ref_t *e = &seg->extern_refs[i];
        if (e->offset == offset && e->size == size && e->shift == shift &&
            e->addend == addend && e->rel_origin == 0 &&
            e->segdisp == (uint8_t)((plus ? 0 : 1) | (minus ? 0 : 2)) &&
            (plus ? strcmp(e->name, plus) == 0 : e->disp[0] == plus_disp) &&
            (minus ? strcmp(e->name2, minus) == 0 : e->disp[1] == minus_disp))
            return 0;
    }
    /* The ordinary adder grows the array and clears the new fields.  No plain
     * ref has an empty name, so its duplicate check cannot swallow this one. */
    size_t before = seg->extern_ref_count;
    if (omf_segment_add_extern_ref_addend(seg, offset, size, shift, "", addend) != 0 ||
        seg->extern_ref_count == before)
        return -1;
    if (plus) safe_strcpy(seg->extern_refs[before].name, plus,
                          sizeof(seg->extern_refs[0].name));
    omf_extern_ref_t *ref = &seg->extern_refs[seg->extern_ref_count - 1];
    if (!plus) { ref->segdisp |= 1; ref->disp[0] = plus_disp; }
    if (minus) safe_strcpy(ref->name2, minus, sizeof(ref->name2));
    else { ref->segdisp |= 2; ref->disp[1] = minus_disp; }
    return 0;
}

int omf_segment_add_segdisp_ref(omf_segment_t *seg, uint32_t offset, uint8_t size,
                                uint8_t shift, uint32_t disp, int32_t addend) {
    if (!seg) return -1;
    for (size_t i = 0; i < seg->extern_ref_count; i++) {
        const omf_extern_ref_t *e = &seg->extern_refs[i];
        if (e->offset == offset && e->size == size && e->shift == shift &&
            e->addend == addend && e->rel_origin == 0 && e->segdisp == 1 &&
            e->name2[0] == '\0' && e->disp[0] == disp)
            return 0;
    }
    size_t before = seg->extern_ref_count;
    if (omf_segment_add_extern_ref_addend(seg, offset, size, shift, "", addend) != 0 ||
        seg->extern_ref_count == before)
        return -1;
    omf_extern_ref_t *ref = &seg->extern_refs[before];
    ref->segdisp = 1;
    ref->disp[0] = disp;
    return 0;
}

int omf_segment_finalize(omf_segment_t *seg) {
    if (!seg) {
        return -1;
    }

    /* Update length field to match actual data */
    seg->length = (uint32_t)seg->data_len;

    /* Update byte_count (header size + body size)
     * Header: canonical OMF v2.1 = 44 fixed + 10-byte LOADNAME + Pascal SEGNAME (1 + name_len).
     *   (Was a -1-shifted "lib65816" 49-byte header missing the +0C reserved byte + DISPNAME/DISPDATA.)
     * Body: data + END record + relocation records
     * Use the ACTUAL segment-name length (what write_pstring emits), not the cached
     * seg_name_len — they can desync (e.g. the "~"-prefixed name), and a wrong DISPDATA
     * makes the linker mis-parse the body + drop the relocations.
     */
    size_t actual_seg_name_len = strlen(seg->seg_name);
    if (actual_seg_name_len > 255) actual_seg_name_len = 255;
    size_t header_size = 44 + 10 + 1 + actual_seg_name_len;
    size_t body_size = seg->data_len + 1;  /* Data + END record */

    /* Add space for LCONST header if needed */
    if (seg->data_len > 0xDF) {
        body_size += 5;  /* LCONST opcode + 4-byte length */
    } else if (seg->data_len > 0) {
        body_size += 1;  /* CONST opcode */
    }

    /* Add relocation records */
    body_size += seg->reloc_count * 8;     /* cRELOC: size varies, estimate */
    body_size += seg->interseg_count * 12; /* cINTERSEG: size varies, estimate */

    /* Add symbol records (GLOBAL/ENTRY) - use cached name_len */
    for (size_t i = 0; i < seg->symbol_count; i++) {
        body_size += 1 + seg->symbols[i].name_len + 5;  /* GLOBAL record */
    }

    seg->byte_count = (uint32_t)(header_size + body_size);

    return 0;
}

/*===========================================================================
 * OMF Validation
 *===========================================================================*/

bool omf_is_valid(const uint8_t *data, size_t len) {
    if (!data || len < OMF_HEADER_SIZE) {
        return false;
    }

    /* Check byte count is reasonable */
    uint32_t byte_count;
    uint16_t kind_unused;
    const char *geo_err;
    if (!omf_segment_geometry(data, len, &byte_count, &kind_unused, &geo_err))   /* L65-19 */
        return false;
    if (byte_count < OMF_HEADER_SIZE || byte_count > len) {
        return false;
    }

    /* Check version (canonical OMF: VERSION at offset 15). */
    uint8_t version = data[15];
    if (version != 1 && version != 2) {
        return false;
    }

    return true;
}

/*===========================================================================
 * Expression Evaluation (minimal stub for EXPR/LEXPR record parsing)
 *===========================================================================*/

int32_t omf_eval_expression(const uint8_t *expr_data, size_t expr_len,
                            const omf_file_t *omf, uint32_t pc) {
    (void)omf;
    (void)pc;
    if (!expr_data || expr_len == 0) return 0;

    /* Simple constant extraction: if expression is just a push-constant,
     * return its value. Otherwise return 0 (unresolvable at read time). */
    if (expr_len >= 5 && expr_data[0] == 0x00) {
        /* Opcode 0x00 = push 4-byte constant.
         * R11: assemble in uint32_t (defined wrapping) before the int32_t cast.
         * `expr_data[4] << 24` in `int` is signed-left-shift UB when bit 7 of
         * expr_data[4] is set (result > INT_MAX). Mirror read_u32_le. */
        return (int32_t)((uint32_t)expr_data[1] | ((uint32_t)expr_data[2] << 8) |
                         ((uint32_t)expr_data[3] << 16) | ((uint32_t)expr_data[4] << 24));
    }
    if (expr_len >= 3 && expr_data[0] == 0x01) {
        /* Opcode 0x01 = push 2-byte constant */
        return (int32_t)(int16_t)(expr_data[1] | (expr_data[2] << 8));
    }
    if (expr_len >= 2 && expr_data[0] == 0x02) {
        /* Opcode 0x02 = push 1-byte constant */
        return (int32_t)(int8_t)expr_data[1];
    }
    return 0;
}

/*===========================================================================
 * I-EXPR: General OMF expression stack machine.
 *
 * An independent implementation of the ORCA-compatible OMF expression
 * semantics: a postfix walk over the byte-opcode stream onto a bounded operand
 * stack of {value, reloc, seg} cells. Arithmetic is uint32 wrapping (mod 2^32)
 * to avoid signed-overflow UB while matching the 65816 4-byte ALU. Every read
 * is length-checked (the foreign-input hardening the old stub lacked).
 *===========================================================================*/

#define OMF_EXPR_MAXTERM 16

/* uint32 wrapping helpers (defined behavior; matches the 65816 4-byte ALU, mod-2^32). */
static inline uint32_t omf_u32_add(uint32_t a, uint32_t b) { return (uint32_t)(a + b); }
static inline uint32_t omf_u32_sub(uint32_t a, uint32_t b) { return (uint32_t)(a - b); }
static inline uint32_t omf_u32_mul(uint32_t a, uint32_t b) { return (uint32_t)(a * b); }

/* Read a 1-byte name-length-prefixed label from expr[pos]; copies into name[256]
 * and advances *pos past (lenbyte + name bytes). Returns false on truncation. */
static bool omf_expr_read_name(const uint8_t *expr, size_t expr_len, size_t *pos,
                               char *name, size_t name_cap) {
    if (*pos >= expr_len) return false;
    uint8_t nlen = expr[*pos];
    if (*pos + 1 + nlen > expr_len) return false;
    size_t copy = nlen < (name_cap - 1) ? nlen : (name_cap - 1);
    memcpy(name, expr + *pos + 1, copy);
    name[copy] = '\0';
    *pos += 1 + nlen;
    return true;
}

/* Ledger L65-01.  See the header for the framing and for the ORCA-library
 * measurement that settled it.  Operand widths: $80 absolute and $81
 * relative and $87 displacement carry NUMLEN bytes; $82..$86 carry a label
 * (LABLEN bytes, or a length-prefixed string when LABLEN is 0); every
 * operator byte $01..$12 carries none. */
size_t omf_expr_span(const uint8_t *expr, size_t avail,
                     uint8_t numlen, uint8_t lablen) {
    size_t i = 0;
    if (!expr) return 0;
    while (i < avail) {
        uint8_t op = expr[i++];
        if (op == 0x00) return i;                 /* includes the terminator */
        if (op >= 0x01 && op <= 0x12) continue;   /* operator: no operand */
        if (op == 0x80) {
            continue;                             /* PCounter: no operand */
        } else if (op == 0x81 || op == 0x87) {
            i += numlen;                          /* Value / SegDisp */
        } else if (op >= 0x82 && op <= 0x86) {
            if (lablen == 0) {
                if (i >= avail) return 0;
                i += 1 + (size_t)expr[i];
            } else {
                i += lablen;
            }
        } else {
            return 0;                             /* not part of the format */
        }
        if (i > avail) return 0;
    }
    return 0;                                     /* no terminator: truncated */
}

/* Ledger L65-04.  The bytes after a symbol name have two layouts and they
 * CANNOT be told apart one record at a time:
 *
 *   format : length(2) type(1) private(1)      -- 4 bytes
 *   house  : type(1) private(1) value(3)       -- 5 bytes
 *
 * The type is an ASCII letter, so the obvious test is where the letter sits.
 * It is not decidable: ORCALib's `~str` carries `53 00 53 00`, a length
 * attribute of 83 whose low byte is also 'S', so it looks like the house
 * layout; and a Rosetta symbol at address $000156 carries `4E 00 56 01 00`,
 * whose value's low byte is 'V', so it looks like the format layout.  Both
 * cases are real and both were hit.
 *
 * The segment's own BYTECNT decides it.  Walk the record stream with each
 * stride and keep the one that lands exactly on the end: a wrong stride
 * desynchronises and cannot arrive there except by coincidence.  When both
 * land, prefer the house stride -- that is what this toolchain writes, so it
 * is the commoner file, and the ambiguity is then harmless by construction.
 *
 * `body` starts at DISPDATA; `body_len` is the record area's length. */
/* Ledger L65-06.  THE record-stride table.  There used to be three -- one in
 * `omf.c`, one in `liblink.c`, one in `dump.c` -- each hand-maintained, and
 * nothing checked they agreed.  A format correction therefore had to be
 * applied three times, and on 2026-08-30 the same defect recurred twice in one
 * day for exactly that reason: L65-01 fixed `$F3` LEXPR framing in two readers
 * and missed liblink's, and L65-03 taught the symbol-layout probe to one
 * handler and missed `ll_local`.  Both times the miss was silent -- the linker
 * fell back to raw data and exited zero.
 *
 * `omf_record_stride` is the single answer to "how long is this record".  It
 * returns the total length INCLUDING the opcode byte, or 0 if the record is
 * truncated or the opcode is not part of the format.  `sym_tail` is 4 for the
 * format symbol layout and 5 for the house one (see `omf_probe_sym_tail`).
 *
 * `rec` points AT the opcode; `avail` is what remains in the segment. */
size_t omf_record_stride(const uint8_t *rec, size_t avail,
                         uint8_t numlen, size_t sym_tail) {
    omf_record_layout_t layout = { sym_tail, false, false, NULL };
    return omf_record_stride_ex(rec, avail, numlen, &layout);
}

size_t omf_record_stride_ex(const uint8_t *rec, size_t avail,
                            uint8_t numlen, const omf_record_layout_t *layout) {
    size_t sym_tail = layout->sym_tail;
    if (!rec || avail == 0) return 0;
    uint8_t op = rec[0];
    size_t i = 1;                       /* past the opcode */

    if (op == 0x00) return 1;           /* END */
    if (op <= 0xDF) { i += op; return (i <= avail) ? i : 0; }

    switch (op) {
    case 0xE0: case 0xE1: case 0xF1:    /* ALIGN / ORG / DS */
        i += numlen;
        break;
    case 0xE2:                          /* RELOC */
        i += 2 + (size_t)numlen * 2;
        break;
    case 0xE3:                          /* INTERSEG */
        i += 4 + (size_t)numlen * 2 + 2;
        break;
    case 0xE4: case 0xE5:               /* USING / STRONG */
        if (i >= avail) return 0;
        i += 1 + (size_t)rec[i];
        break;
    case 0xE6: case 0xEF:              /* GLOBAL / LOCAL */
        if (i >= avail) return 0;
        i += 1 + (size_t)rec[i] + sym_tail;
        break;
    case 0xF4: {
        omf_rec_t entry;
        return omf_entry_decode(rec, avail, layout->standard_entry, &entry);
    }
    case 0xE7: case 0xF0: {             /* GEQU / EQU: symbol + expression */
        if (i >= avail) return 0;
        /* Ledger L65-07.  GEQU/EQU always carry the FOUR-byte attribute
         * block -- length(2) type(1) private(1) -- because their value lives
         * in the expression that follows.  Only $E6/$EF have two layouts, the
         * house one cramming a 3-byte value in place of the length attribute.
         * This table applied `sym_tail` to all four opcodes, so on any object
         * read with the house stride it over-counted a GEQU by one.  All three
         * readers had it right; the canonical table did not.  Found by the
         * fuzzer on its first run -- the self-check reported the disagreement
         * and the readers were the majority. */
        /* L65-19: the length attribute is one byte in OMF v1 (sym_tail 3). */
        i += 1 + (size_t)rec[i] + (sym_tail == 3 ? 3 : 4);
        if (i > avail) return 0;
        size_t sp = omf_expr_span(rec + i, avail - i, numlen, 0);
        if (sp == 0) return 0;
        i += sp;
        break;
    }
    case 0xE8:                          /* MEM */
        /* Ledger L65-08.  This said `numlen * 2` -- a two-address memory
         * RANGE -- while `enc_mem` writes `opcode + u32`, `dec_mem` reads
         * exactly that, and dump.c and liblink.c both stride 5.  The
         * canonical table is meant to be the one answer the three readers
         * are checked against, so a table that disagrees with all of them
         * turns the L65-06 self-check into a false alarm on any object
         * carrying a MEM record.
         *
         * Found by `fuzz_omf_readers` mutating an opcode to $E8: all three
         * readers reported the same disagreement against the table, which
         * is the signature of the table being wrong rather than a reader.
         * Fixed to match the writer.  NOTE the evidence is internal only:
         * no object available here -- not ORCALib, PasLib, BASICLib, nor
         * anything this toolchain emits -- contains a real $E8, so nothing
         * external settles whether Apple's MEM carries one address or two.
         * Written as a fixed 4 rather than `numlen` because that is what
         * `enc_mem` emits unconditionally; keying it to numlen would
         * reintroduce the disagreement the moment numlen != 4. */
        i += 4;
        break;
    case 0xEB: case 0xEC: case 0xED:    /* EXPR / ZEXPR / BEXPR */
    case 0xEE: case 0xF3: {             /* RELEXPR / LEXPR */
        if (i >= avail) return 0;
        i += 1;                         /* numbytes */
        /* RELEXPR alone carries an ORIGIN between the count and the
         * expression.  Read off ORCALib's `fscanf`:
         *     EE | 02 | 02 00 00 00 | 83 06 '~scanf' ...
         * -- two bytes to patch, origin 2, then the label reference.  Both
         * readers used to take the origin AS the expression and stop four
         * bytes in; this table had the two fields the other way round.
         * Ledger L65-06 -- found by the reader-agreement check, not by a
         * test that knew what to look for. */
        if (op == 0xEE) i += numlen;    /* origin */
        if (i > avail) return 0;
        size_t sp = omf_expr_span(rec + i, avail - i, numlen, 0);
        if (sp == 0) return 0;
        i += sp;
        break;
    }
    case 0xF2:                          /* LCONST */
        if (i + 4 > avail) return 0;
        i += (size_t)numlen + read_u32_le(rec + i);
        break;
    case 0xF5:                          /* cRELOC */
        i += 6;
        break;
    case 0xF6:                          /* cINTERSEG */
        i += 7;
        break;
    case 0xF7:                          /* SUPER */
        if (i + 4 > avail) return 0;
        i += (size_t)numlen + read_u32_le(rec + i);
        break;
    default:
        return 0;                       /* not part of the format */
    }
    return (i <= avail) ? i : 0;
}

/* Walk a whole segment body with a given symbol stride and report whether the
 * record stream lands EXACTLY on its end. */
static bool omf_walk_fits(const uint8_t *body, size_t body_len,
                          uint8_t numlen, size_t sym_tail) {
    size_t i = 0;
    while (i < body_len) {
        size_t n = omf_record_stride(body + i, body_len - i, numlen, sym_tail);
        if (n == 0) return false;
        if (body[i] == 0x00) return i + n == body_len;
        i += n;
    }
    return false;                              /* ran out with no END */
}

/* Ledger L65-14.  When BOTH strides walk the segment cleanly, the fit tells you
 * nothing and the tie has to be broken on evidence.  `rd_global` already names
 * the evidence -- "the type is an ASCII letter, so its POSITION discriminates"
 * -- and the probe was not using it:
 *
 *     format : name  length(2) type(1) private(1)     type at name+2
 *     house  : name  type(1)   private(1) value(3)    type at name+0
 *
 * Only the FIRST $E6/$EF record can be examined, because every record before it
 * strides identically under both tails and every record after it does not.
 * Historical Rosetta ENTRY has a fixed five-byte tail under both walks.
 *
 * Measured on ORCA's shipped libraries, the only format-layout objects
 * available: 124 of 124 $E6/$EF records carry an ASCII letter at name+2 (S, N,
 * A, I, H) and all but one carry a non-letter at name+0 (mostly $00/$02/$04,
 * the low byte of the length attribute).  The discriminator is not marginal. */
static size_t omf_probe_sym_layout(const uint8_t *body, size_t body_len,
                                   uint8_t numlen) {
    size_t i = 0;
    while (i < body_len) {
        uint8_t op = body[i];
        if (op == 0x00) return 0;
        if (op == 0xE6 || op == 0xEF) {
            if (i + 1 >= body_len) return 0;
            size_t after = i + 2 + (size_t)body[i + 1];
            if (after + 4 > body_len) return 0;
            bool house_type = OMF_IS_ALPHA(body[after]);
            bool fmt_type   = OMF_IS_ALPHA(body[after + 2]);
            if (fmt_type && !house_type) return 4;
            if (house_type && !fmt_type) return 5;
            return 0;                          /* both or neither: no evidence */
        }
        /* Records before the first symbol stride the same either way, so the
         * tail passed here cannot change where we land. */
        size_t n = omf_record_stride(body + i, body_len - i, numlen, 5);
        if (n == 0) return 0;
        i += n;
    }
    return 0;
}

size_t omf_probe_sym_tail(const uint8_t *body, size_t body_len, uint8_t numlen) {
    bool house = omf_walk_fits(body, body_len, numlen, 5);
    bool fmt   = omf_walk_fits(body, body_len, numlen, 4);
    if (house && fmt) {
        /* L65-14: ambiguous, so ask the record itself rather than preferring
         * one by habit.  Without this, a conformant object whose walk happens
         * to fit the house stride is read with a symbol layout it does not
         * have, and the three bytes taken as the address are the type byte and
         * whatever followed it.  Silent: the walk still lands on END, so every
         * structural check passes. */
        size_t decided = omf_probe_sym_layout(body, body_len, numlen);
        if (decided) return decided;
    }
    if (house) return 5;
    if (fmt) return 4;
    return 5;                                  /* neither fits: keep today's */
}

/* Four candidate walks: the ENTRY framing and GLOBAL/LOCAL framing
 * are independent. A valid alternative is evidence of ambiguity, not license
 * to prefer whichever writer happens to be local. Exact boundary exhaustion
 * also preserves historical ENTRY-only objects without END (guard-page test). */
static bool omf_layout_walk(const uint8_t *body, size_t len, uint8_t numlen,
                             omf_record_layout_t *layout, size_t *type_hint) {
    size_t pos = 0;
    bool saw_symbol = false;
    *type_hint = 0;
    while (pos < len) {
        uint8_t op = body[pos];
        if (op == OMF_REC_ENTRY) layout->has_entry = true;
        if ((op == OMF_REC_GLOBAL || op == OMF_REC_LOCAL) && !saw_symbol &&
            pos + 1 < len) {
            saw_symbol = true;
            size_t after = pos + 2 + body[pos + 1];
            if (after + 4 <= len) {
                bool house = OMF_IS_ALPHA(body[after]);
                bool format = OMF_IS_ALPHA(body[after + 2]);
                if (house != format) *type_hint = format ? 4 : 5;
            }
        }
        size_t n = omf_record_stride_ex(body + pos, len - pos, numlen, layout);
        if (!n) return false;
        pos += n;
        if (op == OMF_REC_END) return pos == len;
    }
    return true;
}

/* Semantic validation follows framing selection. Rejecting a candidate while
 * probing could reinterpret an invalid canonical name or missing END as a
 * different historical record, turning refusal into silent symbol corruption. */
static const char *omf_entry_layout_error(const uint8_t *body, size_t len,
                                         uint8_t numlen,
                                         const omf_record_layout_t *layout) {
    size_t pos = 0;
    while (pos < len) {
        uint8_t op = body[pos];
        size_t n = omf_record_stride_ex(body + pos, len - pos, numlen, layout);
        if (!n) return "Truncated ENTRY ($F4) record stream";
        if (op == OMF_REC_ENTRY) {
            omf_rec_t entry;
            if (!omf_entry_decode(body + pos, len - pos,
                                   layout->standard_entry, &entry))
                return "Truncated ENTRY ($F4) record";
            if (memchr(entry.name, 0, entry.name_len))
                return "ENTRY ($F4) symbol contains an embedded NUL";
        }
        if (op == OMF_REC_END) return NULL;
        pos += n;
    }
    return layout->standard_entry
        ? "Canonical ENTRY ($F4) record stream is missing END" : NULL;
}

bool omf_probe_record_layout(const uint8_t *body, size_t body_len,
                             uint8_t numlen, omf_record_layout_t *layout) {
    omf_record_layout_t candidates[4];
    bool fits[4], any_entry = false, any_fit = false, valid_entry = false;
    size_t hints[4];
    for (size_t k = 0; k < 4; k++) {
        candidates[k].sym_tail = 4 + (k & 1);
        candidates[k].standard_entry = k < 2;
        candidates[k].has_entry = false;
        candidates[k].entry_error = NULL;
        fits[k] = omf_layout_walk(body, body_len, numlen, &candidates[k], &hints[k]);
        /* The first symbol's type position is independent evidence. A walk
         * contradicted by it cannot turn an operand F4 into a real ENTRY.
         * Pascal string code supplied a real case where both walks hit END. */
        if (hints[k] && hints[k] != candidates[k].sym_tail) fits[k] = false;
        any_entry |= candidates[k].has_entry;
        any_fit |= fits[k];
        valid_entry |= fits[k] && candidates[k].has_entry;
    }
    /* A failed alternative walk may land on an operand byte equal to F4.
     * It is not evidence that a coherently framed, ENTRY-free body has ENTRY. */
    if (any_fit && !valid_entry) any_entry = false;
    layout->has_entry = any_entry;
    layout->standard_entry = false;
    layout->entry_error = NULL;
    layout->sym_tail = 5;
    if (!any_entry) {
        layout->sym_tail = omf_probe_sym_tail(body, body_len, numlen);
        return true;
    }
    bool standard = fits[0] || fits[1], legacy = fits[2] || fits[3];
    if (standard == legacy) {
        layout->entry_error = "Ambiguous or truncated ENTRY ($F4) record framing";
        return false; /* both valid, or neither valid */
    }
    size_t first = standard ? 0 : 2;
    size_t chosen = fits[first] ? first : first + 1;
    if (fits[first] && fits[first + 1]) {
        size_t hint = hints[first];
        chosen = hint == 4 ? first : first + 1;
    }
    *layout = candidates[chosen];
    layout->entry_error = omf_entry_layout_error(body, body_len, numlen, layout);
    return layout->entry_error == NULL;
}

/* Ledger L65-19.  OMF version 1 -- the format "used by ... early versions of
 * ORCA/M and the Apple Programmer's Workshop on the Apple IIGS" (ORCA/M 2.0
 * manual, Appendix B p. 487) -- was read as version 2, so linkiigs refused
 * every APW 1.0 object as "truncated or corrupt OMF: ... declares BYTECNT 1"
 * and dumpiigs walked none of it.  The same page says the ORCA linker and
 * utilities accept versions 1, 2 and 2.1.  Three fields differ, each attested
 * by APW's own objects (BUSY.ROOT: `01 00 00 00` at +0, TYPE $00 at +$0C,
 * VERSION 1 at +$0F, END then zero fill to 512 bytes):
 *
 *   +$00  BLOCKCOUNT: 512-byte blocks, not bytes (p. 489)
 *   +$0C  TYPE, one byte: bits 0-4 the type, 5 position-independent,
 *         6 private, 7 dynamic (p. 489).  Version 2 keeps the type in KIND
 *         bits 0-4 and moves those attributes to bits 13/14/15 (p. 490).
 *   GLOBAL / LOCAL / GEQU / EQU: the length attribute is one byte (p. 494).
 *
 * Only VERSION == 1 takes this path; every other value is read as before.
 * NUMLEN other than 4 is refused rather than guessed -- no such v1 file has
 * been seen (tool_gap).  LABLEN is "zero to ten" (p. 490); APW 1.0's load
 * files use 10 (ledger L65-20), so above 10 is outside the format. */
bool omf_segment_geometry(const uint8_t *hdr, size_t avail, uint32_t *seg_size,
                          uint16_t *kind, const char **error) {
    *error = NULL;
    if (!hdr || avail < 22) {
        *error = "OMF segment header truncated";
        return false;
    }
    uint32_t count = read_u32_le(hdr);
    if (hdr[15] != 1) {
        *seg_size = count;
        *kind = read_u16_le(hdr + 20);
        return true;
    }
    if (count == 0 || count > 0xFFFFFFFFu / 512u) {
        *error = "OMF version 1 segment declares an impossible BLOCKCOUNT";
        return false;
    }
    if (hdr[14] != 4) {
        *error = "OMF version 1 segment with NUMLEN != 4 is not supported (tool_gap)";
        return false;
    }
    if (hdr[13] > 10) {
        *error = "OMF version 1 segment declares LABLEN above 10 (the format allows "
                 "zero to ten)";
        return false;
    }
    uint8_t type = hdr[12];
    /* v1 type $11 (absolute-bank) has no v2 type code; version 2 states it as
     * the absolute-bank attribute (KIND bit 11) on a code segment.
     * inference_only: no v1 absolute-bank segment has been seen. */
    uint16_t base = (type & 0x1F) == 0x11 ? 0x0800 : (uint16_t)(type & 0x1F);
    *seg_size = count * 512u;
    *kind = (uint16_t)(base | ((uint16_t)(type & 0xE0) << 8));
    return true;
}

/* Ledger L65-20.  Does this record carry a label?  The symbol records always
 * do; an expression record does when its expression names one ($82..$86). */
static bool omf_record_names_label(const uint8_t *rec, size_t avail, uint8_t numlen) {
    uint8_t op = rec[0];
    size_t i;
    switch (op) {
    case 0xE4: case 0xE5: case 0xE6: case 0xE7: case 0xEF: case 0xF0: case 0xF4:
        return true;                    /* USING STRONG GLOBAL GEQU LOCAL EQU ENTRY */
    case 0xEB: case 0xEC: case 0xED: case 0xF3:
        i = 2;                          /* op, byte count, expression */
        break;
    case 0xEE:
        i = 2 + (size_t)numlen;         /* RELEXPR: op, byte count, offset, expression */
        break;
    default:
        return false;
    }
    while (i < avail) {
        uint8_t e = rec[i++];
        if (e == 0x00) return false;
        if (e >= 0x82 && e <= 0x86) return true;
        if (e == 0x81 || e == 0x87) i += numlen;
        else if (!(e <= 0x12 || e == 0x80)) return false;   /* stride reports it */
    }
    return false;
}

size_t omf_read_label(const uint8_t *p, size_t avail, uint8_t lablen,
                      char *out, size_t cap) {
    size_t n, used;
    if (cap) out[0] = '\0';
    if (!p) return 0;
    if (lablen == 0) {
        if (avail < 1 || avail < 1 + (size_t)p[0]) return 0;
        n = p[0];
        used = 1 + n;
        p++;
    } else {
        if (avail < lablen) return 0;
        n = lablen;
        used = lablen;
        while (n > 0 && p[n - 1] == ' ') n--;
    }
    if (cap) {
        if (n > cap - 1) n = cap - 1;
        memcpy(out, p, n);
        out[n] = '\0';
    }
    return used;
}

bool omf_record_layout_for_version(const uint8_t *body, size_t body_len,
                                   uint8_t numlen, uint8_t lablen, uint8_t version,
                                   omf_record_layout_t *layout) {
    if (version != 1) {
        if (!omf_probe_record_layout(body, body_len, numlen, layout))
            return false;
        if (lablen == 0)
            return true;
        /* Ledger L65-21.  LABLEN is not a version 1 field: Merlin 16+'s linker
         * writes version 2 load files with LABLEN 10 (coff 2019's bin/orca,
         * bin/merlin, bin/gno), and the GS/OS 6.0.1 Loader reads SEGNAME by
         * LABLEN whatever the version (Functions.a cont4, ExpressLoad.a
         * compare_names).  A label inside a record would be fixed-length
         * too, and every reader takes a length-prefixed one: refuse it, as
         * L65-20 does for version 1. */
        size_t pos = 0;
        while (pos < body_len) {
            uint8_t op = body[pos];
            if (omf_record_names_label(body + pos, body_len - pos, numlen)) {
                layout->entry_error = "OMF segment with fixed-length labels (LABLEN != 0) "
                                      "has a record that names a label (tool_gap: no "
                                      "such file seen)";
                return false;
            }
            size_t n = omf_record_stride_ex(body + pos, body_len - pos, numlen, layout);
            if (!n || op == OMF_REC_END) break;
            pos += n;
        }
        return true;
    }
    /* L65-19: version 1 has one symbol layout; nothing to probe.  The walk
     * still has to frame -- every record whole, and an END inside the
     * segment's blocks.  What follows END up to the block boundary is NOT
     * part of the segment and is not checked: APW 1.0 does not clear its
     * output buffer, and all 13 segments of Apple's BusyBox objects (European
     * disk 0788, its .ROOT and .A objects) carry stale bytes there -- fragments of
     * earlier records and segment headers.  Refusing non-zero fill would
     * refuse every real APW object. */
    layout->sym_tail = 3;
    layout->standard_entry = true;
    layout->has_entry = false;
    layout->entry_error = NULL;
    size_t pos = 0;
    while (pos < body_len) {
        uint8_t op = body[pos];
        if (op == OMF_REC_ENTRY) {
            layout->entry_error = "ENTRY ($F4) in an OMF version 1 segment is not "
                                  "supported (tool_gap: no v1 library dictionary seen)";
            return false;
        }
        /* L65-20: APW 1.0 writes LABLEN 10 load files (Apple's BusyBox, the
         * APDA samples): their only label is SEGNAME.  No fixed-length label
         * inside a record has been seen, and every reader below takes a
         * length-prefixed one -- refuse rather than misread it. */
        if (lablen != 0 && omf_record_names_label(body + pos, body_len - pos, numlen)) {
            layout->entry_error = "OMF version 1 segment with fixed-length labels "
                                  "(LABLEN != 0) has a record that names a label "
                                  "(tool_gap: no such file seen)";
            return false;
        }
        size_t n = omf_record_stride_ex(body + pos, body_len - pos, numlen, layout);
        if (!n) {
            layout->entry_error = "OMF version 1 record stream is truncated or uses "
                                  "an opcode outside the format";
            return false;
        }
        pos += n;
        if (op == OMF_REC_END) return true;   /* block fill after END is ignored */
    }
    layout->entry_error = "OMF version 1 record stream has no END";
    return false;
}

/* Ledger L65-04, L65-18.  The writer emits only the conformant records: a
 * positional `$EB` extern reference and positional GLOBAL / GEQU symbols.  The
 * switches back to the house records (ROSETTA_OMF_LEGACY_EXPR_POS, and
 * ROSETTA_OMF_LEGACY_SYM with its 3-byte GLOBAL value field the format does not
 * have) were removed by L65-18.  Readers still accept both layouts -- see
 * omf_expr_is_legacy_extern and omf_probe_sym_tail. */

bool omf_expr_is_legacy_extern(const uint8_t *p, size_t avail) {
    /* p[0] = len, p[1] = op_size, p[2] = first expression byte. */
    return p && avail >= 3 && p[1] == 0x00 && p[2] == 0x83;
}

/* Ledger L65-01.  Recognise the SPEC-form external reference this writer now
 * emits -- `$83 <label> [$83 <label2> $02] [$81 addend $01] [$81 shift $07] $00`
 * -- and hand back the fields the linker needs.  Without this the spec reader
 * would read conformant bytes and then link nothing, which is a worse defect
 * than the one being fixed.  Returns false for any other expression shape, and
 * the caller falls back to the general evaluator. */
/* Ledger ASM-71.  The full grammar omf_emit_extern_ref writes:
 *   (83 name | 87 disp) [(83 name2 | 87 disp2) 02] [81 v 01|02]* [81 s 07] 00
 * A lone $87 term is an ordinary same-segment relocation, which the general
 * evaluator already handles, so a $87 term is accepted only in a difference
 * with at least one name. */
bool omf_expr_decode_ref(const uint8_t *expr, size_t span, omf_extern_ref_t *out) {
    if (!expr || !out || span < 2) return false;
    out->name[0] = out->name2[0] = '\0';
    out->segdisp = 0;
    out->disp[0] = out->disp[1] = 0;
    out->addend = 0;
    out->shift = 0;
    size_t i = 0;
    int terms = 0;
    bool shifted = false;
    uint32_t addend = 0;
    while (i < span) {
        uint8_t op = expr[i];
        if (op == 0x00) {
            if (i + 1 != span || terms == 0) return false;
            if (out->segdisp == 3) return false;
            if (out->segdisp && terms != 2) return false;
            out->addend = (int32_t)addend;
            return true;
        }
        if (op == 0x83 || op == 0x87) {
            if (terms >= 2 || shifted || addend != 0) return false;
            char *dst = terms == 0 ? out->name : out->name2;
            if (op == 0x83) {
                if (i + 1 >= span) return false;
                size_t n = expr[i + 1];
                if (i + 2 + n > span || n >= sizeof(out->name)) return false;
                memcpy(dst, expr + i + 2, n);
                dst[n] = '\0';
                i += 2 + n;
            } else {
                if (i + 5 > span) return false;
                out->disp[terms] = read_u32_le(expr + i + 1);
                out->segdisp |= (uint8_t)(1u << terms);
                i += 5;
            }
            if (terms == 1) {
                if (i >= span || expr[i] != 0x02) return false;   /* subtract */
                i++;
            }
            terms++;
            continue;
        }
        if (op == 0x81) {
            if (terms == 0 || shifted || i + 6 > span) return false;
            uint32_t v = read_u32_le(expr + i + 1);
            uint8_t what = expr[i + 5];
            if (what == 0x01 || what == 0x02) {
                addend = what == 0x01 ? addend + v : addend - v;
            } else if (what == 0x07) {
                if ((int32_t)v < -128 || (int32_t)v > 127) return false;
                out->shift = (uint8_t)(int8_t)(int32_t)v;
                shifted = true;
            } else {
                return false;
            }
            i += 6;
            continue;
        }
        return false;
    }
    return false;
}

bool omf_expr_decode_extern(const uint8_t *expr, size_t span,
                            char *name, size_t name_cap,
                            char *name2, size_t name2_cap,
                            uint32_t *offset, uint8_t *shift) {
    size_t i = 0;
    bool shifted = false, subtracted_symbol = false;
    uint32_t addend = 0;
    if (!expr || span < 3 || expr[0] != 0x83 || !name || name_cap == 0)
        return false;
    if (name2 && name2_cap) name2[0] = '\0';
    if (offset) *offset = 0;
    if (shift) *shift = 0;

    i = 1;
    if (i >= span) return false;
    size_t n = expr[i++];
    if (i + n > span || n >= name_cap) return false;
    memcpy(name, expr + i, n);
    name[n] = '\0';
    i += n;

    while (i < span) {
        uint8_t op = expr[i];
        if (op == 0x00) return i + 1 == span;
        if (op == 0x83) {                       /* symbol difference */
            if (shifted || subtracted_symbol || addend != 0) return false;
            subtracted_symbol = true;
            i++;
            if (i >= span) return false;
            size_t n2 = expr[i++];
            if (i + n2 > span || !name2 || n2 >= name2_cap) return false;
            memcpy(name2, expr + i, n2);
            name2[n2] = '\0';
            i += n2;
            if (i >= span || expr[i] != 0x02) return false;   /* subtract */
            i++;
            continue;
        }
        if (op == 0x81) {                       /* Value term */
            if (shifted) return false;
            if (i + 6 > span) return false;
            uint32_t v = read_u32_le(expr + i + 1);
            uint8_t what = expr[i + 5];
            if (what == 0x01 || what == 0x02) {  /* constant addend */
                addend = what == 0x01 ? addend + v : addend - v;
                if (offset) *offset = addend;
            } else if (what == 0x07) {          /* shift */
                if ((int32_t)v < -128 || (int32_t)v > 127) return false;
                if (shift) *shift = (uint8_t)(int8_t)(int32_t)v;
                shifted = true;
            } else {
                return false;
            }
            i += 6;
            continue;
        }
        return false;
    }
    return false;
}


static int omf_expr_eval_internal(const uint8_t *expr, size_t expr_len,
                  const omf_expr_env_t *env, omf_expr_cell_t *out, bool fold_equate,
                  uint16_t current_segment) {
    if (!expr || !out) return OMF_EXPR_ERR_TRUNCATED;

    omf_expr_cell_t st[OMF_EXPR_MAXTERM];
    /* PC and SegDisp share the current base even without an external segment
     * number. An unresolved segment identity on a named symbol proves nothing. */
    bool current_base[OMF_EXPR_MAXTERM];
    int sp = 0;                 /* number of cells on the stack */
    size_t pos = 0;
    int shift_done = 0;         /* a relative shift restriction (the OMF shift flag) */

    /* push helper with overflow guard */
    #define EXPR_PUSH(v, rl, sg, sk, cur) do {                                 \
            if (sp >= OMF_EXPR_MAXTERM) return OMF_EXPR_ERR_OVERFLOW;     \
            st[sp].value = (int32_t)(v); st[sp].reloc = (uint8_t)(rl);    \
            st[sp].seg_num = (uint16_t)(sg); st[sp].seg_known = (uint8_t)(sk); \
            st[sp].relocation_value = (uint32_t)(v);                     \
            st[sp].relocation_shift = 0; st[sp].relocation_shifted = 0;  \
            current_base[sp] = (cur);                                     \
            sp++;                                                         \
        } while (0)
    #define NEED(n) do { if (sp < (n)) return OMF_EXPR_ERR_UNDERFLOW; } while (0)

    for (;;) {
        if (pos >= expr_len) return OMF_EXPR_ERR_TRUNCATED;  /* no $00 End seen */
        uint8_t op = expr[pos++];

        if (op == 0x00) {                       /* End */
            break;
        } else if (op >= 0x01 && op <= 0x15) {  /* binary/unary arithmetic+logical */
            switch (op) {
            case 0x01: {  /* Add: reloc-propagation per the OMF expression rules */
                NEED(2);
                omf_expr_cell_t *b = &st[sp-1], *a = &st[sp-2];
                uint32_t r = omf_u32_add((uint32_t)a->value, (uint32_t)b->value);
                if (a->reloc && b->reloc) return OMF_EXPR_ERR_RELOC;   /* rel+rel */
                uint8_t rel = (a->reloc || b->reloc) ? 1 : 0;
                if (rel && shift_done) return OMF_EXPR_ERR_RELOC;      /* rel after shift */
                uint16_t sg = a->reloc ? a->seg_num : b->seg_num;
                uint8_t  sk = a->reloc ? a->seg_known : b->seg_known;
                current_base[sp-2] = a->reloc ? current_base[sp-2] : current_base[sp-1];
                a->value = (int32_t)r; a->reloc = rel; a->seg_num = sg; a->seg_known = sk;
                sp--;
            } break;
            case 0x02: {  /* Sub: rel-rel->const, one-rel->rel */
                NEED(2);
                omf_expr_cell_t *b = &st[sp-1], *a = &st[sp-2];
                /* The relocation model can add its segment base once;
                 * it cannot represent a negative base coefficient. Reject
                 * the intermediate form too, before later operations can
                 * erase the relocation flag and disguise it as a constant. */
                if (!a->reloc && b->reloc)
                    return OMF_EXPR_ERR_RELOC;
                uint32_t r = omf_u32_sub((uint32_t)a->value, (uint32_t)b->value);
                uint8_t rel;
                uint16_t sg = 0; uint8_t sk = 0;
                if (a->reloc && b->reloc) {
                    /* Selecting address bytes before subtracting can expose
                     * carries from a later load base. The result is not a
                     * constant merely because both inputs are relocatable. */
                    if (a->relocation_shifted || b->relocation_shifted)
                        return OMF_EXPR_ERR_RELOC;
                    bool same_base = (a->seg_known && b->seg_known &&
                                      a->seg_num == b->seg_num) ||
                                     (current_base[sp-2] && current_base[sp-1]) ||
                                     (a->seg_known && b->seg_known && env &&
                                      env->segments_share_layout &&
                                      env->segments_share_layout(env->ud, a->seg_num,
                                                                 b->seg_num));
                    if (!same_base) return OMF_EXPR_ERR_RELOC;
                    rel = 0;                                          /* difference is constant */
                } else {
                    rel = (a->reloc || b->reloc) ? 1 : 0;
                    if (rel && shift_done) return OMF_EXPR_ERR_RELOC;
                    if (a->reloc) { sg = a->seg_num; sk = a->seg_known; }
                    else          { sg = b->seg_num; sk = b->seg_known; }
                }
                a->value = (int32_t)r; a->reloc = rel; a->seg_num = sg; a->seg_known = sk;
                sp--;
            } break;
            case 0x03: {  /* Mul (NoRelocate2) */
                NEED(2);
                if (st[sp-1].reloc || st[sp-2].reloc) return OMF_EXPR_ERR_RELOC;
                st[sp-2].value = (int32_t)omf_u32_mul((uint32_t)st[sp-2].value, (uint32_t)st[sp-1].value);
                sp--;
            } break;
            case 0x04: {  /* Div (signed; NoRelocate2). ~Div4 = signed integer divide. */
                NEED(2);
                if (st[sp-1].reloc || st[sp-2].reloc) return OMF_EXPR_ERR_RELOC;
                int32_t d = st[sp-1].value, n = st[sp-2].value;
                int32_t q;
                if (d == 0) return OMF_EXPR_ERR_INVALID;
                else if (n == INT32_MIN && d == -1) q = INT32_MIN;    /* avoid overflow UB */
                else q = n / d;
                st[sp-2].value = q; sp--;
            } break;
            case 0x05: {  /* Mod (signed; NoRelocate2) */
                NEED(2);
                if (st[sp-1].reloc || st[sp-2].reloc) return OMF_EXPR_ERR_RELOC;
                int32_t d = st[sp-1].value, n = st[sp-2].value;
                int32_t m;
                if (d == 0) return OMF_EXPR_ERR_INVALID;
                else if (n == INT32_MIN && d == -1) m = 0;            /* avoid overflow UB */
                else m = n % d;
                st[sp-2].value = m; sp--;
            } break;
            case 0x06: {  /* UMinus (NoRelocate1) */
                NEED(1);
                if (st[sp-1].reloc) return OMF_EXPR_ERR_RELOC;
                st[sp-1].value = (int32_t)omf_u32_sub(0, (uint32_t)st[sp-1].value);
            } break;
            case 0x07: {  /* Shift: stack[top]=count (signed), neg=right */
                NEED(2);
                int32_t cnt = st[sp-1].value;
                uint32_t v = (uint32_t)st[sp-2].value;
                if (st[sp-1].reloc) return OMF_EXPR_ERR_RELOC;
                if (st[sp-2].reloc) {
                    if (fold_equate) return OMF_EXPR_ERR_RELOC;
                    /* A loader needs the address BEFORE shifting. Recovering
                     * it from the final value loses low bits and carry across
                     * independently chosen load bases. */
                    if (st[sp-2].relocation_shifted) return OMF_EXPR_ERR_RELOC;
                    if (cnt <= -32 || cnt >= 32) {
                        st[sp-2].reloc = 0; /* every 32-bit input becomes zero */
                    } else {
                        st[sp-2].relocation_value = v;
                        st[sp-2].relocation_shift = (int8_t)cnt;
                        st[sp-2].relocation_shifted = 1;
                    }
                }
                shift_done = 1;
                if (cnt < 0) {        /* shift right */
                    uint32_t n = 0u - (uint32_t)cnt; if (n > 32) n = 32;
                    v = (n >= 32) ? 0u : (v >> n);
                } else {              /* shift left */
                    int32_t n = cnt; if (n > 32) n = 32;
                    v = (n >= 32) ? 0u : (v << n);
                }
                st[sp-2].value = (int32_t)v; sp--;
            } break;
            case 0x08: {  /* And (logical) */
                NEED(2);
                if (st[sp-1].reloc || st[sp-2].reloc) return OMF_EXPR_ERR_RELOC;
                int32_t r = (st[sp-2].value != 0 && st[sp-1].value != 0) ? 1 : 0;
                st[sp-2].value = r; sp--;
            } break;
            case 0x09: {  /* Or (logical) */
                NEED(2);
                if (st[sp-1].reloc || st[sp-2].reloc) return OMF_EXPR_ERR_RELOC;
                int32_t r = (st[sp-2].value != 0 || st[sp-1].value != 0) ? 1 : 0;
                st[sp-2].value = r; sp--;
            } break;
            case 0x0A: {  /* Eor (logical XOR of booleans) */
                NEED(2);
                if (st[sp-1].reloc || st[sp-2].reloc) return OMF_EXPR_ERR_RELOC;
                int32_t r = ((st[sp-2].value != 0) ^ (st[sp-1].value != 0)) ? 1 : 0;
                st[sp-2].value = r; sp--;
            } break;
            case 0x0B: {  /* Not (logical) */
                NEED(1);
                if (st[sp-1].reloc) return OMF_EXPR_ERR_RELOC;
                st[sp-1].value = (st[sp-1].value == 0) ? 1 : 0;
            } break;
            case 0x0C: {  /* LE (signed) */
                NEED(2);
                if (st[sp-1].reloc || st[sp-2].reloc) return OMF_EXPR_ERR_RELOC;
                st[sp-2].value = (st[sp-2].value <= st[sp-1].value) ? 1 : 0; sp--;
            } break;
            case 0x0D: {  /* GE (signed) */
                NEED(2);
                if (st[sp-1].reloc || st[sp-2].reloc) return OMF_EXPR_ERR_RELOC;
                st[sp-2].value = (st[sp-2].value >= st[sp-1].value) ? 1 : 0; sp--;
            } break;
            case 0x0E: {  /* NE */
                NEED(2);
                if (st[sp-1].reloc || st[sp-2].reloc) return OMF_EXPR_ERR_RELOC;
                st[sp-2].value = (st[sp-2].value != st[sp-1].value) ? 1 : 0; sp--;
            } break;
            case 0x0F: {  /* LT (signed) */
                NEED(2);
                if (st[sp-1].reloc || st[sp-2].reloc) return OMF_EXPR_ERR_RELOC;
                st[sp-2].value = (st[sp-2].value < st[sp-1].value) ? 1 : 0; sp--;
            } break;
            case 0x10: {  /* GT (signed) */
                NEED(2);
                if (st[sp-1].reloc || st[sp-2].reloc) return OMF_EXPR_ERR_RELOC;
                st[sp-2].value = (st[sp-2].value > st[sp-1].value) ? 1 : 0; sp--;
            } break;
            case 0x11: {  /* EQ */
                NEED(2);
                if (st[sp-1].reloc || st[sp-2].reloc) return OMF_EXPR_ERR_RELOC;
                st[sp-2].value = (st[sp-2].value == st[sp-1].value) ? 1 : 0; sp--;
            } break;
            case 0x12: {  /* BAnd (bitwise) */
                NEED(2);
                if (st[sp-1].reloc || st[sp-2].reloc) return OMF_EXPR_ERR_RELOC;
                st[sp-2].value = (int32_t)((uint32_t)st[sp-2].value & (uint32_t)st[sp-1].value); sp--;
            } break;
            case 0x13: {  /* BOr (bitwise) */
                NEED(2);
                if (st[sp-1].reloc || st[sp-2].reloc) return OMF_EXPR_ERR_RELOC;
                st[sp-2].value = (int32_t)((uint32_t)st[sp-2].value | (uint32_t)st[sp-1].value); sp--;
            } break;
            case 0x14: {  /* BEor (bitwise) */
                NEED(2);
                if (st[sp-1].reloc || st[sp-2].reloc) return OMF_EXPR_ERR_RELOC;
                st[sp-2].value = (int32_t)((uint32_t)st[sp-2].value ^ (uint32_t)st[sp-1].value); sp--;
            } break;
            case 0x15: {  /* BNot (bitwise) */
                NEED(1);
                if (st[sp-1].reloc) return OMF_EXPR_ERR_RELOC;
                st[sp-1].value = (int32_t)(~(uint32_t)st[sp-1].value);
            } break;
            }
        } else if (op == 0x80) {                /* PCounter: relocatable PC */
            uint32_t pc = (env && env->get_pc) ? env->get_pc(env->ud) : 0;
            EXPR_PUSH((int32_t)pc, 1, current_segment, current_segment != 0, true);
        } else if (op == 0x81) {                /* Value: 4-byte absolute constant */
            if (pos + 4 > expr_len) return OMF_EXPR_ERR_TRUNCATED;
            uint32_t v = read_u32_le(expr + pos);
            pos += 4;
            EXPR_PUSH((int32_t)v, 0, 0, 0, false);
        } else if (op == 0x82 || op == 0x83) {  /* Weak/Strong label reference */
            char name[256];
            if (!omf_expr_read_name(expr, expr_len, &pos, name, sizeof(name)))
                return OMF_EXPR_ERR_TRUNCATED;
            int32_t  v = 0; uint8_t rl = 0; uint16_t sg = 0; uint8_t def = 0;
            if (env && env->resolve_symbol)
                env->resolve_symbol(env->ud, name, &v, &rl, &sg, &def);
            if (!def) return OMF_EXPR_ERR_UNDEFINED;
            EXPR_PUSH(v, rl ? 1 : 0, sg, sg ? 1 : 0, false);
        } else if (op >= 0x84 && op <= 0x86) {  /* Length/Type/Count attribute */
            /* ORCA-Link AttrLength/AttrType/AttrCount read actual symbol
             * attributes (Linker exp.asm: GetSymbolValue strong for L/T, weak
             * for C; the result is a constant, relocation flag 0).  Without a
             * resolver there are no attributes; zero is not a substitute.
             * Ledger LNK-73. */
            char name[256];
            if (!omf_expr_read_name(expr, expr_len, &pos, name, sizeof(name)))
                return OMF_EXPR_ERR_TRUNCATED;
            if (!env || !env->resolve_attribute) return OMF_EXPR_ERR_INVALID;
            int32_t av = 0;
            int found = env->resolve_attribute(env->ud, name, op, &av);
            if (op == 0x86) {                   /* Count: 1 defined, 0 not */
                av = found != 0;
            } else if (found == 0) {            /* strong: error 6 */
                return OMF_EXPR_ERR_UNDEFINED;
            } else if (found < 0) {
                return OMF_EXPR_ERR_INVALID;
            }
            EXPR_PUSH(av, 0, 0, 0, false);
        } else if (op == 0x87) {                /* SegDisp: relocatable seg-start + disp */
            if (pos + 4 > expr_len) return OMF_EXPR_ERR_TRUNCATED;
            uint32_t disp = read_u32_le(expr + pos);
            pos += 4;
            uint32_t base = (env && env->get_segdisp_base) ? env->get_segdisp_base(env->ud) : 0;
            EXPR_PUSH((int32_t)omf_u32_add(base, disp), 1,
                      current_segment, current_segment != 0, true);
        } else {                                /* Invalid opcode byte */
            return OMF_EXPR_ERR_INVALID;
        }
    }

    if (sp != 1) return OMF_EXPR_ERR_SYNTAX;
    if (!st[0].relocation_shifted)
        st[0].relocation_value = (uint32_t)st[0].value;
    *out = st[0];

    #undef EXPR_PUSH
    #undef NEED
    return OMF_EXPR_OK;
}

int omf_expr_eval(const uint8_t *expr, size_t expr_len,
                  const omf_expr_env_t *env, omf_expr_cell_t *out) {
    return omf_expr_eval_internal(expr, expr_len, env, out, false, 0);
}

int omf_expr_eval_in_segment(const uint8_t *expr, size_t expr_len,
                            const omf_expr_env_t *env, uint16_t current_segment,
                            omf_expr_cell_t *out) {
    return omf_expr_eval_internal(expr, expr_len, env, out, false, current_segment);
}

static uint32_t omf_equate_pc(void *ud) {
    return *(const uint32_t *)ud;
}

int omf_expr_fold_equate(const uint8_t *expr, size_t expr_len,
                        uint32_t pc_offset, omf_expr_cell_t *out) {
    if (!expr_len || omf_expr_span(expr, expr_len, 4, 0) != expr_len)
        return OMF_EXPR_ERR_TRUNCATED;
    omf_expr_env_t env = { &pc_offset, NULL, omf_equate_pc, NULL, NULL, NULL };
    /* All relocatable terms here are PC or SegDisp in this same segment.
     * The evaluator rejects negative coefficients and shifted addresses at
     * the operation creating them, not by sampling results at a few bases. */
    return omf_expr_eval_internal(expr, expr_len, &env, out, true, 0);
}

/*===========================================================================
 * S-CODEC: asm-READ record dispatch.
 *
 * Each fixed-opcode body of the omf_file_read_mem() record loop is extracted
 * VERBATIM into a static handler keyed by opcode. A file-local handler table
 * (g_read_handlers[]) is the dispatch backbone; its opcode coverage is asserted
 * (once) against the unified omf_record_table so the two can never drift. The
 * CONST range (0x01-0xDF), END (0x00) and the unknown/default record stay in
 * the loop (they are not single-opcode cells). Handlers return true to continue
 * the loop, false to break it (mirrors the original per-branch `break`).
 *===========================================================================*/

typedef struct {
    omf_segment_t *seg;
    const uint8_t *body;
    size_t         body_len;
    size_t         body_pos;     /* updated in/out */
    uint32_t       code_offset;  /* updated in/out */
    size_t   sym_tail;   /* L65-04: 4 = format layout, 5 = house */
    bool     standard_entry;
} omf_read_ctx_t;

/* opcode already consumed-checked by caller; ctx->body_pos points AT the opcode
 * byte on entry (verbatim bodies below do `body_pos++` first, as the original). */

static bool rd_lconst(omf_read_ctx_t *c) {
    omf_segment_t *seg = c->seg; const uint8_t *body = c->body;
    size_t body_len = c->body_len, body_pos = c->body_pos;
    uint32_t code_offset = c->code_offset;
    /* Long constant */
    body_pos++;
    if (body_pos + 4 > body_len) { c->body_pos = body_pos; return false; }
    uint32_t len = read_u32_le(body + body_pos);
    body_pos += 4;
    if (len <= body_len - body_pos) {  /* wrap-safe vs body_pos+len */
        omf_segment_append(seg, body + body_pos, len);
        code_offset += len;
        body_pos += len;
    } else {
        body_pos = body_len;
    }
    c->body_pos = body_pos; c->code_offset = code_offset; return true;
}

static bool rd_ds(omf_read_ctx_t *c) {
    omf_segment_t *seg = c->seg; const uint8_t *body = c->body;
    size_t body_len = c->body_len, body_pos = c->body_pos;
    uint32_t code_offset = c->code_offset;
    /* Define storage (zeros) */
    body_pos++;
    if (body_pos + 4 > body_len) { c->body_pos = body_pos; return false; }
    uint32_t count = read_u32_le(body + body_pos);
    body_pos += 4;
    /* Ledger L65-10.  A flat 16MB cap is no bound at all when the file is
     * 991 bytes: `fuzz_omf_readers` turned one body byte into a $ED and
     * deasmiigs spent 24 SECONDS emitting 219MB of source -- 7.8 million
     * lines -- from that input, because a misread record produced a DS the
     * cap happily allowed.
     *
     * The segment header already declares LENGTH, the memory image size,
     * so the file states its own bound: storage that would take the
     * segment past its declared length is malformed by the file's own
     * account.  The 16MB cap is kept as a backstop for a header that
     * declares something absurd itself. */
    if (count > 0x1000000) { c->body_pos = body_pos; return false; }
    if (seg->length > 0 && (uint64_t)seg->data_len + count > seg->length) {
        c->body_pos = body_pos;
        return false;
    }
    /* Append zeros */
    for (uint32_t i = 0; i < count; i++) {
        omf_segment_append_byte(seg, 0);
    }
    code_offset += count;
    c->body_pos = body_pos; c->code_offset = code_offset; return true;
}

static bool rd_creloc(omf_read_ctx_t *c) {
    omf_segment_t *seg = c->seg; const uint8_t *body = c->body;
    size_t body_len = c->body_len, body_pos = c->body_pos;
    /* Compact relocation: Bytes(1) Shift(1) Offset(2) Value(2) — separate bytes */
    body_pos++;
    if (body_pos + 6 > body_len) { c->body_pos = body_pos; return false; }
    uint8_t rsize = body[body_pos++];
    uint8_t rshift = body[body_pos++];
    uint16_t rel_offset = read_u16_le(body + body_pos);
    body_pos += 2;
    uint16_t value = read_u16_le(body + body_pos);
    body_pos += 2;
    omf_segment_add_reloc(seg, rel_offset, rsize, rshift, value);
    c->body_pos = body_pos; return true;
}

static bool rd_reloc(omf_read_ctx_t *c) {
    omf_segment_t *seg = c->seg; const uint8_t *body = c->body;
    size_t body_len = c->body_len, body_pos = c->body_pos;
    /* Full relocation: 1 size + 1 shift + 4 offset + 4 value = 10 bytes */
    body_pos++;
    if (body_pos + 10 > body_len) { c->body_pos = body_pos; return false; }
    uint8_t reloc_size = body[body_pos++];
    uint8_t shift = body[body_pos++];
    uint32_t rel_offset = read_u32_le(body + body_pos);
    body_pos += 4;
    uint32_t value = read_u32_le(body + body_pos);
    body_pos += 4;
    omf_segment_add_reloc(seg, rel_offset, reloc_size, shift, value);
    c->body_pos = body_pos; return true;
}

static bool rd_cinterseg(omf_read_ctx_t *c) {
    omf_segment_t *seg = c->seg; const uint8_t *body = c->body;
    size_t body_len = c->body_len, body_pos = c->body_pos;
    /* Compact intersegment: Bytes(1) Shift(1) Offset(2) SegNum(1) SegOffset(2) */
    body_pos++;
    if (body_pos + 7 > body_len) { c->body_pos = body_pos; return false; }
    uint8_t isize = body[body_pos++];
    uint8_t ishift = body[body_pos++];
    uint16_t rel_offset = read_u16_le(body + body_pos);
    body_pos += 2;
    uint8_t target_seg = body[body_pos++];
    uint16_t target_offset = read_u16_le(body + body_pos);
    body_pos += 2;
    omf_segment_add_interseg(seg, rel_offset, isize, ishift, target_seg, target_offset);
    c->body_pos = body_pos; return true;
}

static bool rd_interseg(omf_read_ctx_t *c) {
    omf_segment_t *seg = c->seg; const uint8_t *body = c->body;
    size_t body_len = c->body_len, body_pos = c->body_pos;
    /* Full intersegment: 1 size + 1 shift + 4 offset + 2 file + 2 seg + 4 target = 14 bytes */
    body_pos++;
    if (body_pos + 14 > body_len) { c->body_pos = body_pos; return false; }
    uint8_t interseg_size = body[body_pos++];
    uint8_t shift = body[body_pos++];
    uint32_t rel_offset = read_u32_le(body + body_pos);
    body_pos += 4;
    uint16_t file_num = read_u16_le(body + body_pos);
    body_pos += 2;
    uint16_t target_seg = read_u16_le(body + body_pos);
    body_pos += 2;
    uint32_t target_offset = read_u32_le(body + body_pos);
    body_pos += 4;
    if (omf_segment_add_interseg(seg, rel_offset, interseg_size, shift, target_seg, target_offset))
        return false;
    seg->intersegs[seg->interseg_count - 1].file_num = file_num;
    c->body_pos = body_pos; return true;
}

static bool rd_super(omf_read_ctx_t *c) {
    omf_segment_t *seg = c->seg; const uint8_t *body = c->body;
    size_t body_len = c->body_len, body_pos = c->body_pos;
    /* SUPER record - compressed batch relocations */
    body_pos++;
    if (body_pos + 4 > body_len) { c->body_pos = body_pos; return false; }
    uint32_t super_len = read_u32_le(body + body_pos);
    body_pos += 4;
    if (super_len < 1 || body_pos + super_len > body_len) { c->body_pos = body_pos; return false; }

    uint8_t super_type = body[body_pos++];
    seg->has_super_records = true;
    uint32_t page = 0;  /* Current page (256-byte block) */
    size_t super_end = body_pos + (super_len - 1);

    /* Parse SUPER record based on type */
    while (body_pos < super_end) {
        uint8_t count = body[body_pos++];

        if (count & 0x80) {
            /* Page skip: count = number of pages to skip + 0x80 */
            page += (count & 0x7F);
        } else {
            /* Offset list follows */
            /* Apple Do_SUPER: count N means N+1 offsets (ExpressLoad.a example $01=two). */
            for (int i = 0; i <= count && body_pos < super_end; i++) {
                uint8_t off = body[body_pos++];
                uint32_t abs_offset = (page * 256) + off;

                if (super_type == OMF_SUPER_RELOC2) {
                    /* 2-byte same-segment relocation — read value from code data */
                    uint32_t val = (abs_offset + 2 <= seg->data_len)
                        ? read_u16_le(seg->data + abs_offset) : 0;
                    omf_segment_add_reloc(seg, abs_offset, 2, 0, val);
                } else if (super_type == OMF_SUPER_RELOC3) {
                    /* 3-byte same-segment relocation — read value from code data */
                    uint32_t val = (abs_offset + 3 <= seg->data_len)
                        ? (uint32_t)seg->data[abs_offset] |
                          ((uint32_t)seg->data[abs_offset+1] << 8) |
                          ((uint32_t)seg->data[abs_offset+2] << 16) : 0;
                    omf_segment_add_reloc(seg, abs_offset, 3, 0, val);
                } else if (super_type >= 0x02 && super_type <= 0x0D) {
                    /* SUPER INTERSEG1-12 (Apple Loader Relocation.a Do_SUPER):
                     * Number of bytes in patch = 3
                     * File Number = type - 1
                     * Segment Number = patch byte[2]
                     * Offset = patch word[0]
                     * Shift = 0
                     * ExpressLoad only accepts type 2 (file 1); primary Loader
                     * accepts file 1..12. */
                    uint16_t file_num = (uint16_t)(super_type - 0x01);
                    uint32_t toff = 0;
                    uint16_t target_seg_num = 0;
                    if (abs_offset + 3 <= seg->data_len) {
                        toff = read_u16_le(seg->data + abs_offset);
                        target_seg_num = seg->data[abs_offset + 2];
                    }
                    if (omf_segment_add_interseg(seg, abs_offset, 3, 0,
                                                 target_seg_num, toff) == 0)
                        seg->intersegs[seg->interseg_count - 1].file_num = file_num;
                } else if (super_type >= 0x0E && super_type <= 0x19) {
                    /* SUPER INTERSEG13-24: file=1, seg=type-13, size=2, shift=0 */
                    uint16_t target_seg_num = super_type - 0x0D;
                    uint32_t toff = (abs_offset + 2 <= seg->data_len)
                        ? read_u16_le(seg->data + abs_offset) : 0;
                    omf_segment_add_interseg(seg, abs_offset, 2, 0, target_seg_num, toff);
                } else if (super_type >= 0x1A && super_type <= 0x25) {
                    /* SUPER INTERSEG25-36: file=1, seg=type-25, size=2, shift=-16 */
                    uint16_t target_seg_num = super_type - 0x19;
                    uint32_t toff = (abs_offset + 2 <= seg->data_len)
                        ? read_u16_le(seg->data + abs_offset) : 0;
                    omf_segment_add_interseg(seg, abs_offset, 2, (uint8_t)(-16), target_seg_num, toff);
                }
            }
            page++;  /* Advance page only after offset list, not after page skip */
        }
    }
    body_pos = super_end;
    c->body_pos = body_pos; return true;
}

static bool rd_global(omf_read_ctx_t *c) {
    omf_segment_t *seg = c->seg; const uint8_t *body = c->body;
    size_t body_len = c->body_len, body_pos = c->body_pos;
    /* Global symbol: name_len(1) + name + type(1) + private(1) + value(3) */
    body_pos++;
    if (body_pos >= body_len) { c->body_pos = body_pos; return false; }
    uint8_t name_len = body[body_pos++];
    if (body_pos + name_len + (c->sym_tail == 3 ? 3u : 5u) > body_len) { c->body_pos = body_pos; return false; }
    char name[256];
    memcpy(name, body + body_pos, name_len);
    name[name_len] = '\0';
    body_pos += name_len;
    /* Ledger L65-03/L65-04.  Two layouts follow the name:
     *   format : length(2) type(1) private(1)      -- address is the POSITION
     *   house  : type(1)   private(1) value(3)     -- address is the field
     * The type is an ASCII letter, so its POSITION discriminates. */
    /* ASM-124: keep the type and private flag (MPW writes an ENTRY label as
     * type $4D, private 1; deasmiigs gives it back as ENTRY, not EXPORT). */
    if (c->sym_tail == 3) {   /* L65-19: OMF v1 -- length(1) type(1) private(1) */
        uint8_t type = body[body_pos + 1], priv = body[body_pos + 2];
        body_pos += 3;
        if (omf_segment_add_symbol(seg, name, c->code_offset, true) == 0) {
            seg->symbols[seg->symbol_count - 1].type = type;
            seg->symbols[seg->symbol_count - 1].is_private = priv != 0;
        }
        c->body_pos = body_pos; return true;
    }
    if (c->sym_tail == 4) {
        uint8_t type = body[body_pos + 2], priv = body[body_pos + 3];
        body_pos += 4;
        if (omf_segment_add_symbol(seg, name, c->code_offset, true) == 0) {
            seg->symbols[seg->symbol_count - 1].type = type;
            seg->symbols[seg->symbol_count - 1].is_private = priv != 0;
        }
        c->body_pos = body_pos; return true;
    }
    uint8_t type = body[body_pos], priv = body[body_pos + 1];
    body_pos += 2;
    uint32_t value = read_u24_le(body + body_pos);
    body_pos += 3;
    if (omf_segment_add_symbol(seg, name, value, true) == 0) {
        seg->symbols[seg->symbol_count - 1].type = type;
        seg->symbols[seg->symbol_count - 1].is_private = priv != 0;
    }
    c->body_pos = body_pos; return true;
}

static bool rd_local(omf_read_ctx_t *c) {
    omf_segment_t *seg = c->seg; const uint8_t *body = c->body;
    size_t body_len = c->body_len, body_pos = c->body_pos;
    /* Local symbol: name_len(1) + name + type(1) + private(1) + value(3) */
    body_pos++;
    if (body_pos >= body_len) { c->body_pos = body_pos; return false; }
    uint8_t name_len = body[body_pos++];
    if (body_pos + name_len + (c->sym_tail == 3 ? 3u : 5u) > body_len) { c->body_pos = body_pos; return false; }
    char name[256];
    memcpy(name, body + body_pos, name_len);
    name[name_len] = '\0';
    body_pos += name_len;
    /* Ledger L65-03/L65-04: see rd_global -- the type field's POSITION says
     * which layout this is, and the format layout has no value field because
     * the address is where the record sits. */
    if (c->sym_tail == 3) {   /* L65-19: OMF v1 -- length(1) type(1) private(1) */
        body_pos += 3;
        omf_segment_add_symbol(seg, name, c->code_offset, false);
        c->body_pos = body_pos; return true;
    }
    if (c->sym_tail == 4) {
        body_pos += 4;
        omf_segment_add_symbol(seg, name, c->code_offset, false);
        c->body_pos = body_pos; return true;
    }
    body_pos += 2;  /* Skip type/flags */
    uint32_t value = read_u24_le(body + body_pos);
    body_pos += 3;
    omf_segment_add_symbol(seg, name, value, false);
    c->body_pos = body_pos; return true;
}

static bool rd_entry(omf_read_ctx_t *c) {
    omf_rec_t entry;
    size_t n = omf_entry_decode(c->body + c->body_pos,
                                c->body_len - c->body_pos,
                                c->standard_entry, &entry);
    if (!n) return false;
    bool dictionary = (c->seg->kind & 0x1F) == OMF_KIND_LIBRARY;
    for (size_t s = 0; !dictionary && s < c->seg->symbol_count; s++) {
        omf_symbol_t *prior = &c->seg->symbols[s];
        if (strcmp(prior->name, entry.name) == 0 && prior->value == entry.value &&
            !prior->is_absolute && !prior->is_entry) {
            prior->exported = true;
            c->body_pos += n;
            return true;
        }
    }
    if (omf_segment_add_symbol(c->seg, entry.name, entry.value, !dictionary) != 0)
        return false;
    c->seg->symbols[c->seg->symbol_count - 1].is_entry = dictionary;
    c->body_pos += n;
    return true;
}

static bool rd_align(omf_read_ctx_t *c) {
    omf_segment_t *seg = c->seg; const uint8_t *body = c->body;
    size_t body_len = c->body_len, body_pos = c->body_pos;
    uint32_t code_offset = c->code_offset;
    /* ALIGN record: pad to specified alignment boundary */
    body_pos++;
    if (body_pos + 4 > body_len) { c->body_pos = body_pos; return false; }
    uint32_t alignment = read_u32_le(body + body_pos);
    body_pos += 4;

    /* Pad with zeros to reach alignment boundary */
    if (alignment > 1 && code_offset > 0) {
        uint32_t pad = (alignment - (code_offset % alignment)) % alignment;
        for (uint32_t i = 0; i < pad; i++) {
            omf_segment_append_byte(seg, 0);
        }
        code_offset += pad;
    }
    c->body_pos = body_pos; c->code_offset = code_offset; return true;
}

static bool rd_org(omf_read_ctx_t *c) {
    omf_segment_t *seg = c->seg; const uint8_t *body = c->body;
    size_t body_len = c->body_len, body_pos = c->body_pos;
    /* ORG record: a SIGNED DISPLACEMENT of the location counter, not an
     * absolute address (GS/OS Reference; ORCA/Linker 2.2.0 linker.notes
     * change 4, whose DoOrg hands a positive value to DefineDS and refuses a
     * negative one as "ORG location has been passed").  Until ledger LNK-24
     * the record was skipped, so every byte and label after it moved down by
     * the gap.  A positive displacement is storage, exactly as DS; a negative
     * one is malformed. */
    body_pos++;
    if (body_pos + 4 > body_len) { c->body_pos = body_pos; return false; }
    int32_t disp = (int32_t)read_u32_le(body + body_pos);
    body_pos += 4;
    if (disp < 0 || disp > 0x1000000) { c->body_pos = body_pos; return false; }
    uint32_t count = (uint32_t)disp;
    if (seg->length > 0 && (uint64_t)seg->data_len + count > seg->length) {
        c->body_pos = body_pos;
        return false;
    }
    for (uint32_t k = 0; k < count; k++)
        omf_segment_append_byte(seg, 0);
    c->code_offset += count;
    c->body_pos = body_pos; return true;
}

static bool rd_using(omf_read_ctx_t *c) {
    omf_segment_t *seg = c->seg; const uint8_t *body = c->body;
    size_t body_len = c->body_len, body_pos = c->body_pos;
    /* USING record: declare external symbol reference */
    body_pos++;
    if (body_pos >= body_len) { c->body_pos = body_pos; return false; }
    uint8_t name_len = body[body_pos++];
    if (body_pos + name_len > body_len) { c->body_pos = body_pos; return false; }
    char name[256];
    memcpy(name, body + body_pos, name_len);
    name[name_len] = '\0';
    body_pos += name_len;
    /* Add as external (non-exported) symbol */
    omf_segment_add_symbol(seg, name, 0, false);
    c->body_pos = body_pos; return true;
}

static bool rd_strong(omf_read_ctx_t *c) {
    omf_segment_t *seg = c->seg; const uint8_t *body = c->body;
    size_t body_len = c->body_len, body_pos = c->body_pos;
    /* STRONG record: strong reference to external symbol */
    body_pos++;
    if (body_pos >= body_len) { c->body_pos = body_pos; return false; }
    uint8_t name_len = body[body_pos++];
    if (body_pos + name_len > body_len) { c->body_pos = body_pos; return false; }
    char name[256];
    memcpy(name, body + body_pos, name_len);
    name[name_len] = '\0';
    body_pos += name_len;
    /* Add as external symbol (strong reference forces linking) */
    omf_segment_add_symbol(seg, name, 0, false);
    c->body_pos = body_pos; return true;
}

static bool rd_gequ(omf_read_ctx_t *c) {
    omf_segment_t *seg = c->seg; const uint8_t *body = c->body;
    size_t body_len = c->body_len, body_pos = c->body_pos;
    /* ORCA-Link pass1.asm Gequ/Equ: attributes followed by an expression. */
    bool exported = body[body_pos] == OMF_REC_GEQU;
    body_pos++;
    if (body_pos >= body_len) { c->body_pos = body_pos; return false; }
    uint8_t name_len = body[body_pos++];
    if (body_pos + name_len + 4 > body_len) { c->body_pos = body_pos; return false; }
    char name[256];
    memcpy(name, body + body_pos, name_len);
    name[name_len] = '\0';
    body_pos += name_len;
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
    size_t attr_len = c->sym_tail == 3 ? 1 : 2;   /* L65-19: one byte in OMF v1 (p. 494) */
    if (body_pos + attr_len + 2 > body_len) { c->body_pos = body_pos; return false; }
    body_pos += attr_len;       /* LENGTH attribute */
    uint8_t symbol_type = body[body_pos++]; /* TYPE */
    body_pos += 1;              /* PRIVATE */
    size_t span = omf_expr_span(body + body_pos, body_len - body_pos, 4, 0);
    omf_expr_cell_t cell;
    int status = omf_expr_fold_equate(body + body_pos, span, c->code_offset, &cell);
    if (status != OMF_EXPR_OK) {
        fprintf(stderr, "lib65816: error: equate '%s' in segment '%s': "
                "invalid or unsupported expression (%d); deferred symbol/attribute "
                "or shifted equates cannot be folded\n", name, seg->seg_name, status);
        c->body_pos = body_pos;
        return false;
    }
    bool legacy_label = exported && symbol_type == 'N' && span == 6 && body[body_pos] == 0x81;
    body_pos += span;
    if (omf_segment_add_symbol(seg, name, (uint32_t)cell.value, exported) == 0) {
        omf_symbol_t *sym = &seg->symbols[seg->symbol_count - 1];
        sym->type = symbol_type;
        /* Historical Rosetta label GEQUs have type N and a literal offset.
         * An explicit G equate with a literal expression is an absolute value. */
        sym->is_absolute = !cell.reloc && !legacy_label;
    } else { c->body_pos = body_pos; return false; }
    c->body_pos = body_pos; return true;
}

static bool rd_mem(omf_read_ctx_t *c) {
    const uint8_t *body = c->body;
    size_t body_len = c->body_len, body_pos = c->body_pos;
    uint32_t code_offset = c->code_offset;
    /* MEM record (0xE8): Memory space reservation
     * Format: opcode, 4-byte length (reserve count)
     *
     * Reserves a block of memory space without initializing it.
     * Different from DS which emits zeros; MEM just advances
     * the counter for uninitialized data sections.
     */
    body_pos++;
    if (body_pos + 4 > body_len) { c->body_pos = body_pos; return false; }
    uint32_t reserve_len = read_u32_le(body + body_pos);
    body_pos += 4;
    /* Advance code offset without emitting data */
    code_offset += reserve_len;
    /* For compatibility, we can optionally emit zeros:
     * for (uint32_t i = 0; i < reserve_len; i++) {
     *     omf_segment_append_byte(seg, 0);
     * }
     */
    c->body_pos = body_pos; c->code_offset = code_offset; return true;
}

/* Decode a canonical expression without losing its loader meaning. Only
 * expressions representable by this reader's relocation model are accepted;
 * named arithmetic needing the linker's symbol environment must be linked first. */
static bool rd_canonical_expr(omf_read_ctx_t *c) {
    omf_segment_t *seg = c->seg;
    const uint8_t *body = c->body;
    size_t pos = c->body_pos;
    uint8_t record = body[pos++];
    if (pos >= c->body_len) return false;
    uint8_t width = body[pos++];
    if (width < 1 || width > 4) return false;
    uint32_t origin = 0;
    if (record == OMF_REC_RELEXPR) {
        if (c->body_len - pos < 4) return false;
        origin = read_u32_le(body + pos);
        pos += 4;
    }
    size_t span = omf_expr_span(body + pos, c->body_len - pos, 4, 0);
    if (!span) return false;
    uint32_t patch = (uint32_t)seg->data_len;
    uint32_t value = 0;
    char name[256], name2[256];
    uint32_t addend = 0;
    uint8_t shift = 0;
    bool ordinary = record == OMF_REC_EXPR || record == OMF_REC_LEXPR;
    omf_extern_ref_t d;
    if (record == OMF_REC_RELEXPR && origin > 0 && origin < 256 &&
        omf_expr_decode_extern(body + pos, span, name, sizeof(name),
                               name2, sizeof(name2), &addend, &shift) &&
        shift == 0 && !name2[0]) {
        /* ASM-65: a branch to an external symbol (ORCALib's
         * `EE 02 02000000 83 06 '~scanf'` has this shape). */
        if (omf_segment_add_extern_relref(seg, patch, width, name,
                                          (int32_t)addend, (uint8_t)origin) < 0)
            return false;
    } else if ((ordinary || record == OMF_REC_ZEXPR) &&
               omf_expr_decode_extern(body + pos, span, name, sizeof(name),
                                      name2, sizeof(name2), &addend, &shift)) {
        if (omf_segment_add_extern_ref_addend(seg, patch, width, shift, name,
                                             (int32_t)addend) < 0) return false;
        if (name2[0])
            safe_strcpy(seg->extern_refs[seg->extern_ref_count - 1].name2,
                        name2, sizeof(seg->extern_refs[0].name2));
        /* Ledger DSM-129.  A ZEXPR import (`sta <hold`, asmiigs ASM-75) is
         * the same reference with a zero-page constraint the linker checks;
         * keep the flag so a writer emits ZEXPR again.  Refusing it made
         * deasmiigs read SCSIM.Misc as a raw binary. */
        if (record == OMF_REC_ZEXPR)
            seg->extern_refs[seg->extern_ref_count - 1].zexpr = 1;
    } else if (ordinary && omf_expr_decode_ref(body + pos, span, &d)) {
        /* ASM-71: a difference with a displacement term. */
        if (omf_segment_add_diff_ref(seg, patch, width, d.shift,
                                     (d.segdisp & 1) ? NULL : d.name, d.disp[0],
                                     (d.segdisp & 2) ? NULL : d.name2, d.disp[1],
                                     d.addend) < 0)
            return false;
    } else {
        uint32_t pc = c->code_offset;
        omf_expr_env_t env = { &pc, NULL, omf_equate_pc, NULL, NULL, NULL };
        omf_expr_cell_t cell;
        if (omf_expr_eval(body + pos, span, &env, &cell) != OMF_EXPR_OK)
            return false;
        value = (uint32_t)cell.value;
        if (record == OMF_REC_ZEXPR) {
            /* ORCA pass2 ZExpr: absolute value; all truncated bytes zero. */
            if (cell.reloc || (width < 4 && (value >> (width * 8)) != 0))
                return false;
        } else if (record == OMF_REC_BEXPR) {
            /* A narrower bank constraint depends on the eventual load base.
             * The simple relocation model cannot preserve that condition. */
            if (width != 4) return false;
        } else if (record == OMF_REC_RELEXPR) {
            /* ORCA pass2 RelExpr: target - (record PC + origin). Both terms
             * must refer to this segment for their load bases to cancel. */
            if (!cell.reloc || cell.relocation_shifted) return false;
            value -= pc + origin;
            int32_t displacement = (int32_t)value;
            if ((width == 1 && (displacement < -128 || displacement > 127)) ||
                (width == 2 && (displacement < -65536 || displacement > 65535)) ||
                (width == 3 && (displacement < -16777216 || displacement > 16777215)))
                return false;
            cell.reloc = 0;
        }
        if (cell.reloc &&
            omf_segment_add_reloc(seg, patch, width,
                                  (uint8_t)cell.relocation_shift,
                                  cell.relocation_value) < 0) return false;
    }
    uint8_t bytes[4];
    for (uint8_t k=0; k<width; k++) bytes[k] = (uint8_t)(value >> (8*k));
    if (omf_segment_append(seg, bytes, width) < 0) return false;
    c->code_offset += width;
    c->body_pos = pos + span;
    return true;
}

static bool rd_expr(omf_read_ctx_t *c) {
    omf_segment_t *seg = c->seg; const uint8_t *body = c->body;
    size_t body_len = c->body_len, body_pos = c->body_pos + 1;
    uint32_t code_offset = c->code_offset;
    if (body_pos >= body_len) return false;
    /* Only the historical Rosetta EXPR extern record has house framing. */
    if (body[c->body_pos] != OMF_REC_EXPR ||
        !omf_expr_is_legacy_extern(body + body_pos, body_len - body_pos))
        return rd_canonical_expr(c);

    uint8_t length = body[body_pos++];
    if (length < 1 || body_pos >= body_len) { c->body_pos = body_pos; return false; }
    uint8_t op_size = body[body_pos++];
    /* Skip the expression bytes */
    size_t expr_data_len = (size_t)(length - 1);
    if (body_pos + expr_data_len > body_len) { c->body_pos = body_pos; return false; }

    const uint8_t *expr_data = body + body_pos;
    if (op_size != 0 || expr_data_len < 8 || expr_data[0] != 0x83)
        return false;
    uint8_t shift = expr_data[1];
    uint32_t ref_offset = read_u32_le(expr_data + 2);
    uint8_t ref_size = expr_data[6];
    uint8_t name_len = expr_data[7];
    if (ref_size < 1 || ref_size > 4 || 8 + (size_t)name_len > expr_data_len)
        return false;
    char name[256];
    memcpy(name, expr_data + 8, name_len);
    name[name_len] = '\0';
    if (omf_segment_add_extern_ref(seg, ref_offset, ref_size, shift, name) < 0)
        return false;
    body_pos += length - 1;  /* Already consumed 1 byte (op_size) */
    c->body_pos = body_pos; c->code_offset = code_offset; return true;
}

static bool rd_lexpr(omf_read_ctx_t *c) {
    return rd_canonical_expr(c);
}

/* File-local dispatch table: opcode -> verbatim handler. Single-opcode records
 * only; CONST range / END / unknown stay inline in the loop. Routed through the
 * unified omf_record_table (the EXPR family share one handler as in the original
 * `||` branch). */
typedef bool (*omf_read_fn)(omf_read_ctx_t *);
static omf_read_fn omf_read_handler(uint8_t opcode) {
    switch (opcode) {
        case OMF_REC_LCONST:    return rd_lconst;
        case OMF_REC_DS:        return rd_ds;
        case OMF_REC_cRELOC:    return rd_creloc;
        case OMF_REC_RELOC:     return rd_reloc;
        case OMF_REC_cINTERSEG: return rd_cinterseg;
        case OMF_REC_INTERSEG:  return rd_interseg;
        case OMF_REC_SUPER:     return rd_super;
        case OMF_REC_GLOBAL:    return rd_global;
        case OMF_REC_LOCAL:     return rd_local;
        case OMF_REC_ENTRY:     return rd_entry;
        case OMF_REC_ALIGN:     return rd_align;
        case OMF_REC_ORG:       return rd_org;
        case OMF_REC_USING:     return rd_using;
        case OMF_REC_STRONG:    return rd_strong;
        case OMF_REC_GEQU:      return rd_gequ;
        case OMF_REC_EQU:       return rd_gequ;
        case OMF_REC_MEM:       return rd_mem;
        case OMF_REC_EXPR:
        case OMF_REC_ZEXPR:
        case OMF_REC_BEXPR:
        case OMF_REC_RELEXPR:   return rd_expr;
        case OMF_REC_LEXPR:     return rd_lexpr;
        default:                return NULL;
    }
}

/*===========================================================================
 * S-CODEC: asm-WRITE record emit through the unified table.
 *
 * The golden producer's per-record emit (cRELOC/cINTERSEG/GLOBAL) routes through
 * the unified table's encode cell — byte-IDENTICAL to the prior hand-rolled emit
 * (the table encoders were transcribed from these exact byte layouts). The data
 * scan (CONST/LCONST/DS), the SUPER precompute/emit, the EXPR-extern emit and the
 * END byte have no clean fixed-width table cell and stay VERBATIM in the writer.
 *
 * omf_rec_size(opcode, rec) returns the FULL on-wire record size (opcode byte
 * included) via the table's body_size — used by the byte_count precompute so the
 * size math and the emit share one source.
 *===========================================================================*/

static size_t omf_rec_size_from_table(uint8_t opcode, const omf_rec_t *rec) {
    const omf_record_desc_t *d = omf_record_lookup(opcode);
    return (d && d->body_size) ? d->body_size(rec) + 1 : 0;
}

/* Encode one record via the table and append to the write buffer (the buffer
 * type omf_write_buf_t and omf_buf_write() are already in scope above). */
static void omf_emit_record_table(omf_write_buf_t *wbuf, const omf_rec_t *rec) {
    const omf_record_desc_t *d = omf_record_lookup(rec->opcode);
    uint8_t buf[300];
    size_t n = (d && d->encode) ? d->encode(rec, buf, sizeof(buf)) : 0;
    if (n) omf_buf_write(wbuf, buf, n);
}

/* F-SUPER shared page-list builder (factored VERBATIM from the inline RELOC2/3
 * precompute). Given a sorted-ascending list of abs offsets, append the
 * canonical SUPER page-data ($80|skip page-skips + count + 1-byte intra-page
 * offsets) into `body` starting at absolute position `start`, never exceeding
 * `cap`. Returns the new absolute length. The leading super_type byte is the
 * caller's responsibility (it sits at body[0] when start==1).
 *
 * BYTE-NEUTRAL: this is the exact algorithm the RELOC2/RELOC3 emit shipped
 * inline (omf.c precompute) — same `< cap-2` skip guard, same `+count+1 < cap`
 * run-extend guard, same `% 256` offset bytes — so the RELOC SUPER path it now
 * calls produces identical bytes (TIER-1 safe). It is ALSO the single bucketing
 * primitive the new INTERSEG SUPER emit shares, guaranteeing the size pre-pass
 * and the emit agree byte-for-byte. */
/* Ledger ASM-91.  A SUPER RELOC2/RELOC3 record lists patch offsets only: the
 * reader takes each value from the field.  So a relocation may be packed only
 * when its field holds exactly its value.  In an ORG'd segment it does not --
 * the value is ORG-relative, the field ORG-absolute (OMF_ADDRESS_CONVENTIONS.md)
 * -- and GQuit's `sta >save_mslot` (ORG $6800) came back with target $7CD0. */
static bool omf_super_reloc_ok(const omf_segment_t *seg, const omf_reloc_t *rl,
                               uint8_t size) {
    if (rl->size != size || rl->shift != 0) return false;
    if (!seg->data || (size_t)rl->offset + size > seg->data_len) return false;
    uint32_t field = 0;
    for (uint8_t k = 0; k < size; k++)
        field |= (uint32_t)seg->data[rl->offset + k] << (8 * k);
    return field == rl->value;
}

static size_t omf_super_emit_pagelist(uint8_t *body, size_t cap, size_t start,
                                      const uint32_t *offsets, size_t n) {
    size_t len = start;
    uint32_t current_page = 0;
    for (size_t idx = 0; idx < n; idx++) {
        uint32_t page = offsets[idx] / 256;
        while (current_page < page && len < cap - 2) {
            uint32_t skip = page - current_page;
            if (skip > 127) skip = 127;
            body[len++] = 0x80 | (uint8_t)skip;
            current_page += skip;
        }
        /* Apple stores (site_count - 1); max 128 sites => count byte 0..127. */
        size_t count = 1;
        while (idx + count < n &&
               offsets[idx + count] / 256 == page &&
               count < 128 &&
               len + count + 1 < cap) {
            count++;
        }
        body[len++] = (uint8_t)(count - 1);
        for (size_t j = 0; j < count && len < cap; j++) {
            body[len++] = offsets[idx + j] % 256;
        }
        idx += count - 1;
        current_page = page + 1;
    }
    return len;
}

/* R2/R3 hardening: the SUPER page-list format can encode only ONE count group
 * (<=128 sites) per page, and a fixed body buffer caps total size.  When more
 * sites than that exist for a page (>128), or the buffer would overflow, the
 * excess sites CANNOT be represented in this SUPER record.  The plain
 * omf_super_emit_pagelist (above) silently dropped them — the loader then left
 * those addresses unrelocated (silent wrong code).
 *
 * This tracked variant is byte-for-byte identical to the plain one whenever
 * NOTHING spills, but it records per-input-index whether the site actually
 * LANDED in the page-list (landed[i] = true) or had to spill (false).  The
 * caller emits a cRELOC/cINTERSEG for every non-landed site, so no relocation
 * ever vanishes.  `offsets` MUST be sorted ascending (caller's contract). */
static size_t omf_super_emit_pagelist_tracked(uint8_t *body, size_t cap, size_t start,
                                              const uint32_t *offsets, size_t n,
                                              bool *landed /* [n] */) {
    size_t len = start;
    uint32_t current_page = 0;
    for (size_t i = 0; i < n; i++) landed[i] = false;
    for (size_t idx = 0; idx < n; idx++) {
        uint32_t page = offsets[idx] / 256;
        while (current_page < page && len < cap - 2) {
            uint32_t skip = page - current_page;
            if (skip > 127) skip = 127;
            body[len++] = 0x80 | (uint8_t)skip;
            current_page += skip;
        }
        /* If we could not reach `page` (page-skip ran out of buffer), every
         * remaining site spills — current_page is stuck below page. */
        if (current_page < page) {
            /* Spill this and all following sites: they cannot be paged to. */
            break;
        }
        /* Apple stores (site_count - 1); max 128 sites => count byte 0..127. */
        size_t count = 1;
        while (idx + count < n &&
               offsets[idx + count] / 256 == page &&
               count < 128 &&
               len + count + 1 < cap) {
            count++;
        }
        /* The count group itself must fit (count byte + count offset bytes). */
        if (len + 1 + count > cap) {
            /* Not enough room for even this group -> spill from idx onward. */
            break;
        }
        body[len++] = (uint8_t)(count - 1);
        for (size_t j = 0; j < count; j++) {
            body[len++] = offsets[idx + j] % 256;
            landed[idx + j] = true;
        }
        /* R3: any further sites still on THIS page (beyond 128, or beyond what
         * we grouped) cannot be encoded as a second group for the same page
         * (the reader does page++ after every count group).  Skip them in the
         * input so they spill to cRELOC, and advance to the next page. */
        size_t next = idx + count;
        while (next < n && offsets[next] / 256 == page) {
            landed[next] = false;  /* spilled */
            next++;
        }
        idx = next - 1;
        current_page = page + 1;
    }
    return len;
}

/* F-SUPER INTERSEG bucketing predicate (the SINGLE source both the body_size
 * pre-pass and the emit loop call, so the segment byte_count header can never
 * desync from the bytes actually written). Inverse of Apple Loader Do_SUPER /
 * rd_super / ll_super:
 *   size=3 shift=0 file 1..12 -> $02..$0D  (seg lives in patch byte[2])
 *   size=2 shift=0 file=1 seg 1..12 -> $0E..$19
 *   size=2 shift=-16 file=1 seg 1..12 -> $1A..$25
 * Returns 0 (= NOT bucketable -> spill as INTERSEG/cINTERSEG). */
static uint8_t omf_super_interseg_subtype(uint8_t size, uint8_t shift,
                                          uint16_t file_num, uint16_t seg_num) {
    if (size == 3 && shift == 0) {
        if (file_num < 1 || file_num > 12) return 0;
        if (seg_num < 1 || seg_num > 0xFF) return 0;
        return (uint8_t)(0x01 + file_num); /* $02-$0D */
    }
    if (file_num != 1) return 0; /* $0E-$25 are current-file only */
    if (seg_num < 1 || seg_num > 12) return 0;
    if (size == 2 && shift == 0)               return (uint8_t)(0x0D + seg_num); /* $0E-$19 */
    if (size == 2 && shift == (uint8_t)(-16))  return (uint8_t)(0x19 + seg_num); /* $1A-$25 */
    return 0;
}

/* For SUPER $02-$0D, Apple stores [seg_offset:2][seg_num:1] at the patch site.
 * Ensure API-built segments match that layout before page-list emit. */
static void omf_super_materialize_file_patch(omf_segment_t *seg, const omf_interseg_t *is) {
    if (!seg || !seg->data || !is) return;
    if (is->offset + 3 > seg->data_len) return;
    seg->data[is->offset]     = (uint8_t)(is->seg_offset);
    seg->data[is->offset + 1] = (uint8_t)(is->seg_offset >> 8);
    seg->data[is->offset + 2] = (uint8_t)(is->seg_num);
}

/* Collect, sorted ascending by offset, the abs offsets of every interseg in
 * `seg` that maps to SUPER subtype `subtype`. Writes into out[] (capacity cap)
 * and returns the count (clamped to cap). Insertion-sort keeps the page-list
 * builder's required ascending order without perturbing seg->intersegs. */
static size_t omf_super_collect_interseg(const omf_segment_t *seg, uint8_t subtype,
                                         uint32_t *out, size_t cap) {
    size_t n = 0;
    for (size_t r = 0; r < seg->interseg_count; r++) {
        const omf_interseg_t *is = &seg->intersegs[r];
        if (omf_super_interseg_subtype((uint8_t)is->size, (uint8_t)is->shift,
                                       (uint16_t)is->file_num,
                                       (uint16_t)is->seg_num) != subtype) continue;
        if (n >= cap) break;
        uint32_t off = is->offset;
        size_t j = n;
        while (j > 0 && out[j - 1] > off) { out[j] = out[j - 1]; j--; }
        out[j] = off;
        n++;
    }
    return n;
}

/* Materialize Apple -\ patch layout for every site in a SUPER bucket. */
static void omf_super_materialize_bucket(omf_segment_t *seg, uint8_t subtype) {
    if (!seg || subtype < 0x02 || subtype > 0x0D) return;
    for (size_t r = 0; r < seg->interseg_count; r++) {
        omf_interseg_t *is = &seg->intersegs[r];
        if (omf_super_interseg_subtype((uint8_t)is->size, (uint8_t)is->shift,
                                       (uint16_t)is->file_num,
                                       (uint16_t)is->seg_num) != subtype) continue;
        omf_super_materialize_file_patch(seg, is);
    }
}

/*===========================================================================
 * OMF File Reading
 *===========================================================================*/

omf_file_t* omf_file_read(const char *path) {
    size_t size;
    uint8_t *data = read_file(path, &size);
    if (!data) {
        return NULL;
    }

    omf_file_t *omf = omf_file_read_mem(data, size);
    free(data);
    return omf;
}

omf_file_t* omf_file_read_fp(FILE *fp) {
    if (!fp) {
        set_error("NULL file pointer");
        return NULL;
    }

    /* Get file size */
    long start = ftell(fp);
    fseek(fp, 0, SEEK_END);
    long end = ftell(fp);
    fseek(fp, start, SEEK_SET);

    size_t size = (size_t)(end - start);
    uint8_t *data = (uint8_t*)malloc(size);
    if (!data) {
        set_error("Failed to allocate %zu bytes", size);
        return NULL;
    }

    if (fread(data, 1, size, fp) != size) {
        set_error("Failed to read file");
        free(data);
        return NULL;
    }

    omf_file_t *omf = omf_file_read_mem(data, size);
    free(data);
    return omf;
}

omf_file_t* omf_file_read_mem(const uint8_t *data, size_t size) {
    if (!data || size < OMF_HEADER_SIZE) {
        set_error("Invalid OMF data");
        return NULL;
    }

    omf_file_t *omf = omf_file_create();
    if (!omf) {
        return NULL;
    }

    size_t offset = 0;

    /* Parse segments */
    while (offset + OMF_HEADER_SIZE <= size) {
        const uint8_t *hdr = data + offset;

        /* Read header fields */
        /* Ledger L65-19: OMF v1 counts 512-byte blocks and keeps TYPE at +$0C. */
        uint32_t byte_count;
        uint16_t geo_kind;
        {
            const char *geo_err;
            if (!omf_segment_geometry(hdr, size - offset, &byte_count, &geo_kind, &geo_err)) {
                set_error("%s", geo_err);
                omf_file_free(omf);
                return NULL;
            }
        }
        if (byte_count < OMF_HEADER_SIZE || offset + byte_count > size) {
            break;  /* End of segments or invalid */
        }

        /* Create segment */
        omf_segment_t *seg = omf_add_segment(omf, "", OMF_KIND_CODE);
        if (!seg) {
            omf_file_free(omf);
            return NULL;
        }

        /* Parse header - canonical OMF v2.1 offsets. */
        seg->byte_count = byte_count;
        seg->res_space = read_u32_le(hdr + 4);
        seg->length = read_u32_le(hdr + 8);
        /* +0C reserved */
        seg->label_len = hdr[13];
        seg->num_len = hdr[14];
        seg->version = hdr[15];
        seg->bank_size = read_u32_le(hdr + 16);
        seg->kind = geo_kind;   /* L65-19: a v1 TYPE byte arrives mapped to KIND */
        seg->unused = read_u16_le(hdr + 22);
        seg->org = read_u32_le(hdr + 24);
        seg->align = read_u32_le(hdr + 28);
        seg->numsex = hdr[32];
        seg->rev = 0;
        seg->seg_num = read_u16_le(hdr + 34);
        seg->entry = read_u32_le(hdr + 36);
        uint16_t dispname = read_u16_le(hdr + 40);
        uint16_t dispdata = read_u16_le(hdr + 42);

        /* R4 hardening: validate DISPNAME/DISPDATA before they index hdr.
         * Mirror liblink's parse_segment checks (liblink.c:782,804,816,833).
         * Without this a crafted .o (dispname=0xFFFF and/or dispdata>byte_count)
         * makes memcpy/read_pstring read ~64 KB past the header and underflows
         * body_len = byte_count - dispdata to ~2^64 -> OOB walk / segfault.
         * All offsets are validated against byte_count, which is already bounded
         * by offset+byte_count<=size, so a valid object always passes. */
        /* DISPNAME must point at/after the 44-byte fixed v2.1 header (the
         * canonical value the writer emits is 44).  The SAFETY guards are the
         * UPPER bounds: dispname+10+1 (LOADNAME + SEGNAME length byte) must be
         * in-segment, and dispdata in [dispname, byte_count] so body_len does
         * not underflow.  A small/zero dispname is malformed but not an OOB
         * risk; the upper bounds are what stop the wild read. */
        if (dispname < 44 ||
            (size_t)dispname + 10 + 1 > byte_count ||
            dispdata < dispname ||
            dispdata > byte_count) {
            set_error("Invalid OMF DISPNAME/DISPDATA");
            omf_file_free(omf);
            return NULL;
        }

        /* Load name (10 bytes at DISPNAME) */
        memcpy(seg->load_name, hdr + dispname, 10);
        seg->load_name[10] = '\0';
        seg->load_name_len = (uint8_t)strlen(seg->load_name);

        /* Segment name (Pascal string at DISPNAME+10): clamp its declared
         * length to what the segment actually contains so a corrupt length
         * byte can't drive read_pstring past byte_count. */
        {
            size_t segname_len_off = (size_t)dispname + 10;
            size_t avail = byte_count - segname_len_off;  /* >=1 by check above */
            if (hdr[13] != 0) {
                /* L65-20, L65-21: fixed-length SEGNAME, no length byte, in
                 * any version (GS/OS Loader Functions.a cont4). */
                if (!omf_read_label(hdr + segname_len_off, avail, hdr[13],
                                    seg->seg_name, sizeof(seg->seg_name))) {
                    set_error("OMF fixed-length SEGNAME runs past the segment");
                    omf_file_free(omf);
                    return NULL;
                }
                seg->label_len = 0;   /* held variable-length; writers emit LABLEN 0 */
            } else {
                read_pstring_bounded(hdr + segname_len_off, avail,
                                     seg->seg_name, sizeof(seg->seg_name));
            }
        }
        seg->seg_name_len = (uint8_t)strlen(seg->seg_name);

        /* Parse body records (begin at DISPDATA) */
        size_t body_offset = dispdata;
        const uint8_t *body = hdr + body_offset;
        size_t body_len = byte_count - body_offset;  /* dispdata<=byte_count: no underflow */
        size_t body_pos = 0;
        uint32_t code_offset = 0;  /* Track position in code for relocations */
        /* Ledger L65-04: decide the symbol-record layout ONCE per segment,
         * by which stride keeps the record stream landing on the segment
         * end.  Per-record guessing is not decidable -- see the comment on
         * omf_probe_sym_tail. */
        omf_record_layout_t record_layout;
        if (!omf_record_layout_for_version(body, body_len, 4, hdr[13], seg->version,
                                           &record_layout)) {
            set_error("%s", record_layout.entry_error);
            omf_file_free(omf);
            return NULL;
        }
        if (record_layout.has_entry &&
            (seg->num_len != 4 || seg->label_len != 0 || seg->numsex != 0 ||
             (record_layout.standard_entry && (seg->kind & 0x1F) != OMF_KIND_LIBRARY))) {
            set_error("ENTRY ($F4) requires a library dictionary and NUMLEN=4, LABLEN=0, NUMSEX=0; use GLOBAL for object exports");
            omf_file_free(omf);
            return NULL;
        }
        size_t sym_tail = record_layout.sym_tail;

        while (body_pos < body_len) {
            uint8_t rec_type = body[body_pos];

            if (rec_type == OMF_REC_END) {
                /* End of segment */
                break;
            }

            if (rec_type >= 0x01 && rec_type <= 0xDF) {
                /* CONST record: opcode is length */
                uint8_t len = rec_type;
                body_pos++;
                if (len <= body_len - body_pos) {  /* wrap-safe vs body_pos+len */
                    omf_segment_append(seg, body + body_pos, len);
                    code_offset += len;
                    body_pos += len;
                } else {
                    /* Phase 14 — S6: truncate-or-skip on overrun.  Pre-fix
                     * `body_pos += len` ran unconditionally; on 32-bit
                     * size_t a corrupt OMF could wrap body_pos past 0
                     * and re-enter the loop.  Now clamp to body_len so
                     * the outer `while (body_pos < body_len)` exits. */
                    body_pos = body_len;
                }
            }
            else {
                /* S-CODEC: route every single-opcode record through the unified
                 * table dispatch. The handler holds the VERBATIM body extracted
                 * above; unknown / reserved opcodes fall through to the original
                 * skip-one-byte behavior. */
                omf_read_fn fn = omf_read_handler(rec_type);
                if (fn) {
                    size_t rec_start = body_pos;   /* at the opcode */
                    omf_read_ctx_t ctx = { seg, body, body_len, body_pos,
                                           code_offset,
                                           sym_tail, record_layout.standard_entry };
                    bool cont = fn(&ctx);
                    /* Ledger L65-06.  Same self-check liblink carries: this
                     * reader's handlers must agree with the canonical record
                     * stride.  `rd_expr` was one of the two that took
                     * RELEXPR's origin for its expression and stopped four
                     * bytes in, silently, so this leg is not hypothetical
                     * either.  A warning rather than a failure: this reader
                     * is used on foreign input where a stricter reaction
                     * would be worse than a diagnosed one. */
                    if (cont) {
                        size_t want = omf_record_stride_ex(body + rec_start,
                                                        body_len - rec_start,
                                                        4, &record_layout);
                        if (want != 0 && ctx.body_pos - rec_start != want) {
                            fprintf(stderr,
                                "lib65816: warning: record $%02X advanced %zu "
                                "bytes but the canonical stride is %zu -- the "
                                "readers disagree (ledger L65-06)\n",
                                body[rec_start],
                                (size_t)(ctx.body_pos - rec_start), want);
                        }
                    }
                    body_pos = ctx.body_pos;
                    code_offset = ctx.code_offset;
                    if (!cont) {
                        if (rec_type == OMF_REC_GEQU || rec_type == OMF_REC_EQU ||
                            (rec_type >= OMF_REC_EXPR && rec_type <= OMF_REC_RELEXPR) ||
                            rec_type == OMF_REC_LEXPR) {
                            set_error("Invalid or unsupported OMF %s ($%02X) in segment '%s'; deferred constraints require linking",
                                      (rec_type == OMF_REC_GEQU || rec_type == OMF_REC_EQU)
                                          ? "equate" : "expression",
                                      rec_type, seg->seg_name);
                            omf_file_free(omf);
                            return NULL;
                        }
                        break;
                    }
                }
                else {
                    /* Unknown record - skip */
                    body_pos++;
                }
            }
        }

        offset += byte_count;
    }

    return omf;
}

/*===========================================================================
 * OMF File Writing
 *===========================================================================*/

int omf_file_write(const omf_file_t *omf, const char *path) {
    return omf_file_write_opts(omf, path, NULL);
}

int omf_file_write_opts(const omf_file_t *omf, const char *path,
                        const omf_write_opts_t *opts) {
    if (!omf || !path) {
        set_error("Invalid parameters");
        return -1;
    }

    FILE *fp = fopen(path, "wb");
    if (!fp) {
        set_error("Cannot create file: %s", path);
        return -1;
    }

    int result = omf_file_write_fp_opts(omf, fp, opts);
    fclose(fp);
    return result;
}

int omf_file_write_fp(const omf_file_t *omf, FILE *fp) {
    return omf_file_write_fp_opts(omf, fp, NULL);
}

typedef struct {
    uint32_t index;
    uint32_t value;
} omf_symbol_position_t;

static int omf_compare_symbol_positions(const void *a, const void *b) {
    const omf_symbol_position_t *x = a, *y = b;
    if (x->value != y->value) return x->value < y->value ? -1 : 1;
    return x->index < y->index ? -1 : x->index != y->index;
}

/* An expression consumes its patch bytes atomically. An equate naming a byte
 * inside that field needs SegDisp, because GLOBAL cannot sit inside EXPR. */
static bool omf_symbol_is_positional(const omf_segment_t *seg,
                                     const omf_symbol_t *sym) {
    if (sym->is_entry) return false;
    if (sym->is_absolute || sym->type == 'G' || sym->value > seg->data_len)
        return false;
    for (size_t e = 0; e < seg->extern_ref_count; e++) {
        const omf_extern_ref_t *ref = &seg->extern_refs[e];
        if (sym->value > ref->offset &&
            (uint64_t)sym->value < (uint64_t)ref->offset + ref->size)
            return false;
    }
    return true;
}

/* Ledger ASM-227.  A GLOBAL the segment keeps as a definition record (an ORCA
 * ENTRY line) goes out there, in source order, not as a positional symbol. */
static bool omf_def_record_shadows(const omf_segment_t *seg, const char *name) {
    for (size_t d = 0; d < seg->def_rec_count; d++)
        if (seg->def_recs[d].op == OMF_REC_GLOBAL &&
            strcmp(seg->def_recs[d].name, name) == 0)
            return true;
    return false;
}

/* Asm65816 2.1.0 FKeep SKLDF: op, name, length(2), type, private, and for
 * EQU/GEQU the value (KL6: $81 value $00 when fixed).  SKDAT: $E4 + name. */
static void omf_emit_def_record(omf_write_buf_t *ob, const omf_def_record_t *d) {
    omf_buf_write_byte(ob, d->op);
    omf_buf_write_byte(ob, d->name_len);
    omf_buf_write(ob, d->name, d->name_len);
    if (d->op == OMF_REC_USING || d->op == OMF_REC_STRONG) return;   /* name only */
    omf_buf_write_byte(ob, (uint8_t)(d->length & 0xFF));
    omf_buf_write_byte(ob, (uint8_t)(d->length >> 8));
    omf_buf_write_byte(ob, d->type);
    omf_buf_write_byte(ob, d->priv);
    if (d->op == OMF_REC_EQU || d->op == OMF_REC_GEQU) {
        uint8_t v4[4];
        omf_buf_write_byte(ob, d->expr_op);
        write_u32_le(v4, d->value);
        omf_buf_write(ob, v4, 4);
        omf_buf_write_byte(ob, 0x00);
    }
}

static void omf_emit_positional_symbol(omf_write_buf_t *ob,
                                       const omf_symbol_t *sym) {
    omf_buf_write_byte(ob, OMF_REC_GLOBAL);
    omf_buf_write_byte(ob, sym->name_len);
    omf_buf_write(ob, sym->name, sym->name_len);
    omf_buf_write_byte(ob, 0); /* length attribute, low */
    omf_buf_write_byte(ob, 0); /* length attribute, high */
    omf_buf_write_byte(ob, sym->type);
    omf_buf_write_byte(ob, sym->is_private ? 1 : 0); /* private (ASM-77) */
}

int omf_file_write_fp_opts(const omf_file_t *omf, FILE *fp,
                           const omf_write_opts_t *opts) {
    if (!omf || !fp) {
        set_error("Invalid parameters");
        return -1;
    }
    for (size_t s = 0; s < omf->segment_count; s++) {
        const omf_segment_t *seg = &omf->segments[s];
        for (size_t i = 0; i < seg->symbol_count; i++) {
            const omf_symbol_t *sym = &seg->symbols[i];
            if (!sym->is_entry) continue;
            omf_rec_t entry; memset(&entry, 0, sizeof(entry));
            entry.name_len = sym->name_len;
            memcpy(entry.name, sym->name, sym->name_len);
            entry.value = sym->value;
            if ((seg->kind & 0x1F) != OMF_KIND_LIBRARY || seg->label_len != 0 ||
                !omf_entry_write_supported(&entry)) {
                set_error("Cannot write ENTRY '%s': requires an unambiguous library dictionary record with LABLEN=0", sym->name);
                return -1;
            }
        }
    }

    /* opts==NULL => every write-path gate OFF (the golden-by-construction path).
     * Materialize a local zero-default so the body can read fields freely. */
    omf_write_opts_t wopts;
    memset(&wopts, 0, sizeof(wopts));
    if (opts) wopts = *opts;
    /* Ledger ASM-221.  An omitted segment renumbers the ones after it; an interseg
     * record names a segment by number, so it would point at the wrong one. */
    if (wopts.omit_seg_num) {
        for (size_t s = 0; s < omf->segment_count; s++)
            if (omf->segments[s].interseg_count) {
                set_error("Cannot omit segment %u: segment '%s' has interseg records",
                          (unsigned)wopts.omit_seg_num, omf->segments[s].seg_name);
                return -1;
            }
    }
    const bool use_super_interseg = wopts.super_interseg;
    (void)use_super_interseg;  /* consumed by the F-SUPER emit path below */

    /* F-WIDERELOC: when ON, a reloc/interseg whose fields overflow the compact
     * cRELOC/cINTERSEG layout escalates to the full-width RELOC ($E2) / INTERSEG
     * ($E3) form instead of silently truncating. DEFAULT OFF => every reloc is
     * compact (byte-identical golden by construction). The body_size pre-pass and
     * the emit loop both gate on this same `use_wide_reloc` + the SINGLE
     * omf_*_needs_wide() predicate, so the segment byte_count can never desync. */
    const bool use_wide_reloc = wopts.wide_reloc;

    /* Arm the compact-encoder STRICT guard for the duration of a wide write (it
     * only fires when ALSO ROSETTA_STRICT_EMIT — catches a wide reloc that slips
     * past escalation). Cleared at every return path below. */
    omf_records_set_wide_active(use_wide_reloc ? 1 : 0);

    /* (F-FAILLOUD note above: the >64K cRELOC case is NOT fail-loud here — it is
     * byte-correct on absolute-ORG'd corpus segments and belongs to F-BYTEID's
     * --wide-reloc, which has the segment-base model to handle it correctly.) */

    /* Initialize write buffer (Iteration 51) */
    omf_write_buf_t wbuf;
    omf_buf_init(&wbuf, fp);

    for (size_t i = 0; i < omf->segment_count; i++) {
        const omf_segment_t *seg = &omf->segments[i];
        if (wopts.omit_seg_num && seg->seg_num == wopts.omit_seg_num)
            continue;   /* ASM-221 */

        /* Calculate segment size. Canonical OMF v2.1: 44-byte header + 10-byte LOADNAME +
           Pascal SEGNAME (1 + name). Use the ACTUAL name length (write_pstring emits strlen),
           not the cached seg_name_len which can desync from the "~"-prefixed name -> a wrong
           DISPDATA/byte_count that mis-aligns the linker and drops the relocations.
           (Was the -1-shifted lib65816 "49 + 1 + name_len".) */
        size_t name_len = strlen(seg->seg_name);
        if (name_len > 255) name_len = 255;
        size_t header_size = 44 + 10 + 1 + name_len;
        /* Calculate body size including all records */
        size_t body_size = 0;

        /* CONST/LCONST + DS records.  Walk seg->data with the same
         * scan logic the writer uses below so byte_count matches the
         * actual written body.  Mirrors the DS-optimization in the
         * body-write loop further down. */
        if (seg->data_len > 0) {
            const uint32_t DS_THRESHOLD = 16;
            size_t i = 0;
            while (i < seg->data_len) {
                size_t org_boundary = seg->data_len;

                size_t zero_start = i;
                size_t zero_len = 0;
                while (zero_start + zero_len < org_boundary &&
                       seg->data[zero_start + zero_len] == 0) {
                    zero_len++;
                }

                if (zero_len >= DS_THRESHOLD && zero_start == i) {
                    body_size += 5;  /* DS opcode + 4-byte length */
                    i += zero_len;
                    continue;
                }

                size_t scan = i;
                while (scan < org_boundary) {
                    size_t zeros = 0;
                    while (scan + zeros < org_boundary &&
                           seg->data[scan + zeros] == 0) {
                        zeros++;
                    }
                    if (zeros >= DS_THRESHOLD) break;
                    scan += (zeros > 0 ? zeros : 1);
                }
                size_t run_len = scan - i;
                if (run_len > 0) {
                    if (run_len <= 0xDF) body_size += 1;
                    else body_size += 5;
                    body_size += run_len;
                }
                i = scan;
            }
        }

        /* Precompute SUPER record body (page-based encoding size varies) */
        size_t reloc2_count_pre = 0, reloc3_count_pre = 0;
        for (size_t r = 0; r < seg->reloc_count; r++) {
            if (omf_super_reloc_ok(seg, &seg->relocs[r], 2)) reloc2_count_pre++;
            else if (omf_super_reloc_ok(seg, &seg->relocs[r], 3)) reloc3_count_pre++;
        }

        bool use_super2_pre = (reloc2_count_pre >= 8);
        bool use_super3_pre = (reloc3_count_pre >= 8);

        uint8_t precomp_super_body[4096];
        size_t precomp_super_len = 0;  /* 0 = no SUPER record */
        /* R2/R3: per-reloc decision array, indexed by seg->relocs[] index.
         * true  = this reloc landed in the SUPER page-list (skip in fallback);
         * false = emit a cRELOC for it (either not a SUPER candidate, or it
         * spilled because its page already had 127 sites / the buffer filled).
         * Computed ONCE in the precompute and reused by the emit so the
         * body_size header and the emitted bytes can never desync. */
        bool *reloc_in_super = NULL;
        if (seg->reloc_count > 0) {
            reloc_in_super = (bool*)alloc_zero(seg->reloc_count * sizeof(bool));
        }

        if (use_super2_pre || use_super3_pre) {
            uint8_t super_type = use_super3_pre ? OMF_SUPER_RELOC3 : OMF_SUPER_RELOC2;
            uint8_t target_size = use_super3_pre ? 3 : 2;

            uint32_t *offsets = (uint32_t*)alloc_zero(seg->reloc_count * sizeof(uint32_t));
            size_t   *src_idx = (size_t*)alloc_zero(seg->reloc_count * sizeof(size_t));
            bool     *landed  = (bool*)alloc_zero(seg->reloc_count * sizeof(bool));
            size_t offset_count = 0;
            for (size_t r = 0; r < seg->reloc_count; r++) {
                if (omf_super_reloc_ok(seg, &seg->relocs[r], target_size)) {
                    src_idx[offset_count] = r;
                    offsets[offset_count++] = seg->relocs[r].offset;
                }
            }

            precomp_super_body[0] = super_type;
            /* R2/R3: tracked builder — byte-identical to the plain builder when
             * nothing spills, but reports which sites actually landed so the
             * dropped ones get a cRELOC instead of vanishing. */
            precomp_super_len = omf_super_emit_pagelist_tracked(
                precomp_super_body, sizeof(precomp_super_body), 1,
                offsets, offset_count, landed);

            for (size_t k = 0; k < offset_count; k++) {
                if (landed[k]) {
                    reloc_in_super[src_idx[k]] = true;
                }
            }
            free(offsets);
            free(src_idx);
            free(landed);

            body_size += 5 + precomp_super_len;  /* Exact SUPER record size */
            /* Remaining reloc size: every reloc NOT marked landed (R2/R3:
             * includes spilled sites) gets a fallback record. F-WIDERELOC: size
             * each by its CHOSEN form via the SAME omf_reloc_needs_wide()
             * predicate the emit loop uses — RELOC ($E2, 11B) when wide+needs_wide,
             * else cRELOC ($F5, 7B). */
            { omf_rec_t z; memset(&z, 0, sizeof(z));
              size_t creloc_sz = omf_rec_size_from_table(OMF_REC_cRELOC, &z);
              size_t reloc_sz  = omf_rec_size_from_table(OMF_REC_RELOC,  &z);
              for (size_t r = 0; r < seg->reloc_count; r++) {
                  if (reloc_in_super && reloc_in_super[r]) continue;  /* in SUPER */
                  body_size += (use_wide_reloc &&
                                omf_reloc_needs_wide(seg->relocs[r].offset,
                                                     seg->relocs[r].value))
                                   ? reloc_sz : creloc_sz;
              } }
        } else {
            /* No SUPER: every reloc is a fallback record. F-WIDERELOC: escalate
             * to RELOC ($E2) when wide+needs_wide, else cRELOC ($F5). */
            { omf_rec_t z; memset(&z, 0, sizeof(z));
              size_t creloc_sz = omf_rec_size_from_table(OMF_REC_cRELOC, &z);
              size_t reloc_sz  = omf_rec_size_from_table(OMF_REC_RELOC,  &z);
              for (size_t r = 0; r < seg->reloc_count; r++) {
                  body_size += (use_wide_reloc &&
                                omf_reloc_needs_wide(seg->relocs[r].offset,
                                                     seg->relocs[r].value))
                                   ? reloc_sz : creloc_sz;
              } }
        }

        /* Intersegment. DEFAULT (flag OFF): one cINTERSEG ($F6) per interseg,
         * VERBATIM. Flag ON (use_super_interseg, F-SUPER): bucket intersegs that
         * map to a SUPER subtype $02-$25 with >=8 density into one $F7 each; the
         * remainder spills as cINTERSEG. The `super_is_bucket[]` decision array
         * is computed ONCE here and re-read by the emit loop below so the
         * body_size header and the emitted bytes can never desync. */
        bool   super_is_bucket[0x26];   /* indexed by subtype $02..$25 */
        memset(super_is_bucket, 0, sizeof(super_is_bucket));
        size_t super_interseg_bucketed = 0;   /* count moved into $F7 records */
        if (use_super_interseg && seg->interseg_count > 0) {
            uint32_t bkt_off[4096];
            for (uint8_t st = 0x02; st <= 0x25; st++) {
                size_t cnt = omf_super_collect_interseg(seg, st, bkt_off,
                                                        sizeof(bkt_off)/sizeof(bkt_off[0]));
                if (cnt < 8) continue;  /* same density threshold as RELOC */
                /* Build the page-data into a scratch buffer to (a) size it and
                 * (b) guard the fixed 4096B precomp buffer. The emit re-runs the
                 * IDENTICAL collect+build, so the bytes match exactly. */
                uint8_t scratch[4096];
                scratch[0] = st;
                size_t plen = omf_super_emit_pagelist(scratch, sizeof(scratch), 1,
                                                      bkt_off, cnt);
                /* Buffer guard: a full $F7 record is opcode(1)+super_len(4)+plen.
                 * If the page-data overran the scratch (would silently truncate),
                 * spill this whole bucket as cINTERSEG instead. */
                if (plen >= sizeof(scratch)) continue;
                super_is_bucket[st] = true;
                super_interseg_bucketed += cnt;
                body_size += 5 + plen;  /* $F7 + super_len(4) + {subtype+pagedata} */
            }
        }
        (void)super_interseg_bucketed;  /* per-record bucket decision sizes below */
        /* Every interseg NOT moved into a $F7 bucket gets a fallback record.
         * F-WIDERELOC: size each by its CHOSEN form via the SAME
         * omf_interseg_needs_wide() predicate the emit loop uses — INTERSEG ($E3,
         * 15B) when wide+needs_wide, else cINTERSEG ($F6, 8B). */
        { omf_rec_t z; memset(&z, 0, sizeof(z));
          size_t cinter_sz = omf_rec_size_from_table(OMF_REC_cINTERSEG, &z);
          size_t inter_sz  = omf_rec_size_from_table(OMF_REC_INTERSEG,  &z);
          for (size_t r = 0; r < seg->interseg_count; r++) {
              const omf_interseg_t *is = &seg->intersegs[r];
              if (use_super_interseg) {
                  uint8_t st = omf_super_interseg_subtype((uint8_t)is->size,
                                                          (uint8_t)is->shift,
                                                          (uint16_t)is->file_num,
                                                          (uint16_t)is->seg_num);
                  if (st && super_is_bucket[st]) continue;  /* in the $F7 bucket */
              }
              body_size += (is->file_num != 1 || (use_wide_reloc &&
                            omf_interseg_needs_wide(is->offset, is->seg_offset,
                                                    is->seg_num)))
                               ? inter_sz : cinter_sz;
          } }

        /* Extern refs: EXPR records */
        for (size_t e = 0; e < seg->extern_ref_count; e++) {
            size_t ename_len = strlen(seg->extern_refs[e].name);
            if (ename_len > 245) ename_len = 245;
            /* Ledger L65-01.  This must mirror the EMITTER exactly: it is
             * the authoritative BYTECNT, so an over-estimate leaves the
             * next segment's header at the wrong offset and corrupts the
             * file.  The legacy record is fixed-size; the spec record is
             * NOT -- the addend and shift terms are emitted only when
             * non-zero, so it is six or twelve bytes shorter whenever
             * they are.
             *
             *   legacy: EB len op_size $83 shift offset(4) size nlen name
             *   spec:   EB size $83 nlen name [$81 off $01] [$81 sh $07] $00
             */
            body_size += 11 + ename_len;
            /* RELEXPR (ASM-65): the four-byte origin. */
            if (seg->extern_refs[e].rel_origin)
                body_size += 4;
            /* SYMDIFF (name2 set): + PushLabel(1) + name2_len(1) + name2(M) + Sub(1) */
            if (seg->extern_refs[e].name2[0]) {
                size_t n2len = strlen(seg->extern_refs[e].name2);
                if (n2len > 245) n2len = 245;
                body_size += 3 + n2len;
            }
        }

        /* Symbols: GLOBAL format; per-symbol size from the unified table
         * (body_size depends on name_len -> build a record carrying it). */
        for (size_t s = 0; s < seg->symbol_count; s++) {
            if (seg->symbols[s].is_entry || seg->symbols[s].exported) {
                omf_rec_t gz; memset(&gz, 0, sizeof(gz));
                gz.name_len = seg->symbols[s].name_len;
                body_size += omf_rec_size_from_table(seg->symbols[s].is_entry
                    ? OMF_REC_ENTRY : OMF_REC_GLOBAL, &gz);
            }
        }

        /* END record: 1 byte */
        body_size += 1;

        uint32_t byte_count = (uint32_t)(header_size + body_size);

        /* Write canonical OMF v2.1 header (44 bytes) + LOADNAME(10) + Pascal SEGNAME + body.
           DISPNAME=44, DISPDATA=header_size (=44+10+1+name_len). */
        uint16_t dispname = 44;
        uint16_t dispdata = (uint16_t)header_size;
        uint8_t hdr[44];
        memset(hdr, 0, sizeof(hdr));

        write_u32_le(hdr, byte_count);
        write_u32_le(hdr + 4, seg->res_space);
        /* LENGTH includes RESSPC (ORCA/M 2.0 p. 489; ledger LNK-69). */
        write_u32_le(hdr + 8, (uint32_t)(seg->data_len + seg->res_space));
        hdr[12] = 0;                  /* +0C reserved (oldKind) */
        hdr[13] = seg->label_len;     /* +0D LABLEN */
        hdr[14] = 4;                  /* +0E NUMLEN */
        hdr[15] = OMF_VERSION;        /* +0F VERSION */
        write_u32_le(hdr + 16, seg->bank_size);
        write_u16_le(hdr + 20, seg->kind);
        write_u16_le(hdr + 22, seg->unused);
        write_u32_le(hdr + 24, seg->org);
        write_u32_le(hdr + 28, seg->align);
        hdr[32] = 0;                  /* +20 NUMSEX */
        hdr[33] = 0;                  /* +21 LCBANK */
        write_u16_le(hdr + 34, (uint16_t)(wopts.omit_seg_num && seg->seg_num > wopts.omit_seg_num
                                          ? seg->seg_num - 1 : seg->seg_num));   /* ASM-221 */
        write_u32_le(hdr + 36, seg->entry);
        write_u16_le(hdr + 40, dispname);   /* +28 DISPNAME */
        write_u16_le(hdr + 42, dispdata);   /* +2A DISPDATA */

        /* Ledger L65-04.  Emit the segment TWICE: pass 0 into a counting
         * buffer to measure the body, pass 1 for real once BYTECNT is known.
         * The estimate block above is kept because it also precomputes the
         * SUPER record and the wide-reloc decisions, but its `body_size` is
         * superseded here -- a hand-maintained parallel size calculation is
         * exactly what let a variable-length record ship with an inflated
         * BYTECNT in 27 corpus modules while every test passed. */
        /* Ledger L65-04: external references in address order, so one cursor
         * can walk them alongside the data. */
        uint32_t *ref_order = NULL;
        size_t ref_n = 0;
        if (seg->extern_ref_count > 0) {
            ref_order = (uint32_t *)alloc_zero(seg->extern_ref_count * sizeof(uint32_t));
            if (!ref_order) { omf_buf_flush(&wbuf); return -1; }
            for (size_t k = 0; k < seg->extern_ref_count; k++) ref_order[k] = (uint32_t)k;
            /* insertion sort by offset: the counts here are small and this keeps
             * the comparator free of a pointer back into seg */
            for (size_t a = 1; a < seg->extern_ref_count; a++) {
                uint32_t v = ref_order[a];
                size_t bx = a;
                while (bx > 0 &&
                       seg->extern_refs[ref_order[bx - 1]].offset >
                       seg->extern_refs[v].offset) {
                    ref_order[bx] = ref_order[bx - 1];
                    bx--;
                }
                ref_order[bx] = v;
            }
            ref_n = seg->extern_ref_count;
        }

        omf_symbol_position_t *sym_order = NULL;
        size_t sym_n = 0;
        if (seg->symbol_count) {
            sym_order = alloc_zero(seg->symbol_count * sizeof(*sym_order));
            if (!sym_order) {
                free(ref_order);
                free(reloc_in_super);
                omf_buf_flush(&wbuf);
                omf_records_set_wide_active(0);
                return -1;
            }
            for (size_t s = 0; s < seg->symbol_count; s++) {
                if (seg->symbols[s].exported &&
                    omf_symbol_is_positional(seg, &seg->symbols[s]) &&
                    !omf_def_record_shadows(seg, seg->symbols[s].name)) {
                    sym_order[sym_n].index = (uint32_t)s;
                    sym_order[sym_n++].value = seg->symbols[s].value;
                }
            }
            qsort(sym_order, sym_n, sizeof(*sym_order), omf_compare_symbol_positions);
        }

        omf_write_buf_t mbuf;
        for (int bpass = 0; bpass < 2; bpass++) {
            omf_write_buf_t *ob;
            size_t ref_next = 0;    /* cursor into ref_order, per pass */
            size_t sym_next = 0;    /* measuring must not exhaust the real pass */
            size_t def_next = 0;    /* ASM-227 definition records, per pass */
            if (bpass == 0) {
                omf_buf_init(&mbuf, NULL);   /* NULL fp = count, do not write */
                ob = &mbuf;
            } else {
                /* pass 0 counted the fixed header too -- it is the same
                 * length either way, so subtracting it leaves the body. */
                body_size = mbuf.written - header_size;
                byte_count = (uint32_t)(header_size + body_size);
                write_u32_le(hdr, byte_count);
                ob = &wbuf;
            }
            /* Write fixed header (44 bytes) */
            omf_buf_write(ob, hdr, 44);

            /* LOADNAME (10 bytes, space-padded) */
            uint8_t loadname[10];
            write_padded_string(loadname, seg->load_name, 10);
            omf_buf_write(ob, loadname, 10);

            /* Write segment name (Pascal string) */
            uint8_t name_buf[256];
            size_t name_bytes = write_pstring(name_buf, seg->seg_name, 255);
            omf_buf_write(ob, name_buf, name_bytes);

            /* Write body.  Walk seg->data and intersperse LCONST runs with
             * DS records for long zero runs.  This matches what reference
             * Apple-built OMF produces (long zero fills emit DS, not LCONST), and
             * makes the output much smaller for sources that pad to fixed
             * addresses — Port7.aii reference is 556 bytes vs our previous
             * ~50KB LCONST-everything output.  Threshold of 16 bytes
             * balances DS overhead (5 bytes per record) against the win. */
            if (seg->data_len > 0) {
                const uint32_t DS_THRESHOLD = 16;
                size_t i = 0;
                while (i < seg->data_len) {
                    /* Ledger L65-04: a reference whose patch site is HERE goes
                     * out after any positional labels at that address. */
                    while (sym_next < sym_n && sym_order[sym_next].value == i) {
                        omf_emit_positional_symbol(ob,
                            &seg->symbols[sym_order[sym_next++].index]);
                    }
                    while (def_next < seg->def_rec_count &&
                           seg->def_recs[def_next].pos <= i)
                        omf_emit_def_record(ob, &seg->def_recs[def_next++]);
                    /* A reference whose patch site is HERE goes
                     * out before the data, and consumes the bytes it patches. */
                    if (ref_next < ref_n &&
                        seg->extern_refs[ref_order[ref_next]].offset <= i) {
                        size_t took = omf_emit_extern_ref(ob,
                                          &seg->extern_refs[ref_order[ref_next]]);
                        ref_next++;
                        i += took;
                        continue;
                    }

                    /* F-ORG: emit any $E1 ORG markers recorded AT this run boundary
                     * BEFORE the run starting here, then clamp the run so it can't
                     * cross the next marker. The SAME clamp drives the body_size
                     * pre-pass above, so the split overhead is accounted identically.
                     * Flag OFF: org_boundary == data_len, no markers => verbatim. */
                    size_t org_boundary = seg->data_len;
                    /* ...and never let a run cross the next reference. */
                    if (ref_next < ref_n) {
                        uint32_t nx = seg->extern_refs[ref_order[ref_next]].offset;
                        if (nx > i && nx < org_boundary) org_boundary = nx;
                    }
                    if (sym_next < sym_n && sym_order[sym_next].value < org_boundary)
                        org_boundary = sym_order[sym_next].value;
                    if (def_next < seg->def_rec_count &&
                        seg->def_recs[def_next].pos < org_boundary)
                        org_boundary = seg->def_recs[def_next].pos;
                    /* Look ahead for a zero run starting at i. */
                    size_t zero_start = i;
                    size_t zero_len = 0;
                    while (zero_start + zero_len < org_boundary &&
                           seg->data[zero_start + zero_len] == 0) {
                        zero_len++;
                    }

                    if (zero_len >= DS_THRESHOLD && zero_start == i) {
                        /* Emit DS record for this zero run, no preceding data. */
                        omf_buf_write_byte(ob, OMF_REC_DS);
                        omf_buf_write_long(ob, (uint32_t)zero_len);
                        i += zero_len;
                        continue;
                    }

                    /* Find the next zero run (or end-of-segment).  Anything
                     * up to that point goes into a LCONST/CONST record. */
                    size_t run_start = i;
                    size_t scan = i;
                    while (scan < org_boundary) {
                        /* Count zeros at scan; if long enough to break out, stop. */
                        size_t zeros = 0;
                        while (scan + zeros < org_boundary &&
                               seg->data[scan + zeros] == 0) {
                            zeros++;
                        }
                        if (zeros >= DS_THRESHOLD) break;
                        scan += (zeros > 0 ? zeros : 1);
                    }
                    size_t run_len = scan - run_start;
                    if (run_len > 0) {
                        if (run_len <= 0xDF) {
                            omf_buf_write_byte(ob, (uint8_t)run_len);
                        } else {
                            omf_buf_write_byte(ob, OMF_REC_LCONST);
                            omf_buf_write_long(ob, (uint32_t)run_len);
                        }
                        omf_buf_write(ob, seg->data + run_start, run_len);
                    }
                    i = scan;
                }
            }
            /* End labels and empty segments have no following data run. */
            while (sym_next < sym_n && sym_order[sym_next].value == seg->data_len) {
                omf_emit_positional_symbol(ob,
                    &seg->symbols[sym_order[sym_next++].index]);
            }
            while (def_next < seg->def_rec_count)   /* ASM-227: at or past the end */
                omf_emit_def_record(ob, &seg->def_recs[def_next++]);
            /* F-ORG: emit any ORG markers at the END boundary (body_off == data_len),
             * incl. the data_len==0 case where the data loop above never ran. The
             * body_size pre-pass added 5 bytes for EVERY marker, so each marker — at
             * start, interior run boundary, or end — must emit exactly once. */

            /* Write relocation records - use precomputed SUPER if available */
            if (precomp_super_len > 0) {
                /* Write precomputed SUPER record */
                omf_buf_write_byte(ob, OMF_REC_SUPER);
                omf_buf_write_long(ob, (uint32_t)precomp_super_len);
                omf_buf_write(ob, precomp_super_body, precomp_super_len);

                /* Write remaining relocations that weren't in SUPER (cRELOC via the
                 * unified table encode — byte-identical to the prior inline emit).
                 * R2/R3: skip ONLY relocs that actually LANDED in the SUPER page-list
                 * (reloc_in_super[r]); a candidate that SPILLED (>127/page or buffer
                 * overflow) is NOT marked, so it gets its cRELOC here instead of
                 * being silently dropped. */
                for (size_t r = 0; r < seg->reloc_count; r++) {
                    const omf_reloc_t *reloc = &seg->relocs[r];
                    if (reloc_in_super && reloc_in_super[r]) continue;  /* landed in SUPER */
                    omf_rec_t rr;
                    memset(&rr, 0, sizeof(rr));
                    rr.size = (uint8_t)reloc->size;
                    rr.shift = (uint8_t)reloc->shift;
                    rr.offset = reloc->offset;
                    rr.value = reloc->value;
                    /* F-WIDERELOC: escalate >64K offset/value to RELOC ($E2). The
                     * escalation set is DISJOINT from the SUPER-batched set above:
                     * a SUPER-landed reloc never reaches this compact/escalation
                     * path (the `continue` enforces it; assert documents it). */
                    if (use_wide_reloc &&
                        omf_reloc_needs_wide(reloc->offset, reloc->value)) {
                        assert(!(reloc_in_super && reloc_in_super[r]) &&
                               "wide reloc must not also be SUPER-batched");
                        rr.opcode = OMF_REC_RELOC;
                    } else {
                        rr.opcode = OMF_REC_cRELOC;
                    }
                    omf_emit_record_table(ob, &rr);
                }
            } else {
                /* cRELOC for all relocations (small count) — via table encode.
                 * F-WIDERELOC: escalate >64K offset/value to RELOC ($E2). */
                for (size_t r = 0; r < seg->reloc_count; r++) {
                    const omf_reloc_t *reloc = &seg->relocs[r];
                    omf_rec_t rr;
                    memset(&rr, 0, sizeof(rr));
                    rr.size = (uint8_t)reloc->size;
                    rr.shift = (uint8_t)reloc->shift;
                    rr.offset = reloc->offset;
                    rr.value = reloc->value;
                    rr.opcode = (use_wide_reloc &&
                                 omf_reloc_needs_wide(reloc->offset, reloc->value))
                                    ? OMF_REC_RELOC : OMF_REC_cRELOC;
                    omf_emit_record_table(ob, &rr);
                }
            }

            /* Write intersegment records. Flag ON (F-SUPER): emit one $F7 per active
             * bucket FIRST (subtype order $02..$25, using the IDENTICAL collect+build
             * the body_size pre-pass used), then spill every NON-bucketed interseg as
             * cINTERSEG. Flag OFF: every interseg is a cINTERSEG (VERBATIM). */
            if (use_super_interseg) {
                uint32_t bkt_off[4096];
                for (uint8_t st = 0x02; st <= 0x25; st++) {
                    if (!super_is_bucket[st]) continue;
                    /* Cast away const: writer owns the segment being serialized. */
                    omf_super_materialize_bucket((omf_segment_t *)seg, st);
                    size_t cnt = omf_super_collect_interseg(seg, st, bkt_off,
                                                            sizeof(bkt_off)/sizeof(bkt_off[0]));
                    uint8_t body[4096];
                    body[0] = st;
                    size_t plen = omf_super_emit_pagelist(body, sizeof(body), 1,
                                                          bkt_off, cnt);
                    omf_buf_write_byte(ob, OMF_REC_SUPER);
                    omf_buf_write_long(ob, (uint32_t)plen);   /* super_len = subtype+pagedata */
                    omf_buf_write(ob, body, plen);
                }
            }
            for (size_t r = 0; r < seg->interseg_count; r++) {
                const omf_interseg_t *iseg = &seg->intersegs[r];
                if (use_super_interseg) {
                    uint8_t st = omf_super_interseg_subtype((uint8_t)iseg->size,
                                                            (uint8_t)iseg->shift,
                                                            (uint16_t)iseg->file_num,
                                                            (uint16_t)iseg->seg_num);
                    if (st && super_is_bucket[st]) continue;  /* moved into the $F7 bucket */
                }
                omf_rec_t ir;
                memset(&ir, 0, sizeof(ir));
                ir.size = (uint8_t)iseg->size;
                ir.shift = (uint8_t)iseg->shift;
                ir.offset = iseg->offset;
                ir.seg_offset = iseg->seg_offset;
                /* F-WIDERELOC: escalate to INTERSEG ($E3) when wide+needs_wide
                 * (offset/seg_offset >64K or seg_num >255). The current file is
                 * file_num=1; other file numbers always require the full record.
                 * The compact form would truncate
                 * seg_num to 8 bits and offset/seg_offset to 16 bits. */
                if (iseg->file_num != 1 || (use_wide_reloc &&
                    omf_interseg_needs_wide(iseg->offset, iseg->seg_offset,
                                            iseg->seg_num))) {
                    ir.opcode = OMF_REC_INTERSEG;
                    ir.file_num = iseg->file_num;
                    ir.seg_num = (uint16_t)iseg->seg_num;  /* full 16-bit */
                } else {
                    ir.opcode = OMF_REC_cINTERSEG;
                    ir.seg_num = (uint8_t)iseg->seg_num;
                }
                omf_emit_record_table(ob, &ir);
            }

            /* Positional labels were emitted alongside their data. Emit the
             * remaining equates here. */
            for (size_t s = 0; s < seg->symbol_count; s++) {
                const omf_symbol_t *sym = &seg->symbols[s];
                if (sym->is_entry) {
                    omf_rec_t entry; memset(&entry, 0, sizeof(entry));
                    entry.opcode = OMF_REC_ENTRY;
                    entry.name_len = sym->name_len;
                    memcpy(entry.name, sym->name, sym->name_len);
                    entry.value = sym->value;
                    omf_emit_record_table(ob, &entry);
                    continue;
                }
                if (!sym->exported) continue;
                if (omf_symbol_is_positional(seg, sym))
                    continue;
                if (omf_def_record_shadows(seg, sym->name)) continue;   /* ASM-227 */
                /* Equates and labels inside an indivisible EXPR field use
                 * GEQU. Value ($81) is absolute; SegDisp ($87) retains the
                 * segment-relative address when the loader moves the segment. */
                uint8_t v4[4];
                omf_buf_write_byte(ob, OMF_REC_GEQU);
                omf_buf_write_byte(ob, sym->name_len);
                omf_buf_write(ob, sym->name, sym->name_len);
                omf_buf_write_byte(ob, 0);            /* length attr, low  */
                omf_buf_write_byte(ob, 0);            /* length attr, high */
                omf_buf_write_byte(ob, 'G');          /* equate operation */
                omf_buf_write_byte(ob, 0);            /* private           */
                omf_buf_write_byte(ob, sym->is_absolute ? 0x81 : 0x87); /* Value / SegDisp */
                write_u32_le(v4, sym->value);
                omf_buf_write(ob, v4, 4);
                omf_buf_write_byte(ob, 0x00);         /* End of expression */
            }

            /* Write END record */
            omf_buf_write_byte(ob, OMF_REC_END);
        }
        free(reloc_in_super);  /* R2/R3: per-reloc SUPER-landed decision array */
        free(ref_order);       /* L65-04 positional reference order */
        free(sym_order);
    }

    /* Flush any remaining buffered data */
    omf_buf_flush(&wbuf);

    omf_records_set_wide_active(0);   /* disarm the STRICT guard */
    return wbuf.error ? -1 : 0;
}
