/**
 * @file switch_case.c
 * @brief Switch/Case Pattern Detection Module
 *
 * Identifies switch/case constructs in 65816 code:
 * - Jump table patterns (JMP (abs,X))
 * - CMP chain patterns (CMP #n; BEQ target)
 * - Computed switch (ASL A; TAX; JMP (table,X))
 * - Range-checked dispatch
 *
 * Part of Sprint 1.2 Phase 2.6 modularization.
 */

#include "disasm_internal.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <limits.h>

/*===========================================================================
 * Type Name Lookup
 *===========================================================================*/

/**
 * Get human-readable name for switch type
 */
const char* switch_type_name(switch_type_t type) {
    static const char *names[] = {
        "unknown", "jump_table", "cmp_chain", "computed", "indexed", "binary"
    };
    return type < 6 ? names[type] : "???";
}

/*===========================================================================
 * Context Management
 *===========================================================================*/

/**
 * Create switch detection context
 */
switch_ctx_t *switch_create(void) {
    switch_ctx_t *ctx = calloc(1, sizeof(switch_ctx_t));
    if (!ctx) return NULL;

    ctx->switch_capacity = 32;
    ctx->switches = calloc(ctx->switch_capacity, sizeof(switch_info_t));
    if (!ctx->switches) {
        free(ctx);
        return NULL;
    }

    ctx->detect_range_checks = true;
    ctx->detect_cmp_chains = true;
    ctx->generate_labels = true;

    return ctx;
}

/**
 * Destroy switch detection context
 */
void switch_destroy(switch_ctx_t *ctx) {
    if (!ctx) return;
    for (size_t i = 0; i < ctx->switch_count; i++) {
        free(ctx->switches[i].cases);
    }
    free(ctx->switches);
    free(ctx);
}

/**
 * Reset switch detection context for reuse
 */
void switch_reset(switch_ctx_t *ctx) {
    if (!ctx) return;

    for (size_t i = 0; i < ctx->switch_count; i++) {
        free(ctx->switches[i].cases);
    }
    ctx->switch_count = 0;
    ctx->jump_table_count = 0;
    ctx->cmp_chain_count = 0;
    ctx->computed_count = 0;
    ctx->total_cases = 0;
    ctx->max_cases = 0;
}

/*===========================================================================
 * Internal Helper Functions
 *===========================================================================*/

/**
 * Initialize switch info structure
 */
static void switch_info_init(switch_info_t *info) {
    memset(info, 0, sizeof(*info));
    info->case_capacity = 16;
    info->cases = calloc(info->case_capacity, sizeof(case_entry_t));
    info->min_value = INT32_MAX;
    info->max_value = INT32_MIN;
}

/**
 * Add case to switch
 */
static bool switch_add_case(switch_info_t *info, int32_t value, uint32_t target,
                             bool is_default) {
    if (!info || !info->cases) return false;

    if (info->case_count >= info->case_capacity) {
        size_t new_cap = info->case_capacity * 2;
        case_entry_t *new_cases = realloc(info->cases, new_cap * sizeof(case_entry_t));
        if (!new_cases) return false;
        info->cases = new_cases;
        info->case_capacity = new_cap;
    }

    case_entry_t *c = &info->cases[info->case_count++];
    c->value = value;
    c->target = target;
    c->is_default = is_default;
    c->is_fallthrough = false;
    c->label[0] = '\0';

    if (!is_default) {
        if (value < info->min_value) info->min_value = value;
        if (value > info->max_value) info->max_value = value;
    }

    if (is_default) info->has_default = true;

    return true;
}

/**
 * Add switch to context
 */
