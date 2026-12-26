/**
 * @file macro_preproc.h
 * @brief MPW Macro Preprocessor Directives
 *
 * Implements MPW-compatible macro preprocessor features:
 * - LCLA/LCLC/LCLB: Declare local arithmetic/character/boolean variables
 * - SETA/SETC/SETB: Set variable values
 * - AIF/AGO/ANOP: Conditional and unconditional branching
 * - AMID: String extraction function
 * - C: (count), L: (length) operators
 * - &SYSCNT: Unique counter per macro expansion
 */

#ifndef MACRO_PREPROC_H
#define MACRO_PREPROC_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/*===========================================================================
 * Variable Types
 *===========================================================================*/

typedef enum {
    MACRO_VAR_ARITHMETIC,   /* LCLA/SETA - integer value */
    MACRO_VAR_CHARACTER,    /* LCLC/SETC - string value */
    MACRO_VAR_BOOLEAN       /* LCLB/SETB - 0 or 1 */
} macro_var_type_t;

/*===========================================================================
 * Local Variable Structure
 *===========================================================================*/

typedef struct macro_local_var_s {
    char *name;                     /* Variable name (without &) */
    macro_var_type_t type;          /* Variable type */
    union {
        int64_t num_value;          /* Arithmetic value */
        char *str_value;            /* Character string (heap allocated) */
        int bool_value;             /* Boolean (0 or 1) */
    };
    /* Scope: when true, this variable survives macro_preproc_reset()
     * (MPW's GBLA and bare "set" without explicit scope — persistent
     * across macro expansions). When false, it's a parameter or
     * LCLA-scoped local and is wiped between macro calls. */
    int is_global;
    struct macro_local_var_s *next; /* Linked list */
} macro_local_var_t;

/*===========================================================================
 * Label Structure (for .label branching)
 *===========================================================================*/

typedef struct macro_label_s {
    char *name;                     /* Label name (without .) */
    size_t line_index;              /* Line number in macro body */
    struct macro_label_s *next;     /* Linked list */
} macro_label_t;

/*===========================================================================
 * Symbol Lookup Callback
 *===========================================================================*/

/**
 * Callback function type for looking up symbols in the main symbol table.
 * Used to resolve bare identifiers (like Qpsize) in macro IF conditions.
 * @param user_data Opaque pointer to user context (e.g., codegen_t)
 * @param name Symbol name to look up
 * @param value_out Output value if symbol found
 * @return true if symbol found and value_out is valid
 */
typedef bool (*symbol_lookup_fn)(void *user_data, const char *name, int64_t *value_out);

/* Ledger ASM-249.  The Assembler's own symbol tables for &FINDSYM and
 * &ENTERSYM; table 0 is &SYSGLOBAL, 1 is &SYSLOCAL.  query returns 1 found
 * (value and flags set), 2 found but the value is not determined (an EQU of a
 * relocatable expression), 0 not found, -1 refused with err set.  enter
 * returns 1 entered, 0 not entered, -1 refused with err set. */
typedef int (*symtab_query_fn)(void *user, int table, const char *name, int64_t *value_out,
                               int *flags_out, char *err, size_t err_size);
typedef int (*symtab_enter_fn)(void *user, int table, const char *name, int64_t value,
                               int flags, char *err, size_t err_size);

/*===========================================================================
 * Preprocessor Context
 *===========================================================================*/

