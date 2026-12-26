# prim.hi.control_autosize_from_content — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.hi.control_autosize_from_content`
**TAGS:** `{level: hi-behavior, form: spec-only}`  **DOMAIN:** `hi/`

> MODE-HI owned-redrawn distillation (GS/OS 6.0.1 Control Manager standard defprocs). No Apple code copied.
> ROLE: The standard-control self-sizing rule. When a control template leaves the bottom-right corner of its rectangle unspecified (the y2==0 sentinel), the control's own init defproc SYNTHESIZES the missing corner from content and font metrics: measure the title string, read the current font's ascent/descent, add a class-specific pad, and write back the derived right (x2) and bottom (y2). The template supplies the ORIGIN (x1,y1); the defproc supplies the EXTENT. One rule, three control classes (simple push button / check box / radio button), with two more variants folding in the same sentinel discipline — the Menu Manager pop-up defproc (both axes independently) and the Control Manager Picture CDEF (measuring a picture's intrinsic frame rect at 1:1, no scaling).

## ALGORITHM
The standard button/check/radio defproc's init verb falls through to a shared "set default sizes if needed" tail (`CalledByNewCtl`). It reads the control rect's bottom coordinate `ctlRect.y2`. If it is non-zero the template already fixed the frame, so the routine skips straight to color defaults (`init_clr`). If `ctlRect.y2` is zero — the "size me to fit" sentinel — it derives the whole far corner:

1. Read the current text font's metrics via `_GetFontInfo` (ascent, descent).
2. Measure the title string's pixel width via `_StringWidth`.
3. Base right edge = `ctlRect.x1 + titleWidth` (the left/top are taken verbatim from the template; only the far corner is computed).
4. Branch on control class. The selector is the X register — a control-type tag the standard defproc's DISPATCHER preloads before entering the shared init verb (`simp_proc` sets `ldx #$FFFF`, `check_proc` sets `ldx #0`, `radio_proc` sets `ldx #4`; documented by the `simp_init` IN: header). The init tail restores it (`plx / phx`) and takes `bmi do_simple` when X is negative ($FFFF = simple button); a non-negative X (0 or 4) falls through to the check/radio path. The branch does NOT test the control's ctlProc:
   - **Simple push button** (`do_simple`): `x2 = x1 + titleWidth + 30` (fixed horizontal pad so the label sits inside the button chrome); `y2 = y1 + (ascent + descent) + 6` (text height plus a leading pad).
   - **Check box / radio button**: fetch the mark glyph's width and height from the icon font (`get_csize` → `rect2`). `x2 = x1 + titleWidth + iconWidth + TITLE_SPACE` (a fixed gap between the mark and its label). Row height = `max(text height = ascent+descent, icon height)`; `y2 = y1 + that max` — no extra leading, so the row is exactly as tall as the taller of glyph vs. text and the mark is never clipped.
5. Write the synthesized `y2` (bottom) and `x2` (right) back into `ctlRect` (`store1`).

Between the two toolbox calls and each `ctlRect` access the routine re-dereferences the control handle (`jsr dereference`), because `_GetFontInfo`/`_StringWidth` may relocate the record on the heap. The same init tail (`init_clr`) also supplies a DEFAULT control color table when the template left `ctlColor` null — `butt_color` for a simple button, `check_color` for a check/radio — so a bare template yields a fully usable control.

The folded pop-up variant (Menu Mgr `do_init`) applies the identical sentinel PER AXIS: if `rect.y2==0` it accumulates `descent + B_LEADING + fontHeight + T_LEADING` onto `y1` for the bottom; if `rect.x2==0` it switches menu bars and calls `_CalcMenuSize` for the widest item, adds the title width (template `TitleWidth` if pre-set, else measured) plus a 22-pixel allowance when the down-arrow icon is drawn, onto `x1` for the right.

The folded Picture-control variant (Control Mgr Picture CDEF `do_init`, `pictureControl = $8D000000`) applies the same bottom-sentinel but measures a PICTURE rather than a title string. It first copies the template's `PicRef` into `ctlData`, then tests `ctlRect+4` (bottom): a non-zero bottom is trusted verbatim (`RectIsComplete`); a zero bottom means "size me to the picture". On that path it resolves the ref via `PushCtlData` → `ConvertToHandle`, which keys on the ref-flavor in `ctlMoreFlags` low 2 bits: flavor 1 (handle) is taken as-is, and any other value is loaded on demand as an `rPicture` resource (`_CMLoadResource`) — flavor 0 is documented invalid, NOT a live pointer pass-through — then it double-dereferences to the raw picture data. A GS QuickDraw II picture leads with a word `picSize` size header (`o_PicSize`, +0) followed by its frame rect (`o_PicFrame`, +2): top +2 / left +4 / bottom +6 / right +8. It computes `height = picFrame.bottom(+6) − picFrame.top(+2)` and writes `ctlRect.bottom = ctlRect.top + height`, then `width = picFrame.right(+8) − picFrame.left(+4)` and writes `ctlRect.right = ctlRect.left + width` — both ADDED to the template origin, so placement is preserved and only the extent is synthesized. Because the control rect is made exactly the frame's pixel dimensions, the later `do_draw` (`_DrawPicture` into `ctlRect`) renders at native 1:1 size with no scale factor. Unlike the pop-up, the single bottom-sentinel gates BOTH axes together (there is no independent width sentinel), and the measurement is one-shot at init — once bottom is non-zero the control is never re-measured.

## DATA MODEL
- **Template** (`simpleButtonTemplate` / radio / check / pop-up): supplies `ctlRect` with x1/y1 set and x2/y2 optionally left 0; a title reference; optional color table & key-equivalents; pop-up adds an optional pre-set `TitleWidth`.
- **NewCtlRecord**: `ctlRect{x1,y1,x2,y2}`; `ctlProc` — its high word's sign (tested at `CtlProc+2`) selects the CALLER path (`NewControl` → `CalledByNewCtl` vs `NewControl2` → `CalledByNewCtl2`), and its low 7 bits at `ctlProc+3` (`and #$007F`) drive optional-parameter presence and radio/check value handling; it does NOT select the autosize class branch (that is the dispatcher-preloaded X register, above). `ctlData` (title ref); `ctlColor` (color-table pointer, may be null).
- **DP scratch**: `fontInfo{ascent, descent, ...}` filled by `_GetFontInfo`; `rect2{x2=iconWidth, y2=iconHeight}` filled by `get_csize`.
- **Picture variant** (`PictureTemplate`, `PicRef` at template offset 26): the template supplies a `PicRef` (ptr / handle / resource) copied verbatim into `ctlData`; the ref flavor lives in the control record's `ctlMoreFlags` low 2 bits (0 = undefined, 1 = handle, 2 = resource). The measured **picture data** leads with a word `picSize` size header (`o_PicSize`, +0), then a `picFrame` Rect (`o_PicFrame`, +2) {top +2, left +4, bottom +6, right +8}; intrinsic size = `(bottom−top, right−left)`.
- **Sentinel**: `ctlRect.y2 == 0` (and, for the pop-up, `x2 == 0` independently) means "auto-size this axis". **Constants**: `+30` button horizontal pad, `+6` button vertical leading, `TITLE_SPACE` mark-to-label gap, `+22` pop-up arrow allowance, `T_LEADING`/`B_LEADING` pop-up leading (2/2).

## INVARIANTS
- **Y2-ZERO SENTINEL GATES AUTOSIZE**: only when `ctlRect.y2` is still 0 does the defproc synthesize the corner; a non-zero y2 (fully-specified template) is left untouched — the routine is idempotent on an already-sized control. [channel: input (template) -> internal]
- **ORIGIN FROM TEMPLATE, EXTENT FROM CONTENT**: x1/y1 are honored verbatim; only x2/y2 are derived (`x2 = x1 + contentWidth`, `y2 = y1 + contentHeight`). Autosize never moves the control's top-left. [channel: internal]
- **WIDTH = TITLE + CLASS PADDING**: width adds `StringWidth(title)` to x1, then a class-specific term — `+30` for a simple button, `+iconWidth+TITLE_SPACE` for a check/radio (mark glyph plus its gap). [channel: internal]
- **HEIGHT: BUTTON = TEXT+LEADING, CHECK/RADIO = MAX(TEXT,ICON)**: a simple button's height is `(ascent+descent)+6` leading; a check/radio's height is `max(text height, icon height)` with no added leading, so neither the label nor the mark glyph is clipped. [channel: internal]
- **RE-DEREFERENCE ACROSS TOOLBOX CALLS**: `_GetFontInfo` and `_StringWidth` may relocate the control handle, so the routine re-derefs the handle (`jsr dereference`) before each subsequent `ctlRect` write. [channel: side-effect (heap may move)]
- **COMPANION COLOR DEFAULT**: if the template left `ctlColor` null, the same init tail installs the class default table (`butt_color` / `check_color`); a supplied color table is preserved. [channel: side-effect (record fill)]
- **PER-AXIS SENTINEL (pop-up fold)**: the pop-up defproc auto-sizes x2 and y2 INDEPENDENTLY — either axis may be template-fixed while the other is derived; the right axis consults the Menu Manager (`_CalcMenuSize`) for the widest item. [channel: internal]
- **PICTURE FOLD: INTRINSIC 1:1, NO SCALING**: the Picture CDEF sizes `ctlRect` to exactly the picture's `picFrame` pixel dimensions (`bottom = top + picHeight`, `right = left + picWidth`), so `do_draw`'s `_DrawPicture` maps onto an equal-size destination — native size, never stretched or shrunk (the source change-comment states this explicitly). Here the single bottom-sentinel gates BOTH axes together (no independent width sentinel), and the measure is one-shot at init. [channel: side-effect (control rect + rendered pixels)]
- **PICTURE FOLD: REF-FLAVOR RESOLVED BEFORE MEASURE**: the `PicRef` flavor lives in `ctlMoreFlags` low 2 bits; `ConvertToHandle` uses flavor 1 (handle) directly and treats anything else as a resource, loading `rPicture` on demand (`_CMLoadResource`) — flavor 0 is documented invalid, so this is NOT a blanket ptr→handle coercion — before the frame rect is read. `do_draw` runs the identical resolution, so measure and draw agree on the same picture bytes. [channel: internal]

## IMPROVEMENT
none

## EVIDENCE
`GSToolbox\ControlMgr\defprocs.asm`, `simp_init` proc (EXPORT), `CalledByNewCtl` tail:
- Sentinel gate: `ldy #CtlRect+y2 / lda [<Ctlptr],y / bne init_clr`.
- Font + title measure: `jsr pushfontInfo / _GetFontInfo`, then `jsr dereference / pha / jsr PushStringPtr / _StringWidth / jsr dereference / pla`; base right via `ldy #CtlRect+x1 / clc / adc [<Ctlptr],y`.
- Class split on the dispatcher-preloaded control type in X (`simp_proc` `ldx #$FFFF` / `check_proc` `ldx #0` / `radio_proc` `ldx #4`): `plx / phx / bmi do_simple` (negative X = simple button).
- Simple button: `do_simple ... adc #30 / tax` (right), then `fontInfo+ascent (+descent) / adc #6` (bottom leading).
- Check/radio: `jsr get_csize` (icon into `rect2`); text-vs-icon height max via `ldy #rect2+y2 / cmp [<data],y / bcc ok1 / sta [<data],y`; `adc [<data],y (rect2+x2) / adc #TITLE_SPACE` (right).
- Store-back: `store1 ... ldy #CtlRect+y2 / sta [<Ctlptr],y ... txa / sta [<Ctlptr],y` (x2).
- Companion color default: `init_clr ... lda #butt_color ... lda #check_color`.

Folded sibling `prim.hi.control_autosize_geometry` — `GSToolbox\MenuMgr\popupproc.asm`, `do_init` PROC:
- Bottom axis: `lda <rect+y2 / bne BottomDefined`; `_GetFontInfo`; `adc #B_LEADING ... adc <fontHeight / adc #T_LEADING`; `adc <rect+y1 / sta <rect+y2` (with `T_LEADING equ 2` / `B_LEADING equ 2`).
- Right axis: `lda <rect+x2 / bne RightDefined`; `jsr setNewMenuBar / _CalcMenuSize`; title width from `PopUpTemplate.TitleWidth` (if set) else computed `oTitleWidth`, plus `oMenuWidth`, plus `+22` when `fDrawArrowIcon` set; `adc <rect+x1 / sta <rect+x2`.

Folded sibling `prim.hi.control_autosize_from_content` — `GSToolbox\ControlMgr\PicProc.asm`, `do_init` PROC (`pictureControl = $8D000000`; autosize path added 06 Nov 88 Steven Glass):
- PicRef → ctlData: `ldy #PictureTemplate.PicRef+2 ... ldy #NewCtlRecord.ctlData / sta [<ctlPtr],y`.
- Sentinel gate: `ldy #NewCtlRecord.ctlRect+4 / lda [ctlPtr],y / bne RectIsComplete`.
- Ref resolve: `pha / pha / jsr PushCtlData / jsr ConvertToHandle`, then handle double-deref into `ctlParam`; `ConvertToHandle` reads `ctlMoreFlags` low 2 bits (`cmp #1` handle, else `_CMLoadResource #rPicture`).
- Height: `ldy #6 / lda [ctlParam],y / sec / ldy #2 / sbc [ctlParam],y`, then `clc / ldy #NewCtlRecord.ctlRect / adc [ctlPtr],y / ldy #NewCtlRecord.ctlRect+4 / sta [ctlPtr],y`.
- Width: `ldy #8 / lda [ctlParam],y / sec / ldy #4 / sbc [ctlParam],y`, then `clc / ldy #NewCtlRecord.ctlRect+2 / adc [ctlPtr],y / ldy #NewCtlRecord.ctlRect+6 / sta [ctlPtr],y`; exit via `RectIsComplete` with A/X zeroed.
- Change-comment (Steven Glass, 06 Nov 88): if the control rect has 0 for bottom, the rect is calculated from the picture's frame rect, giving "a rect that has no scaling."
- Offsets confirmed in `CtlCustomEqus.asm`: `NewCtlRecord` `ctlRect` at record offset 8 (ds.w 4); `PictureTemplate.PicRef` at offset 26; `pictureControl equ $8D000000`.

All labels source-verified in the original GS/OS 6.0.1 source (CR-terminated; matched by label, not line number).

## PROVENANCE
GS/OS 6.0.1 Control Manager (`GSToolbox\ControlMgr\defprocs.asm`, `simp_init`) with the Menu Manager pop-up defproc fold (`GSToolbox\MenuMgr\popupproc.asm`, `do_init`) and the Control Manager Picture-CDEF fold (`GSToolbox\ControlMgr\PicProc.asm`, `do_init`; `pictureControl = $8D000000`, autosize path 06 Nov 88 Steven Glass). Apple 1988-92. occ. 2 (NEW; PASS-2 Toolbox DEPTH re-walk 2026-07-07). Merged (2026-07-07 FOLD): `prim.hi.control_autosize_from_content` — the `PicProc.asm` `do_init` picture-frame variant of the same zero-bottom sentinel (intrinsic 1:1 no-scale measure of the QuickDraw II `picFrame` + `ConvertToHandle` ptr/handle/resource ref-flavor normalization), owned-redrawn from the same source labels. Cross-refs: `prim.graphics.picture_record` (the QuickDraw II `picFrame` the picture fold measures), `prim.graphics.center_object_in_rect` (the fit/centering companion once the extent is known).
