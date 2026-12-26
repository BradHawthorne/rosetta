# prim.hi.sel_range_to_rect — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.hi.sel_range_to_rect`
**TAGS:** `{level: hi-behavior, form: spec-only}`  **DOMAIN:** `hi/`

> Owned-redrawn distillation (GS/OS 6.0.1 LineEdit, single-line editor). No Apple code copied.
> ROLE: The producer that turns a character range `(selStart, selEnd)` into the pixel rectangle that a text widget highlights or carets. It measures the line's pixel prefix width from the SAME origin (char 0) at each of the two endpoints and differences them, so the horizontal span is exact for proportional fonts; the vertical extent is a single line tall. One routine (`GetSelRect` + its metric `MeasureThisText`) feeds three consumers — `HiLite`/`HiLite2` (selection band), `DrawCaret` (insertion point), and `FindPoint`/`FindPoint2` (the pixel-to-char INVERSE, which shares the identical metric so hit-testing and highlight-drawing can never disagree).

## ALGORITHM
`GetSelRect` reads two zero-page character offsets, `DispStart` and `DispEnd`, plus a pointer to the line text (`LinePtr`) and the LineEdit record (`RecPtr`), and writes a four-word rect `SelRect = {top, left, bottom, right}`:
1. CANONICALIZE ORDER. Compare `DispStart` vs `DispEnd`; if `DispStart >= DispEnd`, swap them in place so the range is always ascending. A backward drag produces the same rect as its forward twin.
2. VERTICAL EXTENT (one line). `SelRect.top` = the record's `leDestRect.top`; `SelRect.bottom` = top + `leLineHite`. The rect is always exactly one line tall — LineEdit is a single-line editor — so only the horizontal edges carry the selection.
3. LEFT EDGE. Base = `leDestRect.left`. If `DispStart == 0` the prefix width is zero and the left edge is the destRect left directly (a short-circuit that skips the measure). Otherwise call `MeasureThisText(LinePtr, DispStart)` to get the pixel width of characters `[0..DispStart)` and add it to the destRect left → `SelRect.left`.
4. RIGHT EDGE. If `DispEnd == DispStart` the range is degenerate: set `SelRect.right = SelRect.left` (a zero-width rect — the caret / collapsed-selection case, produced with no second measure). Otherwise `MeasureThisText(LinePtr, DispEnd)` gives the prefix width `[0..DispEnd)` which, added to the destRect left, is `SelRect.right`.
5. RESULT is emitted in CONTENT space (unshifted). Horizontal scroll is a SEPARATE, later transform: `AdjustSelRectH` subtracts the record's `leHScrollPos` from both horizontal edges to map content→view, and it is applied by the consumers, not by `GetSelRect`.

`MeasureThisText` is the metric both the producer and its inverse call: it returns the pixel width of an N-character prefix of the line via the QuickDraw `_TextWidth` toolbox call (reached through a glue entry). In password mode (`lePWChar` nonzero) it measures N copies of the mask character `lePWChar` (its default is `$D7`, a hollow diamond — historically an asterisk) instead of the real characters, so selection and caret geometry line up with the masked display rather than the hidden text.

Consumers close the loop:
- `HiLite`/`HiLite2` seed `DispStart`/`DispEnd` from the record's `leSelStart`/`leSelEnd` (bailing early if the record is inactive), call `GetSelRect`, apply `AdjustSelRectH`, then XOR-invert the rect through the hilite hook and restore the un-shifted edges.
- `DrawCaret` forces `DispStart = DispEnd = leSelStart` so `GetSelRect` returns a zero-width rect, applies `AdjustSelRectH`, widens it by one pixel (`inc` the right edge), and inverts through the caret hook.
- `FindPoint`/`FindPoint2` are the INVERSE: they pre-add `leHScrollPos` to the incoming point (view→content), use `GetSelRect` over the whole line (`DispStart = 0`, `DispEnd = length`) to bound a binary search, then re-measure with the SAME `MeasureThisText` metric to map a pixel x back to a character offset.

## DATA MODEL
- INPUTS (LineEdit Zero Page working vars): `DispStart` (DP $34), `DispEnd` (DP $36) = word character offsets into the line (unordered on entry; canonicalized to start ≤ end); `LinePtr` (DP $26) = long pointer to the line's text bytes; `RecPtr` (DP $1E) = long pointer to the LineEdit record.
- RECORD FIELDS READ: `leDestRect` (top/left/bottom/right rect), `leLineHite` (word, line height), `lePWChar` (password-mask char, consulted by `MeasureThisText`); consumers additionally read `leSelStart`/`leSelEnd`, `leHScrollPos`, `leLength`, `leActFlg`, and the hilite/caret hooks.
- OUTPUT: `SelRect` — a four-word direct-page scratch rectangle `{+0 = top (V1), +2 = left (H1), +4 = bottom (V2), +6 = right (H2)}`, in content space, exactly one `leLineHite` tall. It is a LineEdit Zero Page temporary (eight bytes, `ClickLoc equ SelRect+8`), not a record field: `SelPoint equ WordEnd+2` (DP $3C) and `SelRect equ SelPoint+4` (DP $40).
- METRIC: `MeasureThisText(ptr, len) -> width` (word), via `_TextWidth`; password-aware.

