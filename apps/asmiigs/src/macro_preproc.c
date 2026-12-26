/**
 * @file macro_preproc.c
 * @brief MPW Macro Preprocessor Implementation
 *
 * Implements MPW macro preprocessor features for Apple IIgs assembly.
 */

#include "macro_preproc.h"
#include "asm_charclass.h"
#include "expression.h"
#include "lib65816_util.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <stdarg.h>
#include <time.h>     /* ASM-143 &SysDate / &SysTime */

/* Platform compatibility */
#ifdef _MSC_VER
#define strncasecmp _strnicmp
#define strcasecmp _stricmp
#else
#include <strings.h>  /* strcasecmp, strncasecmp on POSIX */
#endif

/* Ledger ASM-212.  A character after `&` in a variable name.  ORCA/M: a label
 * "must start with an alphabetic character, tilde (~) or underscore (_).  The
 * remaining characters can be alphabetic..., numeric... or the underscore
 * character or tilde" (Assembler Reference pp. 24-25), and variables "are coded
 * like a label, but begin with the & character" (p. 26).  ORCA's own macros use
 * &~LA / &~LI (~SETM, ~RESTM); without `~` the name read as empty. */
static bool mp_var_char(int c)
{
    return isalnum((unsigned char)c) || c == '_' || (c == '~' && expr_get_orca_ops());
}

/*===========================================================================
 * Context Management
 *===========================================================================*/

/* Ledger ASM-143.  MPW's built-in &SysDate ("06-May-93") and &SysTime
 * ("16:11:47"): the time of the build (Apple's START.GS.OS, P8, RAM5).
 * SOURCE_DATE_EPOCH (seconds, UTC) fixes it for a reproducible build. */
static void macro_preproc_set_sysdate(macro_preproc_ctx_t *ctx) {
    static const char *mon[12] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                   "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };
    const char *sde = getenv("SOURCE_DATE_EPOCH");
    char *endp = NULL;
    long long e = sde && *sde ? strtoll(sde, &endp, 10) : -1;
    time_t t;
    struct tm *tmv;
    if (e >= 0 && endp && *endp == '\0') {
        t = (time_t)e;
        tmv = gmtime(&t);
    } else {
        t = time(NULL);
        tmv = localtime(&t);
    }
    if (!tmv) return;
    char d[16], h[16];
    if (ctx->orca_builtins) {   /* ASM-237: Asm65816 STIME, "05 Nov 91" / "16:11" */
        snprintf(d, sizeof(d), "%02d %s %02d", tmv->tm_mday, mon[tmv->tm_mon % 12],
                 tmv->tm_year % 100);
        snprintf(h, sizeof(h), "%02d:%02d", tmv->tm_hour, tmv->tm_min);
    } else {
        snprintf(d, sizeof(d), "%02d-%s-%02d", tmv->tm_mday, mon[tmv->tm_mon % 12],
                 tmv->tm_year % 100);
        snprintf(h, sizeof(h), "%02d:%02d:%02d", tmv->tm_hour, tmv->tm_min, tmv->tm_sec);
    }
    macro_preproc_setc(ctx, "SysDate", d);
    macro_preproc_setc(ctx, "SysTime", h);
}

macro_preproc_ctx_t* macro_preproc_create(void) {
    macro_preproc_ctx_t *ctx = (macro_preproc_ctx_t*)alloc_zero(sizeof(macro_preproc_ctx_t));
    if (ctx) {
        ctx->syscnt = 1;  /* Start at 1 for unique labels */
        macro_preproc_set_sysdate(ctx);
    }
    return ctx;
}

void macro_preproc_free_vars(macro_local_var_t *vars) {
    while (vars) {
        macro_local_var_t *next = vars->next;
        free(vars->name);
        if (vars->type == MACRO_VAR_CHARACTER && vars->str_value) {
            free(vars->str_value);
        }
        free(vars);
        vars = next;
    }
}

void macro_preproc_free_labels(macro_label_t *labels) {
    while (labels) {
        macro_label_t *next = labels->next;
        free(labels->name);
        free(labels);
        labels = next;
    }
}

void macro_preproc_destroy(macro_preproc_ctx_t *ctx) {
    if (!ctx) return;

    macro_preproc_free_vars(ctx->local_vars);
    macro_preproc_free_labels(ctx->labels);
    macro_preproc_free_symtbls(ctx);   /* ASM-249 */
    free(ctx->error);
    free(ctx);
}

/* Ledger ASM-28.  `macro_preproc_reset` deliberately KEEPS globals: a GBLA set
 * by one macro must be readable by the next, within a pass.  But the assembler
 * walks the source many times -- pass 1, up to 64 speculative layout-settle
 * walks, then pass 2 -- and a global that accumulates is a global that makes
 * every walk produce a different layout.  `GSFirmware`'s `EQUDS` advances
 * `&EQUSECTPC` once per equate, so with the macro form in use the settle walk
 * drifted for all 64 iterations and the assembler correctly refused to emit
 * bytes it did not trust.
 *
 * A pass is where globals start over.  This is that reset. */
void macro_preproc_reset_all(macro_preproc_ctx_t *ctx) {
    if (!ctx) return;
    macro_local_var_t *v = ctx->local_vars;
    while (v) {
        macro_local_var_t *next = v->next;
        free(v->name);
        if (v->type == MACRO_VAR_CHARACTER) free(v->str_value);
        free(v);
        v = next;
    }
    ctx->local_vars = NULL;
    macro_preproc_free_symtbls(ctx);   /* ASM-249: a pass starts with no tables */
    macro_preproc_reset(ctx);   /* labels and anything else it clears */
    macro_preproc_set_sysdate(ctx);   /* ASM-143: built-ins survive a pass reset */
}

void macro_preproc_reset(macro_preproc_ctx_t *ctx) {
    if (!ctx) return;

    /* Free labels (always scoped to a single macro body) and wipe only
     * non-global variables.  MPW's GBLA (and the default bare "set"
     * inside a macro, which is also global) create vars that must
     * persist across expansions — macros like ExitCode read state
     * (Qpsize, Qlsize, QretA) set by earlier calls to SetupFrame and
     * ParmSize.  LCLA / parameters remain local and get wiped. */
    macro_local_var_t **prev = &ctx->local_vars;
    macro_local_var_t *v = ctx->local_vars;
    while (v) {
        macro_local_var_t *next = v->next;
        if (v->is_global) {
            prev = &v->next;
        } else {
            free(v->name);
            if (v->type == MACRO_VAR_CHARACTER && v->str_value) {
                free(v->str_value);
            }
            *prev = next;
            free(v);
        }
        v = next;
    }
    macro_preproc_free_labels(ctx->labels);

    ctx->labels = NULL;
    ctx->current_line_index = 0;
    ctx->mexit = false;
    free(ctx->error);
    ctx->error = NULL;
    /* Note: symbol_lookup callback is preserved across resets */
}

/*===========================================================================
 * SIG-026: local-variable scope save/restore for macro re-entrancy.
 *
 * A nested macro_expand() calls macro_preproc_reset() which WIPES local vars
 * (parameters + LCLA locals), so a parent macro's parameters (e.g. pulllong's
 * &addr1) are destroyed by a nested call and the parent's later `&addr1+2`
 * substitutes to empty. macro_preproc_save_locals() DETACHES the current list
 * (leaving a fresh empty scope for the nested expansion); restore drops the
 * nested locals but SPLICES any nested-created GLOBALs back (globals persist
 * across expansions in MPW), updating a same-named saved global in place.
 * Returned as void* so callers need not know macro_local_var_t. Gated caller.
 *===========================================================================*/
void* macro_preproc_save_locals(void *ctxp) {
    macro_preproc_ctx_t *ctx = (macro_preproc_ctx_t*)ctxp;
    if (!ctx) return NULL;
    /* Detach ONLY the non-global locals (the caller's parameters + LCLA locals).
     * GLOBALs stay in ctx->local_vars so they remain VISIBLE to the nested macro
     * expansion (MPW: globals persist/shared across expansions; e.g. Loader's
     * &SysMod). */
    macro_local_var_t *detached = NULL;
    macro_local_var_t **pp = &ctx->local_vars;
    while (*pp) {
        macro_local_var_t *v = *pp;
        if (!v->is_global) {
            *pp = v->next;          /* unlink from the ctx list */
            v->next = detached;     /* push onto the detached (caller's) list */
            detached = v;
        } else {
            pp = &v->next;          /* keep the global in place */
        }
    }
    return detached;
}

void macro_preproc_restore_locals(void *ctxp, void *savedp) {
    macro_preproc_ctx_t *ctx = (macro_preproc_ctx_t*)ctxp;
    if (!ctx) return;
    macro_local_var_t *saved = (macro_local_var_t*)savedp;
    /* Wipe the nested expansion's non-global locals; keep globals in place (any
     * global the nested macro created/updated persists — correct MPW scope). */
    macro_local_var_t **pp = &ctx->local_vars;
    while (*pp) {
        macro_local_var_t *v = *pp;
        if (!v->is_global) {
            *pp = v->next;
            free(v->name);
            if (v->type == MACRO_VAR_CHARACTER && v->str_value) free(v->str_value);
            free(v);
        } else {
            pp = &v->next;
        }
    }
    /* Re-attach the caller's saved non-global locals at the front. */
    if (saved) {
        macro_local_var_t *tail = saved;
        while (tail->next) tail = tail->next;
        tail->next = ctx->local_vars;
        ctx->local_vars = saved;
    }
}

void macro_preproc_set_symbol_lookup(macro_preproc_ctx_t *ctx,
                                     symbol_lookup_fn lookup,
                                     void *user_data) {
    if (ctx) {
        ctx->symbol_lookup = lookup;
        ctx->symbol_lookup_data = user_data;
    }
}

const char* macro_preproc_get_error(macro_preproc_ctx_t *ctx) {
    return ctx ? ctx->error : NULL;
}

static void set_preproc_error(macro_preproc_ctx_t *ctx, const char *fmt, ...) {
    if (!ctx) return;
    free(ctx->error);

    char buf[256];
    va_list args;
    va_start(args, fmt);
    vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);

    ctx->error = strdup_safe(buf);
    ctx->error_seq++;   /* ASM-249 */
}

static const char *mp_symfn(macro_preproc_ctx_t *ctx, const char *fn, const char *p,
                            char *out, size_t outsz);

/*===========================================================================
 * Symbol-table functions (ledger ASM-248/249)
 *===========================================================================*/

/* MPW 3.0 Assembler Reference pp. 154-157 and 171.
 *   &NEWSYMTBL               a new table's ID, or 0 when one cannot be made;
 *                            "up to four new symbol tables at any one time".
 *   &ENTERSYM(tbl,sym,v,f)   enter or overwrite; 1 on success, 0 otherwise.
 *   &FINDSYM(tbl,sym)        0 not found; 1 found, &SYSVALUE/&SYSFLAGS set.
 *   &DELSYMTBL(tbl)          1 when deleted, 0 otherwise; never the
 *                            Assembler's own tables.
 * The macro's own tables take a symbol exactly as written, a string or an
 * integer value, and flags 0..32767.  The Assembler's tables (&SYSGLOBAL,
 * &SYSLOCAL) are asked through the assembler callbacks.
 *
 * Refused with an error (the manual does not fix the answer; ledger ASM-249,
 * inference_only): &FINDSYM on a number that is not a live &NEWSYMTBL ID;
 * &ENTERSYM flags outside the stated range, or a string value for one of the
 * Assembler's tables; &SYSLOCAL outside a code module (the manual forbids it)
 * or inside a data record; what the callbacks refuse (see assembler.c). */

typedef struct mp_sym {
    char *name;
    bool is_str;
    int64_t ival;
    char *sval;
    int64_t flags;
    struct mp_sym *next;
} mp_sym_t;

typedef struct mp_symtbl {
    int64_t id;
    mp_sym_t *syms;
    struct mp_symtbl *next;
} mp_symtbl_t;

#define MP_MAX_SYMTBLS 4

static void mp_free_symtbl(mp_symtbl_t *t) {
    mp_sym_t *s = t->syms;
    while (s) {
        mp_sym_t *n = s->next;
        free(s->name);
        free(s->sval);
        free(s);
        s = n;
    }
    free(t);
}

void macro_preproc_free_symtbls(macro_preproc_ctx_t *ctx) {
    if (!ctx) return;
    mp_symtbl_t *t = (mp_symtbl_t *)ctx->symtbls;
    while (t) {
        mp_symtbl_t *n = t->next;
        mp_free_symtbl(t);
        t = n;
    }
    ctx->symtbls = NULL;
    ctx->symtbl_next_id = 0;
    ctx->sys_value_valid = false;
    ctx->sys_flags_valid = false;
}

void macro_preproc_set_symtab_ops(macro_preproc_ctx_t *ctx, symtab_query_fn query,
                                  symtab_enter_fn enter, void *user) {
    if (!ctx) return;
    ctx->symtab_query = query;
    ctx->symtab_enter = enter;
    ctx->symtab_user = user;
}

unsigned macro_preproc_error_seq(macro_preproc_ctx_t *ctx) {
    return ctx ? ctx->error_seq : 0;
}

static mp_symtbl_t *mp_find_tbl(macro_preproc_ctx_t *ctx, int64_t id) {
    for (mp_symtbl_t *t = (mp_symtbl_t *)ctx->symtbls; t; t = t->next)
        if (t->id == id) return t;
    return NULL;
}

/* Remove a variable so it can be re-created with another type. */
static void mp_drop_var(macro_preproc_ctx_t *ctx, const char *name) {
    macro_local_var_t **pv = &ctx->local_vars;
    while (*pv) {
        macro_local_var_t *v = *pv;
        if (strcasecmp(v->name, name) == 0) {
            *pv = v->next;
            free(v->name);
            if (v->type == MACRO_VAR_CHARACTER) free(v->str_value);
            free(v);
            return;
        }
        pv = &v->next;
    }
}

static void mp_set_sys(macro_preproc_ctx_t *ctx, bool is_str, int64_t ival,
                       const char *sval, int64_t flags) {
    mp_drop_var(ctx, "SYSVALUE");
    mp_drop_var(ctx, "SYSFLAGS");
    if (is_str) macro_preproc_setc(ctx, "SYSVALUE", sval ? sval : "");
    else macro_preproc_seta(ctx, "SYSVALUE", ival);
    macro_preproc_seta(ctx, "SYSFLAGS", flags);
    ctx->sys_value_valid = true;
    ctx->sys_flags_valid = true;
}

/* Split "(a, b, ...)" at top-level commas.  Returns the argument count and
 * points *endp past the ')', or -1 when the ')' is missing. */
static int mp_split_args(const char *p, char args[][256], int max, const char **endp) {
    if (*p != '(') return -1;
    p++;
    int n = 0, depth = 1;
    size_t ai = 0;
    bool in_q = false;
    args[0][0] = '\0';
    while (*p) {
        char c = *p;
        if (c == '\'') in_q = !in_q;
        if (!in_q) {
            if (c == '(') depth++;
            else if (c == ')' && --depth == 0) break;
            else if (c == ',' && depth == 1) {
                args[n][ai] = '\0';
                if (++n >= max) return -1;
                ai = 0;
                args[n][0] = '\0';
                p++;
                continue;
            }
        }
        if (ai < 255) args[n][ai++] = c;
        p++;
    }
    if (*p != ')') return -1;
    args[n][ai] = '\0';
    *endp = p + 1;
    return n + 1;
}

static void mp_trim(char *s) {
    char *b = s;
    while (*b == ' ' || *b == '\t') b++;
    if (b != s) memmove(s, b, strlen(b) + 1);
    size_t n = strlen(s);
    while (n && (s[n - 1] == ' ' || s[n - 1] == '\t')) s[--n] = '\0';
}

/* A string argument: variables substituted, quotes taken off.  Returns false
 * when it is not a quoted string (an identifier written bare is taken as is,
 * which is how a substituted &var arrives). */
static bool mp_string_arg(macro_preproc_ctx_t *ctx, const char *arg, char *out, size_t outsz,
                          bool *was_quoted) {
    char *sub = macro_preproc_substitute_vars(ctx, arg);
    char buf[256];
    snprintf(buf, sizeof(buf), "%s", sub ? sub : arg);
    free(sub);
    mp_trim(buf);
    size_t n = strlen(buf);
    *was_quoted = false;
    if (n >= 2 && (buf[0] == '\'' || buf[0] == '"') && buf[n - 1] == buf[0]) {
        buf[n - 1] = '\0';
        /* '' inside a quoted string is one quote */
        size_t o = 0;
        for (size_t k = 1; buf[k] && o + 1 < outsz; k++) {
            out[o++] = buf[k];
            if (buf[k] == '\'' && buf[k + 1] == '\'') k++;
        }
        out[o] = '\0';
        *was_quoted = true;
        return true;
    }
    snprintf(out, outsz, "%s", buf);
    return true;
}

static bool mp_int_arg(macro_preproc_ctx_t *ctx, const char *arg, int64_t *v) {
    char *sub = macro_preproc_substitute_vars(ctx, arg);
    bool ok = macro_preproc_eval_expr(ctx, sub ? sub : arg, v);
    free(sub);
    return ok;
}

/* The table argument: 1 &SYSGLOBAL, 2 &SYSLOCAL, 0 a number in *id; -1 refused. */
static int mp_table_arg(macro_preproc_ctx_t *ctx, const char *fn, const char *arg, int64_t *id) {
    char t[256];
    snprintf(t, sizeof(t), "%s", arg);
    mp_trim(t);
    if (strcasecmp(t, "&SYSGLOBAL") == 0) return 1;
    if (strcasecmp(t, "&SYSLOCAL") == 0) return 2;
    if (!mp_int_arg(ctx, t, id)) {
        set_preproc_error(ctx, "&%s: the table '%s' is not an integer expression "
                          "(MPW 3.0 pp. 155-157; ledger ASM-249)", fn, t);
        return -1;
    }
    return 0;
}

/* One symbol-table call at `p` (the '(' after its name, or anything after
 * &NEWSYMTBL).  Writes the result into out and returns where the source
 * continues; NULL when refused (the error is set). */
