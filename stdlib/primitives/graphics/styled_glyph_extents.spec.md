# prim.graphics.styled_glyph_extents — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.graphics.styled_glyph_extents`
**TAGS:** `{level: manager, form: spec-only}`  **DOMAIN:** `graphics/`

> Owned-redrawn distillation (GS/OS 6.0.1 QuickDraw II Aux, faces.asm / PCalcFBRX). No Apple code copied.
> ROLE: Keep a font's advertised bounding-box extent honest under synthesized text styles. QuickDraw II draws bold / italic / underline / outline / shadow ALGORITHMICALLY when the strike font does not carry them, and each synthesized style makes the glyph physically wider or taller than the raw strike. This primitive accumulates the extra extent that the active styles add, folds it into the font's `fontWidth` / true fbrExtent, and hands the corrected number back so downstream measurement (StdTxMeas), bounds (StdTxBnds), and off-screen style-buffer sizing (PSetTB2) never clip the styled glyph. It is a RESULT-RETURNING metric adjuster, not a renderer — it moves no pixels.

## ALGORITHM
Runs as the tail of the redirected `nSetUpFontInfo` vector: the original `oSetUpFontInfo` first computes the raw strike metrics and, critically, establishes the style-extent accumulator (`stz extra`, then bold contributes `inc extra`) after masking `txFace` down to only the styles NOT already baked into the strike (`fontStyle EOR allBitsOn AND portFace`). `PCalcFBRX` then continues that same accumulator:

