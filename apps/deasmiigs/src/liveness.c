/*
 * liveness.c - Register Liveness Analysis for deasmiigs
 *
 * Performs dataflow analysis to determine which registers are live
 * (contain values that may be used) at each program point.
 * Used for:
 * - Dead code elimination detection
 * - Register allocation optimization hints
 * - Understanding value flow through functions
 *
 * Based on Iteration 42 implementation with enhanced features:
 * - 12-bit register flags (A, X, Y, S, D, DBR, PBR, P, C, Z, N, V)
 * - Dead code tracking with reasons
 * - Convergence statistics
 * - Backward dataflow computation
 *
 * Part of Project Rosetta v2.0.0
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>

#include "deasm_bytes.h"
#include "deasmiigs.h"
#include "disasm_internal.h"
#include <lib65816.h>

/*===========================================================================
 * Register Liveness Types (enhanced from Iteration 42)
 *===========================================================================*/

/* Register identifiers for liveness tracking */
typedef enum {
    LIVE_REG_A      = 0x0001,   /* Accumulator */
    LIVE_REG_X      = 0x0002,   /* X index register */
    LIVE_REG_Y      = 0x0004,   /* Y index register */
    LIVE_REG_S      = 0x0008,   /* Stack pointer */
    LIVE_REG_D      = 0x0010,   /* Direct page register */
    LIVE_REG_DBR    = 0x0020,   /* Data bank register */
    LIVE_REG_PBR    = 0x0040,   /* Program bank register */
    LIVE_REG_P      = 0x0080,   /* Processor status */
    LIVE_REG_C      = 0x0100,   /* Carry flag (subset of P) */
    LIVE_REG_Z      = 0x0200,   /* Zero flag (subset of P) */
    LIVE_REG_N      = 0x0400,   /* Negative flag (subset of P) */
    LIVE_REG_V      = 0x0800,   /* Overflow flag (subset of P) */
    LIVE_ALL        = 0x0FFF,   /* All registers */
} live_reg_t;

/* Liveness info at one program point */
typedef struct {
    uint32_t    addr;           /* Instruction address */
    uint16_t    live_in;        /* Registers live on entry */
    uint16_t    live_out;       /* Registers live on exit */
    uint16_t    gen;            /* Registers defined (generated) here */
    uint16_t    kill;           /* Registers killed (overwritten) here */
    uint16_t    use;            /* Registers used (read) here */
    /* Ledger DSM-10: the dataflow used array adjacency as the CFG, so a
     * branch never reached its target and a back-edge did not exist. */
    uint8_t     opcode;         /* The instruction, for successor decisions */
    int         target_index;   /* Branch/jump target point, or -1 */
} liveness_point_t;

/* Dead code entry */
typedef struct {
    uint32_t    addr;           /* Instruction address */
    uint16_t    dead_regs;      /* Registers that are dead here */
    char        reason[64];     /* Why considered dead */
} dead_code_entry_t;

/* Liveness analysis context */
typedef struct {
    liveness_point_t *points;   /* Per-instruction liveness */
    size_t          point_count;
    size_t          point_capacity;

    dead_code_entry_t *dead;    /* Dead code entries */
    size_t          dead_count;
    size_t          dead_capacity;

    /* Statistics */
    size_t          total_instrs;       /* Total instructions analyzed */
    size_t          dead_stores;        /* Dead store operations */
    size_t          dead_loads;         /* Dead load operations */
    size_t          redundant_ops;      /* Redundant operations */
    float           avg_live_regs;      /* Average live registers */
    size_t          max_live_regs;      /* Max live registers at once */

    /* Analysis state */
    bool            converged;          /* Fixed-point reached */
    size_t          iterations;         /* Iterations to converge */
} liveness_ctx_t;

/*===========================================================================
 * Context Management
 *===========================================================================*/

/* Create liveness analysis context */
static liveness_ctx_t *liveness_ctx_create(void) {
    liveness_ctx_t *ctx = calloc(1, sizeof(liveness_ctx_t));
    if (!ctx) return NULL;

    ctx->point_capacity = 512;
    ctx->points = calloc(ctx->point_capacity, sizeof(liveness_point_t));

    ctx->dead_capacity = 64;
    ctx->dead = calloc(ctx->dead_capacity, sizeof(dead_code_entry_t));

    if (!ctx->points || !ctx->dead) {
        free(ctx->points);
        free(ctx->dead);
        free(ctx);
        return NULL;
    }

    return ctx;
}

/* Destroy liveness context */
static void liveness_ctx_destroy(liveness_ctx_t *ctx) {
    if (!ctx) return;
    free(ctx->points);
    free(ctx->dead);
    free(ctx);
}

/*===========================================================================
 * Register Use/Def Analysis
 *===========================================================================*/

