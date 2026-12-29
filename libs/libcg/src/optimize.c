/**
 * @file optimize.c
 * @brief P-code IR Peephole Optimizer
 *
 * Optimizes the p-code IR before 65816 code generation.
 * Runs multiple passes over each function's IR linked list:
 *
 * 1. Constant folding: LDC+LDC+binop → LDC
 * 2. Strength reduction: MPI by power-of-2 → SHL
 * 3. Identity elimination: ADI 0, MPI 1 → remove
 * 4. Load/store collapsing: dead loads (LLA+expr+STO → STR is done while
 *    lowering LLA, by the direct-local-access helpers at the end; CG-04)
 * 5. Branch simplification: FJP/TJP to next label → remove
 * 6. Dead code after unconditional jump → remove
 * 7. Line number dedup: consecutive LNM → keep last
 */

#include "libcg_ir.h"
#include "libcg_types.h"
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

/*===========================================================================
 * Helpers
 *===========================================================================*/

static bool is_ldc(const cg_ir_node_t *n) {
    return n && n->opcode == PC_LDC;
}

static bool is_word_ldc(const cg_ir_node_t *n) {
    return is_ldc(n) && cg_type_is_word_sized(n->optype);
}

static bool is_long_ldc(const cg_ir_node_t *n) {
    return is_ldc(n) && (n->optype == CG_TYPE_LONG || n->optype == CG_TYPE_ULONG);
}

static bool is_quad_ldc(const cg_ir_node_t *n) {
    return is_ldc(n) && cg_type_is_quad_sized(n->optype);
}

static bool is_binop(pcode_t op) {
    switch (op) {
        case PC_ADI: case PC_SBI: case PC_MPI: case PC_DVI: case PC_MOD:
        case PC_UMI: case PC_UDI: case PC_UIM:
        case PC_BAD: case PC_BIO: case PC_BXR: case PC_SHL: case PC_SHR:
        case PC_ASR:
        case PC_ADL: case PC_SBL: case PC_MPL: case PC_DVL: case PC_MDL:
        case PC_UML: case PC_UDL: case PC_ULM:
        case PC_BNL: case PC_BOL: case PC_BXL: case PC_SLL: case PC_SLR:
        case PC_SAR:
        case PC_ADQ: case PC_SBQ: case PC_MPQ: case PC_DVQ: case PC_MDQ:
        case PC_UMQ: case PC_UDQ: case PC_UQM:
        case PC_BNQ: case PC_BOQ: case PC_BXQ: case PC_SLQ: case PC_SRQ:
        case PC_SAQ:
            return true;
        default:
            return false;
    }
}

static bool is_comparison(pcode_t op) {
    return op == PC_EQU || op == PC_NEQ || op == PC_GRT ||
           op == PC_GEQ || op == PC_LES || op == PC_LEQ;
}

static bool is_power_of_2(int16_t val) {
    return val > 0 && (val & (val - 1)) == 0;
}

static int log2_int(int16_t val) {
    int r = 0;
    while (val > 1) { val >>= 1; r++; }
    return r;
}

static bool is_power_of_2_u32(uint32_t val) {
    return val != 0 && (val & (val - 1u)) == 0;
}

static int log2_u32(uint32_t val) {
    int r = 0;
    while (val > 1u) { val >>= 1; r++; }
    return r;
}

static bool is_power_of_2_u64(uint64_t val) {
    return val != 0 && (val & (val - 1ULL)) == 0;
}

static int log2_u64(uint64_t val) {
    int r = 0;
    while (val > 1ULL) { val >>= 1; r++; }
    return r;
}

/* Remove a node from linked list. prev->next = node->next. Returns next. */
static cg_ir_node_t *remove_node(cg_ir_node_t *prev, cg_ir_node_t *node,
                                  cg_ir_node_t **head, cg_ir_node_t **tail) {
    cg_ir_node_t *next = node->next;
    if (prev) {
        prev->next = next;
    } else {
        *head = next;
    }
    if (node == *tail) {
        *tail = prev;
    }
    /* Node is pool-allocated — can't free, just unlink */
    node->next = NULL;
    return next;
}

/* Convert a node to NOP (keeping it in the list for safe iteration) */
static void nop_node(cg_ir_node_t *node) {
    node->opcode = PC_NOP;
    node->optype = CG_TYPE_VOID;
    node->q = 0; node->r = 0; node->s = 0;
    node->str = NULL;
}

/*===========================================================================
 * Pass 1: Constant Folding
 *
 * Pattern: LDC a, LDC b, <binop> → LDC (a op b)
 * Pattern: LDC a, LDC b, <cmpop> → LDC (0 or 1)
 *===========================================================================*/

/* Ledger CG-14.  A constant widened to a longer integer type is the wider
 * constant: LDC k; CNV from->to becomes LDC of `to`.  The front end loads
 * an integer literal at its own type and converts it, so `k(5)` for a
 * long long parameter sign-extended 5 at run time (an LDA, a CPX, a branch
 * and four pushes) instead of four PEAs.  The two nodes are adjacent, so
 * no label falls between them.  Signedness is the source's, as PC_CNV's
 * code generator applies it: WORD and LONG sign-extend, UWORD and ULONG
 * zero-extend.  Pointers, bytes and floating types are left alone. */
