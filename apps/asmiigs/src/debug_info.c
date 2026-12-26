/**
 * @file debug_info.c
 * @brief Debug symbol file generation implementation
 */

#include "debug_info.h"
#include "asmiigs.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

/*===========================================================================*/

static void json_escape(FILE *fp, const char *str) {
    if (!str) return;
    while (*str) {
        if (*str == '"') fprintf(fp, "\\\"");
        else if (*str == '\\') fprintf(fp, "\\\\");
        else if (*str == '\n') fprintf(fp, "\\n");
        else if (*str == '\r') fprintf(fp, "\\r");
        else if (*str == '\t') fprintf(fp, "\\t");
        else if ((unsigned char)*str < 32) fprintf(fp, "\\u%04x", (unsigned char)*str);
        else fputc(*str, fp);
        str++;
    }
}

static const char *symbol_type_name(symbol_type_t type) {
    switch (type) {
        case SYM_LABEL: return "LABEL";
        case SYM_EQUATE: return "EQU";
        case SYM_SET: return "SET";
        case SYM_ENTRY: return "ENTRY";
        case SYM_PROC: return "PROC";
        case SYM_LOCAL: return "LOCAL";
        case SYM_PRIVATE: return "PRIVATE";
        case SYM_SEGMENT: return "SEGMENT";
        default: return "OTHER";
    }
}

static bool debug_info_reserve_files(codegen_t *gen, size_t needed) {
    size_t new_cap;
    debug_source_file_t *files;

    if (!gen) return false;
    if (needed <= gen->debug_file_cap) return true;

    new_cap = gen->debug_file_cap ? gen->debug_file_cap * 2 : 8;
    while (new_cap < needed) new_cap *= 2;

    files = (debug_source_file_t *)realloc(gen->debug_files,
                                           new_cap * sizeof(debug_source_file_t));
    if (!files) return false;

    gen->debug_files = files;
    gen->debug_file_cap = new_cap;
    return true;
}

static bool debug_info_reserve_lines(codegen_t *gen, size_t needed) {
    size_t new_cap;
    debug_source_line_t *lines;

    if (!gen) return false;
    if (needed <= gen->debug_line_cap) return true;

    new_cap = gen->debug_line_cap ? gen->debug_line_cap * 2 : 128;
    while (new_cap < needed) new_cap *= 2;

    lines = (debug_source_line_t *)realloc(gen->debug_lines,
                                           new_cap * sizeof(debug_source_line_t));
    if (!lines) return false;

    gen->debug_lines = lines;
    gen->debug_line_cap = new_cap;
    return true;
}

static int debug_info_find_file_index_const(const codegen_t *gen, const char *file) {
    size_t i;

    if (!gen || !file || !*file) return -1;
    for (i = 0; i < gen->debug_file_count; i++) {
        if (gen->debug_files[i].path &&
            strcmp(gen->debug_files[i].path, file) == 0) {
            return (int)i;
        }
    }
    return -1;
}

static int debug_info_find_or_add_file(codegen_t *gen, const char *file) {
    char *dup;
    int existing;

    if (!gen || !file || !*file) return -1;

    existing = debug_info_find_file_index_const(gen, file);
    if (existing >= 0) return existing;

    if (!debug_info_reserve_files(gen, gen->debug_file_count + 1)) return -1;

    dup = (char *)malloc(strlen(file) + 1);
    if (!dup) return -1;
    memcpy(dup, file, strlen(file) + 1);

    gen->debug_files[gen->debug_file_count].path = dup;
    gen->debug_file_count++;
    return (int)(gen->debug_file_count - 1);
}

/* Ledger ASM-221: the number the object gives the segment (an ORCA object leaves an
 * empty ~MAIN out and numbers the later segments one lower). */
static unsigned debug_info_out_segnum(const codegen_t *gen, uint16_t segment) {
    return (gen && gen->omit_seg_num && segment > gen->omit_seg_num)
        ? (unsigned)segment - 1u : (unsigned)segment;
}

static const char *debug_info_segment_name(const codegen_t *gen, uint16_t segment) {
    size_t i;

    if (!gen || !gen->out_omf) return NULL;
    for (i = 0; i < gen->out_omf->segment_count; i++) {
        const omf_segment_t *seg = &gen->out_omf->segments[i];
        if (seg->seg_num == segment) {
            return seg->seg_name;
        }
    }
    return NULL;
}

