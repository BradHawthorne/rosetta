# prim.graphics.text_justify_width — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.graphics.text_justify_width`
**TAGS:** `{level: manager, form: spec-only}`  **DOMAIN:** `graphics/`

> Owned-redrawn distillation (GS/OS 6.0.1 QuickDraw II Auxiliary — `rDrawText` picture-playback text). No Apple code copied.
> ROLE: The picture-playback text justifier. When a QuickDraw II picture recorded against one PicFrame is replayed into a PlayFrame of a DIFFERENT height, this fits each drawn string to the frame-scaled target width — first scaling the font by the frame's vertical ratio, then absorbing the residual width error into the grafport's CharExtra (spread uniformly across every character) and SpaceExtra (multiplied by the frame ratio) — so scaled text lands at the width the picture author intended instead of drifting, and the grafport's extra fields are restored afterward so nothing leaks to the caller.

## ALGORITHM
The picture text opcode handler (`rDrawText`) checks fontFlags bit `$0008` (the TextJustificationFlag). If clear, JustifyFlag = False and the text draws at plain scaled size. If set, it calls `CompareRects`, which compares only the y-extents of the source (PicFrame → FromRect) and dest (PlayFrame → ToRect): `SrcY = FromRect.y2-y1`, `DstY = ToRect.y2-y1`. Equal heights → carry clear → JustifyFlag = False (no work). Different heights → `scaleFactor = FixRatio(DstY, SrcY)` (a Fixed), carry set, JustifyFlag = True.

When justifying, the driver runs a two-part fit. **Part1** installs the ORIGINAL (unscaled) source font, measures the string with `_TextWidth` → `srcWidth`, and computes the EXPECTED target width `wantWidth = FixRound(FixMul(Long2Fix(srcWidth), scaleFactor))` — i.e. the source-font width scaled by the frame ratio. **Part2** scales the font point size by the frame mapping (`ScaleThisPt`), pins the scaled size to 255 (the size lives in one byte of the font-ID long), installs that scaled font, and — if justifying — calls `AdjustText(strPtr, strLength, scaleFactor, wantWidth)`.

`AdjustText` measures the string in the NOW-INSTALLED scaled font (`_TextWidth` → `txtWidth`) and forms `xtraWidth = wantWidth - txtWidth`. If `xtraWidth == 0`, the natural scale already hit the target: it returns carry clear (nothing changed). Otherwise it distributes the slack two ways: (a) `txtRatio = FixRatio(xtraWidth, txtLength)` is the per-character share; `newChExtra = GetCharExtra + txtRatio` (a full 32-bit Fixed add with carry into the high word; if the current CharExtra is zero the add is skipped and txtRatio is used directly) and `SetCharExtra(newChExtra)`. (b) `newSpExtra = FixMul(GetSpaceExtra, scaleFactor)` and `SetSpaceExtra(newSpExtra)`, skipped when SpaceExtra is already zero. It returns carry set together with the OLD CharExtra/SpaceExtra values so the caller can restore them.

The driver then draws the string through QuickDraw's StdText (`CallStdPlay`), disposes the text handle, and — if the grafport extras were modified (JustifyFlag still set) — restores them with `_SetSpaceExtra` / `_SetCharExtra`, and restores the font purge status.

## DATA MODEL
- **fontFlags bit 3 (`$0008`)** — TextJustificationFlag in the picture's recorded font state; gates the whole mechanism. Justification is performed on PLAYBACK only.
- **FromRect / ToRect** — the PicFrame (record) and PlayFrame (play) rectangles; only their y-extents matter.
- **scaleFactor** — Fixed (32-bit), `= FixRatio(DstY, SrcY)` = PlayFrame-height ÷ PicFrame-height.
- **srcWidth** — word; `_TextWidth` of the string in the ORIGINAL font.
- **wantWidth** — word; `FixRound(srcWidth × scaleFactor)` — the target (expected) width in the play frame.
- **txtWidth** — word; `_TextWidth` of the string in the SCALED font (the naturally-scaled width).
- **xtraWidth** — word; `wantWidth − txtWidth` — the slack to absorb.
- **txtLength** — word; character count, the denominator of the per-char share.
- **txtRatio** — Fixed; `FixRatio(xtraWidth, txtLength)` — extra width per character.
- **CharExtra / SpaceExtra** — grafport Fixed fields: CharExtra is added to EVERY character's advance, SpaceExtra to each SPACE. Justification writes `CharExtra += txtRatio` and `SpaceExtra ×= scaleFactor`.
- **oldChExtra / oldSpExtra** — Fixed; the grafport values saved by `AdjustText` and restored after the draw.

