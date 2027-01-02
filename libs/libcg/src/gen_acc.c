/*
 * gen_acc.c - the accumulator code generator (ledger CG-acc-1).
 *
 * gen.c lowers p-code as a stack machine: each operand is pushed and popped.
 * This generator rebuilds each statement's expression tree from the same
 * p-code and evaluates it in A, with locals, parameters and temporaries in
 * the direct page -- the shape MPW IIGS C emitted (Apple's FOLDERPRIV, code
 * resource $8018 id 1, is the reference).
 *
 * It takes a whole function or none of it.  cg_acc_function() first checks
 * that every operation is one it covers and only then emits; otherwise it
 * emits nothing and returns false, and gen.c generates the function as
 * before.  The ABI is gen.c's (caller removes the arguments, a word result
 * in A), so functions from the two generators call each other.
 *
 * The frame (args = argument bytes; frame = the declared locals plus six
 * bytes of scratch above them, ledger CG-acc-2):
 *
 *     PHD / TSC / SEC / SBC #$FB-args / TCD / ADC #$FB-args-frame-1 / TCS
 *
 * D is placed so that the arguments end at $100: argument byte p is at
 * $101-args+p, the return address at $FB-args+3.., the saved D at
 * $FB-args+1.., and frame byte l at $FB-args-frame+1+l.  SBC leaves carry
 * set, so the ADC adds one more: S = D + $FB-args-frame.
 *
 * The declared locals are in reverse order of declaration, the last one at
 * the bottom of the frame.  Temporaries are the scratch words, from the
 * lowest; an expression that needs more than three is not covered.
 *
 *     [TAY] / TSC / CLC / ADC #frame / TCS / [TYA] / PLD / RTL
 *
 * Covered: word constants, locals, parameters, globals; + - and negation;
 * word stores to locals, parameters and globals; labels, jumps, returns.
 *
 * Conditions (ledger CG-acc-3) are tested in A and branched on the flags, as
 * Apple's code does; no 0/1 value is made for a conditional jump:
 *
 *     if (v)          LDA v / BEQ else
 *     if (!v)         LDA v / BNE else
 *     if (l == r)     LDA l / CMP r / BNE else
 *     signed l >= r   LDA l / SEC / SBC r / BVS +3 / EOR #$8000 / BPL else
 *                     (after the EOR, N set means l >= r)
 *     unsigned l < r  LDA l / CMP r / BCS else
 *
 * `>` and `<=` are `<` and `>=` with the operands exchanged.  A function has
 * one exit sequence; a return before the last one leaves its value in A and
 * branches there.  A zero stored to the direct page is STZ.
 *
 * Calls (ledger CG-acc-4), C convention, word arguments and a word or no
 * result.  The arguments are pushed last first, each in one instruction where
 * it can be (PEI for a local or parameter, PEA for a constant, else the value
 * in A and PHA); JSL; one PLY per argument word.  PLY changes the flags, so
 * a result that is only tested is followed by TAX.
 *
 * Long and pointer values (ledger CG-acc-5) are in A (low word) and X (high
 * word), as in Apple's code:
 *
 *     a long in the direct page    LDX hi / LDA lo;   store: STX hi / STA lo
 *     a long global                LDA >g+2 / TAX / LDA >g
 *                                  store: PHA / TXA / STA >g+2 / PLA / STA >g
 *     zero to the direct page      STZ lo / STZ hi
 *     unsigned to long             LDX #$0000
 *     long + constant              LDA lo / CLC / ADC #k / LDX hi / BCC +1 / INX
 *     a long tested for zero       STX scratch / ORA scratch
 *     a long argument              PEI (hi) / PEI (lo), or PHX / PHA
 *
 * Covered: constants, locals, parameters, globals, conversions to and from
 * a word, + and - of a constant below 65536, tests against zero, arguments,
 * results.  Other long arithmetic and comparisons are not.
 *
 * Memory (ledger CG-acc-6).  A load or store names a place: the direct page
 * (a local or parameter, or a field of one), a global (or a field of one), or
 * what a pointer value addresses, at a constant offset.  Apple's code reaches
 * through a pointer that is in the direct page:
 *
 *     a word                       LDA [dp]     or  LDY #off / LDA [dp],Y
 *     a long                       LDY #off+2 / LDA [dp],Y / TAX / LDA [dp]
 *     the pointer is not in the direct page: it is copied to two scratch
 *     words first                  STA scratch / STX scratch+2
 *
 * When a function is left to the stack generator, cg_acc_reason() says why.
 *
 * Toolbox and GS/OS calls (ledger CG-acc-7), as in Apple's malloc ($0803):
 *
 *     result space                 PHA (a word), PHX / PHA (a long)
 *     the arguments, left to right PHX / PHA, PHA, PEA, PEI
 *     LDX #call / JSL $E10000
 *     BCS +3 / LDA #$0000 / STA >_toolErr
 *     the result                   PLA (a word), PLA / PLX (a long)
 *
 * A GS/OS call pushes the block pointer and the call number and enters at
 * $E100B0, with the same _toolErr store.  | & ^ on words are ORA AND EOR.
 *
 * Ledger CG-acc-8, from Apple's OpenFile ($0F5E):
 *   - `a ? b : c` leaves each arm's value in A and joins; what follows uses A.
 *   - `if (!(x = f()))`: the value just stored is still in A and X, so the
 *     test does not load x again.
 *   - a toolbox call that is itself an argument leaves its result on the
 *     stack, where the argument belongs.
 *
 * Ledger CG-acc-9, from Apple's getPath ($0E40):
 *   - data the unit defines is addressed far (`LDA >volParms+18`); a global
 *     it only declares is addressed absolute (`LDA _toolErr`, `STA _toolErr`).
 *     cg_acc_set_defined() names the unit's own data.
 *   - the address of a global or string as a value: LDA #name / LDX #^name.
 *   - long + long and long - long are done in line (MPW called a library
 *     routine): CLC / ADC low / TAY / TXA / ADC high / TAX / TYA.
 *
 * Bytes (ledger CG-acc-10), as Apple's code has them: a char is loaded as a
 * word and masked (LDA place / AND #$00FF), and only the store is narrow
 * (SEP #$20 / STA place / REP #$20).  A signed char is widened with
 * CMP #$0080 / BCC +3 / ORA #$FF00.  A store followed by a store of the
 * place just written (`a = b = 0`) keeps the value in A.
 *
 * Ledger CG-acc-11:
 *   - ++ and -- on a local or parameter are INC dp / DEC dp (Apple's $0DBC,
 *     `--i`: DEC $EC); elsewhere the value in A, INC A / DEC A, the store.
 *   - a call through a pointer pushes the arguments, then the pointer, and
 *     calls the owned runtime's ~CALLIND; one PLY per argument word.
 *   - an array of 2-, 4-, 8-... byte elements indexed by a word: the index is
 *     scaled as a word (Apple's $0D93: LDA $EC / ASL A / ASL A / LDX #$0000).
 *
 * Ledger CG-acc-12: the address of a local or parameter is the direct-page
 * register plus its offset, in bank 0.  As an argument (Apple's CALCULATOR,
 * ARCHIVER): PEA $0000 / TDC / CLC / ADC #offset / PHA.  As a value: TDC /
 * CLC / ADC #offset / LDX #$0000.  A function may return, and a call may
 * yield, a char.
 *
 * Ledger CG-acc-13: arithmetic.
 *   - a long and/or/xor with a constant, word by word (Apple's $0D78):
 *     AND #lo / PHA / TXA / AND #hi / TAX / PLA.  With another long:
 *     op lo / TAY / TXA / op hi / TAX / TYA (as the long sum).
 *   - a word shifted by a constant, in line (Apple's $0480: LSR A / LSR A);
 *     8 or more starts with XBA; a signed right shift is CMP #$8000 / ROR A
 *     per bit.  A word times a power of two, an unsigned word divided by one
 *     or its remainder: a shift or a mask.
 *   - the rest (multiply, divide, remainder, a shift by a variable, every
 *     long shift) calls the owned runtime as the stack generator does: both
 *     operands pushed, JSL ~MUL16, the result pulled (PLA, or PLA / PLX).
 *   - ~ on a word or long, - on a long, in line.
 *
 * Ledger CG-acc-14: two longs compared, in line (Apple's code calls an MPW
 * library routine, $1197, which is not reproduced):
 *   - equal or not:  CMP lo / BNE / CPX hi / BEQ or BNE;
 *   - ordered:       CMP lo / TXA / SBC hi, then the carry (unsigned,
 *     pointers) or BVS +3 / EOR #$8000 and the sign (signed).
 * The right operand is a constant, a local or parameter, or two scratch
 * words.  A pointer plus a constant that the front end typed as a word
 * (`tab[i].field`) is a pointer.
 *
 * Ledger CG-acc-15: an inline(code, address) call (MPW's toolbox and GS/OS
 * declarations): result space (PHA, or PHX / PHA), the arguments in the
 * order written, LDX #code / JSL address, the _toolErr store, the result
 * pulled (PLA, or PLA / PLX) or left on the stack when it is an argument.
 *
 * Ledger CG-acc-16: an asm statement is passed through between statements.
 * An operand that names a local or a parameter (the front end's \001L<q>\001
 * and \001P<q>\001) is its direct-page address in this frame.
 *
 * Ledger CG-acc-17: a switch through a jump table, Apple's dispatch ($07C8,
 * $041F): DEC A (or SEC / SBC #lowest) / CMP #count / BCC +3 / LDA #count /
 * ASL A / TAX / JMP (table,X); the table ends with the default.
 *
 * Ledger CG-acc-18: a sparse switch (the front end's PC_DUP / PC_LDC /
 * PC_EQU / PC_TJP per case) keeps the selector in A, as Apple's $0630:
 * the selector once, then CMP #k / BEQ case per case.  A long and/or/xor
 * takes the address of a global or a function too.
 *
 * Ledger CG-acc-19: pascal functions.  The callee removes its arguments: after
 * the frame, LDA 2,S / STA 2+pb,S / LDA 1,S / STA 1+pb,S moves the return
 * address over them and TSC / CLC / ADC #pb / TCS drops them; the result
 * waits in Y (and X).  A call of one pulls nothing after the JSL.
 *
 * Ledger CG-acc-20: the scratch area is as many words as the deepest
 * expression needs, never fewer than three (6 bytes: Apple's FOLDERPRIV
 * frames).  A call not covered names its callee in cg_acc_reason().
 *
 * Ledger CG-acc-21: a char argument is pushed as a word, as the stack
 * generator does: a constant folded, any other value widened (AND #$00FF,
 * and for `char` CMP #$0080 / BCC / ORA #$FF00), then PHA.  Word arithmetic
 * on two constants the front end left (`(char)(2*4)`) is folded to one.
 *
 * Ledger CG-acc-22: a postfix ++/-- whose value is discarded (the old value
 * loaded under the store, then popped) loses the load and the pop when the
 * old value is a plain load of a local or parameter.  ++/-- by 1 of a char
 * local or parameter is SEP #$20 / INC|DEC $dp / REP #$20.
 *
 * Ledger CG-acc-23: a comparison used as a value (a word comparison, `!`, or
 * a long against zero, returned, stored, passed, converted or widened) is
 * tested as for a jump, then B<true> _t / LDA #$0000 / BRA _e / _t LDA
 * #$0001 / _e.  Two longs compared as a value are not covered yet.
 *
 * Ledger CG-acc-24: `?:` inside `?:`.  The pending joins are a stack; an
 * inner `?:` joins first and its joined value, already in A, is the arm's
 * value for the outer one (FolderPriv's CDEV).  A reason for not covering a
 * function names the p-code it stopped at by its place in the function, as
 * --dump-ir lists it (the PC_ENT is 1).
 *
 * Ledger CG-acc-25: a store to a local or parameter inside an expression
 * (`x | ((--i >> 2) & 1)`, FolderPriv's CDEV) is made first, as a statement
 * of its own, while values wait below it that cannot see it: no call, no
 * read through a pointer, no read of the stored local or parameter.
 */

#include "libcg.h"
#include "libcg_ir.h"
#include "libcg_codegen.h"
#include "libcg_emit.h"
#include "libcg_types.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define ACC_MAX_NODES 2048
#define ACC_MAX_RETYPED 64

/* Ledger CG-acc-default.  The default shape uses this generator too; the
 * forms that only MPW IIGS C's bytes need, and that cost bytes or cycles, are
 * written under --shape=mpw only: TAY after a tested `&` (CG-acc-andtest), an
 * unsigned `>`/`<=` compared in source order (CG-acc-ugt) and a computed `|`
 * operand held on the stack (CG-acc-orpush). */
static bool acc_mpw;

void cg_acc_set_mpw_shape(bool on) {
    acc_mpw = on;
}
#define ACC_MAX_STMTS 1024
#define ACC_MAX_STACK 64
#define ACC_MAX_JOINS 16

typedef struct ax {
    const cg_ir_node_t *n;
    struct ax *l, *r;           /* a call: l is the first argument pushed */
    struct ax *sib;             /* an argument: the next one pushed */
} ax_t;

typedef enum { AS_STORE, AS_RET, AS_LABEL, AS_JUMP, AS_CJUMP, AS_CALL, AS_ASM,
               AS_SWITCH } as_kind_t;

typedef struct {
    as_kind_t kind;
    const cg_ir_node_t *n;      /* the statement's own node */
    ax_t *dst;                  /* AS_STORE through an address: LLA or LAO */
    ax_t *val;                  /* AS_STORE, AS_RET (NULL for a void return),
                                   AS_CJUMP (the condition), AS_CALL (a value
                                   that is evaluated and dropped) */
} as_t;

typedef struct {
    ax_t nodes[ACC_MAX_NODES];
    int node_count;
    as_t stmts[ACC_MAX_STMTS];
    int stmt_count;
    int args;                   /* argument bytes */
    int user;                   /* bytes of the declared locals */
    int frame;                  /* user + the scratch words, at least ACC_SCRATCH bytes */
    int pascal;                 /* a pascal function: the argument bytes it removes */
    const cg_local_set_t *locals;
    int place[CG_LOCAL_NOTE_MAX];   /* each declared local's offset in the frame, or
                                       below it for a far one */
    bool far[CG_LOCAL_NOTE_MAX];    /* CG-acc-bigframe: on the stack below the direct page */
    int fars;                   /* bytes of the far locals */
    int fb;                     /* 4 with far locals: their base pointer, above `user` */
    bool dp;                    /* CG-acc-frameless: the direct page is set (PHD / TCD / PLD) */
    cg_ir_node_t fb_n;          /* a load of that pointer (q ACC_FB_Q) */
    ax_t fb_x;
    cg_ir_node_t retyped[ACC_MAX_RETYPED];      /* copies given another type */
    int retyped_count;
    const cg_ir_node_t *at;     /* the node being rebuilt (for cg_acc_reason) */
    cg_ir_node_t joined[ACC_MAX_JOINS];     /* stand-ins for values joined in A */
    int join_count;
    const cg_ir_node_t *ir;     /* the function's IR (CG-acc-default: acc_taken) */
} acc_t;

/* MPW's frame is the declared locals and six bytes of scratch above them. */
#define ACC_SCRATCH 6

/* The frame offset of the byte at the front end's local offset q, or -1 when
 * it is not inside a declared local (a front-end temporary: not covered). */
static int acc_slot(const acc_t *a, int q) {
    for (int k = 0; k < a->locals->n; k++) {
        if (q >= a->locals->off[k] && q + 1 <= a->locals->off[k] + a->locals->size[k])
            return k;
    }
    return -1;
}

/* The front-end offset that names the far locals' base pointer (no local has it). */
#define ACC_FB_Q (-0x4000)

/* A far local is not in the direct page: -1, as for a front-end temporary. */
static int acc_local(const acc_t *a, int q) {
    if (a->fb && q >= ACC_FB_Q && q < ACC_FB_Q + 4) return a->user + (q - ACC_FB_Q);
    int k = acc_slot(a, q);
    if (k < 0 || a->far[k]) return -1;
    return a->place[k] + (q - a->locals->off[k]);
}

/* The function being generated (acc_place: whether a local is far). */
static const acc_t *acc_cur;

static bool acc_is_far(int q) {
    int k = acc_cur ? acc_slot(acc_cur, q) : -1;
    return k >= 0 && acc_cur->far[k];
}

/* The names of the data this unit defines (cg_acc_set_defined). */
static const char *const *acc_defined_names;
static int acc_defined_count;

void cg_acc_set_defined(const char *const *names, int count) {
    acc_defined_names = names;
    acc_defined_count = names ? count : 0;
}

static bool acc_defined(const char *name) {
    for (int i = 0; name && i < acc_defined_count; i++)
        if (acc_defined_names[i] && strcmp(acc_defined_names[i], name) == 0) return true;
    return false;
}

/* Of those, the ones in `~globals` under the MPW shape (cg_acc_set_near). */
static const char *const *acc_near_names;
static int acc_near_count;

void cg_acc_set_near(const char *const *names, int count) {
    acc_near_names = names;
    acc_near_count = names ? count : 0;
}

static bool acc_near(const char *name) {
    for (int i = 0; name && i < acc_near_count; i++)
        if (acc_near_names[i] && strcmp(acc_near_names[i], name) == 0) return true;
    return false;
}

/* A value already in A (and X): the two arms of `?:` joined (its node is one
 * of acc_t.joined, with the opcode of a label). */
static bool is_joined(const ax_t *x) {
    return x->n->opcode == DC_LAB;
}

static bool is_word(cg_type_t t) {
    return t == CG_TYPE_WORD || t == CG_TYPE_UWORD;
}

static bool is_wide_t(cg_type_t t) {
    return t == CG_TYPE_LONG || t == CG_TYPE_ULONG || t == CG_TYPE_POINTER;
}

/* A word operand an instruction can address directly. */
static bool is_simple(const ax_t *x) {
    if (!is_word(x->n->optype)) return false;
    switch (x->n->opcode) {
    case PC_LDC: case PC_LOD: case PC_LOP: case PC_LDO: return true;
    default: return false;
    }
}

static bool is_compare(int op) {
    return op == PC_EQU || op == PC_NEQ || op == PC_LES || op == PC_LEQ ||
           op == PC_GRT || op == PC_GEQ;
}

/* A condition: valid only as the operand of a conditional jump. */
static bool is_cond(const ax_t *x) {
    return x->n->opcode == PC_NOT || is_compare(x->n->opcode);
}

static bool acc_const(const struct ax *x, uint32_t *v);

/* The address of a local, parameter or global, perhaps plus a constant: a
 * place, not a value this generator computes. */
static bool is_addr(const ax_t *x) {
    uint32_t v;
    while ((x->n->opcode == PC_ADI || x->n->opcode == PC_PXA) && x->l && x->r &&
           acc_const(x->r, &v)) x = x->l;
    return x->n->opcode == PC_LLA || x->n->opcode == PC_LAO || x->n->opcode == PC_LAP;
}

/* A word value in A. */
static bool is_value(const ax_t *x) {
    return !is_cond(x) && is_word(x->n->optype) && !is_addr(x);
}

static bool is_byte_t(cg_type_t t) {
    return t == CG_TYPE_BYTE || t == CG_TYPE_UBYTE;
}

/* A char value in A's low byte. */
static bool is_byte(const ax_t *x) {
    return !is_cond(x) && is_byte_t(x->n->optype) && !is_addr(x);
}

/* A char value whose high byte in A is zero: a load, which masks. */
static bool is_byte_clean(const ax_t *x) {
    switch (x->n->opcode) {
    case PC_LOD: case PC_LOP: case PC_LDO: case PC_IND: return true;
    default: return false;
    }
}

/* The width class of a type: 1 a char, 2 a word, 4 a long or pointer, 0 other. */
static int width_of(cg_type_t t) {
    return is_byte_t(t) ? 1 : is_word(t) ? 2 : is_wide_t(t) ? 4 : 0;
}

/* A long or pointer value in A (low) and X (high). */
static bool is_wide(const ax_t *x) {
    return !is_cond(x) && is_wide_t(x->n->optype) && !is_addr(x);
}

/* A long in the direct page: a local or a parameter. */
static bool is_wide_dp(const ax_t *x) {
    return is_wide(x) && (x->n->opcode == PC_LOD || x->n->opcode == PC_LOP);
}

/* A constant: a word or long constant, or a word constant widened. */
static bool acc_const(const ax_t *x, uint32_t *v) {
    const cg_ir_node_t *n = x->n;
    if (n->opcode == PC_CNV && x->l && x->l->n->opcode == PC_LDC && is_wide_t(n->optype)) {
        int16_t w = x->l->n->operand.word_val;
        *v = cg_type_is_unsigned((cg_type_t)n->q) ? (uint32_t)(uint16_t)w
                                                  : (uint32_t)(int32_t)w;
        return true;
    }
    if (n->opcode != PC_LDC) return false;
    if (is_word(n->optype)) *v = (uint16_t)n->operand.word_val;
    else if (is_wide_t(n->optype)) *v = (uint32_t)n->operand.long_val;
    else return false;
    return true;
}

/* The constant a long node adds (PC_ADL, PC_ADI, PC_PXA) or subtracts (PC_SBL). */
/* Ledger CG-acc-default: a PC_PXA with r set is pointer MINUS index (gen.c
 * "pointer - offset"); this generator added it, so `*(p-1)` read p[1] (value
 * harness ptr_sub, once the default shape used this generator). */
static bool acc_subtracts(const ax_t *x) {
    return x->n->opcode == PC_SBL || (x->n->opcode == PC_PXA && x->n->r != 0);
}

/* For a place: what PC_ADI, PC_ADL or PC_PXA adds, negative (mod 2^32) for a
 * PXA that subtracts. */
static uint32_t acc_addend(const ax_t *x) {
    uint32_t v = 0;
    acc_const(x->r, &v);
    if (x->n->opcode != PC_PXA) return v;
    v *= (uint32_t)x->n->q;
    return x->n->r ? 0u - v : v;
}

/* Where a load or store goes. */
typedef enum { PL_DP, PL_GLOBAL, PL_PTR } pl_kind_t;

typedef struct {
    pl_kind_t kind;
    bool param;                 /* PL_DP: a parameter, else a local */
    int off;                    /* PL_DP: the front end's offset; else a displacement */
    const char *name;           /* PL_GLOBAL */
    bool far;                   /* PL_GLOBAL: a __far global (n->s), long-addressed */
    const ax_t *base;           /* PL_PTR: the pointer value */
} place_t;

/* The place an address expression names, `extra` bytes further on, as the
 * front end numbers it: a far local is PL_DP here (acc_laddr). */
static const ax_t *acc_place_raw(const ax_t *x, int extra, place_t *p) {
    int k = extra;
    uint32_t v;
    while ((x->n->opcode == PC_ADI || x->n->opcode == PC_ADL || x->n->opcode == PC_PXA) &&
           x->r && acc_const(x->r, &v)) {
        k += (int)acc_addend(x);
        x = x->l;
    }
    memset(p, 0, sizeof(*p));
    switch (x->n->opcode) {
    case PC_LLA: p->kind = PL_DP; p->off = (int)x->n->q + k; break;
    case PC_LAP: p->kind = PL_DP; p->off = (int)x->n->q + k; p->param = true; break;
    case PC_LAO:
        p->kind = PL_GLOBAL; p->off = (int)x->n->q + k; p->name = x->n->str;
        p->far = x->n->s != 0;
        break;
    default:     p->kind = PL_PTR; p->off = k; p->base = x; break;
    }
    return x;
}

/* The place an address expression names, `extra` bytes further on.  Ledger
 * CG-acc-bigframe: a far local is reached through the far locals' base
 * pointer, kept in the direct page, at its place among them. */
static void acc_place(const ax_t *x, int extra, place_t *p) {
    const ax_t *root = acc_place_raw(x, extra, p);
    if (p->kind == PL_DP && !p->param && root->n->opcode == PC_LLA &&
        acc_is_far((int)root->n->q)) {
        int k = acc_slot(acc_cur, (int)root->n->q);
        p->kind = PL_PTR;
        p->off += acc_cur->place[k] - acc_cur->locals->off[k];
        p->base = &acc_cur->fb_x;
    }
}

/* The address of a global (or of a field of one), used as a value. */
static bool is_gaddr(const ax_t *x) {
    place_t p;
    if (x->n->opcode == PC_LCA) return true;    /* a string */
    if (!is_addr(x)) return false;
    acc_place(x, 0, &p);
    return p.kind == PL_GLOBAL && p.name != NULL && p.off >= 0;
}

/* The address of a local or parameter (or of a field of one), used as a value. */
static bool is_laddr(const ax_t *x) {
    place_t p;
    if (!is_addr(x)) return false;
    acc_place_raw(x, 0, &p);
    return p.kind == PL_DP && p.off >= 0;
}

/* A 32-bit value: a long or pointer, or the address of a global or local. */
static bool is_wide_v(const ax_t *x) {
    return is_wide(x) || is_gaddr(x) || is_laddr(x);
}

/* A condition on a long: a long value, or a long compared with zero. */
static bool acc_cond_wide(const ax_t *x) {
    if (x->n->opcode == PC_NOT) x = x->l;
    return is_wide_v(x) || (is_compare(x->n->opcode) && is_wide_t(x->n->optype));
}

static bool acc_cmp_zero(const ax_t *x);

/* A comparison whose 0 or 1 can be a word value: under --shape=mpw, not two
 * longs compared (ledger CG-acc-longval). */
static bool is_cond_val(const ax_t *x) {
    const ax_t *c;
    if (!is_cond(x)) return false;
    if (!acc_mpw) return true;
    c = x->n->opcode == PC_NOT ? x->l : x;
    return !(is_compare(c->n->opcode) && is_wide_t(c->n->optype) && !acc_cmp_zero(c));
}

/* Ledger CG-acc-condarith.  A word operand of arithmetic: a value, or,
 * outside --shape=mpw, a comparison's 0 or 1 (`n = n + (x == k)`). */
static bool acc_arith_operand(const ax_t *x) {
    return is_value(x) || (!acc_mpw && is_cond_val(x));
}

/* A long compared with zero for equality: the long itself is tested. */
static bool acc_cmp_zero(const ax_t *x) {
    uint32_t v;
    return (x->n->opcode == PC_EQU || x->n->opcode == PC_NEQ) &&
           is_wide_t(x->n->optype) && acc_const(x->r, &v) && v == 0;
}

/* The operands of a comparison of two longs in the order compared: `>` and
 * `<=` exchange theirs; an equality puts a constant right. */
static void acc_long_cmp_sides(const ax_t *x, const ax_t **l, const ax_t **r) {
    int op = x->n->opcode;
    uint32_t v;
    bool swap = op == PC_GRT || op == PC_LEQ;
    if ((op == PC_EQU || op == PC_NEQ) && acc_const(x->l, &v) && !acc_const(x->r, &v))
        swap = true;
    *l = swap ? x->r : x->l;
    *r = swap ? x->l : x->r;
}

/* The operands of a binary node in the order they are evaluated: `>` and
 * `<=` exchange theirs; a commutative node puts a simple operand right. */
static void acc_sides(const ax_t *x, const ax_t **l, const ax_t **r) {
    int op = x->n->opcode;
    bool swap = op == PC_GRT || op == PC_LEQ;
    if ((op == PC_ADI || op == PC_EQU || op == PC_NEQ ||
         op == PC_BIO || op == PC_BAD || op == PC_BXR) &&
        is_simple(x->l) && !is_simple(x->r)) swap = true;
    *l = swap ? x->r : x->l;
    *r = swap ? x->l : x->r;
}

static ax_t *new_node(acc_t *a, const cg_ir_node_t *n, ax_t *l, ax_t *r) {
    if (a->node_count >= ACC_MAX_NODES) return NULL;
    ax_t *x = &a->nodes[a->node_count++];
    x->n = n; x->l = l; x->r = r; x->sib = NULL;
    return x;
}

/* `n` on two word constants, folded to one constant (a copy of `n` turned
 * into PC_LDC), or NULL.  Only the operations whose 16-bit result does not
 * depend on signedness or on a runtime routine: + - * & | ^ and << under 16. */
static ax_t *acc_fold(acc_t *a, const cg_ir_node_t *n, const ax_t *l, const ax_t *r) {
    uint16_t x, y, v;
    cg_ir_node_t *copy;
    if (l->n->opcode != PC_LDC || r->n->opcode != PC_LDC || !is_word(n->optype) ||
        !is_word(l->n->optype) || !is_word(r->n->optype)) return NULL;
    x = (uint16_t)l->n->operand.word_val;
    y = (uint16_t)r->n->operand.word_val;
    switch (n->opcode) {
    case PC_ADI: v = (uint16_t)(x + y); break;
    case PC_SBI: v = (uint16_t)(x - y); break;
    case PC_MPI: case PC_UMI: v = (uint16_t)(x * y); break;
    case PC_BAD: v = x & y; break;
    case PC_BIO: v = x | y; break;
    case PC_BXR: v = x ^ y; break;
    case PC_SHL: if (y >= 16) return NULL; v = (uint16_t)(x << y); break;
    default: return NULL;
    }
    if (a->retyped_count >= ACC_MAX_RETYPED) return NULL;
    copy = &a->retyped[a->retyped_count++];
    *copy = *n;
    copy->opcode = PC_LDC;
    copy->q = copy->r = copy->s = 0;
    copy->operand.word_val = (int16_t)v;
    return new_node(a, copy, NULL, NULL);
}

