# prim.io.typed_converter_registry — CANONICAL SPEC (per-(app,type) read/write converter login + dispatch)

**CANONICAL PRIMITIVE:** `prim.io.typed_converter_registry`
**TAGS:** `{level: manager, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S source-input distillation of the GS/OS 6.0.1 Resource Manager ResourceConverter. Owned-redrawn.
> CROSS-LEG MERGE candidate with `prim.hi.defproc_dispatch` (both = invoke a registered typed proc by a
> small message via a callee-pops ABI); SPECs unify, both impl facets kept.

## ALGORITHM (language-neutral)

ResourceConverter logs a callback proc for a resource type into the current app's converter list (appConverters). When LoadResource reads a blob whose resAttr has resConverter set, the manager finds that type's converter and calls it with a READ message + a fetch param-block; the converter may allocate its own handle and free the raw one (the SEG 09-Nov-88 fix: return the converter's handle, not the raw). WriteResource calls it with a WRITE message + a store block to serialize back. Dispatch of read-vs-write is a tiny indexed table (jsr (@read_write,x)). No converter for a convertible resource -> dispose the allocated handle, return resNoConverter, NIL handle. Re-login of a different proc for an owned type -> resDiffConverter.

## DATA MODEL

registry: appConverters list keyed by resource type -> converter proc address (longCall vector). messages: READ(fetch block), WRITE(store block). resAttr.resConverter ($0800) marks a blob as needing conversion.

## INVARIANTS

- converter OWNS the handle after a successful read (frees the raw, returns its own) — the caller must use the RETURNED handle (SEG fix).
- on converter failure the converter disposes the resource handle, clears resHandle, returns an error.
- a type has at most one logged converter per app (resDiffConverter guards re-login).
- read/write dispatch is a 3-slot indexed table, reserved slot -> null push (stack-balance discipline).

## EVIDENCE

ResourceConverter @Resource.a + the converter-call block (jsr (@read_write,x); longCall; @resPtr/@param/@flag/@result frame); the dated converter bug-log (10-24-88 login, 11-09-88 SEG handle, 04-19-89 dispose-on-no-converter).

## PROVENANCE

GS/OS 6.0.1 Resource Manager ResourceConverter — Dan Oliver; SEG (handle-fix). occ. 1. MODE-S; no Apple code copied.

## IMPL (LAYER 2) — ON DEMAND

c (pascal ABI) on demand; the cross-leg merge with defproc_dispatch unifies the SPEC only.

---
