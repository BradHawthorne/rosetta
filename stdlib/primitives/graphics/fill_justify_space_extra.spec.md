# prim.graphics.fill_justify_space_extra — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.graphics.fill_justify_space_extra`
**TAGS:** `{level: hi-behavior, form: spec-only}`  **DOMAIN:** `graphics/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 LineEdit). No Apple code copied.
> ROLE: The LineEdit `LETextBox2` full-("fill")-justification engine. Once a line has been wrapped, its leftover horizontal slack (usable width minus the width actually consumed) is spread EVENLY across the line's inter-word spaces so the text reaches both margins. The distribution is not applied glyph-by-glyph in the layout code — instead a single per-space increment is computed as a 16.16 Fixed via `FixRatio(slack, spaceCount)` and installed into the GrafPort's `spaceExtra` field via `SetSpaceExtra`, letting QuickDraw's text driver do the spreading (it adds `spaceExtra` to the pen advance of every space `$20` it draws). The setting is bracketed: set → draw → reset-to-0. Fill is suppressed on the last line of a paragraph (CR-terminated or end-of-input), which stays ragged-right (a plain flush-left draw). This is one arm of a four-way justification switch (Left / Center / Right / Fill) in `OutputLine`.

## ALGORITHM
`OutputLine` reads `TextJust` and dispatches: `beq Draw` (0 = Left, no adjustment) / `bmi Right` (negative = Right, pen moved to `MaxWidth-CurrentWidth`) / `cmp #2 ; bne Center` (Center moves the pen to half the slack); the fall-through `#2` case is `Fill`. The Fill arm:
1. LAST-LINE GUARD — `lda CrFlag ; ora InputDone ; bne Draw`: if the line was ended by a hard carriage return, or it is the final line of the whole text, skip filling and fall through to a plain left `Draw` (the classic "don't justify the last line of a paragraph" rule).
2. ZERO-SPACE GUARD — `lda CurrentSpaces ; bne GetSpaceX ; inc CurrentSpaces`: if the line has no inter-word spaces the count is forced to 1 so the following ratio never divides by zero.
3. SLACK — `MaxWidth` minus `CurrentWidth` = the leftover pixels on the line (the amount to distribute).
4. PER-SPACE INCREMENT — `_FixRatio` with numerator = slack and denominator = `CurrentSpaces` returns a 16.16 Fixed = slack / spaceCount. Two `pha` pre-reserve FixRatio's long result slot; that same long is then consumed directly by `_SetSpaceExtra`, which writes it into the current GrafPort's `spaceExtra` field.
5. DRAW — `bra Draw` → `DrawLine` renders the line; QuickDraw adds `spaceExtra` to each space's advance, so the line stretches to exactly `MaxWidth`, its fractional part accumulating across spaces so no pixel is lost to rounding.
6. RESET — the shared `Draw` tail unconditionally executes `PushLong #0 ; _SetSpaceExtra`, clearing the port's `spaceExtra` back to 0 so the fill setting cannot leak into the next line, the other three justification modes, or any other drawing through that port.

The per-line inputs it consumes (`MaxWidth`, `CurrentWidth`, `CurrentSpaces`) are not measured here — they are accumulated token-by-token during line composition (see DATA MODEL / INVARIANTS).

## DATA MODEL
- `TextJust` (justification code): `0` = Left, `2` = Fill, negative = Right, any other value = Center. Fill is the `#2` fall-through of the `OutputLine` switch.
- `MaxWidth` (equ block ~L4175): the usable line width for the current ruler — `GetMaxWidth` (~L4719) = `textRect.right - textRect.left`, then minus the ruler's `LeftMargin` and `RightMargin`. Re-derived per line because rulers may change.
- `CurrentWidth` (equ ~L4177): running pixel sum of the tokens already placed on the line; each accepted token's width is measured with `_TextWidth` in `CheckDone` (~L5416) and added at `MoreToDo` (L5419-5427).
- `CurrentSpaces` (equ ~L4173): running count of the line's inter-word spaces; `Spaces` is bumped for every `$20` scanned in `ScanBlanks` (`inc Spaces`, L5111) and folded into `CurrentSpaces` per token in `CheckDone` (L5430-5433).
- `CrFlag` / `InputDone`: line-terminated-by-hard-CR / end-of-text flags — the two conditions that suppress fill.
- GrafPort `spaceExtra`: a Fixed (16.16) field the QuickDraw text driver adds to the pen advance of each space character; written and cleared here via `SetSpaceExtra`. It is SHARED port state, not private to LineEdit.
- All per-line accumulators are cleared by `ResetVariables` (L4700-4708) before each line.