typedef struct {
    /* Variable storage */
    macro_local_var_t *local_vars;  /* Linked list of local variables */

    /* Label storage for branching */
    macro_label_t *labels;          /* Dot-prefixed labels (.a, .b, etc.) */

    /* Execution state */
    size_t current_line_index;      /* Current line in macro body */
    bool mexit;                     /* MEXIT encountered */

    /* Global counters */
    uint32_t syscnt;                /* &SYSCNT / &SYSNDX, one value per expansion */

    /* Error handling */
    char *error;                    /* Last error message */

    /* Symbol table callback for resolving bare identifiers */
    symbol_lookup_fn symbol_lookup; /* Optional callback */
    void *symbol_lookup_data;       /* User data for callback */
    bool orca_character_values;     /* Escape character values inside source delimiters. */
    bool orca_builtins;             /* ASM-237: &SYSDATE 'DD MMM YY', &SYSTIME 'HH:MM' */

    /* Ledger ASM-249: MPW symbol-table functions. */
    unsigned error_seq;             /* bumped by every error set */
    symtab_query_fn symtab_query;
    symtab_enter_fn symtab_enter;
    void *symtab_user;
    void *symtbls;                  /* the macro's own &NEWSYMTBL tables */
    int64_t symtbl_next_id;
    bool sys_value_valid;           /* &SYSVALUE holds a determined value */
    bool sys_flags_valid;           /* &SYSFLAGS holds a determined value */
} macro_preproc_ctx_t;

/*===========================================================================
 * Context Management
 *===========================================================================*/

/**
 * Create a new macro preprocessor context
 * @return New context or NULL on allocation failure
 */
macro_preproc_ctx_t* macro_preproc_create(void);

/**
 * Destroy a macro preprocessor context
 * @param ctx Context to destroy
 */
void macro_preproc_destroy(macro_preproc_ctx_t *ctx);

/**
 * Reset context for new macro expansion (preserves syscnt)
 * @param ctx Context to reset
 */
void macro_preproc_reset(macro_preproc_ctx_t *ctx);
/* Ledger ASM-28: like the above, but also clears GLOBAL variables.  Call at
 * the start of each assembly pass/walk -- a global that accumulates across
 * speculative layout walks prevents the layout from ever converging. */
void macro_preproc_reset_all(macro_preproc_ctx_t *ctx);

/**
 * Set symbol lookup callback for resolving bare identifiers
 * @param ctx Preprocessor context
 * @param lookup Callback function
 * @param user_data Opaque data passed to callback
 */
void macro_preproc_set_symbol_lookup(macro_preproc_ctx_t *ctx,
                                     symbol_lookup_fn lookup,
                                     void *user_data);

/**
 * Get last error message
 * @param ctx Preprocessor context
 * @return Error message or NULL
 */
const char* macro_preproc_get_error(macro_preproc_ctx_t *ctx);

/* Ledger ASM-249. */
unsigned macro_preproc_error_seq(macro_preproc_ctx_t *ctx);
void macro_preproc_set_symtab_ops(macro_preproc_ctx_t *ctx, symtab_query_fn query,
                                  symtab_enter_fn enter, void *user);
void macro_preproc_free_symtbls(macro_preproc_ctx_t *ctx);

/*===========================================================================
 * Variable Declaration (LCLA/LCLC/LCLB)
 *===========================================================================*/

/**
 * Declare local arithmetic variable (LCLA)
 * @param ctx Preprocessor context
 * @param name Variable name (without &)
 * @return true on success
 */
bool macro_preproc_lcla(macro_preproc_ctx_t *ctx, const char *name);

/**
 * Declare local character variable (LCLC)
 * @param ctx Preprocessor context
 * @param name Variable name (without &)
 * @return true on success
 */
bool macro_preproc_lclc(macro_preproc_ctx_t *ctx, const char *name);

/**
 * Declare local boolean variable (LCLB)
 * @param ctx Preprocessor context
 * @param name Variable name (without &)
 * @return true on success
 */
bool macro_preproc_lclb(macro_preproc_ctx_t *ctx, const char *name);

/*===========================================================================
 * Variable Assignment (SETA/SETC/SETB)
 *===========================================================================*/

/**
 * Set arithmetic variable value (SETA)
 * @param ctx Preprocessor context
 * @param name Variable name (without &)
 * @param value Integer value
 * @return true on success
 */
bool macro_preproc_seta(macro_preproc_ctx_t *ctx, const char *name, int64_t value);

