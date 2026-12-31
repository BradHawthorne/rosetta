/**
 * @file parser.c
 * @brief Recursive Descent C89 Parser for cciigs
 *
 * Parses C89 source into an AST. Grammar follows the C89/ANSI standard
 * with standard extensions (// comments, designated initializers).
 *
 * Parser structure:
 *   - parse_translation_unit() — top level
 *   - parse_declaration() — type specifiers + declarators
 *   - parse_statement() — all statement forms
 *   - parse_expression() — operator precedence via recursive descent
 */

#include "cc_internal.h"
#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#ifdef _MSC_VER
#define strncasecmp _strnicmp
#endif

/*===========================================================================
 * AST Node Allocation
 *===========================================================================*/

/* Nodes come from a chain of fixed-size chunks that are never moved, so a
 * node's address is stable for the whole compile; a new parser rewinds to the
 * first chunk and reuses the chain.  A single static pool of 16384 nodes
 * returned NULL when full, and most callers dereference the result: a large
 * table initializer (one node per element) crashed the compiler (CC-13). */
#define AST_CHUNK_NODES 4096
typedef struct ast_chunk {
    struct ast_chunk *next;
    cc_ast_t nodes[AST_CHUNK_NODES];
} ast_chunk_t;
static ast_chunk_t *ast_first = NULL;   /* the chain */
static ast_chunk_t *ast_cur = NULL;     /* the chunk being filled */
static int ast_cur_used = 0;

/* CI sanitizers (LeakSanitizer): AST nodes live in a pool that is reused,
 * but the heap strings and child arrays they own (identifier and declarator
 * names, string-literal bytes, asm-block text, children arrays) were never
 * released.  Release them before the pool is reused or the parser is freed,
 * and clear the pointers so a node is never released twice. */
static bool ast_pool_live = false;
static bool ast_pool_atexit = false;

static void ast_pool_release_contents(void) {
    if (!ast_pool_live) return;
    ast_pool_live = false;
    for (ast_chunk_t *c = ast_first; c; c = c->next) {
        int used = (c == ast_cur) ? ast_cur_used : AST_CHUNK_NODES;
        for (int i = 0; i < used; i++) {
            cc_ast_t *n = &c->nodes[i];
            free((void *)n->name);
            n->name = NULL;
            if (n->kind == AST_STRING_LIT || n->kind == AST_ASM) {
                free((void *)n->val.str_val);
                n->val.str_val = NULL;
            }
            free(n->children);
            n->children = NULL;
        }
        if (c == ast_cur) break;   /* later chunks hold nothing live */
    }
}

static void ast_pool_reset(void) {

    ast_pool_release_contents();
    ast_cur = ast_first;
    ast_cur_used = 0;
}

cc_ast_t *cc_ast_alloc(cc_ast_kind_t kind) {
    if (!ast_cur || ast_cur_used == AST_CHUNK_NODES) {
        ast_chunk_t *next = ast_cur ? ast_cur->next : ast_first;
        if (!next) {
            next = malloc(sizeof(*next));
            if (!next) {
                fprintf(stderr, "cciigs: out of memory for syntax tree nodes\n");
                exit(1);
            }
            next->next = NULL;
            if (ast_cur) ast_cur->next = next;
            else ast_first = next;
        }
        ast_cur = next;
        ast_cur_used = 0;
    }
    cc_ast_t *n = &ast_cur->nodes[ast_cur_used++];
    memset(n, 0, sizeof(*n));
    n->kind = kind;
    return n;
}

void cc_ast_free(cc_ast_t *node) {
    /* Pool-allocated: no individual frees needed */
    (void)node;
}

/* A node located at the token that makes it: its operator, keyword or opening
 * parenthesis.  Diagnostics name this line; a zeroed node printed `file:0:`.
 * Only the location is copied, so tok.type stays 0 and nothing mistakes the
 * node for a literal.  Statement nodes are located through
 * debug_line instead: their tok.line drives default PC_LNM output. */
static cc_ast_t *ast_at(cc_ast_kind_t kind, const cc_token_t *at) {
    cc_ast_t *n = cc_ast_alloc(kind);
    if (n && at) {
        n->tok.file = at->file;
        n->tok.line = at->line;
        n->tok.col = at->col;
    }
    return n;
}

/*===========================================================================
 * Parser State
 *===========================================================================*/

struct cc_parser {
    cc_scanner_t *scanner;
    cc_preproc_t *pp;           /* Optional preprocessor (NULL = direct scan) */
    cc_symtab_t *symtab;
    cc_token_t current;
    cc_token_t previous;
    cc_token_t pp_peek;         /* Peeked token (through preprocessor) */
    bool has_pp_peek;           /* Whether pp_peek is valid */
    int error_count;
    int local_offset;           /* Current local variable offset */
    bool in_loop;               /* Inside while/for/do loop */
    bool in_switch;             /* Inside switch statement */
    cc_std_t std;               /* C standard level */
    const char *current_func;   /* Current function name (for __func__) */
    int advance_count;          /* Token advance counter (stall detection) */
    int expr_depth;             /* Expression nesting depth (stack overflow guard) */
    bool pending_far;           /* __far seen in the type specifier just
                                 * parsed (consumed by parse_declaration). */
    bool pending_pascal;        /* `pascal` seen in the type specifier just parsed.
                                 * Consumed by parse_func_params when it builds a
                                 * TYPE_FUNCTION (stamps ->is_pascal). */
    bool pending_saveds;        /* `__saveds` seen in the type specifier just
                                 * parsed.  Consumed by parse_func_params when it
                                 * builds a TYPE_FUNCTION (stamps ->is_saveds). */
    int pending_align;          /* _Alignas / aligned(N) in the specifiers just
                                 * parsed (GSnux R0 (5)); read by the caller right
                                 * after parse_type_specifier returns. */
    int decl_align;             /* aligned(N) after the declarator just parsed;
                                 * the caller zeroes it before parse_declarator. */
};

/*===========================================================================
 * Token Helpers
 *===========================================================================*/

/* ORCA/C's comp is a contextual type name. Leave it available as a C
 * identifier in declarators, expressions, labels and member names. Keep
 * the original scanner token for preprocessing and token dumps. */
static cc_token_t parser_read_token(cc_parser_t *p) {
    cc_token_t t = p->pp ? cc_preproc_next(p->pp) : cc_scan(p->scanner);
    if (t.type == TOK_COMP) t.type = TOK_IDENT;
    return t;
}

static void parser_advance(cc_parser_t *p) {
    p->previous = p->current;
    if (p->has_pp_peek) {
        p->current = p->pp_peek;
        p->has_pp_peek = false;
    } else {
        p->current = parser_read_token(p);
    }
    p->advance_count++;
}

/* Peek at next token through preprocessor (macro-expansion-aware) */
static cc_token_t parser_peek(cc_parser_t *p) {
    if (p->has_pp_peek) return p->pp_peek;
    p->pp_peek = parser_read_token(p);
    p->has_pp_peek = true;
    return p->pp_peek;
}

static bool parser_check(cc_parser_t *p, cc_token_type_t type) {
    return p->current.type == type;
}

static bool parser_match(cc_parser_t *p, cc_token_type_t type) {
    if (p->current.type == type) {
        parser_advance(p);
        return true;
    }
    return false;
}

static void parser_error(cc_parser_t *p, const char *msg) {
    fprintf(stderr, "%s:%d:%d: error: %s\n",
            p->current.file ? p->current.file : "<input>",
            p->current.line, p->current.col, msg);
    p->error_count++;
}

static void parser_warning(cc_parser_t *p, const char *msg) {
    fprintf(stderr, "%s:%d:%d: warning: %s\n",
            p->current.file ? p->current.file : "<input>",
            p->current.line, p->current.col, msg);
}

static bool parser_expect(cc_parser_t *p, cc_token_type_t type, const char *msg) {
    if (p->current.type == type) {
        parser_advance(p);
        return true;
    }
    parser_error(p, msg);
    return false;
}

/* Synchronize after error: skip to next statement boundary */
static void parser_sync(cc_parser_t *p) {
    while (p->current.type != TOK_EOF) {
        if (p->current.type == TOK_SEMICOLON) {
            parser_advance(p);
            return;
        }
        if (p->current.type == TOK_RBRACE) return;
        if (p->current.type == TOK_INT || p->current.type == TOK_CHAR ||
            p->current.type == TOK_VOID || p->current.type == TOK_RETURN ||
            p->current.type == TOK_IF || p->current.type == TOK_WHILE ||
            p->current.type == TOK_FOR) return;
        parser_advance(p);
    }
}

/*===========================================================================
 * Forward Declarations
 *===========================================================================*/

static cc_ast_t *parse_expression(cc_parser_t *p);
static cc_ast_t *parse_assignment_expr(cc_parser_t *p);
static cc_ast_t *parse_conditional(cc_parser_t *p);
static cc_ast_t *parse_statement(cc_parser_t *p);
static cc_type_t *parse_type_specifier(cc_parser_t *p, cc_storage_t *storage);
static cc_type_t *parse_declarator(cc_parser_t *p, cc_type_t *base, char **out_name);
static cc_ast_t *parse_declaration(cc_parser_t *p);
static cc_ast_t *parse_initializer(cc_parser_t *p);
static cc_ast_t *parse_postfix_ops(cc_parser_t *p, cc_ast_t *expr);
static cc_type_t *complete_array_from_init(cc_type_t *t, const cc_ast_t *init);
static bool is_type_start_token(cc_parser_t *p);
static int32_t parse_int_constant(cc_parser_t *p, const char *what, int32_t fallback,
                                  bool *ok);

/*===========================================================================
 * typeof Expression Type Computation
 *===========================================================================*/

/* Compute the type of an expression AST for typeof() resolution.
 * At parse time, only leaf nodes (variables, literals) have types set.
 * This recursively computes types for compound expressions. */
cc_type_t *cc_typeof_expr(cc_ast_t *expr) {
    if (!expr) return cc_type_int();
    if (expr->type) return expr->type;

    switch (expr->kind) {
        case AST_INT_LIT:  return expr->type ? expr->type : cc_type_int();
        case AST_CHAR_LIT: return cc_type_char();
        case AST_FLOAT_LIT: return cc_type_double();
        case AST_STRING_LIT: return cc_type_pointer(cc_type_char());

        case AST_BINARY: {
            cc_type_t *lt = cc_typeof_expr(expr->left);
            cc_type_t *rt = cc_typeof_expr(expr->right);
            /* Comparison/logical operators always return int */
            switch (expr->op) {
                case TOK_EQ_EQ: case TOK_BANG_EQ:
                case TOK_LT: case TOK_GT: case TOK_LT_EQ: case TOK_GT_EQ:
                case TOK_AND_AND: case TOK_OR_OR:
                    return cc_type_int();
                case TOK_LSHIFT: case TOK_RSHIFT:
                    /* Opus 5.6 audit (v3.0.1): ISO C 6.5.7: the result of a
                     * shift has the type of the promoted left operand; the
                     * count's type plays no part.  '-10 >> 2UL' is int. */
                    return cc_type_promote(lt);
                default:
                    return cc_type_common(lt, rt);
            }
        }

        case AST_UNARY:
            if (expr->op == TOK_BANG) return cc_type_int();
            /* -, ~ and + promote their operand (C99 6.5.3.3): -(unsigned char)1
             * is the int -1 (ledger CC-64). */
            return cc_type_promote(cc_typeof_expr(expr->left));

        case AST_PRE_INC:
        case AST_PRE_DEC:
        case AST_POST_INC:
        case AST_POST_DEC:
        case AST_ASSIGN:
        case AST_COMPOUND_ASSIGN:
            /* BUGFIX 2026-07-23 (R1): these nodes carry a NULL ->type, so
             * without a case here they defaulted to int.  `long b = ++a;` then
             * saw a WORD RHS and emitted a spurious word->long sign-extend that
             * orphaned the high word and desynced the stack (b came out 0).
             * The value's type is the operated-on lvalue's type.  Mirrors
             * discard_expr_value's handling of the same node kinds. */
            return cc_typeof_expr(expr->left);

        case AST_CAST:
            return expr->type ? expr->type : cc_type_int();

        case AST_COMMA:
            /* The comma operator's type is its right operand's (ISO C 6.5.17).
             * Without this case it defaulted to int below, so a 32-bit right
             * operand was pushed as two words and consumed as one. */
            return cc_typeof_expr(expr->right);

        case AST_TERNARY: {
            cc_type_t *lt = cc_typeof_expr(expr->left);
            cc_type_t *rt = cc_typeof_expr(expr->right);
            return cc_type_common(lt, rt);
        }

        case AST_DEREF: {
            cc_type_t *pt = cc_typeof_expr(expr->left);
            if (pt && (pt->kind == TYPE_POINTER || pt->kind == TYPE_ARRAY) && pt->base)
                return pt->base;
            return cc_type_int();
        }

        case AST_ADDR_OF: {
            cc_type_t *bt = cc_typeof_expr(expr->left);
            return cc_type_pointer(bt);
        }

        case AST_SUBSCRIPT: {
            cc_type_t *bt = cc_typeof_expr(expr->left);
            if (bt && (bt->kind == TYPE_POINTER || bt->kind == TYPE_ARRAY) && bt->base)
                return bt->base;
            return cc_type_int();
        }

        case AST_MEMBER:
        case AST_ARROW: {
            /* BUGFIX 2026-07-22 (R3/R12): this defaulted to int when the member
             * node had no ->type -- the case for a member reached through a
             * DERIVED base like `a[i].m` or `(q+i)->m`. Consumers then loaded
             * the member at int width (a char member became a 16-bit word read;
             * a function-pointer member was truncated to a word). Resolve the
             * member's real type from the base struct instead. */
            if (expr->type) return expr->type;
            cc_type_t *bt = cc_typeof_expr(expr->left);
            if (expr->kind == AST_ARROW && bt &&
                (bt->kind == TYPE_POINTER || bt->kind == TYPE_ARRAY))
                bt = bt->base;
            if (bt && expr->name) {
                cc_member_t *m = cc_type_find_member(bt, expr->name);
                if (m && m->type) return cc_member_value_type(m);
            }
            return cc_type_int();
        }

        case AST_CALL: {
            /* Result type = the callee's return type.  expr->left is the function
             * expression: TYPE_FUNCTION (direct) or TYPE_POINTER->TYPE_FUNCTION
             * (indirect).  Without this a call defaulted to int below, so e.g.
             * `long x = g();` saw a WORD RHS and emitted a spurious word->long
             * convert that orphaned the high word + corrupted the store-indirect
             * pointer (the value went to $00:$0000).  Mirrors discard_expr_value's
             * AST_CALL case.  An implicit/unknown decl falls through to int. */
            cc_type_t *ft = expr->left ? expr->left->type : NULL;
            if (ft && ft->kind == TYPE_FUNCTION && ft->base)
                return ft->base;
            if (ft && ft->kind == TYPE_POINTER && ft->base &&
                ft->base->kind == TYPE_FUNCTION && ft->base->base)
                return ft->base->base;
            return cc_type_int();
        }

        default:
            return cc_type_int();
    }
}

/*===========================================================================
 * Type Specifier Parsing
 *===========================================================================*/

/* Resolve at the point of use, not at token fetch: a scope may have
 * changed after the token was peeked. An ordinary binding wins. */
