/*
 * export_analysis.c - Comprehensive analysis export to JSON
 *
 * Serializes ALL computed analysis data from disasm_context_t as a single
 * structured JSON file. Read-only against the context — does not modify
 * analysis state. Enables downstream Python tools (generate_report.py,
 * analyze_binary.py) to consume analysis results for documentation
 * generation, call graphs, memory maps, and completeness assessment.
 *
 * JSON sections:
 *   meta            - Generator version, input file, CPU, timestamp
 *   quality         - Star rating, code/data bytes, naming percentages
 *   memory_map      - Classified regions (code, data, string)
 *   functions       - Function catalog with signatures and register usage
 *   call_graph      - Call edges with JSR/JSL type
 *   loops           - Loop analysis (type, nesting, iteration estimates)
 *   patterns        - Pattern recognition results (29 types)
 *   variables       - DP/stack variable inference
 *   strings         - Detected strings with content
 *   data_structures - Jump tables, pointer tables
 *   equates         - Used equate definitions
 *   hardware        - I/O access summary
 *   call_sites      - Inline params, toolbox/ProDOS/GS-OS calls
 *   recovery        - Recovery mechanics (heuristics, inline, synthetic entries)
 *   cross_references - Reference summary and entries
 *
 * Copyright (c) 2026 Brad Hawthorne <brad@aii.gs>. MIT License.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <ctype.h>

#include "disasm_internal.h"
#include "export_analysis.h"
#include "hw_context.h"

/*===========================================================================
 * JSON Helper Functions
 *===========================================================================*/

static void json_str(FILE *fp, const char *str) {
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
                /* Escape C0 control chars AND every byte >= 0x7F (DEL and
                 * Apple II high-ASCII) as \u00XX so the output is always
                 * well-formed UTF-8 JSON; a raw high byte would otherwise be
                 * an invalid UTF-8 sequence. */
                if ((unsigned char)*str < 0x20 || (unsigned char)*str >= 0x7F) {
                    fprintf(fp, "\\u%04x", (unsigned char)*str);
                } else {
                    fputc(*str, fp);
                }
        }
        str++;
    }
    fputc('"', fp);
}

static void json_hex(FILE *fp, uint32_t addr) {
    fprintf(fp, "\"0x%06X\"", addr);
}

/*===========================================================================
 * Section: meta
 *===========================================================================*/

static void emit_meta(FILE *fp, const disasm_context_t *ctx) {
    time_t now = time(NULL);
    char timebuf[64];
    struct tm *tm_info = localtime(&now);
    strftime(timebuf, sizeof(timebuf), "%Y-%m-%dT%H:%M:%S", tm_info);

    fprintf(fp, "  \"meta\": {\n");
    fprintf(fp, "    \"version\": \"1.0\",\n");
    fprintf(fp, "    \"generator\": \"DeAsmIIgs\",\n");
    fprintf(fp, "    \"generator_version\": \"2.1.4\",\n");
    fprintf(fp, "    \"timestamp\": \"%s\",\n", timebuf);
    fprintf(fp, "    \"input_file\": ");
    json_str(fp, ctx->options.input_file);
    fprintf(fp, ",\n");
    fprintf(fp, "    \"binary_size\": %zu,\n", ctx->data_size);
    fprintf(fp, "    \"base_address\": ");
    json_hex(fp, ctx->base_address);
    fprintf(fp, ",\n");

    /* CPU target */
    const char *cpu = "65816";
    if (ctx->options.cpu_target == CPU_6502) cpu = "6502";
    else if (ctx->options.cpu_target == CPU_65C02) cpu = "65C02";
    else if (ctx->options.cpu_target == CPU_EXT32) cpu = "ext32";
    fprintf(fp, "    \"cpu_target\": \"%s\",\n", cpu);

    /* Format */
    const char *fmt = "omf";
    if (ctx->options.input_format == DISASM_INPUT_BINARY) fmt = "binary";
    fprintf(fp, "    \"format\": \"%s\"\n", fmt);
    fprintf(fp, "  }");
}

/*===========================================================================
 * Section: quality
 *===========================================================================*/