/* Ledger CG-acc-foldwide.  Long arithmetic on two constants: a long constant.
 * The front end indexes an array of elements whose size is not a power of two
 * with a long multiply, `index * size`; with a constant index the product
 * makes `a[k]` an address (AutoLogon.c's `NamesBuffer[0]`, 13-byte elements,
 * waiting under a chained store).  Not under --shape=mpw. */
static ax_t *acc_fold_wide(acc_t *a, const cg_ir_node_t *n, const ax_t *l, const ax_t *r) {
    uint32_t x, y, v;
    cg_ir_node_t *copy;
    if (acc_mpw || !acc_const(l, &x) || !acc_const(r, &y)) return NULL;
    switch (n->opcode) {
    case PC_MPL: case PC_UML: v = x * y; break;
    case PC_BNL: v = x & y; break;
    case PC_BOL: v = x | y; break;
    case PC_BXL: v = x ^ y; break;
    case PC_SLL: if (y >= 32) return NULL; v = x << y; break;
    case PC_SLR: if (y >= 32) return NULL; v = x >> y; break;
    case PC_SAR: if (y >= 32) return NULL; v = (uint32_t)((int32_t)x >> y); break;
    default: return NULL;
    }
    if (a->retyped_count >= ACC_MAX_RETYPED) return NULL;
    copy = &a->retyped[a->retyped_count++];
    *copy = *n;
    copy->opcode = PC_LDC;
    copy->q = copy->r = copy->s = 0;
    copy->operand.long_val = (int32_t)v;
    return new_node(a, copy, NULL, NULL);
}

/* Is the joined value `j` the first thing `x` evaluates, so that it is still
 * in A when `x` needs it? */
static bool acc_spine(const ax_t *x, const ax_t *j) {
    const ax_t *l, *r;
    uint32_t v;
    if (x == j) return true;
    if (is_joined(x) || is_simple(x) || is_addr(x)) return false;
    switch (x->n->opcode) {
    case PC_CUP: case PC_TBOX:
        /* An argument: those pushed before it must not use A. */
        for (const ax_t *arg = x->l; arg; arg = arg->sib) {
            if (arg == j) return true;
            if (!acc_const(arg, &v) && !is_gaddr(arg) &&
                !(!is_byte(arg) && (arg->n->opcode == PC_LOD || arg->n->opcode == PC_LOP)))
                return false;
        }
        return false;
    case PC_NGI: case PC_NOT: case PC_CNV: case PC_INC: case PC_DEC:
        return acc_spine(x->l, j);
    case PC_ADL: case PC_SBL: case PC_PXA:
        return acc_const(x->r, &v) && acc_spine(x->l, j);
    case PC_ADI: case PC_SBI: case PC_BIO: case PC_BAD: case PC_BXR:
    case PC_EQU: case PC_NEQ: case PC_LES: case PC_LEQ: case PC_GRT: case PC_GEQ:
        if (is_wide_t(x->n->optype)) return acc_cmp_zero(x) && acc_spine(x->l, j);
        acc_sides(x, &l, &r);
        return is_simple(r) && acc_spine(l, j);
    default:
        return false;
    }
}

/* Does `x` use the joined value `j` at all? */
static bool acc_uses(const ax_t *x, const ax_t *j) {
    if (!x) return false;
    if (x == j) return true;
    if (x->n->opcode == PC_CUP || x->n->opcode == PC_TBOX || x->n->opcode == PC_GSOS ||
        x->n->opcode == PC_CUI) {
        for (const ax_t *arg = x->l; arg; arg = arg->sib)
            if (acc_uses(arg, j)) return true;
        return x->n->opcode == PC_CUI && acc_uses(x->r, j);
    }
    return acc_uses(x->l, j) || acc_uses(x->r, j);
}

/* Can `bytes` bytes be loaded or stored at the place `x` names, `extra` on? */
static bool acc_place_ok(const acc_t *a, const ax_t *x, int extra, int bytes) {
    place_t p;
    if (!is_addr(x) && !is_wide(x)) return false;
    acc_place(x, extra, &p);
    if (p.off < 0 || p.off > 0x7FF0) return false;
    switch (p.kind) {
    case PL_DP:
        if (p.param) return true;
        return acc_local(a, p.off) >= 0 && (bytes < 4 || acc_local(a, p.off + 2) >= 0);
    case PL_GLOBAL:
        return p.name != NULL;
    default:
        return is_wide(p.base);
    }
}

/* May these destinations of enclosing assignments wait while an inner
 * assignment is done?  (C does not order them.)  Constants, addresses, and
 * what a pointer local or parameter addresses. */
static bool acc_waiting_dst(ax_t *const *stack, int count) {
    uint32_t v;
    place_t p;
    for (int k = 0; k < count; k++) {
        if (acc_const(stack[k], &v) || is_addr(stack[k]) || stack[k]->n->opcode == PC_LCA) continue;
        if (!is_wide(stack[k])) return false;
        acc_place(stack[k], 0, &p);
        if (p.kind != PL_PTR || !is_wide_dp(p.base)) return false;
    }
    return true;
}

/* Does `x` compute without a call, without reading through a pointer, and
 * without reading the `bytes` direct-page bytes at `dst` (a local, or with
 * `param` a parameter)?  Then a store there may be made before it. */
static bool acc_blind_to(const ax_t *x, bool param, int32_t dst, int bytes) {
    place_t p;
    int op;
    if (!x) return true;
    op = x->n->opcode;
    if (op == PC_CUP || op == PC_CUI || op == PC_TBOX || op == PC_GSOS || is_joined(x))
        return false;
    if (op == PC_LOD || op == PC_LOP) {
        int32_t lo = x->n->q, w = width_of(x->n->optype);
        if ((op == PC_LOP) == param && lo < dst + bytes && dst < lo + (w ? w : 4))
            return false;
        return true;
    }
    if (op == PC_IND) {
        acc_place(x->l, (int)x->n->q, &p);
        if (p.kind == PL_PTR) return false;
        if (p.kind == PL_DP && p.param == param && p.off < dst + bytes &&
            dst < p.off + width_of(x->n->optype)) return false;
        return true;
    }
    return acc_blind_to(x->l, param, dst, bytes) && acc_blind_to(x->r, param, dst, bytes);
}

/* Is `x` a value of the width of type `t` (what a store of `t` takes)? */
static bool acc_fits(const ax_t *x, cg_type_t t) {
    switch (width_of(t)) {
    case 1:  return is_byte(x);
    case 2:  return is_value(x) || is_cond_val(x);
    case 4:  return is_wide_v(x);
    default: return false;
    }
}

/* log2 of an element size that is a power of two from 2 to 128; else 0. */
static int acc_shift_of(int size) {
    for (int k = 1; k <= 7; k++)
        if (size == (1 << k)) return k;
    return 0;
}

/* Is `term` the scaled index of a PC_PXA `x`, and is it scaled through a
 * scratch word (elements wider than 2 bytes, or an index that is a long)?
 * Ledger CG-acc-index. */
static bool acc_scaled_wide(const ax_t *x, const ax_t *term) {
    if (x->n->opcode != PC_PXA || term != x->r) return false;
    int shift = acc_shift_of((int)x->n->q);
    bool word = term->n->opcode == PC_CNV && is_word((cg_type_t)term->n->q);
    return shift > 1 || (shift == 1 && !word);
}

/* The owned runtime's routine for an operator: both operands are pushed (the
 * left one first) and the result replaces them.  NULL: not such an operator. */
static const char *acc_rt_name(int op) {
    switch (op) {
    case PC_MPI: return "~MUL16";
    case PC_UMI: return "~UMUL16";
    case PC_DVI: return "~DIV16";
    case PC_UDI: return "~UDIV16";
    case PC_MOD: return "~MOD16";
    case PC_UIM: return "~UMOD16";
    case PC_SHL: return "~SHL16";
    case PC_SHR: return "~LSHR16";
    case PC_ASR: return "~ASHR16";
    case PC_MPL: return "~MUL32";
    case PC_UML: return "~UMUL32";
    case PC_DVL: return "~DIV32";
    case PC_UDL: return cg_const_special32_allowed() ? "~UDIV32" : "~UDIV32C";
    case PC_MDL: return "~MOD32";
    case PC_ULM: return cg_const_special32_allowed() ? "~UMOD32" : "~UMOD32C";
    case PC_SLL: return "~SHL32";
    case PC_SLR: return "~LSHR32";
    case PC_SAR: return "~ASHR32";
    default:     return NULL;
    }
}

/* May these operands wait, unevaluated, while a `?:` above them runs?  Only
 * what nothing can change: constants and addresses. */
static bool acc_waiting(ax_t *const *stack, int count) {
    uint32_t v;
    for (int k = 0; k < count; k++) {
        const ax_t *x = stack[k];
        if (!acc_const(x, &v) && !is_addr(x) && x->n->opcode != PC_LCA &&
            !(!is_byte(x) && (x->n->opcode == PC_LOD || x->n->opcode == PC_LOP)))
            return false;
    }
    return true;
}

/* The frame placeholder at `p` in asm text: \001L<q>\001 (a local) or
 * \001P<q>\001 (a parameter).  Returns its length, or 0 when `p` is not one. */
static int acc_asm_ref(const char *p, char *kind, long *q) {
    char *end;
    if (p[0] != '\001' || (p[1] != 'L' && p[1] != 'P')) return 0;
    *kind = p[1];
    *q = strtol(p + 2, &end, 10);
    if (end == p + 2 || *end != '\001') return 0;
    return (int)(end + 1 - p);
}

/* Can this asm text be emitted here?  Every local it names must be one the
 * frame holds. */
static bool acc_asm_ok(const acc_t *a, const char *text) {
    char kind;
    long q;
    if (!text) return true;
    for (const char *p = text; *p; p++) {
        if (*p != '\001') continue;
        int len = acc_asm_ref(p, &kind, &q);
        if (!len || q < 0 || q > 0x7FF0) return false;
        if (kind == 'L' && acc_local(a, (int)q) < 0) return false;
        p += len - 1;
    }
    return true;
}

/* Rebuild the statements.  False: something is not covered. */
static bool acc_build(acc_t *a, const cg_ir_node_t *ir) {
    ax_t *stack[ACC_MAX_STACK];
    int sp = 0;
    bool live = true;           /* false after a return or jump, to the next label */
    bool seen_ent = false;
#define ACC_MAX_NEST 8
    int join_labels[ACC_MAX_NEST];  /* each pending `?:`: the label where its arms meet */
    int join_sps[ACC_MAX_NEST];     /* the operands waiting under it */
    bool join_wides[ACC_MAX_NEST];
    int jd = 0;                     /* pending `?:`s, the innermost last */
    const ax_t *joined = NULL;  /* the joined value, until a statement uses it */
    ax_t *sel = NULL;           /* a sparse switch's selector, kept in A */
    int drop_pop = 0;           /* a postfix ++/--'s discarded old value: the pop to skip */
#define ACC_MAX_DEFER 4
    as_t defer[ACC_MAX_DEFER];  /* stores waiting for their old value's statement */
    int ndefer = 0;

    for (const cg_ir_node_t *n = ir; n; n = n->next) {
        ax_t *x = NULL, *l = NULL, *r = NULL;
        as_t st;
        memset(&st, 0, sizeof(st));
        st.n = n;
        a->at = n;
        switch (n->opcode) {
        case PC_ENT:
            if (seen_ent || n->s || n->operand.long_val > 0) return false;
            seen_ent = true;
            continue;
        case DC_ENP:
            return sp == 0 && seen_ent && ndefer == 0;
        case DC_LAB:
            if (jd > 0 && sp == join_sps[jd - 1] + 1 && join_labels[jd - 1] == n->q &&
                (!joined || joined == stack[sp - 1]) && live &&
                is_wide_v(stack[sp - 1]) == join_wides[jd - 1] &&
                (is_value(stack[sp - 1]) || is_wide_v(stack[sp - 1])) &&
                a->join_count < ACC_MAX_JOINS) {
                /* The second arm of `?:`: its value into A (an inner `?:`'s
                 * joined value is there already), then the join. */
                as_t arm;
                cg_ir_node_t *jn = &a->joined[a->join_count++];
                memset(&arm, 0, sizeof(arm));
                arm.kind = AS_CALL;
                arm.n = n;
                arm.val = stack[sp - 1];
                if (a->stmt_count >= ACC_MAX_STMTS) return false;
                a->stmts[a->stmt_count++] = arm;
                memset(jn, 0, sizeof(*jn));
                jn->opcode = DC_LAB;
                jn->optype = join_wides[jd - 1] ? CG_TYPE_LONG : CG_TYPE_WORD;
                if (!(x = new_node(a, jn, NULL, NULL))) return false;
                stack[sp - 1] = x;
                joined = x;
                jd--;
                st.kind = AS_LABEL;
                break;
            }
            /* Between the arms of `?:` the operands pushed before it wait. */
            if (sp && !(jd > 0 && sp == join_sps[jd - 1] && n->q != join_labels[jd - 1]))
                return false;
            live = true;
            st.kind = AS_LABEL;
            /* A case of a sparse switch: the selector is dropped here. */
            if (sel && !sp && n->next && n->next->opcode == PC_POP && n->next->q == 2)
                stack[sp++] = sel;
            break;
        case PC_UJP:
            if (sp >= 1 && live && jd < ACC_MAX_NEST &&
                (!joined || joined == stack[sp - 1]) &&
                (jd == 0 || sp - 1 == join_sps[jd - 1]) &&
                (is_value(stack[sp - 1]) || is_wide_v(stack[sp - 1])) &&
                acc_waiting(stack, sp - 1)) {
                /* The first arm of `?:`: its value into A (an inner `?:`'s
                 * joined value is there already), then the jump. */
                as_t arm;
                memset(&arm, 0, sizeof(arm));
                arm.kind = AS_CALL;
                arm.n = n;
                arm.val = stack[sp - 1];
                if (a->stmt_count >= ACC_MAX_STMTS) return false;
                a->stmts[a->stmt_count++] = arm;
                join_labels[jd] = n->q;
                join_wides[jd] = is_wide_v(stack[sp - 1]);
                join_sps[jd++] = --sp;
                joined = NULL;
            } else if (sp) {
                return false;
            }
            st.kind = AS_JUMP;
            break;
        case PC_CUP: case PC_CUI: {
            /* PC_CUI: the pointer called through is on top of the arguments. */
            bool indirect = n->opcode == PC_CUI;
            int top = indirect ? sp - 1 : sp;
            int first = top, bytes = 0;
            bool inl = !indirect && n->r == 3;      /* inline(code, address) */
            bool pas = !indirect && n->r == 1;      /* pascal: the callee removes them */
            if ((n->r && !inl && !pas) || n->q < 0 ||
                (indirect ? top < 0 || !is_wide(stack[top]) : !inl && !n->str))
                return false;
            if (n->optype != CG_TYPE_VOID && !width_of(n->optype)) return false;
            while (bytes < n->q) {                  /* the arguments, from the top down */
                if (--first < 0) return false;
                if (is_value(stack[first]) || is_byte(stack[first]) ||
                    is_cond_val(stack[first])) bytes += 2;
                else if (is_wide_v(stack[first])) bytes += 4;
                else return false;
            }
            if (bytes != n->q) return false;
            if (!(x = new_node(a, n, NULL, indirect ? stack[top] : NULL))) return false;
            ax_t **link = &x->l;
            for (int k = first; k < top; k++) {     /* in the order pushed */
                *link = stack[k];
                link = &stack[k]->sib;
            }
            sp = first;
            if (inl && n->optype != CG_TYPE_VOID) {
                /* Its result space was reserved below the arguments. */
                if (sp < 1 || stack[sp - 1]->n->opcode != PC_TRSV ||
                    stack[sp - 1]->n->q != (is_wide_t(n->optype) ? 2 : 1)) return false;
                sp--;
            }
            if (n->optype != CG_TYPE_VOID) {
                stack[sp++] = x;
                continue;
            }
            if (sp) return false;
            st.val = x;
            st.kind = AS_CALL;
            break;
        }
        case PC_DUP: {
            cg_ir_node_t *jn;
            if (sp < 1) return false;
            l = stack[sp - 1];
            if (sel && l == sel) {              /* the next case */
                if (sp != 1) return false;
                stack[sp++] = sel;
                continue;
            }
            /* A sparse switch: its selector into A, where it stays. */
            if (sp != 1 || !live || joined || jd > 0 || !is_value(l) ||
                a->join_count >= ACC_MAX_JOINS) return false;
            jn = &a->joined[a->join_count++];
            memset(jn, 0, sizeof(*jn));
            jn->opcode = DC_LAB;
            jn->optype = CG_TYPE_WORD;
            if (!(sel = new_node(a, jn, NULL, NULL))) return false;
            st.val = l;
            st.kind = AS_CALL;
            stack[0] = sel;
            stack[1] = sel;
            sp = 2;
            break;
        }
        case PC_XJP: {
            /* The table's labels follow: one DC_LAB per value in the range. */
            long range = (long)n->r - (long)n->q + 1;
            if (sp != 1 || !is_value(stack[0]) || range < 1 || range > 1024) return false;
            st.val = stack[0];
            sp = 0;
            st.kind = AS_SWITCH;
            for (long i = 0; i < range; i++) {
                if (!n->next || n->next->opcode != DC_LAB) return false;
                n = n->next;
            }
            break;
        }
        case PC_ASM:
            if (sp || !acc_asm_ok(a, n->str)) return false;
            st.kind = AS_ASM;
            break;
        case PC_TRSV:
            /* Result space of an inline call: a marker until the call. */
            if (n->q < 1 || n->q > 2 || sp >= ACC_MAX_STACK ||
                !(x = new_node(a, n, NULL, NULL))) return false;
            stack[sp++] = x;
            continue;
        case PC_TBOX: {
            /* The arguments were pushed last first: the leftmost is on top. */
            const char *kinds = n->str ? n->str : "";
            int np = (int)strlen(kinds);
            if (!n->operand.long_val || sp < np) return false;      /* MPW's form only */
            if (!(n->r == 0 && n->optype == CG_TYPE_VOID) && !(n->r == 1 && is_word(n->optype)) &&
                !(n->r == 2 && is_wide_t(n->optype))) return false;
            if (!(x = new_node(a, n, NULL, NULL))) return false;
            ax_t **link = &x->l;
            for (int i = 0; i < np; i++) {          /* left to right */
                ax_t *arg = stack[sp - 1 - i];
                if (kinds[i] == 'l' ? !is_wide_v(arg) : !is_value(arg)) return false;
                *link = arg;
                link = &arg->sib;
            }
            sp -= np;
            if (n->optype != CG_TYPE_VOID) {
                stack[sp++] = x;
                continue;
            }
            if (sp) return false;
            st.val = x;
            st.kind = AS_CALL;
            break;
        }
        case PC_GSOS:
            /* One argument: the pointer to the parameter block. */
            if (!n->s || n->r != 4 || sp < 1 || !is_wide_v(stack[sp - 1])) return false;
            if (n->optype != CG_TYPE_VOID && !is_word(n->optype)) return false;
            if (!(x = new_node(a, n, stack[sp - 1], NULL))) return false;
            if (n->optype != CG_TYPE_VOID) {
                stack[sp - 1] = x;
                continue;
            }
            if (--sp) return false;
            st.val = x;
            st.kind = AS_CALL;
            break;
        case PC_POP:
            if (drop_pop && sp == 0 && n->q == drop_pop) {
                drop_pop = 0;           /* the old value was never loaded */
                continue;
            }
            if (sel && sp == 1 && stack[0] == sel && n->q == 2) {
                sp = 0;                 /* the selector: nothing to pull */
                continue;
            }
            if (sp != 1) return false;
            if (!(n->q == 2 && is_value(stack[0])) && !(n->q == 4 && is_wide(stack[0])))
                return false;
            st.val = stack[0];
            sp = 0;
            st.kind = AS_CALL;
            break;
        case PC_FJP: case PC_TJP:
            if (sel && sp == 2 && stack[0] == sel) {
                /* A case of a sparse switch: the selector against a constant. */
                uint32_t v;
                x = stack[1];
                if (n->opcode != PC_TJP || x->n->opcode != PC_EQU || x->l != sel ||
                    !acc_const(x->r, &v)) return false;
                st.val = x;
                sp = 1;
                st.kind = AS_CJUMP;
                break;
            }
            /* Operands pushed before a `?:` wait under its condition. */
            if (sp < 1 || !acc_waiting(stack, sp - 1)) return false;
            st.val = stack[--sp];
            if (!is_cond(st.val) && !is_value(st.val) && !is_wide_v(st.val) && !is_byte(st.val))
                return false;
            st.kind = AS_CJUMP;
            break;
        case PC_NOT:
            if (sp < 1) return false;
            l = stack[sp - 1];
            if (!is_value(l) && !is_wide_v(l) && !is_byte(l) && !is_compare(l->n->opcode))
                return false;
            if (!(x = new_node(a, n, l, NULL))) return false;
            stack[sp - 1] = x;
            continue;
        case PC_EQU: case PC_NEQ: case PC_LES: case PC_LEQ: case PC_GRT: case PC_GEQ:
            if (sp < 2) return false;
            r = stack[--sp];
            l = stack[sp - 1];
            if (is_word(n->optype)) {
                if (!is_value(l) || !is_value(r)) return false;
            } else {
                if (!is_wide_t(n->optype) || !is_wide_v(l) || !is_wide_v(r)) return false;
            }
            if (!(x = new_node(a, n, l, r))) return false;
            stack[sp - 1] = x;
            continue;
        case PC_ADL: case PC_SBL: case PC_PXA: {
            /* A long and a constant below 65536. */
            uint32_t v;
            if (!is_wide_t(n->optype) || sp < 2) return false;
            r = stack[--sp];
            l = stack[sp - 1];
            if (!acc_const(r, &v)) {
                /* Two longs.  An index of larger elements must be a word
                 * widened, and is scaled as a word. */
                if (!is_wide_v(l) || !is_wide(r)) return false;
                /* CG-acc-index: a long index too, scaled as a long. */
                if (n->opcode == PC_PXA && n->q != 1 && acc_shift_of(n->q) == 0)
                    return false;
                if (!(x = new_node(a, n, l, r))) return false;
                stack[sp - 1] = x;
                continue;
            }
            if (!is_wide(l) && !(n->opcode == PC_PXA && is_addr(l))) return false;
            if (n->opcode == PC_PXA) {
                if (n->q < 1 || n->q > 0xFFFF || v > 0xFFFF) return false;
                v *= (uint32_t)n->q;
            }
            if (v > 0xFFFF || !(x = new_node(a, n, l, r))) return false;
            if (is_addr(x) && !acc_place_ok(a, x, 0, 1)) return false;
            stack[sp - 1] = x;
            continue;
        }
        case PC_LNM:
            continue;               /* a line-number marker: no code */
        case PC_LDC: case PC_LOD: case PC_LOP: case PC_LDO:
            if (!is_word(n->optype) && !is_wide_t(n->optype) &&
                !(is_byte_t(n->optype) && n->opcode != PC_LDC)) return false;
            if (n->opcode == PC_LOD && acc_local(a, n->q) < 0) return false;
            if (n->opcode == PC_LOD && is_wide_t(n->optype) && acc_local(a, n->q + 2) < 0)
                return false;
            if (n->opcode == PC_LDO && n->q) return false;
            if (sp >= ACC_MAX_STACK || !(x = new_node(a, n, NULL, NULL))) return false;
            stack[sp++] = x;
            continue;
        case PC_LCA:
            if (!is_wide_t(n->optype)) return false;
            if (sp >= ACC_MAX_STACK || !(x = new_node(a, n, NULL, NULL))) return false;
            stack[sp++] = x;
            continue;
        case PC_LLA:
            if (acc_slot(a, n->q) < 0) return false;
            /* fall through */
        case PC_LAO: case PC_LAP:
            if (sp >= ACC_MAX_STACK || !(x = new_node(a, n, NULL, NULL))) return false;
            stack[sp++] = x;
            continue;
        case PC_CNV: {
            cg_type_t from = (cg_type_t)n->q, to = (cg_type_t)n->r;
            if (sp < 1) return false;
            l = stack[sp - 1];
            int wf = width_of(from), wt = width_of(to);
            int wl = is_byte(l) ? 1 : is_value(l) || is_cond_val(l) ? 2 : is_wide_v(l) ? 4 : 0;
            if (!wf || !wt || wl != wf) return false;
            if (wf == wt) continue;                     /* the same bytes */
            if (width_of(n->optype) != wt) return false;
            if (!(x = new_node(a, n, l, NULL))) return false;
            stack[sp - 1] = x;
            continue;
        }
        case PC_INC: case PC_DEC:
            if (sp < 1 || n->q < 1 || n->q > 0x7FFF) return false;
            l = stack[sp - 1];
            if (is_byte_t(n->optype) ? !(is_byte(l) && n->q == 1) :
                is_word(n->optype) ? !is_value(l) : !(is_wide_t(n->optype) && is_wide(l)))
                return false;
            if (!(x = new_node(a, n, l, NULL))) return false;
            stack[sp - 1] = x;
            continue;
        case PC_NGI:
            if (!is_word(n->optype) || sp < 1) return false;
            l = stack[sp - 1];
            if (!is_value(l) || !(x = new_node(a, n, l, NULL))) return false;
            stack[sp - 1] = x;
            continue;
        case PC_IND: {
            int bytes = width_of(n->optype);
            if (sp < 1 || !bytes || n->q < 0) return false;
            l = stack[sp - 1];
            if (!acc_place_ok(a, l, (int)n->q, bytes)) return false;
            if (!(x = new_node(a, n, l, NULL))) return false;
            stack[sp - 1] = x;
            continue;
        }
        case PC_BNT:
            if (!is_word(n->optype) || sp < 1) return false;
            l = stack[sp - 1];
            if (!is_value(l) || !(x = new_node(a, n, l, NULL))) return false;
            stack[sp - 1] = x;
            continue;
        case PC_BTL: case PC_NGL:
            if (!is_wide_t(n->optype) || sp < 1) return false;
            l = stack[sp - 1];
            if (!is_wide(l) || !(x = new_node(a, n, l, NULL))) return false;
            stack[sp - 1] = x;
            continue;
        case PC_MPL: case PC_UML: case PC_DVL: case PC_UDL: case PC_MDL: case PC_ULM:
        case PC_SLL: case PC_SLR: case PC_SAR:
        case PC_BNL: case PC_BOL: case PC_BXL:
            if (!is_wide_t(n->optype) || sp < 2) return false;
            r = stack[--sp];
            l = stack[sp - 1];
            if (!is_wide_v(l) || !is_wide_v(r)) return false;
            if (!(x = acc_fold_wide(a, n, l, r)) && !(x = new_node(a, n, l, r))) return false;
            stack[sp - 1] = x;
            continue;
        case PC_MPI: case PC_UMI: case PC_DVI: case PC_UDI: case PC_MOD: case PC_UIM:
        case PC_SHL: case PC_SHR: case PC_ASR:
        case PC_BIO: case PC_BAD: case PC_BXR:
            if (!is_word(n->optype) || sp < 2) return false;
            r = stack[--sp];
            l = stack[sp - 1];
            /* Ledger CG-acc-condbit: | & ^ take a comparison's 0 or 1 too
             * (NuMustang checksum.c: `((c & 0x10000) != 0) ^ (... != 0)`). */
            if (n->opcode == PC_BIO || n->opcode == PC_BAD || n->opcode == PC_BXR) {
                if (!(is_value(l) || is_cond_val(l)) || !(is_value(r) || is_cond_val(r)))
                    return false;
            } else if (!acc_arith_operand(l) || !acc_arith_operand(r)) {
                return false;
            }
            if (!(x = acc_fold(a, n, l, r)) && !(x = new_node(a, n, l, r))) return false;
            stack[sp - 1] = x;
            continue;
        case PC_ADI: case PC_SBI:
            if (sp < 2) return false;
            r = stack[--sp];
            l = stack[sp - 1];
            if (n->opcode == PC_ADI && (is_addr(l) || is_wide(l))) {
                /* An address or a pointer, and a constant displacement. */
                uint32_t v;
                if (!acc_const(r, &v) || v > 0x7FFF) return false;
                if (is_wide(l) && !is_wide_t(n->optype)) {
                    /* A pointer and a field offset, typed as a word: a pointer. */
                    cg_ir_node_t *copy;
                    if (a->retyped_count >= ACC_MAX_RETYPED) return false;
                    copy = &a->retyped[a->retyped_count++];
                    *copy = *n;
                    copy->optype = CG_TYPE_POINTER;
                    if (!(x = new_node(a, copy, l, r))) return false;
                    stack[sp - 1] = x;
                    continue;
                }
            } else if (!is_word(n->optype) || !acc_arith_operand(l) ||
                       !acc_arith_operand(r)) {
                return false;
            } else if ((x = acc_fold(a, n, l, r))) {
                stack[sp - 1] = x;
                continue;
            }
            if (!(x = new_node(a, n, l, r))) return false;
            /* A displaced address must still be inside its local. */
            if (is_addr(x) && !acc_place_ok(a, x, 0, 1)) return false;
            stack[sp - 1] = x;
            continue;
        case PC_STO:
            /* A postfix ++/-- whose old value is popped unused: the plain load
             * waiting below the store need not be made. */
            if (sp == 3 && !drop_pop && n->next && n->next->opcode == PC_POP &&
                (stack[0]->n->opcode == PC_LOD || stack[0]->n->opcode == PC_LOP) &&
                ((n->next->q == 2 && is_value(stack[0])) ||
                 (n->next->q == 4 && is_wide(stack[0])))) {
                drop_pop = (int)n->next->q;
                stack[0] = stack[1];
                stack[1] = stack[2];
                sp = 2;
            }
            if (sp > 2 && !acc_waiting_dst(stack, sp - 2)) {
                /* A store inside an expression: made first, when nothing
                 * waiting below it can see it. */
                place_t pd;
                bool blind = true;
                acc_place(stack[sp - 2], 0, &pd);
                if (!is_addr(stack[sp - 2]) || pd.kind != PL_DP) return false;
                for (int k = 0; k < sp - 2 && blind; k++)
                    blind = acc_blind_to(stack[k], pd.param, pd.off, width_of(n->optype));
                if (!blind) return false;
                st.val = stack[sp - 1];
                st.dst = stack[sp - 2];
                sp -= 2;
                if (!acc_fits(st.val, n->optype)) return false;
                if (!acc_place_ok(a, st.dst, 0, width_of(n->optype))) return false;
                if (!acc_blind_to(st.val, pd.param, -0x10000, 0)) return false;
                st.kind = AS_STORE;
                break;
            }
            /* Destinations of an enclosing assignment (`a = b = v`) wait below. */
            if (sp < 2 || !acc_waiting_dst(stack, sp - 2)) return false;
            st.val = stack[sp - 1];
            st.dst = stack[sp - 2];
            sp -= 2;
            if (!acc_fits(st.val, n->optype)) return false;
            if (!acc_place_ok(a, st.dst, 0, width_of(n->optype))) return false;
            st.kind = AS_STORE;
            /* Ledger CG-acc-default.  A value waiting below that reads the
             * place stored here is the OLD value (`*to++ = *from++`: the old
             * `to` is the enclosing store's destination).  It is evaluated
             * when its statement runs, after this store, so this store waits:
             * it is made just after that statement (value harness
             * cc18_switch_labels, Duff's device). */
            if (sp > 0 && is_addr(st.dst)) {
                place_t pd;
                bool blind = true;
                acc_place(st.dst, 0, &pd);
                for (int k = 0; k < sp && blind; k++)
                    blind = pd.kind != PL_DP ||
                            acc_blind_to(stack[k], pd.param, pd.off, width_of(n->optype));
                if (!blind) {
                    if (joined || ndefer >= ACC_MAX_DEFER) return false;
                    defer[ndefer++] = st;
                    continue;
                }
            }
            break;
        case PC_STR: case PC_SRO:
            if (sp != 1) return false;
            if (n->opcode == PC_STR && acc_local(a, n->q) < 0) return false;
            if (n->opcode == PC_STR && is_wide_t(n->optype) && acc_local(a, n->q + 2) < 0)
                return false;
            st.val = stack[0];
            sp = 0;
            if (!acc_fits(st.val, n->optype)) return false;
            st.kind = AS_STORE;
            break;
        case PC_RET:
            if (n->r) return false;             /* __saveds */
            if (n->s && n->q > 0) {             /* pascal: the callee removes its arguments */
                if (n->q > 0xF0 || (a->pascal && a->pascal != n->q)) return false;
                a->pascal = (int)n->q;
            }
            if (!live) {                        /* the front end's unreachable `return 0` */
                sp = 0;
                continue;
            }
            if (n->optype == CG_TYPE_VOID) {
                if (sp) return false;
            } else {
                uint32_t v;
                if (sp != 1) return false;
                st.val = stack[0];
                sp = 0;
                /* Ledger CG-acc-retzero.  The front end closes a function
                 * whose every branch returns with `return 0`, a word constant
                 * whatever the function's type; for a char function 0 is a
                 * char too (ASPCalls.c's cFIListSessions). */
                if (!acc_fits(st.val, n->optype) &&
                    !(width_of(n->optype) == 1 && acc_const(st.val, &v) && v == 0))
                    return false;
            }
            st.kind = AS_RET;
            break;
        default:
            return false;
        }
        /* A joined value must be the first thing its statement evaluates. */
        if (joined && st.kind != AS_LABEL) {
            place_t p;
            if (!st.val || !acc_spine(st.val, joined)) return false;
            if (st.kind == AS_STORE && st.dst) {
                acc_place(st.dst, 0, &p);
                if (p.kind == PL_PTR && (!is_wide_dp(p.base) || acc_uses(st.dst, joined)))
                    return false;
            }
            joined = NULL;
        }
        /* A statement.  Code after a return or jump is unreachable until a label. */
        if (live) {
            if (a->stmt_count >= ACC_MAX_STMTS) return false;
            a->stmts[a->stmt_count++] = st;
        }
        /* The stores that waited for their old values' statement follow it,
         * when it is the whole expression's, and a store or a call: after a
         * branch or a return they might not be made. */
        if (ndefer > 0 && sp == 0) {
            if (st.kind != AS_STORE && st.kind != AS_CALL) return false;
            for (int k = 0; k < ndefer && live; k++) {
                if (a->stmt_count >= ACC_MAX_STMTS) return false;
                a->stmts[a->stmt_count++] = defer[k];
            }
            ndefer = 0;
        }
        if (st.kind == AS_RET || st.kind == AS_JUMP || st.kind == AS_SWITCH) live = false;
    }
    return false;               /* no DC_ENP */
}

