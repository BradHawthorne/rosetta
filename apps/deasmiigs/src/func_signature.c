/**
 * @file func_signature.c
 * @brief Function Signature Inference Module (Iteration 44)
 *
 * Analyzes function DEFINITIONS to infer:
 * - Parameter passing conventions (stack, register, direct page)
 * - Return value conventions
 * - Stack frame structure
 * - Register usage patterns
 * - Function classification (leaf, interrupt, toolbox)
 *
 * This is distinct from call_analysis.c which analyzes CALL SITES.
 * This module analyzes function bodies to infer their signatures.
 *
 * Part of Sprint 1.2 Phase 2.3 modularization.
 */

#include "disasm_internal.h"
#include "luma_patterns.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

/*===========================================================================
 * Helper Functions
 *===========================================================================*/

/**
 * Get human-readable parameter convention name
 */
const char* param_conv_name(param_conv_t conv) {
    switch (conv) {
        case PARAM_CONV_UNKNOWN:  return "unknown";
        case PARAM_CONV_STACK:    return "stack";
        case PARAM_CONV_REGISTER: return "register";
        case PARAM_CONV_DIRECT:   return "direct";
        case PARAM_CONV_TOOLBOX:  return "toolbox";
        case PARAM_CONV_C:        return "cdecl";
        case PARAM_CONV_PASCAL:   return "pascal";
        case PARAM_CONV_INLINE:   return "inline";
        default:                  return "?";
    }
}

/**
 * Get human-readable return convention name
 */
const char* return_conv_name(return_conv_t conv) {
    switch (conv) {
        case RET_CONV_UNKNOWN: return "unknown";
        case RET_CONV_NONE:    return "void";
        case RET_CONV_A:       return "A";
        case RET_CONV_X:       return "X";
        case RET_CONV_Y:       return "Y";
        case RET_CONV_AX:      return "A:X";
        case RET_CONV_CARRY:   return "carry";
        case RET_CONV_STACK:   return "stack";
        default:               return "?";
    }
}

/**
 * Add a function signature to the context
 */
static func_signature_t* add_func_signature(disasm_context_t *ctx) {
    if (!ctx) return NULL;

    if (!ctx->func_sigs) {
        ctx->func_sig_capacity = 256;
        ctx->func_sigs = (func_signature_t*)alloc_zero(
            ctx->func_sig_capacity * sizeof(func_signature_t));
        if (!ctx->func_sigs) return NULL;
    }

    if (ctx->func_sig_count >= ctx->func_sig_capacity) {
        size_t new_cap = ctx->func_sig_capacity * 2;
        func_signature_t *new_sigs = (func_signature_t*)realloc_safe(ctx->func_sigs,
                                         new_cap * sizeof(func_signature_t));
        if (!new_sigs) return NULL;
        ctx->func_sigs = new_sigs;
        ctx->func_sig_capacity = new_cap;
    }

    func_signature_t *sig = &ctx->func_sigs[ctx->func_sig_count++];
    memset(sig, 0, sizeof(func_signature_t));
    return sig;
}

/*===========================================================================
 * Prologue Detection
 *===========================================================================*/

/**
 * Check for function prologue pattern
 * Returns stack frame size if found, -1 otherwise
 */
