/**
 * @file call_analysis.c
 * @brief Call Site Analysis Module
 *
 * Analyzes calling patterns at each call site to infer:
 * - Parameters passed (via registers, stack, inline)
 * - Return values
 * - Calling conventions
 * - Toolbox call patterns
 * - Inline parameter blocks (GS/OS, ProDOS MLI)
 *
 * This is distinct from func_signature.c which analyzes function DEFINITIONS.
 * This module analyzes CALL SITES - what happens at each JSR/JSL.
 *
 * Part of Sprint 1.2 Phase 2.2 modularization.
 * Enhanced in Sprint 5.2 with inline parameter detection.
 */

#include "disasm_internal.h"
#include "deasm_bytes.h"
#include "symbol_lookup.h"    /* For toolbox/gsos/prodos lookups */
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

/*===========================================================================
 * Constants
 *===========================================================================*/

/* GS/OS inline call addresses */
#define GSOS_INLINE_ADDR    0xE100A8    /* JSL $E100A8 for inline GS/OS */
#define PRODOS_MLI_ADDR     0xBF00      /* JSR $BF00 for ProDOS MLI */

/* Toolbox dispatch */
#define TOOLBOX_DISPATCH    0xE10000    /* JSL $E10000 for Toolbox */

/*===========================================================================
 * Helper Functions
 *===========================================================================*/

/**
 * Get human-readable parameter location name
 */
const char* param_location_name(param_location_t loc) {
    switch (loc) {
        case PARAM_LOC_NONE:        return "none";
        case PARAM_LOC_REG_A:       return "A";
        case PARAM_LOC_REG_X:       return "X";
        case PARAM_LOC_REG_Y:       return "Y";
        case PARAM_LOC_STACK:       return "stack";
        case PARAM_LOC_DIRECT_PAGE: return "dp";
        case PARAM_LOC_INLINE:      return "inline";
        case PARAM_LOC_GLOBAL:      return "global";
        default:                    return "?";
    }
}

/**
 * Add a call site to the context
 */
static call_site_t* add_call_site(disasm_context_t *ctx) {
    if (!ctx) return NULL;

    if (!ctx->call_sites) {
        ctx->call_site_capacity = 128;
        ctx->call_sites = (call_site_t*)alloc_zero(
            ctx->call_site_capacity * sizeof(call_site_t));
        if (!ctx->call_sites) return NULL;
    }

    if (ctx->call_site_count >= ctx->call_site_capacity) {
        size_t new_cap = ctx->call_site_capacity * 2;
        call_site_t *new_sites = (call_site_t*)realloc_safe(ctx->call_sites,
                                     new_cap * sizeof(call_site_t));
        if (!new_sites) return NULL;
        ctx->call_sites = new_sites;
        ctx->call_site_capacity = new_cap;
    }

    call_site_t *site = &ctx->call_sites[ctx->call_site_count++];
    memset(site, 0, sizeof(call_site_t));
    return site;
}

/*===========================================================================
 * Pre-Call Pattern Detection
 *===========================================================================*/

/**
 * Analysis state for tracking pre-call setup
 */
typedef struct {
    bool     a_loaded;           /* A register loaded before call */
    bool     x_loaded;           /* X register loaded before call */
    bool     y_loaded;           /* Y register loaded before call */
    uint32_t last_push_addr;     /* Address of last push */
    size_t   push_count;         /* Pushes before call */
    bool     toolbox_setup;      /* LDX #toolnum pattern detected */
    uint16_t toolbox_num;        /* Toolbox number if detected */
    uint32_t a_load_addr;        /* Where A was loaded */
    uint32_t x_load_addr;        /* Where X was loaded */
    uint32_t y_load_addr;        /* Where Y was loaded */
} precall_state_t;

/**
 * Reset pre-call tracking state
 */
static void reset_precall_state(precall_state_t *state) {
    memset(state, 0, sizeof(precall_state_t));
}

/**
 * Track instruction for pre-call pattern
 */