static const char *mp_symfn(macro_preproc_ctx_t *ctx, const char *fn, const char *p,
                     char *out, size_t outsz) {
    char args[4][256];
    const char *after = p;
    if (strcasecmp(fn, "NEWSYMTBL") == 0) {
        int live = 0;
        for (mp_symtbl_t *t = (mp_symtbl_t *)ctx->symtbls; t; t = t->next) live++;
        if (live >= MP_MAX_SYMTBLS) {
            snprintf(out, outsz, "0");
            return p;
        }
        mp_symtbl_t *t = (mp_symtbl_t *)calloc(1, sizeof(*t));
        if (!t) {
            snprintf(out, outsz, "0");
            return p;
        }
        t->id = ++ctx->symtbl_next_id;
        t->next = (mp_symtbl_t *)ctx->symtbls;
        ctx->symtbls = t;
        snprintf(out, outsz, "%lld", (long long)t->id);
        return p;
    }
    int want = strcasecmp(fn, "ENTERSYM") == 0 ? 4 : strcasecmp(fn, "FINDSYM") == 0 ? 2 : 1;
    int n = mp_split_args(p, args, 4, &after);
    if (n != want) {
        set_preproc_error(ctx, "&%s takes %d argument%s (MPW 3.0 pp. 155-157)", fn, want,
                          want == 1 ? "" : "s");
        return NULL;
    }
    int64_t id = 0;
    int sys = mp_table_arg(ctx, fn, args[0], &id);
    if (sys < 0) return NULL;

    if (strcasecmp(fn, "DELSYMTBL") == 0) {
        /* p. 157: never &SYSLOCAL or &SYSGLOBAL; 1 when deleted, 0 otherwise. */
        mp_symtbl_t *t = sys ? NULL : mp_find_tbl(ctx, id);
        if (t) {
            mp_symtbl_t **pt = (mp_symtbl_t **)&ctx->symtbls;
            while (*pt != t) pt = &(*pt)->next;
            *pt = t->next;
            mp_free_symtbl(t);
        }
        snprintf(out, outsz, "%d", t ? 1 : 0);
        return after;
    }

    char sym[256];
    bool quoted = false;
    mp_string_arg(ctx, args[1], sym, sizeof(sym), &quoted);
    if (!sym[0]) {
        set_preproc_error(ctx, "&%s: empty symbol name", fn);
        return NULL;
    }

    if (strcasecmp(fn, "FINDSYM") == 0) {
        if (sys) {
            if (!ctx->symtab_query) {
                set_preproc_error(ctx, "&FINDSYM: no assembler symbol table here");
                return NULL;
            }
            char err[200] = "";
            int64_t v = 0;
            int fl = 0;
            int rc = ctx->symtab_query(ctx->symtab_user, sys == 1 ? 0 : 1, sym, &v, &fl,
                                       err, sizeof(err));
            if (rc < 0) {
                set_preproc_error(ctx, "&FINDSYM: %s", err);
                return NULL;
            }
            if (rc == 0) {
                ctx->sys_value_valid = ctx->sys_flags_valid = false;
                snprintf(out, outsz, "0");
                return after;
            }
            mp_set_sys(ctx, false, v, NULL, fl);
            if (rc == 2) ctx->sys_value_valid = false;   /* relocatable EQU */
            snprintf(out, outsz, "1");
            return after;
        }
        mp_symtbl_t *t = mp_find_tbl(ctx, id);
        if (!t) {
            set_preproc_error(ctx, "&FINDSYM: table %lld is not a live &NEWSYMTBL table "
                              "(MPW 3.0 p. 156; ledger ASM-249, inference_only)",
                              (long long)id);
            return NULL;
        }
        for (mp_sym_t *s = t->syms; s; s = s->next) {
            if (strcmp(s->name, sym) == 0) {   /* exactly as entered (p. 156) */
                mp_set_sys(ctx, s->is_str, s->ival, s->sval, s->flags);
                snprintf(out, outsz, "1");
                return after;
            }
        }
        ctx->sys_value_valid = ctx->sys_flags_valid = false;
        snprintf(out, outsz, "0");
        return after;
    }

    /* &ENTERSYM */
    char vtext[256];
    bool vquoted = false;
    mp_string_arg(ctx, args[2], vtext, sizeof(vtext), &vquoted);
    int64_t flags = 0;
    if (!mp_int_arg(ctx, args[3], &flags)) {
        set_preproc_error(ctx, "&ENTERSYM: flags is not an integer expression (MPW 3.0 p. 155)");
        return NULL;
    }
    if (sys) {
        if (vquoted) {
            set_preproc_error(ctx, "&ENTERSYM: the Assembler's tables take a 32-bit "
                              "integer value, not a string (MPW 3.0 p. 155; ledger "
                              "ASM-249, inference_only)");
            return NULL;
        }
        int64_t v = 0;
        if (!mp_int_arg(ctx, args[2], &v)) {
            set_preproc_error(ctx, "&ENTERSYM: value is not an integer expression "
                              "(MPW 3.0 p. 155)");
            return NULL;
        }
        if (flags != 0 && flags != 1) {
            set_preproc_error(ctx, "&ENTERSYM: flags must be 0 (EQU) or 1 (SET) for the "
                              "Assembler's tables, not %lld (MPW 3.0 p. 155; ledger "
                              "ASM-249, inference_only)", (long long)flags);
            return NULL;
        }
        if (!ctx->symtab_enter) {
            set_preproc_error(ctx, "&ENTERSYM: no assembler symbol table here");
            return NULL;
        }
        char err[200] = "";
        int rc = ctx->symtab_enter(ctx->symtab_user, sys == 1 ? 0 : 1, sym, v, (int)flags,
                                   err, sizeof(err));
        if (rc < 0) {
            set_preproc_error(ctx, "&ENTERSYM: %s", err);
            return NULL;
        }
        snprintf(out, outsz, "%d", rc ? 1 : 0);
        return after;
    }
    mp_symtbl_t *t = mp_find_tbl(ctx, id);
    if (!t) {   /* p. 155: 1 when entered, 0 otherwise */
        snprintf(out, outsz, "0");
        return after;
    }
    if (flags < 0 || flags > 32767) {
        set_preproc_error(ctx, "&ENTERSYM: flags %lld is outside 0..32767 (MPW 3.0 p. 155; "
                          "ledger ASM-249, inference_only)", (long long)flags);
        return NULL;
    }
    int64_t iv = 0;
    if (!vquoted && !mp_int_arg(ctx, args[2], &iv)) {
        set_preproc_error(ctx, "&ENTERSYM: value is neither a string nor an integer "
                          "expression (MPW 3.0 p. 155)");
        return NULL;
    }
    mp_sym_t *s = t->syms;
    while (s && strcmp(s->name, sym) != 0) s = s->next;
    if (!s) {
        s = (mp_sym_t *)calloc(1, sizeof(*s));
        if (!s || !(s->name = strdup_safe(sym))) {
            free(s);
            snprintf(out, outsz, "0");
            return after;
        }
        s->next = t->syms;
        t->syms = s;
    }
    free(s->sval);
    s->sval = vquoted ? strdup_safe(vtext) : NULL;
    s->is_str = vquoted;
    s->ival = vquoted ? 0 : iv;
    s->flags = flags;
    snprintf(out, outsz, "1");
    return after;
}

/*===========================================================================
 * Variable Management
 *===========================================================================*/

static macro_local_var_t* find_var(macro_preproc_ctx_t *ctx, const char *name) {
    if (!ctx || !name) return NULL;

    /* Skip leading & if present */
    if (*name == '&') name++;

    for (macro_local_var_t *v = ctx->local_vars; v; v = v->next) {
        if (strcasecmp(v->name, name) == 0) {
            return v;
        }
    }
    return NULL;
}

static macro_local_var_t* create_var(macro_preproc_ctx_t *ctx, const char *name,
                                      macro_var_type_t type) {
    if (!ctx || !name) return NULL;

    /* Skip leading & if present */
    if (*name == '&') name++;

    macro_local_var_t *var = (macro_local_var_t*)alloc_zero(sizeof(macro_local_var_t));
    if (!var) return NULL;

    var->name = strdup_safe(name);
    var->type = type;
    var->next = ctx->local_vars;
    ctx->local_vars = var;

    return var;
}

/* LCLA/LCLC/LCLB declare LOCAL-scoped variables: wiped on each macro
 * reset.  is_global stays 0 from alloc_zero. */
bool macro_preproc_lcla(macro_preproc_ctx_t *ctx, const char *name) {
    if (!ctx || !name) return false;
    macro_local_var_t *v = find_var(ctx, name);
    if (v) { v->is_global = 0; return true; }
    return create_var(ctx, name, MACRO_VAR_ARITHMETIC) != NULL;
}

bool macro_preproc_lclc(macro_preproc_ctx_t *ctx, const char *name) {
    if (!ctx || !name) return false;
    macro_local_var_t *v = find_var(ctx, name);
    if (v) { v->is_global = 0; return true; }

    macro_local_var_t *var = create_var(ctx, name, MACRO_VAR_CHARACTER);
    if (var) {
        var->str_value = strdup_safe("");  /* Initialize to empty string */
    }
    return var != NULL;
}

bool macro_preproc_lclb(macro_preproc_ctx_t *ctx, const char *name) {
    if (!ctx || !name) return false;
    macro_local_var_t *v = find_var(ctx, name);
    if (v) { v->is_global = 0; return true; }
    return create_var(ctx, name, MACRO_VAR_BOOLEAN) != NULL;
}

/* Set a parameter-scoped variable (local, wiped on reset). Used by
 * macro_expand for macro parameters so they don't pollute global state. */
bool macro_preproc_setc_local(macro_preproc_ctx_t *ctx, const char *name,
                              const char *value) {
    if (!ctx || !name) return false;
    macro_local_var_t *var = find_var(ctx, name);
    if (!var) {
        var = create_var(ctx, name, MACRO_VAR_CHARACTER);
        if (!var) return false;
    }
    var->is_global = 0;
    if (var->type == MACRO_VAR_CHARACTER && var->str_value) free(var->str_value);
    var->type = MACRO_VAR_CHARACTER;
    var->str_value = strdup_safe(value ? value : "");
    return true;
}

bool macro_preproc_seta_local(macro_preproc_ctx_t *ctx, const char *name,
                              int64_t value) {
    if (!ctx || !name) return false;
    macro_local_var_t *var = find_var(ctx, name);
    if (!var) {
        var = create_var(ctx, name, MACRO_VAR_ARITHMETIC);
        if (!var) return false;
    }
    var->is_global = 0;
    if (var->type == MACRO_VAR_CHARACTER && var->str_value) free(var->str_value);
    var->type = MACRO_VAR_ARITHMETIC;
    var->num_value = value;
    return true;
}

/* SETA/SETC/SETB default NEW variables to GLOBAL scope (MPW semantics:
 * bare "set" without an explicit LCLA/GBLA is global and persists).
 * Re-setting an existing variable preserves its current scope. */
bool macro_preproc_seta(macro_preproc_ctx_t *ctx, const char *name, int64_t value) {
    if (!ctx || !name) return false;

    macro_local_var_t *var = find_var(ctx, name);
    int newly_created = 0;
    if (!var) {
        var = create_var(ctx, name, MACRO_VAR_ARITHMETIC);
        newly_created = 1;
    }
    if (!var) return false;

    if (newly_created) var->is_global = 1;
    var->num_value = value;
    return true;
}

bool macro_preproc_setc(macro_preproc_ctx_t *ctx, const char *name, const char *value) {
    if (!ctx || !name) return false;

    macro_local_var_t *var = find_var(ctx, name);
    int newly_created = 0;
    if (!var) {
        var = create_var(ctx, name, MACRO_VAR_CHARACTER);
        newly_created = 1;
    }
    if (!var) return false;

    if (newly_created) var->is_global = 1;
    if (var->str_value) free(var->str_value);
    var->str_value = strdup_safe(value ? value : "");
    return true;
}

bool macro_preproc_setb(macro_preproc_ctx_t *ctx, const char *name, int value) {
    if (!ctx || !name) return false;

    macro_local_var_t *var = find_var(ctx, name);
    int newly_created = 0;
    if (!var) {
        var = create_var(ctx, name, MACRO_VAR_BOOLEAN);
        newly_created = 1;
    }
    if (!var) return false;

    if (newly_created) var->is_global = 1;
    var->bool_value = value ? 1 : 0;
    return true;
}

bool macro_preproc_get_num(macro_preproc_ctx_t *ctx, const char *name, int64_t *value_out) {
    if (!ctx || !name) return false;

    macro_local_var_t *var = find_var(ctx, name);
    if (!var) return false;

    if (value_out) {
        *value_out = (var->type == MACRO_VAR_BOOLEAN) ? var->bool_value : var->num_value;
    }
    return true;
}

bool macro_preproc_get_str(macro_preproc_ctx_t *ctx, const char *name, const char **value_out) {
    if (!ctx || !name) return false;

    macro_local_var_t *var = find_var(ctx, name);
    if (!var || var->type != MACRO_VAR_CHARACTER) return false;

    if (value_out) *value_out = var->str_value;
    return true;
}

bool macro_preproc_get_bool(macro_preproc_ctx_t *ctx, const char *name, int *value_out) {
    if (!ctx || !name) return false;

    macro_local_var_t *var = find_var(ctx, name);
    if (!var || var->type != MACRO_VAR_BOOLEAN) return false;

    if (value_out) *value_out = var->bool_value;
    return true;
}

/*===========================================================================
 * String Operations (MPW Functions)
 *===========================================================================*/

bool macro_preproc_amid(const char *source, int start, int length,
                        char *result, size_t result_size) {
    if (!result || result_size == 0) return false;
    result[0] = '\0';

    if (!source || start < 1 || length < 0) return true;

    size_t src_len = strlen(source);

    /* MPW uses 1-based indexing */
    size_t start_idx = (size_t)(start - 1);

    if (start_idx >= src_len) return true;  /* Start beyond end */

    size_t copy_len = (size_t)length;
    if (start_idx + copy_len > src_len) {
        copy_len = src_len - start_idx;
    }
    if (copy_len >= result_size) {
        copy_len = result_size - 1;
    }

    memcpy(result, source + start_idx, copy_len);
    result[copy_len] = '\0';

    return true;
}

int macro_preproc_count(const char *value) {
    if (!value) return 0;
    /* Skip leading whitespace */
    while (*value == ' ' || *value == '\t') value++;
    if (*value == '\0') return 0;

    /* ORCA semantics: count comma-separated items.  Outer parentheses,
     * if present, are peeled before counting.  Nested parens and quoted
     * strings are opaque so their internal commas don't split elements. */
    const char *p = value;
    const char *stop = value + strlen(value);
    /* Trim trailing whitespace */
    while (stop > p && (stop[-1] == ' ' || stop[-1] == '\t')) stop--;

    /* Peel one layer of outer parens */
    if (p < stop && *p == '(' && stop[-1] == ')') {
        p++;
        stop--;
        /* Still-empty after peeling = empty list */
        while (p < stop && (*p == ' ' || *p == '\t')) p++;
        if (p == stop) return 0;
    }

    int count = 1;
    int paren = 0;
    char quote = 0;
    for (; p < stop; p++) {
        if (quote) {
            if (*p == quote) quote = 0;
        } else if (*p == '\'' || *p == '"') {
            quote = *p;
        } else if (*p == '(') {
            paren++;
        } else if (*p == ')') {
            if (paren > 0) paren--;
        } else if (*p == ',' && paren == 0) {
            count++;
        }
    }

    return count;
}

int macro_preproc_length(const char *value) {
    if (!value) return 0;
    return (int)strlen(value);
}

/*===========================================================================
 * Label Management
 *===========================================================================*/

bool macro_preproc_scan_labels(macro_preproc_ctx_t *ctx,
                                const char **lines, size_t num_lines) {
    if (!ctx || !lines) return false;

    /* Clear existing labels */
    macro_preproc_free_labels(ctx->labels);
    ctx->labels = NULL;

    for (size_t i = 0; i < num_lines; i++) {
        const char *line = lines[i];
        if (!line) continue;

        /* Skip leading whitespace */
        while (*line && isspace((unsigned char)*line)) line++;

        /* Check for dot-prefixed label */
        if (*line == '.') {
            line++;  /* Skip dot */

            /* Extract label name */
            char name[64];
            size_t j = 0;
            while (*line && (isalnum((unsigned char)*line) || *line == '_') && j < 63) {
                name[j++] = *line++;
            }
            name[j] = '\0';

            if (j > 0) {
                /* Check if followed by whitespace or end (it's a label definition) */
                if (*line == '\0' || isspace((unsigned char)*line)) {
                    macro_label_t *lbl = (macro_label_t*)alloc_zero(sizeof(macro_label_t));
                    if (lbl) {
                        lbl->name = strdup_safe(name);
                        lbl->line_index = i;
                        lbl->next = ctx->labels;
                        ctx->labels = lbl;
                    }
                }
            }
        }
    }

    return true;
}

bool macro_preproc_find_label(macro_preproc_ctx_t *ctx,
                               const char *label_name, size_t *line_index_out) {
    if (!ctx || !label_name) return false;

    /* Skip leading dot if present */
    if (*label_name == '.') label_name++;

    for (macro_label_t *lbl = ctx->labels; lbl; lbl = lbl->next) {
        if (strcasecmp(lbl->name, label_name) == 0) {
            if (line_index_out) *line_index_out = lbl->line_index;
            return true;
        }
    }

    set_preproc_error(ctx, "Undefined macro label: .%s", label_name);
    return false;
}

/* Find the closest backward label relative to from_index.  Used by
 * ORCA's ^label syntax in AGO/AIF to disambiguate repeated label names
 * — the macro loops in gsh.mac's if2 use `ago ^cmp` to branch back to
 * .cmp earlier in the macro body. */
bool macro_preproc_find_label_backward(macro_preproc_ctx_t *ctx,
                                        const char *label_name,
                                        size_t from_index,
                                        size_t *line_index_out) {
    if (!ctx || !label_name) return false;
    if (*label_name == '^' || *label_name == '.') label_name++;

    bool found = false;
    size_t best = 0;
    for (macro_label_t *lbl = ctx->labels; lbl; lbl = lbl->next) {
        if (strcasecmp(lbl->name, label_name) == 0) {
            if (lbl->line_index < from_index) {
                if (!found || lbl->line_index > best) {
                    best = lbl->line_index;
                    found = true;
                }
            }
        }
    }
    if (found && line_index_out) *line_index_out = best;
    return found;
}

/*===========================================================================
 * Conditional Branching
 *===========================================================================*/

bool macro_preproc_aif(macro_preproc_ctx_t *ctx, bool condition, const char *label_name) {
    if (!ctx || !label_name) return false;

    if (condition) {
        size_t idx;
        if (macro_preproc_find_label(ctx, label_name, &idx)) {
            ctx->current_line_index = idx;
            return true;
        }
    }
    return false;
}

bool macro_preproc_ago(macro_preproc_ctx_t *ctx, const char *label_name) {
    if (!ctx || !label_name) return false;

    size_t idx;
    if (macro_preproc_find_label(ctx, label_name, &idx)) {
        ctx->current_line_index = idx;
        return true;
    }
    return false;
}

/*===========================================================================
 * Expression Evaluation
 *===========================================================================*/

/* R2-6: cap mutual recursion (parse_atom -> eval_expr_internal -> parse_term ->
 * parse_atom) so deeply nested parens cannot overflow the C stack. */
#define MACRO_EXPR_MAX_DEPTH 256

/* Forward declarations: eval_expr_depth carries the recursion-depth counter;
 * eval_expr_internal is the depth-0 entry used by all existing call sites. */
static int64_t eval_expr_depth(macro_preproc_ctx_t *ctx, const char **pp, int depth);
static int64_t eval_expr_internal(macro_preproc_ctx_t *ctx, const char **pp);

/* Skip whitespace */
static void skip_ws(const char **pp) {
    while (**pp && isspace((unsigned char)**pp)) (*pp)++;
}

/* Ledger ASM-206.  `C:name` / `L:name` of a label in SETA, SETB or a
 * conditional with operators: ORCA/M's attributes of the label (pp. 343-344;
 * 2.1.0 FEval SATRB LB2 gives C: 1 for a found label).  The assembler
 * answers in an ORCA file; anywhere else *pp is left unchanged and the
 * caller keeps its old 0. */
