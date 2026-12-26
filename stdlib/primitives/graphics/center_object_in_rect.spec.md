# prim.graphics.center_object_in_rect — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.graphics.center_object_in_rect`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `graphics/`

> Owned-redrawn distillation (GS/OS 6.0.1 Menu Manager pop-up CDEF + Control Manager def procs). No Apple code copied.
> ROLE: Place a fixed-size object — an icon glyph, a grow-box / scroll arrow, or a text string (width = _StringWidth, height = fontInfo.ascent) — inside a destination rect by computing `rect.lo + (rectExtent - objExtent)/2` per axis. One shared half-gap formula backs a TRUE-CENTER policy with a won't-fit guard (center_hor / drawtitle / draw_icon: bail via carry-clear or a skip branch when the object is bigger than the rect) and a JUSTIFY-OFFSET policy (CheckForIcon: the horizontal pen is advanced / backed by objWidth+2 per the justify bit while the vertical axis stays centered). Folds `prim.graphics.center_in_rect_fit`.

## ALGORITHM
The primitive turns a destination rect and a fixed-size object into a placement coordinate. The core is one per-axis half-gap: `gap = rectExtent - objExtent` (where rectExtent = hi - lo, i.e. `y2-y1` or `x2-x1`), `halfGap = gap >> 1` (an UNSIGNED right shift — `ror a` with carry pre-cleared, or `lsr a`, truncating toward zero), then `coord = rect.lo + halfGap`. Two placement policies share that math:

1. TRUE CENTER, with a FIT GUARD. `center_hor` (ControlMgr) centers the object horizontally: it subtracts the object width from the box width with the borrow live, and if the object is WIDER than the box the subtraction borrows (carry clear) and the routine bails at `exit` — returning carry CLEAR as a won't-fit signal — before ever emitting a coordinate; on success it halves the gap, adds `rect.x1`, stores the new `rect.x1`, and returns carry SET. `drawtitle` centers a button title VERTICALLY the same way, using `fontInfo.ascent` as the object height and branching to `ck_dimm` (skip drawing) on the won't-fit borrow; because it centered the ascent-tall box it then ADDS the ascent back so the returned Y is the text BASELINE for `_DrawString`. `draw_icon` centers an icon glyph vertically against `rect2.y2` (the icon height) with a `bcc dontFit` guard, pairing with a prior `center_hor` call for the horizontal axis (grow box, scroll arrow).

2. JUSTIFY OFFSET. `CheckForIcon` (MenuMgr pop-up CDEF) centers the result-box icon VERTICALLY with the identical `(rectHeight - iconHeight)/2` formula (`ror a`), but places it HORIZONTALLY by the control's justification bit rather than centering: left / default advances the pen `xCoord + iconWidth + 2`; right-justify backs it up `xCoord - iconWidth - 2`. The two axes are independent — one centered, one justified.

Mode adaptation is delegated, not duplicated here: `CheckForIcon` doubles the icon width (`asl a`) when the SHR/640 mode flag (`Word7`) is set and forces the final X even (`lsr a / asl a`) for 640-mode dither alignment; the ControlMgr def procs pick their 320-vs-640 metrics off the control record's `GraphicsMode` field (`ldy #GraphicsMode` / `lda [<data],y` → 320 or 640?), NOT via `HalfIf320` / `_GetMasterSCB`. `HalfIf320` (the Scrap / StdFile idiom) and `_GetMasterSCB` (ControlMgr core, not these def procs) are the other-manager forms of the same mode idiom — all folded into `prim.graphics.mode_adaptive_coord_scale` and referenced from this primitive.

## DATA MODEL
- rect: QuickDraw `{x1,y1,x2,y2}` destination box (top-left / bottom-right); rectExtent per axis = `x2-x1` or `y2-y1`.
- object extent: `objWidth`, `objHeight` — from a QDIcon record (`oQDIconWidth` / `oQDIconHeight`), a control's 0-origin `rect2` (arrow / grow-box size: `rect2.x2` = width, `rect2.y2` = height), or font metrics (`_StringWidth` as width, `fontInfo.ascent` as height).
- justification: a 1-bit flag (`FRightJustifyResult` / `ctlFlag` bit `$0001`) selecting left vs right in the justify-offset policy.
- result: a coordinate (X and/or Y) — RETURNED in a register, written back into a rect field (`center_hor` stores `rect.x1`), or pushed as a `_DrawIcon` / `_MoveTo` argument. No manager or QuickDraw global is mutated.
- fit flag: the C (carry) flag — carry SET = object fits (placed), carry CLEAR = won't fit (caller bails).

