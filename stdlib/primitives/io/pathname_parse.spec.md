# prim.io.pathname_parse — CANONICAL SPEC (GS/OS pathname parse: volume strip + parent/child split)

**CANONICAL PRIMITIVE:** `prim.io.pathname_parse`
**TAGS:** `{level: structural, form: spec-only}`  (FST pathname processing; impl on demand)
**DOMAIN:** `io/`

> **MODE-S source-input distillation** of the AppleShare FST `FindVol`/`FindPath`/`process_path` +
> the ChangePath parent/child scan (GS/OS 6.0.1). The value is the *pathname-resolution discipline* an FST
> uses to turn a GS/OS pathname into a (volume, directory-ID, partial-path) triple. Re-authored, not copied.

---

## ALGORITHM (language-neutral)

A GS/OS pathname is a separator-delimited string (':' separator, optional leading separator = absolute).
An FST resolves it in stages:

1. **Strip the volume name (FindVol).** Take the leading component up to the first separator as the volume
   name; resolve it to a *device* by matching it against the FST's volume-control records (and, on a miss,
   by scanning devices — see `prim.io.device_probe`). Establish the session keys (volume-ID, root
   directory-ID). A name longer than the FS max, or one that belongs to ANOTHER file system's volume, is
   rejected with the right error (unknown-volume-type vs not-found — the priority matters).
2. **Resolve the rest (FindPath).** From the volume root, produce a **directory-ID** for the parent and a
   **partial path** (the trailing component(s)) the server call will use. Historically the FST does NOT
   pre-walk to find the parent on every call — it defers parent-finding to the *file-not-found* error path,
   so a successful common case stays one round trip.
3. **Parent/child split (when a call needs the parent explicitly).** Scan the path BACKWARD from the end to
   the last separator: everything before it is the parent partial-path, the tail is the child name. A path
   with no separator is a child-only name (parent = the current directory-ID).
4. **Volume-only detection.** A path that is just a volume name (a `volume_sep` flag / the separator
   position) is flagged so calls that forbid operating on the root (move, create-into-root) can reject it.
5. **Error-priority bookkeeping.** When a path is malformed at multiple levels, the FST tracks an
   error-priority so it reports the MOST informative error (path-not-found vs file-not-found vs
   invalid-path), not merely the first one hit.

## DATA MODEL

- **separator** = ':' (`$3A`); a leading separator ⇒ absolute (volume-qualified).
- **session keys** — volume-ID + directory-ID resolved by FindVol; threaded into every server call.
- **partial path** — `my_path_ptr`/`my_path_len`: the trailing path the server resolves relative to a DirID.
- **volume_sep flag** — set when the path is volume-only (root) — gates calls that forbid the root.
- **error priority** — a small ordering so the most specific path error wins.

## INVARIANTS

- **Volume first, then path** — the volume component is always resolved (to a device + session) before the
  remainder; an FST never issues a server call without its session keys.
- **Defer parent-finding** — the common success path does not pre-resolve the parent; parent lookup is the
  fallback on file-not-found (one fewer round trip in the hot case).
- **Backward scan finds the last separator** — parent/child split is by the LAST separator, so nested paths
  split at the deepest directory.
- **Root is special** — a volume-only path is detected and rejected by calls that may not touch the root.
- **Most-specific error wins** — error-priority bookkeeping ensures path-not-found vs file-not-found vs
  invalid-path is reported correctly, not first-come.
- **Foreign-volume rejection is correct** — a same-named volume owned by another FST returns
  unknown-volume-type, not a false match.

## EVIDENCE

Distilled from `FindPath.aii` (`id_vol`/`FindVol`/`process_path`: volume-name length check =27 max, the
`fst_id` field check so a same-named foreign VCR returns `$52`, the deferred-parent-finding note dated
14-Sep-88, the error-priority fix dated 18-Dec-91) and the ChangePath backward separator scan
(`dey`/`cmp #':'`/`beq` to find the partial-path/child boundary, `volume_sep` test rejecting the root).
Correctness argued from the volume-first + defer-parent + most-specific-error invariants — each is a dated
bug fix in the source, i.e. a load-bearing rule.

## PROVENANCE

GS/OS 6.0.1 AppleShare FST `FindPath`/`FindVol`/`process_path` + ChangePath split — **Mark Day (MSD)**.
occ. many (every path-taking call). MODE-S source-input distillation; no Apple code copied.

## IMPL (LAYER 2) — ON DEMAND

- **`c` (cciigs):** a `parse_path(str) -> {volname, partial, isVolumeOnly}` plus a `split_parent_child`
  helper for the back-end, authored from this SPEC; the per-FS bits (separator, max lengths) parameterize.
- **`asm` (asmiigs):** the backward separator scan is a tight byte loop — a kernel if a hot path needs it.

---
