/**
 * @file preproc.c
 * @brief C Preprocessor for cciigs
 *
 * Handles #define, #undef, #ifdef/#ifndef/#endif, #if/#elif/#else,
 * #include, #error, #pragma, and macro expansion with arguments.
 *
 * Design: wraps a cc_scanner_t and filters/transforms the token stream.
 * Macro replacement works on tokens (CC-28).  A replacement list is
 * tokenized once, at its #define; an invocation substitutes its arguments
 * (C 6.10.3.1-6.10.3.3) and pushes the result as a context that is read
 * again, ahead of the file, for more macro names (6.10.3.4).  A macro is
 * disabled while its replacement is on the context stack, and a name of it
 * read then is painted, never to be replaced (6.10.3.4p2) -- as GCC and
 * ORCA/C do.  Prosser's hide sets, tried first, also disable a macro whose
 * replacement had ended inside an argument's expansion, and that breaks the
 * DEFER/EXPAND idiom.  `#if` expands its line the same way and evaluates
 * the tokens.  The
 * expander worked on text until CC-28, which split a string argument at its
 * comma, stopped nested expansion after a fixed number of passes, and
 * dropped tokens past fixed buffers, all silently.
 */

#include "cc_internal.h"
#include "rosetta_version.h"
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>
#include <time.h>
#ifndef _WIN32
#include <dirent.h>
#include <strings.h>
#endif

/*===========================================================================
 * Tokens and Macro Definitions
 *===========================================================================*/

#define PP_MAX_DEPTH    64      /* Max #include nesting */
#define PP_MAX_INCLUDES 32
#define PP_MAX_PRESCAN  512     /* argument expansions in progress, one inside another */
#define PP_MAX_EVAL     1000    /* #if subexpressions, one inside another */
#define PP_HASH_SIZE    4096    /* macro table buckets (a power of two) */
#define PP_VA_OPT       (-2)    /* pp_tok_t.param of a __VA_OPT__ in a replacement list */

typedef struct pp_macro pp_macro_t;

/* A token as the preprocessor holds it.  A string literal's decoded data is
 * not kept: the token is scanned again when it is handed on (pp_emit), so
 * each copy the parser receives is its own allocation. */
typedef struct {
    cc_token_t tok;
    const char *err;           /* TOK_ERROR: the scanner's diagnostic, printed if it is emitted */
    short param;                /* in a replacement list: the parameter, PP_VA_OPT, or -1 */
    bool ws;                    /* white space (or a comment) before it */
    bool placemarker;           /* C 6.10.3.3p2 */
    bool barrier;               /* the end of a sequence expanded in isolation */
    bool stop;                  /* a lookahead for '(' reached a directive or the end of a file */
    bool painted;               /* names a macro that was disabled when it was read */
} pp_tok_t;

typedef struct {
    pp_tok_t *v;
    int n, cap;
} pp_vec_t;

struct pp_macro {
    char *name;
    int name_len;
    char *body;                 /* the replacement list as text, for --cpp's predefines */
    pp_tok_t *toks;             /* the replacement list */
    int ntoks;
    char **params;              /* Parameter names (NULL for object-like) */
    int param_count;            /* -1 = object-like, >=0 = named parameters */
    char *va_name;              /* GNU `name...`: the variable arguments' name, else NULL */
    bool is_defined;
    bool is_variadic;           /* has ... as final parameter */
    bool soft;                  /* a predefine standing for a keyword: redefined freely */
    bool readonly;              /* a standard predefine: no directive defines or undefines it */
    int active;                 /* its replacements on the context stack: disabled while > 0 */
    pp_macro_t *hnext;          /* the next macro in its hash bucket */
};

/* A token sequence being read ahead of the file: a macro's replacement, an
 * argument being expanded, a token put back.  A barrier context ends an
 * isolated sequence: reading past its end yields a barrier token, not the
 * tokens beyond it. */
typedef struct {
    pp_vec_t toks;
    int pos;
    pp_macro_t *m;              /* the macro whose replacement this is, else NULL */
    bool barrier;
    bool borrowed;              /* toks belongs to someone else */
} pp_ctx_t;

/*===========================================================================
 * Conditional Stack
 *===========================================================================*/

typedef enum {
    PP_COND_ACTIVE,             /* Currently in active branch */
    PP_COND_INACTIVE,           /* Currently skipping this branch */
    PP_COND_DONE                /* Already had active branch, skip rest */
} pp_cond_state_t;

/* One open #if/#ifdef/#ifndef: where it is, for "no closing #endif", and
 * whether its #else has been seen. */
typedef struct {
    pp_cond_state_t state;
    bool else_seen;
    const char *kind;           /* "if", "ifdef", "ifndef" */
    const char *file;
    int line;
} pp_cond_t;

/*===========================================================================
 * Preprocessor State
 *===========================================================================*/

struct cc_preproc {
    cc_scanner_t *scanner;

    /* Macro table */
    /* Each macro is its own allocation, so a pointer to one stays valid while
     * the table grows (there is no fixed capacity: the ORCACDefs toolbox
     * headers alone define well over a thousand macros).  hash[] finds a name
     * without a scan of the whole table for every identifier. */
    pp_macro_t **macros;
    int macro_count, macro_cap;
    pp_macro_t *hash[PP_HASH_SIZE];

    /* Conditional compilation stack.  conds[0] is the file level; it grows
     * without a limit (a fixed 64 dropped the 64th #if silently and paired
     * every #else and #endif after it with the wrong one: CC-22).  Each file
     * balances its own conditionals, as in C 6.10p1 and ORCA/C: cond_base is
     * the depth at which the current file began. */
    pp_cond_t *conds;
    int cond_depth, cond_cap;
    int cond_base;

    /* Include search paths */
    char *include_paths[PP_MAX_INCLUDES];
    int include_path_count;

    /* Include stack (saved scanner states) */
    cc_scanner_t include_stack[PP_MAX_DEPTH];
    int include_cond_base[PP_MAX_DEPTH];    /* the includer's cond_base */
    int include_depth;
    char **owned_sources;      /* Included text and location names live through codegen */
    size_t owned_source_count, owned_source_capacity;

    /* Macro expansion */
    pp_ctx_t *ctx;
    int ctx_n, ctx_cap;
    int prescan_depth;
    bool pending_ws;            /* a macro before the next token expanded to nothing after white space */
    bool in_if;                 /* expanding a #if or #elif line */
    bool if_failed;             /* ...and an error has been reported in it */
    const char *if_file;
    int if_line;

    /* State */
    int prev_tok_line;          /* line of the token pp_lex scanned last (a directive's `#`) */
    const char *prev_src;       /* the buffer it was in; NULL forces a line start */
    size_t prev_end;            /* where it ended: a newline after it starts a line */
    int error_count;            /* Count of #error directives hit */
    const char *base_file;      /* the main source file: __BASE_FILE__ */
    int counter;                /* __COUNTER__ */
    bool no_expand;             /* input already preprocessed (--cpp): no macro expansion */
};

static bool pp_retain_source(cc_preproc_t *pp,char *buffer) {
    if(!buffer)goto failed;
    if(pp->owned_source_count==pp->owned_source_capacity) {
        if(pp->owned_source_capacity>SIZE_MAX/(2*sizeof(char*)))goto failed;
        size_t capacity=pp->owned_source_capacity?pp->owned_source_capacity*2:64;
        char **next=realloc(pp->owned_sources,capacity*sizeof(char*));
        if(!next)goto failed;
        pp->owned_sources=next;pp->owned_source_capacity=capacity;
    }
    pp->owned_sources[pp->owned_source_count++]=buffer;return true;
failed:
    fprintf(stderr,"cciigs: error: cannot retain preprocessor source/location\n");pp->error_count++;return false;
}

static void pp_oom(void) {
    fprintf(stderr, "cciigs: error: out of memory in the preprocessor\n");
    exit(1);
}


/*===========================================================================
 * Which preprocessor forms the mode allows (census group P)
 *
 * The owner's guardrail: GNU forms are added, not imposed.  A form is on when
 * the chosen standard has it or GNU mode (cc_gnu_extensions()) is on; in the
 * ISO/ORCA modes everything else behaves as it always did.
 *   _Pragma                     C99 (6.10.9), so the default mode too
 *   __VA_OPT__, __has_include   C23 (defined(__has_include) -- the operator
 *   and __has_c_attribute       itself was already evaluated in every mode)
 *   args...,                    GNU
 *   __COUNTER__, __BASE_FILE__,
 *   __INCLUDE_LEVEL__,
 *   __has_attribute, __has_builtin
 * `, ## __VA_ARGS__` drops its comma when the variable arguments are omitted
 * in every mode, as GCC does: in ISO C that invocation is not valid at all.
 *===========================================================================*/

static cc_std_t g_pp_std = CC_STD_C99;

static bool pp_allow_c99(void) { return g_pp_std >= CC_STD_C99 || cc_gnu_extensions(); }
static bool pp_allow_c23(void) { return g_pp_std >= CC_STD_C23 || cc_gnu_extensions(); }
static bool pp_allow_gnu(void) { return cc_gnu_extensions(); }

/* Built-in names that `defined` and #ifdef see as defined in this mode.  The
 * four standard dynamic macros are macros (C 6.10.8.1), so `#ifdef __LINE__`
 * holds; it did not until CC-28. */
static bool pp_builtin_defined(const char *name) {
    if (strcmp(name, "__LINE__") == 0 || strcmp(name, "__FILE__") == 0 ||
        strcmp(name, "__DATE__") == 0 || strcmp(name, "__TIME__") == 0)
        return true;
    /* _Pragma, wherever it is the operator: ORCA/C and gcc define it as a
     * read-only macro, so `#ifdef _Pragma` holds (CC-41) */
    if (pp_allow_c99() && strcmp(name, "_Pragma") == 0)
        return true;
    if (pp_allow_c23() && (strcmp(name, "__has_include") == 0 ||
                           strcmp(name, "__has_c_attribute") == 0 ||
                           strcmp(name, "__has_embed") == 0))
        return true;
    if (pp_allow_gnu() && (strcmp(name, "__has_attribute") == 0 ||
                           strcmp(name, "__has_builtin") == 0 ||
                           strcmp(name, "__COUNTER__") == 0 ||
                           strcmp(name, "__BASE_FILE__") == 0 ||
                           strcmp(name, "__INCLUDE_LEVEL__") == 0))
        return true;
    return false;
}

/* __has_attribute: the attributes parse_gnu_attributes() (parser.c) carries
 * out, or that are hints and checks a compiler may ignore.  Those it warns
 * are not implemented (section, cleanup, weak, ...) are absent, so a header
 * takes its fallback.  `used` holds by construction: cciigs drops no static. */
static const char *const pp_gnu_attrs[] = {
    "aligned", "packed", "unused", "used", "noreturn", "format", "format_arg",
    "cold", "hot", "pure", "const", "deprecated", "unavailable", "nonnull",
    "returns_nonnull", "warn_unused_result", "always_inline", "noinline",
    "noclone", "gnu_inline", "malloc", "alloc_size", "assume_aligned",
    "fallthrough", "may_alias", "sentinel", "visibility", "externally_visible",
    "no_instrument_function", "no_profile_instrument_function",
    "no_sanitize_address", "no_stack_protector", "designated_init",
    "counted_by", "nonstring", "artificial", "leaf", "nothrow", "flatten",
    "access", "maybe_unused", NULL };

/* F as a string literal: quotes, and a Windows path's backslashes escaped. */
static char *pp_quote(const char *f) {
    char *s = malloc(strlen(f) * 2 + 3), *o = s;
    if (!s) return NULL;
    *o++ = '"';
    for (; *f; f++) {
        if (*f == '\\' || *f == '"') *o++ = '\\';
        *o++ = *f;
    }
    *o++ = '"';
    *o = '\0';
    return s;
}

/* The date and time of translation (C 6.10.8.1), "Mmm dd yyyy" and
 * "hh:mm:ss" -- from SOURCE_DATE_EPOCH when it is set, so a build can be
 * reproduced, else the clock.  They were the host compiler's own __DATE__ and
 * __TIME__: the moment cciigs was built (CC-19). */
static const char *pp_translation_stamp(bool want_time) {
    static char date[16], tim[12];
    if (!date[0]) {
        time_t now = time(NULL);
        const char *sde = getenv("SOURCE_DATE_EPOCH");
        if (sde && *sde) now = (time_t)strtoll(sde, NULL, 10);
        struct tm *tm = sde && *sde ? gmtime(&now) : localtime(&now);
        static const char *const mon[] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                           "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };
        if (tm) {
            snprintf(date, sizeof(date), "%s %2d %04d", mon[tm->tm_mon % 12], tm->tm_mday,
                     tm->tm_year + 1900);
            snprintf(tim, sizeof(tim), "%02d:%02d:%02d", tm->tm_hour, tm->tm_min, tm->tm_sec);
        } else {
            strcpy(date, "Jan  1 1970");
            strcpy(tim, "00:00:00");
        }
    }
    return want_time ? tim : date;
}

/* The replacement text of a dynamic macro, or NULL; the caller frees it.
 * __LINE__ (LINE is the line it is on), __FILE__, __DATE__ and __TIME__ in
 * every mode, and GNU's __COUNTER__, __INCLUDE_LEVEL__ and __BASE_FILE__. */
static char *pp_dynamic_text(cc_preproc_t *pp, const char *name, int len, int line) {
    if (len < 8 || name[0] != '_' || name[1] != '_') return NULL;
    char buf[64];
    if (len == 8 && memcmp(name, "__LINE__", 8) == 0) {
        snprintf(buf, sizeof(buf), "%d", line);
        return strdup(buf);
    }
    if (len == 8 && memcmp(name, "__FILE__", 8) == 0)
        return pp_quote(pp->scanner && pp->scanner->file ? pp->scanner->file : "<input>");
    if (len == 8 && (memcmp(name, "__DATE__", 8) == 0 || memcmp(name, "__TIME__", 8) == 0)) {
        snprintf(buf, sizeof(buf), "\"%s\"", pp_translation_stamp(name[2] == 'T'));
        return strdup(buf);
    }
    if (!pp_allow_gnu() || len < 11) return NULL;
    if (len == 11 && memcmp(name, "__COUNTER__", 11) == 0) {
        snprintf(buf, sizeof(buf), "%d", pp->counter++);
        return strdup(buf);
    }
    if (len == 17 && memcmp(name, "__INCLUDE_LEVEL__", 17) == 0) {
        snprintf(buf, sizeof(buf), "%d", pp->include_depth);
        return strdup(buf);
    }
    if (len == 13 && memcmp(name, "__BASE_FILE__", 13) == 0)
        return pp_quote(pp->base_file ? pp->base_file : "<input>");
    return NULL;
}

/* __has_builtin: cciigs implements no __builtin_* function yet. */
static const char *const pp_builtins[] = { NULL };

static bool pp_name_in(const char *const *list, const char *name, int len) {
    /* the __name__ spelling is the same attribute */
    if (len > 4 && name[0] == '_' && name[1] == '_' &&
        name[len - 1] == '_' && name[len - 2] == '_') {
        name += 2; len -= 4;
    }
    for (int i = 0; list[i]; i++)
        if ((int)strlen(list[i]) == len && memcmp(list[i], name, len) == 0)
            return true;
    return false;
}

/* Names a directive may not define or undefine: `defined` (C 6.10.8p2) and
 * the standard dynamic macros, as ORCA/C's errors 10 ("cannot undefine
 * standard macros") and 5. */
static bool pp_standard_name(const char *name, bool undef) {
    (void)undef;
    return strcmp(name, "defined") == 0 || strcmp(name, "__LINE__") == 0 ||
           strcmp(name, "__FILE__") == 0 || strcmp(name, "__DATE__") == 0 ||
           strcmp(name, "__TIME__") == 0 ||
           (pp_allow_c99() && strcmp(name, "_Pragma") == 0);
}

/*===========================================================================
 * Token Vectors, Hide Sets and Contexts
 *===========================================================================*/

static void pp_vec_push(pp_vec_t *a, const pp_tok_t *t) {
    if (a->n == a->cap) {
        if (a->cap > INT32_MAX / 2) pp_oom();
        int cap = a->cap ? a->cap * 2 : 16;
        pp_tok_t *v = realloc(a->v, (size_t)cap * sizeof(*v));
        if (!v) pp_oom();
        a->v = v;
        a->cap = cap;
    }
    a->v[a->n++] = *t;
}

static void pp_vec_append(pp_vec_t *a, const pp_tok_t *v, int n) {
    for (int i = 0; i < n; i++) pp_vec_push(a, &v[i]);
}

static void pp_vec_free(pp_vec_t *a) {
    free(a->v);
    a->v = NULL;
    a->n = a->cap = 0;
}

/* M (NULL for an argument, a token put back or a barrier) is disabled while
 * the context is on the stack. */
static void pp_push_ctx(cc_preproc_t *pp, pp_vec_t toks, pp_macro_t *m, bool barrier, bool borrowed) {
    if (pp->ctx_n == pp->ctx_cap) {
        int cap = pp->ctx_cap ? pp->ctx_cap * 2 : 32;
        pp_ctx_t *c = realloc(pp->ctx, (size_t)cap * sizeof(*c));
        if (!c) pp_oom();
        pp->ctx = c;
        pp->ctx_cap = cap;
    }
    if (m) m->active++;
    pp->ctx[pp->ctx_n++] = (pp_ctx_t){ toks, 0, m, barrier, borrowed };
}

static void pp_pop_ctx(cc_preproc_t *pp) {
    pp_ctx_t *c = &pp->ctx[--pp->ctx_n];
    if (c->m) c->m->active--;
    if (!c->borrowed) free(c->toks.v);
}

/* T is read again next. */
static void pp_push_back(cc_preproc_t *pp, const pp_tok_t *t) {
    pp_vec_t v = {0};
    pp_vec_push(&v, t);
    pp_push_ctx(pp, v, NULL, false, false);
}

/*===========================================================================
 * Macro Table Operations
 *===========================================================================*/

static unsigned pp_hash(const char *s, size_t n) {
    unsigned h = 2166136261u;
    for (size_t i = 0; i < n; i++) h = (h ^ (unsigned char)s[i]) * 16777619u;
    return h & (PP_HASH_SIZE - 1);
}

static pp_macro_t *find_macro_n(cc_preproc_t *pp, const char *name, size_t len) {
    for (pp_macro_t *m = pp->hash[pp_hash(name, len)]; m; m = m->hnext)
        if (m->is_defined && (size_t)m->name_len == len && memcmp(m->name, name, len) == 0)
            return m;
    return NULL;
}

static pp_macro_t *find_macro(cc_preproc_t *pp, const char *name) {
    return find_macro_n(pp, name, strlen(name));
}