/**
 * Set character variable value (SETC)
 * @param ctx Preprocessor context
 * @param name Variable name (without &)
 * @param value String value
 * @return true on success
 */
bool macro_preproc_setc(macro_preproc_ctx_t *ctx, const char *name, const char *value);

/**
 * Ledger ASM-250.  Evaluate a SETC operand (str-expr, MPW 3.0 Assembler
 * Reference p. 157) and assign it: the macro-body SETC, shared with open
 * code.  A symbol-table function (&NEWSYMTBL, &ENTERSYM, &FINDSYM,
 * &DELSYMTBL -- SETA functions, p. 145) at the top level of the operand,
 * not as the argument of a string function, is refused with an error and the
 * variable is left unchanged.
 * @return true when the variable was assigned
 */
bool macro_preproc_setc_operand(macro_preproc_ctx_t *ctx, const char *name,
                                const char *operand);

/**
 * Set boolean variable value (SETB)
 * @param ctx Preprocessor context
 * @param name Variable name (without &)
 * @param value Boolean value (0 or non-zero)
 * @return true on success
 */
bool macro_preproc_setb(macro_preproc_ctx_t *ctx, const char *name, int value);

/**
 * Set a LOCAL-scoped character variable (cleared on macro_preproc_reset).
 * Used by macro_expand for macro parameters so they don't promote to
 * globals and persist across expansions.
 */
bool macro_preproc_setc_local(macro_preproc_ctx_t *ctx, const char *name,
                              const char *value);

/**
 * Set a LOCAL-scoped arithmetic variable (cleared on macro_preproc_reset).
 */
bool macro_preproc_seta_local(macro_preproc_ctx_t *ctx, const char *name,
                              int64_t value);

/*===========================================================================
 * Variable Retrieval
 *===========================================================================*/

/**
 * Get arithmetic/boolean variable value
 * @param ctx Preprocessor context
 * @param name Variable name (without &)
 * @param value_out Output value
 * @return true if variable exists
 */
bool macro_preproc_get_num(macro_preproc_ctx_t *ctx, const char *name, int64_t *value_out);

/**
 * Get character variable value
 * @param ctx Preprocessor context
 * @param name Variable name (without &)
 * @param value_out Output pointer to string (do not free)
 * @return true if variable exists and is character type
 */
bool macro_preproc_get_str(macro_preproc_ctx_t *ctx, const char *name, const char **value_out);

/**
 * Get boolean variable value
 * @param ctx Preprocessor context
 * @param name Variable name (without &)
 * @param value_out Output value (0 or 1)
 * @return true if variable exists and is boolean type
 */
bool macro_preproc_get_bool(macro_preproc_ctx_t *ctx, const char *name, int *value_out);

/*===========================================================================
 * String Operations (MPW Functions)
 *===========================================================================*/

/**
 * AMID string extraction: extract substring
 * Syntax: AMID source,start,length
 * @param source Source string
 * @param start 1-based start position
 * @param length Number of characters to extract
 * @param result Output buffer
 * @param result_size Size of output buffer
 * @return true on success
 */
bool macro_preproc_amid(const char *source, int start, int length,
                        char *result, size_t result_size);

/**
 * C: Count operator - count parameters in a list
 * Syntax: C:&param
 * @param value String to count (comma-separated items or empty)
 * @return Number of items (0 if empty, 1+ otherwise)
 */
int macro_preproc_count(const char *value);

/**
 * L: Length operator - get string length
 * Syntax: L:&param
 * @param value String to measure
 * @return String length
 */
int macro_preproc_length(const char *value);

/*===========================================================================
 * Label Management
 *===========================================================================*/

/**
 * Scan macro body for dot-prefixed labels (.a, .b, etc.)
 * @param ctx Preprocessor context
 * @param lines Array of macro body lines
 * @param num_lines Number of lines
 * @return true on success
 */