/* Get registers used by opcode */
static uint16_t liveness_get_use(uint8_t opcode) {
    uint16_t use = 0;

    switch (opcode) {
        /* Uses A */
        case 0x8D: case 0x85: case 0x95: case 0x9D: case 0x99:  /* STA */
        case 0x81: case 0x91: case 0x87: case 0x97: case 0x83: case 0x93:
        case 0x8F: case 0x9F:  /* STA long */
        case 0x0A: case 0x2A: case 0x4A: case 0x6A:  /* Shifts on A */
        case 0x48:  /* PHA */
            use |= LIVE_REG_A;
            break;

        /* Uses X */
        case 0x8E: case 0x86: case 0x96:  /* STX */
        case 0xDA:  /* PHX */
        case 0xCA: case 0xE8:  /* DEX, INX */
        case 0x9A:  /* TXS */
            use |= LIVE_REG_X;
            break;

        /* Uses Y */
        case 0x8C: case 0x84: case 0x94:  /* STY */
        case 0x5A:  /* PHY */
        case 0x88: case 0xC8:  /* DEY, INY */
            use |= LIVE_REG_Y;
            break;
    }

    /* Indexed modes use X or Y */
    if ((opcode & 0x1F) == 0x1D || (opcode & 0x1F) == 0x1E ||
        (opcode & 0x1F) == 0x1C || (opcode & 0x1F) == 0x01 ||
        (opcode & 0x1F) == 0x15 || (opcode & 0x1F) == 0x16) {
        use |= LIVE_REG_X;
    }
    if ((opcode & 0x1F) == 0x19 || (opcode & 0x1F) == 0x11 ||
        (opcode & 0x1F) == 0x17) {
        use |= LIVE_REG_Y;
    }

    /* ADC/SBC use carry */
    if ((opcode & 0x1F) == 0x09 || (opcode & 0x1F) == 0x05 ||
        (opcode & 0x1F) == 0x0D || (opcode & 0x1F) == 0x15 ||
        (opcode & 0x1F) == 0x1D || (opcode & 0x1F) == 0x19) {
        use |= LIVE_REG_C;
    }

    /* Ledger DSM-10.  The hand-written cases above list STA/PHA/shifts as
     * reading A and STX/STY/DEX/INX/DEY/INY as reading X or Y, and stop there.
     * Every ALU instruction reads A -- ADC, SBC, AND, ORA, EOR, and CMP, which
     * appears in NEITHER table -- and so do the transfers and INC A / DEC A.
     * CPX and CPY read X and Y.  A missing use is not a missing annotation: a
     * parameter is a register READ BEFORE IT IS WRITTEN, so a routine whose
     * first touch of A is `CMP #5` did not report A as a parameter at all.
     *
     * Classified from the shared opcode table's mnemonic rather than by hand,
     * because the hand-written half is what was incomplete.  The indexed-mode
     * heuristic above still adds X/Y and is unaffected. */
    {
        const opcode_info_t *oi = lib65816_get_opcode(opcode);
        const char *n = (oi && oi->name) ? oi->name : NULL;
        if (n) {
            /* Reads the accumulator. */
            if (!strcmp(n, "ADC") || !strcmp(n, "SBC") || !strcmp(n, "AND") ||
                !strcmp(n, "ORA") || !strcmp(n, "EOR") || !strcmp(n, "CMP") ||
                !strcmp(n, "BIT") || !strcmp(n, "STA") || !strcmp(n, "PHA") ||
                !strcmp(n, "TAX") || !strcmp(n, "TAY") || !strcmp(n, "TCD") ||
                !strcmp(n, "TCS") || !strcmp(n, "XBA") || !strcmp(n, "TRB") ||
                !strcmp(n, "TSB") || !strcmp(n, "MVN") || !strcmp(n, "MVP"))
                use |= LIVE_REG_A;
            /* INC/DEC read what they write, but only in accumulator mode --
             * `INC $1234` does not touch A. */
            if ((!strcmp(n, "INC") || !strcmp(n, "DEC") || !strcmp(n, "INA") ||
                 !strcmp(n, "DEA") || !strcmp(n, "ASL") || !strcmp(n, "LSR") ||
                 !strcmp(n, "ROL") || !strcmp(n, "ROR")) &&
                oi->addr_mode == AM_ACCUMULATOR)
                use |= LIVE_REG_A;
            /* Reads X. */
            if (!strcmp(n, "CPX") || !strcmp(n, "STX") || !strcmp(n, "PHX") ||
                !strcmp(n, "DEX") || !strcmp(n, "INX") || !strcmp(n, "TXA") ||
                !strcmp(n, "TXS") || !strcmp(n, "TXY"))
                use |= LIVE_REG_X;
            /* Reads Y. */
            if (!strcmp(n, "CPY") || !strcmp(n, "STY") || !strcmp(n, "PHY") ||
                !strcmp(n, "DEY") || !strcmp(n, "INY") || !strcmp(n, "TYA") ||
                !strcmp(n, "TYX"))
                use |= LIVE_REG_Y;
            /* The block moves read both index registers as well as A. */
            if (!strcmp(n, "MVN") || !strcmp(n, "MVP"))
                use |= LIVE_REG_X | LIVE_REG_Y;
        }
    }

    return use;
}

