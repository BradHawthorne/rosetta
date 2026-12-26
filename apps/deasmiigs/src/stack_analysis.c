/*
 * stack_analysis.c - Stack Balance and Frame Tracking for deasmiigs
 *
 * Analyzes stack usage in functions including:
 * - Per-opcode stack effect tracking with M/X flag handling
 * - Stack operation classification (push, pull, alloc, dealloc, call, return)
 * - Stack frame detection (PHD/TCD patterns)
 * - Local variable allocation pattern recognition
 * - Imbalance and underflow/overflow detection
 * - Maximum stack depth calculation
 *
 * Enhanced from Iteration 37 with integrated context support.
 *
 * Part of Project Rosetta v2.0.0
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>

#include "deasmiigs.h"
#include "disasm_internal.h"
#include "deasm_bytes.h"
#include <lib65816.h>

/*===========================================================================
 * Stack Operation Types (from Iteration 37)
 *===========================================================================*/

typedef enum {
    STACK_OP_NONE       = 0,     /* No stack effect */
    STACK_OP_PUSH       = 1,     /* PHA, PHX, PHY, PHB, PHK, PHD, PHP */
    STACK_OP_PULL       = 2,     /* PLA, PLX, PLY, PLB, PLD, PLP */
    STACK_OP_ALLOC      = 3,     /* TSC; SEC; SBC #n; TCS - allocate locals */
    STACK_OP_DEALLOC    = 4,     /* TSC; CLC; ADC #n; TCS - deallocate locals */
    STACK_OP_CALL       = 5,     /* JSR/JSL - pushes return address */
    STACK_OP_RETURN     = 6,     /* RTS/RTL - pops return address */
    STACK_OP_INTERRUPT  = 7,     /* BRK/COP push, RTI pops */
    STACK_OP_FRAME      = 8,     /* PHD; TCD - create stack frame */
} stack_op_type_t;

/*===========================================================================
 * Stack Effect Table
 *===========================================================================*/

typedef struct {
    uint8_t  opcode;
    int8_t   effect_8bit;       /* Effect when M/X=1 (8-bit) */
    int8_t   effect_16bit;      /* Effect when M/X=0 (16-bit) */
    stack_op_type_t op_type;    /* Operation type */
    const char *mnemonic;
} stack_effect_entry_t;

static const stack_effect_entry_t stack_effect_table[] = {
    /* Push instructions */
    {0x48, -1, -2, STACK_OP_PUSH, "PHA"},     /* Uses M flag */
    {0xDA, -1, -2, STACK_OP_PUSH, "PHX"},     /* Uses X flag */
    {0x5A, -1, -2, STACK_OP_PUSH, "PHY"},     /* Uses X flag */
    {0x08, -1, -1, STACK_OP_PUSH, "PHP"},     /* Always 1 byte */
    {0x0B, -2, -2, STACK_OP_FRAME, "PHD"},    /* Always 2 bytes, frame setup */
    {0x8B, -1, -1, STACK_OP_PUSH, "PHB"},     /* Always 1 byte */
    {0x4B, -1, -1, STACK_OP_PUSH, "PHK"},     /* Always 1 byte */
    {0xF4, -2, -2, STACK_OP_PUSH, "PEA"},     /* Always 2 bytes */
    {0xD4, -2, -2, STACK_OP_PUSH, "PEI"},     /* Always 2 bytes */
    {0x62, -2, -2, STACK_OP_PUSH, "PER"},     /* Always 2 bytes */

    /* Pull instructions */
    {0x68,  1,  2, STACK_OP_PULL, "PLA"},     /* Uses M flag */
    {0xFA,  1,  2, STACK_OP_PULL, "PLX"},     /* Uses X flag */
    {0x7A,  1,  2, STACK_OP_PULL, "PLY"},     /* Uses X flag */
    {0x28,  1,  1, STACK_OP_PULL, "PLP"},     /* Always 1 byte */
    {0x2B,  2,  2, STACK_OP_PULL, "PLD"},     /* Always 2 bytes */
    {0xAB,  1,  1, STACK_OP_PULL, "PLB"},     /* Always 1 byte */

    /* Call/Return instructions */
    {0x20, -2, -2, STACK_OP_CALL, "JSR"},     /* Push 2-byte return addr */
    {0x22, -3, -3, STACK_OP_CALL, "JSL"},     /* Push 3-byte return addr */
    {0xFC, -2, -2, STACK_OP_CALL, "JSR(,X)"}, /* Push 2-byte return addr */
    {0x60,  2,  2, STACK_OP_RETURN, "RTS"},   /* Pop 2-byte return addr */
    {0x6B,  3,  3, STACK_OP_RETURN, "RTL"},   /* Pop 3-byte return addr */
    {0x40,  3,  3, STACK_OP_INTERRUPT, "RTI"},/* Pop SR + PC (native mode) */

    /* Interrupt instructions */
    {0x00, -4, -4, STACK_OP_INTERRUPT, "BRK"},/* Push PC + SR + Bank */
    {0x02, -4, -4, STACK_OP_INTERRUPT, "COP"},/* Push PC + SR + Bank */

    {0, 0, 0, STACK_OP_NONE, NULL}            /* Sentinel */
};