static int16_t detect_prologue(const uint8_t *code, size_t pos, size_t size,
                               bool *has_frame, bool *is_long) {
    if (pos + 6 >= size) return -1;

    *has_frame = false;
    *is_long = false;

    /* Pattern 1: PHD; TSC; SEC; SBC #size; TCS (common frame setup) */
    if (code[pos] == 0x0B) {  /* PHD */
        *is_long = true;

        if (pos + 5 < size &&
            code[pos + 1] == 0x3B &&   /* TSC */
            code[pos + 2] == 0x38 &&   /* SEC */
            code[pos + 3] == 0xE9) {   /* SBC # */
            *has_frame = true;
            /* Return frame size from SBC operand */
            uint16_t frame = code[pos + 4];
            if (pos + 6 < size && (code[pos + 6] == 0x1B || code[pos + 6] == 0x5B)) {
                frame |= (code[pos + 5] << 8);  /* 16-bit operand */
            }
            return (int16_t)frame;
        }
    }

    /* Pattern 2: PHD; TCD (set up direct page) */
    if (code[pos] == 0x0B && pos + 1 < size && code[pos + 1] == 0x5B) {
        *is_long = true;
        return 0;  /* No frame, just DP setup */
    }

    /* Pattern 3: PHA; PHX; PHY (register preservation) */
    if (code[pos] == 0x48) {  /* PHA */
        int push_count = 1;
        size_t p = pos + 1;

        while (p < size && push_count < 8) {
            if (code[p] == 0xDA) { push_count++; p++; }       /* PHX */
            else if (code[p] == 0x5A) { push_count++; p++; }  /* PHY */
            else if (code[p] == 0x48) { push_count++; p++; }  /* PHA */
            else if (code[p] == 0x8B) { push_count++; p++; }  /* PHB */
            else if (code[p] == 0x4B) { push_count++; p++; }  /* PHK */
            else if (code[p] == 0x0B) { push_count++; p++; *is_long = true; } /* PHD */
            else break;
        }

        if (push_count >= 2) {
            return (int16_t)push_count;  /* Return count as frame indicator */
        }
    }

    return -1;
}

/*===========================================================================
 * Convention Detection (Sprint 5.1)
 *===========================================================================*/

/**
 * Detect Pascal convention (callee cleans stack before return)
 *
 * Pascal functions typically have one of these patterns before return:
 * - TSC; CLC; ADC #n; TCS  (add to stack pointer)
 * - PLA repeated multiple times (pop parameters)
 * - LDA stack,S patterns followed by RTS/RTL
 *
 * Returns the number of bytes cleaned from stack, or 0 if not Pascal
 */
static uint16_t detect_pascal_epilogue(const uint8_t *code, size_t ret_pos, size_t size) {
    if (ret_pos < 4 || ret_pos >= size) return 0;

    /* Look backward from return for stack cleanup patterns */

    /* Pattern 1: TSC; CLC; ADC #n; TCS before return */
    if (ret_pos >= 7) {
        size_t p = ret_pos - 1;
        /* Check for TCS */
        if (code[p] == 0x1B) {
            p--;
            /* Check for ADC #imm (0x69) */
            if (p >= 3 && code[p - 2] == 0x69) {
                uint16_t cleanup = code[p - 1] | (code[p] << 8);
                /* Check for CLC; before ADC */
                if (code[p - 3] == 0x18) {
                    /* Check for TSC before CLC */
                    if (p >= 4 && code[p - 4] == 0x3B) {
                        return cleanup;
                    }
                }
            }
        }
    }

    /* Pattern 2: Multiple PLA before return (each pops 1 or 2 bytes) */
    size_t pla_count = 0;
    for (size_t p = ret_pos - 1; p > 0 && pla_count < 16; p--) {
        if (code[p] == 0x68) {  /* PLA */
            pla_count++;
        } else if (code[p] == 0xFA) {  /* PLX */
            pla_count++;
        } else if (code[p] == 0x7A) {  /* PLY */
            pla_count++;
        } else {
            break;  /* Non-pull instruction, stop */
        }
    }

    if (pla_count >= 2) {
        /* Assume 2 bytes per pull in 16-bit mode */
        return (uint16_t)(pla_count * 2);
    }

    return 0;
}

/**
 * Detect Toolbox calling convention
 * Toolbox calls use: PEA params...; LDX #toolnum; JSL $E10000
 */
static bool detect_toolbox_pattern(const uint8_t *code, size_t pos, size_t size) {
    /* Look for JSL $E10000 */
    if (pos + 3 < size && code[pos] == 0x22) {
        uint32_t target = code[pos + 1] | (code[pos + 2] << 8) | (code[pos + 3] << 16);
        if (target == 0xE10000) {
            return true;
        }
    }
    return false;
}

/**
 * Detect GS/OS inline parameter pattern
 * GS/OS inline calls: JSL $E100A8; DW callnum; DL parmaddr
 */