static void emit_quality(FILE *fp, const disasm_context_t *ctx) {
    /* Count code vs data bytes */
    size_t code_bytes = 0, data_bytes = 0;
    for (size_t i = 0; i < ctx->data_size; i++) {
        if (ctx->is_code && (ctx->is_code[i / 8] & (1 << (i % 8))))
            code_bytes++;
        else
            data_bytes++;
    }
    size_t total_bytes = code_bytes + data_bytes;
    int code_pct = total_bytes > 0 ? (int)(code_bytes * 100 / total_bytes) : 0;
    int data_pct = total_bytes > 0 ? (int)(data_bytes * 100 / total_bytes) : 0;

    /* Count named vs auto labels */
    size_t label_total = ctx->target_count;
    size_t label_named = 0;
    size_t label_auto = 0;

    for (size_t i = 0; i < ctx->target_count; i++) {
        const char *name = symtab_name_for_value(ctx->symbols, ctx->targets[i]);
        if (name) {
            /* Check for auto-generated prefixes */
            if (strncmp(name, "sub_", 4) == 0 ||
                strncmp(name, "loc_", 4) == 0 ||
                strncmp(name, "data_", 5) == 0 ||
                strncmp(name, "irq_", 4) == 0 ||
                strncmp(name, "func_", 5) == 0) {
                label_auto++;
            } else {
                label_named++;
            }
        } else {
            label_auto++;
        }
    }

    /* Count named functions */
    size_t func_total = 0, func_named = 0;
    for (size_t i = 0; i < ctx->target_count; i++) {
        /* Check if this target is a function entry */
        bool is_func = false;
        for (size_t j = 0; j < ctx->call_edge_count; j++) {
            if (ctx->call_edges[j].callee == ctx->targets[i]) {
                is_func = true;
                break;
            }
        }
        for (size_t j = 0; !is_func && j < ctx->func_info_count; j++) {
            if (ctx->func_info[j].entry == ctx->targets[i]) {
                is_func = true;
                break;
            }
        }
        if (!is_func) continue;

        func_total++;
        const char *name = symtab_name_for_value(ctx->symbols, ctx->targets[i]);
        if (name && strncmp(name, "sub_", 4) != 0 &&
            strncmp(name, "loc_", 4) != 0 &&
            strncmp(name, "data_", 5) != 0 &&
            strncmp(name, "irq_", 4) != 0 &&
            strncmp(name, "func_", 5) != 0) {
            func_named++;
        }
    }

    int func_pct = func_total > 0 ? (int)(100 * func_named / func_total) : 0;
    int label_pct = label_total > 0 ? (int)(100 * label_named / label_total) : 0;
    bool warn_low_func_names = func_total > 0 && func_pct < 30;
    bool warn_low_label_names = label_total > 0 && label_pct < 10;
    bool warn_code_ratio = total_bytes > 0 && (code_pct < 10 || code_pct > 90);

    /* Count DP/constant equates (category >= 5) */
    size_t dp_const_count = 0;
    for (size_t i = 0; i < ctx->used_equate_count; i++) {
        if (ctx->used_equates[i].category >= 5) dp_const_count++;
    }

    /* Count data_ labels */
    size_t data_label_count = 0;
    for (size_t i = 0; i < ctx->target_count; i++) {
        const char *dlname = symtab_name_for_value(ctx->symbols, ctx->targets[i]);
        if (dlname && strncmp(dlname, "data_", 5) == 0) data_label_count++;
    }

    /* Compute star rating — 9-point system matching output.c */
    int score = 0;
    if (ctx->used_equate_count > 0) score += 2;   /* Equates active */
    if (ctx->string_count > 0) score += 1;         /* Strings detected */
    if (func_pct >= 30) score += 1;                /* Some functions named */
    if (func_pct >= 50) score += 1;                /* Half functions named */
    if (func_pct >= 70) score += 1;                /* Most functions named */
    if (data_label_count > 0) score += 1;          /* Data labels exist */
    if (dp_const_count > 0) score += 1;            /* DP vars/constants */
    if (label_pct >= 15) score += 1;               /* Meaningful label coverage */
    int stars = 1;
    if (score >= 2) stars = 2;
    if (score >= 4) stars = 3;
    if (score >= 6) stars = 4;
    if (score >= 8) stars = 5;

    fprintf(fp, "  \"quality\": {\n");
    fprintf(fp, "    \"stars\": %d,\n", stars);
    fprintf(fp, "    \"code_bytes\": %zu,\n", code_bytes);
    fprintf(fp, "    \"data_bytes\": %zu,\n", data_bytes);
    fprintf(fp, "    \"label_total\": %zu,\n", label_total);
    fprintf(fp, "    \"label_named\": %zu,\n", label_named);
    fprintf(fp, "    \"label_auto\": %zu,\n", label_auto);
    fprintf(fp, "    \"label_named_pct\": %d,\n", label_pct);
    fprintf(fp, "    \"function_total\": %zu,\n", func_total);
    fprintf(fp, "    \"function_named\": %zu,\n", func_named);
    fprintf(fp, "    \"function_named_pct\": %d,\n", func_pct);
    fprintf(fp, "    \"equate_count\": %zu,\n", ctx->used_equate_count);
    fprintf(fp, "    \"string_count\": %zu,\n", ctx->string_count);
    fprintf(fp, "    \"dp_const_count\": %zu,\n", dp_const_count);
    fprintf(fp, "    \"data_label_count\": %zu,\n", data_label_count);
    fprintf(fp, "    \"branch_annotations\": %zu,\n", ctx->branch_cond_count);
    fprintf(fp, "    \"code_pct\": %d,\n", code_pct);
    fprintf(fp, "    \"data_pct\": %d,\n", data_pct);
    fprintf(fp, "    \"warnings\": [");
    bool first_warn = true;
    if (warn_low_func_names) {
        if (!first_warn) fprintf(fp, ", ");
        json_str(fp, "low_function_naming");
        first_warn = false;
    }
    if (warn_low_label_names) {
        if (!first_warn) fprintf(fp, ", ");
        json_str(fp, "low_label_coverage");
        first_warn = false;
    }
    if (warn_code_ratio) {
        if (!first_warn) fprintf(fp, ", ");
        json_str(fp, "code_data_ratio_skew");
        first_warn = false;
    }
    fprintf(fp, "]\n");
    fprintf(fp, "  }");
}

/*===========================================================================
 * Section: memory_map
 *===========================================================================*/

static void emit_memory_map(FILE *fp, const disasm_context_t *ctx) {
    fprintf(fp, "  \"memory_map\": [\n");

    if (!ctx->is_code || ctx->data_size == 0) {
        fprintf(fp, "  ]");
        return;
    }

    /* Walk the binary, tracking region transitions */
    int prev_type = -1;  /* 0=data, 1=code, 2=string */
    size_t region_start = 0;
    bool first = true;

    for (size_t i = 0; i <= ctx->data_size; i++) {
        int cur_type = 0;
        if (i < ctx->data_size) {
            bool is_code_bit = (ctx->is_code[i / 8] & (1 << (i % 8))) != 0;

            /* Check if this offset is within a detected string */
            bool is_str = false;
            for (size_t s = 0; s < ctx->string_count; s++) {
                uint32_t str_off = ctx->strings[s].addr - ctx->base_address;
                if (i >= str_off && i < str_off + ctx->strings[s].length) {
                    is_str = true;
                    break;
                }
            }
            cur_type = is_str ? 2 : (is_code_bit ? 1 : 0);
        } else {
            cur_type = -2; /* Force final region emission */
        }

        if (cur_type != prev_type && prev_type >= 0) {
            /* Emit the previous region */
            uint32_t start_addr = ctx->base_address + (uint32_t)region_start;
            uint32_t end_addr = ctx->base_address + (uint32_t)i;
            size_t size = i - region_start;

            /* Skip tiny regions (< 2 bytes) to reduce noise */
            if (size >= 2) {
                if (!first) fprintf(fp, ",\n");
                first = false;

                const char *type_name = prev_type == 2 ? "string" :
                                         prev_type == 1 ? "code" : "data";

                /* Find label for start address */
                const char *label = symtab_name_for_value(ctx->symbols, start_addr);

                fprintf(fp, "    {\"start\": ");
                json_hex(fp, start_addr);
                fprintf(fp, ", \"end\": ");
                json_hex(fp, end_addr);
                fprintf(fp, ", \"type\": \"%s\", \"size\": %zu", type_name, size);
                if (label) {
                    fprintf(fp, ", \"label\": ");
                    json_str(fp, label);
                }
                fprintf(fp, "}");
            }
        }

        if (cur_type != prev_type) {
            region_start = i;
            prev_type = cur_type;
        }
    }

    fprintf(fp, "\n  ]");
}

