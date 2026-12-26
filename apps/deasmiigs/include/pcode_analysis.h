/**
 * @file pcode_analysis.h
 * @brief UCSD Pascal p-code multi-pass analysis engine
 *
 * Multi-pass recovery analysis for p-code codefiles:
 *   Pass 1: Label generation at jump targets
 *   Pass 2: Variable naming (locals, globals, params)
 *   Pass 3: Cross-procedure call graph
 *   Pass 4: Type inference from operations
 *   Pass 5: String literal collection and context
 *   Pass 6: Structured output formatting
 *   Pass 7: Native code handoff to lib65816
 *   Pass 8: Project file (.dproj) support
 *   Pass 9: Quality metrics dashboard
 *
 * Reference: Apple Pascal Operating System Reference Manual
 */

#ifndef PCODE_ANALYSIS_H
#define PCODE_ANALYSIS_H

#include "pcode_format.h"
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

/*===========================================================================
 * Constants
 *===========================================================================*/

#define PCODE_MAX_LABELS        512
#define PCODE_MAX_VARS          256
#define PCODE_MAX_GLOBALS       256
#define PCODE_MAX_XREFS         4096
#define PCODE_MAX_STRINGS       256
#define PCODE_MAX_PROC_NAMES    256
#define PCODE_MAX_COMMENTS      256
#define PCODE_LABEL_NAME_LEN    32
#define PCODE_VAR_NAME_LEN      64
#define PCODE_COMMENT_LEN       512

/*===========================================================================
 * Type Inference
 *===========================================================================*/

typedef enum {
    PCODE_TYPE_UNKNOWN = 0,
    PCODE_TYPE_INTEGER,
    PCODE_TYPE_REAL,
    PCODE_TYPE_BOOLEAN,
    PCODE_TYPE_CHAR,
    PCODE_TYPE_STRING,
    PCODE_TYPE_SET,
    PCODE_TYPE_POINTER,
    PCODE_TYPE_PACKED,
    PCODE_TYPE_ARRAY,
    PCODE_TYPE_RECORD,
    PCODE_TYPE_ENUM,
} pcode_inferred_type_t;

/*===========================================================================
 * Pass 1: Labels
 *===========================================================================*/

typedef struct {
    uint16_t offset;                        /* Byte offset in procedure code */
    char name[PCODE_LABEL_NAME_LEN];        /* Label name (L_XXXX, case_N) */
    int ref_count;                          /* Number of references to this label */
    bool is_case;                           /* True if XJP case target */
    int case_value;                         /* Case value (if is_case) */
} pcode_label_t;

typedef struct {
    pcode_label_t labels[PCODE_MAX_LABELS];
    int count;
} pcode_label_set_t;

/*===========================================================================
 * Pass 2: Variables
 *===========================================================================*/

typedef struct {
    int offset;                             /* Word offset in frame/global space */
    char name[PCODE_VAR_NAME_LEN];          /* Variable name */
    pcode_inferred_type_t type;             /* Inferred type */
    int access_count;                       /* Read + write count */
    bool is_param;                          /* True if parameter */
    bool is_global;                         /* True if global variable */
} pcode_var_t;

typedef struct {
    pcode_var_t vars[PCODE_MAX_VARS];
    int count;
} pcode_var_set_t;

/*===========================================================================
 * Pass 3: Cross-References / Call Graph
 *===========================================================================*/

typedef enum {
    PCODE_CALL_LOCAL,       /* CLP — call local procedure */
    PCODE_CALL_BASE,        /* CBP — call base procedure */
    PCODE_CALL_GLOBAL,      /* CGP — call global procedure */
    PCODE_CALL_INTER,       /* CIP — call intermediate procedure */
    PCODE_CALL_EXTERNAL,    /* CXP — call external segment procedure */
    PCODE_CALL_STANDARD,    /* CSP — call standard procedure */
} pcode_call_kind_t;

