/**
 * @file cc_internal.h
 * @brief cciigs C Compiler Internal Types
 *
 * Token types, AST node types, and compiler state for the C front-end.
 * Supports C89/C99/C11/C23 via --std flag.
 */

#ifndef CC_INTERNAL_H
#define CC_INTERNAL_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

/*===========================================================================
 * C Standard Level
 *===========================================================================*/

typedef enum {
    CC_STD_C89,     /* ANSI C89 / ISO C90 */
    CC_STD_C99,     /* ISO C99 (default) */
    CC_STD_C11,     /* ISO C11 */
    CC_STD_C17,     /* ISO C17 (C18): C11 with its corrections, 201710L */
    CC_STD_C23      /* ISO C23 */
} cc_std_t;

/* GNU mode: --std=gnu89|gnu99|gnu11|gnu17|gnu23, or -fgnu-extensions on any
 * --std.  It turns on the GNU C that GSnux's Linux sources need: the GNU
 * keyword spellings, the GNU preprocessor forms, '\e', sizeof(void) == 1,
 * wide enumerators, natural alignment of objects.  It is OFF by default: the
 * ISO/ORCA modes behave as they did before the GNU work (owner: "we're adding
 * compatibility for Linux without breaking compatibility for MPW-IIGS and ORCA
 * syntaxes").  One process compiles one unit, so the switch is process-wide. */
void cc_set_gnu_extensions(bool on);
/* Trigraphs (C 5.2.1.1), translation phase 1: replaced, or left alone with
 * GCC's warning, or left alone in silence (input an external cpp wrote). */
typedef enum { CC_TRIGRAPHS_OFF, CC_TRIGRAPHS_REPLACE, CC_TRIGRAPHS_WARN } cc_trigraphs_t;
void cc_set_trigraphs(cc_trigraphs_t mode);
bool cc_gnu_extensions(void);

/* While set, the scanner diagnoses nothing (an inactive #if group). */
void cc_scanner_set_quiet(bool quiet);
int cc_scanner_diag_errors(void);

/*===========================================================================
 * Token Types
 *===========================================================================*/