static int acc_temps(const ax_t *x, int depth);

/* The operands of a long + or - of two longs, in the order evaluated (the
 * right one first, into scratch, unless it is in the direct page).  A sum
 * puts an operand that is in the direct page on the right; failing that, the
 * operand that needs more scratch, so that its scratch is free again before
 * the other is evaluated. */
static bool acc_load_place(const ax_t *x, place_t *p);
static void acc_wide_sides(const ax_t *x, const ax_t **l, const ax_t **r);
static bool acc_flags_stale(const ax_t *x);

/* Ledger CG-acc-sumglobal.  A long global, or a long field of one: a sum adds
 * it from where it is, as one in the direct page. */
static bool acc_wide_global(const ax_t *x, place_t *p) {
    if (!is_wide_v(x) || (x->n->opcode != PC_LDO && x->n->opcode != PC_IND)) return false;
    return acc_load_place(x, p) && p->kind == PL_GLOBAL;
}

/* The operands of a long + or - of two longs (PC_ADL, PC_SBL), in the order
 * evaluated: as acc_wide_sides, then a global goes right of a sum unless the
 * right one is in the direct page. */
static void acc_sum_sides(const ax_t *x, const ax_t **l, const ax_t **r) {
    place_t p;
    acc_wide_sides(x, l, r);
    if (x->n->opcode == PC_PXA || acc_subtracts(x) || is_wide_dp(*r) ||
        acc_wide_global(*r, &p) || !acc_wide_global(*l, &p)) return;
    const ax_t *t = *l;
    *l = *r;
    *r = t;
}

static void acc_wide_sides(const ax_t *x, const ax_t **l, const ax_t **r) {
    bool swap = false;
    if (!acc_subtracts(x) && !is_wide_dp(x->r)) {
        if (is_wide_dp(x->l)) swap = true;
        else if (acc_temps(x->l, 0) > acc_temps(x->r, 0)) swap = true;
    }
    *l = swap ? x->r : x->l;
    *r = swap ? x->l : x->r;
}

/* The operands of a long and/or/xor: a constant goes right; else as a sum. */
static void acc_logic_sides(const ax_t *x, const ax_t **l, const ax_t **r) {
    uint32_t v;
    if (acc_const(x->r, &v)) {
        *l = x->l;
        *r = x->r;
    } else if (acc_const(x->l, &v)) {
        *l = x->r;
        *r = x->l;
    } else {
        acc_wide_sides(x, l, r);
    }
}

static int acc_wide_inline_temps(const ax_t *x, const ax_t **out_l);

static int acc_binary_word_mul_bytes(uint16_t u16) {
    int top = 15, bytes = 2;
    while (top > 0 && ((u16 >> top) & 1u) == 0u) top--;
    for (int b = top - 1; b >= 0; b--) {
        bytes += 1;
        if ((u16 >> b) & 1u) bytes += 3;
    }
    return bytes;
}
static int acc_binary_long_mul_bytes(uint32_t v) {
    int top = 31, bytes = 11;
    while (top > 0 && ((v >> top) & 1u) == 0u) top--;
    for (int b = top - 1; b >= 0; b--) {
        bytes += 3;
        if ((v >> b) & 1u) bytes += 11;
    }
    return bytes;
}

static int acc_word_inline_temps(const ax_t *x, const ax_t **out_l);
static int acc_temps_of(const ax_t *x, int depth);

/* Temporaries an expression needs, evaluated from temporary `depth` up.  A
 * comparison that tests a long (as a value) uses the scratch word at `depth`. */
static int acc_temps(const ax_t *x, int depth) {
    int t = acc_temps_of(x, depth);
    if (is_cond(x) && acc_cond_wide(x) && t < depth + 1) t = depth + 1;
    return t;
}

static int acc_temps_of(const ax_t *x, int depth) {
    const ax_t *l, *r;
    if (is_simple(x) || is_addr(x) || is_joined(x)) return depth;
    if (x->n->opcode == PC_IND) {
        /* A pointer that is not in the direct page is copied to two scratch words. */
        place_t p;
        acc_place(x->l, (int)x->n->q, &p);
        if (p.kind != PL_PTR || is_wide_dp(p.base)) return depth;
        int t = acc_temps(p.base, depth);
        return t > depth + 2 ? t : depth + 2;
    }
    if (x->n->opcode == PC_ADI && is_wide(x)) return acc_temps(x->l, depth);
    if (x->n->opcode == PC_CUP || x->n->opcode == PC_TBOX || x->n->opcode == PC_GSOS ||
        x->n->opcode == PC_CUI) {
        int most = depth;
        for (const ax_t *arg = x->l; arg; arg = arg->sib) {
            int t = acc_temps(arg, depth);
            if (t > most) most = t;
        }
        if (x->n->opcode == PC_CUI) {
            int t = acc_temps(x->r, depth);
            if (t > most) most = t;
        }
        return most;
    }
    switch (x->n->opcode) {
    case PC_ADL: case PC_SBL: case PC_PXA: {
        uint32_t v;
        if (acc_const(x->r, &v)) return acc_temps(x->l, depth);
        /* Two longs: the right one is addressed, or kept in two scratch words.
         * A scaled index shifts its high word through one more (CG-acc-index).
         * A global is added from where it is (CG-acc-sumglobal). */
        place_t gp;
        acc_sum_sides(x, &l, &r);
        if (x->n->opcode != PC_PXA && acc_wide_global(r, &gp)) return acc_temps(l, depth);
        if (is_wide_dp(r) && !acc_scaled_wide(x, r)) {
            int t = acc_temps(l, depth);
            return acc_scaled_wide(x, l) && t < depth + 1 ? depth + 1 : t;
        }
        int right = acc_temps(r, depth);
        int left = acc_temps(l, depth + 2);
        if (acc_scaled_wide(x, r) && right < depth + 1) right = depth + 1;
        if (acc_scaled_wide(x, l) && left < depth + 3) left = depth + 3;
        return right > left ? right : left;
    }
    case PC_BNL: case PC_BOL: case PC_BXL: {
        uint32_t v;
        acc_logic_sides(x, &l, &r);
        if (acc_const(r, &v) || is_wide_dp(r)) return acc_temps(l, depth);
        int right = acc_temps(r, depth);
        int left = acc_temps(l, depth + 2);
        return right > left ? right : left;
    }
    case PC_NGI: case PC_NOT: case PC_CNV: case PC_INC: case PC_DEC:
    case PC_BNT: case PC_BTL: case PC_NGL:
        return acc_temps(x->l, depth);
    case PC_LDC: case PC_LOD: case PC_LOP: case PC_LDO: case PC_LCA:    /* a long */
        return depth;
    default:
        break;
    }
    if (is_compare(x->n->opcode) && is_wide_t(x->n->optype)) {
        uint32_t v;
        if (acc_cmp_zero(x)) return acc_temps(x->l, depth);
        acc_long_cmp_sides(x, &l, &r);
        if (acc_const(r, &v) || is_wide_dp(r)) return acc_temps(l, depth);
        int right = acc_temps(r, depth);
        int left = acc_temps(l, depth + 2);
        return right > left ? right : left;
    }
    if (acc_rt_name(x->n->opcode)) {            /* each operand is pushed in turn */
        const ax_t *il = NULL;
        int need = acc_wide_inline_temps(x, &il);
        if (need < 0) need = acc_word_inline_temps(x, &il);
        if (need >= 0) {
            int tl = acc_temps(il, depth);
            int tn = depth + need;
            return tl > tn ? tl : tn;
        }
        int tl = acc_temps(x->l, depth), tr = acc_temps(x->r, depth);
        return tl > tr ? tl : tr;
    }
    acc_sides(x, &l, &r);
    if (is_simple(r)) return acc_temps(l, depth);
    int right = acc_temps(r, depth);
    int left = acc_temps(l, depth + 1);
    return right > left ? right : left;
}

static int dp_local(const acc_t *a, int q) {
    return 0xFB - a->args - a->frame + 1 + acc_local(a, q);
}

static int dp_param(const acc_t *a, int q) {
    return 0x101 - a->args + q;
}

static int dp_temp(const acc_t *a, int depth) {
    return 0xFB - a->args - a->frame + 1 + a->user + a->fb + 2 * depth;
}

static void acc_direct(cg_emitter_t *e, const char *mn, int off) {
    char buf[32];
    snprintf(buf, sizeof(buf), "        %s $%02X", mn, (unsigned)off);
    cg_emit_raw(e, buf);
}

/* `mn` with a simple operand. */
static void acc_operand(cg_emitter_t *e, const acc_t *a, const char *mn, const ax_t *x) {
    const cg_ir_node_t *n = x->n;
    switch (n->opcode) {
    case PC_LDC:
        cg_emit_immediate(e, mn, (int32_t)((unsigned)n->operand.word_val & 0xFFFFu));
        break;
    case PC_LOD:
        acc_direct(e, mn, dp_local(a, n->q));
        break;
    case PC_LOP:
        acc_direct(e, mn, dp_param(a, n->q));
        break;
    default:
        /* PC_LDO: a __far global far (CG-acc-far); under the MPW shape the
         * unit's own data far, as Apple's (CG-acc-9); every other global
         * absolute, in the data bank (CG-acc-near: the idealized ABI). */
        if (n->s) cg_emit_absolute_far(e, mn, n->str);
        else if (acc_near(n->str)) cg_emit_absolute(e, mn, n->str);
        else if (acc_mpw && acc_defined(n->str)) cg_emit_absolute_far(e, mn, n->str);
        else cg_emit_absolute(e, mn, n->str);
        break;
    }
}

static void acc_eval(cg_emitter_t *e, const acc_t *a, const ax_t *x, int depth);

/* A binary node: the left operand in A, then `carry` (if any) and `op` with
 * the right operand, which goes through a temporary when it is not simple. */
static void acc_binary(cg_emitter_t *e, const acc_t *a, const ax_t *x,
                       const char *carry, const char *op, int depth) {
    const ax_t *l, *r;
    uint32_t v;
    acc_sides(x, &l, &r);
    if (is_simple(r)) {
        acc_eval(e, a, l, depth);
        /* Ledger CG-acc-inca.  A word plus or minus 1 or 2: INC A / DEC A
         * (1 byte, 2 cycles each) for CLC / ADC # (4 bytes, 5 cycles).  N and
         * Z are the same; the carry, which no word sum leaves for a reader,
         * is not.  MPW IIGS C's sequence under --shape=mpw. */
        if (!acc_mpw && carry && acc_const(r, &v) &&
            ((!strcmp(op, "ADC") && !strcmp(carry, "CLC")) ||
             (!strcmp(op, "SBC") && !strcmp(carry, "SEC")))) {
            uint16_t d = (uint16_t)(!strcmp(op, "ADC") ? v : 0u - v);
            if (d == 1 || d == 2 || d == 0xFFFF || d == 0xFFFE) {
                bool up = d <= 2;
                for (int k = up ? d : 0x10000 - d; k > 0; k--)
                    cg_emit_raw(e, up ? "        INC A" : "        DEC A");
                return;
            }
        }
        if (carry) cg_emit_implied(e, carry);
        acc_operand(e, a, op, r);
    } else {
        acc_eval(e, a, r, depth);
        acc_direct(e, "STA", dp_temp(a, depth));
        acc_eval(e, a, l, depth + 1);
        if (carry) cg_emit_implied(e, carry);
        acc_direct(e, op, dp_temp(a, depth));
    }
}

static int acc_label_seq;       /* labels of this generator's own, per output */

/* The direct-page offset of a local or parameter load. */
static int dp_of(const acc_t *a, const cg_ir_node_t *n) {
    /* Address nodes (PC_LLA / PC_LAP) name the same slots as the loads, so
     * the alias checks see a parameter's address as that parameter. */
    return (n->opcode == PC_LOP || n->opcode == PC_LAP)
        ? dp_param(a, n->q) : dp_local(a, n->q);
}

/* `branch` over the one-byte instruction `fix`. */
static void acc_skip(cg_emitter_t *e, const char *branch, const char *fix) {
    char buf[48];
    int id = acc_label_seq++;
    snprintf(buf, sizeof(buf), "        %s _ACV%d", branch, id);
    cg_emit_raw(e, buf);
    cg_emit_implied(e, fix);
    snprintf(buf, sizeof(buf), "_ACV%d", id);
    cg_emit_raw(e, buf);
}

/* Ledger CG-acc-sumstore.  A long sum, difference or bitwise operation that
 * is only stored: the low word goes to the destination before the high word
 * is made, `op lo / STA d / TXA / op hi / STA d+2`, with no TAY ... TYA (three
 * bytes, six cycles) or PHA ... PLA (three bytes, eleven).  acc_store sets
 * the destination for the one node it stores; the node's high word looks for
 * it.  Not where the low word's store would write the high operand word (a
 * union), and not under --shape=mpw. */
typedef struct {
    const ax_t *x;              /* the stored node */
    bool dp;                    /* a local or parameter at `off`, or a global */
    int off;
    const char *name;
    int goff;
    bool far;
    bool done;                  /* the node stored itself */
} acc_sumdest_t;
static acc_sumdest_t acc_sd;

enum { HI_DP, HI_GLOBAL, HI_IMM };
static void acc_global(cg_emitter_t *e, const char *mn, const char *name, int off, bool force);

/* `op` on the high word, the low word's result in A and the left high word
 * in X: from the direct page at `dpoff`, the global `gname`+`goff`, or the
 * immediate `imm`.  To A and X, or straight to x's waiting destination. */
static void acc_wide_hi(cg_emitter_t *e, const ax_t *x, const char *op, int kind,
                        int dpoff, const char *gname, int goff, bool gfar, uint32_t imm) {
    const acc_sumdest_t *d = &acc_sd;
    bool fuse = d->x == x && !acc_mpw;
    if (fuse && kind == HI_DP && d->dp)
        fuse = !(d->off < dpoff + 2 && dpoff < d->off + 2);
    if (fuse && kind == HI_GLOBAL && !d->dp)
        fuse = !(strcmp(gname, d->name) == 0 && d->goff < goff + 2 && goff < d->goff + 2);
    if (fuse) {
        if (d->dp) acc_direct(e, "STA", d->off);
        else acc_global(e, "STA", d->name, d->goff, d->far);
    } else {
        cg_emit_implied(e, kind == HI_IMM ? "PHA" : "TAY");
    }
    cg_emit_implied(e, "TXA");
    if (kind == HI_DP) acc_direct(e, op, dpoff);
    else if (kind == HI_GLOBAL) acc_global(e, op, gname, goff, gfar);
    else cg_emit_immediate(e, op, (int32_t)imm);
    if (fuse) {
        if (d->dp) acc_direct(e, "STA", d->off + 2);
        else acc_global(e, "STA", d->name, d->goff + 2, d->far);
        acc_sd.done = true;
        return;
    }
    cg_emit_implied(e, "TAX");
    cg_emit_implied(e, kind == HI_IMM ? "PLA" : "TYA");
}

/* Ledger CG-acc-sumspill.  The destination of the node `x` while it is made:
 * the direct-page words at `off` (a scratch temp a long is spilled to), or
 * the store's destination `d`.  The one before is returned, to be put back by
 * acc_sd_end, so a nested spill does not take an outer store's place. */
static acc_sumdest_t acc_sd_begin(acc_sumdest_t d) {
    acc_sumdest_t saved = acc_sd;
    acc_sd = d;
    return saved;
}

static acc_sumdest_t acc_sd_dp(const ax_t *x, int off) {
    return acc_sd_begin((acc_sumdest_t){ x, true, off, NULL, 0, false, false });
}

/* Whether the node stored itself; the destination before it is back. */
static bool acc_sd_end(acc_sumdest_t saved) {
    bool done = acc_sd.done;
    acc_sd = saved;
    return done;
}

/* Ledger CG-acc-inca.  Is a long in A and X plus `k` (`add`) or minus it the
 * INC A form: plus 1 outside --shape=mpw. */
static bool acc_wide_inca(bool add, uint32_t k) {
    return !acc_mpw && add && k == 1;
}

/* A long in A and X plus or minus the constant `k`.  Plus 1 (CG-acc-inca):
 * INC A / BNE / INX -- the low word carries exactly when it wraps to 0 --
 * for CLC / ADC #1 / BCC / INX, three bytes and three cycles less. */
static void acc_wide_addk(cg_emitter_t *e, bool add, uint32_t k) {
    if (acc_wide_inca(add, k)) {
        cg_emit_raw(e, "        INC A");
        acc_skip(e, "BNE", "INX");
        return;
    }
    cg_emit_implied(e, add ? "CLC" : "SEC");
    cg_emit_immediate(e, add ? "ADC" : "SBC", (int32_t)k);
    acc_skip(e, add ? "BCC" : "BCS", add ? "INX" : "DEX");
}

static void acc_eval_wide(cg_emitter_t *e, const acc_t *a, const ax_t *x, int depth);
static void acc_widen_byte(cg_emitter_t *e, const acc_t *a, const ax_t *x, cg_type_t from,
                           int depth);
static void acc_eval(cg_emitter_t *e, const acc_t *a, const ax_t *x, int depth);

static int place_dp(const acc_t *a, const place_t *p) {
    return p->param ? dp_param(a, p->off) : dp_local(a, p->off);
}

/* `mn` on a global, `off` bytes in: far when it is __far (`force`, CG-acc-far),
 * or under the MPW shape when the unit defines it (Apple's rule); otherwise
 * absolute (CG-acc-near). */
static void acc_global(cg_emitter_t *e, const char *mn, const char *name, int off, bool force) {
    char buf[300];
    bool far = force || (acc_mpw && acc_defined(name) && !acc_near(name));
    if (off) {
        snprintf(buf, sizeof(buf), "%s+%d", name, off);
        name = buf;
    }
    if (far) cg_emit_absolute_far(e, mn, name);
    else cg_emit_absolute(e, mn, name);
}

/* `mn` through the direct-page pointer at `zp`, `off` bytes on. */
static void acc_indirect(cg_emitter_t *e, const char *mn, int zp, int off) {
    char buf[40];
    if (off) {
        cg_emit_immediate(e, "LDY", off);
        snprintf(buf, sizeof(buf), "        %s [$%02X],Y", mn, (unsigned)zp);
    } else {
        snprintf(buf, sizeof(buf), "        %s [$%02X]", mn, (unsigned)zp);
    }
    cg_emit_raw(e, buf);
}

/* The direct-page offset of a PL_PTR place's pointer: where it lives, or two
 * scratch words at `depth` that it is copied to. */
static int acc_pointer(cg_emitter_t *e, const acc_t *a, const place_t *p, int depth) {
    if (is_wide_dp(p->base)) return dp_of(a, p->base->n);
    acc_sumdest_t sd = acc_sd_dp(p->base, dp_temp(a, depth));
    acc_eval_wide(e, a, p->base, depth);
    if (!acc_sd_end(sd)) {
        acc_direct(e, "STA", dp_temp(a, depth));
        acc_direct(e, "STX", dp_temp(a, depth) + 2);
    }
    return dp_temp(a, depth);
}

/* Ledger CG-acc-ldx.  A long global's high word into X: `LDX g+2` (3 bytes,
 * 4-5 cycles) where it is addressed absolute; LDX has no long form, so a far
 * one (and every one under --shape=mpw, as MPW IIGS C did) goes through A,
 * `LDA >g+2 / TAX`. */
static void acc_global_hi(cg_emitter_t *e, const char *name, int off, bool far) {
    if (!acc_mpw && !far) {
        acc_global(e, "LDX", name, off + 2, false);
        return;
    }
    acc_global(e, "LDA", name, off + 2, far);
    cg_emit_implied(e, "TAX");
}

/* PC_IND: load a word into A, or a long into A and X. */
static void acc_load(cg_emitter_t *e, const acc_t *a, const ax_t *x, int depth) {
    bool wide = is_wide(x);
    place_t p;
    acc_place(x->l, (int)x->n->q, &p);
    switch (p.kind) {
    case PL_DP:
        if (wide) acc_direct(e, "LDX", place_dp(a, &p) + 2);
        acc_direct(e, "LDA", place_dp(a, &p));
        break;
    case PL_GLOBAL:
        if (wide) acc_global_hi(e, p.name, p.off, p.far);
        acc_global(e, "LDA", p.name, p.off, p.far);
        break;
    default: {
        int zp = acc_pointer(e, a, &p, depth);
        if (wide) {
            acc_indirect(e, "LDA", zp, p.off + 2);
            cg_emit_implied(e, "TAX");
        }
        acc_indirect(e, "LDA", zp, p.off);
        break;
    }
    }
}

/* The address of a local or parameter into A: the direct-page register plus
 * its offset (the bank is 0). */
static void acc_laddr(cg_emitter_t *e, const acc_t *a, const ax_t *x) {
    place_t p;
    int off;
    acc_place_raw(x, 0, &p);
    int k = p.param ? -1 : acc_slot(a, p.off);
    if (k >= 0 && a->far[k])        /* CG-acc-bigframe: below the direct page */
        off = (a->place[k] - a->fars + (p.off - a->locals->off[k])) & 0xFFFF;
    else
        off = place_dp(a, &p);
    cg_emit_implied(e, "TDC");
    cg_emit_implied(e, "CLC");
    cg_emit_immediate(e, "ADC", off);
}

/* The address of a global: its bank word with `hi`, its offset with `lo`. */
static void acc_gaddr(cg_emitter_t *e, const ax_t *x, const char *hi, const char *lo) {
    char sym[280], buf[320];
    place_t p;
    if (x->n->opcode == PC_LCA) {
        /* gen.c's str_prefix: S~ under the MPW shape, _S otherwise (ledger
         * CG-acc-default: this generator runs in every shape). */
        snprintf(sym, sizeof(sym), "%s%d", acc_mpw ? "S~" : "_S", (int)x->n->q);
    } else {
        acc_place(x, 0, &p);
        if (p.off) snprintf(sym, sizeof(sym), "%s+%d", p.name, p.off);
        else snprintf(sym, sizeof(sym), "%s", p.name);
    }
    snprintf(buf, sizeof(buf), "        %s%s", hi, sym);
    cg_emit_raw(e, buf);
    snprintf(buf, sizeof(buf), "        %s%s", lo, sym);
    cg_emit_raw(e, buf);
}

static bool acc_load_place(const ax_t *x, place_t *p);

static void acc_tool(cg_emitter_t *e, const acc_t *a, const ax_t *x, int depth, bool pull);
static void acc_inline(cg_emitter_t *e, const acc_t *a, const ax_t *x, int depth, bool pull);