## INVARIANTS
- LAST LINE OF A PARAGRAPH IS NOT FILLED: fill is suppressed whenever `CrFlag` (a hard CR ended the line) OR `InputDone` (this is the last line of the text) is set; such a line falls through to a plain left `Draw`, staying ragged-right. [channel: internal]
- ZERO-SPACE DIVIDE GUARD: a line with no inter-word spaces (`CurrentSpaces == 0`) forces the count to 1 before the ratio, so `FixRatio` never divides by zero; a single unbroken word therefore effectively renders left-aligned. [channel: internal]
- SLACK SPREAD EVENLY AS ONE 16.16 FIXED PER-SPACE INCREMENT: `spaceExtra = FixRatio(MaxWidth - CurrentWidth, CurrentSpaces)`; the value is Fixed, so its fractional remainder is carried and QuickDraw's per-space accumulation loses no pixels — the drawn line reaches exactly `MaxWidth`. The layout code sets ONE number; the driver does the actual spreading. [channel: output (rendered pen advance per space)]
- SPACEEXTRA IS BRACKETED (set → draw → reset-to-0): the per-space increment is live in the GrafPort only for the span of `DrawLine`, then unconditionally reset to 0 on the shared `Draw` exit (`PushLong #0 _SetSpaceExtra`), so fill never bleeds into subsequent lines, the Left/Center/Right arms, or unrelated drawing through the same port. [channel: side-effect (shared GrafPort spaceExtra field)]
- WIDTH AND SPACE COUNT ARE ACCUMULATED DURING WRAPPING, NOT RE-MEASURED: `CurrentWidth` (sum of accepted-token `_TextWidth`) and `CurrentSpaces` (sum of scanned `$20` counts) are built incrementally in `CheckDone`/`ScanBlanks` as the line is composed; `OutputLine` consumes them directly, so no second measurement pass is needed to justify. [channel: internal]

## IMPROVEMENT
none

## EVIDENCE
`le.asm` (GSToolbox/LineEdit) `LETextBox2` (PROC label ~L4146; jump-table entry `DC.L LETextBox2-1` ~L362). Fill path in `OutputLine` (label ~L4849): the four-way switch `lda TextJust / beq Draw / bmi Right / cmp #2 / bne Center`; `Fill` (L4854) last-line guard `lda CrFlag / ora InputDone / bne Draw`; the `CurrentSpaces`-zero guard (`bne GetSpaceX / inc CurrentSpaces`, L4857-4859); `GetSpaceX` (L4860) two `pha` result-slot reserve + `MaxWidth sec sbc CurrentWidth` numerator + `PushzWord <CurrentSpaces` denominator + `_FixRatio` + `_SetSpaceExtra`; `bra Draw`; the shared `Draw` tail `jsr DrawLine / PushLong #0 / _SetSpaceExtra / rtl` (L4884-4887). Inputs verified: `GetMaxWidth` (L4719-4731) `MaxWidth` = textRect width minus ruler LeftMargin/RightMargin; `CheckDone` (L5404-5433) accumulates `CurrentWidth` via `_TextWidth` and folds `Spaces` into `CurrentSpaces`; `ScanBlanks` (L5105-5119) `inc Spaces` per `$20`; equates `Spaces`/`CurrentSpaces`/`MaxWidth`/`CurrentWidth` (L4172-4177); `ResetVariables` (L4700-4708) clears them per line. (Line numbers are from a CR→LF working copy and drift; the LABELS are authoritative. Source-line-verified — algorithm and every invariant checked against `le.asm`.)

## PROVENANCE
GS/OS 6.0.1 LineEdit (le.asm, `LETextBox2` / `OutputLine` Fill path). Apple 1988-92. occ. 1 (NEW; PASS-2 Toolbox DEPTH re-walk 2026-07-07 — the sparse first pass indexed LineEdit's scrap/edit primitives but not its text-layout justification arm). Cross-refs: QuickDraw II `SetSpaceExtra` / `FixRatio` (the port-`spaceExtra` mechanism this drives); sibling `OutputLine` arms Left / Center / Right (pen-move justification, no spaceExtra); technique-twin `prim.hi.full_justify_space_distribute` (TextEdit's `fullJust`, which drives the IDENTICAL `FixRatio(slack, spaceCount)` → port space-extra kernel — the keep-justifying distinction: LineEdit here is single-font and fire-and-forget (write the port field → draw → reset-to-0, NO measure/hit-test channel), whereas TextEdit ALSO mirrors the same per-space Fixed into an internal `FixExtraSpace` measure/hit-test scratch so caret placement and hit-testing stay pixel-consistent with the drawn stretch); `prim.hi.desk_scrap_clipboard_bridge` (co-resident LineEdit primitive).
