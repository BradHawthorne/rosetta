/**
 * @file loops.c
 * @brief Consolidated Loop Analysis Module
 *
 * Combines:
 * - V1 Loop Variable Detection (counters, iterators, pointers)
 * - V2 Loop Variable with iteration_count
 * - Iteration 38 Loop Structure (type detection, nesting)
 *
 * This module provides comprehensive loop analysis including:
 * - Loop structure detection (while, for, do-while, infinite)
 * - Loop variable identification (counters, iterators, indices)
 * - Iteration count estimation
 * - Nesting level calculation
 *
 * Part of Sprint 1.2 Phase 2.1 modularization.
 */

#include "disasm_internal.h"
#include "deasm_bytes.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

/* Silence unused warnings for optional helpers */
#if defined(__GNUC__) || defined(__clang__)
#define DEASMIIGS_UNUSED __attribute__((unused))
#else
#define DEASMIIGS_UNUSED
#endif

/*===========================================================================
 * Induction Variable Detection (Phase 4)
 *===========================================================================*/

/**
 * Check if opcode modifies an induction variable
 */
bool loop_is_induction_modifier(uint8_t opcode, induction_var_t *var) {
    if (!var) return false;

    switch (opcode) {
        case 0xE8:  /* INX */
        case 0xCA:  /* DEX */
            *var = INDUCT_X;
            return true;
        case 0xC8:  /* INY */
        case 0x88:  /* DEY */
            *var = INDUCT_Y;
            return true;
        case 0x1A:  /* INC A */
        case 0x3A:  /* DEC A */
            *var = INDUCT_A;
            return true;
        default:
            *var = INDUCT_NONE;
            return false;
    }
}

/**
 * Check if opcode tests an induction variable (compare or branch on register)
 */
bool loop_is_induction_test(uint8_t opcode, induction_var_t *var) {
    if (!var) return false;

    switch (opcode) {
        case 0xE0:  /* CPX immediate */
        case 0xE4:  /* CPX dp */
        case 0xEC:  /* CPX absolute */
            *var = INDUCT_X;
            return true;
        case 0xC0:  /* CPY immediate */
        case 0xC4:  /* CPY dp */
        case 0xCC:  /* CPY absolute */
            *var = INDUCT_Y;
            return true;
        case 0xC9:  /* CMP immediate */
        case 0xC5:  /* CMP dp */
        case 0xCD:  /* CMP absolute */
            *var = INDUCT_A;
            return true;
        default:
            *var = INDUCT_NONE;
            return false;
    }
}

/**
 * Get human-readable name for induction variable type
 */
const char *loop_induction_name(induction_var_t var) {
    switch (var) {
        case INDUCT_X: return "X";
        case INDUCT_Y: return "Y";
        case INDUCT_A: return "A";
        default: return "none";
    }
}

/**
 * Detect counted loop pattern from branch and preceding instructions
 *
 * @param branch_op Branch opcode (e.g., BNE, BEQ)
 * @param prev_op Previous instruction opcode
 * @param imm Immediate operand of previous instruction (if applicable)
 * @param induction Output induction variable info
 * @return true if counted loop pattern detected
 */
bool loop_detect_counted(uint8_t branch_op, uint8_t prev_op, uint8_t imm,
                         loop_induction_t *induction) {
    if (!induction) return false;

    /* Initialize output */
    induction->type = INDUCT_NONE;
    induction->step = 0;
    induction->init_value = 0;
    induction->final_value = 0;

    /* Only BNE/BEQ indicate counted loops */
    if (branch_op != 0xD0 && branch_op != 0xF0) {
        return false;
    }

    /* Check for DEX/DEY/DEC A -> BNE (countdown to zero) */
    induction_var_t var;
    if (loop_is_induction_modifier(prev_op, &var)) {
        induction->type = var;
        /* Decrement: DEX=0xCA, DEY=0x88, DEC A=0x3A */
        if (prev_op == 0xCA || prev_op == 0x88 || prev_op == 0x3A) {
            induction->step = -1;
            induction->final_value = 0;
        } else {
            /* Increment: INX=0xE8, INY=0xC8, INC A=0x1A */
            induction->step = 1;
        }
        return true;
    }

    /* Check for compare + branch patterns */
    if (loop_is_induction_test(prev_op, &var)) {
        induction->type = var;
        induction->final_value = imm;
        /* Assume increment pattern for compare-based loops */
        induction->step = 1;
        return true;
    }

    return false;
}