static void pp_macro_clear(pp_macro_t *m) {
    free(m->body);
    m->body = NULL;
    free(m->toks);
    m->toks = NULL;
    m->ntoks = 0;
    if (m->params) {
        for (int i = 0; i < m->param_count; i++) free(m->params[i]);
        free(m->params);
        m->params = NULL;
    }
    free(m->va_name);
    m->va_name = NULL;
    m->param_count = -1;
    m->is_variadic = false;
}

/* M is no longer defined.  It leaves the hash table, so a name that is
 * defined and undefined over and over leaves no chain behind; the struct
 * itself lives until the preprocessor is freed, since an invocation in
 * progress may hold it (a #define or #undef inside the invocation's own
 * argument list, C 6.10.3p11, freed its parameters under it). */
static void pp_undefine(cc_preproc_t *pp, pp_macro_t *m) {
    pp_macro_t **p = &pp->hash[pp_hash(m->name, (size_t)m->name_len)];
    while (*p && *p != m) p = &(*p)->hnext;
    if (*p) *p = m->hnext;
    m->hnext = NULL;
    m->is_defined = false;
}

/* A new, empty macro NAME, replacing any definition it has. */
static pp_macro_t *add_macro(cc_preproc_t *pp, const char *name) {
    pp_macro_t *m = find_macro(pp, name);
    if (m) pp_undefine(pp, m);

    if (pp->macro_count == pp->macro_cap) {
        int cap = pp->macro_cap ? pp->macro_cap * 2 : 256;
        pp_macro_t **next = realloc(pp->macros, (size_t)cap * sizeof(*next));
        if (!next) return NULL;
        pp->macros = next;
        pp->macro_cap = cap;
    }
    m = calloc(1, sizeof(*m));
    if (!m) return NULL;
    m->name = strdup(name);
    if (!m->name) { free(m); return NULL; }
    m->name_len = (int)strlen(name);
    pp->macros[pp->macro_count++] = m;
    m->is_defined = true;
    m->param_count = -1;  /* Object-like by default */
    unsigned h = pp_hash(name, (size_t)m->name_len);
    m->hnext = pp->hash[h];
    pp->hash[h] = m;
    return m;
}

/*===========================================================================
 * Conditional State
 *===========================================================================*/

static bool pp_is_active(cc_preproc_t *pp) {
    /* All levels must be active */
    for (int i = 0; i <= pp->cond_depth; i++) {
        if (pp->conds[i].state != PP_COND_ACTIVE) return false;
    }
    return true;
}

static void pp_cond_error(cc_preproc_t *pp, const char *file, int line, const char *msg) {
    fprintf(stderr, "%s:%d: error: %s\n", file ? file : "<input>", line, msg);
    pp->error_count++;
    if (pp->in_if) pp->if_failed = true;
}

/* The line of the directive being handled: its `#` was the last token
 * pp_lex scanned (the directive's own words are read directly). */
static int pp_directive_line(cc_preproc_t *pp) { return pp->prev_tok_line; }

static void skip_to_eol(cc_scanner_t *s);
static bool pp_rest_of_line_blank(const cc_scanner_t *s);

/* After the last operand of directive WHAT: anything more on the line is
 * ORCA/C's error 11, "end of line expected" (DoUndef, ProcessIf, DoElse,
 * DoEndif, GetFileName), and in GNU mode a warning, as gcc's.  It was
 * skipped in silence, so `#endif FOO` was accepted and `#undef A B`
 * quietly left B alone.  A comment is no token.  The line is consumed. */
static void pp_end_directive(cc_preproc_t *pp, const char *what) {
    if (!pp_rest_of_line_blank(pp->scanner)) {
        const char *file = pp->scanner->file ? pp->scanner->file : "<input>";
        char msg[80];
        snprintf(msg, sizeof(msg), "extra tokens at end of #%s directive", what);
        if (cc_gnu_extensions())
            fprintf(stderr, "%s:%d: warning: %s\n", file, pp_directive_line(pp), msg);
        else
            pp_cond_error(pp, pp->scanner->file, pp_directive_line(pp), msg);
    }
    skip_to_eol(pp->scanner);
}

/* True when every group enclosing the innermost one is being read: there a
 * conditional directive is read in full, and in a skipped group only as
 * far as its name (C 6.10p4). */
static bool pp_parent_active(const cc_preproc_t *pp) {
    for (int i = 0; i < pp->cond_depth; i++)
        if (pp->conds[i].state != PP_COND_ACTIVE) return false;
    return true;
}

static void pp_cond_push(cc_preproc_t *pp, pp_cond_state_t state, const char *kind) {
    if (pp->cond_depth + 1 >= pp->cond_cap) {
        int cap = pp->cond_cap ? pp->cond_cap * 2 : 16;
        pp_cond_t *grown = realloc(pp->conds, (size_t)cap * sizeof(*grown));
        if (!grown) {
            pp_cond_error(pp, pp->scanner->file, pp_directive_line(pp),
                          "out of memory for conditional nesting");
            return;
        }
        pp->conds = grown;
        pp->cond_cap = cap;
    }
    pp->cond_depth++;
    pp->conds[pp->cond_depth] = (pp_cond_t){ state, false, kind,
                                             pp->scanner->file, pp_directive_line(pp) };
}

/* The end of a file: every conditional it opened must be closed in it (ORCA/C
 * CheckConditionals, error 21).  They are reported and dropped, so the
 * includer continues at the depth it had. */
static void pp_cond_close_file(cc_preproc_t *pp) {
    for (; pp->cond_depth > pp->cond_base; pp->cond_depth--) {
        pp_cond_t *c = &pp->conds[pp->cond_depth];
        char msg[64];
        snprintf(msg, sizeof(msg), "#%s has no closing #endif", c->kind);
        pp_cond_error(pp, c->file, c->line, msg);
    }
}

/* A #else, #elif or #endif needs an #if opened in the same file. */
static bool pp_cond_open_here(cc_preproc_t *pp, const char *directive) {
    if (pp->cond_depth > pp->cond_base) return true;
    char msg[64];
    snprintf(msg, sizeof(msg), "#%s without #if", directive);
    pp_cond_error(pp, pp->scanner->file, pp_directive_line(pp), msg);
    return false;
}

/*===========================================================================
 * Reading Tokens
 *===========================================================================*/

/* Blank within a line: space and tab, and in the IIgs modes ORCA/C's
 * backspace and $CA (CC-23). */
static bool pp_hspace(char c) {
    return c == ' ' || c == '\t' || cc_orca_hspace((unsigned char)c);
}

/* Move past blanks and comments on the current line -- a block comment may
 * run onto later lines, and the line goes on after it (C 5.1.1.2 phase 3).
 * True when a token follows on the line; *WS says whether anything was
 * passed.  The newline is not consumed. */
static bool pp_line_more(cc_scanner_t *s, bool *ws) {
    size_t start = s->pos;
    while (s->pos < s->source_len) {
        char c = s->source[s->pos];
        if (c == '\n') break;
        if (pp_hspace(c) || c == '\r' || c == '\v' || c == '\f') {
            s->pos++;
            s->col++;
            continue;
        }
        if (c == '/' && s->pos + 1 < s->source_len && s->source[s->pos + 1] == '/') {
            while (s->pos < s->source_len && s->source[s->pos] != '\n') { s->pos++; s->col++; }
            break;
        }
        if (c == '/' && s->pos + 1 < s->source_len && s->source[s->pos + 1] == '*') {
            s->pos += 2;
            s->col += 2;
            while (s->pos < s->source_len &&
                   !(s->source[s->pos] == '*' && s->pos + 1 < s->source_len &&
                     s->source[s->pos + 1] == '/')) {
                if (s->source[s->pos] == '\n') { s->line++; s->col = 1; }
                else s->col++;
                s->pos++;
            }
            if (s->pos < s->source_len) { s->pos += 2; s->col += 2; }
            continue;
        }
        break;
    }
    cc_scanner_sync_line(s);
    *ws = s->pos > start;
    return s->pos < s->source_len && s->source[s->pos] != '\n';
}

static cc_token_t pp_scan_quiet(cc_scanner_t *s) {
    cc_scanner_set_quiet(true);
    cc_token_t t = cc_scan(s);
    cc_scanner_set_quiet(false);
    return t;
}

/* Whether the character at P of SRC continues a preprocessing number
 * (C 6.4.8): digits, letters, `_`, `.`, a sign after e E p P, and a digit
 * separator (the scanner takes those in every mode). */