static int fold_constant_widen(cg_ir_node_t **head) {
    int changes = 0;
    for (cg_ir_node_t *n = *head; n && n->next; n = n->next) {
        cg_ir_node_t *c = n->next;
        if (n->opcode == PC_LDC && (c->opcode == PC_NGI || c->opcode == PC_BNT) &&
            cg_type_is_word_sized(n->optype)) {
            uint16_t u = (uint16_t)n->operand.word_val;
            n->operand.word_val = (int16_t)(c->opcode == PC_NGI ? (uint16_t)(0u - u) : (uint16_t)~u);
            n->next = c->next;
            nop_node(c);
            changes++;
            continue;
        }
        if (n->opcode == PC_LDC && (c->opcode == PC_NGL || c->opcode == PC_BTL) &&
            cg_type_is_long_sized(n->optype)) {
            uint32_t u = (uint32_t)n->operand.long_val;
            n->operand.long_val = (int32_t)(c->opcode == PC_NGL ? (0u - u) : ~u);
            n->next = c->next;
            nop_node(c);
            changes++;
            continue;
        }
        if (n->opcode == PC_LDC && (c->opcode == PC_NGQ || c->opcode == PC_BTQ) &&
            cg_type_is_quad_sized(n->optype)) {
            uint64_t u = (uint64_t)n->operand.quad_val;
            n->operand.quad_val = (int64_t)(c->opcode == PC_NGQ ? (0ULL - u) : ~u);
            n->next = c->next;
            nop_node(c);
            changes++;
            continue;
        }
        if (n->opcode != PC_LDC || c->opcode != PC_CNV) continue;
        cg_type_t from = (cg_type_t)c->q, to = (cg_type_t)c->r;
        if (n->optype != from) continue;
        int64_t v;
        if (from == CG_TYPE_WORD)       v = (int16_t)n->operand.word_val;
        else if (from == CG_TYPE_UWORD) v = (uint16_t)n->operand.word_val;
        else if (from == CG_TYPE_LONG)  v = (int32_t)n->operand.long_val;
        else if (from == CG_TYPE_ULONG) v = (uint32_t)n->operand.long_val;
        else continue;
        if (to == CG_TYPE_LLONG || to == CG_TYPE_ULLONG) {
            n->operand.quad_val = v;
        } else if ((to == CG_TYPE_LONG || to == CG_TYPE_ULONG) &&
                   (from == CG_TYPE_WORD || from == CG_TYPE_UWORD)) {
            n->operand.long_val = (int32_t)v;
        } else {
            continue;
        }
        n->optype = to;
        n->next = c->next;
        nop_node(c);
        changes++;
    }
    return changes;
}

