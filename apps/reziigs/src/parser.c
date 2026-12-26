/*
 * parser.c - Rez Language Parser
 * Part of the Rosetta toolchain
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <stdarg.h>
#include "platform_compat.h"
#include "rez.h"
#include "encoder.h"

#ifdef PLATFORM_POSIX
#include <dirent.h>
#include <strings.h>
#endif

/* Forward declarations from lexer.c.
 *
 * This struct is a HAND COPY of the one in lexer.c and the two must stay
 * byte-compatible -- there is no shared header, so a field added to one and
 * not the other silently reinterprets every token this file reads.  The
 * `text_len` field below (ledger REZ-01) is the first addition since the
 * duplication was introduced; it is placed at the same offset in both.
 */
typedef struct rez_lexer_s rez_lexer_t;
typedef struct {
    int type;
    char *text;
    size_t text_len;   /* decoded length; text may contain NULs (REZ-01) */
    int64_t value;
    int line;
    int column;
    int lline;         /* logical line: a backslash-newline does not start a new one */
} rez_token_t;

rez_lexer_t* rez_lexer_create(const char *source, size_t length);
void rez_lexer_free(rez_lexer_t *lex);
void rez_lexer_copy_defines(rez_lexer_t *dst, const rez_lexer_t *src);   /* REZ-12 */
bool rez_lexer_next(rez_lexer_t *lex);
rez_token_t* rez_lexer_token(rez_lexer_t *lex);

/* Speculative-parse position save/restore (see lexer.c). */
void* rez_lexer_save(rez_lexer_t *lex);
void  rez_lexer_restore(rez_lexer_t *lex, void *snap);
void  rez_lexer_snapshot_free(void *snap);

/* Token types (must match lexer.c enum rez_token_type_t) */
#define TOK_EOF 0
#define TOK_IDENTIFIER 1
#define TOK_NUMBER 2
#define TOK_STRING 3
#define TOK_HEXDATA 4
#define TOK_LPAREN 5
#define TOK_RPAREN 6
#define TOK_LBRACE 7
#define TOK_RBRACE 8
#define TOK_LBRACKET 9
#define TOK_RBRACKET 10
#define TOK_COMMA 11
#define TOK_SEMICOLON 12
#define TOK_COLON 13
#define TOK_EQUALS 14
#define TOK_PLUS 15
#define TOK_MINUS 16
#define TOK_STAR 17
#define TOK_SLASH 18
#define TOK_PIPE 19
#define TOK_AMPERSAND 20
#define TOK_CARET 21
#define TOK_TILDE 22
#define TOK_LT 23
#define TOK_GT 24
#define TOK_LSHIFT 25
#define TOK_RSHIFT 26
#define TOK_RESOURCE 27
#define TOK_TYPE 28
#define TOK_INCLUDE 29
#define TOK_DATA 30
#define TOK_READ 31
#define TOK_DEFINE 32
#define TOK_ERROR 37

/*===========================================================================
 * Body-value cursor (feeds the typed-template encoder)
 *===========================================================================*/

typedef struct {
    rez_value_t *v;
    size_t       n;
    size_t       i;
} rez_vlist_ctx_t;

static bool rez_vlist_next(void *ctx, rez_value_t *out) {
    rez_vlist_ctx_t *c = (rez_vlist_ctx_t *)ctx;
    if (c->i >= c->n) return false;
    *out = c->v[c->i++];
    return true;
}

/*===========================================================================
 * Parser Context
 *===========================================================================*/

typedef struct {
    char *name;
    uint16_t value;
    /* Phase 0-2: the parsed fieldspec template (NULL if the body could not
       be parsed into a field list; the encoder is only used when this is
       non-NULL and tmpl->encodable). */
    rez_template_t *tmpl;
} user_type_t;

typedef struct {
    char *name;
    int64_t value;
} macro_t;

typedef struct {
    rez_lexer_t *lexer;
    rez_file_t *rf;
    const rez_options_t *options;
    char error[256];
    bool has_error;

    /* R2-4: include-recursion depth, capped to stop a self/cyclic #include
     * from exhausting the C stack. MPW convention is ~32 nested includes. */
    int include_depth;

    /* Types declared locally via "type rName {...};" — Apple sources
       routinely define their own resource types (e.g. rDiskNames in
       Installer.r, rMyCursor in sys.resources.r).  Registered as
       placeholder values so later "resource rName (...)" parses
       structurally; reziigs doesn't yet compute the canonical type
       code for user-declared types. */
    user_type_t *user_types;
    size_t user_types_count;
    size_t user_types_capacity;

    /* #define macro table — "#define NAME value" registers NAME so
       later uses (as resource IDs or inside bodies) evaluate to the
       literal value.  Needed for byte-correct output: e.g. Apple's
       Sound.r declares "#define CTLLST_00000001 $00000001" then
       "resource rControlList (CTLLST_00000001, ...)" — without macro
       resolution, the resource ID goes out as 0 instead of 1. */
    macro_t *macros;
    size_t macros_count;
    size_t macros_capacity;

    /* Enum-list macros: `#define Region verUS, verFrance, verFrBelgiumLux = 6, ...`
       is not a number but a LIST of names, used in a template as
       `integer Region;` where it stands for the names themselves. */
    struct enum_macro {
        char *name;
        rez_enum_val_t *vals;
        size_t count;
    } *enum_macros;
    size_t enum_macros_count;
    /* REZ-07: string-valued #defines (TypesIIGS.r's TextBox2 codes,
     * `#Define TBCenterJust "\$01J\$01\$00"`): the decoded bytes. */
    struct str_macro {
        char    *name;
        uint8_t *bytes;
        size_t   len;
    } *str_macros;
    size_t str_macros_count;
    /* REZ-08: text #defines whose body is not a number, string or name list
     * (`#define KeyEquiv array[1]{ ... }`): the raw body, parsed as a
     * fieldspec where the name stands for a field. */
    struct txt_macro {
        char *name;
        char *text;
    } *txt_macros;
    size_t txt_macros_count;
    int    txt_depth;      /* nesting guard for expansion */

    /* Layout expressions.  A template expression that needs the resource image
     * (`$$Word(label)`, `$$Countof(array)`, a label offset) is captured as
     * tokens at the declaration and evaluated here, over `rp`, when the encoder
     * has the layout it needs (see rez_expr_hooks_t).  While `rp.active` the
     * expression evaluator reads `rp` instead of the lexer, and resolves
     * identifiers against `lay` instead of the macro table (macros were
     * substituted when the expression was captured: a #define is textual, so
     * the expression sees the definitions in force where it was written). */
    struct {
        rez_token_t *toks;
        size_t       n, i;
        bool         active;
    } rp;
    const rez_layout_t *lay;
    bool ev_fwd;        /* the expression needs something not laid out yet */
    int  elem_depth;    /* >0 while parsing an array element's fieldspec */
    bool data_stmt;     /* REZ-05: the statement is `data` -- raw bytes, no template */
} rez_parser_t;

/* Ledger REZ-04: a resource type is a NUMBER, and templates are keyed by it.
 * IIGS Rez has no built-in type names -- Types.rez / TypesIIGS.r spell them
 * with `#define rMenuItem $800A`, and a source may define its own the same
 * way.  The old table gave every name it did not know a placeholder type
 * ($FFF0, $FFEF, ...) that was written into the output, and a template
 * declared by number (`type $8101 { ... }`) was dropped, so `resource $8101`
 * took the untyped raw path. */
static void attach_type_template(rez_parser_t *p, uint16_t value,
                                 rez_template_t *tmpl) {
    for (size_t i = 0; i < p->user_types_count; i++) {
        if (p->user_types[i].value == value) {
            rez_template_free(p->user_types[i].tmpl);
            p->user_types[i].tmpl = tmpl;
            return;
        }
    }
    if (p->user_types_count >= p->user_types_capacity) {
        size_t new_cap = p->user_types_capacity ? p->user_types_capacity * 2 : 16;
        user_type_t *tmp = realloc(p->user_types, new_cap * sizeof(user_type_t));
        if (!tmp) { rez_template_free(tmpl); return; }
        p->user_types = tmp;
        p->user_types_capacity = new_cap;
    }
    p->user_types[p->user_types_count].name = NULL;
    p->user_types[p->user_types_count].value = value;
    p->user_types[p->user_types_count].tmpl = tmpl;
    p->user_types_count++;
}

/* The parsed template for a resource type number, or NULL. */
static rez_template_t *lookup_template_by_type(rez_parser_t *p, uint16_t value) {
    for (size_t i = 0; i < p->user_types_count; i++)
        if (p->user_types[i].value == value) return p->user_types[i].tmpl;
    return NULL;
}

static bool lookup_macro(rez_parser_t *p, const char *name, int64_t *out);

/* A type NAME's number: its #define (Rez's #define is textual, so the name
 * stands for its value), else Apple's canonical name.  0 if it has none. */
static uint16_t resolve_type_name(rez_parser_t *p, const char *name) {
    int64_t v = 0;
    if (lookup_macro(p, name, &v)) return (uint16_t)v;
    return rez_type_from_name(name);
}

static void add_macro(rez_parser_t *p, const char *name, int64_t value) {
    /* Last-define-wins, matching MPW Rez behavior. */
    for (size_t i = 0; i < p->macros_count; i++) {
        if (strcasecmp(p->macros[i].name, name) == 0) {
            p->macros[i].value = value;
            return;
        }
    }
    if (p->macros_count >= p->macros_capacity) {
        size_t new_cap = p->macros_capacity ? p->macros_capacity * 2 : 32;
        macro_t *tmp = realloc(p->macros, new_cap * sizeof(macro_t));
        if (!tmp) return;
        p->macros = tmp;
        p->macros_capacity = new_cap;
    }
    p->macros[p->macros_count].name = strdup(name);
    p->macros[p->macros_count].value = value;
    p->macros_count++;
}

static bool lookup_macro(rez_parser_t *p, const char *name, int64_t *out) {
    for (size_t i = 0; i < p->macros_count; i++) {
        if (strcasecmp(p->macros[i].name, name) == 0) {
            *out = p->macros[i].value;
            return true;
        }
    }
    return false;
}

static const struct str_macro *lookup_str_macro(rez_parser_t *p, const char *name) {
    for (size_t i = 0; name && i < p->str_macros_count; i++)
        if (strcasecmp(p->str_macros[i].name, name) == 0) return &p->str_macros[i];
    return NULL;
}

/* Last-define-wins, like add_macro. */
static void add_str_macro(rez_parser_t *p, const char *name,
                          const uint8_t *bytes, size_t len) {
    struct str_macro *m = (struct str_macro *)lookup_str_macro(p, name);
    if (!m) {
        struct str_macro *g = realloc(p->str_macros,
                                      (p->str_macros_count + 1) * sizeof(*g));
        if (!g) return;
        p->str_macros = g;
        m = &g[p->str_macros_count++];
        m->name = strdup(name);
    } else {
        free(m->bytes);
    }
    m->bytes = malloc(len + 1);
    if (m->bytes) { if (len) memcpy(m->bytes, bytes, len); m->bytes[len] = 0; }
    m->len = m->bytes ? len : 0;
}

char *rez_lexer_rest_of_line(rez_lexer_t *lex);

static const struct txt_macro *lookup_txt_macro(rez_parser_t *p, const char *name) {
    for (size_t i = 0; name && i < p->txt_macros_count; i++)
        if (strcasecmp(p->txt_macros[i].name, name) == 0) return &p->txt_macros[i];
    return NULL;
}

static void add_txt_macro(rez_parser_t *p, const char *name, char *text) {
    struct txt_macro *m = (struct txt_macro *)lookup_txt_macro(p, name);
    if (m) { free(m->text); m->text = text; return; }
    struct txt_macro *g = realloc(p->txt_macros, (p->txt_macros_count + 1) * sizeof(*g));
    if (!g) { free(text); return; }
    p->txt_macros = g;
    g[p->txt_macros_count].name = strdup(name);
    g[p->txt_macros_count].text = text;
    p->txt_macros_count++;
}

static const struct enum_macro *lookup_enum_macro(rez_parser_t *p, const char *name) {
    for (size_t i = 0; i < p->enum_macros_count; i++)
        if (strcasecmp(p->enum_macros[i].name, name) == 0) return &p->enum_macros[i];
    return NULL;
}

static void parser_error(rez_parser_t *p, const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    vsnprintf(p->error, sizeof(p->error), fmt, args);
    va_end(args);
    p->has_error = true;
}

/* Ledger REZ-01.  TOK_ERROR was #defined and never TESTED anywhere, so a
 * malformed literal -- `$_12`, a bare `0x`, a prefix with no digits -- reached
 * each loop's skip-unknown-tokens branch and vanished.  The lexer had already
 * decided the input was wrong; nothing acted on its decision.  Every loop that
 * walks tokens calls this first. */
static bool reject_error_token(rez_parser_t *p, const rez_token_t *tok) {
    if (!tok || tok->type != TOK_ERROR) return false;
    parser_error(p, "Malformed literal at line %d (a numeric prefix such as "
                    "$, 0x or 0b with no digits after it is not a number)",
                 tok->line);
    return true;
}

/* The expression evaluator reads either the lexer (an expression evaluated
 * where it is written) or a captured token list (a layout expression replayed
 * later); these two are the only places that know which. */
static rez_token_t *cur_tok(rez_parser_t *p) {
    if (p->rp.active) return &p->rp.toks[p->rp.i];
    return rez_lexer_token(p->lexer);
}

static void adv_tok(rez_parser_t *p) {
    if (p->rp.active) {
        if (p->rp.toks[p->rp.i].type != TOK_EOF) p->rp.i++;   /* stay on the end */
        return;
    }
    rez_lexer_next(p->lexer);
}

static bool expect(rez_parser_t *p, int type) {
    rez_token_t *tok = cur_tok(p);
    if (tok->type != type) {
        parser_error(p, "Unexpected token at line %d", tok->line);
        return false;
    }
    adv_tok(p);
    return true;
}

/*===========================================================================
 * Expression Parsing
 *===========================================================================*/

static int64_t parse_expression(rez_parser_t *p);
static int64_t eval_layout_ident(rez_parser_t *p);