static bool detect_gsos_inline_pattern(const uint8_t *code, size_t pos, size_t size) {
    /* Look for JSL $E100A8 */
    if (pos + 3 < size && code[pos] == 0x22) {
        uint32_t target = code[pos + 1] | (code[pos + 2] << 8) | (code[pos + 3] << 16);
        if (target == 0xE100A8) {
            return true;
        }
    }
    return false;
}

/*===========================================================================
 * Return Type Detection
 *===========================================================================*/

/**
 * Detect return type from code before return instruction
 */
static return_conv_t detect_return_type(const uint8_t *code, size_t pos, size_t size) {
    if (pos >= size) return RET_CONV_UNKNOWN;

    /* Look backward from return for register operations */
    size_t start = (pos > 16) ? pos - 16 : 0;

    bool a_loaded = false;
    bool x_loaded = false;
    bool carry_set = false;

    for (size_t i = start; i < pos; i++) {
        uint8_t op = code[i];

        /* LDA variants */
        if (op == 0xA9 || op == 0xA5 || op == 0xAD || op == 0xBD ||
            op == 0xB9 || op == 0xA1 || op == 0xB1 || op == 0xA7 ||
            op == 0xB7 || op == 0xAF || op == 0xBF) {
            a_loaded = true;
        }
        /* LDX variants */
        else if (op == 0xA2 || op == 0xA6 || op == 0xAE || op == 0xBE || op == 0xB6) {
            x_loaded = true;
        }
        /* SEC/CLC for status return */
        else if (op == 0x38 || op == 0x18) {
            carry_set = true;
        }
        /* STA clears the "return in A" inference */
        else if (op == 0x85 || op == 0x8D || op == 0x9D || op == 0x99 ||
                 op == 0x81 || op == 0x91 || op == 0x87 || op == 0x97 ||
                 op == 0x8F || op == 0x9F) {
            a_loaded = false;
        }
    }

    if (a_loaded && x_loaded) return RET_CONV_AX;
    if (a_loaded) return RET_CONV_A;
    if (x_loaded) return RET_CONV_X;
    if (carry_set) return RET_CONV_CARRY;

    return RET_CONV_NONE;
}

/*===========================================================================
 * Function Body Analysis
 *===========================================================================*/

/**
 * Analyze a single function for signature inference
 */
