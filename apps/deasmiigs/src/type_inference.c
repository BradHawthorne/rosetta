/**
 * @file type_inference.c
 * @brief Type Inference Engine Module
 *
 * Infers types for memory locations and variables based on usage patterns.
 * Uses backward flow analysis combined with instruction semantics to determine:
 * - Data types (byte, word, long, pointer)
 * - Structural types (array, struct)
 * - Special types (string, handle, flag, counter)
 * - Type modifiers (signed, constant)
 *
 * Part of Sprint 1.2 Phase 2.5 modularization.
 */

#include "disasm_internal.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

/*===========================================================================
 * Type Name Lookup
 *===========================================================================*/

/**
 * Get human-readable name for inferred type
 */
const char* infer_type_name(infer_type_t type) {
    static const char *type_names[] = {
        "UNKNOWN", "BYTE", "WORD", "LONG", "PTR", "LPTR",
        "STRING", "PSTR", "ARRAY", "STRUCT", "FLAG", "COUNTER", "HANDLE", "TOOL"
    };
    uint8_t base_type = type & 0x3F;
    return base_type < 14 ? type_names[base_type] : "???";
}

/*===========================================================================
 * Context Management
 *===========================================================================*/

/**
 * Create type inference context
 */
type_ctx_t *type_infer_create(void) {
    type_ctx_t *ctx = calloc(1, sizeof(type_ctx_t));
    if (!ctx) return NULL;

    ctx->min_confidence = 50;
    ctx->infer_signedness = true;
    ctx->infer_names = true;

    return ctx;
}

/**
 * Free type inference context
 */
void type_infer_destroy(type_ctx_t *ctx) {
    if (ctx) free(ctx);
}

/**
 * Reset type inference context for reuse
 */
void type_infer_reset(type_ctx_t *ctx) {
    if (!ctx) return;

    memset(ctx->entries, 0, sizeof(ctx->entries));
    ctx->entry_count = 0;
    ctx->bytes_typed = 0;
    ctx->words_typed = 0;
    ctx->pointers_typed = 0;
    ctx->arrays_typed = 0;
    ctx->structs_typed = 0;
}

/*===========================================================================
 * Internal Helper Functions
 *===========================================================================*/

/**
 * Find or create type entry for address
 */
static type_entry_t *type_get_or_create(type_ctx_t *ctx, uint32_t addr) {
    /* Search existing entries */
    for (size_t i = 0; i < ctx->entry_count; i++) {
        if (ctx->entries[i].address == addr) {
            return &ctx->entries[i];
        }
    }

    /* Create new entry */
    if (ctx->entry_count >= TYPE_ENTRY_MAX) return NULL;

    type_entry_t *e = &ctx->entries[ctx->entry_count++];
    memset(e, 0, sizeof(*e));
    e->address = addr;
    e->type = ITYPE_UNKNOWN;
    e->confidence = 0;

    return e;
}

/**
 * Update type with new evidence
 * Sprint 1.2: Now tracks read/write counts and access patterns (merged from dtype2)
 */
static void type_update(type_entry_t *e, infer_type_t type, uint8_t confidence,
                        bool is_write, bool is_indexed, bool is_indirect) {
    /* Track read/write counts separately (merged from dtype2) */
    if (is_write) {
        e->write_count++;
    } else {
        e->read_count++;
    }

    /* Track access patterns (merged from dtype2) */
    if (is_indexed) e->is_indexed = true;
    if (is_indirect) e->is_indirect = true;

    /* If unknown, accept any type */
    if (e->type == ITYPE_UNKNOWN) {
        e->type = type;
        e->confidence = confidence;
        return;
    }

    /* Same type: increase confidence */
    if ((e->type & 0x3F) == (type & 0x3F)) {
        if (e->confidence < 100 - confidence/4) {
            e->confidence += confidence / 4;
        }
        /* Merge modifiers */
        e->type |= (type & 0xC0);
        return;
    }

    /* Conflicting type: choose higher confidence */
    if (confidence > e->confidence) {
        e->type = type;
        e->confidence = confidence;
    } else if (confidence == e->confidence) {
        /* Same confidence - prefer more specific type */
        if ((type & 0x3F) > (e->type & 0x3F)) {
            e->type = type;
        }
    }
}

