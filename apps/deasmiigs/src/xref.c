/*
 * xref.c - Cross-Reference Generation (disasm-specific)
 *
 * Part of Project Rosetta v2.0.0
 * Apple IIgs 65816 Disassembler
 *
 * Generates cross-references showing:
 * - Where each address is referenced from
 * - What type of reference (call, jump, branch, data)
 * - Forward and backward reference tracking
 *
 * Note: Uses disasm_ prefix to avoid conflicts with lib65816's OMF xref types
 */

#include "disasm_internal.h"
#include <stdlib.h>
#include <string.h>

/*===========================================================================
 * Type Name Conversion
 *===========================================================================*/

/**
 * Get human-readable name for cross-reference type
 */
const char* disasm_xref_type_name(disasm_xref_type_t type) {
    switch (type) {
        case DISASM_XREF_CALL:       return "CALL";
        case DISASM_XREF_JUMP:       return "JUMP";
        case DISASM_XREF_BRANCH:     return "BRANCH";
        case DISASM_XREF_DATA_READ:  return "READ";
        case DISASM_XREF_DATA_WRITE: return "WRITE";
        case DISASM_XREF_INDIRECT:   return "INDIRECT";
        case DISASM_XREF_TABLE:      return "TABLE";
        case DISASM_XREF_OFFSET:     return "OFFSET";
        default:                     return "UNKNOWN";
    }
}

/*===========================================================================
 * Context Management
 *===========================================================================*/

/**
 * Create cross-reference context
 */
disasm_xref_ctx_t* disasm_xref_create(void) {
    disasm_xref_ctx_t *ctx = calloc(1, sizeof(disasm_xref_ctx_t));
    if (!ctx) return NULL;

    ctx->capacity = 512;
    ctx->refs = calloc(ctx->capacity, sizeof(disasm_xref_entry_t));
    if (!ctx->refs) {
        free(ctx);
        return NULL;
    }

    return ctx;
}

/**
 * Destroy cross-reference context
 */
void disasm_xref_destroy(disasm_xref_ctx_t *ctx) {
    if (!ctx) return;
    free(ctx->refs);
    free(ctx);
}

/**
 * Reset cross-reference context for reuse
 */
void disasm_xref_reset(disasm_xref_ctx_t *ctx) {
    if (!ctx) return;

    ctx->ref_count = 0;
    ctx->call_refs = 0;
    ctx->jump_refs = 0;
    ctx->branch_refs = 0;
    ctx->data_refs = 0;

    if (ctx->refs) {
        memset(ctx->refs, 0, ctx->capacity * sizeof(disasm_xref_entry_t));
    }
}

/*===========================================================================
 * Cross-Reference Addition
 *===========================================================================*/

/**
 * Add a cross-reference
 */
bool disasm_xref_add(disasm_xref_ctx_t *ctx, uint32_t from, uint32_t to,
                     disasm_xref_type_t type, uint8_t opcode) {
    if (!ctx) return false;

    /* Grow array if needed */
    if (ctx->ref_count >= ctx->capacity) {
        size_t new_cap = ctx->capacity * 2;
        disasm_xref_entry_t *new_refs = realloc(ctx->refs, new_cap * sizeof(disasm_xref_entry_t));
        if (!new_refs) return false;
        ctx->refs = new_refs;
        ctx->capacity = new_cap;
    }

    disasm_xref_entry_t *ref = &ctx->refs[ctx->ref_count++];
    ref->from_addr = from;
    ref->to_addr = to;
    ref->type = type;
    ref->opcode = opcode;

    /* Update statistics */
    switch (type) {
        case DISASM_XREF_CALL:
            ctx->call_refs++;
            break;
        case DISASM_XREF_JUMP:
            ctx->jump_refs++;
            break;
        case DISASM_XREF_BRANCH:
            ctx->branch_refs++;
            break;
        case DISASM_XREF_DATA_READ:
        case DISASM_XREF_DATA_WRITE:
            ctx->data_refs++;
            break;
        default:
            break;
    }

    return true;
}

/*===========================================================================
 * Code Analysis
 *===========================================================================*/

/**
 * Analyze code for cross-references
 */