typedef enum {
    /* Special */
    TOK_EOF = 0,
    TOK_ERROR,

    /* Literals */
    TOK_INT_LIT,        /* 42, 0x2A, 052 */
    TOK_LONG_LIT,       /* 42L */
    TOK_UINT_LIT,       /* 42U */
    TOK_ULONG_LIT,      /* 42UL */
    TOK_LLONG_LIT,      /* 42LL */
    TOK_ULLONG_LIT,     /* 42ULL */
    TOK_FLOAT_LIT,      /* 3.14f */
    TOK_DOUBLE_LIT,     /* 3.14 */
    TOK_CHAR_LIT,       /* 'a' */
    TOK_STRING_LIT,     /* "hello" */

    /* Identifier */
    TOK_IDENT,

    /* C89 Keywords (32) */
    TOK_AUTO,
    TOK_BREAK,
    TOK_CASE,
    TOK_CHAR,
    TOK_CONST,
    TOK_CONTINUE,
    TOK_DEFAULT,
    TOK_DO,
    TOK_DOUBLE,
    TOK_ELSE,
    TOK_ENUM,
    TOK_EXTERN,
    TOK_FLOAT,
    TOK_FOR,
    TOK_GOTO,
    TOK_IF,
    TOK_INT,
    TOK_LONG,
    TOK_REGISTER,
    TOK_RETURN,
    TOK_SHORT,
    TOK_SIGNED,
    TOK_SIZEOF,
    TOK_STATIC,
    TOK_STRUCT,
    TOK_SWITCH,
    TOK_TYPEDEF,
    TOK_UNION,
    TOK_UNSIGNED,
    TOK_VOID,
    TOK_VOLATILE,
    TOK_WHILE,

    /* C99 Keywords */
    TOK_BOOL,           /* _Bool */
    TOK_INLINE,         /* inline */
    TOK_RESTRICT,       /* restrict */

    /* C11 Keywords */
    TOK_STATIC_ASSERT,  /* _Static_assert */
    TOK_GENERIC,        /* _Generic */
    TOK_NORETURN,       /* _Noreturn */
    TOK_ALIGNOF,        /* _Alignof */
    TOK_ALIGNAS,        /* _Alignas */

    /* C23 Keywords */
    TOK_TYPEOF,         /* typeof */
    TOK_TYPEOF_UNQUAL,  /* typeof_unqual */
    TOK_NULLPTR,        /* nullptr */

    /* ORCA/C compatibility keywords */
    TOK_PASCAL,         /* pascal (calling convention, accepted/ignored) */
    TOK_COMP,           /* comp (64-bit SANE integer = long long) */
    TOK_EXTENDED,       /* extended (80-bit SANE float = double) */
    TOK_FAR,            /* __far / __pv_far (forced-LONG global addressing) */
    TOK_SAVEDS,         /* __saveds (callback prologue: save/establish DP+DBR=$00) */
    TOK_ATTRIBUTE,      /* __attribute__ / __attribute (GNU attribute specifier) */

    /* Operators */
    TOK_PLUS,           /* + */
    TOK_MINUS,          /* - */
    TOK_STAR,           /* * */
    TOK_SLASH,          /* / */
    TOK_PERCENT,        /* % */

    TOK_AMP,            /* & */
    TOK_PIPE,           /* | */
    TOK_CARET,          /* ^ */
    TOK_TILDE,          /* ~ */
    TOK_BANG,           /* ! */

    TOK_LSHIFT,         /* << */
    TOK_RSHIFT,         /* >> */

    TOK_AND_AND,        /* && */
    TOK_OR_OR,          /* || */

    TOK_EQ_EQ,          /* == */
    TOK_BANG_EQ,        /* != */
    TOK_LT,             /* < */
    TOK_GT,             /* > */
    TOK_LT_EQ,          /* <= */
    TOK_GT_EQ,          /* >= */

    TOK_ASSIGN,         /* = */
    TOK_PLUS_EQ,        /* += */
    TOK_MINUS_EQ,       /* -= */
    TOK_STAR_EQ,        /* *= */
    TOK_SLASH_EQ,       /* /= */
    TOK_PERCENT_EQ,     /* %= */
    TOK_AMP_EQ,         /* &= */
    TOK_PIPE_EQ,        /* |= */
    TOK_CARET_EQ,       /* ^= */
    TOK_LSHIFT_EQ,      /* <<= */
    TOK_RSHIFT_EQ,      /* >>= */

    TOK_PLUS_PLUS,      /* ++ */
    TOK_MINUS_MINUS,    /* -- */

    TOK_ARROW,          /* -> */
    TOK_DOT,            /* . */
    TOK_QUESTION,       /* ? */
    TOK_COLON,          /* : */
    TOK_SEMICOLON,      /* ; */
    TOK_COMMA,          /* , */
    TOK_ELLIPSIS,       /* ... */

    /* Delimiters */
    TOK_LPAREN,         /* ( */
    TOK_RPAREN,         /* ) */
    TOK_LBRACKET,       /* [ */
    TOK_RBRACKET,       /* ] */
    TOK_LBRACE,         /* { */
    TOK_RBRACE,         /* } */

    /* Preprocessor (returned by scanner in raw mode) */
    TOK_HASH,           /* # */
    TOK_HASH_HASH,      /* ## */

    TOK_COUNT
} cc_token_type_t;

/*===========================================================================
 * Token Value
 *===========================================================================*/

typedef struct {
    cc_token_type_t type;

    /* Source location */
    const char *file;
    int line;
    int col;

    /* Token text (pointer into source buffer, NOT null-terminated) */
    const char *start;
    int length;

    /* Literal values (valid when type is a literal token) */
    union {
        int64_t int_val;        /* TOK_INT_LIT, TOK_LONG_LIT, etc. */
        uint64_t uint_val;      /* TOK_UINT_LIT, TOK_ULONG_LIT */
        double float_val;       /* TOK_FLOAT_LIT, TOK_DOUBLE_LIT */
        int char_val;           /* TOK_CHAR_LIT */
        struct {
            const char *data;   /* TOK_STRING_LIT (allocated) */
            int length;
            bool pascal;        /* "\p...": data[0] is the length byte */
        } str;
    } val;
} cc_token_t;

/*===========================================================================
 * Scanner State
 *===========================================================================*/

