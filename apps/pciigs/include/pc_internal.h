/**
 * @file pc_internal.h
 * @brief pciigs Pascal Compiler Internal Types
 *
 * Token types, AST node types, and compiler state for the ORCA/Pascal-
 * compatible front-end targeting Apple IIgs via the libcg backend.
 *
 * Language target: ISO 7185 Standard Pascal with ORCA/Pascal extensions
 * (USES, STRING type, otherwise-in-case, inline).
 */

#ifndef PC_INTERNAL_H
#define PC_INTERNAL_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include "platform_compat.h"

#ifdef __cplusplus
extern "C" {
#endif

/*===========================================================================
 * Token Types
 *===========================================================================*/

typedef enum {
    /* Special */
    PC_TOK_EOF = 0,
    PC_TOK_ERROR,

    /* Literals */
    PC_TOK_INT_LIT,         /* 42 */
    PC_TOK_REAL_LIT,        /* 3.14, 1.0E5 */
    PC_TOK_CHAR_LIT,        /* 'A' or #65 */
    PC_TOK_STRING_LIT,      /* 'hello world' */

    /* Identifier */
    PC_TOK_IDENT,

    /* Pascal Reserved Words */
    PC_TOK_AND,
    PC_TOK_ARRAY,
    PC_TOK_BEGIN,
    PC_TOK_CASE,
    PC_TOK_CONST,
    PC_TOK_DIV,
    PC_TOK_DO,
    PC_TOK_DOWNTO,
    PC_TOK_ELSE,
    PC_TOK_END,
    PC_TOK_FILE,
    PC_TOK_FOR,
    PC_TOK_FORWARD,
    PC_TOK_FUNCTION,
    PC_TOK_GOTO,
    PC_TOK_IF,
    PC_TOK_IN,
    PC_TOK_LABEL,
    PC_TOK_MOD,
    PC_TOK_NIL,
    PC_TOK_NOT,
    PC_TOK_OF,
    PC_TOK_OR,
    PC_TOK_OTHERWISE,      /* ORCA extension: default in case */
    PC_TOK_PACKED,
    PC_TOK_PROCEDURE,
    PC_TOK_PROGRAM,
    PC_TOK_RECORD,
    PC_TOK_REPEAT,
    PC_TOK_SET,
    PC_TOK_STRING,         /* ORCA extension: STRING type */
    PC_TOK_THEN,
    PC_TOK_TO,
    PC_TOK_TYPE,
    PC_TOK_UNIT,           /* ORCA extension: unit compilation */
    PC_TOK_UNTIL,
    PC_TOK_USES,           /* ORCA extension: unit import */
    PC_TOK_VAR,
    PC_TOK_WHILE,
    PC_TOK_WITH,
    PC_TOK_IMPLEMENTATION, /* ORCA extension: unit implementation */
    PC_TOK_INTERFACE,      /* ORCA extension: unit interface */
    PC_TOK_INLINE,         /* ORCA extension */
    PC_TOK_XOR,            /* XOR (bitwise exclusive or) */
    PC_TOK_SHL,            /* SHL (shift left) */
    PC_TOK_SHR,            /* SHR (shift right) */

    /* ORCA Pascal directives */
    PC_TOK_TOOL,           /* TOOL ($xx, $yy) */
    PC_TOK_PRODOS,         /* PRODOS ($xxxx) */
    PC_TOK_EXTERN,         /* EXTERN (external linkage) */

    /* ORCA Pascal extended types */
    PC_TOK_DOUBLE,         /* DOUBLE (8 bytes, SANE double) */
    PC_TOK_EXTENDED,       /* EXTENDED (10 bytes, SANE extended) */
    PC_TOK_COMP,           /* COMP (8 bytes, 64-bit integer) */

    /* Boolean constants (treated as reserved in standard Pascal) */
    PC_TOK_TRUE,
    PC_TOK_FALSE,

    /* Operators */
    PC_TOK_PLUS,            /* + */
    PC_TOK_MINUS,           /* - */
    PC_TOK_STAR,            /* * */
    PC_TOK_SLASH,           /* / (real division) */
    PC_TOK_EQ,              /* = */
    PC_TOK_NE,              /* <> */
    PC_TOK_LT,              /* < */
    PC_TOK_GT,              /* > */
    PC_TOK_LE,              /* <= */
    PC_TOK_GE,              /* >= */
    PC_TOK_ASSIGN,          /* := */
    PC_TOK_DOTDOT,          /* .. (subrange) */
    PC_TOK_CARET,           /* ^ (pointer deref) */
    PC_TOK_AT,              /* @ (address-of, ORCA extension) */

    /* Delimiters */
    PC_TOK_LPAREN,          /* ( */
    PC_TOK_RPAREN,          /* ) */
    PC_TOK_LBRACKET,        /* [ */
    PC_TOK_RBRACKET,        /* ] */
    PC_TOK_DOT,             /* . */
    PC_TOK_COMMA,           /* , */
    PC_TOK_SEMICOLON,       /* ; */
    PC_TOK_COLON,           /* : */
    PC_TOK_HASH,            /* # (char literal prefix) */

    PC_TOK_COUNT
} pc_token_type_t;

/*===========================================================================
 * Token Value
 *===========================================================================*/

typedef struct {
    pc_token_type_t type;

    /* Source location */
    const char *file;
    int line;
    int col;

    /* Token text */
    const char *start;
    int length;

    /* Literal values */
    union {
        int64_t int_val;
        double real_val;
        int char_val;
        struct {
            const char *data;
            int length;
        } str;
    } val;
} pc_token_t;

/*===========================================================================
 * Scanner State
 *===========================================================================*/

#define PC_MAX_INCLUDE_DEPTH 16

typedef struct {
    const char *source;
    size_t source_len;
    size_t pos;
    int line;
    int col;
    const char *file;
    char *owned_source;     /* non-NULL if this frame's source was allocated by scanner ($I include) */
    char *owned_file;       /* non-NULL if this frame's filename string is owned */
} pc_source_frame_t;

typedef struct {
    const char *source;
    size_t source_len;
    size_t pos;
    int line;
    int col;
    const char *file;
    char *owned_source;     /* non-NULL if current source was allocated by scanner */
    char *owned_file;       /* non-NULL if current filename is owned */

    /* Include-file frame stack ($I directive support) */
    pc_source_frame_t include_stack[PC_MAX_INCLUDE_DEPTH];
    int include_depth;

    /* Include search directories (typically reused from -I option) */
    const char *const *include_dirs;
    int include_dir_count;

    /* Pools for $I-included file content and filenames.  Each $I include
     * adds its source buffer (file_source_pool) and resolved filename
     * (file_name_pool) to these pools.  The pools persist for the
     * scanner's lifetime so tokens scanned from an included file can
     * safely keep `tok.file` and `tok.start` pointing into them even
     * after the include frame is popped (otherwise sema, which runs
     * AFTER parsing, sees dangling `tok.file`; and the parser's saved
     * tokens / AST node tok copies could see dangling `tok.start` if
     * pop happens before they're consumed).  Freed all-at-once in
     * pc_scanner_free. */
    char **file_name_pool;
    char **file_source_pool;
    int file_pool_count;
    int file_pool_cap;

    char error_msg[256];
    int error_count;

    pc_token_t peek;
    bool has_peek;

    /* Compiler directive state from {$...} comments */
    bool rtl_mode;          /* {$rtl} — use RTL instead of RTS */
    bool j_extern;          /* {$J+} — global VARs declared now are external (PC-J) */
    int optimize_level;     /* {$optimize N} */
    char keep_name[64];     /* {$keep 'name'} */
    char segment_name[64];  /* {$segment 'name'} */

    /* String accumulation buffer */
    char *str_buf;
    int str_buf_len;
    int str_buf_cap;
} pc_scanner_t;

/*===========================================================================
 * Scanner API
 *===========================================================================*/

void pc_scanner_init(pc_scanner_t *s, const char *source, size_t length,
                     const char *filename);
void pc_scanner_free(pc_scanner_t *s);

/* Configure search paths for $I include directives.  Pointer array is
 * borrowed (not copied); caller must keep it alive for the scanner's
 * lifetime.  Typically these mirror the -I command-line paths. */
void pc_scanner_set_include_dirs(pc_scanner_t *s, const char *const *dirs, int count);
pc_token_t pc_scan(pc_scanner_t *s);
pc_token_t pc_peek(pc_scanner_t *s);
const char *pc_token_name(pc_token_type_t type);
char *pc_token_text(const pc_token_t *tok);

/*===========================================================================
 * Pascal Type System
 *===========================================================================*/

#define PC_MAX_MEMBERS 128
#define PC_MAX_PARAMS  64
#define PC_SET_BYTES   32   /* 256 bits = max ordinal range for SET */

typedef enum {
    PC_TYPE_VOID,           /* (no type, used for procedures) */
    PC_TYPE_BOOLEAN,
    PC_TYPE_CHAR,
    PC_TYPE_INTEGER,
    PC_TYPE_LONGINT,
    PC_TYPE_REAL,
    PC_TYPE_STRING,         /* STRING[n] */
    PC_TYPE_POINTER,
    PC_TYPE_ARRAY,
    PC_TYPE_RECORD,
    PC_TYPE_SET,            /* SET OF ordinal */
    PC_TYPE_ENUM,
    PC_TYPE_SUBRANGE,
    PC_TYPE_FILE,
    PC_TYPE_PROCEDURE,      /* Procedure/function type */
    PC_TYPE_TEXT,           /* TEXT file type */
    PC_TYPE_DOUBLE,         /* SANE double (8 bytes) */
    PC_TYPE_EXTENDED,       /* SANE extended (10 bytes) */
    PC_TYPE_COMP            /* SANE comp (8-byte integer in FP) */
} pc_type_kind_t;

typedef struct pc_type pc_type_t;
typedef struct pc_field pc_field_t;

struct pc_field {
    const char *name;
    pc_type_t *type;
    int offset;
};

struct pc_type {
    pc_type_kind_t kind;
    int size;               /* Size in bytes */
    bool is_packed;
    /* PC-uses-order: a .sym type reference by NAME that had nothing to bind to when it was
     * read (TextEdit's TEStyle.styleFontID, imported before Fonts): the structural stand-in
     * keeps the name until pc_sym_rebind binds it at the end of the uses clause. */
    const char *pending_name;

    /* Derived types */
    pc_type_t *base;        /* Pointer→pointee, Array→element, Set→base */
    pc_type_t *index_type;  /* Array index type (subrange) */
    int string_max;         /* STRING[max] max length */

    /* Array bounds */
    int32_t low_bound;
    int32_t high_bound;

    /* Record fields */
    pc_field_t fields[PC_MAX_MEMBERS];
    int field_count;
    const char *tag;        /* Type name / record tag */

    /* Enum constants */
    const char **enum_names;
    int enum_count;

    /* Procedure/function type */
    pc_type_t *return_type; /* NULL for procedures */
    struct pc_param_info {
        const char *name;
        pc_type_t *type;
        bool is_var;        /* VAR parameter (pass by reference) */
        struct pc_symbol *sym; /* Symbol table entry (for offset assignment) */
    } params[PC_MAX_PARAMS];
    int param_count;
};

/* Type system lifecycle */
void pc_types_init(void);
pc_type_t *pc_type_alloc(void);

/* Base type singletons */
pc_type_t *pc_type_boolean(void);
pc_type_t *pc_type_char(void);
pc_type_t *pc_type_integer(void);
pc_type_t *pc_type_longint(void);
pc_type_t *pc_type_real(void);
pc_type_t *pc_type_void(void);
pc_type_t *pc_type_text(void);
pc_type_t *pc_type_double(void);
pc_type_t *pc_type_extended(void);
pc_type_t *pc_type_comp(void);

/* Derived type constructors */
pc_type_t *pc_type_string(int max_length);
pc_type_t *pc_type_pointer(pc_type_t *base);
pc_type_t *pc_type_array(pc_type_t *index, pc_type_t *element);
pc_type_t *pc_type_record(const char *tag);
pc_type_t *pc_type_set(pc_type_t *base_ordinal);
pc_type_t *pc_type_enum(const char *tag);
pc_type_t *pc_type_subrange(pc_type_t *host, int32_t lo, int32_t hi);
pc_type_t *pc_type_packed(pc_type_t *t);   /* PC-packed: a byte-range subrange in one byte */
pc_type_t *pc_type_file(pc_type_t *component);
pc_type_t *pc_type_proc(pc_type_t *return_type);

/* Record field management */
void pc_type_add_field(pc_type_t *rec, const char *name, pc_type_t *ftype);
pc_field_t *pc_type_find_field(pc_type_t *rec, const char *name);

/* Type queries */
bool pc_type_is_ordinal(const pc_type_t *t);
bool pc_type_is_numeric(const pc_type_t *t);
bool pc_type_is_string_like(const pc_type_t *t);
bool pc_type_compatible(const pc_type_t *a, const pc_type_t *b);
bool pc_type_assignable(const pc_type_t *target, const pc_type_t *source);

const char *pc_type_to_str(const pc_type_t *t);

/*===========================================================================
 * Symbol Table
 *===========================================================================*/

/* PC_MAX_SYMBOLS was 1024; Iteration 1's silent-failure audit
   discovered 11 corpus files blow through 1024 (GSCalcNDA, SetStart,
   FindFileDA, teach + 7 Teach/u*.p include-fragment parents), mostly
   from cascaded .sym imports.  8192 ≈ 8× the worst observed case with
   headroom; adds ~0.7 MB of static table. */
#define PC_MAX_SYMBOLS 8192
#define PC_MAX_SCOPES  64

typedef enum {
    PC_SYM_VARIABLE,
    PC_SYM_CONSTANT,
    PC_SYM_TYPE,
    PC_SYM_PROCEDURE,
    PC_SYM_FUNCTION,
    PC_SYM_PARAM,           /* Value parameter */
    PC_SYM_VAR_PARAM,       /* VAR parameter */
    PC_SYM_ENUM_CONST,
    PC_SYM_FIELD,           /* Record field (in WITH scope) */
    PC_SYM_LABEL,           /* Goto label */
    PC_SYM_UNIT
} pc_sym_kind_t;

typedef struct pc_symbol pc_symbol_t;

struct pc_symbol {
    const char *name;
    const char *asm_name;   /* PC-nested-names: a routine's emitted name when it differs */
    bool in_interface;      /* PC-private: declared in a unit's INTERFACE (exported) */
    pc_sym_kind_t kind;
    pc_type_t *type;
    int scope_level;
    int offset;             /* Stack offset for locals/params */
    int64_t const_value;    /* For SYM_CONSTANT */
    double const_real;      /* For real constants */
    const char *const_str;  /* For string constants */
    bool is_forward;        /* FORWARD declaration */
    bool is_defined;        /* Has body */
    bool is_tool;           /* TOOL directive (IIgs toolbox call) */
    bool is_prodos;         /* PRODOS directive (GS/OS call) */
    bool is_extern;         /* EXTERN directive (external linkage) */
    int tool_num;           /* Tool call number (TOOL) */
    const char *inline_asm; /* PC-inline: INLINE operand bytes as asm text, or NULL */
    int prodos_num;         /* ProDOS call number (PRODOS) */
    int nesting_level;      /* Lexical nesting for nested procs */
    int sl_param_offset;    /* DP offset of static link param (-1 if none) */
    int label_id;           /* For labels: code gen label */
    int field_offset;       /* For PC_SYM_FIELD: offset in record */
    bool is_source_decl;    /* declared by the source (PC-22) */
};

typedef struct pc_symtab pc_symtab_t;

pc_symtab_t *pc_symtab_create(void);
void pc_symtab_free(pc_symtab_t *tab);
void pc_symtab_push_scope(pc_symtab_t *tab);
void pc_symtab_pop_scope(pc_symtab_t *tab);
int pc_symtab_scope_depth(pc_symtab_t *tab);
pc_symbol_t *pc_symtab_add(pc_symtab_t *tab, const char *name,
                            pc_sym_kind_t kind, pc_type_t *type);
pc_symbol_t *pc_symtab_lookup(pc_symtab_t *tab, const char *name);
/* Ledger PC-17: re-point symbols from one type object to another,
 * after parse_type_decl's placeholder copy. */
void pc_symtab_retype(pc_symtab_t *tab, const pc_type_t *from,
                      pc_type_t *to);
/* PC-uses-order: bind every pending_name reference the imported units left. */
void pc_sym_rebind(pc_symtab_t *tab);
pc_symbol_t *pc_symtab_lookup_local(pc_symtab_t *tab, const char *name);

/*===========================================================================
 * AST Node Types
 *===========================================================================*/

typedef enum {
    /* Expressions */
    PC_AST_INT_LIT,
    PC_AST_REAL_LIT,
    PC_AST_STRING_LIT,
    PC_AST_CHAR_LIT,
    PC_AST_BOOL_LIT,
    PC_AST_NIL_LIT,
    PC_AST_IDENT,
    PC_AST_UNARY,           /* unary_op, operand */
    PC_AST_BINARY,          /* binary_op, left, right */
    PC_AST_CALL,            /* func/proc, args */
    PC_AST_INDEX,           /* array[index] */
    PC_AST_FIELD,           /* record.field */
    PC_AST_DEREF,           /* ptr^ */
    PC_AST_ADDR_OF,         /* @var */
    PC_AST_SET_CTOR,        /* [elem1, lo..hi, ...] */
    PC_AST_TYPE_CAST,       /* type_name(expr) - ORCA extension */
    PC_AST_IN_EXPR,         /* expr IN set */

    /* Statements */
    PC_AST_ASSIGN,          /* target := value */
    PC_AST_COMPOUND,        /* BEGIN ... END */
    PC_AST_IF,              /* IF cond THEN stmt [ELSE stmt] */
    PC_AST_WHILE,           /* WHILE cond DO stmt */
    PC_AST_REPEAT,          /* REPEAT stmts UNTIL cond */
    PC_AST_FOR,             /* FOR v := lo TO/DOWNTO hi DO stmt */
    PC_AST_CASE,            /* CASE expr OF ... END */
    PC_AST_WITH,            /* WITH rec DO stmt */
    PC_AST_GOTO,            /* GOTO label */
    PC_AST_PROC_CALL,       /* procedure_call (no return value) */
    PC_AST_EMPTY,           /* empty statement */

    /* Declarations */
    PC_AST_PROGRAM,         /* PROGRAM name(files); block . */
    PC_AST_BLOCK,           /* labels, consts, types, vars, procs, body */
    PC_AST_CONST_DECL,
    PC_AST_TYPE_DECL,
    PC_AST_VAR_DECL,
    PC_AST_PROC_DECL,       /* PROCEDURE */
    PC_AST_FUNC_DECL,       /* FUNCTION */
    PC_AST_PARAM_DECL,
    PC_AST_LABEL_DECL,
    PC_AST_USES_DECL,       /* USES unit1, unit2 */
    PC_AST_UNIT,            /* UNIT name; interface ... implementation ... end. */

    /* Case arm */
    PC_AST_CASE_ARM,        /* case_values : statement */

    /* For direction */
    PC_AST_FOR_TO,
    PC_AST_FOR_DOWNTO
} pc_ast_kind_t;

typedef struct pc_ast pc_ast_t;

struct pc_ast {
    pc_ast_kind_t kind;
    pc_type_t *type;        /* Expression result type */
    pc_token_t tok;         /* Source location */

    /* Value (for literals) */
    union {
        int64_t int_val;
        double real_val;
        const char *str_val;
        int char_val;
        bool bool_val;
    } val;

    /* Operator (for unary/binary) */
    pc_token_type_t op;

    /* Symbol reference */
    pc_symbol_t *sym;
    const char *name;

    /* Children */
    pc_ast_t *left;         /* First operand / target */
    pc_ast_t *right;        /* Second operand / value */
    pc_ast_t *cond;         /* Condition */
    pc_ast_t *body;         /* Body statement */
    pc_ast_t *else_part;    /* ELSE branch */
    pc_ast_t *fmt_width;    /* write/writeln field width: value:width */
    pc_ast_t *fmt_prec;     /* write/writeln precision: value:width:prec */
    pc_ast_t *init;         /* FOR: initial value */
    pc_ast_t *limit;        /* FOR: limit value */
    pc_ast_t *impl_block;   /* IMPLEMENTATION block (units only) */

    /* List of children (args, stmts, decls, case arms) */
    pc_ast_t **children;
    int child_count;

    /* Linked list for statement/declaration lists */
    pc_ast_t *next;

    /* FOR direction */
    bool for_downto;        /* true = DOWNTO, false = TO */
};

pc_ast_t *pc_ast_alloc(pc_ast_kind_t kind);
void pc_ast_free(pc_ast_t *node);

/*===========================================================================
 * Parser API
 *===========================================================================*/

typedef struct pc_parser pc_parser_t;

pc_parser_t *pc_parser_create(pc_scanner_t *scanner);
void pc_parser_set_sym_search_path(pc_parser_t *p, const char *path);
/* Accumulate multiple -I paths.  Each is searched in order. */
void pc_parser_add_sym_search_path(pc_parser_t *p, const char *path);
/* PC-unit-source: a used unit with no .sym is compiled from <unit>.p beside the source, by
 * running SELF_EXE, into UNIT_DIR (which the caller has also put on the search path). */
void pc_parser_set_unit_builder(const char *self_exe, const char *unit_dir);

/* Resolve APW / legacy-Apple unit-name aliases (qdintf→QuickDraw, etc.).
   Returns the canonical name or NULL if no alias exists. */
const char *pc_resolve_unit_alias(const char *name);

/* .sym vocabulary shared by the writer and both readers (symbols.c). */
#define PC_SYM_FORMAT 5   /* 4: REC fields carry @offset; a 1-byte subrange its bounds (PC-packed).
                             5: TOOL;name;$tsfn and PRODOS;name;$20NN after a routine (PC-sym-tool) */
const char *pc_kind_tag(const pc_type_t *t);
pc_type_t *pc_type_from_tag(const char *tag, int size);
bool pc_sym_check_header(FILE *f, const char *unit, const char *path,
                         char *err, size_t errsz);
bool pc_sym_read_line(FILE *f, char **buf, size_t *cap);
bool pc_kind_from_tag(const char *tag, pc_type_kind_t *kind);
void pc_sym_write_typeref(FILE *f, const pc_type_t *t);
bool pc_sym_parse_typeref(pc_symtab_t *st, const char *s, size_t len, pc_type_t **out);
void pc_parser_set_source_filename(pc_parser_t *p, const char *path);
void pc_type_pool_free(void);
void pc_parser_free(pc_parser_t *p);
pc_ast_t *pc_parse(pc_parser_t *p);
int pc_parser_errors(const pc_parser_t *p);

/*===========================================================================
 * Semantic Analysis / Code Generation
 *===========================================================================*/

struct cg_builder;

/** Walk the Pascal AST and emit p-code IR via the libcg builder.
 *  output_path: path to .s file (used to derive .sym path for units).
 *  sym_search_paths / count: directories to search for .sym files
 *  (multiple -I accumulate; each searched in order).
 *  Returns the number of semantic errors encountered. */
/* --interface-unit (APW interface-only units): skip the "interface routine has no
 * implementation" check.  Process-wide, set once before pc_sema_emit. */
void pc_sema_set_interface_unit(bool on);

int pc_sema_emit(pc_ast_t *ast, struct cg_builder *builder,
                 const char *filename, const char *output_path,
                 const char *const *sym_search_paths,
                 int sym_search_count);

/*===========================================================================
 * Compiler Driver
 *===========================================================================*/

/* Previously a single sym_search_path — multiple -I flags overwrote
   each other silently (caught in Iteration 2 of the debug roadmap).
   Now an array so every -I accumulates.  Fixed size 32 is comfortable
   headroom; real invocations use 2-3 paths. */
#define PC_MAX_SYM_SEARCH 32

typedef struct {
    const char *input_file;
    const char *output_file;
    bool dump_tokens;
    bool dump_ast;
    bool dump_ir;
    /* Ledger INT-06: a machine-readable IR destination.  A golden IR for a
     * fixture is far cheaper to diff than emitted bytes and localises a
     * lowering defect to a pass -- which is what CG-01 and CG-02 lacked. */
    const char *dump_ir_json;   /* --dump-ir-json FILE ('-' = stdout) */
    int opt_level;
    bool debug_info;
    bool fixed_point;           /* -ffixed: use 16.16 fixed-point instead of SANE */
    bool interface_unit;        /* --interface-unit: bodiless interface routines are external */
    const char *sym_search_paths[PC_MAX_SYM_SEARCH];
    int sym_search_count;
} pc_options_t;

int pc_parse_args(int argc, char **argv, pc_options_t *opts);
int pc_compile(const pc_options_t *opts);

#ifdef __cplusplus
}
#endif

#endif /* PC_INTERNAL_H */