/**
 * Infer type from instruction opcode and operand
 * Sprint 1.2: Now detects indirect access patterns (merged from dtype2)
 */
static void type_infer_from_insn(type_ctx_t *ctx, uint8_t opcode, uint32_t addr,
                                  uint8_t width, bool is_write, bool is_indirect) {
    type_entry_t *e = type_get_or_create(ctx, addr);
    if (!e) return;

    infer_type_t inferred = ITYPE_UNKNOWN;
    uint8_t conf = 50;

    /* Determine type from opcode */
    switch (opcode) {
        /* Byte operations - index increment/decrement */
        case 0xE8: case 0xC8: case 0xCA: case 0x88:  /* INX/INY/DEX/DEY */
            inferred = ITYPE_COUNTER;
            conf = 70;
            break;

        /* Compare operations often indicate flags */
        case 0xC9: case 0xC5: case 0xCD: case 0xDD:  /* CMP */
        case 0xE0: case 0xE4: case 0xEC:              /* CPX */
        case 0xC0: case 0xC4: case 0xCC:              /* CPY */
            if (width == 1) {
                inferred = ITYPE_FLAG;
                conf = 40;
            }
            break;

        /* Branch on sign suggests signed type */
        case 0x10: case 0x30:  /* BPL/BMI */
            inferred = ITYPE_BYTE | ITYPE_SIGNED;
            conf = 60;
            break;

        /* Pointer dereference patterns */
        case 0xB2:  /* LDA (dp) */
        case 0xA1: case 0xB1:  /* LDA (dp,X) / LDA (dp),Y */
            inferred = ITYPE_POINTER;
            conf = 80;
            break;

        case 0x07: case 0x17: case 0x27:  /* Long addressing */
            inferred = ITYPE_LONG_POINTER;
            conf = 85;
            break;

        default:
            /* Use width to determine basic type */
            if (width == 1) {
                inferred = ITYPE_BYTE;
                conf = 40;
            } else if (width == 2) {
                inferred = ITYPE_WORD;
                conf = 40;
            } else if (width == 3) {
                inferred = ITYPE_LONG;
                conf = 40;
            }
            break;
    }

    if (inferred != ITYPE_UNKNOWN) {
        type_update(e, inferred, conf, is_write, false, is_indirect);
    }
}

/**
 * Detect array access patterns
 * Sprint 1.2: Now marks is_indexed and tracks read/write (merged from dtype2)
 */
static void type_detect_array(type_ctx_t *ctx, uint32_t base_addr, uint32_t offset,
                               uint8_t element_size, bool is_write) {
    type_entry_t *e = type_get_or_create(ctx, base_addr);
    if (!e) return;

    (void)offset;  /* May be used for bounds calculation */

    /* Track read/write and mark as indexed (merged from dtype2) */
    if (is_write) {
        e->write_count++;
    } else {
        e->read_count++;
    }
    e->is_indexed = true;

    /* Array access detected */
    if (e->type == ITYPE_UNKNOWN || e->type == ITYPE_WORD) {
        e->type = ITYPE_ARRAY;
        e->element_size = element_size;
        e->confidence = 75;
        ctx->arrays_typed++;
    } else if (e->type == ITYPE_ARRAY) {
        /* Update element size if consistent */
        if (e->element_size == 0 || e->element_size == element_size) {
            e->element_size = element_size;
            if (e->confidence < 95) e->confidence += 5;
        }
    }
}

/**
 * Detect structure access patterns
 */
static void type_detect_struct(type_ctx_t *ctx, uint32_t base_addr,
                                uint32_t offsets[], size_t offset_count) {
    if (offset_count < 2) return;

    type_entry_t *e = type_get_or_create(ctx, base_addr);
    if (!e) return;

    /* Multiple different offsets suggest structure */
    e->type = ITYPE_STRUCT;

    /* Calculate structure size from max offset */
    uint32_t max_offset = 0;
    for (size_t i = 0; i < offset_count; i++) {
        if (offsets[i] > max_offset) max_offset = offsets[i];
    }
    e->struct_size = (uint16_t)(max_offset + 1);  /* Minimum size */
    e->confidence = (uint8_t)(60 + (offset_count > 4 ? 20 : offset_count * 5));
    ctx->structs_typed++;
}

/**
 * Generate suggested variable names based on type
 */
