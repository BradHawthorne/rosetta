/*
 * stack_frame.c - Stack Frame Reconstruction for deasmiigs
 *
 * Analyzes function prologues/epilogues to reconstruct stack frame
 * layout, including local variables, parameters, and saved registers.
 *
 * Part of Project Rosetta v2.0.0
 *
 * Phase 4: Added frame type classification and pattern detection APIs.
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
#include "deasm_bytes.h"
#include <lib65816.h>

/*===========================================================================
 * Phase 4: Frame Type Classification
 *===========================================================================*/

/**
 * Get human-readable name for frame type
 */
const char *frame_type_name(frame_type_t type) {
    switch (type) {
        case FRAME_NONE:        return "none";
        case FRAME_DP_STANDARD: return "dp_standard";
        case FRAME_DP_SIMPLE:   return "dp_simple";
        case FRAME_PUSH_ONLY:   return "push_only";
        case FRAME_CUSTOM:      return "custom";
        default:                return "unknown";
    }
}

/**
 * Initialize a frame_info_t structure
 */
void frame_init(frame_info_t *info) {
    if (!info) return;

    memset(info, 0, sizeof(frame_info_t));
    info->type = FRAME_NONE;
}

/**
 * Add a local variable to frame info
 */
bool frame_add_local(frame_info_t *info, int16_t offset, uint16_t size,
                     bool is_parameter) {
    if (!info) return false;
    if (info->local_count >= 32) return false;

    /* Check for duplicate */
    for (size_t i = 0; i < info->local_count; i++) {
        if (info->locals[i].offset == offset) {
            /* Update existing */
            info->locals[i].size = size;
            info->locals[i].is_parameter = is_parameter;
            return true;
        }
    }

    /* Add new local */
    info->locals[info->local_count].offset = offset;
    info->locals[info->local_count].size = size;
    info->locals[info->local_count].is_parameter = is_parameter;
    info->local_count++;

    return true;
}

/**
 * Detect stack frame setup pattern from raw bytes
 *
 * Detects these common patterns:
 * - FRAME_DP_STANDARD: PHD; TSC; SEC; SBC #n; TCS; TCD
 * - FRAME_DP_SIMPLE:   PHD; TSC; TCD (no locals)
 * - FRAME_PUSH_ONLY:   Just PHx register saves
 *
 * @param bytes Raw instruction bytes
 * @param len Number of bytes available
 * @param info Output frame info structure
 * @return Number of bytes consumed by prologue pattern (0 if no pattern)
 */
size_t frame_detect_setup(const uint8_t *bytes, size_t len, frame_info_t *info) {
    if (!bytes || !info || len == 0) return 0;

    frame_init(info);

    size_t offset = 0;
    bool has_phd = false;
    bool has_tsc = false;
    bool has_sec = false;
    bool has_sbc = false;
    bool has_tcs = false;
    bool has_tcd = false;
    bool has_push = false;
    uint16_t local_size = 0;

    /* Scan for prologue pattern */
    while (offset < len && offset < 20) {
        uint8_t op = bytes[offset];

        switch (op) {
            case 0x0B:  /* PHD */
                has_phd = true;
                info->saves_dp = true;
                offset++;
                break;

            case 0x8B:  /* PHB */
                info->saves_b = true;
                has_push = true;
                offset++;
                break;

            case 0x48:  /* PHA */
                info->saves_a = true;
                has_push = true;
                offset++;
                break;

            case 0xDA:  /* PHX */
                info->saves_x = true;
                has_push = true;
                offset++;
                break;

            case 0x5A:  /* PHY */
                info->saves_y = true;
                has_push = true;
                offset++;
                break;

            case 0x3B:  /* TSC */
                has_tsc = true;
                offset++;
                break;

            case 0x38:  /* SEC */
                has_sec = true;
                offset++;
                break;

            case 0xE9:  /* SBC immediate */
                if (offset + 2 < len) {
                    has_sbc = true;
                    local_size = bytes[offset + 1] | (bytes[offset + 2] << 8);
                    offset += 3;
                } else {
                    goto done;
                }
                break;

            case 0x1B:  /* TCS */
                has_tcs = true;
                offset++;
                break;

            case 0x5B:  /* TCD */
                has_tcd = true;
                info->uses_dp_relative = true;
                offset++;
                break;

            default:
                /* Non-prologue instruction - stop scanning */
                goto done;
        }
    }

done:
    /* Classify frame type based on what we found */
    if (has_phd && has_tsc && has_sec && has_sbc && has_tcs && has_tcd) {
        info->type = FRAME_DP_STANDARD;
        info->local_size = local_size;
        info->frame_size = local_size + 2;  /* +2 for saved DP */
    } else if (has_phd && has_tsc && has_tcd && !has_sbc) {
        info->type = FRAME_DP_SIMPLE;
        info->local_size = 0;
        info->frame_size = 2;  /* Just saved DP */
    } else if (has_push && !has_tcd) {
        info->type = FRAME_PUSH_ONLY;
        info->frame_size = 0;
        if (info->saves_a) info->frame_size += 2;
        if (info->saves_x) info->frame_size += 2;
        if (info->saves_y) info->frame_size += 2;
        if (info->saves_b) info->frame_size += 1;
        if (info->saves_dp) info->frame_size += 2;
    } else if (offset > 0) {
        info->type = FRAME_CUSTOM;
    }

    return offset;
}