/*===========================================================================
 * Section: functions
 *===========================================================================*/

static void emit_functions(FILE *fp, const disasm_context_t *ctx) {
    fprintf(fp, "  \"functions\": [\n");

    /* Build unique function entry list from call_edges (callee addresses)
     * and func_info (if populated). This covers both 6502 binaries
     * (func_info empty, functions from call_edges) and OMF binaries. */
    uint32_t func_entries[4096];
    size_t func_entry_count = 0;

    /* Add from func_info */
    for (size_t i = 0; i < ctx->func_info_count && func_entry_count < 4096; i++) {
        func_entries[func_entry_count++] = ctx->func_info[i].entry;
    }

    /* Add unique callees from call_edges */
    for (size_t i = 0; i < ctx->call_edge_count && func_entry_count < 4096; i++) {
        uint32_t callee = ctx->call_edges[i].callee;
        if (callee == 0) continue;
        bool dup = false;
        for (size_t j = 0; j < func_entry_count; j++) {
            if (func_entries[j] == callee) { dup = true; break; }
        }
        if (!dup) func_entries[func_entry_count++] = callee;
    }

    /* Sort entries by address */
    for (size_t i = 1; i < func_entry_count; i++) {
        uint32_t key = func_entries[i];
        size_t j = i;
        while (j > 0 && func_entries[j - 1] > key) {
            func_entries[j] = func_entries[j - 1];
            j--;
        }
        func_entries[j] = key;
    }

    bool first = true;
    for (size_t i = 0; i < func_entry_count; i++) {
        uint32_t entry = func_entries[i];
        if (!first) fprintf(fp, ",\n");
        first = false;

        fprintf(fp, "    {\n");
        fprintf(fp, "      \"address\": ");
        json_hex(fp, entry);
        fprintf(fp, ",\n");

        /* Name from symbol table */
        const char *name = symtab_name_for_value(ctx->symbols, entry);
        fprintf(fp, "      \"name\": ");
        json_str(fp, name);
        fprintf(fp, ",\n");

        /* Count callers and callees */
        size_t caller_count = 0, callee_count = 0;
        for (size_t j = 0; j < ctx->call_edge_count; j++) {
            if (ctx->call_edges[j].callee == entry) caller_count++;
            if (ctx->call_edges[j].caller == entry) callee_count++;
        }
        fprintf(fp, "      \"caller_count\": %zu,\n", caller_count);
        fprintf(fp, "      \"callee_count\": %zu,\n", callee_count);

        /* End address: from func_info if available, else estimate from next entry */
        uint32_t end_addr = 0;
        const func_info_t *fi = NULL;
        for (size_t j = 0; j < ctx->func_info_count; j++) {
            if (ctx->func_info[j].entry == entry) {
                fi = &ctx->func_info[j];
                end_addr = fi->end;
                break;
            }
        }
        if (end_addr == 0 && i + 1 < func_entry_count) {
            end_addr = func_entries[i + 1]; /* estimate */
        }

        fprintf(fp, "      \"end_address\": ");
        json_hex(fp, end_addr);
        fprintf(fp, ",\n");

        size_t size = end_addr > entry ? end_addr - entry : 0;
        fprintf(fp, "      \"size\": %zu,\n", size);

        if (fi) {
            fprintf(fp, "      \"is_leaf\": %s,\n", fi->is_leaf ? "true" : "false");
            fprintf(fp, "      \"uses_dp\": %s,\n", fi->uses_dp ? "true" : "false");
            fprintf(fp, "      \"returns_value\": %s,\n", fi->returns_value ? "true" : "false");
            fprintf(fp, "      \"stack_depth\": %d,\n", fi->stack_depth);
            fprintf(fp, "      \"param_bytes\": %d,\n", fi->param_bytes);
        } else {
            fprintf(fp, "      \"is_leaf\": %s,\n", callee_count == 0 ? "true" : "false");
        }

        /* Find matching func_signature for extended info */
        const func_signature_t *sig = NULL;
        for (size_t j = 0; j < ctx->func_sig_count; j++) {
            if (ctx->func_sigs[j].entry_addr == entry) {
                sig = &ctx->func_sigs[j];
                break;
            }
        }

        if (sig) {
            const char *pconv_names[] = {
                "unknown", "stack", "register", "direct_page",
                "toolbox", "c", "pascal", "inline"
            };
            const char *rconv_names[] = {
                "unknown", "none", "a", "x", "y", "ax", "carry", "stack"
            };
            int pci = sig->param_conv;
            int rci = sig->return_conv;
            if (pci < 0 || pci > 7) pci = 0;
            if (rci < 0 || rci > 7) rci = 0;

            fprintf(fp, "      \"param_convention\": \"%s\",\n", pconv_names[pci]);
            fprintf(fp, "      \"return_convention\": \"%s\",\n", rconv_names[rci]);
            fprintf(fp, "      \"param_count\": %zu,\n", sig->param_count);

            fprintf(fp, "      \"register_usage\": {\n");
            fprintf(fp, "        \"uses_a\": %s,\n", sig->uses_a ? "true" : "false");
            fprintf(fp, "        \"uses_x\": %s,\n", sig->uses_x ? "true" : "false");
            fprintf(fp, "        \"uses_y\": %s,\n", sig->uses_y ? "true" : "false");
            fprintf(fp, "        \"preserves_a\": %s,\n", sig->preserves_a ? "true" : "false");
            fprintf(fp, "        \"preserves_x\": %s,\n", sig->preserves_x ? "true" : "false");
            fprintf(fp, "        \"preserves_y\": %s\n", sig->preserves_y ? "true" : "false");
            fprintf(fp, "      },\n");

            fprintf(fp, "      \"is_interrupt\": %s,\n", sig->is_interrupt ? "true" : "false");
            fprintf(fp, "      \"is_callback\": %s,\n", sig->is_callback ? "true" : "false");
            fprintf(fp, "      \"confidence\": %d\n", sig->confidence);
        } else {
            fprintf(fp, "      \"confidence\": 0\n");
        }

        fprintf(fp, "    }");
    }

    fprintf(fp, "\n  ]");
}

/*===========================================================================
 * Section: call_graph
 *===========================================================================*/

