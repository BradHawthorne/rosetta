/*
 * tail_calls.c - Tail Call Detection for deasmiigs
 *
 * Detects and analyzes tail call patterns including:
 * - JMP/JML direct tail calls
 * - JMP indirect/indexed tail calls
 * - Conditional branch-to-jump patterns
 * - Sibling calls following epilogue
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
 * Helper Functions
 *===========================================================================*/

/* Check if an address is a known function entry */
static bool is_function_entry(disasm_context_t *ctx, uint32_t addr) {
    if (!ctx) return false;

    /* Check against our known function list */
    for (size_t i = 0; i < ctx->function_count; i++) {
        if (ctx->functions[i] == addr) {
            return true;
        }
    }

    /* Check call targets */
    for (size_t i = 0; i < ctx->call_edge_count; i++) {
        if (ctx->call_edges[i].callee == addr) {
            return true;
        }
    }

    return false;
}

/*===========================================================================
 * Tail Call Detection
 *===========================================================================*/

/* Detect tail calls in a function */
int detect_tail_calls(disasm_context_t *ctx, uint32_t func_addr,
                      tail_call_analysis_t *analysis) {
    if (!ctx || !analysis) return -1;

    memset(analysis, 0, sizeof(*analysis));
    analysis->func_addr = func_addr;

    uint32_t offset = func_addr - ctx->base_address;
    if (offset >= ctx->data_size) return -1;

    cpu_state_t state = ctx->cpu_state;

    /* Track previous instruction for context */
    uint8_t prev_opcode = 0;
    uint32_t prev_addr = 0;

    while (offset < ctx->data_size) {
        uint32_t addr = ctx->base_address + offset;
        uint8_t opcode = ctx->data[offset];

        const opcode_info_t *info = lib65816_get_opcode(opcode);
        if (!info) break;

        int len = lib65816_get_operand_size(info->addr_mode, state.m_flag, state.x_flag, false) + 1;
        /* EXT-04: stop before a truncated instruction; never pass a short
         * operand pointer into cpu_state_update. */
        if (!deasm_has_bytes(offset, (size_t)len, ctx->data_size)) break;

        /* Check for normal return */
        if (opcode == 0x60 || opcode == 0x6B || opcode == 0x40) {
            analysis->has_normal_return = true;
        }

        /* Check for tail call patterns */

        /* Pattern 1: JMP abs (most common tail call) */
        if (opcode == 0x4C && offset + 3 <= ctx->data_size) {
            uint32_t target = ctx->data[offset + 1] |
                              (ctx->data[offset + 2] << 8);
            /* Extend to current bank */
            target |= (addr & 0xFF0000);

            /* Is target a known function? */
            if (is_function_entry(ctx, target) &&
                analysis->tail_call_count < 16) {

                tail_call_t *tc = &analysis->tail_calls[analysis->tail_call_count++];
                tc->call_addr = addr;
                tc->target_addr = target;
                tc->type = TAIL_JMP_DIRECT;
                tc->is_conditional = false;

                /* Try to get target name */
                const char *name = symtab_lookup_by_value(ctx->symbols, target);
                if (name) {
                    strncpy(tc->target_name, name, sizeof(tc->target_name) - 1);
                }
            }
        }

        /* Pattern 2: JML abs_long (24-bit tail call) */
        if (opcode == 0x5C && offset + 4 <= ctx->data_size) {
            uint32_t target = ctx->data[offset + 1] |
                              (ctx->data[offset + 2] << 8) |
                              (ctx->data[offset + 3] << 16);

            if (is_function_entry(ctx, target) &&
                analysis->tail_call_count < 16) {

                tail_call_t *tc = &analysis->tail_calls[analysis->tail_call_count++];
                tc->call_addr = addr;
                tc->target_addr = target;
                tc->type = TAIL_JMP_DIRECT;
                tc->is_conditional = false;

                const char *name = symtab_lookup_by_value(ctx->symbols, target);
                if (name) {
                    strncpy(tc->target_name, name, sizeof(tc->target_name) - 1);
                }
            }
        }

        /* Pattern 3: JMP (abs) - indirect tail call */
        if (opcode == 0x6C && offset + 3 <= ctx->data_size) {
            uint32_t vector = ctx->data[offset + 1] |
                              (ctx->data[offset + 2] << 8);

            if (analysis->tail_call_count < 16) {
                tail_call_t *tc = &analysis->tail_calls[analysis->tail_call_count++];
                tc->call_addr = addr;
                tc->target_addr = vector;
                tc->type = TAIL_JMP_INDIRECT;
                tc->is_conditional = false;
                snprintf(tc->target_name, sizeof(tc->target_name),
                        "($%04X)", vector);
            }
        }

        /* Pattern 4: JMP (abs,X) - indexed indirect (jump table exit) */
        if (opcode == 0x7C && offset + 3 <= ctx->data_size) {
            uint32_t table = ctx->data[offset + 1] |
                             (ctx->data[offset + 2] << 8);

            if (analysis->tail_call_count < 16) {
                tail_call_t *tc = &analysis->tail_calls[analysis->tail_call_count++];
                tc->call_addr = addr;
                tc->target_addr = table;
                tc->type = TAIL_JMP_INDIRECT;
                tc->is_conditional = false;
                snprintf(tc->target_name, sizeof(tc->target_name),
                        "($%04X,X)", table);
            }
        }

        /* Pattern 5: Conditional branch to tail call
         * BEQ/BNE/BCC/BCS to JMP
         */
        /* Ledger DSM-10.  The test was
         *
         *     opcode >= 0x10 && opcode <= 0x90 && (opcode & 0x0F) == 0
         *
         * which matches $10 $20 $30 $40 $50 $60 $70 $80 $90.  Three of those are
         * not branches at all -- **$20 JSR, $40 RTI, $60 RTS** -- and the range
         * stops at $90, so it EXCLUDES $B0 BCS, $D0 BNE and $F0 BEQ, the three
         * commonest conditional branches in 6502 code.  So the pattern fired on
         * subroutine calls and returns, reading their operand byte as a branch
         * displacement, and never fired on the branches it was written for.
         *
         * The relative-branch set is exactly $10/$30/$50/$70/$90/$B0/$D0/$F0
         * (the eight Bcc forms) plus $80 BRA.  $82 BRL is deliberately absent:
         * its displacement is 16-bit, so it does not fit this two-byte shape. */
        bool is_rel_branch =
            ((opcode & 0x1F) == 0x10) ||   /* $10 $30 $50 $70 $90 $B0 $D0 $F0 */
            (opcode == 0x80);              /* BRA */

        /* And the operand read was unbounded: `data[offset + 1]` with no check,
         * so a branch in the final byte of the image read one past the end. */
        if (is_rel_branch && offset + 1 < ctx->data_size) {

            int8_t rel = (int8_t)ctx->data[offset + 1];
            uint32_t branch_target = addr + 2 + rel;

            /* Check if branch leads to JMP */
            uint32_t bt_offset = branch_target - ctx->base_address;
            if (bt_offset < ctx->data_size) {
                uint8_t target_op = ctx->data[bt_offset];
                if (target_op == 0x4C || target_op == 0x5C ||
                    target_op == 0x6C || target_op == 0x7C) {
                    /* Branch to jump - potential conditional tail call */
                    if (analysis->tail_call_count < 16) {
                        tail_call_t *tc = &analysis->tail_calls[analysis->tail_call_count++];
                        tc->call_addr = addr;
                        tc->target_addr = branch_target;
                        tc->type = TAIL_BRA_TO_RTS;
                        tc->is_conditional = true;
                        snprintf(tc->target_name, sizeof(tc->target_name),
                                "via $%06X", branch_target);
                    }
                }
            }
        }

        /* Pattern 6: PLD; JML - epilogue followed by tail call */
        if (opcode == 0x2B && offset + 5 <= ctx->data_size) {  /* PLD */
            if (ctx->data[offset + 1] == 0x5C) {  /* JML */
                uint32_t target = ctx->data[offset + 2] |
                                  (ctx->data[offset + 3] << 8) |
                                  (ctx->data[offset + 4] << 16);

                if (analysis->tail_call_count < 16) {
                    tail_call_t *tc = &analysis->tail_calls[analysis->tail_call_count++];
                    tc->call_addr = addr + 1;  /* JML address */
                    tc->target_addr = target;
                    tc->type = TAIL_SIBLING;
                    tc->is_conditional = false;

                    const char *name = symtab_lookup_by_value(ctx->symbols, target);
                    if (name) {
                        strncpy(tc->target_name, name, sizeof(tc->target_name) - 1);
                    }
                }
            }
        }

        /* Update for next iteration */
        prev_opcode = opcode;
        prev_addr = addr;

        /* Stop at return instruction (but we've already processed it) */
        if (opcode == 0x60 || opcode == 0x6B || opcode == 0x40) {
            break;
        }

        /* Update CPU state */
        if (info->flags & F_MODE) {
            /* len was checked above; REP/SEP carry their one operand byte. */
            cpu_state_update(&state, opcode, deasm_mode_operand(ctx->data, offset, ctx->data_size));
        }

        offset += len;
    }

    /* Suppress unused variable warnings */
    (void)prev_opcode;
    (void)prev_addr;

    return analysis->tail_call_count;
}