/*===========================================================================
 * Loop Lookup Functions (Phase 4)
 *===========================================================================*/

/**
 * Find loop by header address
 */
loop_info_t *loop_find_by_head(disasm_context_t *ctx, uint32_t addr) {
    if (!ctx || !ctx->loops) return NULL;

    for (size_t i = 0; i < ctx->loop_count; i++) {
        if (ctx->loops[i].header_addr == addr) {
            return &ctx->loops[i];
        }
    }
    return NULL;
}

/**
 * Find innermost loop containing an address
 */
loop_info_t *loop_find_containing(disasm_context_t *ctx, uint32_t addr) {
    if (!ctx || !ctx->loops) return NULL;

    loop_info_t *best = NULL;
    size_t smallest_range = SIZE_MAX;

    for (size_t i = 0; i < ctx->loop_count; i++) {
        loop_info_t *loop = &ctx->loops[i];

        /* Check if address is within loop bounds */
        if (addr >= loop->header_addr && addr <= loop->tail_addr) {
            size_t range = loop->tail_addr - loop->header_addr;
            if (range < smallest_range) {
                smallest_range = range;
                best = loop;
            }
        }
    }

    return best;
}

/**
 * Mark inner loops and set parent relationships
 *
 * Sets is_inner flag for loops that have no nested loops inside them,
 * and sets parent_head for loops contained within other loops.
 */
void loop_mark_inner(disasm_context_t *ctx) {
    if (!ctx || !ctx->loops || ctx->loop_count == 0) return;

    /* Reset flags */
    for (size_t i = 0; i < ctx->loop_count; i++) {
        ctx->loops[i].is_inner = true;   /* Assume inner until proven otherwise */
        ctx->loops[i].parent_head = 0;
    }

    /* For each pair of loops, check containment */
    for (size_t i = 0; i < ctx->loop_count; i++) {
        loop_info_t *outer = &ctx->loops[i];

        for (size_t j = 0; j < ctx->loop_count; j++) {
            if (i == j) continue;
            loop_info_t *inner = &ctx->loops[j];

            /* Check if inner is contained within outer */
            if (inner->header_addr > outer->header_addr &&
                inner->tail_addr < outer->tail_addr) {
                /* outer contains inner, so outer is not an inner loop */
                outer->is_inner = false;

                /* Set parent for inner loop (choose smallest container) */
                if (inner->parent_head == 0) {
                    inner->parent_head = outer->header_addr;
                } else {
                    /* Check if this outer is more immediate parent */
                    loop_info_t *current_parent = loop_find_by_head(ctx, inner->parent_head);
                    if (current_parent) {
                        uint32_t current_range = current_parent->tail_addr - current_parent->header_addr;
                        uint32_t new_range = outer->tail_addr - outer->header_addr;
                        if (new_range < current_range) {
                            inner->parent_head = outer->header_addr;
                        }
                    }
                }
            }
        }
    }
}

/**
 * Format a label for a loop header
 */