static bool pp_ppnum_cont(const char *src, size_t len, size_t p) {
    unsigned char c = (unsigned char)src[p];
    if ((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
        c == '_' || c == '.')
        return true;
    if ((c == '+' || c == '-') && p > 0 &&
        (src[p - 1] == 'e' || src[p - 1] == 'E' || src[p - 1] == 'p' || src[p - 1] == 'P'))
        return true;
    if (c == '\'' && p + 1 < len) {
        unsigned char d = (unsigned char)src[p + 1];
        return (d >= '0' && d <= '9') || (d >= 'a' && d <= 'z') || (d >= 'A' && d <= 'Z') || d == '_';
    }
    return false;
}

/* The next token, a preprocessing number taken whole.  The scanner stops a
 * number where a C constant ends, so `7fff` was 7 and fff: `0x ## 7fff`
 * pasted 0x7 and a macro could replace an "integer suffix".  A number that
 * goes on is one token, rejected (quietly, as every token here is) when it
 * is not one constant -- `0xE+12` is one invalid pp-number, not 0xE + 12. */
static cc_token_t pp_scan(cc_scanner_t *s) {
    cc_token_t t = pp_scan_quiet(s);
    if (t.type == TOK_EOF || t.type == TOK_STRING_LIT || t.type == TOK_CHAR_LIT ||
        !t.start || t.length <= 0)
        return t;
    char c0 = t.start[0];
    if (!((c0 >= '0' && c0 <= '9') ||
          (c0 == '.' && t.length > 1 && t.start[1] >= '0' && t.start[1] <= '9')))
        return t;
    if (t.start + t.length != s->source + s->pos) return t;
    size_t p = s->pos;
    while (p < s->source_len && pp_ppnum_cont(s->source, s->source_len, p)) p++;
    if (p == s->pos) return t;
    size_t n = p - (size_t)(t.start - s->source);
    s->col += (int)(p - s->pos);
    s->pos = p;

    cc_scanner_t ts;
    cc_scanner_init(&ts, t.start, n, s->file);
    ts.line = t.line;
    ts.col = t.col;
    cc_token_t a = pp_scan_quiet(&ts);
    size_t used = ts.pos;
    cc_token_t r = t;
    r.length = (int)n;
    if (a.type != TOK_ERROR && a.type != TOK_EOF && used == n) {
        r.type = a.type;
        r.val = a.val;
    } else {
        r.type = TOK_ERROR;
        if (a.type == TOK_ERROR) {
            memcpy(s->error_msg, ts.error_msg, sizeof(s->error_msg));
        } else {
            bool flt = a.type == TOK_FLOAT_LIT || a.type == TOK_DOUBLE_LIT;
            snprintf(s->error_msg, sizeof(s->error_msg),
                     "%s:%d:%d: error: invalid suffix \"%.*s\" on %s constant",
                     s->file ? s->file : "<input>", t.line, t.col,
                     (int)(n - used > 40 ? 40 : n - used), t.start + used,
                     flt ? "floating" : "integer");
        }
    }
    cc_scanner_free(&ts);
    return r;
}

/* Discard the rest of the directive's line: its tokens, so a comment, or a
 * literal holding a comment opener, is read as one (C 5.1.1.2 phase 3).
 * This stepped over characters to the newline, so a block comment opened
 * after `#endif` and closed on the next line left that line's part of the
 * comment in the token stream. */
static void skip_to_eol(cc_scanner_t *s) {
    bool ws;
    while (pp_line_more(s, &ws)) {
        cc_token_t t = pp_scan_quiet(s);
        if (t.type == TOK_STRING_LIT) free((void *)t.val.str.data);
        if (t.type == TOK_EOF) break;
    }
}

/* Whether nothing but blanks and comments is left on the directive's line.
 * Nothing is consumed.  A block comment is blank however many lines it
 * spans, and the line goes on after it: a comment that ran past the line was
 * taken as not blank, so `#undef` followed by a comment ending on the next
 * line took the first token after the comment as the macro's name. */
static bool pp_rest_of_line_blank(const cc_scanner_t *s) {
    size_t p = s->pos;
    while (p < s->source_len) {
        char c = s->source[p];
        if (pp_hspace(c) || c == '\r' || c == '\v' || c == '\f') { p++; continue; }
        if (c == '/' && p + 1 < s->source_len && s->source[p + 1] == '/') return true;
        if (c == '/' && p + 1 < s->source_len && s->source[p + 1] == '*') {
            size_t q = p + 2;
            while (q + 1 < s->source_len && !(s->source[q] == '*' && s->source[q + 1] == '/'))
                q++;
            if (q + 1 >= s->source_len) return true;
            p = q + 2;
            continue;
        }
        return c == '\n';
    }
    return true;
}

/* The rest of the line as text, for #error, #warning and #line: blanks at
 * either end trimmed, a comment one space (it may span lines), and a
 * backslash-newline joined.  A fixed 4 KB buffer used to truncate it. */
static char *read_to_eol(cc_scanner_t *s) {
    size_t start = s->pos;
    while (s->pos < s->source_len && (pp_hspace(s->source[s->pos])))
        s->pos++;

    /* buf_len < cap always, so there is room for one more byte and the NUL. */
    size_t cap = 256;
    char *buf = malloc(cap);
    if (!buf) return NULL;
    size_t buf_len = 0;
    char quote = 0;
    int lines = 0;

    while (s->pos < s->source_len) {
        char c = s->source[s->pos];
        if (c == '\n') {
            /* Check if previous non-whitespace char was backslash */
            size_t check = buf_len;
            while (check > 0 && (pp_hspace(buf[check - 1]) || buf[check - 1] == '\r'))
                check--;
            if (check > 0 && buf[check - 1] == '\\') {
                buf_len = check - 1;
                c = ' ';
                s->pos++;
                lines++;
                while (s->pos < s->source_len && pp_hspace(s->source[s->pos])) s->pos++;
            } else {
                break;  /* Normal end of line */
            }
        } else if (!quote && c == '/' && s->pos + 1 < s->source_len && s->source[s->pos + 1] == '/') {
            while (s->pos < s->source_len && s->source[s->pos] != '\n') s->pos++;
            continue;
        } else if (!quote && c == '/' && s->pos + 1 < s->source_len && s->source[s->pos + 1] == '*') {
            s->pos += 2;
            while (s->pos < s->source_len &&
                   !(s->source[s->pos] == '*' && s->pos + 1 < s->source_len && s->source[s->pos + 1] == '/')) {
                if (s->source[s->pos] == '\n') lines++;
                s->pos++;
            }
            if (s->pos < s->source_len) s->pos += 2;
            c = ' ';
        } else {
            if (quote && c == '\\' && s->pos + 1 < s->source_len && s->source[s->pos + 1] != '\n') {
                if (buf_len + 2 >= cap) {
                    char *nbuf = realloc(buf, cap * 2);
                    if (!nbuf) { free(buf); return NULL; }
                    buf = nbuf;
                    cap *= 2;
                }
                buf[buf_len++] = c;
                s->pos++;
                c = s->source[s->pos];
            } else if (c == '"' || c == '\'') {
                quote = quote == c ? 0 : quote ? quote : c;
            }
            s->pos++;
        }
        if (buf_len + 1 >= cap) {
            char *nbuf = realloc(buf, cap * 2);
            if (!nbuf) { free(buf); return NULL; }
            buf = nbuf;
            cap *= 2;
        }
        buf[buf_len++] = c;
    }
    if (lines) {
        s->line += lines;
        s->col = 1;
    } else {
        s->col += (int)(s->pos - start);
    }
    cc_scanner_sync_line(s);

    while (buf_len > 0 && (pp_hspace(buf[buf_len - 1]) || buf[buf_len - 1] == '\r'))
        buf_len--;
    buf[buf_len] = '\0';
    return buf;
}

/* TOK as the preprocessor holds it (see pp_tok_t).  S scanned it. */
static pp_tok_t pp_wrap(cc_preproc_t *pp, cc_token_t tok, bool ws, const cc_scanner_t *s) {
    pp_tok_t t;
    memset(&t, 0, sizeof(t));
    t.tok = tok;
    t.ws = ws;
    t.param = -1;
    if (tok.type == TOK_STRING_LIT) {
        free((void *)tok.val.str.data);
        t.tok.val.str.data = NULL;
    } else if (tok.type == TOK_ERROR) {
        char *m = strdup(s->error_msg);
        if (m && !pp_retain_source(pp, m)) { free(m); m = NULL; }
        t.err = m;
    }
    return t;
}

/* The rest of the directive's line, as tokens, unexpanded. */
static void pp_read_line(cc_preproc_t *pp, cc_scanner_t *s, pp_vec_t *out) {
    bool ws;
    while (pp_line_more(s, &ws)) {
        cc_token_t tok = pp_scan(s);
        if (tok.type == TOK_EOF) break;
        pp_tok_t t = pp_wrap(pp, tok, ws, s);
        pp_vec_push(out, &t);
    }
}

static void pp_discard_line(cc_preproc_t *pp, cc_scanner_t *s) {
    (void)pp;
    skip_to_eol(s);
}

/* A macro or parameter name: an identifier, OR a keyword spelled as one.
 * C keywords are ordinary identifiers to the preprocessor, and real headers
 * redefine them (`#define inline __inline__`, `#define __const const`).
 * Requiring TOK_IDENT ignored those #defines silently -- and left the rest of
 * the directive line in the token stream (census group P). */
static bool pp_tok_is_name(cc_token_t t) {
    switch (t.type) {
        case TOK_INT_LIT: case TOK_LONG_LIT: case TOK_UINT_LIT: case TOK_ULONG_LIT:
        case TOK_LLONG_LIT: case TOK_ULLONG_LIT: case TOK_FLOAT_LIT:
        case TOK_DOUBLE_LIT: case TOK_CHAR_LIT: case TOK_STRING_LIT: case TOK_ERROR:
            return false;
        default:
            break;
    }
    if (t.length <= 0 || !t.start) return false;
    char c = t.start[0];
    return c == '_' || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

static bool pp_tok_spelt(const cc_token_t *t, const char *s) {
    size_t n = strlen(s);
    return t->length == (int)n && t->start && memcmp(t->start, s, n) == 0;
}

/* A token's spelling, with an ORCA Mac Roman operator in ASCII: ORCA/C's
 * Merge pastes by token kind, so `« ## =` is `<<=` (CC-23). */
static const char *pp_spelling(const cc_token_t *t, int *len) {
    if (t->length == 1 && t->start &&
        cc_orca_glyph_token((unsigned char)t->start[0]) == t->type) {
        const char *a = cc_token_name(t->type);
        *len = (int)strlen(a);
        return a;
    }
    *len = t->length;
    return t->start;
}

/* The token TEXT spells: true when it is exactly one valid token.  TEXT is
 * copied and kept, since the token points into it. */
static bool pp_text_tok(cc_preproc_t *pp, const char *text, size_t len, pp_tok_t *out) {
    char *copy = malloc(len + 1);
    if (!copy) pp_oom();
    memcpy(copy, text, len);
    copy[len] = '\0';
    if (!pp_retain_source(pp, copy)) { free(copy); copy = NULL; }
    cc_scanner_t ts;
    cc_scanner_init(&ts, copy ? copy : "", copy ? len : 0, "<macro>");
    cc_token_t a = pp_scan(&ts);
    *out = pp_wrap(pp, a, false, &ts);
    cc_token_t b = a.type == TOK_EOF ? a : pp_scan(&ts);
    if (b.type == TOK_STRING_LIT) free((void *)b.val.str.data);
    cc_scanner_free(&ts);
    /* A pp-number need not be a valid constant (`1x` pastes): it is one
     * preprocessing token, rejected only if it reaches the parser or #if. */
    bool one = a.type != TOK_EOF && b.type == TOK_EOF &&
               (a.type != TOK_ERROR || (a.length > 0 && ((a.start[0] >= '0' && a.start[0] <= '9') ||
                                                         a.start[0] == '.')));
    return one;
}

static pp_tok_t pp_int_tok(int value, const pp_tok_t *site) {
    static const char *const digits[] = { "0", "1", "2" };
    pp_tok_t t;
    memset(&t, 0, sizeof(t));
    t.tok.type = TOK_INT_LIT;
    t.tok.start = digits[value];
    t.tok.length = 1;
    t.tok.val.int_val = value;
    t.tok.file = site->tok.file;
    t.tok.line = site->tok.line;
    t.tok.col = site->tok.col;
    t.ws = site->ws;
    t.param = -1;
    return t;
}

/*===========================================================================
 * #define and #undef
 *===========================================================================*/

static char *pp_body_text(const pp_vec_t *b) {
    size_t cap = 1;
    for (int i = 0; i < b->n; i++) cap += (size_t)b->v[i].tok.length + 8;
    char *s = malloc(cap), *o = s;
    if (!s) pp_oom();
    for (int i = 0; i < b->n; i++) {
        int n;
        const char *sp = pp_spelling(&b->v[i].tok, &n);
        if (i > 0 && b->v[i].ws) *o++ = ' ';
        memcpy(o, sp, (size_t)n);
        o += n;
    }
    *o = '\0';
    return s;
}

/* Whether a replacement list is the same as M's (C 6.10.3p2).  White space
 * is not compared, as ORCA/C's Define does not (it compares token values). */
static bool pp_same_definition(const pp_macro_t *m, int np, char **params, const char *va_name,
                               bool variadic, const pp_vec_t *body) {
    if (m->param_count != np || m->is_variadic != variadic || m->ntoks != body->n) return false;
    if ((m->va_name == NULL) != (va_name == NULL) || (va_name && strcmp(m->va_name, va_name) != 0))
        return false;
    for (int i = 0; i < np; i++)
        if (strcmp(m->params[i], params[i]) != 0) return false;
    for (int i = 0; i < body->n; i++) {
        const pp_tok_t *a = &m->toks[i], *b = &body->v[i];
        int al, bl;
        const char *as = pp_spelling(&a->tok, &al), *bs = pp_spelling(&b->tok, &bl);
        if (a->tok.type != b->tok.type || a->param != b->param || al != bl ||
            memcmp(as, bs, (size_t)al) != 0)
            return false;
    }
    return true;
}

static int pp_find_param(char **params, int np, const cc_token_t *t) {
    for (int i = 0; i < np; i++)
        if (pp_tok_spelt(t, params[i])) return i;
    return -1;
}

/* A #define: the directive's line, or (DIRECTIVE false) a definition from
 * the command line or a predefine, read by its own scanner S.  Every
 * malformed definition was accepted, as far as the text allowed: a missing
 * name or a number defined nothing in silence, a parameter list was read a
 * character at a time without checking its commas, and `#`, `##` and
 * __VA_ARGS__ were never checked (CC-28). */
static void pp_define(cc_preproc_t *pp, cc_scanner_t *s, bool directive) {
    const char *file = s->file;
    int line = directive ? pp_directive_line(pp) : s->line;
    char msg[160];
    char *name = NULL, *va_name = NULL;
    char **params = NULL;
    int np = -1;
    bool variadic = false, ws;
    pp_vec_t body = {0};

#define PP_DEF_FAIL(...) do { snprintf(msg, sizeof(msg), __VA_ARGS__); \
                              pp_cond_error(pp, file, line, msg); goto fail; } while (0)

    if (!pp_line_more(s, &ws)) {
        pp_cond_error(pp, file, line, "no macro name given in #define directive");
        return;
    }
    cc_token_t nt = pp_scan_quiet(s);
    if (nt.type == TOK_STRING_LIT) free((void *)nt.val.str.data);
    if (!pp_tok_is_name(nt)) PP_DEF_FAIL("macro names must be identifiers");
    name = cc_token_text(&nt);
    if (!name) pp_oom();
    if (directive && pp_standard_name(name, false))
        PP_DEF_FAIL("\"%.60s\" cannot be used as a macro name", name);
    if (strcmp(name, "__VA_ARGS__") == 0 || strcmp(name, "__VA_OPT__") == 0)
        PP_DEF_FAIL("%s can only appear in the expansion of a variadic macro", name);

    /* A function-like macro: '(' immediately after the name. */
    if (s->pos < s->source_len && s->source[s->pos] == '(' &&
        nt.start + nt.length == s->source + s->pos) {
        s->pos++;
        s->col++;
        np = 0;
        int cap = 0;
        bool after_comma = false;
        for (;;) {
            if (!pp_line_more(s, &ws)) PP_DEF_FAIL("missing ')' in macro parameter list");
            cc_token_t p = pp_scan_quiet(s);
            if (p.type == TOK_STRING_LIT) free((void *)p.val.str.data);
            if (p.type == TOK_RPAREN && np == 0 && !after_comma) break;
            if (p.type == TOK_ELLIPSIS) {
                variadic = true;
                if (!pp_line_more(s, &ws) || pp_scan_quiet(s).type != TOK_RPAREN)
                    PP_DEF_FAIL("missing ')' after \"...\" in macro parameter list");
                break;
            }
            if (!pp_tok_is_name(p)) PP_DEF_FAIL("expected a parameter name in macro parameter list");
            char *pn = cc_token_text(&p);
            if (!pn) pp_oom();
            if (strcmp(pn, "__VA_ARGS__") == 0) {
                free(pn);
                PP_DEF_FAIL("__VA_ARGS__ cannot be a macro parameter name");
            }
            if (pp_find_param(params, np, &p) >= 0) {
                snprintf(msg, sizeof(msg), "duplicate macro parameter \"%.60s\"", pn);
                free(pn);
                pp_cond_error(pp, file, line, msg);
                goto fail;
            }
            if (!pp_line_more(s, &ws)) {
                free(pn);
                PP_DEF_FAIL("missing ')' in macro parameter list");
            }
            cc_token_t sep = pp_scan_quiet(s);
            if (sep.type == TOK_STRING_LIT) free((void *)sep.val.str.data);
            if (sep.type == TOK_ELLIPSIS) {
                /* GNU named variadic parameter, `args...` */
                va_name = pn;
                variadic = true;
                if (!pp_line_more(s, &ws) || pp_scan_quiet(s).type != TOK_RPAREN)
                    PP_DEF_FAIL("missing ')' after \"...\" in macro parameter list");
                break;
            }
            if (np == cap) {
                cap = cap ? cap * 2 : 8;
                char **g = realloc(params, (size_t)cap * sizeof(*g));
                if (!g) pp_oom();
                params = g;
            }
            params[np++] = pn;
            if (sep.type == TOK_RPAREN) break;
            if (sep.type != TOK_COMMA) PP_DEF_FAIL("expected ',' or ')' in macro parameter list");
            after_comma = true;
        }
    }

    /* The replacement list */
    pp_read_line(pp, s, &body);
    /* C99 6.10.3p3, a constraint: white space between an object-like
     * macro's name and its replacement list (a comment is white space).
     * `#define A+1` defines A as +1 either way; it was not diagnosed.  A
     * warning, as gcc's: ORCA/C reports it only under #pragma lint (170). */
    if (directive && np < 0 && body.n && !body.v[0].ws && pp_allow_c99())
        fprintf(stderr, "%s:%d: warning: ISO C99 requires whitespace after the macro name\n",
                file ? file : "<input>", line);
    if (body.n) body.v[0].ws = false;
    for (int i = 0; i < body.n; i++) {
        pp_tok_t *t = &body.v[i];
        if (!pp_tok_is_name(t->tok)) continue;
        if (np >= 0) {
            t->param = (short)pp_find_param(params, np, &t->tok);
            if (t->param < 0 && va_name && pp_tok_spelt(&t->tok, va_name)) t->param = (short)np;
        }
        if (pp_tok_spelt(&t->tok, "__VA_ARGS__")) {
            if (!variadic || va_name)
                PP_DEF_FAIL("__VA_ARGS__ can only appear in the expansion of a C99 variadic macro");
            t->param = (short)np;
        } else if (pp_allow_c23() && pp_tok_spelt(&t->tok, "__VA_OPT__")) {
            /* C23 6.10.4.1p1-3.  A __VA_OPT__ not followed by '(' was
             * accepted, and its expansion dropped the tokens after it. */
            if (!variadic)
                PP_DEF_FAIL("__VA_OPT__ can only appear in the expansion of a C23 variadic macro");
            if (i + 1 >= body.n || body.v[i + 1].tok.type != TOK_LPAREN)
                PP_DEF_FAIL("__VA_OPT__ must be followed by a parenthesized token sequence");
            int depth = 0, j;
            for (j = i + 1; j < body.n; j++) {
                if (body.v[j].tok.type == TOK_LPAREN) depth++;
                else if (body.v[j].tok.type == TOK_RPAREN && --depth == 0) break;
                else if (pp_tok_spelt(&body.v[j].tok, "__VA_OPT__"))
                    PP_DEF_FAIL("__VA_OPT__ may not appear in a __VA_OPT__ operand");
            }
            if (j >= body.n) PP_DEF_FAIL("unterminated __VA_OPT__");
            if (j > i + 2 && (body.v[i + 2].tok.type == TOK_HASH_HASH ||
                              body.v[j - 1].tok.type == TOK_HASH_HASH))
                PP_DEF_FAIL("'##' cannot appear at either end of __VA_OPT__");
            t->param = PP_VA_OPT;
        }
    }
    for (int i = 0; i < body.n && np >= 0; i++)
        if (body.v[i].tok.type == TOK_HASH &&
            (i + 1 >= body.n || (body.v[i + 1].param < 0 && body.v[i + 1].param != PP_VA_OPT)))
            PP_DEF_FAIL("'#' is not followed by a macro parameter");
    if (body.n && (body.v[0].tok.type == TOK_HASH_HASH || body.v[body.n - 1].tok.type == TOK_HASH_HASH))
        PP_DEF_FAIL("'##' cannot appear at either end of a macro expansion");

    /* C 6.10.3p2; ORCA/C error 5, "cannot redefine a macro". */
    pp_macro_t *old = directive ? find_macro(pp, name) : NULL;
    /* A standard predefine is read-only to ORCA/C, even redefined the same;
     * GCC warns, even then, and takes the new definition (CC-41). */
    if (old && old->readonly) {
        if (!pp_allow_gnu())
            PP_DEF_FAIL("cannot redefine standard macro \"%.60s\"", name);
        fprintf(stderr, "%s:%d: warning: \"%s\" redefined\n", file ? file : "<input>", line, name);
    } else if (old && !old->soft && !pp_same_definition(old, np, params, va_name, variadic, &body)) {
        if (pp_allow_gnu()) {
            fprintf(stderr, "%s:%d: warning: \"%s\" redefined\n", file ? file : "<input>", line, name);
        } else {
            snprintf(msg, sizeof(msg), "cannot redefine macro \"%.60s\" differently", name);
            pp_cond_error(pp, file, line, msg);
        }
    }

    pp_macro_t *m = add_macro(pp, name);
    if (!m) pp_oom();
    m->body = pp_body_text(&body);
    m->toks = body.v;
    m->ntoks = body.n;
    m->params = params;
    m->param_count = np;
    m->va_name = va_name;
    m->is_variadic = variadic;
    free(name);
    return;

fail:
#undef PP_DEF_FAIL
    if (params)
        for (int i = 0; i < np; i++) free(params[i]);
    free(params);
    free(va_name);
    free(name);
    pp_vec_free(&body);
    pp_discard_line(pp, s);
}

static void handle_undef(cc_preproc_t *pp) {
    /* As #ifdef: a bare #undef took the first token of the next line. */
    if (pp_rest_of_line_blank(pp->scanner)) {
        pp_cond_error(pp, pp->scanner->file, pp_directive_line(pp),
                      "no macro name given in #undef directive");
        return;
    }
    cc_token_t name_tok = pp_scan_quiet(pp->scanner);
    if (name_tok.type == TOK_STRING_LIT) free((void *)name_tok.val.str.data);
    if (!pp_tok_is_name(name_tok)) {
        pp_cond_error(pp, pp->scanner->file, pp_directive_line(pp),
                      "macro names must be identifiers");
        skip_to_eol(pp->scanner);
        return;
    }

    char *name = cc_token_text(&name_tok);
    if (name && pp_standard_name(name, true)) {
        char msg[96];
        snprintf(msg, sizeof(msg), "cannot undefine standard macro %.60s", name);
        pp_cond_error(pp, pp->scanner->file, pp_directive_line(pp), msg);
    } else if (name) {
        pp_macro_t *m = find_macro(pp, name);
        /* ORCA/C error 10; GCC warns and undefines it (CC-41) */
        if (m && m->readonly && !pp_allow_gnu()) {
            char msg[96];
            snprintf(msg, sizeof(msg), "cannot undefine standard macro %.60s", name);
            pp_cond_error(pp, pp->scanner->file, pp_directive_line(pp), msg);
            m = NULL;
        } else if (m && m->readonly) {
            fprintf(stderr, "%s:%d: warning: undefining \"%s\"\n",
                    pp->scanner->file ? pp->scanner->file : "<input>", pp_directive_line(pp), name);
        }
        if (m) pp_undefine(pp, m);
    }
    free(name);
    pp_end_directive(pp, "undef");
}

/* The rest of an #ifdef-style line WHAT: true when it names a macro whose
 * definedness is WANT.  EVALUATED says whether its operand is read for an
 * answer; only then is a missing or non-identifier operand diagnosed.
 * Without a name the group is not taken either way.  The line is consumed. */
static bool pp_ifdef_test(cc_preproc_t *pp, const char *what, bool want, bool evaluated) {
    bool defined = false, named = false;
    /* With nothing after it, the name was read from the next line, so a bare
     * `#ifndef` ate the `#` of the `#endif` below it (CC-22). */
    if (pp_rest_of_line_blank(pp->scanner)) {
        if (evaluated) {
            char msg[64];
            snprintf(msg, sizeof(msg), "no macro name given in #%s directive", what);
            pp_cond_error(pp, pp->scanner->file, pp_directive_line(pp), msg);
        }
    } else {
        cc_token_t name_tok = pp_scan_quiet(pp->scanner);
        if (name_tok.type == TOK_STRING_LIT) free((void *)name_tok.val.str.data);
        named = pp_tok_is_name(name_tok);
        if (named) {
            char *name = cc_token_text(&name_tok);
            defined = find_macro(pp, name) != NULL || pp_builtin_defined(name);
            free(name);
        } else if (evaluated) {
            pp_cond_error(pp, pp->scanner->file, pp_directive_line(pp),
                          "macro names must be identifiers");
        }
    }
    if (named && evaluated)
        pp_end_directive(pp, what);
    else
        skip_to_eol(pp->scanner);
    return named && defined == want;
}

static void handle_ifdef(cc_preproc_t *pp, bool is_ifndef) {
    /* CC-08: test the parent before pushing, for the same reason as `#if`. */
    bool parent_active = pp_is_active(pp);
    const char *what = is_ifndef ? "ifndef" : "ifdef";
    /* A skipped #ifdef still opens a group, closed by its #endif. */
    bool active = pp_ifdef_test(pp, what, !is_ifndef, parent_active);
    pp_cond_push(pp, (parent_active && active) ? PP_COND_ACTIVE : PP_COND_INACTIVE, what);
}

/* C23 #elifdef NAME and #elifndef NAME (6.10.2): #elif defined NAME and
 * #elif !defined NAME.  GCC takes them in its GNU modes before C23 as well;
 * in strict ISO modes before C23 they are no directive at all, ignored in a
 * skipped group (6.10p4) and unknown in a read one.  Before this they were
 * that in every mode, so in C23 the #else after `#if 0 / #elifdef DEFINED`
 * was taken instead of the #elifdef's group. */
static void handle_elifdef(cc_preproc_t *pp, bool is_ndef) {
    const char *what = is_ndef ? "elifndef" : "elifdef";
    if (!pp_cond_open_here(pp, what)) {
        skip_to_eol(pp->scanner);
        return;
    }
    pp_cond_t *c = &pp->conds[pp->cond_depth];
    if (c->else_seen) {
        char msg[64];
        snprintf(msg, sizeof(msg), "#%s after #else", what);
        pp_cond_error(pp, pp->scanner->file, pp_directive_line(pp), msg);
        skip_to_eol(pp->scanner);
    } else if (c->state == PP_COND_INACTIVE) {
        /* Evaluated only when no earlier group was taken and the enclosing
         * group is read, as for #elif. */
        bool evaluated = pp_parent_active(pp);
        bool taken = pp_ifdef_test(pp, what, !is_ndef, evaluated);
        if (evaluated && taken) c->state = PP_COND_ACTIVE;
    } else {
        skip_to_eol(pp->scanner);
        c->state = PP_COND_DONE;
    }
}

/* #else and #elif after #else, and any of the three without an #if, were
 * ignored, and a #endif closed the includer's #if (CC-22).  They are checked
 * in skipped groups too, as in GCC: the structure is there to be read. */
static void handle_else(cc_preproc_t *pp) {
    if (pp->cond_depth <= pp->cond_base || !pp_parent_active(pp)) skip_to_eol(pp->scanner);
    else pp_end_directive(pp, "else");
    if (!pp_cond_open_here(pp, "else")) return;
    if (pp->conds[pp->cond_depth].else_seen) {
        pp_cond_error(pp, pp->scanner->file, pp_directive_line(pp), "#else after #else");
        return;
    }
    pp->conds[pp->cond_depth].else_seen = true;

    if (pp->conds[pp->cond_depth].state == PP_COND_INACTIVE) {
        pp->conds[pp->cond_depth].state = PP_COND_ACTIVE;
    } else {
        pp->conds[pp->cond_depth].state = PP_COND_DONE;
    }
}

static void handle_endif(cc_preproc_t *pp) {
    if (pp->cond_depth <= pp->cond_base || !pp_parent_active(pp)) skip_to_eol(pp->scanner);
    else pp_end_directive(pp, "endif");
    if (pp_cond_open_here(pp, "endif")) {
        /* Ledger CC-08: clear the slot as well as popping it.  pp_is_active()
         * scans i = 0..cond_depth inclusive, so a stale entry one past the top
         * poisons the next block pushed at this depth.  Belt and braces with the
         * ordering fix in the `#if` handler -- either alone is sufficient, and
         * leaving stale state behind is the kind of thing the next reader
         * reintroduces. */
        pp->conds[pp->cond_depth].state = PP_COND_ACTIVE;
        pp->cond_depth--;
    }
}

/*===========================================================================
 * The File Layer
 *===========================================================================*/

static void handle_directive(cc_preproc_t *pp);

/* Whether SRC[A, B) -- the white space between two tokens -- holds a
 * newline.  A newline in a block comment does not count: the comment is one
 * space (phase 3), and splices were removed in phase 2.  A token began a line
 * when its line number differed from the last token's, so a `#` after a
 * splice or a multi-line comment ran as a directive, and after `#line N` on
 * line N one did not. */
static bool pp_gap_has_newline(const char *src, size_t a, size_t b) {
    for (size_t p = a; p < b; p++) {
        if (src[p] == '\n') return true;
        if (src[p] == '/' && p + 1 < b && src[p + 1] == '*') {
            for (p += 2; p + 1 < b && !(src[p] == '*' && src[p + 1] == '/'); p++) {}
            p++;
        } else if (src[p] == '/' && p + 1 < b && src[p + 1] == '/') {
            while (p < b && src[p] != '\n') p++;
            return p < b;
        }
    }
    return false;
}

enum { PP_LEX_RETRY, PP_LEX_TOKEN, PP_LEX_STOP };

/* The next token of the file, with directives carried out and skipped
 * groups passed over.  PP_LEX_RETRY when a directive pushed tokens to read
 * first (#embed).  Tokens are scanned quietly: a rejected token's diagnostic
 * is printed only if the token is emitted, since `#` may stringize it (`@` is
 * a valid preprocessing token: C 6.4p1).
 *
 * PEEK is the lookahead for a function-like macro's '(': it ends at a
 * directive or the end of a file, giving PP_LEX_STOP with nothing consumed,
 * as GCC and ORCA/C's FindMacro do.  The directive was carried out, so a
 * name before `#undef` it took the '(' after, and a '(' in an `#if 0`
 * group was passed over for a later one. */
static int pp_lex(cc_preproc_t *pp, pp_tok_t *out, bool peek) {
    for (;;) {
        cc_scanner_t *s = pp->scanner;
        cc_scanner_t saved;
        const char *saved_src = pp->prev_src;
        size_t saved_end = pp->prev_end;
        int saved_line = pp->prev_tok_line;
        if (peek) saved = *s;
        size_t before = s->pos;
        bool active = pp_is_active(pp);
        cc_token_t tok = active ? pp_scan(s) : pp_scan_quiet(s);

        bool tok_at_bol = s->source != pp->prev_src ||
                          pp_gap_has_newline(s->source, pp->prev_end, s->tok_start);
        pp->prev_tok_line = tok.line;
        pp->prev_src = s->source;
        pp->prev_end = s->pos;

        if (peek && (tok.type == TOK_EOF || (tok.type == TOK_HASH && tok_at_bol))) {
            *s = saved;
            pp->prev_src = saved_src;
            pp->prev_end = saved_end;
            pp->prev_tok_line = saved_line;
            return PP_LEX_STOP;
        }

        /* EOF: pop include stack or return real EOF */
        if (tok.type == TOK_EOF) {
            pp_cond_close_file(pp);
            if (pp->include_depth > 0) {
                pp->include_depth--;
                pp->cond_base = pp->include_cond_base[pp->include_depth];
                cc_scanner_free(pp->scanner);
                *pp->scanner = pp->include_stack[pp->include_depth];
                pp->prev_src = NULL;
                continue;
            }
            *out = pp_wrap(pp, tok, false, s);
            return PP_LEX_TOKEN;
        }

        /* Handle directives only at line start. A '#' that appears mid-line
         * is not a directive introducer; emit it as a token so the parser
         * can diagnose it instead of silently swallowing the rest of the
         * line via skip_to_eol. */
        if (tok.type == TOK_HASH && tok_at_bol) {
            const char *src = s->source;
            handle_directive(pp);
            /* the directive's line is behind; an #include starts a file */
            pp->prev_src = pp->scanner->source == src ? src : NULL;
            pp->prev_end = pp->scanner->pos;
            if (pp->ctx_n > 0) return PP_LEX_RETRY;
            continue;
        }

        /* Skip tokens in inactive conditional blocks */
        if (!active) {
            if (tok.type == TOK_STRING_LIT) free((void *)tok.val.str.data);
            continue;
        }
        *out = pp_wrap(pp, tok, s->tok_start > before, s);
        return PP_LEX_TOKEN;
    }
}

static pp_tok_t pp_special_tok(bool barrier) {
    pp_tok_t b;
    memset(&b, 0, sizeof(b));
    b.tok.type = TOK_EOF;
    b.barrier = barrier;
    b.stop = !barrier;
    b.param = -1;
    return b;
}

/* The next token: from the innermost context, else the file.  At the end of
 * a barrier context it is a barrier token, and nothing is consumed; with
 * PEEK, a directive or the end of a file gives a stop token (see pp_lex). */
static pp_tok_t pp_get_ex(cc_preproc_t *pp, bool peek) {
    for (;;) {
        if (pp->ctx_n > 0) {
            pp_ctx_t *c = &pp->ctx[pp->ctx_n - 1];
            if (c->pos < c->toks.n) return c->toks.v[c->pos++];
            if (c->barrier) return pp_special_tok(true);
            pp_pop_ctx(pp);
            continue;
        }
        pp_tok_t t;
        int r = pp_lex(pp, &t, peek);
        if (r == PP_LEX_TOKEN) return t;
        if (r == PP_LEX_STOP) return pp_special_tok(false);
    }
}

static pp_tok_t pp_get(cc_preproc_t *pp) { return pp_get_ex(pp, false); }

/*===========================================================================
 * Macro Replacement (C 6.10.3)
 *===========================================================================*/

/* An invocation's arguments: raw[i] as written, exp[i] fully replaced
 * (computed when first needed).  The variable arguments are the last entry
 * of a variadic macro's, commas and all. */
typedef struct {
    pp_vec_t *raw, *exp;
    bool *have;
    int count;                  /* parameters, the variable arguments included */
    int nraw;                   /* entries allocated in raw */
    bool va_omitted;            /* F(a) for F(x, ...): no variable arguments at all */
} pp_args_t;

static pp_tok_t pp_expand_next(cc_preproc_t *pp);

static void pp_args_free(pp_args_t *a) {
    for (int i = 0; i < a->nraw; i++) pp_vec_free(&a->raw[i]);
    for (int i = 0; i < a->count; i++) pp_vec_free(&a->exp[i]);
    free(a->raw);
    free(a->exp);
    free(a->have);
    memset(a, 0, sizeof(*a));
}

/* IN, fully macro-replaced as if it were the rest of the file (6.10.3.1):
 * a barrier keeps the replacement from reading past it. */
static void pp_expand_tokens(cc_preproc_t *pp, const pp_vec_t *in, pp_vec_t *out) {
    if (pp->prescan_depth >= PP_MAX_PRESCAN) {
        char msg[96];
        snprintf(msg, sizeof(msg), "macro arguments nested more than %d deep", PP_MAX_PRESCAN);
        pp_cond_error(pp, pp->scanner->file, pp->scanner->line, msg);
        pp_vec_append(out, in->v, in->n);
        return;
    }
    pp->prescan_depth++;
    bool pending = pp->pending_ws;
    pp->pending_ws = false;
    pp_vec_t none = {0};
    pp_push_ctx(pp, none, NULL, true, false);
    int base = pp->ctx_n;
    pp_push_ctx(pp, *in, NULL, false, true);
    for (;;) {
        pp_tok_t t = pp_expand_next(pp);
        if (t.barrier || t.tok.type == TOK_EOF) break;
        pp_vec_push(out, &t);
    }
    while (pp->ctx_n >= base) pp_pop_ctx(pp);
    pp->prescan_depth--;
    pp->pending_ws = pending;
}

static const pp_vec_t *pp_arg_expanded(cc_preproc_t *pp, pp_args_t *a, int p) {
    if (!a->have[p]) {
        pp_expand_tokens(pp, &a->raw[p], &a->exp[p]);
        a->have[p] = true;
    }
    return &a->exp[p];
}

/* `#` (6.10.3.2): the argument's spelling as a string literal -- one space
 * where there was white space, none at the ends, and `"` and `\` escaped
 * inside string and character literals. */
static pp_tok_t pp_stringize(cc_preproc_t *pp, const pp_vec_t *a) {
    size_t cap = 3;
    for (int i = 0; i < a->n; i++) cap += 2 * (size_t)a->v[i].tok.length + 1;
    char *buf = malloc(cap);
    if (!buf) pp_oom();
    size_t k = 0;
    bool first = true;
    buf[k++] = '"';
    for (int i = 0; i < a->n; i++) {
        const pp_tok_t *t = &a->v[i];
        if (t->placemarker) continue;
        if (!first && t->ws) buf[k++] = ' ';
        first = false;
        bool lit = t->tok.type == TOK_STRING_LIT || t->tok.type == TOK_CHAR_LIT;
        for (int j = 0; j < t->tok.length; j++) {
            char c = t->tok.start[j];
            if (lit && (c == '"' || c == '\\')) buf[k++] = '\\';
            buf[k++] = c;
        }
    }
    buf[k++] = '"';
    pp_tok_t r;
    pp_text_tok(pp, buf, k, &r);
    free(buf);
    return r;
}

/* Whether pasting L and R makes a token the scanner reads as two: an
 * encoding prefix and a literal (`L ## "x"`), or C23's `::`.  The scanner
 * has neither as one token yet, so both are kept, adjacent, as the text
 * paste did; they were reported as an invalid paste. */
static bool pp_paste_kept_apart(const pp_tok_t *l, const pp_tok_t *r) {
    if ((r->tok.type == TOK_STRING_LIT || r->tok.type == TOK_CHAR_LIT) && r->tok.start &&
        (r->tok.start[0] == '"' || r->tok.start[0] == '\'') &&
        (pp_tok_spelt(&l->tok, "L") || pp_tok_spelt(&l->tok, "u") ||
         pp_tok_spelt(&l->tok, "U") || pp_tok_spelt(&l->tok, "u8")))
        return true;
    return pp_allow_c23() && l->tok.type == TOK_COLON && r->tok.type == TOK_COLON;
}

/* `##` (6.10.3.3): L and R as one token.  1 when they are, 2 when they are
 * kept as two (above), 0 on an invalid paste, reported. */
static int pp_paste(cc_preproc_t *pp, const pp_tok_t *l, const pp_tok_t *r,
                    const pp_tok_t *site, pp_tok_t *out) {
    if (l->placemarker) { *out = *r; out->ws = l->ws; return 1; }
    if (r->placemarker) { *out = *l; return 1; }
    if (pp_paste_kept_apart(l, r)) return 2;
    int ll, rl;
    const char *ls = pp_spelling(&l->tok, &ll), *rs = pp_spelling(&r->tok, &rl);
    char *buf = malloc((size_t)ll + (size_t)rl + 1);
    if (!buf) pp_oom();
    memcpy(buf, ls, (size_t)ll);
    memcpy(buf + ll, rs, (size_t)rl);
    pp_tok_t t;
    bool ok = pp_text_tok(pp, buf, (size_t)ll + (size_t)rl, &t);
    free(buf);
    if (!ok) {
        char msg[200];
        snprintf(msg, sizeof(msg), "pasting \"%.*s\" and \"%.*s\" does not give a valid "
                 "preprocessing token", ll > 40 ? 40 : ll, ls, rl > 40 ? 40 : rl, rs);
        pp_cond_error(pp, site->tok.file, site->tok.line, msg);
        return 0;
    }
    t.ws = l->ws;
    *out = t;
    return 1;
}

static bool pp_is_paste_op(const pp_macro_t *m, int i, int end) {
    return i < end && m->toks[i].tok.type == TOK_HASH_HASH;
}

/* The index of the ')' closing the __VA_OPT__ at I. */
static int pp_vaopt_close(const pp_macro_t *m, int i) {
    int depth = 0;
    for (int j = i + 1; j < m->ntoks; j++) {
        if (m->toks[j].tok.type == TOK_LPAREN) depth++;
        else if (m->toks[j].tok.type == TOK_RPAREN && --depth == 0) return j;
    }
    return m->ntoks - 1;
}

static void pp_subst_range(cc_preproc_t *pp, const pp_macro_t *m, int b, int e,
                           pp_args_t *a, const pp_tok_t *site, pp_vec_t *os);

/* C23 6.10.4.1: __VA_OPT__(content) is the content when the variable
 * arguments, replaced, have any tokens; else nothing. */
static void pp_vaopt(cc_preproc_t *pp, const pp_macro_t *m, int i, int close,
                     pp_args_t *a, const pp_tok_t *site, pp_vec_t *out) {
    if (a->va_omitted) return;
    const pp_vec_t *va = pp_arg_expanded(pp, a, a->count - 1);
    bool any = false;
    for (int k = 0; k < va->n && !any; k++) any = !va->v[k].placemarker;
    if (any) pp_subst_range(pp, m, i + 2, close, a, site, out);
}

/* Argument substitution, `#` and `##` over the replacement list's tokens
 * [B, E) (6.10.3.1-6.10.3.3).  A parameter next to `##` takes its argument
 * as written, else fully replaced; an empty one there is a placemarker. */
static void pp_subst_range(cc_preproc_t *pp, const pp_macro_t *m, int b, int e,
                           pp_args_t *a, const pp_tok_t *site, pp_vec_t *os) {
    bool paste = false;         /* the previous operand is followed by ## */
    for (int i = b; i < e; ) {
        const pp_tok_t *t = &m->toks[i];
        if (t->tok.type == TOK_HASH_HASH) {
            paste = true;
            i++;
            continue;
        }
        pp_vec_t opnd = {0};
        int next = i + 1;
        bool va_comma = false;
        if (t->tok.type == TOK_HASH && m->param_count >= 0) {
            const pp_tok_t *p = &m->toks[i + 1];
            pp_tok_t st;
            if (p->param >= 0) {
                st = pp_stringize(pp, &a->raw[p->param]);
                next = i + 2;
            } else {
                int close = pp_vaopt_close(m, i + 1);
                pp_vec_t tmp = {0};
                pp_vaopt(pp, m, i + 1, close, a, site, &tmp);
                st = pp_stringize(pp, &tmp);
                pp_vec_free(&tmp);
                next = close + 1;
            }
            st.ws = t->ws;
            pp_vec_push(&opnd, &st);
        } else if (t->param >= 0) {
            bool adj = paste || pp_is_paste_op(m, next, e);
            const pp_vec_t *src = adj ? &a->raw[t->param] : pp_arg_expanded(pp, a, t->param);
            pp_vec_append(&opnd, src->v, src->n);
            /* `, ## __VA_ARGS__`: see below */
            va_comma = paste && m->is_variadic && t->param == a->count - 1 &&
                       os->n > 0 && os->v[os->n - 1].tok.type == TOK_COMMA;
        } else if (t->param == PP_VA_OPT) {
            int close = pp_vaopt_close(m, i);
            next = close + 1;
            pp_vaopt(pp, m, i, close, a, site, &opnd);
        } else {
            pp_vec_push(&opnd, t);
        }
        if (opnd.n > 0) {
            opnd.v[0].ws = t->ws;
        } else if (paste || pp_is_paste_op(m, next, e)) {
            pp_tok_t pm;
            memset(&pm, 0, sizeof(pm));
            pm.placemarker = true;
            pm.ws = t->ws;
            pm.param = -1;
            pp_vec_push(&opnd, &pm);
        }

        if (paste && va_comma) {
            /* GNU: the comma is not pasted to the variable arguments, and goes
             * when they are omitted altogether -- an explicitly empty argument
             * keeps it, as in GCC.  It was pasted, so `f(fmt, ##__VA_ARGS__)`
             * with no arguments left `f(fmt,)`.  For a macro whose only
             * parameter is `...`, `F()` passes one empty argument in ISO C,
             * and GCC drops the comma for it in GNU mode alone. */
            bool va_empty = true;
            for (int k = 0; k < opnd.n && va_empty; k++) va_empty = opnd.v[k].placemarker;
            if (a->va_omitted || (pp_allow_gnu() && m->param_count == 0 && va_empty)) os->n--;
            for (int k = 0; k < opnd.n; k++)
                if (!opnd.v[k].placemarker) pp_vec_push(os, &opnd.v[k]);
        } else if (paste && os->n > 0 && opnd.n > 0) {
            pp_tok_t r;
            int pr = pp_paste(pp, &os->v[os->n - 1], &opnd.v[0], site, &r);
            if (pr == 1) {
                os->v[os->n - 1] = r;
                pp_vec_append(os, opnd.v + 1, opnd.n - 1);
            } else {
                if (pr == 2) opnd.v[0].ws = false;
                pp_vec_append(os, opnd.v, opnd.n);
            }
        } else {
            pp_vec_append(os, opnd.v, opnd.n);
        }
        paste = false;
        pp_vec_free(&opnd);
        i = next;
    }
}

/* M's replacement for the invocation at SITE, at SITE's location
 * (6.10.3.4: then read again).  When it is empty, white space before SITE
 * goes to the next token: `- E-` with E empty stringized as "--". */
static void pp_subst(cc_preproc_t *pp, const pp_macro_t *m, pp_args_t *a,
                     const pp_tok_t *site, pp_vec_t *out) {
    pp_vec_t os = {0};
    pp_subst_range(pp, m, 0, m->ntoks, a, site, &os);
    for (int i = 0; i < os.n; i++) {
        pp_tok_t t = os.v[i];
        if (t.placemarker) continue;
        t.param = -1;
        t.tok.file = site->tok.file;
        t.tok.line = site->tok.line;
        t.tok.col = site->tok.col;
        pp_vec_push(out, &t);
    }
    if (out->n) out->v[0].ws = site->ws;
    else if (site->ws) pp->pending_ws = true;
    pp_vec_free(&os);
}

/* The arguments of an invocation of M, after its '(' (6.10.3p10-12): the
 * tokens up to the matching ')', split at the commas outside parentheses,
 * the variable arguments kept whole.  A directive inside them is carried out
 * as it is reached.  False, with the error reported, when they do not end or
 * do not match the parameters. */
static bool pp_collect_args(cc_preproc_t *pp, const pp_macro_t *m, const pp_tok_t *site,
                            pp_args_t *a, pp_tok_t *rparen) {
    int np = m->param_count;
    bool va = m->is_variadic;
    memset(a, 0, sizeof(*a));
    a->nraw = np + 2;
    a->raw = calloc((size_t)a->nraw, sizeof(*a->raw));
    if (!a->raw) pp_oom();
    int n = 1, depth = 0;
    char msg[200];
    for (;;) {
        pp_tok_t u = pp_get(pp);
        if (u.tok.type == TOK_EOF) {
            snprintf(msg, sizeof(msg), "unterminated argument list invoking macro \"%.60s\"", m->name);
            pp_cond_error(pp, site->tok.file, site->tok.line, msg);
            pp_args_free(a);
            return false;
        }
        if (u.tok.type == TOK_LPAREN) {
            depth++;
        } else if (u.tok.type == TOK_RPAREN) {
            if (depth == 0) { *rparen = u; break; }
            depth--;
        } else if (u.tok.type == TOK_COMMA && depth == 0 && !(va && n - 1 >= np)) {
            if (n == a->nraw) {
                int grown = a->nraw * 2;
                pp_vec_t *g = realloc(a->raw, (size_t)grown * sizeof(*g));
                if (!g) pp_oom();
                memset(g + a->nraw, 0, (size_t)(grown - a->nraw) * sizeof(*g));
                a->raw = g;
                a->nraw = grown;
            }
            n++;
            continue;
        }
        pp_vec_push(&a->raw[n - 1], &u);
    }

    int given = (!va && np == 0 && n == 1 && a->raw[0].n == 0) ? 0 : n;
    if (given < np) {
        snprintf(msg, sizeof(msg), "macro \"%.60s\" requires %s%d arguments, but only %d given",
                 m->name, va ? "at least " : "", np, given);
        pp_cond_error(pp, site->tok.file, site->tok.line, msg);
        pp_args_free(a);
        return false;
    }
    if (!va && given > np) {
        snprintf(msg, sizeof(msg), "macro \"%.60s\" passed %d arguments, but takes just %d",
                 m->name, given, np);
        pp_cond_error(pp, site->tok.file, site->tok.line, msg);
        pp_args_free(a);
        return false;
    }
    a->count = np + (va ? 1 : 0);
    a->va_omitted = va && n == np;
    a->exp = calloc((size_t)a->count + 1, sizeof(*a->exp));
    a->have = calloc((size_t)a->count + 1, sizeof(*a->have));
    if (!a->exp || !a->have) pp_oom();
    return true;
}

/* `defined X` or `defined ( X )` in #if (6.10.1p1): 1 or 0. */
static pp_tok_t pp_defined_op(cc_preproc_t *pp, const pp_tok_t *site) {
    pp_tok_t u = pp_get(pp);
    bool paren = u.tok.type == TOK_LPAREN, ok = true;
    if (paren) u = pp_get(pp);
    if (!pp_tok_is_name(u.tok)) {
        pp_cond_error(pp, pp->if_file, pp->if_line, "operator \"defined\" requires an identifier");
        if (u.barrier) return pp_int_tok(false, site);
        ok = false;
    } else if (paren) {
        pp_tok_t r = pp_get(pp);
        if (r.tok.type != TOK_RPAREN) {
            pp_cond_error(pp, pp->if_file, pp->if_line, "missing ')' after \"defined\"");
            ok = false;
        }
    }
    bool d = false;
    if (ok) {
        char *name = cc_token_text(&u.tok);
        d = name && (find_macro(pp, name) != NULL || pp_builtin_defined(name));
        free(name);
    }
    return pp_int_tok(d, site);
}

/* The file a #include, #embed or __has_include names (searched for as
 * pp_find_file does). */
static char *pp_find_file(cc_preproc_t *pp, const char *name, bool is_system,
                          size_t *len, char **path);

/* C23 embed parameters (6.10.4.2), of #embed and __has_embed. */
typedef struct {
    bool known;                 /* no parameter cciigs does not support */
    bool has_limit, has_prefix, has_suffix, has_if_empty;
    uintmax_t limit;
    pp_vec_t prefix, suffix, if_empty;
} pp_embed_params_t;

static bool pp_embed_parse(cc_preproc_t *pp, const pp_vec_t *raw, bool has,
                           const char *file, int line, pp_embed_params_t *p);
static void pp_embed_params_free(pp_embed_params_t *p);

/* __has_include, __has_attribute, __has_builtin, __has_c_attribute and
 * __has_embed in #if: the parenthesized operand, 1 or 0 -- and for
 * __has_embed (C23 6.10.2) 0, 1 or 2: not found, found, found empty. */
static pp_tok_t pp_has_op(cc_preproc_t *pp, const pp_tok_t *site, int which) {
    static const char *const names[] = { "", "__has_attribute", "__has_builtin",
                                         "__has_c_attribute", "__has_include", "__has_embed" };
    char msg[96];
    pp_tok_t u = pp_get(pp);
    if (u.tok.type != TOK_LPAREN) {
        snprintf(msg, sizeof(msg), "missing '(' after \"%s\"", names[which]);
        pp_cond_error(pp, pp->if_file, pp->if_line, msg);
        if (!u.barrier) pp_push_back(pp, &u);
        return pp_int_tok(false, site);
    }
    pp_vec_t arg = {0};
    int depth = 0;
    for (;;) {
        u = pp_get(pp);
        if (u.tok.type == TOK_EOF) {
            snprintf(msg, sizeof(msg), "missing ')' after \"%s\" operand", names[which]);
            pp_cond_error(pp, pp->if_file, pp->if_line, msg);
            pp_vec_free(&arg);
            return pp_int_tok(false, site);
        }
        if (u.tok.type == TOK_LPAREN) depth++;
        else if (u.tok.type == TOK_RPAREN && depth-- == 0) break;
        pp_vec_push(&arg, &u);
    }
    /* The operand of __has_attribute and __has_c_attribute is a name or
     * scope::name, and of __has_builtin a name.  Anything else made the
     * value 0 in silence; GCC rejects it (IF-11). */
    if (which <= 3) {
        const char *bad = NULL;
        bool scoped = arg.n >= 3 && arg.v[1].tok.type == TOK_COLON && arg.v[2].tok.type == TOK_COLON;
        if (arg.n == 0 || !pp_tok_is_name(arg.v[0].tok))
            bad = "macro '%s' requires an identifier";
        else if (scoped && which != 2 && (arg.n == 3 || !pp_tok_is_name(arg.v[3].tok)))
            bad = "attribute identifier required after scope in '%s'";
        else if (arg.n != (scoped && which != 2 ? 4 : 1))
            bad = "missing ')' after '%s' operand";
        if (bad) {
            snprintf(msg, sizeof(msg), bad, names[which]);
            pp_cond_error(pp, pp->if_file, pp->if_line, msg);
            pp_vec_free(&arg);
            return pp_int_tok(false, site);
        }
    }
    /* __has_embed: the header name, then its embed parameters */
    int hend = arg.n;
    if (which == 5) {
        hend = arg.n ? 1 : 0;
        if (arg.n && arg.v[0].tok.type == TOK_LT) {
            while (hend < arg.n && arg.v[hend].tok.type != TOK_GT) hend++;
            if (hend < arg.n) hend++;
        }
    }
    pp_vec_t params = {0};
    if (hend < arg.n) pp_vec_append(&params, arg.v + hend, arg.n - hend);
    size_t cap = 1;
    for (int i = 0; i < hend; i++) cap += (size_t)arg.v[i].tok.length + 8;
    char *text = malloc(cap), *o = text;
    if (!text) pp_oom();
    for (int i = 0; i < hend; i++) {
        int n;
        const char *sp = pp_spelling(&arg.v[i].tok, &n);
        if (i > 0 && arg.v[i].ws && which >= 4) *o++ = ' ';
        memcpy(o, sp, (size_t)n);
        o += n;
    }
    *o = '\0';
    pp_vec_free(&arg);
    int r = 0;
    size_t tl = (size_t)(o - text);
    if (which >= 4) {
        if (tl >= 2 && ((text[0] == '"' && text[tl - 1] == '"') ||
                        (text[0] == '<' && text[tl - 1] == '>'))) {
            text[tl - 1] = '\0';
            size_t flen = 0;
            char *path = NULL;
            char *buf = pp_find_file(pp, text + 1, text[0] == '<', &flen, &path);
            r = buf != NULL;
            if (which == 5 && r) {
                /* an unsupported parameter makes the value 0 (C23 6.10.2);
                 * a limit can make the resource empty */
                pp_embed_params_t ep;
                if (!pp_embed_parse(pp, &params, true, pp->if_file, pp->if_line, &ep) || !ep.known)
                    r = 0;
                else
                    r = (ep.has_limit && ep.limit < flen ? ep.limit : flen) == 0 ? 2 : 1;
                pp_embed_params_free(&ep);
            }
            free(buf);
            free(path);
        } else {
            snprintf(msg, sizeof(msg), "%s requires a \"file\" or <file> operand", names[which]);
            pp_cond_error(pp, pp->if_file, pp->if_line, msg);
        }
    } else if (which != 3) {
        const char *nm = text;
        if (strncmp(nm, "gnu::", 5) == 0) nm += 5;
        else if (strncmp(nm, "__gnu__::", 9) == 0) nm += 9;
        r = pp_name_in(which == 1 ? pp_gnu_attrs : pp_builtins, nm, (int)strlen(nm));
    }
    /* cciigs parses no [[...]] attribute, so __has_c_attribute is 0 for
     * every name -- defined, and truthful. */
    pp_vec_free(&params);
    free(text);
    return pp_int_tok(r, site);
}

static int pp_has_kind(const cc_token_t *t) {
    if (pp_tok_spelt(t, "__has_include")) return 4;
    if (pp_allow_gnu() && pp_tok_spelt(t, "__has_attribute")) return 1;
    if (pp_allow_gnu() && pp_tok_spelt(t, "__has_builtin")) return 2;
    if (pp_allow_c23() && pp_tok_spelt(t, "__has_c_attribute")) return 3;
    if (pp_allow_c23() && pp_tok_spelt(t, "__has_embed")) return 5;
    return 0;
}

/* The next token, macro-replaced: the expander proper.  A name of a macro
 * that is not disabled is replaced and the replacement read again; one that
 * is disabled is painted and stays as it is, wherever it goes later.  A
 * function-like name is replaced only when a '(' follows, from the rest of a
 * replacement, the file, or a later line -- but not past a directive. */
static pp_tok_t pp_expand1(cc_preproc_t *pp) {
    for (;;) {
        pp_tok_t t = pp_get(pp);
        if (t.tok.type == TOK_EOF || pp->no_expand || t.painted || !pp_tok_is_name(t.tok))
            return t;
        if (pp->in_if) {
            if (pp_tok_spelt(&t.tok, "defined")) return pp_defined_op(pp, &t);
            int has = pp_has_kind(&t.tok);
            if (has) return pp_has_op(pp, &t, has);
        }
        char *dyn = pp_dynamic_text(pp, t.tok.start, t.tok.length, t.tok.line);
        if (dyn) {
            pp_tok_t d;
            pp_text_tok(pp, dyn, strlen(dyn), &d);
            free(dyn);
            d.tok.file = t.tok.file;
            d.tok.line = t.tok.line;
            d.tok.col = t.tok.col;
            d.ws = t.ws;
            return d;
        }
        pp_macro_t *m = find_macro_n(pp, t.tok.start, (size_t)t.tok.length);
        if (!m) return t;
        if (m->active) {        /* 6.10.3.4p2 */
            t.painted = true;
            return t;
        }

        pp_vec_t os = {0};
        if (m->param_count < 0) {
            pp_subst(pp, m, NULL, &t, &os);
        } else {
            pp_tok_t u = pp_get_ex(pp, true);
            if (u.tok.type != TOK_LPAREN) {
                /* not an invocation: a barrier or a stop consumed nothing */
                if (u.tok.type != TOK_EOF) pp_push_back(pp, &u);
                return t;
            }
            pp_args_t a;
            pp_tok_t rp;
            if (!pp_collect_args(pp, m, &t, &a, &rp)) continue;
            pp_subst(pp, m, &a, &t, &os);
            pp_args_free(&a);
        }
        pp_push_ctx(pp, os, m, false, false);
    }
}

static pp_tok_t pp_expand_next(cc_preproc_t *pp) {
    pp_tok_t t = pp_expand1(pp);
    if (pp->pending_ws) {
        if (!t.barrier && t.tok.type != TOK_EOF) t.ws = true;
        pp->pending_ws = false;
    }
    return t;
}

/*===========================================================================
 * #if Constant Expression Evaluator (C 6.10.1)
 *
 * The line is macro-replaced first, `defined` and the __has_* operators
 * included, and the identifiers left are 0.  Arithmetic is intmax_t /
 * uintmax_t with the usual conversions (ledger CC-05); && || and ?: do not
 * evaluate what they skip, so `0 && 1/0` is not a division by zero.  The old
 * evaluator read the text itself: octal as decimal, a macro's body as a
 * separate expression (`#define A 1+1`, `A*2` was 4), no ?: or comma, and
 * trailing tokens, a missing ')' and division by zero were all accepted
 * (CC-28).
 *===========================================================================*/

typedef struct {
    uintmax_t v;
    bool u;                     /* unsigned */
} pp_num_t;

static cc_token_t pp_emit(const pp_tok_t *t);

typedef struct {
    cc_preproc_t *pp;
    const pp_tok_t *t;
    int n, i, depth;
} pp_ev_t;

static void pp_ev_error(pp_ev_t *e, const char *msg) {
    if (!e->pp->if_failed) pp_cond_error(e->pp, e->pp->if_file, e->pp->if_line, msg);
}

static int pp_ev_cur(const pp_ev_t *e) {
    return e->i < e->n ? (int)e->t[e->i].tok.type : TOK_EOF;
}

static void pp_ev_token_error(pp_ev_t *e, const char *fmt, const pp_tok_t *t) {
    char msg[160];
    int n;
    const char *sp = pp_spelling(&t->tok, &n);
    snprintf(msg, sizeof(msg), fmt, n > 40 ? 40 : n, sp);
    pp_ev_error(e, msg);
}

static pp_num_t pp_ev_number(pp_ev_t *e, const cc_token_t *t) {
    pp_num_t r = { 0, false };
    const char *s = t->start;
    int n = t->length, i = 0, base = 10, digits = 0;
    bool over = false;
    char msg[96];
    if (n >= 2 && s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) { base = 16; i = 2; }
    else if (n >= 2 && s[0] == '0' && (s[1] == 'b' || s[1] == 'B')) { base = 2; i = 2; }
    else if (s[0] == '0') base = 8;
    for (; i < n; i++) {
        char c = s[i];
        int d;
        if (c == 0x27) continue;   /* a digit separator */
        if (c >= '0' && c <= '9') d = c - '0';
        else if (base == 16 && c >= 'a' && c <= 'f') d = c - 'a' + 10;
        else if (base == 16 && c >= 'A' && c <= 'F') d = c - 'A' + 10;
        else break;
        if (d >= base) {
            snprintf(msg, sizeof(msg), "invalid digit \"%c\" in %s constant", c,
                     base == 8 ? "octal" : "binary");
            pp_ev_error(e, msg);
            return r;
        }
        if (r.v > (UINTMAX_MAX - (uintmax_t)d) / (uintmax_t)base) over = true;
        r.v = r.v * (uintmax_t)base + (uintmax_t)d;
        digits++;
    }
    bool u = false, l = false, bad = (base == 16 || base == 2) && digits == 0;
    for (int k = i; k < n && !bad; ) {
        if ((s[k] == 'u' || s[k] == 'U') && !u) { u = true; k++; }
        else if ((s[k] == 'l' || s[k] == 'L') && !l) { l = true; k += (k + 1 < n && s[k + 1] == s[k]) ? 2 : 1; }
        else bad = true;
    }
    if (bad) {
        snprintf(msg, sizeof(msg), "invalid suffix \"%.*s\" on integer constant",
                 n - i > 20 ? 20 : n - i, s + i);
        pp_ev_error(e, msg);
        return r;
    }
    if (over) pp_ev_error(e, "integer constant is too large for its type");
    r.u = u || r.v > (uintmax_t)INTMAX_MAX;
    return r;
}

static pp_num_t pp_ev_comma(pp_ev_t *e, bool ev);

static pp_num_t pp_ev_primary(pp_ev_t *e, bool ev) {
    pp_num_t zero = { 0, false };
    if (e->pp->if_failed) return zero;
    if (e->i >= e->n) {
        pp_ev_error(e, "missing operand in #if expression");
        return zero;
    }
    const pp_tok_t *t = &e->t[e->i];
    switch (t->tok.type) {
        case TOK_LPAREN: {
            e->i++;
            pp_num_t r = pp_ev_comma(e, ev);
            if (pp_ev_cur(e) != TOK_RPAREN) { pp_ev_error(e, "missing ')' in expression"); return zero; }
            e->i++;
            return r;
        }
        case TOK_INT_LIT: case TOK_LONG_LIT: case TOK_UINT_LIT: case TOK_ULONG_LIT:
        case TOK_LLONG_LIT: case TOK_ULLONG_LIT:
            e->i++;
            return pp_ev_number(e, &t->tok);
        case TOK_CHAR_LIT: {
            e->i++;
            /* scanned again aloud: its escape warnings were held back */
            cc_token_t c = pp_emit(t);
            pp_num_t r = { (uintmax_t)(intmax_t)c.val.char_val, false };
            return r;
        }
        case TOK_FLOAT_LIT: case TOK_DOUBLE_LIT:
            pp_ev_error(e, "floating constant in preprocessor expression");
            return zero;
        case TOK_ERROR:
            /* a number the scanner refused (`09`, too large): say why here */
            if (t->tok.length > 0 && t->tok.start[0] >= '0' && t->tok.start[0] <= '9') {
                e->i++;
                return pp_ev_number(e, &t->tok);
            }
            if (t->err && !e->pp->if_failed) fprintf(stderr, "%s\n", t->err);
            pp_ev_token_error(e, "token \"%.*s\" is not valid in preprocessor expressions", t);
            return zero;
        default:
            if (pp_tok_is_name(t->tok)) {
                e->i++;
                /* L'x', and u'x' U'x' from C11 and u8'x' from C23: the
                 * scanner has no prefixed literals yet, so the prefix comes
                 * as a name right before the constant */
                if (e->i < e->n && e->t[e->i].tok.type == TOK_CHAR_LIT && !e->t[e->i].ws &&
                    (pp_tok_spelt(&t->tok, "L") ||
                     ((g_pp_std >= CC_STD_C11 || pp_allow_gnu()) &&
                      (pp_tok_spelt(&t->tok, "u") || pp_tok_spelt(&t->tok, "U"))) ||
                     (pp_allow_c23() && pp_tok_spelt(&t->tok, "u8"))))
                    return pp_ev_primary(e, ev);
                /* C23 6.10.1p4: true and false are 1 and 0, not identifiers */
                if (g_pp_std >= CC_STD_C23 && pp_tok_spelt(&t->tok, "true")) {
                    pp_num_t one = { 1, false };
                    return one;
                }
                return zero;                                    /* 6.10.1p4 */
            }
            pp_ev_token_error(e, "token \"%.*s\" is not valid in preprocessor expressions", t);
            return zero;
    }
}

/* The unary operators, applied innermost first.  A loop: recursion on a
 * long `- - - ...` overflowed the stack. */
/* A signed result outside intmax_t (C 6.6p4, a constraint): the value
 * wraps, as GCC's does, and is diagnosed as GCC diagnoses it -- a warning,
 * only for an operand that is evaluated.  It was wrapped in silence (IF-08). */
static void pp_ev_overflow(pp_ev_t *e, bool ev) {
    if (!ev || e->pp->if_failed) return;
    fprintf(stderr, "%s:%d: warning: integer overflow in preprocessor expression\n",
            e->pp->if_file ? e->pp->if_file : "<input>", e->pp->if_line);
}

static pp_num_t pp_ev_unary(pp_ev_t *e, bool ev) {
    int first = e->i;
    while (pp_ev_cur(e) == TOK_PLUS || pp_ev_cur(e) == TOK_MINUS ||
           pp_ev_cur(e) == TOK_TILDE || pp_ev_cur(e) == TOK_BANG)
        e->i++;
    int last = e->i;
    pp_num_t r = pp_ev_primary(e, ev);
    for (int k = last - 1; k >= first; k--) {
        switch (e->t[k].tok.type) {
            case TOK_MINUS:
                if (!r.u && r.v == (uintmax_t)INTMAX_MIN) pp_ev_overflow(e, ev);
                r.v = 0 - r.v;
                break;
            case TOK_TILDE: r.v = ~r.v; break;
            case TOK_BANG:  r.v = r.v == 0; r.u = false; break;
            default: break;
        }
    }
    return r;
}

static int pp_ev_prec(int type) {
    switch (type) {
        case TOK_OR_OR: return 1;
        case TOK_AND_AND: return 2;
        case TOK_PIPE: return 3;
        case TOK_CARET: return 4;
        case TOK_AMP: return 5;
        case TOK_EQ_EQ: case TOK_BANG_EQ: return 6;
        case TOK_LT: case TOK_GT: case TOK_LT_EQ: case TOK_GT_EQ: return 7;
        case TOK_LSHIFT: case TOK_RSHIFT: return 8;
        case TOK_PLUS: case TOK_MINUS: return 9;
        case TOK_STAR: case TOK_SLASH: case TOK_PERCENT: return 10;
        default: return 0;
    }
}

static uintmax_t pp_ev_shift(pp_num_t l, uintmax_t count, bool left) {
    if (count >= sizeof(uintmax_t) * 8)
        return left || l.u || (intmax_t)l.v >= 0 ? 0 : UINTMAX_MAX;
    if (left) return l.v << count;
    if (l.u || (intmax_t)l.v >= 0) return l.v >> count;
    return ~(~l.v >> count);    /* an arithmetic shift of a negative value */
}

static pp_num_t pp_ev_binary(pp_ev_t *e, int minp, bool ev) {
    pp_num_t l = pp_ev_unary(e, ev);
    for (;;) {
        int op = pp_ev_cur(e), p = pp_ev_prec(op);
        if (p == 0 || p < minp || e->pp->if_failed) return l;
        e->i++;
        if (op == TOK_AND_AND || op == TOK_OR_OR) {
            bool skip = op == TOK_AND_AND ? l.v == 0 : l.v != 0;
            pp_num_t r = pp_ev_binary(e, p + 1, ev && !skip);
            l.v = op == TOK_AND_AND ? (l.v != 0 && r.v != 0) : (l.v != 0 || r.v != 0);
            l.u = false;
            continue;
        }
        pp_num_t r = pp_ev_binary(e, p + 1, ev);
        bool u = l.u || r.u;
        intmax_t sl = (intmax_t)l.v, sr = (intmax_t)r.v;
        switch (op) {
            case TOK_STAR:
                if (!u && sl != 0 && sr != 0 &&
                    ((sl == -1 && sr == INTMAX_MIN) || (sr == -1 && sl == INTMAX_MIN) ||
                     (sl != -1 && sr != -1 &&
                      (sl > 0 ? (sr > 0 ? sl > INTMAX_MAX / sr : sr < INTMAX_MIN / sl)
                              : (sr > 0 ? sl < INTMAX_MIN / sr : sl < INTMAX_MAX / sr)))))
                    pp_ev_overflow(e, ev);
                l.v = l.v * r.v; l.u = u; break;
            case TOK_PLUS:
                if (!u && ((sr > 0 && sl > INTMAX_MAX - sr) || (sr < 0 && sl < INTMAX_MIN - sr)))
                    pp_ev_overflow(e, ev);
                l.v = l.v + r.v; l.u = u; break;
            case TOK_MINUS:
                if (!u && ((sr < 0 && sl > INTMAX_MAX + sr) || (sr > 0 && sl < INTMAX_MIN + sr)))
                    pp_ev_overflow(e, ev);
                l.v = l.v - r.v; l.u = u; break;
            case TOK_SLASH: case TOK_PERCENT:
                if (r.v == 0) {
                    if (ev) pp_ev_error(e, "division by zero in #if");
                    l.v = 0;
                } else if (u) {
                    l.v = op == TOK_SLASH ? l.v / r.v : l.v % r.v;
                } else if (sl == INTMAX_MIN && sr == -1) {
                    if (op == TOK_SLASH) pp_ev_overflow(e, ev);    /* % is 0, as GCC */
                    l.v = op == TOK_SLASH ? l.v : 0;
                } else {
                    l.v = (uintmax_t)(op == TOK_SLASH ? sl / sr : sl % sr);
                }
                l.u = u;
                break;
            case TOK_LSHIFT: case TOK_RSHIFT: {
                /* the shifted operand's type decides (6.5.7p3); a negative
                 * count shifts the other way, as GCC does */
                bool left = op == TOK_LSHIFT;
                uintmax_t c = r.v;
                if (!r.u && sr < 0) { left = !left; c = 0 - r.v; }
                uintmax_t res = pp_ev_shift(l, c, left);
                /* a signed left shift overflows when shifting back does not
                 * give the operand again */
                if (left && !l.u && l.v != 0 &&
                    (c >= sizeof(uintmax_t) * 8 ||
                     pp_ev_shift((pp_num_t){ res, false }, c, false) != l.v))
                    pp_ev_overflow(e, ev);
                l.v = res;
                break;
            }
            case TOK_LT:    l.v = u ? l.v <  r.v : sl <  sr; l.u = false; break;
            case TOK_GT:    l.v = u ? l.v >  r.v : sl >  sr; l.u = false; break;
            case TOK_LT_EQ: l.v = u ? l.v <= r.v : sl <= sr; l.u = false; break;
            case TOK_GT_EQ: l.v = u ? l.v >= r.v : sl >= sr; l.u = false; break;
            case TOK_EQ_EQ: l.v = l.v == r.v; l.u = false; break;
            case TOK_BANG_EQ: l.v = l.v != r.v; l.u = false; break;
            case TOK_AMP:   l.v &= r.v; l.u = u; break;
            case TOK_CARET: l.v ^= r.v; l.u = u; break;
            case TOK_PIPE:  l.v |= r.v; l.u = u; break;
            default: break;
        }
    }
}

/* c1 ? a1 : c2 ? a2 : ... : b, read along the chain: recursion on each
 * `:` overflowed the stack on a long one.  The first true condition picks
 * its operand, and nothing after it is evaluated; the type is the operands'
 * common one (6.5.15p5), so one unsigned operand makes the result unsigned. */
static pp_num_t pp_ev_cond(pp_ev_t *e, bool ev) {
    pp_num_t c = pp_ev_binary(e, 1, ev);
    if (pp_ev_cur(e) != TOK_QUESTION || e->pp->if_failed) return c;
    pp_num_t r = { 0, false };
    bool chosen = false, u = false;
    for (;;) {
        e->i++;                                     /* the '?' */
        bool take = !chosen && c.v != 0;
        pp_num_t a = pp_ev_comma(e, ev && take);
        if (pp_ev_cur(e) != TOK_COLON) {
            pp_ev_error(e, "'?' without following ':' in #if expression");
            return c;
        }
        e->i++;
        u = u || a.u;
        if (take) { r = a; chosen = true; }
        pp_num_t b = pp_ev_binary(e, 1, ev && !chosen);
        if (pp_ev_cur(e) == TOK_QUESTION && !e->pp->if_failed) {
            c = b;
            continue;
        }
        u = u || b.u;
        if (!chosen) r = b;
        break;
    }
    r.u = u;
    return r;
}

static pp_num_t pp_ev_comma(pp_ev_t *e, bool ev) {
    pp_num_t zero = { 0, false };
    if (++e->depth > PP_MAX_EVAL) {
        pp_ev_error(e, "#if expression nested too deeply");
        e->depth--;
        return zero;
    }
    pp_num_t v = pp_ev_cond(e, ev);
    while (pp_ev_cur(e) == TOK_COMMA && !e->pp->if_failed) {
        e->i++;
        v = pp_ev_cond(e, ev);
    }
    e->depth--;
    return v;
}

/* Whether the #if or #elif line TOKS (WHAT, at LINE) is true.  An error
 * makes it false. */
static bool pp_eval_line(cc_preproc_t *pp, const pp_vec_t *toks, const char *what, int line) {
    pp_vec_t ex = {0};
    pp->in_if = true;
    pp->if_failed = false;
    pp->if_file = pp->scanner->file;
    pp->if_line = line;
    pp_expand_tokens(pp, toks, &ex);
    bool r = false;
    if (!pp->if_failed) {
        if (ex.n == 0) {
            char msg[64];
            snprintf(msg, sizeof(msg), "#%s with no expression", what);
            pp_cond_error(pp, pp->if_file, line, msg);
        } else {
            pp_ev_t e = { pp, ex.v, ex.n, 0, 0 };
            pp_num_t v = pp_ev_comma(&e, true);
            if (!pp->if_failed && e.i < e.n)
                pp_ev_token_error(&e, e.t[e.i].tok.type == TOK_RPAREN
                                  ? "missing '(' before token \"%.*s\" in expression"
                                  : "missing binary operator before token \"%.*s\"", &e.t[e.i]);
            r = v.v != 0;
        }
    }
    r = r && !pp->if_failed;
    pp->in_if = false;
    pp_vec_free(&ex);
    return r;
}

/* The operand of limit(): a constant expression as in #if, without
 * `defined` (C23 6.10.4.2p2), and not negative.  Evaluated in place, inside
 * an #if as well (for __has_embed), so the #if state is saved around it. */
static bool pp_embed_limit(cc_preproc_t *pp, const pp_vec_t *ex, const char *file, int line,
                           uintmax_t *out) {
    for (int i = 0; i < ex->n; i++)
        if (pp_tok_spelt(&ex->v[i].tok, "defined")) {
            pp_cond_error(pp, file, line, "'defined' in #embed parameter");
            return false;
        }
    if (ex->n == 0) {
        pp_cond_error(pp, file, line, "missing expression in embed parameter 'limit'");
        return false;
    }
    bool in_if = pp->in_if, failed = pp->if_failed;
    const char *if_file = pp->if_file;
    int if_line = pp->if_line;
    pp->in_if = true;
    pp->if_failed = false;
    pp->if_file = file;
    pp->if_line = line;
    pp_ev_t e = { pp, ex->v, ex->n, 0, 0 };
    pp_num_t v = pp_ev_comma(&e, true);
    if (!pp->if_failed && e.i < e.n)
        pp_ev_token_error(&e, e.t[e.i].tok.type == TOK_RPAREN
                          ? "missing '(' before token \"%.*s\" in expression"
                          : "missing binary operator before token \"%.*s\"", &e.t[e.i]);
    bool ok = !pp->if_failed;
    pp->in_if = in_if;
    pp->if_failed = failed || (in_if && !ok);
    pp->if_file = if_file;
    pp->if_line = if_line;
    if (ok && !v.u && (intmax_t)v.v < 0) {
        pp_cond_error(pp, file, line, "negative embed parameter operand");
        return false;
    }
    *out = v.v;
    return ok;
}

static void pp_embed_params_free(pp_embed_params_t *p) {
    pp_vec_free(&p->prefix);
    pp_vec_free(&p->suffix);
    pp_vec_free(&p->if_empty);
}

/* The embed parameters RAW -- the tokens after the resource name -- into
 * *P (6.10.4.2): limit(N), prefix(...), suffix(...) and if_empty(...), each
 * also spelt __name__.  The tokens are macro-replaced first, as GCC does,
 * and a clause must be balanced in (), [] and {}.  An unknown parameter,
 * prefixed (`gnu::x`) or not, is an error in #embed; in __has_embed (HAS)
 * it only clears P->known.  False when an error was reported. */
static bool pp_embed_parse(cc_preproc_t *pp, const pp_vec_t *raw, bool has,
                           const char *file, int line, pp_embed_params_t *p) {
    memset(p, 0, sizeof(*p));
    p->known = true;
    pp_vec_t ex = {0};
    bool in_if = pp->in_if;
    pp->in_if = false;          /* `defined` is not an operator here */
    pp_expand_tokens(pp, raw, &ex);
    pp->in_if = in_if;
    char msg[256];   /* EXT-07: name (<=95) + fixed text never cut */
    bool ok = true;
    int i = 0;
    while (ok && i < ex.n) {
        const pp_tok_t *t = &ex.v[i];
        if (!pp_tok_is_name(t->tok)) {
            int n;
            const char *sp = pp_spelling(&t->tok, &n);
            snprintf(msg, sizeof(msg), "expected embed parameter name before \"%.*s\"",
                     n > 40 ? 40 : n, sp);
            pp_cond_error(pp, file, line, msg);
            ok = false;
            break;
        }
        /* the name, with a vendor prefix: pp::name is two ':' tokens here */
        char name[96];
        int nl, k = 0;
        const char *sp = pp_spelling(&t->tok, &nl);
        k = snprintf(name, sizeof(name), "%.*s", nl > 40 ? 40 : nl, sp);
        bool vendor = false;
        i++;
        if (i + 2 < ex.n && ex.v[i].tok.type == TOK_COLON &&
            ex.v[i + 1].tok.type == TOK_COLON && pp_tok_is_name(ex.v[i + 2].tok)) {
            sp = pp_spelling(&ex.v[i + 2].tok, &nl);
            snprintf(name + k, sizeof(name) - (size_t)k, "::%.*s", nl > 40 ? 40 : nl, sp);
            vendor = true;
            i += 3;
        }
        /* the clause: balanced tokens in parentheses */
        pp_vec_t clause = {0};
        bool has_clause = i < ex.n && ex.v[i].tok.type == TOK_LPAREN;
        if (has_clause) {
            char stack[64];
            int depth = 0;
            i++;
            for (;;) {
                if (i >= ex.n) {
                    snprintf(msg, sizeof(msg), "unbalanced '(' in embed parameter '%s'", name);
                    pp_cond_error(pp, file, line, msg);
                    ok = false;
                    break;
                }
                cc_token_type_t ty = ex.v[i].tok.type;
                if (ty == TOK_RPAREN && depth == 0) { i++; break; }
                if (ty == TOK_LPAREN || ty == TOK_LBRACKET || ty == TOK_LBRACE) {
                    if (depth == (int)sizeof(stack)) {
                        pp_cond_error(pp, file, line, "embed parameter nested too deep");
                        ok = false;
                        break;
                    }
                    stack[depth++] = ty == TOK_LPAREN ? ')' : ty == TOK_LBRACKET ? ']' : '}';
                } else if (ty == TOK_RPAREN || ty == TOK_RBRACKET || ty == TOK_RBRACE) {
                    char c = ty == TOK_RPAREN ? ')' : ty == TOK_RBRACKET ? ']' : '}';
                    if (depth == 0 || stack[depth - 1] != c) {
                        snprintf(msg, sizeof(msg), "unbalanced '%c' in embed parameter '%s'", c, name);
                        pp_cond_error(pp, file, line, msg);
                        ok = false;
                        break;
                    }
                    depth--;
                }
                pp_vec_push(&clause, &ex.v[i]);
                i++;
            }
        }
        if (!ok) { pp_vec_free(&clause); break; }

        /* which one: the standard four, also spelt __name__ */
        const char *std = name;
        char bare[96];
        size_t len = strlen(name);
        if (!vendor && len > 4 && strncmp(name, "__", 2) == 0 && strcmp(name + len - 2, "__") == 0) {
            snprintf(bare, sizeof(bare), "%.*s", (int)len - 4, name + 2);
            std = bare;
        }
        int which = vendor ? 0 : strcmp(std, "limit") == 0 ? 1 : strcmp(std, "prefix") == 0 ? 2 :
                    strcmp(std, "suffix") == 0 ? 3 : strcmp(std, "if_empty") == 0 ? 4 : 0;
        if (which == 0) {
            if (has) {
                p->known = false;
            } else {
                snprintf(msg, sizeof(msg), "unknown embed parameter '%s'", name);
                pp_cond_error(pp, file, line, msg);
                ok = false;
            }
            pp_vec_free(&clause);
            continue;
        }
        bool *seen = which == 1 ? &p->has_limit : which == 2 ? &p->has_prefix :
                     which == 3 ? &p->has_suffix : &p->has_if_empty;
        if (!has_clause) {
            snprintf(msg, sizeof(msg), "expected '(' after embed parameter '%s'", std);
            pp_cond_error(pp, file, line, msg);
            ok = false;
        } else if (*seen) {
            snprintf(msg, sizeof(msg), "duplicate embed parameter '%s'", std);
            pp_cond_error(pp, file, line, msg);
            ok = false;
        } else if (which == 1) {
            ok = pp_embed_limit(pp, &clause, file, line, &p->limit);
        } else {
            pp_vec_t *dst = which == 2 ? &p->prefix : which == 3 ? &p->suffix : &p->if_empty;
            pp_vec_append(dst, clause.v, clause.n);
        }
        *seen = true;
        pp_vec_free(&clause);
    }
    pp_vec_free(&ex);
    if (!ok) pp_embed_params_free(p);
    return ok;
}

/*===========================================================================
 * #include Handler
 *===========================================================================*/

static char *read_file_pp(const char *path, size_t *out_len) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *buf = malloc(size + 1);
    if (!buf) { fclose(f); return NULL; }
    size_t n = fread(buf, 1, size, f);
    buf[n] = '\0';
    fclose(f);
    if (out_len) *out_len = n;
    return buf;
}