static void emit_call_graph(FILE *fp, const disasm_context_t *ctx) {
    fprintf(fp, "  \"call_graph\": {\n");

    /* Nodes: unique function addresses from call edges */
    fprintf(fp, "    \"nodes\": [\n");
    bool first = true;

    /* Collect unique addresses from both callers and callees */
    uint32_t node_addrs[8192];
    size_t node_count = 0;

    for (size_t i = 0; i < ctx->call_edge_count; i++) {
        uint32_t addrs[2] = { ctx->call_edges[i].caller, ctx->call_edges[i].callee };
        for (int a = 0; a < 2; a++) {
            if (addrs[a] == 0) continue;
            bool dup = false;
            for (size_t j = 0; j < node_count; j++) {
                if (node_addrs[j] == addrs[a]) { dup = true; break; }
            }
            if (!dup && node_count < 8192) node_addrs[node_count++] = addrs[a];
        }
    }

    /* Sort by address */
    for (size_t i = 1; i < node_count; i++) {
        uint32_t key = node_addrs[i];
        size_t j = i;
        while (j > 0 && node_addrs[j - 1] > key) {
            node_addrs[j] = node_addrs[j - 1];
            j--;
        }
        node_addrs[j] = key;
    }

    for (size_t i = 0; i < node_count; i++) {
        if (!first) fprintf(fp, ",\n");
        first = false;
        const char *name = symtab_name_for_value(ctx->symbols, node_addrs[i]);
        fprintf(fp, "      {\"address\": ");
        json_hex(fp, node_addrs[i]);
        fprintf(fp, ", \"name\": ");
        json_str(fp, name);
        fprintf(fp, "}");
    }
    fprintf(fp, "\n    ],\n");

    /* Edges */
    fprintf(fp, "    \"edges\": [\n");
    first = true;
    for (size_t i = 0; i < ctx->call_edge_count; i++) {
        if (ctx->call_edges[i].caller == 0) continue; /* Skip synthetic */
        if (!first) fprintf(fp, ",\n");
        first = false;
        fprintf(fp, "      {\"from\": ");
        json_hex(fp, ctx->call_edges[i].caller);
        fprintf(fp, ", \"to\": ");
        json_hex(fp, ctx->call_edges[i].callee);
        fprintf(fp, ", \"type\": \"%s\"}", ctx->call_edges[i].is_jsl ? "jsl" : "jsr");
    }
    fprintf(fp, "\n    ]\n");

    fprintf(fp, "  }");
}

/*===========================================================================
 * Section: loops
 *===========================================================================*/

static void emit_loops(FILE *fp, const disasm_context_t *ctx) {
    fprintf(fp, "  \"loops\": [\n");

    const char *loop_type_names[] = {
        "none", "for", "while", "do_while", "infinite", "counted", "unknown"
    };

    for (size_t i = 0; i < ctx->loop_count; i++) {
        const loop_info_t *loop = &ctx->loops[i];
        if (i > 0) fprintf(fp, ",\n");

        int type_idx = loop->type;
        if (type_idx < 0 || type_idx > 6) type_idx = 6;

        fprintf(fp, "    {\n");
        fprintf(fp, "      \"header\": ");
        json_hex(fp, loop->header_addr);
        fprintf(fp, ",\n");
        fprintf(fp, "      \"tail\": ");
        json_hex(fp, loop->tail_addr);
        fprintf(fp, ",\n");
        fprintf(fp, "      \"exit\": ");
        json_hex(fp, loop->exit_addr);
        fprintf(fp, ",\n");
        fprintf(fp, "      \"type\": \"%s\",\n", loop_type_names[type_idx]);
        fprintf(fp, "      \"nesting\": %d,\n", loop->nesting_level);
        fprintf(fp, "      \"iteration_count\": %zu,\n", loop->iteration_count);
        fprintf(fp, "      \"has_break\": %s,\n", loop->has_break ? "true" : "false");
        fprintf(fp, "      \"has_counter\": %s", loop->has_counter ? "true" : "false");

        if (loop->has_counter) {
            fprintf(fp, ",\n      \"counter\": {\n");
            if (loop->counter.reg >= 0x20 && loop->counter.reg < 0x7F)
                fprintf(fp, "        \"register\": \"%c\",\n", loop->counter.reg);
            else
                fprintf(fp, "        \"register\": \"0x%02X\",\n", (unsigned char)loop->counter.reg);
            fprintf(fp, "        \"init_value\": %d,\n", loop->counter.init_value);
            fprintf(fp, "        \"end_value\": %d,\n", loop->counter.end_value);
            fprintf(fp, "        \"step\": %d\n", loop->counter.step);
            fprintf(fp, "      }");
        }

        fprintf(fp, "\n    }");
    }

    fprintf(fp, "\n  ]");
}

/*===========================================================================
 * Section: patterns
 *===========================================================================*/

static void emit_patterns(FILE *fp, const disasm_context_t *ctx) {
    fprintf(fp, "  \"patterns\": [\n");

    const char *pattern_names[] = {
        "none", "toolbox_call", "gsos_call", "prodos_mli", "prologue",
        "epilogue", "stack_frame", "switch_table", "string_print",
        "memory_move", "loop_counter", "null_check", "param_push",
        "interrupt", "zero_page_ptr", "video_mode", "sound_doc",
        "adb_access", "bank_switch", "softswitch", "dispatch_table",
        "rom_vector", "self_modify", "const_load", "array_access",
        "struct_access", "string_table", "pointer_table", "vector_table"
    };

    for (size_t i = 0; i < ctx->pattern_count; i++) {
        const pattern_match_t *pat = &ctx->patterns[i];
        if (i > 0) fprintf(fp, ",\n");

        int type_idx = pat->type;
        const char *type_name = (type_idx >= 0 && type_idx < 29) ?
                                 pattern_names[type_idx] : "unknown";

        fprintf(fp, "    {\"start\": ");
        json_hex(fp, pat->start_addr);
        fprintf(fp, ", \"end\": ");
        json_hex(fp, pat->end_addr);
        fprintf(fp, ", \"type\": \"%s\", \"description\": ", type_name);
        json_str(fp, pat->description);
        fprintf(fp, ", \"confidence\": %u}", pattern_confidence_default(pat->type));
    }

    fprintf(fp, "\n  ]");
}

/*===========================================================================
 * Section: variables
 *===========================================================================*/

