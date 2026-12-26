/**
 * @file asmiigs.h
 * @brief Main assembler API header
 *
 * AsmIIgs - 65816 Cross-Assembler for Apple IIgs
 * Part of the Project Rosetta Toolchain v2.0.0
 */

#ifndef ASMIIGS_H
#define ASMIIGS_H

#include "lib65816.h"
#include "lib65816_opcodes.h"
#include "lib65816_symbols.h"
#include "lib65816_omf.h"
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*===========================================================================
 * Version
 *===========================================================================*/

#define ASMIIGS_VERSION_MAJOR 2
#define ASMIIGS_VERSION_MINOR 0
#define ASMIIGS_VERSION_PATCH 0
/* Ledger DOC-03.  This used to define the version unconditionally, which
 * SHADOWED platform/include/rosetta_version.h -- that header guards its own
 * definition with #ifndef, so whichever was included first won, and this one
 * won.  The result: `--version` reported 2.0.0 while the canonical version
 * was 3.0.0, in the same binary that printed "Toolchain v3.0.0" on the next
 * line.  Defer to the one source of truth. */
#include "rosetta_version.h"
#ifndef ASMIIGS_VERSION_STRING
#define ASMIIGS_VERSION_STRING ROSETTA_VERSION_STRING
#endif

/*===========================================================================
 * Assembler Options
 *===========================================================================*/

typedef struct {
    /* Input/Output */
    const char *input_file;         /* Source file path */
    const char *output_file;        /* Output OMF file path */
    const char *listing_file;       /* Listing file path (optional) */

    /* Include paths */
    const char **include_paths;
    int include_path_count;

    /* Pre-include files: assembled before the main source (MPW made
     * common macro files available by default; some source files
     * assume they are present without an explicit INCLUDE). */
    const char **pre_includes;
    int pre_include_count;

    /* Assembly options */
    bool case_sensitive;            /* Case-sensitive symbols */
    bool generate_listing;          /* Generate listing file */
    bool verbose;                   /* Verbose output */
    int max_errors;                 /* Max errors before abort (0=unlimited) */

    /* CPU options */
    bool start_native;              /* Start in native mode (vs emulation) */
    bool start_long_a;              /* Start with 16-bit accumulator */
    bool start_long_i;              /* Start with 16-bit index */
    int cpu_target;                 /* Target CPU (CPU_6502, CPU_65C02, CPU_65816) */

    /* Output options */
    uint16_t file_type;             /* ProDOS file type ($B3=S16, $B5=EXE) */
    uint32_t aux_type;              /* ProDOS aux type (load address) */

    /* Statistics (Sprint 3.3) */
    bool show_stats;                /* Show output file statistics */

    /* Optimization */
    bool optimize;                  /* Enable peephole optimizer (-O) */

    /* Strict mode options (for ROM validation) */
    bool no_branch_expand;          /* Don't auto-expand branches (error instead) */
    bool ds_words;                  /* ASM-112 --ds-words: size-less DS counts words (MPW AsmIIGS) */
    bool print_nowarn;              /* ASM-245 -w / --nowarn: MPW Asm `-w`, same as PRINT NOWARN */
    bool mv_long_banks;             /* ASM-113 --mv-long-banks: MVN/MVP bank = bits 16-23 (MPW AsmIIGS) */

    /* ASM-FIX-001: Branch relaxation — tighten pessimized forward-ref
     * BRA and conditional expansion sites back to short form when the
     * target turns out to be in range.  Default ON as of 2026-04-23
     * after validation across the GS/OS 6.0.1 corpus and the Serial
     * driver (Phases 1+2+3 + equate-shift).  Set explicitly to false
     * via --no-relax-branches to preserve the old pessimized output. */
    bool relax_branches;

    /* Cycle counting in listings */
    bool show_cycles;               /* --cycles: show cycle counts in listing */

    /* Mode switch analysis */
    bool warn_mode;                 /* --warn-mode: warn on redundant SEP/REP */
    /* --strict-symbols: promote the two symbol-table diagnostics that are
     * SILENT MISCOMPILES into hard errors -- an unresolved expression (emitted
     * as 0) and a duplicate definition (frozen at first-def). Both currently
     * warn and ship. Downstream builds have been grepping stderr text for them,
     * which is fragile: a2engine's own output filter once hid every MULTIDEF it
     * was meant to catch. Default OFF, so existing builds are unaffected. */
    bool strict_symbols;

    /* Cross-reference listing */
    bool show_cref;                 /* --cref: show symbol cross-reference */

    /* Debug info sidecar */
    bool emit_debug_info;           /* -g: emit Rosetta debug sidecar */
    const char *debug_info_file;    /* --debug-file override */

    /* Dependency file generation (-MD) */
    bool emit_deps;                 /* -MD flag: emit Make dependency file */
    const char *dep_file;           /* -MF override (default: output with .d ext) */
    const char *dep_target;         /* -MT override (default: output file name) */

    /* Pre-defined symbols (-D NAME=VALUE) */
    const char *defines[64];        /* "NAME=VALUE" or just "NAME" (=1) */
    int define_count;

    /* E-INGEST: read-only dialect auto-detect pre-pass + manifest. Both default
     * INERT (the pre-pass scores all owned files MPW -> verbatim emit path ->
     * boot golden by construction). See ingest.h / m0/ROSETTA_MASTER_PLAN.md. */
    const char *ingest_report;      /* --ingest-report FILE: write JSON manifest */
    bool dialect_orca;              /* --dialect-orca: pin the ORCA binding       */
    /* Ledger ASM-178: true when no --bind-pipe and no --dialect-orca fixed the expression dialect, so each source
     * file's `|` follows that file's own dialect (ORCA/APW shift, MPW IIGS OR; ingest_expr_dialect_file). */
    bool expr_dialect_auto;
    /* Ledger ASM-180: --bind-pipe fixed `|` for every file; the per-file dialect still selects the other operators. */
    bool pipe_fixed;

    /* F-FAILLOUD: escalate silent-lossy emit paths (DP-direct / abs-long /
     * 8-bit-immediate truncations, ACTR silent no-op, >64K cRELOC; MNOTE left by ASM-196) from
     * soft warnings to located diagnostics + non-zero exit. DEFAULT OFF: the
     * flagged sites are dead on the 20 owned boot files so neither OFF nor ON
     * changes emitted bytes. Gated by --strict-emit / ROSETTA_STRICT_EMIT via
     * the I-FLAGSCAFFOLD value-gate idiom. See m0/ROSETTA_MASTER_PLAN.md. */
    bool strict_emit;               /* --strict-emit: fail loud on lossy emit     */

    /* C-TOOL (master-plan item C-TOOL): enable the _TOOL self-numbering typed
     * toolbox-call statement's CODE EMISSION. DEFAULT OFF. _TOOL is a NEW
     * keyword in neither dialect's namespace, so no owned boot file reaches it
     * -> the 20-file byte-identity + boot golden 8F4CD989 hold by construction.
     * Gated by --tool-emit / ROSETTA_TOOL_EMIT, OR by the --dialect-orca master
     * group, via the I-FLAGSCAFFOLD value-gate idiom. */
    bool tool_emit;                 /* --tool-emit: _TOOL self-numbering emit     */

    /* F-BYTEID (F-SUPER): emit SUPER ($F7) INTERSEG compaction on output.
     * DEFAULT OFF. When OFF the OMF writer emits one cINTERSEG ($F6) per
     * interseg VERBATIM, so the 20 owned files + boot golden 8F4CD989 hold by
     * construction. Gated by --super-interseg (CLI only, ledger ASM-187);
     * threaded to omf_file_write_opts(). */
    bool super_interseg;            /* --super-interseg: SUPER $F7 interseg (OFF) */
    /* F-WIDERELOC (F-BYTEID): escalate a >64K-offset/value reloc or a
     * >64K/seg>255 interseg to the full-width RELOC ($E2) / INTERSEG ($E3) form
     * instead of silently truncating the compact cRELOC/cINTERSEG. DEFAULT OFF =>
     * every reloc compact (20 owned files + boot golden 8F4CD989 byte-identical
     * by construction; no owned file has a >64K reloc). Gated by --wide-reloc /
     * ROSETTA_WIDE_RELOC; threaded to omf_file_write_opts(). */
    bool wide_reloc;                /* --wide-reloc: $E2/$E3 wide escalation (OFF) */

    /* --format bin: emit a FLAT binary (the concatenated segment bodies at their
     * ORG) instead of OMF.  Apple II/IIe targets ship flat ORG'd binaries -- an
     * Ultima-class overlay is BLOADed straight to its load address -- so an
     * OMF-only assembler forced every such build through a separate extraction
     * step.  OMF remains the default; this only changes the container. */
    bool output_flat_bin;           /* --format bin: flat binary output (OFF) */

    /* L-LONGTAIL: --lint enables the DB-driven MLI->GS/OS migration linter as an
     * opt-in reporting pass — code that bypasses the GS/OS FST drivers (direct
     * ProDOS READ_BLOCK/WRITE_BLOCK via JSR $BF00) is flagged.  DEFAULT OFF and
     * additive: OFF = the prior behavior (the existing soft MLI warnings), no
     * emitted byte changes either way.  Gated by --lint / ROSETTA_LINT. */
    bool lint;                      /* --lint: opt-in MLI->GS/OS migration lint   */

    /* Appended to preserve all existing option-field offsets. */
    const char *macro_args_specs[64]; /* --macro-args=orca|mpw:<exact file> */
    int macro_args_count;
} asm_options_t;