/* CI (Ubuntu/macOS, 2026-11-23): on a case-sensitive filesystem
 * `#include <types.h>` / `<QDAUX.h>` missed the ORCA headers Types.h and
 * QDAux.h, which Windows found.  HFS and the ORCA/MPW hosts are
 * case-insensitive, so when the exact name is absent look for a name that
 * differs only in case.  Only a plain file name (no directory part) is
 * matched this way. */
static char *pp_case_insensitive_path(const char *dir, size_t dlen, char sep, const char *name) {
#ifndef _WIN32
    if (strchr(name, '/') || strchr(name, '\\')) return NULL;
    char *d = malloc(dlen + 2);
    if (!d) return NULL;
    if (dlen) memcpy(d, dir, dlen);
    size_t dl = dlen;
    while (dl > 1 && (d[dl - 1] == '/' || d[dl - 1] == '\\')) dl--;
    if (dl == 0) { d[dl++] = '.'; }
    d[dl] = '\0';
    DIR *dp = opendir(d);
    free(d);
    if (!dp) return NULL;
    char *found = NULL;
    struct dirent *e;
    while ((e = readdir(dp)) != NULL) {
        if (strcasecmp(e->d_name, name) == 0) {
            size_t el = strlen(e->d_name);
            found = malloc(dlen + el + 2);
            if (found) {
                memcpy(found, dir, dlen);
                size_t k = dlen;
                if (sep) found[k++] = sep;
                memcpy(found + k, e->d_name, el + 1);
            }
            break;
        }
    }
    closedir(dp);
    return found;
#else
    (void)dir; (void)dlen; (void)sep; (void)name;
    return NULL;
#endif
}

