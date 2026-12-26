# prim.hi.scrollbar_thumb_proportion — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.hi.scrollbar_thumb_proportion`
**TAGS:** `{level: hi-behavior, form: spec-only}`  **DOMAIN:** `hi/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 Control Manager, scroll-bar defproc). No Apple code copied.
> ROLE: The proportional-thumb geometry of a scroll bar. Given the control's {value, viewSize, dataSize} it derives the two numbers a proportional scroll bar needs — the thumb's LENGTH (how much of the track it fills, = the visible fraction of the document) and the thumb's POSITION (how far down the track it sits, = value's fraction of the scrollable span). Both are the same "same-fraction-of-a-different-total" mapping computed by one `(a*b)/c`-with-rounding helper, so the thumb visually mirrors the document: a big thumb means "you see most of the data", a top thumb means "you are at the start". A length floor keeps the thumb grabbable when the document is huge, and a single offset selector runs the identical math for both vertical and horizontal bars.

## ALGORITHM
`new_thumb` recomputes the thumb rect after the value or view has changed. It runs in three stages, all along one axis chosen by an `offset` selector (0 = vertical, 2 = horizontal, taken from the `DIR_SCROLL` bit of `CtlFlag`).

1. **Measure the track.** Copy `PageRegion` into a scratch rect and `_InsetRect` it by the pen (dh = `vert_pen`, dv = 1) so the groove border is excluded. Read the two axis coordinates the `offset` selects: `front` = the leading edge (top for vertical, left for horizontal); `height` = trailing − leading = the usable track length. Before sizing the thumb, `new_thumb` also snapshots the CURRENT `Thumb` rect into `trect` (a full 8-byte copy), handing the caller the prior geometry to erase before the new thumb is drawn.

2. **Thumb LENGTH.** `thumb_h = fraction(viewSize, height, dataSize)` — i.e. round(viewSize × trackLength ÷ dataSize): the thumb fills the same fraction of the track that the view fills of the data. `viewSize` is the low word of the `CtlData` long, `dataSize` its high word (`CtlData+2`). Then clamp to a minimum: for a horizontal bar, floor at the `min_thumb` instance field; for a vertical bar (and, by fall-through, for horizontal too), floor at a hard-coded 8. Store the result in `thumb_h`.

3. **Thumb POSITION.** Shrink the track by the thumb it must contain: `height = height − thumb_h` (the true travel range). Then `pixelsInFront = fraction(value, height, dataSize − viewSize)` — round(value × travelRange ÷ scrollableSpan), where `value` = `CtlValue` and the scrollable span = `dataSize − viewSize`. Finally write ONLY the along-axis coordinate pair of the `Thumb` rect: leading = `front + pixelsInFront`, trailing = leading + `thumb_h`. The cross-axis extent of the thumb rect is left as previously laid out.

The shared helper `fraction(op1=X, op2=Y, op3=A) → X` computes round((op1 × op2) ÷ op3) using `_Multiply` for the 32-bit product then `_LongDivide` for the quotient+remainder, rounding the quotient up by one only when the remainder exceeds op3 ÷ 2 (a tie, remainder == op3÷2, rounds down).

## DATA MODEL
- Scroll-bar control record (private layout): `CtlValue` (WORD) = current value; `CtlData` (LONG, split into two words) = low word `viewSize` + high word (`CtlData+2`) `dataSize`; `CtlFlag` (byte) carries `DIR_SCROLL` ($0010; 0 = vertical, 1 = horizontal); `Thumb` (8-byte rect) and `PageRegion` (8-byte rect).
- Rect layout is [y1 top, x1 left, y2 bottom, x2 right]; `offset` (0/2) indexes the leading coord, `offset + y2` (4/6) the trailing coord — the same code services both orientations.
- `min_thumb` = a Control-Manager instance field (`GraphicsMode+2`), the minimum horizontal thumb length; documented as always ≥ 8.
- Direct-page temps (`newView`/`new_thumb` local frame): `offset` (axis selector), `height` (track length, then reduced to the travel range), `front` (leading edge of the inset track), `thumb_h` (computed thumb length), `trect` (the saved prior thumb rect, for redraw).

## INVARIANTS
- THUMB LENGTH = VISIBLE FRACTION OF THE TRACK: `thumb_h = round(viewSize × trackLength ÷ dataSize)`, so the thumb occupies the same proportion of the groove that the view occupies of the data (view == data ⇒ thumb fills the track). [channel: input (view,data,track) -> output (thumb geometry)]
- MINIMUM-LENGTH FLOOR KEEPS THE THUMB GRABBABLE: horizontal thumbs are floored at the `min_thumb` instance field and then (by fall-through) at 8; vertical thumbs are floored at a hard-coded 8. A tiny visible fraction can never collapse the thumb below the floor. [channel: internal -> output (thumb geometry)]
- POSITION USES THE REDUCED TRAVEL RANGE, NOT THE RAW TRACK: the track is shortened by `thumb_h` BEFORE mapping value, so `pixelsInFront = round(value × (trackLength − thumb_h) ÷ (dataSize − viewSize))`; at `value == dataSize − viewSize` the leading edge reaches the end of its travel (`front + trackLength − thumb_h`), so the thumb's TRAILING edge lands flush with the track end (`front + trackLength`) and the thumb never overhangs the groove. [channel: input (value,span) -> output (thumb geometry)]
- ONE OFFSET SELECTOR SERVES BOTH ORIENTATIONS: a single `offset` (0 vertical / 2 horizontal, from `DIR_SCROLL`) indexes the along-axis coordinate pair of both `PageRegion` and `Thumb`, so identical arithmetic positions vertical and horizontal scroll bars. [channel: internal]
- ONLY THE SCROLL-AXIS COORDINATES OF THE THUMB RECT ARE REWRITTEN: `new_thumb` writes `Thumb[leading] = front + pixelsInFront` and `Thumb[trailing] = leading + thumb_h`; the cross-axis pair is untouched. [channel: side-effect (control record Thumb field)]
- BOTH DIVIDES SHARE ONE ROUNDED (a×b)/c HELPER: `fraction` = round((op1 × op2) ÷ op3) via `_Multiply` + `_LongDivide`, rounding up only when the remainder strictly exceeds op3 ÷ 2 (half rounds down). Length and position use the identical rule, so their rounding is consistent. [channel: internal]

## IMPROVEMENT
none

## EVIDENCE
ControlMgr `defprocs.asm` `new_thumb` (`EXPORT new_thumb`): the `offset` derivation from `CtlFlag & DIR_SCROLL`; the `PageRegion` copy + `_InsetRect` (push `vert_pen`, `pea 1`) then `front`/`height` read via `lda <rect,x` / `lda <rect+y2,x`; the LENGTH `jsr fraction` fed X=`CtlData` (viewSize), Y=`height`, A=`CtlData+2` (dataSize); the minimum clamp block (`ldy #min_thumb` / `cmp [<data],y` / `bcs store3`, then `ck_vermin: cmp #8` / `bcs store3` / `lda #8` / `store3 sta <thumb_h`); the `height = height − thumb_h` reduction; the POSITION `jsr fraction` fed X=`CtlValue`, A = `CtlData+2 − CtlData` (dataSize − viewSize), Y=`height`; the `Thumb` rect update (`adc <front` for the leading coord, `iny×4` then `adc <thumb_h` for the trailing). ControlMgr `ControlMgr.asm` `fraction` (`proc export`, header "( op1 * op2 ) / op3"): `_Multiply` then `_LongDivide`, round via `lda 7,s` (op3) / `lsr a` / `cmp 3,s` (remainder) / `bcs skip300` / `inx`. Equates: `equates.asm` (`CtlValue WORD`, `CtlData LONG`, `Thumb BLOCK 8`, `PageRegion BLOCK 8`, `min_thumb equ GraphicsMode+2`, `DIR_SCROLL equ $0010`, rect `x2 equ y2+2` / `y2 equ x1+2`); `defprocs.asm` local temps `offset`/`height`/`front`/`thumb_h`/`trect`. (Recovered by the PASS-2 Toolbox DEPTH re-walk; source-line-verified.)

## PROVENANCE
GS/OS 6.0.1 Control Manager (scroll-bar defproc: `GSToolbox/ControlMgr/defprocs.asm` `new_thumb`; shared `fraction` in `ControlMgr.asm`). Apple 1988-92. occ. 1 (NEW; PASS-2 Toolbox DEPTH re-walk 2026-07-07). Cross-refs: `prim.hi.control_part_hittest` (the inverse map — click point → part code, gated on view ≥ data), `prim.hi.axis_constrained_drag_slop` (drags the thumb this routine placed), `prim.hi.composite_control_part_layout` (lays out the enclosing scroll-bar sub-part rects this routine indexes).
