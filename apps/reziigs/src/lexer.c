/*
 * lexer.c - Rez Language Lexer
 * Part of the Rosetta toolchain
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <stdbool.h>
#include "platform_compat.h"
#include "rez.h"

/*===========================================================================
 * Token Types
 *===========================================================================*/

typedef enum {
    TOK_EOF,
    TOK_IDENTIFIER,
    TOK_NUMBER,
    TOK_STRING,
    TOK_HEXDATA,
    TOK_LPAREN,
    TOK_RPAREN,
    TOK_LBRACE,
    TOK_RBRACE,
    TOK_LBRACKET,
    TOK_RBRACKET,
    TOK_COMMA,
    TOK_SEMICOLON,
    TOK_COLON,
    TOK_EQUALS,
    TOK_PLUS,
    TOK_MINUS,
    TOK_STAR,
    TOK_SLASH,
    TOK_PIPE,
    TOK_AMPERSAND,
    TOK_CARET,
    TOK_TILDE,
    TOK_LT,
    TOK_GT,
    TOK_LSHIFT,
    TOK_RSHIFT,
    /* Keywords */
    TOK_RESOURCE,
    TOK_TYPE,
    TOK_INCLUDE,
    TOK_DATA,
    TOK_READ,
    TOK_DEFINE,
    TOK_IFDEF,
    TOK_IFNDEF,
    TOK_ELSE,
    TOK_ENDIF,
    TOK_ERROR
} rez_token_type_t;

typedef struct {
    rez_token_type_t type;
    char *text;
    size_t text_len;   /* decoded length; text may contain NULs (REZ-01) */
    int64_t value;
    int line;
    int column;
    int lline;         /* logical line: a backslash-newline does not start a new one */
} rez_token_t;

typedef struct {
    const char *source;
    size_t pos;
    size_t length;
    int line;
    int column;
    int lline;              /* logical line counter (continuations) */
    size_t tok_start;       /* source offset of the current token (REZ-08) */
    char *error;
    rez_token_t current;
    /* Ledger REZ-01: conditional compilation.  See the helpers below. */
    char **defines;
    long *define_vals;      /* numeric value of each define (0 if non-numeric) */
    size_t define_count;
    size_t define_cap;
    bool  cond_taken[32];
    int   cond_depth;
    /* Ledger REZ-19: end of the current `#define` line (+1; 0 when none). */
    size_t define_eol;
} rez_lexer_t;

/*===========================================================================
 * Lexer Implementation
 *===========================================================================*/

static void lexer_define_add(rez_lexer_t *lex, const char *name, size_t len, long val);

static rez_lexer_t* lexer_create(const char *source, size_t length) {
    rez_lexer_t *lex = calloc(1, sizeof(rez_lexer_t));
    if (!lex) return NULL;

    lex->source = source;
    lex->length = length;
    lex->line = 1;
    lex->column = 1;
    /* APW Rez: RezIIGS is 1 while compiling (DeRezIIGS is undefined = 0). */
    lexer_define_add(lex, "RezIIGS", 7, 1);

    return lex;
}

static void lexer_free(rez_lexer_t *lex) {
    if (!lex) return;
    for (size_t i = 0; i < lex->define_count; i++) free(lex->defines[i]);
    free(lex->defines);
    free(lex->define_vals);
    free(lex->error);
    free(lex->current.text);
    free(lex);
}

static char lexer_peek(rez_lexer_t *lex) {
    if (lex->pos >= lex->length) return '\0';
    return lex->source[lex->pos];
}

static char lexer_advance(rez_lexer_t *lex) {
    if (lex->pos >= lex->length) return '\0';
    char c = lex->source[lex->pos++];
    if ((c == '\n' || c == '\r') &&
        !(lex->pos >= 2 && lex->source[lex->pos - 2] == '\\'))
        lex->lline++;   /* a backslash-newline continues the logical line */
    if (c == '\n') {
        lex->line++;
        lex->column = 1;
    } else if (c == '\r') {
        /* Classic Mac / IIgs CR-only line terminator.  Treat CRLF as
           one line break by not re-advancing on an LF that immediately
           follows a CR. */
        lex->line++;
        lex->column = 1;
        if (lex->pos < lex->length && lex->source[lex->pos] == '\n') {
            lex->pos++;
        }
    } else {
        lex->column++;
    }
    return c;
}

/* Match keyword literally at lex->pos (case-insensitive).  Returns length
   matched, or 0 if not present.  Used by the preprocessor-lite skip
   logic for #ifdef / #endif / etc. */
static size_t match_keyword(rez_lexer_t *lex, const char *kw) {
    size_t len = strlen(kw);
    if (lex->pos + len > lex->length) return 0;
    for (size_t i = 0; i < len; i++) {
        char a = lex->source[lex->pos + i];
        char b = kw[i];
        if (a >= 'A' && a <= 'Z') a = (char)(a - 'A' + 'a');
        if (b >= 'A' && b <= 'Z') b = (char)(b - 'A' + 'a');
        if (a != b) return 0;
    }
    /* Require non-ident char after keyword */
    if (lex->pos + len < lex->length) {
        char follow = lex->source[lex->pos + len];
        if (isalnum((unsigned char)follow) || follow == '_') return 0;
    }
    return len;
}