static char *pp_try_file(const char *dir, size_t dlen, char sep, const char *name,
                         size_t *len, char **path) {
    size_t nl = strlen(name);
    char *p = malloc(dlen + nl + 2);
    if (!p) return NULL;
    memcpy(p, dir, dlen);
    size_t k = dlen;
    if (sep) p[k++] = sep;
    memcpy(p + k, name, nl + 1);
    char *buf = read_file_pp(p, len);
    if (buf) { *path = p; return buf; }
    free(p);
    char *ci = pp_case_insensitive_path(dir, dlen, sep, name);
    if (ci) {
        buf = read_file_pp(ci, len);
        if (buf) { *path = ci; return buf; }
        free(ci);
    }
    return NULL;
}

/* The contents of the file NAME (malloc'd) and its path in *PATH, or NULL.
 * A "name" is looked for beside the including file first, then in each -I
 * directory.  ORCA/C treats <name> and "name" alike: a <name> that no -I
 * directory has is looked for beside the including file (the GS/OS Logon
 * CDEV includes its own RESMGR.H that way).  Last, so a project header never
 * shadows a library one.  #include, #embed and __has_include all search this
 * way; each had its own search, with its own fixed path buffer. */
static char *pp_find_file(cc_preproc_t *pp, const char *name, bool is_system,
                          size_t *len, char **path) {
    const char *cur = pp->scanner->file;
    size_t dlen = 0;
    bool has_dir = false;
    if (cur) {
        const char *a = strrchr(cur, '/'), *b = strrchr(cur, '\\');
        if (b && (!a || b > a)) a = b;
        if (a) { dlen = (size_t)(a - cur + 1); has_dir = true; }
    }
    char *buf = NULL;
    if (!is_system && cur)
        buf = pp_try_file(has_dir ? cur : "", dlen, 0, name, len, path);
    for (int i = 0; i < pp->include_path_count && !buf; i++) {
        const char *d = pp->include_paths[i];
        buf = pp_try_file(d, strlen(d), '/', name, len, path);
        if (!buf) buf = pp_try_file(d, strlen(d), '\\', name, len, path);
    }
    if (!buf && is_system && has_dir)
        buf = pp_try_file(cur, dlen, 0, name, len, path);
    return buf;
}

