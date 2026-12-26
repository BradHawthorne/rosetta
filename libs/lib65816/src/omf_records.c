/**
 * @file omf_records.c
 * @brief Unified OMF record-descriptor table + reference codec + symmetry assert.
 *
 * S-CODEC foundation sliver. See lib65816_omf_records.h.
 *
 * The reference encode/decode here MIRROR the production wire formats VERBATIM
 * (extracted from omf.c / liblink.c) so the symmetry assert exercises the exact
 * byte layout the real readers/writers use. This module emits no production
 * bytes; it is the single opcode/name source + the decode(encode(r))==r oracle.
 */

#include "lib65816_omf_records.h"

#include <assert.h>
#include <stdlib.h>
#include <string.h>

/*===========================================================================
 * F-WIDERELOC STRICT guard plumb-through.
 *
 * The compact cRELOC/cINTERSEG encoders TRUNCATE >64K offset/value/seg_offset
 * and seg_num>255 (a byte-correct fallback on absolute-ORG'd corpus segments
 * when --wide-reloc is OFF; F-FAILLOUD deliberately left this OUT of its
 * fail-loud ladder — see test_faillout). Under --wide-reloc the omf.c writer
 * ESCALATES every wide reloc to RELOC ($E2) / INTERSEG ($E3); if a wide reloc
 * ever reached the compact encoder anyway, that would be a routing bug.
 *
 * The codec module is opts-free, so the writer marks "wide-reloc mode is active
 * for this write" via omf_records_set_wide_active(); the compact encoders then
 * assert (only while wide-active AND ROSETTA_STRICT_EMIT) that the record does
 * NOT need wide form before the truncating cast. With wide-reloc OFF the flag is
 * never set, so the >64K-byte-correct truncation path (and test_faillout) is
 * UNCHANGED in every environment. */
static int g_wide_active = 0;
void omf_records_set_wide_active(int on) { g_wide_active = on ? 1 : 0; }

static int strict_emit_env(void) {
    /* DEFAULT-ON (downstream-readiness flip), matching the dialect_flags registry.
     * Only consulted while g_wide_active (wide-reloc ON, default OFF), so this is
     * byte-/behaviour-dead on the owned corpus; a literal ROSETTA_STRICT_EMIT=0
     * still forces the old (no fail-loud) path. */
    const char *e = getenv("ROSETTA_STRICT_EMIT");
    return (e && strcmp(e, "0") == 0) ? 0 : 1;
}

/* The SINGLE predicate definitions (also consumed by omf.c via the prototypes
 * in the records header) — a wide reloc/interseg is one whose fields overflow
 * the compact 16-bit/8-bit fields. */
int omf_reloc_needs_wide(uint32_t offset, uint32_t value) {
    return (offset > 0xFFFFu) || (value > 0xFFFFu);
}
int omf_interseg_needs_wide(uint32_t offset, uint32_t seg_offset, uint32_t seg_num) {
    return (offset > 0xFFFFu) || (seg_offset > 0xFFFFu) || (seg_num > 0xFFu);
}

/*===========================================================================
 * Little-endian helpers (mirror the util.c read/write endian helpers).
 *===========================================================================*/

static uint16_t rr_u16(const uint8_t *p) {
    return (uint16_t)(p[0] | (p[1] << 8));
}
static uint32_t rr_u24(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16);
}
static uint32_t rr_u32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static void wr_u16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void wr_u24(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16);
}
static void wr_u32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
}

/*===========================================================================
 * Reference codecs per record (wire formats mirror the production switches).
 *
 * Each cell's encode/decode pair is byte-symmetric so the harness can assert
 * decode(encode(r)) == r. Records whose production form is lossy/read-only or
 * write-only (EXPR family, SUPER, MEM, ALIGN-pad, ORG-skip, USING/STRONG/GEQU
 * read-only, ENTRY find-or-add) supply only the direction that round-trips, or
 * NULL where neither side is a clean fixed-width round-trip.
 *===========================================================================*/

/* ---- cRELOC ($F5): size(1) shift(1) offset(2) value(2) = 6 body bytes ------ */
static size_t bs_creloc(const omf_rec_t *r) { (void)r; return 6; }
static size_t enc_creloc(const omf_rec_t *r, uint8_t *o, size_t cap) {
    if (cap < 7) return 0;
    /* STRICT guard: under --wide-reloc a needs_wide reloc must have been
     * escalated to RELOC ($E2); reaching the compact cast here is a routing bug. */
    if (g_wide_active && strict_emit_env())
        assert(!omf_reloc_needs_wide(r->offset, r->value) &&
               "wide reloc reached compact cRELOC under --wide-reloc");
    o[0] = OMF_REC_cRELOC; o[1] = r->size; o[2] = r->shift;
    wr_u16(o + 3, (uint16_t)r->offset);
    wr_u16(o + 5, (uint16_t)(r->value & 0xFFFF));
    return 7;
}
static size_t dec_creloc(const uint8_t *in, size_t len, omf_rec_t *r) {
    if (len < 7) return 0;
    r->opcode = OMF_REC_cRELOC;
    r->size = in[1]; r->shift = in[2];
    r->offset = rr_u16(in + 3); r->value = rr_u16(in + 5);
    return 7;
}

