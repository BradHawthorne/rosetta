# prim.hi.update_region_clip_swap — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.hi.update_region_clip_swap`
**TAGS:** `{level: hi-behavior, form: spec-only}`  **DOMAIN:** `hi/`

> Owned-redrawn distillation (GS/OS 6.0.1 TextEdit / highlevel.aii). No Apple code copied.
> ROLE: A self-drawing embedded control flushes any PENDING window damage that overlaps its OWN bounds, drawing itself clipped to exactly that damage, BEFORE it mutates its content. When a TextEdit record is installed as a control, an edit is about to repaint the box; if the window still owes an update over that box, the edit would paint on top of never-drawn background. This routine pre-services just the box's slice of the window updateRgn: a two-stage cheap reject, then a clone→offset→intersect clip built against the port's visRgn, installed by SWAPPING the visRgn and updateRgn region handles so the standard draw defproc auto-clips to the damage, and finally ValidRect'ing the box out of the real updateRgn so the coming system update event will not draw it twice. Called at the head of edit entry points ("make sure any update event is handled first").

## ALGORITHM
Entry `TakeCareOfUpdate`. (1) GATE: read the TE high-flags; if `fNotControl` is set the record is a standalone TextEdit (not a control) and the routine returns immediately — this behavior exists only for the control incarnation. (2) FETCH DAMAGE: `GetWindowPortPtr` loads the window/port pointer into TempPtr (the TE record's inPort — and because a window IS-A port the same pointer indexes both GrafPort.* and WindowRecord.* fields); deref the `WindowRecord.wUpdateRgn` handle to MemoryPtr = the live update Region struct. (3) STAGE-1 REJECT (region-size test): read the region's size word; `cmp #10` — a size of 10 is a header-only (rectangular) region, so test its bounds for emptiness (top>=bottom OR left>=right ⇒ `noUpdate`); any size != 10 is a complex region that necessarily has content, so fall through to the box test. (4) STAGE-2 REJECT (bounding-box intersection): `CopyIntoTempRect` the `TERecord.BoundsRect` (local coords), convert its topLeft and botRight to GLOBAL by subtracting `GrafPort.BoundsRect` (portBounds), then run four coarse rejects of the update region's global bounds vs the box (update.top>=box.bottom, update.bottom<=box.top, update.left>=box.right, update.right<=box.left ⇒ `noUpdate`). Only a real overlap reaches `mustUpdate`. (5) BUILD CLIP: push/park the original `wUpdateRgn` handle on the stack; `GetNewRgn` (`_NewRgn`) a fresh temp region (also pushed, for the later KillRgn); `_CopyRgn` the live update region into it; `_OffsetRgn` it by `GrafPort.BoundsRect.topLeft` (portBounds) to carry the damage from global back into local/port coordinates; `_SectRgn` it with the port's `GrafPort.VisRgn` — the result is the VISIBLE local slice of the damage. Store this temp handle into the `wUpdateRgn` slot. (6) SWAP + DRAW: `swapVisAndUpdate` exchanges the 32-bit region handles in `GrafPort.VisRgn` and `WindowRecord.wUpdateRgn`, so the port's visRgn now IS the clip; call the draw defproc (`CallDefProc` message `drawCtl`, passing `TERecord.SelectionActive`), then `_DrawOneCtl` the vertical scroll bar and grow box if present — every stroke auto-clips to the damage. (7) UNWIND: reload the port ptr, `swapVisAndUpdate` again to restore the original visRgn; `KillRgn` the temp region; pull the parked original handle back into `wUpdateRgn`. (8) VALIDATE: `CopyIntoTempRect` the box bounds again and `_ValidRect` it — subtracting the box from the window's genuine update region so the pending system update event will not repaint it. Return.

## DATA MODEL
- WindowRecord.wUpdateRgn: handle to the window's accumulated damage region (global coords). Temporarily overwritten with the temp clip handle, then swapped, then restored from the stack.
- GrafPort.VisRgn: handle to the port's visible region (local coords). The draw is clipped by transiently swapping THIS field with wUpdateRgn.
- GrafPort.BoundsRect (portBounds): the local↔global offset. Subtracted to map the box local→global for the reject test; used as the OffsetRgn delta to map the damage global→local for the clip.
- Region struct: `Rgn.size` word at offset 0 (== 10 ⇒ rectangular/header-only) + `Rgn.bounds` {top,left,bottom,right}.
- TERecord.BoundsRect (box bounds, local), TERecord.SelectionActive (passed to the draw message), TE high-flags `fNotControl` gate.
- Temp region handle (from GetNewRgn) — the scratch clip; the ONLY region allocated, and it is always KillRgn'd.
- DP scratch: TempPtr (port/window ptr), MemoryPtr (deref'd updateRgn), TempLong (temp region handle / swap scratch), TempRect (box in global coords).

## INVARIANTS
- CONTROL-ONLY: the routine no-ops unless the TE record is a control (`fNotControl` clear); a standalone TextEdit never touches the window's update machinery here. [channel: internal]
- CHEAP-BEFORE-COSTLY REJECT: no region is allocated until TWO free tests pass — a region-size discriminator (size==10 ⇒ test rect emptiness; size!=10 ⇒ complex/non-empty) and a four-sided bounding-box overlap of the update bounds against the box (converted to global). A non-overlapping or empty damage returns having allocated nothing. [channel: internal]
- CLIP IS A COPY, NEVER THE LIVE REGION: the clip is built on a fresh GetNewRgn handle via CopyRgn → OffsetRgn(portBounds, global→local) → SectRgn(visRgn); the window's real updateRgn handle is parked on the stack untouched while this happens. [channel: internal]
- COORDINATE DUALITY: the box is mapped local→global (subtract portBounds) for the reject test, and the damage is mapped global→local (OffsetRgn by portBounds) for the clip, so each comparison/intersection happens in one consistent space. [channel: internal]
- VISRGN-SWAP CLIPPING: drawing is confined to the damage by exchanging the `GrafPort.VisRgn` and `wUpdateRgn` region handles around the defproc/scrollbar/grow-box draw, not by pushing a clipRgn; a matching second swap restores the port. [channel: side-effect (port VisRgn field, transient)]
- BALANCED RESTORE: the temp clip region is always KillRgn'd and the original `wUpdateRgn` handle is always restored from the stack, so on any return path the port's VisRgn and the window's updateRgn are byte-identical to entry (aside from the ValidRect below). [channel: side-effect (region handles)]
- VALIDATE-TO-DEDUPE: after servicing, `_ValidRect` subtracts the box bounds from the window's genuine update region, so the box is NOT drawn a second time by the subsequent system update event. [channel: side-effect (window updateRgn)]

## IMPROVEMENT
none

## EVIDENCE
GS/OS 6.0.1 TextEdit, `GSToolbox/TextEdit/highlevel.aii`, LABEL-cited (CR-terminated source; labels are authoritative, line numbers approximate):
- `TakeCareOfUpdate` PROC (~L2985) — the whole routine; called "make sure any update event is handled first" at the head of edit entry points (~L1611, ~L2358).
- `GetTEHighFlags` / `and #fNotControl` / `bne noUpdate` (~L2988-2990) — the control-only gate.
- `GetWindowPortPtr` (record.aii, reads `TERecord.inPort`, `stax TempPtr`) → `WindowRecord.wUpdateRgn+2` → `DerefHandle` → `stax MemoryPtr` (~L2992-2996); DerefHandle in memory.aii.
- `lda [MemoryPtr]` / `cmp #10` / `bne checkForUpdate`, then `Rgn.bounds` top/bottom + left/right emptiness tests → `noUpdate` (~L2998-3010) — Stage-1 region-size reject.
- `checkForUpdate` (~L3014): `CopyIntoTempRect TERecord.BoundsRect` (record.aii) + four `sbc [TempPtr],y` (GrafPort.BoundsRect) local→global conversions + four `cmp` bounding-box rejects to `noUpdate` (~L3014-3057) — Stage-2 box-overlap reject.
- `mustUpdate` (~L3059): park wUpdateRgn (`PushTempPtrLong`), `GetNewRgn` (draw.aii = `_NewRgn`) + `PushAX` + `stax TempLong`, `_CopyRgn`, `_OffsetRgn` by `GrafPort.BoundsRect.topLeft`, `_SectRgn` with `GrafPort.VisRgn`, store temp handle into `WindowRecord.wUpdateRgn` (~L3059-3088).
- `swapVisAndUpdate` (~L3132-3158) — the 32-bit handle exchange between `GrafPort.VisRgn` and `WindowRecord.wUpdateRgn` via TempLong; invoked to install the clip (~L3090) and again to restore (~L3110).
- draw: `CallDefProc` message `drawCtl` with `TERecord.SelectionActive` (~L3092-3097); `GetVertScrollBar`/`GetGrowBoxHandle` + `_DrawOneCtl` (~L3099-3108).
- unwind: `KillRgn` (memory.aii) the temp region, `pla/pla` restore of the original `wUpdateRgn` handle (~L3112-3119).
- `CopyIntoTempRect TERecord.BoundsRect` + `_ValidRect` (~L3121-3124) — the validate-to-dedupe.
Source-verified against the actual routines; helper semantics (GetWindowPortPtr→TempPtr, GetNewRgn→_NewRgn, CopyIntoTempRect from RecordPtr) confirmed in record.aii/draw.aii/memory.aii.

## PROVENANCE
GS/OS 6.0.1 TextEdit (GSToolbox/TextEdit/highlevel.aii, `TakeCareOfUpdate` + `swapVisAndUpdate`). Apple 1988-92. occ. 1 (NEW; PASS-2 Toolbox DEPTH re-walk 2026-07-07 — the sparse first pass over TextEdit's high-level layer missed this pre-edit self-update-flush idiom). Cross-refs: `prim.hi.update_visrgn_swap_bracket` (the Window Manager's BeginUpdate/EndUpdate visRgn↔updateRgn swap this mirrors at the control level), `prim.hi.dirty_region_invalidate` (the InvalRect/ValidRect accounting the closing ValidRect participates in), `prim.graphics.scoped_clip_region_bracket` (the general save/install/restore-a-port-region bracket — the folded field-swap form).
