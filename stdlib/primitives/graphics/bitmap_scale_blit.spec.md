# prim.graphics.bitmap_scale_blit — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.graphics.bitmap_scale_blit`
**TAGS:** `{level: kernel, form: asm}`  **DOMAIN:** `graphics/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## ALGORITHM

Scale a 1-bit-per-pixel character bitmap from a Src rect to a Dst rect by ratio wantSize/bestSize, computed once by integer divide into quotient+remainder. VERTICAL axis: a digital differential analyzer (Bresenham-style) — VError initialized to -(SrcVSize/2), and per output row VError += DstVSize; while VError<=0 the loop MERGES the next source scanline (ToMerge: OR each src word into the SrcBuf accumulator) so that when shrinking, source rows collapsed into one dest row contribute ALL their set bits (no ink dropped); then VError -= SrcVSize to step. HORIZONTAL axis: SetupScaling compares DstHSize vs SrcHSize and FixRatio's the rational step, selecting one of four ActionIndex routines via a jump table: CopyText (equal size, same bit-phase) / ShiftText (equal size, different bit-phase -> bit-shift across word boundary using VXShiftOut/VXShiftStay) / StretchText (Dst>Src, replicate via rol DstWord per HInc-accumulated step) / ShrinkText (Dst<Src, OR-collapse SrcVal set-bits per HError-accumulated step). Each output scanline is then OR-merged into the destination strike (DstCopyLoop: lda[DstPtr]/ora[DstBuf]/sta) because the dest was pre-zeroed and characters accumulate. Left/right partial-word edges are AND-masked via the 16-entry LMask/RMask tables indexed by (pixel & 15)*2, and all addressing is forced to EVEN byte (word) boundaries.

## DATA MODEL

Src: {SrcBase ptr, SrcWidth rowBytes, SrcLeft first col, SrcHSize width-px, SrcVSize height}. Dst: {DstBase, DstWidth, DstLeft, DstHSize, DstVSize} (all on QD2's 3rd direct page). Two scanline scratch buffers SrcBuf/DstBuf carved from one ScratchHandle (DstBuf at SrcBuf + SrcBufSize*2, each with a slop word each end). Error terms VError (vertical DDA), HError/HInc (horizontal DDA). Edge state: LeftMask/RightMask/RightPos/DstRightMask/DstRightPos. ActionIndex in {0,2,4,6} indexes ActionTable.

## INVARIANTS

- VError DDA seed = -(SrcVSize/2) then borrow SrcVSize / accumulate DstVSize -> standard rounding-to-nearest DDA (round half).
- ToMerge is OR-accumulation, never overwrite: shrinking must not lose set source pixels (ink-preserving downscale).
- Dest strike MUST be pre-zeroed (ClearNewStrike) because every char image is OR-ed in, never stored.
- All horizontal addressing is forced even/word-aligned; partial words masked, never byte-addressed (avoids odd-byte cost on 65816).
- ActionTable replaced earlier self-modifying ToStuff (11-Jun-88 SEG) precisely so the kernel is ROM-resident: NO self-modifying code, dispatch is data-driven (table) -> the canonical re-impl is likewise table-dispatched.
- ShrinkText/StretchText reload SrcWord from the buffer only while SrcCtr<SrcLimit; past the limit they feed a 0 word (3-24-87 BHM fix) so a partial final word never reads garbage.
- the data bank is set to the dest pixels' bank (pei DstPtr+1/plb/plb) so [Dst],y stays a 16-bit-y access; restored (plb) at Done.

## EVIDENCE

ScaleBits + the four action procs + ToMerge + ToAction jump-table + LMask/RMask LUTs in scale.asm; the DDA seed in SetupScaling (lda SrcVSize/lsr/eor #$FFFF/ina). Bug-fix dated invariants harvested: 3-24-87 BHM (no invalid trailing src word), 4-22-91 BAK (XLoop self-operand-stuffing speed, ~3-4%), 11-Jun-88 SEG (ToStuff->ActionTable ROMmability).

## PROVENANCE

GS/OS 6.0.1 FontMgr scale.asm — algorithms by Art Cabral; coded Bennet Marks; ROMmable rework Steven Glass; speed Ben Koning. (c)Apple 1987-1991. occ.1. MODE-S, owned-redrawn, no code copied.

## IMPL (LAYER 2)

- **form**: asm
- **artifact**: graphics/bitmap_scale_blit.macros.asm
- **note**: house-format macro family _ScaleBitsVDDA / _ScaleActionDispatch / _MergeScanlineOR / _EdgeMaskLUT; hand-authored from the spec (68k-free; 65816 native). HOT kernel.

---