/* ---- RELOC ($E2): size(1) shift(1) offset(4) value(4) = 10 body bytes ------ */
static size_t bs_reloc(const omf_rec_t *r) { (void)r; return 10; }
static size_t enc_reloc(const omf_rec_t *r, uint8_t *o, size_t cap) {
    if (cap < 11) return 0;
    o[0] = OMF_REC_RELOC; o[1] = r->size; o[2] = r->shift;
    wr_u32(o + 3, r->offset); wr_u32(o + 7, r->value);
    return 11;
}
static size_t dec_reloc(const uint8_t *in, size_t len, omf_rec_t *r) {
    if (len < 11) return 0;
    r->opcode = OMF_REC_RELOC;
    r->size = in[1]; r->shift = in[2];
    r->offset = rr_u32(in + 3); r->value = rr_u32(in + 7);
    return 11;
}

/* ---- cINTERSEG ($F6): size(1) shift(1) offset(2) segnum(1) segoff(2) = 7 ---- */
static size_t bs_cinterseg(const omf_rec_t *r) { (void)r; return 7; }
static size_t enc_cinterseg(const omf_rec_t *r, uint8_t *o, size_t cap) {
    if (cap < 8) return 0;
    /* STRICT guard (mirror of enc_creloc): a needs_wide interseg under
     * --wide-reloc must have been escalated to INTERSEG ($E3). */
    if (g_wide_active && strict_emit_env())
        assert(!omf_interseg_needs_wide(r->offset, r->seg_offset, r->seg_num) &&
               "wide interseg reached compact cINTERSEG under --wide-reloc");
    o[0] = OMF_REC_cINTERSEG; o[1] = r->size; o[2] = r->shift;
    wr_u16(o + 3, (uint16_t)r->offset);
    o[5] = (uint8_t)r->seg_num;
    wr_u16(o + 6, (uint16_t)r->seg_offset);
    return 8;
}
static size_t dec_cinterseg(const uint8_t *in, size_t len, omf_rec_t *r) {
    if (len < 8) return 0;
    r->opcode = OMF_REC_cINTERSEG;
    r->size = in[1]; r->shift = in[2];
    r->offset = rr_u16(in + 3);
    r->seg_num = in[5];
    r->seg_offset = rr_u16(in + 6);
    return 8;
}

/* ---- INTERSEG ($E3): size(1) shift(1) offset(4) file(2) seg(2) target(4) ---- */
static size_t bs_interseg(const omf_rec_t *r) { (void)r; return 14; }
static size_t enc_interseg(const omf_rec_t *r, uint8_t *o, size_t cap) {
    if (cap < 15) return 0;
    o[0] = OMF_REC_INTERSEG; o[1] = r->size; o[2] = r->shift;
    wr_u32(o + 3, r->offset);
    wr_u16(o + 7, r->file_num);
    wr_u16(o + 9, r->seg_num);
    wr_u32(o + 11, r->seg_offset);
    return 15;
}
static size_t dec_interseg(const uint8_t *in, size_t len, omf_rec_t *r) {
    if (len < 15) return 0;
    r->opcode = OMF_REC_INTERSEG;
    r->size = in[1]; r->shift = in[2];
    r->offset = rr_u32(in + 3);
    r->file_num = rr_u16(in + 7);
    r->seg_num = rr_u16(in + 9);
    r->seg_offset = rr_u32(in + 11);
    return 15;
}

/* ---- GLOBAL ($E6): namelen(1) name(N) type(1) priv(1) value(3) ------------- */
static size_t bs_global(const omf_rec_t *r) { return (size_t)1 + r->name_len + 2 + 3; }
static size_t enc_global(const omf_rec_t *r, uint8_t *o, size_t cap) {
    size_t need = 1 + bs_global(r);
    if (cap < need) return 0;
    o[0] = OMF_REC_GLOBAL;
    o[1] = r->name_len;
    memcpy(o + 2, r->name, r->name_len);
    size_t p = 2 + r->name_len;
    o[p++] = r->sym_type;  /* 'N' on the production write path */
    o[p++] = r->sym_priv;  /* 0 */
    wr_u24(o + p, r->value); p += 3;
    return p;
}
static size_t dec_global(const uint8_t *in, size_t len, omf_rec_t *r) {
    if (len < 2) return 0;
    uint8_t nl = in[1];
    if ((size_t)2 + nl + 5 > len) return 0;
    r->opcode = OMF_REC_GLOBAL;
    r->name_len = nl;
    memcpy(r->name, in + 2, nl); r->name[nl] = '\0';
    size_t p = 2 + nl;
    r->sym_type = in[p++];
    r->sym_priv = in[p++];
    r->value = rr_u24(in + p); p += 3;
    return p;
}