static int fold_constants(cg_ir_node_t **head, cg_ir_node_t **tail) {
    int changes = 0;
    (void)tail;

    for (cg_ir_node_t *n = *head; n && n->next && n->next->next; ) {
        cg_ir_node_t *a_node = n;
        cg_ir_node_t *b_node = n->next;
        cg_ir_node_t *op_node = n->next->next;

        /* Check for 64-bit LDC, LDC, binop/cmpop */
        if (is_quad_ldc(a_node) && is_quad_ldc(b_node) &&
            (is_binop(op_node->opcode) || is_comparison(op_node->opcode))) {
            uint64_t ua = (uint64_t)a_node->operand.quad_val;
            uint64_t ub = (uint64_t)b_node->operand.quad_val;
            int64_t sa = a_node->operand.quad_val;
            int64_t sb = b_node->operand.quad_val;
            uint64_t qres = 0;
            int16_t wres = 0;
            bool is_cmp = false;
            bool can_fold = true;

            switch (op_node->opcode) {
                case PC_ADQ: qres = ua + ub; break;
                case PC_SBQ: qres = ua - ub; break;
                case PC_MPQ: case PC_UMQ: qres = ua * ub; break;
                case PC_DVQ:
                    if (sb == 0 || (sa == INT64_MIN && sb == -1)) { can_fold = false; break; }
                    qres = (uint64_t)(sa / sb);
                    break;
                case PC_MDQ:
                    if (sb == 0 || (sa == INT64_MIN && sb == -1)) { can_fold = false; break; }
                    qres = (uint64_t)(sa % sb);
                    break;
                case PC_UDQ:
                    if (ub == 0) { can_fold = false; break; }
                    qres = ua / ub;
                    break;
                case PC_UQM:
                    if (ub == 0) { can_fold = false; break; }
                    qres = ua % ub;
                    break;
                case PC_BNQ: qres = ua & ub; break;
                case PC_BOQ: qres = ua | ub; break;
                case PC_BXQ: qres = ua ^ ub; break;
                case PC_SLQ:
                    qres = ua << (unsigned)(ub & 63ULL);
                    break;
                case PC_SRQ:
                    qres = ua >> (unsigned)(ub & 63ULL);
                    break;
                case PC_SAQ: {
                    unsigned sh = (unsigned)(ub & 63ULL);
                    if (sh == 0) qres = ua;
                    else if (sa < 0) qres = (ua >> sh) | (~0ULL << (64u - sh));
                    else qres = ua >> sh;
                    break;
                }
                case PC_EQU: is_cmp = true; wres = (ua == ub) ? 1 : 0; break;
                case PC_NEQ: is_cmp = true; wres = (ua != ub) ? 1 : 0; break;
                case PC_GRT:
                    is_cmp = true;
                    wres = cg_type_is_unsigned(op_node->optype) ? ((ua > ub) ? 1 : 0)
                                                                : ((sa > sb) ? 1 : 0);
                    break;
                case PC_GEQ:
                    is_cmp = true;
                    wres = cg_type_is_unsigned(op_node->optype) ? ((ua >= ub) ? 1 : 0)
                                                                : ((sa >= sb) ? 1 : 0);
                    break;
                case PC_LES:
                    is_cmp = true;
                    wres = cg_type_is_unsigned(op_node->optype) ? ((ua < ub) ? 1 : 0)
                                                                : ((sa < sb) ? 1 : 0);
                    break;
                case PC_LEQ:
                    is_cmp = true;
                    wres = cg_type_is_unsigned(op_node->optype) ? ((ua <= ub) ? 1 : 0)
                                                                : ((sa <= sb) ? 1 : 0);
                    break;
                default: can_fold = false; break;
            }

            if (can_fold) {
                if (is_cmp) {
                    a_node->optype = CG_TYPE_WORD;
                    a_node->operand.word_val = wres;
                } else {
                    a_node->operand.quad_val = (int64_t)qres;
                }
                nop_node(b_node);
                nop_node(op_node);
                changes++;
                continue;
            }
            n = n->next;
            continue;
        }

        /* Check for LDC, LDC, binop/cmpop */
        if (!is_word_ldc(a_node) || !is_word_ldc(b_node)) {
            n = n->next;
            continue;
        }
        if (!is_binop(op_node->opcode) && !is_comparison(op_node->opcode)) {
            n = n->next;
            continue;
        }

        int16_t a = a_node->operand.word_val;
        int16_t b = b_node->operand.word_val;
        int16_t result = 0;
        bool can_fold = true;

        switch (op_node->opcode) {
            case PC_ADI: result = (int16_t)(a + b); break;
            case PC_SBI: result = (int16_t)(a - b); break;
            case PC_MPI: result = (int16_t)(a * b); break;
            case PC_DVI:
                if (b == 0) { can_fold = false; break; }
                result = (int16_t)(a / b);
                break;
            case PC_MOD:
                if (b == 0) { can_fold = false; break; }
                result = (int16_t)(a % b);
                break;
            case PC_BAD: result = (int16_t)(a & b); break;
            case PC_BIO: result = (int16_t)(a | b); break;
            case PC_BXR: result = (int16_t)(a ^ b); break;
            case PC_SHL:
                if (b < 0 || b >= 16) { can_fold = false; break; }
                /* Shift in unsigned arithmetic: a left shift of a negative
                 * signed value is undefined behaviour in C.  The low 16 bits
                 * are identical to the intended two's-complement result. */
                result = (int16_t)((uint64_t)(uint16_t)a << (unsigned)b); break;
            case PC_SHR:
                if (b < 0 || b >= 16) { can_fold = false; break; }
                result = (int16_t)((uint16_t)a >> b); break;
            case PC_ASR:
                if (b < 0 || b >= 16) { can_fold = false; break; }
                result = (int16_t)(a >> b); break;
            case PC_EQU: result = (a == b) ? 1 : 0; break;
            case PC_NEQ: result = (a != b) ? 1 : 0; break;
            /* Relational folds must respect the operand signedness: an
             * unsigned comparison (e.g. UWORD) treats the operands as
             * uint16_t, so 0xFFFF > 1 is TRUE, whereas the signed reading
             * (-1 > 1) is FALSE.  EQU/NEQ are sign-agnostic. */
            case PC_GRT:
                result = cg_type_is_unsigned(op_node->optype)
                    ? (((uint16_t)a >  (uint16_t)b) ? 1 : 0)
                    : ((a >  b) ? 1 : 0);
                break;
            case PC_GEQ:
                result = cg_type_is_unsigned(op_node->optype)
                    ? (((uint16_t)a >= (uint16_t)b) ? 1 : 0)
                    : ((a >= b) ? 1 : 0);
                break;
            case PC_LES:
                result = cg_type_is_unsigned(op_node->optype)
                    ? (((uint16_t)a <  (uint16_t)b) ? 1 : 0)
                    : ((a <  b) ? 1 : 0);
                break;
            case PC_LEQ:
                result = cg_type_is_unsigned(op_node->optype)
                    ? (((uint16_t)a <= (uint16_t)b) ? 1 : 0)
                    : ((a <= b) ? 1 : 0);
                break;
            default: can_fold = false; break;
        }

        if (can_fold) {
            /* Replace: a_node becomes LDC result, b_node and op_node become NOP */
            a_node->operand.word_val = result;
            nop_node(b_node);
            nop_node(op_node);
            changes++;
            /* Don't advance — try to fold again with the next pair */
        } else {
            n = n->next;
        }
    }

    return changes;
}