static int64_t parse_primary(rez_parser_t *p) {
    rez_token_t *tok = cur_tok(p);

    /* Unary minus/plus — MPW Rez accepts "#define alwaysFalseKey -2"
       and similar negative literals. */
    if (tok->type == TOK_MINUS) {
        adv_tok(p);
        return (int64_t)(0u - (uint64_t)parse_primary(p));
    }
    if (tok->type == TOK_PLUS) {
        adv_tok(p);
        return parse_primary(p);
    }
    /* Unary bitwise NOT / logical NOT, occasionally used in Rez
       expressions for mask construction. */
    if (tok->type == TOK_TILDE) {
        adv_tok(p);
        return ~parse_primary(p);
    }

    if (tok->type == TOK_NUMBER) {
        int64_t val = tok->value;
        adv_tok(p);
        return val;
    }

    if (tok->type == TOK_LPAREN) {
        adv_tok(p);
        int64_t val = parse_expression(p);
        expect(p, TOK_RPAREN);
        return val;
    }

    if (tok->type == TOK_IDENTIFIER) {
        if (p->rp.active) return eval_layout_ident(p);
        /* Ledger REZ-01.  An unresolved identifier used to "evaluate to 0 so
         * expressions still parse structurally" -- which means a typo'd enum
         * name, a `#define` that was never seen, or a constant from an include
         * the compiler could not find became the NUMBER ZERO in the emitted
         * resource fork, with rc 0 and nothing said.  Structural parsing is not
         * worth a wrong resource: a resource ID, a bit mask or a rectangle
         * silently zeroed is the failure this whole entry is about.
         *
         * `p->has_error` gates the compile, so the parse still walks the rest of
         * the file and reports what it finds rather than stopping at the first
         * one -- the value it returns here no longer reaches an output. */
        int64_t macro_val = 0;
        bool resolved = lookup_macro(p, tok->text, &macro_val);
        char name[64];
        snprintf(name, sizeof(name), "%s", tok->text);
        int line = tok->line;
        adv_tok(p);
        if (!resolved) {
            parser_error(p, "Undefined identifier '%s' at line %d "
                            "(a typo'd enum name or a missing #define encodes "
                            "as 0; refusing to guess)", name, line);
        }
        return resolved ? macro_val : 0;
    }

    parser_error(p, "Expected expression at line %d", tok->line);
    return 0;
}

/* Binary-operator precedence, C-compatible (higher = binds tighter).
   0 => the token is not a binary operator we fold.  Correct precedence
   matters for byte-exact output: "1 + 2 * 3" must fold to 7, not 9, and
   the shift operators must participate at all ("(1 << 8)" == 256 — the
   old flat left-to-right loop excluded << / >> entirely, so a bare shift
   yielded the left operand and a parenthesized shift aborted the compile). */
static int expr_op_prec(int type) {
    switch (type) {
        case TOK_STAR:
        case TOK_SLASH:      return 6;   /* * /   */
        case TOK_PLUS:
        case TOK_MINUS:      return 5;   /* + -   */
        case TOK_LSHIFT:
        case TOK_RSHIFT:     return 4;   /* << >> */
        case TOK_AMPERSAND:  return 3;   /* &     */
        case TOK_CARET:      return 2;   /* ^     */
        case TOK_PIPE:       return 1;   /* |     */
        default:             return 0;
    }
}

static int64_t expr_apply_op(rez_parser_t *p, int op, int64_t l, int64_t r) {
    if (p->ev_fwd) return 0;   /* an operand is not known yet: no arithmetic on it */
    switch (op) {
        /* Integer masks retain their 64-bit two's-complement representation
         * without invoking host signed-overflow undefined behavior. */
        case TOK_STAR:      return (int64_t)((uint64_t)l * (uint64_t)r);
        case TOK_PLUS:      return (int64_t)((uint64_t)l + (uint64_t)r);
        case TOK_MINUS:     return (int64_t)((uint64_t)l - (uint64_t)r);
        case TOK_SLASH:
            if (r == 0 || (l == INT64_MIN && r == -1)) {
                parser_error(p, "Invalid integer division in resource expression");
                return 0;
            }
            return l / r;
        case TOK_LSHIFT:
        case TOK_RSHIFT:
            if (r < 0 || r >= 64) {
                parser_error(p, "Resource expression shift count must be between 0 and 63");
                return 0;
            }
            return op == TOK_LSHIFT ? (int64_t)((uint64_t)l << r) : l >> r;
        case TOK_AMPERSAND: return l & r;
        case TOK_CARET:     return l ^ r;
        case TOK_PIPE:      return l | r;
        default:            return l;
    }
}

/* Precedence-climbing evaluator: fold every binary operator that binds at
   least as tightly as min_prec.  All folded operators are left-associative,
   so the right operand is parsed with a strictly-higher minimum. */
static int64_t parse_expr_prec(rez_parser_t *p, int min_prec) {
    int64_t left = parse_primary(p);
    for (;;) {
        rez_token_t *tok = cur_tok(p);
        int prec = expr_op_prec(tok->type);
        if (prec == 0 || prec < min_prec) break;
        int op = tok->type;
        adv_tok(p);
        int64_t right = parse_expr_prec(p, prec + 1);
        left = expr_apply_op(p, op, left, right);
    }
    return left;
}

static int64_t parse_expression(rez_parser_t *p) {
    return parse_expr_prec(p, 1);
}

/*===========================================================================
 * Layout expressions: capture at the declaration, evaluate after layout
 *
 * An expression in a template is evaluated when its inputs exist.  Literals
 * and #define macros exist at the declaration.  Label offsets, array counts and
 * the bytes of the resource image exist only once the body has been laid out,
 * so an expression that mentions any of them is captured as tokens and handed
 * to the encoder, which asks for its value (rez_expr_hooks_t) when it can be
 * had.  There is no second evaluator: the tokens are replayed through the same
 * precedence-climbing code the lexer feeds.
 *===========================================================================*/

static int64_t eval_builtin(rez_parser_t *p, const char *name, int line) {
    int w = 0;
    if (strcasecmp(name, "Byte") == 0) w = 1;
    else if (strcasecmp(name, "Word") == 0) w = 2;
    else if (strcasecmp(name, "Long") == 0) w = 4;

    if (!p->lay) {
        parser_error(p, "built-in $$%s at line %d reads the resource image, "
                        "which only exists inside a type's fieldspec", name, line);
        return 0;
    }

    if (w) {                                   /* $$Byte/$$Word/$$Long(bitoffset) */
        if (!expect(p, TOK_LPAREN)) return 0;
        int64_t off = parse_expression(p);
        if (!expect(p, TOK_RPAREN)) return 0;
        if (p->has_error || p->ev_fwd) return 0;
        if (off < 0 || off % 8 != 0) {
            parser_error(p, "$$%s at line %d: %lld is not a byte-aligned bit "
                            "offset into the resource", name, line, (long long)off);
            return 0;
        }
        int64_t v = 0;
        int r = rez_layout_read(p->lay, off / 8, w, &v);
        if (r == 1) return v;
        if (r == 0) { p->ev_fwd = true; return 0; }
        parser_error(p, "$$%s at line %d reads %d byte%s at offset %lld, past "
                        "the end of the resource image", name, line, w,
                     w == 1 ? "" : "s", (long long)(off / 8));
        return 0;
    }

    /* $$ArrayIndex(NAME): the 1-based index of the element of array NAME
     * being laid out (REZ-11). */
    if (strcasecmp(name, "ArrayIndex") == 0) {
        if (!expect(p, TOK_LPAREN)) return 0;
        rez_token_t *t = cur_tok(p);
        char arr[96];
        if (t->type != TOK_IDENTIFIER) {
            parser_error(p, "$$ArrayIndex at line %d needs an array name", line);
            return 0;
        }
        snprintf(arr, sizeof(arr), "%s", t->text ? t->text : "");
        adv_tok(p);
        if (!expect(p, TOK_RPAREN)) return 0;
        long idx = 0;
        if (p->lay && rez_layout_array_index(p->lay, arr, &idx) == 1) return idx;
        parser_error(p, "$$ArrayIndex(%s) at line %d is not inside an element "
                        "of array '%s'", arr, line, arr);
        return 0;
    }

    /* $$optionalcount(NAME): the fields written from optional group NAME,
     * recorded in the same table as an array's count (REZ-09). */
    bool optc = strcasecmp(name, "optionalcount") == 0;
    if (strcasecmp(name, "Countof") == 0 || optc) {
        if (!expect(p, TOK_LPAREN)) return 0;
        rez_token_t *t = cur_tok(p);
        char arr[96];
        if (t->type != TOK_IDENTIFIER) {
            parser_error(p, "$$%s at line %d needs %s name", name, line,
                         optc ? "an optional group's" : "an array");
            return 0;
        }
        snprintf(arr, sizeof(arr), "%s", t->text ? t->text : "");
        adv_tok(p);
        if (!expect(p, TOK_RPAREN)) return 0;
        long n = 0;
        char key[100];
        snprintf(key, sizeof(key), "%s%s", optc ? "?" : "", arr);  /* encoder.c REZ_F_OPTIONAL */
        int r = rez_layout_count(p->lay, key, &n);
        if (r == 1) return n;
        if (r == 0) { p->ev_fwd = true; return 0; }
        parser_error(p, "$$%s(%s) at line %d: this resource has no %s "
                        "named '%s'", name, arr, line,
                     optc ? "optional group" : "array", arr);
        return 0;
    }

    /* Everything else is named, not guessed.  Skip the argument list so one
     * unsupported call does not cascade into a second, unrelated error. */
    if (cur_tok(p)->type == TOK_LPAREN) {
        int depth = 0;
        do {
            int ty = cur_tok(p)->type;
            if (ty == TOK_LPAREN) depth++;
            else if (ty == TOK_RPAREN) depth--;
            adv_tok(p);
        } while (depth > 0 && cur_tok(p)->type != TOK_EOF);
    }
    parser_error(p, "built-in $$%s (line %d) is not implemented", name, line);
    return 0;
}

/* An identifier met while replaying a layout expression.  Macros were already
 * substituted at capture, so what is left is a builtin or a label. */
static int64_t eval_layout_ident(rez_parser_t *p) {
    rez_token_t *tok = cur_tok(p);
    char name[96];
    snprintf(name, sizeof(name), "%s", tok->text ? tok->text : "");
    int line = tok->line;
    adv_tok(p);

    if (name[0] == '$' && name[1] == '$') return eval_builtin(p, name + 2, line);

    int64_t bit = 0;
    if (cur_tok(p)->type == TOK_LBRACKET) {
        /* REZ-11: `label[i]`, the label in element i of its array. */
        adv_tok(p);
        int64_t idx = parse_expression(p);
        if (p->has_error) return 0;
        if (!expect(p, TOK_RBRACKET)) return 0;
        int r = p->lay ? rez_layout_label_at(p->lay, name, (long)idx, &bit) : -1;
        if (r == 1) return bit;
        if (r == 0) { p->ev_fwd = true; return 0; }
        parser_error(p, "label '%s[%lld]' at line %d: element %lld of its array "
                        "has no such label", name, (long long)idx, line, (long long)idx);
        return 0;
    }
    int r = p->lay ? rez_layout_label(p->lay, name, &bit) : -1;
    if (r == 1) return bit;
    if (r == 0) { p->ev_fwd = true; return 0; }
    parser_error(p, "Undefined identifier '%s' at line %d (it is neither a "
                    "#define nor a label of this type; refusing to guess)",
                 name, line);
    return 0;
}

/* Replay a captured expression.  Leaves parser errors set (the caller decides
 * what to do with them).  `L` is the layout it may read, or NULL for an
 * expression that needs none. */
static rez_ev_status_t eval_tokens(rez_parser_t *p, const rez_expr_t *x,
                                   const rez_layout_t *L, int64_t *out) {
    rez_token_t *tk = (rez_token_t *)calloc(x->count + 1, sizeof(rez_token_t));
    if (!tk) { parser_error(p, "Out of memory evaluating an expression"); return REZ_EV_ERROR; }
    for (size_t i = 0; i < x->count; i++) {
        tk[i].type = x->toks[i].type;
        tk[i].text = x->toks[i].text;          /* borrowed; x owns it */
        tk[i].text_len = x->toks[i].text_len;
        tk[i].value = x->toks[i].value;
        tk[i].line = x->toks[i].line;
    }
    tk[x->count].type = TOK_EOF;
    tk[x->count].line = x->count ? x->toks[x->count - 1].line : 0;

    p->rp.toks = tk; p->rp.n = x->count; p->rp.i = 0; p->rp.active = true;
    p->lay = L;
    p->ev_fwd = false;
    int64_t v = parse_expression(p);
    if (!p->has_error && cur_tok(p)->type != TOK_EOF)
        parser_error(p, "Unexpected token in expression at line %d",
                     cur_tok(p)->line);
    p->rp.active = false;
    p->rp.toks = NULL;
    p->lay = NULL;
    free(tk);

    if (p->has_error) return REZ_EV_ERROR;
    if (p->ev_fwd) { p->ev_fwd = false; return REZ_EV_FORWARD; }
    *out = v;
    return REZ_EV_OK;
}

/* The encoder's way in (rez_expr_hooks_t.eval).  The parser may be mid-way
 * through a resource body when this runs, so its own error state is kept. */
static rez_ev_status_t layout_eval(void *ctx, const rez_expr_t *x,
                                   const rez_layout_t *L, int64_t *out,
                                   char *err, size_t errsz) {
    rez_parser_t *p = (rez_parser_t *)ctx;
    char saved[sizeof(p->error)];
    memcpy(saved, p->error, sizeof(saved));
    bool had = p->has_error;
    p->has_error = false;
    p->error[0] = 0;
    rez_ev_status_t st = eval_tokens(p, x, L, out);
    if (st == REZ_EV_ERROR && err && errsz) snprintf(err, errsz, "%s", p->error);
    memcpy(p->error, saved, sizeof(saved));
    p->has_error = had;
    return st;
}

static bool is_array_builtin(const char *name) {
    return strcasecmp(name, "Countof") == 0 ||
           strcasecmp(name, "optionalcount") == 0 ||
           strcasecmp(name, "ArrayIndex") == 0;
}

static const char *punct_spelling(int type) {
    switch (type) {
        case TOK_LPAREN: return "(";   case TOK_RPAREN: return ")";
        case TOK_LBRACKET: return "["; case TOK_RBRACKET: return "]";
        case TOK_PLUS: return "+";     case TOK_MINUS: return "-";
        case TOK_STAR: return "*";     case TOK_SLASH: return "/";
        case TOK_PIPE: return "|";     case TOK_AMPERSAND: return "&";
        case TOK_CARET: return "^";    case TOK_TILDE: return "~";
        case TOK_LSHIFT: return "<<";  case TOK_RSHIFT: return ">>";
        case TOK_COMMA: return ",";
        default: return "?";
    }
}