/* The name after #include or #embed: "name" or <name>, malloc'd, or NULL
 * with the error reported.  *IS_SYSTEM says which. */
/* `#include MACRO` (C 6.10.2p4): the rest of the line, macro-replaced, must
 * be a string literal or a `<` ... `>` sequence, whose tokens are the name.
 * ORCA/C's GetFileName reads it so, joining those tokens with nothing
 * between them; GCC keeps a space where there was white space, and GNU mode
 * does too.  It was refused as an invalid delimiter (CC-42). */
static char *pp_computed_header_name(cc_preproc_t *pp, bool *is_system) {
    const char *file = pp->scanner->file;
    int line = pp_directive_line(pp);
    pp_vec_t raw = {0}, ex = {0};
    pp_read_line(pp, pp->scanner, &raw);
    pp_expand_tokens(pp, &raw, &ex);
    pp_vec_free(&raw);
    char *name = NULL;
    int i = 0;
    const cc_token_t *t0 = ex.n ? &ex.v[0].tok : NULL;
    if (t0 && t0->type == TOK_STRING_LIT && t0->length > 2 && t0->start[0] == '"') {
        /* a header name, not a string: its characters as spelt */
        name = malloc((size_t)t0->length - 1);
        if (!name) pp_oom();
        memcpy(name, t0->start + 1, (size_t)t0->length - 2);
        name[t0->length - 2] = '\0';
        *is_system = false;
        i = 1;
    } else if (t0 && t0->type == TOK_LT) {
        size_t cap = 64, n = 0;
        char *b = malloc(cap);
        if (!b) pp_oom();
        for (i = 1; i < ex.n && ex.v[i].tok.type != TOK_GT; i++) {
            const cc_token_t *t = &ex.v[i].tok;
            if (n + (size_t)t->length + 2 > cap) {
                while (n + (size_t)t->length + 2 > cap) cap *= 2;
                char *g = realloc(b, cap);
                if (!g) pp_oom();
                b = g;
            }
            if (i > 1 && ex.v[i].ws && cc_gnu_extensions()) b[n++] = ' ';
            memcpy(b + n, t->start, (size_t)t->length);
            n += (size_t)t->length;
        }
        b[n] = '\0';
        if (i < ex.n && n) { name = b; *is_system = true; i++; }
        else free(b);
    }
    if (!name) {
        pp_cond_error(pp, file, line, "#include expects \"FILENAME\" or <FILENAME>");
    } else if (i < ex.n) {
        const char *msg = "extra tokens at end of #include directive";
        if (cc_gnu_extensions())
            fprintf(stderr, "%s:%d: warning: %s\n", file ? file : "<input>", line, msg);
        else
            pp_cond_error(pp, file, line, msg);
    }
    pp_vec_free(&ex);
    skip_to_eol(pp->scanner);
    return name;
}