static cc_token_type_t type_keyword(cc_parser_t *p, const cc_token_t *t) {
    if (t->type == TOK_IDENT && t->length == 4 && !memcmp(t->start, "comp", 4) &&
        !cc_symtab_lookup(p->symtab, "comp"))
        return TOK_COMP;
    return t->type;
}

static bool is_type_specifier(cc_token_type_t t) {
    switch (t) {
        case TOK_VOID: case TOK_CHAR: case TOK_SHORT: case TOK_INT:
        case TOK_LONG: case TOK_FLOAT: case TOK_DOUBLE: case TOK_SIGNED:
        case TOK_UNSIGNED: case TOK_STRUCT: case TOK_UNION: case TOK_ENUM:
        case TOK_CONST: case TOK_VOLATILE:
        case TOK_STATIC: case TOK_EXTERN: case TOK_AUTO: case TOK_REGISTER:
        case TOK_TYPEDEF:
        case TOK_BOOL:      /* C99: _Bool */
        case TOK_INLINE:    /* C99: inline (storage-class-like) */
        case TOK_NORETURN:  /* C11: _Noreturn (accepted, ignored) */
        case TOK_ALIGNAS:   /* C11: _Alignas (accepted, ignored) */
        case TOK_TYPEOF:    /* C23: typeof(expr_or_type) */
        case TOK_TYPEOF_UNQUAL: /* C23: typeof_unqual(expr_or_type) */
        case TOK_PASCAL:    /* ORCA/C: calling convention (ignored) */
        case TOK_COMP:      /* ORCA/C: 64-bit integer */
        case TOK_EXTENDED:  /* ORCA/C: 80-bit SANE float */
        case TOK_FAR:       /* __far: forced-LONG global addressing */
        case TOK_SAVEDS:    /* __saveds: callback save/establish DP+DBR=$00 */
        case TOK_ATTRIBUTE: /* __attribute__((...)): GNU attributes */
            return true;
        default:
            return false;
    }
}

/* GNU attribute specifiers: __attribute__((name, name(args), ...)), repeated
 * (GSnux R0 (5)).  aligned(N) raises *align (bare `aligned` means 4, the
 * largest alignment GSnux uses); packed sets *packed (member layout is packed
 * already).  Every other attribute is skipped with its arguments. */
static bool attr_name_is(const char *name, const char *want) {
    size_t n = strlen(want);
    if (strcmp(name, want) == 0) return true;
    /* the __name__ spelling */
    return strncmp(name, "__", 2) == 0 && strncmp(name + 2, want, n) == 0 &&
           strcmp(name + 2 + n, "__") == 0;
}

static void parse_gnu_attributes(cc_parser_t *p, int *align, bool *packed) {
    while (p->current.type == TOK_ATTRIBUTE) {
        parser_advance(p);
        parser_expect(p, TOK_LPAREN, "expected '((' after __attribute__");
        parser_expect(p, TOK_LPAREN, "expected '((' after __attribute__");
        while (!parser_check(p, TOK_RPAREN) && !parser_check(p, TOK_EOF)) {
            if (parser_match(p, TOK_COMMA)) continue;
            char *name = cc_token_text(&p->current);
            parser_advance(p);
            if (name && attr_name_is(name, "aligned")) {
                int a = 4;
                if (parser_match(p, TOK_LPAREN)) {
                    a = (int)parse_int_constant(p, "alignment", 4, NULL);
                    parser_expect(p, TOK_RPAREN, "expected ')' after aligned(");
                }
                if (a <= 0 || (a & (a - 1)) != 0)
                    parser_error(p, "requested alignment is not a positive power of 2");
                else if (align && a > *align)
                    *align = a;
            } else {
                if (name && packed && attr_name_is(name, "packed")) *packed = true;
                /* Attributes with semantics cciigs does not implement are
                 * named, not skipped silently (census 8); the hints and
                 * checks (unused, noreturn, format, cold, ...) are no-ops. */
                static const char *const unimplemented[] = {
                    "section", "cleanup", "weak", "alias", "weakref", "error",
                    "warning", "constructor", "destructor", "mode", "vector_size",
                    "transparent_union", "ifunc", "naked", "interrupt", NULL };
                for (int u = 0; name && unimplemented[u]; u++) {
                    if (attr_name_is(name, unimplemented[u])) {
                        char wmsg[160];
                        snprintf(wmsg, sizeof(wmsg),
                                 "attribute '%s' is not implemented and is ignored", name);
                        parser_warning(p, wmsg);
                        break;
                    }
                }
                if (parser_match(p, TOK_LPAREN)) {
                    int depth = 1;
                    while (depth > 0 && !parser_check(p, TOK_EOF)) {
                        if (parser_check(p, TOK_LPAREN)) depth++;
                        else if (parser_check(p, TOK_RPAREN)) depth--;
                        parser_advance(p);
                    }
                }
            }
            free(name);
        }
        parser_expect(p, TOK_RPAREN, "expected '))' after attributes");
        parser_expect(p, TOK_RPAREN, "expected '))' after attributes");
    }
}

/* An integer constant expression (C 6.6p6) where the grammar requires one --
 * an array size, a designator, an enumerator, a case label, a static
 * assertion, an alignment, a bit-field width.  Each of these called
 * cc_eval_const_expr() on whatever it parsed, and that returns 0 for anything
 * it cannot fold, so `int a[n];`, `[g] = 1`, `case g:` and `enum { E = g }`
 * compiled silently as 0 (CC-17).  WHAT names the context in the diagnostic;
 * on an error *OK is false and FALLBACK is returned, as ORCA/C's
 * Expression(arrayExpression) substitutes 1. */
static int32_t parse_int_constant(cc_parser_t *p, const char *what, int32_t fallback,
                                  bool *ok) {
    cc_ast_t *e = parse_conditional(p);
    if (ok) *ok = false;
    if (!e) return fallback;
    if (!cc_is_int_const_expr(e)) {
        char msg[128];
        snprintf(msg, sizeof(msg), "%s is not an integer constant expression", what);
        parser_error(p, msg);
        return fallback;
    }
    if (ok) *ok = true;
    return cc_eval_const_expr(e);
}

/* An array declarator's size, `[` consumed (C 6.7.6.2p1; ORCA/C error 45).
 * cciigs has no variable-length arrays (__STDC_NO_VLA__), so the size is an
 * integer constant expression, and it is positive -- GNU mode also takes the
 * zero-length array. */
static int parse_array_size(cc_parser_t *p) {
    bool ok;
    int32_t n = parse_int_constant(p, "array size", 1, &ok);
    if (ok && (n < 0 || (n == 0 && !cc_gnu_extensions()))) {
        char msg[96];
        snprintf(msg, sizeof(msg), "array size %ld is not positive", (long)n);
        parser_error(p, msg);
        n = 1;
    }
    return (int)n;
}

/* The width after the `:` of a bit-field declaration (CC-16).  It is an
 * integer constant expression, not only a literal (`int f : N_BITS;`); the
 * field's type is an integer type no wider than 32 bits (C 6.7.2.1p5, and
 * ORCA/C's error 115), the width is at most the type's width (_Bool: 1), and
 * only an unnamed field may have width 0 (ORCA/C error 55).  On an error the
 * field is given width 1, so the layout after it stays meaningful. */
static int parse_bitfield_width(cc_parser_t *p, const cc_type_t *t, const char *name) {
    bool ok;
    int32_t w = parse_int_constant(p, "bit-field width", 1, &ok);
    if (!ok) return 1;
    if (!t || !cc_type_is_integer(t) || t->kind == TYPE_LLONG) {
        parser_error(p, "a bit-field must have an integer type of at most 32 bits");
        return 1;
    }
    int max = t->kind == TYPE_BOOL ? 1 : t->size * 8;
    if (w < 0 || w > max) {
        char msg[96];
        snprintf(msg, sizeof(msg), "bit-field width %ld is not in 0..%d for its type",
                 (long)w, max);
        parser_error(p, msg);
        return 1;
    }
    if (w == 0 && name) {
        parser_error(p, "a named bit-field cannot have width 0");
        return 1;
    }
    return (int)w;
}

/* Ledger CC-volatile-record.  The qualifiers of a struct, union, enum or
 * typeof specifier: those written before it (`volatile struct {...} v`) and
 * after it (`struct S volatile v`).  These specifiers returned before the
 * qualifier step at the end of parse_type_specifier, so the qualifier was
 * dropped: accesses to `v` were not volatile, and the accumulator generator
 * merged two reads of `v.b` (cg05_volatile_access).  The qualified type is a
 * shallow copy, as there.  A record's members are stored in its type, so a
 * copy of one not yet complete (`volatile struct S *p;` before `struct S
 * {...}`) would never see them: it stays unqualified, as before. */
/* Ledger CG-acc-far: the out-of-band carries the end of parse_type_specifier
 * sets (far, pascal, __saveds, alignment) were skipped too, so `__far struct
 * P g;` was not far: every access to g was absolute. */
static cc_type_t *qualify_tagged(cc_parser_t *p, cc_type_t *base, bool c, bool v,
                                 bool far, bool pascal, bool saveds, int align) {
    while (p->current.type == TOK_CONST || p->current.type == TOK_VOLATILE ||
           p->current.type == TOK_FAR) {
        if (p->current.type == TOK_CONST) c = true;
        else if (p->current.type == TOK_VOLATILE) v = true;
        else far = true;
        parser_advance(p);
    }
    p->pending_far = far;
    p->pending_pascal = pascal;
    p->pending_saveds = saveds;
    p->pending_align = align;
    if (!base || (!c && !v)) return base;
    if ((!c || base->is_const) && (!v || base->is_volatile))
        return base;            /* already so qualified */
    if ((base->kind == TYPE_STRUCT || base->kind == TYPE_UNION) &&
        base->size == 0 && base->member_count == 0)
        return base;
    cc_type_t *q = cc_type_alloc();
    if (!q) return base;
    *q = *base;
    if (c) q->is_const = true;
    if (v) q->is_volatile = true;
    return q;
}

