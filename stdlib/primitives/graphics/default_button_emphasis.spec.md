# prim.graphics.default_button_emphasis — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.graphics.default_button_emphasis`
**TAGS:** `{level: hi-behavior, form: spec-only}`  **DOMAIN:** `graphics/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 Control Manager, simple-button CDEF). No Apple code copied.
> ROLE: The Control Manager simple-button CDEF's "default button" emphasis ring. For a ROUND button whose CtlFlag bold bit (SB_BOLD) is set, GROW the button's enclosing rect outward and stroke a SECOND, larger-cornered rounded-rectangle frame concentric around the normal body frame — marking it as the dialog's default (Return-key) button. The square-corner sibling of the very same bold bit draws a drop shadow instead of a ring; a non-bold button draws neither. The ring lives OUTSIDE the control's CtlRect, so it is drawn on a temporary grown copy that is discarded before the title is laid out.

## ALGORITHM
After the simple-button CDEF (`simp_draw`) has filled the interior (state-indexed color) and stroked the body frame with the pen set to `vert_pen+1` wide x 1 tall and pen-pattern = `simpOutline`, it inspects `CtlFlag`: bit 0 (`SB_BOLD`, saved to `work`) selects "special outline", bit 1 (saved to `work+2`) selects square (2) vs round (0) corners. If `work` is zero it skips straight to the title; else it branches on `work+2`. A ROUND bold button takes the `roundBold` path:
1. `expandButt` GROWS the DP working `rect`: it pushes the mode-dependent vertical pen width (`vert_pen` via `pushVvert_pen`), forms the horizontal delta `dx = ~(pen+1)` (i.e. `-(pen+2)` in two's complement — note the `inc a` that would have made it `-(pen+1)` is commented out) and the vertical delta `dy = $FFFE = -2`, then `_InsetRect`s the rect by those NEGATED amounts so every edge moves OUTWARD.
2. `_FrameRRect` strokes the emphasis ring around the grown rect using a corner oval of **18 x 12** (320 mode) or **36 x 12** (640 mode) — width doubles with the horizontal pixel count, height stays 12 — which is LARGER than the body frame's own 13x8 / 26x8 oval, so the ring's rounded corners clear the button's corners. The still-current outline pen (`vert_pen+1` x 1) and `simpOutline` pen pattern stroke it; no new `SetPenSize`/`SetPenPat` is issued.
3. `CMsetrect` copies the control's true `CtlRect` back over the DP `rect`, discarding the temporary expansion so the downstream title-centering uses the real bounds; `_PenNormal` (at `skip1`) then restores the pen.

A SQUARE bold button (`work+2` != 0) takes the sibling path instead: a two-segment `MoveTo`/`LineTo` drop shadow along the right and bottom edges (widened by the vertical pen). Because the ring is stroked outside `CtlRect`, the CDEF's erase and extent paths re-run `expandButt` whenever `CtlFlag & SB_BOLD` so the vacated pixels and clip extent cover the ring.

## DATA MODEL
- `CtlFlag` (control record, `octlFlag`/`$10`): bit 0 = `SB_BOLD` (bold/default); bit 1 = corner style (0 round / 2 square). Read once, split into `work` (bold) and `work+2` (corner style).
- `vert_pen` (CM global, `ctl_font+4`): the mode-dependent width of vertical lines; source of BOTH the horizontal grow amount (in `expandButt`) and the stroke width. Distinct value for 320 vs 640.
- `simpOutline` (color index 0): the outline pen pattern shared by the body frame and the emphasis ring.
- `rect` (DP scratch, mutable): the working rect `expandButt` grows; `CtlRect` (control record, immutable) is the source restored by `CMsetrect`.
- corner ovals (width x height, px): body frame 13x8 (320) / 26x8 (640); emphasis ring 18x12 (320) / 36x12 (640) — width scales with horizontal resolution, height fixed at 12.

## INVARIANTS
- RING IS DRAWN OUTSIDE CtlRect, ON A GROWN COPY: `expandButt` `_InsetRect`s the DP `rect` by NEGATED amounts (`dx = -(vert_pen+2)`, `dy = -2`) so every edge moves outward; the ring is stroked on that grown rect and the control's own `CtlRect` is never mutated (`CMsetrect` restores the DP scratch before the title). [channel: side-effect (DP rect scratch; screen pixels outside the control's declared bounds)]
- EMPHASIS ONLY FOR ROUND+BOLD; SQUARE+BOLD IS A DROP SHADOW: `SB_BOLD` is necessary but the corner-style bit routes it — round (0) => ring, square (2) => drop shadow, non-bold => nothing drawn. [channel: input (CtlFlag) -> output (chrome variant selected)]
- RING CORNER OVAL IS LARGER THAN THE BODY FRAME'S AND MODE-SCALED: ring oval 18x12 / 36x12 vs body 13x8 / 26x8; the width doubles 320->640 while the height stays 12, keeping the ring concentric with corner clearance across both SHR modes. [channel: internal (mode-dependent geometry)]
- RING REUSES THE BODY OUTLINE PEN & PATTERN: the `roundBold` path issues no fresh `SetPenSize`/`SetPenPat` — it inherits the `vert_pen+1` x 1 pen and the `simpOutline` pattern set for the body frame; `_PenNormal` runs only afterward at `skip1`. [channel: side-effect (GrafPort pen state)]
- ERASE/EXTENT PATHS RE-EXPAND ON THE SAME BOLD BIT: any manager code that erases or clips the control re-runs `expandButt` when `CtlFlag & SB_BOLD` so the out-of-bounds ring pixels are covered and the extent is accounted for (the `_EraseRect` path and the simple-button special-case extent/visRect clamp). [channel: side-effect (erase coverage / clip extent consistency)]

## IMPROVEMENT
none

## EVIDENCE
`defprocs.asm` `simp_draw` PROC: `ldy #CtlFlag` read then `and #$0001`(bold)->`<work>` and `and #$0002`(round/square)->`<work+2>`; the special gate `lda <work / beq skip1` and corner split `lda <work+2 / beq roundBold`; `roundBold` = `jsr expandButt` then `_FrameRRect` with oval `ldx #18`(320)/`ldx #36`(640, gated on `GraphicsMode`) + `pea 12`, then `jsr CMsetrect`; the square drop-shadow sibling (`MoveTo`/`LineTo` off the `bne` before `roundBold`); the upstream body-frame oval 13/26x8 and `_SetPenSize` = `vert_pen+1` x 1 with `simpOutline` pen pattern. `expandButt` PROC (`defprocs.asm`): `jsr pushrect` + `jsr pushVvert_pen`; `pla / inc a / eor #$FFFF` forms the negated inset dx (the second `inc a` is commented out), `pea $FFFE` the dy=-2, `_InsetRect`. `pushVvert_pen` (`ControlMgr.asm`): `ldy #vert_pen / lda [<data],y / pha`. `CMsetrect` (`ControlMgr.asm`): `ldy #CtlRect+x2` copy loop `lop900` back into DP `<rect>`. `ControlMgr.asm` erase/extent: `and #1 / beq @skipButton / jsr expandButt` at the `_EraseRect` path, and the simple-button special-case (`CtlProc+2 and #$7FFF ... bne ok1` / `and #SB_BOLD / beq ok1 / jsr expandButt`) extent calc. Equates: `octlFlag`/`CtlFlag` = `$10`; `vert_pen` = `ctl_font+4`; `simpOutline` = 0. (Recovered by the PASS-2 Toolbox DEPTH re-walk; source-line-verified.)

## PROVENANCE
GS/OS 6.0.1 Control Manager (GSToolbox/ControlMgr — `defprocs.asm` `simp_draw`/`expandButt`, `ControlMgr.asm` `pushVvert_pen`/`CMsetrect`). Apple 1988-92. occ. 1 (NEW; PASS-2 Toolbox DEPTH re-walk 2026-07-07). Cross-refs: the sibling square-bold drop-shadow path (same `SB_BOLD` bit), the body-frame draw + interior fill in `simp_draw`, and the CDEF title-centering (`drawtitle`) that consumes the restored `CtlRect`.
