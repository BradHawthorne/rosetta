# prim.hi.axis_constrained_drag_slop — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.hi.axis_constrained_drag_slop`
**TAGS:** `{level: hi-behavior, form: spec-only}`  **DOMAIN:** `hi/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 Control Manager, scroll-bar defproc). No Apple code copied.
> ROLE: The Control Manager's default indicator-drag SETUP for scroll bars — given a scroll bar whose thumb (indicator) is about to be dragged, it builds the `_DragRect` parameter block so the drag outline can only slide ALONG the trough's axis, is hard-clamped to the page-region track, and SNAPS BACK (returns zero delta) the moment the pointer wanders outside a generous, direction-dependent slop margin. It derives both the hard limit rect and the loose slop rect from the SAME page-region rect by insetting it in opposite directions, and it locks the drag to one axis by orientation. Feeds `_DragRect`; the returned delta drives the thumb reposition/re-value.

## ALGORITHM
`setup_drag` is the default handler the Control Manager runs for the `thumbCntl` message when a scroll bar's own defproc declines to compute its own drag parameters (the delegation return value is zero ⇒ "do the default"). It fills the `limit_blk` DragRect parameter block, then the caller (`call_drag`) issues `_DragRect`.

1. **Drag outline pattern.** `setupcolor` fetches the control's color table; read `PageRgnColor`; `set_patt` builds the page-region-derived drag pattern from that color/dither (NOT a hardcoded gray) and returns its pointer as Y = low word, X = high word. `tya`/`sta` writes the low word into `drag_patt`, then `iny iny`/`txa`/`sta` writes the high word into `drag_patt+2` — `drag_patt` therefore holds the FULL 4-byte pattern pointer (matching DATA MODEL), not a control handle.
2. **Clone the track twice.** Dereference the control handle and copy its `PageRegion` rect (the trough) into TWO slots of the param block, high word to low (`lop3` → `slop_rect`, `lop4` → `bound_rect`). Both rects START equal to the page-region track.
3. **Hard limit rect (`bound_rect`).** `InsetRect(bound_rect, vert_pen, 1)` — POSITIVE insets SHRINK the trough inward by the frame pen width and one pixel. This becomes `_DragRect`'s limitRect: the hard bound the thumb outline may travel within.
4. **Slop rect (`slop_rect`).** `InsetRect(slop_rect, <horiz slop>, <vert slop>)` with NEGATIVE amounts, so the rect GROWS OUTWARD into a snap-back margin. The magnitudes are read off `CtlFlag & DIR_SCROLL`:
   - Vertical scroll bar (DIR_SCROLL clear): horizontal slop 25px (`$FFE7`), vertical slop 50px (`$FFCE`).
   - Horizontal scroll bar (DIR_SCROLL set): horizontal slop 80px (`$FFB0`), vertical slop 16px (`$FFF0`).
   - The ALONG-axis slop is large (50 / 80), the PERPENDICULAR slop small (25 / 16).
   - **640-mode doubling:** if `GraphicsMode` ≠ 0 (640), the HORIZONTAL slop word on the stack is doubled (`asl`) before `_InsetRect`, so the PHYSICAL slop distance is resolution-independent (640 has 2× horizontal pixel density).
5. **Axis lock (`axis_param`).** Re-read `CtlFlag & DIR_SCROLL` and store the `_DragRect` axis word: **2** for a vertical scroll bar (movement constrained to the vertical axis), **1** for a horizontal scroll bar (constrained to horizontal). Perpendicular pointer motion then never translates the thumb.
6. **Drive the drag.** `get_dragrect` first dispatches the `calcCRect` message so the control's own defproc may compute the drag rect; only if the defproc declines (returns 0) does it fall back to the default — copying the `Thumb` rect (indicator) or, for a whole-control drag, `CtlRect` into `drag_rect`. `call_drag` then pushes `{action=0, drag_patt, start xrat/yrat, drag_rect, bound_rect, slop_rect, axis_param}` and calls `_DragRect`. A nonzero delta is handed to `posCntl` to reposition/re-value the indicator; zero delta (pointer left the slop rect, or no move) ⇒ nothing changes.

## DATA MODEL
`limit_blk` — the DragRect parameter block laid out contiguously in the defproc data area (`equates.asm`):
- `action_proc` (4 bytes) — DragRect action proc; 0 = none.
- `bound_rect` (8 bytes) — DragRect **limitRect**: hard travel limit = `PageRegion` inset INWARD by (`vert_pen`, 1).
- `slop_rect` (8 bytes) — DragRect **slopRect**: snap-back margin = `PageRegion` grown OUTWARD by the directional slop.
- `axis_param` (2 bytes) — DragRect **axis flag**: 1 = horizontal-only, 2 = vertical-only.
- `drag_patt` (4 bytes) — pointer to the page-region-derived drag pattern (`set_patt` builds it from `PageRgnColor`; low word written from Y, high word from X).
- `drag_rect` (8 bytes) — the rect actually dragged (the `Thumb` rect, filled by `get_dragrect`).
- `CtlFlag & DIR_SCROLL` (`$0010`): 0 = vertical scroll bar, 1 = horizontal (`equates.asm` L254).
- `GraphicsMode`: 0 = 320, nonzero = 640 (doubles the horizontal slop).
- `vert_pen` (`equates.asm` L328): width of the trough's vertical frame lines; the inward inset for `bound_rect`.

## INVARIANTS
- TWO RECTS FROM ONE TRACK: `bound_rect` and `slop_rect` both start as clones of the SAME `PageRegion` rect, then are inset in OPPOSITE directions — `bound_rect` shrunk inward (positive inset ⇒ hard limit), `slop_rect` grown outward (negative inset ⇒ loose snap-back margin). [channel: internal]
- AXIS LOCKED TO ORIENTATION: `axis_param` = 2 (vertical) for a vertical scroll bar, 1 (horizontal) for a horizontal one, so the dragged outline may translate ONLY along the trough axis; perpendicular pointer motion never moves the thumb. [channel: input (CtlFlag) → output (drag axis constraint)]
- DIRECTIONAL, ASYMMETRIC SLOP: the along-axis slop is large (50 / 80px) and the perpendicular slop small (25 / 16px); when the pointer leaves `slop_rect`, `_DragRect` returns a zero delta and the thumb snaps back to its start position. [channel: side-effect (snap-back on slop exit)]
- 640-MODE HORIZONTAL DOUBLING: in 640 mode the horizontal slop word is doubled (`asl`) before `_InsetRect`, keeping the PHYSICAL slop distance independent of the 320/640 horizontal pixel density. [channel: internal]
- DELEGATION-GATED DEFAULT: `setup_drag` runs only when the control's own `thumbCntl` defproc message returns "do default" (a nonzero return makes `call_drag` skip the setup); a custom CDEF may supply its own `limit_blk` instead. [channel: internal]

## IMPROVEMENT
none

## EVIDENCE
ControlMgr `defprocs.asm` `setup_drag proc EXPORT` (label at ~L3058): `setupcolor` + `PageRgnColor`/`set_patt` build the drag pattern into `drag_patt` (L3063-3075); `lop3` clones `PageRegion` → `slop_rect` and `lop4` clones `PageRegion` → `bound_rect` (L3081-3107); `pushbound_rect`/`pushVvert_pen`/`pea 1`/`_InsetRect` shrink the bound rect (L3112-3115); `pushslop_rect` then the direction split `ldy #$FFCE`/`ldx #$FFE7` (vertical, 50/25) vs `ldy #$FFF0`/`ldx #$FFB0` (horizontal, 16/80) gated on `and #DIR_SCROLL / beq store2` (L3120-3133); the 640 doubling `lda 3,s / asl a / sta 3,s` under `GraphicsMode` (L3137-3145); `axis_param` set to 2 (vertical) / 1 (horizontal, `dex`) gated on `and #DIR_SCROLL / beq store1` (L3150-3159). Consumer in `ControlMgr.asm`: the default-indicator-drag path `pushlimit_blk` → `thumbCntl` CMDispatch → `bne call_drag` else `jsr setup_drag`, then `call_drag` builds `_DragRect` from `bound_rect`/`slop_rect`/`axis_param` (L3306-3333). Param-block layout in `equates.asm`: `limit_blk`/`action_proc`/`bound_rect`/`slop_rect`/`axis_param`/`drag_patt`/`drag_rect` (L343-349); `DIR_SCROLL equ $0010` (L254); `vert_pen` (L328). Helpers `pushslop_rect`/`pushbound_rect`/`pushlimit_blk`/`enter470` and `pushVaxis_param`/`pushVvert_pen`/`enter480` (`ControlMgr.asm` L5895-5949). (Recovered by the PASS-2 Toolbox DEPTH re-walk; source-line-verified against the CR-terminated originals — labels authoritative, line numbers approximate.)

## PROVENANCE
GS/OS 6.0.1 Control Manager (GSToolbox/ControlMgr — `defprocs.asm` scroll-bar defproc `setup_drag`, `ControlMgr.asm` default indicator-drag path, `equates.asm` `limit_blk` layout). Apple 1988-92. occ. 1 (NEW; PASS-2 Toolbox DEPTH re-walk 2026-07-07 — the sparse first pass captured the outer control-track loop but not the scroll-bar thumb's DragRect-block construction). Cross-refs: `prim.hi.control_track_loop` (the outer TrackControl loop that reaches the indicator-drag path), `prim.hi.viewport_scroll_model` (consumes the resulting delta via `posCntl`/`TaskScroll`), `prim.hi.feedback_outline_drag` (the Window Manager's analogous parameterized gray-outline drag engine).
