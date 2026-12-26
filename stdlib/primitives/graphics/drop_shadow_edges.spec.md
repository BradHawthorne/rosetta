# prim.graphics.drop_shadow_edges — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.graphics.drop_shadow_edges`
**TAGS:** `{level: hi-behavior, form: spec-only}`  **DOMAIN:** `graphics/`

> Owned-redrawn distillation (GS/OS 6.0.1 Menu Manager — pop-up control defproc). No Apple code copied.
> ROLE: The beveled drop-shadow decoration for a framed chrome box. Given a rectangle, a screen-mode flag (320 vs 640), and a pop-up color table, it frames the box and then lays an L-shaped shadow along the box's RIGHT and BOTTOM edges only — a thin 1px bottom stroke and a heavier right stroke (2px in 320 / 4px in 640) — with both far corners clipped by fixed offsets (the bottom stroke starts 5px in from the left corner; the right stroke stops 4px below the top corner) so the result reads as an OFFSET drop shadow lit from the top-left. The whole shadow is one MoveTo + two LineTo, resizing only the pen WIDTH between the strokes so the vertical (right) edge is drawn heavier than the horizontal (bottom) one. A single pen pattern (the frame color) covers both the frame and the shadow — the shadow is a thickness effect, not a second color.

## ALGORITHM
`DrawPopUpBox` renders in this order:
1. `ClearResult` establishes the drawing context: `_GetMasterSCB`, isolate bit 7 → the mode flag `word7` (0 = 320, `$0080` = 640); `MoveRect` copies the control's `PopUpRect` into the direct-page `<Rect`; RESERVE the shadow margin by shrinking the box — `x2 -= 2` (320) or `x2 -= 4` (640) and `y2 -= 1` ("adjust for bottom drop shadow"); `_InsetRect` + `_FillRect` the interior with the background pattern (Get640Colors entry selected by `colorTable[0] & $00F0`); restore `<Rect` to the reserved-box bounds.
2. `_SetPenSize` to the FRAME pen: width = 1 (320) / 2 (640) (an `inx` when the mode flag is set), height = 1.
3. `_SetPenPat` to the FRAME/SHADOW pattern: the Get640Colors 8x8 pattern indexed by `(colorTable[4] & $00F0) * 2`. This one pattern is used for the frame AND both shadow strokes — it is never changed.
4. `PushPtrToRect` + `_FrameRect <Rect` — the box outline.
5. The drop shadow, as one continuous pen path (points pushed once, consumed by MoveTo then two LineTo):
   - `_MoveTo(x1+5, y2)` — the bottom-left, 5px in from the left corner, at the bottom edge.
   - `_LineTo(x2, y2)` — the BOTTOM stroke, drawn with the frame pen (height 1 → 1px tall).
   - `_SetPenSize` to the SHADOW pen: width = 2 (320) / 4 (640) via `lda #1 / (inc a if 640) / asl a`, height = 1.
   - `_LineTo(x2, y1+4)` — the RIGHT stroke up the right edge, stopping 4px below the top corner, drawn with the widened pen (width 2/4 → 2/4px thick).

Because a QuickDraw horizontal line's visible thickness = pen HEIGHT and a vertical line's = pen WIDTH, resizing only the width between the two LineTo calls makes the bottom edge thin (1px) and the right edge heavy (2/4px) from a single change — an asymmetric bevel with no extra state.

## DATA MODEL
- `<Rect` (direct page): a QuickDraw rect with field offsets `y1@+0, x1@+2, y2@+4, x2@+6` (= {top, left, bottom, right}). After `ClearResult` it holds the box bounds already shrunk to reserve the shadow margin.
- `word7` / `mode`: the 640-mode flag = `GetMasterSCB & $0080`; 0 = 320-mode, nonzero = 640-mode. Gates every pen-size and margin decision.
- `word1`: a long pointer to the pop-up's color table. Offset 0 = background color, offset 4 = frame/shadow color; each is `& $00F0` (a color index in bits 4..7) then `asl a` → a 32-byte offset into the 512-byte Get640Colors 8x8-pattern table.
- pen: two states in one path — the FRAME/BOTTOM pen {width 1(320)|2(640), height 1} and the SHADOW-RIGHT pen {width 2(320)|4(640), height 1}.
- fixed corner-clip offsets: bottom stroke start = `x1 + 5`; right stroke end = `y1 + 4` (both constant, mode-independent).