/* ---- LOCAL ($EF): namelen(1) name(N) lenattr(2) type(1) priv(1) -----------
 * Canonical OMF v2.1 LOCAL symbol record (lablen=0 path):
 *   the symbol = 1-byte name length + name bytes,
 *   then a 2-byte length-attribute, a 1-byte type, a 1-byte private flag.
 * No value/expr follows in the canonical LOCAL form. The 2-byte length attr is
 * carried in r->seg_offset (a free 32-bit cell in omf_rec_t). DORMANT: no
 * production caller; the asm reader (rd_local) consumes the rosetta-simplified
 * form and is unchanged. */
static size_t bs_local(const omf_rec_t *r) { return (size_t)1 + r->name_len + 2 + 1 + 1; }
static size_t enc_local(const omf_rec_t *r, uint8_t *o, size_t cap) {
    size_t need = 1 + bs_local(r);
    if (cap < need) return 0;
    o[0] = OMF_REC_LOCAL;
    o[1] = r->name_len;
    memcpy(o + 2, r->name, r->name_len);
    size_t p = 2 + r->name_len;
    wr_u16(o + p, (uint16_t)(r->seg_offset & 0xFFFF)); p += 2;
    o[p++] = r->sym_type;
    o[p++] = r->sym_priv;
    return p;
}
static size_t dec_local(const uint8_t *in, size_t len, omf_rec_t *r) {
    if (len < 2) return 0;
    uint8_t nl = in[1];
    if ((size_t)2 + nl + 4 > len) return 0;
    r->opcode = OMF_REC_LOCAL;
    r->name_len = nl;
    memcpy(r->name, in + 2, nl); r->name[nl] = '\0';
    size_t p = 2 + nl;
    r->seg_offset = rr_u16(in + p); p += 2;
    r->sym_type = in[p++];
    r->sym_priv = in[p++];
    return p;
}

/* ---- EQU ($F0) / GEQU ($E7): namelen(1) name(N) lenattr(2) type(1) priv(1) expr
 * Canonical OMF v2.1 equate records (version-2 path):
 *   the symbol, then a 2-byte length attribute, a 1-byte type, a 1-byte private,
 *   then an OMF expression byte stream terminated by $00 End.
 * The synthetic encoder emits the value as a minimal constant expression
 *   $81 (constant) + 4-byte value + $00 (End)
 * which is exactly what the I-EXPR evaluator folds back to r->value. The 2-byte
 * length attr rides in r->seg_offset. DORMANT: rd_gequ reads the rosetta-
 * simplified form; no production path calls these. */
#define OMF_EXPR_OP_CONST  0x81  /* push a numlen-byte constant */
#define OMF_EXPR_OP_END    0x00  /* end of expression */
static size_t bs_equ_common(const omf_rec_t *r) {
    /* name + lenattr(2) + type(1) + priv(1) + expr( const-op(1)+value(4)+end(1) ) */
    return (size_t)1 + r->name_len + 2 + 1 + 1 + (1 + 4 + 1);
}
static size_t enc_equ_at(const omf_rec_t *r, uint8_t *o, size_t cap, uint8_t opcode) {
    size_t need = 1 + bs_equ_common(r);
    if (cap < need) return 0;
    o[0] = opcode;
    o[1] = r->name_len;
    memcpy(o + 2, r->name, r->name_len);
    size_t p = 2 + r->name_len;
    wr_u16(o + p, (uint16_t)(r->seg_offset & 0xFFFF)); p += 2;
    o[p++] = r->sym_type;
    o[p++] = r->sym_priv;
    o[p++] = OMF_EXPR_OP_CONST;
    wr_u32(o + p, r->value); p += 4;
    o[p++] = OMF_EXPR_OP_END;
    return p;
}
static size_t dec_equ_at(const uint8_t *in, size_t len, omf_rec_t *r, uint8_t opcode) {
    if (len < 2) return 0;
    uint8_t nl = in[1];
    /* name + lenattr(2)+type(1)+priv(1) + const-op(1)+value(4)+end(1) */
    if ((size_t)2 + nl + 4 + 6 > len) return 0;
    r->opcode = opcode;
    r->name_len = nl;
    memcpy(r->name, in + 2, nl); r->name[nl] = '\0';
    size_t p = 2 + nl;
    r->seg_offset = rr_u16(in + p); p += 2;
    r->sym_type = in[p++];
    r->sym_priv = in[p++];
    if (in[p++] != OMF_EXPR_OP_CONST) return 0;
    r->value = rr_u32(in + p); p += 4;
    if (in[p++] != OMF_EXPR_OP_END) return 0;
    return p;
}
static size_t enc_equ(const omf_rec_t *r, uint8_t *o, size_t cap) {
    return enc_equ_at(r, o, cap, OMF_REC_EQU);
}
static size_t dec_equ(const uint8_t *in, size_t len, omf_rec_t *r) {
    return dec_equ_at(in, len, r, OMF_REC_EQU);
}
static size_t enc_gequ(const omf_rec_t *r, uint8_t *o, size_t cap) {
    return enc_equ_at(r, o, cap, OMF_REC_GEQU);
}
static size_t dec_gequ(const uint8_t *in, size_t len, omf_rec_t *r) {
    return dec_equ_at(in, len, r, OMF_REC_GEQU);
}