/*===========================================================================
 * Tail Call Analysis Output
 *===========================================================================*/

/* Print tail call analysis report */
void print_tail_call_analysis(const tail_call_analysis_t *analysis, FILE *fp) {
    if (!analysis) return;
    if (!fp) fp = stdout;

    fprintf(fp, "\n; === Tail Call Analysis ===\n");
    fprintf(fp, "; Function at $%06X\n", analysis->func_addr);
    fprintf(fp, "; Has normal return: %s\n",
            analysis->has_normal_return ? "yes" : "no");
    fprintf(fp, "; Tail calls found: %d\n\n", analysis->tail_call_count);

    if (analysis->tail_call_count == 0) {
        fprintf(fp, "; No tail calls detected.\n");
        return;
    }

    fprintf(fp, "; Address   Type          Target\n");
    fprintf(fp, "; -------   ----          ------\n");

    for (int i = 0; i < analysis->tail_call_count; i++) {
        const tail_call_t *tc = &analysis->tail_calls[i];

        const char *type_str = "unknown";
        switch (tc->type) {
            case TAIL_JMP_DIRECT:   type_str = "direct"; break;
            case TAIL_JMP_INDIRECT: type_str = "indirect"; break;
            case TAIL_BRA_TO_RTS:   type_str = "branch"; break;
            case TAIL_SIBLING:      type_str = "sibling"; break;
            case TAIL_TRAMPOLINE:   type_str = "trampoline"; break;
            default: break;
        }

        /* NB: no '\n' here.  It used to terminate this line, which pushed the
         * closing ')' and the " [conditional]" suffix onto the FOLLOWING line
         * with no ';' comment prefix -- emitting a bare ')' into the assembly
         * stream and making the whole file unassemblable
         * ("error: Expected mnemonic or directive: )").  Keep the record on one
         * comment line and let the single fprintf below terminate it. */
        fprintf(fp, "; $%06X   %-12s  $%06X %s%s",
                tc->call_addr,
                type_str,
                tc->target_addr,
                tc->target_name[0] ? "(" : "",
                tc->target_name[0] ? tc->target_name : "");

        if (tc->target_name[0]) {
            fprintf(fp, ")");
        }

        if (tc->is_conditional) {
            fprintf(fp, " [conditional]");
        }

        fprintf(fp, "\n");
    }
}

/*===========================================================================
 * Combined Analysis
 *===========================================================================*/

/* Convenience function to analyze a function for both stack balance and tail calls */
int analyze_function_calls(disasm_context_t *ctx, uint32_t func_addr,
                           stack_analysis_t *stack_out,
                           tail_call_analysis_t *tail_out) {
    int result = 0;

    if (stack_out) {
        /* Ledger DSM-08: a negative return now means the analysis could not run,
         * not that the function was unbalanced. Before the fix this reported
         * overall failure for every successfully-analysed unbalanced function,
         * which is the majority of what a caller asking this question wants. */
        if (analyze_stack_balance(ctx, func_addr, stack_out) < 0) {
            result = -1;
        }
    }

    if (tail_out) {
        if (detect_tail_calls(ctx, func_addr, tail_out) < 0) {
            result = -1;
        }
    }

    return result;
}
