/*
 * stack_depth.c - Stack Depth Tracking
 *
 * Part of Project Rosetta v2.0.0
 * Apple IIgs 65816 Disassembler
 *
 * Tracks the stack depth through function execution to:
 * - Identify local variable allocation patterns
 * - Detect stack imbalance (potential bugs)
 * - Infer function signatures (parameters via stack)
 */

#include "disasm_internal.h"
#include <stdlib.h>
#include <string.h>

/*===========================================================================
 * Context Management
 *===========================================================================*/

/**
 * Create a stack depth tracking context
 */
stack_depth_ctx_t *stack_depth_create(void) {
    stack_depth_ctx_t *ctx = calloc(1, sizeof(stack_depth_ctx_t));
    if (!ctx) return NULL;

    ctx->capacity = 512;
    ctx->events = calloc(ctx->capacity, sizeof(stack_event_t));
    if (!ctx->events) {
        free(ctx);
        return NULL;
    }

    ctx->current_depth = 0;
    ctx->min_depth = 0;
    ctx->max_depth = 0;
    ctx->entry_depth = 0;

    return ctx;
}

/**
 * Destroy stack depth tracking context
 */
void stack_depth_destroy(stack_depth_ctx_t *ctx) {
    if (!ctx) return;
    free(ctx->events);
    free(ctx);
}

/**
 * Reset stack depth tracking context for reuse
 */
void stack_depth_reset(stack_depth_ctx_t *ctx) {
    if (!ctx) return;

    ctx->event_count = 0;
    ctx->current_depth = 0;
    ctx->min_depth = 0;
    ctx->max_depth = 0;
    ctx->entry_depth = 0;
    ctx->push_count = 0;
    ctx->pull_count = 0;
    ctx->jsr_count = 0;
    ctx->rts_count = 0;
    ctx->has_imbalance = false;
    ctx->imbalance_addr = 0;

    if (ctx->events) {
        memset(ctx->events, 0, ctx->capacity * sizeof(stack_event_t));
    }
}

/*===========================================================================
 * Stack Event Recording
 *===========================================================================*/

/**
 * Record a stack event
 */
void stack_depth_event(stack_depth_ctx_t *ctx, uint32_t addr,
                       uint8_t opcode, int16_t change) {
    if (!ctx) return;

    if (ctx->event_count >= ctx->capacity) {
        size_t new_cap = ctx->capacity * 2;
        stack_event_t *new_events = realloc(ctx->events, new_cap * sizeof(stack_event_t));
        if (!new_events) return;
        ctx->events = new_events;
        ctx->capacity = new_cap;
    }

    ctx->current_depth += change;

    stack_event_t *e = &ctx->events[ctx->event_count++];
    e->addr = addr;
    e->opcode = opcode;
    e->depth_change = change;
    e->depth_after = ctx->current_depth;

    if (ctx->current_depth < ctx->min_depth) {
        ctx->min_depth = ctx->current_depth;
    }
    if (ctx->current_depth > ctx->max_depth) {
        ctx->max_depth = ctx->current_depth;
    }
}

/*===========================================================================
 * Code Analysis
 *===========================================================================*/

/**
 * Get the stack change for an opcode
 */
