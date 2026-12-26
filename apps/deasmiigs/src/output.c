/**
 * @file output.c
 * @brief Output formatting for disassembly
 *
 * Contains all output generation functions for various formats:
 * - Assembly listing (linear disassembly)
 * - JSON structured output
 * - GraphViz DOT format for CFG visualization
 * - Markdown analysis reports
 * - HTML interactive disassembly
 *
 * Part of Sprint 1.2 modularization.
 */

#include "deasm_bytes.h"
#include "disasm_internal.h"
#include "coverage.h"
#include "symbol_lookup.h"
#include "pseudocode.h"
#include "prodos8.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <stdint.h>
#ifdef _MSC_VER
#define strcasecmp _stricmp
#define strncasecmp _strnicmp
#endif

/* Ledger DSM-51 diagnostic, reported under DEASM_RELOC_DBG; see the
 * use site for what each counter means. */
size_t g_dsm51_data_reloc_bytes = 0;
size_t g_dsm51_sites2 = 0, g_dsm51_sites3 = 0, g_dsm51_sites_other = 0;

/*===========================================================================
 * Helper Functions
 *===========================================================================*/

/* Note: safe_strcpy is provided by lib65816_util.h */
/* Note: symtab_find_by_value is provided by lib65816_symbols.h */

static uint32_t add_size_to_addr(uint32_t base, size_t span) {
    if (span > (size_t)(UINT32_MAX - base)) {
        return UINT32_MAX;
    }
    return base + (uint32_t)span;
}

/**
 * Find equate name by address with optional category filter.
 * Returns NULL if not found. Category -1 means any category.
 * Performs linear scan (array is small, typically <100 entries).
 * Could be upgraded to binary search if equate count grows.
 */
/* ---------------------------------------------------------------------------
 * Is this byte emitted as data?  ONE decision, ONE place.
 *
 * Three sites used to carry a hand-copied version of this ladder, and the
 * comment on the third said so outright ("Must replicate main loop's is_data
 * logic").  A fourth divergence was a matter of time, and the copies are how
 * ledger INT-13 survived a fix to disasm.c: the tracer stopped mis-marking the
 * byte, and the emitter went on printing DB anyway.
 *
 * The ladder, in priority order:
 *   1. `cpu_strict` says the opcode is invalid for --cpu  => data …
 *   2. … UNLESS a real CPU was observed executing it.  "Invalid for the
 *      selected CPU" and "is data" are different claims, and they come apart
 *      exactly here.  Observation outranks the CPU model; when they disagree
 *      it is the --cpu target that is wrong, and disasm.c has already said so
 *      on stderr.  Emitting DB would be recording the false claim.
 *   3. Flow-traced code wins over heuristic data detection.
 *   4. Observed-executing wins over heuristic data detection.
 *   5. Otherwise the heuristics decide; and once the flow tracer has run,
 *      "not marked code" means data.
 * ------------------------------------------------------------------------- */
static bool byte_is_data_for_output(disasm_context_t *ctx, size_t off);

/* Ledger DSM-92.  The DSM-70 instruction-start scan in disasm.c claimed to
 * mirror this walk and did not: it treated a byte as data when `is_data` was
 * set OR `is_code` was clear, while this ladder gives `is_code` precedence.
 * Where both bits are set -- a string the tracer walked into -- the scan
 * stepped through as data and recorded no instruction start, while the
 * emitter decoded instructions, so every rule built on that map (DSM-70,
 * DSM-88, DSM-91, the mid-instruction label guard) was silent exactly where
 * the emitter was mis-decoding text.  One predicate, exported, so the two
 * walks cannot disagree. */
bool disasm_byte_is_data_for_output(disasm_context_t *ctx, size_t off)
{
    return byte_is_data_for_output(ctx, off);
}

static bool byte_is_data_for_output(disasm_context_t *ctx, size_t off)
{
    if (off >= ctx->data_size) return true;
    bool proven = ctx->is_proven &&
                  (ctx->is_proven[off / 8] & (1u << (off % 8)));
    if (!proven && ctx->options.cpu_strict &&
        !lib65816_validate_opcode_for_cpu(ctx->data[off],
                                          ctx->options.cpu_target)) {
        return true;
    }
    if (ctx->is_code && (ctx->is_code[off / 8] & (1u << (off % 8)))) {
        return false;
    }
    if (proven) {
        return false;
    }
    bool d = is_data_at(ctx, ctx->base_address + (uint32_t)off);
    if (!d && ctx->is_code) d = true;
    return d;
}

static const char *equate_find_name(disasm_context_t *ctx, uint32_t addr, int category) {
    if (!ctx->used_equates) return NULL;
    for (size_t i = 0; i < ctx->used_equate_count; i++) {
        if (ctx->used_equates[i].addr == addr) {
            if (category < 0 || ctx->used_equates[i].category == (uint8_t)category) {
                return ctx->used_equates[i].name;
            }
        }
    }
    return NULL;
}

/*===========================================================================
 * Inline Call Data Helper
 *===========================================================================*/

/**
 * Find a call site whose inline data starts at the given address.
 * Returns NULL if no matching call site found.
 */
static call_site_t* find_inline_call_at(disasm_context_t *ctx, uint32_t addr) {
    if (!ctx->call_sites) return NULL;
    for (size_t i = 0; i < ctx->call_site_count; i++) {
        call_site_t *site = &ctx->call_sites[i];
        if (!site->uses_inline_params || site->inline_param_size == 0) continue;

        int call_instr_size = site->is_jsl ? 4 : 3;
        uint32_t inline_start = site->call_addr + (uint32_t)call_instr_size;
        if (addr == inline_start) {
            return site;
        }
    }
    return NULL;
}

/**
 * Find an I/O pattern annotation at the given address with a specific kind.
 */
static const io_pattern_annotation_t* find_io_pattern_at_kind(disasm_context_t *ctx,
                                                              uint32_t addr,
                                                              io_pattern_kind_t kind) {
    if (!ctx->io_pattern_annots) return NULL;
    for (size_t i = 0; i < ctx->io_pattern_annot_count; i++) {
        if (ctx->io_pattern_annots[i].start_addr == addr &&
            ctx->io_pattern_annots[i].kind == (uint8_t)kind) {
            return &ctx->io_pattern_annots[i];
        }
    }
    return NULL;
}

/**
 * Find a jump table whose dispatch instruction is at the given address.
 */
static const jump_table_t* find_jump_table_at(disasm_context_t *ctx, uint32_t addr) {
    if (!ctx->jump_tables) return NULL;
    for (int i = 0; i < ctx->jump_table_count; i++) {
        if (ctx->jump_tables[i].dispatch_addr == addr) {
            return &ctx->jump_tables[i];
        }
    }
    return NULL;
}

/**
 * Find a tail call at the given address.
 */
static const tail_call_t* find_tail_call_at(disasm_context_t *ctx, uint32_t addr) {
    if (!ctx->tail_calls) return NULL;
    for (int i = 0; i < ctx->tail_call_count; i++) {
        if (ctx->tail_calls[i].call_addr == addr) {
            return &ctx->tail_calls[i];
        }
    }
    return NULL;
}

/**
 * Find which jump table case index targets the given address.
 * Returns the case index (0-based) or -1 if not a jump table target.
 */
static int find_jump_table_case(disasm_context_t *ctx, uint32_t addr, const jump_table_t **out_table) {
    if (!ctx->jump_tables) return -1;
    for (int i = 0; i < ctx->jump_table_count; i++) {
        for (int j = 0; j < ctx->jump_tables[i].target_count; j++) {
            if (ctx->jump_tables[i].targets[j] == addr) {
                if (out_table) *out_table = &ctx->jump_tables[i];
                return j;
            }
        }
    }
    return -1;
}

/**
 * Find the func_info entry containing the given address.
 */
static const func_info_t* find_containing_func(disasm_context_t *ctx, uint32_t addr) {
    if (!ctx->func_info) return NULL;
    for (size_t i = 0; i < ctx->func_info_count; i++) {
        /* Ledger DSM-21.  `func_info.end` is EXCLUSIVE -- one past the last byte.
         * `detect_function_boundaries` sets `func_end = addr + 1` at the RTS/RTL/RTI,
         * and every other consumer treats it that way: disasm.c:1226 and
         * func_analysis.c:132 use it as a half-open range limit, output.c:417 as a
         * scan ceiling.  This was the one reader testing `addr <= end`, so each
         * function's range claimed the FIRST BYTE of the function after it.
         *
         * Because the loop returns the first match, that meant a query for the entry
         * of any function immediately following another returned the PREVIOUS
         * function.  Every annotation gated on `fi->entry == addr` was therefore
         * silently dropped for it -- measured: `PHA PHA RTS` at $080B, directly after
         * a function ending at $080B, got no `; Stack: ... [IMBALANCED]` line, while
         * the identical function at $0808 got one.  `find_frame_local_name` resolved
         * stack locals against the wrong frame for the same addresses. */
        if (addr >= ctx->func_info[i].entry && addr < ctx->func_info[i].end) {
            return &ctx->func_info[i];
        }
    }
    return NULL;
}

/**
 * Look up a stack frame local variable by stack-relative offset.
 * Returns the local's name or NULL if not found.
 */
static const char* find_frame_local_name(disasm_context_t *ctx, uint32_t addr, uint8_t stack_offset) {
    const func_info_t *func = find_containing_func(ctx, addr);
    if (!func) return NULL;
    frame_info_t *frame = get_stack_frame(ctx, func->entry);
    if (!frame || frame->local_count == 0) return NULL;
    for (size_t i = 0; i < frame->local_count; i++) {
        if (frame->locals[i].offset == (int16_t)stack_offset && frame->locals[i].name[0]) {
            return frame->locals[i].name;
        }
    }
    return NULL;
}

/**
 * Find cached stack analysis result for a function entry address.
 */
static const stack_analysis_t* find_stack_analysis_for_func(disasm_context_t *ctx, uint32_t func_addr) {
    if (!ctx->stack_analyses) return NULL;
    for (size_t i = 0; i < ctx->stack_analysis_count; i++) {
        if (ctx->stack_analyses[i].func_addr == func_addr) return &ctx->stack_analyses[i];
    }
    return NULL;
}

/*===========================================================================
 * Task #116: Self-Modifying Code (SMC) Detection
 *
 * Detect store instructions (STA/STX/STY/STZ) whose target addresses fall
 * within code regions. Flag as self-modifying code with warning comments.
 *===========================================================================*/

typedef struct {
    uint32_t store_addr;     /* Address of the STA/STX/STY/STZ instruction */
    uint32_t target_addr;    /* Code address being written to */
    uint8_t  store_opcode;   /* Opcode of the store instruction */
} smc_warning_t;

#define MAX_SMC_WARNINGS 64
static smc_warning_t s_smc_warnings[MAX_SMC_WARNINGS];
static size_t s_smc_warning_count = 0;

/**
 * Scan the instruction cache for store instructions targeting code regions.
 * Populates s_smc_warnings for output annotation.
 */
static void detect_smc_warnings(disasm_context_t *ctx) {
    s_smc_warning_count = 0;
    if (!ctx->instr_cache || !ctx->is_code) return;

    for (size_t i = 0; i < ctx->instr_cache_count; i++) {
        disasm_instr_t *instr = &ctx->instr_cache[i];
        /* Check for store instructions */
        mnemonic_t mn = instr->mnemonic;
        if (mn != I_STA && mn != I_STX && mn != I_STY && mn != I_STZ) continue;

        /* Get target address for absolute addressing modes */
        uint32_t target = 0;
        addr_mode_t mode = instr->addr_mode;
        if (mode == AM_ABSOLUTE || mode == AM_ABSOLUTE_X || mode == AM_ABSOLUTE_Y) {
            target = instr->operand & 0xFFFF;
        } else if (mode == AM_ABSOLUTE_LONG || mode == AM_ABSOLUTE_X_LONG) {
            target = instr->operand;
        } else {
            continue;  /* Skip DP, indirect, etc. -- can't determine target statically */
        }

        /* Check if target falls within a code region */
        if (target >= ctx->base_address && target < ctx->base_address + ctx->data_size) {
            uint32_t off = target - ctx->base_address;
            if (ctx->is_code[off / 8] & (1 << (off % 8))) {
                /* This is a store to a code address -- potential SMC */
                if (s_smc_warning_count < MAX_SMC_WARNINGS) {
                    s_smc_warnings[s_smc_warning_count].store_addr = instr->address;
                    s_smc_warnings[s_smc_warning_count].target_addr = target;
                    s_smc_warnings[s_smc_warning_count].store_opcode = instr->bytes[0];
                    s_smc_warning_count++;
                }
            }
        }
    }
}

/* Check if address has an SMC warning (instruction that writes to code) */
static const smc_warning_t *find_smc_at(uint32_t addr) {
    for (size_t i = 0; i < s_smc_warning_count; i++) {
        if (s_smc_warnings[i].store_addr == addr) return &s_smc_warnings[i];
    }
    return NULL;
}

/* Check if address is an SMC target (code that gets modified at runtime) */
static const smc_warning_t *find_smc_target_at(uint32_t addr) {
    for (size_t i = 0; i < s_smc_warning_count; i++) {
        if (s_smc_warnings[i].target_addr == addr) return &s_smc_warnings[i];
    }
    return NULL;
}

/*===========================================================================
 * Sprint 6.1: Verbosity Level Helpers
 *===========================================================================*/

/* Check if verbosity level allows a specific annotation type */
static inline bool verbosity_allows_loops(const disasm_context_t *ctx) {
    return ctx->options.verbosity_level >= 2;  /* NORMAL+ */
}

static inline bool verbosity_allows_func_sig(const disasm_context_t *ctx) {
    return ctx->options.verbosity_level >= 1;  /* BASIC+ */
}

static inline bool verbosity_allows_frame_info(const disasm_context_t *ctx) {
    return ctx->options.verbosity_level >= 2;  /* NORMAL+ */
}

static inline bool verbosity_allows_liveness(const disasm_context_t *ctx) {
    return ctx->options.verbosity_level >= 2;  /* NORMAL+ (P1: lowered from ANNOTATED) */
}

static inline bool verbosity_allows_patterns(const disasm_context_t *ctx) {
    return ctx->options.verbosity_level >= 2;  /* NORMAL+ */
}

static inline bool verbosity_allows_data_markers(const disasm_context_t *ctx) {
    return ctx->options.verbosity_level >= 1;  /* BASIC+ */
}

static inline bool verbosity_allows_io_comments(const disasm_context_t *ctx) {
    return ctx->options.verbosity_level >= 2;  /* NORMAL+ */
}

static inline bool verbosity_allows_call_comments(const disasm_context_t *ctx) {
    return ctx->options.verbosity_level >= 2;  /* NORMAL+ */
}

static inline bool verbosity_allows_dataflow(const disasm_context_t *ctx) {
    return ctx->options.verbosity_level >= 3;  /* ANNOTATED only */
}

static inline bool should_show_pseudocode(const disasm_context_t *ctx) {
    return ctx->options.show_pseudocode;
}

/* Clean mode: suppress machine-analysis noise, keep useful comments */
static inline bool clean_mode(const disasm_context_t *ctx) {
    return ctx->options.clean_output;
}

/* Find the nearest labeled address at or before the given address.
 * Returns the label name, or NULL if nothing close is found. */
static const char* nearest_label_for(const disasm_context_t *ctx, uint32_t addr) {
    /* First try exact match */
    const char *exact = symtab_name_for_value(ctx->symbols, addr);
    if (exact) return exact;
    /* Scan backward up to 128 bytes looking for a labeled address */
    for (uint32_t delta = 1; delta <= 128 && delta <= addr; delta++) {
        const char *name = symtab_name_for_value(ctx->symbols, addr - delta);
        if (name) return name;
    }
    return NULL;
}

/*===========================================================================
 * Function Summary — scan function body for comment generation
 *===========================================================================*/

/** Maximum items in function summary lists */
#define FUNC_SUMMARY_MAX 8

typedef struct {
    /* Callers (resolved to labels) */
    const char *callers[FUNC_SUMMARY_MAX];
    size_t caller_count;

    /* Callees — JSR/JMP targets resolved to labels */
    const char *callees[FUNC_SUMMARY_MAX];
    size_t callee_count;

    /* Hardware I/O — soft switch names */
    const char *hw_accesses[FUNC_SUMMARY_MAX];
    size_t hw_count;

    /* Key codes compared against */
    const char *key_checks[FUNC_SUMMARY_MAX];
    size_t key_count;

    /* ROM routine calls */
    const char *rom_calls[FUNC_SUMMARY_MAX];
    size_t rom_count;

    /* Function body size in instructions */
    size_t instr_count;
    bool is_leaf;   /* No JSR/JSL calls */
} func_summary_t;

/** Check if a string is already in a list (dedup). */
static bool summary_list_has(const char **list, size_t count, const char *name) {
    for (size_t i = 0; i < count; i++) {
        if (strcmp(list[i], name) == 0) return true;
    }
    return false;
}

/**
 * Scan a function's body starting at func_addr to collect summary info.
 * Scans instructions until RTS/RTL/RTI, next function entry, or max range.
 */
static void collect_func_summary(disasm_context_t *ctx, uint32_t func_addr,
                                  func_summary_t *summary) {
    memset(summary, 0, sizeof(*summary));
    summary->is_leaf = true;

    if (!ctx->data || !ctx->symbols) return;

    uint32_t off = func_addr - ctx->base_address;
    if (off >= ctx->data_size) return;

    /* Determine function end: use func_info if available, else scan max 512 bytes */
    uint32_t max_off = off + 512;
    const func_info_t *fi = find_containing_func(ctx, func_addr);
    if (fi && fi->end > fi->entry) {
        uint32_t fi_end_off = fi->end - ctx->base_address;
        if (fi_end_off < max_off) max_off = fi_end_off;
    }
    if (max_off > ctx->data_size) max_off = (uint32_t)ctx->data_size;

    cpu_state_t scan_state = ctx->cpu_state;
    bool found_rts = false;

    while (off < max_off && !found_rts) {
        /* Skip data regions */
        if (ctx->is_code && !(ctx->is_code[off / 8] & (1 << (off % 8)))) {
            off++;
            continue;
        }
        if (ctx->options.cpu_strict &&
            !lib65816_validate_opcode_for_cpu(ctx->data[off], ctx->options.cpu_target)) {
            off++;
            continue;
        }

        /* Decode instruction */
        mnemonic_t mnemonic;
        addr_mode_t mode;
        uint32_t operand;
        int len = lib65816_decode(ctx->data + off, ctx->data_size - off,
                                   scan_state.m_flag, scan_state.x_flag,
                                   scan_state.e32_flag,
                                   ctx->options.cpu_target,
                                   &mnemonic, &mode, &operand);
        if (len <= 0) { off++; continue; }

        summary->instr_count++;

        /* Track M/X flag changes */
        if (mnemonic == I_SEP) {
            if (operand & 0x20) scan_state.m_flag = true;
            if (operand & 0x10) scan_state.x_flag = true;
        } else if (mnemonic == I_REP) {
            if (operand & 0x20) scan_state.m_flag = false;
            if (operand & 0x10) scan_state.x_flag = false;
        }

        /* JSR/JSL = call (not leaf) */
        if (mnemonic == I_JSR || mnemonic == I_JSL) {
            summary->is_leaf = false;
            uint32_t target = operand & 0xFFFF;

            /* Check if target is a ROM routine */
            if (target >= 0xC100) {
                const char *rom = prodos8_rom_name((uint16_t)target);
                if (rom && summary->rom_count < FUNC_SUMMARY_MAX &&
                    !summary_list_has(summary->rom_calls, summary->rom_count, rom)) {
                    summary->rom_calls[summary->rom_count++] = rom;
                }
            }

            /* Resolve to label name for callee list */
            const char *callee = symtab_name_for_value(ctx->symbols, target);
            if (callee && summary->callee_count < FUNC_SUMMARY_MAX &&
                !summary_list_has(summary->callees, summary->callee_count, callee)) {
                summary->callees[summary->callee_count++] = callee;
            }
        }

        /* Hardware I/O accesses ($C000-$C0FF) */
        if (mode == AM_ABSOLUTE || mode == AM_ABSOLUTE_X || mode == AM_ABSOLUTE_Y) {
            uint16_t target = (uint16_t)(operand & 0xFFFF);
            if ((target & 0xFF00) == 0xC000) {
                bool is_write = (mnemonic == I_STA || mnemonic == I_STX ||
                                 mnemonic == I_STY || mnemonic == I_STZ);
                char hw_buf[32];
                const char *hw = symbol_hardware_name_ex(target, is_write,
                                                          hw_buf, sizeof(hw_buf));
                if (hw && summary->hw_count < FUNC_SUMMARY_MAX &&
                    !summary_list_has(summary->hw_accesses, summary->hw_count, hw)) {
                    /* Need a persistent copy — equate names are strdup'd */
                    const char *eq_name = equate_find_name(ctx, target, -1);
                    if (eq_name) {
                        summary->hw_accesses[summary->hw_count++] = eq_name;
                    }
                }
            }
        }

        /* Key code comparisons (CMP/CPX/CPY with immediate).
         * Use reads_kbd=true here since we're collecting for the function
         * summary header, which is informational only. */
        if ((mnemonic == I_CMP || mnemonic == I_CPX || mnemonic == I_CPY) &&
            (mode == AM_IMMEDIATE || mode == AM_IMMEDIATE_M || mode == AM_IMMEDIATE_X)) {
            uint8_t val = (uint8_t)(operand & 0xFF);
            char key_buf[32];
            const char *key = lookup_immediate_constant(val, mnemonic,
                                                         key_buf, sizeof(key_buf),
                                                         true);
            if (key && summary->key_count < FUNC_SUMMARY_MAX) {
                /* Check if already in list by value, not pointer */
                bool found = false;
                for (size_t i = 0; i < summary->key_count; i++) {
                    if (strcmp(summary->key_checks[i], key) == 0) {
                        found = true;
                        break;
                    }
                }
                if (!found) {
                    const char *eq_name = equate_find_name(ctx, val, 5);
                    if (eq_name) {
                        summary->key_checks[summary->key_count++] = eq_name;
                        found = true;
                    }
                }
            }
        }

        /* Stop at RTS/RTL/RTI (function end) */
        if (mnemonic == I_RTS || mnemonic == I_RTL || mnemonic == I_RTI) {
            found_rts = true;
        }

        /* Stop at unconditional JMP/BRA/BRL that exits the function scope.
         * JMP within the function (e.g., to a loop header) is OK; JMP outside
         * means the function body is done (tail call or end of flow). */
        if (mnemonic == I_JMP || mnemonic == I_BRA || mnemonic == I_BRL) {
            uint32_t jmp_target = operand & 0xFFFF;
            if (mnemonic == I_BRA || mnemonic == I_BRL) {
                /* Branch target is PC-relative: target = next_pc + signed_offset */
                uint32_t next_addr = ctx->base_address + off + (uint32_t)len;
                if (mnemonic == I_BRA) {
                    int8_t rel = (int8_t)(operand & 0xFF);
                    jmp_target = next_addr + rel;
                } else {
                    int16_t rel = (int16_t)(operand & 0xFFFF);
                    jmp_target = next_addr + rel;
                }
            }
            /* If target is before function start or after function + max range,
             * treat as function exit */
            if (jmp_target < func_addr || jmp_target >= ctx->base_address + max_off) {
                found_rts = true;
            }
        }

        off += (uint32_t)len;

        /* Stop at next function entry (check for sub_ label at this address).
         * Also check for name-inference renamed functions (call xref targets). */
        if (off < max_off && off + ctx->base_address != func_addr) {
            const char *next_label = symtab_name_for_value(ctx->symbols,
                                                            ctx->base_address + off);
            if (next_label) {
                if (strncmp(next_label, "sub_", 4) == 0 ||
                    strncmp(next_label, "irq_", 4) == 0) {
                    break;
                }
                /* Also stop if the next label has CALL xrefs — it's a function */
                if (ctx->disasm_xref_ctx) {
                    disasm_xref_entry_t tmp[4];
                    size_t got = disasm_xref_get_refs_to(ctx->disasm_xref_ctx,
                                                          ctx->base_address + off, tmp, 4);
                    for (size_t r = 0; r < got; r++) {
                        if (tmp[r].type == DISASM_XREF_CALL) {
                            goto scan_done;
                        }
                    }
                }
            }
        }
    }
scan_done:

    /* Collect caller names from xref */
    if (ctx->disasm_xref_ctx) {
        disasm_xref_entry_t refs[64];
        size_t got = disasm_xref_get_refs_to(ctx->disasm_xref_ctx, func_addr,
                                              refs, 64);
        for (size_t r = 0; r < got && summary->caller_count < FUNC_SUMMARY_MAX; r++) {
            if (refs[r].type != DISASM_XREF_CALL) continue;
            const char *caller = nearest_label_for(ctx, refs[r].from_addr);
            if (caller && !summary_list_has(summary->callers, summary->caller_count,
                                             caller)) {
                summary->callers[summary->caller_count++] = caller;
            }
        }
    }
}

/*===========================================================================
 * Section Header Pre-computation
 *
 * Groups related functions into named sections based on data region gaps
 * (natural module boundaries in the binary) and function characteristics
 * (hardware access, ROM calls). Emitted as large banner comments.
 *===========================================================================*/

#define MAX_SECTION_HDRS 64
#define MAX_SECTION_FUNCS 256

typedef struct {
    uint32_t start_addr;    /* Address of first function in section */
    char     name[80];      /* Section display name */
    size_t   func_count;    /* Number of functions in this section */
} section_hdr_t;

/* Compare uint32_t for qsort */
static int cmp_u32_section(const void *a, const void *b) {
    uint32_t va = *(const uint32_t *)a, vb = *(const uint32_t *)b;
    return (va > vb) - (va < vb);
}

/**
 * Find the longest contiguous run of non-code bytes between two addresses.
 * Used to detect data region gaps that indicate module boundaries.
 */
static size_t longest_data_run(disasm_context_t *ctx, uint32_t from, uint32_t to) {
    if (!ctx->is_code || from >= to) return 0;
    size_t best = 0, run = 0;
    for (uint32_t a = from; a < to; a++) {
        uint32_t off = a - ctx->base_address;
        if (off >= ctx->data_size) break;
        if (!(ctx->is_code[off / 8] & (1 << (off % 8)))) {
            run++;
            if (run > best) best = run;
        } else {
            run = 0;
        }
    }
    return best;
}

/**
 * Classify a section by scanning member functions' hardware/ROM access
 * and function names (from name inference). Produces a human-readable
 * section name like "DISPLAY" or "INPUT HANDLING".
 */
static void classify_section(disasm_context_t *ctx, const uint32_t *func_addrs,
                              size_t start, size_t count,
                              char *name, size_t name_size) {
    int vid = 0, kbd = 0, spk = 0, txt = 0;
    int name_display = 0, name_input = 0, name_sound = 0, name_init = 0;
    int name_text = 0, name_game = 0, name_math = 0;
    bool has_entry = false;

    for (size_t i = start; i < start + count; i++) {
        if (func_addrs[i] == ctx->options.entry_point ||
            func_addrs[i] == ctx->base_address) has_entry = true;

        /* Check function name for semantic hints */
        const char *fn = symtab_name_for_value(ctx->symbols, func_addrs[i]);
        if (fn) {
            if (strstr(fn, "draw") || strstr(fn, "display") || strstr(fn, "screen") ||
                strstr(fn, "plot") || strstr(fn, "sprite") || strstr(fn, "hgr") ||
                strstr(fn, "color") || strstr(fn, "clear_screen") ||
                strstr(fn, "cursor")) name_display++;
            if (strstr(fn, "read_key") || strstr(fn, "wait_key") ||
                strstr(fn, "input") || strstr(fn, "keyboard") ||
                strstr(fn, "paddle")) name_input++;
            if (strstr(fn, "click") || strstr(fn, "beep") || strstr(fn, "tone") ||
                strstr(fn, "sound") || strstr(fn, "speaker")) name_sound++;
            if (strstr(fn, "write_text") || strstr(fn, "print") ||
                strstr(fn, "text") || strstr(fn, "cout")) name_text++;
            if (strstr(fn, "init") || strstr(fn, "setup") ||
                strstr(fn, "main_loop") || strstr(fn, "entry")) name_init++;
            if (strstr(fn, "score") || strstr(fn, "missile") || strstr(fn, "target") ||
                strstr(fn, "collision") || strstr(fn, "game") ||
                strstr(fn, "level")) name_game++;
            if (strstr(fn, "multiply") || strstr(fn, "divide") || strstr(fn, "shift") ||
                strstr(fn, "compute") || strstr(fn, "arithmetic") ||
                strstr(fn, "random")) name_math++;
        }

        /* Hardware/ROM scan */
        func_summary_t summary;
        collect_func_summary(ctx, func_addrs[i], &summary);

        for (size_t h = 0; h < summary.hw_count; h++) {
            const char *hw = summary.hw_accesses[h];
            if (!hw) continue;
            if (strstr(hw, "SPKR")) spk++;
            if (strstr(hw, "KBD")) kbd++;
            if (strstr(hw, "TXTSET") || strstr(hw, "TXTCLR") ||
                strstr(hw, "HIRES") || strstr(hw, "LOWSCR") ||
                strstr(hw, "HISCR") || strstr(hw, "PAGE2") ||
                strstr(hw, "MIXSET") || strstr(hw, "MIXCLR")) vid++;
        }
        for (size_t r = 0; r < summary.rom_count; r++) {
            const char *rom = summary.rom_calls[r];
            if (!rom) continue;
            if (strstr(rom, "COUT") || strstr(rom, "VTAB") ||
                strstr(rom, "HOME") || strstr(rom, "HTAB")) txt++;
        }
    }

    /* Combine hardware + name signals */
    int score_display = vid + name_display * 2;
    int score_input   = kbd + name_input * 2;
    int score_sound   = spk + name_sound * 2;
    int score_text    = txt + name_text * 2;
    int score_init    = name_init * 2;
    int score_game    = name_game * 2;
    int score_math    = name_math * 2;

    /* Priority: entry > sound > input > display > text > game > math > generic */
    if (has_entry || score_init > 0) {
        snprintf(name, name_size, "INITIALIZATION AND MAIN LOOP");
    } else if (score_sound > 0 && score_sound >= score_display && score_sound >= score_input) {
        snprintf(name, name_size, "SOUND");
    } else if (score_input > 0 && score_input >= score_display) {
        snprintf(name, name_size, "INPUT HANDLING");
    } else if (score_display > 0) {
        snprintf(name, name_size, "DISPLAY");
    } else if (score_text > 0) {
        snprintf(name, name_size, "TEXT OUTPUT");
    } else if (score_game > 0) {
        snprintf(name, name_size, "GAME LOGIC");
    } else if (score_math > 0) {
        snprintf(name, name_size, "COMPUTATION");
    } else {
        snprintf(name, name_size, "SUBROUTINES");
    }
}

/**
 * Pre-compute section headers by finding natural breaks in the function layout.
 * Returns number of sections found (0 means don't emit any section headers).
 */
static size_t compute_section_headers(disasm_context_t *ctx,
                                       section_hdr_t *out, size_t max_out) {
    if (!ctx->symbols || !ctx->is_code) return 0;

    uint32_t addrs[MAX_SECTION_FUNCS];
    size_t n = 0;

    for (size_t i = 0; i < ctx->symbols->bucket_count; i++) {
        for (symbol_t *sym = ctx->symbols->buckets[i]; sym; sym = sym->next) {
            if (sym->type != SYM_LABEL) continue;
            if (sym->value < ctx->base_address ||
                sym->value >= ctx->base_address + ctx->data_size) continue;
            if (n >= MAX_SECTION_FUNCS) break;

            bool is_func = false;
            if (ctx->disasm_xref_ctx) {
                disasm_xref_entry_t refs[4];
                size_t got = disasm_xref_get_refs_to(ctx->disasm_xref_ctx,
                                                      sym->value, refs, 4);
                for (size_t r = 0; r < got; r++) {
                    if (refs[r].type == DISASM_XREF_CALL) {
                        is_func = true;
                        break;
                    }
                }
            }
            if (sym->value == ctx->options.entry_point) is_func = true;
            if (!is_func) continue;

            bool dup = false;
            for (size_t j = 0; j < n; j++) {
                if (addrs[j] == sym->value) { dup = true; break; }
            }
            if (!dup) addrs[n++] = sym->value;
        }
    }

    if (n < 4) return 0;

    qsort(addrs, n, sizeof(uint32_t), cmp_u32_section);

    size_t nsec = 0;
    size_t sec_start = 0;
    out[0].start_addr = addrs[0];
    out[0].func_count = 1;
    nsec = 1;

    for (size_t i = 1; i < n && nsec < max_out; i++) {
        size_t gap = longest_data_run(ctx, addrs[i - 1], addrs[i]);
        if (gap >= 48) {
            classify_section(ctx, addrs, sec_start, i - sec_start,
                           out[nsec - 1].name, sizeof(out[nsec - 1].name));
            out[nsec - 1].func_count = i - sec_start;
            sec_start = i;
            out[nsec].start_addr = addrs[i];
            out[nsec].func_count = 1;
            nsec++;
        } else {
            out[nsec - 1].func_count++;
        }
    }

    classify_section(ctx, addrs, sec_start, n - sec_start,
                    out[nsec - 1].name, sizeof(out[nsec - 1].name));
    out[nsec - 1].func_count = n - sec_start;

    if (nsec < 2) return 0;

    /* Merge small sections (<3 functions) into their neighbor */
    for (size_t s = 0; s < nsec; s++) {
        if (out[s].func_count < 3 && nsec > 2) {
            if (s + 1 < nsec) {
                out[s + 1].start_addr = out[s].start_addr;
                out[s + 1].func_count += out[s].func_count;
                /* Re-classify the merged section */
                /* (leave name from larger section) */
                for (size_t j = s; j + 1 < nsec; j++) out[j] = out[j + 1];
                nsec--;
                s--;
            } else if (s > 0) {
                out[s - 1].func_count += out[s].func_count;
                nsec--;
            }
        }
    }

    /* Merge adjacent sections with the same name */
    for (size_t s = 0; s + 1 < nsec; s++) {
        if (strcmp(out[s].name, out[s + 1].name) == 0) {
            out[s].func_count += out[s + 1].func_count;
            for (size_t j = s + 1; j + 1 < nsec; j++) out[j] = out[j + 1];
            nsec--;
            s--;  /* Re-check in case triple merge needed */
        }
    }

    if (nsec < 2) return 0;
    return nsec;
}

/* Pattern type to display name */
static const char* pattern_type_name(pattern_type_t type) {
    switch (type) {
        case PATTERN_TOOLBOX_CALL: return "Toolbox Call";
        case PATTERN_GSOS_CALL: return "GS/OS Call";
        case PATTERN_PRODOS_MLI: return "ProDOS MLI";
        case PATTERN_PROLOGUE: return "Function Prologue";
        case PATTERN_EPILOGUE: return "Function Epilogue";
        case PATTERN_STACK_FRAME: return "Stack Frame";
        case PATTERN_SWITCH_TABLE: return "Switch Table";
        case PATTERN_STRING_PRINT: return "String Print";
        case PATTERN_MEMORY_MOVE: return "Memory Move";
        case PATTERN_LOOP_COUNTER: return "Loop Counter";
        case PATTERN_NULL_CHECK: return "Null Check";
        case PATTERN_PARAM_PUSH: return "Parameter Push";
        case PATTERN_INTERRUPT: return "Interrupt";
        case PATTERN_ZERO_PAGE_PTR: return "ZP Pointer";
        case PATTERN_VIDEO_MODE: return "Video Mode";
        case PATTERN_SOUND_DOC: return "Sound (DOC)";
        case PATTERN_ADB_ACCESS: return "ADB Access";
        case PATTERN_BANK_SWITCH: return "Bank Switch";
        case PATTERN_SOFTSWITCH: return "Soft Switch";
        case PATTERN_DISPATCH_TABLE: return "Dispatch Table";
        case PATTERN_ROM_VECTOR: return "ROM Vector";
        case PATTERN_SELF_MODIFY: return "Self-Modifying Code";
        default: return "Unknown";
    }
}

/* Format register value for display */
static const char* format_reg_value(reg_value_t *reg, char *buf, size_t buflen) {
    switch (reg->source) {
        case VAL_CONSTANT:
            snprintf(buf, buflen, "$%04X", reg->value & 0xFFFF);
            return buf;
        case VAL_MEMORY:
            snprintf(buf, buflen, "[$%04X]", reg->mem_addr & 0xFFFF);
            return buf;
        case VAL_STACK:
            snprintf(buf, buflen, "[stk]");
            return buf;
        case VAL_COMPUTED:
            /* Show partial value if known, otherwise indicate computed */
            if (reg->value != 0) {
                snprintf(buf, buflen, "~$%04X", reg->value & 0xFFFF);
            } else if (reg->def_addr != 0) {
                snprintf(buf, buflen, "comp@$%04X", reg->def_addr & 0xFFFF);
            } else {
                return NULL;  /* Skip unknown computed values */
            }
            return buf;
        default:
            return NULL;
    }
}

/**
 * Build and format a simplified expression for a computed register value.
 * Uses the instruction cache to look up the defining instruction and build
 * a one-level expression showing the operation that produced the value.
 *
 * Returns the formatted expression length, or 0 if no expression could be built.
 */