/*===========================================================================
 * Pass 2: Strength Reduction
 *
 * Pattern: LDC <power-of-2>, MPI → SHL
 * Pattern: MPI by 1 → remove both
 * Pattern: MPI by 0 → POP + LDC 0
 *===========================================================================*/

static int reduce_strength(cg_ir_node_t **head, cg_ir_node_t **tail) {
    int changes = 0;
    (void)tail;

    for (cg_ir_node_t *n = *head; n && n->next; n = n->next) {
        cg_ir_node_t *val_node = n;
        cg_ir_node_t *op_node = n->next;

        /* LDC <pow2>, MPI → SHL */
        if (is_word_ldc(val_node) && op_node->opcode == PC_MPI) {
            int16_t val = val_node->operand.word_val;
            if (is_power_of_2(val) && val > 1) {
                /* Replace: val_node becomes LDC log2(val), op_node becomes SHL */
                val_node->operand.word_val = (int16_t)log2_int(val);
                op_node->opcode = PC_SHL;
                changes++;
            }
        }

        /* LDC <pow2>, UMI → SHL */
        if (is_word_ldc(val_node) && op_node->opcode == PC_UMI) {
            int16_t val = val_node->operand.word_val;
            if (is_power_of_2(val) && val > 1) {
                val_node->operand.word_val = (int16_t)log2_int(val);
                op_node->opcode = PC_SHL;
                changes++;
            }
        }

        /* size/auto: 2^k * x with a plain long load x becomes x * 2^k, so the
         * stack generator, which only special-cases a constant on the right,
         * makes the same size decision for both operand orders. */
        if (cg_inline_const_mul_mode != 0 && is_long_ldc(val_node) && val_node->next &&
            (val_node->next->opcode == PC_LOD || val_node->next->opcode == PC_LOP ||
             val_node->next->opcode == PC_LDO) &&
            cg_type_is_long_sized(val_node->next->optype) &&
            val_node->next->next &&
            (val_node->next->next->opcode == PC_MPL || val_node->next->next->opcode == PC_UML)) {
            uint32_t val = (uint32_t)val_node->operand.long_val;
            if (is_power_of_2_u32(val) && val > 1u) {
                cg_ir_node_t *rhs = val_node->next;
                val_node->next = rhs->next;
                rhs->next = val_node;
                /* Link the node before val_node to rhs. */
                if (*head == val_node) {
                    *head = rhs;
                } else {
                    for (cg_ir_node_t *q = *head; q; q = q->next) {
                        if (q->next == val_node) { q->next = rhs; break; }
                    }
                }
                changes++;
                continue;
            }
        }

        /* 32-bit LDC <pow2>, MPL/UML → SLL */
        /* In size/auto the multiply stays a multiply so both generators can
         * compare the shift against the call, as they do for 256UL * x. */
        if (cg_inline_const_mul_mode == 0 && is_long_ldc(val_node) &&
            (op_node->opcode == PC_MPL || op_node->opcode == PC_UML)) {
            uint32_t val = (uint32_t)val_node->operand.long_val;
            if (is_power_of_2_u32(val) && val > 1u) {
                val_node->operand.long_val = (int32_t)log2_u32(val);
                op_node->opcode = PC_SLL;
                changes++;
            }
        }

        /* 32-bit LDC <pow2>, UDL → SLR (unsigned divide by 2^k) */
        if (is_long_ldc(val_node) && op_node->opcode == PC_UDL) {
            uint32_t val = (uint32_t)val_node->operand.long_val;
            if (is_power_of_2_u32(val) && val > 1u) {
                val_node->operand.long_val = (int32_t)log2_u32(val);
                op_node->opcode = PC_SLR;
                changes++;
            }
        }

        /* 64-bit LDC <pow2>, MPQ/UMQ → SLQ */
        if (is_quad_ldc(val_node) &&
            (op_node->opcode == PC_MPQ || op_node->opcode == PC_UMQ)) {
            uint64_t val = (uint64_t)val_node->operand.quad_val;
            if (is_power_of_2_u64(val) && val > 1ULL) {
                val_node->operand.quad_val = (int64_t)log2_u64(val);
                op_node->opcode = PC_SLQ;
                changes++;
            }
        }

        /* 64-bit LDC <pow2>, UDQ → SRQ (unsigned divide by 2^k) */
        if (is_quad_ldc(val_node) && op_node->opcode == PC_UDQ) {
            uint64_t val = (uint64_t)val_node->operand.quad_val;
            if (is_power_of_2_u64(val) && val > 1ULL) {
                val_node->operand.quad_val = (int64_t)log2_u64(val);
                op_node->opcode = PC_SRQ;
                changes++;
            }
        }

        /* 64-bit LDC <pow2>, UQM → BNQ (val - 1) */
        if (is_quad_ldc(val_node) && op_node->opcode == PC_UQM) {
            uint64_t val = (uint64_t)val_node->operand.quad_val;
            if (is_power_of_2_u64(val)) {
                val_node->operand.quad_val = (int64_t)(val - 1ULL);
                op_node->opcode = PC_BNQ;
                changes++;
            }
        }
    }

    return changes;
}

