## CANDIDATE 2 — `prim.graphics.region_runcode` (the QD region model + raster→region encode)

- **{level, form}**: `structural` (the region SPEC) + `kernel`/`asm` (the encode kernel `PixelMap2Rgn`).
  Artifact `graphics/region_runcode.spec.md` + `graphics/pixelmap2rgn.macros.asm`.
- **5-way**: UNIQUE (founding). The region DATA MODEL is the substrate `copybits_dda`, `special_rect`,
  picture-rgn all consume → it is the shared region SPEC; the encode is its producer kernel.

### LAYER-1 — CANONICAL SPEC

**ALGORITHM (region format).** A region = `{length:word, boundingRect:8, data}`. Data is **row-differential
run-coding**: for each row, x-start/x-stop pairs give the COLUMNS that CHANGE relative to the row above
(entering edges INCLUDED, exiting edges EXCLUDED — coords name the upper-left of a pixel). `$3FFF` = the
new-row marker (the next word is the new y); the leading `$3FFF` is omitted (first datum is always a row).
`$3FFF,$3FFF` = end-of-region. `$3FFF`/`$4000` are outside the conceptual drawing space, which is why
`$3FFF` is a safe sentinel. Special compact forms: length 10 = rectangular (boundingRect only); length 8 =
empty.

**ALGORITHM (PixelMap2Rgn encode).** Turn a chosen COLOR-SET of a pixelmap into a region. (1) Build a
**conversion table** `convTbl[256]` mapping each source byte to a byte whose bits are 1 exactly where the
pixel matches an included color (320: hi-nibble pass then lo-nibble pass; 640: 4 table-driven passes by
bit-pair, `numRows/numInRow/mask/numToSkip` tables). (2) Per row, `processRow` XORs the current row's
converted bytes against the PREVIOUS row's converted bytes (first/last row XOR against 0), clipping the
row's first/last bytes with `pmLeftMask`/`pmRightMask` (from `leftint`/`rightint`) so out-of-bounds pixels
cannot fake a transition; any 1 ⇒ a transition. (3) A **state byte** ($00 outside / $FF inside) is XORed with the change — odd #transitions in a
byte flips state. (4) `addToRgn`/the `z*` jump-table emit the x-pairs for each transition pattern (3 cases in
320, 15 in 640 — a per-byte transition dispatch; the 640 path folds transition-bit-7 onto bit-6 to index a
128-entry `addTbl`, and scales the byte index to pixels — ×2 in 320, ×4 in 640 — with intra-byte `inc a` edge
offsets). (5) `growRgn` pre-grows the handle by the worst-case row
width (×4 for 320, ×8 for 640, +8 row/close slop, rounded up `|$03FF`) BEFORE each row so processRow never
checks size. (6) Close: the last data row is re-processed against zeros to "close" the region; collapse to
10-byte rectangular if only one transition-pair; emit end marker; `_SetHandleSize` to fit.

**DATA MODEL.** In: `locInfoPtr` (pixelmap, locked), `pmMode` (2 or 4 = bit-depth, INDEPENDENT of 320/640
which comes from the SCB), `whichColors` (16-bit include mask). Out: RgnHandle. boundsRect of the locInfo
must be NON-NEGATIVE (5-Apr-91 caveat).

**INVARIANTS.**
1. `$3FFF` is reserved as the row sentinel — no real x or y coordinate may be `$3FFF`.
2. Row data is DIFFERENTIAL — a row with no changes from the row above contributes nothing.
3. Worst-case grow MUST precede processRow (no mid-row size check); rgnFull = `$0433`.
4. Size-collapse special cases: empty=8; `rgnSize`=16 at close = rectangular (one committed row, region not
   yet closed) → 10; final rect=10; one-pair-rect=24→10 (the 23-Jun-91 fix added the 24-byte rectangular case
   that ends before the bounds bottom).
5. The convTbl 640-mode pass order matters: `oPortSCB` bits other than bit-7 must NOT be assumed unused
   (5-Apr-91 fix masks `#$0080` only).
6. **Speculative row header + commit/rollback (`rgnSize`↔`rgnSize2`).** Every row writes its `$3FFF`+y header
   speculatively at `rgnSize`; `rgnSize` only advances to `rgnSize2` (commits) if the row emitted transition
   pairs, else the next row overwrites the header in place. The same test latches `miny` onto the FIRST
   data-bearing row (header written while `rgnSize` is still 8), sets `maxy=row`, and folds each committed
   row's first/last x into `pmMinx`/`pmMaxx` (seeded +16383/−16383) — so the bounding rect falls out of the
   difference stream with no second scan.
7. **Phantom zero-row = a null `prevRowPtr` sentinel.** The first and last rows XOR against membership 0 via a
   null-pointer test + `@doingFirstRow` branch (5-Apr-91); this replaced the earlier `zerosHndl` all-zeros
   work-buffer, now commented out — no allocation, no fill.
8. **Empty-extent short-circuit.** If `left >= right` the pixmap has no columns, so the code jumps straight to
   close (empty region) and never enters the row loop.

**EVIDENCE.** PixelMap2Rgn.aii — the file's own multi-page header IS the region-format spec (the A***B
diagram). Dated fixes: 5-Apr-91 (black-as-an-included-color + SCB-bit-7-only), 23-Jun-91 (the additional
rectangular case). Marked "Apple property, need-to-know" in the original header — we redraw the UNDERSTANDING.
Depth-re-walk labels (all source-verified): the speculative header + `rgnSize2` with the `miny` latch
(`cpy #12`), commit `sty rgnSize`, the null-phantom `@doingFirstRow`, edge masks `@leftmasks`/`@rightmasks` →
`pmLeftMask`/`pmRightMask`, the 640 dispatch `addTbl` (bit-7 folded onto bit-6), the rectangular cases
`cmp #16` and `cmp #24`, and the `pmMinx=16383`/`pmMaxx=-16383` seeds; the file header also records the
2-Dec-91 DAL split into a standalone dynamic segment.

## PROVENANCE

**PROVENANCE.** PixelMap2Rgn by Eric Soldan (Apple DTS), 1989/1991; made a tool by Dave Lyons 19-Jan-91 and
split out of QDAux.asm into its own dynamic segment by Dave Lyons for 6.0d60 (2-Dec-91). The region FORMAT is
the published QD region (length+boundsRect+cryptic data). occ. 2 (FOLD 2026-07-07: merged a second, deeper
distillation of the SAME QDAux `PixelMap2Rgn` routine — the raster→region row-diff converter — which added
the speculative-header commit/rollback + `miny` latch, the null-`prevRowPtr` phantom sentinel that replaced
the commented-out `zerosHndl` buffer, the `pmLeftMask`/`pmRightMask` edge clipping, and the `rgnSize`-16
pre-close rectangular case; owned-redrawn — described, never lifted). The region SPEC is consumed
library-wide → a candidate cross-subsystem anchor (`tb.qd`, `tb.windmgr` clip, control-rgn).
