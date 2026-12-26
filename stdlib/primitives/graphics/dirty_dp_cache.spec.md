# prim.graphics.dirty_dp_cache — CANONICAL SPEC (the DirtyDPFlags port-state -> direct-page cache-coherency model)

**CANONICAL PRIMITIVE:** `prim.graphics.dirty_dp_cache`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `graphics/`

> MODE-S distillation of GS/OS 6.0.1 QuickDraw II rects.asm (iPreDraw) + core.globals1 (DirtyDPFlags + the flag
> bits + PreDrawOK/TestDrawState). Owned-redrawn. The performance model that caches the active GrafPort's draw
> state (pen pattern, mask, port loc, pre-shifted patterns) on the QD direct page and a DIRTY-FLAG word that says
> which cached parts are still valid — so most draws skip re-deriving state. NET-NEW. The "render-state cache
> invalidation" pattern, hand-rolled.

## ALGORITHM (language-neutral, owned-redrawn)

QuickDraw keeps a working copy of the current port's draw state on its direct page (the pen pattern expanded to two
words, the pen mask, the pre-shifted back/pen patterns, the port LocInfo). Re-deriving this every draw is
expensive, so a single `DirtyDPFlags` word tracks which cached items are still valid:

- Bits (a partial taxonomy): `DirtyFlagsOK` (the flags themselves are usable), `PortLocOK` (the port LocInfo is
  cached), `PenPatOK` (the pre-shifted pen pattern is cached), `PenMaskOK` (the pen mask is cached), `BackPatternOK`
  (the back pattern), `SolidPatOK` (the pattern is solid), `InvPatternOK`, `PenVisOK` (pen visible), plus recording
  flags (`NoPictRecord`/`NoRgnRecord`/`NoPolyRecord`/`NoUserGrafProcs`).
- **PreDraw** checks `DirtyDPFlags AND PreDrawOK == PreDrawOK` (= PortLoc + PenPat + PenMask + DirtyFlags all
  cached); if so, the cache is hot and PreDraw just loads the pen MODE and returns. If not, it re-fetches the cold
  items (PortLoc2ZP, GetPenPReady to expand+pre-shift the pattern, GetMaskReady) and re-validates the flags.
- **Invalidation**: any change to the port (SetPort, SetPenPat, SetPenMask, BackPat, etc) clears the relevant bit
  (e.g. `PortBad`/`PenPatBad`/`PenMaskBad`/`AllPatsBad` AND-masks reset the dirty word) so the next draw rebuilds
  only what changed. A full port change (`PortBad`=$8000) invalidates everything.
- `DirtyPort` resets all the dirty flags at the top of a structural op (ScrollRect/PPToPort) so the cache rebuilds.

This is precisely a software write-back state cache with per-field dirty bits + a "all valid" fast-path mask.

## DATA MODEL

`DirtyDPFlags` (one word on page 3 of the QD DP, at FastROMFont-4). The flag bits (core.globals1): PortBad $8000,
DirtyFlagsOK $8000, BackPatternOK $4000, PenPatOK $2000, InvPatternOK $1000, SolidPatOK $0800, PenMaskOK $0400,
PortLocOK $0020, NoUserGrafProcs $0010, NoPolyRecord $0008, NoRgnRecord $0004, NoPictRecord $0002, PenVisOK $0001;
the reset masks (BackPatternBad $A7FF, PenPatBad $C7FF, PenMaskBad $FBFF, AllPatsBad $87FF, DrawStateBad $FFC0);
the composite tests PreDrawOK (PortLocOK+PenPatOK+PenMaskOK+DirtyFlagsOK), TestDrawState, TestLineDrawState. The
cached payload: TheFillPat (32 bytes), TheDrawMask (32 bytes), the pre-shifted patterns, the port LocInfo on DP.

## INVARIANTS

- A cached item is used ONLY if its dirty bit is set (valid); reading a stale cache is the failure mode — every
  port-state setter MUST clear the matching bit. The bit-reset masks are the inverse-of-the-bit AND constants.
- `PreDrawOK` is the conjunction that lets PreDraw fast-path; if any of {PortLoc,PenPat,PenMask,DirtyFlags} is
  invalid, the slow rebuild runs (and only rebuilds the missing parts).
- `PortBad`/`DirtyFlagsOK` = $8000: a full port change invalidates the whole cache (the coarse invalidation).
- The flags live at a FIXED DP address (FastROMFont-4) addressed with care (the comment "Code that addresses these
  bytes must be careful to use an appropriate addressing mode") — they're below the normal QD globals, on page 3.
- DirtyPort (the macro) clears all flags — used to force a clean rebuild at the start of a compound op.

## EVIDENCE

rects.asm iPreDraw: `ldx #512; lda <DirtyDPFlags,x; and #PreDrawOK; cmp #PreDrawOK; beq @PreDrawDone`; else
PortLoc2ZP + GetPenPReady + GetMaskReady; then load PnMode. core.globals1: the full DirtyDPFlags bit + reset-mask
+ composite-test equates; TheFillPat(32)/TheDrawMask(32) cached payload; the "be careful addressing these bytes"
note; DirtyDPFlags at FastROMFont-4 on page 3. Change-log: Mensch 4/24/89 (fixed PreDraw to AND, not a wrong test).

## PROVENANCE

GS/OS 6.0.1 QuickDraw II rects.asm/core.globals1 — QuickDraw II team; Mensch (PreDraw AND fix, 1989); GAB/Gary/
Bennet (DP layout). (c) Apple 1985-1989. occ. 1. MODE-S; no Apple code copied.

## IMPL (LAYER 2) — spec-only; the cache model informs any owned QD draw path

The dirty-flag invalidation model is the deliverable; an owned QD impl carries the same per-field dirty bits +
PreDrawOK fast-path. spec-only first.

---