## INVARIANTS
- RANGE CANONICALIZED (start ≤ end): `GetSelRect` swaps `DispStart`/`DispEnd` when `DispStart >= DispEnd`, so an unordered or backward selection maps to the same rect as its ascending twin. [channel: internal]
- SINGLE-LINE VERTICAL EXTENT: the rect is always exactly one `leLineHite` tall (`top = leDestRect.top`, `bottom = top + leLineHite`); only the horizontal edges encode the selection. [channel: internal]
- HORIZONTAL SPAN = DIFFERENCE OF TWO PREFIX WIDTHS FROM ORIGIN 0: `left = destRect.left + MeasureText(0..start)`, `right = destRect.left + MeasureText(0..end)`. Because both edges are ABSOLUTE prefix measurements from the SAME char-0 origin, the highlight width is their exact difference — correct for proportional fonts, never a cumulative from-start measure that could drift. [channel: internal]
- DEGENERATE RANGE → ZERO-WIDTH RECT (caret seed): when `DispEnd == DispStart`, `right` is set equal to `left` with no second measure; a collapsed selection is a zero-width rect that `DrawCaret` widens by one pixel to paint the insertion point. [channel: internal]
- PREFIX-FROM-ZERO SHORT-CIRCUIT: `DispStart == 0` skips the `MeasureThisText` call entirely and uses `destRect.left` directly, since the pixel width of the empty prefix is defined as zero. [channel: internal]
- CONTENT-SPACE OUTPUT, SCROLL APPLIED BY CONSUMER: `GetSelRect` emits unshifted coordinates; the `leHScrollPos` shift is a separate transform (`AdjustSelRectH` on the way to screen, pre-add on the way in for `FindPoint`), keeping the producer scroll-agnostic and its result reversible. [channel: internal]
- PASSWORD-FAITHFUL METRIC: with `lePWChar` set, `MeasureThisText` measures that many copies of the mask character `lePWChar` (default `$D7`, a hollow diamond), so the produced rect matches the masked display rather than the concealed characters. [channel: internal]
- PRODUCER/INVERSE PAIRING: `FindPoint`/`FindPoint2` bound their search with the same `GetSelRect` whole-line rect and re-measure with the same `MeasureThisText` metric, so pixel→char hit-testing and char→pixel highlighting are exact inverses and cannot disagree about where a glyph sits. [channel: internal]
- RESULT IS PAINT-DESTINED: the produced rect exists to be XOR-inverted onto the screen by `HiLite`/`HiLite2` (selection band) or `DrawCaret` (caret); the producer itself draws nothing. [channel: side-effect]

## IMPROVEMENT
none

## EVIDENCE
LineEdit `le.asm`, source-verified by LABEL (CR-terminated source; labels, not line numbers, are authoritative):
- `GetSelRect` PROC — order-swap (`lda <DispStart` / `cmp <DispEnd` / `bcc OK` else swap via `ldx <DispEnd` / `sta <DispEnd` / `stx <DispStart`); vertical extent (`ldy #leDestRect` → `SelRect`, `ldy #leLineHite` / `adc` → `SelRect+4`); left edge (`ldy #leDestRect+2` → `SelRect+2`, then `lda <DispStart` / `beq Cont` guarding `PushZLong <LinePtr` / `PushZWord <DispStart` / `jsl MeasureThisText` / `adc <SelRect+2`); right edge (`Cont` compares `DispEnd`/`DispStart`, `bne Cont1` else `lda <SelRect+2` → `Done`; `Cont1` measures `DispEnd` and `adc [<RecPtr],y (leDestRect+2)` → `SelRect+6`).
- `MeasureThisText` PROC — password guard (`ldy #lePWChar` / `lda [<RecPtr],y` / `bne ThisIsPassword`); normal path `ldx #$AB04` / `jsl $E10004` (glue `_TextWidth`); the password branch measures the mask char via `_TextWidth`.
- `DrawCaret` PROC — `ldy #leSelStart` → `DispStart`/`DispEnd`; `jsr GetSelRect`; `jsr AdjustSelRectH`; `inc <SelRect+6` (widen to caret); `InvertHook` via `#leCaretHook+2`.
- `AdjustSelRectH` — subtracts `leHScrollPos` from `SelRect+2` and `SelRect+6`.
- `HiLite` PROC / `HiLite2` — `leActFlg` active-guard early `rts`; seeds `DispStart = leSelStart`, `DispEnd = leSelEnd`; `jsr GetSelRect`; save edges → `jsr AdjustSelRectH` → `InvertHook` via `#leHiliteHook+2` → restore `SelRect+2`/`SelRect+6`.
- `FindPoint` / `FindPoint2` PROC — the inverse: `_PtInRect` view test; `ldy #leHScrollPos` / `adc` pre-adds scroll to `selPoint+2`; `stz <DispStart` / `ldy #leLength` → `DispEnd`; `jsr GetSelRect` (whole-line bound); binary search re-measuring `MeasureThisText` (`SelRect+6`, char-width/2 midpoint test).
- LineEdit Zero Page DP equates (`LineEditEquates.asm`) — `RecPtr equ RecHandle+4` ($1E), `LinePtr equ LineHandle+4` ($26), `DispStart equ StartPtr+4` ($34), `DispEnd equ DispStart+2` ($36), `SelPoint equ WordEnd+2` ($3C), `SelRect equ SelPoint+4` ($40), `ClickLoc equ SelRect+8` ($48); `SelRect` is direct-page scratch (eight bytes = four words), not a TextEdit record field.

## PROVENANCE
GS/OS 6.0.1 LineEdit (`le.asm` — `GetSelRect` + `MeasureThisText`, consumed by `HiLite`/`HiLite2`, `DrawCaret`, and the inverse `FindPoint`/`FindPoint2`). Apple 1988-92. occ. 1 (NEW; PASS-2 Toolbox DEPTH re-walk 2026-07-07 — the sparse first pass named the hit-test and hscroll siblings but not the range→rect producer they share). Cross-refs: `prim.hi.text_pixel_hit_bsearch` (`FindPoint` — the pixel→char inverse consumer), `prim.hi.line_hscroll_keep_caret_visible` (`AdjustSelRectH` / `leHScrollPos` — the content↔view horizontal transform).
