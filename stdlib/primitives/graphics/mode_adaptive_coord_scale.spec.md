# prim.graphics.mode_adaptive_coord_scale — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.graphics.mode_adaptive_coord_scale`
**TAGS:** `{level: manager, form: spec-only}`  **DOMAIN:** `graphics/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 Scrap Manager; a cross-manager Toolbox idiom). No Apple code copied.
> ROLE: The Toolbox's display-mode-adaptive HORIZONTAL-coordinate scaler. Super Hi-Res ships two mode families that share 200 scan lines but differ 2:1 in horizontal pixel density (a 640-mode pixel is half as wide as a 320-mode pixel). Rather than maintain two layouts, manager chrome authors EVERY horizontal metric in 640-mode "base units" and pushes each through `HalfIf320`, which samples the master-SCB mode bit once and either returns the value unchanged (640) or halves it via `lsr` (320). The result is returned carry-clear so it composes straight into a running coordinate with `adc`. Vertical metrics are never touched (both modes are 200 lines). A derived helper (`GetNegIconWidth`) scales-then-negates a width so right/left-anchored chrome stays flush to an edge in both modes.

## ALGORITHM
`HalfIf320(A = a horizontal metric in 640-mode base units) -> A'`:
1. Read the live SHR display mode. The Scrap-Manager form issues `_GetMasterSCB` and tests master-SCB bit `$0080` (the 640-mode bit). The StdFile form instead tests a cached mode snapshot (`FGetPutFlag`, bit `$4000` = 320) taken earlier, dodging the toolbox round-trip.
2. If the bit says 640 mode → return A unchanged (identity path).
3. If 320 mode → `lsr a` (arithmetic halve; the base literals are even, so no bit is lost).
4. Return with carry CLEAR so the caller can `adc` the scaled metric into a running coordinate with no preceding `clc`. (The Menu and StdFile variants `clc` explicitly in both branches; the Scrap variant reaches C=0 implicitly — `lsr` of an even base literal clears carry and the 640 path inherits the toolbox-success carry.)

`GetNegIconWidth` (Menu Manager form): load the icon's 640-base width (`#22`), pass it through `HalfIf320`, then `eor #$ffff` + `sec` to form the value's negation-ready-for-`adc`. Callers `adc` it against a right edge (`Rect.x2`) so the icon's draw origin = edge − modeScaledWidth, keeping the glyph flush to the right edge in both modes.

## DATA MODEL
- master-SCB mode bit: bit `$0080` of the byte returned by `_GetMasterSCB`. 1 = 640 mode (640×200, 4 colors × 16 palettes), 0 = 320 mode (320×200, 16 colors). This single bit is the horizontal-density discriminator (the aspect switch).
- base units: every horizontal literal in the layout code is the 640-mode value; the 320 value is derived by halving. Scrap Manager examples: `clipHorOffset` = 6 (→3), `reasonableMaxWidth` = 550 (→275), speaker-icon width = `28*2` = 56 (→28). Menu Manager: arrow-icon width = 22 (→11).
- carry: the P-register C flag is the compose channel — kept clear on return so a following `adc` folds the scaled metric into a coordinate.
- cached mode flag (StdFile): `FGetPutFlag` holds a mode snapshot with bit `$4000` set for 320; `mDrawHalfIf320` tests it via `and #$4000`, `HalfIf320` via `bit / bvc`.
- `clipHorOffset` is also a dataIn parameter of the Scrap-window `UpdateGuts` draw callback (`+008` word, "left edge of area to draw in"); the primitive computes its mode-scaled value before the draw walk.

