# prim.graphics.slab_path_select — CANONICAL SPEC (SetSlabAdr: fast/slow slab-vector dispatch + the noun-BIT classify)

**CANONICAL PRIMITIVE:** `prim.graphics.slab_path_select`
**TAGS:** `{level: kernel, form: asm}`  **DOMAIN:** `graphics/`

> MODE-S distillation of GS/OS 6.0.1 QuickDraw II rects.asm (iSetSlabAdr + SlabTable/FastSlabTable + the
> WhosCalling noun-BIT trick). Owned-redrawn. The per-draw dispatcher that installs the right slab routine into the
> indirect `ToSlab` vector: fast (unrolled, no mask) when clip is rectangular AND pen-mask all-$FFFF, else the
> masked path; indexed by the raster-op (FillMode). NET-NEW. The selector between span_blit_raster and
> unrolled_span_razor. REDUNDANT-related: the SlabTable/FastSlabTable are `jml`-tables = a `call_dispatch` sibling
> (BUMP occ); the SELECTION POLICY is the UNIQUE primitive.

## ALGORITHM (language-neutral, owned-redrawn)

1. Index by the raster-op: `op_index = (FillMode AND $7F) × 4` (4 ops, 4 bytes per jml entry).
2. Decide fast vs slow:
   - If `NonRectRegions != 0` (the clip is non-rectangular for any active region) -> SLOW (masked) path.
   - Else read the pen mask (4 words at PnMask in the port) and AND them together; if the result is all-$FFFF
     (pen mask is fully open), `inc a; beq` -> FAST path; else SLOW.
3. Copy the chosen table's entry (FastSlabTable or SlabTable) into the bank-E0 `ToSlab` vector; return carry =
   slow(set)/fast(clear) and X = the op offset (the offset must not change — a documented contract for callers).

**The noun-BIT classify trick** (used by the slab common-setup callers, Art's observation): the draw nouns are
spaced so a single `BIT WhosCalling` (= DrawNoun-1) distinguishes which shape routine is drawing — RectNoun=$30
(bit15=0,bit14=0), RgnNoun=$80 (bit15=1), RRect/Oval/Arc ($40/$50/$60, bit14=1). So one BIT classifies rect vs
region vs curved without a compare cascade.

## DATA MODEL

DP/global: FillMode (mode + op), NonRectRegions (flag), the port PnMask (4 words), ToSlab (the E0 indirect draw
vector), WhosCalling (=DrawNoun-1). SlabTable/FastSlabTable are 4-entry `jml` tables (Copy/OR/XOR/BIC). Returns
carry + X(op offset). Clobbers A/X.

## INVARIANTS

- FAST requires BOTH rectangular clip (NonRectRegions==0) AND pen-mask all-$FFFF — either condition false forces
  the masked path. This is the precondition unrolled_span_razor depends on.
- The op index `(FillMode AND $7F)×4` selects 1 of 4 ops; the high bit of FillMode is masked off (it carries a
  flag, not the op).
- X (the op offset) returned by SetSlabAdr MUST be preserved by callers (the 2/28/89 Konstantin+Dave contract:
  "returned in <X> is the offset to the slab table. THIS SHOULD NOT CHANGE").
- The noun spacing is a deliberate bit-layout (Art's trick) — adding a new noun must keep the bit14/bit15 classes
  consistent or the single-BIT classify mis-routes.

## EVIDENCE

rects.asm iSetSlabAdr: `lda FillMode; and #$7F; asl;asl; tax`; `lda NonRectRegions; bne GoSlow`; the 4-word PnMask
AND + `inc a; beq GoFast`; copy SlabTable/FastSlabTable[x] -> ToSlab; `sec`(slow)/`clc`(fast) rtl. SlabTable/
FastSlabTable = 4 `jml` entries each. The CommonSlabSetup header documents the WhosCalling noun-BIT classify
("Art looked at the nouns and made this observation"). The 2/28/89 Konstantin+Dave X-offset contract.

## PROVENANCE

GS/OS 6.0.1 QuickDraw II rects.asm — QuickDraw II team; Konstantin + Dave (fast/slow + X contract, 1989); Art
(the noun-BIT observation). (c) Apple 1985-1989. occ. 1. MODE-S; no Apple code copied.

## IMPL (LAYER 2) — `graphics/slab_path_select.macros.asm` (asm, on demand)

`_SetSlabAdr` + the two jml tables + the `_NounClassify` BIT helper. Header carries the dual fast precondition +
the X-preserve contract. Test: assert fast selected only when rect-clip ∧ FFFF-mask; assert the op index for each
of the 4 modes; assert the noun classify for rect/rgn/rrect/oval/arc.

---