/*===========================================================================
 * Stack Effect Lookup
 *===========================================================================*/

/* Get stack effect and operation type for an opcode */
static int get_stack_effect_ex(uint8_t opcode, bool m_flag, bool x_flag,
                                stack_op_type_t *op_type) {
    for (const stack_effect_entry_t *e = stack_effect_table; e->mnemonic; e++) {
        if (e->opcode == opcode) {
            if (op_type) *op_type = e->op_type;

            /* Choose 8-bit or 16-bit effect based on flags */
            if (opcode == 0x48 || opcode == 0x68) {
                /* PHA/PLA use M flag */
                return m_flag ? e->effect_8bit : e->effect_16bit;
            } else if (opcode == 0xDA || opcode == 0xFA ||
                       opcode == 0x5A || opcode == 0x7A) {
                /* PHX/PLX/PHY/PLY use X flag */
                return x_flag ? e->effect_8bit : e->effect_16bit;
            }
            return e->effect_8bit;  /* Most instructions have fixed size */
        }
    }
    if (op_type) *op_type = STACK_OP_NONE;
    return 0;
}

/*===========================================================================
 * Stack Balance Analysis (Enhanced)
 *===========================================================================*/

/* Analyze stack balance for a function */
int analyze_stack_balance(disasm_context_t *ctx, uint32_t func_addr,
                          stack_analysis_t *analysis) {
    if (!ctx || !analysis) return -1;

    memset(analysis, 0, sizeof(*analysis));
    analysis->func_addr = func_addr;
    analysis->is_balanced = true;

    uint32_t offset = func_addr - ctx->base_address;
    if (offset >= ctx->data_size) return -1;

    cpu_state_t state = ctx->cpu_state;
    int16_t balance = 0;
    int16_t min_balance = 0;
    int16_t max_depth = 0;

    /* Enhanced tracking */
    size_t push_count = 0;
    size_t pull_count = 0;
    /* Linear scan through function */
    while (offset < ctx->data_size && analysis->state_count < 256) {
        uint32_t addr = ctx->base_address + offset;
        uint8_t opcode = ctx->data[offset];

        /* Get instruction length */
        const opcode_info_t *info = lib65816_get_opcode(opcode);
        if (!info) break;

        int len = lib65816_get_operand_size(info->addr_mode, state.m_flag, state.x_flag, false) + 1;
        if (!deasm_has_bytes(offset, (size_t)len, ctx->data_size)) break; /* EXT-04 */

        /* Calculate stack effect with operation type */
        stack_op_type_t op_type;
        int effect = get_stack_effect_ex(opcode, state.m_flag, state.x_flag, &op_type);

        /* Ledger DSM-20.  `stack_effect_table` is a correct model of what each
         * instruction does to SP.  This function is asking a DIFFERENT question --
         * "does this function leave the stack as it found it?" -- and summing the
         * hardware effects answers it wrongly at both ends of a call:
         *
         *   JSR pushes the return address, but the CALLEE pops it.  Net effect on
         *   the caller's own balance is zero; charging -2 made every function that
         *   calls anything look like it leaks.  `JSR JSR RTS` measured
         *   "final balance -2, UNBALANCED".
         *
         *   The terminating RTS pops the return address THIS function's caller
         *   pushed, which was never in this function's balance.  Charging +2 made
         *   every correctly-balanced function look like it over-pops: `PHA PLA RTS`
         *   measured "final balance 2, UNBALANCED".
         *
         * Both were invisible until DSM-08 made the report reachable at all, which
         * is the argument for fixing a dead branch rather than deleting it: the
         * branch was dead, the code behind it was wrong, and only one of those is
         * discoverable while it stays dead.  BRK/COP are excluded for the JSR
         * reason -- the handler's RTI pops what they pushed.
         *
         * The interrupt-return case is deliberately NOT excluded from `is_return`
         * below; an RTI still ends the function, it just does not contribute. */
        bool effect_is_caller_owned =
            (op_type == STACK_OP_CALL || op_type == STACK_OP_RETURN ||
             op_type == STACK_OP_INTERRUPT);
        if (!effect_is_caller_owned) {
            balance += (int16_t)effect;
        }

        /* Track push/pull counts */
        if (op_type == STACK_OP_PUSH || op_type == STACK_OP_FRAME) {
            push_count++;
        } else if (op_type == STACK_OP_PULL) {
            pull_count++;
        }

        /* Track extremes */
        if (balance < min_balance) min_balance = balance;
        if (-balance > max_depth) max_depth = -balance;

        /* Record state with enhanced info */
        stack_state_t *ss = &analysis->states[analysis->state_count++];
        ss->addr = addr;
        ss->balance = balance;
        ss->min_balance = min_balance;
        ss->max_balance = max_depth;
        ss->is_call = (op_type == STACK_OP_CALL);
        ss->is_return = (op_type == STACK_OP_RETURN || op_type == STACK_OP_INTERRUPT);
        ss->balanced = (balance == 0);

        /* Check for return instructions */
        if (ss->is_return) {
            /* Balance should be 0 at return (after popping return address) */
            if (balance != 0) {
                analysis->is_balanced = false;
                analysis->has_imbalance = true;
                if (analysis->imbalance_addr == 0) {
                    analysis->imbalance_addr = addr;
                }
            }
            analysis->final_balance = balance;
            break;
        }

        /* Check for unconditional jumps that exit function */
        if (opcode == 0x4C || opcode == 0x5C || opcode == 0x6C ||
            opcode == 0x7C || opcode == 0xDC) {
            /* JMP variants - could be tail call or internal jump */
            analysis->final_balance = balance;
            break;
        }

        /* Update CPU state for mode changes */
        if (info->flags & F_MODE) {
            cpu_state_update(&state, opcode, deasm_mode_operand(ctx->data, offset, ctx->data_size));
        }

        offset += len;
    }

    /* Store enhanced results */
    analysis->max_depth = max_depth;

    /* Check for underflow (negative min_balance beyond return address) */
    if (min_balance < -3) {  /* More than JSL return addr */
        analysis->has_imbalance = true;
    }

    /* Verify push/pull balance */
    if (push_count != pull_count && analysis->is_balanced) {
        /* Might still be balanced if calls/returns account for difference */
        /* Keep is_balanced as-is since return balance was checked */
    }

    /* Ledger DSM-08.  This used to be `return analysis->is_balanced ? 0 : -1;`,
     * which conflated "the analysis failed" with "the analysis succeeded and the
     * answer is no".  Every caller tests the return value, so an UNBALANCED
     * function was indistinguishable from a function that could not be analysed:
     *
     *   - disasm.c only cached and reported inside `if (... == 0)`, so the cache
     *     held balanced functions ONLY, its `!is_balanced` print was unreachable,
     *     and so were output.c's `[IMBALANCED]` marker and ai_assist.c's "no";
     *   - tail_calls.c's analyze_function_calls reported overall failure for a
     *     perfectly successful analysis whose answer happened to be "unbalanced".
     *
     * The result of the analysis is `analysis->is_balanced`, and it always was.
     * The return value now means only what a return value should mean here: the
     * two failure paths above (null argument, offset outside the image) return
     * -1, and a completed analysis returns 0 whatever it concluded. */
    return 0;
}