static bool mp_label_attribute(macro_preproc_ctx_t *ctx, char attr, const char **pp,
                               int64_t *out) {
    if (!ctx || !ctx->symbol_lookup) return false;
    const char *q = *pp;
    char key[132];
    size_t n = 0;
    key[n++] = attr;
    key[n++] = ':';
    if (!(isalpha((unsigned char)*q) || *q == '_' || *q == '~')) return false;
    while (*q && (isalnum((unsigned char)*q) || *q == '_' || *q == '~') &&
           n < sizeof(key) - 1) {
        key[n++] = *q++;
    }
    key[n] = '\0';
    int64_t v = 0;
    if (!ctx->symbol_lookup(ctx->symbol_lookup_data, key, &v)) return false;
    *pp = q;
    *out = v;
    return true;
}

/* Parse a number or variable reference */
static int64_t parse_atom(macro_preproc_ctx_t *ctx, const char **pp, int depth) {
    skip_ws(pp);

    /* Ledger ASM-28.  In ATOM position `*` is the assembly-time program counter,
     * not multiplication -- `*-Rel~Org+Bnk~Org` is "here, minus the section
     * origin".  parse_term already handles `*` as an infix operator, and this
     * only fires where an operand is expected, so the two cannot be confused.
     *
     * Resolved through the same symbol-lookup callback as everything else, with
     * the name "*"; assembler.c answers it from codegen_logical_pc().  Without a
     * callback there is no PC to have, and 0 is what this returned before. */
    if (**pp == '*') {
        (*pp)++;
        int64_t pc = 0;
        if (ctx && ctx->symbol_lookup) {
            (void)ctx->symbol_lookup(ctx->symbol_lookup_data, "*", &pc);
        }
        return pc;
    }

    /* Parentheses */
    if (**pp == '(') {
        /* R2-6: bail at the depth cap. Skip the rest of the line so the caller
         * does not spin, and return 0 instead of recursing further. */
        if (depth >= MACRO_EXPR_MAX_DEPTH) {
            while (**pp) (*pp)++;
            return 0;
        }
        (*pp)++;
        int64_t result = eval_expr_depth(ctx, pp, depth + 1);
        skip_ws(pp);
        if (**pp == ')') (*pp)++;
        return result;
    }

    /* C: count operator */
    if (strncasecmp(*pp, "C:", 2) == 0) {
        *pp += 2;
        skip_ws(pp);

        /* Get variable reference */
        if (**pp == '&') {
            (*pp)++;
            char name[64];
            size_t i = 0;
            while (**pp && mp_var_char(**pp) && i < 63) {
                name[i++] = *(*pp)++;
            }
            name[i] = '\0';

            const char *value = NULL;
            if (macro_preproc_get_str(ctx, name, &value)) {
                return macro_preproc_count(value);
            }
            /* For arithmetic variables, treat as single value */
            int64_t num;
            if (macro_preproc_get_num(ctx, name, &num)) {
                return 1;
            }
            return 0;
        }
        int64_t av = 0;
        if (mp_label_attribute(ctx, 'C', pp, &av)) return av;   /* ASM-206 */
        return 0;
    }

    /* L: length operator */
    if (strncasecmp(*pp, "L:", 2) == 0) {
        *pp += 2;
        skip_ws(pp);

        /* Get variable reference */
        if (**pp == '&') {
            (*pp)++;
            char name[64];
            size_t i = 0;
            while (**pp && mp_var_char(**pp) && i < 63) {
                name[i++] = *(*pp)++;
            }
            name[i] = '\0';

            const char *value = NULL;
            if (macro_preproc_get_str(ctx, name, &value)) {
                return macro_preproc_length(value);
            }
            return 0;
        }
        int64_t av = 0;
        if (mp_label_attribute(ctx, 'L', pp, &av)) return av;   /* ASM-206 */
        return 0;
    }

    /* Variable reference */
    if (**pp == '&') {
        (*pp)++;
        char name[64];
        size_t i = 0;
        while (**pp && mp_var_char(**pp) && i < 63) {
            name[i++] = *(*pp)++;
        }
        name[i] = '\0';

        /* SIG-010: &s2i(expr) = string-to-integer, as macro_preproc_substitute_vars
         * already evaluates it (ledger ASM-190 removed the ROSETTA_MACRO_S2I gate
         * that this copy alone carried). Without it, `&s2i(...)` falls to the &variable path below,
         * find_var("s2i") misses -> returns 0, so `&count seta &s2i(&param_bytes)-2`
         * sets count=0 and Stack_Cleanup's `while &count>0 do pla` never runs ->
         * Next_Dictionary's `Stack_Cleanup 4` drops its `pla` -> rts pops a parameter
         * -> wild return $01/0009 -> BRK $01/000A. Evaluate the argument as a numeric
         * expression (the arg is a numeric string after macro-param substitution).
         * A non-s2i name falls straight through. */
        if ((strcasecmp(name, "s2i") == 0 ||
             strcasecmp(name, "STRTOINT") == 0) && **pp == '(') {   /* ASM-250: p. 154 */
            if (depth >= MACRO_EXPR_MAX_DEPTH) { while (**pp) (*pp)++; return 0; }
            (*pp)++;                                  /* consume '(' */
            int64_t inner = eval_expr_depth(ctx, pp, depth + 1);
            skip_ws(pp);
            if (**pp == ')') (*pp)++;                 /* consume ')' */
            return inner;
        }

        /* Ledger ASM-118.  MPW &MIN(a,b,...) / &MAX(a,b,...) in a SETA or
         * condition.  GSToolbox/ACE/ace.asm builds its predictor tables with
         * `&bb SETA (&max(&IPt-1,1))<<5`; the name fell to find_var, missed,
         * and read 0, where Apple's TOOL029 holds $20.  (The open-code
         * expression evaluator already had them.) */
        if ((strcasecmp(name, "MIN") == 0 || strcasecmp(name, "MAX") == 0) && **pp == '(') {
            if (depth >= MACRO_EXPR_MAX_DEPTH) { while (**pp) (*pp)++; return 0; }
            bool want_max = (name[1] == 'A' || name[1] == 'a');
            (*pp)++;                                  /* consume '(' */
            int64_t best = eval_expr_depth(ctx, pp, depth + 1);
            skip_ws(pp);
            while (**pp == ',') {
                (*pp)++;
                int64_t v = eval_expr_depth(ctx, pp, depth + 1);
                if (want_max ? v > best : v < best) best = v;
                skip_ws(pp);
            }
            if (**pp == ')') (*pp)++;                 /* consume ')' */
            return best;
        }

        /* &SYSCNT and &SYSNDX are one index.  macro_expand stores the
         * pass-local expansion id once per invocation; a reference does
         * not increment it. */
        if (strcasecmp(name, "SYSCNT") == 0 || strcasecmp(name, "SYSNDX") == 0) {
            return ctx ? ctx->syscnt : 0;
        }

        /* Look up by type.  Character vars must be parsed as a numeric
         * string — the union aliases str_value and num_value, so reading
         * num_value for a character var returns the pointer bits. */
        macro_local_var_t *var = find_var(ctx, name);
        if (!var) return 0;
        if (var->type == MACRO_VAR_CHARACTER) {
            if (!var->str_value) return 0;
            const char *vp = var->str_value;
            while (*vp && isspace((unsigned char)*vp)) vp++;
            int neg = 0;
            if (*vp == '-') { neg = 1; vp++; }
            else if (*vp == '+') { vp++; }
            int64_t v = 0;
            if (*vp == '$') {
                vp++;
                while (isxdigit((unsigned char)*vp)) {
                    char c = *vp++;
                    v <<= 4;
                    if (c >= '0' && c <= '9') v |= c - '0';
                    else if (c >= 'A' && c <= 'F') v |= c - 'A' + 10;
                    else v |= c - 'a' + 10;
                }
            } else {
                while (isdigit((unsigned char)*vp)) {
                    v = v * 10 + (*vp++ - '0');
                }
            }
            return neg ? -v : v;
        }
        if (var->type == MACRO_VAR_BOOLEAN) return var->bool_value;
        return var->num_value;
    }

    /* GSOS61-35.  A quoted comparison is a macro condition, not a number:
     *   ("&C"="#").AND.(S:LONGA)
     * substitutes to ("#"="#").AND.(1).  A quote was not an atom, so the
     * expression stopped at 0 and pushword never took its PEA path.
     * Anything that is not a comparison is left unconsumed, which is what
     * a quote in this parser did before. */
    if (**pp == '"' || **pp == '\'') {
        const char *save = *pp;
        char q = *(*pp)++;
        char left[256];
        size_t n = 0;
        while (**pp && **pp != q && n < sizeof(left) - 1)
            left[n++] = *(*pp)++;
        left[n] = '\0';
        if (**pp == q) (*pp)++;
        skip_ws(pp);
        int ne = 0;
        bool cmp = false;
        if (**pp == '<' && (*pp)[1] == '>') {
            ne = 1;
            cmp = true;
            *pp += 2;
        } else if (**pp == '=') {
            cmp = true;
            *pp += ((*pp)[1] == '=') ? 2 : 1;
        }
        if (cmp) {
            skip_ws(pp);
            if (**pp == '"' || **pp == '\'') {
                char q2 = *(*pp)++;
                char right[256];
                size_t m = 0;
                while (**pp && **pp != q2 && m < sizeof(right) - 1)
                    right[m++] = *(*pp)++;
                right[m] = '\0';
                if (**pp == q2) (*pp)++;
                int eq = strcmp(left, right) == 0;
                return ne ? (eq ? 0 : 1) : (eq ? 1 : 0);
            }
        }
        *pp = save;
        return 0;
    }

    /* Hex number */
    if (**pp == '$') {
        (*pp)++;
        int64_t value = 0;
        while (isxdigit((unsigned char)**pp)) {
            char c = *(*pp)++;
            value <<= 4;
            if (c >= '0' && c <= '9') value |= c - '0';
            else if (c >= 'A' && c <= 'F') value |= c - 'A' + 10;
            else if (c >= 'a' && c <= 'f') value |= c - 'a' + 10;
        }
        return value;
    }

    /* Ledger ASM-118.  Binary number.  ACE's ExpandingMan picks its unrolled
     * phase with `&phase SETA (&bytenow AND %0000000000001111)`; with no
     * `%` literal here the term read 0 and every expansion took phase 0. */
    if (**pp == '%' && ((*pp)[1] == '0' || (*pp)[1] == '1')) {
        (*pp)++;
        int64_t value = 0;
        while (**pp == '0' || **pp == '1') {
            value = (value << 1) | (*(*pp)++ - '0');
        }
        return value;
    }

    /* Decimal number */
    if (isdigit((unsigned char)**pp) || **pp == '-') {
        int neg = 0;
        if (**pp == '-') {
            neg = 1;
            (*pp)++;
        }
        int64_t value = 0;
        while (isdigit((unsigned char)**pp)) {
            value = value * 10 + (*(*pp)++ - '0');
        }
        return neg ? -value : value;
    }

    /* Ledger ASM-28.  A BARE identifier -- an assembler symbol, not a
     * preprocessor `&`-variable -- fell through to the `return 0` below
     * WITHOUT EVEN CONSUMING ITS CHARACTERS, so the caller stopped at the
     * first letter and the rest of the expression was dropped.  That is
     * the last FillTo gap: `FillTo A35DRIVER+A35LGTH` builds the string
     * `(A35DRIVER+A35LGTH)-<here>` and hands it to `&EVAL`, which
     * returned 0, so `DCB.B &PCadrs,&val` emitted nothing and the AD3.5
     * driver came out $1EEE long against Apple's $5600.  A literal
     * address (`FillTo $C796`, Port7) worked, which is why the macro
     * looked correct on the module that was being measured.
     *
     * Resolved through the same callback that already answers `*` and an
     * unknown `&name`.  ORCA identifiers admit `~` and `.`, which the
     * firmware's own `Rel~Org` / `Bnk~Org` need.  An unresolved name
     * still yields 0, as before -- but it is now CONSUMED, so the rest of
     * the expression is still parsed. */
    /* Bare `NOT(x)` -- logical negation, MPW's spelling without the `&`.
     *
     * It must be recognised BEFORE the bare-identifier path below, which would
     * otherwise consume `not` as an assembler symbol, fail to resolve it, and
     * return 0 while leaving `(x)` for the caller to misread.
     *
     * The same gap existed in the assembler-level evaluator (expressions.c,
     * where only the `&NOT(` form was handled).  Both are needed, because a
     * macro body's IF is evaluated here and a top-level IF is evaluated there --
     * so fixing one alone leaves the other silently wrong, in the opposite
     * direction: bare `not(1)` yielded 0 at top level (never true) and yielded
     * true inside a macro.
     *
     * This is what breaks Apple's assert macro in the System 7.1 ROM tree.
     * `IOPDefs.aii` defines
     *     if      not(&Eval(&boolExpr)) then
     *     aerror  &concat('Assertion Failed - ',&boolExpr)
     * and `&Eval` was answering correctly all along -- 1 for a true predicate --
     * but `not(1)` did not evaluate to 0 here, so `aerror` fired on every one
     * of the 120 asserts across IOPKernel, ADBDriver and SWIMDriver. */
    /* Ledger ASM-209.  ORCA/M's unary `.NOT.`: "boolean negation, producing
     * true (1) if the following factor is false" (Assembler Reference p. 313;
     * 2.1.0 FEval.asm EV5: SLOGK then EOR #1).  It was not an operator here,
     * so `&n SETA .NOT.0` gave 0 and ORCA's LONG/SHORT `AIF .NOT.&M,.B` was
     * text, hence true: LONGA ON was skipped and `AND #$8000` assembled 29 00. */
    if (**pp == '.' && strncasecmp(*pp, ".NOT.", 5) == 0) {
        if (depth >= MACRO_EXPR_MAX_DEPTH) { while (**pp) (*pp)++; return 0; }
        *pp += 5;
        int64_t inner = parse_atom(ctx, pp, depth + 1);
        return inner == 0 ? 1 : 0;
    }
    if ((**pp == 'n' || **pp == 'N') && strncasecmp(*pp, "NOT", 3) == 0 &&
        (*pp)[3] == '(') {
        if (depth >= MACRO_EXPR_MAX_DEPTH) { while (**pp) (*pp)++; return 0; }
        *pp += 4;                                 /* consume "NOT(" */
        int64_t inner = eval_expr_depth(ctx, pp, depth + 1);
        skip_ws(pp);
        if (**pp == ')') (*pp)++;                 /* consume ')' */
        return (inner == 0) ? 1 : 0;
    }

    /* `@` and `?` open an MPW-style LOCAL label, and they were missing from
     * both the entry test and the character set below -- so `@name` was not
     * recognised as an identifier at all, fell to the `return 0` at the end of
     * this function, and (as ASM-28 records for bare identifiers) did not even
     * consume its characters.  The assembler-level evaluator has always
     * accepted `@` in its symbol path; this side did not, so the same text
     * resolved in one evaluator and vanished in the other.
     *
     * That is what stops Apple's ADBDriver.aii:
     *     @ResetWait  equ  (Tres-(132-15))/@ResetLoopCount-(4+15)
     *     SetBusAfter @ResetWait
     * whose macro computes `&eval(&Count)/5` with &Count = @ResetWait-22.  With
     * @ResetWait unresolved the count went negative, the quotient came out
     * below 1, and Apple's own guard fired `aerror 'Wait value too small'` --
     * a correct diagnostic about a value the evaluator had invented. */
    if (isalpha((unsigned char)**pp) || **pp == '_' || **pp == '~' ||
        **pp == '@' || **pp == '?') {
        char name[128];
        size_t n = 0;
        if (**pp == '@' || **pp == '?') {
            name[n++] = *(*pp)++;         /* keep the sigil: it is part of the name */
        }
        /* Ledger ASM-232: an ORCA label stops at '.' (Asm65816 SANID). */
        bool orca = expr_get_orca_ops();
        while (**pp && (isalnum((unsigned char)**pp) || **pp == '_' ||
                        **pp == '~' || (**pp == '.' && !orca)) && n < sizeof(name) - 1) {
            name[n++] = *(*pp)++;
        }
        name[n] = '\0';
        int64_t v = 0;
        bool found = false;
        if (ctx && ctx->symbol_lookup) {
            found = ctx->symbol_lookup(ctx->symbol_lookup_data, name, &v);
        }
        /* Ledger ASM-232.  In an ORCA file a label that is not defined is
         * $8000 (Asm65816 FEval SLBEV -> TOK_ISP 1, SUSTN), in AIF, SETA and
         * SETB alike. */
        if (!found && orca && name[0] != '@' && name[0] != '?')
            v = 0x8000;
        return v;
    }

    return 0;
}

static bool mp_word_op(const char *p, const char *word, size_t len);

/* Parse multiplication/division */
static int64_t parse_term(macro_preproc_ctx_t *ctx, const char **pp, int depth) {
    int64_t result = parse_atom(ctx, pp, depth);

    while (1) {
        skip_ws(pp);
        if (**pp == '*') {
            (*pp)++;
            result *= parse_atom(ctx, pp, depth);
        } else if (mp_word_op(*pp, "MOD", 3)) {
            /* Audit 2026-10-25.  ORCA/M's bare MOD, multiplicative like *.  It
             * was absent from this evaluator (the assembler's own parser has had
             * it since ASM-24), so (n MOD 2) stopped after n and <>0 was
             * true for every non-zero n: GS.OS Stack_Cleanup emitted a zero
             * stack adjust for each two-byte cleanup. */
            *pp += 3;
            int64_t divisor = parse_atom(ctx, pp, depth);
            if (divisor != 0) result %= divisor;
        } else if ((*pp)[0] == '/' && (*pp)[1] == '/') {
            /* `//` is MPW's integer MODULO, and it was absent here, so `a//b`
             * was consumed by the single `/` below as `a / (/b)` -- the second
             * slash is not an atom, parse_atom returned 0, the divide-by-zero
             * guard left `result` untouched, and the whole expression silently
             * came out as plain `a/b`.  Measured: &Eval(17//5) answered 3 where
             * MPW answers 2, and &Eval(20//5) answered 4 where MPW answers 0.
             *
             * Checked BEFORE '/' so the two slashes are not split.
             *
             * Apple's ADBDriver.aii needs it -- its CallWaiting macro splits a
             * cycle count into a quotient and a remainder to pick which of the
             * SetBusPlus<n> entry points to call:
             *     &q seta &eval(&Count)/5
             *     &r seta &eval(&Count)//5
             * and then `jsr &Routine&r` names the routine after the remainder.
             * A wrong remainder calls the wrong entry point, which is a timing
             * bug in a bit-banged ADB line rather than anything that would
             * fail to assemble. */
            *pp += 2;
            int64_t divisor = parse_atom(ctx, pp, depth);
            if (divisor != 0) result %= divisor;
        } else if (**pp == '/') {
            (*pp)++;
            int64_t divisor = parse_atom(ctx, pp, depth);
            if (divisor != 0) result /= divisor;
        } else {
            break;
        }
    }

    return result;
}

/* Parse addition/subtraction */
static int64_t parse_addsub(macro_preproc_ctx_t *ctx, const char **pp, int depth) {
    int64_t result = parse_term(ctx, pp, depth);

    while (1) {
        skip_ws(pp);
        if (**pp == '+') {
            (*pp)++;
            result += parse_term(ctx, pp, depth);
        } else if (**pp == '-') {
            (*pp)++;
            result -= parse_term(ctx, pp, depth);
        } else {
            break;
        }
    }

    return result;
}