static cc_type_t *parse_type_specifier(cc_parser_t *p, cc_storage_t *storage) {
    bool has_signed = false, has_unsigned = false;
    bool has_short = false;
    int long_count = 0;
    bool has_const = false, has_volatile = false;
    bool has_far = false;
    bool has_pascal = false;
    bool has_saveds = false;
    cc_type_t *base = NULL;

    int spec_align = 0;
    bool spec_packed = false;
    if (storage) *storage = STORAGE_NONE;
    p->pending_align = 0;
    p->pending_far = false;
    p->pending_pascal = false;
    p->pending_saveds = false;

    /* At most one storage class (C 6.7.1p2), and none in a member declaration
     * or a type name, where the caller has no slot for it (6.7.2.1p1, 6.7.7p1).
     * The last one silently won, and the rest were dropped (CC-49). */
    cc_storage_t seen = STORAGE_NONE;
    for (;;) {
        cc_token_type_t spec = type_keyword(p, &p->current);
        if (!is_type_specifier(spec)) break;
        /* With an explicit base e.g. "int comp", comp is the name. */
        if (spec == TOK_COMP && base) break;
        if (spec == TOK_COMP && (has_signed || has_unsigned || has_short || long_count)) {
            /* A sign or width can stand alone in "unsigned comp = 1",
             * but "signed comp value" still declares the ORCA type. */
            cc_token_type_t next = parser_peek(p).type;
            /* In sizeof(signed comp) and casts, no parameter can be named. */
            bool type_only = !storage && next == TOK_RPAREN;
            if (!type_only && next != TOK_IDENT && next != TOK_STAR &&
                next != TOK_CONST && next != TOK_VOLATILE)
                break;
        }
        cc_storage_t sc = STORAGE_NONE;
        switch (p->current.type) {
            case TOK_STATIC:   sc = STORAGE_STATIC;   break;
            case TOK_EXTERN:   sc = STORAGE_EXTERN;   break;
            case TOK_AUTO:     sc = STORAGE_AUTO;     break;
            case TOK_REGISTER: sc = STORAGE_REGISTER; break;
            case TOK_TYPEDEF:  sc = STORAGE_TYPEDEF;  break;
            default: break;
        }
        if (sc != STORAGE_NONE) {
            char msg[96];
            if (!storage) {
                snprintf(msg, sizeof msg, "storage class '%.*s' is not allowed here",
                         p->current.length, p->current.start);
                parser_error(p, msg);
            } else if (seen == sc) {
                snprintf(msg, sizeof msg, "duplicate '%.*s'", p->current.length, p->current.start);
                parser_error(p, msg);
            } else if (seen != STORAGE_NONE) {
                parser_error(p, "multiple storage classes in declaration specifiers");
            } else {
                *storage = sc;
            }
            seen = sc;
            parser_advance(p);
            continue;
        }
        switch (spec) {

            /* Qualifiers */
            case TOK_CONST:    has_const = true; break;
            case TOK_VOLATILE: has_volatile = true; break;
            case TOK_FAR:      has_far = true; break;

            /* Sign */
            case TOK_SIGNED:   has_signed = true; break;
            case TOK_UNSIGNED: has_unsigned = true; break;

            /* Size */
            case TOK_SHORT: has_short = true; break;
            case TOK_LONG:  long_count++; break;

            /* inline / _Noreturn / pascal: accepted and ignored (no semantic effect) */
            case TOK_INLINE: break;
            case TOK_NORETURN: break;
            case TOK_PASCAL: has_pascal = true; break;  /* ORCA/C calling convention */
            case TOK_SAVEDS: has_saveds = true; break;  /* __saveds callback prologue */
            case TOK_ALIGNAS:
                /* _Alignas(n) or _Alignas(type): the object's alignment
                 * (GSnux R0 (5); it was consumed and ignored). */
                parser_advance(p);  /* _Alignas */
                if (parser_match(p, TOK_LPAREN)) {
                    int a = 0;
                    if (is_type_specifier(type_keyword(p, &p->current))) {
                        cc_type_t *at = parse_type_specifier(p, NULL);
                        if (at) at = parse_declarator(p, at, NULL);
                        a = cc_type_alignof(at);
                    } else {
                        a = (int)parse_int_constant(p, "alignment", 0, NULL);
                        if (a < 0 || (a & (a - 1)) != 0)
                            parser_error(p, "_Alignas: alignment is not a power of 2");
                    }
                    parser_expect(p, TOK_RPAREN, "expected ')' after _Alignas");
                    if (a > spec_align) spec_align = a;
                }
                continue;  /* Already advanced past _Alignas(...) */

            case TOK_ATTRIBUTE:
                parse_gnu_attributes(p, &spec_align, &spec_packed);
                continue;  /* Already advanced past the attributes */

            case TOK_TYPEOF:
            case TOK_TYPEOF_UNQUAL: {
                /* C23: typeof(expr_or_type) */
                bool strip_qual = (p->current.type == TOK_TYPEOF_UNQUAL);
                parser_advance(p);
                parser_expect(p, TOK_LPAREN, "expected '(' after typeof");
                if (is_type_specifier(type_keyword(p, &p->current))) {
                    base = parse_type_specifier(p, NULL);
                    if (base) base = parse_declarator(p, base, NULL);
                } else {
                    cc_ast_t *expr = parse_expression(p);
                    base = expr ? cc_typeof_expr(expr) : cc_type_int();
                }
                parser_expect(p, TOK_RPAREN, "expected ')' after typeof");
                if (strip_qual && base && (base->is_const || base->is_volatile)) {
                    /* typeof_unqual strips qualifiers — but `base` may be a
                     * shared singleton (typeof of a plain-int expr), so clear
                     * the flags on a shallow copy, never on the singleton. */
                    cc_type_t *unq = cc_type_alloc();
                    if (unq) {
                        *unq = *base;
                        unq->is_const = false;
                        unq->is_volatile = false;
                        base = unq;
                    }
                }
                return qualify_tagged(p, base, has_const, has_volatile,
                                      has_far, has_pascal, has_saveds, spec_align);
            }

            /* Base types */
            case TOK_VOID:   base = cc_type_void(); break;
            case TOK_BOOL:   base = cc_type_bool(); break;
            case TOK_CHAR:   base = has_unsigned ? cc_type_uchar() : cc_type_char(); break;
            case TOK_INT:    base = has_unsigned ? cc_type_uint() : cc_type_int(); break;
            case TOK_FLOAT:  base = cc_type_float(); break;
            case TOK_DOUBLE: base = cc_type_double(); break;
            case TOK_COMP:     base = cc_type_llong(); break;  /* ORCA: comp = 64-bit int */
            case TOK_EXTENDED: base = cc_type_double(); break; /* ORCA: extended = 80-bit SANE */

            case TOK_STRUCT:
            case TOK_UNION: {
                bool is_struct = (p->current.type == TOK_STRUCT);
                parser_advance(p);
                int rec_align = 0;
                bool rec_packed = false;
                parse_gnu_attributes(p, &rec_align, &rec_packed);
                char *tag = NULL;
                if (p->current.type == TOK_IDENT) {
                    tag = cc_token_text(&p->current);
                    parser_advance(p);
                }

                /* Look up existing tag, or create new type */
                if (tag) {
                    cc_symbol_t *tag_sym = cc_symtab_lookup_tag(p->symtab, tag);
                    if (tag_sym && tag_sym->type) {
                        base = tag_sym->type;
                    } else {
                        base = is_struct ? cc_type_struct(tag) : cc_type_union(tag);
                    }
                } else {
                    base = is_struct ? cc_type_struct(NULL) : cc_type_union(NULL);
                }

                /* Register tag early for self-referential types (linked lists) */
                if (tag && !cc_symtab_lookup_tag(p->symtab, tag)) {
                    cc_symtab_add(p->symtab, tag, SYM_STRUCT_TAG, base);
                }

                /* Struct/union body */
                if (parser_match(p, TOK_LBRACE)) {
                    while (!parser_check(p, TOK_RBRACE) && !parser_check(p, TOK_EOF)) {
                        /* GNU: a stray ';' in a member list (`int a;;`) is
                         * an empty member declaration (census group A).  It
                         * was a hard error; outside GNU mode it is accepted
                         * with the diagnostic ISO requires. */
                        if (parser_check(p, TOK_SEMICOLON)) {
                            if (!cc_gnu_extensions())
                                parser_warning(p, "extra ';' in a struct or union (a GNU extension)");
                            parser_advance(p);
                            continue;
                        }
                        cc_type_t *base_mtype = parse_type_specifier(p, NULL);
                        int mspec_align = p->pending_align;
                        if (!base_mtype) {
                            /* Ledger CC-01: this was a silent `continue`, and
                             * `parser_sync` consumes far enough to take the
                             * REMAINING members with it -- so one unknown type
                             * specifier emptied the whole struct and
                             * `sizeof()` came out 0 with no diagnostic.  The
                             * shipped <iigs/records.h> hit it on the first
                             * member of every record. */
                            parser_error(p, "unknown type in struct/union member");
                            /* Opus 5.6 audit (v3.0.1): parser_sync stops ON a
                             * statement keyword such as 'return' without
                             * consuming it, so 'n(struct{return' came back to
                             * the same token forever.  Make progress. */
                            {
                                cc_token_type_t before = p->current.type;
                                parser_sync(p);
                                if (p->current.type == before &&
                                    before != TOK_RBRACE && before != TOK_EOF)
                                    parser_advance(p);
                            }
                            continue;
                        }
                        /* C11: anonymous struct/union — hoist members */
                        if ((base_mtype->kind == TYPE_STRUCT ||
                             base_mtype->kind == TYPE_UNION) &&
                            (parser_check(p, TOK_SEMICOLON))) {
                            /* No declarator: struct/union { ... }; directly */
                            /* The anonymous member occupies base_mtype->size
                             * bytes at the end of a struct, or at 0 in a union;
                             * its members keep their offsets within it.  Adding
                             * them one by one used to grow a struct by the SUM
                             * of their sizes -- wrong for an anonymous union,
                             * or packed bit-fields -- and placed an anonymous
                             * member of a union past the union's end (CC-16). */
                            bool in_union = base->kind == TYPE_UNION;
                            int at = in_union ? 0 : base->size;
                            for (int mi = 0; mi < base_mtype->member_count; mi++) {
                                cc_member_t *src = &base_mtype->members[mi];
                                cc_member_t *dst = cc_type_add_member(base, src->name, src->type);
                                if (dst) {
                                    dst->offset = at + src->offset;
                                    dst->bit_offset = src->bit_offset;
                                    dst->bit_width = src->bit_width;
                                }
                            }
                            if (!in_union)
                                base->size = at + base_mtype->size;
                            else if (base_mtype->size > base->size)
                                base->size = base_mtype->size;
                            parser_expect(p, TOK_SEMICOLON, "expected ';' after member");
                            continue;
                        }
                        /* Comma loop: int x, y, z; */
                        do {
                            cc_type_t *mtype = base_mtype;
                            char *mname = NULL;
                            p->decl_align = 0;
                            /* `int : 4;` -- an unnamed bit-field has no
                             * declarator (CC-16; it was a syntax error). */
                            if (!parser_check(p, TOK_COLON))
                                mtype = parse_declarator(p, mtype, &mname);
                            int m_align = mspec_align > p->decl_align ? mspec_align
                                                                       : p->decl_align;
                            if (parser_match(p, TOK_COLON)) {
                                /* A bit-field: the width is known before the
                                 * member is added, so the layout can pack it. */
                                int width = parse_bitfield_width(p, mtype, mname);
                                if (m_align > 0)
                                    parser_error(p, "a bit-field cannot have an alignment specifier");
                                cc_type_add_bit_member(base, mname, mtype, width);
                            } else if (mname) {
                                cc_type_add_member_aligned(base, mname, mtype, m_align);
                            } else {
                                parser_error(p, "expected a member name");
                            }
                            free(mname);
                        } while (parser_match(p, TOK_COMMA));
                        /* Apple's APW C headers (Quickdraw.h's `Long fidLong }`) and
                         * GS/OS sources (ASPDefs.h's `char ObjName[N] }`) leave the `;`
                         * off the LAST member; the period compiler accepted it. */
                        if (parser_check(p, TOK_RBRACE))
                            parser_warning(p, "missing ';' before '}' after the last member (accepted: ORCA/APW C)");
                        else
                            parser_expect(p, TOK_SEMICOLON, "expected ';' after member");
                    }
                    parser_expect(p, TOK_RBRACE, "expected '}'");
                    /* Attributes after the body apply to the type:
                     * struct rb_node {...} __attribute__((aligned(sizeof(long)))); */
                    parse_gnu_attributes(p, &rec_align, &rec_packed);
                    if (rec_align > base->align) base->align = rec_align;
                    if (rec_packed) base->is_packed = true;
                    cc_type_finish_record(base);
                    /* Register tag in symbol table after parsing body */
                    if (tag) {
                        cc_symbol_t *existing = cc_symtab_lookup_tag(p->symtab, tag);
                        if (!existing) {
                            cc_symtab_add(p->symtab, tag, SYM_STRUCT_TAG, base);
                        }
                    }
                }
                if (tag) free(tag);
                p->pending_align = spec_align;
                return qualify_tagged(p, base, has_const, has_volatile,
                                      has_far, has_pascal, has_saveds, spec_align);  /* Don't advance again */
            }

            case TOK_ENUM: {
                parser_advance(p);
                const char *tag = NULL;
                if (p->current.type == TOK_IDENT) {
                    tag = cc_token_text(&p->current);
                    parser_advance(p);
                }
                /* One type per enum tag, as for struct tags: a reference to
                 * `enum big` must see the definition's size (a wide enum is 4
                 * bytes), not a fresh 2-byte enum type. */
                {
                    cc_symbol_t *tag_sym = tag ? cc_symtab_lookup_tag(p->symtab, tag) : NULL;
                    if (tag_sym && tag_sym->type && tag_sym->type->kind == TYPE_ENUM) {
                        base = tag_sym->type;
                    } else {
                        base = cc_type_enum(tag);
                        if (tag && base)
                            cc_symtab_add(p->symtab, tag, SYM_ENUM_TAG, base);
                    }
                }
                if (tag) free((void*)tag);

                if (parser_match(p, TOK_LBRACE)) {
                    int eval = 0;
                    bool wide = false;
                    while (!parser_check(p, TOK_RBRACE) && !parser_check(p, TOK_EOF)) {
                        if (p->current.type == TOK_IDENT) {
                            char *ename = cc_token_text(&p->current);
                            parser_advance(p);
                            if (parser_match(p, TOK_ASSIGN)) {
                                eval = (int)parse_int_constant(p, "enumerator value", eval, NULL);
                            }
                            /* An enumerator that doesn't fit int (16 bits here)
                             * is a long, and widens its enum (GNU C; C23 6.7.2.2).
                             * Every one was typed int, so 0x12345 read back as
                             * 0x2345 (census miscompile 11).
                             * GNU mode and C23 only: before C23, ISO C makes an
                             * enumerator int's range a constraint, so c89/c99/c11
                             * keep the int typing and the 2-byte enum they always
                             * had (ORCA-era record layouts depend on it) and warn.
                             * The value is truncated to int, as its type says: it
                             * was kept whole, so a load pushed a long where an int
                             * was used and read back stack garbage at run time. */
                            bool fits = (eval >= -32768 && eval <= 32767);
                            bool widen = !fits && (cc_gnu_extensions() || p->std >= CC_STD_C23);
                            if (widen) wide = true;
                            if (!fits && !widen) {
                                int narrowed = (int)(int16_t)(uint16_t)(eval & 0xFFFF);
                                char wmsg[240];
                                snprintf(wmsg, sizeof(wmsg),
                                         "enumerator value %ld is outside the range of int (ISO C "
                                         "before C23) and is truncated to %d; a wide enumerator "
                                         "needs --std=gnu* or --std=c23", (long)eval, narrowed);
                                parser_warning(p, wmsg);
                                eval = narrowed;
                            }
                            cc_symbol_t *es = cc_symtab_add(p->symtab, ename, SYM_ENUM_CONST,
                                                            widen ? cc_type_long() : cc_type_int());
                            if (es) es->enum_value = eval++;
                            free(ename);
                        }
                        if (!parser_match(p, TOK_COMMA)) break;
                    }
                    parser_expect(p, TOK_RBRACE, "expected '}'");
                    if (wide && base) base->size = 4;   /* the enum's type is long */
                    {
                        bool enum_packed = false;
                        parse_gnu_attributes(p, NULL, &enum_packed);
                        if (enum_packed)
                            parser_warning(p, "packed on an enum is not implemented "
                                              "(the enum keeps its int size)");
                    }
                }
                return qualify_tagged(p, base, has_const, has_volatile,
                                      has_far, has_pascal, has_saveds, spec_align);
            }

            default: break;
        }
        parser_advance(p);
    }

    /* Check for typedef name (identifier that resolves to SYM_TYPEDEF).
     * Ledger CC-kr-typedef: not after signed/unsigned/short/long, which a
     * typedef name cannot join (C 6.7.2p2): in `long handle;` with a typedef
     * `handle` in scope, `handle` is the declarator, not a second type. */
    if (!base && !has_signed && !has_unsigned && !has_short && long_count == 0 &&
        p->current.type == TOK_IDENT) {
        char *name = cc_token_text(&p->current);
        cc_symbol_t *sym = cc_symtab_lookup(p->symtab, name);
        if (sym && sym->kind == SYM_TYPEDEF) {
            base = sym->type;
            free(name);
            parser_advance(p);
        } else {
            free(name);
        }
    }

    /* Resolve combined specifiers */
    if (!base) {
        if (has_short) {
            base = has_unsigned ? cc_type_ushort() : cc_type_short();
        } else if (long_count >= 2) {
            base = has_unsigned ? cc_type_ullong() : cc_type_llong();
        } else if (long_count == 1) {
            base = has_unsigned ? cc_type_ulong() : cc_type_long();
        } else if (has_signed || has_unsigned) {
            base = has_unsigned ? cc_type_uint() : cc_type_int();
        }
    } else if (base == cc_type_int() || base == cc_type_uint()) {
        if (has_short) base = has_unsigned ? cc_type_ushort() : cc_type_short();
        else if (long_count >= 2) base = has_unsigned ? cc_type_ullong() : cc_type_llong();
        else if (long_count == 1) base = has_unsigned ? cc_type_ulong() : cc_type_long();
    }

    if (!base) return NULL;

    /* const/volatile belong on the TYPE (sema/codegen read ->is_const /
     * ->is_volatile), but `base` may be a shared singleton (cc_type_int(),
     * etc.).  Stamping a flag straight onto it would poison EVERY same-base
     * variable in the whole translation unit — and because sema re-emits the
     * RHS for a volatile lvalue (to avoid a side-effecting re-read), a leaked
     * `volatile` flag makes an ordinary assignment evaluate its RHS twice
     * (calling a side-effecting function call twice).  So qualify a shallow
     * copy, never the singleton.  On pool exhaustion (copy == NULL) we fall
     * back to the unqualified base rather than poison the shared type. */
    if (has_const || has_volatile) {
        cc_type_t *qual = cc_type_alloc();
        if (qual) {
            *qual = *base;
            if (has_const) qual->is_const = true;
            if (has_volatile) qual->is_volatile = true;
            base = qual;
        }
    }
    /* Carry the far qualifier out-of-band (base types are shared singletons,
     * so we must NOT mutate a flag onto the type).  parse_declaration consumes
     * p->pending_far immediately after this returns. */
    p->pending_far = has_far;
    /* Same out-of-band carry for the Pascal calling convention.  Consumed by
     * parse_func_params when it wraps the return type in a TYPE_FUNCTION. */
    p->pending_pascal = has_pascal;
    /* Same out-of-band carry for the __saveds callback attribute. */
    p->pending_saveds = has_saveds;
    /* And for _Alignas / aligned(N) (GSnux R0 (5)). */
    p->pending_align = spec_align;

    return base;
}

/*===========================================================================
 * Declarator Parsing (handles *, [], ())
 *===========================================================================*/

/* Helper: parse function parameter list (already past the opening '(').
 * Returns a function type wrapping ret_type. Consumes through ')'. */
static void parser_error_at(cc_parser_t *p, const cc_token_t *at, const char *msg) {
    fprintf(stderr, "%s:%d:%d: error: %s\n", at->file ? at->file : "<input>",
            at->line, at->col, msg);
    p->error_count++;
}

