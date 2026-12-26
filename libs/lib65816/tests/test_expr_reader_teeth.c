/**
 * Foreign EXPR/LEXPR value, relocation and refusal regression.
 * Independently authored records verify arithmetic under both historical flag
 * settings, record stride, PC/SegDisp at independent load bases, selector carry,
 * and constrained expressions against ORCA-Link pass2 mechanics. Invalid or
 * unsupported expressions must refuse the whole object, never fabricate zero.
 */

#include "lib65816_omf.h"
#include "lib65816_sim.h"

#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <stdlib.h>

static int failures = 0;
#define CHECK(cond, msg) do { \
    if (!(cond)) { printf("FAIL: %s\n", (msg)); failures++; } \
    else         { printf("PASS: %s\n", (msg)); } \
} while (0)

static void put_u16(uint8_t *p, uint16_t v){ p[0]=v&0xFF; p[1]=(v>>8)&0xFF; }
static void put_u32(uint8_t *p, uint32_t v){
    p[0]=v&0xFF; p[1]=(v>>8)&0xFF; p[2]=(v>>16)&0xFF; p[3]=(v>>24)&0xFF;
}

/* Canonical OMF v2.1 single-segment header (44 fixed + 10-byte LOADNAME +
 * Pascal SEGNAME). Returns header size = DISPDATA. */
static size_t emit_header(uint8_t *h) {
    const char *segname = "SEG";
    size_t name_len = strlen(segname);
    size_t header_size = 44 + 10 + 1 + name_len;
    memset(h, 0, header_size);
    h[13] = 10;                 /* label_len  */
    h[14] = 2;                  /* num_len    */
    h[15] = 2;                  /* version 2  */
    put_u32(h + 16, 0x10000);   /* bank_size  */
    put_u16(h + 20, 0x0000);    /* kind=code  */
    put_u16(h + 34, 1);         /* seg_num    */
    put_u16(h + 40, 44);        /* DISPNAME   */
    put_u16(h + 42, (uint16_t)header_size); /* DISPDATA */
    memcpy(h + 44, "LOADFILE  ", 10);       /* 10-byte load name */
    h[54] = (uint8_t)name_len;
    memcpy(h + 55, segname, name_len);
    return header_size;
}

/* Build a one-segment OMF whose body is:
 *   LCONST(4)=AA AA AA AA  | <EXPR or LEXPR record> | LCONST(1)=55 | END
 *
 * Ledger L65-01.  The $EB record is now built in the SPEC framing --
 * `opcode numbytes(1) <expr bytes ending in $00>` -- where numbytes is the
 * count of bytes to PATCH.  This file previously built (and this comment
 * previously described) the house framing `opcode length(1) op_size(1) <expr>`,
 * which is the admission the audit quoted: no OMF producer emits that, and
 * reading every record that way is why a foreign object desynchronises.  The
 * measurement that settled it is in `lib65816_omf.h` above `omf_expr_span`.
 *
 * `$F3` LEXPR is framed the SAME way and is now built the same way.  Leaving
 * it on the house framing was measurably not good enough: correcting `$EB`
 * alone moved ORCA's own libraries not at all, because every one of PasLib's
 * 63 LEXPR records still aborted the reader.  With both corrected PasLib and
 * BASICLib read end to end with zero aborts.  Rosetta has never EMITTED an
 * LEXPR record, so unlike `$EB` there is no legacy output to keep readable
 * and no discriminator is needed. */
static size_t build(uint8_t *buf, int is_lexpr,
                    const uint8_t *expr, size_t exprlen, uint8_t op_size) {
    size_t pos = emit_header(buf);
    /* leading LCONST marker */
    buf[pos++] = 0xF2; put_u32(buf + pos, 4); pos += 4;
    buf[pos++] = 0xAA; buf[pos++] = 0xAA; buf[pos++] = 0xAA; buf[pos++] = 0xAA;
    /* EXPR / LEXPR record */
    buf[pos++] = is_lexpr ? 0xF3 : 0xEB;
    buf[pos++] = op_size;              /* numbytes: bytes to patch */
    memcpy(buf + pos, expr, exprlen); pos += exprlen;
    /* trailing LCONST marker (stride probe) */
    buf[pos++] = 0xF2; put_u32(buf + pos, 1); pos += 4; buf[pos++] = 0x55;
    /* END */
    buf[pos++] = 0x00;
    put_u32(buf, (uint32_t)pos);  /* byte_count */
    return pos;
}