const char *loop_format_label(const loop_info_t *loop, char *buf, size_t buflen) {
    if (!loop || !buf || buflen == 0) return NULL;

    const char *prefix;
    switch (loop->type) {
        case LOOP_FOR:      prefix = "for"; break;
        case LOOP_WHILE:    prefix = "while"; break;
        case LOOP_DO_WHILE: prefix = "do"; break;
        case LOOP_COUNTED:  prefix = "count"; break;
        case LOOP_INFINITE: prefix = "loop"; break;
        default:            prefix = "L"; break;
    }

    if (loop->is_inner) {
        snprintf(buf, buflen, "%s_%06X_inner", prefix, loop->header_addr);
    } else if (loop->nesting_level > 0) {
        snprintf(buf, buflen, "%s_%06X_n%u", prefix, loop->header_addr, loop->nesting_level);
    } else {
        snprintf(buf, buflen, "%s_%06X", prefix, loop->header_addr);
    }

    return buf;
}

/*===========================================================================
 * Helper Functions
 *===========================================================================*/

/**
 * Get human-readable loop type name
 */
const char* loop_type_name(loop_type_t type) {
    switch (type) {
        case LOOP_NONE:     return "none";
        case LOOP_FOR:      return "for";
        case LOOP_WHILE:    return "while";
        case LOOP_DO_WHILE: return "do-while";
        case LOOP_INFINITE: return "infinite";
        case LOOP_COUNTED:  return "counted";
        case LOOP_UNKNOWN:  return "unknown";
        default:            return "?";
    }
}

/**
 * Get human-readable loop variable type name
 */
const char* loop_var_type_name(loop_var_type_t type) {
    switch (type) {
        case LOOP_VAR_NONE:        return "none";
        case LOOP_VAR_COUNTER:     return "counter";
        case LOOP_VAR_ITERATOR:    return "iterator";
        case LOOP_VAR_INDEX:       return "index";
        case LOOP_VAR_POINTER:     return "pointer";
        case LOOP_VAR_FLAG:        return "flag";
        case LOOP_VAR_ACCUMULATOR: return "accumulator";
        default:                   return "?";
    }
}

/**
 * Check if opcode is a conditional branch
 */
static bool is_conditional_branch(uint8_t opcode) {
    switch (opcode) {
        case 0x10: case 0x30:  /* BPL, BMI */
        case 0x50: case 0x70:  /* BVC, BVS */
        case 0x90: case 0xB0:  /* BCC, BCS */
        case 0xD0: case 0xF0:  /* BNE, BEQ */
            return true;
        default:
            return false;
    }
}

/**
 * Check if opcode is any branch (conditional or unconditional)
 */
static bool is_any_branch(uint8_t opcode) {
    return opcode == 0x80 || opcode == 0x82 ||  /* BRA, BRL */
           is_conditional_branch(opcode);
}

/**
 * Calculate branch target address
 */
static DEASMIIGS_UNUSED uint32_t calc_branch_target(const uint8_t *code, size_t offset, uint32_t base) {
    uint8_t opcode = code[offset];

    if (opcode == 0x82) {  /* BRL - 16-bit relative */
        int16_t rel = (int16_t)(code[offset + 1] | (code[offset + 2] << 8));
        return base + (uint32_t)offset + 3 + rel;
    } else {
        /* 8-bit relative branch */
        int8_t rel = (int8_t)code[offset + 1];
        return base + (uint32_t)offset + 2 + rel;
    }
}

/*===========================================================================
 * Loop Variable Detection (from V1)
 *===========================================================================*/

/**
 * Detect counter loop pattern: LDX #n ... DEX -> BNE
 */