1. If the outline bit is set, `inc extra` (+1). If the shadow bit is set, `inc extra` twice (+2).
2. Read the saved original width `xFontWidth`. If it is NON-ZERO the font is force-fixed-width: skip all style math and store that forced width straight to `trueFBRXtnt` (short-circuit).
3. Otherwise start the extent at the font's fbrExtent (`fRectMax`, "actually fbrExtent by now") plus `extra`, into scratch `temp`.
4. If the underline bit is set, `inc temp` (+1) — note the moved contribution goes to `temp`, NOT to the shared `extra` (the source's explicit `;OUT!` annotation on the old `inc extra`).
5. If the italic bit is set, load the LARGER of `ascent` and `descent` (`cmp` + `bpl`), shift right twice (÷4 = the 1/4 italic shear slope), and add to `temp`.
6. Fold in the integer parts of the grafport's inter-character and inter-space spacing: `temp + chExtra+2 + spExtra+2 + 2` (the trailing +2 is rounding headroom). Store to `fontWidth`.
7. Store the resulting value (forced or computed) to `trueFBRXtnt` and return.

## DATA MODEL
- `txFace`: the active synthesized-style bitfield (bold $1, italic $2, underline $4, outline $8, shadow $10), already masked to exclude styles intrinsic to the strike.
- `extra`: shared style-extent accumulator (a QuickDraw II global); seeded to 0 + bold in `oSetUpFontInfo`, then += outline(+1) + shadow(+2) here. It is added to EVERY glyph's per-character advance (`iAddExtras`: `adc extra`) and to the max-width reports (`iCalcSlop` slop and `GetFontInfo` widMax, each `adc extra`), which is why underline is kept OUT of it — a run-spanning underline must not inflate per-glyph advance.
- `temp`: local extent scratch = fbrExtent + `extra` + underline + italic.
- `fRectMax` (fbrExtent), `ascent`, `descent`: raw strike metrics.
- `chExtra`, `spExtra`: grafport Fixed (16.16) spacing values; only the high word (`+2`, integer pixels) is folded in.
- `xFontWidth`: the saved "original"/forced fontWidth (a PSaveFW/PRestoreFW shadow); non-zero ⇒ forced-width short-circuit.
- OUTPUTS: `fontWidth` (recomputed advance) and `trueFBRXtnt` (the true styled font-bounds extent) — both QuickDraw II globals addressed via the fixed index-register base idiom (`ldx #256` / `ldx #512`).

## INVARIANTS
- SYNTHESIZED-STYLES-ONLY: only styles the strike does NOT already carry contribute extent — `txFace` is pre-masked (`fontStyle EOR allBitsOn AND portFace`) in SetUpFontInfo, so a natively-italic strike gets no italic slant padding. [channel: input (txFace)]
- ADDITIVE STYLE-EXTENT MATRIX: each active synthesized style widens the advertised extent by a fixed amount that matches its synthesized rendering — bold +1, outline +1, shadow +2, underline +1, italic +max(ascent,descent)/4 — atop the raw fbrExtent. [channel: input (style bits) -> output (extent)]
- ITALIC EXTENT = SHEAR SLOPE × TALLER HALF: the italic contribution is max(ascent,descent)÷4, the SAME 1/4 slope the raster italicizer shears by, so the measured box and the drawn glyph agree (ties `raster_shear_italic`). [channel: internal]
- FORCED-WIDTH SHORT-CIRCUIT: a non-zero `xFontWidth` (forced fixed-width font) bypasses ALL style accumulation and reports that width verbatim — styling never re-pads a monospaced strike. [channel: internal]
- UNDERLINE OUT OF THE SHARED ACCUMULATOR: underline reaches the reported extent via `temp` but is deliberately kept OUT of `extra` (the `;OUT!` annotation), because `extra` is folded into EVERY glyph's advance (`iAddExtras`) and into the max-width reports (`iCalcSlop`, `GetFontInfo` widMax); since a synthesized underline is one line drawn once across the whole run, folding it into `extra` would wrongly widen every glyph's advance. Underline therefore contributes only to the total font extent (`temp` -> `fontWidth` / `trueFBRXtnt`). [channel: side-effect (per-glyph advance decoupled)]
- SPACING-INTEGER + ROUNDING FOLD: the final fontWidth adds only the INTEGER part (`+2` offset) of the Fixed chExtra/spExtra plus a constant +2 rounding margin, so fractional grafport spacing never under-sizes the advance. [channel: output]

## IMPROVEMENT
none

## EVIDENCE
- `PCalcFBRX` PROC — GSToolbox/QDAux/faces.asm: `bit #olineBit / inc extra`; `bit #shadowBit / inc extra / inc extra`; the `lda xFontWidth,x / bne ItsForced` forced-width short-circuit; `lda fRectMax / adc extra / sta temp`; underline `and #ulineBit / ... / inc temp` (with the commented-out `* inc extra ;OUT!`); italic `lda ascent / cmp descent / bpl AscentBigger / lda descent` then `lsr a / lsr a` (÷4) `/ adc temp`; the fold `lda temp / adc chExtra+2 / adc spExtra+2 / adc #2 / sta fontWidth,x`; `sta trueFBRXtnt,x / rtl`.
- Accumulator seed — GSToolbox/QD/text.asm, original `SetUpFontInfo`: `txFace` mask (`lda [fontHeadPtr],O_fontStyle / eor #allBitsOn / and [portRef],O_txFace / sta txFace`) immediately followed by `stz extra / bit #boldBit / beq NotBold / inc extra`.
- Vector wiring — faces.asm `nSetUpFontInfo`: `jsl oSetUpFontInfo / jsl PCalcFBRX / rtl` (installed by `SetupTextVectors` via `Redirect SetUpFontInfo`).
- Style-bit equates — GSToolbox/QD/QDEquates/TEXTEQUATES: `boldBit=%1`, `italBit=%10`, `ulineBit=%100`, `olineBit=%1000`, `shadowBit=%10000`; globals `extra equ chExtra+4`, `fRectMax`, `ascent`, `descent`, `xFontWidth`, `trueFBRXtnt`.
- Downstream `extra` consumers (why underline stays OUT) — QD/text.asm `iAddExtras` adds it to every glyph's advance (`clc / adc extra ;for style`), `iCalcSlop` adds it to the slop / max-width (`adc extra` atop `max(fRectMax, widMax)`), and faces.asm `RealGetFntInf` (GetFontInfo) reports it in widMax (`lda widMax / clc / adc extra`); a single run-wide underline must not widen per-glyph advance, so it is routed to `temp` / `fontWidth` / `trueFBRXtnt` only and left out of `extra` (the `;OUT!` line). Off-screen buffer sizing in `PSetTB2` uses explicit outline/shadow constants (`adc #2 ;for outlining`, the "add in 3 times for shadow" width triple), NOT `extra`.
- (Recovered by the PASS-2 Toolbox DEPTH re-walk; source-line-verified against faces.asm PCalcFBRX and text.asm SetUpFontInfo.)

## PROVENANCE
GS/OS 6.0.1 QuickDraw II Aux (QDAux / faces.asm, `PCalcFBRX`, with its accumulator seeded in QD / text.asm `SetUpFontInfo`). Apple 1988-92. occ. 1 (NEW; PASS-2 Toolbox DEPTH re-walk 2026-07-07 — the sparse first pass captured the style-transform pipeline `face_transform_pipeline` and the run measurer `text_run_extent_measure` but not the metric-side extent accumulator). Cross-refs: `raster_shear_italic` (the 1/4 shear this italic extent must match), `face_transform_pipeline` (the renderer whose output this pre-sizes), `text_run_extent_measure` (uses the corrected fontWidth to walk a run).