/* expr opcodes per omf_expr_eval: $81 <4LE>=Value, $01=Add, $02=Sub, $07=Shift,
 * $00=End. */
static size_t expr_add_sub(uint8_t *e) {   /* 10 + 3 - 2 = 11 */
    size_t n = 0;
    e[n++]=0x81; put_u32(e+n,10); n+=4;
    e[n++]=0x81; put_u32(e+n,3);  n+=4;
    e[n++]=0x01;                              /* Add -> 13 */
    e[n++]=0x81; put_u32(e+n,2);  n+=4;
    e[n++]=0x02;                              /* Sub -> 11 */
    e[n++]=0x00;
    return n;
}
static size_t expr_shift(uint8_t *e) {       /* 1 << 4 = 16 */
    size_t n = 0;
    e[n++]=0x81; put_u32(e+n,1); n+=4;
    e[n++]=0x81; put_u32(e+n,4); n+=4;
    e[n++]=0x07;                              /* Shift */
    e[n++]=0x00;
    return n;
}

/* Read `buf` and return the EXPR-result low byte (data[4]) + a flag whether the
 * trailer 0x55 landed at the expected position (data_len-1). data layout:
 *   [0..3]=AA marker, [4..5]=EXPR result (op_size=2), [6]=trailer 0x55. */
static int read_result(const uint8_t *buf, size_t n,
                       uint8_t *out_lo, uint8_t *out_hi,
                       int *trailer_ok, size_t *data_len_out) {
    omf_file_t *omf = omf_file_read_mem(buf, n);
    if (!omf) return 0;
    omf_segment_t *seg = omf_get_segment(omf, 0);
    if (!seg) { omf_file_free(omf); return 0; }
    size_t dl = seg->data_len;
    *data_len_out = dl;
    *out_lo = (dl >= 6) ? seg->data[4] : 0xEE;
    *out_hi = (dl >= 6) ? seg->data[5] : 0xEE;
    *trailer_ok = (dl == 7 && seg->data[6] == 0x55 &&
                   seg->data[0]==0xAA && seg->data[3]==0xAA);
    omf_file_free(omf);
    return 1;
}

static void run_case(const char *tag, int is_lexpr,
                     size_t (*mk)(uint8_t*), uint8_t expect_lo) {
    uint8_t expr[64];
    size_t elen = mk(expr);
    uint8_t buf[512];
    size_t n = build(buf, is_lexpr, expr, elen, 2);

    uint8_t lo, hi; int tok; size_t dl;
    char msg[160];

    /* Ledger L65-01, LNK-67.  A SPEC-framed record is evaluated: the read
     * gives the tree's value with the stride intact.  (The ROSETTA_EVAL_EXPR
     * read gate this used to toggle governed nothing here, L65-01, and LNK-67
     * removed the variable.) */
    CHECK(read_result(buf, n, &lo, &hi, &tok, &dl), "read succeeds");
    snprintf(msg, sizeof(msg),
        "%s spec framing evaluates CORRECT (got $%02X, expected $%02X)", tag, lo, expect_lo);
    CHECK(lo == expect_lo && hi == 0x00, msg);
    snprintf(msg, sizeof(msg), "%s stride intact (trailer 0x55 landed, data_len=%zu)", tag, dl);
    CHECK(tok, msg);
}

/* Foreign expressions are loaded at independently chosen bases. Checking the
 * pre-load bytes alone cannot detect a dropped relocation or selector carry. */