static void debug_write_flag_words(FILE *fp, uint16_t flags) {
    if (!fp) return;
    if (flags & ROSETTA_DEBUG_LINE_FLAG_STMT) {
        fputs(" stmt", fp);
    }
}

void debug_info_reset(codegen_t *gen) {
    size_t i;

    if (!gen) return;

    for (i = 0; i < gen->debug_file_count; i++) {
        free(gen->debug_files[i].path);
        gen->debug_files[i].path = NULL;
    }
    free(gen->debug_files);
    gen->debug_files = NULL;
    gen->debug_file_count = 0;
    gen->debug_file_cap = 0;

    free(gen->debug_lines);
    gen->debug_lines = NULL;
    gen->debug_line_count = 0;
    gen->debug_line_cap = 0;
}

void debug_info_free(codegen_t *gen) {
    debug_info_reset(gen);
}

int debug_info_record_line(codegen_t *gen, const char *file, uint32_t line,
                           uint16_t column, uint16_t flags) {
    debug_source_line_t *entry;
    int file_index;

    if (!gen || !gen->emit_debug_info || !file || !*file || line == 0) {
        return 0;
    }

    file_index = debug_info_find_or_add_file(gen, file);
    if (file_index < 0) return -1;

    if (!debug_info_reserve_lines(gen, gen->debug_line_count + 1)) return -1;

    if (gen->debug_line_count > 0) {
        debug_source_line_t *prev = &gen->debug_lines[gen->debug_line_count - 1];
        if (prev->segment == gen->segment &&
            prev->address == gen->pc &&
            prev->file_index == (uint32_t)file_index &&
            prev->line == line &&
            prev->column == column &&
            prev->flags == flags) {
            return 0;
        }
    }

    entry = &gen->debug_lines[gen->debug_line_count++];
    entry->segment = gen->segment;
    entry->address = gen->pc;
    entry->file_index = (uint32_t)file_index;
    entry->line = line;
    entry->column = column;
    entry->flags = flags;
    return 0;
}

/*===========================================================================*/

debug_format_t debug_parse_format(const char *str) {
    if (!str) return DEBUG_FORMAT_ROSETTA;

    char buf[16];
    size_t i = 0;
    while (*str && i < 15) {
        buf[i++] = (char)tolower(*str++);
    }
    buf[i] = '\0';

    if (strstr(buf, "json") || strstr(buf, "rosetta")) return DEBUG_FORMAT_ROSETTA;
    if (strstr(buf, "gsbug") || strstr(buf, "orca")) return DEBUG_FORMAT_GSBUG;
    if (strstr(buf, "mame")) return DEBUG_FORMAT_MAME;
    if (strstr(buf, "vice")) return DEBUG_FORMAT_VICE;

    return DEBUG_FORMAT_ROSETTA;
}

/*===========================================================================*/

typedef struct {
    FILE *fp;
    bool first;
    const codegen_t *gen;   /* ASM-221: segment numbers */
} json_ctx_t;

static bool json_symbol_cb(symbol_t *sym, void *user_data) {
    json_ctx_t *ctx = (json_ctx_t*)user_data;

    if (sym->type == SYM_UNDEFINED) return true;

    if (!ctx->first) fprintf(ctx->fp, ",\n");
    ctx->first = false;

    fprintf(ctx->fp, "    { \"name\": \"");
    json_escape(ctx->fp, sym->name);
    fprintf(ctx->fp, "\", \"addr\": %u", sym->value);

    if (sym->type == SYM_EQUATE) fprintf(ctx->fp, ", \"type\": \"equ\"");
    else if (sym->type == SYM_LABEL) fprintf(ctx->fp, ", \"type\": \"label\"");
    else fprintf(ctx->fp, ", \"type\": \"other\"");

    if (sym->file) {
        fprintf(ctx->fp, ", \"file\": \"");
        json_escape(ctx->fp, sym->file);
        fprintf(ctx->fp, "\"");
    }

    if (sym->line > 0) {
        fprintf(ctx->fp, ", \"line\": %u", sym->line);
    }

    if (sym->segment > 0) {
        fprintf(ctx->fp, ", \"segment\": %u", debug_info_out_segnum(ctx->gen, sym->segment));
    }

    fprintf(ctx->fp, " } ");
    return true;
}