/* ---- ENTRY ($F4): value(4) namelen(1) name(N) ----------------------------
 * Canonical OMF v2.1 run-time-library ENTRY record:
 *   a numlen(4)-byte entry displacement, THEN the symbol.
 * Note the number precedes the name (opposite of GLOBAL/LOCAL). The entry
 * displacement rides in r->value. ORCA DumpOBJ 2.0.1 PutOpCode reads
 * PutNumber followed by PutSymbol for OPENTRY, unlike GLOBAL/LOCAL. */
static size_t bs_entry(const omf_rec_t *r) { return (size_t)4 + 1 + r->name_len; }
static size_t enc_entry(const omf_rec_t *r, uint8_t *o, size_t cap) {
    size_t need = 1 + bs_entry(r);
    if (cap < need) return 0;
    o[0] = OMF_REC_ENTRY;
    wr_u32(o + 1, r->value);
    size_t p = 5;
    o[p++] = r->name_len;
    memcpy(o + p, r->name, r->name_len); p += r->name_len;
    return p;
}
static size_t dec_entry(const uint8_t *in, size_t len, omf_rec_t *r) {
    if (len < 6) return 0;
    uint8_t nl = in[5];
    if ((size_t)6 + nl > len) return 0;
    r->opcode = OMF_REC_ENTRY;
    r->value = rr_u32(in + 1);
    r->name_len = nl;
    memcpy(r->name, in + 6, nl); r->name[nl] = '\0';
    return (size_t)6 + nl;
}

size_t omf_entry_decode(const uint8_t *in, size_t len, bool standard,
                        omf_rec_t *r) {
    if (!in || !r || len == 0 || in[0] != OMF_REC_ENTRY) return 0;
    if (standard) return dec_entry(in, len, r);
    if (len < 2) return 0;
    size_t nl = in[1], tail = 2 + nl;
    if (tail + 5 > len) return 0;
    r->opcode = OMF_REC_ENTRY;
    r->name_len = (uint8_t)nl;
    memcpy(r->name, in + 2, nl); r->name[nl] = '\0';
    r->sym_type = in[tail]; r->sym_priv = in[tail + 1];
    r->value = rr_u24(in + tail + 2);
    return tail + 5;
}

bool omf_entry_write_supported(const omf_rec_t *r) {
    uint8_t bytes[263];
    if (!r || memchr(r->name, 0, r->name_len)) return false;
    size_t n = enc_entry(r, bytes, sizeof(bytes) - 1);
    if (!n) return false;
    bytes[n++] = OMF_REC_END;
    omf_record_layout_t layout;
    return omf_probe_record_layout(bytes, n, 4, &layout) &&
           layout.has_entry && layout.standard_entry;
}

/* ---- ALIGN ($E0): 4-byte alignment value (round-trips the operand) --------- */
static size_t bs_align(const omf_rec_t *r) { (void)r; return 4; }
static size_t enc_align(const omf_rec_t *r, uint8_t *o, size_t cap) {
    if (cap < 5) return 0;
    o[0] = OMF_REC_ALIGN; wr_u32(o + 1, r->u32); return 5;
}
static size_t dec_align(const uint8_t *in, size_t len, omf_rec_t *r) {
    if (len < 5) return 0;
    r->opcode = OMF_REC_ALIGN; r->u32 = rr_u32(in + 1); return 5;
}

/* ---- ORG ($E1): 4-byte origin --------------------------------------------- */
static size_t bs_org(const omf_rec_t *r) { (void)r; return 4; }
static size_t enc_org(const omf_rec_t *r, uint8_t *o, size_t cap) {
    if (cap < 5) return 0;
    o[0] = OMF_REC_ORG; wr_u32(o + 1, r->u32); return 5;
}
static size_t dec_org(const uint8_t *in, size_t len, omf_rec_t *r) {
    if (len < 5) return 0;
    r->opcode = OMF_REC_ORG; r->u32 = rr_u32(in + 1); return 5;
}

/* ---- DS ($F1): 4-byte zero count ------------------------------------------ */
static size_t bs_ds(const omf_rec_t *r) { (void)r; return 4; }
static size_t enc_ds(const omf_rec_t *r, uint8_t *o, size_t cap) {
    if (cap < 5) return 0;
    o[0] = OMF_REC_DS; wr_u32(o + 1, r->u32); return 5;
}
static size_t dec_ds(const uint8_t *in, size_t len, omf_rec_t *r) {
    if (len < 5) return 0;
    r->opcode = OMF_REC_DS; r->u32 = rr_u32(in + 1); return 5;
}