typedef struct {
    const char *source;         /* Source text */
    size_t source_len;          /* Source text length */
    size_t pos;                 /* Current position */
    int line;                   /* Current line (1-based) */
    int col;                    /* Current column (1-based) */
    const char *file;           /* Current filename */

    /* Line splices (C 5.1.1.2 phase 2) removed from the source: splices[i] is
     * the offset of the first character of a physical line whose preceding
     * backslash-newline is gone.  Passing it counts a line, as a newline does,
     * so a token after a splice keeps its physical line (6.10.4p2).
     * splice_next is the first one not yet passed; NULL when there are none. */
    const size_t *splices;
    size_t splice_count;
    size_t splice_next;

    /* Error reporting */
    char error_msg[256];
    int error_count;
    size_t tok_start;           /* offset where the token being scanned began */

    /* Peek buffer for one-token lookahead */
    cc_token_t peek;
    bool has_peek;

    /* String literal accumulation buffer */
    char *str_buf;
    int str_buf_len;
    int str_buf_cap;
} cc_scanner_t;

/*===========================================================================
 * Scanner API
 *===========================================================================*/

/** Translation phases 1 and 2 for a source file read from disk: CRLF and a lone CR both
 *  become LF, in place.  Returns the new length.  ORCA/C's text files end their
 *  lines in CR (the GSOS tree has no LF in any C file), so the scanner's single
 *  line terminator is LF and this is the only place that knows the others.  A
 *  backslash-newline is removed; when SPLICES is not NULL, *SPLICES receives a
 *  malloc'd array of where each removed newline was (see cc_scanner_t.splices;
 *  the caller frees it) and *SPLICE_COUNT its length. */
size_t cc_normalize_line_terminators(char *buf, size_t length,
                                     size_t **splices, size_t *splice_count,
                                     const char *file);

/** Initialize scanner with source text */
void cc_scanner_init(cc_scanner_t *s, const char *source, size_t length,
                     const char *filename);

/** Give the scanner the splice map of its source (borrowed, not freed). */
void cc_scanner_set_splices(cc_scanner_t *s, const size_t *splices, size_t count);

/** Count the lines of the splices at or before the current position.  The
 *  preprocessor moves `pos` directly; call this before reading or setting
 *  `line` after doing so.  cc_scan does it itself. */
void cc_scanner_sync_line(cc_scanner_t *s);

/** Free scanner resources */
void cc_scanner_free(cc_scanner_t *s);

/** Get the next token */
cc_token_t cc_scan(cc_scanner_t *s);

/** Peek at the next token without consuming it */
cc_token_t cc_peek(cc_scanner_t *s);

/** ORCA/C `asm { ... }`: the scanner sits just after the `{`.  Returns the raw text up to the
 *  first `}` (malloc'd; `;` and C comments dropped, newlines kept) and consumes the `}`;
 *  NULL if there is none. */
char *cc_scanner_capture_asm_block(cc_scanner_t *s);

/** Get token type name (for debugging) */
const char *cc_token_name(cc_token_type_t type);

/* ORCA/C's Mac Roman operator bytes: the token, or TOK_EOF when the byte is
 * not one or GNU mode is on.  cc_orca_hspace: BS and $CA, white space in
 * the IIgs modes. */
cc_token_type_t cc_orca_glyph_token(unsigned char c);
bool cc_orca_hspace(unsigned char c);

/** Copy token text to a null-terminated buffer (caller must free) */
char *cc_token_text(const cc_token_t *tok);

/*===========================================================================
 * Preprocessor API (Phase 2)
 *===========================================================================*/

typedef struct cc_preproc cc_preproc_t;

/** Create preprocessor wrapping a scanner */
cc_preproc_t *cc_preproc_create(cc_scanner_t *scanner);

/** Free preprocessor */
void cc_preproc_free(cc_preproc_t *pp);

/** Get next preprocessed token */
cc_token_t cc_preproc_next(cc_preproc_t *pp);

/** As cc_scanner_capture_asm_block, through the preprocessor's scanner.  Valid only right after
 *  the `{` was the last token produced (no macro expansion pending).  NULL on failure. */
char *cc_preproc_capture_asm_block(cc_preproc_t *pp);

/** Define a macro: #define name value */
void cc_preproc_define(cc_preproc_t *pp, const char *name, const char *value);

/** Undefine a macro */
void cc_preproc_undef(cc_preproc_t *pp, const char *name);

/** Check if a macro is defined */
bool cc_preproc_defined(cc_preproc_t *pp, const char *name);

/** Input already preprocessed by an external cpp (--cpp): honour line
 *  markers and directives, expand no macro. */