## INVARIANTS
- L-BRACKET, RIGHT + BOTTOM ONLY: the decoration covers exactly two of the box's four edges — the right and the bottom — never the top or left, encoding a fixed top-left light source. [channel: side-effect — screen pixels]
- CORNER-CLIP OFFSETS ARE WHAT MAKE IT A SHADOW: the bottom stroke starts at `x1+5` (5px inset from the left corner) and the right stroke ends at `y1+4` (4px below the top corner), so neither far corner is filled — the two clipped corners are what read as an OFFSET drop shadow rather than a plain double frame. [channel: internal geometry -> side-effect]
- MODE-SCALED PEN (320 = half of 640): every pen dimension doubles from 320 to 640 (frame 1->2, shadow 2->4) via the `inx` / `inc a`+`asl a` widening keyed on the master-SCB 640 bit, holding the shadow's visual weight constant across the 2:1 horizontal pixel aspect. [channel: internal — mode-conditional]
- WIDTH-vs-HEIGHT ANISOTROPY: the pen is resized (WIDTH only) between the two strokes, so the horizontal bottom edge (thickness = pen HEIGHT = 1, always thin) and the vertical right edge (thickness = pen WIDTH = 2/4, heavy) come from a single width change with height fixed at 1. [channel: side-effect — screen pixels]
- ONE SHARED PEN PATTERN: a single `_SetPenPat` (colorTable[4]) precedes `_FrameRect` and is never reset, so the frame and both shadow strokes render in the same color — the shadow is a thickness effect, not a distinct hue. [channel: internal]
- CONTINUOUS PEN PATH: one `_MoveTo` then two `_LineTo` with no re-position — the pen position carries from the bottom-right corner straight into the right stroke, so the corner pixel is shared and the path never lifts. [channel: internal]
- RESERVED MARGIN == SHADOW THICKNESS: `ClearResult` pre-shrinks `<Rect` by exactly the shadow pen thickness (`x2 -= 2/4` = the right-stroke width; `y2 -= 1` = the bottom-stroke height), so frame + shadow land inside the original `PopUpRect` without overflow. [channel: side-effect — <Rect]

## IMPROVEMENT
none

## EVIDENCE
`GSToolbox/MenuMgr/popupproc.asm` (GS/OS 6.0.1 Menu Manager, pop-up control defproc). Label-cited, source-verified (CR-terminated source — labels are authoritative, line numbers omitted):
- `DrawPopUpBox PROC` — THE primitive: `jsr ClearResult`; `_SetPenSize` width {1|2 via `ldx #1`/`inx`} x height 1; the `SelfMod2*` `_SetPenPat` from `lda [<word1],y` (y=4) `and #$00F0 / asl a`; `PushPtrToRect` + `_FrameRect`; then the shadow point pushes (`ldy <Rect+x2 / phy`, `<Rect+y1 clc adc #4`, `<Rect+y2`, `<Rect+x1 clc adc #5`) feeding `_MoveTo` / `_LineTo`; the `lda #1 / (inc a) / asl a` pen-widen + second `_SetPenSize` / `_LineTo`.
- `ClearResult PROC` — `_GetMasterSCB / and #$0080 -> sta <word7`; `MoveRect` PopUpRect -> `<Rect`; `dey dey` (and `dey dey` again in 640) shrinks `Rect+x2`; `dec <Rect+y2` with the "adjust for bottom drop shadow" comment; `_InsetRect` + `_FillRect` interior with the `colorTable[0] & $00F0` Get640Colors pattern.
- Field equates `y1 equ 0 / x1 equ 2 / y2 equ 4 / x2 equ 6` (Rect = {top, left, bottom, right}).
- `do_draw PROC` — the CDEF draw-message caller: `notInvisible` does `_GetMasterSCB / and #$0080 / sta <mode`; `jsr SetupColorTable` -> `word1`; `NoTitle jsr DrawPopUpBox  ; draw pop-up box and drop shadow`.
- `PushPtrToRect PROC` — pushes a long pointer to the direct-page `<Rect` for the QuickDraw calls.
The 26-Sep-90 DAL changelog note ("Now uses Get640Colors instead of having our own copy of color_patt (512 bytes)") confirms the color->pattern table is the shared 16-entry / 32-byte-per-color Get640Colors table.

## PROVENANCE
GS/OS 6.0.1 Menu Manager (`GSToolbox/MenuMgr/popupproc.asm` — pop-up control defproc, `DrawPopUpBox`). Apple 1988-92. occ. 1 (NEW; PASS-2 Toolbox DEPTH re-walk 2026-07-07 — the pop-up defproc's box-and-drop-shadow renderer, not captured by the sparse first pass). Cross-refs: `prim.graphics.pattern_synth` (the Get640Colors color->8x8-pattern selection this shares), `prim.graphics.nested_inset_frame` (the sibling multi-ring `FrameRect`+`InsetRect` bevel in the Alert/Dialog path), `prim.graphics.clip_aware_border` (the general framed-border relative), `prim.graphics.default_button_emphasis` (the SQUARE-bold sibling in ControlMgr `defprocs.asm simp_draw` strokes the identical right+bottom two-segment MoveTo/LineTo drop shadow — the technique recurs in >1 source location, with this primitive as its canonical home).