/* Conditional-compilation support.  Ledger REZ-01.
 *
 * `#define` is handled by the PARSER and `#ifdef` region skipping happens in
 * the LEXER, so the two could never agree and every `#ifdef` was hardcoded
 * false.  The lexer keeps its own set of defined names for the purpose of
 * evaluating conditionals; `#define` lines are still handed to the parser
 * untouched, so macro expansion is unchanged. */
#define REZ_COND_MAX 32
#define REZ_COND_HIT_ELSE  1
#define REZ_COND_HIT_ENDIF 2
#define REZ_COND_HIT_EOF   3

static void lexer_define_add(rez_lexer_t *lex, const char *name, size_t len,
                             long val) {
    if (!lex || !name || len == 0) return;
    if (lex->define_count >= lex->define_cap) {
        size_t cap = lex->define_cap ? lex->define_cap * 2 : 16;
        char **d = (char **)realloc(lex->defines, cap * sizeof(char *));
        if (!d) return;
        lex->defines = d;
        long *v = (long *)realloc(lex->define_vals, cap * sizeof(long));
        if (!v) return;
        lex->define_vals = v;
        lex->define_cap = cap;
    }
    char *copy = (char *)malloc(len + 1);
    if (!copy) return;
    memcpy(copy, name, len);
    copy[len] = 0;
    lex->define_vals[lex->define_count] = val;
    lex->defines[lex->define_count++] = copy;
}

static bool lexer_is_defined(rez_lexer_t *lex, const char *name, size_t len) {
    if (!lex || !name || len == 0) return false;
    for (size_t i = 0; i < lex->define_count; i++) {
        if (strlen(lex->defines[i]) == len &&
            memcmp(lex->defines[i], name, len) == 0) {
            return true;
        }
    }
    return false;
}

/* Value of a defined name for `#if` (latest definition wins); 0 when the name
 * is undefined or its body is not a plain number. */
static long lexer_define_value(rez_lexer_t *lex, const char *name, size_t len) {
    for (size_t i = lex->define_count; i-- > 0;) {
        if (strlen(lex->defines[i]) == len &&
            memcmp(lex->defines[i], name, len) == 0)
            return lex->define_vals[i];
    }
    return 0;
}

/* `#if` expression evaluator (ledger: missing-library audit 2026-10-25).
 * Grammar (C precedence): || && == != < > <= >= + - * unary ! - , parentheses,
 * integer literals ($hex 0xhex decimal), `defined(X)` / `defined X`, and bare
 * names (numeric value of the #define, else 0).  `RezIIGS` is 1 and
 * `DeRezIIGS` is 0, as under APW Rez. */
typedef struct { rez_lexer_t *lex; const char *p, *e; } rez_if_t;

static void if_ws(rez_if_t *c) {
    while (c->p < c->e && (*c->p == ' ' || *c->p == '\t')) c->p++;
}
static bool if_eat(rez_if_t *c, const char *tok) {
    if_ws(c);
    size_t n = strlen(tok);
    if ((size_t)(c->e - c->p) >= n && memcmp(c->p, tok, n) == 0) {
        /* '<' must not swallow '<=' and '!' must not swallow '!=' */
        char nx = (size_t)(c->e - c->p) > n ? c->p[n] : 0;
        if ((tok[0] == '<' || tok[0] == '>' || tok[0] == '!' ) && n == 1 && nx == '=') return false;
        if (tok[0] == '&' && n == 1 && nx == '&') return false;
        if (tok[0] == '|' && n == 1 && nx == '|') return false;
        c->p += n;
        return true;
    }
    return false;
}
static long if_or(rez_if_t *c);
static long if_primary(rez_if_t *c) {
    if_ws(c);
    if (c->p >= c->e) return 0;
    if (if_eat(c, "(")) {
        long v = if_or(c);
        if_eat(c, ")");
        return v;
    }
    if (if_eat(c, "!")) return !if_primary(c);
    if (if_eat(c, "-")) return -if_primary(c);
    char ch = *c->p;
    if (ch == '$' || isdigit((unsigned char)ch)) {
        int base = 10;
        if (ch == '$') { base = 16; c->p++; }
        else if (c->p + 1 < c->e && ch == '0' && (c->p[1] == 'x' || c->p[1] == 'X')) {
            base = 16; c->p += 2;
        }
        long v = 0;
        while (c->p < c->e && isxdigit((unsigned char)*c->p) &&
               (base == 16 || isdigit((unsigned char)*c->p))) {
            int d = isdigit((unsigned char)*c->p) ? *c->p - '0'
                  : (tolower((unsigned char)*c->p) - 'a' + 10);
            v = v * base + d;
            c->p++;
        }
        return v;
    }
    if (isalpha((unsigned char)ch) || ch == '_') {
        const char *s0 = c->p;
        while (c->p < c->e && (isalnum((unsigned char)*c->p) || *c->p == '_')) c->p++;
        size_t n = (size_t)(c->p - s0);
        if (n == 7 && memcmp(s0, "defined", 7) == 0) {
            bool paren = if_eat(c, "(");
            if_ws(c);
            const char *n0 = c->p;
            while (c->p < c->e && (isalnum((unsigned char)*c->p) || *c->p == '_')) c->p++;
            long r = (c->p > n0) && lexer_is_defined(c->lex, n0, (size_t)(c->p - n0));
            if (paren) if_eat(c, ")");
            return r;
        }
        return lexer_define_value(c->lex, s0, n);
    }
    c->p = c->e;   /* unparseable: stop, value 0 */
    return 0;
}
static long if_mul(rez_if_t *c) {
    long v = if_primary(c);
    while (if_eat(c, "*")) v = v * if_primary(c);
    return v;
}
static long if_add(rez_if_t *c) {
    long v = if_mul(c);
    for (;;) {
        if (if_eat(c, "+")) v = v + if_mul(c);
        else if (if_eat(c, "-")) v = v - if_mul(c);
        else return v;
    }
}
static long if_rel(rez_if_t *c) {
    long v = if_add(c);
    for (;;) {
        if (if_eat(c, "<=")) v = v <= if_add(c);
        else if (if_eat(c, ">=")) v = v >= if_add(c);
        else if (if_eat(c, "<")) v = v < if_add(c);
        else if (if_eat(c, ">")) v = v > if_add(c);
        else return v;
    }
}
static long if_eq(rez_if_t *c) {
    long v = if_rel(c);
    for (;;) {
        if (if_eat(c, "==")) v = v == if_rel(c);
        else if (if_eat(c, "!=")) v = v != if_rel(c);
        else return v;
    }
}
static long if_and(rez_if_t *c) {
    long v = if_eq(c);
    while (if_eat(c, "&&")) { long r = if_eq(c); v = v && r; }
    return v;
}
static long if_or(rez_if_t *c) {
    long v = if_and(c);
    while (if_eat(c, "||")) { long r = if_and(c); v = v || r; }
    return v;
}