/* Read one expression from the lexer WITHOUT evaluating it, up to the `;` `,`
 * `]` `}` or `)` that ends it.  #define macros are substituted now.  Sets
 * *dependent when anything is left that only the layout can answer: a `$$`
 * builtin, or an identifier that is not a macro (a label). */
static rez_expr_t *capture_expr(rez_parser_t *p, bool *dependent) {
    *dependent = false;
    rez_etok_t *toks = NULL;
    size_t n = 0, cap = 0;
    int depth = 0;
    int bstate = 0;          /* 1: just read $$Countof-like; 2: just read its '(' */
    for (;;) {
        rez_token_t *t = rez_lexer_token(p->lexer);
        if (reject_error_token(p, t)) goto fail;
        if (t->type == TOK_EOF) break;
        if (depth == 0 && (t->type == TOK_SEMICOLON || t->type == TOK_COMMA ||
                           t->type == TOK_RBRACKET || t->type == TOK_RBRACE ||
                           t->type == TOK_RPAREN)) break;
        if (n + 2 > cap) {
            size_t nc = cap ? cap * 2 : 16;
            rez_etok_t *g = (rez_etok_t *)realloc(toks, nc * sizeof(rez_etok_t));
            if (!g) goto fail;
            toks = g; cap = nc;
        }
        rez_etok_t e;
        memset(&e, 0, sizeof(e));
        e.type = t->type;
        e.value = t->value;
        e.line = t->line;
        if (t->type == TOK_LPAREN || t->type == TOK_LBRACKET) depth++;
        else if (t->type == TOK_RPAREN || t->type == TOK_RBRACKET) depth--;

        if (t->type == TOK_IDENTIFIER && t->text) {
            int64_t mv;
            if (t->text[0] == '$' && t->text[1] == '$') {
                *dependent = true;
                bstate = is_array_builtin(t->text + 2) ? 1 : 0;
            } else if (bstate == 2) {
                e.raw_name = 1;                 /* an array name, not a label */
                bstate = 0;
            } else if (lookup_macro(p, t->text, &mv)) {
                e.type = TOK_NUMBER;            /* #define: textual, as written */
                e.value = mv;
            } else {
                *dependent = true;              /* a label, or a typo (checked later) */
            }
            if (e.type == TOK_IDENTIFIER) {
                e.text_len = strlen(t->text);
                e.text = (char *)malloc(e.text_len + 1);
                if (!e.text) goto fail;
                memcpy(e.text, t->text, e.text_len + 1);
            }
        } else {
            if (bstate == 1 && t->type == TOK_LPAREN) bstate = 2;
            else bstate = 0;
        }
        toks[n++] = e;
        rez_lexer_next(p->lexer);
    }
    if (n == 0) {
        parser_error(p, "Expected expression at line %d",
                     rez_lexer_token(p->lexer)->line);
        goto fail;
    }
    {
        rez_expr_t *x = (rez_expr_t *)calloc(1, sizeof(rez_expr_t));
        if (!x) goto fail;
        memset(&toks[n], 0, sizeof(rez_etok_t));      /* the EOF terminator */
        toks[n].line = toks[n - 1].line;
        x->toks = toks;
        x->count = n;
        size_t sc = 1;
        for (size_t i = 0; i < n; i++)
            sc += (toks[i].text ? toks[i].text_len : 24) + 1;
        x->src = (char *)malloc(sc);
        if (x->src) {
            size_t o = 0;
            for (size_t i = 0; i < n; i++) {
                const rez_etok_t *e = &toks[i];
                if (e->type == TOK_IDENTIFIER) o += (size_t)snprintf(x->src + o, sc - o, "%s", e->text);
                else if (e->type == TOK_NUMBER) o += (size_t)snprintf(x->src + o, sc - o, "%lld", (long long)e->value);
                else o += (size_t)snprintf(x->src + o, sc - o, "%s", punct_spelling(e->type));
                if (o >= sc) { o = sc - 1; break; }
            }
            x->src[o] = 0;
        }
        return x;
    }
fail:
    for (size_t i = 0; i < n; i++) free(toks[i].text);
    free(toks);
    if (!p->has_error) parser_error(p, "Out of memory reading an expression");
    return NULL;
}

/* One template expression.  Folds it to a constant now when it needs nothing
 * but literals and macros (*deferred = NULL, *val set); otherwise returns the
 * captured expression in *deferred for the encoder to evaluate after layout.
 * Returns false with a parser error set on failure. */
static bool parse_field_expr(rez_parser_t *p, int64_t *val, rez_expr_t **deferred) {
    *deferred = NULL;
    *val = 0;
    bool dep = false;
    rez_expr_t *x = capture_expr(p, &dep);
    if (!x) return false;
    if (dep) { *deferred = x; return true; }
    rez_ev_status_t st = eval_tokens(p, x, NULL, val);
    rez_expr_free(x);
    return st == REZ_EV_OK;
}


/*===========================================================================
 * Resource Parsing
 *===========================================================================*/

static bool parse_hex_data(const char *hex, uint8_t **out, size_t *out_len) {
    size_t hex_len = strlen(hex);
    size_t digit_count = 0;

    /* Count hex digits (skip whitespace) */
    for (size_t i = 0; i < hex_len; i++) {
        if (isxdigit((unsigned char)hex[i])) digit_count++;
    }
    size_t byte_count = (digit_count + 1) / 2;  /* Round up for odd trailing nibble */

    *out = malloc(byte_count ? byte_count : 1);
    *out_len = byte_count;

    size_t j = 0;
    for (size_t i = 0; i < hex_len && j < byte_count; ) {
        while (i < hex_len && !isxdigit((unsigned char)hex[i])) i++;
        if (i >= hex_len) break;

        char hi = hex[i++];
        while (i < hex_len && !isxdigit((unsigned char)hex[i])) i++;
        char lo;
        if (i >= hex_len) {
            lo = '0';  /* Odd trailing nibble: pad low nibble with 0 */
        } else {
            lo = hex[i++];
        }

        int h = (hi >= 'a') ? (hi - 'a' + 10) : (hi >= 'A') ? (hi - 'A' + 10) : (hi - '0');
        int l = (lo >= 'a') ? (lo - 'a' + 10) : (lo >= 'A') ? (lo - 'A' + 10) : (lo - '0');
        (*out)[j++] = (uint8_t)((h << 4) | l);
    }

    return true;
}

/* A resource type on the IIgs is 16 bits.  Ledger REZ-01.
 *
 * The lexer packs a `'xxxx'` character literal into a full 32-bit FourCC so it
 * can flow through the numeric branch, and every consumer then wrote
 * `(uint16_t)tok->value` -- so `resource 'TEST' (1)` silently became type
 * `'TS'`, the LAST TWO characters, and the resource was emitted under a type
 * nobody asked for.  A one- or two-character literal packs exactly and is fine;
 * three or four cannot be represented and there is no correct truncation, so
 * they are refused by name. */
static bool resource_type_16(rez_parser_t *p, const rez_token_t *tok,
                             uint16_t *out) {
    if ((uint64_t)tok->value > 0xFFFFu) {
        if (tok->text && tok->text[0]) {
            parser_error(p,
                "resource type '%s' needs %d bytes; an Apple IIgs resource type"
                " is 16 bits, and truncating it would emit the resource under a"
                " different type. Use a 1- or 2-character type, or the numeric"
                " code, at line %d",
                tok->text, (int)strlen(tok->text), tok->line);
        } else {
            parser_error(p,
                "resource type $%llX does not fit 16 bits at line %d",
                (unsigned long long)tok->value, tok->line);
        }
        return false;
    }
    *out = (uint16_t)tok->value;
    return true;
}

/* A named resource attribute (Ledger REZ-13: shared by `resource` and `read`).
 * A KNOWN-attribute table maps the documented IIgs Resource Manager attribute
 * spellings to their bits; an UNKNOWN name is not silently dropped (a silent
 * drop = wrong resource flags, the fidelity trap on real Apple installer .r).
 * Under --strict it is a fail-loud error (returns false); otherwise a warning
 * so existing sources still build.  Apple's sources spell the converter bit
 * `Convert` (the CDEVs' `read rCDEVCode (1,Convert)`, sys.resources.r); the
 * shipped RAM CDEV and SYS.RESOURCES carry $0800 for it. */
static bool parse_attr_name(rez_parser_t *p, rez_token_t *tok, uint16_t *attr) {
    static const struct { const char *name; uint16_t bits; } k_attrs[] = {
        { "purgeable1",   purgeable1     },
        { "purgeable2",   purgeable2     },
        { "purgeable3",   purgeable3     },
        { "locked",       attrLocked     },
        { "unlocked",     0              },
        { "protected",    resProtected   },
        { "unprotected",  0              },
        { "preload",      resPreLoad     },
        { "nonpreload",   0              },
        { "changed",      resChanged     },
        { "unchanged",    0              },
        { "fixed",        attrFixed      },
        { "nonfixed",     0              },
        { "pageAligned",  attrPage       },
        { "nonPageAligned", 0            },
        { "nocross",      resNoCross     },
        { "nobankcross",  attrNoBankCross},
        { "nocrossbank",  attrNoCross    },   /* SetStart.r, main.rez */
        { "crossbank",    0              },
        { "nonpurgeable", 0              },   /* adu.rii */
        { "specialmemory", 0             },
        { "absload",      resAbsLoad     },
        { "convert",      resConverter   },   /* REZ-13: Apple's spelling */
        { "converter",    resConverter   },
        { "noconvert",    0              },
        { "nospecialmemory", attrNoSpec  },
    };
    for (size_t ai = 0; ai < sizeof(k_attrs)/sizeof(k_attrs[0]); ai++) {
        if (strcasecmp(tok->text, k_attrs[ai].name) == 0) {
            *attr |= k_attrs[ai].bits;
            return true;
        }
    }
    /* Maybe a user #define'd constant (a macro) used as an attr. */
    int64_t mval = 0;
    if (lookup_macro(p, tok->text, &mval)) {
        *attr |= (uint16_t)mval;
        return true;
    }
    if (p->options && p->options->strict) {
        parser_error(p,
            "Unknown resource attribute '%s' at line %d "
            "(would silently drop a flag; pass without --strict to "
            "treat as a warning)", tok->text, tok->line);
        return false;
    }
    fprintf(stderr,
        "reziigs: warning: unknown resource attribute '%s' at line "
        "%d ignored (flag NOT applied)\n", tok->text, tok->line);
    return true;
}