static char *pp_header_name(cc_preproc_t *pp, const char *what, bool *is_system) {
    cc_scanner_t *s = pp->scanner;
    while (s->pos < s->source_len && pp_hspace(s->source[s->pos])) { s->pos++; s->col++; }
    char open = s->pos < s->source_len ? s->source[s->pos] : '\n';
    if (open != '"' && open != '<' && strcmp(what, "include") == 0)
        return pp_computed_header_name(pp, is_system);
    if (open != '"' && open != '<') {
        fprintf(stderr, "cciigs: error: invalid #%s delimiter\n", what);
        pp->error_count++;
        skip_to_eol(s);
        return NULL;
    }
    char close = open == '<' ? '>' : '"';
    *is_system = open == '<';
    s->pos++;
    s->col++;
    size_t start = s->pos;
    while (s->pos < s->source_len && s->source[s->pos] != close && s->source[s->pos] != '\n') {
        s->pos++;
        s->col++;
    }
    size_t n = s->pos - start;
    if (!n || s->pos >= s->source_len || s->source[s->pos] != close) {
        fprintf(stderr, "cciigs: error: empty, overlong or unclosed #%s filename\n", what);
        pp->error_count++;
        skip_to_eol(s);
        return NULL;
    }
    char *name = malloc(n + 1);
    if (!name) pp_oom();
    memcpy(name, s->source + start, n);
    name[n] = '\0';
    s->pos++;
    s->col++;
    /* #embed's parameters follow; handle_embed reads them */
    if (strcmp(what, "include") == 0) pp_end_directive(pp, what);
    return name;
}

static void handle_include(cc_preproc_t *pp) {
    bool is_system;
    char *include_name = pp_header_name(pp, "include", &is_system);
    if (!include_name) return;

    size_t file_len = 0;
    char *full_path = NULL;
    char *file_buf = pp_find_file(pp, include_name, is_system, &file_len, &full_path);
    if (!file_buf) {
        fprintf(stderr, "cciigs: error: cannot find include file '%s'\n", include_name);
        pp->error_count++;
        free(include_name);
        return;
    }
    free(include_name);
    size_t *file_splices = NULL, file_splice_count = 0;
    file_len = cc_normalize_line_terminators(file_buf, file_len, &file_splices, &file_splice_count,
                                             full_path);
    if (file_splices && !pp_retain_source(pp, (char *)file_splices)) {
        free(file_splices); free(file_buf); free(full_path); return;
    }
    if (pp->include_depth >= PP_MAX_DEPTH - 1) {
        fprintf(stderr, "cciigs: error: #include nesting too deep\n");
        pp->error_count++;
        free(file_buf);
        free(full_path);
        return;
    }

    /* Tokens and AST nodes borrow scanner.file until codegen finishes, so the
     * path lives as long as the preprocessor. */
    if(!pp_retain_source(pp,file_buf)){free(file_buf);free(full_path);return;}
    if(!pp_retain_source(pp,full_path)){free(full_path);return;}

    /* Push current scanner state */
    pp->include_stack[pp->include_depth] = *pp->scanner;
    pp->include_cond_base[pp->include_depth] = pp->cond_base;
    pp->include_depth++;
    pp->cond_base = pp->cond_depth;

    /* Reinitialize scanner with included file */
    cc_scanner_init(pp->scanner, file_buf, file_len, full_path);
    cc_scanner_set_splices(pp->scanner, file_splices, file_splice_count);
}

/* C23 #embed "file" or <file>: the file's bytes as a comma-separated list of
 * integer constants, read before the rest of the file.  They went into the
 * 1024-token expansion buffer, so a file of more than 512 bytes lost the
 * rest in silence (CC-28). */
static void handle_embed(cc_preproc_t *pp) {
    int line = pp_directive_line(pp);
    bool is_system;
    char *name = pp_header_name(pp, "embed", &is_system);
    if (!name) return;
    /* its parameters; they were skipped, so `limit(3)` embedded the whole
     * file and `prefix(...)` and `if_empty(...)` vanished (PP-R12) */
    pp_vec_t raw = {0};
    pp_read_line(pp, pp->scanner, &raw);
    skip_to_eol(pp->scanner);
    pp_embed_params_t ep;
    bool ok = pp_embed_parse(pp, &raw, false, pp->scanner->file, line, &ep);
    pp_vec_free(&raw);
    if (!ok) { free(name); return; }
    size_t len = 0;
    char *path = NULL;
    char *buf = pp_find_file(pp, name, is_system, &len, &path);
    if (!buf) {
        fprintf(stderr, "%s:%d: error: cannot find #embed file '%s'\n",
                pp->scanner->file ? pp->scanner->file : "<input>", line, name);
        pp->error_count++;
        free(name);
        pp_embed_params_free(&ep);
        return;
    }
    free(name);
    free(path);
    if (ep.has_limit && ep.limit < len) len = (size_t)ep.limit;
    char *text = malloc(len * 4 + 1);
    if (!text) pp_oom();
    size_t k = 0;
    for (size_t i = 0; i < len; i++) {
        if (i > 0) text[k++] = ',';
        k += (size_t)sprintf(text + k, "%u", (unsigned char)buf[i]);
    }
    text[k] = '\0';
    free(buf);
    if (!pp_retain_source(pp, text)) { free(text); return; }
    pp_vec_t v = {0};
    /* a non-empty resource between its prefix and suffix; an empty one is
     * its if_empty (6.10.4.2) */
    if (len == 0) {
        pp_vec_append(&v, ep.if_empty.v, ep.if_empty.n);
    } else {
        pp_vec_append(&v, ep.prefix.v, ep.prefix.n);
        cc_scanner_t ts;
        cc_scanner_init(&ts, text, k, pp->scanner->file);
        for (;;) {
            cc_token_t t = pp_scan_quiet(&ts);
            if (t.type == TOK_EOF) break;
            pp_tok_t w = pp_wrap(pp, t, true, &ts);
            w.tok.line = line;
            pp_vec_push(&v, &w);
        }
        cc_scanner_free(&ts);
        pp_vec_append(&v, ep.suffix.v, ep.suffix.n);
    }
    pp_embed_params_free(&ep);
    if (v.n) pp_push_ctx(pp, v, NULL, false, false);
}

/*===========================================================================
 * Directive Dispatch
 *===========================================================================*/

/* `#line N "file"` (C99 6.10.4) and the GNU line marker `# N "file" flags`
 * that an external preprocessor writes (--cpp): the next line is line N of
 * `file`, so diagnostics, __LINE__ and __FILE__ name the original source.
 * Both were skipped, so every diagnostic after one named the wrong place.
 * `text` is the rest of the directive line after the directive name. */
static void pp_apply_line(cc_preproc_t *pp, const char *text) {
    const char *t = text;
    while (pp_hspace(*t)) t++;
    if (*t < '0' || *t > '9') return;
    long n = strtol(t, (char **)&t, 10);
    while (pp_hspace(*t)) t++;
    if (*t == '"') {
        size_t cap = strlen(t) + 1, k = 0;
        char *f = malloc(cap);
        if (f) {
            for (t++; *t && *t != '"'; t++) {
                if (*t == '\\' && t[1]) t++;    /* GNU escapes a Windows path's \ */
                f[k++] = *t;
            }
            f[k] = '\0';
            if(!pp_retain_source(pp,f)){free(f);return;}
            pp->scanner->file = f;
        } else {pp_retain_source(pp,NULL);return;}
    }
    cc_scanner_sync_line(pp->scanner);  /* a splice inside the directive is behind it */
    pp->scanner->line = (int)n - 1;   /* the directive's own newline advances it */
}

/* `#line digit-sequence ["file"]` (C 6.10.4): the operands are
 * macro-replaced (6.10.4p5), as ORCA/C's #line reads them.  The number is a
 * decimal digit sequence (ORCA/C error 180) and the file a string literal
 * with no prefix; both are errors in every mode, as in gcc.  Anything after
 * them is ORCA/C's error 11, and gcc's warning in GNU mode.  The raw text
 * was read instead, so a macro operand was ignored and `#line 0x10` gave
 * line 0, all without a word (CC-43). */
static void handle_line(cc_preproc_t *pp) {
    const char *file = pp->scanner->file;
    int line = pp_directive_line(pp);
    pp_vec_t raw = {0}, ex = {0};
    pp_read_line(pp, pp->scanner, &raw);
    pp_expand_tokens(pp, &raw, &ex);
    pp_vec_free(&raw);
    const cc_token_t *num = ex.n ? &ex.v[0].tok : NULL;
    bool digits = num && num->type == TOK_INT_LIT && num->length > 0;
    for (int k = 0; digits && k < num->length; k++)
        if (num->start[k] < '0' || num->start[k] > '9') digits = false;
    const cc_token_t *fname = ex.n > 1 ? &ex.v[1].tok : NULL;
    if (!digits) {
        pp_cond_error(pp, file, line, "#line requires a decimal digit sequence");
    } else if (fname && !(fname->type == TOK_STRING_LIT && fname->start[0] == '"')) {
        pp_cond_error(pp, file, line, "invalid #line file name");
    } else {
        if (ex.n > 2) {
            const char *msg = "extra tokens at end of #line directive";
            if (cc_gnu_extensions())
                fprintf(stderr, "%s:%d: warning: %s\n", file ? file : "<input>", line, msg);
            else
                pp_cond_error(pp, file, line, msg);
        }
        size_t need = (size_t)num->length + 2 + (fname ? (size_t)fname->length : 0);
        char *text = malloc(need);
        if (!text) pp_oom();
        snprintf(text, need, "%.*s %.*s", num->length, num->start,
                 fname ? fname->length : 0, fname ? fname->start : "");
        pp_apply_line(pp, text);
        free(text);
    }
    pp_vec_free(&ex);
    skip_to_eol(pp->scanner);
}

/* The directives cciigs knows: C's, ORCA/C's #append, C23's #embed, and in
 * GNU mode GCC's #ident and #sccs, which change nothing. */
static bool pp_known_directive(const char *name) {
    static const char *const known[] = {
        "define", "undef", "include", "append", "if", "ifdef", "ifndef", "elif",
        "else", "endif", "line", "error", "warning", "pragma", "embed", NULL };
    for (int i = 0; known[i]; i++)
        if (strcmp(name, known[i]) == 0) return true;
    if (pp_allow_c23() && (strcmp(name, "elifdef") == 0 || strcmp(name, "elifndef") == 0))
        return true;
    return cc_gnu_extensions() && (strcmp(name, "ident") == 0 || strcmp(name, "sccs") == 0);
}

static void pp_unknown_directive(cc_preproc_t *pp, const char *name) {
    char msg[96];
    snprintf(msg, sizeof(msg), "unknown preprocessor command #%.60s", name ? name : "");
    pp_cond_error(pp, pp->scanner->file, pp_directive_line(pp), msg);
}