/**
 * Check if bytes contain DP teardown pattern (PLD or TDC; TCS; PLD)
 */
bool frame_is_dp_teardown(const uint8_t *bytes, size_t len) {
    if (!bytes || len == 0) return false;

    /* Simple case: just PLD */
    if (bytes[0] == 0x2B) return true;  /* PLD */

    /* Standard teardown: TDC; (ADC #n;) TCS; PLD or just PLD */
    for (size_t i = 0; i < len && i < 10; i++) {
        if (bytes[i] == 0x2B) return true;  /* Found PLD */

        /* Skip expected teardown opcodes */
        switch (bytes[i]) {
            case 0x7B:  /* TDC */
            case 0x18:  /* CLC */
            case 0x69:  /* ADC immediate - skip 2 more bytes */
                if (bytes[i] == 0x69 && i + 2 < len) i += 2;
                break;
            case 0x1B:  /* TCS */
                break;
            case 0x68:  /* PLA */
            case 0xFA:  /* PLX */
            case 0x7A:  /* PLY */
            case 0xAB:  /* PLB */
                break;
            default:
                /* Unexpected opcode - not a standard teardown */
                return false;
        }
    }

    return false;
}

/**
 * Format a summary of frame info
 */
const char *frame_format_summary(const frame_info_t *info, char *buf, size_t buflen) {
    if (!info || !buf || buflen == 0) return NULL;

    int len = snprintf(buf, buflen, "%s frame: %u bytes",
                       frame_type_name(info->type), info->frame_size);

    if (info->local_size > 0 && len > 0 && (size_t)len < buflen) {
        len += snprintf(buf + len, buflen - len, ", %u locals", info->local_size);
    }

    /* Add saved registers */
    char saves[32] = "";
    size_t slen = 0;
    if (info->saves_dp) { saves[slen++] = 'D'; saves[slen++] = ' '; }
    if (info->saves_a) { saves[slen++] = 'A'; saves[slen++] = ' '; }
    if (info->saves_x) { saves[slen++] = 'X'; saves[slen++] = ' '; }
    if (info->saves_y) { saves[slen++] = 'Y'; saves[slen++] = ' '; }
    if (info->saves_b) { saves[slen++] = 'B'; saves[slen++] = ' '; }
    if (slen > 0) {
        saves[slen - 1] = '\0';  /* Remove trailing space */
        if (len > 0 && (size_t)len < buflen) {
            snprintf(buf + len, buflen - len, " (saves: %s)", saves);
        }
    }

    return buf;
}

/*===========================================================================
 * Frame Context Management
 *===========================================================================*/

/* Create frame analysis context */
frame_ctx_t *frame_create(disasm_instr_t *instrs, size_t count) {
    frame_ctx_t *ctx = calloc(1, sizeof(frame_ctx_t));
    if (!ctx) return NULL;

    ctx->frame_capacity = 64;
    ctx->frames = calloc(ctx->frame_capacity, sizeof(stack_frame_t));
    if (!ctx->frames) {
        free(ctx);
        return NULL;
    }

    ctx->instrs = instrs;
    ctx->instr_count = count;
    return ctx;
}