static bool parse_resource(rez_parser_t *p) {
    rez_lexer_next(p->lexer); /* consume 'resource' */

    rez_token_t *tok = rez_lexer_token(p->lexer);

    /* Get resource type */
    uint16_t type = 0;
    rez_template_t *tmpl = NULL;   /* parsed fieldspec for this type, if any */
    char type_label[64] = "?";     /* REZ-01: for the unsupported diagnostic */
    if (tok->type == TOK_IDENTIFIER) {
        type = resolve_type_name(p, tok->text);
        if (type == 0) {
            parser_error(p, "Unknown resource type '%s' at line %d (no #define "
                            "gives it a value)", tok->text, tok->line);
            return false;
        }
        /* Ledger REZ-01: keep the TYPE name for the diagnostic below.  `name`
         * further down is the optional RESOURCE name, which is usually absent --
         * the first version of the message printed '?' for every type. */
        snprintf(type_label, sizeof(type_label), "%s", tok->text);
        rez_lexer_next(p->lexer);
    } else if (tok->type == TOK_NUMBER) {
        if (!resource_type_16(p, tok, &type)) return false;   /* REZ-01 */
        if (type == 0) {
            parser_error(p, "Invalid resource type code 0 at line %d", tok->line);
            return false;
        }
        snprintf(type_label, sizeof(type_label), "$%04X", type);
        rez_lexer_next(p->lexer);
    } else {
        parser_error(p, "Expected resource type at line %d", tok->line);
        return false;
    }
    tmpl = lookup_template_by_type(p, type);   /* REZ-04: by number, either spelling */
    /* Ledger REZ-05: `data` gives the bytes literally; the type's template
     * does not apply (ReadMeFiles: `data rStyleBlock (1) { $"..." }` after
     * #include "TypesIIgs.r"). */
    if (p->data_stmt) tmpl = NULL;

    if (!expect(p, TOK_LPAREN)) return false;

    /* Get resource ID.  Use parse_expression so constant expressions
       like "1009 + 640" or "FindWindow + 1" parse end-to-end.
       parse_primary returns 0 for unresolved identifiers, which is
       acceptable — reziigs doesn't yet evaluate #define macros, and
       corpus coverage only measures structural parse. */
    tok = rez_lexer_token(p->lexer);
    uint32_t id = 0;
    if (tok->type == TOK_NUMBER || tok->type == TOK_IDENTIFIER ||
        tok->type == TOK_LPAREN) {
        id = (uint32_t)parse_expression(p);
    }

    /* Optional name and attributes */
    char *name = NULL;
    uint16_t attr = 0;

    tok = rez_lexer_token(p->lexer);
    while (tok->type == TOK_COMMA) {
        rez_lexer_next(p->lexer);
        tok = rez_lexer_token(p->lexer);

        if (tok->type == TOK_STRING) {
            name = strdup(tok->text);
            rez_lexer_next(p->lexer);
        } else if (tok->type == TOK_IDENTIFIER) {
            /* Named resource attribute: see parse_attr_name. */
            if (!parse_attr_name(p, tok, &attr)) {
                free(name);
                return false;
            }
            rez_lexer_next(p->lexer);
        } else if (tok->type == TOK_NUMBER) {
            /* Numeric attribute literal (e.g. "resource rFoo (id, $0000)"
               — some Apple sources use a raw attr bitmap instead of
               named flags).  OR with existing attr so multiple numeric
               attrs still combine. */
            attr |= (uint16_t)tok->value;
            rez_lexer_next(p->lexer);
        }
        tok = rez_lexer_token(p->lexer);
    }

    if (!expect(p, TOK_RPAREN)) {
        free(name);
        return false;
    }

    if (!expect(p, TOK_LBRACE)) {
        free(name);
        return false;
    }

    /* Parse resource data */
    uint8_t *data = NULL;
    size_t data_size = 0;
    size_t data_capacity = 256;

    /* ---- Phase 2: typed-template encoder path --------------------------
       If the resolved type carries an encodable fieldspec template, collect
       the body values into a flat list and emit each field at its correct
       template width via rez_encode_body. A declared template is authoritative:
       a mismatched body is an error. We scan the body up to the matching
       '}' WITHOUT consuming past it; on encoder success the lexer is left at
       that '}' for the shared close-brace handling below. */
    /* Ledger REZ-01.  A template that EXISTS but cannot be encoded means the
       .r file used a construct this compiler does not implement.  Falling back
       to the raw heuristic there produced a plausible-looking resource that was
       WRONG -- the variant tag of a `switch` simply vanished, so
       `rTest(1){7, Alpha{9}}` and `rTest(2){7, Beta{9}}` both emitted
       `07 00 00 00 09 00`, and the compile exited 0.

       Refuse instead, naming the construct.  The raw path remains correct, and
       is still taken, for a type with NO template at all: that is genuinely
       untemplated data, not a gap in the compiler. */
    if (tmpl && !tmpl->encodable) {
        parser_error(p, "resource type '%s' uses %s, which this compiler does "
                        "not encode; refusing rather than emitting the raw "
                        "fallback's wrong bytes",
                     type_label,
                     tmpl->unsupported ? tmpl->unsupported
                                       : "an unsupported construct");
        free(name);
        return false;
    }

    if (tmpl && tmpl->encodable) {
        /* Collect body values. */
        rez_value_t *vals = NULL;
        size_t vcount = 0, vcap = 0;
        bool collect_ok = true;
        int bdepth = 1;
        rez_token_t *bt = rez_lexer_token(p->lexer);
        while (bt->type != TOK_EOF) {
            if (bt->type == TOK_LBRACE) { bdepth++; }
            else if (bt->type == TOK_RBRACE) { bdepth--; if (bdepth == 0) break; }
            if (reject_error_token(p, bt)) { collect_ok = false; break; }

            rez_value_t v; bool keep = true, advanced = false;
            memset(&v, 0, sizeof(v));
            if (bt->type == TOK_LBRACE) v.kind = REZ_V_LBRACE;
            else if (bt->type == TOK_RBRACE) v.kind = REZ_V_RBRACE;
            else if (bt->type == TOK_NUMBER || bt->type == TOK_LPAREN ||
                     bt->type == TOK_PLUS || bt->type == TOK_MINUS ||
                     bt->type == TOK_TILDE) {
                /* Consume one expression as one field value. Skipping the
                 * operators split `1 + 2, 3` into three independent values. */
                v.kind = REZ_V_NUMBER;
                v.num = parse_expression(p);
                advanced = true;
            }
            else if (bt->type == TOK_HEXDATA || bt->type == TOK_STRING ||
                     (bt->type == TOK_IDENTIFIER && lookup_str_macro(p, bt->text))) {
                /* One string value is a RUN of adjacent quoted and hex
                 * literals, concatenated (`$"AABB" $"CCDD"`, `"ab" $"43"`);
                 * only a comma starts the next field.  Ledger REZ-01: the
                 * DECODED length is kept, not strlen -- `strdup` would cut a
                 * string at its first NUL before any emitter saw it. */
                uint8_t *run = NULL;
                size_t run_len = 0;
                bool oom = false;
                const struct str_macro *sm = NULL;
                while (bt->type == TOK_HEXDATA || bt->type == TOK_STRING ||
                       (bt->type == TOK_IDENTIFIER &&
                        (sm = lookup_str_macro(p, bt->text)) != NULL)) {
                    uint8_t *hb = NULL;
                    const uint8_t *piece;
                    size_t plen;
                    if (bt->type == TOK_IDENTIFIER) {   /* REZ-07: string #define */
                        piece = sm->bytes;
                        plen = sm->len;
                    } else if (bt->type == TOK_HEXDATA) {
                        parse_hex_data(bt->text ? bt->text : "", &hb, &plen);
                        piece = hb;
                    } else {
                        piece = (const uint8_t *)bt->text;
                        plen = bt->text ? bt->text_len : 0;
                    }
                    uint8_t *grown = (bt->type == TOK_HEXDATA && !hb)
                                         ? NULL : realloc(run, run_len + plen + 1);
                    if (!grown) { free(hb); oom = true; break; }
                    run = grown;
                    if (plen) memcpy(run + run_len, piece, plen);
                    run_len += plen;
                    run[run_len] = 0;
                    free(hb);
                    rez_lexer_next(p->lexer);
                    bt = rez_lexer_token(p->lexer);
                }
                if (oom) {
                    free(run);
                    parser_error(p, "Out of memory collecting resource '%s'", type_label);
                    collect_ok = false;
                    break;
                }
                v.kind = REZ_V_STRING;
                v.len = run_len;
                v.text = (const char *)run;
                advanced = true;
            }
            else if (bt->type == TOK_IDENTIFIER) {
                /* Resolve macros up front; keep the original text for enum
                   matching in the encoder (numbers win if it resolved). */
                int64_t mv = 0;
                if (lookup_macro(p, bt->text, &mv)) {
                    v.kind = REZ_V_NUMBER;
                    v.num = parse_expression(p);
                    advanced = true;
                } else {
                    v.kind = REZ_V_IDENT;
                    v.text = bt->text ? strdup(bt->text) : strdup("");
                    if (!v.text) {
                        parser_error(p, "Out of memory collecting resource '%s'", type_label);
                        collect_ok = false;
                        break;
                    }
                }
            }
            else if (bt->type == TOK_COMMA || bt->type == TOK_SEMICOLON) keep = false;
            else {
                parser_error(p, "Unsupported token in resource '%s' body at line %d",
                             type_label, bt->line);
                collect_ok = false;
                break;
            }

            if (p->has_error) { collect_ok = false; break; }

            if (keep) {
                if (vcount >= vcap) {
                    size_t nc = vcap ? vcap * 2 : 16;
                    rez_value_t *tmpv = realloc(vals, nc * sizeof(rez_value_t));
                    if (!tmpv) {
                        if (v.kind == REZ_V_STRING || v.kind == REZ_V_IDENT)
                            free((void *)v.text);
                        collect_ok = false;
                        break;
                    }
                    vals = tmpv; vcap = nc;
                }
                vals[vcount++] = v;
            }
            if (!advanced) rez_lexer_next(p->lexer);
            bt = rez_lexer_token(p->lexer);
        }

        bool encoded = false;
        char enc_err[256] = "";
        if (collect_ok) {
            /* Cursor over the collected value list. */
            rez_vlist_ctx_t vc = { vals, vcount, 0 };
            rez_body_cursor_t cur = { &vc, rez_vlist_next };
            uint8_t *enc = NULL; size_t enc_len = 0;
            rez_expr_hooks_t hooks = { p, layout_eval };
            if (rez_encode_body_ex(tmpl, &cur, &hooks, enc_err, sizeof(enc_err),
                                   &enc, &enc_len)) {
                data = enc;
                data_size = enc_len;
                data_capacity = enc_len;
                encoded = true;
            }
        }

        for (size_t i = 0; i < vcount; i++) {
            if (vals[i].kind == REZ_V_STRING || vals[i].kind == REZ_V_IDENT)
                free((void *)vals[i].text);
        }
        free(vals);

        if (encoded) {
            /* Lexer sits at the closing '}'. Add the resource and finish via
               the shared trailing-brace/semicolon handling. */
            if (!expect(p, TOK_RBRACE)) { free(name); free(data); return false; }
            tok = rez_lexer_token(p->lexer);
            if (tok->type == TOK_SEMICOLON) rez_lexer_next(p->lexer);
            /* Ledger REZ-01: the return value was discarded at both call
             * sites, so `--strict` could refuse a duplicate and the compile
             * still exited 0 with the resource dropped. */
            if (!rez_add_resource(p->rf, type, id, name, attr, data,
                                  data_size)) {
                /* `parse_resource` returning false only BREAKS the
                 * top-level loop; `rez_parse` returns `!has_error`, so a
                 * refusal that does not set it truncates the file and
                 * still exits 0.  Route through parser_error. */
                parser_error(p, "%s", p->rf->error ? p->rf->error
                                                    : "duplicate resource");
                free(name); free(data); return false;
            }
            free(name);
            free(data);
            return true;
        }
        /* Falling back to raw bytes after a typed mismatch loses field widths,
         * geometry and variant tags while still reporting success. */
        if (!p->has_error && enc_err[0])
            parser_error(p, "Resource '%s': %s", type_label, enc_err);
        else if (!p->has_error)
            parser_error(p, "Resource '%s' body does not match its template "
                            "(invalid, missing, or extra field values)", type_label);
        free(name);
        return false;
    }

    data = malloc(data_capacity);

    /* Parse resource body.  Apple Rez sources routinely use nested
       { ... } lists (arrays of values), so we track brace depth instead
       of stopping at the first '}'.  Unrecognized tokens (including
       TOK_IDENTIFIER for #define'd constants we can't evaluate) are
       skipped so structural parsing completes end-to-end — byte-level
       output fidelity is not a corpus-gate requirement. */
    int brace_depth = 1;
    tok = rez_lexer_token(p->lexer);
    while (tok->type != TOK_EOF) {
        bool advanced = false;
        if (tok->type == TOK_LBRACE) {
            brace_depth++;
            rez_lexer_next(p->lexer);
            tok = rez_lexer_token(p->lexer);
            continue;
        }
        if (tok->type == TOK_RBRACE) {
            brace_depth--;
            if (brace_depth == 0) break;
            rez_lexer_next(p->lexer);
            tok = rez_lexer_token(p->lexer);
            continue;
        }
        if (tok->type == TOK_HEXDATA) {
            /* Hex data like $"F0F0 F0F0..." */
            uint8_t *hex_data;
            size_t hex_len;
            if (parse_hex_data(tok->text, &hex_data, &hex_len)) {
                if (data_size + hex_len > data_capacity) {
                    data_capacity = (data_size + hex_len) * 2;
                    uint8_t *tmp = realloc(data, data_capacity);
                    if (!tmp) { free(data); free(hex_data); return false; }
                    data = tmp;
                }
                memcpy(data + data_size, hex_data, hex_len);
                data_size += hex_len;
                free(hex_data);
            }
        } else if (tok->type == TOK_STRING) {
            /* String data.  Ledger REZ-01: the decoded length, not strlen --
             * an embedded NUL used to truncate the emitted bytes here. */
            size_t len = tok->text_len;
            if (data_size + len > data_capacity) {
                data_capacity = (data_size + len) * 2;
                uint8_t *tmp = realloc(data, data_capacity);
                if (!tmp) { free(data); return false; }
                data = tmp;
            }
            memcpy(data + data_size, tok->text, len);
            data_size += len;
        } else if (tok->type == TOK_NUMBER || tok->type == TOK_IDENTIFIER ||
                   tok->type == TOK_LPAREN || tok->type == TOK_PLUS ||
                   tok->type == TOK_MINUS || tok->type == TOK_TILDE) {
            /* Untemplated numeric values retain the established word width,
             * but one arithmetic expression still denotes one value. */
            int64_t val = parse_expression(p);
            advanced = true;
            if (p->has_error) {
                free(name);
                free(data);
                return false;
            }
            if (data_size + 4 > data_capacity) {
                data_capacity = (data_size + 4) * 2;
                uint8_t *tmp = realloc(data, data_capacity);
                if (!tmp) { free(data); return false; }
                data = tmp;
            }
            data[data_size++] = val & 0xFF;
            data[data_size++] = (val >> 8) & 0xFF;
        }

        if (!advanced) rez_lexer_next(p->lexer);
        tok = rez_lexer_token(p->lexer);

        /* Skip semicolons and commas */
        while (tok->type == TOK_SEMICOLON || tok->type == TOK_COMMA) {
            rez_lexer_next(p->lexer);
            tok = rez_lexer_token(p->lexer);
        }
    }

    if (!expect(p, TOK_RBRACE)) {
        free(name);
        free(data);
        return false;
    }

    /* Optional trailing semicolon */
    tok = rez_lexer_token(p->lexer);
    if (tok->type == TOK_SEMICOLON) {
        rez_lexer_next(p->lexer);
    }

    /* Add resource to file */
    /* Ledger REZ-01: see the sibling call above. */
    if (!rez_add_resource(p->rf, type, id, name, attr, data, data_size)) {
        parser_error(p, "%s", p->rf->error ? p->rf->error
                                            : "duplicate resource");
        free(name); free(data); return false;
    }

    free(name);
    free(data);
    return true;
}

/*===========================================================================
 * "#define NAME VALUE" Handling
 *
 * MPW Rez preprocesses #define directives and substitutes the value
 * wherever NAME appears in an expression.  We register the macro in a
 * simple table and look it up from parse_primary so expressions like
 * "CTLLST_00000001 + 1" resolve to the right integer.  The RHS is
 * parsed as an expression so multi-token defines like
 * "#define MainDlg MyBase + 1" also work.
 *===========================================================================*/

