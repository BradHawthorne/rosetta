# prim.graphics.raster_shear_italic — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.graphics.raster_shear_italic`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `graphics/`

> Owned-redrawn distillation (GS/OS 6.0.1 QuickDraw Auxiliary, faces.asm face-synthesis engine — DoItalic). No Apple code copied.
> ROLE: Synthesize an ITALIC face by horizontally SHEARING a 1-bpp glyph bitmap in place. Each raster row is shifted sideways by an amount that varies LINEARLY down the image (top rows pushed right, bottom rows pushed left), which slants the vertical strokes. The per-row shift lives in a 16-bit fixed-point 8.8 accumulator (binary point between the two bytes) that starts at `ascent/4` and is decremented by a fixed `italicDelta` (1/4 px) every row, crossing zero somewhere in the x-height so the top half leans right and the bottom half leans left. The routine also widens the glyph's left/right pixel extents to account for the slant, and can be asked to update ONLY the extents (measurement) without touching pixels.

## ALGORITHM
`DoItalic` runs entirely on the QDAux text buffer (the scratch 1-bpp raster the Font Manager builds a glyph run into). One pixel = one bit; a "word" is 16 px; the active region is word-aligned.

1. GUARD. If `ascent > 64` or `descent > 64` the routine no-ops (`rtl`) — the 0–15 px/row shift model and buffer headroom only hold for small faces. If `rightExtent < leftExtent` there are no live pixels, so it returns.
2. FIRM-CODED SHEAR PARAMETERS (the source comment calls them "firm-coded", staged so they can later move into the font record):
   - `italicShift` = `ascent/4` — the top row's rightward shift. Computed as `lda ascent / xba / lsr / lsr`: `xba` promotes the integer into the high byte (×256 → 8.8 integer part), the two `lsr`s divide by 4.
   - `italicBottom` = `descent/4` — the bottom row's leftward shift, same fixed-point construction.
   - `italicDelta` = `fpOneFourth` ($0040) — the 1/4-px decrement applied per row.
3. EXTENT WIDENING (always, even in extents-only mode). The slant grows the glyph box: `rightExtent += intpx(italicShift)` and `leftExtent -= intpx(italicBottom)`, where `intpx` = the accumulator's high byte masked `#last4Bits` (0–15 px). If `justExtents != 0` the caller wanted only the box adjusted (measuring/layout), so it returns here without shearing pixels.
4. SET UP THE RASTER WALK. `rowCounter = chHeight`. The first live word's byte offset is `(leftExtent >> 3)` forced even; add it to `bufPtr` to get `tbRowPtr`, and set the data bank to that buffer segment. `numOfBytes` = `(rightExtent>>3 even) − (leftExtent>>3 even)` = the even byte span of the live region; it selects the `MoreThanAWord` walk (span ≥ 2) or the `OnlyOneWord` fast walk.
5. PER-ROW SHEAR. Each row reads the integer pixel shift = high byte of `italicShift` masked to 0–15, then branches on the SIGN of the accumulator:
   - POSITIVE (rightward, upper rows): walk the row RIGHT→LEFT. The rightmost word is passed through `VXShiftStay` (the bits that remain inside the cell) and stored. Moving left one word at a time (`dey dey`), the current word's `VXShiftOut` (bits that spill off the right) is OR-ed into the word to its RIGHT, and its `VXShiftStay` is written back in place. Right-to-left order guarantees each source word is read before it is overwritten.
   - NEGATIVE (leftward, lower rows): once the accumulator has decremented below zero it stays negative (`italicDelta ≥ 0`). Rather than build a left barrel-shifter, the code applies the BORROW-16 identity: `italicShift += fp16` ($1000 = 16.0) turns a left-shift of k px into a right-shift of (16−k) px, and the roles of `VXShiftStay`/`VXShiftOut` are SWAPPED (per the source: "to see a word shifted left 3, shift it right 13 and look at what shifted out"). The row is then walked LEFT→RIGHT. A round-off correction (added 7/7/87) also adds `fpOne` then subtracts `italicDelta` so both shift signs round toward zero.
6. ROW ADVANCE. `SetUpNextRow` adds `bufRowBytes` to `tbRowPtr` (next raster line; on carry it bumps the high byte and re-seats the data bank via `pei/plb/plb`), then subtracts `italicDelta` from `italicShift` — this single decrement per row IS the linear shear ramp.
7. Loop until `rowCounter` hits zero (`AllDone`), restore the bank, `rtl`.

The pixel-level shift is delegated to the QuickDraw barrel shifters `VXShiftStay` / `VXShiftOut` — the caller pre-shifts the pixel count left by one (`asl a / tax`) to index their per-amount jump tables (see cross-ref `prim.graphics.word_pixel_shift`).

## DATA MODEL
- `italicShift` (temp+2): 16-bit fixed-point 8.8 shear accumulator; SIGNED. High byte = integer pixels (used 0–15), low byte = fraction. Starts at `ascent/4`, ramps down by `italicDelta`/row, goes negative below the neutral row.
- `italicBottom` (temp2+2): 8.8, `descent/4`; supplies the left-extent widening only.
- `italicDelta` (temp2): 8.8, `fpOneFourth` = 1/4-px per-row decrement.
- Constants: `fp16`=$1000 (16.0), `fpOne`=$0100 (1.0), `fpOneFourth`=$0040 (0.25).
- Text-buffer state (QDAux globals): `bufPtr`/`bufRowBytes` (base + row stride), `ascent`/`descent`/`chHeight` (glyph metrics), `leftExtent`/`rightExtent` (live pixel columns), `justExtents` (extents-only flag), `rowCounter`, `numOfBytes`, `tbRowPtr` (current row pointer), `ThisNewY`/`textWord` (per-word scratch).
- Working geometry: 1 bit = 1 px, 8 px/byte, 16 px/word; the active region is word-aligned and spans `numOfBytes` (even).