void cc_preproc_set_no_expand(cc_preproc_t *pp, bool on);

/** Call fn for each defined object-like macro (the predefines handed to an
 *  external cpp). */
void cc_preproc_each_object_macro(cc_preproc_t *pp,
                                  void (*fn)(void *ctx, const char *name, const char *body),
                                  void *ctx);

/** Add an include search path */
void cc_preproc_add_include(cc_preproc_t *pp, const char *path);

/** Set C standard level (updates __STDC_VERSION__) */
void cc_preproc_set_std(cc_preproc_t *pp, cc_std_t std);

/** Get number of #error directives encountered */
int cc_preproc_error_count(const cc_preproc_t *pp);

/*===========================================================================
 * Type System
 *===========================================================================*/

#define CC_MAX_MEMBERS 128
#define CC_MAX_PARAMS  64

typedef enum {
    TYPE_VOID,
    TYPE_CHAR,
    TYPE_SHORT,
    TYPE_INT,
    TYPE_LONG,
    TYPE_LLONG,
    TYPE_FLOAT,
    TYPE_DOUBLE,
    TYPE_POINTER,
    TYPE_ARRAY,
    TYPE_STRUCT,
    TYPE_UNION,
    TYPE_ENUM,
    TYPE_BOOL,
    TYPE_FUNCTION
} cc_type_kind_t;

typedef struct cc_type cc_type_t;
typedef struct cc_member cc_member_t;

struct cc_member {
    const char *name;
    cc_type_t *type;
    int offset;                 /* Byte offset in struct */
    int bit_offset;             /* Bit field offset (-1 if not bitfield) */
    int bit_width;              /* Bit field width (0 if not bitfield) */
};

struct cc_type {
    cc_type_kind_t kind;
    int size;                   /* Size in bytes */
    bool is_signed;
    bool is_const;
    bool is_volatile;
    bool is_variadic;           /* Function: has ... */
    bool is_pascal;             /* Function: Pascal/toolbox calling convention
                                 * (args pushed L-to-R, CALLEE pops them).  Set
                                 * from the `pascal` keyword; rides on the
                                 * TYPE_FUNCTION node (and via the pointee of a
                                 * function-pointer type). */
    bool is_saveds;             /* Function: __saveds callback prologue/epilogue
                                 * — on entry save caller DP+DBR and establish
                                 * DBR=$00 + own DP; on exit restore both.  Lets
                                 * a toolbox/GS-OS defproc (WDEF/CDEF/MDEF) be a
                                 * C function whose bank-0 globals stay reachable
                                 * even though the toolbox JSL'd it with its own
                                 * DP/DBR.  Rides on the TYPE_FUNCTION node. */
    bool has_inline;            /* Function: ORCA/C `inline(code, addr)` declarator
                                 * suffix.  A call loads X with inline_code and
                                 * JSLs inline_addr (the tool dispatcher
                                 * $E10000 for every ORCACDefs tool), with the
                                 * Pascal/toolbox frame: result space first, the
                                 * arguments left to right, callee pops. */
    int inline_code;
    long inline_addr;
    bool is_packed;             /* __attribute__((packed)): alignment 1 unless
                                 * explicitly aligned (GSnux census 8) */
    int align;                  /* Explicit alignment (0 = none): a struct/union
                                 * from __attribute__((aligned)) or an aligned
                                 * member.  Members stay packed otherwise
                                 * (GSnux R0 (5)). */
    int bf_disp;                /* Struct being laid out: the byte where the open
                                 * run of bit-fields starts ... */
    int bf_bits;                /* ... and the bits it has used (0 = no open
                                 * run).  CC-16. */
    bool bf_break;              /* GNU layout: a zero-width field closed the
                                 * unit, so the next bit-field opens one */

    /* Derived types */
    cc_type_t *base;            /* Pointer→pointee, Array→element, Func→return */
    int array_size;             /* Array: element count (-1 = unsized) */

    /* Struct/union members */
    cc_member_t members[CC_MAX_MEMBERS];
    int member_count;
    const char *tag;            /* struct/union/enum tag name */

    /* Function parameters */
    cc_type_t **params;
    const char **param_names;   /* Parameter names (parallel to params[]) */
    /* Ledger CC-kr-typedef: a parameter written as one bare typedef name,
     * `f(handle)`, has no name but keeps that word here (parallel to params[],
     * NULL otherwise), so a K&R declaration list `CtlRecHndl handle;` can name it. */
    const char **param_words;
    int param_count;
};