static void analyze_function(disasm_context_t *ctx, uint32_t func_addr,
                             uint32_t end_addr) {
    if (!ctx || !ctx->data) return;
    if (func_addr < ctx->base_address) return;

    size_t func_off = func_addr - ctx->base_address;
    size_t func_end = (end_addr > ctx->base_address) ?
                      end_addr - ctx->base_address : ctx->data_size;

    if (func_off >= ctx->data_size) return;
    if (func_end > ctx->data_size) func_end = ctx->data_size;

    func_signature_t *sig = add_func_signature(ctx);
    if (!sig) return;

    sig->entry_addr = func_addr;
    sig->end_addr = end_addr;
    sig->confidence = 50;  /* Start with neutral confidence */

    /* Detect prologue */
    bool has_frame = false;
    bool is_long = false;
    int16_t frame_size = detect_prologue(ctx->data, func_off, ctx->data_size,
                                          &has_frame, &is_long);

    if (frame_size >= 0) {
        sig->frame_size = frame_size;
        sig->has_frame = has_frame;
        sig->is_jsl = is_long;
        sig->confidence += 10;
    }

    /* Scan function body */
    bool found_jsr = false;
    bool found_jsl = false;
    bool found_rts = false;
    bool found_rtl = false;
    bool found_rti = false;
    size_t push_count = 0;
    size_t pull_count = 0;

    bool has_toolbox_call = false;
    bool has_gsos_inline = false;

    for (size_t pos = func_off; pos < func_end && pos < ctx->data_size; ) {
        uint8_t op = ctx->data[pos];

        /* Check for calls (not leaf) */
        if (op == 0x20) { found_jsr = true; pos += 3; continue; }  /* JSR */
        if (op == 0x22) {  /* JSL */
            found_jsl = true;
            /* Check for Toolbox or GS/OS patterns */
            if (detect_toolbox_pattern(ctx->data, pos, ctx->data_size)) {
                has_toolbox_call = true;
            } else if (detect_gsos_inline_pattern(ctx->data, pos, ctx->data_size)) {
                has_gsos_inline = true;
            }
            pos += 4;
            continue;
        }
        if (op == 0xFC) { found_jsr = true; pos += 3; continue; }  /* JSR (abs,X) */

        /* Check for returns */
        if (op == 0x60) { found_rts = true; pos++; continue; }  /* RTS */
        if (op == 0x6B) { found_rtl = true; pos++; continue; }  /* RTL */
        if (op == 0x40) { found_rti = true; pos++; continue; }  /* RTI */

        /* Track pushes and pulls */
        if (op == 0x48 || op == 0xDA || op == 0x5A || op == 0x8B ||
            op == 0x4B || op == 0x0B || op == 0x08) {
            push_count++;
        }
        if (op == 0x68 || op == 0xFA || op == 0x7A || op == 0xAB ||
            op == 0x2B || op == 0x28) {
            pull_count++;
        }

        /* Track register usage */
        if (op == 0xA9 || op == 0xA5 || op == 0xAD || op == 0x85 || op == 0x8D) {
            sig->uses_a = true;
        }
        if (op == 0xA2 || op == 0xA6 || op == 0xAE || op == 0x86 || op == 0x8E) {
            sig->uses_x = true;
        }
        if (op == 0xA0 || op == 0xA4 || op == 0xAC || op == 0x84 || op == 0x8C) {
            sig->uses_y = true;
        }

        pos++;
    }

    /* Determine calling convention from return type */
    if (found_rtl) {
        sig->is_jsl = true;
        sig->confidence += 10;
    } else if (found_rts) {
        sig->is_jsl = false;
        sig->confidence += 10;
    }

    if (found_rti) {
        sig->is_interrupt = true;
        sig->return_conv = RET_CONV_NONE;
        sig->confidence += 20;
    }

    /* Leaf function detection */
    sig->is_leaf = !found_jsr && !found_jsl;

    /* Mark if function uses Toolbox or GS/OS conventions */
    if (has_toolbox_call) {
        sig->param_conv = PARAM_CONV_TOOLBOX;
        sig->confidence += 15;
    } else if (has_gsos_inline) {
        sig->param_conv = PARAM_CONV_INLINE;
        sig->confidence += 15;
    }

    /* Stack balance for parameter inference */
    sig->stack_adjust = (int16_t)(push_count - pull_count);

    /* Detect return type from code before return */
    if (func_end > func_off) {
        size_t ret_pos = func_end - 1;
        while (ret_pos > func_off) {
            uint8_t op = ctx->data[ret_pos];
            if (op == 0x60 || op == 0x6B || op == 0x40) {
                sig->return_conv = detect_return_type(ctx->data, ret_pos, ctx->data_size);
                break;
            }
            ret_pos--;
        }
    }

    /* Infer parameter convention from patterns (Sprint 5.1 enhanced) */

    /* Check for Pascal convention (callee cleans stack) */
    uint16_t pascal_cleanup = 0;
    if (func_end > func_off) {
        size_t ret_pos = func_end - 1;
        while (ret_pos > func_off) {
            uint8_t op = ctx->data[ret_pos];
            if (op == 0x60 || op == 0x6B) {  /* RTS or RTL */
                pascal_cleanup = detect_pascal_epilogue(ctx->data, ret_pos, ctx->data_size);
                break;
            }
            ret_pos--;
        }
    }

    if (pascal_cleanup > 0) {
        sig->param_conv = PARAM_CONV_PASCAL;
        sig->total_param_bytes = pascal_cleanup;
        sig->confidence += 15;
    } else if (sig->has_frame && sig->frame_size > 0) {
        /* Stack-based with frame - likely C convention */
        sig->param_conv = PARAM_CONV_C;
        sig->confidence += 10;
    } else if (sig->is_leaf && (sig->uses_a || sig->uses_x || sig->uses_y)) {
        /* Leaf function using registers - likely register convention */
        sig->param_conv = PARAM_CONV_REGISTER;
        sig->confidence += 5;
    } else if (!sig->is_leaf && sig->uses_a && sig->uses_x) {
        /* Non-leaf using A and X at entry - might be register params */
        sig->param_conv = PARAM_CONV_REGISTER;
    } else if (sig->has_frame) {
        /* Has frame but unknown cleanup - generic stack */
        sig->param_conv = PARAM_CONV_STACK;
    }

    /* Use LUMA pattern confidence to boost signature confidence */
    if (func_off < ctx->data_size) {
        int luma_conf = luma_is_function_entry(ctx->data + func_off,
                                                ctx->data_size - func_off);
        if (luma_conf >= 70) {
            int boost = (luma_conf - 50) / 5;
            int new_conf = (int)sig->confidence + boost;
            if (new_conf > 100) new_conf = 100;
            if (new_conf < 0) new_conf = 0;
            sig->confidence = (uint8_t)new_conf;
        }
    }

    /* Sprint 5.4: Use liveness analysis for parameter inference */
    liveness_result_t *liveness = get_liveness_result(ctx, func_addr);
    if (liveness && liveness->is_converged) {
        /* Liveness-detected parameters override guesses */
        if (liveness->params_detected) {
            /* Count live-in registers as parameters */
            /* Location: 0=stack, 1=A, 2=X, 3=Y, 4=DP */
            sig->param_count = 0;
            if (liveness->params_detected & REG_A) {
                sig->params[sig->param_count].location = 1;  /* A register */
                sig->params[sig->param_count].size = 2;
                sig->params[sig->param_count].is_input = true;
                snprintf(sig->params[sig->param_count].name,
                        sizeof(sig->params[0].name), "param_A");
                sig->param_count++;
            }
            if (liveness->params_detected & REG_X) {
                sig->params[sig->param_count].location = 2;  /* X register */
                sig->params[sig->param_count].size = 2;
                sig->params[sig->param_count].is_input = true;
                snprintf(sig->params[sig->param_count].name,
                        sizeof(sig->params[0].name), "param_X");
                sig->param_count++;
            }
            if (liveness->params_detected & REG_Y) {
                sig->params[sig->param_count].location = 3;  /* Y register */
                sig->params[sig->param_count].size = 2;
                sig->params[sig->param_count].is_input = true;
                snprintf(sig->params[sig->param_count].name,
                        sizeof(sig->params[0].name), "param_Y");
                sig->param_count++;
            }
            if (sig->param_count > 0) {
                sig->param_conv = PARAM_CONV_REGISTER;
                sig->confidence += 15;  /* Liveness is reliable */
            }
        }

        /* Liveness-detected returns */
        if (liveness->returns_detected) {
            if (liveness->returns_detected & REG_A) {
                sig->return_conv = RET_CONV_A;
            }
            if ((liveness->returns_detected & (REG_A | REG_X)) == (REG_A | REG_X)) {
                sig->return_conv = RET_CONV_AX;
            }
            sig->confidence += 10;
        }

        /* Dead stores lower confidence */
        if (liveness->dead_store_count > 3) {
            sig->confidence -= 5;
        }
    }

    /* Set return size based on convention */
    switch (sig->return_conv) {
        case RET_CONV_A:
        case RET_CONV_X:
        case RET_CONV_Y:
            sig->return_size = 2;
            break;
        case RET_CONV_AX:
            sig->return_size = 4;
            break;
        case RET_CONV_CARRY:
            sig->return_size = 1;
            break;
        default:
            sig->return_size = 0;
    }
}

