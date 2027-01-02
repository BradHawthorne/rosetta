/**
 * @file sema.c
 * @brief Semantic Analysis and P-code Emission for cciigs
 *
 * Walks the AST produced by parser.c and emits p-code IR via the libcg
 * builder API. Handles:
 *   - Expression evaluation → stack-based p-code
 *   - Statement code generation (control flow with labels)
 *   - Function prologue/epilogue
 *   - Global/local variable declarations
 *   - String literal pooling
 *   - Pointer arithmetic and array-to-pointer decay
 *   - Implicit type conversions
 */

#include "cc_internal.h"
#include "libcg.h"
#include "libcg_ir.h"
#include "libcg_codegen.h"
#include "sigdb.h"        /* C-CCITOOLBOX: sigdb_find_tool / sigdb_kind_words */
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <limits.h>

/*===========================================================================
 * Semantic Analysis Context
 *===========================================================================*/

/* Label map for goto/label resolution */
#define MAX_GOTO_LABELS 256
typedef struct {
    const char *name;
    int label_id;
} goto_label_t;

/* The labels of the switch being emitted (CC-18): every `case` and `default`
 * in its body, at any depth, except inside a nested switch. */
typedef struct switch_labels {
    const cc_ast_t **nodes;     /* the AST_CASE nodes, in source order */
    int64_t *values;            /* their values, in the promoted controlling type */
    int *labels;
    int count, cap;
    const cc_ast_t *default_node;
    int default_label;
} switch_labels_t;

typedef struct {
    cg_builder_t *builder;
    switch_labels_t *sw;        /* innermost switch, or NULL */
    int break_label;            /* Target label for 'break' */
    int continue_label;         /* Target label for 'continue' */
    int local_offset;           /* Current stack frame offset */
    int param_size;             /* Total parameter bytes */
    bool func_is_pascal;        /* Current function uses the Pascal/toolbox
                                 * calling convention (callee pops its args). */
    bool func_is_saveds;        /* Current function is __saveds (callback):
                                 * prologue saves caller DP+DBR and sets DBR=$00;
                                 * epilogue restores both before the return. */
    bool in_function;           /* Inside a function body */
    int error_count;
    const char *current_file;
    const char *diag_file;      /* last located construct: a diagnostic's fallback */
    int diag_line;
    const char *current_func;   /* Current function name (for static mangling) */
    int static_mangle_seq;      /* R2-9: monotonic counter for unique static-local names */
    char tu_tag[12];            /* CC-08: this translation unit's tag (hash of its path) */
    const cc_ast_t **var_skip;  /* CC-66: file-scope declarations that define nothing */
    const cc_ast_t *cl_nodes[64];   /* CC-73: compound literals with static storage */
    char cl_names[64][32];
    int cl_count;
    int var_skip_count;
    cc_type_t *return_type;     /* Current function's return type */
    bool stmt_discard;          /* Set by emit_statement around the outermost
                                 * expression of an expression-statement (and for
                                 * the for-loop init/step) whose value is unused.
                                 * A value-leaving node (assign, compound-assign,
                                 * ++/--) reads-and-clears it at entry and skips
                                 * leaving/reloading the result — avoiding an
                                 * extra volatile access (RHS double-eval for a
                                 * volatile assignment; extra I/O read otherwise).
                                 * Read-and-clear means only the OUTERMOST node
                                 * sees it; nested subexpressions leave values
                                 * normally. */
    /* goto/label tracking */
    goto_label_t goto_labels[MAX_GOTO_LABELS];
    int goto_label_count;
} sema_ctx_t;

/*===========================================================================
 * Type Mapping: C type → libcg type
 *===========================================================================*/

/* Phase 4 — byref-struct ABI: structs/unions larger than 4 bytes are
 * passed by address (caller pushes &source; callee receives a 4-byte
 * pointer slot whose "value" is the source address).  This mirrors
 * pciigs's `is_record_byref` convention for Pascal records > 4 bytes.
 * Structs of exact size 4 fit in the existing CG_TYPE_LONG / 4-byte
 * value-push convention; structs of size 1-3 also get byref treatment
 * to keep the receive-side code uniform (the 4-byte address is always
 * what the callee gets for a struct/union param).
 *
 * ISSUE-008 STATUS (T0, 2026-06-19): the byref-struct ABI receive-side is
 * NOT complete, so passing OR returning a struct/union BY VALUE is rejected
 * with a clean compile error (see AST_RETURN, the struct-assign branch, and
 * the arg-push loop) rather than silently miscompiled.  USE THE OUT-POINTER
 * CONVENTION: instead of `struct T f(...)` / `f(struct T v)`, write
 * `void f(struct T *out, ...)` / `f(struct T *p)`.  The full hidden-result-
 * pointer (sret) ABI is the deferred T1 fix; land it only when a host feature
 * genuinely needs by-value structs. */
static bool cc_is_byref_struct(const cc_type_t *t) {
    return t && (t->kind == TYPE_STRUCT || t->kind == TYPE_UNION)
           && t->size != 4;
}

static cg_type_t cc_to_cg_type(const cc_type_t *t) {
    if (!t) return CG_TYPE_WORD;

    switch (t->kind) {
        case TYPE_VOID:    return CG_TYPE_VOID;
        case TYPE_CHAR:    return t->is_signed ? CG_TYPE_BYTE : CG_TYPE_UBYTE;
        case TYPE_SHORT:   return t->is_signed ? CG_TYPE_WORD : CG_TYPE_UWORD;
        case TYPE_INT:     return t->is_signed ? CG_TYPE_WORD : CG_TYPE_UWORD;
        case TYPE_LONG:    return t->is_signed ? CG_TYPE_LONG : CG_TYPE_ULONG;
        case TYPE_LLONG:   return t->is_signed ? CG_TYPE_LLONG : CG_TYPE_ULLONG;
        case TYPE_FLOAT:   return CG_TYPE_EXTENDED;  /* All floats use SANE Extended on stack */
        case TYPE_DOUBLE:  return CG_TYPE_EXTENDED;
        case TYPE_POINTER: return CG_TYPE_POINTER;
        case TYPE_ARRAY:   return CG_TYPE_POINTER;  /* Arrays decay to pointers */
        case TYPE_ENUM:    return t->size > 2 ? CG_TYPE_LONG  /* a wide enum: long */
                                          : CG_TYPE_WORD; /* else int-sized */
        case TYPE_BOOL:    return CG_TYPE_UBYTE;     /* _Bool is 1-byte unsigned */
        case TYPE_STRUCT:
        case TYPE_UNION:   return CG_TYPE_LONG;      /* Structs passed by address */
        case TYPE_FUNCTION: return CG_TYPE_POINTER;
        default:           return CG_TYPE_WORD;
    }
}

/* In-memory STORAGE type, as distinct from the on-stack COMPUTE type returned
 * by cc_to_cg_type.  A float/double computes as 10-byte SANE Extended on the
 * stack but is stored as 4-byte IEEE single / 8-byte IEEE double in memory
 * (so `sizeof(float)==4`, and a `float*` addresses 4-byte elements).  The
 * widen/narrow between the two happens via ~S2X/~X2S / ~D2X/~X2D at each
 * load/store boundary.  For every non-float type storage == compute. */
static cg_type_t cc_to_cg_storage_type(const cc_type_t *t) {
    if (t) {
        if (t->kind == TYPE_FLOAT)  return CG_TYPE_REAL;
        if (t->kind == TYPE_DOUBLE) return CG_TYPE_DOUBLE;
    }
    return cc_to_cg_type(t);
}

/* The type a store through `lv`'s address writes.  Every float/double object
 * holds its storage format (single/double) -- locals, statics, globals, array
 * elements, members, and (ledger CC-58) parameters, which the callee narrows
 * on entry from the extended the caller pushed. */
static cg_type_t lvalue_store_type(const cc_ast_t *lv, const cc_type_t *t) {
    (void)lv;
    return cc_to_cg_storage_type(t);
}

/* An lvalue that names an object rather than reaching one through a pointer:
 * an identifier of non-pointer type, or a member or an array element of such
 * an object.  Its storage is a frame in bank 0 or a global in one data
 * segment, so a member displacement added to its address cannot carry into
 * the bank byte (ledger CG-07). */
static bool lvalue_is_named_object(const cc_ast_t *e) {
    if (!e) return false;
    cc_type_t *t = e->type ? e->type : cc_typeof_expr((cc_ast_t *)e);
    switch (e->kind) {
        case AST_IDENT:
            return t && t->kind != TYPE_POINTER;
        case AST_MEMBER:
            return lvalue_is_named_object(e->left);
        case AST_SUBSCRIPT: {
            cc_type_t *bt = e->left ? (e->left->type ? e->left->type
                                                     : cc_typeof_expr(e->left))
                                    : NULL;
            return bt && bt->kind == TYPE_ARRAY && lvalue_is_named_object(e->left);
        }
        default:
            return false;
    }
}

/* Usual arithmetic conversions: determine common type for binary operations */
static cg_type_t common_cg_type(cg_type_t a, cg_type_t b) {
    if (cg_type_is_float(a) || cg_type_is_float(b)) return CG_TYPE_EXTENDED;
    if (a == CG_TYPE_ULLONG || b == CG_TYPE_ULLONG) return CG_TYPE_ULLONG;
    if (a == CG_TYPE_LLONG || b == CG_TYPE_LLONG) return CG_TYPE_LLONG;
    if (a == CG_TYPE_POINTER || b == CG_TYPE_POINTER) return CG_TYPE_LONG;
    if (a == CG_TYPE_ULONG || b == CG_TYPE_ULONG) return CG_TYPE_ULONG;
    if (a == CG_TYPE_LONG || b == CG_TYPE_LONG) return CG_TYPE_LONG;
    if (a == CG_TYPE_UWORD || b == CG_TYPE_UWORD) return CG_TYPE_UWORD;
    /* Integer promotion: both signed and unsigned char promote to int (WORD),
     * since 16-bit int can represent all char values (C6.3.1.1) */
    if (a == CG_TYPE_UBYTE || b == CG_TYPE_UBYTE ||
        a == CG_TYPE_BYTE  || b == CG_TYPE_BYTE) return CG_TYPE_WORD;
    return CG_TYPE_WORD;
}

/* Ledger CC-03.  A local was sized by `type->size` -- 4 for `float`, 8 for
 * `double` -- while every load and store went through `cc_to_cg_type()`, which
 * maps both to CG_TYPE_EXTENDED, whose paths touch **10** bytes.  Adjacent float
 * locals therefore overlapped, and both ran past the declared frame:
 * `float a=2.5f, b=4.0f;` put `a` at DP 20..29 and `b` at DP 24, inside a
 * 28-byte frame, with zero diagnostics.
 *
 * The slot has to be as wide as the ACCESS, so the two numbers are reconciled
 * here in one place. `sizeof` and pointer arithmetic keep using `type->size`
 * (a `float` in memory is genuinely 4 bytes); only the frame slot grows. */
static int local_slot_size(const cc_type_t *t) {
    if (!t) return 2;
    int declared = t->size;
    int accessed = cg_type_size(cc_to_cg_type((cc_type_t *)t));
    return accessed > declared ? accessed : declared;
}

/* Where a diagnostic about NODE points.  Expressions carry their operator's
 * token; statements and declarations carry debug_line (their tok.line is kept
 * 0 because it drives PC_LNM output); anything else takes its first located
 * operand.  A diagnostic must never print line 0. */
static const cc_ast_t *located_node(const cc_ast_t *node, int depth) {
    if (!node || depth > 64) return NULL;
    if (node->tok.line > 0 || node->debug_line > 0) return node;
    const cc_ast_t *kids[3] = { node->cond, node->left, node->right };
    for (int i = 0; i < 3; i++) {
        const cc_ast_t *at = located_node(kids[i], depth + 1);
        if (at) return at;
    }
    for (int i = 0; i < node->child_count; i++) {
        const cc_ast_t *at = located_node(node->children[i], depth + 1);
        if (at) return at;
    }
    return NULL;
}

static void diagnostic(sema_ctx_t *ctx, const cc_ast_t *node, const char *kind, const char *msg) {
    const cc_ast_t *at = located_node(node, 0);
    const char *file = ctx->diag_file ? ctx->diag_file
                     : ctx->current_file ? ctx->current_file : "<input>";
    int line = ctx->diag_line;
    if (at && at->tok.line > 0) {
        line = at->tok.line;
        if (at->tok.file) file = at->tok.file;
    } else if (at) {
        line = at->debug_line;
        if (at->debug_file) file = at->debug_file;
    }
    fprintf(stderr, "%s:%d: %s: %s\n", file, line, kind, msg);
}

static void sema_error(sema_ctx_t *ctx, const cc_ast_t *node, const char *msg) {
    diagnostic(ctx, node, "error", msg);
    ctx->error_count++;
}

typedef struct {
    sema_ctx_t *ctx;
    const cc_ast_t *decl;
    int errors;
} init_report_t;

static void init_report(void *user, const cc_ast_t *at, const char *msg) {
    init_report_t *r = user;
    sema_error(r->ctx, located_node(at, 0) ? at : r->decl, msg);
    r->errors++;
}

/* Diagnose DECL's initializer INIT for TYPE (CC-14).  False when it is in
 * error, and then nothing of it is emitted: every emitter below assumes each
 * element lands inside the object. */
static bool initializer_ok(sema_ctx_t *ctx, const cc_ast_t *decl,
                           const cc_ast_t *init, const cc_type_t *type) {
    init_report_t r = { ctx, decl, 0 };
    cc_init_walk(init, type, init_report, &r);
    return r.errors == 0;
}


/* The string/math builtins below are intercepted by NAME. A definition of that
 * name in this translation unit wins: the call is an ordinary call to it, as
 * it is under ORCA/C, where these are library routines and the program's own
 * definition is the one linked (gsos61 blocker register A4g: Apple's
 * FolderPriv.c defines malloc/free). R2-5 only warned that the user definition
 * was NOT called. The parse is complete before emission, so a definition after
 * the first call counts as well. The runtime stubs are `~` names, so the
 * program's definition cannot collide with them at link. */
static bool callee_defined_in_tu(const cc_ast_t *node) {
    const cc_symbol_t *sym = node && node->left ? node->left->sym : NULL;
    return sym && sym->is_defined;
}

/*===========================================================================
 * Forward Declarations
 *===========================================================================*/

static void emit_expression(sema_ctx_t *ctx, const cc_ast_t *node);
static void emit_scalar_to_bool(sema_ctx_t *ctx, cg_type_t cgt);
static void emit_statement(sema_ctx_t *ctx, const cc_ast_t *node);
static void emit_lvalue(sema_ctx_t *ctx, const cc_ast_t *node);
static void emit_struct_source(sema_ctx_t *ctx, const cc_ast_t *node);
static void emit_condition(sema_ctx_t *ctx, const cc_ast_t *node);
static void discard_expr_value(sema_ctx_t *ctx, cc_ast_t *expr);
static void emit_bitfield_store(sema_ctx_t *ctx, const cc_member_t *bf, const cc_ast_t *v);

/* Lookup or create a label ID for a named label (goto target) */
static int resolve_goto_label(sema_ctx_t *ctx, const char *name) {
    for (int i = 0; i < ctx->goto_label_count; i++) {
        if (strcmp(ctx->goto_labels[i].name, name) == 0) {
            return ctx->goto_labels[i].label_id;
        }
    }
    if (ctx->goto_label_count >= MAX_GOTO_LABELS) return -1;
    int id = cg_new_label(ctx->builder);
    ctx->goto_labels[ctx->goto_label_count].name = name;
    ctx->goto_labels[ctx->goto_label_count].label_id = id;
    ctx->goto_label_count++;
    return id;
}

static bool const_expr_is_floating(const cc_ast_t *e);
/* A static address: a label (sym, "" for an absolute address) plus an addend. */
typedef struct {
    char sym[128];
    int32_t addend;
} addr_const_t;

static bool is_int_const_expr(const cc_ast_t *e);
static bool static_value_constant(const cc_ast_t *e);
static void static_not_constant(sema_ctx_t *ctx, const cc_ast_t *e);
static bool eval_abs_addr(sema_ctx_t *ctx, const cc_ast_t *e, addr_const_t *out);
static double cc_eval_const_float(const cc_ast_t *e);

/* sizeof OPERAND (NULL when the operand is missing).  A string literal is an
 * array of its bytes and the NUL (C 6.4.5p6; __func__ too, 6.4.2.2p1), but
 * its node carries the char * it decays to, so `sizeof "hello"` was the size
 * of a pointer (CC-29).  As the operand of sizeof it does not decay. */
static long sizeof_operand(const cc_ast_t *operand, long fallback) {
    if (!operand) return fallback;
    if (operand->kind == AST_STRING_LIT) return (long)operand->str_len + 1;
    cc_type_t *st = operand->type ? operand->type : cc_typeof_expr((cc_ast_t *)operand);
    return st ? (long)cc_type_sizeof(st) : fallback;
}

/* Extract a compile-time constant value from an AST expression */
int32_t cc_eval_const_expr(const cc_ast_t *expr) {
    if (!expr) return 0;
    switch (expr->kind) {
        case AST_INT_LIT:
            return (int32_t)expr->val.int_val;
        case AST_FLOAT_LIT:                 /* an integer context truncates */
            return (int32_t)expr->val.float_val;
        case AST_CHAR_LIT:
            return (int32_t)expr->val.char_val;
        case AST_UNARY:
            if (expr->op == TOK_MINUS) return -cc_eval_const_expr(expr->left);
            if (expr->op == TOK_TILDE) return ~cc_eval_const_expr(expr->left);
            if (expr->op == TOK_BANG) return !cc_eval_const_expr(expr->left);
            return cc_eval_const_expr(expr->left);
        case AST_BINARY: {
            /* Floating arithmetic folds in double, then truncates (`2.5 * 2` is 5). */
            if (const_expr_is_floating(expr))
                return (int32_t)cc_eval_const_float(expr);
            int32_t l = cc_eval_const_expr(expr->left);
            int32_t r = cc_eval_const_expr(expr->right);
            switch (expr->op) {
                case TOK_PLUS: return l + r;
                case TOK_MINUS: return l - r;
                case TOK_STAR: return l * r;
                case TOK_SLASH: return r != 0 ? l / r : 0;
                case TOK_PERCENT: return r != 0 ? l % r : 0;
                case TOK_AMP: return l & r;
                case TOK_PIPE: return l | r;
                case TOK_CARET: return l ^ r;
                case TOK_LSHIFT: return (r >= 0 && r < 32) ? l << r : 0;
                case TOK_RSHIFT: return (r >= 0 && r < 32) ? l >> r : 0;
                case TOK_EQ_EQ: return l == r;
                case TOK_BANG_EQ: return l != r;
                case TOK_LT: return l < r;
                case TOK_GT: return l > r;
                case TOK_LT_EQ: return l <= r;
                case TOK_GT_EQ: return l >= r;
                case TOK_AND_AND: return l && r;
                case TOK_OR_OR: return l || r;
                default: return 0;
            }
        }
        case AST_TERNARY:
            return cc_eval_const_expr(expr->cond)
                   ? cc_eval_const_expr(expr->left)
                   : cc_eval_const_expr(expr->right);
        case AST_CAST: {                    /* (int)2.75 truncates to 2 */
            int32_t v;
            addr_const_t a;                 /* offsetof: (size_t)&((T *)0)->m */
            if (const_expr_is_floating(expr->left))
                v = (int32_t)cc_eval_const_float(expr->left);
            else if (expr->type && expr->type->kind != TYPE_POINTER &&
                     !is_int_const_expr(expr->left) && eval_abs_addr(NULL, expr->left, &a))
                v = a.addend;
            else
                v = cc_eval_const_expr(expr->left);
            /* Ledger CC-71: the cast converts.  `(char)300` is 44 and
             * `(_Bool)256` is 1; the value was passed through unchanged. */
            const cc_type_t *t = expr->type;
            if (t && t->kind == TYPE_BOOL)
                return v != 0;
            if (t && cc_type_is_integer(t) && t->size > 0 && t->size < 4) {
                int bits = t->size * 8;
                uint32_t m = ((uint32_t)1 << bits) - 1, x = (uint32_t)v & m;
                if (t->is_signed && ((x >> (bits - 1)) & 1)) x |= ~m;
                v = (int32_t)x;
            }
            return v;
        }
        case AST_IDENT:
            /* Enum constant */
            if (expr->sym && expr->sym->kind == SYM_ENUM_CONST)
                return (int32_t)expr->sym->enum_value;
            return 0;
        case AST_SIZEOF_TYPE:
            return (int32_t)expr->val.int_val;
        case AST_SIZEOF_EXPR:
            /* Same NULL-type fallback as the codegen path: `a[0]` etc. carry no
             * materialized ->type, so use cc_typeof_expr rather than 0. */
            return (int32_t)sizeof_operand(expr->left, 0);
        default: return 0;
    }
}

/* An integer constant expression folded in 64 bits, for the 8-byte objects:
 * cc_eval_const_expr() folds in 32, so `-9223372036854775807LL - 1` and
 * `1ULL << 40` lost their high halves.  Division, remainder, right shift and
 * the comparisons are unsigned when the operation's type is. */
static bool const64_unsigned(const cc_ast_t *e) {
    cc_type_t *t = e->type ? e->type : cc_typeof_expr((cc_ast_t *)e);
    return t && cc_type_is_integer(t) && !t->is_signed;
}

static int64_t cc_eval_const_expr64(const cc_ast_t *expr) {
    if (!expr) return 0;
    switch (expr->kind) {
        case AST_INT_LIT:
            return expr->val.int_val;
        case AST_UNARY:
            if (expr->op == TOK_MINUS) return (int64_t)(0 - (uint64_t)cc_eval_const_expr64(expr->left));
            if (expr->op == TOK_TILDE) return ~cc_eval_const_expr64(expr->left);
            if (expr->op == TOK_BANG) return !cc_eval_const_expr64(expr->left);
            if (expr->op == TOK_PLUS) return cc_eval_const_expr64(expr->left);
            return cc_eval_const_expr(expr);
        case AST_BINARY: {
            if (const_expr_is_floating(expr))
                return (int64_t)cc_eval_const_float(expr);
            uint64_t l = (uint64_t)cc_eval_const_expr64(expr->left);
            uint64_t r = (uint64_t)cc_eval_const_expr64(expr->right);
            bool u = const64_unsigned(expr->left) || const64_unsigned(expr->right);
            switch (expr->op) {
                case TOK_PLUS:  return (int64_t)(l + r);
                case TOK_MINUS: return (int64_t)(l - r);
                case TOK_STAR:  return (int64_t)(l * r);
                case TOK_SLASH:
                    if (!r) return 0;
                    return u ? (int64_t)(l / r) : (int64_t)l / (int64_t)r;
                case TOK_PERCENT:
                    if (!r) return 0;
                    return u ? (int64_t)(l % r) : (int64_t)l % (int64_t)r;
                case TOK_AMP:   return (int64_t)(l & r);
                case TOK_PIPE:  return (int64_t)(l | r);
                case TOK_CARET: return (int64_t)(l ^ r);
                case TOK_LSHIFT: return r < 64 ? (int64_t)(l << r) : 0;
                case TOK_RSHIFT:
                    if (r >= 64) return 0;
                    return const64_unsigned(expr->left) ? (int64_t)(l >> r)
                                                        : (int64_t)l >> r;
                case TOK_EQ_EQ:   return l == r;
                case TOK_BANG_EQ: return l != r;
                case TOK_LT:    return u ? l < r : (int64_t)l < (int64_t)r;
                case TOK_GT:    return u ? l > r : (int64_t)l > (int64_t)r;
                case TOK_LT_EQ: return u ? l <= r : (int64_t)l <= (int64_t)r;
                case TOK_GT_EQ: return u ? l >= r : (int64_t)l >= (int64_t)r;
                case TOK_AND_AND: return l && r;
                case TOK_OR_OR:   return l || r;
                default: return 0;
            }
        }
        case AST_TERNARY:
            return cc_eval_const_expr64(expr->cond) ? cc_eval_const_expr64(expr->left)
                                                    : cc_eval_const_expr64(expr->right);
        case AST_CAST: {
            if (const_expr_is_floating(expr->left))
                return (int64_t)cc_eval_const_float(expr->left);
            {
                /* An address constant cast to an integer (the classic
                 * offsetof) is folded by the 32-bit evaluator, which knows
                 * them; recursing here would fold the address as 0. */
                const cc_ast_t *l = expr->left;
                const cc_type_t *lt = l ? (l->type ? l->type
                                                   : cc_typeof_expr((cc_ast_t *)l)) : NULL;
                if (l && (l->kind == AST_ADDR_OF ||
                          (lt && (lt->kind == TYPE_POINTER || lt->kind == TYPE_ARRAY))))
                    return cc_eval_const_expr(expr);
            }
            int64_t v = cc_eval_const_expr64(expr->left);
            const cc_type_t *t = expr->type;
            if (t && t->kind == TYPE_BOOL)
                return v != 0;                              /* CC-71 */
            if (t && cc_type_is_integer(t) && t->size > 0 && t->size < 8) {
                int bits = t->size * 8;
                uint64_t m = ((uint64_t)1 << bits) - 1;
                uint64_t x = (uint64_t)v & m;
                if (t->is_signed && (x >> (bits - 1)) & 1) x |= ~m;
                v = (int64_t)x;
            }
            return v;
        }
        default:
            return cc_eval_const_expr(expr);
    }
}

/*===========================================================================
 * Initializer engine (CC-14)
 *
 * One walk of an initializer against its type, as ISO C 6.7.9 describes it:
 * designators and designator chains, brace elision (also after a designation),
 * string literals into character arrays, bit-field members.  It reports each
 * constraint violation and hands every scalar leaf, with its byte offset, to a
 * sink: a byte image for static storage, stores for an automatic object, or
 * nothing (the parser's array sizing and the diagnostics).
 *
 * Before it, each emitter walked initializers its own way.  The static one
 * did no brace elision (`int m[2][2] = {1,2,3,4}` emitted {1,0},{2,0} and
 * dropped the rest) and wrote at most four bytes of a long long element; the
 * automatic one zeroed nothing it was not given (`int b[4] = {1}` left b[1..3]
 * as stack garbage) and stored past the array for an index out of bounds;
 * neither knew bit-fields; and the bound checks printed an unlocated "error:"
 * and exited 0, or said nothing.  Messages are ORCA/C's (Scanner.pas: 44 "too
 * many initializers", 183 "array index out of bounds"), errors there too.
 *===========================================================================*/

typedef struct init_sink init_sink_t;
struct init_sink {
    /* A scalar VALUE for the object of TYPE at byte OFF; BF is its bit-field
     * member, or NULL.  TYPE may be a struct or union when VALUE is an
     * expression of that type, which initializes the whole member. */
    void (*leaf)(init_sink_t *s, const cc_ast_t *value, const cc_type_t *type,
                 int off, const cc_member_t *bf);
    /* A string literal STR into the character array ARR at OFF. */
    void (*string)(init_sink_t *s, const cc_ast_t *str, const cc_type_t *arr, int off);
};

typedef struct {
    cc_init_report_fn report;
    void *user;
    init_sink_t *sink;
} init_walk_t;

/* The elements of one brace list.  PENDING, when set, is the value of the
 * designation just read; it is taken before the list's next element. */
typedef struct {
    const cc_ast_t *list;
    int i;
    const cc_ast_t *pending;
} iw_cursor_t;

static void iw_error(const init_walk_t *w, const cc_ast_t *at, const char *msg) {
    if (w->report) w->report(w->user, at, msg);
}

static const cc_ast_t *iw_peek(const iw_cursor_t *c) {
    if (c->pending) return c->pending;
    return c->i < c->list->child_count ? c->list->children[c->i] : NULL;
}

static bool iw_at_designation(const iw_cursor_t *c) {
    const cc_ast_t *e = iw_peek(c);
    return !c->pending && e && e->kind == AST_DESIG_INIT;
}

static void iw_advance(iw_cursor_t *c) {
    if (c->pending) c->pending = NULL;
    else c->i++;
}

static int iw_progress(const iw_cursor_t *c) {
    return c->i * 2 + (c->pending ? 0 : 1);
}

static bool iw_char_array(const cc_type_t *t) {
    return t && t->kind == TYPE_ARRAY && t->base && t->base->kind == TYPE_CHAR;
}

static bool iw_aggregate(const cc_type_t *t) {
    return t && (t->kind == TYPE_ARRAY || cc_type_is_struct_or_union(t));
}

/* An unnamed bit-field is not a member for initialization (C 6.7.9p9). */
static bool iw_skipped_member(const cc_type_t *t, int m) {
    return !t->members[m].name && t->members[m].bit_width > 0;
}

static int iw_next_member(const cc_type_t *t, int m) {
    while (m < t->member_count && iw_skipped_member(t, m)) m++;
    return m;
}

/* The first subobject of aggregate T, and the one after K.  A union has one
 * subobject in order: whichever member is initialized, nothing follows it. */
static int iw_first(const cc_type_t *t) {
    return t->kind == TYPE_ARRAY ? 0 : iw_next_member(t, 0);
}

static int iw_after(const cc_type_t *t, int k) {
    if (t->kind == TYPE_ARRAY) return k + 1;
    if (t->kind == TYPE_UNION) return t->member_count;
    return iw_next_member(t, k + 1);
}

/* Subobject K of aggregate T: its type, byte offset and bit-field member.
 * False past the end; an array of unknown size has none. */
static bool iw_sub(const cc_type_t *t, int k, const cc_type_t **sub, int *off,
                   const cc_member_t **bf) {
    if (k < 0) return false;
    if (t->kind == TYPE_ARRAY) {
        if (!t->base || (t->array_size > 0 && k >= t->array_size)) return false;
        *sub = t->base;
        *off = k * t->base->size;
        *bf = NULL;
        return true;
    }
    if (k >= t->member_count) return false;
    *sub = t->members[k].type;
    *off = t->members[k].offset;
    *bf = t->members[k].bit_width > 0 ? &t->members[k] : NULL;
    return true;
}

/* An expression of struct or union type initializes a whole member of that
 * type; brace elision does not apply to it (C 6.7.9p13). */
static bool iw_whole_value(const cc_ast_t *e, const cc_type_t *sub) {
    if (!cc_type_is_struct_or_union(sub) || !e ||
        e->kind == AST_INIT_LIST || e->kind == AST_DESIG_INIT || e->kind == AST_STRING_LIT)
        return false;
    const cc_type_t *et = e->type ? e->type : cc_typeof_expr((cc_ast_t *)e);
    return et && cc_type_is_struct_or_union(et) &&
           (et == sub || cc_type_equal((cc_type_t *)et, (cc_type_t *)sub));
}