/* Ledger ASM-36.  The macro-level expression evaluator understood only
 * `+ - * / ( )`, and the macro-level CONDITION evaluator was a token
 * comparator that read a left token, looked for a relational operator right
 * after it, and -- when it found something else -- ANSWERED FROM THE TOKEN
 * ALONE, silently discarding the rest of the line.
 *
 * GS/OS writes every pixel map through a macro that guards itself:
 *
 *     if  (&len(&hexStr)<TAB><TAB>AND 1) <> 0 then
 *     aerror 'Odd number of bytes in HEX directive'
 *
 * `&len(...)` substitutes to 12, the token comparator extracted `12`, found
 * `AND` where it wanted an operator, and returned "12 is non-zero, therefore
 * TRUE" -- so Apple's own evenness check reported every icon in qdaux, scrap
 * and GQuit as malformed, and the SmartPort parameter lists in UniDisk3.5 with
 * them.  (The tabs matter: the ` AND ` splitter above requires spaces, so the
 * condition never even reached the logical-connective path.)
 *
 * Two layers close it.  `parse_rel` gives the evaluator the relational
 * operators, including the mac_roman glyphs Apple's classic-Mac sources use
 * (`\xB2` less-or-equal, `\xB3` greater-or-equal, `\xAD` not-equal) and their
 * UTF-8 spellings; `eval_expr_depth` gives it the ORCA word operators
 * AND / OR / XOR / EOR as BITWISE operators, which is what they are inside an
 * expression.  Both are additive: an expression using none of them parses
 * exactly as before, and `parse_atom`'s parenthesised recursion re-enters at
 * the top so a sub-expression gets the whole grammar. */
static bool mp_relop_at(const char *p, int which, size_t *len_out) {
    /* which: 0 = <=, 1 = >=, 2 = <> */
    unsigned char c0 = (unsigned char)p[0];
    if (c0 == 0xE2 && (unsigned char)p[1] == 0x89) {   /* UTF-8 forms */
        unsigned char c2 = (unsigned char)p[2];
        if ((which == 0 && c2 == 0xA4) || (which == 1 && c2 == 0xA5) ||
            (which == 2 && c2 == 0xA0)) { *len_out = 3; return true; }
        return false;
    }
    if ((which == 0 && c0 == 0xB2) || (which == 1 && c0 == 0xB3) ||
        (which == 2 && c0 == 0xAD)) { *len_out = 1; return true; }
    if (which == 0 && p[0] == '<' && p[1] == '=') { *len_out = 2; return true; }
    if (which == 1 && p[0] == '>' && p[1] == '=') { *len_out = 2; return true; }
    if (which == 2 && ((p[0] == '<' && p[1] == '>') ||
                       (p[0] == '!' && p[1] == '='))) { *len_out = 2; return true; }
    return false;
}

/* Shift level: binds tighter than the comparisons below and looser than
 * addition above, which is where `>>` and `<<` sit in MPW's assembler.
 *
 * They were absent from this evaluator entirely -- `grep -c '">>"'` answered 0 --
 * so `a>>b` was consumed by the single-character `>` comparison in parse_rel
 * and silently became `a > b`.  A wrong VALUE, from source that assembles
 * clean, which is the failure class that matters most.
 *
 * Apple's IOP sources depend on it.  IOPDefs.aii asserts adjacency of the
 * block-copy request codes:
 *     assert  (bcIOPtoHOST>>1)=0
 *     assert  (bcCompare>>1)<>0
 * and ADBDriver.aii asserts that two delays share a high byte:
 *     assert  (SRQPollDelay>>8)=(AutoPollRate>>8)
 * All four were reported as violated while the operands were correct, because
 * the shift never happened.  Checked before the comparisons so `>>` is not
 * mistaken for `>`, and the assembler-level evaluator already agrees:
 * `dc.b (bcCompare>>1)` gives 1 there. */
static int64_t parse_shift(macro_preproc_ctx_t *ctx, const char **pp, int depth) {
    int64_t result = parse_addsub(ctx, pp, depth);

    while (1) {
        skip_ws(pp);
        if ((*pp)[0] == '>' && (*pp)[1] == '>') {
            *pp += 2;
            int64_t n = parse_addsub(ctx, pp, depth);
            result = (n < 0 || n > 63) ? 0 : (int64_t)((uint64_t)result >> n);
        } else if ((*pp)[0] == '<' && (*pp)[1] == '<') {
            *pp += 2;
            int64_t n = parse_addsub(ctx, pp, depth);
            result = (n < 0 || n > 63) ? 0 : (int64_t)((uint64_t)result << n);
        } else {
            break;
        }
    }

    return result;
}

static int64_t parse_rel(macro_preproc_ctx_t *ctx, const char **pp, int depth) {
    int64_t left = parse_shift(ctx, pp, depth);
    skip_ws(pp);
    size_t n = 0;
    if (mp_relop_at(*pp, 0, &n)) {
        *pp += n;
        return (left <= parse_shift(ctx, pp, depth)) ? 1 : 0;
    }
    if (mp_relop_at(*pp, 1, &n)) {
        *pp += n;
        return (left >= parse_shift(ctx, pp, depth)) ? 1 : 0;
    }
    if (mp_relop_at(*pp, 2, &n)) {
        *pp += n;
        return (left != parse_shift(ctx, pp, depth)) ? 1 : 0;
    }
    if ((*pp)[0] == '=') {
        *pp += ((*pp)[1] == '=') ? 2 : 1;
        return (left == parse_shift(ctx, pp, depth)) ? 1 : 0;
    }
    if ((*pp)[0] == '<') {
        (*pp)++;
        return (left < parse_shift(ctx, pp, depth)) ? 1 : 0;
    }
    if ((*pp)[0] == '>') {
        (*pp)++;
        return (left > parse_shift(ctx, pp, depth)) ? 1 : 0;
    }
    return left;
}

/* Whole-word match for an ORCA bitwise word operator. */
static bool mp_word_op(const char *p, const char *word, size_t len) {
    if (strncasecmp(p, word, len) != 0) return false;
    char after = p[len];
    return !(isalnum((unsigned char)after) || after == '_');
}

static int64_t eval_expr_depth(macro_preproc_ctx_t *ctx, const char **pp, int depth) {
    int64_t result = parse_rel(ctx, pp, depth);

    while (1) {
        skip_ws(pp);
        /* GSOS61-35.  Dotted .AND. .OR. .EOR. are MPW's logical operators.
         * The space-separated words below stay bitwise: a parenthesized
         * `AND` inside an arithmetic condition is not this form.  Logical,
         * so 5 .AND. 2 is 1, matching the assembler expression parser. */
        if (**pp == '.' && (strncasecmp(*pp, ".AND.", 5) == 0 ||
                            strncasecmp(*pp, ".EOR.", 5) == 0 ||
                            strncasecmp(*pp, ".OR.", 4) == 0)) {
            int dotted = (strncasecmp(*pp, ".OR.", 4) == 0) ? 2 : 1;
            if (strncasecmp(*pp, ".EOR.", 5) == 0) dotted = 3;
            *pp += (dotted == 2) ? 4 : 5;
            int64_t rhs = parse_rel(ctx, pp, depth);
            int lb = result != 0;
            int rb = rhs != 0;
            if (dotted == 2) result = (lb || rb) ? 1 : 0;
            else if (dotted == 3) result = (lb != rb) ? 1 : 0;
            else result = (lb && rb) ? 1 : 0;
        } else if (mp_word_op(*pp, "AND", 3)) {
            *pp += 3;
            result &= parse_rel(ctx, pp, depth);
        } else if (mp_word_op(*pp, "XOR", 3) || mp_word_op(*pp, "EOR", 3)) {
            *pp += 3;
            result ^= parse_rel(ctx, pp, depth);
        } else if (mp_word_op(*pp, "OR", 2)) {
            *pp += 2;
            result |= parse_rel(ctx, pp, depth);
        } else {
            break;
        }
    }

    return result;
}

static int64_t eval_expr_internal(macro_preproc_ctx_t *ctx, const char **pp) {
    /* Every numeric macro consumer enters here, including &EVAL and SETA.
     * Do not let the historical parser discard a selected pipe suffix. */
    if (!expr_check_macro_pipe_binding(*pp)) {
        set_preproc_error(ctx, "%s", expr_get_pipe_error_reason());
        while (**pp) (*pp)++;
        return 0;
    }
    return eval_expr_depth(ctx, pp, 0);
}

bool macro_preproc_eval_expr(macro_preproc_ctx_t *ctx, const char *expr, int64_t *result_out) {
    if (!expr) {
        if (result_out) *result_out = 0;
        return true;
    }

    if (!expr_check_macro_pipe_binding(expr)) {
        set_preproc_error(ctx, "%s", expr_get_pipe_error_reason());
        if (result_out) *result_out = 0;
        return false;
    }

    const char *p = expr;
    int64_t result = eval_expr_internal(ctx, &p);

    if (result_out) *result_out = result;
    return true;
}

/* "2+2" is an expression, not a string to compare with "4".  A leading
 * minus is a signed literal and stays on the token path.  A minus after
 * '|' is the default-mode spelling of ($80000000|-1), which the pipe gate
 * still compares as text.  Selected ORCA pipes are refused earlier. */
static bool token_needs_expr(const char *s) {
    if (!s || !s[0]) return false;
    for (size_t i = 0; s[i]; i++) {
        char c = s[i];
        /* Ledger ASM-209: a dotted ORCA operator (`.NOT.&M` substitutes to
         * `.NOT.1`) makes the token an expression, not text. */
        if (c == '.' && (strncasecmp(s + i, ".NOT.", 5) == 0 ||
                         strncasecmp(s + i, ".AND.", 5) == 0 ||
                         strncasecmp(s + i, ".EOR.", 5) == 0 ||
                         strncasecmp(s + i, ".OR.", 4) == 0))
            return true;
        if (c == '+' || c == '*' || c == '/' || c == '(')
            return true;
        if (c == '-' && i > 0 && s[i - 1] != '|')
            return true;
    }
    return false;
}

/* Helper: Extract a token (string or identifier) for condition comparison */
/* ASM-107: does the condition token starting at p open with a quote? */
static bool cond_token_quoted(const char *p) {
    while (*p == ' ' || *p == '\t' || *p == '(') p++;
    return *p == '\'' || *p == '"';
}

static const char* extract_cond_token(const char *p, char *out, size_t maxlen) {
    size_t i = 0;
    skip_ws(&p);

    /* Skip leading parentheses - MPW conditions often wrap in parens */
    while (*p == '(') p++;
    skip_ws(&p);

    /* Handle quoted string - extract contents without quotes */
    if (*p == '\'' || *p == '"') {
        char quote = *p++;
        while (*p && *p != quote && i < maxlen - 1) {
            out[i++] = *p++;
        }
        if (*p == quote) p++;
    } else {
        /* Unquoted token - read until operator or whitespace
         * Special case: if token starts with < or >, check if it's an addressing
         * mode prefix (like <DialogFont for direct page) rather than an operator.
         * If followed by alphanumeric, include the prefix in the token. */
        bool first_char = true;
        while (*p && i < maxlen - 1) {
            /* Check for operators (but not at start if followed by alnum) */
            if (*p == '=' || *p == ')' || *p == ' ' || *p == '\t' ||
                (unsigned char)*p == 0xAD) {
                break;
            }
            /* < and > are operators unless at start followed by alnum (addr prefix) */
            if (*p == '<' || *p == '>') {
                if (!first_char) {
                    /* Operator in the middle of an expression: stop. */
                    break;
                }
                /* Ledger ASM-28.  At the START of a token, `<`/`>` is
                 * either an ORCA addressing-mode prefix (`<label`, `<$12`,
                 * `<(a+b)`) or a relational operator whose LEFT OPERAND IS
                 * EMPTY.  The old test asked only whether the next
                 * character was alphanumeric, and on a no -- which `>` is
                 * -- fell through to the copy below and ABSORBED the
                 * operator into the token.  So `IF &sectname <> '' THEN`
                 * with an unset `&sectname` became left=`<`, op=`>`,
                 * right=`''`, and answered TRUE for a variable that is
                 * empty.  That is the `EQUSECT` gap: the macro then emitted
                 * `EQU` with no label and its operand landed in the
                 * mnemonic field.
                 *
                 * Decide by what FOLLOWS: an operand can begin with an
                 * identifier, a number sigil or a paren; a relational
                 */
                /* Decide by what FOLLOWS, and state the rule in the
                 * direction that cannot over-reach: `<`/`>` here is the
                 * OPERATOR only when the next character cannot begin an
                 * operand at all -- `>` (the `<>` pair), `=` (`<=`/`>=`),
                 * whitespace, or end of string.  Everything else stays an
                 * addressing-mode prefix, which is what `<label`, `<$12`,
                 * `<*-1` and `<(a+b)` need.  Enumerating what MAY follow a
                 * prefix instead was tried first and cost two corpus
                 * modules: `*` was not in the list. */
                /* NARROW on purpose.  Only the `<>` pair is treated as an
                 * operator here; `<=`, `>=`, a lone `<`/`>` and every
                 * addressing-prefix form keep the previous behaviour.
                 * A wider rule -- "operator unless the next character can
                 * start an operand" -- was tried first and cost two corpus
                 * modules and nine moved hashes, so the rule is confined
                 * to the shape that is actually wrong. */
                if (*p == '<' && p[1] == '>') break;
                /* Addressing-mode prefix: include it. */
                out[i++] = *p++;
                first_char = false;
                continue;
            }
            out[i++] = *p++;
            first_char = false;
        }
    }
    out[i] = '\0';

    /* Skip trailing parentheses */
    while (*p == ')') p++;

    return p;
}

/* Helper: case-insensitive search for word with spaces */
/* Ledger ASM-36.  `AND`/`OR` are the LOGICAL connectives here, but the same
 * words are ORCA's BITWISE operators, and a bitwise use is normally wrapped in
 * parentheses precisely because it is an operand, not a connective:
 *
 *     if (&len(&hexStr) AND 1) <> 0 then
 *         aerror 'Odd number of bytes in HEX directive'
 *
 * Splitting on that `AND` cut the condition into `(&len(...)` and `1) <> 0` --
 * two fragments, neither of them the test the source wrote -- and the macro that
 * validates every GS/OS pixel map then answered from the wreckage.  Only a
 * connective at PAREN DEPTH ZERO can be the split point; anything inside
 * brackets belongs to the expression there.  Quoted text is skipped as before. */
static const char* find_logical_op(const char *s, const char *op) {
    size_t op_len = strlen(op);
    int depth = 0;
    while (*s) {
        /* Skip quoted strings */
        if (*s == '\'' || *s == '"') {
            char quote = *s++;
            while (*s && *s != quote) s++;
            if (*s) s++;
            continue;
        }
        if (*s == '(') { depth++; s++; continue; }
        if (*s == ')') { if (depth > 0) depth--; s++; continue; }
        /* Check for operator with a blank before and after, outside brackets.  MPW separates tokens by a
         * space or a TAB: Apple's all.game.macros writes `IF &addr[1:1]='#'<TAB>AND &SETTING(...)`, and
         * a space-only test left that condition unsplit (blocker register A1). */
        if (depth == 0 && (*s == ' ' || *s == '\t') &&
            strncasecmp(s + 1, op, op_len) == 0 && (s[1 + op_len] == ' ' || s[1 + op_len] == '\t')) {
            return s;
        }
        s++;
    }
    return NULL;
}