/* A parameter takes `register` or no storage class (C 6.7.6.3p2). */
static void check_param_storage(cc_parser_t *p, cc_storage_t sc, const cc_token_t *at,
                                const char *name) {
    if (sc == STORAGE_NONE || sc == STORAGE_REGISTER) return;
    char msg[160];
    if (name) snprintf(msg, sizeof msg, "storage class specified for parameter '%s'", name);
    else snprintf(msg, sizeof msg, "storage class specified for unnamed parameter");
    parser_error_at(p, at, msg);
}

/* The storage class a declarator may have where it is declared: not `auto`
 * or `register` at file scope (6.9p2); a function only `extern` or `static`,
 * and at block scope only `extern` (6.7.1p7, 6.9.1p4; GNU mode, see below).  All were accepted,
 * and the ORCA/C Deviance test D4.3.0.1 compiled (CC-49). */
static void check_decl_storage(cc_parser_t *p, cc_storage_t sc, const cc_type_t *t,
                               const char *name, const cc_token_t *at, bool definition) {
    static const char *const names[] = { "", "auto", "static", "extern", "register", "typedef" };
    if (sc == STORAGE_NONE || (sc == STORAGE_TYPEDEF && !definition)) return;
    bool file_scope = cc_symtab_scope_depth(p->symtab) == 0;
    char msg[192];
    msg[0] = '\0';
    if (t && cc_type_is_function(t)) {
        if (definition && sc != STORAGE_EXTERN && sc != STORAGE_STATIC)
            snprintf(msg, sizeof msg, "function definition declared '%s'", names[sc]);
        /* A block-scope `static` function declaration is gcc's error but
         * ORCA/C's own conformance tests use it (C6.2.3.1, C4.5.3.4, ...),
         * so only GNU mode reports it. */
        else if (!definition && (sc == STORAGE_AUTO || sc == STORAGE_REGISTER ||
                                 (!file_scope && sc == STORAGE_STATIC && cc_gnu_extensions())))
            snprintf(msg, sizeof msg, "invalid storage class for function '%s'",
                     name ? name : "");
    } else if (file_scope && (sc == STORAGE_AUTO || sc == STORAGE_REGISTER)) {
        snprintf(msg, sizeof msg, "file-scope declaration of '%s' specifies '%s'",
                 name ? name : "", names[sc]);
    }
    if (msg[0]) parser_error_at(p, at, msg);
}

static cc_type_t *parse_func_params(cc_parser_t *p, cc_type_t *ret_type) {
    cc_type_t *param_types[CC_MAX_PARAMS];
    char *param_names_arr[CC_MAX_PARAMS];
    char *param_words_arr[CC_MAX_PARAMS];
    bool any_word = false;
    int param_count = 0;
    bool variadic = false;
    /* Capture `pascal` (seen on the return-type specifier, e.g.
     * `pascal int f(int,int)`) BEFORE parsing params — parse_type_specifier
     * for each param resets p->pending_pascal. */
    bool is_pascal = p->pending_pascal;
    /* Same: capture __saveds before the per-param parse resets it. */
    bool is_saveds = p->pending_saveds;
    /* A parameter's attributes belong to it, not to the declarator around it. */
    int saved_decl_align = p->decl_align;
    memset(param_names_arr, 0, sizeof(param_names_arr));
    memset(param_words_arr, 0, sizeof(param_words_arr));

    if (!parser_check(p, TOK_RPAREN)) {
        /* Check for (void) */
        if (parser_check(p, TOK_VOID)) {
            cc_token_t next = parser_peek(p);
            if (next.type == TOK_RPAREN) {
                parser_advance(p);  /* consume void */
            } else {
                goto parse_fparams;
            }
        } else {
            parse_fparams:
            do {
                if (parser_match(p, TOK_ELLIPSIS)) {
                    variadic = true;
                    break;
                }
                cc_storage_t psc;
                cc_token_t pat = p->current;
                /* Ledger CC-kr-typedef: a lone identifier before ',' or ')'
                 * may be a K&R parameter that reuses a typedef name. */
                char *bare_word = NULL;
                if (p->current.type == TOK_IDENT) {
                    cc_token_t nx = parser_peek(p);
                    if (nx.type == TOK_COMMA || nx.type == TOK_RPAREN)
                        bare_word = cc_token_text(&p->current);
                }
                cc_type_t *ptype = parse_type_specifier(p, &psc);
                if (!ptype) ptype = cc_type_int();
                char *pname = NULL;
                ptype = parse_declarator(p, ptype, &pname);
                if (pname && bare_word) { free(bare_word); bare_word = NULL; }
                check_param_storage(p, psc, &pat, pname);
                /* C standard: array parameters decay to pointers */
                if (ptype && ptype->kind == TYPE_ARRAY) {
                    ptype = cc_type_pointer(ptype->base);
                }
                if (param_count < CC_MAX_PARAMS) {
                    param_types[param_count] = ptype;
                    param_names_arr[param_count] = pname;
                    param_words_arr[param_count] = bare_word;
                    if (bare_word) any_word = true;
                    param_count++;
                } else {
                    free(pname);
                    free(bare_word);
                }
            } while (parser_match(p, TOK_COMMA));
        }
    }
    parser_expect(p, TOK_RPAREN, "expected ')'");

    cc_type_t **params = NULL;
    const char **pnames = NULL;
    if (param_count > 0) {
        params = malloc(param_count * sizeof(cc_type_t*));
        cc_type_note_heap_params(params);
        if (!params) return NULL;
        memcpy(params, param_types, param_count * sizeof(cc_type_t*));
        pnames = malloc(param_count * sizeof(const char*));
        if (!pnames) { free(params); return NULL; }
        memcpy(pnames, param_names_arr, param_count * sizeof(const char*));
    }
    cc_type_t *ftype = cc_type_function(ret_type, params, param_count, variadic);
    ftype->param_names = pnames;
    if (any_word) {
        const char **pwords = malloc(param_count * sizeof(const char*));
        if (pwords) memcpy(pwords, param_words_arr, param_count * sizeof(const char*));
        ftype->param_words = pwords;
    }
    ftype->is_pascal = is_pascal;
    ftype->is_saveds = is_saveds;
    p->decl_align = saved_decl_align;
    return ftype;
}

static cc_type_t *parse_declarator_core(cc_parser_t *p, cc_type_t *base, char **out_name);

/* ORCA/C `inline(code, addr)` after a function declarator, e.g.
 *   extern pascal Word QDVersion(void) inline(0x0404,dispatcher);
 * (every ORCACDefs tool header).  Both operands are integer constant
 * expressions (`dispatcher` is a macro for 0xE10000L).  The suffix rides on
 * the function type; on any other declarator it is consumed and ignored. */
static void parse_orca_inline(cc_parser_t *p, cc_type_t *t) {
    if (p->current.type != TOK_INLINE || parser_peek(p).type != TOK_LPAREN)
        return;
    parser_advance(p);                         /* inline */
    parser_advance(p);                         /* ( */
    cc_ast_t *code = parse_conditional(p);
    parser_expect(p, TOK_COMMA, "expected ',' in inline(code, address)");
    cc_ast_t *addr = parse_conditional(p);
    parser_expect(p, TOK_RPAREN, "expected ')' after inline(code, address)");
    if (t && t->kind == TYPE_FUNCTION && code && addr) {
        t->has_inline = true;
        t->inline_code = (int)cc_eval_const_expr(code);
        t->inline_addr = (long)cc_eval_const_expr(addr);
    }
}

/* A declarator, then any attributes after it (`int x __attribute__((aligned(4)))`,
 * `void f(void) __attribute__((noreturn))`); aligned(N) raises p->decl_align. */
/* No function returns an array or a function, and no array has functions as
 * its elements (C 6.7.6.2p1, 6.7.6.3p1; ORCA/C's Deviance test D9.2.0.1).
 * The whole derived chain is checked, so `typedef int A[3]; A f(void);` is
 * caught as well as `int (g(void))[3]` (CC-48). */
static void check_derived_type(cc_parser_t *p, const cc_type_t *t, const cc_token_t *at,
                               const char *name) {
    for (; t && (t->kind == TYPE_POINTER || t->kind == TYPE_ARRAY || t->kind == TYPE_FUNCTION);
         t = t->base) {
        const cc_type_t *b = t->base;
        const char *what = NULL;
        if (t->kind == TYPE_FUNCTION && b && b->kind == TYPE_ARRAY)
            what = "function returning an array";
        else if (t->kind == TYPE_FUNCTION && b && b->kind == TYPE_FUNCTION)
            what = "function returning a function";
        else if (t->kind == TYPE_ARRAY && b && b->kind == TYPE_FUNCTION)
            what = "array of functions";
        if (what) {
            fprintf(stderr, "%s:%d:%d: error: '%s' declared as %s\n",
                    at->file ? at->file : "<input>", at->line, at->col,
                    name ? name : "type name", what);
            p->error_count++;
            return;
        }
    }
}

static cc_type_t *parse_declarator(cc_parser_t *p, cc_type_t *base, char **out_name) {
    cc_token_t at = p->current;
    char *name = NULL;
    if (!out_name) out_name = &name;
    cc_type_t *t = parse_declarator_core(p, base, out_name);
    check_derived_type(p, t, &at, *out_name);
    free(name);
    parse_gnu_attributes(p, &p->decl_align, NULL);
    parse_orca_inline(p, t);
    return t;
}

/* Does the `(` at the start of a direct declarator open a nested declarator
 * rather than a parameter list?  It does before `*`, `(`, or a name that is
 * not a typedef (C 6.7.6; in a parameter, `(T)` with T a typedef is a
 * function taking a T, 6.7.6.3p11). */
static bool starts_nested_declarator(cc_parser_t *p) {
    cc_token_t next = parser_peek(p);
    if (next.type == TOK_STAR || next.type == TOK_LPAREN) return true;
    if (next.type != TOK_IDENT) return false;
    char name[256];
    int len = next.length < 255 ? next.length : 255;
    memcpy(name, next.start, len);
    name[len] = '\0';
    cc_symbol_t *sym = cc_symtab_lookup(p->symtab, name);
    return !(sym && sym->kind == SYM_TYPEDEF);
}

/* An array's size is fixed when it is built; recompute it along a chain whose
 * element types were filled in afterwards. */
static void fix_array_sizes(cc_type_t *t) {
    if (!t || (t->kind != TYPE_ARRAY && t->kind != TYPE_POINTER && t->kind != TYPE_FUNCTION))
        return;
    fix_array_sizes(t->base);
    if (t->kind == TYPE_ARRAY)
        t->size = (t->base && t->array_size > 0) ? t->base->size * t->array_size : 0;
}

/* declarator: pointer* direct-declarator, where a direct declarator is a name
 * or a parenthesised declarator, then any number of [N] and (params)
 * suffixes (C 6.7.6).  Suffixes bind tighter than pointers and the nearest
 * one is outermost; a nested declarator applies to everything outside it.
 * The nested one is parsed against a placeholder that the outer type then
 * replaces.  This was a set of shapes -- `(*name)`, `(*name[N])` and one
 * suffix -- so `void (*signal(int, void (*)(int)))(int)`, `int (f)(int)` and
 * `int (*f(void))[3]` did not parse (CC-48). */
static cc_type_t *parse_declarator_core(cc_parser_t *p, cc_type_t *base, char **out_name) {
    bool named = false;
    while (parser_match(p, TOK_STAR)) {
        base = cc_type_pointer(base);
        /* const/volatile/restrict after * */
        while (parser_match(p, TOK_CONST) || parser_match(p, TOK_VOLATILE) ||
               parser_match(p, TOK_RESTRICT)) {
            /* Qualifiers accepted, restrict ignored */
        }
    }

    cc_type_t *inner = NULL, *hole = NULL;
    if (parser_check(p, TOK_LPAREN) && starts_nested_declarator(p)) {
        parser_advance(p);  /* ( */
        hole = cc_type_alloc();
        if (!hole) return base;
        inner = parse_declarator_core(p, hole, out_name);
        named = out_name && *out_name;
        parser_expect(p, TOK_RPAREN, "expected ')'");
    } else if (p->current.type == TOK_IDENT) {
        if (out_name) *out_name = cc_token_text(&p->current);
        named = true;
        parser_advance(p);
    }
    if (!named && out_name) *out_name = NULL;

    /* Suffixes, chained outermost first: a[3][4] is array 3 of array 4. */
    cc_type_t *first = NULL, *last = NULL;
    for (;;) {
        cc_type_t *node;
        if (parser_match(p, TOK_LBRACKET)) {
            int count = -1;   /* empty brackets: unsized */
            if (!parser_check(p, TOK_RBRACKET)) count = parse_array_size(p);
            parser_expect(p, TOK_RBRACKET, "expected ']'");
            node = cc_type_array(NULL, count);
        } else if (parser_match(p, TOK_LPAREN)) {
            node = parse_func_params(p, NULL);
        } else {
            break;
        }
        if (!node) break;
        if (last) last->base = node;
        else first = node;
        last = node;
    }
    if (last) {
        last->base = base;
        fix_array_sizes(first);
        base = first;
    }

    if (inner) {
        if (inner == hole) return base;
        cc_type_t *n = inner;
        while (n->base && n->base != hole) n = n->base;
        n->base = base;
        fix_array_sizes(inner);
        base = inner;
    }
    return base;
}

/*===========================================================================
 * Expression Parsing (Pratt / Recursive Descent)
 *===========================================================================*/

/* Precedence levels, lowest to highest */
static cc_ast_t *parse_primary(cc_parser_t *p);
static cc_ast_t *parse_postfix(cc_parser_t *p);
static cc_ast_t *parse_unary(cc_parser_t *p);
static cc_ast_t *parse_cast(cc_parser_t *p);
static cc_ast_t *parse_multiplicative(cc_parser_t *p);
static cc_ast_t *parse_additive(cc_parser_t *p);
static cc_ast_t *parse_shift(cc_parser_t *p);
static cc_ast_t *parse_relational(cc_parser_t *p);
static cc_ast_t *parse_equality(cc_parser_t *p);
static cc_ast_t *parse_bitand(cc_parser_t *p);
static cc_ast_t *parse_bitxor(cc_parser_t *p);
static cc_ast_t *parse_bitor(cc_parser_t *p);
static cc_ast_t *parse_logand(cc_parser_t *p);
static cc_ast_t *parse_logor(cc_parser_t *p);
static cc_ast_t *parse_conditional(cc_parser_t *p);

/* sizeof of void or of a function type: a constraint violation in ISO C, which
 * cciigs answered with 0 and no diagnostic.  GNU mode gives 1 (cc_type_sizeof);
 * the ISO/ORCA modes keep the 0 and now say so. */
static void warn_sizeof_void(cc_parser_t *p, const cc_type_t *t) {
    if (!t || cc_gnu_extensions()) return;
    if (t->kind == TYPE_VOID)
        parser_warning(p, "invalid application of sizeof to a void type (0 here; 1 with "
                          "--std=gnu* or -fgnu-extensions)");
    else if (t->kind == TYPE_FUNCTION)
        parser_warning(p, "invalid application of sizeof to a function type (0 here; 1 with "
                          "--std=gnu* or -fgnu-extensions)");
}