/* Get registers defined (killed) by opcode */
static uint16_t liveness_get_def(uint8_t opcode) {
    uint16_t def = 0;

    switch (opcode) {
        /* Defines A */
        case 0xA9: case 0xA5: case 0xAD: case 0xB5: case 0xBD: case 0xB9:
        case 0xA1: case 0xB1: case 0xA7: case 0xB7: case 0xA3: case 0xB3:  /* LDA */
        case 0xAF: case 0xBF:  /* LDA long */
        case 0x68:  /* PLA */
        case 0x8A: case 0x98:  /* TXA, TYA */
        case 0x69: case 0x65: case 0x6D: case 0x75: case 0x7D: case 0x79:  /* ADC */
        case 0xE9: case 0xE5: case 0xED: case 0xF5: case 0xFD: case 0xF9:  /* SBC */
        case 0x29: case 0x25: case 0x2D: case 0x35: case 0x3D: case 0x39:  /* AND */
        case 0x09: case 0x05: case 0x0D: case 0x15: case 0x1D: case 0x19:  /* ORA */
        case 0x49: case 0x45: case 0x4D: case 0x55: case 0x5D: case 0x59:  /* EOR */
        case 0x0A: case 0x2A: case 0x4A: case 0x6A:  /* ASL/ROL/LSR/ROR A */
            def |= LIVE_REG_A;
            break;

        /* Defines X */
        case 0xA2: case 0xA6: case 0xAE: case 0xB6: case 0xBE:  /* LDX */
        case 0xFA:  /* PLX */
        case 0xAA: case 0xBA:  /* TAX, TSX */
        case 0xCA: case 0xE8:  /* DEX, INX */
            def |= LIVE_REG_X;
            break;

        /* Defines Y */
        case 0xA0: case 0xA4: case 0xAC: case 0xB4: case 0xBC:  /* LDY */
        case 0x7A:  /* PLY */
        case 0xA8:  /* TAY */
        case 0x88: case 0xC8:  /* DEY, INY */
            def |= LIVE_REG_Y;
            break;

        /* Defines flags */
        case 0x18: case 0x38:  /* CLC, SEC */
            def |= LIVE_REG_C;
            break;
        case 0x58: case 0x78:  /* CLI, SEI */
        case 0xB8:  /* CLV */
        case 0xD8: case 0xF8:  /* CLD, SED */
            def |= LIVE_REG_P;
            break;
    }

    /* Most instructions set N and Z flags */
    if ((opcode & 0xE0) == 0xA0 || (opcode & 0xE0) == 0x60 ||
        (opcode & 0xE0) == 0x40 || (opcode & 0xE0) == 0x00 ||
        (opcode & 0xE0) == 0xC0 || (opcode & 0xE0) == 0xE0) {
        def |= LIVE_REG_N | LIVE_REG_Z;
    }

    return def;
}

/*===========================================================================
 * Liveness Analysis Core
 *===========================================================================*/

/* Analyze one instruction */
static void liveness_analyze_instr(liveness_ctx_t *ctx, uint8_t opcode, uint32_t addr) {
    if (!ctx) return;

    /* Grow array if needed */
    if (ctx->point_count >= ctx->point_capacity) {
        size_t new_cap = ctx->point_capacity * 2;
        liveness_point_t *new_pts = realloc(ctx->points,
                                             new_cap * sizeof(liveness_point_t));
        if (!new_pts) return;
        ctx->points = new_pts;
        ctx->point_capacity = new_cap;
    }

    liveness_point_t *pt = &ctx->points[ctx->point_count++];
    memset(pt, 0, sizeof(*pt));
    pt->addr = addr;
    pt->use = liveness_get_use(opcode);
    pt->gen = liveness_get_def(opcode);
    pt->kill = pt->gen;  /* Definitions kill previous value */
    pt->opcode = opcode;          /* ledger DSM-10 */
    pt->target_index = -1;        /* resolved after the walk */
}

/* Add dead code entry */
static void liveness_add_dead(liveness_ctx_t *ctx, uint32_t addr,
                              uint16_t dead_regs, const char *reason) {
    if (!ctx) return;

    if (ctx->dead_count >= ctx->dead_capacity) {
        size_t new_cap = ctx->dead_capacity * 2;
        dead_code_entry_t *new_dead = realloc(ctx->dead, new_cap * sizeof(dead_code_entry_t));
        if (!new_dead) return;
        ctx->dead = new_dead;
        ctx->dead_capacity = new_cap;
    }

    dead_code_entry_t *entry = &ctx->dead[ctx->dead_count++];
    entry->addr = addr;
    entry->dead_regs = dead_regs;
    strncpy(entry->reason, reason, 63);
    entry->reason[63] = '\0';
}

/* Ledger DSM-10.  Real successors, and a seed that is not read back as a result.
 *
 * The old dataflow was `points[i-2].live_out |= points[i-1].live_in` -- the
 * predecessor was array adjacency, so a branch's target never fed the branch and
 * a back-edge did not exist.  It also seeded `live_out = A|X|Y` at the last
 * point and then READ THAT BACK: `params_detected` came from `live_in` at entry,
 * which the seed reached through every instruction that did not kill it, and
 * `returns_detected` came from `live_out` at the exit, which IS the seed.  So a
 * plain `LDX #0 / LDA tbl,X / STA out,X / INX / CPX / BNE` loop reported
 * `params(Y)` for a register it never touches, and every function reported
 * returning A, X and Y.
 *
 * Three separate things are needed, and they want different seeds:
 *
 *   - DEAD STORES want a conservative exit (assume the caller uses everything),
 *     or a function that returns a value in A gets its final `LDA` reported as a
 *     dead store.  That run is unchanged.
 *   - PARAMETERS want an EMPTY exit.  A parameter is a register read before it
 *     is written on some path from entry -- the standard upward-exposed use --
 *     and assuming registers live after the return is exactly what turned an
 *     untouched register into a parameter.
 *   - RETURNS cannot be known without the callers.  What is knowable is that a
 *     register the function never WRITES cannot be one, so that is what is
 *     reported: an over-approximation, but a true one, in place of a constant.
 */
