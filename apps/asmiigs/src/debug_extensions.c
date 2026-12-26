/**
 * @file debug_extensions.c
 * @brief Rosetta Debug Extensions Implementation
 *
 * Full implementation of Rosetta debug directives for IIgs development.
 */

#include "debug_extensions.h"
#include "lib65816_symbols.h"
#include "lib65816_opcodes.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/*===========================================================================
 * Symbol Iteration Helpers (for callback-based iteration)
 *===========================================================================*/

/* Context for binary symbol writing */
typedef struct {
    FILE *fp;
    int count;
} symbol_write_ctx_t;

/* Callback for writing symbols in binary format */
static bool write_symbol_binary_cb(symbol_t *sym, void *user_data) {
    symbol_write_ctx_t *ctx = (symbol_write_ctx_t *)user_data;
    uint32_t addr = sym->value;
    fwrite(&addr, 4, 1, ctx->fp);

    uint8_t name_len = (uint8_t)strlen(sym->name);
    fwrite(&name_len, 1, 1, ctx->fp);
    fwrite(sym->name, 1, name_len, ctx->fp);

    uint8_t type = (sym->flags & SYMF_EXPORTED) ? 0 : 1;
    fwrite(&type, 1, 1, ctx->fp);
    ctx->count++;
    return true;  /* Continue iteration */
}

/* Context for JSON symbol writing */
typedef struct {
    FILE *fp;
    bool first;
} symbol_json_ctx_t;

/* Callback for writing symbols in JSON format */
static bool write_symbol_json_cb(symbol_t *sym, void *user_data) {
    symbol_json_ctx_t *ctx = (symbol_json_ctx_t *)user_data;
    if (!ctx->first) fprintf(ctx->fp, ",\n");
    ctx->first = false;
    fprintf(ctx->fp, "    {\"name\": \"%s\", \"address\": %u, \"type\": \"%s\"}",
            sym->name, sym->value,
            (sym->flags & SYMF_EXPORTED) ? "code" : "data");
    return true;
}

/* Callback for writing symbols in MAME format */
static bool write_symbol_mame_cb(symbol_t *sym, void *user_data) {
    FILE *fp = (FILE *)user_data;
    fprintf(fp, "%06X %s\n", sym->value, sym->name);
    return true;
}

/*===========================================================================
 * ProDOS MLI Command Database (Full)
 *===========================================================================*/

typedef struct {
    uint8_t     call_num;
    const char *name;
    const char *warning;        /* NULL if no IIgs compatibility issue */
    uint8_t     param_count;    /* Expected parameter count */
} mli_command_t;

static const mli_command_t mli_commands[] = {
    /* Housekeeping Calls */
    {0x40, "ALLOC_INTERRUPT",    "May conflict with IIgs interrupt handling", 2},
    {0x41, "DEALLOC_INTERRUPT",  "May conflict with IIgs interrupt handling", 1},

    /* Filing Calls - Pathname Operations */
    {0xC0, "CREATE",             NULL, 7},
    {0xC1, "DESTROY",            NULL, 1},
    {0xC2, "RENAME",             NULL, 2},
    {0xC3, "SET_FILE_INFO",      NULL, 7},
    {0xC4, "GET_FILE_INFO",      NULL, 10},
    {0xC5, "ON_LINE",            NULL, 2},
    {0xC6, "SET_PREFIX",         NULL, 1},
    {0xC7, "GET_PREFIX",         NULL, 1},

    /* Filing Calls - File Operations */
    {0xC8, "OPEN",               NULL, 3},
    {0xC9, "NEWLINE",            NULL, 3},
    {0xCA, "READ",               NULL, 4},
    {0xCB, "WRITE",              NULL, 4},
    {0xCC, "CLOSE",              NULL, 1},
    {0xCD, "FLUSH",              NULL, 1},
    {0xCE, "SET_MARK",           NULL, 2},
    {0xCF, "GET_MARK",           NULL, 2},
    {0xD0, "SET_EOF",            NULL, 2},
    {0xD1, "GET_EOF",            NULL, 2},
    {0xD2, "SET_BUF",            NULL, 2},
    {0xD3, "GET_BUF",            NULL, 2},

    /* System Calls */
    {0x65, "QUIT",               "May not return to expected environment under GS/OS", 4},
    {0x80, "READ_BLOCK",         "Bypasses FST - use GS/OS for HFS volumes", 3},
    {0x81, "WRITE_BLOCK",        "Bypasses FST - use GS/OS for HFS volumes", 3},
    {0x82, "GET_TIME",           NULL, 0},

    /* ProDOS 8 v2.x Calls */
    {0x42, "READ_BLOCK",         "Bypasses FST - use GS/OS for HFS volumes", 3},
    {0x43, "WRITE_BLOCK",        "Bypasses FST - use GS/OS for HFS volumes", 3},

    /* Utility Calls */
    {0x8A, "GET_FILE_INFO_GS",   NULL, 0},  /* GS/OS extension marker */

    /* End marker */
    {0x00, NULL, NULL, 0}
};

/**
 * @brief Look up MLI command info
 */