static void emit_variables(FILE *fp, const disasm_context_t *ctx) {
    fprintf(fp, "  \"variables\": [\n");

    for (size_t i = 0; i < ctx->var_count; i++) {
        const var_info_t *v = &ctx->variables[i];
        if (i > 0) fprintf(fp, ",\n");

        const char *loc_name = "abs";
        switch (v->location) {
            case 0: loc_name = "zp"; break;
            case 1: loc_name = "dp"; break;
            case 2: loc_name = "stack"; break;
            default: break;
        }

        fprintf(fp, "    {\"function\": ");
        json_hex(fp, v->func_entry);
        fprintf(fp, ", \"location\": ");
        json_str(fp, loc_name);
        fprintf(fp, ", \"offset\": %u", v->offset);
        fprintf(fp, ", \"size\": %u", v->size);
        fprintf(fp, ", \"first_def\": ");
        json_hex(fp, v->first_def);
        fprintf(fp, ", \"last_use\": ");
        json_hex(fp, v->last_use);
        fprintf(fp, ", \"name\": ");
        json_str(fp, v->name);
        fprintf(fp, "}");
    }

    fprintf(fp, "\n  ]");
}

/*===========================================================================
 * Section: strings
 *===========================================================================*/

static void emit_strings(FILE *fp, const disasm_context_t *ctx) {
    fprintf(fp, "  \"strings\": [\n");

    const char *string_type_names[] = {
        "c_string", "pascal", "gs_string", "high_ascii", "raw"
    };

    for (size_t i = 0; i < ctx->string_count; i++) {
        const string_info_t *si = &ctx->strings[i];
        if (i > 0) fprintf(fp, ",\n");

        int type_idx = si->type;
        if (type_idx < 0 || type_idx > 4) type_idx = 4;

        fprintf(fp, "    {\"address\": ");
        json_hex(fp, si->addr);
        fprintf(fp, ", \"length\": %d", si->length);
        fprintf(fp, ", \"type\": \"%s\"", string_type_names[type_idx]);
        fprintf(fp, ", \"high_bit\": %s", si->high_bit ? "true" : "false");

        /* Extract actual string content */
        uint32_t offset = si->addr - ctx->base_address;
        if (offset < ctx->data_size) {
            fprintf(fp, ", \"content\": \"");
            size_t max_len = si->length;
            if (offset + max_len > ctx->data_size)
                max_len = ctx->data_size - offset;
            for (size_t j = 0; j < max_len; j++) {
                uint8_t ch = ctx->data[offset + j];
                uint8_t printable = ch & 0x7F; /* Strip high bit */
                if (printable >= 0x20 && printable < 0x7F && printable != '"' && printable != '\\') {
                    fputc(printable, fp);
                } else if (printable == '"') {
                    fprintf(fp, "\\\"");
                } else if (printable == '\\') {
                    fprintf(fp, "\\\\");
                } else if (printable == 0x0D) {
                    fprintf(fp, "\\n"); /* CR as newline */
                } else {
                    fprintf(fp, "\\u%04x", ch);
                }
            }
            fprintf(fp, "\"");
        }

        fprintf(fp, "}");
    }

    fprintf(fp, "\n  ]");
}

/*===========================================================================
 * Section: data_structures
 *===========================================================================*/

static void emit_data_structures(FILE *fp, const disasm_context_t *ctx) {
    fprintf(fp, "  \"data_structures\": {\n");

    /* Jump tables */
    fprintf(fp, "    \"jump_tables\": [\n");
    for (int i = 0; i < ctx->jump_table_count; i++) {
        const jump_table_t *jt = &ctx->jump_tables[i];
        if (i > 0) fprintf(fp, ",\n");
        fprintf(fp, "      {\"table_address\": ");
        json_hex(fp, jt->table_addr);
        fprintf(fp, ", \"dispatch_address\": ");
        json_hex(fp, jt->dispatch_addr);
        fprintf(fp, ", \"entry_count\": %d", jt->target_count);
        fprintf(fp, ", \"entry_size\": %d", jt->entry_size);
        fprintf(fp, ", \"is_indirect\": %s", jt->is_indirect ? "true" : "false");

        /* Target addresses */
        fprintf(fp, ", \"targets\": [");
        for (int j = 0; j < jt->target_count; j++) {
            if (j > 0) fprintf(fp, ", ");
            json_hex(fp, jt->targets[j]);
        }
        fprintf(fp, "]}");
    }
    fprintf(fp, "\n    ],\n");

    /* Tail calls */
    fprintf(fp, "    \"tail_calls\": [\n");
    for (int i = 0; i < ctx->tail_call_count; i++) {
        if (i > 0) fprintf(fp, ",\n");
        fprintf(fp, "      {\"address\": ");
        json_hex(fp, ctx->tail_calls[i].call_addr);
        fprintf(fp, ", \"target\": ");
        json_hex(fp, ctx->tail_calls[i].target_addr);
        fprintf(fp, "}");
    }
    fprintf(fp, "\n    ]\n");

    fprintf(fp, "  }");
}

/*===========================================================================
 * Section: equates
 *===========================================================================*/

static void emit_equates(FILE *fp, const disasm_context_t *ctx) {
    fprintf(fp, "  \"equates\": [\n");

    const char *cat_names[] = {
        "hardware", "monitor_rom", "zero_page", "prodos", "luma",
        "constant", "dp_variable", "applesoft_rom"
    };

    for (size_t i = 0; i < ctx->used_equate_count; i++) {
        if (i > 0) fprintf(fp, ",\n");

        int cat = ctx->used_equates[i].category;
        const char *cat_name = (cat >= 0 && cat < 8) ? cat_names[cat] : "other";

        fprintf(fp, "    {\"address\": ");
        json_hex(fp, ctx->used_equates[i].addr);
        fprintf(fp, ", \"name\": ");
        json_str(fp, ctx->used_equates[i].name);
        fprintf(fp, ", \"category\": \"%s\"", cat_name);
        if (ctx->used_equates[i].description) {
            fprintf(fp, ", \"description\": ");
            json_str(fp, ctx->used_equates[i].description);
        }
        fprintf(fp, "}");
    }

    fprintf(fp, "\n  ]");
}

/*===========================================================================
 * Section: hardware
 *===========================================================================*/