/*===========================================================================
 * Main Entry Point
 *===========================================================================*/

/**
 * Infer signatures for all detected functions
 */
void infer_function_signatures(disasm_context_t *ctx) {
    if (!ctx || !ctx->data || ctx->data_size == 0) return;

    /* Use detected function list if available */
    if (ctx->functions && ctx->function_count > 0) {
        for (size_t i = 0; i < ctx->function_count; i++) {
            uint32_t func_addr = ctx->functions[i];
            uint32_t end_addr;

            /* Find end address (next function or end of data) */
            if (i + 1 < ctx->function_count) {
                end_addr = ctx->functions[i + 1];
            } else {
                end_addr = ctx->base_address + (uint32_t)ctx->data_size;
            }

            analyze_function(ctx, func_addr, end_addr);
        }
    } else {
        /* Heuristic scan for function patterns */
        for (size_t pos = 0; pos < ctx->data_size; ) {
            uint8_t op = ctx->data[pos];

            bool is_entry = false;

            /* PHD at start of long function */
            if (op == 0x0B) is_entry = true;
            /* Multiple pushes = register preservation */
            else if (op == 0x48 || op == 0xDA || op == 0x5A) {
                if (pos + 1 < ctx->data_size &&
                    (ctx->data[pos + 1] == 0x48 ||
                     ctx->data[pos + 1] == 0xDA ||
                     ctx->data[pos + 1] == 0x5A)) {
                    is_entry = true;
                }
            }
            /* CLC; XCE for native mode entry */
            else if (op == 0x18 && pos + 1 < ctx->data_size &&
                     ctx->data[pos + 1] == 0xFB) {
                is_entry = true;
            }

            if (is_entry) {
                /* Find function end */
                uint32_t end = ctx->base_address + (uint32_t)pos + 1;
                for (size_t e = pos + 1; e < ctx->data_size; e++) {
                    if (ctx->data[e] == 0x60 || ctx->data[e] == 0x6B ||
                        ctx->data[e] == 0x40) {
                        end = ctx->base_address + (uint32_t)e + 1;
                        break;
                    }
                }

                analyze_function(ctx, ctx->base_address + (uint32_t)pos, end);
                pos = end - ctx->base_address;
            } else {
                pos++;
            }
        }
    }
}