/* A local twin of loops.c's predicate: that one is file-static there, and
 * this file needs the same eight opcodes for its successor walk. */
static bool liveness_is_cond_branch(uint8_t op) {
    switch (op) {
        case 0x10: case 0x30: case 0x50: case 0x70:
        case 0x90: case 0xB0: case 0xD0: case 0xF0:
            return true;
        default:
            return false;
    }
}

static bool liveness_is_terminator(uint8_t op) {
    switch (op) {
        case 0x60:  /* RTS */
        case 0x6B:  /* RTL */
        case 0x40:  /* RTI */
        case 0x4C:  /* JMP abs   */
        case 0x5C:  /* JML long  */
        case 0x6C:  /* JMP (abs) */
        case 0x7C:  /* JMP (abs,X) */
        case 0xDC:  /* JML [abs] */
        case 0x80:  /* BRA */
        case 0x82:  /* BRL */
            return true;
        default:
            return false;
    }
}

/* Index of the point at `addr`, or -1.  Points are in address order. */
static int liveness_index_of(const liveness_ctx_t *ctx, uint32_t addr) {
    if (!ctx) return -1;
    size_t lo = 0, hi = ctx->point_count;
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        if (ctx->points[mid].addr == addr) return (int)mid;
        if (ctx->points[mid].addr < addr) lo = mid + 1;
        else hi = mid;
    }
    return -1;
}

/* One backward fixpoint.  `exit_live` is what is assumed live after every
 * terminator; successors are the real ones -- fall-through unless the opcode
 * ends the block, plus the resolved branch/jump target. */
static void liveness_solve(liveness_ctx_t *ctx, uint16_t exit_live) {
    if (!ctx || ctx->point_count == 0) return;

    for (size_t i = 0; i < ctx->point_count; i++) {
        ctx->points[i].live_in = 0;
        ctx->points[i].live_out = 0;
    }

    bool changed = true;
    ctx->iterations = 0;

    while (changed && ctx->iterations < 100) {
        changed = false;
        ctx->iterations++;

        for (size_t i = ctx->point_count; i > 0; i--) {
            liveness_point_t *pt = &ctx->points[i - 1];
            uint16_t out = 0;
            bool terminal = true;

            if (!liveness_is_terminator(pt->opcode)) {
                terminal = false;
                if (i < ctx->point_count) out |= ctx->points[i].live_in;
            }
            if (pt->target_index >= 0) {
                terminal = false;
                out |= ctx->points[pt->target_index].live_in;
            }
            /* Nothing follows: this is an exit of the region. */
            if (terminal) out |= exit_live;

            uint16_t old_in = pt->live_in;
            pt->live_out = out;
            pt->live_in = pt->use | (out & ~pt->kill);
            if (pt->live_in != old_in) changed = true;
        }
    }

    ctx->converged = !changed;
}

/* Compute liveness (backward dataflow) */
static void liveness_compute(liveness_ctx_t *ctx) {
    if (!ctx || ctx->point_count == 0) return;

    /* Initialize: last instruction has all registers live out (conservative) */
    ctx->points[ctx->point_count - 1].live_out = LIVE_REG_A | LIVE_REG_X | LIVE_REG_Y;

    bool changed = true;
    ctx->iterations = 0;

    while (changed && ctx->iterations < 100) {
        changed = false;
        ctx->iterations++;

        /* Backward pass */
        for (size_t i = ctx->point_count; i > 0; i--) {
            liveness_point_t *pt = &ctx->points[i - 1];
            uint16_t old_live_in = pt->live_in;

            /* live_in = use ∪ (live_out - def) */
            pt->live_in = pt->use | (pt->live_out & ~pt->kill);

            /* Propagate to predecessor */
            if (i > 1) {
                ctx->points[i - 2].live_out |= pt->live_in;
            }

            if (pt->live_in != old_live_in) {
                changed = true;
            }
        }
    }

    ctx->converged = !changed;

    /* Compute statistics and detect dead code */
    size_t total_live = 0;
    ctx->max_live_regs = 0;

    for (size_t i = 0; i < ctx->point_count; i++) {
        liveness_point_t *pt = &ctx->points[i];

        /* Count live registers */
        size_t count = 0;
        uint16_t live = pt->live_in;
        while (live) {
            count += live & 1;
            live >>= 1;
        }
        total_live += count;
        if (count > ctx->max_live_regs) ctx->max_live_regs = count;

        /* Check for dead stores (define something not live out) */
        uint16_t dead = pt->gen & ~pt->live_out;
        if (dead & LIVE_REG_A) {
            liveness_add_dead(ctx, pt->addr, LIVE_REG_A, "A is defined but not used");
            ctx->dead_stores++;
        }
        if (dead & LIVE_REG_X) {
            liveness_add_dead(ctx, pt->addr, LIVE_REG_X, "X is defined but not used");
            ctx->dead_stores++;
        }
        if (dead & LIVE_REG_Y) {
            liveness_add_dead(ctx, pt->addr, LIVE_REG_Y, "Y is defined but not used");
            ctx->dead_stores++;
        }
    }

    ctx->avg_live_regs = ctx->point_count > 0 ?
                         (float)total_live / ctx->point_count : 0.0f;
    ctx->total_instrs = ctx->point_count;
}