bool macro_preproc_eval_condition(macro_preproc_ctx_t *ctx, const char *condition) {
    if (!condition) return false;
    /* Conditions can take a token-comparison path without numeric parsing.
     * Check before splitting/short-circuiting so no pipe branch is ignored. */
    if (!expr_check_macro_pipe_binding(condition)) {
        set_preproc_error(ctx, "%s", expr_get_pipe_error_reason());
        return false;
    }

    /* `NOT(...)` spanning the WHOLE condition.
     *
     * A macro body's IF is evaluated here, not by the assembler's expression
     * evaluator, and this function works by splitting around a comparison
     * operator -- of which `not(1)` has none.  It therefore fell through to the
     * token path, where `not` resolved as an unknown symbol and the condition
     * came out TRUE.  The identical gap in the assembler-level evaluator made
     * the same text come out FALSE at top level, so the two disagreed about
     * `if not(x) then` depending only on whether it sat inside a macro.
     *
     * This is the second half of the fix for Apple's assert macro in the
     * System 7.1 ROM tree (`IOPDefs.aii`):
     *
     *     if      not(&Eval(&boolExpr)) then
     *     aerror  &concat('Assertion Failed - ',&boolExpr)
     *
     * `&Eval` was already answering correctly; `not(1)` was not, so `aerror`
     * fired on all 120 asserts across IOPKernel, ADBDriver and SWIMDriver
     * regardless of whether the predicate held.
     *
     * Deliberately conservative: it applies only when `NOT(` opens the
     * condition and its matching `)` closes it, so `a AND not(b)` is untouched
     * here and reaches this branch through the AND split below, with `not(b)`
     * as a whole condition of its own. */
    {
        const char *q = condition;
        while (*q == ' ' || *q == '\t') q++;
        if (strncasecmp(q, "NOT", 3) == 0 && q[3] == '(') {
            const char *inner = q + 4;
            const char *e = inner;
            int paren = 1;
            while (*e) {
                if (*e == '(') paren++;
                else if (*e == ')') { paren--; if (paren == 0) break; }
                e++;
            }
            if (paren == 0) {
                const char *after = e + 1;
                while (*after == ' ' || *after == '\t') after++;
                if (*after == '\0') {
                    size_t n = (size_t)(e - inner);
                    char *sub = malloc(n + 1);
                    if (!sub) return false;
                    memcpy(sub, inner, n);
                    sub[n] = '\0';
                    bool v = macro_preproc_eval_condition(ctx, sub);
                    free(sub);
                    return !v;
                }
            }
        }
    }

    /* Check for AND/OR operators (lowest precedence, evaluated first) */
    const char *and_pos = find_logical_op(condition, "AND");
    const char *or_pos = find_logical_op(condition, "OR");

    /* Use the rightmost operator for left-to-right evaluation */
    const char *op_pos = NULL;
    int is_and = 0;
    if (and_pos && or_pos) {
        op_pos = (and_pos > or_pos) ? and_pos : or_pos;
        is_and = (and_pos > or_pos);
    } else if (and_pos) {
        op_pos = and_pos;
        is_and = 1;
    } else if (or_pos) {
        op_pos = or_pos;
        is_and = 0;
    }

    if (op_pos) {
        /* Split condition at operator */
        size_t left_len = op_pos - condition;
        char *left_cond = malloc(left_len + 1);
        if (!left_cond) return false;
        memcpy(left_cond, condition, left_len);
        left_cond[left_len] = '\0';

        const char *right_cond = op_pos + (is_and ? 5 : 4); /* Skip " AND " or " OR " */

        bool left_val = macro_preproc_eval_condition(ctx, left_cond);
        free(left_cond);

        if (is_and) {
            /* AND: short-circuit if left is false */
            if (!left_val) return false;
            return macro_preproc_eval_condition(ctx, right_cond);
        } else {
            /* OR: short-circuit if left is true */
            if (left_val) return true;
            return macro_preproc_eval_condition(ctx, right_cond);
        }
    }

    /* Audit 2026-10-25.  `<text><NE>''` (0xAD, Mac Roman not-equal) is the string
     * test "text is not empty": Apple's pushword/pushlong guard the operand load
     * with IF &addr<NE>'' THEN lda &addr.  The tokeniser/numeric path read
     * >StrPtr+2<NE>'' as arithmetic over an unknown symbol (0) and [<ev]<NE>'' as
     * the operator `<` after `[`, so the condition was false and the lda was
     * DROPPED (PushLong >StrPtr and pushlong [<ev],n came out as a bare pha in 9
     * toolbox modules).  A comparison (= or not-equal) of one whitespace-free
     * operand against the EMPTY string is always a string comparison. */
    {
        char tb[512];
        size_t tn = strlen(condition);
        if (tn < sizeof(tb)) {
            memcpy(tb, condition, tn + 1);
            while (tn && (tb[tn - 1] == ' ' || tb[tn - 1] == '\t')) tb[--tn] = '\0';
            if (tn >= 4 && strncasecmp(tb + tn - 4, "THEN", 4) == 0 &&
                (tn == 4 || tb[tn - 5] == ' ' || tb[tn - 5] == '\t')) {
                tn -= 4;
                tb[tn] = '\0';
                while (tn && (tb[tn - 1] == ' ' || tb[tn - 1] == '\t')) tb[--tn] = '\0';
            }
            if (tn >= 2 && tb[tn - 2] == tb[tn - 1] &&
                (tb[tn - 1] == '\'' || tb[tn - 1] == '"')) {
                tn -= 2;
                tb[tn] = '\0';
                while (tn && (tb[tn - 1] == ' ' || tb[tn - 1] == '\t')) tb[--tn] = '\0';
                int ne = -1;   /* 1 = not-equal, 0 = equal */
                if (tn >= 1 && (unsigned char)tb[tn - 1] == 0xAD) { ne = 1; tn -= 1; }
                /* Ledger ASM-253: the same not-equal sign as UTF-8 U+2260
                 * (E2 89 A0), which is how the converted GS/OS 6.0.1 tree
                 * stores BLaunch.Macros' `IF &mode<NE>''`.  Only 0xAD was
                 * recognised here, so a bare `native` took THEN and skipped
                 * ELSE `long` (Sel.Alt.n, 7 bytes short). */
                else if (tn >= 3 && (unsigned char)tb[tn - 3] == 0xE2 &&
                         (unsigned char)tb[tn - 2] == 0x89 &&
                         (unsigned char)tb[tn - 1] == 0xA0) { ne = 1; tn -= 3; }
                else if (tn >= 2 && tb[tn - 2] == '<' && tb[tn - 1] == '>') { ne = 1; tn -= 2; }
                else if (tn >= 2 && tb[tn - 2] == '!' && tb[tn - 1] == '=') { ne = 1; tn -= 2; }
                else if (tn >= 1 && tb[tn - 1] == '=' &&
                         !(tn >= 2 && (tb[tn - 2] == '<' || tb[tn - 2] == '>' ||
                                       tb[tn - 2] == '=' || tb[tn - 2] == '!'))) {
                    ne = 0; tn -= 1;
                }
                if (ne >= 0) {
                    tb[tn] = '\0';
                    while (tn && (tb[tn - 1] == ' ' || tb[tn - 1] == '\t')) tb[--tn] = '\0';
                    size_t s0 = 0;
                    while (s0 < tn && (tb[s0] == ' ' || tb[s0] == '\t')) s0++;
                    bool simple = true;
                    for (size_t i = s0; i < tn; i++) {
                        unsigned char c = (unsigned char)tb[i];
                        if (c == ' ' || c == '\t' || c == '=' || c == 0xAD || c == '\'' || c == '"') {
                            simple = false; break;
                        }
                    }
                    if (simple) {
                        bool nonempty = s0 < tn;
                        return ne ? nonempty : !nonempty;
                    }
                }
            }
        }
    }

    /* Ledger ASM-232.  An ORCA AIF condition is one FEval expression (FSntx
     * AIF1: OPRF, FEVAL, branch if the value is not 0), so `nowhere=$8000`,
     * `.not.nowhere` and `L>=65536` are arithmetic, with an undefined label
     * $8000.  A quoted string or an unsubstituted & keeps the token path, and
     * so does a `|`/`!`: the ORCA shift is refused in a macro expression
     * (expr_check_macro_pipe_binding) and the MPW-bound pipe is a Rosetta
     * mode the token path already defines (asmiigs_macro_pipe_policy). */
    if (expr_get_orca_ops() && !strpbrk(condition, "'\"&|!")) {
        const char *q = condition;
        while (*q == ' ' || *q == '\t') q++;
        if (!*q) return false;
        int64_t v = 0;
        if (macro_preproc_eval_expr(ctx, condition, &v))
            return v != 0;
    }

    const char *p = condition;
    char left_str[256], right_str[256];

    /* Extract left side as string token */
    bool left_quoted = cond_token_quoted(p);
    p = extract_cond_token(p, left_str, sizeof(left_str));

    skip_ws(&p);

    /* Get operator */
    char op[3] = {0};
    if ((unsigned char)*p == 0xAD) {
        /* Mac Roman not-equal sign */
        op[0] = '<'; op[1] = '>';
        p++;
    } else if (*p == '=' && *(p+1) != '=') {
        op[0] = '=';
        p++;
    } else if (*p == '<' && *(p+1) == '>') {
        op[0] = '<'; op[1] = '>';
        p += 2;
    } else if (*p == '<' && *(p+1) == '=') {
        op[0] = '<'; op[1] = '=';
        p += 2;
    } else if (*p == '>' && *(p+1) == '=') {
        op[0] = '>'; op[1] = '=';
        p += 2;
    } else if (*p == '<') {
        op[0] = '<';
        p++;
    } else if (*p == '>') {
        op[0] = '>';
        p++;
    } else {
        /* No relational operator directly after the first token.
         *
         * Ledger ASM-36.  This used to answer from that token alone and throw
         * the rest of the line away, so `(&len(&hexStr) AND 1) <> 0` -- with the
         * `&len` already substituted to 12 -- became "12, which is non-zero,
         * therefore TRUE", and Apple's evenness guard condemned every pixel map
         * it was written to protect.  Silently ignoring the tail of a condition
         * cannot be right in any case: if text remains, the token split was the
         * wrong reading, so evaluate the WHOLE condition as an expression
         * (which now understands the relational and ORCA word operators).
         *
         * A condition that IS just one token still takes the old path, so
         * `IF &flag` on a string variable keeps its string truthiness. */
        const char *tail = p;
        while (*tail == ' ' || *tail == '\t') tail++;
        /* (2-2) has no relational operator left after the token split, and
         * the old path treated the text "2-2" as true. */
        if (*tail != '\0' || token_needs_expr(left_str)) {
            /* Trim a trailing MPW `THEN`, which is part of the directive, not
             * of the expression. */
            char cbuf[512];
            size_t clen = strlen(condition);
            if (clen >= sizeof(cbuf)) clen = sizeof(cbuf) - 1;
            memcpy(cbuf, condition, clen);
            cbuf[clen] = '\0';
            while (clen > 0 && (cbuf[clen - 1] == ' ' || cbuf[clen - 1] == '\t'))
                cbuf[--clen] = '\0';
            if (clen >= 5 && (cbuf[clen - 5] == ' ' || cbuf[clen - 5] == '\t') &&
                strncasecmp(cbuf + clen - 4, "THEN", 4) == 0) {
                clen -= 5;
                cbuf[clen] = '\0';
            }
            int64_t v = 0;
            (void)macro_preproc_eval_expr(ctx, cbuf, &v);
            return v != 0;
        }
        /* No operator - treat non-empty/non-zero as true */
        if (left_str[0] == '\0') return false;
        /* Try numeric: if it parses as 0, check if it was actually "0" */
        char *endp;
        long val = strtol(left_str, &endp, 0);
        if (*endp == '\0') return val != 0;
        /* Ledger ASM-147.  A bare symbol name is its value.  AppleShare's
         * ProcName macro is `IF DebugCode THEN brl over / dc.w $7771 /
         * name / over ENDIF` with `DebugCode equ 0`; the name read as a
         * non-empty string, so every routine carried a NiftyList name that
         * Apple's APPLESHARE.FST does not.  Only a defined symbol answers
         * here; any other text keeps its string truthiness. */
        if (!left_quoted && ctx && ctx->symbol_lookup &&
            (isalpha((unsigned char)left_str[0]) || left_str[0] == '_' ||
             left_str[0] == '~' || left_str[0] == '@')) {
            bool ident = true;
            for (const char *q = left_str; *q; q++) {
                if (!(isalnum((unsigned char)*q) || *q == '_' || *q == '~' ||
                      *q == '@' || *q == '.' || *q == ':')) {
                    ident = false;
                    break;
                }
            }
            int64_t sv = 0;
            if (ident && ctx->symbol_lookup(ctx->symbol_lookup_data, left_str, &sv))
                return sv != 0;
        }
        /* Non-numeric non-empty string is true */
        return true;
    }

    skip_ws(&p);

    /* Extract right side as string token */
    bool right_quoted = cond_token_quoted(p);
    p = extract_cond_token(p, right_str, sizeof(right_str));
    /* ASM-MACRO-COMPARE.  (2+2)=4 survived as the strings "2+2" and "4",
     * so the true branch was skipped and the assembler still exited 0.
     * The same split made 1+S:LONGI=2 false after the setting had been
     * substituted to 1+1 or 1+0.  The expression evaluator already has
     * the arithmetic and the comparison. */
    if (token_needs_expr(left_str) || token_needs_expr(right_str)) {
        int64_t v = 0;
        (void)macro_preproc_eval_expr(ctx, condition, &v);
        return v != 0;
    }
    /* Evaluate C: (count) expressions in both left and right */
    char left_eval[256], right_eval[256];
    safe_strcpy(left_eval, left_str, sizeof(left_eval));
    safe_strcpy(right_eval, right_str, sizeof(right_eval));

    /* Try to resolve bare identifiers (like Qpsize) from symbol table */
    /* Ledger ASM-107: not against a quoted string.  MPW compares the text:
     * DialogMgr's moveword `IF &to1='0' GOTO .b` with &to1 = DefProcParm
     * (EQU 0) is false in Apple's TOOL021 (`ldy #0 / lda [..],y`).  Reading
     * the value made it 0 = '0', true, and dropped the LDY. */
    bool text_compare = left_quoted || right_quoted;   /* a quoted token is never a symbol */
    if (ctx->symbol_lookup && left_str[0] != '\0' && !text_compare) {
        /* Check if it looks like an identifier (starts with letter/underscore) */
        char c = left_str[0];
        if (asm_is_letter(c) || c == '_') {
            /* Not a number, not quoted - try symbol lookup */
            int64_t sym_value;
            if (ctx->symbol_lookup(ctx->symbol_lookup_data, left_str, &sym_value)) {
                snprintf(left_eval, sizeof(left_eval), "%lld", (long long)sym_value);
            }
        }
    }
    if (ctx->symbol_lookup && right_str[0] != '\0' && !text_compare) {
        char c = right_str[0];
        if (asm_is_letter(c) || c == '_') {
            int64_t sym_value;
            if (ctx->symbol_lookup(ctx->symbol_lookup_data, right_str, &sym_value)) {
                snprintf(right_eval, sizeof(right_eval), "%lld", (long long)sym_value);
            }
        }
    }

    if (strncasecmp(left_str, "C:", 2) == 0) {
        /* C:&var - count characters in variable
         * After substitution, empty var becomes just "C:" - count is 0.
         */
        const char *pp = left_str + 2;
        while (*pp && isspace((unsigned char)*pp)) pp++;
        int64_t count = 0;  /* Default: empty/missing = 0 */
        if (*pp == '&') {
            pp++;
            char varname[64];
            size_t vi = 0;
            while (*pp && mp_var_char(*pp) && vi < 63) {
                varname[vi++] = *pp++;
            }
            varname[vi] = '\0';
            if (vi > 0) {
                const char *value = NULL;
                if (macro_preproc_get_str(ctx, varname, &value)) {
                    count = macro_preproc_count(value);
                }
            }
        } else if (*pp != '\0') {
            /* Ledger ASM-206.  `C:name` (C:&var was rewritten to its count
             * above) is ORCA/M's count attribute of a label: 1 if defined,
             * else 0 (p. 343).  The assembler answers it in an ORCA file;
             * otherwise count comma-separated items as before. */
            int64_t cv = 0;
            if (ctx->symbol_lookup &&
                ctx->symbol_lookup(ctx->symbol_lookup_data, left_str, &cv))
                count = cv;
            else
                count = macro_preproc_count(pp);
        }
        snprintf(left_eval, sizeof(left_eval), "%lld", (long long)count);
    }
    if (strncasecmp(right_str, "C:", 2) == 0) {
        /* C:&var - count characters in variable
         * After substitution, empty var becomes just "C:" - count is 0.
         */
        const char *pp = right_str + 2;
        while (*pp && isspace((unsigned char)*pp)) pp++;
        int64_t count = 0;  /* Default: empty/missing = 0 */
        if (*pp == '&') {
            pp++;
            char varname[64];
            size_t vi = 0;
            while (*pp && mp_var_char(*pp) && vi < 63) {
                varname[vi++] = *pp++;
            }
            varname[vi] = '\0';
            if (vi > 0) {
                const char *value = NULL;
                if (macro_preproc_get_str(ctx, varname, &value)) {
                    count = macro_preproc_count(value);
                }
            }
        } else if (*pp != '\0') {
            /* Ledger ASM-206.  `C:name` (C:&var was rewritten to its count
             * above) is ORCA/M's count attribute of a label: 1 if defined,
             * else 0 (p. 343).  The assembler answers it in an ORCA file;
             * otherwise count comma-separated items as before. */
            int64_t cv = 0;
            if (ctx->symbol_lookup &&
                ctx->symbol_lookup(ctx->symbol_lookup_data, right_str, &cv))
                count = cv;
            else
                count = macro_preproc_count(pp);
        }
        snprintf(right_eval, sizeof(right_eval), "%lld", (long long)count);
    }

    /* Trim trailing whitespace from both operands before string compare.
     * MPW convention: fixed-width string vars (like &SysSeg padded to
     * 10 chars) are compared against padded literals ('Loader    ').
     * But extract_cond_token on the left side stops at the first space,
     * capturing just 'Loader'. Normalize by trimming both sides. */
    {
        size_t l = strlen(left_eval);
        while (l > 0 && (left_eval[l-1] == ' ' || left_eval[l-1] == '\t')) {
            left_eval[--l] = '\0';
        }
        l = strlen(right_eval);
        while (l > 0 && (right_eval[l-1] == ' ' || right_eval[l-1] == '\t')) {
            right_eval[--l] = '\0';
        }
    }

    /* GSOS61-35.  Skipping the opening '(' makes `("#"="#").AND.(S:LONGA)`
     * look like a finished `"#" = "#"` comparison.  The `.AND.` was never
     * evaluated, so the PEA path was taken whenever the operand began with
     * '#', including under LONGA OFF.  A comparison that leaves text behind
     * is not the whole condition. */
    {
        const char *tail = p;
        while (*tail == ' ' || *tail == '\t' || *tail == ')') tail++;
        if (*tail != '\0') {
            int64_t v = 0;
            (void)macro_preproc_eval_expr(ctx, condition, &v);
            return v != 0;
        }
    }

    /* If both operands are integer literals, compare NUMERICALLY.  String
     * comparison gives wrong relational results once the values cross a
     * digit-count boundary: &count >= 10 with count=9 does strcmp("9","10")
     * which is > 0, so the >= wrongly succeeds. */
    {
        char *le = NULL, *re = NULL;
        long long lv = strtoll(left_eval, &le, 10);
        long long rv = strtoll(right_eval, &re, 10);
        bool both_num = (left_eval[0] != '\0' && le && *le == '\0' &&
                         right_eval[0] != '\0' && re && *re == '\0');
        if (both_num) {
            if (strcmp(op, "=")  == 0) return lv == rv;
            if (strcmp(op, "<>") == 0) return lv != rv;
            if (strcmp(op, "<")  == 0) return lv <  rv;
            if (strcmp(op, ">")  == 0) return lv >  rv;
            if (strcmp(op, "<=") == 0) return lv <= rv;
            if (strcmp(op, ">=") == 0) return lv >= rv;
            return false;
        }
    }

    /* Perform string comparison (non-numeric operands) */
    int cmp = strcmp(left_eval, right_eval);

    if (strcmp(op, "=") == 0) return cmp == 0;
    if (strcmp(op, "<>") == 0) return cmp != 0;
    if (strcmp(op, "<") == 0) return cmp < 0;
    if (strcmp(op, ">") == 0) return cmp > 0;
    if (strcmp(op, "<=") == 0) return cmp <= 0;
    if (strcmp(op, ">=") == 0) return cmp >= 0;

    return false;
}

/*===========================================================================
 * Variable Substitution
 *===========================================================================*/

/* A character value does not carry source delimiters. When reserializing it
 * inside a quoted operand, double that operand's delimiter so an embedded quote
 * remains data. MPW raw-token substitution is intentionally unchanged. */
static bool append_character_value(char **cursor, char *end, const char *value,
                                   size_t len, char quote, bool escape) {
    size_t needed = len;
    if (escape && quote)
        for (size_t i = 0; i < len; i++) needed += value[i] == quote;
    if (needed > (size_t)(end - *cursor)) return false;
    for (size_t i = 0; i < len; i++) {
        *(*cursor)++ = value[i];
        if (escape && quote && value[i] == quote) *(*cursor)++ = quote;
    }
    return true;
}

/* The IDX-th (1-based) comma-separated element of the list in BUF, in place.  Outer
 * parentheses are peeled; nested parentheses and quoted strings are opaque.  An index past
 * the end leaves BUF empty.  Shared by ORCA `&var(N)` and MPW `&var[N]` (a bracket with no
 * colon is a list element, `[a:b]` a substring -- BasicLib.macros `&parms[&i]`). */
static void list_element(char *buf, int64_t idx) {
    char *s = buf;
    char *e = buf + strlen(buf);
    while (s < e && (*s == ' ' || *s == '\t')) s++;
    while (e > s && (e[-1] == ' ' || e[-1] == '\t')) e--;
    if (s < e && *s == '(' && e[-1] == ')') { s++; e--; }

    int found = 0;
    char *elem_start = s;
    char *elem_end = e;
    int n = 1;
    int paren = 0;
    char quote = 0;
    for (char *cursor = s; cursor < e; cursor++) {
        if (quote) {
            if (*cursor == quote) quote = 0;
        } else if (*cursor == '\'' || *cursor == '"') {
            quote = *cursor;
        } else if (*cursor == '(') {
            paren++;
        } else if (*cursor == ')') {
            if (paren > 0) paren--;
        } else if (*cursor == ',' && paren == 0) {
            if (n == idx) {
                elem_end = cursor;
                found = 1;
                break;
            }
            n++;
            elem_start = cursor + 1;
        }
    }
    if (!found && n == idx && s < e) {
        elem_end = e;
        found = 1;
    }
    if (found) {
        while (elem_start < elem_end && (*elem_start == ' ' || *elem_start == '\t')) elem_start++;
        while (elem_end > elem_start && (elem_end[-1] == ' ' || elem_end[-1] == '\t')) elem_end--;
        memmove(buf, elem_start, (size_t)(elem_end - elem_start));
        buf[elem_end - elem_start] = '\0';
    } else {
        buf[0] = '\0';
    }
}


/* Ledger ASM-250.  The VALUE of an argument that is one quoted literal: the
 * text between its delimiters, each doubled delimiter standing for one
 * (in place).  Anything else is returned as it is. */