typedef struct {
    int caller_seg;                 /* Caller segment index */
    int caller_proc;                /* Caller procedure number */
    int callee_seg;                 /* Callee segment (-1 for same seg, CSP) */
    int callee_proc;                /* Callee procedure number (or CSP index) */
    pcode_call_kind_t kind;         /* Call type */
    uint16_t offset;                /* Offset of call instruction */
    const char *callee_name;        /* Resolved name (CSP/CXP names, or NULL) */
} pcode_xref_t;

typedef struct {
    pcode_xref_t xrefs[PCODE_MAX_XREFS];
    int count;
} pcode_xref_set_t;

/*===========================================================================
 * Pass 5: String Literals
 *===========================================================================*/

typedef enum {
    PCODE_STR_UNKNOWN = 0,
    PCODE_STR_PRINT,        /* Used with WRITESTRING/WRITECHAR */
    PCODE_STR_FILENAME,     /* Used with FOPEN/BLOCKIO */
    PCODE_STR_SEARCH,       /* Used with POS */
    PCODE_STR_ASSIGN,       /* Used with SAS (string assign) */
    PCODE_STR_COMPARE,      /* Used in CEQU/CNEQ string comparison */
} pcode_str_usage_t;

typedef struct {
    uint16_t offset;                /* Offset of LSA instruction */
    int seg_idx;                    /* Segment index */
    int proc_num;                   /* Procedure number */
    char text[256];                 /* String content */
    int length;                     /* String length */
    pcode_str_usage_t usage;        /* Inferred usage context */
} pcode_string_t;

typedef struct {
    pcode_string_t strings[PCODE_MAX_STRINGS];
    int count;
} pcode_string_set_t;

/*===========================================================================
 * Pass 8: Project File (.dproj) Support
 *===========================================================================*/

typedef struct {
    int seg_idx;                            /* Segment index */
    int proc_num;                           /* Procedure number */
    char name[PCODE_VAR_NAME_LEN];          /* User-given procedure name */
} pcode_proc_rename_t;

typedef struct {
    int seg_idx;                            /* Segment index */
    int proc_num;                           /* Procedure number */
    int var_offset;                         /* Variable word offset */
    bool is_global;                         /* Global or local */
    char name[PCODE_VAR_NAME_LEN];          /* User-given variable name */
} pcode_var_rename_t;

typedef struct {
    int seg_idx;                            /* Segment index */
    int proc_num;                           /* Procedure number */
    uint16_t offset;                        /* Instruction offset */
    char text[PCODE_COMMENT_LEN];           /* Comment text */
} pcode_user_comment_t;

typedef struct {
    char project_name[128];
    char target_file[256];

    pcode_proc_rename_t proc_names[PCODE_MAX_PROC_NAMES];
    int proc_name_count;

    pcode_var_rename_t var_names[PCODE_MAX_VARS];
    int var_name_count;

    pcode_user_comment_t comments[PCODE_MAX_COMMENTS];
    int comment_count;
} pcode_project_t;

/*===========================================================================
 * Pass 9: Quality Metrics
 *===========================================================================*/

typedef struct {
    int total_segments;
    int total_procedures;
    int total_instructions;
    int total_bytes;

    int named_procedures;       /* Procedures with user-assigned names */
    int typed_variables;        /* Variables with inferred types */
    int resolved_calls;         /* Calls with resolved names */
    int string_literals;        /* String literals found */
    int labels_generated;       /* Jump target labels */
    int xrefs_resolved;         /* Cross-references built */
    int native_procs;           /* HostSegment native procedures */

    int stars;                  /* 1-5 star quality rating */
    float coverage;             /* Percentage of analysis coverage */
} pcode_quality_t;

/*===========================================================================
 * Top-Level Analysis Context
 *===========================================================================*/

typedef struct {
    const pcode_codefile_t *cf;         /* Parsed codefile */

    /* Per-segment, per-procedure label sets */
    pcode_label_set_t **labels;         /* [seg_idx][proc_idx] */

    /* Per-segment, per-procedure local variable sets */
    pcode_var_set_t **local_vars;       /* [seg_idx][proc_idx] */

    /* Global variable set (shared across all procedures) */
    pcode_var_set_t globals;

    /* Call graph (all segments) */
    pcode_xref_set_t xrefs;

    /* String collection (all segments) */
    pcode_string_set_t strings;

    /* Project file (optional, loaded from .dproj) */
    pcode_project_t *project;

    /* Quality metrics */
    pcode_quality_t quality;

    /* Options */
    bool show_quality;
    bool verbose;
} pcode_analysis_t;