/* Evaluate the `#if` expression that starts at lex->pos, up to end of line
 * (comments on the line are cut).  Leaves lex->pos at the end of the line. */
static bool lexer_eval_if(rez_lexer_t *lex) {
    const char *b = lex->source + lex->pos;
    size_t i = lex->pos;
    while (i < lex->length && lex->source[i] != '\n' && lex->source[i] != '\r') {
        if (lex->source[i] == '/' && i + 1 < lex->length &&
            (lex->source[i + 1] == '*' || lex->source[i + 1] == '/')) break;
        i++;
    }
    rez_if_t c = { lex, b, lex->source + i };
    long v = if_or(&c);
    return v != 0;
}

static void lexer_skip_to_eol(rez_lexer_t *lex) {
    while (lex->pos < lex->length) {
        char cc = lexer_peek(lex);
        if (cc == '\n' || cc == '\r') break;
        lexer_advance(lex);
    }
}

/* Skip an inactive conditional region.  Stops AFTER the directive that ended
 * it, and reports which one that was -- the `#else` case is the one the old
 * depth counter had no notion of, which is why both arms were dropped. */
static int lexer_skip_conditional(rez_lexer_t *lex) {
    int depth = 1;
    while (lex->pos < lex->length) {
        if (lexer_peek(lex) != '#') {
            lexer_advance(lex);
            continue;
        }
        lexer_advance(lex);   /* '#' */
        while (lex->pos < lex->length &&
               (lexer_peek(lex) == ' ' || lexer_peek(lex) == '\t')) {
            lexer_advance(lex);
        }
        size_t k;
        if ((k = match_keyword(lex, "ifdef")) != 0 ||
            (k = match_keyword(lex, "ifndef")) != 0) {
            lex->pos += k;
            depth++;
        } else if ((k = match_keyword(lex, "endif")) != 0) {
            lex->pos += k;
            lexer_skip_to_eol(lex);
            if (--depth == 0) return REZ_COND_HIT_ENDIF;
        } else if ((k = match_keyword(lex, "else")) != 0) {
            lex->pos += k;
            lexer_skip_to_eol(lex);
            if (depth == 1) return REZ_COND_HIT_ELSE;
        } else if ((k = match_keyword(lex, "if")) != 0) {
            lex->pos += k;
            depth++;
        }
    }
    return REZ_COND_HIT_EOF;
}