static void track_precall_instr(precall_state_t *state, uint8_t opcode,
                                const uint8_t *operand, size_t operand_len,
                                uint32_t pc, bool m_flag, bool x_flag) {
    (void)m_flag; (void)x_flag;  /* Reserved for future register size tracking */
    switch (opcode) {
        /* Register loads - potential parameters */
        case 0xA9: case 0xA5: case 0xB5: case 0xAD: case 0xBD: case 0xB9:
        case 0xA1: case 0xB1: case 0xA7: case 0xB7: case 0xAF: case 0xBF:
            /* LDA variants */
            state->a_loaded = true;
            state->a_load_addr = pc;
            break;

        case 0xA2: case 0xA6: case 0xB6: case 0xAE: case 0xBE:
            /* LDX variants */
            state->x_loaded = true;
            state->x_load_addr = pc;
            /* Check for toolbox setup: LDX #tool_number
             * IIgs format: low byte = tool set, high byte = function
             * Convert to internal format: (tool << 8) | func */
            if (opcode == 0xA2 && operand && operand_len >= 2) {
                state->toolbox_num = (operand[0] << 8) | operand[1];
                state->toolbox_setup = true;
            }
            break;

        case 0xA0: case 0xA4: case 0xB4: case 0xAC: case 0xBC:
            /* LDY variants */
            state->y_loaded = true;
            state->y_load_addr = pc;
            break;

        /* Stack pushes - stack parameters */
        case 0x48:  /* PHA */
        case 0xDA:  /* PHX */
        case 0x5A:  /* PHY */
        case 0xF4:  /* PEA */
        case 0xD4:  /* PEI */
        case 0x62:  /* PER */
        case 0x8B:  /* PHB */
        case 0x0B:  /* PHD */
        case 0x4B:  /* PHK */
            state->last_push_addr = pc;
            state->push_count++;
            break;

        /* Instructions that clear state */
        case 0x60: case 0x6B: case 0x40:  /* RTS, RTL, RTI */
        case 0x4C: case 0x5C: case 0x6C:  /* JMP variants */
        case 0x7C: case 0xDC: case 0x80:  /* More jumps */
        case 0x82:                        /* BRL */
            reset_precall_state(state);
            break;
    }
}

/*===========================================================================
 * Inline Parameter Block Detection (Sprint 5.2)
 *===========================================================================*/

/**
 * Detect GS/OS inline parameter block
 *
 * GS/OS inline calls use JSL $E100A8 followed by:
 *   DW call_number    ; 2 bytes - GS/OS call number
 *   DL pBlock_addr    ; 4 bytes - pointer to parameter block
 *
 * The return continues after the 6-byte inline block.
 */
static bool detect_gsos_inline_params(const uint8_t *code, size_t offset,
                                       size_t code_size, call_site_t *site) {
    /* Need at least 6 bytes after the JSL for inline params */
    if (offset + 6 > code_size) return false;

    /* Read inline parameters */
    uint16_t call_num = code[offset] | (code[offset + 1] << 8);
    uint32_t pblock = code[offset + 2] |
                      (code[offset + 3] << 8) |
                      (code[offset + 4] << 16) |
                      (code[offset + 5] << 24);

    /* Store inline parameter info */
    site->uses_inline_params = true;
    site->inline_param_size = 6;  /* call_num (2) + pBlock (4) */

    /* Record the call number as a parameter */
    if (site->param_count < 16) {
        call_param_t *p = &site->params[site->param_count++];
        p->location = PARAM_LOC_INLINE;
        p->offset = 0;
        p->size = 2;
        p->is_input = true;
        p->type = DTYPE_WORD;
        snprintf(p->name, sizeof(p->name), "call_num");
    }

    /* Record the pBlock address as a parameter */
    if (site->param_count < 16) {
        call_param_t *p = &site->params[site->param_count++];
        p->location = PARAM_LOC_INLINE;
        p->offset = 2;
        p->size = 4;
        p->is_input = true;
        p->type = DTYPE_FAR_PTR;
        snprintf(p->name, sizeof(p->name), "pBlock");
    }

    /* Store the GS/OS call number for later lookup */
    site->gsos_call_num = call_num;
    site->gsos_pblock = pblock;
    site->is_gsos_call = true;

    return true;
}