static bool parse_define_decl(rez_parser_t *p) {
    rez_lexer_next(p->lexer); /* consume 'define' */
    rez_token_t *tok = rez_lexer_token(p->lexer);

    if (tok->type != TOK_IDENTIFIER) {
        /* Can't interpret — skip the directive line and move on. */
        return true;
    }
    char *name = strdup(tok->text);
    int name_line = tok->lline;
    rez_lexer_next(p->lexer);

    tok = rez_lexer_token(p->lexer);
    if (tok->lline != name_line || tok->type == TOK_EOF) {
        /* Empty body (`#define _mybase_`): the next token belongs to the NEXT
         * line.  It used to be read as the body, so the defined name swallowed
         * whatever followed. */
    } else if (tok->type == TOK_IDENTIFIER && !lookup_macro(p, tok->text, &(int64_t){0})) {
        /* A body that is a single name which is not a known macro is a text
         * alias such as `#define word integer` (a type keyword), not a number.
         * Skip the rest of the line; if the NAME is later USED as a number the
         * usual "Undefined identifier" refusal fires then.  A multi-token body
         * that starts with an unknown name keeps the old refusal. */
        char *first = strdup(tok->text);
        char *raw = rez_lexer_rest_of_line(p->lexer);   /* REZ-08 */
        rez_lexer_next(p->lexer);
        tok = rez_lexer_token(p->lexer);
        /* More tokens on the logical line: an enum/identifier LIST such as
         * TypesIIGS.r's `#define Region verUS, verFrance, verFrBelgiumLux = 6,
         * ... \`.  It is not a number, so no numeric macro is defined (using
         * the name as a number stays the "Undefined identifier" error); it is
         * recorded as a list of names that a template field can take.  A name
         * with no `= value` is one more than the one before it, from 0. */
        bool is_list = tok->lline == name_line && tok->type != TOK_EOF &&
                       (tok->type == TOK_COMMA || tok->type == TOK_EQUALS);
        if (is_list) {
            rez_enum_val_t *vals = NULL;
            size_t n = 0;
            int64_t next = 0;
            char *cur = first;
            first = NULL;
            bool ok = true;
            for (;;) {
                int64_t v = next;
                tok = rez_lexer_token(p->lexer);
                if (tok->lline == name_line && tok->type == TOK_EQUALS) {
                    rez_lexer_next(p->lexer);
                    v = parse_expression(p);
                    if (p->has_error) { ok = false; free(cur); break; }
                    tok = rez_lexer_token(p->lexer);
                }
                rez_enum_val_t *g = realloc(vals, (n + 1) * sizeof(*vals));
                if (!g) { ok = false; free(cur); break; }
                vals = g;
                vals[n].name = cur;
                vals[n].value = v;
                n++;
                next = v + 1;
                if (tok->lline == name_line && tok->type == TOK_COMMA) {
                    rez_lexer_next(p->lexer);
                    tok = rez_lexer_token(p->lexer);
                    if (tok->lline == name_line && tok->type == TOK_IDENTIFIER) {
                        cur = strdup(tok->text);
                        rez_lexer_next(p->lexer);
                        continue;
                    }
                }
                break;
            }
            while (tok->lline == name_line && tok->type != TOK_EOF) {
                rez_lexer_next(p->lexer);        /* anything this list does not model */
                tok = rez_lexer_token(p->lexer);
            }
            if (ok && n) {
                struct enum_macro *g = realloc(p->enum_macros,
                    (p->enum_macros_count + 1) * sizeof(*g));
                if (g) {
                    p->enum_macros = g;
                    g[p->enum_macros_count].name = strdup(name);
                    g[p->enum_macros_count].vals = vals;
                    g[p->enum_macros_count].count = n;
                    p->enum_macros_count++;
                    vals = NULL;
                }
            }
            for (size_t i = 0; vals && i < n; i++) free(vals[i].name);
            free(vals);
        } else {
            while (tok->lline == name_line && tok->type != TOK_EOF) {
                rez_lexer_next(p->lexer);
                tok = rez_lexer_token(p->lexer);
            }
            if (raw) { add_txt_macro(p, name, raw); raw = NULL; }
        }
        free(raw);
        free(first);
    } else if (tok->type == TOK_NUMBER || tok->type == TOK_IDENTIFIER ||
        tok->type == TOK_LPAREN || tok->type == TOK_MINUS) {
        int64_t value = parse_expression(p);
        add_macro(p, name, value);
    } else if (tok->type == TOK_STRING) {
        /* Ledger REZ-07: a string-valued define stands for its string in a
         * resource body (teach.r: `"63/" "..." TBEndOfLine "/^#6\$00"`).  It
         * was skipped, so the name was an unknown identifier and the body was
         * refused.  Adjacent literals on the line join, as in a body. */
        uint8_t *buf = NULL;
        size_t len = 0;
        while (tok->lline == name_line && tok->type == TOK_STRING) {
            size_t plen = tok->text ? tok->text_len : 0;
            uint8_t *g = realloc(buf, len + plen + 1);
            if (!g) break;
            buf = g;
            if (plen) memcpy(buf + len, tok->text, plen);
            len += plen;
            rez_lexer_next(p->lexer);
            tok = rez_lexer_token(p->lexer);
        }
        add_str_macro(p, name, buf ? buf : (const uint8_t *)"", len);
        free(buf);
    }
    /* Other RHS forms (e.g. "defined(FOO)", "Shell(...)") are ignored
       — the directive line just ends and we move on. */

    free(name);
    return !p->has_error;
}

/*===========================================================================
 * Top-level "type NAME { ... };" / "type 'xxxx' { ... };" Handling
 *
 * Apple Rez sources declare custom resource type templates with
 *     type NAME { fieldspec; fieldspec; ... };
 * or
 *     type 'xxxx' { ... };
 * We don't generate real template code yet — reziigs just registers the
 * NAME so later "resource NAME (...)" in the same file parses, and skips
 * the body by matching brace depth.
 *===========================================================================*/

/* Match a type-keyword (case-insensitive) against a token's identifier text. */
static bool kw_is(const rez_token_t *tok, const char *kw) {
    return tok->type == TOK_IDENTIFIER && strcasecmp(tok->text, kw) == 0;
}


/* Ledger REZ-01.  Record WHICH construct made a template unencodable, so the
   error the user sees names it instead of silently producing wrong bytes.  The
   first reason recorded wins: it is the one the reader has to fix first, and a
   later cascade failure is less informative than the original cause. */
static void rez_mark_unsupported(rez_template_t *t, const char *what) {
    if (!t) return;
    t->encodable = false;
    if (!t->unsupported && what) {
        size_t n = strlen(what);
        t->unsupported = (char *)malloc(n + 1);
        if (t->unsupported) memcpy(t->unsupported, what, n + 1);
    }
}

/* Map a primitive type-keyword to its field kind/width.  Returns true and
   sets *kind if `text` is a recognized scalar primitive. */
static bool prim_kind(const char *text, rez_field_kind_t *kind) {
    if (strcasecmp(text, "byte") == 0 || strcasecmp(text, "char") == 0) {
        *kind = REZ_F_BYTE; return true;
    }
    if (strcasecmp(text, "integer") == 0 || strcasecmp(text, "word") == 0) {
        *kind = REZ_F_WORD; return true;
    }
    if (strcasecmp(text, "longint") == 0 || strcasecmp(text, "long") == 0) {
        *kind = REZ_F_LONG; return true;
    }
    return false;
}

/* Skip leading display/radix modifiers that don't affect width:
   `unsigned`, `hex`, `_mybase_`, and `_anyIdent_` base names. */
static void skip_field_modifiers(rez_parser_t *p) {
    for (;;) {
        rez_token_t *tok = rez_lexer_token(p->lexer);
        if (kw_is(tok, "unsigned") || kw_is(tok, "hex") ||
            kw_is(tok, "_mybase_") ||
            (tok->type == TOK_IDENTIFIER &&
             tok->text[0] == '_' &&
             tok->text[strlen(tok->text) - 1] == '_')) {
            rez_lexer_next(p->lexer);
            continue;
        }
        break;
    }
}

/* The `[n]` of a string or fill, after the '['.  A constant n becomes
 * fixed_len; a layout expression becomes len_expr.  Consumes the ']'. */
static bool parse_length_into(rez_parser_t *p, rez_field_t *f) {
    int64_t n;
    rez_expr_t *x;
    if (!parse_field_expr(p, &n, &x)) return false;
    if (f) {
        if (x) f->len_expr = x;
        else f->fixed_len = (int)n;
    } else {
        rez_expr_free(x);
    }
    if (rez_lexer_token(p->lexer)->type == TOK_RBRACKET)
        rez_lexer_next(p->lexer);
    return true;
}

/* fwd decl: a switch case body re-uses the field parser. */
static void parse_one_field(rez_parser_t *p, rez_template_t *t);

/* Parse a "switch { case Name: key TYPE = CONST; <fields>; ... }" construct
 * into a REZ_F_SWITCH field on t.  Each case becomes a rez_case_t whose body is
 * a sub-template beginning with a REZ_F_KEY field (the variant tag).
 *
 * MVP scope: a case body is a FLAT fieldspec the existing field parser handles
 * (scalars/enums/point/rect/pstring/fill).  A case that uses a construct the
 * encoder can't flatten here (the "optional Fields { }" wrapper, _mybase_ that
 * resolves to nothing, KeyEquiv, hex string[n], a nested array/switch) makes
 * the WHOLE switch non-encodable (t->encodable=false) — regression-safe: such
 * a type falls back to the legacy raw path exactly as before Phase 4.  The
 * lexer is left just past the switch's matching '}'. */
static void parse_switch(rez_parser_t *p, rez_template_t *t) {
    rez_lexer_next(p->lexer);                 /* consume 'switch' */
    rez_token_t *tok = rez_lexer_token(p->lexer);
    if (tok->type != TOK_LBRACE) {
        rez_mark_unsupported(t, "a fieldspec that does not open with `{`");
        return;
    }
    rez_lexer_next(p->lexer);                 /* consume switch '{' */

    rez_field_t *sw = rez_template_add_field(t, REZ_F_SWITCH);
    bool sw_ok = true;

    for (;;) {
        tok = rez_lexer_token(p->lexer);
        if (tok->type == TOK_EOF) { sw_ok = false; break; }
        if (tok->type == TOK_RBRACE) { rez_lexer_next(p->lexer); break; } /* end switch */
        if (tok->type == TOK_SEMICOLON) { rez_lexer_next(p->lexer); continue; }

        if (!kw_is(tok, "case")) { sw_ok = false; break; }
        rez_lexer_next(p->lexer);             /* consume 'case' */
        tok = rez_lexer_token(p->lexer);
        if (tok->type != TOK_IDENTIFIER) { sw_ok = false; break; }
        char *case_name = strdup(tok->text);
        rez_lexer_next(p->lexer);             /* consume case name */
        tok = rez_lexer_token(p->lexer);
        if (tok->type == TOK_COLON) rez_lexer_next(p->lexer);

        /* The case body is a sub-template, beginning with "key TYPE = CONST;" */
        rez_template_t *cb = calloc(1, sizeof(rez_template_t));
        if (cb) cb->encodable = true;
        bool case_ok = (cb != NULL);

        for (;;) {
            tok = rez_lexer_token(p->lexer);
            if (tok->type == TOK_EOF) { case_ok = false; break; }
            if (tok->type == TOK_SEMICOLON) { rez_lexer_next(p->lexer); continue; }
            /* A new 'case' or the switch '}' ends this case body. */
            if (kw_is(tok, "case") || tok->type == TOK_RBRACE) break;

            if (kw_is(tok, "key")) {
                rez_lexer_next(p->lexer);     /* consume 'key' */
                tok = rez_lexer_token(p->lexer);
                rez_field_kind_t kk;
                int kw = 2;
                if (tok->type == TOK_IDENTIFIER && prim_kind(tok->text, &kk)) {
                    kw = (kk == REZ_F_LONG) ? 4 : (kk == REZ_F_BYTE) ? 1 : 2;
                    rez_lexer_next(p->lexer); /* consume key type */
                } else { case_ok = false; break; }
                tok = rez_lexer_token(p->lexer);
                int64_t kconst = 0;
                if (tok->type == TOK_EQUALS) {
                    rez_lexer_next(p->lexer);
                    kconst = parse_expression(p);
                }
                rez_field_t *kf = cb ? rez_template_add_field(cb, REZ_F_KEY) : NULL;
                if (kf) { kf->key_width = kw; kf->default_val = kconst; }
                tok = rez_lexer_token(p->lexer);
                if (tok->type == TOK_SEMICOLON) rez_lexer_next(p->lexer);
                continue;
            }

            /* A bare nested group cannot be flattened.  `optional` groups and
             * text-macro fields (KeyEquiv) are fields (REZ-08, REZ-09). */
            if (tok->type == TOK_LBRACE) { case_ok = false; break; }

            /* A plain fielddecl (scalar/enum/point/rect/pstring/fill). */
            if (cb) {
                parse_one_field(p, cb);
                if (p->has_error || !cb->encodable) { case_ok = false; break; }
            } else { case_ok = false; break; }
        }

        /* Ledger REZ-11.  A case this compiler cannot encode no longer
         * sinks the switch (Installer.r's rPicture has ~100 opcode cases, a
         * few with $$PackedSize).  It is kept with its reason and refused
         * only when a body selects it.  Skip to the next `case` or the
         * switch's own '}'. */
        char *why = NULL;
        if (!(case_ok && cb && cb->encodable && cb->field_count > 0)) {
            why = strdup(cb && cb->unsupported ? cb->unsupported
                         : "a construct this compiler does not encode");
            p->has_error = false;
            int depth = 0;
            for (;;) {
                tok = rez_lexer_token(p->lexer);
                if (tok->type == TOK_EOF) break;
                if (depth == 0 && (kw_is(tok, "case") || tok->type == TOK_RBRACE)) break;
                if (tok->type == TOK_LBRACE) depth++;
                else if (tok->type == TOK_RBRACE) depth--;
                rez_lexer_next(p->lexer);
            }
            if (cb) { rez_template_free(cb); cb = NULL; }
        }
        if (sw) {
            rez_case_t *nc = realloc(sw->cases,
                (sw->case_count + 1) * sizeof(rez_case_t));
            if (nc) {
                sw->cases = nc;
                sw->cases[sw->case_count].name = case_name;
                sw->cases[sw->case_count].body = cb;
                sw->cases[sw->case_count].unsupported = why;
                sw->case_count++;
                cb = NULL; case_name = NULL; why = NULL;
            }
        }
        free(why);
        if (cb) { rez_template_free(cb); }
        if (case_name) free(case_name);
        if (rez_lexer_token(p->lexer)->type == TOK_EOF) { sw_ok = false; break; }
    }

    bool any_case = false;
    for (size_t c = 0; sw && c < sw->case_count; c++)
        if (sw->cases[c].body) any_case = true;
    if (!sw_ok || !sw || !any_case) {
        /* Unencodable switch: clear any error and brace-skip to the switch's
           matching '}' so the overall template still parses, then fall back. */
        rez_mark_unsupported(t, "a `switch` whose `case` arms cannot be flattened");
        p->has_error = false;
        int depth = 1;   /* we may be mid-body inside the switch '{' */
        for (;;) {
            tok = rez_lexer_token(p->lexer);
            if (tok->type == TOK_EOF) break;
            if (tok->type == TOK_LBRACE) depth++;
            else if (tok->type == TOK_RBRACE) {
                depth--;
                if (depth == 0) { rez_lexer_next(p->lexer); break; }
            }
            rez_lexer_next(p->lexer);
        }
    }
}

/* Parse one fielddecl into the template.  On encountering an unsupported
   construct (string/array/switch/label/macro/...) sets tmpl->encodable=false
   and brace/structurally-skips that fielddecl so the overall template still
   parses.  Consumes up to and including the terminating ';' for the field. */
