# prim.graphics.nested_inset_frame — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.graphics.nested_inset_frame`
**TAGS:** `{level: hi-behavior, form: spec-only}`  **DOMAIN:** `graphics/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 Window Manager). No Apple code copied.
> ROLE: The alert/dialog window defproc's multi-ring beveled-border renderer — draws a window frame as THREE concentric strokes (outer / middle / inner) from one repeated idiom {select this ring's solid color from a window-color-table field, set a mode-scaled pen size, FrameRect the current working RECT, then InsetRect that RECT inward by exactly the pen just used so the next ring nests immediately inside}. Each ring's color is data-driven (per-window color table), each ring's pen width is derived from the Window Manager's `lineW` global and re-scaled for 320- vs 640-mode. It is the multi-ring generalization of the single-stroke document-window frame (`drawWhole`).

## ALGORITHM
Dispatched as the alert-window defproc's "draw the frame" message (taskTable slot 0 → `alertDraw`). Setup: latch the window's `wFrame` flags (record the `F_HILITED` bit), resolve the window's color table via `setcolorptr` (see INVARIANTS), then compute the frame RECT in local coordinates via `getLocalRect` into `w_rect`. The border is then laid down as THREE unrolled passes of the same stroke-then-inset idiom:

- **Pass 1 (outer ring).** `setoutline` with field `FRAME_CLR` selects the outer color and installs a solid pen pattern. Pen WIDTH = `getLineSize` (returns the `lineW` global, = 1 in 320 / 2 in 640) then `inc a` (→ 2 in 320 / 3 in 640); the `screenMode` global is tested and, in 640 mode ONLY, `dec a` brings it back down (→ 2). Net outer pen = 2 wide × 1 high in both modes. That (width,height) pair is pushed twice — once as the `_SetPenSize` argument, once as the `_InsetRect` delta. `framerect` (`_FrameRect` on `w_rect`) strokes the ring; `_InsetRect` then shrinks `w_rect` inward by (2,1).

- **Pass 2 (middle ring).** `setoutline` with field `GROW_CLR+1`. Pen WIDTH = `getLineSize` then `asl a` then `inc a` (→ 3 in 320 / 5 in 640 — no `screenMode` branch, the `asl` already scales); HEIGHT = `inx` (→ 2). `_SetPenSize`, `framerect`, then `_InsetRect` shrinks `w_rect` inward by (3-or-5, 2).

- **Pass 3 (inner ring).** `setoutline` with field `INFOR_CLR+1`, then `framerect` — and NOTHING else. No `_SetPenSize` and no trailing `_InsetRect`: the inner ring is stroked with the MIDDLE ring's pen still in force, inside the twice-inset RECT.

Teardown: `unlockColor` releases the color table if it was a locked handle; return carry-clear (no error). The single-ring document-window frame (`drawWhole`) is the degenerate one-pass form of this same idiom (one `setoutline` + one `_SetPenSize` from `pushLineSize` + one `frameRect`).

## DATA MODEL
- **Window color table** (offsets, one word each): `FRAME_CLR`(0, frame outline) / `TITLE_CLR` / `BAR_CLR` / `GROW_CLR` / `INFOR_CLR` / `COLORSIZ`. The three rings pull from `FRAME_CLR`, `GROW_CLR`, `INFOR_CLR` respectively; the `+1` byte offset on the latter two selects the correct packed nibble.
- **`windColors`** (DP): resolved pointer to the live color table (handle-locked, direct pointer, or the `defWindClr` default), produced by `setcolorptr`.
- **`lineW`, `screenMode`** (Window Manager globals): base line width and the 320/640 mode flag that scale the per-ring pen sizes.
- **`w_rect`** (DP): the working frame RECT in local coords; consumed by `_FrameRect` and mutated in place by each `_InsetRect` so it becomes the nested rect for the next ring.
- **Pen state** (GrafPort): pen SIZE (set per ring, except the inner ring which inherits) and pen PATTERN (a solid 8×8 pattern chosen by the ring's 4-bit color index).

## INVARIANTS
- THREE RINGS FROM ONE INSET-STROKE IDIOM: outer/middle/inner are three unrolled passes of {`setoutline` → `_SetPenSize` → `framerect` → `_InsetRect`}; each `_InsetRect` shrinks `w_rect` by EXACTLY the pen (width,height) just used, so every ring nests immediately inside the previous stroke — producing a beveled, non-overlapping multi-ring border. [channel: side-effect (on-screen chrome)]
- PEN WIDTH IS MODE-SCALED, DERIVED FROM `lineW`: outer = `lineW`+1 with a 640-mode `dec` (net 2 in both modes); middle = 2·`lineW`+1 (3 in 320 / 5 in 640) with height forced to 2 (`inx`). The scaling is keyed on the `screenMode` global (outer) or the `asl` doubling (middle), never a hard-coded pixel count. [channel: internal]
- EACH RING'S COLOR IS DATA-DRIVEN PER WINDOW: `setoutline` masks a 4-bit solid-color index (`and #$00F0`) out of a distinct color-table field (`FRAME_CLR` / `GROW_CLR+1` / `INFOR_CLR+1`), doubles it, and installs the matching solid QuickDraw pattern via `_SetPenPat` — the frame's three colors come from the window's own color table, not from constants. [channel: input (color table) → side-effect (pen pattern)]
- INNER RING INHERITS THE MIDDLE PEN: the third pass issues neither `_SetPenSize` nor a trailing `_InsetRect`; it strokes with the middle ring's (2·`lineW`+1, 2) pen inside the already twice-inset RECT. [channel: internal]
- COLOR-TABLE LOCK/UNLOCK BRACKET: `setcolorptr` resolves `wcolor` (handle → set the `$8000` lock bit + dereference; direct pointer → use as-is; NIL → fall back to `defWindClr`) on entry, and `unlockColor` MUST clear the lock on exit — the three passes run entirely inside that bracket. [channel: side-effect (Memory Manager handle state)]