static bool switch_add(switch_ctx_t *ctx, switch_info_t *info) {
    if (!ctx || !info) return false;

    if (ctx->switch_count >= ctx->switch_capacity) {
        size_t new_cap = ctx->switch_capacity * 2;
        switch_info_t *new_switches = realloc(ctx->switches,
                                               new_cap * sizeof(switch_info_t));
        if (!new_switches) return false;
        ctx->switches = new_switches;
        ctx->switch_capacity = new_cap;
    }

    memcpy(&ctx->switches[ctx->switch_count++], info, sizeof(switch_info_t));

    /* Update statistics */
    switch (info->type) {
        case SWITCH_JUMP_TABLE: ctx->jump_table_count++; break;
        case SWITCH_CMP_CHAIN:  ctx->cmp_chain_count++; break;
        case SWITCH_COMPUTED:   ctx->computed_count++; break;
        default: break;
    }

    ctx->total_cases += info->case_count;
    if (info->case_count > ctx->max_cases) {
        ctx->max_cases = info->case_count;
    }

    return true;
}

/**
 * Generate labels for switch cases
 */
static void switch_generate_labels(switch_info_t *info) {
    if (!info || !info->cases) return;

    for (size_t i = 0; i < info->case_count; i++) {
        case_entry_t *c = &info->cases[i];
        if (c->is_default) {
            snprintf(c->label, sizeof(c->label), "sw_%04X_default",
                     info->start_addr & 0xFFFF);
        } else {
            snprintf(c->label, sizeof(c->label), "sw_%04X_case_%d",
                     info->start_addr & 0xFFFF, c->value);
        }
    }
}

/*===========================================================================
 * Pattern Detection Functions
 *===========================================================================*/

/**
 * Detect JMP (abs,X) jump table pattern
 */
static bool detect_jump_table(const uint8_t *code, size_t len, size_t offset,
                               uint32_t base, switch_info_t *info,
                               const switch_ctx_t *ctx) {
    if (offset + 2 >= len) return false;

    /* Look for JMP (abs,X) - opcode 0x7C */
    if (code[offset] != 0x7C) return false;

    uint16_t table_addr = code[offset + 1] | (code[offset + 2] << 8);

    info->type = SWITCH_JUMP_TABLE;
    info->start_addr = base + (uint32_t)offset;
    info->table_addr = table_addr;
    info->index_reg = 'X';
    info->element_size = 2;  /* 16-bit addresses */

    /* Look backward for ASL A; TAX pattern (computed switch) */
    if (offset >= 2) {
        if (code[offset - 2] == 0x0A && code[offset - 1] == 0xAA) {
            /* ASL A; TAX - multiplying index by 2 */
            info->type = SWITCH_COMPUTED;
        }
    }

    /* Look backward for range check (CMP # followed by BCS to default) */
    if (ctx->detect_range_checks && offset >= 4) {
        if (code[offset - 4] == 0xC9 &&  /* CMP # */
            code[offset - 2] == 0xB0) {   /* BCS */
            info->has_range_check = true;
            info->max_value = code[offset - 3];

            /* Calculate default address from BCS offset */
            int8_t rel = (int8_t)code[offset - 1];
            info->default_addr = base + (uint32_t)offset - 2 + 2 + rel;
            info->has_default = true;
        }
    }

    /* Try to read jump table entries if table is in code segment */
    if (table_addr >= base && table_addr < base + len) {
        size_t table_off = table_addr - base;
        size_t max_entries = info->has_range_check ? (size_t)(info->max_value + 1) : 64;

        for (size_t i = 0; i < max_entries; i++) {
            size_t entry_off = table_off + i * info->element_size;
            if (entry_off + info->element_size > len) break;

            uint32_t target;
            if (info->element_size == 2) {
                target = code[entry_off] | (code[entry_off + 1] << 8);
            } else {
                target = code[entry_off] | (code[entry_off + 1] << 8) |
                         (code[entry_off + 2] << 16);
            }

            /* Validate target (should be in reasonable range) */
            if (target < 0x0200 || target > 0xFFFFFF) break;

            /* Add case */
            switch_add_case(info, (int32_t)i, target, false);
        }
    }

    info->end_addr = info->start_addr + 3;  /* JMP instruction size */

    return true;
}

/**
 * Detect CMP/BEQ chain pattern
 */