/* ---- MEM ($E8): 4-byte reserve count -------------------------------------- */
static size_t bs_mem(const omf_rec_t *r) { (void)r; return 4; }
static size_t enc_mem(const omf_rec_t *r, uint8_t *o, size_t cap) {
    if (cap < 5) return 0;
    o[0] = OMF_REC_MEM; wr_u32(o + 1, r->u32); return 5;
}
static size_t dec_mem(const uint8_t *in, size_t len, omf_rec_t *r) {
    if (len < 5) return 0;
    r->opcode = OMF_REC_MEM; r->u32 = rr_u32(in + 1); return 5;
}

/* ---- USING ($E4) / STRONG ($E5): namelen(1) name(N) ----------------------- */
static size_t bs_name_only(const omf_rec_t *r) { return (size_t)1 + r->name_len; }
static size_t enc_using(const omf_rec_t *r, uint8_t *o, size_t cap) {
    size_t need = 2 + r->name_len;
    if (cap < need) return 0;
    o[0] = OMF_REC_USING; o[1] = r->name_len;
    memcpy(o + 2, r->name, r->name_len);
    return need;
}
static size_t dec_using(const uint8_t *in, size_t len, omf_rec_t *r) {
    if (len < 2) return 0;
    uint8_t nl = in[1];
    if ((size_t)2 + nl > len) return 0;
    r->opcode = OMF_REC_USING; r->name_len = nl;
    memcpy(r->name, in + 2, nl); r->name[nl] = '\0';
    return (size_t)2 + nl;
}
static size_t enc_strong(const omf_rec_t *r, uint8_t *o, size_t cap) {
    size_t need = 2 + r->name_len;
    if (cap < need) return 0;
    o[0] = OMF_REC_STRONG; o[1] = r->name_len;
    memcpy(o + 2, r->name, r->name_len);
    return need;
}
static size_t dec_strong(const uint8_t *in, size_t len, omf_rec_t *r) {
    if (len < 2) return 0;
    uint8_t nl = in[1];
    if ((size_t)2 + nl > len) return 0;
    r->opcode = OMF_REC_STRONG; r->name_len = nl;
    memcpy(r->name, in + 2, nl); r->name[nl] = '\0';
    return (size_t)2 + nl;
}

/* ---- SUPER ($F7): super_len(4) super_type(1) page-data --------------------
 * Wire form (Apple Do_SUPER / ExpressLoad.a + rd_super/ll_super):
 * [opcode $F7][super_len(4 LE) = byte count of {subtype + page-data}]
 * [super_type(1)][page-data...]. super_len COUNTS the subtype byte. PAGE-DATA
 * (page counter starts 0): bit7 SET = skip (byte & $7F) pages; bit7 CLEAR =
 * count N means (N+1) 1-byte intra-page offsets (N=0 => one site; max N=127
 * => 128 sites), then page += 1. abs_offset = page*256 + off.
 * SUPER stores NO value (the addend is read from the segment code data).
 *
 * The reference codec round-trips the (super_type + sorted (page,offset) list)
 * carrier in omf_rec_t. The encoder emits the canonical page-compressed body
 * (the EXACT shape the production omf_super_emit_pagelist helper produces); the
 * decoder walks it back to the site list. DORMANT: no production caller routes
 * SUPER through the table encode — this cell exists only to (a) make $F7 a
 * symmetric round-trip in test_omf_records #31 and (b) document the wire form
 * in ONE place. (LOCAL/EQU/GEQU/ENTRY precedent: byte-identical, no caller.) */
/* R3: the SUPER page-list format encodes at most ONE count group (<=128 sites)
 * per 256-byte page — the reader does page++ after every count group, so a
 * second group for the same page would be decoded one page too high (the loader
 * then patches addr+256, silently).  A page that carries >128 sites therefore
 * cannot be losslessly encoded as SUPER.  Both bs_super (size pre-pass) and
 * enc_super (emit) consult this so a >128/page record is rejected (enc returns
 * 0) rather than silently corrupted; the production omf.c RELOC path spills such
 * sites to cRELOC instead.  Sites are assumed sorted ascending by (page,off). */
static bool super_pagelist_encodable(const omf_rec_t *r) {
    size_t idx = 0;
    while (idx < r->super_n) {
        uint16_t page = r->super_page[idx];
        size_t same = 1;
        while (idx + same < r->super_n && r->super_page[idx + same] == page) same++;
        if (same > 128) return false;   /* >128 sites on one page: not encodable */
        idx += same;
    }
    return true;
}