/** Initialize the type system */
void cc_types_init(void);

/** Allocate a type node from pool */
cc_type_t *cc_type_alloc(void);

/** Get base type singletons */
cc_type_t *cc_type_void(void);
cc_type_t *cc_type_char(void);
cc_type_t *cc_type_uchar(void);
cc_type_t *cc_type_short(void);
cc_type_t *cc_type_ushort(void);
cc_type_t *cc_type_int(void);
cc_type_t *cc_type_uint(void);
cc_type_t *cc_type_long(void);
cc_type_t *cc_type_ulong(void);
cc_type_t *cc_type_llong(void);
cc_type_t *cc_type_ullong(void);
cc_type_t *cc_type_float(void);
cc_type_t *cc_type_double(void);
cc_type_t *cc_type_bool(void);

/** Derived type constructors */
cc_type_t *cc_type_pointer(cc_type_t *base);
cc_type_t *cc_type_array(cc_type_t *elem, int count);
void cc_type_note_heap_params(const void *params);
cc_type_t *cc_type_function(cc_type_t *ret, cc_type_t **params,
                            int param_count, bool is_variadic);
cc_type_t *cc_type_struct(const char *tag);
cc_type_t *cc_type_union(const char *tag);
cc_type_t *cc_type_enum(const char *tag);

/** Struct/union member management */
cc_member_t *cc_type_add_member(cc_type_t *stype, const char *name, cc_type_t *mtype);

/** Add a member at an explicit alignment (1 = packed, the default layout). */
cc_member_t *cc_type_add_member_aligned(cc_type_t *stype, const char *name,
                                        cc_type_t *mtype, int align);

/** Round a struct/union's size up to its explicit alignment, once its body is complete. */
void cc_type_finish_record(cc_type_t *stype);

/** A type's explicit alignment (_Alignas / aligned, through arrays); 0 = none. */
int cc_type_explicit_align(const cc_type_t *t);

/** The alignment GSnux gives an object of this type with static storage:
 *  its explicit alignment, or its natural alignment capped at 4. */
int cc_type_alignof(const cc_type_t *t);

/** sizeof: the type's size, with GNU's 1 for void and for function types. */
int cc_type_sizeof(const cc_type_t *t);
/* Phase 11a: add a bit-field member.  Computes bit_offset by packing
 * into the current storage unit (when the immediately-previous member
 * is also a bit-field of the same base type with room remaining);
 * otherwise starts a new unit at `stype->size`.  Width-0 declarations
 * force the next bit-field to start a new unit (per ISO C 6.7.2.1). */
cc_member_t *cc_type_add_bit_member(cc_type_t *stype, const char *name,
                                     cc_type_t *mtype, int bit_width);
cc_member_t *cc_type_find_member(cc_type_t *stype, const char *name);
cc_type_t *cc_member_value_type(const cc_member_t *m);

/** Type queries */
bool cc_type_is_integer(const cc_type_t *t);
bool cc_type_is_floating(const cc_type_t *t);
bool cc_type_is_arithmetic(const cc_type_t *t);
bool cc_type_is_scalar(const cc_type_t *t);
bool cc_type_is_void(const cc_type_t *t);
bool cc_type_is_pointer(const cc_type_t *t);
bool cc_type_is_array(const cc_type_t *t);
bool cc_type_is_function(const cc_type_t *t);
bool cc_type_is_struct_or_union(const cc_type_t *t);

/** Type conversion */
cc_type_t *cc_type_promote(cc_type_t *t);
/** The bytes an argument of type T occupies on the stack (CC-70). */
int cc_va_slot_size(const cc_type_t *t);
cc_type_t *cc_type_common(cc_type_t *a, cc_type_t *b);
bool cc_type_equal(const cc_type_t *a, const cc_type_t *b);

/** Type to string (for diagnostics; returns static buffer) */
const char *cc_type_to_str(const cc_type_t *t);

/* cc_typeof_expr declared after cc_ast_t definition below */

/*===========================================================================
 * Symbol Table
 *===========================================================================*/