static int format_computed_expr(disasm_context_t *ctx, reg_value_t *reg,
                                char *buf, size_t buflen) {
    if (!ctx || !reg || reg->source != VAL_COMPUTED || reg->def_addr == 0) return 0;
    if (!ctx->expr_simplify_ctx) return 0;

    /* Look up the instruction that defined this value */
    disasm_instr_t *def_instr = instr_cache_get(ctx, reg->def_addr);
    if (!def_instr) return 0;

    /* Build expression from the defining instruction's operation */
    expr_simplify_ctx_t *ectx = ctx->expr_simplify_ctx;
    expr_node_t *expr = NULL;

    /* Determine the register being operated on (A for most ALU ops) */
    expr_node_t *reg_node = NULL;

    switch (def_instr->mnemonic) {
        case I_ADC: /* A = A + operand */
            reg_node = expr_reg(ectx, 0);  /* A */
            expr = expr_binary(ectx, EXPR_ADD, reg_node,
                               expr_const(ectx, def_instr->operand));
            break;
        case I_SBC: /* A = A - operand */
            reg_node = expr_reg(ectx, 0);
            expr = expr_binary(ectx, EXPR_SUB, reg_node,
                               expr_const(ectx, def_instr->operand));
            break;
        case I_AND: /* A = A & operand */
            reg_node = expr_reg(ectx, 0);
            expr = expr_binary(ectx, EXPR_AND, reg_node,
                               expr_const(ectx, def_instr->operand));
            break;
        case I_ORA: /* A = A | operand */
            reg_node = expr_reg(ectx, 0);
            expr = expr_binary(ectx, EXPR_OR, reg_node,
                               expr_const(ectx, def_instr->operand));
            break;
        case I_EOR: /* A = A ^ operand */
            reg_node = expr_reg(ectx, 0);
            expr = expr_binary(ectx, EXPR_XOR, reg_node,
                               expr_const(ectx, def_instr->operand));
            break;
        case I_ASL: /* A = A << 1 */
            if (def_instr->addr_mode == AM_ACCUMULATOR) {
                reg_node = expr_reg(ectx, 0);
                expr = expr_binary(ectx, EXPR_SHL, reg_node,
                                   expr_const(ectx, 1));
            }
            break;
        case I_LSR: /* A = A >> 1 */
            if (def_instr->addr_mode == AM_ACCUMULATOR) {
                reg_node = expr_reg(ectx, 0);
                expr = expr_binary(ectx, EXPR_SHR, reg_node,
                                   expr_const(ectx, 1));
            }
            break;
        case I_INX: /* X = X + 1 */
            reg_node = expr_reg(ectx, 1);
            expr = expr_binary(ectx, EXPR_ADD, reg_node,
                               expr_const(ectx, 1));
            break;
        case I_DEX: /* X = X - 1 */
            reg_node = expr_reg(ectx, 1);
            expr = expr_binary(ectx, EXPR_SUB, reg_node,
                               expr_const(ectx, 1));
            break;
        case I_INY: /* Y = Y + 1 */
            reg_node = expr_reg(ectx, 2);
            expr = expr_binary(ectx, EXPR_ADD, reg_node,
                               expr_const(ectx, 1));
            break;
        case I_DEY: /* Y = Y - 1 */
            reg_node = expr_reg(ectx, 2);
            expr = expr_binary(ectx, EXPR_SUB, reg_node,
                               expr_const(ectx, 1));
            break;
        case I_INC: /* A = A + 1 (accumulator mode) */
            if (def_instr->addr_mode == AM_ACCUMULATOR) {
                reg_node = expr_reg(ectx, 0);
                expr = expr_binary(ectx, EXPR_ADD, reg_node,
                                   expr_const(ectx, 1));
            }
            break;
        case I_DEC: /* A = A - 1 (accumulator mode) */
            if (def_instr->addr_mode == AM_ACCUMULATOR) {
                reg_node = expr_reg(ectx, 0);
                expr = expr_binary(ectx, EXPR_SUB, reg_node,
                                   expr_const(ectx, 1));
            }
            break;
        case I_ROL: /* A = (A << 1) | carry */
            if (def_instr->addr_mode == AM_ACCUMULATOR) {
                reg_node = expr_reg(ectx, 0);
                expr = expr_binary(ectx, EXPR_SHL, reg_node,
                                   expr_const(ectx, 1));
            }
            break;
        case I_ROR: /* A = (A >> 1) | (carry << 7) */
            if (def_instr->addr_mode == AM_ACCUMULATOR) {
                reg_node = expr_reg(ectx, 0);
                expr = expr_binary(ectx, EXPR_SHR, reg_node,
                                   expr_const(ectx, 1));
            }
            break;
        case I_TXA: /* A = X */
            expr = expr_reg(ectx, 1);  /* X */
            break;
        case I_TYA: /* A = Y */
            expr = expr_reg(ectx, 2);  /* Y */
            break;
        case I_TAX: /* X = A */
            expr = expr_reg(ectx, 0);  /* A */
            break;
        case I_TAY: /* Y = A */
            expr = expr_reg(ectx, 0);  /* A */
            break;
        case I_TSX: /* X = S */
            expr = expr_reg(ectx, 3);  /* S */
            break;
        default:
            return 0;
    }

    if (!expr) return 0;

    /* Simplify the expression */
    expr_node_t *simplified = expr_simplify(ectx, expr);

    /* Format the simplified expression */
    return expr_format_node(simplified, buf, buflen);
}

/*===========================================================================
 * Output Header
 *===========================================================================*/

void output_header(disasm_context_t *ctx) {
    fprintf(ctx->output, "; Disassembly generated by DeAsmIIgs v2.0.0\n");
    fprintf(ctx->output, "; Source: %s\n", ctx->options.input_file);
    fprintf(ctx->output, "; Base address: $%06X\n", ctx->base_address);
    fprintf(ctx->output, "; Size: %zu bytes\n", ctx->data_size);

    /* P1: Show compact analysis stats at NORMAL+ verbosity */
    if (!ctx->options.clean_output && verbosity_allows_io_comments(ctx)) {
        fprintf(ctx->output, "; Analysis: %zu functions, %zu call sites",
                ctx->func_info_count, ctx->call_site_count);
        if (ctx->liveness_count > 0) {
            fprintf(ctx->output, ", %zu liveness", ctx->liveness_count);
        }
        if (ctx->stack_depth_ctx && !stack_depth_is_balanced(ctx->stack_depth_ctx)) {
            fprintf(ctx->output, ", stack: %+d max",
                    stack_depth_get_max(ctx->stack_depth_ctx));
        }
        fprintf(ctx->output, "\n");
    }
    fprintf(ctx->output, "\n");

    if (ctx->cpu_state.e_flag) {
        /* Ledger DSM-01. `MACHINE` alone is not a width declaration.
         *
         * asmiigs's DIR_MACHINE handler (apps/asmiigs/src/dir_control.c:272-287)
         * calls codegen_set_cpu() and nothing else. That function pins 8-bit
         * emulation for CPU_6502/CPU_65C02 (codegen.c:1133-1138) -- which is why
         * the 6502 round trip has always held -- but for 65816 it sets only the
         * target, leaving asmiigs where it starts: native, with 16-bit A/X/Y
         * (codegen.c:193-199).
         *
         * So for a 65816 target this branch used to declare exactly zero bits of
         * width, and any immediate before the first REP/SEP re-assembled wider.
         * Measured: `a9 01 00 8d 00 c0 60` (7 bytes) rebuilt as
         * `a9 01 00 00 8d 00 c0 60` (8), with exit 0 from both tools.
         *
         * The emitted source now states the widths this disassembly ACTUALLY
         * DECODED WITH, which is the only claim it can honestly make. Under
         * emulation those are 8-bit and they never change, so the REP/SEP site
         * further down re-states them: `cpu_state_update()` ignores REP/SEP for
         * M/X while e_flag is set (cpu_state.c:77,95) but asmiigs tracks every
         * one of them, and without the re-statement that divergence grows for
         * the rest of the file instead of self-correcting.
         *
         * Note what this does and does not buy. It makes the reconstruction
         * faithful to the DECODE, not to the hardware: a 65816 that really is in
         * native mode changes width at REP #$30, and pinning would then be
         * faithfully reproducing a wrong disassembly. `--native` is the flag
         * that says so, and it remains the right answer for native code. */
        const char *cpu = lib65816_cpu_name(ctx->options.cpu_target);
        fprintf(ctx->output, "        MACHINE %s\n", cpu ? cpu : "6502");
        /* 6502/65C02 need nothing more: MACHINE pins their widths in asmiigs. */
        if (ctx->options.cpu_target != CPU_6502 &&
            ctx->options.cpu_target != CPU_65C02) {
            fprintf(ctx->output, "        LONGA %s\n",
                    ctx->cpu_state.m_flag ? "OFF" : "ON");
            fprintf(ctx->output, "        LONGI %s\n",
                    ctx->cpu_state.x_flag ? "OFF" : "ON");
        }
    } else {
        fprintf(ctx->output, "        LONGA %s\n",
                ctx->cpu_state.m_flag ? "OFF" : "ON");
        fprintf(ctx->output, "        LONGI %s\n",
                ctx->cpu_state.x_flag ? "OFF" : "ON");
    }
    fprintf(ctx->output, "\n");
}

/*===========================================================================
 * Analysis Summary
 *===========================================================================*/

void output_analysis_summary(disasm_context_t *ctx) {
    if (!ctx->options.trace_flow) return;
    if (ctx->options.verbosity_level < 3) return;  /* ANNOTATED only */
    if (ctx->options.clean_output) return;  /* Suppress in clean mode */

    fprintf(ctx->output, "; === Analysis Summary ===\n");
    fprintf(ctx->output, "; Basic blocks: %zu\n", ctx->block_count);
    fprintf(ctx->output, "; CFG edges: %zu\n", ctx->edge_count);
    fprintf(ctx->output, "; Loops detected: %zu\n", ctx->loop_count);
    fprintf(ctx->output, "; Patterns matched: %zu\n", ctx->pattern_count);
    fprintf(ctx->output, "; Branch targets: %zu\n", ctx->target_count);
    fprintf(ctx->output, "; Functions: %zu\n", ctx->function_count);
    fprintf(ctx->output, "; Call edges: %zu\n", ctx->call_edge_count);
    fprintf(ctx->output, ";\n");

    if (ctx->loop_count > 0) {
        fprintf(ctx->output, "; Loops:\n");
        for (size_t i = 0; i < ctx->loop_count; i++) {
            const loop_info_t *loop = &ctx->loops[i];
            fprintf(ctx->output, ";   $%06X: %s\n",
                    loop->header_addr, loop_type_str(loop->type));
        }
        fprintf(ctx->output, ";\n");
    }

    if (ctx->pattern_count > 0) {
        /* Count pattern types */
        size_t toolbox_calls = 0, gsos_calls = 0, prologues = 0;
        for (size_t i = 0; i < ctx->pattern_count; i++) {
            switch (ctx->patterns[i].type) {
                case PATTERN_TOOLBOX_CALL: toolbox_calls++; break;
                case PATTERN_GSOS_CALL:    gsos_calls++; break;
                case PATTERN_PROLOGUE:     prologues++; break;
                default: break;
            }
        }
        fprintf(ctx->output, "; Pattern summary:\n");
        if (toolbox_calls > 0)
            fprintf(ctx->output, ";   Toolbox calls: %zu\n", toolbox_calls);
        if (gsos_calls > 0)
            fprintf(ctx->output, ";   GS/OS calls: %zu\n", gsos_calls);
        if (prologues > 0)
            fprintf(ctx->output, ";   Function prologues: %zu\n", prologues);
        fprintf(ctx->output, ";\n");
    }

    if (ctx->function_count > 0) {
        fprintf(ctx->output, "; Call graph:\n");
        for (size_t i = 0; i < ctx->function_count; i++) {
            uint32_t func = ctx->functions[i];
            size_t callers = count_callers(ctx, func);
            fprintf(ctx->output, ";   $%06X: %zu caller(s)\n", func, callers);
        }
        fprintf(ctx->output, ";\n");
    }

    fprintf(ctx->output, "\n");
}

/*===========================================================================
 * JSON Output
 *===========================================================================*/

void output_json(disasm_context_t *ctx) {
    fprintf(ctx->output, "{\n");
    fprintf(ctx->output, "  \"source\": \"%s\",\n", ctx->options.input_file);
    fprintf(ctx->output, "  \"base_address\": %u,\n", ctx->base_address);
    fprintf(ctx->output, "  \"size\": %zu,\n", ctx->data_size);

    /* Analysis summary */
    fprintf(ctx->output, "  \"analysis\": {\n");
    fprintf(ctx->output, "    \"basic_blocks\": %zu,\n", ctx->block_count);
    fprintf(ctx->output, "    \"edges\": %zu,\n", ctx->edge_count);
    fprintf(ctx->output, "    \"loops\": %zu,\n", ctx->loop_count);
    fprintf(ctx->output, "    \"patterns\": %zu,\n", ctx->pattern_count);
    fprintf(ctx->output, "    \"dominators_computed\": %s,\n",
            ctx->dom_tree_computed ? "true" : "false");
    fprintf(ctx->output, "    \"dataflow_computed\": %s,\n",
            ctx->dataflow_computed ? "true" : "false");
    fprintf(ctx->output, "    \"functions\": %zu,\n", ctx->function_count);
    fprintf(ctx->output, "    \"call_edges\": %zu\n", ctx->call_edge_count);
    fprintf(ctx->output, "  },\n");

    /* Dominator tree (if computed) */
    if (ctx->dom_tree_computed && ctx->idom && ctx->block_count > 0) {
        fprintf(ctx->output, "  \"dominator_tree\": [\n");
        for (size_t i = 0; i < ctx->block_count; i++) {
            int idom = ctx->idom[i];
            int depth = get_dom_depth(ctx, (int)i);
            fprintf(ctx->output, "    {\"block\": %zu, \"addr\": \"$%06X\", "
                    "\"idom\": %d, \"idom_addr\": \"%s\", \"depth\": %d}%s\n",
                    i, ctx->blocks[i].start,
                    idom,
                    (idom >= 0 && idom < (int)ctx->block_count)
                        ? "see block" : "none",
                    depth,
                    i < ctx->block_count - 1 ? "," : "");
        }
        fprintf(ctx->output, "  ],\n");
    }

    /* Loops */
    fprintf(ctx->output, "  \"loops\": [\n");
    for (size_t i = 0; i < ctx->loop_count; i++) {
        const loop_info_t *loop = &ctx->loops[i];
        fprintf(ctx->output, "    {\"header\": %u, \"tail\": %u, \"type\": \"%s\"}%s\n",
                loop->header_addr, loop->tail_addr, loop_type_str(loop->type),
                i < ctx->loop_count - 1 ? "," : "");
    }
    fprintf(ctx->output, "  ],\n");

    /* Patterns */
    fprintf(ctx->output, "  \"patterns\": [\n");
    for (size_t i = 0; i < ctx->pattern_count; i++) {
        const pattern_match_t *p = &ctx->patterns[i];
        fprintf(ctx->output, "    {\"addr\": %u, \"type\": %d, \"desc\": \"%s\", \"confidence\": %u}%s\n",
                p->start_addr, p->type, p->description,
                pattern_confidence_default(p->type),
                i < ctx->pattern_count - 1 ? "," : "");
    }
    fprintf(ctx->output, "  ],\n");

    /* Variables */
    fprintf(ctx->output, "  \"variables\": [\n");
    for (size_t i = 0; i < ctx->var_count; i++) {
        const var_info_t *v = &ctx->variables[i];
        const char *loc_name = "abs";
        switch (v->location) {
            case 0: loc_name = "zp"; break;
            case 1: loc_name = "dp"; break;
            case 2: loc_name = "stack"; break;
            default: break;
        }
        fprintf(ctx->output,
                "    {\"func\": %u, \"location\": \"%s\", \"offset\": %u, \"size\": %u, \"first_def\": %u, \"last_use\": %u, \"name\": \"%s\"}%s\n",
                v->func_entry, loc_name, v->offset, v->size,
                v->first_def, v->last_use, v->name,
                i < ctx->var_count - 1 ? "," : "");
    }
    fprintf(ctx->output, "  ],\n");

    /* Call graph - functions */
    fprintf(ctx->output, "  \"functions\": [\n");
    for (size_t i = 0; i < ctx->function_count; i++) {
        uint32_t func = ctx->functions[i];
        size_t callers = count_callers(ctx, func);
        fprintf(ctx->output, "    {\"addr\": %u, \"callers\": %zu}%s\n",
                func, callers,
                i < ctx->function_count - 1 ? "," : "");
    }
    fprintf(ctx->output, "  ],\n");

    /* Call graph - edges */
    fprintf(ctx->output, "  \"call_graph\": [\n");
    for (size_t i = 0; i < ctx->call_edge_count; i++) {
        const call_edge_t *e = &ctx->call_edges[i];
        fprintf(ctx->output, "    {\"caller\": %u, \"callee\": %u, \"type\": \"%s\"}%s\n",
                e->caller, e->callee, e->is_jsl ? "JSL" : "JSR",
                i < ctx->call_edge_count - 1 ? "," : "");
    }
    fprintf(ctx->output, "  ],\n");

    /* Instructions */
    fprintf(ctx->output, "  \"instructions\": [\n");
    cpu_state_t state = ctx->cpu_state;
    uint32_t offset = 0;
    bool first = true;

    while (offset < ctx->data_size) {
        uint32_t addr = ctx->base_address + offset;

        coverage_apply_state(ctx, offset, &state);
        disasm_instr_t instr;
        int len = disasm_instruction_internal(ctx->data + offset,
                                              ctx->data_size - offset,
                                              addr, &state, ctx->options.cpu_target,
                                              &instr);
        if (len < 0) {
            offset++;
            continue;
        }

        if (!first) fprintf(ctx->output, ",\n");
        first = false;

        char mnem[8];
        safe_strcpy(mnem, lib65816_mnemonic_str(instr.mnemonic), sizeof(mnem));

        fprintf(ctx->output, "    {\"addr\": %u, \"bytes\": \"",
                addr);
        for (int i = 0; i < len; i++) {
            fprintf(ctx->output, "%02X", instr.bytes[i]);
        }
        fprintf(ctx->output, "\", \"mnem\": \"%s\", \"mode\": %d}",
                mnem, instr.addr_mode);

        /* Track mode changes */
        const opcode_info_t *info = lib65816_get_opcode(ctx->data[offset]);
        if (info->flags & F_MODE) {
            cpu_state_update(&state, info->opcode, deasm_mode_operand(ctx->data, offset, ctx->data_size));
        }

        offset += len;
    }
    fprintf(ctx->output, "\n  ]\n");
    fprintf(ctx->output, "}\n");
}

/*===========================================================================
 * GraphViz DOT Output
 *===========================================================================*/

void output_dot(disasm_context_t *ctx) {
    /* Output CFG in GraphViz DOT format */
    fprintf(ctx->output, "digraph CFG {\n");
    fprintf(ctx->output, "  rankdir=TB;\n");
    fprintf(ctx->output, "  node [shape=box, fontname=\"Courier\", fontsize=10];\n");
    fprintf(ctx->output, "  edge [fontname=\"Courier\", fontsize=8];\n");
    fprintf(ctx->output, "\n");

    /* Output basic blocks as nodes */
    fprintf(ctx->output, "  /* Basic Blocks */\n");
    for (size_t i = 0; i < ctx->block_count; i++) {
        const basic_block_t *b = &ctx->blocks[i];
        const char *style = "";
        const char *color = "black";

        if (b->is_entry) {
            style = ", style=filled, fillcolor=lightgreen";
        } else if (b->is_exit) {
            style = ", style=filled, fillcolor=lightcoral";
        } else if (b->loop_depth > 0) {
            style = ", style=filled, fillcolor=lightyellow";
        }

        /* Check if this block is a loop header */
        for (size_t j = 0; j < ctx->loop_count; j++) {
            if (ctx->loops[j].header_addr == b->start) {
                color = "blue";
                break;
            }
        }

        fprintf(ctx->output, "  block_%06X [label=\"$%06X-$%06X\", color=%s%s];\n",
                b->start, b->start, b->end, color, style);
    }
    fprintf(ctx->output, "\n");

    /* Output edges */
    fprintf(ctx->output, "  /* Control Flow Edges */\n");
    for (size_t i = 0; i < ctx->edge_count; i++) {
        const cfg_edge_t *e = &ctx->edges[i];
        const char *color = "black";
        const char *style = "solid";
        const char *label = "";

        switch (e->type) {
            case EDGE_FALL_THROUGH:
                color = "gray";
                break;
            case EDGE_BRANCH_TAKEN:
                color = "green";
                label = "taken";
                break;
            case EDGE_BRANCH_NOT:
                color = "gray";
                style = "dashed";
                label = "not";
                break;
            case EDGE_UNCONDITIONAL:
                color = "blue";
                style = "bold";
                break;
            case EDGE_JUMP:
                color = "blue";
                style = "bold";
                label = "jmp";
                break;
            case EDGE_CALL:
                color = "purple";
                style = "dashed";
                label = "call";
                break;
            case EDGE_RETURN:
                color = "red";
                style = "dotted";
                label = "ret";
                break;
            case EDGE_EXCEPTION:
                color = "red";
                style = "dashed";
                label = "exc";
                break;
        }

        /* Find the block that contains from_addr */
        uint32_t from_block = e->from_addr;
        for (size_t j = 0; j < ctx->block_count; j++) {
            if (ctx->blocks[j].start <= e->from_addr &&
                ctx->blocks[j].end >= e->from_addr) {
                from_block = ctx->blocks[j].start;
                break;
            }
        }

        /* Find the block that contains to_addr */
        uint32_t to_block = e->to_addr;
        for (size_t j = 0; j < ctx->block_count; j++) {
            if (ctx->blocks[j].start == e->to_addr) {
                to_block = ctx->blocks[j].start;
                break;
            }
        }

        if (label[0]) {
            fprintf(ctx->output, "  block_%06X -> block_%06X [color=%s, style=%s, label=\"%s\"];\n",
                    from_block, to_block, color, style, label);
        } else {
            fprintf(ctx->output, "  block_%06X -> block_%06X [color=%s, style=%s];\n",
                    from_block, to_block, color, style);
        }
    }
    fprintf(ctx->output, "\n");

    /* Output loop annotations as subgraphs */
    if (ctx->loop_count > 0) {
        fprintf(ctx->output, "  /* Loop Annotations */\n");
        for (size_t i = 0; i < ctx->loop_count; i++) {
            const loop_info_t *loop = &ctx->loops[i];
            fprintf(ctx->output, "  /* %s: $%06X -> $%06X */\n",
                    loop_type_str(loop->type), loop->header_addr, loop->tail_addr);
        }
    }

    fprintf(ctx->output, "}\n");
}

/*===========================================================================
 * Markdown Output
 *===========================================================================*/

void output_markdown(disasm_context_t *ctx) {
    /* Header */
    fprintf(ctx->output, "# Disassembly Analysis Report\n\n");
    fprintf(ctx->output, "**Source:** `%s`\n\n", ctx->options.input_file);
    fprintf(ctx->output, "**Base Address:** `$%06X`\n\n", ctx->base_address);
    fprintf(ctx->output, "**Size:** %zu bytes\n\n", ctx->data_size);

    /* Analysis Summary */
    fprintf(ctx->output, "## Analysis Summary\n\n");
    fprintf(ctx->output, "| Metric | Value |\n");
    fprintf(ctx->output, "|--------|-------|\n");
    fprintf(ctx->output, "| Basic Blocks | %zu |\n", ctx->block_count);
    fprintf(ctx->output, "| CFG Edges | %zu |\n", ctx->edge_count);
    fprintf(ctx->output, "| Loops Detected | %zu |\n", ctx->loop_count);
    fprintf(ctx->output, "| Patterns Matched | %zu |\n", ctx->pattern_count);
    fprintf(ctx->output, "| Functions | %zu |\n", ctx->function_count);
    fprintf(ctx->output, "| Call Edges | %zu |\n", ctx->call_edge_count);
    fprintf(ctx->output, "| Strings Detected | %zu |\n", ctx->string_count);
    fprintf(ctx->output, "\n");

    /* Functions */
    if (ctx->function_count > 0) {
        fprintf(ctx->output, "## Functions\n\n");
        fprintf(ctx->output, "| Address | Callers | Symbol |\n");
        fprintf(ctx->output, "|---------|---------|--------|\n");
        for (size_t i = 0; i < ctx->function_count; i++) {
            uint32_t func = ctx->functions[i];
            size_t callers = count_callers(ctx, func);
            const char *sym = symtab_name_for_value(ctx->symbols, func);
            fprintf(ctx->output, "| `$%06X` | %zu | %s |\n",
                    func, callers, sym ? sym : "-");
        }
        fprintf(ctx->output, "\n");
    }

    /* Loops */
    if (ctx->loop_count > 0) {
        fprintf(ctx->output, "## Loops\n\n");
        fprintf(ctx->output, "| Header | Tail | Type |\n");
        fprintf(ctx->output, "|--------|------|------|\n");
        for (size_t i = 0; i < ctx->loop_count; i++) {
            const loop_info_t *loop = &ctx->loops[i];
            fprintf(ctx->output, "| `$%06X` | `$%06X` | %s |\n",
                    loop->header_addr, loop->tail_addr, loop_type_str(loop->type));
        }
        fprintf(ctx->output, "\n");
    }

    /* Patterns */
    if (ctx->pattern_count > 0) {
        fprintf(ctx->output, "## Detected Patterns\n\n");
        fprintf(ctx->output, "| Address | Type | Description | Confidence |\n");
        fprintf(ctx->output, "|---------|------|-------------|------------|\n");
        for (size_t i = 0; i < ctx->pattern_count; i++) {
            const pattern_match_t *p = &ctx->patterns[i];
            fprintf(ctx->output, "| `$%06X` | %s | %s | %u |\n",
                    p->start_addr, pattern_type_name(p->type), p->description,
                    pattern_confidence_default(p->type));
        }
        fprintf(ctx->output, "\n");

        /* Pattern type breakdown */
        fprintf(ctx->output, "### Pattern Type Summary\n\n");
        size_t counts[32] = {0};
        for (size_t i = 0; i < ctx->pattern_count; i++) {
            if (ctx->patterns[i].type < 32) {
                counts[ctx->patterns[i].type]++;
            }
        }
        fprintf(ctx->output, "| Type | Count |\n");
        fprintf(ctx->output, "|------|-------|\n");
        for (int i = 1; i < 21; i++) {
            if (counts[i] > 0) {
                fprintf(ctx->output, "| %s | %zu |\n",
                        pattern_type_name((pattern_type_t)i), counts[i]);
            }
        }
        fprintf(ctx->output, "\n");
    }

    /* Call Graph */
    if (ctx->call_edge_count > 0) {
        fprintf(ctx->output, "## Call Graph\n\n");
        fprintf(ctx->output, "| Caller | Callee | Type |\n");
        fprintf(ctx->output, "|--------|--------|------|\n");
        for (size_t i = 0; i < ctx->call_edge_count; i++) {
            const call_edge_t *e = &ctx->call_edges[i];
            fprintf(ctx->output, "| `$%06X` | `$%06X` | %s |\n",
                    e->caller, e->callee, e->is_jsl ? "JSL" : "JSR");
        }
        fprintf(ctx->output, "\n");
    }

    /* Strings */
    if (ctx->string_count > 0) {
        fprintf(ctx->output, "## Detected Strings\n\n");
        fprintf(ctx->output, "| Address | Length | Type |\n");
        fprintf(ctx->output, "|---------|--------|------|\n");
        for (size_t i = 0; i < ctx->string_count && i < 50; i++) {
            const string_info_t *s = &ctx->strings[i];
            const char *type_name = "Raw";
            switch (s->type) {
                case STRING_C: type_name = "C (null-term)"; break;
                case STRING_PASCAL: type_name = "Pascal"; break;
                case STRING_GS: type_name = "GS/OS"; break;
                case STRING_HIGH_ASCII: type_name = "High ASCII"; break;
                default: break;
            }
            fprintf(ctx->output, "| `$%06X` | %u | %s |\n",
                    s->addr, s->length, type_name);
        }
        if (ctx->string_count > 50) {
            fprintf(ctx->output, "| ... | ... | (%zu more) |\n", ctx->string_count - 50);
        }
        fprintf(ctx->output, "\n");
    }

    /* Footer */
    fprintf(ctx->output, "---\n\n");
    fprintf(ctx->output, "*Generated by deasmiigs (Rosetta v2.0)*\n");
}

/*===========================================================================
 * HTML Output
 *===========================================================================*/

void output_html(disasm_context_t *ctx) {
    /* HTML header with embedded CSS and JavaScript */
    fprintf(ctx->output, "<!DOCTYPE html>\n<html>\n<head>\n");
    fprintf(ctx->output, "<meta charset=\"UTF-8\">\n");
    fprintf(ctx->output, "<title>Disassembly - %s</title>\n",
            ctx->options.input_file ? ctx->options.input_file : "untitled");
    fprintf(ctx->output, "<style>\n");
    fprintf(ctx->output, "body { font-family: monospace; background: #1e1e1e; color: #d4d4d4; padding: 20px; }\n");
    fprintf(ctx->output, ".addr { color: #569cd6; }\n");
    fprintf(ctx->output, ".bytes { color: #808080; }\n");
    fprintf(ctx->output, ".label { color: #4ec9b0; font-weight: bold; }\n");
    fprintf(ctx->output, ".mnemonic { color: #c586c0; }\n");
    fprintf(ctx->output, ".operand { color: #ce9178; }\n");
    fprintf(ctx->output, ".comment { color: #6a9955; font-style: italic; }\n");
    fprintf(ctx->output, ".pattern { background: #2d2d2d; border-left: 3px solid #569cd6; padding: 5px; margin: 5px 0; }\n");
    fprintf(ctx->output, ".loop { background: #2d3d2d; border-left: 3px solid #4ec9b0; }\n");
    fprintf(ctx->output, ".data { color: #b5cea8; }\n");
    fprintf(ctx->output, ".string { color: #ce9178; }\n");
    fprintf(ctx->output, ".func { background: #1e3a1e; padding: 2px 5px; }\n");
    fprintf(ctx->output, "a { color: #4fc1ff; text-decoration: none; }\n");
    fprintf(ctx->output, "a:hover { text-decoration: underline; }\n");
    fprintf(ctx->output, ".summary { background: #252526; padding: 15px; margin-bottom: 20px; border-radius: 5px; }\n");
    fprintf(ctx->output, ".summary h2 { color: #569cd6; margin-top: 0; }\n");
    fprintf(ctx->output, "table { border-collapse: collapse; margin: 10px 0; }\n");
    fprintf(ctx->output, "th, td { padding: 5px 10px; text-align: left; border: 1px solid #404040; }\n");
    fprintf(ctx->output, "th { background: #2d2d2d; color: #569cd6; }\n");
    fprintf(ctx->output, "</style>\n");
    fprintf(ctx->output, "</head>\n<body>\n");

    /* Summary section */
    fprintf(ctx->output, "<div class=\"summary\">\n");
    fprintf(ctx->output, "<h2>Disassembly Analysis</h2>\n");
    fprintf(ctx->output, "<p><strong>File:</strong> %s</p>\n",
            ctx->options.input_file ? ctx->options.input_file : "(stdin)");
    fprintf(ctx->output, "<p><strong>Base Address:</strong> <span class=\"addr\">$%06X</span></p>\n",
            ctx->base_address);
    fprintf(ctx->output, "<p><strong>Size:</strong> %zu bytes</p>\n", ctx->data_size);

    /* Statistics table */
    fprintf(ctx->output, "<table>\n<tr><th>Metric</th><th>Count</th></tr>\n");
    fprintf(ctx->output, "<tr><td>Functions</td><td>%zu</td></tr>\n", ctx->function_count);
    fprintf(ctx->output, "<tr><td>Basic Blocks</td><td>%zu</td></tr>\n", ctx->block_count);
    fprintf(ctx->output, "<tr><td>Loops</td><td>%zu</td></tr>\n", ctx->loop_count);
    fprintf(ctx->output, "<tr><td>Patterns</td><td>%zu</td></tr>\n", ctx->pattern_count);
    fprintf(ctx->output, "<tr><td>Strings</td><td>%zu</td></tr>\n", ctx->string_count);
    fprintf(ctx->output, "</table>\n");
    fprintf(ctx->output, "</div>\n");

    /* Patterns section */
    if (ctx->pattern_count > 0) {
        fprintf(ctx->output, "<div class=\"summary\">\n");
        fprintf(ctx->output, "<h2>Detected Patterns</h2>\n");
        fprintf(ctx->output, "<table>\n<tr><th>Address</th><th>Type</th><th>Description</th><th>Confidence</th></tr>\n");
        for (size_t i = 0; i < ctx->pattern_count && i < 100; i++) {
            const pattern_match_t *p = &ctx->patterns[i];
            fprintf(ctx->output, "<tr><td><a href=\"#L%06X\" class=\"addr\">$%06X</a></td><td>%s</td><td>%s</td><td>%u</td></tr>\n",
                    p->start_addr, p->start_addr, pattern_type_name(p->type),
                    p->description, pattern_confidence_default(p->type));
        }
        fprintf(ctx->output, "</table>\n</div>\n");
    }

    /* Code section */
    fprintf(ctx->output, "<h2>Disassembly</h2>\n<pre>\n");

    cpu_state_t state = ctx->cpu_state;
    uint32_t offset = 0;

    while (offset < ctx->data_size) {
        uint32_t addr = ctx->base_address + offset;

        /* Check for loop header */
        const loop_info_t *loop = find_loop_at(ctx, addr);
        if (loop) {
            fprintf(ctx->output, "<div class=\"pattern loop\">; %s starts here</div>\n",
                    loop_type_str(loop->type));
        }

        /* Check for pattern */
        const pattern_match_t *pattern = find_pattern_at(ctx, addr);
        if (pattern) {
            fprintf(ctx->output, "<div class=\"pattern\">; %s</div>\n", pattern->description);
        }

        /* Check if data region */
        if (is_data_at(ctx, addr)) {
            const string_info_t *str = find_string_at(ctx, addr);
            if (str) {
                fprintf(ctx->output, "<span id=\"L%06X\" class=\"addr\">%06X</span>  ",
                        addr, addr);
                fprintf(ctx->output, "<span class=\"string\">\"");
                for (size_t i = 0; i < str->length && i < 64; i++) {
                    uint8_t c = ctx->data[offset + i] & 0x7F;
                    if (IS_PRINTABLE(c) && c != '<' && c != '>' && c != '&' && c != '"') {
                        fputc(c, ctx->output);
                    } else {
                        fprintf(ctx->output, ".");
                    }
                }
                fprintf(ctx->output, "\"</span>\n");
                offset += str->length;
                continue;
            }
            fprintf(ctx->output, "<span id=\"L%06X\" class=\"addr\">%06X</span>  ",
                    addr, addr);
            fprintf(ctx->output, "<span class=\"data\">DB $%02X</span>\n", ctx->data[offset]);
            offset++;
            continue;
        }

        /* Disassemble instruction */
        coverage_apply_state(ctx, offset, &state);
        disasm_instr_t instr;
        int len = disasm_instruction_internal(ctx->data + offset, ctx->data_size - offset,
                                              addr, &state, ctx->options.cpu_target,
                                              &instr);
        if (len < 0) {
            fprintf(ctx->output, "<span id=\"L%06X\" class=\"addr\">%06X</span>  ",
                    addr, addr);
            fprintf(ctx->output, "<span class=\"data\">DB $%02X</span>\n", ctx->data[offset]);
            offset++;
            continue;
        }

        /* Output instruction */
        fprintf(ctx->output, "<span id=\"L%06X\" class=\"addr\">%06X</span>  ", addr, addr);

        /* Bytes */
        fprintf(ctx->output, "<span class=\"bytes\">");
        for (int i = 0; i < 4; i++) {
            if (i < instr.byte_count) {
                fprintf(ctx->output, "%02X ", instr.bytes[i]);
            } else {
                fprintf(ctx->output, "   ");
            }
        }
        fprintf(ctx->output, "</span>");

        /* Label */
        if (instr.label) {
            fprintf(ctx->output, "<span class=\"label\">%-12s</span>", instr.label);
        } else {
            fprintf(ctx->output, "            ");
        }

        /* Format instruction */
        char buf[USYM_NAME_MAX + 48];   /* Ledger DSM-07 */
        disasm_format_instruction(&instr, buf, sizeof(buf));

        /* Parse out mnemonic and operand for coloring */
        char *space = strchr(buf, ' ');
        if (space) {
            *space = '\0';
            fprintf(ctx->output, "<span class=\"mnemonic\">%-4s</span> ", buf);

            /* Check if operand is a branch/jump target */
            char *operand = space + 1;
            if (operand[0] == '$' && strlen(operand) >= 5) {
                uint32_t target = strtoul(operand + 1, NULL, 16);
                fprintf(ctx->output, "<a href=\"#L%06X\" class=\"operand\">%s</a>",
                        target, operand);
            } else {
                fprintf(ctx->output, "<span class=\"operand\">%s</span>", operand);
            }
        } else {
            fprintf(ctx->output, "<span class=\"mnemonic\">%s</span>", buf);
        }

        fprintf(ctx->output, "\n");

        /* Update CPU state */
        const opcode_info_t *info = lib65816_get_opcode(ctx->data[offset]);
        if (info && (info->flags & F_MODE)) {
            cpu_state_update(&state, info->opcode, deasm_mode_operand(ctx->data, offset, ctx->data_size));
        }

        offset += len;
    }

    fprintf(ctx->output, "</pre>\n");

    /* Footer */
    fprintf(ctx->output, "<p class=\"comment\">Generated by deasmiigs (Rosetta v2.0)</p>\n");
    fprintf(ctx->output, "</body>\n</html>\n");
}

/*===========================================================================
 * Single Instruction Output
 *===========================================================================*/

