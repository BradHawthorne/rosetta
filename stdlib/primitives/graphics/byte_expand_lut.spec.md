# prim.graphics.byte_expand_lut -- CANONICAL SPEC (build a byte->expanded-pixel-run lookup table per video mode)

**CANONICAL PRIMITIVE:** `prim.graphics.byte_expand_lut`
**TAGS:** `{level: kernel, form: asm}`  **DOMAIN:** `graphics/`

> MODE-S source-input distillation of CloseView GS (Don J. Brady 1989-91). Owned-redrawn.
> Precompute, for the current video mode (320 = 2 4bpp pixels/byte, 640 = 4 2bpp pixels/byte) and magnification
> power P, a 256-entry table whose entry[b] is the P-fold horizontal replication of source byte b expressed as a
> run of destination pixel-bytes -- so the realtime resampler does one indexed load instead of per-pixel work.

## ALGORITHM (language-neutral, owned-redrawn)

1. ZERO the table (256 x entryStride, entryStride = 16 for nx, 2 for the 2x word table).
2. For each source byte value b in 0..255: split b into its constituent pixels by mode (640: four 2-bit pixels via
   $C0/$30/$0C/$03 masks; 320: two 4-bit nibbles via $F0/$0F), and for EACH pixel emit P copies into the table
   entry, packing them at the right nibble/byte position (an odd/even flag tracks the nibble boundary as the
   write cursor crosses bytes).
3. COLOR-MAP the pixel value through a per-mode color map (ColorMap[]) when expanding the doubled (2x) table, with
   a SPECIAL CASE for the two gray indices ($3 and $C in 640 mode) which dither as alternating nibble patterns
   ($00/$FF or $33) rather than a solid replication, so a 640 gray magnifies to a believable gray instead of a
   solid block.
4. INVERT variant: a companion pass (InvertTable) walks the built table and, for any pixel that is pure black
   ($0/$00) or pure white ($F/$FF), flips it -- realizing the white-on-black accessibility mode by editing the
   LUT in place, leaving all other colors untouched.

## DATA MODEL

- `Table` / `Table2b`: 256 x 16-byte entries (nx) or 256 x 2-byte (2x); entry = the expanded pixel run for byte b.
- `ColorMap`: 16-entry index->byte color map, with the two gray indices flagged for dither.
- mode = MasterSCB bit 7 (320 vs 640); power P selects the entry width.
- a `switch`/`TableSwitch` second-table offset for the 640 menu-bar 2-bit-pixel variant.

## INVARIANTS

- I1: entry[b] expands EXACTLY b's pixels x P -- a width mismatch is visible smear. (oracle: output)
- I2: the gray dither special-case applies ONLY to the two gray indices, only in 640 mode. (oracle: output)
- I3: invert flips ONLY pure-black/pure-white, never an intermediate color. (oracle: output)
- I4: building the table is mode-and-power dependent; a mode/power change MUST rebuild (NewPower rebuilds). (oracle: state)
- I5: odd/even nibble tracking keeps writes byte-aligned as the cursor crosses byte boundaries. (oracle: output)

## EVIDENCE

Make4BitTable (320/640 split + ColorMap + gray3/grayC dither + the StoreNibble odd/even cursor), Make2BitTable (the
640 2-bit-pixel table), InvertTable/Invert640/Invert320 (the pure-black/white flip), the ColorMap data with the two
gray bytes flagged. owned-redrawn, MODE-S.

## PROVENANCE

GS/OS 6.0.1 CloseView GS Core.aii (Don J. Brady 1989-91). (C) Apple 1989-1992. occ. 1 (FOUNDING; color_nibble_smear
is the inner single-color op, occ-bumped). MODE-S; owned-redrawn.