/* Push one argument: in one instruction per word where it can be. */
static void acc_push(cg_emitter_t *e, const acc_t *a, const ax_t *arg, int depth) {
    char buf[32];
    const cg_ir_node_t *an = arg->n;
    bool wide = is_wide_v(arg);
    uint32_t v;
    place_t gp;
    if (an->opcode == PC_TBOX) {
        /* Its result is left on the stack, where this argument belongs. */
        acc_tool(e, a, arg, depth, false);
    } else if (an->opcode == PC_CUP && an->r == 3) {
        acc_inline(e, a, arg, depth, false);
    } else if (is_laddr(arg)) {
        cg_emit_pea_value(e, 0);
        acc_laddr(e, a, arg);
        cg_emit_implied(e, "PHA");
    } else if (is_gaddr(arg)) {
        acc_gaddr(e, arg, "PEA ^", "PEA ");
    } else if (is_byte(arg)) {
        /* A char: pushed as a word, widened by its own signedness. */
        bool sgn = arg->n->optype == CG_TYPE_BYTE;
        if (an->opcode == PC_CNV && arg->l && arg->l->n->opcode == PC_LDC) {
            int w = arg->l->n->operand.word_val & 0xFF;
            if (sgn && w >= 0x80) w |= 0xFF00;
            cg_emit_pea_value(e, w);
        } else {
            acc_widen_byte(e, a, arg, arg->n->optype, depth);
            cg_emit_implied(e, "PHA");
        }
    } else if (acc_const(arg, &v)) {
        if (wide) cg_emit_pea_value(e, (int32_t)(v >> 16));
        cg_emit_pea_value(e, (int32_t)(v & 0xFFFFu));
    } else if (an->opcode == PC_LOD || an->opcode == PC_LOP) {
        if (wide) {
            snprintf(buf, sizeof(buf), "        PEI ($%02X)", (unsigned)dp_of(a, an) + 2);
            cg_emit_raw(e, buf);
        }
        snprintf(buf, sizeof(buf), "        PEI ($%02X)", (unsigned)dp_of(a, an));
        cg_emit_raw(e, buf);
    } else if (wide && !acc_mpw && acc_load_place(arg, &gp) && gp.kind == PL_GLOBAL) {
        /* CG-acc-near: a long global (or a field of one), a word at a time. */
        acc_global(e, "LDA", gp.name, gp.off + 2, gp.far);
        cg_emit_implied(e, "PHA");
        acc_global(e, "LDA", gp.name, gp.off, gp.far);
        cg_emit_implied(e, "PHA");
    } else {
        acc_eval(e, a, arg, depth);
        if (wide) cg_emit_implied(e, "PHX");
        cg_emit_implied(e, "PHA");
    }
}

/* After a toolbox or GS/OS call: the error, or 0 when carry is clear, to _toolErr. */
static void acc_toolerr(cg_emitter_t *e) {
    char buf[48];
    int id = acc_label_seq++;
    snprintf(buf, sizeof(buf), "        BCS _ACV%d", id);
    cg_emit_raw(e, buf);
    cg_emit_immediate(e, "LDA", 0);
    snprintf(buf, sizeof(buf), "_ACV%d   STA >_toolErr", id);
    cg_emit_raw(e, buf);
}

/* A toolbox call: result space, the arguments left to right, the dispatch,
 * the _toolErr store, and (`pull`) the result into A, or A and X. */
static void acc_tool(cg_emitter_t *e, const acc_t *a, const ax_t *x, int depth, bool pull) {
    if (x->n->r == 2) cg_emit_implied(e, "PHX");
    if (x->n->r >= 1) cg_emit_implied(e, "PHA");
    for (const ax_t *arg = x->l; arg; arg = arg->sib) acc_push(e, a, arg, depth);
    cg_emit_immediate(e, "LDX", (int32_t)x->n->q);
    cg_emit_absolute_num(e, "JSL", 0xE10000);
    acc_toolerr(e);
    if (!pull) return;
    if (x->n->r >= 1) cg_emit_implied(e, "PLA");
    if (x->n->r == 2) cg_emit_implied(e, "PLX");
}

/* A GS/OS call through the stack-based entry; the error is left in A. */
static void acc_gsos(cg_emitter_t *e, const acc_t *a, const ax_t *x, int depth) {
    acc_push(e, a, x->l, depth);
    cg_emit_pea_value(e, (int32_t)x->n->q);
    cg_emit_immediate(e, "LDX", 0);
    cg_emit_absolute_num(e, "JSL", 0xE100B0);
    acc_toolerr(e);
}

/* An inline(code, address) call: result space, the arguments in the order
 * written, the dispatch, the _toolErr store, and (`pull`) the result. */
static void acc_inline(cg_emitter_t *e, const acc_t *a, const ax_t *x, int depth, bool pull) {
    int words = x->n->optype == CG_TYPE_VOID ? 0 : is_wide_t(x->n->optype) ? 2 : 1;
    if (words == 2) cg_emit_implied(e, "PHX");
    if (words >= 1) cg_emit_implied(e, "PHA");
    for (const ax_t *arg = x->l; arg; arg = arg->sib) acc_push(e, a, arg, depth);
    cg_emit_immediate(e, "LDX", (int32_t)x->n->s);
    cg_emit_absolute_num(e, "JSL", (int)x->n->operand.long_val);
    /* Ledger CG-acc-default: the store is MPW's form only, as in the stack
     * generator; the front end declares _toolErr under that shape alone. */
    if (acc_mpw) acc_toolerr(e);
    if (!pull) return;
    if (words >= 1) cg_emit_implied(e, "PLA");
    if (words == 2) cg_emit_implied(e, "PLX");
}

/* A call: the arguments last first, JSL, one PLY per argument word. */
static void acc_call(cg_emitter_t *e, const acc_t *a, const ax_t *x, int depth) {
    if (x->n->opcode == PC_CUP && x->n->r == 3) {
        acc_inline(e, a, x, depth, true);
        return;
    }
    if (x->n->opcode == PC_TBOX) {
        acc_tool(e, a, x, depth, true);
        return;
    }
    if (x->n->opcode == PC_GSOS) {
        acc_gsos(e, a, x, depth);
        return;
    }
    for (const ax_t *arg = x->l; arg; arg = arg->sib) acc_push(e, a, arg, depth);
    if (x->n->opcode == PC_CUI) {
        /* Through a pointer: it goes on top, and ~CALLIND takes it off. */
        acc_push(e, a, x->r, depth);
        cg_emit_jsl(e, "~CALLIND");
    } else {
        cg_emit_jsl(e, x->n->str);
    }
    if (x->n->opcode == PC_CUP && x->n->r == 1) return;   /* pascal: the callee removed them */
    for (int k = 0; k < x->n->q / 2; k++) cg_emit_implied(e, "PLY");
}

/* An operator the owned runtime does: both operands pushed, the left first.
 * The result is left on the stack. */
static void acc_emit_wide_shift(cg_emitter_t *e, int op, int k, int tmp_dp);
static void acc_wlabel(cg_emitter_t *e, const char *branch, int id);
static int acc_pow2_u32(uint32_t v);

static bool acc_fits_u16(const ax_t *x) {
    uint32_t v;
    if (!x) return false;
    if (acc_const(x, &v)) return v <= 0xFFFFu;
    if (x->n->opcode == PC_CNV && x->l) {
        cg_type_t from = (cg_type_t)x->n->q;
        return from == CG_TYPE_UWORD || from == CG_TYPE_UBYTE;
    }
    if (x->n->opcode == PC_BNL) {
        if (acc_const(x->r, &v) && v <= 0xFFFFu) return true;
        if (acc_const(x->l, &v) && v <= 0xFFFFu) return true;
    }
    if (x->n->opcode == PC_SLR && acc_const(x->r, &v) && (v & 31u) >= 16u)
        return true;
    return false;
}

static bool acc_fits_s16(const ax_t *x) {
    uint32_t v;
    if (!x) return false;
    if (acc_const(x, &v)) {
        int32_t sv = (int32_t)v;
        return sv >= -32768 && sv <= 32767;
    }
    if (x->n->opcode == PC_CNV && x->l) {
        cg_type_t from = (cg_type_t)x->n->q;
        return from == CG_TYPE_WORD || from == CG_TYPE_BYTE || from == CG_TYPE_UBYTE;
    }
    if (x->n->opcode == PC_SAR && acc_const(x->r, &v) && (v & 31u) >= 16u)
        return true;
    return false;
}

static void acc_push_u16_of_wide(cg_emitter_t *e, const acc_t *a, const ax_t *x, int depth) {
    uint32_t v;
    if (acc_const(x, &v)) {
        cg_emit_pea_value(e, (int32_t)(v & 0xFFFFu));
        return;
    }
    if (x->n->opcode == PC_CNV && x->l) {
        cg_type_t from = (cg_type_t)x->n->q;
        if (is_word(from)) {
            acc_push(e, a, x->l, depth);
            return;
        }
        if (is_byte_t(from)) {
            acc_widen_byte(e, a, x->l, from, depth);
            cg_emit_implied(e, "PHA");
            return;
        }
    }
    acc_eval_wide(e, a, x, depth);
    cg_emit_implied(e, "PHA");
}

/* Wave 4e: generalized c_num-style div/mod fusion across non-aliasing statements. */
static const ax_t *acc_fused_mod_node = NULL;
static int acc_fused_mod_dp = -1;
static const char *acc_fused_mod_hlp = NULL;
static bool acc_fused_mod_wide = false;
static bool acc_fused_mod_signed = false;


/* Shift count is a multiple of 4 or 8: nibble or byte extraction. */
static int acc_shift_multiple(const ax_t *x) {
    uint32_t v;
    if (!x || !x->n) return 0;
    if (acc_const(x, &v)) {
        if ((v & 7u) == 0u) return 8;
        if ((v & 3u) == 0u) return 4;
        return 0;
    }
    int op = x->n->opcode;
    if (op == PC_UMI || op == PC_MPI || op == PC_UML || op == PC_MPL) {
        uint32_t c;
        if (acc_const(x->r, &c) || acc_const(x->l, &c)) {
            if (!acc_const(x->r, &c)) acc_const(x->l, &c);
            if ((c & 7u) == 0u && c != 0u) return 8;
            if ((c & 3u) == 0u && c != 0u) return 4;
        }
    }
    if (op == PC_SBI || op == PC_ADI || op == PC_SBL || op == PC_ADL) {
        int a = acc_shift_multiple(x->l);
        int b = acc_shift_multiple(x->r);
        if (a == 0 || b == 0) return 0;
        if (a == 8 && b == 8) return 8;
        return 4;
    }
    if (op == PC_CNV && x->l) return acc_shift_multiple(x->l);
    if ((op == PC_SHL || op == PC_SLL) && acc_const(x->r, &v)) {
        if ((v & 31u) >= 3u) return 8;
        if ((v & 31u) >= 2u) return 4;
    }
    return 0;
}

/* The extraction helpers return only the selected byte or nibble, so a
 * variable shift may use them only when the shifted value is then reduced
 * to that byte or nibble: masked with $FF / $0F, or converted to a byte. */
static int acc_extract_use(const cg_ir_node_t *sh) {
    const cg_ir_node_t *m = sh ? sh->next : NULL;
    while (m && m->opcode == PC_CNV) {
        cg_type_t to = (cg_type_t)m->r;
        if (to == CG_TYPE_BYTE || to == CG_TYPE_UBYTE) return 8;
        m = m->next;
    }
    if (!m || m->opcode != PC_LDC) return 0;
    uint32_t mask = (uint32_t)m->operand.word_val & 0xFFFFu;
    if (cg_type_is_long_sized(m->optype))
        mask = (uint32_t)m->operand.long_val;
    const cg_ir_node_t *bn = m->next;
    /* An explicit signed-byte conversion may turn $FF into -1.
     * Let normal code generation apply such conversions. */
    while (bn && bn->opcode == PC_CNV) {
        if ((cg_type_t)bn->q == CG_TYPE_BYTE ||
            (cg_type_t)bn->r == CG_TYPE_BYTE)
            break;
        bn = bn->next;
    }
    if (!bn || (bn->opcode != PC_BNL && bn->opcode != PC_BAD)) return 0;
    if (mask == 0xFFu) return 8;
    if (mask == 0x0Fu) return 4;
    return 0;
}

static const char *acc_extract_helper(const ax_t *x) {
    int m = acc_shift_multiple(x->r);
    int use = acc_extract_use(x->n);
    if (m == 0 || use == 0) return NULL;
    if (m == 8) return "~LBYTE32";
    if (use == 4) return "~LNIB32";
    return NULL;
}

static void acc_runtime(cg_emitter_t *e, const acc_t *a, const ax_t *x, int depth) {
    if (x == acc_fused_mod_node && acc_fused_mod_hlp) {
        const char *hlp = acc_fused_mod_hlp;
        int dp = acc_fused_mod_dp;
        bool wide = acc_fused_mod_wide;
        bool sgn = acc_fused_mod_signed;
        acc_fused_mod_node = NULL;
        acc_push(e, a, x->l, depth);
        cg_emit_jsl(e, hlp);
        if (wide) {
            cg_emit_implied(e, "PLA");
            acc_direct(e, "STA", dp);
            cg_emit_implied(e, "PLA");
            acc_direct(e, "STA", dp + 2);
            if (sgn) {
                int id1 = acc_label_seq++;
                cg_emit_immediate(e, "LDX", 0);
                cg_emit_implied(e, "TYA");
                acc_wlabel(e, "BPL", id1);
                cg_emit_implied(e, "DEX");
                acc_wlabel(e, NULL, id1);
                cg_emit_implied(e, "PHX");
                cg_emit_implied(e, "PHY");
            } else {
                cg_emit_pea_value(e, 0);
                cg_emit_implied(e, "PHY");
            }
        } else {
            cg_emit_implied(e, "PLA");
            acc_direct(e, "STA", dp);
            cg_emit_implied(e, "PHY");
        }
        return;
    }
    if (x->n->opcode == PC_MPL || x->n->opcode == PC_UML) {
        if (acc_fits_u16(x->l) && acc_fits_u16(x->r)) {
            acc_push_u16_of_wide(e, a, x->l, depth);
            acc_push_u16_of_wide(e, a, x->r, depth);
            cg_emit_jsl(e, "~UMUL16X16");
            return;
        }
        if (acc_fits_s16(x->l) && acc_fits_s16(x->r)) {
            acc_push_u16_of_wide(e, a, x->l, depth);
            acc_push_u16_of_wide(e, a, x->r, depth);
            cg_emit_jsl(e, "~MUL16X16");
            return;
        }
    }
    if (x->n->opcode == PC_UDI || x->n->opcode == PC_UIM) {
        uint32_t cv = 0;
        if (acc_const(x->r, &cv) && (cv & 0xFFFFu) != 0u) {
            uint16_t u16 = (uint16_t)(cv & 0xFFFFu);
            if (x->n->opcode == PC_UDI) {
                if (u16 == 10u) {
                    acc_push(e, a, x->l, depth);
                    cg_emit_jsl(e, "~UDIVMOD10_16");
                    return;
                }
                if (u16 == 100u && cg_const_inline_allowed(8, 7)) {
                    acc_push(e, a, x->l, depth);
                    cg_emit_jsl(e, "~UDIVMOD10_16");
                    cg_emit_jsl(e, "~UDIVMOD10_16");
                    return;
                }
                if (u16 == 1000u && cg_const_inline_allowed(12, 7)) {
                    acc_push(e, a, x->l, depth);
                    cg_emit_jsl(e, "~UDIVMOD10_16");
                    cg_emit_jsl(e, "~UDIVMOD10_16");
                    cg_emit_jsl(e, "~UDIVMOD10_16");
                    return;
                }
                if (u16 == 3u) {
                    acc_push(e, a, x->l, depth);
                    cg_emit_jsl(e, "~UDIVMOD3_16");
                    return;
                }
                if (u16 == 5u) {
                    acc_push(e, a, x->l, depth);
                    cg_emit_jsl(e, "~UDIVMOD5_16");
                    return;
                }
                if (u16 == 60u) {
                    acc_push(e, a, x->l, depth);
                    cg_emit_jsl(e, "~UDIVMOD60_16");
                    return;
                }
                int tz = 0;
                uint16_t odd = u16;
                while ((odd & 1u) == 0u) { odd >>= 1; tz++; }
                if (tz > 0 && (odd == 5u || odd == 3u)) {
                    int sh = (odd == 5u) ? (tz - 1) : tz;
                    acc_eval(e, a, x->l, depth);
                    if (sh >= 8) {
                        cg_emit_implied(e, "XBA");
                        cg_emit_immediate(e, "AND", 0x00FF);
                        sh -= 8;
                    }
                    for (int i = 0; i < sh; i++) cg_emit_raw(e, "        LSR A");
                    cg_emit_implied(e, "PHA");
                    cg_emit_jsl(e, odd == 5u ? "~UDIVMOD10_16" : "~UDIVMOD3_16");
                    return;
                }
            } else {
                if (u16 == 10u) {
                    acc_push(e, a, x->l, depth);
                    cg_emit_jsl(e, "~UMOD10_16");
                    return;
                }
                if (u16 == 3u) {
                    acc_push(e, a, x->l, depth);
                    cg_emit_jsl(e, "~UMOD3_16");
                    return;
                }
                if (u16 == 5u) {
                    acc_push(e, a, x->l, depth);
                    cg_emit_jsl(e, "~UMOD5_16");
                    return;
                }
                if (u16 == 60u) {
                    acc_push(e, a, x->l, depth);
                    cg_emit_jsl(e, "~UMOD60_16");
                    return;
                }
            }
            {
                const char *hlp = NULL;
                if (x->n->opcode == PC_UDI) {
                    if (u16 == 7u) hlp = "~UDIVMOD7_16";
                    else if (u16 == 12u) hlp = "~UDIVMOD12_16";
                    else if (u16 == 24u) hlp = "~UDIVMOD24_16";
                    else if (u16 == 48u) hlp = "~UDIVMOD48_16";
                    else if (u16 == 80u) hlp = "~UDIVMOD80_16";
                    else if (u16 == 13u) hlp = "~UDIVMOD13_16";
                } else {
                    if (u16 == 7u) hlp = "~UMOD7_16";
                    else if (u16 == 12u) hlp = "~UMOD12_16";
                    else if (u16 == 24u) hlp = "~UMOD24_16";
                    else if (u16 == 48u) hlp = "~UMOD48_16";
                    else if (u16 == 80u) hlp = "~UMOD80_16";
                    else if (u16 == 13u) hlp = "~UMOD13_16";
                }
                if (hlp && (cg_const_special32_allowed() || (u16 != 7u && u16 != 13u))) {
                    acc_push(e, a, x->l, depth);
                    cg_emit_jsl(e, hlp);
                    return;
                }
            }
        }
    }
    if (x->n->opcode == PC_DVI || x->n->opcode == PC_MOD) {
        uint32_t cv = 0;
        if (acc_const(x->r, &cv)) {
            int16_t s16 = (int16_t)(cv & 0xFFFFu);
            if (x->n->opcode == PC_DVI) {
                if (s16 == 10) { acc_push(e, a, x->l, depth); cg_emit_jsl(e, "~SDIVMOD10_16"); return; }
                if (s16 == 100 && cg_const_inline_allowed(8, 7)) { acc_push(e, a, x->l, depth); cg_emit_jsl(e, "~SDIVMOD10_16"); cg_emit_jsl(e, "~SDIVMOD10_16"); return; }
                if (s16 == 1000 && cg_const_inline_allowed(12, 7)) { acc_push(e, a, x->l, depth); cg_emit_jsl(e, "~SDIVMOD10_16"); cg_emit_jsl(e, "~SDIVMOD10_16"); cg_emit_jsl(e, "~SDIVMOD10_16"); return; }
                if (s16 == 3) { acc_push(e, a, x->l, depth); cg_emit_jsl(e, "~SDIVMOD3_16"); return; }
                if (s16 == 5) { acc_push(e, a, x->l, depth); cg_emit_jsl(e, "~SDIVMOD5_16"); return; }
            } else {
                if (s16 == 10) { acc_push(e, a, x->l, depth); cg_emit_jsl(e, "~SMOD10_16"); return; }
                if (s16 == 3) { acc_push(e, a, x->l, depth); cg_emit_jsl(e, "~SMOD3_16"); return; }
                if (s16 > 0 && (s16 & (s16 - 1)) == 0 && cg_const_inline_allowed(20, 7)) {
                    int id1 = acc_label_seq++, id2 = acc_label_seq++;
                    acc_eval(e, a, x->l, depth);
                    cg_emit_implied(e, "TAY");
                    acc_wlabel(e, "BPL", id1);
                    cg_emit_immediate(e, "EOR", 0xFFFF);
                    cg_emit_implied(e, "INC A");
                    cg_emit_immediate(e, "AND", (int)(s16 - 1));
                    cg_emit_immediate(e, "EOR", 0xFFFF);
                    cg_emit_implied(e, "INC A");
                    acc_wlabel(e, "BRA", id2);
                    acc_wlabel(e, NULL, id1);
                    cg_emit_immediate(e, "AND", (int)(s16 - 1));
                    acc_wlabel(e, NULL, id2);
                    cg_emit_implied(e, "PHA");
                    return;
                }
            }
        }
    }
    if (x->n->opcode == PC_UDL || x->n->opcode == PC_ULM) {
        uint32_t cv = 0;
        if (acc_const(x->r, &cv) && cv != 0u) {
            if (x->n->opcode == PC_UDL) {
                if (cv == 10u && cg_const_special32_allowed()) {
                    acc_push(e, a, x->l, depth);
                    cg_emit_jsl(e, "~UDIVMOD10_32");
                    return;
                }
                if (cv == 100u && cg_const_special32_allowed()) {
                    acc_push(e, a, x->l, depth);
                    cg_emit_jsl(e, "~UDIVMOD10_32");
                    cg_emit_jsl(e, "~UDIVMOD10_32");
                    return;
                }
                if (cv == 1000u && cg_const_special32_allowed() && cg_const_inline_allowed(12, 10)) {
                    acc_push(e, a, x->l, depth);
                    cg_emit_jsl(e, "~UDIVMOD10_32");
                    cg_emit_jsl(e, "~UDIVMOD10_32");
                    cg_emit_jsl(e, "~UDIVMOD10_32");
                    return;
                }
                if (cv == 3u && cg_const_special32_allowed()) {
                    acc_push(e, a, x->l, depth);
                    cg_emit_jsl(e, "~UDIVMOD3_32");
                    return;
                }
                if (cv == 5u && cg_const_special32_allowed()) {
                    acc_push(e, a, x->l, depth);
                    cg_emit_jsl(e, "~UDIVMOD5_32");
                    return;
                }
                if (cv == 60u && cg_const_special32_allowed()) {
                    acc_push(e, a, x->l, depth);
                    cg_emit_jsl(e, "~UDIVMOD60_32");
                    return;
                }
                if (cv == 3600u && cg_const_special32_allowed()) {
                    acc_push(e, a, x->l, depth);
                    cg_emit_jsl(e, "~UDIVMOD60_32");
                    cg_emit_jsl(e, "~UDIVMOD60_32");
                    return;
                }
                if (cv == 86400u && cg_const_special32_allowed() && cg_const_inline_allowed(30, 10)) {
                    acc_push(e, a, x->l, depth);
                    cg_emit_jsl(e, "~UDIVMOD60_32");
                    cg_emit_jsl(e, "~UDIVMOD60_32");
                    cg_emit_implied(e, "PLA");
                    cg_emit_implied(e, "PLX");
                    acc_emit_wide_shift(e, PC_SLR, 3, 0);
                    cg_emit_implied(e, "PHX");
                    cg_emit_implied(e, "PHA");
                    cg_emit_jsl(e, "~UDIVMOD3_32");
                    return;
                }
                int tz = 0;
                uint32_t odd = cv;
                while ((odd & 1u) == 0u) { odd >>= 1; tz++; }
                if (tz > 0 && (odd == 5u || odd == 3u) && cg_const_special32_allowed()) {
                    int sh = (odd == 5u) ? (tz - 1) : tz;
                    if (sh == 0 && odd == 5u) {
                        acc_push(e, a, x->l, depth);
                        cg_emit_jsl(e, "~UDIVMOD10_32");
                        return;
                    }
                    if (sh > 0 && sh < 32 && cg_const_inline_allowed(18, 10)) {
                        acc_eval_wide(e, a, x->l, depth);
                        acc_emit_wide_shift(e, PC_SLR, sh, 0);
                        cg_emit_implied(e, "PHX");
                        cg_emit_implied(e, "PHA");
                        cg_emit_jsl(e, odd == 5u ? "~UDIVMOD10_32" : "~UDIVMOD3_32");
                        return;
                    }
                }
            } else {
                if (cv == 10u && cg_const_special32_allowed()) { acc_push(e, a, x->l, depth); cg_emit_jsl(e, "~UMOD10_32"); return; }
                if (cv == 3u && cg_const_special32_allowed())  { acc_push(e, a, x->l, depth); cg_emit_jsl(e, "~UMOD3_32"); return; }
                if (cv == 5u && cg_const_special32_allowed())  { acc_push(e, a, x->l, depth); cg_emit_jsl(e, "~UMOD5_32"); return; }
                if (cv == 60u && cg_const_special32_allowed()) { acc_push(e, a, x->l, depth); cg_emit_jsl(e, "~UMOD60_32"); return; }
                if (cv == 100u && cg_const_special32_allowed()){ acc_push(e, a, x->l, depth); cg_emit_jsl(e, "~UMOD100_32"); return; }
                if (cv == 400u && cg_const_special32_allowed() && cg_const_inline_allowed(30, 10)) {
                    acc_eval_wide(e, a, x->l, depth);
                    cg_emit_implied(e, "PHA");
                    acc_emit_wide_shift(e, PC_SLR, 2, 0);
                    cg_emit_implied(e, "PHX");
                    cg_emit_implied(e, "PHA");
                    cg_emit_jsl(e, "~UMOD100_32");
                    cg_emit_implied(e, "PLA");
                    cg_emit_implied(e, "PLX");
                    cg_emit_implied(e, "ASL A");
                    cg_emit_implied(e, "ASL A");
                    cg_emit_implied(e, "TAX");
                    cg_emit_implied(e, "PLA");
                    cg_emit_immediate(e, "AND", 3);
                    cg_emit_implied(e, "PHX");
                    cg_emit_stack_rel(e, "ORA", 1);
                    cg_emit_implied(e, "PLX");
                    cg_emit_pea_value(e, 0);
                    cg_emit_implied(e, "PHA");
                    return;
                }
            }
        }
    }
    if (x->n->opcode == PC_DVL || x->n->opcode == PC_MDL) {
        uint32_t cv = 0;
        if (acc_const(x->r, &cv) && (int32_t)cv > 0) {
            int32_t s32 = (int32_t)cv;
            if (x->n->opcode == PC_DVL) {
                if (s32 == 10 && cg_const_special32_allowed()) { acc_push(e, a, x->l, depth); cg_emit_jsl(e, "~SDIVMOD10_32"); return; }
                if (s32 == 100 && cg_const_special32_allowed()) { acc_push(e, a, x->l, depth); cg_emit_jsl(e, "~SDIVMOD10_32"); cg_emit_jsl(e, "~SDIVMOD10_32"); return; }
                if (s32 == 1000 && cg_const_special32_allowed() && cg_const_inline_allowed(12, 10)) { acc_push(e, a, x->l, depth); cg_emit_jsl(e, "~SDIVMOD10_32"); cg_emit_jsl(e, "~SDIVMOD10_32"); cg_emit_jsl(e, "~SDIVMOD10_32"); return; }
                if (s32 == 3 && cg_const_special32_allowed()) { acc_push(e, a, x->l, depth); cg_emit_jsl(e, "~SDIVMOD3_32"); return; }
                int sh = acc_pow2_u32(cv);
                if (sh >= 0 && sh <= 30 && cg_const_inline_allowed(28, 10)) {
                    acc_eval_wide(e, a, x->l, depth);
                    if (sh > 0) {
                        int id1 = acc_label_seq++;
                        uint32_t bias = cv - 1u;
                        cg_emit_implied(e, "CPX #$0000");
                        acc_wlabel(e, "BPL", id1);
                        cg_emit_implied(e, "CLC");
                        cg_emit_immediate(e, "ADC", (int)(bias & 0xFFFFu));
                        cg_emit_implied(e, "TAY");
                        cg_emit_implied(e, "TXA");
                        cg_emit_immediate(e, "ADC", (int)(bias >> 16));
                        cg_emit_implied(e, "TAX");
                        cg_emit_implied(e, "TYA");
                        acc_wlabel(e, NULL, id1);
                        acc_emit_wide_shift(e, PC_SAR, sh, 0);
                    }
                    cg_emit_implied(e, "PHX");
                    cg_emit_implied(e, "PHA");
                    return;
                }
            } else {
                if (s32 == 10 && cg_const_special32_allowed()) { acc_push(e, a, x->l, depth); cg_emit_jsl(e, "~SMOD10_32"); return; }
                if (s32 == 3 && cg_const_special32_allowed())  { acc_push(e, a, x->l, depth); cg_emit_jsl(e, "~SMOD3_32"); return; }
                int sh = acc_pow2_u32(cv);
                if (sh >= 0 && sh <= 30 && cg_const_inline_allowed(28, 10)) {
                    int id1 = acc_label_seq++, id2 = acc_label_seq++;
                    uint32_t mask = cv - 1u;
                    acc_eval_wide(e, a, x->l, depth);
                    cg_emit_implied(e, "CPX #$0000");
                    acc_wlabel(e, "BPL", id1);
                    /* negate |x| -> mask -> negate back */
                    cg_emit_immediate(e, "EOR", 0xFFFF);
                    cg_emit_implied(e, "CLC");
                    cg_emit_immediate(e, "ADC", 1);
                    cg_emit_implied(e, "TAY");
                    cg_emit_implied(e, "TXA");
                    cg_emit_immediate(e, "EOR", 0xFFFF);
                    cg_emit_immediate(e, "ADC", 0);
                    cg_emit_immediate(e, "AND", (int)(mask >> 16));
                    cg_emit_implied(e, "TAX");
                    cg_emit_implied(e, "TYA");
                    cg_emit_immediate(e, "AND", (int)(mask & 0xFFFFu));
                    cg_emit_immediate(e, "EOR", 0xFFFF);
                    cg_emit_implied(e, "CLC");
                    cg_emit_immediate(e, "ADC", 1);
                    cg_emit_implied(e, "TAY");
                    cg_emit_implied(e, "TXA");
                    cg_emit_immediate(e, "EOR", 0xFFFF);
                    cg_emit_immediate(e, "ADC", 0);
                    cg_emit_implied(e, "TAX");
                    cg_emit_implied(e, "TYA");
                    acc_wlabel(e, "BRA", id2);
                    acc_wlabel(e, NULL, id1);
                    cg_emit_immediate(e, "AND", (int)(mask & 0xFFFFu));
                    cg_emit_implied(e, "TAY");
                    cg_emit_implied(e, "TXA");
                    cg_emit_immediate(e, "AND", (int)(mask >> 16));
                    cg_emit_implied(e, "TAX");
                    cg_emit_implied(e, "TYA");
                    acc_wlabel(e, NULL, id2);
                    cg_emit_implied(e, "PHX");
                    cg_emit_implied(e, "PHA");
                    return;
                }
            }
        }
    }
    acc_push(e, a, x->l, depth);
    acc_push(e, a, x->r, depth);
    if (x->n->opcode == PC_SLR) {
        const char *eh = acc_extract_helper(x);
        if (eh) {
            cg_emit_jsl(e, eh);
            return;
        }
    }
    cg_emit_jsl(e, acc_rt_name(x->n->opcode));
}

