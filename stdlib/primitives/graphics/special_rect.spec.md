## CANDIDATE 4 — `prim.graphics.special_rect` (the fast frame+fill rect kernel)

- **{level, form}**: `kernel` / `asm` (`graphics/special_rect.macros.asm`)
- **5-way**: UNIQUE (founding). HIGH chrome value — this is the kernel the Control/Window/Menu managers
  call to paint chrome rectangles in ONE call (the cross-leg consumer of `tb.controlmgr`/`tb.windmgr`).

### LAYER-1 — CANONICAL SPEC

**ALGORITHM.** Erase (fill) AND frame a rectangle in a SINGLE pass — the frame is 1×1 in 320 / 1×2 in 640.
Per scanline a word is built from edge tables: the first/last partial words come from `LeftEdgeTable`/
`RightEdgeTable` (the F's = fill color, 0's = frame/masked), middle words = solid fill; `LeftMask`/
`RightMask` protect pixels outside the rect; the frame color is applied to 0-bits and fill color to 1-bits
via `(words and fill) or ((words eor $FFFF) and frame)`. Top and bottom lines draw all-frame (DrawBlack),
middle lines draw fill-with-frame-edges (DrawWhite). A FAST middle path (`DrawFastMiddle`) skips
`Seek2Regions` when the region is wholly rectangular (`NonRectRegions==0`). Degenerate cases (start==finish
word, <5 words) merge the left/right words. Clip-split handling: when the frame's 2-pixel width (640) is cut
by the clip, `SplitClipLeft/Right` pick the split mask.

**DATA MODEL.** In: RectPtr, FrameColor:word, FillColor:word. Uses QD zero page (Rect1/Rect2, the edge/mask
tables, DestRef per-scanline).

**INVARIANTS.**
1. **The loaded-but-not-started guard** — if QDAux's WAP is 0 (loaded but never `QDAuxStartup`'d), return
   `$0001` (tool-not-found) with carry; the Control/Window/Menu mgrs call SpecialRect before QDAux startup
   (18-Apr-88 Yee/Oliver). THIS IS A LOAD-BEARING COMPAT INVARIANT.
2. The busy-flag bracket must balance (QDStart increments; the 17-May-88 fix moved the decrement into the
   EndCall, not SpecialRect — a busy-flag leak bug).
3. The "Phred" XOR masked write (`eor;and mask;eor`) protects clipped pixels (Owen Rubin, 17-May-88).
4. The `AlmostFinishWord` = max(FinishWord−2, StartWord) governs the ≥4-words-or-merge logic; FinishWord==0
   must yield AlmostFinishWord==0 (31-Mar-88 fix).

**EVIDENCE.** special.slabs.asm. Dated fixes = INV 1-4. The frame/fill color application loop + edge tables
are read directly.

## PROVENANCE

**PROVENANCE.** SpecialRect by Steven Glass (+ Harry Yee/Dan Oliver WAP guard, Konstantin Othmer fast path),
Apple 1986-1989. occ. 1; consumers = ControlMgr, WindMgr, MenuMgr (cross-leg edge → those done pieces).
