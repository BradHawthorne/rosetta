# prim.graphics.edge_mask_setup — CANONICAL SPEC (XSetUp320/640: local-X -> word offset + byte-order-reversed edge masks)

**CANONICAL PRIMITIVE:** `prim.graphics.edge_mask_setup`
**TAGS:** `{level: kernel, form: asm}`  **DOMAIN:** `graphics/`

> MODE-S distillation of GS/OS 6.0.1 QuickDraw II rects.asm (iXSetUp/XSetUp320/XSetUp640, LeftMaskTable/
> RightMaskTable). Owned-redrawn. The rasterization-setup kernel: converts a draw rect's left/right X (local
> coords) into the StartWord/FinishWord byte offsets + LeftMask/RightMask the slab/slice kernels consume,
> resolving sub-word pixel boundaries. NET-NEW. THE place the IIgs SHR "pixels packed in BYTE order within a word"
> convention is encoded — a load-bearing porting fence for any framebuffer that isn't byte-reversed.

## ALGORITHM (language-neutral, owned-redrawn)

Pick the mode by `MasterSCB` bit 7 (320 vs 640). For each of left (X1) and right (X2):

1. Convert local X to a MEMORY column: `mx = X - BoundsRect.left`.
2. Split into a word offset + an in-word pixel position:
   - **320 mode** (4 pixels/byte at 2 bits each, but masking is per-4-pixel within the byte order): low 2 bits of
     `mx` select 1 of 4 pixel positions -> ×4 = index into the mask table; `(mx >> 1) & ~1` = the even StartWord
     byte offset.
   - **640 mode** (8 pixels/byte at... the 640 packing): low 3 bits of `mx` select 1 of 8 positions -> ×2 = mask
     index; `(mx >> 2) & ~1` = the even byte offset.
3. Look up `LeftMaskTable[posL]` -> LeftMask (the word that ZEROS the pixels to the left of the start, KEEPS from
   start rightward) and `RightMaskTable[posR]` -> RightMask (keeps up to and including the right pixel).
4. Store StartWord/FinishWord (even byte offsets) and LeftMask/RightMask on DP for the slab/slice kernels.

The mask tables are declared with `DC.B` BYTE pairs, and the comment is the crux: **"the words in the scan line
have the pixels in byte order (not word order) the mask must be reversed."** So a left-edge mask that conceptually
should be `1111111111000000` is stored as the byte-swapped `%00111111,%11111111` (the set bits land in the LOW
byte of the loaded word). Both tables are 8 entries (the max in-byte position) of byte-reversed masks.

## DATA MODEL

DP: X1/X2 (the rect's left/right, local coords), BoundsRect.left, MasterSCB (mode bit). Outputs: StartWord,
FinishWord (even byte offsets), LeftMask, RightMask (byte-reversed word masks). The tables LeftMaskTable/
RightMaskTable are exported read-only data. Clobbers A/X/Y.

## INVARIANTS

- The masks are BYTE-ORDER-REVERSED to match the SHR scan-line layout (pixels in byte order within a word). This
  is THE fence: a non-byte-reversed target must re-derive both tables. Documented in-source.
- StartWord/FinishWord are EVEN byte offsets (word-aligned) — the `& ($FFFF-1)` enforces it; the slab/slice
  kernels assume even offsets + stride 2.
- 320 uses low-2-bits ×4 mask index + `>>1`; 640 uses low-3-bits ×2 + `>>2` — the pixel-density difference; the
  mode is chosen by MasterSCB bit 7, NOT a parameter (the port's master SCB is authoritative).
- LeftMaskTable[0] and RightMaskTable[last] are all-$FFFF (a start/end exactly on a word boundary keeps the whole
  word) — the identity entries.
- The right-edge uses `RightMaskTable+2,x` in 320 (an off-by-one-entry bias) vs `RightMaskTable,x` in 640 — a
  mode-specific table offset (harvested; do not "normalize" without re-checking the 320 inclusive-right semantics).

## EVIDENCE

rects.asm XSetUp320: `sbc BoundsRect+2`; `and #3; asl;asl; tax` (mask index); `lsr; and #$FFFF-1; sta StartWord`;
`lda >LeftMaskTable,x; sta LeftMask`; right uses `RightMaskTable+2,x`. XSetUp640: `and #7; asl; tax`; `lsr;lsr;
and #$FFFF-1`; `RightMaskTable,x`. LeftMaskTable/RightMaskTable are the 8-entry `DC.B` byte-reversed masks with the
explicit "must be reversed… bits on the left appear in the low byte" comment. iXSetUp dispatches on
`bit MasterSCB-1; bmi XSetUp640`.

## PROVENANCE

GS/OS 6.0.1 QuickDraw II rects.asm — QuickDraw II team. (c) Apple 1985-1988. occ. 1. MODE-S; no Apple code copied.

## IMPL (LAYER 2) — `graphics/edge_mask_setup.macros.asm` (asm, on demand)

`_XSetUp` (mode-dispatching) + `_XSetUp320`/`_XSetUp640` + the two exported byte-reversed mask tables. Header
carries the byte-reversed FENCE + the even-offset invariant + the 320 right-table-bias note. Test: for every
left/right pixel position in both modes, assert StartWord/FinishWord/masks match a reference that renders the run
correctly (verified by an actual span render hash).

---