/* Ledger CC-01.  1024 entries was not enough to include the two shipped IIgs
 * headers together: `#include <iigs/tbox.h>` plus `#include <iigs/records.h>`
 * exited 2 with `symbol table full`, so the C-to-toolbox path the release notes
 * call the KEYSTONE could not be used at all.
 *
 * Raised rather than made dynamic ON PURPOSE: `cc_symtab_add()` returns a
 * `cc_symbol_t *` that callers hold across later additions, so a realloc would
 * silently invalidate live pointers -- a worse defect than the ceiling. The
 * table is one heap allocation made once per compile.
 *
 * The overflow is still a loud fatal exit, not a silent drop. */
#define CC_MAX_SYMBOLS 16384
#define CC_MAX_SCOPES  64

typedef enum {
    SYM_VARIABLE,
    SYM_FUNCTION,
    SYM_TYPEDEF,
    SYM_ENUM_CONST,
    SYM_STRUCT_TAG,
    SYM_UNION_TAG,
    SYM_ENUM_TAG,
    SYM_LABEL
} cc_sym_kind_t;

typedef enum {
    STORAGE_NONE,
    STORAGE_AUTO,
    STORAGE_STATIC,
    STORAGE_EXTERN,
    STORAGE_REGISTER,
    STORAGE_TYPEDEF
} cc_storage_t;

typedef struct cc_symbol cc_symbol_t;

struct cc_symbol {
    const char *name;
    cc_sym_kind_t kind;
    cc_type_t *type;
    cc_storage_t storage;
    int scope_level;
    int offset;                 /* Local variable: stack offset */
    int enum_value;             /* Enum constant value */
    bool is_defined;            /* Function: has body */
    bool is_param;              /* True if function parameter */
    int align;                  /* Explicit object alignment from _Alignas or
                                 * __attribute__((aligned)) (0 = none; GSnux R0 (5)) */
    bool is_far;                /* __far/__pv_far global: forced-LONG (24-bit)
                                 * bank-independent addressing (LDAL/STAL). */
    const char *static_name;    /* Mangled name for static locals (NULL = normal) */
};

typedef struct cc_symtab cc_symtab_t;

/** Create a new symbol table */
cc_symtab_t *cc_symtab_create(void);

/** Free symbol table */
void cc_symtab_free(cc_symtab_t *tab);

/** Push/pop a scope level */
void cc_symtab_push_scope(cc_symtab_t *tab);
void cc_symtab_pop_scope(cc_symtab_t *tab);

/** Get current scope depth */
int cc_symtab_scope_depth(cc_symtab_t *tab);

/** Add a symbol to the current scope */
cc_symbol_t *cc_symtab_add(cc_symtab_t *tab, const char *name,
                           cc_sym_kind_t kind, cc_type_t *type);

/** Look up a symbol (searches from current scope outward) */
cc_symbol_t *cc_symtab_lookup(cc_symtab_t *tab, const char *name);

/** Look up a symbol in current scope only */
cc_symbol_t *cc_symtab_lookup_local(cc_symtab_t *tab, const char *name);

/** Look up a tag (struct/union/enum) */
cc_symbol_t *cc_symtab_lookup_tag(cc_symtab_t *tab, const char *name);

/*===========================================================================
 * AST Node Types
 *===========================================================================*/