static size_t bs_super(const omf_rec_t *r) {
    /* subtype(1) + canonical page-data. Compute the page-data length the same
     * way the encoder lays it out: group consecutive sites by page, page-skips
     * for gaps. Sites are assumed sorted ascending by (page,off). */
    size_t body = 1;  /* the subtype byte */
    uint32_t current_page = 0;
    for (size_t idx = 0; idx < r->super_n; ) {
        uint16_t page = r->super_page[idx];
        while (current_page < page) {            /* page-skip bytes (skip<=127) */
            uint32_t skip = (uint32_t)page - current_page;
            if (skip > 127) skip = 127;
            body += 1;
            current_page += skip;
        }
        size_t count = 1;
        while (idx + count < r->super_n &&
               r->super_page[idx + count] == page && count < 128) {
            count++;
        }
        body += 1 + count;                        /* count byte + offset bytes (wire count=N-1) */
        idx += count;
        current_page = (uint32_t)page + 1;
    }
    return 4 + body;  /* super_len(4) + {subtype + page-data} */
}
static size_t enc_super(const omf_rec_t *r, uint8_t *o, size_t cap) {
    /* R3: refuse to emit a record that cannot round-trip (>127 sites/page),
     * instead of silently writing a second same-page group the decoder
     * mis-attributes to the next page. */
    if (!super_pagelist_encodable(r)) return 0;
    size_t need = 1 + bs_super(r);  /* opcode + super_len(4) + body */
    if (cap < need) return 0;
    o[0] = OMF_REC_SUPER;
    /* body starts at o[5] (after opcode + 4-byte super_len). */
    size_t p = 5;
    o[p++] = r->super_type;
    uint32_t current_page = 0;
    for (size_t idx = 0; idx < r->super_n; ) {
        uint16_t page = r->super_page[idx];
        while (current_page < page) {
            uint32_t skip = (uint32_t)page - current_page;
            if (skip > 127) skip = 127;
            o[p++] = 0x80 | (uint8_t)skip;
            current_page += skip;
        }
        size_t count = 1;
        while (idx + count < r->super_n &&
               r->super_page[idx + count] == page && count < 128) {
            count++;
        }
        o[p++] = (uint8_t)(count - 1);            /* Apple: N sites => count byte N-1 */
        for (size_t j = 0; j < count; j++) o[p++] = r->super_off[idx + j];
        idx += count;
        current_page = (uint32_t)page + 1;
    }
    /* super_len = body bytes after the 4-byte length field = {subtype+pagedata}. */
    uint32_t super_len = (uint32_t)(p - 5);
    wr_u32(o + 1, super_len);
    return p;
}
static size_t dec_super(const uint8_t *in, size_t len, omf_rec_t *r) {
    if (len < 6) return 0;                 /* opcode + len(4) + subtype(1) */
    uint32_t super_len = rr_u32(in + 1);
    if (super_len < 1 || (size_t)5 + super_len > len) return 0;
    size_t p = 5;
    r->opcode = OMF_REC_SUPER;
    r->super_type = in[p++];
    r->super_n = 0;
    size_t super_end = 5 + super_len;
    uint32_t page = 0;
    while (p < super_end) {
        uint8_t b = in[p++];
        if (b & 0x80) {
            page += (b & 0x7F);
        } else {
            /* Apple: count byte N means N+1 offsets. */
            for (uint16_t i = 0; i <= (uint16_t)b && p < super_end; i++) {
                uint8_t off = in[p++];
                if (r->super_n < OMF_SUPER_MAX_SITES) {
                    r->super_page[r->super_n] = (uint16_t)page;
                    r->super_off [r->super_n] = off;
                    r->super_n++;
                }
            }
            page++;
        }
    }
    return super_end;
}

/*===========================================================================
 * The single descriptor table (all 22 opcodes + END).
 *
 * Cells with NULL encode AND/OR decode are exempt from the symmetry assert.
 * The records that have NO clean fixed-width round-trip in the current code
 * (EXPR/ZEXPR/BEXPR/RELEXPR/LEXPR — lossy placeholder/extern-ref dual form;
 * SUPER — page-compressed; GEQU/EQU/ENTRY/LOCAL — read-only or find-or-add
 * skip on read with no matching encoder yet; CONST/LCONST — data-run records)
 * carry name + (where meaningful) body_size only. NO new encoders are added.
 *===========================================================================*/