static void type_generate_names(type_ctx_t *ctx) {
    for (size_t i = 0; i < ctx->entry_count; i++) {
        type_entry_t *e = &ctx->entries[i];
        if (e->name[0]) continue;

        const char *prefix = "var";
        switch (e->type & 0x3F) {
            case ITYPE_BYTE: prefix = "byte"; break;
            case ITYPE_WORD: prefix = "word"; break;
            case ITYPE_LONG: prefix = "long"; break;
            case ITYPE_POINTER: prefix = "ptr"; break;
            case ITYPE_LONG_POINTER: prefix = "lptr"; break;
            case ITYPE_STRING: prefix = "str"; break;
            case ITYPE_PASCAL_STRING: prefix = "pstr"; break;
            case ITYPE_ARRAY: prefix = "arr"; break;
            case ITYPE_STRUCT: prefix = "struct"; break;
            case ITYPE_FLAG: prefix = "flag"; break;
            case ITYPE_COUNTER: prefix = "cnt"; break;
            case ITYPE_HANDLE: prefix = "hnd"; break;
        }
        snprintf(e->name, sizeof(e->name), "%s_%04X", prefix, e->address);
    }
}

/*===========================================================================
 * Main Analysis Entry Point
 *===========================================================================*/

/**
 * Analyze code for type inference
 */