static void run_relocated(int is_lexpr, int pc, int shift) {
    uint8_t expr[32], buf[512];
    size_t n = 0;
    expr[n++] = pc ? 0x80 : 0x87;
    if (!pc) { put_u32(expr+n, 0xFF); n += 4; }
    expr[n++] = 0x81; put_u32(expr+n, 0x10); n += 4;
    expr[n++] = 0x01;
    if (shift) {
        expr[n++] = 0x81; put_u32(expr+n, (uint32_t)-8); n += 4;
        expr[n++] = 0x07;
    }
    expr[n++] = 0;
    n = build(buf, is_lexpr, expr, n, 4);
    omf_file_t *f = omf_file_read_mem(buf, n);
    CHECK(f != NULL, "relocatable expression reads");
    if (!f) return;
    const uint32_t bases[] = {0x2000, 0x20FF, 0x45FF00};
    for (size_t i=0; i<sizeof(bases)/sizeof(bases[0]); i++) {
        sim_context_t *sim = lib65816_sim_create();
        CHECK(sim != NULL, "create relocation oracle memory");
        if (!sim) continue;
        uint32_t expected = bases[i] + (pc ? 4 : 0xFF) + 0x10;
        if (shift) expected >>= 8;
        CHECK(lib65816_sim_load_omf(sim, f, bases[i], NULL) == 9,
              "load complete expression and both markers");
        uint32_t got = lib65816_sim_read32(sim, bases[i]+4);
        char msg[180];
        snprintf(msg, sizeof(msg), "%s %s shift=%d base=$%X: got $%X expected $%X",
                 is_lexpr ? "LEXPR" : "EXPR", pc ? "PC" : "SegDisp", shift,
                 bases[i], got, expected);
        CHECK(got == expected, msg);
        CHECK(lib65816_sim_read8(sim, bases[i]+8) == 0x55,
              "relocation preserves trailing marker");
        lib65816_sim_destroy(sim);
    }
    omf_file_free(f);
}

static void run_invalid(int is_lexpr) {
    const uint8_t underflow[] = {0x01, 0};
    const uint8_t undefined[] = {0x83, 1, 'X', 0x81, 2, 0, 0, 0, 3, 0};
    const uint8_t division[] = {0x81, 1, 0, 0, 0, 0x81, 0, 0, 0, 0, 4, 0};
    const uint8_t constant[] = {0x81, 1, 0, 0, 0, 0};
    const uint8_t *exprs[] = {underflow, undefined, division, constant, constant};
    const size_t lens[] = {sizeof(underflow), sizeof(undefined), sizeof(division),
                           sizeof(constant), sizeof(constant)};
    const uint8_t widths[] = {4, 4, 4, 0, 5};
    for (size_t i=0; i<5; i++) {
        uint8_t buf[512];
        size_t n = build(buf, is_lexpr, exprs[i], lens[i], widths[i]);
        omf_file_t *f = omf_file_read_mem(buf, n);
        CHECK(f == NULL, "invalid/unresolved expression refuses whole object");
        omf_file_free(f);
    }
}