static const char *mp_literal_value(char *s) {
    size_t n = s ? strlen(s) : 0;
    if (n < 2 || (s[0] != '\'' && s[0] != '"') || s[n - 1] != s[0]) return s;
    char q = s[0];
    for (size_t i = 1; i + 1 < n; i++) {          /* one literal, not 'a'+'b' */
        if (s[i] == q) {
            if (i + 2 < n && s[i + 1] == q) { i++; continue; }
            return s;
        }
    }
    size_t o = 0;
    for (size_t i = 1; i + 1 < n; i++) {
        if (s[i] == q && i + 2 < n && s[i + 1] == q) i++;
        s[o++] = s[i];
    }
    s[o] = '\0';
    return s;
}

/* Ledger ASM-250.  The symbol-table function, if any, at the top level of a
 * SETC operand: outside quotes and outside every parenthesis, so not the
 * argument of a string function such as &INTTOSTR. */
static const char *mp_toplevel_symfn(const char *s) {
    static const char *const fns[] = { "NEWSYMTBL", "ENTERSYM", "FINDSYM", "DELSYMTBL", NULL };
    char q = 0;
    int depth = 0;
    for (const char *p = s; p && *p; p++) {
        if (q) { if (*p == q) q = 0; continue; }
        if (*p == '\'' || *p == '"') { q = *p; continue; }
        if (*p == '(') { depth++; continue; }
        if (*p == ')') { if (depth) depth--; continue; }
        if (*p != '&' || depth) continue;
        for (int i = 0; fns[i]; i++) {
            size_t n = strlen(fns[i]);
            if (strncasecmp(p + 1, fns[i], n) == 0 &&
                !(isalnum((unsigned char)p[1 + n]) || p[1 + n] == '_'))
                return fns[i];
        }
    }
    return NULL;
}

bool macro_preproc_setc_operand(macro_preproc_ctx_t *ctx, const char *var_name,
                                const char *p) {
    if (!ctx || !var_name || !p) return false;
    /* MPW 3.0 p. 157: a str-expr is quoted strings, string parameters, string
     * SET variables and string functions; "string functions may be combined
     * with other string and integer functions".  p. 145 lists the symbol-table
     * functions as SETA functions.  So `&s SETC &FINDSYM(...)` is not a string
     * expression; `&s SETC &INTTOSTR(&FINDSYM(...))` is. */
    const char *fn = mp_toplevel_symfn(p);
    if (fn) {
        set_preproc_error(ctx, "SETC: &%s is an integer (SETA) function and cannot "
                          "be a string expression by itself; write &INTTOSTR(&%s(...)) "
                          "(MPW 3.0 pp. 145, 157; ledger ASM-250)", fn, fn);
        return false;
    }
    /* Substitute variables and evaluate functions like &SubStr */
    char *resolved = macro_preproc_substitute_vars(ctx, p);
    char *value = resolved ? resolved : (char*)p;
    /* Strip trailing comments: ORCA macro bodies often
     * carry a column-aligned comment separated by a tab
     * or 2+ spaces followed by prose text.  Without
     * stripping, the comment becomes part of the value
     * and contaminates later &var references. */
    size_t vlen = strlen(value);
    int vquote = 0;
    int vparen = 0;
    for (size_t j = 0; j < vlen; j++) {
        char cc = value[j];
        if (vquote) {
            if (cc == vquote) vquote = 0;
            continue;
        }
        if (cc == '\'' || cc == '"') { vquote = cc; continue; }
        if (cc == '(') { vparen++; continue; }
        if (cc == ')' && vparen > 0) { vparen--; continue; }
        if (vparen > 0) continue;
        if (cc == '\t') {
            vlen = j;
            break;
        }
        if (cc == ' ' && j + 1 < vlen && value[j+1] == ' ') {
            size_t k = j;
            while (k < vlen && value[k] == ' ') k++;
            if (k < vlen && (isalpha((unsigned char)value[k]) ||
                              value[k] == '{' || value[k] == '}')) {
                vlen = j;
                break;
            }
        }
    }
    while (vlen > 0 && (value[vlen-1] == ' ' ||
                         value[vlen-1] == '\t')) vlen--;
    char stripped[1024];
    size_t copy = vlen < sizeof(stripped) - 1 ? vlen : sizeof(stripped) - 1;
    memcpy(stripped, value, copy);
    stripped[copy] = '\0';
    /* Ledger ASM-28.  A CHARACTER value does not carry its
     * delimiters: ORCA's `&val SETC '0'` stores the one
     * character `0`, and `DCB.B &n,&val` then fills with the
     * NUMBER 0.  Storing `'0'` verbatim made the operand a
     * character literal, so GS/OS `FillTo`'s default fill
     * came out $30 instead of $00 -- a plausible-looking
     * block of ASCII zeros where Apple has nulls.  &CONCAT
     * already strips its arguments' quotes; SETC did not.
     *
     * Ledger ASM-177.  That applies to an operand written as
     * a literal or a variable (a parameter substitutes as
     * text, so `&w SETC &Value` with &Value = 'x' is the
     * literal 'x').  A function call's result is a value:
     * `&r SETC &CONCAT('''','b''')` stores the three
     * characters 'b', so its quotes stay. */
    bool func_call = false;
    if (p[0] == '&') {
        const char *q = p + 1;
        while (isalnum((unsigned char)*q) || *q == '_') q++;
        func_call = q > p + 1 && *q == '(';
    }
    size_t slen = strlen(stripped);
    if (!func_call && slen >= 2 &&
        (stripped[0] == '\'' || stripped[0] == '"') &&
        stripped[slen - 1] == stripped[0]) {
        memmove(stripped, stripped + 1, slen - 2);
        stripped[slen - 2] = '\0';
    }
    macro_preproc_setc(ctx, var_name, stripped);
    free(resolved);
    return true;
}