const mli_command_t *mli_lookup(uint8_t call_num) {
    for (int i = 0; mli_commands[i].name != NULL; i++) {
        if (mli_commands[i].call_num == call_num) {
            return &mli_commands[i];
        }
    }
    return NULL;
}

/**
 * @brief Get MLI warning message (if any)
 */
const char *mli_get_warning(uint8_t call_num) {
    const mli_command_t *cmd = mli_lookup(call_num);
    return cmd ? cmd->warning : NULL;
}

/**
 * @brief Get MLI command name
 */
const char *mli_get_name(uint8_t call_num) {
    const mli_command_t *cmd = mli_lookup(call_num);
    return cmd ? cmd->name : "UNKNOWN";
}

/*===========================================================================
 * Initialization / Cleanup
 *===========================================================================*/

void rosetta_ext_init(rosetta_extensions_t *ext) {
    if (!ext) return;
    memset(ext, 0, sizeof(*ext));
    ext->timing.current = -1;
    ext->resources.current = -1;
    ext->emulate.current = -1;
}

void rosetta_ext_free(rosetta_extensions_t *ext) {
    if (!ext) return;
    if (ext->resources.data_buffer) {
        free(ext->resources.data_buffer);
        ext->resources.data_buffer = NULL;
    }
}

/*===========================================================================
 * Debug Point Functions
 *===========================================================================*/

int rosetta_ext_add_breakpoint(rosetta_extensions_t *ext, uint32_t addr,
                                const char *condition) {
    if (!ext || ext->debug.breakpoint_count >= 256) return -1;

    debug_breakpoint_t *bp = &ext->debug.breakpoints[ext->debug.breakpoint_count++];
    bp->address = addr;
    bp->enabled = true;
    bp->hit_count = 0;

    if (condition && *condition) {
        strncpy(bp->condition, condition, sizeof(bp->condition) - 1);
        bp->condition[sizeof(bp->condition) - 1] = '\0';
        bp->is_conditional = true;
    } else {
        bp->condition[0] = '\0';
        bp->is_conditional = false;
    }

    return ext->debug.breakpoint_count - 1;
}

int rosetta_ext_add_watchpoint(rosetta_extensions_t *ext, uint32_t addr,
                                uint8_t size, uint8_t flags, const char *name) {
    if (!ext || ext->debug.watchpoint_count >= 256) return -1;

    debug_watchpoint_t *wp = &ext->debug.watchpoints[ext->debug.watchpoint_count++];
    wp->address = addr;
    wp->size = size ? size : 1;
    wp->flags = flags ? flags : 3; /* Default: read+write */
    wp->enabled = true;

    if (name && *name) {
        strncpy(wp->name, name, sizeof(wp->name) - 1);
        wp->name[sizeof(wp->name) - 1] = '\0';
    } else {
        snprintf(wp->name, sizeof(wp->name), "watch_%06X", addr);
    }

    return ext->debug.watchpoint_count - 1;
}

int rosetta_ext_add_tracepoint(rosetta_extensions_t *ext, uint32_t addr,
                                const char *message) {
    if (!ext || ext->debug.tracepoint_count >= 256) return -1;

    debug_tracepoint_t *tp = &ext->debug.tracepoints[ext->debug.tracepoint_count++];
    tp->address = addr;
    tp->log_regs = true;
    tp->log_stack = false;

    if (message && *message) {
        strncpy(tp->message, message, sizeof(tp->message) - 1);
        tp->message[sizeof(tp->message) - 1] = '\0';
    } else {
        snprintf(tp->message, sizeof(tp->message), "Trace at $%06X", addr);
    }

    return ext->debug.tracepoint_count - 1;
}

/*===========================================================================
 * Timing Region Functions
 *===========================================================================*/

int rosetta_ext_timing_start(rosetta_extensions_t *ext, uint32_t addr,
                              const char *label) {
    if (!ext || ext->timing.region_count >= 64) return -1;

    /* Check for already open timing region */
    if (ext->timing.current >= 0) {
        /* Auto-close the previous region */
        rosetta_ext_timing_end(ext, addr);
    }

    timing_region_t *region = &ext->timing.regions[ext->timing.region_count];
    region->start_addr = addr;
    region->end_addr = 0;
    region->min_cycles = 0;
    region->max_cycles = 0;
    region->is_open = true;

    if (label && *label) {
        strncpy(region->label, label, sizeof(region->label) - 1);
        region->label[sizeof(region->label) - 1] = '\0';
    } else {
        snprintf(region->label, sizeof(region->label), "timing_%d",
                 ext->timing.region_count);
    }

    ext->timing.current = ext->timing.region_count;
    ext->timing.region_count++;

    return ext->timing.current;
}

int rosetta_ext_timing_end(rosetta_extensions_t *ext, uint32_t addr) {
    if (!ext || ext->timing.current < 0) return -1;

    timing_region_t *region = &ext->timing.regions[ext->timing.current];
    region->end_addr = addr;
    region->is_open = false;

    /* Cycle counting would be done here if we had code analysis */

    int closed = ext->timing.current;
    ext->timing.current = -1;

    return closed;
}

