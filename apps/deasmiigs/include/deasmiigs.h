/**
 * @file deasmiigs.h
 * @brief Main disassembler API header
 *
 * DeAsmIIgs - 65816 Disassembler/Decompiler for Apple IIgs
 * Part of the Project Rosetta Toolchain v2.0.0
 */

#ifndef DEASMIIGS_H
#define DEASMIIGS_H

#include "lib65816.h"
#include "lib65816_opcodes.h"
#include "lib65816_omf.h"
#include "lib65816_symbols.h"
#include "lib65816_cpu.h"
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*===========================================================================
 * Version
 *===========================================================================*/

/* Version macros (may be overridden by rosetta_version.h) */
#ifndef DEASMIIGS_VERSION_MAJOR
#define DEASMIIGS_VERSION_MAJOR 2
#endif
#ifndef DEASMIIGS_VERSION_MINOR
#define DEASMIIGS_VERSION_MINOR 0
#endif
#ifndef DEASMIIGS_VERSION_PATCH
#define DEASMIIGS_VERSION_PATCH 0
#endif
/* Ledger DOC-03.  This used to define the version unconditionally, which
 * SHADOWED platform/include/rosetta_version.h -- that header guards its own
 * definition with #ifndef, so whichever was included first won, and this one
 * won.  The result: `--version` reported 2.0.0 while the canonical version
 * was 3.0.0, in the same binary that printed "Toolchain v3.0.0" on the next
 * line.  Defer to the one source of truth. */
#include "rosetta_version.h"
#ifndef DEASMIIGS_VERSION_STRING
#define DEASMIIGS_VERSION_STRING ROSETTA_VERSION_STRING
#endif

/*===========================================================================
 * Disassembler Options
 *===========================================================================*/

typedef struct {
    /* Input/Output */
    const char *input_file;         /* Input OMF or binary file */
    const char *output_file;        /* Output assembly file */
    const char *symbol_file;        /* External symbol file (optional) */

    /* Disassembly options */
    bool verbose;                   /* Verbose output (legacy, maps to verbosity=3) */
    bool show_bytes;                /* Show hex bytes in output */
    bool show_addresses;            /* Show addresses in output */
    bool uppercase;                 /* Uppercase mnemonics */

    /* Output verbosity level (Sprint 6.1) */
    enum {
        VERBOSITY_RAW       = 0,    /* Mechanical disassembly only, no analysis */
        VERBOSITY_BASIC     = 1,    /* Basic labels and minimal comments */
        VERBOSITY_NORMAL    = 2,    /* Normal output with common annotations */
        VERBOSITY_ANNOTATED = 3     /* Full analysis with all annotations */
    } verbosity_level;

    /* Pseudocode output (Sprint 6.2) */
    bool show_pseudocode;           /* Generate C-like pseudocode comments */

    /* Structure definitions (Sprint 6.3) */
    const char *struct_file;        /* Custom structure definition file */
    bool show_struct_access;        /* Annotate structure field accesses */

    /* Project file support (Sprint 6.4) */
    const char *project_file;       /* Project file (.dproj) or directory */

    /* --coverage FILE: an execution-coverage bitmap from a gssquared run
     * (A2GSPU_COVERAGE / A2GSPU_COVERAGE_OUT).  Every byte the real CPU executed
     * is code BY OBSERVATION, which turns the code-vs-data split from a heuristic
     * into a measurement.  Treated as positive evidence ONLY: a byte absent from
     * the bitmap is "not proven code" for that run, never "proven data". */
    const char *coverage_file;
    /* LOOPA-14: a --coverage file that cannot be read or parsed is a hard
     * error; --coverage-optional downgrades that to a warning and proceeds
     * without the evidence.  Integrity and identity refusals stay hard. */
    bool coverage_optional;
    const char *coverage_plan_file;      /* Export bound runtime mapping, then exit */
    const char *coverage_runtime_segments;/* INDEX@HEX,...; raw=0, OMF physical 1-based */

    /* Analysis options */
    bool trace_flow;                /* Trace code flow */
    bool auto_symbols;              /* Auto-generate symbols */
    bool detect_data;               /* Detect data regions */

    /* Input format */
    enum {
        DISASM_INPUT_AUTO,          /* Auto-detect format */
        DISASM_INPUT_OMF,           /* OMF file */
        DISASM_INPUT_BINARY,        /* Raw binary */
        DISASM_INPUT_UCSD_PASCAL    /* UCSD Pascal .CODE file */
    } input_format;

    /* Output format */
    enum {
        DISASM_OUTPUT_ASM,          /* Assembly source (default) */
        DISASM_OUTPUT_JSON,         /* JSON format for tooling */
        DISASM_OUTPUT_LISTING,      /* Listing format with addresses/bytes */
        DISASM_OUTPUT_DOT,          /* GraphViz DOT format for CFG */
        DISASM_OUTPUT_MARKDOWN,     /* Markdown report format */
        DISASM_OUTPUT_HTML          /* Interactive HTML format */
    } output_format;

    /* For binary input */
    uint32_t load_address;          /* Load address for binary */
    uint32_t entry_point;           /* Entry point for analysis */

    /* CPU state assumptions */
    bool start_native;              /* Start in native mode */
    bool start_long_a;              /* Start with 16-bit A */
    bool start_long_i;              /* Start with 16-bit X/Y */
    bool force_emulation;           /* DSM-107: --emulation, no entry-width choice */

    /* CPU target (for instruction validation) */
    cpu_target_t cpu_target;        /* Target CPU: CPU_6502, CPU_65C02, CPU_65816 */
    bool cpu_strict;                /* Treat CPU-incompatible opcodes as data */

    /* Clean output mode: suppress machine-analysis noise, keep useful comments */
    bool clean_output;

    /* Equate emission: substitute named equates for hardware/ROM addresses */
    bool emit_equates;

    /* Quality metrics report */
    bool quality_report;

    /* Statistics (Sprint 3.3) */
    bool show_stats;                /* Show input file statistics */

    /* Cross-reference export (Sprint 3.5) */
    const char *xref_json_file;     /* JSON xref output file (optional) */
    const char *xref_html_file;     /* HTML xref output file (optional) */

    /* Inline string subroutine registry (recovery iteration 26) */
    #define MAX_INLINE_STRING_FUNCS 16
    uint32_t inline_string_addrs[16]; /* Addresses of inline-string subroutines */
    uint8_t  inline_string_terms[16]; /* Terminator byte for each (default $00) */
    int      inline_string_count;     /* Number of registered entries */
    bool     auto_inline_strings;     /* Auto-detect inline string subroutines */

    /* BLOAD cross-reference (recovery iteration 26) */
    bool     bload_report;            /* --bload-report: emit DOS file operations summary */
    #define MAX_MEMORY_XREF_RANGES 32
    struct {
        uint32_t start;               /* Start address (inclusive) */
        uint32_t end;                 /* End address (exclusive) */
        char     name[32];            /* Optional label, e.g. "CON@" */
    } memory_xref_ranges[MAX_MEMORY_XREF_RANGES];
    int      memory_xref_count;       /* Number of registered memory ranges */
} disasm_options_t;

