# prim.graphics.focus_ring_outline — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.graphics.focus_ring_outline`
**TAGS:** `{level: hi-behavior, form: spec-only}`  **DOMAIN:** `graphics/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 List Manager control defproc). No Apple code copied.
> ROLE: Paint (or erase) the bold "keyboard-focus" ring around the currently-targeted list control — a HEAVIER, OUTSET frame drawn OUTSIDE the control's ordinary 1-pixel border, extended rightward to swallow the list's OWNED scroll bar so the ring wraps the whole composite. The same routine both draws (black when the control is the active target) and erases (repaints in white when it loses the target), keyed on the control's FCtlActive flag, so activate/deactivate share one path. Pen weight and inset are mode-aware (2px in 640, 1px in 320). A focus affordance, not a data structure.

## ALGORITHM
Entry state: `cptr` points at the list control record and `cRect` (a direct-page rectangle) holds its enclosing bounds. Two eligibility gates fire first: (1) the high word of `ctlProc` must have its top bit set — i.e. this is an EXTENDED / super control, not a plain-pointer defproc — otherwise it cannot hold focus and the routine returns; (2) `ctlMoreFlags & FCtlCanBeActive ($4000)` must be set — a non-targetable list draws no ring. Both gates passed, the ring is built:

1. SAVE + EXTEND GEOMETRY. Push `cRect.x1` and `cRect.x2` (they will be mutated asymmetrically and restored from the stack later). In 320 mode (via `_GetMasterSCB` bit $0080 clear) nudge `x1` inward by 2. Then read the `ctlListBar` handle out of the list record, dereference it to the owned scroll-bar control record, read that record's `ctlRect.x2`, and store it as `cRect.x2` — the ring's right edge now sits at the scroll bar's right edge, not the list body's. In 320 mode pull that new `x2` back in by 1.
2. OUTSET. `_InsetRect(cRect, -2, -1)` — negative insets GROW the rect, so the ring is framed 2px out horizontally and 1px out vertically, clear of the control's normal border.
3. COLOR = FOCUS STATE. Set the 640-pen color to index 0 (black) via `_Set640Color`. Re-read `ctlMoreFlags`: if `FCtlActive ($8000)` is set the control IS the target — keep black. Otherwise override the pen to index $F (white) so the identical geometry ERASES a previously-drawn ring.
4. PEN + DRAW. Choose pen width from mode (2 in 640, 1 in 320), height always 1; `_SetPenSize`; `_FrameRect(cRect)` strokes the ring.
5. RESTORE. `_SetPenSize(1,1)`. Restore the vertical extent with a SYMMETRIC `_InsetRect(cRect, +2, +1)` (undoes the outset on y). Restore `x1`/`x2` from the two saved stack words — x is recovered from the stack (not the inset) precisely because it was mutated asymmetrically by the scroll-bar extend, which the symmetric inset cannot reverse.

Callers: `List_ChangeActivity` (the `ctlChangeActivity` message, #14 — "the activity bit in MoreFlags just changed") calls it on every activate/deactivate transition to draw-or-erase; `list_draw` (the `DrawCtl` #0 dispatch) calls it AFTER stroking the control's own 1-pixel base frame, so the focus ring overlays the plain border.

## DATA MODEL
- `cRect`: a bank-0 direct-page rectangle (the control's enclosing RECT); `pushcrect` passes its DP address to the toolbox. `x1`/`x2`/`y1`/`y2` are the four words.
- Control record fields read (offsets from `SuperEquates.asm`): `ctlProc` (long; top bit of the high word = extended/super-control tag), `ctlMoreFlags` (word: `FCtlActive $8000`, `FCtlCanBeActive $4000`), `ctlListBar` (handle to the owned scroll-bar control record, stored in the list control's extended tail; list record size = `CtlListBar+4`).
- The owned scroll bar: reached by dereferencing the `ctlListBar` handle to a control record and reading its `ctlRect.x2`.
- Color indices: 0 = black (focus on), $F = white (focus off / erase); both driven through `_Set640Color` regardless of screen mode.
- Mode discriminator: `_GetMasterSCB` bit $0080 = 640 mode; drives inset nudges (320 only) and pen width (640→2, 320→1).

## INVARIANTS
- ELIGIBILITY IS A TWO-GATE AND: the ring is drawn only for an EXTENDED control (`ctlProc` high-word top bit set) that is target-capable (`ctlMoreFlags & FCtlCanBeActive`). A plain-pointer defproc or a non-targetable list gets no ring and the routine returns untouched. [channel: input (control record) -> control-flow]
- ONE ROUTINE DRAWS AND ERASES, KEYED ON FCtlActive: with the pen pre-set to black, `FCtlActive` set keeps black (paint); clear overrides to white $F (erase by repainting the identical geometry). Activate and deactivate therefore share the single path and stay pixel-consistent. [channel: input (FCtlActive) -> output (screen pixels)]
- THE RING WRAPS THE COMPOSITE, NOT THE BODY: `x2` is re-pointed to the owned scroll bar's `ctlRect.x2` before framing, so the focus ring encloses list body + scroll bar as one unit. [channel: side-effect (screen pixels)]
- OUTSET, NOT OVERSTRIKE: the frame is `_InsetRect(-2,-1)` OUTWARD of the control bounds, so the focus ring sits outside the control's ordinary 1-pixel border rather than on top of it. [channel: side-effect (screen pixels)]
- ASYMMETRIC-X RESTORE VIA STACK, SYMMETRIC-Y RESTORE VIA INSET: `y1/y2` are recovered with the mirror `_InsetRect(+2,+1)`; `x1/x2` are recovered from the two `pei`-saved stack words because the scroll-bar extend mutated x in a way the symmetric inset cannot undo. On return `cRect` equals its entry value. [channel: internal (DP rect is caller state)]
- MODE-AWARE WEIGHT: pen width and the 320-only inset nudges are branched on `_GetMasterSCB` bit $0080 — the ring is 2px wide in 640, 1px wide in 320 (per the 24-Mar-91 change). [channel: input (master SCB) -> output (line weight)]

## IMPROVEMENT
none

## EVIDENCE
`listmgr.asm` (ListMgr): `DrawTheOutline` proc (label `DrawTheOutline`, ~L5165). Eligibility: `ldy #ctlProc+2 / lda [cptr],y / bpl @exit` (extended-control top-bit test) and `ldy #ctlMoreFlags / lda [cptr],y / and #$4000 ;fCtlCanBeTarget / bne @cont`. Save+extend: `pei <cRect+x2` / `pei <cRect+x1`, the `_GetMasterSCB … and #$0080` 320/640 branches (inc x1 / dec x2), `ldy #ctlListBar` deref to `cworkptr2` then `ldy #ctlRect+x2 / … / sta <cRect+x2`. Outset: `pea -2 / pea -1 / _InsetRect`. Color: `pea 0 / _Set640Color`, then `lda [cptr],y (ctlMoreFlags) / bmi @drawIt`, else `pea $f / _Set640Color`. Pen+draw: mode-derived `phx`(2 or 1)/`pea 1 / _SetPenSize`, `jsr pushcrect / _FrameRect`. Restore: `pea 1 / pea 1 / _SetPenSize`, `pea 2 / pea 1 / _InsetRect`, then `pla / sta <cRect+x1 / pla / sta <cRect+x2`. Callers: `List_ChangeActivity` (label ~L5156, `jsr DrawTheOutline`; header "control is being made active/inactive") and `list_draw` (label ~L6184; `jsr DrawTheOutline` at ~L6229, after the base `_FrameRect` at ~L6222). Flags/offsets from `ControlMgr/SuperEquates.asm`: `FCtlActive equ $8000`, `FCtlCanBeActive equ $4000`, `ctlProc ds.l 1`, `ctlMoreFlags ds.w 1`, `ctlRect ds.w 4`; `ctlChangeActivity equ 14`. `pushcrect` (label ~L6708) passes the DP address of `crect`. File header (24-Mar-91 DAL, ~L241-245) documents the 320-mode 1-pixel focus-frame change. (Recovered by the PASS-2 Toolbox DEPTH re-walk; label-verified against source.)

## PROVENANCE
GS/OS 6.0.1 List Manager (GSToolbox/ListMgr/listmgr.asm, `DrawTheOutline`). Apple Computer, 1988-92; the focus-frame form is credited in-source to Dave Lyons (DAL, 3-Dec-90 / 24-Mar-91 revisions). occ. 1 (NEW; PASS-2 Toolbox DEPTH re-walk 2026-07-07 — the sparse first pass captured the list's plain base frame but not the outset, target-keyed, scroll-bar-wrapping focus ring). Cross-refs: `prim.system.pointer_msb_variant_tag` / `prim.system.pointer_highbit_flags` (the `ctlProc` top-bit extended-control tag this routine gates on), `prim.hi.focus_ring_traverse` (advances WHICH control is the target; this primitive RENDERS that target), `prim.hi.deferred_activate_invalidate` (the invalidate-then-update sibling that defers redraw where this one draws inline).