/*===========================================================================
 * ROM Patch Functions
 *===========================================================================*/

int rosetta_ext_add_patch(rosetta_extensions_t *ext, uint32_t addr,
                           const uint8_t *data, int size,
                           const uint8_t *mask, bool has_mask) {
    if (!ext || ext->patches.patch_count >= 256) return -1;
    if (!data || size <= 0 || size > 32) return -1;

    rom_patch_t *patch = &ext->patches.patches[ext->patches.patch_count++];
    patch->address = addr;
    patch->size = size;
    patch->has_mask = has_mask;

    memcpy(patch->data, data, size);
    if (has_mask && mask) {
        memcpy(patch->mask, mask, size);
    } else {
        memset(patch->mask, 0xFF, size);
    }

    patch->comment[0] = '\0';

    return ext->patches.patch_count - 1;
}

/*===========================================================================
 * Peripheral Manifest Functions
 *===========================================================================*/

int rosetta_ext_add_peripheral(rosetta_extensions_t *ext, const char *name,
                                const char *options) {
    if (!ext || !name || !*name) return -1;
    if (ext->peripherals.entry_count >= 64) return -1;

    peripheral_entry_t *entry = &ext->peripherals.entries[ext->peripherals.entry_count++];
    strncpy(entry->name, name, sizeof(entry->name) - 1);
    entry->name[sizeof(entry->name) - 1] = '\0';

    if (options && *options) {
        strncpy(entry->options, options, sizeof(entry->options) - 1);
        entry->options[sizeof(entry->options) - 1] = '\0';
    } else {
        entry->options[0] = '\0';
    }

    return ext->peripherals.entry_count - 1;
}

/*===========================================================================
 * Resource Functions
 *===========================================================================*/

int rosetta_ext_resource_begin(rosetta_extensions_t *ext, uint32_t type,
                                uint16_t id, uint16_t attrs, const char *name) {
    if (!ext || ext->resources.entry_count >= 256) return -1;

    /* Initialize data buffer if needed */
    if (!ext->resources.data_buffer) {
        ext->resources.data_capacity = 65536; /* 64KB initial */
        ext->resources.data_buffer = malloc(ext->resources.data_capacity);
        if (!ext->resources.data_buffer) return -1;
        ext->resources.data_size = 0;
    }

    resource_entry_t *entry = &ext->resources.entries[ext->resources.entry_count];
    entry->type = type;
    entry->id = id;
    entry->attrs = attrs;
    entry->data_offset = (uint32_t)ext->resources.data_size;
    entry->data_size = 0;

    if (name && *name) {
        strncpy(entry->name, name, sizeof(entry->name) - 1);
        entry->name[sizeof(entry->name) - 1] = '\0';
    } else {
        entry->name[0] = '\0';
    }

    ext->resources.current = ext->resources.entry_count;
    ext->resources.entry_count++;
    ext->resources.active = true;

    return ext->resources.current;
}

int rosetta_ext_resource_data(rosetta_extensions_t *ext,
                               const uint8_t *data, size_t size) {
    if (!ext || !ext->resources.active || ext->resources.current < 0) return -1;
    if (!data || size == 0) return 0;

    /* Grow buffer if needed */
    while (ext->resources.data_size + size > ext->resources.data_capacity) {
        size_t new_cap = ext->resources.data_capacity * 2;
        uint8_t *new_buf = realloc(ext->resources.data_buffer, new_cap);
        if (!new_buf) return -1;
        ext->resources.data_buffer = new_buf;
        ext->resources.data_capacity = new_cap;
    }

    /* Copy data */
    memcpy(ext->resources.data_buffer + ext->resources.data_size, data, size);
    ext->resources.data_size += size;

    /* Update current resource size */
    ext->resources.entries[ext->resources.current].data_size += (uint32_t)size;

    return 0;
}

int rosetta_ext_resource_end(rosetta_extensions_t *ext) {
    if (!ext || !ext->resources.active) return -1;

    ext->resources.active = false;
    int closed = ext->resources.current;
    ext->resources.current = -1;

    return closed;
}

/*===========================================================================
 * Emulate Functions
 *===========================================================================*/

int rosetta_ext_emulate_begin(rosetta_extensions_t *ext, uint32_t addr,
                               bool verify, bool trace, bool cycles, bool memory) {
    if (!ext || ext->emulate.block_count >= 32) return -1;

    emulate_block_t *block = &ext->emulate.blocks[ext->emulate.block_count];
    block->start_addr = addr;
    block->end_addr = 0;
    block->verify = verify;
    block->trace = trace;
    block->cycles = cycles;
    block->memory = memory;
    block->exec_cycles = 0;
    block->completed = false;
    block->timed_out = false;
    block->final_pc = 0;
    block->verify_passed = true;
    block->verify_fail_mask = 0;

    /* Clear expected state */
    memset(&block->expected, 0, sizeof(block->expected));

    ext->emulate.current = ext->emulate.block_count;
    ext->emulate.block_count++;
    ext->emulate.in_block = true;

    return ext->emulate.current;
}

