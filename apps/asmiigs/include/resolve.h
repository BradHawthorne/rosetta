/**
 * @file resolve.h
 * @brief R-RESOLVE — the single symbol-resolution chokepoint + its Phase-0
 *        divergence instrument (ADR-0010 Pillars 1+2).
 *
 * ADR-0010 observes that symbol RESOLUTION (which reused/scoped instance a name
 * binds to) is currently implemented as ~4 SCATTERED per-construct ladders in
 * expressions.c that DISAGREE:
 *   - the value-eval ladder      (~834-936): the RICHEST — @-OUTER, _-OUTER[proc],
 *                                  .@_-SEG, alpha-OUTER[proc], alpha-SEG, global
 *   - expr_lookup_reloc helper   (~1348):    SEG -> global ONLY (no @-local / proc)
 *   - the reloc/segment-base path (~1587):    @-OUTER, alpha-OUTER[proc],
 *                                  _-OUTER[proc], SEG, global (NO .@_-SEG rung)
 *   - the defined() check        (~472):      @-OUTER, .@_-SEG, global (no proc)
 * A name that binds a scoped instance on the rich ladder but falls through to the
 * GLOBAL on an impoverished one = the base-loss / reused-label bug family (#53).
 *
 * This module provides:
 *  (Pillar 2 seed) resolve_symbol_instance() — ONE canonical, READ-ONLY walk of a
 *    named ladder shape; the drop-in every site will call once the refactor lands.
 *  (Pillar 1 de-risk) resolve_trace() — a default-OFF instrument that, from
 *    (name, ctx) alone, computes all three ladder answers + the raw candidate-key
 *    vector and TALLIES how often the ladders disagree on LIVE tuples. It NEVER
 *    changes what the caller resolves (pure observer) so the byte-identity floor
 *    and boot golden 8F4CD9894D71D06F are untouched (gated on env ROSETTA_RESOLVE_TRACE).
 */
#ifndef ASMIIGS_RESOLVE_H
#define ASMIIGS_RESOLVE_H

#include <stdbool.h>
#include <stdint.h>

#include "expression.h"   /* expr_context_t */

#ifdef __cplusplus
extern "C" {
#endif

/* Which rung bound the name — ordered as the value-eval ladder walks them. */
typedef enum {
    RESOLVE_RUNG_NONE = 0,        /* undefined at every rung */
    RESOLVE_RUNG_ATLOCAL_OUTER,   /* '@'name  -> OUTER(outer_label_id) */
    RESOLVE_RUNG_LOCALPROC_OUTER, /* '_'name  -> OUTER(proc_scope_id) [local_proc_scope] */
    RESOLVE_RUNG_DOTAT_SEG,       /* .@_ name -> SEG */
    RESOLVE_RUNG_PROCREF_OUTER,   /* alpha    -> OUTER(proc_scope_id) [proc_local_ref] */
    RESOLVE_RUNG_ALPHA_SEG,       /* alpha    -> SEG */
    RESOLVE_RUNG_GLOBAL           /* name verbatim (unscoped) */
} resolve_rung_t;

/* The ladder SHAPE — the scattered sites are impoverished subsets of the rich
 * value-eval ladder; naming them lets the instrument compare site-vs-site. */
typedef enum {
    RESOLVE_LADDER_FULL = 0,  /* value-eval ladder (expressions.c ~834-936) */
    RESOLVE_LADDER_HELPER,    /* expr_lookup_reloc (~1348): SEG -> global only */
    RESOLVE_LADDER_RELOC      /* reloc/segment-base path (~1587-1637) */
} resolve_ladder_t;

typedef struct {
    bool           found;
    uint32_t       value;
    resolve_rung_t rung;
    char           key[160];  /* the storage key that bound (empty if none) */
} resolve_result_t;

/**
 * THE canonical resolver (Pillar-2 seed): walk `ladder` for `name` in `ctx`,
 * READ-ONLY (no symtab mutation, no cref callback, no trampoline note). Honors
 * the same per-flag gates (local_proc_scope / proc_local_ref) and @-OUTER rung the
 * live sites do, so RESOLVE_LADDER_FULL reproduces the value path byte-for-byte.
 * Fills *out; returns out->found.
 */
bool resolve_symbol_instance(const expr_context_t *ctx, const char *name,
                             resolve_ladder_t ladder, resolve_result_t *out);

/** Is ROSETTA_RESOLVE_TRACE active? (present, non-empty, not "0"). Cached. */
bool resolve_trace_enabled(void);

/**
 * Phase-0 instrument (ADR-0010 Pillar-1 de-risk): record one resolution event at
 * `site_id`. No-op unless ROSETTA_RESOLVE_TRACE is set. Computes the FULL, HELPER
 * and RELOC ladder answers for (name, ctx) plus the raw candidate-key vector,
 * logs the interesting events, and tallies (total, ambiguous, per-ladder
 * disagree/miss). PURE OBSERVER — never changes what the caller resolves. On the
 * first enabled call it registers resolve_trace_dump() via atexit().
 */
void resolve_trace(const expr_context_t *ctx, const char *name, int site_id);

/** Print the tally summary (auto-registered via atexit on first traced event). */
void resolve_trace_dump(void);

#ifdef __cplusplus
}
#endif

#endif /* ASMIIGS_RESOLVE_H */