## INVARIANTS
- LINEAR SHEAR RAMP FROM ONE PER-ROW SUBTRACT: the horizontal shift is an 8.8 fixed-point accumulator seeded at `ascent/4` and reduced by a constant `italicDelta` (1/4) each row (`SetUpNextRow`), so the shift is an exact affine function of the row index — the defining property of a shear. [channel: internal]
- SHEAR DIRECTION SELECTS TRAVERSAL ORDER: the sign of the accumulator picks the walk direction — rightward (positive, upper rows) processes words RIGHT→LEFT, leftward (negative, lower rows) processes LEFT→RIGHT — so the in-place shift never overwrites a source word before it is read. [channel: internal]
- LEFT SHIFT REALIZED AS A RIGHT SHIFT VIA BORROW-16: a leftward shift of k px is computed as a rightward shift of (16−k) px (`+fp16`) with the Stay/Out helper roles swapped, so only one barrel-shift direction is needed. [channel: internal]
- SUB-WORD OVERFLOW IS OR-COMBINED, NEVER CLOBBERED: bits shifted out of a 16-px cell (`VXShiftOut`) are OR-ed into the neighbouring word; the in-cell remainder (`VXShiftStay`) is stored — the union preserves every set pixel across the word boundary. [channel: side-effect]
- SHIFT CAPPED AT 0–15 PX/ROW: every pixel-shift extraction masks `#last4Bits`, so a single row can move at most 15 px; combined with the `ascent/descent ≤ 64` guard this bounds the total slant and prevents buffer overrun. [channel: internal]
- EXTENTS WIDEN EVEN WITHOUT A PIXEL PASS: `rightExtent` grows by `intpx(italicShift)` and `leftExtent` shrinks by `intpx(italicBottom)` before the `justExtents` early-out, so a measurement-only call still reports the italic glyph's true box. [channel: input (metrics) -> output (extents)]
- IN-PLACE, SAME BUFFER: the sheared raster replaces the upright glyph in the same text buffer (`It leaves the italicized version in the same text buffer`); only the live word span and the extent columns are mutated. [channel: side-effect]

## IMPROVEMENT
none

## EVIDENCE
QDAux `faces.asm`, `DoItalic PROC` (started 2/20/87, Bennet Marks; round-off + shift-cap fixes 7/7/87). Verified against source labels:
- Constants `fp16 equ $1000` / `fpOneFourth equ $0040` / `fpOne equ $0100`; locals `italicShift equ temp+2` / `italicDelta equ temp2` / `italicBottom equ temp2+2`.
- Guards: `lda #64 / cmp ascent / bmi BadAscent`, `cmp descent / bmi BadDescent`; `lda rightExtent / cmp leftExtent / bpl ExtentOK` else `rtl`.
- Parameter construction: `lda ascent / xba / lsr a / lsr a / sta italicShift` (ascent/4 in 8.8); the mirror for `italicBottom` from `descent`.
- Extent widening: `lda italicShift / xba / and #last4Bits / clc / adc rightExtent / sta rightExtent`; `italicBottom` path subtracts from `leftExtent`; then `lda justExtents / beq ItalAll / rtl`.
- Ramp: `italicDelta = fpOneFourth`; `SetUpNextRow` = `lda tbRowPtr / adc bufRowBytes ... / lda italicShift / sec / sbc italicDelta / sta italicShift`.
- Direction split: `PosNextRow` (`lda italicShift / bmi NegShift`), positive path right-to-left (`ldy numOfBytes` down via `dey dey`, `VXShiftStay`/`VXShiftOut` OR into `y+2`); `NegShift` does `adc #fp16` + the 7/7/87 `adc #fpOne / sbc italicDelta` correction, then `NegNextWord` walks `ldy #2` up to `cpy numOfBytes` with swapped `VXShiftOut`/`VXShiftStay` roles.
- `OnlyOneWord`/`OOWPosNextRow`/`OOWNegNextRow` single-word variants; masks `#last4Bits` throughout ("we can only shift 0-15 pixels — BHM 7/7/87").
- Pixel shifter cross-ref: `VXShiftStay`/`VXShiftOut` resolve to QD/`shifts.asm` `ShiftStay`/`ShiftOut` (`jmp (Table,x)` per-amount barrel shift, `x = pixels*2`). Face dispatch call site: `faces.asm` italic-style branch `jsl DoItalic` (guarded by `beq NotItalic`).
(Recovered by the PASS-2 Toolbox DEPTH re-walk; source-label-verified against the original GS/OS 6.0.1 Toolbox source, GSToolbox/QDAux/faces.asm.)

## PROVENANCE
GS/OS 6.0.1 QuickDraw Auxiliary (QDAux face synthesis, faces.asm / DoItalic). Bennet Marks, Apple Computer 1987 (file header "Copyright 1985-1987"; DoItalic dated 2/20/87–7/7/87); shipped in the GS/OS 6.0.1 Toolbox, Apple 1988-92. occ. 1 (NEW; PASS-2 Toolbox DEPTH re-walk, 2026-07-07 — the sparse first pass captured the face-synthesis dispatch but not the italic shear engine). Cross-refs: `prim.graphics.word_pixel_shift` (the ShiftStay/ShiftOut per-amount barrel shifters this engine drives); `prim.graphics.textface_smear` — the QDAux face smear/burn engine whose ITALIC face IS this shear; it DELEGATES the italic transform here rather than re-owning the DoItalic content (this spec is the canonical owner of the italic shear); and `prim.graphics.face_transform_pipeline`, the orchestrator that sequences DoItalic among the sibling bold/outline/underline/shadow faces, which share the same text-buffer/extent model.