int rosetta_ext_emulate_end(rosetta_extensions_t *ext, uint32_t addr) {
    if (!ext || !ext->emulate.in_block || ext->emulate.current < 0) return -1;

    emulate_block_t *block = &ext->emulate.blocks[ext->emulate.current];
    block->end_addr = addr;

    int closed = ext->emulate.current;
    ext->emulate.in_block = false;
    ext->emulate.current = -1;

    return closed;
}

/*===========================================================================
 * Output Functions - Debug Symbols
 *===========================================================================*/

static int write_debug_symbols_rosetta(rosetta_extensions_t *ext,
                                        symbol_table_t *symbols,
                                        FILE *fp) {
    /* Rosetta binary format:
     * Header: "RSY1" (4 bytes)
     * Symbol count: 4 bytes (little-endian)
     * Breakpoint count: 2 bytes
     * Watchpoint count: 2 bytes
     * Tracepoint count: 2 bytes
     *
     * For each symbol:
     *   Address: 4 bytes
     *   Name length: 1 byte
     *   Name: variable
     *   Type: 1 byte (0=code, 1=data, 2=equate)
     *
     * For each breakpoint/watchpoint/tracepoint:
     *   Address: 4 bytes
     *   Flags: 1 byte
     *   Message/condition length: 1 byte
     *   Message/condition: variable
     */

    /* Write header */
    fwrite("RSY1", 1, 4, fp);

    /* Write symbol count */
    uint32_t sym_count = symbols ? (uint32_t)symbols->symbol_count : 0;
    fwrite(&sym_count, 4, 1, fp);

    /* Write debug point counts */
    uint16_t bp_count = (uint16_t)ext->debug.breakpoint_count;
    uint16_t wp_count = (uint16_t)ext->debug.watchpoint_count;
    uint16_t tp_count = (uint16_t)ext->debug.tracepoint_count;
    fwrite(&bp_count, 2, 1, fp);
    fwrite(&wp_count, 2, 1, fp);
    fwrite(&tp_count, 2, 1, fp);

    /* Write symbols using callback */
    if (symbols) {
        symbol_write_ctx_t ctx = { fp, 0 };
        symtab_iterate(symbols, write_symbol_binary_cb, &ctx);
    }

    /* Write breakpoints */
    for (int i = 0; i < ext->debug.breakpoint_count; i++) {
        debug_breakpoint_t *bp = &ext->debug.breakpoints[i];
        fwrite(&bp->address, 4, 1, fp);

        uint8_t flags = bp->is_conditional ? 1 : 0;
        fwrite(&flags, 1, 1, fp);

        uint8_t len = (uint8_t)strlen(bp->condition);
        fwrite(&len, 1, 1, fp);
        if (len > 0) fwrite(bp->condition, 1, len, fp);
    }

    /* Write watchpoints */
    for (int i = 0; i < ext->debug.watchpoint_count; i++) {
        debug_watchpoint_t *wp = &ext->debug.watchpoints[i];
        fwrite(&wp->address, 4, 1, fp);

        uint8_t flags = wp->flags | (wp->size << 4);
        fwrite(&flags, 1, 1, fp);

        uint8_t len = (uint8_t)strlen(wp->name);
        fwrite(&len, 1, 1, fp);
        if (len > 0) fwrite(wp->name, 1, len, fp);
    }

    /* Write tracepoints */
    for (int i = 0; i < ext->debug.tracepoint_count; i++) {
        debug_tracepoint_t *tp = &ext->debug.tracepoints[i];
        fwrite(&tp->address, 4, 1, fp);

        uint8_t flags = (tp->log_regs ? 1 : 0) | (tp->log_stack ? 2 : 0);
        fwrite(&flags, 1, 1, fp);

        uint8_t len = (uint8_t)strlen(tp->message);
        fwrite(&len, 1, 1, fp);
        if (len > 0) fwrite(tp->message, 1, len, fp);
    }

    return 0;
}