static void iw_leaf(const init_walk_t *w, const cc_ast_t *value, const cc_type_t *type,
                    int off, const cc_member_t *bf) {
    if (w->sink) w->sink->leaf(w->sink, value, type, off, bf);
}

/* A string literal into a character array: its NUL may be dropped, nothing
 * more (C 6.7.9p14). */
static void iw_string(const init_walk_t *w, const cc_ast_t *str, const cc_type_t *arr, int off) {
    if (arr->array_size > 0 && str->str_len > arr->array_size) {
        iw_error(w, str, "too many initializers");
        return;
    }
    if (w->sink) w->sink->string(w->sink, str, arr, off);
}

static int iw_list(const init_walk_t *w, const cc_ast_t *list, const cc_type_t *t,
                   int off, const cc_member_t *bf);
static void iw_object(const init_walk_t *w, iw_cursor_t *c, const cc_type_t *sub,
                      int off, const cc_member_t *bf);

/* Brace elision (C 6.7.9p20): aggregate T at OFF takes, from subobject K on,
 * as many of the cursor's elements as it has leaves.  A designation ends it:
 * a designator always starts again from the object of the closest braces. */
static void iw_fill(const init_walk_t *w, iw_cursor_t *c, const cc_type_t *t, int off, int k) {
    if (t->kind == TYPE_ARRAY && t->array_size <= 0) return;   /* never by elision */
    for (;; k = iw_after(t, k)) {
        const cc_type_t *sub;
        int soff;
        const cc_member_t *sbf;
        if (!iw_sub(t, k, &sub, &soff, &sbf)) return;
        if (!iw_peek(c) || iw_at_designation(c)) return;
        iw_object(w, c, sub, off + soff, sbf);
    }
}

/* The subobject SUB at OFF takes the cursor's next element. */
static void iw_object(const init_walk_t *w, iw_cursor_t *c, const cc_type_t *sub,
                      int off, const cc_member_t *bf) {
    const cc_ast_t *e = iw_peek(c);
    if (e->kind == AST_INIT_LIST && !e->desig_chain) {
        iw_advance(c);
        iw_list(w, e, sub, off, bf);
    } else if (e->kind == AST_STRING_LIT && iw_char_array(sub)) {
        iw_advance(c);
        iw_string(w, e, sub, off);
    } else if (iw_aggregate(sub) && !iw_whole_value(e, sub)) {
        int before = iw_progress(c);
        iw_fill(w, c, sub, off, iw_first(sub));
        if (iw_progress(c) == before) {         /* an aggregate with no leaves */
            iw_error(w, e, "too many initializers");
            iw_advance(c);
        }
    } else {
        iw_advance(c);
        iw_leaf(w, e, sub, off, bf);
    }
}

/* Which subobject of T designator X names: false, reported, when none. */
static bool iw_resolve(const init_walk_t *w, const cc_ast_t *x, const cc_type_t *t, int *k) {
    if (x->op == TOK_LBRACKET) {
        if (!t || t->kind != TYPE_ARRAY) {
            iw_error(w, x, "array designator for an object that is not an array");
            return false;
        }
        int64_t idx = x->val.int_val;
        if (idx < 0 || (t->array_size > 0 && idx >= t->array_size)) {
            iw_error(w, x, "array index out of bounds");
            return false;
        }
        *k = (int)idx;
        return true;
    }
    if (!t || !cc_type_is_struct_or_union(t)) {
        iw_error(w, x, "member designator for an object that is not a struct or union");
        return false;
    }
    for (int m = 0; m < t->member_count; m++)
        if (t->members[m].name && x->name && strcmp(t->members[m].name, x->name) == 0) {
            *k = m;
            return true;
        }
    char msg[160];
    snprintf(msg, sizeof(msg), "no member named '%s' in %s",
             x->name ? x->name : "?", t->tag ? t->tag : "this struct/union");
    iw_error(w, x, msg);
    return false;
}

/* A designation D in the brace list of T at OFF (C 6.7.9p17-18).  Its
 * designators name a path of subobjects; its value initializes the last, and
 * initialization continues forward from there -- innermost aggregate first --
 * up to the list's own level, where the caller continues.  Returns the index
 * the first designator names in T, or -1. */
#define IW_MAX_DESIGNATORS 32
static int iw_designation(const init_walk_t *w, iw_cursor_t *c, const cc_ast_t *d,
                          const cc_type_t *t, int off) {
    struct { const cc_type_t *agg; int off; int k; } path[IW_MAX_DESIGNATORS];
    int depth = 0;
    const cc_type_t *cur = t;
    int cur_off = off;
    const cc_member_t *bf = NULL;
    const cc_ast_t *value = NULL;
    for (const cc_ast_t *x = d;;) {
        int k;
        if (!iw_resolve(w, x, cur, &k)) return -1;
        if (depth == IW_MAX_DESIGNATORS) {
            iw_error(w, x, "too many designators");
            return -1;
        }
        const cc_type_t *sub;
        int soff;
        if (!iw_sub(cur, k, &sub, &soff, &bf)) return -1;
        path[depth].agg = cur;
        path[depth].off = cur_off;
        path[depth].k = k;
        depth++;
        cur = sub;
        cur_off += soff;
        const cc_ast_t *v = x->left;
        if (v && v->kind == AST_INIT_LIST && v->desig_chain && v->child_count == 1 &&
            v->children[0] && v->children[0]->kind == AST_DESIG_INIT) {
            x = v->children[0];
            continue;
        }
        value = v;
        break;
    }
    if (value) {
        c->pending = value;
        iw_object(w, c, cur, cur_off, bf);
        c->pending = NULL;
    }
    for (int j = depth - 1; j >= 1; j--)
        iw_fill(w, c, path[j].agg, path[j].off, iw_after(path[j].agg, path[j].k));
    return path[0].k;
}

/* A brace-enclosed LIST for the object of type T at OFF.  Returns one more
 * than the largest index it initializes when T is an array, else 0. */
static int iw_list(const init_walk_t *w, const cc_ast_t *list, const cc_type_t *t,
                   int off, const cc_member_t *bf) {
    if (!list || !t) return 0;
    if (!iw_aggregate(t)) {
        /* A scalar in braces takes exactly one element (C 6.7.9p11). */
        if (list->child_count == 0) return 0;
        if (list->child_count > 1)
            iw_error(w, list->children[1], "too many initializers");
        const cc_ast_t *e = list->children[0];
        if (!e) return 0;
        if (e->kind == AST_DESIG_INIT)
            iw_error(w, e, e->op == TOK_LBRACKET
                ? "array designator for an object that is not an array"
                : "member designator for an object that is not a struct or union");
        else if (e->kind == AST_INIT_LIST)
            iw_list(w, e, t, off, bf);
        else
            iw_leaf(w, e, t, off, bf);
        return 0;
    }
    /* char s[] = { "abc" }: the braces may enclose the string. */
    if (iw_char_array(t) && list->child_count == 1 && list->children[0] &&
        list->children[0]->kind == AST_STRING_LIT) {
        iw_string(w, list->children[0], t, off);
        return list->children[0]->str_len + 1;
    }
    iw_cursor_t c = { list, 0, NULL };
    int k = iw_first(t);
    int extent = 0;
    while (iw_peek(&c)) {
        if (iw_at_designation(&c)) {
            const cc_ast_t *d = iw_peek(&c);
            iw_advance(&c);
            int top = iw_designation(w, &c, d, t, off);
            if (top >= 0) {
                if (t->kind == TYPE_ARRAY && top + 1 > extent) extent = top + 1;
                k = iw_after(t, top);
            }
            continue;
        }
        const cc_type_t *sub;
        int soff;
        const cc_member_t *sbf;
        if (!iw_sub(t, k, &sub, &soff, &sbf)) {
            iw_error(w, iw_peek(&c), "too many initializers");
            return extent;
        }
        iw_object(w, &c, sub, off + soff, sbf);
        if (t->kind == TYPE_ARRAY && k + 1 > extent) extent = k + 1;
        k = iw_after(t, k);
    }
    return extent;
}

/* The walk of INIT against TYPE, from the object's start. */
static int iw_walk(const init_walk_t *w, const cc_ast_t *init, const cc_type_t *type) {
    if (!init || !type) return 0;
    if (init->kind == AST_STRING_LIT && iw_char_array(type)) {
        iw_string(w, init, type, 0);
        return init->str_len + 1;
    }
    if (init->kind == AST_INIT_LIST)
        return iw_list(w, init, type, 0, NULL);
    iw_leaf(w, init, type, 0, NULL);
    return 0;
}

int cc_init_walk(const cc_ast_t *init, const cc_type_t *type,
                 cc_init_report_fn report, void *user) {
    init_walk_t w = { report, user, NULL };
    return iw_walk(&w, init, type);
}

/* Is this constant expression floating, in C's terms?  A float literal, a cast
 * to float/double, or arithmetic with a floating operand.  `1 / 4` stays an
 * integer expression (0) even inside a double initializer, as C requires. */
static bool const_expr_is_floating(const cc_ast_t *e) {
    if (!e) return false;
    switch (e->kind) {
        case AST_FLOAT_LIT:
            return true;
        case AST_CAST:
            return cc_type_is_floating(e->type);
        case AST_UNARY:
            return (e->op == TOK_MINUS || e->op == TOK_PLUS) && const_expr_is_floating(e->left);
        case AST_BINARY:
            return (e->op == TOK_PLUS || e->op == TOK_MINUS ||
                    e->op == TOK_STAR || e->op == TOK_SLASH) &&
                   (const_expr_is_floating(e->left) || const_expr_is_floating(e->right));
        case AST_TERNARY:
            return const_expr_is_floating(e->left) || const_expr_is_floating(e->right);
        default:
            return false;
    }
}

/* The floating counterpart of cc_eval_const_expr.  A static float or double
 * initializer is compile-time data, and folding it with the integer folder
 * stored `1.5f` as the integer 1 and `3` as a raw integer (a denormal float). */
static double cc_eval_const_float(const cc_ast_t *e) {
    if (!e) return 0.0;
    if (!const_expr_is_floating(e))
        return (double)cc_eval_const_expr(e);   /* integer subexpression, then convert */
    switch (e->kind) {
        case AST_FLOAT_LIT:
            return e->val.float_val;
        case AST_CAST:                          /* to float/double: the operand's value */
            return cc_eval_const_float(e->left);
        case AST_UNARY:
            return e->op == TOK_MINUS ? -cc_eval_const_float(e->left)
                                      : cc_eval_const_float(e->left);
        case AST_BINARY: {
            double l = cc_eval_const_float(e->left);
            double r = cc_eval_const_float(e->right);
            switch (e->op) {
                case TOK_PLUS:  return l + r;
                case TOK_MINUS: return l - r;
                case TOK_STAR:  return l * r;
                case TOK_SLASH: return r != 0.0 ? l / r : 0.0;
                default:        return 0.0;
            }
        }
        case AST_TERNARY:
            return cc_eval_const_expr(e->cond) ? cc_eval_const_float(e->left)
                                               : cc_eval_const_float(e->right);
        default:
            return 0.0;
    }
}

/* A floating constant in the float model's STORAGE format, little-endian, into
 * out[0..type->size): SANE stores IEEE single (4) / double (8); -ffixed stores
 * the 16.16 value (fraction word, then integer word), a double holding it in its
 * low four bytes with zero above -- the formats the ~S2X/~X2S/~D2X/~X2D load and
 * store conversions use.  The 16.16 conversion truncates, as PC_LDC's does. */
static void encode_float_storage(const cg_builder_t *b, double v, const cc_type_t *t,
                                 uint8_t *out) {
    int size = t->size;
    memset(out, 0, (size_t)size);
    if (cg_builder_fixed_point(b)) {
        uint32_t fx = (uint32_t)(int32_t)(v * 65536.0);
        for (int i = 0; i < 4 && i < size; i++) out[i] = (uint8_t)(fx >> (8 * i));
    } else if (t->kind == TYPE_FLOAT) {
        float f = (float)v;
        uint32_t u;
        memcpy(&u, &f, sizeof u);
        for (int i = 0; i < 4 && i < size; i++) out[i] = (uint8_t)(u >> (8 * i));
    } else {
        uint64_t u;
        memcpy(&u, &v, sizeof u);
        for (int i = 0; i < 8 && i < size; i++) out[i] = (uint8_t)(u >> (8 * i));
    }
}

/* A scalar static float/double: its storage bytes, as a byte image. */
static void decl_float_global(sema_ctx_t *ctx, const char *name, const cc_type_t *type,
                              const cc_ast_t *init) {
    uint8_t buf[8];
    int32_t vals[8];
    int size = type->size > 8 ? 8 : type->size;
    if (!static_value_constant(init))       /* CC-79 */
        static_not_constant(ctx, init);
    encode_float_storage(ctx->builder, cc_eval_const_float(init), type, buf);
    for (int i = 0; i < size; i++) vals[i] = buf[i];
    cg_decl_global_array_init(ctx->builder, name, CG_TYPE_BYTE, 1, vals, size);
}

/*===========================================================================
 * Aggregate Initializer Helpers
 *
 * emit_local_init_list:  recursive local struct/array init (runtime stores)
 * flatten_global_init:   recursive global struct/array init (compile-time bytes)
 *===========================================================================*/

/* Store a just-emitted initializer value (top of stack) into an aggregate leaf,
 * converting it from the value's own type to the destination element type first.
 * Without the convert, `long a[]={0x22}` pushes a 2-byte WORD but the LONG store
 * pops 4 bytes. Uses cc_typeof_expr as the NULL-type fallback (a subscript or
 * binary initializer carries no materialized ->type), same as AST_CAST/sizeof. */
static void cg_emit_init_leaf_store(sema_ctx_t *ctx, cc_ast_t *val,
                                    const cc_type_t *mem_type) {
    cg_type_t dst = cc_to_cg_type(mem_type);
    cc_type_t *vt = val ? (val->type ? val->type : cc_typeof_expr(val)) : NULL;
    cg_type_t src = vt ? cc_to_cg_type(vt) : dst;
    if (mem_type && mem_type->kind == TYPE_BOOL)
        emit_scalar_to_bool(ctx, src);
    else if (src != dst)
        cg_emit_convert(ctx->builder, src, dst);
    /* A float/double element is stored as single/double (4/8 bytes): narrow
     * from the compute format, or the 10-byte store overruns the next element. */
    cg_type_t st = cc_to_cg_storage_type(mem_type);
    if (st != dst)
        cg_emit_convert(ctx->builder, dst, st);
    cg_emit_store_indirect(ctx->builder, st);
}

/* R17: copy a string literal into a char[] member/element at var-relative off. */
static void emit_local_char_array_string(sema_ctx_t *ctx, const cc_ast_t *str,
                                         const cc_type_t *arr, int off) {
    const char *s = str ? str->val.str_val : NULL;
    int slen = s ? str->str_len : 0;
    int cap = (arr && arr->array_size > 0) ? arr->array_size : slen + 1;
    for (int k = 0; k < cap; k++) {
        cg_emit_addr_local(ctx->builder, off + k);
        cg_emit_ldc_word(ctx->builder, (int16_t)(k < slen ? (unsigned char)s[k] : 0));
        cg_emit_store_indirect(ctx->builder, CG_TYPE_BYTE);
    }
}

/* The automatic sink (CC-14).  A first walk only records which bytes the
 * initializer stores; every other byte of the object is zeroed (C 6.7.9p21:
 * what an initializer list leaves out is initialized as if static), then a
 * second walk emits the stores.  A bit-field leaf does not cover its unit, so
 * the unit is zeroed first and then read-modify-written like an assignment. */
typedef struct {
    init_sink_t base;
    sema_ctx_t *ctx;
    int var_offset;             /* the object's frame offset */
    uint8_t *covered;
    int size;
    bool emit;
} auto_sink_t;

static void auto_cover(auto_sink_t *s, int off, int n) {
    for (int b = 0; b < n; b++)
        if (off + b >= 0 && off + b < s->size) s->covered[off + b] = 1;
}

static void auto_leaf(init_sink_t *base, const cc_ast_t *value, const cc_type_t *type,
                      int off, const cc_member_t *bf) {
    auto_sink_t *s = (auto_sink_t *)base;
    sema_ctx_t *ctx = s->ctx;
    if (!s->emit) {
        if (!bf) auto_cover(s, off, type->size);
        return;
    }
    cc_ast_t *v = (cc_ast_t *)value;
    int addr = s->var_offset + off;
    if (bf) {
        cg_emit_addr_local(ctx->builder, addr);
        emit_bitfield_store(ctx, bf, v);
        return;
    }
    if (cc_type_is_struct_or_union(type)) {
        /* a whole member from an expression of its type: a block copy */
        if (v->kind == AST_CALL) {
            sema_error(ctx, v, "initialization from a by-value struct result is not "
                               "supported; assign through an out-pointer (e.g. f(&dst))");
            return;
        }
        cg_emit_addr_local(ctx->builder, addr);
        emit_struct_source(ctx, v);
        cg_emit_block_move(ctx->builder, type->size);
        return;
    }
    cg_emit_addr_local(ctx->builder, addr);
    emit_expression(ctx, v);
    cg_emit_init_leaf_store(ctx, v, type);
}

static void auto_string(init_sink_t *base, const cc_ast_t *str, const cc_type_t *arr, int off) {
    auto_sink_t *s = (auto_sink_t *)base;
    int cap = arr->array_size > 0 ? arr->array_size : str->str_len + 1;
    if (!s->emit) {
        auto_cover(s, off, cap);
        return;
    }
    emit_local_char_array_string(s->ctx, str, arr, s->var_offset + off);
}

/* Initialize the automatic object of TYPE at frame offset VAR_OFFSET from INIT
 * (a brace list, or a string literal for a character array). */
static void auto_init(sema_ctx_t *ctx, const cc_ast_t *init, const cc_type_t *type,
                      int var_offset) {
    int size = type ? type->size : 0;
    auto_sink_t s = { { auto_leaf, auto_string }, ctx, var_offset,
                      calloc(size > 0 ? (size_t)size : 1, 1), size, false };
    if (!s.covered) return;
    init_walk_t w = { NULL, NULL, &s.base };
    iw_walk(&w, init, type);
    for (int i = 0; i < size; ) {
        if (s.covered[i]) { i++; continue; }
        bool pair = i + 1 < size && !s.covered[i + 1];
        cg_emit_addr_local(ctx->builder, var_offset + i);
        cg_emit_ldc_word(ctx->builder, 0);
        cg_emit_store_indirect(ctx->builder, pair ? CG_TYPE_WORD : CG_TYPE_BYTE);
        i += pair ? 2 : 1;
    }
    s.emit = true;
    iw_walk(&w, init, type);
    free(s.covered);
}

/*===========================================================================
 * Address constants in static initializers (GSnux R0 (4))
 *
 * ISO C 6.6p9: an address constant is the address of an object or function
 * with static storage duration, plus or minus an integer constant expression.
 * cc_eval_const_expr() only knows integers, so `static int (*fp)(int) = inc;`
 * was emitted as 0, `static char *bp = buf + 2;` as 2, and a table of string
 * pointers as zeros.  These helpers resolve such an initializer to a label and
 * an addend; the caller records it with cg_decl_global_reloc(), which emits
 * `DC I4'label+addend'` for the linker to relocate.
 *===========================================================================*/


#define CC_MAX_INIT_RELOCS 512

typedef struct {
    sema_ctx_t *ctx;
    int count;
    struct {
        int offset;
        int size;
        char sym[128];
        int32_t addend;
    } r[CC_MAX_INIT_RELOCS];
} init_relocs_t;


/* The binary operators cc_eval_const_expr() folds. */
static bool const_binop_folds(cc_token_type_t op) {
    switch (op) {
        case TOK_PLUS: case TOK_MINUS: case TOK_STAR: case TOK_SLASH: case TOK_PERCENT:
        case TOK_AMP: case TOK_PIPE: case TOK_CARET: case TOK_LSHIFT: case TOK_RSHIFT:
        case TOK_EQ_EQ: case TOK_BANG_EQ: case TOK_LT: case TOK_GT: case TOK_LT_EQ:
        case TOK_GT_EQ: case TOK_AND_AND: case TOK_OR_OR:
            return true;
        default:
            return false;
    }
}

/* An arithmetic constant expression (C 6.6p8) of the shapes
 * cc_eval_const_float() folds: what a cast to an integer type may take. */
static bool is_arith_const_expr(const cc_ast_t *e) {
    if (!e) return false;
    if (is_int_const_expr(e)) return true;
    switch (e->kind) {
        case AST_FLOAT_LIT:
            return true;
        case AST_UNARY:
            return (e->op == TOK_MINUS || e->op == TOK_PLUS) && is_arith_const_expr(e->left);
        case AST_BINARY:
            return (e->op == TOK_PLUS || e->op == TOK_MINUS ||
                    e->op == TOK_STAR || e->op == TOK_SLASH) &&
                   is_arith_const_expr(e->left) && is_arith_const_expr(e->right);
        case AST_TERNARY:
            return is_int_const_expr(e->cond) && is_arith_const_expr(e->left) &&
                   is_arith_const_expr(e->right);
        case AST_CAST:
            return e->type && cc_type_is_floating(e->type) && is_arith_const_expr(e->left);
        default:
            return false;
    }
}

static bool is_int_const_expr(const cc_ast_t *e) {
    if (!e) return false;
    switch (e->kind) {
        case AST_INT_LIT: case AST_CHAR_LIT:
        case AST_SIZEOF_TYPE: case AST_SIZEOF_EXPR:
            return true;
        case AST_IDENT:
            return e->sym && e->sym->kind == SYM_ENUM_CONST;
        case AST_UNARY:
            return (e->op == TOK_MINUS || e->op == TOK_TILDE ||
                    e->op == TOK_BANG || e->op == TOK_PLUS) &&
                   is_int_const_expr(e->left);
        case AST_BINARY:
            /* only the operators cc_eval_const_expr() folds: a comma was
             * "constant" and folded to 0, so `int a[(1, 2)]` had size 0 */
            if (!const_binop_folds(e->op)) return false;
            return is_int_const_expr(e->left) && is_int_const_expr(e->right);
        case AST_TERNARY:
            return is_int_const_expr(e->cond) && is_int_const_expr(e->left) &&
                   is_int_const_expr(e->right);
        case AST_CAST: {
            if (!e->type || e->type->kind == TYPE_POINTER) return false;
            if (is_int_const_expr(e->left)) return true;
            /* C 6.6p6: a floating constant cast to an integer type,
             * `(int)2.5`; and the classic offsetof, an absolute address cast
             * to an integer, `(size_t)&((struct R *)0)->m` (CC-17) */
            if (const_expr_is_floating(e->left) && is_arith_const_expr(e->left)) return true;
            addr_const_t a;
            return eval_abs_addr(NULL, e->left, &a);
        }
        default:
            return false;
    }
}

bool cc_is_int_const_expr(const cc_ast_t *e) {
    return is_int_const_expr(e);
}

/* CC-08: internal linkage.  A static function or file-scope object keeps its C
 * name but gets an assembly name unique to this translation unit, name~tag,
 * cached in sym->static_name (which the load, store and address paths already
 * use).  It was emitted as `EXPORT name`, so two files' `static int helper()`
 * collided at link time -- or, with duplicates allowed, one file's calls bound
 * to the other file's helper.  (Each function is its own segment, so a static
 * function still needs a global symbol; a unique one.) */
static const char *internal_name(sema_ctx_t *ctx, cc_symbol_t *sym, const char *name) {
    if (!sym || !name || sym->storage != STORAGE_STATIC) return name;
    if (sym->kind == SYM_VARIABLE && sym->scope_level > 0)
        return sym->static_name ? sym->static_name : name;   /* static local */
    if (!sym->static_name) {
        char buf[300];
        snprintf(buf, sizeof(buf), "%s~%s", name, ctx->tu_tag);
        sym->static_name = strdup(buf);
    }
    return sym->static_name;
}

/* An automatic variable: a block-scope variable that is neither `static`
 * (those have a static_name) nor `extern`.  A block-scope `extern int g;`
 * names the file-scope object, not a frame slot (ledger CC-68). */
static bool sym_is_auto_local(const cc_symbol_t *sym) {
    return sym && sym->kind == SYM_VARIABLE && sym->scope_level > 0 &&
           sym->storage != STORAGE_EXTERN;
}

/* The assembly label of an object or function with static storage, or NULL. */
static const char *static_label(sema_ctx_t *ctx, const cc_ast_t *id) {
    if (!id || id->kind != AST_IDENT || !id->sym) return NULL;
    cc_symbol_t *s = id->sym;
    if (s->kind == SYM_FUNCTION || (s->type && s->type->kind == TYPE_FUNCTION))
        return internal_name(ctx, s, id->name);
    if (s->kind != SYM_VARIABLE || s->is_param) return NULL;
    if (s->static_name) return s->static_name;          /* static local or file static */
    if (s->scope_level == 0 || s->storage == STORAGE_EXTERN)
        return internal_name(ctx, s, id->name);
    return NULL;                                          /* automatic */
}

static int pointee_size(const cc_type_t *t) {
    if (t && (t->kind == TYPE_POINTER || t->kind == TYPE_ARRAY) && t->base &&
        t->base->size > 0)
        return t->base->size;
    return 1;   /* void * and unknown step by 1, GNU's sizeof(void) */
}

static bool eval_addr_const(sema_ctx_t *ctx, const cc_ast_t *e, addr_const_t *out);
static void emit_static_storage(sema_ctx_t *ctx, const char *gname, const cc_ast_t *node);

/* Ledger CC-73.  A compound literal in a static initializer has static
 * storage (C99 6.5.2.5p5): it is an anonymous object of its own, emitted once
 * under a per-unit name, and its address is a constant.  It had none, so
 * `struct q *gp = &(struct q){3, 4};` was a null pointer. */
static const char *static_compound_literal(sema_ctx_t *ctx, const cc_ast_t *e) {
    if (!ctx || !e || !e->type) return NULL;
    for (int i = 0; i < ctx->cl_count; i++)
        if (ctx->cl_nodes[i] == e) return ctx->cl_names[i];
    if (ctx->cl_count >= (int)(sizeof(ctx->cl_nodes) / sizeof(ctx->cl_nodes[0]))) {
        sema_error(ctx, e, "too many compound literals in static initializers");
        return NULL;
    }
    int k = ctx->cl_count++;
    ctx->cl_nodes[k] = e;
    snprintf(ctx->cl_names[k], sizeof(ctx->cl_names[k]), "_CL%d~%s", k, ctx->tu_tag);
    cc_ast_t obj = *e;                      /* an object: TYPE initialized by INIT */
    obj.kind = AST_VAR_DECL;
    obj.init = e->left;
    obj.name = ctx->cl_names[k];
    obj.sym = NULL;
    emit_static_storage(ctx, ctx->cl_names[k], &obj);
    return ctx->cl_names[k];
}

/* The address of an lvalue with static storage. */
static bool eval_lvalue_addr(sema_ctx_t *ctx, const cc_ast_t *e, addr_const_t *out) {
    if (!e) return false;
    switch (e->kind) {
        case AST_IDENT: {
            const char *lab = static_label(ctx, e);
            if (!lab) return false;
            snprintf(out->sym, sizeof(out->sym), "%s", lab);
            out->addend = 0;
            return true;
        }
        case AST_STRING_LIT:
            return eval_addr_const(ctx, e, out);
        case AST_SUBSCRIPT: {
            cc_type_t *bt = e->left ? (e->left->type ? e->left->type
                                                     : cc_typeof_expr((cc_ast_t *)e->left)) : NULL;
            if (!is_int_const_expr(e->right)) return false;
            bool ok = (bt && bt->kind == TYPE_ARRAY) ? eval_lvalue_addr(ctx, e->left, out)
                                                     : eval_addr_const(ctx, e->left, out);
            if (!ok) return false;
            out->addend += cc_eval_const_expr(e->right) * pointee_size(bt);
            return true;
        }
        case AST_MEMBER:
        case AST_ARROW: {
            cc_type_t *bt = e->left ? (e->left->type ? e->left->type
                                                     : cc_typeof_expr((cc_ast_t *)e->left)) : NULL;
            bool ok = (e->kind == AST_MEMBER) ? eval_lvalue_addr(ctx, e->left, out)
                                              : eval_addr_const(ctx, e->left, out);
            if (!ok) return false;
            if (e->kind == AST_ARROW && bt &&
                (bt->kind == TYPE_POINTER || bt->kind == TYPE_ARRAY))
                bt = bt->base;
            cc_member_t *m = (bt && e->name) ? cc_type_find_member(bt, e->name) : NULL;
            if (!m) return false;
            out->addend += m->offset;
            return true;
        }
        case AST_DEREF:
            return eval_addr_const(ctx, e->left, out);
        case AST_COMPOUND_LIT: {
            const char *lab = ctx && !ctx->in_function ? static_compound_literal(ctx, e) : NULL;
            if (!lab) return false;
            snprintf(out->sym, sizeof(out->sym), "%s", lab);
            out->addend = 0;
            return true;
        }
        default:
            return false;
    }
}

/* An expression whose value is an address constant. */
static bool eval_addr_const(sema_ctx_t *ctx, const cc_ast_t *e, addr_const_t *out) {
    if (!e) return false;
    switch (e->kind) {
        case AST_CAST:
            if (e->type && e->type->kind != TYPE_POINTER && e->type->size < 4)
                return false;               /* an address cannot fit */
            return eval_addr_const(ctx, e->left, out);
        case AST_STRING_LIT: {
            const char *s = e->val.str_val ? e->val.str_val : "";
            int id = cg_decl_string(ctx->builder, s, e->val.str_val ? e->str_len : 0);
            if (id < 0) return false;
            snprintf(out->sym, sizeof(out->sym), "_S%d", id);
            out->addend = 0;
            return true;
        }
        case AST_IDENT: {
            /* A function designator or an array decays to its address. */
            const cc_type_t *t = e->sym ? e->sym->type : NULL;
            if (!t || (t->kind != TYPE_FUNCTION && t->kind != TYPE_ARRAY)) return false;
            return eval_lvalue_addr(ctx, e, out);
        }
        case AST_ADDR_OF:
            return eval_lvalue_addr(ctx, e->left, out);
        case AST_BINARY: {
            if (e->op != TOK_PLUS && e->op != TOK_MINUS) return false;
            cc_type_t *lt = e->left ? (e->left->type ? e->left->type
                                                     : cc_typeof_expr((cc_ast_t *)e->left)) : NULL;
            cc_type_t *rt = e->right ? (e->right->type ? e->right->type
                                                       : cc_typeof_expr((cc_ast_t *)e->right)) : NULL;
            if (is_int_const_expr(e->right) && eval_addr_const(ctx, e->left, out)) {
                int32_t k = cc_eval_const_expr(e->right) * pointee_size(lt);
                out->addend += (e->op == TOK_PLUS) ? k : -k;
                return true;
            }
            if (e->op == TOK_PLUS && is_int_const_expr(e->left) &&
                eval_addr_const(ctx, e->right, out)) {
                out->addend += cc_eval_const_expr(e->left) * pointee_size(rt);
                return true;
            }
            return false;
        }
        case AST_TERNARY:
            if (!is_int_const_expr(e->cond)) return false;
            return eval_addr_const(ctx, cc_eval_const_expr(e->cond) ? e->left : e->right, out);
        case AST_COMPOUND_LIT:
            /* an array literal decays to its address (CC-73) */
            if (!e->type || e->type->kind != TYPE_ARRAY) return false;
            return eval_lvalue_addr(ctx, e, out);
        default:
            return false;
    }
}