static int16_t get_stack_change(uint8_t opcode, bool *is_push, bool *is_pull,
                                bool *is_call, bool *is_return) {
    *is_push = false;
    *is_pull = false;
    *is_call = false;
    *is_return = false;

    switch (opcode) {
        /* Push operations (8-bit mode assumed, adjust for 16-bit) */
        case 0x48: /* PHA */
        case 0xDA: /* PHX */
        case 0x5A: /* PHY */
        case 0x08: /* PHP */
            *is_push = true;
            return -1;  /* Stack grows down */

        case 0x8B: /* PHB */
        case 0x4B: /* PHK */
            *is_push = true;
            return -1;

        /* Ledger DSM-10.  PHD/PLD move the DIRECT PAGE register, which is 16
         * bits wide on the 65816 -- they are two-byte operations, not one.
         * Grouped with the 8-bit PHB/PHK, every `PHD ... PLD` frame setup was
         * mis-measured by one byte in each direction, and any depth reported
         * across such a frame was wrong. */
        case 0x0B: /* PHD */
            *is_push = true;
            return -2;

        /* 16-bit push */
        case 0xF4: /* PEA */
        case 0xD4: /* PEI */
        case 0x62: /* PER */
            *is_push = true;
            return -2;

        /* Pull operations */
        case 0x68: /* PLA */
        case 0xFA: /* PLX */
        case 0x7A: /* PLY */
        case 0x28: /* PLP */
            *is_pull = true;
            return +1;

        case 0xAB: /* PLB */
            *is_pull = true;
            return +1;

        case 0x2B: /* PLD -- 16-bit, see PHD above.  DSM-10. */
            *is_pull = true;
            return +2;

        /* Call instructions */
        case 0x20: /* JSR abs */
        case 0xFC: /* JSR (abs,X) */
            *is_call = true;
            return -2;  /* Return address pushed */

        case 0x22: /* JSL long */
            *is_call = true;
            return -3;  /* Long return address */

        /* Return instructions */
        case 0x60: /* RTS */
            *is_return = true;
            return +2;

        case 0x6B: /* RTL */
            *is_return = true;
            return +3;

        case 0x40: /* RTI */
            *is_return = true;
            return +3;  /* P, PC (2 bytes) */

        /* Interrupts */
        case 0x00: /* BRK */
        case 0x02: /* COP */
            return -3;  /* P and PC pushed */

        default:
            return 0;
    }
}

/**
 * Analyze code for stack depth changes
 */
void stack_depth_analyze(stack_depth_ctx_t *ctx, const uint8_t *code,
                         size_t code_size, uint32_t base_addr) {
    if (!ctx || !code) return;

    size_t offset = 0;

    while (offset < code_size) {
        uint8_t opcode = code[offset];
        uint32_t addr = base_addr + (uint32_t)offset;

        bool is_push, is_pull, is_call, is_return;
        int16_t change = get_stack_change(opcode, &is_push, &is_pull, &is_call, &is_return);

        if (change != 0) {
            /* Update statistics */
            if (is_push) ctx->push_count++;
            if (is_pull) ctx->pull_count++;
            if (is_call) ctx->jsr_count++;
            if (is_return) ctx->rts_count++;

            stack_depth_event(ctx, addr, opcode, change);

            /* Check for potential imbalance at returns */
            if (is_return &&
                ctx->current_depth != ctx->entry_depth && !ctx->has_imbalance) {
                ctx->has_imbalance = true;
                ctx->imbalance_addr = addr;
            }
        }

        /* Get instruction length and advance */
        int len = get_instruction_length(opcode, code + offset, code_size - offset);
        if (len <= 0) len = 1;
        offset += len;
    }
}

/*===========================================================================
 * Query Functions
 *===========================================================================*/

/**
 * Get the current stack depth
 */
int16_t stack_depth_get_current(const stack_depth_ctx_t *ctx) {
    return ctx ? ctx->current_depth : 0;
}

/**
 * Get the minimum stack depth (indicates local variable space)
 */
int16_t stack_depth_get_min(const stack_depth_ctx_t *ctx) {
    return ctx ? ctx->min_depth : 0;
}

/**
 * Get the maximum stack depth
 */
int16_t stack_depth_get_max(const stack_depth_ctx_t *ctx) {
    return ctx ? ctx->max_depth : 0;
}

/**
 * Check if stack is balanced
 */
bool stack_depth_is_balanced(const stack_depth_ctx_t *ctx) {
    if (!ctx) return true;
    return !ctx->has_imbalance && (ctx->current_depth == ctx->entry_depth);
}

/**
 * Get the inferred local variable space size
 */
int16_t stack_depth_get_locals_size(const stack_depth_ctx_t *ctx) {
    if (!ctx || ctx->min_depth >= 0) return 0;
    return -ctx->min_depth;
}

/**
 * Get stack depth at a specific address (searches events)
 */
int16_t stack_depth_at_addr(const stack_depth_ctx_t *ctx, uint32_t addr) {
    if (!ctx) return 0;

    int16_t depth = ctx->entry_depth;
    for (size_t i = 0; i < ctx->event_count; i++) {
        if (ctx->events[i].addr > addr) break;
        depth = ctx->events[i].depth_after;
    }
    return depth;
}

/*===========================================================================
 * Statistics and Reporting
 *===========================================================================*/