/*===========================================================================
 * Pass 3: Identity Elimination
 *
 * Pattern: LDC 0, ADI → remove both
 * Pattern: LDC 0, SBI → remove both (0 subtracted from x = x)
 * Pattern: LDC 1, MPI → remove both
 * Pattern: LDC 0, BAD → replace with POP + LDC 0
 * Pattern: LDC $FFFF, BAD → remove both (x & FFFF = x for 16-bit)
 * Pattern: LDC 0, BIO → remove both (x | 0 = x)
 * Pattern: NOP → remove
 *===========================================================================*/

static int eliminate_identity(cg_ir_node_t **head, cg_ir_node_t **tail) {
    int changes = 0;

    for (cg_ir_node_t *prev = NULL, *n = *head; n; ) {
        /* Remove NOPs */
        if (n->opcode == PC_NOP) {
            n = remove_node(prev, n, head, tail);
            changes++;
            continue;
        }

        /* Check for LDC + binop pairs */
        if (is_word_ldc(n) && n->next && is_binop(n->next->opcode)) {
            int16_t val = n->operand.word_val;
            pcode_t op = n->next->opcode;

            bool remove_both = false;

            /* Addition/subtraction by 0 */
            if (val == 0 && (op == PC_ADI || op == PC_SBI || op == PC_BIO || op == PC_BXR)) {
                remove_both = true;
            }
            /* Multiplication/division by 1 */
            if (val == 1 && (op == PC_MPI || op == PC_DVI || op == PC_UMI || op == PC_UDI)) {
                remove_both = true;
            }
            /* AND with all bits set */
            if (val == -1 && op == PC_BAD) {
                remove_both = true;
            }
            /* Shift by 0 */
            if (val == 0 && (op == PC_SHL || op == PC_SHR || op == PC_ASR)) {
                remove_both = true;
            }

            if (remove_both) {
                cg_ir_node_t *op_next = n->next->next;
                nop_node(n);
                nop_node(n->next);
                /* Will be cleaned up by NOP removal on next pass */
                changes++;
                prev = n->next;
                n = op_next;
                continue;
            }
        }

        /* Check for 32-bit LDC + binop identity pairs */
        if (is_long_ldc(n) && n->next && is_binop(n->next->opcode)) {
            uint32_t val = (uint32_t)n->operand.long_val;
            pcode_t op = n->next->opcode;
            bool remove_both = false;

            if (val == 0u && (op == PC_ADL || op == PC_SBL || op == PC_BOL ||
                              op == PC_BXL || op == PC_SLL || op == PC_SLR ||
                              op == PC_SAR)) {
                remove_both = true;
            }
            if (val == 1u && (op == PC_MPL || op == PC_UML || op == PC_DVL ||
                              op == PC_UDL)) {
                remove_both = true;
            }
            if (val == 0xFFFFFFFFu && op == PC_BNL) {
                remove_both = true;
            }

            if (remove_both) {
                cg_ir_node_t *op_next = n->next->next;
                nop_node(n);
                nop_node(n->next);
                changes++;
                prev = n->next;
                n = op_next;
                continue;
            }
        }

        /* Check for 64-bit LDC + binop identity pairs */
        if (is_quad_ldc(n) && n->next && is_binop(n->next->opcode)) {
            uint64_t val = (uint64_t)n->operand.quad_val;
            pcode_t op = n->next->opcode;
            bool remove_both = false;

            if (val == 0ULL && (op == PC_ADQ || op == PC_SBQ || op == PC_BOQ ||
                                op == PC_BXQ || op == PC_SLQ || op == PC_SRQ ||
                                op == PC_SAQ)) {
                remove_both = true;
            }
            if (val == 1ULL && (op == PC_MPQ || op == PC_UMQ || op == PC_DVQ ||
                                op == PC_UDQ)) {
                remove_both = true;
            }
            if (val == 0xFFFFFFFFFFFFFFFFULL && op == PC_BNQ) {
                remove_both = true;
            }

            if (remove_both) {
                cg_ir_node_t *op_next = n->next->next;
                nop_node(n);
                nop_node(n->next);
                changes++;
                prev = n->next;
                n = op_next;
                continue;
            }
        }

        prev = n;
        n = n->next;
    }

    return changes;
}

/*===========================================================================
 * Pass 4: Branch Simplification
 *
 * Pattern: FJP/TJP to immediately following label → remove
 * Pattern: UJP to immediately following label → remove
 * Pattern: Unreachable code after UJP (until next label) → remove
 *===========================================================================*/

