/**
 * @file resolve.c
 * @brief R-RESOLVE implementation — see resolve.h.
 *
 * OBSERVER-ONLY guarantee: nothing here mutates the symtab, fires the cref
 * callback, or records a trampoline ref. resolve_symbol_instance() is a read-only
 * mirror of the live ladders; resolve_trace() only reads + logs + counts. So with
 * ROSETTA_RESOLVE_TRACE unset (the default) this file is inert on the emit path
 * and the byte-identity floor + boot golden 8F4CD9894D71D06F are unchanged.
 */
#include "resolve.h"
#include "asm_charclass.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "symscope.h"            /* symscope_make_key, symscope_class_t */
#include "lib65816_symbols.h"    /* symtab_get_value */

/*===========================================================================
 * Canonical resolver (Pillar-2 seed)
 *===========================================================================*/

static inline bool is_alpha_init(char c) {
    return asm_is_letter(c);
}

/* Build the scope key for (name, cls, scope_id) and read its value. Read-only. */
static bool key_value(const expr_context_t *ctx, const char *name,
                      symscope_class_t cls, uint32_t scope_id,
                      char *out_key, size_t out_key_sz, uint32_t *out_val) {
    const char *k = symscope_make_key((symscope_t *)ctx->symscope, name, cls,
                                      (uint16_t)ctx->segment, scope_id,
                                      out_key, out_key_sz);
    /* GLOBAL returns `name` itself (not written into out_key); normalize so the
     * caller always has the key string it queried. */
    if (k != out_key) {
        snprintf(out_key, out_key_sz, "%s", k);
    }
    return symtab_get_value(ctx->symbols, out_key, out_val);
}

static bool try_rung(const expr_context_t *ctx, const char *name,
                     symscope_class_t cls, uint32_t scope_id, resolve_rung_t rung,
                     resolve_result_t *out) {
    char key[160];
    uint32_t v;
    if (key_value(ctx, name, cls, scope_id, key, sizeof(key), &v)) {
        out->found = true;
        out->value = v;
        out->rung = rung;
        snprintf(out->key, sizeof(out->key), "%s", key);
        return true;
    }
    return false;
}

bool resolve_symbol_instance(const expr_context_t *ctx, const char *name,
                             resolve_ladder_t ladder, resolve_result_t *out) {
    out->found = false;
    out->value = 0;
    out->rung = RESOLVE_RUNG_NONE;
    out->key[0] = '\0';
    if (!ctx || !ctx->symbols || !name || !name[0]) return false;

    const char c = name[0];
    const int seg = (int)ctx->segment;

    switch (ladder) {
    case RESOLVE_LADDER_FULL:
        /* Mirror the value-eval ladder (expressions.c ~834-936). */
        if (seg > 0) {
            if (c == '@' &&
                try_rung(ctx, name, SYMSCOPE_OUTER, ctx->outer_label_id,
                         RESOLVE_RUNG_ATLOCAL_OUTER, out)) return true;
            if (ctx->local_proc_scope && (c == '_' || c == '.') &&
                try_rung(ctx, name, SYMSCOPE_OUTER,
                         c == '.' ? ctx->outer_label_id : ctx->proc_scope_id,
                         RESOLVE_RUNG_LOCALPROC_OUTER, out)) return true;
            if ((c == '.' || c == '@' || c == '_') &&
                try_rung(ctx, name, SYMSCOPE_SEG, 0,
                         RESOLVE_RUNG_DOTAT_SEG, out)) return true;
            if (ctx->proc_local_ref && is_alpha_init(c) &&
                try_rung(ctx, name, SYMSCOPE_OUTER, ctx->proc_scope_id,
                         RESOLVE_RUNG_PROCREF_OUTER, out)) return true;
            if (is_alpha_init(c) &&
                try_rung(ctx, name, SYMSCOPE_SEG, 0,
                         RESOLVE_RUNG_ALPHA_SEG, out)) return true;
        }
        break;

    case RESOLVE_LADDER_HELPER:
        /* Mirror expr_lookup_reloc (~1348): one SEG rung for .@_ + alpha, then global. */
        if (seg > 0 && (c == '.' || c == '@' || c == '_' || is_alpha_init(c))) {
            if (try_rung(ctx, name, SYMSCOPE_SEG, 0,
                         (c == '.' || c == '@' || c == '_')
                             ? RESOLVE_RUNG_DOTAT_SEG : RESOLVE_RUNG_ALPHA_SEG,
                         out)) return true;
        }
        break;

    case RESOLVE_LADDER_RELOC:
        /* Mirror the reloc/segment-base path (~1587-1637). NOTE: no dedicated
         * .@_ -> SEG rung; @ / . only reach SEG via the combined rung below. */
        if (seg > 0) {
            if (c == '@' &&
                try_rung(ctx, name, SYMSCOPE_OUTER, ctx->outer_label_id,
                         RESOLVE_RUNG_ATLOCAL_OUTER, out)) return true;
            if (ctx->proc_local_ref && is_alpha_init(c) &&
                try_rung(ctx, name, SYMSCOPE_OUTER, ctx->proc_scope_id,
                         RESOLVE_RUNG_PROCREF_OUTER, out)) return true;
            if (ctx->local_proc_scope && (c == '_' || c == '.') &&
                try_rung(ctx, name, SYMSCOPE_OUTER,
                         c == '.' ? ctx->outer_label_id : ctx->proc_scope_id,
                         RESOLVE_RUNG_LOCALPROC_OUTER, out)) return true;
            if ((c == '.' || c == '@' || c == '_' || is_alpha_init(c)) &&
                try_rung(ctx, name, SYMSCOPE_SEG, 0,
                         (c == '.' || c == '@' || c == '_')
                             ? RESOLVE_RUNG_DOTAT_SEG : RESOLVE_RUNG_ALPHA_SEG,
                         out)) return true;
        }
        break;
    }

    /* Every ladder ends at the unscoped global. */
    if (try_rung(ctx, name, SYMSCOPE_GLOBAL, 0, RESOLVE_RUNG_GLOBAL, out))
        return true;
    return false;
}

