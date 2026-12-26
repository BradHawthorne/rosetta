/*
 * opt_hints.c - Pattern-Based Optimization Hints for deasmiigs
 *
 * Identifies code patterns that could be optimized and generates
 * hints for the programmer or an optimizer to improve the code.
 *
 * Part of Project Rosetta v2.0.0
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>

/* MSVC compatibility */
#ifdef _MSC_VER
#define strdup _strdup
#endif

#include "deasmiigs.h"
#include "disasm_internal.h"
#include <lib65816.h>

/*===========================================================================
 * Peephole Pattern Table
 *===========================================================================*/

/* Peephole pattern */
typedef struct {
    const char      *name;          /* Pattern name */
    uint8_t         opcodes[8];     /* Opcode sequence to match */
    size_t          length;         /* Pattern length */
    uint8_t         replacement[8]; /* Replacement opcodes */
    size_t          repl_length;    /* Replacement length */
    uint32_t        savings;        /* Bytes/cycles saved */
} peephole_t;

/* Standard peephole patterns for 65816 */
static const peephole_t peephole_patterns[] = {
    /* PHA/PLA when A unchanged */
    {"Redundant PHA/PLA", {0x48, 0x68}, 2, {0xEA, 0xEA}, 2, 7},
    /* LDA/STA to same address */
    {"Load after store", {0x8D, 0xAD}, 2, {0x8D, 0xEA}, 2, 4},
    /* TAX/TXA in sequence */
    {"Transfer roundtrip", {0xAA, 0x8A}, 2, {0xEA, 0xEA}, 2, 4},
    /* TAY/TYA in sequence */
    {"Transfer roundtrip", {0xA8, 0x98}, 2, {0xEA, 0xEA}, 2, 4},
    /* CLC/ADC #0 */
    {"Add zero", {0x18, 0x69, 0x00}, 3, {0xEA, 0xEA, 0xEA}, 3, 4},
    /* SEC/SBC #0 */
    {"Subtract zero", {0x38, 0xE9, 0x00}, 3, {0xEA, 0xEA, 0xEA}, 3, 4},
    /* AND #$FF (8-bit mode) */
    {"AND with all bits", {0x29, 0xFF}, 2, {0xEA, 0xEA}, 2, 2},
    /* ORA #$00 */
    {"OR with zero", {0x09, 0x00}, 2, {0xEA, 0xEA}, 2, 2},
    /* EOR #$00 */
    {"XOR with zero", {0x49, 0x00}, 2, {0xEA, 0xEA}, 2, 2},
    {NULL, {0}, 0, {0}, 0, 0}
};

/*===========================================================================
 * Optimization Context Management
 *===========================================================================*/

/* Create optimization context */
opt_ctx_t *opt_create(disasm_instr_t *instrs, size_t count) {
    opt_ctx_t *ctx = calloc(1, sizeof(opt_ctx_t));
    if (!ctx) return NULL;

    ctx->hint_capacity = 256;
    ctx->hints = calloc(ctx->hint_capacity, sizeof(opt_hint_t));
    if (!ctx->hints) {
        free(ctx);
        return NULL;
    }

    ctx->instrs = instrs;
    ctx->instr_count = count;
    return ctx;
}

/* Destroy optimization context */
void opt_destroy(opt_ctx_t *ctx) {
    if (!ctx) return;

    for (size_t i = 0; i < ctx->hint_count; i++) {
        free(ctx->hints[i].description);
    }
    free(ctx->hints);
    free(ctx);
}

/* Add optimization hint */
static bool opt_add_hint(opt_ctx_t *ctx, uint32_t addr, opt_hint_type_t type,
                         opt_priority_t priority, uint32_t savings,
                         uint32_t related, const char *desc) {
    if (!ctx) return false;

    /* Grow array if needed */
    if (ctx->hint_count >= ctx->hint_capacity) {
        size_t new_cap = ctx->hint_capacity * 2;
        opt_hint_t *new_hints = realloc(ctx->hints, new_cap * sizeof(opt_hint_t));
        if (!new_hints) return false;
        ctx->hints = new_hints;
        ctx->hint_capacity = new_cap;
    }

    opt_hint_t *hint = &ctx->hints[ctx->hint_count];
    hint->addr = addr;
    hint->type = type;
    hint->priority = priority;
    hint->savings = savings;
    hint->related_addr = related;
    hint->description = desc ? strdup(desc) : NULL;
    hint->flags = 0;

    ctx->total_savings += savings;
    ctx->hint_count++;
    return true;
}

/*===========================================================================
 * Pattern Checking Functions
 *===========================================================================*/