void output_instruction_ex(disasm_context_t *ctx, uint32_t addr,
                        const disasm_instr_t *instr,
                        uint32_t seg_base, uint32_t seg_end) {
    /* Address */
    if (ctx->options.show_addresses) {
        fprintf(ctx->output, "%06X  ", addr);
    }

    /* Bytes */
    if (ctx->options.show_bytes) {
        for (int i = 0; i < 6; i++) {
            if (i < instr->byte_count) {
                fprintf(ctx->output, "%02X ", instr->bytes[i]);
            } else {
                fprintf(ctx->output, "   ");
            }
        }
    }

    /* Label - ensure at least 1 space between label and mnemonic */
    if (instr->label) {
        int lbl_len = (int)strlen(instr->label);
        if (lbl_len >= 12) {
            fprintf(ctx->output, "%s ", instr->label);
        } else {
            fprintf(ctx->output, "%-12s", instr->label);
        }
    } else {
        fprintf(ctx->output, "            ");
    }

    /* Mnemonic and operand - Sprint 2.3: Use user symbols if available */
    char buf[USYM_NAME_MAX + 48];   /* Ledger DSM-07 */
    format_instruction_with_symbols(instr, buf, sizeof(buf),
                                    ctx->options.uppercase,
                                    ctx->user_symbols,
                                    ctx->symbols,
                                    seg_base, seg_end,
                                    ctx);

    fprintf(ctx->output, "%-20s", buf);

    /* Sprint 6.2: Generate C-like pseudocode comment */
    if (should_show_pseudocode(ctx)) {
        char pseudocode[128];
        if (pseudocode_generate(instr->mnemonic, instr->addr_mode,
                                instr->bytes[0], instr->operand,
                                instr->label,  /* Use label if available */
                                pseudocode, sizeof(pseudocode))) {
            fprintf(ctx->output, " ; %s", pseudocode);
            fprintf(ctx->output, "\n");
            return;  /* Done - pseudocode replaces other comments */
        }
    }

    /* Phase 4 Integration: Unified annotation engine for I/O, GS/OS, ProDOS, Toolbox */
    /* Sprint 6.1: Only show I/O and call annotations at NORMAL+ verbosity */
    if (verbosity_allows_io_comments(ctx)) {
        bool has_io_annot = false;

        /* Build instruction context for annotation engine */
        uint32_t effective_addr = instr->operand;
        if (instr->addr_mode == AM_ABSOLUTE || instr->addr_mode == AM_ABSOLUTE_X ||
            instr->addr_mode == AM_ABSOLUTE_Y) {
            effective_addr = instr->operand & 0xFFFF;
        } else if (instr->addr_mode == AM_ABSOLUTE_LONG ||
                   instr->addr_mode == AM_ABSOLUTE_X_LONG) {
            effective_addr = instr->operand & 0xFFFFFF;
        }

        inst_context_t inst_ctx = {
            .pc = addr,
            .opcode = instr->bytes[0],
            .effective_addr = effective_addr,
            .access = annot_get_access_type(instr->bytes[0]),
            .data_known = false,
            .data_value = 0,
            .m_flag = instr->cpu_state.m_flag,
            .x_flag = instr->cpu_state.x_flag,
            .call_num = 0,
            .param_block = 0
        };

        /* For JSL/JSR instructions, populate call_num and param_block from
         * call_site analysis data (populated by analyze_call_sites) */
        if (instr->mnemonic == I_JSR || instr->mnemonic == I_JSL) {
            call_site_t *site = get_call_site(ctx, addr);
            if (site) {
                if (site->is_gsos_call) {
                    inst_ctx.call_num = site->gsos_call_num;
                    inst_ctx.param_block = site->gsos_pblock;
                } else if (site->is_prodos_call) {
                    inst_ctx.call_num = (uint16_t)site->prodos_call_num;
                    inst_ctx.param_block = (uint32_t)site->prodos_param_addr;
                } else if (site->is_toolbox_call) {
                    inst_ctx.call_num = site->toolbox_num;
                }
            }
        }

        /* Use full annotation engine: tries I/O, then call (GS/OS, ProDOS,
         * Toolbox, ROM vectors) annotations */
        annot_config_t config = ANNOT_CONFIG_DEFAULT;
        annot_result_t result;

        if (annot_generate(&inst_ctx, &config, &result) &&
            (!clean_mode(ctx) || result.confidence > ANNOT_CONF_MEDIUM)) {
            fprintf(ctx->output, " ; %s", result.symbol);
            if (result.description[0]) {
                fprintf(ctx->output, " - %s", result.description);
            }
            if (result.params[0]) {
                fprintf(ctx->output, " [%s]", result.params);
            }
            /* P0: Add subsystem context for I/O annotations */
            if (result.is_io && result.subsystem != IIGS_SUBSYS_UNKNOWN) {
                fprintf(ctx->output, " {%s}", iigs_subsystem_name(result.subsystem));
            }
            /* P0: Single-instruction I/O pattern context */
            if (result.is_io) {
                const io_pattern_annotation_t *io_pat =
                    find_io_pattern_at_kind(ctx, addr, IO_PATTERN_KIND_SINGLE);
                if (io_pat) {
                    fprintf(ctx->output, " <%s>", io_pattern_type_name(io_pat->type));
                }
            }
            has_io_annot = true;
        }

        /* Fallback: check for Toolbox calls via LDX #$xxxx pattern before JSL.
         * LDX operand is in IIgs format: low byte = tool set, high byte = func.
         * Convert to internal format: (tool << 8) | func by byte-swapping. */
        if (!has_io_annot && instr->mnemonic == I_LDX &&
            (instr->addr_mode == AM_IMMEDIATE || instr->addr_mode == AM_IMMEDIATE_X)) {
            uint16_t raw = (uint16_t)instr->operand;
            uint16_t internal = ((raw & 0xFF) << 8) | ((raw >> 8) & 0xFF);
            const toolbox_call_t *tool = symbol_lookup_toolbox(internal);
            if (tool) {
                fprintf(ctx->output, " ; %s (%s)", tool->name, tool->tool_name);
                has_io_annot = true;
            }
        }

        /* Fallback: call site comment for calls not in annotation DB */
        if (!has_io_annot && verbosity_allows_call_comments(ctx) &&
            (instr->mnemonic == I_JSR || instr->mnemonic == I_JSL)) {
            call_site_t *site = get_call_site(ctx, addr);
            if (site) {
                char call_comment[128];
                int len = generate_call_site_comment(site, call_comment, sizeof(call_comment));
                if (len > 0) {
                    fprintf(ctx->output, " %s", call_comment);
                    has_io_annot = true;
                }
            }
        }

        /* Only add register state if no annotation was generated */
        if (has_io_annot) {
            fprintf(ctx->output, "\n");
            return;
        }
    }

    /* Inline string comment: if operand points to a detected string, show it.
     * Only for load/store instructions (LDA/STA/LDX/LDY/STX/STY) to avoid
     * false positives on BIT/CMP/logical ops. Minimum 4 chars to filter junk. */
    if (ctx->strings && ctx->string_count > 0 && ctx->options.verbosity_level >= 2 &&
        (instr->mnemonic == I_LDA || instr->mnemonic == I_STA ||
         instr->mnemonic == I_LDX || instr->mnemonic == I_STX ||
         instr->mnemonic == I_LDY || instr->mnemonic == I_STY ||
         instr->mnemonic == I_JSR || instr->mnemonic == I_JSL ||
         instr->mnemonic == I_JMP)) {
        uint32_t op_addr = instr->operand;
        /* Only for absolute addressing modes pointing into binary */
        if ((instr->addr_mode == AM_ABSOLUTE || instr->addr_mode == AM_ABSOLUTE_X ||
             instr->addr_mode == AM_ABSOLUTE_Y || instr->addr_mode == AM_ABSOLUTE_LONG ||
             instr->addr_mode == AM_ABSOLUTE_X_LONG) &&
            op_addr >= ctx->base_address && op_addr < ctx->base_address + ctx->data_size) {
            const string_info_t *str = find_string_at(ctx, op_addr);
            size_t str_chars = str ? (str->length - ((str->type == STRING_PASCAL) ? 1 : 0)
                                                   - ((str->type == STRING_C || str->type == STRING_GS) ? 1 : 0)) : 0;
            if (str && str_chars >= 4) {
                /* Render up to 40 chars, masking high bit */
                fprintf(ctx->output, " ; \"");
                size_t start = (str->type == STRING_PASCAL) ? 1 : 0;
                size_t end = str->length;
                if (str->type == STRING_C || str->type == STRING_GS) end--;
                uint32_t str_off = str->addr - ctx->base_address;
                size_t shown = 0;
                for (size_t si = start; si < end && shown < 40; si++) {
                    if (str_off + si >= ctx->data_size) break;
                    uint8_t c = ctx->data[str_off + si] & 0x7F;
                    if (c >= 0x20 && c < 0x7F && c != '"')
                        fputc(c, ctx->output);
                    else
                        fprintf(ctx->output, "\\x%02X", c);
                    shown++;
                }
                if (end - start > 40) fprintf(ctx->output, "...");
                fprintf(ctx->output, "\"");
                fprintf(ctx->output, "\n");
                return;
            }
        }
    }

    /* Pass 5B: Inline branch condition comments.
     * When a conditional branch follows CMP/CPX/CPY, emit a human-readable
     * condition comment like "; if A == KEY_ESC" or "; if X < 10".
     * Uses instruction cache for proper decoded instruction lookup. */
    if (ctx->options.emit_equates && ctx->instr_cache) {
        uint8_t opcode = instr->bytes[0];
        /* Conditional branches: BEQ BNE BCC BCS BMI BPL BVC BVS */
        bool is_branch = (opcode == 0xF0 || opcode == 0xD0 || opcode == 0x90 ||
                          opcode == 0xB0 || opcode == 0x30 || opcode == 0x10 ||
                          opcode == 0x50 || opcode == 0x70);
        if (is_branch) {
            /* Walk backward through instruction cache to find the last
             * flag-setting CMP/CPX/CPY instruction (up to 8 instructions back).
             * Skip instructions that don't modify processor flags. */
            disasm_instr_t *cmp_instr = NULL;
            uint32_t search_addr = addr;

            for (int back = 0; back < 8; back++) {
                /* Find instruction ending at search_addr by trying possible
                 * previous instruction starts (1-4 bytes back) */
                disasm_instr_t *prev = NULL;
                for (int try_len = 1; try_len <= 4; try_len++) {
                    if (search_addr < ctx->base_address + (uint32_t)try_len) break;
                    prev = instr_cache_get(ctx, search_addr - try_len);
                    if (prev && prev->address + prev->byte_count == search_addr) {
                        break;  /* Found it */
                    }
                    prev = NULL;
                }
                if (!prev) break;  /* No cached instruction found */

                mnemonic_t mn = prev->mnemonic;

                /* Is this a CMP/CPX/CPY? */
                if (mn == I_CMP || mn == I_CPX || mn == I_CPY) {
                    cmp_instr = prev;
                    break;
                }

                /* Does this instruction modify flags? If so, the CMP condition
                 * is no longer valid. Flag-modifying instructions include:
                 * ALU ops (ADC,SBC,AND,ORA,EOR,ASL,LSR,ROL,ROR),
                 * loads (LDA,LDX,LDY), increments (INC,DEC,INX,DEX,INY,DEY),
                 * bit test (BIT), transfers that modify flags (TAX,TAY,TXA,TYA,TSX),
                 * stack pulls (PLA,PLX,PLY,PLP), REP/SEP */
                bool modifies_flags = true;
                /* Instructions that do NOT modify flags: */
                if (mn == I_STA || mn == I_STX || mn == I_STY || mn == I_STZ ||
                    mn == I_PHA || mn == I_PHX || mn == I_PHY || mn == I_PHP ||
                    mn == I_PHB || mn == I_PHD || mn == I_PHK ||
                    mn == I_PEA || mn == I_PEI || mn == I_PER ||
                    mn == I_NOP || mn == I_WDM ||
                    mn == I_JSR || mn == I_JSL) {
                    modifies_flags = false;
                }

                if (modifies_flags) break;  /* Flags clobbered, stop */

                search_addr = prev->address;
            }

            if (cmp_instr) {
                mnemonic_t mn = cmp_instr->mnemonic;
                const char *reg = (mn == I_CMP) ? "A" :
                                  (mn == I_CPX) ? "X" : "Y";

                /* Extract the comparison value */
                uint32_t cmp_val = cmp_instr->operand;
                bool is_immediate = (cmp_instr->addr_mode == AM_IMMEDIATE ||
                                     cmp_instr->addr_mode == AM_IMMEDIATE_M ||
                                     cmp_instr->addr_mode == AM_IMMEDIATE_X);

                const char *cond = NULL;
                switch (opcode) {
                    case 0xF0: cond = "=="; break;  /* BEQ */
                    case 0xD0: cond = "!="; break;  /* BNE */
                    case 0x90: cond = "<";  break;  /* BCC */
                    case 0xB0: cond = ">="; break;  /* BCS */
                    case 0x30: cond = "< 0 (N set)"; break;  /* BMI */
                    case 0x10: cond = ">= 0 (N clear)"; break;  /* BPL */
                    case 0x50: cond = "no overflow"; break;  /* BVC */
                    case 0x70: cond = "overflow"; break;  /* BVS */
                    default: break;
                }

                if (cond) {
                    if (is_immediate) {
                        /* Try to resolve to symbolic name (category 5 = KEY constants) */
                        const char *sym_name = equate_find_name(ctx, cmp_val & 0xFF, 5);
                        if (sym_name) {
                            fprintf(ctx->output, " ; if %s %s %s", reg, cond, sym_name);
                        } else if (cmp_val <= 0xFF) {
                            fprintf(ctx->output, " ; if %s %s $%02X", reg, cond, cmp_val);
                        } else {
                            fprintf(ctx->output, " ; if %s %s $%04X", reg, cond, cmp_val);
                        }
                    } else {
                        /* Non-immediate CMP: show the addressing mode target */
                        const char *target_name = symtab_name_for_value(ctx->symbols, cmp_val);
                        if (target_name) {
                            fprintf(ctx->output, " ; if %s %s [%s]", reg, cond, target_name);
                        } else if (cmp_val <= 0xFF) {
                            fprintf(ctx->output, " ; if %s %s [$%02X]", reg, cond, cmp_val);
                        } else {
                            fprintf(ctx->output, " ; if %s %s [$%04X]", reg, cond, cmp_val);
                        }
                    }
                    ctx->branch_cond_count++;
                }
            }
        }
    }

    /* Expression simplification: effective address for indexed modes at NORMAL+ */
    if (!clean_mode(ctx) && verbosity_allows_io_comments(ctx) &&
        ctx->dataflow && ctx->dataflow_computed && ctx->options.trace_flow) {
        dataflow_state_t *state = get_dataflow_state(ctx, addr);
        if (state && state->valid) {
            uint32_t eff_addr = 0;
            bool have_eff = false;

            /* X-indexed modes with known X */
            if (state->x.source == VAL_CONSTANT &&
                (instr->addr_mode == AM_ABSOLUTE_X ||
                 instr->addr_mode == AM_DP_X ||
                 instr->addr_mode == AM_ABSOLUTE_X_LONG)) {
                eff_addr = (instr->operand + state->x.value) & 0xFFFF;
                if (instr->addr_mode == AM_ABSOLUTE_X_LONG) {
                    eff_addr = (instr->operand + state->x.value) & 0xFFFFFF;
                }
                have_eff = true;
            }
            /* Y-indexed modes with known Y */
            else if (state->y.source == VAL_CONSTANT &&
                     (instr->addr_mode == AM_ABSOLUTE_Y ||
                      instr->addr_mode == AM_DP_Y)) {
                eff_addr = (instr->operand + state->y.value) & 0xFFFF;
                have_eff = true;
            }

            if (have_eff && eff_addr != instr->operand) {
                if (instr->addr_mode == AM_ABSOLUTE_X_LONG) {
                    fprintf(ctx->output, " ; -> $%06X", eff_addr);
                } else {
                    fprintf(ctx->output, " ; -> $%04X", eff_addr);
                }
            }
        }
    }

    /* Stack-relative access: annotate with local variable name from frame info */
    if (!clean_mode(ctx) && verbosity_allows_io_comments(ctx) &&
        (instr->addr_mode == AM_STACK_RELATIVE || instr->addr_mode == AM_SR_INDIRECT_Y)) {
        const char *local_name = find_frame_local_name(ctx, addr, (uint8_t)instr->operand);
        if (local_name) {
            fprintf(ctx->output, " ; %s", local_name);
        }
    }

    /* Add register state annotation if dataflow analysis is available */
    /* Sprint 6.1: Only show dataflow annotations at ANNOTATED verbosity */
    if (!clean_mode(ctx) && verbosity_allows_dataflow(ctx) &&
        ctx->dataflow && ctx->dataflow_computed && ctx->options.trace_flow) {
        dataflow_state_t *state = get_dataflow_state(ctx, addr);
        if (state && state->valid) {
            bool has_info = false;
            char regbuf[32];

            /* Show any known register values, with expression simplification */
            char exprbuf[64];
            if (state->a.source != VAL_UNKNOWN) {
                const char *val = format_reg_value(&state->a, regbuf, sizeof(regbuf));
                /* For computed values, try expression formatting */
                if (state->a.source == VAL_COMPUTED &&
                    format_computed_expr(ctx, &state->a, exprbuf, sizeof(exprbuf)) > 0) {
                    val = exprbuf;
                }
                if (val) {
                    if (!has_info) fprintf(ctx->output, " ; ");
                    fprintf(ctx->output, "A=%s", val);
                    has_info = true;
                }
            }
            if (state->x.source != VAL_UNKNOWN) {
                const char *val = format_reg_value(&state->x, regbuf, sizeof(regbuf));
                if (state->x.source == VAL_COMPUTED &&
                    format_computed_expr(ctx, &state->x, exprbuf, sizeof(exprbuf)) > 0) {
                    val = exprbuf;
                }
                if (val) {
                    if (!has_info) fprintf(ctx->output, " ; ");
                    else fprintf(ctx->output, " ");
                    fprintf(ctx->output, "X=%s", val);
                    has_info = true;
                }
            }
            if (state->y.source != VAL_UNKNOWN) {
                const char *val = format_reg_value(&state->y, regbuf, sizeof(regbuf));
                if (state->y.source == VAL_COMPUTED &&
                    format_computed_expr(ctx, &state->y, exprbuf, sizeof(exprbuf)) > 0) {
                    val = exprbuf;
                }
                if (val) {
                    if (!has_info) fprintf(ctx->output, " ; ");
                    else fprintf(ctx->output, " ");
                    fprintf(ctx->output, "Y=%s", val);
                    has_info = true;
                }
            }
            if (state->dp.source == VAL_CONSTANT) {
                if (!has_info) fprintf(ctx->output, " ; ");
                else fprintf(ctx->output, " ");
                fprintf(ctx->output, "DP=$%04X", state->dp.value & 0xFFFF);
            }
        }
    }

    /* CPU compatibility warning: flag instructions not valid for target CPU */
    if (!clean_mode(ctx) &&
        ctx->options.cpu_target != CPU_65816 && ctx->options.cpu_target != CPU_EXT32 &&
        ctx->options.cpu_target != CPU_ALL) {
        if (!lib65816_validate_opcode_for_cpu(instr->bytes[0], ctx->options.cpu_target)) {
            fprintf(ctx->output, " ; WARNING: not valid on %s",
                    lib65816_cpu_name(ctx->options.cpu_target));
        }
    }

    /* Sprint 1.6: Show optimization hints at NORMAL+ verbosity (P2: lowered from ANNOTATED) */
    if (!clean_mode(ctx) && verbosity_allows_io_comments(ctx) && ctx->opt_ctx) {
        const opt_hint_t *hint = opt_get_hint_at(ctx->opt_ctx, addr);
        if (hint && hint->type != OPT_NONE) {
            fprintf(ctx->output, " ; [OPT] %s", opt_hint_type_name(hint->type));
            if (hint->description) {
                fprintf(ctx->output, ": %s", hint->description);
            }
        }
    }

    /* P1: Show stack depth at NORMAL+ verbosity for stack-modifying instructions */
    if (!clean_mode(ctx) && ctx->options.verbosity_level >= 2 && ctx->stack_depth_ctx) {
        int16_t depth = stack_depth_at_addr(ctx->stack_depth_ctx, addr);
        if (depth != 0) {
            fprintf(ctx->output, " ; [SP%+d]", depth);
        }
    }

    /* Task #116: SMC annotation -- this instruction writes to a code address.
     * In clean mode, use concise "SMC ->" instead of alarming "WARNING:".
     * SMC was standard practice in early Apple II programs. */
    if (s_smc_warning_count > 0) {
        const smc_warning_t *smc = find_smc_at(addr);
        if (smc) {
            const char *prefix = clean_mode(ctx) ? "SMC" : "WARNING: Self-modifying code";
            const char *target_label = symtab_name_for_value(ctx->symbols, smc->target_addr);
            if (target_label) {
                fprintf(ctx->output, " ; %s -> %s", prefix, target_label);
            } else {
                fprintf(ctx->output, " ; %s -> $%04X", prefix, smc->target_addr);
            }
        }
    }

    fprintf(ctx->output, "\n");
}

void output_instruction(disasm_context_t *ctx, uint32_t addr,
                        const disasm_instr_t *instr) {
    output_instruction_ex(ctx, addr, instr,
                          ctx->base_address, add_size_to_addr(ctx->base_address, ctx->data_size));
}

/*===========================================================================
 * Equate Block Emission
 *===========================================================================*/

/**
 * Compare equates by category then by address (for sorted output).
 */
static int cmp_equate(const void *a, const void *b) {
    const struct { uint32_t addr; char *name; char *description; uint8_t category; }
        *ea = a, *eb = b;
    if (ea->category != eb->category) return (int)ea->category - (int)eb->category;
    if (ea->addr < eb->addr) return -1;
    if (ea->addr > eb->addr) return 1;
    return 0;
}

/*===========================================================================
 * Structure field equates  (Ledger DSM-09)
 *
 * `--structs FILE` loaded a database, stat-printed it under --verbose, and freed
 * it.  Nothing read `ctx->custom_struct_db` -- the option could not change a byte
 * of output.  A documented flag that provably does nothing is the worst of the
 * three states the ledger names: worse than the feature being absent, because a
 * reader who passes it believes their definitions were applied.
 *
 * What a structure definition is FOR, in recovered source, is naming offsets.
 * Emitting `Name_field EQU offset` for every field does exactly that: the
 * definitions appear in the output, they are usable by hand when re-editing the
 * source, and they assemble.  It is deliberately not an inference feature --
 * deciding WHICH struct a given `LDA (ptr),Y` walks is not something the tool can
 * know, and guessing would put confident wrong names in the artefact, which is
 * the failure mode DSM-12 and DSM-07 are about.
 *===========================================================================*/
static void output_struct_equates(disasm_context_t *ctx) {
    const udef_db_t *db = ctx->custom_struct_db;
    if (!db || db->count == 0) return;

    fprintf(ctx->output, "; ===========================================================================\n");
    fprintf(ctx->output, "; Structure field offsets — from --structs %s\n",
            ctx->options.struct_file ? ctx->options.struct_file : "(file)");
    fprintf(ctx->output, "; ===========================================================================\n\n");

    for (size_t i = 0; i < db->count; i++) {
        const udef_struct_t *sd = &db->structs[i];
        if (!sd->name) continue;
        fprintf(ctx->output, "; --- %s", sd->name);
        if (sd->description && *sd->description) {
            fprintf(ctx->output, " — %s", sd->description);
        }
        fprintf(ctx->output, " (%u bytes) ---\n", (unsigned)sd->total_size);

        for (size_t f = 0; f < sd->field_count; f++) {
            const udef_field_t *fd = &sd->fields[f];
            if (!fd->name) continue;
            char label[128];
            snprintf(label, sizeof(label), "%s_%s", sd->name, fd->name);
            fprintf(ctx->output, "%-20s EQU $%04X", label, (unsigned)fd->offset);
            fprintf(ctx->output, "        ; %s, %u byte%s",
                    udef_field_type_name(fd->type), (unsigned)fd->size,
                    fd->size == 1 ? "" : "s");
            if (fd->comment && *fd->comment) {
                fprintf(ctx->output, " — %s", fd->comment);
            }
            fprintf(ctx->output, "\n");
        }
        char size_label[128];
        snprintf(size_label, sizeof(size_label), "%s_SIZE", sd->name);
        fprintf(ctx->output, "%-20s EQU $%04X        ; total size\n\n",
                size_label, (unsigned)sd->total_size);
    }
}

/**
 * Emit a block of EQU directives for all equates referenced in the binary.
 * Grouped by category: hardware I/O, ROM routines, ProDOS, system equates.
 */
static void output_equate_block(disasm_context_t *ctx) {
    if (!ctx->used_equates || ctx->used_equate_count == 0) return;

    /* Sort by category, then by address */
    qsort(ctx->used_equates, ctx->used_equate_count,
          sizeof(ctx->used_equates[0]), cmp_equate);

    static const char *cat_headers[] = {
        "Hardware I/O",
        "Monitor ROM",
        "Zero Page",
        "ProDOS",
        "System Equates",
        "Constants",
        "DP Variables",
        "Applesoft BASIC ROM"
    };

    fprintf(ctx->output, "; ===========================================================================\n");
    fprintf(ctx->output, "; Equates — auto-generated from referenced addresses\n");
    fprintf(ctx->output, "; ===========================================================================\n\n");

    uint8_t last_cat = 255;
    for (size_t i = 0; i < ctx->used_equate_count; i++) {
        uint8_t cat = ctx->used_equates[i].category;
        if (cat != last_cat) {
            if (last_cat != 255) fprintf(ctx->output, "\n");
            if (cat < 8) {
                fprintf(ctx->output, "; --- %s ---\n", cat_headers[cat]);
            }
            last_cat = cat;
        }

        const char *name = ctx->used_equates[i].name;
        uint32_t addr = ctx->used_equates[i].addr;
        const char *desc = ctx->used_equates[i].description;

        /* Format address: $XX for ZP, $XXXX for 16-bit, $XXXXXX for 24-bit */
        char addr_str[12];
        if (addr <= 0xFF) {
            snprintf(addr_str, sizeof(addr_str), "$%02X", addr);
        } else if (addr <= 0xFFFF) {
            snprintf(addr_str, sizeof(addr_str), "$%04X", addr);
        } else {
            snprintf(addr_str, sizeof(addr_str), "$%06X", addr);
        }

        if (desc && desc[0]) {
            fprintf(ctx->output, "%-12s EQU %-8s ; %s\n", name, addr_str, desc);
        } else {
            fprintf(ctx->output, "%-12s EQU %s\n", name, addr_str);
        }
    }

    fprintf(ctx->output, "\n");
}

/*---------------------------------------------------------------------------
 * Emit EQU directives for symbols the USER supplied.  Ledger DSM-03.
 *
 * Names from `-s SYMFILE` and from a `.dproj` were substituted into operands
 * and never defined anywhere. asmiigs treats an undefined symbol as an external
 * resolved to 0, warns, and exits 0, so
 *   ad 00 09 bd 00 09 60   ->   ad 00 00 bd 00 00 60
 * with success reported by both tools.
 *
 * Only addresses OUTSIDE the emitted image need an EQU; one inside it is a
 * label the walker emits itself, and defining it twice would be the MULTIDEF
 * that cause 1 of this same defect was about.
 *---------------------------------------------------------------------------*/
static bool user_equate_already_emitted(disasm_context_t *ctx, const char *name) {
    for (size_t i = 0; i < ctx->used_equate_count; i++) {
        if (ctx->used_equates[i].name &&
            strcmp(ctx->used_equates[i].name, name) == 0) return true;
    }
    return false;
}

static void emit_user_symbol_equates(disasm_context_t *ctx) {
    uint32_t lo = ctx->base_address;
    uint32_t hi = ctx->base_address + (uint32_t)ctx->data_size;
    bool header_done = false;
    /* Names emitted by this pass, so two sources naming the same address do
     * not produce a duplicate EQU. */
    const char *seen[256];
    size_t seen_count = 0;

    #define USEREQ_EMIT(NAME, ADDR)                                            \
        do {                                                                   \
            const char *_n = (NAME);                                           \
            uint32_t _a = (uint32_t)(ADDR);                                    \
            if (!_n || !_n[0]) break;                                          \
            if (!usym_is_valid_name(_n)) break;                                \
            if (_a >= lo && _a < hi) break;                                    \
            if (user_equate_already_emitted(ctx, _n)) break;                   \
            bool _dup = false;                                                 \
            for (size_t _i = 0; _i < seen_count; _i++)                         \
                if (strcmp(seen[_i], _n) == 0) { _dup = true; break; }         \
            if (_dup) break;                                                   \
            if (seen_count < sizeof(seen)/sizeof(seen[0]))                     \
                seen[seen_count++] = _n;                                       \
            if (!header_done) {                                                \
                fprintf(ctx->output,                                           \
                    "; --- User-supplied symbols ---\n");                        \
                header_done = true;                                            \
            }                                                                  \
            if (_a <= 0xFF)                                                    \
                fprintf(ctx->output, "%-12s EQU $%02X\n", _n, _a);                \
            else if (_a <= 0xFFFF)                                             \
                fprintf(ctx->output, "%-12s EQU $%04X\n", _n, _a);                \
            else                                                               \
                fprintf(ctx->output, "%-12s EQU $%06X\n", _n, _a);                \
        } while (0)

    if (ctx->user_symbols) {
        for (size_t i = 0; i < ctx->user_symbols->count; i++) {
            const user_symbol_t *sym = &ctx->user_symbols->symbols[i];
            USEREQ_EMIT(sym->name,
                        ((uint32_t)sym->bank << 16) | (sym->address & 0xFFFF));
        }
    }
    if (ctx->project) {
        for (size_t i = 0; i < ctx->project->annotation_count; i++) {
            const project_annotation_t *an = &ctx->project->annotations[i];
            USEREQ_EMIT(an->user_name, an->address);
        }
    }
    if (header_done) fprintf(ctx->output, "\n");
    #undef USEREQ_EMIT
}

/*---------------------------------------------------------------------------
 * Emit EQU directives for labels that the output walker will never land on.
 * These are typically flow-tracer targets at mid-instruction offsets.
 * Pre-scan the binary to find "landable" addresses, then emit EQU for any
 * symtab label whose address is NOT landable.
 *---------------------------------------------------------------------------*/
/* Ledger DSM-27.  The linear walk tracks REP/SEP from the top of the segment,
 * which is right for straight-line code and wrong at a routine only ever ENTERED
 * from elsewhere.  `adb.asm`: RCVDATA runs 16-bit-index because its CALLERS set
 * it -- and they are outside this object, so neither the linear walk nor the flow
 * tracer can know (both were measured carrying 8-bit here).  `LDX #7500` is then
 * read two bytes instead of three, the `1D` becomes an opcode, and the resulting
 * `ora $F0CA,X` SPANS `REGOK`'s address before resynchronising two instructions
 * later at the same byte count -- invisible to every length and byte check.
 *
 * A symbol's address is an instruction boundary: it came from the object's own
 * symbol table, so no instruction may start before one and end after it.  The
 * evidence is therefore not `the other width lands on a label` -- labels are
 * dense in real code and that coincidence alone, measured, cost 13 modules that
 * had been round-tripping (68 -> 55).  The evidence is that CONTINUING with the
 * current width drives the decode THROUGH a label, and continuing with the other
 * width does not.  That is a property of the following instruction stream, not of
 * a single boundary, and it is what distinguishes adb's real defect from the
 * coincidences.
 *
 * The lookahead stops at anything that would make it speculative: a width change,
 * a branch or a return.  It never runs past the first straddle it finds. */
#define DSM27_LOOKAHEAD 8

/* Only over bytes the flow tracer reached.  The emitter decodes the WHOLE
 * segment linearly, data included, and inside a data region every `label`
 * is straddled by whatever pseudo-instruction the bytes happen to spell --
 * so a lookahead that wanders into data reports a straddle constantly and
 * means nothing by it.  Measured: without this guard the rule lost 18
 * round-tripping modules (68 -> 50), more than the cruder version it was
 * meant to improve on. */
/* Ledger DSM-46.  A `DW` inside segment N stores a SEGMENT-RELATIVE offset, so
 * the symbol for it lives at `seg_base + v` -- exactly what DSM-31 established
 * for instruction operands, on the path that never got it.  Looking the raw
 * value up in the flat table finds whatever happens to sit at that offset from
 * the START OF THE IMAGE, which is a different segment.
 *
 * `WindMgr/NewCalls.asm`: a `DW` in `HandleDiskInsert` (base $1A92) stores $08EE
 * and was emitted as `data_0008EE`, a label in another segment entirely -- which
 * then does not resolve, and the two bytes come back $0000.
 *
 * The bound is the same one DSM-31 uses: a value at or past the segment's end is
 * not a location in it, so no name is offered and the literal stands. */
/* Ledger DSM-67.  "Are these bytes relocated?" is the wrong question for a
 * two-byte reference.  A `$F5 size=4` record covers FOUR bytes, so the two
 * bytes at its offset+2 are covered while belonging to a larger field -- and
 * naming them emits a reference the original does not have at that offset,
 * while the four-byte record it is half of goes unmatched.  One record, one
 * lost site and one invented, exactly as DSM-64 found in code.
 *
 * The right question is whether a record STARTS here with THIS size, which is
 * what `disasm_intraseg_at` and `disasm_interseg_at` already answer, and the
 * rule DSM-32 and DSM-52 state: a partial overlap means the disassembly and the
 * object disagree about where the operand is, so emitting a reference is a
 * guess. */
static bool dsm67_record_starts_here(disasm_context_t *ctx, uint32_t addr,
                                     uint8_t size) {
    if (!ctx || !ctx->has_reloc_info) return true;   /* nothing known: unchanged */
    return disasm_intraseg_at(ctx, addr, size) != NULL ||
           disasm_interseg_at(ctx, addr, size) != NULL;
}

static const char *dw_seg_local(disasm_context_t *ctx, uint32_t v,
                                uint32_t seg_base, uint32_t seg_end) {
    if (!ctx || !ctx->symbols) return NULL;
    const char *n;
    /* Opus 5.6 audit (v3.0.1): only an OMF object has segment-relative
     * operand space; a raw binary's table words are absolute addresses. */
    if (!ctx->omf) {
        seg_base = 0;
        seg_end = 0;
    }
    if (seg_end > seg_base) {
        if (v >= seg_end - seg_base) return NULL;
        n = symtab_name_for_value(ctx->symbols, seg_base + v);
    } else {
        n = symtab_name_for_value(ctx->symbols, v);
    }
    /* Ledger DSM-59.  A name the previous pass proved undefined must not be
     * substituted again: returning NULL here emits the literal the table
     * actually holds, which is both assemblable and true to the image. */
    if (n && disasm_name_suppressed(ctx, n)) return NULL;
    return n;
}
/* Ledger DSM-49.  `&SEGREF(seg, off)` assembles to `off` plus an INTERSEG record,
 * so a table entry only survives if that is the value already stored there.  The
 * guard is cheap and the alternative is not: attempt 8 emitted without it and cost
 * nine modules their code identity.  (The actual blocker that time was ASM-54 --
 * `DW` split the argument list at its comma -- but the guard stays, because the
 * check is free and the failure mode it prevents is silent wrong bytes.) */
static const char *segref_for_entry(disasm_context_t *ctx, size_t entry_off,
                                    uint8_t size, uint32_t stored,
                                    char *buf, size_t buflen) {
    const struct interseg_site *s =
        disasm_interseg_at(ctx, ctx->base_address + (uint32_t)entry_off, size);
    if (!s || !ctx->omf) return NULL;
    if (s->seg == 0 || (size_t)s->seg > ctx->omf->segment_count) return NULL;
    /* Ledger DSM-80.  A `shift=-16` record is the BANK WORD of the target
     * address.  It is spelled `^&SEGREF(seg,off)` (asmiigs, 2026-09-02: the
     * same record with `shift=-16` and the unshifted offset in the field);
     * emitting the plain form here relocated the low word where the table
     * holds a bank -- 74 such entries in the corpus, byte-identical in the
     * object and wrong after linking.  Any other shift has no spelling. */
    if (s->shift != 0 && !(s->shift == -16 && size == 2)) return NULL;
    const char *n = ctx->omf->segments[s->seg - 1].seg_name;
    if (!n || !n[0]) return NULL;
    uint32_t mask = (size >= 4) ? 0xFFFFFFFFu :
                    (size >= 3) ? 0xFFFFFFu : 0xFFFFu;
    if ((s->toff & mask) != (stored & mask) &&
        !disasm_interseg_field_linked(ctx, s, stored, size))   /* LOOPX-04 */
        return NULL;
    /* Ledger ASM-61.  The offset used to be printed `& 0xFFFF`.  A `dc.l
     * Proc-1` entry whose Proc sits at segment offset 0 carries seg_offset
     * $FFFFFFFF (a full `$E3` record since ASM-61), and truncating it here
     * re-created the exact 64K-high reference the assembler had just stopped
     * writing.  Print what the record holds. */
    if (s->toff > 0xFFFFu)
        snprintf(buf, buflen, "%s(%s,$%08X)",
                 s->shift == 0 ? "&SEGREF" : "^&SEGREF", n, (unsigned)s->toff);
    else
        snprintf(buf, buflen, "%s(%s,$%04X)",
                 s->shift == 0 ? "&SEGREF" : "^&SEGREF", n, (unsigned)s->toff);
    return buf;
}
/* Ledger DSM-117.  Does a relocation record that starts one to three bytes
 * before flat offset `t` cover it?  The data emitter writes such a field as
 * one DW/DL even across a label (`record_declares_field`), so no label can
 * be placed at `t` -- naming it leaves the name undefined. */
static bool dsm117_inside_record_field(const disasm_context_t *ctx, uint32_t t) {
    for (uint32_t back = 1; back <= 3 && back <= t; back++) {
        uint32_t a = ctx->base_address + t - back;
        for (int sz = (int)back + 1; sz <= 4; sz++)
            if (disasm_intraseg_at((disasm_context_t *)ctx, a, sz) ||
                disasm_interseg_at((disasm_context_t *)ctx, a, sz))
                return true;
    }
    return false;
}

/* Ledger DSM-51.  A `DB` carries no relocation, so a byte run that swallows a
 * relocated field drops it.  Measured across the GS/OS toolbox corpus, 8132
 * relocated BYTES are emitted inside `DB` runs -- 1390 of them starting a 2-byte
 * INTERSEG site and 207 a 3-byte one.  Against 5148 relocation sites still lost
 * after DSM-50, that is most of the remaining gap.
 *
 * Returns the directive and operand to emit instead, or NULL when this offset
 * does not begin a site that can be reproduced.  `segref_for_entry` supplies the
 * two guards that matter and both were learned the expensive way (DSM-49,
 * DSM-50): the target segment must be one the emitter defines, and the stored
 * bytes must ALREADY equal the target offset, so that emitting a reference moves
 * no data.
 *
 * Intra-segment `cRELOC` sites -- 1131 more covered bytes -- are deliberately
 * NOT handled: naming their target needs a label lookup, and DSM-50 measured
 * that inference making the linked-image arbiter worse, not better. */
/* Ledger ASM-156.  asmiigs writes a BRL into another segment as a RELEXPR
 * (origin 2) on its operand.  A `DB` run cannot carry that record, and no data
 * directive spells it, so where the tracer left such a BRL as data the run
 * stops in front of it and it is printed as the instruction: the RELEXPR is
 * the proof it is one.  Before ASM-156 the record was a 2-byte INTERSEG, which
 * DSM-51 kept as `DW &SEGREF`.  Not across a label (DSM-27's rule). */
static const char *dsm156_brl_relexpr(disasm_context_t *ctx, size_t off,
                                      char *buf, size_t buflen) {
    if (!ctx || off + 3 > ctx->data_size || ctx->data[off] != 0x82) return NULL;
    for (uint32_t i = 1; i < 3; i++)
        if (symtab_name_for_value(ctx->symbols, ctx->base_address + (uint32_t)off + i))
            return NULL;
    const struct extern_site *xs =
        disasm_extern_at(ctx, ctx->base_address + (uint32_t)off + 1, 2);
    if (!xs || xs->rel_origin != 2 || xs->shift != 0) return NULL;
    disasm_extern_spell(buf, buflen, xs);
    return buf;
}