void type_infer_analyze(type_ctx_t *ctx, const uint8_t *code, size_t size,
                         uint32_t base_addr) {
    if (!ctx || !code) return;
    (void)base_addr;  /* Reserved for future address-based type inference */

    size_t pos = 0;
    uint32_t prev_base = 0;
    uint32_t offsets[16];
    size_t offset_idx = 0;

    while (pos < size) {
        uint8_t opcode = code[pos];

        /* Determine instruction length and operand */
        size_t len = 1;
        uint32_t operand = 0;
        /* Parse addressing mode */
        switch (opcode) {
            /* Immediate byte */
            case 0xA9: case 0xA2: case 0xA0: case 0xC9: case 0xE0: case 0xC0:
            case 0x09: case 0x29: case 0x49: case 0x69: case 0xE9:
                len = 2;
                if (pos + 1 < size) operand = code[pos + 1];
                break;

            /* Zero page */
            case 0xA5: case 0x85: case 0xE5: case 0x45: case 0x05: case 0x25:
            case 0xC5: case 0xE4: case 0xC4: case 0x65: case 0x24:
            case 0x06: case 0x46: case 0x26: case 0x66: case 0xE6: case 0xC6:
                len = 2;
                if (pos + 1 < size) {
                    operand = code[pos + 1];
                    bool is_write = (opcode == 0x85 || opcode == 0x86 || opcode == 0x84);
                    type_infer_from_insn(ctx, opcode, operand, 1, is_write, false);
                }
                break;

            /* Zero page indexed */
            case 0xB5: case 0x95: case 0xF5: case 0x55: case 0x15: case 0x35:
            case 0xD5: case 0x75: case 0x16: case 0x56: case 0x36: case 0x76:
            case 0xF6: case 0xD6:
                len = 2;
                if (pos + 1 < size) {
                    operand = code[pos + 1];
                    bool is_write = (opcode == 0x95 || opcode == 0x94 || opcode == 0x96);
                    type_detect_array(ctx, operand, 0, 1, is_write);
                }
                break;

            /* Absolute */
            case 0xAD: case 0x8D: case 0xED: case 0x4D: case 0x0D: case 0x2D:
            case 0xCD: case 0xEC: case 0xCC: case 0x6D: case 0x2C:
            case 0x0E: case 0x4E: case 0x2E: case 0x6E: case 0xEE: case 0xCE:
                len = 3;
                if (pos + 2 < size) {
                    operand = code[pos + 1] | (code[pos + 2] << 8);
                    bool is_write = (opcode == 0x8D || opcode == 0x8E || opcode == 0x8C);
                    type_infer_from_insn(ctx, opcode, operand, 2, is_write, false);
                }
                break;

            /* Absolute indexed */
            case 0xBD: case 0x9D: case 0xFD: case 0x5D: case 0x1D: case 0x3D:
            case 0xDD: case 0x7D: case 0x1E: case 0x5E: case 0x3E: case 0x7E:
            case 0xFE: case 0xDE:
            case 0xB9: case 0x99: case 0xF9: case 0x59: case 0x19: case 0x39:
            case 0xD9: case 0x79:
                len = 3;
                if (pos + 2 < size) {
                    operand = code[pos + 1] | (code[pos + 2] << 8);
                    bool is_write = (opcode == 0x9D || opcode == 0x99);
                    type_detect_array(ctx, operand, 0, 1, is_write);
                }
                break;

            /* Indirect - these access pointers */
            case 0xA1: case 0x81: case 0xE1: case 0x41: case 0x01: case 0x21:
            case 0xC1: case 0x61:  /* (zp,X) */
            case 0xB1: case 0x91: case 0xF1: case 0x51: case 0x11: case 0x31:
            case 0xD1: case 0x71:  /* (zp),Y */
                len = 2;
                if (pos + 1 < size) {
                    operand = code[pos + 1];
                    bool is_write = (opcode == 0x81 || opcode == 0x91);
                    type_infer_from_insn(ctx, opcode, operand, 1, is_write, true);
                }
                break;

            /* Long addressing (65816) */
            case 0xAF: case 0x8F: case 0xEF: case 0x4F: case 0x0F: case 0x2F:
            case 0xCF: case 0x6F:  /* long absolute */
                len = 4;
                if (pos + 3 < size) {
                    operand = code[pos + 1] | (code[pos + 2] << 8) | (code[pos + 3] << 16);
                    bool is_write = (opcode == 0x8F);
                    type_infer_from_insn(ctx, opcode, operand, 3, is_write, false);
                }
                break;

            /* Branches */
            case 0x10: case 0x30: case 0x50: case 0x70:
            case 0x90: case 0xB0: case 0xD0: case 0xF0:
            case 0x80:  /* BRA */
                len = 2;
                break;

            /* Implied */
            case 0xE8: case 0xC8: case 0xCA: case 0x88:  /* INX/INY/DEX/DEY */
            case 0xAA: case 0x8A: case 0xA8: case 0x98:  /* TAX/TXA/TAY/TYA */
            case 0x9A: case 0xBA:  /* TXS/TSX */
            case 0x48: case 0x68: case 0x08: case 0x28:  /* PHA/PLA/PHP/PLP */
            case 0x18: case 0x38: case 0x58: case 0x78:  /* CLC/SEC/CLI/SEI */
            case 0xB8: case 0xD8: case 0xF8:  /* CLV/CLD/SED */
            case 0xEA: case 0x00: case 0x40: case 0x60:  /* NOP/BRK/RTI/RTS */
                len = 1;
                break;

            /* JSR/JMP absolute */
            case 0x20: case 0x4C:
                len = 3;
                break;

            /* JSL/JML long */
            case 0x22: case 0x5C:
                len = 4;
                break;

            default:
                len = 1;
                break;
        }

        /* Track base addresses for struct detection */
        if (operand > 0 && operand < 0x10000) {
            uint32_t base = operand & 0xFF00;
            uint32_t off = operand & 0x00FF;

            if (base == prev_base && offset_idx < 16) {
                offsets[offset_idx++] = off;
            } else {
                if (offset_idx >= 2) {
                    type_detect_struct(ctx, prev_base, offsets, offset_idx);
                }
                prev_base = base;
                offset_idx = 1;
                offsets[0] = off;
            }
        }

        pos += len;
    }

    /* Final struct check */
    if (offset_idx >= 2) {
        type_detect_struct(ctx, prev_base, offsets, offset_idx);
    }

    /* Generate suggested names */
    if (ctx->infer_names) {
        type_generate_names(ctx);
    }

    /* Update statistics */
    for (size_t i = 0; i < ctx->entry_count; i++) {
        switch (ctx->entries[i].type & 0x3F) {
            case ITYPE_BYTE: ctx->bytes_typed++; break;
            case ITYPE_WORD: ctx->words_typed++; break;
            case ITYPE_POINTER:
            case ITYPE_LONG_POINTER: ctx->pointers_typed++; break;
        }
    }
}

/*===========================================================================
 * Query Functions
 *===========================================================================*/

/**
 * Get type for address
 */