/*===========================================================================
 * Disassembler Context
 *===========================================================================*/

typedef struct disasm_context_s disasm_context_t;

/*===========================================================================
 * Disassembled Instruction
 *===========================================================================*/

typedef struct {
    uint32_t address;               /* Address of instruction */
    uint8_t bytes[6];               /* Raw bytes (6 for extended long,Y) */
    int byte_count;                 /* Number of bytes */
    mnemonic_t mnemonic;            /* Instruction mnemonic */
    addr_mode_t addr_mode;          /* Addressing mode */
    uint32_t operand;               /* Operand value */
    char text[64];                  /* Formatted text */
    const char *label;              /* Label at this address (if any) */
    const char *comment;            /* Comment (if any) */
    cpu_state_t cpu_state;          /* CPU state at this point */
} disasm_instr_t;

/*===========================================================================
 * API Functions
 *===========================================================================*/

/**
 * Create a new disassembler context
 * @param options Disassembler options
 * @return New context or NULL on error
 */
disasm_context_t* disasm_create(const disasm_options_t *options);

/**
 * Free a disassembler context
 * @param ctx Context to free
 */
void disasm_free(disasm_context_t *ctx);

/**
 * Disassemble input file
 * @param ctx Disassembler context
 * @return 0 on success, non-zero on error
 */
int disasm_execute(disasm_context_t *ctx);

/**
 * Set AI enrichment parameters on the disassembly context.
 * AI enrichment runs inside disasm_execute after analysis, before output.
 * @param ctx Disassembly context
 * @param ai_ctx AI context (opaque, cast to ai_context_t* internally)
 * @param name_mode Enable function naming pass
 * @param describe_mode Enable function description pass
 */
void disasm_set_ai(disasm_context_t *ctx, void *ai_ctx,
                   bool name_mode, bool describe_mode);

/**
 * Disassemble a single instruction from memory
 * @param data Pointer to instruction bytes
 * @param size Available bytes
 * @param address Address for display
 * @param state CPU state for M/X flag tracking
 * @param out Output instruction structure
 * @return Number of bytes consumed, or -1 on error
 */
int disasm_instruction(const uint8_t *data, size_t size, uint32_t address,
                       const cpu_state_t *state, disasm_instr_t *out);

/**
 * Format instruction as text
 * @param instr Instruction to format
 * @param buf Output buffer
 * @param buf_size Buffer size
 * @return Pointer to buf
 */
char* disasm_format_instruction(const disasm_instr_t *instr, char *buf, size_t buf_size);

/**
 * Get error count
 * @param ctx Disassembler context
 * @return Number of errors
 */
int disasm_get_error_count(const disasm_context_t *ctx);

/**
 * Get last error message
 * @param ctx Disassembler context
 * @return Error message or NULL
 */
const char* disasm_get_error(const disasm_context_t *ctx);

/**
 * Export auto-generated and user symbols to JSON file
 * @param ctx Disassembler context (must have been executed)
 * @param filename JSON file to write
 * @return 0 on success, -1 on error
 */
int disasm_export_symbols_json(const disasm_context_t *ctx, const char *filename);

#ifdef __cplusplus
}
#endif

#endif /* DEASMIIGS_H */