static int simplify_branches(cg_ir_node_t **head, cg_ir_node_t **tail) {
    int changes = 0;

    for (cg_ir_node_t *prev = NULL, *n = *head; n; ) {
        /* Branch to next instruction (label) */
        if ((n->opcode == PC_FJP || n->opcode == PC_TJP || n->opcode == PC_UJP) &&
            n->next && n->next->opcode == DC_LAB && n->next->q == n->q) {

            if (n->opcode == PC_FJP || n->opcode == PC_TJP) {
                /* Conditional branch to next: still need to pop the condition */
                /* Replace FJP/TJP with POP 2 (condition is a word) */
                n->opcode = PC_POP;
                n->optype = CG_TYPE_VOID;
                n->q = 2;
                changes++;
                prev = n;
                n = n->next;
            } else {
                /* UJP to next label: completely dead */
                n = remove_node(prev, n, head, tail);
                changes++;
            }
            continue;
        }

        /* Dead code after UJP (until next label or end) */
        if (n->opcode == PC_UJP && n->next && n->next->opcode != DC_LAB) {
            cg_ir_node_t *dead = n->next;
            while (dead && dead->opcode != DC_LAB && dead->opcode != DC_ENP) {
                cg_ir_node_t *next = dead->next;
                remove_node(n, dead, head, tail);
                dead = next;
                changes++;
            }
            prev = n;
            n = n->next;
            continue;
        }

        /* Dead code after RET (until next label or end) */
        if (n->opcode == PC_RET && n->next && n->next->opcode != DC_LAB &&
            n->next->opcode != DC_ENP) {
            cg_ir_node_t *dead = n->next;
            while (dead && dead->opcode != DC_LAB && dead->opcode != DC_ENP) {
                cg_ir_node_t *next = dead->next;
                remove_node(n, dead, head, tail);
                dead = next;
                changes++;
            }
            prev = n;
            n = n->next;
            continue;
        }

        prev = n;
        n = n->next;
    }

    return changes;
}

/*===========================================================================
 * Pass 5: Line Number Dedup
 *
 * Consecutive LNM nodes → keep only the last one
 *===========================================================================*/

static int dedup_line_numbers(cg_ir_node_t **head, cg_ir_node_t **tail) {
    int changes = 0;

    for (cg_ir_node_t *prev = NULL, *n = *head; n; ) {
        if (n->opcode == PC_LNM && n->next && n->next->opcode == PC_LNM) {
            /* Remove this one, keep the next */
            n = remove_node(prev, n, head, tail);
            changes++;
            continue;
        }
        prev = n;
        n = n->next;
    }

    return changes;
}

/*===========================================================================
 * Pass 6: Load-Store Peephole
 *
 * Pattern: LOD offset, POP → remove both (dead load)
 * Pattern: LDO name, POP → remove both (dead load)
 *===========================================================================*/

/* Is this load (LOD/LDO) of a volatile object in `vs`? */
static bool load_is_volatile(const cg_ir_node_t *n, const cg_volatile_set_t *vs) {
    if (!vs) return false;
    if (vs->all) return true;
    if (n->opcode == PC_LOD)
        return cg_volatile_local(vs, n->q, cg_type_size(n->optype));
    if (n->opcode == PC_LDO)
        return cg_volatile_global(vs, n->str);
    return false;
}

static int peephole_load_store(cg_ir_node_t **head, cg_ir_node_t **tail,
                               const cg_volatile_set_t *vs) {
    int changes = 0;
    (void)tail;

    for (cg_ir_node_t *n = *head; n; ) {
        /* Dead load: LOD/LDO/LDC followed by POP */
        /* A discarded read of a volatile object is the point (`vg;`), so
         * it stays. */
        if ((n->opcode == PC_LDC ||
             ((n->opcode == PC_LOD || n->opcode == PC_LDO) &&
              !load_is_volatile(n, vs))) &&
            n->next && n->next->opcode == PC_POP) {
            cg_ir_node_t *pop_node = n->next;
            /* Remove both */
            cg_ir_node_t *after = pop_node->next;
            nop_node(n);
            nop_node(pop_node);
            changes++;
            n = after;
            continue;
        }

        n = n->next;
    }

    return changes;
}

/*===========================================================================
 * Main Optimizer Entry Point
 *===========================================================================*/

/**
 * Optimize a function's IR node list.
 * Runs multiple passes until no more improvements are found.
 *
 * @param head  Pointer to IR list head
 * @param tail  Pointer to IR list tail
 * @return Total number of optimizations applied
 */
static int optimize_function(cg_ir_node_t **head, cg_ir_node_t **tail,
                             const cg_volatile_set_t *vs) {
    if (!head || !*head) return 0;

    int total_changes = 0;
    int pass_changes;
    int iterations = 0;
    const int max_iterations = 10;

    do {
        pass_changes = 0;
        pass_changes += fold_constant_widen(head);
        pass_changes += fold_constants(head, tail);
        pass_changes += reduce_strength(head, tail);
        pass_changes += eliminate_identity(head, tail);
        pass_changes += simplify_branches(head, tail);
        pass_changes += dedup_line_numbers(head, tail);
        pass_changes += peephole_load_store(head, tail, vs);
        total_changes += pass_changes;
        iterations++;
    } while (pass_changes > 0 && iterations < max_iterations);

    return total_changes;
}