/**
 * Detect ProDOS MLI inline parameter block
 *
 * ProDOS MLI calls use JSR $BF00 followed by:
 *   DB call_number    ; 1 byte - MLI call number
 *   DW param_addr     ; 2 bytes - pointer to parameter block
 *
 * The return continues after the 3-byte inline block.
 */
static bool detect_prodos_inline_params(const uint8_t *code, size_t offset,
                                         size_t code_size, call_site_t *site) {
    /* Need at least 3 bytes after the JSR for inline params */
    if (offset + 3 > code_size) return false;

    /* Read inline parameters */
    uint8_t call_num = code[offset];
    uint16_t param_addr = code[offset + 1] | (code[offset + 2] << 8);

    /* Store inline parameter info */
    site->uses_inline_params = true;
    site->inline_param_size = 3;  /* call_num (1) + param_addr (2) */

    /* Record the call number as a parameter */
    if (site->param_count < 16) {
        call_param_t *p = &site->params[site->param_count++];
        p->location = PARAM_LOC_INLINE;
        p->offset = 0;
        p->size = 1;
        p->is_input = true;
        p->type = DTYPE_BYTE;
        snprintf(p->name, sizeof(p->name), "mli_call");
    }

    /* Record the parameter address as a parameter */
    if (site->param_count < 16) {
        call_param_t *p = &site->params[site->param_count++];
        p->location = PARAM_LOC_INLINE;
        p->offset = 1;
        p->size = 2;
        p->is_input = true;
        p->type = DTYPE_POINTER;
        snprintf(p->name, sizeof(p->name), "param_ptr");
    }

    /* Store the ProDOS call number for later lookup */
    site->prodos_call_num = call_num;
    site->prodos_param_addr = param_addr;
    site->is_prodos_call = true;

    return true;
}

/*===========================================================================
 * Call Site Analysis
 *===========================================================================*/

/**
 * Analyze a single call instruction
 */
