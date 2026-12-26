# prim.hi.text_pixel_hit_bsearch — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.hi.text_pixel_hit_bsearch`
**TAGS:** `{level: hi-behavior, form: spec-only}`  **DOMAIN:** `hi/`

> Owned-redrawn distillation (GS/OS 6.0.1 LineEdit). No Apple code copied.
> ROLE: Map a mouse x-coordinate to a character insertion offset in a proportional-font line — the caret-placement / click-to-index engine for an editable text field. Because proportional fonts have NO fixed cell width, the boundary cannot be found by dividing x by a cell size; instead the routine BINARY-SEARCHES the character count, RE-MEASURING the on-screen pixel width of the first N characters at each probe (MeasureThisText) and asking PtInRect which side of that boundary the click fell on. It converges in ~log2(line length) probes, then does one extra half-character test to decide whether the caret lands to the LEFT or RIGHT of the hit character. Two entries: `FindPoint` gates on the view rectangle (returns "outside" if the click misses it); `FindPoint2` always computes a clamped index even for clicks outside the view.

## ALGORITHM
`FindPoint` first does `_PtInRect(click, leViewRect)`; if the click is outside the visible rectangle it returns carry SET and does nothing else. `FindPoint2` skips that gate. Both then: (1) normalize the click's H by adding `leHScrollPos` so the search runs in line-relative (unscrolled) pixel space; (2) call `GetSelRect` over DispStart=0..DispEnd=leLength to build the rect spanning the WHOLE line, saving its left edge as `H1`; (3) clamp — if the click is vertically above/below `leViewRect` it short-circuits to char 0 / last char, and if horizontally left of the line's left edge or right of its right edge it returns char 0 / `leLength`.

For an in-range click it enters the binary search (`OnChar`): the vertical span of the search rect is forced to `leViewRect`'s V1/V2 (only horizontal matters now). The seed is a power of two — `lda #MaxChars` (256) then `Div2: lsr a / cmp <TextLength / bcs Div2` yields the largest power of two strictly below the line length, stored as the step `Diff` and used as the initial probe count. The `Loop` body, per probe: `MeasureThisText(first N chars)` returns their pixel width, `adc H1` makes the boundary the right edge `SelRect+6`, then `_PtInRect(click, SelRect)` asks whether the click is left of that boundary. `Diff` is halved (`lsr <Diff`); when it reaches 0 the search is done (`Zero`). Otherwise: click IN the rect (boundary too far right) → subtract `Diff` from the probe count; click NOT in rect (boundary too far left) → add `Diff`; loop.

`Zero` resolves the caret side within the hit character: adjust the index by the final PtInRect result, `_CharWidth` the hit character, halve it to get the char midpoint, shift `SelRect+6` to that midpoint (minus or plus half-width depending on the last search direction), then one final `_PtInRect`. If the click is left of the midpoint the caret goes on the LEFT of this char; otherwise the index is incremented (`inc <TextLength`) so the caret goes on the left of the NEXT char. `Done` writes the resulting index to `SelPoint`, `clc`, `rts`.

## DATA MODEL
- `SelPoint` — a QuickDraw Point (V at +0, H at +2) in DP work storage: INPUT the click location (view-relative), OUTPUT overwritten with the resulting character index.
- `SelRect` — a Rect (V1 +0 / H1 +2 / V2 +4 / H2 +6) in DP: the moving search rectangle; `H1`/`H2` are the measured left/right pixel edges of the first-N-chars span.
- `TextLength` (DP work var) — repurposed as the current probe = number of characters from the start of the line to measure.
- `Diff` (DP) — the binary-search step, seeded to a power of two and halved each iteration.
- `H1` (DP) — the saved line left-edge (`SelRect+2` from the whole-line `GetSelRect`).
- LE record fields (`[RecPtr]`): `leLength` (line char count), `leViewRect` (visible rect, 8 bytes), `leDestRect` (draw rect), `leLineHite`, `leHScrollPos` (pixels scrolled left), `LinePtr` (text bytes). `MaxChars = 256`.
- Return channel: carry (FindPoint SET = click outside view) + `SelPoint` DP word (the char index).

## INVARIANTS
- RE-MEASURE PER PROBE (proportional-font correctness): each probe calls `MeasureThisText` for the true pixel width of the first N chars — there is no fixed cell width, so a char boundary is never computed by dividing x by a stride. [channel: internal]
- POWER-OF-TWO SEED + HALVING STEP: the seed probe and step `Diff` are the largest power of two strictly below the line length (`MaxChars`=256 halved until `< TextLength`); `Diff` halves each iteration and the loop ends when it reaches 0, giving ~log2(length) probes. [channel: internal]
- DIRECTION RULE: click INSIDE the measured rect (boundary too far right) shrinks the probe by `Diff`; click OUTSIDE (boundary too far left) grows it by `Diff`. [channel: internal]
- HSCROLL-NORMALIZED INPUT: the click's H is shifted by `+leHScrollPos` before searching, so measuring from the start of the line stays consistent with a horizontally-scrolled view. [channel: input]
- EDGE + VERTICAL CLAMP short-circuits the search: click above the view → char 0; below the view → last char; left of the line's left edge → char 0; right of its right edge → `leLength`; only in-range clicks reach the binary search. [channel: input -> output]
- HALF-CHAR CARET SIDE RESOLUTION: after locating the char, its width is `_CharWidth`-measured, the midpoint computed, and a final `_PtInRect` decides left/right half — the index is incremented when the click is on the right half so the caret sits on the correct side. [channel: output]
- VIEW GATE IS THE ONLY DIFFERENCE BETWEEN THE TWO ENTRIES: `FindPoint` returns carry SET on a click outside `leViewRect` and computes nothing; `FindPoint2` always returns a clamped index (carry clear on the on-char and right-edge paths). [channel: output / side-effect]
- RESULT IS A SIDE EFFECT ON CALLER DP: the char index is written back into the `SelPoint` DP word (not returned in a register); `SelRect`/`TextLength`/`Diff`/`H1`/`DispStart`/`DispEnd` DP work vars are clobbered. [channel: side-effect]