typedef struct {
    int tz;
    int d1, sub1;
    int d2, sub2;
    bool neg;
} acc_wmul_plan_t;

static bool acc_wmul_odd_2term(uint16_t odd, int *out_d, int *out_sub) {
    static const int ds[] = { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15 };
    for (int i = 0; i < (int)(sizeof(ds) / sizeof(ds[0])); i++) {
        int d = ds[i];
        uint16_t p = (uint16_t)(1u << d);
        if (odd == (uint16_t)(p + 1u)) { *out_d = d; *out_sub = 0; return true; }
        if (odd == (uint16_t)(p - 1u)) { *out_d = d; *out_sub = 1; return true; }
    }
    return false;
}

static bool acc_wmul_plan_pos(uint16_t v, bool allow_2step, acc_wmul_plan_t *p) {
    if (v <= 1u) return false;
    int tz = 0;
    while ((v & 1u) == 0u) { v >>= 1; tz++; }
    if (v == 1u) {
        p->tz = tz; p->d1 = 0; p->sub1 = 0; p->d2 = 0; p->sub2 = 0; p->neg = false;
        return true;
    }
    int d1 = 0, sub1 = 0;
    if (acc_wmul_odd_2term(v, &d1, &sub1)) {
        p->tz = tz; p->d1 = d1; p->sub1 = sub1; p->d2 = 0; p->sub2 = 0; p->neg = false;
        return true;
    }
    if (allow_2step) {
        static const struct { uint16_t f; int d; int sub; } fs[] = {
            { 3u, 1, 0 }, { 5u, 2, 0 }, { 7u, 3, 1 }, { 9u, 3, 0 }
        };
        for (int i = 0; i < 4; i++) {
            if (v % fs[i].f == 0u) {
                uint16_t q = (uint16_t)(v / fs[i].f);
                for (int j = i; j < 4; j++) {
                    if (q == fs[j].f) {
                        p->tz = tz;
                        p->d1 = fs[i].d; p->sub1 = fs[i].sub;
                        p->d2 = fs[j].d; p->sub2 = fs[j].sub;
                        p->neg = false;
                        return true;
                    }
                }
            }
        }
    }
    return false;
}


static int acc_word_shift_bytes(int k) {
    k &= 15;
    if (k == 0) return 0;
    if (k >= 8) return 4 + (k - 8);
    return k;
}
static int acc_word_plan_bytes(const acc_wmul_plan_t *mp) {
    int bytes = 0;
    if (mp->d1 > 0) bytes += 2 + acc_word_shift_bytes(mp->d1) + 3;
    if (mp->d2 > 0) bytes += 2 + acc_word_shift_bytes(mp->d2) + 3;
    bytes += acc_word_shift_bytes(mp->tz);
    if (mp->neg) bytes += 4;
    return bytes;
}
static bool acc_word_mul_plan(uint16_t v, acc_wmul_plan_t *p) {
    if (v == 0xFFFFu) {
        p->tz = 0; p->d1 = 0; p->sub1 = 0; p->d2 = 0; p->sub2 = 0; p->neg = true;
        return true;
    }
    if (acc_wmul_plan_pos(v, true, p)) return true;
    if ((v & 0x8000u) != 0u) {
        uint16_t mag = (uint16_t)(0u - v);
        if (acc_wmul_plan_pos(mag, false, p)) {
            p->neg = true;
            return true;
        }
    }
    return false;
}

static void acc_emit_word_shift_a(cg_emitter_t *e, int op, int k) {
    k &= 15;
    if (k == 0) return;
    if (op == PC_ASR) {
        for (; k > 0; k--) {
            cg_emit_immediate(e, "CMP", 0x8000);
            cg_emit_raw(e, "        ROR A");
        }
        return;
    }
    if (k >= 8) {
        cg_emit_implied(e, "XBA");
        cg_emit_immediate(e, "AND", op == PC_SHL ? 0xFF00 : 0x00FF);
        k -= 8;
    }
    for (; k > 0; k--) cg_emit_raw(e, op == PC_SHL ? "        ASL A" : "        LSR A");
}

static int acc_word_inline_temps(const ax_t *x, const ax_t **out_l) {
    int op = x->n->opcode;
    const ax_t *l = x->l;
    uint32_t v;
    if ((op == PC_MPI || op == PC_UMI) && acc_const(x->l, &v) && !acc_const(x->r, &v))
        l = x->r;
    if (!acc_const(l == x->l ? x->r : x->l, &v)) return -1;
    uint16_t u16 = (uint16_t)(v & 0xFFFFu);
    if (op == PC_MPI || op == PC_UMI) {
        if (u16 == 0u || u16 == 1u) {
            if (out_l) *out_l = l;
            return 0;
        }
        acc_wmul_plan_t mp;
        if (acc_word_mul_plan(u16, &mp)) {
            if (!cg_const_inline_allowed(acc_word_plan_bytes(&mp), 9)) return -1;
            if (out_l) *out_l = l;
            return (mp.d1 > 0 || mp.d2 > 0) ? 1 : 0;
        }
        if (!cg_const_inline_allowed(acc_binary_word_mul_bytes(u16), 7)) return -1;
        if (out_l) *out_l = l;
        return 1;
    }
    return -1;
}

/* A word operator done in line: constant or simple-operand shift; constant
 * shift-add multiply; unsigned or signed power-of-two divide/mod. */
static bool acc_word_inline(cg_emitter_t *e, const acc_t *a, const ax_t *x, int depth) {
    int op = x->n->opcode, k = -1;
    const ax_t *l = x->l;
    uint32_t v;
    if ((op == PC_MPI || op == PC_UMI) && acc_const(x->l, &v) && !acc_const(x->r, &v))
        l = x->r;
    if (!acc_const(l == x->l ? x->r : x->l, &v)) {
        /* Variable 16-bit shift when either operand is simple: inline loop
         * (same size as JSL ~SHL16/~LSHR16/~ASHR16, ~65 cycles faster). */
        if (op == PC_SHL || op == PC_SHR || op == PC_ASR) {
            if (is_simple(x->l)) {
                int id_l = acc_label_seq++, id_t = acc_label_seq++;
                acc_eval(e, a, x->r, depth);
                cg_emit_immediate(e, "AND", 0x000F);
                cg_emit_implied(e, "TAX");
                acc_operand(e, a, "LDA", x->l);
                acc_wlabel(e, "BRA", id_t);
                acc_wlabel(e, NULL, id_l);
                if (op == PC_SHL) cg_emit_raw(e, "        ASL A");
                else if (op == PC_SHR) cg_emit_raw(e, "        LSR A");
                else {
                    cg_emit_immediate(e, "CMP", 0x8000);
                    cg_emit_raw(e, "        ROR A");
                }
                acc_wlabel(e, NULL, id_t);
                cg_emit_implied(e, "DEX");
                acc_wlabel(e, "BPL", id_l);
                return true;
            }
            if (is_simple(x->r)) {
                int id_l = acc_label_seq++, id_t = acc_label_seq++;
                acc_eval(e, a, x->l, depth);
                cg_emit_implied(e, "TAY");
                acc_operand(e, a, "LDA", x->r);
                cg_emit_immediate(e, "AND", 0x000F);
                cg_emit_implied(e, "TAX");
                cg_emit_implied(e, "TYA");
                acc_wlabel(e, "BRA", id_t);
                acc_wlabel(e, NULL, id_l);
                if (op == PC_SHL) cg_emit_raw(e, "        ASL A");
                else if (op == PC_SHR) cg_emit_raw(e, "        LSR A");
                else {
                    cg_emit_immediate(e, "CMP", 0x8000);
                    cg_emit_raw(e, "        ROR A");
                }
                acc_wlabel(e, NULL, id_t);
                cg_emit_implied(e, "DEX");
                acc_wlabel(e, "BPL", id_l);
                return true;
            }
        }
        return false;
    }
    uint16_t u16 = (uint16_t)(v & 0xFFFFu);
    switch (op) {
    case PC_SHL: case PC_SHR: case PC_ASR:
        acc_eval(e, a, l, depth);
        acc_emit_word_shift_a(e, op, (int)(u16 & 15u));
        return true;
    case PC_MPI: case PC_UMI: {
        /* Decide before emitting l. On fallback acc_runtime evaluates it,
         * and a call in that operand must run exactly once. */
        if (acc_word_inline_temps(x, NULL) < 0) return false;
        acc_eval(e, a, l, depth);
        if (u16 == 0u) { cg_emit_immediate(e, "LDA", 0); return true; }
        if (u16 == 1u) return true;
        acc_wmul_plan_t mp;
        if (!acc_word_mul_plan(u16, &mp)) {
            /* Binary shift-add for any other 16-bit constant. */
            int tmpb = dp_temp(a, depth);
            int top = 15;
            while (top > 0 && ((u16 >> top) & 1u) == 0u) top--;
            acc_direct(e, "STA", tmpb);
            for (int b = top - 1; b >= 0; b--) {
                cg_emit_raw(e, "        ASL A");
                if ((u16 >> b) & 1u) {
                    cg_emit_implied(e, "CLC");
                    acc_direct(e, "ADC", tmpb);
                }
            }
            return true;
        }
        int tmp = dp_temp(a, depth);
        if (mp.d1 > 0) {
            acc_direct(e, "STA", tmp);
            acc_emit_word_shift_a(e, PC_SHL, mp.d1);
            cg_emit_implied(e, mp.sub1 ? "SEC" : "CLC");
            acc_direct(e, mp.sub1 ? "SBC" : "ADC", tmp);
        }
        if (mp.d2 > 0) {
            acc_direct(e, "STA", tmp);
            acc_emit_word_shift_a(e, PC_SHL, mp.d2);
            cg_emit_implied(e, mp.sub2 ? "SEC" : "CLC");
            acc_direct(e, mp.sub2 ? "SBC" : "ADC", tmp);
        }
        if (mp.tz > 0) acc_emit_word_shift_a(e, PC_SHL, mp.tz);
        if (mp.neg) {
            cg_emit_immediate(e, "EOR", 0xFFFF);
            cg_emit_raw(e, "        INC A");
        }
        return true;
    }
    case PC_DVI: {
        if ((u16 & 0x8000u) != 0u) return false;
        for (int b = 0; b < 15; b++)
            if (u16 == (uint16_t)(1u << b)) k = b;
        if (k < 0) return false;
        acc_eval(e, a, l, depth);
        if (k == 0) return true;
        int id = acc_label_seq++;
        cg_emit_immediate(e, "BIT", 0x8000);
        acc_wlabel(e, "BEQ", id);
        cg_emit_implied(e, "CLC");
        cg_emit_immediate(e, "ADC", (int32_t)((1u << k) - 1u));
        acc_wlabel(e, NULL, id);
        acc_emit_word_shift_a(e, PC_ASR, k);
        return true;
    }
    case PC_UDI: case PC_UIM:
        for (int b = 0; b < 16; b++)
            if (u16 == (uint16_t)(1u << b)) k = b;
        if (k < 0) return false;
        acc_eval(e, a, l, depth);
        if (op == PC_UIM) {
            cg_emit_immediate(e, "AND", (int32_t)(u16 - 1u));
            return true;
        }
        acc_emit_word_shift_a(e, PC_SHR, k);
        return true;
    default:
        return false;
    }
}

static int acc_pow2_u32(uint32_t v) {
    if (v == 0u || (v & (v - 1u)) != 0u) return -1;
    int k = 0;
    while (v > 1u) { v >>= 1; k++; }
    return k;
}

typedef struct {
    int tz;         /* trailing left shift: result <<= tz */
    int d1, sub1;   /* step 1: (x << d1) +/- x, or d1 == 0 if pure pow2/neg */
    int d2, sub2;   /* optional step 2: (x << d2) +/- x (e.g. *25 = *5 then *5) */
    bool neg;       /* negate 32-bit result at the end */
} acc_mul_plan_t;

static int acc_long_shift_bytes(int k) {
    k &= 31;
    if (k == 0) return 0;
    if (k == 8) return 16;
    if (k >= 16) return 8;
    if (k <= 3) return 2 + 3 * k;
    return 12;
}
static int acc_long_plan_bytes(const acc_mul_plan_t *mp) {
    int bytes = 0;
    if (mp->d1 == 16) bytes += 12;
    else if (mp->d1 > 0) bytes += 8 + acc_long_shift_bytes(mp->d1) + 8;
    if (mp->d2 > 0) bytes += 6 + acc_long_shift_bytes(mp->d2) + 8;
    if (mp->tz > 0) bytes += acc_long_shift_bytes(mp->tz);
    if (mp->neg) bytes += 16;
    return bytes;
}


static bool acc_odd_2term(uint32_t odd, int *out_d, int *out_sub) {
    static const int ds[] = { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16 };
    for (int i = 0; i < (int)(sizeof(ds) / sizeof(ds[0])); i++) {
        int d = ds[i];
        uint32_t p = 1u << d;
        if (odd == p + 1u) { *out_d = d; *out_sub = 0; return true; }
        if (odd == p - 1u) { *out_d = d; *out_sub = 1; return true; }
    }
    return false;
}

static bool acc_wide_mul_plan_pos(uint32_t v, bool allow_2step, acc_mul_plan_t *p) {
    if (v <= 1u) return false;
    int tz = 0;
    while ((v & 1u) == 0u) { v >>= 1; tz++; }
    if (v == 1u) {
        p->tz = tz; p->d1 = 0; p->sub1 = 0; p->d2 = 0; p->sub2 = 0; p->neg = false;
        return true;
    }
    int d1 = 0, sub1 = 0;
    if (acc_odd_2term(v, &d1, &sub1)) {
        p->tz = tz; p->d1 = d1; p->sub1 = sub1; p->d2 = 0; p->sub2 = 0; p->neg = false;
        return true;
    }
    if (allow_2step) {
        static const struct { uint32_t f; int d; int sub; } fs[] = {
            { 3u, 1, 0 }, { 5u, 2, 0 }, { 7u, 3, 1 }, { 9u, 3, 0 }
        };
        for (int i = 0; i < 4; i++) {
            if (v % fs[i].f == 0u) {
                uint32_t q = v / fs[i].f;
                for (int j = i; j < 4; j++) {
                    if (q == fs[j].f) {
                        p->tz = tz;
                        p->d1 = fs[i].d; p->sub1 = fs[i].sub;
                        p->d2 = fs[j].d; p->sub2 = fs[j].sub;
                        p->neg = false;
                        return true;
                    }
                }
            }
        }
    }
    return false;
}

/* Plan a compact 32-bit constant multiply as shift-add/sub steps. */
static bool acc_wide_mul_plan(uint32_t v, acc_mul_plan_t *p) {
    if (v == 0xFFFFFFFFu) {
        p->tz = 0; p->d1 = 0; p->sub1 = 0; p->d2 = 0; p->sub2 = 0; p->neg = true;
        return true;
    }
    if (acc_wide_mul_plan_pos(v, true, p)) return true;
    if ((v & 0x80000000u) != 0u) {
        uint32_t mag = 0u - v;
        if (acc_wide_mul_plan_pos(mag, false, p)) {
            p->neg = true;
            return true;
        }
    }
    return false;
}

/* A long widened from a word in the direct page. */
static bool acc_wide_word_dp(const ax_t *l) {
    return l->n->opcode == PC_CNV && l->l && is_word((cg_type_t)l->n->q) &&
           is_word(l->l->n->optype) &&
           (l->l->n->opcode == PC_LOD || l->l->n->opcode == PC_LOP);
}

/* DP temp words needed by acc_wide_inline(x), or -1 if x is not inlined. */
static int acc_wide_inline_temps(const ax_t *x, const ax_t **out_l) {
    int op = x->n->opcode;
    const ax_t *l = x->l;
    uint32_t v;
    if ((op == PC_MPL || op == PC_UML) && acc_const(x->l, &v) && !acc_const(x->r, &v))
        l = x->r;
    if (!acc_const(l == x->l ? x->r : x->l, &v)) return -1;
    switch (op) {
    case PC_SLL: case PC_SLR: case PC_SAR: {
        int k = (int)(v & 31u);
        if (out_l) *out_l = l;
        return (k >= 1 && k <= 15) ? 1 : 0;
    }
    case PC_UDL: {
        int k = acc_pow2_u32(v);
        if (k < 0) return -1;
        if (out_l) *out_l = l;
        return (k >= 1 && k <= 15) ? 1 : 0;
    }
    case PC_ULM:
        if (acc_pow2_u32(v) < 0) return -1;
        if (out_l) *out_l = l;
        return 0;
    case PC_MPL: case PC_UML: {
        if (v == 0u || v == 1u) {
            if (out_l) *out_l = l;
            return 0;
        }
        int k = acc_pow2_u32(v);
        if (k >= 1) {
            /* Bytes of the inline shift, with the operand load and the Y
             * save it needs, against the 16-byte call sequence. */
            int ib;
            if (k == 1) ib = 13;
            else if (k == 2) ib = 16;
            else if (k == 8) ib = 25;
            else if (k < 16) ib = 19;
            else if (k <= 23) ib = 8 + (k - 16);
            else if (k <= 30) ib = 12 + (k - 24);
            else ib = 13;
            if (!cg_const_inline_allowed(ib, 16)) return -1;
            if (out_l) *out_l = l;
            return (k <= 15) ? 1 : 0;
        }
        acc_mul_plan_t mp;
        if (acc_wide_mul_plan(v, &mp)) {
            if (!cg_const_inline_allowed(acc_long_plan_bytes(&mp), 16)) return -1;
            place_t gp;
            int need = 0;
            if (mp.d2 > 0) {
                need = 3;
            } else if (mp.d1 == 16) {
                need = (is_wide_dp(l) || acc_wide_global(l, &gp)) ? 0 : 1;
            } else if (mp.d1 > 0) {
                if (is_wide_dp(l) || acc_wide_global(l, &gp)) need = 1;
                else if (acc_wide_word_dp(l))
                    need = cg_type_is_unsigned((cg_type_t)l->n->q) ? 1 : 2;
                else need = 3;
            }
            if (mp.tz >= 1 && mp.tz <= 15 && need < 1) need = 1;
            if (out_l) *out_l = l;
            return need;
        }
        if (!cg_const_inline_allowed(acc_binary_long_mul_bytes(v), 10)) return -1;
        if (out_l) *out_l = l;
        return 3; /* binary shift-add saves operand and product high */
    }
    default:
        return -1;
    }
}

static void acc_wlabel(cg_emitter_t *e, const char *branch, int id) {
    char buf[48];
    if (branch) snprintf(buf, sizeof(buf), "        %s _ACV%d", branch, id);
    else snprintf(buf, sizeof(buf), "_ACV%d", id);
    cg_emit_raw(e, buf);
}

/* Arithmetic right shift of A by r bits. */
static void acc_sar_a(cg_emitter_t *e, int r) {
    if (r <= 0) return;
    if (r <= 2) {
        for (int i = 0; i < r; i++) {
            cg_emit_immediate(e, "CMP", 0x8000);
            cg_emit_raw(e, "        ROR A");
        }
        return;
    }
    int id = acc_label_seq++;
    cg_emit_immediate(e, "LDY", r);
    acc_wlabel(e, NULL, id);
    cg_emit_immediate(e, "CMP", 0x8000);
    cg_emit_raw(e, "        ROR A");
    cg_emit_implied(e, "DEY");
    acc_wlabel(e, "BNE", id);
}

/* X = the sign of A (0 or $FFFF); A is kept. */
static void acc_sign_x(cg_emitter_t *e) {
    cg_emit_immediate(e, "LDX", 0);
    cg_emit_implied(e, "TAY");
    acc_skip(e, "BPL", "DEX");
}

/* Shift 32-bit value in A (low) and X (high) by constant k (0..31).
 * Uses direct-page scratch word tmp_dp when k is in 1..15. */
static void acc_emit_wide_shift(cg_emitter_t *e, int op, int k, int tmp_dp) {
    k &= 31;
    if (k == 0) return;

    if (op == PC_SLL) {
        if (k >= 16) {
            if (k == 31) {
                cg_emit_raw(e, "        LSR A");
                cg_emit_immediate(e, "LDA", 0);
                cg_emit_raw(e, "        ROR A");
            } else if (k >= 24) {
                cg_emit_implied(e, "XBA");
                cg_emit_immediate(e, "AND", 0xFF00);
                for (int i = 0; i < k - 24; i++) cg_emit_raw(e, "        ASL A");
            } else {
                for (int i = 0; i < k - 16; i++) cg_emit_raw(e, "        ASL A");
            }
            cg_emit_implied(e, "TAX");
            cg_emit_immediate(e, "LDA", 0);
            return;
        }
        if (k == 8) {
            cg_emit_implied(e, "XBA");
            cg_emit_implied(e, "TAY");
            cg_emit_immediate(e, "AND", 0x00FF);
            acc_direct(e, "STA", tmp_dp);
            cg_emit_implied(e, "TXA");
            cg_emit_implied(e, "XBA");
            cg_emit_immediate(e, "AND", 0xFF00);
            acc_direct(e, "ORA", tmp_dp);
            cg_emit_implied(e, "TAX");
            cg_emit_implied(e, "TYA");
            cg_emit_immediate(e, "AND", 0xFF00);
            return;
        }
        acc_direct(e, "STX", tmp_dp);
        if (k <= 3) {
            for (int i = 0; i < k; i++) {
                cg_emit_raw(e, "        ASL A");
                acc_direct(e, "ROL", tmp_dp);
            }
        } else {
            int id = acc_label_seq++;
            cg_emit_immediate(e, "LDY", k);
            acc_wlabel(e, NULL, id);
            cg_emit_raw(e, "        ASL A");
            acc_direct(e, "ROL", tmp_dp);
            cg_emit_implied(e, "DEY");
            acc_wlabel(e, "BNE", id);
        }
        acc_direct(e, "LDX", tmp_dp);
        return;
    }

    if (op == PC_SLR) {
        if (k >= 16) {
            cg_emit_implied(e, "TXA");
            if (k == 31) {
                cg_emit_raw(e, "        ASL A");
                cg_emit_immediate(e, "LDA", 0);
                cg_emit_raw(e, "        ROL A");
            } else if (k >= 24) {
                cg_emit_implied(e, "XBA");
                cg_emit_immediate(e, "AND", 0x00FF);
                for (int i = 0; i < k - 24; i++) cg_emit_raw(e, "        LSR A");
            } else {
                for (int i = 0; i < k - 16; i++) cg_emit_raw(e, "        LSR A");
            }
            cg_emit_immediate(e, "LDX", 0);
            return;
        }
        if (k == 8) {
            cg_emit_implied(e, "XBA");
            cg_emit_immediate(e, "AND", 0x00FF);
            acc_direct(e, "STA", tmp_dp);
            cg_emit_implied(e, "TXA");
            cg_emit_implied(e, "XBA");
            cg_emit_implied(e, "TAY");
            cg_emit_immediate(e, "AND", 0x00FF);
            cg_emit_implied(e, "TAX");
            cg_emit_implied(e, "TYA");
            cg_emit_immediate(e, "AND", 0xFF00);
            acc_direct(e, "ORA", tmp_dp);
            return;
        }
        acc_direct(e, "STX", tmp_dp);
        if (k <= 3) {
            for (int i = 0; i < k; i++) {
                acc_direct(e, "LSR", tmp_dp);
                cg_emit_raw(e, "        ROR A");
            }
        } else {
            int id = acc_label_seq++;
            cg_emit_immediate(e, "LDY", k);
            acc_wlabel(e, NULL, id);
            acc_direct(e, "LSR", tmp_dp);
            cg_emit_raw(e, "        ROR A");
            cg_emit_implied(e, "DEY");
            acc_wlabel(e, "BNE", id);
        }
        acc_direct(e, "LDX", tmp_dp);
        return;
    }

    /* PC_SAR: arithmetic right shift */
    if (k == 31) {
        cg_emit_implied(e, "TXA");
        acc_sign_x(e);
        cg_emit_implied(e, "TXA");
        return;
    }
    if (k >= 24) {
        int id = acc_label_seq++;
        cg_emit_implied(e, "TXA");
        cg_emit_implied(e, "XBA");
        cg_emit_immediate(e, "AND", 0x00FF);
        cg_emit_immediate(e, "LDX", 0);
        cg_emit_immediate(e, "BIT", 0x0080);
        acc_wlabel(e, "BEQ", id);
        cg_emit_immediate(e, "ORA", 0xFF00);
        cg_emit_implied(e, "DEX");
        acc_wlabel(e, NULL, id);
        acc_sar_a(e, k - 24);
        return;
    }
    if (k >= 16) {
        cg_emit_implied(e, "TXA");
        acc_sar_a(e, k - 16);
        acc_sign_x(e);
        return;
    }
    if (k == 8) {
        int id = acc_label_seq++;
        cg_emit_implied(e, "XBA");
        cg_emit_immediate(e, "AND", 0x00FF);
        acc_direct(e, "STA", tmp_dp);
        cg_emit_implied(e, "TXA");
        cg_emit_implied(e, "XBA");
        cg_emit_implied(e, "TAY");
        cg_emit_immediate(e, "AND", 0x00FF);
        cg_emit_immediate(e, "BIT", 0x0080);
        acc_wlabel(e, "BEQ", id);
        cg_emit_immediate(e, "ORA", 0xFF00);
        acc_wlabel(e, NULL, id);
        cg_emit_implied(e, "TAX");
        cg_emit_implied(e, "TYA");
        cg_emit_immediate(e, "AND", 0xFF00);
        acc_direct(e, "ORA", tmp_dp);
        return;
    }
    acc_direct(e, "STA", tmp_dp);
    cg_emit_implied(e, "TXA");
    if (k <= 2) {
        for (int i = 0; i < k; i++) {
            cg_emit_immediate(e, "CMP", 0x8000);
            cg_emit_raw(e, "        ROR A");
            acc_direct(e, "ROR", tmp_dp);
        }
    } else {
        int id = acc_label_seq++;
        cg_emit_immediate(e, "LDY", k);
        acc_wlabel(e, NULL, id);
        cg_emit_immediate(e, "CMP", 0x8000);
        cg_emit_raw(e, "        ROR A");
        acc_direct(e, "ROR", tmp_dp);
        cg_emit_implied(e, "DEY");
        acc_wlabel(e, "BNE", id);
    }
    cg_emit_implied(e, "TAX");
    acc_direct(e, "LDA", tmp_dp);
}

/* A long in A and X masked by a constant. */
static void acc_wide_mask(cg_emitter_t *e, uint32_t mask) {
    uint16_t lo = (uint16_t)(mask & 0xFFFFu);
    uint16_t hi = (uint16_t)(mask >> 16);
    if (lo == 0u) cg_emit_immediate(e, "LDA", 0);
    else if (lo != 0xFFFFu) cg_emit_immediate(e, "AND", (int32_t)lo);
    if (hi == 0u) {
        cg_emit_immediate(e, "LDX", 0);
    } else if (hi != 0xFFFFu) {
        cg_emit_implied(e, "TAY");
        cg_emit_implied(e, "TXA");
        cg_emit_immediate(e, "AND", (int32_t)hi);
        cg_emit_implied(e, "TAX");
        cg_emit_implied(e, "TYA");
    }
}