static void analyze_call_instruction(disasm_context_t *ctx,
                                     precall_state_t *state,
                                     uint8_t opcode,
                                     const uint8_t *operand,
                                     size_t operand_len,
                                     uint32_t pc,
                                     bool m_flag, bool x_flag) {
    if (!ctx || !state) return;

    /* Determine call type and target */
    bool is_call = false;
    bool is_jsl = false;
    uint32_t target = 0;

    switch (opcode) {
        case 0x20:  /* JSR abs */
            is_call = true;
            if (operand && operand_len >= 2) {
                target = operand[0] | (operand[1] << 8);
                /* Assume same bank as caller */
                target |= (pc & 0xFF0000);
            }
            break;

        case 0x22:  /* JSL long */
            is_call = true;
            is_jsl = true;
            if (operand && operand_len >= 3) {
                target = operand[0] | (operand[1] << 8) | (operand[2] << 16);
            }
            break;

        case 0xFC:  /* JSR (abs,X) - indirect */
            is_call = true;
            /* Target is computed at runtime */
            break;
    }

    if (!is_call) {
        /* Not a call - track for pre-call state */
        track_precall_instr(state, opcode, operand, operand_len, pc, m_flag, x_flag);
        return;
    }

    /* Record the call site */
    call_site_t *site = add_call_site(ctx);
    if (!site) return;

    site->call_addr = pc;
    site->target_addr = target;
    site->is_jsl = is_jsl;

    /* Infer parameters from pre-call setup */

    /* Register parameters */
    if (state->a_loaded && site->param_count < 16) {
        call_param_t *p = &site->params[site->param_count++];
        p->location = PARAM_LOC_REG_A;
        p->size = m_flag ? 1 : 2;
        p->is_input = true;
        snprintf(p->name, sizeof(p->name), "param_a");
    }

    if (state->x_loaded && site->param_count < 16) {
        call_param_t *p = &site->params[site->param_count++];
        p->location = PARAM_LOC_REG_X;
        p->size = x_flag ? 1 : 2;
        p->is_input = true;
        snprintf(p->name, sizeof(p->name), "param_x");
    }

    if (state->y_loaded && site->param_count < 16) {
        call_param_t *p = &site->params[site->param_count++];
        p->location = PARAM_LOC_REG_Y;
        p->size = x_flag ? 1 : 2;
        p->is_input = true;
        snprintf(p->name, sizeof(p->name), "param_y");
    }

    /* Stack parameters */
    for (size_t i = 0; i < state->push_count && site->param_count < 16; i++) {
        call_param_t *p = &site->params[site->param_count++];
        p->location = PARAM_LOC_STACK;
        p->offset = (int16_t)((state->push_count - i - 1) * 2);
        p->size = 2;
        p->is_input = true;
        snprintf(p->name, sizeof(p->name), "stack_%zu", i);
    }

    /* Check for IIgs Toolbox pattern (JSL $E10000) */
    if (is_jsl && target == TOOLBOX_DISPATCH) {
        site->is_toolbox_call = true;
        if (state->toolbox_setup) {
            site->toolbox_num = state->toolbox_num;
        }
        /* Toolbox returns result in A */
        site->returns[0].location = PARAM_LOC_REG_A;
        site->returns[0].type = DTYPE_TOOLBOX_RESULT;
        site->returns[0].size = 2;
        site->returns[0].is_output = true;
        snprintf(site->returns[0].name, sizeof(site->returns[0].name), "result");
        site->return_count = 1;
    }

    /* Check for GS/OS inline call pattern (JSL $E100A8) - Sprint 5.2 */
    if (is_jsl && target == GSOS_INLINE_ADDR) {
        /* Calculate offset into code for inline params */
        size_t code_offset = (pc - ctx->base_address) + 4;  /* After JSL opcode+addr */
        if (code_offset < ctx->data_size) {
            detect_gsos_inline_params(ctx->data, code_offset, ctx->data_size, site);
        }
        /* GS/OS returns error code in A, carry flag indicates error */
        site->returns[0].location = PARAM_LOC_REG_A;
        site->returns[0].type = DTYPE_WORD;
        site->returns[0].size = 2;
        site->returns[0].is_output = true;
        snprintf(site->returns[0].name, sizeof(site->returns[0].name), "error");
        site->return_count = 1;
    }

    /* Check for ProDOS MLI call pattern (JSR $BF00) - Sprint 5.2 */
    if (!is_jsl && (target & 0xFFFF) == PRODOS_MLI_ADDR) {
        /* Calculate offset into code for inline params */
        size_t code_offset = (pc - ctx->base_address) + 3;  /* After JSR opcode+addr */
        if (code_offset < ctx->data_size) {
            detect_prodos_inline_params(ctx->data, code_offset, ctx->data_size, site);
        }
        /* ProDOS returns error in A, carry flag indicates error */
        site->returns[0].location = PARAM_LOC_REG_A;
        site->returns[0].type = DTYPE_BYTE;
        site->returns[0].size = 1;
        site->returns[0].is_output = true;
        snprintf(site->returns[0].name, sizeof(site->returns[0].name), "error");
        site->return_count = 1;
    }

    /* Reset pre-call state */
    reset_precall_state(state);
}

/*===========================================================================
 * Main Analysis Entry Point
 *===========================================================================*/

/**
 * Analyze all call sites in the code
 */