/*===========================================================================
 * Stack Analysis Output (Enhanced)
 *===========================================================================*/

/* Print stack balance report */
void print_stack_analysis(const stack_analysis_t *analysis, FILE *fp) {
    if (!analysis) return;
    if (!fp) fp = stdout;

    fprintf(fp, "\n; === Stack Balance Analysis ===\n");
    fprintf(fp, "; Function at $%06X\n", analysis->func_addr);
    fprintf(fp, "; Max stack depth: %d bytes\n", analysis->max_depth);
    fprintf(fp, "; Final balance: %d\n", analysis->final_balance);
    fprintf(fp, "; Status: %s\n",
            analysis->is_balanced ? "BALANCED" : "UNBALANCED");

    if (!analysis->is_balanced && analysis->imbalance_addr) {
        fprintf(fp, "; WARNING: Stack imbalance detected at $%06X\n",
                analysis->imbalance_addr);
    }

    /* Count operation types */
    size_t push_count = 0, pull_count = 0, call_count = 0, ret_count = 0;
    for (size_t i = 0; i < analysis->state_count; i++) {
        const stack_state_t *ss = &analysis->states[i];
        if (ss->is_call) call_count++;
        else if (ss->is_return) ret_count++;
        else if (ss->balance < (i > 0 ? analysis->states[i-1].balance : 0)) push_count++;
        else if (ss->balance > (i > 0 ? analysis->states[i-1].balance : 0)) pull_count++;
    }

    fprintf(fp, "; Operations: %zu pushes, %zu pulls, %zu calls, %zu returns\n",
            push_count, pull_count, call_count, ret_count);
    fprintf(fp, ";\n");

    /* Show per-instruction balance if not too many */
    if (analysis->state_count > 0 && analysis->state_count <= 50) {
        fprintf(fp, "; Address   Balance  Op\n");
        fprintf(fp, "; -------   -------  --\n");

        for (size_t i = 0; i < analysis->state_count; i++) {
            const stack_state_t *ss = &analysis->states[i];

            char marker = ' ';
            if (ss->is_call) marker = 'C';
            else if (ss->is_return) marker = 'R';
            else if (!ss->balanced && ss->is_return) marker = '!';

            fprintf(fp, "; $%06X   %+4d     %c\n", ss->addr, ss->balance, marker);
        }
    } else if (analysis->state_count > 50) {
        fprintf(fp, "; (%zu instructions - detail omitted)\n", analysis->state_count);
    }
}