/* Inline constant 32-bit shifts, unsigned power-of-2 div/mod, and compact
 * constant multiplies into A (low) and X (high). */
static bool acc_wide_inline(cg_emitter_t *e, const acc_t *a, const ax_t *x, int depth) {
    int op = x->n->opcode;
    const ax_t *l = NULL;
    uint32_t v = 0;
    if (acc_wide_inline_temps(x, &l) < 0) return false;
    acc_const(l == x->l ? x->r : x->l, &v);

    switch (op) {
    case PC_SLL: case PC_SLR: case PC_SAR:
        acc_eval_wide(e, a, l, depth);
        acc_emit_wide_shift(e, op, (int)(v & 31u), dp_temp(a, depth));
        return true;

    case PC_UDL:
        acc_eval_wide(e, a, l, depth);
        acc_emit_wide_shift(e, PC_SLR, acc_pow2_u32(v), dp_temp(a, depth));
        return true;

    case PC_ULM:
        acc_eval_wide(e, a, l, depth);
        acc_wide_mask(e, v - 1u);
        return true;

    case PC_MPL: case PC_UML: {
        acc_eval_wide(e, a, l, depth);
        if (v == 0u) {
            cg_emit_immediate(e, "LDA", 0);
            cg_emit_immediate(e, "LDX", 0);
            return true;
        }
        if (v == 1u) return true;
        int k = acc_pow2_u32(v);
        if (k >= 1) {
            acc_emit_wide_shift(e, PC_SLL, k, dp_temp(a, depth));
            return true;
        }
        acc_mul_plan_t mp;
        place_t gp;
        memset(&gp, 0, sizeof(gp));
        if (!acc_wide_mul_plan(v, &mp)) {
            /* Binary shift-add. tb: saved low, tb+2: saved high, tb+4: product high. */
            int tb = dp_temp(a, depth);
            int top = 31;
            while (top > 0 && ((v >> top) & 1u) == 0u) top--;
            acc_direct(e, "STA", tb);
            cg_emit_implied(e, "TXA");
            acc_direct(e, "STA", tb + 2);
            acc_direct(e, "STX", tb + 4);
            acc_direct(e, "LDA", tb);
            for (int b = top - 1; b >= 0; b--) {
                cg_emit_raw(e, "        ASL A");
                acc_direct(e, "ROL", tb + 4);
                if ((v >> b) & 1u) {
                    cg_emit_implied(e, "CLC");
                    acc_direct(e, "ADC", tb);
                    cg_emit_implied(e, "TAY");
                    acc_direct(e, "LDA", tb + 4);
                    acc_direct(e, "ADC", tb + 2);
                    acc_direct(e, "STA", tb + 4);
                    cg_emit_implied(e, "TYA");
                }
            }
            acc_direct(e, "LDX", tb + 4);
            return true;
        }
        acc_wide_mul_plan(v, &mp);
        if (!cg_const_inline_allowed(acc_long_plan_bytes(&mp), 16)) return false;
        bool dp = is_wide_dp(l);
        bool gl = !dp && acc_wide_global(l, &gp);
        bool wdp = !dp && !gl && acc_wide_word_dp(l);

        if (mp.d1 == 16) {
            int t_lo = dp ? dp_of(a, l->n) : dp_temp(a, depth);
            if (!dp && !gl) acc_direct(e, "STA", t_lo);
            if (!mp.sub1) {
                /* x * 65537: the low word is x's, the high word hi + lo. */
                cg_emit_implied(e, "TAY");
                cg_emit_implied(e, "TXA");
                cg_emit_implied(e, "CLC");
            } else {
                /* x * 65535: (x << 16) - x. */
                cg_emit_immediate(e, "LDA", 0);
                cg_emit_implied(e, "SEC");
                if (gl) acc_global(e, "SBC", gp.name, gp.off, gp.far);
                else acc_direct(e, "SBC", t_lo);
                cg_emit_implied(e, "TAY");
                cg_emit_implied(e, "TXA");
                cg_emit_immediate(e, "EOR", 0xFFFF);
            }
            if (gl) acc_global(e, "ADC", gp.name, gp.off, gp.far);
            else acc_direct(e, "ADC", t_lo);
            cg_emit_implied(e, "TAX");
            cg_emit_implied(e, "TYA");
        } else if (mp.d1 > 0) {
            const char *mn = mp.sub1 ? "SBC" : "ADC";
            int t_lo = 0, t_hi = 0, t_sh;
            bool zero_hi = false;
            if (dp) {
                t_lo = dp_of(a, l->n);
                t_hi = t_lo + 2;
                t_sh = dp_temp(a, depth);
            } else if (gl) {
                t_sh = dp_temp(a, depth);
            } else if (wdp) {
                t_lo = dp_of(a, l->l->n);
                t_sh = dp_temp(a, depth);
                if (cg_type_is_unsigned((cg_type_t)l->n->q)) {
                    zero_hi = true;
                } else {
                    t_hi = t_sh + 2;
                    acc_direct(e, "STX", t_hi);
                }
            } else {
                t_lo = dp_temp(a, depth);
                t_hi = t_lo + 2;
                t_sh = t_lo + 4;
                acc_direct(e, "STA", t_lo);
                acc_direct(e, "STX", t_hi);
            }
            acc_emit_wide_shift(e, PC_SLL, mp.d1, t_sh);
            cg_emit_implied(e, mp.sub1 ? "SEC" : "CLC");
            if (gl) acc_global(e, mn, gp.name, gp.off, gp.far);
            else acc_direct(e, mn, t_lo);
            cg_emit_implied(e, "TAY");
            cg_emit_implied(e, "TXA");
            if (gl) acc_global(e, mn, gp.name, gp.off + 2, gp.far);
            else if (zero_hi) cg_emit_immediate(e, mn, 0);
            else acc_direct(e, mn, t_hi);
            cg_emit_implied(e, "TAX");
            cg_emit_implied(e, "TYA");
        }
        if (mp.d2 > 0) {
            const char *mn2 = mp.sub2 ? "SBC" : "ADC";
            int t_lo = dp_temp(a, depth);
            int t_hi = t_lo + 2;
            int t_sh = t_lo + 4;
            acc_direct(e, "STA", t_lo);
            acc_direct(e, "STX", t_hi);
            acc_emit_wide_shift(e, PC_SLL, mp.d2, t_sh);
            cg_emit_implied(e, mp.sub2 ? "SEC" : "CLC");
            acc_direct(e, mn2, t_lo);
            cg_emit_implied(e, "TAY");
            cg_emit_implied(e, "TXA");
            acc_direct(e, mn2, t_hi);
            cg_emit_implied(e, "TAX");
            cg_emit_implied(e, "TYA");
        }
        if (mp.tz > 0)
            acc_emit_wide_shift(e, PC_SLL, mp.tz, dp_temp(a, depth));
        if (mp.neg) {
            cg_emit_immediate(e, "EOR", 0xFFFF);
            cg_emit_implied(e, "CLC");
            cg_emit_immediate(e, "ADC", 1);
            cg_emit_implied(e, "TAY");
            cg_emit_implied(e, "TXA");
            cg_emit_immediate(e, "EOR", 0xFFFF);
            cg_emit_immediate(e, "ADC", 0);
            cg_emit_implied(e, "TAX");
            cg_emit_implied(e, "TYA");
        }
        return true;
    }

    default:
        return false;
    }
}

/* One operand of a long + or - of two longs.  The index of an array of
 * larger elements (PC_PXA) is scaled as a long.
 *
 * Ledger CG-acc-index.  A word index was shifted as a word and widened after:
 * the sign came from the shifted value and the bits shifted out were lost, so
 * `a[i]` for an int array with i = 20000 addressed a - 25536 bytes (offset
 * $9C40 widened negative) and a long array lost bit 16.  It is widened by its
 * own sign first.  For 2-byte elements the high word is then only that sign
 * (or, unsigned, the bit shifted out); wider elements, and an index that is a
 * long (NuMustang checksum.c: `data7FF[addr & 0xF]`, addr unsigned long),
 * shift the high word through the scratch word at `depth`. */
static void acc_eval_term(cg_emitter_t *e, const acc_t *a, const ax_t *x, const ax_t *term,
                          int depth) {
    int shift = x->n->opcode == PC_PXA && term == x->r ? acc_shift_of((int)x->n->q) : 0;
    if (!shift) {
        acc_eval_wide(e, a, term, depth);
        return;
    }
    bool word = term->n->opcode == PC_CNV && is_word((cg_type_t)term->n->q);
    if (word) {
        bool sgn = !cg_type_is_unsigned((cg_type_t)term->n->q);
        acc_eval(e, a, term->l, depth);
        cg_emit_immediate(e, "LDX", 0);
        if (sgn) {
            cg_emit_implied(e, "TAY");
            acc_skip(e, "BPL", "DEX");
        }
        if (shift == 1) {
            cg_emit_raw(e, "        ASL A");
            if (!sgn) acc_skip(e, "BCC", "INX");
            return;
        }
    } else {
        acc_eval_wide(e, a, term, depth);
    }
    acc_direct(e, "STX", dp_temp(a, depth));
    for (int k = 0; k < shift; k++) {
        cg_emit_raw(e, "        ASL A");
        acc_direct(e, "ROL", dp_temp(a, depth));
    }
    acc_direct(e, "LDX", dp_temp(a, depth));
}

/* Evaluate a long into A (low) and X (high). */
static void acc_eval_wide(cg_emitter_t *e, const acc_t *a, const ax_t *x, int depth) {
    const cg_ir_node_t *n = x->n;
    uint32_t v;
    if (is_joined(x)) return;           /* already in A and X */
    if (is_laddr(x)) {
        acc_laddr(e, a, x);
        cg_emit_immediate(e, "LDX", 0);
        return;
    }
    if (is_gaddr(x)) {
        acc_gaddr(e, x, "LDA #", "LDX #^");
        return;
    }
    if (acc_const(x, &v)) {
        cg_emit_immediate(e, "LDX", (int32_t)(v >> 16));
        cg_emit_immediate(e, "LDA", (int32_t)(v & 0xFFFFu));
        return;
    }
    switch (n->opcode) {
    case PC_LOD: case PC_LOP:
        acc_direct(e, "LDX", dp_of(a, n) + 2);
        acc_direct(e, "LDA", dp_of(a, n));
        break;
    case PC_LDO:
        acc_global_hi(e, n->str, 0, n->s != 0);
        acc_global(e, "LDA", n->str, 0, n->s != 0);
        break;
    case PC_CNV:                /* a word or a char widened */
        if (is_byte_t((cg_type_t)n->q)) acc_widen_byte(e, a, x->l, (cg_type_t)n->q, depth);
        else acc_eval(e, a, x->l, depth);
        cg_emit_immediate(e, "LDX", 0);
        if (!cg_type_is_unsigned((cg_type_t)n->q)) {
            cg_emit_implied(e, "TAY");
            acc_skip(e, "BPL", "DEX");
        }
        break;
    case PC_CUP: case PC_TBOX: case PC_CUI:
        acc_call(e, a, x, depth);
        break;
    case PC_INC: case PC_DEC: {         /* a long and a constant */
        bool add = n->opcode == PC_INC;
        acc_eval_wide(e, a, x->l, depth);
        acc_wide_addk(e, add, (uint32_t)n->q);
        break;
    }
    case PC_IND:
        acc_load(e, a, x, depth);
        break;
    case PC_MPL: case PC_UML: case PC_DVL: case PC_UDL: case PC_MDL: case PC_ULM:
    case PC_SLL: case PC_SLR: case PC_SAR:
        if (!acc_wide_inline(e, a, x, depth)) {
            acc_runtime(e, a, x, depth);
            cg_emit_implied(e, "PLA");
            cg_emit_implied(e, "PLX");
        }
        break;
    case PC_BNL: case PC_BOL: case PC_BXL: {
        const char *op = n->opcode == PC_BNL ? "AND" : n->opcode == PC_BOL ? "ORA" : "EOR";
        const ax_t *l, *r;
        acc_logic_sides(x, &l, &r);
        if (acc_const(r, &v)) {         /* word by word, as Apple's $0D78 */
            uint32_t sv = 0;
            if (n->opcode == PC_BNL && (v == 0xFFu || v == 0x0Fu) &&
                l->n->opcode == PC_SLR && acc_const(l->r, &sv)) {
                int k = (int)(sv & 31u);
                acc_eval_wide(e, a, l->l, depth);
                if (v == 0xFFu && (k == 0 || k == 8 || k == 16 || k == 24)) {
                    if (k == 8) {
                        cg_emit_implied(e, "XBA");
                    } else if (k == 16) {
                        cg_emit_implied(e, "TXA");
                    } else if (k == 24) {
                        cg_emit_implied(e, "TXA");
                        cg_emit_implied(e, "XBA");
                    }
                    cg_emit_immediate(e, "AND", 0x00FF);
                    cg_emit_immediate(e, "LDX", 0);
                    break;
                }
                if (v == 0x0Fu && (k % 4) == 0) {
                    if (k >= 16) cg_emit_implied(e, "TXA");
                    if (k == 8 || k == 12 || k == 24 || k == 28) cg_emit_implied(e, "XBA");
                    int sh = k & 7;
                    if (k == 12 || k == 28) sh = 4;
                    if (k == 8 || k == 24) sh = 0;
                    for (int i = 0; i < sh; i++) cg_emit_raw(e, "        LSR A");
                    cg_emit_immediate(e, "AND", 0x000F);
                    cg_emit_immediate(e, "LDX", 0);
                    break;
                }
            }
            acc_eval_wide(e, a, l, depth);
            cg_emit_immediate(e, op, (int32_t)(v & 0xFFFFu));
            acc_wide_hi(e, x, op, HI_IMM, 0, NULL, 0, false, v >> 16);
        } else {
            int lo;
            if (is_wide_dp(r)) {
                lo = dp_of(a, r->n);
                acc_eval_wide(e, a, l, depth);
            } else {
                acc_sumdest_t sd;
                lo = dp_temp(a, depth);
                sd = acc_sd_dp(r, lo);
                acc_eval_wide(e, a, r, depth);
                if (!acc_sd_end(sd)) {
                    acc_direct(e, "STA", lo);
                    acc_direct(e, "STX", lo + 2);
                }
                acc_eval_wide(e, a, l, depth + 2);
            }
            acc_direct(e, op, lo);
            acc_wide_hi(e, x, op, HI_DP, lo + 2, NULL, 0, false, 0);
        }
        break;
    }
    case PC_BTL: case PC_NGL:
        acc_eval_wide(e, a, x->l, depth);
        cg_emit_immediate(e, "EOR", 0xFFFF);
        if (n->opcode == PC_NGL) {
            cg_emit_implied(e, "CLC");
            cg_emit_immediate(e, "ADC", 1);
        }
        cg_emit_implied(e, "TAY");
        cg_emit_implied(e, "TXA");
        cg_emit_immediate(e, "EOR", 0xFFFF);
        if (n->opcode == PC_NGL) cg_emit_immediate(e, "ADC", 0);
        cg_emit_implied(e, "TAX");
        cg_emit_implied(e, "TYA");
        break;
    default: {                  /* PC_ADL, PC_ADI, PC_SBL, PC_PXA */
        bool add = !acc_subtracts(x);
        uint32_t k;
        if (!acc_const(x->r, &v)) {
            /* Two longs, in line. */
            const ax_t *l, *r;
            int lo;
            place_t gp;
            acc_sum_sides(x, &l, &r);
            if (x->n->opcode != PC_PXA && acc_wide_global(r, &gp)) {
                /* CG-acc-sumglobal: a global, from where it is. */
                acc_eval_term(e, a, x, l, depth);
                cg_emit_implied(e, add ? "CLC" : "SEC");
                acc_global(e, add ? "ADC" : "SBC", gp.name, gp.off, gp.far);
                acc_wide_hi(e, x, add ? "ADC" : "SBC", HI_GLOBAL, 0, gp.name, gp.off + 2,
                            gp.far, 0);
                break;
            }
            /* A scaled index is not added from where it is (CG-acc-index). */
            if (is_wide_dp(r) && !acc_scaled_wide(x, r)) {
                lo = dp_of(a, r->n);
                acc_eval_term(e, a, x, l, depth);
            } else {
                acc_sumdest_t sd;
                lo = dp_temp(a, depth);
                /* A scaled index is shifted in A and X after it is made: it
                 * cannot store itself (test_acc_index fill(), d7[addr & 0xF]). */
                sd = acc_sd_dp(x->n->opcode == PC_PXA && acc_shift_of((int)x->n->q) ? NULL : r,
                               lo);
                acc_eval_term(e, a, x, r, depth);
                if (!acc_sd_end(sd)) {
                    acc_direct(e, "STA", lo);
                    acc_direct(e, "STX", lo + 2);
                }
                acc_eval_term(e, a, x, l, depth + 2);
            }
            cg_emit_implied(e, add ? "CLC" : "SEC");
            acc_direct(e, add ? "ADC" : "SBC", lo);
            acc_wide_hi(e, x, add ? "ADC" : "SBC", HI_DP, lo + 2, NULL, 0, false, 0);
            break;
        }
        k = acc_addend(x);
        if (x->n->opcode == PC_PXA && x->n->r) k = 0u - k;     /* the magnitude; `add` is false */
        if (k == 0) {
            acc_eval_wide(e, a, x->l, depth);
        } else if (is_wide_dp(x->l) && !acc_wide_inca(add, k)) {
            acc_direct(e, "LDA", dp_of(a, x->l->n));
            cg_emit_implied(e, add ? "CLC" : "SEC");
            cg_emit_immediate(e, add ? "ADC" : "SBC", (int32_t)k);
            acc_direct(e, "LDX", dp_of(a, x->l->n) + 2);
            acc_skip(e, add ? "BCC" : "BCS", add ? "INX" : "DEX");
        } else {
            /* (For INC A the high word is loaded first: LDX would set Z.) */
            acc_eval_wide(e, a, x->l, depth);
            acc_wide_addk(e, add, k);
        }
        break;
    }
    }
}

/* A char widened to a word in A: masked unless it already is, and a signed
 * one sign-extended. */
/* Ledger CG-acc-bytestore.  True while the value being evaluated goes to a
 * char store and only its low byte counts: a char widened then needs no sign
 * extension.  acc_eval keeps it only through operators whose low byte depends
 * only on their operands' low bytes. */
static bool acc_lowbyte;

static void acc_widen_byte(cg_emitter_t *e, const acc_t *a, const ax_t *x, cg_type_t from,
                           int depth) {
    char buf[48];
    acc_eval(e, a, x, depth);
    if (!is_byte_clean(x)) cg_emit_immediate(e, "AND", 0x00FF);
    if (from == CG_TYPE_BYTE && !acc_lowbyte) {
        int id = acc_label_seq++;
        cg_emit_immediate(e, "CMP", 0x0080);
        snprintf(buf, sizeof(buf), "        BCC _ACV%d", id);
        cg_emit_raw(e, buf);
        cg_emit_immediate(e, "ORA", 0xFF00);
        snprintf(buf, sizeof(buf), "_ACV%d", id);
        cg_emit_raw(e, buf);
    }
}

/* Evaluate into A, or into A and X for a long. */
static const char *acc_cond_test(cg_emitter_t *e, const acc_t *a, const ax_t *x, bool sense,
                                 bool loaded, int depth);
static void acc_cond_value(cg_emitter_t *e, const acc_t *a, const ax_t *x, int depth);

static void acc_eval_node(cg_emitter_t *e, const acc_t *a, const ax_t *x, int depth);

/* Does the low byte of `x`'s word depend only on its operands' low bytes? */
static bool lowbyte_passes(const ax_t *x) {
    if (is_wide(x)) return false;
    switch (x->n->opcode) {
    case PC_BIO: case PC_BAD: case PC_BXR: case PC_ADI: case PC_SBI:
        return true;
    case PC_CNV:
        return !is_wide_t((cg_type_t)x->n->q);
    default:
        return false;
    }
}

static void acc_eval(cg_emitter_t *e, const acc_t *a, const ax_t *x, int depth) {
    bool saved = acc_lowbyte;
    if (acc_lowbyte && !lowbyte_passes(x)) acc_lowbyte = false;
    acc_eval_node(e, a, x, depth);
    acc_lowbyte = saved;
}

static void acc_eval_node(cg_emitter_t *e, const acc_t *a, const ax_t *x, int depth) {
    if (is_joined(x)) return;           /* already in A */
    if (is_cond(x)) {                   /* a comparison's 0 or 1 */
        acc_cond_value(e, a, x, depth);
        return;
    }
    if (is_laddr(x)) {
        acc_laddr(e, a, x);
        cg_emit_immediate(e, "LDX", 0);
        return;
    }
    if (is_gaddr(x)) {
        acc_gaddr(e, x, "LDA #", "LDX #^");
        return;
    }
    if (is_wide(x)) {
        acc_eval_wide(e, a, x, depth);
        return;
    }
    if (is_simple(x)) {
        acc_operand(e, a, "LDA", x);
        return;
    }
    if (is_byte(x) && is_byte_clean(x)) {       /* a char loaded: a word, masked */
        switch (x->n->opcode) {
        case PC_LOD: case PC_LOP: acc_direct(e, "LDA", dp_of(a, x->n)); break;
        case PC_LDO: acc_global(e, "LDA", x->n->str, 0, x->n->s != 0); break;
        default:     acc_load(e, a, x, depth); break;
        }
        cg_emit_immediate(e, "AND", 0x00FF);
        return;
    }
    if (x->n->opcode == PC_CNV) {
        cg_type_t from = (cg_type_t)x->n->q;
        if (is_wide_t(from)) {          /* a long narrowed: its low word */
            uint32_t sv = 0;
            const ax_t *sh = x->l;
            /* The sequence leaves one byte, so only a conversion to a byte
             * type may use it.  (unsigned short)(x >> 8) keeps two bytes. */
            if (is_byte_t((cg_type_t)x->n->r) &&
                sh && sh->n->opcode == PC_SLR && acc_const(sh->r, &sv) && ((sv & 31u) == 8u || (sv & 31u) == 16u || (sv & 31u) == 24u)) {
                int k = (int)(sv & 31u);
                acc_eval_wide(e, a, sh->l, depth);
                if (k == 8) {
                    cg_emit_implied(e, "XBA");
                    cg_emit_immediate(e, "AND", 0x00FF);
                } else if (k == 16) {
                    cg_emit_implied(e, "TXA");
                    cg_emit_immediate(e, "AND", 0x00FF);
                } else {
                    cg_emit_implied(e, "TXA");
                    cg_emit_implied(e, "XBA");
                    cg_emit_immediate(e, "AND", 0x00FF);
                }
                return;
            }
            if (is_wide_dp(x->l)) acc_direct(e, "LDA", dp_of(a, x->l->n));
            else acc_eval_wide(e, a, x->l, depth);
        } else if (is_byte_t(from)) {   /* a char widened to a word */
            acc_widen_byte(e, a, x->l, from, depth);
        } else {                        /* a word narrowed: its low byte */
            acc_eval(e, a, x->l, depth);
        }
        return;
    }
    if (x->n->opcode == PC_CUP || x->n->opcode == PC_TBOX || x->n->opcode == PC_GSOS ||
        x->n->opcode == PC_CUI) {
        acc_call(e, a, x, depth);
        return;
    }
    if (x->n->opcode == PC_INC || x->n->opcode == PC_DEC) {
        bool add = x->n->opcode == PC_INC;
        acc_eval(e, a, x->l, depth);
        if (x->n->q == 1) {
            cg_emit_raw(e, add ? "        INC A" : "        DEC A");
        } else {
            cg_emit_implied(e, add ? "CLC" : "SEC");
            cg_emit_immediate(e, add ? "ADC" : "SBC", (int32_t)x->n->q);
        }
        return;
    }
    if (x->n->opcode == PC_IND) {
        acc_load(e, a, x, depth);
        return;
    }
    if (x->n->opcode == PC_NGI) {
        acc_eval(e, a, x->l, depth);
        cg_emit_immediate(e, "EOR", 0xFFFF);
        cg_emit_raw(e, "        INC A");
        return;
    }
    if (x->n->opcode == PC_BNT) {
        acc_eval(e, a, x->l, depth);
        cg_emit_immediate(e, "EOR", 0xFFFF);
        return;
    }
    if (acc_rt_name(x->n->opcode)) {
        if (!acc_word_inline(e, a, x, depth)) {
            acc_runtime(e, a, x, depth);
            cg_emit_implied(e, "PLA");
        }
        return;
    }
    switch (x->n->opcode) {
    case PC_BIO: {
        /* Ledger CG-acc-orpush.  MPW IIGS C held a computed right operand of
         * `|` on the stack and ORed it from the frame's top word (Apple's
         * FOLDERPRIV, 15 times: <right> / PHA / <left> / PLX / STX $F6 /
         * ORA $F6).  That word is used only when no live scratch word is at
         * or above it: the ones below `depth` hold pending values. */
        const ax_t *l, *r;
        int top = 0xFB - a->args - 1;
        acc_sides(x, &l, &r);
        if (acc_mpw && !is_simple(r) && dp_temp(a, depth) <= top) {
            char buf[32];
            acc_eval(e, a, r, depth);
            cg_emit_implied(e, "PHA");
            acc_eval(e, a, l, depth);
            cg_emit_implied(e, "PLX");
            snprintf(buf, sizeof(buf), "        STX $%02X", (unsigned)top);
            cg_emit_raw(e, buf);
            acc_direct(e, "ORA", top);
            break;
        }
        acc_binary(e, a, x, NULL, "ORA", depth);
        break;
    }
    case PC_BAD: {
        /* Ledger CG-acc-bytemask.  A char masked within its low 7 bits keeps
         * no bit a sign extension sets: load it zero-extended (Apple's
         * FOLDERPRIV setup_controls: LDA >x / AND #$00FF / AND #$0001). */
        const ax_t *l, *r;
        uint32_t v;
        acc_sides(x, &l, &r);
        if (acc_const(r, &v) && (v & 0xFF80u) == 0 && l->n->opcode == PC_CNV &&
            (cg_type_t)l->n->q == CG_TYPE_BYTE) {
            acc_widen_byte(e, a, l->l, CG_TYPE_UBYTE, depth);
            cg_emit_immediate(e, "AND", (int32_t)v);
            break;
        }
        acc_binary(e, a, x, NULL, "AND", depth);
        break;
    }
    case PC_BXR: acc_binary(e, a, x, NULL, "EOR", depth); break;
    case PC_ADI: acc_binary(e, a, x, "CLC", "ADC", depth); break;
    default:     acc_binary(e, a, x, "SEC", "SBC", depth); break;
    }
}

static void acc_store_place(const as_t *st, place_t *p);

/* The place a load reads: a local, a parameter, a global, or PC_IND's. */
static bool acc_load_place(const ax_t *x, place_t *p) {
    memset(p, 0, sizeof(*p));
    switch (x->n->opcode) {
    case PC_IND: acc_place(x->l, (int)x->n->q, p); return true;
    case PC_LOD: p->kind = PL_DP; p->off = (int)x->n->q; return true;
    case PC_LOP: p->kind = PL_DP; p->off = (int)x->n->q; p->param = true; return true;
    case PC_LDO:
        p->kind = PL_GLOBAL; p->name = x->n->str; p->off = (int)x->n->q;
        p->far = x->n->s != 0;
        return true;
    default: return false;
    }
}

/* Does the condition `x` test the long that the statement `prev` has just
 * stored?  The caller must also check that A and X still hold both words. */
static bool acc_reuse(const as_t *prev, const ax_t *x) {
    place_t ps, pl;
    uint32_t v;
    if (prev->kind != AS_STORE || !is_wide_v(prev->val)) return false;
    if (acc_const(prev->val, &v) && v == 0) return false;      /* stored with STZ */
    acc_store_place(prev, &ps);
    if (ps.kind == PL_PTR) return false;
    if (x->n->opcode == PC_NOT) x = x->l;
    if (is_compare(x->n->opcode) && is_wide_t(x->n->optype)) {
        if (!acc_cmp_zero(x)) return false;
        x = x->l;
    }
    if (!is_wide(x) || !acc_load_place(x, &pl)) return false;
    if (ps.kind != pl.kind || ps.off != pl.off) return false;
    if (ps.kind == PL_DP) return ps.param == pl.param;
    return ps.name && pl.name && strcmp(ps.name, pl.name) == 0;
}

/* A branch to local label `target`, or to `_ACV<target>` when `raw`. */
static void acc_long_br(cg_emitter_t *e, const char *mn, int target, bool raw) {
    char buf[48];
    if (!raw) {
        cg_emit_branch_local(e, mn, target);
        return;
    }
    snprintf(buf, sizeof(buf), "        %s _ACV%d", mn, target);
    cg_emit_raw(e, buf);
}

/* Jump to local label `target` (`_ACV<target>` when `raw`) when the comparison
 * `x` of two longs is `sense`, from scratch word `depth` up (ledger
 * CG-acc-longval: as a value, at the depth the value is needed). */
