# prim.graphics.clip_bounds_row_cull — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.graphics.clip_bounds_row_cull`
**TAGS:** `{level: manager, form: spec-only}`  **DOMAIN:** `graphics/`

> Owned-redrawn distillation (GS/OS 6.0.1 List Manager). No Apple code copied.
> ROLE: A cheap per-row visibility gate that runs INSIDE the list-member draw loop, immediately before the expensive per-row draw is dispatched. Each iteration owns a horizontal row band (crect.y1..crect.y2, memHeight tall) and the routine culls that band against the owner port's live clip region — but only against the region's BOUNDING BOX top/bottom, never its scanline data. If the band lies entirely above or entirely below the clip bbox it branches straight to the member-advance tail, skipping the whole draw dispatch (the app-supplied CtlMemDraw callback OR the default eraseRect + DrawStringWidth + dim path). It converts an O(rows) render into O(visible rows) with a two-compare test, and it reads the clip fresh from the owner port so it always reflects the current update/visRgn intersection.

## ALGORITHM
Setup (once): skip the whole control (rts) when its CTL_INVIS bit ($0080, ListEquates "1 if control is invisible") is SET — the guard `ldy #CtlFlag-1 / lda [cptr],y / bpl ok3` falls through to the draw path only when the invisible bit is CLEAR; bail if DataSize is 0; seed crect.y2 = crect.y1 and push a loop counter = min(ViewSize, DataSize) — the number of on-screen rows. Per member the loop `lop2` advances the band: crect.y1 := crect.y2 (previous bottom), crect.y2 := crect.y1 + memHeight. A `parameter` filter (draw-all vs draw-one) may skip a member before the cull.

The cull block (the '25-Nov-90 DAL for 6.0' insert, at `@yes`) resolves the clip band and tests it:
1. Save the scratch: `theClip` is an alias of `cWorkPtr2` (the member text-string pointer the default draw still needs), so both halves are PEI-pushed on entry and PLA-restored on every exit.
2. Walk to the clip region pointer: read `CtlOwner` (32-bit) from [cptr] → the owner GrafPort; read the port's clipRgn handle at port+$18 (`stored the real clipRgn handle`); dereference the handle (ldy #2 / lda [theClip]) → the Region record pointer.
3. Two-sided vertical-overlap test against the region's bounding box (rgnBBox: top at +2, bottom at +6):
   - `lda crect+y1 / ldy #6 / cmp [theClip],y / bpl @skipit` — if the band TOP is at or below the bbox BOTTOM, the band is entirely below the clip → skip.
   - `lda crect+y2 / ldy #2 / cmp [theClip],y` — compare the band BOTTOM to the bbox TOP: `beq @skipit` (band bottom exactly equals clip top → zero overlap, bottom-exclusive → skip); `bpl @drawIt` (band bottom below clip top → the band overlaps the clip span → draw); fall-through (band bottom above clip top → entirely above → skip).
4. `@skipit`: restore theClip (pla/pla) and `brl next2` — jump to the member-advance tail WITHOUT drawing. `@drawit`: restore theClip (pla/pla) and fall through into the draw dispatch.

Draw dispatch (only for surviving rows): a custom CtlMemDraw routine via `long_call`, or the default renderer (setColor / eraseRect / `_DrawStringWidth`, plus a SetPenMask stipple pass for disabled members). `next2` then advances `cworkptr` by the per-member stride — the VALUE read at [cptr]+CtlMemSize (`adc [cptr],y` with `y=CtlMemSize`), not the CtlMemSize offset itself — decrements the saved counter, and `jmp lop2` until it hits zero.

## DATA MODEL
- crect: the control's enclosing RECT; during the loop crect+y1 / crect+y2 hold the CURRENT row band's top/bottom, re-advanced by memHeight each iteration (each member owns one memHeight-tall horizontal band).
- memHeight: per-member row height (DP); CtlMemSize: the OFFSET of the control-record field holding the per-member record stride ("Number of bytes in member record") — `next2` walks `cworkptr` to the next member by adding the VALUE at [cptr]+CtlMemSize (the stride), never the CtlMemSize offset itself.
- counter: min(ViewSize, DataSize) held on the stack — the count of on-screen rows the loop will consider.
- theClip (= cWorkPtr2, aliased and save/restored): scratch that holds, in three stages, the owner GrafPort pointer → the clipRgn HANDLE (from port+$18) → the clipRgn POINTER (Region record).
- Region record read: only rgnBBox.top (+2) and rgnBBox.bottom (+6) are touched; rgnBBox.left/right and the region's scanline data are never read.
- Coordinate space: crect and the clip bbox are both in the owner port's coordinate system (the clip is fetched live from that same port), so the vertical compares are directly meaningful.