bool macro_preproc_scan_labels(macro_preproc_ctx_t *ctx,
                                const char **lines, size_t num_lines);

/**
 * Find a label by name
 * @param ctx Preprocessor context
 * @param label_name Label name (without .)
 * @param line_index_out Output line index
 * @return true if label found
 */
bool macro_preproc_find_label(macro_preproc_ctx_t *ctx,
                               const char *label_name, size_t *line_index_out);

/**
 * @brief Find the nearest backward-defined label with the given name.
 *
 * Used for ORCA-style AGO/AIF with `^label` (the back-branch counterpart
 * to `.label`).  Searches for the closest label definition that appears
 * strictly before from_index; if the same label name has multiple
 * definitions inside a macro body, this disambiguates to the most
 * recent one.
 */
bool macro_preproc_find_label_backward(macro_preproc_ctx_t *ctx,
                                        const char *label_name,
                                        size_t from_index,
                                        size_t *line_index_out);

/*===========================================================================
 * Conditional Branching (AIF/AGO/ANOP)
 *===========================================================================*/

/**
 * AIF - Conditional branch
 * @param ctx Preprocessor context
 * @param condition Condition result
 * @param label_name Target label (without .)
 * @return true if branch taken
 */
bool macro_preproc_aif(macro_preproc_ctx_t *ctx, bool condition, const char *label_name);

/**
 * AGO - Unconditional branch
 * @param ctx Preprocessor context
 * @param label_name Target label (without .)
 * @return true if branch successful
 */
bool macro_preproc_ago(macro_preproc_ctx_t *ctx, const char *label_name);

/*===========================================================================
 * Expression Evaluation
 *===========================================================================*/

/**
 * Evaluate arithmetic expression with variable substitution
 * Supports: +, -, *, /, C:&var, L:&var
 * @param ctx Preprocessor context
 * @param expr Expression string
 * @param result_out Output value
 * @return true on success
 */
bool macro_preproc_eval_expr(macro_preproc_ctx_t *ctx, const char *expr, int64_t *result_out);

/**
 * Evaluate condition for AIF
 * Supports: =, <>, <, >, <=, >=
 * @param ctx Preprocessor context
 * @param condition Condition string
 * @return Condition result
 */
bool macro_preproc_eval_condition(macro_preproc_ctx_t *ctx, const char *condition);

/*===========================================================================
 * Variable Substitution
 *===========================================================================*/

/**
 * Substitute &variables in a line
 * @param ctx Preprocessor context
 * @param line Input line
 * @return New string with substitutions (caller must free)
 */
char* macro_preproc_substitute_vars(macro_preproc_ctx_t *ctx, const char *line);

/* Ledger ASM-237.  ORCA/M's predefined &SYSDATE and &SYSTIME (Asm65816 2.1.0
 * STIME: DATESTR 'DD MMM YY', TIMESTR 'HH:MM') in place of MPW's. */
void macro_preproc_set_orca_builtins(macro_preproc_ctx_t *ctx, bool on);

/* Ledger ASM-237.  The text a symbolic parameter stands for, as Asm65816 SYMBL
 * writes it: arithmetic in decimal with a '-' sign, boolean 0 or 1, character
 * the string.  False when no parameter has that name. */
bool macro_preproc_var_text(macro_preproc_ctx_t *ctx, const char *name, char *out, size_t out_size);

/*===========================================================================
 * System Variables
 *===========================================================================*/

/**
 * Get &SYSCNT value and increment counter
 * @param ctx Preprocessor context
 * @return Current SYSCNT value (before increment)
 */
uint32_t macro_preproc_get_syscnt(macro_preproc_ctx_t *ctx);

/*===========================================================================
 * Cleanup Helpers
 *===========================================================================*/

void macro_preproc_free_vars(macro_local_var_t *vars);
void macro_preproc_free_labels(macro_label_t *labels);

#ifdef __cplusplus
}
#endif

#endif /* MACRO_PREPROC_H */