static bool detect_counter_var(disasm_context_t *ctx, const loop_info_t *loop,
                               loop_var_t *var) {
    if (!ctx || !loop || !var) return false;

    uint32_t header_off = loop->header_addr - ctx->base_address;
    uint32_t tail_off = loop->tail_addr - ctx->base_address;
    if (tail_off >= ctx->data_size || header_off >= ctx->data_size) return false;

    /* Look for DEX/DEY/DEC before the back-edge branch */
    for (uint32_t off = tail_off; off > header_off && off >= 1; off--) {
        uint8_t op = ctx->data[off];

        if (op == 0xCA) {  /* DEX */
            var->type = LOOP_VAR_COUNTER;
            var->reg = 'X';
            var->modify_addr = ctx->base_address + off;
            var->step = -1;
            var->test_addr = loop->tail_addr;
            var->is_register = true;

            /* Look backwards for initialization (LDX #imm) */
            for (uint32_t init = off - 1; init > header_off && init >= 1; init--) {
                if (init + 1 < ctx->data_size && ctx->data[init] == 0xA2) {
                    var->init_addr = ctx->base_address + init;
                    var->init_value = ctx->data[init + 1];
                    var->end_value = 0;
                    snprintf(var->name, sizeof(var->name), "count_x");
                    return true;
                }
            }
            snprintf(var->name, sizeof(var->name), "counter_x");
            return true;
        }

        if (op == 0x88) {  /* DEY */
            var->type = LOOP_VAR_COUNTER;
            var->reg = 'Y';
            var->modify_addr = ctx->base_address + off;
            var->step = -1;
            var->test_addr = loop->tail_addr;
            var->is_register = true;

            for (uint32_t init = off - 1; init > header_off && init >= 1; init--) {
                if (init + 1 < ctx->data_size && ctx->data[init] == 0xA0) {
                    var->init_addr = ctx->base_address + init;
                    var->init_value = ctx->data[init + 1];
                    var->end_value = 0;
                    snprintf(var->name, sizeof(var->name), "count_y");
                    return true;
                }
            }
            snprintf(var->name, sizeof(var->name), "counter_y");
            return true;
        }

        if (op == 0x3A) {  /* DEC A */
            var->type = LOOP_VAR_COUNTER;
            var->reg = 'A';
            var->modify_addr = ctx->base_address + off;
            var->step = -1;
            var->test_addr = loop->tail_addr;
            var->is_register = true;
            snprintf(var->name, sizeof(var->name), "counter_a");
            return true;
        }

        /* Stop at branch instructions */
        if (is_any_branch(op)) break;
    }

    return false;
}

/**
 * Detect iterator pattern: LDX #0 ... INX -> CPX #n -> BNE
 */
static bool detect_iterator_var(disasm_context_t *ctx, const loop_info_t *loop,
                                loop_var_t *var) {
    if (!ctx || !loop || !var) return false;

    uint32_t header_off = loop->header_addr - ctx->base_address;
    uint32_t tail_off = loop->tail_addr - ctx->base_address;
    if (tail_off >= ctx->data_size || header_off >= ctx->data_size) return false;

    /* Look for INX/INY followed by CPX/CPY before branch */
    for (uint32_t off = tail_off; off > header_off && off >= 2; off--) {
        uint8_t op = ctx->data[off];

        if (op == 0xE8) {  /* INX */
            var->type = LOOP_VAR_ITERATOR;
            var->reg = 'X';
            var->modify_addr = ctx->base_address + off;
            var->step = 1;
            var->test_addr = loop->tail_addr;
            var->is_register = true;

            /* Look for CPX immediate after INX */
            if (off + 2 < ctx->data_size && ctx->data[off + 1] == 0xE0) {
                var->end_value = ctx->data[off + 2];
            }

            /* Look for initialization (LDX #0) */
            for (uint32_t init = header_off; init < off && init < ctx->data_size - 1; init++) {
                if (init + 1 < ctx->data_size && ctx->data[init] == 0xA2 && ctx->data[init + 1] == 0x00) {
                    var->init_addr = ctx->base_address + init;
                    var->init_value = 0;
                    snprintf(var->name, sizeof(var->name), "i");
                    return true;
                }
            }
            snprintf(var->name, sizeof(var->name), "iter_x");
            return true;
        }

        if (op == 0xC8) {  /* INY */
            var->type = LOOP_VAR_ITERATOR;
            var->reg = 'Y';
            var->modify_addr = ctx->base_address + off;
            var->step = 1;
            var->test_addr = loop->tail_addr;
            var->is_register = true;

            if (off + 2 < ctx->data_size && ctx->data[off + 1] == 0xC0) {
                var->end_value = ctx->data[off + 2];
            }

            for (uint32_t init = header_off; init < off && init < ctx->data_size - 1; init++) {
                if (init + 1 < ctx->data_size && ctx->data[init] == 0xA0 && ctx->data[init + 1] == 0x00) {
                    var->init_addr = ctx->base_address + init;
                    var->init_value = 0;
                    snprintf(var->name, sizeof(var->name), "j");
                    return true;
                }
            }
            snprintf(var->name, sizeof(var->name), "iter_y");
            return true;
        }
    }

    return false;
}

