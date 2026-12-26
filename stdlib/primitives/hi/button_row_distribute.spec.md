# prim.hi.button_row_distribute — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.hi.button_row_distribute`
**TAGS:** `{level: hi-behavior, form: spec-only}`  **DOMAIN:** `hi/`

> HI-behavior owned-redrawn distillation (GS/OS 6.0.1 Window Manager, AlertWindow). No Apple code copied.
> ROLE: The alert-button-row auto-layout engine. Given 1..3 button titles and the alert window's content width, it clamps EVERY button to ONE common width (the widest measured title, padded by a mode-dependent amount, then floored to a mode-dependent minimum) and distributes the leftover container width as (n+1) EQUAL gaps — one before each button and one after the last — yielding an evenly-spaced row of equal-width buttons. A separate flag (alertSpacingBit) swaps in a text-anchored placement instead of the even distribution.

## ALGORITHM
Runs in three passes over the compiled button-title list (max three titles, butt1/butt2/butt3):

1. FIND COMMON WIDTH (lop201). Walk the titles from last to first, `_StringWidth` each, keep the maximum in `widest`. Then PAD + FLOOR by video mode: read the master SCB mode bit (xxLocInfo); if 320 mode add 10 and floor to minWidth320 (30); if 640 mode add 20 and floor to minWidth640 (60). Store back into `widest` — this single value is the width of ALL buttons. (The same loop opportunistically records each title's first non-blank uppercased letter into ButtonChars for key-equivalent assignment; that is a separate primitive.)

2. COMPUTE THE GAP (lop202). Leftover = (windRect.x2 - windRect.x1) with `widest` subtracted once per button; if any subtraction borrows (`bcc done2`) the buttons do not fit and the gap is left at its pre-zeroed 0. Otherwise divide the leftover by (n+1) to get the uniform inter-button gap `TheWidth`, selected by button count: 1 button -> leftover >> 1 (÷2); 2 buttons -> `_UDivide` by 3; 3 buttons -> leftover >> 2 (÷4). (n+1 = 2, 3, 4 respectively — a leading gap plus one trailing gap.)

3. PLACE (lop204). First carve the vertical band: the button row is a fixed 13-pixel-tall strip a fixed 5-pixel margin above the content-rect bottom. Then run a left-to-right cursor: start the running right edge at 0; for each button x1 = runningRight + TheWidth, x2 = x1 + widest; hand (x1,y1,x2,y2) to NewControl2 as the button's bounds. Because every button is `widest` wide and every gap is `TheWidth`, the row is uniformly distributed. If alertSpacingBit ($20) is set, x1 is instead pinned per position to text-rectangle anchors, all read from awTextRect (leftmost -> text left = awTextRect+2; middle -> window right = awTextRect+6 (the text-rect x2), minus 2*widest minus 14; rightmost -> that SAME window right = awTextRect+6, minus widest), overriding the even gap for that button. Note the middle and rightmost buttons anchor off the identical awTextRect+6 value.

## DATA MODEL
- `widest` (word): the common button width; after pass 1 it is `max(maxTitleWidth + modePad, modeMin)`, shared by every button in the row.
- `TheWidth` (word): the uniform inter-button gap; pre-zeroed so a no-fit condition degrades to abutting buttons.
- `buttCount` (word): ZERO-RELATIVE button count (0 = one button, 1 = two, 2 = three); drives both the per-button subtract loop and the ÷2/÷3/÷4 divide selector.
- `butt1/butt2/butt3` (3 x long): the compiled title handles (max three buttons).
- `windRect` (RECT): the alert content rect; x2-x1 is the container width, reused as scratch for each button's bounds during placement.
- `xxLocInfo` (word): the captured master SCB; its mode bit selects the {pad, minimum} metric pair.
- mode metrics (equates): minWidth320=30, minWidth640=60, pad 320=+10 / 640=+20.
- `MaxButtStrg` (equate, =81): the compile-buffer cap on button-STRING length, consumed by the title-compile loop (lop200 -> compileStrg via `lda #MaxButtStrg`); it bounds title parsing only and does NOT participate in the 320/640 mode-metric selection.

## INVARIANTS
- ONE COMMON WIDTH FOR THE WHOLE ROW: every button is sized to a single `widest` = max(widest measured title + mode pad, mode minimum); no button is measured individually for placement. [channel: internal]
- EQUAL (n+1)-WAY GAP DISTRIBUTION: leftover = containerWidth - n*commonWidth is split into n+1 identical gaps (÷2 for 1 button via lsr, ÷3 for 2 via _UDivide, ÷4 for 3 via lsr lsr) — a leading gap on each button and one trailing gap, so the row is centered and evenly spaced. [channel: internal]
- NO-FIT DEGRADES TO ZERO GAP: `TheWidth` is zeroed before the fit test; if subtracting `widest` per button borrows (buttons wider than the window), the gap stays 0 and buttons abut rather than being pushed to a negative/overlapping spacing. [channel: side-effect]
- MODE-KEYED METRICS: the pad amount and the minimum width are chosen from the master SCB mode bit (320: +10 / floor 30; 640: +20 / floor 60), so the row scales with the SHR pixel mode. [channel: internal]
- BOUNDED FANOUT (1..3 BUTTONS): the design is fixed to at most three buttons (three title slots, three divide cases); it is not a general N-button distributor. [channel: internal]
- FIXED VERTICAL BAND: buttons occupy a 13-pixel-tall strip 5 pixels above the content-rect bottom; horizontal distribution is independent of this band. [channel: side-effect]
- ANCHORED VARIANT OVERRIDE: when alertSpacingBit is set, the even-gap x1 is replaced per button by a text-rectangle-relative anchor, trading uniform distribution for text alignment. [channel: input (flag) -> output (placement)]

## IMPROVEMENT
none

## EVIDENCE
NewCalls.asm (WindMgr), `AlertWindow` PROC (EXPORT at label `AlertWindow`). Title compile loop `lop200`; find-widest loop `lop201` with `_StringWidth`/`cmp <widest`/`sta <widest`; the pad+floor block after `lop201` reading `ldy <xxLocInfo-1` then `bpl ck320min` -> `adc #20`/`cmp #minWidth640` (640) vs `ck320min` `adc #10`/`cmp #minWidth320` (320), storing at `store201`. Gap computation `lop202`: `lda <windRect+x2 / sec / sbc <windRect+x1`, `ldx <buttCount`, `sbc <widest` loop, `bcc done2` no-fit guard; divide selector `ldx <buttCount / bne next203` (1 button `lsr a`), `next203 dex / bne threeButts` (2 buttons `_UDivide` by `pea 3`), `threeButts lsr a / lsr a` (3 buttons), `store203 sta <TheWidth`. Placement `lop204`: `windRect+y2/y1` band (`sbc #5` / `sbc #13`), running-edge `lda <windRect+x2 / clc / adc <TheWidth` -> `sta <windRect+x1` / `adc <widest` / `sta <windRect+x2`, NewControl2. Anchored variant: `and #alertSpacingBit / beq @notUneven` with `@leftmost` reading `awTextRect+2` (text left), and BOTH `@center` and `@rightmost` reading `awTextRect+6` (text-rect x2 / window right) — `@center` then `sbc <widest` twice and `sbc #14`, `@rightmost` a single `sbc <widest`. `awTextRect` is a copy of the LETextBox2 text RECT (rect2), so +6 is its right edge. Equates verified: `MaxButtStrg equ 81`, `minWidth320 equ 30`, `minWidth640 equ 60`, `alertSpacingBit equ $20`, `xxLocInfo equ windRect+8 ;SCB`. (Recovered by the PASS-2 Toolbox DEPTH re-walk; label- and source-line-verified.)

## PROVENANCE
GS/OS 6.0.1 Window Manager (GSToolbox/WindMgr/NewCalls.asm, `AlertWindow`). Apple 1988-92. occ. 1 (NEW; PASS-2 Toolbox DEPTH re-walk 2026-07-07). Cross-refs: `prim.hi.accelerator_auto_assign` (the ButtonChars first-letter recording sharing lop201), `prim.graphics.default_button_emphasis` / `prim.hi.control_autosize_from_content` (the per-control sizing the buttons receive downstream). The sparse first pass missed this layout kernel inside AlertWindow.