/* Destroy frame context */
void frame_destroy(frame_ctx_t *ctx) {
    if (!ctx) return;

    for (size_t i = 0; i < ctx->frame_count; i++) {
        for (size_t j = 0; j < ctx->frames[i].slot_count; j++) {
            free(ctx->frames[i].slots[j].name);
        }
        free(ctx->frames[i].slots);
    }
    free(ctx->frames);
    free(ctx);
}

/*===========================================================================
 * Stack Slot Management
 *===========================================================================*/

/* Add stack slot to frame */
static bool frame_add_slot(stack_frame_t *frame, int16_t offset, uint16_t size,
                           frame_slot_type_t type, const char *name, uint8_t reg) {
    if (!frame) return false;

    /* Check for existing slot at this offset */
    for (size_t i = 0; i < frame->slot_count; i++) {
        if (frame->slots[i].offset == offset) {
            /* Update existing */
            if (type != FRAME_SLOT_UNKNOWN) {
                frame->slots[i].type = type;
            }
            if (name && !frame->slots[i].name) {
                frame->slots[i].name = strdup(name);
            }
            frame->slots[i].access_count++;
            return true;
        }
    }

    /* Grow array if needed */
    if (frame->slot_count >= frame->slot_capacity) {
        size_t new_cap = frame->slot_capacity ? frame->slot_capacity * 2 : 16;
        frame_slot_t *new_slots = realloc(frame->slots, new_cap * sizeof(frame_slot_t));
        if (!new_slots) return false;
        frame->slots = new_slots;
        frame->slot_capacity = new_cap;
    }

    frame_slot_t *slot = &frame->slots[frame->slot_count];
    memset(slot, 0, sizeof(*slot));
    slot->offset = offset;
    slot->size = size;
    slot->type = type;
    slot->name = name ? strdup(name) : NULL;
    slot->reg = reg;
    slot->access_count = 1;

    frame->slot_count++;
    return true;
}

/*===========================================================================
 * Prologue/Epilogue Analysis
 *===========================================================================*/

/* Analyze function prologue */
static void frame_analyze_prologue(frame_ctx_t *ctx, stack_frame_t *frame, size_t start_idx) {
    if (!ctx || !frame || start_idx >= ctx->instr_count) return;

    int16_t sp_offset = 0;
    size_t prologue_len = 0;

    for (size_t i = start_idx; i < ctx->instr_count && prologue_len < 20; i++) {
        disasm_instr_t *instr = &ctx->instrs[i];
        uint8_t op = instr->bytes[0];

        /* PHD - save direct page (frame pointer) */
        if (op == 0x0B) {
            frame_add_slot(frame, sp_offset, 2, FRAME_SLOT_SAVED_REG, "saved_D", 'D');
            sp_offset -= 2;
            frame->uses_frame_ptr = true;
            prologue_len++;
        }
        /* PHB - save data bank */
        else if (op == 0x8B) {
            frame_add_slot(frame, sp_offset, 1, FRAME_SLOT_SAVED_REG, "saved_B", 'B');
            sp_offset -= 1;
            prologue_len++;
        }
        /* PHX - save X register */
        else if (op == 0xDA) {
            frame_add_slot(frame, sp_offset, 2, FRAME_SLOT_SAVED_REG, "saved_X", 'X');
            sp_offset -= 2;
            prologue_len++;
        }
        /* PHY - save Y register */
        else if (op == 0x5A) {
            frame_add_slot(frame, sp_offset, 2, FRAME_SLOT_SAVED_REG, "saved_Y", 'Y');
            sp_offset -= 2;
            prologue_len++;
        }
        /* PHA - save A register */
        else if (op == 0x48) {
            frame_add_slot(frame, sp_offset, 2, FRAME_SLOT_SAVED_REG, "saved_A", 'A');
            sp_offset -= 2;
            prologue_len++;
        }
        /* TCS - transfer C to stack (set stack pointer) */
        else if (op == 0x1B) {
            prologue_len++;
        }
        /* TSC - transfer stack to C (get frame base) */
        else if (op == 0x3B) {
            prologue_len++;
        }
        /* TCD - transfer C to direct (set frame pointer) */
        else if (op == 0x5B) {
            frame->uses_frame_ptr = true;
            prologue_len++;
        }
        /* SEC/SBC - often used to allocate stack space */
        else if (op == 0x38) {
            prologue_len++;
        }
        else if (op == 0xE9 || op == 0xE5) {  /* SBC immediate/dp */
            frame->local_size = (int16_t)instr->operand;
            sp_offset -= (int16_t)instr->operand;
            prologue_len++;
        }
        /* Other instructions end prologue */
        else if (op == 0x20 || op == 0x22 || op == 0x4C || op == 0x80) {
            break;  /* Call or branch - end of prologue */
        }
        else {
            break;  /* Non-prologue instruction */
        }
    }

    frame->prologue_size = (uint16_t)prologue_len;
    frame->saved_size = -sp_offset - frame->local_size;
    frame->frame_size = -sp_offset;
}