static void skip_whitespace(rez_lexer_t *lex) {
    while (lex->pos < lex->length) {
        char c = lexer_peek(lex);
        if (isspace((unsigned char)c)) {
            lexer_advance(lex);
        } else if (c == '\\') {
            /* Line continuation (`\` then end of line, as in a multi-line
             * `#define`): whitespace.  A backslash anywhere else is left for
             * the lexer to classify as before. */
            size_t q = lex->pos + 1;
            while (q < lex->length &&
                   (lex->source[q] == ' ' || lex->source[q] == '\t')) q++;
            if (q < lex->length &&
                (lex->source[q] == '\n' || lex->source[q] == '\r')) {
                while (lex->pos <= q) lexer_advance(lex);   /* through the EOL char */
            } else {
                break;
            }
        } else if (c == '/' && lex->pos + 1 < lex->length) {
            char next = lex->source[lex->pos + 1];
            if (next == '/') {
                /* Single line comment — terminate at LF or CR to handle
                   classic Mac / IIgs sources with CR-only line endings.
                   Without the CR check, // ... swallows the rest of the
                   file on any HFS-era source. */
                while (lex->pos < lex->length) {
                    char cc = lexer_peek(lex);
                    if (cc == '\n' || cc == '\r') break;
                    lexer_advance(lex);
                }
            } else if (next == '*') {
                /* Multi-line comment.  Ledger REZ-19: one that opens on a
                 * `#define` line and does not close there ends with the line.
                 * A.U.G/CtlPanel/AppleShareCDEV/AppleShare.r:
                 *     #define rVPText3  67   / * "Password:"
                 * (no close); read on to the next close, it swallowed the
                 * idVP* defines and the next resource's header.  Apple's
                 * SYSTEM/CDEVS/APPLESHARE resource fork was built from it. */
                size_t stop = (lex->define_eol && lex->pos < lex->define_eol - 1)
                              ? lex->define_eol - 1 : (size_t)-1;
                lexer_advance(lex); /* / */
                lexer_advance(lex); /* * */
                while (lex->pos < lex->length) {
                    if (lex->pos >= stop) break;   /* REZ-19: at the EOL char */
                    if (lexer_peek(lex) == '*' &&
                        lex->pos + 1 < lex->length &&
                        lex->source[lex->pos + 1] == '/') {
                        lexer_advance(lex); /* * */
                        lexer_advance(lex); /* / */
                        break;
                    }
                    lexer_advance(lex);
                }
            } else {
                break;
            }
        } else if (c == '#' && lex->pos + 1 < lex->length) {
            /* Conditional compilation.  Ledger REZ-01.
             *
             * This was "preprocessor-lite": every `#ifdef FOO` was treated as
             * FALSE and the region skipped to the matching `#endif`.  The skip
             * counted `#ifdef`/`#ifndef`/`#if` up and `#endif` down and did not
             * know about `#else` AT ALL, so it swallowed both arms -- a
             * three-resource input compiled two, exit 0, with the missing
             * resource reported nowhere.
             *
             * The lexer now keeps the set of `#define`d names itself.  It has
             * to: `#define` is handled by the PARSER (`parse_define_decl`), and
             * the region skipping happens here, so the two could never agree.
             * A `#define` line is recorded and then rewound, so the parser
             * still sees it exactly as before and macro expansion is unchanged.
             */
            size_t save_pos = lex->pos;
            lexer_advance(lex); /* consume '#' */
            while (lex->pos < lex->length &&
                   (lexer_peek(lex) == ' ' || lexer_peek(lex) == '\t')) {
                lexer_advance(lex);
            }

            size_t kwlen;
            if ((kwlen = match_keyword(lex, "define")) != 0) {
                /* Record the name, then rewind: the parser owns `#define`. */
                size_t p = lex->pos + kwlen;
                {   /* REZ-19: where this directive line ends */
                    size_t e = lex->pos;
                    while (e < lex->length && lex->source[e] != '\n' &&
                           lex->source[e] != '\r') e++;
                    lex->define_eol = e + 1;
                }
                while (p < lex->length &&
                       (lex->source[p] == ' ' || lex->source[p] == '\t')) p++;
                size_t s0 = p;
                while (p < lex->length &&
                       (isalnum((unsigned char)lex->source[p]) ||
                        lex->source[p] == '_')) p++;
                if (p > s0) {
                    /* numeric value of the body, if it is one plain number */
                    size_t n0 = p;
                    long val = 0;
                    if (n0 < lex->length && lex->source[n0] != '(') {
                        const char *q = lex->source + n0;
                        const char *qe = lex->source + lex->length;
                        while (q < qe && (*q == ' ' || *q == '\t')) q++;
                        const char *le = q;
                        while (le < qe && *le != '\n' && *le != '\r') le++;
                        /* trim trailing blanks */
                        while (le > q && (le[-1] == ' ' || le[-1] == '\t')) le--;
                        rez_if_t c = { lex, q, le };
                        long v = if_or(&c);
                        if (c.p >= c.e && le > q) val = v;   /* whole body parsed */
                    }
                    lexer_define_add(lex, lex->source + s0, p - s0, val);
                }
                /* Leave lex->pos ON the keyword (after '#' and blanks), not at
                 * the '#': a '#' reaches the parser as TOK_ERROR, which the
                 * include loop rejects as a malformed literal -- so no included
                 * file could contain a `#define`.  `define` alone lexes as
                 * TOK_DEFINE.  (save_pos still serves the unknown-directive
                 * path below.) */
                break;
            }

            bool is_ifdef  = (kwlen = match_keyword(lex, "ifdef"))  != 0;
            bool is_ifndef = false;
            if (!is_ifdef) is_ifndef = (kwlen = match_keyword(lex, "ifndef")) != 0;

            if (is_ifdef || is_ifndef) {
                size_t p = lex->pos + kwlen;
                while (p < lex->length &&
                       (lex->source[p] == ' ' || lex->source[p] == '\t')) p++;
                size_t s0 = p;
                while (p < lex->length &&
                       (isalnum((unsigned char)lex->source[p]) ||
                        lex->source[p] == '_')) p++;
                bool defined = (p > s0) &&
                    lexer_is_defined(lex, lex->source + s0, p - s0);
                bool take = is_ifdef ? defined : !defined;

                lex->pos = p;
                lexer_skip_to_eol(lex);

                if (lex->cond_depth < REZ_COND_MAX) {
                    lex->cond_taken[lex->cond_depth] = take;
                    lex->cond_depth++;
                }
                if (!take) {
                    /* Skip to the matching #else or #endif -- the `#else` stop
                     * is the half that was missing. */
                    if (lexer_skip_conditional(lex) == REZ_COND_HIT_ELSE) {
                        if (lex->cond_depth > 0)
                            lex->cond_taken[lex->cond_depth - 1] = true;
                    } else if (lex->cond_depth > 0) {
                        lex->cond_depth--;   /* the #endif was consumed */
                    }
                }
                continue;
            }

            if ((kwlen = match_keyword(lex, "else")) != 0) {
                lex->pos += kwlen;
                lexer_skip_to_eol(lex);
                /* Reaching an #else in open text means the THEN arm was taken;
                 * its counterpart must be skipped. */
                if (lex->cond_depth > 0 && lex->cond_taken[lex->cond_depth - 1]) {
                    if (lexer_skip_conditional(lex) != REZ_COND_HIT_ELSE)
                        lex->cond_depth--;
                }
                continue;
            }

            if ((kwlen = match_keyword(lex, "endif")) != 0) {
                lex->pos += kwlen;
                lexer_skip_to_eol(lex);
                if (lex->cond_depth > 0) lex->cond_depth--;
                continue;
            }

            if ((kwlen = match_keyword(lex, "if")) != 0) {
                /* `#if EXPR` needs an expression evaluator this lexer does not
                 * have.  Its body is compiled, as before -- but the region is
                 * now tracked, so a following `#else`/`#endif` is consumed as a
                 * directive instead of reaching the parser as stray tokens. */
                lex->pos += kwlen;
                bool take = lexer_eval_if(lex);
                lexer_skip_to_eol(lex);
                if (lex->cond_depth < REZ_COND_MAX) {
                    lex->cond_taken[lex->cond_depth] = take;
                    lex->cond_depth++;
                }
                if (!take) {
                    if (lexer_skip_conditional(lex) == REZ_COND_HIT_ELSE) {
                        if (lex->cond_depth > 0)
                            lex->cond_taken[lex->cond_depth - 1] = true;
                    } else if (lex->cond_depth > 0) {
                        lex->cond_depth--;   /* the #endif was consumed */
                    }
                }
                continue;
            }

            /* `#include`: stay on the keyword for the same reason as `#define`
             * above, so the include loop does not see a stray '#'. */
            if (match_keyword(lex, "include") != 0) break;

            /* Not a known directive (a stray '#'): rewind and let the main
             * lexer tokenize it as before. */
            lex->pos = save_pos;
            break;
        } else {
            break;
        }
    }
}