## INVARIANTS
- BBOX-ONLY VERTICAL-BAND TEST: the cull reads only the clip region's bounding-box top (+2) and bottom (+6) — it never walks the region's inversion/scanline data. A row band is kept iff [crect.y1, crect.y2) overlaps the bbox vertical span [top, bottom): skipped when crect.y1 >= bbox.bottom OR crect.y2 <= bbox.top. [channel: internal]
- CULL PRECEDES THE EXPENSIVE DRAW: on a cull hit the code `brl`s directly to `next2`, bypassing the ENTIRE draw dispatch — the inter-bank `long_call` to the app-supplied CtlMemDraw OR the default eraseRect + `_DrawStringWidth` + stipple-dim path. The gate is a few loads plus two compares; the avoided work is a cross-bank call and full text rendering. [channel: side-effect (draw suppressed)]
- BOTTOM-EXCLUSIVE CONVENTION: crect.y2 == bbox.top is treated as NO overlap (explicit `beq @skipit`, `added--right?` in-source), matching QuickDraw's bottom/right-exclusive rect semantics, so an abutting band never draws a zero-height sliver. [channel: internal]
- LIVE CLIP, NOT CACHED: the clipRgn is re-dereferenced from the owner port (CtlOwner → port+$18 → handle → pointer) every member, so the cull always reflects the port's current clip — including a narrowed update/visRgn during a window update. [channel: internal]
- SCRATCH-ALIAS SAVE/RESTORE: theClip aliases cWorkPtr2 (the member text-string pointer the default draw depends on); it is PEI-pushed on entry and PLA-restored on BOTH exits (`@skipit` and `@drawit`), so the clip walk cannot corrupt the draw state that follows. [channel: internal / side-effect]

## IMPROVEMENT
none

## EVIDENCE
GSToolbox/ListMgr/listmgr.asm, `draw1Member PROC` (ENTRY draw1Member). Setup: CTL_INVIS ($0080) invisible-bit guard (`ldy #CtlFlag-1 / lda [cptr],y / bpl ok3` — reaches `ok3`/draw only when the invisible bit is CLEAR, else `rts`), DataSize/DisplayTop bail, `SaveIt pha` of min(ViewSize, DataSize), `lop2` band advance (crect+y2 → crect+y1, `adc memHeight` → crect+y2). The '25-Nov-90 DAL for 6.0' cull block at `@yes`: `theClip equ cWorkPtr2` with `pei <theClip+2 / pei <theClip` save; `ldy #CtlOwner+2 / lda [cptr],y` → owner port; `ldy #$18+2` (`offset to port's clip region`) → clipRgn handle (`stored the real clipRgn handle`); `ldy #2 / lda [theClip]` handle-deref → `have clipRgn pointer`. The two compares: `lda crect+y1 / ldy #6 (offset to bottom of region) / cmp [theClip],y / bpl @skipit`; `lda crect+y2 / ldy #2 (offset to top of region) / cmp [theClip],y / beq @skipit (added--right?) / bpl @drawIt`. `@skipit` pla/pla + `brl Next2`; `@drawit` pla/pla + fall-through to the `CtlMemDraw` dispatch (custom `long_call`, else `default` → eraseRect + `_DrawStringWidth` @ `ldx #$1512`, plus `dimMask` SetPenMask for MEM_DISABLE). `next2` advances `cworkptr` by the stride value at [cptr]+CtlMemSize and loops. (Recovered by the PASS-2 Toolbox DEPTH re-walk; source-line-verified against the labels above — the sparse first pass missed the cull insert entirely.)

## PROVENANCE
GS/OS 6.0.1 List Manager (GSToolbox/ListMgr/listmgr.asm, `draw1Member`). Apple 1988-92 — the row-cull insert is dated `25-Nov-90 DAL for 6.0` and the default-draw path was refreshed `12-Mar-92 DAL` (DAL = the in-source change-history initials). occ. 1 (NEW; PASS-2 Toolbox DEPTH re-walk 2026-07-07). Cross-refs: `prim.graphics.scoped_clip_region_bracket` / `prim.hi.update_visrgn_swap_bracket` (the update path that narrows the very clipRgn this cull reads), `prim.hi.flow_layout_locate` (the same per-row band-accumulation walk).