/*===========================================================================
 * Function Boundary Detection
 *===========================================================================*/

/* Find function boundaries */
static bool frame_find_function(frame_ctx_t *ctx, size_t start_idx, stack_frame_t *frame) {
    if (!ctx || !frame || start_idx >= ctx->instr_count) return false;

    frame->func_addr = ctx->instrs[start_idx].address;
    frame->is_leaf = true;

    /* Scan forward to find function end */
    for (size_t i = start_idx; i < ctx->instr_count; i++) {
        disasm_instr_t *instr = &ctx->instrs[i];

        /* RTS/RTL/RTI - end of function */
        if (instr->bytes[0] == 0x60 || instr->bytes[0] == 0x6B || instr->bytes[0] == 0x40) {
            frame->func_end = instr->address;
            return true;
        }

        /* JSR/JSL - not a leaf function */
        if (instr->bytes[0] == 0x20 || instr->bytes[0] == 0x22) {
            frame->is_leaf = false;
        }

        /* Track stack accesses */
        if (instr->bytes[0] == 0xA3 || instr->bytes[0] == 0x83) {  /* LDA/STA stack rel */
            int16_t offset = (int16_t)instr->operand;
            frame_add_slot(frame, offset, 2, FRAME_SLOT_UNKNOWN, NULL, 0);
        }
    }

    return false;  /* No RTS found */
}

/*===========================================================================
 * Main Analysis Entry Points
 *===========================================================================*/

/* Analyze all functions */
void frame_analyze(frame_ctx_t *ctx) {
    if (!ctx) return;

    /* Scan for function entry points */
    for (size_t i = 0; i < ctx->instr_count; i++) {
        disasm_instr_t *instr = &ctx->instrs[i];

        /* Look for common prologue patterns */
        bool is_prologue = false;

        /* PHD at start - frame pointer setup */
        if (instr->bytes[0] == 0x0B) {
            is_prologue = true;
        }
        /* TSC at start - getting stack pointer */
        else if (instr->bytes[0] == 0x3B) {
            is_prologue = true;
        }

        if (is_prologue) {
            /* Grow frames array if needed */
            if (ctx->frame_count >= ctx->frame_capacity) {
                size_t new_cap = ctx->frame_capacity * 2;
                stack_frame_t *new_frames = realloc(ctx->frames,
                                                     new_cap * sizeof(stack_frame_t));
                if (!new_frames) return;
                ctx->frames = new_frames;
                ctx->frame_capacity = new_cap;
            }

            stack_frame_t *frame = &ctx->frames[ctx->frame_count];
            memset(frame, 0, sizeof(*frame));

            if (frame_find_function(ctx, i, frame)) {
                frame_analyze_prologue(ctx, frame, i);
                ctx->frame_count++;
            }
        }
    }
}

/* Get frame statistics */
void frame_get_stats(const frame_ctx_t *ctx, size_t *frame_count,
                     size_t *total_locals, size_t *leaf_count) {
    if (!ctx) return;

    if (frame_count) *frame_count = ctx->frame_count;

    size_t locals = 0, leaves = 0;
    for (size_t i = 0; i < ctx->frame_count; i++) {
        locals += ctx->frames[i].local_size;
        if (ctx->frames[i].is_leaf) leaves++;
    }

    if (total_locals) *total_locals = locals;
    if (leaf_count) *leaf_count = leaves;
}

/*===========================================================================
 * Output Functions
 *===========================================================================*/