static cc_ast_t *parse_primary(cc_parser_t *p) {
    switch (p->current.type) {
        case TOK_INT_LIT: case TOK_LONG_LIT:
        case TOK_UINT_LIT: case TOK_ULONG_LIT:
        case TOK_LLONG_LIT: case TOK_ULLONG_LIT: {
            cc_ast_t *n = cc_ast_alloc(AST_INT_LIT);
            n->tok = p->current;
            n->val.int_val = p->current.val.int_val;
            if (p->current.type == TOK_LLONG_LIT)
                n->type = cc_type_llong();
            else if (p->current.type == TOK_ULLONG_LIT)
                n->type = cc_type_ullong();
            else if (p->current.type == TOK_LONG_LIT)
                n->type = cc_type_long();
            else if (p->current.type == TOK_ULONG_LIT)
                n->type = cc_type_ulong();
            else if (p->current.type == TOK_UINT_LIT)
                n->type = cc_type_uint();
            else
                n->type = cc_type_int();
            parser_advance(p);
            return n;
        }
        case TOK_FLOAT_LIT: case TOK_DOUBLE_LIT: {
            cc_ast_t *n = cc_ast_alloc(AST_FLOAT_LIT);
            n->tok = p->current;
            n->val.float_val = p->current.val.float_val;
            n->type = cc_type_double();
            parser_advance(p);
            return n;
        }
        case TOK_CHAR_LIT: {
            cc_ast_t *n = cc_ast_alloc(AST_CHAR_LIT);
            n->tok = p->current;
            n->val.char_val = p->current.val.char_val;
            n->type = cc_type_int();  /* char constants are int in C */
            parser_advance(p);
            return n;
        }
        case TOK_STRING_LIT: {
            cc_ast_t *n = cc_ast_alloc(AST_STRING_LIT);
            n->tok = p->current;
            const char *data = p->current.val.str.data;
            int len = p->current.val.str.length;
            bool pascal = p->current.val.str.pascal;
            parser_advance(p);
            /* Concatenate adjacent string literals (C89 6.1.4) */
            if (p->current.type == TOK_STRING_LIT) {
                int cap = len + 64;
                char *buf = malloc(cap);
                if (!buf) return NULL;
                memcpy(buf, data, len);
                free((void *)data);
                while (p->current.type == TOK_STRING_LIT) {
                    const char *nd = p->current.val.str.data;
                    int nl = p->current.val.str.length;
                    if (len + nl >= cap) { cap = (len + nl) * 2; char *_t = realloc(buf, cap); if (!_t) { free(buf); return NULL; } buf = _t; }
                    memcpy(buf + len, nd, nl);
                    len += nl;
                    free((void *)nd);
                    parser_advance(p);
                }
                buf[len] = '\0';
                data = buf;
                /* A p-string's length byte counts the whole concatenation (ORCA/C
                 * MergeStrings).  A later literal's own `\p` is no marker there: its
                 * length byte stays as data, as ORCA/C leaves it. */
                if (pascal) {
                    if (len - 1 > 255) {
                        char msg[128];
                        snprintf(msg, sizeof(msg), "Pascal string of %d bytes: the length "
                                 "byte holds at most 255", len - 1);
                        parser_error(p, msg);
                    } else {
                        buf[0] = (char)(len - 1);
                    }
                }
            }
            n->val.str_val = data;
            n->str_len = len;
            n->str_pascal = pascal;
            n->type = cc_type_pointer(cc_type_char());
            return n;
        }
        case TOK_IDENT: {
            /* C99: __func__ predefined identifier */
            char *id_text = cc_token_text(&p->current);
            /* Ledger CC-70: the argument-slot builtins <stdarg.h> uses.  An
             * argument occupies a word-aligned slot of its size, and a
             * floating one the ten bytes of the extended it is pushed as. */
            if (strcmp(id_text, "__builtin_va_slot") == 0 ||
                strcmp(id_text, "__builtin_va_arg") == 0) {
                bool is_arg = id_text[13] == 'a';   /* __builtin_va_[a]rg */
                free(id_text);
                cc_token_t kw = p->current;
                parser_advance(p);
                parser_expect(p, TOK_LPAREN, "expected '(' after va builtin");
                cc_ast_t *ap = NULL;
                if (is_arg) {
                    ap = parse_assignment_expr(p);
                    parser_expect(p, TOK_COMMA, "expected ',' in __builtin_va_arg");
                }
                cc_type_t *t = NULL;
                if (is_type_start_token(p)) {
                    t = parse_type_specifier(p, NULL);
                    if (t) t = parse_declarator(p, t, NULL);
                } else if (!is_arg) {
                    cc_ast_t *e = parse_assignment_expr(p);
                    t = e ? cc_typeof_expr(e) : NULL;
                } else {
                    parser_error(p, "expected a type in __builtin_va_arg");
                }
                parser_expect(p, TOK_RPAREN, "expected ')'");
                if (is_arg) {
                    cc_ast_t *n = ast_at(AST_VA_ARG, &kw);
                    n->left = ap;
                    n->type = t ? t : cc_type_int();
                    return n;
                }
                cc_ast_t *n = ast_at(AST_INT_LIT, &kw);
                n->type = cc_type_int();
                n->val.int_val = cc_va_slot_size(t);
                return n;
            }
            if (p->std >= CC_STD_C99 && strcmp(id_text, "__func__") == 0) {
                free(id_text);
                cc_ast_t *n = cc_ast_alloc(AST_STRING_LIT);
                n->tok = p->current;
                n->val.str_val = strdup(p->current_func ? p->current_func : "");
                n->str_len = (int)strlen(n->val.str_val);
                n->type = cc_type_pointer(cc_type_char());
                parser_advance(p);
                return n;
            }
            cc_ast_t *n = cc_ast_alloc(AST_IDENT);
            n->tok = p->current;
            n->name = id_text;
            n->sym = cc_symtab_lookup(p->symtab, n->name);
            if (n->sym) {
                n->type = n->sym->type;
            } else if (parser_peek(p).type != TOK_LPAREN) {
                /* Only a call declares a function implicitly (C89 6.3.2.2);
                 * any other undeclared name is an error in every standard.
                 * It was reported as an implicit function -- and in C89 mode
                 * not at all, compiled as an int (CC-17). */
                char msg[256];
                snprintf(msg, sizeof(msg), "use of undeclared identifier '%s'", n->name);
                parser_error(p, msg);
                n->type = cc_type_int();
            } else if (p->std >= CC_STD_C99) {
                char msg[256];
                snprintf(msg, sizeof(msg), "implicit declaration of function '%s'", n->name);
                parser_error(p, msg);
                n->type = cc_type_int();
            } else {
                n->type = cc_type_int();  /* C89: implicit `extern int f()` */
            }
            parser_advance(p);
            return n;
        }
        case TOK_LPAREN: {
            if (++p->expr_depth > 256) {
                parser_error(p, "expression nesting too deep");
                return cc_ast_alloc(AST_INT_LIT);
            }
            parser_advance(p);
            cc_ast_t *expr = parse_expression(p);
            parser_expect(p, TOK_RPAREN, "expected ')'");
            p->expr_depth--;
            return expr;
        }
        case TOK_SIZEOF: {
            cc_token_t kw = p->current;
            parser_advance(p);
            cc_ast_t *n;
            if (parser_match(p, TOK_LPAREN)) {
                if (is_type_specifier(type_keyword(p, &p->current))) {
                    n = ast_at(AST_SIZEOF_TYPE, &kw);
                    n->type = cc_type_int();
                    cc_type_t *t = parse_type_specifier(p, NULL);
                    t = parse_declarator(p, t, NULL);
                    n->val.int_val = t ? cc_type_sizeof(t) : 0;
                    warn_sizeof_void(p, t);
                } else {
                    n = ast_at(AST_SIZEOF_EXPR, &kw);
                    n->left = parse_expression(p);
                    n->type = cc_type_int();
                    warn_sizeof_void(p, n->left ? cc_typeof_expr(n->left) : NULL);
                }
                parser_expect(p, TOK_RPAREN, "expected ')'");
            } else {
                n = ast_at(AST_SIZEOF_EXPR, &kw);
                n->left = parse_unary(p);
                n->type = cc_type_int();
                warn_sizeof_void(p, n->left ? cc_typeof_expr(n->left) : NULL);
            }
            return n;
        }
        case TOK_NULLPTR: {
            /* C23: nullptr — null pointer constant */
            parser_advance(p);
            cc_ast_t *n = cc_ast_alloc(AST_INT_LIT);
            n->val.int_val = 0;
            n->type = cc_type_pointer(cc_type_void());
            return n;
        }
        case TOK_ALIGNOF: {
            /* C11 _Alignof(type), GNU __alignof__(type or expr): the alignment
             * GSnux gives an object of that type (cc_type_alignof: explicit,
             * else natural capped at 4).  It returned 1 for everything, so
             * Linux's ALIGN(x, __alignof__(T)) never aligned (GSnux R0 (5)). */
            parser_advance(p);
            cc_ast_t *n = cc_ast_alloc(AST_INT_LIT);
            n->type = cc_type_int();
            parser_expect(p, TOK_LPAREN, "expected '(' after _Alignof");
            cc_type_t *t = NULL;
            if (is_type_start_token(p)) {
                t = parse_type_specifier(p, NULL);
                if (t) t = parse_declarator(p, t, NULL);
            } else {
                cc_ast_t *e = parse_expression(p);
                t = e ? cc_typeof_expr(e) : NULL;
            }
            parser_expect(p, TOK_RPAREN, "expected ')'");
            n->val.int_val = cc_type_alignof(t);
            return n;
        }
        case TOK_GENERIC: {
            /* C11: _Generic(expr, type1: expr1, type2: expr2, default: expr_d) */
            parser_advance(p);
            parser_expect(p, TOK_LPAREN, "expected '(' after _Generic");
            cc_ast_t *ctrl = parse_assignment_expr(p);
            cc_type_t *ctrl_type = ctrl ? ctrl->type : cc_type_int();
            parser_expect(p, TOK_COMMA, "expected ',' after controlling expression");

            cc_ast_t *result = NULL;
            cc_ast_t *default_expr = NULL;
            while (!parser_check(p, TOK_RPAREN) && !parser_check(p, TOK_EOF)) {
                if (parser_match(p, TOK_DEFAULT)) {
                    /* default: expr */
                    parser_expect(p, TOK_COLON, "expected ':' after 'default'");
                    default_expr = parse_assignment_expr(p);
                } else {
                    /* type: expr */
                    cc_type_t *assoc_type = parse_type_specifier(p, NULL);
                    if (assoc_type) assoc_type = parse_declarator(p, assoc_type, NULL);
                    parser_expect(p, TOK_COLON, "expected ':' after type");
                    cc_ast_t *assoc_expr = parse_assignment_expr(p);
                    /* Match: check if controlling type matches this association */
                    if (!result && assoc_type && ctrl_type &&
                        cc_type_equal(ctrl_type, assoc_type)) {
                        result = assoc_expr;
                    }
                }
                if (!parser_check(p, TOK_RPAREN)) {
                    parser_expect(p, TOK_COMMA, "expected ',' or ')'");
                }
            }
            parser_expect(p, TOK_RPAREN, "expected ')'");
            if (!result) result = default_expr;
            if (!result) {
                parser_error(p, "no matching type in _Generic");
                result = cc_ast_alloc(AST_INT_LIT);
                result->type = cc_type_int();
            }
            return result;
        }
        default:
            parser_error(p, "expected expression");
            return cc_ast_alloc(AST_INT_LIT);
    }
}

static cc_ast_t *parse_postfix_ops(cc_parser_t *p, cc_ast_t *expr);

static cc_ast_t *parse_postfix(cc_parser_t *p) {
    return parse_postfix_ops(p, parse_primary(p));
}

/* The postfix operators applied to EXPR: [ ], ( ), ., ->, ++, --.  Split out
 * so a compound literal, itself a postfix expression (C99 6.5.2), takes them
 * too (ledger CC-74). */
static cc_ast_t *parse_postfix_ops(cc_parser_t *p, cc_ast_t *expr) {
    for (;;) {
        if (parser_match(p, TOK_LBRACKET)) {
            cc_ast_t *idx = ast_at(AST_SUBSCRIPT, &p->previous);
            idx->left = expr;
            idx->right = parse_expression(p);
            parser_expect(p, TOK_RBRACKET, "expected ']'");
            expr = idx;
        } else if (parser_match(p, TOK_LPAREN)) {
            /* Function call */
            cc_ast_t *call = ast_at(AST_CALL, &p->previous);
            call->left = expr;
            call->children = NULL;
            call->child_count = 0;

            if (!parser_check(p, TOK_RPAREN)) {
                /* Collect arguments */
                cc_ast_t *args[CC_MAX_PARAMS];
                int argc = 0;
                do {
                    if (argc < CC_MAX_PARAMS) {
                        args[argc++] = parse_assignment_expr(p);
                    }
                } while (parser_match(p, TOK_COMMA));

                call->children = malloc(argc * sizeof(cc_ast_t*));
                if (!call->children) return NULL;
                memcpy(call->children, args, argc * sizeof(cc_ast_t*));
                call->child_count = argc;
            }
            parser_expect(p, TOK_RPAREN, "expected ')'");
            expr = call;
        } else if (parser_match(p, TOK_DOT)) {
            cc_ast_t *mem = ast_at(AST_MEMBER, &p->previous);
            mem->left = expr;
            mem->name = cc_token_text(&p->current);
            parser_expect(p, TOK_IDENT, "expected member name");
            /* Resolve member type from struct/union definition */
            if (expr->type && (expr->type->kind == TYPE_STRUCT ||
                               expr->type->kind == TYPE_UNION)) {
                cc_member_t *m = cc_type_find_member(expr->type, mem->name);
                if (m) mem->type = cc_member_value_type(m);
            }
            expr = mem;
        } else if (parser_match(p, TOK_ARROW)) {
            cc_ast_t *mem = ast_at(AST_ARROW, &p->previous);
            mem->left = expr;
            mem->name = cc_token_text(&p->current);
            parser_expect(p, TOK_IDENT, "expected member name");
            /* Resolve member type: arrow dereferences pointer to struct/union */
            if (expr->type && expr->type->kind == TYPE_POINTER &&
                expr->type->base &&
                (expr->type->base->kind == TYPE_STRUCT ||
                 expr->type->base->kind == TYPE_UNION)) {
                cc_member_t *m = cc_type_find_member(expr->type->base, mem->name);
                if (m) mem->type = cc_member_value_type(m);
            }
            expr = mem;
        } else if (parser_match(p, TOK_PLUS_PLUS)) {
            cc_ast_t *inc = ast_at(AST_POST_INC, &p->previous);
            inc->left = expr;
            expr = inc;
        } else if (parser_match(p, TOK_MINUS_MINUS)) {
            cc_ast_t *dec = ast_at(AST_POST_DEC, &p->previous);
            dec->left = expr;
            expr = dec;
        } else {
            break;
        }
    }
    return expr;
}