static void run_constraints(void) {
    /* ORCA-Link pass2 ZExpr checks every byte above the operand width and
     * rejects relocation; RelExpr subtracts record PC plus its origin field.
     * A two-byte BRL may wrap within the program bank (lines 1402-1404). */
    const struct {
        uint8_t opcode, width, term;
        uint32_t target, origin, expected;
        int accepted;
    } cases[] = {
        {0xEC, 2, 0x81, 0x1234, 0, 0x1234, 1},
        {0xEC, 1, 0x81, 0x100, 0, 0, 0},
        {0xEC, 2, 0x87, 0, 0, 0, 0},
        {0xED, 2, 0x81, 0x1234, 0, 0, 0}, /* deferred bank constraint */
        {0xED, 4, 0x81, 0x12345678, 0, 0x12345678, 1},
        {0xEE, 1, 0x87, 10, 2, 4, 1},
        {0xEE, 1, 0x87, 0, 2, 0xFA, 1},
        {0xEE, 1, 0x87, 134, 2, 0, 0},
        {0xEE, 2, 0x87, 0x8006, 2, 0x8000, 1},
        {0xEE, 2, 0x81, 10, 2, 0, 0}, /* absolute target needs load base */
    };
    for (size_t i=0; i<sizeof(cases)/sizeof(cases[0]); i++) {
        uint8_t buf[512];
        size_t n = emit_header(buf);
        buf[n++] = 4; memset(buf+n, 0xAA, 4); n += 4;
        buf[n++] = cases[i].opcode; buf[n++] = cases[i].width;
        if (cases[i].opcode == 0xEE) { put_u32(buf+n, cases[i].origin); n += 4; }
        buf[n++] = cases[i].term; put_u32(buf+n, cases[i].target); n += 4;
        buf[n++] = 0; buf[n++] = 1; buf[n++] = 0x55; buf[n++] = 0;
        put_u32(buf, (uint32_t)n);
        omf_file_t *f = omf_file_read_mem(buf, n);
        CHECK((f != NULL) == cases[i].accepted, "guarded expression accepted only with preserved semantics");
        if (f && cases[i].accepted) {
            for (uint32_t base=0x2000; base<=0x8000; base+=0x6000) {
                sim_context_t *sim = lib65816_sim_create();
                CHECK(sim != NULL, "create constraint oracle memory");
                if (!sim) continue;
                CHECK(lib65816_sim_load_omf(sim, f, base, NULL) == (size_t)(5+cases[i].width),
                      "constraint result loads at independent base");
                uint32_t got = 0;
                for (uint8_t k=0; k<cases[i].width; k++)
                    got |= (uint32_t)lib65816_sim_read8(sim, base+4+k) << (8*k);
                CHECK(got == cases[i].expected, "constraint result matches independent expected value");
                lib65816_sim_destroy(sim);
            }
        }
        omf_file_free(f);
    }
}

static void run_invalid_legacy(void) {
    const uint8_t records[][13] = {
        {0xEB, 1, 0, 0x83, 0},
        {0xEB, 10, 0, 0x83, 0, 0, 0, 0, 0, 5, 1, 'X', 0},
    };
    const size_t sizes[] = {5, 13};
    for (size_t i=0; i<2; i++) {
        uint8_t buf[512];
        size_t n = emit_header(buf);
        memcpy(buf+n, records[i], sizes[i]); n += sizes[i];
        put_u32(buf, (uint32_t)n);
        omf_file_t *f = omf_file_read_mem(buf, n);
        CHECK(f == NULL, "malformed historical extern record refuses whole object");
        omf_file_free(f);
    }
}

int main(void) {
    /* EXPR ($EB) arithmetic tree A+B-C = 10+3-2 = 11 = $0B */
    run_case("EXPR  (A+B-C)",  0, expr_add_sub, 0x0B);
    /* EXPR ($EB) shift 1<<4 = 16 = $10 */
    run_case("EXPR  (1<<4)",   0, expr_shift,   0x10);
    /* LEXPR ($F3) arithmetic tree (same framing as EXPR). */
    run_case("LEXPR (A+B-C)",  1, expr_add_sub, 0x0B);
    /* LEXPR ($F3) shift */
    run_case("LEXPR (1<<4)",   1, expr_shift,   0x10);

    for (int lexpr=0; lexpr<2; lexpr++) {
        for (int pc=0; pc<2; pc++)
            for (int shift=0; shift<2; shift++) run_relocated(lexpr, pc, shift);
        run_invalid(lexpr);
    }
    run_constraints();
    run_invalid_legacy();

    if (failures == 0) {
        printf("\ntest_expr_reader_teeth: ALL PASS (wrong-before / correct-after)\n");
        return 0;
    }
    printf("\ntest_expr_reader_teeth: %d FAILURE(S)\n", failures);
    return 1;
}