static void parse_one_field(rez_parser_t *p, rez_template_t *t) {
    /* ---- `name:` -- a label.  Its value is the bit offset of the next byte
         laid out; it is a zero-width field of its own, and the fielddecl it
         labels follows as the next field. ---- */
    {
        rez_token_t *lt = rez_lexer_token(p->lexer);
        if (lt->type == TOK_IDENTIFIER && lt->text && !kw_is(lt, "switch")) {
            char *lname = strdup(lt->text);
            void *snap = rez_lexer_save(p->lexer);
            rez_lexer_next(p->lexer);
            if (lname && rez_lexer_token(p->lexer)->type == TOK_COLON) {
                rez_lexer_snapshot_free(snap);
                rez_lexer_next(p->lexer);                 /* consume ':' */
                if (p->elem_depth > 1) {
                    /* REZ-11 models a label once per element of the array
                     * that holds it; inside a nested array it would need an
                     * index per level. */
                    rez_mark_unsupported(t, "a label inside a nested array element "
                        "(labels are modeled one array deep)");
                    free(lname);
                    return;
                }
                rez_field_t *lf = rez_template_add_field(t, REZ_F_LABEL);
                if (lf) lf->label = lname; else free(lname);
                return;
            }
            rez_lexer_restore(p->lexer, snap);
            free(lname);
        }
    }

    skip_field_modifiers(p);
    rez_token_t *tok = rez_lexer_token(p->lexer);

    /* Ledger REZ-08: a name #defined as text stands for that text here --
     * TypesIIGS.r's `KeyEquiv` is `array[1]{ char; char; _mybase_ word;
     * _mybase_ word; }`.  Its fields are parsed from the body, as an #include
     * is, and the name (and a following ';') is consumed. */
    if (tok->type == TOK_IDENTIFIER) {
        const struct txt_macro *tm = lookup_txt_macro(p, tok->text);
        if (tm && tm->text) {
            if (p->txt_depth >= 16) {
                rez_mark_unsupported(t, "a #define fieldspec that expands into itself");
                goto skip_unsupported;
            }
            rez_lexer_t *sub = rez_lexer_create(tm->text, strlen(tm->text));
            if (!sub) { rez_mark_unsupported(t, "out of memory"); goto skip_unsupported; }
            rez_lexer_t *save = p->lexer;
            p->lexer = sub;
            p->txt_depth++;
            rez_lexer_next(p->lexer);
            for (;;) {
                rez_token_t *st = rez_lexer_token(p->lexer);
                if (st->type == TOK_EOF || p->has_error) break;
                if (st->type == TOK_SEMICOLON) { rez_lexer_next(p->lexer); continue; }
                parse_one_field(p, t);   /* consumes its fielddecl, or marks t */
                if (!t->encodable) break;
            }
            p->txt_depth--;
            p->lexer = save;
            rez_lexer_free(sub);
            rez_lexer_next(p->lexer);                  /* consume the name */
            goto finish_field;
        }
    }

    if (tok->type != TOK_IDENTIFIER) {
        /* Unexpected — give up on encoding this type, skip to ';'. */
        rez_mark_unsupported(t, "an unsupported construct in this fieldspec");
        while (tok->type != TOK_SEMICOLON && tok->type != TOK_RBRACE &&
               tok->type != TOK_EOF) {
            rez_lexer_next(p->lexer);
            tok = rez_lexer_token(p->lexer);
        }
        if (tok->type == TOK_SEMICOLON) rez_lexer_next(p->lexer);
        return;
    }

    /* ---- switch { case ... } (discriminated union, Phase 4) ---- */
    if (kw_is(tok, "switch")) {
        parse_switch(p, t);
        /* parse_switch consumes through the switch '}'; no trailing ';' to eat
           here (a switch decl in TypesIIGS.r ends "}; };" — the outer ';' is
           handled by the template loop).  Skip an optional ';'. */
        tok = rez_lexer_token(p->lexer);
        if (tok->type == TOK_SEMICOLON) rez_lexer_next(p->lexer);
        return;
    }

    /* ---- point / rect ---- */
    if (kw_is(tok, "point") || kw_is(tok, "rect")) {
        rez_field_kind_t k = kw_is(tok, "point") ? REZ_F_POINT : REZ_F_RECT;
        rez_template_add_field(t, k);
        rez_lexer_next(p->lexer);
        goto finish_field;
    }

    /* ---- pstring[n] ---- */
    if (kw_is(tok, "pstring")) {
        rez_field_t *f = rez_template_add_field(t, REZ_F_PSTRING);
        rez_lexer_next(p->lexer);
        tok = rez_lexer_token(p->lexer);
        if (tok->type == TOK_LBRACKET) {
            rez_lexer_next(p->lexer);
            if (!parse_length_into(p, f)) return;
        }
        goto finish_field;
    }

    /* ---- cstring[n] / string[n].  Ledger REZ-01.  `wstring` is
         deliberately NOT here: it is a word-length-prefixed form and its
         framing (prefix width and byte order) is not something to guess
         at, so it stays in the refused set and says so by name. ---- */
    /* ---- wstring.  Ledger REZ-17: measured on Apple's Installer
         rDiskNames (2-byte LE count, then the characters).  wstring[n] is
         not measured and stays refused. ---- */
    if (kw_is(tok, "wstring")) {
        rez_lexer_next(p->lexer);
        tok = rez_lexer_token(p->lexer);
        if (tok->type == TOK_LBRACKET) {
            rez_mark_unsupported(t, "a fixed-length wstring[n]");
            goto skip_unsupported;
        }
        rez_template_add_field(t, REZ_F_WSTRING);
        goto finish_field;
    }

    if (kw_is(tok, "cstring") || kw_is(tok, "string")) {
        rez_field_t *f = rez_template_add_field(t,
            kw_is(tok, "cstring") ? REZ_F_CSTRING : REZ_F_STRING);
        rez_lexer_next(p->lexer);
        tok = rez_lexer_token(p->lexer);
        if (tok->type == TOK_LBRACKET) {
            rez_lexer_next(p->lexer);
            if (!parse_length_into(p, f)) return;
        }
        goto finish_field;
    }

    /* ---- fill {byte|word|long}[n] ---- */
    if (kw_is(tok, "fill")) {
        rez_lexer_next(p->lexer);
        tok = rez_lexer_token(p->lexer);
        int unit = 1;
        if (kw_is(tok, "word") || kw_is(tok, "integer")) unit = 2;
        else if (kw_is(tok, "long") || kw_is(tok, "longint")) unit = 4;
        else unit = 1; /* byte / default */
        if (tok->type == TOK_IDENTIFIER) rez_lexer_next(p->lexer);
        rez_field_t *f = rez_template_add_field(t, REZ_F_FILL);
        if (f) { f->count_width = unit; f->fixed_len = unit; }   /* no [n]: one unit */
        tok = rez_lexer_token(p->lexer);
        if (tok->type == TOK_LBRACKET) {
            rez_lexer_next(p->lexer);
            if (!parse_length_into(p, f)) return;
            if (f && !f->len_expr) f->fixed_len *= unit;   /* the count was folded */
        }
        goto finish_field;
    }

    /* ---- array [NAME] { fieldspec... }  /  wide array [NAME] { ... } ----
       A repeated-element group.  The element fieldspec is parsed into a nested
       template (f->elem); the encoder walks it once per body element.  Both
       "array" and "wide array" encode identically (wide only changes DeRez
       display).  The fixed-count "array[n]{...}" form (e.g. KeyEquiv) and the
       count-bearing variants stay Phase-4 — we mark non-encodable and skip. */
    if (kw_is(tok, "array") ||
        (kw_is(tok, "wide") )) {
        if (kw_is(tok, "wide")) {
            rez_lexer_next(p->lexer);          /* consume 'wide' */
            tok = rez_lexer_token(p->lexer);
            if (!kw_is(tok, "array")) {         /* "wide" not followed by array */
                rez_mark_unsupported(t, "an unsupported construct in this fieldspec");
                goto skip_unsupported;
            }
        }
        rez_lexer_next(p->lexer);              /* consume 'array' */
        tok = rez_lexer_token(p->lexer);

        /* "array[n]": exactly n elements (REZ-08; KeyEquiv is array[1]). */
        long fixed_count = 0;
        if (tok->type == TOK_LBRACKET) {
            rez_lexer_next(p->lexer);          /* consume '[' */
            int64_t n = parse_expression(p);
            if (p->has_error || n < 1 || n > 100000 ||
                rez_lexer_token(p->lexer)->type != TOK_RBRACKET) {
                p->has_error = false;
                rez_mark_unsupported(t, "an array[n] whose count is not a constant from 1 up");
                goto skip_unsupported;
            }
            rez_lexer_next(p->lexer);          /* consume ']' */
            fixed_count = (long)n;
            tok = rez_lexer_token(p->lexer);
        }

        rez_field_t *af = rez_template_add_field(t, REZ_F_ARRAY);
        if (af) af->array_fixed = fixed_count;
        /* Optional array NAME (an identifier NOT followed by ':' — a label
           like "startOneDoc:" is part of the element body, not the name). */
        if (tok->type == TOK_IDENTIFIER) {
            if (af) af->array_name = strdup(tok->text);
            rez_lexer_next(p->lexer);
            tok = rez_lexer_token(p->lexer);
        }
        if (tok->type != TOK_LBRACE) { t->encodable = false; goto skip_unsupported; }
        rez_lexer_next(p->lexer);              /* consume '{' (array depth 1) */

        /* Parse the element fieldspec into a sub-template.  The element body
           may contain constructs the encoder can't handle (labels, nested
           arrays, $$ArrayIndex, optional groups, bracket-indexed exprs that
           make parse_expression error).  Parse DEFENSIVELY: bound everything
           to the array's brace depth, and on ANY error or unsupported field,
           recover by clearing the error, marking the type non-encodable, and
           brace-skipping to the array's matching '}'. */
        rez_template_t *elem = calloc(1, sizeof(rez_template_t));
        if (elem) elem->encodable = true;
        bool elem_ok = true;
        p->elem_depth++;
        for (;;) {
            tok = rez_lexer_token(p->lexer);
            if (tok->type == TOK_EOF) { elem_ok = false; break; }
            if (tok->type == TOK_RBRACE) break;   /* end of array body */
            if (tok->type == TOK_SEMICOLON) { rez_lexer_next(p->lexer); continue; }
            /* A nested '{' (nested array / optional / switch case) means the
               element is more complex than the flat encoder handles. */
            if (tok->type == TOK_LBRACE) { elem_ok = false; break; }
            if (elem) parse_one_field(p, elem);
            else rez_lexer_next(p->lexer);
            if (p->has_error || (elem && !elem->encodable)) { elem_ok = false; break; }
        }
        p->elem_depth--;

        if (af) af->elem = elem;
        else { rez_template_free(elem); elem = NULL; }

        if (!elem_ok || !elem || !elem->encodable || elem->field_count == 0) {
            /* Unsupported element: clear any error and brace-skip the rest of
               the array body so the overall template still parses.  Name what
               the element hit when it said so. */
            rez_mark_unsupported(t, elem && elem->unsupported
                                    ? elem->unsupported
                                    : "an unsupported construct in this fieldspec");
            p->has_error = false;
            int depth = 1;   /* we're inside the array's '{' */
            for (;;) {
                tok = rez_lexer_token(p->lexer);
                if (tok->type == TOK_EOF) break;
                if (tok->type == TOK_LBRACE) depth++;
                else if (tok->type == TOK_RBRACE) {
                    depth--;
                    if (depth == 0) { rez_lexer_next(p->lexer); break; }
                }
                rez_lexer_next(p->lexer);
            }
            goto finish_field;
        }

        if (rez_lexer_token(p->lexer)->type == TOK_RBRACE) rez_lexer_next(p->lexer);
        goto finish_field;
    }

    /* ---- ReverseBytes { fieldspec... } ----
       The enclosed fields are one flat group whose bytes are written in
       reverse order.  Like an array element it is a sub-template; unlike one
       it occurs exactly once, so labels and computed fields keep no per-element
       meaning problem -- but they would have to be reversed with the rest, so
       the group takes only plain data fields. */
    /* ---- optional [NAME] { fieldspec... } (REZ-09) ----
       TypesIIGS.r's rControlTemplate variants: the body gives a leading run
       of the group's fields, and $$optionalcount(NAME) is how many. */
    if (kw_is(tok, "optional")) {
        rez_lexer_next(p->lexer);                      /* consume 'optional' */
        tok = rez_lexer_token(p->lexer);
        char *oname = NULL;
        if (tok->type == TOK_IDENTIFIER) {
            oname = strdup(tok->text);
            rez_lexer_next(p->lexer);
            tok = rez_lexer_token(p->lexer);
        }
        if (tok->type != TOK_LBRACE) {
            free(oname);
            rez_mark_unsupported(t, "an optional group without a `{` fieldspec");
            goto skip_unsupported;
        }
        rez_lexer_next(p->lexer);                      /* consume '{' */
        rez_field_t *of = rez_template_add_field(t, REZ_F_OPTIONAL);
        rez_template_t *elem = calloc(1, sizeof(rez_template_t));
        if (elem) elem->encodable = true;
        bool elem_ok = elem != NULL;
        while (elem_ok) {
            tok = rez_lexer_token(p->lexer);
            if (tok->type == TOK_EOF) { elem_ok = false; break; }
            if (tok->type == TOK_RBRACE) break;
            if (tok->type == TOK_SEMICOLON) { rez_lexer_next(p->lexer); continue; }
            if (tok->type == TOK_LBRACE) { elem_ok = false; break; }
            parse_one_field(p, elem);
            if (p->has_error || !elem->encodable) { elem_ok = false; break; }
        }
        for (size_t i = 0; elem_ok && i < elem->field_count; i++) {
            rez_field_kind_t ek = elem->fields[i].kind;
            /* A field the body cannot leave off one at a time. */
            if (ek == REZ_F_SWITCH || ek == REZ_F_LABEL || ek == REZ_F_KEY ||
                ek == REZ_F_BITS || ek == REZ_F_OPTIONAL || elem->fields[i].expr)
                elem_ok = false;
        }
        bool opt_ok = of && elem_ok && elem && elem->field_count > 0;
        if (!opt_ok)
            rez_mark_unsupported(t, elem && elem->unsupported
                                    ? elem->unsupported
                                    : "an optional group holding a field that cannot be left off");
        if (of) { of->elem = elem; of->array_name = oname; }
        else { rez_template_free(elem); free(oname); }
        if (!opt_ok) {
            p->has_error = false;
            int depth = 1;
            for (;;) {
                tok = rez_lexer_token(p->lexer);
                if (tok->type == TOK_EOF) break;
                if (tok->type == TOK_LBRACE) depth++;
                else if (tok->type == TOK_RBRACE && --depth == 0) { rez_lexer_next(p->lexer); break; }
                rez_lexer_next(p->lexer);
            }
            goto finish_field;
        }
        if (rez_lexer_token(p->lexer)->type == TOK_RBRACE) rez_lexer_next(p->lexer);
        goto finish_field;
    }

    if (kw_is(tok, "ReverseBytes")) {
        rez_lexer_next(p->lexer);                      /* consume the keyword */
        tok = rez_lexer_token(p->lexer);
        if (tok->type != TOK_LBRACE) {
            rez_mark_unsupported(t, "ReverseBytes without a `{` fieldspec");
            goto skip_unsupported;
        }
        rez_lexer_next(p->lexer);                      /* consume '{' */
        rez_field_t *rf = rez_template_add_field(t, REZ_F_REVERSE);
        rez_template_t *elem = calloc(1, sizeof(rez_template_t));
        if (elem) elem->encodable = true;
        bool elem_ok = elem != NULL;
        p->elem_depth++;
        while (elem_ok) {
            tok = rez_lexer_token(p->lexer);
            if (tok->type == TOK_EOF) { elem_ok = false; break; }
            if (tok->type == TOK_RBRACE) break;
            if (tok->type == TOK_SEMICOLON) { rez_lexer_next(p->lexer); continue; }
            if (tok->type == TOK_LBRACE) { elem_ok = false; break; }
            parse_one_field(p, elem);
            if (p->has_error || !elem->encodable) { elem_ok = false; break; }
        }
        p->elem_depth--;
        bool plain = elem_ok && elem->field_count > 0;
        for (size_t i = 0; plain && i < elem->field_count; i++) {
            rez_field_kind_t ek = elem->fields[i].kind;
            if (ek == REZ_F_ARRAY || ek == REZ_F_SWITCH || ek == REZ_F_LABEL ||
                ek == REZ_F_KEY || ek == REZ_F_REVERSE) plain = false;
        }
        if (rf) rf->elem = elem; else rez_template_free(elem);
        if (!plain) {
            rez_mark_unsupported(t, elem && elem->unsupported
                                    ? elem->unsupported
                                    : "a ReverseBytes group that holds more than plain data fields");
            p->has_error = false;
            int depth = 1;
            for (;;) {
                tok = rez_lexer_token(p->lexer);
                if (tok->type == TOK_EOF) break;
                if (tok->type == TOK_LBRACE) depth++;
                else if (tok->type == TOK_RBRACE && --depth == 0) { rez_lexer_next(p->lexer); break; }
                rez_lexer_next(p->lexer);
            }
            goto finish_field;
        }
        if (rez_lexer_token(p->lexer)->type == TOK_RBRACE) rez_lexer_next(p->lexer);
        goto finish_field;
    }

    /* ---- scalar primitive: byte/char/integer/word/longint, bitstring[n] ---- */
    {
        rez_field_kind_t k;
        bool is_bits = kw_is(tok, "bitstring");
        if (is_bits || prim_kind(tok->text, &k)) {
            rez_field_t *f = rez_template_add_field(t, is_bits ? REZ_F_BITS : k);
            if (f && !is_bits && strcasecmp(tok->text, "char") == 0)
                f->is_char = true;
            rez_lexer_next(p->lexer);
            tok = rez_lexer_token(p->lexer);
            if (is_bits) {
                if (tok->type != TOK_LBRACKET) {
                    rez_mark_unsupported(t, "bitstring without a [n] width");
                    goto skip_unsupported;
                }
                rez_lexer_next(p->lexer);
                if (!parse_length_into(p, f)) return;
                if (f) {
                    int w = f->fixed_len;
                    bool computed = f->len_expr != NULL;
                    f->fixed_len = 0;
                    if (computed || w < 1 || w > 32) {
                        rez_mark_unsupported(t, computed
                            ? "a bitstring whose width is an expression"
                            : "a bitstring width outside 1..32");
                        goto finish_field;
                    }
                    f->bit_width = w;
                }
                tok = rez_lexer_token(p->lexer);
            }

            /* Named-enum list: "integer a, b, c = val;" — collect names. */
            if (f && tok->type == TOK_IDENTIFIER) {
                /* This is an enum-name list, not another field, because a
                   bare primitive field would be terminated by ';'. */
                for (;;) {
                    tok = rez_lexer_token(p->lexer);
                    if (tok->type != TOK_IDENTIFIER) break;
                    const struct enum_macro *em = lookup_enum_macro(p, tok->text);
                    if (em) {
                        /* A #define'd name list stands for its names. */
                        for (size_t k = 0; k < em->count; k++) {
                            rez_enum_val_t *tmp = realloc(f->enums,
                                (f->enum_count + 1) * sizeof(rez_enum_val_t));
                            if (!tmp) break;
                            f->enums = tmp;
                            f->enums[f->enum_count].name = strdup(em->vals[k].name);
                            f->enums[f->enum_count].value = em->vals[k].value;
                            f->enum_count++;
                        }
                        rez_lexer_next(p->lexer);
                        tok = rez_lexer_token(p->lexer);
                        if (tok->type == TOK_COMMA) { rez_lexer_next(p->lexer); continue; }
                        break;
                    }
                    /* Append enum name (value assigned below or sequential). */
                    rez_enum_val_t *tmp = realloc(f->enums,
                        (f->enum_count + 1) * sizeof(rez_enum_val_t));
                    if (tmp) {
                        f->enums = tmp;
                        f->enums[f->enum_count].name = strdup(tok->text);
                        f->enums[f->enum_count].value = (int64_t)f->enum_count;
                        f->enum_count++;
                    }
                    rez_lexer_next(p->lexer);
                    tok = rez_lexer_token(p->lexer);
                    if (tok->type == TOK_EQUALS) {
                        rez_lexer_next(p->lexer);
                        int64_t v = parse_expression(p);
                        if (f->enum_count) f->enums[f->enum_count - 1].value = v;
                        tok = rez_lexer_token(p->lexer);
                    }
                    if (tok->type == TOK_COMMA) {
                        rez_lexer_next(p->lexer);
                        continue;
                    }
                    break;
                }
                goto finish_field;
            }

            /* Defaulted field: "integer = EXPR;".  A constant is folded now
               and may be overridden by the body; an expression over labels,
               array counts or the image makes a COMPUTED field, evaluated by
               the encoder once the layout exists. */
            if (f && tok->type == TOK_EQUALS) {
                rez_lexer_next(p->lexer);
                int64_t dv;
                rez_expr_t *dx;
                if (!parse_field_expr(p, &dv, &dx)) return;
                if (dx) f->expr = dx;
                else { f->has_default = true; f->default_val = dv; }
            }
            goto finish_field;
        }
    }

    /* ---- anything else (string/cstring/wstring/switch/bitstring/label/
            macro/...) is unsupported by the encoder.  Ledger REZ-01: name it
            and skip this fielddecl structurally. ---- */
    rez_mark_unsupported(t, tok && tok->text && tok->text[0]
                            ? tok->text
                            : "an unrecognised field declaration");
skip_unsupported:
    rez_mark_unsupported(t, "an unsupported field declaration");
    {
        int depth = 0;
        for (;;) {
            tok = rez_lexer_token(p->lexer);
            if (tok->type == TOK_EOF) break;
            if (tok->type == TOK_LBRACE) depth++;
            else if (tok->type == TOK_RBRACE) {
                if (depth == 0) break;   /* end of template */
                depth--;
            } else if (tok->type == TOK_SEMICOLON && depth == 0) {
                rez_lexer_next(p->lexer);
                return;
            }
            rez_lexer_next(p->lexer);
        }
        return;
    }

finish_field:
    tok = rez_lexer_token(p->lexer);
    if (tok->type == TOK_SEMICOLON) rez_lexer_next(p->lexer);
}