static const omf_record_desc_t g_table[] = {
    { OMF_REC_END,       "END",       NULL,          NULL,          NULL          },
    { OMF_REC_ALIGN,     "ALIGN",     bs_align,      enc_align,     dec_align     },
    { OMF_REC_ORG,       "ORG",       bs_org,        enc_org,       dec_org       },
    { OMF_REC_RELOC,     "RELOC",     bs_reloc,      enc_reloc,     dec_reloc     },
    { OMF_REC_INTERSEG,  "INTERSEG",  bs_interseg,   enc_interseg,  dec_interseg  },
    { OMF_REC_USING,     "USING",     bs_name_only,  enc_using,     dec_using     },
    { OMF_REC_STRONG,    "STRONG",    bs_name_only,  enc_strong,    dec_strong    },
    { OMF_REC_GLOBAL,    "GLOBAL",    bs_global,     enc_global,    dec_global    },
    { OMF_REC_GEQU,      "GEQU",      bs_equ_common, enc_gequ,      dec_gequ      },
    { OMF_REC_MEM,       "MEM",       bs_mem,        enc_mem,       dec_mem       },
    { OMF_REC_EXPR,      "EXPR",      NULL,          NULL,          NULL          },
    { OMF_REC_ZEXPR,     "ZEXPR",     NULL,          NULL,          NULL          },
    { OMF_REC_BEXPR,     "BEXPR",     NULL,          NULL,          NULL          },
    { OMF_REC_RELEXPR,   "RELEXPR",   NULL,          NULL,          NULL          },
    { OMF_REC_LOCAL,     "LOCAL",     bs_local,      enc_local,     dec_local     },
    { OMF_REC_EQU,       "EQU",       bs_equ_common, enc_equ,       dec_equ       },
    { OMF_REC_DS,        "DS",        bs_ds,         enc_ds,        dec_ds        },
    { OMF_REC_LCONST,    "LCONST",    NULL,          NULL,          NULL          },
    { OMF_REC_LEXPR,     "LEXPR",     NULL,          NULL,          NULL          },
    { OMF_REC_ENTRY,     "ENTRY",     bs_entry,      enc_entry,     dec_entry     },
    { OMF_REC_cRELOC,    "cRELOC",    bs_creloc,     enc_creloc,    dec_creloc    },
    { OMF_REC_cINTERSEG, "cINTERSEG", bs_cinterseg,  enc_cinterseg, dec_cinterseg },
    { OMF_REC_SUPER,     "SUPER",     bs_super,      enc_super,     dec_super     },
};

#define OMF_TABLE_N (sizeof(g_table) / sizeof(g_table[0]))

const omf_record_desc_t *omf_record_lookup(uint8_t opcode) {
    for (size_t i = 0; i < OMF_TABLE_N; i++) {
        if (g_table[i].opcode == opcode) return &g_table[i];
    }
    return NULL;
}

size_t omf_record_table_count(void) { return OMF_TABLE_N; }

const omf_record_desc_t *omf_record_table_entry(size_t i) {
    return (i < OMF_TABLE_N) ? &g_table[i] : NULL;
}

const char *omf_record_name(uint8_t opcode) {
    if (opcode == 0x00) return "END";
    if (opcode <= 0xDF) return "CONST";
    const omf_record_desc_t *d = omf_record_lookup(opcode);
    if (d) return d->name;
    return "RESERVED";
}

/*===========================================================================
 * Symmetry harness: synthesize a minimal record per encodable cell, assert
 * decode(encode(r)) reproduces every field the codec round-trips.
 *===========================================================================*/

static void synth_record(uint8_t opcode, omf_rec_t *r) {
    memset(r, 0, sizeof(*r));
    r->opcode = opcode;
    /* generic operand + reloc/interseg/symbol fields with distinct nonzero
     * values so a mis-wired field is caught. Values chosen to fit each
     * record's field widths (e.g. cRELOC offset/value are 16-bit). */
    r->u32        = 0x00ABCDEF;   /* fits 24-bit; 4-byte operands keep all bits below */
    r->size       = 3;
    r->shift      = 0xF0;         /* (uint8_t)(-16) — a real OMF signed shift */
    r->offset     = 0x1234;       /* 16-bit-safe for cRELOC/cINTERSEG */
    r->value      = 0x5678;       /* 16-bit-safe for cRELOC */
    r->seg_num    = 0x0007;
    r->seg_offset = 0x9ABC;
    r->file_num   = 0x0001;
    r->sym_type   = 'N';
    r->sym_priv   = 0;
    strcpy(r->name, "SYMBOL");
    r->name_len   = (uint8_t)strlen(r->name);

    /* Widen operands for records whose fields are 32-bit, so the full width is
     * exercised. cRELOC/cINTERSEG keep the 16-bit-safe values above. */
    if (opcode == OMF_REC_RELOC || opcode == OMF_REC_INTERSEG) {
        r->offset     = 0x00112233;
        r->value      = 0x44556677;
        r->seg_offset = 0x8899AABB;
    }
    if (opcode == OMF_REC_ALIGN || opcode == OMF_REC_ORG ||
        opcode == OMF_REC_DS    || opcode == OMF_REC_MEM) {
        r->u32 = 0x12345678;
    }

    /* Symbol-record extensions (LOCAL/EQU/GEQU/ENTRY): the 2-byte length
     * attribute rides in seg_offset (keep it 16-bit-safe); EQU/GEQU/ENTRY carry
     * a 32-bit value (entry disp / constant-expr fold). */
    if (opcode == OMF_REC_LOCAL || opcode == OMF_REC_EQU ||
        opcode == OMF_REC_GEQU) {
        r->seg_offset = 0xBEEF;       /* 16-bit length attribute */
    }
    if (opcode == OMF_REC_EQU || opcode == OMF_REC_GEQU ||
        opcode == OMF_REC_ENTRY) {
        r->value = 0x44556677;        /* full 32-bit value/disp */
    }

    /* SUPER ($F7): a representative INTERSEG ($02 = group-1 seg 1) carrier with
     * sites spread across pages 0/0/2/5 to exercise page-skip + multi-offset
     * runs + the page advance. (Per-subtype coverage of RELOC2/RELOC3/$0E/$1A is
     * driven directly in test_omf_records.c via synth_super_subtype.) */
    if (opcode == OMF_REC_SUPER) {
        r->super_type = 0x02;
        r->super_n = 4;
        r->super_page[0] = 0; r->super_off[0] = 0x10;
        r->super_page[1] = 0; r->super_off[1] = 0x40;
        r->super_page[2] = 2; r->super_off[2] = 0x00;
        r->super_page[3] = 5; r->super_off[3] = 0xFE;
    }
}

