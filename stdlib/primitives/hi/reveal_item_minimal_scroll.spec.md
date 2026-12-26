# prim.hi.reveal_item_minimal_scroll — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.hi.reveal_item_minimal_scroll`
**TAGS:** `{level: hi-behavior, form: spec-only}`  **DOMAIN:** `hi/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 List Manager). No Apple code copied.
> ROLE: The list-viewport "ensure-visible with LEAST motion" policy — the closing phase of `SelectMember`. Distinct from the scroll MECHANISM (that lives in the list control / `viewport_scroll_model`): this is the DECISION of whether and how far to scroll so a just-selected member becomes visible. Its defining property (the 21-Nov-88 fix) is that a member already on screen is NOT moved at all, and a member one row past the bottom slides down exactly one row rather than jumping to the top. The full policy is asymmetric: a target ABOVE the window aligns flush to the TOP edge (minimal up-scroll), a target exactly one row past the bottom nudges to the BOTTOM edge, but a target MORE than one row below the bottom JUMPS to become the new top row — a full reframe to the far (top) edge, not a nearest-edge slide.

## ALGORITHM
`SelectMember` runs three phases; this primitive is phase 3. Phase 1 walks the list calling `_ResetMember`/`_DrawMember` to deselect every currently-selected member. Phase 2 sets the target member's `MEM_SEL` flag (skipped if `MEM_NEVER` is set) and `_DrawMember`s it. Phase 3 — the reveal — then decides the scroll:

1. **Pointer → ordinal (`lop2`/`next2`/`gotit`).** The target is passed as a member POINTER, but the viewport is addressed by 1-based ORDINAL. Load the member-array base from `ListPointer`, then step by the `ListMemSize` stride, incrementing an index `n` (starts at 0, `inx` before each compare, so 1-based), until the running pointer equals the target pointer (low word then high word). `n` is now the target's 1-based position in the full list — the same coordinate space as the control's value and `ListView`.
2. **Read the current top.** `_GetCtlValue` on the list's control (`ListCtl`) returns `top` = the 1-based ordinal of the member currently displayed in the first visible row. Compute `delta = n - top`.
3. **Four-way reveal ladder** (`sec`/`sbc`, then a second `sbc` of `ListView`):
   - `delta == 0` (`beq no_move`): the target already IS the top row → issue no scroll.
   - `delta < 0` (`bcc move_it`): the target is ABOVE the viewport → `_SetCtlValue(n)`; the target becomes the new top row (minimal up-scroll, lands flush at the top edge).
   - `delta >= 0`, subtract `ListView`:
     - `delta < ListView` (`bcc no_move`): the target lies inside the visible window `[top .. top+ListView-1]` → issue no scroll. (This is the Owen-Rubin fix: a visible selection is never yanked to the top.)
     - `delta == ListView` (`beq down_one`): the target is exactly one row past the bottom edge → nudge DOWN one row: `_SetCtlValue(top+1)`; the viewport slides a single line and the target appears at the bottom edge (the documented "cheat").
     - `delta > ListView` (fall through to `move_it`): the target is more than one row below the bottom → `_SetCtlValue(n)`; the target becomes the new top row (jump).
4. **Apply (`move_it`/`move_it2`/`down_one`).** `move_it` pops the stale `GetCtlValue` result, leaving `n` as the new value; `down_one` replaces it with `top+1`; both fall into `move_it2`, which pushes the `ListCtl` handle and calls `_SetCtlValue`. The control's own draw/scroll machinery repaints the viewport — this primitive only chooses the number.

## DATA MODEL
- `ListRec` fields (offsets from `ListEquates`): `ListPointer` (base of the member-record array), `ListMemSize` (bytes per member record = the walk stride), `ListView` (max members viewable at once = viewport row capacity), `ListCtl` (handle of the list's scroll control), `ListSize` (total member count — context only).
- List-control value contract: the control's value ≡ the 1-based ordinal of the topmost visible member. `_GetCtlValue` reads it, `_SetCtlValue` writes it (and drives the control's repaint).
- Member record: `memFlag` word with `MEM_SEL` ($0080 = selected) and `MEM_NEVER` ($0020 = never selectable, help/selection guard).
- Derived scalars: `n` (target 1-based ordinal), `top` (current top ordinal), `delta = n - top`, compared against `ListView`.

## INVARIANTS
- ALREADY-VISIBLE ⇒ ZERO MOVEMENT: if `top <= n <= top+ListView-1` (i.e. `delta` in `[0, ListView-1]`) the routine takes the `no_move` path and issues NO `_SetCtlValue` — an on-screen selection is never scrolled. This is the primitive's reason for existing (pre-fix it always jumped the item to the top). [channel: side-effect (no scroll / no repaint)]
- ABOVE / FAR-BELOW ⇒ TOP-EDGE ALIGN: a target above the window, or more than one row below it, is made the new top row via `_SetCtlValue(n)`, so upward reveals and far-down reveals both land at the TOP edge. For the above case this is also the nearest edge and the minimal up-scroll; for the far-below case it is deliberately a full reframe to the FAR (top) edge — a JUMP, not a nearest-edge slide. [channel: output (new control value)]
- ONE-ROW BOTTOM NUDGE: when the target is exactly one row past the bottom (`delta == ListView`) the scroll is the minimum possible — one line down (`top+1`) — landing the target at the BOTTOM edge rather than reframing the whole view to put it on top. [channel: output (new control value = top+1)]
- POINTER→ORDINAL BY LINEAR SCAN: the reveal never trusts a stored index; it recovers the target's 1-based ordinal by walking `ListPointer` in `ListMemSize` strides until the pointer matches, guaranteeing `n` shares the exact coordinate space of the control value and `ListView`. [channel: internal]
- SCROLL DELEGATED, NOT PERFORMED: the primitive computes a target ordinal and hands it to `_SetCtlValue`; the actual pixel scroll/redraw is the list control's responsibility, so this policy is mechanism-independent. [channel: side-effect (delegated repaint via the control)]

## IMPROVEMENT
none

## EVIDENCE
List Manager `listmgr.asm`, `SelectMember	PROC` (the evidence's cited ~L1449-1522 falls inside this PROC — the labels below are authoritative since the CR-terminated source drifts by line). Phase 3 verified label-by-label: the pointer→ordinal walk `lop2`/`next2` stepping `[<theList],y` at `ListMemSize` with `inx` (1-based) to `gotit`; `_GetCtlValue` on the `ListCtl` handle at `gotit`; the ladder `lda 3,s`/`sec`/`sbc 1,s`, `beq no_move`, `bcc move_it`, `ldy #ListView`/`sbc [<theList],y`, `beq down_one`, `bcc no_move`; `move_it`/`move_it2` → `_SetCtlValue`; `down_one` doing `inx` on the current value for the one-row nudge. The `MEM_NEVER`/`MEM_SEL` selection guard at `@1`/`@2`. Field equates confirmed in `ListEquates.asm`: `ListView` ("Max number that can be viewed at once"), `ListMemSize` ("Number of bytes in member record"), `ListPointer` ("Pointer to an array"), `ListCtl` ("Handle of list's control"), `MEM_SEL`=$0080, `MEM_NEVER`=$0020. The behavior is documented in the file's own revision header (Owen Rubin, 21 Nov 88): SelectMember "use to scroll the item to the top … EVEN if the item was already showing … This change prevents the selected item from moving to the top of the list if it is already visible." (Recovered by the PASS-2 Toolbox DEPTH re-walk; source-label-verified.)

## PROVENANCE
GS/OS 6.0.1 List Manager (GSToolbox/ListMgr/listmgr.asm, `SelectMember`). Apple 1988-92 (revision headers credit Owen Rubin — the 21-Nov-88 minimal-scroll change — Konstantin Othmer, and Dave Lyons). occ. 1 (NEW; PASS-2 Toolbox DEPTH re-walk 2026-07-07; the sparse first pass captured the list's scroll mechanism but not this ensure-visible least-motion POLICY). Cross-refs: `prim.hi.viewport_scroll_model` (the scrollbar value↔origin mechanism this policy drives), `prim.graphics.scroll_damage_region` (the exposed-strip repaint the control performs after the value changes), `prim.hi.hover_edge_autoscroll` (the menu-viewport sibling that scrolls at an edge).