/*===========================================================================
 * Public API - Integrated with disasm_context_t
 *===========================================================================*/

/* Analyze register liveness for a function */
int analyze_register_liveness(disasm_context_t *ctx, uint32_t func_addr,
                              liveness_result_t *result) {
    if (!ctx || !result) return -1;

    /* Preserve caller-provided instruction buffer ownership across reset. */
    liveness_info_t *insts = result->insts;
    size_t inst_capacity = result->inst_capacity;

    memset(result, 0, sizeof(*result));
    result->func_addr = func_addr;
    result->insts = insts;
    result->inst_capacity = inst_capacity;

    uint32_t offset = func_addr - ctx->base_address;
    if (offset >= ctx->data_size) return -1;

    /* Create analysis context */
    liveness_ctx_t *lctx = liveness_ctx_create();
    if (!lctx) return -1;

    /* Ledger DSM-10.  The walk was a straight line from the entry to the FIRST
     * `RTS`, so a routine with an early return was analysed only up to it and
     * everything past that point -- including the real body of any
     * `BEQ done / ... / done RTS` shape -- contributed nothing to the parameter
     * and return sets.  It is now a reachability walk over the real successors:
     * fall-through unless the opcode ends the block, plus the branch target.
     *
     * The M/X flags are carried WITH each work item rather than tracked
     * linearly, because operand size depends on them and the flags at a given
     * address depend on the path that reached it; a linear `state` was already
     * wrong the moment the walk followed a branch.
     */
    struct { uint32_t off; bool m, x; } work[256];
    int work_n = 0;
    bool visited[1 << 16];
    memset(visited, 0, sizeof(visited));

    size_t max_instrs = 256;
    size_t instr_count = 0;

    work[work_n].off = offset;
    work[work_n].m = ctx->cpu_state.m_flag;
    work[work_n].x = ctx->cpu_state.x_flag;
    work_n++;

    while (work_n > 0 && instr_count < max_instrs) {
        int wi = --work_n;
        uint32_t off = work[wi].off;
        cpu_state_t state = ctx->cpu_state;
        state.m_flag = work[wi].m;
        state.x_flag = work[wi].x;

        while (off < ctx->data_size && instr_count < max_instrs) {
            if (off < (1u << 16)) {
                if (visited[off]) break;
                visited[off] = true;
            }

            uint8_t opcode = ctx->data[off];
            const opcode_info_t *info = lib65816_get_opcode(opcode);
            if (!info) break;

            int len = lib65816_get_operand_size(info->addr_mode, state.m_flag,
                                                state.x_flag, false) + 1;
            /* EXT-04: a truncated instruction ends this path. */
            if (!deasm_has_bytes(off, (size_t)len, ctx->data_size)) break;

            liveness_analyze_instr(lctx, opcode, ctx->base_address + off);
            instr_count++;

            if (info->flags & F_MODE) {
                cpu_state_update(&state, opcode, deasm_mode_operand(ctx->data, off, ctx->data_size));
            }

            /* A conditional branch forks: queue the target, keep walking the
             * fall-through.  This is the edge the old walk never took. */
            if (liveness_is_cond_branch(opcode) && off + 1 < ctx->data_size) {
                int64_t t = (int64_t)off + 2 + (int8_t)ctx->data[off + 1];
                if (t >= 0 && (uint32_t)t < ctx->data_size &&
                    work_n < (int)(sizeof(work) / sizeof(work[0]))) {
                    work[work_n].off = (uint32_t)t;
                    work[work_n].m = state.m_flag;
                    work[work_n].x = state.x_flag;
                    work_n++;
                }
            } else if ((opcode == 0x80 || opcode == 0x82) &&
                       off + 1 < ctx->data_size) {
                /* BRA / BRL: the only successor is the target. */
                int64_t t;
                if (opcode == 0x80) {
                    t = (int64_t)off + 2 + (int8_t)ctx->data[off + 1];
                } else {
                    if (off + 2 >= ctx->data_size) break;
                    int16_t rel = (int16_t)(ctx->data[off + 1] |
                                            ((uint16_t)ctx->data[off + 2] << 8));
                    t = (int64_t)off + 3 + rel;
                }
                if (t >= 0 && (uint32_t)t < ctx->data_size) {
                    off = (uint32_t)t;
                    continue;
                }
                break;
            }

            if (liveness_is_terminator(opcode)) break;   /* RTS/RTL/RTI/JMP */

            off += len;
        }
    }

    /* The points were appended in visit order; the solver's target lookup is a
     * binary search on address, so sort them. */
    for (size_t i = 1; i < lctx->point_count; i++) {
        liveness_point_t key = lctx->points[i];
        size_t j = i;
        while (j > 0 && lctx->points[j - 1].addr > key.addr) {
            lctx->points[j] = lctx->points[j - 1];
            j--;
        }
        lctx->points[j] = key;
    }

    /* Ledger DSM-10: resolve each branch/jump to a point index now that every
     * point exists.  Only the two-byte relative forms and BRL are resolved; an
     * absolute JMP out of the walked range stays -1, which the solver treats as
     * a region exit rather than pretending it falls through. */
    for (size_t i = 0; i < lctx->point_count; i++) {
        liveness_point_t *pt = &lctx->points[i];
        uint32_t off = pt->addr - ctx->base_address;
        if (off + 1 >= ctx->data_size) continue;
        uint32_t tgt = 0;
        uint8_t op = pt->opcode;
        if (op == 0x10 || op == 0x30 || op == 0x50 || op == 0x70 ||
            op == 0x90 || op == 0xB0 || op == 0xD0 || op == 0xF0 || op == 0x80) {
            tgt = (uint32_t)((int64_t)pt->addr + 2 + (int8_t)ctx->data[off + 1]);
        } else if (op == 0x82) {   /* BRL */
            if (off + 2 >= ctx->data_size) continue;
            int16_t rel = (int16_t)(ctx->data[off + 1] |
                                    ((uint16_t)ctx->data[off + 2] << 8));
            tgt = (uint32_t)((int64_t)pt->addr + 3 + rel);
        } else {
            continue;
        }
        pt->target_index = liveness_index_of(lctx, tgt);
    }

    /* The conservative run: what dead-store detection needs.  Assuming the
     * caller uses A/X/Y after a return is what stops a function that returns a
     * value in A from having its final `LDA` called a dead store. */
    liveness_solve(lctx, LIVE_REG_A | LIVE_REG_X | LIVE_REG_Y);
    liveness_compute(lctx);

    /* Copy results */
    result->is_converged = lctx->converged;
    result->iteration_count = lctx->iterations;
    result->dead_store_count = lctx->dead_stores;

    /* Ledger DSM-10.  Both of these used to READ BACK THE SEED.
     *
     * `params_detected` came from `live_in` at entry of a run that assumed
     * A/X/Y live after the return, so the assumption walked backward through
     * every instruction that did not kill it and arrived at the entry: an
     * untouched register was reported as a parameter.  A parameter is a
     * register READ BEFORE IT IS WRITTEN on some path from entry, which is the
     * same fixpoint with an EMPTY exit.
     *
     * `returns_detected` came from `live_out` at the exit, which IS the seed --
     * so every function reported returning A, X and Y.  What is actually
     * returned cannot be known without the callers; what IS knowable is that a
     * register the function never writes cannot be one.  That is reported
     * instead: still an over-approximation, but a true statement rather than a
     * constant.
     */
    if (lctx->point_count > 0) {
        uint16_t writes = 0;
        for (size_t i = 0; i < lctx->point_count; i++) writes |= lctx->points[i].gen;

        liveness_solve(lctx, 0);
        uint16_t entry_live = lctx->points[0].live_in;
        if (entry_live & LIVE_REG_A) result->params_detected |= REG_A;
        if (entry_live & LIVE_REG_X) result->params_detected |= REG_X;
        if (entry_live & LIVE_REG_Y) result->params_detected |= REG_Y;

        if (writes & LIVE_REG_A) result->returns_detected |= REG_A;
        if (writes & LIVE_REG_X) result->returns_detected |= REG_X;
        if (writes & LIVE_REG_Y) result->returns_detected |= REG_Y;

        /* Restore the conservative solution: the per-instruction liveness
         * copied out below, and the dead-store list already computed, are the
         * conservative ones. */
        liveness_solve(lctx, LIVE_REG_A | LIVE_REG_X | LIVE_REG_Y);
    }

    /* Copy per-instruction liveness if space provided */
    if (result->insts && result->inst_capacity > 0) {
        size_t copy_count = lctx->point_count < result->inst_capacity ?
                            lctx->point_count : result->inst_capacity;
        for (size_t i = 0; i < copy_count; i++) {
            result->insts[i].addr = lctx->points[i].addr;
            result->insts[i].live_in = 0;
            result->insts[i].live_out = 0;

            /* Convert to reg_set_t format */
            if (lctx->points[i].live_in & LIVE_REG_A) result->insts[i].live_in |= REG_A;
            if (lctx->points[i].live_in & LIVE_REG_X) result->insts[i].live_in |= REG_X;
            if (lctx->points[i].live_in & LIVE_REG_Y) result->insts[i].live_in |= REG_Y;
            if (lctx->points[i].live_in & LIVE_REG_S) result->insts[i].live_in |= REG_S;
            if (lctx->points[i].live_in & LIVE_REG_D) result->insts[i].live_in |= REG_D;
            if (lctx->points[i].live_in & LIVE_REG_DBR) result->insts[i].live_in |= REG_B;
            if (lctx->points[i].live_in & LIVE_REG_P) result->insts[i].live_in |= REG_P;

            if (lctx->points[i].live_out & LIVE_REG_A) result->insts[i].live_out |= REG_A;
            if (lctx->points[i].live_out & LIVE_REG_X) result->insts[i].live_out |= REG_X;
            if (lctx->points[i].live_out & LIVE_REG_Y) result->insts[i].live_out |= REG_Y;
            if (lctx->points[i].live_out & LIVE_REG_S) result->insts[i].live_out |= REG_S;
            if (lctx->points[i].live_out & LIVE_REG_D) result->insts[i].live_out |= REG_D;
            if (lctx->points[i].live_out & LIVE_REG_DBR) result->insts[i].live_out |= REG_B;
            if (lctx->points[i].live_out & LIVE_REG_P) result->insts[i].live_out |= REG_P;
        }
        result->inst_count = copy_count;
    }

    liveness_ctx_destroy(lctx);
    return 0;
}