/* Print stack frame analysis */
void frame_print(const frame_ctx_t *ctx, FILE *fp) {
    if (!ctx || !fp) return;

    fprintf(fp, "; === Stack Frame Analysis ===\n");
    fprintf(fp, "; Functions analyzed: %zu\n\n", ctx->frame_count);

    const char *slot_types[] = {
        "UNKNOWN", "LOCAL", "PARAM", "SAVED_REG",
        "RETURN", "FRAME_PTR", "TEMP", "PADDING"
    };

    for (size_t i = 0; i < ctx->frame_count; i++) {
        stack_frame_t *frame = &ctx->frames[i];

        fprintf(fp, "; Function at $%06X - $%06X\n", frame->func_addr, frame->func_end);
        fprintf(fp, ";   Frame size: %d bytes\n", frame->frame_size);
        fprintf(fp, ";   Locals: %d, Params: %d, Saved: %d\n",
                frame->local_size, frame->param_size, frame->saved_size);
        fprintf(fp, ";   Uses frame pointer: %s\n", frame->uses_frame_ptr ? "yes" : "no");
        fprintf(fp, ";   Leaf function: %s\n", frame->is_leaf ? "yes" : "no");
        fprintf(fp, ";   Prologue: %u instrs, Epilogue: %u instrs\n\n",
                frame->prologue_size, frame->epilogue_size);

        if (frame->slot_count > 0) {
            fprintf(fp, ";   Stack slots:\n");
            fprintf(fp, ";   Offset  Size  Type       Name\n");
            fprintf(fp, ";   ------  ----  ---------  ----\n");

            for (size_t j = 0; j < frame->slot_count; j++) {
                frame_slot_t *slot = &frame->slots[j];
                fprintf(fp, ";   %+5d   %4u  %-9s  %s\n",
                        slot->offset, slot->size,
                        slot_types[slot->type],
                        slot->name ? slot->name : "(unnamed)");
            }
            fprintf(fp, "\n");
        }
    }
}

/*===========================================================================
 * Sprint 5.3: Stack Frame Reconstruction Pipeline
 *===========================================================================*/

/**
 * Detect stack-relative accesses in a function to identify local variables
 *
 * Looks for patterns like:
 *   LDA n,S / STA n,S  - Stack-relative addressing
 *   LDA (dp) / STA (dp) - Direct page indirect (when DP = frame)
 */
static void detect_local_variables(disasm_context_t *ctx, frame_info_t *frame,
                                   uint32_t func_start, uint32_t func_end) {
    if (!ctx || !frame || !ctx->data) return;

    size_t start_offset = func_start - ctx->base_address;
    size_t end_offset = func_end - ctx->base_address;

    if (start_offset >= ctx->data_size) return;
    if (end_offset > ctx->data_size) end_offset = ctx->data_size;

    /* Scan instructions for stack-relative accesses */
    size_t offset = start_offset;
    while (offset < end_offset) {
        uint8_t op = ctx->data[offset];

        /* Stack-relative addressing modes: LDA d,S (0xA3), STA d,S (0x83),
           LDA (d,S),Y (0xB3), STA (d,S),Y (0x93), etc. */
        if (op == 0xA3 || op == 0x83 ||     /* LDA/STA d,S */
            op == 0xB3 || op == 0x93 ||     /* LDA/STA (d,S),Y */
            op == 0x03 || op == 0x23 ||     /* ORA/AND d,S */
            op == 0x43 || op == 0x63 ||     /* EOR/ADC d,S */
            op == 0xC3 || op == 0xE3) {     /* CMP/SBC d,S */

            if (offset + 1 < end_offset) {
                int16_t stack_offset = (int16_t)ctx->data[offset + 1];

                /* Determine if this is a local or parameter based on offset */
                bool is_param = (stack_offset > frame->frame_size);

                /* Try to add to locals list */
                bool found = false;
                for (size_t i = 0; i < frame->local_count; i++) {
                    if (frame->locals[i].offset == stack_offset) {
                        frame->locals[i].access_count++;
                        found = true;
                        break;
                    }
                }

                if (!found && frame->local_count < 32) {
                    frame->locals[frame->local_count].offset = stack_offset;
                    frame->locals[frame->local_count].size = 2;  /* Assume word */
                    frame->locals[frame->local_count].is_parameter = is_param;
                    frame->locals[frame->local_count].access_count = 1;

                    /* Generate name */
                    if (is_param) {
                        snprintf(frame->locals[frame->local_count].name,
                                sizeof(frame->locals[0].name),
                                "param_%d", stack_offset);
                    } else {
                        snprintf(frame->locals[frame->local_count].name,
                                sizeof(frame->locals[0].name),
                                "local_%d", -stack_offset);
                    }
                    frame->local_count++;
                }
            }
            offset += 2;  /* opcode + offset */
        }
        /* Check for JSR/JSL to determine if leaf function */
        else if (op == 0x20 || op == 0x22) {
            frame->is_leaf = false;
            size_t need = (op == 0x20) ? 3u : 4u;
            if (!deasm_has_bytes(offset, need, ctx->data_size)) break; /* EXT-04 */
            offset += need;
        }
        /* Skip other instructions */
        else {
            const opcode_info_t *info = lib65816_get_opcode(op);
            if (info) {
                /* Estimate instruction size */
                int size = lib65816_get_operand_size(info->addr_mode, false, false, false);
                size_t need = 1 + (size_t)size;
                if (!deasm_has_bytes(offset, need, ctx->data_size)) break; /* EXT-04 */
                offset += need;
            } else {
                offset++;
            }
        }
    }
}