static bool detect_cmp_chain(const uint8_t *code, size_t len, size_t offset,
                              uint32_t base, switch_info_t *info) {
    if (offset + 3 >= len) return false;

    /* Look for CMP # followed by BEQ */
    if (code[offset] != 0xC9) return false;      /* CMP # */
    if (code[offset + 2] != 0xF0) return false;  /* BEQ */

    info->type = SWITCH_CMP_CHAIN;
    info->start_addr = base + (uint32_t)offset;
    info->index_reg = 'A';
    info->element_size = 0;  /* No table */

    /* Scan for consecutive CMP/BEQ pairs */
    size_t pos = offset;
    while (pos + 3 < len) {
        if (code[pos] != 0xC9) break;    /* CMP # */
        if (code[pos + 2] != 0xF0) break; /* BEQ */

        int32_t value = code[pos + 1];
        int8_t rel = (int8_t)code[pos + 3];
        uint32_t target = base + (uint32_t)pos + 4 + rel;

        switch_add_case(info, value, target, false);

        pos += 4;  /* CMP # + BEQ rel */

        /* Check for alternate BNE pattern (skip to next check) */
        if (pos < len && code[pos] == 0xD0) {  /* BNE */
            pos += 2;
        }
    }

    info->end_addr = base + (uint32_t)pos;

    /* Look for default case (JMP or BRA after chain) */
    if (pos < len) {
        if (code[pos] == 0x4C && pos + 2 < len) {  /* JMP abs */
            uint32_t def_target = code[pos + 1] | (code[pos + 2] << 8);
            info->default_addr = def_target;
            switch_add_case(info, 0, def_target, true);
            info->end_addr = base + (uint32_t)pos + 3;
        } else if (code[pos] == 0x80 && pos + 1 < len) {  /* BRA */
            int8_t rel = (int8_t)code[pos + 1];
            uint32_t def_target = base + (uint32_t)pos + 2 + rel;
            info->default_addr = def_target;
            switch_add_case(info, 0, def_target, true);
            info->end_addr = base + (uint32_t)pos + 2;
        }
    }

    /* Need at least 2 cases to be a valid switch */
    return info->case_count >= 2;
}

/*===========================================================================
 * Main Analysis Entry Point
 *===========================================================================*/

/**
 * Analyze code for switch/case patterns
 */
void switch_analyze(switch_ctx_t *ctx, const uint8_t *code, size_t len,
                    uint32_t base_addr) {
    if (!ctx || !code || len == 0) return;

    for (size_t i = 0; i < len; ) {
        switch_info_t info;
        switch_info_init(&info);

        /* Try jump table pattern first */
        if (detect_jump_table(code, len, i, base_addr, &info, ctx)) {
            if (ctx->generate_labels) {
                switch_generate_labels(&info);
            }
            switch_add(ctx, &info);
            i += 3;  /* JMP (abs,X) */
            continue;
        }

        /* Try CMP chain pattern */
        if (ctx->detect_cmp_chains &&
            detect_cmp_chain(code, len, i, base_addr, &info)) {
            if (ctx->generate_labels) {
                switch_generate_labels(&info);
            }
            switch_add(ctx, &info);
            i = info.end_addr - base_addr;
            continue;
        }

        /* Free unused cases */
        free(info.cases);

        /* Advance to next instruction (simple heuristic) */
        i++;
        if (i > 0 && i < len) {
            uint8_t prev = code[i - 1];
            /* Skip operands of multi-byte instructions */
            if (prev == 0x22 || prev == 0x5C) i += 3;       /* JSL/JML */
            else if (prev == 0x20 || prev == 0x4C) i += 2;  /* JSR/JMP */
        }
    }
}

/*===========================================================================
 * Query Functions
 *===========================================================================*/

/**
 * Get switch at or containing address
 */
const switch_info_t* switch_get_at(const switch_ctx_t *ctx, uint32_t addr) {
    if (!ctx) return NULL;

    for (size_t i = 0; i < ctx->switch_count; i++) {
        if (addr >= ctx->switches[i].start_addr &&
            addr <= ctx->switches[i].end_addr) {
            return &ctx->switches[i];
        }
    }
    return NULL;
}

/**
 * Get switch by exact start address
 */
const switch_info_t* switch_get_by_addr(const switch_ctx_t *ctx, uint32_t addr) {
    if (!ctx) return NULL;

    for (size_t i = 0; i < ctx->switch_count; i++) {
        if (ctx->switches[i].start_addr == addr) {
            return &ctx->switches[i];
        }
    }
    return NULL;
}