/**
 * Get stack depth statistics
 */
void stack_depth_get_stats(const stack_depth_ctx_t *ctx,
                           size_t *events, size_t *pushes, size_t *pulls,
                           size_t *calls, size_t *returns) {
    if (!ctx) {
        if (events) *events = 0;
        if (pushes) *pushes = 0;
        if (pulls) *pulls = 0;
        if (calls) *calls = 0;
        if (returns) *returns = 0;
        return;
    }

    if (events) *events = ctx->event_count;
    if (pushes) *pushes = ctx->push_count;
    if (pulls) *pulls = ctx->pull_count;
    if (calls) *calls = ctx->jsr_count;
    if (returns) *returns = ctx->rts_count;
}

/**
 * Get opcode name for stack operations
 */
static const char* stack_opcode_name(uint8_t opcode) {
    switch (opcode) {
        case 0x48: return "PHA";
        case 0xDA: return "PHX";
        case 0x5A: return "PHY";
        case 0x08: return "PHP";
        case 0x8B: return "PHB";
        case 0x0B: return "PHD";
        case 0x4B: return "PHK";
        case 0xF4: return "PEA";
        case 0xD4: return "PEI";
        case 0x62: return "PER";
        case 0x68: return "PLA";
        case 0xFA: return "PLX";
        case 0x7A: return "PLY";
        case 0x28: return "PLP";
        case 0xAB: return "PLB";
        case 0x2B: return "PLD";
        case 0x20: return "JSR";
        case 0x22: return "JSL";
        case 0xFC: return "JSR";
        case 0x60: return "RTS";
        case 0x6B: return "RTL";
        case 0x40: return "RTI";
        case 0x00: return "BRK";
        case 0x02: return "COP";
        default:   return "???";
    }
}

/**
 * Print stack depth analysis report
 */
void stack_depth_print(const stack_depth_ctx_t *ctx, FILE *fp) {
    if (!ctx || !fp) return;

    fprintf(fp, "\n; Stack Depth Analysis Report\n");
    fprintf(fp, "; ===========================\n");
    fprintf(fp, "; Entry depth: %d\n", ctx->entry_depth);
    fprintf(fp, "; Current depth: %d\n", ctx->current_depth);
    fprintf(fp, "; Min depth: %d (locals space: %d bytes)\n",
            ctx->min_depth, -ctx->min_depth);
    fprintf(fp, "; Max depth: %d\n", ctx->max_depth);
    fprintf(fp, ";\n");
    fprintf(fp, "; Stack Operations:\n");
    fprintf(fp, ";   Push: %zu  Pull: %zu\n", ctx->push_count, ctx->pull_count);
    fprintf(fp, ";   JSR/JSL: %zu  RTS/RTL: %zu\n", ctx->jsr_count, ctx->rts_count);
    fprintf(fp, ";\n");

    if (ctx->has_imbalance) {
        fprintf(fp, "; WARNING: Stack imbalance detected at $%06X\n", ctx->imbalance_addr);
        fprintf(fp, ";   Entry depth: %d, Return depth: %d\n",
                ctx->entry_depth, ctx->current_depth);
    } else if (ctx->current_depth == ctx->entry_depth) {
        fprintf(fp, "; Stack is balanced (good)\n");
    }

    /* Infer local variable space */
    if (ctx->min_depth < 0) {
        fprintf(fp, ";\n; Inferred Local Variables:\n");
        fprintf(fp, ";   Stack frame size: %d bytes\n", -ctx->min_depth);
        fprintf(fp, ";   Offsets: S+$01 through S+$%02X\n", -ctx->min_depth);
    }

    /* Show stack depth timeline for first few events */
    if (ctx->event_count > 0 && ctx->event_count <= 50) {
        fprintf(fp, ";\n; Stack Depth Timeline:\n");
        for (size_t i = 0; i < ctx->event_count && i < 20; i++) {
            const stack_event_t *e = &ctx->events[i];
            fprintf(fp, ";   $%06X: %s %+d -> depth %d\n",
                    e->addr, stack_opcode_name(e->opcode),
                    e->depth_change, e->depth_after);
        }
        if (ctx->event_count > 20) {
            fprintf(fp, ";   ... (%zu more events)\n", ctx->event_count - 20);
        }
    }
}