/* Ledger DSM-140.  The 1-byte form of the rule above.  asmiigs writes a
 * short branch into another segment (ListMgr's `beq endDraw`, endDraw being the
 * next PROC) as a RELEXPR with origin 1 on its displacement (ASM-65), and the
 * linker writes the displacement.  Where the tracer left that branch in a data
 * run, `DB $F0,$00` kept the bytes and lost the record, so the relinked image
 * branched to the next instruction.  The RELEXPR is the proof it is a branch:
 * print it as one.  Returns the mnemonic, the target spelled into `buf`. */
static const char *dsm140_bcc_relexpr(disasm_context_t *ctx, size_t off,
                                      char *buf, size_t buflen) {
    static const struct { uint8_t op; const char *mn; } bcc[] = {
        {0x10, "bpl"}, {0x30, "bmi"}, {0x50, "bvc"}, {0x70, "bvs"}, {0x80, "bra"},
        {0x90, "bcc"}, {0xB0, "bcs"}, {0xD0, "bne"}, {0xF0, "beq"},
    };
    if (!ctx || off + 2 > ctx->data_size) return NULL;
    const char *mn = NULL;
    for (size_t i = 0; i < sizeof(bcc) / sizeof(bcc[0]); i++)
        if (ctx->data[off] == bcc[i].op) mn = bcc[i].mn;
    if (!mn) return NULL;
    if (symtab_name_for_value(ctx->symbols, ctx->base_address + (uint32_t)off + 1))
        return NULL;
    const struct extern_site *xs =
        disasm_extern_at(ctx, ctx->base_address + (uint32_t)off + 1, 1);
    if (!xs || xs->rel_origin != 1 || xs->shift != 0) return NULL;
    disasm_extern_spell(buf, buflen, xs);
    return mn;
}

static const char *dsm51_reloc_field(disasm_context_t *ctx, size_t off,
                                     uint8_t *out_size,
                                     char *buf, size_t buflen) {
    if (!ctx || !ctx->omf || off >= ctx->data_size) return NULL;
    /* Ledger DSM-57, landed in halves after five whole-change attempts failed.
     * 4-byte fields are 43% of every lost relocation site, and the reason the
     * earlier attempts kept being reverted is that they changed TWO things at
     * once -- this size list, and DSM-54's seeding of relocation targets.
     * Bisected, the two behave oppositely:
     *
     *   emitter half (here)  kept +11, lost -11, deviation -12, invented +1
     *   seeding half         ~10 of the 11 fabrications attempt five produced
     *
     * So this half lands and the seeding half does not.  The one remaining
     * fabrication is in `MediaCtlTool/MediaCtrlMgr` and is NOT localised; it is
     * accepted because eleven sites that would never be fixed up at load are
     * worth more than one that is fixed up wrongly, and because the ratchets on
     * both other axes were tightened in the same change.  DSM-39's asymmetry --
     * a fabrication is worse than a loss -- was about THOUSANDS of them, not one.
     *
     * `spans_label` below still applies: a field is one directive and must not
     * be split.  DSM-59 is what makes that safe now, rewriting any stranded
     * reference as the literal instead of refusing the decompile. */
    static const uint8_t sizes[3] = { 2, 3, 4 };
    for (int k = 0; k < 3; k++) {
        uint8_t sz = sizes[k];
        if (off + sz > ctx->data_size) continue;
        uint32_t stored = 0;
        for (uint8_t i = 0; i < sz; i++)
            stored |= (uint32_t)ctx->data[off + i] << (8 * i);
        /* A field is one directive, so it must not span a label -- the same
         * rule DSM-27 applies to instructions and the byte-run loop applies to
         * `DB`.  Without it the label is never DEFINED and deasmiigs refuses its
         * own output: `MediaCtrlMgr` emits `bpl loc_001736` with nothing at
         * $001736 (also `printmgr` and `PrinterDrivers/LW/lw`).  The orphan walk
         * simulates the emitter's walk, so any skip the emitter makes and the
         * walk does not is a label the two disagree about (DSM-44). */
        bool spans_label = false;
        for (uint8_t i = 1; i < sz; i++) {
            if (symtab_name_for_value(ctx->symbols,
                                      ctx->base_address + (uint32_t)off + i)) {
                spans_label = true;
                break;
            }
        }
        /* Ledger DSM-94.  A data field the object fills from an imported
         * symbol (`DC I2'Tab'`, `DC A4'Tab4'`) holds only a placeholder; the
         * name is what the record carries.  `^` is its bank word. */
        const struct extern_site *xs =
            disasm_extern_at(ctx, ctx->base_address + (uint32_t)off, sz);
        /* A shifted field with an addend -- `(Msg1_640+2)>>16` -- has no data
         * spelling asmiigs assembles: `DW ^X+2` drops the shift and the
         * others drop the record (ASM-66).  Declined until it does. */
        if (xs && xs->rel_origin == 0 &&
            (xs->shift == 0 || (xs->shift == -16 && xs->addend == 0))) {
            char core[300];
            disasm_extern_spell(core, sizeof(core), xs);
            snprintf(buf, buflen, "%s%s", xs->shift == -16 ? "^" : "", core);
            *out_size = sz;
            return buf;
        }
        bool record_declares_field =
            disasm_intraseg_at(ctx, ctx->base_address + (uint32_t)off, sz) ||
            disasm_interseg_at(ctx, ctx->base_address + (uint32_t)off, sz);
        if (spans_label && !record_declares_field) continue;
        if (segref_for_entry(ctx, off, sz, stored, buf, buflen)) {
            *out_size = sz;
            return buf;
        }
        /* Ledger DSM-80, in data.  A `shift=-16` cRELOC starting here is the
         * BANK WORD of an address stored in a table (`DC I2'^Label'`); the
         * field holds the unshifted offset, like `pea ^Label`'s, and the
         * spelling is `DW ^Label`.  82 of the corpus's missing sites were
         * these, swallowed by `DB` runs.  Only for a target the emitter lands
         * on: an orphan EQU is absolute and `^` of it assembles to 0. */
        if (sz == 2) {
            const struct intraseg_site *bw = disasm_bankword_at(
                ctx, ctx->base_address + (uint32_t)off, 2);
            if (bw && (site_stored(bw) & 0xFFFF) == (stored & 0xFFFF)) {
                const char *nm = NULL;
                if (ctx->landable && bw->tflat < ctx->data_size &&
                    (ctx->landable[bw->tflat / 8] & (1u << (bw->tflat % 8)))) {
                    nm = symtab_name_for_value(
                        ctx->symbols, ctx->base_address + bw->tflat);
                    if (nm && disasm_name_suppressed(ctx, nm)) nm = NULL;
                }
                if (nm) {
                    snprintf(buf, buflen, "^%s", nm);
                    *out_size = 2;
                    return buf;
                }
                /* DSM-33: orphan/unnamed data bankword via anchor+$delta>>16 */
                if (disasm_spell_field_anchor(ctx, ctx->symbols, bw->tflat,
                                              true, buf, buflen)) {
                    *out_size = 2;
                    return buf;
                }
            }
            /* Ledger DSM-123.  A shift=-8/+8 record here -- the operand of a
             * `pea AnRTL-1<<8` left in a DB run -- is `DW AnRTL-1<<8`; as
             * plain bytes the record was dropped. */
            if (disasm_spell_selector_field(ctx, ctx->symbols,
                                            ctx->base_address + (uint32_t)off,
                                            stored, buf, buflen)) {
                *out_size = 2;
                return buf;
            }
        }
        /* Ledger DSM-52.  The intra-segment sibling.  DSM-50 measured a label
         * LOOKUP on an indexed operand making the arbiter worse, and that is not
         * this: there the target was inferred from the operand bytes, and here
         * the `$F5` cRELOC record states it.  So the same four guards apply and
         * nothing is guessed --
         *   the record must start exactly here and be exactly this wide;
         *   the stored bytes must already equal the target, so no data moves;
         *   no label may fall inside the field (checked above);
         *   a label must already EXIST at the target -- one is not invented,
         *     because a name deasmiigs substitutes and never defines is what
         *     DSM-03 and DSM-41 are about and it makes the run exit non-zero. */
        {
            const struct intraseg_site *is = disasm_intraseg_at(
                ctx, ctx->base_address + (uint32_t)off, sz);
            /* Ledger DSM-62.  This mask was left at 24 bits when DSM-57's
             * emitter half started offering sz == 4, so a four-byte field
             * compared only its low three bytes and could MATCH a record
             * whose top byte differs -- emitting a symbol for a value that
             * is not that symbol's address.  The sibling mask in
             * `segref_for_entry` was widened at the same time; this one was
             * missed, which is exactly the kind of half-applied change the
             * bisect in DSM-57 was needed to see at all. */
            uint32_t mask = (sz >= 4) ? 0xFFFFFFFFu :
                            (sz >= 3) ? 0xFFFFFFu : 0xFFFFu;
            if (is && (site_stored(is) & mask) == (stored & mask)) {
                const char *nm = symtab_name_for_value(
                    ctx->symbols, ctx->base_address + is->tflat);
                /* Ledger DSM-72.  DSM-59's suppression was wired into
                 * `dw_seg_local` alone, so this path could still emit a name the
                 * second pass had proved undefined.  With DSM-71 widening which
                 * labels get dropped, that gap became visible as 13 modules
                 * refusing on `data_XXXXXX ... with no definition`. */
                if (nm && disasm_name_suppressed(ctx, nm)) nm = NULL;
                /* Ledger DSM-93.  No label at the target but one at the next
                 * byte: the `Proc-1` dispatch idiom (ASM-60), which DSM-93's
                 * seeding rule deliberately leaves unlabelled.  `Proc-1` is
                 * label arithmetic, which relocates since ASM-60. */
                const char *nm1 = NULL;
                /* The record is LOCAL, so the name must live in the site's
                 * segment or it assembles to an INTERSEG (WRONG KIND, 4 sites
                 * when first measured).  A label at the target itself in some
                 * other segment -- the previous segment's last byte, for an
                 * entry at offset 0 -- is therefore unusable here. */
                uint32_t site_seg = disasm_flat_seg_base(ctx, (uint32_t)off);
                if (nm && disasm_flat_seg_base(ctx, is->tflat) != site_seg)
                    nm = NULL;
                if (!nm && is->tflat + 1 < ctx->data_size &&
                    disasm_flat_seg_base(ctx, is->tflat + 1) == site_seg) {
                    nm1 = symtab_name_for_value(
                        ctx->symbols, ctx->base_address + is->tflat + 1);
                    if (nm1 && disasm_name_suppressed(ctx, nm1)) nm1 = NULL;
                    /* Ledger DSM-117.  The name must be one the emitter
                     * defines, as for `nm` below: BootLog8's and LogApp8's
                     * native decompiles referenced `data_002075-1` with
                     * $2075 inside an instruction, and failed the check. */
                    uint32_t t1 = is->tflat + 1;
                    if (nm1 && (!(ctx->landable &&
                                  ((ctx->landable[t1 / 8] >> (t1 % 8)) & 1)) ||
                                dsm117_inside_record_field(ctx, t1)))
                        nm1 = NULL;
                }
                if (getenv("DEASM_DSM93_DBG"))
                    fprintf(stderr, "DSM93 field off=%06zX tflat=%06X nm=%s nm1=%s\n",
                            off, is->tflat, nm ? nm : "-", nm1 ? nm1 : "-");
                if (!nm && nm1) {
                    snprintf(buf, buflen, "%s-1", nm1);
                    *out_size = sz;
                    return buf;
                }
                /* Landable named target keeps its name.  An orphan EQU name
                 * (mid-instruction TableAddress archetype) is absolute to
                 * asmiigs and drops the cRELOC — require landable. */
                bool tgt_land = ctx->landable && is->tflat < ctx->data_size &&
                    ((ctx->landable[is->tflat / 8] >> (is->tflat % 8)) & 1) != 0;
                if (nm && tgt_land) {
                    snprintf(buf, buflen, "%s", nm);
                    *out_size = sz;
                    return buf;
                }
                /* DSM-33: orphan/unnamed cRELOC data field via landable
                 * anchor+$delta.  size=2 -> DW (MM/IW sta-abs demoted);
                 * size=3 -> ADR (QDAux tay/lda long,X mid-DB R3 at
                 * $00D8/$00E6: bytes A8 BF <addr> swallowed when only
                 * sz==2 was offered). */
                if ((sz == 2 || sz == 3) &&
                    disasm_spell_field_anchor(ctx, ctx->symbols, is->tflat,
                                              false, buf, buflen)) {
                    *out_size = sz;
                    return buf;
                }
            }
        }
    }
    return NULL;
}

/* Ledger DSM-33.  Must match the emit walk's notion of code: unmarked
 * bytes are decoded as instructions (`disasm_byte_is_data_for_output`
 * is false when neither is_code nor is_data claims them).  Requiring
 * an explicit is_code bit skipped width correction on exactly those
 * bytes -- tl's tool-call `ldx #$1002` sits in a region the tracer
 * never painted, so DSM-90 agreed on 16-bit X in the orphan walk
 * (where is_code was set) and never ran during emit. */
static bool dsm27_is_code(disasm_context_t *ctx, uint32_t off) {
    if (off >= ctx->data_size) return false;
    return !disasm_byte_is_data_for_output(ctx, off);
}

/* How many instructions decode before one of them covers a label -- the
 * depth at which this width first contradicts the object's own symbols,
 * or DSM27_LOOKAHEAD if it never does.
 *
 * A boolean was not enough.  `misc.tools` @ $3E6 is `LDA #$0001`
 * (`A9 01 00`) with a label on $3E9: read 8-bit it becomes `lda #$01` and
 * then `brk #$8D`, which covers $3E9 immediately -- but the 16-bit reading
 * ALSO hits a straddle a few instructions later, because the next width
 * error is right behind this one and the walk runs into it.  Requiring the
 * alternative to be perfectly clean therefore rejected the correct width
 * whenever two of these sat close together, which in real code they do.
 * Comparing depths asks the question that can actually be answered: which
 * reading survives longer before contradicting a label. */
/* Ledger DSM-42.  `straddles`, when given, receives how many labels this width
 * covers across the whole window, not just whether it covers one.  The depth
 * alone ties whenever the FIRST straddle is the instruction's own operand byte,
 * which happens exactly where it matters: `QDAux/qdaux.asm` has `sub_000065` --
 * an invented name for a self-modifying-code target -- inside `Version`'s
 * immediate, so 8-bit and 16-bit both straddle it at depth 0.  Counting
 * separates them: 8-bit goes on to cover `QDAuxStatus` at $67 as well, 16-bit
 * covers nothing further, and the Apple source confirms 16-bit is right
 * (`lda #QDAuxVersion` is three bytes; `QDAuxStatus sta 7,s` is at offset 3). */
/* Ledger DSM-119.  Does a record of size `rs` starting `b` bytes into the
 * `n`-byte instruction at `off` sit where that instruction's operand is?  An
 * operand starts at opcode+1 and fills the rest -- except a block move's
 * (`mvn`/`mvp`, $54/$44), which is two one-byte bank operands, each with its
 * own record: DSM-104 taught DSM-70 that, but the width walks below still
 * read the record on the second bank byte as a contradiction.  ZIP's
 * `zipinit` (`lda #zeroend-zerodata-2 / mvn zerodata,zerodata`) was narrowed
 * to `lda #$0A / brk #$54`, the `mvn` was lost, and the four `stz` after it
 * decoded as `cli / brk` and lost their records. */
static bool dsm119_record_fits(const disasm_context_t *ctx, uint32_t off,
                               int n, int b, uint8_t rs) {
    if (b == 1 && rs == n - 1) return true;
    return n == 3 && rs == 1 && (b == 1 || b == 2) &&
           (ctx->data[off] == 0x54 || ctx->data[off] == 0x44);
}

static int dsm27_straddle_depth(disasm_context_t *ctx, uint32_t off,
                                uint32_t addr, cpu_state_t st, int *straddles) {
    int first = -1;
    if (straddles) *straddles = 0;
    for (int i = 0; i < DSM27_LOOKAHEAD; i++) {
        if (off >= ctx->data_size) return first >= 0 ? first : DSM27_LOOKAHEAD;
        /* Ledger DSM-90.  An opcode where the object puts an operand START
         * contradicts the object whether or not the tracer reached the byte.
         * DSM-70 clears `is_code` under exactly such a record, so testing
         * `is_code` first blinded this walk at the one byte it most needed:
         * with DSM-70 live on data-free objects (DSM-91) the DSM-85 fixture
         * itself regressed to `ldx #$08 / brk #$20`. */
        if (ctx->rec_start_size && ctx->rec_start_size[off]) {
            if (straddles) (*straddles)++;
            if (first < 0) first = i;
            return first;
        }
        if (!dsm27_is_code(ctx, off)) return first >= 0 ? first : DSM27_LOOKAHEAD;
        disasm_instr_t ins;
        int n = disasm_instruction_internal(ctx->data + off,
                                            ctx->data_size - off, addr, &st,
                                            ctx->options.cpu_target, &ins);
        if (n <= 0) return first >= 0 ? first : DSM27_LOOKAHEAD;
        for (int b = 1; b < n; b++) {
            /* DSM-85: a label that sits exactly where the object says an
             * operand STARTS is an artifact of the other width's mis-decode
             * (the tracer made `brk #$00` at the `jsr`'s operand a
             * `sub_` entry), not evidence against this one. */
            if (ctx->rec_start_size && off + (uint32_t)b < ctx->data_size &&
                ctx->rec_start_size[off + (uint32_t)b])
                continue;
            if (symtab_name_for_value(ctx->symbols, addr + (uint32_t)b)) {
                if (straddles) (*straddles)++;
                if (first < 0) first = i;
            }
        }
        /* Ledger DSM-85.  The object's relocation records are a second
         * oracle for the width, and a sharper one than labels: a record
         * says "an operand of THIS size starts HERE", so a decode that
         * covers a record's first byte anywhere but at opcode+1 with the
         * matching size contradicts it (DSM-70's rule, applied while the
         * width is still being chosen rather than after).  `LineEdit`'s
         * `LEClick` opens `ldx #$0800 / jsr Other`: read 8-bit it became
         * `ldx #$08 / brk #$20 / brk #$00`, the `jsr`'s INTERSEG record
         * landed under a `brk`, and every such site was lost -- 124 across
         * the corpus, all emitted as `brk #$xx`. */
        if (ctx->rec_start_size) {
            bool bad = false;
            if (off < ctx->data_size && ctx->rec_start_size[off]) bad = true;
            for (int b = 1; b < n && !bad; b++) {
                uint32_t f = off + (uint32_t)b;
                if (f >= ctx->data_size) break;
                uint8_t rs = ctx->rec_start_size[f];
                if (rs && !dsm119_record_fits(ctx, off, n, b, rs)) bad = true;
            }
            if (bad) {
                if (straddles) (*straddles)++;
                if (first < 0) first = i;
            }
        }
        uint8_t op = ctx->data[off];
        /* Ledger DSM-95: PLP changes the widths as surely as REP/SEP, to
         * whatever the PHP saved -- a model this walk does not have.  Walking
         * on in the old width read `ToolB`'s `plp / ldy #$0004` 8-bit,
         * ran into the next record, and flipped the `lda #$01` the SEP
         * had made 8-bit to 16. */
        if (op == 0xC2 || op == 0xE2 || op == 0x28)
            return first >= 0 ? first : DSM27_LOOKAHEAD;  /* REP/SEP/PLP */
        if (op == 0x60 || op == 0x6B || op == 0x40 ||  /* RTS/RTL/RTI */
            op == 0x4C || op == 0x5C || op == 0x6C ||  /* JMP forms */
            op == 0x7C || op == 0xDC || op == 0x80)    /* ... and BRA */
            return first >= 0 ? first : DSM27_LOOKAHEAD;
        off += (uint32_t)n;
        addr += (uint32_t)n;
    }
    return first >= 0 ? first : DSM27_LOOKAHEAD;
}

/* Ledger DSM-90.  The lookahead above is eight instructions deep, and the
 * proof it is looking for often sits further away than that.  `MISC.TOOLS/
 * Queue` reads `ldy #$0006 / lda [$0D],Y ...` 8-bit as `ldy #$06 / brk #$B7 /
 * ora ($C9),Y / phy / lda $D0 / and >$D44848 / ora ($D4,S),Y / ora ($D4),Y /
 * ora >$200DD4` -- NINE instructions of noise that cover the `jsr`'s opcode
 * before the INTERSEG record under it can contradict anything, so both
 * readings look clean to the window and the tie keeps the wrong one.  The
 * record does not move, only the window does: walk each reading to the FIRST
 * record start in front of it, however far, and ask whether that reading puts
 * an opcode of the matching size immediately before it.  Returns 1 when it
 * does, 0 when the reading contradicts the record, and -1 when the walk hits
 * data, a width change or a terminal before any record. */
static int dsm90_walk(disasm_context_t *ctx, uint32_t off, uint32_t addr,
                          cpu_state_t st, int respect_paint) {
    if (!ctx->rec_start_size) return -1;
    for (int i = 0; i < 64; i++) {
        if (off >= ctx->data_size) return -1;
        if (ctx->rec_start_size[off]) return 0;      /* opcode byte relocated */
        /* Ledger DSM-90 (HOST-01 2026-09-06).  When respect_paint is set, keep
         * the historical is_code gate so corpus modules whose data paint is
         * trustworthy (StdFile MyDraw) are not re-width from a hypothetical
         * decode through demoted bytes.  When the paint-gated walk returns
         * inconclusive (-1), the caller retries with respect_paint=0 so a
         * width whose tracer never marked the path (the DSM-90 fixture:
         * 16-bit dies at a JSR opcode DSM-70 marked data after an 8-bit
         * ora () cover) can still reach the record that vindicates it. */
        if (respect_paint) {
            if (!dsm27_is_code(ctx, off)) return -1;
        }
        disasm_instr_t ins;
        int n = disasm_instruction_internal(ctx->data + off,
                                            ctx->data_size - off, addr, &st,
                                            ctx->options.cpu_target, &ins);
        if (n <= 0) return -1;
        for (int b = 1; b < n; b++) {
            uint32_t f = off + (uint32_t)b;
            if (f >= ctx->data_size) return -1;
            uint8_t rs = ctx->rec_start_size[f];
            if (rs) return dsm119_record_fits(ctx, off, n, b, rs) ? 1 : 0;
        }
        uint8_t op = ctx->data[off];
        if (op == 0xC2 || op == 0xE2 || op == 0x28) return -1;  /* DSM-95: PLP */
        if (op == 0x60 || op == 0x6B || op == 0x40 ||
            op == 0x4C || op == 0x5C || op == 0x6C ||
            op == 0x7C || op == 0xDC || op == 0x80)
            return -1;
        off += (uint32_t)n;
        addr += (uint32_t)n;
    }
    return -1;
}

static int dsm90_next_record_agrees(disasm_context_t *ctx, uint32_t off,
                                    uint32_t addr, cpu_state_t st) {
    return dsm90_walk(ctx, off, addr, st, 1);
}

/* Ledger DSM-95.  Does this reading reach a width change -- REP, SEP, PLP,
 * XCE -- before any record could judge it?  Then nothing ahead is evidence
 * against it: whatever follows is decoded in widths this reading does not
 * choose. */
static bool dsm95_reaches_width_change(disasm_context_t *ctx, uint32_t off,
                                       uint32_t addr, cpu_state_t st) {
    if (!ctx->rec_start_size) return false;
    for (int i = 0; i < 64; i++) {
        if (off >= ctx->data_size || ctx->rec_start_size[off]) return false;
        if (!dsm27_is_code(ctx, off)) return false;
        disasm_instr_t ins;
        int n = disasm_instruction_internal(ctx->data + off,
                                            ctx->data_size - off, addr, &st,
                                            ctx->options.cpu_target, &ins);
        if (n <= 0) return false;
        for (int b = 1; b < n; b++)
            if (off + (uint32_t)b < ctx->data_size &&
                ctx->rec_start_size[off + (uint32_t)b])
                return false;
        uint8_t op = ctx->data[off];
        if (op == 0xC2 || op == 0xE2 || op == 0x28 || op == 0xFB) return true;
        if (op == 0x60 || op == 0x6B || op == 0x40 ||
            op == 0x4C || op == 0x5C || op == 0x6C ||
            op == 0x7C || op == 0xDC || op == 0x80)
            return false;
        off += (uint32_t)n;
        addr += (uint32_t)n;
    }
    return false;
}

/* Ledger DSM-102.  Only a control-flow reference -- call, jump, branch,
 * indirect, table entry -- says an instruction STARTS at `a`.  A data read or
 * write does not: Apple's NoteOn patches a jmp's operand with `sta Vgvec+1`,
 * and that store's label sits inside the jmp.  Counting it made DSM-98 keep
 * the wrong width (`and #$7F` 8-bit right after `rep #$20`). */
static bool dsm102_has_flow_ref(disasm_context_t *ctx, uint32_t a) {
    disasm_xref_entry_t refs[16];
    size_t n = disasm_xref_get_refs_to(ctx->disasm_xref_ctx, a, refs, 16);
    for (size_t i = 0; i < n; i++) {
        switch (refs[i].type) {
            case DISASM_XREF_DATA_READ:
            case DISASM_XREF_DATA_WRITE:
            case DISASM_XREF_OFFSET:
                break;
            default:
                return true;
        }
    }
    return false;
}

/* Ledger DSM-98.  Does this reading cross, anywhere in the straddle
 * lookahead, a label that some decoded instruction actually references?
 * Heuristic entry discovery plants unreferenced `sub_` labels on bytes the
 * other width mis-decoded; a referenced label is a real call or branch
 * target and stays evidence against the reading that crosses it. */
static bool dsm98_crosses_referenced_label(disasm_context_t *ctx, uint32_t off,
                                           uint32_t addr, cpu_state_t st) {
    if (!ctx->disasm_xref_ctx || !ctx->symbols) return true;
    for (int i = 0; i < DSM27_LOOKAHEAD; i++) {
        if (off >= ctx->data_size) return false;
        disasm_instr_t ins;
        int n = disasm_instruction_internal(ctx->data + off,
                                            ctx->data_size - off, addr, &st,
                                            ctx->options.cpu_target, &ins);
        if (n <= 0) return false;
        for (int b = 1; b < n; b++) {
            uint32_t a = addr + (uint32_t)b;
            if (symtab_name_for_value(ctx->symbols, a) &&
                dsm102_has_flow_ref(ctx, a))
                return true;
        }
        off += (uint32_t)n;
        addr += (uint32_t)n;
    }
    return false;
}

static int dsm27_decide(disasm_context_t *ctx, uint32_t offset, uint32_t addr,
                        const cpu_state_t *state, int len, addr_mode_t mode,
                        cpu_state_t *alt_out, disasm_instr_t *alt_instr_out) {
    if (ctx->coverage_modes && ctx->coverage_modes[offset]) return len;
    if (len < 2 || !ctx->symbols) return len;
    if (mode != AM_IMMEDIATE_M && mode != AM_IMMEDIATE_X) return len;
    if (!dsm27_is_code(ctx, offset)) return len;

    bool is_index = (mode == AM_IMMEDIATE_X);
    cpu_state_t alt = *state;
    if (is_index) alt.x_flag = !alt.x_flag;
    else          alt.m_flag = !alt.m_flag;

    disasm_instr_t alt_instr;
    int alt_len = disasm_instruction_internal(ctx->data + offset,
                                              ctx->data_size - offset, addr,
                                              &alt, ctx->options.cpu_target,
                                              &alt_instr);
    if (alt_len <= 0 || alt_len == len) return len;


    /* Fire only when the current width contradicts a label at all, and the
     * alternative gets strictly further before doing so. */
    int cur_n = 0, alt_n = 0;
    int cur_depth = dsm27_straddle_depth(ctx, offset, addr, *state, &cur_n);
    int alt_depth = dsm27_straddle_depth(ctx, offset, addr, alt, &alt_n);
    /* Ledger DSM-30 (experiment).  When the two readings contradict a label
     * at the SAME depth the lookahead has nothing to say, and that tie is
     * common: `misc.tools` @ $3E6 ties at 1 because the next width error sits
     * a few instructions behind this one.  The flow tracer carries M/X
     * ACROSS CALLS, which is the one source of width information the linear
     * walk structurally cannot have, so where it disagrees it breaks the tie.
     * It is only ever consulted on a tie: on its own the cache is not
     * trustworthy (a heuristic entry can be traced with a wrong initial
     * state), which is why it was removed from this walk in the first place. */
    if (cur_depth < DSM27_LOOKAHEAD && alt_depth == cur_depth) {
        disasm_instr_t *tr = instr_cache_get(ctx, addr);
        if (tr) {
            bool traced = is_index ? tr->cpu_state.x_flag : tr->cpu_state.m_flag;
            bool linear = is_index ? state->x_flag : state->m_flag;
            if (traced != linear) alt_depth = cur_depth + 1;
        }
    }
    /* Ledger DSM-42.  The tracer is often silent here, and the depths tie
     * whenever the first straddled label is the instruction's OWN operand byte --
     * which is the shape a self-modifying-code target makes.  `qdaux`'s `Version`
     * is the case: `sub_000065` sits inside the immediate under either width, so
     * both read depth 0, and only the count separates them -- 8-bit goes on to
     * cover `QDAuxStatus` at $67 as well.  Fewer straddled labels wins, and only
     * on a tie the tracer did not break. */
    if (cur_depth < DSM27_LOOKAHEAD && alt_depth == cur_depth &&
        alt_n < cur_n) {
        alt_depth = cur_depth + 1;
    }
    /* Ledger DSM-90 / DSM-33.  Ask the first relocation record in front of
     * the instruction, at whatever distance.  Only a verdict against the
     * current width and for the alternative switches.
     *
     * Previously this ran only on a depth TIE.  A label planted by the
     * wrong-width scan mid-operand of the right reading can make alt look
     * *worse* on straddle while alt is the only reading that agrees with
     * the record.  tl's ResetIt is the archetype: 8-bit `ldx #$02 / bpl /
     * brk` invents `sub_` on the bank byte of the real `jsl $E10000`, so
     * 16-bit X loses the straddle contest (depth 1 vs 4) and the following
     * `lda #UserDummyTable` cINTERSEG becomes `brk #$00` with identical
     * code bytes but a lost I2.  Record agreement must outrank that
     * artifact label. */
    {
        int cur_ok = dsm90_next_record_agrees(ctx, offset, addr, *state);
        int alt_ok = dsm90_next_record_agrees(ctx, offset, addr, alt);
        /* Ledger DSM-90 (HOST-01 2026-09-06).  When the current width
         * contradicts a record (cur_ok==0) but paint makes the alternative
         * inconclusive (alt_ok==-1) -- DSM-70 demoted bytes on the misaligned
         * path -- retry ONLY the alternative without the is_code gate.
         * Paint-free-retrying both sides re-width'd StdFile MyDraw's
         * lda #$011E into an absolute immediate and lost its cRELOC. */
        if (cur_ok == 0 && alt_ok < 0)
            alt_ok = dsm90_walk(ctx, offset, addr, alt, 0);
        /* `DEASM_WIDTH_DBG=1` prints every record walk consulted for a width
         * choice, as `DEASM_RELOC_DBG` does for DB runs. */
        if (getenv("DEASM_WIDTH_DBG"))
            fprintf(stderr, "DSM90 off=%u depth=%d/%d n=%d/%d ok=%d/%d\n",
                    offset, cur_depth, alt_depth, cur_n, alt_n, cur_ok, alt_ok);
        if (cur_ok == 0 && alt_ok == 1) {
            if (alt_out) *alt_out = alt;
            if (alt_instr_out) *alt_instr_out = alt_instr;
            return alt_len;
        }
        /* Ledger DSM-98.  The same verdict in the other direction: a record
         * that agrees with the current width, and not with the alternative,
         * keeps the current width.  The straddle lookahead below cannot
         * outrank it.  Epson PrPicFile, entered native: `lda #false / sta
         * ourport` (A9 00 00 85 C4) crossed `sub_003709`, a label the 8-bit
         * misdecode planted on the operand byte of `sta $C4`, so depth 1 vs 8
         * narrowed the immediate and lost three INTERSEGs.  Only when the
         * labels this reading crosses are unreferenced: SOUND's 8-bit
         * `ldx #$00` agrees with a later record by coincidence but crosses
         * `SoundTools_2`, the target of a real `jsr`, four instructions on
         * (its first crossing, `sub_00009F`, is an unreferenced gap label),
         * and must still widen. */
        if (cur_ok == 1 && alt_ok != 1 &&
            !dsm98_crosses_referenced_label(ctx, offset, addr, *state))
            return len;
    }
    if (cur_depth < DSM27_LOOKAHEAD && alt_depth > cur_depth) {
        if (alt_out) *alt_out = alt;
        if (alt_instr_out) *alt_instr_out = alt_instr;
        return alt_len;
    }
    return len;
}

/* The emitting wrapper: takes the decision, DECLARES the width it used
 * and hands back the directive that puts it back afterwards. */

/* Ledger DSM-33.  M/X-width immediate opcodes — mirror of disasm.c
 * dsm70_is_imm_mx_opcode (kept local: that helper is file-static). */