static bool is_ident_start(char c) {
    return isalpha((unsigned char)c) || c == '_';
}

static bool is_ident_char(char c) {
    return isalnum((unsigned char)c) || c == '_';
}

static rez_token_type_t keyword_type(const char *text) {
    if (strcasecmp(text, "resource") == 0) return TOK_RESOURCE;
    if (strcasecmp(text, "type") == 0) return TOK_TYPE;
    if (strcasecmp(text, "include") == 0) return TOK_INCLUDE;
    if (strcasecmp(text, "data") == 0) return TOK_DATA;
    if (strcasecmp(text, "read") == 0) return TOK_READ;
    if (strcasecmp(text, "define") == 0) return TOK_DEFINE;
    if (strcasecmp(text, "ifdef") == 0) return TOK_IFDEF;
    if (strcasecmp(text, "ifndef") == 0) return TOK_IFNDEF;
    if (strcasecmp(text, "else") == 0) return TOK_ELSE;
    if (strcasecmp(text, "endif") == 0) return TOK_ENDIF;
    return TOK_IDENTIFIER;
}

static bool lexer_next(rez_lexer_t *lex) {
    skip_whitespace(lex);

    free(lex->current.text);
    lex->current.text = NULL;
    lex->tok_start = lex->pos;
    lex->current.line = lex->line;
    lex->current.column = lex->column;
    lex->current.lline = lex->lline;

    if (lex->pos >= lex->length) {
        lex->current.type = TOK_EOF;
        return true;
    }

    char c = lexer_peek(lex);

    /* Identifier or keyword */
    if (is_ident_start(c)) {
        size_t start = lex->pos;
        while (is_ident_char(lexer_peek(lex))) {
            lexer_advance(lex);
        }
        size_t len = lex->pos - start;
        lex->current.text = malloc(len + 1);
        memcpy(lex->current.text, lex->source + start, len);
        lex->current.text[len] = '\0';
        lex->current.type = keyword_type(lex->current.text);
        return true;
    }

    /* Rez count-expression "$$Name" (e.g. $$Countof, $$Word, $$Byte,
       $$optionalcount).  MUST be checked before $-hex numeric parsing, which
       would otherwise mis-lex "$$Countof" as $0, $C(=12), "ountof" (the second
       '$' greedily eats the hex digit 'C').  Emit a single TOK_IDENTIFIER
       whose text is the full "$$Name" so the parser can recognize the
       count-expression by its "$$" prefix. */
    if (c == '$' && lex->pos + 1 < lex->length && lex->source[lex->pos + 1] == '$') {
        size_t start = lex->pos;
        lexer_advance(lex); /* first '$' */
        lexer_advance(lex); /* second '$' */
        while (lex->pos < lex->length) {
            char nc = lexer_peek(lex);
            if (isalnum((unsigned char)nc) || nc == '_') lexer_advance(lex);
            else break;
        }
        size_t len = lex->pos - start;
        lex->current.text = malloc(len + 1);
        memcpy(lex->current.text, lex->source + start, len);
        lex->current.text[len] = '\0';
        lex->current.type = TOK_IDENTIFIER;
        return true;
    }

    /* Hex data $"..." — must be checked before numeric $XX parsing */
    if (c == '$' && lex->pos + 1 < lex->length && lex->source[lex->pos + 1] == '"') {
        lexer_advance(lex); /* $ */
        lexer_advance(lex); /* " */
        size_t start = lex->pos;
        while (lex->pos < lex->length && lexer_peek(lex) != '"') {
            lexer_advance(lex);
        }
        size_t len = lex->pos - start;
        lex->current.text = malloc(len + 1);
        memcpy(lex->current.text, lex->source + start, len);
        lex->current.text[len] = '\0';
        if (lexer_peek(lex) == '"') lexer_advance(lex);
        lex->current.type = TOK_HEXDATA;
        return true;
    }

    /* Number */
    if (isdigit((unsigned char)c) || (c == '$')) {
        /* Accumulate in uint64_t: unsigned overflow is defined (wraps), so an
           oversized literal can't trigger signed-overflow UB.  The value is
           stored back into the (signed) token field via a defined cast. */
        uint64_t value = 0;
        int base = 10;

        if (c == '$') {
            base = 16;
            lexer_advance(lex);
        } else if (c == '0' && lex->pos + 1 < lex->length) {
            char next = lex->source[lex->pos + 1];
            if (next == 'x' || next == 'X') {
                base = 16;
                lexer_advance(lex);
                lexer_advance(lex);
            } else if (next == 'b' || next == 'B') {
                base = 2;
                lexer_advance(lex);
                lexer_advance(lex);
            }
        }

        /* Ledger REZ-01.  `_` is a digit-group separator, as it is everywhere
         * else in this toolchain (`asmiigs` documents `$1234_5678` and
         * `%1010_1010`).  The scanner stopped at it, so `0b1111_1111` lexed as
         * the binary number 1111 -- FIFTEEN -- and the remaining `_1111` became
         * a separate identifier token that the parser then treated as its own
         * thing.  A number silently one sixteenth of what was written is the
         * shape this ledger keeps finding.  A separator is only legal BETWEEN
         * digits: a leading or trailing one ends the number, as it must, or
         * `0b_` and `$12_` would parse as valid. */
        bool seen_digit = false;
        while (lex->pos < lex->length) {
            c = lexer_peek(lex);
            if (c == '_' && seen_digit) {
                /* Only if a digit follows; otherwise this `_` is not ours. */
                if (lex->pos + 1 < lex->length) {
                    char n = lex->source[lex->pos + 1];
                    int nd = -1;
                    if (n >= '0' && n <= '9') nd = n - '0';
                    else if (n >= 'a' && n <= 'f') nd = n - 'a' + 10;
                    else if (n >= 'A' && n <= 'F') nd = n - 'A' + 10;
                    if (nd >= 0 && nd < base) { lexer_advance(lex); continue; }
                }
                break;
            }
            int digit = -1;
            if (c >= '0' && c <= '9') digit = c - '0';
            else if (c >= 'a' && c <= 'f') digit = c - 'a' + 10;
            else if (c >= 'A' && c <= 'F') digit = c - 'A' + 10;

            if (digit < 0 || digit >= base) break;
            value = value * (uint64_t)base + (uint64_t)digit;
            seen_digit = true;
            lexer_advance(lex);
        }

        /* Ledger REZ-01.  A prefix with NO digits after it -- `$`, `0x`, `0b`,
         * or a leading separator as in `$_12` -- used to fall out of the loop
         * with value 0 and be handed back as the NUMBER ZERO.  A resource ID or
         * mask silently zeroed by a typo is the failure this entry is about, so
         * say so instead. */
        if (!seen_digit) {
            lex->current.type = TOK_ERROR;
            return true;
        }
        lex->current.type = TOK_NUMBER;
        lex->current.value = (int64_t)value;
        return true;
    }

    /* String — DECODE Rez/C escape sequences ("\n"->0x0A, "\t"->0x09,
       "\\"->0x5C, "\""->0x22, "\0xNN"->the hex byte, "\r","\b","\f","\v",
       "\0"->NUL, ...) while copying, so the emitted token text holds the
       ACTUAL bytes.  Previously the raw backslash sequences were copied
       verbatim, so `"\n"` went out as the two bytes '\\','n' instead of the
       single 0x0A the resource author intended. */
    if (c == '"') {
        lexer_advance(lex);
        /* First locate the unescaped closing quote to size the decode buffer;
           the decoded length is always <= the raw span. */
        size_t scan = lex->pos;
        while (scan < lex->length && lex->source[scan] != '"') {
            if (lex->source[scan] == '\\' && scan + 1 < lex->length) scan++;
            scan++;
        }
        size_t raw_len = scan - lex->pos;
        char *buf = malloc(raw_len + 1);
        if (!buf) { lex->current.type = TOK_ERROR; return true; }
        size_t out = 0;
        while (lex->pos < lex->length && lexer_peek(lex) != '"') {
            char ch = lexer_peek(lex);
            if (ch == '\\' && lex->pos + 1 < lex->length) {
                lexer_advance(lex);          /* consume '\' */
                char e = lexer_peek(lex);
                char decoded;
                switch (e) {
                    /* Ledger REZ-10: `\n` is the IIGS return, $0D, as the
                     * shipped EASYMOUNT and SYS.RESOURCES forks show; the
                     * host C newline $0A breaks no line in LineEdit or
                     * TextEdit.  `\r` has no shipped user and is unchanged. */
                    case 'n': decoded = 0x0D; break;
                    case 't': decoded = '\t'; break;
                    case 'r': decoded = '\r'; break;
                    case 'b': decoded = '\b'; break;
                    case 'f': decoded = '\f'; break;
                    case 'v': decoded = '\v'; break;
                    case 'a': decoded = '\a'; break;
                    case '\\': decoded = '\\'; break;
                    case '"':  decoded = '"';  break;
                    case '\'': decoded = '\''; break;
                    case '?':  decoded = '?';  break;
                    case '$': case '0': case 'x': case 'X': {
                        /* "\0xNN" / "\xNN" / "\$NN" hex byte, or a bare "\0"
                         * NUL.  Ledger REZ-06: "\$NN" is the form Apple's
                         * sources use most (TypesIIGS.r's TextBox2 defines,
                         * teach.r); it fell to the unknown-escape default and
                         * "\$00" became the text "$00". */
                        if (e == '$') {
                            lexer_advance(lex);  /* consume '$' */
                        } else if (e == '0') {
                            lexer_advance(lex);  /* consume '0' */
                            char x = lexer_peek(lex);
                            if (x == 'x' || x == 'X') {
                                lexer_advance(lex); /* consume 'x' */
                            } else {
                                buf[out++] = '\0'; /* plain "\0" */
                                continue;
                            }
                        } else {
                            lexer_advance(lex);  /* consume 'x' */
                        }
                        int hv = 0, nd = 0;
                        while (nd < 2) {
                            char h = lexer_peek(lex);
                            int d;
                            if (h >= '0' && h <= '9') d = h - '0';
                            else if (h >= 'a' && h <= 'f') d = h - 'a' + 10;
                            else if (h >= 'A' && h <= 'F') d = h - 'A' + 10;
                            else break;
                            hv = hv * 16 + d;
                            lexer_advance(lex);
                            nd++;
                        }
                        buf[out++] = (char)hv;
                        continue;
                    }
                    default: decoded = e; break;  /* unknown -> literal char */
                }
                buf[out++] = decoded;
                lexer_advance(lex);              /* consume the escape letter */
                continue;
            }
            buf[out++] = ch;
            lexer_advance(lex);
        }
        buf[out] = '\0';
        lex->current.text = buf;
        lex->current.text_len = out;   /* ledger REZ-01 */
        if (lexer_peek(lex) == '"') lexer_advance(lex);
        lex->current.type = TOK_STRING;
        return true;
    }

    /* Mac FourCC literal: 'xxxx' — used by Apple's installer .r files to
       declare/reference classic Mac resource types (e.g. 'vers').  Pack
       the 4 ASCII chars into value so the parser can use it as a resource
       type code.  Emitted as TOK_NUMBER to fit through the resource-type
       numeric branch without adding a new token kind. */
    if (c == '\'') {
        lexer_advance(lex); /* consume opening ' */
        uint32_t fourcc = 0;
        size_t start = lex->pos;
        while (lex->pos < lex->length && lexer_peek(lex) != '\'') {
            char cc = (char)lexer_peek(lex);
            fourcc = (fourcc << 8) | (unsigned char)cc;
            lexer_advance(lex);
        }
        size_t len = lex->pos - start;
        lex->current.text = malloc(len + 1);
        memcpy(lex->current.text, lex->source + start, len);
        lex->current.text[len] = '\0';
        if (lexer_peek(lex) == '\'') lexer_advance(lex);
        lex->current.type = TOK_NUMBER;
        lex->current.value = (int64_t)fourcc;
        return true;
    }

    /* Single character tokens */
    lexer_advance(lex);
    switch (c) {
        case '(': lex->current.type = TOK_LPAREN; break;
        case ')': lex->current.type = TOK_RPAREN; break;
        case '{': lex->current.type = TOK_LBRACE; break;
        case '}': lex->current.type = TOK_RBRACE; break;
        case '[': lex->current.type = TOK_LBRACKET; break;
        case ']': lex->current.type = TOK_RBRACKET; break;
        case ',': lex->current.type = TOK_COMMA; break;
        case ';': lex->current.type = TOK_SEMICOLON; break;
        case ':': lex->current.type = TOK_COLON; break;
        case '=': lex->current.type = TOK_EQUALS; break;
        case '+': lex->current.type = TOK_PLUS; break;
        case '-': lex->current.type = TOK_MINUS; break;
        case '*': lex->current.type = TOK_STAR; break;
        case '/': lex->current.type = TOK_SLASH; break;
        case '|': lex->current.type = TOK_PIPE; break;
        case '&': lex->current.type = TOK_AMPERSAND; break;
        case '^': lex->current.type = TOK_CARET; break;
        case '~': lex->current.type = TOK_TILDE; break;
        case '<':
            if (lexer_peek(lex) == '<') {
                lexer_advance(lex);
                lex->current.type = TOK_LSHIFT;
            } else {
                lex->current.type = TOK_LT;
            }
            break;
        case '>':
            if (lexer_peek(lex) == '>') {
                lexer_advance(lex);
                lex->current.type = TOK_RSHIFT;
            } else {
                lex->current.type = TOK_GT;
            }
            break;
        default:
            lex->current.type = TOK_ERROR;
            break;
    }

    return true;
}