## IMPROVEMENT
none

## EVIDENCE
`WDefProc.asm` (GS/OS 6.0.1 Window Manager defproc), source-line-verified against the CR-terminated original by LABEL:
- `taskTable` slot 0 → `DC.W alertDraw` (the defproc "draw frame" message entry).
- `alertDraw` PROC: latches `wFrame`/`F_HILITED`; `jsr setcolorptr`; `jsr getLocalRect`; then the three unrolled passes.
- Pass 1: `ldy #FRAME_CLR` / `jsr setoutline`; `jsr getLineSize` / `inc a` (Apple comment "Width = 2 in 320, 3 in 640") / `ldy #screenMode` / `beq ok100` / `pla` / `dec a` (comment "Width = 2 in 640") / `_SetPenSize` / `jsr framerect` / `_InsetRect`.
- Pass 2: `ldy #GROW_CLR+1` / `jsr setoutline`; `jsr getLineSize` / `asl a` / `inc a` (comment "Width = 3 in 320, 5 in 640") / `inx` / `_SetPenSize` / `jsr framerect` / `_InsetRect`.
- Pass 3: `ldy #INFOR_CLR+1` / `jsr setoutline` / `jsr framerect` (no `_SetPenSize`, no `_InsetRect`) / `jsr unlockColor` / `clc` / `rts`.
- `setoutline` PROC: `lda [<windColors],y` / `and #$00F0` ("Solid color for line only") / `asl a` / `SelfMod2Low adc #$7777` + `SelfMod2High pea $7777` (self-modified pointer to the solid-color pattern) / `_SetPenPat`.
- `framerect` PROC: `jsr pushrect` (pass `@w_rect`) / `_FrameRect`.
- `getLineSize` PROC: `ldy #lineW` / `lda [<globals],y` (width) / `ldx #1` (height).
- Color-table equates: `FRAME_CLR equ 0` / `GROW_CLR` / `INFOR_CLR` / `COLORSIZ`.
- `setcolorptr` PROC (handle-lock / pointer / `defWindClr` NIL-fallback) and `unlockColor` PROC (the lock/unlock bracket).
- Cross-ref: `drawWhole` (the single-ring document-window frame — one `setoutline` + `pushLineSize`/`_SetPenSize` + `frameRect`) is the one-pass degenerate of this idiom.
(Recovered by the PASS-2 Toolbox DEPTH re-walk; source-label-verified — the sparse first pass missed the alert defproc's multi-ring frame.)

## PROVENANCE
GS/OS 6.0.1 Window Manager (`GSToolbox/WindMgr/WDefProc.asm`, `alertDraw` defproc + `setoutline`/`getLineSize`/`framerect`/`setcolorptr`). Apple 1988-92. occ. 1 (NEW; PASS-2 Toolbox DEPTH re-walk 2026-07-07). Cross-refs: `prim.hi.window_frame_geometry` (`docRgns` — accretes the frame REGION whose bounds this strokes), `prim.hi.frame_control_factory` (the chrome controls drawn within), and `drawWhole` (single-ring document frame = the one-pass form).