/* An absolute address: an integer constant cast to a pointer, as in offsetof's
 * classic spelling `&((struct R *)0)->l`.  It has no label (sym ""), so it is
 * never a relocation; static_int_init() turns it back into an integer. */
static bool eval_abs_addr(sema_ctx_t *ctx, const cc_ast_t *e, addr_const_t *out) {
    if (!e) return false;
    if (e->kind == AST_CAST && e->type && e->type->kind == TYPE_POINTER &&
        is_int_const_expr(e->left)) {
        out->sym[0] = '\0';
        out->addend = cc_eval_const_expr(e->left);
        return true;
    }
    switch (e->kind) {
        case AST_ADDR_OF: {
            const cc_ast_t *lv = e->left;
            if (!lv || (lv->kind != AST_ARROW && lv->kind != AST_MEMBER &&
                        lv->kind != AST_SUBSCRIPT)) return false;
            /* walk the member/subscript chain down to its absolute base */
            int32_t add = 0;
            while (lv && (lv->kind == AST_MEMBER || lv->kind == AST_SUBSCRIPT)) {
                cc_type_t *bt = lv->left ? (lv->left->type ? lv->left->type
                                                           : cc_typeof_expr((cc_ast_t *)lv->left)) : NULL;
                if (lv->kind == AST_MEMBER) {
                    cc_member_t *m = (bt && lv->name) ? cc_type_find_member(bt, lv->name) : NULL;
                    if (!m) return false;
                    add += m->offset;
                } else {
                    if (!is_int_const_expr(lv->right) || !bt || bt->kind != TYPE_ARRAY) return false;
                    add += cc_eval_const_expr(lv->right) * pointee_size(bt);
                }
                lv = lv->left;
            }
            if (!lv || lv->kind != AST_ARROW) return false;
            cc_type_t *pt = lv->left ? (lv->left->type ? lv->left->type
                                                       : cc_typeof_expr((cc_ast_t *)lv->left)) : NULL;
            if (!pt || pt->kind != TYPE_POINTER || !pt->base) return false;
            cc_member_t *m = lv->name ? cc_type_find_member(pt->base, lv->name) : NULL;
            if (!m || !eval_abs_addr(ctx, lv->left, out)) return false;
            out->addend += m->offset + add;
            return true;
        }
        case AST_CAST:
            if (e->type && e->type->kind != TYPE_POINTER) return false;
            return eval_abs_addr(ctx, e->left, out);
        default:
            return false;
    }
}

/* An integer static initializer.  cc_eval_const_expr() knows only integers, so
 * two kinds of address arithmetic folded to 0, silently, in every mode (found
 * by the ORCA/Opus corpus check; build-baseline too):
 *   - the difference of two address constants into the same object,
 *     `(char *)&r1.l - (char *)&r1`, `&ra[2] - &ra[0]`;
 *   - an absolute address cast to an integer, `(int)&((struct R *)0)->l`. */
/* Ledger CC-79.  A static object's initializer is a constant (C99 6.7.8p4):
 * an arithmetic constant expression, possibly cast (to a pointer too, as
 * `(char *)0`), when it is not an address constant.  Everything else folded
 * to 0 without a word: `int n = k;`, `static int *p = &auto_local;`, and a
 * compound literal in a function body, which is automatic (6.5.2.5p5). */
static bool static_value_constant(const cc_ast_t *e) {
    if (is_arith_const_expr(e)) return true;
    return e && e->kind == AST_CAST && static_value_constant(e->left);
}

static void static_not_constant(sema_ctx_t *ctx, const cc_ast_t *e) {
    if (ctx) sema_error(ctx, e, "initializer element is not a compile-time constant");
}

static int32_t static_int_init(sema_ctx_t *ctx, const cc_ast_t *e) {
    const cc_ast_t *x = e;
    while (x && x->kind == AST_CAST && x->type && x->type->kind != TYPE_POINTER &&
           !is_int_const_expr(x))
        x = x->left;                       /* (int)(p - q), (long)&abs->m */
    if (x && x != e && x->kind != AST_BINARY) {
        addr_const_t a;
        if (eval_abs_addr(ctx, x, &a)) return a.addend;
    }
    if (x && x->kind == AST_BINARY && x->op == TOK_MINUS &&
        !is_int_const_expr(x->right)) {
        addr_const_t a, b;
        memset(&a, 0, sizeof(a)); memset(&b, 0, sizeof(b));
        bool la = eval_addr_const(ctx, x->left, &a) || eval_abs_addr(ctx, x->left, &a);
        bool lb = eval_addr_const(ctx, x->right, &b) || eval_abs_addr(ctx, x->right, &b);
        if (la && lb && strcmp(a.sym, b.sym) == 0) {
            cc_type_t *lt = x->left->type ? x->left->type : cc_typeof_expr((cc_ast_t *)x->left);
            int step = pointee_size(lt);
            return (a.addend - b.addend) / (step > 0 ? step : 1);
        }
    }
    if (!static_value_constant(e)) {
        static_not_constant(ctx, e);
        return 0;
    }
    return cc_eval_const_expr(e);
}

/* Record an address-constant leaf of an aggregate initializer. */
static bool init_reloc_leaf(init_relocs_t *rel, const cc_ast_t *init,
                            const cc_type_t *type, int byte_off) {
    if (!rel || !type) return false;
    bool addr_shaped = type->kind == TYPE_POINTER ||
        ((type->kind == TYPE_LONG || type->kind == TYPE_INT) && type->size >= 4);
    if (!addr_shaped) return false;
    addr_const_t ac;
    if (!eval_addr_const(rel->ctx, init, &ac)) return false;
    if (rel->count >= CC_MAX_INIT_RELOCS) {
        fprintf(stderr, "error: too many address constants in one initializer\n");
        return true;
    }
    rel->r[rel->count].offset = byte_off;
    rel->r[rel->count].size = type->size;
    snprintf(rel->r[rel->count].sym, sizeof(rel->r[rel->count].sym), "%s", ac.sym);
    rel->r[rel->count].addend = ac.addend;
    rel->count++;
    return true;
}

/* Attach recorded address constants to the global just declared. */
static void init_relocs_emit(sema_ctx_t *ctx, const init_relocs_t *rel) {
    for (int i = 0; rel && i < rel->count; i++)
        cg_decl_global_reloc(ctx->builder, rel->r[i].offset, rel->r[i].size,
                             rel->r[i].sym, rel->r[i].addend);
}

/* A scalar global or static: if its initializer is an address constant, declare
 * it as a relocated address and return true. */
static bool decl_scalar_addr_global(sema_ctx_t *ctx, const char *name, cg_type_t cgt,
                                    const cc_type_t *type, int size, const cc_ast_t *init) {
    bool addr_shaped = type && (type->kind == TYPE_POINTER ||
        ((type->kind == TYPE_LONG || type->kind == TYPE_INT) && type->size >= 4));
    if (!addr_shaped || !init) return false;
    addr_const_t ac;
    if (!eval_addr_const(ctx, init, &ac)) return false;
    cg_decl_global_init(ctx->builder, name, cgt, size, 0);
    cg_decl_global_reloc(ctx->builder, 0, size, ac.sym, ac.addend);
    return true;
}

/* The static sink (CC-14): the object's initial bytes, and its address
 * constants as relocations.  Every leaf is written at its own width -- eight
 * bytes for a long long, where the old flattener stopped at four. */
typedef struct {
    init_sink_t base;
    sema_ctx_t *ctx;
    uint8_t *buf;
    int size;
    init_relocs_t *rel;
} static_sink_t;

static void static_put(static_sink_t *s, int off, uint64_t v, int n) {
    for (int b = 0; b < n; b++)
        if (off + b >= 0 && off + b < s->size)
            s->buf[off + b] = (uint8_t)(v >> (8 * b));
}

static uint64_t static_get(const static_sink_t *s, int off, int n) {
    uint64_t v = 0;
    for (int b = 0; b < n; b++)
        if (off + b >= 0 && off + b < s->size)
            v |= (uint64_t)s->buf[off + b] << (8 * b);
    return v;
}

/* A 64-bit constant, folded in 64 bits; address arithmetic goes through the
 * 32-bit rules of static_int_init. */
static int64_t static_int64_init(sema_ctx_t *ctx, const cc_ast_t *e) {
    if (is_int_const_expr(e) || const_expr_is_floating(e)) return cc_eval_const_expr64(e);
    return (int64_t)static_int_init(ctx, e);
}

static void static_leaf(init_sink_t *base, const cc_ast_t *value, const cc_type_t *type,
                        int off, const cc_member_t *bf) {
    static_sink_t *s = (static_sink_t *)base;
    if (bf) {
        int bits = bf->bit_offset + bf->bit_width;
        int unit = bits <= 8 ? 1 : bits <= 16 ? 2 : 4;
        uint64_t mask = (((uint64_t)1 << bf->bit_width) - 1) << bf->bit_offset;
        uint64_t v = type->kind == TYPE_BOOL ? (uint64_t)(static_int_init(s->ctx, value) != 0)
                                             : (uint64_t)(uint32_t)static_int_init(s->ctx, value);
        static_put(s, off, (static_get(s, off, unit) & ~mask) | ((v << bf->bit_offset) & mask), unit);
        return;
    }
    if (cc_type_is_struct_or_union(type)) {
        sema_error(s->ctx, value, "initializer element is not a compile-time constant");
        return;
    }
    if (init_reloc_leaf(s->rel, value, type, off)) return;
    if (cc_type_is_floating(type)) {
        uint8_t fb[8] = { 0 };
        if (!static_value_constant(value)) {
            static_not_constant(s->ctx, value);
            return;
        }
        encode_float_storage(s->ctx->builder, cc_eval_const_float(value), type, fb);
        for (int b = 0; b < type->size && b < 8; b++) static_put(s, off + b, fb[b], 1);
        return;
    }
    if (type->kind == TYPE_BOOL) {
        static_put(s, off, static_int_init(s->ctx, value) != 0, type->size);
        return;
    }
    if (type->size > 4) {
        static_put(s, off, (uint64_t)static_int64_init(s->ctx, value), type->size < 8 ? type->size : 8);
        return;
    }
    static_put(s, off, (uint64_t)(uint32_t)static_int_init(s->ctx, value), type->size);
}

static void static_string(init_sink_t *base, const cc_ast_t *str, const cc_type_t *arr, int off) {
    static_sink_t *s = (static_sink_t *)base;
    const char *bytes = str->val.str_val;
    int len = bytes ? str->str_len : 0;
    int cap = arr->array_size > 0 ? arr->array_size : len + 1;
    for (int k = 0; k < cap; k++)
        static_put(s, off + k, k < len ? (unsigned char)bytes[k] : 0, 1);
}

/* The initial bytes of a static object of TYPE (SIZE bytes, zeroed) from INIT. */
static void static_image(sema_ctx_t *ctx, const cc_ast_t *init, const cc_type_t *type,
                         uint8_t *buf, int size, init_relocs_t *rel) {
    static_sink_t s = { { static_leaf, static_string }, ctx, buf, size, rel };
    init_walk_t w = { NULL, NULL, &s.base };
    iw_walk(&w, init, type);
}

/* CC-18: a `case` or `default` label may label any statement of the switch
 * body at any depth (C 6.8.4.2p2) -- inside a block, an `if`, a loop (Duff's
 * device), or another label (`case 1: case 2:`).  Only the body's top-level
 * statements were looked at, so every other label was never dispatched to:
 * `case 1: case 2: return 5;` returned past the switch for 2, and a switch
 * whose body is a single labelled statement dispatched nothing.  Cases past
 * the 256th were dropped.  This walk finds them all, except inside a nested
 * switch, which owns its own; each value is converted to the promoted type
 * of the controlling expression (6.8.4.2p5), so a duplicate is one there. */
static void collect_switch_labels(sema_ctx_t *ctx, switch_labels_t *sw,
                                  const cc_ast_t *n, cg_type_t switch_type) {
    if (!n || n->kind == AST_SWITCH) return;
    if (n->kind == AST_CASE) {
        /* Ledger CC-69: folded in 64 bits and reduced to the controlling
         * type's width; a 32-bit fold made `case 0x100000002LL` a 2. */
        int64_t v = cc_eval_const_expr64(n->left);
        int ssz = cg_type_size(switch_type);
        bool uns = cg_type_is_unsigned(switch_type);
        if (ssz <= 2)
            v = uns ? (int64_t)(uint16_t)v : (int64_t)(int16_t)v;
        else if (ssz <= 4)
            v = uns ? (int64_t)(uint32_t)v : (int64_t)(int32_t)v;
        for (int i = 0; i < sw->count; i++) {
            if (sw->values[i] == v) {
                char msg[96];
                if (uns && v < 0)
                    snprintf(msg, sizeof(msg), "duplicate case value %llu",
                             (unsigned long long)v);
                else
                    snprintf(msg, sizeof(msg), "duplicate case value %lld", (long long)v);
                sema_error(ctx, n, msg);
                break;
            }
        }
        if (sw->count == sw->cap) {
            sw->cap = sw->cap ? sw->cap * 2 : 16;
            sw->nodes = realloc(sw->nodes, sw->cap * sizeof(*sw->nodes));
            sw->values = realloc(sw->values, sw->cap * sizeof(*sw->values));
            sw->labels = realloc(sw->labels, sw->cap * sizeof(*sw->labels));
        }
        sw->nodes[sw->count] = n;
        sw->values[sw->count] = v;
        sw->labels[sw->count] = cg_new_label(ctx->builder);
        sw->count++;
    } else if (n->kind == AST_DEFAULT) {
        if (sw->default_node)
            sema_error(ctx, n, "multiple default labels in one switch");
        else
            sw->default_node = n;
        sw->default_label = cg_new_label(ctx->builder);
    }
    collect_switch_labels(ctx, sw, n->left, switch_type);
    collect_switch_labels(ctx, sw, n->right, switch_type);
    collect_switch_labels(ctx, sw, n->cond, switch_type);
    collect_switch_labels(ctx, sw, n->init, switch_type);
    collect_switch_labels(ctx, sw, n->step, switch_type);
    collect_switch_labels(ctx, sw, n->body, switch_type);
    for (int i = 0; i < n->child_count; i++)
        collect_switch_labels(ctx, sw, n->children[i], switch_type);
}

/* The code label of case node N of the innermost switch, or -1. */
static int switch_case_label(const switch_labels_t *sw, const cc_ast_t *n) {
    for (int i = 0; sw && i < sw->count; i++)
        if (sw->nodes[i] == n) return sw->labels[i];
    return -1;
}

/*===========================================================================
 * Expression Emission
 *
 * Each expression function pushes its result onto the p-code stack.
 *===========================================================================*/

static pcode_t binop_pcode(cc_token_type_t op, cg_type_t type) {
    bool is_quad = cg_type_is_quad_sized(type);
    bool is_long = cg_type_is_long_sized(type);
    bool is_unsigned = cg_type_is_unsigned(type);
    bool is_float = cg_type_is_float(type);

    switch (op) {
        case TOK_PLUS:
            if (is_float) return PC_ADR;
            if (is_quad) return PC_ADQ;
            return is_long ? PC_ADL : PC_ADI;
        case TOK_MINUS:
            if (is_float) return PC_SBR;
            if (is_quad) return PC_SBQ;
            return is_long ? PC_SBL : PC_SBI;
        case TOK_STAR:
            if (is_float) return PC_MPR;
            if (is_quad) return is_unsigned ? PC_UMQ : PC_MPQ;
            if (is_long) return is_unsigned ? PC_UML : PC_MPL;
            return is_unsigned ? PC_UMI : PC_MPI;
        case TOK_SLASH:
            if (is_float) return PC_DVR;
            if (is_quad) return is_unsigned ? PC_UDQ : PC_DVQ;
            if (is_long) return is_unsigned ? PC_UDL : PC_DVL;
            return is_unsigned ? PC_UDI : PC_DVI;
        case TOK_PERCENT:
            if (is_quad) return is_unsigned ? PC_UQM : PC_MDQ;
            if (is_long) return is_unsigned ? PC_ULM : PC_MDL;
            return is_unsigned ? PC_UIM : PC_MOD;
        case TOK_AMP:      return is_quad ? PC_BNQ : is_long ? PC_BNL : PC_BAD;
        case TOK_PIPE:     return is_quad ? PC_BOQ : is_long ? PC_BOL : PC_BIO;
        case TOK_CARET:    return is_quad ? PC_BXQ : is_long ? PC_BXL : PC_BXR;
        case TOK_LSHIFT:   return is_quad ? PC_SLQ : is_long ? PC_SLL : PC_SHL;
        case TOK_RSHIFT:
            if (is_quad) return is_unsigned ? PC_SRQ : PC_SAQ;
            if (is_long) return is_unsigned ? PC_SLR : PC_SAR;
            return is_unsigned ? PC_SHR : PC_ASR;
        case TOK_AND_AND:  return PC_LND;
        case TOK_OR_OR:    return PC_LOR;
        case TOK_EQ_EQ:    return PC_EQU;
        case TOK_BANG_EQ:  return PC_NEQ;
        case TOK_LT:       return PC_LES;
        case TOK_GT:       return PC_GRT;
        case TOK_LT_EQ:    return PC_LEQ;
        case TOK_GT_EQ:    return PC_GEQ;
        default:           return PC_NOP;
    }
}

/* GSnux R0 (1)(2): pointer +/- integer, in 32-bit arithmetic.
 *
 * On entry the stack holds the 4-byte pointer, then the integer operand at its
 * own cg width.  The operand is widened to 32 bits with its own signedness,
 * scaled by the element size in 32-bit arithmetic, and added to (or subtracted
 * from) the whole pointer, carrying into the bank.
 *
 * This replaces PC_IXA for subscripts and pointer arithmetic.  PC_IXA popped a
 * single 16-bit index and added it to the pointer's low word only, so a 32-bit
 * index (`t[i]` with `u32 i`, `p - k` with `unsigned long k`, `p + n` with a
 * `long` parameter) left its high word on the stack and derailed the caller; a
 * scaled offset over 64 KB was truncated by ~MUL16; and nothing carried into
 * the bank, so an array crossing a bank boundary was indexed wrongly.  Linux's
 * container_of, size_t subscripts and void-pointer arithmetic all hit it. */
static void emit_ptr_offset(sema_ctx_t *ctx, const cc_type_t *idx_t, int esz,
                            bool subtract) {
    cg_type_t icg = idx_t ? cc_to_cg_type(idx_t) : CG_TYPE_WORD;
    if (!cg_type_is_long_sized(icg))
        cg_emit_convert(ctx->builder, icg,
                        cg_type_is_unsigned(icg) ? CG_TYPE_ULONG : CG_TYPE_LONG);
    if (esz < 1) esz = 1;
    if ((esz & (esz - 1)) == 0) {
        /* A power of two scales inline by shifts inside PC_PXA. */
        cg_emit_ptr_offset(ctx->builder, esz, subtract);
    } else {
        cg_emit_ldc_long(ctx->builder, (int32_t)esz);
        cg_emit_binop(ctx->builder, PC_MPL, CG_TYPE_LONG);
        cg_emit_ptr_offset(ctx->builder, 1, subtract);
    }
}

/* Emit address of an lvalue (push address onto stack) */
/* An access to a volatile object marks the function, and libcg then keeps
 * every load in it (ledger CG-05). The object is volatile when the access's
 * type is, when a member's containing object is (C11 6.5.2.3p3), or for a
 * named object when its declared type is. Marking is conservative: `&v`
 * marks too. */
static bool access_is_volatile(const cc_ast_t *node) {
    for (; node; node = node->left) {
        const cc_type_t *t = node->type ? node->type
                                        : cc_typeof_expr((cc_ast_t *)node);
        if (t && t->is_volatile)
            return true;
        if (node->kind == AST_IDENT)
            return node->sym && node->sym->type && node->sym->type->is_volatile;
        if (node->kind == AST_ARROW) {
            const cc_type_t *p = node->left ? (node->left->type ? node->left->type
                                               : cc_typeof_expr(node->left)) : NULL;
            return p && p->base && p->base->is_volatile;
        }
        if (node->kind != AST_MEMBER)
            return false;
    }
    return false;
}

/* Ledger TST-21: libcg keeps only the loads of the objects named here, so
 * every other load in the function stays optimisable.  A named object is
 * passed as libcg addresses it: a global or static local by symbol, a
 * local or parameter by frame range. */
static void note_volatile_ident(sema_ctx_t *ctx, const cc_ast_t *id) {
    cc_symbol_t *sym = id->sym;
    if (!sym) {
        if (id->name) cg_function_note_volatile_global(ctx->builder, id->name);
        else cg_function_set_volatile(ctx->builder);
        return;
    }
    int size = sym->type && sym->type->size > 0 ? sym->type->size : 2;
    if (sym->static_name)
        cg_function_note_volatile_global(ctx->builder, sym->static_name);
    else if (sym->is_param)
        cg_function_note_volatile_param(ctx->builder, sym->offset, size);
    else if (sym_is_auto_local(sym))
        cg_function_note_volatile_local(ctx->builder, sym->offset, size);
    else
        cg_function_note_volatile_global(ctx->builder,
                                         internal_name(ctx, sym, id->name));
}

static void note_volatile_object(sema_ctx_t *ctx, const cc_ast_t *node);

/* A pointer expression a volatile access goes through: libcg folds an
 * address it can see (`&g`, an array that decays, either plus a constant)
 * into a direct access to that object, so every object whose address the
 * expression takes is noted.  Through any other pointer the access stays
 * indirect, and no native rule touches an indirect load. */
static void note_addressed_objects(sema_ctx_t *ctx, const cc_ast_t *e) {
    if (!e) return;
    if (e->kind == AST_ADDR_OF) {
        note_volatile_object(ctx, e->left);
        return;
    }
    if (e->kind == AST_IDENT) {
        const cc_type_t *t = e->type ? e->type : cc_typeof_expr((cc_ast_t *)e);
        if ((t && t->kind == TYPE_ARRAY) ||
            (e->sym && e->sym->type && e->sym->type->kind == TYPE_ARRAY))
            note_volatile_ident(ctx, e);
        return;
    }
    if (e->kind == AST_COMPOUND_LIT) {
        cg_function_set_volatile(ctx->builder);
        return;
    }
    note_addressed_objects(ctx, e->left);
    note_addressed_objects(ctx, e->right);
    note_addressed_objects(ctx, e->cond);
}

/* The object an lvalue designates, or every object it may. */
static void note_volatile_object(sema_ctx_t *ctx, const cc_ast_t *node) {
    if (!node) return;
    switch (node->kind) {
        case AST_IDENT:
            note_volatile_ident(ctx, node);
            break;
        case AST_MEMBER:
            note_volatile_object(ctx, node->left);
            break;
        case AST_SUBSCRIPT: {
            /* An array operand is the object; a pointer one is an address. */
            const cc_ast_t *ops[2] = { node->left, node->right };
            for (int k = 0; k < 2; k++) {
                const cc_ast_t *o = ops[k];
                if (!o) continue;
                const cc_type_t *t = o->type ? o->type : cc_typeof_expr((cc_ast_t *)o);
                if (t && t->kind == TYPE_ARRAY) note_volatile_object(ctx, o);
                else if (t && t->kind == TYPE_POINTER) note_addressed_objects(ctx, o);
            }
            break;
        }
        case AST_DEREF: case AST_ARROW:
            note_addressed_objects(ctx, node->left);
            break;
        case AST_STRING_LIT:
            break;
        default:
            /* Not an lvalue form libcg could fold: name every object whose
             * address it takes, or fall back to the whole function. */
            note_addressed_objects(ctx, node);
            break;
    }
}

static void note_volatile_access(sema_ctx_t *ctx, const cc_ast_t *node) {
    switch (node->kind) {
        case AST_IDENT: case AST_MEMBER: case AST_ARROW:
        case AST_SUBSCRIPT: case AST_DEREF:
            if (access_is_volatile(node)) {
                cg_function_note_volatile_qualified(ctx->builder);
                note_volatile_object(ctx, node);
            }
            break;
        default:
            break;
    }
}

static void emit_lvalue(sema_ctx_t *ctx, const cc_ast_t *node) {
    if (!node) return;
    note_volatile_access(ctx, node);

    switch (node->kind) {
        case AST_IDENT:
            if (node->sym) {
                if (node->sym->static_name) {
                    /* Static local: use mangled global name */
                    cg_emit_addr_global(ctx->builder, node->sym->static_name);
                } else if (node->sym->is_param) {
                    /* Function parameter: stack-relative address */
                    cg_emit_addr_param(ctx->builder, node->sym->offset);
                } else if (sym_is_auto_local(node->sym)) {
                    /* Local variable */
                    cg_emit_addr_local(ctx->builder, node->sym->offset);
                } else if (node->sym->is_far) {
                    /* __far global: push the real load bank (^label) so a
                     * subsequent store_indirect / &g is bank-correct. */
                    cg_emit_addr_global_far(ctx->builder,
                                            internal_name(ctx, node->sym, node->name));
                } else {
                    /* Global variable (or function) */
                    cg_emit_addr_global(ctx->builder, internal_name(ctx, node->sym, node->name));
                }
            } else {
                /* Undeclared — emit global address as fallback */
                cg_emit_addr_global(ctx->builder, node->name);
            }
            break;

        case AST_DEREF:
            /* *expr: address is just the expr value */
            emit_expression(ctx, node->left);
            break;

        case AST_STRING_LIT: {
            /* String literal as lvalue: "text"[i] — emit string address */
            int str_id = cg_decl_string(ctx->builder,
                                         node->val.str_val,
                                         node->val.str_val ? node->str_len : 0);
            cg_emit_load_string(ctx->builder, str_id);
            break;
        }

        case AST_SUBSCRIPT: {
            /* arr[i]: address = base + i * elem_size
             * For arrays: base = address of array (emit_lvalue)
             * For pointers: base = pointer value (emit_expression)
             * BUGFIX 2026-07-22 (R2): elem_size defaulted to 2 (int) whenever
             * node->left->type was NULL -- the case for a DERIVED base such as
             * an inner subscript `m[i]` (3-D arrays), or any base whose element
             * is not a plain int. The inner stride then stepped by 2 bytes
             * instead of sizeof(element). Fall back to cc_typeof_expr, as with
             * the cast/sizeof/member fixes. */
            cc_type_t *sub_lt = node->left
                ? (node->left->type ? node->left->type : cc_typeof_expr(node->left))
                : NULL;
            cc_type_t *sub_rt = node->right
                ? (node->right->type ? node->right->type : cc_typeof_expr(node->right))
                : NULL;
            /* BUGFIX 2026-07-22 (R15): C's subscript is commutative --
             * `i[arr] == arr[i]` (6.5.2.1p2). The base is whichever operand is
             * the pointer/array; this used to assume node->left. Pick the
             * pointer operand so `i[arr]` uses arr as the base, not i. */
            int l_ptr = sub_lt && (sub_lt->kind == TYPE_POINTER || sub_lt->kind == TYPE_ARRAY);
            int r_ptr = sub_rt && (sub_rt->kind == TYPE_POINTER || sub_rt->kind == TYPE_ARRAY);
            cc_ast_t *base_e, *index_e; cc_type_t *base_t;
            if (r_ptr && !l_ptr) { base_e = node->right; index_e = node->left; base_t = sub_rt; }
            else                 { base_e = node->left;  index_e = node->right; base_t = sub_lt; }
            /* Audit 2026-10-25.  An ARRAY-typed base that is not itself an
             * lvalue -- (a+5)[k], (c ? a : b)[k] -- has no address of its
             * own to take: its VALUE is the (decayed) element pointer, exactly
             * as for a pointer base.  Taking emit_lvalue() of it reported
             * "expression is not an lvalue" for valid C. */
            int base_is_lvalue = base_e &&
                (base_e->kind == AST_IDENT || base_e->kind == AST_DEREF ||
                 base_e->kind == AST_STRING_LIT || base_e->kind == AST_SUBSCRIPT ||
                 base_e->kind == AST_MEMBER || base_e->kind == AST_ARROW ||
                 base_e->kind == AST_COMPOUND_LIT);
            if ((base_t && base_t->kind == TYPE_POINTER) || !base_is_lvalue) {
                emit_expression(ctx, base_e);
            } else {
                emit_lvalue(ctx, base_e);
            }
            emit_expression(ctx, index_e);
            {
                int elem_size = 2;  /* Default int size */
                if (base_t && (base_t->kind == TYPE_POINTER || base_t->kind == TYPE_ARRAY)
                    && base_t->base) {
                    elem_size = base_t->base->size;
                }
                cc_type_t *idx_t = index_e
                    ? (index_e->type ? index_e->type : cc_typeof_expr(index_e))
                    : NULL;
                emit_ptr_offset(ctx, idx_t, elem_size, false);
            }
            break;
        }

        /* Ledger CC-02.  `cc_type_find_member()` returning NULL meant OFFSET 0 at three
         * sites, with no error path at any of them: a typo'd or non-existent member
         * silently addressed the FIRST member of the struct.
         *
         * Measured: `struct S{int a; int b;} s; s.a=11; s.b=22; s.nosuchfield=99;`
         * compiled clean and overwrote `s.a` with 99.
         *
         * The check has to be `m == NULL`, not `m->offset == 0`: offset 0 is the correct
         * offset for the first member, which is exactly why the bug was invisible. */
        case AST_MEMBER: {
            /* obj.member: address = &obj + member_offset.  A named object
             * (a local or a parameter in the bank-0 frame, a global in its
             * data segment, or a member or array element of one) takes the
             * word add; anything reached through a pointer takes the add
             * that carries into the bank (ledger CG-07).
             * BUGFIX 2026-07-22: node->left->type is NULL for a derived base
             * like `a[i]` (a subscript), so this skipped adding the member
             * offset -- `a[1].y` read `&a[1]+0` (i.e. .x) instead of +2 (.y).
             * Fall back to cc_typeof_expr, same fix as AST_CAST/sizeof/init.
             * (4th instance of the NULL-derived-type pattern.) */
            emit_lvalue(ctx, node->left);
            cc_type_t *mt = node->left ? (node->left->type ? node->left->type
                                                           : cc_typeof_expr(node->left))
                                       : NULL;
            if (mt) {
                cc_member_t *m = cc_type_find_member(mt, node->name);
                if (!m) {
                    char msg[192];
                    snprintf(msg, sizeof(msg),
                             "no member named '%s' in %s",
                             node->name ? node->name : "?",
                             mt->tag ? mt->tag : "this struct/union");
                    sema_error(ctx, node, msg);
                } else if (m->offset > 0) {
                    cg_emit_ldc_word(ctx->builder, (int16_t)m->offset);
                    cg_emit_binop(ctx->builder, PC_ADI,
                                  lvalue_is_named_object(node->left)
                                      ? CG_TYPE_WORD : CG_TYPE_POINTER);
                }
            }
            break;
        }

        case AST_ARROW: {
            /* ptr->member: address = ptr + member_offset (same NULL-type fix) */
            emit_expression(ctx, node->left);
            cc_type_t *at = node->left ? (node->left->type ? node->left->type
                                                           : cc_typeof_expr(node->left))
                                       : NULL;
            if (at && at->base) {
                cc_member_t *m = cc_type_find_member(at->base, node->name);
                if (!m) {
                    char msg[192];
                    snprintf(msg, sizeof(msg),
                             "no member named '%s' in %s",
                             node->name ? node->name : "?",
                             at->base->tag ? at->base->tag : "this struct/union");
                    sema_error(ctx, node, msg);
                } else if (m->offset > 0) {
                    /* The pointee can be anywhere: carry into the bank
                     * (CG-07; ORCA/C: pc_inc on cgULong). */
                    cg_emit_ldc_word(ctx->builder, (int16_t)m->offset);
                    cg_emit_binop(ctx->builder, PC_ADI, CG_TYPE_POINTER);
                }
            }
            break;
        }

        case AST_COMPOUND_LIT: {
            /* C99 compound literal is an lvalue — allocate anonymous local,
             * initialize it, then push its address */
            if (!node->type) {
                sema_error(ctx, node, "compound literal missing type");
                break;
            }
            int size = node->type->size;
            int offset = ctx->local_offset;
            ctx->local_offset += size;
            /* Initialize from the list; the engine zeroes what it leaves out (CC-14). */
            if (node->left && node->left->kind == AST_INIT_LIST &&
                initializer_ok(ctx, node, node->left, node->type))
                auto_init(ctx, node->left, node->type, offset);
            cg_emit_addr_local(ctx->builder, offset);
            break;
        }

        default:
            sema_error(ctx, node, "expression is not an lvalue");
            break;
    }
}