/**
 * Detect pointer loop pattern: LDA (ptr),Y ... INY
 */
static bool detect_pointer_var(disasm_context_t *ctx, const loop_info_t *loop,
                               loop_var_t *var) {
    if (!ctx || !loop || !var) return false;

    uint32_t header_off = loop->header_addr - ctx->base_address;
    uint32_t tail_off = loop->tail_addr - ctx->base_address;
    if (tail_off >= ctx->data_size || header_off >= ctx->data_size) return false;

    /* Look for indirect addressing with Y increment */
    for (uint32_t off = header_off; off < tail_off && off < ctx->data_size; off++) {
        uint8_t op = ctx->data[off];

        /* LDA (dp),Y or LDA [dp],Y - indirect indexed */
        if (op == 0xB1 || op == 0xB7) {
            /* Check for INY later in loop */
            for (uint32_t check = off + 1; check < tail_off && check < ctx->data_size; check++) {
                if (ctx->data[check] == 0xC8 && off + 1 < ctx->data_size) {  /* INY */
                    var->type = LOOP_VAR_POINTER;
                    var->reg = 'Y';
                    var->modify_addr = ctx->base_address + check;
                    var->step = 1;
                    var->mem_addr = ctx->data[off + 1];
                    var->is_register = true;
                    snprintf(var->name, sizeof(var->name), "ptr_idx");
                    return true;
                }
            }
        }
    }

    return false;
}

/**
 * Detect all loop variables for a given loop
 */
int detect_loop_variables(disasm_context_t *ctx, const loop_info_t *loop,
                          loop_var_t *vars, int max_vars) {
    if (!ctx || !loop || !vars || max_vars <= 0) return 0;

    int var_count = 0;

    /* Try each detection pattern */
    if (var_count < max_vars) {
        memset(&vars[var_count], 0, sizeof(loop_var_t));
        if (detect_counter_var(ctx, loop, &vars[var_count])) {
            var_count++;
        }
    }

    if (var_count < max_vars) {
        memset(&vars[var_count], 0, sizeof(loop_var_t));
        if (detect_iterator_var(ctx, loop, &vars[var_count])) {
            var_count++;
        }
    }

    if (var_count < max_vars) {
        memset(&vars[var_count], 0, sizeof(loop_var_t));
        if (detect_pointer_var(ctx, loop, &vars[var_count])) {
            var_count++;
        }
    }

    return var_count;
}

/*===========================================================================
 * Loop Structure Detection (from Iteration 38)
 *===========================================================================*/

/**
 * Detect counted loop pattern (DEX/DEY; BNE or DEC; BNE)
 */