/* Labels a template defines, then a check that every identifier its layout
 * expressions use is one of them.  A label may come AFTER its use, so this runs
 * once the whole fieldspec is read; it keeps a typo'd name an error at the
 * declaration instead of at the first resource that happens to use it. */
typedef struct { const char **n; size_t count, cap; } lblset_t;

static void collect_labels(const rez_template_t *t, lblset_t *ls) {
    for (size_t i = 0; t && i < t->field_count; i++) {
        const rez_field_t *f = &t->fields[i];
        if (f->kind == REZ_F_LABEL && f->label) {
            if (ls->count >= ls->cap) {
                size_t nc = ls->cap ? ls->cap * 2 : 8;
                const char **g = (const char **)realloc((void *)ls->n, nc * sizeof(char *));
                if (!g) return;
                ls->n = g; ls->cap = nc;
            }
            ls->n[ls->count++] = f->label;
        }
        collect_labels(f->elem, ls);
        for (size_t c = 0; c < f->case_count; c++) collect_labels(f->cases[c].body, ls);
    }
}

static bool check_expr_names(rez_parser_t *p, const rez_expr_t *x, const lblset_t *ls) {
    for (size_t i = 0; x && i < x->count; i++) {
        const rez_etok_t *e = &x->toks[i];
        if (e->type != TOK_IDENTIFIER || !e->text || e->raw_name) continue;
        if (e->text[0] == '$' && e->text[1] == '$') continue;
        bool found = false;
        for (size_t k = 0; k < ls->count && !found; k++)
            found = strcasecmp(ls->n[k], e->text) == 0;
        if (!found) {
            parser_error(p, "Undefined identifier '%s' at line %d (it is "
                            "neither a #define nor a label of this type; "
                            "refusing to guess)", e->text, e->line);
            return false;
        }
    }
    return true;
}

static bool check_template_names(rez_parser_t *p, const rez_template_t *t,
                                 const lblset_t *ls) {
    for (size_t i = 0; t && i < t->field_count; i++) {
        const rez_field_t *f = &t->fields[i];
        if (!check_expr_names(p, f->expr, ls) ||
            !check_expr_names(p, f->len_expr, ls) ||
            !check_template_names(p, f->elem, ls)) return false;
        for (size_t c = 0; c < f->case_count; c++)
            if (!check_template_names(p, f->cases[c].body, ls)) return false;
    }
    return true;
}

static bool parse_type_decl(rez_parser_t *p) {
    rez_lexer_next(p->lexer); /* consume 'type' */
    rez_token_t *tok = rez_lexer_token(p->lexer);

    char *type_name = NULL;
    uint16_t type_value = 0;          /* REZ-04: the template's key */
    if (tok->type == TOK_IDENTIFIER) {
        type_value = resolve_type_name(p, tok->text);
        if (type_value == 0) {
            parser_error(p, "type '%s' at line %d has no value: a IIGS resource "
                            "type is a number (#define it)", tok->text, tok->line);
            return false;
        }
        type_name = strdup(tok->text);
        rez_lexer_next(p->lexer);
    } else if (tok->type == TOK_NUMBER) {
        /* Ledger REZ-01: a `type 'xxxx' { ... }` declaration whose name is
         * a 3- or 4-character literal cannot be attached -- the type it
         * names is not representable -- and the template was silently
         * parsed and freed as "unattached".  Refuse it for the same reason
         * the resource form is refused, rather than accept a declaration
         * that can never apply to anything. */
        uint16_t probe = 0;
        if (!resource_type_16(p, tok, &probe)) { free(type_name); return false; }
        type_value = probe;
        rez_lexer_next(p->lexer);
    }

    /* Parse template body { fielddecl; ... } into a field list.  If any
       fielddecl is unsupported, encodable is cleared but the body is still
       consumed structurally (so the whole template parses end-to-end and
       the resource path falls back to the raw heuristic). */
    rez_template_t *tmpl = NULL;
    tok = rez_lexer_token(p->lexer);
    if (tok->type == TOK_LBRACE) {
        tmpl = calloc(1, sizeof(rez_template_t));
        if (tmpl) tmpl->encodable = true;
        rez_lexer_next(p->lexer); /* consume '{' */
        for (;;) {
            tok = rez_lexer_token(p->lexer);
            if (tok->type == TOK_EOF) break;
            if (tok->type == TOK_RBRACE) break;
            if (tok->type == TOK_SEMICOLON) { rez_lexer_next(p->lexer); continue; }
            if (tmpl) parse_one_field(p, tmpl);
            else rez_lexer_next(p->lexer);
            if (p->has_error) break;
        }
        if (rez_lexer_token(p->lexer)->type == TOK_RBRACE) {
            rez_lexer_next(p->lexer);
        }
    }

    /* A template with zero fields (e.g. failed parse) is not encodable. */
    if (tmpl && tmpl->field_count == 0)
        rez_mark_unsupported(tmpl, "a fieldspec with no encodable fields");

    if (tmpl && tmpl->encodable && !p->has_error) {
        lblset_t ls = { NULL, 0, 0 };
        collect_labels(tmpl, &ls);
        check_template_names(p, tmpl, &ls);
        free((void *)ls.n);
    }

    /* Attach the template to its type number (REZ-04). */
    if (type_value && tmpl) {
        attach_type_template(p, type_value, tmpl);
        tmpl = NULL;
    }
    rez_template_free(tmpl); /* unattached -> free */
    free(type_name);

    /* Optional trailing ; */
    tok = rez_lexer_token(p->lexer);
    if (tok->type == TOK_SEMICOLON) rez_lexer_next(p->lexer);

    return !p->has_error;
}

/*===========================================================================
 * Include File Handling
 *===========================================================================*/

/* MPW/HFS was case-insensitive, so legacy IIgs .r sources reference the
   same header as "typesiigs.r", "TypesIIGS.r", or "TypesIIgs.r".  On a
   case-sensitive filesystem the exact-name fopen misses; fall back to a
   directory scan with strcasecmp before giving up. */
static char* try_case_insensitive_open(const char *dir, const char *filename) {
    DIR *d = opendir(dir);
    if (!d) return NULL;
    struct dirent *entry;
    char *result = NULL;
    while ((entry = readdir(d)) != NULL) {
        if (strcasecmp(entry->d_name, filename) == 0) {
            char path[512];
            snprintf(path, sizeof(path), "%s/%s", dir, entry->d_name);
            result = strdup(path);
            break;
        }
    }
    closedir(d);
    return result;
}