static void handle_directive(cc_preproc_t *pp) {
    /* The null directive: `#` and nothing else on its line.  The name was
     * read from the next line, and the rest of that line skipped (CC-25). */
    if (pp_rest_of_line_blank(pp->scanner)) {
        skip_to_eol(pp->scanner);
        return;
    }
    cc_token_t dir = pp_scan_quiet(pp->scanner);
    if (dir.type == TOK_STRING_LIT) free((void *)dir.val.str.data);

    if (dir.type == TOK_INT_LIT && pp_is_active(pp)) {
        char *rest = read_to_eol(pp->scanner);
        char num[32];
        int nl = dir.length < 31 ? dir.length : 31;
        memcpy(num, dir.start, nl); num[nl] = '\0';
        size_t need = strlen(num) + 2 + (rest ? strlen(rest) : 0);
        char *full = malloc(need);
        if (full) {
            snprintf(full, need, "%s %s", num, rest ? rest : "");
            pp_apply_line(pp, full);
            free(full);
        }
        free(rest);
        return;
    }

    /* Get directive name — may be TOK_IDENT or a C keyword that collides
     * with a preprocessor directive name (e.g., #else → TOK_ELSE,
     * #if → TOK_IF). Extract the text either way. */
    char *name = NULL;
    if (dir.type == TOK_IDENT || dir.type == TOK_ELSE || dir.type == TOK_IF) {
        name = cc_token_text(&dir);
    }

    if (!name) {
        /* `#for`, `#"x"`: no directive has that name.  In a skipped group
         * anything may follow `#` (C 6.10p4). */
        if (pp_is_active(pp)) {
            char *spelt = cc_token_text(&dir);
            pp_unknown_directive(pp, spelt);
            free(spelt);
        }
        skip_to_eol(pp->scanner);
        return;
    }

    if (strcmp(name, "define") == 0 && pp_is_active(pp)) {
        pp_define(pp, pp->scanner, true);
    } else if (strcmp(name, "undef") == 0 && pp_is_active(pp)) {
        handle_undef(pp);
    } else if (strcmp(name, "ifdef") == 0) {
        handle_ifdef(pp, false);
    } else if (strcmp(name, "ifndef") == 0) {
        handle_ifdef(pp, true);
    } else if (strcmp(name, "else") == 0) {
        handle_else(pp);
    } else if (strcmp(name, "endif") == 0) {
        handle_endif(pp);
    } else if ((strcmp(name, "elifdef") == 0 || strcmp(name, "elifndef") == 0) &&
               pp_allow_c23()) {
        handle_elifdef(pp, name[4] == 'n');
    } else if (strcmp(name, "elif") == 0) {
        int line = pp_directive_line(pp);
        pp_vec_t toks = {0};
        pp_read_line(pp, pp->scanner, &toks);
        if (!pp_cond_open_here(pp, "elif")) {
            /* reported */
        } else if (pp->conds[pp->cond_depth].else_seen) {
            pp_cond_error(pp, pp->scanner->file, line, "#elif after #else");
        } else if (pp->conds[pp->cond_depth].state == PP_COND_INACTIVE) {
            /* Evaluated only when no earlier group was taken and the
             * enclosing group is active: a skipped #elif is not read. */
            if (pp_parent_active(pp))
                pp->conds[pp->cond_depth].state =
                    pp_eval_line(pp, &toks, "elif", line) ? PP_COND_ACTIVE : PP_COND_INACTIVE;
        } else {
            pp->conds[pp->cond_depth].state = PP_COND_DONE;
        }
        pp_vec_free(&toks);
        pp->prev_tok_line = line;
    } else if ((strcmp(name, "include") == 0 || strcmp(name, "append") == 0) &&
               pp_is_active(pp)) {
        handle_include(pp);  /* #append is ORCA/C alias for #include */
    } else if (strcmp(name, "error") == 0 && pp_is_active(pp)) {
        char *msg = read_to_eol(pp->scanner);
        fprintf(stderr, "%s:%d: error: #error %s\n",
                pp->scanner->file ? pp->scanner->file : "<input>",
                pp->scanner->line, msg ? msg : "");
        pp->error_count++;
        free(msg);
    } else if (strcmp(name, "warning") == 0 && pp_is_active(pp)) {
        char *msg = read_to_eol(pp->scanner);
        fprintf(stderr, "%s:%d: warning: #warning %s\n",
                pp->scanner->file ? pp->scanner->file : "<input>",
                pp->scanner->line, msg ? msg : "");
        free(msg);
    } else if (strcmp(name, "embed") == 0 && pp_is_active(pp)) {
        handle_embed(pp);
    } else if (strcmp(name, "pragma") == 0 && pp_is_active(pp)) {
        skip_to_eol(pp->scanner);
    } else if (strcmp(name, "if") == 0) {
        /* Ledger CC-08.  The parent's state must be tested BEFORE the depth is
         * incremented.  `pp_is_active()` scans `i = 0..cond_depth` INCLUSIVE, so
         * asking it after the increment inspects the slot this `#if` is about to
         * occupy -- which still holds the STALE state of the previous sibling
         * block at that depth, because handle_endif() only decremented.
         *
         * Two consecutive `#if 1 ... #else ... #endif` blocks therefore had the
         * SECOND one pushed INACTIVE regardless of its condition (the first left
         * PP_COND_DONE behind), and `#else` then flipped it active -- so the
         * else branch was compiled.  Measured: `int b = 22` in the true arm came
         * out as `b DC I2'88'` from the false arm, with rc=0 and no diagnostic.
         * Present in the pre-session build too, so it is not a regression. */
        bool parent_active = pp_is_active(pp);
        int line = pp_directive_line(pp);
        pp_vec_t toks = {0};
        pp_read_line(pp, pp->scanner, &toks);
        /* Parent inactive: push inactive regardless, and evaluate nothing */
        bool active = parent_active && pp_eval_line(pp, &toks, "if", line);
        pp_vec_free(&toks);
        pp->prev_tok_line = line;
        pp_cond_push(pp, active ? PP_COND_ACTIVE : PP_COND_INACTIVE, "if");
    } else if (strcmp(name, "line") == 0 && pp_is_active(pp)) {
        handle_line(pp);
    } else {
        /* A known directive in a skipped group, or an unknown one, which
         * was skipped without a word -- so `#include_next` or `#inlcude`
         * silently dropped its line (ORCA/C error 8; CC-25). */
        if (pp_is_active(pp) && !pp_known_directive(name))
            pp_unknown_directive(pp, name);
        skip_to_eol(pp->scanner);
    }

    free(name);
}

/*===========================================================================
 * Public API
 *===========================================================================*/

/* The standard predefines no directive may define or undefine: ORCA/C's
 * read-only set (Scanner.pas, readOnly) that cciigs defines.  A -D or a
 * --std replaces one with an ordinary macro, which this marks again. */
static void pp_set_readonly(cc_preproc_t *pp) {
    static const char *const names[] = {
        "__STDC__", "__STDC_HOSTED__", "__STDC_VERSION__", "__VERSION__",
        "__STDC_NO_VLA__", "__STDC_NO_COMPLEX__", "__STDC_NO_THREADS__", "__STDC_NO_ATOMICS__",
        "__ORCAC__", "__ORCAC_HAS_LONG_LONG__" };
    for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
        pp_macro_t *m = find_macro(pp, names[i]);
        if (m) m->readonly = true;
    }
}

cc_preproc_t *cc_preproc_create(cc_scanner_t *scanner) {
    cc_preproc_t *pp = calloc(1, sizeof(*pp));
    if (!pp) return NULL;
    pp->scanner = scanner;
    pp->base_file = scanner ? scanner->file : NULL;
    pp->prev_tok_line = 0;
    pp->prev_src = NULL;

    /* Initialize condition stack: top level is active */
    pp->cond_cap = 16;
    pp->conds = calloc((size_t)pp->cond_cap, sizeof(*pp->conds));
    if (!pp->conds) { free(pp); return NULL; }
    pp->conds[0].state = PP_COND_ACTIVE;
    pp->cond_depth = 0;

    /* Predefined macros */
    cc_preproc_define(pp, "__CCIIGS__", "1");
    cc_preproc_define(pp, "__APPLE_IIGS__", "1");
    cc_preproc_define(pp, "__STDC__", "1");
    /* 1 in every mode, as gcc and ORCA/C (which sets 0 only for a desk
     * accessory, CDev, NBA or XCMD; cciigs builds none of them).  It was
     * missing, so ORCA's c99misc.c stopped at its #error. */
    cc_preproc_define(pp, "__STDC_HOSTED__", "1");
    cc_preproc_define(pp, "__STDC_VERSION__", "199409L");
    /* The compiler's version string, as ORCA/C's and gcc's __VERSION__. */
    cc_preproc_define(pp, "__VERSION__", "\"" ROSETTA_VERSION_STRING "\"");
    /* None of these optional features is implemented: variable-length
     * arrays, _Complex, <threads.h> and _Atomic.  ORCA/C defines all four
     * in every mode; they were set for C11 and C23 only (CC-41). */
    cc_preproc_define(pp, "__STDC_NO_VLA__", "1");
    cc_preproc_define(pp, "__STDC_NO_COMPLEX__", "1");
    cc_preproc_define(pp, "__STDC_NO_THREADS__", "1");
    cc_preproc_define(pp, "__STDC_NO_ATOMICS__", "1");
    /* ORCA/C's own names, in the ORCA modes: the dialect is ORCA/C's, and
     * long long is implemented.  GNU mode is not ORCA/C's dialect. */
    if (!pp_allow_gnu()) {
        cc_preproc_define(pp, "__ORCAC__", "1");
        cc_preproc_define(pp, "__ORCAC_HAS_LONG_LONG__", "1");
    }
    pp_set_readonly(pp);

    return pp;
}

void cc_preproc_free(cc_preproc_t *pp) {
    if (!pp) return;
    while (pp->ctx_n > 0) pp_pop_ctx(pp);   /* before the macros they name */
    free(pp->ctx);
    for (int i = 0; i < pp->macro_count; i++) {
        pp_macro_clear(pp->macros[i]);
        free(pp->macros[i]->name);
        free(pp->macros[i]);
    }
    free(pp->macros);
    for (int i = 0; i < pp->include_path_count; i++) {
        free(pp->include_paths[i]);
    }
    for (size_t i = 0; i < pp->owned_source_count; i++) {
        free(pp->owned_sources[i]);
    }
    free(pp->owned_sources);
    free(pp->conds);
    free(pp);
}

/* A token leaving the preprocessor.  A string or character literal is
 * scanned again from its spelling: the parser takes ownership of a string's
 * data, and frees it when it joins adjacent literals, so every copy needs
 * its own; and the escape warnings, held back while it was read quietly, are
 * given now that it is used.  A rejected token's diagnostic is given here
 * for the same reason. */
static cc_token_t pp_emit(const pp_tok_t *t) {
    cc_token_t tok = t->tok;
    if (tok.type == TOK_ERROR && t->err) fprintf(stderr, "%s\n", t->err);
    if ((tok.type == TOK_STRING_LIT || tok.type == TOK_CHAR_LIT) && tok.start) {
        cc_scanner_t ts;
        cc_scanner_init(&ts, tok.start, (size_t)tok.length, tok.file);
        ts.line = tok.line;
        ts.col = tok.col;
        cc_token_t r = cc_scan(&ts);
        if (r.type == tok.type) tok.val = r.val;
        else if (r.type == TOK_STRING_LIT) free((void *)r.val.str.data);
        cc_scanner_free(&ts);
    }
    return tok;
}

static cc_token_t pp_next_token(cc_preproc_t *pp) {
    pp_tok_t t = pp_expand_next(pp);
    return pp_emit(&t);
}

/* C99 6.10.9: `_Pragma ( string-literal )` is a #pragma, and may come out of a
 * macro (Linux's diagnostic push/pop wrappers).  cciigs's #pragma forms are
 * all directives it skips here too, so the operator is consumed and nothing
 * reaches the parser; it reached it as an undeclared function call.  On from
 * C99 (and in GNU mode); in --std=c89 `_Pragma` stays an identifier. */
cc_token_t cc_preproc_next(cc_preproc_t *pp) {
    for (;;) {
        cc_token_t tok = pp_next_token(pp);
        if (tok.type != TOK_IDENT || tok.length != 7 || !tok.start ||
            memcmp(tok.start, "_Pragma", 7) != 0 || !pp_allow_c99())
            return tok;
        cc_token_t lp = pp_next_token(pp);
        if (lp.type != TOK_LPAREN) {
            fprintf(stderr, "%s:%d:%d: error: _Pragma takes a parenthesized string literal\n",
                    tok.file ? tok.file : "<input>", tok.line, tok.col);
            pp->error_count++;
            return lp;
        }
        cc_token_t str = pp_next_token(pp);
        cc_token_t rp = str.type == TOK_STRING_LIT ? pp_next_token(pp) : str;
        if (str.type == TOK_STRING_LIT) free((void *)str.val.str.data);
        if (str.type != TOK_STRING_LIT || rp.type != TOK_RPAREN) {
            fprintf(stderr, "%s:%d:%d: error: _Pragma takes a parenthesized string literal\n",
                    tok.file ? tok.file : "<input>", tok.line, tok.col);
            pp->error_count++;
        }
    }
}

typedef struct { char *p; size_t n, cap; } asm_buf_t;

static void asm_put(asm_buf_t *b, const char *s, size_t n) {
    if (b->n + n + 1 > b->cap) {
        while (b->n + n + 1 > b->cap) b->cap = b->cap ? b->cap * 2 : 256;
        b->p = realloc(b->p, b->cap);
        if (!b->p) pp_oom();
    }
    memcpy(b->p + b->n, s, n);
    b->n += n;
    b->p[b->n] = '\0';
}

static bool asm_ident_char(unsigned char c) {
    return isalnum(c) || c == '_' || c >= 0x80;
}

/* An asm block is read as C tokens in ORCA/C (Asm.pas reads it with
 * NextToken), so an object-like macro names its replacement there as
 * anywhere else: `#define DP 0x02` / `ADC DP` is `ADC 0x02`, a direct-page
 * operand.  The captured text keeps its layout; each identifier naming an
 * enabled object-like macro is replaced by its expansion, rescanned with the
 * macro disabled.  Numbers (`0x800`, `$FF`) and quoted text are copied whole
 * (CC-54). */
static void asm_expand(cc_preproc_t *pp, const char *s, size_t n, asm_buf_t *out) {
    size_t i = 0;
    while (i < n) {
        unsigned char c = (unsigned char)s[i];
        size_t j = i + 1;
        if (c == '\'' || c == '"') {
            while (j < n && s[j] != (char)c && s[j] != '\n') j++;
            if (j < n && s[j] == (char)c) j++;
        } else if (isdigit(c) || c == '$') {
            while (j < n && (asm_ident_char((unsigned char)s[j]) || s[j] == '.')) j++;
        } else if (asm_ident_char(c)) {
            while (j < n && asm_ident_char((unsigned char)s[j])) j++;
            pp_macro_t *m = find_macro_n(pp, s + i, j - i);
            if (m && m->param_count < 0 && !m->active && m->body) {
                m->active++;
                asm_expand(pp, m->body, strlen(m->body), out);
                m->active--;
                i = j;
                continue;
            }
        }
        asm_put(out, s + i, j - i);
        i = j;
    }
}

char *cc_preproc_capture_asm_block(cc_preproc_t *pp) {
    if (!pp || pp->ctx_n > 0 || pp->scanner->has_peek) return NULL;
    char *text = cc_scanner_capture_asm_block(pp->scanner);
    pp->prev_tok_line = pp->scanner->line;
    pp->prev_src = pp->scanner->source;
    pp->prev_end = pp->scanner->pos;
    if (!text || pp->no_expand) return text;
    asm_buf_t out = {0};
    asm_put(&out, "", 0);
    asm_expand(pp, text, strlen(text), &out);
    free(text);
    return out.p;
}

/* A definition from the command line (-D) or a predefine: NAME may carry a
 * parameter list, as `-D'F(x)=x'`. */
void cc_preproc_define(cc_preproc_t *pp, const char *name, const char *value) {
    size_t n = strlen(name) + 1 + (value ? strlen(value) : 0);
    char *text = malloc(n + 1);
    if (!text) pp_oom();
    snprintf(text, n + 1, "%s %s", name, value ? value : "");
    if (!pp_retain_source(pp, text)) { free(text); return; }
    cc_scanner_t ts;
    cc_scanner_init(&ts, text, n, "<command line>");
    pp_define(pp, &ts, false);
    cc_scanner_free(&ts);
}

void cc_preproc_undef(cc_preproc_t *pp, const char *name) {
    pp_macro_t *m = find_macro(pp, name);
    if (m) pp_undefine(pp, m);
}

void cc_preproc_set_no_expand(cc_preproc_t *pp, bool on) {
    if (pp) pp->no_expand = on;
}

void cc_preproc_each_object_macro(cc_preproc_t *pp,
                                  void (*fn)(void *ctx, const char *name, const char *body),
                                  void *ctx) {
    for (int i = 0; pp && i < pp->macro_count; i++)
        if (pp->macros[i]->is_defined && pp->macros[i]->param_count < 0)
            fn(ctx, pp->macros[i]->name, pp->macros[i]->body ? pp->macros[i]->body : "");
}

bool cc_preproc_defined(cc_preproc_t *pp, const char *name) {
    return find_macro(pp, name) != NULL;
}

void cc_preproc_add_include(cc_preproc_t *pp, const char *path) {
    if (pp->include_path_count < PP_MAX_INCLUDES) {
        pp->include_paths[pp->include_path_count++] = strdup(path);
    }
}

void cc_preproc_set_std(cc_preproc_t *pp, cc_std_t std) {
    if (!pp) return;
    g_pp_std = std;
    switch (std) {
        case CC_STD_C89:
            cc_preproc_undef(pp, "__STDC_VERSION__");
            break;
        /* C95 is not modelled; C99 replaces create's 199409L */
        case CC_STD_C99:
            cc_preproc_define(pp, "__STDC_VERSION__", "199901L");
            break;
        case CC_STD_C11:
        case CC_STD_C17:
            /* C17 is 201710L, as ORCA/C (Table.asm stdcVersion) and gcc
             * give it; gnu17 was C11's 201112L (CC-40) */
            cc_preproc_define(pp, "__STDC_VERSION__", std == CC_STD_C17 ? "201710L" : "201112L");
            break;
        case CC_STD_C23:
            cc_preproc_define(pp, "__STDC_VERSION__", "202311L");
            cc_preproc_define(pp, "__STDC_EMBED_NOT_FOUND__", "0");
            cc_preproc_define(pp, "__STDC_EMBED_FOUND__", "1");
            cc_preproc_define(pp, "__STDC_EMBED_EMPTY__", "2");
            /* C23: bool, true, false are keywords (emulated via macros) */
            cc_preproc_define(pp, "bool", "_Bool");
            cc_preproc_define(pp, "true", "1");
            cc_preproc_define(pp, "false", "0");
            /* keywords in C23: a program may define them as macros (C23 7.18p3,
             * 6.4.1p2), so redefining them is not an error */
            find_macro(pp, "bool")->soft = true;
            find_macro(pp, "true")->soft = true;
            find_macro(pp, "false")->soft = true;
            break;
    }
    pp_set_readonly(pp);
}

int cc_preproc_error_count(const cc_preproc_t *pp) {
    return pp ? pp->error_count : 0;
}