/*===========================================================================
 * Assembler Context
 *===========================================================================*/

typedef struct asm_context_s asm_context_t;

/*===========================================================================
 * API Functions
 *===========================================================================*/

/**
 * Create a new assembler context
 * @param options Assembler options
 * @return New context or NULL on error
 */
asm_context_t* asm_create(const asm_options_t *options);

/**
 * Free an assembler context
 * @param ctx Context to free
 */
void asm_free(asm_context_t *ctx);

/**
 * Assemble a source file
 * @param ctx Assembler context
 * @return 0 on success, non-zero on error
 */
int asm_assemble(asm_context_t *ctx);

/**
 * Get error count
 * @param ctx Assembler context
 * @return Number of errors encountered
 */
/* Ledger INT-01: hand the tool-rendered dialect fragment to the manifest.
 * main.c owns DIALECT_FLAGS_IMPL and so is the only TU that can walk the
 * registry; asm_context_t is opaque to it, hence this accessor rather than
 * a reach into ctx->manifest. */
void asm_set_dialect_json(asm_context_t *ctx, const char *json);

int asm_get_error_count(const asm_context_t *ctx);

/**
 * Get warning count
 * @param ctx Assembler context
 * @return Number of warnings encountered
 */
int asm_get_warning_count(const asm_context_t *ctx);

/**
 * Get last error message
 * @param ctx Assembler context
 * @return Error message or NULL
 */
const char* asm_get_error(const asm_context_t *ctx);

#ifdef __cplusplus
}
#endif

#endif /* ASMIIGS_H */