static cc_ast_t *parse_unary(cc_parser_t *p) {
    switch (p->current.type) {
        case TOK_PLUS_PLUS: {
            parser_advance(p);
            cc_ast_t *n = ast_at(AST_PRE_INC, &p->previous);
            n->left = parse_unary(p);
            return n;
        }
        case TOK_MINUS_MINUS: {
            parser_advance(p);
            cc_ast_t *n = ast_at(AST_PRE_DEC, &p->previous);
            n->left = parse_unary(p);
            return n;
        }
        case TOK_AMP: {
            parser_advance(p);
            cc_ast_t *n = ast_at(AST_ADDR_OF, &p->previous);
            n->left = parse_cast(p);
            return n;
        }
        case TOK_STAR: {
            parser_advance(p);
            cc_ast_t *n = ast_at(AST_DEREF, &p->previous);
            n->left = parse_cast(p);
            return n;
        }
        case TOK_MINUS: case TOK_PLUS: case TOK_TILDE: case TOK_BANG: {
            cc_token_type_t op = p->current.type;
            parser_advance(p);
            cc_ast_t *n = ast_at(AST_UNARY, &p->previous);
            n->op = op;
            n->left = parse_cast(p);
            return n;
        }
        default:
            return parse_postfix(p);
    }
}

static bool is_type_start_token(cc_parser_t *p) {
    /* Check if current token starts a type name (for cast detection) */
    if (is_type_specifier(type_keyword(p, &p->current))) return true;
    /* Also check for typedef names */
    if (p->current.type == TOK_IDENT) {
        char *name = cc_token_text(&p->current);
        cc_symbol_t *sym = cc_symtab_lookup(p->symtab, name);
        free(name);
        if (sym && sym->kind == SYM_TYPEDEF) return true;
    }
    return false;
}

static cc_ast_t *parse_cast(cc_parser_t *p) {
    /* (type-name) cast-expression */
    if (p->current.type == TOK_LPAREN) {
        /* Peek: is the token after '(' a type specifier? */
        cc_token_t next = parser_peek(p);
        bool looks_like_cast = is_type_specifier(type_keyword(p, &next));
        if (!looks_like_cast && next.type == TOK_IDENT) {
            /* Could be a typedef name — check symbol table */
            char name_buf[256];
            int len = next.length < 255 ? next.length : 255;
            memcpy(name_buf, next.start, len);
            name_buf[len] = '\0';
            cc_symbol_t *sym = cc_symtab_lookup(p->symtab, name_buf);
            if (sym && sym->kind == SYM_TYPEDEF) looks_like_cast = true;
        }
        if (looks_like_cast) {
            cc_token_t open = p->current;
            parser_advance(p);  /* consume '(' */
            cc_type_t *cast_type = parse_type_specifier(p, NULL);
            if (cast_type) {
                cast_type = parse_declarator(p, cast_type, NULL);
            }
            parser_expect(p, TOK_RPAREN, "expected ')' after cast type");
            /* C99: compound literal (type){init} */
            if (p->current.type == TOK_LBRACE) {
                cc_ast_t *n = ast_at(AST_COMPOUND_LIT, &open);
                n->left = parse_initializer(p);
                /* Ledger CC-72: `(int[]){1, 2, 3}` takes its size from its
                 * initializer, as a declaration does (C99 6.5.2.5p4); it had
                 * size 0, a frame slot shared with the next local. */
                n->type = complete_array_from_init(cast_type, n->left);
                return parse_postfix_ops(p, n);     /* CC-74: (T){...}[i], .m, ->m */
            }
            cc_ast_t *operand = parse_cast(p);  /* Recursive: (int)(char)x */
            cc_ast_t *n = ast_at(AST_CAST, &open);
            n->type = cast_type;
            n->left = operand;
            return n;
        }
    }
    return parse_unary(p);
}

/* Binary operator helpers */
#define DEFINE_BINARY_PARSER(name, child, ...) \
    static cc_ast_t *name(cc_parser_t *p) { \
        cc_ast_t *left = child(p); \
        cc_token_type_t ops[] = { __VA_ARGS__, TOK_EOF }; \
        for (;;) { \
            bool found = false; \
            for (int i = 0; ops[i] != TOK_EOF; i++) { \
                if (parser_match(p, ops[i])) { \
                    cc_ast_t *bin = ast_at(AST_BINARY, &p->previous); \
                    bin->op = p->previous.type; \
                    bin->left = left; \
                    bin->right = child(p); \
                    left = bin; \
                    found = true; \
                    break; \
                } \
            } \
            if (!found) break; \
        } \
        return left; \
    }

DEFINE_BINARY_PARSER(parse_multiplicative, parse_cast, TOK_STAR, TOK_SLASH, TOK_PERCENT)
DEFINE_BINARY_PARSER(parse_additive, parse_multiplicative, TOK_PLUS, TOK_MINUS)
DEFINE_BINARY_PARSER(parse_shift, parse_additive, TOK_LSHIFT, TOK_RSHIFT)
DEFINE_BINARY_PARSER(parse_relational, parse_shift, TOK_LT, TOK_GT, TOK_LT_EQ, TOK_GT_EQ)
DEFINE_BINARY_PARSER(parse_equality, parse_relational, TOK_EQ_EQ, TOK_BANG_EQ)
DEFINE_BINARY_PARSER(parse_bitand, parse_equality, TOK_AMP)
DEFINE_BINARY_PARSER(parse_bitxor, parse_bitand, TOK_CARET)
DEFINE_BINARY_PARSER(parse_bitor, parse_bitxor, TOK_PIPE)
DEFINE_BINARY_PARSER(parse_logand, parse_bitor, TOK_AND_AND)
DEFINE_BINARY_PARSER(parse_logor, parse_logand, TOK_OR_OR)

static cc_ast_t *parse_conditional(cc_parser_t *p) {
    cc_ast_t *expr = parse_logor(p);
    if (parser_match(p, TOK_QUESTION)) {
        cc_ast_t *tern = ast_at(AST_TERNARY, &p->previous);
        tern->cond = expr;
        tern->left = parse_expression(p);
        parser_expect(p, TOK_COLON, "expected ':'");
        tern->right = parse_conditional(p);
        return tern;
    }
    return expr;
}

static cc_ast_t *parse_assignment_expr(cc_parser_t *p) {
    cc_ast_t *left = parse_conditional(p);

    switch (p->current.type) {
        case TOK_ASSIGN: {
            parser_advance(p);
            cc_ast_t *n = ast_at(AST_ASSIGN, &p->previous);
            n->left = left;
            n->right = parse_assignment_expr(p);
            return n;
        }
        case TOK_PLUS_EQ: case TOK_MINUS_EQ: case TOK_STAR_EQ:
        case TOK_SLASH_EQ: case TOK_PERCENT_EQ: case TOK_AMP_EQ:
        case TOK_PIPE_EQ: case TOK_CARET_EQ:
        case TOK_LSHIFT_EQ: case TOK_RSHIFT_EQ: {
            cc_token_type_t op = p->current.type;
            parser_advance(p);
            cc_ast_t *n = ast_at(AST_COMPOUND_ASSIGN, &p->previous);
            n->op = op;
            n->left = left;
            n->right = parse_assignment_expr(p);
            return n;
        }
        default:
            return left;
    }
}

static cc_ast_t *parse_expression(cc_parser_t *p) {
    cc_ast_t *expr = parse_assignment_expr(p);
    while (parser_match(p, TOK_COMMA)) {
        cc_ast_t *comma = ast_at(AST_COMMA, &p->previous);
        comma->left = expr;
        comma->right = parse_assignment_expr(p);
        expr = comma;
    }
    return expr;
}

/*===========================================================================
 * Statement Parsing
 *===========================================================================*/

static cc_ast_t *parse_compound_stmt(cc_parser_t *p) {
    cc_ast_t *block = cc_ast_alloc(AST_COMPOUND);
    cc_symtab_push_scope(p->symtab);

    cc_ast_t *head = NULL, *tail = NULL;
    while (!parser_check(p, TOK_RBRACE) && !parser_check(p, TOK_EOF)) {
        int before_count = p->advance_count;
        cc_ast_t *stmt;
        /* A typedef name followed by `:` is a label: labels have their own
         * name space (C 6.2.3), and no declaration starts `T :` (CC-47). */
        if (is_type_start_token(p) &&
            !(p->current.type == TOK_IDENT && parser_peek(p).type == TOK_COLON)) {
            stmt = parse_declaration(p);
        } else {
            stmt = parse_statement(p);
        }
        /* If parsing didn't advance the token, force an advance to prevent
         * infinite loops on unrecoverable syntax errors */
        if (p->advance_count == before_count && p->current.type != TOK_EOF) {
            parser_advance(p);
        }
        if (stmt) {
            if (!head) head = stmt;
            else tail->next = stmt;
            /* Advance tail to end of chain (handles multi-declarations
             * where parse_declaration returns a->b->c via ->next) */
            tail = stmt;
            while (tail->next) tail = tail->next;
        }
    }
    if (parser_check(p, TOK_RBRACE)) {
        block->debug_file = p->current.file;    /* a header-defined function's */
        block->debug_end_line = p->current.line;
    }
    parser_expect(p, TOK_RBRACE, "expected '}'");

    /* Convert linked list to children array */
    int count = 0;
    for (cc_ast_t *s = head; s; s = s->next) count++;
    if (count > 0) {
        block->children = malloc(count * sizeof(cc_ast_t*));
        if (!block->children) return NULL;
        block->child_count = count;
        cc_ast_t *s = head;
        for (int i = 0; i < count; i++, s = s->next) {
            block->children[i] = s;
        }
    }

    cc_symtab_pop_scope(p->symtab);
    return block;
}

/* LOOPA-10: a loop emits its for-cond/step and do-while condition away from
 * the statement's first token (after the body, or on a later header line), so
 * the expression carries its own location for -g.  Only the debug_* fields are
 * written; tok, which drives default PC_LNM output, is untouched. */
static void set_debug_location(cc_ast_t *node, const char *file, int line) {
    if (node && line > 0) { node->debug_file = file; node->debug_line = line; }
}

static cc_ast_t *parse_statement_impl(cc_parser_t *p);
static cc_ast_t *parse_statement(cc_parser_t *p) {
    const char *file=p->current.file;
    int line=p->current.line;
    cc_ast_t *node=parse_statement_impl(p);
    if(node){node->debug_file=file;node->debug_line=line;}
    return node;
}

/* ORCA/C asm { ... } (blocker register A4e).  Called with `asm` current and `{` peeked: the
 * raw text up to the closing brace is the mini-assembler's, not C tokens.  The operand
 * identifiers that name C objects are recorded (as AST_IDENT children carrying their byte
 * offset in the text) so sema can substitute each one's assembly label: a file-scope static is
 * `name~tag` in the output.  Labels (`name:`), mnemonics, the registers a/x/y/s and branch
 * targets are not C names. */
static bool asm_branch_mnemonic(const char *m, size_t n) {
    static const char *const b[] = {"bcc","bcs","beq","bmi","bne","bpl","bra","brl","bvc","bvs","per"};
    if (n != 3) return false;
    for (size_t i = 0; i < sizeof(b) / sizeof(b[0]); i++)
        if (strncasecmp(m, b[i], 3) == 0) return true;
    return false;
}

static cc_ast_t *parse_asm_block(cc_parser_t *p) {
    cc_ast_t *n = cc_ast_alloc(AST_ASM);
    if (!n) return NULL;
    n->tok = p->current;
    p->has_pp_peek = false;                       /* drop the peeked `{` */
    char *text = p->pp ? cc_preproc_capture_asm_block(p->pp) : cc_scanner_capture_asm_block(p->scanner);
    if (!text) {
        parser_error(p, "asm block: no closing '}'");
        return n;
    }
    n->val.str_val = text;
    int cap = 8;
    n->children = malloc((size_t)cap * sizeof(cc_ast_t *));
    const char *t = text;
    while (*t && n->children) {
        const char *eol = strchr(t, '\n');
        const char *end = eol ? eol : t + strlen(t);
        const char *q = t;
        while (q < end && (*q == ' ' || *q == '\t')) q++;
        /* optional labels `name:` */
        for (;;) {
            const char *r = q;
            while (r < end && (isalnum((unsigned char)*r) || *r == '_')) r++;
            const char *c2 = r;
            while (c2 < end && (*c2 == ' ' || *c2 == '\t')) c2++;
            if (r > q && c2 < end && *c2 == ':') {
                q = c2 + 1;
                while (q < end && (*q == ' ' || *q == '\t')) q++;
            } else break;
        }
        const char *m = q;
        while (q < end && (isalnum((unsigned char)*q) || *q == '_')) q++;
        bool branch = asm_branch_mnemonic(m, (size_t)(q - m));
        while (q < end && (*q == ' ' || *q == '\t')) q++;
        const char *os = q;                               /* start of the operand */
        while (!branch && q < end) {
            if (isdigit((unsigned char)*q)) {            /* number: 0x1F, 12, 4L ... */
                while (q < end && isalnum((unsigned char)*q)) q++;
            } else if (isalpha((unsigned char)*q) || *q == '_') {
                const char *b = q;
                while (q < end && (isalnum((unsigned char)*q) || *q == '_')) q++;
                size_t len = (size_t)(q - b);
                /* A register only where the mini-assembler takes one: `a` as the whole operand,
                 * x/y/s after a comma.  `ldx #S` names a C object called S. */
                const char *pb = b;
                while (pb > m && (pb[-1] == ' ' || pb[-1] == '\t')) pb--;
                const char *pe = q;
                while (pe < end && (*pe == ' ' || *pe == '\t')) pe++;
                bool reg = len == 1 && ((pb > m && pb[-1] == ',' && strchr("xXyYsS", *b) != NULL) ||
                                        ((*b == 'a' || *b == 'A') && b == os && pe == end));
                if (!reg && len < 128) {
                    char name[128];
                    memcpy(name, b, len); name[len] = '\0';
                    cc_symbol_t *sym = cc_symtab_lookup(p->symtab, name);
                    if (sym && (sym->kind == SYM_VARIABLE || sym->kind == SYM_FUNCTION)) {
                        cc_ast_t *id = cc_ast_alloc(AST_IDENT);
                        if (!id) break;
                        id->name = strdup(name);
                        id->sym = sym;
                        id->tok = n->tok;
                        id->val.int_val = (int64_t)(b - text);
                        id->str_len = (int)len;
                        if (n->child_count == cap) {
                            cap *= 2;
                            cc_ast_t **nc = realloc(n->children, (size_t)cap * sizeof(cc_ast_t *));
                            if (!nc) break;
                            n->children = nc;
                        }
                        n->children[n->child_count++] = id;
                    }
                }
            } else q++;
        }
        t = eol ? eol + 1 : end;
    }
    parser_advance(p);                            /* the token after the `}` */
    return n;
}

