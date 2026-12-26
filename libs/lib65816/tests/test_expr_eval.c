/**
 * @file test_expr_eval.c
 * @brief I-EXPR: unit test for the general OMF expression stack machine
 *        (omf_expr_eval) ported from ORCA-Link's Evaluate (exp.asm).
 *
 * Covers:
 *   1. Every operator opcode ($01-$15) + the push ops ($80/$81/$82/$83/$87)
 *      with values asserted against hand computation.
 *   2. Reloc propagation: Add(rel+rel->ERROR, one-rel->rel),
 *      Sub(unshifted rel-rel->const, rel-const->rel), and NoRelocate ops fail-loud on a
 *      relocatable operand.
 *   3. The 3 link-time semantic checks (ZEXPR zero-page, BEXPR bank-match,
 *      RELEXPR PC-relative range) replicated here against hand-computed cells.
 *   4. Fail-loud error cases: truncation, stack overflow, underflow, invalid
 *      opcode, undefined symbol, and a non-singleton final stack.
 *
 * Registered OUTSIDE the asmiigs|liblink|linkiigs ctest group (lib65816 target,
 * like test_omf_records #31), so the 35/35 golden invariant is untouched.
 */

#include "lib65816_omf.h"

#include <stdio.h>
#include <string.h>
#include <stdint.h>

static int failures = 0;

#define CHECK(cond, msg) do { \
    if (!(cond)) { printf("FAIL: %s\n", (msg)); failures++; } \
    else         { printf("PASS: %s\n", (msg)); } \
} while (0)

/*--- a tiny expression-stream builder ------------------------------------*/
typedef struct { uint8_t buf[256]; size_t len; } estream_t;
static void e_init(estream_t *e) { e->len = 0; }
static void e_op(estream_t *e, uint8_t op) { e->buf[e->len++] = op; }
static void e_val(estream_t *e, uint32_t v) {        /* $81 + 4-byte const */
    e->buf[e->len++] = 0x81;
    e->buf[e->len++] = (uint8_t)(v & 0xFF);
    e->buf[e->len++] = (uint8_t)((v >> 8) & 0xFF);
    e->buf[e->len++] = (uint8_t)((v >> 16) & 0xFF);
    e->buf[e->len++] = (uint8_t)((v >> 24) & 0xFF);
}
static void e_ref(estream_t *e, uint8_t op, const char *name) { /* $82/$83 + name */
    e->buf[e->len++] = op;
    size_t n = strlen(name);
    e->buf[e->len++] = (uint8_t)n;
    memcpy(e->buf + e->len, name, n);
    e->len += n;
}
static void e_segdisp(estream_t *e, uint32_t disp) { /* $87 + 4-byte disp */
    e->buf[e->len++] = 0x87;
    e->buf[e->len++] = (uint8_t)(disp & 0xFF);
    e->buf[e->len++] = (uint8_t)((disp >> 8) & 0xFF);
    e->buf[e->len++] = (uint8_t)((disp >> 16) & 0xFF);
    e->buf[e->len++] = (uint8_t)((disp >> 24) & 0xFF);
}
static void e_end(estream_t *e) { e->buf[e->len++] = 0x00; }

/*--- resolve / pc / segdisp callbacks ------------------------------------*/
static void resolve_cb(void *ud, const char *name, int32_t *value, uint8_t *reloc,
                       uint16_t *seg, uint8_t *defined) {
    (void)ud;
    /* FOO = relocatable label at $00012345 in segment 3; BAR = $00002000 seg 4;
     * CONST = a defined-but-absolute symbol; anything else undefined. */
    if (strcmp(name, "FOO") == 0)   { *value = 0x00012345; *reloc = 1; *seg = 3; *defined = 1; return; }
    if (strcmp(name, "BAR") == 0)   { *value = 0x00002000; *reloc = 1; *seg = 4; *defined = 1; return; }
    if (strcmp(name, "ZERO") == 0)  { *value = 0x00000044; *reloc = 1; *seg = 5; *defined = 1; return; }
    if (strcmp(name, "FOO2") == 0) { *value = 0x00012340; *reloc = 1; *seg = 3; *defined = 1; return; }
    if (strcmp(name, "CURRENT") == 0) { *value = 0x00020020; *reloc = 1; *seg = 6; *defined = 1; return; }
    if (strcmp(name, "UNKNOWN") == 0) { *value = 0x00020020; *reloc = 1; *seg = 0; *defined = 1; return; }
    *defined = 0;
}
static uint32_t pc_cb(void *ud)      { (void)ud; return 0x00020100; }
static uint32_t segbase_cb(void *ud) { (void)ud; return 0x00020000; }