/* Ledger REZ-18.  An MPW path: a leading colon is the current folder, `:`
 * separates folders, and each further leading colon goes up one
 * (`::x` is ../x).  A.U.G/Finder/main.rez:107 reads
 * ":KeyboardNav:KeyboardNavRsrc".  A name with no leading colon and fewer than
 * two colons (a host path, a drive spec such as C:/x) is left alone.  Same rule
 * as asmiigs filestack.c convert_prodos_path. */
static void mpw_to_host_path(const char *src, char *dst, size_t dst_size) {
    int colons = 0;
    for (const char *q = src; *q; q++) if (*q == ':') colons++;
    bool drive = src[0] && src[1] == ':' && (src[2] == '/' || src[2] == '\\');
    if (!(src[0] == ':' || (colons >= 2 && !drive))) {
        snprintf(dst, dst_size, "%s", src);
        return;
    }
    size_t di = 0;
    const char *s = src;
    int lead = 0;
    while (s[lead] == ':') lead++;
    s += lead;
    for (int i = 0; i < lead - 1 && di + 4 < dst_size; i++) {
        dst[di++] = '.'; dst[di++] = '.'; dst[di++] = '/';
    }
    for (; *s && di + 1 < dst_size; s++)
        dst[di++] = (*s == ':') ? '/' : *s;
    dst[di] = '\0';
}

static char* find_include_file(rez_parser_t *p, const char *mpw_name) {
    char host_name[1024];
    mpw_to_host_path(mpw_name, host_name, sizeof(host_name));
    const char *filename = host_name;
    /* Try current directory first */
    FILE *f = fopen(filename, "r");
    if (f) {
        fclose(f);
        return strdup(filename);
    }

    /* Try include paths (exact name) */
    for (int i = 0; i < p->options->include_count; i++) {
        char path[1024];
        int pn = snprintf(path, sizeof(path), "%s/%s", p->options->include_paths[i], filename);
        if (pn < 0 || (size_t)pn >= sizeof(path))
            continue;   /* EXT-07: never open a cut include path */
        f = fopen(path, "r");
        if (f) {
            fclose(f);
            return strdup(path);
        }
    }

    /* Case-insensitive fallback through include paths */
    for (int i = 0; i < p->options->include_count; i++) {
        char *match = try_case_insensitive_open(p->options->include_paths[i], filename);
        if (match) return match;
    }

    return NULL;
}

#define REZ_MAX_INCLUDE_DEPTH 32

/* `read 'TYPE' (id[, name][, attrs]) "file";`  Ledger REZ-01.
 *
 * MPW Rez's two raw-resource forms are `data` (body is literal data) and `read`
 * (body is the contents of a file).  Both were LEXED -- `TOK_DATA` and
 * `TOK_READ` exist in the lexer and are `#define`d in this file -- and then
 * referenced nowhere, so the top-level loop's "skip unknown tokens" branch
 * swallowed them.  `data rTest (1) { $"AABBCC" };` compiled ZERO resources and
 * exited 0.
 *
 * `data` needs no code of its own: its syntax is `resource`'s, and a type with
 * no template already takes the raw path.  It is dispatched to parse_resource.
 * `read` differs only in the body, so it is a small function.
 */
static bool parse_read_resource(rez_parser_t *p) {
    rez_lexer_next(p->lexer);   /* consume 'read' */

    rez_token_t *tok = rez_lexer_token(p->lexer);
    uint16_t type = 0;
    if (tok->type == TOK_IDENTIFIER) {
        type = resolve_type_name(p, tok->text);   /* REZ-04 */
        if (type == 0) {
            parser_error(p, "Unknown resource type '%s' at line %d (no #define "
                            "gives it a value)", tok->text, tok->line);
            return false;
        }
        rez_lexer_next(p->lexer);
    } else if (tok->type == TOK_NUMBER) {
        if (!resource_type_16(p, tok, &type)) return false;   /* REZ-01 */
        rez_lexer_next(p->lexer);
    } else {
        parser_error(p, "Expected resource type after 'read'");
        return false;
    }

    if (!expect(p, TOK_LPAREN)) return false;
    tok = rez_lexer_token(p->lexer);
    if (tok->type != TOK_NUMBER) {
        parser_error(p, "Expected resource ID after 'read %s ('",
                     rez_type_name(type));
        return false;
    }
    uint32_t id = (uint32_t)tok->value;
    rez_lexer_next(p->lexer);

    /* Optional , "name" and , attributes -- accepted and, for the name, kept. */
    char *name = NULL;
    uint16_t attr = 0;
    while (rez_lexer_token(p->lexer)->type == TOK_COMMA) {
        rez_lexer_next(p->lexer);
        tok = rez_lexer_token(p->lexer);
        if (tok->type == TOK_STRING) {
            free(name);
            name = tok->text ? strdup(tok->text) : NULL;
            rez_lexer_next(p->lexer);
        } else if (tok->type == TOK_IDENTIFIER) {
            /* REZ-13: the attributes were read past and attr stayed 0. */
            if (!parse_attr_name(p, tok, &attr)) { free(name); return false; }
            rez_lexer_next(p->lexer);
        } else if (tok->type == TOK_NUMBER) {
            attr |= (uint16_t)tok->value;
            rez_lexer_next(p->lexer);
        } else {
            break;
        }
    }
    if (!expect(p, TOK_RPAREN)) { free(name); return false; }

    tok = rez_lexer_token(p->lexer);
    if (tok->type != TOK_STRING) {
        parser_error(p, "Expected a filename string after 'read %s (%u)'",
                     rez_type_name(type), (unsigned)id);
        free(name);
        return false;
    }

    char *path = find_include_file(p, tok->text);
    if (!path) {
        /* Loud, and naming the file.  A `read` whose file is missing used to
         * produce nothing at all, which is the defect this closes -- silently
         * emitting an empty resource instead would be the same defect. */
        parser_error(p, "Cannot find file for 'read': %s", tok->text);
        free(name);
        return false;
    }

    FILE *f = fopen(path, "rb");
    if (!f) {
        parser_error(p, "Cannot open file for 'read': %s", path);
        free(path);
        free(name);
        return false;
    }
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (size < 0) {
        fclose(f);
        parser_error(p, "Cannot size file for 'read': %s", path);
        free(path);
        free(name);
        return false;
    }
    uint8_t *data = NULL;
    if (size > 0) {
        data = (uint8_t *)malloc((size_t)size);
        if (!data) {
            fclose(f);
            free(path);
            free(name);
            return false;
        }
        if (fread(data, 1, (size_t)size, f) != (size_t)size) {
            fclose(f);
            parser_error(p, "Short read on 'read' file: %s", path);
            free(data);
            free(path);
            free(name);
            return false;
        }
    }
    fclose(f);
    free(path);

    rez_lexer_next(p->lexer);   /* consume the filename */
    if (rez_lexer_token(p->lexer)->type == TOK_SEMICOLON) {
        rez_lexer_next(p->lexer);
    }

    bool ok = rez_add_resource(p->rf, type, id, name, attr, data,
                               (size_t)size);
    if (!ok) {
        parser_error(p, "%s", p->rf->error ? p->rf->error
                                           : "duplicate resource");
    }
    free(data);
    free(name);
    return ok;
}

static bool parse_include(rez_parser_t *p) {
    rez_lexer_next(p->lexer); /* consume '#include' or 'include' */

    rez_token_t *tok = rez_lexer_token(p->lexer);
    if (tok->type != TOK_STRING) {
        parser_error(p, "Expected filename after include");
        return false;
    }

    /* R2-4: cap include nesting so a self/cyclic #include cannot recurse
     * parse_include unboundedly and overflow the C stack. */
    if (p->include_depth >= REZ_MAX_INCLUDE_DEPTH) {
        parser_error(p, "Include nesting too deep (max %d) at: %s",
                     REZ_MAX_INCLUDE_DEPTH, tok->text);
        return false;
    }

    char *path = find_include_file(p, tok->text);
    if (!path) {
        parser_error(p, "Cannot find include file: %s", tok->text);
        return false;
    }

    /* Read and parse include file */
    FILE *f = fopen(path, "rb");
    if (!f) {
        free(path);
        parser_error(p, "Cannot open include file: %s", tok->text);
        return false;
    }

    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);

    /* R2-2: ftell returns -1 for a directory/unseekable include target. Bail
     * BEFORE malloc(0)/fread((size_t)-1) wild-writes the heap. */
    if (size < 0) {
        fclose(f);
        free(path);
        parser_error(p, "Cannot determine include file size "
                     "(not a regular file?): %s", tok->text);
        return false;
    }

    char *content = malloc(size + 1);
    if (!content) {
        fclose(f);
        free(path);
        parser_error(p, "Out of memory reading include file: %s", tok->text);
        return false;
    }
    size_t bytes_read = fread(content, 1, size, f);
    fclose(f);
    if ((long)bytes_read != size) {
        free(content);
        free(path);
        parser_error(p, "Read error on include file: %s", tok->text);
        return false;
    }
    content[size] = '\0';

    /* Create nested parser */
    rez_lexer_t *inc_lexer = rez_lexer_create(content, size);
    rez_lexer_t *save_lexer = p->lexer;
    /* REZ-12: the included file sees the names defined so far. */
    rez_lexer_copy_defines(inc_lexer, save_lexer);
    p->lexer = inc_lexer;
    p->include_depth++;     /* R2-4 */
    rez_lexer_next(p->lexer);

    /* Parse include file */
    while (!p->has_error) {
        tok = rez_lexer_token(p->lexer);
        if (tok->type == TOK_EOF) break;

        /* Ledger REZ-01.  TOK_ERROR was #defined and never tested, so a
         * malformed literal (`$_12`, a bare `0x`) fell into the
         * skip-unknown-tokens branch below and vanished.  The lexer had
         * already decided the input was wrong; nothing acted on it. */
        if (tok->type == TOK_ERROR) {
            parser_error(p,
                         "Malformed numeric literal at line %d (a prefix "
                         "such as $, 0x or 0b with no digits after it is "
                         "not a number)", tok->line);
            break;
        }

        if (tok->type == TOK_RESOURCE) {
            if (!parse_resource(p)) break;
        } else if (tok->type == TOK_DATA) {
            /* REZ-05: an included file's `data` and `read` were skipped as
             * unknown tokens, dropping the resource with rc 0. */
            p->data_stmt = true;
            bool ok = parse_resource(p);
            p->data_stmt = false;
            if (!ok) break;
        } else if (tok->type == TOK_READ) {
            if (!parse_read_resource(p)) break;
        } else if (tok->type == TOK_INCLUDE) {
            if (!parse_include(p)) break;
        } else if (tok->type == TOK_TYPE) {
            if (!parse_type_decl(p)) break;
        } else if (tok->type == TOK_DEFINE) {
            if (!parse_define_decl(p)) break;
        } else {
            rez_lexer_next(p->lexer);
        }
    }

    /* Restore */
    p->include_depth--;     /* R2-4 */
    p->lexer = save_lexer;
    /* REZ-12: and the includer keeps what the included file defined. */
    rez_lexer_copy_defines(save_lexer, inc_lexer);
    rez_lexer_free(inc_lexer);
    free(content);
    free(path);

    rez_lexer_next(p->lexer); /* consume filename */
    return !p->has_error;
}

/*===========================================================================
 * Main Parse Function
 *===========================================================================*/

bool rez_parse(rez_file_t *rf, const char *source, size_t length,
               const rez_options_t *options) {
    rez_parser_t parser = {
        .lexer = rez_lexer_create(source, length),
        .rf = rf,
        .options = options,
        .has_error = false
    };

    if (!parser.lexer) {
        free(rf->error);
        rf->error = strdup("Failed to create lexer");
        return false;
    }

    rez_lexer_next(parser.lexer);

    while (!parser.has_error) {
        rez_token_t *tok = rez_lexer_token(parser.lexer);

        if (tok->type == TOK_EOF) break;
        /* NOT checked here.  The top-level loop also sees the tokens a
         * `#define` line is built from, and the lexer classifies some of
         * those as TOK_ERROR, so rejecting at file scope breaks a valid
         * `#define kAnswer 42`.  The check lives where the defect lives --
         * inside a resource body, where a malformed literal becomes emitted
         * bytes.  Widening it needs the `#define` lexing cleaned up first. */

        if (tok->type == TOK_RESOURCE) {
            if (!parse_resource(&parser)) break;
        } else if (tok->type == TOK_DATA) {
            /* Ledger REZ-01: `data` is `resource` with a raw body, and a
             * type with no template already takes the raw path.  It was
             * lexed and then dropped by the skip-unknown branch below,
             * compiling ZERO resources with rc 0.  REZ-05: and the raw
             * path must be taken even when the type HAS a template. */
            parser.data_stmt = true;
            bool ok = parse_resource(&parser);
            parser.data_stmt = false;
            if (!ok) break;
        } else if (tok->type == TOK_READ) {
            if (!parse_read_resource(&parser)) break;
        } else if (tok->type == TOK_INCLUDE) {
            if (!parse_include(&parser)) break;
        } else if (tok->type == TOK_TYPE) {
            if (!parse_type_decl(&parser)) break;
        } else if (tok->type == TOK_DEFINE) {
            if (!parse_define_decl(&parser)) break;
        } else {
            /* Skip unknown tokens */
            rez_lexer_next(parser.lexer);
        }
    }

    if (parser.has_error) {
        free(rf->error);
        rf->error = strdup(parser.error);
    }

    rez_lexer_free(parser.lexer);
    for (size_t i = 0; i < parser.user_types_count; i++) {
        free(parser.user_types[i].name);
        rez_template_free(parser.user_types[i].tmpl);
    }
    free(parser.user_types);
    for (size_t i = 0; i < parser.macros_count; i++) {
        free(parser.macros[i].name);
    }
    free(parser.macros);
    for (size_t i = 0; i < parser.enum_macros_count; i++) {
        for (size_t k = 0; k < parser.enum_macros[i].count; k++)
            free(parser.enum_macros[i].vals[k].name);
        free(parser.enum_macros[i].vals);
        free(parser.enum_macros[i].name);
    }
    free(parser.enum_macros);
    for (size_t i = 0; i < parser.str_macros_count; i++) {
        free(parser.str_macros[i].name);
        free(parser.str_macros[i].bytes);
    }
    free(parser.str_macros);
    for (size_t i = 0; i < parser.txt_macros_count; i++) {
        free(parser.txt_macros[i].name);
        free(parser.txt_macros[i].text);
    }
    free(parser.txt_macros);
    return !parser.has_error;
}