static bool detect_counted_pattern(const uint8_t *code, size_t offset, size_t len,
                                   loop_info_t *info) {
    if (offset < 2 || offset >= len) return false;

    uint8_t branch = code[offset];
    if (branch != 0xD0) return false;  /* BNE only */

    uint8_t prev = code[offset - 1];

    /* DEX; BNE or DEY; BNE or DEC A; BNE pattern */
    if (prev == 0xCA) {  /* DEX */
        info->type = LOOP_COUNTED;
        info->has_counter = true;
        info->counter.type = LOOP_VAR_COUNTER;
        info->counter.reg = 'X';
        info->counter.step = -1;
        info->counter.is_register = true;
        return true;
    }
    if (prev == 0x88) {  /* DEY */
        info->type = LOOP_COUNTED;
        info->has_counter = true;
        info->counter.type = LOOP_VAR_COUNTER;
        info->counter.reg = 'Y';
        info->counter.step = -1;
        info->counter.is_register = true;
        return true;
    }
    if (prev == 0x3A) {  /* DEC A */
        info->type = LOOP_COUNTED;
        info->has_counter = true;
        info->counter.type = LOOP_VAR_COUNTER;
        info->counter.reg = 'A';
        info->counter.step = -1;
        info->counter.is_register = true;
        return true;
    }

    return false;
}

/**
 * Analyze and refine loop structure
 */
/* Ledger DSM-09.  Does any CONDITIONAL branch inside [header, tail) target an
 * address outside the loop?  That is what separates a `while` -- whose guard
 * can skip the body -- from a genuinely infinite one.  Walking raw bytes is
 * enough here: a conditional branch on this CPU is always the two-byte
 * relative form, so the operand is at +1 and the target is PC-relative to +2. */
static bool loop_has_conditional_exit(const disasm_context_t *ctx,
                                      const loop_info_t *loop) {
    if (!ctx || !ctx->data || !loop) return false;
    if (loop->tail_addr <= loop->header_addr) return false;

    uint32_t start = loop->header_addr - ctx->base_address;
    uint32_t end   = loop->tail_addr   - ctx->base_address;
    if (start >= ctx->data_size || end >= ctx->data_size) return false;

    for (uint32_t off = start; off + 1 < end; off++) {
        if (!is_conditional_branch(ctx->data[off])) continue;
        int8_t rel = (int8_t)ctx->data[off + 1];
        uint32_t target = (uint32_t)((int64_t)ctx->base_address + off + 2 + rel);
        if (target < loop->header_addr || target > loop->tail_addr) return true;
    }
    return false;
}

static void refine_loop_structure(disasm_context_t *ctx, loop_info_t *loop) {
    if (!ctx || !loop) return;

    uint32_t start_off = loop->header_addr - ctx->base_address;
    uint32_t end_off = loop->tail_addr - ctx->base_address;

    if (start_off >= ctx->data_size || end_off >= ctx->data_size) return;

    /* Check for counted loop pattern at end */
    if (detect_counted_pattern(ctx->data, end_off, ctx->data_size, loop)) {
        /* Look for initialization before loop */
        if (start_off >= 2) {
            uint8_t op = ctx->data[start_off - 2];
            if ((op == 0xA2 && loop->counter.reg == 'X') ||  /* LDX # */
                (op == 0xA0 && loop->counter.reg == 'Y')) {  /* LDY # */
                loop->counter.init_value = ctx->data[start_off - 1];
                loop->counter.init_addr = ctx->base_address + start_off - 2;
                loop->iteration_count = loop->counter.init_value;
            }
        }
        return;
    }

    /* Determine loop type based on structure */
    uint8_t branch_op = loop->branch_opcode;

    if (branch_op == 0x80 || branch_op == 0x82) {  /* BRA, BRL */
        /* Ledger DSM-09.  An unconditional back-edge is INFINITE only if
         * nothing inside the loop can leave it.  The `while` shape in
         * 65816 is exactly this: a guard at (or near) the header branches
         * FORWARD past the loop, and the tail branches back
         * unconditionally.  Classifying that as infinite is the same
         * error in the other direction, so look for the exit. */
        loop->type = loop_has_conditional_exit(ctx, loop)
                     ? LOOP_WHILE : LOOP_INFINITE;
    } else if (is_conditional_branch(branch_op)) {
        /* A conditional branch AT THE TAIL tests after the body ran. */
        loop->type = LOOP_DO_WHILE;
    } else if (loop->test_addr == loop->header_addr) {
        loop->type = LOOP_WHILE;
    } else {
        loop->type = LOOP_DO_WHILE;
    }
}