/*===========================================================================
 * Signature Lookup
 *===========================================================================*/

/**
 * Get function signature for a specific address
 */
func_signature_t* get_func_signature(disasm_context_t *ctx, uint32_t func_addr) {
    if (!ctx || !ctx->func_sigs) return NULL;

    for (size_t i = 0; i < ctx->func_sig_count; i++) {
        if (ctx->func_sigs[i].entry_addr == func_addr) {
            return &ctx->func_sigs[i];
        }
    }
    return NULL;
}

/*===========================================================================
 * Prototype Generation
 *===========================================================================*/

/**
 * Generate C-style prototype from signature
 */
void generate_func_prototype(const func_signature_t *sig, char *buf, size_t buf_size) {
    if (!sig || !buf || buf_size == 0) return;

    const char *ret_types[] = {"void", "void", "uint16_t", "uint16_t", "uint16_t",
                               "uint32_t", "bool", "uint16_t"};
    const char *ret_type = ret_types[sig->return_conv & 0x07];

    size_t pos = 0;
    pos += snprintf(buf + pos, buf_size - pos, "%s ", ret_type);

    if (sig->name[0]) {
        pos += snprintf(buf + pos, buf_size - pos, "%s", sig->name);
    } else {
        pos += snprintf(buf + pos, buf_size - pos, "func_%06X", sig->entry_addr);
    }

    pos += snprintf(buf + pos, buf_size - pos, "(");

    if (sig->param_count == 0) {
        pos += snprintf(buf + pos, buf_size - pos, "void");
    } else {
        for (size_t i = 0; i < sig->param_count && i < 16; i++) {
            if (i > 0) pos += snprintf(buf + pos, buf_size - pos, ", ");

            const char *ptype;
            switch (sig->params[i].inferred_type) {
                case 1: ptype = "uint8_t"; break;
                case 2: ptype = "uint16_t"; break;
                case 3: ptype = "uint32_t"; break;
                case 4: ptype = "void *"; break;
                case 5: ptype = "Handle"; break;
                default: ptype = "uint16_t"; break;
            }

            if (sig->params[i].name[0]) {
                pos += snprintf(buf + pos, buf_size - pos, "%s %s",
                               ptype, sig->params[i].name);
            } else {
                pos += snprintf(buf + pos, buf_size - pos, "%s p%zu",
                               ptype, i + 1);
            }
        }
    }

    snprintf(buf + pos, buf_size - pos, ");");
}

/*===========================================================================
 * Brief Signature Comment (Sprint 5.1)
 *===========================================================================*/

