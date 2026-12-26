# prim.hi.viewport_row_autosize — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.hi.viewport_row_autosize`
**TAGS:** `{level: hi-behavior, form: spec-only}`  **DOMAIN:** `hi/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 List Manager). No Apple code copied.
> ROLE: The fixed-row viewport's "fit-to-rect" auto-sizer. When a list is created with its visible-row-count field left at 0 (the caller declines to specify how many rows fit), the List Manager DERIVES it as `rowCount = viewportHeight / memberHeight` via ONE unsigned divide, and then SNAPS the enclosing rect's bottom edge inward so the rect holds exactly `rowCount` whole members plus a 2-pixel frame allowance (1-pixel top + 1-pixel bottom border) — no fractional row is ever left partly visible at the foot of the list. A non-zero view count is treated as a caller assertion and honored verbatim (never recomputed). The same divide-and-snap runs on both creation surfaces: `CreateList` (mutating the caller's ListRec in place) and the defproc's `list_init` (writing the derived values into the new control record).

## ALGORITHM
Read the list's `ListView` (visible-member-count) field. If it is NON-ZERO the caller has pinned the row count — branch straight past (`ViewIsSet` / `Continue`) and honor it. If it is ZERO (the "please fit it for me" sentinel):
1. Compute the viewport's full pixel height `h = listRect.y2 - listRect.y1` (outer rect, top-to-bottom).
2. One unsigned divide `_UDivide(h, listMemHeight)` yields `quotient` = the number of whole members that fit, and `remainder` = the leftover pixels that do not make a full member.
3. Store `quotient` as the visible-row count (`ListView`; and in the defproc path, into the control record's `CtlData` and the local `ViewSize`).
4. Form the snap delta `adj = remainder - 2`, then pull the rect's bottom in by it: `listRect.y2 := listRect.y2 - adj`. Since `newHeight = quotient*memHeight + 2`, the snapped rect contains exactly `quotient` member rows of `memHeight` each, PLUS 2 pixels reserved for the list's 1-pixel top and bottom frame — the `- 2` is precisely that frame allowance, so the divide is taken over the full outer height while the snap preserves the border.

Downstream of the autosize, `CreateList` clamps the first-displayed member so `ListStart <= (ListSize - ListView) + 1` (the neighbor scroll-origin primitive), then hands the finished geometry to `_NewControl`. The routine assumes `memHeight > 0`; there is no divide-by-zero guard.

## DATA MODEL
- ListRec (client structure; `ListEquates.asm`): `ListRect` (RECT, offset 0), `ListSize` (total member count), `ListView` (visible-row count — THE field derived here), `ListType`, `ListStart` (first member shown), `ListCtl`, `ListMemHeight` (member height in pixels). RECT is `{y1(top)=0, x1=2, y2(bottom)=4, x2=6}`, so `height = y2 - y1`.
- `ListView == 0` is the AUTO sentinel; any non-zero value is a caller assertion and is left untouched.
- `_UDivide` (IntMath): consumes `{dividend=height, divisor=memHeight}`, returns `{quotient, remainder}`; here quotient = visible rows, remainder = sub-member leftover pixels.
- Two write surfaces for the SAME computation:
  - `CreateList` mutates the CALLER's ListRec in place: writes `quotient` into `ListView` and the snapped bottom back into `listRect.y2`.
  - `list_init` (defproc, NewControl2 path) leaves the template read-only: writes `quotient` into `NewCtlRecord.CtlData` + the local `ViewSize`, and the snapped bottom into `NewCtlRecord.ctlRect.y2` + local `crect.y2`.

## INVARIANTS
- ZERO-SENTINEL DRIVES THE AUTOSIZE: the derive fires only when the view-count field is 0; a non-zero count is honored verbatim and is NEVER recomputed or overwritten. [channel: input (ListView) -> control-state]
- ROW COUNT = FLOOR(HEIGHT / MEMHEIGHT): the visible-row count is a single unsigned divide of the full outer rect height by the member height; the quotient is the count, no rounding up. [channel: internal]
- RECT SNAP PRESERVES A 2-PIXEL FRAME: the bottom edge is pulled in by `(remainder - 2)`, so the snapped rect spans exactly `quotient*memHeight` content pixels plus 2 pixels of frame (1px top + 1px bottom border) — no partial member row is ever exposed at the foot. [channel: side-effect (mutates the rect)]
- WRITE TARGET IS SURFACE-DEPENDENT: `CreateList` mutates the caller-supplied ListRec (`ListView` + `listRect.y2`) in place; `list_init` instead writes the count to `CtlData`/`ViewSize` and the snapped bottom to the new control's `ctlRect.y2`, leaving the client template unmodified — same math, different destination. [channel: side-effect]
- MEMHEIGHT > 0 IS A PRECONDITION: the divide is unguarded; a zero member height is undefined (caller contract, not enforced). [channel: side-effect (precondition)]

## IMPROVEMENT
none

## EVIDENCE
`listmgr.asm`, LABEL-cited (CR-terminated source; line numbers are split-on-CR indices, approximate):
- `CreateList` PROC (ENTRY ~L679, PROC ~L680): the sentinel gate `ldy #ListView / lda [<theList],y / bne ViewIsSet` (~L693-695); the derive block (~L700-731) — height as `listRect+y2` minus `listRect+y1` (`sec / sbc`, ~L703-707), `_UDivide` (~L712) with `listMemHeight` divisor (~L709-711); `pla` quotient stored to `ListView` (~L713-715); `pla` remainder then `sec / sbc #2` (~L716-718); the snap `listRect+y2 := [listRect+y2] - (remainder-2)` (~L723-729); `ViewIsSet` join (~L732). The `ListStart <= (ListSize-ListView)+1` clamp comment (~L501) is the downstream consumer.
- `list_init` PROC (ENTRY ~L5463): the identical block for the NewControl2 defproc path — sentinel `ldy #ListTemplate.ListView / ... / bne Continue` (~L5532-5537); divide over `ListTemplate.Rect` height and `ListTemplate.listMemHeight` (~L5542-5554); quotient to `NewCtlRecord.CtlData` + `ViewSize` (~L5556-5558); remainder `sec / sbc #2` (~L5559-5561); snap into `NewCtlRecord.ctlRect+y2` + `crect+y2` (~L5563-5570); `Continue`/`Continue1` joins (~L5572-5577).
- `ListEquates.asm`: `ListView` (~L143), `ListRect` (~L141), `ListMemHeight` (~L148), `ListSize` (~L142), `ListStart` (~L145); RECT `y1`=0 / `y2`=+4 (~L9/L11). Algorithm + each invariant verified against the actual source before writing.

## PROVENANCE
GS/OS 6.0.1 List Manager (GSToolbox/ListMgr/listmgr.asm — `CreateList` and the `list_init` defproc, field offsets in ListEquates.asm). Apple 1988-92 (the `list_init` variant carries in-source revision notes dated Dec 1988 – Apr 1989: Othmer's DataSize/ViewSize + ListView-update fixes, and the Glass/Yee/Mensch first-member validation). occ. 1 (NEW; the fixed-row viewport fit-to-rect auto-sizer — floor-divide row count + frame-preserving bottom snap — recovered by the PASS-2 Toolbox DEPTH re-walk, 2026-07-07; the sparse first pass captured only the scroll/thumb side of the viewport model). Cross-refs: `prim.hi.scrolling_list_viewport` (the same List Manager viewport — `CreateList` + `draw1Member` — whose create-time `floor(rectHeight/memHeight)` view-count this primitive is the zoom-in on), `prim.hi.viewport_scroll_model` and `prim.hi.scrollbar_thumb_proportion` (the scroll/indicator side of the same viewport), `prim.hi.control_autosize_from_content` (the analogous zero-extent auto-fit for simple controls).