/**
 * Add a stack frame to the context
 */
static frame_info_t* add_stack_frame(disasm_context_t *ctx, uint32_t func_addr) {
    if (!ctx) return NULL;

    /* Grow array if needed */
    if (ctx->stack_frame_count >= ctx->stack_frame_capacity) {
        size_t new_cap = ctx->stack_frame_capacity ? ctx->stack_frame_capacity * 2 : 32;
        frame_info_t *new_frames = realloc(ctx->stack_frames,
                                           new_cap * sizeof(frame_info_t));
        if (!new_frames) return NULL;
        ctx->stack_frames = new_frames;
        ctx->stack_frame_capacity = new_cap;
    }

    frame_info_t *frame = &ctx->stack_frames[ctx->stack_frame_count++];
    memset(frame, 0, sizeof(frame_info_t));
    frame->func_addr = func_addr;
    frame->is_leaf = true;  /* Assume leaf until we find a call */

    return frame;
}

/**
 * Analyze all stack frames in the disassembly context
 *
 * Uses function entry points and analyzes prologue patterns
 * to reconstruct stack frame layout.
 */
void analyze_stack_frames(disasm_context_t *ctx) {
    if (!ctx || !ctx->data) return;

    /* Iterate over known function entry points */
    for (size_t i = 0; i < ctx->function_count; i++) {
        uint32_t func_addr = ctx->functions[i];
        size_t offset = func_addr - ctx->base_address;

        if (offset >= ctx->data_size) continue;

        /* Create new frame info */
        frame_info_t *frame = add_stack_frame(ctx, func_addr);
        if (!frame) continue;

        /* Detect prologue pattern */
        size_t prologue_len = frame_detect_setup(ctx->data + offset,
                                                  ctx->data_size - offset,
                                                  frame);
        (void)prologue_len;
        frame->func_addr = func_addr;

        /* Find function end (next RTS/RTL or next function) */
        uint32_t func_end = func_addr + 256;  /* Default max scan */

        /* Check if we have func_info for a better end address */
        for (size_t j = 0; j < ctx->func_info_count; j++) {
            if (ctx->func_info[j].entry == func_addr) {
                func_end = ctx->func_info[j].end;
                break;
            }
        }

        /* Scan for RTS/RTL if we don't have a better end */
        if (func_end == func_addr + 256) {
            for (size_t scan = offset; scan < ctx->data_size && scan < offset + 256; scan++) {
                uint8_t op = ctx->data[scan];
                if (op == 0x60 || op == 0x6B || op == 0x40) {  /* RTS/RTL/RTI */
                    if (scan > UINT32_MAX - ctx->base_address - 1) {
                        break;
                    }
                    func_end = ctx->base_address + (uint32_t)scan + 1;
                    break;
                }
            }
        }

        /* Detect local variables from stack-relative accesses */
        detect_local_variables(ctx, frame, func_addr, func_end);

        /* Count parameters (positive offsets beyond frame) */
        frame->param_size = 0;
        for (size_t j = 0; j < frame->local_count; j++) {
            if (frame->locals[j].is_parameter) {
                frame->param_size += frame->locals[j].size;
            }
        }
    }
}

/**
 * Get stack frame info for a specific function address
 */
frame_info_t* get_stack_frame(disasm_context_t *ctx, uint32_t func_addr) {
    if (!ctx || !ctx->stack_frames) return NULL;

    for (size_t i = 0; i < ctx->stack_frame_count; i++) {
        if (ctx->stack_frames[i].func_addr == func_addr) {
            return &ctx->stack_frames[i];
        }
    }
    return NULL;
}