void disasm_xref_analyze(disasm_xref_ctx_t *ctx, const uint8_t *code,
                         size_t code_size, uint32_t base_addr) {
    if (!ctx || !code) return;

    size_t offset = 0;
    while (offset < code_size) {
        uint8_t opcode = code[offset];
        uint32_t from_addr = base_addr + (uint32_t)offset;
        uint32_t to_addr = 0;
        disasm_xref_type_t type = DISASM_XREF_JUMP;
        bool has_xref = false;

        switch (opcode) {
            /* Absolute calls */
            case 0x20:  /* JSR abs */
                if (offset + 2 < code_size) {
                    to_addr = (base_addr & 0xFF0000) |
                              (code[offset + 1] | ((uint32_t)code[offset + 2] << 8));
                    type = DISASM_XREF_CALL;
                    has_xref = true;
                }
                break;

            case 0x22:  /* JSL long */
                if (offset + 3 < code_size) {
                    to_addr = code[offset + 1] |
                              ((uint32_t)code[offset + 2] << 8) |
                              ((uint32_t)code[offset + 3] << 16);
                    type = DISASM_XREF_CALL;
                    has_xref = true;
                }
                break;

            /* Absolute jumps */
            case 0x4C:  /* JMP abs */
                if (offset + 2 < code_size) {
                    to_addr = (base_addr & 0xFF0000) |
                              (code[offset + 1] | ((uint32_t)code[offset + 2] << 8));
                    type = DISASM_XREF_JUMP;
                    has_xref = true;
                }
                break;

            case 0x5C:  /* JML long */
                if (offset + 3 < code_size) {
                    to_addr = code[offset + 1] |
                              ((uint32_t)code[offset + 2] << 8) |
                              ((uint32_t)code[offset + 3] << 16);
                    type = DISASM_XREF_JUMP;
                    has_xref = true;
                }
                break;

            /* Conditional branches */
            case 0x10: case 0x30: case 0x50: case 0x70:  /* BPL, BMI, BVC, BVS */
            case 0x90: case 0xB0: case 0xD0: case 0xF0:  /* BCC, BCS, BNE, BEQ */
            case 0x80:  /* BRA */
                if (offset + 1 < code_size) {
                    int8_t rel = (int8_t)code[offset + 1];
                    to_addr = from_addr + 2 + rel;
                    type = DISASM_XREF_BRANCH;
                    has_xref = true;
                }
                break;

            case 0x82:  /* BRL (16-bit relative) */
                if (offset + 2 < code_size) {
                    int16_t rel = (int16_t)(code[offset + 1] | (code[offset + 2] << 8));
                    to_addr = from_addr + 3 + rel;
                    type = DISASM_XREF_BRANCH;
                    has_xref = true;
                }
                break;

            /* Data reads (absolute) */
            case 0xAD: case 0xAE: case 0xAC:  /* LDA/LDX/LDY abs */
                if (offset + 2 < code_size) {
                    to_addr = (base_addr & 0xFF0000) |
                              (code[offset + 1] | ((uint32_t)code[offset + 2] << 8));
                    type = DISASM_XREF_DATA_READ;
                    has_xref = true;
                }
                break;

            /* Data writes (absolute) */
            case 0x8D: case 0x8E: case 0x8C:  /* STA/STX/STY abs */
            /* Indexed absolute writes — base address is the destination
             * region (screen, table, buffer).  Generating xrefs lets the
             * heuristic layer classify these functions as text-screen
             * writers (CLRSCRN-style), HGR painters, etc. */
            case 0x9D: case 0x99:              /* STA abs,X / STA abs,Y */
            case 0x9C: case 0x9E:              /* STZ abs / STZ abs,X */
                if (offset + 2 < code_size) {
                    to_addr = (base_addr & 0xFF0000) |
                              (code[offset + 1] | ((uint32_t)code[offset + 2] << 8));
                    type = DISASM_XREF_DATA_WRITE;
                    has_xref = true;
                }
                break;

            /* Indexed absolute reads — base-address destination for
             * lookups.  Helps classify jump tables, data tables. */
            case 0xBD: case 0xB9:              /* LDA abs,X / LDA abs,Y */
            case 0xBE: case 0xBC:              /* LDX abs,Y / LDY abs,X */
                if (offset + 2 < code_size) {
                    to_addr = (base_addr & 0xFF0000) |
                              (code[offset + 1] | ((uint32_t)code[offset + 2] << 8));
                    type = DISASM_XREF_DATA_READ;
                    has_xref = true;
                }
                break;

            /* Long data access */
            case 0xAF:  /* LDA long */
                if (offset + 3 < code_size) {
                    to_addr = code[offset + 1] |
                              ((uint32_t)code[offset + 2] << 8) |
                              ((uint32_t)code[offset + 3] << 16);
                    type = DISASM_XREF_DATA_READ;
                    has_xref = true;
                }
                break;

            /* JSR (abs,X) — indexed-indirect call through a jump table.
             * The real target is read from [operand+X] at runtime; record the
             * table base (banked) as a CALL xref so the table is classified. */
            case 0xFC:
                if (offset + 2 < code_size) {
                    to_addr = (base_addr & 0xFF0000) |
                              (code[offset + 1] | ((uint32_t)code[offset + 2] << 8));
                    type = DISASM_XREF_CALL;
                    has_xref = true;
                }
                break;

            case 0x8F:  /* STA long */
                if (offset + 3 < code_size) {
                    to_addr = code[offset + 1] |
                              ((uint32_t)code[offset + 2] << 8) |
                              ((uint32_t)code[offset + 3] << 16);
                    type = DISASM_XREF_DATA_WRITE;
                    has_xref = true;
                }
                break;

            /* 65816 24-bit indexed long addressing.  Paired with the
             * existing 0xAF / 0x8F plain-long handlers.  Without these,
             * per-function xref analysis missed every LDA >addr,X /
             * STA >addr,X access into bank-$E1 toolbox tables etc. */
            case 0xBF:  /* LDA long,X */
                if (offset + 3 < code_size) {
                    to_addr = code[offset + 1] |
                              ((uint32_t)code[offset + 2] << 8) |
                              ((uint32_t)code[offset + 3] << 16);
                    type = DISASM_XREF_DATA_READ;
                    has_xref = true;
                }
                break;

            case 0x9F:  /* STA long,X */
                if (offset + 3 < code_size) {
                    to_addr = code[offset + 1] |
                              ((uint32_t)code[offset + 2] << 8) |
                              ((uint32_t)code[offset + 3] << 16);
                    type = DISASM_XREF_DATA_WRITE;
                    has_xref = true;
                }
                break;

            /* Indirect jumps - mark as indirect reference */
            case 0x6C:  /* JMP (abs) */
            case 0x7C:  /* JMP (abs,X) */
                if (offset + 2 < code_size) {
                    to_addr = (base_addr & 0xFF0000) |
                              (code[offset + 1] | ((uint32_t)code[offset + 2] << 8));
                    type = DISASM_XREF_INDIRECT;
                    has_xref = true;
                }
                break;

            case 0xDC:  /* JML [abs] */
                if (offset + 2 < code_size) {
                    to_addr = (base_addr & 0xFF0000) |
                              (code[offset + 1] | ((uint32_t)code[offset + 2] << 8));
                    type = DISASM_XREF_INDIRECT;
                    has_xref = true;
                }
                break;
        }

        /* Ledger DSM-89.  Everything above read the operand as a flat image
         * address.  In OMF input it is segment-relative, and only the object
         * knows the target; ask the resolver the disassembler installed, and
         * make no in-image reference for an operand no record covers. */
        if (has_xref && ctx->resolve && type != DISASM_XREF_BRANCH) {
            int osz = (opcode == 0x22 || opcode == 0x5C || opcode == 0xAF ||
                       opcode == 0x8F || opcode == 0xBF || opcode == 0x9F) ? 3 : 2;
            bool is_constant = false;
            uint32_t r = ctx->resolve(ctx->resolve_user, from_addr + 1, osz,
                                      to_addr, &is_constant);
            if (is_constant) has_xref = false;
            else to_addr = r;
        }

        if (has_xref) {
            disasm_xref_add(ctx, from_addr, to_addr, type, opcode);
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
 * Get cross-references to a specific address (who references this?)
 */
size_t disasm_xref_get_refs_to(const disasm_xref_ctx_t *ctx, uint32_t addr,
                               disasm_xref_entry_t *out, size_t max_out) {
    if (!ctx || !out || max_out == 0) return 0;

    size_t count = 0;
    for (size_t i = 0; i < ctx->ref_count && count < max_out; i++) {
        if (ctx->refs[i].to_addr == addr) {
            out[count++] = ctx->refs[i];
        }
    }
    return count;
}

/**
 * Get cross-references from a specific address (what does this reference?)
 */
size_t disasm_xref_get_refs_from(const disasm_xref_ctx_t *ctx, uint32_t addr,
                                 disasm_xref_entry_t *out, size_t max_out) {
    if (!ctx || !out || max_out == 0) return 0;

    size_t count = 0;
    for (size_t i = 0; i < ctx->ref_count && count < max_out; i++) {
        if (ctx->refs[i].from_addr == addr) {
            out[count++] = ctx->refs[i];
        }
    }
    return count;
}

/**
 * Count references to a specific address
 */
size_t disasm_xref_count_refs_to(const disasm_xref_ctx_t *ctx, uint32_t addr) {
    if (!ctx) return 0;

    size_t count = 0;
    for (size_t i = 0; i < ctx->ref_count; i++) {
        if (ctx->refs[i].to_addr == addr) {
            count++;
        }
    }
    return count;
}

/**
 * Check if an address has any references to it
 */
bool disasm_xref_has_refs_to(const disasm_xref_ctx_t *ctx, uint32_t addr) {
    if (!ctx) return false;

    for (size_t i = 0; i < ctx->ref_count; i++) {
        if (ctx->refs[i].to_addr == addr) {
            return true;
        }
    }
    return false;
}

/**
 * Get all unique target addresses (addresses that are referenced)
 */
size_t disasm_xref_get_targets(const disasm_xref_ctx_t *ctx, uint32_t *out, size_t max_out) {
    if (!ctx || !out || max_out == 0) return 0;

    size_t count = 0;
    for (size_t i = 0; i < ctx->ref_count && count < max_out; i++) {
        uint32_t target = ctx->refs[i].to_addr;

        /* Check if already in output */
        bool found = false;
        for (size_t j = 0; j < count; j++) {
            if (out[j] == target) {
                found = true;
                break;
            }
        }

        if (!found) {
            out[count++] = target;
        }
    }
    return count;
}

/*===========================================================================
 * Statistics and Reporting
 *===========================================================================*/

/**
 * Get cross-reference statistics
 */
void disasm_xref_get_stats(const disasm_xref_ctx_t *ctx, size_t *total, size_t *calls,
                           size_t *jumps, size_t *branches, size_t *data) {
    if (!ctx) {
        if (total) *total = 0;
        if (calls) *calls = 0;
        if (jumps) *jumps = 0;
        if (branches) *branches = 0;
        if (data) *data = 0;
        return;
    }

    if (total) *total = ctx->ref_count;
    if (calls) *calls = ctx->call_refs;
    if (jumps) *jumps = ctx->jump_refs;
    if (branches) *branches = ctx->branch_refs;
    if (data) *data = ctx->data_refs;
}

/**
 * Comparison function for sorting by target address
 */
static int disasm_xref_cmp_to(const void *a, const void *b) {
    const disasm_xref_entry_t *xa = a;
    const disasm_xref_entry_t *xb = b;
    if (xa->to_addr < xb->to_addr) return -1;
    if (xa->to_addr > xb->to_addr) return 1;
    return 0;
}

/**
 * Comparison function for sorting by source address
 */
static int disasm_xref_cmp_from(const void *a, const void *b) {
    const disasm_xref_entry_t *xa = a;
    const disasm_xref_entry_t *xb = b;
    if (xa->from_addr < xb->from_addr) return -1;
    if (xa->from_addr > xb->from_addr) return 1;
    return 0;
}

/**
 * Sort references by target address
 */
void disasm_xref_sort_by_target(disasm_xref_ctx_t *ctx) {
    if (!ctx || ctx->ref_count < 2) return;
    qsort(ctx->refs, ctx->ref_count, sizeof(disasm_xref_entry_t), disasm_xref_cmp_to);
}

/**
 * Sort references by source address
 */
void disasm_xref_sort_by_source(disasm_xref_ctx_t *ctx) {
    if (!ctx || ctx->ref_count < 2) return;
    qsort(ctx->refs, ctx->ref_count, sizeof(disasm_xref_entry_t), disasm_xref_cmp_from);
}

/**
 * Print cross-reference report
 */
void disasm_xref_print(disasm_xref_ctx_t *ctx, FILE *fp) {
    if (!ctx || !fp) return;

    fprintf(fp, "\n; Cross-Reference Report\n");
    fprintf(fp, "; ======================\n");
    fprintf(fp, "; Total references: %zu\n", ctx->ref_count);
    fprintf(fp, ";   Calls: %zu  Jumps: %zu  Branches: %zu  Data: %zu\n",
            ctx->call_refs, ctx->jump_refs, ctx->branch_refs, ctx->data_refs);
    fprintf(fp, ";\n");

    if (ctx->ref_count == 0) return;

    /* Sort by target for grouped display */
    disasm_xref_sort_by_target(ctx);

    fprintf(fp, "; Target Address  Type     From Address\n");
    fprintf(fp, "; -------------- -------- --------------\n");

    uint32_t last_target = 0xFFFFFFFF;
    size_t display_count = 0;
    const size_t max_display = 100;

    for (size_t i = 0; i < ctx->ref_count && display_count < max_display; i++) {
        const disasm_xref_entry_t *ref = &ctx->refs[i];

        if (ref->to_addr != last_target) {
            if (last_target != 0xFFFFFFFF) {
                fprintf(fp, ";\n");
            }
            last_target = ref->to_addr;
        }

        fprintf(fp, "; $%06X         %-7s  $%06X\n",
                ref->to_addr, disasm_xref_type_name(ref->type), ref->from_addr);
        display_count++;
    }

    if (ctx->ref_count > max_display) {
        fprintf(fp, ";\n; ... and %zu more references\n", ctx->ref_count - max_display);
    }
}

/*===========================================================================
 * Legacy Compatibility Functions
 *===========================================================================*/

/**
 * Simple xref lookup - get addresses that reference target
 * (Compatible with original get_xrefs_to signature)
 */
size_t disasm_xref_get_addrs_to(const disasm_xref_ctx_t *ctx, uint32_t target,
                                uint32_t *results, size_t max_results) {
    if (!ctx || !results || max_results == 0) return 0;

    size_t count = 0;
    for (size_t i = 0; i < ctx->ref_count && count < max_results; i++) {
        if (ctx->refs[i].to_addr == target) {
            results[count++] = ctx->refs[i].from_addr;
        }
    }
    return count;
}

/*===========================================================================
 * Sprint 3.5: Cross-Reference Export Functions
 *===========================================================================*/

/**
 * Helper to escape a string for JSON
 */
static void json_escape_string(FILE *fp, const char *str) {
    if (!str) {
        fprintf(fp, "null");
        return;
    }
    fputc('"', fp);
    while (*str) {
        switch (*str) {
            case '"':  fprintf(fp, "\\\""); break;
            case '\\': fprintf(fp, "\\\\"); break;
            case '\b': fprintf(fp, "\\b"); break;
            case '\f': fprintf(fp, "\\f"); break;
            case '\n': fprintf(fp, "\\n"); break;
            case '\r': fprintf(fp, "\\r"); break;
            case '\t': fprintf(fp, "\\t"); break;
            default:
                if ((unsigned char)*str < 0x20) {
                    fprintf(fp, "\\u%04x", (unsigned char)*str);
                } else {
                    fputc(*str, fp);
                }
        }
        str++;
    }
    fputc('"', fp);
}

/**
 * Export cross-references to JSON file
 */
bool disasm_xref_export_json(disasm_xref_ctx_t *ctx, const char *filename,
                             const char *input_file) {
    if (!ctx || !filename) return false;

    FILE *fp = fopen(filename, "w");
    if (!fp) {
        fprintf(stderr, "Error: Cannot open JSON file '%s' for writing\n", filename);
        return false;
    }

    /* Sort by target for organized output */
    disasm_xref_sort_by_target(ctx);

    fprintf(fp, "{\n");
    fprintf(fp, "  \"version\": \"1.0\",\n");
    fprintf(fp, "  \"generator\": \"DeAsmIIgs\",\n");
    fprintf(fp, "  \"input_file\": ");
    json_escape_string(fp, input_file);
    fprintf(fp, ",\n");

    /* Statistics */
    fprintf(fp, "  \"statistics\": {\n");
    fprintf(fp, "    \"total_refs\": %zu,\n", ctx->ref_count);
    fprintf(fp, "    \"call_refs\": %zu,\n", ctx->call_refs);
    fprintf(fp, "    \"jump_refs\": %zu,\n", ctx->jump_refs);
    fprintf(fp, "    \"branch_refs\": %zu,\n", ctx->branch_refs);
    fprintf(fp, "    \"data_refs\": %zu\n", ctx->data_refs);
    fprintf(fp, "  },\n");

    /* References array */
    fprintf(fp, "  \"references\": [\n");
    for (size_t i = 0; i < ctx->ref_count; i++) {
        const disasm_xref_entry_t *ref = &ctx->refs[i];
        fprintf(fp, "    {\n");
        fprintf(fp, "      \"from\": \"0x%06X\",\n", ref->from_addr);
        fprintf(fp, "      \"to\": \"0x%06X\",\n", ref->to_addr);
        fprintf(fp, "      \"type\": \"%s\",\n", disasm_xref_type_name(ref->type));
        fprintf(fp, "      \"opcode\": \"0x%02X\"\n", ref->opcode);
        fprintf(fp, "    }%s\n", (i < ctx->ref_count - 1) ? "," : "");
    }
    fprintf(fp, "  ],\n");

    /* Targets summary - group references by target address */
    fprintf(fp, "  \"targets\": {\n");
    uint32_t last_target = 0xFFFFFFFF;
    bool first_target = true;
    bool in_target = false;
    bool first_ref = true;

    for (size_t i = 0; i < ctx->ref_count; i++) {
        const disasm_xref_entry_t *ref = &ctx->refs[i];

        if (ref->to_addr != last_target) {
            /* Close previous target */
            if (in_target) {
                fprintf(fp, "\n      ]\n    }");
            }
            if (!first_target) {
                fprintf(fp, ",");
            }
            fprintf(fp, "\n    \"0x%06X\": {\n", ref->to_addr);
            fprintf(fp, "      \"ref_count\": %zu,\n",
                    disasm_xref_count_refs_to(ctx, ref->to_addr));
            fprintf(fp, "      \"sources\": [\n");
            last_target = ref->to_addr;
            first_target = false;
            in_target = true;
            first_ref = true;
        }

        if (!first_ref) {
            fprintf(fp, ",\n");
        }
        fprintf(fp, "        \"0x%06X\"", ref->from_addr);
        first_ref = false;
    }

    if (in_target) {
        fprintf(fp, "\n      ]\n    }\n");
    }
    fprintf(fp, "  }\n");

    fprintf(fp, "}\n");
    fclose(fp);

    printf("Exported %zu cross-references to %s\n", ctx->ref_count, filename);
    return true;
}

/**
 * Export cross-references to HTML file
 */
bool disasm_xref_export_html(disasm_xref_ctx_t *ctx, const char *filename,
                             const char *input_file) {
    if (!ctx || !filename) return false;

    FILE *fp = fopen(filename, "w");
    if (!fp) {
        fprintf(stderr, "Error: Cannot open HTML file '%s' for writing\n", filename);
        return false;
    }

    /* Sort by target for organized output */
    disasm_xref_sort_by_target(ctx);

    /* HTML Header */
    fprintf(fp, "<!DOCTYPE html>\n");
    fprintf(fp, "<html lang=\"en\">\n");
    fprintf(fp, "<head>\n");
    fprintf(fp, "  <meta charset=\"UTF-8\">\n");
    fprintf(fp, "  <meta name=\"viewport\" content=\"width=device-width, initial-scale=1.0\">\n");
    fprintf(fp, "  <title>Cross-Reference Report - %s</title>\n",
            input_file ? input_file : "Unknown");
    fprintf(fp, "  <style>\n");
    fprintf(fp, "    body { font-family: 'Segoe UI', Tahoma, sans-serif; margin: 20px; background: #1e1e1e; color: #d4d4d4; }\n");
    fprintf(fp, "    h1 { color: #569cd6; border-bottom: 2px solid #569cd6; padding-bottom: 10px; }\n");
    fprintf(fp, "    h2 { color: #4ec9b0; margin-top: 30px; }\n");
    fprintf(fp, "    .stats { background: #252526; padding: 15px; border-radius: 5px; margin: 20px 0; }\n");
    fprintf(fp, "    .stats span { margin-right: 30px; }\n");
    fprintf(fp, "    .stat-label { color: #808080; }\n");
    fprintf(fp, "    .stat-value { color: #b5cea8; font-weight: bold; }\n");
    fprintf(fp, "    table { border-collapse: collapse; width: 100%%; margin: 20px 0; }\n");
    fprintf(fp, "    th { background: #0e639c; color: white; padding: 10px; text-align: left; }\n");
    fprintf(fp, "    td { padding: 8px 10px; border-bottom: 1px solid #3c3c3c; }\n");
    fprintf(fp, "    tr:hover { background: #2a2d2e; }\n");
    fprintf(fp, "    .addr { font-family: 'Consolas', monospace; color: #dcdcaa; }\n");
    fprintf(fp, "    .type-CALL { color: #4fc1ff; }\n");
    fprintf(fp, "    .type-JUMP { color: #c586c0; }\n");
    fprintf(fp, "    .type-BRANCH { color: #ce9178; }\n");
    fprintf(fp, "    .type-READ { color: #9cdcfe; }\n");
    fprintf(fp, "    .type-WRITE { color: #f14c4c; }\n");
    fprintf(fp, "    .type-INDIRECT { color: #d7ba7d; }\n");
    fprintf(fp, "    .type-TABLE { color: #b5cea8; }\n");
    fprintf(fp, "    .filter-bar { margin: 20px 0; }\n");
    fprintf(fp, "    .filter-bar input { padding: 8px; width: 200px; background: #3c3c3c; border: 1px solid #555; color: #d4d4d4; border-radius: 4px; }\n");
    fprintf(fp, "    .filter-bar button { padding: 8px 15px; margin-left: 10px; background: #0e639c; color: white; border: none; border-radius: 4px; cursor: pointer; }\n");
    fprintf(fp, "    .filter-bar button:hover { background: #1177bb; }\n");
    fprintf(fp, "    .hidden { display: none; }\n");
    fprintf(fp, "  </style>\n");
    fprintf(fp, "</head>\n");
    fprintf(fp, "<body>\n");

    /* Title and stats */
    fprintf(fp, "<h1>Cross-Reference Report</h1>\n");
    fprintf(fp, "<p>Input file: <code>%s</code></p>\n", input_file ? input_file : "Unknown");

    fprintf(fp, "<div class=\"stats\">\n");
    fprintf(fp, "  <span><span class=\"stat-label\">Total:</span> <span class=\"stat-value\">%zu</span></span>\n", ctx->ref_count);
    fprintf(fp, "  <span><span class=\"stat-label\">Calls:</span> <span class=\"stat-value\">%zu</span></span>\n", ctx->call_refs);
    fprintf(fp, "  <span><span class=\"stat-label\">Jumps:</span> <span class=\"stat-value\">%zu</span></span>\n", ctx->jump_refs);
    fprintf(fp, "  <span><span class=\"stat-label\">Branches:</span> <span class=\"stat-value\">%zu</span></span>\n", ctx->branch_refs);
    fprintf(fp, "  <span><span class=\"stat-label\">Data:</span> <span class=\"stat-value\">%zu</span></span>\n", ctx->data_refs);
    fprintf(fp, "</div>\n");

    /* Filter bar */
    fprintf(fp, "<div class=\"filter-bar\">\n");
    fprintf(fp, "  <input type=\"text\" id=\"filterInput\" placeholder=\"Filter by address...\" onkeyup=\"filterTable()\">\n");
    fprintf(fp, "  <button onclick=\"filterByType('CALL')\">Calls</button>\n");
    fprintf(fp, "  <button onclick=\"filterByType('JUMP')\">Jumps</button>\n");
    fprintf(fp, "  <button onclick=\"filterByType('BRANCH')\">Branches</button>\n");
    fprintf(fp, "  <button onclick=\"filterByType('READ')\">Reads</button>\n");
    fprintf(fp, "  <button onclick=\"filterByType('WRITE')\">Writes</button>\n");
    fprintf(fp, "  <button onclick=\"clearFilter()\">Show All</button>\n");
    fprintf(fp, "</div>\n");

    /* Main table */
    fprintf(fp, "<h2>All References</h2>\n");
    fprintf(fp, "<table id=\"xrefTable\">\n");
    fprintf(fp, "  <thead>\n");
    fprintf(fp, "    <tr><th>Target Address</th><th>Type</th><th>From Address</th><th>Opcode</th></tr>\n");
    fprintf(fp, "  </thead>\n");
    fprintf(fp, "  <tbody>\n");

    for (size_t i = 0; i < ctx->ref_count; i++) {
        const disasm_xref_entry_t *ref = &ctx->refs[i];
        const char *type_name = disasm_xref_type_name(ref->type);
        fprintf(fp, "    <tr data-type=\"%s\">\n", type_name);
        fprintf(fp, "      <td class=\"addr\">$%06X</td>\n", ref->to_addr);
        fprintf(fp, "      <td class=\"type-%s\">%s</td>\n", type_name, type_name);
        fprintf(fp, "      <td class=\"addr\">$%06X</td>\n", ref->from_addr);
        fprintf(fp, "      <td class=\"addr\">$%02X</td>\n", ref->opcode);
        fprintf(fp, "    </tr>\n");
    }

    fprintf(fp, "  </tbody>\n");
    fprintf(fp, "</table>\n");

    /* By-target summary */
    fprintf(fp, "<h2>References by Target</h2>\n");
    fprintf(fp, "<table>\n");
    fprintf(fp, "  <thead>\n");
    fprintf(fp, "    <tr><th>Target Address</th><th>Reference Count</th><th>Sources</th></tr>\n");
    fprintf(fp, "  </thead>\n");
    fprintf(fp, "  <tbody>\n");

    uint32_t last_target = 0xFFFFFFFF;
    size_t target_start = 0;

    for (size_t i = 0; i <= ctx->ref_count; i++) {
        uint32_t current_target = (i < ctx->ref_count) ? ctx->refs[i].to_addr : 0xFFFFFFFF;

        if (current_target != last_target && last_target != 0xFFFFFFFF) {
            /* Output row for previous target */
            size_t ref_count = i - target_start;
            fprintf(fp, "    <tr>\n");
            fprintf(fp, "      <td class=\"addr\">$%06X</td>\n", last_target);
            fprintf(fp, "      <td>%zu</td>\n", ref_count);
            fprintf(fp, "      <td>");
            for (size_t j = target_start; j < i && j < target_start + 10; j++) {
                if (j > target_start) fprintf(fp, ", ");
                fprintf(fp, "<span class=\"addr\">$%06X</span>", ctx->refs[j].from_addr);
            }
            if (i - target_start > 10) {
                fprintf(fp, " ... and %zu more", i - target_start - 10);
            }
            fprintf(fp, "</td>\n");
            fprintf(fp, "    </tr>\n");
        }

        if (current_target != last_target) {
            last_target = current_target;
            target_start = i;
        }
    }

    fprintf(fp, "  </tbody>\n");
    fprintf(fp, "</table>\n");

    /* JavaScript for filtering */
    fprintf(fp, "<script>\n");
    fprintf(fp, "function filterTable() {\n");
    fprintf(fp, "  var input = document.getElementById('filterInput').value.toUpperCase();\n");
    fprintf(fp, "  var rows = document.querySelectorAll('#xrefTable tbody tr');\n");
    fprintf(fp, "  rows.forEach(function(row) {\n");
    fprintf(fp, "    var text = row.textContent.toUpperCase();\n");
    fprintf(fp, "    row.classList.toggle('hidden', !text.includes(input));\n");
    fprintf(fp, "  });\n");
    fprintf(fp, "}\n");
    fprintf(fp, "function filterByType(type) {\n");
    fprintf(fp, "  var rows = document.querySelectorAll('#xrefTable tbody tr');\n");
    fprintf(fp, "  rows.forEach(function(row) {\n");
    fprintf(fp, "    row.classList.toggle('hidden', row.dataset.type !== type);\n");
    fprintf(fp, "  });\n");
    fprintf(fp, "}\n");
    fprintf(fp, "function clearFilter() {\n");
    fprintf(fp, "  document.getElementById('filterInput').value = '';\n");
    fprintf(fp, "  var rows = document.querySelectorAll('#xrefTable tbody tr');\n");
    fprintf(fp, "  rows.forEach(function(row) { row.classList.remove('hidden'); });\n");
    fprintf(fp, "}\n");
    fprintf(fp, "</script>\n");

    fprintf(fp, "<p style=\"color: #808080; margin-top: 40px;\">Generated by DeAsmIIgs - Project Rosetta Toolchain</p>\n");
    fprintf(fp, "</body>\n");
    fprintf(fp, "</html>\n");

    fclose(fp);
    printf("Exported %zu cross-references to %s\n", ctx->ref_count, filename);
    return true;
}
