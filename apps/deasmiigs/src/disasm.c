/**
 * @file disasm.c
 * @brief Main Disassembler Implementation
 */

#include "deasmiigs.h"
#include "disasm_internal.h"
#include "deasm_bytes.h"
static void input_free(uint8_t *data);
#include "lib65816_util.h"
#include "symbol_lookup.h"
#include "prodos8.h"
#include "luma_idioms.h"
#include "luma_equates.h"
#include "ai_assist.h"
#include "coverage.h"
#include "symbolic_annotate.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

/* Silence unused warnings for optional analysis passes */
#if defined(__GNUC__) || defined(__clang__)
#define DEASMIIGS_UNUSED __attribute__((unused))
#else
#define DEASMIIGS_UNUSED
#endif

static char *disasm_strdup(const char *s) {
    if (!s) return NULL;
#if defined(_MSC_VER)
    return _strdup(s);
#else
    return strdup(s);
#endif
}

/*===========================================================================
 * Lookup Table Definitions (declared extern in disasm_internal.h)
 *===========================================================================*/

const uint8_t g_char_class[256] = {
    /* 0x00-0x0F */ 0x04,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    /* 0x10-0x1F */ 0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    /* 0x20-0x2F */ 1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,
    /* 0x30-0x3F */ 1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,
    /* 0x40-0x4F */ 1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,
    /* 0x50-0x5F */ 1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,
    /* 0x60-0x6F */ 1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,
    /* 0x70-0x7F */ 1,1,1,1,1,1,1,1,1,1,1,1,1,1,0,0,
    /* 0x80-0x8F */ 0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    /* 0x90-0x9F */ 0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    /* 0xA0-0xAF */ 2,2,2,2,2,2,2,2,2,2,2,2,2,2,2,2,
    /* 0xB0-0xBF */ 2,2,2,2,2,2,2,2,2,2,2,2,2,2,2,2,
    /* 0xC0-0xCF */ 2,2,2,2,2,2,2,2,2,2,2,2,2,2,2,2,
    /* 0xD0-0xDF */ 2,2,2,2,2,2,2,2,2,2,2,2,2,2,2,2,
    /* 0xE0-0xEF */ 2,2,2,2,2,2,2,2,2,2,2,2,2,2,2,2,
    /* 0xF0-0xFF */ 2,2,2,2,2,2,2,2,2,2,2,2,2,2,2,0
};

const uint8_t g_disasm_toupper[256] = {
    0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31,
    32,33,34,35,36,37,38,39,40,41,42,43,44,45,46,47,48,49,50,51,52,53,54,55,56,57,58,59,60,61,62,63,
    64,'A','B','C','D','E','F','G','H','I','J','K','L','M','N','O',
    'P','Q','R','S','T','U','V','W','X','Y','Z',91,92,93,94,95,
    96,'A','B','C','D','E','F','G','H','I','J','K','L','M','N','O',
    'P','Q','R','S','T','U','V','W','X','Y','Z',123,124,125,126,127,
    128,129,130,131,132,133,134,135,136,137,138,139,140,141,142,143,
    144,145,146,147,148,149,150,151,152,153,154,155,156,157,158,159,
    160,161,162,163,164,165,166,167,168,169,170,171,172,173,174,175,
    176,177,178,179,180,181,182,183,184,185,186,187,188,189,190,191,
    192,193,194,195,196,197,198,199,200,201,202,203,204,205,206,207,
    208,209,210,211,212,213,214,215,216,217,218,219,220,221,222,223,
    224,225,226,227,228,229,230,231,232,233,234,235,236,237,238,239,
    240,241,242,243,244,245,246,247,248,249,250,251,252,253,254,255
};


/*===========================================================================
 * Context Creation/Destruction
 *===========================================================================*/

disasm_context_t* disasm_create(const disasm_options_t *options) {
    if (!options || !options->input_file) return NULL;

    disasm_context_t *ctx = (disasm_context_t*)alloc_zero(sizeof(disasm_context_t));
    if (!ctx) return NULL;

    ctx->options = *options;

    /* Create symbol table */
    ctx->symbols = symtab_create(0, false);  /* Case insensitive */
    if (!ctx->symbols) {
        free(ctx);
        return NULL;
    }

    /* Initialize CPU state */
    if (options->start_native) {
        cpu_state_init_native(&ctx->cpu_state, !options->start_long_a, !options->start_long_i);
    } else {
        cpu_state_init(&ctx->cpu_state);
    }

    /* Phase 4 Integration: Initialize hardware context */
    hwctx_init(&ctx->hw_context);

    /* Initialize symbol lookup system */
    symbol_lookup_init();

    /* Initialize annotation engine */
    annot_init();

    /* Sprint 2.3: Load user symbols if specified */
    if (options->symbol_file) {
        ctx->user_symbols = (user_symbol_db_t*)alloc_zero(sizeof(user_symbol_db_t));
        if (ctx->user_symbols && usym_db_init(ctx->user_symbols)) {
            if (usym_load(ctx->user_symbols, options->symbol_file)) {
                if (options->verbose) {
                    fprintf(stderr, "Loaded %zu user symbols from %s\n",
                            usym_count(ctx->user_symbols), options->symbol_file);
                }
            } else {
                fprintf(stderr, "Warning: Could not load symbol file: %s\n",
                        options->symbol_file);
                usym_db_free(ctx->user_symbols);
                free(ctx->user_symbols);
                ctx->user_symbols = NULL;
            }
        }
    }

    /* Sprint 6.3: Initialize structure database with built-ins */
    ctx->struct_db = udef_db_builtin();

    /* Load custom structures if specified */
    if (options->struct_file) {
        ctx->custom_struct_db = udef_db_load(options->struct_file);
        if (ctx->custom_struct_db && options->verbose) {
            size_t scount, fcount;
            udef_db_stats(ctx->custom_struct_db, &scount, &fcount);
            fprintf(stderr, "Loaded %zu structures (%zu fields) from %s\n",
                    scount, fcount, options->struct_file);
        }
    }

    /* Sprint 6.4: Load or create project if specified */
    if (options->project_file) {
        ctx->project = project_load(options->project_file);
        if (!ctx->project) {
            /* Try to create new project */
            ctx->project = project_create("Disassembly Project");
            if (ctx->project && options->verbose) {
                fprintf(stderr, "Created new project: %s\n", options->project_file);
            }
        } else if (options->verbose) {
            size_t file_count, annot_count, renamed_count, comment_count;
            project_get_stats(ctx->project, &file_count, &annot_count,
                              &renamed_count, &comment_count);
            fprintf(stderr, "Loaded project: %zu files, %zu annotations\n",
                    file_count, annot_count);
        }
    }

    /* Allocate target array */
    ctx->target_capacity = 256;
    ctx->targets = (uint32_t*)alloc_zero(ctx->target_capacity * sizeof(uint32_t));

    /* Allocate region array */
    ctx->region_capacity = 64;
    ctx->regions = (region_t*)alloc_zero(ctx->region_capacity * sizeof(region_t));

    return ctx;
}

void disasm_free(disasm_context_t *ctx) {
    if (!ctx) return;

    if (ctx->liveness_results) {
        for (size_t i = 0; i < ctx->liveness_count; i++) {
            free(ctx->liveness_results[i].insts);
        }
    }

    input_free(ctx->data);
    omf_file_free(ctx->omf);
    free(ctx->seg_boundaries);
    symtab_free(ctx->symbols);
    free(ctx->visited);
    free(ctx->state_map);
    free(ctx->extern_sites);
    free(ctx->dispatch_entries);
    free(ctx->entry_width_off);
    free(ctx->entry_width_wide);
    free(ctx->is_code);
    free(ctx->is_data);
    free(ctx->is_heuristic);
    free(ctx->is_proven);
    free(ctx->coverage_modes);
    free(ctx->targets);
    free(ctx->regions);
    free(ctx->blocks);
    free(ctx->edges);
    free(ctx->loops);
    free(ctx->patterns);
    free(ctx->strings);
    free(ctx->idom);
    free(ctx->dominates);
    free(ctx->dataflow);
    free(ctx->dataflow_hash);  /* Iteration 51: Free hash table */
    free(ctx->call_edges);
    free(ctx->functions);
    free(ctx->func_info);
    free(ctx->stack_frames);
    free(ctx->liveness_results);
    free(ctx->variables);
    free(ctx->xrefs);

    /* Sprint 2.7: Free call/function analysis data */
    free(ctx->call_sites);
    free(ctx->func_sigs);

    /* Phase 4: Free I/O pattern annotations */
    free(ctx->io_pattern_annots);

    /* CFG recovery: Free cached jump tables, tail calls, stack analyses */
    free(ctx->jump_tables);
    free(ctx->tail_calls);
    free(ctx->stack_analyses);

    /* AI enrichment arrays */
    if (ctx->ai_func_names) {
        for (size_t i = 0; i < ctx->func_sig_count; i++) {
            free(ctx->ai_func_names[i]);
        }
        free(ctx->ai_func_names);
    }
    if (ctx->ai_func_descriptions) {
        for (size_t i = 0; i < ctx->func_sig_count; i++) {
            free(ctx->ai_func_descriptions[i]);
        }
        free(ctx->ai_func_descriptions);
    }

    /* Sprint 1.1: Free constant propagation context */
    constprop_destroy(ctx->constprop);

    /* Sprint 1.2: Free type inference context */
    type_infer_destroy(ctx->type_ctx);

    /* Sprint 1.2: Free switch detection context */
    switch_destroy(ctx->switch_ctx);

    /* Sprint 1.2: Free cross-reference context */
    disasm_xref_destroy(ctx->disasm_xref_ctx);

    /* Sprint 1.2: Free stack depth tracking context */
    stack_depth_destroy(ctx->stack_depth_ctx);

    /* Sprint 1.2: Free expression simplification context */
    expr_simplify_destroy(ctx->expr_simplify_ctx);

    /* Sprint 1.6: Free optimization hints context */
    opt_destroy(ctx->opt_ctx);

    /* Equate tracking: free strdup'd names and descriptions */
    if (ctx->used_equates) {
        for (size_t i = 0; i < ctx->used_equate_count; i++) {
            free((void *)ctx->used_equates[i].name);
            free((void *)ctx->used_equates[i].description);
        }
        free(ctx->used_equates);
    }

    /* Sprint 2.3: Free user symbols */
    if (ctx->user_symbols) {
        usym_db_free(ctx->user_symbols);
        free(ctx->user_symbols);
    }

    /* Sprint 6.3: Free custom structure database (builtin is static) */
    if (ctx->custom_struct_db) {
        udef_db_destroy(ctx->custom_struct_db);
    }

    /* Sprint 6.4: Free project (does not auto-save) */
    if (ctx->project) {
        project_destroy(ctx->project);
    }

    /* Sprint 2.5: Free instruction cache */
    instr_cache_free(ctx);

    if (ctx->output && ctx->output != stdout) {
        fclose(ctx->output);
    }

    /* Phase 4 Integration: Shutdown symbol and annotation systems */
    symbol_lookup_shutdown();
    annot_shutdown();

    /* CI sanitizers (LeakSanitizer): relocation coverage, record starts,
     * relocation-site lists, landable bitmaps and orphan-equate names. */
    free(ctx->reloc_cover);
    free(ctx->rec_start_size);
    free(ctx->interseg_sites);
    free(ctx->intraseg_sites);
    free(ctx->bankword_sites);
    free(ctx->selector_sites);
    free(ctx->landable);
    free(ctx->landable_fix);
    for (size_t i = 0; i < ctx->orphan_count; i++) free(ctx->orphan_names[i]);
    free(ctx->orphan_names);
    free(ctx->orphan_addrs);
    /* DSM-59: names suppressed for the second emit pass (leaked until ROS-3). */
    for (size_t i = 0; i < ctx->suppressed_count; i++) free(ctx->suppressed_names[i]);
    free(ctx->suppressed_names);
    free(ctx);
}

/*===========================================================================
 * Input Loading
 *===========================================================================*/

/* The input image: one allocator for every path that fills ctx->data.  A test
 * can install its own (test_operand_at_end puts the image against an
 * unreadable guard page, so a read past its end faults in any build). */
static disasm_input_alloc_fn input_alloc_hook = NULL;
static disasm_input_free_fn input_free_hook = NULL;

void disasm_set_input_allocator(disasm_input_alloc_fn alloc, disasm_input_free_fn release) {
    input_alloc_hook = alloc;
    input_free_hook = release;
}

static uint8_t *input_alloc(size_t size) {
    if (input_alloc_hook) return input_alloc_hook(size);
    return (uint8_t *)malloc(size ? size : 1);
}

static void input_free(uint8_t *data) {
    if (!data) return;
    if (input_free_hook) input_free_hook(data);
    else free(data);
}

static int load_binary(disasm_context_t *ctx, const char *path) {
    size_t size = 0;
    uint8_t *raw = read_file(path, &size);
    if (!raw) return -1;
    ctx->data = input_alloc(size);
    if (!ctx->data) {
        free(raw);
        return -1;
    }
    if (size) memcpy(ctx->data, raw, size);
    free(raw);
    ctx->data_size = size;

    ctx->base_address = ctx->options.load_address;
    return 0;
}

/* The segment's operand records: RELOC, INTERSEG and -- in an object file --
 * the EXPR family (`extern_refs`, a reference to an imported name).  Each
 * says "a field of this size starts here".  Ledger DSM-113: counting only the
 * first two left a routine whose every reference is imported (QuickDraw's
 * `GetCursorAdr`: `jsr QDStart ... jmp BusyEC0`) with no width evidence. */
static size_t dsm_record_count(const omf_segment_t *seg) {
    return seg->reloc_count + seg->interseg_count + seg->extern_ref_count;
}

static void dsm_record_at(const omf_segment_t *seg, size_t r,
                          uint32_t *off, uint8_t *sz) {
    if (r < seg->reloc_count) {
        *off = seg->relocs[r].offset; *sz = seg->relocs[r].size;
        return;
    }
    r -= seg->reloc_count;
    if (r < seg->interseg_count) {
        *off = seg->intersegs[r].offset; *sz = seg->intersegs[r].size;
        return;
    }
    r -= seg->interseg_count;
    *off = seg->extern_refs[r].offset; *sz = seg->extern_refs[r].size;
}

/* Ledger DSM-107.  How many of a segment's relocation records does a linear
 * walk, entered at this width and following REP/SEP, contradict?  A record
 * says "an operand of this size starts here": it agrees only when the walk
 * puts an instruction start at the byte before it whose operand is exactly
 * the record's size.  A four-byte record is never an operand (DSM-64) and
 * counts against both readings alike. */
static size_t dsm107_seg_contradictions(const omf_segment_t *seg, bool wide) {
    size_t n = seg->data_len, bad = 0;
    if (n == 0 || !seg->data) return 0;
    uint8_t *oplen = (uint8_t *)calloc(n + 1, 1);   /* operand size + 1 at i+1 */
    if (!oplen) return 0;
    cpu_state_t st;
    cpu_state_init_native(&st, !wide, !wide);
    size_t i = 0;
    while (i < n) {
        disasm_instr_t ins;
        int len = disasm_instruction_internal(seg->data + i, n - i, (uint32_t)i,
                                              &st, CPU_65816, &ins);
        if (len <= 0) len = 1;
        oplen[i + 1] = (uint8_t)len;
        uint8_t op = seg->data[i];
        if ((op == 0xC2 || op == 0xE2) && i + 1 < n) {
            uint8_t v = seg->data[i + 1];
            if (v & 0x20) st.m_flag = (op == 0xE2);
            if (v & 0x10) st.x_flag = (op == 0xE2);
        }
        i += (size_t)len;
    }
    for (size_t r = 0; r < dsm_record_count(seg); r++) {
        uint32_t off;
        uint8_t sz;
        dsm_record_at(seg, r, &off, &sz);
        if (sz > 3 || off > n || oplen[off] != (uint8_t)(sz + 1)) bad++;
    }
    free(oplen);
    return bad;
}

/* A straight decode of a segment from its start in `st`, following REP/SEP:
 * 1 when it reaches a return or jump (RTS/RTL/RTI/JMP/JML/BRA/BRL) before
 * any BRK/COP/WDM/STP, 0 when it meets one of those first, -1 when it runs
 * off the end.  `oplen`, when given (data_len + 1 bytes, zeroed), gets each
 * instruction's length at its operand offset; `*end` the offset reached;
 * `*ninstr` the instructions decoded; `*last` the stopping instruction's
 * opcode byte.  Ledger DSM-114: given the tracer's `join_map` (its state_map,
 * indexed from `join_base`), 2 when the decode reaches, after two
 * instructions, an instruction start the tracer decoded in the same M/X.
 * The decode starts at `from` (DSM-115: past an opening `brl`). */
static int dsm_straight_decode(const omf_segment_t *seg, cpu_state_t st,
                               uint8_t *oplen, size_t *end,
                               size_t *ninstr, uint8_t *last,
                               const uint8_t *join_map, size_t join_base,
                               size_t from) {
    size_t n = seg->data_len, i = from, k = 0;
    int r = -1;
    while (i < n && r < 0) {
        if (join_map && k >= 2) {
            uint8_t bit = (uint8_t)(1u << ((st.m_flag ? 1 : 0) |
                                           (st.x_flag ? 2 : 0) |
                                           (st.e32_flag ? 4 : 0)));
            if (join_map[join_base + i] & bit) { r = 2; break; }
        }
        disasm_instr_t ins;
        int len = disasm_instruction_internal(seg->data + i, n - i, (uint32_t)i,
                                              &st, CPU_65816, &ins);
        if (len <= 0) break;
        k++;
        if (last) *last = seg->data[i];
        switch (ins.mnemonic) {
        case I_BRK: case I_COP: case I_WDM: case I_STP:
            r = 0;
            break;
        case I_RTS: case I_RTL: case I_RTI: case I_JMP: case I_JML:
        case I_BRA: case I_BRL:
            r = 1;
            break;
        case I_REP:
            if (ins.operand & 0x20) st.m_flag = false;
            if (ins.operand & 0x10) st.x_flag = false;
            break;
        case I_SEP:
            if (ins.operand & 0x20) st.m_flag = true;
            if (ins.operand & 0x10) st.x_flag = true;
            break;
        default: break;
        }
        if (r == 0) break;
        if (oplen) oplen[i + 1] = (uint8_t)len;
        i += (size_t)len;
    }
    if (end) *end = i;
    if (ninstr) *ninstr = k;
    return r;
}

/* Ledger DSM-115.  A linear sweep of the whole segment from its start in
 * `st`, following REP/SEP: how many of its relative branches (BRL included,
 * PER not) target a byte that is not an instruction start of the same sweep,
 * or leave the segment?  In the wrong width a segment's own branches land
 * inside instructions or outside it; in the right width they land on
 * instruction starts.  (Only record-less segments are asked: a branch out of
 * a segment needs a record.) */
static size_t dsm115_branch_misses(const omf_segment_t *seg, cpu_state_t st) {
    size_t n = seg->data_len, i = 0, miss = 0, nt = 0;
    if (n == 0 || !seg->data) return 0;
    uint8_t *start = (uint8_t *)calloc(n, 1);
    uint32_t *tgt = (uint32_t *)calloc(n, sizeof(uint32_t));
    if (!start || !tgt) { free(start); free(tgt); return 0; }
    while (i < n) {
        disasm_instr_t ins;
        int len = disasm_instruction_internal(seg->data + i, n - i, (uint32_t)i,
                                              &st, CPU_65816, &ins);
        if (len <= 0) { i++; continue; }
        start[i] = 1;
        if (ins.mnemonic == I_REP) {
            if (ins.operand & 0x20) st.m_flag = false;
            if (ins.operand & 0x10) st.x_flag = false;
        } else if (ins.mnemonic == I_SEP) {
            if (ins.operand & 0x20) st.m_flag = true;
            if (ins.operand & 0x10) st.x_flag = true;
        } else if (ins.mnemonic != I_PER && i + (size_t)len <= n) {
            long to = 0;
            bool rel = true;
            if (ins.addr_mode == AM_RELATIVE && len == 2)
                to = (long)i + 2 + (int8_t)seg->data[i + 1];
            else if (ins.addr_mode == AM_RELATIVE_LONG && len == 3)
                to = (long)i + 3 + (int16_t)(seg->data[i + 1] | (seg->data[i + 2] << 8));
            else
                rel = false;
            if (rel) {
                if (to >= 0 && to < (long)n) tgt[nt++] = (uint32_t)to;
                else miss++;
            }
        }
        i += (size_t)len;
    }
    for (size_t k = 0; k < nt; k++)
        if (!start[tgt[k]]) miss++;
    free(start);
    free(tgt);
    return miss;
}

/* Ledger DSM-112.  Evidence that an untraced segment opens with code rather
 * than a table: decoded straight from its start in `st`, it reaches a return
 * or jump before any BRK/COP/WDM/STP, and every relocation record that starts
 * before that point starts on an operand of its own size, with at least one
 * such record.  A table of pointers puts its records where no decode has
 * operands (DSM-86 measured what seeding tables costs).
 *
 * Ledger DSM-113: with no record before that point, an opening of at least
 * two instructions that ends in RTS/RTL/RTI is evidence too -- record-free
 * leaf routines (`do_shutdn`: `clc / rtl`; Mouse's `rep #$30 ... rtl`;
 * SCSI's `oscsi_irq_hand`) stayed DB.  One instruction is not: Setup's
 * `MTCallTable` opens `dc.w $0040`, an `rti`. */
/* The DSM-112 test at offset `from` of the segment (DSM-116: an exported
 * label inside one); records before `from` are not judged. */
static bool dsm112_code_at(const omf_segment_t *seg, cpu_state_t st,
                           const uint8_t *join_map, size_t join_base,
                           size_t from) {
    size_t n = seg->data_len, end = 0;
    if (n == 0 || !seg->data || from >= n) return false;
    uint8_t *oplen = (uint8_t *)calloc(n + 1, 1);
    if (!oplen) return false;
    size_t ninstr = 0;
    uint8_t last = 0;
    int how = dsm_straight_decode(seg, st, oplen, &end, &ninstr, &last,
                                  join_map, join_base, from);
    bool ended = how >= 1;
    /* Ledger DSM-124.  A segment that ends by falling into the next one:
     * QuickDraw's `FrPoly` is `lda $50 / ldx $52 / jsr FrameAPoly` and runs
     * on into `PPoly` (the linker keeps the order).  Decoded exactly to the
     * segment's end, it counts as ended -- with a record that fits (the
     * record-free case below still wants a return). */
    bool ran_off = how == -1 && end == n && from == 0 && ninstr >= 2;
    size_t on = 0;
    bool ok = ended || ran_off;
    for (size_t r = 0; ok && r < dsm_record_count(seg); r++) {
        uint32_t off;
        uint8_t sz;
        dsm_record_at(seg, r, &off, &sz);
        if (off < from || off >= end) continue;
        if (sz > 3 || oplen[off] != (uint8_t)(sz + 1)) ok = false;
        else on++;
    }
    free(oplen);
    if (ok && on == 0 && ninstr >= 2 &&
        (how == 2 || last == 0x60 || last == 0x6B || last == 0x40))
        return true;
    /* Ledger DSM-124.  A record-free segment that opens with a long run
     * ending in a jump: `scroll_action` (`nop / tsc / sec / sbc #8 / tcs /
     * phd ...`, two dozen instructions to a `bra`) was decoded only because
     * gap recovery fell through into it from the previous segment's last
     * byte.  Eight instructions with no BRK/COP/WDM/STP, ending in
     * BRA/BRL/JMP/JML, and every branch of the segment landing on an
     * instruction start of the same sweep (DSM-115's test) -- at a segment
     * start only; an exported label inside one is judged as before. */
    if (ok && on == 0 && from == 0 && ninstr >= 8 &&
        (last == 0x80 || last == 0x82 || last == 0x4C || last == 0x5C) &&
        dsm115_branch_misses(seg, st) == 0)
        return true;
    return ok && on > 0;
}

static bool dsm112_opens_with_code(const omf_segment_t *seg, cpu_state_t st,
                                   const uint8_t *join_map, size_t join_base) {
    size_t n = seg->data_len;
    if (n == 0 || !seg->data) return false;
    /* Ledger DSM-115.  MPW's debug-name convention opens a routine with
     * `brl` over `$71 $77 len name` (TextEdit's `OffsetToPoint`, Memory's
     * `SetHandleSize`): the opening is one instruction and a jump, so the
     * evidence is judged at the branch target.  A record in the skipped
     * bytes has no operand there and rejects it. */
    size_t from = 0;
    if (n >= 3 && seg->data[0] == 0x82) {
        long to = 3L + (int16_t)(seg->data[1] | (seg->data[2] << 8));
        if (to > 3 && to < (long)n) from = (size_t)to;
    }
    /* A record in the bytes a `brl` skips has no operand: reject. */
    for (size_t r = 0; from && r < dsm_record_count(seg); r++) {
        uint32_t off;
        uint8_t sz;
        dsm_record_at(seg, r, &off, &sz);
        if (off < from) return false;
    }
    return dsm112_code_at(seg, st, join_map, join_base, from);
}

/* Ledger DSM-111.  A segment whose code opens with a REP that clears both M
 * and X -- before any SEP, XCE, PLP or control transfer -- expects native
 * mode: under emulation that REP does nothing, and no code is written to run
 * it so.  Decoded straight from the segment start in native 8/8. */
static bool dsm111_leads_with_rep(const omf_segment_t *seg) {
    size_t n = seg->data_len, i = 0;
    if (n == 0 || !seg->data) return false;
    cpu_state_t st;
    cpu_state_init_native(&st, true, true);
    for (int k = 0; k < 16 && i < n; k++) {
        disasm_instr_t ins;
        int len = disasm_instruction_internal(seg->data + i, n - i, (uint32_t)i,
                                              &st, CPU_65816, &ins);
        if (len <= 0) return false;
        switch (ins.mnemonic) {
        case I_REP: return (ins.operand & 0x30) == 0x30;
        case I_SEP: case I_XCE: case I_PLP: case I_BRK: case I_COP:
        case I_RTS: case I_RTL: case I_RTI: case I_JMP: case I_JML:
        case I_JSR: case I_JSL: case I_BRA: case I_BRL: case I_BCC:
        case I_BCS: case I_BEQ: case I_BNE: case I_BMI: case I_BPL:
        case I_BVC: case I_BVS: case I_STP: case I_WAI:
            return false;
        default: break;
        }
        i += (size_t)len;
    }
    return false;
}

/* Ledger DSM-107.  The entry width of an OMF object, when nothing on the
 * command line states one.  DSM-96 measured that neither fixed default is
 * right for every object: StdFile, the FSTs and most of the toolbox lose
 * relocations decoded from emulation entry, while 65C02 modules (atinit, P8)
 * break decoded native.  The records decide: the program enters 16/16 when
 * that reading contradicts strictly fewer of the object's records, otherwise
 * in emulation as before.  Over the 323 corpus invocations this agreed with
 * the round-trip best in 17 of 21 decisive objects and never chose native
 * where native changes the code bytes.
 *
 * One object can hold segments of both widths (the LOOPX-04 fixture's
 * `helper` is `longa off` beside a 16-bit `Main`), so each segment whose own
 * counts disagree with the object's choice is listed with its own verdict;
 * `disasm_segment_entry_state` uses it where it would otherwise fall back to
 * the program entry state.  `DEASM_ENTRY_DBG=1` prints the counts. */
static void dsm107_choose_entry_width(disasm_context_t *ctx) {
    disasm_options_t *o = &ctx->options;
    if (!ctx->omf || o->start_native || o->start_long_a || o->start_long_i ||
        o->force_emulation || o->cpu_target != CPU_65816)
        return;
    size_t sc = ctx->omf->segment_count, narrow = 0, wide = 0;
    size_t *sn = (size_t *)calloc(sc ? sc : 1, sizeof(size_t));
    size_t *sw = (size_t *)calloc(sc ? sc : 1, sizeof(size_t));
    if (!sn || !sw) { free(sn); free(sw); return; }
    for (size_t s = 0; s < sc; s++) {
        sn[s] = dsm107_seg_contradictions(&ctx->omf->segments[s], false);
        sw[s] = dsm107_seg_contradictions(&ctx->omf->segments[s], true);
        narrow += sn[s];
        wide += sw[s];
    }
    bool go_wide = wide < narrow;
    ctx->entry_width_decided = wide != narrow;
    bool dbg = getenv("DEASM_ENTRY_DBG") != NULL;
    if (dbg)
        fprintf(stderr, "DSM107 entry contradictions: 8/8 %zu, 16/16 %zu -> %s\n",
                narrow, wide, go_wide ? "native 16/16" : "emulation");
    if (go_wide) {
        o->start_native = o->start_long_a = o->start_long_i = true;
        cpu_state_init_native(&ctx->cpu_state, false, false);
    }
    ctx->entry_width_off = (uint32_t *)calloc(sc ? sc : 1, sizeof(uint32_t));
    ctx->entry_width_wide = (uint8_t *)calloc(sc ? sc : 1, 1);
    uint32_t flat = 0;
    for (size_t s = 0; s < sc && ctx->entry_width_off && ctx->entry_width_wide; s++) {
        const omf_segment_t *seg = &ctx->omf->segments[s];
        if (seg->data_len == 0) continue;
        /* A segment whose records tie follows the object.  A segment with
         * no records at all carries no width evidence of its own and keeps
         * the emulation entry it had before DSM-107 (measured: sending the
         * evidence-carrying ties to 8/8 as well cost GQuit 105 sites). */
        bool no_records = dsm_record_count(seg) == 0;
        int verdict = sw[s] < sn[s] ? 1 : (sn[s] < sw[s] ? 0 : (no_records ? 0 : -1));
        /* DSM-111: when the records do not decide, a leading REP #$30 does. */
        if (sw[s] == sn[s] && dsm111_leads_with_rep(seg)) verdict = 1;
        /* DSM-113: a record-less segment of a native object follows the
         * object when its own bytes decide -- straight from its start, 16/16
         * reaches a return or jump cleanly and 8/8 meets a BRK/COP/WDM/STP
         * first.  ControlMgr's `IsItSuper` (`ldy #$16 / lda [<CtlPtr],y`,
         * `longa on`, no records) decoded `ldy #$16 / brk #$B7` and ran one
         * byte into `GetFirstSuperControl`. */
        if (no_records && go_wide && verdict == 0 && seg->data) {
            cpu_state_t w, e;
            cpu_state_init_native(&w, false, false);
            cpu_state_init(&e);
            if (dsm_straight_decode(seg, w, NULL, NULL, NULL, NULL, NULL, 0, 0) == 1 &&
                dsm_straight_decode(seg, e, NULL, NULL, NULL, NULL, NULL, 0, 0) == 0)
                verdict = -1;
            /* DSM-115: or when its own branches land on instruction starts
             * read 16/16 and inside instructions read 8/8 (QuickDraw's
             * fast-slab routines: `cmp #$FFFF / beq` reads `cmp #$FF / sbc
             * long,X` and decodes cleanly either way). */
            else if (dsm115_branch_misses(seg, w) < dsm115_branch_misses(seg, e))
                verdict = -1;
            if (dbg && verdict == -1)
                fprintf(stderr, "DSM113/115 segment %zu at $%06X follows the object\n",
                        s, (unsigned)flat);
        }
        if (verdict >= 0 && verdict != (int)go_wide) {
            ctx->entry_width_off[ctx->entry_width_count] = flat;
            ctx->entry_width_wide[ctx->entry_width_count] = (uint8_t)verdict;
            ctx->entry_width_count++;
            if (dbg)
                fprintf(stderr, "DSM107   segment %zu at $%06X: 8/8 %zu, 16/16 %zu -> %s\n",
                        s, (unsigned)flat, sn[s], sw[s], verdict ? "16/16" : "8/8");
        }
        flat += (uint32_t)seg->data_len;
    }
    free(sn);
    free(sw);
}

static int load_omf(disasm_context_t *ctx, const char *path) {
    ctx->omf = omf_file_read(path);
    if (!ctx->omf) return -1;

    if (ctx->omf->segment_count == 0) return 0;

    /* Calculate total size across all code segments */
    size_t total_size = 0;
    for (size_t s = 0; s < ctx->omf->segment_count; s++) {
        omf_segment_t *seg = &ctx->omf->segments[s];
        if (seg->data_len > 0) {
            total_size += seg->data_len;
        }
    }

    /* Ledger DSM-47.  An object can be nothing but named, ZERO-LENGTH segments --
     * `ControlMgr/DummyDrag.asm` is `~MAIN` (0) plus `WindDragRect` (0), and
     * `VideoMix/Equates.asm` the same.  Returning here skipped the segment-boundary
     * analysis below, so the emitter saw no structure, declared no PROCs, and the
     * object came back with FEWER SEGMENTS than it went in with.  Segment numbers
     * are what every INTERSEG record is written against (DSM-37), so that is not
     * cosmetic -- and it hid because the code bytes compare identical when there
     * are none.
     *
     * The boundaries are still recorded, all at offset 0 with zero length: they
     * occupy no bytes but they do occupy positions. */
    if (total_size == 0) {
        bool any_named = false;
        for (size_t s = 0; s < ctx->omf->segment_count; s++) {
            const char *nm = ctx->omf->segments[s].seg_name;
            if (nm[0] != '\0' && strcmp(nm, "~MAIN") != 0) any_named = true;
        }
        if (any_named && ctx->omf->segment_count > 1) {
            ctx->seg_boundaries = (seg_boundary_t*)calloc(
                ctx->omf->segment_count, sizeof(seg_boundary_t));
            if (ctx->seg_boundaries) {
                ctx->seg_boundary_count = ctx->omf->segment_count;
                for (size_t s = 0; s < ctx->omf->segment_count; s++) {
                    seg_boundary_t *b = &ctx->seg_boundaries[s];
                    const char *nm = ctx->omf->segments[s].seg_name;
                    if (nm[0] != '\0')
                        snprintf(b->name, sizeof(b->name), "%s", nm);
                    else
                        snprintf(b->name, sizeof(b->name), "SEG_%zu", s);
                    b->offset = 0;
                    b->length = 0;
                    b->kind   = ctx->omf->segments[s].kind;
                    b->org    = ctx->omf->segments[s].org;
                }
            }
        }
        return 0;
    }

    /* Allocate unified buffer */
    ctx->data = input_alloc(total_size);
    if (!ctx->data) return -1;
    ctx->data_size = total_size;

    /* Use first non-empty segment's org as base address */
    ctx->base_address = 0;
    for (size_t s = 0; s < ctx->omf->segment_count; s++) {
        if (ctx->omf->segments[s].data_len > 0) {
            ctx->base_address = ctx->omf->segments[s].org;
            break;
        }
    }

    /* Count non-empty segments and check if any have non-default names */
    size_t non_empty_count = 0;
    bool has_named_segment = false;
    for (size_t s = 0; s < ctx->omf->segment_count; s++) {
        if (ctx->omf->segments[s].data_len > 0) {
            non_empty_count++;
            if (ctx->omf->segments[s].seg_name[0] != '\0' &&
                strcmp(ctx->omf->segments[s].seg_name, "~MAIN") != 0) {
                has_named_segment = true;
            }
        }
    }

    /* Allocate segment boundary array for multi-segment or named-segment files */
    if (non_empty_count > 1 || (non_empty_count == 1 && has_named_segment)) {
        /* Ledger DSM-37: sized for EVERY segment, including the ones with no
         * code.  They occupy no bytes but they do occupy a position, and the
         * position is what an INTERSEG record names. */
        size_t all = ctx->omf->segment_count;
        ctx->seg_boundaries = (seg_boundary_t*)calloc(all, sizeof(seg_boundary_t));
        ctx->seg_boundary_count = all;
    }

    /* Copy all segments sequentially, import symbols, track boundaries */
    size_t offset = 0;
    size_t seg_idx = 0;
    for (size_t s = 0; s < ctx->omf->segment_count; s++) {
        omf_segment_t *seg = &ctx->omf->segments[s];
        /* Ledger DSM-37.  A segment with no CODE is still a segment.  Skipping
         * it dropped it from the emitted source entirely, and every following
         * segment then moved down one position -- so every INTERSEG record's
         * `seg=N` named a different segment after reassembly.
         *
         * `VD.asm` is the demonstration: its `Equates` segment holds 82 bytes
         * of symbol records and zero code, the reassembly came back with 47
         * segments instead of 48, and 455 bytes of the LINKED image differed
         * while the code was byte-identical -- 0 differing bytes out of 3569.
         * Nothing was wrong with the code; the references pointed at the
         * wrong segments.
         *
         * It keeps its place in the boundary list now.  It contributes no
         * bytes, so `offset` does not move and the image is unchanged. */
        if (seg->data_len > 0)
            memcpy(ctx->data + offset, seg->data, seg->data_len);

        /* Record segment boundary */
        if (ctx->seg_boundaries) {
            seg_boundary_t *b = &ctx->seg_boundaries[seg_idx];
            if (seg->seg_name[0] != '\0') {
                snprintf(b->name, sizeof(b->name), "%s", seg->seg_name);
            } else {
                snprintf(b->name, sizeof(b->name), "SEG_%zu", seg_idx);
            }
            b->offset = (uint32_t)offset;
            b->length = (uint32_t)seg->data_len;
            b->kind = seg->kind;
            b->org = seg->org;
            /* DSM-120: the LOADNAME, so the round trip can keep it. */
            snprintf(b->load_name, sizeof(b->load_name), "%s", seg->load_name);
            for (size_t k = strlen(b->load_name); k > 0
                 && (b->load_name[k - 1] == ' ' || b->load_name[k - 1] == '\0'); k--)
                b->load_name[k - 1] = '\0';
        }

        /* Add segment name as label at boundary (single-segment mode only) */
        if (!ctx->seg_boundaries && seg->seg_name[0] != '\0') {
            uint32_t seg_addr = ctx->base_address + (uint32_t)offset;
            symtab_define(ctx->symbols, seg->seg_name,
                         seg_addr, SYM_LABEL, 0);
        }

        /* Import symbols, adjusting offsets to unified buffer position */
        for (size_t i = 0; i < seg->symbol_count; i++) {
            symtab_define(ctx->symbols, seg->symbols[i].name,
                         ctx->base_address + (uint32_t)offset + seg->symbols[i].value,
                         SYM_LABEL, 0);
        }

        offset += seg->data_len;
        seg_idx++;
    }

    /* Detect entry point if not explicitly set */
    if (ctx->options.entry_point == 0) {
        /* Check OMF segment entry fields */
        size_t seg_offset = 0;
        for (size_t s = 0; s < ctx->omf->segment_count; s++) {
            omf_segment_t *seg = &ctx->omf->segments[s];
            if (seg->data_len == 0) continue;
            if (seg->entry != 0) {
                ctx->options.entry_point = ctx->base_address +
                    (uint32_t)seg_offset + seg->entry;
                break;
            }
            seg_offset += seg->data_len;
        }

        /* Ledger DSM-117.  No ENTRY field: the entry is the first byte of
         * the first segment, which is where trace_flow starts with
         * entry_point 0.  This used to scan the whole object for the first
         * `clc / xce` and take it as the program entry -- GQuit's lies in
         * seg_b0, so `setup` at $6800 ("Standard entry point is at $6800")
         * was never traced and its code came out DB or by gap recovery;
         * MliSrc's is in the loader's middle.  Heuristic discovery still
         * seeds a `clc / xce` as a prologue. */
    }

    dsm107_choose_entry_width(ctx);
    return 0;
}

static int load_input(disasm_context_t *ctx) {
    const char *path = ctx->options.input_file;

    /* UCSD Pascal .CODE files are handled in main.c, not here */
    if (ctx->options.input_format == DISASM_INPUT_UCSD_PASCAL) {
        set_error("UCSD Pascal .CODE files are handled by the p-code disassembler");
        return -1;
    }

    /* For auto-detection, read file and check if it's valid OMF */
    if (ctx->options.input_format == DISASM_INPUT_AUTO) {
        size_t size;
        uint8_t *data = read_file(path, &size);
        if (data) {
            bool is_omf = omf_is_valid(data, size);
            free(data);
            if (is_omf) {
                clear_error();
                if (load_omf(ctx, path) == 0) return 0;
                /* Ledger DSM-130.  The header says OMF but the reader refused
                 * the body; the raw-binary fallback below decodes header bytes
                 * as code.  Say so: SCSIM.Misc (DSM-129) came back as one
                 * `~MAIN` of header bytes with exit 0 and no word. */
                const char *why = get_error();
                fprintf(stderr,
                        "deasmiigs: warning: %s has an OMF header but was not read as OMF (%s); "
                        "decoding it as a raw binary (use --format omf to fail instead)\n",
                        path, why ? why : "reader refused it");
            }
        }
        /* Fall back to binary */
        return load_binary(ctx, path);
    }

    /* Explicit format specified */
    if (ctx->options.input_format == DISASM_INPUT_OMF) {
        return load_omf(ctx, path);
    }

    /* Binary format */
    return load_binary(ctx, path);
}

/*===========================================================================
 * Target Collection
 *===========================================================================*/

static void add_target(disasm_context_t *ctx, uint32_t addr) {
    /* Check if already have this target */
    for (size_t i = 0; i < ctx->target_count; i++) {
        if (ctx->targets[i] == addr) return;
    }

    /* Expand if needed */
    if (ctx->target_count >= ctx->target_capacity) {
        size_t new_cap = ctx->target_capacity * 2;
        uint32_t *new_arr = (uint32_t*)realloc_safe(ctx->targets,
                               new_cap * sizeof(uint32_t));
        if (!new_arr) return;
        ctx->targets = new_arr;
        ctx->target_capacity = new_cap;
    }

    ctx->targets[ctx->target_count++] = addr;
}

/*===========================================================================
 * Data Detection Heuristics
 *===========================================================================*/

/* TUNE-003: Detect 2-byte little-endian tables whose entries
 * all fall within a known display-memory range.  Apple II / IIgs
 * firmware commonly stores per-row base-address lookups (LNTBL for
 * text, HGR scanline tables, SHR scanline tables).  When a run of
 * at least 8 consecutive 16-bit entries is found within one of
 * these ranges, the table's start address gets a descriptive symbol.
 *
 * MUST run AFTER all flow-recovery phases (recover_code_gaps,
 * validate_code_regions, xref_analyze, jump-table resolution) so
 * that the is_code bitmap and ctx->edges are maximally complete —
 * otherwise false positives slip through when a byte sequence
 * numerically matches the screen-range + origin checks but is
 * actually code the flow tracer just hadn't reached yet. */
static void detect_screen_line_tables(disasm_context_t *ctx) {
    /* Valid low-byte pattern for each table kind.  Real Apple II
     * line tables start at one of a small set of column offsets;
     * requiring the first entry to match rules out opaque byte
     * sequences that happen to fall in the range numerically
     * (e.g., testrom's softswitch offset table at $F8EF whose
     * bytes $11,$12,... read as 16-bit pairs land in $2000-$3FFF
     * but are not a hires table). */
    static const struct {
        uint16_t lo;
        uint16_t hi;
        uint8_t  valid_lo_bytes[4];
        uint8_t  valid_lo_count;
        const char *name;
    } screen_table_ranges[] = {
        /* Text: rows start at col-offset $00, $28, or $50 */
        {0x0400, 0x07FF, {0x00, 0x28, 0x50}, 3, "TextLineTable_Page1"},
        {0x0800, 0x0BFF, {0x00, 0x28, 0x50}, 3, "TextLineTable_Page2"},
        /* Hires / SHR: each scanline is aligned to $00 or $80 */
        {0x2000, 0x3FFF, {0x00, 0x80},       2, "HiresLineTable_Page1"},
        {0x4000, 0x5FFF, {0x00, 0x80},       2, "HiresLineTable_Page2"},
        {0x2000, 0x9FFF, {0x00, 0x80, 0xA0}, 3, "SHRLineTable"},
    };
    const size_t MIN_ENTRIES = 8;
    size_t off = 0;
    while (off + 2 * MIN_ENTRIES <= ctx->data_size) {
        /* Skip bytes identified as code */
        if (ctx->is_code && (ctx->is_code[off / 8] & (1 << (off % 8)))) {
            off++;
            continue;
        }
        bool matched = false;
        for (size_t r = 0;
             r < sizeof(screen_table_ranges)/sizeof(screen_table_ranges[0]);
             r++) {
            uint16_t lo = screen_table_ranges[r].lo;
            uint16_t hi = screen_table_ranges[r].hi;
            if (off + 1 >= ctx->data_size) continue;
            uint8_t first_lo = ctx->data[off];
            bool first_ok = false;
            for (uint8_t k = 0; k < screen_table_ranges[r].valid_lo_count; k++) {
                if (first_lo == screen_table_ranges[r].valid_lo_bytes[k]) {
                    first_ok = true;
                    break;
                }
            }
            if (!first_ok) continue;
            size_t n = 0;
            while (off + 2 * (n + 1) <= ctx->data_size) {
                size_t e_off = off + 2 * n;
                if (ctx->is_code &&
                    (ctx->is_code[e_off / 8] & (1 << (e_off % 8)))) break;
                uint16_t v = (uint16_t)ctx->data[e_off] |
                             ((uint16_t)ctx->data[e_off + 1] << 8);
                if (v < lo || v > hi) break;
                n++;
            }
            if (n >= MIN_ENTRIES) {
                uint32_t addr = ctx->base_address + (uint32_t)off;
                const char *existing =
                    symtab_name_for_value(ctx->symbols, addr);
                bool can_claim = !existing ||
                    strncmp(existing, "data_", 5) == 0 ||
                    strncmp(existing, "loc_", 4) == 0 ||
                    strncmp(existing, "L_", 2) == 0;
                /* Reject if flow tracer / CFG has ANY incoming edge
                 * to this address (call, jump, branch, fall-through)
                 * — a screen-table is strictly data and cannot be a
                 * control-flow destination. */
                if (can_claim) {
                    for (size_t ei = 0; ei < ctx->edge_count; ei++) {
                        if (ctx->edges[ei].to_addr == addr) {
                            can_claim = false;
                            break;
                        }
                    }
                }
                /* Reject if xrefs show any code-flow incoming (another
                 * safety net; the xref engine runs BEFORE this detector
                 * now, so its records are authoritative). */
                if (can_claim && ctx->disasm_xref_ctx) {
                    for (size_t xi = 0;
                         xi < ctx->disasm_xref_ctx->ref_count; xi++) {
                        const disasm_xref_entry_t *xref =
                            &ctx->disasm_xref_ctx->refs[xi];
                        if (xref->to_addr == addr &&
                            (xref->type == DISASM_XREF_CALL ||
                             xref->type == DISASM_XREF_JUMP ||
                             xref->type == DISASM_XREF_BRANCH)) {
                            can_claim = false;
                            break;
                        }
                    }
                }
                if (can_claim) {
                    char label[48];
                    snprintf(label, sizeof(label), "%s",
                             screen_table_ranges[r].name);
                    if (symtab_lookup(ctx->symbols, label)) {
                        snprintf(label, sizeof(label), "%s_%06X",
                                 screen_table_ranges[r].name, addr);
                    }
                    if (existing) {
                        symtab_rename(ctx->symbols, existing, label);
                    } else {
                        symtab_define(ctx->symbols, label, addr,
                                      SYM_LABEL, 0);
                    }
                    if (ctx->options.verbosity_level >= 1) {
                        fprintf(stderr,
                            "Screen-table detection: %s @ $%06X "
                            "(%zu entries)\n",
                            label, addr, n);
                    }
                }
                off += 2 * n;
                matched = true;
                break;
            }
        }
        if (!matched) off++;
    }
}

static void detect_data_regions(disasm_context_t *ctx) {
    if (!ctx->is_data) {
        ctx->is_data = (uint8_t*)alloc_zero((ctx->data_size + 7) / 8);
    }

    /* Heuristic 1: BRK (0x00) clusters indicate data regions */
    size_t brk_count = 0;
    for (size_t i = 0; i < ctx->data_size; i++) {
        if (ctx->data[i] == 0x00) {
            brk_count++;
            if (brk_count >= 4) {  /* Lowered from 8 to catch more data */
                /* Mark this region as data (4+ consecutive zeros) */
                for (size_t j = i - brk_count + 1; j <= i; j++) {
                    ctx->is_data[j / 8] |= (1 << (j % 8));
                }
            }
        } else {
            brk_count = 0;
        }
    }

    /* Heuristic 1b: BRK followed by suspicious patterns */
    for (size_t i = 0; i + 3 < ctx->data_size; i++) {
        if (ctx->data[i] == 0x00) {  /* BRK */
            /* Check if next few bytes look like data, not code */
            uint8_t next1 = ctx->data[i + 1];
            uint8_t next2 = ctx->data[i + 2];

            /* Pattern: BRK followed by address-like data (high bytes 0x00-0x02) */
            if (next1 < 0x03 && next2 < 0x10) {
                /* Likely a pointer table entry, not real BRK */
                ctx->is_data[i / 8] |= (1 << (i % 8));
                ctx->is_data[(i+1) / 8] |= (1 << ((i+1) % 8));
                ctx->is_data[(i+2) / 8] |= (1 << ((i+2) % 8));
            }

            /* Pattern: BRK in middle of printable text (Iteration 53: use lookup table) */
            bool prev_printable = (i > 0 && IS_ANY_PRINTABLE(ctx->data[i-1]));
            bool next_printable = IS_ANY_PRINTABLE(next1);
            if (prev_printable && next_printable) {
                /* BRK in string - mark as data */
                ctx->is_data[i / 8] |= (1 << (i % 8));
            }
        }
    }

    /* Heuristic 1c: High density of BRK in a region */
    for (size_t i = 0; i + 16 < ctx->data_size; i += 8) {
        size_t zeros = 0;
        for (size_t j = 0; j < 16; j++) {
            if (ctx->data[i + j] == 0x00) zeros++;
        }
        if (zeros >= 6) {  /* 6+ zeros in 16 bytes = likely data */
            for (size_t j = 0; j < 16; j++) {
                ctx->is_data[(i + j) / 8] |= (1 << ((i + j) % 8));
            }
        }
    }

    /* Heuristic 2: Printable ASCII strings */
    size_t printable_run = 0;
    size_t run_start = 0;
    for (size_t i = 0; i < ctx->data_size; i++) {
        uint8_t b = ctx->data[i];
        bool is_printable = IS_ANY_PRINTABLE(b);  /* Iteration 53 */

        if (is_printable) {
            if (printable_run == 0) run_start = i;
            printable_run++;
        } else if (b == 0x00 && printable_run >= 4) {
            /* Null-terminated string */
            for (size_t j = run_start; j <= i; j++) {
                ctx->is_data[j / 8] |= (1 << (j % 8));
            }
            printable_run = 0;
        } else if (printable_run >= 5) {
            /* Long printable run without terminator - still data */
            for (size_t j = run_start; j < i; j++) {
                ctx->is_data[j / 8] |= (1 << (j % 8));
            }
            printable_run = 0;
        } else {
            printable_run = 0;
        }
    }

    /* Heuristic 3: Data after RTS/RTL/BRK until next labeled address */
    /* (Applied during flow tracing) */

    /* Heuristic 4: CPU-incompatible opcode density detection.
     * When targeting 6502/65C02, scan 16-byte windows for opcodes that are
     * only valid on 65816. High density of invalid opcodes strongly suggests
     * data (e.g., sprite bitmap tables that happen to decode as 65816 code). */
    if (ctx->options.cpu_target == CPU_6502 || ctx->options.cpu_target == CPU_65C02) {
        for (size_t i = 0; i + 16 <= ctx->data_size; i += 8) {
            /* Skip regions already marked as code by the flow tracer */
            if (ctx->is_code && (ctx->is_code[i / 8] & (1 << (i % 8)))) continue;

            size_t invalid_count = 0;
            for (size_t j = 0; j < 16 && i + j < ctx->data_size; j++) {
                if (!lib65816_validate_opcode_for_cpu(ctx->data[i + j],
                                                       ctx->options.cpu_target)) {
                    invalid_count++;
                }
            }
            if (invalid_count >= 8) {  /* >50% invalid = almost certainly data */
                for (size_t j = 0; j < 16 && i + j < ctx->data_size; j++) {
                    ctx->is_data[(i + j) / 8] |= (1 << ((i + j) % 8));
                }
            }
        }
    }

    /* Heuristic 5: Indexed addressing data table detection.
     * Scan cached instructions for absolute,X and absolute,Y accesses.
     * The operand addresses are potential data table bases — mark non-code
     * regions starting at those addresses as data. */
    if (ctx->instr_cache && ctx->instr_cache_count > 0) {
        for (size_t i = 0; i < ctx->instr_cache_count; i++) {
            addr_mode_t mode = ctx->instr_cache[i].addr_mode;
            if (mode != AM_ABSOLUTE_X && mode != AM_ABSOLUTE_Y) continue;

            uint32_t table_addr = ctx->instr_cache[i].operand & 0xFFFF;
            if (table_addr < ctx->base_address ||
                table_addr >= ctx->base_address + ctx->data_size) continue;

            uint32_t table_off = table_addr - ctx->base_address;

            /* Only mark as data if the flow tracer didn't mark it as code */
            if (ctx->is_code && (ctx->is_code[table_off / 8] & (1 << (table_off % 8))))
                continue;

            /* Mark a reasonable extent as data (up to 256 bytes or next code) */
            for (size_t j = 0; j < 256 && table_off + j < ctx->data_size; j++) {
                if (ctx->is_code &&
                    (ctx->is_code[(table_off + j) / 8] & (1 << ((table_off + j) % 8)))) {
                    break;  /* Stop at code boundary */
                }
                ctx->is_data[(table_off + j) / 8] |= (1 << ((table_off + j) % 8));
            }
        }
    }

    /* Heuristic 6: Pointer table detection.
     * Look for sequences of 3+ consecutive 16-bit values that all point
     * within the binary's address range. Typical for jump tables, sprite
     * pointer tables, and string address tables in 6502/65816 code. */
    if (ctx->data_size >= 6) {
        size_t ptr_run = 0;
        size_t ptr_start = 0;
        /* Compare candidate targets against the FULL 32-bit address range.
         * Masking the endpoints to 16 bits (the old behaviour) wrapped and
         * inverted the range test for any program whose unified data spans
         * >= 64 KB.  A table entry is a 16-bit value, so reconstruct the
         * candidate address by combining it with the base address's bank. */
        uint32_t range_lo = ctx->base_address;
        uint32_t range_hi = ctx->base_address + ctx->data_size;
        uint32_t base_bank = ctx->base_address & 0xFF0000;

        for (size_t i = 0; i + 1 < ctx->data_size; i += 2) {
            /* Skip regions already marked as code */
            if (ctx->is_code && (ctx->is_code[i / 8] & (1 << (i % 8)))) {
                if (ptr_run >= 3) {
                    for (size_t j = ptr_start; j < ptr_start + ptr_run * 2 && j < ctx->data_size; j++) {
                        ctx->is_data[j / 8] |= (1 << (j % 8));
                    }
                }
                ptr_run = 0;
                continue;
            }

            uint16_t val = ctx->data[i] | (ctx->data[i + 1] << 8);
            uint32_t cand = base_bank | (uint32_t)val;
            bool is_plausible = (cand >= range_lo && cand < range_hi);

            if (is_plausible) {
                if (ptr_run == 0) ptr_start = i;
                ptr_run++;
            } else {
                if (ptr_run >= 3) {
                    for (size_t j = ptr_start; j < ptr_start + ptr_run * 2 && j < ctx->data_size; j++) {
                        ctx->is_data[j / 8] |= (1 << (j % 8));
                    }
                }
                ptr_run = 0;
            }
        }
        /* Handle run at end of data */
        if (ptr_run >= 3) {
            for (size_t j = ptr_start; j < ptr_start + ptr_run * 2 && j < ctx->data_size; j++) {
                ctx->is_data[j / 8] |= (1 << (j % 8));
            }
        }
    }
}

/**
 * Mark inline GS/OS and ProDOS parameters as data.
 * Called after analyze_call_sites() so call_sites are populated.
 */
static void mark_inline_params_as_data(disasm_context_t *ctx) {
    if (!ctx->call_sites || !ctx->is_data) return;

    for (size_t i = 0; i < ctx->call_site_count; i++) {
        call_site_t *site = &ctx->call_sites[i];
        if (!site->uses_inline_params || site->inline_param_size == 0) continue;

        /* Inline data starts immediately after the call instruction */
        int call_instr_size = site->is_jsl ? 4 : 3;  /* JSL=4, JSR=3 */
        uint32_t data_addr = site->call_addr + (uint32_t)call_instr_size;

        if (data_addr < ctx->base_address) continue;
        uint32_t data_start = data_addr - ctx->base_address;

        for (size_t j = 0; j < site->inline_param_size; j++) {
            size_t offset = data_start + j;
            if (offset < ctx->data_size) {
                ctx->is_data[offset / 8] |= (1 << (offset % 8));
            }
        }
    }
}

/**
 * Add an I/O pattern annotation to the context.
 */
static void add_io_pattern_annotation(disasm_context_t *ctx, uint32_t start_addr,
                                       const io_pattern_result_t *result,
                                       io_pattern_kind_t kind) {
    if (!ctx->io_pattern_annots) {
        ctx->io_pattern_annot_capacity = 16;
        ctx->io_pattern_annots = alloc_zero(
            ctx->io_pattern_annot_capacity * sizeof(io_pattern_annotation_t));
        if (!ctx->io_pattern_annots) return;
    }

    if (ctx->io_pattern_annot_count >= ctx->io_pattern_annot_capacity) {
        size_t new_cap = ctx->io_pattern_annot_capacity * 2;
        void *new_arr = realloc_safe(ctx->io_pattern_annots,
                                      new_cap * sizeof(io_pattern_annotation_t));
        if (!new_arr) return;
        ctx->io_pattern_annots = new_arr;
        ctx->io_pattern_annot_capacity = new_cap;
    }

    io_pattern_annotation_t *annot = &ctx->io_pattern_annots[ctx->io_pattern_annot_count++];
    annot->start_addr = start_addr;
    annot->type = result->type;
    annot->description = result->description;
    annot->kind = (uint8_t)kind;
}

static bool io_pattern_annotation_exists(disasm_context_t *ctx, uint32_t start_addr,
                                         io_pattern_kind_t kind) {
    if (!ctx->io_pattern_annots) return false;
    for (size_t i = 0; i < ctx->io_pattern_annot_count; i++) {
        if (ctx->io_pattern_annots[i].start_addr == start_addr &&
            ctx->io_pattern_annots[i].kind == (uint8_t)kind) {
            return true;
        }
    }
    return false;
}

/**
 * Detect I/O access pattern sequences in the instruction cache.
 * Scans for consecutive instructions accessing $C0xx registers
 * and calls io_patterns_detect() to identify known sequences.
 */
static void detect_io_patterns(disasm_context_t *ctx) {
    if (!ctx->instr_cache || ctx->instr_cache_count == 0) return;

    uint16_t io_addrs[8];
    size_t io_count = 0;
    uint32_t seq_start = 0;

    for (size_t i = 0; i < ctx->instr_cache_count; i++) {
        uint16_t operand = (uint16_t)(ctx->instr_cache[i].operand & 0xFFFF);
        addr_mode_t mode = ctx->instr_cache[i].addr_mode;

        /* Only consider absolute addressing modes that reference $C0xx */
        bool is_io_access = (mode == AM_ABSOLUTE || mode == AM_ABSOLUTE_X ||
                             mode == AM_ABSOLUTE_Y) &&
                            (operand >= 0xC000 && operand <= 0xC0FF);

        if (is_io_access) {
            if (io_count == 0) seq_start = ctx->instr_cache[i].address;
            if (io_count < 8) {
                io_addrs[io_count++] = operand;
            }
        } else if (io_count >= 2) {
            /* End of I/O sequence - check for patterns */
            io_pattern_result_t result;
            if (io_patterns_detect(io_addrs, io_count, &result)) {
                if (!io_pattern_annotation_exists(ctx, seq_start, IO_PATTERN_KIND_SEQUENCE)) {
                    add_io_pattern_annotation(ctx, seq_start, &result, IO_PATTERN_KIND_SEQUENCE);
                }
            }
            io_count = 0;
        } else {
            io_count = 0;
        }
    }

    /* Check trailing sequence */
    if (io_count >= 2) {
        io_pattern_result_t result;
        if (io_patterns_detect(io_addrs, io_count, &result)) {
            if (!io_pattern_annotation_exists(ctx, seq_start, IO_PATTERN_KIND_SEQUENCE)) {
                add_io_pattern_annotation(ctx, seq_start, &result, IO_PATTERN_KIND_SEQUENCE);
            }
        }
    }
}

/**
 * Detect single-instruction I/O access patterns in the instruction cache.
 * Adds an annotation per instruction so output can reference it without
 * doing detection inline.
 */
static void detect_io_patterns_single(disasm_context_t *ctx) {
    if (!ctx->instr_cache || ctx->instr_cache_count == 0) return;

    for (size_t i = 0; i < ctx->instr_cache_count; i++) {
        const disasm_instr_t *instr = &ctx->instr_cache[i];
        uint32_t effective_addr = 0;
        bool has_addr = false;

        if (instr->addr_mode == AM_ABSOLUTE || instr->addr_mode == AM_ABSOLUTE_X ||
            instr->addr_mode == AM_ABSOLUTE_Y) {
            effective_addr = instr->operand & 0xFFFF;
            has_addr = true;
        } else if (instr->addr_mode == AM_ABSOLUTE_LONG ||
                   instr->addr_mode == AM_ABSOLUTE_X_LONG) {
            effective_addr = instr->operand & 0xFFFFFF;
            has_addr = true;
        }

        if (!has_addr || !io_patterns_is_io_addr(effective_addr)) continue;

        inst_access_type_t access = annot_get_access_type(instr->bytes[0]);
        bool is_write = (access == INST_ACCESS_WRITE || access == INST_ACCESS_RMW);
        io_pattern_result_t result;
        if (io_patterns_detect_single((uint16_t)effective_addr, is_write, &result)) {
            if (!io_pattern_annotation_exists(ctx, instr->address, IO_PATTERN_KIND_SINGLE)) {
                add_io_pattern_annotation(ctx, instr->address, &result, IO_PATTERN_KIND_SINGLE);
            }
        }
    }
}

/*===========================================================================
 * Function Boundary Detection
 *===========================================================================*/

static DEASMIIGS_UNUSED void add_function_info(disasm_context_t *ctx, uint32_t entry, uint32_t end,
                              int16_t stack_depth, uint8_t param_bytes,
                              bool is_leaf, bool uses_dp, bool returns_value) {
    if (!ctx->func_info) {
        ctx->func_info_capacity = 64;
        ctx->func_info = alloc_zero(ctx->func_info_capacity * sizeof(*ctx->func_info));
    }

    if (ctx->func_info_count >= ctx->func_info_capacity) {
        size_t new_cap = ctx->func_info_capacity * 2;
        void *new_arr = realloc_safe(ctx->func_info, new_cap * sizeof(*ctx->func_info));
        if (!new_arr) return;
        ctx->func_info = new_arr;
        ctx->func_info_capacity = new_cap;
    }

    ctx->func_info[ctx->func_info_count].entry = entry;
    ctx->func_info[ctx->func_info_count].end = end;
    ctx->func_info[ctx->func_info_count].stack_depth = stack_depth;
    ctx->func_info[ctx->func_info_count].param_bytes = param_bytes;
    ctx->func_info[ctx->func_info_count].is_leaf = is_leaf;
    ctx->func_info[ctx->func_info_count].uses_dp = uses_dp;
    ctx->func_info[ctx->func_info_count].returns_value = returns_value;
    ctx->func_info_count++;
}

static void detect_function_boundaries(disasm_context_t *ctx) {
    if (!ctx->data || ctx->data_size == 0) return;

    /* Analyze each detected function entry point */
    for (size_t f = 0; f < ctx->function_count; f++) {
        uint32_t entry = ctx->functions[f];
        uint32_t offset = entry - ctx->base_address;
        if (offset >= ctx->data_size) continue;

        /* Track function characteristics */
        uint32_t func_end = entry;
        int16_t stack_depth = 0;
        uint8_t param_bytes = 0;
        bool is_leaf = true;
        bool uses_dp = false;
        bool returns_value = false;
        bool in_function = true;

        /* Scan the function looking for return and call instructions */
        while (offset < ctx->data_size && in_function) {
            uint32_t addr = ctx->base_address + offset;
            uint8_t opcode = ctx->data[offset];

            /* Get instruction length */
            mnemonic_t mnemonic;
            addr_mode_t mode;
            int len = opcode_lookup(opcode, ctx->cpu_state.m_flag,
                                   ctx->cpu_state.x_flag, &mnemonic, &mode);
            if (len <= 0) {
                in_function = false;
                break;
            }

            /* Track stack operations */
            switch (opcode) {
                case 0x48: case 0x08: case 0xDA: case 0x5A:  /* PHA/PHP/PHX/PHY */
                case 0x8B: case 0x0B: case 0x4B:              /* PHB/PHD/PHK */
                case 0xD4: case 0xF4: case 0x62:              /* PEI/PEA/PER */
                    stack_depth++;
                    break;

                case 0x68: case 0x28: case 0xFA: case 0x7A:  /* PLA/PLP/PLX/PLY */
                case 0xAB: case 0x2B:                         /* PLB/PLD */
                    stack_depth--;
                    break;

                case 0x20: case 0xFC:  /* JSR abs / JSR (abs,X) */
                    is_leaf = false;
                    break;

                case 0x22:  /* JSL */
                    is_leaf = false;
                    break;

                case 0x60:  /* RTS */
                    func_end = addr + 1;
                    in_function = false;
                    break;

                case 0x6B:  /* RTL */
                    func_end = addr + 1;
                    in_function = false;
                    break;

                case 0x40:  /* RTI */
                    func_end = addr + 1;
                    in_function = false;
                    break;

                case 0x4C: case 0x5C:  /* JMP abs / JML */
                    /* Unconditional jump might end function */
                    func_end = addr + len;
                    in_function = false;
                    break;
            }

            /* Check for direct page usage */
            if (mode == ADDR_DP || mode == ADDR_DP_X || mode == ADDR_DP_Y ||
                mode == ADDR_DP_IND || mode == ADDR_DP_IND_X || mode == ADDR_DP_IND_Y ||
                mode == ADDR_DP_IND_LONG || mode == ADDR_DP_IND_LONG_Y) {
                uses_dp = true;
            }

            /* Check for return value (LDA before RTS/RTL) */
            if ((opcode == 0x60 || opcode == 0x6B) && offset > 0) {
                uint8_t prev = ctx->data[offset - 1];
                /* Previous was likely a load to A */
                if (prev == 0xA9 || prev == 0xA5 || prev == 0xAD ||
                    prev == 0xB5 || prev == 0xBD || prev == 0xB9) {
                    returns_value = true;
                }
            }

            offset += len;
        }

        /* Calculate parameter bytes (negative stack depth at end) */
        if (stack_depth < 0) {
            param_bytes = (uint8_t)(-stack_depth);
        }

        add_function_info(ctx, entry, func_end, stack_depth, param_bytes,
                         is_leaf, uses_dp, returns_value);
    }
}

static DEASMIIGS_UNUSED void analyze_stack_usage(disasm_context_t *ctx) {
    /* Analyze each function for stack frame patterns */
    for (size_t f = 0; f < ctx->func_info_count; f++) {
        uint32_t entry = ctx->func_info[f].entry;
        uint32_t offset = entry - ctx->base_address;
        if (!deasm_has_bytes(offset, 7, ctx->data_size)) continue;   /* EXT-04: wrap-safe */

        /* Look for stack frame setup: TSC; SEC; SBC #size; TCS */
        if (ctx->data[offset] == 0x3B &&      /* TSC */
            ctx->data[offset + 1] == 0x38 &&  /* SEC */
            ctx->data[offset + 2] == 0xE9) {  /* SBC #imm */
            /* This function uses a stack frame */
            uint16_t frame_size = ctx->data[offset + 3];
            if (ctx->cpu_state.m_flag == false) {  /* 16-bit A */
                frame_size |= (ctx->data[offset + 4] << 8);
            }
            /* Could store frame_size in func_info if needed */
            (void)frame_size;
        }

        /* Look for TCD pattern (sets up direct page from stack) */
        for (size_t i = offset; i < offset + 20 && i < ctx->data_size; i++) {
            if (ctx->data[i] == 0x5B) {  /* TCD */
                ctx->func_info[f].uses_dp = true;
                break;
            }
        }
    }
}

/*===========================================================================
 * Variable Scope Tracking
 *===========================================================================*/

#define VAR_LOC_ZP      0   /* Zero page ($00-$FF) */
#define VAR_LOC_DP      1   /* Direct page (via TCD) */
#define VAR_LOC_STACK   2   /* Stack-relative */
#define VAR_LOC_ABS     3   /* Absolute address */

static void add_variable(disasm_context_t *ctx, uint32_t func_entry,
                         uint8_t location, uint16_t offset, uint8_t size,
                         uint32_t def_addr) {
    if (!ctx->variables) {
        ctx->var_capacity = 128;
        ctx->variables = alloc_zero(ctx->var_capacity * sizeof(*ctx->variables));
    }

    if (ctx->var_count >= ctx->var_capacity) {
        size_t new_cap = ctx->var_capacity * 2;
        void *tmp = realloc(ctx->variables, new_cap * sizeof(*ctx->variables));
        if (!tmp) return;
        ctx->variables = tmp;
        ctx->var_capacity = new_cap;
    }

    /* Check if variable already exists */
    for (size_t i = 0; i < ctx->var_count; i++) {
        if (ctx->variables[i].func_entry == func_entry &&
            ctx->variables[i].location == location &&
            ctx->variables[i].offset == offset) {
            /* Update last use */
            ctx->variables[i].last_use = def_addr;
            return;
        }
    }

    /* Add new variable */
    size_t idx = ctx->var_count++;
    ctx->variables[idx].func_entry = func_entry;
    ctx->variables[idx].location = location;
    ctx->variables[idx].offset = offset;
    ctx->variables[idx].size = size;
    ctx->variables[idx].first_def = def_addr;
    ctx->variables[idx].last_use = def_addr;

    /* Auto-generate name */
    const char *prefix;
    switch (location) {
        case VAR_LOC_ZP:    prefix = "zp"; break;
        case VAR_LOC_DP:    prefix = "dp"; break;
        case VAR_LOC_STACK: prefix = "local"; break;
        default:            prefix = "var"; break;
    }
    snprintf(ctx->variables[idx].name, sizeof(ctx->variables[idx].name),
             "%s_%02X", prefix, offset);
}

static uint8_t detect_variable_size(const disasm_instr_t *instr) {
    if (!instr) return 1;
    switch (instr->mnemonic) {
        case I_LDX:
        case I_LDY:
        case I_STX:
        case I_STY:
        case I_CPX:
        case I_CPY:
            return instr->cpu_state.x_flag ? 1 : 2;
        default:
            return instr->cpu_state.m_flag ? 1 : 2;
    }
}

static void detect_variable_scopes(disasm_context_t *ctx) {
    if (!ctx->instr_cache || ctx->instr_cache_count == 0) return;
    if (ctx->func_info_count == 0) return;

    /* Analyze each function for local variable usage */
    disasm_instr_t **range = (disasm_instr_t**)alloc_zero(
        ctx->instr_cache_count * sizeof(*range));
    if (!range) return;

    for (size_t f = 0; f < ctx->func_info_count; f++) {
        uint32_t entry = ctx->func_info[f].entry;
        uint32_t end = ctx->func_info[f].end;
        if (end <= entry) continue;

        size_t count = instr_cache_get_range(ctx, entry, end,
                                             range, ctx->instr_cache_count);

        for (size_t i = 0; i < count; i++) {
            disasm_instr_t *instr = range[i];
            if (!instr) continue;
            addr_mode_t mode = instr->addr_mode;
            uint8_t var_size = detect_variable_size(instr);
            uint16_t offset8 = (uint16_t)(instr->operand & 0xFF);

            /* Detect variable accesses based on addressing mode */
            if (mode == ADDR_DP || mode == ADDR_DP_X || mode == ADDR_DP_Y) {
                /* Direct page access */
                add_variable(ctx, entry, VAR_LOC_DP, offset8,
                             var_size, instr->address);
            } else if (mode == ADDR_DP_IND || mode == ADDR_DP_IND_X ||
                       mode == ADDR_DP_IND_Y) {
                /* Direct page indirect - pointer */
                add_variable(ctx, entry, VAR_LOC_DP, offset8,
                             2, instr->address);
            } else if (mode == ADDR_DP_IND_LONG || mode == ADDR_DP_IND_LONG_Y) {
                /* Direct page indirect long - 24-bit pointer */
                add_variable(ctx, entry, VAR_LOC_DP, offset8,
                             4, instr->address);  /* 3-byte pointer + padding */
            } else if (mode == ADDR_SR) {
                /* Stack-relative access - local variable */
                add_variable(ctx, entry, VAR_LOC_STACK, offset8,
                             var_size, instr->address);
            } else if (mode == ADDR_SR_IND_Y) {
                /* Stack-relative indirect - pointer to data */
                add_variable(ctx, entry, VAR_LOC_STACK, offset8,
                             2, instr->address);
            }
        }
    }

    free(range);
}

/*===========================================================================
 * Cross-Reference Generation
 *===========================================================================*/

#define XREF_CODE_CALL  0   /* JSR/JSL call */
#define XREF_CODE_JUMP  1   /* JMP/BRA/Bxx branch */
#define XREF_DATA_READ  2   /* LDA/LDX/LDY etc. */
#define XREF_DATA_WRITE 3   /* STA/STX/STY etc. */

static DEASMIIGS_UNUSED void add_xref(disasm_context_t *ctx, uint32_t from, uint32_t to,
                     uint8_t ref_type) {
    if (!ctx->xrefs) {
        ctx->xref_capacity = 512;
        ctx->xrefs = alloc_zero(ctx->xref_capacity * sizeof(*ctx->xrefs));
    }

    if (ctx->xref_count >= ctx->xref_capacity) {
        size_t new_cap = ctx->xref_capacity * 2;
        void *tmp = realloc(ctx->xrefs, new_cap * sizeof(*ctx->xrefs));
        if (!tmp) return;
        ctx->xrefs = tmp;
        ctx->xref_capacity = new_cap;
    }

    /* Add cross-reference */
    size_t idx = ctx->xref_count++;
    ctx->xrefs[idx].from_addr = from;
    ctx->xrefs[idx].to_addr = to;
    ctx->xrefs[idx].ref_type = ref_type;
}

static DEASMIIGS_UNUSED void generate_xrefs(disasm_context_t *ctx) {
    if (!ctx->data || ctx->data_size == 0) return;

    size_t offset = 0;
    while (offset < ctx->data_size) {
        uint32_t addr = ctx->base_address + (uint32_t)offset;
        uint8_t opcode = ctx->data[offset];

        mnemonic_t mnemonic;
        addr_mode_t mode;
        int len = opcode_lookup(opcode, ctx->cpu_state.m_flag,
                               ctx->cpu_state.x_flag, &mnemonic, &mode);
        if (len <= 0) {
            offset++;
            continue;
        }

        /* Get target address for branch/jump/call */
        uint32_t target = 0;
        bool has_target = false;
        uint8_t ref_type = 0;

        switch (opcode) {
            /* Calls */
            case 0x20:  /* JSR abs */
                if (offset + 2 < ctx->data_size) {
                    target = ctx->data[offset + 1] |
                             (ctx->data[offset + 2] << 8);
                    has_target = true;
                    ref_type = XREF_CODE_CALL;
                }
                break;

            case 0x22:  /* JSL long */
                if (offset + 3 < ctx->data_size) {
                    target = ctx->data[offset + 1] |
                             (ctx->data[offset + 2] << 8) |
                             (ctx->data[offset + 3] << 16);
                    has_target = true;
                    ref_type = XREF_CODE_CALL;
                }
                break;

            /* Unconditional jumps */
            case 0x4C:  /* JMP abs */
                if (offset + 2 < ctx->data_size) {
                    target = ctx->data[offset + 1] |
                             (ctx->data[offset + 2] << 8);
                    has_target = true;
                    ref_type = XREF_CODE_JUMP;
                }
                break;

            case 0x5C:  /* JML long */
                if (offset + 3 < ctx->data_size) {
                    target = ctx->data[offset + 1] |
                             (ctx->data[offset + 2] << 8) |
                             (ctx->data[offset + 3] << 16);
                    has_target = true;
                    ref_type = XREF_CODE_JUMP;
                }
                break;

            case 0x80:  /* BRA */
                if (offset + 1 < ctx->data_size) {
                    int8_t disp = (int8_t)ctx->data[offset + 1];
                    target = addr + 2 + disp;
                    has_target = true;
                    ref_type = XREF_CODE_JUMP;
                }
                break;

            case 0x82:  /* BRL */
                if (offset + 2 < ctx->data_size) {
                    int16_t disp = (int16_t)(ctx->data[offset + 1] |
                                            (ctx->data[offset + 2] << 8));
                    target = addr + 3 + disp;
                    has_target = true;
                    ref_type = XREF_CODE_JUMP;
                }
                break;

            /* Conditional branches */
            case 0x10: case 0x30: case 0x50: case 0x70:  /* BPL/BMI/BVC/BVS */
            case 0x90: case 0xB0: case 0xD0: case 0xF0:  /* BCC/BCS/BNE/BEQ */
                if (offset + 1 < ctx->data_size) {
                    int8_t disp = (int8_t)ctx->data[offset + 1];
                    target = addr + 2 + disp;
                    has_target = true;
                    ref_type = XREF_CODE_JUMP;
                }
                break;
        }

        /* Add code xref if we have a target */
        if (has_target && target != 0) {
            add_xref(ctx, addr, target, ref_type);
        }

        /* Check for data references (absolute addressing) */
        if (mode == ADDR_ABS || mode == ADDR_ABS_X || mode == ADDR_ABS_Y) {
            if (offset + 2 < ctx->data_size) {
                uint16_t data_addr = ctx->data[offset + 1] |
                                     (ctx->data[offset + 2] << 8);

                /* Determine if read or write */
                bool is_write = (mnemonic == MN_STA || mnemonic == MN_STX ||
                                mnemonic == MN_STY || mnemonic == MN_STZ);
                add_xref(ctx, addr, data_addr,
                        is_write ? XREF_DATA_WRITE : XREF_DATA_READ);
            }
        } else if (mode == ADDR_LONG || mode == ADDR_LONG_X) {
            if (offset + 3 < ctx->data_size) {
                uint32_t data_addr = ctx->data[offset + 1] |
                                     (ctx->data[offset + 2] << 8) |
                                     (ctx->data[offset + 3] << 16);

                bool is_write = (mnemonic == MN_STA);
                add_xref(ctx, addr, data_addr,
                        is_write ? XREF_DATA_WRITE : XREF_DATA_READ);
            }
        }

        offset += len;
    }
}

static DEASMIIGS_UNUSED size_t get_xrefs_to(disasm_context_t *ctx, uint32_t target,
                                            uint32_t *results, size_t max_results) {
    size_t count = 0;
    for (size_t i = 0; i < ctx->xref_count && count < max_results; i++) {
        if (ctx->xrefs[i].to_addr == target) {
            results[count++] = ctx->xrefs[i].from_addr;
        }
    }
    return count;
}

/*===========================================================================
 * Inline Data Detection
 *===========================================================================*/

/* Types of inline data that can be embedded in code */
typedef enum {
    INLINE_UNKNOWN,
    INLINE_JUMP_TABLE,    /* Array of 2-byte or 3-byte addresses */
    INLINE_STRING_TABLE,  /* Array of pointers to strings */
    INLINE_CONST_TABLE,   /* Constant data array */
    INLINE_SWITCH_TABLE,  /* Switch/case dispatch table */
    INLINE_POINTER_TABLE  /* Array of 16-bit or 24-bit pointers */
} inline_data_type_t;

typedef struct {
    uint32_t start_addr;
    uint32_t end_addr;
    inline_data_type_t type;
    size_t entry_count;
    uint8_t entry_size;   /* 1, 2, 3, or 4 bytes per entry */
} inline_data_t;

static DEASMIIGS_UNUSED void detect_inline_data(disasm_context_t *ctx) {
    if (!ctx->data || ctx->data_size == 0) return;

    size_t offset = 0;
    while (offset < ctx->data_size) {
        uint32_t addr = ctx->base_address + (uint32_t)offset;
        uint8_t opcode = ctx->data[offset];

        mnemonic_t mnemonic;
        addr_mode_t mode;
        int len = opcode_lookup(opcode, ctx->cpu_state.m_flag,
                               ctx->cpu_state.x_flag, &mnemonic, &mode);

        /* Look for patterns that indicate inline data follows */

        /* Pattern 1: JMP (abs,X) followed by jump table */
        if (opcode == 0x7C && offset + 2 < ctx->data_size) {  /* JMP (abs,X) */
            uint16_t table_addr = ctx->data[offset + 1] |
                                  (ctx->data[offset + 2] << 8);

            /* Check if table is right after this instruction */
            if (table_addr == addr + 3) {
                /* Scan for valid address entries */
                size_t table_offset = offset + 3;
                size_t entry_count = 0;

                while (table_offset + 1 < ctx->data_size) {
                    uint16_t entry = ctx->data[table_offset] |
                                     (ctx->data[table_offset + 1] << 8);

                    /* Check if entry is a valid code address */
                    uint32_t entry_offset = entry - ctx->base_address;
                    if (entry_offset >= ctx->data_size) break;

                    /* Check if target looks like code */
                    uint8_t target_op = ctx->data[entry_offset];
                    if (target_op == 0x00 || target_op == 0xFF) break;

                    entry_count++;
                    table_offset += 2;

                    /* Limit table size */
                    if (entry_count >= 128) break;
                }

                if (entry_count >= 2) {
                    /* Mark region as data */
                    for (size_t i = offset + 3; i < table_offset && i < ctx->data_size; i++) {
                        ctx->is_data[i / 8] |= (1u << (i % 8));
                    }

                    /* Add pattern match */
                    add_pattern(ctx, PATTERN_SWITCH_TABLE, addr,
                               ctx->base_address + (uint32_t)table_offset - 1,
                               "Inline jump table");
                }
            }
        }

        /* Pattern 2: JSR followed by inline data (common idiom) */
        if (opcode == 0x20 && offset + 2 < ctx->data_size) {  /* JSR abs */
            /* Target address - reserved for future "known inline data routines" check */
            (void)(ctx->data[offset + 1] | (ctx->data[offset + 2] << 8));

            /* Check if the subroutine is a known "inline data" routine */
            /* These routines pop return address, read data, and re-push */
            size_t after_jsr = offset + 3;

            /* Look for string after JSR (null-terminated or Pascal) */
            if (after_jsr < ctx->data_size) {
                uint8_t first = ctx->data[after_jsr];

                /* Pascal string? */
                if (first > 0 && first < 64 && after_jsr + first < ctx->data_size) {
                    bool valid_string = true;
                    for (size_t i = 1; i <= first && valid_string; i++) {
                        uint8_t c = ctx->data[after_jsr + i];
                        if (!IS_ANY_PRINTABLE(c)) {  /* Iteration 53 */
                            valid_string = false;
                        }
                    }
                    if (valid_string) {
                        /* Mark as inline string data */
                        for (size_t i = after_jsr; i <= after_jsr + first; i++) {
                            ctx->is_data[i / 8] |= (1u << (i % 8));
                        }
                    }
                }
            }
        }

        /* Pattern 3: BRL past data block */
        if (opcode == 0x82 && offset + 2 < ctx->data_size) {  /* BRL */
            int16_t disp = (int16_t)(ctx->data[offset + 1] |
                                    (ctx->data[offset + 2] << 8));
            uint32_t branch_target = addr + 3 + disp;

            if (disp > 3) {  /* Forward branch past some data */
                /* Mark bytes between BRL and target as data */
                size_t data_start = offset + 3;
                size_t data_end = branch_target - ctx->base_address;

                if (data_end > data_start && data_end <= ctx->data_size) {
                    for (size_t i = data_start; i < data_end; i++) {
                        ctx->is_data[i / 8] |= (1u << (i % 8));
                    }
                }
            }
        }

        if (len <= 0) {
            offset++;
        } else {
            offset += len;
        }
    }
}

/* Register usage analysis and calling convention detection moved to func_analysis.c */

/* Dead code detection moved to dead_code.c */

/* String detection functions moved to strings.c */

const string_info_t* find_string_at(disasm_context_t *ctx, uint32_t addr) {
    for (size_t i = 0; i < ctx->string_count; i++) {
        if (ctx->strings[i].addr == addr) {
            return &ctx->strings[i];
        }
    }
    return NULL;
}

/* CFG building, loop detection, call graph, and dominator analysis moved to cfg.c */

/* Data flow analysis moved to dataflow.c */

/* Pattern recognition moved to patterns.c */

/*===========================================================================
 * Code Flow Analysis
 *===========================================================================*/

/*---------------------------------------------------------------------------
 * Ledger DSM-06.  Bounded recursion for the flow trace.
 *
 * `trace_code_flow` recursed on every branch, jump and call target, bounded
 * only by the number of distinct (address, state) pairs.  4,000 nested
 * branches survived; 12,000 -- 24 KB of `10 00` -- overflowed the stack, and
 * the process died with exit 127, a zero-byte `.s` on disk and no message.
 *
 * The traversal stays recursive (14 call sites depend on it), but the depth is
 * capped and anything deeper is DEFERRED rather than dropped: the top-level
 * call drains the deferred list, each drain starting a fresh budget.  Effective
 * depth is therefore unbounded while stack use is not, and coverage is
 * unchanged -- the point is not to trade a crash for silently missing code.
 *
 * Only a pathological input can exhaust the round budget, and that is reported
 * through `ctx->error_count`, the same channel selfcheck_emitted_symbols uses,
 * so it reaches the exit code instead of producing a truncated listing.
 *-------------------------------------------------------------------------*/
#define TRACE_MAX_DEPTH   1200
#define TRACE_MAX_ROUNDS  100000

typedef struct { uint32_t addr; cpu_state_t state; } trace_defer_t;

static int             trace_depth = 0;
/* Ledger DSM-127: the next top-level seed's state is flow evidence (the
 * traced state of the jump it is a target of), not the default prior, so
 * DSM-107 does not replace it.  Cleared by trace_code_flow. */
static bool            trace_seed_evidence = false;
static trace_defer_t  *trace_deferred = NULL;
static size_t          trace_deferred_n = 0;
static size_t          trace_deferred_cap = 0;
static bool            trace_defer_oom = false;

/* Ledger DSM-135.  True when an instruction of `size` bytes at `off` cannot be
 * code by the object's own records: a record covers its opcode byte, or a
 * record starting in its operand runs past its end.  A relocation field lies
 * inside one instruction's operand. */
static bool disasm_decode_misfits_records(const disasm_context_t *ctx,
                                          uint32_t off, int size) {
    if (!ctx->rec_start_size || size <= 0) return false;
    for (uint32_t j = 0; j <= 3 && j <= off; j++) {
        uint8_t rs = ctx->rec_start_size[off - j];
        if (rs > j) return true;
    }
    for (int b = 1; b < size && off + (uint32_t)b < ctx->data_size; b++) {
        uint8_t rs = ctx->rec_start_size[off + (uint32_t)b];
        if (rs && b + rs > size) return true;
    }
    return false;
}

/* Ledger DSM-138.  Which width of a 16-bit m/x immediate do the records
 * agree with?  Decode straight on from `off` both ways, as far as the first
 * instruction that holds the start of a relocation record (sep/rep applied;
 * a jump, return or branch-always ends the look).  Narrow when the 8-bit
 * reading fits that record and the current one cuts it or meets a `brk` on
 * the way; otherwise no evidence either way. */
enum { DSM138_NONE, DSM138_FIT, DSM138_BAD };
static int dsm138_look(const disasm_context_t *ctx, uint32_t off, bool m,
                       bool x, bool e32) {
    for (int n = 0; n < 12 && off < ctx->data_size; n++) {
        mnemonic_t mn; addr_mode_t md; uint32_t op;
        int sz = lib65816_decode(ctx->data + off, ctx->data_size - off, m, x,
                                 e32, ctx->options.cpu_target, &mn, &md, &op);
        if (sz <= 0) return DSM138_BAD;
        uint8_t oc = ctx->data[off];
        bool holds = false;
        for (int b = 0; b < sz && off + (uint32_t)b < ctx->data_size; b++)
            if (ctx->rec_start_size[off + (uint32_t)b]) { holds = true; break; }
        if (n > 0 && holds)
            return disasm_decode_misfits_records(ctx, off, sz) ? DSM138_BAD
                                                               : DSM138_FIT;
        if (n > 0 && oc == 0x00) return DSM138_BAD;              /* brk */
        if (oc == 0xE2 && sz == 2) { if (op & 0x20) m = true; if (op & 0x10) x = true; }
        if (oc == 0xC2 && sz == 2) { if (op & 0x20) m = false; if (op & 0x10) x = false; }
        if (oc == 0x4C || oc == 0x5C || oc == 0x6C || oc == 0x7C || oc == 0xDC ||
            oc == 0x60 || oc == 0x6B || oc == 0x40 || oc == 0x80 || oc == 0x82)
            return DSM138_NONE;
        off += (uint32_t)sz;
    }
    return DSM138_NONE;
}

static bool dsm138_records_say_narrow(const disasm_context_t *ctx, uint32_t off,
                                      const cpu_state_t *st, bool is_x) {
    if (!ctx->rec_start_size) return false;
    bool m = st->m_flag, x = st->x_flag;
    if (is_x ? x : m) return false;            /* already 8-bit */
    if (dsm138_look(ctx, off, m, x, st->e32_flag) != DSM138_BAD) return false;
    /* The narrow reading takes BOTH registers 8-bit: `ldx #$00 / lda #$02 /
     * jsr process` fits only so.  Each later immediate gets its own vote
     * when the trace reaches it. */
    return dsm138_look(ctx, off, true, true, st->e32_flag) == DSM138_FIT;
}

static int trace_code_flow_inner(disasm_context_t *ctx, uint32_t start_addr,
                                 cpu_state_t initial_state);

static void trace_defer_push(uint32_t addr, cpu_state_t state) {
    if (trace_deferred_n == trace_deferred_cap) {
        size_t cap = trace_deferred_cap ? trace_deferred_cap * 2 : 256;
        trace_defer_t *p = (trace_defer_t *)realloc(trace_deferred,
                                                    cap * sizeof(*p));
        if (!p) { trace_defer_oom = true; return; }
        trace_deferred = p;
        trace_deferred_cap = cap;
    }
    trace_deferred[trace_deferred_n].addr = addr;
    trace_deferred[trace_deferred_n].state = state;
    trace_deferred_n++;
}

/* Defined with DSM-70 below; the tracer needs it for DSM-94. */
static bool dsm70_is_imm_mx_opcode(uint8_t op);

/* Defined with the OMF helpers below; the tracer needs it for DSM-87. */
static bool omf_segment_num_to_unified_offset(const disasm_context_t *ctx,
                                              uint16_t seg_num,
                                              size_t *out_off, size_t *out_len);

/* Ledger DSM-89.  The cross-reference pass's resolver: where does the operand
 * at `operand_addr` (of `size` bytes) really point?  A same-segment or
 * bank-word record's target, an intersegment record's segment and offset, or
 * -- with no record starting there -- a CONSTANT, which is not a place in
 * this image and gets no in-image cross-reference. */
static uint32_t dsm89_xref_resolve(void *user, uint32_t operand_addr, int size,
                                   uint32_t raw_target, bool *is_constant) {
    disasm_context_t *ctx = (disasm_context_t *)user;
    (void)raw_target;
    if (is_constant) *is_constant = false;
    if (!ctx) return raw_target;
    const struct intraseg_site *is = disasm_intraseg_at(ctx, operand_addr, size);
    if (is) return ctx->base_address + is->tflat;
    const struct intraseg_site *bw = disasm_bankword_at(ctx, operand_addr, size);
    if (bw) return ctx->base_address + bw->tflat;
    const struct interseg_site *xs = disasm_interseg_at(ctx, operand_addr, size);
    if (xs) {
        size_t tso = 0, tsl = 0;
        if (omf_segment_num_to_unified_offset(ctx, xs->seg, &tso, &tsl) &&
            xs->toff < tsl)
            return ctx->base_address + (uint32_t)(tso + xs->toff);
    }
    if (is_constant) *is_constant = true;
    return raw_target;
}

static int trace_code_flow(disasm_context_t *ctx, uint32_t start_addr,
                           cpu_state_t initial_state) {
    if (trace_depth >= TRACE_MAX_DEPTH) {
        trace_defer_push(start_addr, initial_state);
        return 0;
    }

    bool top = (trace_depth == 0);
    /* Ledger DSM-107.  A seed that carries only the program's default prior
     * (no flow evidence of its own) enters a segment whose own records chose
     * the other width in that segment's width.  The LOOPX-04 fixture's
     * `helper` (`longa off`, no records) was seeded 16/16 when the object
     * went native, read `lda #$8D42 / brk`, and lost its `stp`. */
    bool seed_evidence = trace_seed_evidence;
    trace_seed_evidence = false;
    if (top && !seed_evidence && ctx && ctx->entry_width_count &&
        start_addr >= ctx->base_address &&
        initial_state.m_flag == ctx->cpu_state.m_flag &&
        initial_state.x_flag == ctx->cpu_state.x_flag &&
        initial_state.e_flag == ctx->cpu_state.e_flag) {
        uint32_t f = start_addr - ctx->base_address;
        if (f < ctx->data_size) {
            uint32_t sb = disasm_flat_seg_base(ctx, f);
            for (size_t i = 0; i < ctx->entry_width_count; i++) {
                if (ctx->entry_width_off[i] != sb) continue;
                if (ctx->entry_width_wide[i])
                    cpu_state_init_native(&initial_state, false, false);
                else
                    cpu_state_init(&initial_state);
                break;
            }
        }
    }
    trace_depth++;
    int r = trace_code_flow_inner(ctx, start_addr, initial_state);
    trace_depth--;

    if (!top) return r;

    size_t rounds = 0;
    while (trace_deferred_n > 0) {
        /* Take the batch: draining it pushes the NEXT generation. */
        trace_defer_t *batch = trace_deferred;
        size_t n = trace_deferred_n;
        trace_deferred = NULL;
        trace_deferred_n = trace_deferred_cap = 0;

        for (size_t i = 0; i < n; i++) {
            if (++rounds > TRACE_MAX_ROUNDS) break;
            trace_depth++;
            trace_code_flow_inner(ctx, batch[i].addr, batch[i].state);
            trace_depth--;
        }
        free(batch);
        if (rounds > TRACE_MAX_ROUNDS) break;
    }

    if (rounds > TRACE_MAX_ROUNDS || trace_defer_oom) {
        fprintf(stderr,
                "deasmiigs: error: flow trace did not settle (%s) -- the "
                "recovered source would be incomplete\n",
                trace_defer_oom ? "out of memory deferring targets"
                                : "deferred-target budget exhausted");
        if (ctx) ctx->error_count++;
        free(trace_deferred);
        trace_deferred = NULL;
        trace_deferred_n = trace_deferred_cap = 0;
        trace_defer_oom = false;
        return -1;
    }
    return r;
}

static int trace_code_flow_inner(disasm_context_t *ctx, uint32_t start_addr,
                                 cpu_state_t initial_state) {
    if (!ctx->visited) {
        ctx->visited = (uint8_t*)alloc_zero((ctx->data_size + 7) / 8);
        ctx->is_code = (uint8_t*)alloc_zero((ctx->data_size + 7) / 8);
        ctx->is_heuristic = (uint8_t*)alloc_zero((ctx->data_size + 7) / 8);
        ctx->state_map = (uint8_t*)alloc_zero(ctx->data_size);
    }

    cpu_state_t state = initial_state;
    uint32_t addr = start_addr;
    uint32_t block_start = start_addr;
    bool is_entry = (addr == ctx->base_address);
    uint32_t prev_off = 0;
    bool prev_wide_imm = false, prev_wide_is_x = false;   /* DSM-135 */

    while (addr >= ctx->base_address &&
           addr < ctx->base_address + ctx->data_size) {
        uint32_t offset = addr - ctx->base_address;

        coverage_apply_state(ctx, offset, &state);
        /* Ledger DSM-138: a 16-bit immediate the records say is 8-bit (a
         * forced --longa/--longi over 8-bit code: MliSrc's `ldx #$1F / lda
         * #$00 / sta $D800,Y` read as `ldx #$A91F / brk #$99`).  Not when a
         * record at opcode+1 already says (DSM-94), nor on proven bytes. */
        if (ctx->rec_start_size && offset + 1 < ctx->data_size &&
            dsm70_is_imm_mx_opcode(ctx->data[offset]) &&
            !ctx->rec_start_size[offset + 1] &&
            !(ctx->is_proven && (ctx->is_proven[offset / 8] & (1 << (offset % 8))))) {
            uint8_t o0 = ctx->data[offset];
            bool ix = (o0 == 0xA2 || o0 == 0xA0 || o0 == 0xE0 || o0 == 0xC0);
            if (dsm138_records_say_narrow(ctx, offset, &state, ix)) {
                if (ix) state.x_flag = true; else state.m_flag = true;
            }
        }
        /* Check if already visited with same CPU state */
        uint8_t state_idx = (uint8_t)((state.m_flag ? 1 : 0) |
                                      (state.x_flag ? 2 : 0) |
                                      (state.e32_flag ? 4 : 0));
        uint8_t state_bit = (uint8_t)(1u << state_idx);
        if (ctx->state_map && (ctx->state_map[offset] & state_bit)) {
            /* Still add edge to this already-visited block */
            if (addr != start_addr) {
                add_cfg_edge(ctx, addr - 1, addr, EDGE_FALL_THROUGH);
            }
            break;
        }
        if (ctx->state_map) {
            ctx->state_map[offset] |= state_bit;
        }

        /* If this byte is already marked as inline param data (by
         * detect_inline_param_functions), do NOT override with is_code.
         * Stop tracing this path — the code resumes after the inline data.
         *
         * Ledger INT-13: unless a real CPU was observed executing it.  A
         * heuristic that says "data" and an emulator that says "executed"
         * are not equal claims, and the old code let the heuristic win
         * silently -- while still counting the seed as successful, so the
         * diagnostic over-reported what had happened. */
        if (ctx->is_data &&
            (ctx->is_data[offset / 8] & (1 << (offset % 8))) &&
            !(ctx->is_proven &&
              (ctx->is_proven[offset / 8] & (1 << (offset % 8))))) {
            break;
        }

        /* Mark as visited (first byte only — remaining bytes marked after decode) */
        ctx->visited[offset / 8] |= (1 << (offset % 8));
        ctx->is_code[offset / 8] |= (1 << (offset % 8));

        /* Decode instruction */
        mnemonic_t mnemonic;
        addr_mode_t mode;
        uint32_t operand;

        /* Ledger DSM-94.  A relocation or expression record starting at
         * opcode+1 says how wide the immediate is: the object's word for
         * it, where the width model has only a guess.  An imported operand's
         * placeholder is zero, so the wrong guess decodes `ldx #^Far` as
         * `ldx #$00 / brk` and the trace stops there; DSM-85 corrects the
         * emitter's decode, but bytes the trace never reached are data. */
        bool dm = state.m_flag, dx = state.x_flag;
        if (ctx->rec_start_size && offset + 1 < ctx->data_size &&
            dsm70_is_imm_mx_opcode(ctx->data[offset])) {
            uint8_t rs = ctx->rec_start_size[offset + 1];
            uint8_t op0 = ctx->data[offset];
            bool is_x = (op0 == 0xA2 || op0 == 0xA0 || op0 == 0xE0 || op0 == 0xC0);
            if (rs == 1 || rs == 2) {
                if (is_x) dx = (rs == 1);
                else      dm = (rs == 1);
            }
        }
        int size = lib65816_decode(ctx->data + offset,
                                   ctx->data_size - offset,
                                   dm, dx, state.e32_flag,
                                   ctx->options.cpu_target,
                                   &mnemonic, &mode, &operand);
        if (size < 0) break;

        /* Ledger DSM-135.  A relocation field lies inside one instruction's
         * operand.  An instruction whose opcode byte a record covers, or
         * whose operand holds the start of a record that runs past the
         * instruction's end, is not code: it is a decode through a table of
         * relocated words (SCSI Command Table's (length, pointer) pairs read
         * as `tsb $00 / asl $F800,X`, the `asl` cutting the pointer at
         * cmd_t_tbl+$2E in half).  Unless a real CPU executed it. */
        if (!(ctx->is_proven && (ctx->is_proven[offset / 8] & (1 << (offset % 8))))) {
            bool misfit = disasm_decode_misfits_records(ctx, offset, size);
            if (misfit && prev_wide_imm && offset == prev_off + 3) {
                /* The records say the immediate before was 8-bit: decode
                 * from its third byte with that register narrowed, and go
                 * on if that fits (MliSrc's `and #$0F` traced 16-bit by
                 * --native).  The record is the width evidence, as DSM-94's
                 * record at opcode+1 is. */
                uint32_t alt = prev_off + 2;
                cpu_state_t ast = state;
                if (prev_wide_is_x) ast.x_flag = true; else ast.m_flag = true;
                mnemonic_t amn; addr_mode_t amode; uint32_t aop;
                int asz = lib65816_decode(ctx->data + alt, ctx->data_size - alt,
                                          ast.m_flag, ast.x_flag, ast.e32_flag,
                                          ctx->options.cpu_target, &amn, &amode, &aop);
                if (asz > 0 && !disasm_decode_misfits_records(ctx, alt, asz)) {
                    if (ctx->state_map) ctx->state_map[offset] &= (uint8_t)~state_bit;
                    state = ast;
                    prev_wide_imm = false;
                    addr = ctx->base_address + alt;
                    continue;
                }
            }
            if (misfit) {
                if (ctx->state_map) ctx->state_map[offset] &= (uint8_t)~state_bit;
                if (!ctx->state_map || ctx->state_map[offset] == 0) {
                    ctx->visited[offset / 8] &= (uint8_t)~(1u << (offset % 8));
                    ctx->is_code[offset / 8] &= (uint8_t)~(1u << (offset % 8));
                }
                break;
            }
        }

        /* Mark ALL bytes of the instruction as code (not just the first).
         * This prevents data detection heuristics from incorrectly treating
         * operand bytes as data. */
        for (int b = 1; b < size && offset + b < ctx->data_size; b++) {
            ctx->is_code[(offset + b) / 8] |= (1 << ((offset + b) % 8));
            ctx->visited[(offset + b) / 8] |= (1 << ((offset + b) % 8));
        }

        /* Get opcode info */
        const opcode_info_t *info = lib65816_get_opcode(ctx->data[offset]);
        uint8_t opcode = ctx->data[offset];

        /* CPU compatibility check: in strict mode, stop tracing at
         * opcodes not valid for the target CPU. This prevents the flow
         * tracer from following garbage through data regions (e.g., sprite
         * tables that happen to decode as valid 65816 instructions). */
        if (ctx->options.cpu_strict &&
            !lib65816_validate_opcode_for_cpu(opcode, ctx->options.cpu_target)) {

            /* Exception: CALL targets (function entries) may use illegal
             * opcodes as instruction-skip tricks on NMOS 6502. For example,
             * byte $E2 (SEP on 65816) acts as a 2-byte NOP on NMOS 6502,
             * allowing two code paths to share a function body:
             *   Path A: JSR $F3E2  (ROM call, then fall through to $09DD)
             *   Path B: JSR $09DB  (enters at $E2, skips $F3, falls to $09DD)
             * At a known function entry, skip the invalid instruction and
             * continue tracing the real code that follows. */
            if (addr == start_addr && size > 0) {
                bool is_call_target = false;
                /* Check cfg_edges (not call_edges — those are built later
                 * by build_call_graph). cfg_edges are populated by
                 * add_cfg_edge() during tracing, so EDGE_CALL entries
                 * exist before the recursive trace into the callee. */
                for (size_t ce = 0; ce < ctx->edge_count; ce++) {
                    if (ctx->edges[ce].type == EDGE_CALL &&
                        ctx->edges[ce].to_addr == addr) {
                        is_call_target = true;
                        break;
                    }
                }
                if (is_call_target) {
                    /* Clear is_code for the illegal bytes — output walker
                     * will emit them as DB (the fallback for untraced bytes
                     * in a traced binary). */
                    for (int b = 0; b < size; b++) {
                        uint32_t boff = offset + b;
                        if (boff < ctx->data_size) {
                            ctx->is_code[boff / 8] &= ~(1 << (boff % 8));
                        }
                    }
                    /* Advance past the illegal instruction, continue tracing */
                    addr += size;
                    continue;
                }
            }

            /* Ledger INT-13.  "This opcode is invalid for the selected CPU"
             * and "this byte is data" are different statements, and they come
             * apart exactly when a real CPU was observed executing the byte.
             * In that case the evidence says code and the CPU *target* is
             * what is wrong -- so say so, loudly, and decline to record the
             * false claim.  We still stop tracing, because this decoder
             * genuinely cannot proceed; leaving the byte unclassified is
             * honest, marking it data is not. */
            if (ctx->is_proven &&
                (ctx->is_proven[offset / 8] & (1 << (offset % 8)))) {
                ctx->coverage_conflicts++;
                if (ctx->coverage_conflicts <= 10) {
                    fprintf(stderr,
                            "Warning: coverage proves $%06X was executed, but "
                            "opcode $%02X is invalid for --cpu %s. Not marking "
                            "it as data; check the --cpu target.\n",
                            addr, opcode,
                            lib65816_cpu_name(ctx->options.cpu_target));
                }
                ctx->is_code[offset / 8] &= ~(1 << (offset % 8));
                break;  /* cannot decode further, but claim nothing */
            }

            /* Un-mark this byte as code — it's data */
            ctx->is_code[offset / 8] &= ~(1 << (offset % 8));
            if (ctx->is_data) {
                ctx->is_data[offset / 8] |= (1 << (offset % 8));
            }
            break;  /* Stop tracing this path */
        }

        /* Sprint 2.5: Cache the decoded instruction */
        {
            disasm_instr_t cached_instr;
            memset(&cached_instr, 0, sizeof(cached_instr));
            cached_instr.address = addr;
            cached_instr.byte_count = size;
            cached_instr.mnemonic = mnemonic;
            cached_instr.addr_mode = mode;
            cached_instr.operand = operand;
            cached_instr.cpu_state = state;  /* Copy CPU state including m/x flags */
            /* Copy raw bytes */
            for (int bi = 0; bi < size && bi < 6; bi++) {
                cached_instr.bytes[bi] = ctx->data[offset + bi];
            }
            instr_cache_add(ctx, &cached_instr);
        }

        /* Phase 4 Integration: Track hardware context for I/O accesses */
        /* Check if this instruction accesses the I/O range ($C0xx) */
        {
            uint32_t effective_addr = 0;
            bool is_io_access = false;
            bool is_write = false;

            /* Determine effective address based on addressing mode */
            if (mode == AM_ABSOLUTE || mode == AM_ABSOLUTE_X || mode == AM_ABSOLUTE_Y) {
                effective_addr = operand & 0xFFFF;
                is_io_access = ((effective_addr & 0xFF00) == 0xC000);
            } else if (mode == AM_ABSOLUTE_LONG || mode == AM_ABSOLUTE_X_LONG) {
                effective_addr = operand;
                is_io_access = ((effective_addr & 0xFFFF00) == 0x00C000);
            }

            if (is_io_access) {
                /* Determine if read or write based on opcode */
                is_write = (mnemonic == I_STA || mnemonic == I_STX ||
                           mnemonic == I_STY || mnemonic == I_STZ);
                /* Update hardware context */
                hwctx_update(&ctx->hw_context, addr, (uint16_t)effective_addr,
                            0, is_write, opcode);
            }
        }

        /* Track mode changes. PHP(08)/CLC(18)/SEC(38) also drive width state (PHP saves M/X for a
         * later PLP; CLC/SEC set carry for XCE) and cpu_state_update already handles them — but they
         * carry F_NONE in the shared opcode table ON PURPOSE: asmiigs's codegen reads bytes[1] as a
         * REP/SEP operand for EVERY F_MODE opcode, so adding F_MODE there would corrupt asmiigs +
         * break byte_identity_floor. Gate them by opcode HERE (deasmiigs-local) so the tracer sees
         * them without touching asmiigs. Fixes the PHP/PLP + CLC/XCE width mistrack (17->18 round-trip). */
        if ((info->flags & F_MODE) ||
            info->opcode == 0x08 || info->opcode == 0x18 ||
            info->opcode == 0x38 || info->opcode == 0xFB) {
            cpu_state_update(&state, info->opcode, deasm_mode_operand(ctx->data, offset, ctx->data_size));
        }

        /* Collect branch/jump targets and build CFG edges */
        if (info->flags & (F_BRANCH | F_JUMP | F_CALL)) {
            uint32_t target = 0;

            if (mode == AM_RELATIVE) {
                int8_t rel = (int8_t)operand;
                target = addr + size + rel;
            } else if (mode == AM_RELATIVE_LONG) {
                int16_t rel = (int16_t)operand;
                target = addr + size + rel;
            } else if (mode == AM_ABSOLUTE) {
                target = (ctx->base_address & 0xFF0000) | operand;
            } else if (mode == AM_ABSOLUTE_LONG) {
                target = operand;
            }

            /* Ledger DSM-87.  DSM-31 in the tracer: an absolute call or jump
             * operand in OMF input is SEGMENT-relative, and this read it as a
             * flat image address, so `jsr $0006` in the second PROC was traced
             * at flat $0006 -- inside the first -- and the real routine stayed
             * a `DB` run.  The object's records say where the target is: a
             * same-segment record's target, an intersegment record's segment
             * and offset, and no record at all means the operand is a
             * CONSTANT (a ROM or tool address), not a place in this image. */
            if (target && ctx->omf && ctx->has_reloc_info && ctx->seg_boundaries &&
                (mode == AM_ABSOLUTE || mode == AM_ABSOLUTE_LONG)) {
                uint32_t oaddr = addr + 1;
                int osz = size - 1;
                const struct intraseg_site *is = disasm_intraseg_at(ctx, oaddr, osz);
                const struct interseg_site *xs =
                    is ? NULL : disasm_interseg_at(ctx, oaddr, osz);
                if (is) {
                    target = ctx->base_address + is->tflat;
                } else if (xs) {
                    size_t tso = 0, tsl = 0;
                    if (omf_segment_num_to_unified_offset(ctx, xs->seg, &tso, &tsl) &&
                        xs->toff < tsl)
                        target = ctx->base_address + (uint32_t)(tso + xs->toff);
                    else
                        target = 0;
                } else {
                    target = 0;
                }
            }

            if (target && !(info->flags & F_INDIRECT)) {
                /* Check if target is within segment bounds */
                bool in_range = (target >= ctx->base_address &&
                                 target < ctx->base_address + ctx->data_size);

                if (!in_range && (info->flags & F_BRANCH)) {
                    /* Check if this code was discovered via heuristic (low credibility)
                     * vs. direct trace from a known entry point (high credibility). */
                    bool is_heuristic_code = ctx->is_heuristic &&
                        (ctx->is_heuristic[offset / 8] & (1 << (offset % 8)));
                    if (is_heuristic_code) {
                        /* Low-credibility path: unmark as code (original behavior) */
                        for (int ub = 0; ub < size; ub++) {
                            uint32_t uoff = offset + ub;
                            ctx->is_code[uoff / 8] &= ~(1 << (uoff % 8));
                        }
                        break;
                    }
                    /* High-credibility (direct trace): keep as code, just stop
                     * tracing this branch target (likely cross-segment reference) */
                    break;
                }

                if (in_range) {
                    add_target(ctx, target);
                }

                /* Add CFG edge */
                if (info->flags & F_BRANCH) {
                    /* Conditional branch: add taken edge */
                    add_cfg_edge(ctx, addr, target, EDGE_BRANCH_TAKEN);
                    /* Also add fall-through edge */
                    add_cfg_edge(ctx, addr, addr + size, EDGE_FALL_THROUGH);
                    /* Recursively trace both paths */
                    trace_code_flow(ctx, target, state);
                } else if (info->flags & F_JUMP) {
                    if (in_range) {
                        add_cfg_edge(ctx, addr, target, EDGE_UNCONDITIONAL);
                        add_basic_block(ctx, block_start, addr + size - 1, is_entry, false);
                        trace_code_flow(ctx, target, state);
                    }
                    /* Out-of-range jump: stop trace */
                    break;
                } else if (info->flags & F_CALL) {
                    if (in_range) {
                        add_cfg_edge(ctx, addr, target, EDGE_CALL);
                        add_cfg_edge(ctx, addr, addr + size, EDGE_FALL_THROUGH);
                        trace_code_flow(ctx, target, state);
                    }
                    /* Calls to out-of-range (e.g. toolbox, ProDOS): continue fall-through */
                }
            }
        }

        /* Stop on unconditional control transfer */
        if ((info->flags & F_JUMP) || (info->flags & F_RETURN) ||
            (info->flags & F_STOP)) {
            /* Add basic block ending here */
            bool is_exit = (info->flags & F_RETURN) != 0;
            add_basic_block(ctx, block_start, addr + size - 1, is_entry, is_exit);
            break;
        }

        /* ProDOS MLI calling convention: JSR $BF00 followed by 3 bytes of
         * inline parameters (command byte + param_list address). Skip them
         * so the tracer doesn't decode call parameters as instructions. */
        if (opcode == 0x20 && (operand & 0xFFFF) == 0xBF00) {
            uint32_t skip_offset = (addr + size) - ctx->base_address;
            if (skip_offset + 3 <= ctx->data_size) {
                /* Mark the 3 parameter bytes as visited (data, not code) */
                for (int pb = 0; pb < 3; pb++) {
                    uint32_t poff = skip_offset + pb;
                    ctx->visited[poff / 8] |= (1 << (poff % 8));
                }
                size += 3;  /* Skip over the inline parameters */
            }
        }

        /* Ledger DSM-118.  The GS/OS inline form: `jsl $E100A8` followed by
         * the call number (DC.W) and the parameter block (DC.L).  Only the
         * ProDOS 8 form above was skipped, so the trace walked into the call
         * number and stopped there; everything after each GS/OS call in
         * GQuit's `setup` was reached only by gap recovery's one-byte
         * fall-through test.  The emitter already prints these six bytes as
         * `DW call / ADRL params` (DSM-33). */
        if (opcode == 0x22 && (operand & 0xFFFFFF) == 0xE100A8) {
            uint32_t skip_offset = (addr + size) - ctx->base_address;
            if (skip_offset + 6 <= ctx->data_size) {
                for (int pb = 0; pb < 6; pb++) {
                    uint32_t poff = skip_offset + pb;
                    ctx->visited[poff / 8] |= (1 << (poff % 8));
                }
                size += 6;
            }
        }

        /* DSM-135: remember a 16-bit m/x immediate for the width retry. */
        prev_off = offset;
        prev_wide_imm = size == 3 && dsm70_is_imm_mx_opcode(opcode);
        prev_wide_is_x = (opcode == 0xA2 || opcode == 0xA0 ||
                          opcode == 0xE0 || opcode == 0xC0);
        addr += size;
    }

    return 0;
}

/* Detect the effective CPU state established by the entry point.
 * If entry starts with CLC/XCE, returns native mode state (applying any
 * immediately following REP). Otherwise returns the default cpu_state. */
static cpu_state_t detect_entry_cpu_state(disasm_context_t *ctx, uint32_t entry) {
    cpu_state_t state = ctx->cpu_state;
    uint32_t ep_off = entry - ctx->base_address;
    /* Ledger DSM-116.  Where DSM-107 chose an OMF object's entry state from
     * the records of every segment, one routine's mode switch says nothing
     * about the rest.  MliSrc's loader opens `clc / xce / rep #$30`, and that
     * seeded the 6502 MLI segment's heuristic entries 16/16.  Where the
     * records tie (BootLog16, 72 each way) or DSM-107 does not run (a forced
     * mode: PFI's `clc / xce` is 8/8 native under `--longa --longi`), the
     * entry still decides. */
    if (ctx->omf && ctx->entry_width_decided) return state;
    if (ep_off + 1 < ctx->data_size &&
        ctx->data[ep_off] == 0x18 && ctx->data[ep_off + 1] == 0xFB) {
        /* CLC/XCE: native mode, default m=1/x=1 (8-bit).  Ledger DSM-116:
         * the state leaves emulation too.  It kept `e_flag` set, so an entry
         * opening `clc / xce / rep #$30` (MliSrc's) seeded every target and
         * heuristic entry 16/16 in emulation -- a state the CPU cannot hold
         * -- and the trace then ignored each `sep`/`rep` it met. */
        state.e_flag = false;
        state.m_flag = true;
        state.x_flag = true;
        /* Check for REP immediately after XCE */
        if (ep_off + 3 < ctx->data_size && ctx->data[ep_off + 2] == 0xC2) {
            uint8_t rep_val = ctx->data[ep_off + 3];
            if (rep_val & 0x20) state.m_flag = false;  /* 16-bit accumulator */
            if (rep_val & 0x10) state.x_flag = false;  /* 16-bit index */
        }
    }
    return state;
}

/*---------------------------------------------------------------------------
 * String Data Region Detection
 *
 * Check if a region looks like high-ASCII string data ($A0-$FE).
 * Apple II text uses high-bit-set ASCII, which can accidentally match
 * valid 65816 opcode prologues and cause false heuristic code discovery.
 * Returns true if >75% of bytes in [offset, offset+len) are in range.
 *---------------------------------------------------------------------------*/
static bool is_string_like_region(disasm_context_t *ctx, uint32_t offset, int len) {
    if (offset + (uint32_t)len > ctx->data_size) return false;
    int high_count = 0;
    for (int i = 0; i < len; i++) {
        uint8_t b = ctx->data[offset + i];
        if (b >= 0xA0 && b <= 0xFE) high_count++;
    }
    return high_count >= (len * 3 / 4);  /* 75% threshold */
}

/* Map an OMF segment number to the unified-buffer offset produced by load_omf(). */
static bool omf_segment_num_to_unified_offset(const disasm_context_t *ctx,
                                              uint16_t seg_num,
                                              size_t *out_offset,
                                              size_t *out_length) {
    if (!ctx || !ctx->omf || !out_offset || !out_length) return false;

    size_t running = 0;
    for (size_t s = 0; s < ctx->omf->segment_count; s++) {
        const omf_segment_t *seg = &ctx->omf->segments[s];
        if (seg->data_len == 0) continue;
        if (seg->seg_num == seg_num) {
            *out_offset = running;
            *out_length = seg->data_len;
            return true;
        }
        running += seg->data_len;
    }
    return false;
}

static bool read_reloc_patch_value(const disasm_context_t *ctx, size_t patch_off,
                                   uint8_t size, uint32_t *out_value) {
    if (!ctx || !ctx->data || !out_value) return false;
    switch (size) {
        case 1:
            if (patch_off >= ctx->data_size) return false;
            *out_value = ctx->data[patch_off];
            return true;
        case 2:
            if (patch_off + 1 >= ctx->data_size) return false;
            *out_value = (uint32_t)ctx->data[patch_off] |
                         ((uint32_t)ctx->data[patch_off + 1] << 8);
            return true;
        case 3:
            if (patch_off + 2 >= ctx->data_size) return false;
            *out_value = (uint32_t)ctx->data[patch_off] |
                         ((uint32_t)ctx->data[patch_off + 1] << 8) |
                         ((uint32_t)ctx->data[patch_off + 2] << 16);
            return true;
        default:
            return false;
    }
}

/* Resolve an intra-segment relocation to a unified-buffer offset candidate. */
static bool resolve_reloc_target_offset(const disasm_context_t *ctx,
                                        const omf_segment_t *seg,
                                        size_t seg_base_off,
                                        const omf_reloc_t *reloc,
                                        size_t *out_target_off) {
    if (!ctx || !seg || !reloc || !out_target_off) return false;

    /* First preference: relocation metadata value (segment-relative in OMF).
     * reloc->value is already the resolved target; the OMF shift only
     * describes how the value is packed into the operand bytes, not where the
     * target lives, so we must NOT shift it here.  (The old code left-shifted
     * on positive shift, yielding a wrong trace target.) */
    uint32_t val = reloc->value;
    /* value==0 is the SUPER-record / patch-only sentinel: there is no useful
     * relOffset, so fall through to decoding the patched operand bytes.  (A
     * genuine target at segment offset 0 is the entry point and is rejected by
     * the tracer anyway, so skipping 0 here loses nothing and lets SUPER
     * relocs — and shift-encoded byte relocs — resolve via the patch path.) */
    if (val != 0) {
        if (val < seg->data_len) {
            *out_target_off = seg_base_off + (size_t)val;
            return true;
        }
        if (val >= ctx->base_address && val < ctx->base_address + ctx->data_size) {
            *out_target_off = (size_t)(val - ctx->base_address);
            return true;
        }
        if (val < ctx->data_size) {
            *out_target_off = (size_t)val;
            return true;
        }
    }

    /* Fallback: decode patched bytes (handles SUPER records with value=0). */
    uint32_t patch_val = 0;
    size_t patch_off = seg_base_off + reloc->offset;
    if (!read_reloc_patch_value(ctx, patch_off, reloc->size, &patch_val)) return false;
    /* The patched operand holds the target with the OMF shift already applied
     * (when writing: shift>=0 => target<<shift, shift<0 => target>>|shift|).
     * The OMF shift byte is SIGNED, so reconstruct the target by applying the
     * inverse shift.  The canonical bank-byte reloc uses shift = -16 (stored
     * 0xF0); treating shift as unsigned would miss that case entirely. */
    {
        int8_t rshift = (int8_t)reloc->shift;
        if (rshift > 0 && rshift < 24) {
            patch_val >>= rshift;
        } else if (rshift < 0 && rshift > -24) {
            patch_val <<= (unsigned)(-rshift);
        }
    }

    /* 1-byte patch-only relocations are too ambiguous without metadata. */
    if (reloc->size == 1) return false;

    if (patch_val < seg->data_len) {
        *out_target_off = seg_base_off + (size_t)patch_val;
        return true;
    }
    if (patch_val >= ctx->base_address && patch_val < ctx->base_address + ctx->data_size) {
        *out_target_off = (size_t)(patch_val - ctx->base_address);
        return true;
    }
    if (patch_val < ctx->data_size) {
        *out_target_off = (size_t)patch_val;
        return true;
    }

    return false;
}


/* PHD;TSC alone is too weak to force 16/16: false-positive 0B 3B in data and
 * honest 8-bit IMM regions (MediaCtl/PrintMgr cmp, QDAux cpx) were widened.
 * Require the classic ORCA frame: PHD; TSC; SEC; SBC #imm — the MISC Munger
 * pattern whose 8-bit desync turned JMP into lsr abs,X. */
static bool phd_tsc_frame_needs_m16(const uint8_t *data, size_t off, size_t n) {
    if (!data || off + 3 >= n) return false;
    return data[off] == 0x0B && data[off + 1] == 0x3B &&
           data[off + 2] == 0x38 && data[off + 3] == 0xE9;
}

static bool heuristic_trace_target(disasm_context_t *ctx, size_t target_off,
                                   cpu_state_t target_state,
                                   size_t *string_filter_rejects) {
    if (!ctx || !ctx->visited || !ctx->is_heuristic) return false;
    if (target_off >= ctx->data_size) return false;
    if (target_off == 0) return false;
    if (ctx->visited[target_off / 8] & (1 << (target_off % 8))) return false;
    if (ctx->data[target_off] == 0x00) return false;
    if (is_string_like_region(ctx, (uint32_t)target_off, 12)) {
        if (string_filter_rejects) (*string_filter_rejects)++;
        return false;
    }

    ctx->is_heuristic[target_off / 8] |= (1 << (target_off % 8));
    {
        uint32_t target_addr = ctx->base_address + (uint32_t)target_off;
        cpu_state_t st = target_state;
        /* PHD;TSC;SEC;SBC # frame: force 16/16 (see discover_heuristic_entries). */
        if (phd_tsc_frame_needs_m16(ctx->data, target_off, ctx->data_size))
            cpu_state_init_native(&st, false, false);
        add_target(ctx, target_addr);
        trace_code_flow(ctx, target_addr, st);
    }
    return true;
}

/*---------------------------------------------------------------------------
 * Heuristic Entry Point Discovery
 *
 * For structured binaries (NDAs, CDEVs, drivers) that start with data headers,
 * the primary trace from address 0 may stop immediately. This function scans
 * untraced regions for function prologues and dispatch table addresses.
 *---------------------------------------------------------------------------*/
/* Ledger DSM-116.  An exported code label (OMF GLOBAL/ENTRY of type 'N')
 * that nothing in the object reaches, where a traced instruction that ends
 * the flow (a return or jump) ends exactly at it, is a routine entry: other
 * objects call it.  It is seeded in the state that instruction was traced
 * in.  SCM's `add_fst` follows `e1_volume_call`'s `rtl` and is entered by
 * `jsl` from outside; reached only through a misdecode before, it became
 * data once the code before it decoded right. */
static void dsm116_seed_exported_after_flow_end(disasm_context_t *ctx) {
    if (!ctx->omf || !ctx->state_map || ctx->options.cpu_target != CPU_65816)
        return;
    for (int pass = 0; pass < 4; pass++) {
        size_t seeded = 0, seg_base_off = 0;
        for (size_t s = 0; s < ctx->omf->segment_count; s++) {
            const omf_segment_t *seg = &ctx->omf->segments[s];
            for (size_t gi = 0; gi < seg->symbol_count; gi++) {
                const omf_symbol_t *gs = &seg->symbols[gi];
                if (!gs->exported || gs->type != 'N') continue;
                if (gs->value == 0 || gs->value >= seg->data_len) continue;
                size_t off = seg_base_off + gs->value;
                if (off >= ctx->data_size) continue;
                if (ctx->visited[off / 8] & (1u << (off % 8))) continue;
                for (size_t back = 1; back <= 4 && back <= gs->value; back++) {
                    size_t p = off - back;
                    uint8_t m = ctx->state_map[p];
                    if (m == 0) continue;
                    if (m & (uint8_t)(m - 1)) break;      /* two states */
                    uint8_t idx = 0;
                    while (!(m & (1u << idx))) idx++;
                    cpu_state_t st = ctx->cpu_state;
                    st.m_flag = (idx & 1) != 0;
                    st.x_flag = (idx & 2) != 0;
                    st.e32_flag = (idx & 4) != 0;
                    if (!st.m_flag || !st.x_flag) st.e_flag = false;
                    mnemonic_t mn;
                    addr_mode_t mode;
                    uint32_t operand = 0;
                    int size = lib65816_decode(ctx->data + p, ctx->data_size - p,
                                               st.m_flag, st.x_flag, st.e32_flag,
                                               ctx->options.cpu_target, &mn,
                                               &mode, &operand);
                    if (size <= 0 || p + (size_t)size != off) break;
                    if (mn != I_RTS && mn != I_RTL && mn != I_RTI &&
                        mn != I_JMP && mn != I_JML && mn != I_BRA &&
                        mn != I_BRL)
                        break;
                    /* MPW exports data labels as type 'N' too (GQuit's
                     * `open_parms1`, `b0_strings`): the label's own bytes
                     * must read as code by DSM-112's test. */
                    if (!dsm112_code_at(seg, st, ctx->state_map, seg_base_off,
                                        gs->value))
                        break;
                    uint32_t addr = ctx->base_address + (uint32_t)off;
                    add_target(ctx, addr);
                    trace_code_flow(ctx, addr, st);
                    seeded++;
                    break;
                }
            }
            seg_base_off += seg->data_len;
        }
        if (!seeded) break;
    }
}

static void discover_heuristic_entries(disasm_context_t *ctx, cpu_state_t target_state) {
    if (!ctx->visited || !ctx->is_code || ctx->data_size < 8) return;

    size_t string_filter_rejects = 0;  /* Count candidates rejected by string pre-filter */

    /* Calculate current code coverage */
    size_t code_bytes = 0;
    for (size_t i = 0; i < ctx->data_size; i++) {
        if (ctx->is_code[i / 8] & (1 << (i % 8))) {
            code_bytes++;
        }
    }

    /* Only skip heuristics if coverage is very high (>75%) — most bytes traced.
     * Below that, there may be unvisited code regions worth discovering. */
    if (code_bytes * 4 >= ctx->data_size * 3) return;

    size_t initial_targets = ctx->target_count;

    /* Heuristic 2: Scan for function prologues in untraced regions */
    for (size_t i = 0; i + 2 < ctx->data_size; i++) {
        /* Skip already-visited bytes */
        if (ctx->visited[i / 8] & (1 << (i % 8))) continue;

        uint8_t b0 = ctx->data[i];
        uint8_t b1 = ctx->data[i + 1];
        uint8_t b2 = (i + 2 < ctx->data_size) ? ctx->data[i + 2] : 0;

        bool is_prologue = false;
        cpu_state_t prologue_state = target_state;  /* Inherit calling context */

        /* PHB; PHK; PLB (0x8B, 0x4B, 0xAB) - subroutine/interrupt entry */
        if (b0 == 0x8B && b1 == 0x4B && b2 == 0xAB) {
            is_prologue = true;
        }

        /* PHD; TSC (0x0B, 0x3B) - stack frame setup.
         * Force 16/16 only for PHD;TSC;SEC;SBC # (MISC Munger). Bare PHD;TSC
         * over-seeded honest 8-bit IMM elsewhere. */
        if (b0 == 0x0B && b1 == 0x3B) {
            is_prologue = true;
            if (phd_tsc_frame_needs_m16(ctx->data, i, ctx->data_size))
                cpu_state_init_native(&prologue_state, false, false); /* 16/16 */
        }

        /* CLC; XCE (0x18, 0xFB) - switch to native mode entry */
        if (b0 == 0x18 && b1 == 0xFB) {
            is_prologue = true;
            /* After XCE, CPU is native mode with m=1, x=1 */
            prologue_state.m_flag = true;
            prologue_state.x_flag = true;
        }

        /* PHP; REP (0x08, 0xC2) or PHP; SEP (0x08, 0xE2) - function with flag save */
        if (b0 == 0x08 && (b1 == 0xC2 || b1 == 0xE2)) {
            is_prologue = true;
        }

        if (is_prologue) {
            /* Validate: scan forward for branches with out-of-bounds targets.
             * If any relative branch targets an address outside the segment,
             * this is likely dead code or a false positive pattern in data. */
            bool valid_prologue = true;
            size_t scan_limit = (i + 64 < ctx->data_size) ? i + 64 : ctx->data_size;
            for (size_t si = i; si < scan_limit; si++) {
                uint8_t sb = ctx->data[si];
                /* Check relative branch opcodes */
                if ((sb == 0x10 || sb == 0x30 || sb == 0x50 || sb == 0x70 ||
                     sb == 0x90 || sb == 0xB0 || sb == 0xD0 || sb == 0xF0 ||
                     sb == 0x80) && si + 1 < ctx->data_size) {
                    int8_t boff = (int8_t)ctx->data[si + 1];
                    int32_t btarget = (int32_t)(si + 2) + boff;
                    if (btarget < 0 || btarget >= (int32_t)ctx->data_size) {
                        valid_prologue = false;
                        break;
                    }
                    si++;  /* Skip operand byte */
                }
                /* Stop at RTS/RTL/BRK */
                if (sb == 0x60 || sb == 0x6B || sb == 0x00) break;
            }

            if (valid_prologue) {
                /* Skip heuristic entries in string-like data regions */
                if (is_string_like_region(ctx, (uint32_t)i, 12)) {
                    string_filter_rejects++;
                    continue;
                }
                uint32_t target_addr = ctx->base_address + (uint32_t)i;
                /* Double-check not already visited (trace may have reached it) */
                if (!(ctx->visited[i / 8] & (1 << (i % 8)))) {
                    ctx->is_heuristic[i / 8] |= (1 << (i % 8));  /* Mark as heuristic origin */
                    add_target(ctx, target_addr);
                    trace_code_flow(ctx, target_addr, prologue_state);
                }
            }
        }
    }

    /* Heuristic 1: Parse header words as potential code addresses.
     * Many GS/OS binaries (NDAs, CDEVs, drivers) begin with a dispatch
     * table of word-sized relative offsets pointing to routines. */
    size_t header_limit = 20;  /* Check first 20 bytes (10 words) */
    if (header_limit > ctx->data_size) header_limit = ctx->data_size;

    for (size_t i = 0; i + 1 < header_limit; i += 2) {
        uint16_t word = ctx->data[i] | ((uint16_t)ctx->data[i + 1] << 8);
        /* Must point within the segment, past the header, and to non-zero data */
        if (word >= header_limit && word < ctx->data_size &&
            ctx->data[word] != 0x00) {
            uint32_t off = word;
            /* Skip if already visited */
            if (ctx->visited[off / 8] & (1 << (off % 8))) continue;
            /* Skip heuristic entries in string-like data regions */
            if (is_string_like_region(ctx, off, 12)) {
                string_filter_rejects++;
                continue;
            }
            ctx->is_heuristic[off / 8] |= (1 << (off % 8));  /* Mark as heuristic origin */
            uint32_t target_addr = ctx->base_address + off;
            add_target(ctx, target_addr);
            trace_code_flow(ctx, target_addr, target_state);
        }
    }

    /* Heuristic 3: Scan untraced regions for JSL $E10000 (toolbox calls).
     * If we find 22 00 00 E1 in untraced code, the surrounding bytes
     * are likely code. Back up to find the start of the basic block. */
    for (size_t i = 0; i + 3 < ctx->data_size; i++) {
        if (ctx->visited[i / 8] & (1 << (i % 8))) continue;
        if (ctx->data[i] == 0x22 &&      /* JSL */
            ctx->data[i + 1] == 0x00 &&
            ctx->data[i + 2] == 0x00 &&
            ctx->data[i + 3] == 0xE1) {
            /* Found a toolbox call. Back up to find the LDX #imm that precedes it.
             * Pattern: LDX #$XXYY (A2 YY XX) or LDX #$XX (A2 XX) followed by JSL */
            size_t start = i;
            if (i >= 3 && ctx->data[i - 3] == 0xA2) {
                /* LDX #imm16 (3 bytes) - native mode */
                start = i - 3;
            } else if (i >= 2 && ctx->data[i - 2] == 0xA2) {
                /* LDX #imm8 (2 bytes) - emulation mode */
                start = i - 2;
            }
            if (start < i) {
                /* Back up further to find the actual function start */
                /* Look for a preceding RTL/RTS/BRK boundary */
                size_t scan_back = (start > 32) ? start - 32 : 0;
                size_t block_entry = start;
                for (size_t j = start; j > scan_back; j--) {
                    uint8_t prev = ctx->data[j - 1];
                    if (prev == 0x6B || prev == 0x60 || prev == 0x00) {
                        /* RTL(6B), RTS(60), or BRK(00) - likely end of previous block */
                        block_entry = j;
                        break;
                    }
                }
                if (!(ctx->visited[block_entry / 8] & (1 << (block_entry % 8)))) {
                    /* Skip heuristic entries in string-like data regions */
                    if (is_string_like_region(ctx, (uint32_t)block_entry, 12)) {
                        string_filter_rejects++;
                        continue;
                    }
                    ctx->is_heuristic[block_entry / 8] |= (1 << (block_entry % 8));  /* Mark as heuristic origin */
                    uint32_t target_addr = ctx->base_address + (uint32_t)block_entry;
                    add_target(ctx, target_addr);
                    trace_code_flow(ctx, target_addr, target_state);
                }
            }
        }
    }

    /* Recalculate coverage after prologues and toolbox heuristics */
    code_bytes = 0;
    for (size_t i = 0; i < ctx->data_size; i++) {
        if (ctx->is_code[i / 8] & (1 << (i % 8))) {
            code_bytes++;
        }
    }

    /* Heuristic 4: RTS/RTL boundaries in untraced regions.
     * For binaries with packed subroutines (no prologues), look for
     * RTS(0x60) or RTL(0x6B) followed by non-zero byte as function start. */
    if (code_bytes * 4 < ctx->data_size) {
        for (size_t i = 0; i + 1 < ctx->data_size; i++) {
            if (ctx->visited[i / 8] & (1 << (i % 8))) continue;

            uint8_t b = ctx->data[i];
            if (b == 0x60 || b == 0x6B) {  /* RTS or RTL */
                /* Check if this byte is in the middle of a printable ASCII
                 * string. Characters '`' (0x60) and 'k' (0x6B) are common in
                 * text and would be false positives for RTS/RTL detection. */
                int ascii_count = 0;
                int check_range = 4;
                for (int d = -check_range; d <= check_range; d++) {
                    if (d == 0) continue;  /* skip the RTS/RTL byte itself */
                    int pos = (int)i + d;
                    if (pos < 0 || pos >= (int)ctx->data_size) continue;
                    uint8_t c = ctx->data[pos];
                    if ((c >= 0x20 && c <= 0x7E) || c == 0x0D || c == 0x0A || c == 0x09) {
                        ascii_count++;
                    }
                }
                /* If 6+ of the 8 surrounding bytes are printable, skip */
                if (ascii_count >= 6) continue;

                size_t next = i + 1;
                if (next < ctx->data_size &&
                    ctx->data[next] != 0x00 &&
                    !(ctx->visited[next / 8] & (1 << (next % 8)))) {
                    /* Verify the byte after RTS/RTL looks like a valid opcode.
                     * Avoid starting on data (high-ASCII, 0xFF, etc.) */
                    uint8_t candidate = ctx->data[next];
                    /* Skip if it looks like a string continuation */
                    if (candidate >= 0x20 && candidate < 0x7F) {
                        /* Could be code or ASCII - check if next 2-3 bytes
                         * form a valid instruction sequence */
                        bool looks_like_code = false;
                        if (next + 2 < ctx->data_size) {
                            /* Try decoding as instruction */
                            mnemonic_t mn;
                            addr_mode_t am;
                            uint32_t op;
                            int sz = lib65816_decode(ctx->data + next,
                                                    ctx->data_size - next,
                                                    target_state.m_flag,
                                                    target_state.x_flag,
                                                    target_state.e32_flag,
                                                    ctx->options.cpu_target,
                                                    &mn, &am, &op);
                            if (sz > 0 && mn != I_BRK && mn != I_COP) {
                                looks_like_code = true;
                            }
                        }
                        if (!looks_like_code) continue;
                    }
                    /* Skip heuristic entries in string-like data regions */
                    if (is_string_like_region(ctx, (uint32_t)next, 12)) {
                        string_filter_rejects++;
                        continue;
                    }
                    ctx->is_heuristic[next / 8] |= (1 << (next % 8));  /* Mark as heuristic origin */
                    uint32_t target_addr = ctx->base_address + (uint32_t)next;
                    add_target(ctx, target_addr);
                    trace_code_flow(ctx, target_addr, target_state);
                }
            }
        }
    }

    /* Heuristic 5: Apply OMF RELOC/INTERSEG records to discover additional
     * entry targets. Uses segment-local offsets in the unified OMF buffer and
     * supports 1/2/3-byte relocation metadata (with guarded 1-byte fallback). */
    if (ctx->omf && code_bytes * 4 < ctx->data_size) {
        size_t seg_base_off = 0;
        size_t reloc_candidates = 0, reloc_traced = 0;
        size_t interseg_candidates = 0, interseg_traced = 0;

        for (size_t s = 0; s < ctx->omf->segment_count; s++) {
            omf_segment_t *seg = &ctx->omf->segments[s];
            if (seg->data_len == 0) continue;

            for (size_t r = 0; r < seg->reloc_count; r++) {
                size_t target_off = 0;
                if (!resolve_reloc_target_offset(ctx, seg, seg_base_off,
                                                 &seg->relocs[r], &target_off)) {
                    continue;
                }
                reloc_candidates++;
                if (heuristic_trace_target(ctx, target_off, target_state, &string_filter_rejects)) {
                    reloc_traced++;
                }
            }

            for (size_t r = 0; r < seg->interseg_count; r++) {
                size_t target_seg_off = 0, target_seg_len = 0;
                omf_interseg_t *is = &seg->intersegs[r];
                if (!omf_segment_num_to_unified_offset(ctx, is->seg_num,
                                                       &target_seg_off, &target_seg_len)) {
                    continue;
                }
                if (is->seg_offset >= target_seg_len) continue;

                size_t target_off = target_seg_off + (size_t)is->seg_offset;
                interseg_candidates++;
                if (heuristic_trace_target(ctx, target_off, target_state, &string_filter_rejects)) {
                    interseg_traced++;
                }
            }

            seg_base_off += seg->data_len;
        }

        if ((reloc_candidates > 0 || interseg_candidates > 0) &&
            ctx->options.verbosity_level >= 2) {
            fprintf(stderr,
                    "Heuristic reloc/interseg: reloc %zu/%zu, interseg %zu/%zu\n",
                    reloc_traced, reloc_candidates, interseg_traced, interseg_candidates);
        }
    }

    if (ctx->target_count > initial_targets && ctx->options.verbosity_level >= 1) {
        fprintf(stderr, "Heuristic discovery: found %zu additional entry points\n",
                ctx->target_count - initial_targets);
    }
    if (string_filter_rejects > 0 && ctx->options.verbosity_level >= 2) {
        fprintf(stderr, "Heuristic pre-filter: rejected %zu candidates in string data\n",
                string_filter_rejects);
    }
}

/*---------------------------------------------------------------------------
 * detect_inline_param_functions - Detect 6502 inline parameter idiom
 *
 * In Apple II 6502 code a common pattern has subroutines read inline data
 * bytes that follow the JSR instruction.  The core reader uses TSX then
 * LDA $0103,X to read the return address off the OUTER caller's stack
 * (two frames deep: the trampoline's caller).  It reads N inline bytes
 * via indirect addressing, then bumps the outer return address by N via
 * INC $0103,X so that the eventual RTS skips the inline data.
 *
 * Architecture:
 *   - Core reader: contains TSX + LDA $0103,X.  Reads inline data from
 *     two stack frames up.  Never called directly from outer code.
 *   - Trampolines: functions whose first instruction is JSR core_reader.
 *     Outer code calls trampolines; inline data follows the outer JSR.
 *
 * Detection phases:
 *   1. Scan for the TSX + LDA $0103,X pattern to find the core reader.
 *   2. Count INC $0103,X instructions to determine inline byte count.
 *   3. Find all trampolines: functions whose first instruction is
 *      JSR core_reader (any function body, not just JSR+JMP pairs).
 *   4. For every outer-code JSR to a trampoline, clear is_code bits for
 *      the inline bytes and re-trace from the resume address.
 *
 * This pass runs BEFORE validate_code_regions() and BEFORE the instruction
 * cache is built so that the cleared bytes are never cached as code.
 *---------------------------------------------------------------------------*/

/* Maximum inline-param functions we can track */
#define MAX_INLINE_PARAM_FUNCS 64

typedef struct {
    uint32_t addr;         /* Function entry address */
    int      skip_bytes;   /* Number of inline bytes consumed */
    bool     is_trampoline; /* True if this is a trampoline, not the reader */
} inline_param_func_t;

static void detect_inline_param_functions(disasm_context_t *ctx) {
    inline_param_func_t funcs[MAX_INLINE_PARAM_FUNCS];
    int func_count = 0;
    uint32_t core_reader_addr = 0;
    int core_skip_bytes = 0;
    size_t total_sites_marked = 0;
    size_t total_bytes_cleared = 0;
    size_t retrace_count = 0;

    if (!ctx->is_code || !ctx->data || ctx->data_size == 0) return;

    /* Only apply to 6502/65C02 targets where this idiom is prevalent */
    if (ctx->options.cpu_target != CPU_6502 &&
        ctx->options.cpu_target != CPU_65C02) return;

    /*=== Phase 1: Find the core reader ===
     *
     * The canonical inline-param reader contains:
     *   BA         TSX           ; get stack pointer
     *   BD 03 01   LDA $0103,X   ; read outer return addr low byte
     *
     * We look for this pattern within the first 6 bytes of any address
     * that is targeted by a JSR (i.e., a function entry). */
    {
        size_t off;
        for (off = 0; off + 5 < ctx->data_size; off++) {
            /* Must be marked as code */
            if (!(ctx->is_code[off / 8] & (1 << (off % 8)))) continue;

            /* Quick check: TSX at offset +0, +1, or +2 */
            int tsx_delta = -1;
            if (ctx->data[off] == 0xBA) {
                tsx_delta = 0;
            } else if (off + 1 < ctx->data_size && ctx->data[off + 1] == 0xBA) {
                tsx_delta = 1;
            } else if (off + 2 < ctx->data_size && ctx->data[off + 2] == 0xBA) {
                tsx_delta = 2;
            }
            if (tsx_delta < 0) continue;

            /* Check that LDA $0103,X (BD 03 01) follows within 6 bytes */
            size_t lda_search_start = off + (size_t)tsx_delta + 1;
            size_t lda_search_end = off + 6;
            if (lda_search_end + 3 > ctx->data_size) continue;
            bool found_lda = false;
            size_t lda_off = 0;
            uint8_t inline_sp_offset = 0;
            {
                size_t s;
                /* Phase 15 — D2: capture the SP-relative low byte (was
                 * hardcoded to $03).  Trampolined call sites that
                 * PHA/PHP/PHX before JSR shift the inline parameter
                 * farther from SP — the offset becomes $04, $05, etc.
                 * Accept any value in $03..$07 (base + up to 4 extra
                 * pushes) and require the subsequent INC to use the
                 * SAME offset.  Hardcoded $03 missed trampolines and
                 * mis-classified their inline params as code, producing
                 * non-round-trip disasm. */
                for (s = lda_search_start; s < lda_search_end && s + 2 < ctx->data_size; s++) {
                    if (ctx->data[s] == 0xBD &&
                        ctx->data[s + 1] >= 0x03 && ctx->data[s + 1] <= 0x07 &&
                        ctx->data[s + 2] == 0x01) {
                        found_lda = true;
                        lda_off = s;
                        inline_sp_offset = ctx->data[s + 1];
                        break;
                    }
                }
            }
            if (!found_lda) continue;

            /* Verify this address is targeted by at least one JSR */
            uint32_t func_addr = ctx->base_address + (uint32_t)off;
            bool is_entry = false;
            {
                size_t ti;
                for (ti = 0; ti < ctx->target_count; ti++) {
                    if (ctx->targets[ti] == func_addr) { is_entry = true; break; }
                }
            }
            if (!is_entry) {
                size_t si;
                for (si = 0; si + 2 < ctx->data_size; si++) {
                    if (ctx->data[si] == 0x20 &&
                        (ctx->is_code[si / 8] & (1 << (si % 8)))) {
                        uint32_t t = (uint32_t)ctx->data[si + 1] |
                                     ((uint32_t)ctx->data[si + 2] << 8);
                        if (t == func_addr) { is_entry = true; break; }
                    }
                }
            }
            if (!is_entry) continue;

            /*=== Phase 2: Count INC $0103,X to determine skip ===
             *
             * The total INC $0103,X executions at runtime equals the number
             * of inline bytes consumed.  On 6502, JSR pushes addr-1 and RTS
             * adds +1, so those cancel out: skip = total_INC_count.
             *
             * We count INCs in the body AND follow JSR targets (one level
             * deep) to find INCs in helper subroutines.  If a helper's code
             * is contiguous with the main body, the same INC may be counted
             * both ways — this is correct because it executes twice at
             * runtime (once via JSR, once falling through). */
            {
                int inc_count = 0;
                size_t scan_end = off + 128;
                size_t s;
                if (scan_end + 3 > ctx->data_size) scan_end = ctx->data_size < 3 ? 0 : ctx->data_size - 3;

                for (s = lda_off; s < scan_end; s++) {
                    /* Direct INC $01<sp_offset>,X — Phase 15 D2: match
                     * the same SP offset captured from the LDA above. */
                    if (ctx->data[s] == 0xFE &&
                        ctx->data[s + 1] == inline_sp_offset &&
                        ctx->data[s + 2] == 0x01) {
                        inc_count++;
                        s += 2;
                        continue;
                    }
                    /* JSR to helper: follow one level */
                    if (ctx->data[s] == 0x20 && s + 2 < ctx->data_size) {
                        uint32_t helper = (uint32_t)ctx->data[s + 1] |
                                          ((uint32_t)ctx->data[s + 2] << 8);
                        if (helper >= ctx->base_address &&
                            helper < ctx->base_address + ctx->data_size) {
                            size_t hoff = helper - ctx->base_address;
                            size_t hend = hoff + 32;
                            size_t h;
                            if (hend + 2 > ctx->data_size) hend = ctx->data_size < 2 ? 0 : ctx->data_size - 2;
                            for (h = hoff; h < hend; h++) {
                                if (ctx->data[h] == 0xFE &&
                                    ctx->data[h + 1] == inline_sp_offset &&
                                    h + 2 < ctx->data_size && ctx->data[h + 2] == 0x01) {
                                    inc_count++;
                                }
                                if (ctx->data[h] == 0x60) break; /* RTS */
                            }
                        }
                        s += 2;
                        continue;
                    }
                    /* Stop at RTS/JMP */
                    if (ctx->data[s] == 0x60 || ctx->data[s] == 0x4C) break;
                }

                if (inc_count > 0) {
                    core_reader_addr = func_addr;
                    core_skip_bytes = inc_count; /* NOT +1: JSR's -1 and RTS's +1 cancel */
                    funcs[func_count].addr = func_addr;
                    funcs[func_count].skip_bytes = core_skip_bytes;
                    funcs[func_count].is_trampoline = false;
                    func_count++;
                    if (ctx->options.verbosity_level >= 2) {
                        fprintf(stderr, "  Inline param core reader: $%04X (skips %d bytes)\n",
                                func_addr, core_skip_bytes);
                    }
                    break; /* Only expect one core reader per binary */
                }
            }
        }
    }

    if (core_reader_addr == 0) return;

    /*=== Phase 3: Find all trampolines ===
     *
     * A trampoline is any function whose first instruction is
     * JSR core_reader.  The trampoline passes through to the core reader
     * which reads inline data from the OUTER caller (two stack frames up).
     * Trampolines may have arbitrary code after the JSR (not just JMP). */
    {
        size_t off;
        for (off = 0; off + 2 < ctx->data_size; off++) {
            /* Don't require is_code — trampolines may not have been traced
             * yet due to the chicken-and-egg problem: the flow tracer
             * misinterprets inline data after earlier trampoline calls as
             * code, potentially skipping over JSR instructions to later
             * trampolines.  The entry-point check below filters false
             * positives from random 0x20 bytes in data regions. */
            if (ctx->data[off] != 0x20) continue; /* JSR */

            uint32_t jsr_target = (uint32_t)ctx->data[off + 1] |
                                  ((uint32_t)ctx->data[off + 2] << 8);
            if (jsr_target != core_reader_addr) continue;

            uint32_t trampoline_addr = ctx->base_address + (uint32_t)off;

            /* Skip the core reader calling itself */
            if (trampoline_addr == core_reader_addr) continue;

            /* Verify this is a function entry (targeted by a JSR or in targets) */
            bool is_entry = false;
            {
                size_t ti;
                for (ti = 0; ti < ctx->target_count; ti++) {
                    if (ctx->targets[ti] == trampoline_addr) { is_entry = true; break; }
                }
            }
            if (!is_entry) {
                /* Scan ALL JSR instructions (not just is_code ones) since
                 * callers may be in code obscured by inline param garbling.
                 * Require at least 2 callers to avoid false positives from
                 * random 0x20 bytes in data regions. */
                int caller_count = 0;
                size_t si;
                for (si = 0; si + 2 < ctx->data_size; si++) {
                    if (ctx->data[si] == 0x20) {
                        uint32_t t = (uint32_t)ctx->data[si + 1] |
                                     ((uint32_t)ctx->data[si + 2] << 8);
                        if (t == trampoline_addr) {
                            caller_count++;
                            if (caller_count >= 2) { is_entry = true; break; }
                        }
                    }
                }
            }
            if (!is_entry) continue;

            /* Check not already registered */
            {
                bool already = false;
                int fi;
                for (fi = 0; fi < func_count; fi++) {
                    if (funcs[fi].addr == trampoline_addr) { already = true; break; }
                }
                if (already) continue;
            }

            if (func_count < MAX_INLINE_PARAM_FUNCS) {
                funcs[func_count].addr = trampoline_addr;
                funcs[func_count].skip_bytes = core_skip_bytes;
                funcs[func_count].is_trampoline = true;
                func_count++;
                if (ctx->options.verbosity_level >= 2) {
                    fprintf(stderr, "  Inline param trampoline: $%04X (skips %d bytes)\n",
                            trampoline_addr, core_skip_bytes);
                }
            }
        }
    }

    /*=== Phase 4: Mark inline data bytes at every call site (iterative) ===
     *
     * For every JSR to a TRAMPOLINE (not the core reader), the N bytes
     * after the JSR are inline data.  We skip JSRs to the core reader
     * itself because those occur inside trampolines — the inline data
     * follows the OUTER JSR to the trampoline, not the inner JSR.
     *
     * Re-tracing from resume addresses may discover NEW code that contains
     * additional JSR-to-trampoline calls.  We iterate until convergence
     * (no new call sites found in a full scan). */
    {
        /* Ensure is_data bitmap exists */
        if (!ctx->is_data) {
            ctx->is_data = (uint8_t*)alloc_zero((ctx->data_size + 7) / 8);
        }

        cpu_state_t retrace_state;
        cpu_state_init(&retrace_state);

        int iteration = 0;
        size_t new_sites_this_pass;
        do {
            new_sites_this_pass = 0;
            iteration++;

            size_t off;
            for (off = 0; off + 2 < ctx->data_size; off++) {
                if (ctx->data[off] != 0x20) continue; /* JSR abs */

                uint32_t jsr_target = (uint32_t)ctx->data[off + 1] |
                                      ((uint32_t)ctx->data[off + 2] << 8);

                /* Skip JSRs to the core reader (these are inside trampolines) */
                if (jsr_target == core_reader_addr) continue;

                /* Look up in our trampoline list */
                int skip_bytes = 0;
                {
                    int fi;
                    for (fi = 0; fi < func_count; fi++) {
                        if (funcs[fi].addr == jsr_target && funcs[fi].is_trampoline) {
                            skip_bytes = funcs[fi].skip_bytes;
                            break;
                        }
                    }
                }
                if (skip_bytes == 0) continue;

                /* Accept JSRs to known trampolines even without is_code set.
                 * The initial trace may have garbled through inline params,
                 * leaving the JSR byte at wrong instruction boundaries (not
                 * marked as code).  Since we verified the target IS a known
                 * trampoline, the $20 byte is very likely a real JSR. */

                uint32_t jsr_addr = ctx->base_address + (uint32_t)off;
                uint32_t inline_start_off = (uint32_t)off + 3; /* past the 3-byte JSR */
                uint32_t resume_off = inline_start_off + (uint32_t)skip_bytes;

                if (resume_off > ctx->data_size) continue;

                /* Check if this call site was already processed (inline bytes
                 * already marked as data).  When already marked, we can skip
                 * data marking and re-tracing, but we MUST still check if a
                 * call_site_t was registered — is_data can be set by the flow
                 * tracer's invalid-opcode handler or data heuristics, not just
                 * by a previous Phase 4 pass. */
                bool already_marked_data = false;
                {
                    bool already_marked = true;
                    uint32_t j;
                    for (j = inline_start_off; j < resume_off && j < ctx->data_size; j++) {
                        if (!(ctx->is_data[j / 8] & (1 << (j % 8)))) {
                            already_marked = false;
                            break;
                        }
                    }
                    if (already_marked) {
                        /* Check if a call_site_t already exists for this addr */
                        bool has_call_site = false;
                        for (size_t si = 0; si < ctx->call_site_count; si++) {
                            if (ctx->call_sites[si].call_addr == jsr_addr) {
                                has_call_site = true;
                                break;
                            }
                        }
                        if (has_call_site) continue;  /* Fully processed */
                        already_marked_data = true;
                        /* Fall through to register call_site_t */
                    }
                }

                /* When data was already marked (by flow tracer or heuristics),
                 * skip the data marking and re-tracing — just register the
                 * call_site_t and xrefs below. */
                if (!already_marked_data) {
                    /* Ensure the JSR bytes themselves are marked as code.
                     * When we accept a JSR without is_code (trampoline match),
                     * the output walker needs is_code set to render it. */
                    {
                        uint32_t jb;
                        for (jb = 0; jb < 3 && off + jb < ctx->data_size; jb++) {
                            ctx->is_code[(off + jb) / 8] |= (1 << ((off + jb) % 8));
                            ctx->visited[(off + jb) / 8] |= (1 << ((off + jb) % 8));
                        }
                    }

                    /* Clear is_code and set is_data for the inline parameter bytes */
                    {
                        uint32_t j;
                        for (j = inline_start_off; j < resume_off && j < ctx->data_size; j++) {
                            ctx->is_code[j / 8] &= ~(1 << (j % 8));
                            ctx->visited[j / 8] &= ~(1 << (j % 8));
                            ctx->is_data[j / 8] |= (1 << (j % 8));
                        }
                        total_bytes_cleared += (resume_off - inline_start_off);
                    }
                } else {
                    /* Still ensure JSR bytes are marked as code */
                    uint32_t jb;
                    for (jb = 0; jb < 3 && off + jb < ctx->data_size; jb++) {
                        ctx->is_code[(off + jb) / 8] |= (1 << ((off + jb) % 8));
                        ctx->visited[(off + jb) / 8] |= (1 << ((off + jb) % 8));
                    }
                }

                /* Register a call_site_t so output.c can render the inline data */
                {
                    if (!ctx->call_sites) {
                        ctx->call_site_capacity = 128;
                        ctx->call_sites = (call_site_t*)alloc_zero(
                            ctx->call_site_capacity * sizeof(call_site_t));
                    }
                    if (ctx->call_sites &&
                        ctx->call_site_count >= ctx->call_site_capacity) {
                        size_t new_cap = ctx->call_site_capacity * 2;
                        call_site_t *new_arr = (call_site_t*)realloc_safe(
                            ctx->call_sites, new_cap * sizeof(call_site_t));
                        if (new_arr) {
                            ctx->call_sites = new_arr;
                            ctx->call_site_capacity = new_cap;
                        }
                    }
                    if (ctx->call_sites &&
                        ctx->call_site_count < ctx->call_site_capacity) {
                        call_site_t *site = &ctx->call_sites[ctx->call_site_count++];
                        memset(site, 0, sizeof(call_site_t));
                        site->call_addr = jsr_addr;
                        site->target_addr = jsr_target;
                        site->is_jsl = false;
                        site->uses_inline_params = true;
                        site->inline_param_size = (size_t)skip_bytes;
                        total_sites_marked++;
                        new_sites_this_pass++;
                    }
                }

                /* Create DATA_READ xref and label target for 2-byte inline
                 * param values that point within the binary.  These are addresses
                 * (e.g., FP value locations) that should get data labels so the
                 * DW output resolves to symbolic names instead of raw hex. */
                if (skip_bytes == 2 && inline_start_off + 1 < ctx->data_size) {
                    uint16_t param_val = (uint16_t)ctx->data[inline_start_off] |
                                         ((uint16_t)ctx->data[inline_start_off + 1] << 8);
                    uint32_t param_addr = (uint32_t)param_val;
                    /* Only add xref/target if address is within the binary range */
                    if (param_addr >= ctx->base_address &&
                        param_addr < ctx->base_address + ctx->data_size) {
                        add_xref(ctx, jsr_addr, param_addr,
                                 DISASM_XREF_DATA_READ);
                        add_target(ctx, param_addr);
                    }
                }

                /* Re-trace from the address AFTER the inline bytes.
                 * Skip when data was already marked — the re-trace was
                 * already done by the earlier processing that set is_data. */
                if (!already_marked_data && resume_off < ctx->data_size) {
                    uint32_t resume_addr = ctx->base_address + resume_off;
                    /* Clear visited AND is_data for 256 bytes so the tracer
                     * can re-enter past stale bits from the garbage trace.
                     * is_data may have been set by data heuristics that ran
                     * before inline param detection — the tracer's is_data
                     * guard would stop it from entering legitimate code.
                     * Do NOT clear is_code — the re-trace sets correct
                     * boundaries at instruction starts. */
                    for (uint32_t ci = 0; ci < 256 && resume_off + ci < ctx->data_size; ci++) {
                        uint32_t co = resume_off + ci;
                        ctx->visited[co / 8] &= ~(1 << (co % 8));
                        if (ctx->is_data)
                            ctx->is_data[co / 8] &= ~(1 << (co % 8));
                    }
                    add_target(ctx, resume_addr);
                    trace_code_flow(ctx, resume_addr, retrace_state);
                    retrace_count++;
                }
            }
        } while (new_sites_this_pass > 0 && iteration < 10); /* safety limit */
    }

    /*=== Phase 5: Detect variable-length inline string functions ===
     *
     * Some functions call move_data/core_reader to extract the return address,
     * then loop reading bytes via indirect addressing until a null byte (0x00).
     * These consume null-terminated inline strings of variable length.
     *
     * Pattern: function starts with JSR move_data (or JSR core_reader),
     * is NOT already a fixed-skip trampoline, and has multiple call sites.
     * At each call site, scan forward for $00 to determine string length.
     *
     * Only apply when inline bytes look like high-ASCII text (>50% in
     * $A0-$FE range) to avoid false positives. */
    {
        /* Find variable-length inline functions: call move_data/core_reader
         * as first instruction but aren't in the trampoline list */
        uint32_t varlen_funcs[16];
        int varlen_count = 0;

        size_t off;
        for (off = 0; off + 2 < ctx->data_size; off++) {
            if (ctx->data[off] != 0x20) continue; /* JSR */

            uint32_t jsr_target = (uint32_t)ctx->data[off + 1] |
                                  ((uint32_t)ctx->data[off + 2] << 8);

            /* Must call move_data or core_reader */
            bool calls_reader = false;
            if (jsr_target == core_reader_addr) calls_reader = true;
            /* Also check move_data: core_reader's helper.  Scan existing
             * trampolines to see if any function at this address calls
             * the core reader indirectly (i.e., via move_data).
             * move_data extracts the return address identically. */
            {
                /* move_data is a function that does TSX+LDA $0105,X (similar
                 * to core reader but reads from one frame deeper).  The key
                 * indicator: jsr_target is a known function that contains
                 * TSX+LDA $0105,X or similar.  For ABM: move_data at $14EA
                 * contains TSX ($BA) + LDA $0105,X ($BD $05 $01). */
                if (jsr_target >= ctx->base_address &&
                    jsr_target < ctx->base_address + ctx->data_size) {
                    size_t toff = jsr_target - ctx->base_address;
                    /* Quick scan: look for TSX + LDA $010X,X within 8 bytes */
                    size_t tend = toff + 8;
                    if (tend + 2 > ctx->data_size) tend = ctx->data_size < 2 ? 0 : ctx->data_size - 2;
                    for (size_t t = toff; t < tend; t++) {
                        if (ctx->data[t] == 0xBA) { /* TSX */
                            for (size_t u = t + 1; u < tend; u++) {
                                if (ctx->data[u] == 0xBD &&
                                    u + 2 < ctx->data_size &&
                                    ctx->data[u + 2] == 0x01) {
                                    calls_reader = true;
                                    break;
                                }
                            }
                            if (calls_reader) break;
                        }
                    }
                }
            }
            if (!calls_reader) continue;

            uint32_t func_addr = ctx->base_address + (uint32_t)off;

            /* Skip if already in trampoline list */
            {
                bool already = false;
                int fi;
                for (fi = 0; fi < func_count; fi++) {
                    if (funcs[fi].addr == func_addr) { already = true; break; }
                }
                if (already) continue;
            }

            /* Must be a function entry (have callers) */
            int caller_count = 0;
            {
                size_t si;
                for (si = 0; si + 2 < ctx->data_size; si++) {
                    if (ctx->data[si] == 0x20) {
                        uint32_t t = (uint32_t)ctx->data[si + 1] |
                                     ((uint32_t)ctx->data[si + 2] << 8);
                        if (t == func_addr) {
                            caller_count++;
                            if (caller_count >= 2) break;
                        }
                    }
                }
            }
            if (caller_count < 2) continue;

            if (varlen_count < 16) {
                varlen_funcs[varlen_count++] = func_addr;
                if (ctx->options.verbosity_level >= 1) {
                    fprintf(stderr, "  Inline string function: $%04X (%d callers)\n",
                            func_addr, caller_count);
                }
            }
        }

        /* For each variable-length inline function, process call sites.
         * Outer convergence loop: Phase 5 re-traces may expose new trampoline
         * call sites (Phase 6), and Phase 6 re-traces may expose new varlen
         * call sites (Phase 5 again).  Repeat until no new sites found. */
        int convergence_round = 0;
        while (varlen_count > 0 && convergence_round < 5) {
            size_t round_new_sites = 0;
            convergence_round++;

            cpu_state_t retrace_state;
            cpu_state_init(&retrace_state);

            for (off = 0; off + 2 < ctx->data_size; off++) {
                if (ctx->data[off] != 0x20) continue; /* JSR */
                if (!(ctx->is_code[off / 8] & (1 << (off % 8)))) continue;

                uint32_t jsr_target = (uint32_t)ctx->data[off + 1] |
                                      ((uint32_t)ctx->data[off + 2] << 8);

                /* Is this a call to one of our varlen functions? */
                bool is_varlen = false;
                for (int vi = 0; vi < varlen_count; vi++) {
                    if (jsr_target == varlen_funcs[vi]) { is_varlen = true; break; }
                }
                if (!is_varlen) continue;

                uint32_t inline_start = (uint32_t)off + 3;
                if (inline_start >= ctx->data_size) continue;

                /* Already processed? Check if both is_data is set AND a
                 * call_site_t exists. is_data can be set by flow tracer's
                 * invalid-opcode handler without creating a call_site_t. */
                bool p5_already_data = false;
                if (ctx->is_data &&
                    (ctx->is_data[inline_start / 8] & (1 << (inline_start % 8)))) {
                    bool has_site = false;
                    for (size_t si = 0; si < ctx->call_site_count; si++) {
                        uint32_t jsr_addr_p5 = ctx->base_address + (uint32_t)off;
                        if (ctx->call_sites[si].call_addr == jsr_addr_p5) {
                            has_site = true;
                            break;
                        }
                    }
                    if (has_site) continue;  /* Fully processed */
                    p5_already_data = true;
                    /* Fall through — need to register call_site_t */
                }

                /* Scan for null terminator (max 256 bytes to prevent runaway) */
                size_t str_len = 0;
                while (inline_start + str_len < ctx->data_size &&
                       str_len < 256) {
                    if (ctx->data[inline_start + str_len] == 0x00) break;
                    str_len++;
                }
                if (str_len == 0 || str_len >= 256) continue;
                if (inline_start + str_len >= ctx->data_size) continue;

                /* Verify: >50% of bytes are high-ASCII printable.
                 * This prevents false positives on code-like sequences. */
                size_t ha_count = 0;
                for (size_t k = 0; k < str_len; k++) {
                    uint8_t c = ctx->data[inline_start + k];
                    if ((c >= 0xA0 && c <= 0xFE) || c == 0x8D || c == 0x87)
                        ha_count++;
                }
                if (ha_count * 2 < str_len) continue; /* <50% high-ASCII */

                /* String is valid — mark inline bytes + null as data */
                size_t total_skip = str_len + 1; /* +1 for null */
                if (!p5_already_data) {
                    if (!ctx->is_data) {
                        ctx->is_data = (uint8_t*)alloc_zero((ctx->data_size + 7) / 8);
                    }
                    {
                        size_t j;
                        for (j = inline_start; j < inline_start + total_skip &&
                             j < ctx->data_size; j++) {
                            ctx->is_code[j / 8] &= ~(1 << (j % 8));
                            ctx->visited[j / 8] &= ~(1 << (j % 8));
                            ctx->is_data[j / 8] |= (1 << (j % 8));
                        }
                        total_bytes_cleared += total_skip;
                    }
                }

                /* Register call site for output rendering */
                if (!ctx->call_sites) {
                    ctx->call_site_capacity = 128;
                    ctx->call_sites = (call_site_t*)alloc_zero(
                        ctx->call_site_capacity * sizeof(call_site_t));
                }
                if (ctx->call_sites &&
                    ctx->call_site_count >= ctx->call_site_capacity) {
                    size_t new_cap = ctx->call_site_capacity * 2;
                    call_site_t *new_arr = (call_site_t*)realloc_safe(
                        ctx->call_sites, new_cap * sizeof(call_site_t));
                    if (new_arr) {
                        ctx->call_sites = new_arr;
                        ctx->call_site_capacity = new_cap;
                    }
                }
                if (ctx->call_sites &&
                    ctx->call_site_count < ctx->call_site_capacity) {
                    uint32_t jsr_addr = ctx->base_address + (uint32_t)off;
                    call_site_t *site = &ctx->call_sites[ctx->call_site_count++];
                    memset(site, 0, sizeof(call_site_t));
                    site->call_addr = jsr_addr;
                    site->target_addr = jsr_target;
                    site->is_jsl = false;
                    site->uses_inline_params = true;
                    site->inline_param_size = total_skip;
                    total_sites_marked++;
                }

                /* Re-trace from after the null terminator.
                 * Always re-trace, even when p5_already_data — the is_data
                 * at inline_start might have been set by the flow tracer's
                 * invalid-opcode handler (not a previous Phase 5 run), and
                 * the code after the inline string needs tracing. */
                {
                    uint32_t resume_off = (uint32_t)(inline_start + total_skip);
                    if (resume_off < ctx->data_size) {
                        uint32_t resume_addr = ctx->base_address + resume_off;
                        for (uint32_t ci = 0; ci < 256 && resume_off + ci < ctx->data_size; ci++) {
                            uint32_t co = resume_off + ci;
                            ctx->visited[co / 8] &= ~(1 << (co % 8));
                            if (ctx->is_data)
                                ctx->is_data[co / 8] &= ~(1 << (co % 8));
                        }
                        add_target(ctx, resume_addr);
                        trace_code_flow(ctx, resume_addr, retrace_state);
                        retrace_count++;
                    }
                }
                round_new_sites++;
            }

            /*--- Phase 6 (within convergence loop): fixed-skip trampoline
             *    detection on newly re-traced code ---*/
            {
                if (!ctx->is_data) {
                    ctx->is_data = (uint8_t*)alloc_zero((ctx->data_size + 7) / 8);
                }

                cpu_state_t p6_retrace;
                cpu_state_init(&p6_retrace);

                size_t extra_sites = 0;
                size_t p6off;
                for (p6off = 0; p6off + 2 < ctx->data_size; p6off++) {
                    if (ctx->data[p6off] != 0x20) continue;
                    if (!(ctx->is_code[p6off / 8] & (1 << (p6off % 8)))) continue;

                    uint32_t p6_target = (uint32_t)ctx->data[p6off + 1] |
                                          ((uint32_t)ctx->data[p6off + 2] << 8);
                    if (p6_target == core_reader_addr) continue;

                    int skip_bytes = 0;
                    {
                        int fi;
                        for (fi = 0; fi < func_count; fi++) {
                            if (funcs[fi].addr == p6_target && funcs[fi].is_trampoline) {
                                skip_bytes = funcs[fi].skip_bytes;
                                break;
                            }
                        }
                    }
                    if (skip_bytes == 0) continue;

                    uint32_t p6_inline_off = (uint32_t)p6off + 3;
                    uint32_t p6_resume_off = p6_inline_off + (uint32_t)skip_bytes;
                    if (p6_resume_off > ctx->data_size) continue;

                    /* Already processed? Check call_site_t too — is_data can
                     * be set by the flow tracer without a call_site_t. */
                    bool p6_already_data = false;
                    {
                        bool already_marked = true;
                        uint32_t j;
                        for (j = p6_inline_off; j < p6_resume_off && j < ctx->data_size; j++) {
                            if (!(ctx->is_data[j / 8] & (1 << (j % 8)))) {
                                already_marked = false;
                                break;
                            }
                        }
                        if (already_marked) {
                            uint32_t jsr_addr_p6 = ctx->base_address + (uint32_t)p6off;
                            bool has_site = false;
                            for (size_t si = 0; si < ctx->call_site_count; si++) {
                                if (ctx->call_sites[si].call_addr == jsr_addr_p6) {
                                    has_site = true;
                                    break;
                                }
                            }
                            if (has_site) continue;  /* Fully processed */
                            p6_already_data = true;
                        }
                    }

                    if (!p6_already_data) {
                        /* Mark inline bytes */
                        uint32_t j;
                        for (j = p6_inline_off; j < p6_resume_off && j < ctx->data_size; j++) {
                            ctx->is_code[j / 8] &= ~(1 << (j % 8));
                            ctx->visited[j / 8] &= ~(1 << (j % 8));
                            ctx->is_data[j / 8] |= (1 << (j % 8));
                        }
                        total_bytes_cleared += (p6_resume_off - p6_inline_off);
                        /* Mark JSR bytes as code */
                        for (j = 0; j < 3 && p6off + j < ctx->data_size; j++) {
                            ctx->is_code[(p6off + j) / 8] |= (1 << ((p6off + j) % 8));
                            ctx->visited[(p6off + j) / 8] |= (1 << ((p6off + j) % 8));
                        }
                    } else {
                        /* Still mark JSR bytes as code */
                        uint32_t j;
                        for (j = 0; j < 3 && p6off + j < ctx->data_size; j++) {
                            ctx->is_code[(p6off + j) / 8] |= (1 << ((p6off + j) % 8));
                            ctx->visited[(p6off + j) / 8] |= (1 << ((p6off + j) % 8));
                        }
                    }

                    /* Register call site — grow array if needed */
                    if (ctx->call_sites &&
                        ctx->call_site_count >= ctx->call_site_capacity) {
                        size_t new_cap = ctx->call_site_capacity * 2;
                        call_site_t *new_arr = (call_site_t*)realloc_safe(
                            ctx->call_sites, new_cap * sizeof(call_site_t));
                        if (new_arr) {
                            ctx->call_sites = new_arr;
                            ctx->call_site_capacity = new_cap;
                        }
                    }
                    if (ctx->call_sites &&
                        ctx->call_site_count < ctx->call_site_capacity) {
                        uint32_t jsr_addr = ctx->base_address + (uint32_t)p6off;
                        call_site_t *site = &ctx->call_sites[ctx->call_site_count++];
                        memset(site, 0, sizeof(call_site_t));
                        site->call_addr = jsr_addr;
                        site->target_addr = p6_target;
                        site->is_jsl = false;
                        site->uses_inline_params = true;
                        site->inline_param_size = (size_t)skip_bytes;
                        total_sites_marked++;
                        extra_sites++;
                        round_new_sites++;
                    }

                    /* Create DATA_READ xref for 2-byte params */
                    if (skip_bytes == 2 && p6_inline_off + 1 < ctx->data_size) {
                        uint16_t param_val = (uint16_t)ctx->data[p6_inline_off] |
                                             ((uint16_t)ctx->data[p6_inline_off + 1] << 8);
                        uint32_t param_addr = (uint32_t)param_val;
                        if (param_addr >= ctx->base_address &&
                            param_addr < ctx->base_address + ctx->data_size) {
                            uint32_t jsr_addr = ctx->base_address + (uint32_t)p6off;
                            add_xref(ctx, jsr_addr, param_addr, DISASM_XREF_DATA_READ);
                            add_target(ctx, param_addr);
                        }
                    }

                    /* Re-trace from after inline bytes.
                     * Skip when data was already marked. */
                    if (!p6_already_data && p6_resume_off < ctx->data_size) {
                        uint32_t resume_addr = ctx->base_address + p6_resume_off;
                        for (uint32_t ci = 0; ci < 256 && p6_resume_off + ci < ctx->data_size; ci++) {
                            uint32_t co = p6_resume_off + ci;
                            ctx->visited[co / 8] &= ~(1 << (co % 8));
                            if (ctx->is_data)
                                ctx->is_data[co / 8] &= ~(1 << (co % 8));
                        }
                        add_target(ctx, resume_addr);
                        trace_code_flow(ctx, resume_addr, p6_retrace);
                        retrace_count++;
                    }
                }

                if (extra_sites > 0 && ctx->options.verbosity_level >= 1) {
                    fprintf(stderr, "  Phase 6 round %d: %zu additional call site(s)\n",
                            convergence_round, extra_sites);
                }
            }

            /* Convergence check: stop if no new sites found this round */
            if (round_new_sites == 0) break;

            if (ctx->options.verbosity_level >= 1) {
                fprintf(stderr, "  Convergence round %d: %zu new site(s), continuing\n",
                        convergence_round, round_new_sites);
            }
        } /* end convergence while-loop */
    }

    /* Post-convergence cleanup: re-assert is_data and clear is_code for
     * ALL registered call_site_t inline param regions.  Phase 5/6 re-traces
     * in later convergence rounds can re-set is_code on inline param bytes
     * (Phase 6 re-trace window overlaps Phase 5 inline strings).  This
     * final pass ensures the output walker sees consistent state. */
    if (ctx->call_sites && ctx->call_site_count > 0 && ctx->is_data) {
        for (size_t si = 0; si < ctx->call_site_count; si++) {
            call_site_t *site = &ctx->call_sites[si];
            if (!site->uses_inline_params || site->inline_param_size == 0)
                continue;
            uint32_t inline_start_addr = site->call_addr + (site->is_jsl ? 4 : 3);
            if (inline_start_addr < ctx->base_address) continue;
            uint32_t ioff = inline_start_addr - ctx->base_address;
            for (size_t b = 0; b < site->inline_param_size && ioff + b < ctx->data_size; b++) {
                uint32_t bo = (uint32_t)(ioff + b);
                ctx->is_code[bo / 8] &= ~(1 << (bo % 8));
                ctx->is_data[bo / 8] |= (1 << (bo % 8));
            }
        }
    }

    if (total_sites_marked > 0 && ctx->options.verbosity_level >= 1) {
        fprintf(stderr,
                "Inline param detection: %d function(s), %zu call site(s), "
                "%zu bytes marked as data, %zu re-traced\n",
                func_count, total_sites_marked, total_bytes_cleared, retrace_count);
    }
}

#undef MAX_INLINE_PARAM_FUNCS

/*---------------------------------------------------------------------------
 * detect_inline_string_functions - Detect inline string subroutines
 *
 * Some 6502/65816 programs use a "print inline string" pattern:
 *   JSR print_inline    ; call the print routine
 *   ASC "Hello world"   ; inline string data follows the JSR
 *   DB  $00             ; null terminator
 *   <code continues>    ; execution resumes here after the string
 *
 * The callee (print_inline) pulls its return address off the stack, uses
 * it to read the inline string bytes, then pushes an adjusted return
 * address past the terminator so that RTS skips the inline data.
 *
 * This is different from the TSX+LDA $0103,X idiom (which uses a fixed
 * byte count). Here the callee scans for a terminator byte.
 *
 * Sources:
 *  1. User-registered addresses via --inline-string ADDR[:TERM]
 *  2. Auto-detection: heuristic scan for JSR targets where 3+ call sites
 *     have printable ASCII immediately following until a terminator byte.
 *
 * For each registered address, this pass:
 *  - Finds all JSR call sites targeting that address
 *  - Scans forward from JSR+3 for the terminator byte
 *  - Marks those bytes as data (string) in is_data
 *  - Clears is_code bits to prevent misinterpretation
 *  - Re-traces code flow from the byte after the terminator
 *---------------------------------------------------------------------------*/

/* Maximum inline string function candidates for auto-detection */
#define MAX_INLINE_STRING_CANDIDATES 32
/* Minimum call sites with matching strings for auto-detection */
#define MIN_STRING_CALL_SITES 3
/* Maximum string length before we assume it's not a real string */
#define MAX_INLINE_STRING_LEN 256

typedef struct {
    uint32_t addr;       /* Subroutine address */
    uint8_t  term;       /* Terminator byte */
} inline_string_func_t;

/* Check if bytes at offset look like a printable string terminated by term.
 * Returns string length (excluding terminator), or 0 if not a string. */
static size_t check_inline_string(const uint8_t *data, size_t data_size,
                                  size_t offset, uint8_t term) {
    size_t len = 0;
    while (offset + len < data_size && len < MAX_INLINE_STRING_LEN) {
        uint8_t b = data[offset + len];
        if (b == term) {
            /* Found terminator — require at least 1 printable byte */
            return (len >= 1) ? len : 0;
        }
        /* Accept high-ASCII printable ($A0-$FF) or low-ASCII ($20-$7E)
         * Note: $FF is included — Apple II programs commonly use it as
         * a cursor/filler character or end-of-field marker within strings. */
        bool printable = (b >= 0x20 && b <= 0x7E) ||
                         b >= 0xA0;  /* b is a byte: <= $FF always */
        /* Also accept common control chars: CR ($0D/$8D), LF ($0A/$8A) */
        if (!printable && b != 0x0D && b != 0x8D && b != 0x0A && b != 0x8A)
            return 0;
        len++;
    }
    return 0; /* No terminator found within limit */
}

static void detect_inline_string_functions(disasm_context_t *ctx) {
    if (!ctx->data || ctx->data_size == 0) return;

    inline_string_func_t funcs[MAX_INLINE_STRING_CANDIDATES];
    int func_count = 0;
    size_t total_sites = 0;
    size_t total_bytes = 0;

    /* Phase 1: Collect user-registered inline string functions */
    for (int i = 0; i < ctx->options.inline_string_count && func_count < MAX_INLINE_STRING_CANDIDATES; i++) {
        funcs[func_count].addr = ctx->options.inline_string_addrs[i];
        funcs[func_count].term = ctx->options.inline_string_terms[i];
        func_count++;
        if (ctx->options.verbosity_level >= 2) {
            fprintf(stderr, "  User inline-string: $%04X term=$%02X\n",
                    ctx->options.inline_string_addrs[i],
                    ctx->options.inline_string_terms[i]);
        }
    }

    /* Phase 2: Auto-detect inline string functions (if enabled).
     *
     * For every unique JSR target, count how many call sites have
     * printable ASCII followed by $00 right after the JSR.
     * If >= MIN_STRING_CALL_SITES match, register as inline string func. */
    if (ctx->options.auto_inline_strings) {
        /* Collect unique JSR targets and count string-like call sites */
        typedef struct { uint32_t target; int string_sites; int total_sites; } candidate_t;
        candidate_t candidates[256];
        int cand_count = 0;

        for (size_t off = 0; off + 2 < ctx->data_size; off++) {
            if (ctx->data[off] != 0x20) continue; /* JSR = $20 */
            /* Don't require is_code — inline strings may have broken flow */
            uint32_t target = ctx->data[off + 1] | ((uint32_t)ctx->data[off + 2] << 8);
            if (ctx->options.cpu_target == CPU_65816 || ctx->options.cpu_target == CPU_65C02) {
                /* For 6502, targets are 16-bit */
            }

            /* Find or create candidate entry */
            int ci = -1;
            for (int c = 0; c < cand_count; c++) {
                if (candidates[c].target == target) { ci = c; break; }
            }
            if (ci < 0 && cand_count < 256) {
                ci = cand_count++;
                candidates[ci].target = target;
                candidates[ci].string_sites = 0;
                candidates[ci].total_sites = 0;
            }
            if (ci < 0) continue;

            candidates[ci].total_sites++;

            /* Check if bytes after JSR+3 look like a string */
            size_t str_start = off + 3;
            size_t slen = check_inline_string(ctx->data, ctx->data_size,
                                              str_start, 0x00);
            if (slen > 0)
                candidates[ci].string_sites++;
        }

        /* Register candidates with enough string call sites */
        for (int c = 0; c < cand_count && func_count < MAX_INLINE_STRING_CANDIDATES; c++) {
            if (candidates[c].string_sites < MIN_STRING_CALL_SITES) continue;
            if (candidates[c].total_sites < MIN_STRING_CALL_SITES) continue;
            /* Require majority of call sites to be strings */
            if (candidates[c].string_sites * 2 < candidates[c].total_sites) continue;

            /* Check not already registered */
            bool dup = false;
            for (int f = 0; f < func_count; f++) {
                if (funcs[f].addr == candidates[c].target) { dup = true; break; }
            }
            if (dup) continue;

            funcs[func_count].addr = candidates[c].target;
            funcs[func_count].term = 0x00;
            func_count++;
            if (ctx->options.verbosity_level >= 2) {
                fprintf(stderr, "  Auto-detected inline-string: $%04X "
                        "(%d/%d call sites have strings)\n",
                        candidates[c].target,
                        candidates[c].string_sites,
                        candidates[c].total_sites);
            }
        }
    }

    if (func_count == 0) return;

    /* Phase 3: Process all call sites for registered inline string functions.
     * For each JSR to a registered address, mark the inline string bytes
     * as data and re-trace code from after the terminator. */
    if (!ctx->is_data) {
        ctx->is_data = (uint8_t*)alloc_zero((ctx->data_size + 7) / 8);
    }

    cpu_state_t state;
    cpu_state_init(&state);
    if (ctx->options.cpu_target == CPU_6502 || ctx->options.cpu_target == CPU_65C02) {
        state.m_flag = true;  /* 6502: 8-bit A */
        state.x_flag = true;  /* 6502: 8-bit X/Y */
    }

    for (size_t off = 0; off + 2 < ctx->data_size; off++) {
        if (ctx->data[off] != 0x20) continue; /* JSR = $20 */
        uint32_t target = ctx->data[off + 1] | ((uint32_t)ctx->data[off + 2] << 8);

        /* Check if this JSR targets a registered inline string func */
        int fi = -1;
        for (int f = 0; f < func_count; f++) {
            if (funcs[f].addr == target) { fi = f; break; }
        }
        if (fi < 0) continue;

        /* Scan for inline string after JSR (at off+3) */
        size_t str_start = off + 3;
        size_t slen = check_inline_string(ctx->data, ctx->data_size,
                                          str_start, funcs[fi].term);
        if (slen == 0) continue;

        /* Mark string bytes + terminator as data, clear code bits */
        size_t str_total = slen + 1; /* include terminator */
        for (size_t b = 0; b < str_total && str_start + b < ctx->data_size; b++) {
            size_t idx = str_start + b;
            ctx->is_data[idx / 8] |= (1 << (idx % 8));
            ctx->is_code[idx / 8] &= ~(1 << (idx % 8));
        }

        /* Re-trace code from the byte after the terminator */
        size_t resume = str_start + str_total;
        if (resume < ctx->data_size) {
            uint32_t resume_addr = ctx->base_address + (uint32_t)resume;
            trace_code_flow(ctx, resume_addr, state);
        }

        total_sites++;
        total_bytes += str_total;
    }

    if (total_sites > 0 && ctx->options.verbosity_level >= 1) {
        fprintf(stderr, "Inline string detection: %d function(s), %zu call site(s), "
                "%zu bytes marked as string data\n",
                func_count, total_sites, total_bytes);
    }
}

#undef MAX_INLINE_STRING_CANDIDATES
#undef MIN_STRING_CALL_SITES
#undef MAX_INLINE_STRING_LEN

/*---------------------------------------------------------------------------
 * detect_dos_commands - Scan for BLOAD/BSAVE/BRUN inline strings
 *
 * Apple II programs execute DOS commands by calling a print routine with
 * an inline high-ASCII command string. This pass scans all data regions
 * for strings matching "BLOAD name", "BSAVE name", or "BRUN name" and
 * records them for the BLOAD cross-reference report.
 *
 * The string may include an address parameter: "BLOAD FILE,A$2000"
 *---------------------------------------------------------------------------*/

/* Strip high-bit from Apple II byte */
static uint8_t strip_hi(uint8_t b) {
    return b & 0x7F;
}

/* Check if bytes at offset match a target string (case-insensitive, high-bit agnostic) */
static bool match_string_at(const uint8_t *data, size_t data_size,
                            size_t offset, const char *target) {
    for (size_t i = 0; target[i]; i++) {
        if (offset + i >= data_size) return false;
        uint8_t b = strip_hi(data[offset + i]);
        uint8_t t = (uint8_t)target[i];
        if (b >= 'a' && b <= 'z') b -= 32;  /* toupper */
        if (t >= 'a' && t <= 'z') t -= 32;
        if (b != t) return false;
    }
    return true;
}

static void detect_dos_commands(disasm_context_t *ctx) {
    if (!ctx->data || ctx->data_size == 0) return;
    if (!ctx->options.bload_report) return;

    ctx->dos_command_count = 0;

    /* Scan for BLOAD/BSAVE/BRUN strings in the binary data */
    static const struct { const char *prefix; int prefix_len; } dos_cmds[] = {
        {"BLOAD ", 6},
        {"BSAVE ", 6},
        {"BRUN ",  5},
    };

    for (size_t off = 0; off < ctx->data_size; off++) {
        for (int ci = 0; ci < 3; ci++) {
            if (!match_string_at(ctx->data, ctx->data_size, off,
                                 dos_cmds[ci].prefix))
                continue;

            /* Found a DOS command string. Parse the filename. */
            if (ctx->dos_command_count >= MAX_DOS_COMMANDS) break;

            size_t name_start = off + dos_cmds[ci].prefix_len;
            char filename[32] = {0};
            int fi = 0;
            size_t pos = name_start;
            while (pos < ctx->data_size && fi < 31) {
                uint8_t b = strip_hi(ctx->data[pos]);
                /* Filename ends at comma, CR, null, or non-printable */
                if (b == ',' || b == 0x0D || b == 0x00 || b < 0x20)
                    break;
                filename[fi++] = (char)b;
                pos++;
            }
            filename[fi] = '\0';
            if (fi == 0) continue;  /* Empty filename */

            /* Check for ,A$xxxx address parameter */
            uint32_t load_addr = 0;
            bool has_addr = false;
            if (pos < ctx->data_size && strip_hi(ctx->data[pos]) == ',') {
                pos++;
                /* Skip to 'A' or 'a' */
                if (pos < ctx->data_size &&
                    (strip_hi(ctx->data[pos]) == 'A' || strip_hi(ctx->data[pos]) == 'a')) {
                    pos++;
                    /* Expect '$' for hex */
                    if (pos < ctx->data_size && strip_hi(ctx->data[pos]) == '$') {
                        pos++;
                        /* Parse hex digits */
                        char hex[8] = {0};
                        int hi = 0;
                        while (pos < ctx->data_size && hi < 6) {
                            uint8_t hb = strip_hi(ctx->data[pos]);
                            if ((hb >= '0' && hb <= '9') ||
                                (hb >= 'A' && hb <= 'F') ||
                                (hb >= 'a' && hb <= 'f')) {
                                hex[hi++] = (char)hb;
                                pos++;
                            } else break;
                        }
                        if (hi > 0) {
                            load_addr = (uint32_t)strtoul(hex, NULL, 16);
                            has_addr = true;
                        }
                    }
                }
            }

            /* Find the JSR instruction preceding this string.
             * Look back up to 8 bytes for a $20 (JSR) opcode. The string
             * may follow directly after JSR+2 or after a header byte. */
            uint32_t call_addr = 0;
            bool found_jsr = false;
            for (int lookback = 3; lookback <= 8 && (size_t)lookback <= off; lookback++) {
                if (ctx->data[off - lookback] == 0x20) {  /* JSR opcode */
                    call_addr = ctx->base_address + (uint32_t)(off - lookback);
                    found_jsr = true;
                    break;
                }
            }

            /* Record the DOS command */
            int di = ctx->dos_command_count++;
            ctx->dos_commands[di].call_addr = found_jsr ? call_addr : ctx->base_address + (uint32_t)off;
            strncpy(ctx->dos_commands[di].command, dos_cmds[ci].prefix,
                    sizeof(ctx->dos_commands[di].command) - 1);
            /* Trim trailing space from command */
            char *sp = ctx->dos_commands[di].command;
            size_t slen = strlen(sp);
            if (slen > 0 && sp[slen-1] == ' ') sp[slen-1] = '\0';
            strncpy(ctx->dos_commands[di].filename, filename,
                    sizeof(ctx->dos_commands[di].filename) - 1);
            ctx->dos_commands[di].load_addr = load_addr;
            ctx->dos_commands[di].has_addr = has_addr;
        }
    }

    if (ctx->dos_command_count > 0 && ctx->options.verbosity_level >= 1) {
        fprintf(stderr, "DOS command detection: %d command(s) found\n",
                ctx->dos_command_count);
    }
}

/*---------------------------------------------------------------------------
 * recover_code_gaps - Recover code hidden in data gaps (iteration 26)
 *
 * After flow tracing and inline string detection, data regions may contain
 * valid code that the flow tracer missed. Three recovery strategies:
 *
 * Strategy A: Small gaps (3-64 bytes) between code regions
 *   - Decode as instructions, require terminal (RTS/JMP/RTL/RTI)
 *   - No BRK at start (likely data)
 *   - Expanded from 20 to 64 byte limit
 *
 * Strategy B: Fall-through detection
 *   - If the last decoded instruction before a gap is NOT terminal
 *     (not RTS/JMP/BRK/RTL/RTI), the gap is likely code continuation
 *   - Speculatively decode and validate
 *
 * Strategy C: JSR/JMP target scan
 *   - Scan all decoded JSR/JMP instructions for targets inside data gaps
 *   - If a target lands in a gap, trace code flow from that entry point
 *   - This recovers code reached by computed/indirect jumps
 *---------------------------------------------------------------------------*/

/* Helper: check if an opcode is terminal (ends a basic block with no fall-through) */
static bool is_terminal_opcode(uint8_t opcode) {
    return opcode == 0x60 || opcode == 0x40 ||  /* RTS, RTI */
           opcode == 0x4C || opcode == 0x6B ||  /* JMP abs, RTL */
           opcode == 0x6C || opcode == 0x7C ||  /* JMP (ind), JMP (ind,X) */
           /* DSM-124: BRA, BRL, JML, JML [ind] end the flow as well --
            * QuickDraw's `EraseRect` is `ldx #$0002 / bra common`. */
           opcode == 0x80 || opcode == 0x82 ||
           opcode == 0x5C || opcode == 0xDC ||
           opcode == 0x00;                      /* BRK */
}

/* Helper: add a synthetic call edge for a recovered function entry */
static void add_synthetic_call_edge(disasm_context_t *ctx, uint32_t entry_addr) {
    add_target(ctx, entry_addr);

    if (!ctx->call_edges) {
        ctx->call_edge_capacity = 64;
        ctx->call_edges = (call_edge_t*)alloc_zero(
            ctx->call_edge_capacity * sizeof(call_edge_t));
    }
    if (ctx->call_edges && ctx->call_edge_count >= ctx->call_edge_capacity) {
        size_t new_cap = ctx->call_edge_capacity * 2;
        call_edge_t *new_arr = (call_edge_t*)realloc_safe(ctx->call_edges,
                                   new_cap * sizeof(call_edge_t));
        if (new_arr) {
            ctx->call_edges = new_arr;
            ctx->call_edge_capacity = new_cap;
        }
    }
    if (ctx->call_edges && ctx->call_edge_count < ctx->call_edge_capacity) {
        call_edge_t *e = &ctx->call_edges[ctx->call_edge_count++];
        e->caller = 0;
        e->callee = entry_addr;
        e->is_jsl = false;
    }
}

/* Helper: mark range as code, cache instructions, add target */
/* Ledger DSM-124.  A gap is decoded following its own REP/SEP: NetBoot
 * `startup` (`ldy #$002E ... sep #$20 / lda >$000000,X / cmp #$20`) read
 * `cmp #$20` 16-bit, slid off its instructions and was dropped. */
static void dsm124_follow_rep_sep(const disasm_context_t *ctx, size_t pos,
                                  int size, cpu_state_t *st) {
    if (size != 2 || st->e32_flag) return;
    if (!deasm_has_bytes(pos, 2, ctx->data_size)) return;   /* EXT-04 */
    uint8_t op = ctx->data[pos], v = ctx->data[pos + 1];
    if (op == 0xC2) {
        if (v & 0x20) st->m_flag = false;
        if (v & 0x10) st->x_flag = false;
    } else if (op == 0xE2) {
        if (v & 0x20) st->m_flag = true;
        if (v & 0x10) st->x_flag = true;
    }
}

static size_t mark_gap_as_code(disasm_context_t *ctx, size_t gap_start,
                                size_t gap_end, cpu_state_t *state) {
    for (size_t b = gap_start; b < gap_end; b++) {
        ctx->is_code[b / 8] |= (1 << (b % 8));
        ctx->visited[b / 8] |= (1 << (b % 8));
        if (ctx->is_data)
            ctx->is_data[b / 8] &= ~(1 << (b % 8));
    }

    /* Cache decoded instructions.  Ledger DSM-124: following REP/SEP,
     * as validate_gap_as_code does. */
    cpu_state_t st = *state;
    state = &st;
    size_t pos = gap_start;
    while (pos < gap_end) {
        mnemonic_t mnemonic;
        addr_mode_t mode;
        uint32_t operand;
        int size = lib65816_decode(ctx->data + pos,
                                   ctx->data_size - pos,
                                   state->m_flag, state->x_flag, state->e32_flag,
                                   ctx->options.cpu_target,
                                   &mnemonic, &mode, &operand);
        if (size <= 0) break;

        disasm_instr_t cached;
        memset(&cached, 0, sizeof(cached));
        cached.address = ctx->base_address + (uint32_t)pos;
        cached.byte_count = size;
        cached.mnemonic = mnemonic;
        cached.addr_mode = mode;
        cached.operand = operand;
        cached.cpu_state = *state;
        for (int bi = 0; bi < size && bi < 6; bi++)
            cached.bytes[bi] = ctx->data[pos + bi];
        instr_cache_add(ctx, &cached);
        dsm124_follow_rep_sep(ctx, pos, size, &st);

        pos += (size_t)size;
    }

    return gap_end - gap_start;
}

/* Strategy A+B: Validate a data gap as potential code.
 * Returns the end offset of valid code within the gap (may be < gap_end
 * if we hit a terminal instruction mid-gap for large gaps). */
static size_t validate_gap_as_code(disasm_context_t *ctx, size_t gap_start,
                                    size_t gap_end, cpu_state_t *state,
                                    bool require_terminal, bool seg_open) {
    cpu_state_t st = *state;
    state = &st;
    size_t pos = gap_start;
    size_t last_terminal_end = 0;

    while (pos < gap_end) {
        uint8_t opcode = ctx->data[pos];

        /* CPU strict check */
        if (ctx->options.cpu_strict &&
            !lib65816_validate_opcode_for_cpu(opcode, ctx->options.cpu_target)) {
            break;
        }

        /* Ledger DSM-138: the immediate's width as the records say, as the
         * trace that follows will take it. */
        if (ctx->rec_start_size && pos + 1 < ctx->data_size &&
            dsm70_is_imm_mx_opcode(opcode) && !ctx->rec_start_size[pos + 1]) {
            bool ix = (opcode == 0xA2 || opcode == 0xA0 || opcode == 0xE0 || opcode == 0xC0);
            if (dsm138_records_say_narrow(ctx, (uint32_t)pos, &st, ix)) {
                if (ix) st.x_flag = true; else st.m_flag = true;
            }
        }

        mnemonic_t mnemonic;
        addr_mode_t mode;
        int size = lib65816_decode(ctx->data + pos,
                                   ctx->data_size - pos,
                                   state->m_flag, state->x_flag, state->e32_flag,
                                   ctx->options.cpu_target,
                                   &mnemonic, &mode, NULL);
        if (size <= 0) break;

        if (pos + (size_t)size > gap_end) break;
        /* Ledger DSM-135: nor through a decode that cuts a record. */
        if (disasm_decode_misfits_records(ctx, (uint32_t)pos, size)) break;

        /* Ledger DSM-124.  A standalone gap needs a real return or jump: a
         * BRK or COP is no terminal there.  Once gaps stop at segment ends,
         * Start.aii's parameter-block PROCs (`OpenParms dc.w 6 ...`) are
         * gaps of their own, and `06 00 05 00 00 00` read `asl $00 /
         * ora $00 / brk #$00` -- "code" ending in a terminal. */
        if (require_terminal && (opcode == 0x00 || opcode == 0x02)) break;

        dsm124_follow_rep_sep(ctx, pos, size, &st);
        pos += (size_t)size;

        /* Track where terminal instructions end */
        if (is_terminal_opcode(opcode)) {
            last_terminal_end = pos;
        }
    }

    if (require_terminal) {
        /* Ledger DSM-124.  A decode that ends exactly where the tracer
         * decoded an instruction in the state this decode reaches runs on
         * into traced code: a gap that opens its segment is code.  (A
         * gap inside one may be an address table: MliSrc's `dc.w` runs
         * decode onto traced labels too.)  (AppleDisk5.25
         * `startup` runs into `loc_0007D0`.  The old test here read the
         * gap's last BYTE as an opcode -- `pea !data`, whose relocated
         * operand is stored as $0000, ended in "BRK" and lost it all.) */
        if (seg_open && pos == gap_end && gap_end < ctx->data_size && ctx->state_map) {
            uint8_t bit = (uint8_t)(1u << ((st.m_flag ? 1 : 0) |
                                           (st.x_flag ? 2 : 0) |
                                           (st.e32_flag ? 4 : 0)));
            if (ctx->state_map[gap_end] & bit) return gap_end;
        }
        /* For large gaps, accept code up to the last terminal */
        return last_terminal_end;
    }

    /* For fall-through, accept all valid instructions */
    return pos;
}

/* Ledger DSM-118: `off` is inside the inline parameters of a traced
 * `jsr $BF00` (3 bytes) or `jsl $E100A8` (6 bytes). */
static bool dsm118_inline_param_byte(const disasm_context_t *ctx, size_t off) {
    for (size_t k = 1; k <= 9 && k <= off; k++) {
        size_t c = off - k;
        if (!(ctx->is_code[c / 8] & (1 << (c % 8)))) continue;
        const uint8_t *d = ctx->data + c;
        if (k >= 3 && k <= 5 && c + 3 <= ctx->data_size &&
            d[0] == 0x20 && d[1] == 0x00 && d[2] == 0xBF)
            return true;
        if (k >= 4 && c + 4 <= ctx->data_size &&
            d[0] == 0x22 && d[1] == 0xA8 && d[2] == 0x00 && d[3] == 0xE1)
            return true;
    }
    return false;
}

/* Ledger DSM-124.  Does a traced instruction fall into the gap at
 * `gap_start`?  1 when one whose start the tracer recorded (state_map) in a
 * single M/X state ends exactly at the gap and does not end the flow --
 * `*out` gets the state it leaves (its REP/SEP applied); 0 when such an
 * instruction ends the flow there (a backward `brl` ends in $FF, which the
 * byte test read as an opcode that falls through); -1 when the trace says
 * nothing (no single-state instruction ends at the gap), and the caller keeps
 * the old byte test. */
static int dsm124_falls_into(const disasm_context_t *ctx, size_t gap_start,
                             cpu_state_t *out) {
    if (!ctx->state_map || gap_start == 0) return -1;
    for (size_t back = 1; back <= 4 && back <= gap_start; back++) {
        size_t p = gap_start - back;
        uint8_t m = ctx->state_map[p];
        if (m == 0) continue;
        if (m & (uint8_t)(m - 1)) return -1;             /* two states: unknown */
        uint8_t idx = 0;
        while (!(m & (1u << idx))) idx++;
        cpu_state_t st = ctx->cpu_state;
        st.m_flag = (idx & 1) != 0;
        st.x_flag = (idx & 2) != 0;
        st.e32_flag = (idx & 4) != 0;
        if (!st.m_flag || !st.x_flag) st.e_flag = false;
        mnemonic_t mn;
        addr_mode_t mode;
        uint32_t operand = 0;
        int size = lib65816_decode(ctx->data + p, ctx->data_size - p,
                                   st.m_flag, st.x_flag, st.e32_flag,
                                   ctx->options.cpu_target, &mn, &mode, &operand);
        if (size <= 0 || p + (size_t)size != gap_start) return -1;
        switch (mn) {
        case I_RTS: case I_RTL: case I_RTI: case I_JMP: case I_JML:
        case I_BRA: case I_BRL: case I_BRK: case I_COP: case I_STP:
            return 0;
        case I_REP:
            if (!st.e_flag) {
                if (operand & 0x20) st.m_flag = false;
                if (operand & 0x10) st.x_flag = false;
            }
            break;
        case I_SEP:
            if (operand & 0x20) st.m_flag = true;
            if (operand & 0x10) st.x_flag = true;
            break;
        default: break;
        }
        *out = st;
        return 1;
    }
    return -1;
}

static void recover_code_gaps(disasm_context_t *ctx) {
    if (!ctx->data || !ctx->is_code || ctx->data_size == 0) return;

    cpu_state_t state;
    cpu_state_init(&state);
    if (ctx->options.cpu_target == CPU_6502 || ctx->options.cpu_target == CPU_65C02) {
        state.m_flag = true;
        state.x_flag = true;
    }

    size_t recovered_gaps = 0;
    size_t recovered_bytes = 0;

    /* ===== Strategy C: JSR/JMP target scan (highest priority) =====
     *
     * Scan all decoded JSR/JMP instructions. If any target lands inside
     * a data gap, use it as a code entry point and trace from there. */
    {
        size_t target_recoveries = 0;
        for (size_t off = 0; off + 2 < ctx->data_size; off++) {
            /* Only check already-decoded code bytes */
            if (!(ctx->is_code[off / 8] & (1 << (off % 8)))) continue;

            uint8_t opcode = ctx->data[off];
            uint32_t target = 0;

            if (opcode == 0x20 || opcode == 0x4C) {
                /* JSR abs / JMP abs: 2-byte operand */
                target = ctx->data[off + 1] | ((uint32_t)ctx->data[off + 2] << 8);
            } else {
                continue;
            }
            /* Ledger DSM-95.  DSM-87 in the gap pass: in OMF input the
             * operand is segment-relative, and an operand no record covers is
             * a constant.  Read flat, `jsr $0346` in `FontMgr`'s ChooseFont
             * named a byte in another routine, and that byte -- seeded here
             * in emulation state -- overlaid the 16/16 trace already through
             * it, losing the next `jsr`'s record. */
            if (ctx->omf && ctx->has_reloc_info && ctx->seg_boundaries) {
                bool is_constant = false;
                target = dsm89_xref_resolve(ctx, ctx->base_address + (uint32_t)off + 1,
                                            2, target, &is_constant);
                if (is_constant) continue;
            }

            /* Check if target lands inside our binary */
            if (target < ctx->base_address ||
                target >= ctx->base_address + ctx->data_size) continue;

            uint32_t target_off = target - ctx->base_address;

            /* Check if target is in a data region (not already code) */
            if (ctx->is_code[target_off / 8] & (1 << (target_off % 8))) continue;

            /* Skip if explicitly marked as data (inline params/strings) */
            if (ctx->is_data &&
                (ctx->is_data[target_off / 8] & (1 << (target_off % 8)))) continue;

            /* Skip if target byte is $00 (BRK = likely data) */
            if (ctx->data[target_off] == 0x00) continue;

            /* Trace code flow from this entry point */
            trace_code_flow(ctx, target, state);
            add_synthetic_call_edge(ctx, target);
            target_recoveries++;

            if (ctx->options.verbosity_level >= 2) {
                fprintf(stderr, "  Target-in-gap recovery: $%04X (from %s $%04X at $%04lX)\n",
                        target, opcode == 0x20 ? "JSR" : "JMP",
                        target, (unsigned long)(ctx->base_address + off));
            }
        }
        if (target_recoveries > 0) {
            recovered_gaps += target_recoveries;
            if (ctx->options.verbosity_level >= 1) {
                fprintf(stderr, "Target-in-gap recovery: %zu entry point(s) traced\n",
                        target_recoveries);
            }
        }
    }

    /* ===== Strategy A+B: Gap scan with fall-through detection ===== */
    size_t off = 0;
    while (off < ctx->data_size) {
        /* Skip code bytes */
        if (ctx->is_code[off / 8] & (1 << (off % 8))) {
            off++;
            continue;
        }
        /* Ledger DSM-118.  An inline parameter block the tracer stepped over
         * (`jsr $BF00`'s three bytes, `jsl $E100A8`'s six): the flow resumes
         * after it, so it is no gap to recover.  The fall-through test read
         * the call's last operand byte as an opcode and decoded the call
         * number as code.  Matched from the call's bytes, not from `visited`:
         * the tracer also leaves the bytes it demotes visited. */
        if (dsm118_inline_param_byte(ctx, off)) {
            off++;
            continue;
        }

        /* Found a data byte — measure the gap */
        size_t gap_start = off;
        /* DSM-124: in an OMF object a gap ends at its segment's end: each
         * PROC is its own entry (QuickDraw's `FrameRect`/`PaintRect`/
         * `EraseRect`/`InvertRect` stubs are four segments of five bytes). */
        uint32_t gap_seg = (ctx->omf && ctx->seg_boundaries)
                               ? disasm_flat_seg_base(ctx, (uint32_t)gap_start) : 0;
        while (off < ctx->data_size &&
               !(ctx->is_code[off / 8] & (1 << (off % 8)))) {
            off++;
            if (ctx->omf && ctx->seg_boundaries && off < ctx->data_size &&
                disasm_flat_seg_base(ctx, (uint32_t)off) != gap_seg)
                break;
        }
        size_t gap_end = off;
        size_t gap_size = gap_end - gap_start;

        /* Skip tiny gaps (< 3 bytes) and gaps at end of binary */
        if (gap_size < 3) continue;
        if (gap_end >= ctx->data_size) continue;

        /* Skip gaps where is_data is explicitly set */
        if (ctx->is_data &&
            (ctx->is_data[gap_start / 8] & (1 << (gap_start % 8))))
            continue;

        /* Skip gaps starting with BRK ($00) unless fall-through */
        bool is_fall_through = false;
        cpu_state_t gap_state = state;

        /* Strategy B: Fall-through detection.  Ledger DSM-124: a traced
         * instruction must end exactly at the gap without ending the flow,
         * and the gap is decoded in the state it leaves. */
        int known = dsm124_falls_into(ctx, gap_start, &gap_state);
        /* A gap that opens its segment is entered from outside it: decode
         * it in the state every walk enters that segment in (DSM-95), not
         * the object's prior.  QuickDraw's `EraseRect` stub, `ldx #$0002 /
         * bra common` in a 16/16 segment, read `ldx #$02 / brk` in 8/8. */
        /* Nor does anything fall into it from the segment before: the
         * previous segment's last instruction ending there says nothing
         * (`FrameRect`, after another stub's `bra`, was judged "not a
         * fall-through" in that state and stayed 8/8). */
        bool seg_open = ctx->omf && ctx->seg_boundaries && gap_start > 0 &&
            disasm_flat_seg_base(ctx, (uint32_t)gap_start) == (uint32_t)gap_start;
        if (seg_open) {
            known = 0;
            gap_state = disasm_segment_entry_state(ctx, (uint32_t)gap_start);
        }
        if (known >= 0) {
            is_fall_through = known == 1;
        } else if (gap_start > 0) {
            size_t prev = gap_start - 1;
            if ((ctx->is_code[prev / 8] & (1 << (prev % 8))) &&
                !is_terminal_opcode(ctx->data[prev]))
                is_fall_through = true;
        }

        if (ctx->data[gap_start] == 0x00 && !is_fall_through) continue;

        /* Determine max gap size to consider */
        /* DSM-124: a gap that opens its segment is a routine entered there
         * (AppleDisk5.25 `startup`, 89 bytes to its first traced label). */
        size_t max_gap = (is_fall_through || seg_open) ? 512 : 64;
        if (gap_size > max_gap) continue;

        /* Validate the gap as code */
        size_t code_end;
        if (is_fall_through) {
            /* Fall-through: don't require terminal, accept all valid code */
            code_end = validate_gap_as_code(ctx, gap_start, gap_end, &gap_state, false, false);
            /* For fall-through, require at least 3 valid instruction bytes */
            if (code_end < gap_start + 3) continue;
        } else {
            /* Standalone: require terminal instruction */
            code_end = validate_gap_as_code(ctx, gap_start, gap_end, &gap_state, true, seg_open);
            if (code_end == 0) continue;
        }

        /* Mark valid portion as code */
        size_t bytes = mark_gap_as_code(ctx, gap_start, code_end, &gap_state);
        uint32_t gap_addr = ctx->base_address + (uint32_t)gap_start;
        add_synthetic_call_edge(ctx, gap_addr);

        recovered_gaps++;
        recovered_bytes += bytes;

        if (ctx->options.verbosity_level >= 2) {
            fprintf(stderr, "  Recovered %zu-byte code gap at $%04X%s\n",
                    bytes, gap_addr,
                    is_fall_through ? " (fall-through)" : "");
        }
    }

    if (recovered_gaps > 0 && ctx->options.verbosity_level >= 1) {
        fprintf(stderr, "Gap recovery: %zu gap(s), %zu bytes\n",
                recovered_gaps, recovered_bytes);
    }
}

/*---------------------------------------------------------------------------
 * validate_code_regions - Post-trace validation pass
 *
 * Demotes high-ASCII string data that was misclassified as code. Every byte
 * in the $A0-$FE range is a valid 6502 opcode, so pure ASCII text regions
 * survive flow tracing as apparent code.  This pass walks contiguous is_code
 * blocks and reclassifies them as data when >65% of the bytes fall in the
 * high-ASCII printable range.  It also demotes runs of 4+ consecutive NUL
 * bytes found inside code blocks.
 *---------------------------------------------------------------------------*/
static void validate_code_regions(disasm_context_t *ctx) {
    if (!ctx->is_code || !ctx->data || ctx->data_size == 0) return;

    size_t total_demoted = 0;
    size_t blocks_demoted = 0;

    size_t i = 0;
    while (i < ctx->data_size) {
        /* Skip non-code bytes */
        if (!(ctx->is_code[i / 8] & (1 << (i % 8)))) {
            i++;
            continue;
        }

        /* Found start of a contiguous code block - find its extent */
        size_t block_start = i;
        while (i < ctx->data_size &&
               (ctx->is_code[i / 8] & (1 << (i % 8)))) {
            i++;
        }
        size_t block_end = i;  /* one past last code byte */
        size_t block_len = block_end - block_start;

        /* --- NUL-run demotion (any block size) --- */
        {
            size_t j = block_start;
            while (j < block_end) {
                if (ctx->data[j] == 0x00) {
                    size_t run_start = j;
                    while (j < block_end && ctx->data[j] == 0x00) j++;
                    size_t run_len = j - run_start;
                    if (run_len >= 4) {
                        for (size_t k = run_start; k < run_start + run_len; k++) {
                            ctx->is_code[k / 8] &= ~(1 << (k % 8));
                        }
                        total_demoted += run_len;
                        blocks_demoted++;
                    }
                } else {
                    j++;
                }
            }
        }

        /* --- High-ASCII string demotion (blocks >= 8 bytes) --- */
        if (block_len < 8) continue;

        /* Guard: check multiple signals that this block is real code, not
         * high-ASCII text masquerading as code.  Any positive signal skips
         * demotion for the entire block. */
        bool has_control_flow = false;

        /* Signal 1: JSR/JMP to known internal targets or external ROM.
         * For 6502 Apple II, addresses $BF00-$FFFF are ROM/ProDOS/I/O.
         * Any JSR/JMP targeting these addresses from within the binary
         * is definitively code — text data doesn't form valid ROM calls. */
        for (size_t j = block_start; j + 2 < block_end && !has_control_flow; j++) {
            uint8_t opcode = ctx->data[j];
            if (opcode == 0x20 || opcode == 0x4C) {
                /* 3-byte instruction: opcode + 16-bit address */
                uint16_t operand = (uint16_t)ctx->data[j + 1] |
                                   ((uint16_t)ctx->data[j + 2] << 8);
                uint32_t abs_addr = (uint32_t)operand;

                /* External target in ROM/system range ($BF00+) */
                if (abs_addr >= 0xBF00 &&
                    (abs_addr < ctx->base_address ||
                     abs_addr >= ctx->base_address + ctx->data_size)) {
                    has_control_flow = true;
                    break;
                }

                /* Internal target known from flow tracing */
                uint32_t target_addr = ctx->base_address + operand;
                for (size_t t = 0; t < ctx->target_count; t++) {
                    if (ctx->targets[t] == target_addr ||
                        ctx->targets[t] == abs_addr) {
                        has_control_flow = true;
                        break;
                    }
                }
            }
        }

        /* Signal 2: Block contains a known function entry (CALL target).
         * If the flow tracer traced a JSR into this block, the block
         * was reached via real control flow — not data. */
        if (!has_control_flow) {
            for (size_t ce = 0; ce < ctx->call_edge_count; ce++) {
                uint32_t callee = ctx->call_edges[ce].callee;
                if (callee >= ctx->base_address) {
                    uint32_t callee_off = callee - ctx->base_address;
                    if (callee_off >= block_start && callee_off < block_end) {
                        has_control_flow = true;
                        break;
                    }
                }
            }
        }

        if (has_control_flow) continue;

        /* Count high-ASCII printable bytes ($A0-$FE) */
        size_t high_ascii_count = 0;
        for (size_t j = block_start; j < block_end; j++) {
            uint8_t b = ctx->data[j];
            if (b >= 0xA0 && b <= 0xFE) {
                high_ascii_count++;
            }
        }

        if (high_ascii_count > block_len * 65 / 100) {
            /* Demote entire block from code to data */
            for (size_t j = block_start; j < block_end; j++) {
                ctx->is_code[j / 8] &= ~(1 << (j % 8));
            }
            total_demoted += block_len;
            blocks_demoted++;
        }
    }

    if (total_demoted > 0 && ctx->options.verbosity_level >= 1) {
        fprintf(stderr, "Code validation: demoted %zu bytes in %zu blocks to data\n",
                total_demoted, blocks_demoted);
    }
}

/*===========================================================================
 * Instruction Formatting
 *===========================================================================*/

/**
 * Track a used equate for EQU block emission.
 * category: 0=hw, 1=rom, 2=zp, 3=prodos, 4=luma, 5=constant
 */
static void track_equate(disasm_context_t *ctx, uint32_t addr,
                         const char *name, const char *desc, uint8_t category) {
    if (!ctx || !name) return;
    /* Check if already tracked (same addr AND category AND name).
     * Allow duplicate addresses within same category for read/write variants
     * (e.g. KBDSTRB vs CLRKBD for $C010, KBD vs 80STORECLR for $C000). */
    for (size_t i = 0; i < ctx->used_equate_count; i++) {
        if (ctx->used_equates[i].addr == addr &&
            ctx->used_equates[i].category == category &&
            strcmp(ctx->used_equates[i].name, name) == 0) return;
    }
    /* Grow if needed */
    if (ctx->used_equate_count >= ctx->used_equate_capacity) {
        size_t new_cap = ctx->used_equate_capacity ? ctx->used_equate_capacity * 2 : 64;
        void *p = realloc(ctx->used_equates, new_cap * sizeof(ctx->used_equates[0]));
        if (!p) return;
        ctx->used_equates = p;
        ctx->used_equate_capacity = new_cap;
    }
    /* strdup all names — some may point to stack buffers (e.g. symbol_hardware_name_ex) */
    ctx->used_equates[ctx->used_equate_count].addr = addr;
    ctx->used_equates[ctx->used_equate_count].name = disasm_strdup(name);
    ctx->used_equates[ctx->used_equate_count].description = desc ? disasm_strdup(desc) : NULL;
    ctx->used_equates[ctx->used_equate_count].category = category;
    ctx->used_equate_count++;
}

/**
 * Look up equate name for an address. Returns name and tracks usage.
 * Checks: hardware I/O ($C000-$C0FF), ROM routines ($F800+), luma equates.
 * ctx may be NULL (no tracking).
 */
/* Ledger DSM-03. The hardware and ROM lookups below mask the target to 16 bits
 * to find a name, while `track_equate()` records the FULL 24-bit address. One
 * name therefore reached the equate block at two addresses:
 *
 *     SPKR         EQU $C030
 *     SPKR         EQU $E0C030
 *
 * asmiigs freezes the first of a duplicate EQU, warns, and exits 0, so
 * `ad 30 c0 af 30 c0 e0 60` reassembled as `ad 30 c0 af 30 c0 00 60` -- the bank
 * byte silently zeroed, with success from both tools.
 *
 * Qualifying the name with its bank keeps the two distinct. The name is still
 * the shadowed I/O register's name, which is what a IIgs reader expects of
 * $E0C030; what changes is that it no longer claims to live at $00C030. */
static const char *equate_bank_qualify(uint32_t target, const char *name,
                                       char *buf, size_t bufsize) {
    if (target <= 0xFFFF || !name || !buf || bufsize == 0) return name;
    char tmp[96];
    snprintf(tmp, sizeof(tmp), "%s_%02X", name,
             (unsigned)((target >> 16) & 0xFF));
    snprintf(buf, bufsize, "%s", tmp);   /* via tmp: name may alias buf */
    return buf;
}

static const char *lookup_equate_name(disasm_context_t *ctx, uint32_t target,
                                       bool is_write,
                                       char *hw_buf, size_t hw_buf_size) {
    /* Hardware soft switches: $C000-$C0FF */
    if ((target & 0xFF00) == 0xC000) {
        const char *hw = symbol_hardware_name_ex((uint16_t)target, is_write,
                                                  hw_buf, hw_buf_size);
        if (hw) {
            hw = equate_bank_qualify(target, hw, hw_buf, hw_buf_size);
            track_equate(ctx, target, hw, NULL, 0);
            return hw;
        }
    }

    /* ROM routines: Monitor ($F800+), Applesoft BASIC ($D000-$F7FF), etc. */
    if (target >= 0xC100) {
        const apple2_rom_entry_t *entry = prodos8_lookup_rom((uint16_t)target);
        if (entry) {
            /* Category 1 = Monitor ROM, 7 = Applesoft BASIC ROM */
            uint8_t equ_cat = (entry->category == ROM_CAT_BASIC) ? 7 : 1;
            const char *rname = equate_bank_qualify(target, entry->name,
                                                    hw_buf, hw_buf_size);
            track_equate(ctx, target, rname, NULL, equ_cat);
            return rname;
        }
    }

    /* ProDOS MLI entry */
    if (target == 0xBF00) {
        track_equate(ctx, target, "MLI", "ProDOS MLI entry point", 3);
        return "MLI";
    }

    /* Luma equates (zero page, system areas, etc.) */
    const luma_equate_t *eq = luma_equate_lookup(target);
    if (eq) {
        const char *lname = equate_bank_qualify(target, eq->name,
                                                hw_buf, hw_buf_size);
        track_equate(ctx, target, lname, eq->description, 4);
        return lname;
    }

    /* Check dynamically-registered equates (e.g. inferred DP variables).
     * Category 6 = dp_inferred from analyze_dp_variables(). */
    if (ctx && ctx->used_equates) {
        for (size_t i = 0; i < ctx->used_equate_count; i++) {
            if (ctx->used_equates[i].addr == target &&
                ctx->used_equates[i].category == 6) {
                return ctx->used_equates[i].name;
            }
        }
    }

    return NULL;
}

/**
 * Look up a name for an immediate constant value based on opcode context.
 * Returns a constant name for well-known Apple II character codes, key codes,
 * and bitmask patterns. Only substitutes when the context strongly implies
 * the meaning (CMP for key checks, AND for bit masks).
 *
 * @param value     The immediate byte value (0-255)
 * @param mnemonic  The instruction's mnemonic (for context)
 * @param buf       Buffer for dynamically-generated names
 * @param bufsize   Size of buf
 * @return          Constant name string, or NULL if no match
 */
const char *lookup_immediate_constant(uint8_t value, mnemonic_t mnemonic,
                                       char *buf, size_t bufsize,
                                       bool reads_kbd) {
    bool is_cmp = (mnemonic == I_CMP || mnemonic == I_CPX || mnemonic == I_CPY);
    bool is_mask = (mnemonic == I_AND);

    if (!is_cmp && !is_mask) return NULL;

    /* Bitmask constants for AND instruction — always safe */
    if (is_mask) {
        switch (value) {
            case 0x7F: return "MASK_NORMAL";    /* Strip high bit → standard ASCII */
            case 0x80: return "MASK_HIGHBIT";   /* Isolate high bit */
            default: return NULL;
        }
    }

    /* Character/key constants for CMP/CPX/CPY (high-ASCII range only).
     * Apple II keyboard returns characters with bit 7 set ($80-$FF).
     * Skip $80 — ambiguous between null char and range boundary check.
     * Skip $FF — ambiguous between DELETE key and sentinel value. */
    if (value <= 0x80 || value == 0xFF) return NULL;

    /* Universal key constants — always substituted regardless of context.
     * These values are unambiguously keyboard-related in Apple II code. */
    switch (value) {
        case 0x83: return "KEY_CTRL_C";     /* Break */
        case 0x88: return "KEY_LEFT";       /* Ctrl-H / Left arrow */
        case 0x8A: return "KEY_DOWN";       /* Ctrl-J / Down arrow */
        case 0x8B: return "KEY_UP";         /* Ctrl-K / Up arrow */
        case 0x8D: return "KEY_RETURN";     /* Carriage return */
        case 0x95: return "KEY_RIGHT";      /* Ctrl-U / Right arrow */
        case 0x9B: return "KEY_ESC";        /* Escape */
        case 0xA0: return "KEY_SPACE";      /* Space */
    }

    /* All remaining KEY_* names require keyboard context.  Values like
     * $8C (140) and $BE (190) are common screen coordinate bounds that
     * would be mislabeled as KEY_CTRL_L and KEY_GT without this gate. */
    if (!reads_kbd) return NULL;

    /* Other control codes ($81-$9F): KEY_CTRL_x */
    if (value >= 0x81 && value <= 0x9F) {
        char ctrl = '@' + (value & 0x1F);  /* $81→A, $82→B, ... $9A→Z */
        if (ctrl >= 'A' && ctrl <= 'Z') {
            snprintf(buf, bufsize, "KEY_CTRL_%c", ctrl);
            return buf;
        }
        return NULL;
    }

    /* Printable high-ASCII characters ($A1-$FE) */
    uint8_t ascii = value & 0x7F;

    /* Letters A-Z */
    if (ascii >= 'A' && ascii <= 'Z') {
        snprintf(buf, bufsize, "KEY_%c", ascii);
        return buf;
    }

    /* Digits 0-9 */
    if (ascii >= '0' && ascii <= '9') {
        snprintf(buf, bufsize, "KEY_%c", ascii);
        return buf;
    }

    /* Named punctuation */
    switch (ascii) {
        case '!': snprintf(buf, bufsize, "KEY_BANG"); return buf;
        case '#': snprintf(buf, bufsize, "KEY_HASH"); return buf;
        case '$': snprintf(buf, bufsize, "KEY_DOLLAR"); return buf;
        case '&': snprintf(buf, bufsize, "KEY_AMP"); return buf;
        case '\'': snprintf(buf, bufsize, "KEY_APOST"); return buf;
        case '(': snprintf(buf, bufsize, "KEY_LPAREN"); return buf;
        case ')': snprintf(buf, bufsize, "KEY_RPAREN"); return buf;
        case '*': snprintf(buf, bufsize, "KEY_STAR"); return buf;
        case '+': snprintf(buf, bufsize, "KEY_PLUS"); return buf;
        case ',': snprintf(buf, bufsize, "KEY_COMMA"); return buf;
        case '-': snprintf(buf, bufsize, "KEY_DASH"); return buf;
        case '.': snprintf(buf, bufsize, "KEY_PERIOD"); return buf;
        case '/': snprintf(buf, bufsize, "KEY_SLASH"); return buf;
        case ':': snprintf(buf, bufsize, "KEY_COLON"); return buf;
        case ';': snprintf(buf, bufsize, "KEY_SEMI"); return buf;
        case '<': snprintf(buf, bufsize, "KEY_LT"); return buf;
        case '=': snprintf(buf, bufsize, "KEY_EQ"); return buf;
        case '>': snprintf(buf, bufsize, "KEY_GT"); return buf;
        case '?': snprintf(buf, bufsize, "KEY_QUESTION"); return buf;
        case '@': snprintf(buf, bufsize, "KEY_AT"); return buf;
        case '[': snprintf(buf, bufsize, "KEY_LBRACKET"); return buf;
        case '\\': snprintf(buf, bufsize, "KEY_BSLASH"); return buf;
        case ']': snprintf(buf, bufsize, "KEY_RBRACKET"); return buf;
        case '^': snprintf(buf, bufsize, "KEY_CARET"); return buf;
        case '_': snprintf(buf, bufsize, "KEY_UNDER"); return buf;
    }

    return NULL;
}

/**
 * Get description for an immediate constant (for EQU block comments).
 */
static const char *immediate_constant_desc(uint8_t value, mnemonic_t mnemonic) {
    bool is_mask = (mnemonic == I_AND);
    if (is_mask) {
        switch (value) {
            case 0x7F: return "Strip high bit (to standard ASCII)";
            case 0x80: return "Isolate high bit";
            default: return NULL;
        }
    }

    switch (value) {
        case 0x83: return "Ctrl-C / Break";
        case 0x88: return "Left arrow / Backspace";
        case 0x8A: return "Down arrow";
        case 0x8B: return "Up arrow";
        case 0x8D: return "Carriage return";
        case 0x95: return "Right arrow";
        case 0x9B: return "Escape";
        case 0xA0: return "Space";
    }

    /* Control codes */
    if (value >= 0x81 && value <= 0x9F) {
        return NULL;    /* Generic ctrl codes get no extra desc */
    }

    /* Printable: describe the character */
    uint8_t ascii = value & 0x7F;
    if ((ascii >= 'A' && ascii <= 'Z') || (ascii >= '0' && ascii <= '9'))
        return NULL;    /* KEY_A, KEY_0 etc. are self-documenting */

    return NULL;
}

/**
 * Analyze DP variable usage across the instruction cache.
 * Detects game-specific zero-page variables not covered by standard equates
 * and registers inferred names via track_equate() (category 6).
 *
 * Detection patterns:
 * - Pointer pairs: consecutive DP bytes used with indirect addressing
 * - Counters: DP bytes accessed primarily with INC/DEC/CPX/CPY
 * - General variables: DP bytes accessed by LDA/STA/LDX/STX/LDY/STY
 *
 * Only names DP locations that:
 * 1. Are NOT already covered by luma equates (standard Apple II locations)
 * 2. Are in the user-program range (typically $02-$FF, excluding $20-$4F monitor)
 */
void analyze_dp_variables(disasm_context_t *ctx) {
    if (!ctx || !ctx->instr_cache || ctx->instr_cache_count == 0) return;
    if (!ctx->options.emit_equates) return;

    /* DP usage tracking: for each byte $00-$FF */
    struct dp_usage {
        uint16_t read_count;      /* LDA/LDX/LDY/CMP etc. */
        uint16_t write_count;     /* STA/STX/STY etc. */
        uint16_t indirect_count;  /* ($xx),Y or ($xx,X) etc. */
        uint16_t long_indirect_count; /* TUNE-001: [dp] / [dp],Y — 24-bit ptr */
        uint16_t indexed_count;   /* $xx,X or $xx,Y */
        uint16_t shift_count;     /* ASL/LSR/ROL/ROR/INC/DEC */
        bool     used;
    } dp[256];
    memset(dp, 0, sizeof(dp));

    /* Scan instruction cache for DP operand usage */
    for (size_t i = 0; i < ctx->instr_cache_count; i++) {
        const disasm_instr_t *ins = &ctx->instr_cache[i];
        addr_mode_t mode = ins->addr_mode;
        uint8_t dp_addr = (uint8_t)(ins->operand & 0xFF);
        mnemonic_t mn = ins->mnemonic;

        bool is_dp = false;
        bool is_indirect = false;
        bool is_indexed = false;

        bool is_long_indirect = false;
        switch (mode) {
            case AM_DIRECT_PAGE:
                is_dp = true;
                break;
            case AM_DP_X:
            case AM_DP_Y:
                is_dp = true;
                is_indexed = true;
                break;
            case AM_DP_INDIRECT:
            case AM_DP_INDIRECT_X:
                is_dp = true;
                is_indirect = true;
                break;
            case AM_DP_INDIRECT_Y:
                is_dp = true;
                is_indirect = true;
                break;
            case AM_DP_INDIRECT_LONG:
            case AM_DP_INDIRECT_LONG_Y:
                /* TUNE-001: [dp] and [dp],Y read a 24-bit pointer
                 * at dp/dp+1/dp+2.  Track separately so we can name the
                 * three-byte triple rather than just the low/hi pair. */
                is_dp = true;
                is_indirect = true;
                is_long_indirect = true;
                break;
            default:
                break;
        }

        if (!is_dp) continue;

        /* Skip if already known by luma equates */
        if (luma_equate_lookup(dp_addr)) continue;

        dp[dp_addr].used = true;
        if (is_indirect) dp[dp_addr].indirect_count++;
        if (is_long_indirect) dp[dp_addr].long_indirect_count++;
        if (is_indexed) dp[dp_addr].indexed_count++;

        /* Classify by mnemonic */
        bool is_write = (mn == I_STA || mn == I_STX || mn == I_STY ||
                         mn == I_STZ);
        bool is_shift = (mn == I_ASL || mn == I_LSR || mn == I_ROL ||
                         mn == I_ROR || mn == I_INC || mn == I_DEC ||
                         mn == I_TSB || mn == I_TRB);

        if (is_shift)
            dp[dp_addr].shift_count++;
        else if (is_write)
            dp[dp_addr].write_count++;
        else
            dp[dp_addr].read_count++;
    }

    /* Phase 2: Detect pointer pairs and generate names */
    for (int addr = 0; addr < 256; addr++) {
        if (!dp[addr].used) continue;

        /* Already has a luma equate? Skip. */
        if (luma_equate_lookup((uint32_t)addr)) continue;

        /* Already registered as category 6? Skip. */
        bool already = false;
        for (size_t i = 0; i < ctx->used_equate_count; i++) {
            if (ctx->used_equates[i].addr == (uint32_t)addr &&
                ctx->used_equates[i].category == 6) {
                already = true;
                break;
            }
        }
        if (already) continue;

        char name[32];
        char desc[80];
        int total = dp[addr].read_count + dp[addr].write_count +
                    dp[addr].indirect_count + dp[addr].shift_count;

        /* TUNE-001: 24-bit long-pointer triple (dp/dp+1/dp+2)
         * when `[dp]` or `[dp],Y` addressing was used.  Emit three
         * linked names so readers see the bank byte as part of the
         * pointer instead of a separate `zp_var_XX`. */
        if (dp[addr].long_indirect_count > 0 && addr < 254) {
            snprintf(name, sizeof(name), "zp_lptr_%02X", addr);
            snprintf(desc, sizeof(desc),
                     "Long pointer (24-bit [dp] %dx, r:%d w:%d)",
                     dp[addr].long_indirect_count,
                     dp[addr].read_count, dp[addr].write_count);
            track_equate(ctx, (uint32_t)addr, name, desc, 6);

            int hi = addr + 1;
            if (hi < 256 && !luma_equate_lookup((uint32_t)hi)) {
                snprintf(name, sizeof(name), "zp_lptr_%02X_hi", addr);
                snprintf(desc, sizeof(desc),
                         "Long pointer mid byte (pair with $%02X)", addr);
                track_equate(ctx, (uint32_t)hi, name, desc, 6);
                dp[hi].used = false;
            }
            int bank = addr + 2;
            if (bank < 256 && !luma_equate_lookup((uint32_t)bank)) {
                snprintf(name, sizeof(name), "zp_lptr_%02X_bank", addr);
                snprintf(desc, sizeof(desc),
                         "Long pointer bank byte (pair with $%02X)", addr);
                track_equate(ctx, (uint32_t)bank, name, desc, 6);
                dp[bank].used = false;
            }
            continue;
        }

        /* Pointer pair: indirect addressing implies lo byte, addr+1 is hi byte */
        if (dp[addr].indirect_count > 0 && addr < 255) {
            snprintf(name, sizeof(name), "zp_ptr_%02X", addr);
            snprintf(desc, sizeof(desc), "Pointer (indirect %dx, r:%d w:%d)",
                     dp[addr].indirect_count, dp[addr].read_count,
                     dp[addr].write_count);
            track_equate(ctx, (uint32_t)addr, name, desc, 6);

            /* Register the high byte too if it's used or implied */
            int hi = addr + 1;
            if (hi < 256 && !luma_equate_lookup((uint32_t)hi)) {
                snprintf(name, sizeof(name), "zp_ptr_%02X_hi", addr);
                snprintf(desc, sizeof(desc), "Pointer high byte (pair with $%02X)", addr);
                track_equate(ctx, (uint32_t)hi, name, desc, 6);
                dp[hi].used = false;  /* Don't re-process */
            }
            continue;
        }

        /* Counter: primarily INC/DEC/shift operations */
        if (dp[addr].shift_count > 0 && dp[addr].shift_count >= total / 2) {
            snprintf(name, sizeof(name), "zp_tmp_%02X", addr);
            snprintf(desc, sizeof(desc), "Shift/counter variable (shift:%d r:%d w:%d)",
                     dp[addr].shift_count, dp[addr].read_count,
                     dp[addr].write_count);
            track_equate(ctx, (uint32_t)addr, name, desc, 6);
            continue;
        }

        /* General variable: enough references to be worth naming */
        if (total >= 2) {
            snprintf(name, sizeof(name), "zp_var_%02X", addr);
            snprintf(desc, sizeof(desc), "Game variable (r:%d w:%d)",
                     dp[addr].read_count, dp[addr].write_count);
            track_equate(ctx, (uint32_t)addr, name, desc, 6);
        }
    }
}

/* Ledger DSM-35, defined below: does the object say these operand bytes are
 * a constant rather than an address? */
static bool operand_is_constant(disasm_context_t *ctx, uint32_t addr, int len);

/* Ledger DSM-31.  deasmiigs concatenates the segments into one flat image with
 * base 0, but each segment in the OBJECT has its own address space starting at
 * 0.  A label's flat address and its segment-relative address are different
 * numbers from the second segment onward, and only the second survives
 * reassembly -- which is why single-segment objects round-trip and
 * multi-segment ones do not.
 *
 * `misc.tools`: the original is `LDA $03E3` (`AD E3 03`).  That segment spans
 * flat $329..$4DB, so $3E3 falls INSIDE it as a flat address and the operand was
 * symbolised to a label there -- but in the object the segment is only $1B2
 * bytes, so $3E3 is not a reference into it at all.  The label sits $BA bytes
 * into its segment, so the reassembly emitted `AD BA 00`: a fixed address
 * silently became a different fixed address.
 *
 * Two address spaces, so two lookups.  An operand is OBJECT-space: it names a
 * location in this segment only when it is smaller than the segment, and the
 * flat address to look up is then seg_base + v.  A branch or jump target has
 * already been computed as a flat address by the caller and only needs the
 * flat bounds.  When seg_end is unset both fall back to the old behaviour, so
 * single-segment input is untouched. */

/* Ledger DSM-32.  The name of the segment an INTERSEG record points at.  Record
 * segment numbers are 1-based; `asmiigs` resolves the name back to a number
 * through the PROC label, so the emitted `&SEGREF` binds to the same segment. */
static const char *interseg_target_name(disasm_context_t *ctx, uint16_t seg_num) {
    if (!ctx || !ctx->omf) return NULL;
    if (seg_num == 0 || (size_t)seg_num > ctx->omf->segment_count) return NULL;
    const omf_segment_t *tgt = &ctx->omf->segments[seg_num - 1];
    /* Every segment has an emitted anchor: PROC for named segments (including
     * empty ones), and ANOP for the assembler's implicit ~MAIN. */
    const char *n = tgt->seg_name;
    return (n && n[0]) ? n : NULL;
}

static const struct extern_site *dsm156_extern_at_raw(const disasm_context_t *ctx,
                                                      uint32_t addr, int len);

static const char *segment_name_at(disasm_context_t *ctx, uint32_t addr) {
    if (!ctx || !ctx->omf || addr < ctx->base_address) return NULL;
    size_t off = addr - ctx->base_address;
    for (size_t i = 0; i < ctx->omf->segment_count; i++) {
        const omf_segment_t *seg = &ctx->omf->segments[i];
        if (off < seg->data_len) return interseg_target_name(ctx, (uint16_t)(i + 1));
        off -= seg->data_len;
    }
    return NULL;
}
/* Ledger DSM-72.  These two are the operand-side name lookups, and they were
 * outside DSM-59's suppression as well.  A name the second emit pass proved
 * undefined must not come back through an operand. */
static const disasm_context_t *g_dsm72_ctx;

static const char *dsm72_ok(const char *n) {
    if (n && g_dsm72_ctx && disasm_name_suppressed(g_dsm72_ctx, n)) return NULL;
    return n;
}

static const char *seg_local_flat(symbol_table_t *symbols, uint32_t flat,
                                  uint32_t seg_base, uint32_t seg_end) {
    if (!symbols) return NULL;
    if (seg_end > seg_base && (flat < seg_base || flat >= seg_end)) return NULL;
    return dsm72_ok(symtab_name_for_value(symbols, flat));
}

/* Ledger DSM-80.  `^Name` is only right when Name is a LABEL in the emitted
 * source.  An orphan equate (DSM-38) is `Name EQU $xxxx`, absolute to asmiigs,
 * and `^` of a constant assembles to 0 -- the bytes change and no record is
 * emitted either way, so `PrinterDrivers/IW` lost code identity to it.  The
 * orphan walk records which addresses the emitter lands on; without that
 * answer, decline. */
static bool dsm80_target_is_label(const disasm_context_t *ctx, uint32_t tflat) {
    if (!ctx || !ctx->landable || tflat >= ctx->data_size) return false;
    return ((ctx->landable[tflat / 8] >> (tflat % 8)) & 1) != 0;
}


/* Ledger DSM-33 R2 ABS sta/pea.  An orphan EQU (DSM-38) is absolute to
 * asmiigs, so `sta !orphan` / `pea orphan` reassembles with no cRELOC even
 * when the object relocated the site.  Spell a landable anchor plus delta
 * at the use site instead ? `!CompareStrings+$0029` keeps the reloc.
 * Forward EQU is intentionally not used. */
static const char *dsm33_landable_anchor(disasm_context_t *ctx,
                                         symbol_table_t *symbols,
                                         uint32_t tflat,
                                         uint32_t seg_base, uint32_t seg_end,
                                         uint32_t *aflat_out) {
    if (!ctx || !symbols || !ctx->landable || !aflat_out) return NULL;
    if (tflat > ctx->data_size) return NULL;

    uint32_t seg0 = 0, seg1 = (uint32_t)ctx->data_size;
    if (seg_end > seg_base && seg_base >= ctx->base_address) {
        seg0 = seg_base - ctx->base_address;
        seg1 = seg_end - ctx->base_address;
        if (seg1 > ctx->data_size) seg1 = (uint32_t)ctx->data_size;
    }
    /* Ledger DSM-136: the segment's own end is a target too (`ZPLabel`
     * after Selector's last byte, the source of a copy loop).  Walk from
     * the byte before it, so a label opening the NEXT segment never
     * anchors a reference into this one. */
    if (tflat < seg0 || tflat > seg1 || seg1 == seg0) return NULL;

    for (uint32_t flat = (tflat == seg1) ? tflat - 1 : tflat; ; flat--) {
        if (flat < seg0) break;
        if (dsm80_target_is_label(ctx, flat)) {
            const char *n = dsm72_ok(
                symtab_name_for_value(symbols, ctx->base_address + flat));
            if (n) {
                *aflat_out = flat;
                return n;
            }
        }
        if (flat == 0) break;
    }

    /* Every named OMF segment emits a PROC/ANOP anchor at its start. */
    const char *segname = segment_name_at(ctx, ctx->base_address + seg0);
    if (segname) {
        *aflat_out = seg0;
        return segname;
    }
    return NULL;
}

static bool dsm33_spell_anchor_delta(char *buf, size_t buf_size,
                                     disasm_context_t *ctx,
                                     symbol_table_t *symbols,
                                     uint32_t target, uint32_t operand,
                                     uint32_t seg_base, uint32_t seg_end,
                                     bool long_abs) {
    if (!ctx || !ctx->landable || !symbols) return false;
    /* ABS uses 16-bit bank-local; LONG ABS uses the low 24 bits as a flat
     * segment-local address (bank byte usually 0 for in-segment SMC). */
    uint32_t off = long_abs ? (target & 0xFFFFFFu) : (target & 0xFFFFu);
    uint32_t abs_t = (seg_end > seg_base) ? (seg_base + (off & 0xFFFFu))
                                          : (off & 0xFFFFu);
    if (abs_t < ctx->base_address) return false;
    uint32_t tflat = abs_t - ctx->base_address;

    /* A landable TARGET with a real name keeps that name (normal path).
     * Landable-but-unnamed happens on `pea Label-1` when the -1 byte sits
     * inside the prior instruction yet was marked landable: declining here
     * used to fall through to a literal and drop the cRELOC (DSM-33 R2
     * ABS:pea).  Only decline when a name actually wins.  DSM-136: not at
     * this segment's end, where the name is the NEXT segment's and no
     * caller may spell a reference into this one with it. */
    bool at_seg_end = seg_end > seg_base && seg_base >= ctx->base_address &&
                      abs_t == seg_end;
    if (!at_seg_end && dsm80_target_is_label(ctx, tflat)) {
        const char *self = dsm72_ok(
            symtab_name_for_value(symbols, ctx->base_address + tflat));
        if (self) return false;
    }

    /* `pea (Label-1)<<8` (Tool Locator Dispatch): the stored word is the
     * RTL return offset rotated into the high byte ($0075 -> $7500).  That
     * value is not a segment-local address, so the ordinary anchor walk
     * declines; recognise the rotate when (val>>8)+1 names a landable
     * site in this segment. */
    if (!long_abs) {
        uint32_t spun = (operand & 0xFFFF) >> 8; /* Label-1 candidate */
        uint32_t seg0 = 0, seg1 = (uint32_t)ctx->data_size;
        if (seg_end > seg_base && seg_base >= ctx->base_address) {
            seg0 = seg_base - ctx->base_address;
            seg1 = seg_end - ctx->base_address;
            if (seg1 > ctx->data_size) seg1 = (uint32_t)ctx->data_size;
        }
        if (spun < 0xFFFFu && (uint32_t)(seg0 + spun + 1) < seg1 &&
            ((operand & 0xFFFF) == ((spun << 8) & 0xFFFF)) &&
            dsm80_target_is_label(ctx, seg0 + spun + 1)) {
            const char *plus1 = dsm72_ok(
                symtab_name_for_value(symbols,
                                      ctx->base_address + seg0 + spun + 1));
            if (plus1) {
                snprintf(buf, buf_size, "%s-1<<8", plus1);
                return true;
            }
        }
    }

    uint32_t aflat = 0;
    const char *anchor = dsm33_landable_anchor(ctx, symbols, tflat,
                                               seg_base, seg_end, &aflat);
    /* $8000 is the `pea Label+$80000000>>16` bank-flag word (WindMgr,
     * dsm33_spell_pea_bankflag, which the caller tries next); leave it. */
    if (!anchor && !long_abs && (operand & 0xFF) == 0 &&
        (operand & 0xFFFF) != 0x8000) {
        /* GSOS61-39: an ENTRY is file-scope, so the object no longer names
         * `AnRTL` and the rotate recogniser above found no symbol for
         * (val>>8)+1.  The record still says the operand is a relocated
         * word; the plain anchor walk declined because the rotated value is
         * outside the segment.  When (val>>8)+1 is inside the segment, spell
         * the rotate against its nearest anchor so the cRELOC survives:
         * `Anchor+$delta-1<<8` assembles to the same relocated value. */
        uint32_t spun = (operand & 0xFFFF) >> 8;
        uint32_t seg0 = 0, seg1 = (uint32_t)ctx->data_size;
        if (seg_end > seg_base && seg_base >= ctx->base_address) {
            seg0 = seg_base - ctx->base_address;
            seg1 = seg_end - ctx->base_address;
            if (seg1 > ctx->data_size) seg1 = (uint32_t)ctx->data_size;
        }
        uint32_t t1 = seg0 + spun + 1;
        uint32_t a1 = 0;
        if (spun != 0 && t1 < seg1) {
            const char *an = dsm33_landable_anchor(ctx, symbols, t1,
                                                   seg_base, seg_end, &a1);
            if (an && t1 >= a1) {
                snprintf(buf, buf_size, "%s+$%04X-1<<8", an,
                         (unsigned)(t1 - a1));
                return true;
            }
        }
    }
    if (!anchor || tflat < aflat) return false;
    uint32_t delta = tflat - aflat;    if (long_abs) {
        snprintf(buf, buf_size, ">%s+$%04X", anchor, (unsigned)delta);
    } else if ((operand & 0xFFFF) <= 0xFF) {
        snprintf(buf, buf_size, "!%s+$%04X", anchor, (unsigned)delta);
    } else {
        snprintf(buf, buf_size, "%s+$%04X", anchor, (unsigned)delta);
    }
    return true;
}

/* Ledger DSM-33.  Bank-word orphan / unnamed target: `^EQU` assembles to 0
 * (DSM-80), and a literal drops the shift=-16 cRELOC (IW CompleteWrite>>16,
 * QDAux seedfill #^Label).  Spell landable `anchor+$delta>>16` — asmiigs
 * emits bank-byte cRELOC for that form (mirrors bare `Sym>>16`). */
static bool dsm33_spell_bankword_anchor(char *buf, size_t buf_size,
                                        disasm_context_t *ctx,
                                        symbol_table_t *symbols,
                                        uint32_t tflat,
                                        uint32_t seg_base, uint32_t seg_end,
                                        const char *prefix) {
    if (!prefix) prefix = "";
    /* Prefer a landable name EXACTLY at the target.  asmiigs relocates bare
     * `^Sym` / `Sym>>16` by default; `Sym+$delta>>16` needs
     * ROSETTA_RELOC_ORG_OFFSET (off) and would drop the shift=-16 cRELOC. */
    if (dsm80_target_is_label(ctx, tflat)) {
        const char *exact = dsm72_ok(
            symtab_name_for_value(symbols, ctx->base_address + tflat));
        if (exact) {
            /* `#` prefix => immediate bank word; else PEA/ABS uses ^Sym. */
            if (prefix[0] == '#')
                snprintf(buf, buf_size, "#^%s", exact);
            else
                snprintf(buf, buf_size, "^%s", exact);
            return true;
        }
    }
    uint32_t aflat = 0;
    const char *anchor = dsm33_landable_anchor(ctx, symbols, tflat,
                                               seg_base, seg_end, &aflat);
    if (!anchor || tflat < aflat) return false;
    uint32_t delta = tflat - aflat;
    if (delta == 0) {
        if (prefix[0] == '#')
            snprintf(buf, buf_size, "#^%s", anchor);
        else
            snprintf(buf, buf_size, "^%s", anchor);
        return true;
    }
    /* Ledger ASM-66: asmiigs reads `^E` as the bank of all of E, with the
     * full offset in a shift=-16 record, so `^anchor+$delta` is that
     * record. Before ASM-66 it relocated (^anchor)+delta unshifted. */
    snprintf(buf, buf_size, "%s^%s+$%04X", prefix[0] == '#' ? "#" : "",
             anchor, (unsigned)delta);
    return true;
}

/* Ledger ASM-66.  A shift=-8 or shift=+8 record starting at this field --
 * `pea AnRTL-1>>8` / `pea AnRTL-1<<8` (an RTL frame), `pea fst_count>>8`
 * (a data bank), `lda #>Label`.  The target is named exactly or as
 * `anchor+$delta`.  The spelling must reproduce the field as well as the
 * record: `#>E` stores E>>8 and `E>>8` / `E<<8` store E itself, so the
 * field decides which; any other content declines.  An absolute operand
 * carries `!` so a small field keeps its width. */
static bool dsm66_spell_selector(char *buf, size_t buf_size,
                                 disasm_context_t *ctx,
                                 symbol_table_t *symbols,
                                 const struct intraseg_site *sel,
                                 uint32_t operand, bool immediate,
                                 uint32_t seg_base, uint32_t seg_end) {
    if (!sel || !symbols || (sel->shift != -8 && sel->shift != 8)) return false;
    char core[300];
    const char *exact = dsm80_target_is_label(ctx, sel->tflat)
        ? dsm72_ok(symtab_name_for_value(symbols, ctx->base_address + sel->tflat))
        : NULL;
    if (exact) {
        snprintf(core, sizeof(core), "%s", exact);
    } else {
        uint32_t aflat = 0;
        const char *anchor = dsm33_landable_anchor(ctx, symbols, sel->tflat,
                                                   seg_base, seg_end, &aflat);
        if (!anchor || sel->tflat < aflat) return false;
        if (sel->tflat == aflat)
            snprintf(core, sizeof(core), "%s", anchor);
        else
            snprintf(core, sizeof(core), "%s+$%04X", anchor,
                     (unsigned)(sel->tflat - aflat));
    }
    uint32_t field = operand & 0xFFFF;
    if (field == (site_stored(sel) & 0xFFFF)) {
        snprintf(buf, buf_size, "%s%s%s", immediate ? "#" : "!", core,
                 sel->shift < 0 ? ">>8" : "<<8");
        return true;
    }
    if (immediate && sel->shift < 0 && field == ((site_stored(sel) >> 8) & 0xFFFF)) {
        snprintf(buf, buf_size, "#>%s", core);
        return true;
    }
    return false;
}

/* Ledger DSM-123.  The same record in a data field: `DW AnRTL-1<<8` (asmiigs
 * writes the shift=+8 cRELOC for it, like `pea`'s).  A two-byte field at
 * `addr` holding `stored`; the spelling has no `!`. */
bool disasm_spell_selector_field(disasm_context_t *ctx, symbol_table_t *symbols,
                                 uint32_t addr, uint32_t stored,
                                 char *buf, size_t buf_size) {
    if (!ctx || !symbols || !buf || buf_size == 0) return false;
    const struct intraseg_site *sel = disasm_selector_at(ctx, addr, 2);
    if (!sel || sel->tflat >= ctx->data_size) return false;
    uint32_t seg_base = ctx->base_address + disasm_flat_seg_base(ctx, sel->tflat);
    uint32_t seg_end = ctx->base_address + disasm_flat_seg_end(ctx, sel->tflat);
    char tmp[320];
    if (!dsm66_spell_selector(tmp, sizeof(tmp), ctx, symbols, sel, stored,
                              false, seg_base, seg_end))
        return false;
    snprintf(buf, buf_size, "%s", tmp[0] == '!' ? tmp + 1 : tmp);
    return true;
}

/* Ledger DSM-105.  An 8-bit immediate holding one byte of an address:
 * `ldx #<Str / ldy #>Str` (NetBoot cons.macros WriteStr), a size-1 cRELOC
 * with shift 0 (low byte) or shift -8 (high byte).  The site tables keep
 * shift 0 only from size 2 up and shift -8 only at size 2, so these always
 * fell to a literal and both records were lost.  The record must START at
 * the operand with size 1, and its byte must be the operand's; the target is
 * named exactly or as a landable anchor plus delta (asmiigs records the whole
 * address for `#<anchor+$delta`, as for `#<Label`). */
static bool dsm105_spell_byte_window(char *buf, size_t buf_size,
                                     disasm_context_t *ctx,
                                     symbol_table_t *symbols, uint32_t addr,
                                     uint32_t operand) {
    if (!ctx || !ctx->omf || !symbols || addr + 1 < ctx->base_address)
        return false;
    uint32_t f = addr + 1 - ctx->base_address;
    size_t sb = 0;
    for (size_t s = 0; s < ctx->omf->segment_count; s++) {
        const omf_segment_t *seg = &ctx->omf->segments[s];
        if (seg->data_len == 0) continue;
        if (f >= sb && f < sb + seg->data_len) {
            for (size_t r = 0; r < seg->reloc_count; r++) {
                const omf_reloc_t *rc = &seg->relocs[r];
                int8_t sh = (int8_t)rc->shift;
                if (rc->offset != f - sb || rc->size != 1 || (sh != 0 && sh != -8))
                    continue;
                uint32_t byte = sh == 0 ? (rc->value & 0xFF) : ((rc->value >> 8) & 0xFF);
                /* Ledger DSM-131.  In an ORG'd segment the field holds the
                 * byte of the loaded address, ORG + value (MliSrc PROCONE,
                 * ORG $2000: `ldy #>msg` stores $23 for value $032A). */
                uint32_t lv = seg->org + rc->value;
                uint32_t lbyte = sh == 0 ? (lv & 0xFF) : ((lv >> 8) & 0xFF);
                if (byte != (operand & 0xFF) && !(seg->org && lbyte == (operand & 0xFF)))
                    return false;
                uint32_t tflat = (uint32_t)sb + rc->value;
                char core[300];
                const char *exact = dsm80_target_is_label(ctx, tflat)
                    ? dsm72_ok(symtab_name_for_value(symbols, ctx->base_address + tflat))
                    : NULL;
                if (exact) {
                    snprintf(core, sizeof(core), "%s", exact);
                } else if (!disasm_spell_field_anchor(ctx, symbols, tflat, false,
                                                      core, sizeof(core))) {
                    return false;
                }
                snprintf(buf, buf_size, "#%c%s", sh == 0 ? '<' : '>', core);
                return true;
            }
            return false;
        }
        sb += seg->data_len;
    }
    return false;
}

/* Exported for output.c dsm51: spell a size=2/3 data field as relocatable
 * anchor+$delta (shift 0; DW or ADR) or size=2 bankword via
 * anchor+$delta>>16. */
bool disasm_spell_field_anchor(disasm_context_t *ctx, symbol_table_t *symbols,
                               uint32_t tflat, bool bankword,
                               char *buf, size_t buf_size) {
    if (!ctx || !symbols || !buf || buf_size == 0) return false;
    uint32_t seg0 = disasm_flat_seg_base(ctx, tflat);
    uint32_t seg1 = disasm_flat_seg_end(ctx, tflat);
    uint32_t seg_base = ctx->base_address + seg0;
    uint32_t seg_end = ctx->base_address + seg1;
    if (bankword)
        return dsm33_spell_bankword_anchor(buf, buf_size, ctx, symbols,
                                           tflat, seg_base, seg_end, "");
    uint32_t aflat = 0;
    const char *anchor = dsm33_landable_anchor(ctx, symbols, tflat,
                                               seg_base, seg_end, &aflat);
    if (!anchor || tflat < aflat) return false;
    uint32_t delta = tflat - aflat;
    if (delta == 0)
        snprintf(buf, buf_size, "%s", anchor);
    else
        snprintf(buf, buf_size, "%s+$%04X", anchor, (unsigned)delta);
    return true;
}


/* Ledger DSM-78.  May the operand of the instruction at `addr` (total length
 * `len`) be given a NAME?  On OMF input the answer is the object's: a record
 * must START at the operand with exactly its size -- DSM-67's rule for data,
 * applied to code.  "Some byte of it is covered" was the old test, and a
 * record starting INSIDE a mis-decoded operand made the invented instruction
 * eligible for an invented reference while the real record stayed lost
 * (`misc.tools` seg 18: `$FF 09 00 00` read as `sbc >...,X` over a record at
 * $19).  It also treated an OMF with ZERO records as "no evidence" and named
 * every operand in it (`cursor.patch`).  A raw binary carries no records at
 * all, and there the old rule stands: silence is ignorance, not evidence. */
/* Ledger ASM-61, deasmiigs half.  The target offset of an INTERSEG record is
 * 32 bits wide, and since the writer stopped truncating it (ASM-61) a record
 * can carry `$FFFFFFF8` -- `lda >staticRAM-8,X` in ControlMgr's SetIconFont.
 * Every `&SEGREF` printer here masked it to 16 bits, which re-created the
 * exact +65528 reference the assembler had just stopped writing, and for a
 * three-byte operand changed the bytes as well.  One spelling for all of them:
 * four hex digits when the offset fits, eight when it does not.  The assembler
 * folds the value into the field at the operand's width either way. */
static const char *dsm_segref_off(uint32_t toff) {
    static char ring[4][16];
    static unsigned slot = 0;
    char *b = ring[slot++ & 3u];
    if (toff > 0xFFFFu) snprintf(b, sizeof(ring[0]), "$%08X", (unsigned)toff);
    else                snprintf(b, sizeof(ring[0]), "$%04X", (unsigned)toff);
    return b;
}

/* Ledger DSM-99.  A relocated `(abs,X)` or `(abs)` operand whose target is
 * not an instruction boundary: Apple's LW driver dispatches with
 * `jmp (Action-2,x)`, and Action-2 is inside the jmp's own operand.  The
 * target gets an orphan equate (DSM-38), which is absolute to asmiigs, so
 * the reassembled jmp carried no record.  AM_ABSOLUTE_X already spells such
 * a target as a landable anchor plus delta (DSM-33); the indirect modes now
 * do the same, only when a cRELOC record STARTS at the operand and carries
 * exactly its value.  `dsm33_spell_anchor_delta` declines a target that is
 * itself a named label, which keeps the ordinary name below. */
static bool dsm99_indirect_anchor(char *buf, size_t buf_size,
                                  disasm_context_t *ctx,
                                  symbol_table_t *symbols, uint32_t addr,
                                  uint32_t operand, uint32_t seg_base,
                                  uint32_t seg_end, const char *suffix) {
    if (!symbols) return false;
    const struct intraseg_site *ls = disasm_intraseg_at(ctx, addr + 1, 2);
    if (!ls || (site_stored(ls) & 0xFFFF) != (operand & 0xFFFF)) return false;
    char inner[256];
    if (!dsm33_spell_anchor_delta(inner, sizeof(inner), ctx, symbols,
                                  operand & 0xFFFF, operand, seg_base,
                                  seg_end, false)) {
        /* Ledger DSM-137.  A target BEFORE the segment: ExpressLoad's
         * `jsr (opcode_handlers-$1C4,x)` subtracts the base of the opcodes
         * ($E2*2) from a table near its segment's start, and the record's
         * value is $FFFFFEDB.  No label lies there, so the anchor walk
         * declines and the literal lost the record.  The segment's own name
         * minus the distance reassembles to the same RELOC. */
        const char *sn = (seg_end > seg_base) ? segment_name_at(ctx, seg_base)
                                              : NULL;
        if (!sn || ls->val < 0xFFFF0000u) return false;
        snprintf(buf, buf_size, "(%s-$%X%s)", sn,
                 (unsigned)(0u - ls->val), suffix);
        return true;
    }
    /* The indirect forms are absolute already; MPW's `!` force is not
     * valid inside the parentheses. */
    snprintf(buf, buf_size, "(%s%s)", inner[0] == '!' ? inner + 1 : inner,
             suffix);
    return true;
}

static bool operand_may_be_named(disasm_context_t *ctx, uint32_t addr, int len) {
    if (!ctx || !ctx->omf) return !operand_is_constant(ctx, addr, len);
    return disasm_intraseg_at(ctx, addr + 1, len - 1) != NULL ||
           disasm_interseg_at(ctx, addr + 1, len - 1) != NULL ||
           disasm_bankword_at(ctx, addr + 1, len - 1) != NULL;
}

/* Ledger DSM-110.  The low word of a flagged proc pointer -- `pea
 * |hook+$80000000`, the half after `pea hook+$80000000>>16` (ASM-66).  The
 * record's value carries bit 31 and the field only the low word, so the name
 * alone reassembled to the same bytes and a value without the flag.  When the
 * record starting at the operand has bit 31 and its low word is the operand,
 * the spelling gets `+$80000000` and a forced absolute width (the value no
 * longer fits sixteen bits, and `lda` would take the long form). */
static void dsm110_flag_low_word(char *buf, size_t buf_size,
                                 disasm_context_t *ctx, uint32_t addr,
                                 uint32_t operand) {
    const struct intraseg_site *s = disasm_intraseg_at(ctx, addr + 1, 2);
    if (!s || !(s->val & 0x80000000u) ||
        (site_stored(s) & 0xFFFFu) != (operand & 0xFFFFu) ||
        strstr(buf, "$80000000"))
        return;
    char tmp[300];
    snprintf(tmp, sizeof(tmp), "!%s+$80000000", buf[0] == '!' ? buf + 1 : buf);
    snprintf(buf, buf_size, "%s", tmp);
}

/* Ledger DSM-108.  The value to look an operand up by.  In an ORG'd segment
 * the field holds ORG + offset; when a same-segment record starts at the
 * field and stores exactly that, the lookup value is the record's offset. */
static uint32_t dsm108_seg_rel(disasm_context_t *ctx, uint32_t addr, int fw,
                               uint32_t v) {
    const struct intraseg_site *s = ctx ? disasm_intraseg_at(ctx, addr + 1, fw)
                                        : NULL;
    uint32_t mask = fw >= 3 ? 0xFFFFFFu : 0xFFFFu;
    if (s && s->org && (v & mask) == (site_stored(s) & mask))
        return s->val & mask;
    return v;
}

static const char *seg_local_operand(symbol_table_t *symbols, uint32_t v,
                                     uint32_t seg_base, uint32_t seg_end) {
    if (!symbols) return NULL;
    if (seg_end > seg_base) {
        if (v >= seg_end - seg_base) return NULL;   /* not into this segment */
        return dsm72_ok(symtab_name_for_value(symbols, seg_base + v));
    }
    return dsm72_ok(symtab_name_for_value(symbols, v));
}

static bool operand_may_be_named(disasm_context_t *ctx, uint32_t addr, int len);

/* Ledger DSM-116.  The operand of `(abs)` or `[abs]`, bracketed by `open`/
 * `close`: an INTERSEG record as `&SEGREF(seg,off)` (DSM-33's `(abs,X)`
 * rule), a cRELOC to a non-boundary as DSM-99's anchor plus delta, else a
 * local label when the operand may be named (DSM-77, DSM-78).  False: the
 * caller prints the literal. */
static bool dsm116_indirect_operand(char *buf, size_t buf_size,
                                    disasm_context_t *ctx,
                                    symbol_table_t *symbols, uint32_t addr,
                                    uint32_t operand, uint32_t seg_base,
                                    uint32_t seg_end, char open, char close) {
    const struct interseg_site *isite = disasm_interseg_at(ctx, addr + 1, 2);
    const char *sn = isite ? interseg_target_name(ctx, isite->seg) : NULL;
    if (sn && ((operand & 0xFFFF) == (isite->toff & 0xFFFF) ||
               disasm_interseg_field_linked(ctx, isite, operand, 2)) &&
        (isite->shift == 0 || isite->shift == -16)) {
        snprintf(buf, buf_size, "%c%s(%s,%s)%c", open,
                 isite->shift == 0 ? "&SEGREF" : "^&SEGREF", sn,
                 dsm_segref_off(isite->toff), close);
        return true;
    }
    if (dsm99_indirect_anchor(buf, buf_size, ctx, symbols, addr, operand,
                              seg_base, seg_end, "")) {
        size_t n = strlen(buf);
        if (n >= 2) { buf[0] = open; buf[n - 1] = close; }
        return true;
    }
    if (symbols && !isite && operand_may_be_named(ctx, addr, 3)) {
        const char *isym = seg_local_operand(
            symbols, dsm108_seg_rel(ctx, addr, 2, operand & 0xFFFF),
            seg_base, seg_end);
        if (isym) {
            snprintf(buf, buf_size, "%c%s%c", open, isym, close);
            return true;
        }
    }
    return false;
}


/* Ledger ASM-66 / ASM-67.  The bank word of a proc pointer with its flag
 * bit -- `pea Label+$80000000>>16` (WindMgr, the printer drivers) and
 * `lda #^(cfEventHook+$80000000)` (fm): the record's value is
 * Label+$80000000, outside the segment, so it is named by its low 31 bits.
 * `prefix` is "" for an address operand and "#" for an immediate. */
static bool dsm66_spell_flag_bankword(char *buf, size_t buf_size,
                                      const disasm_context_t *ctx,
                                      symbol_table_t *symbols,
                                      const struct intraseg_site *bw,
                                      uint32_t operand, uint32_t seg_base,
                                      uint32_t seg_end, const char *prefix) {
    if (!bw || !(bw->val & 0x80000000u) || !symbols ||
        (operand & 0xFFFFu) != (site_stored(bw) & 0xFFFFu) ||
        seg_end <= seg_base || seg_base < ctx->base_address)
        return false;
    uint32_t t = bw->val & 0x7FFFFFFFu;
    if (t >= seg_end - seg_base) return false;
    uint32_t tflat = (seg_base - ctx->base_address) + t;
    const char *fn = seg_local_operand(symbols, t, seg_base, seg_end);
    if (fn && dsm80_target_is_label(ctx, tflat)) {
        snprintf(buf, buf_size, "%s%s+$80000000>>16", prefix, fn);
        return true;
    }
    /* Ledger DSM-110: an unnamed target as a landable anchor plus delta,
     * as the low word and every other record speller already do.  It fell
     * to a literal and lost the record. */
    uint32_t aflat = 0;
    const char *anchor = dsm33_landable_anchor((disasm_context_t *)ctx, symbols,
                                               tflat, seg_base, seg_end, &aflat);
    if (!anchor || tflat < aflat) return false;
    if (tflat == aflat)
        snprintf(buf, buf_size, "%s%s+$80000000>>16", prefix, anchor);
    else
        snprintf(buf, buf_size, "%s%s+$%04X+$80000000>>16", prefix, anchor,
                 (unsigned)(tflat - aflat));
    return true;
}

/* A validated bound observation also checked this source's relocated bytes.
 * Load files may store an already relocated word rather than the unshifted
 * record addend. At an observed instruction start the exact operand record
 * remains authoritative when reconstructing the relocatable expression. */
static bool operand_is_observed(const disasm_context_t *ctx,uint32_t addr) {
    return ctx && ctx->coverage_modes && addr>=ctx->base_address &&
        addr-ctx->base_address<ctx->data_size && ctx->coverage_modes[addr-ctx->base_address];
}


/* DSM-33 SUPER residual (WindMgr NewCalls): `pea Label+$80000000>>16`
 * followed by `pea |Label+$80000000`.  Stored word is $8000 (bank 0 +
 * bit31 flag); SUPER type-0 RELOC marks the site.  A literal `$8000`
 * drops the reloc.  Look ahead one PEA: if its absolute operand names
 * landable L and (L+$80000000)>>16 equals this word, spell the Apple
 * idiom so asmiigs emits SUPER R2 again. */
static bool dsm33_spell_pea_bankflag(char *buf, size_t buf_size,
                                     disasm_context_t *ctx,
                                     symbol_table_t *symbols,
                                     uint32_t addr, uint32_t operand,
                                     uint32_t seg_base, uint32_t seg_end) {
    if (!ctx || !ctx->data || !symbols || !buf || buf_size == 0) return false;
    if (addr < ctx->base_address) return false;
    uint32_t flat = addr - ctx->base_address;
    if (!deasm_has_bytes(flat, 6, ctx->data_size)) return false;   /* EXT-04 */
    if (ctx->data[flat] != 0xF4) return false;          /* this PEA */
    if (ctx->data[flat + 3] != 0xF4) return false;      /* next PEA */
    uint32_t next_op = (uint32_t)ctx->data[flat + 4] |
                      ((uint32_t)ctx->data[flat + 5] << 8);
    /* Next PEA low word should be the label offset (possibly with
     * $80000000 already folded into a bank-tagged long form's low 16). */
    const char *nm = seg_local_operand(symbols, next_op, seg_base, seg_end);
    if (!nm) return false;
    uint32_t tflat = next_op; /* object-space offset in this segment */
    if (seg_end > seg_base) {
        /* next_op is segment-relative already when within seg span */
        if (next_op >= (seg_end - seg_base)) return false;
        tflat = (seg_base - ctx->base_address) + next_op;
    }
    if (!dsm80_target_is_label(ctx, tflat)) return false;
    uint32_t bankflag = (uint32_t)((next_op + 0x80000000u) >> 16);
    if ((operand & 0xFFFFu) != (bankflag & 0xFFFFu)) return false;
    snprintf(buf, buf_size, "%s+$80000000>>16", nm);
    return true;
}


/* DSM-33 SUPER residual (WindMgr DoModalWindow): `ldx #End-Start-2`
 * before `cmp >Start,X` word-table scan.  SUPER R2 on the immediate;
 * literal `#imm` drops it.  End = Start+imm+2 must be landable. */
static bool dsm33_spell_imm_table_diff(char *buf, size_t buf_size,
                                       disasm_context_t *ctx,
                                       symbol_table_t *symbols,
                                       uint32_t addr, uint32_t operand,
                                       uint32_t seg_base, uint32_t seg_end) {
    if (!ctx || !ctx->data || !symbols || !buf || buf_size == 0) return false;
    if (addr < ctx->base_address) return false;
    uint32_t imm = operand & 0xFFFF;
    /* Word-table scans use even counts; keep the gate tight. */
    if (imm > 0x40 || (imm & 1u)) return false;
    uint32_t flat = addr - ctx->base_address;
    if (!deasm_has_bytes(flat, 7, ctx->data_size)) return false;   /* EXT-04 */
    /* ldx/ldy/lda #imm16 is 3 bytes; next must be LONG abs,X (DF/BF/FF/...) */
    uint8_t nop = ctx->data[flat + 3];
    if (!(nop == 0xDF || nop == 0xBF || nop == 0xFF || nop == 0xCF ||
          nop == 0xEF || nop == 0xAF))
        return false;
    uint32_t start = (uint32_t)ctx->data[flat + 4] |
                     ((uint32_t)ctx->data[flat + 5] << 8) |
                     ((uint32_t)ctx->data[flat + 6] << 16);
    start &= 0xFFFF; /* segment-relative low word of LONG abs */
    const char *sn = seg_local_operand(symbols, start, seg_base, seg_end);
    if (!sn) return false;
    uint32_t sflat = start;
    if (seg_end > seg_base) {
        if (start >= (seg_end - seg_base)) return false;
        sflat = (seg_base - ctx->base_address) + start;
    }
    if (!dsm80_target_is_label(ctx, sflat)) return false;
    uint32_t end_off = start + imm + 2;
    if (seg_end > seg_base && end_off >= (seg_end - seg_base)) return false;
    uint32_t eflat = sflat + imm + 2;
    if (!dsm80_target_is_label(ctx, eflat) &&
        !(ctx->landable && eflat < ctx->data_size &&
          ((ctx->landable[eflat / 8] >> (eflat % 8)) & 1))) {
        /* Prefer a named end; allow landable-only with invented name skip. */
        return false;
    }
    const char *en = seg_local_operand(symbols, end_off, seg_base, seg_end);
    if (!en) return false;
    /* Global End-Start-2: asmiigs now SUPER-packs IMM symdiff (codegen
     * is_symdiff size=2). Prefer that over @-local rewrite so call-target
     * end labels (IncResultBy4_3) stay global for jsr. */
    snprintf(buf, buf_size, "#%s-%s-2", en, sn);
    return true;
}

/* DSM-33 residual (MediaCtl/PrintMgr ReadSetupFile): asmiigs now emits a
 * size=2 cRELOC for global IMM symdiff (`cmp #EndSetupFileInfo-SetupFileInfo`)
 * even when net reloc folds to a length.  The record's `val` is that length,
 * not an address — label-at-val fails.  Find OMF GLOBAL pair End-Start in any
 * segment with End.value-Start.value == imm and spell `#End-Start`. */
static void dsm33_force_landable(disasm_context_t *ctx, uint32_t tflat) {
    if (!ctx || tflat >= ctx->data_size) return;
    if (!ctx->landable_fix)
        ctx->landable_fix = (uint8_t *)calloc((ctx->data_size + 7) / 8, 1);
    if (ctx->landable_fix)
        ctx->landable_fix[tflat / 8] |= (uint8_t)(1u << (tflat % 8));
    if (ctx->landable)
        ctx->landable[tflat / 8] |= (uint8_t)(1u << (tflat % 8));
}

/* DSM-33 SUPER residual (tl_startstop / Scrap): local #End-Start /
 * #End-Start-N where End/Start are landable (not only OMF GLOBALs).
 * Scrap ldx #displayTableEnd-displayTable-4 and
 * cmp #actionEnd-actionTable keep SUPER R2 only as differences.
 * Prefer a Start referenced by a nearby following abs/idx/ind operand. */
static bool dsm33_spell_imm_symdiff_local(char *buf, size_t buf_size,
                                         disasm_context_t *ctx,
                                         symbol_table_t *symbols,
                                         uint32_t addr, uint32_t operand,
                                         uint32_t seg_base, uint32_t seg_end) {
    if (!ctx || !ctx->data || !symbols || !buf || buf_size == 0) return false;
    if (addr < ctx->base_address) return false;
    uint32_t imm = operand & 0xFFFF;
    if (imm == 0 || imm > 0x4000) return false;
    uint32_t flat = addr - ctx->base_address;
    uint32_t seg0 = 0, seglen = (uint32_t)ctx->data_size;
    if (seg_end > seg_base && seg_base >= ctx->base_address) {
        seg0 = seg_base - ctx->base_address;
        seglen = seg_end - seg_base;
    }

    uint32_t starts[12];
    size_t nstarts = 0;
    for (uint32_t at = flat + 3;
         at + 3 <= ctx->data_size && at < flat + 24 && nstarts < 12; at++) {
        const struct intraseg_site *ref =
            disasm_intraseg_at(ctx, ctx->base_address + at + 1, 2);
        if (!ref) continue;
        uint32_t start = ref->val & 0xFFFF;
        if (start == 0 || start >= seglen) continue; /* not PROC/seg base */
        uint32_t sflat = seg0 + start;
        if (!dsm80_target_is_label(ctx, sflat)) continue;
        bool dup = false;
        for (size_t k = 0; k < nstarts; k++)
            if (starts[k] == start) { dup = true; break; }
        if (!dup) starts[nstarts++] = start;
    }

    for (size_t si = 0; si < nstarts; si++) {
        uint32_t start = starts[si];
        const char *sn = seg_local_operand(symbols, start, seg_base, seg_end);
        if (!sn || dsm72_ok(sn) == NULL) continue;
        for (unsigned bias = 0; bias <= 4; bias += 2) {
            uint32_t end_off = start + imm + bias;
            if (end_off >= seglen) continue;
            uint32_t eflat = seg0 + end_off;
            const char *en = seg_local_operand(symbols, end_off, seg_base, seg_end);
            if (!en || dsm72_ok(en) == NULL) continue;
                        bool end_ok = dsm80_target_is_label(ctx, eflat) ||
                (ctx->landable_fix && eflat < ctx->data_size &&
                 ((ctx->landable_fix[eflat / 8] >> (eflat % 8)) & 1));
            if (!end_ok) continue;

if (bias == 0)
                snprintf(buf, buf_size, "#%s-%s", en, sn);
            else
                snprintf(buf, buf_size, "#%s-%s-%u", en, sn, bias);
            return true;
        }
    }
    return false;
}

static bool dsm33_spell_imm_symdiff_globals(char *buf, size_t buf_size,
                                            disasm_context_t *ctx,
                                            uint32_t operand) {
    if (!buf || buf_size == 0 || !ctx || !ctx->omf) return false;
    uint32_t imm = operand & 0xFFFF;
    if (imm == 0 || imm > 0x4000) return false;
    const char *best_s = NULL, *best_e = NULL;
    uint32_t best_sflat = 0, best_eflat = 0;
    int best_score = -1;
    bool best_end_at_seg_end = false;
    size_t seg_base = 0;
    for (size_t s = 0; s < ctx->omf->segment_count; s++) {
        const omf_segment_t *seg = &ctx->omf->segments[s];
        if (seg->data_len == 0) { seg_base += seg->data_len; continue; }
        for (size_t i = 0; i < seg->symbol_count; i++) {
            const omf_symbol_t *a = &seg->symbols[i];
            if (!a->exported || !a->name[0] || a->value == 0) continue;
            /* Exported End at Start+imm (MediaCtl/PrintMgr). */
            for (size_t j = 0; j < seg->symbol_count; j++) {
                if (i == j) continue;
                const omf_symbol_t *b = &seg->symbols[j];
                if (!b->exported || !b->name[0]) continue;
                if (b->value < a->value) continue;
                if ((uint32_t)(b->value - a->value) != imm) continue;
                int score = 0;
                if (b->name[0] == 'E' && b->name[1] == 'n' && b->name[2] == 'd')
                    score += 3;
                if (strstr(a->name, "Start") || strstr(a->name, "Info") ||
                    strstr(a->name, "File") || strstr(a->name, "Setup"))
                    score += 1;
                if (strstr(b->name, "End"))
                    score += 1;
                if (score > best_score) {
                    best_score = score;
                    best_s = a->name;
                    best_e = b->name;
                    best_sflat = (uint32_t)(seg_base + a->value);
                    best_eflat = (uint32_t)(seg_base + b->value);
                    best_end_at_seg_end = ((size_t)b->value == seg->data_len);
                }
            }
        }
        seg_base += seg->data_len;
    }
    if (!best_s || !best_e || best_score < 0) return false;
    dsm33_force_landable(ctx, best_sflat);
    dsm33_force_landable(ctx, best_eflat);
    const char *sn = NULL, *en = NULL;
    if (ctx->symbols) {
        sn = symtab_name_for_value(ctx->symbols, ctx->base_address + best_sflat);
        en = symtab_name_for_value(ctx->symbols, ctx->base_address + best_eflat);
    }
    if (!sn) sn = best_s;
    /* Mid-segment duplicate (MediaCtl CP2Addr/EndSetupFileInfo): use the
     * emitted name.  End-of-segment marker (PrintMgr): keep OMF End* — the
     * emitter flushes it before ENDP because it collides with the next PROC. */
    if (best_end_at_seg_end)
        en = best_e;
    else if (!en)
        en = best_e;
    if (dsm72_ok(sn) == NULL || dsm72_ok(en) == NULL) return false;
    snprintf(buf, buf_size, "#%s-%s", en, sn);
    return true;
}

static void format_operand(char *buf, size_t buf_size,
                           addr_mode_t mode, uint32_t operand, uint32_t addr,
                           symbol_table_t *symbols, bool uppercase,
                           bool e32_flag, const user_symbol_db_t *user_symbols,
                           bool is_write, bool m_flag, bool x_flag,
                           uint32_t seg_base, uint32_t seg_end,
                           disasm_context_t *ctx,
                           mnemonic_t mnemonic) {
    uint32_t target = 0;

    /* Opus 5.6 audit (v3.0.1): a raw binary is not an OMF segment.  Its
     * operands are absolute addresses, but the emitter passed the whole image
     * as one segment range [base, base+size), so an operand below the load
     * address was read as a segment OFFSET: 'sta $0400' in a program loaded
     * at $6000 was named after whatever sat at $6400 and reassembled to the
     * wrong bytes.  With no range, names are looked up at the operand's own
     * address. */
    if (!ctx || !ctx->omf) {
        seg_base = 0;
        seg_end = 0;
    }
    char hw_name_buf[32];  /* Buffer for enhanced hardware symbol lookup */
    bool equate_mode = (ctx && ctx->options.emit_equates);

    /* Ledger DSM-94.  The object says this field is a reference to a symbol
     * it imports, and stores only a placeholder.  Name it, in the form that
     * assembles back to the same record: the width is forced where the mode
     * leaves a choice, `^`/`>` carry the record's shift, and a branch carries
     * its RELEXPR.  Before this every one was the placeholder -- `jsl
     * >$000000` -- and the reassembly lost the import with exit 0. */
    if (ctx && ctx->extern_sites) {
        int fw = 0;
        const char *fmt = NULL;
        bool rel = false;
        switch (mode) {
            case AM_IMMEDIATE:          fw = 1; fmt = "#%s"; break;
            case AM_IMMEDIATE_M:        fw = m_flag ? 1 : 2; fmt = "#%s"; break;
            case AM_IMMEDIATE_X:        fw = x_flag ? 1 : 2; fmt = "#%s"; break;
            case AM_DIRECT_PAGE:        fw = 1; fmt = "<%s"; break;
            case AM_DP_X:               fw = 1; fmt = "<%s,X"; break;
            case AM_DP_Y:               fw = 1; fmt = "<%s,Y"; break;
            case AM_DP_INDIRECT:        fw = 1; fmt = "(%s)"; break;
            case AM_DP_INDIRECT_LONG:   fw = 1; fmt = "[%s]"; break;
            case AM_DP_INDIRECT_X:      fw = 1; fmt = "(%s,X)"; break;
            case AM_DP_INDIRECT_Y:      fw = 1; fmt = "(%s),Y"; break;
            case AM_DP_INDIRECT_LONG_Y: fw = 1; fmt = "[%s],Y"; break;
            case AM_STACK_RELATIVE:     fw = 1; fmt = "%s,S"; break;
            case AM_SR_INDIRECT_Y:      fw = 1; fmt = "(%s,S),Y"; break;
            case AM_ABSOLUTE:           fw = 2; fmt = "!%s"; break;
            case AM_ABSOLUTE_X:         fw = 2; fmt = "!%s,X"; break;
            case AM_ABSOLUTE_Y:         fw = 2; fmt = "!%s,Y"; break;
            case AM_ABSOLUTE_INDIRECT:  fw = 2; fmt = "(%s)"; break;
            case AM_ABSOLUTE_INDIRECT_LONG: fw = 2; fmt = "[%s]"; break;
            case AM_ABSOLUTE_X_INDIRECT: fw = 2; fmt = "(%s,X)"; break;
            case AM_ABSOLUTE_LONG:      fw = 3; fmt = ">%s"; break;
            case AM_ABSOLUTE_X_LONG:    fw = 3; fmt = ">%s,X"; break;
            case AM_RELATIVE:           fw = 1; fmt = "%s"; rel = true; break;
            case AM_RELATIVE_LONG:      fw = 2; fmt = "%s"; rel = true; break;
            default: break;
        }
        const struct extern_site *xs = fw ? disasm_extern_at(ctx, addr + 1, fw) : NULL;
        bool imm = fmt && fmt[0] == '#';
        /* Ledger ASM-156.  A BRL's RELEXPR naming a label this object defines
         * where the emitter writes no label (DSM-59 suppressed it, e.g.
         * ListMgr's private `Exit_tool` at $F0) printed the placeholder `*+3`:
         * a branch to the next instruction.  Name its place instead, as DSM-32
         * did for the INTERSEG GSOS61-36 used to write; asmiigs writes that
         * against the nearest name the decompile does define. */
        if (!xs && mode == AM_RELATIVE_LONG) {
            const struct extern_site *raw = dsm156_extern_at_raw(ctx, addr + 1, 2);
            symbol_t *ds = (raw && raw->rel_origin == 2 && raw->shift == 0)
                ? symtab_lookup(ctx->symbols, raw->name) : NULL;
            const char *sn = ds ? segment_name_at(ctx, ds->value + (uint32_t)raw->addend) : NULL;
            if (sn) {
                uint32_t a = ds->value + (uint32_t)raw->addend - ctx->base_address, s = 0;
                for (size_t i = 0; i < ctx->omf->segment_count; i++) {
                    if (a < s + ctx->omf->segments[i].data_len) break;
                    s += (uint32_t)ctx->omf->segments[i].data_len;
                }
                snprintf(buf, buf_size, "&SEGREF(%s,%s)", sn, dsm_segref_off(a - s));
                return;
            }
        }
        /* A branch is a RELEXPR whose origin is its own field (ASM-65); any
         * other operand an EXPR.  The shift has a spelling only where asmiigs
         * reads one back: `^` (bank, -16) anywhere, `>` (-8) after `#`. */
        if (xs && (rel ? xs->rel_origin == fw : xs->rel_origin == 0) &&
            (xs->shift == 0 || xs->shift == -16 || (imm && xs->shift == -8))) {
            char core[300], spelled[304];
            disasm_extern_spell(core, sizeof(core), xs);
            if (xs->shift == 0) {
                snprintf(spelled, sizeof(spelled), "%s", core);
            } else {
                snprintf(spelled, sizeof(spelled), "%c%s",
                         xs->shift == -16 ? '^' : '>', core);
                /* `!`/`<`/`>` force a width; with a shift the record already
                 * fixes it and the force would read as a second operator. */
                if (fmt[0] == '!' || fmt[0] == '<' || fmt[0] == '>') fmt++;
            }
            snprintf(buf, buf_size, fmt, spelled);
            return;
        }
    }

    /* Ledger DSM-125.  A direct-page operand carrying a size=1 cINTERSEG:
     * bank0.dispatcher's `sta <d_class`, where another segment defines
     * `d_class`.  The literal (`sta $16`) dropped the record; `sta
     * <&SEGREF(dsptch_vars,$0016)` writes it back.  Only `<x` and `<x,X/Y`:
     * asmiigs refuses a relocatable indirect direct-page operand. */
    if (ctx && (mode == AM_DIRECT_PAGE || mode == AM_DP_X || mode == AM_DP_Y)) {
        const struct interseg_site *dsite = disasm_interseg_at(ctx, addr + 1, 1);
        const char *sn = (dsite && dsite->shift == 0 && dsite->toff <= 0xFF &&
                          (operand & 0xFF) == dsite->toff)
            ? interseg_target_name(ctx, dsite->seg) : NULL;
        if (sn) {
            snprintf(buf, buf_size, "<&SEGREF(%s,%s)%s", sn,
                     dsm_segref_off(dsite->toff),
                     mode == AM_DP_X ? ",X"
                     : mode == AM_DP_Y ? ",Y" : "");
            return;
        }
    }

    switch (mode) {
        case AM_IMPLIED:
        case AM_ACCUMULATOR:
            if (mode == AM_ACCUMULATOR) {
                snprintf(buf, buf_size, uppercase ? "A" : "a");
            } else {
                buf[0] = '\0';
            }
            break;

        case AM_IMMEDIATE:
        case AM_IMMEDIATE_M:
        case AM_IMMEDIATE_X:
            if ((mode == AM_IMMEDIATE_M || mode == AM_IMMEDIATE_X) && operand > 0xFFFF) {
                /* ext32 32-bit immediate */
                snprintf(buf, buf_size, "#$%08X", operand);
            } else if ((mode == AM_IMMEDIATE_M && !m_flag) ||
                       (mode == AM_IMMEDIATE_X && !x_flag)) {
                /* 16-bit immediate: always show 4 hex digits -- unless the
                 * object says the field is the BANK WORD of an address
                 * (`lda #^Label`, a `shift=-16` record starting here), in
                 * which case it names its target.  Ledger DSM-80. */
                const struct intraseg_site *bw = disasm_bankword_at(ctx, addr + 1, 2);
                const char *bn = (bw && symbols)
                    ? seg_local_operand(symbols, bw->val, seg_base, seg_end) : NULL;
                /* Ledger DSM-81.  A 16-bit immediate that the object relocates
                 * is an ADDRESS -- `lda #table`, `ldx #string`, `pea`'s
                 * sibling -- and until now it was always emitted as a literal,
                 * so every one was a lost relocation.  Same rule as DSM-32 /
                 * DSM-52: a record that STARTS here with THIS size names the
                 * target; an INTERSEG one is `#&SEGREF`, a cRELOC one the label
                 * at the record's own value.  Nothing is inferred from the
                 * operand's bytes. */
                const struct interseg_site *is2 = disasm_interseg_at(ctx, addr + 1, 2);
                const struct intraseg_site *ls = disasm_intraseg_at(ctx, addr + 1, 2);
                const struct intraseg_site *sel = disasm_selector_at(ctx, addr + 1, 2);
                const char *sn = is2 ? interseg_target_name(ctx, is2->seg) : NULL;
                const char *seln = (sel && symbols)
                    ? seg_local_operand(symbols, sel->val, seg_base, seg_end) : NULL;
                if (dsm66_spell_flag_bankword(buf, buf_size, ctx, symbols, bw,
                                              operand, seg_base, seg_end, "#")) {
                    /* ASM-67: `lda #^(cfEventHook+$80000000)` (fm) */
                } else if (bn && dsm80_target_is_label(ctx, bw->tflat)) {
                    snprintf(buf, buf_size, "#^%s", bn);
                } else if (bw && dsm33_spell_bankword_anchor(
                               buf, buf_size, ctx, symbols, bw->tflat,
                               seg_base, seg_end, "#")) {
                    /* DSM-33: orphan/unnamed IMM bankword via #anchor+$delta>>16 */
                } else if (sn && (is2->shift == -8 || is2->shift == 8) &&
                           (operand & 0xFFFF) == (is2->toff & 0xFFFF) &&
                           (is2->shift == 8 ||
                            (operand & 0xFFFF) != ((is2->toff >> 8) & 0xFFFF))) {
                    /* Ledger DSM-126.  `lda #inline_entry>>8` across
                     * segments (SCM's GS/OS vectors): the field holds the
                     * target itself, the record its shift.  The `#>` form
                     * below wants target>>8 in the field; this one was the
                     * literal `lda #$0400`. */
                    snprintf(buf, buf_size, "#&SEGREF(%s,%s)%s", sn,
                             dsm_segref_off(is2->toff),
                             is2->shift < 0 ? ">>8" : "<<8");
                } else if (sn && is2->shift == -8 &&
                           ((operand & 0xFFFF) == ((is2->toff >> 8) & 0xFFFF) ||
                            disasm_interseg_field_linked(ctx, is2, operand, 2) || /* LOOPX-04 */
                            operand_is_observed(ctx, addr))) {
                    /* ASM-SELECT: lda #>far -- field holds target>>8. */
                    snprintf(buf, buf_size, "#>&SEGREF(%s,%s)", sn,
                             dsm_segref_off(is2->toff));
                } else if (sn && (is2->shift == 0 || is2->shift == -16) &&
                           ((operand & 0xFFFF) == (is2->toff & 0xFFFF) ||
                            disasm_interseg_field_linked(ctx, is2, operand, 2) || /* LOOPX-04 */
                            operand_is_observed(ctx,addr))) {
                    snprintf(buf, buf_size, "%s(%s,%s)",
                             is2->shift == 0 ? "#&SEGREF" : "#^&SEGREF", sn,
                             dsm_segref_off(is2->toff));
                } else if (seln && sel->shift == -8 &&
                           dsm80_target_is_label(ctx, sel->tflat) &&
                           ((operand & 0xFFFF) == ((site_stored(sel) >> 8) & 0xFFFF) ||
                            operand_is_observed(ctx, addr))) {
                    snprintf(buf, buf_size, "#>%s", seln);
                } else if (sel && dsm66_spell_selector(buf, buf_size, ctx, symbols,
                                                       sel, operand, true,
                                                       seg_base, seg_end)) {
                    /* ASM-66: #Label>>8, #Label<<8, #anchor+$delta>>8 */
                } else if (ls) {
                    /* DSM-33 SUPER residual (tl lda #addPages): prefer
                     * #Label at the IMM value over local #End-Start with
                     * Start at PROC offset 0.  Accept landable_fix;
                     * promote orphan load-IMM targets. */
                    uint32_t tval = (ls->val & 0xFFFF) ? (ls->val & 0xFFFF)
                                                       : ((operand - ls->org) & 0xFFFF);
                    uint32_t tflat = ls->tflat;
                    if ((ls->val & 0xFFFF) == 0 && tval != 0 &&
                        seg_end > seg_base && seg_base >= ctx->base_address &&
                        tval < (seg_end - seg_base))
                        tflat = (seg_base - ctx->base_address) + tval;
                    bool val_ok = ((operand & 0xFFFF) == ((tval + ls->org) & 0xFFFF)) ||
                                  operand_is_observed(ctx, addr);
                    const char *an = val_ok
                        ? seg_local_operand(symbols, tval, seg_base, seg_end)
                        : NULL;
                    bool land = an && (dsm80_target_is_label(ctx, tflat) ||
                        (ctx->landable_fix && tflat < ctx->data_size &&
                         ((ctx->landable_fix[tflat / 8] >> (tflat % 8)) & 1)));
                    /* Do not format-time promote orphans: #EQU drops reloc
                     * (tl) and can invent undefined GLOBALs. Seeding demote
                     * must have set landable_force already. */
                    char anc[256];
                    if (land && dsm72_ok(an)) {
                        snprintf(buf, buf_size, "#%s", an);
                    } else if (val_ok && (site_stored(ls) & 0xFFFF) == (operand & 0xFFFF) &&
                               disasm_spell_field_anchor(ctx, symbols, tflat,
                                                         false, anc, sizeof(anc))) {
                        /* Ledger DSM-103.  An unnamed target: spell it as a
                         * landable anchor plus delta, as the `#^` bank-word
                         * half of the same address already is.  Console.aii's
                         * `ldx #<fake_ct_parms / ldy #^fake_ct_parms` kept
                         * only the `ldy`; the `ldx` fell to a label
                         * difference or a literal, both absolute. */
                        snprintf(buf, buf_size, "#%s", anc);
                    } else if (dsm33_spell_imm_table_diff(
                               buf, buf_size, ctx, symbols, addr, operand,
                               seg_base, seg_end)) {
                        /* DSM-33: #End-Start-2 keeps SUPER R2 on table-scan IMM */
                    } else if (dsm33_spell_imm_symdiff_local(
                               buf, buf_size, ctx, symbols, addr, operand,
                               seg_base, seg_end)) {
                        /* DSM-33: local #End-Start[-N] (Scrap/tl tables) */
                    } else if (dsm33_spell_imm_symdiff_globals(
                               buf, buf_size, ctx, operand)) {
                        /* DSM-33: #End-Start for asmiigs IMM symdiff cRELOC length */
                    } else if (ls->org && ls->val > 0xFFFF && seg_end > seg_base &&
                               ls->val >= seg_end - seg_base &&
                               (operand & 0xFFFF) == ((ls->org + ls->val) & 0xFFFF) &&
                               segment_name_at(ctx, addr)) {
                        /* Ledger DSM-133.  A wrapped value in an ORG'd
                         * segment (GQuit seg_e0 `ldy #$1010`, value
                         * $FF1F4010 at ORG $E0D000): the PROC label plus the
                         * value reassembles to the same RELOC. */
                        snprintf(buf, buf_size, "#%s+$%X", segment_name_at(ctx, addr),
                                 (unsigned)ls->val);
                    } else {
                        snprintf(buf, buf_size, "#$%04X", operand & 0xFFFF);
                    }
                } else {
                    snprintf(buf, buf_size, "#$%04X", operand & 0xFFFF);
                }
            } else {
                /* An 8-bit immediate can hold a relocated bank byte.  Its
                 * stored byte is the low byte of the unshifted target, just
                 * like the bank-word form; the record supplies shift=-16. */
                const struct intraseg_site *bw = disasm_bankword_at(ctx, addr + 1, 1);
                const struct interseg_site *is = disasm_interseg_at(ctx, addr + 1, 1);
                const char *sn = is ? interseg_target_name(ctx, is->seg) : NULL;
                const char *ln = bw ? segment_name_at(ctx, addr) : NULL;
                if (sn && is->shift == -16 &&
                    ((operand & 0xFF) == (is->toff & 0xFF) ||
                     disasm_interseg_field_linked(ctx, is, operand, 1) || /* LOOPX-04 */
                     operand_is_observed(ctx,addr))) {
                    snprintf(buf, buf_size, "#^&SEGREF(%s,%s)", sn, dsm_segref_off(is->toff));
                    break;
                }
                /* Ledger DSM-105: `lda #wrtparms / lda #>wrtparms` into
                 * another segment -- the low or high byte, size-1 shift 0 /
                 * shift -8.  The record's byte must be the operand's. */
                if (sn && ((is->shift == 0 && (operand & 0xFF) == (is->toff & 0xFF)) ||
                           (is->shift == -8 && (operand & 0xFF) == ((is->toff >> 8) & 0xFF)) ||
                           /* DSM-131: target ORG + offset (MliSrc `#>far`
                            * into PROCTHREE, ORG $DE00) */
                           ((is->shift == 0 || is->shift == -8) &&
                            disasm_interseg_field_linked(ctx, is, operand, 1)))) {
                    snprintf(buf, buf_size, "#%c&SEGREF(%s,%s)", is->shift == 0 ? '<' : '>',
                             sn, dsm_segref_off(is->toff));
                    break;
                }
                if (ln &&((operand & 0xFF) == (site_stored(bw) & 0xFF) || operand_is_observed(ctx,addr))) {
                    snprintf(buf, buf_size, "#^&SEGREF(%s,%s)", ln, dsm_segref_off(bw->val));
                    break;
                }
                if (dsm105_spell_byte_window(buf, buf_size, ctx, symbols, addr, operand))
                    break;   /* DSM-105: ldx #<Str / ldy #>Str */
                /* 8-bit immediate: check for named constant (equate mode) */
                if (equate_mode) {
                    char imm_buf[32];
                    bool kbd_ctx = ctx ? ctx->func_reads_kbd : false;
                    const char *cname = lookup_immediate_constant(
                        (uint8_t)(operand & 0xFF), mnemonic, imm_buf, sizeof(imm_buf),
                        kbd_ctx);
                    if (cname) {
                        snprintf(buf, buf_size, "#%s", cname);
                        break;
                    }
                }
                snprintf(buf, buf_size, "#$%02X", operand & 0xFF);
            }
            break;

        case AM_DIRECT_PAGE:
            if (equate_mode) {
                const char *eq = lookup_equate_name(ctx, operand & 0xFF, is_write,
                                                     hw_name_buf, sizeof(hw_name_buf));
                if (eq) { snprintf(buf, buf_size, "%s", eq); break; }
            }
            snprintf(buf, buf_size, "$%02X", operand & 0xFF);
            break;

        case AM_DP_X:
            if (equate_mode) {
                const char *eq = lookup_equate_name(ctx, operand & 0xFF, is_write,
                                                     hw_name_buf, sizeof(hw_name_buf));
                if (eq) { snprintf(buf, buf_size, "%s,X", eq); break; }
            }
            snprintf(buf, buf_size, "$%02X,X", operand & 0xFF);
            break;

        case AM_DP_Y:
            if (equate_mode) {
                const char *eq = lookup_equate_name(ctx, operand & 0xFF, is_write,
                                                     hw_name_buf, sizeof(hw_name_buf));
                if (eq) { snprintf(buf, buf_size, "%s,Y", eq); break; }
            }
            snprintf(buf, buf_size, "$%02X,Y", operand & 0xFF);
            break;

        case AM_DP_INDIRECT:
            if (equate_mode) {
                const char *eq = lookup_equate_name(ctx, operand & 0xFF, is_write,
                                                     hw_name_buf, sizeof(hw_name_buf));
                if (eq) { snprintf(buf, buf_size, "(%s)", eq); break; }
            }
            snprintf(buf, buf_size, "($%02X)", operand & 0xFF);
            break;

        case AM_DP_INDIRECT_LONG:
            if (equate_mode) {
                const char *eq = lookup_equate_name(ctx, operand & 0xFF, is_write,
                                                     hw_name_buf, sizeof(hw_name_buf));
                if (eq) { snprintf(buf, buf_size, "[%s]", eq); break; }
            }
            snprintf(buf, buf_size, "[$%02X]", operand & 0xFF);
            break;

        case AM_DP_INDIRECT_X:
            if (equate_mode) {
                const char *eq = lookup_equate_name(ctx, operand & 0xFF, is_write,
                                                     hw_name_buf, sizeof(hw_name_buf));
                if (eq) { snprintf(buf, buf_size, "(%s,X)", eq); break; }
            }
            snprintf(buf, buf_size, "($%02X,X)", operand & 0xFF);
            break;

        case AM_DP_INDIRECT_Y:
            if (equate_mode) {
                const char *eq = lookup_equate_name(ctx, operand & 0xFF, is_write,
                                                     hw_name_buf, sizeof(hw_name_buf));
                if (eq) { snprintf(buf, buf_size, "(%s),Y", eq); break; }
            }
            snprintf(buf, buf_size, "($%02X),Y", operand & 0xFF);
            break;

        case AM_DP_INDIRECT_LONG_Y:
            if (equate_mode) {
                const char *eq = lookup_equate_name(ctx, operand & 0xFF, is_write,
                                                     hw_name_buf, sizeof(hw_name_buf));
                if (eq) { snprintf(buf, buf_size, "[%s],Y", eq); break; }
            }
            snprintf(buf, buf_size, "[$%02X],Y", operand & 0xFF);
            break;

        case AM_ABSOLUTE:
            target = dsm108_seg_rel(ctx, addr, 2, operand & 0xFFFF);
            /* Sprint 2.3: Check user symbols first (highest priority) */
            if (user_symbols) {
                const char *user_name = usym_get_name(user_symbols, target, 0);
                if (user_name) {
                    /* Ledger DSM-07.  The symtab and equate paths a few lines
                     * below emit `!name` when the operand fits in a byte, to
                     * force absolute addressing.  This path did not, so a user
                     * symbol at, say, $0024 turned `AD 24 00` (3 bytes, LDA abs)
                     * into `a5 24` (2 bytes, LDA dp) and shifted every following
                     * address.  Same rule, same place. */
                    if ((operand & 0xFFFF) <= 0xFF) {
                        snprintf(buf, buf_size, "!%s", user_name);
                    } else {
                        snprintf(buf, buf_size, "%s", user_name);
                    }
                    break;
                }
                /* Hardware/ROM name substitution only with explicit user symbols.
                 * Without user symbols, I/O pattern annotations provide names
                 * in comments, keeping the output self-contained for round-trip. */
                if ((target & 0xFF00) == 0xC000) {
                    const char *hw_name = symbol_hardware_name_ex((uint16_t)target, is_write,
                                                                   hw_name_buf, sizeof(hw_name_buf));
                    if (hw_name) {
                        snprintf(buf, buf_size, "%s", hw_name);
                        break;
                    }
                }
                if (target >= 0xC100 && m_flag && x_flag) {
                    const char *rom_name = prodos8_rom_name((uint16_t)target);
                    if (rom_name) {
                        snprintf(buf, buf_size, "%s", rom_name);
                        break;
                    }
                }
            }
            /* Object-space operand: see seg_local_operand above.  Ledger
             * DSM-35: an operand the object does not relocate is a
             * constant, and must keep its value rather than acquire a
             * label that happens to sit at that offset. */
            /* Ledger DSM-32.  The object says this operand points into another
             * segment, and names which one and at what offset.  `&SEGREF` says
             * exactly that without exporting the target, so reassembly emits the
             * INTERSEG record back instead of a fixed address. */
            /* Ledger DSM-80.  The object says this field is the BANK WORD of
             * an address (`pea ^Label`: a `shift=-16` record).  The bytes hold
             * the same unshifted offset as `pea Label`, so only the record can
             * say so, and the name must carry the `^` or the reassembly
             * relocates the low word where the program pushes the bank. */
            {
                const struct intraseg_site *bw = disasm_bankword_at(ctx, addr + 1, 2);
                if (dsm66_spell_flag_bankword(buf, buf_size, ctx, symbols, bw,
                                              operand, seg_base, seg_end, ""))
                    break;
                if (bw) {
                    const char *bn = symbols
                        ? seg_local_operand(symbols, bw->val, seg_base, seg_end) : NULL;
                    if (bn && dsm80_target_is_label(ctx, bw->tflat)) {
                        snprintf(buf, buf_size, "^%s", bn);
                    } else if (dsm33_spell_bankword_anchor(
                                   buf, buf_size, ctx, symbols, bw->tflat,
                                   seg_base, seg_end, "")) {
                        /* DSM-33: orphan/unnamed bankword via anchor+$delta>>16 */
                    } else if (bn) {
                        /* An orphan EQU: `^` would assemble to 0.  Name the
                         * low word as before -- byte-identical, honest miss. */
                        if ((operand & 0xFFFF) <= 0xFF) {
                            snprintf(buf, buf_size, "!%s", bn);
                        } else {
                            snprintf(buf, buf_size, "%s", bn);
                        }
                    } else if ((operand & 0xFFFF) <= 0xFF) {
                        snprintf(buf, buf_size, "!$%04X", operand & 0xFFFF);
                    } else {
                        snprintf(buf, buf_size, "$%04X", operand & 0xFFFF);
                    }
                    break;
                }
            }
            {
                const struct intraseg_site *sel = disasm_selector_at(ctx, addr + 1, 2);
                if (sel && dsm66_spell_selector(buf, buf_size, ctx, symbols, sel,
                                                operand, false, seg_base, seg_end))
                    break;      /* ASM-66: pea Label-1>>8 / pea Label-1<<8 */
            }
            {
                const struct interseg_site *isite =
                    disasm_interseg_at(ctx, addr + 1, 2);
                /* DSM-80: the bank word of a foreign address is
                 * `^&SEGREF(seg,off)` (asmiigs, 2026-09-02): same record,
                 * `shift=-16`, unshifted offset in the field.  Any other
                 * shift has no spelling and declines to the literal below. */
                const char *sn = (isite && (isite->shift == 0 || isite->shift == -16 ||
                                            isite->shift == -8 || isite->shift == 8))
                    ? interseg_target_name(ctx, isite->seg) : NULL;
                if (sn && (isite->shift == -8 || isite->shift == 8)) {
                    /* ASM-66: `pea AnRTL-1>>8` across segments. */
                    snprintf(buf, buf_size, "!&SEGREF(%s,%s)%s", sn,
                             dsm_segref_off(isite->toff),
                             isite->shift < 0 ? ">>8" : "<<8");
                    break;
                }
                if (sn) {
                    snprintf(buf, buf_size, "%s(%s,%s)",
                             isite->shift == 0 ? "!&SEGREF" : "!^&SEGREF", sn,
                             dsm_segref_off(isite->toff));
                    break;
                }
                /* Ledger DSM-77.  The object says this operand points into
                 * ANOTHER segment and `&SEGREF` cannot say so (segment 1, a
                 * zero-length target: DSM-50).  The stored value is an offset
                 * in THAT segment, so looking it up in this one is the wrong
                 * address space -- DSM-31 again -- and offset 0 is nearly
                 * always labelled, because it is the PROC's own name.
                 * `QD/regions` had Apple's `jsl PRgn` come back as a call to
                 * the enclosing routine.  Emit the literal: an honest missing
                 * relocation, not a wrong reference that the loader patches. */
                if (isite) {
                    if ((operand & 0xFFFF) <= 0xFF) {
                        snprintf(buf, buf_size, "!$%04X", operand & 0xFFFF);
                    } else {
                        snprintf(buf, buf_size, "$%04X", operand & 0xFFFF);
                    }
                    break;
                }
            }
            if (symbols && operand_may_be_named(ctx, addr, 3)) {   /* DSM-78 */
                const char *sym = seg_local_operand(symbols, target,
                                                    seg_base, seg_end);
                /* DSM-33: orphan ABS use-sites must keep relocability. */
                if (dsm33_spell_anchor_delta(buf, buf_size, ctx, symbols,
                                             target, operand,
                                             seg_base, seg_end, false)) {
                    dsm110_flag_low_word(buf, buf_size, ctx, addr, operand);
                    break;
                }
                if (sym) {
                    if ((operand & 0xFFFF) <= 0xFF) {
                        snprintf(buf, buf_size, "!%s", sym);
                    } else {
                        snprintf(buf, buf_size, "%s", sym);
                    }
                    dsm110_flag_low_word(buf, buf_size, ctx, addr, operand);
                    break;
                }
            }
            /* DSM-33: pea Label+$80000000>>16 / pea |Label+$80000000 pair.
             * Requires a SUPER/cRELOC at the operand (operand_may_be_named
             * already true for those); literal $8000 drops R2. */
            if (mnemonic == I_PEA && symbols &&
                disasm_intraseg_at(ctx, addr + 1, 2) &&
                dsm33_spell_pea_bankflag(buf, buf_size, ctx, symbols,
                                         addr, operand, seg_base, seg_end)) {
                break;
            }
            /* Equate substitution: hardware I/O, ROM routines, system equates */
            if (equate_mode) {
                const char *eq = lookup_equate_name(ctx, target, is_write,
                                                     hw_name_buf, sizeof(hw_name_buf));
                if (eq) {
                    if ((operand & 0xFFFF) <= 0xFF) {
                        snprintf(buf, buf_size, "!%s", eq);
                    } else {
                        snprintf(buf, buf_size, "%s", eq);
                    }
                    break;
                }
            }
            if ((operand & 0xFFFF) <= 0xFF) {
                snprintf(buf, buf_size, "!$%04X", operand & 0xFFFF);
            } else {
                snprintf(buf, buf_size, "$%04X", operand & 0xFFFF);
            }
            break;

        case AM_ABSOLUTE_X:
            target = dsm108_seg_rel(ctx, addr, 2, operand & 0xFFFF);
            /* Sprint 2.3: Check user symbols first */
            if (user_symbols) {
                const char *user_name = usym_get_name(user_symbols, target, 0);
                if (user_name) {
                    /* Ledger DSM-07: same force-absolute rule as the plain
                     * absolute path -- ABS,X and DP,X are different opcodes
                     * and different lengths. */
                    if ((operand & 0xFFFF) <= 0xFF) {
                        snprintf(buf, buf_size, "!%s,X", user_name);
                    } else {
                        snprintf(buf, buf_size, "%s,X", user_name);
                    }
                    break;
                }
                if ((target & 0xFF00) == 0xC000) {
                    const char *hw_name = symbol_hardware_name_ex((uint16_t)target, is_write,
                                                                   hw_name_buf, sizeof(hw_name_buf));
                    if (hw_name) {
                        snprintf(buf, buf_size, "%s,X", hw_name);
                        break;
                    }
                }
                if (target >= 0xC100 && m_flag && x_flag) {
                    const char *rom_name = prodos8_rom_name((uint16_t)target);
                    if (rom_name) {
                        snprintf(buf, buf_size, "%s,X", rom_name);
                        break;
                    }
                }
            }
            /* Ledger DSM-50.  The object relocates this operand and until now
             * no INDEXED addressing mode asked.  `LDA $1234,X` went straight to
             * the literal -- no `&SEGREF`, no symbol lookup at all -- so every
             * relocation on an indexed operand was dropped, and the reassembled
             * object held a fixed address where the original held a patch site.
             * Only the `&SEGREF` half is done here, and the measurement is why.
             * Adding the symbol-lookup half as well -- letting an indexed operand
             * acquire a label the way the plain absolute path does -- recovered
             * 293 relocation sites and made the ARBITER worse: linked-identical
             * did not move off 42, two modules stopped linking at all
             * (`MISC.TOOLS_ROMDataMgr`, `StdFile_sf`) and two acquired code
             * differences where there had been none.  An INTERSEG record names
             * its target segment and offset, so `&SEGREF` restates what the
             * object already says; a symbol lookup INFERS, and on an indexed
             * operand the inference is wrong often enough to cost more than it
             * pays. */
            {
                const struct interseg_site *isite =
                    disasm_interseg_at(ctx, addr + 1, 2);
                const char *sn = isite ? interseg_target_name(ctx, isite->seg)
                                       : NULL;
                if (sn) {
                    /* DSM-50: emit only when the operand ALREADY holds the
                     * target offset.  Where it does not, the object stores a
                     * placeholder the linker overwrites -- `listmgr`'s
                     * `upcase` keeps $FF in the bank byte of a `size=3` field
                     * -- and `&SEGREF` would compute the real value instead,
                     * which is a better image and a WORSE round trip: it breaks
                     * code-byte identity, the best-measured axis in this tree,
                     * for a byte no loaded program ever sees.  Decline rather
                     * than trade one gate for another. */
                    if (((operand & 0xFFFF) == (isite->toff & 0xFFFF) ||
                         disasm_interseg_field_linked(ctx, isite, operand, 2)) && /* LOOPX-04 */
                        (isite->shift == 0 || isite->shift == -16) /* DSM-80 */) {
                        snprintf(buf, buf_size, "%s(%s,%s),X",
                                 isite->shift == 0 ? "!&SEGREF" : "!^&SEGREF", sn,
                                 dsm_segref_off(isite->toff));
                        break;
                    }
                }
            }
            /* Ledger DSM-83.  DSM-50 measured the inference half of this
             * mode -- a label LOOKUP on the operand's VALUE -- and rejected
             * it: 293 sites recovered, the arbiter worse.  This is not that.
             * The `$F5` cRELOC record that STARTS at this operand names the
             * target itself (DSM-52's rule for tables, DSM-81's for
             * immediates); nothing is read off the bytes. */
            if (symbols) {
                const struct intraseg_site *ls = disasm_intraseg_at(ctx, addr + 1, 2);
                /* DSM-33 SUPER residual (QDAux seedfill SMC): try landable
                 * anchor+$delta BEFORE accepting an orphan EQU name.  Plain ABS
                 * already orders spell ahead of sym; ABS,X accepted EQU first,
                 * so `sta loc_000AD3,X` reassembled with no cRELOC while
                 * `sta loc_000AD1+$0002,X` keeps the SUPER RELOC. */
                if (ls && (site_stored(ls) & 0xFFFF) == (operand & 0xFFFF) &&
                    dsm33_spell_anchor_delta(buf, buf_size, ctx, symbols,
                                             target, operand,
                                             seg_base, seg_end, false)) {
                    size_t n = strlen(buf);
                    if (n + 2 < buf_size) {
                        buf[n] = ','; buf[n + 1] = 'X'; buf[n + 2] = '\0';
                    }
                    break;
                }
                const char *lsym = (ls && (site_stored(ls) & 0xFFFF) == (operand & 0xFFFF))
                    ? seg_local_operand(symbols, ls->val, seg_base, seg_end) : NULL;
                if (lsym) {
                    if ((operand & 0xFFFF) <= 0xFF) {
                        snprintf(buf, buf_size, "!%s,X", lsym);
                    } else {
                        snprintf(buf, buf_size, "%s,X", lsym);
                    }
                    break;
                }
            }
            /* Equate substitution for indexed absolute */
            if (equate_mode) {
                const char *eq = lookup_equate_name(ctx, target, is_write,
                                                     hw_name_buf, sizeof(hw_name_buf));
                if (eq) {
                    if (target <= 0xFF) {
                        snprintf(buf, buf_size, "!%s,X", eq);
                    } else {
                        snprintf(buf, buf_size, "%s,X", eq);
                    }
                    break;
                }
            }
            if (target <= 0xFF) {
                snprintf(buf, buf_size, "!$%04X,X", target);
            } else {
                snprintf(buf, buf_size, "$%04X,X", target);
            }
            break;

        case AM_ABSOLUTE_Y:
            target = dsm108_seg_rel(ctx, addr, 2, operand & 0xFFFF);
            /* Sprint 2.3: Check user symbols first */
            if (user_symbols) {
                const char *user_name = usym_get_name(user_symbols, target, 0);
                if (user_name) {
                    /* Ledger DSM-07: same force-absolute rule as the plain
                     * absolute path -- ABS,Y and DP,Y are different opcodes
                     * and different lengths. */
                    if ((operand & 0xFFFF) <= 0xFF) {
                        snprintf(buf, buf_size, "!%s,Y", user_name);
                    } else {
                        snprintf(buf, buf_size, "%s,Y", user_name);
                    }
                    break;
                }
                if ((target & 0xFF00) == 0xC000) {
                    const char *hw_name = symbol_hardware_name_ex((uint16_t)target, is_write,
                                                                   hw_name_buf, sizeof(hw_name_buf));
                    if (hw_name) {
                        snprintf(buf, buf_size, "%s,Y", hw_name);
                        break;
                    }
                }
                if (target >= 0xC100 && m_flag && x_flag) {
                    const char *rom_name = prodos8_rom_name((uint16_t)target);
                    if (rom_name) {
                        snprintf(buf, buf_size, "%s,Y", rom_name);
                        break;
                    }
                }
            }
            /* Ledger DSM-50.  The object relocates this operand and until now
             * no INDEXED addressing mode asked.  `LDA $1234,X` went straight to
             * the literal -- no `&SEGREF`, no symbol lookup at all -- so every
             * relocation on an indexed operand was dropped, and the reassembled
             * object held a fixed address where the original held a patch site.
             * Only the `&SEGREF` half is done here, and the measurement is why.
             * Adding the symbol-lookup half as well -- letting an indexed operand
             * acquire a label the way the plain absolute path does -- recovered
             * 293 relocation sites and made the ARBITER worse: linked-identical
             * did not move off 42, two modules stopped linking at all
             * (`MISC.TOOLS_ROMDataMgr`, `StdFile_sf`) and two acquired code
             * differences where there had been none.  An INTERSEG record names
             * its target segment and offset, so `&SEGREF` restates what the
             * object already says; a symbol lookup INFERS, and on an indexed
             * operand the inference is wrong often enough to cost more than it
             * pays. */
            {
                const struct interseg_site *isite =
                    disasm_interseg_at(ctx, addr + 1, 2);
                const char *sn = isite ? interseg_target_name(ctx, isite->seg)
                                       : NULL;
                if (sn) {
                    /* DSM-50: emit only when the operand ALREADY holds the
                     * target offset.  Where it does not, the object stores a
                     * placeholder the linker overwrites -- `listmgr`'s
                     * `upcase` keeps $FF in the bank byte of a `size=3` field
                     * -- and `&SEGREF` would compute the real value instead,
                     * which is a better image and a WORSE round trip: it breaks
                     * code-byte identity, the best-measured axis in this tree,
                     * for a byte no loaded program ever sees.  Decline rather
                     * than trade one gate for another. */
                    if (((operand & 0xFFFF) == (isite->toff & 0xFFFF) ||
                         disasm_interseg_field_linked(ctx, isite, operand, 2)) && /* LOOPX-04 */
                        (isite->shift == 0 || isite->shift == -16) /* DSM-80 */) {
                        snprintf(buf, buf_size, "%s(%s,%s),Y",
                                 isite->shift == 0 ? "!&SEGREF" : "!^&SEGREF", sn,
                                 dsm_segref_off(isite->toff));
                        break;
                    }
                }
            }
            /* Ledger DSM-83: see the ,X form. */
            if (symbols) {
                const struct intraseg_site *ls = disasm_intraseg_at(ctx, addr + 1, 2);
                /* DSM-33 SUPER residual: same ABS,X reorder — orphan EQU on
                 * MediaCtl UniqueFile `sta !loc_00050E,Y` dropped cRELOC. */
                if (ls && (site_stored(ls) & 0xFFFF) == (operand & 0xFFFF) &&
                    dsm33_spell_anchor_delta(buf, buf_size, ctx, symbols,
                                             target, operand,
                                             seg_base, seg_end, false)) {
                    size_t n = strlen(buf);
                    if (n + 2 < buf_size) {
                        buf[n] = ','; buf[n + 1] = 'Y'; buf[n + 2] = '\0';
                    }
                    break;
                }
                const char *lsym = (ls && (site_stored(ls) & 0xFFFF) == (operand & 0xFFFF))
                    ? seg_local_operand(symbols, ls->val, seg_base, seg_end) : NULL;
                if (lsym) {
                    if ((operand & 0xFFFF) <= 0xFF) {
                        snprintf(buf, buf_size, "!%s,Y", lsym);
                    } else {
                        snprintf(buf, buf_size, "%s,Y", lsym);
                    }
                    break;
                }
            }
            /* Equate substitution for indexed absolute */
            if (equate_mode) {
                const char *eq = lookup_equate_name(ctx, target, is_write,
                                                     hw_name_buf, sizeof(hw_name_buf));
                if (eq) {
                    if (target <= 0xFF) {
                        snprintf(buf, buf_size, "!%s,Y", eq);
                    } else {
                        snprintf(buf, buf_size, "%s,Y", eq);
                    }
                    break;
                }
            }
            if (target <= 0xFF) {
                snprintf(buf, buf_size, "!$%04X,Y", target);
            } else {
                snprintf(buf, buf_size, "$%04X,Y", target);
            }
            break;

        case AM_ABSOLUTE_LONG:
            /* Sprint 2.3: Check user symbols first */
            if (user_symbols) {
                uint8_t bank = (operand >> 16) & 0xFF;
                const char *user_name = usym_get_name(user_symbols, operand, bank);
                if (user_name) {
                    snprintf(buf, buf_size, ">%s", user_name);
                    break;
                }
            }
            if (symbols) {
                {
                    const struct interseg_site *isite =
                        disasm_interseg_at(ctx, addr + 1, 3);
                    const char *sn = isite ? interseg_target_name(ctx, isite->seg) : NULL;
                    if (sn) {
                        snprintf(buf, buf_size, ">&SEGREF(%s,%s)", sn,
                                 dsm_segref_off(isite->toff));
                        break;
                    }
                    /* Ledger DSM-77: a foreign offset must not be looked up
                     * in this segment.  See AM_ABSOLUTE. */
                    if (isite) {
                        snprintf(buf, buf_size, ">$%06X", operand & 0xFFFFFF);
                        break;
                    }
                }
                /* DSM-33: orphan LONG ABS use-sites (SMC mid-instruction)
                 * must keep size=3 cRELOC via >anchor+$delta, not >EQU. */
                if (operand_may_be_named(ctx, addr, 4) &&
                    dsm33_spell_anchor_delta(buf, buf_size, ctx, symbols,
                                             dsm108_seg_rel(ctx, addr, 3, operand & 0xFFFFFF),
                                             operand & 0xFFFFFF,
                                             seg_base, seg_end, true)) {
                    break;
                }
                const char *sym = !operand_may_be_named(ctx, addr, 4) ? NULL   /* DSM-78 */
                    : seg_local_operand(symbols, dsm108_seg_rel(ctx, addr, 3, operand & 0xFFFFFF),
                                        seg_base, seg_end);
                if (sym) { snprintf(buf, buf_size, ">%s", sym); break; }
            }
            /* Equate substitution for long absolute */
            if (equate_mode) {
                const char *eq = lookup_equate_name(ctx, operand & 0xFFFFFF, is_write,
                                                     hw_name_buf, sizeof(hw_name_buf));
                if (eq) {
                    snprintf(buf, buf_size, ">%s", eq);
                    break;
                }
            }
            if (e32_flag && operand > 0xFFFFFF) {
                snprintf(buf, buf_size, ">$%08X", operand);
            } else {
                snprintf(buf, buf_size, ">$%06X", operand & 0xFFFFFF);
            }
            break;

        case AM_ABSOLUTE_X_LONG:
            /* Ledger DSM-50.  The object relocates this operand and until now
             * no INDEXED addressing mode asked.  `LDA $1234,X` went straight to
             * the literal -- no `&SEGREF`, no symbol lookup at all -- so every
             * relocation on an indexed operand was dropped, and the reassembled
             * object held a fixed address where the original held a patch site.
             * Only the `&SEGREF` half is done here, and the measurement is why.
             * Adding the symbol-lookup half as well -- letting an indexed operand
             * acquire a label the way the plain absolute path does -- recovered
             * 293 relocation sites and made the ARBITER worse: linked-identical
             * did not move off 42, two modules stopped linking at all
             * (`MISC.TOOLS_ROMDataMgr`, `StdFile_sf`) and two acquired code
             * differences where there had been none.  An INTERSEG record names
             * its target segment and offset, so `&SEGREF` restates what the
             * object already says; a symbol lookup INFERS, and on an indexed
             * operand the inference is wrong often enough to cost more than it
             * pays. */
            if (symbols) {
                const struct interseg_site *isite =
                    disasm_interseg_at(ctx, addr + 1, 3);
                const char *sn = isite ? interseg_target_name(ctx, isite->seg)
                                       : NULL;
                if (sn) {
                    /* DSM-50: emit only when the operand ALREADY holds the
                     * target offset.  Where it does not, the object stores a
                     * placeholder the linker overwrites -- `listmgr`'s
                     * `upcase` keeps $FF in the bank byte of a `size=3` field
                     * -- and `&SEGREF` would compute the real value instead,
                     * which is a better image and a WORSE round trip: it breaks
                     * code-byte identity, the best-measured axis in this tree,
                     * for a byte no loaded program ever sees.  Decline rather
                     * than trade one gate for another. */
                    if ((operand & 0xFFFFFF) == (isite->toff & 0xFFFFFF) ||
                        disasm_interseg_field_linked(ctx, isite, operand, 3)) { /* LOOPX-04 */
                        snprintf(buf, buf_size, ">&SEGREF(%s,%s),X", sn,
                                 dsm_segref_off(isite->toff));
                        break;
                    }
                }
                /* Ledger DSM-77.  Declined (no usable name, or a placeholder
                 * the linker overwrites): the stored value is an offset in
                 * another segment, and DSM-76's lookup below would name a
                 * label of THIS one -- `ROMDataMgr`'s `lda >TypeList,x` came
                 * back as a reference to the segment's own entry point. */
                if (isite) {
                    snprintf(buf, buf_size, ">$%06X,X", operand & 0xFFFFFF);
                    break;
                }
            }
            if (e32_flag && operand > 0xFFFFFF) {
                snprintf(buf, buf_size, ">$%08X,X", operand);
            } else {
            /* Ledger DSM-76.  The LONG indexed forms had no symbol lookup, so
             * a relocated `lda >addr,X` operand was always emitted as a literal.
             * `Sound/SetGCB` misses exactly one relocation and it is this.
             *
             * DSM-50 measured the same addition on the SHORT indexed forms
             * (`AM_ABSOLUTE_X`/`_Y`) and rejected it: 293 sites recovered, but
             * two modules stopped linking and two gained code differences. That
             * result stands and those modes are untouched. This is the long
             * variant, which was never measured, and it is guarded by
             * `operand_is_constant` -- so it names ONLY where the object records
             * a relocation, which reads the object rather than inferring from a
             * value that happens to match a label. */
                if (symbols && operand_may_be_named(ctx, addr, 4)) {   /* DSM-78 */
                    /* DSM-33 SUPER residual: LONG indexed orphan / mid-instr
                     * target — prefer >anchor+$delta so size=3 SUPER RELOC
                     * survives (QDAux lda >$000BC2,X class). */
                    if (dsm33_spell_anchor_delta(buf, buf_size, ctx, symbols,
                                                 dsm108_seg_rel(ctx, addr, 3, operand & 0xFFFFFF),
                                                 operand & 0xFFFFFF,
                                                 seg_base, seg_end, true)) {
                        size_t n = strlen(buf);
                        if (n + 2 < buf_size) {
                            buf[n] = ','; buf[n + 1] = 'X'; buf[n + 2] = '\0';
                        }
                        break;
                    }
                    const char *lsym = seg_local_operand(symbols,
                                                         dsm108_seg_rel(ctx, addr, 3, operand & 0xFFFFFFu),
                                                         seg_base, seg_end);
                    if (lsym) {
                        snprintf(buf, buf_size, ">%s,X", lsym);
                        break;
                    }
                }
                snprintf(buf, buf_size, ">$%06X,X", operand & 0xFFFFFF);
            }
            break;

        case AM_ABSOLUTE_Y_LONG:
            /* Ledger DSM-50.  The object relocates this operand and until now
             * no INDEXED addressing mode asked.  `LDA $1234,X` went straight to
             * the literal -- no `&SEGREF`, no symbol lookup at all -- so every
             * relocation on an indexed operand was dropped, and the reassembled
             * object held a fixed address where the original held a patch site.
             * Only the `&SEGREF` half is done here, and the measurement is why.
             * Adding the symbol-lookup half as well -- letting an indexed operand
             * acquire a label the way the plain absolute path does -- recovered
             * 293 relocation sites and made the ARBITER worse: linked-identical
             * did not move off 42, two modules stopped linking at all
             * (`MISC.TOOLS_ROMDataMgr`, `StdFile_sf`) and two acquired code
             * differences where there had been none.  An INTERSEG record names
             * its target segment and offset, so `&SEGREF` restates what the
             * object already says; a symbol lookup INFERS, and on an indexed
             * operand the inference is wrong often enough to cost more than it
             * pays. */
            if (symbols) {
                const struct interseg_site *isite =
                    disasm_interseg_at(ctx, addr + 1, 3);
                const char *sn = isite ? interseg_target_name(ctx, isite->seg)
                                       : NULL;
                if (sn) {
                    /* DSM-50: emit only when the operand ALREADY holds the
                     * target offset.  Where it does not, the object stores a
                     * placeholder the linker overwrites -- `listmgr`'s
                     * `upcase` keeps $FF in the bank byte of a `size=3` field
                     * -- and `&SEGREF` would compute the real value instead,
                     * which is a better image and a WORSE round trip: it breaks
                     * code-byte identity, the best-measured axis in this tree,
                     * for a byte no loaded program ever sees.  Decline rather
                     * than trade one gate for another. */
                    if ((operand & 0xFFFFFF) == (isite->toff & 0xFFFFFF) ||
                        disasm_interseg_field_linked(ctx, isite, operand, 3)) { /* LOOPX-04 */
                        snprintf(buf, buf_size, ">&SEGREF(%s,%s),Y", sn,
                                 dsm_segref_off(isite->toff));
                        break;
                    }
                }
                /* Ledger DSM-77: see the ,X form above. */
                if (isite) {
                    snprintf(buf, buf_size, ">$%06X,Y", operand & 0xFFFFFF);
                    break;
                }
            }
            if (e32_flag && operand > 0xFFFFFF) {
                snprintf(buf, buf_size, ">$%08X,Y", operand);
            } else {
            /* Ledger DSM-76.  The LONG indexed forms had no symbol lookup, so
             * a relocated `lda >addr,X` operand was always emitted as a literal.
             * `Sound/SetGCB` misses exactly one relocation and it is this.
             *
             * DSM-50 measured the same addition on the SHORT indexed forms
             * (`AM_ABSOLUTE_X`/`_Y`) and rejected it: 293 sites recovered, but
             * two modules stopped linking and two gained code differences. That
             * result stands and those modes are untouched. This is the long
             * variant, which was never measured, and it is guarded by
             * `operand_is_constant` -- so it names ONLY where the object records
             * a relocation, which reads the object rather than inferring from a
             * value that happens to match a label. */
                if (symbols && operand_may_be_named(ctx, addr, 4)) {   /* DSM-78 */
                    /* DSM-33 SUPER residual: LONG indexed orphan / mid-instr
                     * target — prefer >anchor+$delta so size=3 SUPER RELOC
                     * survives (QDAux lda >$000BC2,X class). */
                    if (dsm33_spell_anchor_delta(buf, buf_size, ctx, symbols,
                                                 dsm108_seg_rel(ctx, addr, 3, operand & 0xFFFFFF),
                                                 operand & 0xFFFFFF,
                                                 seg_base, seg_end, true)) {
                        size_t n = strlen(buf);
                        if (n + 2 < buf_size) {
                            buf[n] = ','; buf[n + 1] = 'Y'; buf[n + 2] = '\0';
                        }
                        break;
                    }
                    const char *lsym = seg_local_operand(symbols,
                                                         dsm108_seg_rel(ctx, addr, 3, operand & 0xFFFFFFu),
                                                         seg_base, seg_end);
                    if (lsym) {
                        snprintf(buf, buf_size, ">%s,Y", lsym);
                        break;
                    }
                }
                snprintf(buf, buf_size, ">$%06X,Y", operand & 0xFFFFFF);
            }
            break;

        case AM_ABSOLUTE_INDIRECT:
            if (equate_mode) {
                const char *eq = lookup_equate_name(ctx, operand & 0xFFFF, false,
                                                     hw_name_buf, sizeof(hw_name_buf));
                if (eq) { snprintf(buf, buf_size, "(%s)", eq); break; }
            }
            if (dsm116_indirect_operand(buf, buf_size, ctx, symbols, addr,
                                        operand, seg_base, seg_end, '(', ')'))
                break;
            snprintf(buf, buf_size, "($%04X)", operand & 0xFFFF);
            break;

        case AM_ABSOLUTE_INDIRECT_LONG:
            if (e32_flag && operand > 0xFFFFFF) {
                snprintf(buf, buf_size, "[$%08X]", operand);
                break;
            }
            /* Ledger DSM-116.  `[abs]` (JML) always printed a literal: the
             * relocation DSM-75 and DSM-99 keep on `(abs)` and `(abs,X)` was
             * dropped here.  SCM's `do_type_4` is `jmp [handler_addr]`. */
            if (dsm116_indirect_operand(buf, buf_size, ctx, symbols, addr,
                                        operand, seg_base, seg_end, '[', ']'))
                break;
            snprintf(buf, buf_size, "[$%04X]", operand & 0xFFFF);
            break;

        case AM_ABSOLUTE_X_INDIRECT:
            if (equate_mode) {
                const char *eq = lookup_equate_name(ctx, operand & 0xFFFF, false,
                                                     hw_name_buf, sizeof(hw_name_buf));
                if (eq) { snprintf(buf, buf_size, "(%s,X)", eq); break; }
            }
            /* Ledger DSM-75.  The indirect forms only ever tried an equate
             * and then fell through to a literal, so a relocated operand here
             * was ALWAYS lost -- `ControlMgr/CtlPatch` misses exactly one
             * relocation and it is the `jmp ($0003,X)` at its entry point, whose
             * target already carries a label.  This is DSM-50's rule ("keep
             * relocations on indexed operands") applied to the indirect modes it
             * did not cover.
             *
             * Guarded by `operand_is_constant`, which is DSM-35's rule: an
             * operand the object does not relocate is a constant and must keep
             * its value rather than acquire a label that happens to sit at that
             * address. */
            /* DSM-33 residual (2026-09-06): WindMgr `jsr (getCoords,X)` is an
             * INTERSEG size=2 on (abs,X).  DSM-77 correctly refuses to look the
             * stored offset up in THIS segment (that invents local byte_0030),
             * but then fell through to a literal and dropped the record.
             * Emit `(&SEGREF(seg,off),X)` — asmiigs now parses nested SEGREF
             * commas, and JSR/JMP promote (expr,X) to ABS_X_INDIRECT.  Prefer
             * SEGREF over a bare ENTRY name so the exact (seg,toff) round-trips
             * even when ENTRY emission is missing. */
            {
                const struct interseg_site *isite =
                    disasm_interseg_at(ctx, addr + 1, 2);
                const char *sn = isite ? interseg_target_name(ctx, isite->seg)
                                       : NULL;
                if (sn && ((operand & 0xFFFF) == (isite->toff & 0xFFFF) ||
                           disasm_interseg_field_linked(ctx, isite, operand, 2)) && /* LOOPX-04 */
                    (isite->shift == 0 || isite->shift == -16)) {
                    snprintf(buf, buf_size, "(%s(%s,%s),X)",
                             isite->shift == 0 ? "&SEGREF" : "^&SEGREF", sn,
                             dsm_segref_off(isite->toff));
                    break;
                }
            }
            if (dsm99_indirect_anchor(buf, buf_size, ctx, symbols, addr,
                                      operand, seg_base, seg_end, ",X"))
                break;
            if (symbols && !disasm_interseg_at(ctx, addr + 1, 2) &&   /* DSM-77 */
                operand_may_be_named(ctx, addr, 3)) {                /* DSM-78 */
                const char *isym = seg_local_operand(symbols, dsm108_seg_rel(ctx, addr, 2, operand & 0xFFFF),
                                                     seg_base, seg_end);
                if (isym) {
                    snprintf(buf, buf_size, "(%s,X)", isym);
                    break;
                }
            }
            snprintf(buf, buf_size, "($%04X,X)", operand & 0xFFFF);
            break;

        case AM_STACK_RELATIVE:
            snprintf(buf, buf_size, "$%02X,S", operand & 0xFF);
            break;

        case AM_SR_INDIRECT_Y:
            snprintf(buf, buf_size, "($%02X,S),Y", operand & 0xFF);
            break;

        case AM_RELATIVE:
            target = addr + 2 + (int8_t)(operand & 0xFF);
            /* Sprint 2.3: Check user symbols for branch targets */
            if (user_symbols) {
                const char *user_name = usym_get_name(user_symbols, target & 0xFFFF, 0);
                if (user_name) {
                    snprintf(buf, buf_size, "%s", user_name);
                    break;
                }
            }
            if (symbols) {
                const char *sym = seg_local_flat(symbols, target & 0xFFFF,
                                                 seg_base, seg_end);
                if (sym) { snprintf(buf, buf_size, "%s", sym); break; }
            }

            /* Ledger DSM-25.  With no symbol for the target, this used to emit
             * the target's ABSOLUTE address -- `bpl $0014`.  That address is only
             * correct in the layout the object happened to have: reassemble the
             * source and the assembler resolves $0014 against the NEW layout and
             * computes a different displacement.  Measured on `GSToolbox/QD/
             * clipping.asm`: `10 02` (skip the following LDA) came back as
             * `10 05`, which lands mid-instruction.  Silently wrong code from a
             * decompile the tool reported as clean.
             *
             * `*` is the instruction's own address, so `*+N` says what a branch
             * displacement actually means and survives any relayout. */
            {
                int disp = 2 + (int)(int8_t)(operand & 0xFF);
                if (disp >= 0) snprintf(buf, buf_size, "*+%d", disp);
                else           snprintf(buf, buf_size, "*-%d", -disp);
            }
            break;

        case AM_RELATIVE_LONG:
            target = addr + 3 + (int16_t)(operand & 0xFFFF);
            /* Audit 2026-10-24 (GSOS61-36 regression).  A cross-segment BRL stays
             * a BRL in the object and carries a cINTERSEG on its operand.  The
             * stored field is only a placeholder, so naming a local target or
             * printing `*+N` drops the record: reassembly emits no INTERSEG
             * (reloc_fidelity: 249 sites MISSING).  Spell it `&SEGREF`, which
             * asmiigs turns back into the same record on a BRL operand. */
            {
                const struct interseg_site *isite =
                    disasm_interseg_at(ctx, addr + 1, 2);
                const char *sn = (isite && isite->shift == 0)
                    ? interseg_target_name(ctx, isite->seg) : NULL;
                if (sn) {
                    snprintf(buf, buf_size, "&SEGREF(%s,%s)", sn,
                             dsm_segref_off(isite->toff));
                    break;
                }
            }
            /* Sprint 2.3: Check user symbols for branch targets */
            if (user_symbols) {
                const char *user_name = usym_get_name(user_symbols, target & 0xFFFF, 0);
                if (user_name) {
                    snprintf(buf, buf_size, "%s", user_name);
                    break;
                }
            }
            if (symbols) {
                const char *sym = seg_local_flat(symbols, target & 0xFFFF,
                                                 seg_base, seg_end);
                if (sym) { snprintf(buf, buf_size, "%s", sym); break; }
            }
            /* Ledger DSM-25: same reasoning, three-byte form. */
            {
                int disp = 3 + (int)(int16_t)(operand & 0xFFFF);
                if (disp >= 0) snprintf(buf, buf_size, "*+%d", disp);
                else           snprintf(buf, buf_size, "*-%d", -disp);
            }
            break;

        case AM_BLOCK_MOVE: {
            /* Ledger DSM-104.  Each bank byte may be relocated: a one-byte
             * record, shift -16, whose field holds the low byte of the
             * target's offset (asmiigs ASM-63 / ORCA FSntx MV3).  The source
             * names the ADDRESS -- `mvn xtra_dstat1,dstat1` -- so spell it as
             * one: a label, or `&SEGREF(seg,off)` (ASM-88).  Source order is
             * src,dst; the bytes are dst (addr+1) then src (addr+2). */
            char bk[2][128];
            for (int k = 0; k < 2; k++) {
                uint32_t fa = addr + 2 - (uint32_t)k;    /* k=0 src, k=1 dst */
                uint8_t fb = (uint8_t)(k == 0 ? (operand >> 8) & 0xFF : operand & 0xFF);
                const struct interseg_site *xs = disasm_interseg_at(ctx, fa, 1);
                const struct intraseg_site *bw = disasm_bankword_at(ctx, fa, 1);
                const char *xn = (xs && xs->size == 1 && xs->shift == -16)
                    ? interseg_target_name(ctx, xs->seg) : NULL;
                const char *ln = bw ? segment_name_at(ctx, addr) : NULL;
                const char *lab = (bw && symbols && dsm80_target_is_label(ctx, bw->tflat))
                    ? seg_local_operand(symbols, bw->val, seg_base, seg_end) : NULL;
                if (xn && fb == (uint8_t)(xs->toff & 0xFF)) {
                    snprintf(bk[k], sizeof(bk[k]), "&SEGREF(%s,%s)", xn,
                             dsm_segref_off(xs->toff));
                } else if (lab && dsm72_ok(lab) && fb == (uint8_t)(site_stored(bw) & 0xFF)) {
                    snprintf(bk[k], sizeof(bk[k]), "%s", lab);
                } else if (ln && fb == (uint8_t)(site_stored(bw) & 0xFF)) {
                    snprintf(bk[k], sizeof(bk[k]), "&SEGREF(%s,%s)", ln,
                             dsm_segref_off(bw->val));
                } else {
                    snprintf(bk[k], sizeof(bk[k]), "$%02X", fb);
                }
            }
            snprintf(buf, buf_size, "%s,%s", bk[0], bk[1]);
            break;
        }

        default:
            snprintf(buf, buf_size, "???");
            break;
    }

    /* Convert to uppercase if requested - Iteration 58: lookup table */
    if (uppercase) {
        for (char *p = buf; *p; p++) {
            *p = DISASM_TOUPPER(*p);
        }
    }
}

/* Internal function with explicit cpu_target for ext32 long,Y decoding */
int disasm_instruction_internal(const uint8_t *data, size_t size, uint32_t address,
                                const cpu_state_t *state, cpu_target_t cpu_target,
                                disasm_instr_t *out) {
    if (!data || size == 0 || !out) return -1;

    memset(out, 0, sizeof(disasm_instr_t));
    out->address = address;

    bool m_flag = state ? state->m_flag : true;
    bool x_flag = state ? state->x_flag : true;
    bool e32_flag = state ? state->e32_flag : false;

    int len = lib65816_decode(data, size, m_flag, x_flag, e32_flag,
                              cpu_target,
                              &out->mnemonic, &out->addr_mode, &out->operand);
    if (len < 0) return -1;

    out->byte_count = len;
    memcpy(out->bytes, data, len);

    if (state) {
        out->cpu_state = *state;
    }

    return len;
}

int disasm_instruction(const uint8_t *data, size_t size, uint32_t address,
                       const cpu_state_t *state, disasm_instr_t *out) {
    /* Public API: default to CPU_65816 for backward compatibility */
    return disasm_instruction_internal(data, size, address, state, CPU_65816, out);
}

/**
 * Sprint 2.2: Check if instruction is a write to memory
 */
static bool is_write_instruction(mnemonic_t mnemonic) {
    switch (mnemonic) {
        case I_STA:
        case I_STX:
        case I_STY:
        case I_STZ:
        case I_INC:  /* Read-modify-write */
        case I_DEC:
        case I_ASL:  /* Can be accumulator or memory */
        case I_LSR:
        case I_ROL:
        case I_ROR:
        case I_TSB:
        case I_TRB:
            return true;
        default:
            return false;
    }
}

char* disasm_format_instruction(const disasm_instr_t *instr, char *buf, size_t buf_size) {
    if (!instr || !buf) return buf;

    bool is_write = is_write_instruction(instr->mnemonic);

    /* Ledger DSM-07.  This was `char operand[64]`, feeding a `char buf[64]`
     * caller, so a user symbol near USYM_NAME_MAX (64) truncated: with a
     * 60-character symbol, `LDA $0900,X` came out as `lda <60 chars>` with the
     * `,X` GONE -- and an operand without its index register is a different
     * instruction.  `ad 00 09 bd 00 09 60` reassembled as `ad 00 00 ad 00 00 60`.
     *
     * Sized from USYM_NAME_MAX so the relationship stays visible, with room for
     * the `!` force-absolute prefix, `,X`/`,Y`, brackets and a bank qualifier. */
    char operand[USYM_NAME_MAX + 32];
    format_operand(operand, sizeof(operand),
                   instr->addr_mode, instr->operand, instr->address,
                   NULL, false, instr->cpu_state.e32_flag, NULL, is_write,
                   instr->cpu_state.m_flag, instr->cpu_state.x_flag,
                   0, 0, NULL, instr->mnemonic);

    /* DSM-07: truncation here silently changes the instruction, so say so.
     * snprintf returns the length it WANTED, which is how it is detected. */
    int need = snprintf(buf, buf_size, "%-4s %s",
                        lib65816_mnemonic_str(instr->mnemonic),
                        operand);
    if (need >= 0 && (size_t)need >= buf_size) {
        fprintf(stderr,
                "Warning: instruction text truncated at $%06X "
                "(needed %d bytes, had %zu): '%s'\n",
                instr->address, need + 1, buf_size, buf);
    }

    return buf;
}

/**
 * Format an instruction with user symbols (Sprint 2.3)
 * Used by output_instruction for symbol-aware formatting
 */
char* format_instruction_with_symbols(const disasm_instr_t *instr, char *buf,
                                       size_t buf_size, bool uppercase,
                                       const user_symbol_db_t *user_symbols,
                                       symbol_table_t *symbols,
                                       uint32_t seg_base, uint32_t seg_end,
                                       disasm_context_t *ctx) {
    if (!instr || !buf) return buf;

    bool is_write = is_write_instruction(instr->mnemonic);

    /* Ledger DSM-07.  THIS is the path the ASM emitter uses, and it had the same
     * 64-byte operand buffer as disasm_format_instruction: a 63-character user
     * symbol plus `,X` needs 66, so the index register was silently dropped and
     * `LDA $0900,X` became `LDA <symbol>` -- a different instruction and a
     * different length.  Measured: `ad 00 09 bd 00 09 60` reassembled as
     * `ad 00 00 ad 00 00 60`. */
    char operand[USYM_NAME_MAX + 32];
    format_operand(operand, sizeof(operand),
                   instr->addr_mode, instr->operand, instr->address,
                   symbols, uppercase, instr->cpu_state.e32_flag, user_symbols, is_write,
                   instr->cpu_state.m_flag, instr->cpu_state.x_flag,
                   seg_base, seg_end, ctx, instr->mnemonic);

    const char *mnemonic = lib65816_mnemonic_str(instr->mnemonic);
    /* DSM-07: truncation here changes the instruction; report it. */
    if (strlen(operand) + 5 >= buf_size) {
        fprintf(stderr,
                "Warning: instruction text truncated at $%06X "
                "(operand is %zu bytes, buffer is %zu)\n",
                instr->address, strlen(operand), buf_size);
    }
    if (uppercase) {
        snprintf(buf, buf_size, "%-4s %s", mnemonic, operand);
    } else {
        /* Format with lowercase mnemonic */
        char mn_buf[8];
        strncpy(mn_buf, mnemonic, sizeof(mn_buf) - 1);
        mn_buf[sizeof(mn_buf) - 1] = '\0';
        for (char *p = mn_buf; *p; p++) {
            if (*p >= 'A' && *p <= 'Z') *p += 32;
        }
        snprintf(buf, buf_size, "%-4s %s", mn_buf, operand);
    }

    return buf;
}

/*===========================================================================
 * Equate Pre-scan: walk all instructions to collect referenced equates
 *===========================================================================*/

/**
 * Determine if a function (by entry address) reads from KBD ($C000).
 * Pre-scans from the function entry to the next function boundary or RTS.
 */
bool func_reads_kbd_check(disasm_context_t *ctx, uint32_t func_addr) {
    if (!ctx || !ctx->data || func_addr < ctx->base_address) return false;
    size_t start_off = func_addr - ctx->base_address;
    if (start_off >= ctx->data_size) return false;

    /* Find the next function entry address for boundary checking */
    uint32_t end_addr = ctx->base_address + (uint32_t)ctx->data_size;
    for (size_t fi = 0; fi < ctx->func_info_count; fi++) {
        if (ctx->func_info[fi].entry > func_addr &&
            ctx->func_info[fi].entry < end_addr) {
            end_addr = ctx->func_info[fi].entry;
        }
    }
    size_t end_off = end_addr - ctx->base_address;
    if (end_off > ctx->data_size) end_off = ctx->data_size;

    /* Scan for keyboard-related I/O:
     *   LDA $C000 (AD 00 C0)  - read keyboard
     *   BIT $C000 (2C 00 C0)  - test keyboard
     *   LDA $C000,X (BD 00 C0) - indexed keyboard read
     *   BIT $C010 (2C 10 C0)  - test/clear keyboard strobe
     *   STA $C010 (8D 10 C0)  - clear keyboard strobe
     * Also count UNIQUE CMP #imm values in high-ASCII range: 4+ distinct
     * values strongly indicate a keyboard dispatch function (vs coordinate
     * bounds which reuse the same 1-2 values repeatedly). */
    uint8_t seen_vals[32];  /* bitset for values $80-$FF */
    memset(seen_vals, 0, sizeof(seen_vals));
    int data_gap = 0;  /* consecutive non-code bytes seen */
    for (size_t off = start_off; off + 2 < end_off; off++) {
        if (!(ctx->is_code[off / 8] & (1 << (off % 8)))) {
            /* Stop at data gaps (4+ non-code bytes = different function) */
            if (++data_gap >= 4) break;
            continue;
        }
        data_gap = 0;
        uint8_t opcode = ctx->data[off];
        /* Direct keyboard I/O */
        if ((opcode == 0xAD || opcode == 0x2C || opcode == 0xBD) &&
            ctx->data[off + 1] == 0x00 && ctx->data[off + 2] == 0xC0) {
            return true;
        }
        /* Keyboard strobe */
        if ((opcode == 0x2C || opcode == 0x8D) &&
            ctx->data[off + 1] == 0x10 && ctx->data[off + 2] == 0xC0) {
            return true;
        }
        /* Track unique CMP/CPX/CPY #imm values in high-ASCII range */
        if ((opcode == 0xC9 || opcode == 0xE0 || opcode == 0xC0) &&
            off + 1 < end_off) {
            uint8_t val = ctx->data[off + 1];
            if (val >= 0x81 && val <= 0xFE) {
                uint8_t idx = val - 0x80;  /* 1-126 */
                seen_vals[idx / 8] |= (1 << (idx % 8));
            }
        }
    }
    /* Count unique values in bitset */
    int unique_count = 0;
    for (int i = 0; i < 32; i++) {
        uint8_t b = seen_vals[i];
        while (b) { unique_count++; b &= (b - 1); }
    }
    /* 4+ unique high-ASCII comparisons = keyboard dispatch heuristic */
    return (unique_count >= 4);
}

void collect_equates_prescan(disasm_context_t *ctx) {
    if (!ctx || !ctx->options.emit_equates || !ctx->data) return;

    /* Pre-compute KBD access for each function (for KEY_* constant gating) */
    bool *func_kbd = NULL;
    if (ctx->func_info_count > 0) {
        func_kbd = (bool*)alloc_zero(ctx->func_info_count * sizeof(bool));
        for (size_t fi = 0; fi < ctx->func_info_count; fi++) {
            func_kbd[fi] = func_reads_kbd_check(ctx, ctx->func_info[fi].entry);
        }
    }

    char hw_buf[32];
    cpu_state_t state = ctx->cpu_state;
    uint32_t offset = 0;

    /* Track current function for KBD context */
    bool current_reads_kbd = false;
    bool was_in_code = false;  /* Track code/data transitions */

    while (offset < ctx->data_size) {
        /* Update current function index */
        uint32_t addr = ctx->base_address + offset;
        bool matched_func = false;
        for (size_t fi = 0; fi < ctx->func_info_count; fi++) {
            if (ctx->func_info[fi].entry == addr) {
                current_reads_kbd = func_kbd ? func_kbd[fi] : false;
                matched_func = true;
                break;
            }
        }

        /* Skip data regions — only code has meaningful operands */
        bool cpu_invalid = (ctx->options.cpu_strict &&
            !lib65816_validate_opcode_for_cpu(ctx->data[offset], ctx->options.cpu_target));
        bool is_code_here = false;
        if (!cpu_invalid && ctx->is_code &&
            (ctx->is_code[offset / 8] & (1 << (offset % 8)))) {
            is_code_here = true;
        }

        if (!is_code_here) {
            was_in_code = false;
            offset++;
            continue;
        }

        /* Entering code not covered by func_info → local KBD check */
        if (!was_in_code && !matched_func) {
            current_reads_kbd = func_reads_kbd_check(ctx, addr);
        }
        was_in_code = true;

        /* Decode instruction */
        mnemonic_t mnemonic;
        addr_mode_t mode;
        uint32_t operand;
        int len = lib65816_decode(ctx->data + offset,
                                   ctx->data_size - offset,
                                   state.m_flag, state.x_flag, state.e32_flag,
                                   ctx->options.cpu_target,
                                   &mnemonic, &mode, &operand);
        if (len <= 0) { offset++; continue; }

        /* Track CPU state changes (SEP/REP) */
        if (mnemonic == I_SEP) {
            if (operand & 0x20) state.m_flag = true;
            if (operand & 0x10) state.x_flag = true;
        } else if (mnemonic == I_REP) {
            if (operand & 0x20) state.m_flag = false;
            if (operand & 0x10) state.x_flag = false;
        }

        /* Determine write vs read for hardware name differentiation */
        bool is_write = (mnemonic == I_STA || mnemonic == I_STX ||
                         mnemonic == I_STY || mnemonic == I_STZ);

        /* Check operand against equate databases based on addressing mode */
        uint32_t target = 0;
        switch (mode) {
            case AM_ABSOLUTE:
            case AM_ABSOLUTE_X:
            case AM_ABSOLUTE_Y:
                target = operand & 0xFFFF;
                lookup_equate_name(ctx, target, is_write, hw_buf, sizeof(hw_buf));
                break;
            case AM_ABSOLUTE_LONG:
            case AM_ABSOLUTE_X_LONG:
            case AM_ABSOLUTE_Y_LONG:
                target = operand & 0xFFFFFF;
                lookup_equate_name(ctx, target, is_write, hw_buf, sizeof(hw_buf));
                break;
            case AM_ABSOLUTE_INDIRECT:
            case AM_ABSOLUTE_X_INDIRECT:
                target = operand & 0xFFFF;
                lookup_equate_name(ctx, target, false, hw_buf, sizeof(hw_buf));
                break;
            case AM_DIRECT_PAGE:
            case AM_DP_X:
            case AM_DP_Y:
            case AM_DP_INDIRECT:
            case AM_DP_INDIRECT_LONG:
            case AM_DP_INDIRECT_X:
            case AM_DP_INDIRECT_Y:
            case AM_DP_INDIRECT_LONG_Y:
                target = operand & 0xFF;
                lookup_equate_name(ctx, target, is_write, hw_buf, sizeof(hw_buf));
                break;
            case AM_IMMEDIATE:
            case AM_IMMEDIATE_M:
            case AM_IMMEDIATE_X: {
                /* Collect immediate constants (key codes, bitmasks).
                 * Pass KBD context so non-universal KEY_* names are only
                 * collected for functions that actually read from KBD. */
                uint8_t imm_val = (uint8_t)(operand & 0xFF);
                char imm_name_buf[32];
                const char *cname = lookup_immediate_constant(
                    imm_val, mnemonic, imm_name_buf, sizeof(imm_name_buf),
                    current_reads_kbd);
                if (cname) {
                    const char *desc = immediate_constant_desc(imm_val, mnemonic);
                    track_equate(ctx, imm_val, cname, desc, 5);
                }
                break;
            }
            default:
                break;
        }

        offset += len;
    }

    /* Track ROM equates referenced by 2-byte inline params (DW values).
     * These are external addresses like FP constants in Applesoft ROM. */
    if (ctx->call_sites) {
        for (size_t si = 0; si < ctx->call_site_count; si++) {
            call_site_t *site = &ctx->call_sites[si];
            if (!site->uses_inline_params || site->inline_param_size != 2) continue;
            uint32_t call_off = site->call_addr - ctx->base_address;
            if (!deasm_has_bytes(call_off, 5, ctx->data_size)) continue; /* EXT-04 */
            uint32_t param_off = call_off + 3; /* past the 3-byte JSR */
            uint16_t word_val = (uint16_t)ctx->data[param_off] |
                                ((uint16_t)ctx->data[param_off + 1] << 8);
            /* Only track external addresses (outside binary range) */
            if (word_val >= ctx->base_address &&
                word_val < ctx->base_address + ctx->data_size) continue;
            const apple2_rom_entry_t *entry = prodos8_lookup_rom(word_val);
            if (entry) {
                uint8_t cat = (entry->category == ROM_CAT_BASIC) ? 7 : 1;
                track_equate(ctx, word_val, entry->name, entry->description, cat);
            }
        }
    }

    free(func_kbd);
}

/*===========================================================================
 * Annotation Lookup
 *===========================================================================*/

const loop_info_t* find_loop_at(disasm_context_t *ctx, uint32_t addr) {
    for (size_t i = 0; i < ctx->loop_count; i++) {
        if (ctx->loops[i].header_addr == addr) {
            return &ctx->loops[i];
        }
    }
    return NULL;
}

const loop_info_t* find_loop_tail_at(disasm_context_t *ctx, uint32_t addr) {
    for (size_t i = 0; i < ctx->loop_count; i++) {
        if (ctx->loops[i].tail_addr == addr) {
            return &ctx->loops[i];
        }
    }
    return NULL;
}

const pattern_match_t* find_pattern_at(disasm_context_t *ctx, uint32_t addr) {
    for (size_t i = 0; i < ctx->pattern_count; i++) {
        if (ctx->patterns[i].start_addr == addr) {
            return &ctx->patterns[i];
        }
    }
    return NULL;
}

bool is_data_at(disasm_context_t *ctx, uint32_t addr) {
    if (!ctx->is_data) return false;
    uint32_t offset = addr - ctx->base_address;
    if (offset >= ctx->data_size) return false;
    return (ctx->is_data[offset / 8] & (1 << (offset % 8))) != 0;
}

const char* loop_type_str(loop_type_t type) {
    switch (type) {
        case LOOP_FOR:      return "counted loop";
        case LOOP_WHILE:    return "while loop";
        case LOOP_DO_WHILE: return "do-while loop";
        case LOOP_INFINITE: return "infinite loop";
        default:            return "loop";
    }
}

/*===========================================================================
 * Main Disassembly Entry Point
 *===========================================================================*/

void disasm_set_ai(disasm_context_t *ctx, void *ai_ctx,
                   bool name_mode, bool describe_mode) {
    if (!ctx) return;
    ctx->ai_ctx = ai_ctx;
    ctx->ai_name_mode = name_mode;
    ctx->ai_describe_mode = describe_mode;
}

/* Ledger DSM-03, the amplifier.
 *
 * asmiigs treats an undefined symbol as an external resolved to 0, warns, and
 * exits 0; it freezes the first of duplicate EQUs, warns, and exits 0. Four
 * independent defects in this file therefore funnelled into ONE outcome --
 * wrong bytes, success reported by both tools -- and none of them was visible
 * in an exit code.
 *
 * This is the backstop. Every name deasmiigs introduces (equates, `-s` symbols,
 * `.dproj` names) must appear in the emitted source as a DEFINITION if it
 * appears at all. A definition is a line whose first column is the name,
 * followed by whitespace: an `EQU`, or a label. Anything else is a reference.
 *
 * It is checked against the file rather than tracked through the emitters on
 * purpose: an emitter that forgets to define a name is exactly the bug class,
 * so bookkeeping maintained by those same emitters would agree with them.
 * Names deasmiigs did not introduce are not examined -- no guessing at whether
 * an identifier is a directive, a register or an opcode. */
enum { SC_TAB = 9, SC_LF = 10, SC_CR = 13, SC_SPACE = 32 };

/* Ledger DSM-26.  `-a` / `-b` put an address and byte columns ahead of the
 * label, so a definition is `000100  loc_000100  lda #$7F` and NOT at column
 * one.  The first cut of this check read every such line as a reference and
 * failed two fixtures in `test_cidar_recovery`, which set show_addresses.
 *
 * The prefix is accepted only as whole hex column tokens: exactly six digits
 * for the address, exactly two for a byte, and two-digit tokens only when
 * show_bytes actually asked for them -- otherwise `000100  DB  NAME` would
 * read `DB` as a byte column and call the operand a definition.  A token of
 * any other length ends the prefix, which is what keeps `ADC` out. */
static bool selfcheck_is_hex(char c) {
    return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'F') ||
           (c >= 'a' && c <= 'f');
}

static bool selfcheck_prefix_is_columns(const char *line_start, const char *p,
                                        bool addrs, bool bytes) {
    /* With no columns enabled there is no prefix to allow, and column one
     * is the whole rule -- as it was before this function existed.  Said
     * explicitly so an indented line whose first token happens to be the
     * name cannot drift into counting as a definition. */
    if (!addrs && !bytes) return false;
    const char *q = line_start;
    bool first = true;
    while (q < p) {
        if (*q == SC_SPACE || *q == SC_TAB) { q++; continue; }
        const char *tok = q;
        while (q < p && selfcheck_is_hex(*q)) q++;
        size_t len = (size_t)(q - tok);
        if (first && addrs && len == 6) { first = false; continue; }
        if (bytes && len == 2) { first = false; continue; }
        return false;
    }
    return true;
}

static bool selfcheck_name_defined(const char *text, const char *name,
                                   bool addrs, bool bytes) {
    size_t nlen = strlen(name);
    const char *p = text;
    while ((p = strstr(p, name)) != NULL) {
        const char *ls = p;
        while (ls > text && ls[-1] != SC_LF && ls[-1] != SC_CR) ls--;
        bool at_line_start = (p == ls) ||
                             selfcheck_prefix_is_columns(ls, p, addrs, bytes);
        char after = p[nlen];
        /* Ledger DSM-26.  A bare label alone on its line -- `APDOWN` with
         * nothing after it, which is how deasmiigs labels a data address --
         * is a definition, but this test demanded a space or tab and so read
         * end-of-line as "not defined".  It never showed while the check only
         * walked equates and `-s` symbols, which always carry an EQU after
         * the name; it accounted for 407 of the 412 names the first version of
         * the symbol-table walk reported. */
        if (at_line_start && (after == SC_SPACE || after == SC_TAB ||
                              after == SC_LF || after == SC_CR || after == 0))
            return true;
        p += nlen;
    }
    return false;
}

/* Ledger DSM-82.  Like selfcheck_name_defined, but only a LABEL line counts:
 * a column-one occurrence whose next token is not EQU.  (`Name EQU $xxxx` is
 * the orphan pass's own line, and this asks whether the emitter defined the
 * name a second time.) */
static bool selfcheck_label_defined(const char *text, const char *name,
                                    bool addrs, bool bytes) {
    size_t nlen = strlen(name);
    const char *p = text;
    while ((p = strstr(p, name)) != NULL) {
        const char *ls = p;
        while (ls > text && ls[-1] != SC_LF && ls[-1] != SC_CR) ls--;
        bool at_line_start = (p == ls) ||
                             selfcheck_prefix_is_columns(ls, p, addrs, bytes);
        char after = p[nlen];
        if (at_line_start && (after == SC_SPACE || after == SC_TAB ||
                              after == SC_LF || after == SC_CR || after == 0)) {
            const char *q = p + nlen;
            while (*q == SC_SPACE || *q == SC_TAB) q++;
            bool is_equ = (q[0] == 'E' || q[0] == 'e') &&
                          (q[1] == 'Q' || q[1] == 'q') &&
                          (q[2] == 'U' || q[2] == 'u') &&
                          (q[3] == SC_SPACE || q[3] == SC_TAB);
            if (!is_equ) return true;
        }
        p += nlen;
    }
    return false;
}

static bool selfcheck_ident_char(char c) {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
           (c >= '0' && c <= '9') || c == '_' || c == '~' || c == '.';
}

/* A whole-identifier match.  A plain strstr reports `L_0004` present
 * because `L_00042` is, which would make the check below fire on a name
 * the source never references.  Ledger DSM-26. */
static bool selfcheck_name_present(const char *text, const char *name) {
    size_t nlen = strlen(name);
    const char *p = text;
    while ((p = strstr(p, name)) != NULL) {
        bool lhs_ok = (p == text) || !selfcheck_ident_char(p[-1]);
        if (lhs_ok && !selfcheck_ident_char(p[nlen])) return true;
        p += nlen;
    }
    return false;
}

/* Ledger DSM-26.  The loops in selfcheck_emitted_symbols cover the names
 * deasmiigs SUBSTITUTES -- equates, `-s` symbols, `.dproj` names, all of
 * them read from a file -- and miss the much larger class it INVENTS:
 * `sub_00001F`, `loc_...`, `data_...`, the labels synthesised for branch
 * and call targets.  `GSToolbox/Patch/Patch2/sound.asm` decompiled to
 * `jsl >sub_00001F` with that label defined nowhere in the file, and the
 * run exited 0 -- so DSM-03's "a name it substituted but never defined
 * makes the run exit non-zero" held only for names with a file behind
 * them, which is not where most names come from.
 *
 * The symbol table is the right source to walk: a name in it is a name
 * the operand formatters will substitute, whoever invented it, so this
 * needs no list of prefixes to keep in step with the generators.
 *
 * Imports are excluded on their recorded type rather than their spelling:
 * an external is SUPPOSED to be referenced and not defined -- that is what
 * the linker is for -- and so are segment and macro names, which are not
 * operands at all. */
typedef struct { const char *text; unsigned undefined;
                 bool addrs; bool bytes; bool report;
                 /* Ledger DSM-59: the walk records what it reports, so a
                  * second emit pass can decline to substitute these names.
                  * This is the site that matters -- an auto-generated `loc_`
                  * label lives in the symbol table, not in the equate or
                  * project lists. */
                 disasm_context_t *ctx; } selfcheck_walk_t;

static void suppress_name(disasm_context_t *ctx, const char *n);

static bool selfcheck_symbol_cb(symbol_t *sym, void *user_data) {
    selfcheck_walk_t *w = (selfcheck_walk_t *)user_data;
    if (!sym || !sym->name || !sym->name[0]) return true;
    if (sym->type == SYM_EXTERNAL || sym->type == SYM_SEGMENT ||
        sym->type == SYM_MACRO) return true;
    if (sym->flags & SYMF_IMPORTED) return true;
    if (!selfcheck_name_present(w->text, sym->name)) return true;
    if (selfcheck_name_defined(w->text, sym->name, w->addrs, w->bytes))
        return true;
    if (w->report)
        fprintf(stderr,
                "deasmiigs: error: emitted source references '%s' ($%06X) with no "
                "definition -- the assembler would resolve it to 0\n",
                sym->name, (unsigned)sym->value);
    suppress_name(w->ctx, sym->name);
    w->undefined++;
    return true;
}

/* Blank out comment text in place, so a name that a function summary only
 * MENTIONS -- "Callees: sub_000A53" -- is not read as a reference to it.
 * Bytes are replaced rather than removed so column positions, and therefore
 * the column-1 test in selfcheck_name_defined, still hold.  Ledger DSM-26. */
static void selfcheck_blank_comments(char *text) {
    char *p = text;
    while (*p) {
        char *eol = p;
        while (*eol && *eol != SC_LF && *eol != SC_CR) eol++;
        char *cut = NULL;
        if (*p == 42) {                       /* '*' in column 1 */
            cut = p;
        } else {
            bool quoted = false;
            for (char *q = p; q < eol; q++) {
                if (*q == 39) quoted = !quoted;   /* ' */
                else if (*q == 59 && !quoted) { cut = q; break; }  /* ; */
            }
        }
        for (char *q = cut; q && q < eol; q++) *q = SC_SPACE;
        p = eol;
        while (*p == SC_LF || *p == SC_CR) p++;
    }
}

/* Ledger DSM-59.  Record a name the emitted source references but never
 * defines, so a second pass can decline to substitute it.  deasmiigs picks a
 * name at a REFERRING site by asking the symbol table, while the decision to
 * DEFINE it is taken independently by whichever emitter later walks those
 * bytes; nothing connects the two.  The list is empty on every healthy run. */
static void suppress_name(disasm_context_t *ctx, const char *n) {
    if (!ctx || !n || !n[0]) return;
    for (size_t i = 0; i < ctx->suppressed_count; i++)
        if (strcmp(ctx->suppressed_names[i], n) == 0) return;
    char **grown = (char **)realloc(ctx->suppressed_names,
                                    (ctx->suppressed_count + 1) * sizeof(char *));
    if (!grown) return;
    ctx->suppressed_names = grown;
    char *copy = strdup(n);
    if (!copy) return;
    ctx->suppressed_names[ctx->suppressed_count++] = copy;
}

/* Ledger DSM-95.  The state a walk enters a segment in.  Every walk reset to
 * the program's entry state at a boundary (the emitter) or carried the last
 * segment's state across it (the walks that simulate the emitter), so a
 * segment the tracer had entered 16/16 -- a tool function, reached through its
 * dispatch table -- was emitted 8-bit wherever no record or label contradicted
 * the width: `ADB`'s `INITSKI` opens `sep #$10 / phb / jsr / lda #ABSBIT` and
 * came out `lda #$40 / brk`.  When the tracer reached the segment's first byte
 * in exactly one state, that is the state; otherwise the entry state, as
 * before.  One function, so the walks cannot disagree about it (DSM-44). */
cpu_state_t disasm_segment_entry_state(const disasm_context_t *ctx, uint32_t off) {
    cpu_state_t st = ctx->cpu_state;
    /* A dispatch entry's state is the dispatcher's contract, and outranks
     * whatever other passes reached the byte in. */
    for (size_t i = 0; i < ctx->dispatch_entry_count; i++) {
        if (ctx->dispatch_entries[i] == off) {
            st.m_flag = st.x_flag = st.e_flag = st.e32_flag = false;
            return st;
        }
    }
    /* Ledger DSM-107: the segment's own record verdict, where it differs
     * from the program entry chosen for the whole object. */
    for (size_t i = 0; i < ctx->entry_width_count; i++) {
        if (ctx->entry_width_off[i] == off) {
            if (ctx->entry_width_wide[i])
                cpu_state_init_native(&st, false, false);
            else
                cpu_state_init(&st);
            break;
        }
    }
    if (!ctx->state_map || off >= ctx->data_size) return st;
    uint8_t m = ctx->state_map[off];
    if (m == 0 || (m & (uint8_t)(m - 1)) != 0) return st;
    uint8_t idx = 0;
    while (!(m & (1u << idx))) idx++;
    st.m_flag = (idx & 1) != 0;
    st.x_flag = (idx & 2) != 0;
    st.e32_flag = (idx & 4) != 0;
    if (!st.m_flag || !st.x_flag) st.e_flag = false;
    return st;
}

bool disasm_name_suppressed(const disasm_context_t *ctx, const char *n) {
    if (!ctx || !n) return false;
    for (size_t i = 0; i < ctx->suppressed_count; i++)
        if (strcmp(ctx->suppressed_names[i], n) == 0) return true;
    return false;
}

/* `report` false collects silently.  The first pass must not print: a name it
 * finds undefined is usually FIXED by the second pass (DSM-59), and printing
 * "error:" on a run that then exits 0 is the contradiction ledger ASM-46
 * documents -- a diagnostic nobody can act on attached to a success. */
static void selfcheck_emitted_symbols(disasm_context_t *ctx, bool report) {
    if (!ctx->options.output_file) return;   /* stdout: nothing to re-read */
    FILE *fp = fopen(ctx->options.output_file, "rb");
    if (!fp) return;
    fseek(fp, 0, SEEK_END);
    long sz = ftell(fp);
    if (sz <= 0) { fclose(fp); return; }
    char *text = (char *)malloc((size_t)sz + 1);
    if (!text) { fclose(fp); return; }
    rewind(fp);            /* ftell(END) left the cursor at EOF */
    size_t got = fread(text, 1, (size_t)sz, fp);
    text[got] = 0;
    fclose(fp);
    selfcheck_blank_comments(text);

    unsigned undefined = 0;
    for (size_t i = 0; i < ctx->used_equate_count; i++) {
        const char *n = ctx->used_equates[i].name;
        if (!n || !n[0]) continue;
        if (!selfcheck_name_present(text, n)) continue;
        if (selfcheck_name_defined(text, n, ctx->options.show_addresses,
                                   ctx->options.show_bytes)) continue;
        if (report)
            fprintf(stderr,
                    "deasmiigs: error: emitted source references '%s' ($%06X) with no "
                    "definition -- the assembler would resolve it to 0\n",
                    n, (unsigned)ctx->used_equates[i].addr);
        suppress_name(ctx, n);
        undefined++;
    }
    if (ctx->user_symbols) {
        for (size_t i = 0; i < ctx->user_symbols->count; i++) {
            const char *n = ctx->user_symbols->symbols[i].name;
            if (!n || !n[0]) continue;
            if (!selfcheck_name_present(text, n)) continue;
            if (selfcheck_name_defined(text, n, ctx->options.show_addresses,
                                   ctx->options.show_bytes)) continue;
            if (report)
                fprintf(stderr,
                        "deasmiigs: error: emitted source references user symbol '%s' "
                        "with no definition -- the assembler would resolve it to 0\n", n);
            suppress_name(ctx, n);
            undefined++;
        }
    }
    if (ctx->project) {
        for (size_t i = 0; i < ctx->project->annotation_count; i++) {
            const char *n = ctx->project->annotations[i].user_name;
            if (!n || !n[0]) continue;
            if (!selfcheck_name_present(text, n)) continue;
            if (selfcheck_name_defined(text, n, ctx->options.show_addresses,
                                   ctx->options.show_bytes)) continue;
            if (report)
                fprintf(stderr,
                        "deasmiigs: error: emitted source references project name '%s' "
                        "with no definition -- the assembler would resolve it to 0\n", n);
            suppress_name(ctx, n);
            undefined++;
        }
    }
    if (ctx->symbols) {
        selfcheck_walk_t w = { text, 0, ctx->options.show_addresses,
                               ctx->options.show_bytes, report, ctx };
        symtab_iterate(ctx->symbols, selfcheck_symbol_cb, &w);
        undefined += w.undefined;
    }
    /* Ledger ASM-156.  A RELEXPR carries the name as the source spelled it
     * (`brl exit_tool` after `ENTRY Exit_tool`), which the walk above, keyed
     * by the object's own spelling, does not look for.  A suppressed name
     * falls back to its place on a BRL and to the placeholder on a short
     * branch, as before.  Only names this object defines (an import is meant
     * to stay undefined here), and a definition in the object's spelling
     * counts (asmiigs folds case). */
    for (size_t i = 0; i < ctx->extern_site_count; i++) {
        const char *n = ctx->extern_sites[i].name;
        if (!n || !n[0] || ctx->extern_sites[i].rel_origin == 0) continue;
        const symbol_t *os = symtab_lookup(ctx->symbols, n);
        if (disasm_name_suppressed(ctx, n) || !os) continue;
        if (!selfcheck_name_present(text, n)) continue;
        if (selfcheck_name_defined(text, n, ctx->options.show_addresses,
                                   ctx->options.show_bytes) ||
            selfcheck_name_defined(text, os->name, ctx->options.show_addresses,
                                   ctx->options.show_bytes)) continue;
        if (report)
            fprintf(stderr,
                    "deasmiigs: error: emitted source branches to '%s' with no "
                    "definition\n", n);
        suppress_name(ctx, n);
        undefined++;
    }
    /* Ledger DSM-82.  A name the orphan pass emitted as `Name EQU $xxxx` that
     * ALSO has a label line is defined twice: the orphan walk (a simulation
     * of the emitter's) said the address would never be landed on, and the
     * emitter landed on it.  asmiigs binds the references to the label, so
     * the object is right by luck, but DSM-80 withheld `^Name` for it.
     * Record the address as landable and let the second pass emit no EQU. */
    if (!report && ctx->orphan_count) {
        for (size_t i = 0; i < ctx->orphan_count; i++) {
            const char *n = ctx->orphan_names[i];
            if (!n || !n[0]) continue;
            if (!selfcheck_label_defined(text, n, ctx->options.show_addresses,
                                         ctx->options.show_bytes)) continue;
            uint32_t a = ctx->orphan_addrs[i];
            if (a < ctx->base_address) continue;
            uint32_t rel = a - ctx->base_address;
            if (rel >= ctx->data_size) continue;
            if (!ctx->landable_fix)
                ctx->landable_fix = (uint8_t *)calloc((ctx->data_size + 7) / 8, 1);
            if (!ctx->landable_fix) break;
            if (!(ctx->landable_fix[rel / 8] & (1u << (rel % 8)))) {
                ctx->landable_fix[rel / 8] |= (uint8_t)(1u << (rel % 8));
                ctx->dsm82_fixups++;
            }
        }
    }
    free(text);

    if (undefined) {
        set_error("emitted source contains undefined symbol references");
        ctx->error_count += undefined;
    }
}

/* Ledger DSM-70.  Mark the bytes of a relocation the decode contradicts -- and
 * the whole mis-decoded INSTRUCTION containing them.
 *
 * Marking only the record's own bytes achieves almost nothing, which is worth
 * recording because it was measured before it was understood: both walks test
 * `is_data_at` at the CURRENT position only, so an instruction decoded at P
 * spans P..P+len-1 without ever asking whether a byte inside it is data.  The
 * two bytes get marked and the walk decodes straight over them (+26 sites
 * corpus-wide, and the module the class was diagnosed from did not move at all).
 *
 * Marking the containing instruction instead puts the mark where the walk will
 * LAND, so it resynchronises there.  Both walks share `byte_is_data_for_output`,
 * so they stay in lockstep -- DSM-44 is the row about what happens when they do
 * not. */
/* Ledger DSM-95.  Is flat offset `t + 1` an entry the tool dispatcher RTLs
 * into?  Then a record addressing `t` is `DC.L Entry-1` -- whatever the byte
 * at `t` is.  DSM-33 R4 recognised the idiom only when `t` held the previous
 * routine's `rts`/`rtl`; `ControlMgr` ends `DisposeControl` with `brl
 * CMpop4bytes`, so `KillControls-1` is that `brl`'s last byte, and the `brl`
 * was demoted to `DB` and lost its record. */
static bool dsm95_dispatch_minus_one(const disasm_context_t *ctx, size_t t) {
    for (size_t i = 0; i < ctx->dispatch_entry_count; i++)
        if ((size_t)ctx->dispatch_entries[i] == t + 1) return true;
    return false;
}

/* Ledger DSM-120.  Is flat offset `off` an exported code label (OMF GLOBAL or
 * ENTRY, type 'N')?  `Entry-1` addressing such a label is the dispatch
 * convention whatever precedes it: DSM-93's fixture puts `loc` after
 * `lda #$1234`, so `loc-1` is the immediate's high byte.  It passed only
 * while DSM-70's walk read that `lda` 8-bit, which put an instruction start
 * on the high byte; once the walk took the emitter's width the target sat
 * inside the instruction and the `lda` was demoted to `DB`. */
static bool dsm120_exported_code_label(const disasm_context_t *ctx, size_t off) {
    if (!ctx->omf) return false;
    size_t base = 0;
    for (size_t s = 0; s < ctx->omf->segment_count; s++) {
        const omf_segment_t *seg = &ctx->omf->segments[s];
        if (off >= base && off < base + seg->data_len) {
            for (size_t gi = 0; gi < seg->symbol_count; gi++) {
                const omf_symbol_t *gs = &seg->symbols[gi];
                if (gs->exported && gs->type == 'N' &&
                    base + gs->value == off)
                    return true;
            }
            return false;
        }
        base += seg->data_len;
    }
    return false;
}

/* Ledger DSM-104.  A one-byte record on either bank byte of a block move
 * (`mvn`/`mvp`, opcode $54/$44, three bytes) is that instruction's operand:
 * the record starts one or two bytes after the opcode, so DSM-70's
 * "opcode, then a field filling the rest" test called it data and the whole
 * `mvn` came out as DB, losing the record (Apple's AppleDisk5.25
 * `mvn xtra_dstat1,dstat1` into its driver_data segment). */
static bool dsm104_block_move_bank(const disasm_context_t *ctx,
                                   const uint8_t *instr_starts,
                                   const uint8_t *instr_len, size_t f, uint8_t sz) {
    if (sz != 1 || !instr_starts || !instr_len) return false;
    for (size_t back = 1; back <= 2 && f >= back; back++) {
        size_t opc = f - back;
        if ((instr_starts[opc / 8] & (1u << (opc % 8))) && instr_len[opc] == 3 &&
            (ctx->data[opc] == 0x54 || ctx->data[opc] == 0x44))
            return true;
    }
    return false;
}

static void dsm70_mark_data(disasm_context_t *ctx, const uint8_t *instr_starts,
                            const uint8_t *instr_len, size_t f, uint8_t sz) {
    size_t lo = f, hi = f + sz;
    /* Walk back to the instruction start covering `f`, if there is one. */
    for (size_t k = 0; k < 4 && f >= k + 1; k++) {
        size_t cand = f - 1 - k;
        if (!(instr_starts[cand / 8] & (1u << (cand % 8)))) continue;
        uint8_t ilen = instr_len ? instr_len[cand] : 0;
        if (ilen && cand + ilen > f) {          /* it really covers `f` */
            lo = cand;
            if (cand + ilen > hi) hi = cand + ilen;
        }
        break;
    }
    if (hi > ctx->data_size) hi = ctx->data_size;
    for (size_t b = lo; b < hi; b++) {
        ctx->is_data[b / 8] |= (uint8_t)(1u << (b % 8));
        /* `is_code` must be CLEARED, not merely counterweighted.
         * `byte_is_data_for_output` gives it precedence:
         *
         *     if (ctx->is_code && (is_code bit set)) return false;
         *
         * so setting `is_data` alone is inert exactly where this pass applies --
         * a region the flow tracer walked into and decoded as instructions.
         * That is why two earlier versions of this fix measured +26 and then
         * nothing: the marks were correct and unreachable. */
        if (ctx->is_code)
            ctx->is_code[b / 8] &= (uint8_t)~(1u << (b % 8));
    }
}


/* Ledger DSM-33 residual (2026-09-06).  size=2 reloc/interseg whose preceding
 * byte did not qualify as a forced imm16/abs16 opcode is a data field -- the
 * archetype is Tool Locator `dc.b toolNum` / `dc.w startXxx` (@startupTable).
 * Tool numbers that are valid opcodes ($12 ora (dp), $0E ASL abs, $0F ORA al,
 * $15 ora zp,X, $17 ora [dp],Y, $20 JSR, $26 ROL zp, ...) keep is_code on that
 * tag byte; DSM-70 mark_data on the record alone then leaves the emitter free
 * to decode `ora ($00)` / `asl !label` spanning the DW, and the INTERSEG is
 * lost.  is_code takes precedence over is_data (DSM-92), so the tag byte must
 * be demoted too.  Only runs on the mark_data fallthrough (imm/abs force
 * already continued).  Do not broaden abs+resync.
 *
 * Ledger DSM-95: not a one-byte instruction the walk decoded there.  It ends
 * where the record starts and swallows nothing, and the byte before a jump
 * table is its dispatch's `rts` -- `lda >tbl,x / dec a / pha / rts` came back
 * `DB $60`. */
static void dsm70_demote_size2_tag(disasm_context_t *ctx, uint8_t *instr_starts,
                                   const uint8_t *instr_len, size_t opc) {
    if (opc >= ctx->data_size) return;
    if (instr_starts && instr_len && instr_len[opc] == 1 &&
        (instr_starts[opc / 8] & (1u << (opc % 8))))
        return;
    if (ctx->is_code)
        ctx->is_code[opc / 8] &= (uint8_t)~(1u << (opc % 8));
    if (ctx->is_data)
        ctx->is_data[opc / 8] |= (uint8_t)(1u << (opc % 8));
    if (instr_starts)
        instr_starts[opc / 8] &= (uint8_t)~(1u << (opc % 8));
}

/* Ledger DSM-33 residual.  When DSM-70 finds a size=2 record whose preceding
 * byte is an M/X-width immediate opcode but the linear walk measured an
 * 8-bit length, the object is the width oracle: force a 16-bit immediate
 * instead of demoting the site to data.  QDAux's Fake* vector patches are
 * the archetype -- lda #>FakeX became DB \,\,\ and lost every
 * I2/-8 in the run once the walk entered 8-bit.  Clearing is_data and
 * setting instr_len=3 lets DSM-27/85 emit #> / #&SEGREF on the way out. */
static bool dsm70_is_imm_mx_opcode(uint8_t op) {
    switch (op) {
        case 0xA9: case 0xA2: case 0xA0: /* LDA/LDX/LDY # */
        case 0xC9: case 0xE0: case 0xC0: /* CMP/CPX/CPY # */
        case 0x29: case 0x49: case 0x09: /* AND/EOR/ORA # */
        case 0x69: case 0xE9:            /* ADC/SBC # */
            return true;
        default:
            return false;
    }
}

/* Ledger DSM-33 residual.  Absolute / abs-indexed opcodes with a fixed
 * 2-byte address field (BIT/JMP/JSR and ABS/ABS,X/ABS,Y ALU forms).  When
 * DSM-70 sees a size=2 reloc/interseg after one of these but the linear
 * walk never started an instruction there, demoting to DB swallows the
 * operand -- Epson/IW `bit SpeDens` / `bit Vsizing` INTERSEG sites become
 * `DB $2C` + ASCII noise, and JMP/JSR abs INTERSEG sites become `DB ".."`.
 * Force the 3-byte instruction instead of demoting (same resync as imm16). */
/* Only the ABS opcodes that own the I2+DB_run residual bucket
 * (Epson/IW `bit SpeDens`, JMP/JSR abs INTERSEG stubs).  A full ABS/ABS,X
 * catalog forced hundreds of honest data-table sites back to code and
 * collapsed reloc_fidelity (non-SUPER 62 -> 445). */
static bool dsm70_is_abs16_opcode(uint8_t op) {
    /* BIT abs (Epson/IW SpeDens INTERSEG) plus same-seg JMP/JSR abs whose
     * size=2 RELOC operand was lost to a 1-byte width desync (MISC Munger
     * `JMP MUNGGNRL` operand 5E decoded as `lsr abs,X`; StdFile
     * `jsr DoDInfoCall` same class). Force ONLY via dsm70_force_imm16 —
     * no fall-through resync (that regressed non-SUPER 62->127+). Covering
     * swallow demote is applied at each force call site. */
    return op == 0x2C; /* BIT abs only. JMP/JSR abs SUPER: PHD;TSC;SEC;SBC 16/16 + NextDrive2 GLOBAL seed (JMP/JSR in this predicate cost non-SUPER IMM:brk). */
}

/* Ledger DSM-106.  The shifts a size-1 record after an immediate opcode can
 * carry when it is that immediate's whole one-byte operand: the bank byte
 * (`#^E`, shift -16, DSM-33), the low byte (`#<E`, shift 0) and the high
 * byte (`#>E`, shift -8).  Each says the immediate is one byte wide, so a
 * 16-bit walk that reads it as three contradicts the object the same way.
 * NetBoot's `ldx #<Str / ldy #>Str` decoded native was demoted to DB. */
static bool dsm106_byte_window_shift(int8_t shift) {
    return shift == -16 || shift == 0 || shift == -8;
}

static void dsm70_force_imm16(disasm_context_t *ctx, uint8_t *instr_starts,
                              uint8_t *instr_len, size_t opc, uint8_t sz) {
    if (!instr_starts || opc >= ctx->data_size) return;
    if (opc + 1u + sz > ctx->data_size) return;
    instr_starts[opc / 8] |= (uint8_t)(1u << (opc % 8));
    if (instr_len) instr_len[opc] = (uint8_t)(1u + sz);
    for (size_t k = 1; k <= sz; k++) {
        size_t f = opc + k;
        instr_starts[f / 8] &= (uint8_t)~(1u << (f % 8));
    }
    for (size_t k = 0; k < 1u + sz; k++) {
        size_t f = opc + k;
        if (ctx->is_data)
            ctx->is_data[f / 8] &= (uint8_t)~(1u << (f % 8));
        if (ctx->is_code)
            ctx->is_code[f / 8] |= (uint8_t)(1u << (f % 8));
    }
}



/* Ledger DSM-35.  Mark every image byte an OMF relocation covers.  The object
 * is the only thing that knows which operands are addresses: one it relocates
 * is an address, one it does not is a constant.  Built once, straight from the
 * records, with no heuristic in it. */
static void build_reloc_cover(disasm_context_t *ctx) {
    if (!ctx->omf || ctx->data_size == 0) return;
    size_t nbytes = (ctx->data_size + 7) / 8;
    ctx->reloc_cover = (uint8_t *)calloc(nbytes, 1);
    if (!ctx->reloc_cover) return;
    ctx->rec_start_size = (uint8_t *)calloc(ctx->data_size, 1);   /* DSM-85 */

    size_t seg_base = 0;
    for (size_t s = 0; s < ctx->omf->segment_count; s++) {
        omf_segment_t *seg = &ctx->omf->segments[s];
        if (seg->data_len == 0) continue;
        for (size_t r = 0; r < seg->reloc_count; r++) {
            uint32_t off = seg->relocs[r].offset;
            uint8_t  sz  = seg->relocs[r].size;
            if (ctx->rec_start_size && seg_base + off < ctx->data_size)
                ctx->rec_start_size[seg_base + off] = sz;
            /* Ledger DSM-52: remember the SITE and its target, not merely that
             * the bytes are covered.  A cRELOC's `value` is segment-relative,
             * so the target's flat address is `seg_base + value` -- the same
             * two address spaces DSM-31 and DSM-38 are about.  Only shift-0
             * sites are recorded: a shifted one (`shift=-16`, the bank byte) is
             * one BYTE of an address and no data directive can express it. */
            if (seg->relocs[r].shift == 0 &&
                (sz == 2 || sz == 3 || sz == 4)) {
                struct intraseg_site *ns = (struct intraseg_site *)realloc(
                    ctx->intraseg_sites,
                    (ctx->intraseg_site_count + 1) * sizeof(*ns));
                if (ns) {
                    ctx->intraseg_sites = ns;
                    ns[ctx->intraseg_site_count].flat =
                        (uint32_t)(seg_base + off);
                    ns[ctx->intraseg_site_count].tflat =
                        (uint32_t)(seg_base + seg->relocs[r].value);
                    ns[ctx->intraseg_site_count].val = seg->relocs[r].value;
                    ns[ctx->intraseg_site_count].size = sz;
                    ns[ctx->intraseg_site_count].org = seg->org;
                    ctx->intraseg_site_count++;
                }
            }
            /* Ledger DSM-80.  A `shift=-16` record is the BANK WORD of an
             * address -- `pea ^Label`, `lda #^Label`.  asmiigs stores the
             * unshifted offset in the field, so the bytes are identical to
             * `pea Label` and only the record says which it is.  Naming the
             * value without the `^` re-emitted 361 of these as low-word
             * patches: byte-identical objects, wrong linked images. */
            if ((int8_t)seg->relocs[r].shift == -16 && (sz == 1 || sz == 2)) {
                struct intraseg_site *ns = (struct intraseg_site *)realloc(
                    ctx->bankword_sites,
                    (ctx->bankword_site_count + 1) * sizeof(*ns));
                if (ns) {
                    ctx->bankword_sites = ns;
                    ns[ctx->bankword_site_count].flat =
                        (uint32_t)(seg_base + off);
                    ns[ctx->bankword_site_count].tflat =
                        (uint32_t)(seg_base + seg->relocs[r].value);
                    ns[ctx->bankword_site_count].val = seg->relocs[r].value;
                    ns[ctx->bankword_site_count].size = sz;
                    ns[ctx->bankword_site_count].org = seg->org;
                    ctx->bankword_site_count++;
                }
            }
            /* Ledger DSM-33 / ASM-SELECT.  `shift=-8` is the high-byte window
             * of an address -- `lda #>Label`.  asmiigs keeps the full target in
             * the cRELOC value and stores (target>>8) in the field (often 0 for
             * small offsets).  Kept apart from intraseg_sites (shift 0) and
             * bankword_sites (shift -16). */
            /* Ledger ASM-66: `shift=+8` too -- `pea AnRTL-1<<8`, the low
             * half of an RTL frame.  asmiigs emitted that as a shift-0 record
             * of the shifted value until ASM-66. */
            if (((int8_t)seg->relocs[r].shift == -8 ||
                 (int8_t)seg->relocs[r].shift == 8) && sz == 2) {
                struct intraseg_site *ns = (struct intraseg_site *)realloc(
                    ctx->selector_sites,
                    (ctx->selector_site_count + 1) * sizeof(*ns));
                if (ns) {
                    ctx->selector_sites = ns;
                    ns[ctx->selector_site_count].flat =
                        (uint32_t)(seg_base + off);
                    ns[ctx->selector_site_count].tflat =
                        (uint32_t)(seg_base + seg->relocs[r].value);
                    ns[ctx->selector_site_count].val = seg->relocs[r].value;
                    ns[ctx->selector_site_count].size = sz;
                    ns[ctx->selector_site_count].org = seg->org;
                    ns[ctx->selector_site_count].shift =
                        (int8_t)seg->relocs[r].shift;
                    ctx->selector_site_count++;
                }
            }
            /* Ledger DSM-64.  The 65816 has NO four-byte operand: every
             * addressing mode takes 0, 1, 2 or 3 bytes.  So a size-4
             * relocation record cannot be an instruction operand -- it is a
             * four-byte address stored as DATA, and the object is stating that
             * outright.
             *
             * Decoding it as code is what produced DSM-57's fabrications.
             * `PrintMgr/printmgr` segment 22 carries `$F5 size=4 off=$0006`;
             * deasmiigs decoded offset 6 as `lsr !LoadSomething` (three bytes,
             * operand at $07..$08), so the reassembly emitted `F5 size=2` at
             * $0007 and the original's record at $0006 vanished -- ONE record
             * yielding both a lost site and an invented one, which is why the
             * two counts always moved together.
             *
             * No guard on NAMING could fix that: those bytes really are
             * relocated, so naming the operand was correct given the decode.
             * The error is upstream, so the mark goes here.  `detect_data_regions`
             * allocates only when this is NULL and otherwise ORs bits in, so a
             * mark set here survives it. */
            if (sz == 4) {
                if (!ctx->is_data)
                    ctx->is_data = (uint8_t *)calloc((ctx->data_size + 7) / 8, 1);
                if (ctx->is_data) {
                    for (uint8_t k = 0; k < 4; k++) {
                        size_t f = seg_base + off + k;
                        if (f < ctx->data_size)
                            ctx->is_data[f / 8] |= (uint8_t)(1u << (f % 8));
                    }
                }
            }
            for (uint8_t k = 0; k < sz; k++) {
                size_t f = seg_base + off + k;
                if (f < ctx->data_size) {
                    ctx->reloc_cover[f / 8] |= (uint8_t)(1u << (f % 8));
                    ctx->has_reloc_info = true;
                }
            }
        }
        for (size_t r = 0; r < seg->interseg_count; r++) {
            uint32_t off = seg->intersegs[r].offset;
            uint8_t  sz  = seg->intersegs[r].size;
            if (ctx->rec_start_size && seg_base + off < ctx->data_size)
                ctx->rec_start_size[seg_base + off] = sz;              /* DSM-85 */
            /* Ledger DSM-32: remember the SITE, not merely that it is covered,
             * so an operand can be emitted as `&SEGREF(segment, offset)`. */
            {
                struct interseg_site *ns = (struct interseg_site *)realloc(
                    ctx->interseg_sites,
                    (ctx->interseg_site_count + 1) * sizeof(*ns));
                if (ns) {
                    ctx->interseg_sites = ns;
                    ns[ctx->interseg_site_count].flat = (uint32_t)(seg_base + off);
                    ns[ctx->interseg_site_count].toff = seg->intersegs[r].seg_offset;
                    ns[ctx->interseg_site_count].seg  = seg->intersegs[r].seg_num;
                    ns[ctx->interseg_site_count].size = sz;
                    ns[ctx->interseg_site_count].shift =
                        (int8_t)seg->intersegs[r].shift;   /* DSM-80 */
                    ctx->interseg_site_count++;
                }
            }
            for (uint8_t k = 0; k < sz; k++) {
                size_t f = seg_base + off + k;
                if (f < ctx->data_size) {
                    ctx->reloc_cover[f / 8] |= (uint8_t)(1u << (f % 8));
                    ctx->has_reloc_info = true;
                }
            }
        }
        /* Ledger DSM-94.  An expression record naming an external symbol
         * is as much an address as a cRELOC, and says where its field starts
         * and how wide it is -- width evidence (DSM-85) for `lda #DataW`, and
         * the name the operand must carry back. */
        for (size_t r = 0; r < seg->extern_ref_count; r++) {
            const omf_extern_ref_t *xr = &seg->extern_refs[r];
            uint32_t off = xr->offset;
            uint8_t  sz  = xr->size;
            if (xr->name2[0] || sz < 1 || sz > 4) continue;
            if (ctx->rec_start_size && seg_base + off < ctx->data_size)
                ctx->rec_start_size[seg_base + off] = sz;
            struct extern_site *ns = (struct extern_site *)realloc(
                ctx->extern_sites, (ctx->extern_site_count + 1) * sizeof(*ns));
            if (ns) {
                ctx->extern_sites = ns;
                ns[ctx->extern_site_count].flat = (uint32_t)(seg_base + off);
                ns[ctx->extern_site_count].addend = xr->addend;
                ns[ctx->extern_site_count].name = xr->name;
                ns[ctx->extern_site_count].size = sz;
                ns[ctx->extern_site_count].shift = (int8_t)xr->shift;
                ns[ctx->extern_site_count].rel_origin = xr->rel_origin;
                ctx->extern_site_count++;
            }
            /* DSM-64's rule: no 65816 operand is four bytes wide. */
            if (sz == 4) {
                if (!ctx->is_data)
                    ctx->is_data = (uint8_t *)calloc((ctx->data_size + 7) / 8, 1);
                if (ctx->is_data) {
                    for (uint8_t k = 0; k < 4; k++) {
                        size_t f = seg_base + off + k;
                        if (f < ctx->data_size)
                            ctx->is_data[f / 8] |= (uint8_t)(1u << (f % 8));
                    }
                }
            }
            for (uint8_t k = 0; k < sz; k++) {
                size_t f = seg_base + off + k;
                if (f < ctx->data_size) {
                    ctx->reloc_cover[f / 8] |= (uint8_t)(1u << (f % 8));
                    ctx->has_reloc_info = true;
                }
            }
        }
        seg_base += seg->data_len;
    }

}

/* True when the object says these bytes are NOT an address.  False whenever
 * nothing is known -- a raw binary carries no relocations at all, and silence
 * there means ignorance, not evidence. */
/* Ledger DSM-32.  The INTERSEG record whose patched bytes START at `addr`.
 * Matched on the start and the size, not on containment: an operand emitted as
 * `&SEGREF` replaces exactly the bytes the record patches, and a partial overlap
 * would mean the disassembly and the object disagree about where the operand is,
 * in which case emitting a reference would be a guess. */
/* Ledger DSM-52.  The `$F5` cRELOC whose patched bytes START at `addr`, matched
 * on start and size exactly, for the same reason its intersegment sibling is: a
 * partial overlap means the disassembly and the object disagree about where the
 * operand is, and emitting a reference would then be a guess. */
const struct intraseg_site *disasm_intraseg_at(disasm_context_t *ctx,
                                               uint32_t addr, int len) {
    if (!ctx || !ctx->intraseg_sites) return NULL;
    if (addr < ctx->base_address) return NULL;
    uint32_t f = addr - ctx->base_address;
    for (size_t i = 0; i < ctx->intraseg_site_count; i++) {
        if (ctx->intraseg_sites[i].flat == f &&
            (len <= 0 || ctx->intraseg_sites[i].size == (uint8_t)len))
            return &ctx->intraseg_sites[i];
    }
    return NULL;
}
const struct intraseg_site *disasm_bankword_at(disasm_context_t *ctx,
                                               uint32_t addr, int len) {
    if (!ctx || !ctx->bankword_sites) return NULL;
    if (addr < ctx->base_address) return NULL;
    uint32_t f = addr - ctx->base_address;
    for (size_t i = 0; i < ctx->bankword_site_count; i++) {
        if (ctx->bankword_sites[i].flat == f &&
            (len <= 0 || ctx->bankword_sites[i].size == (uint8_t)len))
            return &ctx->bankword_sites[i];
    }
    return NULL;
}
const struct intraseg_site *disasm_selector_at(disasm_context_t *ctx,
                                              uint32_t addr, int len) {
    if (!ctx || !ctx->selector_sites) return NULL;
    if (addr < ctx->base_address) return NULL;
    uint32_t f = addr - ctx->base_address;
    for (size_t i = 0; i < ctx->selector_site_count; i++) {
        if (ctx->selector_sites[i].flat == f &&
            (len <= 0 || ctx->selector_sites[i].size == (uint8_t)len))
            return &ctx->selector_sites[i];
    }
    return NULL;
}
uint32_t disasm_flat_seg_base(const disasm_context_t *ctx, uint32_t flat_off) {
    if (!ctx || !ctx->seg_boundaries) return 0;
    uint32_t base = 0;
    for (size_t i = 0; i < ctx->seg_boundary_count; i++) {
        if (ctx->seg_boundaries[i].offset > flat_off) break;
        base = ctx->seg_boundaries[i].offset;
    }
    return base;
}
uint32_t disasm_flat_seg_end(const disasm_context_t *ctx, uint32_t flat_off) {
    if (!ctx) return 0;
    if (!ctx->seg_boundaries) return (uint32_t)ctx->data_size;
    uint32_t end = (uint32_t)ctx->data_size;
    for (size_t i = 0; i < ctx->seg_boundary_count; i++) {
        const seg_boundary_t *b = &ctx->seg_boundaries[i];
        if (b->length && flat_off >= b->offset && flat_off < b->offset + b->length)
            end = b->offset + b->length;
    }
    return end;
}
const struct interseg_site *disasm_interseg_at(disasm_context_t *ctx,
                                               uint32_t addr, int len) {
    if (!ctx || !ctx->interseg_sites) return NULL;
    if (addr < ctx->base_address) return NULL;
    uint32_t f = addr - ctx->base_address;
    for (size_t i = 0; i < ctx->interseg_site_count; i++) {
        if (ctx->interseg_sites[i].flat == f &&
            (len <= 0 || ctx->interseg_sites[i].size == (uint8_t)len))
            return &ctx->interseg_sites[i];
    }
    return NULL;
}
/* disasm_extern_at without DSM-59's suppression (ASM-156's fallback). */
static const struct extern_site *dsm156_extern_at_raw(const disasm_context_t *ctx,
                                                      uint32_t addr, int len) {
    if (!ctx || !ctx->extern_sites || addr < ctx->base_address) return NULL;
    uint32_t f = addr - ctx->base_address;
    for (size_t i = 0; i < ctx->extern_site_count; i++)
        if (ctx->extern_sites[i].flat == f &&
            (len <= 0 || ctx->extern_sites[i].size == (uint8_t)len))
            return &ctx->extern_sites[i];
    return NULL;
}

const struct extern_site *disasm_extern_at(const disasm_context_t *ctx,
                                           uint32_t addr, int len) {
    if (!ctx || !ctx->extern_sites) return NULL;
    if (addr < ctx->base_address) return NULL;
    uint32_t f = addr - ctx->base_address;
    for (size_t i = 0; i < ctx->extern_site_count; i++) {
        if (ctx->extern_sites[i].flat == f &&
            (len <= 0 || ctx->extern_sites[i].size == (uint8_t)len)) {
            /* DSM-59's second pass: a name the first pass referenced and
             * nothing defined -- an object that also exports it from a
             * segment the emitter writes no label for -- falls back to the
             * placeholder, as any other suppressed name does. */
            if (disasm_name_suppressed(ctx, ctx->extern_sites[i].name))
                return NULL;
            return &ctx->extern_sites[i];
        }
    }
    return NULL;
}
void disasm_extern_spell(char *buf, size_t buf_size, const struct extern_site *x) {
    if (x->addend > 0)
        snprintf(buf, buf_size, "%s+%ld", x->name, (long)x->addend);
    else if (x->addend < 0)
        snprintf(buf, buf_size, "%s-%ld", x->name, -(long)x->addend);
    else
        snprintf(buf, buf_size, "%s", x->name);
}
/* LOOPX-04.  The DSM-49/50/81 placeholder guard -- emit `&SEGREF` only when the
 * stored field already holds the target -- was written against OBJECTS, where
 * asmiigs stores the record's unshifted offset.  A LINKED load file does not:
 * linkiigs patches every INTERSEG field with the target's link-time address
 * (`assigned_addr + seg_offset`, then the record's shift), which for its
 * contiguous layout is exactly the target's address in deasmiigs's own flat
 * image.  So a `lda #helper` that the load file relocates with `$F6 seg=2
 * segoff=$0010` holds `$001E`, not `$0010`, and every guarded site declined
 * to a literal and the relinked image lost the record.  `--coverage` hid it:
 * `operand_is_observed` waived the guard for executed instructions.
 *
 * This is the second accepted form.  Re-emitting `&SEGREF` reproduces it: the
 * reassembled object stores `toff` and relinking writes the same resolved
 * value back.  A one-byte, unshifted field is a direct-page offset linkiigs
 * computes separately, so it is not claimed here. */
bool disasm_interseg_field_linked(const disasm_context_t *ctx,
                                  const struct interseg_site *s,
                                  uint32_t stored, int nbytes) {
    if (!ctx || !s || !ctx->omf || nbytes < 1 || nbytes > 4) return false;
    if (s->seg == 0 || (size_t)s->seg > ctx->omf->segment_count) return false;
    if (nbytes == 1 && s->shift == 0) return false;
    uint64_t tflat = 0;
    for (size_t i = 0; i + 1 < (size_t)s->seg; i++)
        tflat += ctx->omf->segments[i].data_len;
    uint64_t mask = (nbytes >= 4) ? 0xFFFFFFFFull
                                  : ((1ull << (8 * nbytes)) - 1);
    /* A target beyond its own segment is not a placement this layout made. */
    if (s->toff <= ctx->omf->segments[s->seg - 1].data_len) {
        uint64_t v = (uint64_t)ctx->base_address + tflat + s->toff;
        if (s->shift < 0)      v >>= (unsigned)(-s->shift);
        else if (s->shift > 0) v <<= (unsigned)s->shift;
        if ((v & mask) == ((uint64_t)stored & mask)) return true;
    }
    /* Ledger DSM-128.  The third accepted form: an OBJECT's field into an
     * ORG'd segment holds that segment's ORG plus the offset (asmiigs,
     * OMF_ADDRESS_CONVENTIONS.md) -- GQuit's `sta >save_area,X` into
     * `seg_e1` (ORG $E1D200) holds $E1D7E5 for `segoff=$05E5`.  `&SEGREF`
     * reassembles to the same field. */
    uint32_t org = ctx->omf->segments[s->seg - 1].org;
    if (org) {
        /* Ledger DSM-132.  32-bit, as the loader adds: a cross-segment
         * difference (GQuit `lda #e1_end-b0e1_obj_pstn-1`) has a target
         * offset that wraps negative, $FF1E3783 into ORG $E1D200 -> $0983,
         * and asmiigs writes the same record for that `&SEGREF`. */
        uint64_t w = (uint32_t)(org + s->toff);
        /* A bank word (`ldy #^save_area`, shift=-16) keeps the UNSHIFTED
         * value in its field (DSM-80): $D75E for ORG $E1D200 + $055E. */
        if (s->shift == -16 && (w & mask) == ((uint64_t)stored & mask))
            return true;
        if (s->shift < 0)      w >>= (unsigned)(-s->shift);
        else if (s->shift > 0) w <<= (unsigned)s->shift;
        if ((w & mask) == ((uint64_t)stored & mask)) return true;
    }
    /* Ledger DSM-139.  The fourth accepted form: a SUPER INTERSEG1-12 site
     * ($F7 subtype $02-$0D, Apple Relocation.a Do_SUPER) carries its target IN
     * the 3-byte field -- the offset in the low word, the segment number in the
     * third byte -- so `lda >helper,X` into segment 2 holds $020010.  The
     * linker writes that field back from `&SEGREF`. */
    if (nbytes == 3 && s->shift == 0 && s->toff <= 0xFFFF &&
        (stored & 0xFFFF) == (s->toff & 0xFFFF) &&
        ((stored >> 16) & 0xFF) == (uint32_t)(s->seg & 0xFF))
        return true;
    /* Ledger LNK-38.  The fifth: a single INTERSEG site of a LOAD file holds
     * zero, as MPW LinkIIGS writes it (all 438 such sites in Apple's shipped
     * files) and linkiigs now does; relinking `&SEGREF` writes zero back.  An
     * object's zero is a placeholder DSM-50 declines, so only a file with no
     * GLOBAL or external reference in any segment -- a load file -- qualifies. */
    if (((uint64_t)stored & mask) == 0) {
        bool load_file = true;
        for (size_t i = 0; i < ctx->omf->segment_count && load_file; i++)
            if (ctx->omf->segments[i].symbol_count || ctx->omf->segments[i].extern_ref_count)
                load_file = false;
        if (load_file) return true;
    }
    return false;
}
/* Ledger DSM-39.  The same evidence addressed by the FIRST byte -- a data
 * directive has no opcode to step past. */
bool disasm_bytes_unrelocated(disasm_context_t *ctx, uint32_t addr, int len) {
    if (!ctx || !ctx->has_reloc_info || !ctx->reloc_cover) return false;
    if (addr < ctx->base_address) return false;
    for (int b = 0; b < len; b++) {
        size_t f = (size_t)(addr - ctx->base_address) + (size_t)b;
        if (f >= ctx->data_size) return false;
        if (ctx->reloc_cover[f / 8] & (1u << (f % 8))) return false;
    }
    return true;
}

static bool operand_is_constant(disasm_context_t *ctx, uint32_t addr, int len) {
    return disasm_bytes_unrelocated(ctx, addr + 1, len - 1);
}

int disasm_execute(disasm_context_t *ctx) {
    if (!ctx) return -1;

    /* Load input */
    if (load_input(ctx) < 0) {
        ctx->error_count++;
        return -1;
    }

    if (ctx->options.coverage_plan_file) return coverage_export_plan(ctx);
    if (ctx->options.coverage_runtime_segments) {
        fprintf(stderr, "Error: --runtime-segments requires --coverage-plan\n");
        return -1;
    }
    if (ctx->options.coverage_file && !ctx->options.trace_flow) {
        fprintf(stderr, "Error: --coverage requires flow tracing\n");
        return -1;
    }

    build_reloc_cover(ctx);

    /* Open output */
    if (ctx->options.output_file) {
        ctx->output = fopen(ctx->options.output_file, "w");
        if (!ctx->output) {
            set_error("Cannot create output file");
            ctx->error_count++;
            return -1;
        }
    } else {
        ctx->output = stdout;
    }

    /* Note: External symbols already loaded in disasm_init() via usym_load() */

    /* Sprint 6.4: Auto-load project file if it exists alongside the input binary.
     * This enables iterative refinement: user annotations and analysis results
     * from previous runs are loaded and applied to the current disassembly.
     * Only auto-load if no project was explicitly specified via --project-file. */
    if (!ctx->project && ctx->options.input_file) {
        char proj_path[512];
        snprintf(proj_path, sizeof(proj_path), "%s.dproj", ctx->options.input_file);
        /* Silently check if file exists before calling project_load,
         * which prints an error message on open failure. */
        FILE *proj_check = fopen(proj_path, "r");
        if (proj_check) {
            fclose(proj_check);
            ctx->project = project_load(proj_path);
            /* Ledger DSM-05: announce this unconditionally. The sidecar renames
             * symbols in the recovered source and therefore changes the bytes it
             * reassembles to; a load that alters the output must not be silent
             * merely because the run is quiet. */
            if (ctx->project) {
                size_t file_count, annot_count, renamed_count, comment_count;
                project_get_stats(ctx->project, &file_count, &annot_count,
                                  &renamed_count, &comment_count);
                fprintf(stderr, "Auto-loaded project: %s (%zu annotations, %zu renames)\n",
                        proj_path, annot_count, renamed_count);
            }
        }
    }

    /* Perform code flow analysis if requested */
    if (ctx->options.trace_flow) {
        uint32_t entry = ctx->options.entry_point ? ctx->options.entry_point
                                                  : ctx->base_address;

        /* Narrow OMF GLOBAL seed: lda #imm16 / ldy #imm16 / ... / jsr abs with
         * size=2 reloc within 16 bytes (StdFile NextDrive2). Native 16/16 before
         * emulation entry trace. */
        if (ctx->omf && ctx->rec_start_size) {
            size_t seg_base_off = 0;
            for (size_t s = 0; s < ctx->omf->segment_count; s++) {
                omf_segment_t *seg = &ctx->omf->segments[s];
                if (seg->data_len == 0) continue;
                for (size_t gi = 0; gi < seg->symbol_count; gi++) {
                    const omf_symbol_t *gs = &seg->symbols[gi];
                    if (!gs->exported || gs->type != 'N') continue;
                    uint32_t off = (uint32_t)seg_base_off + gs->value;
                    if (!deasm_has_bytes(off, 17, ctx->data_size)) continue; /* EXT-04: OMF value may wrap */
                    if (ctx->data[off] != 0xA9 || ctx->data[off + 3] != 0xA0)
                        continue;
                    bool near_jsr = false;
                    for (uint32_t k = off + 6; k <= off + 16 && k < ctx->data_size; k++) {
                        if (ctx->rec_start_size[k] != 2) continue;
                        uint8_t pop = ctx->data[k - 1];
                        if (pop == 0x20 || pop == 0x4C) { near_jsr = true; break; }
                    }
                    if (!near_jsr) continue;
                    cpu_state_t gst;
                    cpu_state_init_native(&gst, false, false);
                    uint32_t gaddr = ctx->base_address + off;
                    add_target(ctx, gaddr);
                    trace_code_flow(ctx, gaddr, gst);
                }
                seg_base_off += seg->data_len;
            }
        }

        /* Ledger DSM-95.  A long pointer to ONE BEFORE an exported code label
         * is the RTL-dispatch idiom (`DC.L Proc-1`, DSM-93) -- a tool's
         * function table -- and its target is an entry.  Seeding EVERY code-
         * kind segment was rejected (DSM-86) because a PROC can be a table;
         * nothing dispatches into a table by RTL.  `WindMgr`'s `StartDrawing`
         * and its siblings were reached only this way and stayed `DB` runs.
         *
         * The state is not inferred: the tool dispatcher forces full native
         * mode (`rep #$30` at tl.asm's GluJoin) before it RTLs into a
         * function.  And it runs FIRST, because every later seed skips a byte
         * already visited: traced afterwards, an entry an 8-bit heuristic pass
         * had walked kept that pass's decode and labels (`Scrap`'s
         * `ShowClipboard` read `ldx #$2904 / jsl $E10000` as `ldx #$04 /
         * and #$22 / brk`, and named a block after the `brk`). */
        if (ctx->omf && ctx->seg_boundaries) {
            size_t seg_base_off = 0;
            for (size_t s = 0; s < ctx->omf->segment_count; s++) {
                omf_segment_t *seg = &ctx->omf->segments[s];
                if (seg->data_len == 0) continue;
                /* Two passes over the segment: the first counts entries that
                 * name an exported label, the second -- once a segment has
                 * shown itself a dispatch table -- admits its unlabelled
                 * siblings too.  `ControlMgr`'s `KillControls` is an ORCA
                 * `ENTRY` without `EXPORT`: the record resolved inside the
                 * file and the object carries no GLOBAL for it. */
                size_t labelled = 0;
                for (int pass = 0; pass < 2; pass++)
                for (size_t r = 0; r < seg->interseg_count; r++) {
                    const omf_interseg_t *is = &seg->intersegs[r];
                    if (is->size < 3 || is->shift != 0) continue;
                    if (pass == 1 && (labelled < 4 || is->size != 4)) continue;
                    size_t site = seg_base_off + is->offset;
                    if (site >= ctx->data_size) continue;
                    /* An operand is a call or a load, not a table entry. */
                    if (site > 0 && ctx->is_code &&
                        (ctx->is_code[(site - 1) / 8] & (1u << ((site - 1) % 8))))
                        continue;
                    uint32_t want = is->seg_offset + 1u;
                    if (is->size == 3) want &= 0xFFFFFFu;
                    const omf_segment_t *tseg = NULL;
                    for (size_t t = 0; t < ctx->omf->segment_count && !tseg; t++)
                        if (ctx->omf->segments[t].seg_num == is->seg_num)
                            tseg = &ctx->omf->segments[t];
                    bool entry_label = false;
                    for (size_t gi = 0; tseg && gi < tseg->symbol_count; gi++) {
                        const omf_symbol_t *gs = &tseg->symbols[gi];
                        if (gs->exported && gs->type == 'N' && gs->value == want) {
                            entry_label = true;
                            break;
                        }
                    }
                    if (pass == 0) {
                        if (!entry_label) continue;
                        labelled++;
                    } else if (entry_label) {
                        continue;                     /* seeded on pass 0 */
                    }
                    size_t tso = 0, tsl = 0;
                    if (!omf_segment_num_to_unified_offset(ctx, is->seg_num,
                                                           &tso, &tsl)) continue;
                    if (want >= tsl) continue;
                    cpu_state_t dst;
                    cpu_state_init_native(&dst, false, false);
                    uint32_t daddr = ctx->base_address + (uint32_t)(tso + want);
                    uint32_t *nd = (uint32_t *)realloc(
                        ctx->dispatch_entries,
                        (ctx->dispatch_entry_count + 1) * sizeof(*nd));
                    if (nd) {
                        ctx->dispatch_entries = nd;
                        ctx->dispatch_entries[ctx->dispatch_entry_count++] =
                            (uint32_t)(tso + want);
                    }
                    add_target(ctx, daddr);
                    trace_code_flow(ctx, daddr, dst);
                }
                seg_base_off += seg->data_len;
            }
        }

        trace_code_flow(ctx, entry, ctx->cpu_state);

        /* Determine CPU state for remaining targets and heuristic entries.
         * If the entry point begins with CLC/XCE, the program runs in native
         * mode. Check for a following REP to determine M/X flags. */
        cpu_state_t target_state = detect_entry_cpu_state(ctx, entry);
        /* Ledger DSM-95.  An object the tool dispatcher RTLs into is a tool,
         * and the dispatcher's contract -- full native mode, `rep #$30` at
         * tl.asm's GluJoin -- covers its code, so that is the state to guess
         * for an entry nothing reached.  The program entry state is a poor
         * prior there: a tool's `~MAIN` is empty.  `Scrap`'s `ShowClipboard`
         * had the gaps in its 16/16 dispatch trace seeded 8/8, and their
         * decode overlaid the trace's. */
        if (ctx->dispatch_entry_count)
            cpu_state_init_native(&target_state, false, false);

        /* Trace all collected targets.  Ledger DSM-118: not one the flow has
         * already traced.  `target_state` is the object's prior, no evidence;
         * re-tracing a call target in it added a second state beside the one
         * its caller gave it, and the emitter (DSM-117) and DSM-116's rules
         * take a target's width only from a single traced state.
         * ATResponder's `PrepareConsole`, called after `rep #$30`, was traced
         * 16/16 and then 8/8, and printed `lda #$C9 / bra` for
         * `lda #$80C9 / sta InputPort`. */
        for (size_t i = 0; i < ctx->target_count; i++) {
            uint32_t toff = ctx->targets[i] - ctx->base_address;
            if (ctx->state_map && ctx->targets[i] >= ctx->base_address &&
                toff < ctx->data_size && ctx->state_map[toff])
                continue;
            trace_code_flow(ctx, ctx->targets[i], target_state);
        }

        /* Ledger DSM-86.  The target of every intersegment CALL or JUMP is a
         * code entry the tracer never seeded on OMF input: Heuristic 5 follows
         * INTERSEG records only while less than a quarter of the image is
         * code, so a PROC reached only from other segments stayed a `DB` run
         * -- 521 of the corpus's 2650 PROCs opened that way (`WindMgr` 80 of
         * 144), every relocation inside them lost, and the address-table scan
         * then fired on their code bytes.  Only the operand of a JSL/JML/JSR/
         * JMP qualifies: seeding the entry of EVERY code-kind segment as well
         * was measured (2026-09-02) and walked into PROCs that are tables of
         * pointers, costing 27 three-byte intersegment records and two linked
         * modules for a gain of 40 words. */
        if (ctx->omf && ctx->seg_boundaries) {
            size_t sfr = 0;
            size_t seg_base_off = 0;
            for (size_t s = 0; s < ctx->omf->segment_count; s++) {
                omf_segment_t *seg = &ctx->omf->segments[s];
                if (seg->data_len == 0) continue;
                for (size_t r = 0; r < seg->interseg_count; r++) {
                    const omf_interseg_t *is = &seg->intersegs[r];
                    size_t site = seg_base_off + is->offset;
                    if (site == 0 || site >= ctx->data_size) continue;
                    uint8_t opc = ctx->data[site - 1];
                    /* DSM-113: a BRL into another segment is a jump too.
                     * TextEdit's `DoKeystroke` reaches its arrow-key handlers
                     * only by `brl doDownArrow`; Heuristic 5 had found them,
                     * and stops once a quarter of the image is code. */
                    bool call = (is->size == 3 && (opc == 0x22 || opc == 0x5C)) ||
                                (is->size == 2 && (opc == 0x20 || opc == 0x4C ||
                                                   opc == 0x82));
                    if (!call) continue;
                    size_t tso = 0, tsl = 0;
                    if (!omf_segment_num_to_unified_offset(ctx, is->seg_num,
                                                           &tso, &tsl)) continue;
                    if (is->seg_offset >= tsl) continue;
                    {
                        cpu_state_t seed_st = target_state;
                        size_t toff = tso + is->seg_offset;
                        if (phd_tsc_frame_needs_m16(ctx->data, toff, ctx->data_size))
                            cpu_state_init_native(&seed_st, false, false);
                        heuristic_trace_target(ctx, toff, seed_st, &sfr);
                    }
                }
                seg_base_off += seg->data_len;
            }
        }


        /* --coverage: seed the tracer from OBSERVED execution.
         *
         * Everything above is inference -- follow flow, guess at gaps, apply
         * heuristics.  A coverage bitmap from a real gssquared run is evidence:
         * those bytes were fetched and executed by the CPU, so they are code,
         * full stop.  Seeding trace_code_flow() at the start of each contiguous
         * executed run recovers code the static tracer cannot reach (dispatch
         * through computed pointers, self-modified targets, overlay entry
         * points) and, just as importantly, keeps it from decoding a data table
         * that merely looks like instructions.
         *
         * Positive evidence only: an unmarked byte is "not proven code in this
         * run", never "proven data" -- a run that never entered the shop code
         * says nothing about the shop code.  Union several runs to widen it. */
        if (ctx->options.coverage_file) {
            uint8_t *proof = NULL, *starts = NULL;
            int bound = coverage_read_bound(ctx, &proof, &starts);
            if (bound < 0) return -1;
            /* bound == 2: unusable evidence, skipped under --coverage-optional
             * (LOOPA-14); coverage_read_bound has already warned. */
            if (bound == 1) {
                size_t proof_bytes = (ctx->data_size + 7) / 8;
                if (!ctx->is_proven) ctx->is_proven = (uint8_t*)calloc(proof_bytes, 1);
                if (!ctx->is_data) ctx->is_data = (uint8_t*)calloc(proof_bytes, 1);
                if (!ctx->is_proven || !ctx->is_data) {
                    free(proof); free(starts);
                    fprintf(stderr, "Error: cannot allocate mapped coverage proof\n");
                    return -1;
                }
                free(ctx->coverage_modes);
                ctx->coverage_modes = starts;
                /* Validate every map before allowing any byte to become proof.
                 * The producer records actual instruction starts and pre-fetch
                 * widths, so mapped operands never become invented entry points. */
                for (size_t off = 0; off < ctx->data_size; ++off) {
                    uint8_t bit = (uint8_t)(1u << (off % 8));
                    if (proof[off / 8] & bit) {
                        ctx->is_proven[off / 8] |= bit;
                        ctx->is_data[off / 8] &= (uint8_t)~bit;
                    }
                }
                for (size_t off = 0; off < ctx->data_size; ++off) if (starts[off]) {
                    cpu_state_t observed;
                    if (starts[off] & 4) cpu_state_init(&observed);
                    else cpu_state_init_native(&observed, !(starts[off] & 2), !(starts[off] & 1));
                    trace_code_flow(ctx, ctx->base_address + (uint32_t)off, observed);
                }
                free(proof);
            } else if (bound == 0) {
            /* Legacy A2COV1 (raw images only).  Ledger LOOPA-14: every way
             * this file can fail to parse is now refused through
             * coverage_unusable() -- INT-14 had made them loud but exit 0 --
             * unless --coverage-optional, which restores the old
             * warn-and-continue.  Zero overlap with the image is NOT a parse
             * failure and stays a warning below. */
            int cov_rc = 0;
            char why[160];
            FILE *cf = fopen(ctx->options.coverage_file, "rb");
            if (!cf) {
                cov_rc = coverage_unusable(ctx, "cannot open coverage evidence");
            } else {
                char magic[8] = {0};
                uint32_t clo = 0, chi = 0;
                if (fread(magic, 1, 8, cf) != 8 || memcmp(magic, "A2COV1", 6) != 0) {
                    cov_rc = coverage_unusable(ctx, "is not an A2COV1 coverage file");
                } else if (fread(&clo, 4, 1, cf) != 1 || fread(&chi, 4, 1, cf) != 1
                           || chi < clo) {
                    cov_rc = coverage_unusable(ctx, "malformed coverage header "
                                               "(short, or end address below start)");
                } else {
                    size_t span   = (size_t)(chi - clo) + 1;
                    size_t nbytes = (span + 7) >> 3;
                    /* Ledger INT-14: a corrupt header used to be believed.
                     * clo=0/chi=0xFFFFFFFF asked for a 512MB malloc and a
                     * 4.3e9-iteration scan before reporting success.  The
                     * bitmap can never usefully be larger than the image. */
                    if (span > ctx->data_size * 8 + 4096) {
                        snprintf(why, sizeof why,
                                 "coverage range $%06X-$%06X spans %zu bytes, "
                                 "far larger than the %zu-byte image",
                                 clo, chi, span, ctx->data_size);
                        cov_rc = coverage_unusable(ctx, why);
                        nbytes = 0;
                    }
                    uint8_t *bits = nbytes ? malloc(nbytes) : NULL;
                    size_t got = bits ? fread(bits, 1, nbytes, cf) : 0;
                    if (bits && got == 0) {
                        /* Header present, bitmap absent.  This used to produce
                         * NO output at all -- not even the Coverage: line. */
                        cov_rc = coverage_unusable(ctx, "has a valid header but no bitmap");
                    } else if (bits && got > 0 && got != nbytes) {
                        snprintf(why, sizeof why,
                                 "coverage bitmap truncated (%zu of %zu bytes); the "
                                 "missing tail would read as 'not executed'",
                                 got, nbytes);
                        cov_rc = coverage_unusable(ctx, why);
                    }
                    if (bits && got > 0 && cov_rc == 0) {
                        if (!ctx->is_proven) {
                            ctx->is_proven =
                                (uint8_t*)alloc_zero((ctx->data_size + 7) / 8);
                        }
                        uint32_t img_lo = ctx->base_address;
                        uint32_t img_hi = ctx->base_address + (uint32_t)ctx->data_size;
                        size_t seeded = 0, covered = 0, in_image = 0;
                        int in_run = 0;
                        for (size_t i = 0; i < span; i++) {
                            size_t byi = i >> 3;
                            int ex = (byi < got) &&
                                     ((bits[byi] >> (i & 7)) & 1);
                            uint32_t addr = clo + (uint32_t)i;
                            if (ex) covered++;
                            /* Record EVERY observed byte, not just run starts:
                             * the seed drives the tracer, but the evidence has
                             * to outrank heuristics across the whole run. */
                            if (ex && addr >= img_lo && addr < img_hi) {
                                uint32_t off = addr - img_lo;
                                if (ctx->is_proven && off < ctx->data_size) {
                                    ctx->is_proven[off / 8] |= (1 << (off % 8));
                                    /* Evidence clears an earlier guess. */
                                    if (ctx->is_data) {
                                        ctx->is_data[off / 8] &= ~(1 << (off % 8));
                                    }
                                }
                                in_image++;
                            }
                            /* Seed once per contiguous run, at its first byte. */
                            if (ex && !in_run) {
                                in_run = 1;
                                if (addr >= img_lo && addr < img_hi) {
                                    trace_code_flow(ctx, addr, target_state);
                                    seeded++;
                                }
                            } else if (!ex) {
                                in_run = 0;
                            }
                        }
                        fprintf(stderr,
                                "Coverage: %s -- $%06X-$%06X, %zu bytes executed, "
                                "%zu in image, %zu run(s) seeded into the tracer\n",
                                ctx->options.coverage_file, clo, chi,
                                covered, in_image, seeded);
                        /* Ledger INT-14: the single most likely real-world
                         * error -- a bitmap of runtime addresses against a
                         * statically-loaded image -- used to read as success.
                         * The producer records 24-bit runtime PCs; anything
                         * GS/OS relocated has zero overlap with --load. */
                        if (covered > 0 && in_image == 0) {
                            fprintf(stderr,
                                    "Warning: NONE of the %zu executed bytes fall inside "
                                    "the image ($%06X-$%06X). The coverage run and this "
                                    "disassembly are describing different addresses -- "
                                    "check --load, or the bank the program ran in.\n",
                                    covered, img_lo, img_hi);
                        }
                    }
                    free(bits);
                }
                fclose(cf);
            }
            if (cov_rc < 0) return -1;
            }
        }

        /* Wire jump table targets into flow tracer worklist.
         * find_and_resolve_jump_tables() scans raw bytes for dispatch
         * patterns (JMP (abs,X), ASL/TAX/JMP, RTS dispatch, etc.) and
         * resolves the target addresses stored in each table.  We run
         * this early -- before heuristic entry discovery -- so that the
         * flow tracer covers code reachable only through indirect jumps.
         * The same detection runs again later to cache results for inline
         * annotations; that second pass is harmless because add_target()
         * deduplicates and trace_code_flow() skips visited addresses. */
        {
            jump_table_t jt_early[32];
            int jt_early_count = find_and_resolve_jump_tables(ctx,
                                                              jt_early, 32);
            if (jt_early_count > 0) {
                size_t jt_traced = 0;
                for (int jt = 0; jt < jt_early_count; jt++) {
                    /* Ledger DSM-79.  The table behind `jmp (table,X)` is
                     * DATA by definition -- the CPU reads a vector from it --
                     * but nothing said so: the operand was a label, the
                     * gap-recovery pass decoded the entries as instructions
                     * (a BRK counted as its terminal), and code wins over
                     * data at output.  `QD/shifts` emitted its 16-entry table
                     * as `sty $00,X / bcc / phb / brk #$85 ...` and lost all
                     * 16 relocations, unseen until TST-15.  Mark the table
                     * before the gap pass runs, and clear the code bit in
                     * case the tracer already walked into it. */
                    if (jt_early[jt].is_indirect && jt_early[jt].entry_size >= 2 &&
                        jt_early[jt].table_addr >= ctx->base_address) {
                        size_t tb = jt_early[jt].table_addr - ctx->base_address;
                        size_t tn = (size_t)jt_early[jt].entry_size *
                                    (size_t)jt_early[jt].target_count;
                        if (!ctx->is_data)
                            ctx->is_data = (uint8_t *)calloc((ctx->data_size + 7) / 8, 1);
                        for (size_t b = tb; b < tb + tn && b < ctx->data_size; b++) {
                            if (ctx->is_data)
                                ctx->is_data[b / 8] |= (uint8_t)(1u << (b % 8));
                            if (ctx->is_code)
                                ctx->is_code[b / 8] &= (uint8_t)~(1u << (b % 8));
                        }
                    }
                    for (int ti = 0; ti < jt_early[jt].target_count; ti++) {
                        /* DSM-79: entries are segment-relative in OMF input,
                         * and an entry that an INTERSEG record covers points
                         * into ANOTHER segment -- Heuristic 5 below traces
                         * those from the record; here the value would be
                         * read in the wrong address space. */
                        {
                            uint32_t eflat = jt_early[jt].table_addr +
                                (uint32_t)ti * jt_early[jt].entry_size;
                            if (disasm_interseg_at(ctx, eflat, jt_early[jt].entry_size))
                                continue;
                        }
                        uint32_t tgt = jt_early[jt].targets[ti] + jt_early[jt].seg_base;
                        if (tgt >= ctx->base_address &&
                            tgt < ctx->base_address + ctx->data_size) {
                            uint32_t off = tgt - ctx->base_address;
                            if (!ctx->is_code ||
                                !(ctx->is_code[off / 8] & (1 << (off % 8)))) {
                                /* Ledger DSM-127.  A target runs in the
                                 * state its dispatch runs in: Console's
                                 * `in_command short / jmp (comp_tbl,X)` is
                                 * 8/8, and `comp_vp_left`'s `sbc #32` was
                                 * traced in the object's prior as `sbc
                                 * #$1020`.  The dispatch's traced state, when
                                 * the tracer gave it exactly one. */
                                cpu_state_t jst = target_state;
                                bool jev = false;
                                if (jt_early[jt].dispatch_addr >= ctx->base_address &&
                                    ctx->state_map) {
                                    uint32_t d = jt_early[jt].dispatch_addr - ctx->base_address;
                                    uint8_t sm = d < ctx->data_size ? ctx->state_map[d] : 0;
                                    bool heur = ctx->is_heuristic &&
                                        (ctx->is_heuristic[d / 8] & (1u << (d % 8)));
                                    if (sm && !(sm & (uint8_t)(sm - 1)) && !heur &&
                                        !(sm & 0xF0)) {
                                        jst.m_flag = (sm & 0x0A) != 0;
                                        jst.x_flag = (sm & 0x0C) != 0;
                                        if (!jst.m_flag || !jst.x_flag) jst.e_flag = false;
                                        jev = true;
                                    }
                                }
                                add_target(ctx, tgt);
                                trace_seed_evidence = jev;
                                trace_code_flow(ctx, tgt, jst);
                                trace_seed_evidence = false;
                                jt_traced++;
                            }
                        }
                    }
                }
                if (jt_traced > 0 && ctx->options.verbosity_level >= 1) {
                    fprintf(stderr,
                            "Jump table discovery: traced %zu additional "
                            "targets from %d table(s)\n",
                            jt_traced, jt_early_count);
                }
            }
        }

        /* TUNE-004: 65816 CPU vector table discovery.  When a
         * binary ends at a bank boundary ($xxFFFF), its tail contains
         * the emulation- and/or native-mode vector table pointing at
         * the CPU interrupt/fault handlers.  Read those vectors and
         * seed their targets as code entry points so the flow tracer
         * recovers handler bodies that would otherwise be invisible
         * (they are never CALLed — only dispatched by CPU hardware).
         *
         * Works only when the binary covers at least $FFE4 or $FFFA
         * through $FFFF within its address range.  Quiet no-op for
         * OMF-loaded modules or non-ROM binaries. */
        {
            static const uint16_t vec_offsets[] = {
                0xFFE4, 0xFFE6, 0xFFE8, 0xFFEA, 0xFFEE,  /* native */
                0xFFFA, 0xFFFC, 0xFFFE,                  /* emulation */
            };
            size_t vec_traced = 0;
            for (size_t vi = 0; vi < sizeof(vec_offsets)/sizeof(vec_offsets[0]); vi++) {
                uint32_t va = (uint32_t)vec_offsets[vi];
                /* Vector must live within this binary's address range;
                 * handle both bank-0 binaries (where va naturally fits)
                 * and higher-bank images by aligning the vector address
                 * to the same high bits as base_address. */
                uint32_t va_full = (ctx->base_address & 0xFF0000u) | va;
                if (va_full < ctx->base_address ||
                    va_full + 1 >= ctx->base_address + ctx->data_size) {
                    continue;
                }
                uint32_t off = va_full - ctx->base_address;
                uint16_t tgt16 = (uint16_t)ctx->data[off] |
                                 ((uint16_t)ctx->data[off + 1] << 8);
                if (tgt16 == 0 || tgt16 == 0xFFFF) continue;  /* unpopulated */
                uint32_t target = (ctx->base_address & 0xFF0000u) | tgt16;
                if (target < ctx->base_address ||
                    target >= ctx->base_address + ctx->data_size) {
                    continue;  /* points outside this binary */
                }
                uint32_t toff = target - ctx->base_address;
                if (ctx->is_code && (ctx->is_code[toff / 8] & (1 << (toff % 8)))) {
                    continue;  /* already traced from entry_point */
                }
                add_target(ctx, target);
                trace_code_flow(ctx, target, target_state);
                vec_traced++;
            }
            if (vec_traced > 0 && ctx->options.verbosity_level >= 1) {
                fprintf(stderr,
                        "Vector table discovery: traced %zu handler(s) "
                        "from CPU interrupt/fault vectors\n", vec_traced);
            }
        }

        /* Heuristic entry point discovery for structured binaries */
        discover_heuristic_entries(ctx, target_state);
        dsm116_seed_exported_after_flow_end(ctx);

        /* Trace from user-provided function symbols as additional entry points.
         * This closes coverage gaps where functions are called from outside the
         * binary (e.g., from a relocated segment or external module). */
        if (ctx->user_symbols) {
            size_t user_entries = 0;
            for (size_t i = 0; i < ctx->user_symbols->count; i++) {
                const user_symbol_t *us = &ctx->user_symbols->symbols[i];
                if (us->type != USYM_FUNCTION) continue;
                uint32_t addr = us->address;
                if (addr < ctx->base_address ||
                    addr >= ctx->base_address + ctx->data_size) continue;
                uint32_t off = addr - ctx->base_address;
                /* Skip if already traced as code */
                if (ctx->is_code && (ctx->is_code[off / 8] & (1 << (off % 8))))
                    continue;
                add_target(ctx, addr);
                trace_code_flow(ctx, addr, target_state);
                user_entries++;
            }
            if (user_entries > 0 && ctx->options.verbosity_level >= 1) {
                fprintf(stderr, "User symbol discovery: traced %zu additional function entry points\n",
                        user_entries);
            }
        }

        /* Iteration 8: Detect inline parameter functions (TSX+LDA $0103,X idiom).
         * Must run BEFORE validate_code_regions and instruction cache build
         * so that inline data bytes are correctly cleared from is_code. */
        detect_inline_param_functions(ctx);

        /* iteration 26: Detect inline string subroutines.
         * Must run after inline param detection (which handles fixed-count
         * inline data) but before gap recovery (which benefits from the
         * newly-discovered code regions). */
        detect_inline_string_functions(ctx);

        /* Detect BLOAD/BSAVE/BRUN DOS commands in inline strings */
        detect_dos_commands(ctx);

        /* Recover code in data gaps (expanded: fall-through + JSR/JMP targets) */
        recover_code_gaps(ctx);

        /* Ledger DSM-112.  A segment nothing reached -- an exported entry
         * called from another object, a handler reached through a vector --
         * is seeded at its start when its own bytes show code there
         * (`dsm112_opens_with_code`).  It runs after every other entry pass:
         * run earlier, its code tipped the coverage-gated heuristics and four
         * routines they had found (`do_shutdn`, `cash_delete`) became DB.
         * Before DSM-111 some of these were
         * decoded only because a misdecoded neighbour ran into them
         * (`restScreen`, `ophase_handler`). */
        if (ctx->omf && ctx->is_code) {
            size_t sfr = 0;
            size_t seg_base_off = 0;
            for (size_t s = 0; s < ctx->omf->segment_count; s++) {
                omf_segment_t *seg = &ctx->omf->segments[s];
                size_t len = seg->data_len;
                if (len == 0) continue;
                size_t b0 = seg_base_off;
                bool touched = b0 >= ctx->data_size ||
                               (ctx->is_code[b0 / 8] & (1u << (b0 % 8)));
                if (!touched) {
                    cpu_state_t st = disasm_segment_entry_state(ctx, (uint32_t)seg_base_off);
                    if (b0 + len <= ctx->data_size &&
                        dsm112_opens_with_code(seg, st, ctx->state_map, b0))
                        heuristic_trace_target(ctx, seg_base_off, st, &sfr);
                }
                seg_base_off += len;
            }
            /* Ledger DSM-121.  The same evidence at an exported code label
             * (OMF GLOBAL/ENTRY, type 'N') inside a segment, that nothing in
             * the object reached and that DSM-116 could not seed because no
             * traced instruction ends at it.  GQuit's `p16quit` -- its own
             * PROC, entered by GS/OS's quit, `longa on / longi on` -- follows
             * the tail of a block that is copied to $0200, so the bytes before
             * it are data; it and everything it reaches came out DB.  The
             * heuristic entry scan does not find it: it is skipped once most
             * of the object is traced. */
            seg_base_off = 0;
            for (size_t s = 0; s < ctx->omf->segment_count; s++) {
                omf_segment_t *seg = &ctx->omf->segments[s];
                size_t len = seg->data_len;
                if (len == 0) continue;
                for (size_t gi = 0; gi < seg->symbol_count; gi++) {
                    const omf_symbol_t *gs = &seg->symbols[gi];
                    if (!gs->exported || gs->type != 'N') continue;
                    if (gs->value == 0 || gs->value >= len) continue;
                    size_t off = seg_base_off + gs->value;
                    if (off >= ctx->data_size) continue;
                    if (ctx->visited[off / 8] & (1u << (off % 8))) continue;
                    if (ctx->is_code[off / 8] & (1u << (off % 8))) continue;
                    cpu_state_t st = disasm_segment_entry_state(ctx, (uint32_t)seg_base_off);
                    if (dsm112_code_at(seg, st, ctx->state_map, seg_base_off,
                                       gs->value))
                        heuristic_trace_target(ctx, off, st, &sfr);
                }
                seg_base_off += len;
            }
        }

        /* Post-trace validation: demote high-ASCII string regions from code */
        validate_code_regions(ctx);

        /* Sprint 2.5: Build instruction cache address map for efficient lookup */
        instr_cache_build_map(ctx);

        /* Sprint 1.6/2.5: Run optimization hints analysis on cached instructions */
        if (ctx->instr_cache && ctx->instr_cache_count > 0) {
            ctx->opt_ctx = opt_create(ctx->instr_cache, ctx->instr_cache_count);
            if (ctx->opt_ctx) {
                opt_analyze(ctx->opt_ctx);
                if (!ctx->options.clean_output && ctx->options.verbosity_level >= 2 && ctx->output) {
                    size_t hint_count;
                    uint32_t total_savings;
                    opt_get_stats(ctx->opt_ctx, &hint_count, &total_savings, NULL);
                    if (hint_count > 0) {
                        opt_print(ctx->opt_ctx, ctx->output);
                    }
                }
                /* Note: opt_ctx is now stored for inline comments, freed in disasm_free() */
            }
        }

        /* Detect data regions (heuristics for areas not traced as code) */
        if (ctx->options.detect_data) {
            detect_data_regions(ctx);
        }

        /* Detect strings in data regions */
        detect_strings(ctx);

        /* TUNE-003 detection itself moved to after xref_analyze
         * (see detect_screen_line_tables call further below) so the
         * flow-reach guard can consult the full set of CFG edges and
         * resolved xrefs.  Running it too early risked false positives
         * like Applesoft's $293E, whose bytes numerically looked like
         * a SHR scanline table but were actually code reached by
         * fall-through the flow tracer hadn't yet recorded. */

        /* Detect loops from CFG back edges */
        detect_loops(ctx);

        /* Enhanced loop analysis: type classification, variable detection, nesting */
        analyze_loops(ctx);
        if (!ctx->options.clean_output && ctx->options.verbosity_level >= 2 && ctx->loop_count > 0 && ctx->output) {
            print_loop_analysis(ctx, ctx->output);
        }

        /* Build call graph */
        build_call_graph(ctx);

        /* Populate func_info if not already provided */
        if (ctx->func_info_count == 0) {
            detect_function_boundaries(ctx);
        }

        /* Variable scope inference (DP/stack) */
        detect_variable_scopes(ctx);

        /* Perform per-function analysis (stack balance, tail calls, liveness) */
        /* P1: Run analysis unconditionally to improve CFG recovery and signature inference */
        if (ctx->func_info_count > 0) {
            for (size_t f = 0; f < ctx->func_info_count; f++) {
                uint32_t func_addr = ctx->func_info[f].entry;

                /* Stack balance analysis - cache for inline annotations */
                stack_analysis_t stack_result;
                if (analyze_stack_balance(ctx, func_addr, &stack_result) == 0) {
                    /* Cache result in context */
                    if (ctx->stack_analysis_count >= ctx->stack_analysis_capacity) {
                        size_t new_cap = ctx->stack_analysis_capacity ? ctx->stack_analysis_capacity * 2 : 64;
                        stack_analysis_t *new_arr = realloc(ctx->stack_analyses, new_cap * sizeof(stack_analysis_t));
                        if (new_arr) { ctx->stack_analyses = new_arr; ctx->stack_analysis_capacity = new_cap; }
                    }
                    if (ctx->stack_analysis_count < ctx->stack_analysis_capacity) {
                        ctx->stack_analyses[ctx->stack_analysis_count++] = stack_result;
                    }
                    /* Print imbalances at NORMAL+ verbosity */
                    if (!ctx->options.clean_output && !stack_result.is_balanced && ctx->options.verbosity_level >= 2 && ctx->output) {
                        print_stack_analysis(&stack_result, ctx->output);
                    }
                }

                /* Tail call detection - cache results in context */
                tail_call_analysis_t tail_result;
                if (detect_tail_calls(ctx, func_addr, &tail_result) > 0) {
                    /* Accumulate tail calls into context array */
                    for (int tc = 0; tc < tail_result.tail_call_count; tc++) {
                        int new_count = ctx->tail_call_count + 1;
                        tail_call_t *new_arr = realloc(ctx->tail_calls,
                                                        new_count * sizeof(tail_call_t));
                        if (new_arr) {
                            new_arr[ctx->tail_call_count] = tail_result.tail_calls[tc];
                            ctx->tail_calls = new_arr;
                            ctx->tail_call_count = new_count;
                        }
                    }
                    if (!ctx->options.clean_output && ctx->options.verbosity_level >= 2 && ctx->output) {
                        print_tail_call_analysis(&tail_result, ctx->output);
                    }
                }

                /* Register liveness analysis (per-function, for downstream use) */
                /* Note: Summary output handled by analyze_all_liveness() below */
                liveness_result_t liveness_result = {0};
                liveness_info_t liveness_insts[256];
                liveness_result.insts = liveness_insts;
                liveness_result.inst_capacity = 256;
                memset(liveness_insts, 0, sizeof(liveness_insts));
                analyze_register_liveness(ctx, func_addr, &liveness_result);
            }
        }

        /* Sprint 2.6: Stack frame reconstruction using instruction cache */
        /* P1: Run frame analysis unconditionally for downstream consumers */
        if (ctx->instr_cache && ctx->instr_cache_count > 0) {
            frame_ctx_t *frames = frame_create(ctx->instr_cache, ctx->instr_cache_count);
            if (frames) {
                frame_analyze(frames);
                if (!ctx->options.clean_output && ctx->options.verbosity_level >= 2 && frames->frame_count > 0 && ctx->output) {
                    frame_print(frames, ctx->output);
                }
                frame_destroy(frames);
            }
        }

        /* Compute dominator tree for control flow analysis */
        compute_dominators(ctx);

        /* Compute data flow analysis */
        compute_dataflow(ctx);

        /* Sprint 2.7: Call site analysis */
        analyze_call_sites(ctx);
        mark_inline_params_as_data(ctx);
        if (!ctx->options.clean_output && ctx->options.verbosity_level >= 2 && ctx->call_site_count > 0 && ctx->output) {
            print_call_analysis(ctx, ctx->output);
        }

        /* Phase 4: I/O pattern sequence detection */
        detect_io_patterns(ctx);
        detect_io_patterns_single(ctx);

        /* Sprint 2.7: Register usage and calling convention analysis */
        if (ctx->func_info_count > 0) {
            analyze_register_usage(ctx);
            analyze_calling_conventions(ctx);
        }

        /* Sprint 5.3: Stack frame reconstruction */
        analyze_stack_frames(ctx);
        if (!ctx->options.clean_output && ctx->options.verbosity_level >= 2 && ctx->stack_frame_count > 0 && ctx->output) {
            print_stack_frames(ctx, ctx->output);
        }

        /* Sprint 5.4: Register liveness analysis (before signature inference) */
        analyze_all_liveness(ctx);
        if (!ctx->options.clean_output && ctx->options.verbosity_level >= 2 && ctx->liveness_count > 0 && ctx->output) {
            print_all_liveness(ctx, ctx->output);
        }

        /* Sprint 2.7: Function signature inference (uses liveness from 5.4) */
        infer_function_signatures(ctx);
        if (!ctx->options.clean_output && ctx->options.verbosity_level >= 2 && ctx->func_sig_count > 0 && ctx->output) {
            print_func_signatures(ctx, ctx->output);
        }

        /* Constant propagation analysis (Sprint 1.1) */
        constprop_analyze(ctx);

        /* Print constant propagation stats at NORMAL+ verbosity */
        if (!ctx->options.clean_output && ctx->options.verbosity_level >= 2 && ctx->constprop && ctx->output) {
            constprop_print(ctx->constprop, ctx->output);
        }

        /* Type inference analysis (Sprint 1.2) */
        if (!ctx->type_ctx) {
            ctx->type_ctx = type_infer_create();
        }
        if (ctx->type_ctx) {
            type_infer_analyze(ctx->type_ctx, ctx->data, ctx->data_size,
                               ctx->base_address);
        }

        /* Print type inference stats at NORMAL+ verbosity */
        if (!ctx->options.clean_output && ctx->options.verbosity_level >= 2 && ctx->type_ctx && ctx->output) {
            type_infer_print(ctx->type_ctx, ctx->output);
        }

        /* Switch/case detection (Sprint 1.2) */
        if (!ctx->switch_ctx) {
            ctx->switch_ctx = switch_create();
        }
        if (ctx->switch_ctx) {
            switch_analyze(ctx->switch_ctx, ctx->data, ctx->data_size,
                           ctx->base_address);
        }
        if (!ctx->options.clean_output && ctx->options.verbosity_level >= 2 && ctx->switch_ctx && ctx->output) {
            switch_print(ctx->switch_ctx, ctx->output);
        }

        /* Cross-reference generation (Sprint 1.2) */
        if (!ctx->disasm_xref_ctx) {
            ctx->disasm_xref_ctx = disasm_xref_create();
        }
        if (ctx->disasm_xref_ctx) {
            /* Ledger DSM-89: on OMF input the pass must ask the object where an
             * operand points; a raw binary keeps the flat reading. */
            if (ctx->omf && ctx->has_reloc_info) {
                ctx->disasm_xref_ctx->resolve = dsm89_xref_resolve;
                ctx->disasm_xref_ctx->resolve_user = ctx;
            }
            disasm_xref_analyze(ctx->disasm_xref_ctx, ctx->data, ctx->data_size,
                                ctx->base_address);
        }
        if (!ctx->options.clean_output && ctx->options.verbosity_level >= 2 && ctx->disasm_xref_ctx && ctx->output) {
            disasm_xref_print(ctx->disasm_xref_ctx, ctx->output);
        }

        /* Sprint 3.5: Cross-reference export */
        if (ctx->options.xref_json_file || ctx->options.xref_html_file) {
            if (!ctx->disasm_xref_ctx) {
                set_error("Cross-reference export requested but xref analysis is unavailable");
                ctx->error_count++;
            } else {
                if (ctx->options.xref_json_file &&
                    !disasm_xref_export_json(ctx->disasm_xref_ctx,
                                             ctx->options.xref_json_file,
                                             ctx->options.input_file)) {
                    set_error("Failed to export cross-references as JSON");
                    ctx->error_count++;
                }
                if (ctx->options.xref_html_file &&
                    !disasm_xref_export_html(ctx->disasm_xref_ctx,
                                             ctx->options.xref_html_file,
                                             ctx->options.input_file)) {
                    set_error("Failed to export cross-references as HTML");
                    ctx->error_count++;
                }
            }
        }

        /* Stack depth tracking (Sprint 1.2) */
        if (!ctx->stack_depth_ctx) {
            ctx->stack_depth_ctx = stack_depth_create();
        }
        if (ctx->stack_depth_ctx) {
            stack_depth_analyze(ctx->stack_depth_ctx, ctx->data, ctx->data_size,
                                ctx->base_address);
        }
        if (!ctx->options.clean_output && ctx->options.verbosity_level >= 2 && ctx->stack_depth_ctx && ctx->output) {
            stack_depth_print(ctx->stack_depth_ctx, ctx->output);
        }

        /* Expression simplification context (Sprint 1.5) */
        if (!ctx->expr_simplify_ctx) {
            ctx->expr_simplify_ctx = expr_simplify_create();
        }
        if (!ctx->options.clean_output && ctx->options.verbosity_level >= 2 && ctx->expr_simplify_ctx && ctx->output) {
            size_t nodes, simps, idents, strengths;
            expr_simplify_get_stats(ctx->expr_simplify_ctx,
                                     &nodes, &simps, &idents, &strengths);
            if (simps > 0) {
                expr_simplify_print(ctx->expr_simplify_ctx, ctx->output);
            }
        }

        /* Detect dead/unreachable code */
        detect_dead_code(ctx);

        /* Resolve jump tables for indirect jumps */
        /* P1: Cache results in context for inline annotations */
        {
            jump_table_t tables[32];
            int table_count = find_and_resolve_jump_tables(ctx, tables, 32);
            if (table_count > 0) {
                ctx->jump_tables = malloc(table_count * sizeof(jump_table_t));
                if (ctx->jump_tables) {
                    memcpy(ctx->jump_tables, tables, table_count * sizeof(jump_table_t));
                    ctx->jump_table_count = table_count;
                }
                if (!ctx->options.clean_output && ctx->options.verbosity_level >= 2 && ctx->output) {
                    print_jump_tables(tables, table_count, ctx->output);
                }

                /* Register jump table targets as code targets for label
                 * generation. Also register the table data address itself. */
                for (int ti = 0; ti < table_count; ti++) {
                    /* Table data label */
                    add_target(ctx, tables[ti].table_addr);
                    /* Each target address (segment-relative in OMF input,
                     * ledger DSM-79) */
                    for (int ei = 0; ei < tables[ti].target_count; ei++) {
                        uint32_t tgt = tables[ti].targets[ei] + tables[ti].seg_base;
                        if (tgt >= ctx->base_address &&
                            tgt < ctx->base_address + ctx->data_size) {
                            add_target(ctx, tgt);
                        }
                    }
                }
            }
        }

        /* Sprint 2.1: Hardware Context Summary (NORMAL+ verbosity) */
        if (!ctx->options.clean_output && ctx->options.verbosity_level >= 2 && ctx->output) {
            hw_context_t *hw = &ctx->hw_context;

            /* Print I/O access statistics if any I/O was detected */
            if (hw->total_io_reads > 0 || hw->total_io_writes > 0) {
                fprintf(ctx->output, "\n; === Hardware Context Analysis ===\n");
                fprintf(ctx->output, "; Total I/O reads:  %u\n", hw->total_io_reads);
                fprintf(ctx->output, "; Total I/O writes: %u\n", hw->total_io_writes);

                /* Subsystem access counts */
                fprintf(ctx->output, ";\n; Subsystem Access Counts:\n");
                for (int i = 0; i < IIGS_SUBSYS_COUNT; i++) {
                    if (hw->subsys_accesses[i] > 0) {
                        fprintf(ctx->output, ";   %-16s: %u\n",
                                iigs_subsystem_name((iigs_subsystem_t)i),
                                hw->subsys_accesses[i]);
                    }
                }

                /* Detected video mode */
                fprintf(ctx->output, ";\n; Final Video Mode: %s\n", hwctx_video_mode_str(hw));

                /* Memory banking state */
                char membuf[128];
                hwctx_memory_str(hw, membuf, sizeof(membuf));
                fprintf(ctx->output, "; Memory State: %s\n", membuf);

                /* Speed mode */
                fprintf(ctx->output, "; Speed Mode: %s\n",
                        hwctx_is_fast_mode(hw) ? "Fast (2.8 MHz)" : "Normal (1 MHz)");

                /* Pattern detection results */
                fprintf(ctx->output, ";\n; Detected Hardware Patterns:\n");
                bool any_pattern = false;

                if (hwctx_detect_keyread(hw)) {
                    fprintf(ctx->output, ";   - Keyboard read sequence detected\n");
                    any_pattern = true;
                }
                if (hwctx_detect_vbl_wait(hw)) {
                    fprintf(ctx->output, ";   - VBL wait loop detected\n");
                    any_pattern = true;
                }
                if (hwctx_detect_video_mode_change(hw)) {
                    fprintf(ctx->output, ";   - Video mode change sequence detected\n");
                    any_pattern = true;
                }
                if (hwctx_detect_lc_setup(hw)) {
                    fprintf(ctx->output, ";   - Language card setup sequence detected\n");
                    any_pattern = true;
                }
                if (hwctx_detect_diskread(hw)) {
                    fprintf(ctx->output, ";   - Disk read operation detected\n");
                    any_pattern = true;
                }
                if (hwctx_detect_diskwrite(hw)) {
                    fprintf(ctx->output, ";   - Disk write operation detected\n");
                    any_pattern = true;
                }
                if (hwctx_detect_sound_init(hw)) {
                    fprintf(ctx->output, ";   - Sound hardware initialization detected\n");
                    any_pattern = true;
                }
                if (hwctx_speaker_active(hw)) {
                    fprintf(ctx->output, ";   - Speaker toggle detected (%u accesses)\n",
                            hw->audio.speaker_count);
                    any_pattern = true;
                }
                if (hwctx_disk_motor_on(hw)) {
                    fprintf(ctx->output, ";   - Disk motor is ON (drive %d)\n",
                            hwctx_disk_drive(hw));
                    any_pattern = true;
                }

                if (!any_pattern) {
                    fprintf(ctx->output, ";   (none)\n");
                }
                fprintf(ctx->output, "\n");
            }
        }
    }

    /* Pattern recognition (always run, useful even in linear mode) */
    detect_patterns(ctx);

    /* LUMA idiom recognition (NORMAL+ verbosity) */
    if (ctx->options.verbosity_level >= 2) {
        idiom_context_t *idiom_ctx = idiom_create();
        if (idiom_ctx) {
            size_t idiom_count = idiom_detect(idiom_ctx, ctx->data, ctx->data_size,
                                               ctx->base_address);
            if (idiom_count > 0) {
                fprintf(stderr, "\n");
                idiom_print(idiom_ctx, stderr);
            }
            idiom_destroy(idiom_ctx);
        }
    }

    /* Generate auto-labels for targets within the binary.
     * Pre-scan instruction boundaries to avoid labeling mid-instruction offsets
     * (flow tracer may use different M/X states than the output walk). */
    if (ctx->options.auto_symbols) {
        uint32_t bin_start = ctx->base_address;
        uint32_t bin_end = ctx->base_address + (uint32_t)ctx->data_size;

        /* Build bitmap of instruction-start offsets as the output walk sees them.
         * This mirrors disassemble_linear() in output.c: data regions (including
         * detected strings) are skipped; code regions advance by instruction size. */
        uint8_t *instr_starts = (uint8_t *)alloc_zero((ctx->data_size + 7) / 8);
        /* Ledger DSM-70: the LENGTH of the instruction decoded at each start.
         * "Is there an instruction start before this record" is not enough --
         * `$FF` padding decodes as `sbc >$FFFFFF,X`, four bytes, so starts land
         * on a regular grid and a two-byte record one byte in satisfies that
         * test by coincidence.  The operand must be the WHOLE operand. */
        uint8_t *instr_len = (uint8_t *)alloc_zero(ctx->data_size + 1);
        if (instr_starts && ctx->is_code) {
            uint32_t scan_off = 0;
            cpu_state_t scan_state = ctx->cpu_state;
            bool scan_in_data = false;
            bool scan_after_end = false;
            size_t scan_seg = 0;
            while (scan_off < ctx->data_size) {
                uint32_t scan_addr = bin_start + scan_off;
                /* DSM-95: enter each segment as the emitter does. */
                while (ctx->seg_boundaries && scan_seg + 1 < ctx->seg_boundary_count &&
                       scan_off >= ctx->seg_boundaries[scan_seg + 1].offset) {
                    scan_seg++;
                    scan_state = disasm_segment_entry_state(
                        ctx, ctx->seg_boundaries[scan_seg].offset);
                }
                /* Ledger DSM-92.  This read `is_data_at(...) || !is_code`,
                 * which is NOT what the output walk does: its ladder gives
                 * `is_code` precedence over heuristic data.  Where both were
                 * set -- text the tracer had walked into -- this scan stepped
                 * through as data and recorded no starts while the emitter
                 * decoded instructions, so DSM-70's contradiction test and
                 * every mid-instruction rule downstream had no map there.
                 * `MM/mm.loader` lost its last relocation that way: a `DW`
                 * target inside `eor !$0000`, spelled out of the bytes of a
                 * pathname. */
                bool byte_is_data =
                    disasm_byte_is_data_for_output(ctx, scan_off);
                /* Track data region transitions like the output walk */
                if (byte_is_data && !scan_in_data) {
                    scan_in_data = true;
                } else if (!byte_is_data && scan_in_data) {
                    scan_in_data = false;
                }
                if (scan_in_data) {
                    /* Advance one byte at a time in data regions.
                     * Don't skip by string length - strings may span over bytes
                     * with is_code set (from overlapping code paths), which would
                     * cause the scan to land mid-instruction and create false
                     * instruction starts. */
                    scan_off++;
                    continue;
                }
                /* Ledger DSM-120.  The emitter's width decisions, in the
                 * emitter's order: the flow-end state (DSM-117), then the
                 * one-instruction correction (DSM-27).  Without them this
                 * walk kept its own width after a return and its own reading
                 * of an immediate, put instruction starts where the emitter
                 * did not, and DSM-70 judged records against a decode that
                 * was never printed. */
                if (scan_after_end)
                    (void)disasm_flow_end_state(ctx, scan_off, &scan_state);
                /* Decode instruction - only mark as instruction start if valid */
                disasm_instr_t tmp_instr;
                int ilen = disasm_instruction_internal(ctx->data + scan_off,
                    ctx->data_size - scan_off, scan_addr, &scan_state,
                    ctx->options.cpu_target, &tmp_instr);
                if (ilen <= 0) { scan_off++; continue; }
                ilen = disasm_scan_width(ctx, scan_off, scan_addr,
                                         &scan_state, ilen, &tmp_instr);
                instr_starts[scan_off / 8] |= (1 << (scan_off % 8));
                if (instr_len && ilen > 0 && ilen < 256)
                    instr_len[scan_off] = (uint8_t)ilen;
                /* Track CPU state changes. Mirror the tracer/emit walkers:
                 * PHP/CLC/SEC are F_NONE in the shared table (asmiigs reads
                 * bytes[1] for every F_MODE opcode), and XCE must run after
                 * CLC so REP/SEP can leave emulation and change M/X. Without
                 * XCE here, DSM-70 saw 8-bit lengths for post-REP immediates
                 * and cleared is_code on honest 16-bit LDA #>/#^ sites. */
                const opcode_info_t *op_info = lib65816_get_opcode(ctx->data[scan_off]);
                if (op_info && ((op_info->flags & F_MODE) ||
                    op_info->opcode == 0x08 || op_info->opcode == 0x18 ||
                    op_info->opcode == 0x38 || op_info->opcode == 0xFB)) {
                    cpu_state_update(&scan_state, op_info->opcode, deasm_mode_operand(ctx->data, scan_off, ctx->data_size));
                }
                scan_after_end = op_info &&
                    (op_info->flags & (F_RETURN | F_JUMP | F_STOP)) != 0;
                scan_off += (uint32_t)ilen;
            }
        }

        /* Ledger DSM-70.  Check the DECODE against the OBJECT, and believe the
         * object.
         *
         * A relocation record says "these bytes are an address".  If they are an
         * instruction's operand, the opcode sits exactly one byte before them --
         * every 65816 addressing mode is opcode + 0..3 operand bytes.  So when
         * the byte before a record is NOT an instruction start, the decode and
         * the object contradict each other at that offset, and the object wins:
         * it is stating a fact about its own bytes, while the decode is the
         * result of a linear walk that can enter a data region and produce
         * plausible-looking nonsense.
         *
         * That is exactly what `MenuMgr/menumgr` segment 18 does.  It is named
         * `MenuCallTable`, it holds addresses padded with $FF, and it decoded as
         * `eor ($00),Y` / `sbc >$FFFFFF,X` / `brk #$00` -- so its 68 relocation
         * records sat inside bytes the emitter believed were code and no
         * reference was ever written for them.  Corpus-wide that class is 1481
         * of 4117 remaining errors, the largest single one.
         *
         * DSM-64 fixed the four-byte case on an INVARIANT -- the 65816 has no
         * four-byte operand, so such a record cannot be one.  Two- and
         * three-byte records can legitimately be operands, so they need this
         * comparison rather than a blanket rule. */
        /* Ledger DSM-91.  `is_data` is allocated lazily by the passes that
         * detect data, so an object in which none of them found anything had
         * no bitmap, and this whole block -- DSM-70 and everything under it --
         * was silently skipped for exactly the objects whose decode is all
         * code.  `test_target_contradiction` is such an object. */
        if (instr_starts && ctx->omf && !ctx->is_data)
            ctx->is_data = (uint8_t *)alloc_zero((ctx->data_size + 7) / 8);
        if (instr_starts && ctx->is_data && ctx->omf) {
            size_t dsm70_seg_base = 0;
            for (size_t sg = 0; sg < ctx->omf->segment_count; sg++) {
                omf_segment_t *seg = &ctx->omf->segments[sg];
                if (seg->data_len == 0) continue;
                for (size_t r = 0; r < seg->reloc_count; r++) {
                    size_t f = dsm70_seg_base + seg->relocs[r].offset;
                    uint8_t sz = seg->relocs[r].size;
                    if (f + sz > ctx->data_size) continue;
                    /* Ledger DSM-73.  Offset 0 was SKIPPED because there is no
                     * byte before it to test -- which is backwards.  A record at
                     * offset 0 has no opcode in front of it, so it cannot be an
                     * instruction operand and is necessarily DATA.  The absence
                     * of a preceding byte is the proof, not a reason to give up.
                     * `QD/font` misses exactly one relocation and this is it. */
                    if (f == 0) {
                        dsm70_mark_data(ctx, instr_starts, instr_len, f, sz);
                        continue;
                    }
                    size_t opc = f - 1;
                    bool consistent =
                        ((instr_starts[opc / 8] & (1u << (opc % 8))) &&
                         instr_len && instr_len[opc] == (uint8_t)(1 + sz)) ||
                        dsm104_block_move_bank(ctx, instr_starts, instr_len, f, sz);
                    if (consistent) continue;
                    /* DSM-33: size=2 after an immediate opcode => force imm16.
                     * But not when opc itself is reloc-covered: QDAux
                     * fileIcons320/640 DW tables have words whose high byte
                     * is \/\/\ (ORA#/AND#/LDA#). Treating that high
                     * byte as an opcode invents ora #imm16 across the next
                     * DW and loses R2 sites that decode as bvc/beq (\/\). */
                    if (sz == 2 && dsm70_is_imm_mx_opcode(ctx->data[opc])) {
                        bool opc_reloc = ctx->reloc_cover &&
                            (ctx->reloc_cover[opc / 8] & (uint8_t)(1u << (opc % 8)));
                        if (!opc_reloc) {
                            dsm70_force_imm16(ctx, instr_starts,
                                              (uint8_t *)instr_len, opc, sz);
                            continue;
                        }
                    }
                    /* DSM-33: size=1 shift=-16 after IMM mx => force imm8 bank.
                     * ADB INITSKI `ldx #^INTSRQ` after SEP #$10: 8-bit X makes
                     * the bank byte a 1-byte field; a 16-bit walk measures
                     * LDX # as 3 bytes and DSM-70 demotes the I1/-16 into a
                     * DB run. */
                    if (sz == 1 && dsm106_byte_window_shift((int8_t)seg->relocs[r].shift) &&
                        dsm70_is_imm_mx_opcode(ctx->data[opc])) {
                        bool opc_reloc = ctx->reloc_cover &&
                            (ctx->reloc_cover[opc / 8] & (uint8_t)(1u << (opc % 8)));
                        if (!opc_reloc) {
                            dsm70_force_imm16(ctx, instr_starts,
                                              (uint8_t *)instr_len, opc, sz);
                            continue;
                        }
                    }
                    /* DSM-33 residual: size=2 shift=-16 after PEA => force
                     * 3-byte PEA.  tl_mount `PushWord #OKRect>>16` (F4 6B 04)
                     * lost instr_start after gap recovery; DSM-70 then demoted
                     * the bankword into `DB $F4,$6B` / mid-label / `DB $04`.
                     * Also demote any prior instr that SWALLOWS the PEA opcode
                     * (tl TextMount `sbc ($F4,X)` consuming F4 as DP operand). */
                    if (sz == 2 && (int8_t)seg->relocs[r].shift == -16 &&
                        ctx->data[opc] == 0xF4) {
                        bool opc_reloc = ctx->reloc_cover &&
                            (ctx->reloc_cover[opc / 8] & (uint8_t)(1u << (opc % 8)));
                        if (!opc_reloc) {
                            if (instr_starts && instr_len) {
                                for (size_t k = 0; k < 4 && opc >= k + 1; k++) {
                                    size_t cand = opc - 1 - k;
                                    if (!(instr_starts[cand / 8] &
                                          (1u << (cand % 8))))
                                        continue;
                                    uint8_t ilen = instr_len[cand];
                                    if (ilen && cand + (size_t)ilen > opc)
                                        dsm70_mark_data(ctx, instr_starts,
                                                        instr_len, cand, ilen);
                                    break;
                                }
                            }
                            dsm70_force_imm16(ctx, instr_starts,
                                              (uint8_t *)instr_len, opc, sz);
                            continue;
                        }
                    }
                    /* DSM-33: size=2 after BIT/JMP/JSR abs => force abs16.
                     * Demote a prior instr that swallows the opcode (width
                     * desync) so JMP/JSR regain their instr_start. */
                    if (sz == 2 && dsm70_is_abs16_opcode(ctx->data[opc])) {
                        bool opc_reloc = ctx->reloc_cover &&
                            (ctx->reloc_cover[opc / 8] & (uint8_t)(1u << (opc % 8)));
                        if (!opc_reloc) {
                            if (instr_starts && instr_len) {
                                for (size_t k = 0; k < 4 && opc >= k + 1; k++) {
                                    size_t cand = opc - 1 - k;
                                    if (!(instr_starts[cand / 8] &
                                          (1u << (cand % 8))))
                                        continue;
                                    uint8_t ilen = instr_len[cand];
                                    if (ilen && cand + (size_t)ilen > opc)
                                        dsm70_mark_data(ctx, instr_starts,
                                                        instr_len, cand, ilen);
                                    break;
                                }
                            }
                            dsm70_force_imm16(ctx, instr_starts,
                                              (uint8_t *)instr_len, opc, sz);
                            continue;
                        }
                    }
                    dsm70_mark_data(ctx, instr_starts, instr_len, f, sz);
                    /* DSM-33: demote dc.b toolNum tag before size=2 DW. */
                    if (sz == 2)
                        dsm70_demote_size2_tag(ctx, instr_starts, instr_len, opc);
                }
                for (size_t r = 0; r < seg->interseg_count; r++) {
                    size_t f = dsm70_seg_base + seg->intersegs[r].offset;
                    uint8_t sz = seg->intersegs[r].size;
                    if (f + sz > ctx->data_size) continue;
                    /* Ledger DSM-73.  Offset 0 was SKIPPED because there is no
                     * byte before it to test -- which is backwards.  A record at
                     * offset 0 has no opcode in front of it, so it cannot be an
                     * instruction operand and is necessarily DATA.  The absence
                     * of a preceding byte is the proof, not a reason to give up.
                     * `QD/font` misses exactly one relocation and this is it. */
                    if (f == 0) {
                        dsm70_mark_data(ctx, instr_starts, instr_len, f, sz);
                        continue;
                    }
                    size_t opc = f - 1;
                    bool consistent =
                        ((instr_starts[opc / 8] & (1u << (opc % 8))) &&
                         instr_len && instr_len[opc] == (uint8_t)(1 + sz)) ||
                        dsm104_block_move_bank(ctx, instr_starts, instr_len, f, sz);
                    if (consistent) continue;
                    /* DSM-33: size=2 after an immediate opcode => force imm16.
                     * But not when opc itself is reloc-covered: QDAux
                     * fileIcons320/640 DW tables have words whose high byte
                     * is \/\/\ (ORA#/AND#/LDA#). Treating that high
                     * byte as an opcode invents ora #imm16 across the next
                     * DW and loses R2 sites that decode as bvc/beq (\/\). */
                    if (sz == 2 && dsm70_is_imm_mx_opcode(ctx->data[opc])) {
                        bool opc_reloc = ctx->reloc_cover &&
                            (ctx->reloc_cover[opc / 8] & (uint8_t)(1u << (opc % 8)));
                        if (!opc_reloc) {
                            dsm70_force_imm16(ctx, instr_starts,
                                              (uint8_t *)instr_len, opc, sz);
                            continue;
                        }
                    }
                    /* DSM-33: size=1 shift=-16 after IMM mx => force imm8 bank. */
                    if (sz == 1 && dsm106_byte_window_shift((int8_t)seg->intersegs[r].shift) &&
                        dsm70_is_imm_mx_opcode(ctx->data[opc])) {
                        bool opc_reloc = ctx->reloc_cover &&
                            (ctx->reloc_cover[opc / 8] & (uint8_t)(1u << (opc % 8)));
                        if (!opc_reloc) {
                            dsm70_force_imm16(ctx, instr_starts,
                                              (uint8_t *)instr_len, opc, sz);
                            continue;
                        }
                    }
                    /* GSOS61-36 follow-up.  A size=2 shift=0 interseg record right
                     * after a BRL opcode ($82) whose stored operand is the zero
                     * placeholder is that BRL's operand.  A cross-segment BRL
                     * stays a BRL with a cINTERSEG on it (GSOS61-36), and the
                     * generic rule below read `$82 <ptr>` as a `tag, pointer`
                     * table entry: the record is a data word and the opcode a
                     * data tag, so `brl` was lost -- 87 reloc_fidelity sites.
                     * `tl_startstop` is the archetype (the BRL's record sits one
                     * stride in front of a real tag/pointer table, so the table
                     * detector adopts it).  The linear walk is often width-
                     * desynchronised here (`ldy #$8028` read as `ldy #$28` +
                     * `bra`), so the opcode may be swallowed by the previous
                     * instruction: demote that one, as for abs16 below.  Not when
                     * the opcode byte is itself a relocated field. */
                    if (sz == 2 && (int8_t)seg->intersegs[r].shift == 0 &&
                        ctx->data[opc] == 0x82 &&
                        ctx->data[f] == 0 && ctx->data[f + 1] == 0 &&
                        !(ctx->reloc_cover &&
                          (ctx->reloc_cover[opc / 8] & (uint8_t)(1u << (opc % 8))))) {
                        if (instr_starts && instr_len) {
                            for (size_t k = 0; k < 4 && opc >= k + 1; k++) {
                                size_t cand = opc - 1 - k;
                                if (!(instr_starts[cand / 8] &
                                      (1u << (cand % 8))))
                                    continue;
                                uint8_t ilen = instr_len[cand];
                                if (ilen && cand + (size_t)ilen > opc)
                                    dsm70_mark_data(ctx, instr_starts,
                                                    instr_len, cand, ilen);
                                break;
                            }
                        }
                        dsm70_force_imm16(ctx, instr_starts,
                                          (uint8_t *)instr_len, opc, sz);
                        continue;
                    }
                    /* DSM-33: size=2 after BIT/JMP/JSR abs => force abs16.                     * Demote a prior instr that swallows the opcode (width
                     * desync) so JMP/JSR regain their instr_start. */
                    if (sz == 2 && dsm70_is_abs16_opcode(ctx->data[opc])) {
                        bool opc_reloc = ctx->reloc_cover &&
                            (ctx->reloc_cover[opc / 8] & (uint8_t)(1u << (opc % 8)));
                        if (!opc_reloc) {
                            if (instr_starts && instr_len) {
                                for (size_t k = 0; k < 4 && opc >= k + 1; k++) {
                                    size_t cand = opc - 1 - k;
                                    if (!(instr_starts[cand / 8] &
                                          (1u << (cand % 8))))
                                        continue;
                                    uint8_t ilen = instr_len[cand];
                                    if (ilen && cand + (size_t)ilen > opc)
                                        dsm70_mark_data(ctx, instr_starts,
                                                        instr_len, cand, ilen);
                                    break;
                                }
                            }
                            dsm70_force_imm16(ctx, instr_starts,
                                              (uint8_t *)instr_len, opc, sz);
                            continue;
                        }
                    }
                    dsm70_mark_data(ctx, instr_starts, instr_len, f, sz);
                    /* DSM-33: demote dc.b toolNum tag before size=2 DW. */
                    if (sz == 2)
                        dsm70_demote_size2_tag(ctx, instr_starts, instr_len, opc);
                }
                /* Ledger DSM-91.  The two loops above test the record's OWN
                 * bytes against the decode.  The record's TARGET is a second
                 * fact the object states: something addresses that byte, so an
                 * instruction can start there -- or data can -- but it cannot
                 * be the middle of an instruction unless the reference is a
                 * store (self-modifying code, the case DSM-88 already guards
                 * with the same opcode list).  Nine of the sixteen modules one
                 * site from perfect were this shape: `Kidding`'s `cmp
                 * >YouveGotToBeKidding_L4,X` named its target, but the target
                 * sat inside a mis-decoded instruction, so the name was an
                 * orphan equate and the reference assembled without a record.
                 * Marking the covering instruction as data lets DSM-54 seed the
                 * label and the emitter land on it. */
                for (size_t r = 0; r < seg->reloc_count + seg->interseg_count;
                     r++) {
                    size_t f, t;
                    uint8_t rsz = 0;
                    if (r < seg->reloc_count) {
                        if (seg->relocs[r].value >= seg->data_len) continue;
                        f = dsm70_seg_base + seg->relocs[r].offset;
                        t = dsm70_seg_base + seg->relocs[r].value;
                        rsz = seg->relocs[r].size;
                    } else {
                        const omf_interseg_t *is =
                            &seg->intersegs[r - seg->reloc_count];
                        size_t tso = 0, tsl = 0;
                        if (!omf_segment_num_to_unified_offset(ctx, is->seg_num,
                                                               &tso, &tsl))
                            continue;
                        if (is->seg_offset >= tsl) continue;
                        f = dsm70_seg_base + is->offset;
                        t = tso + is->seg_offset;
                        rsz = is->size;
                    }
                    if (t >= ctx->data_size || f >= ctx->data_size) continue;
                    /* Ledger DSM-33 MediaCtl R4 (2026-09-06).  A size=4
                     * cRELOC target can lose is_code to NUL-run demotion while
                     * the covering instruction's opcode byte stays coded:
                     * OldPrefix sits in a false `mvn $00,$00` from length-word
                     * $0054; DriverPath sits just past a DirPath Pascal string
                     * that the tracer decoded as code.  DSM-91's is_code[t]
                     * gate then skips, the emitter still consumes the spanning
                     * instruction, and the GLOBAL becomes an orphan EQU
                     * (reassembled without a cRELOC).  When is_code[t] is
                     * already clear but a coded instr_start still covers t,
                     * demote that instruction.  Require !is_code[t] so NotImp-1
                     * mid-operand sites (is_code set) are untouched; do not
                     * mark_all size=4. */
                    if (rsz == 4 && ctx->is_code && instr_starts && instr_len &&
                        !(ctx->is_code[t / 8] & (1u << (t % 8)))) {
                        for (size_t k = 0; k < 4 && t >= k + 1; k++) {
                            size_t cand = t - 1 - k;
                            if (!(instr_starts[cand / 8] &
                                  (1u << (cand % 8))))
                                continue;
                            if (!(ctx->is_code[cand / 8] &
                                  (1u << (cand % 8))))
                                break;
                            uint8_t ilen = instr_len[cand];
                            if (ilen && cand + (size_t)ilen > t) {
                                if (!(t + 1 < ctx->data_size &&
                                      (ctx->data[t] == 0x60 ||
                                       ctx->data[t] == 0x6B) &&
                                      symtab_name_for_value(
                                          ctx->symbols,
                                          ctx->base_address +
                                              (uint32_t)t + 1)) &&
                                    !dsm95_dispatch_minus_one(ctx, t))
                                    dsm70_mark_data(ctx, instr_starts,
                                                    instr_len, cand, ilen);
                            }
                            break;
                        }
                    }
                    if (!ctx->is_code ||
                        !(ctx->is_code[t / 8] & (1u << (t % 8))))
                        continue;
                    /* The scan above sees the segment as the output walk does
                     * (DSM-92), so an absent start under a code byte is the
                     * emitter's verdict, not the scan's silence.  Before DSM-92
                     * `test_cidar_regression` test 13 -- heuristic recovery
                     * finding `LDA #$2A / RTS` inside a detected data region --
                     * had no start recorded and the `LDA` came back `DB`. */
                    if (instr_starts[t / 8] & (1u << (t % 8))) continue;
                    /* `Entry-1` is the RTL/RTS dispatch convention (the toolbox
                     * call tables are `dc.l Proc-1`, ASM-60): the byte BEFORE a
                     * LABELLED entry is the last byte of whatever precedes it, and
                     * addressing it says nothing about that.  The label matters:
                     * the byte before a mere decode boundary is the commonest
                     * shape of a mis-decoded table (`test_target_contradiction`),
                     * and exempting it lost that fixture. */
                    /* Ledger DSM-33 R4 DL/DW (2026-09-06).  Entry-1 is the
                     * RTL/RTS dispatch idiom (`dc.l Proc-1`): the byte before a
                     * labelled code entry is the previous routine's `rtl`/`rts`.
                     * Requiring only "labelled instr_start at t+1" also matched
                     * adjacent Pascal strings (SpeStr/Spe1str, ShastonB/ShastonI)
                     * and skipped mark_data, leaving R4 targets as orphan EQUs
                     * / absolute DW.  Gate on RTS/RTL at `t`. */
                    if (t + 1 < ctx->data_size &&
                        (ctx->data[t] == 0x60 || ctx->data[t] == 0x6B) &&
                        (instr_starts[(t + 1) / 8] & (1u << ((t + 1) % 8))) &&
                        symtab_name_for_value(ctx->symbols,
                                              ctx->base_address + (uint32_t)t + 1))
                        continue;
                    if (dsm95_dispatch_minus_one(ctx, t)) continue;
                    if (t + 1 < ctx->data_size &&
                        (instr_starts[(t + 1) / 8] & (1u << ((t + 1) % 8))) &&
                        (ctx->is_code[(t + 1) / 8] & (1u << ((t + 1) % 8))) &&
                        dsm120_exported_code_label(ctx, t + 1))
                        continue;
                    if (f > 0 &&
                        (instr_starts[(f - 1) / 8] & (1u << ((f - 1) % 8)))) {
                        uint8_t opc = ctx->data[f - 1];
                        switch (opc) {
                            case 0x8D: case 0x8F: case 0x9D: case 0x99:
                            case 0x9F:                            /* STA */
                            case 0x8E: case 0x8C: case 0x9C: case 0x9E:
                                continue;                /* STX/STY/STZ */
                            default: break;
                        }
                    }
                    dsm70_mark_data(ctx, instr_starts, instr_len, t, 1);
                }
                /* DSM-33: re-force abs/imm after mark_data and DSM-91.  A later inconsistent
                 * site can walk back onto a just-forced ABS/JMP and clear is_code
                 * (FakeMouse `pha/phx/jmp &SEGREF` was forced then demoted by a
                 * neighbour).  One more pass restores the force without fighting
                 * each mark in order. */
                for (size_t r = 0; r < seg->reloc_count + seg->interseg_count; r++) {
                    size_t f;
                    uint8_t sz;
                    int8_t shift = 0;
                    if (r < seg->reloc_count) {
                        f = dsm70_seg_base + seg->relocs[r].offset;
                        sz = seg->relocs[r].size;
                        shift = (int8_t)seg->relocs[r].shift;
                    } else {
                        omf_interseg_t *is =
                            &seg->intersegs[r - seg->reloc_count];
                        f = dsm70_seg_base + is->offset;
                        sz = is->size;
                        shift = (int8_t)is->shift;
                    }
                    if (f == 0 || f + sz > ctx->data_size) continue;
                    if (!(sz == 2 || (sz == 1 && dsm106_byte_window_shift(shift)))) continue;
                    size_t opc = f - 1;
                    bool consistent =
                        ((instr_starts[opc / 8] & (1u << (opc % 8))) &&
                         instr_len && instr_len[opc] == (uint8_t)(1 + sz)) ||
                        dsm104_block_move_bank(ctx, instr_starts, instr_len, f, sz);
                    if (consistent) continue;
                    /* Re-apply only when still inconsistent after mark_data /
                     * DSM-91.  Do not touch already-consistent sites. */
                    if (dsm70_is_imm_mx_opcode(ctx->data[opc])) {
                        bool opc_reloc = ctx->reloc_cover &&
                            (ctx->reloc_cover[opc / 8] & (uint8_t)(1u << (opc % 8)));
                        if (!opc_reloc) {
                            dsm70_force_imm16(ctx, instr_starts,
                                              (uint8_t *)instr_len, opc, sz);
                            continue;
                        }
                    }
                    if (sz == 2 && dsm70_is_abs16_opcode(ctx->data[opc])) {
                        bool opc_reloc = ctx->reloc_cover &&
                            (ctx->reloc_cover[opc / 8] & (uint8_t)(1u << (opc % 8)));
                        if (!opc_reloc) {
                            if (instr_starts && instr_len) {
                                for (size_t k = 0; k < 4 && opc >= k + 1; k++) {
                                    size_t cand = opc - 1 - k;
                                    if (!(instr_starts[cand / 8] &
                                          (1u << (cand % 8))))
                                        continue;
                                    uint8_t ilen = instr_len[cand];
                                    if (ilen && cand + (size_t)ilen > opc)
                                        dsm70_mark_data(ctx, instr_starts,
                                                        instr_len, cand, ilen);
                                    break;
                                }
                            }
                            dsm70_force_imm16(ctx, instr_starts,
                                              (uint8_t *)instr_len, opc, sz);
                        }
                    }
                }

                dsm70_seg_base += seg->data_len;
            }
        }

        /* Ledger DSM-54.  A relocation TARGET is, by definition, an address the
         * program refers to -- that is the record's entire content.  `targets[]`
         * is exactly that set, and every other producer feeds it (a branch, a
         * call, a jump-table entry) so the address gets a label.  Relocation
         * targets never did, so HALF of them were unnamed -- 2237 in code, 465
         * in data -- and both DSM-52 and DSM-53 decline a site whose target has
         * no label, rightly, because naming an address nothing points at is
         * DSM-03.  Here the object says something points there.
         *
         * Seeded HERE, not in `build_reloc_cover`, and both reasons were found
         * by the gates rather than by reading:
         *
         *   - `instr_starts` exists only at this point, and a target landing
         *     INSIDE an instruction splits it: one module came back
         *     `differs_mid_instruction` and code identity went 157 -> 156.
         *     That is DSM-27's rule -- do not put a label inside an instruction.
         *   - seeding before heuristic discovery SUPPRESSED it.  The heuristic
         *     pass only marks an address it discovers itself, so pre-seeding
         *     took `recovery.heuristic_targets` to zero and
         *     `test_cidar_regression` failed.  Discovery must run first and
         *     keep its credit. */
        for (size_t i = 0; i < ctx->intraseg_site_count; i++) {
            /* Ledger DSM-65/DSM-67.  Seeding a four-byte record's TARGET was
             * held back while it cost 21 fabrications.  DSM-67 removed the cause
             * -- a two-byte reference emitted at offset+2 of a four-byte record,
             * covered but only HALF a field -- so seeding now pays: measured
             * with DSM-67, kept 7950 -> 7966 and lost 3177 -> 3161 against no
             * change in fabrications. */
            uint32_t taddr = ctx->base_address + ctx->intraseg_sites[i].tflat;
            if (taddr < ctx->base_address ||
                taddr >= ctx->base_address + ctx->data_size) continue;
            size_t toff = (size_t)(taddr - ctx->base_address);
            bool mid_instruction =
                instr_starts && ctx->is_code &&
                (ctx->is_code[toff / 8] & (1 << (toff % 8))) &&
                !(instr_starts[toff / 8] & (1 << (toff % 8)));
            /* Ledger DSM-88.  The guard above exists for a self-modifying-code
             * target -- `sta >inst+1` (DSM-42) -- which really does point
             * inside an instruction.  Every OTHER reference into the middle of
             * a decoded instruction (`pea table`, `lda table,X`, a `DW`
             * entry) says the decode is wrong there, and a label at the target
             * makes DSM-27's straddle rule resynchronise the walk.  Told apart
             * by the referencing site: a STORE opcode in front of the record
             * is the SMC shape and keeps the guard; anything else seeds.
             * Measured: +61 correct, code identity held, arbiter unchanged. */
            /* Ledger DSM-93.  A target one byte before a LABELLED address is
             * the RTL/RTS dispatch idiom -- `dc.l Proc-1`, every tool-set call
             * table, live in the objects since ASM-60.  It gets no label of its
             * own: one there sits inside whatever precedes the entry (the
             * previous routine's `rtl`), and four modules lost code identity to
             * exactly that.  The data emitters spell the reference `Proc-1`. */
            /* The entry at the next byte must lie in the SITE's segment: that
             * is what makes `Entry-1` the same local record.  An entry at
             * offset 0 of the site's own segment puts the target on the
             * previous segment's last byte -- `tl/tl`'s and `Patch/Setup`'s
             * call tables -- and a label THERE would name a foreign address. */
            /* Ledger DSM-33 / DSM-93 extension (2026-09-05).  When Entry is NOT
             * already labelled -- typical for a local `NotImp` stub that only
             * appears as `NotImp-1` in a call table -- the old rule fell through
             * and either seeded the -1 byte (mid-instruction / mid-operand) or
             * seeded nothing useful.  MM lost all 14 of its `DC.L NotImp-1`
             * size=4 sites into `DB` runs.  NotImp-1 lands on the high byte of
             * the preceding `jmp`'s operand (a cINTERSEG size=2 field), so the
             * -1 byte is mid-reloc-field as well as mid-instruction.
             *
             * Ensure Entry is labelled and never label the -1 byte whenever
             * the target is mid-instruction OR mid-reloc-field (covered but
             * not a record start). */
            if (toff + 1 < ctx->data_size &&
                disasm_flat_seg_base(ctx, ctx->intraseg_sites[i].flat) ==
                    disasm_flat_seg_base(ctx, (uint32_t)toff + 1)) {
                bool entry_named =
                    symtab_name_for_value(ctx->symbols, taddr + 1) != NULL;
                bool mid_reloc_field = false;
                if (ctx->reloc_cover &&
                    (ctx->reloc_cover[toff / 8] & (1u << (toff % 8))) &&
                    !(ctx->rec_start_size && ctx->rec_start_size[toff]))
                    mid_reloc_field = true;
                /* Ledger DSM-33 R4 DL/DW (2026-09-06).  Keep DSM-93 NotImp-1
                 * / Entry-1 continue behavior, but do NOT treat adjacent DATA
                 * labels (SpeStr at Spe1str-1) as Entry-1: those must seed `t`
                 * so size=4 cRELOC recovers.  Classic Entry-1 still requires
                 * RTS/RTL at `t` (DSM-91 gate); NotImp-1 remains mid-field. */
                bool entry_is_code =
                    instr_starts &&
                    (instr_starts[(toff + 1) / 8] & (1u << ((toff + 1) % 8))) &&
                    ctx->is_code &&
                    (ctx->is_code[(toff + 1) / 8] & (1u << ((toff + 1) % 8)));
                bool entry1_idiom =
                    (ctx->data[toff] == 0x60 || ctx->data[toff] == 0x6B);
                /* Ledger DSM-93 (HOST-01 2026-09-06).  adjacent_data must not
                 * fire when wrong-width paint covered a real ENTRY at t+1 as
                 * an operand (!entry_is_code): fixture is loc-1 into lda
                 * #imm16 high byte with ENTRY loc = RTS.  Detect by RTS/RTL
                 * at t+1 so SpeStr-at-Spe1str-1 data labels still seed. */
                bool entry_return =
                    (toff + 1 < ctx->data_size &&
                     (ctx->data[toff + 1] == 0x60 ||
                      ctx->data[toff + 1] == 0x6B));
                bool adjacent_data =
                    entry_named && !entry_is_code && !entry1_idiom &&
                    !entry_return;
                /* DSM-33 SUPER residual (tl lda #addPages): a load-IMM
                 * address target that is mid_instruction must demote the
                 * covering decode (below), not Entry-1-continue. */
                uint32_t site0 = ctx->intraseg_sites[i].flat;
                uint8_t iop0 = (site0 > 0 && site0 < ctx->data_size)
                    ? ctx->data[site0 - 1] : 0;
                bool load_imm_addr =
                    ctx->intraseg_sites[i].size == 2 &&
                    (iop0 == 0xA9 || iop0 == 0xA2 || iop0 == 0xA0) &&
                    mid_instruction;
                if (!adjacent_data && !load_imm_addr &&
                    (entry_named || mid_instruction || mid_reloc_field)) {
                    if (!entry_named)
                        add_target(ctx, taddr + 1);
                    continue;
                }
            }
            if (mid_instruction) {
                bool smc = false;
                uint32_t site = ctx->intraseg_sites[i].flat;
                if (site > 0 && site < ctx->data_size) {
                    uint8_t opc = ctx->data[site - 1];
                    switch (opc) {
                        case 0x8D: case 0x8F: case 0x9D: case 0x99: case 0x9F:  /* STA */
                        case 0x8E: case 0x8C: case 0x9C: case 0x9E:             /* STX/STY/STZ */
                            smc = true; break;
                        default: break;
                    }
                }
                if (smc) continue;
            }
            /* DSM-33 SUPER residual (tl_startstop lda #addPages): load-IMM
             * address targets under a false BRK/desync become orphan EQU so
             * #Label declines and code at Label stays desynced.  Skip when
             * the IMM matches a nearby table-length symdiff. */
            {
                uint32_t site = ctx->intraseg_sites[i].flat;
                uint32_t val = ctx->intraseg_sites[i].val & 0xFFFF;
                if (ctx->intraseg_sites[i].size == 2 && site > 0 &&
                    site < ctx->data_size && toff < ctx->data_size) {
                    uint8_t iop = ctx->data[site - 1];
                    if (iop == 0xA9 || iop == 0xA2 || iop == 0xA0) {
                        bool symdiff_len = false;
                        uint32_t sbase = disasm_flat_seg_base(ctx, site);
                        for (uint32_t at = site + 2;
                             !symdiff_len && at + 3 <= (uint32_t)ctx->data_size &&
                             at < site + 20; at++) {
                            const struct intraseg_site *ref =
                                disasm_intraseg_at(
                                    ctx, ctx->base_address + at + 1, 2);
                            if (!ref) continue;
                            uint32_t start = ref->val & 0xFFFF;
                            for (unsigned bias = 0; bias <= 4; bias += 2) {
                                uint32_t e2 = sbase + start + val + bias;
                                if (e2 >= ctx->data_size) continue;
                                if (ctx->symbols &&
                                    symtab_name_for_value(
                                        ctx->symbols,
                                        ctx->base_address + e2) != NULL) {
                                    symdiff_len = true;
                                    break;
                                }
                            }
                        }
                        if (!symdiff_len) {
                            bool demoted = false;
                            if (instr_starts && instr_len) {
                                for (size_t k = 0; k < 4 && toff >= k + 1; k++) {
                                    size_t cand = toff - 1 - k;
                                    if (!(instr_starts[cand / 8] &
                                          (1u << (cand % 8))))
                                        continue;
                                    /* Only demote BRK/COP desync covers — a
                                     * broad swallow demote regressed IW by 27. */
                                    uint8_t copc = ctx->data[cand];
                                    if (copc != 0x00 && copc != 0x02 &&
                                        !mid_instruction)
                                        continue;
                                    uint8_t ilen = instr_len[cand];
                                    if (!ilen) {
                                        cpu_state_t st = ctx->cpu_state;
                                        disasm_instr_t tmp;
                                        int n = disasm_instruction_internal(
                                            ctx->data + cand,
                                            ctx->data_size - cand,
                                            ctx->base_address + (uint32_t)cand,
                                            &st, ctx->options.cpu_target, &tmp);
                                        if (n > 0 && n < 256) ilen = (uint8_t)n;
                                    }
                                    if (ilen && cand + (size_t)ilen > toff) {
                                        dsm70_mark_data(ctx, instr_starts,
                                                        instr_len, cand, ilen);
                                        demoted = true;
                                    }
                                }
                            }
                            if (demoted || mid_instruction) {
                                dsm33_force_landable(ctx, (uint32_t)toff);
                                if (instr_starts) {
                                    instr_starts[toff / 8] |=
                                        (uint8_t)(1u << (toff % 8));
                                    if (instr_len) instr_len[toff] = 0;
                                }
                                if (ctx->is_code)
                                    ctx->is_code[toff / 8] |=
                                        (uint8_t)(1u << (toff % 8));
                                if (ctx->is_data)
                                    ctx->is_data[toff / 8] &=
                                        (uint8_t)~(1u << (toff % 8));
                            }
                        }
                    }
                }
            }
            add_target(ctx, taddr);
        }

        /* Ledger DSM-33.  Bank-word (shift=-16) targets need a landable NAME
         * so emit can spell bare `^Label` / `Label>>16`.  Without seeding,
         * IW CompleteWrite and QDAux seedfill fell back to `anchor+$delta>>16`,
         * which asmiigs does not relocate unless ROSETTA_RELOC_ORG_OFFSET. */
        for (size_t i = 0; i < ctx->bankword_site_count; i++) {
            uint32_t taddr = ctx->base_address + ctx->bankword_sites[i].tflat;
            if (taddr < ctx->base_address ||
                taddr >= ctx->base_address + ctx->data_size) continue;
            size_t toff = (size_t)(taddr - ctx->base_address);
            bool mid_instruction =
                instr_starts && ctx->is_code &&
                (ctx->is_code[toff / 8] & (1 << (toff % 8))) &&
                !(instr_starts[toff / 8] & (1 << (toff % 8)));
            /* Same SMC store guard as intraseg seeding. */
            bool smc = false;
            uint32_t site = ctx->bankword_sites[i].flat;
            if (site > 0 && site < ctx->data_size) {
                uint8_t opc = ctx->data[site - 1];
                switch (opc) {
                    case 0x8D: case 0x8F: case 0x9D: case 0x99: case 0x9F:
                    case 0x8E: case 0x8C: case 0x9C: case 0x9E:
                        smc = true; break;
                    default: break;
                }
            }
            if (smc) continue;
            /* Demote any instruction whose decoded length would SWALLOW this
             * bank-word target — including when is_code is clear on the target
             * byte itself.  QDAux seedfill BlackPat ($0B95): ColorTable ends in
             * $FFFF with instr_start at $0B93; emit decodes opcode $FF as
             * 4-byte `sbc >...,X` and advances past BlackPat's first word to
             * $0B97, so the landable label is never emitted and DSM-72
             * suppresses `#^data_000B95`.  mid_instruction alone misses that
             * shape because is_code[target]==0. */
            (void)mid_instruction;
            if (instr_starts && instr_len) {
                for (size_t k = 0; k < 4 && toff >= k + 1; k++) {
                    size_t cand = toff - 1 - k;
                    if (!(instr_starts[cand / 8] & (1u << (cand % 8))))
                        continue;
                    uint8_t ilen = instr_len[cand];
                    if (!ilen) {
                        /* Start bit set but length missing: decode like the
                         * simulation / emit walkers. */
                        cpu_state_t st = ctx->cpu_state;
                        disasm_instr_t tmp;
                        int n = disasm_instruction_internal(
                            ctx->data + cand, ctx->data_size - cand,
                            ctx->base_address + (uint32_t)cand, &st,
                            ctx->options.cpu_target, &tmp);
                        if (n > 0 && n < 256) ilen = (uint8_t)n;
                    }
                    if (ilen && cand + (size_t)ilen > toff) {
                        dsm70_mark_data(ctx, instr_starts, instr_len,
                                        cand, ilen);
                        if (ctx->is_code)
                            ctx->is_code[toff / 8] &=
                                (uint8_t)~(1u << (toff % 8));
                        if (ctx->is_data)
                            ctx->is_data[toff / 8] |=
                                (uint8_t)(1u << (toff % 8));
                    }
                    break;
                }
            }
            add_target(ctx, taddr);
            /* Force landable so emit spells bare ^Name even when the first
             * walker would treat a zero-pattern (blackPat) as mid-BRK. */
            if (!ctx->landable_fix)
                ctx->landable_fix = (uint8_t *)calloc(
                    (ctx->data_size + 7) / 8, 1);
            if (ctx->landable_fix)
                ctx->landable_fix[toff / 8] |= (uint8_t)(1u << (toff % 8));
        }

        /* Add xref data read/write targets for labeling.
         * Skip targets that are already inside data regions — labeling
         * individual bytes within a DB run just fragments the output. */
        if (ctx->disasm_xref_ctx) {
            for (size_t xi = 0; xi < ctx->disasm_xref_ctx->ref_count; xi++) {
                disasm_xref_entry_t *ref = &ctx->disasm_xref_ctx->refs[xi];
                if ((ref->type == DISASM_XREF_DATA_READ ||
                     ref->type == DISASM_XREF_DATA_WRITE) &&
                    ref->to_addr >= bin_start && ref->to_addr < bin_end &&
                    !is_data_at(ctx, ref->to_addr)) {
                    add_target(ctx, ref->to_addr);
                }
            }
        }

        for (size_t i = 0; i < ctx->target_count; i++) {
            if (ctx->targets[i] >= bin_start && ctx->targets[i] < bin_end) {
                uint32_t off = ctx->targets[i] - bin_start;
                /* Targets not at instruction starts get data_ prefix, UNLESS the
                 * flow tracer confirmed them as code (the linear scan walk may miss
                 * instruction starts due to different M/X assumptions). */
                bool is_data_target = (instr_starts &&
                    !(instr_starts[off / 8] & (1 << (off % 8))));
                if (is_data_target && ctx->is_code &&
                    (ctx->is_code[off / 8] & (1 << (off % 8)))) {
                    is_data_target = false;  /* Flow tracer says code */
                }
                /* Mirror the output walker's data/code decision: if the byte
                 * would be treated as data during output, force data_ prefix.
                 * This covers: is_data bitmap, cpu_strict invalidity, and
                 * flow-traced-but-not-code (is_code exists but bit not set). */
                if (is_data_at(ctx, ctx->targets[i])) {
                    is_data_target = true;
                }
                if (ctx->options.cpu_strict &&
                    !lib65816_validate_opcode_for_cpu(ctx->data[off], ctx->options.cpu_target)) {
                    is_data_target = true;
                }
                if (ctx->is_code && !(ctx->is_code[off / 8] & (1 << (off % 8)))) {
                    is_data_target = true;
                }
                /* After inline param re-trace, is_code may be set for addresses
                 * that also have is_data set.  is_code wins — if the flow tracer
                 * confirmed this is code, don't give it a data_ prefix. */
                if (is_data_target && ctx->is_code &&
                    (ctx->is_code[off / 8] & (1 << (off % 8)))) {
                    is_data_target = false;
                }
                /* JSR/JMP targets should never get data_ prefix — promote to
                 * code. This runs LAST so it overrides all data demotion checks:
                 * if a real JSR/JMP targets this address, treat it as code
                 * regardless of flow tracer coverage or cpu_strict invalidity. */
                if (is_data_target && ctx->disasm_xref_ctx) {
                    disasm_xref_entry_t xrefs[8];
                    size_t xn = disasm_xref_get_refs_to(ctx->disasm_xref_ctx,
                        ctx->targets[i], xrefs, 8);
                    for (size_t xr = 0; xr < xn; xr++) {
                        if (xrefs[xr].type == DISASM_XREF_CALL ||
                            xrefs[xr].type == DISASM_XREF_JUMP) {
                            is_data_target = false;
                            break;
                        }
                    }
                }

                /* Skip if user already provided a symbol for this address */
                if (ctx->user_symbols &&
                    usym_has_symbol(ctx->user_symbols, ctx->targets[i], 0))
                    continue;

                /* Skip if already has a symbol (from earlier pass) */
                if (symtab_name_for_value(ctx->symbols, ctx->targets[i]))
                    continue;

                /* Data region targets get data_ prefix */
                if (is_data_target) {
                    char label[32];
                    snprintf(label, sizeof(label), "data_%06X", ctx->targets[i]);
                    symtab_define(ctx->symbols, label, ctx->targets[i], SYM_LABEL, 0);
                    continue;
                }

                /* Determine semantic prefix based on analysis results */
                const char *prefix = "L";  /* Default fallback */

                /* Check if target is a function entry (JSR/JSL destination) */
                bool is_call_dest = false;
                for (size_t ce = 0; ce < ctx->call_edge_count; ce++) {
                    if (ctx->call_edges[ce].callee == ctx->targets[i]) {
                        is_call_dest = true;
                        break;
                    }
                }
                if (!is_call_dest) {
                    for (size_t fi = 0; fi < ctx->func_info_count; fi++) {
                        if (ctx->func_info[fi].entry == ctx->targets[i]) {
                            is_call_dest = true;
                            break;
                        }
                    }
                }
                /* Also check xrefs for CALL type — gap recovery and
                 * other late-stage passes may add synthetic CALL xrefs
                 * that aren't in call_edges[]. */
                if (!is_call_dest && ctx->disasm_xref_ctx) {
                    disasm_xref_entry_t xrefs_chk[4];
                    size_t xn = disasm_xref_get_refs_to(ctx->disasm_xref_ctx,
                        ctx->targets[i], xrefs_chk, 4);
                    for (size_t xr = 0; xr < xn; xr++) {
                        if (xrefs_chk[xr].type == DISASM_XREF_CALL) {
                            is_call_dest = true;
                            break;
                        }
                    }
                }

                if (is_call_dest) {
                    prefix = "sub";
                } else {
                    /* Check pattern type at this exact address (must match pattern
                     * start, not middle — a branch into the middle of a pattern
                     * should not inherit that pattern's label prefix) */
                    pattern_type_t pat = PATTERN_NONE;
                    for (size_t pi = 0; pi < ctx->pattern_count; pi++) {
                        if (ctx->targets[i] == ctx->patterns[pi].start_addr) {
                            pat = ctx->patterns[pi].type;
                            break;
                        }
                    }
                    switch (pat) {
                        case PATTERN_PROLOGUE:       prefix = "func"; break;
                        case PATTERN_DISPATCH_TABLE: prefix = "dispatch"; break;
                        case PATTERN_SWITCH_TABLE:   prefix = "case"; break;
                        case PATTERN_LOOP_COUNTER:   prefix = "loop"; break;
                        case PATTERN_STRING_PRINT:   prefix = "print"; break;
                        case PATTERN_INTERRUPT:      prefix = "irq"; break;
                        case PATTERN_ROM_VECTOR:     prefix = "vec"; break;
                        case PATTERN_POINTER_TABLE:  prefix = "ptrtbl"; break;
                        case PATTERN_VECTOR_TABLE:   prefix = "vectbl"; break;
                        case PATTERN_STRING_TABLE:   prefix = "strtbl"; break;
                        case PATTERN_TOOLBOX_CALL:   prefix = "tool"; break;
                        case PATTERN_GSOS_CALL:      prefix = "gsos"; break;
                        case PATTERN_PRODOS_MLI:     prefix = "mli"; break;
                        default:
                            prefix = "loc";  /* Branch-only target */
                            break;
                    }
                }

                char label[32];
                snprintf(label, sizeof(label), "%s_%06X", prefix, ctx->targets[i]);
                symtab_define(ctx->symbols, label, ctx->targets[i], SYM_LABEL, 0);
            }
        }
        free(instr_starts);
        free(instr_len);
    }

    /* Pattern-based name inference: rename auto-labels to meaningful names
     * based on hardware access, ROM calls, structural patterns, etc.
     * Runs after auto-label generation, before AI enrichment. */
    if (ctx->options.auto_symbols && ctx->disasm_xref_ctx) {
        name_inference_run(ctx);
    }

    /* TUNE-003: screen-memory line-table detection.  Runs after
     * ALL flow-recovery, xref analysis, and name inference has completed
     * so the detector's is_code / CFG-edge / xref guards reject any
     * candidate address that the analyzer has already classified as code.
     * Previously this ran earlier (right after recover_code_gaps +
     * validate_code_regions) which produced false positives like
     * Applesoft's $293E that is reachable by fall-through from a
     * block not yet traced at the earlier phase. */
    if (ctx->options.auto_symbols) {
        detect_screen_line_tables(ctx);
    }

    /* DP variable inference: detect and name game-specific zero-page variables
     * not covered by standard equates. Runs after label generation so it can
     * check which DP locations are already named. Must run before output. */
    if (ctx->options.emit_equates && ctx->instr_cache &&
        ctx->instr_cache_count > 0) {
        analyze_dp_variables(ctx);
    }

    /* AI multi-pass enrichment (after analysis, before output) */
    if (ctx->ai_ctx && (ctx->ai_name_mode || ctx->ai_describe_mode)) {
        ai_enrich_functions((ai_context_t *)ctx->ai_ctx, ctx,
                            ctx->ai_name_mode, ctx->ai_describe_mode);
    }

    /* Sprint 6.4: Apply project label overrides into symbol table.
     * Project annotations with user_name set override auto-generated labels.
     * This runs after auto-labeling and AI enrichment so that user labels
     * from the project file have final authority over all other naming.
     *
     * We directly rename existing symbols (replacing sym->name) rather than
     * adding new entries. This avoids duplicate-value issues in the hash
     * table. Since we only do value->name reverse lookups after this point,
     * the symbol staying in the old name's hash bucket is harmless. */
    if (ctx->project && ctx->project->annotation_count > 0 && ctx->symbols) {
        size_t applied = 0;
        for (size_t i = 0; i < ctx->project->annotation_count; i++) {
            const project_annotation_t *ann = &ctx->project->annotations[i];
            if (!ann->user_name) continue;

            /* Check if this address is within the binary range */
            if (ann->address < ctx->base_address ||
                ann->address >= ctx->base_address + ctx->data_size) continue;

            /* Find existing symbol at this address */
            symbol_t *sym = symtab_find_by_value(ctx->symbols, ann->address);
            if (sym) {
                /* Store original name in annotation for round-trip tracking */
                if (!ann->original_name) {
                    ((project_annotation_t *)ann)->original_name = disasm_strdup(sym->name);
                }
                /* Rename the symbol in place */
                free(sym->name);
                sym->name = disasm_strdup(ann->user_name);
            } else {
                /* No existing symbol — create a new one */
                symtab_define(ctx->symbols, ann->user_name, ann->address, SYM_LABEL, 0);
            }
            applied++;
        }
        if (applied > 0 && ctx->options.verbosity_level >= 1) {
            fprintf(stderr, "Applied %zu project label override%s\n",
                    applied, applied == 1 ? "" : "s");
        }
    }

    /* Generate output based on format */
    if (ctx->options.output_format == DISASM_OUTPUT_JSON) {
        output_json(ctx);
    } else if (ctx->options.output_format == DISASM_OUTPUT_DOT) {
        /* DOT format requires flow tracing */
        if (!ctx->options.trace_flow) {
            /* Force flow tracing for DOT output */
            uint32_t entry = ctx->options.entry_point ? ctx->options.entry_point
                                                      : ctx->base_address;
            trace_code_flow(ctx, entry, ctx->cpu_state);
            cpu_state_t ts = detect_entry_cpu_state(ctx, entry);
            for (size_t i = 0; i < ctx->target_count; i++) {
                trace_code_flow(ctx, ctx->targets[i], ts);
            }
            discover_heuristic_entries(ctx, ts);
            detect_loops(ctx);
        }
        output_dot(ctx);
    } else if (ctx->options.output_format == DISASM_OUTPUT_MARKDOWN) {
        /* Markdown report requires flow tracing */
        if (!ctx->options.trace_flow) {
            uint32_t entry = ctx->options.entry_point ? ctx->options.entry_point
                                                      : ctx->base_address;
            trace_code_flow(ctx, entry, ctx->cpu_state);
            cpu_state_t ts2 = detect_entry_cpu_state(ctx, entry);
            for (size_t i = 0; i < ctx->target_count; i++) {
                trace_code_flow(ctx, ctx->targets[i], ts2);
            }
            discover_heuristic_entries(ctx, ts2);
            detect_loops(ctx);
            build_call_graph(ctx);
        }
        output_markdown(ctx);
    } else if (ctx->options.output_format == DISASM_OUTPUT_HTML) {
        /* HTML output requires flow tracing for patterns */
        if (!ctx->options.trace_flow) {
            uint32_t entry = ctx->options.entry_point ? ctx->options.entry_point
                                                      : ctx->base_address;
            trace_code_flow(ctx, entry, ctx->cpu_state);
            cpu_state_t ts3 = detect_entry_cpu_state(ctx, entry);
            for (size_t i = 0; i < ctx->target_count; i++) {
                trace_code_flow(ctx, ctx->targets[i], ts3);
            }
            discover_heuristic_entries(ctx, ts3);
            detect_data_regions(ctx);
            detect_strings(ctx);
            detect_loops(ctx);
            build_call_graph(ctx);
        }
        output_html(ctx);
    } else {
        g_dsm72_ctx = ctx;
        /* Output header */
        output_header(ctx);

        /* Output analysis summary if flow tracing was done */
        output_analysis_summary(ctx);

        /* Disassemble */
        disassemble_linear(ctx);
    }

    /* Close output */
    if (ctx->output != stdout) {
        fclose(ctx->output);
        ctx->output = NULL;
    }

    /* Ledger DSM-03: refuse to exit 0 on a source that cannot assemble back.
     * Collected silently: DSM-59's second pass usually FIXES what this finds,
     * and the reporting call below is the one that speaks. */
    selfcheck_emitted_symbols(ctx, false);

    /* Ledger DSM-59.  If the first pass referenced names nothing defines, emit
     * ONCE MORE with those names suppressed, so the referring sites fall back
     * to the literal value they were substituting for.
     *
     * Why a second pass is sound here, and why it is cheap:
     *
     *   - `disassemble_linear` is effectively pure over `ctx`.  It defines no
     *     symbols and assigns exactly one field (`func_reads_kbd`), so running
     *     it again cannot change what the first run decided.
     *   - suppression changes operand TEXT only -- `DW loc_000072` becomes
     *     `DW $0072` -- never a byte count, a directive, or where a data run
     *     splits.  So the set of labels the second pass DEFINES is identical to
     *     the first's, and the fix cannot chase its own tail.
     *   - it runs only when the first pass was already going to be refused,
     *     which on a healthy object is never.
     *
     * This is the structural half of the defect that blocked DSM-57 through
     * four attempts: a name is chosen at a referring site by asking the symbol
     * table, while the decision to DEFINE it belongs to whichever emitter later
     * walks those bytes, and nothing connected the two. */
    /* Ledger DSM-82: the same second pass also serves a name the first pass
     * defined TWICE (an orphan EQU for an address the emitter then labelled);
     * the self-check has folded those addresses into `landable_fix`. */
    if ((ctx->suppressed_count || ctx->dsm82_fixups) && ctx->options.output_file &&
        ctx->options.output_format == DISASM_OUTPUT_ASM) {
        unsigned first_pass_errors = ctx->error_count;
        ctx->error_count = 0;
        ctx->output = fopen(ctx->options.output_file, "w");
        if (!ctx->output) {
            ctx->output = stdout;
            ctx->error_count = first_pass_errors;
        } else {
            g_dsm72_ctx = ctx;
            output_header(ctx);
            output_analysis_summary(ctx);
            disassemble_linear(ctx);
            fclose(ctx->output);
            ctx->output = NULL;
            /* Re-check.  A name still undefined after suppression is a
             * different defect and must still refuse -- this pass is a fix for
             * one cause, not a way to silence the gate. */
            selfcheck_emitted_symbols(ctx, true);
        }
    }
    else if (ctx->suppressed_count) {
        /* No second pass available for this output mode, so the first pass's
         * findings stand and must be REPORTED -- re-read and say so.  Costs an
         * extra file read only on a run that was already going to fail. */
        ctx->error_count = 0;
        selfcheck_emitted_symbols(ctx, true);
    }

    /* Sprint 6.4: Auto-save project with discovered analysis results.
     * Persists labels, function boundaries, and annotations so that
     * subsequent runs can build on previous analysis iteratively. */
    if (ctx->options.input_file) {
        /* Ledger DSM-19.  `--project FILE` said "Load/create project file for
         * annotations" and only ever LOADED it: the save path unconditionally
         * built `<input>.dproj`, so every annotation a user made through the
         * named project was written to a sidecar they had not asked for and the
         * file they passed was left as they found it.  A round trip through
         * `--project` therefore lost work silently -- the load half worked, which
         * is what made it look like it was doing its job.  Save where we loaded
         * from; the sidecar remains the default when no project was named. */
        char proj_path[512];
        if (ctx->options.project_file && ctx->options.project_file[0]) {
            snprintf(proj_path, sizeof(proj_path), "%s", ctx->options.project_file);
        } else {
            snprintf(proj_path, sizeof(proj_path), "%s.dproj", ctx->options.input_file);
        }

        if (!ctx->project) {
            ctx->project = project_create("deasmiigs");
        }

        if (ctx->project) {
            /* Register the input file in the project */
            project_add_file(ctx->project, ctx->options.input_file);
            project_mark_file_updated(ctx->project, ctx->options.input_file);

            /* Record the output file path if specified */
            if (ctx->options.output_file) {
                project_file_t *pf = project_find_file(ctx->project, ctx->options.input_file);
                if (pf) {
                    free(pf->output_path);
                    pf->output_path = disasm_strdup(ctx->options.output_file);
                }
            }

            /* Save discovered auto-labels as annotations (original_name field)
             * so that future user renames can track what was auto-generated. */
            if (ctx->symbols && ctx->options.auto_symbols) {
                for (size_t i = 0; i < ctx->target_count; i++) {
                    uint32_t taddr = ctx->targets[i];
                    const char *sym = symtab_name_for_value(ctx->symbols, taddr);
                    if (!sym) continue;

                    /* Check if project already has a user annotation for this address */
                    const project_annotation_t *existing =
                        project_get_annotation(ctx->project, NULL, taddr);
                    if (existing && existing->user_name) {
                        /* User already renamed this — update original_name only */
                        if (!existing->original_name ||
                            strcmp(existing->original_name, sym) != 0) {
                            /* Update the original_name to track current auto-label */
                            ((project_annotation_t *)existing)->original_name =
                                disasm_strdup(sym);
                        }
                        continue;
                    }

                    /* Store auto-generated label as annotation (no user_name yet) */
                    project_set_annotation(ctx->project, NULL, taddr, NULL, NULL);
                    /* Find the annotation we just created/updated and set original_name */
                    const project_annotation_t *ann =
                        project_get_annotation(ctx->project, NULL, taddr);
                    if (ann) {
                        free(((project_annotation_t *)ann)->original_name);
                        ((project_annotation_t *)ann)->original_name = disasm_strdup(sym);
                    }
                }
            }

            /* Save function boundaries as annotations with type hints */
            for (size_t i = 0; i < ctx->func_info_count; i++) {
                uint32_t faddr = ctx->func_info[i].entry;
                project_set_type_hint(ctx->project, NULL, faddr, "function");
            }

            /* TUNE-006: expose the call graph as a structured
             * project section so Pass 2 consumers don't have to re-parse
             * the .s output to reconstruct caller→callee edges.
             *
             * Filter: skip edges with caller==0.  Those are synthetic
             * entries (e.g. a JML from outside the binary's address
             * range that the flow tracer recorded with from_addr=0
             * as a sentinel).  They're not meaningful caller→callee
             * data and would mislead downstream tooling. */
            if (ctx->call_edge_count > 0 && ctx->call_edges) {
                project_call_edge_t *pe =
                    malloc(ctx->call_edge_count * sizeof(*pe));
                if (pe) {
                    size_t kept = 0;
                    for (size_t i = 0; i < ctx->call_edge_count; i++) {
                        if (ctx->call_edges[i].caller == 0) continue;
                        pe[kept].from_addr = ctx->call_edges[i].caller;
                        pe[kept].to_addr   = ctx->call_edges[i].callee;
                        pe[kept].is_long_call = ctx->call_edges[i].is_jsl;
                        kept++;
                    }
                    project_set_call_graph(ctx->project, pe, kept);
                    free(pe);
                }
            }

            /* TUNE-006: export data-access edges — filtered to
             * targets that have a symbol (auto-label or user
             * annotation).  Raw unconstrained data xrefs would drown
             * downstream tooling in every LDA/STA; named targets are
             * the "interesting" accesses (tables, buffers, user vars,
             * hardware registers). */
            if (ctx->disasm_xref_ctx && ctx->symbols) {
                size_t nref = ctx->disasm_xref_ctx->ref_count;
                size_t cap = 0;
                project_data_edge_t *de = NULL;
                size_t n = 0;
                for (size_t i = 0; i < nref; i++) {
                    const disasm_xref_entry_t *ref =
                        &ctx->disasm_xref_ctx->refs[i];
                    if (ref->type != DISASM_XREF_DATA_READ &&
                        ref->type != DISASM_XREF_DATA_WRITE) continue;
                    /* Emit only for named targets. */
                    if (!symtab_name_for_value(ctx->symbols, ref->to_addr)) {
                        continue;
                    }
                    if (n >= cap) {
                        cap = cap ? cap * 2 : 128;
                        project_data_edge_t *nde =
                            realloc(de, cap * sizeof(*de));
                        if (!nde) { free(de); de = NULL; break; }
                        de = nde;
                    }
                    de[n].from_addr = ref->from_addr;
                    de[n].to_addr   = ref->to_addr;
                    de[n].is_write  = (ref->type == DISASM_XREF_DATA_WRITE);
                    n++;
                }
                if (de && n > 0) {
                    project_set_data_edges(ctx->project, de, n);
                }
                free(de);
            }

            project_save(ctx->project, proj_path);
            if (ctx->options.verbosity_level >= 1) {
                size_t file_count, annot_count, renamed_count, comment_count;
                project_get_stats(ctx->project, &file_count, &annot_count,
                                  &renamed_count, &comment_count);
                fprintf(stderr,
                        "Saved project: %s (%zu annotations, %zu renames, %zu call edges, %zu data edges)\n",
                        proj_path, annot_count, renamed_count,
                        ctx->project->call_edge_count,
                        ctx->project->data_edge_count);
            }
        }
    }

    return ctx->error_count > 0 ? -1 : 0;
}

/* Function Signature Inference - REMOVED: now in func_signature.c */

/* Jump table resolution moved to jump_tables.c */

int disasm_get_error_count(const disasm_context_t *ctx) {
    return ctx ? ctx->error_count : 0;
}

const char* disasm_get_error(const disasm_context_t *ctx) {
    return ctx ? get_error() : NULL;
}

/* Callback for symtab_iterate to collect symbols into a user_symbol_db */
static bool export_symbol_callback(symbol_t *sym, void *user_data) {
    user_symbol_db_t *db = (user_symbol_db_t *)user_data;
    if (!sym || !sym->name || sym->name[0] == '\0') return true;

    usym_type_t type = USYM_LABEL;
    if (strncmp(sym->name, "sub_", 4) == 0 || strncmp(sym->name, "func_", 5) == 0) {
        type = USYM_FUNCTION;
    }
    user_symbol_t *us = usym_add(db, sym->value, 0, sym->name, type);
    if (us) us->auto_generated = true;
    return true;  /* continue iteration */
}

int disasm_export_symbols_json(const disasm_context_t *ctx, const char *filename) {
    if (!ctx || !filename) return -1;

    /* Build a temporary user_symbol_db from the symbol table */
    user_symbol_db_t export_db;
    usym_db_init(&export_db);

    /* Export auto-generated symbols from the lib65816 symbol table */
    if (ctx->symbols) {
        symtab_iterate(ctx->symbols, export_symbol_callback, &export_db);
    }

    /* Also include user-provided symbols (these take priority) */
    if (ctx->user_symbols) {
        for (size_t i = 0; i < ctx->user_symbols->count; i++) {
            const user_symbol_t *us = &ctx->user_symbols->symbols[i];
            user_symbol_t *sym = usym_add(&export_db, us->address, us->bank,
                                          us->name, us->type);
            if (sym) {
                if (us->comment[0]) usym_set_comment(sym, us->comment);
                sym->size = us->size;
                sym->auto_generated = false;
            }
        }
    }

    bool ok = usym_save_json(&export_db, filename);
    usym_db_free(&export_db);
    return ok ? 0 : -1;
}

/* Stack balance tracking moved to stack_analysis.c */

/* Tail call detection moved to tail_calls.c */

/* Register liveness analysis moved to liveness.c */

/*===========================================================================
 * Sprint 2.5: Instruction Cache Implementation
 *===========================================================================*/

/* Initial capacity for instruction cache */
#define INSTR_CACHE_INITIAL_CAPACITY 4096

bool instr_cache_add(disasm_context_t *ctx, const disasm_instr_t *instr) {
    if (!ctx || !instr) return false;

    /* Initialize cache on first use */
    if (!ctx->instr_cache) {
        ctx->instr_cache_capacity = INSTR_CACHE_INITIAL_CAPACITY;
        ctx->instr_cache = (disasm_instr_t*)alloc_zero(
            ctx->instr_cache_capacity * sizeof(disasm_instr_t));
        if (!ctx->instr_cache) return false;
    }

    /* Grow if needed */
    if (ctx->instr_cache_count >= ctx->instr_cache_capacity) {
        size_t new_cap = ctx->instr_cache_capacity * 2;
        disasm_instr_t *new_cache = (disasm_instr_t*)realloc_safe(
            ctx->instr_cache, new_cap * sizeof(disasm_instr_t));
        if (!new_cache) return false;
        ctx->instr_cache = new_cache;
        ctx->instr_cache_capacity = new_cap;
    }

    /* Copy instruction to cache */
    ctx->instr_cache[ctx->instr_cache_count] = *instr;
    ctx->instr_cache_count++;
    return true;
}

/* Comparison function for qsort/bsearch */
static int instr_addr_compare(const void *a, const void *b) {
    const disasm_instr_t *ia = (const disasm_instr_t*)a;
    const disasm_instr_t *ib = (const disasm_instr_t*)b;
    if (ia->address < ib->address) return -1;
    if (ia->address > ib->address) return 1;
    return 0;
}

void instr_cache_build_map(disasm_context_t *ctx) {
    if (!ctx || !ctx->instr_cache || ctx->instr_cache_count == 0) return;

    /* Sort instructions by address */
    qsort(ctx->instr_cache, ctx->instr_cache_count,
          sizeof(disasm_instr_t), instr_addr_compare);

    /* Build address lookup array */
    if (ctx->instr_addr_map) {
        free(ctx->instr_addr_map);
    }
    ctx->instr_addr_map = (uint32_t*)alloc_zero(
        ctx->instr_cache_count * sizeof(uint32_t));
    if (ctx->instr_addr_map) {
        for (size_t i = 0; i < ctx->instr_cache_count; i++) {
            ctx->instr_addr_map[i] = ctx->instr_cache[i].address;
        }
        ctx->instr_addr_map_size = ctx->instr_cache_count;
    }
}

disasm_instr_t* instr_cache_get(disasm_context_t *ctx, uint32_t addr) {
    if (!ctx || !ctx->instr_cache || ctx->instr_cache_count == 0) return NULL;

    /* Use binary search if map is built */
    if (ctx->instr_addr_map && ctx->instr_addr_map_size > 0) {
        /* Binary search */
        size_t lo = 0, hi = ctx->instr_addr_map_size;
        while (lo < hi) {
            size_t mid = lo + (hi - lo) / 2;
            if (ctx->instr_addr_map[mid] < addr) {
                lo = mid + 1;
            } else {
                hi = mid;
            }
        }
        if (lo < ctx->instr_addr_map_size &&
            ctx->instr_addr_map[lo] == addr) {
            return &ctx->instr_cache[lo];
        }
        return NULL;
    }

    /* Linear search fallback */
    for (size_t i = 0; i < ctx->instr_cache_count; i++) {
        if (ctx->instr_cache[i].address == addr) {
            return &ctx->instr_cache[i];
        }
    }
    return NULL;
}

size_t instr_cache_get_range(disasm_context_t *ctx, uint32_t start, uint32_t end,
                              disasm_instr_t **out, size_t max_out) {
    if (!ctx || !ctx->instr_cache || !out || max_out == 0) return 0;

    size_t count = 0;

    /* Build map if not done */
    if (!ctx->instr_addr_map) {
        instr_cache_build_map(ctx);
    }

    if (ctx->instr_addr_map && ctx->instr_addr_map_size > 0) {
        /* Binary search for start */
        size_t lo = 0, hi = ctx->instr_addr_map_size;
        while (lo < hi) {
            size_t mid = lo + (hi - lo) / 2;
            if (ctx->instr_addr_map[mid] < start) {
                lo = mid + 1;
            } else {
                hi = mid;
            }
        }

        /* Collect matching entries */
        for (size_t i = lo; i < ctx->instr_addr_map_size && count < max_out; i++) {
            if (ctx->instr_addr_map[i] >= end) break;
            out[count++] = &ctx->instr_cache[i];
        }
    } else {
        /* Linear search fallback */
        for (size_t i = 0; i < ctx->instr_cache_count && count < max_out; i++) {
            if (ctx->instr_cache[i].address >= start &&
                ctx->instr_cache[i].address < end) {
                out[count++] = &ctx->instr_cache[i];
            }
        }
    }

    return count;
}

void instr_cache_free(disasm_context_t *ctx) {
    if (!ctx) return;
    if (ctx->instr_cache) {
        free(ctx->instr_cache);
        ctx->instr_cache = NULL;
    }
    if (ctx->instr_addr_map) {
        free(ctx->instr_addr_map);
        ctx->instr_addr_map = NULL;
    }
    ctx->instr_cache_count = 0;
    ctx->instr_cache_capacity = 0;
    ctx->instr_addr_map_size = 0;
}

/* ============================================================================
 * REMOVED DEAD CODE SECTIONS (Sprint 1.2 cleanup):
 *
 * The following sections were removed as they were never called:
 * - REGISTER USAGE TRACKING (~350 lines) - reg_usage_* functions
 * - STACK FRAME ANALYSIS (~310 lines) - stack_frame_* functions
 * - DATA TYPE INFERENCE (~310 lines) - dtype_* functions
 * - CONTROL FLOW GRAPH CONSTRUCTION V2 (~600 lines) - cfg_* functions
 * - LOOP DETECTION (~430 lines) - loop_* functions
 * - VARIABLE LIFETIME ANALYSIS (~350 lines) - var_lifetime_* functions
 * - REGISTER ALLOCATION INFERENCE (~360 lines) - reg_alloc_* functions
 * - LOOP VARIABLE DETECTION V1 (~230 lines) - detect_counter_loop, etc.
 * - STRUCTURE FIELD INFERENCE (~175 lines) - infer_structure_fields, etc.
 * - BASIC BLOCK SPLITTING (~280 lines) - find_split_points, etc.
 * - CODE/DATA SEPARATION REFINEMENT (~310 lines) - refine_code_data_separation
 * - MEMORY BANK TRACKING (~265 lines) - analyze_bank_accesses, etc.
 * - INLINE DATA DETECTION (~265 lines) - second instance
 * - STACK SLOT NAMING (~255 lines) - analyze_stack_slots, etc.
 * - CONSTANT PROPAGATION ANALYSIS (~310 lines) - const_prop_* in disasm.c
 * - LOOP VARIABLE DETECTION ALT (~275 lines) - loop_var2_* functions
 * - COMPUTED BRANCH DETECTION (~290 lines) - computed_* functions
 * - MEMORY ACCESS PATTERN ANALYSIS (~375 lines) - mem_access_* functions
 * - INSTRUCTION TIMING ANALYSIS (~185 lines) - timing_* functions
 * - SELF-MODIFYING CODE DETECTION (~285 lines) - smc_* functions
 * - INSTRUCTION FREQUENCY ANALYSIS (~275 lines) - freq_* functions
 * - CODE COMPLEXITY METRICS (~245 lines) - complexity_* functions
 *
 * These analysis functions are now in separate modules:
 * - expr_simplify.c, stack_depth.c, data_type_infer.c, xref.c
 * - const_prop.c, type_inference.c, switch_case.c
 * - func_signature.c, stack_frame.c, liveness.c, opt_hints.c
 *
 * Total removed: ~7,000 lines of unused code (Sprint 1.2)
 * ============================================================================ */