## IMPROVEMENT
none

## EVIDENCE
LineEdit `le.asm`, source-verified (CR-terminated; cited by LABEL, not line number):
- `FindPoint PROC` — `_PtInRect` of `SelPoint` against the `RecPtr+leViewRect` field; `bne InView` else `sec / rts` (the view-rect gate; carry set = outside).
- `FindPoint2` entry (`export FindPoint2`, comment "Added 14-May-91") — `ldy #leHScrollPos / adc → selPoint+2` (HScroll normalize); `stz <DispStart`; `leLength → DispEnd / TextLength`; `jsr GetSelRect`; `SelRect+2 → H1`.
- Vertical clamp (comment "14-May-91 DAL"): `selPoint` V1 vs `[recPtr]leViewRect` → `bmi clipToLeftEdge`; vs `leViewRect+4` → `bpl clipToRightEdge`.
- Horizontal clamp: signed `bpl CheckR` (fix comment "22-Jan-92 DAL -- need a signed compare"); `clipToLeftEdge: stz <SelPoint`; `CheckR: cmp <SelRect+6 / bcc OnChar` else `clipToRightEdge: ldy #leLength / [RecPtr] → SelPoint / clc / rts`.
- `OnChar` sets `SelRect` V1/V2 from `leViewRect`; `Cont: lda #MaxChars`; `Div2: lsr a / cmp <TextLength / bcs Div2 / sta <Diff` (power-of-two seed).
- `Loop`: `MeasureThisText(LinePtr, TextLength)` → width, `adc <H1 → SelRect+6`, `_PtInRect(SelPoint, SelRect)`, `lsr <Diff / beq Zero`, `plx / beq Add` (grow) else `sbc <Diff` (shrink); `Add: adc <Diff`.
- `Zero`: last-PtInRect adjust (`dec <TextLength`), `_CharWidth` of `[LinePtr],TextLength`, `lsr a` (half width), `SelRect+6 ∓ half`, final `_PtInRect`, `inc <TextLength` on the right half, `Done: TextLength → SelPoint / clc / rts`.
- `MeasureThisText PROC` — TextWidth via glue `ldx #$AB04 / jsl $E10004` (or password-char measurement); returns pixel width of the first N chars.
- `GetSelRect PROC` — builds `SelRect` from `DispStart..DispEnd` via `MeasureThisText` against `leDestRect`/`leLineHite`; explicitly the producer-inverse (char range → pixel rect) that `FindPoint` inverts.
- `LineEditEquates.asm`: `MaxChars equ 256`; `leLength`/`leDestRect`/`leViewRect`/`leLineHite`/`leHScrollPos` field offsets; DP work vars `TextLength`/`RecPtr`/`LinePtr`/`DispStart`/`DispEnd`/`SelPoint`/`SelRect`.
- History comments confirm accretion: "Added new entry point FindPoint2 to FindPoint, which returns …"; HScroll adjust (11-Mar-91); vertical/edge clip (14-May-91); signed-compare fix (22-Jan-92).

## PROVENANCE
GS/OS 6.0.1 LineEdit (Line Edit v2.3, `le.asm`, `FindPoint` / `FindPoint2`; supported by `MeasureThisText`, `GetSelRect`). Apple 1988-92. occ. 1 (NEW; the proportional-font click-to-caret hit-test — a re-measuring binary search — recovered by the PASS-2 Toolbox DEPTH re-walk, 2026-07-07; the sparse first pass missed the LineEdit hit-tester). Cross-refs: `prim.hi.sel_range_to_rect` (LineEdit `GetSelRect` — the documented producer INVERSE: char range → pixel rect); `MeasureThisText` (the per-probe proportional measurer this search drives); `prim.hi.pixel_to_char_hittest` (TextEdit `HPosToOffset` — the SAME-CONCEPT click-to-offset sibling in a DIFFERENT manager via a DIFFERENT algorithm, kept distinct on purpose so a future reader does not fold the two as duplicates: that one is an O(N) LINEAR per-style-run width-TABLE walk with a fixed-point pen and tab/space/justification handling, whereas THIS is LineEdit's single-font O(log N) binary search that RE-MEASURES the N-char prefix via TextWidth every probe with no per-char width table — the ONLY thing the two share is the half-width midpoint caret-rounding rule).