static int write_debug_symbols_json(rosetta_extensions_t *ext,
                                     symbol_table_t *symbols,
                                     FILE *fp) {
    fprintf(fp, "{\n");
    fprintf(fp, "  \"format\": \"rosetta-debug-v1\",\n");

    /* Symbols */
    fprintf(fp, "  \"symbols\": [\n");
    if (symbols) {
        symbol_json_ctx_t ctx = { fp, true };
        symtab_iterate(symbols, write_symbol_json_cb, &ctx);
    }
    fprintf(fp, "\n  ],\n");

    /* Breakpoints */
    fprintf(fp, "  \"breakpoints\": [\n");
    for (int i = 0; i < ext->debug.breakpoint_count; i++) {
        debug_breakpoint_t *bp = &ext->debug.breakpoints[i];
        if (i > 0) fprintf(fp, ",\n");
        fprintf(fp, "    {\"address\": %u", bp->address);
        if (bp->is_conditional) {
            fprintf(fp, ", \"condition\": \"%s\"", bp->condition);
        }
        fprintf(fp, "}");
    }
    fprintf(fp, "\n  ],\n");

    /* Watchpoints */
    fprintf(fp, "  \"watchpoints\": [\n");
    for (int i = 0; i < ext->debug.watchpoint_count; i++) {
        debug_watchpoint_t *wp = &ext->debug.watchpoints[i];
        if (i > 0) fprintf(fp, ",\n");
        fprintf(fp, "    {\"address\": %u, \"size\": %d, \"name\": \"%s\", \"access\": \"%s%s\"}",
                wp->address, wp->size, wp->name,
                (wp->flags & 1) ? "r" : "",
                (wp->flags & 2) ? "w" : "");
    }
    fprintf(fp, "\n  ],\n");

    /* Tracepoints */
    fprintf(fp, "  \"tracepoints\": [\n");
    for (int i = 0; i < ext->debug.tracepoint_count; i++) {
        debug_tracepoint_t *tp = &ext->debug.tracepoints[i];
        if (i > 0) fprintf(fp, ",\n");
        fprintf(fp, "    {\"address\": %u, \"message\": \"%s\"}",
                tp->address, tp->message);
    }
    fprintf(fp, "\n  ],\n");

    /* Timing regions */
    fprintf(fp, "  \"timing_regions\": [\n");
    for (int i = 0; i < ext->timing.region_count; i++) {
        timing_region_t *region = &ext->timing.regions[i];
        if (i > 0) fprintf(fp, ",\n");
        fprintf(fp, "    {\"label\": \"%s\", \"start\": %u, \"end\": %u, \"min_cycles\": %d, \"max_cycles\": %d}",
                region->label, region->start_addr, region->end_addr,
                region->min_cycles, region->max_cycles);
    }
    fprintf(fp, "\n  ],\n");

    /* Peripherals */
    fprintf(fp, "  \"peripherals\": [\n");
    for (int i = 0; i < ext->peripherals.entry_count; i++) {
        peripheral_entry_t *p = &ext->peripherals.entries[i];
        if (i > 0) fprintf(fp, ",\n");
        fprintf(fp, "    {\"name\": \"%s\"", p->name);
        if (p->options[0]) {
            fprintf(fp, ", \"options\": \"%s\"", p->options);
        }
        fprintf(fp, "}");
    }
    fprintf(fp, "\n  ],\n");

    /* Emulate blocks */
    fprintf(fp, "  \"emulate_blocks\": [\n");
    for (int i = 0; i < ext->emulate.block_count; i++) {
        emulate_block_t *b = &ext->emulate.blocks[i];
        if (i > 0) fprintf(fp, ",\n");
        fprintf(fp, "    {\"start\": %u, \"end\": %u, \"verify\": %s, \"trace\": %s, "
                "\"cycles\": %s, \"memory\": %s, \"exec_cycles\": %llu, \"completed\": %s, "
                "\"timed_out\": %s, \"final_pc\": %u",
                b->start_addr, b->end_addr,
                b->verify ? "true" : "false",
                b->trace ? "true" : "false",
                b->cycles ? "true" : "false",
                b->memory ? "true" : "false",
                (unsigned long long)b->exec_cycles,
                b->completed ? "true" : "false",
                b->timed_out ? "true" : "false",
                b->final_pc);
        fprintf(fp, ", \"verify_passed\": %s, \"verify_fail_mask\": %u",
                b->verify_passed ? "true" : "false",
                b->verify_fail_mask);
        fprintf(fp, ", \"expected\": {\"a\": %u, \"x\": %u, \"y\": %u, \"sp\": %u, \"p\": %u, "
                "\"check_a\": %s, \"check_x\": %s, \"check_y\": %s, \"check_sp\": %s, \"check_p\": %s}}",
                b->expected.a, b->expected.x, b->expected.y, b->expected.sp, b->expected.p,
                b->expected.check_a ? "true" : "false",
                b->expected.check_x ? "true" : "false",
                b->expected.check_y ? "true" : "false",
                b->expected.check_sp ? "true" : "false",
                b->expected.check_p ? "true" : "false");
    }
    fprintf(fp, "\n  ]\n");

    fprintf(fp, "}\n");
    return 0;
}

static int write_debug_symbols_mame(rosetta_extensions_t *ext,
                                     symbol_table_t *symbols,
                                     FILE *fp) {
    /* MAME .sym format:
     * Each line: HEXADDR SYMBOLNAME
     */
    if (symbols) {
        symtab_iterate(symbols, write_symbol_mame_cb, fp);
    }

    /* Add breakpoint markers as special symbols */
    for (int i = 0; i < ext->debug.breakpoint_count; i++) {
        debug_breakpoint_t *bp = &ext->debug.breakpoints[i];
        fprintf(fp, "%06X __BP_%d__\n", bp->address, i);
    }

    return 0;
}