/*===========================================================================
 * C Math Built-in Functions
 *
 * Intercepts calls to standard C math functions and emits direct runtime
 * calls to the SANE stubs in rt.s, matching Pascal's built-in pattern.
 * Returns true if the call was handled as a built-in.
 *===========================================================================*/
static bool try_emit_math_builtin(sema_ctx_t *ctx, const cc_ast_t *node) {
    if (!node || node->kind != AST_CALL) return false;
    if (!node->left || node->left->kind != AST_IDENT) return false;
    if (node->child_count < 1) return false;
    if (callee_defined_in_tu(node)) return false;

    const char *name = node->left->name;
    if (!name) return false;

    /* Unary float→float functions: sin, cos, sqrt, exp, log, atan */
    struct { const char *cname; const char *stub; } math_unary[] = {
        {"sin",   "~Sin"},
        {"sinf",  "~Sin"},
        {"cos",   "~Cos"},
        {"cosf",  "~Cos"},
        {"sqrt",  "~Sqrt"},
        {"sqrtf", "~Sqrt"},
        {"exp",   "~Exp"},
        {"expf",  "~Exp"},
        {"log",   "~Ln"},
        {"logf",  "~Ln"},
        {"atan",  "~Arctan"},
        {"atanf", "~Arctan"},
        {NULL, NULL}
    };
    for (int i = 0; math_unary[i].cname; i++) {
        if (strcmp(name, math_unary[i].cname) == 0) {
            emit_expression(ctx, node->children[0]);
            /* Convert to extended if needed */
            cg_type_t argt = cc_to_cg_type(cc_typeof_expr(node->children[0]));
            if (!cg_type_is_float(argt)) {
                cg_emit_convert(ctx->builder, argt, CG_TYPE_EXTENDED);
            }
            /* The SANE runtime leaves the ten-byte result in the argument
             * slot. A register-return call discards it and corrupts the
             * expression stack (the Pascal front end uses this ABI too). */
            cg_emit_call_stackret(ctx->builder, math_unary[i].stub, 10,
                                  CG_TYPE_EXTENDED);
            return true;
        }
    }

    /* fabs → PC_ABR (absolute real, in-place on stack) */
    if (strcmp(name, "fabs") == 0 || strcmp(name, "fabsf") == 0) {
        emit_expression(ctx, node->children[0]);
        cg_type_t argt = cc_to_cg_type(cc_typeof_expr(node->children[0]));
        if (!cg_type_is_float(argt)) {
            cg_emit_convert(ctx->builder, argt, CG_TYPE_EXTENDED);
        }
        cg_emit_unop(ctx->builder, PC_ABR, CG_TYPE_EXTENDED);
        return true;
    }

    /* C rounds halfway values away from zero. Pascal's ~Round uses the
     * SANE rounding mode and returns a 16-bit integer, so it cannot provide
     * either the floating round()/roundf() result or C's 32-bit lround(). */
    if (strcmp(name, "round") == 0 || strcmp(name, "roundf") == 0 ||
        strcmp(name, "lround") == 0 || strcmp(name, "lroundf") == 0) {
        emit_expression(ctx, node->children[0]);
        cg_type_t argt = cc_to_cg_type(cc_typeof_expr(node->children[0]));
        if (!cg_type_is_float(argt)) {
            cg_emit_convert(ctx->builder, argt, CG_TYPE_EXTENDED);
        }
        cg_emit_call_stackret(ctx->builder, "~Cround", 10, CG_TYPE_EXTENDED);
        if (strcmp(name, "lround") == 0 || strcmp(name, "lroundf") == 0)
            cg_emit_convert(ctx->builder, CG_TYPE_EXTENDED, CG_TYPE_LONG);
        return true;
    }

    return false;
}

/*===========================================================================
 * C String/Memory Built-in Functions
 *
 * Intercepts calls to standard C string/memory functions and emits direct
 * runtime calls to the stubs in rt.s.  Args are pushed right-to-left by
 * the caller (matching the normal C calling convention).
 * Returns true if the call was handled as a built-in.
 *===========================================================================*/
static void emit_builtin_argument(sema_ctx_t *ctx, const cc_ast_t *arg,
                                  cg_type_t target) {
    emit_expression(ctx, arg);
    cg_type_t source = cc_to_cg_type(cc_typeof_expr((cc_ast_t *)arg));
    if (source != target)
        cg_emit_convert(ctx->builder, source, target);
}

static bool try_emit_string_builtin(sema_ctx_t *ctx, const cc_ast_t *node) {
    if (!node || node->kind != AST_CALL) return false;
    if (!node->left || node->left->kind != AST_IDENT) return false;
    if (callee_defined_in_tu(node)) return false;

    const char *name = node->left->name;
    if (!name) return false;

    /* strlen(s) → ~strlen. BUGFIX 2026-07-22 (R6): the runtime returns a 16-bit
     * word, but <string.h>/<stddef.h> declare size_t as unsigned long (32-bit),
     * so the surrounding expression consumes the result as 32 bits and pops a
     * word that was never pushed -> operand-stack underflow. Zero-extend the
     * word result to the 32-bit size_t width (size_t is unsigned). */
    if (strcmp(name, "strlen") == 0) {
        if (node->child_count < 1) return false;
        emit_expression(ctx, node->children[0]);    /* s: pointer (4 bytes) */
        cg_emit_call(ctx->builder, "~strlen", 4, CG_TYPE_WORD);
        /* ~strlen returns a 16-bit word; widen it to whatever the DECLARED
         * return type is so the caller's stack width matches. With <string.h>'s
         * size_t=unsigned long the call site consumes 32 bits (was underflow);
         * with a `int strlen(...)` forward-decl it stays a word. Zero-extend
         * (size_t is unsigned). */
        /* Ledger CC-strlen-width: the parser leaves a call node's own `type`
         * unset, so this read WORD and the widening never ran: `o[5] =
         * strlen(s);` left the stack 2 bytes off.  cc_typeof_expr resolves the
         * call from its callee's declaration. */
        cc_type_t *ret_ty = cc_typeof_expr((cc_ast_t *)node);
        cg_type_t ret_cg = ret_ty ? cc_to_cg_type(ret_ty) : CG_TYPE_WORD;
        if (ret_cg != CG_TYPE_WORD && ret_cg != CG_TYPE_UWORD)
            cg_emit_convert(ctx->builder, CG_TYPE_UWORD, ret_cg);
        return true;
    }

    /* strcmp(a, b) → ~strcmp, returns signed word */
    if (strcmp(name, "strcmp") == 0) {
        if (node->child_count < 2) return false;
        emit_expression(ctx, node->children[1]);    /* b: pointer (4 bytes) */
        emit_expression(ctx, node->children[0]);    /* a: pointer (4 bytes) */
        cg_emit_call(ctx->builder, "~strcmp", 8, CG_TYPE_WORD);
        return true;
    }

    /* strcpy(dst, src) → ~strcpy, returns pointer to dst */
    if (strcmp(name, "strcpy") == 0) {
        if (node->child_count < 2) return false;
        emit_expression(ctx, node->children[1]);    /* src: pointer (4 bytes) */
        emit_expression(ctx, node->children[0]);    /* dst: pointer (4 bytes) */
        cg_emit_call(ctx->builder, "~strcpy", 8, CG_TYPE_POINTER);
        return true;
    }

    /* memcpy(dst, src, n) → ~memcpy, returns pointer to dst */
    if (strcmp(name, "memcpy") == 0) {
        if (node->child_count < 3) return false;
        /* Ledger CC-mpw-memcpy.  Under the MPW shape an undeclared memcpy
         * (C89 `extern int memcpy();`, its arguments their promoted types)
         * whose length is a 16-bit int is MPW IIGS C's call (Apple's
         * FOLDERPRIV getPath): the length one word, then source and
         * destination, JSL memcpy, the caller removing 10 bytes -- the
         * owned runtime's ~memcpy.  A declared memcpy or a long length
         * keeps ~memcpy32. */
        if (!node->left->sym && cg_builder_mpw_shape(ctx->builder)) {
            cg_type_t nt = cc_to_cg_type(cc_typeof_expr((cc_ast_t *)node->children[2]));
            if (nt == CG_TYPE_WORD || nt == CG_TYPE_UWORD ||
                nt == CG_TYPE_BYTE || nt == CG_TYPE_UBYTE) {
                emit_builtin_argument(ctx, node->children[2], CG_TYPE_UWORD);
                emit_builtin_argument(ctx, node->children[1], CG_TYPE_POINTER);
                emit_builtin_argument(ctx, node->children[0], CG_TYPE_POINTER);
                cg_emit_call(ctx->builder, "~memcpy", 10, CG_TYPE_POINTER);
                return true;
            }
        }
        emit_builtin_argument(ctx, node->children[2], CG_TYPE_ULONG);
        emit_builtin_argument(ctx, node->children[1], CG_TYPE_POINTER);
        emit_builtin_argument(ctx, node->children[0], CG_TYPE_POINTER);
        cg_emit_call(ctx->builder, "~memcpy32", 12, CG_TYPE_POINTER);
        return true;
    }

    /* memset(dst, c, n) → ~memset, returns pointer to dst */
    if (strcmp(name, "memset") == 0) {
        if (node->child_count < 3) return false;
        emit_builtin_argument(ctx, node->children[2], CG_TYPE_ULONG);
        emit_builtin_argument(ctx, node->children[1], CG_TYPE_WORD);
        emit_builtin_argument(ctx, node->children[0], CG_TYPE_POINTER);
        cg_emit_call(ctx->builder, "~memset32", 10, CG_TYPE_POINTER);
        return true;
    }

    /* malloc(size) → ~malloc, returns pointer */
    if (strcmp(name, "malloc") == 0) {
        if (node->child_count < 1) return false;
        emit_builtin_argument(ctx, node->children[0], CG_TYPE_ULONG);
        cg_emit_call(ctx->builder, "~malloc32", 4, CG_TYPE_POINTER);
        return true;
    }

    /* free(ptr) → ~free, returns void */
    if (strcmp(name, "free") == 0) {
        if (node->child_count < 1) return false;
        emit_expression(ctx, node->children[0]);    /* ptr: pointer (4 bytes) */
        cg_emit_call(ctx->builder, "~free", 4, CG_TYPE_VOID);
        return true;
    }

    /* exit(status) → ~exit, does not return */
    if (strcmp(name, "exit") == 0) {
        if (node->child_count < 1) return false;
        emit_expression(ctx, node->children[0]);    /* status: word (2 bytes) */
        cg_emit_call(ctx->builder, "~exit", 2, CG_TYPE_VOID);
        return true;
    }

    return false;
}

/* Branch and logical p-codes consume one word. Reduce a wider C scalar to
 * that word first: truncating to its low word tests the wrong value and
 * leaves the rest of the scalar on the evaluation stack. Floating zero must
 * be compared numerically so that -0.0 is false as well. */
static void emit_scalar_to_bool(sema_ctx_t *ctx, cg_type_t cgt) {
    if (cg_type_is_float(cgt)) {
        cg_emit_ldc_real(ctx->builder, 0.0);
    } else if (cg_type_is_quad_sized(cgt)) {
        cg_emit_ldc_quad(ctx->builder, 0);
    } else if (cg_type_is_long_sized(cgt)) {
        cg_emit_ldc_long(ctx->builder, 0);
    } else {
        cg_emit_ldc_word(ctx->builder, 0);
    }
    cg_emit_compare(ctx->builder, PC_NEQ, cgt);
}

/* The address a struct or union value is copied from.  An lvalue has its own;
 * a conditional's value is one of its arms, so its address is the chosen
 * arm's (C 6.5.15p4), and a comma's is its right operand's.  Neither is an
 * lvalue, so this serves only the places a struct value is read and copied
 * -- assignment and initialization -- and emit_lvalue still refuses them as
 * targets.  `s = c ? s1 : s2;` was "expression is not an lvalue" (CC-51). */
static bool expr_has_side_effects(const cc_ast_t *n);

static void emit_struct_source(sema_ctx_t *ctx, const cc_ast_t *node) {
    if (node && node->kind == AST_ASSIGN && node->left) {
        /* Ledger CC-75: the value of a struct assignment is its left operand
         * after the store (C99 6.5.16p3), so `x = y = z` copies z into y,
         * then y into x.  emit_lvalue refused it ("not an lvalue").  The
         * destination is evaluated once: through a frame temporary when
         * evaluating it has a side effect. */
        cc_type_t *t = node->left->type ? node->left->type
                                        : cc_typeof_expr((cc_ast_t *)node->left);
        if (t && cc_type_is_struct_or_union(t)) {
            int tmp = -1;
            if (expr_has_side_effects(node->left)) {
                tmp = ctx->local_offset;
                ctx->local_offset += 4;
                emit_lvalue(ctx, node->left);
                cg_emit_store_local(ctx->builder, tmp, CG_TYPE_POINTER);
            }
            if (tmp >= 0) cg_emit_load_local(ctx->builder, tmp, CG_TYPE_POINTER);
            else emit_lvalue(ctx, node->left);
            emit_struct_source(ctx, node->right);
            cg_emit_block_move(ctx->builder, t->size);
            if (tmp >= 0) cg_emit_load_local(ctx->builder, tmp, CG_TYPE_POINTER);
            else emit_lvalue(ctx, node->left);
            return;
        }
    }
    if (node && node->kind == AST_TERNARY) {
        int else_label = cg_new_label(ctx->builder);
        int end_label = cg_new_label(ctx->builder);
        emit_condition(ctx, node->cond);
        cg_emit_fjp(ctx->builder, else_label);
        emit_struct_source(ctx, node->left);
        cg_emit_ujp(ctx->builder, end_label);
        cg_emit_label(ctx->builder, else_label);
        emit_struct_source(ctx, node->right);
        cg_emit_label(ctx->builder, end_label);
        return;
    }
    if (node && node->kind == AST_COMMA) {
        emit_expression(ctx, node->left);
        discard_expr_value(ctx, node->left);
        emit_struct_source(ctx, node->right);
        return;
    }
    emit_lvalue(ctx, node);
}

static void emit_condition(sema_ctx_t *ctx, const cc_ast_t *node) {
    emit_expression(ctx, node);
    const cc_type_t *type = node ? (node->type ? node->type
                                             : cc_typeof_expr((cc_ast_t *)node)) : NULL;
    cg_type_t cgt = cc_to_cg_type(type);
    if (cg_type_is_float(cgt) || cg_type_is_quad_sized(cgt) ||
        cg_type_is_long_sized(cgt))
        emit_scalar_to_bool(ctx, cgt);
}

/* Ledger CC-cond-jump.  Is `node` &&, || or !: a condition that jumps? */
static bool is_logical_jump(const cc_ast_t *node) {
    if (!node) return false;
    if (node->kind == AST_BINARY)
        return node->op == TOK_AND_AND || node->op == TOK_OR_OR;
    return node->kind == AST_UNARY && node->op == TOK_BANG && node->left;
}

/* Jump to `label` when the condition `node` is `sense`, else fall through.
 * && and || jump from each side (Apple's FOLDERPRIV setup_controls: `if(a & b
 * && c == 0)` branches to the else from both tests); they make no 0 or 1 to
 * test again.  Any other condition is evaluated and tested as before. */
static void emit_cond_jump(sema_ctx_t *ctx, const cc_ast_t *node, bool sense, int label) {
    if (is_logical_jump(node)) {
        if (node->kind == AST_UNARY) {                  /* !a: a, the other way */
            emit_cond_jump(ctx, node->left, !sense, label);
            return;
        }
        bool is_and = node->op == TOK_AND_AND;
        if (is_and != sense) {
            /* a && b false, or a || b true: either side decides it. */
            emit_cond_jump(ctx, node->left, sense, label);
            emit_cond_jump(ctx, node->right, sense, label);
        } else {
            /* a && b true, or a || b false: the left decides only the other way. */
            int skip = cg_new_label(ctx->builder);
            emit_cond_jump(ctx, node->left, !sense, skip);
            emit_cond_jump(ctx, node->right, sense, label);
            cg_emit_label(ctx->builder, skip);
        }
        return;
    }
    emit_condition(ctx, node);
    if (sense) cg_emit_tjp(ctx->builder, label);
    else cg_emit_fjp(ctx->builder, label);
}

/*===========================================================================
 * Bit-field access (CC-15)
 *
 * Every access to a bit-field member finds it here.  The readers and the
 * assignment took the struct type from the base node's materialized ->type,
 * which a subscript or a call result does not carry, so `v[i].b` was read and
 * stored as its whole storage unit; compound assignment and ++/-- had no
 * bit-field path at all and did the same through any base.
 *===========================================================================*/

/* The operator a compound assignment applies: `+=` is `+`. */
static cc_token_type_t compound_base_op(cc_token_type_t op) {
    switch (op) {
        case TOK_PLUS_EQ:    return TOK_PLUS;
        case TOK_MINUS_EQ:   return TOK_MINUS;
        case TOK_STAR_EQ:    return TOK_STAR;
        case TOK_SLASH_EQ:   return TOK_SLASH;
        case TOK_PERCENT_EQ: return TOK_PERCENT;
        case TOK_AMP_EQ:     return TOK_AMP;
        case TOK_PIPE_EQ:    return TOK_PIPE;
        case TOK_CARET_EQ:   return TOK_CARET;
        case TOK_LSHIFT_EQ:  return TOK_LSHIFT;
        case TOK_RSHIFT_EQ:  return TOK_RSHIFT;
        default:             return TOK_PLUS;
    }
}

/* The bit-field member that lvalue E names, or NULL. */
static const cc_member_t *bitfield_of(const cc_ast_t *e) {
    if (!e || !e->name || !e->left || (e->kind != AST_MEMBER && e->kind != AST_ARROW))
        return NULL;
    cc_type_t *bt = e->left->type ? e->left->type : cc_typeof_expr(e->left);
    if (bt && e->kind == AST_ARROW)
        bt = (bt->kind == TYPE_POINTER || bt->kind == TYPE_ARRAY) ? bt->base : NULL;
    if (!bt || !cc_type_is_struct_or_union(bt))
        return NULL;
    const cc_member_t *m = cc_type_find_member(bt, e->name);
    return m && m->bit_width > 0 ? m : NULL;
}

/* CC-16: an access reads and writes the bytes the field touches -- its
 * bit_offset (0..7 under ORCA/C's layout) plus its width -- as a byte, a
 * word, or a long, and does its masking at that width.  A 1-byte access must
 * not be a word (the store would clobber the next byte), and a field that
 * reaches past bit 15 needs the long. */
static int bitfield_bytes(const cc_member_t *bf) {
    int bits = bf->bit_offset + bf->bit_width;
    return bits <= 8 ? 1 : bits <= 16 ? 2 : 4;
}

static cg_type_t bitfield_unit_type(const cc_member_t *bf) {
    int n = bitfield_bytes(bf);
    return n == 1 ? CG_TYPE_UBYTE : n == 2 ? CG_TYPE_UWORD : CG_TYPE_ULONG;
}

/* The width the masking is done at; a byte loads as a zero-extended word. */
static cg_type_t bitfield_arith_type(const cc_member_t *bf) {
    return bitfield_bytes(bf) == 4 ? CG_TYPE_ULONG : CG_TYPE_UWORD;
}

static bool bitfield_signed(const cc_member_t *bf) {
    return bf->type && bf->type->is_signed && bf->type->kind != TYPE_BOOL;
}

/* The type a bit-field's value has in an expression -- the one the
 * expression's type says, cc_member_value_type(). */
static cg_type_t bitfield_value_type(const cc_member_t *bf) {
    return cc_to_cg_type(cc_member_value_type(bf));
}

static uint32_t bitfield_mask(int width) {
    return width >= 32 ? 0xFFFFFFFFu : ((uint32_t)1 << width) - 1;
}

static void bitfield_ldc(sema_ctx_t *ctx, cg_type_t t, uint32_t v) {
    if (cg_type_is_long_sized(t)) cg_emit_ldc_long(ctx->builder, (int32_t)v);
    else cg_emit_ldc_word(ctx->builder, (int16_t)(uint16_t)v);
}

/* [v : T] -> [v op k : T]; a long shift takes a long count. */
static void bitfield_op(sema_ctx_t *ctx, cc_token_type_t op, cg_type_t t, uint32_t k) {
    bitfield_ldc(ctx, t, k);
    cg_emit_binop(ctx->builder, binop_pcode(op, t), t);
}

/* [bits : T, the field in its low bits] -> [them as the field's value]:
 * mask, and sign-extend a signed field ((v ^ s) - s, branchless).  T is a
 * word or long type; the result is the same width, signed if the field is. */
static void bitfield_normalize_at(sema_ctx_t *ctx, const cc_member_t *bf, cg_type_t t) {
    bool is_long = cg_type_is_long_sized(t);
    int tbits = is_long ? 32 : 16;
    cg_type_t ut = is_long ? CG_TYPE_ULONG : CG_TYPE_UWORD;
    cg_type_t st = is_long ? CG_TYPE_LONG : CG_TYPE_WORD;
    if (bf->bit_width >= tbits) return;
    bitfield_op(ctx, TOK_AMP, ut, bitfield_mask(bf->bit_width));
    if (bitfield_signed(bf)) {
        uint32_t s = (uint32_t)1 << (bf->bit_width - 1);
        bitfield_op(ctx, TOK_CARET, st, s);
        bitfield_op(ctx, TOK_MINUS, st, s);
    }
}

static void bitfield_normalize(sema_ctx_t *ctx, const cc_member_t *bf) {
    bitfield_normalize_at(ctx, bf, bitfield_value_type(bf));
}

/* [bits : arith type, field at bit SHIFT] -> [field value : value type]. */
static void bitfield_extract_from(sema_ctx_t *ctx, const cc_member_t *bf, cg_type_t at,
                                  int shift) {
    if (shift > 0) bitfield_op(ctx, TOK_RSHIFT, at, (uint32_t)shift);
    bitfield_normalize_at(ctx, bf, at);
    cg_type_t vt = bitfield_value_type(bf);
    bool is_long = cg_type_is_long_sized(at);
    cg_type_t have = bitfield_signed(bf) ? (is_long ? CG_TYPE_LONG : CG_TYPE_WORD) : at;
    if (cg_type_is_long_sized(have) != cg_type_is_long_sized(vt))
        cg_emit_convert(ctx->builder, have, vt);
}

/* [unit, as loaded] -> [field value]. */
static void bitfield_extract(sema_ctx_t *ctx, const cc_member_t *bf) {
    bitfield_extract_from(ctx, bf, bitfield_arith_type(bf), bf->bit_offset);
}

/* [field value : value type] -> [field bits in place : arith type]. */
static void bitfield_position(sema_ctx_t *ctx, const cc_member_t *bf) {
    cg_type_t at = bitfield_arith_type(bf), vt = bitfield_value_type(bf);
    if (cg_type_is_long_sized(at) != cg_type_is_long_sized(vt))
        cg_emit_convert(ctx->builder, vt, at);
    if (bf->bit_width < (cg_type_is_long_sized(at) ? 32 : 16))
        bitfield_op(ctx, TOK_AMP, at, bitfield_mask(bf->bit_width));
    if (bf->bit_offset > 0) bitfield_op(ctx, TOK_LSHIFT, at, (uint32_t)bf->bit_offset);
}

/* [unit] -> [unit with the field cleared]. */
static void bitfield_clear(sema_ctx_t *ctx, const cc_member_t *bf) {
    bitfield_op(ctx, TOK_AMP, bitfield_arith_type(bf),
                ~(bitfield_mask(bf->bit_width) << bf->bit_offset));
}

/* [value of V, converted to the field's value type] (a _Bool field takes
 * V != 0, C 6.3.1.2). */
static void bitfield_value(sema_ctx_t *ctx, const cc_member_t *bf, const cc_ast_t *v) {
    emit_expression(ctx, v);
    cc_type_t *t = v->type ? v->type : cc_typeof_expr((cc_ast_t *)v);
    cg_type_t src = t ? cc_to_cg_type(t) : CG_TYPE_WORD;
    cg_type_t vt = bitfield_value_type(bf);
    if (bf->type && bf->type->kind == TYPE_BOOL) {
        emit_scalar_to_bool(ctx, src);
        src = CG_TYPE_WORD;
    }
    if (src != vt) cg_emit_convert(ctx->builder, src, vt);
}

/* [address of the unit] -> []: store the value of V into BF there. */
static void emit_bitfield_store(sema_ctx_t *ctx, const cc_member_t *bf, const cc_ast_t *v) {
    cg_type_t ut = bitfield_unit_type(bf), at = bitfield_arith_type(bf);
    cg_emit_dup(ctx->builder, CG_TYPE_POINTER);
    cg_emit_load_indirect(ctx->builder, 0, ut);
    bitfield_clear(ctx, bf);
    bitfield_value(ctx, bf, v);
    bitfield_position(ctx, bf);
    cg_emit_binop(ctx->builder, binop_pcode(TOK_PIPE, at), at);
    cg_emit_store_indirect(ctx->builder, ut);
}

/* Whether evaluating N can change anything: a call, an assignment, ++/--, or
 * a compound literal (each evaluation is a new object).  Such an lvalue must
 * be evaluated once when it is both read and written (CC-61). */
/* A `return value;` anywhere in N (CC-mpw-falloff). */
static bool has_value_return(const cc_ast_t *n) {
    for (; n; n = n->next) {
        if (n->kind == AST_RETURN && n->left) return true;
        if (has_value_return(n->left) || has_value_return(n->right) ||
            has_value_return(n->cond) || has_value_return(n->init) ||
            has_value_return(n->step) || has_value_return(n->body))
            return true;
        for (int i = 0; i < n->child_count; i++)
            if (has_value_return(n->children[i])) return true;
    }
    return false;
}

static bool expr_has_side_effects(const cc_ast_t *n) {
    if (!n) return false;
    switch (n->kind) {
    case AST_CALL: case AST_ASSIGN: case AST_COMPOUND_ASSIGN: case AST_COMPOUND_LIT:
    case AST_PRE_INC: case AST_PRE_DEC: case AST_POST_INC: case AST_POST_DEC:
    case AST_VA_ARG:
        return true;
    case AST_SIZEOF_EXPR: case AST_SIZEOF_TYPE:
        return false;
    default:
        break;
    }
    if (expr_has_side_effects(n->left) || expr_has_side_effects(n->right) ||
        expr_has_side_effects(n->cond))
        return true;
    for (int i = 0; i < n->child_count; i++)
        if (expr_has_side_effects(n->children[i])) return true;
    return false;
}

/* An lvalue that a read-modify-write names (CC-61).  A side-effect-free one
 * is re-evaluated for each use, which for a variable is the direct access;
 * otherwise its address is evaluated once, into a frame temporary, and each
 * use goes through it. */
typedef struct {
    const cc_ast_t *lv;
    int tmp;            /* frame offset of the saved address, or -1 */
    cg_type_t store_t;  /* the object's memory type */
    cg_type_t value_t;  /* the type a load of it yields */
} lvalue_once_t;

static void lvalue_once_begin(sema_ctx_t *ctx, lvalue_once_t *o, const cc_ast_t *lv,
                              cg_type_t store_t, cg_type_t value_t) {
    o->lv = lv; o->tmp = -1; o->store_t = store_t; o->value_t = value_t;
    if (!expr_has_side_effects(lv)) return;
    o->tmp = ctx->local_offset;
    ctx->local_offset += 4;
    emit_lvalue(ctx, lv);
    cg_emit_store_local(ctx->builder, o->tmp, CG_TYPE_POINTER);
}

static void lvalue_once_addr(sema_ctx_t *ctx, const lvalue_once_t *o) {
    if (o->tmp < 0) { emit_lvalue(ctx, o->lv); return; }
    cg_emit_load_local(ctx->builder, o->tmp, CG_TYPE_POINTER);
}

static void lvalue_once_value(sema_ctx_t *ctx, const lvalue_once_t *o) {
    if (o->tmp < 0) { emit_expression(ctx, o->lv); return; }
    cg_emit_load_local(ctx->builder, o->tmp, CG_TYPE_POINTER);
    cg_emit_load_indirect(ctx->builder, 0, o->store_t);
    if (o->store_t != o->value_t)
        cg_emit_convert(ctx->builder, o->store_t, o->value_t);
}