/**
 * Generate a brief comment describing the stack frame
 *
 * Format: "; Frame: type, N bytes locals, M bytes params [saves: D X Y]"
 */
int generate_frame_comment(const frame_info_t *frame, char *buf, size_t buf_size) {
    if (!frame || !buf || buf_size == 0) return 0;

    char *p = buf;
    char *end = buf + buf_size;
    int written;

    /* Skip trivial frames */
    if (frame->type == FRAME_NONE && frame->local_count == 0) {
        return 0;
    }

    written = snprintf(p, end - p, "; Frame: %s", frame_type_name(frame->type));
    if (written <= 0 || p + written >= end) return 0;
    p += written;

    if (frame->local_size > 0) {
        written = snprintf(p, end - p, ", %u bytes locals", frame->local_size);
        if (written > 0 && p + written < end) p += written;
    }

    if (frame->param_size > 0) {
        written = snprintf(p, end - p, ", %u bytes params", frame->param_size);
        if (written > 0 && p + written < end) p += written;
    }

    /* Add saved registers */
    bool has_saves = frame->saves_dp || frame->saves_a || frame->saves_x ||
                     frame->saves_y || frame->saves_b;
    if (has_saves) {
        written = snprintf(p, end - p, " [saves:");
        if (written > 0 && p + written < end) p += written;

        if (frame->saves_dp) {
            written = snprintf(p, end - p, " D");
            if (written > 0 && p + written < end) p += written;
        }
        if (frame->saves_a) {
            written = snprintf(p, end - p, " A");
            if (written > 0 && p + written < end) p += written;
        }
        if (frame->saves_x) {
            written = snprintf(p, end - p, " X");
            if (written > 0 && p + written < end) p += written;
        }
        if (frame->saves_y) {
            written = snprintf(p, end - p, " Y");
            if (written > 0 && p + written < end) p += written;
        }
        if (frame->saves_b) {
            written = snprintf(p, end - p, " B");
            if (written > 0 && p + written < end) p += written;
        }

        written = snprintf(p, end - p, "]");
        if (written > 0 && p + written < end) p += written;
    }

    if (frame->is_leaf) {
        written = snprintf(p, end - p, " (leaf)");
        if (written > 0 && p + written < end) p += written;
    }

    return (int)(p - buf);
}

/**
 * Print all analyzed stack frames
 */
void print_stack_frames(disasm_context_t *ctx, FILE *fp) {
    if (!ctx || !fp) return;

    if (ctx->stack_frame_count == 0) {
        fprintf(fp, "; No stack frames analyzed\n");
        return;
    }

    fprintf(fp, "\n; === Stack Frame Analysis ===\n");
    fprintf(fp, "; Functions with frames: %zu\n\n", ctx->stack_frame_count);

    for (size_t i = 0; i < ctx->stack_frame_count; i++) {
        const frame_info_t *frame = &ctx->stack_frames[i];

        fprintf(fp, "; Function $%06X: %s\n", frame->func_addr,
                frame_type_name(frame->type));
        fprintf(fp, ";   Frame: %u bytes, Locals: %u, Params: %u\n",
                frame->frame_size, frame->local_size, frame->param_size);
        fprintf(fp, ";   Leaf: %s, DP-relative: %s\n",
                frame->is_leaf ? "yes" : "no",
                frame->uses_dp_relative ? "yes" : "no");

        /* Print saved registers */
        if (frame->saves_dp || frame->saves_a || frame->saves_x ||
            frame->saves_y || frame->saves_b) {
            fprintf(fp, ";   Saves:");
            if (frame->saves_dp) fprintf(fp, " D");
            if (frame->saves_a) fprintf(fp, " A");
            if (frame->saves_x) fprintf(fp, " X");
            if (frame->saves_y) fprintf(fp, " Y");
            if (frame->saves_b) fprintf(fp, " B");
            fprintf(fp, "\n");
        }

        /* Print locals and parameters */
        if (frame->local_count > 0) {
            fprintf(fp, ";   Stack slots:\n");
            for (size_t j = 0; j < frame->local_count; j++) {
                fprintf(fp, ";     %+4d: %s (%u bytes, %u accesses)\n",
                        frame->locals[j].offset,
                        frame->locals[j].name,
                        frame->locals[j].size,
                        frame->locals[j].access_count);
            }
        }
        fprintf(fp, "\n");
    }
}
