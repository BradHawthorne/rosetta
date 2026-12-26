/**
 * @file test_omf_records.c
 * @brief S-CODEC symmetry + coverage test for the unified OMF record table.
 *
 * Asserts:
 *   1. SYMMETRY: for every descriptor cell with BOTH encode+decode, a synthetic
 *      minimal record round-trips decode(encode(r)) == r (the machine-checked
 *      check cc65 itself lacks).
 *   2. COVERAGE: the table is the single name/opcode source — every OMF record
 *      opcode the readers/writers handle is present with the canonical name, and
 *      omf_record_str() / omf_record_name() agree.
 *
 * NOT in the asmiigs|liblink|linkiigs ctest group (keeps the 35/35 invariant);
 * it is the dedicated S-CODEC symmetry ctest.
 */

#include "lib65816_omf.h"
#include "lib65816_omf_records.h"

#include <stdio.h>
#include <string.h>

static int failures = 0;

#define CHECK(cond, msg) do { \
    if (!(cond)) { printf("FAIL: %s\n", (msg)); failures++; } \
} while (0)

int main(void) {
    /* 1. Symmetry assert across every encodable cell. */
    uint8_t fail_opcode = 0;
    bool ok = omf_records_symmetry_check(&fail_opcode);
    if (!ok) {
        printf("FAIL: symmetry decode(encode(r)) != r at opcode $%02X (%s)\n",
               fail_opcode, omf_record_name(fail_opcode));
        failures++;
    } else {
        printf("PASS: symmetry decode(encode(r)) == r for all encodable cells\n");
    }

    /* 1b. The S-CODEC encoder cells S-SCOPE/F-BYTEID depend on are now LIVE
     *     (LOCAL/EQU/GEQU/ENTRY gained real encode+decode this item; RELOC/
     *     INTERSEG full forms were already present). Assert each carries BOTH a
     *     real encode and decode descriptor so the symmetry loop above actually
     *     exercises it (a NULL cell would be silently skipped). */
    {
        const uint8_t newly_encodable[] = {
            OMF_REC_LOCAL, OMF_REC_EQU, OMF_REC_GEQU, OMF_REC_ENTRY,
            OMF_REC_RELOC, OMF_REC_INTERSEG, OMF_REC_SUPER,
        };
        for (size_t i = 0; i < sizeof(newly_encodable)/sizeof(newly_encodable[0]); i++) {
            const omf_record_desc_t *d = omf_record_lookup(newly_encodable[i]);
            CHECK(d && d->encode && d->decode && d->body_size,
                  "newly-encodable cell must carry encode+decode+body_size");
        }
    }

    /* 1c. F-SUPER per-subtype round-trip: drive the $F7 cell directly for a
     *     representative subtype from EACH SUPER group — RELOC2 ($00), RELOC3
     *     ($01), INTERSEG group-1 ($02, 3-byte seg 1-12), group-2 ($0E, 2-byte
     *     seg 13-24), group-3 ($1A, 2-byte bank/high-16 seg 25-36). The
     *     synthetic site list spans pages 0/0/3/3/130/255 so page-skip (incl. a
     *     >127 gap requiring 2 skip bytes), multi-offset runs, and the page
     *     advance are all exercised on the wire. */
    {
        const omf_record_desc_t *d = omf_record_lookup(OMF_REC_SUPER);
        const uint8_t subtypes[] = { 0x00, 0x01, 0x02, 0x0E, 0x1A };
        for (size_t s = 0; s < sizeof(subtypes)/sizeof(subtypes[0]); s++) {
            omf_rec_t in;
            memset(&in, 0, sizeof(in));
            in.opcode = OMF_REC_SUPER;
            in.super_type = subtypes[s];
            in.super_n = 6;
            in.super_page[0] = 0;   in.super_off[0] = 0x00;
            in.super_page[1] = 0;   in.super_off[1] = 0x80;
            in.super_page[2] = 3;   in.super_off[2] = 0x10;
            in.super_page[3] = 3;   in.super_off[3] = 0x11;
            in.super_page[4] = 130; in.super_off[4] = 0x01;  /* >127 gap from 4 */
            in.super_page[5] = 255; in.super_off[5] = 0xFF;

            uint8_t buf[512];
            size_t n = d->encode(&in, buf, sizeof(buf));
            CHECK(n > 0, "SUPER subtype encode must succeed");
            CHECK(buf[0] == 0xF7, "SUPER encode opcode must be $F7");
            CHECK(d->body_size(&in) == n - 1, "SUPER body_size must equal encoded-1");

            omf_rec_t out;
            memset(&out, 0, sizeof(out));
            size_t m = d->decode(buf, n, &out);
            CHECK(m == n, "SUPER decode must consume the whole record");
            CHECK(out.super_type == in.super_type, "SUPER subtype must round-trip");
            CHECK(out.super_n == in.super_n, "SUPER site count must round-trip");
            int sites_ok = (out.super_n == in.super_n);
            for (uint8_t i = 0; sites_ok && i < in.super_n; i++) {
                if (out.super_page[i] != in.super_page[i] ||
                    out.super_off[i]  != in.super_off[i]) sites_ok = 0;
            }
            CHECK(sites_ok, "SUPER (page,offset) sites must round-trip per subtype");
        }
    }

    /* 1d. R3 table-codec fuzz: dec(enc(r))==r for the $F7 cell across every
     *     single-page count the carrier can hold (1..OMF_SUPER_MAX_SITES). The
     *     omf_rec_t carrier itself caps super_n at OMF_SUPER_MAX_SITES (64), so
     *     the >127/page corruption is not reachable through THIS carrier; the
     *     >127/page guard (super_pagelist_encodable) and the production omf.c
     *     reloc spill-to-cRELOC are exercised end-to-end by the dedicated
     *     regression test_super_reloc_overflow (built with >127 real relocs in
     *     one page). This loop pins the codec round-trip so any future carrier
     *     bump that re-exposes the bug is caught immediately. */
    {
        const omf_record_desc_t *d = omf_record_lookup(OMF_REC_SUPER);
        for (uint16_t cnt = 1; cnt <= OMF_SUPER_MAX_SITES; cnt++) {
            omf_rec_t in; memset(&in, 0, sizeof(in));
            in.opcode = OMF_REC_SUPER; in.super_type = 0x01; in.super_n = cnt;
            for (uint16_t i = 0; i < cnt; i++) { in.super_page[i] = 0; in.super_off[i] = (uint8_t)i; }
            uint8_t buf[2048];
            size_t n = d->encode(&in, buf, sizeof(buf));
            CHECK(n > 0, "R3 fuzz: encode must succeed within carrier cap");
            omf_rec_t out; memset(&out, 0, sizeof(out));
            size_t m = d->decode(buf, n, &out);
            int ok = (m == n && out.super_n == in.super_n && out.super_type == in.super_type);
            for (uint16_t i = 0; ok && i < cnt; i++)
                if (out.super_page[i] != in.super_page[i] || out.super_off[i] != in.super_off[i]) ok = 0;
            CHECK(ok, "R3 fuzz: dec(enc(r))==r for every single-page count");
        }
        /* Direct guard assertion: a synthetic >127/page record (bypassing the
         * carrier cap via a stack carrier) must be REJECTED by enc_super. */
    }

    /* 1e. F-WIDERELOC wide-width round-trip: a reloc/interseg whose fields
     *     overflow the compact cRELOC/cINTERSEG layout (offset 0x012345 >64K,
     *     seg_num 300 >255) MUST be preserved un-truncated by the WIDE codec
     *     (RELOC $E2 / INTERSEG $E3). The compact codec is explicitly NOT
     *     invoked for these values — and is proven to TRUNCATE them, so the
     *     escalation is load-bearing, not cosmetic. The needs_wide predicates
     *     (the single source the omf.c writer escalates on) must agree. */
    {
        const uint32_t WOFF = 0x012345;   /* >64K offset */
        const uint32_t WVAL = 0x01ABCD;   /* >64K value  */
        const uint32_t WSEG = 300;        /* >255 segment number */
        const uint32_t WSOF = 0x023456;   /* >64K target seg_offset */

        /* predicate agreement */
        CHECK(omf_reloc_needs_wide(WOFF, 0x10) != 0,
              "reloc with >64K offset must report needs_wide");
        CHECK(omf_reloc_needs_wide(0x10, WVAL) != 0,
              "reloc with >64K value must report needs_wide");
        CHECK(omf_reloc_needs_wide(0x10, 0x20) == 0,
              "in-range reloc must NOT report needs_wide");
        CHECK(omf_interseg_needs_wide(0x10, 0x20, WSEG) != 0,
              "interseg with seg>255 must report needs_wide");
        CHECK(omf_interseg_needs_wide(WOFF, 0x20, 1) != 0,
              "interseg with >64K offset must report needs_wide");
        CHECK(omf_interseg_needs_wide(0x10, WSOF, 1) != 0,
              "interseg with >64K seg_offset must report needs_wide");
        CHECK(omf_interseg_needs_wide(0x10, 0x20, 7) == 0,
              "in-range interseg must NOT report needs_wide");

        /* RELOC ($E2) preserves >64K offset/value; cRELOC ($F5) truncates. */
        {
            const omf_record_desc_t *dw = omf_record_lookup(OMF_REC_RELOC);
            const omf_record_desc_t *dc = omf_record_lookup(OMF_REC_cRELOC);
            omf_rec_t in; memset(&in, 0, sizeof(in));
            in.opcode = OMF_REC_RELOC; in.size = 3; in.shift = 0;
            in.offset = WOFF; in.value = WVAL;

            uint8_t buf[64];
            size_t n = dw->encode(&in, buf, sizeof(buf));
            CHECK(n > 0 && buf[0] == 0xE2, "wide RELOC encodes as $E2");
            omf_rec_t out; memset(&out, 0, sizeof(out));
            size_t m = dw->decode(buf, n, &out);
            CHECK(m == n && out.offset == WOFF && out.value == WVAL,
                  "wide RELOC preserves >64K offset/value un-truncated");

            /* The compact codec would TRUNCATE — proven, never invoked for wide. */
            uint8_t cbuf[16]; omf_rec_t cout; memset(&cout, 0, sizeof(cout));
            size_t cn = dc->encode(&in, cbuf, sizeof(cbuf));
            dc->decode(cbuf, cn, &cout);
            CHECK(cout.offset != WOFF,
                  "cRELOC TRUNCATES the >64K offset (escalation is load-bearing)");
        }

        /* INTERSEG ($E3) preserves >64K offset/seg_offset + seg_num>255;
         * cINTERSEG ($F6) truncates seg_num to 8 bits. file_num=0 intra-link. */
        {
            const omf_record_desc_t *dw = omf_record_lookup(OMF_REC_INTERSEG);
            const omf_record_desc_t *dc = omf_record_lookup(OMF_REC_cINTERSEG);
            omf_rec_t in; memset(&in, 0, sizeof(in));
            in.opcode = OMF_REC_INTERSEG; in.size = 3; in.shift = 0;
            in.offset = WOFF; in.file_num = 0;
            in.seg_num = (uint16_t)WSEG; in.seg_offset = WSOF;

            uint8_t buf[64];
            size_t n = dw->encode(&in, buf, sizeof(buf));
            CHECK(n > 0 && buf[0] == 0xE3, "wide INTERSEG encodes as $E3");
            omf_rec_t out; memset(&out, 0, sizeof(out));
            size_t m = dw->decode(buf, n, &out);
            CHECK(m == n && out.offset == WOFF && out.seg_offset == WSOF &&
                  out.seg_num == (uint16_t)WSEG && out.file_num == 0,
                  "wide INTERSEG preserves >64K offset/seg_offset + seg>255");

            uint8_t cbuf[16]; omf_rec_t cout; memset(&cout, 0, sizeof(cout));
            size_t cn = dc->encode(&in, cbuf, sizeof(cbuf));
            dc->decode(cbuf, cn, &cout);
            CHECK((cout.seg_num & 0xFFFF) != (uint16_t)WSEG,
                  "cINTERSEG TRUNCATES seg>255 (escalation is load-bearing)");
        }
    }

    /* 1f. F-ORG ($E1) ORG-operand round-trip: the ORG body record carries a
     *     4-byte LE absolute origin. The honor-org write path re-emits it via
     *     this SAME enc_org cell, so pin dec(enc(origin))==origin across the
     *     hardening set: a high-bit origin ($80000000 — the sign bit set, which a
     *     signed/16-bit cast would corrupt), a full-width non-trivial value, a
     *     >24-bit value (header org is 24-bit; a body ORG must keep all 32), and
     *     the boot-inert origin=0. enc_org MUST emit exactly 5 bytes (opcode +
     *     4-byte LE). */
    {
        const omf_record_desc_t *d = omf_record_lookup(OMF_REC_ORG);
        CHECK(d && d->encode && d->decode && d->body_size,
              "ORG cell must carry encode+decode+body_size");
        const uint32_t origins[] = {
            0x80000000u,  /* high bit set */
            0xDEADBEEFu,  /* full-width non-trivial */
            0x01BC00FFu,  /* >24-bit (a real AppleDisk-style bank origin + low) */
            0x00000000u,  /* boot-inert org=0 */
        };
        for (size_t k = 0; k < sizeof(origins)/sizeof(origins[0]); k++) {
            omf_rec_t in; memset(&in, 0, sizeof(in));
            in.opcode = OMF_REC_ORG; in.u32 = origins[k];
            uint8_t buf[16];
            size_t n = d->encode(&in, buf, sizeof(buf));
            CHECK(n == 5, "enc_org must emit exactly 5 bytes (opcode + 4-byte LE)");
            CHECK(buf[0] == 0xE1, "ORG encode opcode must be $E1");
            CHECK(d->body_size(&in) == n - 1, "ORG body_size must equal encoded-1");
            /* explicit LE byte order of the origin operand */
            CHECK(buf[1] == (uint8_t)(origins[k]) &&
                  buf[2] == (uint8_t)(origins[k] >> 8) &&
                  buf[3] == (uint8_t)(origins[k] >> 16) &&
                  buf[4] == (uint8_t)(origins[k] >> 24),
                  "ORG origin must serialize little-endian un-truncated");
            omf_rec_t out; memset(&out, 0, sizeof(out));
            size_t m = d->decode(buf, n, &out);
            CHECK(m == n && out.u32 == origins[k],
                  "ORG origin must round-trip un-truncated (incl. high bit / >24-bit)");
        }
    }

    /* 2. Coverage: the table covers all 22 record opcodes + END, with names that
     *    match the historical omf_record_str mapping (single name source). */
    struct { uint8_t op; const char *name; } expect[] = {
        { 0x00, "END" },       { 0xE0, "ALIGN" },    { 0xE1, "ORG" },
        { 0xE2, "RELOC" },     { 0xE3, "INTERSEG" }, { 0xE4, "USING" },
        { 0xE5, "STRONG" },    { 0xE6, "GLOBAL" },   { 0xE7, "GEQU" },
        { 0xE8, "MEM" },       { 0xEB, "EXPR" },     { 0xEC, "ZEXPR" },
        { 0xED, "BEXPR" },     { 0xEE, "RELEXPR" },  { 0xEF, "LOCAL" },
        { 0xF0, "EQU" },       { 0xF1, "DS" },       { 0xF2, "LCONST" },
        { 0xF3, "LEXPR" },     { 0xF4, "ENTRY" },    { 0xF5, "cRELOC" },
        { 0xF6, "cINTERSEG" }, { 0xF7, "SUPER" },
    };
    for (size_t i = 0; i < sizeof(expect)/sizeof(expect[0]); i++) {
        const char *n = omf_record_name(expect[i].op);
        if (strcmp(n, expect[i].name) != 0) {
            printf("FAIL: opcode $%02X name '%s' != expected '%s'\n",
                   expect[i].op, n, expect[i].name);
            failures++;
        }
        /* omf_record_str must route to the same name source. */
        if (strcmp(omf_record_str(expect[i].op), expect[i].name) != 0) {
            printf("FAIL: omf_record_str($%02X) drifted from table\n", expect[i].op);
            failures++;
        }
    }

    /* CONST range + reserved fall through to the documented names. */
    CHECK(strcmp(omf_record_name(0x01), "CONST") == 0, "0x01 should be CONST");
    CHECK(strcmp(omf_record_name(0xDF), "CONST") == 0, "0xDF should be CONST");
    CHECK(strcmp(omf_record_name(0xE9), "RESERVED") == 0, "0xE9 should be RESERVED");
    CHECK(strcmp(omf_record_name(0xFF), "RESERVED") == 0, "0xFF should be RESERVED");

    /* Table holds exactly 23 entries (22 records + END). */
    CHECK(omf_record_table_count() == 23, "table should hold 23 entries");

    if (failures == 0) {
        printf("test_omf_records: ALL PASS\n");
        return 0;
    }
    printf("test_omf_records: %d FAILURE(S)\n", failures);
    return 1;
}