static void acc_cond_long(cg_emitter_t *e, const acc_t *a, const ax_t *x, bool sense,
                          int target, int depth, bool raw) {
    char buf[48];
    const ax_t *l, *r;
    int op = x->n->opcode, lo = 0;
    uint32_t v = 0;
    bool konst;
    acc_long_cmp_sides(x, &l, &r);
    konst = acc_const(r, &v);
    if (konst || is_wide_dp(r)) {
        if (!konst) lo = dp_of(a, r->n);
        acc_eval_wide(e, a, l, depth);
    } else {
        acc_sumdest_t sd;
        lo = dp_temp(a, depth);
        sd = acc_sd_dp(r, lo);
        acc_eval_wide(e, a, r, depth);
        if (!acc_sd_end(sd)) {
            acc_direct(e, "STA", lo);
            acc_direct(e, "STX", lo + 2);
        }
        acc_eval_wide(e, a, l, depth + 2);
    }
    if (konst) cg_emit_immediate(e, "CMP", (int32_t)(v & 0xFFFFu));
    else acc_direct(e, "CMP", lo);
    if (op == PC_EQU || op == PC_NEQ) {
        int id = acc_label_seq++;
        bool equal = (op == PC_EQU) == sense;       /* jump when they are equal */
        if (equal) {
            snprintf(buf, sizeof(buf), "        BNE _ACV%d", id);
            cg_emit_raw(e, buf);
        } else {
            acc_long_br(e, "BNE", target, raw);
        }
        if (konst) cg_emit_immediate(e, "CPX", (int32_t)(v >> 16));
        else acc_direct(e, "CPX", lo + 2);
        acc_long_br(e, equal ? "BEQ" : "BNE", target, raw);
        if (equal) {
            snprintf(buf, sizeof(buf), "_ACV%d", id);
            cg_emit_raw(e, buf);
        }
        return;
    }
    /* `>=` (or `<=` exchanged) is true when left >= right. */
    bool geq = op == PC_GEQ || op == PC_LEQ;
    cg_emit_implied(e, "TXA");
    if (konst) cg_emit_immediate(e, "SBC", (int32_t)(v >> 16));
    else acc_direct(e, "SBC", lo + 2);
    if (cg_type_is_unsigned(x->n->optype) || x->n->optype == CG_TYPE_POINTER) {
        acc_long_br(e, geq == sense ? "BCS" : "BCC", target, raw);
    } else {
        int id = acc_label_seq++;
        snprintf(buf, sizeof(buf), "        BVS _ACV%d", id);
        cg_emit_raw(e, buf);
        cg_emit_immediate(e, "EOR", 0x8000);
        snprintf(buf, sizeof(buf), "_ACV%d", id);
        cg_emit_raw(e, buf);                        /* N set: left >= right */
        acc_long_br(e, geq == sense ? "BMI" : "BPL", target, raw);
    }
}

/* Jump to local label `target` when the condition is `sense`.  `loaded`: the
 * long it tests is already in A and X. */
/* Test `x` (not two longs compared) from scratch word `depth` up; the branch
 * taken when it is `sense`. */
static const char *acc_cond_test(cg_emitter_t *e, const acc_t *a, const ax_t *x, bool sense,
                                 bool loaded, int depth) {
    char buf[48];
    const char *br;
    int op = x->n->opcode;
    if (op == PC_NOT) {
        x = x->l;
        sense = !sense;
        op = x->n->opcode;
    }
    if (is_compare(op) && is_wide_t(x->n->optype)) {
        /* A long against zero: the long itself, tested. */
        if (op == PC_EQU) sense = !sense;
        x = x->l;
        op = x->n->opcode;
    }
    if (is_wide_v(x)) {
        if (is_wide_dp(x) && !loaded) {
            acc_direct(e, "LDA", dp_of(a, x->n));
            acc_direct(e, "ORA", dp_of(a, x->n) + 2);
        } else {
            if (!loaded) acc_eval_wide(e, a, x, depth);
            acc_direct(e, "STX", dp_temp(a, depth));
            acc_direct(e, "ORA", dp_temp(a, depth));
        }
        br = sense ? "BNE" : "BEQ";
    } else if (!is_compare(op)) {
        /* Every value form but a call ends in an instruction that sets Z from A. */
        acc_eval(e, a, x, depth);
        if (is_byte(x) && !is_byte_clean(x)) cg_emit_immediate(e, "AND", 0x00FF);
        /* PLY, or the _toolErr store, leaves the flags of something else; so
         * may a long narrowed (CG-acc-staleflags). */
        if (acc_flags_stale(x))
            cg_emit_implied(e, "TAX");
        /* Ledger CG-acc-andtest.  MPW IIGS C moved a tested `&` to Y (Apple's
         * FOLDERPRIV, ten times: AND #$0002 / TAY / BEQ). */
        else if (op == PC_BAD && acc_mpw)
            cg_emit_implied(e, "TAY");
        br = sense ? "BNE" : "BEQ";
    } else if (op == PC_EQU || op == PC_NEQ) {
        acc_binary(e, a, x, NULL, "CMP", depth);
        br = (op == PC_EQU) == sense ? "BEQ" : "BNE";
    } else {
        /* `>=` (or `<=` exchanged) is true when left >= right. */
        bool geq = op == PC_GEQ || op == PC_LEQ;
        if (cg_type_is_unsigned(x->n->optype)) {
            acc_binary(e, a, x, NULL, "CMP", depth);    /* carry set: left >= right */
            br = geq == sense ? "BCS" : "BCC";
        } else {
            int id = acc_label_seq++;
            acc_binary(e, a, x, "SEC", "SBC", depth);
            snprintf(buf, sizeof(buf), "        BVS _ACV%d", id);
            cg_emit_raw(e, buf);
            cg_emit_immediate(e, "EOR", 0x8000);
            snprintf(buf, sizeof(buf), "_ACV%d", id);
            cg_emit_raw(e, buf);                        /* N set: left >= right */
            br = geq == sense ? "BMI" : "BPL";
        }
    }
    return br;
}

/* Ledger CG-acc-staleflags.  May the code that leaves word `x` in A end with
 * an instruction whose flags are not A's?  A call drops its arguments with
 * PLY.  A long narrowed to its low word ends as the long did: LDX, PLX, a
 * PLY.  A word shifted by 0, or multiplied or divided by 1, emits nothing
 * after its operand (acc_word_inline). */
static bool acc_flags_stale(const ax_t *x) {
    uint32_t v;
    int op = x->n->opcode;
    if (op == PC_CUP || op == PC_CUI || op == PC_GSOS || is_joined(x))
        return true;
    if (op == PC_CNV) {
        cg_type_t from = (cg_type_t)x->n->q;
        if (is_wide_t(from)) return !is_wide_dp(x->l);
        if (is_byte_t(from)) return false;
        return acc_flags_stale(x->l);
    }
    if ((op == PC_SHL || op == PC_SHR || op == PC_ASR) && acc_const(x->r, &v) && v == 0)
        return acc_flags_stale(x->l);
    if ((op == PC_MPI || op == PC_UMI || op == PC_UDI) && acc_const(x->r, &v) && v == 1)
        return acc_flags_stale(x->l);
    if ((op == PC_MPI || op == PC_UMI) && acc_const(x->l, &v) && v == 1)
        return acc_flags_stale(x->r);
    return false;
}

static void acc_cond(cg_emitter_t *e, const acc_t *a, const ax_t *x, bool sense, int target,
                     bool loaded) {
    const ax_t *c = x->n->opcode == PC_NOT ? x->l : x;
    if (is_compare(c->n->opcode) && is_wide_t(c->n->optype) && !acc_cmp_zero(c)) {
        acc_cond_long(e, a, c, x == c ? sense : !sense, target, 0, false);
        return;
    }
    /* Ledger CG-acc-ugt.  An unsigned word `>` or `<=` that branches compares
     * in source order, as MPW IIGS C did (Apple's FOLDERPRIV setup_controls,
     * `seeFolders > 3`: LDA $F0 / CMP #$0003 / BEQ else / BCC else).  Taken
     * when left <= right: BEQ and BCC to the target; when left > right: BEQ
     * over a BCS to it. */
    if (acc_mpw && !loaded && (c->n->opcode == PC_GRT || c->n->opcode == PC_LEQ) &&
        cg_type_is_unsigned(c->n->optype) && !is_wide_t(c->n->optype)) {
        bool s = x == c ? sense : !sense;
        bool le = (c->n->opcode == PC_LEQ) == s;      /* taken when left <= right */
        if (is_simple(c->r)) {
            acc_eval(e, a, c->l, 0);
            acc_operand(e, a, "CMP", c->r);
        } else {
            acc_eval(e, a, c->r, 0);
            acc_direct(e, "STA", dp_temp(a, 0));
            acc_eval(e, a, c->l, 1);
            acc_direct(e, "CMP", dp_temp(a, 0));
        }
        if (le) {
            cg_emit_branch_local(e, "BEQ", target);
            cg_emit_branch_local(e, "BCC", target);
        } else {
            char buf[48];
            int id = acc_label_seq++;
            snprintf(buf, sizeof(buf), "        BEQ _ACV%d", id);
            cg_emit_raw(e, buf);
            cg_emit_branch_local(e, "BCS", target);
            snprintf(buf, sizeof(buf), "_ACV%d", id);
            cg_emit_raw(e, buf);
        }
        return;
    }
    cg_emit_branch_local(e, acc_cond_test(e, a, x, sense, loaded, 0), target);
}

/* A comparison's 0 or 1 into A. */
static void acc_cond_value(cg_emitter_t *e, const acc_t *a, const ax_t *x, int depth) {
    char buf[48];
    int t = acc_label_seq++, d = acc_label_seq++;
    const ax_t *c = x->n->opcode == PC_NOT ? x->l : x;
    if (is_compare(c->n->opcode) && is_wide_t(c->n->optype) && !acc_cmp_zero(c)) {
        acc_cond_long(e, a, c, x == c, t, depth, true);
    } else {
        const char *br = acc_cond_test(e, a, x, true, false, depth);
        snprintf(buf, sizeof(buf), "        %s _ACV%d", br, t);
        cg_emit_raw(e, buf);
    }
    cg_emit_immediate(e, "LDA", 0);
    snprintf(buf, sizeof(buf), "        BRA _ACV%d", d);
    cg_emit_raw(e, buf);
    snprintf(buf, sizeof(buf), "_ACV%d", t);
    cg_emit_raw(e, buf);
    cg_emit_immediate(e, "LDA", 1);
    snprintf(buf, sizeof(buf), "_ACV%d", d);
    cg_emit_raw(e, buf);
}

/* The place a store statement writes. */
static void acc_store_place(const as_t *st, place_t *p) {
    if (st->dst) {
        acc_place(st->dst, 0, p);
        return;
    }
    memset(p, 0, sizeof(*p));
    if (st->n->opcode == PC_STR) {
        p->kind = PL_DP;
        p->off = (int)st->n->q;
    } else {                    /* PC_SRO */
        p->kind = PL_GLOBAL;
        p->name = st->n->str;
        p->far = st->n->s != 0;
    }
}

/* The scratch words a statement needs. */
static int acc_stmt_temps(const as_t *st) {
    int t = st->val ? acc_temps(st->val, 0) : 0;
    /* A long is tested through the first scratch word. */
    if (st->kind == AS_CJUMP && t < 1 && acc_cond_wide(st->val)) t = 1;
    if (st->kind == AS_STORE) {
        place_t p;
        acc_store_place(st, &p);
        /* A long through a pointer local may go through a copy too (acc_taken). */
        if (p.kind == PL_PTR && (!is_wide_dp(p.base) || is_wide_v(st->val))) {
            /* The pointer is in the first two scratch words while the value is computed. */
            int tb = acc_temps(p.base, 0), tv = acc_temps(st->val, 2);
            t = tb > tv ? tb : tv;
            if (t < 2) t = 2;
        }
    }
    return t;
}

/* An asm statement: its text, with each local and parameter it names
 * replaced by the direct-page address this frame gives it. */
static void acc_asm(cg_emitter_t *e, const acc_t *a, const char *text) {
    char kind;
    long q;
    size_t n = 0;
    char *buf;
    if (!text) return;
    buf = malloc(strlen(text) + 1);     /* a placeholder is longer than its address */
    if (!buf) return;
    for (const char *p = text; *p; ) {
        int len = *p == '\001' ? acc_asm_ref(p, &kind, &q) : 0;
        if (!len) {
            buf[n++] = *p++;
            continue;
        }
        n += (size_t)sprintf(buf + n, "%d",
                             kind == 'L' ? dp_local(a, (int)q) : dp_param(a, (int)q));
        p += len;
    }
    buf[n] = 0;
    cg_gen_emit_asm(e, buf);
    free(buf);
}

/* Ledger CG-mpw-switch.  A table switch whose end label sema named (the MPW
 * shape): the selector, then BRL to its dispatch; at its end label, after the
 * bodies, a slot for the values with no case (BRL end), the table and the
 * dispatch, as Apple's FOLDERPRIV CDEV.  A break out of it is BRL. */
#define ACC_MAX_SWITCH 16
static struct {
    const cg_ir_node_t *xjp;    /* its XJP, the table's labels after it */
    int end, disp;              /* its end label; its dispatch's _ACV label */
} acc_sw[ACC_MAX_SWITCH];
static int acc_sw_n;

static int acc_sw_find(int end) {
    for (int i = 0; i < acc_sw_n; i++)
        if (acc_sw[i].end == end) return i;
    return -1;
}

static void acc_dispatch(cg_emitter_t *e, const cg_ir_node_t *n, int dflt);

/* A switch: the selector less the lowest case, clamped to the entry after
 * the last (the default), through the table. */
static void acc_switch(cg_emitter_t *e, const acc_t *a, const as_t *st) {
    const cg_ir_node_t *n = st->n;
    char buf[64];
    acc_eval(e, a, st->val, 0);
    if (n->operand.long_val > 0 && acc_sw_n < ACC_MAX_SWITCH) {
        int k = acc_sw_n++;
        acc_sw[k].xjp = n;
        acc_sw[k].end = (int)n->operand.long_val - 1;
        acc_sw[k].disp = acc_label_seq++;
        snprintf(buf, sizeof(buf), "        BRL _ACV%d", acc_sw[k].disp);
        cg_emit_raw(e, buf);
        return;
    }
    acc_dispatch(e, n, -1);
}

/* At a switch's end label: the slot, the table, the dispatch. */
static void acc_switch_end(cg_emitter_t *e, int k) {
    char buf[64];
    int dflt = acc_label_seq++;
    snprintf(buf, sizeof(buf), "_ACV%d", dflt);
    cg_emit_raw(e, buf);
    cg_emit_branch_local(e, "BRL", acc_sw[k].end);
    acc_dispatch(e, acc_sw[k].xjp, dflt);
    acc_sw[k] = acc_sw[--acc_sw_n];
}

/* The dispatch.  `dflt` >= 0: the MPW shape's layout, the table first (an
 * entry on the end label goes to the slot `dflt`), then the dispatch code,
 * labelled by the switch's disp label. */
static void acc_dispatch(cg_emitter_t *e, const cg_ir_node_t *n, int dflt) {
    const cg_ir_node_t *x = n;
    int lowest = (int)n->q, count = (int)(n->r - n->q + 1);
    int skip = acc_label_seq++, table = acc_label_seq++;
    int end = (int)n->operand.long_val - 1;
    char buf[64];
    if (dflt >= 0) {
        int k = acc_sw_find(end);
        snprintf(buf, sizeof(buf), "_ACV%d", table);
        cg_emit_raw(e, buf);
        for (int i = 0; i <= count; i++) {
            int lab = i < count ? (int)(x = x->next)->q : (int)n->s;
            if (lab == end) snprintf(buf, sizeof(buf), "        DC A2'_ACV%d'", dflt);
            else snprintf(buf, sizeof(buf), "        DC A2'_L%d'", lab);
            cg_emit_raw(e, buf);
        }
        snprintf(buf, sizeof(buf), "_ACV%d", acc_sw[k].disp);
        cg_emit_raw(e, buf);
    }
    if (lowest == 1) {
        cg_emit_raw(e, "        DEC A");
    } else if (lowest != 0) {
        cg_emit_implied(e, "SEC");
        cg_emit_immediate(e, "SBC", (int32_t)((unsigned)lowest & 0xFFFFu));
    }
    cg_emit_immediate(e, "CMP", count);
    snprintf(buf, sizeof(buf), "        BCC _ACV%d", skip);
    cg_emit_raw(e, buf);
    cg_emit_immediate(e, "LDA", count);
    snprintf(buf, sizeof(buf), "_ACV%d", skip);
    cg_emit_raw(e, buf);
    cg_emit_raw(e, "        ASL A");
    cg_emit_implied(e, "TAX");
    snprintf(buf, sizeof(buf), "        JMP (_ACV%d,X)", table);
    cg_emit_raw(e, buf);
    if (dflt >= 0) return;
    snprintf(buf, sizeof(buf), "_ACV%d", table);
    cg_emit_raw(e, buf);
    for (int i = 0; i < count; i++) {
        x = x->next;
        snprintf(buf, sizeof(buf), "        DC A2'_L%d'", (int)x->q);
        cg_emit_raw(e, buf);
    }
    snprintf(buf, sizeof(buf), "        DC A2'_L%d'", (int)n->s);
    cg_emit_raw(e, buf);
}

static char acc_reason[128];

const char *cg_acc_reason(void) {
    return acc_reason;
}

/* Is the value this store writes the one the statement before it has just
 * stored, still in A (and X)?  (`a = b = v`: the front end reloads b.) */
static bool acc_kept(const as_t *prev, const as_t *st) {
    place_t pp, pl, pd;
    uint32_t v;
    int w = width_of(prev->n->optype);
    if (prev->kind != AS_STORE || st->kind != AS_STORE || !w) return false;
    if (width_of(st->n->optype) != w || width_of(st->val->n->optype) != w) return false;
    acc_store_place(prev, &pp);
    if (pp.kind == PL_PTR || !acc_load_place(st->val, &pl) || pl.kind == PL_PTR) return false;
    if (w != 1 && pp.kind == PL_DP && acc_const(prev->val, &v) && v == 0) return false;  /* STZ */
    acc_store_place(st, &pd);
    if (pd.kind == PL_PTR && !is_wide_dp(pd.base)) return false;    /* the pointer needs A */
    if (pp.kind != pl.kind || pp.off != pl.off) return false;
    if (pp.kind == PL_DP) return pp.param == pl.param;
    return pp.name && pl.name && strcmp(pp.name, pl.name) == 0;
}

/* Ledger CG-acc-default: whether the last acc_store left the stored value in
 * A (and X for a long).  A fused long store leaves the high word in A.
 * ++ and -- done in place (INC / DEC on the variable) and a zero stored
 * with STZ do not, so neither acc_kept nor acc_reuse can forward the value:
 * `y = x; x++; z = x;` stored the old x into z (value harness
 * cg10_reload_across_rmw, once the default shape used this generator). */
static bool acc_in_a;

/* Ledger CG-acc-default: is the address of the local or parameter `ld` loads
 * (or of a word of it) taken anywhere in the function?  A long stored through
 * such a pointer in two words may change the pointer between them: with
 * `p = (long *)&p; *p = 0x12345678L;` the low word went into p itself and the
 * high word through the changed p (value harness kalias_cell). */
static bool acc_taken(const acc_t *a, const cg_ir_node_t *ld) {
    int want = ld->opcode == PC_LOP ? PC_LAP : PC_LLA;
    for (const cg_ir_node_t *n = a->ir; n; n = n->next)
        if ((int)n->opcode == want && n->q > ld->q - 4 && n->q < ld->q + 4) return true;
    return false;
}

/* The stored value, made; true when it stored itself (CG-acc-sumstore), the
 * destination a local or parameter at `off` (`dp`) or the global `name`+`goff`. */
static bool acc_eval_to(cg_emitter_t *e, const acc_t *a, const ax_t *val, bool wide,
                        bool dp, int off, const char *name, int goff, bool far) {
    bool done;
    if (!wide || acc_mpw) {
        acc_eval(e, a, val, 0);
        return false;
    }
    acc_sumdest_t sd = acc_sd_begin((acc_sumdest_t){ val, dp, off, name, goff, far, false });
    acc_eval(e, a, val, 0);
    done = acc_sd_end(sd);
    if (done) acc_in_a = false;         /* A holds the high word */
    return done;
}

static void acc_store(cg_emitter_t *e, const acc_t *a, const as_t *st, bool kept) {
    bool wide = is_wide_v(st->val);
    place_t p;
    uint32_t v;
    acc_in_a = true;
    acc_store_place(st, &p);
    if (is_byte_t(st->n->optype)) {
        /* A char: the value in A, and a narrow store. */
        int zp = 0;
        place_t pl;
        int vop = st->val->n->opcode;
        if (!kept && p.kind == PL_DP && (vop == PC_INC || vop == PC_DEC) &&
            st->val->n->q == 1 && acc_load_place(st->val->l, &pl) && pl.kind == PL_DP &&
            pl.param == p.param && pl.off == p.off) {
            /* ++ or -- of this char, in place. */
            cg_emit_raw(e, "        SEP #$20");
            acc_direct(e, vop == PC_INC ? "INC" : "DEC", place_dp(a, &p));
            cg_emit_raw(e, "        REP #$20");
            acc_in_a = false;
            return;
        }
        if (p.kind == PL_PTR && !is_wide_dp(p.base)) {
            zp = acc_pointer(e, a, &p, 0);
            acc_lowbyte = true;
            acc_eval(e, a, st->val, 2);
            acc_lowbyte = false;
        } else {
            acc_lowbyte = true;
            if (!kept) acc_eval(e, a, st->val, 0);
            acc_lowbyte = false;
            if (p.kind == PL_PTR) zp = dp_of(a, p.base->n);
        }
        if (p.kind == PL_PTR && p.off) cg_emit_immediate(e, "LDY", p.off);
        cg_emit_raw(e, "        SEP #$20");
        if (p.kind == PL_PTR) {
            char buf[40];
            snprintf(buf, sizeof(buf), p.off ? "        STA [$%02X],Y" : "        STA [$%02X]",
                     (unsigned)zp);
            cg_emit_raw(e, buf);
        } else if (p.kind == PL_DP) {
            acc_direct(e, "STA", place_dp(a, &p));
        } else {
            acc_global(e, "STA", p.name, p.off, p.far);
        }
        cg_emit_raw(e, "        REP #$20");
        return;
    }
    if (p.kind == PL_PTR) {
        int zp;
        if (is_wide_dp(p.base) && !(wide && acc_taken(a, p.base->n))) {
            if (!kept) acc_eval(e, a, st->val, 0);
            zp = dp_of(a, p.base->n);
        } else if (is_wide_dp(p.base)) {
            /* The pointer's own address is taken: store through a copy of it. */
            int src = dp_of(a, p.base->n);
            zp = dp_temp(a, 0);
            acc_direct(e, "LDA", src);
            acc_direct(e, "STA", zp);
            acc_direct(e, "LDA", src + 2);
            acc_direct(e, "STA", zp + 2);
            acc_eval(e, a, st->val, 2);
        } else {
            zp = acc_pointer(e, a, &p, 0);      /* the first two scratch words */
            acc_eval(e, a, st->val, 2);
        }
        acc_indirect(e, "STA", zp, p.off);
        if (wide) {
            cg_emit_implied(e, "TXA");
            acc_indirect(e, "STA", zp, p.off + 2);
        }
        return;
    }
    if (p.kind == PL_DP) {
        int off = place_dp(a, &p);
        place_t pl;
        int vop = st->val->n->opcode;
        if (!kept && (vop == PC_INC || vop == PC_DEC) && st->val->n->q == 1 &&
            acc_load_place(st->val->l, &pl) && pl.kind == PL_DP && pl.param == p.param &&
            pl.off == p.off && (!wide || vop == PC_INC)) {
            /* ++ or -- of this local or parameter, in place. */
            acc_direct(e, vop == PC_INC ? "INC" : "DEC", off);
            if (wide) {
                char buf[48];
                int id = acc_label_seq++;
                snprintf(buf, sizeof(buf), "        BNE _ACV%d", id);
                cg_emit_raw(e, buf);
                acc_direct(e, "INC", off + 2);
                snprintf(buf, sizeof(buf), "_ACV%d", id);
                cg_emit_raw(e, buf);
            }
            acc_in_a = false;
            return;
        }
        if (acc_const(st->val, &v) && v == 0) {
            acc_direct(e, "STZ", off);
            if (wide) acc_direct(e, "STZ", off + 2);
            acc_in_a = false;
            return;
        }
        if (!kept && acc_eval_to(e, a, st->val, wide, true, off, NULL, 0, false)) return;
        if (wide) acc_direct(e, "STX", off + 2);
        acc_direct(e, "STA", off);
        return;
    }
    if (!kept && acc_eval_to(e, a, st->val, wide, false, 0, p.name, p.off, p.far)) return;
    if (wide && !acc_mpw && !p.far) {
        /* CG-acc-stx: the high word from X where the global is addressed
         * absolute: STX g+2 / STA g, 6 bytes, 10 cycles, for PHA / TXA /
         * STA g+2 / PLA / STA g, 9 bytes, 21 cycles.  STX has no long form:
         * a far global, and every one under --shape=mpw, keeps the push. */
        acc_global(e, "STX", p.name, p.off + 2, false);
    } else if (wide) {
        cg_emit_implied(e, "PHA");
        cg_emit_implied(e, "TXA");
        acc_global(e, "STA", p.name, p.off + 2, p.far);
        cg_emit_implied(e, "PLA");
    }
    acc_global(e, "STA", p.name, p.off, p.far);
}

/* The stack pointer's offset from the direct-page register in the body:
 * 0xFB - args - frame, or -fars - 1 with far locals (CG-acc-bigframe). */
static int acc_sp_off(const acc_t *a) {
    return a->fars ? -a->fars - 1 : 0xFB - a->args - a->frame;
}

/* The one exit sequence; `value`: a result is in A (and X for a long). */
static void acc_exit(cg_emitter_t *e, const acc_t *a, bool value) {
    /* CG-acc-frameless: the stack pointer moved only for a frame. */
    bool moved = a->frame + a->fars != 0;
    /* CG-acc-frameply: a one- or two-word frame under a value (one word with
     * none) is dropped with PLY, which leaves A and X alone: 1-2 bytes, 5-10
     * cycles, for TAY / TSC / CLC / ADC / TCS / TYA (7 bytes, 13 cycles). */
    int drop = 0xFB - a->args - acc_sp_off(a);
    if (moved && !acc_mpw && !a->pascal && !(drop & 1) && drop / 2 <= (value ? 2 : 1)) {
        for (int k = 0; k < drop / 2; k++) cg_emit_implied(e, "PLY");
        moved = false;
        value = false;
    }
    if (value && (moved || a->pascal)) cg_emit_implied(e, "TAY");
    if (moved) {
        cg_emit_implied(e, "TSC");
        cg_emit_implied(e, "CLC");
        cg_emit_immediate(e, "ADC", 0xFB - a->args - acc_sp_off(a));
        cg_emit_implied(e, "TCS");
        if (value && !a->pascal) cg_emit_implied(e, "TYA");
    }
    if (a->dp) cg_emit_implied(e, "PLD");
    if (a->pascal) {
        /* The return address over the arguments, then the arguments dropped.
         * Two word moves: the second rewrites one byte of the first with the
         * same value. */
        char buf[32];
        cg_emit_raw(e, "        LDA 2,S");
        snprintf(buf, sizeof(buf), "        STA %d,S", 2 + a->pascal);
        cg_emit_raw(e, buf);
        cg_emit_raw(e, "        LDA 1,S");
        snprintf(buf, sizeof(buf), "        STA %d,S", 1 + a->pascal);
        cg_emit_raw(e, buf);
        cg_emit_implied(e, "TSC");
        cg_emit_implied(e, "CLC");
        cg_emit_immediate(e, "ADC", a->pascal);
        cg_emit_implied(e, "TCS");
        if (value) cg_emit_implied(e, "TYA");
    }
    cg_emit_implied(e, "RTL");
}

/* Ledger CG-acc-lines.  C source locations, as cg_gen's stack generator
 * writes them: a marker where the location changes, from each statement's own
 * IR node, and a closing one where a node has none, so no instruction inherits
 * a line it is not on.  A node has a location only with -g, so without it no
 * marker is written and the instructions are the same either way. */
static const char *acc_mfile;
static int acc_mline;

static void acc_mark(cg_emitter_t *e, const cg_ir_node_t *n) {
    if (!n) return;
    bool located = n->source_file && n->line_number > 0;
    if (located && (!acc_mfile || strcmp(acc_mfile, n->source_file) != 0 ||
                    acc_mline != n->line_number)) {
        cg_emit_source_marker(e, n->source_file, n->line_number);
        acc_mfile = n->source_file;
        acc_mline = n->line_number;
    } else if (!located && acc_mfile) {
        cg_emit_source_marker(e, NULL, 0);
        acc_mfile = NULL;
        acc_mline = 0;
    }
}