/* Check for peephole patterns */
static void opt_check_peephole(opt_ctx_t *ctx, size_t idx) {
    if (!ctx || idx >= ctx->instr_count) return;

    for (int p = 0; peephole_patterns[p].name; p++) {
        const peephole_t *pat = &peephole_patterns[p];

        /* Check if pattern matches */
        bool match = true;
        size_t pi = 0;
        size_t ii = idx;

        while (pi < pat->length && ii < ctx->instr_count) {
            if (ctx->instrs[ii].bytes[0] != pat->opcodes[pi]) {
                match = false;
                break;
            }
            pi++;
            ii++;
        }

        if (match && pi == pat->length) {
            char desc[128];
            snprintf(desc, sizeof(desc), "%s: %zu byte pattern at $%06X",
                     pat->name, pat->length, ctx->instrs[idx].address);
            opt_add_hint(ctx, ctx->instrs[idx].address, OPT_PEEPHOLE,
                         OPT_PRI_MEDIUM, pat->savings, 0, desc);
        }
    }
}

/* Check for redundant loads */
static void opt_check_redundant_loads(opt_ctx_t *ctx) {
    if (!ctx) return;

    /* Track last value loaded into A, X, Y */
    uint32_t last_lda_addr = 0;
    uint32_t last_ldx_addr = 0;
    uint32_t last_ldy_addr = 0;
    uint16_t last_lda_operand = 0xFFFF;
    uint16_t last_ldx_operand = 0xFFFF;
    uint16_t last_ldy_operand = 0xFFFF;

    for (size_t i = 0; i < ctx->instr_count; i++) {
        disasm_instr_t *instr = &ctx->instrs[i];
        uint8_t op = instr->bytes[0];

        /* Check LDA patterns */
        if (op == 0xA9 || op == 0xA5 || op == 0xAD) {  /* LDA imm/zp/abs */
            if (last_lda_addr && instr->operand == last_lda_operand) {
                char desc[128];
                snprintf(desc, sizeof(desc),
                         "Redundant LDA: same value loaded at $%06X",
                         last_lda_addr);
                opt_add_hint(ctx, instr->address, OPT_REDUNDANT_LOAD,
                             OPT_PRI_MEDIUM, 3, last_lda_addr, desc);
            }
            last_lda_addr = instr->address;
            last_lda_operand = (uint16_t)instr->operand;
        }

        /* Check LDX patterns */
        if (op == 0xA2 || op == 0xA6 || op == 0xAE) {  /* LDX imm/zp/abs */
            if (last_ldx_addr && instr->operand == last_ldx_operand) {
                char desc[128];
                snprintf(desc, sizeof(desc),
                         "Redundant LDX: same value loaded at $%06X",
                         last_ldx_addr);
                opt_add_hint(ctx, instr->address, OPT_REDUNDANT_LOAD,
                             OPT_PRI_MEDIUM, 3, last_ldx_addr, desc);
            }
            last_ldx_addr = instr->address;
            last_ldx_operand = (uint16_t)instr->operand;
        }

        /* Check LDY patterns */
        if (op == 0xA0 || op == 0xA4 || op == 0xAC) {  /* LDY imm/zp/abs */
            if (last_ldy_addr && instr->operand == last_ldy_operand) {
                char desc[128];
                snprintf(desc, sizeof(desc),
                         "Redundant LDY: same value loaded at $%06X",
                         last_ldy_addr);
                opt_add_hint(ctx, instr->address, OPT_REDUNDANT_LOAD,
                             OPT_PRI_MEDIUM, 3, last_ldy_addr, desc);
            }
            last_ldy_addr = instr->address;
            last_ldy_operand = (uint16_t)instr->operand;
        }

        /* Invalidate on control flow or store */
        if (op == 0x20 || op == 0x22 || op == 0x4C || op == 0x5C ||
            op == 0x60 || op == 0x6B || op == 0x40) {
            last_lda_addr = last_ldx_addr = last_ldy_addr = 0;
            last_lda_operand = last_ldx_operand = last_ldy_operand = 0xFFFF;
        }
    }
}

/* Check for strength reduction opportunities */
static void opt_check_strength_reduction(opt_ctx_t *ctx) {
    if (!ctx) return;

    for (size_t i = 0; i < ctx->instr_count; i++) {
        disasm_instr_t *instr = &ctx->instrs[i];

        /* ASL A; ASL A can become shifting by a larger amount */
        if (instr->bytes[0] == 0x0A && i + 1 < ctx->instr_count &&
            ctx->instrs[i + 1].bytes[0] == 0x0A) {
            opt_add_hint(ctx, instr->address, OPT_STRENGTH_RED,
                         OPT_PRI_LOW, 1, 0,
                         "Multiple ASL A: consider using lookup table for multiply");
        }

        /* Multiply by power of 2 using shifts */
        if (instr->bytes[0] == 0x69 || instr->bytes[0] == 0x65) {  /* ADC */
            /* Could check if adding self (multiply by 2) */
        }
    }
}