static cc_ast_t *parse_statement_impl(cc_parser_t *p) {
    if (p->current.type == TOK_IDENT && p->current.length == 3 && p->current.start &&
        memcmp(p->current.start, "asm", 3) == 0 && parser_peek(p).type == TOK_LBRACE) {
        cc_symbol_t *asym = cc_symtab_lookup(p->symtab, "asm");
        if (!asym) return parse_asm_block(p);
    }
    switch (p->current.type) {
        case TOK_LBRACE:
            parser_advance(p);
            return parse_compound_stmt(p);

        case TOK_IF: {
            parser_advance(p);
            cc_ast_t *n = cc_ast_alloc(AST_IF);
            parser_expect(p, TOK_LPAREN, "expected '('");
            n->cond = parse_expression(p);
            parser_expect(p, TOK_RPAREN, "expected ')'");
            n->left = parse_statement(p);
            if (parser_match(p, TOK_ELSE)) {
                n->right = parse_statement(p);
            }
            return n;
        }

        case TOK_WHILE: {
            parser_advance(p);
            cc_ast_t *n = cc_ast_alloc(AST_WHILE);
            bool prev_loop = p->in_loop;
            p->in_loop = true;
            parser_expect(p, TOK_LPAREN, "expected '('");
            n->cond = parse_expression(p);
            parser_expect(p, TOK_RPAREN, "expected ')'");
            n->body = parse_statement(p);
            p->in_loop = prev_loop;
            return n;
        }

        case TOK_DO: {
            parser_advance(p);
            cc_ast_t *n = cc_ast_alloc(AST_DO_WHILE);
            bool prev_loop = p->in_loop;
            p->in_loop = true;
            n->body = parse_statement(p);
            const char *while_file = p->current.file;
            int while_line = p->current.line;
            parser_expect(p, TOK_WHILE, "expected 'while'");
            parser_expect(p, TOK_LPAREN, "expected '('");
            n->cond = parse_expression(p);
            set_debug_location(n->cond, while_file, while_line);
            parser_expect(p, TOK_RPAREN, "expected ')'");
            parser_expect(p, TOK_SEMICOLON, "expected ';'");
            p->in_loop = prev_loop;
            return n;
        }

        case TOK_FOR: {
            parser_advance(p);
            cc_ast_t *n = cc_ast_alloc(AST_FOR);
            bool prev_loop = p->in_loop;
            p->in_loop = true;
            bool for_decl = false;
            parser_expect(p, TOK_LPAREN, "expected '('");
            /* C99: for-loop init declarations */
            if (p->std >= CC_STD_C99 && is_type_start_token(p)) {
                cc_symtab_push_scope(p->symtab);
                for_decl = true;
                n->init = parse_declaration(p);
                /* parse_declaration already consumed the semicolon */
            } else {
                if (!parser_check(p, TOK_SEMICOLON)) {
                    const char *f = p->current.file; int l = p->current.line;
                    n->init = parse_expression(p);
                    set_debug_location(n->init, f, l);
                }
                parser_expect(p, TOK_SEMICOLON, "expected ';'");
            }
            if (!parser_check(p, TOK_SEMICOLON)) {
                const char *f = p->current.file; int l = p->current.line;
                n->cond = parse_expression(p);
                set_debug_location(n->cond, f, l);
            }
            parser_expect(p, TOK_SEMICOLON, "expected ';'");
            if (!parser_check(p, TOK_RPAREN)) {
                const char *f = p->current.file; int l = p->current.line;
                n->step = parse_expression(p);
                set_debug_location(n->step, f, l);
            }
            parser_expect(p, TOK_RPAREN, "expected ')'");
            n->body = parse_statement(p);
            if (for_decl) cc_symtab_pop_scope(p->symtab);
            p->in_loop = prev_loop;
            return n;
        }

        case TOK_SWITCH: {
            parser_advance(p);
            cc_ast_t *n = cc_ast_alloc(AST_SWITCH);
            bool prev_switch = p->in_switch;
            p->in_switch = true;
            parser_expect(p, TOK_LPAREN, "expected '('");
            n->cond = parse_expression(p);
            parser_expect(p, TOK_RPAREN, "expected ')'");
            n->body = parse_statement(p);
            p->in_switch = prev_switch;
            return n;
        }

        case TOK_CASE: {
            parser_advance(p);
            cc_ast_t *n = cc_ast_alloc(AST_CASE);
            /* an integer constant expression (CC-17: a non-constant compiled as 0) */
            n->left = parse_conditional(p);
            if (n->left && !cc_is_int_const_expr(n->left))
                parser_error(p, "case label is not an integer constant expression");
            parser_expect(p, TOK_COLON, "expected ':'");
            n->right = parse_statement(p);
            return n;
        }

        case TOK_DEFAULT: {
            parser_advance(p);
            cc_ast_t *n = cc_ast_alloc(AST_DEFAULT);
            parser_expect(p, TOK_COLON, "expected ':'");
            n->left = parse_statement(p);
            return n;
        }

        case TOK_RETURN: {
            parser_advance(p);
            cc_ast_t *n = cc_ast_alloc(AST_RETURN);
            if (!parser_check(p, TOK_SEMICOLON)) {
                n->left = parse_expression(p);
            }
            parser_expect(p, TOK_SEMICOLON, "expected ';'");
            return n;
        }

        case TOK_BREAK: {
            parser_advance(p);
            cc_ast_t *n = cc_ast_alloc(AST_BREAK);
            parser_expect(p, TOK_SEMICOLON, "expected ';'");
            return n;
        }

        case TOK_CONTINUE: {
            parser_advance(p);
            cc_ast_t *n = cc_ast_alloc(AST_CONTINUE);
            parser_expect(p, TOK_SEMICOLON, "expected ';'");
            return n;
        }

        case TOK_GOTO: {
            parser_advance(p);
            cc_ast_t *n = cc_ast_alloc(AST_GOTO);
            n->name = cc_token_text(&p->current);
            parser_expect(p, TOK_IDENT, "expected label name");
            parser_expect(p, TOK_SEMICOLON, "expected ';'");
            return n;
        }

        case TOK_STATIC_ASSERT: {
            /* _Static_assert(constant-expression, string-literal); -- C23 lets
             * the message go.  Only a bare literal was recognised as constant,
             * so `_Static_assert(1 - 1, "x")` and `_Static_assert(sizeof(T) == 4,
             * "x")` never fired, and a non-constant compiled silently (CC-17). */
            parser_advance(p);
            parser_expect(p, TOK_LPAREN, "expected '(' after _Static_assert");
            bool is_const;
            int32_t val = parse_int_constant(p, "static assertion", 1, &is_const);
            char *msg = NULL;
            if (parser_match(p, TOK_COMMA)) {
                if (p->current.type == TOK_STRING_LIT) {
                    /* Use the decoded string value, not the raw token with quotes */
                    msg = p->current.val.str.data
                        ? strdup(p->current.val.str.data) : NULL;
                    free((void *)p->current.val.str.data);  /* token owns it; msg is a copy */
                    p->current.val.str.data = NULL;
                    parser_advance(p);
                } else {
                    parser_error(p, "expected string literal in _Static_assert");
                }
            }
            parser_expect(p, TOK_RPAREN, "expected ')'");
            if (is_const && val == 0) {
                char err[512];
                snprintf(err, sizeof(err), "static assertion failed: %s",
                         msg ? msg : "(no message)");
                parser_error(p, err);
            }
            parser_expect(p, TOK_SEMICOLON, "expected ';'");
            free(msg);
            return cc_ast_alloc(AST_EXPR_STMT);  /* No runtime effect */
        }

        case TOK_SEMICOLON:
            parser_advance(p);
            return cc_ast_alloc(AST_EXPR_STMT);  /* Empty statement */

        default: {
            /* Check for label: */
            if (p->current.type == TOK_IDENT) {
                cc_token_t lookahead = parser_peek(p);
                if (lookahead.type == TOK_COLON) {
                    cc_ast_t *n = cc_ast_alloc(AST_LABEL);
                    n->name = cc_token_text(&p->current);
                    parser_advance(p);  /* ident */
                    parser_advance(p);  /* colon */
                    n->left = parse_statement(p);
                    return n;
                }
            }

            /* Expression statement */
            cc_ast_t *n = cc_ast_alloc(AST_EXPR_STMT);
            n->left = parse_expression(p);
            parser_expect(p, TOK_SEMICOLON, "expected ';'");
            return n;
        }
    }
}

/*===========================================================================
 * Initializer Parsing
 *===========================================================================*/

/* The `[` constant-expression `]` of an array designator, `[` consumed.  Any
 * integer constant expression, as ORCA/C's Expression(arrayExpression)
 * (Parser.pas): only a bare integer literal was read, so `[K]` for an enum
 * constant and `[N - 1]` were parse errors.  The index is checked against the
 * array in sema. */
static void parse_index_designator(cc_parser_t *p, cc_ast_t *desig) {
    desig->op = TOK_LBRACKET;
    desig->val.int_val = parse_int_constant(p, "array designator", 0, NULL);
    parser_expect(p, TOK_RBRACKET, "expected ']'");
}

/* An array of unknown size takes its size from its initializer (ISO C 6.7.9p22):
 * a string literal gives strlen + 1 characters; an initializer list gives one
 * more than the largest index it initializes, positional or designated.  Only
 * the string form was handled, so `static const char *names[] = {...}` and
 * every block-scope unsized array had size 0: never emitted, sizeof 0.  The
 * declaration gets a fresh array type, so a shared (typedef'd) unsized array
 * type is never completed in place. */
static cc_type_t *complete_array_from_init(cc_type_t *t, const cc_ast_t *init) {
    if (!t || t->kind != TYPE_ARRAY || t->array_size > 0 || !t->base || !init)
        return t;
    /* The shared walk (CC-14): one element per initializer counted
     * `struct { int a, b; } v[] = { 1, 2, 3, 4 }` as four elements, not two. */
    int n = cc_init_walk(init, t, NULL, NULL);
    if (n <= 0) return t;
    cc_type_t *c = cc_type_array(t->base, n);
    if (!c) return t;
    c->is_const = t->is_const;
    c->is_volatile = t->is_volatile;
    return c;
}

/* Parse an initializer: either a single expression or a brace-enclosed list */
static cc_ast_t *parse_initializer(cc_parser_t *p) {
    if (parser_match(p, TOK_LBRACE)) {
        cc_ast_t *list = cc_ast_alloc(AST_INIT_LIST);
        cc_ast_t **elems = NULL;
        int count = 0, cap = 0;

        if (!parser_check(p, TOK_RBRACE)) {
            do {
                if (count == cap) {
                    int ncap = cap ? cap * 2 : 16;
                    cc_ast_t **grown = realloc(elems, (size_t)ncap * sizeof(*elems));
                    if (!grown) { parser_error(p, "out of memory in initializer list"); break; }
                    elems = grown;
                    cap = ncap;
                }
                {
                    if (parser_check(p, TOK_DOT) || parser_check(p, TOK_LBRACKET)) {
                        /* A designation: one designator, `.m` or `[i]`, or a
                         * chain of them in any order -- `.a.b`, `.a[2]`, `[1].m`,
                         * `[0][2].m` -- then `= value`.  Each further designator is
                         * the value of the one before, in a synthetic one-element
                         * list marked desig_chain.  A chain that started with `[i]`
                         * was not followed at all, so `[0][2] = v` and `[1].m = v`
                         * were parse errors (CC-14). */
                        cc_ast_t *outer_desig = NULL, *tail = NULL;
                        while (parser_check(p, TOK_DOT) || parser_check(p, TOK_LBRACKET)) {
                            cc_ast_t *next;
                            parser_advance(p);
                            next = ast_at(AST_DESIG_INIT, &p->previous);
                            if (p->previous.type == TOK_DOT) {
                                next->op = TOK_DOT;
                                next->name = cc_token_text(&p->current);
                                parser_expect(p, TOK_IDENT, "expected field name after '.'");
                            } else {
                                parse_index_designator(p, next);
                            }
                            if (!outer_desig) {
                                outer_desig = next;
                            } else {
                                cc_ast_t *wrapper = cc_ast_alloc(AST_INIT_LIST);
                                wrapper->desig_chain = true;
                                wrapper->children = malloc(sizeof(cc_ast_t *));
                                wrapper->children[0] = next;
                                wrapper->child_count = 1;
                                tail->left = wrapper;
                            }
                            tail = next;
                        }
                        parser_expect(p, TOK_ASSIGN, "expected '=' after designator");
                        tail->left = parse_initializer(p);
                        elems[count++] = outer_desig;
                    } else {
                        elems[count++] = parse_initializer(p);  /* Recursive: nested {} */
                    }
                }
            } while (parser_match(p, TOK_COMMA) && !parser_check(p, TOK_RBRACE));
        }

        parser_expect(p, TOK_RBRACE, "expected '}'");
        if (count > 0) {
            list->children = elems;     /* the list owns the grown array */
        } else {
            free(elems);
        }
        list->child_count = count;
        return list;
    }
    return parse_assignment_expr(p);
}

/*===========================================================================
 * Declaration Parsing
 *===========================================================================*/

/* A declarator after a declaration's first: a function or an object,
 * whatever the first one was (C 6.7p1).  There were two copies of this, one
 * per kind of first declarator, and each knew half: after an object
 * `f(void)` became an object -- a zero-size data label `f` that froze the
 * symbol, so `JSL f` ran the data segment -- and after a function no
 * declarator could take an initializer, alignment or `__far` (CC-50). */
static cc_ast_t *parse_extra_declarator(cc_parser_t *p, cc_type_t *base_type,
                                        cc_storage_t storage, int spec_align,
                                        bool decl_is_far) {
    char *name = NULL;
    p->decl_align = 0;
    const char *file = p->current.file;
    int line = p->current.line;
    cc_token_t at = p->current;
    cc_type_t *type = parse_declarator(p, base_type, &name);
    check_decl_storage(p, storage, type, name, &at, false);

    if (type && cc_type_is_function(type)) {
        cc_ast_t *fn = cc_ast_alloc(AST_FUNC_DECL);
        fn->type = type;
        fn->name = name;
        fn->body = NULL;
        set_debug_location(fn, file, line);
        if (name) {
            cc_symbol_t *sym = cc_symtab_lookup(p->symtab, name);
            if (!sym || sym->kind != SYM_FUNCTION) {
                sym = cc_symtab_add(p->symtab, name, SYM_FUNCTION, type);
                if (sym) sym->is_defined = false;
            }
            if (sym && storage == STORAGE_STATIC) sym->storage = STORAGE_STATIC;
            fn->sym = sym;
        }
        return fn;
    }

    int align = spec_align > p->decl_align ? spec_align : p->decl_align;
    cc_ast_t *var = cc_ast_alloc(AST_VAR_DECL);
    var->type = type;
    var->name = name;
    set_debug_location(var, file, line);
    if (name) {
        cc_symbol_t *sym = cc_symtab_add(p->symtab, name, SYM_VARIABLE, type);
        if (sym) { sym->storage = storage; sym->is_far = decl_is_far; sym->align = align; }
        var->sym = sym;
    }
    if (parser_match(p, TOK_ASSIGN)) {
        var->init = parse_initializer(p);
        /* An unsized array takes its size from the initializer. */
        cc_type_t *completed = complete_array_from_init(type, var->init);
        if (completed != type) {
            var->type = completed;
            if (var->sym) var->sym->type = completed;
        }
    }
    return var;
}