typedef enum {
    /* Expressions */
    AST_INT_LIT,
    AST_FLOAT_LIT,
    AST_STRING_LIT,
    AST_CHAR_LIT,
    AST_IDENT,
    AST_UNARY,          /* unary_op, operand */
    AST_BINARY,         /* binary_op, left, right */
    AST_TERNARY,        /* cond, then_expr, else_expr */
    AST_CALL,           /* func, args */
    AST_CAST,           /* type, operand */
    AST_SIZEOF_TYPE,    /* type */
    AST_SIZEOF_EXPR,    /* operand */
    AST_MEMBER,         /* obj.member (dot) */
    AST_ARROW,          /* ptr->member */
    AST_SUBSCRIPT,      /* array[index] */
    AST_ASSIGN,         /* target = value */
    AST_COMPOUND_ASSIGN,/* target op= value */
    AST_COMPOUND_LIT,   /* (type){init} — compound literal */
    AST_COMMA,          /* left, right */
    AST_POST_INC,
    AST_POST_DEC,
    AST_PRE_INC,
    AST_PRE_DEC,
    AST_ADDR_OF,        /* &expr */
    AST_DEREF,          /* *expr */
    AST_VA_ARG,         /* __builtin_va_arg(ap, T): left = ap, type = T (CC-70) */

    /* Statements */
    AST_COMPOUND,       /* { stmts } */
    AST_EXPR_STMT,      /* expr; */
    AST_IF,             /* cond, then, else */
    AST_WHILE,          /* cond, body */
    AST_DO_WHILE,       /* body, cond */
    AST_FOR,            /* init, cond, step, body */
    AST_SWITCH,         /* expr, body */
    AST_CASE,           /* value, stmt */
    AST_DEFAULT,        /* stmt */
    AST_RETURN,         /* expr (optional) */
    AST_BREAK,
    AST_CONTINUE,
    AST_GOTO,           /* label name */
    AST_LABEL,          /* label name, stmt */
    AST_ASM,            /* ORCA/C asm { ... }: val.str_val = text, children = operand identifiers */

    /* Initializers */
    AST_INIT_LIST,      /* {expr, expr, ...} — children[] = elements */
    AST_DESIG_INIT,     /* .field = value or [index] = value */

    /* Declarations */
    AST_VAR_DECL,       /* type, name, init (optional) */
    AST_FUNC_DECL,      /* type, name, params, body */
    AST_PARAM_DECL,     /* type, name */
    AST_TYPEDEF_DECL,
    AST_STRUCT_DECL,
    AST_ENUM_DECL,

    /* Translation unit */
    AST_TRANSLATION_UNIT
} cc_ast_kind_t;

typedef struct cc_ast cc_ast_t;

struct cc_ast {
    cc_ast_kind_t kind;
    cc_type_t *type;            /* Expression result type */
    cc_token_t tok;             /* Source location */
    /* Statement debug location is independent of expression tokens: assigning
     * tok on old statement nodes would alter default PC_LNM/optimization input.
     * Set on statements, declarators (VAR_DECL), function definitions, and on
     * the for-init/cond/step and do-while condition expressions, whose code the
     * loop emits away from its header (LOOPA-10).  debug_end_line is a compound
     * statement's closing `}`: a function's implicit return is attributed there. */
    const char *debug_file;
    int debug_line;
    int debug_end_line;

    /* Value (for literals) */
    union {
        int64_t int_val;
        double float_val;
        const char *str_val;
        int char_val;
    } val;
    /* AST_STRING_LIT: the literal's bytes are str_val[0..str_len), NUL excluded.  A
     * string is an object of that length, not a C string: a p-string's length byte
     * may be 0 and "a\0b" is three bytes. */
    int str_len;
    bool str_pascal;            /* AST_STRING_LIT began with `\p` (data[0] = length) */
    bool desig_chain;           /* AST_INIT_LIST: the parser's one-element wrapper that
                                 * links `.a.b` / `.a[i]` designators, not braces in
                                 * the source (CC-14: after a chain, initialization
                                 * continues inside `a`; after braces it does not) */

    /* Operator (for unary/binary) */
    cc_token_type_t op;

    /* Symbol reference */
    cc_symbol_t *sym;
    const char *name;           /* Identifier/member/label name */

    /* Children */
    cc_ast_t *left;             /* First child / operand */
    cc_ast_t *right;            /* Second child / else branch */
    cc_ast_t *cond;             /* Condition (if/while/for/ternary) */
    cc_ast_t *init;             /* For: init; var decl: initializer */
    cc_ast_t *step;             /* For: step expression */
    cc_ast_t *body;             /* Function/loop body */

    /* List (compound stmt, args, params, decls) */
    cc_ast_t **children;
    int child_count;

    /* Linked list for statement/declaration lists */
    cc_ast_t *next;
};

/** Allocate an AST node */
cc_ast_t *cc_ast_alloc(cc_ast_kind_t kind);

/** Free an AST tree recursively */
void cc_ast_free(cc_ast_t *node);

/** Infer the result type of an expression AST node.
 *  Walks the AST recursively — handles DEREF, CAST, SUBSCRIPT, MEMBER,
 *  ARROW, binary ops, and all other expression forms.
 *  Returns cc_type_int() if the type cannot be determined. */
cc_type_t *cc_typeof_expr(cc_ast_t *expr);

/*===========================================================================
 * Parser API
 *===========================================================================*/

typedef struct cc_parser cc_parser_t;

/** Create parser from scanner */
cc_parser_t *cc_parser_create(cc_scanner_t *scanner);