/* A compound assignment (OP is its base operator, RHS its right operand) or
 * an increment/decrement (RHS NULL, DELTA +1/-1) of the bit-field BF that
 * NODE->left names.  The field's address is evaluated once, into a frame
 * temporary; the old value is extracted, the operation done in the promoted
 * type (or the wider type of the right operand), and the result masked into
 * the unit.  The expression's value -- the new value, or for POSTFIX the
 * old one -- is left unless DISCARD. */
static void emit_bitfield_update(sema_ctx_t *ctx, const cc_ast_t *node,
                                 const cc_member_t *bf, cc_token_type_t op,
                                 const cc_ast_t *rhs, int delta, bool postfix,
                                 bool discard) {
    cg_type_t ut = bitfield_unit_type(bf);
    cg_type_t vt = bitfield_value_type(bf);
    int tmp = ctx->local_offset;
    ctx->local_offset += 4;
    cg_emit_addr_local(ctx->builder, tmp);
    emit_lvalue(ctx, node->left);
    cg_emit_store_indirect(ctx->builder, CG_TYPE_POINTER);

    cg_emit_load_local(ctx->builder, tmp, CG_TYPE_POINTER);     /* for the store */
    cg_emit_load_local(ctx->builder, tmp, CG_TYPE_POINTER);
    cg_emit_load_indirect(ctx->builder, 0, ut);
    bitfield_extract(ctx, bf);                                 /* old value */
    if (rhs) {
        cc_type_t *rt = rhs->type ? rhs->type : cc_typeof_expr((cc_ast_t *)rhs);
        cg_type_t rcg = rt ? cc_to_cg_type(rt) : CG_TYPE_WORD;
        bool shift = op == TOK_LSHIFT || op == TOK_RSHIFT;
        cg_type_t optype = shift ? vt : common_cg_type(vt, rcg);
        if (optype != vt) cg_emit_convert(ctx->builder, vt, optype);
        emit_expression(ctx, rhs);
        if (rcg != optype) cg_emit_convert(ctx->builder, rcg, optype);
        cg_emit_binop(ctx->builder, binop_pcode(op, optype), optype);
        if (optype != vt) cg_emit_convert(ctx->builder, optype, vt);
    } else if (delta > 0) {
        cg_emit_inc(ctx->builder, 1, vt);
    } else {
        cg_emit_dec(ctx->builder, 1, vt);
    }
    bitfield_position(ctx, bf);
    cg_emit_load_local(ctx->builder, tmp, CG_TYPE_POINTER);
    cg_emit_load_indirect(ctx->builder, 0, ut);
    bitfield_clear(ctx, bf);
    cg_emit_binop(ctx->builder, binop_pcode(TOK_PIPE, bitfield_arith_type(bf)),
                  bitfield_arith_type(bf));
    cg_emit_store_indirect(ctx->builder, ut);

    if (discard) {
        ctx->stmt_discard = true;          /* left nothing -- report it */
        return;
    }
    cg_emit_load_local(ctx->builder, tmp, CG_TYPE_POINTER);
    cg_emit_load_indirect(ctx->builder, 0, ut);
    bitfield_extract(ctx, bf);                                 /* new value */
    if (postfix) {
        /* The old value is the new one stepped back, in the field's width. */
        if (delta > 0) cg_emit_dec(ctx->builder, 1, vt);
        else cg_emit_inc(ctx->builder, 1, vt);
        bitfield_normalize(ctx, bf);
    }
}