/**
 * Check if address is a case target
 */
bool switch_is_case_target(const switch_ctx_t *ctx, uint32_t addr) {
    if (!ctx) return false;

    for (size_t i = 0; i < ctx->switch_count; i++) {
        const switch_info_t *sw = &ctx->switches[i];
        for (size_t j = 0; j < sw->case_count; j++) {
            if (sw->cases[j].target == addr) {
                return true;
            }
        }
    }
    return false;
}

/**
 * Get statistics
 */
void switch_get_stats(const switch_ctx_t *ctx, size_t *switches,
                      size_t *jump_tables, size_t *cmp_chains,
                      size_t *computed, size_t *total_cases) {
    if (!ctx) return;
    if (switches) *switches = ctx->switch_count;
    if (jump_tables) *jump_tables = ctx->jump_table_count;
    if (cmp_chains) *cmp_chains = ctx->cmp_chain_count;
    if (computed) *computed = ctx->computed_count;
    if (total_cases) *total_cases = ctx->total_cases;
}

/*===========================================================================
 * Output/Reporting
 *===========================================================================*/

/**
 * Print switch detection report
 */
void switch_print(const switch_ctx_t *ctx, FILE *fp) {
    if (!ctx || !fp) return;

    fprintf(fp, "\n; ============================================================================\n");
    fprintf(fp, "; SWITCH/CASE DETECTION REPORT\n");
    fprintf(fp, "; ============================================================================\n");
    fprintf(fp, ";\n");
    fprintf(fp, "; Switches found:   %zu\n", ctx->switch_count);
    fprintf(fp, ";   Jump tables:    %zu\n", ctx->jump_table_count);
    fprintf(fp, ";   CMP chains:     %zu\n", ctx->cmp_chain_count);
    fprintf(fp, ";   Computed:       %zu\n", ctx->computed_count);
    fprintf(fp, "; Total cases:      %zu\n", ctx->total_cases);
    fprintf(fp, "; Max cases/switch: %zu\n", ctx->max_cases);
    fprintf(fp, ";\n");

    if (ctx->switch_count == 0) return;

    fprintf(fp, "; Detected Switches:\n");

    for (size_t i = 0; i < ctx->switch_count && i < 20; i++) {
        const switch_info_t *sw = &ctx->switches[i];

        fprintf(fp, ";\n; Switch #%zu at $%06X:\n", i + 1, sw->start_addr);
        fprintf(fp, ";   Type:       %s\n", switch_type_name(sw->type));
        if (sw->table_addr != 0) {
            fprintf(fp, ";   Table:      $%06X\n", sw->table_addr);
        }
        fprintf(fp, ";   Index Reg:  %c\n", sw->index_reg);
        fprintf(fp, ";   Cases:      %zu", sw->case_count);

        if (sw->has_range_check) {
            fprintf(fp, " (range %d-%d)", sw->min_value, sw->max_value);
        }
        fprintf(fp, "\n");

        if (sw->has_default) {
            fprintf(fp, ";   Default:    $%06X\n", sw->default_addr);
        }

        /* Print case details (up to 16) */
        if (sw->case_count > 0 && sw->case_count <= 16) {
            fprintf(fp, ";   Case Details:\n");
            fprintf(fp, ";     Value   Target      Label\n");
            fprintf(fp, ";     -----   --------    -----\n");
            for (size_t j = 0; j < sw->case_count; j++) {
                const case_entry_t *c = &sw->cases[j];
                if (c->is_default) {
                    fprintf(fp, ";     deflt   $%06X     %s\n",
                            c->target, c->label);
                } else {
                    fprintf(fp, ";     %5d   $%06X     %s\n",
                            c->value, c->target, c->label);
                }
            }
        } else if (sw->case_count > 16) {
            fprintf(fp, ";     (too many cases to list - %zu total)\n", sw->case_count);
        }
    }

    if (ctx->switch_count > 20) {
        fprintf(fp, ";\n; ... and %zu more switches\n", ctx->switch_count - 20);
    }
}