char* macro_preproc_substitute_vars(macro_preproc_ctx_t *ctx, const char *line) {
    if (!line) return NULL;
    if (!ctx) return strdup_safe(line);

    char result[2048];
    char *r = result;
    char *end = result + sizeof(result) - 1;
    const char *p = line;
    char source_quote = 0;

    while (*p && r < end) {
        /* ORCA prefix operators: C: L: S: applied to &var or 'str' */
        if ((*p == 'C' || *p == 'c' || *p == 'L' || *p == 'l' ||
             *p == 'S' || *p == 's') && p[1] == ':') {
            /* Only treat as operator if we're at a word boundary — a preceding
             * alphanum means this is part of a larger identifier, not a prefix. */
            bool at_boundary = (p == line) || !isalnum((unsigned char)p[-1]);
            /* Also require the next char after : to look like an operand
             * (& for a var, ' or " for a string literal). */
            char opchar = (char)tolower((unsigned char)*p);
            const char *after = p + 2;
            while (*after == ' ' || *after == '\t') after++;
            bool op_operand = (*after == '&' || *after == '\'' || *after == '"');
            /* GSOS61-35.  S:LONGA is a bare setting name.  & and quotes are
             * not the only operands this operator takes. */
            bool setting_name = (!op_operand && opchar == 's' &&
                                 isalpha((unsigned char)*after));
            /* A quoted S:LONGA is the seven characters, not the live width.
             * L: and C: inside a DC quote, and an unquoted 1+S:LONGI=2, still
             * read the operator.  Rewriting the bare quoted name turned
             * DC.B 'S:LONGA' into a single digit (ASM-MACRO-STATUS). */
            bool quoted_setting = source_quote && opchar == 's' && setting_name;
            if (at_boundary && (op_operand || setting_name) && !quoted_setting) {
                p += 2;
                while (*p == ' ' || *p == '\t') p++;

                /* Capture the operand's resolved text */
                char operand[512] = "";
                if (*p == '&') {
                    p++;
                    char name[64];
                    size_t i = 0;
                    while (*p && mp_var_char(*p) && i < 63) {
                        name[i++] = *p++;
                    }
                    name[i] = '\0';
                    /* Use resolved value of the variable */
                    macro_local_var_t *var = find_var(ctx, name);
                    if (var) {
                        switch (var->type) {
                            case MACRO_VAR_ARITHMETIC:
                                snprintf(operand, sizeof(operand), "%lld",
                                         (long long)var->num_value);
                                break;
                            case MACRO_VAR_CHARACTER:
                                if (var->str_value && strlen(var->str_value) >= sizeof(operand)) {
                                    set_preproc_error(ctx, "Macro character value exceeds 511 bytes");
                                    return NULL;
                                }
                                safe_strcpy(operand, var->str_value ? var->str_value : "",
                                            sizeof(operand));
                                break;
                            case MACRO_VAR_BOOLEAN:
                                operand[0] = var->bool_value ? '1' : '0';
                                operand[1] = '\0';
                                break;
                        }
                    }
                } else if (*p == '\'' || *p == '"') {
                    char q = *p++;
                    size_t i = 0;
                    while (*p && *p != q && i < sizeof(operand) - 1) {
                        operand[i++] = *p++;
                    }
                    operand[i] = '\0';
                    if (*p == q) p++;
                } else if (setting_name) {
                    size_t i = 0;
                    while (*p && (isalnum((unsigned char)*p) || *p == '_') &&
                           i < sizeof(operand) - 1) {
                        operand[i++] = *p++;
                    }
                    operand[i] = '\0';
                }

                /* Compute the numeric result */
                long value = 0;
                if (opchar == 'c') {
                    /* Count elements */
                    value = macro_preproc_count(operand);
                } else if (opchar == 'l') {
                    /* Length of string */
                    value = macro_preproc_length(operand);
                } else { /* s: setting */
                    /* The assembler callback answers S:LONGA / S:LONGI from
                     * the width in force at the expansion.  With no callback
                     * (a standalone preprocessor) LONGA and LONGI stay the
                     * IIgs default, on. */
                    long from_cpu = -1;
                    if (ctx->symbol_lookup && operand[0]) {
                        char key[520];   /* EXT-07: never look up a cut key */
                        snprintf(key, sizeof(key), "S:%s", operand);
                        int64_t got = 0;
                        if (ctx->symbol_lookup(ctx->symbol_lookup_data, key, &got))
                            from_cpu = (long)got;
                    }
                    if (from_cpu >= 0) {
                        value = from_cpu ? 1 : 0;
                    } else if (strcasecmp(operand, "LONGA") == 0 ||
                               strcasecmp(operand, "LONGI") == 0) {
                        value = 1;
                    } else {
                        value = 0;
                    }
                }
                char buf[16];
                int len = snprintf(buf, sizeof(buf), "%ld", value);
                if (r + len < end) {
                    memcpy(r, buf, len);
                    r += len;
                }
                continue;
            }
        }

        if (*p == '&') {
            const char *start = p;
            p++;  /* Skip & */

            /* Extract variable name */
            char name[64];
            size_t i = 0;
            while (*p && mp_var_char(*p) && i < 63) {
                name[i++] = *p++;
            }
            name[i] = '\0';

            if (i == 0) {
                /* Just an & by itself */
                if (r < end) *r++ = '&';
                continue;
            }

            /* &SYSCNT and &SYSNDX share the expansion id. */
            if (strcasecmp(name, "SYSCNT") == 0 || strcasecmp(name, "SYSNDX") == 0) {
                char buf[16];
                snprintf(buf, sizeof(buf), "%u", ctx->syscnt);
                size_t len = strlen(buf);
                if (r + len < end) {
                    memcpy(r, buf, len);
                    r += len;
                }
                if (*p == '.' && expr_get_orca_ops()) p++;   /* ASM-211 */
                continue;
            }

            /* Ledger ASM-145.  &TYPE(name): MPW's symbol-kind query; 'UNDEFINED'
             * for a name with no definition yet.  &GETENV(name): the shell
             * variable's value, '' when unset.  AppleShare Equates.aii:
             * `if &trim(&type('AFPnew')) = 'UNDEFINED' then AFPnew equ 1`. */
            if ((strcasecmp(name, "TYPE") == 0 || strcasecmp(name, "GETENV") == 0) &&
                *p == '(') {
                bool is_type = strcasecmp(name, "TYPE") == 0;
                p++;
                char arg[256];
                size_t ai = 0;
                int depth = 1;
                while (*p && ai < sizeof(arg) - 1) {
                    if (*p == '(') depth++;
                    else if (*p == ')' && --depth == 0) break;
                    arg[ai++] = *p++;
                }
                arg[ai] = '\0';
                if (*p == ')') p++;
                char *res = macro_preproc_substitute_vars(ctx, arg);
                const char *s = res ? res : arg;
                while (*s == ' ' || *s == '\t' || *s == '\'' || *s == '"') s++;
                char nm[128];
                size_t ni = 0;
                while (*s && *s != '\'' && *s != '"' && ni < sizeof(nm) - 1) nm[ni++] = *s++;
                while (ni && (nm[ni - 1] == ' ' || nm[ni - 1] == '\t')) ni--;
                nm[ni] = '\0';
                free(res);
                const char *value = "";
                if (is_type) {
                    static const char *const kinds[] = { "UNDEFINED", "EQU", "SET",
                                                         "CODE", "DATA", "EXTERN" };
                    int64_t got = 0;
                    char key[160];
                    snprintf(key, sizeof(key), "T:%s", nm);
                    if (!(nm[0] && ctx->symbol_lookup &&
                          ctx->symbol_lookup(ctx->symbol_lookup_data, key, &got)) ||
                        got < 0 || got > 5)
                        got = 0;
                    value = kinds[got];
                } else {
                    const char *ev = nm[0] ? getenv(nm) : NULL;
                    value = ev ? ev : "";
                }
                size_t len = strlen(value);
                if (r + len < end) {
                    memcpy(r, value, len);
                    r += len;
                }
                continue;
            }

            /* Ledger ASM-248/249.  MPW's symbol-table functions (MPW 3.0
             * Assembler Reference pp. 154-157, 171): &NEWSYMTBL, &ENTERSYM,
             * &FINDSYM, &DELSYMTBL, on the Assembler's own tables (&SYSGLOBAL,
             * &SYSLOCAL) and on up to four tables of the macro's own.  Apple's
             * AIIGSIncludes guard their error equates with
             * `IF &FINDSYM(&SYSGLOBAL,'EOFENCOUNTERED')=0 AND ... THEN`
             * (E16.GSOS:61).  Where the manual does not fix the answer the call
             * is refused with an error, never answered (mp_symfn). */
            if (strcasecmp(name, "NEWSYMTBL") == 0 ||
                ((strcasecmp(name, "FINDSYM") == 0 || strcasecmp(name, "ENTERSYM") == 0 ||
                  strcasecmp(name, "DELSYMTBL") == 0) && *p == '(')) {
                char out[64];
                const char *after = mp_symfn(ctx, name, p, out, sizeof(out));
                if (!after) {
                    /* Refused: the error is set; leave the call as written. */
                    const char *q = p;
                    if (*q == '(') {
                        int depth = 0;
                        bool in_q = false;
                        for (; *q; q++) {
                            if (*q == '\'') in_q = !in_q;
                            if (in_q) continue;
                            if (*q == '(') depth++;
                            else if (*q == ')' && --depth == 0) { q++; break; }
                        }
                    }
                    size_t len = (size_t)(q - start);
                    if (r + len < end) {
                        memcpy(r, start, len);
                        r += len;
                    }
                    p = q;
                    continue;
                }
                p = after;
                size_t len = strlen(out);
                if (r + len < end) {
                    memcpy(r, out, len);
                    r += len;
                }
                continue;
            }
            /* p. 171: &SYSLOCAL and &SYSGLOBAL "are used only as parameters for
             * the &ENTERSYM and &FINDSYM functions"; their numbers are not
             * given.  &SYSVALUE and &SYSFLAGS hold what the last &FINDSYM
             * found; when it found nothing (p. 156 says they are set only on
             * success, p. 171 "every time") or the value is not stated (an EQU
             * of a relocatable expression), they are refused. */
            if (strcasecmp(name, "SYSGLOBAL") == 0 || strcasecmp(name, "SYSLOCAL") == 0) {
                set_preproc_error(ctx, "&%s may be used only as the table parameter of "
                                  "&FINDSYM or &ENTERSYM (MPW 3.0 Assembler Reference "
                                  "p. 171; ledger ASM-249)", name);
                if (r + i + 1 < end) {
                    memcpy(r, start, i + 1);
                    r += i + 1;
                }
                continue;
            }
            if ((strcasecmp(name, "SYSVALUE") == 0 && !ctx->sys_value_valid) ||
                (strcasecmp(name, "SYSFLAGS") == 0 && !ctx->sys_flags_valid)) {
                set_preproc_error(ctx, "&%s is not determined here: no &FINDSYM has found "
                                  "a symbol, or the symbol's value is relocatable "
                                  "(MPW 3.0 pp. 156, 171; ledger ASM-249, inference_only)",
                                  name);
                if (r + i + 1 < end) {
                    memcpy(r, start, i + 1);
                    r += i + 1;
                }
                continue;
            }

            /* Check for &SETTING('xxx') - return assembly setting value */
            if (strcasecmp(name, "SETTING") == 0 && *p == '(') {
                p++;  /* Skip ( */
                /* Extract setting name - skip quotes */
                while (*p == '\'' || *p == '"' || *p == ' ') p++;
                char setting_name[64];
                size_t si = 0;
                while (*p && *p != ')' && *p != '\'' && *p != '"' && si < 63) {
                    setting_name[si++] = *p++;
                }
                setting_name[si] = '\0';
                /* Skip to closing paren */
                while (*p && *p != ')') p++;
                if (*p == ')') p++;

                /* Ledger ASM-106.  The setting in force where the macro
                 * expands, from the assembler callback (as S:LONGA reads it,
                 * GSOS61-35).  Apple's MPW M16.Util `str` saves &SETTING
                 * ('STRING') and restores it with `STRING &sset`; a constant
                 * 'OFF' left PASCAL on.  With no callback (a standalone
                 * preprocessor) LONGA/LONGI read ON and STRING reads ASIS. */
                const char *value = "OFF";  /* Default */
                bool is_string = strcasecmp(setting_name, "STRING") == 0;
                bool is_width = strcasecmp(setting_name, "LONGA") == 0 ||
                                strcasecmp(setting_name, "LONGI") == 0;
                /* Ledger ASM-174.  MSB read the constant OFF, so Firmware.macros
                 * .aii's DCI (`&msbset SETC &SETTING('MSB')` ... `MSB &msbset`)
                 * left MSB OFF under MSB ON, and the Monitor's next string lost
                 * its high bits.  No callback: OFF, MPW's default. */
                bool is_msb = strcasecmp(setting_name, "MSB") == 0;
                if (is_msb) {
                    int64_t got = 0;
                    if (!(ctx->symbol_lookup &&
                          ctx->symbol_lookup(ctx->symbol_lookup_data, "S:MSB", &got)))
                        got = 0;
                    value = got ? "ON" : "OFF";
                }
                if (is_string || is_width) {
                    int64_t got = -1;
                    char key[80];
                    snprintf(key, sizeof(key), "S:%s", setting_name);
                    if (!(ctx->symbol_lookup &&
                          ctx->symbol_lookup(ctx->symbol_lookup_data, key, &got)))
                        got = -1;
                    if (is_width) {
                        value = (got == 0) ? "OFF" : "ON";
                    } else {
                        static const char *const modes[] = { "ASIS", "PASCAL", "C", "GS" };
                        value = (got >= 0 && got <= 3) ? modes[got] : "ASIS";
                    }
                }
                size_t len = strlen(value);
                if (r + len < end) {
                    memcpy(r, value, len);
                    r += len;
                }
                continue;
            }

            /* Check for &LEN(arg) - return length of argument */
            if (strcasecmp(name, "LEN") == 0 && *p == '(') {
                p++;  /* Skip ( */
                /* Extract argument - could be &var or 'string' or "string" */
                char arg[256];
                size_t ai = 0;
                int paren_depth = 1;
                while (*p && paren_depth > 0 && ai < 255) {
                    if (*p == '(') paren_depth++;
                    else if (*p == ')') {
                        paren_depth--;
                        if (paren_depth == 0) break;
                    }
                    arg[ai++] = *p++;
                }
                arg[ai] = '\0';
                if (*p == ')') p++;  /* Skip closing ) */

                size_t arg_len = 0;

                /* Ledger A2.  `&LEN(&v)` with a bare variable is the length of
                 * the VALUE v holds.  It used to substitute v and measure the
                 * result as if the argument had been written there, so a value
                 * that begins with a quote was taken for a quoted literal and
                 * measured inside its delimiters.  A macro parameter holds the
                 * text of its actual argument, delimiters included, so
                 * `DCI 'Hello'` measured 5 where Apple's macro (Firmware.macros
                 * .aii: `&string[&slen-1:2]`, `&LEN(&string)-2 ;must allow for
                 * string delimiters`) needs 7 -- its substring bounds then cut
                 * the string in the wrong places and Monitor failed with an
                 * unterminated string.  A quoted LITERAL has no value but its
                 * characters (`dcb.b 31-&len('CONSOLE'),' '`), and an ORCA
                 * parameter already holds the decoded characters; both are
                 * unchanged. */
                bool bare = false;
                {
                    const char *a = arg;
                    while (*a == ' ' || *a == '\t') a++;
                    if (*a == '&') {
                        const char *n = a + 1;
                        size_t k = 0;
                        while (mp_var_char(n[k])) k++;
                        const char *e = n + k;
                        while (*e == ' ' || *e == '\t') e++;
                        if (k > 0 && k < 64 && *e == '\0') {
                            char vname[64];
                            memcpy(vname, n, k);
                            vname[k] = '\0';
                            macro_local_var_t *var = find_var(ctx, vname);
                            if (var) {
                                bare = true;
                                switch (var->type) {
                                    case MACRO_VAR_ARITHMETIC: {
                                        char nb[32];
                                        arg_len = (size_t)snprintf(nb, sizeof(nb), "%lld",
                                                                   (long long)var->num_value);
                                        break;
                                    }
                                    case MACRO_VAR_CHARACTER:
                                        arg_len = var->str_value ? strlen(var->str_value) : 0;
                                        break;
                                    case MACRO_VAR_BOOLEAN:
                                        arg_len = 1;
                                        break;
                                }
                            }
                        }
                    }
                }

                /* Anything else: resolve the argument as written (recursively
                 * substituting what has &), then measure what it denotes. */
                char *resolved = bare ? NULL : macro_preproc_substitute_vars(ctx, arg);
                if (resolved) {
                    /* If result is a quoted string, measure inside quotes */
                    char *rs = resolved;
                    while (*rs == ' ' || *rs == '	') rs++;  /* Skip whitespace */
                    if (*rs == '\'' || *rs == '\"') {
                        char quote = *rs++;
                        while (*rs && *rs != quote) {
                            arg_len++;
                            rs++;
                        }
                    } else {
                        arg_len = strlen(resolved);
                    }
                    free(resolved);
                }

                char buf[16];
                snprintf(buf, sizeof(buf), "%zu", arg_len);
                size_t len = strlen(buf);
                if (r + len < end) {
                    memcpy(r, buf, len);
                    r += len;
                }
                continue;
            }

            /* Check for &CONCAT(arg1,arg2,...) - concatenate strings */
            if (strcasecmp(name, "CONCAT") == 0 && *p == '(') {
                p++;  /* Skip ( */
                char concat_result[1024];
                concat_result[0] = '\0';
                size_t concat_len = 0;

                while (*p && concat_len < sizeof(concat_result) - 1) {
                    /* Extract next argument */
                    char arg[256];
                    size_t ai = 0;
                    /* Ledger ASM-38.  This scanner tracked PARENTHESES but not
                     * QUOTES, so a quoted separator was cut in half at its own
                     * comma.  GS/OS builds every byte of every pixel map with
                     *     &bytes setc &concat(&bytes,',$',&substr(&hexStr,1,2))
                     * and the `',$'` split into the arguments `'` and `$'`, so
                     * the accumulated string came out `$FF'$'FF'$'FF...` instead
                     * of `$FF,$FF,$FF...`.  dc.b then took the first byte and
                     * stopped: a fourteen-byte icon row emitted as ONE byte,
                     * with rc 0 and no diagnostic, and every address after it
                     * displaced.  Track the quote state exactly as the paren
                     * depth is tracked; the surrounding-quote strip below is
                     * unchanged, so an argument that really is a quoted literal
                     * still contributes its contents. */
                    char inq = 0;
                    int paren_depth = 1;
                    while (*p && ai < 255) {
                        if (inq) {
                            if (*p == inq) inq = 0;
                            arg[ai++] = *p++;
                        } else if (*p == '\'' || *p == '"') {
                            inq = *p;
                            arg[ai++] = *p++;
                        } else if (*p == '(') {
                            paren_depth++;
                            arg[ai++] = *p++;
                        } else if (*p == ')') {
                            paren_depth--;
                            if (paren_depth == 0) break;
                            arg[ai++] = *p++;
                        } else if (*p == ',' && paren_depth == 1) {
                            break;  /* Argument separator */
                        } else {
                            arg[ai++] = *p++;
                        }
                    }
                    arg[ai] = '\0';

                    /* Resolve and concatenate.  Ledger ASM-173: blanks before an
                     * argument belong to the TEXT (`&CONCAT('a', 'b')`) and are
                     * skipped here, before substitution.  They used to be skipped
                     * in the VALUE, so Firmware.macros.aii's DCI, whose last-
                     * character argument `&string[&slen-1:2]` is ` '` for
                     * `DCI 'Maximum Speed '`, lost the space: `DC.B ''` wrote
                     * nothing where ROM 3 has $A0. */
                    char *argp = arg;
                    while (*argp == ' ' || *argp == '\t') argp++;
                    char *resolved = macro_preproc_substitute_vars(ctx, argp);
                    if (resolved) {
                        /* A quoted literal contributes its VALUE: the text
                         * between the delimiters, with each doubled delimiter
                         * standing for one.  Four quotes is the one-character
                         * string "'" -- the idiom Apple's DCI uses to close the
                         * quote its substring cut off.  It contributed two
                         * quotes, so the rebuilt literal never balanced. */
                        char *rs = resolved;
                        size_t rs_len = strlen(rs);
                        if (rs_len >= 2 && (rs[0] == '\'' || rs[0] == '"')) {
                            char quote = rs[0];
                            if (rs[rs_len - 1] == quote) {
                                size_t out_n = 0;
                                for (size_t qi = 1; qi + 1 < rs_len; qi++) {
                                    if (rs[qi] == quote && qi + 2 < rs_len &&
                                        rs[qi + 1] == quote) qi++;   /* doubled: one */
                                    rs[1 + out_n++] = rs[qi];
                                }
                                rs++;           /* skip the opening quote */
                                rs_len = out_n;
                            }
                        }
                        /* Append to result */
                        size_t copy_len = rs_len;
                        if (concat_len + copy_len >= sizeof(concat_result)) {
                            copy_len = sizeof(concat_result) - concat_len - 1;
                        }
                        memcpy(concat_result + concat_len, rs, copy_len);
                        concat_len += copy_len;
                        concat_result[concat_len] = '\0';
                        free(resolved);
                    }

                    /* Check for more arguments */
                    if (*p == ',') {
                        p++;  /* Skip comma, continue loop */
                    } else {
                        break;  /* End of arguments */
                    }
                }
                if (*p == ')') p++;  /* Skip closing ) */

                /* Output concatenated result */
                if (r + concat_len < end) {
                    memcpy(r, concat_result, concat_len);
                    r += concat_len;
                }
                continue;
            }

            /* Check for &I2S(num) or &STR(num) - integer to string */
            /* Ledger ASM-28: &EVAL(expr) is &I2S(expr) under another name --
             * substitute variables into the argument, evaluate it as an
             * expression, and render the result as digits.  It was simply
             * absent, so `&PCadrs SETA &EVAL(&expr)` produced nothing. */
            if ((strcasecmp(name, "I2S") == 0 || strcasecmp(name, "STR") == 0 ||
                 strcasecmp(name, "INTTOSTR") == 0 ||          /* ASM-250: p. 160 */
                 strcasecmp(name, "EVAL") == 0) && *p == '(') {
                p++;  /* Skip ( */
                /* Extract argument */
                char arg[256];
                size_t ai = 0;
                int paren_depth = 1;
                while (*p && paren_depth > 0 && ai < 255) {
                    if (*p == '(') paren_depth++;
                    else if (*p == ')') {
                        paren_depth--;
                        if (paren_depth == 0) break;
                    }
                    arg[ai++] = *p++;
                }
                arg[ai] = '\0';
                if (*p == ')') p++;  /* Skip closing ) */

                /* Resolve the argument */
                char *resolved = macro_preproc_substitute_vars(ctx, arg);
                int64_t num_value = 0;
                /* Ledger ASM-28.  ORCA's &I2S takes THREE arguments --
                 * &I2S(value, length, radix) -- and this evaluated the
                 * whole comma-separated text as one expression, so it
                 * silently rendered the value in DECIMAL and ignored the
                 * field width.  `&CONCAT('$',&TRIM(&I2S(&EQUSECTPC,6,1)))`
                 * then built `$14749549` from $E10F6D: the decimal digits
                 * re-read as hex.  A wrong address, silently, from source
                 * that assembles clean.  radix 1 is hex (that is what the
                 * '$' in front of it is for); a positive length is
                 * right-justified in spaces, a negative one zero-filled
                 * (ASM-142).
                 * &EVAL keeps its single-expression reading. */
                int64_t i2s_len = 0, i2s_radix = 0;
                bool i2s_have_len = false;
                if (resolved) {
                    if (strcasecmp(name, "EVAL") != 0) {
                        /* Split on top-level commas. */
                        char *seg[3] = { resolved, NULL, NULL };
                        int nseg = 1, depth = 0;
                        for (char *q = resolved; *q && nseg < 3; q++) {
                            if (*q == '(') depth++;
                            else if (*q == ')') depth--;
                            else if (*q == ',' && depth == 0) {
                                *q = '\0';
                                seg[nseg++] = q + 1;
                            }
                        }
                        const char *rp = seg[0];
                        num_value = eval_expr_internal(ctx, &rp);
                        if (nseg > 1 && seg[1] && *seg[1]) {
                            const char *lp = seg[1];
                            i2s_len = eval_expr_internal(ctx, &lp);
                            i2s_have_len = true;
                        }
                        if (nseg > 2 && seg[2] && *seg[2]) {
                            const char *xp = seg[2];
                            i2s_radix = eval_expr_internal(ctx, &xp);
                        }
                    } else {
                        const char *rp = resolved;
                        num_value = eval_expr_internal(ctx, &rp);
                    }
                    free(resolved);
                }

                char buf[64];
                {
                    char digits[48];
                    if (i2s_radix == 1) {
                        snprintf(digits, sizeof(digits), "%llX",
                                 (unsigned long long)(uint64_t)num_value);
                    } else {
                        snprintf(digits, sizeof(digits), "%lld", (long long)num_value);
                    }
                    size_t dlen = strlen(digits);
                    long width = (long)(i2s_len < 0 ? -i2s_len : i2s_len);
                    if (!i2s_have_len || (size_t)width <= dlen ||
                        (size_t)width >= sizeof(buf)) {
                        memcpy(buf, digits, dlen + 1);
                    } else if (i2s_len < 0) {
                        /* Ledger ASM-142: a negative width is a minimum digit
                         * count filled with leading zeros.  GQuit.Macros.src
                         * `&i2s(&minor,-2)` is "02" in Apple's START.GS.OS
                         * ("4.02"); ASM-28 left-justified it in spaces. */
                        size_t pad = (size_t)width - dlen;
                        bool neg = digits[0] == '-';
                        size_t o = 0;
                        if (neg) buf[o++] = '-';
                        memset(buf + o, '0', pad);
                        memcpy(buf + o + pad, digits + (neg ? 1 : 0), dlen - (neg ? 1 : 0) + 1);
                    } else {
                        size_t pad = (size_t)width - dlen;
                        memset(buf, ' ', pad);
                        memcpy(buf + pad, digits, dlen + 1);
                    }
                }
                size_t len = strlen(buf);
                if (r + len < end) {
                    memcpy(r, buf, len);
                    r += len;
                }
                continue;
            }

            /* Check for &CHR(num) - integer to character */
            if (strcasecmp(name, "CHR") == 0 && *p == '(') {
                p++;  /* Skip ( */
                /* Extract argument */
                char arg[256];
                size_t ai = 0;
                int paren_depth = 1;
                while (*p && paren_depth > 0 && ai < 255) {
                    if (*p == '(') paren_depth++;
                    else if (*p == ')') {
                        paren_depth--;
                        if (paren_depth == 0) break;
                    }
                    arg[ai++] = *p++;
                }
                arg[ai] = '\0';
                if (*p == ')') p++;  /* Skip closing ) */

                /* Resolve the argument */
                char *resolved = macro_preproc_substitute_vars(ctx, arg);
                int64_t num_value = 0;
                if (resolved) {
                    const char *rp = resolved;
                    num_value = eval_expr_internal(ctx, &rp);
                    free(resolved);
                }

                /* Output single character */
                if (r < end && num_value >= 0 && num_value <= 255) {
                    *r++ = (char)num_value;
                }
                continue;
            }

            /* &DEFAULT(value,fallback): `value` unless it is empty, then `fallback`.
             *
             * Blocker register A2.  Derived from usage, not from a manual (none of the available MPW
             * Assembler documents list it): the four users (DialogMgr special.macros twice,
             * LineEdit lineeditproc.asm, Patch3 DialogMgr.pch) all write
             *     &SL setc &DEFAULT(&SizeLocals,'0')
             * inside a macro whose second parameter is optional, and call it both ways (`link 10,SizeLocals`
             * and `tlink 2`).  Unknown, the function left `&DEFAULT(SizeLocals,'0')` as text, which the
             * assembler then took for an external symbol: `sbc #&SL` and `input equ &SL+3` were wrong.
             * Both arguments are resolved first; a quoted result is unquoted like &CONCAT's arguments. */
            if (strcasecmp(name, "DEFAULT") == 0 && *p == '(') {
                p++;  /* Skip ( */
                char args[2][256];
                size_t alen[2] = {0, 0};
                int which = 0, depth = 1;
                char inq = 0;
                args[0][0] = args[1][0] = '\0';
                while (*p) {
                    if (inq) {
                        if (*p == inq) inq = 0;
                    } else if (*p == '\'' || *p == '"') {
                        inq = *p;
                    } else if (*p == '(') {
                        depth++;
                    } else if (*p == ')') {
                        if (--depth == 0) break;
                    } else if (*p == ',' && depth == 1 && which == 0) {
                        which = 1; p++;
                        continue;
                    }
                    if (alen[which] < 255) args[which][alen[which]++] = *p;
                    p++;
                }
                args[0][alen[0]] = args[1][alen[1]] = '\0';
                if (*p == ')') p++;
                char *res[2];
                for (int k = 0; k < 2; k++) res[k] = macro_preproc_substitute_vars(ctx, args[k]);
                const char *v = res[0] ? res[0] : args[0];
                while (*v == ' ' || *v == '\t') v++;
                if (*v == '\0') v = res[1] ? res[1] : args[1];
                size_t vl = strlen(v);
                while (vl && (v[vl - 1] == ' ' || v[vl - 1] == '\t')) vl--;
                if (vl >= 2 && (v[0] == '\'' || v[0] == '"') && v[vl - 1] == v[0]) { v++; vl -= 2; }
                for (size_t k = 0; k < vl && r < end; k++) *r++ = v[k];
                free(res[0]);
                free(res[1]);
                continue;
            }

            /* Check for &UC(str) - uppercase string */
            if ((strcasecmp(name, "UC") == 0 ||
                 strcasecmp(name, "UPCASE") == 0) && *p == '(') {   /* ASM-250: p. 164 */
                p++;  /* Skip ( */
                char arg[256];
                size_t ai = 0;
                int paren_depth = 1;
                while (*p && paren_depth > 0 && ai < 255) {
                    if (*p == '(') paren_depth++;
                    else if (*p == ')') {
                        paren_depth--;
                        if (paren_depth == 0) break;
                    }
                    arg[ai++] = *p++;
                }
                arg[ai] = '\0';
                if (*p == ')') p++;

                /* Resolve the argument and uppercase it.  Ledger ASM-250: a quoted
                 * literal is a str-expr whose VALUE is the text between its
                 * delimiters (p. 157), as &CONCAT's arguments already are;
                 * `&UC('ab')` returned 'AB' with its quotes. */
                char *resolved = macro_preproc_substitute_vars(ctx, arg);
                const char *src = mp_literal_value(resolved ? resolved : arg);
                while (*src && r < end) {
                    *r++ = (char)toupper((unsigned char)*src++);
                }
                if (resolved) free(resolved);
                continue;
            }

            /* Check for &LC(str) - lowercase string */
            if ((strcasecmp(name, "LC") == 0 ||
                 strcasecmp(name, "LOWCASE") == 0) && *p == '(') {  /* ASM-250: p. 161 */
                p++;  /* Skip ( */
                char arg[256];
                size_t ai = 0;
                int paren_depth = 1;
                while (*p && paren_depth > 0 && ai < 255) {
                    if (*p == '(') paren_depth++;
                    else if (*p == ')') {
                        paren_depth--;
                        if (paren_depth == 0) break;
                    }
                    arg[ai++] = *p++;
                }
                arg[ai] = '\0';
                if (*p == ')') p++;

                /* Resolve the argument and lowercase it.  Ledger ASM-250: a quoted
                 * literal is a str-expr whose VALUE is the text between its
                 * delimiters (p. 157), as &CONCAT's arguments already are;
                 * `&UC('ab')` returned 'AB' with its quotes. */
                char *resolved = macro_preproc_substitute_vars(ctx, arg);
                const char *src = mp_literal_value(resolved ? resolved : arg);
                while (*src && r < end) {
                    *r++ = (char)tolower((unsigned char)*src++);
                }
                if (resolved) free(resolved);
                continue;
            }

            /* Check for &TRIM(str) - trim whitespace */
            if (strcasecmp(name, "TRIM") == 0 && *p == '(') {
                p++;  /* Skip ( */
                char arg[256];
                size_t ai = 0;
                int paren_depth = 1;
                while (*p && paren_depth > 0 && ai < 255) {
                    if (*p == '(') paren_depth++;
                    else if (*p == ')') {
                        paren_depth--;
                        if (paren_depth == 0) break;
                    }
                    arg[ai++] = *p++;
                }
                arg[ai] = '\0';
                if (*p == ')') p++;

                /* Resolve the argument */
                char *resolved = macro_preproc_substitute_vars(ctx, arg);
                const char *src = resolved ? resolved : arg;

                /* Skip leading whitespace */
                while (*src && isspace((unsigned char)*src)) src++;

                /* Find end, excluding trailing whitespace */
                const char *src_end = src + strlen(src);
                while (src_end > src && isspace((unsigned char)src_end[-1])) src_end--;

                /* Copy trimmed content */
                while (src < src_end && r < end) {
                    *r++ = *src++;
                }
                if (resolved) free(resolved);
                continue;
            }

            /* Check for &SUBSTR(str,start,len) or &SubStr - extract substring */
            if (strcasecmp(name, "SUBSTR") == 0 && *p == '(') {
                p++;  /* Skip ( */
                /* Extract three arguments: string, start, length */
                char args[3][256];
                int arg_num = 0;

                while (*p && arg_num < 3) {
                    size_t ai = 0;
                    int paren_depth = 1;
                    char quote_char = 0;

                    while (*p && ai < 255) {
                        if (quote_char) {
                            if (*p == quote_char) quote_char = 0;
                            args[arg_num][ai++] = *p++;
                        } else if (*p == '\'' || *p == '"') {
                            quote_char = *p;
                            args[arg_num][ai++] = *p++;
                        } else if (*p == '(') {
                            paren_depth++;
                            args[arg_num][ai++] = *p++;
                        } else if (*p == ')') {
                            paren_depth--;
                            if (paren_depth == 0) break;
                            args[arg_num][ai++] = *p++;
                        } else if (*p == ',' && paren_depth == 1) {
                            break;
                        } else {
                            args[arg_num][ai++] = *p++;
                        }
                    }
                    args[arg_num][ai] = '\0';
                    arg_num++;

                    if (*p == ',') p++;
                    else break;
                }
                if (*p == ')') p++;  /* Skip closing ) */

                /* Resolve the string argument */
                char *str_resolved = macro_preproc_substitute_vars(ctx, args[0]);

                /* Get start and length */
                int64_t start_pos = 1;  /* 1-based indexing */
                int64_t sub_len = -1;   /* -1 means to end of string */

                if (arg_num >= 2) {
                    char *start_resolved = macro_preproc_substitute_vars(ctx, args[1]);
                    if (start_resolved) {
                        const char *sp = start_resolved;
                        start_pos = eval_expr_internal(ctx, &sp);
                        free(start_resolved);
                    }
                }
                if (arg_num >= 3) {
                    char *len_resolved = macro_preproc_substitute_vars(ctx, args[2]);
                    if (len_resolved) {
                        const char *lp = len_resolved;
                        sub_len = eval_expr_internal(ctx, &lp);
                        free(len_resolved);
                    }
                }

                if (str_resolved) {
                    /* Strip surrounding quotes if present */
                    char *str = str_resolved;
                    while (*str == ' ' || *str == '\t') str++;
                    size_t str_len = strlen(str);
                    if (str_len >= 2 && (str[0] == '\'' || str[0] == '"')) {
                        char quote = str[0];
                        if (str[str_len - 1] == quote) {
                            str++;
                            str_len -= 2;
                        }
                    }

                    /* Convert to 0-based index */
                    if (start_pos < 1) start_pos = 1;
                    size_t start_idx = (size_t)(start_pos - 1);

                    if (start_idx < str_len) {
                        size_t avail = str_len - start_idx;
                        size_t copy_len = (sub_len < 0 || (size_t)sub_len > avail) ? avail : (size_t)sub_len;

                        if (r + copy_len < end) {
                            memcpy(r, str + start_idx, copy_len);
                            r += copy_len;
                        }
                    }
                    free(str_resolved);
                }
                continue;
            }


            /* Check for &S2I(string) or &s2i - convert string to integer */
            if ((strcasecmp(name, "S2I") == 0 ||
                 strcasecmp(name, "STRTOINT") == 0) && *p == '(') {  /* ASM-250: p. 154 */
                p++;  /* Skip ( */
                /* Extract argument */
                char s2i_arg[256];
                size_t s2i_ai = 0;
                int s2i_paren = 1;
                char s2i_qc = 0;

                while (*p && s2i_paren > 0 && s2i_ai < 255) {
                    if (s2i_qc) {
                        if (*p == s2i_qc) s2i_qc = 0;
                        s2i_arg[s2i_ai++] = *p++;
                    } else if (*p == '\'' || *p == '"') {
                        s2i_qc = *p;
                        s2i_arg[s2i_ai++] = *p++;
                    } else if (*p == '(') {
                        s2i_paren++;
                        s2i_arg[s2i_ai++] = *p++;
                    } else if (*p == ')') {
                        s2i_paren--;
                        if (s2i_paren == 0) break;
                        s2i_arg[s2i_ai++] = *p++;
                    } else {
                        s2i_arg[s2i_ai++] = *p++;
                    }
                }
                s2i_arg[s2i_ai] = '\0';
                if (*p == ')') p++;  /* Skip closing ) */

                /* Resolve the argument */
                char *s2i_resolved = macro_preproc_substitute_vars(ctx, s2i_arg);
                int64_t s2i_value = 0;

                if (s2i_resolved) {
                    /* Skip whitespace and quotes */
                    char *s2i_rs = s2i_resolved;
                    while (*s2i_rs == ' ' || *s2i_rs == '\t') s2i_rs++;
                    if (*s2i_rs == '\'' || *s2i_rs == '"') {
                        char s2i_q = *s2i_rs++;
                        /* Parse integer from inside quotes */
                        char s2i_num[64];
                        size_t s2i_ni = 0;
                        while (*s2i_rs && *s2i_rs != s2i_q && s2i_ni < 63) {
                            s2i_num[s2i_ni++] = *s2i_rs++;
                        }
                        s2i_num[s2i_ni] = '\0';
                        /* Parse as integer */
                        const char *s2i_np = s2i_num;
                        s2i_value = eval_expr_internal(ctx, &s2i_np);
                    } else {
                        /* Parse directly as expression */
                        const char *s2i_np = s2i_rs;
                        s2i_value = eval_expr_internal(ctx, &s2i_np);
                    }
                    free(s2i_resolved);
                }

                /* Output integer as string */
                char s2i_buf[32];
                snprintf(s2i_buf, sizeof(s2i_buf), "%lld", (long long)s2i_value);
                size_t s2i_len = strlen(s2i_buf);
                if (r + s2i_len < end) {
                    memcpy(r, s2i_buf, s2i_len);
                    r += s2i_len;
                }
                continue;
            }

            /* Check for &NBR(list) - return number of items in comma-separated list */
            if (strcasecmp(name, "NBR") == 0 && *p == '(') {
                p++;  /* Skip ( */
                /* Extract argument */
                char nbr_arg[512];
                size_t nbr_ai = 0;
                int nbr_paren = 1;
                char nbr_qc = 0;

                while (*p && nbr_paren > 0 && nbr_ai < 511) {
                    if (nbr_qc) {
                        if (*p == nbr_qc) nbr_qc = 0;
                        nbr_arg[nbr_ai++] = *p++;
                    } else if (*p == '\'' || *p == '"') {
                        nbr_qc = *p;
                        nbr_arg[nbr_ai++] = *p++;
                    } else if (*p == '(') {
                        nbr_paren++;
                        nbr_arg[nbr_ai++] = *p++;
                    } else if (*p == ')') {
                        nbr_paren--;
                        if (nbr_paren == 0) break;
                        nbr_arg[nbr_ai++] = *p++;
                    } else {
                        nbr_arg[nbr_ai++] = *p++;
                    }
                }
                nbr_arg[nbr_ai] = '\0';
                if (*p == ')') p++;  /* Skip closing ) */

                /* Resolve the argument (substitute variables) */
                char *nbr_resolved = macro_preproc_substitute_vars(ctx, nbr_arg);
                int nbr_count = 0;

                if (nbr_resolved) {
                    /* Count comma-separated items */
                    char *nbr_s = nbr_resolved;
                    /* Skip leading whitespace */
                    while (*nbr_s == ' ' || *nbr_s == '\t') nbr_s++;
                    
                    /* A list that is ONE parenthesised group, `(4:from,2:len,4:to)`, is a
                     * sublist: count the items inside it, as `&parms[i]` already indexes
                     * inside it.  `((a,b),c)` is not one group (the first closes early):
                     * two items; `()` has none (ORCA `subroutine`, blocker register A6). */
                    size_t nbr_total = strlen(nbr_s);
                    while (nbr_total > 0 && (nbr_s[nbr_total-1] == ' ' || nbr_s[nbr_total-1] == '\t')) nbr_total--;
                    if (*nbr_s == '(' && nbr_total >= 2 && nbr_s[nbr_total-1] == ')') {
                        int depth = 0;
                        char q = 0;
                        size_t k = 0;
                        for (; k < nbr_total; k++) {
                            char c = nbr_s[k];
                            if (q) { if (c == q) q = 0; continue; }
                            if (c == '\'' || c == '"') q = c;
                            else if (c == '(') depth++;
                            else if (c == ')' && --depth == 0) break;
                        }
                        if (k == nbr_total - 1) {          /* the first '(' closes at the very end */
                            nbr_s[nbr_total-1] = '\0';
                            nbr_s++;
                            while (*nbr_s == ' ' || *nbr_s == '\t') nbr_s++;
                        }
                    }
                    if (*nbr_s) {
                        /* Non-empty string has at least 1 item */
                        nbr_count = 1;
                        nbr_qc = 0;
                        nbr_paren = 0;
                        while (*nbr_s) {
                            if (nbr_qc) {
                                if (*nbr_s == nbr_qc) nbr_qc = 0;
                            } else if (*nbr_s == '\'' || *nbr_s == '"') {
                                nbr_qc = *nbr_s;
                            } else if (*nbr_s == '(') {
                                nbr_paren++;
                            } else if (*nbr_s == ')') {
                                nbr_paren--;
                            } else if (*nbr_s == ',' && nbr_paren == 0) {
                                nbr_count++;
                            }
                            nbr_s++;
                        }
                    }
                    free(nbr_resolved);
                }

                /* Output count as string */
                char nbr_buf[16];
                snprintf(nbr_buf, sizeof(nbr_buf), "%d", nbr_count);
                size_t nbr_len = strlen(nbr_buf);
                if (r + nbr_len < end) {
                    memcpy(r, nbr_buf, nbr_len);
                    r += nbr_len;
                }
                continue;
            }
            /* Look up variable */
            macro_local_var_t *var = find_var(ctx, name);
            if (var) {
                char buf[512];
                switch (var->type) {
                    case MACRO_VAR_ARITHMETIC:
                        snprintf(buf, sizeof(buf), "%lld", (long long)var->num_value);
                        break;
                    case MACRO_VAR_CHARACTER:
                        if (var->str_value && strlen(var->str_value) >= sizeof(buf)) {
                            set_preproc_error(ctx, "Macro character value exceeds 511 bytes");
                            return NULL;
                        }
                        safe_strcpy(buf, var->str_value ? var->str_value : "", sizeof(buf));
                        break;
                    case MACRO_VAR_BOOLEAN:
                        buf[0] = var->bool_value ? '1' : '0';
                        buf[1] = '\0';
                        break;
                }

                /* ORCA subscript: &var(N) returns the Nth comma-separated
                 * element of a parenthesized list.  If var's value is
                 * "(2:a,4:b)" then &var(1) = "2:a" and &var(2) = "4:b".
                 * The outer parens are peeled before subscripting. */
                if (*p == '(') {
                    p++;
                    /* Parse the subscript index expression */
                    char idx_buf[32];
                    size_t ibi = 0;
                    int pdepth = 1;
                    while (*p && pdepth > 0 && ibi < 31) {
                        if (*p == '(') pdepth++;
                        else if (*p == ')') {
                            pdepth--;
                            if (pdepth == 0) break;
                        }
                        idx_buf[ibi++] = *p++;
                    }
                    idx_buf[ibi] = '\0';
                    if (*p == ')') p++;

                    const char *ip = idx_buf;
                    int64_t idx = eval_expr_internal(ctx, &ip);
                    if (idx < 1) idx = 1;

                    list_element(buf, idx);
                }

                /* Check for substring syntax [start:end] */
                if (*p == '[') {
                    /* `&v[expr]` with no colon inside the brackets is a LIST element; only
                     * `&v[a:b]` is a substring. */
                    const char *q = p + 1;
                    int bd = 0;
                    bool has_colon = false;
                    for (; *q && !(*q == ']' && bd == 0); q++) {
                        if (*q == '[' || *q == '(') bd++;
                        else if (*q == ']' || *q == ')') bd--;
                        else if (*q == ':' && bd == 0) has_colon = true;
                    }
                    if (*q == ']' && !has_colon) {
                        char idx_buf[32];
                        size_t ibi = 0;
                        for (p++; p < q && ibi < 31; p++) idx_buf[ibi++] = *p;
                        idx_buf[ibi] = '\0';
                        p = q + 1;
                        const char *ip = idx_buf;
                        int64_t idx = eval_expr_internal(ctx, &ip);
                        list_element(buf, idx);
                        size_t len = strlen(buf);
                        if (!append_character_value(&r, end, buf, len, source_quote,
                            ctx->orca_character_values && var->type == MACRO_VAR_CHARACTER))
                            goto interpolation_overflow;
                        continue;
                    }
                }
                if (*p == '[') {
                    p++;  /* Skip [ */
                    /* Parse start index */
                    char start_buf[32];
                    size_t si = 0;
                    while (*p && *p != ':' && *p != ']' && si < 31) {
                        start_buf[si++] = *p++;
                    }
                    start_buf[si] = '\0';

                    int64_t start_pos = 1;
                    int64_t end_pos = -1;  /* -1 means to end */

                    if (si > 0) {
                        const char *sp = start_buf;
                        start_pos = eval_expr_internal(ctx, &sp);
                    }

                    if (*p == ':') {
                        p++;  /* Skip : */
                        char end_buf[32];
                        size_t ei = 0;
                        while (*p && *p != ']' && ei < 31) {
                            end_buf[ei++] = *p++;
                        }
                        end_buf[ei] = '\0';
                        if (ei > 0) {
                            const char *ep = end_buf;
                            end_pos = eval_expr_internal(ctx, &ep);
                        }
                    }
                    if (*p == ']') p++;  /* Skip ] */

                    /* Extract substring (1-based indexing) */
                    size_t buf_len = strlen(buf);
                    if (start_pos < 1) start_pos = 1;
                    size_t start_idx = (size_t)(start_pos - 1);

                    if (start_idx < buf_len) {
                        size_t copy_len;
                        /* `&v[start:length]`: `length` characters from the
                         * 1-based `start` (omitted = to the end).  The second
                         * number was read as an inclusive END position, which
                         * gives the same answer for `[1:1]` and `[2:255]` -- the
                         * only forms the corpus macros use besides DCI -- and the
                         * wrong one for Apple's DCI: `&string[&slen-1:2]` is the
                         * last TWO characters (`o'` of `'Hello'`), but as an end
                         * position 2 lies before the start 6 and the piece was
                         * empty. */
                        if (end_pos < 0) {
                            copy_len = buf_len - start_idx;
                        } else {
                            copy_len = (size_t)end_pos;
                            if (copy_len > buf_len - start_idx) copy_len = buf_len - start_idx;
                        }

                        if (!append_character_value(&r, end, buf + start_idx, copy_len,
                            source_quote, ctx->orca_character_values &&
                            var->type == MACRO_VAR_CHARACTER)) goto interpolation_overflow;
                    }
                } else {
                    /* No substring, copy entire value */
                    size_t len = strlen(buf);
                    if (!append_character_value(&r, end, buf, len, source_quote,
                        ctx->orca_character_values && var->type == MACRO_VAR_CHARACTER))
                        goto interpolation_overflow;
                }
                /* Ledger ASM-211.  ORCA/M: "The period itself does not appear in
                 * the final line.  It can be used after any symbolic parameter"
                 * (Assembler Reference p. 341); 2.1.0 Forml.asm EV1 eats one
                 * period after the name and its subscript.  Kept, Asm.mac DOP's
                 * `DC &CNT.C' '` became `DC 5.C' '`. */
                if (*p == '.' && expr_get_orca_ops()) p++;
            } else {
                /* Ledger ASM-28.  `SETA` / `SETC` / `LCLA` are handled by the
                 * ASSEMBLER (dir_symbol.c DIR_SETA -> dir_define_symbol), which
                 * stores them in the symbol table; the `&`-functions here read
                 * the PREPROCESSOR's own variable table.  Two namespaces, no
                 * bridge -- so in
                 *
                 *     &PCadrs  SETA  *-Rel~Org+Bnk~Org
                 *     &Here    SETC  &I2S(&PCAdrs)
                 *
                 * the first line set an assembler symbol and the second read an
                 * unset preprocessor variable, giving 0.  That is why FillTo
                 * emitted nothing and why five directive names are pinned.
                 *
                 * On a miss, ask the symbol-lookup callback -- the same one that
                 * already resolves bare identifiers in macro IF conditions, wired
                 * to the live symbol table.  Falls back to preserving the text
                 * when there is no callback or no such symbol, which is what an
                 * unresolved `&name` did before. */
                bool bridged = false;
                if (ctx->symbol_lookup && name[0]) {
                    int64_t sym_val = 0;
                    if (ctx->symbol_lookup(ctx->symbol_lookup_data, name, &sym_val)) {
                        char nbuf[32];
                        int nlen = snprintf(nbuf, sizeof(nbuf), "%lld",
                                            (long long)sym_val);
                        if (nlen > 0 && r + (size_t)nlen < end) {
                            memcpy(r, nbuf, (size_t)nlen);
                            r += nlen;
                            bridged = true;
                        }
                    }
                }
                if (!bridged) {
                    /* Unknown variable - preserve original text */
                    size_t len = p - start;
                    if (r + len < end) {
                        memcpy(r, start, len);
                        r += len;
                    }
                }
            }
        } else {
            if (source_quote) {
                if (*p == source_quote) source_quote = 0;
            } else if (*p == '\'' || *p == '"') {
                source_quote = *p;
            }
            *r++ = *p++;
        }
    }
    if (*p) goto interpolation_overflow;
    *r = '\0';

    return strdup_safe(result);

interpolation_overflow:
    set_preproc_error(ctx, "Macro interpolation exceeds 2047 source bytes");
    return NULL;
}