static cc_ast_t *parse_declaration(cc_parser_t *p) {
    cc_storage_t storage;
    bool starts_with_attribute = (p->current.type == TOK_ATTRIBUTE);
    cc_type_t *base_type = parse_type_specifier(p, &storage);
    /* Attributes alone, then `;`: an attribute statement or declaration --
     * Linux's `fallthrough;` is `__attribute__((__fallthrough__));`.  An
     * empty statement. */
    if (!base_type && starts_with_attribute && parser_check(p, TOK_SEMICOLON)) {
        parser_advance(p);
        return cc_ast_alloc(AST_EXPR_STMT);
    }
    /* Capture the far qualifier NOW: nested parses (declarators, initializers)
     * may clobber p->pending_far. */
    bool decl_is_far = p->pending_far;
    /* Likewise _Alignas / aligned(N) in the specifiers (GSnux R0 (5)). */
    int spec_align = p->pending_align;
    if (decl_is_far) {
        /* __far is only meaningful on a global/extern.  A local/auto lives on
         * the stack (bank-0, DBR-relative) — reject it. */
        bool is_local = (cc_symtab_scope_depth(p->symtab) > 0) &&
                        (storage != STORAGE_EXTERN && storage != STORAGE_STATIC);
        if (is_local) {
            parser_error(p, "__far is only allowed on globals/externs, not locals");
            decl_is_far = false;
        }
    }
    if (!base_type) {
        /* Implicit int: bare identifier at file scope (K&R / ORCA/C compat) */
        if (p->current.type == TOK_IDENT) {
            base_type = cc_type_int();
        } else {
            parser_error(p, "expected type specifier");
            parser_sync(p);
            return NULL;
        }
    }

    /* Handle typedef — loop over comma-separated declarators so that
       "typedef unsigned char byte, Byte;" and "typedef int *foo, *bar;"
       (standard C89, routine in Apple's Types.h) register every name. */
    if (storage == STORAGE_TYPEDEF) {
        do {
            char *name = NULL;
            p->decl_align = 0;
            cc_type_t *dtype = parse_declarator(p, base_type, &name);
            int td_align = spec_align > p->decl_align ? spec_align : p->decl_align;
            if (dtype && td_align > cc_type_explicit_align(dtype)) {
                cc_type_t *aligned = cc_type_alloc();
                if (aligned) {
                    *aligned = *dtype;
                    aligned->align = td_align;
                    if (aligned->kind == TYPE_STRUCT || aligned->kind == TYPE_UNION)
                        cc_type_finish_record(aligned);
                    dtype = aligned;
                }
            }
            if (name) {
                cc_symtab_add(p->symtab, name, SYM_TYPEDEF, dtype);
                free(name);
            }
        } while (parser_match(p, TOK_COMMA));
        parser_expect(p, TOK_SEMICOLON, "expected ';'");
        return cc_ast_alloc(AST_TYPEDEF_DECL);
    }

    /* Declarator.  Its first token is the -g location of the declarator's
     * initializer code and, for a definition, of the function's prologue
     * (LOOPA-10: a VAR_DECL carried none, so `int y = g();` inherited the
     * previous statement's line). */
    char *name = NULL;
    p->decl_align = 0;
    const char *decl_file = p->current.file;
    int decl_line = p->current.line;
    cc_token_t decl_at = p->current;
    cc_type_t *full_type = parse_declarator(p, base_type, &name);
    int obj_align = spec_align > p->decl_align ? spec_align : p->decl_align;

    /* K&R function definition: type name(a, b) int a; char *b; { body }
     * After parsing the function type, if params are all implicit-int (K&R
     * identifier list), old-style parameter declarations appear before '{'. */
    if (full_type && cc_type_is_function(full_type) &&
        !parser_check(p, TOK_LBRACE) && !parser_check(p, TOK_SEMICOLON) &&
        is_type_start_token(p)) {
        /* Parse K&R parameter declarations */
        while (is_type_start_token(p) && !parser_check(p, TOK_EOF)) {
            cc_storage_t kr_sc;
            cc_token_t kr_at = p->current;
            cc_type_t *kr_base = parse_type_specifier(p, &kr_sc);
            if (!kr_base) break;
            do {
                char *kr_name = NULL;
                cc_type_t *kr_type = parse_declarator(p, kr_base, &kr_name);
                check_param_storage(p, kr_sc, &kr_at, kr_name);
                /* Update matching parameter in the function type */
                bool kr_matched = false;
                if (kr_name && full_type->param_names) {
                    for (int i = 0; i < full_type->param_count; i++) {
                        if (full_type->param_names[i] &&
                            strcmp(full_type->param_names[i], kr_name) == 0) {
                            full_type->params[i] = kr_type;
                            kr_matched = true;
                            break;
                        }
                    }
                }
                /* Ledger CC-kr-typedef: Logon's `BlinkControl(handle)
                 * CtlRecHndl handle;` -- the identifier list's `handle` is a
                 * typedef name, so it was parsed as an unnamed parameter of
                 * that type.  MPW IIGS C took it as the parameter's name, and
                 * the declaration list says so: name it and give it this type. */
                if (kr_name && !kr_matched && full_type->param_names &&
                    full_type->param_words) {
                    for (int i = 0; i < full_type->param_count; i++) {
                        if (!full_type->param_names[i] && full_type->param_words[i] &&
                            strcmp(full_type->param_words[i], kr_name) == 0) {
                            full_type->param_names[i] = kr_name;
                            full_type->params[i] = kr_type;
                            kr_name = NULL;   /* now owned by param_names */
                            break;
                        }
                    }
                }
                free(kr_name);
            } while (parser_match(p, TOK_COMMA));
            parser_expect(p, TOK_SEMICOLON, "expected ';'");
        }
    }

    check_decl_storage(p, storage, full_type, name, &decl_at,
                       full_type && cc_type_is_function(full_type) && parser_check(p, TOK_LBRACE));

    /* Function definition: type name(params) { body } */
    if (full_type && cc_type_is_function(full_type) && parser_check(p, TOK_LBRACE)) {
        cc_ast_t *func = cc_ast_alloc(AST_FUNC_DECL);
        func->type = full_type;
        func->name = name;
        set_debug_location(func, decl_file, decl_line);

        /* Add function to symbol table (check for existing prototype) */
        cc_symbol_t *sym = cc_symtab_lookup(p->symtab, name);
        if (sym && sym->kind == SYM_FUNCTION && !sym->is_defined) {
            sym->is_defined = true;
            sym->type = full_type;
        } else {
            sym = cc_symtab_add(p->symtab, name, SYM_FUNCTION, full_type);
            if (sym) sym->is_defined = true;
        }
        func->sym = sym;
        /* CC-08: record internal linkage; a static prototype keeps it. */
        if (sym && storage == STORAGE_STATIC) sym->storage = STORAGE_STATIC;

        /* Parse body */
        p->current_func = name;  /* Set for __func__ */
        parser_advance(p);  /* { */
        cc_symtab_push_scope(p->symtab);

        /* Add parameters to scope */
        if (full_type->params && full_type->param_names) {
            /* A C caller pushes right to left, so the first parameter is
             * nearest the frame; a `pascal` caller pushes left to right, so
             * the last one is (ORCA/C assigns displacements over the list in
             * the call's push order, Parser.pas 4040-4050).  Every parameter
             * takes its slot, named or not (ledger CG-09). */
            int n = full_type->param_count;
            bool pas = full_type->is_pascal;
            int poff = 0;
            for (int k = 0; k < n; k++) {
                int i = pas ? n - 1 - k : k;
                /* BUGFIX 2026-07-22 (R7): arguments are pushed in
                 * word-aligned stack slots (a char/short arg is widened
                 * to 16 bits by the caller), so a param occupies at least
                 * a word. This used to advance by the raw size (1 for a
                 * char), so the callee read every parameter after a
                 * sub-word one from the wrong (padding) byte. */
                int psz = full_type->params[i] ? full_type->params[i]->size : 2;
                /* Ledger CC-57: a float or double argument is pushed as a
                 * ten-byte SANE extended (ORCA/C passes every real that way)
                 * and the callee loads it as one, so its slot is ten bytes,
                 * not the 4 or 8 of its declared size.  Laid out by size, a
                 * parameter after it was read from inside the extended. */
                if (cc_type_is_floating(full_type->params[i])) psz = 10;
                if (psz < 2) psz = 2;
                else psz = (psz + 1) & ~1;   /* word-align */
                if (full_type->param_names[i]) {
                    cc_symbol_t *psym = cc_symtab_add(p->symtab,
                        full_type->param_names[i], SYM_VARIABLE, full_type->params[i]);
                    if (psym) {
                        psym->is_param = true;
                        psym->offset = poff;
                    }
                }
                poff += psz;
            }
        }

        func->body = parse_compound_stmt(p);
        cc_symtab_pop_scope(p->symtab);
        p->current_func = NULL;
        return func;
    }

    /* Function prototype: type name(params); — with possible trailing
       additional declarators, e.g. "FILE *fopen(), *fdopen();" from
       Apple's StdIO.h.  Each additional declarator may itself be a
       function or a variable. */
    if (full_type && cc_type_is_function(full_type)) {
        cc_ast_t *func = cc_ast_alloc(AST_FUNC_DECL);
        func->type = full_type;
        func->name = name;
        func->body = NULL;  /* prototype only */
        /* Opus 5.6 audit (v3.0.1): 'unsigned short(unsigned' has no
         * declarator name, and adding a NULL-named symbol crashed in strdup. */
        if (!name) {
            parser_error(p, "expected identifier in function declaration");
            parser_sync(p);
            return func;
        }
        cc_symbol_t *existing = cc_symtab_lookup(p->symtab, name);
        if (existing && existing->kind == SYM_FUNCTION) {
            func->sym = existing;
        } else {
            cc_symbol_t *sym = cc_symtab_add(p->symtab, name, SYM_FUNCTION, full_type);
            if (sym) sym->is_defined = false;
            func->sym = sym;
        }
        if (func->sym && storage == STORAGE_STATIC) func->sym->storage = STORAGE_STATIC;

        cc_ast_t *tail = func;
        while (parser_match(p, TOK_COMMA)) {
            tail->next = parse_extra_declarator(p, base_type, storage, spec_align, decl_is_far);
            while (tail->next) tail = tail->next;
        }

        parser_expect(p, TOK_SEMICOLON, "expected ';'");
        return func;
    }

    /* Variable declaration */
    cc_ast_t *decl = cc_ast_alloc(AST_VAR_DECL);
    decl->type = full_type;
    decl->name = name;
    set_debug_location(decl, decl_file, decl_line);

    /* Add to symbol table */
    if (name) {
        cc_symbol_t *sym = cc_symtab_add(p->symtab, name, SYM_VARIABLE, full_type);
        if (sym) { sym->storage = storage; sym->is_far = decl_is_far; sym->align = obj_align; }
        decl->sym = sym;
    }

    /* Initializer */
    if (parser_match(p, TOK_ASSIGN)) {
        decl->init = parse_initializer(p);
        /* An unsized array takes its size from the initializer. */
        cc_type_t *completed = complete_array_from_init(full_type, decl->init);
        if (completed != full_type) {
            full_type = completed;
            decl->type = completed;
            if (decl->sym) decl->sym->type = completed;
        }
    }

    /* Additional declarators: int a, b, c; */
    {
        cc_ast_t *tail = decl;
        while (parser_match(p, TOK_COMMA)) {
            tail->next = parse_extra_declarator(p, base_type, storage, spec_align, decl_is_far);
            while (tail->next) tail = tail->next;
        }
    }

    parser_expect(p, TOK_SEMICOLON, "expected ';'");
    return decl;
}

/*===========================================================================
 * Public API
 *===========================================================================*/

cc_parser_t *cc_parser_create(cc_scanner_t *scanner) {
    cc_parser_t *p = calloc(1, sizeof(*p));
    if (!p) return NULL;
    p->scanner = scanner;
    p->symtab = cc_symtab_create();
    cc_types_init();
    ast_pool_reset();
    ast_pool_live = true;
    if (!ast_pool_atexit) { atexit(ast_pool_release_contents); ast_pool_atexit = true; }
    parser_advance(p);   /* Prime the parser with first token */
    return p;
}

void cc_parser_free(cc_parser_t *p) {
    if (!p) return;
    cc_symtab_free(p->symtab);
    free(p);
}

void cc_parser_set_preproc(cc_parser_t *p, cc_preproc_t *pp) {
    if (!p) return;
    p->pp = pp;
    /* Reset scanner to beginning and re-prime through preprocessor */
    p->scanner->pos = 0;
    p->scanner->line = 1;
    p->scanner->col = 1;
    p->scanner->splice_next = 0;
    cc_scanner_sync_line(p->scanner);
    p->scanner->has_peek = false;
    p->has_pp_peek = false;
    parser_advance(p);  /* Now routes through preprocessor */
}

void cc_parser_set_std(cc_parser_t *p, cc_std_t std) {
    if (!p) return;
    p->std = std;
}

cc_ast_t *cc_parse(cc_parser_t *p) {
    cc_ast_t *tu = cc_ast_alloc(AST_TRANSLATION_UNIT);
    cc_ast_t *head = NULL, *tail = NULL;

    while (p->current.type != TOK_EOF) {
        cc_ast_t *decl;
        /* GNU: a stray ';' at file scope is an empty declaration (`int a; ;`,
         * or `;` left after a macro) -- census group A.  It was a hard error;
         * outside GNU mode it is accepted with the diagnostic ISO requires. */
        if (parser_check(p, TOK_SEMICOLON)) {
            if (!cc_gnu_extensions())
                parser_warning(p, "extra ';' outside a function (a GNU extension)");
            parser_advance(p);
            continue;
        }
        if (p->current.type == TOK_STATIC_ASSERT) {
            decl = parse_statement(p);  /* _Static_assert at file scope */
        } else if (is_type_start_token(p)) {
            decl = parse_declaration(p);
        } else if (p->current.type == TOK_IDENT) {
            /* Implicit int return type (K&R / ORCA/C compat):
             * name(...) at file scope without a return type */
            cc_token_t peek = parser_peek(p);
            /* ... and a declaration with no type specifier at all (`flag = TRUE;`,
             * `a, b = 4;`, `table[2] = {1,2};`, `x;`): C89 gives it type int, as ORCA/C's
             * DeclarationSpecifiers does (blocker register A4f). */
            if (peek.type == TOK_LPAREN || peek.type == TOK_ASSIGN || peek.type == TOK_SEMICOLON ||
                peek.type == TOK_COMMA || peek.type == TOK_LBRACKET) {
                decl = parse_declaration(p);
            } else {
                parser_error(p, "expected declaration");
                parser_sync(p);
                if (p->current.type != TOK_EOF && !is_type_start_token(p))
                    parser_advance(p);
                continue;
            }
        } else {
            parser_error(p, "expected declaration");
            parser_sync(p);
            /* If sync landed on a non-recoverable token, skip it to avoid
             * infinite loops (e.g. unmatched '}' at file scope) */
            if (p->current.type != TOK_EOF && !is_type_start_token(p) &&
                p->current.type != TOK_STATIC_ASSERT) {
                parser_advance(p);
            }
            continue;
        }
        if (decl) {
            if (!head) head = decl;
            else tail->next = decl;
            /* Advance tail to end of chain (handles multi-declarations) */
            tail = decl;
            while (tail->next) tail = tail->next;
        }
    }

    /* Convert to children array */
    int count = 0;
    for (cc_ast_t *d = head; d; d = d->next) count++;
    if (count > 0) {
        tu->children = malloc(count * sizeof(cc_ast_t*));
        tu->child_count = count;
        cc_ast_t *d = head;
        for (int i = 0; i < count; i++, d = d->next) {
            tu->children[i] = d;
        }
    }

    return tu;
}

int cc_parser_errors(const cc_parser_t *p) {
    return p->error_count;
}