/* Exported for parser */
rez_lexer_t* rez_lexer_create(const char *source, size_t length);
void rez_lexer_free(rez_lexer_t *lex);
bool rez_lexer_next(rez_lexer_t *lex);
rez_token_t* rez_lexer_token(rez_lexer_t *lex);

rez_lexer_t* rez_lexer_create(const char *source, size_t length) {
    return lexer_create(source, length);
}

void rez_lexer_free(rez_lexer_t *lex) {
    lexer_free(lex);
}

bool rez_lexer_next(rez_lexer_t *lex) {
    return lexer_next(lex);
}

rez_token_t* rez_lexer_token(rez_lexer_t *lex) {
    return &lex->current;
}

/* Ledger REZ-12.  Rez has one preprocessor state: an included file's lexer
 * starts with the includer's defined names, and the includer continues with
 * the included file's.  Replaces dst's table with a copy of src's. */
void rez_lexer_copy_defines(rez_lexer_t *dst, const rez_lexer_t *src);
void rez_lexer_copy_defines(rez_lexer_t *dst, const rez_lexer_t *src) {
    if (!dst || !src || dst == src) return;
    for (size_t i = 0; i < dst->define_count; i++) free(dst->defines[i]);
    dst->define_count = 0;
    for (size_t i = 0; i < src->define_count; i++)
        lexer_define_add(dst, src->defines[i], strlen(src->defines[i]),
                         src->define_vals[i]);
}