int cg_optimize_function(cg_ir_node_t **head, cg_ir_node_t **tail) {
    return optimize_function(head, tail, NULL);
}

int cg_optimize_function_volatile(cg_ir_node_t **head, cg_ir_node_t **tail) {
    static const cg_volatile_set_t all = { .all = true };
    return optimize_function(head, tail, &all);
}

int cg_optimize_function_vs(cg_ir_node_t **head, cg_ir_node_t **tail,
                            const cg_volatile_set_t *vs) {
    return optimize_function(head, tail, vs);
}

/*===========================================================================
 * Direct local access (ledger CG-04)
 *
 * The front end addresses a local through its address: LLA slot, then an
 * IND, a constant-index PXA, or a value and an STO. The generic lowering of
 * those builds the address at run time (TDC / ADC #slot) and goes through
 * [$02]. ORCA/C's DAG rewrites the same trees (DAG.pas 2477-2495: pc_sto of
 * pc_lda is pc_str); this is that rewrite on the linear IR:
 *   LLA q; LDC k; [CNV word->long]; PXA s,r   ->  LLA q +/- k*s
 *   LLA q; IND o                              ->  LOD q+o
 *   LLA q; <value>; STO                       ->  <value>; STR q
 * The STO that consumes the address is found by stack depth. Every node
 * between must be on a whitelist whose stack effect is fixed by its opcode
 * and type; anything else (other calls, floats, unknown opcodes) leaves the
 * tree alone, which is always correct. Forward branches inside the value
 * are followed while the depth at each label is consistent. gen.c applies
 * these while lowering an LLA that no fused shape claimed, at every
 * optimisation level.
 *===========================================================================*/

/* Bytes a value of type t occupies on the p-code stack, or -1. */
static int stack_slot(cg_type_t t) {
    if (t == CG_TYPE_VOID) return 0;
    if (cg_type_is_float(t)) return -1;
    if (cg_type_is_quad_sized(t)) return 8;
    if (cg_type_is_long_sized(t)) return 4;
    if (cg_type_is_word_sized(t)) return 2;
    return -1;
}

static bool stack_effect(const cg_ir_node_t *n, int *pop, int *push) {
    int s;
    *pop = *push = 0;
    switch (n->opcode) {
    case PC_NOP: case PC_LNM: case DC_SYM: case DC_LOC:
        return true;
    case PC_LDC: case PC_LOD: case PC_LOP: case PC_LDO:
        return (*push = stack_slot(n->optype)) > 0;
    case PC_LLA: case PC_LAO: case PC_LAP: case PC_LCA:
        *push = 4;
        return true;
    case PC_IND:
        *pop = 4;
        return (*push = stack_slot(n->optype)) > 0;
    case PC_CNV:
        *pop = stack_slot((cg_type_t)n->q);
        *push = stack_slot((cg_type_t)n->r);
        return *pop > 0 && *push > 0;
    case PC_ADI:
        /* A 4-byte ADI adds a word to an address (CG-07). */
        if (stack_slot(n->optype) == 4) {
            *pop = 6; *push = 4;
            return true;
        }
        *pop = 4; *push = 2;
        return stack_slot(n->optype) == 2;
    case PC_SBI: case PC_MPI: case PC_DVI: case PC_MOD:
    case PC_UMI: case PC_UDI: case PC_UIM: case PC_BAD: case PC_BIO:
    case PC_BXR: case PC_SHL: case PC_SHR: case PC_ASR:
        *pop = 4; *push = 2;
        return stack_slot(n->optype) == 2;
    case PC_ADL: case PC_SBL: case PC_MPL: case PC_DVL: case PC_MDL:
    case PC_UML: case PC_UDL: case PC_ULM: case PC_BNL: case PC_BOL: case PC_BXL:
    case PC_SLL: case PC_SLR: case PC_SAR:
        *pop = 8; *push = 4;
        return stack_slot(n->optype) == 4;
    case PC_INC: case PC_DEC:           /* lowered at the operand's width */
        return stack_slot(n->optype) > 0;
    case PC_NGI: case PC_ABI: case PC_BNT: case PC_NOT:
        return stack_slot(n->optype) == 2;  /* the top word only */
    case PC_NGL: case PC_ABL: case PC_BTL:
        return stack_slot(n->optype) == 4;
    case PC_NGQ: case PC_BTQ:
        return stack_slot(n->optype) == 8;
    case PC_EQU: case PC_NEQ: case PC_GRT: case PC_GEQ: case PC_LES: case PC_LEQ:
        s = stack_slot(n->optype);
        *pop = 2 * s; *push = 2;
        return s > 0;
    case PC_CUP:
        /* r 0: caller pops the arguments; r 1: Pascal, the callee does.
         * Either way q argument bytes go and the result comes back. SANE
         * (r 2) and inline toolbox (r 3) calls differ, so they stop. */
        if (n->r != 0 && n->r != 1) return false;
        *pop = n->q;
        return (*push = stack_slot(n->optype)) >= 0 && *push != 8;
    case PC_STR: case PC_SRO:
        return (*pop = stack_slot(n->optype)) > 0;
    default:
        return false;
    }
}

