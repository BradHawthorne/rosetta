# prim.graphics.ordered_dither_screen — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.graphics.ordered_dither_screen`
**TAGS:** `{level: kernel, form: asm}`  **DOMAIN:** `graphics/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## ALGORITHM
Given a pixel ink density 0..15 (in the high nibble) and a color/black offset X (0=black, 3=CMY), compute a dither-matrix offset: take the running phase counter DitherH, mask its low 3 bits, *2 for a word index, OR in the density level (the high nibble selects WHICH of 16 density rows), and index a dithmatrix[] of 16 density-levels x 8 phase-words. For each of hScaling output columns (1/2/3 for 1/3,2/3,full size), fetch dithmatrix[x], advance x by 2 (wrap within the 16-byte density row via and#$0F / sbc#$10), AND the pattern word with the current scanline's pixelbits mask (which scanline within the 8-row cell), and OR it into linebuffer[lineoffset] (advancing lineoffset by 1 for IW-mode / 3 for LQ-mode). DitherH increments every pixel-plot so the matrix phase WALKS continuously across the line (avoiding vertical banding). A zero density short-circuits (no plot, but still advances DitherH+lineoffset by hScaling so phase/position stay coherent).

## DATA MODEL
dithmatrix: 16 density-levels x 8 phase-entries (a Bayer-like ordered matrix flattened by density). DitherH: word, free-running phase. pixelbits: the bit-mask selecting this scanline's row within the 8-row dither cell. lineoffset: byte offset into the 1-bpp linebuffer. hScaling: 1/2/3 columns per source pixel (size reduction). The density is the high nibble of the converted ink value (0..F).

## INVARIANTS
- DitherH is FREE-RUNNING and advanced on EVERY pixel (even zero-density skips) - so the matrix phase is continuous and the same density never produces a fixed vertical column (the de-banding rationale in the source).
- The matrix is indexed by (phase & 7) | density-row - density selects the ROW, phase selects the COLUMN, so higher density => denser pattern monotonically.
- The pattern word is masked by pixelbits (the current scanline's row in the 8-row cell) BEFORE OR-ing - so a single linebuffer accumulates all 8 dither rows correctly as scanlines are processed.
- Within a density row the column index wraps at 16 bytes (and#$0F; if 0, sbc#$10 to return to the row start) - the row is self-contained.
- A black pixel and a CMY pixel use DIFFERENT matrix offsets (X=0 vs X=3) so black never overprints color (the gotPvalue 'keeps black from overprinting color' note).
- Output is accumulated by OR (additive ink) - the linebuffer starts erased and ink only adds.

## EVIDENCE
LQ/imager.aii onePpixel/onePpixel1: the `txa/clc/adc DitherH/and#%0111/asl/ora colortemp/tax` offset calc, `lda dithmatrix,x/and pixelbits/ora linebuffer,y/sta linebuffer,y`, the `inc DitherH` per plot, the `and#$0F/bne/sbc#$10` row wrap, the isPzero `adc hScaling` phase-keep-on-skip; the parallel Lpixel (landscape) path with the same matrix.

## PROVENANCE
GS/OS 6.0.1 PrinterDrivers LQ/imager.aii (Jason Harper [imaging core] + Ben Koning, (c)1989 Apple). The print-halftone root; siblings in NEW.IW/HP.DESKJET/IW/Epson imagers. occ.6 (all raster drivers).