int rosetta_ext_write_debug_symbols(rosetta_extensions_t *ext,
                                     void *symbols_ptr,
                                     const char *filename) {
    if (!ext || !filename) return -1;

    symbol_table_t *symbols = (symbol_table_t *)symbols_ptr;

    FILE *fp = fopen(filename, "wb");
    if (!fp) return -1;

    int result;
    switch (ext->debug.debug_sym_format) {
        case DEBUG_FMT_JSON:
            result = write_debug_symbols_json(ext, symbols, fp);
            break;
        case DEBUG_FMT_MAME:
            result = write_debug_symbols_mame(ext, symbols, fp);
            break;
        case DEBUG_FMT_ROSETTA:
        default:
            result = write_debug_symbols_rosetta(ext, symbols, fp);
            break;
    }

    fclose(fp);
    return result;
}

/*===========================================================================
 * Output Functions - IPS Patches
 *===========================================================================*/

int rosetta_ext_write_ips(rosetta_extensions_t *ext, const char *filename) {
    if (!ext || !filename) return -1;
    if (ext->patches.patch_count == 0) return 0; /* Nothing to write */

    FILE *fp = fopen(filename, "wb");
    if (!fp) return -1;

    /* IPS format:
     * Header: "PATCH" (5 bytes)
     * Records:
     *   Offset: 3 bytes (big-endian)
     *   Size: 2 bytes (big-endian)
     *   Data: [size] bytes
     * (or RLE record if size == 0)
     * Footer: "EOF" (3 bytes)
     */

    /* Write header */
    fwrite("PATCH", 1, 5, fp);

    /* Write patch records */
    for (int i = 0; i < ext->patches.patch_count; i++) {
        rom_patch_t *patch = &ext->patches.patches[i];

        /* Offset (3 bytes, big-endian) */
        uint8_t offset[3];
        offset[0] = (patch->address >> 16) & 0xFF;
        offset[1] = (patch->address >> 8) & 0xFF;
        offset[2] = patch->address & 0xFF;
        fwrite(offset, 1, 3, fp);

        /* Size (2 bytes, big-endian) */
        uint8_t size[2];
        size[0] = (patch->size >> 8) & 0xFF;
        size[1] = patch->size & 0xFF;
        fwrite(size, 1, 2, fp);

        /* Data */
        fwrite(patch->data, 1, patch->size, fp);
    }

    /* Write footer */
    fwrite("EOF", 1, 3, fp);

    fclose(fp);
    return 0;
}

/*===========================================================================
 * Output Functions - Resource Fork
 *===========================================================================*/

int rosetta_ext_write_resources(rosetta_extensions_t *ext, const char *filename) {
    if (!ext || !filename) return -1;
    if (ext->resources.entry_count == 0) return 0;

    FILE *fp = fopen(filename, "wb");
    if (!fp) return -1;

    /* IIgs Resource Fork format:
     *
     * Resource Header (140 bytes):
     *   Version: 4 bytes = 0x00000000
     *   Map offset: 4 bytes (from start of file)
     *   Map size: 4 bytes
     *   Free list offset: 4 bytes (unused, set to map offset)
     *   Free list size: 4 bytes = 0
     *   (Padding to 128 bytes)
     *
     * Resource Data:
     *   For each resource: data bytes
     *
     * Resource Map:
     *   Map header (28 bytes):
     *     Version: 4 bytes
     *     Map offset: 4 bytes (self-reference)
     *     Map size: 4 bytes
     *     Index array offset: 2 bytes (relative to map start)
     *     Index array count: 2 bytes
     *     Free list head: 2 bytes = 0xFFFF
     *     Free list tail: 2 bytes = 0xFFFF
     *     (Reserved: 6 bytes)
     *
     *   Index array:
     *     For each resource:
     *       Type: 2 bytes
     *       ID: 2 bytes
     *       Offset: 4 bytes (from file start)
     *       Attributes: 2 bytes
     *       Size: 4 bytes
     *       (Name offset could follow)
     */

    /* Calculate offsets */
    uint32_t header_size = 140;
    uint32_t data_offset = header_size;
    uint32_t data_size = (uint32_t)ext->resources.data_size;
    uint32_t map_offset = data_offset + data_size;

    /* Index entry size: type(2) + id(2) + offset(4) + attrs(2) + size(4) = 14 bytes */
    uint32_t index_size = 14 * ext->resources.entry_count;
    uint32_t map_size = 28 + index_size;

    /* Write Resource Header (140 bytes) */
    uint8_t header[140] = {0};
    /* Version = 0 */
    /* Map offset */
    header[4] = map_offset & 0xFF;
    header[5] = (map_offset >> 8) & 0xFF;
    header[6] = (map_offset >> 16) & 0xFF;
    header[7] = (map_offset >> 24) & 0xFF;
    /* Map size */
    header[8] = map_size & 0xFF;
    header[9] = (map_size >> 8) & 0xFF;
    header[10] = (map_size >> 16) & 0xFF;
    header[11] = (map_size >> 24) & 0xFF;
    /* Free list offset = map offset */
    header[12] = map_offset & 0xFF;
    header[13] = (map_offset >> 8) & 0xFF;
    header[14] = (map_offset >> 16) & 0xFF;
    header[15] = (map_offset >> 24) & 0xFF;
    /* Free list size = 0 */

    fwrite(header, 1, 140, fp);

    /* Write Resource Data */
    if (ext->resources.data_buffer && ext->resources.data_size > 0) {
        fwrite(ext->resources.data_buffer, 1, ext->resources.data_size, fp);
    }

    /* Write Resource Map Header (28 bytes) */
    uint8_t map_header[28] = {0};
    /* Version = 0 */
    /* Map offset (self-reference) */
    map_header[4] = map_offset & 0xFF;
    map_header[5] = (map_offset >> 8) & 0xFF;
    map_header[6] = (map_offset >> 16) & 0xFF;
    map_header[7] = (map_offset >> 24) & 0xFF;
    /* Map size */
    map_header[8] = map_size & 0xFF;
    map_header[9] = (map_size >> 8) & 0xFF;
    map_header[10] = (map_size >> 16) & 0xFF;
    map_header[11] = (map_size >> 24) & 0xFF;
    /* Index array offset (relative to map start) = 28 */
    map_header[12] = 28;
    map_header[13] = 0;
    /* Index array count */
    map_header[14] = ext->resources.entry_count & 0xFF;
    map_header[15] = (ext->resources.entry_count >> 8) & 0xFF;
    /* Free list head/tail = 0xFFFF (none) */
    map_header[16] = 0xFF;
    map_header[17] = 0xFF;
    map_header[18] = 0xFF;
    map_header[19] = 0xFF;

    fwrite(map_header, 1, 28, fp);

    /* Write Index Array */
    for (int i = 0; i < ext->resources.entry_count; i++) {
        resource_entry_t *entry = &ext->resources.entries[i];
        uint8_t index_entry[14];

        /* Type (2 bytes) */
        index_entry[0] = entry->type & 0xFF;
        index_entry[1] = (entry->type >> 8) & 0xFF;
        /* ID (2 bytes) */
        index_entry[2] = entry->id & 0xFF;
        index_entry[3] = (entry->id >> 8) & 0xFF;
        /* Offset (4 bytes) - from file start */
        uint32_t abs_offset = data_offset + entry->data_offset;
        index_entry[4] = abs_offset & 0xFF;
        index_entry[5] = (abs_offset >> 8) & 0xFF;
        index_entry[6] = (abs_offset >> 16) & 0xFF;
        index_entry[7] = (abs_offset >> 24) & 0xFF;
        /* Attributes (2 bytes) */
        index_entry[8] = entry->attrs & 0xFF;
        index_entry[9] = (entry->attrs >> 8) & 0xFF;
        /* Size (4 bytes) */
        index_entry[10] = entry->data_size & 0xFF;
        index_entry[11] = (entry->data_size >> 8) & 0xFF;
        index_entry[12] = (entry->data_size >> 16) & 0xFF;
        index_entry[13] = (entry->data_size >> 24) & 0xFF;

        fwrite(index_entry, 1, 14, fp);
    }

    fclose(fp);
    return 0;
}

