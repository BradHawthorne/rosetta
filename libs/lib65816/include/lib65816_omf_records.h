/**
 * @file lib65816_omf_records.h
 * @brief Unified OMF record-descriptor table (S-CODEC foundation sliver).
 *
 * ONE descriptor table over all 22 OMF record opcodes is the single source of:
 *   - the opcode enumeration + canonical record NAME (omf_record_str routes here),
 *   - a reference WIRE CODEC (encode/decode/body_size) over a neutral value
 *     struct, used by the machine-checked startup SYMMETRY assert
 *     decode(encode(r)) == r per cell (the check cc65 itself lacks),
 *   - the dispatch backbone the asm-read, asm-write and liblink-read switches
 *     route through (each production case wraps the VERBATIM current code).
 *
 * BYTE-IDENTITY IS THE LAW: this module changes NO emitted byte. The reference
 * codec here exists only to drive the symmetry assert; production read/write
 * paths keep their verbatim logic and merely dispatch by opcode through this
 * single table (so the opcode set + names can never silently drift between the
 * three switches).
 *
 * Method: cc65's one-`objdefs.h`-across-all-tools descriptor-table discipline +
 * its seek-back-and-patch variable-body sizing, UPGRADED with our symmetry assert.
 * NO new record encoders are added here (LOCAL/EQU/GEQU/ENTRY/wide-reloc encoders
 * are later Phase-2 consumers).
 */

#ifndef LIB65816_OMF_RECORDS_H
#define LIB65816_OMF_RECORDS_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#include "lib65816_omf.h"

#ifdef __cplusplus
extern "C" {
#endif

/*===========================================================================
 * Neutral record value struct (for the reference codec + symmetry assert).
 *
 * This is a flat union-ish carrier covering the field set of every fixed-shape
 * record the symmetry assert exercises. It is NOT used on the production
 * read/write path (those use omf_segment_t directly) — it only round-trips a
 * synthetic record through the reference codec.
 *===========================================================================*/

typedef struct {
    uint8_t  opcode;        /* OMF_REC_* */

    /* generic 4-byte operand (ALIGN/ORG/DS/LCONST length/MEM reserve/CONST len) */
    uint32_t u32;

    /* reloc / interseg fields (cRELOC/RELOC/cINTERSEG/INTERSEG) */
    uint8_t  size;
    uint8_t  shift;
    uint32_t offset;
    uint32_t value;
    uint16_t seg_num;
    uint32_t seg_offset;
    uint16_t file_num;

    /* symbol/name fields (GLOBAL/LOCAL/ENTRY/GEQU/EQU/USING/STRONG/EXPR-extern) */
    char     name[256];
    uint8_t  name_len;
    uint8_t  sym_type;      /* 'N' etc. */
    uint8_t  sym_priv;

    /* SUPER ($F7) carrier (F-SUPER). super_type is the $F7 subtype byte
     * ($00 RELOC2, $01 RELOC3, $02-$25 INTERSEG group). The patch sites are a
     * small (page,offset) list — the page-compressed body the reference codec
     * round-trips. SUPER stores NO value (the addend lives in the segment code
     * data at abs_offset = page*256 + off). */
#define OMF_SUPER_MAX_SITES 64
    uint8_t  super_type;
    uint8_t  super_n;                       /* number of patch sites */
    uint16_t super_page[OMF_SUPER_MAX_SITES];
    uint8_t  super_off [OMF_SUPER_MAX_SITES];
} omf_rec_t;

/* Decode standard numeric-first ENTRY or the historical name/type/private/
 * value24 record after the segment-wide layout probe has selected it. */
size_t omf_entry_decode(const uint8_t *in, size_t len, bool standard,
                        omf_rec_t *record);
/* Writers refuse a dictionary entry whose canonical encoding alone can also
 * be a historical record stream, instead of writing unreadable metadata. */
bool omf_entry_write_supported(const omf_rec_t *record);

/*===========================================================================
 * Descriptor table.
 *
 * - body_size: bytes the encoder will emit for THIS record's body (the opcode
 *   byte EXCLUDED), given the record value. Variable-length records return
 *   their concrete size for the supplied value (cc65 seek-back discipline:
 *   the writer can pre-size, then emit).
 * - encode: serialize the record (opcode byte + body) into `out` (capacity
 *   `cap`), return bytes written (0 on failure / no encoder).
 * - decode: parse one record from `in` (length `len`, opcode already at in[0]),
 *   fill `*rec`, return total bytes consumed including the opcode (0 on
 *   failure / no decoder).
 *
 * A NULL encode/decode means that direction is intentionally absent (record is
 * read-only or write-only); such cells are EXEMPT from the symmetry assert.
 *===========================================================================*/

typedef struct omf_record_desc {
    uint8_t      opcode;
    const char  *name;
    size_t     (*body_size)(const omf_rec_t *rec);
    size_t     (*encode)(const omf_rec_t *rec, uint8_t *out, size_t cap);
    size_t     (*decode)(const uint8_t *in, size_t len, omf_rec_t *rec);
} omf_record_desc_t;

/* Single source of truth: lookup a descriptor by opcode (NULL if none / CONST
 * range / reserved). */
const omf_record_desc_t *omf_record_lookup(uint8_t opcode);

/* Single name source — omf_record_str() routes through this. */
const char *omf_record_name(uint8_t opcode);

/* Machine-checked symmetry assert: for every cell with BOTH encode and decode,
 * build a synthetic minimal record and assert decode(encode(r)) reproduces it.
 * Returns true on success; on the first mismatch returns false and (if non-NULL)
 * writes the offending opcode to *fail_opcode. */
bool omf_records_symmetry_check(uint8_t *fail_opcode);

/* F-WIDERELOC: the SINGLE wide-form predicates. A reloc/interseg "needs wide"
 * when a field overflows the compact cRELOC/cINTERSEG layout (offset/value 16-bit,
 * seg_offset 16-bit, seg_num 8-bit). Both the omf.c body_size pre-pass AND the
 * emit loop call these so the per-record form (and thus the segment byte_count)
 * can never desync. */
int omf_reloc_needs_wide(uint32_t offset, uint32_t value);
int omf_interseg_needs_wide(uint32_t offset, uint32_t seg_offset, uint32_t seg_num);

/* F-WIDERELOC STRICT guard plumb-through: the writer sets this for the duration
 * of a --wide-reloc write so the compact encoders can assert (only when ALSO
 * ROSETTA_STRICT_EMIT) that no wide reloc slipped past escalation. OFF by
 * default => the >64K-byte-correct compact truncation path is unchanged. */
void omf_records_set_wide_active(int on);

/* Count of descriptor-table entries (for coverage assertions). */
size_t omf_record_table_count(void);

/* Direct table access (ordered) — for coverage/iteration by consumers. */
const omf_record_desc_t *omf_record_table_entry(size_t i);

#ifdef __cplusplus
}
#endif

#endif /* LIB65816_OMF_RECORDS_H */
