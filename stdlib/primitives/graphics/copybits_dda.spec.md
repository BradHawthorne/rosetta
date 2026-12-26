## CANDIDATE 1 — `prim.graphics.copybits_dda` (THE blit/stretch kernel)

- **{level, form}**: `kernel` / `asm` (artifact `graphics/copybits_dda.macros.asm`)
- **5-way proposal**: UNIQUE (no blit primitive exists; `graphics/` empty). FOUNDING graphics entry.
- **Signature (recognition fingerprint)**: src/dst LocInfo pair (SCB+imagePtr+width+boundsRect) →
  per-axis size compare; equal-size ⇒ RgnBlt fast path, unequal ⇒ DDA error-term stretch/shrink;
  `_FixRatio` numerator/denominator (1-based) → HInc; nibble-granular pixel addressing (320=4px/word,
  640=8px/word); align via word-shift index into shift-stay/shift-out routines; 3-region (clip/vis/mask)
  slice clipping; XOR-mask "Phred" dest write.

### LAYER-1 — CANONICAL SPEC

**ALGORITHM.** Copy a rectangular pixel region from a source pixelmap to a destination pixelmap, scaling
when src and dst rects differ. Two regimes:
1. **Equal-size (RgnBlt fast path)** — `iStdPixels` computes `SrcRect` and `DstRect` height:width; if both
   axes match it falls through to `RgnBlt` (region-clipped straight copy, no resampling).
2. **Stretch/shrink (StretchBits)** — when sizes differ, run a **DDA (digital differential analyzer)** error
   term per axis. Vertical: `VError += DstVSize`; when it would go positive, MERGE additional source lines
   (`ToMerge` keeps the per-byte MINIMUM = darkest, a shrink-aware reducer); `VError -= SrcVSize` decides
   re-emit. Horizontal ratio via `_FixRatio(DstHSize, SrcHSize)` → `HInc`; per-output-nibble `HError += HInc`,
   spill count = nibbles to expand (Stretch320) or source nibbles to consume keeping the minimum
   (Shrink320). The error term is initialized to `HInc/2` (Mac-QD convention) to center the sampling phase;
   the VERTICAL error gets the mirror seed `VError = -SrcVSize/2` (src `lda SrcVSize;lsr A;eor #$FFFF;ina`,
   commented "VError := -Denom.V/2") so both axes phase-center on a half-step. The resample is **SEPARABLE**:
   the vertical whole-scanline DDA (numerator `DstVSize`/"Numer", denominator `SrcVSize`/"Denom") and the
   horizontal in-line nibble DDA are two independent integer Bresenham accumulators — neither inner loop
   multiplies; the ONLY ratio math is the single setup `_FixRatio`, whose sign (`bmi Shrinking`) picks the mover.

**Sub-techniques (each a reusable kernel detail):**
- **Nibble/word pixel addressing** — `GlobalPixelToWordPixel` masks the global pixel by `#7` (640) / `#3`
  (320) to get the pixel-within-word; `PixelToEvenByte` (`asl;ror` doubled in 640) yields an even byte
  offset preserving sign. This is the canonical "where in the word is pixel N" pair for both depths.
- **Alignment shift (AlignSrc)** — when dst's first pixel sits at a different word-position than src's,
  `AlignAmount = DstLeft − SrcLeft`; positive ⇒ shift right, negative ⇒ "razzle-dazzle" add 8 (640) / 4
  (320) and shift into next word; the shift uses paired `vxShiftStay`/`vxShiftOut` vectored routines (carry
  the spilled bits forward/backward); FORWARD when shifting right, BACKWARD when shifting left (to avoid
  overwriting un-consumed pixels).