/*===========================================================================
 * Output Functions - Disk Image
 *===========================================================================*/

int rosetta_ext_write_disk_image(rosetta_extensions_t *ext,
                                  const uint8_t *code, size_t code_size,
                                  uint32_t load_addr) {
    (void)load_addr;  /* Reserved for future disk image address embedding */
    if (!ext || !ext->disk_image_enabled) return 0;
    if (!code || code_size == 0) return -1;

    const char *filename = ext->disk_image.filename;
    if (!filename[0]) return -1;

    FILE *fp = fopen(filename, "wb");
    if (!fp) return -1;

    int result = 0;

    switch (ext->disk_image.format) {
        case DISK_FMT_2IMG: {
            /* 2IMG Universal Disk Image format */
            /* Header: 64 bytes */
            uint8_t header[64] = {0};

            /* Magic: "2IMG" */
            header[0] = '2';
            header[1] = 'I';
            header[2] = 'M';
            header[3] = 'G';

            /* Creator: "RSDA" (Rosetta Disk Assembler) */
            header[4] = 'R';
            header[5] = 'S';
            header[6] = 'D';
            header[7] = 'A';

            /* Header size: 64 bytes */
            header[8] = 64;
            header[9] = 0;

            /* Version: 1 */
            header[10] = 1;
            header[11] = 0;

            /* Image format: 1 = ProDOS order */
            header[12] = 1;
            header[13] = 0;
            header[14] = 0;
            header[15] = 0;

            /* Flags: 0 */

            /* ProDOS blocks: 280 for 140KB disk, 1600 for 800KB */
            uint32_t blocks = ext->disk_image.size_blocks;
            if (blocks == 0) blocks = 280; /* Default 140KB */

            header[20] = blocks & 0xFF;
            header[21] = (blocks >> 8) & 0xFF;
            header[22] = (blocks >> 16) & 0xFF;
            header[23] = (blocks >> 24) & 0xFF;

            /* Data offset: 64 */
            header[24] = 64;
            header[25] = 0;
            header[26] = 0;
            header[27] = 0;

            /* Data length */
            uint32_t data_len = blocks * 512;
            header[28] = data_len & 0xFF;
            header[29] = (data_len >> 8) & 0xFF;
            header[30] = (data_len >> 16) & 0xFF;
            header[31] = (data_len >> 24) & 0xFF;

            fwrite(header, 1, 64, fp);

            /* Write disk data (blank initialized) */
            uint8_t *disk_data = calloc(1, data_len);
            if (!disk_data) {
                result = -1;
                break;
            }

            /* Copy code to appropriate location */
            /* For ProDOS, code typically starts at block 2 (byte 1024) */
            if (code_size <= data_len - 1024) {
                memcpy(disk_data + 1024, code, code_size);
            }

            fwrite(disk_data, 1, data_len, fp);
            free(disk_data);
            break;
        }

        case DISK_FMT_PO:
        case DISK_FMT_DSK: {
            /* Raw ProDOS order disk image */
            uint32_t blocks = ext->disk_image.size_blocks;
            if (blocks == 0) blocks = 280;
            uint32_t data_len = blocks * 512;

            uint8_t *disk_data = calloc(1, data_len);
            if (!disk_data) {
                result = -1;
                break;
            }

            /* Copy code */
            if (code_size <= data_len - 1024) {
                memcpy(disk_data + 1024, code, code_size);
            }

            fwrite(disk_data, 1, data_len, fp);
            free(disk_data);
            break;
        }

        default:
            result = -1;
            break;
    }

    fclose(fp);
    return result;
}