void analyze_call_sites(disasm_context_t *ctx) {
    if (!ctx || !ctx->data || ctx->data_size == 0) return;

    precall_state_t state;
    reset_precall_state(&state);

    cpu_state_t cpu = ctx->cpu_state;
    size_t offset = 0;

    while (offset < ctx->data_size) {
        uint32_t addr = ctx->base_address + (uint32_t)offset;

        /* Skip if not code (is_code is a bitset, 1 bit per byte offset) */
        if (ctx->is_code && !(ctx->is_code[offset / 8] & (1u << (offset % 8)))) {
            offset++;
            continue;
        }

        uint8_t opcode = ctx->data[offset];

        /* Get instruction info */
        const opcode_info_t *info = lib65816_get_opcode(opcode);
        if (!info) {
            offset++;
            reset_precall_state(&state);
            continue;
        }

        /* Ledger DSM-118.  Decode at the width the tracer decoded this
         * instruction in, when it is one native width: this walk sees only
         * REP/SEP (not CLC/XCE, a PLP or a call target's entry state), so
         * a 16-bit immediate after `clc / xce / rep #$30` read 8-bit and
         * the walk lost the instruction grid. */
        if (ctx->state_map) {
            uint8_t sm = ctx->state_map[offset];
            if (sm && !(sm & (uint8_t)(sm - 1))) {
                uint8_t idx = 0;
                while (!(sm & (1u << idx))) idx++;
                if (!(idx & 4)) {
                    cpu.m_flag = (idx & 1) != 0;
                    cpu.x_flag = (idx & 2) != 0;
                }
            }
        }

        int operand_size = lib65816_get_operand_size(info->addr_mode,
                                                      cpu.m_flag, cpu.x_flag, false);
        /* EXT-04: a truncated instruction at the end of the image must not
         * hand a short operand to analyze_call_instruction / cpu_state_update. */
        bool truncated = false;
        const uint8_t *operand = deasm_operand(ctx->data, offset, ctx->data_size,
                                               (size_t)(operand_size > 0 ? operand_size : 0),
                                               &truncated);
        if (truncated) break;

        /* Analyze this instruction */
        analyze_call_instruction(ctx, &state, opcode, operand, operand_size,
                                 addr, cpu.m_flag, cpu.x_flag);

        /* Update CPU state for mode changes */
        if (info->flags & F_MODE) {
            cpu_state_update(&cpu, opcode, operand);
        }

        offset += 1 + operand_size;

        /* Ledger DSM-118.  Step over the inline parameters of the call just
         * registered (`jsl $E100A8`'s call number and pBlock, `jsr $BF00`'s
         * command and list), as the tracer does.  Decoding them as
         * instructions misaligned the walk, and the next GS/OS call in the
         * same routine was never registered: the emitter printed its call
         * number as `DB $12,$20` and its pBlock as a bare `DL`. */
        {
            const call_site_t *cs = get_call_site(ctx, addr);
            if (cs && cs->uses_inline_params && cs->inline_param_size > 0)
                offset += cs->inline_param_size;
        }
    }
}

/*===========================================================================
 * Call Site Lookup
 *===========================================================================*/

/**
 * Get call site info for a specific address
 */
call_site_t* get_call_site(disasm_context_t *ctx, uint32_t call_addr) {
    if (!ctx || !ctx->call_sites) return NULL;

    for (size_t i = 0; i < ctx->call_site_count; i++) {
        if (ctx->call_sites[i].call_addr == call_addr) {
            return &ctx->call_sites[i];
        }
    }
    return NULL;
}

/*===========================================================================
 * Output/Reporting
 *===========================================================================*/

/**
 * Print call analysis report
 */