## INVARIANTS
- HORIZONTAL-ONLY SCALE: only X coordinates/widths pass through the halver; Y coordinates/heights are mode-invariant because both SHR modes are 200 scan lines. `clipVertOffset` (`dc.w 3`) is stored to rect tops raw and never halved, whereas `clipHorOffset` is produced by `HalfIf320`; `spkrRect` top/bottom come from `clipVertOffset(+20)` directly while left/right go through the scale. [channel: internal]
- 640 IS THE AUTHORING BASE / 640-PATH IS IDENTITY: all literals are the 640-mode value and the 640 branch returns the input byte-for-byte unchanged; only the 320 branch derives a value (halve). The `bne @ok / pla / rts` path touches nothing; the `lsr a` is reachable only in 320. [channel: input -> output]
- CARRY-CLEAR COMPOSE CONVENTION: the routine returns C=0 so callers `adc` the scaled metric straight into a running coordinate. The Menu form documents it ("The carry is always clear so we can ADC when we come back") and `clc`s both branches; the StdFile form `@1 clc`s; the Scrap form relies on even base literals (`lsr` clears C) plus toolbox-success carry, then does `jsr HalfIf320 / adc clipHorOffset`. [channel: side-effect (P-register)]
- MODE READ ONCE, CONSTANT FOR THE PASS: within a layout pass the mode is sampled per-metric (Scrap re-calls `_GetMasterSCB`) or once then cached (StdFile `FGetPutFlag`); it is never expected to change mid-layout. [channel: side-effect (reads master SCB / cached mode flag)]
- NEGATE-FOR-EDGE-ANCHOR: scaling a width then one's-complementing it with `sec` yields an `adc`-ready negative, so `edge + (−scaledWidth)` right-anchors chrome flush in both modes. `GetNegIconWidth` is consumed at the down-arrow `_DrawIcon` path (`jsr GetNegIconWidth / adc <Rect+x2`) and the draw-width path (`jsr GetNegIconWidth / adc 1,s`). [channel: internal]

## IMPROVEMENT
none

## EVIDENCE
- Scrap Manager `GSToolbox/Scrap/scrap.asm` — `HalfIf320` proc: `pha / pha / _GetMasterSCB / pla / and #$0080 / bne @ok / pla / lsr a / rts` (`@ok` returns A unchanged). `clipHorOffset dc.w 0 ;6 for 640, 3 for 320`; `UpdateGuts`: `lda #6 / jsr halfIf320 / sta clipHorOffset` and `lda #550 / jsr halfIf320 / sta reasonableMaxWidth`. `CreateSoundControl` / `spkrRect`: `lda clipHorOffset / sta spkrRect+2` (left) then `lda #28*2 ;width of speaker icon in 640 mode / jsr HalfIf320 / adc clipHorOffset / sta spkrRect+6` (right); vertical `spkrRect` / `spkrRect+4` come from `clipVertOffset(+20)` un-scaled. The `UpdateGuts` dataIn header documents `clipHorOffset` as "+008 Word (left edge of area to draw in)".
- Menu Manager `GSToolbox/MenuMgr/popupproc.asm` — `HalfIf320` proc with explicit `clc` in both branches + comment "in 640 mode, return A unchanged, carry clear / in 320 mode, return A cut in half, carry clear / (The carry is always clear so we can ADC when we come back)"; `GetNegIconWidth`: `lda #22 / jsr HalfIf320 / eor #$ffff / sec / rts`, consumed at the `_DrawStringWidth` path (`jsr GetNegIconWidth / adc 1,s / sta 1,s`) and the down-arrow path (`_GetSysIcon ... jsr GetNegIconWidth / adc <Rect+x2 ;right edge minus width or half-of-width / _DrawIcon`).
- Standard File `GSToolbox/StdFile/sf.asm` — cached-flag variants: `HalfIf320` proc (`bit <FGetPutFlag / bvc @1 ;it's 640 / lsr a / @1 clc / rts`) and `mDrawHalfIf320` (`and #$4000 / beq @1 ;it's 640 / lsr a`), both commented "Cuts A in half if we're in 320 mode / Returns carry clear so we can do an addition right after the call." — the same transform driven by a snapshotted mode flag instead of a fresh `_GetMasterSCB`.
- `prim.graphics.mode_scale_metric` (Menu Manager popupproc `HalfIf320` + `GetNegIconWidth`) folds here. Recovered by the PASS-2 Toolbox DEPTH re-walk; label-verified — the source is CR-terminated, so labels are authoritative over drifted line numbers.

## PROVENANCE
GS/OS 6.0.1 Scrap Manager (`GSToolbox/Scrap/scrap.asm`, `HalfIf320`), with the identical idiom in the Menu Manager (`popupproc.asm` `HalfIf320` / `GetNegIconWidth`) and Standard File (`sf.asm` `HalfIf320` / `mDrawHalfIf320`, cached-flag form). Apple 1988-92 (dated DAL edits 12-Jan-91..16-Mar-92). occ. 1 (NEW; the display-mode-adaptive horizontal-coordinate scaler — one 640-authored layout that renders correctly in both SHR aspects — recovered by the PASS-2 Toolbox DEPTH re-walk, 2026-07-07; absorbs the folded `prim.graphics.mode_scale_metric`, which the sparse first pass had split off). Cross-refs: `prim.graphics.mode_scale_metric` (folded), and the 320/640 pen-width branch family (e.g. `nested_inset_frame`'s `screenMode` line-width table) is the same aspect-adapt theme applied to stroke widths rather than coordinates.
