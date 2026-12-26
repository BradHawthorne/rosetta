/**
 * @file parser.h
 * @brief Assembly Source Parser
 */

#ifndef ASMIIGS_PARSER_H
#define ASMIIGS_PARSER_H

#include "lib65816.h"
#include "lib65816_opcodes.h"
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*===========================================================================
 * Source Line Types
 *===========================================================================*/

typedef enum {
    LINE_EMPTY,         /* Blank or comment-only line */
    LINE_LABEL,         /* Label definition only */
    LINE_INSTRUCTION,   /* CPU instruction */
    LINE_DIRECTIVE,     /* Assembler directive */
    LINE_MACRO_DEF,     /* Macro definition start */
    LINE_MACRO_END,     /* Macro definition end */
    LINE_MACRO_CALL,    /* Macro invocation */
    LINE_ERROR          /* Parse error */
} line_type_t;

/*===========================================================================
 * Operand Structure
 *===========================================================================*/

typedef struct {
    addr_mode_t mode;           /* Detected addressing mode */
    /* A continued ORCA ENTRY/IMPORT list can span nearly the complete logical
     * source-line limit. Keeping only 256 bytes silently dropped tail symbols
     * such as RPM's readbuf/prname exports. */
    char        expr_text[1024]; /* Expression text (for evaluation) */
    char        expr_text2[64]; /* Second expression (for block move MVN/MVP) */
    uint32_t    value;          /* Evaluated value (if constant) */
    bool        is_resolved;    /* True if value is fully resolved */
    bool        force_dp;       /* Force direct page (<) */
    bool        force_abs;      /* Force absolute (|) */
    bool        force_long;     /* Force long (>) */
    char        index_reg;      /* Index register: 'X', 'Y', 'S', or 0 */
    bool        indirect;       /* Indirect addressing */
    bool        indirect_long;  /* Long indirect ([...]) */
} operand_t;

/*===========================================================================
 * Parsed Line Structure
 *===========================================================================*/

typedef struct {
    line_type_t type;           /* Line type */
    int         line_number;    /* Source line number */
    const char *file_name;      /* Source file name */

    /* Label field */
    char        label[64];      /* Label (if any) */
    bool        has_label;      /* True if label present */
    bool        is_local;       /* True if local label (starts with _) */

    /* Mnemonic/directive field */
    char        mnemonic[64];   /* Mnemonic or directive name */
    mnemonic_t  instr;          /* Parsed instruction (if LINE_INSTRUCTION) */

    /* Operand field */
    operand_t   operand;        /* Parsed operand */

    /* Comment */
    char        comment[256];   /* Comment text */

    /* Error info */
    char        error[256];     /* Error message (if type == LINE_ERROR) */
    int         error_column;   /* Column position of error (1-based, 0 = unknown) */
} parsed_line_t;

/*===========================================================================
 * Parser Context
 *===========================================================================*/

typedef struct {
    bool case_sensitive;        /* Case-sensitive parsing */
    bool allow_c_style;         /* Allow C-style hex (0x) and binary (0b) */
    bool local_labels;          /* Enable local labels */
    char local_prefix;          /* Local label prefix (default: '_') */

    /* Ledger ASM-28.  `process_mnemonic` keeps a `.B/.W/.L/.A` suffix on the
     * mnemonic only for a hardcoded list of compound directive names, and
     * strips it from everything else.  A user macro declared with a suffix
     * parameter (`&lab NAME.&siz &count`) therefore lost its suffix unless
     * it happened to be called one of those names.  The assembler supplies
     * this hook so the parser can ask whether a macro of that base name
     * takes a suffix; NULL keeps the hardcoded behaviour. */
    bool (*is_suffix_macro)(void *user, const char *base);
    void *suffix_macro_user;
    /* Ledger ASM-203: is there a macro of exactly this name (it may hold a
     * `.`, ORCA/M 2.0 p. 335)?  Asked with suffix_macro_user.  NULL: never. */
    bool (*is_macro_name)(void *user, const char *name);

    /* Ledger ASM-120.  MPW `BLANKS OFF` is in force: an unquoted blank ends
     * the operand.  Set only by an explicit BLANKS OFF (MPW's default is ON). */
    bool blanks_off;

    /* Ledger ASM-198.  The line comes from an ORCA/M or APW file (the file's
     * dialect, expr_get_orca_ops()).  ORCA/M 2.0 p. 315: "In-line comments
     * can start in any column past the first space after the operand field";
     * p. 25: "Some assemblers require semi-colons before the comment; ORCA does
     * not."  So the first unquoted blank ends the operand; there is no BLANKS
     * switch.  pp. 26, 307: `*`, `;` or `!` in column one is a comment line. */
    bool orca;
    /* ASM-215: ORCA's operand/comment column rule; only with --dialect-orca, in an ORCA file (the
     * per-file vote alone is a heuristic, and the rule reads tab-separated MPW-style lines as comments). */
    bool orca_columns;
} parser_config_t;

/*===========================================================================
 * Parser Functions
 *===========================================================================*/

/**
 * @brief Parse a single source line
 * @param line The source line text
 * @param config Parser configuration
 * @param out Receives the parsed line
 * @return 0 on success, -1 on error
 */
int parse_line(const char *line, const parser_config_t *config, parsed_line_t *out);

/**
 * @brief Parse operand text and determine addressing mode
 * @param operand_text The operand text
 * @param mnemonic The instruction mnemonic (affects mode selection)
 * @param out Receives parsed operand
 * @return 0 on success, -1 on error
 */
int parse_operand(const char *operand_text, mnemonic_t mnemonic, operand_t *out);

/**
 * @brief Check if a string is a valid label
 * @param str The string to check
 * @return true if valid label, false otherwise
 */
bool is_valid_label(const char *str);

/**
 * @brief Check if a string is a directive
 * @param str The string to check
 * @return true if directive, false otherwise
 */
bool is_directive(const char *str);

/**
 * @brief Get directive name (strips leading period if present)
 * @param str The directive string
 * @return Normalized directive name
 */
const char* normalize_directive(const char *str);

/**
 * @brief Skip whitespace in string
 * @param str The string pointer (modified)
 */
void skip_whitespace(const char **str);

/**
 * @brief Read identifier from string
 * @param str The string pointer (modified)
 * @param out Output buffer
 * @param max_len Maximum length
 * @return Length of identifier read
 */
int read_identifier(const char **str, char *out, size_t max_len);

/* Ledger ASM-03.  read_identifier() silently DROPS characters past max_len-1
 * while still consuming them, so two distinct labels sharing a 63-character
 * prefix became one symbol -- measured: `JMP <long>_two` emitted a jump to the
 * *first* label, with no diagnostic.  This variant reports the truncation so
 * the caller can refuse rather than merge two symbols into one.
 * `*truncated` may be NULL. */
int read_identifier_ex(const char **str, char *out, size_t max_len,
                       bool *truncated);

/**
 * @brief Suggest similar directive or mnemonic for typos
 * @param input The unrecognized input
 * @param suggestion Buffer to receive suggestion message
 * @param sugg_size Size of suggestion buffer
 * @return Best match, or NULL if no close match found
 */
const char* suggest_similar(const char *input, char *suggestion, size_t sugg_size);

#ifdef __cplusplus
}
#endif

#endif /* ASMIIGS_PARSER_H */