static void emit_hardware(FILE *fp, const disasm_context_t *ctx) {
    fprintf(fp, "  \"hardware\": {\n");

    const hw_context_t *hw = &ctx->hw_context;
    fprintf(fp, "    \"total_io_reads\": %u,\n", hw->total_io_reads);
    fprintf(fp, "    \"total_io_writes\": %u,\n", hw->total_io_writes);

    /* Subsystem access counts */
    /* Ledger DSM-17.  A private 17-entry `subsys_names[]` stood here in an order
     * unrelated to `iigs_subsystem_t`, and the loop was bounded at `i < 17`.
     * Both halves were wrong and they compounded:
     *
     *   - EVERY key was mislabelled.  Index 0 is IIGS_SUBSYS_UNKNOWN and the
     *     table called it "keyboard"; index 1 is KEYBOARD, called "video"; index
     *     3 is DOC, called "disk".  A consumer reading `"keyboard": 42` was being
     *     handed the count of accesses this tool could not classify at all --
     *     close to the worst possible mislabelling, because "unknown" is the one
     *     bucket a reader most needs to see honestly.
     *   - The bound dropped ROM, VIDEO and LANGUAGE_CARD (indices 17-19), so
     *     three real subsystems never appeared however busy they were.
     *
     * `iigs_subsystem_name` (hw/io_patterns.c:494) has held a correct, complete,
     * enum-ordered table the whole time.  Use it, and slugify for a JSON key:
     * one table, and the one the text output already exercises. */
    fprintf(fp, "    \"subsystems\": {\n");
    bool first = true;
    for (int i = 0; i < IIGS_SUBSYS_COUNT; i++) {
        if (hw->subsys_accesses[i] > 0) {
            char key[48];
            const char *nm = iigs_subsystem_name((iigs_subsystem_t)i);
            size_t k = 0;
            for (const char *p = nm; *p && k + 1 < sizeof(key); p++) {
                unsigned char c = (unsigned char)*p;
                if (c >= 'A' && c <= 'Z')      key[k++] = (char)(c - 'A' + 'a');
                else if (c == ' ' || c == '-') key[k++] = '_';
                else                           key[k++] = (char)c;
            }
            key[k] = 0;
            if (!first) fprintf(fp, ",\n");
            first = false;
            fprintf(fp, "      \"%s\": %u", key, hw->subsys_accesses[i]);
        }
    }
    fprintf(fp, "\n    }\n");

    fprintf(fp, "  }");
}

/*===========================================================================
 * Section: call_sites
 *===========================================================================*/

static void emit_call_sites(FILE *fp, const disasm_context_t *ctx) {
    fprintf(fp, "  \"call_sites\": [\n");

    bool first = true;
    for (size_t i = 0; i < ctx->call_site_count; i++) {
        const call_site_t *cs = &ctx->call_sites[i];

        /* Only emit interesting call sites (toolbox, prodos, gsos, inline) */
        if (!cs->is_toolbox_call && !cs->is_prodos_call &&
            !cs->is_gsos_call && !cs->uses_inline_params &&
            cs->param_count == 0) {
            continue;
        }

        if (!first) fprintf(fp, ",\n");
        first = false;

        fprintf(fp, "    {\n");
        fprintf(fp, "      \"address\": ");
        json_hex(fp, cs->call_addr);
        fprintf(fp, ",\n");
        fprintf(fp, "      \"target\": ");
        json_hex(fp, cs->target_addr);
        fprintf(fp, ",\n");

        /* Target name */
        const char *name = symtab_name_for_value(ctx->symbols, cs->target_addr);
        fprintf(fp, "      \"target_name\": ");
        json_str(fp, name);
        fprintf(fp, ",\n");

        fprintf(fp, "      \"type\": \"%s\"", cs->is_jsl ? "jsl" : "jsr");

        if (cs->is_toolbox_call) {
            fprintf(fp, ",\n      \"toolbox_num\": \"0x%04X\"", cs->toolbox_num);
        }
        if (cs->is_prodos_call) {
            fprintf(fp, ",\n      \"prodos_call\": \"0x%02X\"", cs->prodos_call_num);
            fprintf(fp, ",\n      \"prodos_param_addr\": ");
            json_hex(fp, cs->prodos_param_addr);
        }
        if (cs->is_gsos_call) {
            fprintf(fp, ",\n      \"gsos_call\": \"0x%04X\"", cs->gsos_call_num);
            fprintf(fp, ",\n      \"gsos_pblock\": ");
            json_hex(fp, cs->gsos_pblock);
        }
        if (cs->uses_inline_params) {
            fprintf(fp, ",\n      \"inline_param_size\": %zu", cs->inline_param_size);
        }

        fprintf(fp, "\n    }");
    }

    fprintf(fp, "\n  ]");
}

/*===========================================================================
 * Section: recovery
 *===========================================================================*/

