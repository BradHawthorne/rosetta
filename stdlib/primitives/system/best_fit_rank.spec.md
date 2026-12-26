# prim.system.best_fit_rank — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.system.best_fit_rank`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `system/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## ALGORITHM

To satisfy a (family,style,size) request from a discrete set of available fonts, rank each candidate by a MatchLevel: an EXACT size match scores the top level (5) and short-circuits the search; otherwise a candidate LARGER than the requested size competes to be the smallest-larger (preferred for downscale fidelity), and a SMALLER candidate competes to be the largest-smaller, each at its own level. The scan keeps BestSize/BestStyle/MatchLevel; a new candidate replaces the incumbent only if its level is higher, or (level tie) its secondary key (style closeness) is better. The winner feeds the scaler (the chosen best-fit is then scaled to the exact requested size). This is the classic 'nearest available, prefer-larger-for-downscale' substitution policy generalized: priority hierarchy + monotone tiebreak + early-out on perfect.

## DATA MODEL

per-candidate {IDStyle,IDSize}; accumulators {BestStyle,BestSize,MatchLevel}; the request {WantStyle,WantSize,WantFam}; level constants (5=exact, 2=larger-band, 1=smaller-band) from SOMEFMEQUS.

## INVARIANTS

- level 5 (exact size) is terminal -> stop scanning (no better fit exists).
- prefer-larger-then-shrink over smaller-then-stretch (a larger source downscales with less artifacting) -> the larger band outranks the smaller band.
- ties at a level resolve by a DETERMINISTIC secondary key (style), so the choice is stable/reproducible.
- the comparison is monotone: replace-if-strictly-better keeps the scan O(n) single-pass.

## EVIDENCE

the MatchLevel/BestSize/BestStyle/IDSize/IDStyle scratch in SOMEFMEQUS; the FindBestFit/FindFontStats scan in fm.asm (cmp #5 exact short-circuit; match-level=2 'size < best' larger band; match-level=1 'size > best' smaller band; SizeTie -> style compare).

## PROVENANCE

GS/OS 6.0.1 FontMgr fm.asm FindBestFit/FindFontStats — Bennet Marks, Cheryl Ewy. (c)Apple 1986-1991. occ.1. MODE-S, owned-redrawn.

## IMPL (LAYER 2)

- **form**: spec-only
- **note**: a C/asm impl on demand; reusable as the generic best-fit selector.