/*===========================================================================
 * API: Analysis Lifecycle
 *===========================================================================*/

/** Create analysis context for a parsed codefile */
pcode_analysis_t *pcode_analysis_create(const pcode_codefile_t *cf);

/** Destroy analysis context and free all memory */
void pcode_analysis_destroy(pcode_analysis_t *ctx);

/*===========================================================================
 * API: Analysis Passes
 *===========================================================================*/

/** Pass 1: Collect labels at all jump targets */
int pcode_collect_labels(pcode_analysis_t *ctx);

/** Pass 2: Name local and global variables */
int pcode_name_variables(pcode_analysis_t *ctx);

/** Pass 3: Build cross-procedure call graph */
int pcode_build_call_graph(pcode_analysis_t *ctx);

/** Pass 4: Infer variable types from operations */
int pcode_infer_types(pcode_analysis_t *ctx);

/** Pass 5: Collect string literals and infer usage */
int pcode_collect_strings(pcode_analysis_t *ctx);

/** Run all analysis passes (1-5) */
int pcode_run_analysis(pcode_analysis_t *ctx);

/*===========================================================================
 * API: Query Functions
 *===========================================================================*/

/** Find a label at the given offset in a procedure */
const pcode_label_t *pcode_find_label(const pcode_analysis_t *ctx,
                                       int seg_idx, int proc_idx,
                                       uint16_t offset);

/** Find a local variable by offset */
const pcode_var_t *pcode_find_local(const pcode_analysis_t *ctx,
                                     int seg_idx, int proc_idx,
                                     int offset);

/** Find a global variable by offset */
const pcode_var_t *pcode_find_global(const pcode_analysis_t *ctx,
                                      int offset);

/** Get callers of a procedure */
int pcode_get_callers(const pcode_analysis_t *ctx, int seg_idx, int proc_num,
                      const pcode_xref_t **out, int max_results);

/** Get callees of a procedure */
int pcode_get_callees(const pcode_analysis_t *ctx, int seg_idx, int proc_num,
                      const pcode_xref_t **out, int max_results);

/** Get user-assigned procedure name (from project file) */
const char *pcode_get_proc_name(const pcode_analysis_t *ctx,
                                 int seg_idx, int proc_num);

/** Get user-assigned variable name (from project file) */
const char *pcode_get_var_name(const pcode_analysis_t *ctx,
                                int seg_idx, int proc_num,
                                int offset, bool is_global);

/** Get user comment at offset */
const char *pcode_get_comment(const pcode_analysis_t *ctx,
                               int seg_idx, int proc_num,
                               uint16_t offset);

/*===========================================================================
 * API: Pass 6 — Enhanced Output
 *===========================================================================*/

/** Disassemble entire codefile with analysis annotations */
int pcode_disasm_analyzed(const pcode_analysis_t *ctx, FILE *out);

/*===========================================================================
 * API: Pass 8 — Project Files
 *===========================================================================*/

/** Load a .dproj project file (JSON format) */
int pcode_project_load(pcode_analysis_t *ctx, const char *path);

/** Save a .dproj project file (JSON format) */
int pcode_project_save(const pcode_analysis_t *ctx, const char *path);

/*===========================================================================
 * API: Pass 9 — Quality Metrics
 *===========================================================================*/

/** Compute quality metrics for the analysis */
int pcode_compute_quality(pcode_analysis_t *ctx);

/** Print quality report */
void pcode_print_quality(const pcode_analysis_t *ctx, FILE *out);

/*===========================================================================
 * API: Type Names
 *===========================================================================*/

/** Get string name for an inferred type */
const char *pcode_type_name(pcode_inferred_type_t type);

#ifdef __cplusplus
}
#endif

#endif /* PCODE_ANALYSIS_H */