static void emit_recovery(FILE *fp, const disasm_context_t *ctx) {
    size_t visited_bytes = 0, code_bytes = 0, data_marked_bytes = 0;
    size_t heuristic_targets = 0;
    size_t inline_sites = 0, inline_generic_sites = 0;
    size_t gsos_sites = 0, prodos_sites = 0, toolbox_sites = 0;
    size_t synthetic_entries = 0, external_calls = 0;

    for (size_t i = 0; i < ctx->data_size; i++) {
        if (ctx->visited && (ctx->visited[i / 8] & (1 << (i % 8)))) visited_bytes++;
        if (ctx->is_code && (ctx->is_code[i / 8] & (1 << (i % 8)))) code_bytes++;
        if (ctx->is_data && (ctx->is_data[i / 8] & (1 << (i % 8)))) data_marked_bytes++;
    }

    if (ctx->targets && ctx->is_heuristic) {
        for (size_t i = 0; i < ctx->target_count; i++) {
            uint32_t addr = ctx->targets[i];
            if (addr < ctx->base_address ||
                addr >= ctx->base_address + ctx->data_size) {
                continue;
            }
            size_t off = (size_t)(addr - ctx->base_address);
            if (ctx->is_heuristic[off / 8] & (1 << (off % 8))) {
                heuristic_targets++;
            }
        }
    }

    for (size_t i = 0; i < ctx->call_site_count; i++) {
        const call_site_t *cs = &ctx->call_sites[i];
        if (cs->uses_inline_params) {
            inline_sites++;
            if (cs->is_gsos_call) gsos_sites++;
            else if (cs->is_prodos_call) prodos_sites++;
            else inline_generic_sites++;
        }
        if (cs->is_toolbox_call) toolbox_sites++;
        if (cs->target_addr < ctx->base_address ||
            cs->target_addr >= ctx->base_address + ctx->data_size) {
            if (!cs->is_toolbox_call && !cs->is_gsos_call && !cs->is_prodos_call) {
                external_calls++;
            }
        }
    }

    for (size_t i = 0; i < ctx->call_edge_count; i++) {
        if (ctx->call_edges[i].caller == 0) synthetic_entries++;
    }

    int visited_pct = ctx->data_size > 0 ? (int)(visited_bytes * 100 / ctx->data_size) : 0;
    int code_pct = ctx->data_size > 0 ? (int)(code_bytes * 100 / ctx->data_size) : 0;

    fprintf(fp, "  \"recovery\": {\n");
    fprintf(fp, "    \"visited_bytes\": %zu,\n", visited_bytes);
    fprintf(fp, "    \"visited_pct\": %d,\n", visited_pct);
    fprintf(fp, "    \"code_bytes\": %zu,\n", code_bytes);
    fprintf(fp, "    \"code_pct\": %d,\n", code_pct);
    fprintf(fp, "    \"data_marked_bytes\": %zu,\n", data_marked_bytes);
    fprintf(fp, "    \"heuristic_targets\": %zu,\n", heuristic_targets);
    fprintf(fp, "    \"synthetic_entries\": %zu,\n", synthetic_entries);
    fprintf(fp, "    \"inline_sites\": %zu,\n", inline_sites);
    fprintf(fp, "    \"inline_generic_sites\": %zu,\n", inline_generic_sites);
    fprintf(fp, "    \"gsos_inline_sites\": %zu,\n", gsos_sites);
    fprintf(fp, "    \"prodos_inline_sites\": %zu,\n", prodos_sites);
    fprintf(fp, "    \"toolbox_sites\": %zu,\n", toolbox_sites);
    fprintf(fp, "    \"external_calls\": %zu\n", external_calls);
    fprintf(fp, "  }");
}

/*===========================================================================
 * Section: cross_references
 *===========================================================================*/

static void emit_cross_references(FILE *fp, const disasm_context_t *ctx) {
    fprintf(fp, "  \"cross_references\": {\n");

    /* Summary counts by type */
    size_t call_count = 0, jump_count = 0, branch_count = 0;
    size_t data_read_count = 0, data_write_count = 0;

    if (ctx->disasm_xref_ctx) {
        /* Count entries by type */
        for (size_t i = 0; i < ctx->disasm_xref_ctx->ref_count; i++) {
            switch (ctx->disasm_xref_ctx->refs[i].type) {
                case DISASM_XREF_CALL:       call_count++; break;
                case DISASM_XREF_JUMP:       jump_count++; break;
                case DISASM_XREF_BRANCH:     branch_count++; break;
                case DISASM_XREF_DATA_READ:  data_read_count++; break;
                case DISASM_XREF_DATA_WRITE: data_write_count++; break;
                default: break;
            }
        }
    }

    fprintf(fp, "    \"summary\": {\n");
    fprintf(fp, "      \"calls\": %zu,\n", call_count);
    fprintf(fp, "      \"jumps\": %zu,\n", jump_count);
    fprintf(fp, "      \"branches\": %zu,\n", branch_count);
    fprintf(fp, "      \"data_reads\": %zu,\n", data_read_count);
    fprintf(fp, "      \"data_writes\": %zu\n", data_write_count);
    fprintf(fp, "    }\n");

    fprintf(fp, "  }");
}

/*===========================================================================
 * Main Export Function
 *===========================================================================*/

/*===========================================================================
 * Section: analyses.  Ledger DSM-09.
 *
 * Four passes -- constant propagation, type inference, switch/case detection
 * and stack-depth tracking -- ran on every disassembly, printed a report at
 * verbosity 2 or 3, and then had their results DESTROYED.  Their query
 * accessors (`constprop_get_value`, `type_infer_get`, `switch_is_case_target`,
 * `switch_get_stats`, `type_infer_get_stats`, `stack_depth_get_stats`, ...)
 * had no caller anywhere outside the file that defined them, so the work was
 * done and thrown away: a human could read the report, nothing could USE it.
 *
 * That is the row's subject in its purest form, and its acceptance was "wire it
 * to a consumer, or delete it and remove the option".  `--export-analysis`
 * already exists and already emits loops, functions and call graphs for
 * downstream tooling; these belong beside them.  Emitting the accessors' output
 * is what gives them a caller.
 *
 * Only the summary counters and the per-address answers the accessors expose
 * are emitted -- not the internal structures -- so this section is a view of
 * the analyses, not a second copy of them.
 *===========================================================================*/