/*===========================================================================
 * Output
 *===========================================================================*/

/* Print liveness analysis report */
void print_liveness_analysis(const liveness_result_t *result, FILE *fp) {
    if (!result) return;
    if (!fp) fp = stdout;

    fprintf(fp, "\n; === Register Liveness Analysis ===\n");
    fprintf(fp, "; Function at $%06X\n", result->func_addr);
    fprintf(fp, "; Converged: %s (in %zu iterations)\n",
            result->is_converged ? "yes" : "no", result->iteration_count);
    fprintf(fp, "; Dead stores detected: %zu\n", result->dead_store_count);

    /* Show parameters and returns */
    fprintf(fp, "; Parameters detected: ");
    if (result->params_detected & REG_A) fprintf(fp, "A ");
    if (result->params_detected & REG_X) fprintf(fp, "X ");
    if (result->params_detected & REG_Y) fprintf(fp, "Y ");
    if (result->params_detected == 0) fprintf(fp, "(none)");
    fprintf(fp, "\n");

    fprintf(fp, "; Returns detected: ");
    if (result->returns_detected & REG_A) fprintf(fp, "A ");
    if (result->returns_detected & REG_X) fprintf(fp, "X ");
    if (result->returns_detected & REG_Y) fprintf(fp, "Y ");
    if (result->returns_detected == 0) fprintf(fp, "(none)");
    fprintf(fp, "\n");

    /* Per-instruction detail (if available and reasonable count) */
    if (result->inst_count > 0 && result->inst_count <= 40) {
        fprintf(fp, ";\n; Per-instruction liveness:\n");
        fprintf(fp, ";   Address   Live-In   Live-Out\n");
        fprintf(fp, ";   -------   -------   --------\n");

        for (size_t i = 0; i < result->inst_count; i++) {
            char li[8] = "-------";
            char lo[8] = "-------";

            if (result->insts[i].live_in & REG_A) li[0] = 'A';
            if (result->insts[i].live_in & REG_X) li[1] = 'X';
            if (result->insts[i].live_in & REG_Y) li[2] = 'Y';
            if (result->insts[i].live_in & REG_S) li[3] = 'S';
            if (result->insts[i].live_in & REG_D) li[4] = 'D';
            if (result->insts[i].live_in & REG_B) li[5] = 'B';
            if (result->insts[i].live_in & REG_P) li[6] = 'P';

            if (result->insts[i].live_out & REG_A) lo[0] = 'A';
            if (result->insts[i].live_out & REG_X) lo[1] = 'X';
            if (result->insts[i].live_out & REG_Y) lo[2] = 'Y';
            if (result->insts[i].live_out & REG_S) lo[3] = 'S';
            if (result->insts[i].live_out & REG_D) lo[4] = 'D';
            if (result->insts[i].live_out & REG_B) lo[5] = 'B';
            if (result->insts[i].live_out & REG_P) lo[6] = 'P';

            fprintf(fp, ";   $%06X   %s   %s\n",
                    result->insts[i].addr, li, lo);
        }
    }
}