void print_call_analysis(disasm_context_t *ctx, FILE *fp) {
    if (!ctx || !fp) return;

    /* Count statistics */
    size_t jsr_count = 0, jsl_count = 0;
    size_t reg_params = 0, stack_params = 0, inline_params = 0;
    size_t toolbox_calls = 0, gsos_calls = 0, prodos_calls = 0;

    for (size_t i = 0; i < ctx->call_site_count; i++) {
        const call_site_t *site = &ctx->call_sites[i];
        if (site->is_jsl) jsl_count++;
        else jsr_count++;

        if (site->is_toolbox_call) toolbox_calls++;
        if (site->is_gsos_call) gsos_calls++;
        if (site->is_prodos_call) prodos_calls++;

        for (size_t j = 0; j < site->param_count; j++) {
            if (site->params[j].location == PARAM_LOC_STACK) {
                stack_params++;
            } else if (site->params[j].location >= PARAM_LOC_REG_A &&
                       site->params[j].location <= PARAM_LOC_REG_Y) {
                reg_params++;
            } else if (site->params[j].location == PARAM_LOC_INLINE) {
                inline_params++;
            }
        }
    }

    fprintf(fp, "\n; Call Site Analysis Report\n");
    fprintf(fp, "; =========================\n");
    fprintf(fp, "; Total call sites: %zu\n", ctx->call_site_count);
    fprintf(fp, ";   JSR calls:      %zu\n", jsr_count);
    fprintf(fp, ";   JSL calls:      %zu\n", jsl_count);
    fprintf(fp, ";   Toolbox calls:  %zu\n", toolbox_calls);
    if (gsos_calls > 0)
        fprintf(fp, ";   GS/OS calls:    %zu\n", gsos_calls);
    if (prodos_calls > 0)
        fprintf(fp, ";   ProDOS calls:   %zu\n", prodos_calls);
    fprintf(fp, ";\n");
    fprintf(fp, "; Parameter Statistics:\n");
    fprintf(fp, ";   Register params: %zu\n", reg_params);
    fprintf(fp, ";   Stack params:    %zu\n", stack_params);
    if (inline_params > 0)
        fprintf(fp, ";   Inline params:   %zu\n", inline_params);

    /* Calling convention summary */
    fprintf(fp, ";\n; Calling Convention Analysis:\n");
    if (jsl_count > jsr_count * 2) {
        fprintf(fp, ";   Predominantly long calls (JSL/RTL)\n");
    } else if (jsr_count > jsl_count * 2) {
        fprintf(fp, ";   Predominantly short calls (JSR/RTS)\n");
    } else if (jsl_count > 0 && jsr_count > 0) {
        fprintf(fp, ";   Mixed calling conventions\n");
    }

    if (reg_params > stack_params) {
        fprintf(fp, ";   Register-based parameter passing\n");
    } else if (stack_params > reg_params) {
        fprintf(fp, ";   Stack-based parameter passing (C-style)\n");
    }

    /* Detailed call list (first 20) */
    if (ctx->call_site_count > 0) {
        fprintf(fp, ";\n; Call Sites (first 20):\n");

        size_t show_count = ctx->call_site_count < 20 ? ctx->call_site_count : 20;
        for (size_t i = 0; i < show_count; i++) {
            const call_site_t *site = &ctx->call_sites[i];

            fprintf(fp, ";   $%06X: %s $%06X",
                    site->call_addr,
                    site->is_jsl ? "JSL" : "JSR",
                    site->target_addr);

            if (site->is_toolbox_call) {
                const toolbox_call_t *tool = symbol_lookup_toolbox(site->toolbox_num);
                if (tool) {
                    fprintf(fp, " (%s)", tool->name);
                } else {
                    fprintf(fp, " (Toolbox #$%04X)", site->toolbox_num);
                }
            } else if (site->is_gsos_call) {
                const gsos_call_t *call = symbol_lookup_gsos(site->gsos_call_num);
                if (call) {
                    fprintf(fp, " (GS/OS: %s)", call->name);
                } else {
                    fprintf(fp, " (GS/OS: $%04X)", site->gsos_call_num);
                }
            } else if (site->is_prodos_call) {
                const prodos_call_t *call = symbol_lookup_prodos(site->prodos_call_num);
                if (call) {
                    fprintf(fp, " (ProDOS: %s)", call->name);
                } else {
                    fprintf(fp, " (ProDOS: $%02X)", site->prodos_call_num);
                }
            }

            if (site->param_count > 0) {
                fprintf(fp, " params:");
                for (size_t j = 0; j < site->param_count && j < 4; j++) {
                    fprintf(fp, " %s", param_location_name(site->params[j].location));
                }
                if (site->param_count > 4) {
                    fprintf(fp, " +%zu more", site->param_count - 4);
                }
            }

            fprintf(fp, "\n");
        }

        if (ctx->call_site_count > 20) {
            fprintf(fp, ";   ... and %zu more call sites\n",
                    ctx->call_site_count - 20);
        }
    }
}

/*===========================================================================
 * Call Site Comment Generation (Sprint 5.2)
 *===========================================================================*/