- **Shrink MIN-combine (ToMerge + Shrink320)** — downscale collapses a source run onto one output pixel by
  unsigned MINIMUM (never an average/blend). VERTICAL merge runs in 8-bit mode (`sep #$20`) and MIN-folds
  whole BYTES back into `SrcBuf` in place (2 px/byte @320 = a byte-granular approximation across rows);
  HORIZONTAL `Shrink320` MIN-compares individual NIBBLES (true per-pixel), seeding the per-output accumulator
  `Nibs=$000F` (a white nibble) and keeping a candidate only when strictly lower (`cmp Nibs;bpl skip`). Net
  bias: `$F`/white reads as discardable background, so shrinking text/line-art keeps its ink instead of
  dissolving into paper. Odd source-run counts straddle bytes via the `NextNib`/`NextFlag`/`SrcCtr`
  two-nibble carry-over. The Copy320/Stretch320/Shrink320 mover is picked ONCE at setup by rewriting the
  `ToStretch` JMP vector in place — self-modifying dispatch: `sta >ToStretch` ← `JmpCopy320` / `JmpStretch320`
  / `JmpShrink320`.
- **Slice/region clip (LocalSliceSetup + Seek3Regions)** — compute Src/Dst Start/Finish WORD offsets from
  the clipped MinRect (intersection of DstRect with mask-rgn bounds); 3 regions (clip A, vis B, mask C)
  drive `ToSlice`; `WideOpen` = a synthetic region `{-MaxInt..MaxInt}` used when no real region applies.
- **XOR "Phred" masked write** — to write masked bits without read-modify-burn: `eor (dst);and mask;eor (dst)`
  protects bits outside the mask while setting bits inside (Owen Rubin's trick; used in icon + special.slabs
  too).

**DATA MODEL.** Input on stack (22 bytes): SrcBits:LocInfo, DstBits:LocInfo, SrcRect:Ptr, DstRect:Ptr,
Mode:word, MaskRgn:RgnHandle. **LocInfo** = `{portSCB:word, ptrToPixImage:long, width:word, boundsRect:8}`
(LocSize). Internal: three QD zero-page banks (1st/3rd, +512 offset) hold the stretch DDA state; a scratch
handle holds the merge+stretch line buffers (SrcBuf+DstBuf, sized SrcLimit+DstLimit+slop).

**INVARIANTS.**
1. Src and Dst must be the SAME chunkiness (SCB bit 7); `(SrcSCB eor DestSCB) and $80 ≠ 0` ⇒ StretchError.
2. Both `SrcHSize` and `DstHSize` must be non-negative (top bit clear) else StretchError.
3. The error-term DDA is **monotone, exact-rational**: numerator/denominator are 1-based (the 2.2 bug was
   0-based → wrong right-edge color when reduced >2:1). Saturation corner = reduction ratio at the extremes.
4. `WideOpen` bounding box must use the CURRENT assembler's `MaxInt` rep — the 1.0-vs-2.0 ROM mismatch
   ($C000 vs $C001) is the reason `MyEqualRgn` (pixel.asm) compares against BOTH `WideOpen` and
   `OtherWideOpen` ($C000,$C000,$3FFF,$3FFF) rather than the handle pointer.
5. If DestLoc == the current GrafPort's loc AND the port has a non-standard `o_GrafProcs`, the call is routed
   through the port's bottleneck (`CallSP` → port's stdPixels) so picture-capture / custom procs intercept.
6. `DstTop − DstBounds` may go NEGATIVE for partially-clipped dest (the multiply is unsigned) → DestRef is
   biased below DestPixelMapRef and no drawing happens until DestRef catches up (intentional).
7. **Separable, multiply-free inner loops.** The vertical (whole-scanline select/merge/repeat) and horizontal
   (in-line nibble rescale) DDAs are orthogonal integer Bresenham accumulators; correctness of one axis is
   independent of the other, and no inner loop multiplies — the sole ratio computation is one setup `_FixRatio`.
8. **Both error terms are half-step seeded.** Horizontal `HError = HInc/2` and vertical `VError = -SrcVSize/2`
   phase-center the sampling; the sign of `VError` ALONE decides re-emit-same-source (stretch) vs
   advance-source (shrink → merge), with no per-line comparison against a limit.
