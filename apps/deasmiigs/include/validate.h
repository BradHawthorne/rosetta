/**
 * @file validate.h
 * @brief Round-trip validation for disassembly quality
 *
 * Validates disassembler output by reassembling and comparing
 * against the original binary. This ensures the disassembly
 * produces correct, reassemblable output.
 *
 * Part of Sprint 7.1 - Validation Framework
 */

#ifndef VALIDATE_H
#define VALIDATE_H

#include <stdio.h>
#include <stdbool.h>
#include <stdint.h>
#include <time.h>

#ifdef __cplusplus
extern "C" {
#endif

/*===========================================================================
 * Validation Result
 *===========================================================================*/

typedef enum {
    VAL_STATUS_PASS,            /* Round-trip successful */
    VAL_STATUS_PASS_SIZE_ONLY,  /* Size-only pass (content may differ) */
    VAL_STATUS_FAIL_DECOMPILE,  /* Decompilation failed */
    VAL_STATUS_FAIL_ASSEMBLE,   /* Reassembly failed */
    VAL_STATUS_FAIL_SIZE,       /* Size mismatch */
    VAL_STATUS_FAIL_CONTENT,    /* Content mismatch (same size) */
    VAL_STATUS_FAIL_NOT_OMF,    /* Input is not valid OMF */
    VAL_STATUS_FAIL_IO,         /* I/O error */
    VAL_STATUS_FAIL_TIMEOUT     /* Operation timed out */
} val_status_t;

typedef struct {
    val_status_t status;        /* Overall status */

    /* File info */
    const char *input_file;     /* Original input file */
    uint32_t input_size;        /* Size of input file */
    uint32_t rebuilt_size;      /* Size of rebuilt file */

    /* Checksums (MD5) */
    char input_hash[33];        /* MD5 of original file */
    char rebuilt_hash[33];      /* MD5 of rebuilt file */

    /* Metrics */
    uint32_t segment_count;     /* Number of segments */
    uint32_t asm_lines;         /* Lines in ASM output */
    double elapsed_ms;          /* Total time in milliseconds */

    /* Ledger DSM-02: true only once the two files have actually been read and
     * compared. Every early return leaves it false, so a report can no longer
     * claim a verification that never ran. */
    bool content_compared;

    /* Difference info (if mismatch) */
    uint32_t first_diff_offset; /* Offset of first difference */
    uint32_t diff_count;        /* Number of differing bytes */

    /* Error message */
    char error[256];            /* Detailed error message */
} val_result_t;

/*===========================================================================
 * Validation Options
 *===========================================================================*/

typedef struct {
    bool verbose;               /* Print progress */
    bool keep_files;            /* Keep intermediate files */
    const char *output_dir;     /* Directory for intermediate files */
    const char *assembler_path; /* Path to asmiigs (NULL=auto) */
    int timeout_seconds;        /* Timeout per operation (0=no timeout) */
    bool compare_exact;         /* Require exact byte match (default TRUE
                                 * as of AUDIT_REMEDIATION D-6).  Set to
                                 * false to allow size-only pass via
                                 * --validate-size-only. */

    /* ---- Raw-binary round-trip -------------------------------------------
     * Previously this path was OMF-only: a flat Apple II binary was rejected
     * outright ("Input is not a valid OMF file"), and the disassembly step
     * hardcoded 65816/native/long-A/long-I regardless of what the caller
     * asked for.  That made CIDAR's byte-identical invariant unenforceable on
     * its primary input class (6502/65C02 Apple II binaries).
     *
     * When binary_input is true the input is a flat binary loaded at
     * load_address, disassembled for cpu_target, and compared against the
     * rebuilt OMF's SEGMENT BODY -- an OMF wraps the code in a 44+ byte
     * header plus LCONST/DS records, so a whole-file compare can never match
     * a raw binary. */
    bool binary_input;          /* Input is a flat binary, not OMF */
    uint32_t load_address;      /* Load address for binary input */
    uint32_t entry_point;       /* Entry point for analysis (0 = load_address) */
    int cpu_target;             /* cpu_target_t value: CPU_6502/65C02/65816 */
    bool start_native;          /* 65816: start in native mode */
    bool start_long_a;          /* 65816: start with 16-bit A */
    bool start_long_i;          /* 65816: start with 16-bit X/Y */
    bool detect_data;           /* Run data-region detection (was dropped) */
} val_options_t;

/* Default options — AUDIT_REMEDIATION D-6 (2026-04): the default round-trip
 * mode enforces exact-byte equality.  Previously this was false, which
 * allowed a size-only pass to silently succeed when the rebuilt bytes
 * differed from the input, masking real disassembler regressions.  Callers
 * that specifically want the lenient behavior must opt in explicitly. */
#define VAL_OPTIONS_DEFAULT { \
    .verbose = false, \
    .keep_files = false, \
    .output_dir = NULL, \
    .assembler_path = NULL, \
    .timeout_seconds = 60, \
    .compare_exact = true, \
    .binary_input = false, \
    .load_address = 0, \
    .entry_point = 0, \
    .cpu_target = CPU_65816, \
    .start_native = true, \
    .start_long_a = true, \
    .start_long_i = true, \
    .detect_data = false \
}

/*===========================================================================
 * API Functions
 *===========================================================================*/

/**
 * Validate a single OMF file via round-trip
 * @param input_file Path to OMF file
 * @param options Validation options
 * @param result Output validation result
 * @return true on pass, false on fail
 */
bool validate_roundtrip(const char *input_file,
                        const val_options_t *options,
                        val_result_t *result);

/**
 * Get human-readable status string
 * @param status Validation status
 * @return Status string
 */
const char *val_status_string(val_status_t status);

/**
 * Print validation result
 * @param result Validation result
 * @param fp Output stream
 */
void val_print_result(const val_result_t *result, FILE *fp);

/**
 * Print validation result as JSON
 * @param result Validation result
 * @param fp Output stream
 */
void val_print_json(const val_result_t *result, FILE *fp);

/**
 * Compare two binary files
 * @param file1 First file path
 * @param file2 Second file path
 * @param first_diff Output: offset of first difference
 * @param diff_count Output: number of differing bytes
 * @return true if files are identical
 */
bool val_compare_files(const char *file1, const char *file2,
                       uint32_t *first_diff, uint32_t *diff_count);

/**
 * Calculate MD5 hash of file
 * @param file_path Path to file
 * @param hash_out Output buffer (33 bytes for hex string + null)
 * @return true on success
 */
bool val_md5_file(const char *file_path, char *hash_out);

/**
 * Check if file appears to be valid OMF
 * @param file_path Path to file
 * @return true if file looks like OMF
 */
bool val_is_omf(const char *file_path);

#ifdef __cplusplus
}
#endif

#endif /* VALIDATE_H */