/*===========================================================================
 * Sprint 5.4: Liveness Pipeline Integration
 *===========================================================================*/

/**
 * Add a liveness result to the context
 */
static liveness_result_t* add_liveness_result(disasm_context_t *ctx, uint32_t func_addr) {
    if (!ctx) return NULL;

    /* Grow array if needed */
    if (ctx->liveness_count >= ctx->liveness_capacity) {
        size_t new_cap = ctx->liveness_capacity ? ctx->liveness_capacity * 2 : 32;
        liveness_result_t *new_results = realloc(ctx->liveness_results,
                                                  new_cap * sizeof(liveness_result_t));
        if (!new_results) return NULL;
        ctx->liveness_results = new_results;
        ctx->liveness_capacity = new_cap;
    }

    liveness_result_t *result = &ctx->liveness_results[ctx->liveness_count++];
    memset(result, 0, sizeof(liveness_result_t));
    result->func_addr = func_addr;

    return result;
}

/**
 * Analyze liveness for all functions in the context
 */
void analyze_all_liveness(disasm_context_t *ctx) {
    if (!ctx || !ctx->data) return;

    /* Iterate over known function entry points */
    for (size_t i = 0; i < ctx->function_count; i++) {
        uint32_t func_addr = ctx->functions[i];

        /* Create result storage */
        liveness_result_t *result = add_liveness_result(ctx, func_addr);
        if (!result) continue;

        /* Allocate space for per-instruction info (up to 256 instrs) */
        result->inst_capacity = 256;
        result->insts = calloc(result->inst_capacity, sizeof(liveness_info_t));
        if (!result->insts) {
            result->inst_capacity = 0;
            continue;
        }

        /* Run liveness analysis */
        analyze_register_liveness(ctx, func_addr, result);
    }
}

/**
 * Get liveness result for a specific function address
 */