static void emit_expression(sema_ctx_t *ctx, const cc_ast_t *node) {
    if (!node) return;

    /* Statement-discard contract (see emit_statement AST_EXPR_STMT):
     *   INPUT  — a caller sets ctx->stmt_discard before calling to say "this
     *            value is unused."  Captured and cleared here immediately, so
     *            ONLY this outermost invocation sees it; every recursive
     *            emit_expression (arguments, subexpressions) sees a clean false
     *            and thus always leaves its value.  Without this clear, the flag
     *            would leak into e.g. the `a=b` argument of `foo(a=b);`.
     *   OUTPUT — a value-leaving node (assign, compound-assign, ++/--) that
     *            honors the request stores without leaving/reloading a value and
     *            sets ctx->stmt_discard = true on the way out to report it.
     * A node that leaves its value leaves the flag false, and the caller pops. */
    bool want_discard = ctx->stmt_discard;
    ctx->stmt_discard = false;
    note_volatile_access(ctx, node);

    switch (node->kind) {
        case AST_INT_LIT:
            if (node->type && node->type->kind == TYPE_LLONG) {
                cg_emit_ldc_quad(ctx->builder, (int64_t)node->val.int_val);
            } else if (node->type && node->type->kind == TYPE_LONG) {
                cg_emit_ldc_long(ctx->builder, (int32_t)node->val.int_val);
            } else {
                cg_emit_ldc_word(ctx->builder, (int16_t)node->val.int_val);
            }
            break;

        case AST_FLOAT_LIT:
            cg_emit_ldc_real(ctx->builder, node->val.float_val);
            break;

        case AST_CHAR_LIT:
            cg_emit_ldc_word(ctx->builder, (int16_t)node->val.char_val);
            break;

        case AST_STRING_LIT: {
            int str_id = cg_decl_string(ctx->builder,
                                         node->val.str_val,
                                         node->val.str_val ? node->str_len : 0);
            cg_emit_load_string(ctx->builder, str_id);
            break;
        }

        case AST_IDENT:
            if (node->sym) {
                cg_type_t cgt = cc_to_cg_type(node->sym->type);
                /* Function names decay to function pointers (C 6.3.2.1p4) */
                if (node->sym->type && node->sym->type->kind == TYPE_FUNCTION) {
                    cg_emit_addr_global(ctx->builder, internal_name(ctx, node->sym, node->name));
                    break;
                }
                /* Array names decay to a pointer to their first element
                 * (C 6.3.2.1p3): push the array's address, not its contents.
                 * Without this, `int *p = arr;` / `p = arr;` / `f(arr)` loaded
                 * the first elements as a scalar instead of the address.
                 * (arr[i] is unaffected — AST_SUBSCRIPT uses emit_lvalue.) */
                if (node->sym->type && node->sym->type->kind == TYPE_ARRAY) {
                    if (node->sym->static_name) {
                        cg_emit_addr_global(ctx->builder, node->sym->static_name);
                    } else if (node->sym->is_param) {
                        /* An array parameter holds a pointer (decayed at the
                         * call site); its value is the decayed pointer. */
                        cg_emit_load_param(ctx->builder, node->sym->offset,
                                           CG_TYPE_POINTER);
                    } else if (sym_is_auto_local(node->sym)) {
                        cg_emit_addr_local(ctx->builder, node->sym->offset);
                    } else {
                        cg_emit_addr_global(ctx->builder,
                                            internal_name(ctx, node->sym, node->name));
                    }
                    break;
                }
                if (node->sym->kind == SYM_ENUM_CONST) {
                    int64_t ev = node->sym->enum_value;
                    if (ev < -32768 || ev > 32767)
                        cg_emit_ldc_long(ctx->builder, (int32_t)ev);
                    else
                        cg_emit_ldc_word(ctx->builder, (int16_t)ev);
                } else if (node->sym->static_name) {
                    /* Static local: load via mangled global name.  A float or
                     * double is STORED as single/double (4/8 bytes), so load that
                     * and widen to the compute format, as the deref path does;
                     * loading the compute type read 10 bytes as an extended. */
                    cg_type_t st = cc_to_cg_storage_type(node->sym->type);
                    cg_emit_load_global(ctx->builder, node->sym->static_name, st);
                    if (st != cgt) cg_emit_convert(ctx->builder, st, cgt);
                } else if (node->sym->is_param) {
                    /* Function parameter: stack-relative access.  A float or
                     * double one holds its storage format once the prologue
                     * has narrowed it (ledger CC-58): load that and widen. */
                    cg_type_t st = cc_to_cg_storage_type(node->sym->type);
                    cg_emit_load_param(ctx->builder, node->sym->offset, st);
                    if (st != cgt) cg_emit_convert(ctx->builder, st, cgt);
                } else if (sym_is_auto_local(node->sym)) {
                    /* A float/double local holds its storage format (assignment
                     * and initialization narrow into it), so load that and widen;
                     * loading the compute type read the slot as an extended.
                     * (Parameters arrive in the compute format: see above.) */
                    cg_type_t st = cc_to_cg_storage_type(node->sym->type);
                    cg_emit_load_local(ctx->builder, node->sym->offset, st);
                    if (st != cgt) cg_emit_convert(ctx->builder, st, cgt);
                } else if (node->sym->is_far) {
                    /* __far global: forced-LONG (24-bit) bank-independent read
                     * (a float loads its storage format, then widens) */
                    cg_type_t st = cc_to_cg_storage_type(node->sym->type);
                    cg_emit_load_global_far(ctx->builder,
                                            internal_name(ctx, node->sym, node->name), st);
                    if (st != cgt) cg_emit_convert(ctx->builder, st, cgt);
                } else {
                    /* a float/double global: storage format, then widen */
                    cg_type_t st = cc_to_cg_storage_type(node->sym->type);
                    cg_emit_load_global(ctx->builder, internal_name(ctx, node->sym, node->name), st);
                    if (st != cgt) cg_emit_convert(ctx->builder, st, cgt);
                }
            } else {
                /* Undeclared identifier — assume global int */
                cg_emit_load_global(ctx->builder, node->name, CG_TYPE_WORD);
            }
            break;

        case AST_BINARY: {
            /* Short-circuit logical operators (C standard requires lazy eval) */
            if (node->op == TOK_AND_AND) {
                int false_label = cg_new_label(ctx->builder);
                int end_label = cg_new_label(ctx->builder);
                emit_condition(ctx, node->left);
                cg_emit_fjp(ctx->builder, false_label);
                emit_condition(ctx, node->right);
                cg_emit_fjp(ctx->builder, false_label);
                cg_emit_ldc_word(ctx->builder, 1);
                cg_emit_ujp(ctx->builder, end_label);
                cg_emit_label(ctx->builder, false_label);
                cg_emit_ldc_word(ctx->builder, 0);
                cg_emit_label(ctx->builder, end_label);
                break;
            }
            if (node->op == TOK_OR_OR) {
                int true_label = cg_new_label(ctx->builder);
                int end_label = cg_new_label(ctx->builder);
                emit_condition(ctx, node->left);
                cg_emit_tjp(ctx->builder, true_label);
                emit_condition(ctx, node->right);
                cg_emit_tjp(ctx->builder, true_label);
                cg_emit_ldc_word(ctx->builder, 0);
                cg_emit_ujp(ctx->builder, end_label);
                cg_emit_label(ctx->builder, true_label);
                cg_emit_ldc_word(ctx->builder, 1);
                cg_emit_label(ctx->builder, end_label);
                break;
            }

            /* Pointer arithmetic scaling for + and - */
            if (node->op == TOK_PLUS || node->op == TOK_MINUS) {
                /* BUGFIX 2026-07-22 (R13/R14): these read ->type with no
                 * fallback, so DERIVED operands -- &arr[i] (ADDR_OF of a
                 * subscript), a decayed array, or a (long)-cast index -- had
                 * NULL type, failed the pointer test, and skipped element-size
                 * scaling entirely: `&a[7]-&a[2]` gave the raw byte delta (10)
                 * instead of 5, and `*(a+(long)i)` dropped the base pointer.
                 * Resolve via cc_typeof_expr, as elsewhere. */
                cc_type_t *ltype = node->left ? (node->left->type ? node->left->type
                                                                  : cc_typeof_expr(node->left)) : NULL;
                cc_type_t *rtype = node->right ? (node->right->type ? node->right->type
                                                                    : cc_typeof_expr(node->right)) : NULL;
                bool l_ptr = ltype && (ltype->kind == TYPE_POINTER || ltype->kind == TYPE_ARRAY);
                bool r_ptr = rtype && (rtype->kind == TYPE_POINTER || rtype->kind == TYPE_ARRAY);

                /* Pointer +/- integer goes through emit_ptr_offset (32-bit,
                 * signedness-aware, carrying into the bank).  A void pointer
                 * steps by 1, GNU's sizeof(void). */
                if (l_ptr && !r_ptr && node->op == TOK_PLUS) {
                    /* pointer + integer */
                    int esz = (ltype->base && ltype->base->size > 0) ? ltype->base->size : 1;
                    emit_expression(ctx, node->left);
                    emit_expression(ctx, node->right);
                    emit_ptr_offset(ctx, rtype, esz, false);
                    break;
                }
                if (!l_ptr && r_ptr && node->op == TOK_PLUS) {
                    /* integer + pointer (commutative) */
                    int esz = (rtype->base && rtype->base->size > 0) ? rtype->base->size : 1;
                    emit_expression(ctx, node->right);
                    emit_expression(ctx, node->left);
                    emit_ptr_offset(ctx, ltype, esz, false);
                    break;
                }
                if (l_ptr && !r_ptr && node->op == TOK_MINUS) {
                    /* pointer - integer */
                    int esz = (ltype->base && ltype->base->size > 0) ? ltype->base->size : 1;
                    emit_expression(ctx, node->left);
                    emit_expression(ctx, node->right);
                    emit_ptr_offset(ctx, rtype, esz, true);
                    break;
                }
                if (l_ptr && r_ptr && node->op == TOK_MINUS) {
                    /* Pointer - pointer: subtract addresses, divide by elem size.
                     *
                     * Phase 11c — C6 fix: pre-fix converted each pointer
                     * LONG → WORD before SBI (truncating the bank byte),
                     * then did a 16-bit subtract.  Cross-bank pointer
                     * diffs lost the high 8 bits — `p1 - p2` where p1
                     * is in bank 1 and p2 in bank 0 produced a result
                     * 0x10000 too small.  Fix: subtract as LONG (4-byte
                     * 32-bit), divide as LONG.  Result remains a 4-byte
                     * ptrdiff; callers that store into a 16-bit ptrdiff_t
                     * will truncate as expected. */
                    int esz = (ltype->base && ltype->base->size > 0) ? ltype->base->size : 1;
                    emit_expression(ctx, node->left);
                    emit_expression(ctx, node->right);
                    cg_emit_binop(ctx->builder, PC_SBL, CG_TYPE_LONG);
                    if (esz > 1) {
                        cg_emit_ldc_long(ctx->builder, esz);
                        cg_emit_binop(ctx->builder, PC_DVL, CG_TYPE_LONG);
                    }
                    break;
                }
            }

            /* Infer operation type from operands (usual arithmetic conversions).
             * Use cc_typeof_expr fallback when AST node type is unresolved
             * (e.g. AST_ADDR_OF, complex expressions). Without this, pointer
             * arithmetic gets CG_TYPE_WORD (2 bytes) instead of CG_TYPE_POINTER (4). */
            cc_type_t *lt_type = node->left ? (node->left->type ? node->left->type : cc_typeof_expr(node->left)) : NULL;
            cc_type_t *rt_type = node->right ? (node->right->type ? node->right->type : cc_typeof_expr(node->right)) : NULL;
            cg_type_t lt = lt_type ? cc_to_cg_type(lt_type) : CG_TYPE_WORD;
            cg_type_t rt = rt_type ? cc_to_cg_type(rt_type) : CG_TYPE_WORD;
            cg_type_t optype = common_cg_type(lt, rt);
            /* Opus 5.6 audit (v3.0.1): a shift is performed in the promoted
             * type of its left operand (ISO C 6.5.7).  Taking the common type
             * made '-10 >> 2UL' an unsigned 32-bit logical shift. */
            bool is_shift = (node->op == TOK_LSHIFT || node->op == TOK_RSHIFT) &&
                            lt_type && cc_type_is_integer(lt_type);
            cg_type_t shift_lt = lt;
            if (is_shift) {
                cc_type_t *pl = cc_type_promote(lt_type);
                optype = pl ? cc_to_cg_type(pl) : lt;
                if (optype == CG_TYPE_BYTE || optype == CG_TYPE_UBYTE)
                    optype = (optype == CG_TYPE_BYTE) ? CG_TYPE_WORD : CG_TYPE_UWORD;
            }
            emit_expression(ctx, node->left);
            if (is_shift) {
                if (shift_lt != optype) cg_emit_convert(ctx->builder, shift_lt, optype);
            } else if (lt != optype) {
                cg_emit_convert(ctx->builder, lt, optype);
            }
            emit_expression(ctx, node->right);
            if (is_shift) {
                /* The count is converted to the operation width: a word shift
                 * pops a word count, a long shift a long count. */
                cg_type_t want = (optype == CG_TYPE_LONG || optype == CG_TYPE_ULONG ||
                                  optype == CG_TYPE_POINTER) ? CG_TYPE_LONG : CG_TYPE_WORD;
                if (optype == CG_TYPE_LLONG || optype == CG_TYPE_ULLONG) want = optype;
                if (rt != want && !cg_type_is_float(rt))
                    cg_emit_convert(ctx->builder, rt, want);
            } else if (rt != optype) {
                cg_emit_convert(ctx->builder, rt, optype);
            }
            pcode_t pc = binop_pcode(node->op, optype);
            if (pc == PC_EQU || pc == PC_NEQ || pc == PC_LES ||
                pc == PC_GRT || pc == PC_LEQ || pc == PC_GEQ) {
                cg_emit_compare(ctx->builder, pc, optype);
            } else {
                cg_emit_binop(ctx->builder, pc, optype);
            }
            break;
        }

        case AST_UNARY: {
            if (node->op == TOK_BANG) {
                emit_condition(ctx, node->left);
                cg_emit_unop(ctx->builder, PC_NOT, CG_TYPE_WORD);
                break;
            }
            emit_expression(ctx, node->left);
            /* A derived operand (`~(1UL << n)`, `-(a + b)`) carries no ->type:
             * derive it, as the binary and cast paths do.  Without the fallback
             * the operation was 16-bit and left a 32-bit operand's high word
             * untouched, so `m &= ~(1UL << n)` cleared bit 31 as well. */
            const cc_type_t *ltype = node->left ? (node->left->type ? node->left->type
                                                  : cc_typeof_expr((cc_ast_t *)node->left))
                                                : NULL;
            /* Ledger CC-64: the operand is promoted first, so a char operand
             * is widened (sign- or zero-extended) and the result is an int. */
            const cc_type_t *utype = node->type ? node->type
                                     : cc_type_promote((cc_type_t *)ltype);
            cg_type_t optype = cc_to_cg_type(utype);
            if (ltype) {
                cg_type_t lcg = cc_to_cg_type(ltype);
                if (lcg != optype)
                    cg_emit_convert(ctx->builder, lcg, optype);
            }
            switch (node->op) {
                case TOK_MINUS:
                    cg_emit_unop(ctx->builder,
                                 cg_type_is_quad_sized(optype) ? PC_NGQ :
                                 cg_type_is_long_sized(optype) ? PC_NGL :
                                 cg_type_is_float(optype) ? PC_NGR : PC_NGI,
                                 optype);
                    break;
                case TOK_TILDE:
                    cg_emit_unop(ctx->builder,
                                 cg_type_is_quad_sized(optype) ? PC_BTQ :
                                 cg_type_is_long_sized(optype) ? PC_BTL : PC_BNT,
                                 optype);
                    break;
                case TOK_PLUS:
                    /* Unary + is a no-op */
                    break;
                default:
                    break;
            }
            break;
        }

        case AST_ASSIGN: {
            bool assign_discard = want_discard;
            /* Ledger CC-09.  When a volatile assignment's VALUE IS USED
             * (`u = (v = f())`), the value cannot come from re-reading the
             * lvalue -- that is a second I/O access -- and it used to come
             * from re-emitting the RHS instead, so a side-effecting RHS ran
             * TWICE.  C says the value of an assignment is the value stored,
             * not a re-evaluation of anything, so it is held in a frame slot:
             * duplicate it before the store, save the copy, reload it after.
             * No stack swap is needed -- the duplicate sits above the address
             * and is popped straight into the slot. */
            int vol_tmp = -1;
            cg_type_t vol_tmp_t = CG_TYPE_WORD;
            /* Infer type from left-hand side.  node->type and node->left->type
             * are both NULL for expression nodes like AST_DEREF — compute the
             * pointed-to type from the pointer expression's type. */
            cc_type_t *assign_type = node->type ? node->type
                                   : (node->left ? node->left->type : NULL);
            if (!assign_type && node->left)
                assign_type = cc_typeof_expr(node->left);

            /* Check for bit-field LHS */
            const cc_member_t *bf = bitfield_of(node->left);

            if (bf) {
                /* Bit-field write: read-modify-write of the bytes the field
                 * touches, the right operand converted to the field's type
                 * first (CC-16: a long or floating operand was ORed in at its
                 * own width).  The value of the expression re-reads the field,
                 * unless it is discarded. */
                /* Ledger CC-assign-value: an lvalue with a side effect
                 * (`s[i++].f = 3`) whose value is used is evaluated once: its
                 * unit's address is held in a frame slot for the store and
                 * the re-read. */
                int bf_tmp = -1;
                if (!assign_discard && expr_has_side_effects(node->left)) {
                    bf_tmp = ctx->local_offset;
                    ctx->local_offset += 4;
                    cg_emit_addr_local(ctx->builder, bf_tmp);
                    emit_lvalue(ctx, node->left);
                    cg_emit_store_indirect(ctx->builder, CG_TYPE_POINTER);
                    cg_emit_load_local(ctx->builder, bf_tmp, CG_TYPE_POINTER);
                } else {
                    emit_lvalue(ctx, node->left);
                }
                emit_bitfield_store(ctx, bf, node->right);
                /* Ledger CC-77: the value is the field re-read, once.  The
                 * common tail below re-read it again, so `r = (v.a = 9)`
                 * left two values and the outer store took its address
                 * from the extra one (measured: a write to $F80001). */
                if (assign_discard) {
                    ctx->stmt_discard = true;
                } else if (bf_tmp >= 0) {
                    cg_emit_load_local(ctx->builder, bf_tmp, CG_TYPE_POINTER);
                    cg_emit_load_indirect(ctx->builder, 0, bitfield_unit_type(bf));
                    bitfield_extract(ctx, bf);
                } else {
                    emit_expression(ctx, node->left);
                }
                break;
            } else if (assign_type && (assign_type->kind == TYPE_STRUCT || assign_type->kind == TYPE_UNION)) {
                /* Struct/union assignment: always block copy (scalar path would
                 * use CG_TYPE_LONG which overwrites past small structs) */
                if (node->right && node->right->kind == AST_CALL) {
                    /* ISSUE-008 T0 fail-loud: a by-value struct RESULT (from a call) is not a
                     * valid block-copy source, and the by-value-return ABI is unsupported.
                     * Error cleanly instead of the generic "not an lvalue".  Workaround:
                     * assign through an out-pointer, e.g. f(&dst). */
                    sema_error(ctx, node, "assignment from a by-value struct result is not "
                                          "supported; assign through an out-pointer (e.g. f(&dst))");
                } else {
                    emit_lvalue(ctx, node->left);     /* dest address */
                    emit_struct_source(ctx, node->right);    /* source address */
                    cg_emit_block_move(ctx->builder, assign_type->size);
                }
            } else {
                /* Scalar assignment: push address, push value, store indirect.
                 * The assignment expression's value must remain on the stack
                 * after the store.  Previously this was done by re-reading the
                 * lvalue (emit_expression of the left side), which causes a
                 * spurious side-effecting read for volatile I/O pointers.
                 * Fix: duplicate the value before storing so the copy is
                 * consumed by the store and the original remains. */
                cg_type_t dst_t = cc_to_cg_type(assign_type);           /* compute type */
                cg_type_t store_t = lvalue_store_type(node->left, assign_type); /* memory type */
                emit_lvalue(ctx, node->left);
                emit_expression(ctx, node->right);
                /* Implicit conversion: widen/narrow right to match left type.
                 * node->right->type may be NULL for nodes whose type is only
                 * derivable on demand (e.g. AST_ADDR_OF) — use cc_typeof_expr
                 * as a fallback so we don't silently convert to CG_TYPE_WORD. */
                cc_type_t *rhs_t = node->right ? (node->right->type ? node->right->type
                                                                    : cc_typeof_expr(node->right))
                                              : NULL;
                cg_type_t src_t = rhs_t ? cc_to_cg_type(rhs_t) : CG_TYPE_WORD;
                /* BUGFIX 2026-07-22 (R4): assigning to a _Bool normalizes to
                 * 0/1, not a byte truncation. */
                if (assign_type && assign_type->kind == TYPE_BOOL) {
                    emit_scalar_to_bool(ctx, src_t);
                } else if (src_t != dst_t) {
                    cg_emit_convert(ctx->builder, src_t, dst_t);
                }
                /* Narrow the extended compute value to the in-memory float
                 * storage format (REAL/DOUBLE) before storing; no-op for every
                 * non-float type, where store_t == dst_t. */
                if (dst_t != store_t)
                    cg_emit_convert(ctx->builder, dst_t, store_t);
                /* Ledger CC-assign-value: so is one whose lvalue has a side
                 * effect.  Re-reading `*to++` for the value of
                 * `(*to++ = *from++) != 0` advanced `to` twice. */
                if (!assign_discard && assign_type &&
                    (assign_type->is_volatile || expr_has_side_effects(node->left))) {
                    int tsize = assign_type->size > 0 ? assign_type->size : 2;
                    if (tsize & 1) tsize++;          /* frame slots are even */
                    cg_emit_dup(ctx->builder, store_t);
                    vol_tmp = ctx->local_offset;
                    vol_tmp_t = store_t;
                    ctx->local_offset += tsize;
                    cg_emit_store_local(ctx->builder, vol_tmp, store_t);
                }
                cg_emit_store_indirect(ctx->builder, store_t);
                if (vol_tmp >= 0) {
                    cg_emit_load_local(ctx->builder, vol_tmp, vol_tmp_t);
                    if (vol_tmp_t != dst_t)
                        cg_emit_convert(ctx->builder, vol_tmp_t, dst_t);
                }
            }
            /* Assignment expression leaves the value on the stack — but only
             * when that value is actually used.  In statement context
             * (assign_discard) it is not: leaving nothing here avoids the
             * volatile RHS double-eval entirely (docs/bugs/
             * cciigs-volatile-rhs-double-eval.md) and the wasteful lvalue
             * re-read for plain assignments.  emit_statement knows not to pop.
             *
             * When the value IS used, a volatile lvalue must NOT be re-read
             * (that is a second I/O access).  It is taken from the frame slot
             * filled at the store instead -- see CC-09 above -- so a
             * side-effecting RHS runs exactly once.  For non-volatile, the
             * simpler re-read is fine. */
            if (assign_discard) {
                /* value unused — leave nothing; report it to the caller */
                ctx->stmt_discard = true;
            } else if (vol_tmp >= 0) {
                /* Already on the stack, reloaded from the frame slot above:
                 * evaluated exactly once, as C requires. */
            } else if (assign_type && assign_type->is_volatile) {
                /* Aggregate volatile assignment: no scalar value to hold.
                 * Re-emitting the RHS is still wrong for a side-effecting
                 * RHS, but an aggregate assignment's value is not usable as
                 * an operand here in any case. */
                emit_expression(ctx, node->right);
                cc_type_t *rhs_t = node->right ? (node->right->type ? node->right->type
                                                                    : cc_typeof_expr(node->right))
                                              : NULL;
                cg_type_t src_t = rhs_t ? cc_to_cg_type(rhs_t) : CG_TYPE_WORD;
                cg_type_t dst_t = cc_to_cg_type(assign_type);
                if (src_t != dst_t) cg_emit_convert(ctx->builder, src_t, dst_t);
            } else {
                emit_expression(ctx, node->left);
            }
            break;
        }

        case AST_COMPOUND_ASSIGN: {
            bool ca_discard = want_discard;
            const cc_member_t *cabf = bitfield_of(node->left);
            if (cabf) {
                emit_bitfield_update(ctx, node, cabf, compound_base_op(node->op),
                                     node->right, 0, false, ca_discard);
                break;
            }
            /* a op= b  →  a = a op b
             * BUGFIX 2026-07-22: there was a `cg_emit_dup(&a)` here "for store",
             * but the value load below (emit_expression(node->left)) reads the
             * lvalue DIRECTLY and never consumes that duplicate, so one &a (a
             * 2-word pointer) leaked on the stack after the store. As a
             * statement the leak was absorbed by frame teardown, but as an
             * expression value (`c = (b += 3)`, `a += (b += 3)`, `f(b += 3)`)
             * it buried the result under the stale address -- the value came
             * out 0/garbage while the variable itself updated correctly. The
             * single &a from emit_lvalue is exactly what store_indirect needs;
             * the dup was spurious. */
            cc_type_t *ca_type = node->type ? node->type
                                       : (node->left ? node->left->type : NULL);
            if (!ca_type && node->left)
                ca_type = cc_typeof_expr(node->left);
            cg_type_t optype = cc_to_cg_type(ca_type);
            cg_type_t ca_store = lvalue_store_type(node->left, ca_type);
            lvalue_once_t ca_lv;
            lvalue_once_begin(ctx, &ca_lv, node->left, ca_store, optype);
            lvalue_once_addr(ctx, &ca_lv);      /* Push &a (consumed by the store) */
            lvalue_once_value(ctx, &ca_lv);     /* Push a */
            /* CC-62: `a op= b` computes `a op b` in the usual arithmetic
             * conversions of a and b (a shift in a's promoted type), then
             * converts the result to a's type.  Pointer += / -= keeps a's. */
            cg_type_t ca_calc = optype;
            {
                cc_type_t *rt = node->right ? (node->right->type ? node->right->type
                                                                 : cc_typeof_expr(node->right))
                                            : NULL;
                cg_type_t rcg = rt ? cc_to_cg_type(rt) : optype;
                bool ptr = ca_type && ca_type->kind == TYPE_POINTER;
                bool shift = node->op == TOK_LSHIFT_EQ || node->op == TOK_RSHIFT_EQ;
                if (!ptr && !shift && (cg_type_is_integer(optype) || cg_type_is_float(optype)))
                    ca_calc = common_cg_type(optype, rcg);
                if (ca_calc != optype)
                    cg_emit_convert(ctx->builder, optype, ca_calc);
            }
            emit_expression(ctx, node->right);  /* Push b */
            /* For pointer += n or -= n, scale n by element size and
             * widen to LONG so the subsequent PC_ADL/PC_SBL sees a
             * 4-byte offset (it pops 4+4=8 bytes for pointer arithmetic).
             *
             * Phase 11b — C3 fix: previous code scaled via 16-bit PC_MPI
             * but left the result as a 2-byte WORD.  binop_pcode(PLUS,
             * POINTER) then emitted PC_ADL which expects two 4-byte
             * operands but the stack had pointer(4) + scaled_n(2) — 6
             * bytes instead of 8, so PC_ADL would pop the LOW half of
             * the pointer as the high-word of the offset and stack-
             * desync from there.  The byte-pointer case (size==1, no
             * scaling) had the same bug since `n` is still WORD.
             * Now: widen unconditionally for pointer arithmetic. */
            cc_type_t *ca_rhs_t = node->right
                ? (node->right->type ? node->right->type : cc_typeof_expr(node->right))
                : NULL;
            cg_type_t ca_rhs_cg = ca_rhs_t ? cc_to_cg_type(ca_rhs_t) : optype;
            if ((node->op == TOK_PLUS_EQ || node->op == TOK_MINUS_EQ) &&
                ca_type && ca_type->kind == TYPE_POINTER &&
                ca_type->base) {
                /* Pointer += / -= n: the offset must be a 4-byte LONG so the
                 * subsequent PC_ADL/PC_SBL sees 4+4 bytes.  Widen the RHS to
                 * LONG *only if it isn't already* (previously this always
                 * converted WORD→LONG, corrupting `ptr += somelong`), then
                 * scale by element size in LONG arithmetic. */
                if (ca_rhs_cg != CG_TYPE_LONG)
                    cg_emit_convert(ctx->builder, ca_rhs_cg, CG_TYPE_LONG);
                if (ca_type->base->size > 1) {
                    cg_emit_ldc_long(ctx->builder, (int32_t)ca_type->base->size);
                    cg_emit_binop(ctx->builder, PC_MPL, CG_TYPE_LONG);
                }
            } else if (ca_rhs_cg != ca_calc) {
                /* Non-pointer compound assignment: convert the RHS to the
                 * operation type so the binop sees matching operand widths,
                 * mirroring the AST_BINARY path (sema.c:867-868).  Without
                 * this, `long l; l += 1;` pushes a 2-byte RHS but PC_ADL pops
                 * 4 and desyncs the stack. */
                cg_emit_convert(ctx->builder, ca_rhs_cg, ca_calc);
            }
            pcode_t pc = binop_pcode(compound_base_op(node->op), ca_calc);
            cg_emit_binop(ctx->builder, pc, ca_calc);
            {
                /* Narrow a float/double result to the object's storage format:
                 * storing the 10-byte compute value overran a 4/8-byte object. */
                if (ca_type && ca_type->kind == TYPE_BOOL) {
                    /* Ledger CC-65: a _Bool result is the comparison with 0,
                     * not the low byte (`b += 2` gave 3, `b *= 256` gave 0). */
                    emit_scalar_to_bool(ctx, ca_calc);
                    if (ca_store != CG_TYPE_WORD)
                        cg_emit_convert(ctx->builder, CG_TYPE_WORD, ca_store);
                } else if (ca_store != ca_calc)
                    cg_emit_convert(ctx->builder, ca_calc, ca_store);
                cg_emit_store_indirect(ctx->builder, ca_store);
            }
            /* Reload result — skipped in statement context (unused value); the
             * reload is an extra read of the lvalue, an I/O access if volatile. */
            if (ca_discard)
                ctx->stmt_discard = true;   /* left nothing — report it */
            else
                lvalue_once_value(ctx, &ca_lv);
            break;
        }

        case AST_PRE_INC:
        case AST_PRE_DEC: {
            bool pi_discard = want_discard;
            const cc_member_t *pibf = bitfield_of(node->left);
            if (pibf) {
                emit_bitfield_update(ctx, node, pibf, TOK_PLUS, NULL,
                                     node->kind == AST_PRE_INC ? 1 : -1, false, pi_discard);
                break;
            }
            /* ++a: addr, load, inc/dec, store, reload.
             * BUGFIX 2026-07-22 (R1): the old `cg_emit_dup(POINTER)` here was
             * spurious -- the value load below reads the lvalue directly and
             * never consumes the duplicate, so one address (2 words) leaked on
             * the stack after the store, burying the reloaded result. As a
             * statement the leak was absorbed by frame teardown; as an rvalue
             * (`b=++a`, `a[++k]`, `*--q`) the consumer read the stale address,
             * and for long/long long optype the extra words desynced the stack
             * and faulted. Same root cause as the compound-assign fix (caa9dd8).
             * The single addr from emit_lvalue is what store_indirect needs. */
            cc_type_t *pi_type = node->type ? node->type
                                       : (node->left ? node->left->type : NULL);
            if (!pi_type && node->left)
                pi_type = cc_typeof_expr(node->left);
            cg_type_t optype = cc_to_cg_type(pi_type);
            cg_type_t pi_store = lvalue_store_type(node->left, pi_type);
            lvalue_once_t pi_lv;
            lvalue_once_begin(ctx, &pi_lv, node->left, pi_store, optype);
            lvalue_once_addr(ctx, &pi_lv);
            lvalue_once_value(ctx, &pi_lv);
            /* Scale by element size for pointer types */
            int step = 1;
            if (pi_type && pi_type->kind == TYPE_POINTER &&
                pi_type->base && pi_type->base->size > 0) {
                step = pi_type->base->size;
            }
            if (cg_type_is_float(optype)) {
                /* ++/-- on a float adds or subtracts 1.0: PC_INC is an integer
                 * INA on the low word, which never changed a float's value. */
                cg_emit_ldc_real(ctx->builder, 1.0);
                cg_emit_binop(ctx->builder,
                              binop_pcode(node->kind == AST_PRE_INC ? TOK_PLUS : TOK_MINUS,
                                          optype), optype);
            } else if (node->kind == AST_PRE_INC) {
                cg_emit_inc(ctx->builder, step, optype);
            } else {
                cg_emit_dec(ctx->builder, step, optype);
            }
            /* Ledger CC-65: a _Bool steps to 0 or 1, not 2 or -1. */
            if (pi_type && pi_type->kind == TYPE_BOOL)
                emit_scalar_to_bool(ctx, optype);
            {
                /* a float/double: narrow to the object's storage format */
                if (pi_store != optype)
                    cg_emit_convert(ctx->builder, optype, pi_store);
                cg_emit_store_indirect(ctx->builder, pi_store);
            }
            /* Reload the incremented value — unless the result is unused (the
             * `++vreg;` statement), where the reload is an extra I/O read. */
            if (pi_discard)
                ctx->stmt_discard = true;   /* left nothing — report it */
            else
                lvalue_once_value(ctx, &pi_lv);
            break;
        }

        case AST_POST_INC:
        case AST_POST_DEC: {
            bool po_discard = want_discard;
            const cc_member_t *pobf = bitfield_of(node->left);
            if (pobf) {
                emit_bitfield_update(ctx, node, pobf, TOK_PLUS, NULL,
                                     node->kind == AST_POST_INC ? 1 : -1, true, po_discard);
                break;
            }
            /* a++: push old value, push addr, push current value, inc/dec, store.
             * store_indirect consumes addr(4) + new_val(2), leaving old_val.
             * In statement context the old value is unused: skip pushing it so
             * `vreg++;` reads the lvalue once (load/inc/store) with no extra read
             * and leaves nothing for emit_statement to pop. */
            cc_type_t *po_type = node->type ? node->type
                                       : (node->left ? node->left->type : NULL);
            if (!po_type && node->left)
                po_type = cc_typeof_expr(node->left);
            cg_type_t optype = cc_to_cg_type(po_type);
            cg_type_t po_store = lvalue_store_type(node->left, po_type);
            lvalue_once_t po_lv;
            lvalue_once_begin(ctx, &po_lv, node->left, po_store, optype);
            if (!po_discard)
                lvalue_once_value(ctx, &po_lv);  /* old value on stack */
            lvalue_once_addr(ctx, &po_lv);       /* address for store */
            lvalue_once_value(ctx, &po_lv);      /* current value to increment */
            /* Scale by element size for pointer types */
            int step = 1;
            if (po_type && po_type->kind == TYPE_POINTER &&
                po_type->base && po_type->base->size > 0) {
                step = po_type->base->size;
            }
            if (cg_type_is_float(optype)) {
                /* ++/-- on a float adds or subtracts 1.0 (see the prefix form) */
                cg_emit_ldc_real(ctx->builder, 1.0);
                cg_emit_binop(ctx->builder,
                              binop_pcode(node->kind == AST_POST_INC ? TOK_PLUS : TOK_MINUS,
                                          optype), optype);
            } else if (node->kind == AST_POST_INC) {
                cg_emit_inc(ctx->builder, step, optype);
            } else {
                cg_emit_dec(ctx->builder, step, optype);
            }
            /* Ledger CC-65: a _Bool steps to 0 or 1, not 2 or -1. */
            if (po_type && po_type->kind == TYPE_BOOL)
                emit_scalar_to_bool(ctx, optype);
            {
                /* a float/double: narrow to the object's storage format */
                if (po_store != optype)
                    cg_emit_convert(ctx->builder, optype, po_store);
                cg_emit_store_indirect(ctx->builder, po_store);
            }
            /* Old value remains from the first emit_expression, unless it was
             * skipped for an unused result — report that nothing was left. */
            if (po_discard)
                ctx->stmt_discard = true;
            break;
        }

        case AST_VA_ARG: {
            /* Ledger CC-70: __builtin_va_arg(ap, T).  ap steps over T's
             * argument slot (cc_va_slot_size: ten bytes for a floating type,
             * pushed as an extended; a word for a char) and the value is read
             * from the slot it stepped over.  A floating value is read as
             * the extended it is, which is also its compute type. */
            const cc_type_t *t = node->type;
            if (t && (cc_type_is_struct_or_union(t) || t->kind == TYPE_ARRAY ||
                      t->kind == TYPE_VOID)) {
                sema_error(ctx, node, "va_arg of a struct, union, array or void type "
                                      "is not supported");
                cg_emit_ldc_word(ctx->builder, 0);
                break;
            }
            int slot = cc_va_slot_size(t);
            emit_lvalue(ctx, node->left);                        /* &ap */
            emit_expression(ctx, node->left);                    /* ap */
            cg_emit_ldc_long(ctx->builder, slot);
            cg_emit_binop(ctx->builder, binop_pcode(TOK_PLUS, CG_TYPE_POINTER),
                          CG_TYPE_POINTER);
            cg_emit_store_indirect(ctx->builder, CG_TYPE_POINTER); /* ap += slot */
            emit_expression(ctx, node->left);
            cg_emit_ldc_long(ctx->builder, slot);
            cg_emit_binop(ctx->builder, binop_pcode(TOK_MINUS, CG_TYPE_POINTER),
                          CG_TYPE_POINTER);                     /* the slot */
            cg_emit_load_indirect(ctx->builder, 0, cc_to_cg_type((cc_type_t *)t));
            break;
        }

        case AST_ADDR_OF:
            emit_lvalue(ctx, node->left);
            break;

        case AST_DEREF: {
            emit_expression(ctx, node->left);
            /* Dereferencing a function pointer is a no-op — functions decay
             * back to pointers immediately (C standard 6.3.2.1p4) */
            if (node->left && node->left->type &&
                node->left->type->kind == TYPE_POINTER &&
                node->left->type->base &&
                node->left->type->base->kind == TYPE_FUNCTION)
                break;
            /* Compute deref type: node->type may be NULL (parser doesn't set it).
             * Use cc_typeof_expr to walk the AST and infer the type. */
            cc_type_t *deref_type = node->type;
            if (!deref_type)
                deref_type = cc_typeof_expr((cc_ast_t *)node) /* read-only; not const-declared */;
            cg_type_t deref_storage = cc_to_cg_storage_type(deref_type);
            cg_emit_load_indirect(ctx->builder, 0, deref_storage);
            if (cg_type_is_float(deref_storage))
                cg_emit_convert(ctx->builder, deref_storage, CG_TYPE_EXTENDED);
            break;
        }

        case AST_SUBSCRIPT: {
            /* arr[i] = *(arr + i * elem_size) */
            emit_lvalue(ctx, node);
            cc_type_t *sub_type = node->type;
            if (!sub_type)
                sub_type = cc_typeof_expr((cc_ast_t *)node) /* read-only; not const-declared */;
            /* BUGFIX 2026-07-22 (R10): if the subscript RESULT is itself an
             * array (a row of a multidim array, e.g. `m[i]` where m is T[][N]),
             * it decays to a pointer to its first element (6.3.2.1p3) -- the
             * address IS the value, so do NOT load its contents. Loading turned
             * `int *row = m[i]` into row = {m[i][0], m[i][1]}. */
            if (sub_type && sub_type->kind == TYPE_ARRAY) break;
            cg_type_t sub_storage = cc_to_cg_storage_type(sub_type);
            cg_emit_load_indirect(ctx->builder, 0, sub_storage);
            if (cg_type_is_float(sub_storage))
                cg_emit_convert(ctx->builder, sub_storage, CG_TYPE_EXTENDED);
            break;
        }

        case AST_MEMBER:
        case AST_ARROW: {
            /* Check if left is a non-lvalue (function call, compound literal, etc.)
             * For these, we can't get an address — extract member from stack value */
            if (node->kind == AST_MEMBER && node->left &&
                (node->left->kind == AST_CALL || node->left->kind == AST_COMPOUND_LIT ||
                 node->left->kind == AST_TERNARY)) {
                emit_expression(ctx, node->left);
                /* Struct is on the p-code stack as CG_TYPE_LONG (4 bytes).
                 * Extract member at the right offset via shift+truncate.
                 * BUGFIX 2026-07-22 (R11): guarded on node->left->type, which is
                 * NULL for a by-value struct-return call (`mk(...).x`), so NO
                 * extraction happened and the whole 4-byte struct was left for
                 * the 2-byte store -> stack corruption. Resolve the call's return
                 * type via cc_typeof_expr (its AST_CALL case yields the callee
                 * return type). */
                cc_type_t *lst = node->left->type ? node->left->type
                                                  : cc_typeof_expr(node->left);
                if (lst && node->name) {
                    cc_member_t *m = cc_type_find_member(lst, node->name);
                    if (!m) {
                        char msg[192];
                        snprintf(msg, sizeof(msg),
                                 "no member named '%s' in %s",
                                 node->name,
                                 lst->tag ? lst->tag : "this struct/union");
                        sema_error(ctx, node, msg);
                    }
                    if (m && m->bit_width > 0) {
                        /* the field's bits, from the value widened to a long */
                        cg_type_t src_cgt = cc_to_cg_type(lst);
                        if (!cg_type_is_long_sized(src_cgt))
                            cg_emit_convert(ctx->builder, src_cgt, CG_TYPE_ULONG);
                        bitfield_extract_from(ctx, m, CG_TYPE_ULONG,
                                              m->offset * 8 + m->bit_offset);
                    } else if (m) {
                        cg_type_t member_cgt = m->type ? cc_to_cg_type(m->type) : CG_TYPE_WORD;
                        if (m->offset > 0) {
                            /* The 32-bit shift helper (~LSHR32) takes a LONG
                             * count (operand at 8,S/10,S).  Push the shift
                             * amount as a long, not a word, or ~LSHR32 reads the
                             * operand off by two bytes and returns garbage for
                             * any member past offset 0 (e.g. mk(...).y). */
                            cg_emit_ldc_long(ctx->builder, (int32_t)(m->offset * 8));
                            cg_emit_binop(ctx->builder, PC_SLR, CG_TYPE_ULONG);
                        }
                        cg_type_t src_cgt = cc_to_cg_type(lst);
                        if (src_cgt != member_cgt) {
                            cg_emit_convert(ctx->builder, src_cgt, member_cgt);
                        }
                    }
                }
                break;
            }
            emit_lvalue(ctx, node);
            {
                /* A bit-field: load the bytes it touches, shift down, mask,
                 * sign-extend (CC-15: through any base; CC-16: at its width). */
                const cc_member_t *rbf = bitfield_of(node);
                if (rbf) {
                    cg_emit_load_indirect(ctx->builder, 0, bitfield_unit_type(rbf));
                    bitfield_extract(ctx, rbf);
                    break;
                }
            }
            {
                cc_type_t *ind_type = node->type ? node->type : cc_typeof_expr((cc_ast_t *)node) /* read-only; not const-declared */;
                /* A member that is an array decays to its address (6.3.2.1p3):
                 * the address just pushed IS the value.  Loading through it read
                 * the array's first four bytes as a pointer, so `p->bitmap` passed
                 * garbage (the GSnux differential's sched pick). */
                if (ind_type && ind_type->kind == TYPE_ARRAY)
                    break;
                cg_type_t ind_storage = cc_to_cg_storage_type(ind_type);
                cg_emit_load_indirect(ctx->builder, 0, ind_storage);
                if (cg_type_is_float(ind_storage))
                    cg_emit_convert(ctx->builder, ind_storage, CG_TYPE_EXTENDED);
            }
            break;
        }

        case AST_CALL: {
            /* Check for C math built-in functions first */
            if (try_emit_math_builtin(ctx, node))
                break;
            /* Check for C string/memory built-in functions */
            if (try_emit_string_builtin(ctx, node))
                break;

            /* Determine the callee's calling convention.  A `pascal`-typed
             * callee (direct function type, or a pointer-to-pascal-function)
             * pushes its args LEFT-TO-RIGHT and the CALLEE pops them; the
             * default C convention pushes RIGHT-TO-LEFT and the caller pops. */
            bool call_is_pascal = false;
            /* ORCA/C `inline(code, addr)`: a toolbox call reached by address
             * (LDX #code ; JSL addr) with the Pascal frame -- result space
             * first, arguments left to right, callee pops. */
            const cc_type_t *inline_ft = NULL;
            {
                cc_type_t *cft = node->left ? node->left->type : NULL;
                if (cft && cft->kind == TYPE_FUNCTION)
                    call_is_pascal = cft->is_pascal;
                else if (cft && cft->kind == TYPE_POINTER &&
                         cft->base && cft->base->kind == TYPE_FUNCTION)
                    call_is_pascal = cft->base->is_pascal;
                if (node->left && node->left->kind == AST_IDENT &&
                    cft && cft->kind == TYPE_FUNCTION && cft->has_inline) {
                    inline_ft = cft;
                    call_is_pascal = true;
                }
            }
            int inline_ret_words = 0;
            if (inline_ft) {
                cc_type_t *rt = inline_ft->base;
                int rsz = (rt && rt->kind != TYPE_VOID) ? cg_type_size(cc_to_cg_type(rt)) : 0;
                if (rsz > 4) {
                    sema_error(ctx, node, "inline() toolbox call: results wider than a long are not supported");
                    rsz = 4;
                }
                inline_ret_words = rsz == 0 ? 0 : (rsz <= 2 ? 1 : 2);
                if (inline_ret_words > 0)
                    cg_emit_result_space(ctx->builder, inline_ret_words);
            } else {
                /* Ledger CC-78: a long long result is written by the callee
                 * into eight bytes the caller reserves first. */
                const cc_type_t *cft = node->left ? node->left->type : NULL;
                if (cft && cft->kind == TYPE_POINTER) cft = cft->base;
                if (cft && cft->kind == TYPE_FUNCTION && cft->base &&
                    cg_type_is_quad_sized(cc_to_cg_type(cft->base))) {
                    if (call_is_pascal)
                        sema_error(ctx, node, "calling a pascal function returning a "
                                              "64-bit value (long long) is not supported");
                    else
                        cg_emit_result_space(ctx->builder, 4);
                }
            }

            /* Push arguments: R-to-L for C, L-to-R for Pascal/toolbox. */
            int arg_bytes = 0;
            int nargs = node->child_count;
            for (int k = 0; k < nargs; k++) {
                int i = call_is_pascal ? k : (nargs - 1 - k);
                emit_expression(ctx, node->children[i]);
                /* Use cc_typeof_expr as fallback when AST node type is
                 * unresolved (e.g. AST_ADDR_OF nodes created by parser
                 * without setting ->type). Without this, pointer args
                 * from &local get counted as 2 bytes instead of 4,
                 * causing a stack leak and wrong arg offsets. */
                cc_type_t *child_type = node->children[i]->type;
                if (!child_type)
                    child_type = cc_typeof_expr(node->children[i]);
                /* ISSUE-008 T0 fail-loud: the Phase-4 byref-struct ABI is incomplete
                 * (the arg-push side exists but the receive-side address arithmetic in
                 * AST_MEMBER/AST_SUBSCRIPT does not follow the pointer).  Rather than
                 * silently emit a truncated/garbage push, error cleanly.  Workaround:
                 * pass the struct's address (e.g. f(&x)).  Exact-size-4 structs ride the
                 * CG_TYPE_LONG value path and are allowed (cc_is_byref_struct gates on
                 * size != 4).  The full sret/byref ABI is deferred (T1). */
                if (cc_is_byref_struct(child_type)) {
                    sema_error(ctx, node, "passing a struct/union by value is not supported; "
                                          "pass its address (e.g. f(&x))");
                }
                cg_type_t argt = cc_to_cg_type(child_type);
                /* Convert the actual arg to the callee prototype's param type when
                 * their PUSHED widths differ (C call-site default conversions). cciigs
                 * sizes the push by the ARGUMENT's type, but the callee prologue
                 * reserves by the PARAM type, so e.g. an int passed to a `long` param
                 * pushes 2 where 4 is reserved -> the callee reads the high word off
                 * the stack. Guard on the CLAMPED push width (not raw size) so
                 * same-width pairs (char->int, pointer<->long) are untouched; skip
                 * floats (SANE conversions ride other paths) + byref-structs (errored
                 * above). Same mechanism as AST_CAST: cg_emit_convert on the value. */
                {
                    cc_type_t *ft = node->left ? node->left->type : NULL;
                    if (ft && ft->kind == TYPE_POINTER && ft->base)
                        ft = ft->base;                       /* function pointer */
                    if (ft && ft->kind == TYPE_FUNCTION && ft->params &&
                        i < ft->param_count && ft->params[i] &&
                        !cc_is_byref_struct(ft->params[i])) {
                        cg_type_t paramt = cc_to_cg_type(ft->params[i]);
                        int aw = cg_type_size(argt);   if (aw < 2) aw = 2;
                        int pw = cg_type_size(paramt); if (pw < 2) pw = 2;
                        if (ft->params[i]->kind == TYPE_BOOL) {
                            /* _Bool is passed as one normalized word, even
                             * when the actual scalar already has word size. */
                            emit_scalar_to_bool(ctx, argt);
                            argt = paramt;
                        } else if (aw != pw ||
                                   cg_type_is_float(argt) != cg_type_is_float(paramt) ||
                                   ((paramt == CG_TYPE_BYTE || paramt == CG_TYPE_UBYTE) &&
                                    argt != paramt)) {
                            /* Ledger CC-59: as if by assignment (C99
                             * 6.5.2.2p7).  An integer to a floating parameter
                             * (or back) pushed the argument's own format, and
                             * a value for a char parameter arrived unreduced:
                             * `g(0x1FF)` to an unsigned char read $1FF. */
                            cg_emit_convert(ctx->builder, argt, paramt);
                            argt = paramt;
                        }
                    }
                }
                int push_sz = cg_type_size(argt);
                if (push_sz < 2) push_sz = 2; /* 65816 PHA always pushes 16 bits */
                arg_bytes += push_sz;
            }
            /* Call */
            cg_type_t ret_type = CG_TYPE_WORD;
            if (node->left && node->left->type) {
                if (node->left->type->kind == TYPE_FUNCTION) {
                    ret_type = cc_to_cg_type(node->left->type->base);
                } else if (node->left->type->kind == TYPE_POINTER &&
                           node->left->type->base &&
                           node->left->type->base->kind == TYPE_FUNCTION) {
                    ret_type = cc_to_cg_type(node->left->type->base->base);
                }
            }
            if (inline_ft) {
                cg_emit_inline_call(ctx->builder, inline_ft->inline_code,
                                    inline_ft->inline_addr, arg_bytes, ret_type);
            } else if (node->left && node->left->kind == AST_IDENT &&
                ((node->left->type && node->left->type->kind == TYPE_FUNCTION) ||
                 (!node->left->sym && node->left->name))) {
                /* Ledger CC-implicit-call.  A name with no declaration in
                 * scope is, in a call, `extern int name();` (C89 3.3.2.2): the
                 * parser gives it the type int and no symbol.  It is called
                 * directly, like any declared function; it used to be loaded
                 * as a word variable and called through. */
                /* C-CCITOOLBOX: a direct call to a sigdb-known toolbox function
                 * lowers to the byte-proven toolglue frame (LDX #callnum / JSL
                 * $E10000) instead of a hand-glued `JSL <name>`.  The args were
                 * just pushed C right-to-left above (the same layout the proven
                 * resource_glue.s consumes), so the frame re-pushes them in
                 * toolbox/Pascal order INLINE.  Name-lookup matches exactly what
                 * the asm-side _TOOL desugar does (dir_rosetta.c). ADDITIVE: a
                 * non-toolbox name falls through to the unchanged JSL path. */
                /* C-GSOSCALL (Phase 4): a direct call to a sigdb class-1 GS/OS
                 * function (e.g. GetFileInfoGS) lowers to the inline class-1
                 * dispatch (jsl $E100A8 ; dc i2'selector' ; dc i4'<blk ptr>'),
                 * mirroring the asm _GSOSCALL desugar (dir_rosetta.c).  MVP
                 * shape: the C call takes ONE argument, a pointer to the
                 * pre-built param-block (the C-GSOSREC layout); the runtime
                 * pointer is patched into the inline slot.  Type-check the arg
                 * count (must be 1) fail-loud.  ADDITIVE: a non-GS/OS name
                 * falls through to the toolbox / JSL paths unchanged. */
                const sig_gsos_t *gcall = sigdb_find_gsos(node->left->name);
                if (gcall) {
                    if (node->child_count != 1) {
                        char gmsg[160];
                        snprintf(gmsg, sizeof(gmsg),
                            "class-1 GS/OS call '%s' expects 1 argument "
                            "(a pointer to its parameter block), got %d",
                            node->left->name, node->child_count);
                        sema_error(ctx, node, gmsg);
                    }
                    cg_emit_gsos_call(ctx->builder, (int)gcall->callnum,
                                      arg_bytes, ret_type);
                    break;
                }

                const sig_tool_t *tool = sigdb_find_tool(node->left->name);
                if (tool) {
                    int param_words[64];
                    int nkinds = (int)tool->nparams;
                    for (int pi = 0; pi < (int)tool->nparams && pi < 64; pi++)
                        param_words[pi] = sigdb_kind_words(
                            tool->params ? tool->params[pi] : SIG_W2);
                    /* Ledger CC-point-arg.  ORCA/C passes a Point by value where
                     * the toolbox takes two words (FindControl(&h, ev.where,
                     * w)): sigdb records W2,W2, the C call has one 4-byte
                     * struct argument, pushed high word first exactly as one
                     * 4-byte toolbox parameter is.  When the counts differ,
                     * match the arguments to the words: a 4-byte struct over
                     * two one-word parameters is one 4-byte parameter.  Equal
                     * counts keep the per-parameter path unchanged. */
                    if (node->child_count != (int)tool->nparams) {
                        int merged[64], nm = 0, p = 0;
                        bool ok = true;
                        for (int ci = 0; ci < node->child_count && ok; ci++) {
                            /* as the argument loop above types it */
                            cc_type_t *at = node->children[ci] ? node->children[ci]->type : NULL;
                            if (!at && node->children[ci])
                                at = cc_typeof_expr(node->children[ci]);
                            bool four_byte_struct = at && (at->kind == TYPE_STRUCT ||
                                                           at->kind == TYPE_UNION) &&
                                                    cc_type_sizeof(at) == 4;
                            if (p >= (int)tool->nparams || nm >= 64) {
                                ok = false;
                            } else if (four_byte_struct && param_words[p] == 1 &&
                                       p + 1 < (int)tool->nparams && param_words[p + 1] == 1) {
                                merged[nm++] = 2;
                                p += 2;
                            } else {
                                merged[nm++] = param_words[p++];
                            }
                        }
                        if (ok && nm == node->child_count && p == (int)tool->nparams) {
                            memcpy(param_words, merged, sizeof(int) * (size_t)nm);
                            nkinds = nm;
                        } else {
                            /* Type-check arg count vs the DB (fail loud, as _TOOL does). */
                            char tbmsg[160];
                            snprintf(tbmsg, sizeof(tbmsg),
                                "toolbox call '%s' expects %d argument(s), got %d",
                                node->left->name, (int)tool->nparams, node->child_count);
                            sema_error(ctx, node, tbmsg);
                        }
                    }
                    int ret_words = sigdb_kind_words(tool->ret);
                    cg_emit_toolbox_call(ctx->builder, (int)tool->callnum,
                                         ret_words, ret_type, param_words,
                                         nkinds, arg_bytes);
                    break;
                }
                /* Direct call to named function (pascal-aware: a `pascal` user
                 * function popped its own args, so the caller must not). */
                if (!node->left->sym)
                    cg_decl_extern(ctx->builder, node->left->name);   /* implicit */
                cg_emit_call_conv(ctx->builder,
                                  internal_name(ctx, node->left->sym, node->left->name), arg_bytes,
                                  ret_type, call_is_pascal);
            } else {
                /* Indirect call through function pointer (or expression).
                 * A pointer-to-pascal-function pops its own args. */
                emit_expression(ctx, node->left);
                cg_emit_call_indirect_conv(ctx->builder, arg_bytes, ret_type,
                                           call_is_pascal);
            }
            break;
        }

        case AST_CAST:
            /* GSnux R0 (3): a cast to void evaluates its operand for its side
             * effects only (ISO C 6.3.2.2) and yields nothing.  It used to leave
             * the operand's value on the stack: the enclosing statement then saw
             * a void result and popped nothing, so `(void)x;` -- Linux's own
             * is_aligned() in sort -- unbalanced the frame.  Evaluate the
             * operand in discard context, exactly as a statement does. */
            if (node->type && node->type->kind == TYPE_VOID) {
                if (node->left) {
                    ctx->stmt_discard = true;
                    emit_expression(ctx, node->left);
                    if (ctx->stmt_discard)
                        ctx->stmt_discard = false;
                    else
                        discard_expr_value(ctx, node->left);
                }
                break;
            }
            emit_expression(ctx, node->left);
            /* BUGFIX 2026-07-22 (R4): conversion to _Bool must yield 0 or 1
             * (ISO C 6.3.1.2), not a byte truncation -- `(_Bool)256` was 0
             * (256 & 0xFF), `(_Bool)5` was 5. _Bool collapses to UBYTE in cg, so
             * detect it at the C-type level and emit (value != 0) at the source
             * width. */
            if (node->type && node->type->kind == TYPE_BOOL && node->left) {
                cc_type_t *bf = node->left->type ? node->left->type : cc_typeof_expr(node->left);
                cg_type_t bfrom = bf ? cc_to_cg_type(bf) : CG_TYPE_WORD;
                emit_scalar_to_bool(ctx, bfrom);
                break;
            }
            /* BUGFIX 2026-07-22 (docs/bugs/cciigs-int-trunc-store.md):
             * node->left->type is NULL for operands whose type is only derivable
             * on demand (e.g. a binary expression like `a-b`). The old guard
             * required node->left->type non-NULL, so `(int)(a-b)` emitted NO
             * conversion -- the long result stayed 2 words on the stack, and a
             * following word store-indirect then consumed the high word as the
             * destination pointer. Fall back to cc_typeof_expr, exactly as the
             * scalar-assignment path already does (sema.c:1107). */
            if (node->type && node->left) {
                cc_type_t *from_t = node->left->type ? node->left->type
                                                     : cc_typeof_expr(node->left);
                if (from_t) {
                    cg_type_t from = cc_to_cg_type(from_t);
                    cg_type_t to = cc_to_cg_type(node->type);
                    if (from != to) {
                        cg_emit_convert(ctx->builder, from, to);
                    }
                }
            }
            break;

        case AST_SIZEOF_TYPE:
            cg_emit_ldc_word(ctx->builder, (int16_t)node->val.int_val);
            break;

        case AST_SIZEOF_EXPR: {
            /* sizeof(expr) - emit constant, don't evaluate expr.
             * BUGFIX 2026-07-22: node->left->type is NULL for operands whose
             * type is derived on demand (e.g. `a[0]`, a subscript), so this used
             * to default to 2 -- `sizeof(a[0])` for `long a[10]` yielded 2, not
             * 4, silently corrupting the ubiquitous
             * `sizeof(arr)/sizeof(arr[0])` element-count idiom. Fall back to
             * cc_typeof_expr, same fix as AST_CAST (4df9eea). */
            cg_emit_ldc_word(ctx->builder, (int16_t)sizeof_operand(node->left, 2));
            break;
        }

        case AST_TERNARY: {
            /* cond ? then : else — promote both branches to common type */
            int else_label = cg_new_label(ctx->builder);
            int end_label = cg_new_label(ctx->builder);
            emit_condition(ctx, node->cond);
            cg_emit_fjp(ctx->builder, else_label);

            /* Both arms become the conditional's own type, the one every
             * consumer converts from (cc_typeof_expr; C11 6.5.15p5). The
             * arms' ->type can be unset (a call), and joining on that
             * pushed 2 bytes where the consumer popped 4 (ledger CG-06).
             * Struct and void arms are not converted. */
            cc_type_t *ltt = node->left ? cc_typeof_expr(node->left) : NULL;
            cc_type_t *rtt = node->right ? cc_typeof_expr(node->right) : NULL;
            cc_type_t *jt = node->type ? node->type : cc_typeof_expr((cc_ast_t *)node);
            bool scalar = ltt && rtt && jt &&
                          cc_type_is_scalar(ltt) && cc_type_is_scalar(rtt) &&
                          cc_type_is_scalar(jt);
            cg_type_t lt = scalar ? cc_to_cg_type(ltt) : CG_TYPE_WORD;
            cg_type_t rt = scalar ? cc_to_cg_type(rtt) : CG_TYPE_WORD;
            cg_type_t common = scalar ? cc_to_cg_type(jt) : CG_TYPE_WORD;

            emit_expression(ctx, node->left);
            if (lt != common) cg_emit_convert(ctx->builder, lt, common);
            cg_emit_ujp(ctx->builder, end_label);
            cg_emit_label(ctx->builder, else_label);
            emit_expression(ctx, node->right);
            if (rt != common) cg_emit_convert(ctx->builder, rt, common);
            cg_emit_label(ctx->builder, end_label);
            break;
        }

        case AST_COMPOUND_LIT: {
            /* C99 compound literal: (type){init} */
            if (node->type && cc_type_is_scalar(node->type) &&
                node->left && node->left->kind == AST_INIT_LIST &&
                node->left->child_count > 0) {
                /* Scalar compound literal: just emit the init value */
                emit_expression(ctx, node->left->children[0]);
                cc_ast_t *value = node->left->children[0];
                cg_type_t src = cc_to_cg_type(value->type ? value->type
                                                         : cc_typeof_expr(value));
                cg_type_t dst = cc_to_cg_type(node->type);
                if (node->type->kind == TYPE_BOOL)
                    emit_scalar_to_bool(ctx, src);
                else if (src != dst)
                    cg_emit_convert(ctx->builder, src, dst);
            } else if (node->type && iw_aggregate(node->type) &&
                       node->left && node->left->kind == AST_INIT_LIST) {
                /* An aggregate compound literal is an object (C 6.5.2.5): it is
                 * built in its frame slot by the initializer engine (CC-14).  An
                 * array's value is its address.  A struct's is loaded the way any
                 * struct value is; it replaced code that pushed the members
                 * positionally, ignoring designators, elision and bit-fields.
                 * The array case pushed a zero word, which the 4-byte pointer
                 * store then read with two bytes of stack it never pushed. */
                emit_lvalue(ctx, node);
                if (cc_type_is_struct_or_union(node->type))
                    cg_emit_load_indirect(ctx->builder, 0, cc_to_cg_type(node->type));
            } else if (node->left && node->left->kind != AST_INIT_LIST) {
                /* Single expression init */
                emit_expression(ctx, node->left);
            } else {
                cg_emit_ldc_word(ctx->builder, 0);
            }
            break;
        }

        case AST_COMMA:
            emit_expression(ctx, node->left);
            /* Discard the left operand's value (comma yields the right). Use
             * the shared helper so non-trivial left operands (assignments,
             * calls, sub-word results) are popped at the correct width. */
            discard_expr_value(ctx, node->left);
            emit_expression(ctx, node->right);
            break;

        default:
            sema_error(ctx, node, "unsupported expression type");
            cg_emit_ldc_word(ctx->builder, 0);
            break;
    }
}