/**
 * Analyze loop structure (detect type, bounds, etc.)
 */
void analyze_loop_structure(disasm_context_t *ctx) {
    if (!ctx || !ctx->loops || ctx->loop_count == 0) return;

    /* Refine each loop's structure */
    for (size_t i = 0; i < ctx->loop_count; i++) {
        loop_info_t *loop = &ctx->loops[i];

        /* Set body bounds */
        loop->body_start = loop->header_addr;
        loop->body_end = loop->tail_addr;

        /* Ledger DSM-09.  `branch_opcode` was NEVER ASSIGNED -- `cfg.c`
         * memsets the slot and nothing fills this field -- so every test
         * below read 0.  `is_conditional_branch(0)` is false, so
         * `test_addr` became `header_addr` for every loop, and
         * `refine_loop_structure` then OVERWROTE cfg.c's correct
         * `LOOP_INFINITE` with `LOOP_WHILE`.  Measured: a bare
         * `NOP / BRA *-1` was reported as a while loop.
         *
         * Read the actual byte at the tail. */
        uint32_t tail_off = loop->tail_addr - ctx->base_address;
        if (tail_off < ctx->data_size) {
            loop->branch_opcode = ctx->data[tail_off];
        }

        if (is_conditional_branch(loop->branch_opcode)) {
            loop->test_addr = loop->tail_addr;
        } else {
            loop->test_addr = loop->header_addr;
        }

        /* Refine the structure */
        refine_loop_structure(ctx, loop);
    }
}

/*===========================================================================
 * Loop Nesting Calculation
 *===========================================================================*/

/**
 * Calculate nesting levels for all loops
 */
void calculate_loop_nesting(disasm_context_t *ctx) {
    if (!ctx || !ctx->loops || ctx->loop_count == 0) return;

    /* Reset nesting levels */
    for (size_t i = 0; i < ctx->loop_count; i++) {
        ctx->loops[i].nesting_level = 0;
    }

    /* Calculate nesting: inner loops have higher nesting levels */
    for (size_t i = 0; i < ctx->loop_count; i++) {
        loop_info_t *outer = &ctx->loops[i];

        for (size_t j = 0; j < ctx->loop_count; j++) {
            if (i == j) continue;
            loop_info_t *inner = &ctx->loops[j];

            /* Inner loop is contained within outer loop */
            if (inner->header_addr > outer->header_addr &&
                inner->tail_addr < outer->tail_addr) {
                inner->nesting_level++;
            }
        }
    }
}

/*===========================================================================
 * Loop Variable Analysis
 *===========================================================================*/

/**
 * Analyze variables for all detected loops
 */
void analyze_loop_variables(disasm_context_t *ctx) {
    if (!ctx || !ctx->loops || ctx->loop_count == 0) return;

    /* Analyze each loop's variables */
    for (size_t i = 0; i < ctx->loop_count; i++) {
        loop_info_t *loop = &ctx->loops[i];
        loop_var_t vars[4];

        int count = detect_loop_variables(ctx, loop, vars, 4);

        /* If we found a counter, store it in the loop info */
        if (count > 0 && !loop->has_counter) {
            loop->has_counter = true;
            memcpy(&loop->counter, &vars[0], sizeof(loop_var_t));

            /* Estimate iteration count */
            if (loop->counter.type == LOOP_VAR_COUNTER &&
                loop->counter.init_value > 0) {
                loop->iteration_count = (size_t)loop->counter.init_value;
            } else if (loop->counter.type == LOOP_VAR_ITERATOR &&
                       loop->counter.end_value > loop->counter.init_value) {
                loop->iteration_count = (size_t)(loop->counter.end_value -
                                                  loop->counter.init_value);
            }
        }
    }
}

