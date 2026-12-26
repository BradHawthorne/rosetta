# prim.graphics.icon_font_widget_draw — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.graphics.icon_font_widget_draw`
**TAGS:** `{level: hi-behavior, form: spec-only}`  **DOMAIN:** `graphics/`

> PASS-2 owned-redrawn distillation (GS/OS 6.0.1 Window Manager, built-in title-bar control defproc). No Apple code copied.
> ROLE: The Window Manager's title-bar defproc draws a chrome widget — the close box or the zoom box — as ONE character glyph pulled from a dedicated "window icon font", rather than as hand-plotted vector art. Given a box kind (close/zoom) and a selected flag, it computes the box's rect within the title bar from pre-measured glyph metrics, temporarily retargets the port's font to `windIconFont`, `MoveTo`s the rect origin, `DrawChar`s the icon codepoint, then restores the port's original font — a save/switch/draw/restore bracket around a single glyph blit. The glyph IS the widget, so re-skinning the close/zoom look is a font swap, not a code change.

## ALGORITHM
Entry `drawBox` (WCtlDef.asm) takes the box kind in A (`0` = close, `2` = zoom) and the selected state in `<cParam+2` (0 = normal, non-zero = selected, sourced from `ctlHilite`). `tax` stashes the box kind into X to double as the coordinate-table index. The icon codepoint is chosen: if normal (`ldy <cParam+2 / beq store100`) the box-kind value in A is kept (0 = normal close, 2 = normal zoom); if selected, `lda #1` overrides it (icon 1 = the selected close-OR-zoom highlight). The chosen codepoint is stored to `<iconNumber`. `jsr (getCoords,x)` indexes the 2-entry word table `getCoords: DC.W getCloseCor,getzoomcor` (X = 0 → close, 2 → zoom) to fill `<cRect` with the box's bounds. Then the draw bracket: `_GetFontID` and `_GetFont` push-save the port's current font id and font handle; the `windIconFont` handle is read from the WMgr globals and `_SetFont` retargets the port to the icon font; `_MoveTo` positions the pen at `cRect.x1/y1`; `_DrawChar <iconNumber` blits the glyph; `_SetFont` (consuming the still-stacked saved handle) and `_SetFontID` restore the original font. `rts`. The caller `drawTitle` gates each box on the frame flags and the requested part code: the close box draws when `cParam == 0` (whole control) or `cParam == closePart(17)` AND `flags & closeCtl($40)` (`lda #0 / jsr drawBox`); the zoom box draws when `cParam == 0` or `cParam == zoomPart(18)` AND `flags & zoomCtl($01)` (`lda #2 / jsr drawBox`).

## DATA MODEL
- box kind (A-reg): `0` = close box, `2` = zoom box; also the X index into the 2-entry `getCoords` table.
- `<cParam+2`: selected flag (0 normal / non-zero selected), loaded from `ctlHilite` by `drawTitle`.
- `<iconNumber`: the `_DrawChar` codepoint = `{0 = normal close, 2 = normal zoom, 1 = selected (either box)}`.
- `windIconFont` (WMgr globals, LONG): handle of the dedicated window icon font (installed once at Window Manager startup).
- `closeWidth` / `closeHeight` (WMgr globals, WORD each): the icon glyph's pixel extent, pre-measured ONCE at font install via `_CharBounds` of char 0 (windmgr.asm). Both close and zoom boxes use this single measured size.
- `<cRect`: the box's bounding rect (DP work); `cRect.x1/y1` is the pen origin handed to `_MoveTo`.
- `CLOSEL` = 10 (title-left → box inset), `CLOSET` = 2 (title-top → box inset). `getCloseCor` places the close box `CLOSEL` from the LEFT; `getzoomcor` places the zoom box `CLOSEL` from the RIGHT (`ctlRect.x2 - CLOSEL` then back off `closeWidth`); both are `CLOSET` from the top.
- frame flags: `closeCtl`=$40, `zoomCtl`=$01. part codes: `closePart`=17, `zoomPart`=18.