/* Pop and discard the value that evaluating `expr` left on the stack.
 * Several AST kinds infer their result type locally without writing it back
 * to expr->type, so we re-derive it here.  Values are always pushed as at
 * least a 2-byte word, so a sub-word (char/byte) result must still pop 2
 * bytes — otherwise statements like `getchar();` leak 1 byte per use and the
 * stack drifts until the return address is corrupted.  A void result pushes
 * nothing and must not be popped. */
/* Ledger CC-builtin-discard.  The bytes a call lowered by
 * try_emit_string_builtin() leaves, 0 when `node` is not one.  The lowered
 * call's result does not depend on how (or whether) the function is declared,
 * except strlen's, which is widened to the declared type.  Ledger
 * CC-voidbuiltin: -1 for free and exit, lowered to the void ~free and ~exit,
 * which leave nothing (undeclared, each was an int function, and its
 * statement popped a word of the caller's frame). */
static int string_builtin_result_bytes(const cc_ast_t *node) {
    if (!node || node->kind != AST_CALL) return 0;
    if (!node->left || node->left->kind != AST_IDENT || !node->left->name) return 0;
    if (callee_defined_in_tu(node)) return 0;
    const char *name = node->left->name;
    int n = node->child_count;
    if (strcmp(name, "strlen") == 0 && n >= 1) {
        cc_type_t *ret_ty = cc_typeof_expr((cc_ast_t *)node);
        cg_type_t ret_cg = ret_ty ? cc_to_cg_type(ret_ty) : CG_TYPE_WORD;
        int size = cg_type_size(ret_cg);
        return (ret_cg == CG_TYPE_WORD || ret_cg == CG_TYPE_UWORD || size < 2) ? 2 : size;
    }
    if (strcmp(name, "strcmp") == 0 && n >= 2) return 2;
    if (strcmp(name, "strcpy") == 0 && n >= 2) return 4;
    if (strcmp(name, "memcpy") == 0 && n >= 3) return 4;
    if (strcmp(name, "memset") == 0 && n >= 3) return 4;
    if (strcmp(name, "malloc") == 0 && n >= 1) return 4;
    if ((strcmp(name, "free") == 0 || strcmp(name, "exit") == 0) && n >= 1) return -1;
    return 0;
}

static void discard_expr_value(sema_ctx_t *ctx, cc_ast_t *expr) {
    if (!expr) return;
    /* A lowered built-in leaves its own result, declared or not. */
    int builtin = string_builtin_result_bytes(expr);
    if (builtin) {
        if (builtin > 0) cg_emit_pop(ctx->builder, builtin);
        return;
    }
    cc_type_t *etype = expr->type;
    if (!etype) {
        switch (expr->kind) {
            case AST_ASSIGN:
            case AST_COMPOUND_ASSIGN:
            case AST_PRE_INC:
            case AST_PRE_DEC:
            case AST_POST_INC:
            case AST_POST_DEC:
                if (expr->left)
                    etype = expr->left->type ? expr->left->type
                                             : cc_typeof_expr(expr->left);
                break;

            case AST_TERNARY:
                /* The joined type both arms were converted to (CG-06). */
                etype = cc_typeof_expr(expr);
                break;

            case AST_CALL: {
                /* Derive the return type from the called function: expr->left
                 * is the function expression, whose type is TYPE_FUNCTION
                 * (direct) or TYPE_POINTER->TYPE_FUNCTION (indirect).  An
                 * unknown callee (implicit decl) leaves etype NULL → no pop,
                 * the conservative pre-existing behavior. */
                cc_type_t *ft = expr->left ? expr->left->type : NULL;
                if (ft && ft->kind == TYPE_FUNCTION)
                    etype = ft->base;
                else if (ft && ft->kind == TYPE_POINTER &&
                         ft->base && ft->base->kind == TYPE_FUNCTION)
                    etype = ft->base->base;
                /* An implicitly declared function returns int (CC-implicit-call). */
                else if (expr->left && expr->left->kind == AST_IDENT && !expr->left->sym)
                    etype = cc_type_int();
                break;
            }

            case AST_DEREF:
            case AST_SUBSCRIPT:
                if (expr->left && expr->left->type && expr->left->type->base)
                    etype = expr->left->type->base;
                break;

            case AST_MEMBER:
            case AST_ARROW:
            case AST_BINARY:
            case AST_UNARY:
                etype = cc_typeof_expr(expr);
                break;

            case AST_COMMA:
                /* Comma evaluates to its RIGHT operand; the left is discarded
                 * internally.  cc_typeof_expr has no AST_COMMA case (defaults
                 * to int), so derive from the right operand explicitly. */
                if (expr->right)
                    etype = expr->right->type ? expr->right->type
                                              : cc_typeof_expr(expr->right);
                break;

            default:
                break;
        }
    }
    if (etype && !cc_type_is_void(etype)) {
        int psz = cg_type_size(cc_to_cg_type(etype));
        if (psz > 0 && psz < 2) psz = 2;   /* min word: values push >= 2 bytes */
        cg_emit_pop(ctx->builder, psz);
    }
}

/*===========================================================================
 * Statement Emission
 *===========================================================================*/

/* -g provenance (LOOPA-10).  The builder tags every IR node with the location
 * current when it is emitted, so the location must be (re)stated before EVERY
 * run of code a construct emits, not only at a statement's start: a for-step, a
 * do-while condition and a loop back-edge are emitted after the body, and would
 * otherwise inherit the body's last line.  A node with no line leaves the
 * current location alone (it inherits its enclosing construct's) rather than
 * clearing it.  No-op without -g. */
static void set_location_line(sema_ctx_t *ctx, const cc_ast_t *node, int line) {
    if (!node || line <= 0) return;
    const char *file = node->debug_file ? node->debug_file : node->tok.file ? node->tok.file : ctx->current_file;
    ctx->diag_file = file;
    ctx->diag_line = line;
    cg_set_source_location(ctx->builder, file, line);
}

static void set_location(sema_ctx_t *ctx, const cc_ast_t *node) {
    if (!node) return;
    set_location_line(ctx, node, node->debug_line > 0 ? node->debug_line : node->tok.line);
}

/* An expression the parser located (for-init/cond/step, do-while condition) or,
 * failing that, its statement. */
static void set_expr_location(sema_ctx_t *ctx, const cc_ast_t *expr,
                              const cc_ast_t *stmt) {
    if (expr && expr->debug_line > 0) set_location(ctx, expr);
    else set_location(ctx, stmt);
}

/* The storage of an object with static duration -- a file-scope object or a
 * block-scope static -- under the assembly name GNAME: its initial bytes, or
 * reserved space, and its alignment.  One chain for both (CC-11): the
 * block-scope copy lacked the string-into-char-array and long long arms, so
 * each was emitted as a single word and every access past it ran into the
 * next object. */
static void emit_static_storage(sema_ctx_t *ctx, const char *gname, const cc_ast_t *node) {
    cg_type_t cgt = cc_to_cg_type(node->type);
    int size = node->type ? node->type->size : 2;
    if (node->init && !initializer_ok(ctx, node, node->init, node->type)) {
        /* diagnosed (CC-14): the object is still defined, zeroed */
        cg_decl_global(ctx->builder, gname, cgt, size);
    } else if (node->init && (node->init->kind == AST_INIT_LIST ||
                              (node->init->kind == AST_STRING_LIT && iw_char_array(node->type)))) {
        /* One byte image from the initializer engine (CC-14).  It is emitted
         * as bytes when the object holds structs, nested arrays, elements
         * wider than a word or address constants (R18), and otherwise as one
         * DC per element, which reads as the source did. */
        bool flat_agg = cc_type_is_struct_or_union(node->type) ||
            (node->type && node->type->kind == TYPE_ARRAY && node->type->base &&
             (cc_type_is_struct_or_union(node->type->base) ||
              node->type->base->kind == TYPE_ARRAY ||
              node->type->base->size > 2));
        uint8_t *buf = calloc(size > 0 ? (size_t)size : 1, 1);
        init_relocs_t *rel = calloc(1, sizeof(*rel));
        int32_t *vals = malloc((size > 0 ? (size_t)size : 1) * sizeof(int32_t));
        if (buf && rel && vals) {
            rel->ctx = ctx;
            static_image(ctx, node->init, node->type, buf, size, rel);
            const cc_type_t *et = node->type && node->type->kind == TYPE_ARRAY
                                ? node->type->base : node->type;
            int esz = et ? et->size : 0;
            if (flat_agg || rel->count > 0 || esz < 1 || esz > 2 || size % esz != 0) {
                for (int b = 0; b < size; b++) vals[b] = buf[b];
                cg_decl_global_array_init(ctx->builder, gname, CG_TYPE_BYTE, 1, vals, size);
                if (size > 0)               /* the global above was declared */
                    init_relocs_emit(ctx, rel);
            } else {
                /* A string's characters stay 0..255, as they were emitted. */
                bool sign = et->is_signed && node->init->kind != AST_STRING_LIT;
                int count = size / esz;
                for (int e = 0; e < count; e++) {
                    int32_t v = buf[e * esz] | (esz == 2 ? buf[e * esz + 1] << 8 : 0);
                    if (sign) v = esz == 2 ? (int16_t)v : (int8_t)v;
                    vals[e] = v;
                }
                cg_decl_global_array_init(ctx->builder, gname,
                    node->init->kind == AST_STRING_LIT ? CG_TYPE_BYTE : cc_to_cg_type(et),
                    esz, vals, count);
            }
        }
        free(vals);
        free(rel);
        free(buf);
    } else if (node->init &&
               decl_scalar_addr_global(ctx, gname, cgt, node->type,
                                       size, node->init)) {
        /* An address constant -- char *s = "hello", int (*f)(int) = g,
         * char *p = buf + 2 -- emitted as a relocated DC I4 (GSnux R0 (4)).
         * The string case used to emit DC A2'_Sn': two bytes for a
         * four-byte pointer, so its high word read whatever followed. */
    } else if (node->init && node->type && node->type->kind == TYPE_LLONG) {
        /* 64-bit global: emit as 4 x 16-bit words (little-endian) */
        int64_t val64 = static_int64_init(ctx, node->init);
        int32_t words[4] = {
            (int32_t)(val64 & 0xFFFF),
            (int32_t)((val64 >> 16) & 0xFFFF),
            (int32_t)((val64 >> 32) & 0xFFFF),
            (int32_t)((val64 >> 48) & 0xFFFF)
        };
        cg_decl_global_array_init(ctx->builder, gname,
                                   CG_TYPE_WORD, 2, words, 4);
    } else if (node->init && cc_type_is_floating(node->type)) {
        /* a float/double: its storage bytes, not an integer */
        decl_float_global(ctx, gname, node->type, node->init);
    } else if (node->init) {
        cg_decl_global_init(ctx->builder, gname, cgt,
                            size, static_int_init(ctx, node->init));
    } else {
        cg_decl_global(ctx->builder, gname, cgt, size);
    }
    /* Static storage: explicit or natural alignment (GSnux R0 (5)). */
    {
        int a = cc_type_alignof(node->type);
        if (node->sym && node->sym->align > a) a = node->sym->align;
        cg_decl_global_align(ctx->builder, gname, a);
    }
    /* Ledger CG-mpw-data: the MPW shape lays an aggregate out in `~arrays`. */
    if (node->type && (node->type->kind == TYPE_ARRAY ||
                       cc_type_is_struct_or_union(node->type)))
        cg_decl_global_aggregate(ctx->builder, gname);
}

static void emit_statement(sema_ctx_t *ctx, const cc_ast_t *node) {
    if (!node) return;

    set_location(ctx, node);

    /* Emit line number for debug info */
    if (node->tok.line > 0) {
        cg_emit_line(ctx->builder, node->tok.line);
    }

    switch (node->kind) {
        case AST_EXPR_STMT:
            if (node->left) {
                /* Signal that the result is unused.  A value-leaving node
                   (assign, compound-assign, ++/--) reads-and-clears the flag and
                   stores WITHOUT leaving/reloading a value, so nothing needs
                   popping — this is what eliminates the volatile RHS double-eval
                   and redundant lvalue re-reads.  Any other node ignores the
                   flag (it stays set), leaves its value, and we pop below. */
                ctx->stmt_discard = true;
                emit_expression(ctx, node->left);
                if (ctx->stmt_discard) {
                    /* A value-leaving node honored the request and left nothing. */
                    ctx->stmt_discard = false;
                } else {
                    /* Value was left; pop it.  The helper re-derives the result
                       type for AST kinds that compute it locally (call, deref,
                       member, comma, …) and pops at a 2-byte word minimum so
                       sub-word results don't leak. */
                    discard_expr_value(ctx, node->left);
                }
            }
            break;

        case AST_COMPOUND:
            for (int i = 0; i < node->child_count; i++) {
                emit_statement(ctx, node->children[i]);
            }
            break;

        case AST_IF: {
            int else_label = cg_new_label(ctx->builder);
            int end_label = cg_new_label(ctx->builder);

            emit_cond_jump(ctx, node->cond, false, node->right ? else_label : end_label);
            emit_statement(ctx, node->left);
            if (node->right) {
                set_location(ctx, node);    /* the jump over the else is the if's */
                cg_emit_ujp(ctx->builder, end_label);
                cg_emit_label(ctx->builder, else_label);
                emit_statement(ctx, node->right);
            }
            cg_emit_label(ctx->builder, end_label);
            break;
        }

        case AST_WHILE: {
            int loop_start = cg_new_label(ctx->builder);
            int loop_end = cg_new_label(ctx->builder);
            int prev_break = ctx->break_label;
            int prev_continue = ctx->continue_label;
            ctx->break_label = loop_end;
            ctx->continue_label = loop_start;

            /* Tested after the body: a branch to the test, the body, the
             * test branching back while true.  `continue` goes to the test
             * (loop_start).  Ledger CC-mpw-loop (MPW IIGS C's layout, Apple's
             * FOLDERPRIV synchronize); ledger CC-loop-rotate: every shape,
             * since an iteration then runs one taken branch fewer than a test
             * at the top, in the same bytes.  -g changes no instruction. */
            {
                int loop_body = cg_new_label(ctx->builder);
                cg_emit_ujp(ctx->builder, loop_start);
                cg_emit_label(ctx->builder, loop_body);
                emit_statement(ctx, node->body);
                set_location(ctx, node);    /* the test is the while's */
                cg_emit_label(ctx->builder, loop_start);
                emit_cond_jump(ctx, node->cond, true, loop_body);
                cg_emit_label(ctx->builder, loop_end);
            }

            ctx->break_label = prev_break;
            ctx->continue_label = prev_continue;
            break;
        }

        case AST_DO_WHILE: {
            int loop_start = cg_new_label(ctx->builder);
            int loop_cond = cg_new_label(ctx->builder);
            int loop_end = cg_new_label(ctx->builder);
            int prev_break = ctx->break_label;
            int prev_continue = ctx->continue_label;
            ctx->break_label = loop_end;
            ctx->continue_label = loop_cond;

            cg_emit_label(ctx->builder, loop_start);
            emit_statement(ctx, node->body);
            cg_emit_label(ctx->builder, loop_cond);
            set_expr_location(ctx, node->cond, node);   /* `while (cond);` line */
            emit_cond_jump(ctx, node->cond, true, loop_start);
            cg_emit_label(ctx->builder, loop_end);

            ctx->break_label = prev_break;
            ctx->continue_label = prev_continue;
            break;
        }

        case AST_FOR: {
            int loop_cond = cg_new_label(ctx->builder);
            int loop_step = cg_new_label(ctx->builder);
            int loop_end = cg_new_label(ctx->builder);
            int prev_break = ctx->break_label;
            int prev_continue = ctx->continue_label;
            ctx->break_label = loop_end;
            ctx->continue_label = loop_step;

            /* Init */
            if (node->init) {
                if (node->init->kind == AST_VAR_DECL) {
                    /* C99: for-loop init declaration. BUGFIX 2026-07-22 (R9):
                     * multiple declarators chain via ->next (like `for(int
                     * i=0,n=len; ...)`); this emitted only the first, leaving b's
                     * slot uninitialized. Follow the chain, as the frame-size
                     * calc already does (calc_locals_size). */
                    for (cc_ast_t *vd = node->init; vd && vd->kind == AST_VAR_DECL; vd = vd->next)
                        emit_statement(ctx, vd);
                } else {
                    /* The result is unused (see AST_EXPR_STMT): a value-leaving
                     * node consumes the flag and leaves nothing; anything else
                     * leaves a value we pop via the shared helper (so null-typed
                     * nodes like assignments / i++ still balance the stack). */
                    set_expr_location(ctx, node->init, node);
                    ctx->stmt_discard = true;
                    emit_expression(ctx, node->init);
                    if (ctx->stmt_discard)
                        ctx->stmt_discard = false;   /* consumed — nothing left */
                    else
                        discard_expr_value(ctx, node->init);
                }
            }

            /* Condition.  Ledger CC-mpw-loop: under the MPW shape a for
             * with a condition branches to it, after the step, and the test
             * there branches back to the body (Apple's FOLDERPRIV
             * synchronize).  Ledger CC-loop-rotate: every shape (one taken
             * branch fewer per iteration, the same bytes). */
            bool mpw_loop = node->cond != NULL;
            int loop_body = -1;
            if (mpw_loop) {
                loop_body = cg_new_label(ctx->builder);
                cg_emit_ujp(ctx->builder, loop_cond);
                cg_emit_label(ctx->builder, loop_body);
            } else {
                cg_emit_label(ctx->builder, loop_cond);
            }
            if (node->cond && !mpw_loop) {
                set_expr_location(ctx, node->cond, node);
                emit_cond_jump(ctx, node->cond, false, loop_end);
            }

            /* Body */
            emit_statement(ctx, node->body);

            /* Step, and the back-edge after it: the step's line (or, with no
             * step, the for's), never the body's last line. */
            cg_emit_label(ctx->builder, loop_step);
            set_expr_location(ctx, node->step, node);
            if (node->step) {
                /* The step result is unused.  A value-leaving node (i++, i+=k,
                 * …) consumes the flag and leaves nothing; otherwise the shared
                 * helper pops.  Skipping the pop for null-typed steps used to
                 * leak a word per iteration — harmless in main (the program just
                 * exits) but it corrupts a called function's saved return
                 * address on RTL, so for-loops broke inside any non-main
                 * function. */
                ctx->stmt_discard = true;
                emit_expression(ctx, node->step);
                if (ctx->stmt_discard)
                    ctx->stmt_discard = false;   /* consumed — nothing left */
                else
                    discard_expr_value(ctx, node->step);
            }
            if (mpw_loop) {
                cg_emit_label(ctx->builder, loop_cond);
                set_expr_location(ctx, node->cond, node);
                emit_cond_jump(ctx, node->cond, true, loop_body);
            } else {
                cg_emit_ujp(ctx->builder, loop_cond);
            }
            cg_emit_label(ctx->builder, loop_end);

            ctx->break_label = prev_break;
            ctx->continue_label = prev_continue;
            break;
        }

        case AST_SWITCH: {
            int end_label = cg_new_label(ctx->builder);
            int prev_break = ctx->break_label;
            switch_labels_t *prev_sw = ctx->sw;
            ctx->break_label = end_label;

            /* Evaluate switch expression and determine its type */
            emit_expression(ctx, node->cond);
            cc_type_t *ct = node->cond ? (node->cond->type ? node->cond->type
                                                           : cc_typeof_expr(node->cond)) : NULL;
            cg_type_t switch_type = ct ? cc_to_cg_type(ct) : CG_TYPE_WORD;
            /* Integer promotion: byte types → word. BUGFIX 2026-07-22 (R8): this
             * only changed the type VARIABLE, never extending the value on the
             * stack, so a signed-char controlling expr stayed zero-extended
             * (0xFE -> 0x00FE = 254) and missed `case -2` (stored as 0xFFFE).
             * Emit the actual promotion: convert sign-extends a signed char,
             * zero-extends an unsigned char. */
            if (switch_type == CG_TYPE_BYTE || switch_type == CG_TYPE_UBYTE) {
                cg_emit_convert(ctx->builder, switch_type, CG_TYPE_WORD);
                switch_type = CG_TYPE_WORD;
            }
            int switch_size = cg_type_size(switch_type);

            /* Every case and default label of the body, at any depth (CC-18) */
            switch_labels_t sw = { 0 };
            collect_switch_labels(ctx, &sw, node->body, switch_type);
            int default_lab = sw.default_node ? sw.default_label : end_label;
            int case_count = sw.count;

            /* Check if cases are dense enough for a jump table
             * (XJP only supports 16-bit values) */
            bool use_jump_table = false;
            int64_t min_val = 0, max_val = 0;
            if (switch_size <= 2 && case_count >= 3) {
                min_val = sw.values[0];
                max_val = sw.values[0];
                for (int c = 1; c < case_count; c++) {
                    if (sw.values[c] < min_val) min_val = sw.values[c];
                    if (sw.values[c] > max_val) max_val = sw.values[c];
                }
                long long range64 = (long long)max_val - (long long)min_val + 1;
                int range = (range64 > 0 && range64 <= INT_MAX) ? (int)range64 : INT_MAX;
                use_jump_table = (range <= 2 * case_count) && (range <= 256);
            }

            if (use_jump_table) {
                /* Dense: emit indexed jump table */
                int range = (int)((long long)max_val - (long long)min_val + 1);
                int *table = calloc(range, sizeof(int));
                if (!table) { sema_error(ctx, node, "Out of memory in switch table"); return; }
                for (int i = 0; i < range; i++) table[i] = default_lab;
                for (int c = case_count - 1; c >= 0; c--)      /* a duplicate: the first wins */
                    table[sw.values[c] - min_val] = sw.labels[c];
                /* Ledger CG-mpw-switch: under the MPW shape the table and the
                 * dispatch go at the end of the switch, after its bodies. */
                if (cg_builder_mpw_shape(ctx->builder))
                    cg_emit_xjp_end(ctx->builder, (int)min_val, (int)max_val, default_lab,
                                    end_label);
                else
                    cg_emit_xjp(ctx->builder, (int)min_val, (int)max_val, default_lab);
                for (int i = 0; i < range; i++)
                    cg_emit_label(ctx->builder, table[i]);
                free(table);
            } else {
                /* Sparse: emit cascading comparisons using actual switch type.
                 * The DUP keeps the switch value on the stack for the next
                 * comparison, so a matching case's TJP would jump into the body
                 * with that value still on the stack — it then leaks for the
                 * whole switch (harmless in main, but it corrupts a function's
                 * saved return address on RTL). Route each match through a stub
                 * that pops the value first; the no-match/default path pops it
                 * below. Bodies are thus entered with a clean stack, so
                 * fall-through and `return` inside a case both stay balanced. */
                int *match_stub = case_count ? malloc(case_count * sizeof(int)) : NULL;
                for (int c = 0; c < case_count; c++) {
                    cg_emit_dup(ctx->builder, switch_type);
                    if (switch_size > 4)
                        cg_emit_ldc_quad(ctx->builder, sw.values[c]);
                    else if (switch_size > 2)
                        cg_emit_ldc_long(ctx->builder, (int32_t)sw.values[c]);
                    else
                        cg_emit_ldc_word(ctx->builder, (int16_t)sw.values[c]);
                    cg_emit_compare(ctx->builder, PC_EQU, switch_type);
                    match_stub[c] = cg_new_label(ctx->builder);
                    cg_emit_tjp(ctx->builder, match_stub[c]);
                }
                /* No match: pop switch value and jump to default. */
                cg_emit_pop(ctx->builder, switch_size);
                cg_emit_ujp(ctx->builder, default_lab);
                /* Match stubs: drop the switch value, then enter the body. */
                for (int c = 0; c < case_count; c++) {
                    cg_emit_label(ctx->builder, match_stub[c]);
                    cg_emit_pop(ctx->builder, switch_size);
                    cg_emit_ujp(ctx->builder, sw.labels[c]);
                }
                free(match_stub);
            }

            /* The body is an ordinary statement; each case and default label
             * marks its own place in it, wherever that is. */
            ctx->sw = &sw;
            emit_statement(ctx, node->body);
            ctx->sw = prev_sw;

            cg_emit_label(ctx->builder, end_label);
            ctx->break_label = prev_break;
            free(sw.nodes);
            free(sw.values);
            free(sw.labels);
            break;
        }

        case AST_CASE: {
            int lab = switch_case_label(ctx->sw, node);
            if (lab < 0)
                sema_error(ctx, node, "'case' label not in a switch");
            else
                cg_emit_label(ctx->builder, lab);
            if (node->right)
                emit_statement(ctx, node->right);
            break;
        }

        case AST_DEFAULT:
            if (!ctx->sw)
                sema_error(ctx, node, "'default' label not in a switch");
            else if (ctx->sw->default_node == node)
                cg_emit_label(ctx->builder, ctx->sw->default_label);
            if (node->left)
                emit_statement(ctx, node->left);
            break;

        case AST_RETURN:
            if (node->left) {
                /* ISSUE-008 T0 fail-loud: returning a struct/union BY VALUE whose size != 4 is
                 * not supported (the scalar return path pops 4 bytes via CG_TYPE_LONG, truncating
                 * >4-byte results and leaving the caller stack misaligned).  Exact-4-byte structs
                 * ride the value path correctly and are ALLOWED.  Error cleanly instead of silently
                 * miscompiling.  Workaround: out-pointer, e.g. void f(struct T *out, ...). */
                if (cc_is_byref_struct(ctx->return_type)) {
                    sema_error(ctx, node, "returning a struct/union of this size by value is not "
                                          "supported (only exact 4-byte structs); use an out-pointer "
                                          "(e.g. void f(struct T *out, ...))");
                    break;
                }
                emit_expression(ctx, node->left);
                cc_type_t *ret_expr_type = node->left->type ? node->left->type : cc_typeof_expr(node->left);
                cg_type_t expr_t = cc_to_cg_type(ret_expr_type);
                cg_type_t ret_t = ctx->return_type ?
                                  cc_to_cg_type(ctx->return_type) : expr_t;
                if (ctx->return_type && ctx->return_type->kind == TYPE_BOOL)
                    emit_scalar_to_bool(ctx, expr_t);
                else if (expr_t != ret_t)
                    cg_emit_convert(ctx->builder, expr_t, ret_t);
                cg_emit_return_conv_ex(ctx->builder, ret_t,
                                    ctx->func_is_pascal, ctx->param_size,
                                    ctx->func_is_saveds);
            } else {
                cg_emit_return_conv_ex(ctx->builder, CG_TYPE_VOID,
                                    ctx->func_is_pascal, ctx->param_size,
                                    ctx->func_is_saveds);
            }
            break;

        case AST_BREAK:
            if (ctx->break_label >= 0) {
                cg_emit_ujp(ctx->builder, ctx->break_label);
            } else {
                sema_error(ctx, node, "'break' not in loop or switch");
            }
            break;

        case AST_CONTINUE:
            if (ctx->continue_label >= 0) {
                cg_emit_ujp(ctx->builder, ctx->continue_label);
            } else {
                sema_error(ctx, node, "'continue' not in loop");
            }
            break;

        case AST_ASM: {
            /* ORCA/C asm { ... } (blocker register A4e): the mini-assembler text with each
             * operand identifier that names a C object replaced by its assembly label (a
             * file-scope static is `name~tag`).  An automatic variable or a parameter is
             * its direct-page displacement in the frame, as ORCA/C's Asm.pas resolves a
             * stackFrame or parameter identifier (CC-53).  The frame size is known only
             * when libcg generates the function, so the text carries a placeholder,
             * \001L<offset>\001 or \001P<offset>\001, that gen replaces with the address
             * it uses itself.  The object is noted volatile: the block reads and writes
             * it behind the optimisers' backs. */
            const char *text = node->val.str_val ? node->val.str_val : "";
            size_t cap = strlen(text) + 1;
            for (int i = 0; i < node->child_count; i++) cap += 300;
            char *out = malloc(cap);
            if (!out) break;
            size_t o = 0, at = 0;
            for (int i = 0; i < node->child_count; i++) {
                const cc_ast_t *id = node->children[i];
                const char *lab = static_label(ctx, id);
                char frame_lab[32];
                size_t off = (size_t)id->val.int_val;
                if (!lab) {
                    cc_symbol_t *sym = id->sym;
                    if (!sym || sym->kind != SYM_VARIABLE) {
                        char emsg[200];
                        snprintf(emsg, sizeof(emsg), "asm operand '%s' does not name an object",
                                 id->name ? id->name : "?");
                        sema_error(ctx, node, emsg);
                        continue;
                    }
                    /* A frame object has a direct-page address and no other:
                     * `|i` or `>i` would ask for an absolute or long one. */
                    size_t b = off;
                    while (b > 0 && (text[b - 1] == ' ' || text[b - 1] == '\t')) b--;
                    if (b > 0 && (text[b - 1] == '|' || text[b - 1] == '>' || text[b - 1] == '!')) {
                        char emsg[200];
                        snprintf(emsg, sizeof(emsg), "asm operand '%s' is an automatic variable or "
                                 "parameter: it has a direct-page address only", id->name);
                        sema_error(ctx, node, emsg);
                        continue;
                    }
                    snprintf(frame_lab, sizeof(frame_lab), "\001%c%d\001",
                             sym->is_param ? 'P' : 'L', sym->offset);
                    note_volatile_ident(ctx, id);
                    lab = frame_lab;
                }
                memcpy(out + o, text + at, off - at); o += off - at;
                size_t ll = strlen(lab);
                memcpy(out + o, lab, ll); o += ll;
                at = off + (size_t)id->str_len;
            }
            size_t rest = strlen(text + at);
            memcpy(out + o, text + at, rest); o += rest;
            out[o] = '\0';
            cg_emit_asm(ctx->builder, out);
            free(out);
            break;
        }

        case AST_GOTO:
            if (node->name) {
                int lab = resolve_goto_label(ctx, node->name);
                if (lab >= 0) {
                    cg_emit_ujp(ctx->builder, lab);
                } else {
                    sema_error(ctx, node, "too many labels for goto resolution");
                }
            }
            break;

        case AST_LABEL:
            if (node->name) {
                int lab = resolve_goto_label(ctx, node->name);
                if (lab >= 0) {
                    cg_emit_label(ctx->builder, lab);
                }
            }
            /* Emit the labeled statement */
            if (node->left) {
                emit_statement(ctx, node->left);
            }
            break;

        case AST_VAR_DECL:
            /* Local variable declaration */
            if (ctx->in_function && node->sym) {
                if (node->sym->storage == STORAGE_EXTERN) {
                    /* Local extern declaration: no stack space, emit EXTERN */
                    cg_decl_extern(ctx->builder, node->name);
                    break;
                }
                if (node->sym->storage == STORAGE_STATIC) {
                    /* Static local: emit as global with mangled name.
                     * R2-9: the bare "%s_%s" (func "_" var) lets two static
                     * locals in DIFFERENT scopes alias — e.g. func `a` local
                     * `b_c` and func `a_b` local `c` both mangle to `a_b_c`,
                     * silently sharing one global. Append a monotonic per-TU
                     * counter so every static local gets a unique symbol. The
                     * `func_var` prefix is preserved (so existing name-prefix
                     * checks still match); the `_N` suffix breaks the tie. */
                    char mangled[256];
                    snprintf(mangled, sizeof(mangled), "%s_%s_%d~%s",
                             ctx->current_func ? ctx->current_func : "_",
                             node->name ? node->name : "anon",
                             ctx->static_mangle_seq++, ctx->tu_tag);
                    node->sym->static_name = strdup(mangled);
                    emit_static_storage(ctx, node->sym->static_name, node);
                } else {
                    /* The frame is not aligned beyond a word, so an explicit
                     * alignment on an automatic object cannot be honoured: say so
                     * rather than ignore it (GSnux R0 (5)). */
                    if (node->sym->align > 2 ||
                        cc_type_explicit_align(node->type) > 2) {
                        char wmsg[160];
                        snprintf(wmsg, sizeof(wmsg), "alignment of automatic variable '%s' "
                                 "is not honoured (stack objects are word-aligned at most)",
                                 node->name ? node->name : "?");
                        diagnostic(ctx, node, "warning", wmsg);
                    }
                    /* Regular auto local: assign stack offset.
                     * Ledger CC-03: the slot is as wide as the ACCESS, not
                     * as wide as the declared type -- see local_slot_size(). */
                    int size = local_slot_size(node->type);
                    node->sym->offset = ctx->local_offset;
                    ctx->local_offset += size;
                    cg_function_note_local(ctx->builder, node->sym->offset, size);

                    /* Initializer */
                    if (node->init && !initializer_ok(ctx, node, node->init, node->type)) {
                        /* diagnosed (CC-14): nothing is stored */
                    } else if (node->init && (node->init->kind == AST_INIT_LIST ||
                               (node->init->kind == AST_STRING_LIT &&
                                iw_char_array(node->type)))) {
                        /* the initializer engine: stores, and zero for the rest (CC-14) */
                        auto_init(ctx, node->init, node->type, node->sym->offset);
                    } else if (node->init && cc_type_is_struct_or_union(node->type)) {
                        /* Ledger CC-76: a struct or union initialized from an
                         * expression of its type is a block copy, as in
                         * assignment; the scalar path below stored four bytes. */
                        if (node->init->kind == AST_CALL) {
                            sema_error(ctx, node->init, "initialization from a by-value "
                                       "struct result is not supported; assign through "
                                       "an out-pointer (e.g. f(&dst))");
                        } else {
                            cg_emit_addr_local(ctx->builder, node->sym->offset);
                            emit_struct_source(ctx, node->init);
                            cg_emit_block_move(ctx->builder, node->type->size);
                        }
                    } else if (node->init) {
                        cg_emit_addr_local(ctx->builder, node->sym->offset);
                        emit_expression(ctx, node->init);
                        /* Implicit widening: if init type is narrower than var
                         * type. The init expression's ->type may be unresolved
                         * (parser-created AST_ADDR_OF nodes carry NULL type);
                         * fall back to cc_typeof_expr like the assignment path so
                         * `int *p = &x;` is typed as a pointer. Defaulting to
                         * WORD sign-extended the 4-byte address as a 2-byte int,
                         * orphaning its high word on the stack and corrupting the
                         * store (the pointer was never initialized). */
                        cc_type_t *init_type = node->init->type
                            ? node->init->type : cc_typeof_expr(node->init);
                        cg_type_t init_t = init_type
                            ? cc_to_cg_type(init_type) : CG_TYPE_WORD;
                        cg_type_t var_t = cc_to_cg_type(node->type);
                        /* BUGFIX 2026-07-22 (R4): `_Bool b = expr;` normalizes to
                         * 0/1, not a byte truncation. */
                        if (node->type && node->type->kind == TYPE_BOOL) {
                            emit_scalar_to_bool(ctx, init_t);
                        } else if (init_t != var_t) {
                            cg_emit_convert(ctx->builder, init_t, var_t);
                        }
                        /* A float/double object holds its storage format, as
                         * assignment and every load expect (see AST_IDENT). */
                        cg_type_t var_st = cc_to_cg_storage_type(node->type);
                        if (var_st != var_t)
                            cg_emit_convert(ctx->builder, var_t, var_st);
                        cg_emit_store_indirect(ctx->builder, var_st);
                    }
                }
            }
            break;

        default:
            break;
    }
}