## INVARIANTS
- HALF-GAP AT rect.lo: `coord = rect.lo + (rectExtent - objExtent) >> 1` per axis; the shift is unsigned / truncating (`ror a` with carry cleared, or `lsr a`). The object lands at the rect origin plus half the slack. [channel: input (rect, objsize) -> output (coord)]
- FIT GUARD VIA THE SUBTRACTION BORROW: `rectExtent - objExtent` is tested by carry; an object bigger than the rect borrows (carry clear) and the fit-checked variants BAIL rather than emit a negative gap — `center_hor` returns at `exit`, `drawtitle` branches to `ck_dimm`, `draw_icon` to `dontFit`. The lone exception is the `simp_draw` horizontal title center, which halves the (possibly borrowed) gap with no test — so the borrow guard is a per-variant policy, not a universal one. [channel: side-effect (early-out / no draw)]
- CARRY = FIT/RESULT CONTRACT: `center_hor` returns carry SET on success and carry CLEAR on won't-fit, so callers branch on placement success without re-measuring. [channel: output (status flag)]
- TEXT BASELINE OFFSET: the string variant (`drawtitle`) centers the ASCENT-tall box, then adds `fontInfo.ascent` back, so the returned Y is the DrawString BASELINE, not the glyph top. [channel: internal]
- JUSTIFY POLICY KEEPS THE VERTICAL CENTER: in `CheckForIcon` the horizontal axis is a justify-driven pen offset of `±(objWidth+2)` (NOT a center) while the vertical axis still uses the shared `(rectHeight - objHeight)/2` center — the two axes are computed independently. [channel: input (justify bit) -> output (x placement)]
- PURE GEOMETRY, NO STATE: the computation reads only the rect and the object's size and yields a coordinate; it mutates no manager / QuickDraw global — the consuming `_DrawIcon` / `_DrawString` / `_MoveTo` belongs to the caller, outside this primitive. [channel: internal]

## IMPROVEMENT
none

## EVIDENCE
- MenuMgr `popupproc.asm` **CheckForIcon** (PROC export): vertical center `lda >Rect+y2,x / sec / sbc >Rect+y1,x` (rectHeight), `ldy #oQDIconHeight / sec / sbc [<TheIconRef],y / clc / ror a` (half-gap), then `lda >Rect+y1,x / clc / adc` → yCoord; horizontal justify at `@In320` — left `tya / clc / adc <xCoord / adc #2`, `RightJust` `lda <xCoord / sec / sbc / sbc #2`; SHR width doubling `tya / asl a / tay` gated by `lda >Word7,x / beq @In320`; 640-dither even-X fixup `lda 3,s / lsr a / asl a / sta 3,s`.
- ControlMgr `defprocs.asm` **center_hor** (proc EXPORT): `lda <rect+x2 / sec / sbc <rect+x1 / sec / ldy #rect2+x2 / sbc [<data],y / bcc exit` (won't-fit → carry clear) `/ lsr a / clc / adc <rect+x1 / sta <rect+x1`, then `sec` at `exit` (fit-OK flag).
- ControlMgr `defprocs.asm` **drawtitle**: `lda <rect+y2 / sec / sbc <rect+y1 / ldy #fontInfo+ascent / sbc [<data],y / bcc ck_dimm / lsr a / clc / adc <rect+y1 / clc / adc [<data],y` (add ascent) `/ tay` → baseline Y passed to `set_penpos` / `_DrawString`.
- ControlMgr `defprocs.asm` **draw_icon** (EXPORT): same vertical center against `rect2+y2` (icon height) with `bcc dontFit` and the 21-Apr-91 negative-top `sec` fixup; horizontal supplied by a prior `center_hor` call (grow box `jsr center_hor` L~1589; scroll arrow L~2615).
- ControlMgr `defprocs.asm` **simp_draw** (proc EXPORT), the *Center title horizontally* block: `_StringWidth` (title width left on the stack), then `lda <rect+x2 / sec / sbc <rect+x1` (button width) `/ sbc 1,s` (less string width) `/ lsr a / clc / adc <rect+x1 / tax` → X start handed to `drawtitle`. This horizontal string center halves the gap UNGUARDED — no borrow / fit test — unlike the fit-checked vertical `drawtitle` and `center_hor` centers.
- Recovered by the PASS-2 Toolbox DEPTH re-walk; source-line-verified against the labels above. Folds `prim.graphics.center_in_rect_fit` (the `center_hor` / `drawtitle` horizontal-and-vertical fit-centering) into this object-placement primitive.

## PROVENANCE
GS/OS 6.0.1 Menu Manager (`popupproc.asm`, the pop-up menu CDEF) + Control Manager (`defprocs.asm`, the standard control def procs). Apple 1988-92 (Steven Glass / Harry Yee / DAL change bars, 1988-1991). occ. 1 (NEW; PASS-2 Toolbox DEPTH re-walk 2026-07-07 — the fixed-object centering shared by the pop-up result-box icon, button titles, and grow-box / scroll arrows; the sparse first pass filed the two halves separately). Cross-refs: `prim.graphics.mode_adaptive_coord_scale` (the `HalfIf320` / `asl`-on-`Word7` mode doubling that preps objWidth), `prim.graphics.center_in_rect_fit` (FOLDED IN).