/**
 * Generate a brief one-line signature comment for function entry
 *
 * @param sig Function signature
 * @param buf Output buffer
 * @param buf_size Buffer size
 * @return Characters written
 */
int generate_func_comment(const func_signature_t *sig, char *buf, size_t buf_size) {
    if (!sig || !buf || buf_size == 0) return 0;

    char flags[16] = "";
    int fi = 0;
    if (sig->is_leaf) flags[fi++] = 'L';
    if (sig->is_interrupt) flags[fi++] = 'I';
    if (sig->is_jsl) flags[fi++] = 'J';
    if (sig->has_frame) flags[fi++] = 'F';
    flags[fi] = '\0';

    const char *conv = param_conv_name(sig->param_conv);
    const char *ret = return_conv_name(sig->return_conv);

    if (sig->name[0]) {
        return snprintf(buf, buf_size, "; FUNC %s: %s -> %s [%s]",
                       sig->name, conv, ret, flags);
    } else {
        return snprintf(buf, buf_size, "; FUNC $%06X: %s -> %s [%s]",
                       sig->entry_addr, conv, ret, flags);
    }
}

/*===========================================================================
 * Output/Reporting
 *===========================================================================*/

/**
 * Print function signature report
 */
void print_func_signatures(disasm_context_t *ctx, FILE *fp) {
    if (!ctx || !fp) return;

    /* Count statistics */
    size_t leaf_count = 0, interrupt_count = 0;
    size_t stack_param_count = 0, reg_param_count = 0;

    for (size_t i = 0; i < ctx->func_sig_count; i++) {
        const func_signature_t *sig = &ctx->func_sigs[i];
        if (sig->is_leaf) leaf_count++;
        if (sig->is_interrupt) interrupt_count++;
        if (sig->param_conv == PARAM_CONV_STACK) stack_param_count++;
        if (sig->param_conv == PARAM_CONV_REGISTER) reg_param_count++;
    }

    fprintf(fp, "\n; Function Signature Report\n");
    fprintf(fp, "; =========================\n");
    fprintf(fp, "; Functions analyzed:    %zu\n", ctx->func_sig_count);
    fprintf(fp, ";   Leaf functions:      %zu\n", leaf_count);
    fprintf(fp, ";   Interrupt handlers:  %zu\n", interrupt_count);
    fprintf(fp, ";   Stack params:        %zu\n", stack_param_count);
    fprintf(fp, ";   Register params:     %zu\n", reg_param_count);
    fprintf(fp, ";\n");

    if (ctx->func_sig_count > 0) {
        fprintf(fp, "; Function Signatures:\n");
        fprintf(fp, ";   Entry     End       Conv       Return   Frame  Flags\n");
        fprintf(fp, ";   -------   -------   --------   ------   -----  -----\n");

        for (size_t i = 0; i < ctx->func_sig_count && i < 50; i++) {
            const func_signature_t *sig = &ctx->func_sigs[i];

            char flags[32];
            int fi = 0;
            if (sig->is_leaf) flags[fi++] = 'L';
            if (sig->is_jsl) flags[fi++] = 'J';
            if (sig->is_interrupt) flags[fi++] = 'I';
            if (sig->has_frame) flags[fi++] = 'F';
            flags[fi] = '\0';

            fprintf(fp, ";   $%06X   $%06X   %-8s   %-6s   %4d   %s\n",
                    sig->entry_addr, sig->end_addr,
                    param_conv_name(sig->param_conv),
                    return_conv_name(sig->return_conv),
                    sig->frame_size, flags);

            /* Print C prototype if confident */
            if (sig->confidence >= 70) {
                char proto[256];
                generate_func_prototype(sig, proto, sizeof(proto));
                fprintf(fp, ";     Proto: %s\n", proto);
            }
        }

        if (ctx->func_sig_count > 50) {
            fprintf(fp, ";   ... and %zu more functions\n",
                    ctx->func_sig_count - 50);
        }

        fprintf(fp, ";\n");
        fprintf(fp, "; Flags: L=Leaf, J=JSL/RTL, I=Interrupt, F=FrameSetup\n");
    }
}