/*===========================================================================
 * Cycle Counting (for TIMING regions)
 *===========================================================================*/

/* Base cycle counts for 65816 instructions */
static const uint8_t opcode_cycles[256] = {
    /* 00-0F */ 7, 6, 7, 4, 5, 3, 5, 6, 3, 2, 2, 4, 6, 4, 6, 5,
    /* 10-1F */ 2, 5, 5, 7, 5, 4, 6, 6, 2, 4, 2, 2, 6, 4, 7, 5,
    /* 20-2F */ 6, 6, 8, 4, 3, 3, 5, 6, 4, 2, 2, 5, 4, 4, 6, 5,
    /* 30-3F */ 2, 5, 5, 7, 4, 4, 6, 6, 2, 4, 2, 2, 4, 4, 7, 5,
    /* 40-4F */ 6, 6, 2, 4, 3, 3, 5, 6, 3, 2, 2, 3, 3, 4, 6, 5,
    /* 50-5F */ 2, 5, 5, 7, 3, 4, 6, 6, 2, 4, 3, 2, 4, 4, 7, 5,
    /* 60-6F */ 6, 6, 6, 4, 3, 3, 5, 6, 4, 2, 2, 6, 5, 4, 6, 5,
    /* 70-7F */ 2, 5, 5, 7, 4, 4, 6, 6, 2, 4, 4, 2, 6, 4, 7, 5,
    /* 80-8F */ 3, 6, 4, 4, 3, 3, 3, 6, 2, 2, 2, 3, 4, 4, 4, 5,
    /* 90-9F */ 2, 6, 5, 7, 4, 4, 4, 6, 2, 5, 2, 2, 4, 5, 5, 5,
    /* A0-AF */ 2, 6, 2, 4, 3, 3, 3, 6, 2, 2, 2, 4, 4, 4, 4, 5,
    /* B0-BF */ 2, 5, 5, 7, 4, 4, 4, 6, 2, 4, 2, 2, 4, 4, 4, 5,
    /* C0-CF */ 2, 6, 3, 4, 3, 3, 5, 6, 2, 2, 2, 3, 4, 4, 6, 5,
    /* D0-DF */ 2, 5, 5, 7, 6, 4, 6, 6, 2, 4, 3, 3, 6, 4, 7, 5,
    /* E0-EF */ 2, 6, 3, 4, 3, 3, 5, 6, 2, 2, 2, 3, 4, 4, 6, 5,
    /* F0-FF */ 2, 5, 5, 7, 5, 4, 6, 6, 2, 4, 4, 2, 8, 4, 7, 5
};

/**
 * @brief Calculate cycles for a timing region
 *
 * This is a simplified version that doesn't track branches.
 * A full implementation would need to analyze the code path.
 */
int rosetta_ext_calculate_cycles(rosetta_extensions_t *ext,
                                  const uint8_t *code, size_t code_size,
                                  int region_index) {
    if (!ext || region_index < 0 || region_index >= ext->timing.region_count) {
        return -1;
    }

    timing_region_t *region = &ext->timing.regions[region_index];
    if (region->is_open) return -1; /* Region not closed */

    uint32_t start = region->start_addr;
    uint32_t end = region->end_addr;

    if (start >= end || start >= code_size) return -1;

    int cycles = 0;
    uint32_t pc = start;

    while (pc < end && pc < code_size) {
        uint8_t opcode = code[pc];
        cycles += opcode_cycles[opcode];

        /* Get instruction size to advance PC */
        const opcode_info_t *info = lib65816_get_opcode(opcode);
        if (info) {
            pc += info->base_size;
        } else {
            pc++; /* Unknown opcode, assume 1 byte */
        }
    }

    region->min_cycles = cycles;
    region->max_cycles = cycles; /* Would be different if we tracked branches */

    return cycles;
}