/* Ledger REZ-08: the raw source text from the start of the current token to
 * the end of its logical line (a backslash-newline continues it), as a new
 * string.  A `#define` whose body is text -- a fieldspec such as
 * TypesIIGS.r's `#define KeyEquiv array[1]{ char; char; ... }` -- keeps it so
 * a template can be parsed from it where the name is used. */
char *rez_lexer_rest_of_line(rez_lexer_t *lex);
char *rez_lexer_rest_of_line(rez_lexer_t *lex) {
    size_t s = lex->tok_start, e = s;
    while (e < lex->length) {
        char c = lex->source[e];
        if (c == '\\' && e + 1 < lex->length &&
            (lex->source[e + 1] == '\n' || lex->source[e + 1] == '\r')) {
            e += 2;
            if (e < lex->length && lex->source[e - 1] == '\r' && lex->source[e] == '\n') e++;
            continue;
        }
        if (c == '\n' || c == '\r') break;
        if (c == '/' && e + 1 < lex->length && lex->source[e + 1] == '/') break;
        e++;
    }
    char *out = malloc(e - s + 1);
    if (!out) return NULL;
    size_t n = 0;
    for (size_t i = s; i < e; i++) {          /* continuations become spaces */
        char c = lex->source[i];
        if (c == '\\' && i + 1 < e && (lex->source[i + 1] == '\n' || lex->source[i + 1] == '\r')) {
            out[n++] = ' ';
            i++;
            if (i + 1 < e && lex->source[i] == '\r' && lex->source[i + 1] == '\n') i++;
            continue;
        }
        out[n++] = c;
    }
    out[n] = 0;
    return out;
}