/*===========================================================================
 * Translation Unit Emission
 *===========================================================================*/

/* Calculate total local variable size for a compound statement */
static int calc_locals_size(const cc_ast_t *body) {
    int total = 0;
    if (!body) return 0;

    for (int i = 0; i < body->child_count; i++) {
        cc_ast_t *stmt = body->children[i];
        if (stmt && stmt->kind == AST_VAR_DECL && stmt->type) {
            /* Static/extern locals don't consume stack space */
            if (stmt->sym && (stmt->sym->storage == STORAGE_STATIC ||
                              stmt->sym->storage == STORAGE_EXTERN)) continue;
            total += local_slot_size(stmt->type);
        }
        /* Recurse into compound statements */
        if (stmt && stmt->kind == AST_COMPOUND) {
            total += calc_locals_size(stmt);
        }
        /* C99: for-loop init declarations need stack space */
        if (stmt && stmt->kind == AST_FOR) {
            if (stmt->init && stmt->init->kind == AST_VAR_DECL) {
                /* Follow multi-decl ->next chain (not handled by compound stmt) */
                for (const cc_ast_t *vd = stmt->init; vd && vd->kind == AST_VAR_DECL; vd = vd->next) {
                    if (!vd->type) continue;
                    if (!(vd->sym && vd->sym->storage == STORAGE_STATIC))
                        total += local_slot_size(vd->type);
                }
            }
            if (stmt->body) total += calc_locals_size(stmt->body);
        }
        /* Recurse into control flow bodies for nested var decls */
        if (stmt && (stmt->kind == AST_WHILE ||
                     stmt->kind == AST_DO_WHILE)) {
            if (stmt->body) total += calc_locals_size(stmt->body);
        }
        if (stmt && stmt->kind == AST_IF) {
            if (stmt->left) total += calc_locals_size(stmt->left);
            if (stmt->right) total += calc_locals_size(stmt->right);
        }
        if (stmt && stmt->kind == AST_SWITCH) {
            if (stmt->body) total += calc_locals_size(stmt->body);
        }
        /* Recurse into case/default bodies for nested var decls */
        if (stmt && stmt->kind == AST_CASE) {
            if (stmt->right) total += calc_locals_size(stmt->right);
        }
        if (stmt && stmt->kind == AST_DEFAULT) {
            if (stmt->left) total += calc_locals_size(stmt->left);
        }
    }
    return total;
}

static void emit_global_decl(sema_ctx_t *ctx, const cc_ast_t *node) {
    if (!node) return;

    switch (node->kind) {
        case AST_FUNC_DECL: {
            if (!node->body) {
                /* Prototype only — emit EXTERN so asmiigs knows the
                 * symbol is external rather than warning about an
                 * unresolved reference at every call site.  Static
                 * prototypes (file-scope only) don't get EXTERN; they're
                 * either defined later in the same file or are a
                 * compile-time error if never defined. */
                if (node->name &&
                    (!node->sym || node->sym->storage != STORAGE_STATIC)) {
                    cg_decl_extern(ctx->builder, node->name);
                }
                break;
            }
            /* Function definition */
            int local_size = calc_locals_size(node->body);
            int param_size = 0;
            if (node->type && node->type->params) {
                for (int i = 0; i < node->type->param_count; i++) {
                    /* R7: match the word-aligned param slots (see parser.c). */
                    int psz = node->type->params[i] ?
                              cg_type_size(cc_to_cg_type(node->type->params[i])) : 2;
                    if (psz < 2) psz = 2; else psz = (psz + 1) & ~1;
                    param_size += psz;
                }
            }

            /* Offsets past 255 use the frame self-pointer at $0C.
             * 65535 is the indexed reach of that pointer. */
            if (local_size + CG_DP_RESERVED > 65535) {
                char errmsg[128];
                snprintf(errmsg, sizeof(errmsg),
                         "too many local variables (need %d bytes, max 65535)",
                         local_size + CG_DP_RESERVED);
                sema_error(ctx, node, errmsg);
                break;
            }

            /* -g: the prologue belongs to the function's declarator line
             * (LOOPA-10); cg_end_function clears it again. */
            set_location(ctx, node);
            cg_begin_function(ctx->builder, internal_name(ctx, node->sym, node->name),
                              local_size + CG_DP_RESERVED, param_size);
            ctx->in_function = true;
            ctx->local_offset = CG_DP_RESERVED;
            ctx->param_size = param_size;
            ctx->func_is_pascal = (node->type && node->type->is_pascal);
            ctx->func_is_saveds = (node->type && node->type->is_saveds);
            if (ctx->func_is_saveds) {
                cg_function_set_saveds(ctx->builder);
            }
            /* Ledger CC-58.  A float or double argument arrives as a ten-byte
             * extended (CC-57), but the parameter is an object of its declared
             * type: `&x` hands out a `float *`, and C gives `x` float
             * precision.  Narrow each one in place, so its slot holds the
             * declared format as a local's does; every access then treats it
             * as one.  Offsets follow the parser's layout (parser.c). */
            if (node->type && node->type->params && node->type->param_names) {
                int n = node->type->param_count;
                bool pas = node->type->is_pascal;
                int poff = 0;
                for (int k = 0; k < n; k++) {
                    int i = pas ? n - 1 - k : k;
                    const cc_type_t *pt = node->type->params[i];
                    int psz = pt ? pt->size : 2;
                    if (cc_type_is_floating(pt)) psz = 10;
                    if (psz < 2) psz = 2; else psz = (psz + 1) & ~1;
                    if (cc_type_is_floating(pt) && node->type->param_names[i]) {
                        cg_type_t st = cc_to_cg_storage_type(pt);
                        cg_emit_addr_param(ctx->builder, poff);
                        cg_emit_load_param(ctx->builder, poff, CG_TYPE_EXTENDED);
                        cg_emit_convert(ctx->builder, CG_TYPE_EXTENDED, st);
                        cg_emit_store_indirect(ctx->builder, st);
                    }
                    poff += psz;
                }
            }
            ctx->current_func = node->name;
            ctx->return_type = (node->type && node->type->base) ? node->type->base : NULL;
            /* Ledger CC-78: a long long result goes through the caller's
             * eight-byte space, whose address arrives in X (ORCA/C 2.2's
             * convention, see cg_function_set_quad_return).  The pointer
             * lives in the frame's first local.  A pascal function pops its
             * own arguments by a different epilogue: still refused. */
            if (ctx->return_type &&
                cg_type_is_quad_sized(cc_to_cg_type(ctx->return_type))) {
                if (ctx->func_is_pascal) {
                    sema_error(ctx, node, "a pascal function returning a 64-bit "
                                          "value (long long) is not supported");
                } else {
                    int slot = ctx->local_offset;
                    ctx->local_offset += 4;
                    cg_function_set_quad_return(ctx->builder, slot);
                }
            }
            ctx->break_label = -1;
            ctx->continue_label = -1;
            ctx->goto_label_count = 0;  /* Reset goto labels per function */

            /* Emit function body */
            if (node->body) {
                emit_statement(ctx, node->body);
            }

            /* Implicit return at end of function (prevents fall-through).
             * -g: it is the closing brace's, not the last statement's. */
            if (node->body) set_location_line(ctx, node->body, node->body->debug_end_line);
            cg_type_t ret_type = CG_TYPE_VOID;
            if (node->type && node->type->base) {
                ret_type = cc_to_cg_type(node->type->base);
            }
            /* Reaching the closing brace of a non-void function returns a value
             * the return pops: without one it popped the saved direct-page
             * register, the epilogue restored the wrong D and RTL returned two
             * bytes off -- a crash even where the caller ignores the result,
             * which C allows.  For main that value is 0 (C99 5.1.2.2.3); for any
             * other function it is unspecified, and 0 serves. */
            /* Ledger CC-mpw-falloff.  Under the MPW shape a function other
             * than main with no `return value;` gives that value nothing, as
             * MPW IIGS C did (Apple's FOLDERPRIV synchronize ends with the bare
             * epilogue): the return is generated as a void one, which pops
             * nothing.  One that has a valued return keeps one kind of return
             * (the accumulator generator takes only that). */
            if (ret_type != CG_TYPE_VOID && cg_builder_mpw_shape(ctx->builder) &&
                !(node->name && strcmp(node->name, "main") == 0) &&
                !has_value_return(node->body))
                ret_type = CG_TYPE_VOID;
            if (ret_type != CG_TYPE_VOID) {
                if (cg_type_is_float(ret_type))
                    cg_emit_ldc_real(ctx->builder, 0.0);
                else if (cg_type_is_quad_sized(ret_type))
                    cg_emit_ldc_quad(ctx->builder, 0);
                else if (ret_type == CG_TYPE_LONG || ret_type == CG_TYPE_ULONG ||
                         ret_type == CG_TYPE_POINTER)
                    cg_emit_ldc_long(ctx->builder, 0);
                else
                    cg_emit_ldc_word(ctx->builder, 0);
            }
            cg_emit_return_conv_ex(ctx->builder, ret_type,
                                ctx->func_is_pascal, ctx->param_size,
                                ctx->func_is_saveds);

            /* Size the frame from what emission actually allocated (GSnux R0
             * (7)).  calc_locals_size's pre-scan missed locals in a branch that
             * is itself a statement (the final `else` of an else-if chain, a
             * loop whose body is a bare if), compound-literal temporaries and
             * volatile-assignment temporaries; they were placed beyond the frame,
             * on the saved D and the return address, and the function returned
             * into garbage -- rb_erase's two-children path never returned.
             * ctx->local_offset only grows, so it is the high-water mark. */
            if (ctx->local_offset > local_size + CG_DP_RESERVED) {
                if (ctx->local_offset > 65535) {
                    char errmsg[128];
                    snprintf(errmsg, sizeof(errmsg),
                             "too many local variables (need %d bytes, max 65535)",
                             ctx->local_offset);
                    sema_error(ctx, node, errmsg);
                }
                cg_function_set_local_size(ctx->builder, ctx->local_offset);
            }

            ctx->in_function = false;
            ctx->func_is_pascal = false;
            ctx->func_is_saveds = false;
            cg_end_function(ctx->builder);
            break;
        }

        case AST_VAR_DECL: {
            /* Global variable */
            if (node->name) {
                /* CC-08: a file-scope static gets its per-unit name. */
                const char *gname = internal_name(ctx, node->sym, node->name);
                /* Extern declaration: no storage, just EXTERN directive */
                for (int k = 0; k < ctx->var_skip_count; k++)
                    if (ctx->var_skip[k] == node) return;      /* CC-66 */
                if (node->sym && node->sym->storage == STORAGE_EXTERN) {
                    cg_decl_extern(ctx->builder, node->name);
                    break;
                }
                emit_static_storage(ctx, gname, node);
            }
            break;
        }

        case AST_TYPEDEF_DECL:
        case AST_STRUCT_DECL:
        case AST_ENUM_DECL:
            /* Type declarations don't emit code */
            break;

        default:
            break;
    }
}


/* Ledger CC-void-value.  ISO C 6.3.2.2p1: a void expression "has no value",
 * and 6.5.9p2 (and the other operator constraints) require operands that have
 * one.  cciigs accepted every use of a void result -- emit() == 0, !emit(),
 * int x = emit(), f(emit()) -- and generated code that consumed a result the
 * void call never pushed (a PLA of the caller's stack), so the program ran
 * with a corrupted stack.  Check the tree before code generation: a void
 * expression is allowed only where its value is discarded (an expression
 * statement, the left operand of a comma, the operand of a cast to void, a
 * for-loop initializer or step) or returned from a void function (a C99
 * constraint violation that cciigs has always accepted; kept for
 * compatibility).  A conditional with one void arm is invalid anywhere. */
static bool vv_is_void(const cc_ast_t *e) {
    return e && cc_type_is_void(cc_typeof_expr((cc_ast_t *)e));
}

static void vv_stmt(sema_ctx_t *ctx, const cc_ast_t *s, bool void_fn);
static void vv_expr(sema_ctx_t *ctx, const cc_ast_t *e, bool discarded, bool void_fn);

static void vv_used(sema_ctx_t *ctx, const cc_ast_t *e, bool void_fn) {
    vv_expr(ctx, e, false, void_fn);
}

static void vv_expr(sema_ctx_t *ctx, const cc_ast_t *e, bool discarded, bool void_fn) {
    if (!e) return;
    switch (e->kind) {
        case AST_COMMA:
            vv_expr(ctx, e->left, true, void_fn);
            vv_expr(ctx, e->right, discarded, void_fn);
            return;
        case AST_CAST:
            if (e->type && e->type->kind == TYPE_VOID) {
                vv_expr(ctx, e->left, true, void_fn);
                return;
            }
            if (vv_is_void(e->left)) {
                sema_error(ctx, e, "cast operand has void type");
                vv_expr(ctx, e->left, true, void_fn);
                return;
            }
            vv_used(ctx, e->left, void_fn);
            return;
        case AST_TERNARY: {
            bool lv = vv_is_void(e->left), rv = vv_is_void(e->right);
            bool mixed = lv != rv;
            vv_used(ctx, e->cond, void_fn);
            if (mixed)
                sema_error(ctx, e, "type mismatch in conditional expression "
                                   "(one arm has void type, the other does not)");
            if (!discarded && lv && rv)
                sema_error(ctx, e, "void value not ignored as it ought to be");
            /* A void arm is consumed by the conditional itself; it is not a
             * separate use of a void value. */
            vv_expr(ctx, e->left, discarded || lv, void_fn);
            vv_expr(ctx, e->right, discarded || rv, void_fn);
            return;
        }
        case AST_SIZEOF_EXPR:
            /* Not evaluated; sizeof of a void expression keeps its warning.
             * Whatever is inside the operand is still checked. */
            vv_expr(ctx, e->left, true, void_fn);
            return;
        default:
            break;
    }

    if (!discarded && vv_is_void(e) && e->kind == AST_CALL) {
        sema_error(ctx, e, "void value not ignored as it ought to be");
        discarded = true;   /* reported once; still check the arguments */
    }

    switch (e->kind) {
        case AST_CALL:
            for (int i = 0; i < e->child_count; i++)
                vv_used(ctx, e->children[i], void_fn);
            break;
        case AST_BINARY:
        case AST_ASSIGN:
        case AST_COMPOUND_ASSIGN:
        case AST_SUBSCRIPT:
            vv_used(ctx, e->left, void_fn);
            vv_used(ctx, e->right, void_fn);
            break;
        case AST_UNARY:
        case AST_PRE_INC:
        case AST_PRE_DEC:
        case AST_POST_INC:
        case AST_POST_DEC:
        case AST_ADDR_OF:
        case AST_DEREF:
        case AST_MEMBER:
        case AST_ARROW:
        case AST_VA_ARG:
            vv_used(ctx, e->left, void_fn);
            break;
        case AST_COMPOUND_LIT:
            if (e->init) vv_stmt(ctx, e->init, void_fn);
            for (int i = 0; i < e->child_count; i++)
                vv_stmt(ctx, e->children[i], void_fn);
            break;
        default:
            break;
    }
}

static void vv_init(sema_ctx_t *ctx, const cc_ast_t *in, bool void_fn) {
    if (!in) return;
    if (in->kind == AST_INIT_LIST || in->kind == AST_DESIG_INIT) {
        vv_stmt(ctx, in, void_fn);
        return;
    }
    vv_used(ctx, in, void_fn);
}

static void vv_stmt(sema_ctx_t *ctx, const cc_ast_t *s, bool void_fn) {
    if (!s) return;
    switch (s->kind) {
        case AST_COMPOUND:
            for (int i = 0; i < s->child_count; i++)
                vv_stmt(ctx, s->children[i], void_fn);
            break;
        case AST_EXPR_STMT:
            vv_expr(ctx, s->left, true, void_fn);
            break;
        case AST_IF:
        case AST_WHILE:
            vv_used(ctx, s->cond, void_fn);
            vv_stmt(ctx, s->body, void_fn);
            vv_stmt(ctx, s->left, void_fn);
            vv_stmt(ctx, s->right, void_fn);
            break;
        case AST_DO_WHILE:
            vv_stmt(ctx, s->body, void_fn);
            vv_used(ctx, s->cond, void_fn);
            break;
        case AST_FOR:
            if (s->init && s->init->kind == AST_VAR_DECL) {
                for (const cc_ast_t *vd = s->init; vd; vd = vd->next)
                    vv_stmt(ctx, vd, void_fn);
            } else {
                vv_expr(ctx, s->init, true, void_fn);
            }
            vv_used(ctx, s->cond, void_fn);
            vv_expr(ctx, s->step, true, void_fn);
            vv_stmt(ctx, s->body, void_fn);
            break;
        case AST_SWITCH:
            vv_used(ctx, s->cond ? s->cond : s->left, void_fn);
            vv_stmt(ctx, s->body, void_fn);
            break;
        case AST_CASE:
        case AST_DEFAULT:
        case AST_LABEL:
            vv_stmt(ctx, s->left, void_fn);
            vv_stmt(ctx, s->body, void_fn);
            for (int i = 0; i < s->child_count; i++)
                vv_stmt(ctx, s->children[i], void_fn);
            break;
        case AST_RETURN:
            /* return <void expr>; in a void function stays accepted. */
            vv_expr(ctx, s->left, void_fn, void_fn);
            break;
        case AST_VAR_DECL:
            vv_init(ctx, s->init, void_fn);
            break;
        case AST_INIT_LIST:
        case AST_DESIG_INIT:
            vv_init(ctx, s->left, void_fn);
            for (int i = 0; i < s->child_count; i++)
                vv_init(ctx, s->children[i], void_fn);
            break;
        case AST_FUNC_DECL: {
            bool vf = false;
            if (s->type && s->type->kind == TYPE_FUNCTION)
                vf = cc_type_is_void(s->type->base);
            else
                vf = cc_type_is_void(s->type);
            vv_stmt(ctx, s->body, vf);
            break;
        }
        case AST_TRANSLATION_UNIT:
            for (int i = 0; i < s->child_count; i++)
                vv_stmt(ctx, s->children[i], false);
            break;
        default:
            break;
    }
}

/*===========================================================================
 * Public API
 *===========================================================================*/

int cc_sema_emit(cc_ast_t *ast, cg_builder_t *builder, const char *filename) {
    if (!ast || !builder) return -1;

    sema_ctx_t ctx;
    memset(&ctx, 0, sizeof(ctx));
    ctx.builder = builder;
    ctx.break_label = -1;
    ctx.continue_label = -1;
    ctx.current_file = filename;
    {   /* CC-08: FNV-1a of the source path names this unit's internal symbols. */
        uint32_t h = 2166136261u;
        for (const char *c = filename ? filename : ""; *c; c++) {
            h ^= (uint8_t)*c;
            h *= 16777619u;
        }
        snprintf(ctx.tu_tag, sizeof(ctx.tu_tag), "%08x", (unsigned)h);
    }

    /* Ledger CC-66.  The file-scope declarations of one name declare one
     * object (C99 6.9.2): an initialized one is its definition; without one,
     * the tentative definitions are one zeroed object, emitted at the first;
     * an `extern` declaration of a name defined here is no import.  Every
     * other declaration of the name emits nothing. */
    ctx.var_skip = calloc((size_t)(ast->child_count > 0 ? ast->child_count : 1),
                          sizeof(*ctx.var_skip));
    for (int i = 0; ctx.var_skip && i < ast->child_count; i++) {
        const cc_ast_t *d = ast->children[i];
        if (!d || d->kind != AST_VAR_DECL || !d->name) continue;
        int def = -1, tent = -1;
        bool seen = false;
        for (int j = 0; j < ast->child_count; j++) {
            const cc_ast_t *o = ast->children[j];
            if (!o || o->kind != AST_VAR_DECL || !o->name || strcmp(o->name, d->name)) continue;
            if (j < i) { seen = true; break; }       /* decided at the first */
            if (o->init) {
                if (def >= 0) {
                    char msg[300];
                    snprintf(msg, sizeof(msg), "redefinition of '%s'", o->name);
                    sema_error(&ctx, o, msg);
                } else
                    def = j;
            } else if (tent < 0 && !(o->sym && o->sym->storage == STORAGE_EXTERN)) {
                tent = j;
            }
        }
        if (seen) continue;
        int keep = def >= 0 ? def : tent;
        if (keep < 0) continue;                      /* only externs: imports */
        for (int j = i; j < ast->child_count; j++) {
            const cc_ast_t *o = ast->children[j];
            if (j != keep && o && o->kind == AST_VAR_DECL && o->name &&
                !strcmp(o->name, d->name))
                ctx.var_skip[ctx.var_skip_count++] = o;
        }
    }

    /* CC-void-value: reject uses of a void expression value first. */
    vv_stmt(&ctx, ast, false);

    /* Walk translation unit and emit each top-level declaration */
    for (int i = 0; i < ast->child_count; i++) {
        emit_global_decl(&ctx, ast->children[i]);
    }

    free(ctx.var_skip);
    return ctx.error_count;
}