infer_type_t type_infer_get(const type_ctx_t *ctx, uint32_t addr) {
    if (!ctx) return ITYPE_UNKNOWN;

    for (size_t i = 0; i < ctx->entry_count; i++) {
        if (ctx->entries[i].address == addr) {
            return ctx->entries[i].type;
        }
    }
    return ITYPE_UNKNOWN;
}

/**
 * Get type entry for address
 */
const type_entry_t* type_infer_get_entry(const type_ctx_t *ctx, uint32_t addr) {
    if (!ctx) return NULL;

    for (size_t i = 0; i < ctx->entry_count; i++) {
        if (ctx->entries[i].address == addr) {
            return &ctx->entries[i];
        }
    }
    return NULL;
}

/**
 * Get confidence level for address
 */
uint8_t type_infer_get_confidence(const type_ctx_t *ctx, uint32_t addr) {
    const type_entry_t *e = type_infer_get_entry(ctx, addr);
    return e ? e->confidence : 0;
}

/**
 * Get suggested name for address
 */
const char* type_infer_get_name(const type_ctx_t *ctx, uint32_t addr) {
    const type_entry_t *e = type_infer_get_entry(ctx, addr);
    return (e && e->name[0]) ? e->name : NULL;
}

/**
 * Get statistics
 */
void type_infer_get_stats(const type_ctx_t *ctx, size_t *entries,
                          size_t *bytes, size_t *words, size_t *pointers,
                          size_t *arrays, size_t *structs) {
    if (!ctx) return;
    if (entries) *entries = ctx->entry_count;
    if (bytes) *bytes = ctx->bytes_typed;
    if (words) *words = ctx->words_typed;
    if (pointers) *pointers = ctx->pointers_typed;
    if (arrays) *arrays = ctx->arrays_typed;
    if (structs) *structs = ctx->structs_typed;
}

/*===========================================================================
 * Output/Reporting
 *===========================================================================*/

/**
 * Print type inference report
 */
void type_infer_print(const type_ctx_t *ctx, FILE *fp) {
    if (!ctx || !fp) return;

    fprintf(fp, "\n; ============================================================================\n");
    fprintf(fp, "; TYPE INFERENCE REPORT\n");
    fprintf(fp, "; ============================================================================\n");
    fprintf(fp, ";\n");
    fprintf(fp, "; Entries analyzed: %zu\n", ctx->entry_count);
    fprintf(fp, "; Bytes typed:      %zu\n", ctx->bytes_typed);
    fprintf(fp, "; Words typed:      %zu\n", ctx->words_typed);
    fprintf(fp, "; Pointers typed:   %zu\n", ctx->pointers_typed);
    fprintf(fp, "; Arrays typed:     %zu\n", ctx->arrays_typed);
    fprintf(fp, "; Structs typed:    %zu\n", ctx->structs_typed);
    fprintf(fp, ";\n");

    fprintf(fp, "; Inferred Types:\n");
    fprintf(fp, ";   Address   Type       Conf   R    W   Flags  Name\n");
    fprintf(fp, ";   -------   --------   ----   ---  --- -----  ----\n");

    for (size_t i = 0; i < ctx->entry_count; i++) {
        const type_entry_t *e = &ctx->entries[i];
        if (e->confidence < ctx->min_confidence) continue;

        const char *tname = infer_type_name(e->type);

        /* Build modifiers string */
        char modifiers[8];
        int mi = 0;
        if (e->type & ITYPE_SIGNED) modifiers[mi++] = 'S';
        if (e->type & ITYPE_CONST) modifiers[mi++] = 'C';
        modifiers[mi] = '\0';

        /* Build access flags string (merged from dtype2) */
        char flags[8];
        int fi = 0;
        if (e->is_indexed) flags[fi++] = 'I';
        if (e->is_indirect) flags[fi++] = 'P';
        flags[fi] = '\0';

        fprintf(fp, ";   $%06X   %-8s%s  %3d%%   %3u  %3u %-5s  %s",
                e->address, tname, modifiers,
                e->confidence, e->read_count, e->write_count, flags, e->name);

        if ((e->type & 0x3F) == ITYPE_ARRAY && e->element_size > 0) {
            fprintf(fp, " [elem=%u]", e->element_size);
        }
        if ((e->type & 0x3F) == ITYPE_STRUCT && e->struct_size > 0) {
            fprintf(fp, " {size=%u}", e->struct_size);
        }
        fprintf(fp, "\n");
    }
}