/*===========================================================================
 * Extended Stack Frame Analysis
 *===========================================================================*/

/* Analyze stack frame for a function (multi-function context support) */
int analyze_stack_frame(disasm_context_t *ctx, uint32_t func_addr,
                        const char *func_name, stack_frame_info_t *frame_info) {
    if (!ctx || !frame_info) return -1;

    memset(frame_info, 0, sizeof(*frame_info));
    frame_info->func_addr = func_addr;
    if (func_name) {
        strncpy(frame_info->func_name, func_name, sizeof(frame_info->func_name) - 1);
    }

    uint32_t offset = func_addr - ctx->base_address;
    if (offset >= ctx->data_size) return -1;

    cpu_state_t state = ctx->cpu_state;

    int16_t current_depth = 0;
    int16_t max_depth = 0;
    int16_t min_depth = 0;
    size_t push_count = 0;
    size_t pull_count = 0;

    /* Scan for patterns */
    size_t instr_count = 0;
    const size_t max_instrs = 512;

    while (offset < ctx->data_size && instr_count < max_instrs) {
        uint8_t opcode = ctx->data[offset];

        const opcode_info_t *info = lib65816_get_opcode(opcode);
        if (!info) break;

        int len = lib65816_get_operand_size(info->addr_mode, state.m_flag, state.x_flag, false) + 1;
        if (!deasm_has_bytes(offset, (size_t)len, ctx->data_size)) break; /* EXT-04 */

        /* Track stack operations */
        stack_op_type_t op_type;
        int effect = get_stack_effect_ex(opcode, state.m_flag, state.x_flag, &op_type);

        current_depth += (int16_t)effect;
        if (current_depth > max_depth) max_depth = current_depth;
        if (current_depth < min_depth) min_depth = current_depth;

        if (op_type == STACK_OP_PUSH || op_type == STACK_OP_FRAME) push_count++;
        else if (op_type == STACK_OP_PULL) pull_count++;

        /* Detect frame setup (PHD at start) */
        if (instr_count < 5 && opcode == 0x0B) {  /* PHD */
            frame_info->has_frame = true;
            frame_info->frame_setup_addr = ctx->base_address + offset;
        }

        /* Stop at return */
        if (op_type == STACK_OP_RETURN || op_type == STACK_OP_INTERRUPT) {
            frame_info->frame_teardown_addr = ctx->base_address + offset;
            break;
        }

        /* Update CPU state */
        if (info->flags & F_MODE) {
            cpu_state_update(&state, opcode, deasm_mode_operand(ctx->data, offset, ctx->data_size));
        }

        offset += len;
        instr_count++;
    }

    /* Fill results */
    frame_info->max_depth = max_depth;
    frame_info->push_count = push_count;
    frame_info->pull_count = pull_count;
    frame_info->is_balanced = (push_count == pull_count);
    frame_info->has_underflow = (min_depth < -3);  /* Beyond normal return addr */
    frame_info->has_overflow = (max_depth > 256);  /* Excessive usage */

    return 0;
}

/* Print stack frame info */
void print_stack_frame_info(const stack_frame_info_t *info, FILE *fp) {
    if (!info) return;
    if (!fp) fp = stdout;

    const char *name = info->func_name[0] ? info->func_name : "(unnamed)";

    fprintf(fp, "; Stack frame: %s at $%06X\n", name, info->func_addr);
    fprintf(fp, ";   Max depth: %d bytes\n", info->max_depth);
    fprintf(fp, ";   Local size: %d bytes\n", info->local_size);
    fprintf(fp, ";   Pushes: %zu, Pulls: %zu\n", info->push_count, info->pull_count);
    fprintf(fp, ";   Balanced: %s", info->is_balanced ? "yes" : "NO");
    if (info->has_frame) fprintf(fp, " [uses frame]");
    if (info->has_underflow) fprintf(fp, " [UNDERFLOW]");
    if (info->has_overflow) fprintf(fp, " [OVERFLOW]");
    fprintf(fp, "\n");
}