static int write_json(const char *filename, codegen_t *gen) {
    FILE *fp = fopen(filename, "w");
    if (!fp) return -1;

    fprintf(fp, "{\n");
    fprintf(fp, "  \"version\": \"1.0\",\n");
    fprintf(fp, "  \"tool\": \"asmiigs\",\n");
    if (gen->project_name[0]) {
        fprintf(fp, "  \"project\": \"");
        json_escape(fp, gen->project_name);
        fprintf(fp, "\",\n");
    }

    fprintf(fp, "  \"symbols\": [\n");

    json_ctx_t ctx = { .fp = fp, .first = true, .gen = gen };
    symtab_iterate(gen->symbols, json_symbol_cb, &ctx);

    fprintf(fp, "\n  ]\n");
    fprintf(fp, "}\n");

    fclose(fp);
    return 0;
}

/*===========================================================================*/

static bool mame_symbol_cb(symbol_t *sym, void *user_data) {
    FILE *fp = (FILE*)user_data;

    if (sym->type != SYM_LABEL && sym->type != SYM_EQUATE && sym->type != SYM_ENTRY) return true;

    fprintf(fp, "al %06X .%s\n", sym->value, sym->name);
    return true;
}

static int write_mame(const char *filename, codegen_t *gen) {
    FILE *fp = fopen(filename, "w");
    if (!fp) return -1;

    symtab_iterate(gen->symbols, mame_symbol_cb, fp);

    fclose(fp);
    return 0;
}

/*===========================================================================*/

static bool gsbug_symbol_cb(symbol_t *sym, void *user_data) {
    FILE *fp = (FILE*)user_data;

    if (sym->type != SYM_LABEL && sym->type != SYM_ENTRY) return true;

    fprintf(fp, "define %s %06X\n", sym->name, sym->value);
    return true;
}

static int write_gsbug(const char *filename, codegen_t *gen) {
    FILE *fp = fopen(filename, "w");
    if (!fp) return -1;

    symtab_iterate(gen->symbols, gsbug_symbol_cb, fp);

    fclose(fp);
    return 0;
}

/*===========================================================================*/

typedef struct {
    FILE *fp;
    const codegen_t *gen;
    bool first;
} rosetta_symbol_ctx_t;

/* Scoped assembler keys are an implementation detail. Sidecars are consumed
 * by humans and agents, so expose the source spelling while retaining the
 * collision-proof key as explicit instrumentation. */
static const char *debug_source_symbol_name(const char *name) {
    if (!name || name[0] != '_' || name[1] != 's') return name;
    const char *p = name + 2;
    if (!isdigit((unsigned char)*p)) return name;
    while (isdigit((unsigned char)*p)) p++;
    if (*p++ != '_') return name;
    if (*p == 'l') {
        const char *q = ++p;
        while (isdigit((unsigned char)*p)) p++;
        if (p == q || *p++ != '_') return name;
    }
    return *p ? p : name;
}

static bool collect_symbol_file_cb(symbol_t *sym, void *user_data) {
    codegen_t *gen = (codegen_t *)user_data;

    if (!gen || !sym) return true;
    if (!(sym->flags & SYMF_DEFINED) || sym->type == SYM_UNDEFINED) return true;
    if (sym->file && *sym->file) {
        (void)debug_info_find_or_add_file(gen, sym->file);
    }
    return true;
}