/*===========================================================================
 * System Variables
 *===========================================================================*/

uint32_t macro_preproc_get_syscnt(macro_preproc_ctx_t *ctx) {
    if (!ctx) return 0;
    return ctx->syscnt++;
}

/* Ledger ASM-237. */
void macro_preproc_set_orca_builtins(macro_preproc_ctx_t *ctx, bool on) {
    if (!ctx) return;
    ctx->orca_builtins = on;
    macro_preproc_set_sysdate(ctx);
}

/* Ledger ASM-237.  Asm65816 2.1.0 Forml.asm SYMBL. */
bool macro_preproc_var_text(macro_preproc_ctx_t *ctx, const char *name, char *out, size_t out_size) {
    if (!out || out_size == 0) return false;
    out[0] = '\0';
    macro_local_var_t *v = find_var(ctx, name);
    if (!v) return false;
    switch (v->type) {
        case MACRO_VAR_ARITHMETIC:
            snprintf(out, out_size, "%lld", (long long)v->num_value);
            break;
        case MACRO_VAR_BOOLEAN:
            snprintf(out, out_size, "%d", v->bool_value ? 1 : 0);
            break;
        case MACRO_VAR_CHARACTER:
            snprintf(out, out_size, "%s", v->str_value ? v->str_value : "");
            break;
    }
    return true;
}
