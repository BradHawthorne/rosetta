# prim.graphics.text_buffer_composite — CANONICAL SPEC (off-screen text-buffer compositing: render a glyph run to a phase-aligned scratch bitmap, then blit once)

**CANONICAL PRIMITIVE:** `prim.graphics.text_buffer_composite`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `graphics/`

> MODE-S distillation of GS/OS 6.0.1 QuickDraw II text.asm (GetTextHandle/SizeTextBuffer/iSetUpBufInfo/
> InflateTextBuffer + the FastFont path MakeFastFontInfo) + core.globals2 (TextBufHandle/TextBufRowWords/
> TextBufHeight). Owned-redrawn. The text-rendering accelerator: assemble a whole glyph run into a private
> off-screen "text buffer" bitmap (phase-aligned to the destination), tracking the inked extent, then composite the
> buffer to the screen in ONE clipped blit — instead of one blit per glyph. NET-NEW. Composes bitmap_font_strike
> (glyph columns) + shifted_slice_blit (the final composite) + dirty_dp_cache; sibling caching idiom to
> saveunder_cursor's pre-shift.

## ALGORITHM (language-neutral, owned-redrawn)

1. **Allocate the buffer once at init** (GetTextHandle): grab a "puny" handle into TextBufHandle when QD inits;
   it is useless until sized.
2. **Size on demand** (SizeTextBuffer / InflateTextBuffer): grow the buffer to TextBufRowWords × TextBufHeight to
   hold the widest run × the font height (+ safety margins for slop/style/spExtra). InflateTextBuffer is the
   QD-Aux-facing call that may FAIL (MM full) — and on failure must UNDO the buffer-dimension globals QD already
   optimistically stored (the cross-manager error-undo invariant, the dated fix).
3. **Phase-align the buffer to the destination** (SetUpBufInfo): compute the buffer's horizontal pen so the
   buffer's pixel-within-word phase MATCHES the destination's pen phase (`destPenH AND last4bits`) — so the final
   composite blit needs NO sub-word shift (or a constant one). Compute hBufToLoc / vBufToLoc (buffer->local
   translation) and seed leftExtent=MaxInt / rightExtent=-MaxInt so the first inked pixel sets the real extent.
4. **Render the run into the buffer**: for each char, extract its glyph column from the font strike
   (bitmap_font_strike) and OR it into the buffer at the running pen, advancing by the OWTable advance (+ spExtra/
   chExtra/style mods), updating leftExtent/rightExtent. (FastFont = MakeFastFontInfo pre-caches the font geometry
   so this loop is tight.)
5. **Composite once**: blit the buffer's inked sub-rect [leftExtent,rightExtent] to the destination pixelmap
   through the port clip (shifted_slice_blit), translated by hBufToLoc/vBufToLoc. One clipped blit replaces N
   per-glyph blits — and the run is clipped/masked uniformly.

## DATA MODEL

core.globals2: TextBufHandle (long), TextBufRowWords (word), TextBufHeight (word); bufPtr/bufRowBytes/bufPen/
startBufPen/hBufToLoc/vBufToLoc/leftExtent/rightExtent/fontSlop (the SetUpBufInfo working set). The buffer is a
private LocInfo-like bitmap (RowWords stride, Height tall). FastROMFont/FastFont info caches the strike geometry.

## INVARIANTS

- The buffer's horizontal pen phase is aligned to the destination pen phase (`AND last4Bits`) so the composite
  blit is shift-free (or constant-shift) — mis-alignment forces a per-composite shift (slow) or shears the text.
- leftExtent/rightExtent are seeded to ±MaxInt so the FIRST inked pixel establishes the real extent; an empty run
  (no pixels) is detected by extent staying at the seed (the null-image check).
- InflateTextBuffer failure MUST restore the buffer-dimension globals QD optimistically wrote BEFORE QD-Aux's
  resize failed (the cross-manager undo — the dated fix: "QD already decided it was okay to store the new buffer
  size values when QD Aux found it could not resize its buffers, so we have to undo the damage").
- vBufToLoc subtracts ascent then DECREMENTS by one (the baseline alignment — the in-source "HERE IT COMES AGAIN /
  DID YOU BLINK? dec a" off-by-one is deliberate and load-bearing).
- The safety margins in SizeTextBuffer do NOT account for spExtra/charExtra/style — a documented gap to widen when
  those features are active (a porting note).
- GetTextHandle must run before any SizeTextBuffer (the puny handle must exist first).

## EVIDENCE

text.asm: GetTextHandle allocates the puny TextBufHandle (MFullErr only); SizeTextBuffer grows it; iSetUpBufInfo
derefs the buffer, computes bufRowBytes = RowWords*2, aligns bufPen via `currPen - boundsRect.left AND last4Bits`,
adds fontSlop (from CalcSlop on the 3rd 0-page), computes hBufToLoc/vBufToLoc (with the `dec a` baseline), seeds
leftExtent=MaxInt/rightExtent=-MaxInt. InflateTextBuffer (3053+) the QD-Aux call with the error-undo. MakeFastFontInfo/
ShowFastROMFont the FastFont pre-cache path. core.globals2 the TextBuf* globals. Authors: Bennet Marks x6245 (the
text buffer subsystem, 1986), BHM (CalcSlop, 1987).

## PROVENANCE

GS/OS 6.0.1 QuickDraw II text.asm — QuickDraw II team; Bennet Marks (text buffer, 1986), BHM (slop calc, 1987).
(c) Apple 1985-1987. occ. 1. MODE-S; no Apple code copied.

## IMPL (LAYER 2) — spec-only; cciigs-C composite path on demand

The buffer alloc/size/align + extent tracking is C; the glyph blit-in + final composite reuse the asm kernels.
spec-only first.

---