#define LOCAL_SCAN_LIMIT 256
#define LOCAL_SCAN_LABELS 16

/* The STO consuming the address an LLA pushed, or NULL. */
static cg_ir_node_t *consuming_store(cg_ir_node_t *lla) {
    int depth = 0, nlab = 0;
    int lab_id[LOCAL_SCAN_LABELS], lab_depth[LOCAL_SCAN_LABELS];
    bool reachable = true;
    int steps = 0;
    for (cg_ir_node_t *p = lla->next; p && steps < LOCAL_SCAN_LIMIT; p = p->next, steps++) {
        if (p->opcode == DC_LAB) {
            int i = 0;
            while (i < nlab && lab_id[i] != p->q) i++;
            if (i == nlab)
                return NULL;        /* may be reached from outside the window */
            if (reachable && lab_depth[i] != depth)
                return NULL;
            depth = lab_depth[i];
            lab_id[i] = lab_id[--nlab];
            lab_depth[i] = lab_depth[nlab];
            reachable = true;
            continue;
        }
        if (!reachable)
            continue;               /* dead after a UJP until its label */
        if (p->opcode == PC_FJP || p->opcode == PC_TJP || p->opcode == PC_UJP) {
            if (p->opcode != PC_UJP) {
                if (depth < 2) return NULL;
                depth -= 2;
            }
            int i = 0;
            while (i < nlab && lab_id[i] != p->q) i++;
            if (i < nlab) {
                if (lab_depth[i] != depth) return NULL;
            } else {
                if (nlab == LOCAL_SCAN_LABELS) return NULL;
                lab_id[nlab] = p->q;
                lab_depth[nlab++] = depth;
            }
            if (p->opcode == PC_UJP)
                reachable = false;
            continue;
        }
        if (p->opcode == PC_STO) {
            int v = stack_slot(p->optype);
            if (v <= 0) return NULL;
            if (depth == v)
                return nlab == 0 ? p : NULL;
            if (depth < v + 4) return NULL;
            depth -= v + 4;         /* a store wholly above ours */
            continue;
        }
        int pop, push;
        if (!stack_effect(p, &pop, &push) || pop > depth)
            return NULL;
        depth += push - pop;
    }
    return NULL;
}

/* LLA q; LDC k; ADI  ->  LLA q+k (a member displacement, with
 * fold_member: gen.c asks only after its field fusions declined), and
 * LLA q; LDC k; [CNV word->long]; PXA s,r  ->  LLA q +/- k*s, with the
 * folded nodes unlinked. The address is the one the run-time sum gives
 * for any index inside the frame (bank 0, as the LLA's own). Returns
 * whether it folded. */
int cg_fold_local_index(cg_ir_node_t *lla, int fold_member) {
    int folded = 0;
    for (;;) {
        cg_ir_node_t *k = lla->next, *cnv = NULL, *pxa;
        if (!k || k->opcode != PC_LDC) break;
        int64_t off;
        if (fold_member && cg_type_is_word_sized(k->optype) && k->next &&
            k->next->opcode == PC_ADI) {
            /* A member displacement: LLA q; LDC k; ADI -> LLA q+k.
             * The frame is in bank 0, so neither width of add can
             * carry out of it. */
            cg_ir_node_t *adi = k->next;
            int64_t slot = (int64_t)lla->q + (int16_t)k->operand.word_val;
            if (slot < 0 || slot > 0x7FFF) break;
            lla->q = (int32_t)slot;
            lla->next = adi->next;
            nop_node(k);
            nop_node(adi);
            folded = 1;
            continue;
        }
        if (cg_type_is_long_sized(k->optype)) {
            off = (int32_t)k->operand.long_val;
            pxa = k->next;
        } else if (cg_type_is_word_sized(k->optype) && k->next &&
                   k->next->opcode == PC_CNV &&
                   (k->next->q == CG_TYPE_WORD || k->next->q == CG_TYPE_UWORD) &&
                   cg_type_is_long_sized((cg_type_t)k->next->r)) {
            cnv = k->next;
            off = k->next->q == CG_TYPE_WORD ? (int64_t)(int16_t)k->operand.word_val
                                             : (int64_t)(uint16_t)k->operand.word_val;
            pxa = cnv->next;
        } else {
            break;
        }
        if (!pxa || pxa->opcode != PC_PXA || pxa->q <= 0) break;
        int64_t slot = (int64_t)lla->q + (pxa->r ? -off : off) * pxa->q;
        if (slot < 0 || slot > 0x7FFF) break;
        lla->q = (int32_t)slot;
        lla->next = pxa->next;
        nop_node(k);
        if (cnv) nop_node(cnv);
        nop_node(pxa);
        folded = 1;
    }
    return folded;
}

/* The STO that consumes the address an LLA pushed, when every node between
 * is on the whitelist; NULL otherwise. The caller turns it into STR. */
cg_ir_node_t *cg_local_store_of(cg_ir_node_t *lla) {
    return consuming_store(lla);
}