static bool rec_eq(uint8_t opcode, const omf_rec_t *a, const omf_rec_t *b) {
    if (a->opcode != b->opcode) return false;
    switch (opcode) {
        case OMF_REC_ALIGN: case OMF_REC_ORG:
        case OMF_REC_DS:    case OMF_REC_MEM:
            return a->u32 == b->u32;
        case OMF_REC_cRELOC:
            return a->size == b->size && a->shift == b->shift &&
                   (a->offset & 0xFFFF) == (b->offset & 0xFFFF) &&
                   (a->value & 0xFFFF) == (b->value & 0xFFFF);
        case OMF_REC_RELOC:
            return a->size == b->size && a->shift == b->shift &&
                   a->offset == b->offset && a->value == b->value;
        case OMF_REC_cINTERSEG:
            return a->size == b->size && a->shift == b->shift &&
                   (a->offset & 0xFFFF) == (b->offset & 0xFFFF) &&
                   (a->seg_num & 0xFF) == (b->seg_num & 0xFF) &&
                   (a->seg_offset & 0xFFFF) == (b->seg_offset & 0xFFFF);
        case OMF_REC_INTERSEG:
            return a->size == b->size && a->shift == b->shift &&
                   a->offset == b->offset && a->file_num == b->file_num &&
                   a->seg_num == b->seg_num && a->seg_offset == b->seg_offset;
        case OMF_REC_GLOBAL:
            return a->name_len == b->name_len &&
                   memcmp(a->name, b->name, a->name_len) == 0 &&
                   a->sym_type == b->sym_type && a->sym_priv == b->sym_priv &&
                   (a->value & 0xFFFFFF) == (b->value & 0xFFFFFF);
        case OMF_REC_USING: case OMF_REC_STRONG:
            return a->name_len == b->name_len &&
                   memcmp(a->name, b->name, a->name_len) == 0;
        case OMF_REC_LOCAL:
            return a->name_len == b->name_len &&
                   memcmp(a->name, b->name, a->name_len) == 0 &&
                   (a->seg_offset & 0xFFFF) == (b->seg_offset & 0xFFFF) &&
                   a->sym_type == b->sym_type && a->sym_priv == b->sym_priv;
        case OMF_REC_EQU: case OMF_REC_GEQU:
            return a->name_len == b->name_len &&
                   memcmp(a->name, b->name, a->name_len) == 0 &&
                   (a->seg_offset & 0xFFFF) == (b->seg_offset & 0xFFFF) &&
                   a->sym_type == b->sym_type && a->sym_priv == b->sym_priv &&
                   a->value == b->value;
        case OMF_REC_ENTRY:
            return a->name_len == b->name_len &&
                   memcmp(a->name, b->name, a->name_len) == 0 &&
                   a->value == b->value;
        case OMF_REC_SUPER: {
            if (a->super_type != b->super_type) return false;
            if (a->super_n != b->super_n) return false;
            for (uint8_t i = 0; i < a->super_n; i++) {
                if (a->super_page[i] != b->super_page[i]) return false;
                if (a->super_off [i] != b->super_off [i]) return false;
            }
            return true;
        }
        default:
            return false;
    }
}

bool omf_records_symmetry_check(uint8_t *fail_opcode) {
    uint8_t buf[512];
    for (size_t i = 0; i < OMF_TABLE_N; i++) {
        const omf_record_desc_t *d = &g_table[i];
        if (!d->encode || !d->decode) continue;  /* exempt: read-only/write-only */

        omf_rec_t in;
        synth_record(d->opcode, &in);

        size_t n = d->encode(&in, buf, sizeof(buf));
        if (n == 0) { if (fail_opcode) *fail_opcode = d->opcode; return false; }

        /* body_size must agree with the encoded size minus the opcode byte. */
        if (d->body_size && d->body_size(&in) != n - 1) {
            if (fail_opcode) *fail_opcode = d->opcode;
            return false;
        }

        omf_rec_t out;
        memset(&out, 0, sizeof(out));
        size_t m = d->decode(buf, n, &out);
        if (m != n) { if (fail_opcode) *fail_opcode = d->opcode; return false; }

        if (!rec_eq(d->opcode, &in, &out)) {
            if (fail_opcode) *fail_opcode = d->opcode;
            return false;
        }
    }
    return true;
}