static void emit_analyses(FILE *fp, const disasm_context_t *ctx) {
    fprintf(fp, "  \"analyses\": {\n");

    /* --- constant propagation ------------------------------------------- */
    fprintf(fp, "    \"const_prop\": {\n");
    if (ctx->constprop) {
        size_t consts = 0, loads = 0, branches = 0;
        constprop_get_stats(ctx->constprop, &consts, &loads, &branches);
        fprintf(fp, "      \"available\": true,\n");
        fprintf(fp, "      \"constants\": %zu,\n", consts);
        fprintf(fp, "      \"resolved_loads\": %zu,\n", loads);
        fprintf(fp, "      \"resolved_branches\": %zu,\n", branches);
        fprintf(fp, "      \"registers\": {\n");
        static const struct { const char *name; const_reg_t reg; } regs[] = {
            { "A", CREG_A }, { "X", CREG_X }, { "Y", CREG_Y },
        };
        for (size_t i = 0; i < sizeof(regs) / sizeof(regs[0]); i++) {
            bool known = constprop_is_const(ctx->constprop, regs[i].reg);
            fprintf(fp, "        \"%s\": { \"known\": %s", regs[i].name,
                    known ? "true" : "false");
            if (known) {
                fprintf(fp, ", \"value\": ");
                json_hex(fp, constprop_get_value(ctx->constprop,
                                                 regs[i].reg));
            }
            fprintf(fp, " }%s\n",
                    i + 1 < sizeof(regs) / sizeof(regs[0]) ? "," : "");
        }
        fprintf(fp, "      }\n");
    } else {
        fprintf(fp, "      \"available\": false\n");
    }
    fprintf(fp, "    },\n");

    /* --- type inference -------------------------------------------------- */
    fprintf(fp, "    \"type_inference\": {\n");
    if (ctx->type_ctx) {
        size_t entries = 0, bytes = 0, words = 0, ptrs = 0, arrays = 0, structs = 0;
        type_infer_get_stats(ctx->type_ctx, &entries, &bytes, &words, &ptrs,
                             &arrays, &structs);
        fprintf(fp, "      \"available\": true,\n");
        fprintf(fp, "      \"entries\": %zu,\n", entries);
        fprintf(fp, "      \"bytes\": %zu,\n", bytes);
        fprintf(fp, "      \"words\": %zu,\n", words);
        fprintf(fp, "      \"pointers\": %zu,\n", ptrs);
        fprintf(fp, "      \"arrays\": %zu,\n", arrays);
        fprintf(fp, "      \"structs\": %zu,\n", structs);
        /* Per-address answers, for the addresses the memory map already names.
         * `type_infer_get` and `type_infer_get_confidence` had no caller. */
        fprintf(fp, "      \"typed\": [\n");
        size_t emitted = 0;
        for (size_t i = 0; i < ctx->var_count && emitted < 256; i++) {
            /* `var_info_t` has no single address field; `first_def` is the
             * site the variable was first written, which is the address the
             * type engine keyed on. */
            uint32_t addr = ctx->variables[i].first_def;
            infer_type_t t = type_infer_get(ctx->type_ctx, addr);
            if (t == ITYPE_UNKNOWN) continue;
            if (emitted) fprintf(fp, ",\n");
            fprintf(fp, "        { \"address\": ");
            json_hex(fp, addr);
            fprintf(fp, ", \"type\": \"%s\", \"confidence\": %u }",
                    infer_type_name(t),
                    (unsigned)type_infer_get_confidence(ctx->type_ctx, addr));
            emitted++;
        }
        fprintf(fp, "%s      ]\n", emitted ? "\n" : "");
    } else {
        fprintf(fp, "      \"available\": false\n");
    }
    fprintf(fp, "    },\n");

    /* --- switch / case ---------------------------------------------------- */
    fprintf(fp, "    \"switch_case\": {\n");
    if (ctx->switch_ctx) {
        size_t sw = 0, jt = 0, chains = 0, computed = 0, cases = 0;
        switch_get_stats(ctx->switch_ctx, &sw, &jt, &chains, &computed, &cases);
        fprintf(fp, "      \"available\": true,\n");
        fprintf(fp, "      \"switches\": %zu,\n", sw);
        fprintf(fp, "      \"jump_tables\": %zu,\n", jt);
        fprintf(fp, "      \"compare_chains\": %zu,\n", chains);
        fprintf(fp, "      \"computed\": %zu,\n", computed);
        fprintf(fp, "      \"total_cases\": %zu,\n", cases);
        /* Which known labels are case targets -- `switch_is_case_target` had
         * no caller either. */
        fprintf(fp, "      \"case_targets\": [\n");
        size_t emitted = 0;
        for (size_t i = 0; i < ctx->function_count && emitted < 256; i++) {
            uint32_t addr = ctx->functions[i];   /* a plain address array */
            if (!switch_is_case_target(ctx->switch_ctx, addr)) continue;
            if (emitted) fprintf(fp, ",\n");
            fprintf(fp, "        ");
            json_hex(fp, addr);
            emitted++;
        }
        fprintf(fp, "%s      ]\n", emitted ? "\n" : "");
    } else {
        fprintf(fp, "      \"available\": false\n");
    }
    fprintf(fp, "    },\n");

    /* --- stack depth ------------------------------------------------------ */
    fprintf(fp, "    \"stack_depth\": {\n");
    if (ctx->stack_depth_ctx) {
        size_t events = 0, pushes = 0, pulls = 0, calls = 0, returns = 0;
        stack_depth_get_stats(ctx->stack_depth_ctx, &events, &pushes, &pulls,
                              &calls, &returns);
        fprintf(fp, "      \"available\": true,\n");
        fprintf(fp, "      \"events\": %zu,\n", events);
        fprintf(fp, "      \"pushes\": %zu,\n", pushes);
        fprintf(fp, "      \"pulls\": %zu,\n", pulls);
        fprintf(fp, "      \"calls\": %zu,\n", calls);
        fprintf(fp, "      \"returns\": %zu,\n", returns);
        fprintf(fp, "      \"balanced\": %s\n",
                stack_depth_is_balanced(ctx->stack_depth_ctx) ? "true" : "false");
    } else {
        fprintf(fp, "      \"available\": false\n");
    }
    fprintf(fp, "    }\n");

    fprintf(fp, "  }");
}

bool export_analysis_json(const disasm_context_t *ctx, const char *filename) {
    if (!ctx || !filename) return false;

    FILE *fp = fopen(filename, "w");
    if (!fp) {
        fprintf(stderr, "Error: Cannot open analysis file '%s' for writing\n", filename);
        return false;
    }

    fprintf(fp, "{\n");

    emit_meta(fp, ctx);
    fprintf(fp, ",\n");

    emit_quality(fp, ctx);
    fprintf(fp, ",\n");

    emit_memory_map(fp, ctx);
    fprintf(fp, ",\n");

    emit_functions(fp, ctx);
    fprintf(fp, ",\n");

    emit_call_graph(fp, ctx);
    fprintf(fp, ",\n");

    emit_loops(fp, ctx);
    fprintf(fp, ",\n");

    emit_patterns(fp, ctx);
    fprintf(fp, ",\n");

    emit_variables(fp, ctx);
    fprintf(fp, ",\n");

    emit_strings(fp, ctx);
    fprintf(fp, ",\n");

    emit_data_structures(fp, ctx);
    fprintf(fp, ",\n");

    emit_equates(fp, ctx);
    fprintf(fp, ",\n");

    emit_hardware(fp, ctx);
    fprintf(fp, ",\n");

    emit_call_sites(fp, ctx);
    fprintf(fp, ",\n");

    emit_recovery(fp, ctx);
    fprintf(fp, ",\n");

    emit_analyses(fp, ctx);
    fprintf(fp, ",\n");

    emit_cross_references(fp, ctx);
    fprintf(fp, "\n");

    fprintf(fp, "}\n");

    fclose(fp);
    return true;
}