static const omf_expr_env_t ENV = {
    .ud = NULL, .resolve_symbol = resolve_cb,
    .get_pc = pc_cb, .get_segdisp_base = segbase_cb,
};

/* Build "a OP b END" with two absolute constants and evaluate. */
static int eval_binop_const(uint32_t a, uint32_t b, uint8_t op,
                            omf_expr_cell_t *out) {
    estream_t e; e_init(&e);
    e_val(&e, a); e_val(&e, b); e_op(&e, op); e_end(&e);
    return omf_expr_eval(e.buf, e.len, &ENV, out);
}

int main(void) {
    omf_expr_cell_t c;
    int st;

    /*=== 1. ARITHMETIC + LOGICAL OPERATORS (hand-computed) ===============*/
    st = eval_binop_const(7, 5, 0x01, &c); /* Add */
    CHECK(st == OMF_EXPR_OK && c.value == 12 && c.reloc == 0, "Add 7+5=12");

    st = eval_binop_const(7, 5, 0x02, &c); /* Sub */
    CHECK(st == OMF_EXPR_OK && c.value == 2, "Sub 7-5=2");

    st = eval_binop_const(6, 7, 0x03, &c); /* Mul */
    CHECK(st == OMF_EXPR_OK && c.value == 42, "Mul 6*7=42");

    st = eval_binop_const(100, 7, 0x04, &c); /* Div (signed) */
    CHECK(st == OMF_EXPR_OK && c.value == 14, "Div 100/7=14");

    st = eval_binop_const((uint32_t)-100, 7, 0x04, &c); /* signed div */
    CHECK(st == OMF_EXPR_OK && c.value == -14, "Div -100/7=-14 (signed)");

    st = eval_binop_const(100, 7, 0x05, &c); /* Mod */
    CHECK(st == OMF_EXPR_OK && c.value == 2, "Mod 100%7=2");

    st = eval_binop_const(5, 0, 0x04, &c);
    CHECK(st == OMF_EXPR_ERR_INVALID, "Div by zero refuses a fabricated value");
    st = eval_binop_const(5, 0, 0x05, &c);
    CHECK(st == OMF_EXPR_ERR_INVALID, "Mod by zero refuses a fabricated value");

    { /* UMinus (unary) */
        estream_t e; e_init(&e); e_val(&e, 5); e_op(&e, 0x06); e_end(&e);
        st = omf_expr_eval(e.buf, e.len, &ENV, &c);
        CHECK(st == OMF_EXPR_OK && c.value == -5, "UMinus -5");
    }

    st = eval_binop_const(1, 4, 0x07, &c); /* Shift left by 4 */
    CHECK(st == OMF_EXPR_OK && c.value == 16, "Shift 1<<4=16");
    st = eval_binop_const(0x100, (uint32_t)-4, 0x07, &c); /* shift right by 4 */
    CHECK(st == OMF_EXPR_OK && c.value == 0x10, "Shift 0x100>>4=0x10");

    st = eval_binop_const(1, 0, 0x08, &c); /* And (logical) */
    CHECK(st == OMF_EXPR_OK && c.value == 0, "And 1&&0=0");
    st = eval_binop_const(5, 9, 0x09, &c); /* Or (logical) */
    CHECK(st == OMF_EXPR_OK && c.value == 1, "Or 5||9=1");
    st = eval_binop_const(1, 1, 0x0A, &c); /* Eor (logical) */
    CHECK(st == OMF_EXPR_OK && c.value == 0, "Eor 1^^1=0");
    { /* Not (logical, unary) */
        estream_t e; e_init(&e); e_val(&e, 0); e_op(&e, 0x0B); e_end(&e);
        st = omf_expr_eval(e.buf, e.len, &ENV, &c);
        CHECK(st == OMF_EXPR_OK && c.value == 1, "Not !0=1");
    }

    st = eval_binop_const(3, 5, 0x0C, &c); CHECK(st==0 && c.value==1, "LE 3<=5");
    st = eval_binop_const(5, 3, 0x0D, &c); CHECK(st==0 && c.value==1, "GE 5>=3");
    st = eval_binop_const(3, 5, 0x0E, &c); CHECK(st==0 && c.value==1, "NE 3<>5");
    st = eval_binop_const(3, 5, 0x0F, &c); CHECK(st==0 && c.value==1, "LT 3<5");
    st = eval_binop_const(5, 3, 0x10, &c); CHECK(st==0 && c.value==1, "GT 5>3");
    st = eval_binop_const(5, 5, 0x11, &c); CHECK(st==0 && c.value==1, "EQ 5=5");
    st = eval_binop_const((uint32_t)-1, 3, 0x0F, &c); /* signed LT: -1<3 */
    CHECK(st==0 && c.value==1, "LT signed -1<3");

    st = eval_binop_const(0xF0, 0x0F, 0x12, &c); CHECK(st==0 && c.value==0x00, "BAnd 0xF0&0x0F");
    st = eval_binop_const(0xF0, 0x0F, 0x13, &c); CHECK(st==0 && c.value==0xFF, "BOr 0xF0|0x0F");
    st = eval_binop_const(0xFF, 0x0F, 0x14, &c); CHECK(st==0 && c.value==0xF0, "BEor 0xFF^0x0F");
    { /* BNot (bitwise, unary) */
        estream_t e; e_init(&e); e_val(&e, 0x0000FFFF); e_op(&e, 0x15); e_end(&e);
        st = omf_expr_eval(e.buf, e.len, &ENV, &c);
        CHECK(st == OMF_EXPR_OK && (uint32_t)c.value == 0xFFFF0000u, "BNot ~0xFFFF");
    }

    /*=== 2. PUSH OPS + RELOC PROPAGATION =================================*/
    { /* PCounter $80 -> relocatable pc */
        estream_t e; e_init(&e); e_op(&e, 0x80); e_end(&e);
        st = omf_expr_eval(e.buf, e.len, &ENV, &c);
        CHECK(st==0 && (uint32_t)c.value==0x00020100u && c.reloc==1, "PCounter $80 reloc");
    }
    { /* SegDisp $87: base + disp, relocatable */
        estream_t e; e_init(&e); e_segdisp(&e, 0x40); e_end(&e);
        st = omf_expr_eval(e.buf, e.len, &ENV, &c);
        CHECK(st==0 && (uint32_t)c.value==0x00020040u && c.reloc==1, "SegDisp base+disp reloc");
    }
    { /* Strong ref $83 -> FOO relocatable */
        estream_t e; e_init(&e); e_ref(&e, 0x83, "FOO"); e_end(&e);
        st = omf_expr_eval(e.buf, e.len, &ENV, &c);
        CHECK(st==0 && (uint32_t)c.value==0x00012345u && c.reloc==1 && c.seg_num==3,
              "Reference $83 FOO reloc seg3");
    }
    { /* FOO + 4 -> still relocatable (one-rel->rel) */
        estream_t e; e_init(&e); e_ref(&e, 0x83, "FOO"); e_val(&e, 4); e_op(&e, 0x01); e_end(&e);
        st = omf_expr_eval(e.buf, e.len, &ENV, &c);
        CHECK(st==0 && (uint32_t)c.value==0x00012349u && c.reloc==1, "FOO+4 reloc (one-rel)");
    }
    { /* Distinct defining segments do not prove a constant difference. */
        estream_t e; e_init(&e); e_ref(&e, 0x83, "FOO"); e_ref(&e, 0x83, "BAR"); e_op(&e, 0x02); e_end(&e);
        st = omf_expr_eval(e.buf, e.len, &ENV, &c);
        CHECK(st == OMF_EXPR_ERR_RELOC, "FOO-BAR refuses distinct defining segments");
    }
    { /* Same known input segment: its common load base cancels. */
        estream_t e; e_init(&e); e_ref(&e, 0x83, "FOO"); e_ref(&e, 0x83, "FOO2"); e_op(&e, 0x02); e_end(&e);
        st = omf_expr_eval(e.buf, e.len, &ENV, &c);
        CHECK(st == OMF_EXPR_OK && c.value == 5 && !c.reloc, "same-segment labels retain their constant difference");
    }
    { /* A zero segment number from the resolver is unknown, not current. */
        estream_t e; e_init(&e); e_ref(&e, 0x83, "UNKNOWN"); e_ref(&e, 0x83, "UNKNOWN"); e_op(&e, 0x02); e_end(&e);
        st = omf_expr_eval(e.buf, e.len, &ENV, &c);
        CHECK(st == OMF_EXPR_ERR_RELOC, "unknown named segments cannot prove cancellation");
        e_init(&e); e_ref(&e, 0x83, "UNKNOWN"); e_op(&e, 0x80); e_op(&e, 0x02); e_end(&e);
        st = omf_expr_eval(e.buf, e.len, &ENV, &c);
        CHECK(st == OMF_EXPR_ERR_RELOC, "unknown named segment is not implicitly current");
        e_init(&e); e_ref(&e, 0x83, "FOO"); e_op(&e, 0x80); e_op(&e, 0x02); e_end(&e);
        st = omf_expr_eval_in_segment(e.buf, e.len, &ENV, 6, &c);
        CHECK(st == OMF_EXPR_ERR_RELOC, "foreign named segment cannot cancel current PC");
    }
    { /* The additive entry point admits proven current labels and PC. */
        estream_t e; e_init(&e); e_ref(&e, 0x83, "CURRENT"); e_op(&e, 0x80); e_op(&e, 0x02); e_end(&e);
        st = omf_expr_eval_in_segment(e.buf, e.len, &ENV, 6, &c);
        CHECK(st == OMF_EXPR_OK && c.value == -0xE0 && !c.reloc, "current label minus PC with proven identity");
        st = omf_expr_eval(e.buf, e.len, &ENV, &c);
        CHECK(st == OMF_EXPR_ERR_RELOC, "original evaluator refuses unproven label-PC identity");
        e_init(&e); e_op(&e, 0x80); e_ref(&e, 0x83, "CURRENT"); e_op(&e, 0x02); e_end(&e);
        st = omf_expr_eval_in_segment(e.buf, e.len, &ENV, 6, &c);
        CHECK(st == OMF_EXPR_OK && c.value == 0xE0 && !c.reloc, "PC minus current label with proven identity");
        e_init(&e); e_ref(&e, 0x83, "CURRENT"); e_segdisp(&e, 0); e_op(&e, 0x02); e_end(&e);
        st = omf_expr_eval_in_segment(e.buf, e.len, &ENV, 6, &c);
        CHECK(st == OMF_EXPR_OK && c.value == 0x20 && !c.reloc, "current label minus SegDisp with proven identity");
        e_init(&e); e_op(&e, 0x80); e_segdisp(&e, 0); e_op(&e, 0x02); e_end(&e);
        st = omf_expr_eval(e.buf, e.len, &ENV, &c);
        CHECK(st == OMF_EXPR_OK && c.value == 0x100 && !c.reloc, "PC and SegDisp share current base without a segment number");
        e_init(&e); e_val(&e, 7); e_op(&e, 0x80); e_op(&e, 0x01); e_segdisp(&e, 2); e_op(&e, 0x02); e_end(&e);
        st = omf_expr_eval(e.buf, e.len, &ENV, &c);
        CHECK(st == OMF_EXPR_OK && c.value == 0x105 && !c.reloc, "current-base provenance survives constant addition");
    }
    { /* An intermediate mixed difference cannot hide behind a current PC. */
        estream_t e; e_init(&e); e_ref(&e, 0x83, "FOO"); e_ref(&e, 0x83, "BAR"); e_op(&e, 0x02);
        e_op(&e, 0x80); e_op(&e, 0x01); e_end(&e);
        st = omf_expr_eval(e.buf, e.len, &ENV, &c);
        CHECK(st == OMF_EXPR_ERR_RELOC, "mixed difference plus PC preserves refusal");
    }
    { /* Ordinary address-minus-offset remains representable. */
        estream_t e; e_init(&e); e_ref(&e, 0x83, "FOO"); e_val(&e, 4); e_op(&e, 0x02); e_end(&e);
        st = omf_expr_eval(e.buf, e.len, &ENV, &c);
        CHECK(st == OMF_EXPR_OK && c.value == 0x12341 && c.reloc,
              "FOO-4 retains a positive relocation coefficient");
    }
    { /* The loader cannot encode constant minus a load base. */
        estream_t e; e_init(&e); e_val(&e, 0x6000); e_ref(&e, 0x83, "FOO"); e_op(&e, 0x02); e_end(&e);
        st = omf_expr_eval(e.buf, e.len, &ENV, &c);
        CHECK(st == OMF_EXPR_ERR_RELOC, "constant-FOO refuses a negative base coefficient");
        e_init(&e); e_val(&e, 0x6000); e_op(&e, 0x80); e_op(&e, 0x02); e_end(&e);
        st = omf_expr_eval(e.buf, e.len, &ENV, &c);
        CHECK(st == OMF_EXPR_ERR_RELOC, "constant-PC refuses a negative base coefficient");
    }
    { /* A negative intermediate must not disappear behind rel-rel and shift. */
        estream_t e; e_init(&e); e_segdisp(&e, 0); e_val(&e, 0); e_segdisp(&e, 0);
        e_op(&e, 0x02); e_op(&e, 0x02); e_val(&e, (uint32_t)-8); e_op(&e, 0x07); e_end(&e);
        st = omf_expr_eval(e.buf, e.len, &ENV, &c);
        CHECK(st == OMF_EXPR_ERR_RELOC, "general expression refuses a hidden doubled base");
    }
    { /* Shifted addresses cannot be treated as cancelling base terms. */
        estream_t e; e_init(&e); e_ref(&e, 0x83, "FOO");
        e_val(&e, (uint32_t)-8); e_op(&e, 0x07); e_ref(&e, 0x83, "BAR"); e_op(&e, 0x02); e_end(&e);
        st = omf_expr_eval(e.buf, e.len, &ENV, &c);
        CHECK(st == OMF_EXPR_ERR_RELOC, "shifted address minus address refuses false cancellation");
        e_init(&e); e_ref(&e, 0x83, "FOO"); e_ref(&e, 0x83, "BAR");
        e_val(&e, (uint32_t)-8); e_op(&e, 0x07); e_op(&e, 0x02); e_end(&e);
        st = omf_expr_eval(e.buf, e.len, &ENV, &c);
        CHECK(st == OMF_EXPR_ERR_RELOC, "address minus shifted address refuses false cancellation");
        e_init(&e); e_segdisp(&e, 0xFF); e_val(&e, (uint32_t)-8); e_op(&e, 0x07);
        e_segdisp(&e, 0); e_val(&e, (uint32_t)-8); e_op(&e, 0x07); e_op(&e, 0x02); e_end(&e);
        st = omf_expr_eval(e.buf, e.len, &ENV, &c);
        CHECK(st == OMF_EXPR_ERR_RELOC, "shifted difference refuses load-base carry dependence");
    }
    { /* Preserve the unshifted address and segment for the runtime loader. */
        estream_t e; e_init(&e); e_ref(&e, 0x83, "FOO");
        e_val(&e, 0x123); e_op(&e, 0x01);
        e_val(&e, (uint32_t)-8); e_op(&e, 0x07); e_end(&e);
        st = omf_expr_eval(e.buf, e.len, &ENV, &c);
        CHECK(st == OMF_EXPR_OK && c.value == 0x124 && c.reloc &&
              c.seg_known && c.seg_num == 3 && c.relocation_value == 0x12468 &&
              c.relocation_shift == -8,
              "shifted imported addend retains address before shift and target segment");
    }
    st = eval_binop_const(0x123456, 0x80000000u, 0x07, &c);
    CHECK(st == OMF_EXPR_OK && c.value == 0,
          "minimum signed shift saturates without negation overflow");
    { /* FOO + BAR -> ERROR (rel+rel) */
        estream_t e; e_init(&e); e_ref(&e, 0x83, "FOO"); e_ref(&e, 0x83, "BAR"); e_op(&e, 0x01); e_end(&e);
        st = omf_expr_eval(e.buf, e.len, &ENV, &c);
        CHECK(st == OMF_EXPR_ERR_RELOC, "FOO+BAR fail-loud (rel+rel)");
    }
    { /* FOO * 2 -> ERROR (NoRelocate op on a relocatable operand) */
        estream_t e; e_init(&e); e_ref(&e, 0x83, "FOO"); e_val(&e, 2); e_op(&e, 0x03); e_end(&e);
        st = omf_expr_eval(e.buf, e.len, &ENV, &c);
        CHECK(st == OMF_EXPR_ERR_RELOC, "FOO*2 fail-loud (NoRelocate)");
    }

    /*=== 3. SEMANTIC CHECKS (replicated predicates over hand-built cells) =*/
    /* ZEXPR $EC: result must be zero-page (value & 0xFFFFFF00 == 0). */
    { /* ZERO resolves to $44 -> zero-page OK */
        estream_t e; e_init(&e); e_ref(&e, 0x83, "ZERO"); e_end(&e);
        st = omf_expr_eval(e.buf, e.len, &ENV, &c);
        int zp_ok = (st==0) && (((uint32_t)c.value & 0xFFFFFF00u) == 0);
        CHECK(zp_ok, "ZEXPR check: $44 is zero-page");
        /* FOO=$12345 -> NOT zero-page (the check would fail loud) */
        e_init(&e); e_ref(&e, 0x83, "FOO"); e_end(&e);
        st = omf_expr_eval(e.buf, e.len, &ENV, &c);
        int zp_bad = (st==0) && (((uint32_t)c.value & 0xFFFFFF00u) != 0);
        CHECK(zp_bad, "ZEXPR check: $12345 violates zero-page (fail-loud)");
    }
    /* BEXPR $ED: result bank must equal the patch-site bank (pc bank=$02). */
    {
        uint32_t pc = pc_cb(NULL);                 /* bank $02 */
        estream_t e; e_init(&e); e_val(&e, 0x00020080); e_end(&e);
        st = omf_expr_eval(e.buf, e.len, &ENV, &c);
        int bank_ok = (st==0) && ((((uint32_t)c.value>>16)&0xFF) == ((pc>>16)&0xFF));
        CHECK(bank_ok, "BEXPR check: bank $02 matches site");
        e_init(&e); e_val(&e, 0x00030080); e_end(&e); /* bank $03 != $02 */
        st = omf_expr_eval(e.buf, e.len, &ENV, &c);
        int bank_bad = (st==0) && ((((uint32_t)c.value>>16)&0xFF) != ((pc>>16)&0xFF));
        CHECK(bank_bad, "BEXPR check: bank $03 violates site bank (fail-loud)");
    }
    /* RELEXPR $EE: (value - pc) must fit a signed 16-bit range. */
    {
        uint32_t pc = pc_cb(NULL);                 /* $00020100 */
        estream_t e; e_init(&e); e_val(&e, pc + 100); e_end(&e);
        st = omf_expr_eval(e.buf, e.len, &ENV, &c);
        int64_t d_ok = (int64_t)(uint32_t)c.value - (int64_t)pc;
        CHECK(st==0 && d_ok >= -32768 && d_ok <= 32767, "RELEXPR check: +100 in range");
        e_init(&e); e_val(&e, pc + 100000); e_end(&e);
        st = omf_expr_eval(e.buf, e.len, &ENV, &c);
        int64_t d_bad = (int64_t)(uint32_t)c.value - (int64_t)pc;
        CHECK(st==0 && (d_bad < -32768 || d_bad > 32767),
              "RELEXPR check: +100000 out of range (fail-loud)");
    }

    /*=== 4. FAIL-LOUD ERROR CASES =======================================*/
    { /* truncation: no $00 End */
        estream_t e; e_init(&e); e_val(&e, 1);  /* no end */
        st = omf_expr_eval(e.buf, e.len, &ENV, &c);
        CHECK(st == OMF_EXPR_ERR_TRUNCATED, "error: truncated (no End)");
    }
    { /* truncation mid-Value operand */
        uint8_t buf[2] = { 0x81, 0x00 };          /* $81 then only 1 of 4 bytes */
        st = omf_expr_eval(buf, sizeof(buf), &ENV, &c);
        CHECK(st == OMF_EXPR_ERR_TRUNCATED, "error: truncated Value operand");
    }
    { /* underflow: Add with one operand */
        estream_t e; e_init(&e); e_val(&e, 1); e_op(&e, 0x01); e_end(&e);
        st = omf_expr_eval(e.buf, e.len, &ENV, &c);
        CHECK(st == OMF_EXPR_ERR_UNDERFLOW, "error: operator underflow");
    }
    { /* invalid opcode $30 */
        uint8_t buf[2] = { 0x30, 0x00 };
        st = omf_expr_eval(buf, sizeof(buf), &ENV, &c);
        CHECK(st == OMF_EXPR_ERR_INVALID, "error: invalid opcode $30");
    }
    { /* undefined symbol */
        estream_t e; e_init(&e); e_ref(&e, 0x83, "NOPE"); e_end(&e);
        st = omf_expr_eval(e.buf, e.len, &ENV, &c);
        CHECK(st == OMF_EXPR_ERR_UNDEFINED, "error: undefined symbol");
    }
    { /* syntax: two values, no operator -> stack has 2 at End */
        estream_t e; e_init(&e); e_val(&e, 1); e_val(&e, 2); e_end(&e);
        st = omf_expr_eval(e.buf, e.len, &ENV, &c);
        CHECK(st == OMF_EXPR_ERR_SYNTAX, "error: non-singleton final stack");
    }
    { /* overflow: push 17 values (maxTerm=16) before any reduce */
        estream_t e; e_init(&e);
        for (int i = 0; i < 17; i++) e_val(&e, (uint32_t)i);
        e_end(&e);
        st = omf_expr_eval(e.buf, e.len, &ENV, &c);
        CHECK(st == OMF_EXPR_ERR_OVERFLOW, "error: stack overflow (maxTerm=16)");
    }

    for (uint8_t op = 0x84; op <= 0x86; op++) {
        estream_t e; e_init(&e); e_ref(&e, op, "FOO"); e_end(&e);
        st = omf_expr_eval(e.buf, e.len, &ENV, &c);
        CHECK(st == OMF_EXPR_ERR_INVALID,
              "unsupported symbol attribute refuses a fabricated zero");
    }

    /*=== compound: (FOO + 4) round-trips through nested arithmetic =======*/
    { /* ((2+3)*4) - 1 = 19 */
        estream_t e; e_init(&e);
        e_val(&e, 2); e_val(&e, 3); e_op(&e, 0x01);     /* 5 */
        e_val(&e, 4); e_op(&e, 0x03);                   /* 20 */
        e_val(&e, 1); e_op(&e, 0x02);                   /* 19 */
        e_end(&e);
        st = omf_expr_eval(e.buf, e.len, &ENV, &c);
        CHECK(st==0 && c.value==19, "compound ((2+3)*4)-1=19");
    }

    /*=== R11. omf_eval_expression signed-left-shift UB on 4-byte const ===
     * Opcode 0x00 (push 4-byte constant) with the high byte's bit 7 set used to
     * compute `expr_data[4] << 24` in `int` -> signed-left-shift UB (UBSan
     * aborts). The fix assembles in uint32_t before the int32_t cast. Assert
     * the value round-trips correctly (and, with UBSan, that it doesn't abort). */
    {
        /* push 4-byte constant 0x80000001 (high byte 0x80, bit 7 set). */
        uint8_t e4[5] = { 0x00, 0x01, 0x00, 0x00, 0x80 };
        int32_t v = omf_eval_expression(e4, sizeof(e4), NULL, 0);
        CHECK(v == (int32_t)0x80000001u, "R11: 4-byte const 0x80000001 (no shift UB)");

        uint8_t e5[5] = { 0x00, 0xFF, 0xFF, 0xFF, 0xFF };
        int32_t w = omf_eval_expression(e5, sizeof(e5), NULL, 0);
        CHECK(w == (int32_t)0xFFFFFFFFu, "R11: 4-byte const 0xFFFFFFFF (no shift UB)");
    }

    if (failures == 0) {
        printf("\nALL I-EXPR TESTS PASSED\n");
        return 0;
    }
    printf("\n%d I-EXPR TEST(S) FAILED\n", failures);
    return 1;
}