/*===========================================================================
 * Main Entry Point
 *===========================================================================*/

/**
 * Perform comprehensive loop analysis
 *
 * This is the main entry point that performs all loop analysis:
 * 1. Structure detection (type classification)
 * 2. Variable detection (counters, iterators)
 * 3. Nesting level calculation
 */
void analyze_loops(disasm_context_t *ctx) {
    if (!ctx) return;

    /* detect_loops() is called from cfg.c, so loops should already exist */
    if (!ctx->loops || ctx->loop_count == 0) return;

    /* Phase 1: Analyze loop structure */
    analyze_loop_structure(ctx);

    /* Phase 2: Calculate nesting levels */
    calculate_loop_nesting(ctx);

    /* Phase 3: Analyze loop variables */
    analyze_loop_variables(ctx);
}

/*===========================================================================
 * Output/Reporting
 *===========================================================================*/

/**
 * Print loop analysis report
 */
void print_loop_analysis(disasm_context_t *ctx, FILE *fp) {
    if (!ctx || !fp) return;

    /* Count loop types */
    size_t for_count = 0, while_count = 0, do_while_count = 0;
    size_t infinite_count = 0, counted_count = 0, unknown_count = 0;
    size_t max_nesting = 0;

    for (size_t i = 0; i < ctx->loop_count; i++) {
        switch (ctx->loops[i].type) {
            case LOOP_FOR:      for_count++; break;
            case LOOP_WHILE:    while_count++; break;
            case LOOP_DO_WHILE: do_while_count++; break;
            case LOOP_INFINITE: infinite_count++; break;
            case LOOP_COUNTED:  counted_count++; break;
            default:            unknown_count++; break;
        }
        if (ctx->loops[i].nesting_level > max_nesting) {
            max_nesting = ctx->loops[i].nesting_level;
        }
    }

    fprintf(fp, "\n; Loop Analysis Report\n");
    fprintf(fp, "; ====================\n");
    fprintf(fp, "; Total loops: %zu\n", ctx->loop_count);
    fprintf(fp, ";   for:       %zu\n", for_count);
    fprintf(fp, ";   while:     %zu\n", while_count);
    fprintf(fp, ";   do-while:  %zu\n", do_while_count);
    fprintf(fp, ";   infinite:  %zu\n", infinite_count);
    fprintf(fp, ";   counted:   %zu\n", counted_count);
    if (unknown_count > 0) {
        fprintf(fp, ";   unknown:   %zu\n", unknown_count);
    }
    fprintf(fp, "; Max nesting: %zu\n", max_nesting);
    fprintf(fp, ";\n");

    if (ctx->loop_count > 0) {
        fprintf(fp, "; Detected Loops:\n");
        fprintf(fp, ";   Header    Tail      Type      Nest  Counter\n");
        fprintf(fp, ";   ------    ----      ----      ----  -------\n");

        for (size_t i = 0; i < ctx->loop_count && i < 30; i++) {
            const loop_info_t *loop = &ctx->loops[i];
            char counter[32] = "-";

            if (loop->has_counter) {
                snprintf(counter, sizeof(counter), "%c: %d step %d",
                         loop->counter.reg,
                         (int)loop->counter.init_value,
                         (int)loop->counter.step);
            }

            fprintf(fp, ";   $%06X   $%06X   %-9s %4u  %s\n",
                    loop->header_addr, loop->tail_addr,
                    loop_type_name(loop->type),
                    loop->nesting_level, counter);

            if (loop->iteration_count > 0) {
                fprintf(fp, ";                       ~%zu iterations\n",
                        loop->iteration_count);
            }
        }

        if (ctx->loop_count > 30) {
            fprintf(fp, ";   ... and %zu more loops\n", ctx->loop_count - 30);
        }
    }
}