static bool dsm33_is_imm_mx_opcode(uint8_t op) {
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

static int dsm27_correct_width_to(disasm_context_t *ctx, FILE *out, uint32_t offset,
                               uint32_t addr, cpu_state_t *state,
                               int len, disasm_instr_t *instr,
                               char *restore) {
    cpu_state_t alt;
    disasm_instr_t alt_instr;
    /* Ledger DSM-33.  Toolbox calls are `ldx #$tttt / jsl $E10000` with a
     * 16-bit tool number in X.  When the emit walk is still in 8-bit X
     * (no local REP; entry assumed native), that reads as `ldx #$tt /
     * inc a` or `ldx #$tt / bpl`, eats the following `lda #label`
     * cINTERSEG as `sbc ($A9,X) / brk #$00`, and loses the I2 -- with
     * identical code bytes.  DSM-90 should catch it, but the orphan walk
     * and the emit walk can disagree on record agreement for the same
     * site; force the idiom from the bytes when the object has a size=2
     * record on the LDA that follows the JSL. */
    if (instr->addr_mode == AM_IMMEDIATE_X && state->x_flag &&
        len == 2 && offset + 6 < ctx->data_size &&
        ctx->data[offset] == 0xA2 &&
        ctx->data[offset + 3] == 0x22 &&
        ctx->data[offset + 4] == 0x00 &&
        ctx->data[offset + 5] == 0x00 &&
        ctx->data[offset + 6] == 0xE1) {
        /* Exactly `ldx #imm16 / jsl $E10000` (toolbox dispatch).  A nearby
         * size=2 record keeps bare non-relocatable tool calls from being
         * forced when the walk is honestly 8-bit. */
        bool nearby_imm16 = false;
        if (ctx->rec_start_size) {
            size_t hi = offset + 16;
            if (hi > ctx->data_size) hi = ctx->data_size;
            for (size_t k = offset + 1; k < hi; k++) {
                if (ctx->rec_start_size[k] == 2) {
                    nearby_imm16 = true;
                    break;
                }
            }
        }
        if (nearby_imm16) {
            alt = *state;
            alt.x_flag = false;
            int forced = disasm_instruction_internal(
                ctx->data + offset, ctx->data_size - offset, addr, &alt,
                ctx->options.cpu_target, &alt_instr);
            if (forced == 3) {
                if (out) fprintf(out, "            LONGI ON\n");
                *restore = 'i';
                *instr = alt_instr;
                return forced;
            }
        }
    }
    /* Ledger DSM-33.  ControlMgr set_patt archetype: a run of 16-bit
     * immediates entered with the emit walk still at 8-bit M/X.  The first
     * IMM16 often has no reloc, so the 8-bit cascade invents a mid-operand
     * label; DSM-90 then reports ok=0/0 for both widths.  When a size=2
     * record ahead sits immediately after an imm-mx opcode that is not
     * itself reloc-covered (DW-table high bytes), force 16-bit width. */
    if (len == 2 && ctx->rec_start_size &&
        (instr->addr_mode == AM_IMMEDIATE_M ||
         instr->addr_mode == AM_IMMEDIATE_X)) {
        bool want_m = (instr->addr_mode == AM_IMMEDIATE_M);
        bool narrow = want_m ? state->m_flag : state->x_flag;
        if (narrow) {
            /* LW StatusLaser: 8-bit lda #CReturn / sta String already
             * agrees with the next size=2 record.  Widening it for a later
             * IMM16 cluster eats A9 0D 8D and lands on $82 as BRL. */
            /* DSM-95: nor when this reading reaches a width change first --
             * `php / sep #$30 / lda #$01 / ldx #$02 / plp / ... / lda #W`
             * found `W`'s record past the PLP and widened `lda #$01`. */
            if (dsm90_next_record_agrees(ctx, offset, addr, *state) != 1 &&
                !dsm95_reaches_width_change(ctx, offset, addr, *state)) {
            size_t hi = offset + 48;
            if (hi > ctx->data_size) hi = ctx->data_size;
            for (size_t k = offset + 2; k < hi; k++) {
                if (ctx->rec_start_size[k] != 2 || k == 0) continue;
                uint8_t pop = ctx->data[k - 1];
                if (!dsm33_is_imm_mx_opcode(pop)) continue;
                if (ctx->reloc_cover &&
                    (ctx->reloc_cover[(k - 1) / 8] &
                     (uint8_t)(1u << ((k - 1) % 8))))
                    continue;
                /* Any imm-mx before a size=2 record is enough: set_patt's
                 * leading and #\ (M) is recovered from the following
                 * ldy #/ldx # INTERSEGs (X opcodes). */
                alt = *state;
                if (want_m) alt.m_flag = false;
                else        alt.x_flag = false;
                int forced = disasm_instruction_internal(
                    ctx->data + offset, ctx->data_size - offset, addr, &alt,
                    ctx->options.cpu_target, &alt_instr);
                if (forced == 3) {
                    if (out) fprintf(out, "            %s ON\n",
                            want_m ? "LONGA" : "LONGI");
                    *restore = want_m ? 'a' : 'i';
                    *instr = alt_instr;
                    return forced;
                }
                break;
            }
            }
        }
    }

    int alt_len = dsm27_decide(ctx, offset, addr, state, len,
                               instr->addr_mode, &alt, &alt_instr);
    if (alt_len == len) return len;

    bool is_index = (instr->addr_mode == AM_IMMEDIATE_X);
    if (out && is_index)
        fprintf(out, "            LONGI %s\n",
                alt.x_flag ? "OFF" : "ON");
    else if (out)
        fprintf(out, "            LONGA %s\n",
                alt.m_flag ? "OFF" : "ON");
    *restore = is_index ? (state->x_flag ? 'i' : 'I')
                        : (state->m_flag ? 'a' : 'A');
    *instr = alt_instr;
    return alt_len;
}

/* Ledger DSM-117 / DSM-120.  After an instruction that ends the flow, take
 * the width the tracer decoded `off` in, when it is exactly one native state
 * and `off` is not a heuristic seed.  Returns true when `st` changed.  One
 * function, so the emitter and the DSM-70 instruction-start walk agree. */
bool disasm_flow_end_state(const disasm_context_t *ctx, uint32_t off,
                           cpu_state_t *st) {
    if (!ctx->state_map || off >= ctx->data_size ||
        ctx->options.cpu_target != CPU_65816)
        return false;
    if (ctx->is_heuristic && (ctx->is_heuristic[off / 8] & (1u << (off % 8))))
        return false;
    uint8_t sm = ctx->state_map[off];
    if (!sm || (sm & (uint8_t)(sm - 1))) return false;
    uint8_t idx = 0;
    while (!(sm & (1u << idx))) idx++;
    if (idx & 4) return false;
    bool tm = (idx & 1) != 0, tx = (idx & 2) != 0;
    if (tm == st->m_flag && tx == st->x_flag) return false;
    st->m_flag = tm;
    st->x_flag = tx;
    if (!tm || !tx) st->e_flag = false;
    return true;
}

static int dsm27_correct_width(disasm_context_t *ctx, uint32_t offset,
                               uint32_t addr, cpu_state_t *state,
                               int len, disasm_instr_t *instr,
                               char *restore) {
    return dsm27_correct_width_to(ctx, ctx->output, offset, addr, state, len,
                                  instr, restore);
}

/* Ledger DSM-120.  The same one-instruction width correction, without the
 * directives, for the DSM-70 instruction-start walk: an instruction the
 * emitter widens (MediaCtrlMgr `MCVersion`'s `lda #$0100`, entered 8/8) was
 * decoded narrow there, and DSM-70 read the record after it as
 * contradicted. */
int disasm_scan_width(disasm_context_t *ctx, uint32_t offset, uint32_t addr,
                      const cpu_state_t *state, int len, disasm_instr_t *instr) {
    cpu_state_t st = *state;
    char restore = 0;
    return dsm27_correct_width_to(ctx, NULL, offset, addr, &st, len, instr,
                                  &restore);
}

/* Ledger DSM-38.  An orphan EQU carried the address of the FLAT image, which is
 * every segment concatenated from zero -- but the branch that references it is
 * assembled inside a PROC, whose address space starts at zero again.  For any
 * segment but the first the two differ by that segment's base, and the branch
 * assembles to a displacement wrong by exactly that much.  `MM/peeker.asm` is the
 * demonstration: seg2 begins at $10, `recurse_L1 EQU $00BE` should be $00AE, and
 * its three referencing branches each come back +$10.  Same defect as DSM-31, in
 * the one emission path that did not go through an operand.
 *
 * Rebased to the containing segment.  A branch cannot cross a segment, so the
 * segment that references an orphan is the segment that contains it. */
static uint32_t orphan_seg_local(disasm_context_t *ctx, uint32_t addr) {
    if (!ctx->seg_boundaries || ctx->seg_boundary_count < 2) return addr;
    if (addr < ctx->base_address) return addr;
    uint32_t off = addr - ctx->base_address;
    uint32_t base = 0;
    size_t si = 0;
    for (size_t i = 0; i < ctx->seg_boundary_count; i++) {
        if (ctx->seg_boundaries[i].offset > off) break;
        base = ctx->seg_boundaries[i].offset;
        si = i;
    }
    /* Ledger DSM-109.  The PROC assembles from its own ORG (DSM-108), not
     * from the image base: GQuit's seg_e0 is ORG $E0D000, and an orphan
     * EQU'd at its flat $88C4 put `bpl` out of range -- asmiigs relaxed it
     * to `bmi *+3 / brl` and the segment grew 3 bytes.  A relocatable
     * segment (ORG 0) keeps the old rebase. */
    if (ctx->seg_boundaries[si].org != 0)
        return ctx->seg_boundaries[si].org + (off - base);
    return ctx->base_address + (off - base);
}

static void emit_orphan_label_equates(disasm_context_t *ctx) {
    if (!ctx->symbols) return;

    /* Build a bitmap of landable addresses (addresses the walker will visit) */
    size_t bitmap_bytes = (ctx->data_size + 7) / 8;
    uint8_t *landable = calloc(bitmap_bytes, 1);
    if (!landable) return;

    /* Simulate the output walk: code regions step by instruction size,
     * data regions step by 1 byte */
    cpu_state_t sim_state = ctx->cpu_state;
    uint32_t off = 0;
    size_t sim_seg = 0;
    while (off < ctx->data_size) {
        /* DSM-95: enter each segment as the emitter does. */
        while (ctx->seg_boundaries && sim_seg + 1 < ctx->seg_boundary_count &&
               off >= ctx->seg_boundaries[sim_seg + 1].offset) {
            sim_seg++;
            sim_state = disasm_segment_entry_state(
                ctx, ctx->seg_boundaries[sim_seg].offset);
        }
        /* Mark this offset as landable */
        landable[off / 8] |= (1 << (off % 8));

        uint32_t addr = ctx->base_address + off;
        bool is_data = byte_is_data_for_output(ctx, off);

        if (is_data) {
            /* Data regions: check for string at this address (skip its length) */
            const string_info_t *str = find_string_at(ctx, addr);
            /* Ledger DSM-45: the emitter refuses a string that crosses a segment
             * boundary, so this simulation must refuse it too, or the two walks
             * land on different addresses (DSM-44). */
            if (str && ctx->seg_boundaries && ctx->seg_boundary_count > 1) {
                size_t nb = 0;
                while (nb < ctx->seg_boundary_count &&
                       ctx->seg_boundaries[nb].offset <= off) nb++;
                if (nb < ctx->seg_boundary_count &&
                    off + str->length > ctx->seg_boundaries[nb].offset)
                    str = NULL;
            }
            size_t printable_len = 0;
            if (str) {
                size_t s0 = (str->type == STRING_PASCAL) ? 1 : 0;
                size_t s1 = str->length;
                if (str->type == STRING_C || str->type == STRING_GS) s1--;
                uint32_t soff = str->addr - ctx->base_address;
                for (size_t si = s0; si < s1; si++) {
                    if (soff + si >= ctx->data_size) break;
                    uint8_t sc = ctx->data[soff + si] & 0x7F;
                    if (sc >= 0x20 && sc < 0x7F) printable_len++;
                }
            }
            if (str && printable_len >= 4) {
                /* String: only the first byte is visited (label check happens
                 * there), then the walker skips the entire string length.
                 * Interior bytes are NOT landable. */
                off += str->length;
            } else {
                off++;
            }
        } else {
            /* Code: decode instruction to get its length */
            coverage_apply_state(ctx, off, &sim_state);
            uint8_t opcode = ctx->data[off];
            disasm_instr_t sim_instr;
            int ilen = disasm_instruction_internal(ctx->data + off,
                                                   ctx->data_size - off, addr,
                                                   &sim_state,
                                                   ctx->options.cpu_target,
                                                   &sim_instr);
            /* Ledger DSM-27.  Ask the same question the emitter asks, or this
             * simulation lands on different addresses than the walk it is
             * simulating -- and a label the emitter never reaches gets no EQU
             * and no line, which is a refusal at the end of the run. */
            if (ilen > 0) {
                /* Ledger DSM-43.  Take the ALTERNATIVE STATE as well, not just
                 * the length.  Passing NULL here meant that when the lookahead
                 * flipped a width this walk advanced by the new length while
                 * keeping the OLD M/X -- so from the next instruction on it
                 * decoded with a different state than the emitter, and the two
                 * walks landed on different addresses.  That is exactly the
                 * divergence the comment above says must not happen: a label the
                 * emitter never reaches gets no EQU, and the run refuses. */
                cpu_state_t alt_state = sim_state;
                int nlen = dsm27_decide(ctx, off, addr, &sim_state, ilen,
                                        sim_instr.addr_mode, &alt_state, NULL);
                if (nlen != ilen) sim_state = alt_state;
                ilen = nlen;
            }
            uint32_t len = (ilen > 0) ? (uint32_t)ilen : 1;
            {
                /* Track M/X flag changes (REP/SEP) */
                if (opcode == 0xC2 && off + 1 < ctx->data_size) {
                    uint8_t arg = ctx->data[off + 1];
                    if (arg & 0x20) sim_state.m_flag = false;
                    if (arg & 0x10) sim_state.x_flag = false;
                } else if (opcode == 0xE2 && off + 1 < ctx->data_size) {
                    uint8_t arg = ctx->data[off + 1];
                    if (arg & 0x20) sim_state.m_flag = true;
                    if (arg & 0x10) sim_state.x_flag = true;
                }
            }
            if (off + len > ctx->data_size) len = 1;
            /* Ledger DSM-44.  The emitter refuses to decode an instruction
             * ACROSS a segment boundary and emits its first byte as data
             * instead (DSM-29); this walk did not, so it stepped over the
             * boundary and landed on a different address from there on.
             * `QDAux/qdaux.asm`: segment 2 starts at $64, the emitter emits
             * `DB $00` at $63 and resumes at $64, and this walk decoded two
             * bytes at $63 and landed on $65 -- marking `sub_000065` landable,
             * so it got no EQU, so the reference to it had no definition and
             * the run refused. */
            if (ctx->seg_boundaries && ctx->seg_boundary_count > 1) {
                size_t nb = 0;
                while (nb < ctx->seg_boundary_count &&
                       ctx->seg_boundaries[nb].offset <= off) nb++;
                if (nb < ctx->seg_boundary_count &&
                    off + len > ctx->seg_boundaries[nb].offset) len = 1;
            }
            off += len;
        }
    }

    /* Ledger DSM-82.  This walk is a SIMULATION of the emitter's, and where
     * the two disagree a name gets an EQU here AND a label line later.  The
     * self-check finds those in the first pass's text and records the
     * addresses the emitter actually landed on; fold them in, so the second
     * pass emits no EQU for them and the operand formatter may spell `^Name`. */
    if (ctx->landable_fix) {
        for (size_t b = 0; b < bitmap_bytes; b++)
            landable[b] |= ctx->landable_fix[b];
    }

    /* Now iterate symtab and find labels at non-landable addresses */
    typedef struct { char *name; uint32_t addr; } orphan_t;
    orphan_t *orphans = NULL;
    size_t orphan_count = 0, orphan_cap = 0;

    /* Scan ALL SYM_LABEL symbols in the binary address range.
     * This catches both auto-labels (sub_/loc_/data_/irq_) and labels
     * renamed by name_inference (e.g. click_speaker, main_loop). */
    if (ctx->symbols) {
        for (size_t bi = 0; bi < ctx->symbols->bucket_count; bi++) {
            for (symbol_t *sym = ctx->symbols->buckets[bi]; sym; sym = sym->next) {
                if (sym->type != SYM_LABEL) continue;
                uint32_t a = sym->value;
                if (a < ctx->base_address || a >= ctx->base_address + ctx->data_size)
                    continue;

                uint32_t rel = a - ctx->base_address;
                if (!(landable[rel / 8] & (1 << (rel % 8)))) {
                    /* This label is orphaned — address won't be visited */
                    if (orphan_count >= orphan_cap) {
                        orphan_cap = orphan_cap ? orphan_cap * 2 : 64;
                        orphans = realloc(orphans, orphan_cap * sizeof(orphan_t));
                    }
                    orphans[orphan_count].name = strdup_safe(sym->name);
                    orphans[orphan_count].addr = a;
                    orphan_count++;
                }
            }
        }
    }

    /* Sort orphans by address for deterministic, grouped output */
    if (orphan_count > 1) {
        for (size_t i = 0; i < orphan_count - 1; i++) {
            for (size_t j = i + 1; j < orphan_count; j++) {
                if (orphans[j].addr < orphans[i].addr) {
                    orphan_t tmp = orphans[i];
                    orphans[i] = orphans[j];
                    orphans[j] = tmp;
                }
            }
        }
    }

    if (orphan_count > 0) {
        /* First pass: determine which orphans have cross-references */
        bool *has_xref = calloc(orphan_count, sizeof(bool));
        size_t noted_count = 0;
        if (has_xref && ctx->disasm_xref_ctx) {
            for (size_t i = 0; i < orphan_count; i++) {
                size_t nrefs = disasm_xref_count_refs_to(
                    ctx->disasm_xref_ctx, orphans[i].addr);
                if (nrefs > 0) {
                    has_xref[i] = true;
                    noted_count++;
                }
            }
        }

        fprintf(ctx->output, "; ===========================================================================\n");
        fprintf(ctx->output, "; Forward references — labels at mid-instruction addresses\n");
        fprintf(ctx->output, "; ===========================================================================\n\n");

        size_t notes_emitted = 0;
        const size_t max_notes = 10;

        /* Emit orphans with alternate decode notes first (capped at max_notes) */
        for (size_t i = 0; i < orphan_count; i++) {
            if (!(has_xref && has_xref[i])) continue;
            if (notes_emitted >= max_notes) break;
            /* Decode alternate instruction stream from orphan address */
            uint32_t orphan_off = orphans[i].addr - ctx->base_address;
            if (orphan_off < ctx->data_size) {
                char alt_decode[256] = "";
                size_t alt_len = 0;
                uint32_t alt_off = orphan_off;
                int instr_count = 0;

                while (alt_off < ctx->data_size && instr_count < 3) {
                    mnemonic_t mn;
                    addr_mode_t am;
                    uint32_t op;
                    int sz = lib65816_decode(ctx->data + alt_off,
                                              ctx->data_size - alt_off,
                                              ctx->cpu_state.m_flag,
                                              ctx->cpu_state.x_flag,
                                              ctx->cpu_state.e32_flag,
                                              ctx->options.cpu_target,
                                              &mn, &am, &op);
                    if (sz <= 0) break;

                    const char *mn_name = lib65816_mnemonic_str(mn);
                    if (!mn_name) break;

                    if (alt_len > 0) {
                        alt_len += snprintf(alt_decode + alt_len,
                                            sizeof(alt_decode) - alt_len, " / ");
                    }

                    /* Format operand based on addressing mode */
                    uint32_t instr_addr = ctx->base_address + alt_off;
                    switch (am) {
                    case AM_IMPLIED:
                    case AM_ACCUMULATOR:
                        alt_len += snprintf(alt_decode + alt_len,
                                            sizeof(alt_decode) - alt_len,
                                            "%s", mn_name);
                        break;
                    case AM_IMMEDIATE:
                        alt_len += snprintf(alt_decode + alt_len,
                                            sizeof(alt_decode) - alt_len,
                                            "%s #$%02X", mn_name, op & 0xFF);
                        break;
                    case AM_IMMEDIATE_M:
                        if (ctx->cpu_state.m_flag)
                            alt_len += snprintf(alt_decode + alt_len,
                                                sizeof(alt_decode) - alt_len,
                                                "%s #$%02X", mn_name, op & 0xFF);
                        else
                            alt_len += snprintf(alt_decode + alt_len,
                                                sizeof(alt_decode) - alt_len,
                                                "%s #$%04X", mn_name, op & 0xFFFF);
                        break;
                    case AM_IMMEDIATE_X:
                        if (ctx->cpu_state.x_flag)
                            alt_len += snprintf(alt_decode + alt_len,
                                                sizeof(alt_decode) - alt_len,
                                                "%s #$%02X", mn_name, op & 0xFF);
                        else
                            alt_len += snprintf(alt_decode + alt_len,
                                                sizeof(alt_decode) - alt_len,
                                                "%s #$%04X", mn_name, op & 0xFFFF);
                        break;
                    case AM_RELATIVE: {
                        int8_t rel = (int8_t)(op & 0xFF);
                        uint32_t target = instr_addr + sz + rel;
                        alt_len += snprintf(alt_decode + alt_len,
                                            sizeof(alt_decode) - alt_len,
                                            "%s $%04X", mn_name, target & 0xFFFF);
                        break;
                    }
                    case AM_RELATIVE_LONG: {
                        int16_t rel = (int16_t)(op & 0xFFFF);
                        uint32_t target = instr_addr + sz + rel;
                        alt_len += snprintf(alt_decode + alt_len,
                                            sizeof(alt_decode) - alt_len,
                                            "%s $%04X", mn_name, target & 0xFFFF);
                        break;
                    }
                    case AM_DIRECT_PAGE:
                        alt_len += snprintf(alt_decode + alt_len,
                                            sizeof(alt_decode) - alt_len,
                                            "%s $%02X", mn_name, op & 0xFF);
                        break;
                    case AM_ABSOLUTE:
                        alt_len += snprintf(alt_decode + alt_len,
                                            sizeof(alt_decode) - alt_len,
                                            "%s $%04X", mn_name, op & 0xFFFF);
                        break;
                    case AM_ABSOLUTE_LONG:
                        alt_len += snprintf(alt_decode + alt_len,
                                            sizeof(alt_decode) - alt_len,
                                            "%s $%06X", mn_name, op & 0xFFFFFF);
                        break;
                    case AM_DP_INDIRECT:
                        alt_len += snprintf(alt_decode + alt_len,
                                            sizeof(alt_decode) - alt_len,
                                            "%s ($%02X)", mn_name, op & 0xFF);
                        break;
                    case AM_DP_INDIRECT_Y:
                        alt_len += snprintf(alt_decode + alt_len,
                                            sizeof(alt_decode) - alt_len,
                                            "%s ($%02X),Y", mn_name, op & 0xFF);
                        break;
                    case AM_DP_INDIRECT_X:
                        alt_len += snprintf(alt_decode + alt_len,
                                            sizeof(alt_decode) - alt_len,
                                            "%s ($%02X,X)", mn_name, op & 0xFF);
                        break;
                    case AM_ABSOLUTE_X:
                        alt_len += snprintf(alt_decode + alt_len,
                                            sizeof(alt_decode) - alt_len,
                                            "%s $%04X,X", mn_name, op & 0xFFFF);
                        break;
                    case AM_ABSOLUTE_Y:
                        alt_len += snprintf(alt_decode + alt_len,
                                            sizeof(alt_decode) - alt_len,
                                            "%s $%04X,Y", mn_name, op & 0xFFFF);
                        break;
                    case AM_DP_X:
                        alt_len += snprintf(alt_decode + alt_len,
                                            sizeof(alt_decode) - alt_len,
                                            "%s $%02X,X", mn_name, op & 0xFF);
                        break;
                    case AM_DP_Y:
                        alt_len += snprintf(alt_decode + alt_len,
                                            sizeof(alt_decode) - alt_len,
                                            "%s $%02X,Y", mn_name, op & 0xFF);
                        break;
                    case AM_STACK_RELATIVE:
                        alt_len += snprintf(alt_decode + alt_len,
                                            sizeof(alt_decode) - alt_len,
                                            "%s $%02X,S", mn_name, op & 0xFF);
                        break;
                    default:
                        /* Fallback: just show mnemonic */
                        alt_len += snprintf(alt_decode + alt_len,
                                            sizeof(alt_decode) - alt_len,
                                            "%s ...", mn_name);
                        break;
                    }

                    alt_off += sz;
                    instr_count++;

                    /* Stop at control-flow terminators */
                    if (mn == I_RTS || mn == I_RTL || mn == I_RTI ||
                        mn == I_JMP || mn == I_JML || mn == I_BRA || mn == I_BRL)
                        break;
                }

                if (alt_len > 0) {
                    fprintf(ctx->output,
                            "; NOTE: %s enters mid-instruction"
                            " — alternate decode: %s\n",
                            orphans[i].name, alt_decode);
                }
            }
            fprintf(ctx->output, "%-12s EQU $%04X\n\n", orphans[i].name, orphan_seg_local(ctx, orphans[i].addr));
            notes_emitted++;
        }

        /* If we capped the notes, indicate how many were suppressed */
        if (noted_count > max_notes) {
            fprintf(ctx->output,
                    "; ... and %zu more mid-instruction entries\n\n",
                    noted_count - max_notes);
        }

        /* Emit remaining orphans compactly: bare EQUs without blank lines */
        bool any_bare = false;
        for (size_t i = 0; i < orphan_count; i++) {
            if (has_xref && has_xref[i]) continue;  /* already emitted above */
            fprintf(ctx->output, "%-12s EQU $%04X\n", orphans[i].name, orphan_seg_local(ctx, orphans[i].addr));
            any_bare = true;
        }

        /* Also emit the capped overflow entries compactly (xref but past cap) */
        if (noted_count > max_notes) {
            size_t skip = 0;
            for (size_t i = 0; i < orphan_count; i++) {
                if (!(has_xref && has_xref[i])) continue;
                skip++;
                if (skip <= max_notes) continue;  /* already emitted with notes */
                fprintf(ctx->output, "%-12s EQU $%04X\n", orphans[i].name, orphan_seg_local(ctx, orphans[i].addr));
                any_bare = true;
            }
        }

        if (any_bare) fprintf(ctx->output, "\n");

        /* Summary line */
        fprintf(ctx->output,
                "; (%zu forward-reference equates, %zu with alternate decode notes)\n\n",
                orphan_count, noted_count);

        for (size_t i = 0; i < orphan_count; i++) {
            free(orphans[i].name);
        }
        free(has_xref);
    }

    /* Ledger DSM-82: remember what was emitted as an EQU, so the self-check
     * can look for the same names as LABELS.  (The names were freed above
     * only inside the `if (orphan_count > 0)` block; take them again from
     * the sorted list's addresses through the symbol table.) */
    for (size_t i = 0; i < ctx->orphan_count; i++) free(ctx->orphan_names[i]);
    free(ctx->orphan_names); free(ctx->orphan_addrs);
    ctx->orphan_names = NULL; ctx->orphan_addrs = NULL; ctx->orphan_count = 0;
    if (orphan_count > 0) {
        ctx->orphan_names = (char **)calloc(orphan_count, sizeof(char *));
        ctx->orphan_addrs = (uint32_t *)calloc(orphan_count, sizeof(uint32_t));
        if (ctx->orphan_names && ctx->orphan_addrs) {
            for (size_t i = 0; i < orphan_count; i++) {
                const char *n = symtab_name_for_value(ctx->symbols, orphans[i].addr);
                ctx->orphan_names[i] = strdup_safe(n ? n : "");
                ctx->orphan_addrs[i] = orphans[i].addr;
            }
            ctx->orphan_count = orphan_count;
        }
    }
    free(orphans);
    /* Ledger DSM-80: keep the bitmap.  The operand formatter needs the same
     * answer -- is this target a LABEL line or an orphan EQU -- before it
     * spells a bank word as `^Name`. */
    free(ctx->landable);
    ctx->landable = landable;
}

/*===========================================================================
 * Linear Disassembly
 *===========================================================================*/


/* DSM-33: ENTRY every OMF GLOBAL in this segment so cross-PROC IMM symdiff
 * (`cmp #EndSetupFileInfo-SetupFileInfo` from ReadSetupFile into SetupData)
 * resolves as a same-module relocatable difference.  Without ENTRY, PROC-local
 * labels are invisible and asmiigs drops the cRELOC. */
/* Ledger ASM-156.  An alias: an exported GLOBAL of segment `seg` at the
 * address whose printed label is `emitted`, under another name.  MPW source
 * stacks ENTRY labels on one address (ListMgr's `ListBootInit`, `Reserved`,
 * `exit_tool`); the emitter prints one name per address, so the others were
 * never defined.  Nothing noticed while a cross-PROC branch was an INTERSEG,
 * which names no label; as a RELEXPR (ASM-156) `brl exit_tool` came back
 * naming `Reserved`.  Each alias is printed as a bare label line in front of
 * the address's label, and declared like it (dsm33_emit_seg_entries). */
static bool dsm156_is_alias(const omf_segment_t *seg, const omf_symbol_t *gs,
                            const char *emitted) {
    if (!emitted || !gs->exported || !gs->name[0]) return false;
    if (seg->seg_name[0] && strcmp(gs->name, seg->seg_name) == 0) return false;
    if ((size_t)gs->value >= seg->data_len) return false;
    if (strcasecmp(gs->name, emitted) == 0) return false;
    for (size_t j = 0; j < seg->symbol_count; j++) {     /* first of a spelling */
        const omf_symbol_t *o = &seg->symbols[j];
        if (o == gs) break;
        if (o->exported && o->value == gs->value && strcasecmp(o->name, gs->name) == 0)
            return false;
    }
    return true;
}

/* The name labels another address: printing it here would define it twice. */
static bool dsm156_named_elsewhere(disasm_context_t *ctx, const char *name, uint32_t addr) {
    symbol_t *o = symtab_lookup(ctx->symbols, name);
    return o && o->value != addr;
}

static void dsm156_emit_aliases(disasm_context_t *ctx, size_t seg_idx, size_t offset) {
    if (!ctx || !ctx->omf || !ctx->output || !ctx->symbols) return;
    if (seg_idx >= ctx->omf->segment_count) return;
    const omf_segment_t *seg = &ctx->omf->segments[seg_idx];
    size_t seg_base = 0;
    for (size_t s = 0; s < seg_idx; s++)
        seg_base += ctx->omf->segments[s].data_len;
    if (offset < seg_base || offset >= seg_base + seg->data_len) return;
    if (!ctx->landable || !((ctx->landable[offset / 8] >> (offset % 8)) & 1)) return;
    const char *emitted = symtab_name_for_value(ctx->symbols,
                                                ctx->base_address + (uint32_t)offset);
    for (size_t i = 0; i < seg->symbol_count; i++) {
        const omf_symbol_t *gs = &seg->symbols[i];
        if (seg_base + gs->value != offset || !dsm156_is_alias(seg, gs, emitted)) continue;
        if (disasm_name_suppressed(ctx, gs->name)) continue;
        if (dsm156_named_elsewhere(ctx, gs->name, ctx->base_address + (uint32_t)offset)) continue;
        fprintf(ctx->output, "%s\n", gs->name);
    }
}

static void dsm33_emit_seg_entries(disasm_context_t *ctx, size_t seg_idx) {
    if (!ctx || !ctx->omf || !ctx->output || !ctx->symbols) return;
    if (seg_idx >= ctx->omf->segment_count) return;
    const omf_segment_t *seg = &ctx->omf->segments[seg_idx];
    size_t seg_base = 0;
    for (size_t s = 0; s < seg_idx; s++)
        seg_base += ctx->omf->segments[s].data_len;
    for (size_t i = 0; i < seg->symbol_count; i++) {
        const omf_symbol_t *gs = &seg->symbols[i];
        if (!gs->exported || !gs->name[0]) continue;
        if (seg->seg_name[0] && strcmp(gs->name, seg->seg_name) == 0) continue;
        uint32_t tflat = (uint32_t)(seg_base + gs->value);
        bool at_end = ((size_t)gs->value == seg->data_len);
        bool force = ctx->landable_fix && tflat < ctx->data_size &&
            ((ctx->landable_fix[tflat / 8] >> (tflat % 8)) & 1);
        bool end_marker = at_end &&
            gs->name[0] == 'E' && gs->name[1] == 'n' && gs->name[2] == 'd';
        /* Ledger DSM-122.  Every exported label the emitter writes as a
         * label line keeps its export.  Only DSM-82's forced labels and
         * `End*` markers did: across the corpus the decompiles dropped 5407
         * of 7975 exported names (bank0.dispatcher's `machine_id` among
         * them), so other objects linking against them failed. */
        bool lands = !at_end && ctx->landable && tflat < ctx->data_size &&
            ((ctx->landable[tflat / 8] >> (tflat % 8)) & 1);
        /* `landable` is the orphan pass's simulation of the walk; where the
         * walk does not land after all (ProDOS.FST's `load_data`), the first
         * pass's self-check finds the name referenced and undefined, and
         * DSM-59's second pass suppresses it -- here, by not exporting it. */
        if (lands && disasm_name_suppressed(ctx, gs->name)) lands = false;
        if (!force && !end_marker && !lands) continue;
        /* Duplicate GLOBALs share a value (EndSetupFileInfo/CP2Addr,
         * SetupFileInfo/CurMediaDriver1). ENTRY only the name the emitter
         * prints at that address — other aliases are never defined. */
        if (!at_end) {
            const char *emitted = symtab_name_for_value(
                ctx->symbols, ctx->base_address + tflat);
            bool alias = lands && dsm156_is_alias(seg, gs, emitted) &&
                         !dsm156_named_elsewhere(ctx, gs->name, ctx->base_address + tflat);
            if (!alias && (!emitted || strcmp(emitted, gs->name) != 0)) continue;
        }
        /* ASM-124: a private GLOBAL of type $4D is MPW's ENTRY label; EXPORT
         * would reassemble it as a public name. */
        fprintf(ctx->output, "            %s %s\n",
                (gs->is_private && gs->type == 0x4D) ? "ENTRY" : "EXPORT", gs->name);
    }
}


/* DSM-33: OMF GLOBAL at exactly segment data_len (EndSetupFileInfo) shares a
 * flat address with the next PROC and the byte walk never visits it. Emit it
 * as a zero-width label before ENDP so `#End-Start` IMM symdiff can assemble. */
static void dsm33_emit_seg_end_globals(disasm_context_t *ctx, size_t seg_idx) {
    if (!ctx || !ctx->omf || !ctx->output) return;
    if (seg_idx >= ctx->omf->segment_count) return;
    const omf_segment_t *seg = &ctx->omf->segments[seg_idx];
    if (seg->data_len == 0) return;
    for (size_t i = 0; i < seg->symbol_count; i++) {
        const omf_symbol_t *gs = &seg->symbols[i];
        if (!gs->exported || !gs->name[0]) continue;
        if ((size_t)gs->value != seg->data_len) continue;
        fprintf(ctx->output, "%s\n", gs->name);
    }
}


/* Ledger ASM-77.  asmiigs reads `name PROC` as MPW does: a private module
 * (KIND $4000, file-private name) unless the line says EXPORT.  A segment
 * without the private bit is therefore written `PROC EXPORT`, so the
 * round trip keeps its KIND and its public name. */
/* Ledger DSM-108: an ORG'd segment says so -- `PROC EXPORT,ORG $6800`.
 * Without it the reassembled header ORG is 0 and every field the segment
 * relocates loses the ORG its bytes were built at (GQuit, P8). */
/* Ledger DSM-120.  asmiigs gives a PROC the LOADNAME `main`, as MPW
 * AsmIIGS does (ASM-103); an ORCA START keeps its own name as its LOADNAME.
 * A public, un-ORG'd segment whose LOADNAME is its own name (an ORCA START,
 * or an object an older asmiigs wrote) is therefore written `name START`,
 * which reassembles to the same LOADNAME; `START ... ENDP` assembles as the
 * PROC form does otherwise.  Any other segment stays a PROC. */
static bool dsm_seg_is_start(const seg_boundary_t *b) {
    return b->load_name[0] && strcmp(b->load_name, "main") != 0
        && strncmp(b->load_name, b->name, 10) == 0 && strlen(b->name) <= 10
        && !(b->kind & 0x4000) && b->org == 0;
}

static const char *dsm_proc_attr(const seg_boundary_t *b) {
    static char attr[48];
    bool exp = !(b->kind & 0x4000);
    if (dsm_seg_is_start(b)) return " START";
    if (b->org == 0) return exp ? " PROC EXPORT" : " PROC";
    snprintf(attr, sizeof(attr), " PROC%s%s$%X", exp ? " EXPORT" : "",
             exp ? ",ORG " : " ORG ", (unsigned)b->org);
    return attr;
}

/* Ledger DSM-140.  MPW source may declare a name in one spelling and define
 * it in another (ListMgr: `ENTRY EndDraw` forward, then `endDraw proc export`).
 * asmiigs names the segment from the PROC and the GLOBAL from the first
 * spelling, so the decompile printed `endDraw PROC EXPORT`, `EXPORT EndDraw` and
 * a label `EndDraw` on the first instruction: under CASE OFF (MPW's preset and
 * ORCA's default) one global name defined twice, which MPW forbids and ORCA
 * reports as a duplicate label; asmiigs warned MULTIDEF and kept branches to
 * it long, so the reassembly grew.  The PROC line already defines the name, so
 * the label at a segment's first byte takes the segment's own spelling. */
static void dsm140_segment_label_spelling(disasm_context_t *ctx) {
    if (!ctx || !ctx->symbols || !ctx->seg_boundaries) return;
    for (size_t i = 0; i < ctx->seg_boundary_count; i++) {
        const seg_boundary_t *b = &ctx->seg_boundaries[i];
        if (!b->name[0] || b->offset >= ctx->data_size) continue;
        uint32_t a = ctx->base_address + b->offset;
        const char *lab = symtab_name_for_value(ctx->symbols, a);
        if (!lab || strcmp(lab, b->name) == 0 || strcasecmp(lab, b->name) != 0)
            continue;
        symbol_t *o = symtab_lookup(ctx->symbols, b->name);
        if (o && o->value != a) continue;                    /* named elsewhere */
        char old[256];
        snprintf(old, sizeof(old), "%s", lab);
        symtab_rename(ctx->symbols, old, b->name);
    }
}

int disassemble_linear(disasm_context_t *ctx) {
    uint32_t offset = 0;
    cpu_state_t state = ctx->cpu_state;
    bool dsm117_after_end = false;   /* last instruction ended the flow */
    bool in_data_region = false;
    size_t data_run = 0;
    size_t data_region_size = 0;  /* pre-scanned total size of current data region */

    dsm140_segment_label_spelling(ctx);

    /* Equate mode: pre-scan instructions to collect referenced equates,
     * then emit EQU block before any code */
    if (ctx->options.emit_equates) {
        collect_equates_prescan(ctx);
        output_equate_block(ctx);
    }

    /* Ledger DSM-09.  Deliberately NOT gated on --equates: a caller who passed
     * --structs asked for these definitions, and making one flag depend on
     * another is how a flag ends up doing nothing in the first place. */
    output_struct_equates(ctx);

    /* Ledger DSM-03: define the names the user supplied, before any use. */
    /* Ledger DSM-03. The environment variable is a TEST HOOK, and the only
     * way to produce the defect the self-check exists to catch: with the
     * definitions emitted there is, by construction, nothing undefined left
     * for it to find. `deasmiigs_undefined_symbol_selfcheck` sets it to prove
     * the check fires, and clears it to prove the fix holds. Default-off. */
    if (getenv("DEASM_TEST_SUPPRESS_USER_EQUATES") == NULL) {
        emit_user_symbol_equates(ctx);
    }

    /* Emit EQU directives for any labels the walker won't land on */
    emit_orphan_label_equates(ctx);

    /* Task #116: Pre-scan for self-modifying code (stores into code regions) */
    detect_smc_warnings(ctx);

    /* Emit ORG directive for binary format so assembler knows the load address.
     * Without this, branches/references to auto-labels won't resolve correctly
     * because the assembler would start at ORG 0 while labels are at $base. */
    if (ctx->options.input_format == DISASM_INPUT_BINARY && ctx->base_address != 0) {
        fprintf(ctx->output, "            ORG  $%04X\n\n", ctx->base_address);
    }

    /* Multi-segment PROC/ENDP tracking */
    bool multi_seg = (ctx->seg_boundary_count >= 1 && ctx->seg_boundaries != NULL);
    size_t cur_seg = 0;

    /* Current segment address bounds (for label scoping) */
    uint32_t cur_seg_base = ctx->base_address;
    uint32_t cur_seg_end = add_size_to_addr(ctx->base_address, ctx->data_size);
    if (multi_seg && ctx->seg_boundary_count >= 2) {
        cur_seg_end = ctx->base_address + ctx->seg_boundaries[1].offset;
    }

    /* Pre-compute section headers for function grouping */
    section_hdr_t section_hdrs[MAX_SECTION_HDRS];
    size_t section_hdr_count = compute_section_headers(ctx, section_hdrs,
                                                        MAX_SECTION_HDRS);
    size_t next_section_idx = 0;  /* Index of next section to emit */

    /* Emit initial PROC for first segment */
    if (multi_seg) {
        /* Ledger DSM-37: `~MAIN` is the assembler's own default segment for
         * code outside any PROC, so declaring it explicitly makes a duplicate
         * -- "already defined as OMF segment 1".  It is emitted implicitly
         * and keeps its position without help; every OTHER empty segment does
         * need its PROC to hold the numbering. */
        if (strcmp(ctx->seg_boundaries[0].name, "~MAIN") != 0) {
            fprintf(ctx->output, "%-12s%s\n",
                    ctx->seg_boundaries[0].name,
                    dsm_proc_attr(&ctx->seg_boundaries[0]));
            dsm33_emit_seg_entries(ctx, 0);
        } else
            /* Define a positional anchor without opening a duplicate segment.
             * &SEGREF can then preserve references into the implicit segment. */
            fprintf(ctx->output, "%-12s ANOP\n", "~MAIN");
    }

    /* Loop-end suppression: track per-function count to limit cascading
     * false positives.  Reset when we enter a new function. */
    uint32_t loop_end_func_entry = 0;  /* entry addr of current function */
    int      loop_end_count = 0;       /* "End of loop" markers emitted in it */
    #define LOOP_END_MAX_PER_FUNC 2

    while (offset < ctx->data_size) {
        uint32_t addr = ctx->base_address + offset;

        /* Check for segment boundary crossing (multi-segment mode) */
        /* Ledger DSM-37: `while`, not `if`.  A zero-length segment starts at the
         * same offset as the one after it, so several boundaries can fall on one
         * address and a single check would step over all but the first.
         * Each still needs its own PROC/ENDP to hold its position. */
        while (multi_seg && cur_seg + 1 < ctx->seg_boundary_count) {
            seg_boundary_t *next = &ctx->seg_boundaries[cur_seg + 1];
            if (offset >= next->offset) {
                /* Close data region if open */
                if (in_data_region) {
                    if (!ctx->options.clean_output && data_region_size > 4) {
                        if (data_region_size > 32)
                            fprintf(ctx->output, "; --- End data region (%zu bytes) ---\n\n",
                                    data_run);
                        else
                            fprintf(ctx->output, "; ---\n\n");
                    }
                    in_data_region = false;
                    data_run = 0;
                    data_region_size = 0;
                }
                /* Emit ENDP for previous segment, PROC for new */
                dsm33_emit_seg_end_globals(ctx, cur_seg);
                fprintf(ctx->output, "            ENDP\n\n");
                fprintf(ctx->output, "%-12s%s\n", next->name,
                        dsm_proc_attr(next));
                dsm33_emit_seg_entries(ctx, cur_seg + 1);
                cur_seg++;
                /* Update current segment address bounds */
                cur_seg_base = ctx->base_address + next->offset;
                if (cur_seg + 1 < ctx->seg_boundary_count) {
                    cur_seg_end = ctx->base_address + ctx->seg_boundaries[cur_seg + 1].offset;
                } else {
                    cur_seg_end = add_size_to_addr(ctx->base_address, ctx->data_size);
                }
                /* Reset CPU state at segment boundary (DSM-95: to the
                 * state the tracer entered it in, when that is one state).
                 * asmiigs, like ORCA/M, carries LONGA/LONGI across a PROC,
                 * so a reset the source does not state is a width the
                 * assembler never hears about -- which the old reset to the
                 * entry state already was whenever a segment ended wide.
                 * Both are stated unconditionally: the walk's own state is
                 * not always what the assembler holds (a `plp` restores a
                 * width the walk tracks and never declares), so comparing
                 * against it can skip a directive the assembler needed. */
                state = disasm_segment_entry_state(ctx, next->offset);
                fprintf(ctx->output, "            LONGA %s\n",
                        state.m_flag ? "OFF" : "ON");
                fprintf(ctx->output, "            LONGI %s\n",
                        state.x_flag ? "OFF" : "ON");
            } else {
                break;   /* the next boundary is still ahead of us */
            }
        }
        dsm156_emit_aliases(ctx, multi_seg ? cur_seg : 0, offset);   /* ASM-156 */

        /* Determine data vs code EARLY so annotations only fire for code.
         * In strict CPU mode, CPU-incompatible opcodes are always treated as
         * data, even if the flow tracer marked them as code. Otherwise,
         * flow-traced code takes priority over heuristic data detection. */
        bool is_data = byte_is_data_for_output(ctx, offset);

        /* Close data region BEFORE annotations, so function headers appear
         * after the "End data region" marker, not inside it.
         * Suppress footer for small regions (<=4 bytes) -- the DB line is
         * self-explanatory.  In --clean mode, suppress ALL footers since the
         * next code instruction or data header makes the boundary obvious. */
        if (!is_data && in_data_region) {
            if (verbosity_allows_data_markers(ctx) &&
                !ctx->options.clean_output && data_region_size > 4) {
                if (data_region_size > 32)
                    fprintf(ctx->output, "; --- End data region (%zu bytes) ---\n\n",
                            data_run);
                else
                    fprintf(ctx->output, "; ---\n\n");
            }
            in_data_region = false;
            data_region_size = 0;

            /* Entering code from data: update KBD context for code regions
             * not covered by func_info (e.g., keyboard dispatch at data_ labels).
             * The function separator path handles func_info entries; this handles
             * the gap. */
            ctx->func_reads_kbd = func_reads_kbd_check(ctx, addr);
        }

        /* Pre-instruction annotations: only emit for code addresses */
        if (!is_data) {

        /* Function separator: emit banner at function entry points.
         * Detect functions by: sub_ prefix labels (from call xref targets),
         * or func_info entries (from boundary analysis if available). */
        bool func_entry_at_this_addr = false;  /* used to suppress loop-start at func entry */
        {
            const char *fname = symtab_name_for_value(ctx->symbols, addr);
            bool is_func_entry = false;

            /* Check label prefix: sub_ = function, irq_ = interrupt handler.
             * Also check for renamed functions (name_inference may have
             * renamed sub_XXXX to meaningful names like clear_screen). */
            if (fname && (strncmp(fname, "sub_", 4) == 0 ||
                          strncmp(fname, "irq_", 4) == 0)) {
                is_func_entry = true;
            }
            /* Check xrefs: any address with CALL references is a function */
            if (!is_func_entry && fname && ctx->disasm_xref_ctx) {
                size_t nrefs = disasm_xref_count_refs_to(ctx->disasm_xref_ctx, addr);
                if (nrefs > 0) {
                    disasm_xref_entry_t tmp_refs[16];
                    size_t got = disasm_xref_get_refs_to(ctx->disasm_xref_ctx, addr, tmp_refs, 16);
                    for (size_t r = 0; r < got; r++) {
                        if (tmp_refs[r].type == DISASM_XREF_CALL) {
                            is_func_entry = true;
                            break;
                        }
                    }
                }
            }
            /* Also check func_info if populated */
            if (!is_func_entry) {
                const func_info_t *fi = find_containing_func(ctx, addr);
                if (fi && fi->entry == addr) is_func_entry = true;
            }

            if (is_func_entry) {
                func_entry_at_this_addr = true;
                /* Reset per-function loop-end counter */
                loop_end_func_entry = addr;
                loop_end_count = 0;

                /* Section header: emit at the first function entry at or
                 * past a section boundary.  By checking is_func_entry we
                 * guarantee the header appears before the function
                 * separator, never mid-function. */
                if (next_section_idx < section_hdr_count &&
                    addr >= section_hdrs[next_section_idx].start_addr) {
                    fprintf(ctx->output,
                        "\n; ===========================================================================\n");
                    fprintf(ctx->output,
                        "; %s (%zu function%s)\n",
                        section_hdrs[next_section_idx].name,
                        section_hdrs[next_section_idx].func_count,
                        section_hdrs[next_section_idx].func_count == 1 ? "" : "s");
                    fprintf(ctx->output,
                        "; ===========================================================================\n");
                    next_section_idx++;
                }

                if (!fname) fname = "???";

                /* Count callers from disasm_xref_ctx (the populated xref system) */
                size_t call_count = 0, jump_count = 0, branch_count = 0;
                if (ctx->disasm_xref_ctx) {
                    size_t ref_count = disasm_xref_count_refs_to(ctx->disasm_xref_ctx, addr);
                    if (ref_count > 0) {
                        disasm_xref_entry_t refs[64];
                        size_t got = disasm_xref_get_refs_to(ctx->disasm_xref_ctx, addr, refs, 64);
                        for (size_t r = 0; r < got; r++) {
                            switch (refs[r].type) {
                                case DISASM_XREF_CALL: call_count++; break;
                                case DISASM_XREF_JUMP: jump_count++; break;
                                case DISASM_XREF_BRANCH: branch_count++; break;
                                default: break;
                            }
                        }
                    }
                }

                /* Collect function summary for enhanced comments */
                func_summary_t summary;
                collect_func_summary(ctx, addr, &summary);

                /* Update KBD context for KEY_* constant substitution.
                 * Functions that don't read KBD shouldn't get KEY_CTRL_L etc. */
                ctx->func_reads_kbd = false;
                for (size_t hi = 0; hi < summary.hw_count; hi++) {
                    if (summary.hw_accesses[hi] &&
                        strcmp(summary.hw_accesses[hi], "KBD") == 0) {
                        ctx->func_reads_kbd = true;
                        break;
                    }
                }

                fprintf(ctx->output, "\n; ---------------------------------------------------------------------------\n");
                fprintf(ctx->output, "; %s", fname);
                if (call_count > 0 || jump_count > 0 || branch_count > 0) {
                    fprintf(ctx->output, "  [");
                    bool need_sep = false;
                    if (call_count > 0) {
                        fprintf(ctx->output, "%zu call%s", call_count,
                                call_count == 1 ? "" : "s");
                        need_sep = true;
                    }
                    if (jump_count > 0) {
                        if (need_sep) fprintf(ctx->output, ", ");
                        fprintf(ctx->output, "%zu jump%s", jump_count,
                                jump_count == 1 ? "" : "s");
                        need_sep = true;
                    }
                    if (branch_count > 0) {
                        if (need_sep) fprintf(ctx->output, ", ");
                        fprintf(ctx->output, "%zu branch%s", branch_count,
                                branch_count == 1 ? "" : "es");
                    }
                    fprintf(ctx->output, "]");
                }
                fprintf(ctx->output, "\n");

                /* Enhanced function summary lines */
                if (summary.caller_count > 0) {
                    fprintf(ctx->output, ";   Called by: ");
                    for (size_t c = 0; c < summary.caller_count; c++) {
                        if (c > 0) fprintf(ctx->output, ", ");
                        fprintf(ctx->output, "%s", summary.callers[c]);
                    }
                    fprintf(ctx->output, "\n");
                }
                if (summary.callee_count > 0) {
                    fprintf(ctx->output, ";   Calls: ");
                    for (size_t c = 0; c < summary.callee_count; c++) {
                        if (c > 0) fprintf(ctx->output, ", ");
                        fprintf(ctx->output, "%s", summary.callees[c]);
                    }
                    fprintf(ctx->output, "\n");
                }
                if (summary.rom_count > 0) {
                    fprintf(ctx->output, ";   ROM: ");
                    for (size_t c = 0; c < summary.rom_count; c++) {
                        if (c > 0) fprintf(ctx->output, ", ");
                        fprintf(ctx->output, "%s", summary.rom_calls[c]);
                    }
                    fprintf(ctx->output, "\n");
                }
                if (summary.hw_count > 0) {
                    fprintf(ctx->output, ";   Hardware: ");
                    for (size_t c = 0; c < summary.hw_count; c++) {
                        if (c > 0) fprintf(ctx->output, ", ");
                        fprintf(ctx->output, "%s", summary.hw_accesses[c]);
                    }
                    fprintf(ctx->output, "\n");
                }
                if (summary.key_count > 0) {
                    fprintf(ctx->output, ";   Keys: ");
                    for (size_t c = 0; c < summary.key_count; c++) {
                        if (c > 0) fprintf(ctx->output, ", ");
                        fprintf(ctx->output, "%s", summary.key_checks[c]);
                    }
                    fprintf(ctx->output, "\n");
                }

                /* Pass 3C: Stack frame / register preservation info */
                frame_info_t *frame = get_stack_frame(ctx, addr);
                if (frame && frame->type != FRAME_NONE) {
                    bool has_saves = frame->saves_a || frame->saves_x ||
                                     frame->saves_y || frame->saves_dp || frame->saves_b;
                    if (has_saves) {
                        fprintf(ctx->output, ";   Preserves:");
                        if (frame->saves_a)  fprintf(ctx->output, " A");
                        if (frame->saves_x)  fprintf(ctx->output, " X");
                        if (frame->saves_y)  fprintf(ctx->output, " Y");
                        if (frame->saves_dp) fprintf(ctx->output, " D");
                        if (frame->saves_b)  fprintf(ctx->output, " B");
                        fprintf(ctx->output, "\n");
                    }
                    if (frame->local_size > 0) {
                        fprintf(ctx->output, ";   Locals: %u bytes\n", frame->local_size);
                    }
                }

                fprintf(ctx->output, "; ---------------------------------------------------------------------------\n");
            }
        }

        /* Check if this is a loop header (Sprint 6.1: NORMAL+ verbosity)
         * Suppress when a function separator/header was already emitted at
         * this address -- the function header provides sufficient structural
         * context, and the "loop starts here" annotation is almost certainly
         * a false positive caused by a back-edge into the function entry. */
        if (verbosity_allows_loops(ctx) && !func_entry_at_this_addr) {
            const loop_info_t *loop = find_loop_at(ctx, addr);
            if (loop) {
                fprintf(ctx->output, "\n; === %s starts here",
                        loop_type_str(loop->type));
                /* Extended loop metadata (suppressed in clean mode) */
                if (!clean_mode(ctx) && loop->has_counter) {
                    if (loop->counter.reg >= 0x20 && loop->counter.reg < 0x7F)
                        fprintf(ctx->output, " (counter: %c", loop->counter.reg);
                    else
                        fprintf(ctx->output, " (counter: $%02X", (unsigned char)loop->counter.reg);
                    if (loop->counter.name[0]) {
                        fprintf(ctx->output, " '%s'", loop->counter.name);
                    }
                    if (loop->counter.init_value != 0 || loop->counter.end_value != 0) {
                        fprintf(ctx->output, ", range: %d..%d",
                                loop->counter.init_value, loop->counter.end_value);
                    }
                    if (loop->counter.step != 0 && loop->counter.step != 1 &&
                        loop->counter.step != -1) {
                        fprintf(ctx->output, ", step: %d", loop->counter.step);
                    }
                    if (loop->iteration_count > 0) {
                        fprintf(ctx->output, ", iters: %zu", loop->iteration_count);
                    }
                    fprintf(ctx->output, ")");
                } else if (!clean_mode(ctx) && loop->iteration_count > 0) {
                    fprintf(ctx->output, " (iters: %zu)", loop->iteration_count);
                }
                if (!clean_mode(ctx) && loop->nesting_level > 0) {
                    fprintf(ctx->output, " [nest:%u]", loop->nesting_level);
                }
                if (!clean_mode(ctx) && loop->is_inner) {
                    fprintf(ctx->output, " [inner]");
                }
                fprintf(ctx->output, " ===\n");
            }
        }

        /* Check if this is a function entry with signature (Sprint 6.1: BASIC+ verbosity).
         * Suppressed in --clean mode: for 6502 programs, "register -> A:X"
         * is true of every function and adds no information. */
        if (!clean_mode(ctx) && verbosity_allows_func_sig(ctx)) {
            func_signature_t *sig = get_func_signature(ctx, addr);
            if (sig && sig->confidence >= 50) {
                char func_comment[128];
                generate_func_comment(sig, func_comment, sizeof(func_comment));
                fprintf(ctx->output, "\n%s\n", func_comment);
                /* Also output C prototype if high confidence and NORMAL+ verbosity */
                if (!clean_mode(ctx) && sig->confidence >= 70 && ctx->options.verbosity_level >= 2) {
                    char proto[256];
                    generate_func_prototype(sig, proto, sizeof(proto));
                    fprintf(ctx->output, "; Proto: %s\n", proto);
                }
            }
        }

        /* Check for stack frame info at function entry (Sprint 6.1: NORMAL+ verbosity) */
        if (!clean_mode(ctx) && verbosity_allows_frame_info(ctx)) {
            frame_info_t *frame = get_stack_frame(ctx, addr);
            if (frame && frame->type != FRAME_NONE) {
                char frame_comment[128];
                int len = generate_frame_comment(frame, frame_comment, sizeof(frame_comment));
                if (len > 0) {
                    fprintf(ctx->output, "%s\n", frame_comment);
                }
            }
        }

        /* Check for calling convention at function entry (from func_analysis) */
        if (!clean_mode(ctx) && ctx->options.verbosity_level >= 2) {
            const func_info_t *fi = find_containing_func(ctx, addr);
            if (fi && fi->entry == addr && fi->call_conv != CALL_CONV_UNKNOWN) {
                const char *conv_str = NULL;
                switch ((call_conv_t)fi->call_conv) {
                    case CALL_CONV_C:         conv_str = "C"; break;
                    case CALL_CONV_PASCAL:     conv_str = "Pascal"; break;
                    case CALL_CONV_REGISTER:   conv_str = "register"; break;
                    case CALL_CONV_TOOLBOX:    conv_str = "Toolbox"; break;
                    case CALL_CONV_INTERRUPT:  conv_str = "interrupt"; break;
                    default: break;
                }
                if (conv_str) {
                    fprintf(ctx->output, "; Convention: %s", conv_str);
                    if (fi->is_leaf) fprintf(ctx->output, " (leaf)");
                    fprintf(ctx->output, "\n");
                }
            }
        }

        /* Check for liveness info at function entry (Sprint 6.1: ANNOTATED only) */
        if (!clean_mode(ctx) && verbosity_allows_liveness(ctx)) {
            liveness_result_t *liveness = get_liveness_result(ctx, addr);
            if (liveness) {
                char liveness_comment[128];
                int len = generate_liveness_comment(liveness, liveness_comment, sizeof(liveness_comment));
                if (len > 0) {
                    fprintf(ctx->output, "%s\n", liveness_comment);
                }
            }
        }

        /* Stack balance annotation at function entry (P1: NORMAL+ verbosity) */
        if (!clean_mode(ctx) && ctx->options.verbosity_level >= 2) {
            const func_info_t *fi = find_containing_func(ctx, addr);
            if (fi && fi->entry == addr) {
                const stack_analysis_t *sa = find_stack_analysis_for_func(ctx, addr);
                if (sa && sa->max_depth > 0) {
                    fprintf(ctx->output, "; Stack: %d bytes max", sa->max_depth);
                    if (!sa->is_balanced) fprintf(ctx->output, " [IMBALANCED]");
                    fprintf(ctx->output, "\n");
                }
            }
        }

        /* AI-suggested name at function entry */
        if (ctx->ai_func_names && ctx->func_sigs &&
            ctx->options.verbosity_level >= 2) {
            for (size_t si = 0; si < ctx->func_sig_count; si++) {
                if (ctx->func_sigs[si].entry_addr == addr &&
                    ctx->ai_func_names[si]) {
                    fprintf(ctx->output, "; AI Name: %s\n",
                            ctx->ai_func_names[si]);
                    break;
                }
            }
        }

        /* AI purpose annotation at function entry */
        if (ctx->ai_func_descriptions && ctx->func_sigs &&
            ctx->options.verbosity_level >= 2) {
            for (size_t si = 0; si < ctx->func_sig_count; si++) {
                if (ctx->func_sigs[si].entry_addr == addr &&
                    ctx->ai_func_descriptions[si]) {
                    fprintf(ctx->output, "; Purpose: %s\n",
                            ctx->ai_func_descriptions[si]);
                    break;
                }
            }
        }

        } /* end if (!is_data) pre-instruction annotations */

        /* Open data region marker (after annotations, not before) */
        if (is_data && !in_data_region) {
            if (verbosity_allows_data_markers(ctx)) {
                /* Pre-scan to determine data region size and content.
                 * Uses byte_is_data_for_output(), the same decision the
                 * main loop makes -- this used to be a hand-copy of that
                 * ladder, which is how the two drifted. */
                size_t region_size = 0;
                size_t zero_count = 0;
                size_t string_bytes = 0;
                {
                    uint32_t scan = offset;
                    while (scan < ctx->data_size) {
                        /* Stop at segment boundaries */
                        if (multi_seg && cur_seg + 1 < ctx->seg_boundary_count &&
                            scan >= ctx->seg_boundaries[cur_seg + 1].offset)
                            break;
                        bool scan_data = byte_is_data_for_output(ctx, scan);
                        if (!scan_data) break;
                        if (ctx->data[scan] == 0x00) zero_count++;
                        uint8_t ch = ctx->data[scan] & 0x7F;
                        if (ch >= 0x20 && ch < 0x7F) string_bytes++;
                        region_size++;
                        scan++;
                    }
                }
                data_region_size = region_size;
                /* Suppress header for tiny regions (<=4 bytes) -- the DB
                 * directive is self-explanatory.  For medium regions (5-32
                 * bytes), emit a short separator.  For large regions (>32
                 * bytes), emit full header with size and content hint. */
                if (region_size > 32) {
                    fprintf(ctx->output, "\n; --- Data region (%zu bytes", region_size);
                    /* Add content hint for larger regions */
                    if (zero_count > region_size * 3 / 4)
                        fprintf(ctx->output, ", mostly zeros");
                    else if (string_bytes > region_size * 3 / 4)
                        fprintf(ctx->output, ", text data");
                    fprintf(ctx->output, ") ---\n");
                } else if (region_size > 4) {
                    fprintf(ctx->output, "\n; ---\n");
                }
                /* else: region_size <= 4, no header needed */
            } else {
                data_region_size = 0;  /* verbosity too low for pre-scan */
            }
            in_data_region = true;
            data_run = 0;
        }

        /* Check if this is explicitly data (via heuristics) */
        if (in_data_region) {
            /* Emit label if this address has a symbol (segment names, etc.) */
            const char *data_label = symtab_name_for_value(ctx->symbols, addr);
            if (data_label) {
                fprintf(ctx->output, "%s\n", data_label);
            }

            /* Check if this is a detected string — emit as ASC/DB directive */
            {
                const string_info_t *str = find_string_at(ctx, addr);
                /* Ledger DSM-45.  A detected string may not CROSS a segment
                 * boundary.  The instruction decoder already refuses to (DSM-29)
                 * and the byte-run emitter already stops at one; the string path
                 * did neither, so it emitted the next segment's opening bytes
                 * inside this segment's PROC.  `QD/cursor.asm`: `InitCursor` is
                 * $118..$193 and `GetItReady` starts at $194, and a 7-byte
                 * `DB`-plus-null run beginning at $191 carried four of
                 * `GetItReady`'s bytes across -- the two segments came back 128
                 * and 41 bytes against 124 and 45.  Rejecting the string leaves
                 * the bytes to the generic data emitter, which clamps. */
                if (str && multi_seg && cur_seg + 1 < ctx->seg_boundary_count &&
                    (size_t)offset + str->length >
                        (size_t)ctx->seg_boundaries[cur_seg + 1].offset)
                    str = NULL;
                /* DSM-33: do not let a string swallow a forced abs/BIT island
                 * or a relocated field (Epson `bit SpeDens` / `bmi` /
                 * `bit Vsizing` became DB "0n,."). */
                if (str && str->length > 0) {
                    for (size_t si = 0; si < str->length; si++) {
                        size_t bo = offset + si;
                        if (bo >= ctx->data_size) { str = NULL; break; }
                        if (si > 0 && ctx->is_code &&
                            (ctx->is_code[bo / 8] & (1u << (bo % 8)))) {
                            str = NULL; break;
                        }
                        if (si > 0) {
                            char nb[8];
                            uint8_t nsz = 0;
                            if (dsm51_reloc_field(ctx, bo, &nsz, nb, sizeof(nb))) {
                                str = NULL; break;
                            }
                            /* Ledger DSM-95: nor a LABEL.  One `DB "..."`
                             * line has no place to define it, so the name
                             * went undefined or became an orphan `EQU` of
                             * the flat address: `tl/loading`'s
                             * `toolNumTxt` is the last three characters of
                             * "This application needs Tool000", and three
                             * of its records were lost. */
                            if (symtab_name_for_value(ctx->symbols,
                                                      addr + (uint32_t)si)) {
                                str = NULL; break;
                            }
                        }
                    }
                }
                /* Require minimum 4 printable chars to avoid junk directives */
                size_t printable_len = 0;
                if (str) {
                    size_t s0 = (str->type == STRING_PASCAL) ? 1 : 0;
                    size_t s1 = str->length;
                    if (str->type == STRING_C || str->type == STRING_GS) s1--;
                    uint32_t soff = str->addr - ctx->base_address;
                    for (size_t si = s0; si < s1; si++) {
                        if (soff + si >= ctx->data_size) break;
                        uint8_t sc = ctx->data[soff + si] & 0x7F;
                        if (sc >= 0x20 && sc < 0x7F) printable_len++;
                    }
                }
                if (str && printable_len >= 4) {
                    /* Determine string body boundaries */
                    size_t body_start = 0;  /* offset within string data */
                    size_t body_end = str->length;

                    /* Pascal: first byte is length prefix */
                    if (str->type == STRING_PASCAL) {
                        fprintf(ctx->output, "            DB      $%02X",
                                ctx->data[offset]);
                        fprintf(ctx->output, " ; string length\n");
                        body_start = 1;
                    }
                    /* GS/OS: first two bytes are length prefix */
                    if (str->type == STRING_GS && offset + 1 < ctx->data_size) {
                        uint16_t gs_len = ctx->data[offset] |
                                          ((uint16_t)ctx->data[offset + 1] << 8);
                        fprintf(ctx->output, "            DW      $%04X", gs_len);
                        fprintf(ctx->output, " ; string length\n");
                        body_start = 2;
                    }
                    /* C/null-terminated: exclude trailing null from body */
                    if (str->type == STRING_C && body_end > 0) {
                        body_end--;  /* don't include null in ASC directive */
                    }

                    /* Emit string body as ASC (high-ASCII) or DB (low-ASCII).
                     * Split into runs of printable chars vs non-printable bytes. */
                    size_t si = body_start;
                    while (si < body_end && offset + si < ctx->data_size) {
                        /* Find run of printable chars */
                        size_t run_start = si;
                        while (si < body_end && offset + si < ctx->data_size) {
                            uint8_t c = ctx->data[offset + si] & 0x7F;
                            if (c < 0x20 || c >= 0x7F) break;
                            si++;
                        }
                        if (si > run_start) {
                            /* Emit printable run as string directive.
                             * Double-quote chars (0x22) can't appear inside
                             * a "..." string literal — emit them as hex DB.
                             * Determine ASC vs DB per sub-run based on actual
                             * byte values (not the string-level high_bit flag)
                             * to handle mixed high/low ASCII correctly. */
                            size_t j = run_start;
                            while (j < si) {
                                /* Find next sub-run without problematic chars.
                                 * Double-quote (") terminates string literals.
                                 * Semicolon (;) starts comments in the assembler,
                                 * even inside quoted strings — must emit as hex. */
                                size_t seg_start = j;
                                while (j < si) {
                                    uint8_t ch = ctx->data[offset + j] & 0x7F;
                                    if (ch == '"' || ch == ';') break;
                                    j++;
                                }
                                if (j > seg_start) {
                                    /* Check if this sub-run is consistently
                                     * high-ASCII or low-ASCII */
                                    bool seg_has_high = false, seg_has_low = false;
                                    for (size_t k = seg_start; k < j; k++) {
                                        if (ctx->data[offset + k] & 0x80)
                                            seg_has_high = true;
                                        else
                                            seg_has_low = true;
                                    }
                                    if (seg_has_high && seg_has_low) {
                                        /* Mixed high/low: emit as raw hex to
                                         * preserve exact byte values */
                                        fprintf(ctx->output, "            DB      ");
                                        for (size_t k = seg_start; k < j; k++) {
                                            if (k > seg_start)
                                                fprintf(ctx->output, ",");
                                            fprintf(ctx->output, "$%02X",
                                                    ctx->data[offset + k]);
                                        }
                                        fprintf(ctx->output, "\n");
                                    } else {
                                        const char *directive =
                                            seg_has_high ? "ASC" : "DB";
                                        fprintf(ctx->output, "            %-8s\"",
                                                directive);
                                        for (size_t k = seg_start; k < j; k++)
                                            fputc(ctx->data[offset + k] & 0x7F,
                                                  ctx->output);
                                        fprintf(ctx->output, "\"\n");
                                    }
                                }
                                /* Emit any problematic chars (double-quote,
                                 * semicolon) as hex to avoid assembler issues */
                                if (j < si) {
                                    uint8_t pch = ctx->data[offset + j] & 0x7F;
                                    if (pch == '"' || pch == ';') {
                                    size_t dq_start = j;
                                    while (j < si) {
                                        uint8_t qch = ctx->data[offset + j] & 0x7F;
                                        if (qch != '"' && qch != ';') break;
                                        j++;
                                    }
                                    fprintf(ctx->output, "            DB      ");
                                    for (size_t k = dq_start; k < j; k++) {
                                        if (k > dq_start) fprintf(ctx->output, ",");
                                        fprintf(ctx->output, "$%02X",
                                                ctx->data[offset + k]);
                                    }
                                    fprintf(ctx->output, "\n");
                                    }
                                }
                            }
                        }
                        /* Find run of non-printable bytes */
                        run_start = si;
                        while (si < body_end && offset + si < ctx->data_size) {
                            uint8_t c = ctx->data[offset + si] & 0x7F;
                            if (c >= 0x20 && c < 0x7F) break;
                            si++;
                        }
                        if (si > run_start) {
                            /* Emit non-printable bytes as DB */
                            fprintf(ctx->output, "            DB      ");
                            for (size_t j = run_start; j < si; j++) {
                                if (j > run_start) fprintf(ctx->output, ",");
                                fprintf(ctx->output, "$%02X",
                                        ctx->data[offset + j]);
                            }
                            fprintf(ctx->output, "\n");
                        }
                    }

                    /* Emit null terminator for C strings */
                    if (str->type == STRING_C && body_end < str->length) {
                        fprintf(ctx->output, "            DB      $00");
                        fprintf(ctx->output, " ; null terminator\n");
                    }

                    offset += str->length;
                    data_run += str->length;
                    continue;
                }
            }

            /* Check for GS/OS or ProDOS inline parameters */
            {
                call_site_t *inline_site = find_inline_call_at(ctx, addr);
                /* EXT-04: the inline block (GS/OS 6 bytes, ProDOS 3) must
                 * lie inside the image before its bytes are printed. */
                if (inline_site &&
                    !deasm_has_bytes(offset, inline_site->is_gsos_call ? 6u : 3u,
                                     ctx->data_size))
                    inline_site = NULL;
                if (inline_site) {
                    if (inline_site->is_gsos_call) {
                        /* GS/OS inline: 2-byte call number + 4-byte pBlock */
                        const gsos_call_t *call = symbol_lookup_gsos(inline_site->gsos_call_num);
                        if (ctx->options.show_addresses) {
                            fprintf(ctx->output, "%06X  ", addr);
                        }
                        if (ctx->options.show_bytes) {
                            fprintf(ctx->output, "%02X %02X       ",
                                    ctx->data[offset], ctx->data[offset + 1]);
                        }
                        fprintf(ctx->output, "            DW      $%04X", inline_site->gsos_call_num);
                        if (call) {
                            fprintf(ctx->output, " ; %s\n", call->name);
                        } else {
                            fprintf(ctx->output, " ; GS/OS call number\n");
                        }
                        if (ctx->options.show_addresses) {
                            fprintf(ctx->output, "%06X  ", addr + 2);
                        }
                        if (ctx->options.show_bytes && offset + 5 < ctx->data_size) {
                            fprintf(ctx->output, "%02X %02X %02X %02X",
                                    ctx->data[offset + 2], ctx->data[offset + 3],
                                    ctx->data[offset + 4], ctx->data[offset + 5]);
                        }
                        /* Ledger DSM-33.  Primary gsos.macros.src expands
                         * `_XxxGS &params` to:
                         *   jsl $E100A8
                         *   DC.B lo,hi          ; call number
                         *   DC.L &params        ; relocatable pBlock
                         * Emitting `ADRL $xxxxxxxx` forever dropped every
                         * R4 (cRELOC) and I4 (cINTERSEG) site on those
                         * inline GS/OS calls -- StdFile I4 into TheStrings
                         * pblocks, GetThePrefix R4 onto oldPrefs, FontMgr,
                         * MediaCtlTool, etc.  Same rule as DSM-51 / DSM-63:
                         * only name a field the object relocates here at
                         * exactly size 4; otherwise keep the absolute form.
                         * The address-table emitter already recovered the
                         * sibling `DW $200C / DL GetThePrefix_L4` shape on
                         * the same segment when this special-case did not
                         * fire; reuse dsm51_reloc_field so SEGREF and local
                         * labels both survive. */
                        {
                            char rbuf[96];
                            uint8_t rsz = 0;
                            const char *rop = dsm51_reloc_field(
                                ctx, (size_t)(offset + 2), &rsz,
                                rbuf, sizeof(rbuf));
                            if (rop && rsz == 4) {
                                fprintf(ctx->output, "            ADRL    %s",
                                        rop);
                            } else {
                                fprintf(ctx->output,
                                        "            ADRL    $%08X",
                                        inline_site->gsos_pblock);
                            }
                        }
                        fprintf(ctx->output, " ; parameter block\n");
                        offset += 6;
                        data_run += 6;
                    } else if (inline_site->is_prodos_call) {
                        /* ProDOS inline: 1-byte call number + 2-byte param address */
                        const prodos_call_t *call = symbol_lookup_prodos(inline_site->prodos_call_num);
                        if (ctx->options.show_addresses) {
                            fprintf(ctx->output, "%06X  ", addr);
                        }
                        if (ctx->options.show_bytes) {
                            fprintf(ctx->output, "%02X          ", ctx->data[offset]);
                        }
                        fprintf(ctx->output, "            DB      $%02X", inline_site->prodos_call_num);
                        if (call) {
                            fprintf(ctx->output, " ; %s\n", call->name);
                        } else {
                            fprintf(ctx->output, " ; MLI call number\n");
                        }
                        if (ctx->options.show_addresses) {
                            fprintf(ctx->output, "%06X  ", addr + 1);
                        }
                        if (ctx->options.show_bytes) {
                            fprintf(ctx->output, "%02X %02X       ",
                                    ctx->data[offset + 1], ctx->data[offset + 2]);
                        }
                        /* Ledger DSM-117.  DSM-33's rule for the ProDOS 8
                         * form (`jsr $BF00 / DC.B call / DC.W params`): the
                         * pointer is relocatable and the literal dropped it
                         * (BootLog16's OPEN and GET_FILE_INFO blocks). */
                        {
                            char rbuf[96];
                            uint8_t rsz = 0;
                            const char *rop = dsm51_reloc_field(
                                ctx, (size_t)(offset + 1), &rsz,
                                rbuf, sizeof(rbuf));
                            if (rop && rsz == 2)
                                fprintf(ctx->output, "            DW      %s", rop);
                            else
                                fprintf(ctx->output, "            DW      $%04X",
                                        inline_site->prodos_param_addr);
                        }
                        fprintf(ctx->output, " ; parameter block\n");
                        offset += 3;
                        data_run += 3;
                    } else {
                        /* Generic inline parameters (e.g., TSX+LDA $0103,X idiom).
                         * Emit as DW for 2-byte params, or DB for other sizes. */
                        size_t param_size = inline_site->inline_param_size;
                        if (param_size == 2 && offset + 1 < ctx->data_size) {
                            uint16_t word_val = (uint16_t)ctx->data[offset] |
                                                ((uint16_t)ctx->data[offset + 1] << 8);
                            if (ctx->options.show_addresses) {
                                fprintf(ctx->output, "%06X  ", addr);
                            }
                            if (ctx->options.show_bytes) {
                                fprintf(ctx->output, "%02X %02X       ",
                                        ctx->data[offset], ctx->data[offset + 1]);
                            }
                            /* Try to resolve as a symbol or ROM equate.
                             *
                             * Ledger DSM-63.  Guarded by the object's own
                             * relocation cover, which is DSM-39's rule: a value
                             * that MATCHES a symbol's address is not thereby an
                             * address.  This emitter had no such guard, so any
                             * inline parameter whose stored word happened to
                             * equal some label's address was emitted as that
                             * label -- and reassembled into a live `$F5`
                             * pointer where the original held a constant.
                             *
                             * It is also the mechanism behind DSM-57's seeding
                             * half: seeding four-byte relocation TARGETS
                             * creates more labels, more stored words then
                             * collide with one, and the fabrications that
                             * appear are all `F5 size=2` -- two-byte data, not
                             * the four-byte fields being seeded. */
                            {
                                const char *sym =
                                    disasm_bytes_unrelocated(ctx, addr, 2)
                                    ? NULL
                                    : symtab_name_for_value(ctx->symbols, word_val);
                                if (!sym) {
                                    /* Try ROM equate lookup for external addresses */
                                    sym = prodos8_rom_name(word_val);
                                }
                                if (sym) {
                                    fprintf(ctx->output, "            DW      %s", sym);
                                } else {
                                    fprintf(ctx->output, "            DW      $%04X", word_val);
                                }
                            }
                            fprintf(ctx->output, " ; inline param\n");
                            offset += 2;
                            data_run += 2;
                        } else {
                            /* Check if inline param is a high-ASCII string */
                            bool is_inline_string = false;
                            if (param_size >= 4) {
                                size_t ha_count = 0;
                                for (size_t j = 0; j < param_size && offset + j < ctx->data_size; j++) {
                                    uint8_t b = ctx->data[offset + j];
                                    if ((b >= 0xA0 && b <= 0xFE) || b == 0x8D ||
                                        b == 0x87 || b == 0x00)
                                        ha_count++;
                                }
                                if (ha_count * 100 / param_size > 80)
                                    is_inline_string = true;
                            }
                            if (is_inline_string) {
                                /* Emit as ASC directives, splitting at CR/BEL/null */
                                size_t j = 0;
                                while (j < param_size && offset + j < ctx->data_size) {
                                    uint8_t b = ctx->data[offset + j];
                                    if (b == 0x8D) {
                                        fprintf(ctx->output,
                                                "            DB      $8D ; CR\n");
                                        j++;
                                    } else if (b == 0x87) {
                                        fprintf(ctx->output,
                                                "            DB      $87 ; BEL\n");
                                        j++;
                                    } else if (b == 0x00) {
                                        fprintf(ctx->output,
                                                "            DB      $00 ; null terminator\n");
                                        j++;
                                    } else if (b >= 0xA0 && b <= 0xFE) {
                                        /* Collect printable high-ASCII run, but
                                         * break at semicolon ($BB) and double-quote
                                         * ($A2) which cause assembler issues */
                                        if ((b & 0x7F) == ';' || (b & 0x7F) == '"') {
                                            fprintf(ctx->output,
                                                    "            DB      $%02X\n", b);
                                            j++;
                                        } else {
                                        size_t seg_start = j;
                                        while (j < param_size && offset + j < ctx->data_size) {
                                            uint8_t rb = ctx->data[offset + j];
                                            if (rb >= 0xA0 && rb <= 0xFE &&
                                                (rb & 0x7F) != ';' && (rb & 0x7F) != '"')
                                                j++;
                                            else
                                                break;
                                        }
                                        fprintf(ctx->output,
                                                "            ASC     \"");
                                        for (size_t k = seg_start; k < j; k++)
                                            fputc(ctx->data[offset + k] & 0x7F,
                                                  ctx->output);
                                        fprintf(ctx->output, "\"\n");
                                        }
                                    } else {
                                        /* Non-printable byte */
                                        fprintf(ctx->output,
                                                "            DB      $%02X\n", b);
                                        j++;
                                    }
                                }
                            } else {
                                /* Emit as individual bytes */
                                size_t j;
                                for (j = 0; j < param_size && offset + j < ctx->data_size; j++) {
                                    if (ctx->options.show_addresses) {
                                        fprintf(ctx->output, "%06X  ", addr + (uint32_t)j);
                                    }
                                    if (ctx->options.show_bytes) {
                                        fprintf(ctx->output, "%02X          ",
                                                ctx->data[offset + j]);
                                    }
                                    fprintf(ctx->output, "            DB      $%02X",
                                            ctx->data[offset + j]);
                                    if (j == 0) {
                                        fprintf(ctx->output, " ; inline param (%zu byte%s)",
                                                param_size, param_size == 1 ? "" : "s");
                                    }
                                    fprintf(ctx->output, "\n");
                                }
                            }
                            offset += (uint32_t)param_size;
                            data_run += (uint32_t)param_size;
                        }
                    }
                    continue;
                }
            }

            /* Check for address/pointer table structures in data regions.
             * Detects: (1) known jump table data, (2) 3+ consecutive 16-bit
             * values that resolve to known symbol addresses. Emits DW with
             * symbolic labels for round-trip correct, readable output. */
            {
                /* Check if this is a known jump table's data address */
                const jump_table_t *jt_data = NULL;
                if (ctx->jump_tables) {
                    for (int ji = 0; ji < ctx->jump_table_count; ji++) {
                        if (ctx->jump_tables[ji].table_addr == addr) {
                            jt_data = &ctx->jump_tables[ji];
                            break;
                        }
                    }
                }

                if (jt_data && jt_data->target_count >= 2) {
                    /* Emit known jump table with resolved targets */
                    fprintf(ctx->output, "; Jump table (%d entries)\n",
                            jt_data->target_count);
                    for (int ji = 0; ji < jt_data->target_count; ji++) {
                        size_t entry_off = offset + (size_t)ji * jt_data->entry_size;
                        if (entry_off + jt_data->entry_size > ctx->data_size) break;
                        /* Ledger DSM-58, second site.  There are TWO table
                         * emitters, and fixing only the address table left
                         * `StdFile/sf.asm` referencing `loc_000072`, which sits
                         * inside a JUMP table -- so the name was still defined
                         * nowhere and deasmiigs still refused its own output.
                         * An entry something points at must carry its label.
                         *
                         * `ji > 0` is deliberate: entry 0 is the table's own
                         * start, already labelled by the enclosing data-region
                         * emitter, and emitting it here would define it twice.
                         */
                        if (ji > 0) {
                            const char *jlab = symtab_name_for_value(
                                ctx->symbols,
                                ctx->base_address + (uint32_t)entry_off);
                            if (jlab) fprintf(ctx->output, "%s\n", jlab);
                        }
                        /* Ledger DSM-07.  Emit what the IMAGE holds, not the
                         * resolved address: for an RTS dispatch the stored value
                         * is target-1 (RTS pops the address and adds one), and
                         * writing the resolved value back made a table reading
                         * `2F 20 31 20 33 20` reassemble as `30 20 32 20 34 20`
                         * -- the round trip broken by one byte per entry.
                         *
                         * The symbol is still looked up by the RESOLVED address,
                         * because that is the label a reader wants to see, and
                         * emitted as `sym-1`, which assembles back to the
                         * original bytes. */
                        uint32_t target = jt_data->targets[ji];
                        uint32_t stored = jt_data->raw_targets[ji];
                        /* Ledger DSM-48.  The JUMP-table emitter never received the
                         * two guards the address-table emitter has, and it is the
                         * path that emits most far pointers in real objects.
                         *
                         * DSM-39: an entry the object does not relocate is a
                         * CONSTANT, and naming it invents a pointer.  DSM-46: the
                         * stored value is SEGMENT-RELATIVE, so its symbol lives at
                         * `seg_base + v`, not at that offset from the start of the
                         * image.  `StdFile/sf.asm` had both: an 8-entry table at
                         * $69 whose bytes carry no relocation at all, emitted as
                         * `DW DIalogTable` / `DW loc_001900` and reassembled to
                         * $0000 -- the last module in the corpus whose code did not
                         * round-trip. */
                        /* Ledger DSM-67 was tried here too and measured WORSE:
                         * invented 170 -> 171, nothing else moving.  Declining a
                         * name should emit a literal and so relocate less, which
                         * makes the direction surprising and the reason unknown;
                         * the likeliest candidate is that `intraseg_sites` holds
                         * only shift-0 records, so a shifted one at this offset
                         * reads as "no record starts here" and a legitimate name
                         * is declined.  Not landed: the rule is right for the
                         * ADDRESS table and is not a blanket win. */
                        /* Ledger DSM-94: an entry filled from an import holds a
                         * placeholder, and naming that local invents a pointer
                         * (`DW CMDispatch` for five `DC I2'simp_proc'`); the
                         * name is in the record, which dsm51_reloc_field spells. */
                        const char *sym =
                            (disasm_bytes_unrelocated(
                                 ctx, ctx->base_address + (uint32_t)entry_off,
                                 jt_data->entry_size) ||
                             disasm_extern_at(
                                 ctx, ctx->base_address + (uint32_t)entry_off,
                                 jt_data->entry_size))
                            ? NULL
                            : dw_seg_local(ctx, target, cur_seg_base, cur_seg_end);
                        const char *adj = jt_data->rts_dispatch ? "-1" : "";
                        if (ctx->options.show_addresses) {
                            fprintf(ctx->output, "%06X  ",
                                    ctx->base_address + (uint32_t)entry_off);
                        }
                        if (ctx->options.show_bytes) {
                            if (jt_data->entry_size == 2)
                                fprintf(ctx->output, "%02X %02X       ",
                                        ctx->data[entry_off],
                                        ctx->data[entry_off + 1]);
                            else if (jt_data->entry_size == 3)
                                fprintf(ctx->output, "%02X %02X %02X    ",
                                        ctx->data[entry_off],
                                        ctx->data[entry_off + 1],
                                        ctx->data[entry_off + 2]);
                            else
                                fprintf(ctx->output, "            ");
                        }
                        {
                            char sr[96];
                            const char *srr = segref_for_entry(
                                ctx, entry_off, jt_data->entry_size, stored,
                                sr, sizeof(sr));
                            if (srr) {
                                fprintf(ctx->output, "            %s      %s\n",
                                        jt_data->entry_size <= 2 ? "DW" : "DL", srr);
                                continue;
                            }
                        }
                        if (jt_data->entry_size <= 2) {
                            /* Same dsm51 preference as address-table path. */
                            uint8_t fsz = 0;
                            char fbuf[96];
                            const char *fop = NULL;
                            if (!sym) {
                                fop = dsm51_reloc_field(
                                    ctx, entry_off, &fsz, fbuf, sizeof(fbuf));
                                if (fop && fsz != 2) fop = NULL;
                            }
                            if (sym)
                                fprintf(ctx->output, "            DW      %s%s\n", sym, adj);
                            else if (fop)
                                fprintf(ctx->output, "            DW      %s\n", fop);
                            else
                                fprintf(ctx->output, "            DW      $%04X\n",
                                        stored & 0xFFFF);
                        } else {
                            uint8_t fsz = 0;
                            char fbuf[96];
                            const char *fop = NULL;
                            if (!sym) {
                                fop = dsm51_reloc_field(
                                    ctx, entry_off, &fsz, fbuf, sizeof(fbuf));
                                if (fop && fsz != jt_data->entry_size) fop = NULL;
                            }
                            if (sym)
                                fprintf(ctx->output, "            DL      %s%s\n", sym, adj);
                            else if (fop)
                                fprintf(ctx->output, "            DL      %s\n", fop);
                            else
                                fprintf(ctx->output, "            DL      $%06X\n",
                                        stored & 0xFFFFFF);
                        }
                    }
                    size_t tbl_bytes = (size_t)jt_data->target_count *
                                       jt_data->entry_size;
                    offset += (uint32_t)tbl_bytes;
                    data_run += tbl_bytes;
                    continue;
                }

                /* Detect address/pointer table: 3+ consecutive 16-bit values
                 * that resolve to known symbols OR point to code within binary. */
                if (offset + 5 < ctx->data_size) {
                    size_t ptr_count = 0;
                    uint32_t bin_start = ctx->base_address;
                    uint32_t bin_end = ctx->base_address + (uint32_t)ctx->data_size;
                    while (ptr_count < 128) {
                        size_t entry_off = offset + ptr_count * 2;
                        if (entry_off + 1 >= ctx->data_size) break;
                        /* Segment boundary */
                        if (multi_seg && cur_seg + 1 < ctx->seg_boundary_count &&
                            (uint32_t)entry_off >=
                                ctx->seg_boundaries[cur_seg + 1].offset)
                            break;
                        /* Code boundary.  Ledger DSM-101: except where a
                         * two-byte record STARTS at this entry, with none on
                         * its odd byte, after at least one entry.  The byte
                         * before it is the previous entry's high byte, not an
                         * opcode, so no instruction can own that record;
                         * the tracer's paint is wrong.  NoteOn `VGtbl` ended
                         * after eight of thirteen `DC.W` entries and the
                         * ninth decoded as `sei` over its own cRELOC. */
                        if (ctx->is_code &&
                            (ctx->is_code[entry_off / 8] &
                             (1 << (entry_off % 8)))) {
                            bool rec_entry = ptr_count > 0 && ctx->rec_start_size &&
                                entry_off + 1 < ctx->data_size &&
                                ctx->rec_start_size[entry_off] == 2 &&
                                ctx->rec_start_size[entry_off + 1] == 0;
                            if (!rec_entry) break;
                        }
                        /* Label boundary (stop if a new label starts mid-table) */
                        if (ptr_count > 0) {
                            const char *lbl = symtab_name_for_value(
                                ctx->symbols,
                                ctx->base_address + (uint32_t)entry_off);
                            if (lbl) break;
                        }

                        /* Ledger DSM-40.  The check above only ever looks at EVEN
                         * offsets, because the scan advances two bytes at a time --
                         * so a label at an odd address INSIDE an entry is invisible,
                         * the entry is emitted as one `DW`, and nothing defines the
                         * label.  Every reference to it then names a symbol the
                         * source never declares, which deasmiigs' own gate (DSM-26)
                         * catches only after the fact: it refuses the decompile.
                         * `WindMgr/NewCalls.asm` is the instance -- `data_0007D1`
                         * sits inside the `DW` at $0007D0 and is referenced twice.
                         * Ending the table here drops the remaining bytes into the
                         * generic data emitter, which does split at labels. */
                        if (symtab_name_for_value(
                                ctx->symbols,
                                ctx->base_address + (uint32_t)entry_off + 1))
                            break;
                        /* Ledger DSM-85, second use.  A record of another size
                         * starting at this entry, or any record starting on its
                         * odd byte, means these are not two-byte entries: a
                         * table of three-byte pointers read two bytes at a time
                         * came out as `DW` pairs with its `size=3` records lost
                         * (`DialogMgr` `GeneralAlert`, 19 of the classified
                         * misses).  Stop here; the byte-run emitter names a
                         * three-byte field as `ADR`.  Size 4 stays: DSM-69
                         * emits it as `DL`. */
                        if (ctx->rec_start_size) {
                            uint8_t r0 = ctx->rec_start_size[entry_off];
                            uint8_t r1 = (entry_off + 1 < ctx->data_size)
                                         ? ctx->rec_start_size[entry_off + 1] : 0;
                            if ((r0 && r0 != 2 && r0 != 4) || r1) break;

                            /* Audit 2026-10-25 (reloc_fidelity: IW Draftprocs+0x81,
                             * the last MISSING site).  A table that STARTS at a record
                             * is a table of relocated pointers -- an object file emits
                             * a record for every address word it stores -- so an entry
                             * with NO record is a constant, not a pointer, however
                             * well its value happens to point at known code.  Without
                             * this, the bytes F0 13 4A 2C after a relocated word
                             * were accepted as DW $13F0 / DW $2C4A (both values land
                             * on code), swallowing the 2C of a BIT abs whose operand
                             * is a SUPER-carried relocation: the record was lost.  Raw
                             * binaries (no records at the first entry) are unchanged. */
                            if (ptr_count > 0 && r0 == 0 &&
                                ctx->rec_start_size[offset] != 0) break;
                        }
                        /* Read 16-bit LE value and check for known symbol
                         * OR value pointing to code region within the binary */
                        uint16_t val = ctx->data[entry_off] |
                                       ((uint16_t)ctx->data[entry_off + 1] << 8);
                        /* DSM-46: same address space as the emission below, or
                         * the scan accepts entries the emitter cannot name. */
                        const char *sym = dw_seg_local(ctx, (uint32_t)val,
                                                       cur_seg_base, cur_seg_end);
                        if (!sym) {
                            /* Accept if value points into binary's code region */
                            bool in_binary = (val >= bin_start && val < bin_end);
                            bool is_code_target = false;
                            if (in_binary && ctx->is_code) {
                                size_t target_off = val - bin_start;
                                is_code_target = (ctx->is_code[target_off / 8] &
                                                  (1 << (target_off % 8))) != 0;
                            }
                            if (!in_binary || !is_code_target) break;
                        }
                        ptr_count++;
                    }

                    if (ptr_count >= 3) {
                        /* Emit address table with symbolic DW references */
                        fprintf(ctx->output, "; Address table (%zu entries)\n",
                                ptr_count);
                        for (size_t pi = 0; pi < ptr_count; pi++) {
                            size_t entry_off = offset + pi * 2;
                            /* Ledger DSM-69: emit the four-byte field the object
                             * declares, rather than declining it (DSM-67) and
                             * losing the site.  Size 4 only -- a three-byte field
                             * does not divide into two-byte entries. */
                            {
                                char wbuf[96];
                                const char *wref = NULL;
                                /* `pi + 1 < ptr_count` is the guard that was
                                 * missing: a four-byte field consumes the NEXT
                                 * table entry, so it must not start on the last
                                 * one.  Without it `appletalk` emitted two DLs
                                 * (8 bytes) where the table holds three DWs
                                 * (6 bytes) -- an overrun past the table's end,
                                 * reported as `differs_mid_instruction`.  The
                                 * data-size check below bounds the BUFFER; this
                                 * bounds the TABLE. */
                                if (pi + 1 < ptr_count &&
                                    entry_off + 4 <= ctx->data_size &&
                                    !dsm27_is_code(ctx, (uint32_t)entry_off) &&
                                    !dsm27_is_code(ctx, (uint32_t)entry_off + 2) &&
                                    (dsm67_record_starts_here(
                                         ctx, ctx->base_address + (uint32_t)entry_off, 4) ||
                                     disasm_extern_at(
                                         ctx, ctx->base_address + (uint32_t)entry_off, 4))) {
                                    uint32_t st4 = 0;
                                    for (uint8_t b = 0; b < 4; b++)
                                        st4 |= (uint32_t)ctx->data[entry_off + b] << (8 * b);
                                    wref = segref_for_entry(ctx, entry_off, 4, st4,
                                                            wbuf, sizeof(wbuf));
                                    /* Ledger DSM-84.  DSM-69 emitted the four-byte
                                     * field only when it was INTERSEGMENT; a
                                     * same-segment `cRELOC size=4` here fell through
                                     * to two `DW` lines and lost its record -- 382
                                     * of the corpus's 1851 missing sites, the
                                     * largest single class, every one a `DL label`
                                     * in a pointer table. Same guards as DSM-52. */
                                    /* Ledger DSM-94: a `DC A4'Import'` in the table. */
                                    if (!wref) {
                                        uint8_t xsz = 0;
                                        if (disasm_extern_at(
                                                ctx, ctx->base_address + (uint32_t)entry_off, 4) &&
                                            dsm51_reloc_field(ctx, entry_off, &xsz,
                                                              wbuf, sizeof(wbuf)) &&
                                            xsz == 4)
                                            wref = wbuf;
                                    }
                                    if (!wref) {
                                        const struct intraseg_site *is4 =
                                            disasm_intraseg_at(
                                                ctx, ctx->base_address + (uint32_t)entry_off, 4);
                                        if (is4 && site_stored(is4) == st4) {
                                            const char *nm4 = symtab_name_for_value(
                                                ctx->symbols, ctx->base_address + is4->tflat);
                                            if (nm4 && disasm_name_suppressed(ctx, nm4)) nm4 = NULL;
                                            if (nm4) {
                                                snprintf(wbuf, sizeof(wbuf), "%s", nm4);
                                                wref = wbuf;
                                            }
                                        }
                                    }
                                    /* Ledger DSM-100.  No name AT the target:
                                     * Setup's tool call tables hold `dc.L
                                     * TLBootInit-1` for an RTL dispatch, and the
                                     * byte before a label has no name.  The
                                     * byte-run emitter already spells such a field
                                     * `name-1` or anchor+$delta; ask it here too,
                                     * accepting only a four-byte answer, or the
                                     * entry fell to two `DW`s and lost its
                                     * record. */
                                    if (!wref) {
                                        uint8_t xsz = 0;
                                        if (dsm51_reloc_field(ctx, entry_off, &xsz,
                                                              wbuf, sizeof(wbuf)) &&
                                            xsz == 4)
                                            wref = wbuf;
                                    }
                                }
                                if (wref) {
                                    fprintf(ctx->output, "            DL      %s\n", wref);
                                    pi += 1;
                                    continue;
                                }
                            }
                            /* Ledger DSM-58.  A table entry can be the target
                             * of something else -- a branch, or a relocation
                             * site seeded by DSM-54 -- and this emitter never
                             * printed a label for its own entries.  The name
                             * was then substituted at the referring site and
                             * defined NOWHERE, so deasmiigs refused its own
                             * output rather than emit a reference the assembler
                             * would quietly resolve to 0.
                             *
                             * Emitted before the address/bytes prefixes: those
                             * print without a newline, so a label after them
                             * would land in the listing's address column and
                             * leave the DW line with no address of its own.
                             */
                            if (pi > 0) {
                                const char *elab = symtab_name_for_value(
                                    ctx->symbols,
                                    ctx->base_address + (uint32_t)entry_off);
                                if (elab) fprintf(ctx->output, "%s\n", elab);
                            }
                            uint16_t val = ctx->data[entry_off] |
                                ((uint16_t)ctx->data[entry_off + 1] << 8);
                            /* Ledger DSM-39: unrelocated table bytes stay
                             * absolute via the absnum fallback below.
                             * Relocated spelling uses dsm51_reloc_field
                             * (Label-1 / landable / anchor+$delta). */
                            if (ctx->options.show_addresses) {
                                fprintf(ctx->output, "%06X  ",
                                    ctx->base_address + (uint32_t)entry_off);
                            }
                            if (ctx->options.show_bytes) {
                                fprintf(ctx->output, "%02X %02X       ",
                                    ctx->data[entry_off],
                                    ctx->data[entry_off + 1]);
                            }
                            char asr[96];
                            const char *asrr = segref_for_entry(
                                ctx, entry_off, 2, (uint32_t)val, asr, sizeof(asr));
                            /* Ledger DSM-80, in tables: a `shift=-16` cRELOC
                             * here is the BANK WORD of an address (`DC I2'^x'`),
                             * spelled `DW ^Label` -- for a target the emitter
                             * lands on, since `^` of an orphan EQU is 0. */
                            const char *bwn = NULL;
                            {
                                const struct intraseg_site *bw = disasm_bankword_at(
                                    ctx, ctx->base_address + (uint32_t)entry_off, 2);
                                if (bw && (site_stored(bw) & 0xFFFF) == val && ctx->landable &&
                                    bw->tflat < ctx->data_size &&
                                    (ctx->landable[bw->tflat / 8] & (1u << (bw->tflat % 8)))) {
                                    bwn = symtab_name_for_value(
                                        ctx->symbols, ctx->base_address + bw->tflat);
                                    if (bwn && disasm_name_suppressed(ctx, bwn)) bwn = NULL;
                                }
                            }
                            /* DSM-33 SUPER/non-SUPER address-table: prefer
                             * dsm51_reloc_field (Label-1 / landable name /
                             * landable anchor+$delta) over bare dw_seg_local.
                             * Orphan EQU names from dw_seg_local assemble
                             * absolute and drop cRELOC/SUPER (MISC.TOOLS
                             * data_0012D6 archetype); absnum fallback drops
                             * the same when no landable name exists at the
                             * stored offset (SANE jump-table $025B archetype). */
                            {
                                uint8_t fsz = 0;
                                char fbuf[96];
                                const char *fop = dsm51_reloc_field(
                                    ctx, entry_off, &fsz, fbuf, sizeof(fbuf));
                                if (fop && fsz != 2) fop = NULL;
                                if (asrr)
                                    fprintf(ctx->output,
                                        "            DW      %s\n", asrr);
                                else if (bwn)
                                    fprintf(ctx->output,
                                        "            DW      ^%s\n", bwn);
                                else if (fop)
                                    fprintf(ctx->output,
                                        "            DW      %s\n", fop);
                                else
                                    /* Do not fall back to bare dw_seg_local:
                                     * orphan EQU names drop cRELOC/SUPER. */
                                    fprintf(ctx->output,
                                        "            DW      $%04X\n", val);
                            }
                        }
                        offset += (uint32_t)(ptr_count * 2);
                        data_run += ptr_count * 2;
                        continue;
                    }
                }
            }

            /* Inline high-ASCII string detection — fallback for data regions.
             * When find_string_at() misses (e.g., string spans code/data
             * boundary), scan the current bytes for high-ASCII runs and
             * emit as ASC directives directly.
             * Allow $8D (CR) and $87 (BEL) as embedded control chars
             * within high-ASCII strings — both are legitimate Apple II
             * string controls. */
            {
                uint8_t hb = ctx->data[offset];
                if (IS_HIGH_PRINTABLE(hb) || hb == 0x8D || hb == 0x87) {
                    size_t ha_run = 0;
                    size_t distinct = 0;
                    uint8_t seen[256] = {0};
                    while (offset + ha_run < ctx->data_size) {
                        /* Ledger DSM-45.  The SECOND string path -- the fallback
                         * high-ASCII scan, used when find_string_at misses -- needs
                         * the same segment-boundary stop as the first, or it runs
                         * the next segment's opening bytes into this one's PROC.
                         * Fixing only the find_string_at path left a fixture that
                         * still moved 7 bytes across, which is how this one
                         * surfaced. */
                        if (multi_seg && cur_seg + 1 < ctx->seg_boundary_count &&
                            offset + ha_run >=
                                (size_t)ctx->seg_boundaries[cur_seg + 1].offset)
                            break;
                        uint8_t rc = ctx->data[offset + ha_run];
                        if (IS_HIGH_PRINTABLE(rc) || rc == 0x8D || rc == 0x87) {
                            if (!seen[rc]) { seen[rc] = 1; distinct++; }
                            ha_run++;
                        } else {
                            break;
                        }
                    }
                    /* Check for null terminator */
                    bool ha_null = (offset + ha_run < ctx->data_size &&
                                    ctx->data[offset + ha_run] == 0x00);
                    /* Content-quality filter: reject runs containing
                     * lowercase/backtick ($E0-$FA) — these are 6502
                     * opcodes, not Apple II text (always uppercase). */
                    bool ha_has_lc = false;
                    for (size_t qi = 0; qi < ha_run; qi++) {
                        uint8_t qc = ctx->data[offset + qi];
                        if (qc >= 0xE0 && qc <= 0xFA) ha_has_lc = true;
                    }
                    /* Require 6+ bytes, 3+ distinct values, null
                     * terminator, and no lowercase. */
                    if (ha_run >= 6 && distinct >= 3 && ha_null &&
                        !ha_has_lc) {
                        /* Emit as ASC segments, splitting at $8D (CR)
                         * and $87 (BEL) which can't appear in string
                         * literals. */
                        size_t k = 0;
                        while (k < ha_run) {
                            uint8_t cc = ctx->data[offset + k];
                            if (cc == 0x8D) {
                                fprintf(ctx->output,
                                        "            DB      $8D ; CR\n");
                                k++;
                            } else if (cc == 0x87) {
                                fprintf(ctx->output,
                                        "            DB      $87 ; BEL\n");
                                k++;
                            } else if ((cc & 0x7F) == ';' || (cc & 0x7F) == '"') {
                                /* Semicolon/double-quote: emit as hex to
                                 * avoid assembler comment/string issues */
                                fprintf(ctx->output,
                                        "            DB      $%02X\n", cc);
                                k++;
                            } else {
                                /* Find printable segment (no $8D/$87/;/") */
                                size_t seg_start = k;
                                while (k < ha_run) {
                                    uint8_t sc = ctx->data[offset + k];
                                    if (sc == 0x8D || sc == 0x87 ||
                                        (sc & 0x7F) == ';' || (sc & 0x7F) == '"')
                                        break;
                                    k++;
                                }
                                if (k > seg_start) {
                                    fprintf(ctx->output,
                                            "            ASC     \"");
                                    for (size_t j = seg_start; j < k; j++)
                                        fputc(ctx->data[offset + j] & 0x7F,
                                              ctx->output);
                                    fprintf(ctx->output, "\"\n");
                                }
                            }
                        }
                        offset += (uint32_t)ha_run;
                        data_run += ha_run;
                        if (ha_null) {
                            fprintf(ctx->output,
                                    "            DB      $00 ; null terminator\n");
                            offset++;
                            data_run++;
                        }
                        continue;
                    }
                }
            }

            {
                char brl_buf[300];
                if (dsm156_brl_relexpr(ctx, offset, brl_buf, sizeof(brl_buf))) {
                    fprintf(ctx->output, "            brl     %s\n", brl_buf);
                    offset += 3;
                    data_run += 3;
                    continue;
                }
                const char *bmn = dsm140_bcc_relexpr(ctx, offset, brl_buf,
                                                     sizeof(brl_buf));
                if (bmn) {                                   /* DSM-140 */
                    fprintf(ctx->output, "            %s     %s\n", bmn, brl_buf);
                    offset += 2;
                    data_run += 2;
                    continue;
                }
            }

            /* Ledger DSM-51: a relocated field must not be swallowed by a
             * `DB` run, which carries no relocation.  Emit it as the directive
             * of its own width with an `&SEGREF` operand -- same bytes, and the
             * INTERSEG record comes back on reassembly.  `ADR` is the 3-byte
             * form and only started relocating in ASM-56. */
            {
                char sr_buf[128];
                uint8_t sr_size = 0;
                if (dsm51_reloc_field(ctx, offset, &sr_size,
                                      sr_buf, sizeof(sr_buf))) {
                    fprintf(ctx->output, "            %s      %s\n",
                            sr_size == 4 ? "DL " :
                            sr_size == 3 ? "ADR" : "DW ", sr_buf);
                    offset += sr_size;
                    data_run += sr_size;
                    continue;
                }
            }

            /* Group consecutive data bytes into typed directives */
            {
                size_t run_len = 0;
                size_t max_per_line = 16;
                while (run_len < max_per_line && offset + run_len < ctx->data_size) {
                    uint32_t next_off = (uint32_t)(offset + run_len);
                    /* Stop at segment boundaries */
                    if (multi_seg && cur_seg + 1 < ctx->seg_boundary_count &&
                        next_off >= ctx->seg_boundaries[cur_seg + 1].offset) {
                        break;
                    }
                    /* Ledger DSM-51.  `DEASM_RELOC_DBG=1` reports how many
                     * relocated bytes still end up inside a `DB` run, which
                     * carries no relocation and so drops them.  It sized the
                     * defect before the fix (8132 bytes: 1390 two-byte INTERSEG
                     * sites, 207 three-byte, 1131 covered bytes with no INTERSEG
                     * site) and it now measures what is LEFT -- the intra-segment
                     * `cRELOC` sites, whose targets need a label lookup that
                     * DSM-50 measured making the arbiter worse.  Kept because the
                     * next attempt at that class needs exactly this number. */
                    if (getenv("DEASM_RELOC_DBG")) {
                        extern size_t g_dsm51_data_reloc_bytes;
                        extern size_t g_dsm51_sites2, g_dsm51_sites3,
                                      g_dsm51_sites_other;
                        uint32_t fa = ctx->base_address + next_off;
                        if (!disasm_bytes_unrelocated(ctx, fa, 1)) {
                            g_dsm51_data_reloc_bytes++;
                            if (disasm_interseg_at(ctx, fa, 2))
                                g_dsm51_sites2++;
                            else if (disasm_interseg_at(ctx, fa, 3))
                                g_dsm51_sites3++;
                            else if (next_off == 0 ||
                                     disasm_bytes_unrelocated(
                                         ctx, fa - 1, 1))
                                g_dsm51_sites_other++;
                        }
                    }
                    /* DSM-51: stop before a relocated field, so the run does
                     * not swallow it. */
                    if (run_len > 0) {
                        char nb[300];
                        uint8_t nsz = 0;
                        if (dsm51_reloc_field(ctx, next_off, &nsz,
                                              nb, sizeof(nb)) ||
                            dsm156_brl_relexpr(ctx, next_off, nb, sizeof(nb)) ||
                            dsm140_bcc_relexpr(ctx, next_off, nb, sizeof(nb)))
                            break;
                    }
                    /* Stop if next byte is code */
                    if (ctx->is_code &&
                        (ctx->is_code[next_off / 8] & (1 << (next_off % 8)))) {
                        break;
                    }
                    /* Stop at label boundaries */
                    if (run_len > 0) {
                        uint32_t next_addr = ctx->base_address + next_off;
                        const char *sym = symtab_name_for_value(ctx->symbols, next_addr);
                        if (sym) break;
                    }
                    /* Stop before high-ASCII string starts — if the
                     * current byte is high-ASCII printable, peek ahead
                     * to see if there's a string (6+ bytes, 3+ distinct,
                     * null-terminated). Null-terminator requirement
                     * prevents false positive on random code bytes
                     * that happen to be in the $A0-$FE range. */
                    if (run_len > 0) {
                        uint8_t rb = ctx->data[offset + run_len];
                        if (IS_HIGH_PRINTABLE(rb) || rb == 0x87) {
                            size_t peek = 0;
                            size_t peek_distinct = 0;
                            uint8_t peek_seen[256] = {0};
                            while (offset + run_len + peek < ctx->data_size) {
                                uint8_t pc = ctx->data[offset + run_len + peek];
                                if (IS_HIGH_PRINTABLE(pc) || pc == 0x8D || pc == 0x87) {
                                    if (!peek_seen[pc]) {
                                        peek_seen[pc] = 1;
                                        peek_distinct++;
                                    }
                                    peek++;
                                } else {
                                    break;
                                }
                            }
                            /* Content-quality: check for lowercase */
                            bool pk_has_lc = false;
                            for (size_t qi = 0; qi < peek; qi++) {
                                uint8_t qc = ctx->data[offset + run_len + qi];
                                if (qc >= 0xE0 && qc <= 0xFA) pk_has_lc = true;
                            }
                            /* Require null-terminated, 6+ bytes, 3+ distinct,
                             * no lowercase */
                            bool ha_null = (offset + run_len + peek < ctx->data_size &&
                                            ctx->data[offset + run_len + peek] == 0x00);
                            if (peek >= 6 && peek_distinct >= 3 && ha_null &&
                                !pk_has_lc) {
                                break;  /* Let high-ASCII detector handle this */
                            }
                        }
                    }
                    run_len++;
                }
                if (run_len == 0) run_len = 1;

                /* Check for zero-fill run (DS directive) — scan ahead for more zeros */
                if (ctx->data[offset] == 0x00) {
                    size_t zero_len = 0;
                    while (offset + zero_len < ctx->data_size) {
                        uint32_t next_off = (uint32_t)(offset + zero_len);
                        if (multi_seg && cur_seg + 1 < ctx->seg_boundary_count &&
                            next_off >= ctx->seg_boundaries[cur_seg + 1].offset) break;
                        if (ctx->is_code &&
                            (ctx->is_code[next_off / 8] & (1 << (next_off % 8)))) break;
                        /* Ledger DSM-94.  `DS` carries no record, and an
                         * imported field's placeholder is all zeros: QD's
                         * `CallTable` (182 `DC A4'Fn-1'`) and tl's `ROM_TPT`
                         * vanished into one `DS` each. */
                        if (ctx->has_reloc_info && ctx->reloc_cover &&
                            (ctx->reloc_cover[next_off / 8] & (1u << (next_off % 8))))
                            break;
                        if (zero_len > 0) {
                            uint32_t next_addr = ctx->base_address + next_off;
                            const char *sym = symtab_name_for_value(ctx->symbols, next_addr);
                            if (sym) break;
                        }
                        if (ctx->data[offset + zero_len] != 0x00) break;
                        zero_len++;
                    }
                    if (zero_len >= 3) {
                        /* Emit as DS (define storage) */
                        if (ctx->options.show_addresses) {
                            fprintf(ctx->output, "%06X  ", addr);
                        }
                        if (ctx->options.show_bytes) {
                            fprintf(ctx->output, "00000000    ");
                        }
                        fprintf(ctx->output, "            DS      %zu\n",
                                zero_len);
                        offset += (uint32_t)zero_len;
                        data_run += zero_len;
                        continue;
                    }
                }

                /* Emit as DB directive with comma-separated hex values */
                if (ctx->options.show_addresses) {
                    fprintf(ctx->output, "%06X  ", addr);
                }
                if (ctx->options.show_bytes) {
                    /* Show first few bytes */
                    size_t show = run_len < 4 ? run_len : 4;
                    for (size_t i = 0; i < show; i++)
                        fprintf(ctx->output, "%02X", ctx->data[offset + i]);
                    for (size_t i = show; i < 4; i++)
                        fprintf(ctx->output, "  ");
                    fprintf(ctx->output, "    ");
                }
                fprintf(ctx->output, "            DB      ");
                for (size_t i = 0; i < run_len; i++) {
                    if (i > 0) fprintf(ctx->output, ",");
                    fprintf(ctx->output, "$%02X", ctx->data[offset + i]);
                }
                fprintf(ctx->output, "\n");
                offset += (uint32_t)run_len;
                data_run += run_len;
            }
            continue;
        }

        /* Check if this address has a pattern annotation (Sprint 6.1: NORMAL+ verbosity)
         * Note: moved here (after data region handling) so patterns only fire
         * for code addresses, not for bytes in data regions. */
        if (verbosity_allows_patterns(ctx)) {
            const pattern_match_t *pattern = find_pattern_at(ctx, addr);
            if (pattern) {
                /* In clean mode, suppress noisy patterns:
                 * - LUMA idiom patterns (often false positives)
                 * - Dead code markers (unreliable — can't trace through
                 *   indirect jumps, inline params, SMC) */
                if (clean_mode(ctx)) {
                    if (strncmp(pattern->description, "LUMA:", 5) == 0)
                        goto skip_pattern;
                    if (strncmp(pattern->description, "Dead code", 9) == 0)
                        goto skip_pattern;
                }
                fprintf(ctx->output, "; %s\n", pattern->description);
                skip_pattern: ;
            }
        }

        /* Bound observations outrank the linear walk, including an initial
         * native width with no REP in this segment. Declare the exact width
         * for reassembly, and keep orphan simulation on the same boundaries. */
        cpu_state_t observed = state;
        if (coverage_apply_state(ctx, offset, &observed)) {
            if (observed.m_flag != state.m_flag)
                fprintf(ctx->output, "            LONGA %s\n", observed.m_flag ? "OFF" : "ON");
            if (observed.x_flag != state.x_flag)
                fprintf(ctx->output, "            LONGI %s\n", observed.x_flag ? "OFF" : "ON");
            state = observed;
        }

        /* Ledger DSM-117.  After an instruction that ends the flow, the walk's
         * width has no basis: what follows is entered from elsewhere.  Where
         * the tracer decoded this instruction in exactly one state, take it.
         * SCM's `deref_int` (after `sep #$30 / rts`) was walked 8-bit though
         * traced 16/16: `ldy #$02 / brk #$B7` for `ldy #$0002 / lda [$F8],y`.
         * (The resync noted below was dropped because it applied everywhere;
         * this one is limited to flow ends and to an unambiguous trace.)  A
         * heuristic seed's state is only the seed's guess, not flow: under
         * `--longa --longi` Logon16's 8-bit `sub_001038`, seeded after an
         * `rts`, was traced 16/16, and the walk's carried width was right. */
        if (dsm117_after_end) {
            cpu_state_t before = state;
            if (disasm_flow_end_state(ctx, offset, &state)) {
                if (before.m_flag != state.m_flag)
                    fprintf(ctx->output, "            LONGA %s\n", state.m_flag ? "OFF" : "ON");
                if (before.x_flag != state.x_flag)
                    fprintf(ctx->output, "            LONGI %s\n", state.x_flag ? "OFF" : "ON");
            }
        }

        /* Note: Previously this code synced M/X state from the flow tracer's
         * instruction cache. This was removed because heuristic entry points
         * may trace code with wrong initial CPU state, polluting the cache.
         * The linear walk correctly tracks REP/SEP instructions and provides
         * accurate M/X flags for the assembler. */

        /* Ledger ASM-156.  A BRL ($82) whose operand is a relocated 2-byte
         * field is GSOS61-36's retired shape: asmiigs now writes a
         * cross-segment BRL as a RELEXPR, and spells `brl &SEGREF(..)` that
         * way too, so printing the instruction would change the record on
         * reassembly.  The bytes and record are `DB $82` + `DW &SEGREF(..)`
         * (what the data path prints for the same bytes), so print that. */
        if (ctx->data[offset] == 0x82 && offset + 3 <= ctx->data_size) {
            char sr_buf[128];
            uint8_t sr_size = 0;
            if (dsm51_reloc_field(ctx, offset + 1, &sr_size, sr_buf, sizeof(sr_buf)) &&
                sr_size == 2) {
                const char *brl_label = symtab_name_for_value(ctx->symbols, addr);
                if (brl_label) fprintf(ctx->output, "%s\n", brl_label);
                fprintf(ctx->output, "            DB      $82\n");
                fprintf(ctx->output, "            DW      %s\n", sr_buf);
                offset += 3;
                continue;
            }
        }

        disasm_instr_t instr;
        int len = disasm_instruction_internal(ctx->data + offset,
                                              ctx->data_size - offset,
                                              addr, &state, ctx->options.cpu_target,
                                              &instr);
        char dsm27_restore = 0;
        len = dsm27_correct_width(ctx, offset, addr, &state, len, &instr,
                                  &dsm27_restore);
        /* Ledger DSM-29.  An instruction cannot span two segments: they are
         * separate entities that the linker may place anywhere, and the OMF
         * says exactly where each one ends.  The loop only checks the boundary
         * at the TOP of an iteration, so a decode that ran past it had already
         * eaten the next segment's first bytes before anyone looked.
         *
         * `mm.asm`: SetHandleID ends `... 5C 84 01 E1` and TotalMem begins
         * `22 ...`; the walk decoded `E1 22` as `sbc ($22,X)`, which put a byte
         * of TotalMem inside SetHandleID.  Reassembled, SetHandleID came back
         * 28 bytes instead of 27 and TotalMem 16 instead of 17 -- the code was
         * not just wrong, it was in the wrong segment.
         *
         * Falling through to the DB path below emits one byte and re-checks, so
         * the tail of a segment degrades to data rather than to another
         * segment's contents. */
        if (len > 0 && multi_seg && cur_seg + 1 < ctx->seg_boundary_count &&
            offset + (uint32_t)len > ctx->seg_boundaries[cur_seg + 1].offset) {
            len = -1;
        }
        if (len < 0) {
            /* Invalid instruction - output as data byte */
            /* Ledger DSM-41.  A symbol can sit on one of these bytes, and this
             * path emitted twelve spaces where its label belongs -- so the name
             * was referenced elsewhere and defined nowhere, and deasmiigs refused
             * its own output.  Both remaining refusals of that kind are a segment's
             * TAIL: `MediaCtlTool/MediaCtrlMgr.asm` ends its `MCStartup` segment with
             * `StartedFlag` at $0001AC, two bytes from the end, where an `$FF`
             * (`SBC long,X`) needs four and cannot fit; `QD/rgndefs.asm` ends with
             * `loc_000F90` on the final byte.  The label goes on its own line, the
             * form the data emitter already uses for `data_%06X`. */
            {
                const char *tail_label =
                    symtab_name_for_value(ctx->symbols, addr);
                if (tail_label) fprintf(ctx->output, "%s\n", tail_label);
            }
            if (ctx->options.show_addresses) {
                fprintf(ctx->output, "%06X  ", addr);
            }
            if (ctx->options.show_bytes) {
                fprintf(ctx->output, "%02X          ", ctx->data[offset]);
            }
            fprintf(ctx->output, "            DB      $%02X\n", ctx->data[offset]);
            offset++;
            continue;
        }

        /* Track mode changes (save old state for LONGA/LONGI emission). PHP(08)/CLC(18)/SEC(38) are
         * gated by opcode (they are F_NONE in the shared table to protect asmiigs's F_MODE operand
         * read — see disasm.c) so the emit walker restores width across PLP + tracks CLC/XCE and
         * emits the LONGA/LONGI that make the reconstruction reassemble faithfully. */
        const opcode_info_t *info = lib65816_get_opcode(ctx->data[offset]);
        bool old_m = state.m_flag;
        bool old_x = state.x_flag;
        bool old_e = state.e_flag;
        if ((info->flags & F_MODE) ||
            info->opcode == 0x08 || info->opcode == 0x18 ||
            info->opcode == 0x38 || info->opcode == 0xFB) {
            cpu_state_update(&state, info->opcode, deasm_mode_operand(ctx->data, offset, ctx->data_size));
        }

        /* Phase 4: I/O pattern sequence annotation (P0: gated at NORMAL+) */
        if (ctx->options.verbosity_level >= 2 && !clean_mode(ctx)) {
            const io_pattern_annotation_t *io_pat =
                find_io_pattern_at_kind(ctx, addr, IO_PATTERN_KIND_SEQUENCE);
            if (io_pat) {
                const char *type_name = io_pattern_type_name(io_pat->type);
                if (io_pat->description) {
                    fprintf(ctx->output, "; -- %s: %s --\n", type_name, io_pat->description);
                } else {
                    fprintf(ctx->output, "; -- %s --\n", type_name);
                }
            }
        }

        /* CFG recovery: jump table case label */
        if (ctx->options.verbosity_level >= 2 && !clean_mode(ctx)) {
            const jump_table_t *case_table = NULL;
            int case_idx = find_jump_table_case(ctx, addr, &case_table);
            if (case_idx >= 0) {
                /* Only emit if this address is actual code, not data */
                uint32_t off = addr - ctx->base_address;
                if (off < ctx->data_size && (ctx->is_code[off/8] & (1 << (off%8)))) {
                    fprintf(ctx->output, "; case %d:\n", case_idx);
                }
            }
        }

        /* CFG recovery: jump table dispatch annotation */
        if (ctx->options.verbosity_level >= 2) {
            const jump_table_t *jt = find_jump_table_at(ctx, addr);
            if (jt && jt->target_count > 0) {
                fprintf(ctx->output, "; jump table (%d entries:", jt->target_count);
                int show = jt->target_count < 6 ? jt->target_count : 5;
                for (int i = 0; i < show; i++) {
                    fprintf(ctx->output, " $%04X", jt->targets[i]);
                    if (i < show - 1) fprintf(ctx->output, ",");
                }
                if (jt->target_count > 5) {
                    fprintf(ctx->output, ", ...");
                }
                fprintf(ctx->output, ")\n");
            }
        }

        /* CFG recovery: tail call annotation */
        if (ctx->options.verbosity_level >= 2) {
            const tail_call_t *tc = find_tail_call_at(ctx, addr);
            if (tc) {
                if (tc->target_name[0]) {
                    fprintf(ctx->output, "; tail call -> %s\n", tc->target_name);
                } else {
                    fprintf(ctx->output, "; tail call -> $%04X\n", tc->target_addr);
                }
            }
        }

        /* Inline XREF comment: show cross-references before labeled addresses */
        const char *label_name = symtab_name_for_value(ctx->symbols, addr);
        if (label_name && ctx->disasm_xref_ctx && ctx->options.verbosity_level >= 2) {
            size_t ref_count = disasm_xref_count_refs_to(ctx->disasm_xref_ctx, addr);
            if (ref_count > 0) {
                disasm_xref_entry_t refs[16];
                size_t got = disasm_xref_get_refs_to(ctx->disasm_xref_ctx, addr, refs, 16);
                size_t calls = 0, jumps = 0, branches = 0;
                for (size_t r = 0; r < got; r++) {
                    switch (refs[r].type) {
                        case DISASM_XREF_CALL: calls++; break;
                        case DISASM_XREF_JUMP: jumps++; break;
                        case DISASM_XREF_BRANCH: branches++; break;
                        default: break;
                    }
                }
                fprintf(ctx->output, "; XREF: %zu ref%s", ref_count,
                        ref_count > 1 ? "s" : "");
                if (calls) fprintf(ctx->output, " (%zu call%s)",
                                   calls, calls > 1 ? "s" : "");
                if (jumps) fprintf(ctx->output, " (%zu jump%s)",
                                   jumps, jumps > 1 ? "s" : "");
                if (branches) fprintf(ctx->output, " (%zu branch%s)",
                                      branches, branches > 1 ? "es" : "");
                /* Show first few source addresses/labels */
                fprintf(ctx->output, " from");
                size_t show = got < 5 ? got : 5;
                for (size_t r = 0; r < show; r++) {
                    const char *from_lbl = nearest_label_for(
                        ctx, refs[r].from_addr);
                    if (from_lbl)
                        fprintf(ctx->output, " %s", from_lbl);
                    else
                        fprintf(ctx->output, " $%06X", refs[r].from_addr);
                    if (r < show - 1) fprintf(ctx->output, ",");
                }
                if (ref_count > 5) fprintf(ctx->output, ", ...");
                fprintf(ctx->output, "\n");
            }
        }

        /* Set label if this address has a symbol */
        if (label_name) {
            instr.label = label_name;
        }

        /* Task #116: SMC target -- this code address is modified at runtime */
        if (s_smc_warning_count > 0 && ctx->options.verbosity_level >= 2) {
            const smc_warning_t *smc_tgt = find_smc_target_at(addr);
            if (smc_tgt) {
                const char *from_label = symtab_name_for_value(ctx->symbols, smc_tgt->store_addr);
                fprintf(ctx->output, "; *** MODIFIED AT RUNTIME by ");
                if (from_label) {
                    fprintf(ctx->output, "%s ($%04X)", from_label, smc_tgt->store_addr);
                } else {
                    fprintf(ctx->output, "$%04X", smc_tgt->store_addr);
                }
                fprintf(ctx->output, " ***\n");
            }
        }

        output_instruction_ex(ctx, addr, &instr, cur_seg_base, cur_seg_end);

        /* Task #112: Populate instruction cache for untraced instructions.
         * The flow tracer only caches instructions it reaches; instructions
         * in untraced code regions (dead code, unreachable paths) are missed.
         * By caching every instruction the output walker decodes, we make
         * the full instruction set available for pattern matching and name
         * inference in later passes. */
        if (!instr_cache_get(ctx, addr)) {
            instr_cache_add(ctx, &instr);
        }

        /* Emit LONGA/LONGI directives after REP/SEP (not XCE, since
         * LONGA/LONGI force e_flag=false which conflicts with XCE emulation).
         *
         * Ledger DSM-01: emitting only on a CHANGE is correct exactly when this
         * walker's width model matches asmiigs's. Under emulation on a 65816 it
         * does not -- `cpu_state_update()` ignores REP/SEP for M/X while e_flag
         * is set (cpu_state.c:77,95), so `state` never changes and nothing was
         * emitted, while asmiigs honoured every REP/SEP. Re-state the widths
         * unconditionally in that case so the assembler is pinned to what was
         * actually decoded; the native path keeps change-detection and its
         * output is unchanged. */
        /* Ledger DSM-95: after a PLP the widths are whatever the PHP saved,
         * and the two tools' models of that disagree -- asmiigs keeps one
         * saved slot across the whole file, this walk clears its own at each
         * segment -- while ORCA/M models neither.  State both, always, so the
         * source says what was decoded.  `ListMgr`'s `list_init` reassembled
         * 12 bytes long from `plp / ... / ldy #$04` once its code was reached:
         * asmiigs restored a 16-bit X saved by a PHP in an earlier segment. */
        if (info->opcode == 0x28 &&
            ctx->options.cpu_target != CPU_6502 &&
            ctx->options.cpu_target != CPU_65C02) {
            /* Under emulation both are 8-bit, which is what OFF states. */
            fprintf(ctx->output, "            LONGA %s\n",
                    (state.m_flag || state.e_flag) ? "OFF" : "ON");
            fprintf(ctx->output, "            LONGI %s\n",
                    (state.x_flag || state.e_flag) ? "OFF" : "ON");
        }
        /* Ledger DSM-116.  An XCE that returns to emulation makes both
         * widths 8-bit; asmiigs does not model XCE, so a `rep #$30` before
         * it left LONGA/LONGI ON and the 8-bit immediates after reassembled
         * 16-bit (MliSrc's loader: `clc / xce / rep #$30 ... sec / xce`). */
        if (info->opcode == 0xFB && state.e_flag && !old_e &&
            ctx->options.cpu_target != CPU_6502 &&
            ctx->options.cpu_target != CPU_65C02) {
            if (!old_m) fprintf(ctx->output, "            LONGA OFF\n");
            if (!old_x) fprintf(ctx->output, "            LONGI OFF\n");
        }
        if (info->opcode == 0xC2 || info->opcode == 0xE2) {
            bool pin_widths = state.e_flag &&
                              ctx->options.cpu_target != CPU_6502 &&
                              ctx->options.cpu_target != CPU_65C02;
            if (pin_widths || state.m_flag != old_m) {
                fprintf(ctx->output, "            LONGA %s\n", state.m_flag ? "OFF" : "ON");
            }
            if (pin_widths || state.x_flag != old_x) {
                fprintf(ctx->output, "            LONGI %s\n", state.x_flag ? "OFF" : "ON");
            }
        }

        /* Check if this is a loop tail (back edge) - Sprint 6.1: NORMAL+ verbosity */
        if (verbosity_allows_loops(ctx)) {
            const loop_info_t *tail = find_loop_tail_at(ctx, addr);
            if (tail) {
                /* In clean mode: suppress loop end markers on unconditional JMP
                 * instructions -- the jump to a labeled loop head is self-evident.
                 * Keep end markers on conditional branches (they mark the exit test). */
                bool suppress = false;
                if (clean_mode(ctx) && offset < ctx->data_size) {
                    uint8_t tail_op = ctx->data[offset];
                    /* JMP abs=0x4C, JMP long=0x5C, JMP (ind)=0x6C, BRA=0x80, BRL=0x82 */
                    if (tail_op == 0x4C || tail_op == 0x5C || tail_op == 0x6C ||
                        tail_op == 0x80 || tail_op == 0x82)
                        suppress = true;
                }

                /* Suppress on RTS/RTL: a loop ending at a return instruction
                 * is almost certainly a false detection -- it is a function
                 * return, not a loop termination. */
                if (!suppress && offset < ctx->data_size) {
                    uint8_t cur_op = ctx->data[offset];
                    if (cur_op == 0x60 || cur_op == 0x6B)  /* RTS=0x60, RTL=0x6B */
                        suppress = true;
                }

                /* Suppress on JSR/JSL: a subroutine call is never a loop termination.
                 * This prevents false loop-end markers on trampoline functions. */
                if (!suppress && offset < ctx->data_size) {
                    uint8_t cur_op = ctx->data[offset];
                    if (cur_op == 0x20 || cur_op == 0x22)  /* JSR=0x20, JSL=0x22 */
                        suppress = true;
                }

                /* Suppress immediately after JSR/JSL: a JSR+JMP pair often
                 * creates a spurious back-edge.  Check whether the previous
                 * instruction was JSR ($20, 3 bytes) or JSL ($22, 4 bytes)
                 * using the instruction cache for accuracy. */
                if (!suppress && offset >= 3) {
                    bool maybe_after_jsr = false;
                    /* Quick byte-level check first */
                    if (ctx->data[offset - 3] == 0x20)
                        maybe_after_jsr = true;
                    if (!maybe_after_jsr && offset >= 4 && ctx->data[offset - 4] == 0x22)
                        maybe_after_jsr = true;
                    /* Validate via instruction cache when available */
                    if (maybe_after_jsr) {
                        disasm_instr_t *prev = NULL;
                        for (int try_len = 1; try_len <= 4; try_len++) {
                            if (addr < ctx->base_address + (uint32_t)try_len) break;
                            prev = instr_cache_get(ctx, addr - try_len);
                            if (prev && prev->address + (uint32_t)prev->byte_count == addr)
                                break;
                            prev = NULL;
                        }
                        if (prev) {
                            /* Cache found: only suppress if it confirms JSR/JSL */
                            if (prev->mnemonic == I_JSR || prev->mnemonic == I_JSL)
                                suppress = true;
                        } else {
                            /* No cache entry: trust the byte-level heuristic */
                            suppress = true;
                        }
                    }
                }

                /* Limit loop-end markers per function: if more than
                 * LOOP_END_MAX_PER_FUNC would be emitted within one function,
                 * suppress the excess to avoid cascading false positives. */
                if (!suppress && loop_end_func_entry != 0) {
                    if (loop_end_count >= LOOP_END_MAX_PER_FUNC)
                        suppress = true;
                }

                if (!suppress) {
                    fprintf(ctx->output, "; === End of %s",
                            loop_type_str(tail->type));
                    if (tail->has_counter) {
                        if (tail->counter.reg >= 0x20 && tail->counter.reg < 0x7F)
                            fprintf(ctx->output, " (counter: %c)", tail->counter.reg);
                        else
                            fprintf(ctx->output, " (counter: $%02X)", (unsigned char)tail->counter.reg);
                    }
                    fprintf(ctx->output, " ===\n\n");
                    loop_end_count++;
                }
            }
        }

        /* Put the width back: the correction covered one instruction.
         * 'A'/'a' = LONGA ON/OFF, 'I'/'i' = LONGI ON/OFF. */
        if (dsm27_restore) {
            const char *d = (dsm27_restore == 'A' || dsm27_restore == 'a')
                          ? "LONGA" : "LONGI";
            const char *v = (dsm27_restore == 'A' || dsm27_restore == 'I')
                          ? "ON" : "OFF";
            fprintf(ctx->output, "            %s %s\n", d, v);
        }
        dsm117_after_end = (info->flags & (F_RETURN | F_JUMP | F_STOP)) != 0;
        offset += len;
    }

    /* Task #112: Rebuild instruction cache address map to include any
     * newly-added instructions from untraced code regions. This makes
     * the complete instruction set available for subsequent analysis
     * passes (pattern matching, name inference, etc.). */
    instr_cache_build_map(ctx);

    /* Ledger DSM-47.  Declare any segment the byte walk never reached.  The walk
     * is driven by bytes, so an object of nothing but empty segments visits none
     * of them, and every segment after the first would be dropped. */
    if (multi_seg) {
        while (cur_seg + 1 < ctx->seg_boundary_count) {
            fprintf(ctx->output, "            ENDP\n\n");
            fprintf(ctx->output, "%-12s%s\n",
                    ctx->seg_boundaries[cur_seg + 1].name,
                    dsm_proc_attr(&ctx->seg_boundaries[cur_seg + 1]));
            cur_seg++;
            dsm33_emit_seg_entries(ctx, cur_seg);
        }
    }

    /* Close final segment in multi-segment mode */
    if (multi_seg) {
        dsm33_emit_seg_end_globals(ctx, cur_seg);
        fprintf(ctx->output, "            ENDP\n");
    }

    /* Quality metrics report — source recovery dashboard */
    if (ctx->options.quality_report && ctx->output) {
        /* Count labels by category */
        size_t label_total = 0, label_named = 0, label_auto = 0;
        size_t func_named = 0, func_auto = 0;
        size_t data_label_count = 0;
        if (ctx->symbols) {
            for (size_t i = 0; i < ctx->target_count; i++) {
                const char *name = symtab_name_for_value(
                    ctx->symbols, ctx->targets[i]);
                if (!name) continue;
                label_total++;
                bool is_auto = (strncmp(name, "sub_", 4) == 0 ||
                                strncmp(name, "loc_", 4) == 0 ||
                                strncmp(name, "data_", 5) == 0 ||
                                strncmp(name, "irq_", 4) == 0 ||
                                strncmp(name, "func_", 5) == 0);
                if (is_auto) label_auto++; else label_named++;
                if (strncmp(name, "data_", 5) == 0) data_label_count++;
                /* Function-specific naming (sub_/irq_ prefixed or renamed).
                 * Only count as function if the entry point is actually in
                 * a code region — data addresses misidentified as functions
                 * inflate func_count and deflate func_name_pct. */
                if (strncmp(name, "sub_", 4) == 0 ||
                    strncmp(name, "irq_", 4) == 0) {
                    bool is_code_entry = true;
                    if (ctx->is_code) {
                        uint32_t addr = ctx->targets[i];
                        if (addr >= ctx->base_address &&
                            addr < ctx->base_address + ctx->data_size) {
                            size_t off = (size_t)(addr - ctx->base_address);
                            is_code_entry = (ctx->is_code[off / 8] &
                                             (1 << (off % 8))) != 0;
                        }
                    }
                    if (is_code_entry) func_auto++;
                }
                /* If it's a CALL target but not sub_/irq_/loc_/data_, it's named */
                if (!is_auto && strncmp(name, "loc_", 4) != 0 &&
                    strncmp(name, "data_", 5) != 0) {
                    /* Check if it's a function (has CALL xrefs) */
                    if (ctx->disasm_xref_ctx) {
                        disasm_xref_entry_t xrefs[4];
                        size_t got = disasm_xref_get_refs_to(
                            ctx->disasm_xref_ctx, ctx->targets[i], xrefs, 4);
                        for (size_t r = 0; r < got; r++) {
                            if (xrefs[r].type == DISASM_XREF_CALL) {
                                func_named++;
                                break;
                            }
                        }
                    }
                }
            }
        }

        /* Function count — prefer func_info (better detection) but filter
         * out entries whose entry point is in a data region. */
        size_t func_count = 0;
        if (ctx->func_info && ctx->is_code) {
            for (size_t fi = 0; fi < ctx->func_info_count; fi++) {
                uint32_t addr = ctx->func_info[fi].entry;
                if (addr >= ctx->base_address &&
                    addr < ctx->base_address + ctx->data_size) {
                    size_t off = (size_t)(addr - ctx->base_address);
                    if (ctx->is_code[off / 8] & (1 << (off % 8)))
                        func_count++;
                }
            }
        } else if (ctx->func_info) {
            func_count = ctx->func_info_count;
        } else {
            func_count = func_named + func_auto;
        }
        /* Cap func_named to func_count — label scan may detect more named
         * functions than func_info when some are only called indirectly */
        if (func_named > func_count) func_count = func_named;
        size_t func_name_pct = func_count > 0 ?
            (func_named * 100 / func_count) : 0;

        /* Code vs data bytes */
        size_t data_bytes = 0, code_bytes = 0;
        if (ctx->is_code) {
            for (size_t i = 0; i < ctx->data_size; i++) {
                if (ctx->is_code[i / 8] & (1 << (i % 8)))
                    code_bytes++;
                else
                    data_bytes++;
            }
        }
        size_t total_bytes = code_bytes + data_bytes;
        int code_pct = total_bytes > 0 ? (int)(code_bytes * 100 / total_bytes) : 0;

        size_t str_count = ctx->string_count;
        size_t eq_count = ctx->used_equate_count;
        size_t heuristic_targets = 0;
        size_t synthetic_entries = 0;
        size_t inline_sites = 0, inline_gsos = 0, inline_prodos = 0;
        size_t toolbox_sites = 0, toolbox_resolved = 0;

        /* Count DP variable and constant equates (categories 5+6) */
        size_t dp_const_count = 0;
        for (size_t i = 0; i < ctx->used_equate_count; i++) {
            if (ctx->used_equates[i].category >= 5) dp_const_count++;
        }

        if (ctx->targets && ctx->is_heuristic) {
            for (size_t i = 0; i < ctx->target_count; i++) {
                uint32_t addr = ctx->targets[i];
                if (addr < ctx->base_address ||
                    addr >= ctx->base_address + ctx->data_size) continue;
                size_t off = (size_t)(addr - ctx->base_address);
                if (ctx->is_heuristic[off / 8] & (1 << (off % 8))) {
                    heuristic_targets++;
                }
            }
        }
        for (size_t i = 0; i < ctx->call_edge_count; i++) {
            if (ctx->call_edges[i].caller == 0) synthetic_entries++;
        }
        for (size_t i = 0; i < ctx->call_site_count; i++) {
            const call_site_t *site = &ctx->call_sites[i];
            if (site->uses_inline_params) {
                inline_sites++;
                if (site->is_gsos_call) inline_gsos++;
                if (site->is_prodos_call) inline_prodos++;
            }
            if (site->is_toolbox_call) {
                toolbox_sites++;
                if (site->toolbox_num != 0 &&
                    symbol_lookup_toolbox(site->toolbox_num) != NULL)
                    toolbox_resolved++;
            }
        }
        /* Label naming ratio */
        size_t label_name_pct = label_total > 0 ?
            (label_named * 100 / label_total) : 0;
        bool warn_low_func_names = func_count > 0 && func_name_pct < 30;
        bool warn_low_label_names = label_total > 0 && label_name_pct < 10;
        bool warn_code_ratio = total_bytes > 0 && (code_pct < 10 || code_pct > 90);

        /* Multi-factor star rating */
        int score = 0;
        if (eq_count > 0) score += 2;           /* Equates active */
        if (str_count > 0) score += 1;          /* Strings detected */
        if (func_name_pct >= 30) score += 1;    /* Some functions named */
        if (func_name_pct >= 50) score += 1;    /* Half functions named */
        if (func_name_pct >= 70) score += 1;    /* Most functions named */
        if (data_label_count > 0) score += 1;   /* Data labels exist */
        if (dp_const_count > 0) score += 1;     /* DP vars/constants inferred */
        if (label_name_pct >= 15) score += 1;   /* Meaningful label coverage */
        /* Map score (0-9) to stars (1-5) */
        int stars = 1;
        if (score >= 2) stars = 2;
        if (score >= 4) stars = 3;
        if (score >= 6) stars = 4;
        if (score >= 8) stars = 5;

        char star_str[6] = {0};
        for (int i = 0; i < 5; i++)
            star_str[i] = (i < stars) ? '*' : '.';

        fprintf(ctx->output, "\n");
        fprintf(ctx->output, "; === Source Recovery Quality Report ===\n");
        fprintf(ctx->output, "; Binary:     %zu bytes (%zu code, %zu data)\n",
                ctx->data_size, code_bytes, data_bytes);
        fprintf(ctx->output, "; Labels:     %zu total (%zu named, %zu auto)\n",
                label_total, label_named, label_auto);
        fprintf(ctx->output, "; Functions:  %zu total, %zu named (%zu%%)\n",
                func_count, func_named, func_name_pct);
        fprintf(ctx->output, "; Equates:    %zu substituted\n", eq_count);
        fprintf(ctx->output, "; Strings:    %zu detected\n", str_count);
        fprintf(ctx->output, "; DP/Consts:  %zu inferred\n", dp_const_count);
        fprintf(ctx->output, "; Conditions: %zu branch annotations\n", ctx->branch_cond_count);
        fprintf(ctx->output, "; Recovery:   %zu heuristic targets, %zu synthetic entries\n",
                heuristic_targets, synthetic_entries);
        fprintf(ctx->output, "; Callsites:  %zu inline (%zu GS/OS, %zu ProDOS), %zu Toolbox (%zu resolved)\n",
                inline_sites, inline_gsos, inline_prodos, toolbox_sites, toolbox_resolved);
        fprintf(ctx->output, "; Labels:     %zu%% named coverage\n", label_name_pct);
        fprintf(ctx->output, "; Overall:    [%s] (%d/5)\n", star_str, stars);
        if (warn_low_func_names || warn_low_label_names || warn_code_ratio) {
            fprintf(ctx->output, "; Warnings:\n");
            if (warn_low_func_names)
                fprintf(ctx->output, ";   - Low function naming coverage (<30%%)\n");
            if (warn_low_label_names)
                fprintf(ctx->output, ";   - Low label naming coverage (<10%%)\n");
            if (warn_code_ratio)
                fprintf(ctx->output, ";   - Suspicious code/data ratio (%d%% code)\n", code_pct);
        }
        fprintf(ctx->output, "; ======================================\n");
    }

    /* BLOAD cross-reference report: DOS file operations */
    if (ctx->options.bload_report && ctx->dos_command_count > 0 && ctx->output) {
        fprintf(ctx->output, "\n");
        fprintf(ctx->output, "; ===========================================================================\n");
        fprintf(ctx->output, "; DOS FILE OPERATIONS\n");
        fprintf(ctx->output, "; ===========================================================================\n");
        for (int di = 0; di < ctx->dos_command_count; di++) {
            const char *func_name = NULL;
            if (ctx->symbols)
                func_name = symtab_name_for_value(ctx->symbols, ctx->dos_commands[di].call_addr);
            fprintf(ctx->output, "; %-6s %-16s at $%04X",
                    ctx->dos_commands[di].command,
                    ctx->dos_commands[di].filename,
                    ctx->dos_commands[di].call_addr);
            if (func_name)
                fprintf(ctx->output, " (in %s)", func_name);
            if (ctx->dos_commands[di].has_addr)
                fprintf(ctx->output, "  A$%04X", ctx->dos_commands[di].load_addr);
            fprintf(ctx->output, "\n");
        }
    }

    /* Memory range cross-reference report */
    if (ctx->options.memory_xref_count > 0 && ctx->instr_cache &&
        ctx->instr_cache_count > 0 && ctx->output) {
        fprintf(ctx->output, "\n");
        fprintf(ctx->output, "; ===========================================================================\n");
        fprintf(ctx->output, "; MEMORY RANGE CROSS-REFERENCES\n");
        fprintf(ctx->output, "; ===========================================================================\n");

        for (int ri = 0; ri < ctx->options.memory_xref_count; ri++) {
            uint32_t start = ctx->options.memory_xref_ranges[ri].start;
            uint32_t end = ctx->options.memory_xref_ranges[ri].end;
            const char *name = ctx->options.memory_xref_ranges[ri].name;
            uint32_t size = end - start;

            fprintf(ctx->output, "; Range $%04X-$%04X", start, end - 1);
            if (name[0])
                fprintf(ctx->output, " \"%s\"", name);
            fprintf(ctx->output, " (%u bytes)\n", size);

            /* Scan instruction cache for operands in this range */
            int hit_count = 0;
            for (size_t ii = 0; ii < ctx->instr_cache_count; ii++) {
                const disasm_instr_t *instr = &ctx->instr_cache[ii];
                uint32_t op = instr->operand;

                /* Check if operand falls within the memory range.
                 * For indexed modes, the base address may be below the range
                 * but the effective address within — allow a margin of 256
                 * for X/Y index register values. */
                bool in_range = false;
                switch (instr->addr_mode) {
                    case AM_ABSOLUTE:       /* LDA $nnnn */
                    case AM_ABSOLUTE_X:     /* LDA $nnnn,X */
                    case AM_ABSOLUTE_Y:     /* LDA $nnnn,Y */
                    case AM_ABSOLUTE_LONG:  /* LDA $nnnnnn */
                    case AM_ABSOLUTE_X_LONG:/* LDA $nnnnnn,X */
                        /* Direct hit: operand in range */
                        if (op >= start && op < end)
                            in_range = true;
                        /* Indexed: base may be up to 256 below range */
                        if ((instr->addr_mode == AM_ABSOLUTE_X ||
                             instr->addr_mode == AM_ABSOLUTE_Y ||
                             instr->addr_mode == AM_ABSOLUTE_X_LONG) &&
                            op + 256 >= start && op < end)
                            in_range = true;
                        break;
                    default:
                        break;
                }

                if (!in_range) continue;
                hit_count++;

                /* Determine read vs write */
                const char *rw = "access";
                switch (instr->mnemonic) {
                    case I_STA: case I_STX: case I_STY:
                    case I_STZ: case I_INC: case I_DEC:
                    case I_ASL: case I_LSR: case I_ROL:
                    case I_ROR: case I_TRB: case I_TSB:
                        rw = "write";
                        break;
                    case I_LDA: case I_LDX: case I_LDY:
                    case I_CMP: case I_CPX: case I_CPY:
                    case I_AND: case I_ORA: case I_EOR:
                    case I_ADC: case I_SBC: case I_BIT:
                        rw = "read";
                        break;
                    default:
                        break;
                }

                /* Find containing function */
                const char *func_name = NULL;
                if (ctx->symbols) {
                    /* Walk back to find nearest function label */
                    for (size_t fi = 0; fi < ctx->function_count; fi++) {
                        uint32_t faddr = ctx->functions[fi];
                        if (faddr <= instr->address) {
                            const char *fn = symtab_name_for_value(ctx->symbols, faddr);
                            if (fn) func_name = fn;
                        }
                    }
                }

                /* Format the instruction */
                const char *mnemonic_str = lib65816_mnemonic_str(instr->mnemonic);
                fprintf(ctx->output, ";   $%04X  %-4s $%04X",
                        instr->address,
                        mnemonic_str ? mnemonic_str : "???",
                        op);

                /* Show addressing mode suffix */
                switch (instr->addr_mode) {
                    case AM_ABSOLUTE_X:
                    case AM_ABSOLUTE_X_LONG:
                        fprintf(ctx->output, ",X");
                        break;
                    case AM_ABSOLUTE_Y:
                        fprintf(ctx->output, ",Y");
                        break;
                    default:
                        fprintf(ctx->output, "  ");
                        break;
                }

                if (func_name)
                    fprintf(ctx->output, "  (in %s)", func_name);
                fprintf(ctx->output, "  ; %s\n", rw);

                if (hit_count >= 100) {
                    /* Don't print a numeric "N more": the remaining count of
                     * *matching* references is not known here without a second
                     * pass -- the old code printed the number of remaining
                     * instruction-cache entries, which is wildly wrong. */
                    fprintf(ctx->output, ";   ... (more references omitted)\n");
                    break;
                }
            }

            if (hit_count == 0) {
                fprintf(ctx->output, ";   (no direct references found)\n");
            }
            fprintf(ctx->output, ";\n");
        }
    }


    /* Ledger DSM-33 diagnostic, under DEASM_RELOC_DBG.  DSM-52 recovered the
     * `$F5` sites inside DATA runs; DSM-53 then built the instruction-operand
     * half and recovered ZERO, so where the remaining ones live is unknown and
     * guessing has already cost one build and two corpus runs.  Bucket every
     * intra-segment site by what is actually AT it, so the next attempt starts
     * from a count instead of a hypothesis. */
    if (getenv("DEASM_RELOC_DBG") && ctx->intraseg_sites) {
        size_t code_named = 0, code_unnamed = 0, data_named = 0,
               data_unnamed = 0, mismatch = 0;
        for (size_t i = 0; i < ctx->intraseg_site_count; i++) {
            const struct intraseg_site *s = &ctx->intraseg_sites[i];
            bool code = ctx->is_code && s->flat < ctx->data_size &&
                        (ctx->is_code[s->flat / 8] & (1u << (s->flat % 8)));
            uint32_t stored = 0;
            for (uint8_t b = 0; b < s->size && s->flat + b < ctx->data_size; b++)
                stored |= (uint32_t)ctx->data[s->flat + b] << (8 * b);
            uint32_t mask = (s->size >= 3) ? 0xFFFFFFu : 0xFFFFu;
            bool named = symtab_name_for_value(ctx->symbols,
                                               ctx->base_address + s->tflat) != NULL;
            if ((site_stored(s) & mask) != (stored & mask)) mismatch++;
            else if (code) { if (named) code_named++; else code_unnamed++; }
            else if (named) data_named++;
            else data_unnamed++;
        }
        fprintf(stderr,
                "[DSM33] F5 sites=%zu code+label=%zu code-no-label=%zu "
                "data+label=%zu data-no-label=%zu stored!=target=%zu\n",
                ctx->intraseg_site_count, code_named, code_unnamed,
                data_named, data_unnamed, mismatch);
    }
    return 0;
}

/*===========================================================================
 * Phase 4: Output Formatting Functions
 *===========================================================================*/

/**
 * Format an address according to the specified format
 */
int output_format_address(uint32_t addr, addr_format_t fmt, char *buf, size_t len) {
    if (!buf || len == 0) return 0;

    switch (fmt) {
        case ADDR_FMT_24BIT:
            return snprintf(buf, len, "$%06X", addr & 0xFFFFFF);

        case ADDR_FMT_BANK_OFFSET:
            return snprintf(buf, len, "$%02X/%04X",
                          (addr >> 16) & 0xFF, addr & 0xFFFF);

        case ADDR_FMT_16BIT:
            return snprintf(buf, len, "$%04X", addr & 0xFFFF);

        case ADDR_FMT_DECIMAL:
            return snprintf(buf, len, "%u", addr);

        default:
            return snprintf(buf, len, "$%06X", addr & 0xFFFFFF);
    }
}

/**
 * Format a comment with the specified style
 */
int output_format_comment(const char *text, comment_style_t style, char *buf, size_t len) {
    if (!buf || len == 0) return 0;
    if (!text || !text[0]) {
        buf[0] = '\0';
        return 0;
    }

    switch (style) {
        case COMMENT_STYLE_ASM:
            return snprintf(buf, len, "; %s", text);

        case COMMENT_STYLE_C:
            return snprintf(buf, len, "/* %s */", text);

        case COMMENT_STYLE_CPP:
            return snprintf(buf, len, "// %s", text);

        case COMMENT_STYLE_NONE:
            return snprintf(buf, len, "%s", text);

        default:
            return snprintf(buf, len, "; %s", text);
    }
}

/**
 * Get subsystem display name
 */
static const char *subsystem_display_name(iigs_subsystem_t subsys) {
    switch (subsys) {
        case IIGS_SUBSYS_UNKNOWN:       return "Unknown Subsystem";
        case IIGS_SUBSYS_KEYBOARD:      return "Keyboard";
        case IIGS_SUBSYS_SPEAKER:       return "Speaker";
        case IIGS_SUBSYS_DOC:           return "Audio (DOC/Ensoniq)";
        case IIGS_SUBSYS_VGC:           return "Video Graphics Controller";
        case IIGS_SUBSYS_SHR:           return "Super Hi-Res Graphics";
        case IIGS_SUBSYS_MEMORY:        return "Memory Banking";
        case IIGS_SUBSYS_IWM:           return "Disk I/O (IWM)";
        case IIGS_SUBSYS_SMARTPORT:     return "SmartPort";
        case IIGS_SUBSYS_ADB:           return "ADB (Apple Desktop Bus)";
        case IIGS_SUBSYS_JOYSTICK:      return "Joystick/Paddle";
        case IIGS_SUBSYS_SERIAL:        return "Serial I/O";
        case IIGS_SUBSYS_CLOCK:         return "Real-Time Clock";
        case IIGS_SUBSYS_INTERRUPT:     return "Interrupts";
        case IIGS_SUBSYS_SHADOW:        return "Shadow Memory";
        case IIGS_SUBSYS_MEGA2:         return "Mega II";
        case IIGS_SUBSYS_SLOT:          return "Slot Peripherals";
        case IIGS_SUBSYS_ROM:           return "ROM Control";
        case IIGS_SUBSYS_VIDEO:         return "Video";
        case IIGS_SUBSYS_LANGUAGE_CARD: return "Language Card";
        default:                        return "Unknown Subsystem";
    }
}

/**
 * Format a subsystem header comment
 */
int output_format_subsystem_header(iigs_subsystem_t subsys,
                                   const output_config_t *config,
                                   char *buf, size_t len) {
    if (!buf || len == 0) return 0;

    output_config_t default_config = OUTPUT_CONFIG_DEFAULT;
    const output_config_t *cfg = config ? config : &default_config;

    const char *name = subsystem_display_name(subsys);
    char separator[80];

    /* Create separator line */
    memset(separator, '=', 60);
    separator[60] = '\0';

    int total = 0;

    switch (cfg->comment_style) {
        case COMMENT_STYLE_ASM:
            total = snprintf(buf, len,
                "; %s\n"
                "; === %s ===\n"
                "; %s\n",
                separator, name, separator);
            break;

        case COMMENT_STYLE_C:
            total = snprintf(buf, len,
                "/*\n"
                " * %s\n"
                " * === %s ===\n"
                " * %s\n"
                " */\n",
                separator, name, separator);
            break;

        case COMMENT_STYLE_CPP:
            total = snprintf(buf, len,
                "// %s\n"
                "// === %s ===\n"
                "// %s\n",
                separator, name, separator);
            break;

        case COMMENT_STYLE_NONE:
        default:
            total = snprintf(buf, len, "=== %s ===\n", name);
            break;
    }

    return total;
}

/**
 * Format start of a code block (function, loop, etc.)
 */
int output_format_block_start(const char *name, uint32_t addr,
                              const output_config_t *config,
                              char *buf, size_t len) {
    if (!buf || len == 0) return 0;

    output_config_t default_config = OUTPUT_CONFIG_DEFAULT;
    const output_config_t *cfg = config ? config : &default_config;

    char addr_str[32];
    output_format_address(addr, cfg->addr_format, addr_str, sizeof(addr_str));

    const char *block_name = name ? name : "block";

    switch (cfg->comment_style) {
        case COMMENT_STYLE_ASM:
            return snprintf(buf, len, "; --- %s at %s ---\n",
                          block_name, addr_str);

        case COMMENT_STYLE_C:
            return snprintf(buf, len, "/* --- %s at %s --- */\n",
                          block_name, addr_str);

        case COMMENT_STYLE_CPP:
            return snprintf(buf, len, "// --- %s at %s ---\n",
                          block_name, addr_str);

        case COMMENT_STYLE_NONE:
        default:
            return snprintf(buf, len, "--- %s at %s ---\n",
                          block_name, addr_str);
    }
}

/**
 * Format end of a code block
 */
int output_format_block_end(const output_config_t *config, char *buf, size_t len) {
    if (!buf || len == 0) return 0;

    output_config_t default_config = OUTPUT_CONFIG_DEFAULT;
    const output_config_t *cfg = config ? config : &default_config;

    switch (cfg->comment_style) {
        case COMMENT_STYLE_ASM:
            return snprintf(buf, len, "; --- end ---\n");

        case COMMENT_STYLE_C:
            return snprintf(buf, len, "/* --- end --- */\n");

        case COMMENT_STYLE_CPP:
            return snprintf(buf, len, "// --- end ---\n");

        case COMMENT_STYLE_NONE:
        default:
            return snprintf(buf, len, "--- end ---\n");
    }
}