9. **Shrink combine is unsigned MIN with `$F`/white as discardable background.** Downscale keeps the
   numerically-LOWEST value over each source group (never an average): vertical `ToMerge` MIN-folds whole
   BYTES in place (`sep #$20`, 2 px/byte @320) into `SrcBuf`; horizontal `Shrink320` MIN-compares individual
   NIBBLES seeded `Nibs=$000F` (`cmp Nibs;bpl skip`). White loses to any lower index, so shrunk text/line-art
   keeps its ink rather than dissolving into paper. The two axes reduce at different granularities BY DESIGN.
10. **One scratch handle, disposed on every exit.** A single Memory-Manager handle backs both `SrcBuf` and
    `DstBuf`; it is `_DisposeHandle`d on both the normal `Done` path and the `NothingLeft` clip-empty
    early-out, leaving no heap residue regardless of clip outcome.

**EVIDENCE.** Read from source (copybits.asm). The dated change-log harvests the invariants: 30-Jul-88
(left-edge-clip alignment, the pre-align word-start adjust), Jun-5-87 (the 1-based FixRatio fix = INV 3),
7/24/89 Mensch (LocalNewHandle UserID-from-Minrect.top bug = the handle-alloc-must-use-QD-UserID detail),
6/11/89 Mensch (local WideOpen so pictures work in DrawPicture = INV 4). RgnBlt + the slice routines are
imported from the QD core (xleg edge → `tb.qd`). Merged-sibling labels (all source-verified in copybits.asm
by LABEL, the file being CR-terminated): the vertical seed at `SetThisShitUp`/`FinishUp`
(`lda SrcVSize;lsr A;eor #$FFFF;ina;sta VError` = "VError := -Denom.V/2"); the self-modified dispatch
`sta >ToStretch` ← `JmpCopy320`/`JmpStretch320`/`JmpShrink320` (`bmi Shrinking`); the vertical per-byte MIN
`ToMerge`/`SrcMerger` (`sep #$20`; `lda [SrcPtr],y;cmp [SrcBuf],y;bcs DontMerge;sta [SrcBuf],y`; advance by
`cSrcWidth`); the horizontal per-nibble MIN `Shrink320`/`NextSh320` (`lda #$000F;sta Nibs`; run-length
`Sh320Loop inx;clc;adc HInc;bcc Sh320Loop`; keep `cmp Nibs;bpl …;sta Nibs`) with the `NextNib`/`NextFlag`/
`SrcCtr` two-nibble-per-byte unpack and `Sh320ByteBndry` packing to `DestNibble`/`NibbleLimit`; the
chunkiness gate `lda SrcSCB;eor DestSCB;and #$0080;beq StretchModeOk`; `_DisposeHandle` on both `Done` and
`NothingLeft`; and `ForceCopyBitLoad` before `jml StretchBits`.

## PROVENANCE

**PROVENANCE.** QDAux CopyBits (Art Cabral + Steven E. Glass), Apple Computer 1986-1989. occ. 3
(consumed by icon, picture-pixel playback, control/window/menu redraw). Authors per file headers.
Merged FOLD 2026-07-07 (absorbs 2 PASS-2 Toolbox-DEPTH siblings, +2 occ): the separable dual-DDA resample
driver (`StretchBits` / `ToStretch` / `AlignSrc` / `ToMerge` / `FillSrcBuffer`) and the shrink/decimate
MIN-combine kernel (`ToMerge` vertical per-byte + `Shrink320` horizontal per-nibble) — both the same QDAux
`copybits.asm` (Steven Glass change notes 1987-88), owned-redrawn from the source logic, no bytes lifted.

### LAYER-2 — IMPL note
`asm` macro family: `_CopyBitsEqual` (the RgnBlt fast path), `_StretchDDA_H` (Stretch320/Shrink320/Copy320
parameterized by ratio sign), `_AlignSrcShift`, `_PixelToWord`/`_PixelToEvenByte`. The slice-clip + region
machinery links to the QD-core region engine (xleg → `tb.qd`), so the macro carries the DDA + align + addr
math and CALLS the region slice as an external. Hot kernel ⇒ asm hand-authored from the SPEC (68k Mac-QD =
reference only).