/**
 * Generate a brief comment for a call site
 *
 * Format examples:
 *   "; Toolbox: NewWindow (WindowMgr)"
 *   "; GS/OS: Open ($2010) pBlock=$001234"
 *   "; ProDOS: OPEN ($C8) params=$0300"
 *   "; Call func_1234(A, X, 2 stack params)"
 */
int generate_call_site_comment(const call_site_t *site, char *buf, size_t buf_size) {
    if (!site || !buf || buf_size == 0) return 0;

    char *p = buf;
    char *end = buf + buf_size;
    int written = 0;

    /* Toolbox call */
    if (site->is_toolbox_call && site->toolbox_num != 0) {
        const toolbox_call_t *tool = symbol_lookup_toolbox(site->toolbox_num);
        if (tool) {
            written = snprintf(p, end - p, "; Toolbox: %s (%s)",
                             tool->name, tool->tool_name);
        } else {
            written = snprintf(p, end - p, "; Toolbox: #$%04X", site->toolbox_num);
        }
        return written > 0 ? written : 0;
    }

    /* GS/OS inline call */
    if (site->is_gsos_call) {
        const gsos_call_t *call = symbol_lookup_gsos(site->gsos_call_num);
        if (call) {
            written = snprintf(p, end - p, "; GS/OS: %s ($%04X) pBlock=$%06X",
                             call->name, site->gsos_call_num, site->gsos_pblock);
        } else {
            written = snprintf(p, end - p, "; GS/OS: $%04X pBlock=$%06X",
                             site->gsos_call_num, site->gsos_pblock);
        }
        return written > 0 ? written : 0;
    }

    /* ProDOS MLI call */
    if (site->is_prodos_call) {
        const prodos_call_t *call = symbol_lookup_prodos(site->prodos_call_num);
        if (call) {
            written = snprintf(p, end - p, "; ProDOS: %s ($%02X) params=$%04X",
                             call->name, site->prodos_call_num, site->prodos_param_addr);
        } else {
            written = snprintf(p, end - p, "; ProDOS: $%02X params=$%04X",
                             site->prodos_call_num, site->prodos_param_addr);
        }
        return written > 0 ? written : 0;
    }

    /* Regular function call - show parameters */
    if (site->param_count == 0) {
        /* No parameters detected */
        return 0;
    }

    written = snprintf(p, end - p, "; Call $%06X(", site->target_addr);
    if (written <= 0 || p + written >= end) return 0;
    p += written;

    /* List parameter locations */
    bool first = true;
    size_t stack_count = 0, inline_count = 0;

    for (size_t i = 0; i < site->param_count && i < 16; i++) {
        const call_param_t *param = &site->params[i];
        switch (param->location) {
            case PARAM_LOC_REG_A:
            case PARAM_LOC_REG_X:
            case PARAM_LOC_REG_Y:
                if (!first) {
                    written = snprintf(p, end - p, ", ");
                    if (written > 0 && p + written < end) p += written;
                }
                written = snprintf(p, end - p, "%s",
                                 param_location_name(param->location));
                if (written > 0 && p + written < end) p += written;
                first = false;
                break;
            case PARAM_LOC_STACK:
                stack_count++;
                break;
            case PARAM_LOC_INLINE:
                inline_count++;
                break;
            default:
                break;
        }
    }

    /* Summarize stack and inline params */
    if (stack_count > 0) {
        if (!first) {
            written = snprintf(p, end - p, ", ");
            if (written > 0 && p + written < end) p += written;
        }
        written = snprintf(p, end - p, "%zu stack", stack_count);
        if (written > 0 && p + written < end) p += written;
        first = false;
    }

    if (inline_count > 0) {
        if (!first) {
            written = snprintf(p, end - p, ", ");
            if (written > 0 && p + written < end) p += written;
        }
        written = snprintf(p, end - p, "%zu inline", inline_count);
        if (written > 0 && p + written < end) p += written;
    }

    written = snprintf(p, end - p, ")");
    if (written > 0 && p + written < end) p += written;

    return (int)(p - buf);
}