static bool write_rosetta_symbol_cb(symbol_t *sym, void *user_data) {
    rosetta_symbol_ctx_t *ctx = (rosetta_symbol_ctx_t *)user_data;
    const char *seg_name;
    int file_index;
    const char *display_name;

    if (!ctx || !ctx->fp || !sym) return true;
    if (!(sym->flags & SYMF_DEFINED) || sym->type == SYM_UNDEFINED) return true;

    seg_name = debug_info_segment_name(ctx->gen, sym->segment);
    file_index = debug_info_find_file_index_const(ctx->gen, sym->file);
    /* EQU aliases otherwise have no user-facing entry at all; labels retain
     * their canonical scoped key because downstream debuggers use it to
     * distinguish repeated local labels. */
    display_name = (sym->type == SYM_EQUATE)
        ? debug_source_symbol_name(sym->name) : sym->name;

    fprintf(ctx->fp, "  symbol \"");
    json_escape(ctx->fp, display_name);
    fprintf(ctx->fp, "\" type %s", symbol_type_name(sym->type));
    if (seg_name && *seg_name) {
        fprintf(ctx->fp, " segment \"");
        json_escape(ctx->fp, seg_name);
        fprintf(ctx->fp, "\"");
        if (sym->segment > 0) {
            fprintf(ctx->fp, " segnum %u", debug_info_out_segnum(ctx->gen, sym->segment));
        }
    }
    fprintf(ctx->fp, " addr $%06X", sym->value);
    if (file_index >= 0) {
        fprintf(ctx->fp, " file %d", file_index);
    }
    if (sym->line > 0) {
        fprintf(ctx->fp, " line %u", sym->line);
    }
    if (sym->flags & SYMF_EXPORTED) {
        fputs(" export", ctx->fp);
    }
    if (display_name != sym->name) {
        fputs(" scope-key \"", ctx->fp);
        json_escape(ctx->fp, sym->name);
        fputc('"', ctx->fp);
    }
    fputc('\n', ctx->fp);

    ctx->first = false;
    return true;
}

int debug_write_rosetta_sidecar(const char *filename, const codegen_t *gen,
                                const char *input_file) {
    FILE *fp;
    size_t i;
    uint16_t current_segment = 0xFFFFu;

    if (!filename || !gen) return -1;

    fp = fopen(filename, "w");
    if (!fp) return -1;

    symtab_iterate((symbol_table_t *)gen->symbols, collect_symbol_file_cb, (void *)gen);

    fprintf(fp, ".debug_info\n");
    fprintf(fp, "  producer \"Rosetta asmiigs %s\"\n", ASMIIGS_VERSION_STRING);
    if (input_file && *input_file) {
        fprintf(fp, "  input \"");
        json_escape(fp, input_file);
        fprintf(fp, "\"\n");
    }
    fprintf(fp, "  cpu \"%s\"\n", lib65816_cpu_name(gen->cpu_target));

    fprintf(fp, "\n.debug_files\n");
    for (i = 0; i < gen->debug_file_count; i++) {
        fprintf(fp, "  file %zu \"", i);
        json_escape(fp, gen->debug_files[i].path);
        fprintf(fp, "\"\n");
    }

    fprintf(fp, "\n.debug_lines\n");
    for (i = 0; i < gen->debug_line_count; i++) {
        const debug_source_line_t *entry = &gen->debug_lines[i];
        const char *seg_name = debug_info_segment_name(gen, entry->segment);

        if (entry->segment != current_segment) {
            current_segment = entry->segment;
            fprintf(fp, "  segment \"");
            json_escape(fp, seg_name ? seg_name : "~UNKNOWN");
            fprintf(fp, "\" num %u\n", debug_info_out_segnum(gen, entry->segment));
        }

        fprintf(fp, "  addr $%06X file %u line %u column %u",
                entry->address, entry->file_index, entry->line, entry->column);
        debug_write_flag_words(fp, entry->flags);
        fputc('\n', fp);
    }

    fprintf(fp, "\n.debug_symbols\n");
    {
        rosetta_symbol_ctx_t ctx = { fp, gen, true };
        symtab_iterate((symbol_table_t *)gen->symbols, write_rosetta_symbol_cb, &ctx);
    }

    fclose(fp);
    return 0;
}

/*===========================================================================*/

int debug_write_file(const char *filename, codegen_t *gen, debug_format_t format) {
    if (!filename || !gen) return -1;

    switch (format) {
        case DEBUG_FORMAT_ROSETTA:
            return write_json(filename, gen);
        case DEBUG_FORMAT_MAME:
        case DEBUG_FORMAT_VICE:
            return write_mame(filename, gen);
        case DEBUG_FORMAT_GSBUG:
            return write_gsbug(filename, gen);
        default:
            return -1;
    }
}