/*===========================================================================
 * Phase-0 divergence instrument
 *===========================================================================*/

static const char *RUNG_NAME[] = {
    "none", "@out", "_out", ".seg", "aout", "aseg", "glob"
};

static int    g_rt_enabled = -1;     /* -1 = uncached */
static bool   g_rt_atexit_registered = false;
static unsigned g_rt_total          = 0;
static unsigned g_rt_ambiguous      = 0;  /* >=2 distinct defined candidate values */
static unsigned g_rt_helper_disagree= 0;  /* full & helper both found, values differ */
static unsigned g_rt_helper_miss    = 0;  /* full found, helper undefined (base-loss risk) */
static unsigned g_rt_reloc_disagree = 0;  /* full & reloc both found, values differ */
static unsigned g_rt_reloc_miss     = 0;  /* full found, reloc undefined */
static unsigned g_rt_logged         = 0;
#define RT_LOG_CAP 4000                   /* cap log lines; tallies stay exact */

bool resolve_trace_enabled(void) {
    if (g_rt_enabled < 0) {
        const char *v = getenv("ROSETTA_RESOLVE_TRACE");
        g_rt_enabled = (v && v[0] && strcmp(v, "0") != 0) ? 1 : 0;
    }
    return g_rt_enabled != 0;
}

/* Trace sink: ROSETTA_RESOLVE_TRACE_FILE (append) if set, else stderr. A build
 * that spawns one asmiigs per object (build_kernel.ps1 swallows child stderr)
 * aggregates every invocation's events + summary into the one file. */
static FILE *rt_out(void) {
    static FILE *f = NULL;
    static int tried = 0;
    if (!tried) {
        tried = 1;
        const char *p = getenv("ROSETTA_RESOLVE_TRACE_FILE");
        if (p && p[0]) f = fopen(p, "a");
    }
    return f ? f : stderr;
}

void resolve_trace_dump(void) {
    if (!resolve_trace_enabled()) return;
    FILE *out = rt_out();
    fprintf(out,
        "[RTRACE-SUMMARY] total=%u ambiguous=%u "
        "helper_disagree=%u helper_miss=%u "
        "reloc_disagree=%u reloc_miss=%u (logged=%u%s)\n",
        g_rt_total, g_rt_ambiguous,
        g_rt_helper_disagree, g_rt_helper_miss,
        g_rt_reloc_disagree, g_rt_reloc_miss,
        g_rt_logged, (g_rt_logged >= RT_LOG_CAP) ? ",capped" : "");
    fflush(out);
}