liveness_result_t* get_liveness_result(disasm_context_t *ctx, uint32_t func_addr) {
    if (!ctx || !ctx->liveness_results) return NULL;

    for (size_t i = 0; i < ctx->liveness_count; i++) {
        if (ctx->liveness_results[i].func_addr == func_addr) {
            return &ctx->liveness_results[i];
        }
    }
    return NULL;
}

/**
 * Generate a brief comment describing liveness info
 *
 * Format: "; Params: A X, Returns: A, Dead stores: N"
 */
int generate_liveness_comment(const liveness_result_t *result, char *buf, size_t buf_size) {
    if (!result || !buf || buf_size == 0) return 0;

    char *p = buf;
    char *end = buf + buf_size;
    int written;

    /* Skip if no interesting info */
    if (result->params_detected == 0 && result->returns_detected == 0 &&
        result->dead_store_count == 0) {
        return 0;
    }

    written = snprintf(p, end - p, "; Liveness:");
    if (written <= 0 || p + written >= end) return 0;
    p += written;

    /* Parameters */
    if (result->params_detected) {
        written = snprintf(p, end - p, " params(");
        if (written > 0 && p + written < end) p += written;

        bool first = true;
        if (result->params_detected & REG_A) {
            written = snprintf(p, end - p, "A");
            if (written > 0 && p + written < end) p += written;
            first = false;
        }
        if (result->params_detected & REG_X) {
            written = snprintf(p, end - p, first ? "X" : ",X");
            if (written > 0 && p + written < end) p += written;
            first = false;
        }
        if (result->params_detected & REG_Y) {
            written = snprintf(p, end - p, first ? "Y" : ",Y");
            if (written > 0 && p + written < end) p += written;
        }
        written = snprintf(p, end - p, ")");
        if (written > 0 && p + written < end) p += written;
    }

    /* Returns */
    if (result->returns_detected) {
        written = snprintf(p, end - p, " returns(");
        if (written > 0 && p + written < end) p += written;

        bool first = true;
        if (result->returns_detected & REG_A) {
            written = snprintf(p, end - p, "A");
            if (written > 0 && p + written < end) p += written;
            first = false;
        }
        if (result->returns_detected & REG_X) {
            written = snprintf(p, end - p, first ? "X" : ",X");
            if (written > 0 && p + written < end) p += written;
            first = false;
        }
        if (result->returns_detected & REG_Y) {
            written = snprintf(p, end - p, first ? "Y" : ",Y");
            if (written > 0 && p + written < end) p += written;
        }
        written = snprintf(p, end - p, ")");
        if (written > 0 && p + written < end) p += written;
    }

    /* Dead stores */
    if (result->dead_store_count > 0) {
        written = snprintf(p, end - p, " [%zu dead stores]", result->dead_store_count);
        if (written > 0 && p + written < end) p += written;
    }

    return (int)(p - buf);
}

/**
 * Print all liveness results
 */
void print_all_liveness(disasm_context_t *ctx, FILE *fp) {
    if (!ctx || !fp) return;

    if (ctx->liveness_count == 0) {
        fprintf(fp, "; No liveness results\n");
        return;
    }

    fprintf(fp, "\n; === Liveness Analysis Summary ===\n");
    fprintf(fp, "; Functions analyzed: %zu\n", ctx->liveness_count);

    /* Aggregate stats */
    size_t total_dead_stores = 0;
    size_t funcs_with_dead = 0;
    size_t funcs_with_params = 0;
    size_t funcs_with_returns = 0;

    for (size_t i = 0; i < ctx->liveness_count; i++) {
        const liveness_result_t *r = &ctx->liveness_results[i];
        total_dead_stores += r->dead_store_count;
        if (r->dead_store_count > 0) funcs_with_dead++;
        if (r->params_detected) funcs_with_params++;
        if (r->returns_detected) funcs_with_returns++;
    }

    fprintf(fp, "; Functions with register params: %zu\n", funcs_with_params);
    fprintf(fp, "; Functions with register returns: %zu\n", funcs_with_returns);
    fprintf(fp, "; Total dead stores detected: %zu (in %zu functions)\n",
            total_dead_stores, funcs_with_dead);

    /* Per-function detail */
    fprintf(fp, ";\n; Function Details:\n");
    for (size_t i = 0; i < ctx->liveness_count; i++) {
        const liveness_result_t *r = &ctx->liveness_results[i];

        fprintf(fp, ";   $%06X: ", r->func_addr);

        /* Params */
        if (r->params_detected) {
            fprintf(fp, "params(");
            if (r->params_detected & REG_A) fprintf(fp, "A");
            if (r->params_detected & REG_X) fprintf(fp, "X");
            if (r->params_detected & REG_Y) fprintf(fp, "Y");
            fprintf(fp, ") ");
        }

        /* Returns */
        if (r->returns_detected) {
            fprintf(fp, "returns(");
            if (r->returns_detected & REG_A) fprintf(fp, "A");
            if (r->returns_detected & REG_X) fprintf(fp, "X");
            if (r->returns_detected & REG_Y) fprintf(fp, "Y");
            fprintf(fp, ") ");
        }

        /* Dead stores */
        if (r->dead_store_count > 0) {
            fprintf(fp, "[%zu dead]", r->dead_store_count);
        }

        fprintf(fp, "\n");
    }
}