/* Check for tail call optimization */
static void opt_check_tail_calls(opt_ctx_t *ctx) {
    if (!ctx) return;

    for (size_t i = 0; i + 1 < ctx->instr_count; i++) {
        disasm_instr_t *instr = &ctx->instrs[i];
        disasm_instr_t *next = &ctx->instrs[i + 1];

        /* JSR followed by RTS -> can be JMP */
        if ((instr->bytes[0] == 0x20 || instr->bytes[0] == 0x22) &&
            next->bytes[0] == 0x60) {
            char desc[128];
            snprintf(desc, sizeof(desc),
                     "Tail call: JSR/JSL at $%06X followed by RTS",
                     instr->address);
            opt_add_hint(ctx, instr->address, OPT_TAIL_CALL,
                         OPT_PRI_HIGH, 6, next->address, desc);
        }
    }
}

/*===========================================================================
 * Main Analysis Entry Points
 *===========================================================================*/

/* Perform full optimization analysis */
void opt_analyze(opt_ctx_t *ctx) {
    if (!ctx) return;

    /* Check peephole patterns */
    for (size_t i = 0; i < ctx->instr_count; i++) {
        opt_check_peephole(ctx, i);
    }

    /* Check other optimizations */
    opt_check_redundant_loads(ctx);
    opt_check_strength_reduction(ctx);
    opt_check_tail_calls(ctx);
}

/* Get optimization statistics */
void opt_get_stats(const opt_ctx_t *ctx, size_t *hint_count,
                   uint32_t *total_savings, size_t counts[12]) {
    if (!ctx) return;

    if (hint_count) *hint_count = ctx->hint_count;
    if (total_savings) *total_savings = ctx->total_savings;

    if (counts) {
        memset(counts, 0, 12 * sizeof(size_t));
        for (size_t i = 0; i < ctx->hint_count; i++) {
            if (ctx->hints[i].type < 12) {
                counts[ctx->hints[i].type]++;
            }
        }
    }
}

/*===========================================================================
 * Output Functions
 *===========================================================================*/

/* Get optimization hint type name */
const char *opt_hint_type_name(opt_hint_type_t type) {
    static const char *names[] = {
        "NONE", "REDUNDANT_LOAD", "DEAD_STORE", "STRENGTH_RED",
        "PEEPHOLE", "LOOP_INVARIANT", "COMMON_SUBEXPR", "TAIL_CALL",
        "BRANCH_THREAD", "CONST_FOLD", "INLINE", "UNROLL"
    };
    if (type < sizeof(names) / sizeof(names[0])) {
        return names[type];
    }
    return "UNKNOWN";
}

/* Get optimization hint at a specific address */
const opt_hint_t *opt_get_hint_at(const opt_ctx_t *ctx, uint32_t addr) {
    if (!ctx) return NULL;

    for (size_t i = 0; i < ctx->hint_count; i++) {
        if (ctx->hints[i].addr == addr) {
            return &ctx->hints[i];
        }
    }
    return NULL;
}

/* Print optimization hints */
void opt_print(const opt_ctx_t *ctx, FILE *fp) {
    if (!ctx || !fp) return;

    fprintf(fp, "; === Optimization Hints Report ===\n");
    fprintf(fp, "; Total hints: %zu\n", ctx->hint_count);
    fprintf(fp, "; Estimated savings: %u cycles/bytes\n\n", ctx->total_savings);

    const char *type_names[] = {
        "NONE", "REDUNDANT_LOAD", "DEAD_STORE", "STRENGTH_RED",
        "PEEPHOLE", "LOOP_INVARIANT", "COMMON_SUBEXPR", "TAIL_CALL",
        "BRANCH_THREAD", "CONST_FOLD", "INLINE", "UNROLL"
    };
    const char *pri_names[] = {"LOW", "MEDIUM", "HIGH", "CRITICAL"};

    fprintf(fp, "; Address   Type              Priority  Savings  Description\n");
    fprintf(fp, "; ---------------------------------------------------------------\n");

    for (size_t i = 0; i < ctx->hint_count; i++) {
        opt_hint_t *hint = &ctx->hints[i];
        fprintf(fp, "; $%06X   %-16s  %-8s  %-7u  %s\n",
                hint->addr,
                type_names[hint->type],
                pri_names[hint->priority],
                hint->savings,
                hint->description ? hint->description : "");
    }
}