/** Free parser */
void cc_parser_free(cc_parser_t *p);

/** Parse a complete translation unit */
cc_ast_t *cc_parse(cc_parser_t *p);

/** Get parser error count */
int cc_parser_errors(const cc_parser_t *p);

/** Connect preprocessor to parser (tokens flow through pp instead of direct scan) */
void cc_parser_set_preproc(cc_parser_t *p, cc_preproc_t *pp);

/** Set C standard level for parser */
void cc_parser_set_std(cc_parser_t *p, cc_std_t std);

/*===========================================================================
 * Semantic Analysis / Code Generation
 *===========================================================================*/

struct cg_builder;  /* Forward decl from libcg */

/** Evaluate a constant expression AST at compile time.
 *  Handles literals, unary/binary ops, enum constants, sizeof, casts. */
int32_t cc_eval_const_expr(const cc_ast_t *expr);
/* True when EXPR is an integer constant expression (C 6.6p6). */
bool cc_is_int_const_expr(const cc_ast_t *expr);

/** Walk initializer INIT against TYPE as ISO C 6.7.9 does -- designators,
 *  brace elision, string literals into character arrays -- reporting each
 *  constraint violation (an index out of bounds, too many initializers) through
 *  REPORT, which may be NULL.  Returns the element count an array of unknown
 *  size takes from INIT (one more than the largest index it initializes), else 0.
 *  The parser sizes unsized arrays with it and sema diagnoses with it, so the
 *  two can never disagree about which element an initializer reaches. */
typedef void (*cc_init_report_fn)(void *user, const cc_ast_t *at, const char *msg);
int cc_init_walk(const cc_ast_t *init, const cc_type_t *type,
                 cc_init_report_fn report, void *user);

/** Walk the AST and emit p-code IR via the libcg builder.
 *  Returns the number of semantic errors encountered. */
int cc_sema_emit(cc_ast_t *ast, struct cg_builder *builder, const char *filename,
                 bool freestanding);

/*===========================================================================
 * Compiler Driver
 *===========================================================================*/

typedef struct {
    const char *input_file;
    const char *output_file;
    const char **include_paths;
    int include_path_count;
    const char **defines;
    int define_count;
    bool emit_assembly;         /* -S: stop after assembly generation */
    bool preprocess_only;       /* -E: stop after preprocessing */
    bool dump_tokens;           /* --dump-tokens: show token stream */
    bool dump_ast;              /* --dump-ast: show parse tree */
    bool dump_ir;               /* --dump-ir: show p-code IR */
    /* Ledger INT-06: a machine-readable IR destination.  A golden IR for a
     * fixture is far cheaper to diff than emitted bytes and localises a
     * lowering defect to a pass -- which is what CG-01 and CG-02 lacked. */
    const char *dump_ir_json;   /* --dump-ir-json FILE ('-' = stdout) */
    cc_std_t std;               /* --std=c89/c99/c11/c23 (default: C99) */
    int opt_level;              /* -O0 through -O2; -Os/-Oz are -O2 plus size */
    int inline_const_mul;       /* -finline-const-mul: 0 speed, 1 size, 2 auto; -1 = default */
    bool opt_size;              /* -Os or -Oz */
    bool debug_info;            /* -g: emit debug info */
    bool warnings_as_errors;    /* -Werror */
    bool fixed_point;           /* -ffixed: use 16.16 fixed-point instead of SANE */
    bool freestanding;          /* -ffreestanding disables implicit firmware/library calls */
    bool gnu_extensions;        /* --std=gnu*, -fgnu-extensions: GNU mode (off by default) */
    bool mpw_shape;             /* --shape=mpw: MPW IIGS C's code sequences (default: ideal) */
    bool stack_gen;             /* --gen=stack: the stack generator only (CG-acc-default) */
    bool acc_only;              /* --gen=acc: the accumulator generator wherever it covers,
                                   not the smaller of the two (CG-acc-pick) */
    const char *external_cpp;   /* --cpp[=PATH] / CCIIGS_CPP: preprocess with an external GNU cpp */
} cc_options_t;

/** Parse command-line arguments into options */
int cc_parse_args(int argc, char **argv, cc_options_t *opts);

/** Run the compiler */
int cc_compile(const cc_options_t *opts);

#ifdef __cplusplus
}
#endif

#endif /* CC_INTERNAL_H */