## INVARIANTS
- **GATED ON FONTFLAGS BIT 3 + PLAYBACK-ONLY:** justification runs only during picture playback and only when the recorded fontFlags bit `$0008` is set; otherwise the text draws at plain scaled size with no grafport touch. [channel: input (recorded font state)]
- **Y-AXIS-ONLY SCALE RATIO:** `scaleFactor = FixRatio(PlayFrame-height, PicFrame-height)` — only the vertical extents are compared; horizontal fit is derived entirely from that vertical ratio. Equal heights ⇒ `CompareRects` returns carry-clear and justification is skipped whole. [channel: input (frames) → internal (scaleFactor)]
- **TARGET WIDTH MEASURED IN THE SOURCE FONT, NOT RE-DERIVED:** `wantWidth` is the ORIGINAL-font `TextWidth` × scaleFactor (Long2Fix → FixMul → FixRound); the scaled font is installed AFTERWARD and its own `TextWidth` measured independently. The slack is the difference between these two measurements. [channel: internal]
- **SLACK SPLIT — CHAREXTRA ABSORBS PER-CHAR, SPACEEXTRA SCALES BY RATIO:** the residual `wantWidth − scaled-txtWidth` is spread uniformly over all characters as `CharExtra += FixRatio(xtraWidth, txtLength)`, while `SpaceExtra ×= scaleFactor` independently. The CharExtra term ALONE lands the drawn width at `wantWidth` (its total contribution `txtLength × FixRatio(xtraWidth, txtLength) = xtraWidth`); the SpaceExtra scaling is a separate inter-word adjustment that adds a further `spaceCount × oldSpExtra × (scaleFactor − 1)` when the recorded SpaceExtra is nonzero. If `xtraWidth == 0`, neither field is touched (carry clear). [channel: side-effect (grafport CharExtra / SpaceExtra)]
- **RESTORE-AFTER-DRAW CONTRACT VIA CARRY:** `AdjustText` returns carry=1 iff it modified the grafport extras (and returns the OLD values); the driver draws, then restores those old values with `SetSpaceExtra`/`SetCharExtra`, so justification never leaks into the caller's grafport. carry=0 ⇒ nothing changed ⇒ nothing to restore. [channel: side-effect (grafport state restoration)]
- **CHAREXTRA IS A 32-BIT FIXED ADD WITH CARRY PROPAGATION:** `newChExtra = oldCharExtra + txtRatio` adds the low words and carries into the high word; the `oldCharExtra == 0` fast-path skips the add and takes `txtRatio` directly. [channel: internal]

## IMPROVEMENT
none

## EVIDENCE
`GSToolbox\QDAux\text.asm` (QuickDraw Pictures — Text). **rDrawText** proc: `_GetFontFlags` + `and #$0008` justification-bit gate; `jsr CompareRects` → store `scaleFactor` + set `JustifyFlag`; the `JustifyIt`/`Part1`/`Part2`/`DrawText` chain. **Part1**: `_InstallWithStats` of the original font, `_TextWidth` → `srcWidth`, then `Long2Fix`/`_FixMul`/`_FixRound` → `wantWidth`. **Part2**: `ScaleThisPt` font-size scale, the 255 clamp at `Part2_pindone` (Ben Koning 12/10/91), `_InstallWithStats` of the scaled font, then `jsr AdjustText` with `{strPtr, strLength, scaleFactor, wantWidth}` returning `oldChExtra`/`oldSpExtra` + carry. **CompareRects** proc: `FromRect`/`ToRect` y2−y1 → `SrcY`/`DstY`, `bne NotEqual`, `_FixRatio(DstY, SrcY)` → `ScaleFactor`, carry-clear-if-equal / carry-set-otherwise. **AdjustText** proc (header formula `xtraWidth = widthWanted − txtWidth; txtRatio = FixRatio(xtraWidth, txtLength); newChExtra = chExtra + txtRatio; newSpExtra = spExtra × scaleFactor`): `_TextWidth` → `txtWidth`; `widthWanted − txtWidth` with `bne NotSameWidth` else `clc`/`AllDone`; `_FixRatio` → `txtRatio`; `_GetCharExtra` → `xtraCh` with the `bne AddIt`/`DontAdd` zero fast-path and the `@NoCarry1`/`inc txtRatio+2` 32-bit add; `_SetCharExtra`; `_GetSpaceExtra` → `xtraSp`, `_FixMul` by `scaleFactor`, `_SetSpaceExtra`; the `AllDone`/`RetClear` carry-return + old-value save. **DrawText**/`error1`: `_SetSpaceExtra`/`_SetCharExtra` restore under `JustifyFlag`. Change history: Sue Dumont 28 Feb 89 / 2 Mar 89 (added CompareRects + AdjustText + justification); Ben Koning 10 Dec 91 (255 size pin). (Recovered by the PASS-2 Toolbox DEPTH re-walk; source-line-verified against the labels above.)

## PROVENANCE
GS/OS 6.0.1 QuickDraw II Auxiliary (QDAux / `text.asm`, `rDrawText` + `CompareRects` + `AdjustText`). Apple 1988-92 (justification path added by Sue Dumont, 1989; scaled-size clamp by Ben Koning, 1991). occ. 1 (NEW; PASS-2 Toolbox DEPTH re-walk 2026-07-07 — the picture-playback text-fit-to-width justifier, distinct from the plain text-position opcodes it sits beside). Cross-refs: QuickDraw II `CharExtra`/`SpaceExtra` grafport fields; `FixRatio`/`FixMul`/`FixRound`/`Long2Fix` (SANE/Integer-math fixed-point); `TextWidth` (QuickDraw II text measurement).