## INVARIANTS
- CHROME-AS-GLYPH: the close/zoom widget is rendered by a single `_DrawChar` of `<iconNumber` from `windIconFont`, not by hand-plotted lines/rects — so its appearance is entirely defined by the installed icon font. [channel: side-effect (pixels on the port)]
- FONT-STATE SAVE/RESTORE BRACKET: `_GetFontID`+`_GetFont` snapshot the port's font BEFORE `_SetFont windIconFont`; `_SetFont`(saved)+`_SetFontID` restore it AFTER `_DrawChar`, so the port's font state is identical on exit — the icon font is borrowed transiently. [channel: internal (GrafPort font field)]
- SELECTED → ICON 1: a normal draw uses the box-kind codepoint (0 close / 2 zoom); a selected draw (`cParam+2` non-zero, from `ctlHilite`) forces icon 1 for EITHER box (`store100` path). [channel: input (hilite) → output (glyph codepoint)]
- SIZE FROM PRE-MEASURED METRICS: `getCloseCor`/`getzoomcor` size `cRect` to `closeWidth × closeHeight`, which were measured once via `_CharBounds` at font install — the box geometry tracks whatever icon font is installed, with no per-draw measurement. [channel: internal]
- POSITION IS EDGE-ANCHORED: close box `CLOSEL` from the title's left, zoom box `CLOSEL` from the title's right (`ctlRect.x2 - CLOSEL - closeWidth`), both `CLOSET` from the top — via the `getCoords` 2-entry (close/zoom) jump table indexed by the box-kind A value. [channel: internal]

## IMPROVEMENT
none

## EVIDENCE
WCtlDef.asm (the built-in title-bar control defproc, GS/OS Window Manager): `drawBox` PROC — `tax` box-kind→X, `ldy <cParam+2 / beq store100` selected test, `store100 sta <iconNumber`, `jsr (getCoords,x)`, then the `_GetFontID / _GetFont / ldy #windIconFont+2 → _SetFont / pei <cRect+x1 / pei <cRect+y1 / _MoveTo / pei <iconNumber / _DrawChar / _SetFont / _SetFontID / rts` bracket; the icon-number header comment (0 = normal close, 1 = selected close/zoom, 2 = normal zoom). The coordinate table `getCoords: DC.W getCloseCor,getzoomcor` and `getCloseCor` (x1=`CLOSEL`, x2=`CLOSEL`+`closeWidth`) / `getzoomcor` (x2=`ctlRect.x2`-`CLOSEL`, x1=x2-`closeWidth`) / shared `top_bottom` (y1=`CLOSET`, y2=`CLOSET`+`closeHeight`). Callers in `drawTitle`: `cmp #closePart` / `and #closeCtl` → `lda #0 / jsr drawBox`, and `cmp #zoomPart` / `and #zoomCtl` → `lda #2 / jsr drawBox`. Local equates `CLOSEL equ 10`, `CLOSET equ 2`, `closePart equ 17`, `zoomPart equ 18`, `closeCtl equ $0040`, `zoomCtl equ $0001`, `iconNumber equ active+2`. The one-time metric pre-measure lives in windmgr.asm (Window Manager startup): after `_SetFont` to `windIconFont`, `pea 0 / _CharBounds` on char 0 then `sta [<data],y` into `closeHeight` (rect.y2-y1) and `closeWidth` (rect.x2-x1). Globals from WindMgrEquates.asm: `closeHeight`/`closeWidth` (WORD), `windIconFont` (LONG, "Handle of window icon font"). Source-verified against the CR-terminated WindMgr sources — labels, not line numbers.

## PROVENANCE
GS/OS 6.0.1 Window Manager (GSToolbox/WindMgr/WCtlDef.asm — the built-in title-bar control defProc; `drawBox`). Apple 1988-92. occ. 1 (NEW; PASS-2 Toolbox DEPTH re-walk 2026-07-07; the first pass captured the box tracker but not the glyph renderer it drives). Cross-refs: `prim.graphics.icon_font_glyph_chrome` (the same "chrome glyphs are characters in an icon font, pre-measured at install" pattern for Control Manager scroll arrows / grow / checkbox marks) and `prim.hi.momentary_box_track` (windmgr.asm `drawBox` — the go-away/zoom hit tracker that dispatches to this defproc's `wDraw` to hilite the box on state change).