/* Count distinct values among the defined entries of a small vector. */
static int distinct_defined(const bool *found, const uint32_t *val, int n) {
    int distinct = 0;
    for (int i = 0; i < n; i++) {
        if (!found[i]) continue;
        bool seen = false;
        for (int j = 0; j < i; j++)
            if (found[j] && val[j] == val[i]) { seen = true; break; }
        if (!seen) distinct++;
    }
    return distinct;
}

void resolve_trace(const expr_context_t *ctx, const char *name, int site_id) {
    if (!resolve_trace_enabled()) return;
    if (!ctx || !ctx->symbols || !name || !name[0]) return;

    if (!g_rt_atexit_registered) {
        g_rt_atexit_registered = true;
        atexit(resolve_trace_dump);
    }
    g_rt_total++;

    /* Three ladder answers. */
    resolve_result_t rFull, rHelp, rReloc;
    resolve_symbol_instance(ctx, name, RESOLVE_LADDER_FULL, &rFull);
    resolve_symbol_instance(ctx, name, RESOLVE_LADDER_HELPER, &rHelp);
    resolve_symbol_instance(ctx, name, RESOLVE_LADDER_RELOC, &rReloc);

    /* Raw candidate-key vector (flag-agnostic): the four keys any ladder can pick. */
    char kbuf[160];
    bool     f[4];
    uint32_t v[4] = {0,0,0,0};
    f[0] = key_value(ctx, name, SYMSCOPE_OUTER, ctx->outer_label_id, kbuf, sizeof kbuf, &v[0]);
    f[1] = key_value(ctx, name, SYMSCOPE_OUTER, ctx->proc_scope_id,  kbuf, sizeof kbuf, &v[1]);
    f[2] = key_value(ctx, name, SYMSCOPE_SEG,   0,                   kbuf, sizeof kbuf, &v[2]);
    f[3] = key_value(ctx, name, SYMSCOPE_GLOBAL,0,                   kbuf, sizeof kbuf, &v[3]);
    bool ambiguous = distinct_defined(f, v, 4) >= 2;

    bool helper_disagree = rFull.found && rHelp.found  && rFull.value != rHelp.value;
    bool helper_miss     = rFull.found && !rHelp.found;
    bool reloc_disagree  = rFull.found && rReloc.found && rFull.value != rReloc.value;
    bool reloc_miss      = rFull.found && !rReloc.found;

    if (ambiguous)        g_rt_ambiguous++;
    if (helper_disagree)  g_rt_helper_disagree++;
    if (helper_miss)      g_rt_helper_miss++;
    if (reloc_disagree)   g_rt_reloc_disagree++;
    if (reloc_miss)       g_rt_reloc_miss++;

    if ((ambiguous || helper_disagree || helper_miss || reloc_disagree || reloc_miss)
        && g_rt_logged < RT_LOG_CAP) {
        g_rt_logged++;
        fprintf(rt_out(),
            "[RTRACE] site=%d '%s' seg=%u o=%u p=%u | full=%s:%s reloc=%s:%s | "
            "Oo=%s Op=%s S=%s G=%s |%s%s%s%s%s\n",
            site_id, name, (unsigned)ctx->segment,
            (unsigned)ctx->outer_label_id, (unsigned)ctx->proc_scope_id,
            RUNG_NAME[rFull.rung],  rFull.found  ? "def" : "und",
            RUNG_NAME[rReloc.rung], rReloc.found ? "def" : "und",
            f[0] ? "def" : "-", f[1] ? "def" : "-",
            f[2] ? "def" : "-", f[3] ? "def" : "-",
            ambiguous       ? " AMBIG"        : "",
            helper_disagree ? " HELP-DISAGREE": "",
            helper_miss     ? " HELP-MISS"    : "",
            reloc_disagree  ? " RELOC-DISAGREE":"",
            reloc_miss      ? " RELOC-MISS"   : "");
    }
}
