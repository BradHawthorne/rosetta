# prim.io.paged_list_gather — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.paged_list_gather`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## LAYER-1 CANONICAL SPEC

**ALGORITHM (language-neutral).** To retrieve a list larger than one packet (a zone list), the client issues a
request carrying a START-INDEX, and on each reply: counts how many variable-length (Pascal-length) items
actually fit in the user buffer, advances the buffer pointer + shrinks the remaining-length by the bytes used,
adds the per-packet count to a running total, advances the start-index by the items consumed, and — if the
reply's "LastFlag" is NOT set — RE-ISSUES the request for the next page. A reply that overflows the buffer
walks the returned names counting only those that fully fit (so the user sees a clean count) and returns an
overflow error with the partial count.

**DATA MODEL.** request `{startIndex (big-endian via xba in atprq_user+2), bufPtr, bufLen, retryInterval}`;
reply BDS `{bdsUser (LastFlag word + count), bdsActLen}`. running `icount`/`count`; `dp.zones` walks the
returned Pascal-length name list to count-that-fit.

**INVARIANTS.**
- The start-index is carried big-endian (xba) and advanced by the count consumed per page — the server resumes
  there.
- Re-issue continues until LastFlag (bdsUser low word zero = more, non-zero = done) — never a fixed loop count.
- Overflow walks names by their Pascal length byte, counting only fully-fitting names; returns the partial
  count + overflow error (NOT a hard fail).
- The running total accumulates across pages; the buffer pointer + remaining length advance each page.

**EVIDENCE.** ZIP `getzonelist`/`gzlcomp` + `GetZonesCommon`/`CommonComp`: `overflowlp` (Pascal-length walk
counting fit), `morenames` (advance startIndex via `atprq_user+2` xba + bufPtr + bufLen, re-issue),
`checkend` (LastFlag test on `bdsUser`). The 12/8/87 gws fix (large zone counts across >1 request) is the
multi-page-count invariant.

## PROVENANCE
Greg Seitz (gws, ATPatch/ASP/PAP/RPM/ZIP/PFI/ATStart 1986-87); Tim G.H. (TGH, GS/OS+ROM03 port); Mark S. Day (MSD, 6.0.x maint); par (LAP); JCM (PFI). PFI/FI filing layer = ParaMIS Corp, Thomas Eager 1986-87 (third-party-licensed, credited). (C) Apple/ParaMIS 1986-91. MODE-S owned-redrawn. occ. 1.