/*===========================================================================
 * Speculative-parse save/restore
 *
 * The typed-template encoder path in parser.c speculatively consumes a
 * resource body; if the encoder REJECTS that body it must rewind and re-run
 * the raw-heuristic fallback over the SAME tokens.  Without a rewind the
 * fallback sees an exhausted stream and emits an EMPTY resource (total data
 * loss).  These opaque snapshot helpers let the caller save the exact lexer
 * position (including the current token) and restore it on failure.
 *===========================================================================*/

typedef struct {
    size_t      pos;
    int         line;
    int         column;
    int         lline;
    rez_token_t current;   /* current.text is a deep copy owned by the snapshot */
} rez_lexer_snapshot_t;

void* rez_lexer_save(rez_lexer_t *lex);
void  rez_lexer_restore(rez_lexer_t *lex, void *snap);
void  rez_lexer_snapshot_free(void *snap);

void* rez_lexer_save(rez_lexer_t *lex) {
    rez_lexer_snapshot_t *s = calloc(1, sizeof(*s));
    if (!s) return NULL;
    s->pos = lex->pos;
    s->line = lex->line;
    s->column = lex->column;
    s->lline = lex->lline;
    s->current = lex->current;
    s->current.text = lex->current.text ? strdup(lex->current.text) : NULL;
    return s;
}

void rez_lexer_restore(rez_lexer_t *lex, void *snap) {
    rez_lexer_snapshot_t *s = (rez_lexer_snapshot_t *)snap;
    if (!s) return;
    lex->pos = s->pos;
    lex->line = s->line;
    lex->column = s->column;
    lex->lline = s->lline;
    free(lex->current.text);
    lex->current = s->current;   /* transfers ownership of the copied text */
    free(s);                     /* s->current.text now owned by lex->current */
}

void rez_lexer_snapshot_free(void *snap) {
    rez_lexer_snapshot_t *s = (rez_lexer_snapshot_t *)snap;
    if (!s) return;
    free(s->current.text);
    free(s);
}