/* Ledger CG-acc-asmframe.  True when asm text cannot see the frame: it names
 * no local or parameter, and each line is a label, a comment, or an
 * instruction that is implied (but not one that reads or sets D or S, or
 * returns), immediate, PEA, JSL / JML, JSR / JMP to a name, or long to an
 * address above $FFFF.  Anything else may address the direct page or the
 * stack (an absolute name could be a direct-page equate). */
static bool acc_same_simple_wide(const ax_t *u, const ax_t *v) {
    uint32_t cu, cv;
    if (!u || !v) return false;
    if (acc_const(u, &cu) && acc_const(v, &cv)) return cu == cv;
    if (is_wide_dp(u) && is_wide_dp(v))
        return u->n->opcode == v->n->opcode && u->n->q == v->n->q;
    return false;
}

static int acc_store_dp_off_w(const acc_t *a, const as_t *st, bool wide) {
    if (!st || st->kind != AS_STORE || !st->n) return -1;
    if (wide ? !is_wide_t(st->n->optype) : !is_word(st->n->optype)) return -1;
    if (st->n->opcode == PC_STR && !st->dst) {
        if (acc_local(a, st->n->q) < 0) return -1;
        if (wide && acc_local(a, st->n->q + 2) < 0) return -1;
        return dp_local(a, st->n->q);
    }
    if (st->dst && st->dst->n->opcode == PC_LLA) {
        if (acc_local(a, st->dst->n->q) < 0) return -1;
        if (wide && acc_local(a, st->dst->n->q + 2) < 0) return -1;
        return dp_local(a, st->dst->n->q);
    }
    if (st->dst && st->dst->n->opcode == PC_LAP)
        return dp_param(a, st->dst->n->q);
    return -1;
}

static bool acc_same_simple_word(const ax_t *u, const ax_t *v) {
    uint32_t cu, cv;
    if (!u || !v) return false;
    if (acc_const(u, &cu) && acc_const(v, &cv)) return (cu & 0xFFFFu) == (cv & 0xFFFFu);
    if ((u->n->opcode == PC_LOD || u->n->opcode == PC_LOP) &&
        (v->n->opcode == PC_LOD || v->n->opcode == PC_LOP))
        return u->n->opcode == v->n->opcode && u->n->q == v->n->q;
    return false;
}

static int acc_store_dp_off(const acc_t *a, const as_t *st);
static int acc_count_dp_refs(const acc_t *a, const ax_t *x, int dp, bool wide) {
    if (!x || !x->n) return 0;
    int op = x->n->opcode;
    if (op == PC_LOD || op == PC_LOP || op == PC_LLA || op == PC_LAP) {
        int d = dp_of(a, x->n);
        if (d == dp || (wide && d == dp + 2)) return 1;
    }
    int c = acc_count_dp_refs(a, x->l, dp, wide) + acc_count_dp_refs(a, x->r, dp, wide);
    c += acc_count_dp_refs(a, x->sib, dp, wide);
    return c;
}

static bool acc_expr_takes_addr(const acc_t *a, const ax_t *x, int dp, bool wide) {
    if (!x || !x->n) return false;
    int op = x->n->opcode;
    if (op == PC_LLA || op == PC_LAP) {
        int d = dp_of(a, x->n);
        if (d == dp || (wide && d == dp + 2)) return true;
    }
    if (acc_expr_takes_addr(a, x->l, dp, wide) || acc_expr_takes_addr(a, x->r, dp, wide)) return true;
    return acc_expr_takes_addr(a, x->sib, dp, wide);
    return false;
}

static const ax_t *acc_find_const_mod(const acc_t *a, const ax_t *x,
                                      int *out_dp, uint32_t *out_c,
                                      bool *out_wide, bool *out_sgn) {
    if (!x || !x->n) return NULL;
    int op = x->n->opcode;
    if (op == PC_ULM || op == PC_MDL || op == PC_UIM || op == PC_MOD) {
        bool wide = (op == PC_ULM || op == PC_MDL);
        bool sgn  = (op == PC_MDL || op == PC_MOD);
        uint32_t cv = 0;
        if (acc_const(x->r, &cv)) {
            uint32_t c = wide ? cv : (cv & 0xFFFFu);
            bool ok = sgn ? (c == 10u || c == 3u) : (c == 10u || c == 3u || c == 5u || c == 60u);
            if (ok && x->l && x->l->n &&
                (x->l->n->opcode == PC_LOD || x->l->n->opcode == PC_LOP) &&
                (!wide || is_wide_dp(x->l))) {
                *out_dp = dp_of(a, x->l->n);
                *out_c = c;
                *out_wide = wide;
                *out_sgn = sgn;
                return x;
            }
        }
    }
    const ax_t *f = acc_find_const_mod(a, x->l, out_dp, out_c, out_wide, out_sgn);
    if (f) return f;
    return acc_find_const_mod(a, x->r, out_dp, out_c, out_wide, out_sgn);
}

static bool acc_stmt_blocks_divmod_fusion(const acc_t *a, const as_t *st, int dp, bool wide) {
    if (st->kind != AS_STORE) return true;
    int d = wide ? acc_store_dp_off(a, st) : acc_store_dp_off_w(a, st, false);
    if (d == dp || (wide && d == dp + 2)) return true;
    if (acc_count_dp_refs(a, st->dst, dp, wide) > 0) return true;
    if (acc_count_dp_refs(a, st->val, dp, wide) > 0) return true;
    if (st->val && st->val->n && (st->val->n->opcode == PC_CUP || st->val->n->opcode == PC_CUI)) return true;
    return false;
}

static int acc_try_fuse_cnum_mod_div(const acc_t *a, int i) {
    const as_t *si = &a->stmts[i];
    if (si->kind != AS_STORE) return -1;
    int dp = -1; uint32_t cv = 0; bool wide = false, sgn = false;
    const ax_t *mn = acc_find_const_mod(a, si->val, &dp, &cv, &wide, &sgn);
    if (!mn || dp < 0) return -1;
    /* Soundness: &v must never be taken as an rvalue anywhere in the function. */
    for (int k = 0; k < a->stmt_count; k++) {
        const as_t *sk = &a->stmts[k];
        if (acc_expr_takes_addr(a, sk->val, dp, wide)) return -1;
    }
    int dst_dp = wide ? acc_store_dp_off(a, si) : acc_store_dp_off_w(a, si, false);
    if (dst_dp == dp) return -1;
    if (acc_count_dp_refs(a, si->dst, dp, wide) != 0) return -1;
    if (acc_count_dp_refs(a, si->val, dp, wide) != 1) return -1;
    pcode_t div_op = wide ? (sgn ? PC_DVL : PC_UDL) : (sgn ? PC_DVI : PC_UDI);
    for (int j = i + 1; j < a->stmt_count; j++) {
        const as_t *sj = &a->stmts[j];
        if (sj->kind == AS_STORE && sj->val && sj->val->n && sj->val->n->opcode == div_op) {
            int jd = wide ? acc_store_dp_off(a, sj) : acc_store_dp_off_w(a, sj, false);
            uint32_t jcv = 0;
            if (jd == dp && sj->val->l && sj->val->l->n &&
                (sj->val->l->n->opcode == PC_LOD || sj->val->l->n->opcode == PC_LOP) &&
                dp_of(a, sj->val->l->n) == dp &&
                acc_const(sj->val->r, &jcv) &&
                (wide ? jcv : (jcv & 0xFFFFu)) == cv) {
                const char *hlp = NULL;
                if (wide && !cg_const_special32_allowed()) return -1;
                if (wide) {
                    if (sgn) hlp = (cv == 10u) ? "~SDIVMOD10_32" : "~SDIVMOD3_32";
                    else hlp = (cv == 10u) ? "~UDIVMOD10_32" : (cv == 3u) ? "~UDIVMOD3_32" : (cv == 5u) ? "~UDIVMOD5_32" : "~UDIVMOD60_32";
                } else {
                    if (sgn) hlp = (cv == 10u) ? "~SDIVMOD10_16" : "~SDIVMOD3_16";
                    else hlp = (cv == 10u) ? "~UDIVMOD10_16" : (cv == 3u) ? "~UDIVMOD3_16" : (cv == 5u) ? "~UDIVMOD5_16" : "~UDIVMOD60_16";
                }
                acc_fused_mod_node = mn;
                acc_fused_mod_dp = dp;
                acc_fused_mod_hlp = hlp;
                acc_fused_mod_wide = wide;
                acc_fused_mod_signed = sgn;
                return j;
            }
        }
        if (acc_stmt_blocks_divmod_fusion(a, sj, dp, wide)) return -1;
    }
    return -1;
}

static bool acc_try_fuse_divmod16(cg_emitter_t *e, const acc_t *a,
                                  const as_t *s1, const as_t *s2) {
    if (s1->kind != AS_STORE || s2->kind != AS_STORE) return false;
    if (!s1->val || !s2->val) return false;
    int d1 = acc_store_dp_off_w(a, s1, false);
    int d2 = acc_store_dp_off_w(a, s2, false);
    /* Fused stores have a fixed order. The last assignment must win. */
    if (d1 < 0 || d2 < 0 || d1 == d2) return false;
    int op1 = s1->val->n->opcode, op2 = s2->val->n->opcode;
    bool is_u = ((op1 == PC_UDI && op2 == PC_UIM) || (op1 == PC_UIM && op2 == PC_UDI));
    bool is_s = ((op1 == PC_DVI && op2 == PC_MOD) || (op1 == PC_MOD && op2 == PC_DVI));
    if (!is_u && !is_s) return false;
    if (s1->val->l->n->opcode != PC_LOD && s1->val->l->n->opcode != PC_LOP) return false;
    if (!acc_same_simple_word(s1->val->l, s2->val->l)) return false;
    if (!acc_same_simple_word(s1->val->r, s2->val->r)) return false;
    if (d1 == dp_of(a, s1->val->l->n)) return false;
    if ((s1->val->r->n->opcode == PC_LOD || s1->val->r->n->opcode == PC_LOP) &&
        d1 == dp_of(a, s1->val->r->n)) return false;
    int qd = (op1 == PC_UDI || op1 == PC_DVI) ? d1 : d2;
    int rd = (op1 == PC_UIM || op1 == PC_MOD) ? d1 : d2;
    uint32_t cv = 0;
    if (acc_const(s1->val->r, &cv)) {
        uint16_t u16 = (uint16_t)(cv & 0xFFFFu);
        const char *hlp = NULL;
        if (is_u) {
            if (u16 == 10u) hlp = "~UDIVMOD10_16";
            else if (u16 == 3u) hlp = "~UDIVMOD3_16";
            else if (u16 == 5u) hlp = "~UDIVMOD5_16";
            else if (u16 == 60u) hlp = "~UDIVMOD60_16";
        } else {
            if (u16 == 10u) hlp = "~SDIVMOD10_16";
            else if (u16 == 3u) hlp = "~SDIVMOD3_16";
        }
        if (hlp) {
            acc_push(e, a, s1->val->l, 0);
            cg_emit_jsl(e, hlp);
            cg_emit_implied(e, "PLA");
            acc_direct(e, "STA", qd);
            acc_direct(e, "STY", rd);
            acc_in_a = false;
            return true;
        }
        if (u16 != 0u && (u16 & (u16 - 1u)) == 0u && (is_u || (int16_t)u16 > 0)) return false;
    }
    acc_push(e, a, s1->val->l, 0);
    acc_push(e, a, s1->val->r, 0);
    cg_emit_jsl(e, is_u ? "~UDIVMOD16" : "~SDIVMOD16");
    cg_emit_implied(e, "PLA");
    acc_direct(e, "STA", rd);
    cg_emit_implied(e, "PLA");
    acc_direct(e, "STA", qd);
    acc_in_a = false;
    return true;
}

static int acc_store_dp_off(const acc_t *a, const as_t *st) {
    if (!st || st->kind != AS_STORE || !st->n) return -1;
    if (!is_wide_t(st->n->optype)) return -1;
    if (st->n->opcode == PC_STR && !st->dst) {
        if (acc_local(a, st->n->q) < 0 || acc_local(a, st->n->q + 2) < 0) return -1;
        return dp_local(a, st->n->q);
    }
    if (st->dst && st->dst->n->opcode == PC_LLA) {
        if (acc_local(a, st->dst->n->q) < 0 || acc_local(a, st->dst->n->q + 2) < 0) return -1;
        return dp_local(a, st->dst->n->q);
    }
    if (st->dst && st->dst->n->opcode == PC_LAP)
        return dp_param(a, st->dst->n->q);
    return -1;
}

/* Fuse paired consecutive stores: q = x / y; r = x % y; (or r = x % y; q = x / y;)
 * into a single ~UDIVMOD10_32, ~UDIVMOD3_32, or ~UDIVMOD32 call. */
static bool acc_try_fuse_divmod(cg_emitter_t *e, const acc_t *a,
                                const as_t *s1, const as_t *s2) {
    if (s1->kind != AS_STORE || s2->kind != AS_STORE) return false;
    if (!s1->val || !s2->val) return false;
    int d1 = acc_store_dp_off(a, s1);
    int d2 = acc_store_dp_off(a, s2);
    /* Fused stores have a fixed order. The last assignment must win. */
    if (d1 < 0 || d2 < 0 || d1 == d2) return false;
    int op1 = s1->val->n->opcode, op2 = s2->val->n->opcode;
    bool is_u = ((op1 == PC_UDL && op2 == PC_ULM) || (op1 == PC_ULM && op2 == PC_UDL));
    bool is_s = ((op1 == PC_DVL && op2 == PC_MDL) || (op1 == PC_MDL && op2 == PC_DVL));
    if (!is_u && !is_s) return false;
    if (!is_wide_dp(s1->val->l)) return false;
    if (!acc_same_simple_wide(s1->val->l, s2->val->l)) return false;
    if (!acc_same_simple_wide(s1->val->r, s2->val->r)) return false;
    if (d1 == dp_of(a, s1->val->l->n)) return false;
    if (is_wide_dp(s1->val->r) && d1 == dp_of(a, s1->val->r->n)) return false;
    int qd = (op1 == PC_UDL || op1 == PC_DVL) ? d1 : d2;
    int rd = (op1 == PC_ULM || op1 == PC_MDL) ? d1 : d2;
    uint32_t cv = 0;
    if (acc_const(s1->val->r, &cv) && cg_const_special32_allowed()) {
        const char *hlp = NULL;
        if (is_u) {
            if (cv == 10u) hlp = "~UDIVMOD10_32";
            else if (cv == 3u) hlp = "~UDIVMOD3_32";
            else if (cv == 5u) hlp = "~UDIVMOD5_32";
            else if (cv == 60u) hlp = "~UDIVMOD60_32";
        } else {
            if (cv == 10u) hlp = "~SDIVMOD10_32";
            else if (cv == 3u) hlp = "~SDIVMOD3_32";
        }
        if (hlp) {
            acc_push(e, a, s1->val->l, 0);
            cg_emit_jsl(e, hlp);
            cg_emit_implied(e, "PLA");
            acc_direct(e, "STA", qd);
            cg_emit_implied(e, "PLA");
            acc_direct(e, "STA", qd + 2);
            acc_direct(e, "STY", rd);
            if (is_u) {
                acc_direct(e, "STZ", rd + 2);
            } else {
                int id1 = acc_label_seq++;
                cg_emit_immediate(e, "LDX", 0);
                cg_emit_implied(e, "TYA");
                acc_wlabel(e, "BPL", id1);
                cg_emit_implied(e, "DEX");
                acc_wlabel(e, NULL, id1);
                acc_direct(e, "STX", rd + 2);
            }
            acc_in_a = false;
            return true;
        }
        if (acc_pow2_u32(cv) >= 0 && (is_u || (int32_t)cv > 0)) return false;
    }
    acc_push(e, a, s1->val->l, 0);
    acc_push(e, a, s1->val->r, 0);
    cg_emit_jsl(e, is_u ? "~UDIVMOD32" : "~SDIVMOD32");
    cg_emit_implied(e, "PLA");
    acc_direct(e, "STA", rd);
    cg_emit_implied(e, "PLA");
    acc_direct(e, "STA", rd + 2);
    cg_emit_implied(e, "PLA");
    acc_direct(e, "STA", qd);
    cg_emit_implied(e, "PLA");
    acc_direct(e, "STA", qd + 2);
    acc_in_a = false;
    return true;
}

static bool acc_asm_blind(const char *text) {
    static const char *const seen[] = { "TCD", "TDC", "PHD", "PLD", "TSC", "TCS", "TSX",
                                        "TXS", "RTS", "RTL", "RTI", "PEI", NULL };
    if (!text) return true;
    if (strchr(text, '\001')) return false;
    for (const char *t = text; *t; ) {
        const char *eol = strchr(t, '\n');
        size_t len = eol ? (size_t)(eol - t) : strlen(t);
        char line[256], mn[8];
        if (len >= sizeof(line)) return false;
        memcpy(line, t, len);
        line[len] = 0;
        t = eol ? eol + 1 : t + len;
        char *c = strchr(line, ';');
        if (c) *c = 0;
        char *q = line;
        for (;;) {                                  /* labels */
            while (*q == ' ' || *q == '\t') q++;
            char *r = q;
            while (isalnum((unsigned char)*r) || *r == '_' || *r == '~') r++;
            char *s = r;
            while (*s == ' ' || *s == '\t') s++;
            if (r > q && *s == ':') q = s + 1;
            else break;
        }
        if (!*q) continue;
        size_t n = 0;
        while (isalpha((unsigned char)q[n]) && n < sizeof(mn) - 1) {
            mn[n] = (char)toupper((unsigned char)q[n]);
            n++;
        }
        mn[n] = 0;
        if (n != 3 || (q[n] && q[n] != ' ' && q[n] != '\t')) return false;
        q += n;
        while (*q == ' ' || *q == '\t') q++;
        char *end = q + strlen(q);
        while (end > q && (end[-1] == ' ' || end[-1] == '\t' || end[-1] == '\r')) *--end = 0;
        if (!*q) {
            for (int k = 0; seen[k]; k++)
                if (!strcmp(mn, seen[k])) return false;
            continue;
        }
        if (*q == '#' || !strcmp(mn, "PEA") || !strcmp(mn, "JSL") || !strcmp(mn, "JML")) continue;
        bool name = isalpha((unsigned char)*q) || *q == '_' || *q == '~';
        for (char *p = q; name && *p; p++)
            if (!isalnum((unsigned char)*p) && *p != '_' && *p != '~') name = false;
        if (name && (!strcmp(mn, "JSR") || !strcmp(mn, "JMP"))) continue;
        unsigned long v;
        char *stop;
        if (*q == '$') v = strtoul(q + 1, &stop, 16);
        else if (q[0] == '0' && (q[1] == 'x' || q[1] == 'X')) v = strtoul(q + 2, &stop, 16);
        else return false;
        if (*stop || v <= 0xFFFF) return false;
    }
    return true;
}

/* Ledger CG-acc-bigframe.  Mark far the largest locals the function only
 * addresses (PC_LLA; no PC_LOD or PC_STR of any byte, no asm naming one) until
 * `need` bytes leave the direct page.  False when they are not enough. */
static bool acc_choose_far(const acc_t *a, bool *far, int need) {
    const cg_local_set_t *ls = a->locals;
    bool named[CG_LOCAL_NOTE_MAX] = {0};
    for (const cg_ir_node_t *n = a->ir; n; n = n->next) {
        if (n->opcode == PC_LOD || n->opcode == PC_STR) {
            for (int k = 0; k < ls->n; k++)
                if ((int)n->q < ls->off[k] + ls->size[k] && ls->off[k] < (int)n->q + 4)
                    named[k] = true;
        } else if (n->opcode == PC_ASM && n->str) {
            for (const char *p = n->str; *p; p++) {
                char kind;
                long q;
                if (*p != '\001') continue;
                int len = acc_asm_ref(p, &kind, &q);
                if (!len) return false;
                if (kind == 'L') {
                    int k = acc_slot(a, (int)q);
                    if (k >= 0) named[k] = true;
                }
                p += len - 1;
            }
        }
    }
    int got = 0;
    while (got < need) {
        int best = -1;
        for (int k = 0; k < ls->n; k++)
            if (!far[k] && !named[k] && ls->size[k] > 0 &&
                (best < 0 || ls->size[k] > ls->size[best])) best = k;
        if (best < 0) return false;
        far[best] = true;
        got += ls->size[best];
    }
    return true;
}

bool cg_acc_function(cg_emitter_t *e, const char *name, const char *entry_alias,
                     bool is_private, const cg_ir_node_t *ir,
                     const cg_local_set_t *locals, int param_size) {
    static acc_t a;             /* large; one function at a time */
    bool far[CG_LOCAL_NOTE_MAX] = {0};
    int temps, returns, valued;
    bool tail_ret;
    snprintf(acc_reason, sizeof(acc_reason), "more than %d declared locals", CG_LOCAL_NOTE_MAX);
    if (!name || !ir || !locals || locals->overflow || param_size < 0) return false;
    /* Ledger CG-acc-bigframe.  The frame is built once with every local in the
     * direct page; when that does not fit, once more with the largest locals
     * the function only addresses moved to the stack below it. */
    for (int pass = 0; ; pass++) {
    memset(&a, 0, sizeof(a));
    a.locals = locals;
    a.ir = ir;
    acc_cur = &a;
    for (int k = 0; k < locals->n; k++) {
        a.far[k] = far[k];
        if (far[k]) a.fars += locals->size[k];
        else a.user += locals->size[k];
    }
    if (a.fars) {
        a.fb = 4;
        a.fb_n.opcode = PC_LOD;
        a.fb_n.optype = CG_TYPE_POINTER;
        a.fb_n.q = ACC_FB_Q;
        a.fb_x.n = &a.fb_n;
    }
    for (int k = 0, below = a.user, fbelow = a.fars; k < locals->n; k++) {
        if (far[k]) {
            fbelow -= locals->size[k];
            a.place[k] = fbelow;
        } else {
            below -= locals->size[k];
            a.place[k] = below;     /* the last-declared is lowest */
        }
    }
    if (!acc_build(&a, ir)) {
        int at = 0;
        for (const cg_ir_node_t *n = ir; n && a.at; n = n->next) {
            at++;
            if (n == a.at) break;
        }
        if (a.at && (a.at->opcode == PC_CUP) && a.at->str)
            snprintf(acc_reason, sizeof(acc_reason), "PC_CUP %.48s is not covered here "
                     "(p-code %d)", a.at->str, at);
        else if (a.at)
            snprintf(acc_reason, sizeof(acc_reason), "%s is not covered here (p-code %d)",
                     cg_pcode_name(a.at->opcode), at);
        else
            snprintf(acc_reason, sizeof(acc_reason), "the function is not covered here");
        return false;
    }

    temps = 0, returns = 0, valued = 0;
    for (int i = 0; i < a.stmt_count; i++) {
        int t = acc_stmt_temps(&a.stmts[i]);
        if (t > temps) temps = t;
        if (a.stmts[i].kind == AS_RET) {
            returns++;
            if (a.stmts[i].val) valued++;
        }
    }
    /* One exit sequence serves every return: all with a value, or none. */
    snprintf(acc_reason, sizeof(acc_reason), "its returns are not all of one kind");
    if (valued && valued != returns) return false;
    tail_ret = a.stmt_count > 0 && a.stmts[a.stmt_count - 1].kind == AS_RET;
    if (valued && !tail_ret) return false;
    a.args = param_size;
    /* MPW's frame has at least ACC_SCRATCH bytes of scratch.  CG-acc-frameless:
     * outside the MPW shape only what the statements use, except with an asm
     * statement, which may have been written against MPW's frame, unless its
     * text cannot see the frame (CG-acc-asmframe). */
    bool has_asm = false;
    for (int i = 0; i < a.stmt_count; i++)
        has_asm |= a.stmts[i].kind == AS_ASM && !acc_asm_blind(a.stmts[i].n->str);
    int scratch = acc_mpw || has_asm ? ACC_SCRATCH : 0;
    a.frame = a.user + a.fb + (2 * temps > scratch ? 2 * temps : scratch);
    /* Everything else must stay in the direct page, above its first bytes. */
    snprintf(acc_reason, sizeof(acc_reason), "arguments and frame exceed the direct page");
    if (a.args + a.frame <= 0xE0) {
        /* CG-acc-frameless: the direct page is set unless nothing uses it --
         * no frame, no parameter, no asm statement (always under MPW). */
        a.dp = acc_mpw || has_asm || a.frame + a.fars > 0;
        for (const cg_ir_node_t *n = ir; n && !a.dp; n = n->next)
            if (n->opcode == PC_LOP || n->opcode == PC_LAP) a.dp = true;
        break;
    }
    if (pass) return false;
    if (!acc_choose_far(&a, far, a.args + a.frame - 0xE0 + 12)) return false;
    }
    acc_reason[0] = 0;

    cg_emit_blank(e);
    cg_emit_comment(e, "--- Function: %s (accumulator generator) ---", name);
    if (is_private) cg_emit_proc_start_private(e, name);
    else cg_emit_proc_start(e, name);
    if (entry_alias && strcmp(entry_alias, name) != 0)
        cg_emit_proc_alias(e, entry_alias);

    acc_mfile = NULL;                           /* CG-acc-lines */
    acc_mline = 0;
    acc_mark(e, ir);                            /* the prologue: the function's line */
    if (a.dp) {
        cg_emit_implied(e, "PHD");
        cg_emit_implied(e, "TSC");
        cg_emit_implied(e, "SEC");
        cg_emit_immediate(e, "SBC", 0xFB - a.args);
        cg_emit_implied(e, "TCD");
    }
    /* The stack pointer: below the frame, or (CG-acc-bigframe) below the far
     * locals, which lie under the direct page, at D-fars..D-1.  The carry is
     * set: the ADC adds one more.  CG-acc-frameless: not moved for no frame. */
    if (!acc_mpw && !a.fars && a.frame == 2) {
        /* CG-acc-frameply: a one-word frame is a push (1 byte, 4 cycles, for
         * ADC / TCS: 4 bytes, 5 cycles); what it pushes is the local's
         * undefined first value. */
        cg_emit_implied(e, "PHA");
    } else if (a.frame + a.fars) {
        cg_emit_immediate(e, "ADC", (acc_sp_off(&a) - 1) & 0xFFFF);
        cg_emit_implied(e, "TCS");
    }
    if (a.fb) {                 /* the far locals' base pointer: S + 1, in bank 0 */
        int fb = dp_local(&a, ACC_FB_Q);
        cg_emit_implied(e, "INA");
        acc_direct(e, "STA", fb);
        acc_direct(e, "STZ", fb + 2);
    }

    char exit_label[32];
    bool early = returns > (tail_ret ? 1 : 0);  /* a return that must branch to the exit */
    snprintf(exit_label, sizeof(exit_label), "_ACX%d", acc_label_seq++);
    acc_sw_n = 0;                               /* CG-mpw-switch */
    int skip_div_idx = -1;
    for (int i = 0; i < a.stmt_count; i++) {
        if (i == skip_div_idx) {
            /* The fused quotient was stored earlier. A may hold a later value,
             * not the one this skipped division would have written. */
            skip_div_idx = -1;
            acc_in_a = false;
            continue;
        }
        const as_t *st = &a.stmts[i];
        acc_mark(e, st->n);                     /* CG-acc-lines */
        switch (st->kind) {
        case AS_STORE:
            if (i + 1 < a.stmt_count && (acc_try_fuse_divmod(e, &a, st, &a.stmts[i + 1]) || acc_try_fuse_divmod16(e, &a, st, &a.stmts[i + 1]))) {
                i++;
                break;
            }
            if (skip_div_idx < 0) {
                int fj = acc_try_fuse_cnum_mod_div(&a, i);
                if (fj > i) skip_div_idx = fj;
            }
            acc_store(e, &a, st, i > 0 && acc_in_a && acc_kept(&a.stmts[i - 1], st));
            break;
        case AS_CALL:  acc_eval(e, &a, st->val, 0); break;
        case AS_ASM:   acc_asm(e, &a, st->n->str); break;
        case AS_SWITCH: acc_switch(e, &a, st); break;
        case AS_RET:
            if (st->val) acc_eval(e, &a, st->val, 0);
            if (i != a.stmt_count - 1) cg_emit_branch_named(e, "BRA", exit_label);
            break;
        case AS_LABEL: {
            int k = acc_sw_find((int)st->n->q);
            if (k >= 0) acc_switch_end(e, k);       /* CG-mpw-switch */
            cg_emit_local_label(e, st->n->q);
            break;
        }
        case AS_JUMP:
            cg_emit_branch_local(e, acc_sw_find((int)st->n->q) >= 0 ? "BRL" : "BRA",
                                 st->n->q);
            break;
        case AS_CJUMP:
            acc_cond(e, &a, st->val, st->n->opcode == PC_TJP, st->n->q,
                     i > 0 && acc_in_a && acc_reuse(&a.stmts[i - 1], st->val));
            break;
        }
    }
    if (early) cg_emit_raw(e, exit_label);
    acc_exit(e, &a, valued > 0);
    if (acc_mfile) cg_emit_source_marker(e, NULL, 0);   /* CG-acc-lines */
    cg_emit_proc_end(e);
    return true;
}
